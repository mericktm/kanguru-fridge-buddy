#pragma once

/* Gold / currency data model and parsing. Pure C + cJSON, host tested. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Gold and currency prices (the Gold and Currency apps share one feed).
 *
 * Source: Truncgil Finans JSON (free, no key), configurable in NVS
 * (kfb_mk/url, written by the console or the admin panel). The parser
 * accepts the v4 layout ({"GRA": {"Buying": .., "Selling": ..}, ...}), the
 * nested "Rates" layout and the older Turkish layout ("gram-altin":
 * {"Alış": "6.125,34"}), so a source change needs no firmware update.
 * Last good prices live in LittleFS (/data/mk.bin) and are shown offline.
 * Refresh (kfb_feed): 60 min in the background, 10 min when an app opens. */

typedef enum {
    KFB_MK_GRAM = 0,
    KFB_MK_QUARTER,      /* çeyrek */
    KFB_MK_HALF,         /* yarım */
    KFB_MK_REPUBLIC,     /* Cumhuriyet altını */
    KFB_MK_USD,
    KFB_MK_EUR,
    KFB_MK_GBP,
    KFB_MK_COUNT,
} kfb_mk_item_t;

typedef struct {
    bool ok;
    double buy, sell;    /* TRY */
    float change_pct;    /* daily change, 0 if the source has none */
} kfb_mk_price_t;

typedef struct {
    kfb_mk_price_t p[KFB_MK_COUNT];
    int64_t source_time;     /* the source's own update time (unix), 0 if unknown */
    int64_t fetched_at;      /* device clock */
} kfb_market_t;

/* ---- parsing (pure, host tested) ---- */
bool kfb_mk_parse(const char *json, size_t len, kfb_market_t *out);
/* "6.125,34" -> 6125.34, "336,1900" -> 336.19, "45.89" -> 45.89, numbers as is. */
bool kfb_mk_parse_number(const char *s, double *out);
/* "2026-06-01 20:19:01" in Europe/Istanbul (UTC+3) -> unix time. */
int64_t kfb_mk_parse_time(const char *s);
/* Turkish grouping: 6125.34 -> "6.125,34" (decimals 0..2); English "6,125.34". */
void kfb_mk_format(double v, int decimals, bool turkish, char *out, size_t cap);

const char *kfb_mk_name(kfb_mk_item_t item, bool turkish);

#ifdef __cplusplus
}
#endif
