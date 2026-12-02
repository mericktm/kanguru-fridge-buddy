#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "kfb_wx_data.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Weather service (Open-Meteo, no key needed for non-commercial use).
 *
 * Offline-first: the last good forecast lives in LittleFS (/data/wx.bin,
 * versioned, CRC, atomic write) and is shown when there is no internet.
 * Refreshing is scheduled by kfb_feed (shared Wi-Fi session with the other
 * feeds): every 60 min in the background, when the app opens and the data is
 * older than 20 min, and on a manual pull-down. Failures keep the cache.
 *
 * Location: Hatay / Erzin by default; a city from the built-in list; an
 * approximate location from the public IP (on request only); or
 * coordinates from the console / admin panel. Saved in NVS (kfb_wx/loc).
 * No GPS.
 *
 * Settings in NVS, never in source: kfb_wx/base (API base URL, default
 * https://api.open-meteo.com) and kfb_wx/apikey (only for the paid
 * customer API; written by the admin panel, never logged). */

typedef enum {
    KFB_WX_IDLE = 0,
    KFB_WX_UPDATING,
    KFB_WX_LOCATING,       /* IP location lookup running */
} kfb_wx_activity_t;

typedef struct {
    bool has_data;              /* a forecast for the current location exists */
    kfb_wx_activity_t activity;
    uint8_t fails;              /* consecutive failed refreshes */
    esp_err_t last_err;         /* of the last attempt */
    int64_t last_attempt;       /* unix time, 0 = never */
    bool no_network;            /* Wi-Fi off or no credentials: nothing to try */
    bool clock_unset;
    bool ip_failed;             /* the last IP location lookup found nothing */
    uint32_t generation;        /* changes whenever data or status changes */
} kfb_wx_status_t;

/* Loads location and cache and registers the feed (before kfb_feed_start). */
esp_err_t kfb_weather_init(void);

/* Copies; both may be NULL. */
void kfb_weather_get(kfb_wx_t *data, kfb_wx_status_t *status);
uint32_t kfb_weather_generation(void);

typedef enum {
    KFB_WX_REQ_APP_OPEN = 0,   /* refresh if older than 20 min */
    KFB_WX_REQ_MANUAL,         /* pull-down: refresh now */
} kfb_wx_req_t;

void kfb_weather_request(kfb_wx_req_t why);

void kfb_weather_location(kfb_loc_t *out);
/* Saves and fetches the forecast for the new place. */
void kfb_weather_set_location(const kfb_loc_t *loc);
/* Looks the location up from the public IP, then behaves like set_location. */
void kfb_weather_request_ip_location(void);

#ifdef __cplusplus
}
#endif
