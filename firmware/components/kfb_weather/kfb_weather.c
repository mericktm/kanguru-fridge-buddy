#include "kfb_weather.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_log.h"
#include "esp_rom_crc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "kfb_feed.h"
#include "kfb_net.h"
#include "kfb_storage.h"

static const char *TAG = "kfb_wx";

#define NS            "kfb_wx"
#define KEY_LOC       "loc"
#define KEY_BASE      "base"
#define KEY_APIKEY    "apikey"
#define DEFAULT_BASE  "https://api.open-meteo.com"
#define CACHE_PATH    KFB_FS_BASE "/wx.bin"
#define CACHE_MAGIC   0x3158574Bu   /* "KWX1" */
#define CACHE_VERSION 1

#define BODY_MAX          (16 * 1024)

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t size;
    uint32_t crc;
} cache_hdr_t;

static SemaphoreHandle_t s_mutex;
static kfb_wx_t s_data;
static bool s_has_data;
static kfb_loc_t s_loc;
static volatile bool s_want_ip;
static bool s_ip_failed;
static esp_err_t wx_fetch(kfb_feed_t *f, void *user);

/* Scheduling (60 min in the background, 20 min when the app opens) lives
 * in kfb_feed; this module keeps the data, the cache and the location. */
static kfb_feed_t s_feed = {
    .name = "weather",
    .title_tr = "Hava durumu",
    .title_en = "Weather",
    .icon = KFB_ICON_WEATHER,
    .age_background_s = 60 * 60,
    .age_open_s = 20 * 60,
    .fetch = wx_fetch,
};

#define LOCK()   xSemaphoreTake(s_mutex, portMAX_DELAY)
#define UNLOCK() xSemaphoreGive(s_mutex)

/* ---------------- location ---------------- */

static void loc_save(const kfb_loc_t *l)
{
    char buf[80];
    snprintf(buf, sizeof(buf), "%s|%.4f|%.4f|%u", l->name, (double)l->lat, (double)l->lon, l->source);
    kfb_nvs_set_str(NS, KEY_LOC, buf);
}

static void loc_load(kfb_loc_t *l)
{
    kfb_city_loc(0, l);   /* Erzin */
    char buf[80];
    if (kfb_nvs_get_str(NS, KEY_LOC, buf, sizeof(buf)) != ESP_OK) {
        return;
    }
    char *a = strchr(buf, '|');
    char *b = a ? strchr(a + 1, '|') : NULL;
    char *c = b ? strchr(b + 1, '|') : NULL;
    if (!c) {
        return;
    }
    *a = *b = *c = '\0';
    float lat = strtof(a + 1, NULL), lon = strtof(b + 1, NULL);
    if (lat < -90 || lat > 90 || lon < -180 || lon > 180) {
        return;
    }
    snprintf(l->name, sizeof(l->name), "%.*s", (int)sizeof(l->name) - 1, buf);   /* name may be cut, never overflow */
    l->lat = lat;
    l->lon = lon;
    l->source = (uint8_t)atoi(c + 1);
}

static bool same_place(const kfb_loc_t *a, const kfb_loc_t *b)
{
    return strcmp(a->name, b->name) == 0 && (a->lat - b->lat) * (a->lat - b->lat) < 1e-6f &&
           (a->lon - b->lon) * (a->lon - b->lon) < 1e-6f;
}

/* ---------------- cache ---------------- */

static void cache_write(const kfb_wx_t *d)
{
    uint8_t buf[sizeof(cache_hdr_t) + sizeof(kfb_wx_t)];
    cache_hdr_t h = {.magic = CACHE_MAGIC, .version = CACHE_VERSION, .size = sizeof(kfb_wx_t)};
    h.crc = esp_rom_crc32_le(0, (const uint8_t *)d, sizeof(*d));
    memcpy(buf, &h, sizeof(h));
    memcpy(buf + sizeof(h), d, sizeof(*d));
    esp_err_t err = kfb_fs_write_atomic(CACHE_PATH, buf, sizeof(buf));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "cache write failed: %s", esp_err_to_name(err));
    }
}

static bool cache_read(kfb_wx_t *d)
{
    uint8_t buf[sizeof(cache_hdr_t) + sizeof(kfb_wx_t)];
    size_t len = 0;
    if (kfb_fs_read(CACHE_PATH, buf, sizeof(buf), &len) != ESP_OK || len != sizeof(buf)) {
        return false;   /* missing, or written by another firmware layout */
    }
    cache_hdr_t h;
    memcpy(&h, buf, sizeof(h));
    if (h.magic != CACHE_MAGIC || h.version != CACHE_VERSION || h.size != sizeof(kfb_wx_t)) {
        return false;
    }
    memcpy(d, buf + sizeof(h), sizeof(*d));
    return esp_rom_crc32_le(0, (const uint8_t *)d, sizeof(*d)) == h.crc;
}

/* ---------------- fetching (feed task, session open) ---------------- */

/* GET with one retry. Caller frees *body. */
static esp_err_t get(const char *url, size_t max, char **body, size_t *len)
{
    int status = 0;
    esp_err_t err = kfb_http_get(url, max, body, len, &status);
    if (err != ESP_OK && err != ESP_ERR_INVALID_SIZE && status < 400) {
        vTaskDelay(pdMS_TO_TICKS(1500));
        err = kfb_http_get(url, max, body, len, &status);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "GET failed: %s (HTTP %d)", esp_err_to_name(err), status);
    }
    return err;
}

static esp_err_t fetch_forecast(const kfb_loc_t *loc, kfb_wx_t *out)
{
    char base[96] = DEFAULT_BASE;
    char key[64] = "";
    kfb_nvs_get_str(NS, KEY_BASE, base, sizeof(base));
    kfb_nvs_get_str(NS, KEY_APIKEY, key, sizeof(key));

    char *url = malloc(768);
    if (!url) {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = ESP_ERR_INVALID_SIZE;
    if (kfb_wx_build_url(url, 768, base, loc, key) > 0) {
        /* The key is never logged. */
        ESP_LOGI(TAG, "fetch %s (%.3f, %.3f) from %s%s", loc->name, (double)loc->lat, (double)loc->lon, base,
                 key[0] ? " with API key" : "");
        char *body = NULL;
        size_t len = 0;
        err = get(url, BODY_MAX, &body, &len);
        if (err == ESP_OK) {
            memset(out, 0, sizeof(*out));
            if (kfb_wx_parse(body, len, out)) {
                out->loc = *loc;
                out->fetched_at = time(NULL);
            } else {
                ESP_LOGW(TAG, "unexpected response (%u bytes)", (unsigned)len);
                err = ESP_ERR_INVALID_RESPONSE;
            }
            free(body);
        }
    }
    memset(key, 0, sizeof(key));
    memset(url, 0, 768);
    free(url);
    return err;
}

static esp_err_t lookup_ip(kfb_loc_t *out)
{
    static const char *const urls[] = {"https://ipapi.co/json/", "https://free.freeipapi.com/api/json/"};
    for (size_t i = 0; i < sizeof(urls) / sizeof(urls[0]); i++) {
        char *body = NULL;
        size_t len = 0;
        int status = 0;
        if (kfb_http_get(urls[i], 4096, &body, &len, &status) == ESP_OK) {
            bool ok = kfb_wx_parse_ip_location(body, len, out);
            free(body);
            if (ok) {
                ESP_LOGI(TAG, "IP location: %s (%.2f, %.2f)", out->name, (double)out->lat, (double)out->lon);
                return ESP_OK;
            }
        }
        ESP_LOGW(TAG, "IP location from %s failed (HTTP %d)", urls[i], status);
    }
    return ESP_ERR_NOT_FOUND;
}

static esp_err_t wx_fetch(kfb_feed_t *f, void *user)
{
    (void)user;
    if (s_want_ip) {
        s_want_ip = false;
        kfb_feed_set_activity(f, KFB_FEED_LOCATING);
        kfb_loc_t ip;
        bool found = lookup_ip(&ip) == ESP_OK;
        LOCK();
        s_ip_failed = !found;
        if (found) {
            s_loc = ip;
        }
        UNLOCK();
        if (found) {
            loc_save(&ip);
        }
        kfb_feed_set_activity(f, KFB_FEED_UPDATING);
    }
    kfb_loc_t loc;
    LOCK();
    loc = s_loc;
    UNLOCK();

    kfb_wx_t *fresh = malloc(sizeof(kfb_wx_t));
    if (!fresh) {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = fetch_forecast(&loc, fresh);
    if (err == ESP_OK) {
        LOCK();
        s_data = *fresh;
        s_has_data = true;
        UNLOCK();
        cache_write(fresh);
        kfb_feed_set_last_ok(f, fresh->fetched_at);
        ESP_LOGI(TAG, "updated: %.1f °C, code %u, %u days", (double)fresh->now.temp_c, fresh->now.code,
                 fresh->n_days);
    }
    free(fresh);
    return err;
}

/* ---------------- public API ---------------- */

esp_err_t kfb_weather_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    if (!s_mutex) {
        return ESP_ERR_NO_MEM;
    }
    loc_load(&s_loc);
    if (cache_read(&s_data)) {
        s_has_data = true;
        ESP_LOGI(TAG, "cache: %s, %.1f °C", s_data.loc.name, (double)s_data.now.temp_c);
        if (same_place(&s_data.loc, &s_loc)) {
            kfb_feed_set_last_ok(&s_feed, s_data.fetched_at);
        }
    }
    ESP_LOGI(TAG, "location: %s (%.3f, %.3f)", s_loc.name, (double)s_loc.lat, (double)s_loc.lon);
    return kfb_feed_register(&s_feed);
}

void kfb_weather_get(kfb_wx_t *data, kfb_wx_status_t *status)
{
    if (!s_mutex) {
        if (data) {
            memset(data, 0, sizeof(*data));
        }
        if (status) {
            memset(status, 0, sizeof(*status));
        }
        return;
    }
    kfb_feed_status_t fs;
    kfb_feed_status(&s_feed, &fs);
    LOCK();
    if (data) {
        *data = s_data;
    }
    if (status) {
        status->has_data = s_has_data;
        status->activity = (kfb_wx_activity_t)fs.activity;
        status->fails = fs.fails;
        status->last_err = fs.last_err;
        status->last_attempt = fs.last_attempt;
        status->no_network = fs.no_network;
        status->clock_unset = fs.clock_unset;
        status->ip_failed = s_ip_failed;
        status->generation = fs.generation;
    }
    UNLOCK();
}

uint32_t kfb_weather_generation(void)
{
    kfb_feed_status_t fs;
    kfb_feed_status(&s_feed, &fs);
    return fs.generation;
}

void kfb_weather_request(kfb_wx_req_t why)
{
    kfb_feed_request(&s_feed, why == KFB_WX_REQ_MANUAL ? KFB_FEED_REQ_MANUAL : KFB_FEED_REQ_APP_OPEN);
}

void kfb_weather_location(kfb_loc_t *out)
{
    if (!s_mutex) {
        kfb_city_loc(0, out);
        return;
    }
    LOCK();
    *out = s_loc;
    UNLOCK();
}

void kfb_weather_set_location(const kfb_loc_t *loc)
{
    LOCK();
    s_loc = *loc;
    s_ip_failed = false;
    UNLOCK();
    loc_save(loc);
    ESP_LOGI(TAG, "location set: %s (%.3f, %.3f)", loc->name, (double)loc->lat, (double)loc->lon);
    kfb_feed_request(&s_feed, KFB_FEED_REQ_FORCE);
}

void kfb_weather_request_ip_location(void)
{
    s_want_ip = true;
    kfb_feed_request(&s_feed, KFB_FEED_REQ_FORCE);
}
