#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "kfb_app.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Internet data feeds (weather, gold / currency, news) on one schedule.
 *
 * Offline-first: one background task decides which feeds are due, opens a
 * single short Wi-Fi session for all of them (syncing the clock first when
 * needed: TLS checks dates), runs their fetch functions one after another
 * and closes the session. Each feed keeps its own data and cache; this
 * module only does the scheduling, retries and messages:
 *
 *   - background refresh when the data is older than age_background_s,
 *   - refresh when its app opens and the data is older than age_open_s,
 *   - manual refresh (pull down) at most every 30 s,
 *   - failures: backoff 5 / 15 / 30 / 60 min; the first failure is
 *     silent, after 3 in a row one small notification, not repeated
 *     until the feed succeeds again,
 *   - a short "Data updated" toast after a refresh the user asked for
 *     (app open or pull down); background refreshes stay silent.
 *
 * No user setting for intervals (product spec). Wi-Fi association and HTTP
 * requests have separate timeouts (kfb_net). */

typedef enum {
    KFB_FEED_IDLE = 0,
    KFB_FEED_UPDATING,
    KFB_FEED_LOCATING,   /* weather: IP lookup before the forecast */
} kfb_feed_activity_t;

typedef enum {
    KFB_FEED_REQ_APP_OPEN = 0,
    KFB_FEED_REQ_MANUAL,
    KFB_FEED_REQ_FORCE,  /* the request changed (e.g. new location): fetch now */
} kfb_feed_req_t;

typedef struct kfb_feed kfb_feed_t;

/* Runs in the feed task with a Wi-Fi session open and the clock valid. */
typedef esp_err_t (*kfb_feed_fetch_fn)(kfb_feed_t *feed, void *user);
/* Optional: decides background refreshes instead of age_background_s
 * (e.g. "once per calendar day"). now may be an unset clock (clock_ok false). */
typedef bool (*kfb_feed_due_fn)(kfb_feed_t *feed, void *user, int64_t now, bool clock_ok);

struct kfb_feed {
    /* set by the owner before kfb_feed_register() */
    const char *name;              /* "weather" (logs, KFB_EV_DATA_UPDATED) */
    const char *title_tr, *title_en;   /* "Hava durumu" (warning text) */
    kfb_icon_t icon;
    uint32_t age_background_s;     /* 0 = no background refresh */
    uint32_t age_open_s;
    kfb_feed_fetch_fn fetch;
    kfb_feed_due_fn due;           /* optional */
    void *user;

    /* runtime: read with kfb_feed_status() */
    int64_t last_ok;               /* unix time of the data shown, 0 = none */
    int64_t last_attempt;
    int64_t next_retry;
    esp_err_t last_err;
    uint8_t fails;
    bool warned;
    uint8_t activity;
    uint32_t pending;
    uint32_t generation;
};

typedef struct {
    kfb_feed_activity_t activity;
    uint8_t fails;
    esp_err_t last_err;
    int64_t last_attempt;
    int64_t last_ok;
    bool no_network;               /* Wi-Fi off or no credentials */
    bool clock_unset;
    uint32_t generation;           /* changes on every status or data change */
} kfb_feed_status_t;

esp_err_t kfb_feed_register(kfb_feed_t *feed);
/* For diagnostics (console `feeds`). */
int kfb_feed_count(void);
kfb_feed_t *kfb_feed_at(int i);
/* Update rounds that failed before any feed ran (Wi-Fi or clock). Their feeds
 * are counted as failed in kfb_feed_totals() too. */
uint32_t kfb_feed_no_session(void);
esp_err_t kfb_feed_start(void);

/* Power manager: pause all fetching (critical battery); kick = check now
 * (after the screen wakes). Pending app requests are kept while paused. */
void kfb_feed_set_paused(bool paused);
bool kfb_feed_paused(void);
void kfb_feed_kick(void);
/* Fetches since boot, all feeds (long-run test log). */
void kfb_feed_totals(uint32_t *ok, uint32_t *fail);

void kfb_feed_request(kfb_feed_t *feed, kfb_feed_req_t why);
void kfb_feed_status(kfb_feed_t *feed, kfb_feed_status_t *out);

/* For the owners: */
void kfb_feed_set_last_ok(kfb_feed_t *feed, int64_t t);      /* e.g. from the cache at boot */
void kfb_feed_set_activity(kfb_feed_t *feed, kfb_feed_activity_t a);
void kfb_feed_changed(kfb_feed_t *feed);                     /* data changed outside a fetch */

/* "5 dk önce" / "5 min ago" (shared by the apps). */
void kfb_feed_format_age(int64_t seconds, bool turkish, char *out, int cap);

#ifdef __cplusplus
}
#endif
