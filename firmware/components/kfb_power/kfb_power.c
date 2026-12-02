#include "kfb_power.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board_pins.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "kfb_battery.h"
#include "kfb_core.h"
#include "kfb_display.h"
#include "kfb_feed.h"
#include "kfb_i18n.h"
#include "kfb_imu.h"
#include "kfb_nav.h"
#include "kfb_net.h"
#include "kfb_notify.h"
#include "kfb_pet.h"
#include "kfb_storage.h"
#include "kfb_timers.h"
#include "kfb_touch.h"

static const char *TAG = "kfb_power";

#define CFG_NS          "kfb_cfg"
#define KEY_CHG_ON      "chg_on"
#define KEY_SCR_OFF     "scr_off"
#define KEY_PCT_TOP     "pct_top"   /* kfb_pct_scale top, learnt after a full charge */
#define KEY_CAL         "bat_cal"   /* offset + 1000 (mV); absent = not calibrated */
#define KEY_LSLEEP      "lsleep"
#define KEY_USBMODE     "usbsense"
#define KEY_GUARD       "pwr_guard"     /* 1 = slept to protect an empty battery */
#define TICK_MS         100
#define KEEP_AWAKE_MAX_MS  (10u * 60u * 1000u)
#define HOUSEKEEPING_US (15LL * 60 * 1000000)
#define AFTER_TIMER_WAKE_MS 1500        /* let the svc task post the notification */
#define CHARGE_ON_CAP   30              /* brightness while charging with the screen kept on */
#define CRITICAL_CAP    20

static bool tr(void)
{
    return kfb_i18n_lang() == KFB_LANG_TR;
}

static struct {
    kfb_screen_t screen;
    kfb_bat_level_t level;
    kfb_charge_t chg;
    int percent;                /* shown: kfb_pct_shown() over the smoothed voltage */
    uint32_t pct_free_until;    /* after plug / unplug: follow both ways for a while */
    int64_t activity_us;
    int64_t hold_until_us;
    int64_t awake_until_us;     /* off screen, awake (after a timer wake) */
    uint32_t last_int;
    uint32_t light_sleeps;
    uint64_t light_sleep_ms;
    uint32_t empty_since;
    bool usb_raw;
    bool charge_keep_on;
    uint32_t timeout_s;   /* Settings: screen timeout, 0 = never (on USB) */
    int cal;              /* battery reading offset, mV (kfb_cal_offset) */
    int pct_top;          /* kfb_pct_scale */
    bool was_full;        /* "full" seen since plugging in */
    uint32_t top_learn_at;   /* now_s() when to learn pct_top (10 min after unplugging from full) */
    bool cal_set;
    bool light_sleep;
    bool hold;
    bool imu_was_ok;
    volatile bool wake_req, off_req;
    uint32_t idle_ms;
    uint8_t cap;
    uint8_t usb_mode;           /* 0 = sense on UART RX, 1 = off */
} s = {.light_sleep = true, .cap = 100};

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

/* ---------------- sensing ---------------- */

/* The CH343P bridge idles its TX = our UART0 RX high. Without a battery
 * that means USB; with a battery the line stays high on battery too
 * (measured 2026-11-30), so only "low" is used: surely no USB. The decision
 * itself comes from the battery voltage (kfb_charge_update). */
static bool usb_sense(void)
{
    if (s.usb_mode == 1) {
        return false;   /* console: sensing disabled (always "on battery") */
    }
    int high = 0;
    for (int i = 0; i < 5; i++) {
        high += gpio_get_level(KFB_PIN_USB_SENSE);
        esp_rom_delay_us(300);
    }
    return high >= 4;   /* incoming console bytes pull it low briefly */
}

static uint32_t now_s(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000000);
}

/* ---------------- brightness ---------------- */

static void set_cap(uint8_t cap)
{
    if (cap == s.cap) {
        return;
    }
    s.cap = cap;
    if (kfb_display_lock(200)) {
        kfb_quick_set_cap(cap);
        kfb_display_unlock();
    }
}

static void update_cap(void)
{
    uint8_t cap = 100;
    if (s.level == KFB_BAT_CRITICAL && !s.chg.usb) {
        cap = CRITICAL_CAP;
    }
    if (s.chg.usb && s.charge_keep_on && s.screen == KFB_SCREEN_ON &&
        (int64_t)(esp_timer_get_time() - s.activity_us) > (int64_t)KFB_SCREEN_OFF_MS * 1000) {
        cap = CHARGE_ON_CAP;   /* "night light" while charging and nobody touches it */
    }
    set_cap(cap);
}

/* ---------------- screen states ---------------- */

static void screen_dim(void)
{
    if (kfb_display_is_sleeping()) {   /* `lcd sleep` from the console */
        s.screen = KFB_SCREEN_DIM;
        return;
    }
    uint8_t bl = kfb_backlight_get();
    kfb_backlight_set(bl > 15 ? bl / 3 : 5);
    s.screen = KFB_SCREEN_DIM;
}

static void screen_undim(void)
{
    if (kfb_display_lock(200)) {
        kfb_quick_reapply();
        kfb_display_unlock();
    }
    s.screen = KFB_SCREEN_ON;
}

static void screen_off(void)
{
    ESP_LOGI(TAG, "screen off");
    kfb_net_set_radio_allowed(false);
    kfb_display_sleep(true);
    s.imu_was_ok = kfb_imu_ok();
    if (s.imu_was_ok) {
        kfb_imu_set_enabled(false);
    }
    if (kfb_display_lock(200)) {
        kfb_pet_save();
        kfb_display_unlock();
    }
    s.screen = KFB_SCREEN_OFF;
}

static void screen_on(bool by_touch)
{
    ESP_LOGI(TAG, "screen on%s", by_touch ? " (touch)" : "");
    if (by_touch) {
        kfb_touch_swallow_current();
    }
    if (s.imu_was_ok) {
        kfb_imu_set_enabled(true);
    }
    kfb_display_sleep(false);
    s.screen = KFB_SCREEN_ON;
    s.activity_us = esp_timer_get_time();
    s.awake_until_us = 0;
    if (kfb_display_lock(300)) {
        kfb_quick_reapply();
        if (s.chg.usb && s.chg.battery && kfb_nav_current_app() == NULL && !kfb_quick_is_open()) {
            kfb_charge_screen_show();   /* waking while charging: the charging screen first */
        }
        kfb_display_unlock();
    }
    kfb_net_set_radio_allowed(true);
    kfb_feed_kick();
}

/* ---------------- light sleep ---------------- */

static void light_sleep(void)
{
    int64_t now = esp_timer_get_time();
    int64_t due = kfb_timers_next_due_us();
    int64_t wait = HOUSEKEEPING_US;
    if (due != INT64_MAX) {
        wait = due - now;
        if (wait < 20000) {
            s.awake_until_us = now + AFTER_TIMER_WAKE_MS * 1000LL;   /* about to fire: stay up */
            return;
        }
        if (wait > HOUSEKEEPING_US) {
            wait = HOUSEKEEPING_US;
        }
    }
    int level = kfb_touch_sleep_prepare();
    if (level == 0) {
        kfb_touch_sleep_resume();   /* finger on the glass: that is a wake */
        screen_on(true);
        return;
    }
    if (level > 0) {
        esp_sleep_enable_gpio_wakeup();
    }
    esp_sleep_enable_timer_wakeup((uint64_t)wait);
    /* Typing on the serial console wakes it too (the first bytes are lost). */
    bool uart_wake = uart_set_wakeup_threshold(CONFIG_ESP_CONSOLE_UART_NUM, 3) == ESP_OK &&
                     esp_sleep_enable_uart_wakeup(CONFIG_ESP_CONSOLE_UART_NUM) == ESP_OK;
    uart_wait_tx_idle_polling(CONFIG_ESP_CONSOLE_UART_NUM);

    int64_t t0 = esp_timer_get_time();
    esp_err_t err = esp_light_sleep_start();
    int64_t slept = esp_timer_get_time() - t0;
    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();

    if (level > 0) {
        kfb_touch_sleep_resume();
    }
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    s.light_sleeps++;
    s.light_sleep_ms += (uint64_t)(slept / 1000);

    if (err != ESP_OK) {
        s.awake_until_us = esp_timer_get_time() + 2000000;   /* try again a bit later */
        return;
    }
    if (cause == ESP_SLEEP_WAKEUP_GPIO) {
        s.last_int = kfb_touch_int_events();
        screen_on(true);
    } else if (uart_wake && cause == ESP_SLEEP_WAKEUP_UART) {
        s.awake_until_us = esp_timer_get_time() + 120LL * 1000000;   /* console session */
        ESP_LOGI(TAG, "console wake: awake for 2 min (screen stays off)");
    } else {
        /* timer: a countdown is due or housekeeping; the svc task polls the
         * timers and the battery, then we sleep again */
        s.awake_until_us = esp_timer_get_time() + AFTER_TIMER_WAKE_MS * 1000LL;
    }
}

/* ---------------- protective deep sleep ---------------- */

static void deep_sleep_empty(void)
{
    ESP_LOGW(TAG, "battery empty (%.0f mV): protective deep sleep", (double)s.chg.mv);
    kfb_nvs_set_u32(CFG_NS, KEY_GUARD, 1);
    if (kfb_display_lock(300)) {
        kfb_pet_save();
        kfb_display_unlock();
    }
    kfb_display_sleep(true);
    if (kfb_imu_ok()) {
        kfb_imu_set_enabled(false);
    }
    /* Touch (INT low) or every 30 min: on wake the boot guard checks again. */
    rtc_gpio_pullup_en(KFB_PIN_TP_INT);
    rtc_gpio_pulldown_dis(KFB_PIN_TP_INT);
    esp_sleep_enable_ext1_wakeup_io(1ULL << KFB_PIN_TP_INT, ESP_EXT1_WAKEUP_ANY_LOW);
    esp_sleep_enable_timer_wakeup(30ULL * 60 * 1000000);
    gpio_deep_sleep_hold_en();   /* backlight pin stays low */
    esp_deep_sleep_start();
}

static int load_cal(bool *set)
{
    uint32_t v = 0;
    *set = kfb_nvs_get_u32(CFG_NS, KEY_CAL, &v) == ESP_OK && v >= 1000 + KFB_CAL_MIN && v <= 1000 + KFB_CAL_MAX;
    return *set ? (int)v - 1000 : 0;
}

void kfb_power_boot_guard(bool display_ok)
{
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1) {
        rtc_gpio_deinit(KFB_PIN_TP_INT);   /* back to a digital pin for the touch driver */
    }
    uint32_t g = 0;
    if (kfb_nvs_get_u32(CFG_NS, KEY_GUARD, &g) != ESP_OK || !g) {
        return;
    }
    gpio_deep_sleep_hold_dis();
    bool set;
    int off = load_cal(&set);
    uint32_t raw = kfb_battery_read_mv();
    uint32_t mv = raw >= KFB_BAT_MIN_MV ? (uint32_t)((int)raw + off) : raw;
    /* The USB line can not be trusted with a battery (it stays high), so only
     * the voltage decides: a charger lifts it over the resume level within
     * minutes, and the 30 min timer wake checks again. */
    if (mv >= KFB_EMPTY_RESUME_MV || mv < KFB_BAT_MIN_MV) {
        kfb_nvs_set_u32(CFG_NS, KEY_GUARD, 0);
        ESP_LOGI(TAG, "boot guard: resume (%lu mV)", (unsigned long)mv);
        return;
    }
    bool by_touch = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1;
    ESP_LOGW(TAG, "boot guard: still empty (%lu mV), sleeping again", (unsigned long)mv);
    if (by_touch && display_ok && kfb_display_lock(500)) {
        lv_obj_t *scr = lv_obj_create(NULL);
        lv_obj_set_style_bg_color(scr, lv_color_hex(0x000000), 0);
        lv_obj_t *l = lv_label_create(scr);
        lv_label_set_text(l, tr() ? "Pil bitti\nLütfen şarj edin" : "Battery empty\nPlease charge");
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(0xFF5A5A), 0);
        lv_obj_center(l);
        lv_screen_load(scr);
        kfb_display_unlock();
        kfb_backlight_set(30);
        vTaskDelay(pdMS_TO_TICKS(3000));
    }
    kfb_display_sleep(true);
    rtc_gpio_pullup_en(KFB_PIN_TP_INT);
    rtc_gpio_pulldown_dis(KFB_PIN_TP_INT);
    esp_sleep_enable_ext1_wakeup_io(1ULL << KFB_PIN_TP_INT, ESP_EXT1_WAKEUP_ANY_LOW);
    esp_sleep_enable_timer_wakeup(30ULL * 60 * 1000000);
    gpio_deep_sleep_hold_en();
    esp_deep_sleep_start();
}

/* ---------------- battery policy ---------------- */

static void notify(kfb_notify_level_t lvl, const char *title, const char *body)
{
    kfb_notify_t n = {.level = lvl, .icon = KFB_ICON_SETTINGS, .title = title, .body = body};
    kfb_notify_post_ex(&n);
}

static void write_bat(kfb_status_t *st, void *arg)
{
    (void)arg;
    st->bat_known = s.percent >= 0;
    st->bat_pct = (int8_t)(s.percent < 0 ? 0 : s.percent);
    st->bat_charging = s.chg.charging;
}

/* The ADC reading corrected by the calibration (no battery: unchanged). */
static uint32_t cal_mv(uint32_t raw)
{
    return raw >= KFB_BAT_MIN_MV ? (uint32_t)((int)raw + s.cal) : raw;
}

static void set_cal(int off, const char *why)
{
    off = off < KFB_CAL_MIN ? KFB_CAL_MIN : off > KFB_CAL_MAX ? KFB_CAL_MAX : off;
    int delta = off - s.cal;
    portENTER_CRITICAL(&s_mux);
    kfb_charge_shift(&s.chg, (float)delta);
    s.cal = off;
    s.cal_set = true;
    portEXIT_CRITICAL(&s_mux);
    kfb_nvs_set_u32(CFG_NS, KEY_CAL, (uint32_t)(off + 1000));
    s.pct_free_until = now_s() + 60;   /* let the shown percent jump to the corrected value */
    ESP_LOGI(TAG, "battery calibration %+d mV (%s)", off, why);
}

/* Once per second, after kfb_charge_update(). */
static void update_percent(void)
{
    int curve = s.chg.battery ? kfb_battery_percent((uint32_t)s.chg.mv) : -1;
    if (s.top_learn_at && now_s() >= s.top_learn_at) {
        s.top_learn_at = 0;
        if (!s.chg.usb && curve >= KFB_PCT_TOP_MIN && curve < 100) {
            s.pct_top = curve;
            kfb_nvs_set_u32(CFG_NS, KEY_PCT_TOP, (uint32_t)curve);
            ESP_LOGI(TAG, "full on battery reads %d %% on the curve: shown as 100 %% from now", curve);
        }
    }
    int raw = kfb_pct_scale(curve, s.pct_top);
    if (s.chg.full && s.chg.usb) {
        s.percent = 100;   /* the charger says so, whatever the curve makes of the voltage */
    } else if (now_s() < s.pct_free_until) {
        s.percent = raw;   /* the voltage is still settling after plug / unplug */
    } else {
        s.percent = kfb_pct_shown(s.percent, raw, s.chg.usb && !s.chg.full);
    }
    kfb_status_write(write_bat, NULL);
}

static void battery_policy(void)
{
    int pct = s.percent;
    kfb_bat_level_t prev = s.level;
    kfb_bat_level_t lvl = s.chg.usb ? KFB_BAT_NORMAL : kfb_bat_level(pct, prev);
    if (lvl == prev) {
        return;
    }
    s.level = lvl;
    ESP_LOGI(TAG, "battery level %d -> %d (%d %%, %.0f mV)", prev, lvl, pct, (double)s.chg.mv);
    bool t = tr();
    char body[64];
    if (lvl > prev) {   /* getting worse: one message per step */
        if (lvl == KFB_BAT_LOW) {
            snprintf(body, sizeof(body), t ? "%%%d. Hızlı ayarlardan pil tasarrufunu açabilirsin." :
                                             "%d%%. You can turn on the power saver in quick settings.", pct);
            notify(KFB_NOTIFY_NORMAL, t ? "Pil azalıyor" : "Battery low", body);
        } else if (lvl == KFB_BAT_SAVER) {
            snprintf(body, sizeof(body), t ? "%%%d. Pil tasarrufu açıldı." : "%d%%. Power saver is on.", pct);
            notify(KFB_NOTIFY_IMPORTANT, t ? "Pil düşük" : "Battery very low", body);
        } else if (lvl == KFB_BAT_CRITICAL) {
            notify(KFB_NOTIFY_CRITICAL, t ? "Pil kritik" : "Battery critical",
                   t ? "Lütfen şarj edin. Veri güncellemeleri durdu." : "Please charge. Data updates are paused.");
        }
    }
    if (kfb_display_lock(300)) {
        kfb_quick_set_auto_saver(lvl >= KFB_BAT_SAVER);
        kfb_display_unlock();
    }
    kfb_feed_set_paused(lvl == KFB_BAT_CRITICAL);
}

/* ---------------- task ---------------- */

static bool keep_awake(int64_t now)
{
    if (now < s.hold_until_us) {
        return true;
    }
    const kfb_app_t *app = kfb_nav_current_app();
    if (app && (app->flags & KFB_APP_KEEP_AWAKE) && now - s.activity_us < (int64_t)KEEP_AWAKE_MAX_MS * 1000) {
        return true;
    }
    return s.chg.usb && s.charge_keep_on;
}

static void handle_charge_event(kfb_chg_event_t ev)
{
    if (ev == KFB_CHG_EV_NONE) {
        return;
    }
    ESP_LOGI(TAG, "charge: %s (%.0f mV)",
             ev == KFB_CHG_EV_PLUGGED ? "USB power in" : ev == KFB_CHG_EV_UNPLUGGED ? "USB power out" : "full",
             (double)s.chg.mv);
    if (ev == KFB_CHG_EV_FULL) {
        s.was_full = true;
    } else if (ev == KFB_CHG_EV_UNPLUGGED) {
        s.top_learn_at = s.was_full ? now_s() + 600 : 0;   /* let the cell settle under load */
        s.was_full = false;
    } else if (ev == KFB_CHG_EV_PLUGGED) {
        s.top_learn_at = 0;
    }
    if (ev == KFB_CHG_EV_FULL && s.chg.full_top > 0) {
        /* the cell is at the charger's 4.2 V now: calibrate the reading.
         * A second calibration is averaged in; small differences are noise. */
        int fresh = kfb_cal_offset(s.chg.full_top - (float)s.cal);
        if (!s.cal_set) {
            set_cal(fresh, "first full charge");
        } else if (abs(fresh - s.cal) >= 15) {
            set_cal((s.cal + fresh) / 2, "full charge");
        }
    }
    if (ev == KFB_CHG_EV_PLUGGED) {
        s.activity_us = esp_timer_get_time();
        if (s.screen == KFB_SCREEN_OFF) {
            screen_on(false);   /* plugging in is a user action: show it */
        } else {
            if (s.screen == KFB_SCREEN_DIM) {
                screen_undim();
            }
            if (s.chg.battery && kfb_display_lock(300)) {
                if (kfb_nav_current_app() == NULL && !kfb_quick_is_open()) {
                    kfb_charge_screen_show();
                }
                kfb_display_unlock();
            }
        }
    } else if (ev == KFB_CHG_EV_UNPLUGGED) {
        if (kfb_display_lock(300)) {
            kfb_charge_screen_hide();
            kfb_display_unlock();
        }
        s.activity_us = esp_timer_get_time();
        if (s.screen == KFB_SCREEN_DIM) {
            screen_undim();
        }
    } else if (ev == KFB_CHG_EV_FULL) {
        bool t = tr();
        kfb_notify_t n = {.level = KFB_NOTIFY_NORMAL, .icon = KFB_ICON_SETTINGS,
                          .title = t ? "Pil doldu" : "Battery full",
                          .body = t ? "Tahmini: voltaj şarj sınırında." : "Estimate: voltage at the charge limit."};
        kfb_notify_post_ex(&n);
    }
}

static void power_task(void *arg)
{
    (void)arg;
    uint32_t tick = 0;
    for (;;) {
        int64_t now = esp_timer_get_time();

        /* sensing, once per second */
        if (tick % (1000 / TICK_MS) == 0) {
            kfb_status_t st;
            kfb_status_get(&st);
            bool usb = usb_sense();
            portENTER_CRITICAL(&s_mux);
            s.usb_raw = usb;
            kfb_chg_event_t ev = kfb_charge_update(&s.chg, usb, cal_mv(st.bat_mv), now_s());
            portEXIT_CRITICAL(&s_mux);
            if (s.chg.vote_dir != 0 && s.awake_until_us < now + 2000000) {
                s.awake_until_us = now + 2000000;   /* a voltage step is being counted: stay up to finish */
            }
            if (ev == KFB_CHG_EV_PLUGGED || ev == KFB_CHG_EV_UNPLUGGED) {
                s.pct_free_until = now_s() + 60;
            }
            update_percent();
            handle_charge_event(ev);
            if (tick % (10000 / TICK_MS) == 0) {
                battery_policy();
            }
            if (kfb_battery_empty(&s.chg, &s.empty_since, now_s())) {
                deep_sleep_empty();
            }
            update_cap();
        }

        /* activity */
        uint32_t ints = kfb_touch_int_events();
        bool touched = ints != s.last_int;
        if (touched) {
            s.last_int = ints;
            s.activity_us = kfb_touch_last_activity_us();
            if (s.activity_us > now || s.activity_us == 0) {
                s.activity_us = now;
            }
        }
        if (s.wake_req) {
            s.wake_req = false;
            s.activity_us = now;
            if (s.screen == KFB_SCREEN_OFF) {
                screen_on(false);
            } else if (s.screen == KFB_SCREEN_DIM) {
                screen_undim();
            }
        }

        s.hold = keep_awake(now);
        uint32_t off_ms = (s.level == KFB_BAT_CRITICAL && !s.chg.usb) ? KFB_SCREEN_OFF_CRITICAL_MS
                                                                  : kfb_screen_off_ms(s.timeout_s, s.chg.usb);
        s.idle_ms = (uint32_t)((now - s.activity_us) / 1000);
        kfb_screen_t want = s.hold ? KFB_SCREEN_ON : kfb_screen_for_idle(s.idle_ms, off_ms);
        if (s.off_req) {
            s.off_req = false;
            want = KFB_SCREEN_OFF;
            s.activity_us = now - (int64_t)off_ms * 1000;
        }

        switch (s.screen) {
        case KFB_SCREEN_ON:
            if (want == KFB_SCREEN_DIM) {
                screen_dim();
            } else if (want == KFB_SCREEN_OFF) {
                screen_off();
            }
            break;
        case KFB_SCREEN_DIM:
            if (touched) {
                kfb_touch_swallow_current();   /* un-dim only */
                screen_undim();
            } else if (want == KFB_SCREEN_OFF) {
                screen_off();
            }
            break;
        case KFB_SCREEN_OFF:
            if (touched) {
                screen_on(true);
            } else if (s.light_sleep && !s.chg.usb && now >= s.awake_until_us && !kfb_net_session_busy()) {
                light_sleep();
            }
            break;
        }

        tick++;
        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
    }
}

/* ---------------- public ---------------- */

esp_err_t kfb_power_start(void)
{
    uint32_t v;
    s.timeout_s = KFB_SCREEN_TIMEOUT_DEFAULT;
    if (kfb_nvs_get_u32(CFG_NS, KEY_SCR_OFF, &v) == ESP_OK && kfb_screen_timeout_index(v) >= 0) {
        s.timeout_s = v;
    }
    if (kfb_nvs_get_u32(CFG_NS, KEY_CHG_ON, &v) == ESP_OK) {
        s.charge_keep_on = v != 0;
    }
    if (kfb_nvs_get_u32(CFG_NS, KEY_LSLEEP, &v) == ESP_OK) {
        s.light_sleep = v != 0;
    }
    if (kfb_nvs_get_u32(CFG_NS, KEY_USBMODE, &v) == ESP_OK && v <= 1) {
        s.usb_mode = (uint8_t)v;
    }
    gpio_sleep_sel_dis(KFB_PIN_USB_SENSE);
    kfb_status_t st;
    kfb_status_get(&st);
    s.cal = load_cal(&s.cal_set);
    if (kfb_nvs_get_u32(CFG_NS, KEY_PCT_TOP, &v) == ESP_OK && v >= KFB_PCT_TOP_MIN && v < 100) {
        s.pct_top = (int)v;
    }
    kfb_charge_init(&s.chg, usb_sense(), cal_mv(st.bat_mv));
    s.percent = s.chg.battery ? kfb_pct_scale(kfb_battery_percent((uint32_t)s.chg.mv), s.pct_top) : -1;
    s.pct_free_until = now_s() + 60;   /* the first minute: settle on the smoothed value */
    kfb_status_write(write_bat, NULL);
    s.activity_us = esp_timer_get_time();
    s.last_int = kfb_touch_int_events();
    ESP_LOGI(TAG, "USB power %s, battery %lu mV", s.chg.usb ? "yes" : "no", (unsigned long)st.bat_mv);
    BaseType_t ok = xTaskCreatePinnedToCore(power_task, "power", 4096, NULL, 4, NULL, 0);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

void kfb_power_get(kfb_power_status_t *out)
{
    portENTER_CRITICAL(&s_mux);
    out->charge = s.chg;
    out->usb_raw = s.usb_raw;
    portEXIT_CRITICAL(&s_mux);
    out->screen = s.screen;
    out->level = s.level;
    out->percent = s.percent;
    out->idle_ms = s.idle_ms;
    out->light_sleeps = s.light_sleeps;
    out->light_sleep_ms = s.light_sleep_ms;
    out->hold = s.hold;
}

bool kfb_power_screen_off(void)
{
    return s.screen == KFB_SCREEN_OFF;
}

void kfb_power_wake(void)
{
    s.wake_req = true;
}

void kfb_power_off_now(void)
{
    s.off_req = true;
}

int kfb_power_cal(bool *set)
{
    if (set) {
        *set = s.cal_set;
    }
    return s.cal;
}

esp_err_t kfb_power_cal_measured(uint32_t measured_mv)
{
    kfb_status_t st;
    kfb_status_get(&st);
    if (st.bat_mv < KFB_BAT_MIN_MV || measured_mv < 3000 || measured_mv > 4400) {
        return ESP_ERR_INVALID_ARG;
    }
    int off = (int)measured_mv - (int)st.bat_mv;
    if (off < KFB_CAL_MIN || off > KFB_CAL_MAX) {
        return ESP_ERR_INVALID_SIZE;
    }
    set_cal(off, "measured");
    return ESP_OK;
}

void kfb_power_cal_reset(void)
{
    set_cal(0, "reset");
    s.cal_set = false;
    kfb_nvs_set_u32(CFG_NS, KEY_CAL, 0);   /* out of range = not calibrated */
}

uint32_t kfb_power_screen_timeout(void)
{
    return s.timeout_s;
}

bool kfb_power_set_screen_timeout(uint32_t seconds)
{
    if (kfb_screen_timeout_index(seconds) < 0) {
        return false;
    }
    s.timeout_s = seconds;
    kfb_nvs_set_u32(CFG_NS, KEY_SCR_OFF, seconds);
    ESP_LOGI(TAG, "screen timeout: %lu s%s", (unsigned long)seconds, seconds ? "" : " (never on USB, 5 min on battery)");
    return true;
}

bool kfb_power_charge_keep_on(void)
{
    return s.charge_keep_on;
}

void kfb_power_set_charge_keep_on(bool on)
{
    s.charge_keep_on = on;
    kfb_nvs_set_u32(CFG_NS, KEY_CHG_ON, on ? 1 : 0);
}

bool kfb_power_light_sleep_enabled(void)
{
    return s.light_sleep;
}

void kfb_power_set_light_sleep(bool on)
{
    s.light_sleep = on;
    kfb_nvs_set_u32(CFG_NS, KEY_LSLEEP, on ? 1 : 0);
}

void kfb_power_hold_for(uint32_t seconds)
{
    s.hold_until_us = seconds ? esp_timer_get_time() + (int64_t)seconds * 1000000 : 0;
    if (seconds) {
        s.wake_req = true;
    }
}

void kfb_power_stay_awake_for(uint32_t seconds)
{
    int64_t until = esp_timer_get_time() + (int64_t)seconds * 1000000;
    if (s.awake_until_us < until) {
        s.awake_until_us = until;
    }
}

bool kfb_power_usb_sense_enabled(void)
{
    return s.usb_mode == 0;
}

void kfb_power_set_usb_sense(bool on)
{
    s.usb_mode = on ? 0 : 1;
    kfb_nvs_set_u32(CFG_NS, KEY_USBMODE, s.usb_mode);
}
