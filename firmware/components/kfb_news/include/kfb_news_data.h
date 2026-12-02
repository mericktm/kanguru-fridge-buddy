#pragma once

/* News data model and RSS / Atom parsing. Pure C, host tested. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KFB_NEWS_MAX      30
#define KFB_NEWS_TITLE    128
#define KFB_NEWS_SOURCES  4

typedef struct {
    char title[KFB_NEWS_TITLE];   /* cleaned, UTF-8, only glyphs the UI font has */
    int64_t pub;                  /* published, unix time; 0 if unknown */
    uint8_t src;                  /* index into kfb_news_t.src_name */
} kfb_news_item_t;

typedef struct {
    uint8_t count;
    kfb_news_item_t item[KFB_NEWS_MAX];   /* newest first */
    char src_name[KFB_NEWS_SOURCES][20];
    int64_t fetched_at;
} kfb_news_t;

/* Items of one RSS 2.0 or Atom document (a prefix of it is fine: an item
 * cut off at the end is skipped). Returns how many were written. */
int kfb_rss_parse(const char *xml, size_t len, uint8_t src, kfb_news_item_t *out, int max);

/* RFC 822 ("Fri, 20 Nov 2026 10:00:00 +0300", "GMT", "Z") or ISO 8601
 * ("2026-11-20T10:00:00+03:00"). 0 if not understood. */
int64_t kfb_rss_parse_date(const char *s);

/* In place: CDATA, tags and entities removed, whitespace collapsed, quotes
 * and letters the font lacks mapped (“ ” -> ", â -> a ...), unknown symbols
 * dropped, cut at max bytes (UTF-8 safe, "…" when cut). */
void kfb_text_clean(char *s, size_t max);

/* Newest first, duplicates (same title) removed, at most KFB_NEWS_MAX. */
int kfb_news_merge(kfb_news_item_t *items, int n);

#ifdef __cplusplus
}
#endif
