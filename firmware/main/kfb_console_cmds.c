/*
 * Phase-1 console commands. Each one maps to an acceptance test in
 * firmware/README.md. Type `help` on the serial console for the list.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "board_pins.h"
#include "kfb_battery.h"
#include "kfb_console.h"
#include "kfb_core.h"
#include "kfb_diag.h"
#include "kfb_display.h"
#include "kfb_home.h"
#include "kfb_nav.h"
#include "kfb_hw.h"
#include "kfb_i18n.h"
#include "kfb_anim.h"
#include "kfb_kanguru.h"
#include "kfb_imu.h"
#include "kfb_net.h"
#include "kfb_storage.h"
#include "kfb_test_screen.h"
#include "kfb_touch.h"
#include "kfb_days.h"
#include "kfb_notify.h"
#include "kfb_timers.h"
#include "kfb_tz.h"
#include "kfb_weather.h"
#include "kfb_market.h"
#include "kfb_news.h"
#include "kfb_daily.h"
#include "kfb_pet.h"
#include "kfb_power.h"
#include "kfb_prov.h"
#include "kfb_app_setup.h"
#include "kfb_admin.h"
#include "kfb_soak.h"
#include "kfb_stocks.h"
#include "kfb_power_math.h"
#include "kfb_app_tools.h"

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_console.h"
#include "esp_heap_caps.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include <sys/time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define ARG_IS(i, s) (argc > (i) && strcmp(argv[(i)], (s)) == 0)

static void usage(const char *text)
{
    printf("usage: %s\n", text);
}

/* ---------------- system ---------------- */

static int cmd_heap(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    kfb_diag_print_heap();
    return 0;
}

static int cmd_tasks(int argc, char **argv)
{
    uint32_t ms = argc > 1 ? (uint32_t)atoi(argv[1]) : 1000;
    if (ms < 100 || ms > 10000) {
        ms = 1000;
    }
    return kfb_diag_print_cpu(ms) == ESP_OK ? 0 : 1;
}

static int cmd_id(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    printf("serial    %s\n", kfb_serial());
    kfb_diag_print_inventory();
    printf("reset     %s (abnormal in a row: %lu)\n", kfb_core_reset_reason_str(),
           (unsigned long)kfb_core_abnormal_resets());
    printf("uptime    %lld s\n", (long long)(esp_timer_get_time() / 1000000));
    return 0;
}

static int cmd_reboot(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    printf("rebooting\n");
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_restart();
    return 0;
}

/* ---------------- i2c ---------------- */

static int cmd_i2c(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    uint8_t found[16];
    int n = kfb_hw_i2c_scan(found, 16);
    printf("%d device(s):", n);
    bool touch = false, imu = false;
    for (int i = 0; i < n && i < 16; i++) {
        printf(" 0x%02X", found[i]);
        touch |= found[i] == KFB_ADDR_CST816S;
        imu |= found[i] == KFB_ADDR_QMI8658_A || found[i] == KFB_ADDR_QMI8658_B;
    }
    printf("\nCST816S (0x15): %s\n", touch ? "found" : "not found - touch the screen while scanning, it sleeps when idle");
    printf("QMI8658 (0x6B/0x6A): %s\n", imu ? "found" : "not found");
    return 0;
}

/* ---------------- imu ---------------- */

static const char *int_pin(bool drives3, bool drives4, bool idle3, bool idle4)
{
    bool on3 = drives3 && !idle3;
    bool on4 = drives4 && !idle4;
    if (on3 && !on4) {
        return "GPIO3";
    }
    if (on4 && !on3) {
        return "GPIO4";
    }
    return on3 ? "both?" : "not detected";
}

static int cmd_imu(int argc, char **argv)
{
    if (!kfb_imu_ok()) {
        printf("IMU not available\n");
        return 1;
    }
    if (argc == 1 || ARG_IS(1, "read")) {
        kfb_imu_sample_t s;
        if (kfb_imu_read(&s) != ESP_OK) {
            printf("read failed\n");
            return 1;
        }
        float roll, pitch;
        kfb_imu_roll_pitch(&s, &roll, &pitch);
        printf("acc  %+.3f %+.3f %+.3f g\n", s.ax, s.ay, s.az);
        printf("gyro %+.2f %+.2f %+.2f dps\n", s.gx, s.gy, s.gz);
        printf("roll %+.1f  pitch %+.1f deg   temp %.1f C\n", roll, pitch, s.temp_c);
        printf("addr 0x%02X  revision 0x%02X\n", kfb_imu_address(), kfb_imu_revision());
        return 0;
    }
    if (ARG_IS(1, "probe")) {
        kfb_imu_pin_report_t r;
        if (kfb_imu_pin_probe(&r) != ESP_OK) {
            printf("probe failed\n");
            return 1;
        }
        const char *i1 = int_pin(r.int1_drives_gpio3, r.int1_drives_gpio4, r.idle_driven_gpio3, r.idle_driven_gpio4);
        const char *i2 = int_pin(r.int2_drives_gpio3, r.int2_drives_gpio4, r.idle_driven_gpio3, r.idle_driven_gpio4);
        printf("idle driven: GPIO3=%d GPIO4=%d (expected 0 0)\n", r.idle_driven_gpio3, r.idle_driven_gpio4);
        printf("INT1 -> %s (board_pins.h says GPIO%d)\n", i1, KFB_PIN_IMU_INT1);
        printf("INT2 -> %s (board_pins.h says GPIO%d)\n", i2, KFB_PIN_IMU_INT2);
        return 0;
    }
    if (ARG_IS(1, "edges")) {
        uint32_t ms = argc > 2 ? (uint32_t)atoi(argv[2]) : 2000;
        uint32_t e3 = 0, e4 = 0;
        kfb_imu_edge_count(ms, &e3, &e4);
        /* Each pulse is two edges (any-edge counting). */
        float hz3 = (e3 / 2.0f) * 1000.0f / (float)ms;
        float hz4 = (e4 / 2.0f) * 1000.0f / (float)ms;
        printf("edges in %lu ms: GPIO3=%lu GPIO4=%lu\n", (unsigned long)ms, (unsigned long)e3, (unsigned long)e4);
        printf("GPIO3 = INT2: %.1f pulses/s  %s\n", hz3,
               hz3 > 50.0f ? "-> data-ready signal, one pulse per new sample (expected, even when still)"
                           : "-> no data-ready pulses");
        printf("GPIO4 = INT1: %.1f pulses/s  %s\n", hz4,
               e4 == 0 ? "-> no event assigned to INT1 yet (expected in phase 1)" : "-> unexpected activity");
        return 0;
    }
    if (ARG_IS(1, "on") || ARG_IS(1, "off")) {
        kfb_imu_set_enabled(ARG_IS(1, "on"));
        return 0;
    }
    usage("imu [read|probe|edges <ms>|on|off]");
    return 1;
}

/* ---------------- battery ---------------- */

static int cmd_bat(int argc, char **argv)
{
    if (argc == 1) {
        printf("battery %lu mV  (correction %.4f, eFuse ADC calibration %s, log %s)\n",
               (unsigned long)kfb_battery_read_mv(), kfb_battery_correction(),
               kfb_battery_adc_calibrated() ? "yes" : "no", kfb_battery_log_enabled() ? "on" : "off");
        return 0;
    }
    if (ARG_IS(1, "cal") && argc > 2) {
        uint32_t mv = (uint32_t)atoi(argv[2]);
        esp_err_t err = kfb_battery_calibrate(mv);
        printf("%s, now %lu mV\n", err == ESP_OK ? "saved" : esp_err_to_name(err),
               (unsigned long)kfb_battery_read_mv());
        return err == ESP_OK ? 0 : 1;
    }
    if (ARG_IS(1, "log") && argc > 2) {
        if (ARG_IS(2, "on") || ARG_IS(2, "off")) {
            kfb_battery_log_enable(ARG_IS(2, "on"));
            printf("battery log %s (one line per minute to /data/batlog.csv)\n", argv[2]);
            return 0;
        }
        if (ARG_IS(2, "clear")) {
            kfb_battery_log_clear();
            printf("log cleared\n");
            return 0;
        }
        if (ARG_IS(2, "dump")) {
            FILE *f = fopen(KFB_FS_BASE "/batlog.csv", "r");
            if (!f) {
                printf("no log\n");
                return 1;
            }
            char line[64];
            printf("uptime_s,epoch,mv\n");
            while (fgets(line, sizeof(line), f)) {
                fputs(line, stdout);
            }
            fclose(f);
            return 0;
        }
    }
    usage("bat [cal <mV>|log on|off|clear|dump]");
    return 1;
}

/* ---------------- touch ---------------- */

static int cmd_touch(int argc, char **argv)
{
    int seconds = argc > 1 ? atoi(argv[1]) : 10;
    if (seconds < 1 || seconds > 120) {
        seconds = 10;
    }
    kfb_status_t st;
    kfb_status_get(&st);
    if (!st.touch_ok) {
        printf("touch not available\n");
        return 1;
    }
    printf("printing raw touch points for %d s\n", seconds);
    int64_t end = esp_timer_get_time() + (int64_t)seconds * 1000000;
    kfb_touch_state_t last = {0};
    while (esp_timer_get_time() < end) {
        kfb_touch_state_t now;
        if (st.display_ok && !kfb_display_is_sleeping()) {
            kfb_touch_get(&now);   /* LVGL task is sampling */
        } else {
            kfb_touch_poll(&now);  /* nobody else is sampling */
        }
        if (now.pressed != last.pressed || (now.pressed && (now.x != last.x || now.y != last.y))) {
            printf("%s x=%3d y=%3d  presses=%lu int=%lu i2c_err=%lu\n", now.pressed ? "DOWN" : "UP  ",
                   now.x, now.y, (unsigned long)now.press_count, (unsigned long)now.int_count,
                   (unsigned long)now.read_errors);
            last = now;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return 0;
}

/* ---------------- lcd ---------------- */

static int cmd_lcd(int argc, char **argv)
{
    kfb_status_t st;
    kfb_status_get(&st);
    if (!st.display_ok) {
        printf("display not available\n");
        return 1;
    }
    if (ARG_IS(1, "bl") && argc > 2) {
        kfb_backlight_set((uint8_t)atoi(argv[2]));
        return 0;
    }
    if (ARG_IS(1, "sleep")) {
        kfb_display_sleep(true);
        return 0;
    }
    if (ARG_IS(1, "wake")) {
        kfb_display_sleep(false);
        return 0;
    }
    if (ARG_IS(1, "anim") && argc > 2) {
        kfb_test_screen_set_anim(ARG_IS(2, "on"));
        return 0;
    }
    if (ARG_IS(1, "fps")) {
        printf("%lu fps (animation %s, SPI %d MHz)\n", (unsigned long)kfb_test_screen_fps(),
               kfb_test_screen_anim() ? "on" : "off", CONFIG_KFB_LCD_PCLK_MHZ);
        return 0;
    }
    usage("lcd [bl <0-100>|sleep|wake|anim on|off|fps]");
    return 1;
}

/* ---------------- fs ---------------- */

static int cmd_fs(int argc, char **argv)
{
    if (argc == 1 || ARG_IS(1, "info")) {
        size_t total = 0, used = 0;
        if (kfb_fs_info(&total, &used) != ESP_OK) {
            printf("filesystem not mounted\n");
            return 1;
        }
        printf("LittleFS %u / %u KB used\n", (unsigned)(used / 1024), (unsigned)(total / 1024));
        return 0;
    }
    if (ARG_IS(1, "check")) {
        uint32_t seq = 0;
        esp_err_t err = kfb_fs_stress_check(&seq);
        if (err == ESP_OK) {
            printf("stress file OK, last complete write #%lu\n", (unsigned long)seq);
        } else {
            printf("stress file: %s\n", esp_err_to_name(err));
        }
        return err == ESP_OK ? 0 : 1;
    }
    if (ARG_IS(1, "stress")) {
        int n = argc > 2 ? atoi(argv[2]) : 500;
        uint32_t seq = 0;
        kfb_fs_stress_check(&seq);
        printf("writing %d atomic records - pull the power at any moment, then run `fs check` after boot\n", n);
        for (int i = 0; i < n; i++) {
            seq++;
            if (kfb_fs_stress_write(seq) != ESP_OK) {
                printf("write #%lu failed\n", (unsigned long)seq);
                return 1;
            }
            if (seq % 25 == 0) {
                printf("#%lu\n", (unsigned long)seq);
            }
            vTaskDelay(pdMS_TO_TICKS(2)); /* let the idle task run: task watchdog */
        }
        printf("done, last #%lu\n", (unsigned long)seq);
        return 0;
    }
    usage("fs [info|stress <n>|check]");
    return 1;
}

/* ---------------- wifi ---------------- */

static const char *reason_hint(uint8_t r)
{
    switch (r) {
    case 15:
    case 204:
        return "-> key exchange failed: the password is most likely wrong";
    case 2:
        return "-> router never answered the auth frame: TX power too high for this board, weak link"
               " or MAC blocked. Check: wifi show (TX power), wifi mac test";
    case 202:
    case 205:
    case 209:
        return "-> router rejected authentication: WPA3/PMF mismatch, MAC filter or client limit";
    case 201:
        return "-> network not found: check the SSID and that it is a 2.4 GHz network";
    case 210:
    case 211:
        return "-> security mode not supported";
    case 212:
        return "-> signal too weak";
    default:
        return "";
    }
}

static int cmd_wifi(int argc, char **argv)
{
    if (ARG_IS(1, "set") && argc > 2) {
        esp_err_t err = kfb_net_set_credentials(argv[2], argc > 3 ? argv[3] : "");
        printf("%s\n", err == ESP_OK ? "saved to NVS" : esp_err_to_name(err));
        return err == ESP_OK ? 0 : 1;
    }
    if (argc == 1 || ARG_IS(1, "status") || ARG_IS(1, "show")) {
        char ssid[33] = "";
        kfb_net_get_ssid(ssid, sizeof(ssid));
        uint8_t r = kfb_net_last_reason();
        printf("ssid       '%s' (%d chars)\n", ssid, (int)strlen(ssid));
        printf("password   %d chars stored (compare with the real length)\n", kfb_net_password_length());
        printf("security   %s\n", kfb_net_wpa2_only() ? "WPA2 only" : "auto (WPA3 if offered, WPA2 fallback)");
        printf("connected  %s, rssi %d dBm, clock %s\n", kfb_net_connected() ? "yes" : "no", kfb_net_rssi(),
               kfb_time_valid() ? "set" : "not set");
        uint8_t mac[6];
        kfb_net_get_mac(mac);
        int q = kfb_net_tx_power_qdbm();
        printf("mac        %02x:%02x:%02x:%02x:%02x:%02x%s\n", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
               mac[0] & 0x02 ? " (test MAC, this boot only)" : " (factory)");
        printf("tx power   max %.2f dBm (%s)\n", q / 4.0f,
               kfb_net_tx_power_overridden() ? "override, 'wifi txpower default' for board value" : "board default");
        printf("last error reason %u %s %s\n", r, kfb_net_reason_str(r), reason_hint(r));
        return 0;
    }
    if (ARG_IS(1, "txpower") && argc > 2) {
        int q = ARG_IS(2, "default") ? 0 : (int)(atof(argv[2]) * 4.0f + 0.5f);
        esp_err_t err = kfb_net_set_tx_power_qdbm(q);
        if (err == ESP_OK) {
            printf("max TX power: %.2f dBm (%s, saved)\n", kfb_net_tx_power_qdbm() / 4.0f,
                   q ? "override" : "board default");
        } else {
            printf("use 2..20 dBm or 'default'\n");
        }
        return err == ESP_OK ? 0 : 1;
    }
    if (ARG_IS(1, "mac") && argc > 2) {
        kfb_net_set_test_mac(ARG_IS(2, "test"));
        uint8_t mac[6];
        kfb_net_get_mac(mac);
        printf("next connection uses %02x:%02x:%02x:%02x:%02x:%02x%s\n", mac[0], mac[1], mac[2], mac[3], mac[4],
               mac[5], ARG_IS(2, "test") ? " (random test MAC, until reboot)" : " (factory)");
        return 0;
    }
    if (ARG_IS(1, "on") || ARG_IS(1, "off")) {
        kfb_net_set_enabled(ARG_IS(1, "on"));
        printf("Wi-Fi features %s (same as the quick settings switch)\n", argv[1]);
        return 0;
    }
    if (ARG_IS(1, "mode") && argc > 2) {
        bool wpa2 = ARG_IS(2, "wpa2");
        kfb_net_set_wpa2_only(wpa2);
        printf("security mode: %s\n", wpa2 ? "WPA2 only" : "auto");
        return 0;
    }
    if (ARG_IS(1, "scan")) {
        kfb_ap_t aps[20];
        int n = kfb_net_scan(aps, 20);
        if (n < 0) {
            printf("scan failed\n");
            return 1;
        }
        char mine[33] = "";
        kfb_net_get_ssid(mine, sizeof(mine));
        printf("%-32s %5s %3s  %s\n", "ssid", "rssi", "ch", "security");
        for (int i = 0; i < n; i++) {
            printf("%-32s %5d %3u  %s%s\n", aps[i].ssid, aps[i].rssi, aps[i].channel, aps[i].auth,
                   strcmp(aps[i].ssid, mine) == 0 ? "   <- saved network" : "");
        }
        return 0;
    }
    if (ARG_IS(1, "test")) {
        int64_t t0 = esp_timer_get_time();
        esp_err_t err = kfb_net_session_begin(15000);
        if (err != ESP_OK) {
            uint8_t r = kfb_net_last_reason();
            printf("connect failed: %s, reason %u %s\n%s\n", esp_err_to_name(err), r, kfb_net_reason_str(r),
                   reason_hint(r));
            return 1;
        }
        int64_t t1 = esp_timer_get_time();
        printf("connected in %lld ms, rssi %d dBm\n", (long long)((t1 - t0) / 1000), kfb_net_rssi());

        err = kfb_time_sync(10000);
        int64_t t2 = esp_timer_get_time();
        time_t now = time(NULL);
        struct tm tm_now;
        localtime_r(&now, &tm_now);
        char buf[32];
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm_now);
        printf("ntp %s in %lld ms, local time %s\n", err == ESP_OK ? "ok" : esp_err_to_name(err),
               (long long)((t2 - t1) / 1000), buf);

        float temp = 0;
        err = kfb_net_weather_probe(&temp);
        int64_t t3 = esp_timer_get_time();
        if (err == ESP_OK) {
            printf("open-meteo: Erzin %.1f C (%lld ms)\n", temp, (long long)((t3 - t2) / 1000));
        } else {
            printf("open-meteo failed: %s\n", esp_err_to_name(err));
        }
        kfb_net_session_end();
        printf("session closed, total %lld ms, Wi-Fi off\n", (long long)((esp_timer_get_time() - t0) / 1000));
        return err == ESP_OK ? 0 : 1;
    }
    if (ARG_IS(1, "loop")) {
        int n = argc > 2 ? atoi(argv[2]) : 50;
        size_t start = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
        int ok = 0;
        for (int i = 1; i <= n; i++) {
            esp_err_t err = kfb_net_session_begin(15000);
            if (err == ESP_OK) {
                ok++;
            }
            kfb_net_session_end();
            vTaskDelay(pdMS_TO_TICKS(500));
            printf("%3d/%d %s  internal free %u\n", i, n, err == ESP_OK ? "ok  " : "FAIL",
                   (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
        }
        size_t end = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
        printf("%d/%d connected, internal heap change %d bytes\n", ok, n, (int)end - (int)start);
        return 0;
    }
    usage("wifi [show|scan|set <ssid> [pass]|mode auto|wpa2|txpower <dBm>|default|mac test|default|test|loop <n>]");
    return 1;
}

/* ---------------- sleep ---------------- */

#define SLEEP_NS  "kfb_cfg"
#define SLEEP_KEY "sleep_boot"

/* Breadcrumbs in NVS: if the board hangs, the next boot reports where.
 * (RTC memory would not survive the RESET button on this board.) */
#define STAGE_KEY      "slp_stage"
#define STAGE_NONE     0
#define STAGE_SLEEPING 1
#define STAGE_WOKE     2

static void stage(uint32_t s)
{
    kfb_nvs_set_u32(SLEEP_NS, STAGE_KEY, s);
}

static const char *cause_str(esp_sleep_wakeup_cause_t c)
{
    switch (c) {
    case ESP_SLEEP_WAKEUP_TIMER: return "timer";
    case ESP_SLEEP_WAKEUP_GPIO:  return "touch (GPIO5)";
    case ESP_SLEEP_WAKEUP_UNDEFINED: return "none (sleep was rejected)";
    default: return "other";
    }
}

/* Shared with main.c: light sleep with screen, Wi-Fi and IMU off. */
void kfb_sleep_test(int seconds, bool touch_wake)
{
    kfb_status_t st;
    kfb_status_get(&st);

    printf("[1/4] stopping Wi-Fi, screen and IMU\n");
    for (int i = 0; i < 30 && kfb_net_session_busy(); i++) {
        if (i == 0) {
            printf("      waiting for the background Wi-Fi session to finish\n");
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    kfb_net_session_end();
    bool screen_was_on = st.display_ok && !kfb_display_is_sleeping();
    if (screen_was_on) {
        kfb_display_sleep(true);
    }
    if (st.imu_ok) {
        kfb_imu_set_enabled(false);
    }

    esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
    bool touch_armed = false;
    if (touch_wake && st.touch_ok) {
        int level = kfb_touch_sleep_prepare();
        if (level == 0) {
            printf("      touch INT is low (finger on the screen?): touch wake skipped, timer only\n");
            kfb_touch_sleep_resume();
        } else {
            esp_sleep_enable_gpio_wakeup();
            touch_armed = true;
        }
    }

    printf("[2/4] light sleep %d s, wake: timer%s\n", seconds, touch_armed ? " or touch" : "");
    stage(STAGE_SLEEPING);
    fflush(stdout);
    uart_wait_tx_idle_polling(CONFIG_ESP_CONSOLE_UART_NUM);

    int64_t t0 = esp_timer_get_time();
    esp_err_t err = esp_light_sleep_start();
    int64_t slept_ms = (esp_timer_get_time() - t0) / 1000;
    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();

    stage(STAGE_WOKE);
    printf("[3/4] woke after %lld ms, cause: %s%s%s\n", (long long)slept_ms, cause_str(cause),
           err == ESP_OK ? "" : ", error ", err == ESP_OK ? "" : esp_err_to_name(err));
    fflush(stdout);

    if (touch_armed) {
        kfb_touch_sleep_resume();
    }
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    if (st.imu_ok) {
        kfb_imu_set_enabled(true);
    }
    if (screen_was_on) {
        kfb_display_sleep(false);
    }
    stage(STAGE_NONE);
    printf("[4/4] screen and sensors restored\n");
}

void kfb_sleep_test_report_last(void)
{
    uint32_t s = STAGE_NONE;
    if (kfb_nvs_get_u32(SLEEP_NS, STAGE_KEY, &s) != ESP_OK || s == STAGE_NONE) {
        return;
    }
    if (s == STAGE_SLEEPING) {
        printf("\n!! previous sleep test: entered light sleep and never came back (stage 2/4)\n");
    } else {
        printf("\n!! previous sleep test: woke up but did not finish restoring (stage 3/4)\n");
    }
    stage(STAGE_NONE);
}

/* Returns the seconds requested by `sleep boot <s>` and clears the request. */
int kfb_sleep_test_take_boot_request(void)
{
    uint32_t s = 0;
    if (kfb_nvs_get_u32(SLEEP_NS, SLEEP_KEY, &s) != ESP_OK || s == 0) {
        return 0;
    }
    kfb_nvs_set_u32(SLEEP_NS, SLEEP_KEY, 0);
    return (int)s;
}

static int cmd_sleep(int argc, char **argv)
{
    if (ARG_IS(1, "boot")) {
        int s = argc > 2 ? atoi(argv[2]) : 120;
        if (s < 10 || s > 3600) {
            s = 120;
        }
        kfb_nvs_set_u32(SLEEP_NS, SLEEP_KEY, (uint32_t)s);
        printf("armed: on the next boot the device waits 15 s, then sleeps %d s.\n"
               "Unplug USB, power from the battery through the ammeter, read the current.\n", s);
        return 0;
    }
    int seconds = argc > 1 ? atoi(argv[1]) : 30;
    if (seconds < 1 || seconds > 3600) {
        seconds = 30;
    }
    bool timer_only = ARG_IS(2, "timer");
    kfb_sleep_test(seconds, !timer_only);
    return 0;
}

/* ---------------- phase 2: ui, kanguru, time, lang ---------------- */

static int cmd_ui(int argc, char **argv)
{
    if (ARG_IS(1, "home")) {
        kfb_nav_home();
        return 0;
    }
    if (ARG_IS(1, "test")) {
        kfb_nav_show_external(kfb_test_screen_obj());
        return 0;
    }
    usage("ui home|test");
    return 1;
}

static int cmd_kanguru(int argc, char **argv)
{
    if (argc == 1) {
        if (kfb_display_lock(500)) {
            printf("mood %s, animation %u fps, %lu frames, %lu touch interactions\n",
                   kfb_kanguru_mood_name(kfb_kanguru_mood()), kfb_anim_fps(),
                   (unsigned long)kfb_anim_frame_count(), (unsigned long)kfb_kanguru_interactions());
            kfb_display_unlock();
        }
        return 0;
    }
    if (ARG_IS(1, "mood") && argc > 2) {
        if (ARG_IS(2, "auto")) {
            kfb_home_set_auto_mood(true);
            printf("auto mood: from the mood state (see `pet`)\n");
            return 0;
        }
        kfb_mood_t m;
        if (!kfb_kanguru_mood_from_name(argv[2], &m)) {
            usage("kanguru mood happy|sleepy|surprised|sad|angry|curious|auto");
            return 1;
        }
        kfb_home_set_auto_mood(false);
        if (kfb_display_lock(500)) {
            kfb_kanguru_set_mood(m);
            kfb_display_unlock();
        }
        return 0;
    }
    if (ARG_IS(1, "play") && argc > 2) {
        static const struct {
            const char *name;
            kfb_kg_action_t action;
        } acts[] = {
            {"blink", KFB_KG_BLINK}, {"look", KFB_KG_LOOK}, {"jump", KFB_KG_JUMP},
            {"ear", KFB_KG_EAR_TWITCH}, {"tap", KFB_KG_REACT_TAP}, {"hold", KFB_KG_REACT_HOLD},
            {"yawn", KFB_KG_YAWN}, {"present", KFB_KG_PRESENT},
        };
        static const struct {
            const char *name;
            kfb_kg_zone_t zone;
        } zones[] = {{"head", KFB_KG_ZONE_HEAD}, {"nose", KFB_KG_ZONE_NOSE}, {"cheek", KFB_KG_ZONE_CHEEK},
                     {"body", KFB_KG_ZONE_BODY}};
        for (size_t i = 0; i < sizeof(zones) / sizeof(zones[0]); i++) {
            if (strcmp(argv[2], zones[i].name) == 0) {
                if (kfb_display_lock(500)) {
                    kfb_kanguru_poke(zones[i].zone);
                    kfb_display_unlock();
                }
                return 0;
            }
        }
        for (size_t i = 0; i < sizeof(acts) / sizeof(acts[0]); i++) {
            if (strcmp(argv[2], acts[i].name) == 0) {
                if (kfb_display_lock(500)) {
                    kfb_kanguru_play(acts[i].action);
                    kfb_display_unlock();
                }
                return 0;
            }
        }
        usage("kanguru play blink|look|jump|ear|tap|hold|yawn|present|head|nose|cheek|body");
        return 1;
    }
    if (ARG_IS(1, "fps") && argc > 2) {
        int fps = atoi(argv[2]);
        if (kfb_display_lock(500)) {
            kfb_anim_set_fps((uint8_t)(fps < 0 ? 0 : fps));
            kfb_display_unlock();
        }
        printf("animation %d fps%s\n", fps, fps == 0 ? " (paused)" : "");
        return 0;
    }
    usage("kanguru [mood <name>|auto] [play <action>] [fps <0-50>]");
    return 1;
}

static int cmd_time(int argc, char **argv)
{
    if (ARG_IS(1, "set") && argc > 3) {
        struct tm t = {0};
        int y, mo, d, h, mi, sec = 0;
        if (sscanf(argv[2], "%d-%d-%d", &y, &mo, &d) != 3 || sscanf(argv[3], "%d:%d:%d", &h, &mi, &sec) < 2 ||
            y < 2024 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59) {
            usage("time set YYYY-MM-DD HH:MM[:SS]   (local time, Europe/Istanbul)");
            return 1;
        }
        t.tm_year = y - 1900;
        t.tm_mon = mo - 1;
        t.tm_mday = d;
        t.tm_hour = h;
        t.tm_min = mi;
        t.tm_sec = sec;
        t.tm_isdst = -1;
        struct timeval tv = {.tv_sec = mktime(&t), .tv_usec = 0};
        settimeofday(&tv, NULL);
        kfb_home_refresh();
    }
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    char buf[40];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
    const char *sync = kfb_net_sync_state() == KFB_SYNC_OK ? "synced (NTP)"
                     : kfb_net_sync_state() == KFB_SYNC_FAILED ? "last NTP sync failed"
                     : "not synced";
    printf("%s  %s, %s\n", buf, kfb_time_valid() ? "valid" : "NOT SET", sync);
    return 0;
}

static int cmd_lang(int argc, char **argv)
{
    if (ARG_IS(1, "tr") || ARG_IS(1, "en")) {
        kfb_i18n_set_lang(ARG_IS(1, "tr") ? KFB_LANG_TR : KFB_LANG_EN);
        kfb_home_refresh();
    } else if (argc > 1) {
        usage("lang tr|en");
        return 1;
    }
    printf("language: %s\n", kfb_i18n_lang() == KFB_LANG_TR ? "tr" : "en");
    return 0;
}

/* ---------------- phase 3: navigation ---------------- */

static int cmd_nav(int argc, char **argv)
{
    if (argc == 1) {
        printf("at: %s, quick settings %s\n", kfb_nav_where(), kfb_quick_is_open() ? "open" : "closed");
        return 0;
    }
    if (ARG_IS(1, "home")) {
        kfb_nav_home();
    } else if (ARG_IS(1, "menu")) {
        kfb_nav_menu();
    } else if (ARG_IS(1, "back")) {
        kfb_nav_back();
    } else if (ARG_IS(1, "quick")) {
        kfb_quick_open();
    } else if (ARG_IS(1, "open") && argc > 2) {
        if (!kfb_nav_open(argv[2])) {
            printf("unknown app '%s'\n", argv[2]);
            return 1;
        }
    } else if (ARG_IS(1, "log") && argc > 2) {
        kfb_nav_set_gesture_log(ARG_IS(2, "on"));
        printf("gesture log %s\n", argv[2]);
    } else if (ARG_IS(1, "apps")) {
        for (int i = 0; i < kfb_app_count(); i++) {
            const kfb_app_t *a = kfb_app_at(i);
            printf("%-10s %-16s%s%s\n", a->id, a->name_en, (a->flags & KFB_APP_HIDDEN) ? " hidden" : "",
                   kfb_fav_is(a) ? " favorite" : "");
        }
    } else {
        usage("nav [home|menu|back|quick|open <id>|apps|log on|off]");
        return 1;
    }
    return 0;
}

static int cmd_fav(int argc, char **argv)
{
    if (argc == 1 || ARG_IS(1, "list")) {
        for (int i = 0; i < kfb_fav_count(); i++) {
            printf("%d. %s\n", i + 1, kfb_fav_at(i)->id);
        }
        if (kfb_fav_count() == 0) {
            printf("no favorites\n");
        }
        return 0;
    }
    const kfb_app_t *a = argc > 2 ? kfb_app_find(argv[2]) : NULL;
    if (!a) {
        usage("fav [list|add <id>|remove <id>|move <id> <position 1..n>]   (ids: nav apps)");
        return 1;
    }
    esp_err_t err = ESP_OK;
    if (kfb_display_lock(500)) {
        if (ARG_IS(1, "add") && !kfb_fav_is(a)) {
            err = kfb_fav_toggle(a);
        } else if (ARG_IS(1, "remove") && kfb_fav_is(a)) {
            err = kfb_fav_toggle(a);
        } else if (ARG_IS(1, "move") && argc > 3) {
            err = kfb_fav_move(a, atoi(argv[3]) - 1);
        }
        kfb_display_unlock();
    }
    printf("%s\n", err == ESP_OK ? "ok" : esp_err_to_name(err));
    return err == ESP_OK ? 0 : 1;
}

static int cmd_bright(int argc, char **argv)
{
    if (argc > 1) {
        int v = atoi(argv[1]);
        if (kfb_display_lock(500)) {
            kfb_quick_set_brightness((uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v));
            kfb_display_unlock();
        }
    }
    printf("brightness %u %%, power saver %s\n", kfb_quick_brightness(), kfb_quick_saver() ? "on" : "off");
    return 0;
}

static int cmd_saver(int argc, char **argv)
{
    if (ARG_IS(1, "on") || ARG_IS(1, "off")) {
        if (kfb_display_lock(500)) {
            kfb_quick_set_saver(ARG_IS(1, "on"));
            kfb_display_unlock();
        }
    }
    printf("power saver %s (animation %s fps, brightness cap 40 %%)\n", kfb_quick_saver() ? "on" : "off",
           kfb_quick_saver() ? "12" : "24");
    return 0;
}


/* ---------------- phase 4: time apps ---------------- */

static void print_left(const char *what, int64_t us)
{
    int64_t s = (us + 999999) / 1000000;
    printf("%s %02lld:%02lld", what, (long long)(s / 60), (long long)(s % 60));
}

static void timer_show(void)
{
    kfb_timers_t t;
    kfb_timers_get(&t);
    int64_t now = kfb_timers_now_us();
    int64_t sw = kfb_sw_elapsed_us(&t.sw, now) / 100000;
    printf("stopwatch  %s  %lld:%02lld.%lld  laps %u\n", t.sw.running ? "running" : "stopped", (long long)(sw / 600),
           (long long)(sw / 10 % 60), (long long)(sw % 10), t.sw.laps);
    for (int i = 0; i < t.sw.laps; i++) {
        int64_t l = kfb_sw_lap_split_us(&t.sw, i) / 100000;
        printf("  lap %2d  %lld:%02lld.%lld\n", i + 1, (long long)(l / 600), (long long)(l / 10 % 60), (long long)(l % 10));
    }
    static const char *cd_names[] = {"idle", "running", "paused", "DONE"};
    printf("countdown  %s  ", cd_names[t.cd.state]);
    print_left("left", kfb_cd_left_us(&t.cd, now));
    printf(" of %lu s (default %lu s)\n", (unsigned long)t.cd.total_s, (unsigned long)kfb_timers_cd_default_s());
    static const char *po_names[] = {"off", "work", "break"};
    printf("pomodoro   %s  %u/%u min  done %u  ", po_names[t.pomo.phase], t.pomo.work_min, t.pomo.break_min,
           t.pomo.done_work);
    print_left("left", kfb_pomo_left_us(&t.pomo, now));
    int64_t due = kfb_timers_next_due_us();
    if (due == INT64_MAX) {
        printf("\nnext due: nothing\n");
    } else {
        printf("\nnext due in %lld ms\n", (long long)((due - now) / 1000));
    }
    printf("notifications: %d queued%s, screen %s\n", kfb_notify_queued(), kfb_notify_showing() ? ", one showing" : "",
           kfb_display_is_sleeping() ? "OFF" : "on");
}

static int cmd_timer(int argc, char **argv)
{
    if (ARG_IS(1, "sw") && argc > 2) {
        if (ARG_IS(2, "start") || ARG_IS(2, "stop")) {
            kfb_timers_t t;
            kfb_timers_get(&t);
            if (t.sw.running != ARG_IS(2, "start")) {
                kfb_timers_sw_start_stop();
            }
        } else if (ARG_IS(2, "lap")) {
            printf("lap %d\n", kfb_timers_sw_lap());
        } else if (ARG_IS(2, "reset")) {
            kfb_timers_sw_reset();
        }
    } else if (ARG_IS(1, "cd") && argc > 2) {
        if (ARG_IS(2, "pause")) {
            kfb_timers_cd_pause_resume();
        } else if (ARG_IS(2, "cancel")) {
            kfb_timers_cd_cancel();
        } else if (atoi(argv[2]) > 0) {
            kfb_timers_cd_start((uint32_t)atoi(argv[2]));
        }
    } else if (ARG_IS(1, "pomo") && argc > 2) {
        if (ARG_IS(2, "start")) {
            kfb_timers_pomo_start();
        } else if (ARG_IS(2, "stop")) {
            kfb_timers_pomo_stop();
        } else if (ARG_IS(2, "set") && argc > 4) {
            kfb_timers_pomo_set((uint16_t)atoi(argv[3]), (uint16_t)atoi(argv[4]));
        }
    } else if (argc > 1) {
        usage("timer [sw start|stop|lap|reset] [cd <seconds>|pause|cancel] [pomo start|stop|set <work> <break>]");
        return 1;
    }
    timer_show();
    return 0;
}

static int cmd_notify(int argc, char **argv)
{
    char body[64] = "";
    for (int i = 1; i < argc; i++) {
        strlcat(body, argv[i], sizeof(body));
        if (i + 1 < argc) {
            strlcat(body, " ", sizeof(body));
        }
    }
    kfb_notify_post(KFB_ICON_TIMER, "Test", body[0] ? body : "Kanguru Fridge Buddy");
    printf("posted; %d queued, screen %s\n", kfb_notify_queued(), kfb_display_is_sleeping() ? "OFF (waits)" : "on");
    return 0;
}

static int cmd_cal(int argc, char **argv)
{
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    int y = argc > 1 ? atoi(argv[1]) : t.tm_year + 1900;
    int m = argc > 2 ? atoi(argv[2]) : t.tm_mon + 1;
    if (y < 1971 || y > 2199 || m < 1 || m > 12) {
        usage("cal [YYYY [MM]]   (no MM: the whole year's special days)");
        return 1;
    }
    bool tr = kfb_i18n_lang() == KFB_LANG_TR;
    for (int mo = (argc == 2 ? 1 : m); mo <= (argc == 2 ? 12 : m); mo++) {
        int dim = kfb_days_in_month(y, mo);
        for (int d = 1; d <= dim; d++) {
            kfb_day_t days[4];
            int n = kfb_days_on(y, mo, d, days, 4);
            for (int i = 0; i < n; i++) {
                char name[80];
                kfb_day_name(&days[i], tr, name, sizeof(name));
                const char *kind = days[i].flags & KFB_DAYF_HOLIDAY ? "tatil"
                                 : days[i].flags & KFB_DAYF_HALF ? "yarım"
                                 : days[i].flags & KFB_DAYF_RELIGIOUS ? "dini" : "önemli";
                printf("%04d-%02d-%02d  %-6s  %s\n", y, mo, d, kind, name);
            }
        }
    }
    printf("religious table: %d-%d\n", kfb_days_table_first_year(), kfb_days_table_last_year());
    return 0;
}

static int cmd_world(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    time_t now = time(NULL);
    for (int i = 0; i < KFB_TZ_COUNT; i++) {
        const kfb_tz_t *tz = kfb_tz_at(i);
        struct tm lt;
        int off = kfb_tz_localtime(tz, now, &lt);
        printf("%-18s %04d-%02d-%02d %02d:%02d  UTC%+d:%02d%s\n", tz->iana, lt.tm_year + 1900, lt.tm_mon + 1,
               lt.tm_mday, lt.tm_hour, lt.tm_min, off / 60, abs(off) % 60, lt.tm_isdst ? "  DST" : "");
    }
    return 0;
}

/* ---------------- phase 5: weather ---------------- */

static void weather_show(void)
{
    kfb_wx_t *d = malloc(sizeof(kfb_wx_t));
    if (!d) {
        return;
    }
    kfb_wx_status_t st;
    kfb_weather_get(d, &st);
    kfb_loc_t loc;
    kfb_weather_location(&loc);
    static const char *src[] = {"default", "list", "IP", "manual"};
    static const char *act[] = {"idle", "updating", "locating"};
    printf("location: %s (%.4f, %.4f), %s\n", loc.name, (double)loc.lat, (double)loc.lon,
           loc.source < 4 ? src[loc.source] : "?");
    char base[96] = "https://api.open-meteo.com (default)", key[64] = "";
    kfb_nvs_get_str("kfb_wx", "base", base, sizeof(base));
    bool has_key = kfb_nvs_get_str("kfb_wx", "apikey", key, sizeof(key)) == ESP_OK && key[0];
    memset(key, 0, sizeof(key));
    printf("source:   %s, API key %s\n", base, has_key ? "set" : "not set");
    printf("service:  %s, fails %u, last error %s%s%s\n", act[st.activity], st.fails,
           st.last_attempt ? esp_err_to_name(st.last_err) : "-", st.no_network ? ", Wi-Fi off / not configured" : "",
           st.ip_failed ? ", last IP lookup failed" : "");
    if (!st.has_data) {
        printf("no forecast cached\n");
        free(d);
        return;
    }
    long age = kfb_time_valid() ? (long)(time(NULL) - d->fetched_at) : -1;
    printf("data:     %s, %ld min old\n", d->loc.name, age < 0 ? -1L : age / 60);
    printf("now:      %.1f °C (feels %.1f), %s, humidity %u %%, wind %.0f km/h %s (gusts %.0f), rain %u %%, %.0f hPa\n",
           (double)d->now.temp_c, (double)d->now.feels_c, kfb_wx_code_text(d->now.code, d->now.is_day, false),
           d->now.humidity, (double)d->now.wind_kmh, kfb_wx_compass(d->now.wind_dir, false), (double)d->now.gust_kmh,
           d->now.precip_pct, (double)d->now.pressure_hpa);
    for (int i = 0; i < d->n_days; i++) {
        time_t t = (time_t)(d->day[i].date + 12 * 3600);
        struct tm tm;
        gmtime_r(&t, &tm);
        printf("  %04d-%02d-%02d  %-20s %5.1f / %5.1f °C  rain %u %%\n", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
               kfb_wx_code_text(d->day[i].code, true, false), (double)d->day[i].tmax_c, (double)d->day[i].tmin_c,
               d->day[i].precip_pct);
    }
    free(d);
}

static int cmd_weather(int argc, char **argv)
{
    if (ARG_IS(1, "update")) {
        kfb_weather_request(KFB_WX_REQ_MANUAL);
        printf("refresh requested; check again with `weather` in a few seconds\n");
        return 0;
    }
    if (ARG_IS(1, "cities")) {
        for (int i = 0; i < kfb_city_count(); i++) {
            printf("%2d %-16s%s", i, kfb_city_name(i), i % 4 == 3 ? "\n" : "");
        }
        printf("\n");
        return 0;
    }
    if (ARG_IS(1, "loc") && argc > 2) {
        kfb_loc_t loc;
        if (ARG_IS(2, "ip")) {
            kfb_weather_request_ip_location();
            printf("IP lookup requested\n");
            return 0;
        }
        if (ARG_IS(2, "set") && argc > 5) {
            memset(&loc, 0, sizeof(loc));
            loc.lat = strtof(argv[3], NULL);
            loc.lon = strtof(argv[4], NULL);
            snprintf(loc.name, sizeof(loc.name), "%s", argv[5]);
            loc.source = KFB_LOC_MANUAL;
            if (loc.lat < -90 || loc.lat > 90 || loc.lon < -180 || loc.lon > 180) {
                usage("weather loc set <lat> <lon> <name>");
                return 1;
            }
        } else {
            char *end;
            long i = strtol(argv[2], &end, 10);
            if (*end || i < 0 || i >= kfb_city_count()) {
                usage("weather loc <index from `weather cities`>|ip|set <lat> <lon> <name>");
                return 1;
            }
            kfb_city_loc((int)i, &loc);
        }
        kfb_weather_set_location(&loc);
    } else if (ARG_IS(1, "base") && argc > 2) {
        if (ARG_IS(2, "default")) {
            kfb_nvs_set_str("kfb_wx", "base", "https://api.open-meteo.com");
        } else if (strncmp(argv[2], "https://", 8) == 0 && strlen(argv[2]) < 96) {
            kfb_nvs_set_str("kfb_wx", "base", argv[2]);
        } else {
            usage("weather base https://...|default");
            return 1;
        }
    } else if (argc > 1) {
        usage("weather [update|cities|loc <index>|loc ip|loc set <lat> <lon> <name>|base <url>|default]");
        return 1;
    }
    weather_show();
    return 0;
}

/* ---------------- phases 6-7: market, news, level ---------------- */

static void feed_line(const char *name, const kfb_feed_status_t *st)
{
    static const char *act[] = {"idle", "updating", "locating"};
    printf("%s: %s, fails %u, last error %s%s\n", name, act[st->activity < 3 ? st->activity : 0], st->fails,
           st->last_attempt ? esp_err_to_name(st->last_err) : "-", st->no_network ? ", Wi-Fi off / not configured" : "");
}

static int cmd_market(int argc, char **argv)
{
    if (ARG_IS(1, "update")) {
        kfb_market_request(KFB_FEED_REQ_MANUAL);
        printf("refresh requested\n");
        return 0;
    }
    if (ARG_IS(1, "url") && argc > 2) {
        if (ARG_IS(2, "default")) {
            kfb_nvs_set_str("kfb_mk", "url", "");
        } else if (strncmp(argv[2], "https://", 8) == 0 && strlen(argv[2]) < 128) {
            kfb_nvs_set_str("kfb_mk", "url", argv[2]);
        } else {
            usage("market url https://...|default");
            return 1;
        }
    } else if (argc > 1) {
        usage("market [update|url <https://...>|url default]");
        return 1;
    }
    kfb_market_t m;
    kfb_feed_status_t st;
    kfb_market_get(&m, &st);
    char url[128] = "";
    kfb_nvs_get_str("kfb_mk", "url", url, sizeof(url));
    printf("source: %s\n", url[0] ? url : "Truncgil (default, with fallback)");
    feed_line("feed", &st);
    if (m.fetched_at) {
        char t[32];
        time_t tt = (time_t)m.source_time;
        struct tm lt;
        localtime_r(&tt, &lt);
        strftime(t, sizeof(t), "%Y-%m-%d %H:%M", &lt);
        printf("source time %s, fetched %ld min ago\n", m.source_time ? t : "?",
               kfb_time_valid() ? (long)((time(NULL) - m.fetched_at) / 60) : -1L);
    }
    for (int i = 0; i < KFB_MK_COUNT; i++) {
        const kfb_mk_price_t *p = &m.p[i];
        if (p->ok) {
            printf("  %-11s %12.4f %12.4f  %+.2f %%\n", kfb_mk_name((kfb_mk_item_t)i, false), p->buy, p->sell,
                   (double)p->change_pct);
        } else {
            printf("  %-11s --\n", kfb_mk_name((kfb_mk_item_t)i, false));
        }
    }
    return 0;
}

static int cmd_news(int argc, char **argv)
{
    if (ARG_IS(1, "update")) {
        kfb_news_request(KFB_FEED_REQ_MANUAL);
        printf("refresh requested\n");
        return 0;
    }
    if (ARG_IS(1, "src") && argc > 2) {
        int i = atoi(argv[2]);
        esp_err_t err;
        if (argc > 3 && ARG_IS(3, "off")) {
            err = kfb_news_set_source(i, "", NULL);
        } else if (argc > 4) {
            err = kfb_news_set_source(i, argv[3], argv[4]);
        } else {
            usage("news src <0-3> <name> <https://...> | news src <0-3> off");
            return 1;
        }
        printf("%s\n", err == ESP_OK ? "saved" : esp_err_to_name(err));
    } else if (argc > 1) {
        usage("news [update|src <0-3> <name> <https://url>|src <0-3> off]");
        return 1;
    }
    for (int i = 0; i < KFB_NEWS_SOURCES; i++) {
        char name[24], url[180];
        if (kfb_news_source(i, name, sizeof(name), url, sizeof(url))) {
            printf("src%d: %s  %s\n", i, name, url);
        }
    }
    kfb_news_t *d = malloc(sizeof(kfb_news_t));
    if (!d) {
        return 1;
    }
    kfb_feed_status_t st;
    kfb_news_get(d, &st);
    feed_line("feed", &st);
    for (int i = 0; i < d->count; i++) {
        time_t tt = (time_t)d->item[i].pub;
        struct tm lt;
        localtime_r(&tt, &lt);
        printf("%2d %02d.%02d %02d:%02d %-10s %s\n", i + 1, lt.tm_mday, lt.tm_mon + 1, lt.tm_hour, lt.tm_min,
               d->item[i].src < KFB_NEWS_SOURCES ? d->src_name[d->item[i].src] : "?", d->item[i].title);
    }
    free(d);
    return 0;
}

static int cmd_pet(int argc, char **argv)
{
    kfb_pet_t p;
    if (ARG_IS(1, "set") && argc > 4) {
        p.happiness = (float)atof(argv[2]);
        p.energy = (float)atof(argv[3]);
        p.attention = (float)atof(argv[4]);
    } else if (ARG_IS(1, "reset")) {
        kfb_pet_default(&p);
    } else if (argc > 1) {
        usage("pet [set <happiness> <energy> <attention>|reset]   (0-100)");
        return 1;
    }
    if (!kfb_display_lock(500)) {
        return 1;
    }
    if (argc > 1) {
        for (float *v = &p.happiness; v <= &p.attention; v++) {
            *v = *v < 0 ? 0 : *v > 100 ? 100 : *v;
        }
        kfb_pet_set(&p);
    }
    kfb_pet_get(&p);
    kfb_display_unlock();
    time_t now = time(NULL);
    struct tm lt;
    localtime_r(&now, &lt);
    kfb_pet_mood_t m = kfb_pet_mood(&p, now > 1700000000 ? lt.tm_hour : 12, kfb_daily_unseen());
    printf("happiness %.0f, energy %.0f, attention %.0f -> base mood %s\n", (double)p.happiness, (double)p.energy,
           (double)p.attention, kfb_kanguru_mood_name((kfb_mood_t)m));
    return 0;
}

static int cmd_daily(int argc, char **argv)
{
    if (ARG_IS(1, "update")) {
        kfb_daily_request(KFB_FEED_REQ_FORCE);
        printf("refresh requested\n");
        return 0;
    }
    if (ARG_IS(1, "new")) {
        kfb_daily_set_seen(false);
        printf("marked as new (home bubble shows \"!\")\n");
        return 0;
    }
    if (argc > 1) {
        usage("daily [update|new]");
        return 1;
    }
    kfb_daily_t *d = malloc(sizeof(kfb_daily_t));
    if (!d) {
        return 1;
    }
    kfb_feed_status_t st;
    kfb_daily_get(d, &st);
    feed_line("feed", &st);
    int y, mo, md;
    kfb_civil_from_days(d->day, &y, &mo, &md);
    printf("day %04d-%02d-%02d (today %s), %s\n", y, mo, md, d->day == kfb_daily_today() ? "yes" : "no",
           d->seen ? "seen" : "new");
    if (d->has_fact) {
        printf("fact %s%d: %s\n", d->fact_builtin ? "(built-in) " : "", d->fact.year, d->fact.text);
    }
    if (d->has_song) {
        printf("song #%d: %s - %s (%d), id %lu\n", d->song.rank, d->song.artist, d->song.title, d->song.year,
               (unsigned long)d->song.id);
    }
    printf("recent songs: %d\n", d->n_recent);
    free(d);
    return 0;
}

static int cmd_stocks(int argc, char **argv)
{
    if (ARG_IS(1, "set")) {
        char list[64] = "";
        for (int i = 2; i < argc; i++) {
            strlcat(list, argv[i], sizeof(list));
            strlcat(list, ",", sizeof(list));
        }
        int bad = 0;
        int n = kfb_stocks_set_symbols(list, &bad);
        printf("%d symbol(s) kept, %d rejected; refreshing\n", n, bad);
        return 0;
    }
    if (ARG_IS(1, "now")) {
        kfb_stocks_request(KFB_FEED_REQ_FORCE);
        printf("refresh requested\n");
        return 0;
    }
    kfb_stocks_t d;
    kfb_feed_status_t st;
    kfb_stocks_get(&d, &st);
    printf("source: %s; fails %u, last error %s\n", kfb_stocks_source(), st.fails,
           st.last_attempt ? esp_err_to_name(st.last_err) : "-");
    for (int i = 0; i < KFB_ST_MAX && d.s[i].sym[0]; i++) {
        const kfb_stock_t *k = &d.s[i];
        if (k->ok) {
            printf("  %-6s %10.2f  %+6.2f%%  (prev %.2f, %u points, t %lld)\n", k->sym, k->price, (double)k->change_pct,
                   k->prev_close, k->n, (long long)k->market_time);
        } else {
            printf("  %-6s --\n", k->sym);
        }
    }
    if (!d.s[0].sym[0]) {
        printf("  no symbols: admin panel > Settings > Stocks, or `stocks set THYAO ASELS`\n");
    }
    return 0;
}

static int cmd_feeds(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    int64_t now = time(NULL);
    bool clock = kfb_time_valid();
    printf("%-10s %5s %-24s %10s %10s\n", "feed", "fails", "last error", "ok ago", "tried ago");
    for (int i = 0; i < kfb_feed_count(); i++) {
        kfb_feed_t *f = kfb_feed_at(i);
        kfb_feed_status_t st;
        kfb_feed_status(f, &st);
        char ok[32] = "-", tried[32] = "-";
        if (clock && st.last_ok > 0) {
            snprintf(ok, sizeof(ok), "%lld min", (long long)((now - st.last_ok) / 60));
        }
        if (clock && st.last_attempt > 1700000000) {
            snprintf(tried, sizeof(tried), "%lld min", (long long)((now - st.last_attempt) / 60));
        }
        printf("%-10s %5u %-24s %10s %10s\n", f->name, st.fails,
               st.last_attempt ? esp_err_to_name(st.last_err) : "-", ok, tried);
    }
    uint32_t ok = 0, fail = 0;
    kfb_feed_totals(&ok, &fail);
    printf("since boot: %lu ok, %lu failed; %lu rounds without Wi-Fi / clock\n", (unsigned long)ok,
           (unsigned long)fail, (unsigned long)kfb_feed_no_session());
    return 0;
}

static int cmd_power(int argc, char **argv)
{
    if (ARG_IS(1, "cal")) {
        bool set;
        if (argc > 2 && !strcmp(argv[2], "reset")) {
            kfb_power_cal_reset();
        } else if (argc > 2) {
            esp_err_t e = kfb_power_cal_measured((uint32_t)atoi(argv[2]));
            if (e != ESP_OK) {
                printf("not set: give the battery voltage in mV measured with a multimeter (3000-4400), "
                       "within %d..%+d mV of the reading\n", KFB_CAL_MIN, KFB_CAL_MAX);
                return 1;
            }
        }
        int off = kfb_power_cal(&set);
        printf("battery calibration: %+d mV (%s)\n", off,
               set ? "set" : "not yet: it sets itself at the first full charge, or `power cal <measured mV>`");
        return 0;
    }
    if (ARG_IS(1, "watch")) {
        /* one line per second: what the battery numbers on screen come from */
        int n = argc > 2 ? atoi(argv[2]) : 60;
        n = n < 1 ? 1 : n > 3600 ? 3600 : n;
        printf("  s  reading  smoothed  %%raw %%shown  usb(raw)  state\n");
        for (int i = 0; i < n; i++) {
            kfb_status_t st;
            kfb_status_get(&st);
            kfb_power_status_t p;
            kfb_power_get(&p);
            printf("%4d  %5lu mV  %5.0f mV  %4d  %4d   %s(%s)  %s\n", i, (unsigned long)st.bat_mv,
                   (double)p.charge.mv, kfb_battery_percent((uint32_t)p.charge.mv), p.percent,
                   p.charge.usb ? "yes" : "no ", p.usb_raw ? "high" : "low ",
                   !p.charge.battery ? "no battery" : p.charge.full ? "full" : p.charge.charging ? "charging" : "battery");
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
        return 0;
    }
    if (ARG_IS(1, "off")) {
        kfb_power_off_now();
        printf("screen off (touch or `power wake`)\n");
        return 0;
    }
    if (ARG_IS(1, "wake")) {
        kfb_power_wake();
        return 0;
    }
    if (ARG_IS(1, "stay") && argc > 2) {
        int sec = atoi(argv[2]);
        kfb_power_hold_for(sec < 0 ? 0 : (uint32_t)sec);
        printf(sec > 0 ? "screen stays on for %d s\n" : "released\n", sec);
        return 0;
    }
    if (ARG_IS(1, "sleep") && argc > 2) {
        kfb_power_set_light_sleep(ARG_IS(2, "on"));
        printf("light sleep with the screen off: %s (saved)\n", kfb_power_light_sleep_enabled() ? "on" : "off");
        return 0;
    }
    if (ARG_IS(1, "usb") && argc > 2) {
        kfb_power_set_usb_sense(ARG_IS(2, "on"));
        printf("USB power sensing: %s (saved)\n", kfb_power_usb_sense_enabled() ? "on" : "off");
        return 0;
    }
    if (argc > 1) {
        usage("power [watch [s]|cal [<mV>|reset]|off|wake|stay <s>|sleep on|off|usb on|off]");
        return 1;
    }
    static const char *const scr[] = {"on", "dimmed", "off"};
    static const char *const lvl[] = {"normal", "low (30-16)", "saver (15-6)", "critical (<=5)"};
    kfb_power_status_t p;
    kfb_power_get(&p);
    printf("screen %s, idle %lu ms%s\n", scr[p.screen], (unsigned long)p.idle_ms, p.hold ? ", kept on" : "");
    printf("battery %.0f mV (smoothed), %d %% (provisional curve), level %s\n", (double)p.charge.mv, p.percent,
           lvl[p.level]);
    printf("USB power %s (raw %s, sensing %s), %s\n", p.charge.usb ? "yes" : "no", p.usb_raw ? "high" : "low",
           kfb_power_usb_sense_enabled() ? "on" : "off",
           !p.charge.battery ? "no battery reading" : p.charge.full ? "full (estimate)" : p.charge.charging ? "charging" : "on battery");
    printf("light sleep %s: %lu times, %llu s total\n", kfb_power_light_sleep_enabled() ? "on" : "off",
           (unsigned long)p.light_sleeps, (unsigned long long)(p.light_sleep_ms / 1000));
    printf("screen on while charging: %s, radio allowed: %s, feeds paused: %s\n",
           kfb_power_charge_keep_on() ? "yes" : "no", kfb_net_radio_allowed() ? "yes" : "no",
           kfb_feed_paused() ? "yes" : "no");
    return 0;
}

static void print_file(const char *path, int last)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        printf("(empty)\n");
        return;
    }
    int n = 0, c;
    while ((c = fgetc(f)) != EOF) {
        n += c == '\n';
    }
    rewind(f);
    char line[256];
    int i = 0;
    while (fgets(line, sizeof(line), f)) {
        if (i++ >= n - last) {
            fputs(line, stdout);
        }
    }
    fclose(f);
}

static int cmd_health(int argc, char **argv)
{
    if (ARG_IS(1, "clear")) {
        kfb_soak_clear();
        printf("health log cleared\n");
        return 0;
    }
    if (ARG_IS(1, "now")) {
        kfb_soak_write_now("manual");
    }
    int last = argc > 1 && atoi(argv[1]) > 0 ? atoi(argv[1]) : 12;
    kfb_soak_row_t r;
    kfb_soak_sample(&r, "");
    printf("boot #%lu, uptime %lu s; now: internal %lu (min %lu, largest %lu), psram %lu, feeds %lu ok / %lu failed\n",
           (unsigned long)r.boot, (unsigned long)r.uptime_s, (unsigned long)r.int_free, (unsigned long)r.int_min,
           (unsigned long)r.int_largest, (unsigned long)r.psram_free, (unsigned long)r.feed_ok,
           (unsigned long)r.feed_fail);
    printf("time,uptime,boot,int_free,int_min,int_largest,psram_free,fs_used,feed_ok,feed_fail,abnormal,event,bat_mv,bat_pct,usb\n");
    print_file(KFB_SOAK_LOG, last);
    return 0;
}

static int cmd_crash(int argc, char **argv)
{
    if (ARG_IS(1, "clear")) {
        kfb_soak_crash_clear();
        printf("crash reports cleared (the core dump in flash stays)\n");
        return 0;
    }
    printf("time,boot,task,pc,cause,vaddr,elf_sha,same_build,backtrace\n");
    print_file(KFB_SOAK_CRASHES, 10);
    printf("function names: xtensa-esp32s3-elf-addr2line -pfiaC -e build/kanguru_fridge_buddy.elf <pc> <backtrace>\n"
           "(same_build=1: the .elf of the running firmware; otherwise the .elf of the build that crashed)\n");
    return 0;
}

static int cmd_stress(int argc, char **argv)
{
    if (ARG_IS(1, "stop")) {
        kfb_stress_stop();
        return 0;
    }
    if ((ARG_IS(1, "nav") || ARG_IS(1, "wifi")) ) {
        uint32_t n = argc > 2 ? (uint32_t)atoi(argv[2]) : (ARG_IS(1, "nav") ? 500 : 50);
        esp_err_t err = kfb_stress_start(ARG_IS(1, "nav") ? KFB_STRESS_NAV : KFB_STRESS_WIFI, n ? n : 1);
        printf("%s\n", err == ESP_OK ? "started: progress in the log, `stress` for status, `stress stop`"
                                     : "already running");
        return 0;
    }
    if (argc > 1) {
        usage("stress [nav [N]|wifi [N]|stop]");
        return 1;
    }
    kfb_stress_t k;
    uint32_t done, total, errors;
    bool running = kfb_stress_status(&k, &done, &total, &errors);
    if (running) {
        printf("%s: %lu / %lu, %lu errors\n", k == KFB_STRESS_NAV ? "nav" : "wifi", (unsigned long)done,
               (unsigned long)total, (unsigned long)errors);
    } else {
        printf("not running\n");
    }
    return 0;
}

static int cmd_admin(int argc, char **argv)
{
    if (ARG_IS(1, "on")) {
        esp_err_t err = kfb_admin_start();
        printf("%s\n", err == ESP_OK ? "starting (see `admin`)" : esp_err_to_name(err));
        return 0;
    }
    if (ARG_IS(1, "off")) {
        kfb_admin_stop();
        return 0;
    }
    if (argc > 1) {
        usage("admin [on|off]");
        return 1;
    }
    static const char *const st[] = {"off", "starting", "on", "failed (no Wi-Fi)"};
    kfb_admin_info_t a;
    kfb_admin_get(&a);
    printf("admin panel %s", st[a.state]);
    if (a.state == KFB_ADMIN_ON) {
        printf(": http://%s.local  http://%s  (%lu requests, closes in %lu s%s)", KFB_ADMIN_HOST, a.ip,
               (unsigned long)a.requests, (unsigned long)a.left_s, a.busy ? ", busy" : "");
    }
    printf("\n");
    return 0;
}

static int cmd_setup(int argc, char **argv)
{
    if (ARG_IS(1, "start") || ARG_IS(1, "wifi")) {
        if (kfb_display_lock(500)) {
            kfb_setup_start(ARG_IS(1, "wifi"));
            kfb_display_unlock();
        }
        return 0;
    }
    if (ARG_IS(1, "stop")) {
        kfb_prov_stop();
        printf("setup network closing\n");
        return 0;
    }
    if (argc > 1) {
        usage("setup [start|wifi|stop]");
        return 1;
    }
    static const char *const st[] = {"off", "starting", "waiting for a phone", "phone joined", "testing", "ok",
                                     "failed", "error"};
    kfb_prov_info_t p;
    kfb_prov_get(&p);
    printf("wizard %s; setup network: %s", kfb_setup_needed() ? "not finished" : "finished", st[p.state]);
    if (p.state != KFB_PROV_OFF && p.ap_ssid[0]) {
        printf(" ('%s', %d phone(s))", p.ap_ssid, kfb_net_prov_clients());
    }
    if (p.ssid[0]) {
        printf(", home network '%s'", p.ssid);
    }
    if (p.state == KFB_PROV_FAILED) {
        printf(", reason %u %s", p.reason, kfb_net_reason_str(p.reason));
    }
    printf("\n");
    return 0;
}

static int cmd_level(int argc, char **argv)
{
    if (ARG_IS(1, "reset")) {
        kfb_level_reset_zero();
        printf("calibration cleared\n");
        return 0;
    }
    int n = argc > 1 && ARG_IS(1, "raw") ? 20 : 1;
    for (int i = 0; i < n; i++) {
        float x, y, z, a, b;
        int mode;
        kfb_level_debug(&x, &y, &z, &a, &b, &mode);
        printf("screen g: x %+.3f  y %+.3f  z %+.3f   %s  a %+.2f  b %+.2f\n", (double)x, (double)y, (double)z,
               mode ? "upright" : "flat", (double)a, (double)b);
        if (n > 1) {
            vTaskDelay(pdMS_TO_TICKS(250));
        }
    }
    return 0;
}

/* ---------------- registration ---------------- */

static void reg(const char *name, const char *help, esp_console_cmd_func_t fn)
{
    const esp_console_cmd_t cmd = {
        .command = name,
        .help = help,
        .hint = NULL,
        .func = fn,
    };
    esp_console_cmd_register(&cmd);
}

void kfb_console_register(void)
{
    reg("heap", "RAM / DMA / PSRAM usage", cmd_heap);
    reg("tasks", "CPU load per core and task: tasks [window_ms]", cmd_tasks);
    reg("id", "Serial number, hardware inventory, reset reason", cmd_id);
    reg("reboot", "Restart the device", cmd_reboot);
    reg("i2c", "Scan the I2C bus", cmd_i2c);
    reg("imu", "imu [read|probe|edges <ms>|on|off]", cmd_imu);
    reg("bat", "bat [cal <mV>|log on|off|clear|dump]", cmd_bat);
    reg("touch", "Print raw touch points: touch [seconds]", cmd_touch);
    reg("lcd", "lcd [bl <0-100>|sleep|wake|anim on|off|fps]", cmd_lcd);
    reg("fs", "fs [info|stress <n>|check]", cmd_fs);
    reg("wifi", "wifi [show|scan|set|on|off|mode auto|wpa2|txpower <dBm>|default|mac test|default|test|loop <n>]", cmd_wifi);
    reg("sleep", "Light sleep test: sleep [seconds] [timer] | sleep boot [seconds]", cmd_sleep);
    reg("ui", "Switch screen: ui home|test", cmd_ui);
    reg("kanguru", "kanguru [mood <name>|auto] [play blink|look|jump|ear|tap|hold|yawn|present|head|nose|cheek] [fps <n>]",
        cmd_kanguru);
    reg("admin", "Admin panel: admin [on|off]", cmd_admin);
    reg("health", "Long-run log: health [rows|now|clear]", cmd_health);
    reg("crash", "Crash reports: crash [clear]", cmd_crash);
    reg("stress", "Stress run: stress [nav [N]|wifi [N]|stop]", cmd_stress);
    reg("setup", "Setup wizard / Wi-Fi by phone: setup [start|wifi|stop]", cmd_setup);
    reg("stocks", "Stocks: show, `stocks set THYAO ASELS BIMAS`, `stocks now`", cmd_stocks);
    reg("feeds", "Data feeds: last result and error per feed", cmd_feeds);
    reg("power", "Power: power [watch [s]|cal [<mV>|reset]|off|wake|stay <s>|sleep on|off|usb on|off]", cmd_power);
    reg("pet", "Mood state: pet [set <happiness> <energy> <attention>|reset]", cmd_pet);
    reg("daily", "Daily content: daily [update|new]", cmd_daily);
    reg("time", "Show the clock or set it: time [set YYYY-MM-DD HH:MM[:SS]]", cmd_time);
    reg("lang", "Device language: lang [tr|en]", cmd_lang);
    reg("nav", "Navigation: nav [home|menu|back|quick|open <id>|apps|log on|off]", cmd_nav);
    reg("fav", "Favorites: fav [list|add <id>|remove <id>|move <id> <pos>]", cmd_fav);
    reg("bright", "Screen brightness: bright [5-100]", cmd_bright);
    reg("saver", "Power saver: saver [on|off]", cmd_saver);
    reg("timer", "Timers: timer [sw start|stop|lap|reset] [cd <s>|pause|cancel] [pomo start|stop|set <w> <b>]", cmd_timer);
    reg("notify", "Post a test notification: notify [text]", cmd_notify);
    reg("cal", "Special days: cal [YYYY [MM]]", cmd_cal);
    reg("world", "World clock times", cmd_world);
    reg("market", "Gold / currency: market [update|url <https://...>|url default]", cmd_market);
    reg("news", "News: news [update|src <0-3> <name> <url>|src <0-3> off]", cmd_news);
    reg("level", "Spirit level: level [raw|reset]", cmd_level);
    reg("weather", "Weather: weather [update|cities|loc <i>|loc ip|loc set <lat> <lon> <name>|base <url>]", cmd_weather);
}
