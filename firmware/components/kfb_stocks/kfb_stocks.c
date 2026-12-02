#include "kfb_stocks.h"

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

static const char *TAG = "kfb_st";

#define CACHE_PATH  KFB_FS_BASE "/st.bin"
#define CACHE_MAGIC 0x31545354u   /* "TST1" */
#define BODY_MAX    (32 * 1024)
#define YAHOO_URL   "https://query1.finance.yahoo.com/v8/finance/chart/%s.IS?range=1d&interval=15m"

typedef struct {
    uint32_t magic;
    uint16_t size;
    uint16_t reserved;
    uint32_t crc;
} hdr_t;

static SemaphoreHandle_t s_mutex;
static kfb_stocks_t s_data;
static esp_err_t st_fetch(kfb_feed_t *f, void *user);
static bool st_due(kfb_feed_t *f, void *user, int64_t now, bool clock_ok);

static kfb_feed_t s_feed = {
    .name = "stocks",
    .title_tr = "Borsa",
    .title_en = "Stocks",
    .icon = KFB_ICON_STOCKS,
    .age_background_s = 30 * 60,
    .age_open_s = 5 * 60,
    .fetch = st_fetch,
    .due = st_due,
};

/* Background refresh: every 30 min while the market is open (with a margin
 * for the closing price), otherwise once when the data is from before the
 * last close. */
static bool st_due(kfb_feed_t *f, void *user, int64_t now, bool clock_ok)
{
    (void)user;
    char syms[KFB_ST_MAX][KFB_ST_SYM_LEN];
    if (kfb_stocks_symbols(syms) == 0) {
        return false;
    }
    int64_t age = f->last_ok ? now - f->last_ok : INT64_MAX;
    if (!clock_ok) {
        return age > 30 * 60;
    }
    if (kfb_st_market_open(now, 20)) {
        return age >= 30 * 60;
    }
    return age >= 6 * 3600;
}

static void cache_write(const kfb_stocks_t *d)
{
    uint8_t *buf = malloc(sizeof(hdr_t) + sizeof(kfb_stocks_t));
    if (!buf) {
        return;
    }
    hdr_t h = {.magic = CACHE_MAGIC, .size = sizeof(kfb_stocks_t)};
    h.crc = esp_rom_crc32_le(0, (const uint8_t *)d, sizeof(*d));
    memcpy(buf, &h, sizeof(h));
    memcpy(buf + sizeof(h), d, sizeof(*d));
    if (kfb_fs_write_atomic(CACHE_PATH, buf, sizeof(hdr_t) + sizeof(kfb_stocks_t)) != ESP_OK) {
        ESP_LOGW(TAG, "cache write failed");
    }
    free(buf);
}

static bool cache_read(kfb_stocks_t *d)
{
    size_t cap = sizeof(hdr_t) + sizeof(kfb_stocks_t), len = 0;
    uint8_t *buf = malloc(cap);
    if (!buf) {
        return false;
    }
    bool ok = false;
    if (kfb_fs_read(CACHE_PATH, buf, cap, &len) == ESP_OK && len == cap) {
        hdr_t h;
        memcpy(&h, buf, sizeof(h));
        if (h.magic == CACHE_MAGIC && h.size == sizeof(kfb_stocks_t)) {
            memcpy(d, buf + sizeof(h), sizeof(*d));
            ok = esp_rom_crc32_le(0, (const uint8_t *)d, sizeof(*d)) == h.crc;
        }
    }
    free(buf);
    return ok;
}

int kfb_stocks_symbols(char out[KFB_ST_MAX][KFB_ST_SYM_LEN])
{
    char list[64] = "";
    kfb_nvs_get_str(KFB_ST_NS, KFB_ST_KEY_SYMS, list, sizeof(list));
    return kfb_st_parse_list(list, out, KFB_ST_MAX, NULL);
}

const char *kfb_stocks_source(void)
{
    char key[96] = "";
    kfb_nvs_get_str(KFB_ST_NS, KFB_ST_KEY_API, key, sizeof(key));
    return key[0] ? "oanor" : "yahoo";
}

static esp_err_t fetch_one(const char *sym, const char *key, const char *base, kfb_stock_t *out)
{
    char url[256];
    char *body = NULL;
    size_t len = 0;
    int status = 0;
    esp_err_t err;
    if (key[0]) {
        snprintf(url, sizeof(url), "%s/v1/quote?hisse=%s", base, sym);
        err = kfb_http_get_hdr(url, "x-oanor-key", key, BODY_MAX, &body, &len, &status);
    } else {
        snprintf(url, sizeof(url), YAHOO_URL, sym);
        err = kfb_http_get(url, BODY_MAX, &body, &len, &status);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "%s: %s (HTTP %d)", sym, esp_err_to_name(err), status);
        return err;
    }
    bool ok = key[0] ? kfb_st_parse_oanor(body, len, out) : kfb_st_parse_yahoo(body, len, out);
    free(body);
    if (!ok) {
        ESP_LOGW(TAG, "%s: unexpected response (%u bytes)", sym, (unsigned)len);
        return ESP_ERR_INVALID_RESPONSE;
    }
    strlcpy(out->sym, sym, sizeof(out->sym));
    return ESP_OK;
}

static esp_err_t st_fetch(kfb_feed_t *f, void *user)
{
    (void)user;
    char syms[KFB_ST_MAX][KFB_ST_SYM_LEN];
    int n = kfb_stocks_symbols(syms);
    if (n == 0) {
        return ESP_OK;   /* nothing chosen: nothing to fail */
    }
    char key[96] = "", base[160] = "";
    kfb_nvs_get_str(KFB_ST_NS, KFB_ST_KEY_API, key, sizeof(key));
    kfb_nvs_get_str(KFB_ST_NS, KFB_ST_KEY_BASE, base, sizeof(base));
    if (!base[0] || strncmp(base, "https://", 8) != 0) {
        snprintf(base, sizeof(base), "%s", KFB_ST_BASE_DEFAULT);
    }

    kfb_stocks_t *fresh = calloc(1, sizeof(kfb_stocks_t));
    if (!fresh) {
        return ESP_ERR_NO_MEM;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    kfb_stocks_t old = s_data;
    xSemaphoreGive(s_mutex);

    int good = 0;
    esp_err_t last = ESP_FAIL;
    for (int i = 0; i < n; i++) {
        kfb_stock_t *o = &fresh->s[i];
        esp_err_t e = fetch_one(syms[i], key, base, o);
        if (e == ESP_OK) {
            good++;
            ESP_LOGI(TAG, "%s %.2f (%+.2f%%), %u points", o->sym, o->price, o->change_pct, o->n);
        } else {
            last = e;
            /* keep the last good value of the same symbol */
            memset(o, 0, sizeof(*o));
            strlcpy(o->sym, syms[i], sizeof(o->sym));
            for (int k = 0; k < KFB_ST_MAX; k++) {
                if (old.s[k].ok && !strcmp(old.s[k].sym, syms[i])) {
                    *o = old.s[k];
                }
            }
        }
    }
    esp_err_t err = good > 0 ? ESP_OK : last;
    fresh->fetched_at = good > 0 ? time(NULL) : old.fetched_at;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_data = *fresh;
    xSemaphoreGive(s_mutex);
    if (good > 0) {
        cache_write(fresh);
        kfb_feed_set_last_ok(f, fresh->fetched_at);
    }
    free(fresh);
    return err;
}

esp_err_t kfb_stocks_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    if (!s_mutex) {
        return ESP_ERR_NO_MEM;
    }
    if (cache_read(&s_data)) {
        kfb_feed_set_last_ok(&s_feed, s_data.fetched_at);
    }
    return kfb_feed_register(&s_feed);
}

void kfb_stocks_get(kfb_stocks_t *out, kfb_feed_status_t *status)
{
    if (status) {
        kfb_feed_status(&s_feed, status);
    }
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    if (!s_mutex) {
        return;
    }
    char syms[KFB_ST_MAX][KFB_ST_SYM_LEN];
    int n = kfb_stocks_symbols(syms);
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    out->fetched_at = s_data.fetched_at;
    for (int i = 0; i < n; i++) {
        strlcpy(out->s[i].sym, syms[i], sizeof(out->s[i].sym));
        for (int k = 0; k < KFB_ST_MAX; k++) {
            if (s_data.s[k].ok && !strcmp(s_data.s[k].sym, syms[i])) {
                out->s[i] = s_data.s[k];
            }
        }
    }
    xSemaphoreGive(s_mutex);
}

int kfb_stocks_set_symbols(const char *list, int *bad)
{
    char syms[KFB_ST_MAX][KFB_ST_SYM_LEN];
    int n = kfb_st_parse_list(list, syms, KFB_ST_MAX, bad);
    char joined[64];
    kfb_st_join(syms, n, joined, sizeof(joined));
    kfb_nvs_set_str(KFB_ST_NS, KFB_ST_KEY_SYMS, joined);
    ESP_LOGI(TAG, "symbols: %s", joined[0] ? joined : "(none)");
    kfb_feed_request(&s_feed, KFB_FEED_REQ_FORCE);
    return n;
}

void kfb_stocks_request(kfb_feed_req_t why)
{
    kfb_feed_request(&s_feed, why);
}
