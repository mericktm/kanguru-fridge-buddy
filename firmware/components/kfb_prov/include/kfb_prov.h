#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Wi-Fi setup by phone (setup wizard and Settings > Wi-Fi).
 *
 * The device opens "Kanguru-XXXX" (WPA2, random 8-digit password shown on
 * the screen and in a QR code). A phone that joins it gets a small page at
 * http://192.168.4.1 (captive portal: most phones open it by themselves)
 * listing the networks the device sees, with a password field. The device
 * tries the network; the result shows on both screens. The home password
 * goes straight to NVS, is never logged and never leaves the device.
 * Closes itself after 10 minutes. */

typedef enum {
    KFB_PROV_OFF = 0,
    KFB_PROV_STARTING,     /* scanning, opening the setup network */
    KFB_PROV_WAITING,      /* waiting for a phone */
    KFB_PROV_PHONE,        /* a phone joined: open the page */
    KFB_PROV_TESTING,      /* trying the home network */
    KFB_PROV_OK,           /* saved, clock synced */
    KFB_PROV_FAILED,       /* wrong password / not found: try again */
    KFB_PROV_ERROR,        /* could not open the setup network */
} kfb_prov_state_t;

typedef struct {
    kfb_prov_state_t state;
    char ap_ssid[20];
    char ap_pass[12];
    char ssid[33];          /* network being tried / saved */
    uint8_t reason;         /* last Wi-Fi failure reason */
    uint32_t generation;    /* changes on every update */
} kfb_prov_info_t;

esp_err_t kfb_prov_start(void);
void kfb_prov_stop(void);
void kfb_prov_get(kfb_prov_info_t *out);

/* "WIFI:T:WPA;S:<ssid>;P:<pass>;;" for the join QR code. */
void kfb_prov_wifi_qr(const kfb_prov_info_t *p, char *out, size_t cap);
#define KFB_PROV_URL "http://192.168.4.1"

#ifdef __cplusplus
}
#endif
