/* Admin history (spec 14.12): /data/adminlog.csv, one line per operation:
 *   unix_time,ip,action,result
 * Never passwords or keys (the callers only pass names and results).
 * Older than 30 days is dropped when admin mode starts. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "kfb_admin_priv.h"
#include "kfb_storage.h"

#define PATH      KFB_FS_BASE "/adminlog.csv"
#define TMP       KFB_FS_BASE "/adminlog.tmp"
#define KEEP_S    (30LL * 24 * 3600)
#define MAX_BYTES (48 * 1024)

static SemaphoreHandle_t s_mutex;

static void lock(void)
{
    if (!s_mutex) {
        s_mutex = xSemaphoreCreateMutex();
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
}

static void unlock(void)
{
    xSemaphoreGive(s_mutex);
}

static void clean(char *dst, size_t cap, const char *src)
{
    size_t o = 0;
    for (; src && *src && o + 1 < cap; src++) {
        dst[o++] = (*src == ',' || *src == '\n' || *src == '\r') ? ' ' : *src;
    }
    dst[o] = '\0';
}

void kfb_admin_log(const char *ip, const char *action, const char *result)
{
    if (!kfb_fs_mounted()) {
        return;
    }
    char a[48], r[96], i[48];
    clean(i, sizeof(i), ip);
    clean(a, sizeof(a), action);
    clean(r, sizeof(r), result);
    lock();
    FILE *f = fopen(PATH, "a");
    if (f) {
        fprintf(f, "%lld,%s,%s,%s\n", (long long)time(NULL), i, a, r);
        fclose(f);
    }
    unlock();
}

void kfb_admin_log_prune(void)
{
    if (!kfb_fs_mounted()) {
        return;
    }
    lock();
    FILE *in = fopen(PATH, "r");
    if (!in) {
        unlock();
        return;
    }
    fseek(in, 0, SEEK_END);
    long size = ftell(in);
    fseek(in, 0, SEEK_SET);
    FILE *out = fopen(TMP, "w");
    if (!out) {
        fclose(in);
        unlock();
        return;
    }
    long long now = (long long)time(NULL);
    long skip_bytes = size > MAX_BYTES ? size - MAX_BYTES : 0;   /* size cap as well */
    char line[256];
    long pos = 0;
    while (fgets(line, sizeof(line), in)) {
        pos += (long)strlen(line);
        long long t = atoll(line);
        bool old = now > 1700000000 && t > 1700000000 && now - t > KEEP_S;
        if (pos > skip_bytes && !old) {
            fputs(line, out);
        }
    }
    fclose(in);
    fclose(out);
    rename(TMP, PATH);
    unlock();
}

esp_err_t kfb_admin_log_send(httpd_req_t *req, bool csv)
{
    lock();
    FILE *f = fopen(PATH, "r");
    if (csv) {
        httpd_resp_set_type(req, "text/csv");
        httpd_resp_set_hdr(req, "Content-Disposition", "attachment; filename=\"kanguru-admin-history.csv\"");
        httpd_resp_send_chunk(req, "time,ip,action,result\n", HTTPD_RESP_USE_STRLEN);
    } else {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_send_chunk(req, "[", 1);
    }
    char line[256];
    bool first = true;
    while (f && fgets(line, sizeof(line), f)) {
        if (csv) {
            httpd_resp_send_chunk(req, line, HTTPD_RESP_USE_STRLEN);
            continue;
        }
        line[strcspn(line, "\r\n")] = '\0';
        char *p[4] = {line, NULL, NULL, NULL};
        for (int k = 1; k < 4; k++) {
            p[k] = p[k - 1] ? strchr(p[k - 1], ',') : NULL;
            if (p[k]) {
                *p[k]++ = '\0';
            }
        }
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "time", (double)atoll(p[0]));
        cJSON_AddStringToObject(o, "ip", p[1] ? p[1] : "");
        cJSON_AddStringToObject(o, "action", p[2] ? p[2] : "");
        cJSON_AddStringToObject(o, "result", p[3] ? p[3] : "");
        char *txt = cJSON_PrintUnformatted(o);
        cJSON_Delete(o);
        if (txt) {
            if (!first) {
                httpd_resp_send_chunk(req, ",", 1);
            }
            first = false;
            httpd_resp_send_chunk(req, txt, HTTPD_RESP_USE_STRLEN);
            cJSON_free(txt);
        }
    }
    if (f) {
        fclose(f);
    }
    unlock();
    if (!csv) {
        httpd_resp_send_chunk(req, "]", 1);
    }
    return httpd_resp_send_chunk(req, NULL, 0);
}
