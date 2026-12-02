#include <stdlib.h>
/*
 * Kanguru Fridge Buddy firmware - phase 9 (part 1): power management, charging screen, settings.
 * The phase-1 test screen and console tests stay available.
 *
 * Starts every peripheral, shows a live test screen and exposes the
 * acceptance tests on the serial console. A failing non-critical part
 * (touch, IMU, battery, network) is logged and skipped; the rest keeps running.
 */
#include <stdio.h>

#include "kfb_battery.h"
#include "kfb_console.h"
#include "kfb_core.h"
#include "kfb_diag.h"
#include "kfb_display.h"
#include "kfb_app_stubs.h"
#include "kfb_app_touchcal.h"
#include "kfb_home.h"
#include "kfb_nav.h"
#include "kfb_hw.h"
#include "kfb_i18n.h"
#include "kfb_imu.h"
#include "kfb_net.h"
#include "kfb_storage.h"
#include "kfb_test_screen.h"
#include "kfb_timers.h"
#include "kfb_weather.h"
#include "kfb_feed.h"
#include "kfb_market.h"
#include "kfb_stocks.h"
#include "kfb_prayer.h"
#include "cJSON.h"
#include "kfb_news.h"
#include "kfb_daily.h"
#include "kfb_pet.h"
#include "kfb_power.h"
#include "kfb_soak.h"
#include "kfb_tz.h"
#include "kfb_app_setup.h"
#include "kfb_touch.h"

#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "kfb_main";


/* ---------------- status writers (run inside a critical section) ---------------- */

typedef struct {
    bool storage, display, touch, imu, battery, net;
} init_flags_t;

static void write_flags(kfb_status_t *s, void *arg)
{
    const init_flags_t *f = arg;
    s->storage_ok = f->storage;
    s->display_ok = f->display;
    s->touch_ok = f->touch;
    s->imu_ok = f->imu;
    s->battery_ok = f->battery;
    s->net_ok = f->net;
}

static void write_attitude(kfb_status_t *s, void *arg)
{
    const float *v = arg;   /* roll, pitch, ax, ay, az */
    s->roll_deg = v[0];
    s->pitch_deg = v[1];
    s->ax = v[2];
    s->ay = v[3];
    s->az = v[4];
}

typedef struct {
    uint32_t bat_mv;
    bool bat_rising;
    bool wifi_connected;
    int8_t rssi;
    bool time_valid;
} slow_update_t;

static void write_slow(kfb_status_t *s, void *arg)
{
    const slow_update_t *u = arg;
    s->bat_mv = u->bat_mv;
    s->bat_rising = u->bat_rising;
    s->wifi_connected = u->wifi_connected;
    s->wifi_rssi = u->rssi;
    s->time_valid = u->time_valid;
}

/* ---------------- service task: core 0, 50 Hz ---------------- */

static void svc_task(void *arg)
{
    bool battery_ok = (bool)(intptr_t)arg;
    TickType_t last = xTaskGetTickCount();
    uint32_t tick = 0;
    bool rising = false;

    for (;;) {
        if (kfb_imu_ok() && !kfb_power_screen_off()) {   /* IMU is switched off in the dark */
            kfb_imu_sample_t s;
            if (kfb_imu_read(&s) == ESP_OK) {
                float v[5] = {0, 0, s.ax, s.ay, s.az};
                kfb_imu_roll_pitch(&s, &v[0], &v[1]);
                kfb_status_write(write_attitude, v);
            }
        }

        if (tick % 50 == 0) { /* every second */
            slow_update_t u = {
                .bat_mv = battery_ok ? kfb_battery_read_mv() : 0,
                .wifi_connected = kfb_net_connected(),
                .rssi = kfb_net_rssi(),
                .time_valid = kfb_time_valid(),
            };
            if (battery_ok && tick % 3000 == 0) { /* every minute */
                rising = kfb_battery_trend_push(u.bat_mv);
                if (kfb_battery_log_enabled()) {
                    kfb_battery_log_append(u.bat_mv);
                }
                kfb_ev_battery_t ev = {.millivolts = u.bat_mv};
                kfb_post(KFB_EV_BATTERY, &ev, sizeof(ev));
            }
            u.bat_rising = rising;
            kfb_status_write(write_slow, &u);
        }

        if (tick % 10 == 0) { /* 5 Hz: finished timers -> notifications */
            kfb_timers_poll();
        }

        tick++;
        vTaskDelayUntil(&last, pdMS_TO_TICKS(20));
    }
}

static void on_stable(void *arg)
{
    (void)arg;
    kfb_core_mark_stable();
}

static bool step(const char *name, esp_err_t err)
{
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "[ OK ] %s", name);
        return true;
    }
    ESP_LOGE(TAG, "[FAIL] %s: %s", name, esp_err_to_name(err));
    return false;
}

static void *json_malloc(size_t size)
{
    void *p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : malloc(size);
}

void app_main(void)
{
    /* malloc() of 512 bytes and more goes to PSRAM first (sdkconfig keeps
     * up to 4 KB internal). Internal RAM is the scarce one: Wi-Fi, task
     * stacks, DMA, the admin panel's server. Drivers that need internal or
     * DMA memory ask for it explicitly; FreeRTOS objects always are. */
    heap_caps_malloc_extmem_enable(512);
    /* cJSON allocates one small node per value: a monthly prayer calendar or
     * a weather forecast is thousands of them. Those go to PSRAM too. */
    cJSON_Hooks hooks = {.malloc_fn = json_malloc, .free_fn = heap_caps_free};
    cJSON_InitHooks(&hooks);
    ESP_ERROR_CHECK(kfb_core_init());

    init_flags_t f = {0};
    f.storage = step("storage (NVS + LittleFS)", kfb_storage_init());
    step("identity", kfb_identity_init());
    kfb_i18n_init();

    bool i2c = step("I2C bus", kfb_hw_i2c_init());
    f.display = step("display (GC9A01 + LVGL)", kfb_display_init());
    f.battery = step("battery ADC", kfb_battery_init());
    if (f.storage && f.battery) {
        kfb_power_boot_guard(f.display);   /* empty battery: sleeps again here */
    }
    f.touch = i2c && step("touch (CST816S)", kfb_touch_init(f.display ? kfb_display_get() : NULL));
    f.imu = i2c && step("IMU (QMI8658)", kfb_imu_init());
    f.net = step("network stack", kfb_net_init());
    if (f.storage) {
        kfb_zone_apply_saved();   /* device time zone (Settings), default Istanbul */
    }
    kfb_status_write(write_flags, &f);
    kfb_timers_init();
    /* Internet feeds: caches first (shown offline), one shared schedule. */
    kfb_weather_init();
    kfb_market_init();
    kfb_stocks_init();
    kfb_prayer_init();
    kfb_news_init();
    kfb_daily_init();
    kfb_pet_init();   /* after the clock: RTC-less, so the off time is added after the first sync */

    if (f.display) {
        kfb_test_screen_create();   /* phase-1 test screen, kept for `ui test` */
        kfb_home_create();
        kfb_app_stubs_register();
        kfb_app_touchcal_register();
        if (step("navigation", kfb_nav_init(kfb_home_screen()))) {
            kfb_nav_home();          /* also applies saved brightness / power saver */
            if (f.storage && kfb_setup_needed()) {
                kfb_nav_open("setup");   /* first boot or after a factory reset */
            }
        } else {
            kfb_home_show();
            kfb_backlight_set(80);
        }
    }
    if (f.net) {
        step("time service", kfb_time_service_start());
        step("data feeds (weather, market, news, daily)", kfb_feed_start());
    }

    if (f.storage) {
        uint32_t seq = 0;
        esp_err_t err = kfb_fs_stress_check(&seq);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "stress file intact, last write #%lu", (unsigned long)seq);
        } else if (err != ESP_ERR_NOT_FOUND) {
            ESP_LOGE(TAG, "stress file damaged: %s", esp_err_to_name(err));
        }
    }

    xTaskCreatePinnedToCore(svc_task, "svc", 4096, (void *)(intptr_t)f.battery, 3, NULL, 0);
    if (f.display) {
        vTaskDelay(pdMS_TO_TICKS(1200));   /* first battery reading for the power manager */
        step("power manager", kfb_power_start());
    }
    if (f.storage) {
        step("long-run log", kfb_soak_start());   /* boot row + new crash reports */
    }

    esp_timer_handle_t stable_timer;
    const esp_timer_create_args_t targs = {.callback = on_stable, .name = "stable"};
    if (esp_timer_create(&targs, &stable_timer) == ESP_OK) {
        esp_timer_start_once(stable_timer, 60ULL * 1000 * 1000);
    }

    if (step("console", kfb_diag_console_init())) {
        kfb_console_register();
        kfb_sleep_test_report_last();
        printf("\nKanguru Fridge Buddy phase 9 - %s\nType 'help' for the test commands.\n\n", kfb_serial());
        kfb_diag_console_start();
    }

    /* `sleep boot <s>` armed before a power cycle: measure sleep current on battery
     * without the USB console. The 15 s delay lets the current reading settle on
     * the active value first, for comparison. */
    int sleep_s = f.storage ? kfb_sleep_test_take_boot_request() : 0;
    if (sleep_s > 0) {
        ESP_LOGW(TAG, "sleep test armed: sleeping %d s in 15 s", sleep_s);
        vTaskDelay(pdMS_TO_TICKS(15000));
        kfb_sleep_test(sleep_s, true);
    }
}
