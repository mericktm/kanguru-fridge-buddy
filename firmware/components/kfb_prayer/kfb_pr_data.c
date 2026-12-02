#include "kfb_pr_data.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"

int kfb_pr_parse_hhmm(const char *s)
{
    if (!s || !isdigit((unsigned char)s[0]) || !isdigit((unsigned char)s[1]) || s[2] != ':' ||
        !isdigit((unsigned char)s[3]) || !isdigit((unsigned char)s[4])) {
        return -1;
    }
    int h = (s[0] - '0') * 10 + (s[1] - '0');
    int m = (s[3] - '0') * 10 + (s[4] - '0');
    if (h > 23 || m > 59) {
        return -1;
    }
    return h * 60 + m;
}

static int str_int(const cJSON *o, const char *name)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, name);
    if (cJSON_IsString(v)) {
        return atoi(v->valuestring);
    }
    if (cJSON_IsNumber(v)) {
        return v->valueint;
    }
    return 0;
}

int kfb_pr_parse_month(const char *json, size_t len, kfb_prayer_t *out)
{
    static const char *const keys[KFB_PR_COUNT] = {"Fajr", "Sunrise", "Dhuhr", "Asr", "Maghrib", "Isha"};
    cJSON *root = cJSON_ParseWithLength(json, len);
    const cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "data");
    int added = 0;
    const cJSON *day;
    cJSON_ArrayForEach(day, data)
    {
        if (out->n >= KFB_PR_DAYS) {
            break;
        }
        const cJSON *t = cJSON_GetObjectItemCaseSensitive(day, "timings");
        const cJSON *date = cJSON_GetObjectItemCaseSensitive(day, "date");
        const cJSON *g = cJSON_GetObjectItemCaseSensitive(date, "gregorian");
        const cJSON *h = cJSON_GetObjectItemCaseSensitive(date, "hijri");
        kfb_pr_day_t d = {0};
        bool ok = cJSON_IsObject(t) && cJSON_IsObject(g);
        for (int i = 0; ok && i < KFB_PR_COUNT; i++) {
            const cJSON *v = cJSON_GetObjectItemCaseSensitive(t, keys[i]);
            int m = cJSON_IsString(v) ? kfb_pr_parse_hhmm(v->valuestring) : -1;
            ok = m >= 0;
            d.min[i] = (uint16_t)(m < 0 ? 0 : m);
        }
        if (!ok) {
            continue;
        }
        d.day = (uint8_t)str_int(g, "day");
        d.year = (uint16_t)str_int(g, "year");
        d.month = (uint8_t)str_int(cJSON_GetObjectItemCaseSensitive(g, "month"), "number");
        if (d.year < 2000 || d.month < 1 || d.month > 12 || d.day < 1 || d.day > 31) {
            continue;
        }
        if (cJSON_IsObject(h)) {
            d.hijri_day = (uint8_t)str_int(h, "day");
            d.hijri_year = (uint16_t)str_int(h, "year");
            d.hijri_month = (uint8_t)str_int(cJSON_GetObjectItemCaseSensitive(h, "month"), "number");
            if (d.hijri_month < 1 || d.hijri_month > 12) {
                d.hijri_month = 0;
            }
        }
        if (kfb_pr_find(out, d.year, d.month, d.day)) {
            continue;   /* already have it */
        }
        out->d[out->n++] = d;
        added++;
    }
    cJSON_Delete(root);
    return added;
}

const kfb_pr_day_t *kfb_pr_find(const kfb_prayer_t *p, int year, int month, int day)
{
    for (int i = 0; i < p->n; i++) {
        if (p->d[i].year == year && p->d[i].month == month && p->d[i].day == day) {
            return &p->d[i];
        }
    }
    return NULL;
}

int kfb_pr_next(const kfb_pr_day_t *today, const kfb_pr_day_t *tomorrow, int minute_of_day, bool *is_tomorrow)
{
    *is_tomorrow = false;
    if (today) {
        for (int i = 0; i < KFB_PR_COUNT; i++) {
            if (today->min[i] > minute_of_day) {
                return i;
            }
        }
    }
    if (tomorrow) {
        *is_tomorrow = true;
        return KFB_PR_IMSAK;
    }
    return -1;
}

const char *kfb_pr_name(kfb_pr_time_t t, bool turkish)
{
    static const char *const tr[KFB_PR_COUNT] = {"İmsak", "Güneş", "Öğle", "İkindi", "Akşam", "Yatsı"};
    static const char *const en[KFB_PR_COUNT] = {"Fajr", "Sunrise", "Dhuhr", "Asr", "Maghrib", "Isha"};
    return t < KFB_PR_COUNT ? (turkish ? tr[t] : en[t]) : "";
}

const char *kfb_pr_hijri_month(int month, bool turkish)
{
    static const char *const tr[12] = {"Muharrem", "Safer",   "Rebiülevvel", "Rebiülahir", "Cemaziyelevvel", "Cemaziyelahir",
                                       "Recep",    "Şaban",   "Ramazan",     "Şevval",     "Zilkade",        "Zilhicce"};
    static const char *const en[12] = {"Muharram", "Safar",   "Rabi al-Awwal", "Rabi al-Thani", "Jumada al-Ula", "Jumada al-Akhirah",
                                       "Rajab",    "Shaban",  "Ramadan",       "Shawwal",       "Dhu al-Qadah",  "Dhu al-Hijjah"};
    if (month < 1 || month > 12) {
        return "";
    }
    return turkish ? tr[month - 1] : en[month - 1];
}
