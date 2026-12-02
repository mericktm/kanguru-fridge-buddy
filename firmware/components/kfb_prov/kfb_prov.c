#include "kfb_prov.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "kfb_i18n.h"
#include "kfb_net.h"
#include "kfb_prov_priv.h"
#include "lwip/sockets.h"

static const char *TAG = "kfb_prov";

#define MAX_APS      20
#define TIMEOUT_US   (10LL * 60 * 1000000)
#define AP_IP        "192.168.4.1"

static struct {
    SemaphoreHandle_t mutex;
    TaskHandle_t task;
    httpd_handle_t http;
    int dns_sock;
    volatile bool stop;
    kfb_prov_info_t info;
    kfb_ap_t aps[MAX_APS];
    int n_aps;
    /* pending request from the page (cleared after use) */
    bool req;
    char req_ssid[33];
    char req_pass[65];
} s = {.dns_sock = -1};

#define LOCK()   xSemaphoreTake(s.mutex, portMAX_DELAY)
#define UNLOCK() xSemaphoreGive(s.mutex)

static void set_state(kfb_prov_state_t st)
{
    LOCK();
    s.info.state = st;
    s.info.generation++;
    UNLOCK();
}

/* ---------------- DNS: every name -> 192.168.4.1 (captive portal) ---------------- */

static void dns_task(void *arg)
{
    (void)arg;
    uint8_t buf[512];
    while (!s.stop && s.dns_sock >= 0) {
        struct sockaddr_in from;
        socklen_t fl = sizeof(from);
        int n = recvfrom(s.dns_sock, buf, sizeof(buf), 0, (struct sockaddr *)&from, &fl);
        if (n < 12) {
            continue;   /* timeout (1 s) or junk */
        }
        uint16_t qd = (uint16_t)(buf[4] << 8 | buf[5]);
        if ((buf[2] & 0x80) || qd == 0) {
            continue;   /* not a query */
        }
        /* end of the first question: name labels, then type + class */
        int p = 12;
        while (p < n && buf[p]) {
            p += buf[p] + 1;
        }
        p += 5;
        if (p > n || p + 16 > (int)sizeof(buf)) {
            continue;
        }
        bool type_a = buf[p - 4] == 0 && buf[p - 3] == 1;
        buf[2] = 0x81;                 /* response, recursion desired copied */
        buf[3] = 0x80;                 /* recursion available, no error */
        buf[4] = 0;
        buf[5] = 1;                    /* one question */
        buf[6] = 0;
        buf[7] = type_a ? 1 : 0;       /* one answer for A queries */
        memset(buf + 8, 0, 4);
        int len = p;
        if (type_a) {
            static const uint8_t ans[] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 192, 168, 4, 1};
            memcpy(buf + p, ans, sizeof(ans));
            len += sizeof(ans);
        }
        sendto(s.dns_sock, buf, (size_t)len, 0, (struct sockaddr *)&from, fl);
    }
    vTaskDelete(NULL);
}

static void dns_start(void)
{
    s.dns_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s.dns_sock < 0) {
        return;
    }
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY)};
    struct timeval tv = {.tv_sec = 1};
    setsockopt(s.dns_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    if (bind(s.dns_sock, (struct sockaddr *)&a, sizeof(a)) != 0) {
        close(s.dns_sock);
        s.dns_sock = -1;
        return;
    }
    xTaskCreatePinnedToCore(dns_task, "prov_dns", 3072, NULL, 3, NULL, 0);
}

/* ---------------- HTTP ---------------- */

static bool turkish(void)
{
    return kfb_i18n_lang() == KFB_LANG_TR;
}

static esp_err_t h_root(httpd_req_t *req)
{
    return kfb_prov_send_page(req, turkish());
}

static void json_str(char **o, char *end, const char *str)
{
    if (*o < end) {
        *(*o)++ = '"';
    }
    for (; *str && *o < end - 2; str++) {
        unsigned char c = (unsigned char)*str;
        if (c == '"' || c == '\\') {
            *(*o)++ = '\\';
            *(*o)++ = (char)c;
        } else if (c < 0x20) {
            *(*o)++ = ' ';
        } else {
            *(*o)++ = (char)c;
        }
    }
    if (*o < end) {
        *(*o)++ = '"';
    }
}

static esp_err_t h_scan(httpd_req_t *req)
{
    char *buf = malloc(MAX_APS * 90 + 8);
    if (!buf) {
        return httpd_resp_send_500(req);
    }
    char *o = buf, *end = buf + MAX_APS * 90 + 6;
    *o++ = '[';
    LOCK();
    int shown = 0;
    for (int i = 0; i < s.n_aps; i++) {
        if (!s.aps[i].ssid[0]) {
            continue;   /* hidden: the page has its own entry */
        }
        bool dup = false;
        for (int k = 0; k < i && !dup; k++) {
            dup = strcmp(s.aps[k].ssid, s.aps[i].ssid) == 0;   /* mesh / repeaters: list once */
        }
        if (dup) {
            continue;
        }
        if (shown++) {
            *o++ = ',';
        }
        o += snprintf(o, (size_t)(end - o), "{\"s\":");
        json_str(&o, end, s.aps[i].ssid);
        o += snprintf(o, (size_t)(end - o), ",\"r\":%d,\"o\":%d}", s.aps[i].rssi, strcmp(s.aps[i].auth, "open") == 0);
    }
    UNLOCK();
    *o++ = ']';
    httpd_resp_set_type(req, "application/json");
    esp_err_t err = httpd_resp_send(req, buf, o - buf);
    free(buf);
    return err;
}

static esp_err_t h_wifi(httpd_req_t *req)
{
    char body[256];
    if (req->content_len <= 0 || req->content_len >= (int)sizeof(body)) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "size");
    }
    int got = 0;
    while (got < req->content_len) {
        int r = httpd_req_recv(req, body + got, (size_t)(req->content_len - got));
        if (r <= 0) {
            return ESP_FAIL;
        }
        got += r;
    }
    body[got] = '\0';
    cJSON *j = cJSON_Parse(body);
    memset(body, 0, sizeof(body));   /* had the password */
    const cJSON *ssid = cJSON_GetObjectItemCaseSensitive(j, "ssid");
    const cJSON *pass = cJSON_GetObjectItemCaseSensitive(j, "pass");
    bool ok = cJSON_IsString(ssid) && ssid->valuestring[0] && strlen(ssid->valuestring) <= 32 &&
              cJSON_IsString(pass) && (pass->valuestring[0] == 0 ||
                                       (strlen(pass->valuestring) >= 8 && strlen(pass->valuestring) <= 64));
    if (ok) {
        LOCK();
        bool busy = s.info.state == KFB_PROV_TESTING || s.req;
        if (!busy) {
            strlcpy(s.req_ssid, ssid->valuestring, sizeof(s.req_ssid));
            strlcpy(s.req_pass, pass->valuestring, sizeof(s.req_pass));
            s.req = true;
            strlcpy(s.info.ssid, s.req_ssid, sizeof(s.info.ssid));
            s.info.state = KFB_PROV_TESTING;
            s.info.generation++;
        }
        UNLOCK();
        ok = !busy;
    }
    if (cJSON_IsString(pass)) {
        memset(pass->valuestring, 0, strlen(pass->valuestring));
    }
    cJSON_Delete(j);
    if (!ok) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid");
    }
    xTaskNotifyGive(s.task);
    httpd_resp_set_status(req, "202 Accepted");
    return httpd_resp_send(req, "{}", 2);
}

static esp_err_t h_status(httpd_req_t *req)
{
    kfb_prov_info_t p;
    kfb_prov_get(&p);
    const char *st = p.state == KFB_PROV_TESTING ? "testing" : p.state == KFB_PROV_OK ? "ok"
                     : p.state == KFB_PROV_FAILED ? "failed" : "idle";
    char out[96];
    int n = snprintf(out, sizeof(out), "{\"state\":\"%s\",\"reason\":\"%s\"}", st, kfb_net_reason_str(p.reason));
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, out, n);
}

/* Anything else (phone connectivity checks too): to the setup page. */
static esp_err_t h_redirect(httpd_req_t *req, httpd_err_code_t err)
{
    (void)err;
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://" AP_IP "/");
    return httpd_resp_send(req, NULL, 0);
}

static esp_err_t h_redirect_get(httpd_req_t *req)
{
    return h_redirect(req, HTTPD_404_NOT_FOUND);
}

static void http_start(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 6144;
    cfg.max_open_sockets = 5;
    cfg.lru_purge_enable = true;
    cfg.core_id = 0;
    if (httpd_start(&s.http, &cfg) != ESP_OK) {
        s.http = NULL;
        return;
    }
    const httpd_uri_t uris[] = {
        {.uri = "/", .method = HTTP_GET, .handler = h_root},
        {.uri = "/api/scan", .method = HTTP_GET, .handler = h_scan},
        {.uri = "/api/status", .method = HTTP_GET, .handler = h_status},
        {.uri = "/api/wifi", .method = HTTP_POST, .handler = h_wifi},
        /* Android / iOS / Windows checks: answering with a redirect opens the portal */
        {.uri = "/generate_204", .method = HTTP_GET, .handler = h_redirect_get},
        {.uri = "/hotspot-detect.html", .method = HTTP_GET, .handler = h_redirect_get},
        {.uri = "/connecttest.txt", .method = HTTP_GET, .handler = h_redirect_get},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(s.http, &uris[i]);
    }
    httpd_register_err_handler(s.http, HTTPD_404_NOT_FOUND, h_redirect);
}

/* ---------------- task ---------------- */

static void prov_task(void *arg)
{
    (void)arg;
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    LOCK();
    snprintf(s.info.ap_ssid, sizeof(s.info.ap_ssid), "Kanguru-%02X%02X", mac[4], mac[5]);
    snprintf(s.info.ap_pass, sizeof(s.info.ap_pass), "%08lu", (unsigned long)(esp_random() % 100000000UL));
    s.info.state = KFB_PROV_STARTING;
    s.info.generation++;
    UNLOCK();

    int n = 0;
    esp_err_t err = kfb_net_prov_begin(s.info.ap_ssid, s.info.ap_pass, s.aps, MAX_APS, &n);
    LOCK();
    s.n_aps = n;
    UNLOCK();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "setup network failed: %s", esp_err_to_name(err));
        set_state(KFB_PROV_ERROR);
        s.task = NULL;
        vTaskDelete(NULL);
        return;
    }
    http_start();
    dns_start();
    set_state(KFB_PROV_WAITING);

    int64_t until = esp_timer_get_time() + TIMEOUT_US;
    while (!s.stop && esp_timer_get_time() < until) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(500));
        LOCK();
        bool req = s.req;
        kfb_prov_state_t st = s.info.state;
        UNLOCK();
        if (req) {
            char ssid[33], pass[65];
            LOCK();
            strlcpy(ssid, s.req_ssid, sizeof(ssid));
            strlcpy(pass, s.req_pass, sizeof(pass));
            memset(s.req_pass, 0, sizeof(s.req_pass));
            UNLOCK();
            vTaskDelay(pdMS_TO_TICKS(400));   /* let the 202 reach the phone first */
            err = kfb_net_prov_try(ssid, pass, 15000);
            memset(pass, 0, sizeof(pass));
            LOCK();
            s.req = false;
            s.info.reason = kfb_net_last_reason();
            s.info.state = err == ESP_OK ? KFB_PROV_OK : KFB_PROV_FAILED;
            s.info.generation++;
            UNLOCK();
            if (err == ESP_OK) {
                until = esp_timer_get_time() + 60LL * 1000000;   /* page shows "connected", then close */
            }
        } else if (st == KFB_PROV_WAITING && kfb_net_prov_clients() > 0) {
            set_state(KFB_PROV_PHONE);
        } else if (st == KFB_PROV_PHONE && kfb_net_prov_clients() == 0) {
            set_state(KFB_PROV_WAITING);
        }
    }

    if (s.http) {
        httpd_stop(s.http);
        s.http = NULL;
    }
    if (s.dns_sock >= 0) {
        int sock = s.dns_sock;
        s.dns_sock = -1;
        vTaskDelay(pdMS_TO_TICKS(1200));   /* dns task leaves its 1 s receive */
        close(sock);
    }
    kfb_net_prov_end();
    LOCK();
    if (s.info.state != KFB_PROV_OK) {
        s.info.state = KFB_PROV_OFF;
    }
    s.info.generation++;
    UNLOCK();
    s.task = NULL;
    vTaskDelete(NULL);
}

/* ---------------- public ---------------- */

esp_err_t kfb_prov_start(void)
{
    if (!s.mutex) {
        s.mutex = xSemaphoreCreateMutex();
        if (!s.mutex) {
            return ESP_ERR_NO_MEM;
        }
    }
    if (s.task) {
        return ESP_OK;   /* already running */
    }
    LOCK();
    memset(&s.info, 0, sizeof(s.info));
    s.info.state = KFB_PROV_STARTING;
    s.req = false;
    s.stop = false;
    UNLOCK();
    BaseType_t ok = xTaskCreatePinnedToCore(prov_task, "prov", 6144, NULL, 3, &s.task, 0);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

void kfb_prov_stop(void)
{
    s.stop = true;
    if (s.task) {
        xTaskNotifyGive(s.task);
    }
}

void kfb_prov_get(kfb_prov_info_t *out)
{
    if (!s.mutex) {
        memset(out, 0, sizeof(*out));
        return;
    }
    LOCK();
    *out = s.info;
    UNLOCK();
}

void kfb_prov_wifi_qr(const kfb_prov_info_t *p, char *out, size_t cap)
{
    /* \ ; , : " are escaped in the WIFI: format */
    char ssid[48], pass[32];
    const char *src[2] = {p->ap_ssid, p->ap_pass};
    char *dst[2] = {ssid, pass};
    size_t dcap[2] = {sizeof(ssid), sizeof(pass)};
    for (int k = 0; k < 2; k++) {
        size_t o = 0;
        for (const char *c = src[k]; *c && o + 2 < dcap[k]; c++) {
            if (strchr("\\;,:\"", *c)) {
                dst[k][o++] = '\\';
            }
            dst[k][o++] = *c;
        }
        dst[k][o] = '\0';
    }
    snprintf(out, cap, "WIFI:T:WPA;S:%s;P:%s;;", ssid, pass);
}
