#include "kfb_market.h"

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

static const char *TAG = "kfb_mk";

#define NS            "kfb_mk"
#define KEY_URL       "url"
#define CACHE_PATH    KFB_FS_BASE "/mk.bin"
#define CACHE_MAGIC   0x314B4D4Bu   /* "KMK1" */
#define BODY_MAX      (48 * 1024)

/* Default and fallback sources (same provider, two hosts / layouts). */
static const char *const k_sources[] = {
    "https://finans.truncgil.com/v4/today.json",
    "https://finance.truncgil.com/api/today.json",
};

typedef struct {
    uint32_t magic;
    uint16_t size;
    uint16_t reserved;
    uint32_t crc;
} hdr_t;

static SemaphoreHandle_t s_mutex;
static kfb_market_t s_data;
static esp_err_t mk_fetch(kfb_feed_t *f, void *user);

static kfb_feed_t s_feed = {
    .name = "market",
    .title_tr = "Altın ve döviz",
    .title_en = "Gold and currency",
    .icon = KFB_ICON_GOLD,
    .age_background_s = 60 * 60,
    .age_open_s = 10 * 60,
    .fetch = mk_fetch,
};

static void cache_write(const kfb_market_t *d)
{
    uint8_t buf[sizeof(hdr_t) + sizeof(kfb_market_t)];
    hdr_t h = {.magic = CACHE_MAGIC, .size = sizeof(kfb_market_t)};
    h.crc = esp_rom_crc32_le(0, (const uint8_t *)d, sizeof(*d));
    memcpy(buf, &h, sizeof(h));
    memcpy(buf + sizeof(h), d, sizeof(*d));
    if (kfb_fs_write_atomic(CACHE_PATH, buf, sizeof(buf)) != ESP_OK) {
        ESP_LOGW(TAG, "cache write failed");
    }
}

static bool cache_read(kfb_market_t *d)
{
    uint8_t buf[sizeof(hdr_t) + sizeof(kfb_market_t)];
    size_t len = 0;
    if (kfb_fs_read(CACHE_PATH, buf, sizeof(buf), &len) != ESP_OK || len != sizeof(buf)) {
        return false;
    }
    hdr_t h;
    memcpy(&h, buf, sizeof(h));
    if (h.magic != CACHE_MAGIC || h.size != sizeof(kfb_market_t)) {
        return false;
    }
    memcpy(d, buf + sizeof(h), sizeof(*d));
    return esp_rom_crc32_le(0, (const uint8_t *)d, sizeof(*d)) == h.crc;
}

static esp_err_t try_source(const char *url, kfb_market_t *out)
{
    char *body = NULL;
    size_t len = 0;
    int status = 0;
    esp_err_t err = kfb_http_get(url, BODY_MAX, &body, &len, &status);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "%s: %s (HTTP %d)", url, esp_err_to_name(err), status);
        return err;
    }
    bool ok = kfb_mk_parse(body, len, out);
    free(body);
    if (!ok) {
        ESP_LOGW(TAG, "%s: unexpected response (%u bytes)", url, (unsigned)len);
        return ESP_ERR_INVALID_RESPONSE;
    }
    return ESP_OK;
}

static esp_err_t mk_fetch(kfb_feed_t *f, void *user)
{
    (void)user;
    kfb_market_t *fresh = malloc(sizeof(kfb_market_t));
    if (!fresh) {
        return ESP_ERR_NO_MEM;
    }
    char custom[128] = "";
    kfb_nvs_get_str(NS, KEY_URL, custom, sizeof(custom));
    esp_err_t err = ESP_FAIL;
    if (custom[0]) {
        err = try_source(custom, fresh);
    }
    for (size_t i = 0; err != ESP_OK && i < sizeof(k_sources) / sizeof(k_sources[0]); i++) {
        err = try_source(k_sources[i], fresh);
    }
    if (err == ESP_OK) {
        fresh->fetched_at = time(NULL);
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        s_data = *fresh;
        xSemaphoreGive(s_mutex);
        cache_write(fresh);
        kfb_feed_set_last_ok(f, fresh->fetched_at);
        ESP_LOGI(TAG, "gram %.2f / %.2f, USD %.4f / %.4f", fresh->p[KFB_MK_GRAM].buy, fresh->p[KFB_MK_GRAM].sell,
                 fresh->p[KFB_MK_USD].buy, fresh->p[KFB_MK_USD].sell);
    }
    free(fresh);
    return err;
}

esp_err_t kfb_market_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    if (!s_mutex) {
        return ESP_ERR_NO_MEM;
    }
    if (cache_read(&s_data)) {
        kfb_feed_set_last_ok(&s_feed, s_data.fetched_at);
        ESP_LOGI(TAG, "cache: gram %.2f TRY", s_data.p[KFB_MK_GRAM].sell);
    }
    return kfb_feed_register(&s_feed);
}

void kfb_market_get(kfb_market_t *out, kfb_feed_status_t *status)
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
        *out = s_data;
        xSemaphoreGive(s_mutex);
    }
}

void kfb_market_request(kfb_feed_req_t why)
{
    kfb_feed_request(&s_feed, why);
}
