#pragma once

/* Borsa Istanbul stocks: data model and parsing. Pure C + cJSON, host tested.
 *
 * Up to three symbols, chosen in the admin panel (NVS kfb_st/syms,
 * "THYAO,ASELS,BIMAS"). Two sources:
 *   - default, no key: Yahoo Finance chart JSON for "<SYM>.IS" (15-minute
 *     bars of the last trading day; prices are delayed ~15 min). Not an
 *     official API: it can change or stop without notice.
 *   - with an oanor.com key (admin panel > API keys, header x-oanor-key):
 *     /v1/quote?hisse=<SYM> (close and daily change, no intraday bars).
 * Last good values live in LittleFS (/data/st.bin) and are shown offline. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KFB_ST_MAX     3
#define KFB_ST_SYM_LEN 9     /* "THYAO" + room; BIST codes are 3-6 letters/digits */
#define KFB_ST_POINTS  36    /* intraday line: 15-minute bars of one session */

typedef struct {
    bool ok;
    char sym[KFB_ST_SYM_LEN];
    double price;            /* TRY */
    double prev_close;       /* 0 if unknown */
    float change_pct;        /* vs the previous close */
    int64_t market_time;     /* unix time of the price, 0 if unknown */
    uint8_t n;               /* points in pts */
    float pts[KFB_ST_POINTS];
} kfb_stock_t;

typedef struct {
    kfb_stock_t s[KFB_ST_MAX];
    int64_t fetched_at;      /* device clock */
} kfb_stocks_t;

/* " thyao.is " -> "THYAO". false if empty or not 2..8 letters / digits. */
bool kfb_st_normalize(const char *in, char *out, size_t cap);
/* "THYAO, asels;bimas" -> up to KFB_ST_MAX normalized, duplicates dropped.
 * Returns how many; invalid entries are skipped and counted in *bad. */
int kfb_st_parse_list(const char *list, char out[][KFB_ST_SYM_LEN], int max, int *bad);
/* The stored form: "THYAO,ASELS". */
void kfb_st_join(char syms[][KFB_ST_SYM_LEN], int n, char *out, size_t cap);

/* Yahoo chart JSON (chart.result[0]). out->sym is left as is. */
bool kfb_st_parse_yahoo(const char *json, size_t len, kfb_stock_t *out);
/* oanor quote JSON ({"data": {"close":.., "change_percent":.., "date":"2026-06-12"}}). */
bool kfb_st_parse_oanor(const char *json, size_t len, kfb_stock_t *out);

/* Borsa Istanbul continuous trading: Mon-Fri 10:00-18:00 Istanbul (UTC+3).
 * margin_min widens the window on both ends. Holidays are not known. */
bool kfb_st_market_open(int64_t utc, int margin_min);

#ifdef __cplusplus
}
#endif
