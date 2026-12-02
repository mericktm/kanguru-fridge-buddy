#include "kfb_news.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_log.h"
#include "esp_rom_crc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "kfb_net.h"
#include "kfb_storage.h"

static const char *TAG = "kfb_news";

#define NS             "kfb_news"
#define CACHE_PATH     KFB_FS_BASE "/news.bin"
#define CACHE_MAGIC    0x3157454Eu   /* "NEW1" */
#define FEED_PREFIX    (96 * 1024)   /* the newest items come first */
#define PER_SOURCE     15

static const char *const k_default_name[KFB_NEWS_SOURCES] = {"AA", "BBC Türkçe", NULL, NULL};
static const char *const k_default_url[KFB_NEWS_SOURCES] = {
    "https://www.aa.com.tr/tr/rss/default?cat=guncel",
    "https://feeds.bbci.co.uk/turkce/rss.xml",
    NULL,
    NULL,
};

typedef struct {
    uint32_t magic;
    uint32_t size;
    uint32_t crc;
} hdr_t;

static SemaphoreHandle_t s_mutex;
static kfb_news_t *s_data;   /* PSRAM */
static esp_err_t news_fetch(kfb_feed_t *f, void *user);

static kfb_feed_t s_feed = {
    .name = "news",
    .title_tr = "Haberler",
    .title_en = "News",
    .icon = KFB_ICON_NEWS,
    .age_background_s = 60 * 60,
    .age_open_s = 15 * 60,
    .fetch = news_fetch,
};

bool kfb_news_source(int i, char *name, size_t name_cap, char *url, size_t url_cap)
{
    if (i < 0 || i >= KFB_NEWS_SOURCES) {
        return false;
    }
    char key[8], buf[200];
    snprintf(key, sizeof(key), "src%d", i);
    if (kfb_nvs_get_str(NS, key, buf, sizeof(buf)) == ESP_OK) {
        if (!buf[0]) {
            return false;   /* explicitly cleared */
        }
        char *bar = strchr(buf, '|');
        if (!bar) {
            return false;
        }
        *bar = '\0';
        snprintf(name, name_cap, "%.*s", (int)name_cap - 1, buf);
        snprintf(url, url_cap, "%.*s", (int)url_cap - 1, bar + 1);
        return true;
    }
    if (!k_default_url[i]) {
        return false;
    }
    snprintf(name, name_cap, "%s", k_default_name[i]);
    snprintf(url, url_cap, "%s", k_default_url[i]);
    return true;
}

esp_err_t kfb_news_set_source(int i, const char *name, const char *url)
{
    if (i < 0 || i >= KFB_NEWS_SOURCES) {
        return ESP_ERR_INVALID_ARG;
    }
    char key[8], buf[200];
    snprintf(key, sizeof(key), "src%d", i);
    if (!url) {
        buf[0] = '\0';
    } else if (strncmp(url, "https://", 8) != 0 || strchr(name, '|') ||
               (size_t)snprintf(buf, sizeof(buf), "%s|%s", name, url) >= sizeof(buf)) {
        return ESP_ERR_INVALID_ARG;
    }
    return kfb_nvs_set_str(NS, key, buf);
}

static void cache_write(const kfb_news_t *d)
{
    size_t total = sizeof(hdr_t) + sizeof(kfb_news_t);
    uint8_t *buf = malloc(total);
    if (!buf) {
        return;
    }
    hdr_t h = {.magic = CACHE_MAGIC, .size = sizeof(kfb_news_t)};
    h.crc = esp_rom_crc32_le(0, (const uint8_t *)d, sizeof(*d));
    memcpy(buf, &h, sizeof(h));
    memcpy(buf + sizeof(h), d, sizeof(*d));
    if (kfb_fs_write_atomic(CACHE_PATH, buf, total) != ESP_OK) {
        ESP_LOGW(TAG, "cache write failed");
    }
    free(buf);
}

static bool cache_read(kfb_news_t *d)
{
    size_t total = sizeof(hdr_t) + sizeof(kfb_news_t), len = 0;
    uint8_t *buf = malloc(total);
    if (!buf) {
        return false;
    }
    bool ok = false;
    if (kfb_fs_read(CACHE_PATH, buf, total, &len) == ESP_OK && len == total) {
        hdr_t h;
        memcpy(&h, buf, sizeof(h));
        if (h.magic == CACHE_MAGIC && h.size == sizeof(kfb_news_t)) {
            memcpy(d, buf + sizeof(h), sizeof(*d));
            ok = esp_rom_crc32_le(0, (const uint8_t *)d, sizeof(*d)) == h.crc;
        }
    }
    free(buf);
    return ok;
}

static esp_err_t news_fetch(kfb_feed_t *f, void *user)
{
    (void)user;
    kfb_news_t *fresh = calloc(1, sizeof(kfb_news_t));
    kfb_news_item_t *all = calloc(KFB_NEWS_SOURCES * PER_SOURCE, sizeof(kfb_news_item_t));
    if (!fresh || !all) {
        free(fresh);
        free(all);
        return ESP_ERR_NO_MEM;
    }
    int n = 0, ok_sources = 0;
    for (int i = 0; i < KFB_NEWS_SOURCES; i++) {
        char url[180];
        if (!kfb_news_source(i, fresh->src_name[i], sizeof(fresh->src_name[i]), url, sizeof(url))) {
            continue;
        }
        char *body = NULL;
        size_t len = 0;
        int status = 0;
        esp_err_t err = kfb_http_get_ex(url, FEED_PREFIX, true, &body, &len, &status);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "%s: %s (HTTP %d)", fresh->src_name[i], esp_err_to_name(err), status);
            continue;
        }
        int got = kfb_rss_parse(body, len, (uint8_t)i, all + n, PER_SOURCE);
        free(body);
        ESP_LOGI(TAG, "%s: %d headlines (%u bytes)", fresh->src_name[i], got, (unsigned)len);
        if (got > 0) {
            n += got;
            ok_sources++;
        }
    }
    esp_err_t err = ESP_ERR_NOT_FOUND;
    if (ok_sources > 0) {
        n = kfb_news_merge(all, n);
        memcpy(fresh->item, all, (size_t)n * sizeof(kfb_news_item_t));
        fresh->count = (uint8_t)n;
        fresh->fetched_at = time(NULL);
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        *s_data = *fresh;
        xSemaphoreGive(s_mutex);
        cache_write(fresh);
        kfb_feed_set_last_ok(f, fresh->fetched_at);
        err = ESP_OK;
    }
    free(all);
    free(fresh);
    return err;
}

esp_err_t kfb_news_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    s_data = calloc(1, sizeof(kfb_news_t));
    if (!s_mutex || !s_data) {
        return ESP_ERR_NO_MEM;
    }
    if (cache_read(s_data)) {
        kfb_feed_set_last_ok(&s_feed, s_data->fetched_at);
        ESP_LOGI(TAG, "cache: %u headlines", s_data->count);
    } else {
        memset(s_data, 0, sizeof(*s_data));
    }
    return kfb_feed_register(&s_feed);
}

void kfb_news_get(kfb_news_t *out, kfb_feed_status_t *status)
{
    if (status) {
        kfb_feed_status(&s_feed, status);
    }
    if (out) {
        if (!s_mutex) {
            memset(out, 0, sizeof(*out));
            return;
        }
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        *out = *s_data;
        xSemaphoreGive(s_mutex);
    }
}

void kfb_news_request(kfb_feed_req_t why)
{
    kfb_feed_request(&s_feed, why);
}
