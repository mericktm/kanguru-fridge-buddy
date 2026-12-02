#include "kfb_timers.h"

#include <stdio.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "kfb_app.h"
#include "kfb_i18n.h"
#include "kfb_notify.h"
#include "kfb_storage.h"

static const char *TAG = "kfb_timers";

#define NS        "kfb_tmr"
#define KEY_CD    "cd_s"
#define KEY_WORK  "pomo_w"
#define KEY_BREAK "pomo_b"

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static kfb_timers_t s_t;
static uint32_t s_cd_default = 5 * 60;

#define LOCK()   portENTER_CRITICAL(&s_mux)
#define UNLOCK() portEXIT_CRITICAL(&s_mux)

int64_t kfb_timers_now_us(void)
{
    return esp_timer_get_time();
}

esp_err_t kfb_timers_init(void)
{
    uint32_t v;
    s_t.pomo.work_min = 25;
    s_t.pomo.break_min = 5;
    if (kfb_nvs_get_u32(NS, KEY_CD, &v) == ESP_OK && v > 0 && v < 100 * 60) {
        s_cd_default = v;
    }
    if (kfb_nvs_get_u32(NS, KEY_WORK, &v) == ESP_OK && v >= KFB_POMO_WORK_MIN_MIN && v <= KFB_POMO_WORK_MAX_MIN) {
        s_t.pomo.work_min = (uint16_t)v;
    }
    if (kfb_nvs_get_u32(NS, KEY_BREAK, &v) == ESP_OK && v >= KFB_POMO_BREAK_MIN_MIN && v <= KFB_POMO_BREAK_MAX_MIN) {
        s_t.pomo.break_min = (uint16_t)v;
    }
    s_t.cd.total_s = s_cd_default;
    ESP_LOGI(TAG, "countdown %lu s, pomodoro %u/%u min", (unsigned long)s_cd_default, s_t.pomo.work_min,
             s_t.pomo.break_min);
    return ESP_OK;
}

static bool tr(void)
{
    return kfb_i18n_lang() == KFB_LANG_TR;
}

void kfb_timers_poll(void)
{
    kfb_timers_t snap;
    LOCK();
    uint32_t ev = kfb_timers_poll_core(&s_t, kfb_timers_now_us());
    snap = s_t;
    UNLOCK();
    if (!ev) {
        return;
    }
    char body[64];
    if (ev & KFB_TMR_EV_COUNTDOWN_DONE) {
        uint32_t s = snap.cd.total_s;
        if (s >= 3600) {
            snprintf(body, sizeof(body), tr() ? "Geri sayım bitti (%lu:%02lu:%02lu)" : "Countdown finished (%lu:%02lu:%02lu)",
                     (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60), (unsigned long)(s % 60));
        } else {
            snprintf(body, sizeof(body), tr() ? "Geri sayım bitti (%02lu:%02lu)" : "Countdown finished (%02lu:%02lu)",
                     (unsigned long)(s / 60), (unsigned long)(s % 60));
        }
        kfb_notify_post(KFB_ICON_TIMER, tr() ? "Süre doldu" : "Time's up", body);
        ESP_LOGI(TAG, "countdown done");
    }
    if (ev & KFB_TMR_EV_POMO_BREAK) {
        snprintf(body, sizeof(body), tr() ? "%u. çalışma bitti, %u dk mola" : "Session %u done, %u min break",
                 snap.pomo.done_work, snap.pomo.break_min);
        kfb_notify_post(KFB_ICON_TIMER, tr() ? "Mola zamanı" : "Break time", body);
        ESP_LOGI(TAG, "pomodoro: break");
    }
    if (ev & KFB_TMR_EV_POMO_WORK) {
        snprintf(body, sizeof(body), tr() ? "%u dk odaklan" : "Focus for %u min", snap.pomo.work_min);
        kfb_notify_post(KFB_ICON_TIMER, tr() ? "Çalışma zamanı" : "Back to work", body);
        ESP_LOGI(TAG, "pomodoro: work");
    }
}

int64_t kfb_timers_next_due_us(void)
{
    LOCK();
    int64_t due = kfb_timers_next_due_core(&s_t);
    UNLOCK();
    return due;
}

void kfb_timers_get(kfb_timers_t *out)
{
    LOCK();
    *out = s_t;
    UNLOCK();
}

/* ---------------- stopwatch ---------------- */

void kfb_timers_sw_start_stop(void)
{
    int64_t now = kfb_timers_now_us();
    LOCK();
    if (s_t.sw.running) {
        kfb_sw_stop(&s_t.sw, now);
    } else {
        kfb_sw_start(&s_t.sw, now);
    }
    UNLOCK();
}

int kfb_timers_sw_lap(void)
{
    int64_t now = kfb_timers_now_us();
    LOCK();
    int n = kfb_sw_lap(&s_t.sw, now);
    UNLOCK();
    return n;
}

void kfb_timers_sw_reset(void)
{
    LOCK();
    kfb_sw_reset(&s_t.sw);
    UNLOCK();
}

/* ---------------- countdown ---------------- */

void kfb_timers_cd_start(uint32_t seconds)
{
    if (seconds == 0) {
        return;
    }
    int64_t now = kfb_timers_now_us();
    LOCK();
    kfb_cd_start(&s_t.cd, seconds, now);
    UNLOCK();
    if (seconds != s_cd_default) {
        s_cd_default = seconds;
        kfb_nvs_set_u32(NS, KEY_CD, seconds);
    }
}

void kfb_timers_cd_pause_resume(void)
{
    int64_t now = kfb_timers_now_us();
    LOCK();
    if (s_t.cd.state == KFB_CD_RUNNING) {
        kfb_cd_pause(&s_t.cd, now);
    } else if (s_t.cd.state == KFB_CD_PAUSED) {
        kfb_cd_resume(&s_t.cd, now);
    }
    UNLOCK();
}

void kfb_timers_cd_cancel(void)
{
    LOCK();
    kfb_cd_cancel(&s_t.cd);
    s_t.cd.total_s = s_cd_default;
    UNLOCK();
}

uint32_t kfb_timers_cd_default_s(void)
{
    return s_cd_default;
}

/* ---------------- pomodoro ---------------- */

static uint16_t clamp(int v, int lo, int hi)
{
    return (uint16_t)(v < lo ? lo : v > hi ? hi : v);
}

void kfb_timers_pomo_set(uint16_t work_min, uint16_t break_min)
{
    uint16_t w = clamp(work_min, KFB_POMO_WORK_MIN_MIN, KFB_POMO_WORK_MAX_MIN);
    uint16_t b = clamp(break_min, KFB_POMO_BREAK_MIN_MIN, KFB_POMO_BREAK_MAX_MIN);
    LOCK();
    bool changed = s_t.pomo.work_min != w || s_t.pomo.break_min != b;
    s_t.pomo.work_min = w;
    s_t.pomo.break_min = b;
    UNLOCK();
    if (changed) {
        kfb_nvs_set_u32(NS, KEY_WORK, w);
        kfb_nvs_set_u32(NS, KEY_BREAK, b);
    }
}

void kfb_timers_pomo_start(void)
{
    int64_t now = kfb_timers_now_us();
    LOCK();
    kfb_pomo_start(&s_t.pomo, now);
    UNLOCK();
}

void kfb_timers_pomo_stop(void)
{
    LOCK();
    kfb_pomo_stop(&s_t.pomo);
    UNLOCK();
}
