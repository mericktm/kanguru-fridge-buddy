#include "kfb_feed.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "kfb_core.h"
#include "kfb_i18n.h"
#include "kfb_net.h"
#include "kfb_notify.h"

static const char *TAG = "kfb_feed";

#define MAX_FEEDS         6
#define WIFI_TIMEOUT_MS   15000
#define NTP_TIMEOUT_MS    10000
#define NTP_REFRESH_S     3600   /* resync during feed sessions if older than this */
#define MANUAL_MIN_GAP_S  30
#define WARN_AFTER_FAILS  3
#define IDLE_POLL_MS      60000

#define BIT_OPEN   (1u << 0)
#define BIT_MANUAL (1u << 1)
#define BIT_FORCE  (1u << 2)

static const uint16_t k_backoff_min[] = {5, 15, 30, 60};

static kfb_feed_t *s_feeds[MAX_FEEDS];
static int s_count;
static SemaphoreHandle_t s_mutex;
static TaskHandle_t s_task;
static volatile bool s_paused;

#define LOCK()   xSemaphoreTake(s_mutex, portMAX_DELAY)
#define UNLOCK() xSemaphoreGive(s_mutex)

static bool tr(void)
{
    return kfb_i18n_lang() == KFB_LANG_TR;
}

esp_err_t kfb_feed_register(kfb_feed_t *f)
{
    if (!s_mutex) {
        s_mutex = xSemaphoreCreateMutex();
        if (!s_mutex) {
            return ESP_ERR_NO_MEM;
        }
    }
    if (s_count >= MAX_FEEDS || !f || !f->fetch) {
        return ESP_ERR_INVALID_ARG;
    }
    s_feeds[s_count++] = f;
    return ESP_OK;
}

void kfb_feed_request(kfb_feed_t *f, kfb_feed_req_t why)
{
    if (!s_mutex) {
        return;
    }
    LOCK();
    f->pending |= why == KFB_FEED_REQ_MANUAL ? BIT_MANUAL : why == KFB_FEED_REQ_FORCE ? BIT_FORCE : BIT_OPEN;
    f->generation++;
    UNLOCK();
    if (s_task) {
        xTaskNotifyGive(s_task);
    }
}

int kfb_feed_count(void)
{
    return s_count;
}

kfb_feed_t *kfb_feed_at(int i)
{
    return i >= 0 && i < s_count ? s_feeds[i] : NULL;
}

static volatile uint32_t s_no_session;

uint32_t kfb_feed_no_session(void)
{
    return s_no_session;
}

void kfb_feed_status(kfb_feed_t *f, kfb_feed_status_t *out)
{
    memset(out, 0, sizeof(*out));
    if (s_mutex) {
        LOCK();
    }
    out->activity = (kfb_feed_activity_t)f->activity;
    out->fails = f->fails;
    out->last_err = f->last_err;
    out->last_attempt = f->last_attempt;
    out->last_ok = f->last_ok;
    out->generation = f->generation;
    if (s_mutex) {
        UNLOCK();
    }
    out->no_network = !kfb_net_configured() || !kfb_net_enabled();
    out->clock_unset = !kfb_time_valid();
}

void kfb_feed_set_last_ok(kfb_feed_t *f, int64_t t)
{
    if (s_mutex) {
        LOCK();
    }
    f->last_ok = t;
    f->generation++;
    if (s_mutex) {
        UNLOCK();
    }
}

void kfb_feed_set_activity(kfb_feed_t *f, kfb_feed_activity_t a)
{
    LOCK();
    f->activity = (uint8_t)a;
    f->generation++;
    UNLOCK();
}

void kfb_feed_changed(kfb_feed_t *f)
{
    if (s_mutex) {
        LOCK();
    }
    f->generation++;
    if (s_mutex) {
        UNLOCK();
    }
}

void kfb_feed_format_age(int64_t s, bool turkish, char *out, int cap)
{
    if (s < 60) {
        snprintf(out, (size_t)cap, "%s", turkish ? "az önce" : "just now");
    } else if (s < 3600) {
        snprintf(out, (size_t)cap, turkish ? "%d dk önce" : "%d min ago", (int)(s / 60));
    } else if (s < 86400) {
        snprintf(out, (size_t)cap, turkish ? "%d sa önce" : "%d h ago", (int)(s / 3600));
    } else {
        snprintf(out, (size_t)cap, turkish ? "%d gün önce" : "%d d ago", (int)(s / 86400));
    }
}

/* ---------------- worker ---------------- */

/* Under the lock. Takes the pending bits; returns true if f should run now. */
static bool due(kfb_feed_t *f, int64_t now, bool clock_ok, bool *user)
{
    uint32_t p = f->pending;
    f->pending = 0;
    *user = p != 0;
    int64_t age = (f->last_ok > 0 && clock_ok) ? now - f->last_ok : INT64_MAX;
    bool background = f->due ? f->due(f, f->user, now, clock_ok)
                             : (f->age_background_s && age > (int64_t)f->age_background_s);
    bool want = (p & BIT_FORCE) || ((p & BIT_MANUAL) && now - f->last_attempt >= MANUAL_MIN_GAP_S) ||
                ((p & BIT_OPEN) && age > (int64_t)f->age_open_s) || background;
    if (want && !(p & (BIT_FORCE | BIT_MANUAL)) && now < f->next_retry) {
        want = false;   /* automatic: wait for the backoff */
    }
    return want;
}

static volatile uint32_t s_total_ok, s_total_fail;

void kfb_feed_totals(uint32_t *ok, uint32_t *fail)
{
    *ok = s_total_ok;
    *fail = s_total_fail;
}

static void record(kfb_feed_t *f, esp_err_t err, int64_t now, bool *warn)
{
    LOCK();
    if (err == ESP_OK) {
        s_total_ok++;
    } else {
        s_total_fail++;
    }
    f->last_attempt = now;
    f->last_err = err;
    f->activity = KFB_FEED_IDLE;
    if (err == ESP_OK) {
        f->fails = 0;
        f->warned = false;
        f->next_retry = 0;
        if (f->last_ok < now - 5) {
            f->last_ok = now;   /* fetch functions usually set it themselves */
        }
    } else {
        if (f->fails < 255) {
            f->fails++;
        }
        int i = f->fails - 1 < 3 ? f->fails - 1 : 3;
        f->next_retry = now + k_backoff_min[i] * 60;
        if (f->fails >= WARN_AFTER_FAILS && !f->warned) {
            f->warned = *warn = true;
        }
    }
    f->generation++;
    UNLOCK();
}

static void worker(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(10000));   /* after boot: the time service goes first */
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(IDLE_POLL_MS));

        bool run[MAX_FEEDS] = {0}, user[MAX_FEEDS] = {0};
        int n_run = 0;
        if (!kfb_net_radio_allowed() || s_paused) {
            continue;   /* screen off or critical battery: requests stay pending */
        }
        bool net = kfb_net_configured() && kfb_net_enabled();
        int64_t now = time(NULL);
        bool clock_ok = kfb_time_valid();
        LOCK();
        for (int i = 0; i < s_count; i++) {
            if (!net) {
                if (s_feeds[i]->pending) {
                    s_feeds[i]->pending = 0;
                    s_feeds[i]->generation++;   /* the app shows "Wi-Fi off" */
                }
                continue;
            }
            run[i] = due(s_feeds[i], now, clock_ok, &user[i]);
            if (run[i]) {
                s_feeds[i]->activity = KFB_FEED_UPDATING;
                s_feeds[i]->generation++;
                n_run++;
            }
        }
        UNLOCK();
        if (n_run == 0) {
            continue;
        }

        esp_err_t err = kfb_net_session_begin(WIFI_TIMEOUT_MS);
        if (err == ESP_OK && !kfb_time_valid()) {
            err = kfb_time_sync(NTP_TIMEOUT_MS);
            if (err != ESP_OK) {
                kfb_net_session_end();
            }
        } else if (err == ESP_OK && kfb_time_needs_sync(NTP_REFRESH_S)) {
            /* Already online: correct the RTC drift while we are here. A
             * failure here is harmless, the clock is still roughly right. */
            (void)kfb_time_sync(NTP_TIMEOUT_MS);
        }
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "no session: %s", esp_err_to_name(err));
            s_no_session++;
        }

        bool toast = false;
        const char *warn_title = NULL;
        kfb_icon_t warn_icon = KFB_ICON_WEATHER;
        for (int i = 0; i < s_count; i++) {
            if (!run[i]) {
                continue;
            }
            kfb_feed_t *f = s_feeds[i];
            esp_err_t fe = err;
            if (err == ESP_OK) {
                int64_t t0 = time(NULL);
                fe = f->fetch(f, f->user);
                ESP_LOGI(TAG, "%s: %s in %lld s", f->name, esp_err_to_name(fe), (long long)(time(NULL) - t0));
            }
            bool warn = false;
            record(f, fe, time(NULL), &warn);
            if (fe == ESP_OK) {
                char src[16];
                snprintf(src, sizeof(src), "%s", f->name);
                kfb_post(KFB_EV_DATA_UPDATED, src, sizeof(src));
                toast |= user[i];
            } else if (warn) {
                warn_title = tr() ? f->title_tr : f->title_en;
                warn_icon = f->icon;
            }
        }
        if (err == ESP_OK) {
            kfb_net_session_end();
        }

        if (toast) {
            kfb_notify_t n = {.level = KFB_NOTIFY_NORMAL, .icon = KFB_ICON_WIFI, .quiet = true,
                              .title = tr() ? "Veriler güncellendi" : "Data updated"};
            kfb_notify_post_ex(&n);
        }
        if (warn_title) {
            char body[64];
            snprintf(body, sizeof(body), "%s: %s", warn_title, tr() ? "son veriler gösteriliyor" : "showing saved data");
            kfb_notify_t n = {.level = KFB_NOTIFY_NORMAL, .icon = warn_icon, .quiet = true,
                              .title = tr() ? "Güncellenemedi" : "Update failed", .body = body};
            kfb_notify_post_ex(&n);
        }
    }
}

void kfb_feed_set_paused(bool paused)
{
    s_paused = paused;
    if (!paused) {
        kfb_feed_kick();
    }
}

bool kfb_feed_paused(void)
{
    return s_paused;
}

void kfb_feed_kick(void)
{
    if (s_task) {
        xTaskNotifyGive(s_task);
    }
}

esp_err_t kfb_feed_start(void)
{
    if (s_count == 0) {
        return ESP_OK;
    }
    /* TLS handshakes run in this task: give it room. */
    BaseType_t ok = xTaskCreatePinnedToCore(worker, "feeds", 8192, NULL, 2, &s_task, 0);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
