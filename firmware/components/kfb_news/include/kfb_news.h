#pragma once

#include "esp_err.h"
#include "kfb_feed.h"
#include "kfb_news_data.h"

#ifdef __cplusplus
extern "C" {
#endif

/* News headlines from RSS feeds (Türkiye and world).
 *
 * Default sources: Anadolu Ajansı (güncel) and BBC Türkçe. Up to 4 sources
 * can be set in NVS (kfb_news/src0..src3 = "Name|https://..."), by the
 * console or the admin panel. Only the headline, source and time are kept
 * (no article text). The newest 30 headlines live in LittleFS
 * (/data/news.bin) and are shown offline.
 * Refresh (kfb_feed): 60 min in the background, 15 min when the app opens. */

esp_err_t kfb_news_init(void);
/* out is large (~4.5 KB): allocate it, do not put it on a small stack. */
void kfb_news_get(kfb_news_t *out, kfb_feed_status_t *status);
void kfb_news_request(kfb_feed_req_t why);

/* Source i (0..3): name and URL; false if unused. */
bool kfb_news_source(int i, char *name, size_t name_cap, char *url, size_t url_cap);
esp_err_t kfb_news_set_source(int i, const char *name, const char *url);   /* url NULL: clear */

#ifdef __cplusplus
}
#endif
