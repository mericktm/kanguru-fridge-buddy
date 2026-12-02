#include "kfb_admin.h"

#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "kfb_admin_priv.h"
#include "kfb_net.h"
#include "kfb_i18n.h"
#include "kfb_notify.h"
#include "lwip/sockets.h"
#include "mdns.h"

static const char *TAG = "kfb_admin";

#define LOST_WIFI_S 45

static struct {
    TaskHandle_t task;
    httpd_handle_t http;
    volatile kfb_admin_state_t state;
    volatile bool stop;
    volatile int64_t last_us;
    volatile bool busy;
    volatile uint32_t requests;
    char ip[16];
    /* Wi-Fi change, run by the admin task (it owns the session) */
    SemaphoreHandle_t mutex;
    bool wifi_req;
    char wifi_ssid[33];
    char wifi_pass[65];
    char wifi_state[12];     /* idle / testing / ok / failed */
    char wifi_tried[33];
    uint8_t wifi_reason;
    int64_t restart_at_us;
} s = {.wifi_state = "idle"};

/* ---------------- helpers for the other admin files ---------------- */

void kfb_admin_touch(httpd_req_t *req)
{
    (void)req;
    s.last_us = esp_timer_get_time();
    s.requests++;
}

void kfb_admin_set_busy(bool busy)
{
    s.busy = busy;
    s.last_us = esp_timer_get_time();
}

void kfb_admin_client_ip(httpd_req_t *req, char *out, size_t cap)
{
    snprintf(out, cap, "?");
    int fd = httpd_req_to_sockfd(req);
    struct sockaddr_in6 addr;
    socklen_t len = sizeof(addr);
    if (fd >= 0 && getpeername(fd, (struct sockaddr *)&addr, &len) == 0) {
        if (addr.sin6_family == AF_INET6) {
            /* IPv4-mapped IPv6: the last four bytes */
            inet_ntop(AF_INET, (const uint8_t *)&addr.sin6_addr + 12, out, cap);
        } else {
            inet_ntop(AF_INET, &((struct sockaddr_in *)&addr)->sin_addr, out, cap);
        }
    }
}

esp_err_t kfb_admin_queue_wifi(const char *ssid, const char *pass)
{
    if (!s.mutex || s.state != KFB_ADMIN_ON) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(s.mutex, portMAX_DELAY);
    bool busy = s.wifi_req || !strcmp(s.wifi_state, "testing");
    if (!busy) {
        strlcpy(s.wifi_ssid, ssid, sizeof(s.wifi_ssid));
        strlcpy(s.wifi_pass, pass ? pass : "", sizeof(s.wifi_pass));
        strlcpy(s.wifi_tried, ssid, sizeof(s.wifi_tried));
        strlcpy(s.wifi_state, "testing", sizeof(s.wifi_state));
        s.wifi_req = true;
    }
    xSemaphoreGive(s.mutex);
    if (busy) {
        return ESP_ERR_INVALID_STATE;
    }
    xTaskNotifyGive(s.task);
    return ESP_OK;
}

void kfb_admin_wifi_status(char *state, size_t cap, char *ssid, size_t ssid_cap, uint8_t *reason)
{
    if (!s.mutex) {
        strlcpy(state, "idle", cap);
        ssid[0] = '\0';
        *reason = 0;
        return;
    }
    xSemaphoreTake(s.mutex, portMAX_DELAY);
    strlcpy(state, s.wifi_state, cap);
    strlcpy(ssid, s.wifi_tried, ssid_cap);
    *reason = s.wifi_reason;
    xSemaphoreGive(s.mutex);
}

void kfb_admin_restart_later(uint32_t ms)
{
    s.restart_at_us = esp_timer_get_time() + (int64_t)ms * 1000;
    if (s.task) {
        xTaskNotifyGive(s.task);
    }
}

/* ---------------- server ---------------- */

static esp_err_t h_root(httpd_req_t *req)
{
    kfb_admin_touch(req);
    return kfb_admin_send_page(req);
}

static bool http_start(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 7168;          /* JSON building, OTA (internal RAM: keep it lean) */
    cfg.max_open_sockets = 5;   /* + 3 internal <= CONFIG_LWIP_MAX_SOCKETS (10) */
    cfg.max_uri_handlers = 40;
    cfg.lru_purge_enable = true;
    cfg.recv_wait_timeout = 15;
    cfg.send_wait_timeout = 15;
    cfg.uri_match_fn = httpd_uri_match_wildcard;
    cfg.core_id = 0;
    if (httpd_start(&s.http, &cfg) != ESP_OK) {
        s.http = NULL;
        return false;
    }
    const httpd_uri_t root = {.uri = "/", .method = HTTP_GET, .handler = h_root};
    httpd_register_uri_handler(s.http, &root);
    kfb_admin_register_api(s.http);
    return true;
}

static void mdns_start(void)
{
    if (mdns_init() != ESP_OK) {
        ESP_LOGW(TAG, "mDNS failed: use the IP address");
        return;
    }
    mdns_hostname_set(KFB_ADMIN_HOST);
    mdns_instance_name_set("Kanguru Fridge Buddy");
    mdns_service_add("Kanguru Fridge Buddy", "_http", "_tcp", 80, NULL, 0);
}

static void notify(const char *tr, const char *en)
{
    kfb_notify_t n = {.level = KFB_NOTIFY_NORMAL, .icon = KFB_ICON_SETTINGS, .quiet = true,
                      .title = kfb_i18n_lang() == KFB_LANG_TR ? tr : en};
    kfb_notify_post_ex(&n);
}

static void do_wifi_change(void)
{
    char ssid[33], pass[65];
    xSemaphoreTake(s.mutex, portMAX_DELAY);
    strlcpy(ssid, s.wifi_ssid, sizeof(ssid));
    strlcpy(pass, s.wifi_pass, sizeof(pass));
    memset(s.wifi_pass, 0, sizeof(s.wifi_pass));
    s.wifi_req = false;
    xSemaphoreGive(s.mutex);

    s.busy = true;
    vTaskDelay(pdMS_TO_TICKS(500));   /* the 202 answer goes out first */
    esp_err_t err = kfb_net_session_switch(ssid, pass, 15000);
    memset(pass, 0, sizeof(pass));
    s.busy = false;
    xSemaphoreTake(s.mutex, portMAX_DELAY);
    strlcpy(s.wifi_state, err == ESP_OK ? "ok" : "failed", sizeof(s.wifi_state));
    s.wifi_reason = kfb_net_last_reason();
    xSemaphoreGive(s.mutex);
    kfb_admin_log("device", "wifi change", err == ESP_OK ? "ok" : "failed, previous network kept");
    kfb_net_link_t link;
    if (kfb_net_link_info(&link) == ESP_OK) {
        strlcpy(s.ip, link.ip, sizeof(s.ip));
    }
}

static void admin_task(void *arg)
{
    (void)arg;
    s.state = KFB_ADMIN_STARTING;
    esp_err_t err = kfb_net_has_credentials() ? kfb_net_session_begin(20000) : ESP_ERR_NOT_FOUND;
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "no Wi-Fi: %s", esp_err_to_name(err));
        s.state = KFB_ADMIN_FAILED;
        s.task = NULL;
        vTaskDelete(NULL);
        return;
    }
    kfb_net_session_share(true);   /* the feeds use this connection meanwhile */
    kfb_net_link_t link;
    if (kfb_net_link_info(&link) == ESP_OK) {
        strlcpy(s.ip, link.ip, sizeof(s.ip));
    }
    kfb_admin_log_prune();
    bool ok = http_start();
    if (ok) {
        mdns_start();
    }
    s.last_us = esp_timer_get_time();
    s.state = ok ? KFB_ADMIN_ON : KFB_ADMIN_FAILED;
    ESP_LOGI(TAG, "admin panel %s: http://%s.local  http://%s", ok ? "on" : "FAILED", KFB_ADMIN_HOST, s.ip);
    if (ok) {
        kfb_admin_log("device", "admin mode on", s.ip);
    }

    int64_t lost_since = 0;
    while (ok && !s.stop) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
        int64_t now = esp_timer_get_time();
        bool req;
        xSemaphoreTake(s.mutex, portMAX_DELAY);
        req = s.wifi_req;
        xSemaphoreGive(s.mutex);
        if (req) {
            do_wifi_change();
            continue;
        }
        if (s.restart_at_us && now >= s.restart_at_us) {
            ESP_LOGW(TAG, "restart requested by the panel");
            esp_restart();
        }
        if (!s.busy && now - s.last_us > (int64_t)KFB_ADMIN_IDLE_S * 1000000) {
            ESP_LOGI(TAG, "15 min without a request: closing");
            notify("Yönetim paneli kapandı", "Admin panel closed");
            break;
        }
        if (!kfb_net_connected()) {
            lost_since = lost_since ? lost_since : now;
            if (!s.busy && now - lost_since > (int64_t)LOST_WIFI_S * 1000000) {
                ESP_LOGW(TAG, "Wi-Fi lost: closing");
                notify("Yönetim paneli: Wi-Fi koptu", "Admin panel: Wi-Fi lost");
                break;
            }
        } else {
            lost_since = 0;
        }
    }

    if (s.http) {
        httpd_stop(s.http);
        s.http = NULL;
    }
    mdns_free();
    kfb_admin_log("device", "admin mode off", s.stop ? "stopped" : "timeout");
    kfb_net_session_share(false);
    kfb_net_session_end();   /* back to the offline-first rhythm */
    s.state = KFB_ADMIN_OFF;
    s.task = NULL;
    vTaskDelete(NULL);
}

/* ---------------- public ---------------- */

esp_err_t kfb_admin_start(void)
{
    if (!s.mutex) {
        s.mutex = xSemaphoreCreateMutex();
        if (!s.mutex) {
            return ESP_ERR_NO_MEM;
        }
    }
    if (s.task) {
        return ESP_OK;
    }
    s.stop = false;
    s.busy = false;
    s.requests = 0;
    s.ip[0] = '\0';
    s.restart_at_us = 0;
    strlcpy(s.wifi_state, "idle", sizeof(s.wifi_state));
    s.state = KFB_ADMIN_STARTING;
    BaseType_t r = xTaskCreatePinnedToCore(admin_task, "admin", 6144, NULL, 3, &s.task, 0);
    return r == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

void kfb_admin_stop(void)
{
    if (s.busy) {
        return;   /* an update or restore must not be cut off (spec 14.1) */
    }
    s.stop = true;
    if (s.task) {
        xTaskNotifyGive(s.task);
    }
}

void kfb_admin_get(kfb_admin_info_t *out)
{
    memset(out, 0, sizeof(*out));
    out->state = s.state;
    strlcpy(out->ip, s.ip, sizeof(out->ip));
    out->busy = s.busy;
    out->requests = s.requests;
    if (s.state == KFB_ADMIN_ON) {
        int64_t idle = (esp_timer_get_time() - s.last_us) / 1000000;
        out->idle_s = (uint32_t)idle;
        out->left_s = idle < KFB_ADMIN_IDLE_S ? (uint32_t)(KFB_ADMIN_IDLE_S - idle) : 0;
    }
}
