#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "kfb_app.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Admin panel (product spec 14): a web page on the home network.
 *
 *   - switched on by hand on the device (Settings > Admin panel), off in
 *     normal use; closes after 15 minutes without a request (not while an
 *     update or a restore is running)
 *   - local network only: http://fridgebuddy.local (mDNS) or the IP address;
 *     no password (spec 14.2), no port forwarding, no cloud
 *   - firmware update, backup restore and factory reset are confirmed on the
 *     device: hold for 2 seconds within 30 seconds, otherwise cancelled
 *   - API keys are set here only, shown masked, never in backups or logs
 *
 * While it is on, Wi-Fi stays connected and the data feeds use the same
 * session. */

typedef enum {
    KFB_ADMIN_OFF = 0,
    KFB_ADMIN_STARTING,
    KFB_ADMIN_ON,
    KFB_ADMIN_FAILED,       /* no Wi-Fi / no saved network */
} kfb_admin_state_t;

typedef struct {
    kfb_admin_state_t state;
    char ip[16];
    uint32_t idle_s;        /* since the last request */
    uint32_t left_s;        /* until it closes by itself */
    bool busy;              /* update / restore running */
    uint32_t requests;
} kfb_admin_info_t;

#define KFB_ADMIN_HOST "fridgebuddy"
#define KFB_ADMIN_IDLE_S (15 * 60)

esp_err_t kfb_admin_start(void);
void kfb_admin_stop(void);
void kfb_admin_get(kfb_admin_info_t *out);

/* Device screen for the panel (Settings > Admin panel): address, QR on
 * request, time left, stop. Hidden app "admin". */
extern const kfb_app_t kfb_app_admin;

#ifdef __cplusplus
}
#endif
