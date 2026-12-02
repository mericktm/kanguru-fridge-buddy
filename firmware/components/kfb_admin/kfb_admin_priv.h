/* Private between the kfb_admin files. */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "esp_http_server.h"

/* activity / logging (kfb_admin.c) */
void kfb_admin_touch(httpd_req_t *req);                 /* every request */
void kfb_admin_set_busy(bool busy);
void kfb_admin_client_ip(httpd_req_t *req, char *out, size_t cap);
/* Work that needs the Wi-Fi session owner (the admin task). */
esp_err_t kfb_admin_queue_wifi(const char *ssid, const char *pass);
void kfb_admin_wifi_status(char *state, size_t cap, char *ssid, size_t ssid_cap, uint8_t *reason);
void kfb_admin_restart_later(uint32_t ms);

/* history (kfb_admin_log.c): /data/adminlog.csv, 30 days, no secrets */
void kfb_admin_log(const char *ip, const char *action, const char *result);
void kfb_admin_log_prune(void);
esp_err_t kfb_admin_log_send(httpd_req_t *req, bool csv);

/* device confirmation (kfb_admin_confirm.c) */
typedef enum {
    KFB_CF_NONE = 0,
    KFB_CF_PENDING,
    KFB_CF_APPROVED,
    KFB_CF_DENIED,
    KFB_CF_EXPIRED,
    KFB_CF_USED,
} kfb_confirm_state_t;

uint32_t kfb_admin_confirm_request(const char *what, const char *action);   /* 0 = busy with another */
kfb_confirm_state_t kfb_admin_confirm_state(uint32_t id);
/* true once, for an approved id of this action, within 60 s of approval */
bool kfb_admin_confirm_take(uint32_t id, const char *action);
const char *kfb_admin_confirm_state_str(kfb_confirm_state_t s);

/* progress screen over everything (OTA, restore) */
void kfb_admin_progress_show(const char *title, const char *stage, int percent);   /* percent < 0: hide bar */
void kfb_admin_progress_hide(void);

/* API handlers (kfb_admin_api.c, kfb_admin_ota.c) */
void kfb_admin_register_api(httpd_handle_t h);
esp_err_t kfb_admin_h_ota(httpd_req_t *req);
esp_err_t kfb_admin_send_page(httpd_req_t *req);

/* JSON helpers */
esp_err_t kfb_admin_send_json(httpd_req_t *req, const char *json);
esp_err_t kfb_admin_send_err(httpd_req_t *req, int status, const char *msg);
int kfb_admin_recv_body(httpd_req_t *req, char *buf, size_t cap);   /* -1 too big / error */
bool kfb_admin_query_u32(httpd_req_t *req, const char *key, uint32_t *out);
