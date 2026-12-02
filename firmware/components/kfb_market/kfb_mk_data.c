#include "kfb_mk_data.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "kfb_tz.h"

typedef struct {
    const char *keys[4];
    const char *tr, *en;
} item_def_t;

static const item_def_t k_items[KFB_MK_COUNT] = {
    [KFB_MK_GRAM] = {{"GRA", "gram-altin", "GRAMALTIN", "gram_altin"}, "Gram", "Gram"},
    [KFB_MK_QUARTER] = {{"CEYREKALTIN", "ceyrek-altin", "ceyrek_altin", NULL}, "Çeyrek", "Quarter"},
    [KFB_MK_HALF] = {{"YARIMALTIN", "yarim-altin", "yarim_altin", NULL}, "Yarım", "Half"},
    [KFB_MK_REPUBLIC] = {{"CUMHURIYETALTINI", "cumhuriyet-altini", "cumhuriyet_altini", NULL}, "Cumhuriyet",
                         "Republic"},
    [KFB_MK_USD] = {{"USD", "usd", NULL, NULL}, "USD/TRY", "USD/TRY"},
    [KFB_MK_EUR] = {{"EUR", "eur", NULL, NULL}, "EUR/TRY", "EUR/TRY"},
    [KFB_MK_GBP] = {{"GBP", "gbp", NULL, NULL}, "GBP/TRY", "GBP/TRY"},
};

const char *kfb_mk_name(kfb_mk_item_t item, bool turkish)
{
    if (item >= KFB_MK_COUNT) {
        return "";
    }
    return turkish ? k_items[item].tr : k_items[item].en;
}

bool kfb_mk_parse_number(const char *s, double *out)
{
    char buf[40];
    size_t n = 0;
    bool comma = strchr(s, ',') != NULL;
    for (const char *p = s; *p && n < sizeof(buf) - 1; p++) {
        if (isdigit((unsigned char)*p) || *p == '-') {
            buf[n++] = *p;
        } else if (*p == ',') {
            buf[n++] = '.';            /* Turkish decimal comma */
        } else if (*p == '.' && !comma) {
            buf[n++] = '.';            /* no comma: the dot is the decimal point */
        }                              /* with a comma, dots group thousands: skip */
    }
    buf[n] = '\0';
    if (n == 0) {
        return false;
    }
    char *end;
    double v = strtod(buf, &end);
    if (end == buf) {
        return false;
    }
    *out = v;
    return true;
}

int64_t kfb_mk_parse_time(const char *s)
{
    int y, mo, d, h, mi, sec = 0;
    if (sscanf(s, "%d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &sec) < 5 &&
        sscanf(s, "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &sec) < 5) {
        return 0;
    }
    if (y < 2000 || mo < 1 || mo > 12 || d < 1 || d > 31) {
        return 0;
    }
    int64_t local = (int64_t)kfb_days_from_civil(y, mo, d) * 86400 + h * 3600 + mi * 60 + sec;
    return local - 3 * 3600;   /* Europe/Istanbul, UTC+3 all year */
}

static const cJSON *field(const cJSON *obj, const char *a, const char *b, const char *c)
{
    const char *names[3] = {a, b, c};
    for (int i = 0; i < 3; i++) {
        if (names[i]) {
            const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, names[i]);
            if (v) {
                return v;
            }
        }
    }
    return NULL;
}

static bool value(const cJSON *v, double *out)
{
    if (cJSON_IsNumber(v)) {
        *out = v->valuedouble;
        return true;
    }
    if (cJSON_IsString(v)) {
        return kfb_mk_parse_number(v->valuestring, out);
    }
    return false;
}

bool kfb_mk_parse(const char *json, size_t len, kfb_market_t *out)
{
    cJSON *root = cJSON_ParseWithLength(json, len);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return false;
    }
    const cJSON *rates = cJSON_GetObjectItemCaseSensitive(root, "Rates");
    const cJSON *base = cJSON_IsObject(rates) ? rates : root;

    memset(out, 0, sizeof(*out));
    int found = 0;
    for (int i = 0; i < KFB_MK_COUNT; i++) {
        const cJSON *it = NULL;
        for (int k = 0; k < 4 && !it && k_items[i].keys[k]; k++) {
            it = cJSON_GetObjectItemCaseSensitive(base, k_items[i].keys[k]);
        }
        if (!cJSON_IsObject(it)) {
            continue;
        }
        double buy, sell, ch = 0;
        if (!value(field(it, "Buying", "Alış", "alis"), &buy) || !value(field(it, "Selling", "Satış", "satis"), &sell) ||
            buy <= 0 || sell <= 0) {
            continue;
        }
        value(field(it, "Change", "Değişim", "degisim"), &ch);
        out->p[i] = (kfb_mk_price_t){.ok = true, .buy = buy, .sell = sell, .change_pct = (float)ch};
        found++;
    }
    const cJSON *t = field(root, "Update_Date", "Güncelleme Tarihi", NULL);
    if (!t) {
        const cJSON *meta = cJSON_GetObjectItemCaseSensitive(root, "Meta_Data");
        t = meta ? field(meta, "Update_Date", "Current_Date", NULL) : NULL;
    }
    if (cJSON_IsString(t)) {
        out->source_time = kfb_mk_parse_time(t->valuestring);
    }
    cJSON_Delete(root);
    return found > 0;
}

void kfb_mk_format(double v, int decimals, bool turkish, char *out, size_t cap)
{
    if (decimals < 0) {
        decimals = 0;
    }
    if (decimals > 2) {
        decimals = 2;
    }
    char raw[32];
    snprintf(raw, sizeof(raw), "%.*f", decimals, v < 0 ? -v : v);
    char *dot = strchr(raw, '.');
    size_t int_len = dot ? (size_t)(dot - raw) : strlen(raw);
    char group = turkish ? '.' : ',', point = turkish ? ',' : '.';
    size_t o = 0;
    if (v < 0 && o + 1 < cap) {
        out[o++] = '-';
    }
    for (size_t i = 0; i < int_len && o + 1 < cap; i++) {
        if (i > 0 && (int_len - i) % 3 == 0 && o + 1 < cap) {
            out[o++] = group;
        }
        out[o++] = raw[i];
    }
    if (dot) {
        if (o + 1 < cap) {
            out[o++] = point;
        }
        for (const char *p = dot + 1; *p && o + 1 < cap; p++) {
            out[o++] = *p;
        }
    }
    out[o < cap ? o : cap - 1] = '\0';
}
