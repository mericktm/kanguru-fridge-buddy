#include "kfb_net.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "kfb_core.h"
#include "board_pins.h"
#include "kfb_storage.h"

#include "cJSON.h"
#include "esp_check.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "kfb_net";

#define NET_NS   "kfb_net"
#define KEY_SSID "ssid"
#define KEY_PASS "pass"

#define BIT_CONNECTED BIT0
#define BIT_FAILED    BIT1
#define MAX_RETRIES   2           /* reconnects per attempt */

/* Security mode remembered per network: 0 = auto, 1 = WPA2 only. */
#define KEY_SECMODE   "secmode"
/* TX power override in 0.25 dBm units, 0 = board default (persisted). */
#define KEY_TXPOWER   "txq"
/* Master switch from quick settings: 0 = all network features off. */
#define KEY_ENABLED   "enabled"

/* Europe/Istanbul: permanent UTC+3 since 2016. A full IANA table comes with the world clock. */
#define TZ_ISTANBUL "<+03>-3"

/* Erzin, Hatay (default location from the product spec) */
#define PROBE_URL "https://api.open-meteo.com/v1/forecast?latitude=36.9559&longitude=36.2000" \
                  "&current=temperature_2m&timezone=Europe%2FIstanbul"

static EventGroupHandle_t s_events;
static esp_netif_t *s_netif;
static volatile bool s_session_active;
static volatile bool s_connected;
static volatile uint8_t s_last_reason;
static int s_retries;
/* One Wi-Fi session at a time: the background time service and console
 * commands share the radio. The task that opened a session owns it. */
static SemaphoreHandle_t s_lock;
static TaskHandle_t s_owner;

static volatile bool s_has_creds;
static volatile bool s_enabled = true;
static volatile bool s_radio_allowed = true;   /* false while the screen is off */
static volatile kfb_sync_state_t s_sync_state = KFB_SYNC_NEVER;
static volatile time_t s_last_sync;

static esp_netif_t *s_ap_netif;       /* setup access point (created on first use) */
static volatile int s_ap_clients;
static volatile bool s_prov;
static volatile bool s_share;          /* admin mode: other tasks may use the open session */

static int8_t s_tx_qdbm = KFB_WIFI_TX_QDBM; /* board default unless overridden */
static bool s_tx_override;
static bool s_test_mac_on;           /* RAM only: diagnostic, reset on reboot */
static uint8_t s_test_mac[6];

const char *kfb_net_reason_str(uint8_t reason)
{
    switch (reason) {
    case 0:   return "none";
    case 1:   return "UNSPECIFIED";
    case 2:   return "AUTH_EXPIRE";
    case 3:   return "AUTH_LEAVE";
    case 4:   return "DISASSOC_INACTIVITY";
    case 5:   return "ASSOC_TOOMANY";
    case 8:   return "ASSOC_LEAVE";
    case 9:   return "ASSOC_NOT_AUTHED";
    case 14:  return "MIC_FAILURE";
    case 15:  return "4WAY_HANDSHAKE_TIMEOUT";
    case 16:  return "GROUP_KEY_UPDATE_TIMEOUT";
    case 200: return "BEACON_TIMEOUT";
    case 201: return "NO_AP_FOUND";
    case 202: return "AUTH_FAIL";
    case 203: return "ASSOC_FAIL";
    case 204: return "HANDSHAKE_TIMEOUT";
    case 205: return "CONNECTION_FAIL";
    case 209: return "SA_QUERY_TIMEOUT";
    case 210: return "NO_AP_COMPATIBLE_SECURITY";
    case 211: return "NO_AP_IN_AUTHMODE_THRESHOLD";
    case 212: return "NO_AP_IN_RSSI_THRESHOLD";
    default:  return "other";
    }
}

uint8_t kfb_net_last_reason(void)
{
    return s_last_reason;
}

/* Failures where a WPA2-only retry can help: authentication or key exchange
 * broke, which is what an AP in WPA2/WPA3 transition mode can cause when the
 * station picks WPA3-SAE. A wrong password fails both ways. */
static bool reason_allows_wpa2_retry(uint8_t r)
{
    switch (r) {
    case 2: case 15: case 202: case 204: case 205: case 209: case 210: case 211:
        return true;
    default:
        return false;
    }
}

static void post_wifi_state(bool connected)
{
    kfb_post(KFB_EV_WIFI_STATE, &connected, sizeof(connected));
}

static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        /* TX power can only be set after the driver has started. */
        if (esp_wifi_set_max_tx_power(s_tx_qdbm) != ESP_OK) {
            ESP_LOGW(TAG, "could not set TX power");
        }
        if (s_session_active) {
            esp_wifi_connect();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *d = data;
        if (s_session_active) {
            /* Ignore the disconnect caused by our own session_end(): it would
             * overwrite the real failure reason. */
            s_last_reason = d->reason;
        }
        bool was_connected = s_connected;
        s_connected = false;
        if (was_connected) {
            post_wifi_state(false);
        }
        if (s_session_active) {
            ESP_LOGW(TAG, "disconnected: reason %u %s", d->reason, kfb_net_reason_str(d->reason));
        }
        if (s_session_active && s_retries < MAX_RETRIES) {
            s_retries++;
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(s_events, BIT_FAILED);
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
        s_ap_clients++;
        ESP_LOGI(TAG, "setup: a phone joined the setup network");
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STADISCONNECTED) {
        if (s_ap_clients > 0) {
            s_ap_clients--;
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)data;
        ESP_LOGI(TAG, "got IP " IPSTR, IP2STR(&ev->ip_info.ip));
        s_retries = 0;
        s_connected = true;
        post_wifi_state(true);
        xEventGroupSetBits(s_events, BIT_CONNECTED);
    }
}

esp_err_t kfb_net_init(void)
{
    s_events = xEventGroupCreate();
    s_lock = xSemaphoreCreateMutex();
    ESP_RETURN_ON_FALSE(s_events && s_lock, ESP_ERR_NO_MEM, TAG, "event group / lock");
    s_has_creds = kfb_net_has_credentials();
    uint32_t en = 1;
    if (kfb_nvs_get_u32(NET_NS, KEY_ENABLED, &en) == ESP_OK) {
        s_enabled = en != 0;
    }

    ESP_RETURN_ON_ERROR(esp_netif_init(), TAG, "netif");
    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }
    s_netif = esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&cfg), TAG, "wifi init");
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), TAG, "wifi storage");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), TAG, "wifi mode");
    /* Turkey: channels 1-13. The default world-safe setting scans 12-13 passively only. */
    if (esp_wifi_set_country_code("TR", true) != ESP_OK) {
        ESP_LOGW(TAG, "country code TR not applied");
    }

    ESP_RETURN_ON_ERROR(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL, NULL),
                        TAG, "wifi handler");
    ESP_RETURN_ON_ERROR(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_event, NULL, NULL),
                        TAG, "ip handler");

    uint32_t txq = 0;
    if (kfb_nvs_get_u32(NET_NS, KEY_TXPOWER, &txq) == ESP_OK && txq >= 8 && txq <= 84) {
        s_tx_qdbm = (int8_t)txq;
        s_tx_override = true;
    }

    setenv("TZ", TZ_ISTANBUL, 1);
    tzset();

    ESP_LOGI(TAG, "network ready (Wi-Fi off until a session starts)");
    return ESP_OK;
}

esp_err_t kfb_net_set_credentials(const char *ssid, const char *password)
{
    ESP_RETURN_ON_FALSE(ssid && strlen(ssid) > 0 && strlen(ssid) <= 32, ESP_ERR_INVALID_ARG, TAG, "ssid length");
    ESP_RETURN_ON_FALSE(!password || strlen(password) <= 64, ESP_ERR_INVALID_ARG, TAG, "password length");
    ESP_RETURN_ON_FALSE(!password || strlen(password) == 0 || strlen(password) >= 8, ESP_ERR_INVALID_ARG, TAG,
                        "WPA passwords are 8-64 characters");
    ESP_RETURN_ON_ERROR(kfb_nvs_set_str(NET_NS, KEY_SSID, ssid), TAG, "store ssid");
    ESP_RETURN_ON_ERROR(kfb_nvs_set_str(NET_NS, KEY_PASS, password ? password : ""), TAG, "store pass");
    s_has_creds = true;
    s_sync_state = KFB_SYNC_NEVER;
    return kfb_nvs_set_u32(NET_NS, KEY_SECMODE, 0); /* new network: auto security mode again */
}

bool kfb_net_has_credentials(void)
{
    char ssid[33];
    return kfb_nvs_get_str(NET_NS, KEY_SSID, ssid, sizeof(ssid)) == ESP_OK && ssid[0];
}

esp_err_t kfb_net_get_ssid(char *out, size_t cap)
{
    return kfb_nvs_get_str(NET_NS, KEY_SSID, out, cap);
}

int kfb_net_password_length(void)
{
    char pass[65] = {0};
    if (kfb_nvs_get_str(NET_NS, KEY_PASS, pass, sizeof(pass)) != ESP_OK) {
        return -1;
    }
    int len = (int)strlen(pass);
    memset(pass, 0, sizeof(pass));
    return len;
}

bool kfb_net_wpa2_only(void)
{
    uint32_t mode = 0;
    kfb_nvs_get_u32(NET_NS, KEY_SECMODE, &mode);
    return mode == 1;
}

esp_err_t kfb_net_set_wpa2_only(bool on)
{
    return kfb_nvs_set_u32(NET_NS, KEY_SECMODE, on ? 1 : 0);
}

/* Stops the radio without touching the session lock. */
static void radio_stop(void)
{
    s_session_active = false; /* stops reconnect attempts */
    esp_wifi_disconnect();
    esp_wifi_stop();
    if (s_connected) {
        s_connected = false;
        post_wifi_state(false);
    }
}

/* ssid_in NULL: the stored network. */
static esp_err_t connect_attempt_to(bool wpa2_only, uint32_t timeout_ms, const char *ssid_in, const char *pass_in)
{
    wifi_config_t wc = {0};
    char ssid[33] = {0};
    char pass[65] = {0};
    if (ssid_in) {
        strlcpy(ssid, ssid_in, sizeof(ssid));
        strlcpy(pass, pass_in ? pass_in : "", sizeof(pass));
    } else {
        ESP_RETURN_ON_ERROR(kfb_nvs_get_str(NET_NS, KEY_SSID, ssid, sizeof(ssid)),
                            TAG, "no Wi-Fi credentials (console: wifi set <ssid> <pass>)");
        kfb_nvs_get_str(NET_NS, KEY_PASS, pass, sizeof(pass));
    }
    memcpy(wc.sta.ssid, ssid, strnlen(ssid, sizeof(wc.sta.ssid)));
    memcpy(wc.sta.password, pass, strnlen(pass, sizeof(wc.sta.password)));
    wc.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    wc.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    wc.sta.threshold.authmode = pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    /* WPA3-SAE: accept both password-element methods (hunt-and-peck and H2E). */
    wc.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    wc.sta.pmf_cfg.capable = true;
    wc.sta.pmf_cfg.required = false;
    memset(pass, 0, sizeof(pass));

    xEventGroupClearBits(s_events, BIT_CONNECTED | BIT_FAILED);
    s_retries = 0;
    s_last_reason = 0;
    s_session_active = true;

    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &wc);
    memset(&wc, 0, sizeof(wc));
    if (err == ESP_OK && wpa2_only) {
        /* Without PMF the station cannot use WPA3-SAE, so a WPA2/WPA3
         * transition AP is joined with WPA2-PSK. */
        err = esp_wifi_disable_pmf_config(WIFI_IF_STA);
    }
    if (err == ESP_OK) {
        /* Factory MAC unless the diagnostic test MAC is on. Must be set while stopped. */
        uint8_t mac[6];
        kfb_net_get_mac(mac);
        if (esp_wifi_set_mac(WIFI_IF_STA, mac) != ESP_OK) {
            ESP_LOGW(TAG, "could not set MAC");
        }
        ESP_LOGI(TAG, "connecting to '%s' (%s), MAC %02x:%02x:%02x:%02x:%02x:%02x%s, TX power %.2f dBm (%s)",
                 ssid, wpa2_only ? "WPA2 only" : "auto: WPA3 if offered",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], s_test_mac_on ? " (test)" : "",
                 s_tx_qdbm / 4.0f, s_tx_override ? "override" : "board default");
        err = esp_wifi_start(); /* connect happens on WIFI_EVENT_STA_START */
    }
    if (err != ESP_OK) {
        s_session_active = false;
        esp_wifi_stop();
        return err;
    }

    EventBits_t bits = xEventGroupWaitBits(s_events, BIT_CONNECTED | BIT_FAILED, pdFALSE, pdFALSE,
                                           pdMS_TO_TICKS(timeout_ms));
    if (bits & BIT_CONNECTED) {
        return ESP_OK;
    }
    radio_stop();
    return (bits & BIT_FAILED) ? ESP_FAIL : ESP_ERR_TIMEOUT;
}

static esp_err_t connect_attempt(bool wpa2_only, uint32_t timeout_ms)
{
    return connect_attempt_to(wpa2_only, timeout_ms, NULL, NULL);
}

esp_err_t kfb_net_session_switch(const char *ssid, const char *pass, uint32_t timeout_ms)
{
    ESP_RETURN_ON_FALSE(s_owner == xTaskGetCurrentTaskHandle() && s_session_active, ESP_ERR_INVALID_STATE, TAG,
                        "switch needs our own session");
    ESP_RETURN_ON_FALSE(ssid && ssid[0] && strlen(ssid) <= 32, ESP_ERR_INVALID_ARG, TAG, "ssid");
    size_t pl = pass ? strlen(pass) : 0;
    ESP_RETURN_ON_FALSE(pl == 0 || (pl >= 8 && pl <= 64), ESP_ERR_INVALID_ARG, TAG, "password length");
    radio_stop();
    esp_err_t err = connect_attempt_to(false, timeout_ms, ssid, pass);
    if (err != ESP_OK && reason_allows_wpa2_retry(s_last_reason)) {
        err = connect_attempt_to(true, timeout_ms, ssid, pass);
    }
    uint8_t reason = s_last_reason;
    if (err == ESP_OK) {
        kfb_net_set_credentials(ssid, pass);   /* only now: a failed try keeps the old network */
        ESP_LOGI(TAG, "switched to '%s'", ssid);
        return ESP_OK;
    }
    ESP_LOGW(TAG, "'%s' failed (reason %u %s): back to the saved network", ssid, reason, kfb_net_reason_str(reason));
    if (connect_attempt(kfb_net_wpa2_only(), timeout_ms) != ESP_OK) {
        ESP_LOGE(TAG, "saved network did not come back either");
    }
    s_last_reason = reason;
    return err;
}

esp_err_t kfb_net_session_begin(uint32_t timeout_ms)
{
    if (!s_enabled) {
        return ESP_ERR_INVALID_STATE; /* Wi-Fi switched off in quick settings */
    }
    if (!s_radio_allowed) {
        return ESP_ERR_INVALID_STATE; /* screen off: the radio stays off (spec 9.1) */
    }
    TaskHandle_t me = xTaskGetCurrentTaskHandle();
    if (s_owner == me && s_session_active) {
        return s_connected ? ESP_OK : ESP_ERR_INVALID_STATE;
    }
    if (s_share && s_owner && s_session_active && s_connected) {
        return ESP_OK;   /* admin mode keeps Wi-Fi up: use it (session_end ignores us) */
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) {
        return ESP_ERR_TIMEOUT; /* another task holds the radio */
    }
    s_owner = me;

    esp_err_t err;
    if (kfb_net_wpa2_only()) {
        err = connect_attempt(true, timeout_ms);
    } else {
        err = connect_attempt(false, timeout_ms);
        if (err != ESP_OK && reason_allows_wpa2_retry(s_last_reason)) {
            ESP_LOGW(TAG, "auto mode failed (reason %u %s), retrying WPA2 only", s_last_reason,
                     kfb_net_reason_str(s_last_reason));
            err = connect_attempt(true, timeout_ms);
            if (err == ESP_OK) {
                kfb_net_set_wpa2_only(true);
                ESP_LOGW(TAG, "WPA2 only works on this network: remembered (console: wifi mode auto to undo)");
            }
        }
    }
    if (err != ESP_OK) {
        s_owner = NULL;
        xSemaphoreGive(s_lock);
    }
    return err;
}

void kfb_net_session_end(void)
{
    if (s_owner != xTaskGetCurrentTaskHandle()) {
        return; /* not our session (or none): leave it alone */
    }
    radio_stop();
    s_share = false;
    s_owner = NULL;
    xSemaphoreGive(s_lock);
}

bool kfb_net_session_busy(void)
{
    return s_owner != NULL;
}

/* ---------------- Background time service ---------------- */

/* The clock runs on the internal RTC oscillator while the chip light-sleeps,
 * which can drift by minutes a day, so resync often. Schedule by esp_timer
 * (kept across light sleep): FreeRTOS ticks stop during manual light sleep,
 * so a tick-based 12 h wait could stretch to days. */
#define SYNC_PERIOD_S   (3 * 3600)
#define SYNC_RETRY_S    (30 * 60)
#define SYNC_POLL_MS    10000

static volatile int64_t s_last_sync_us;   /* esp_timer time of the last good sync, 0 = never */

static int64_t sync_age_s(void)
{
    if (s_last_sync_us == 0) {
        return INT64_MAX;
    }
    return (esp_timer_get_time() - s_last_sync_us) / 1000000;
}

bool kfb_time_needs_sync(uint32_t max_age_s)
{
    return sync_age_s() >= (int64_t)max_age_s;
}

static void time_service_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(3000)); /* let the UI come up first */
    int64_t next_try_us = 0;          /* esp_timer deadline for the next attempt */
    for (;;) {
        int64_t now_us = esp_timer_get_time();
        bool due = s_has_creds && s_enabled && s_radio_allowed &&
                   (now_us >= next_try_us || s_sync_state == KFB_SYNC_NEVER) &&
                   kfb_time_needs_sync(SYNC_PERIOD_S);
        if (due) {
            esp_err_t err = kfb_net_session_begin(15000);
            if (err == ESP_OK) {
                err = kfb_time_sync(10000);
                kfb_net_session_end();
            }
            if (err == ESP_OK) {
                ESP_LOGI(TAG, "time service: clock synchronised");
                next_try_us = esp_timer_get_time() + (int64_t)SYNC_PERIOD_S * 1000000;
            } else {
                s_sync_state = KFB_SYNC_FAILED;
                next_try_us = esp_timer_get_time() + (int64_t)SYNC_RETRY_S * 1000000;
                ESP_LOGW(TAG, "time service: sync failed (%s), retry in %d min", esp_err_to_name(err),
                         SYNC_RETRY_S / 60);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(SYNC_POLL_MS));
    }
}

void kfb_net_session_share(bool on)
{
    if (s_owner == xTaskGetCurrentTaskHandle()) {
        s_share = on;
    }
}

void kfb_net_set_radio_allowed(bool on)
{
    s_radio_allowed = on;
}

bool kfb_net_radio_allowed(void)
{
    return s_radio_allowed;
}

esp_err_t kfb_time_service_start(void)
{
    BaseType_t ok = xTaskCreatePinnedToCore(time_service_task, "time_svc", 4096, NULL, 2, NULL, 0);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

kfb_sync_state_t kfb_net_sync_state(void)
{
    return s_sync_state;
}

bool kfb_net_configured(void)
{
    return s_has_creds;
}

bool kfb_net_enabled(void)
{
    return s_enabled;
}

esp_err_t kfb_net_set_enabled(bool on)
{
    s_enabled = on;
    if (on) {
        s_sync_state = KFB_SYNC_NEVER; /* let the time service sync soon */
    }
    return kfb_nvs_set_u32(NET_NS, KEY_ENABLED, on ? 1 : 0);
}


void kfb_net_get_mac(uint8_t out[6])
{
    if (s_test_mac_on) {
        memcpy(out, s_test_mac, 6);
    } else {
        esp_read_mac(out, ESP_MAC_WIFI_STA);
    }
}

void kfb_net_set_test_mac(bool on)
{
    s_test_mac_on = on;
    if (on) {
        esp_fill_random(s_test_mac, sizeof(s_test_mac));
        s_test_mac[0] = (s_test_mac[0] & 0xFC) | 0x02; /* locally administered, unicast */
    }
}

esp_err_t kfb_net_set_tx_power_qdbm(int qdbm)
{
    ESP_RETURN_ON_FALSE(qdbm == 0 || (qdbm >= 8 && qdbm <= 84), ESP_ERR_INVALID_ARG, TAG, "range 2-20 dBm");
    s_tx_override = qdbm != 0;
    s_tx_qdbm = (int8_t)(qdbm ? qdbm : KFB_WIFI_TX_QDBM);
    return kfb_nvs_set_u32(NET_NS, KEY_TXPOWER, (uint32_t)qdbm);
}

int kfb_net_tx_power_qdbm(void)
{
    return s_tx_qdbm;
}

bool kfb_net_tx_power_overridden(void)
{
    return s_tx_override;
}

static const char *auth_str(wifi_auth_mode_t m)
{
    switch (m) {
    case WIFI_AUTH_OPEN:          return "open";
    case WIFI_AUTH_WEP:           return "WEP";
    case WIFI_AUTH_WPA_PSK:       return "WPA";
    case WIFI_AUTH_WPA2_PSK:      return "WPA2";
    case WIFI_AUTH_WPA_WPA2_PSK:  return "WPA/WPA2";
    case WIFI_AUTH_WPA3_PSK:      return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/WPA3";
    default:                      return "other";
    }
}

int kfb_net_scan(kfb_ap_t *out, int max)
{
    if (max <= 0) {
        return 0;
    }
    bool started_here = !s_session_active;
    if (started_here && esp_wifi_start() != ESP_OK) { /* no connect: no session active */
        return -1;
    }
    int count = -1;
    wifi_scan_config_t sc = {0};
    if (esp_wifi_scan_start(&sc, true) == ESP_OK) {
        uint16_t n = (uint16_t)max;
        wifi_ap_record_t *recs = calloc(max, sizeof(wifi_ap_record_t));
        if (recs && esp_wifi_scan_get_ap_records(&n, recs) == ESP_OK) {
            for (int i = 0; i < n; i++) {
                strlcpy(out[i].ssid, (const char *)recs[i].ssid, sizeof(out[i].ssid));
                out[i].rssi = recs[i].rssi;
                out[i].channel = recs[i].primary;
                strlcpy(out[i].auth, auth_str(recs[i].authmode), sizeof(out[i].auth));
            }
            count = n;
        }
        free(recs);
    }
    if (started_here) {
        esp_wifi_stop();
    }
    return count;
}

/* ---------------- Setup access point (phone provisioning) ---------------- */

esp_err_t kfb_net_prov_begin(const char *ap_ssid, const char *ap_pass, kfb_ap_t *scan, int max, int *n_out)
{
    ESP_RETURN_ON_FALSE(ap_ssid && ap_pass && strlen(ap_pass) >= 8, ESP_ERR_INVALID_ARG, TAG, "ap config");
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(30000)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;   /* a background session did not finish */
    }
    s_owner = xTaskGetCurrentTaskHandle();
    s_prov = true;
    s_ap_clients = 0;

    /* Scan first, in plain station mode (scanning later hops channels and
     * drops the phone from the setup network). */
    int n = kfb_net_scan(scan, max);
    *n_out = n < 0 ? 0 : n;
    uint8_t channel = 1;
    int8_t best = -127;
    for (int i = 0; i < *n_out; i++) {
        if (scan[i].rssi > best) {   /* likely the home router: no channel change when joining it */
            best = scan[i].rssi;
            channel = scan[i].channel;
        }
    }

    if (!s_ap_netif) {
        s_ap_netif = esp_netif_create_default_wifi_ap();
    }
    wifi_config_t ap = {0};
    size_t sl = strnlen(ap_ssid, sizeof(ap.ap.ssid));
    memcpy(ap.ap.ssid, ap_ssid, sl);
    ap.ap.ssid_len = (uint8_t)sl;
    memcpy(ap.ap.password, ap_pass, strnlen(ap_pass, sizeof(ap.ap.password)));
    ap.ap.channel = channel;
    ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
    ap.ap.max_connection = 2;
    ap.ap.pmf_cfg.required = false;
    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (err == ESP_OK) {
        err = esp_wifi_set_config(WIFI_IF_AP, &ap);
    }
    memset(&ap, 0, sizeof(ap));
    if (err == ESP_OK) {
        err = esp_wifi_start();
    }
    if (err != ESP_OK) {
        kfb_net_prov_end();
        return err;
    }
    ESP_LOGI(TAG, "setup network '%s' on channel %u", ap_ssid, channel);
    return ESP_OK;
}

esp_err_t kfb_net_prov_try(const char *ssid, const char *pass, uint32_t timeout_ms)
{
    ESP_RETURN_ON_FALSE(s_prov, ESP_ERR_INVALID_STATE, TAG, "no setup running");
    ESP_RETURN_ON_FALSE(ssid && ssid[0] && strlen(ssid) <= 32, ESP_ERR_INVALID_ARG, TAG, "ssid");
    size_t pl = pass ? strlen(pass) : 0;
    ESP_RETURN_ON_FALSE(pl == 0 || (pl >= 8 && pl <= 64), ESP_ERR_INVALID_ARG, TAG, "password length");

    wifi_config_t wc = {0};
    memcpy(wc.sta.ssid, ssid, strlen(ssid));
    if (pl) {
        memcpy(wc.sta.password, pass, pl);
    }
    wc.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    wc.sta.threshold.authmode = pl ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
    wc.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    wc.sta.pmf_cfg.capable = true;
    xEventGroupClearBits(s_events, BIT_CONNECTED | BIT_FAILED);
    s_retries = 0;
    s_last_reason = 0;
    s_session_active = true;
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &wc);
    memset(&wc, 0, sizeof(wc));
    if (err == ESP_OK) {
        err = esp_wifi_connect();
    }
    if (err == ESP_OK) {
        EventBits_t bits = xEventGroupWaitBits(s_events, BIT_CONNECTED | BIT_FAILED, pdFALSE, pdFALSE,
                                               pdMS_TO_TICKS(timeout_ms));
        err = (bits & BIT_CONNECTED) ? ESP_OK : (bits & BIT_FAILED) ? ESP_FAIL : ESP_ERR_TIMEOUT;
    }
    if (err == ESP_OK) {
        /* Works: keep it (never logged), and set the clock while connected. */
        err = kfb_net_set_credentials(ssid, pass);
        if (err == ESP_OK && kfb_time_sync(8000) == ESP_OK) {
            s_sync_state = KFB_SYNC_OK;
            s_last_sync = time(NULL);
        }
    }
    s_session_active = false;
    esp_wifi_disconnect();
    if (s_connected) {
        s_connected = false;
        post_wifi_state(false);
    }
    ESP_LOGI(TAG, "setup: joining '%s' %s (reason %u %s)", ssid, err == ESP_OK ? "worked" : "failed", s_last_reason,
             kfb_net_reason_str(s_last_reason));
    return err;
}

int kfb_net_prov_clients(void)
{
    return s_ap_clients;
}

void kfb_net_prov_end(void)
{
    if (!s_prov) {
        return;
    }
    s_session_active = false;
    esp_wifi_stop();
    esp_wifi_set_mode(WIFI_MODE_STA);
    s_prov = false;
    s_ap_clients = 0;
    s_owner = NULL;
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "setup network closed");
}

bool kfb_net_connected(void)
{
    return s_connected;
}

esp_err_t kfb_net_link_info(kfb_net_link_t *out)
{
    memset(out, 0, sizeof(*out));
    kfb_net_get_mac(out->mac);
    out->tx_qdbm = s_tx_qdbm;
    if (!s_connected) {
        return ESP_ERR_INVALID_STATE;
    }
    wifi_ap_record_t ap;
    ESP_RETURN_ON_ERROR(esp_wifi_sta_get_ap_info(&ap), TAG, "ap info");
    out->connected = true;
    strlcpy(out->ssid, (const char *)ap.ssid, sizeof(out->ssid));
    memcpy(out->bssid, ap.bssid, 6);
    out->rssi = ap.rssi;
    out->channel = ap.primary;
    strlcpy(out->auth, auth_str(ap.authmode), sizeof(out->auth));
    out->phy = ap.phy_11n ? 'n' : ap.phy_11g ? 'g' : 'b';
    esp_netif_ip_info_t ip;
    if (esp_netif_get_ip_info(s_netif, &ip) == ESP_OK) {
        snprintf(out->ip, sizeof(out->ip), IPSTR, IP2STR(&ip.ip));
        snprintf(out->gateway, sizeof(out->gateway), IPSTR, IP2STR(&ip.gw));
    }
    return ESP_OK;
}

int8_t kfb_net_rssi(void)
{
    wifi_ap_record_t ap;
    if (s_connected && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        return ap.rssi;
    }
    return 0;
}

esp_err_t kfb_time_sync(uint32_t timeout_ms)
{
    ESP_RETURN_ON_FALSE(s_connected, ESP_ERR_INVALID_STATE, TAG, "not connected");
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    ESP_RETURN_ON_ERROR(esp_netif_sntp_init(&cfg), TAG, "sntp init");
    esp_err_t err = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(timeout_ms));
    esp_netif_sntp_deinit();
    if (err == ESP_OK) {
        s_last_sync_us = esp_timer_get_time();
        s_last_sync = time(NULL);
        s_sync_state = KFB_SYNC_OK;
        kfb_post(KFB_EV_TIME_SYNCED, NULL, 0);
    }
    return err;
}

bool kfb_time_valid(void)
{
    return time(NULL) > 1700000000; /* later than Nov 2023 */
}

esp_err_t kfb_http_get(const char *url, size_t max_len, char **out_body, size_t *out_len, int *out_status)
{
    return kfb_http_get_ex(url, max_len, false, out_body, out_len, out_status);
}

static esp_err_t http_get(const char *url, const char *hname, const char *hvalue, size_t max_len, bool prefix_ok,
                          char **out_body, size_t *out_len, int *out_status);

esp_err_t kfb_http_get_ex(const char *url, size_t max_len, bool prefix_ok, char **out_body, size_t *out_len,
                          int *out_status)
{
    return http_get(url, NULL, NULL, max_len, prefix_ok, out_body, out_len, out_status);
}

esp_err_t kfb_http_get_hdr(const char *url, const char *hname, const char *hvalue, size_t max_len, char **out_body,
                           size_t *out_len, int *out_status)
{
    return http_get(url, hname, hvalue, max_len, false, out_body, out_len, out_status);
}

static esp_err_t http_get(const char *url, const char *hname, const char *hvalue, size_t max_len, bool prefix_ok,
                          char **out_body, size_t *out_len, int *out_status)
{
    ESP_RETURN_ON_FALSE(s_connected, ESP_ERR_INVALID_STATE, TAG, "not connected");
    ESP_RETURN_ON_FALSE(kfb_time_valid(), ESP_ERR_INVALID_STATE, TAG, "clock not set: TLS dates cannot be checked");

    *out_body = NULL;
    *out_len = 0;

    esp_http_client_config_t cfg = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 8000,
        .buffer_size = 2048,
        /* The request line holds the whole URL (the weather query is ~470
         * bytes); the default 512-byte TX buffer could not fit it together
         * with the headers ("Buffer length is small to fit all the headers"). */
        .buffer_size_tx = 2048,
        /* Some news sites refuse unknown agents; say what we are. */
        .user_agent = "Mozilla/5.0 (compatible; KanguruFridgeBuddy/0.7)",
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    ESP_RETURN_ON_FALSE(client, ESP_ERR_NO_MEM, TAG, "http client");
    if (hname && hvalue) {
        esp_http_client_set_header(client, hname, hvalue);   /* e.g. an API key: never logged */
    }

    char *body = heap_caps_malloc(max_len + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!body) {
        body = malloc(max_len + 1);
    }
    esp_err_t err = body ? ESP_OK : ESP_ERR_NO_MEM;
    int status = 0;
    /* open + read does not follow redirects by itself (only perform does):
     * follow up to 3 (e.g. a feed that moved to a new host). */
    for (int hop = 0; err == ESP_OK; hop++) {
        err = esp_http_client_open(client, 0);
        if (err != ESP_OK) {
            break;
        }
        esp_http_client_fetch_headers(client);
        status = esp_http_client_get_status_code(client);
        bool redirect = status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
        if (!redirect || hop >= 3) {
            break;
        }
        err = esp_http_client_set_redirection(client);
        esp_http_client_flush_response(client, NULL);
        esp_http_client_close(client);
        ESP_LOGI(TAG, "redirect %d", status);
    }
    if (out_status) {
        *out_status = status;
    }
    if (err == ESP_OK) {
        size_t len = 0;
        while (true) {
            if (len >= max_len) {
                if (!prefix_ok) {
                    err = ESP_ERR_INVALID_SIZE;
                }
                break;   /* prefix_ok: keep the first max_len bytes */
            }
            int r = esp_http_client_read(client, body + len, max_len - len);
            if (r < 0) {
                err = ESP_FAIL;
                break;
            }
            if (r == 0) {
                break;
            }
            len += (size_t)r;
        }
        if (err == ESP_OK && status != 200) {
            err = ESP_ERR_INVALID_RESPONSE;
        }
        body[len] = '\0';
        *out_len = len;
    }
    esp_http_client_close(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK) {
        free(body);
        return err;
    }
    *out_body = body;
    return ESP_OK;
}

esp_err_t kfb_net_weather_probe(float *temp_c)
{
    char *body = NULL;
    size_t len = 0;
    int status = 0;
    ESP_RETURN_ON_ERROR(kfb_http_get(PROBE_URL, 8 * 1024, &body, &len, &status), TAG, "GET (status %d)", status);

    esp_err_t err = ESP_ERR_INVALID_RESPONSE;
    cJSON *root = cJSON_ParseWithLength(body, len);
    const cJSON *cur = root ? cJSON_GetObjectItemCaseSensitive(root, "current") : NULL;
    const cJSON *t = cur ? cJSON_GetObjectItemCaseSensitive(cur, "temperature_2m") : NULL;
    if (cJSON_IsNumber(t)) {
        *temp_c = (float)t->valuedouble;
        err = ESP_OK;
    }
    cJSON_Delete(root);
    free(body);
    return err;
}
