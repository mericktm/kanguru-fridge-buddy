/* Host stand-ins for the phase 6-7 services, the network and the IMU
 * status, so the real app code can be rendered on a PC. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "freertos/task.h"
#include "kfb_core.h"
#include "kfb_feed.h"
#include "kfb_market.h"
#include "kfb_net.h"
#include "kfb_news.h"
#include "kfb_stocks.h"
#include "kfb_prayer.h"

const char *esp_err_to_name(esp_err_t e) { (void)e; return "ERR"; }

/* ---- FreeRTOS tasks as threads ---- */
typedef struct { void (*fn)(void *); void *arg; } th_t;
static void *th_main(void *p) { th_t t = *(th_t *)p; free(p); t.fn(t.arg); return NULL; }
void vTaskDelay(uint32_t ms) { usleep(ms * 1000); }
void vTaskDelete(TaskHandle_t t) { (void)t; pthread_exit(NULL); }
BaseType_t xTaskCreatePinnedToCore(void (*fn)(void *), const char *n, uint32_t s, void *a, int p, TaskHandle_t *o, int c)
{
    (void)n; (void)s; (void)p; (void)o; (void)c;
    th_t *t = malloc(sizeof(th_t));
    t->fn = fn; t->arg = a;
    pthread_t id;
    pthread_create(&id, NULL, th_main, t);
    pthread_detach(id);
    return pdPASS;
}

/* ---- feed status shared by the stubs ---- */
kfb_feed_status_t g_feed_st;
void kfb_feed_format_age(int64_t s, bool tr, char *out, int cap)
{
    if (s < 3600) snprintf(out, (size_t)cap, tr ? "%d dk önce" : "%d min ago", (int)(s / 60));
    else snprintf(out, (size_t)cap, tr ? "%d sa önce" : "%d h ago", (int)(s / 3600));
}

static char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    static char buf[65536];
    *len = f ? fread(buf, 1, sizeof(buf) - 1, f) : 0;
    if (f) fclose(f);
    buf[*len] = 0;
    return buf;
}

/* ---- market ---- */
static kfb_market_t s_mk;
bool g_mk_empty;
void mk_stub_load(const char *path)
{
    size_t len;
    char *b = slurp(path, &len);
    kfb_mk_parse(b, len, &s_mk);
    s_mk.fetched_at = time(NULL) - 300;
    s_mk.source_time = time(NULL) - 360;
}
void kfb_market_get(kfb_market_t *out, kfb_feed_status_t *st)
{
    if (out) { if (g_mk_empty) memset(out, 0, sizeof(*out)); else *out = s_mk; }
    if (st) *st = g_feed_st;
}
void kfb_market_request(kfb_feed_req_t why) { (void)why; }

/* ---- stocks: made-up sample values (layout only) ---- */
int g_st_mode;   /* 0 data, 1 no symbols, 2 loading */
void kfb_stocks_get(kfb_stocks_t *out, kfb_feed_status_t *st)
{
    memset(out, 0, sizeof(*out));
    if (st) *st = g_feed_st;
    if (g_st_mode == 1) return;
    static const char *sym[3] = {"THYAO", "ASELS", "BIMAS"};
    static const double price[3] = {302.25, 168.4, 512.0}, prev[3] = {298.5, 171.2, 512.0};
    for (int i = 0; i < 3; i++) {
        snprintf(out->s[i].sym, sizeof(out->s[i].sym), "%s", sym[i]);
        if (g_st_mode == 2) continue;
        kfb_stock_t *s = &out->s[i];
        s->ok = true;
        s->price = price[i];
        s->prev_close = prev[i];
        s->change_pct = (float)((price[i] - prev[i]) / prev[i] * 100);
        s->market_time = time(NULL) - 900;
        s->n = i == 2 ? 0 : 33;
        for (int k = 0; k < s->n; k++) {
            float t = k / 32.0f;
            s->pts[k] = (float)(prev[i] + (price[i] - prev[i]) * t + (k % 5 - 2) * 0.4 * (i + 1));
        }
    }
    out->fetched_at = time(NULL) - 300;
}
void kfb_stocks_request(kfb_feed_req_t why) { (void)why; }

/* ---- prayer times: made-up times for today and tomorrow (layout only) ---- */
void kfb_prayer_get(kfb_prayer_t *out, kfb_feed_status_t *st)
{
    if (st) *st = g_feed_st;
    if (!out) return;
    memset(out, 0, sizeof(*out));
    snprintf(out->place, sizeof(out->place), "Erzin");
    time_t now = time(NULL);
    for (int k = 0; k < 2; k++) {
        time_t t = now + k * 86400;
        struct tm tm;
        localtime_r(&t, &tm);
        kfb_pr_day_t *d = &out->d[out->n++];
        d->year = (uint16_t)(tm.tm_year + 1900); d->month = (uint8_t)(tm.tm_mon + 1); d->day = (uint8_t)tm.tm_mday;
        static const uint16_t m[KFB_PR_COUNT] = {6 * 60 + 2, 7 * 60 + 29, 12 * 60 + 38, 15 * 60 + 11, 17 * 60 + 38, 18 * 60 + 59};
        memcpy(d->min, m, sizeof(m));
        d->hijri_year = 1448; d->hijri_month = 6; d->hijri_day = (uint8_t)(10 + k);
    }
}
void kfb_prayer_request(kfb_feed_req_t why) { (void)why; }

/* ---- news ---- */
static kfb_news_t s_news;
void news_stub_load(const char *aa, const char *bbc)
{
    size_t len;
    kfb_news_item_t it[40];
    char *b = slurp(aa, &len);
    int n = kfb_rss_parse(b, len, 0, it, 20);
    b = slurp(bbc, &len);
    n += kfb_rss_parse(b, len, 1, it + n, 20);
    /* make them recent */
    time_t now = time(NULL);
    for (int i = 0; i < n; i++) it[i].pub = now - 600 * (i + 1) - (i == n - 1 ? 86400 : 0);
    n = kfb_news_merge(it, n);
    memcpy(s_news.item, it, sizeof(it[0]) * (size_t)n);
    s_news.count = (uint8_t)n;
    strcpy(s_news.src_name[0], "AA");
    strcpy(s_news.src_name[1], "BBC Türkçe");
    s_news.fetched_at = now - 240;
}
void kfb_news_get(kfb_news_t *out, kfb_feed_status_t *st)
{
    if (out) *out = s_news;
    if (st) *st = g_feed_st;
}
void kfb_news_request(kfb_feed_req_t why) { (void)why; }

/* ---- network ---- */
bool kfb_net_enabled(void) { return true; }
bool kfb_net_configured(void) { return true; }
esp_err_t kfb_net_session_begin(uint32_t t) { (void)t; usleep(100000); return ESP_OK; }
void kfb_net_session_end(void) {}
esp_err_t kfb_net_link_info(kfb_net_link_t *o)
{
    memset(o, 0, sizeof(*o));
    o->connected = true;
    strcpy(o->ssid, "TurkTelekom_TP03C8_2.4GHz");
    o->rssi = -63;
    o->channel = 11;
    o->phy = 'n';
    strcpy(o->auth, "WPA2");
    strcpy(o->ip, "192.168.1.47");
    strcpy(o->gateway, "192.168.1.1");
    uint8_t mac[6] = {0x24, 0x58, 0x7C, 0xA1, 0x3E, 0x90};
    memcpy(o->mac, mac, 6);
    o->tx_qdbm = 34;
    return ESP_OK;
}
int kfb_net_scan(kfb_ap_t *out, int max)
{
    static const struct { const char *s; int r; int c; } aps[] = {
        {"TurkTelekom_TP03C8_2.4GHz", -63, 11}, {"SUPERONLINE_WiFi_7741", -71, 6}, {"Vodafone-AB12", -78, 1},
        {"", -84, 6}, {"Komsu_Ev", -88, 13}, {"TP-Link_5G_Ext", -90, 3}, {"DIRECT-xy-Printer", -92, 6}};
    usleep(300000);
    int n = 0;
    for (; n < (int)(sizeof(aps) / sizeof(aps[0])) && n < max; n++) {
        memset(&out[n], 0, sizeof(out[n]));
        snprintf(out[n].ssid, sizeof(out[n].ssid), "%s", aps[n].s);
        out[n].rssi = (int8_t)aps[n].r;
        out[n].channel = (uint8_t)aps[n].c;
        strcpy(out[n].auth, "WPA2");
    }
    return n;
}

/* ---- IMU status for the level ---- */
float g_acc[3] = {0.035f, 0.999f, 0.02f};   /* upright, turned ~2 deg */
void kfb_status_get(kfb_status_t *out)
{
    memset(out, 0, sizeof(*out));
    out->imu_ok = true;
    out->ax = g_acc[0];
    out->ay = g_acc[1];
    out->az = g_acc[2];
}
