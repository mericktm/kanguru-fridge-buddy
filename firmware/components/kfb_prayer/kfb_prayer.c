#include "kfb_prayer.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_rom_crc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "kfb_net.h"
#include "kfb_storage.h"
#include "kfb_weather.h"

static const char *TAG = "kfb_pr";

#define CACHE_PATH  KFB_FS_BASE "/pr.bin"
#define CACHE_MAGIC 0x31525050u   /* "PPR1" */
#define BODY_MAX    (192 * 1024)  /* a month of AlAdhan days is ~60-100 KB */
#define URL_FMT     "https://api.aladhan.com/v1/calendar/%d/%d?latitude=%.4f&longitude=%.4f&method=13&calendarMethod=DIYANET"

typedef struct {
    uint32_t magic;
    uint32_t size;
    uint32_t crc;
} hdr_t;

static SemaphoreHandle_t s_mutex;
static kfb_prayer_t *s_data;   /* PSRAM */
static esp_err_t pr_fetch(kfb_feed_t *f, void *user);
static bool pr_due(kfb_feed_t *f, void *user, int64_t now, bool clock_ok);

static kfb_feed_t s_feed = {
    .name = "prayer",
    .title_tr = "Ezan vakitleri",
    .title_en = "Prayer times",
    .icon = KFB_ICON_PRAYER,
    .age_background_s = 7 * 24 * 3600,
    .age_open_s = 24 * 3600,
    .fetch = pr_fetch,
    .due = pr_due,
};

static bool same_place(const kfb_prayer_t *p, const kfb_loc_t *loc)
{
    return fabsf(p->lat - loc->lat) < 0.01f && fabsf(p->lon - loc->lon) < 0.01f;
}

/* Due when tomorrow is missing, the place changed, or once a week. */
static bool pr_due(kfb_feed_t *f, void *user, int64_t now, bool clock_ok)
{
    (void)user;
    if (!clock_ok) {
        return false;   /* the month to ask for is not known */
    }
    kfb_loc_t loc;
    kfb_weather_location(&loc);
    time_t tt = (time_t)(now + 86400);
    struct tm tm;
    localtime_r(&tt, &tm);
    bool missing, moved;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    missing = !kfb_pr_find(s_data, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
    moved = !same_place(s_data, &loc);
    xSemaphoreGive(s_mutex);
    int64_t age = f->last_ok ? now - f->last_ok : INT64_MAX;
    return missing || moved || age >= 7 * 24 * 3600;
}

static void cache_write(const kfb_prayer_t *d)
{
    size_t total = sizeof(hdr_t) + sizeof(*d);
    uint8_t *buf = heap_caps_malloc(total, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) {
        return;
    }
    hdr_t h = {.magic = CACHE_MAGIC, .size = sizeof(*d)};
    h.crc = esp_rom_crc32_le(0, (const uint8_t *)d, sizeof(*d));
    memcpy(buf, &h, sizeof(h));
    memcpy(buf + sizeof(h), d, sizeof(*d));
    if (kfb_fs_write_atomic(CACHE_PATH, buf, total) != ESP_OK) {
        ESP_LOGW(TAG, "cache write failed");
    }
    free(buf);
}

static bool cache_read(kfb_prayer_t *d)
{
    size_t total = sizeof(hdr_t) + sizeof(*d), len = 0;
    uint8_t *buf = heap_caps_malloc(total, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) {
        return false;
    }
    bool ok = false;
    if (kfb_fs_read(CACHE_PATH, buf, total, &len) == ESP_OK && len == total) {
        hdr_t h;
        memcpy(&h, buf, sizeof(h));
        if (h.magic == CACHE_MAGIC && h.size == sizeof(*d)) {
            memcpy(d, buf + sizeof(h), sizeof(*d));
            ok = esp_rom_crc32_le(0, (const uint8_t *)d, sizeof(*d)) == h.crc;
        }
    }
    free(buf);
    return ok;
}

static esp_err_t fetch_month(int year, int month, const kfb_loc_t *loc, kfb_prayer_t *out)
{
    char url[200];
    snprintf(url, sizeof(url), URL_FMT, year, month, (double)loc->lat, (double)loc->lon);
    char *body = NULL;
    size_t len = 0;
    int status = 0;
    esp_err_t err = kfb_http_get(url, BODY_MAX, &body, &len, &status);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "%d-%02d: %s (HTTP %d)", year, month, esp_err_to_name(err), status);
        return err;
    }
    int n = kfb_pr_parse_month(body, len, out);
    free(body);
    if (n < 28) {
        ESP_LOGW(TAG, "%d-%02d: %d days in the response (%u bytes)", year, month, n, (unsigned)len);
        return ESP_ERR_INVALID_RESPONSE;
    }
    return ESP_OK;
}

static esp_err_t pr_fetch(kfb_feed_t *f, void *user)
{
    (void)user;
    kfb_loc_t loc;
    kfb_weather_location(&loc);
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    int y = tm.tm_year + 1900, m = tm.tm_mon + 1;

    kfb_prayer_t *fresh = heap_caps_calloc(1, sizeof(kfb_prayer_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!fresh) {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = fetch_month(y, m, &loc, fresh);
    if (err == ESP_OK) {
        /* the next month too, so the device keeps working offline across the turn */
        if (fetch_month(m == 12 ? y + 1 : y, m == 12 ? 1 : m + 1, &loc, fresh) != ESP_OK) {
            ESP_LOGW(TAG, "next month: later");
        }
        fresh->lat = loc.lat;
        fresh->lon = loc.lon;
        strlcpy(fresh->place, loc.name, sizeof(fresh->place));
        fresh->fetched_at = now;
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        *s_data = *fresh;
        xSemaphoreGive(s_mutex);
        cache_write(fresh);
        kfb_feed_set_last_ok(f, now);
        const kfb_pr_day_t *d = kfb_pr_find(fresh, y, m, tm.tm_mday);
        if (d) {
            ESP_LOGI(TAG, "%s: %u days; today imsak %02d:%02d, maghrib %02d:%02d", fresh->place, fresh->n,
                     d->min[KFB_PR_IMSAK] / 60, d->min[KFB_PR_IMSAK] % 60, d->min[KFB_PR_MAGHRIB] / 60,
                     d->min[KFB_PR_MAGHRIB] % 60);
        }
    }
    free(fresh);
    return err;
}

esp_err_t kfb_prayer_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    s_data = heap_caps_calloc(1, sizeof(kfb_prayer_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_mutex || !s_data) {
        return ESP_ERR_NO_MEM;
    }
    if (cache_read(s_data)) {
        kfb_feed_set_last_ok(&s_feed, s_data->fetched_at);
    } else {
        memset(s_data, 0, sizeof(*s_data));
    }
    return kfb_feed_register(&s_feed);
}

void kfb_prayer_get(kfb_prayer_t *out, kfb_feed_status_t *status)
{
    if (status) {
        kfb_feed_status(&s_feed, status);
    }
    if (!out) {
        return;
    }
    if (!s_mutex) {
        memset(out, 0, sizeof(*out));
        return;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    *out = *s_data;
    xSemaphoreGive(s_mutex);
}

void kfb_prayer_request(kfb_feed_req_t why)
{
    kfb_feed_request(&s_feed, why);
}
