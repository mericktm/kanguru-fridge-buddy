#pragma once

#include "esp_err.h"
#include "kfb_daily_data.h"
#include "kfb_feed.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Daily content (product spec 5.9, plan change 21.11.2026):
 *   - Günün bilgisi: Wikipedia "On this day" (selected events), tr or en
 *     by the UI language; without any download yet, a built-in kangaroo fact.
 *   - Günün şarkısı: Apple Music Türkiye most-played chart (keyless RSS);
 *     only title, artist and year are shown. No sound, no lyrics.
 * Fetched once per local calendar day (kfb_feed with a "due" check), kept in
 * /data/daily.bin. Offline: the last saved content stays. */

esp_err_t kfb_daily_init(void);
void kfb_daily_get(kfb_daily_t *out, kfb_feed_status_t *status);
void kfb_daily_request(kfb_feed_req_t why);
/* Something new the user has not opened yet (home bubble, curious mood). */
bool kfb_daily_unseen(void);
void kfb_daily_set_seen(bool seen);   /* the app sets it; false: console test */
int32_t kfb_daily_today(void);   /* local date, days since 1970; 0 if the clock is unset */

#ifdef __cplusplus
}
#endif
