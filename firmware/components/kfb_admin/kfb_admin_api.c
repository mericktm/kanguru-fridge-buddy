/* Admin panel JSON API. Every handler marks activity (15-minute timer).
 * Destructive operations need a device confirmation token (spec 14.2):
 *   POST /api/confirm {"action":"restore|ota|factory"} -> {"id":N}
 *   GET  /api/confirm?id=N -> {"state":"pending|approved|denied|expired"}
 *   then POST /api/restore?token=N, /api/ota?token=N, /api/factory?token=N */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/param.h>
#include <time.h>
#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_mac.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "kfb_admin.h"
#include "kfb_admin_priv.h"
#include "kfb_backup.h"
#include "kfb_core.h"
#include "kfb_display.h"
#include "kfb_feed.h"
#include "kfb_home.h"
#include "kfb_i18n.h"
#include "kfb_market.h"
#include "kfb_stocks.h"
#include "kfb_nav.h"
#include "kfb_net.h"
#include "kfb_news.h"
#include "kfb_notify.h"
#include "kfb_pet.h"
#include "kfb_power.h"
#include "kfb_soak.h"
#include "kfb_storage.h"
#include "kfb_tz.h"
#include "kfb_weather.h"
#include "lvgl.h"

#ifndef KFB_GIT_COMMIT
#define KFB_GIT_COMMIT "unknown"
#endif

#define BODY_MAX 6144

/* ---------------- helpers ---------------- */

esp_err_t kfb_admin_send_json(httpd_req_t *req, const char *json)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t send_cjson(httpd_req_t *req, cJSON *j)
{
    char *txt = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!txt) {
        return httpd_resp_send_500(req);
    }
    esp_err_t err = kfb_admin_send_json(req, txt);
    cJSON_free(txt);
    return err;
}

esp_err_t kfb_admin_send_err(httpd_req_t *req, int status, const char *msg)
{
    char st[24], body[160];
    snprintf(st, sizeof(st), "%d %s", status, status == 403 ? "Forbidden" : status == 409 ? "Conflict"
                                                                         : status == 413 ? "Too Large"
                                                                                         : "Bad Request");
    httpd_resp_set_status(req, st);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "error", msg);
    char *txt = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    snprintf(body, sizeof(body), "%s", txt ? txt : "{}");
    cJSON_free(txt);
    return kfb_admin_send_json(req, body);
}

int kfb_admin_recv_body(httpd_req_t *req, char *buf, size_t cap)
{
    if (req->content_len >= cap) {
        return -1;
    }
    int got = 0;
    while (got < (int)req->content_len) {
        int r = httpd_req_recv(req, buf + got, req->content_len - (size_t)got);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (r <= 0) {
            return -1;
        }
        got += r;
    }
    buf[got] = '\0';
    return got;
}

bool kfb_admin_query_u32(httpd_req_t *req, const char *key, uint32_t *out)
{
    char q[96], v[16];
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) != ESP_OK ||
        httpd_query_key_value(q, key, v, sizeof(v)) != ESP_OK) {
        return false;
    }
    *out = (uint32_t)strtoul(v, NULL, 10);
    return true;
}

static cJSON *recv_json(httpd_req_t *req)
{
    char *buf = malloc(BODY_MAX);
    if (!buf) {
        return NULL;
    }
    int n = kfb_admin_recv_body(req, buf, BODY_MAX);
    cJSON *j = n > 0 ? cJSON_ParseWithLength(buf, (size_t)n) : NULL;
    memset(buf, 0, BODY_MAX);   /* may have held a password or a key */
    free(buf);
    return j;
}

static void log_req(httpd_req_t *req, const char *action, const char *result)
{
    char ip[48];
    kfb_admin_client_ip(req, ip, sizeof(ip));
    kfb_admin_log(ip, action, result);
}

static bool tr(void)
{
    return kfb_i18n_lang() == KFB_LANG_TR;
}

/* ---------------- info / health / performance ---------------- */

static esp_err_t h_info(httpd_req_t *req)
{
    kfb_admin_touch(req);
    const esp_app_desc_t *app = esp_app_get_description();
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "name", "Kanguru Fridge Buddy");
    cJSON_AddStringToObject(j, "serial", kfb_serial());
    cJSON_AddStringToObject(j, "version", app->version);
    cJSON_AddStringToObject(j, "commit", KFB_GIT_COMMIT);
    char b[64];
    snprintf(b, sizeof(b), "%s %s", app->date, app->time);
    cJSON_AddStringToObject(j, "built", b);
    cJSON_AddStringToObject(j, "idf", app->idf_ver);
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(b, sizeof(b), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    cJSON_AddStringToObject(j, "mac", b);
    kfb_net_link_t link;
    if (kfb_net_link_info(&link) == ESP_OK) {
        cJSON_AddStringToObject(j, "ssid", link.ssid);
        cJSON_AddStringToObject(j, "ip", link.ip);
        cJSON_AddNumberToObject(j, "rssi", link.rssi);
        cJSON_AddNumberToObject(j, "channel", link.channel);
    }
    cJSON_AddNumberToObject(j, "uptime", (double)(esp_timer_get_time() / 1000000));
    cJSON_AddStringToObject(j, "reset", kfb_core_reset_reason_str());
    cJSON_AddStringToObject(j, "lang", tr() ? "tr" : "en");
    const esp_partition_t *run = esp_ota_get_running_partition();
    cJSON_AddStringToObject(j, "partition", run ? run->label : "?");
#ifdef CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT
    cJSON_AddBoolToObject(j, "signed_updates", true);
#else
    cJSON_AddBoolToObject(j, "signed_updates", false);
#endif
    kfb_power_status_t p;
    kfb_power_get(&p);
    cJSON *bat = cJSON_AddObjectToObject(j, "battery");
    cJSON_AddBoolToObject(bat, "reading", p.charge.battery);
    cJSON_AddNumberToObject(bat, "mv", (int)p.charge.mv);
    cJSON_AddNumberToObject(bat, "percent", p.percent);
    cJSON_AddBoolToObject(bat, "usb", p.charge.usb);
    cJSON_AddBoolToObject(bat, "charging", p.charge.charging);
    cJSON_AddBoolToObject(bat, "full", p.charge.full);
    kfb_admin_info_t ai;
    kfb_admin_get(&ai);
    cJSON_AddNumberToObject(j, "admin_left", ai.left_s);
    return send_cjson(req, j);
}

static void comp(cJSON *arr, const char *id, const char *state, const char *detail)
{
    cJSON *c = cJSON_CreateObject();
    cJSON_AddStringToObject(c, "id", id);
    cJSON_AddStringToObject(c, "state", state);
    cJSON_AddStringToObject(c, "detail", detail);
    cJSON_AddItemToArray(arr, c);
}

/* Per component, no overall score (spec 14.8). */
static esp_err_t h_health(httpd_req_t *req)
{
    kfb_admin_touch(req);
    kfb_status_t st;
    kfb_status_get(&st);
    cJSON *j = cJSON_CreateObject();
    cJSON *a = cJSON_AddArrayToObject(j, "components");
    char d[160];
    comp(a, "display", st.display_ok ? "healthy" : "error", st.display_ok ? "GC9A01 240x240" : "init failed");
    comp(a, "touch", st.touch_ok ? "healthy" : "error", st.touch_ok ? "CST816S" : "not found");
    comp(a, "imu", st.imu_ok ? "healthy" : "warning", st.imu_ok ? "QMI8658" : "not found");
    kfb_power_status_t p;
    kfb_power_get(&p);
    if (p.charge.battery) {
        bool cal_set;
        kfb_power_cal(&cal_set);
        snprintf(d, sizeof(d), "%.2f V, %d %% (%s)%s", (double)p.charge.mv / 1000.0, p.percent,
                 cal_set ? "calibrated" : "not calibrated yet",
                 p.charge.usb ? ", USB power" : "");
    } else {
        snprintf(d, sizeof(d), "no reading%s", p.charge.usb ? ", USB power" : "");
    }
    comp(a, "battery", !p.charge.battery ? "warning" : p.level >= KFB_BAT_CRITICAL ? "error"
                       : p.level >= KFB_BAT_SAVER ? "warning" : "healthy", d);
    size_t ifree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    size_t imin = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
    size_t iblk = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    snprintf(d, sizeof(d), "%u KB free (largest block %u KB), lowest since boot %u KB", (unsigned)(ifree / 1024),
             (unsigned)(iblk / 1024), (unsigned)(imin / 1024));
    /* "lowest" is since boot: a low point that is over shows as a warning,
     * only a low value now is an error */
    comp(a, "memory", ifree < 20 * 1024 || iblk < 8 * 1024 ? "error"
                      : ifree < 40 * 1024 || imin < 16 * 1024 ? "warning" : "healthy", d);
    size_t pfree = heap_caps_get_free_size(MALLOC_CAP_SPIRAM), ptot = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    snprintf(d, sizeof(d), "%u / %u KB free", (unsigned)(pfree / 1024), (unsigned)(ptot / 1024));
    comp(a, "psram", ptot == 0 ? "error" : pfree < 128 * 1024 ? "warning" : "healthy", d);
    uint32_t fsize = 0;
    esp_flash_get_size(NULL, &fsize);
    snprintf(d, sizeof(d), "%u MB", (unsigned)(fsize / (1024 * 1024)));
    comp(a, "flash", fsize >= 16 * 1024 * 1024 ? "healthy" : "warning", d);
    size_t total = 0, used = 0;
    bool fs = st.storage_ok && kfb_fs_info(&total, &used) == ESP_OK && total;
    snprintf(d, sizeof(d), "%u / %u KB used", (unsigned)(used / 1024), (unsigned)(total / 1024));
    comp(a, "storage", !fs ? "error" : used * 10 > total * 9 ? "warning" : "healthy", fs ? d : "LittleFS not mounted");
    snprintf(d, sizeof(d), "%s, clock %s", kfb_net_connected() ? "connected" : "off",
             kfb_net_sync_state() == KFB_SYNC_OK ? "synced" : kfb_net_sync_state() == KFB_SYNC_FAILED ? "sync failed"
                                                                                                      : "not synced");
    comp(a, "wifi", kfb_net_sync_state() == KFB_SYNC_FAILED ? "warning" : "healthy", d);
    const esp_partition_t *run = esp_ota_get_running_partition();
    esp_ota_img_states_t ost = ESP_OTA_IMG_VALID;
    esp_ota_get_state_partition(run, &ost);
    if (ost == ESP_OTA_IMG_PENDING_VERIFY) {
        /* the first 60 s after an update: expected, not a problem */
        snprintf(d, sizeof(d), "%s on %s: new firmware on trial (first 60 s, then confirmed)",
                 esp_app_get_description()->version, run ? run->label : "?");
        comp(a, "firmware", "info", d);
    } else {
        snprintf(d, sizeof(d), "%s on %s, %lu abnormal resets", esp_app_get_description()->version,
                 run ? run->label : "?", (unsigned long)kfb_core_abnormal_resets());
        comp(a, "firmware", kfb_core_abnormal_resets() > 0 ? "warning" : "healthy", d);
    }
    char ctask[20];
    int64_t cwhen = 0;
    int nc = kfb_soak_crash_count();
    if (nc > 0 && kfb_soak_last_crash(ctask, sizeof(ctask), &cwhen)) {
        snprintf(d, sizeof(d), "%d report(s), last in %s (see Device > Crash reports)", nc, ctask);
        comp(a, "crashes", "warning", d);
    } else {
        comp(a, "crashes", "healthy", "no crash reports");
    }
    cJSON_AddNumberToObject(j, "checked", (double)time(NULL));
    return send_cjson(req, j);
}

/* CPU from the FreeRTOS run-time counters, between two panel polls. */
typedef struct {
    TaskHandle_t h;
    configRUN_TIME_COUNTER_TYPE rt;
} prev_t;
static prev_t s_prev[48];
static int s_nprev;
static int64_t s_prev_us;

static esp_err_t h_perf(httpd_req_t *req)
{
    kfb_admin_touch(req);
    UBaseType_t n = uxTaskGetNumberOfTasks() + 4;
    TaskStatus_t *ts = malloc(sizeof(TaskStatus_t) * n);
    if (!ts) {
        return httpd_resp_send_500(req);
    }
    configRUN_TIME_COUNTER_TYPE total;
    n = uxTaskGetSystemState(ts, n, &total);
    int64_t now = esp_timer_get_time();
    int64_t dt = now - s_prev_us;
    cJSON *j = cJSON_CreateObject();
    cJSON *tasks = cJSON_AddArrayToObject(j, "tasks");
    double idle[2] = {-1, -1};
    for (UBaseType_t i = 0; i < n; i++) {
        double pct = -1;
        for (int k = 0; k < s_nprev && s_prev_us; k++) {
            if (s_prev[k].h == ts[i].xHandle && dt > 0) {
                pct = 100.0 * (double)(ts[i].ulRunTimeCounter - s_prev[k].rt) / (double)dt;
                break;
            }
        }
        if (!strcmp(ts[i].pcTaskName, "IDLE0")) {
            idle[0] = pct;
        } else if (!strcmp(ts[i].pcTaskName, "IDLE1")) {
            idle[1] = pct;
        } else if (pct >= 0) {
            cJSON *t = cJSON_CreateObject();
            cJSON_AddStringToObject(t, "name", ts[i].pcTaskName);
            cJSON_AddNumberToObject(t, "core", ts[i].xCoreID == tskNO_AFFINITY ? -1 : (int)ts[i].xCoreID);
            cJSON_AddNumberToObject(t, "cpu", (int)(pct * 10) / 10.0);
            cJSON_AddNumberToObject(t, "stack_free", (int)ts[i].usStackHighWaterMark);
            cJSON_AddItemToArray(tasks, t);
        }
    }
    s_nprev = 0;
    for (UBaseType_t i = 0; i < n && s_nprev < (int)(sizeof(s_prev) / sizeof(s_prev[0])); i++) {
        s_prev[s_nprev].h = ts[i].xHandle;
        s_prev[s_nprev].rt = ts[i].ulRunTimeCounter;
        s_nprev++;
    }
    s_prev_us = now;
    free(ts);
    cJSON *cpu = cJSON_AddArrayToObject(j, "cpu");
    for (int c = 0; c < 2; c++) {
        cJSON_AddItemToArray(cpu, cJSON_CreateNumber(idle[c] < 0 ? -1 : (int)((100.0 - idle[c]) * 10) / 10.0));
    }
    cJSON_AddNumberToObject(j, "heap_free", (double)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(j, "heap_total", (double)heap_caps_get_total_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(j, "heap_min", (double)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(j, "psram_free", (double)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    cJSON_AddNumberToObject(j, "psram_total", (double)heap_caps_get_total_size(MALLOC_CAP_SPIRAM));
    size_t ft = 0, fu = 0;
    kfb_fs_info(&ft, &fu);
    cJSON_AddNumberToObject(j, "fs_used", (double)fu);
    cJSON_AddNumberToObject(j, "fs_total", (double)ft);
    const esp_partition_t *run = esp_ota_get_running_partition();
    cJSON_AddNumberToObject(j, "app_partition", run ? (double)run->size : 0);
    cJSON_AddNumberToObject(j, "uptime", (double)(now / 1000000));
    cJSON_AddStringToObject(j, "note", "CPU per FreeRTOS task (apps share the LVGL task: per-app use is not measured)");
    return send_cjson(req, j);
}

/* ---------------- settings ---------------- */

static esp_err_t h_settings_get(httpd_req_t *req)
{
    kfb_admin_touch(req);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "lang", tr() ? "tr" : "en");
    cJSON_AddNumberToObject(j, "brightness", kfb_quick_brightness());
    cJSON_AddBoolToObject(j, "saver", kfb_quick_saver());
    cJSON_AddBoolToObject(j, "charge_screen_on", kfb_power_charge_keep_on());
    cJSON_AddNumberToObject(j, "screen_timeout", kfb_power_screen_timeout());
    cJSON_AddNumberToObject(j, "tz", kfb_zone_get());
    cJSON *tzl = cJSON_AddArrayToObject(j, "tz_list");
    for (int i = 0; i < KFB_TZ_COUNT; i++) {
        cJSON_AddItemToArray(tzl, cJSON_CreateString(tr() ? kfb_tz_at(i)->name_tr : kfb_tz_at(i)->name_en));
    }
    kfb_loc_t loc;
    kfb_weather_location(&loc);
    cJSON *l = cJSON_AddObjectToObject(j, "location");
    cJSON_AddStringToObject(l, "name", loc.name);
    cJSON_AddNumberToObject(l, "lat", loc.lat);
    cJSON_AddNumberToObject(l, "lon", loc.lon);
    cJSON_AddNumberToObject(l, "source", loc.source);
    cJSON *cities = cJSON_AddArrayToObject(j, "cities");
    for (int i = 0; i < kfb_city_count(); i++) {
        cJSON_AddItemToArray(cities, cJSON_CreateString(kfb_city_name(i)));
    }
    cJSON *news = cJSON_AddArrayToObject(j, "news");
    for (int i = 0; i < KFB_NEWS_SOURCES; i++) {
        char name[24] = "", url[180] = "";
        cJSON *o = cJSON_CreateObject();
        if (kfb_news_source(i, name, sizeof(name), url, sizeof(url))) {
            cJSON_AddStringToObject(o, "name", name);
            cJSON_AddStringToObject(o, "url", url);
        }
        cJSON_AddItemToArray(news, o);
    }
    char mk[180] = "";
    kfb_nvs_get_str("kfb_mk", "url", mk, sizeof(mk));
    cJSON_AddStringToObject(j, "market_url", mk);
    char syms[KFB_ST_MAX][KFB_ST_SYM_LEN];
    int ns = kfb_stocks_symbols(syms);
    cJSON *sa = cJSON_AddArrayToObject(j, "stocks");
    for (int i = 0; i < ns; i++) {
        cJSON_AddItemToArray(sa, cJSON_CreateString(syms[i]));
    }
    cJSON_AddStringToObject(j, "stocks_source", kfb_stocks_source());
    cJSON *apps = cJSON_AddArrayToObject(j, "apps");
    for (int i = 0; i < kfb_app_menu_count(); i++) {
        const kfb_app_t *a = kfb_app_menu_at(i);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "id", a->id);
        cJSON_AddStringToObject(o, "name", kfb_app_name(a));
        cJSON_AddItemToArray(apps, o);
    }
    cJSON *favs = cJSON_AddArrayToObject(j, "favorites");
    for (int i = 0; i < kfb_fav_count(); i++) {
        cJSON_AddItemToArray(favs, cJSON_CreateString(kfb_fav_at(i)->id));
    }
    kfb_pet_t pet;
    if (kfb_display_lock(300)) {
        kfb_pet_get(&pet);
        kfb_display_unlock();
        cJSON *k = cJSON_AddObjectToObject(j, "kanguru");
        cJSON_AddNumberToObject(k, "happiness", (int)pet.happiness);
        cJSON_AddNumberToObject(k, "energy", (int)pet.energy);
        cJSON_AddNumberToObject(k, "attention", (int)pet.attention);
    }
    return send_cjson(req, j);
}

static esp_err_t h_settings_post(httpd_req_t *req)
{
    kfb_admin_touch(req);
    cJSON *j = recv_json(req);
    if (!cJSON_IsObject(j)) {
        cJSON_Delete(j);
        return kfb_admin_send_err(req, 400, "invalid JSON");
    }
    char changed[160] = "";
    const cJSON *v;
    bool refresh_wx = false, refresh_news = false, refresh_mk = false;
    if (!kfb_display_lock(1000)) {
        cJSON_Delete(j);
        return kfb_admin_send_err(req, 409, "device busy");
    }
    if (cJSON_IsString(v = cJSON_GetObjectItem(j, "lang"))) {
        kfb_i18n_set_lang(!strcmp(v->valuestring, "en") ? KFB_LANG_EN : KFB_LANG_TR);
        kfb_home_refresh();
        strlcat(changed, "lang ", sizeof(changed));
    }
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(j, "brightness"))) {
        kfb_quick_set_brightness((uint8_t)MAX(5, MIN(100, v->valueint)));
        strlcat(changed, "brightness ", sizeof(changed));
    }
    if (cJSON_IsBool(v = cJSON_GetObjectItem(j, "saver"))) {
        kfb_quick_set_saver(cJSON_IsTrue(v));
        strlcat(changed, "saver ", sizeof(changed));
    }
    if (cJSON_IsBool(v = cJSON_GetObjectItem(j, "charge_screen_on"))) {
        kfb_power_set_charge_keep_on(cJSON_IsTrue(v));
        strlcat(changed, "charge-screen ", sizeof(changed));
    }
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(j, "screen_timeout")) && v->valueint >= 0 &&
        kfb_power_set_screen_timeout((uint32_t)v->valueint)) {
        strlcat(changed, "screen-timeout ", sizeof(changed));
    }
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(j, "tz")) && v->valueint >= 0 && v->valueint < KFB_TZ_COUNT) {
        kfb_zone_set(v->valueint);
        kfb_home_refresh();
        strlcat(changed, "tz ", sizeof(changed));
    }
    if (cJSON_IsArray(v = cJSON_GetObjectItem(j, "favorites"))) {
        const char *ids[KFB_FAV_MAX];
        int n = 0;
        const cJSON *it;
        cJSON_ArrayForEach(it, v)
        {
            if (cJSON_IsString(it) && n < KFB_FAV_MAX) {
                ids[n++] = it->valuestring;
            }
        }
        kfb_fav_set_list(ids, n);
        strlcat(changed, "favorites ", sizeof(changed));
    }
    kfb_display_unlock();

    if (cJSON_IsNumber(v = cJSON_GetObjectItem(j, "city")) && v->valueint >= 0 && v->valueint < kfb_city_count()) {
        kfb_loc_t loc;
        kfb_city_loc(v->valueint, &loc);
        kfb_weather_set_location(&loc);
        refresh_wx = true;
        strlcat(changed, "location ", sizeof(changed));
    } else if (cJSON_IsTrue(cJSON_GetObjectItem(j, "location_ip"))) {
        kfb_weather_request_ip_location();
        strlcat(changed, "location(ip) ", sizeof(changed));
    }
    if (cJSON_IsArray(v = cJSON_GetObjectItem(j, "news"))) {
        int i = 0;
        char bad[24] = "";
        const cJSON *it;
        cJSON_ArrayForEach(it, v)
        {
            if (i >= KFB_NEWS_SOURCES) {
                break;
            }
            const cJSON *nm = cJSON_GetObjectItem(it, "name"), *url = cJSON_GetObjectItem(it, "url");
            if (cJSON_IsString(url) && url->valuestring[0] && cJSON_IsString(nm)) {
                if (kfb_news_set_source(i, nm->valuestring, url->valuestring) != ESP_OK) {
                    char n[4] = {(char)('1' + i), ' ', '\0', '\0'};
                    strlcat(bad, n, sizeof(bad));   /* this row keeps its old value */
                }
            } else {
                kfb_news_set_source(i, "", NULL);
            }
            i++;
        }
        refresh_news = true;
        strlcat(changed, "news ", sizeof(changed));
        if (bad[0]) {
            cJSON_Delete(j);
            if (refresh_news) {
                kfb_news_request(KFB_FEED_REQ_FORCE);
            }
            log_req(req, "settings", "news source rejected");
            char msg[200];
            snprintf(msg, sizeof(msg),
                     tr() ? "Haber kaynağı %skaydedilmedi: adres https:// ile başlamalı, ad ile adres birlikte en fazla "
                            "190 karakter olmalı, adda | olmamalı."
                          : "News source %snot saved: the address must start with https://, name and address together "
                            "at most 190 characters, no | in the name.",
                     bad);
            return kfb_admin_send_err(req, 400, msg);
        }
    }
    if (cJSON_IsString(v = cJSON_GetObjectItem(j, "market_url"))) {
        if (!v->valuestring[0] || !strncmp(v->valuestring, "https://", 8)) {
            kfb_nvs_set_str("kfb_mk", "url", v->valuestring);
            refresh_mk = true;
            strlcat(changed, "market ", sizeof(changed));
        }
    }
    if (cJSON_IsArray(v = cJSON_GetObjectItem(j, "stocks"))) {
        char list[128] = "";
        const cJSON *it;
        cJSON_ArrayForEach(it, v)
        {
            if (cJSON_IsString(it) && strlen(it->valuestring) < 24) {   /* longer ones: rejected below */
                strlcat(list, it->valuestring, sizeof(list));
                strlcat(list, ",", sizeof(list));
            } else if (cJSON_IsString(it) && it->valuestring[0]) {
                strlcat(list, "?,", sizeof(list));
            }
        }
        char chk[KFB_ST_MAX][KFB_ST_SYM_LEN];
        int bad = 0;
        kfb_st_parse_list(list, chk, KFB_ST_MAX, &bad);   /* check first: nothing is saved on a typo */
        if (bad == 0) {
            kfb_stocks_set_symbols(list, NULL);
        } else {
            cJSON_Delete(j);
            log_req(req, "settings", "stocks rejected");
            return kfb_admin_send_err(req, 400, tr() ? "geçersiz hisse kodu (2-8 harf/rakam, ör. THYAO)"
                                                     : "invalid stock code (2-8 letters/digits, e.g. THYAO)");
        }
        strlcat(changed, "stocks ", sizeof(changed));
    }
    cJSON_Delete(j);
    (void)refresh_wx;   /* kfb_weather_set_location() refreshes by itself */
    if (refresh_news) {
        kfb_news_request(KFB_FEED_REQ_FORCE);
    }
    if (refresh_mk) {
        kfb_market_request(KFB_FEED_REQ_FORCE);
    }
    log_req(req, "settings", changed[0] ? changed : "nothing");
    return kfb_admin_send_json(req, "{\"ok\":true}");
}

/* ---------------- API keys: set here only, shown masked ---------------- */

typedef struct {
    const char *id, *label_tr, *label_en, *ns, *key, *base_key, *base_default;
} key_slot_t;

static const key_slot_t k_slots[] = {
    {"weather", "Hava durumu (Open-Meteo ücretli API)", "Weather (Open-Meteo customer API)", "kfb_wx", "apikey",
     "base", "https://api.open-meteo.com"},
    {"stocks", "Borsa (oanor.com, isteğe bağlı; yoksa anahtarsız kaynak)", "Stocks (oanor.com, optional; else the keyless source)",
     KFB_ST_NS, KFB_ST_KEY_API, KFB_ST_KEY_BASE, KFB_ST_BASE_DEFAULT},
};

static esp_err_t h_keys_get(httpd_req_t *req)
{
    kfb_admin_touch(req);
    cJSON *arr = cJSON_CreateArray();
    for (size_t i = 0; i < sizeof(k_slots) / sizeof(k_slots[0]); i++) {
        const key_slot_t *k = &k_slots[i];
        char key[96] = "", base[160] = "";
        kfb_nvs_get_str(k->ns, k->key, key, sizeof(key));
        kfb_nvs_get_str(k->ns, k->base_key, base, sizeof(base));
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "id", k->id);
        cJSON_AddStringToObject(o, "label", tr() ? k->label_tr : k->label_en);
        size_t n = strlen(key);
        char masked[16] = "";
        if (n) {
            snprintf(masked, sizeof(masked), "••••%s", n > 4 ? key + n - 4 : "");   /* last 4 only */
        }
        cJSON_AddBoolToObject(o, "set", n > 0);
        cJSON_AddStringToObject(o, "masked", masked);
        cJSON_AddStringToObject(o, "base", base[0] ? base : k->base_default);
        cJSON_AddItemToArray(arr, o);
        memset(key, 0, sizeof(key));
    }
    return send_cjson(req, arr);
}

static esp_err_t h_keys_post(httpd_req_t *req)
{
    kfb_admin_touch(req);
    cJSON *j = recv_json(req);
    const cJSON *id = cJSON_GetObjectItem(j, "id"), *key = cJSON_GetObjectItem(j, "key"),
                *base = cJSON_GetObjectItem(j, "base");
    const key_slot_t *slot = NULL;
    for (size_t i = 0; cJSON_IsString(id) && i < sizeof(k_slots) / sizeof(k_slots[0]); i++) {
        if (!strcmp(k_slots[i].id, id->valuestring)) {
            slot = &k_slots[i];
        }
    }
    const char *res = "unknown key slot";
    esp_err_t err = ESP_ERR_INVALID_ARG;
    if (slot) {
        err = ESP_OK;
        if (cJSON_IsString(key) && strlen(key->valuestring) < 96) {
            err = kfb_nvs_set_str(slot->ns, slot->key, key->valuestring);   /* "" removes it */
            res = key->valuestring[0] ? "key set" : "key removed";
            memset(key->valuestring, 0, strlen(key->valuestring));
        }
        if (err == ESP_OK && cJSON_IsString(base)) {
            if (base->valuestring[0] && strncmp(base->valuestring, "https://", 8)) {
                err = ESP_ERR_INVALID_ARG;
                res = "base URL must start with https://";
            } else {
                err = kfb_nvs_set_str(slot->ns, slot->base_key, base->valuestring);
                if (!cJSON_IsString(key)) {
                    res = "base URL set";
                }
            }
        }
    }
    cJSON_Delete(j);
    char what[48];
    snprintf(what, sizeof(what), "api key %s", slot ? slot->id : "?");
    log_req(req, what, err == ESP_OK ? res : "rejected");   /* never the key itself */
    if (err != ESP_OK) {
        return kfb_admin_send_err(req, 400, res);
    }
    if (!strcmp(slot->id, "weather")) {
        kfb_weather_request(KFB_WX_REQ_MANUAL);
    } else if (!strcmp(slot->id, "stocks")) {
        kfb_stocks_request(KFB_FEED_REQ_FORCE);
    }
    return kfb_admin_send_json(req, "{\"ok\":true}");
}

/* ---------------- Wi-Fi ---------------- */

static esp_err_t h_wifi_scan(httpd_req_t *req)
{
    kfb_admin_touch(req);
    kfb_ap_t *aps = calloc(24, sizeof(kfb_ap_t));
    if (!aps) {
        return httpd_resp_send_500(req);
    }
    int n = kfb_net_scan(aps, 24);
    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < n; i++) {
        if (!aps[i].ssid[0]) {
            continue;
        }
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "ssid", aps[i].ssid);
        cJSON_AddNumberToObject(o, "rssi", aps[i].rssi);
        cJSON_AddNumberToObject(o, "channel", aps[i].channel);
        cJSON_AddStringToObject(o, "auth", aps[i].auth);
        cJSON_AddItemToArray(arr, o);
    }
    free(aps);
    return send_cjson(req, arr);
}

static esp_err_t h_wifi_post(httpd_req_t *req)
{
    kfb_admin_touch(req);
    cJSON *j = recv_json(req);
    const cJSON *ssid = cJSON_GetObjectItem(j, "ssid"), *pass = cJSON_GetObjectItem(j, "pass");
    esp_err_t err = ESP_ERR_INVALID_ARG;
    if (cJSON_IsString(ssid) && ssid->valuestring[0] && strlen(ssid->valuestring) <= 32 && cJSON_IsString(pass)) {
        size_t pl = strlen(pass->valuestring);
        if (pl == 0 || (pl >= 8 && pl <= 64)) {
            err = kfb_admin_queue_wifi(ssid->valuestring, pass->valuestring);
        }
    }
    if (cJSON_IsString(pass)) {
        memset(pass->valuestring, 0, strlen(pass->valuestring));
    }
    cJSON_Delete(j);
    if (err != ESP_OK) {
        return kfb_admin_send_err(req, err == ESP_ERR_INVALID_STATE ? 409 : 400,
                                  err == ESP_ERR_INVALID_STATE ? "a change is already running"
                                                               : "network name or password invalid (8-64 characters)");
    }
    httpd_resp_set_status(req, "202 Accepted");
    return kfb_admin_send_json(req, "{\"ok\":true}");
}

static esp_err_t h_wifi_status(httpd_req_t *req)
{
    kfb_admin_touch(req);
    char st[12], ssid[33];
    uint8_t reason;
    kfb_admin_wifi_status(st, sizeof(st), ssid, sizeof(ssid), &reason);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "state", st);
    cJSON_AddStringToObject(j, "ssid", ssid);
    cJSON_AddStringToObject(j, "reason", kfb_net_reason_str(reason));
    char cur[33] = "";
    kfb_net_get_ssid(cur, sizeof(cur));
    cJSON_AddStringToObject(j, "saved", cur);
    return send_cjson(req, j);
}

/* ---------------- confirmation ---------------- */

static esp_err_t h_confirm_post(httpd_req_t *req)
{
    kfb_admin_touch(req);
    cJSON *j = recv_json(req);
    const cJSON *a = cJSON_GetObjectItem(j, "action");
    const char *what = NULL;
    const char *action = cJSON_IsString(a) ? a->valuestring : "";
    if (!strcmp(action, "restore")) {
        what = tr() ? "Yedeği geri yükle" : "Restore a backup";
    } else if (!strcmp(action, "ota")) {
        what = tr() ? "Yazılım güncellemesi" : "Firmware update";
    } else if (!strcmp(action, "factory")) {
        what = tr() ? "Fabrika ayarları" : "Factory reset";
    }
    char act[12];
    strlcpy(act, action, sizeof(act));
    cJSON_Delete(j);
    if (!what) {
        return kfb_admin_send_err(req, 400, "unknown action");
    }
    uint32_t id = kfb_admin_confirm_request(what, act);
    if (!id) {
        return kfb_admin_send_err(req, 409, "another confirmation is waiting on the device");
    }
    log_req(req, "confirm requested", act);
    char out[48];
    snprintf(out, sizeof(out), "{\"id\":%lu}", (unsigned long)id);
    return kfb_admin_send_json(req, out);
}

static esp_err_t h_confirm_get(httpd_req_t *req)
{
    kfb_admin_touch(req);
    uint32_t id = 0;
    kfb_admin_query_u32(req, "id", &id);
    char out[64];
    snprintf(out, sizeof(out), "{\"state\":\"%s\"}", kfb_admin_confirm_state_str(kfb_admin_confirm_state(id)));
    return kfb_admin_send_json(req, out);
}

/* ---------------- backup / restore ---------------- */

static int collect(kfb_backup_entry_t *e, int max)
{
    int n = 0;
    for (const kfb_backup_key_t *k = kfb_backup_keys(); k->ns && n < max; k++) {
        kfb_backup_entry_t *x = &e[n];
        memset(x, 0, sizeof(*x));
        strlcpy(x->ns, k->ns, sizeof(x->ns));
        strlcpy(x->key, k->key, sizeof(x->key));
        x->is_str = k->is_str;
        bool ok = k->is_str ? kfb_nvs_get_str(k->ns, k->key, x->str, sizeof(x->str)) == ESP_OK
                            : kfb_nvs_get_u32(k->ns, k->key, &x->u32) == ESP_OK;
        if (ok) {
            n++;
        }
    }
    return n;
}

static char *make_backup(void)
{
    kfb_backup_entry_t *e = calloc(32, sizeof(kfb_backup_entry_t));
    if (!e) {
        return NULL;
    }
    if (kfb_display_lock(500)) {
        kfb_pet_save();   /* current mood values into NVS first */
        kfb_display_unlock();
    }
    int n = collect(e, 32);
    kfb_backup_meta_t m = {.created = (int64_t)time(NULL)};
    strlcpy(m.firmware, esp_app_get_description()->version, sizeof(m.firmware));
    strlcpy(m.serial, kfb_serial(), sizeof(m.serial));
    char *txt = kfb_backup_build(e, n, &m);
    free(e);
    return txt;
}

static esp_err_t h_backup(httpd_req_t *req)
{
    kfb_admin_touch(req);
    char *txt = make_backup();
    if (!txt) {
        return httpd_resp_send_500(req);
    }
    char cd[96];
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    snprintf(cd, sizeof(cd), "attachment; filename=\"%s-%04d%02d%02d.json\"", kfb_serial(), t.tm_year + 1900,
             t.tm_mon + 1, t.tm_mday);
    httpd_resp_set_hdr(req, "Content-Disposition", cd);
    esp_err_t err = kfb_admin_send_json(req, txt);
    cJSON_free(txt);
    log_req(req, "backup download", "ok");
    return err;
}

static esp_err_t restore_common(httpd_req_t *req, bool apply)
{
    kfb_admin_touch(req);
    uint32_t token = 0;
    if (apply && (!kfb_admin_query_u32(req, "token", &token) || !kfb_admin_confirm_take(token, "restore"))) {
        return kfb_admin_send_err(req, 403, "not confirmed on the device");
    }
    char *buf = malloc(BODY_MAX);
    kfb_backup_entry_t *e = calloc(32, sizeof(kfb_backup_entry_t));
    if (!buf || !e) {
        free(buf);
        free(e);
        return httpd_resp_send_500(req);
    }
    int len = kfb_admin_recv_body(req, buf, BODY_MAX);
    int n = 0, skipped = 0;
    kfb_backup_meta_t m;
    kfb_backup_err_t be = len > 0 ? kfb_backup_parse(buf, (size_t)len, e, 32, &n, &skipped, &m) : KFB_BACKUP_E_JSON;
    free(buf);
    if (be != KFB_BACKUP_OK) {
        free(e);
        if (apply) {
            log_req(req, "restore", kfb_backup_err_str(be));
        }
        return kfb_admin_send_err(req, 400, kfb_backup_err_str(be));
    }
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "entries", n);
    cJSON_AddNumberToObject(j, "skipped", skipped);
    cJSON_AddStringToObject(j, "firmware", m.firmware);
    cJSON_AddStringToObject(j, "serial", m.serial);
    cJSON_AddNumberToObject(j, "created", (double)m.created);
    cJSON_AddBoolToObject(j, "other_device", strcmp(m.serial, kfb_serial()) != 0);
    if (apply) {
        kfb_admin_set_busy(true);
        kfb_admin_progress_show(tr() ? "Geri yükleniyor" : "Restoring", tr() ? "Ayarlar yazılıyor" : "Writing settings", -1);
        /* the current data first (spec 13.2), then the new values */
        char *prev = make_backup();
        if (prev) {
            kfb_fs_write_atomic(KFB_FS_BASE "/backup_prev.json", prev, strlen(prev));
            cJSON_free(prev);
        }
        int written = 0;
        for (int i = 0; i < n; i++) {
            esp_err_t err = e[i].is_str ? kfb_nvs_set_str(e[i].ns, e[i].key, e[i].str)
                                        : kfb_nvs_set_u32(e[i].ns, e[i].key, e[i].u32);
            written += err == ESP_OK;
        }
        cJSON_AddNumberToObject(j, "written", written);
        char res[64];
        snprintf(res, sizeof(res), "%d written, %d skipped; restarting", written, skipped);
        log_req(req, "restore", res);
        kfb_admin_progress_show(tr() ? "Geri yüklendi" : "Restored", tr() ? "Yeniden başlıyor…" : "Restarting…", 100);
        kfb_admin_restart_later(2500);   /* every setting is read again at boot */
    }
    free(e);
    return send_cjson(req, j);
}

static esp_err_t h_restore_check(httpd_req_t *req)
{
    return restore_common(req, false);
}

static esp_err_t h_restore(httpd_req_t *req)
{
    return restore_common(req, true);
}

/* ---------------- device ---------------- */

static esp_err_t h_factory(httpd_req_t *req)
{
    kfb_admin_touch(req);
    uint32_t token = 0;
    if (!kfb_admin_query_u32(req, "token", &token) || !kfb_admin_confirm_take(token, "factory")) {
        return kfb_admin_send_err(req, 403, "not confirmed on the device");
    }
    log_req(req, "factory reset", "restarting");
    kfb_admin_send_json(req, "{\"ok\":true}");
    kfb_admin_progress_show(tr() ? "Fabrika ayarları" : "Factory reset", tr() ? "Siliniyor…" : "Erasing…", -1);
    kfb_factory_reset();
    kfb_admin_restart_later(1500);
    return ESP_OK;
}

static esp_err_t h_restart(httpd_req_t *req)
{
    kfb_admin_touch(req);
    log_req(req, "restart", "ok");
    kfb_admin_restart_later(1500);
    return kfb_admin_send_json(req, "{\"ok\":true}");
}

static esp_err_t h_notifications(httpd_req_t *req)
{
    kfb_admin_touch(req);
    kfb_notify_record_t *r = calloc(KFB_NOTIFY_HISTORY, sizeof(kfb_notify_record_t));
    if (!r) {
        return httpd_resp_send_500(req);
    }
    int n = kfb_notify_history(r, KFB_NOTIFY_HISTORY);
    static const char *const lv[] = {"info", "warning", "critical"};
    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < n; i++) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "seq", r[i].seq);
        cJSON_AddNumberToObject(o, "time", (double)r[i].time);
        cJSON_AddStringToObject(o, "level", lv[r[i].level < 3 ? r[i].level : 0]);
        cJSON_AddStringToObject(o, "title", r[i].title);
        cJSON_AddStringToObject(o, "body", r[i].body);
        cJSON_AddItemToArray(arr, o);
    }
    free(r);
    return send_cjson(req, arr);
}

/* Long-run log and crash reports (phase 10): the files as they are. */
static esp_err_t send_csv_file(httpd_req_t *req, const char *path, const char *header, const char *name)
{
    char q[32], fmt[8] = "csv";
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK) {
        httpd_query_key_value(q, "format", fmt, sizeof(fmt));
    }
    bool dl = !strcmp(fmt, "download");
    httpd_resp_set_type(req, "text/csv");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if (dl) {
        char cd[80];
        snprintf(cd, sizeof(cd), "attachment; filename=\"%s\"", name);
        httpd_resp_set_hdr(req, "Content-Disposition", cd);
    }
    httpd_resp_send_chunk(req, header, HTTPD_RESP_USE_STRLEN);
    FILE *f = fopen(path, "r");
    char line[256];
    while (f && fgets(line, sizeof(line), f)) {
        if (httpd_resp_send_chunk(req, line, HTTPD_RESP_USE_STRLEN) != ESP_OK) {
            break;
        }
    }
    if (f) {
        fclose(f);
    }
    return httpd_resp_send_chunk(req, NULL, 0);
}

static esp_err_t h_longrun(httpd_req_t *req)
{
    kfb_admin_touch(req);
    return send_csv_file(req, KFB_SOAK_LOG,
                         "time,uptime,boot,int_free,int_min,int_largest,psram_free,fs_used,feed_ok,feed_fail,abnormal,event,bat_mv,bat_pct,usb\n",
                         "kanguru-health.csv");
}

static esp_err_t h_crashes(httpd_req_t *req)
{
    kfb_admin_touch(req);
    return send_csv_file(req, KFB_SOAK_CRASHES, "time,boot,task,pc,cause,vaddr,elf_sha,same_build,backtrace\n",
                         "kanguru-crashes.csv");
}

static esp_err_t h_history(httpd_req_t *req)
{
    kfb_admin_touch(req);
    char q[32], fmt[8] = "json";
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK) {
        httpd_query_key_value(q, "format", fmt, sizeof(fmt));
    }
    return kfb_admin_log_send(req, !strcmp(fmt, "csv"));
}

/* 240x240 BMP of the current screen (spec 14.10), on request only. */
static esp_err_t h_screenshot(httpd_req_t *req)
{
    kfb_admin_touch(req);
#if LV_USE_SNAPSHOT
    if (kfb_display_is_sleeping()) {
        return kfb_admin_send_err(req, 409, "the screen is off: touch the device first");
    }
    if (!kfb_display_lock(1000)) {
        return kfb_admin_send_err(req, 409, "device busy");
    }
    lv_draw_buf_t *snap = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB888);
    kfb_display_unlock();
    if (!snap) {
        return httpd_resp_send_500(req);
    }
    int w = snap->header.w, h = snap->header.h;
    int row = (w * 3 + 3) & ~3;
    uint8_t hdr[54] = {'B', 'M'};
    uint32_t file = 54 + (uint32_t)(row * h);
    uint32_t vals[] = {file, 0, 54, 40, (uint32_t)w, (uint32_t)h};
    memcpy(hdr + 2, &vals[0], 4);
    memcpy(hdr + 10, &vals[2], 4);
    memcpy(hdr + 14, &vals[3], 4);
    memcpy(hdr + 18, &vals[4], 4);
    memcpy(hdr + 22, &vals[5], 4);
    hdr[26] = 1;
    hdr[28] = 24;
    httpd_resp_set_type(req, "image/bmp");
    httpd_resp_set_hdr(req, "Content-Disposition", "inline; filename=\"kanguru-screen.bmp\"");
    esp_err_t err = httpd_resp_send_chunk(req, (const char *)hdr, sizeof(hdr));
    uint8_t *line = malloc((size_t)row);
    for (int y = h - 1; y >= 0 && err == ESP_OK && line; y--) {   /* BMP rows go bottom-up, BGR */
        const uint8_t *src = snap->data + (size_t)y * snap->header.stride;
        memset(line, 0, (size_t)row);
        memcpy(line, src, (size_t)w * 3);
        err = httpd_resp_send_chunk(req, (const char *)line, row);
    }
    free(line);
    lv_draw_buf_destroy(snap);
    httpd_resp_send_chunk(req, NULL, 0);
    log_req(req, "screenshot", "ok");
    return err;
#else
    return kfb_admin_send_err(req, 400, "screenshots need CONFIG_LV_USE_SNAPSHOT=y (see docs/admin-panel.md)");
#endif
}

void kfb_admin_register_api(httpd_handle_t h)
{
    const httpd_uri_t uris[] = {
        {.uri = "/api/info", .method = HTTP_GET, .handler = h_info},
        {.uri = "/api/health", .method = HTTP_GET, .handler = h_health},
        {.uri = "/api/perf", .method = HTTP_GET, .handler = h_perf},
        {.uri = "/api/settings", .method = HTTP_GET, .handler = h_settings_get},
        {.uri = "/api/settings", .method = HTTP_POST, .handler = h_settings_post},
        {.uri = "/api/keys", .method = HTTP_GET, .handler = h_keys_get},
        {.uri = "/api/keys", .method = HTTP_POST, .handler = h_keys_post},
        {.uri = "/api/wifi/scan", .method = HTTP_GET, .handler = h_wifi_scan},
        {.uri = "/api/wifi/status", .method = HTTP_GET, .handler = h_wifi_status},
        {.uri = "/api/wifi", .method = HTTP_POST, .handler = h_wifi_post},
        {.uri = "/api/confirm", .method = HTTP_POST, .handler = h_confirm_post},
        {.uri = "/api/confirm", .method = HTTP_GET, .handler = h_confirm_get},
        {.uri = "/api/backup", .method = HTTP_GET, .handler = h_backup},
        {.uri = "/api/restore/check", .method = HTTP_POST, .handler = h_restore_check},
        {.uri = "/api/restore", .method = HTTP_POST, .handler = h_restore},
        {.uri = "/api/ota", .method = HTTP_POST, .handler = kfb_admin_h_ota},
        {.uri = "/api/factory", .method = HTTP_POST, .handler = h_factory},
        {.uri = "/api/restart", .method = HTTP_POST, .handler = h_restart},
        {.uri = "/api/notifications", .method = HTTP_GET, .handler = h_notifications},
        {.uri = "/api/history", .method = HTTP_GET, .handler = h_history},
        {.uri = "/api/screenshot.bmp", .method = HTTP_GET, .handler = h_screenshot},
        {.uri = "/api/longrun", .method = HTTP_GET, .handler = h_longrun},
        {.uri = "/api/crashes", .method = HTTP_GET, .handler = h_crashes},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(h, &uris[i]);
    }
}
