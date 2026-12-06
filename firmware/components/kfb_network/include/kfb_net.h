#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Offline-first networking.
 * Wi-Fi is never left on: callers open a short session, fetch, and close it.
 *
 *   if (kfb_net_session_begin(15000) == ESP_OK) {
 *       ... kfb_http_get(...) ...
 *       kfb_net_session_end();
 *   }
 *
 * Credentials live in NVS (namespace "kfb_net"), never in source code. */

esp_err_t kfb_net_init(void);

esp_err_t kfb_net_set_credentials(const char *ssid, const char *password);
bool kfb_net_has_credentials(void);
esp_err_t kfb_net_get_ssid(char *out, size_t cap);

/* Auto security mode first (WPA3-SAE when the AP offers it). If that fails
 * with an authentication/handshake reason, one WPA2-only retry follows; when
 * it succeeds the choice is remembered for this network. Total time can be
 * up to 2 x timeout_ms. */
esp_err_t kfb_net_session_begin(uint32_t timeout_ms);
/* Closes the session if the calling task opened it; otherwise does nothing. */
void kfb_net_session_end(void);
bool kfb_net_session_busy(void);
/* Inside our own session: try another network; on success it is saved,
 * otherwise the saved network is joined again (admin panel, spec 14.7). */
/* Owner only: let other tasks use the open session (admin mode keeps Wi-Fi
 * up for 15 min; the data feeds and the time service ride along). */
void kfb_net_session_share(bool on);
esp_err_t kfb_net_session_switch(const char *ssid, const char *pass, uint32_t timeout_ms);
bool kfb_net_connected(void);
int8_t kfb_net_rssi(void);

/* Diagnostics */
uint8_t kfb_net_last_reason(void);              /* last disconnect reason code */
const char *kfb_net_reason_str(uint8_t reason);
int kfb_net_password_length(void);               /* -1 if none stored */
bool kfb_net_wpa2_only(void);
esp_err_t kfb_net_set_wpa2_only(bool on);

/* Radio settings and diagnostics.
 * TX power: 0.25 dBm units, 8..84 (2..20 dBm). 0 = board default
 * (KFB_WIFI_TX_QDBM in board_pins.h). Overrides are persisted in NVS.
 * Test MAC: random locally administered address for this boot only. Used to
 * check whether the router blocks the factory MAC. */
esp_err_t kfb_net_set_tx_power_qdbm(int qdbm);
int kfb_net_tx_power_qdbm(void);           /* value in use */
bool kfb_net_tx_power_overridden(void);
void kfb_net_set_test_mac(bool on);
void kfb_net_get_mac(uint8_t out[6]);

typedef struct {
    char ssid[33];
    int8_t rssi;
    uint8_t channel;
    char auth[12];
} kfb_ap_t;

/* Blocking scan (about 2-3 s). Returns the number of entries, -1 on error. */
int kfb_net_scan(kfb_ap_t *out, int max);

/* Setup by phone (product spec 10): the device opens its own WPA2 network
 * (AP + station), the phone joins it and sends the home network over a
 * local web page (kfb_prov). Holds the radio for the whole setup.
 *   begin: scans first (results in scan[]), then starts the access point on
 *          the channel of the strongest network
 *   try:   joins ssid/pass as a station; on success stores them in NVS and
 *          syncs the clock. The password is never logged.
 *   end:   radio off, back to station mode, radio released. */
esp_err_t kfb_net_prov_begin(const char *ap_ssid, const char *ap_pass, kfb_ap_t *scan, int max, int *n_out);
esp_err_t kfb_net_prov_try(const char *ssid, const char *pass, uint32_t timeout_ms);
int kfb_net_prov_clients(void);   /* phones on the setup network */
void kfb_net_prov_end(void);

/* Background time service: syncs the clock 3 s after boot, then every
 * 12 h (every 30 min after a failure). Only runs if credentials exist. */
typedef enum {
    KFB_SYNC_NEVER = 0,
    KFB_SYNC_OK,
    KFB_SYNC_FAILED,
} kfb_sync_state_t;

esp_err_t kfb_time_service_start(void);

/* Power manager: while the screen is off no new Wi-Fi session may start
 * (sessions already running finish). Background work waits for the wake. */
void kfb_net_set_radio_allowed(bool on);
bool kfb_net_radio_allowed(void);
kfb_sync_state_t kfb_net_sync_state(void);   /* cheap: safe from the UI task */
bool kfb_net_configured(void);               /* cheap: credentials stored */

/* Master switch (quick settings). Off: no sessions, no time sync. Persisted. */
bool kfb_net_enabled(void);
esp_err_t kfb_net_set_enabled(bool on);

/* Time: SNTP + POSIX TZ. Phase 1 uses Europe/Istanbul (UTC+3, no DST). */
esp_err_t kfb_time_sync(uint32_t timeout_ms);
bool kfb_time_valid(void);
/* True when the last good sync is older than max_age_s (or never happened). */
bool kfb_time_needs_sync(uint32_t max_age_s);

/* HTTPS GET with the Mozilla CA bundle. The body is returned in a
 * PSRAM buffer (NUL-terminated) that the caller frees with free().
 * Fails with ESP_ERR_INVALID_SIZE if the body exceeds max_len. */
esp_err_t kfb_http_get(const char *url, size_t max_len, char **out_body, size_t *out_len, int *out_status);

/* Same, but with prefix_ok a body longer than max_len is not an error: the
 * first max_len bytes are returned (RSS feeds: the newest items come first). */
esp_err_t kfb_http_get_ex(const char *url, size_t max_len, bool prefix_ok, char **out_body, size_t *out_len,
                          int *out_status);

/* Same as kfb_http_get with one extra request header (an API key header). */
esp_err_t kfb_http_get_hdr(const char *url, const char *hname, const char *hvalue, size_t max_len, char **out_body,
                           size_t *out_len, int *out_status);

/* Link details for the Wi-Fi analyzer (valid inside a connected session;
 * mac and tx power are always filled). */
typedef struct {
    bool connected;
    char ssid[33];
    uint8_t bssid[6];
    int8_t rssi;
    uint8_t channel;
    char auth[12];
    char phy;              /* 'b' / 'g' / 'n' */
    char ip[16];
    char gateway[16];
    uint8_t mac[6];        /* this device */
    int tx_qdbm;           /* transmit power in use, 0.25 dBm */
} kfb_net_link_t;

esp_err_t kfb_net_link_info(kfb_net_link_t *out);

/* Phase-1 end-to-end check: current temperature for Erzin from Open-Meteo. */
esp_err_t kfb_net_weather_probe(float *temp_c);

#ifdef __cplusplus
}
#endif
