#include "kfb_st_data.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "cJSON.h"
#include "kfb_tz.h"

bool kfb_st_normalize(const char *in, char *out, size_t cap)
{
    if (!in || cap < 2) {
        return false;
    }
    while (*in == ' ' || *in == '\t') {
        in++;
    }
    size_t n = 0;
    for (const char *p = in; *p && *p != ' ' && *p != '\t'; p++) {
        if (*p == '.') {
            break;   /* "THYAO.IS" */
        }
        if (!isalnum((unsigned char)*p) || n + 1 >= cap || n >= 8) {
            return false;
        }
        out[n++] = (char)toupper((unsigned char)*p);
    }
    out[n] = '\0';
    if (n < 2) {
        return false;
    }
    /* anything after the symbol must be ".IS" or spaces */
    const char *rest = in + n;
    if (*rest == '.') {
        if (toupper((unsigned char)rest[1]) != 'I' || toupper((unsigned char)rest[2]) != 'S') {
            return false;
        }
        rest += 3;
    }
    while (*rest == ' ' || *rest == '\t') {
        rest++;
    }
    return *rest == '\0';
}

int kfb_st_parse_list(const char *list, char out[][KFB_ST_SYM_LEN], int max, int *bad)
{
    int n = 0, b = 0;
    char item[32];
    const char *p = list ? list : "";
    while (*p) {
        size_t k = 0;
        while (*p && *p != ',' && *p != ';' && *p != '\n') {
            if (k + 1 < sizeof(item)) {
                item[k++] = *p;
            }
            p++;
        }
        item[k] = '\0';
        if (*p) {
            p++;
        }
        char sym[KFB_ST_SYM_LEN];
        bool blank = true;
        for (size_t i = 0; i < k; i++) {
            blank &= item[i] == ' ' || item[i] == '\t';
        }
        if (blank) {
            continue;
        }
        if (!kfb_st_normalize(item, sym, sizeof(sym))) {
            b++;
            continue;
        }
        bool dup = false;
        for (int i = 0; i < n; i++) {
            dup |= !strcmp(out[i], sym);
        }
        if (!dup && n < max) {
            strcpy(out[n++], sym);
        }
    }
    if (bad) {
        *bad = b;
    }
    return n;
}

void kfb_st_join(char syms[][KFB_ST_SYM_LEN], int n, char *out, size_t cap)
{
    out[0] = '\0';
    for (int i = 0; i < n; i++) {
        if (i) {
            strncat(out, ",", cap - strlen(out) - 1);
        }
        strncat(out, syms[i], cap - strlen(out) - 1);
    }
}

static double num(const cJSON *o, const char *name)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, name);
    return cJSON_IsNumber(v) ? v->valuedouble : NAN;
}

static void set_change(kfb_stock_t *out)
{
    out->change_pct = out->prev_close > 0 ? (float)((out->price - out->prev_close) / out->prev_close * 100.0) : 0.0f;
}

bool kfb_st_parse_yahoo(const char *json, size_t len, kfb_stock_t *out)
{
    cJSON *root = cJSON_ParseWithLength(json, len);
    bool ok = false;
    const cJSON *chart = cJSON_GetObjectItemCaseSensitive(root, "chart");
    const cJSON *res = cJSON_GetObjectItemCaseSensitive(chart, "result");
    const cJSON *r0 = cJSON_IsArray(res) ? cJSON_GetArrayItem(res, 0) : NULL;
    const cJSON *meta = cJSON_GetObjectItemCaseSensitive(r0, "meta");
    if (cJSON_IsObject(meta)) {
        double price = num(meta, "regularMarketPrice");
        double prev = num(meta, "chartPreviousClose");
        if (isnan(prev)) {
            prev = num(meta, "previousClose");
        }
        double t = num(meta, "regularMarketTime");
        if (!isnan(price) && price > 0) {
            out->price = price;
            out->prev_close = isnan(prev) ? 0 : prev;
            out->market_time = isnan(t) ? 0 : (int64_t)t;
            set_change(out);
            /* intraday closes; nulls (no trade in that bar) are skipped,
             * longer series are thinned evenly */
            out->n = 0;
            const cJSON *ind = cJSON_GetObjectItemCaseSensitive(r0, "indicators");
            const cJSON *q = cJSON_GetObjectItemCaseSensitive(ind, "quote");
            const cJSON *q0 = cJSON_IsArray(q) ? cJSON_GetArrayItem(q, 0) : NULL;
            const cJSON *cl = cJSON_GetObjectItemCaseSensitive(q0, "close");
            int total = cJSON_IsArray(cl) ? cJSON_GetArraySize(cl) : 0;
            float all[128];
            int valid = 0;
            for (int i = 0; i < total && valid < 128; i++) {
                const cJSON *v = cJSON_GetArrayItem(cl, i);
                if (cJSON_IsNumber(v)) {
                    all[valid++] = (float)v->valuedouble;
                }
            }
            if (valid <= KFB_ST_POINTS) {
                memcpy(out->pts, all, (size_t)valid * sizeof(float));
                out->n = (uint8_t)valid;
            } else {
                for (int j = 0; j < KFB_ST_POINTS; j++) {
                    out->pts[j] = all[(long)j * (valid - 1) / (KFB_ST_POINTS - 1)];
                }
                out->n = KFB_ST_POINTS;
            }
            ok = true;
        }
    }
    cJSON_Delete(root);
    out->ok = ok;
    return ok;
}

bool kfb_st_parse_oanor(const char *json, size_t len, kfb_stock_t *out)
{
    cJSON *root = cJSON_ParseWithLength(json, len);
    const cJSON *d = cJSON_GetObjectItemCaseSensitive(root, "data");
    bool ok = false;
    if (cJSON_IsObject(d)) {
        double price = num(d, "close");
        if (!isnan(price) && price > 0) {
            out->price = price;
            double pct = num(d, "change_percent");
            double chg = num(d, "change");
            out->prev_close = !isnan(chg) ? price - chg : 0;
            out->change_pct = !isnan(pct) ? (float)pct : 0.0f;
            out->market_time = 0;
            const cJSON *date = cJSON_GetObjectItemCaseSensitive(d, "date");
            int y, m, dd;
            if (cJSON_IsString(date) && sscanf(date->valuestring, "%d-%d-%d", &y, &m, &dd) == 3) {
                /* the closing time of that day: 18:00 Istanbul = 15:00 UTC */
                out->market_time = (int64_t)kfb_days_from_civil(y, m, dd) * 86400 + 15 * 3600;
            }
            out->n = 0;
            ok = true;
        }
    }
    cJSON_Delete(root);
    out->ok = ok;
    return ok;
}

bool kfb_st_market_open(int64_t utc, int margin_min)
{
    int64_t local = utc + 3 * 3600;
    int64_t days = local >= 0 ? local / 86400 : (local - 86399) / 86400;
    int wday = (int)((days + 4) % 7);   /* 1970-01-01 was a Thursday; 0 = Sunday */
    if (wday < 0) {
        wday += 7;
    }
    if (wday == 0 || wday == 6) {
        return false;
    }
    int min = (int)((local - days * 86400) / 60);
    return min >= 10 * 60 - margin_min && min < 18 * 60 + margin_min;
}
