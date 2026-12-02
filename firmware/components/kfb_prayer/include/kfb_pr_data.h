#pragma once

/* Prayer times (ezan vakitleri): data model and parsing. Pure C + cJSON,
 * host tested.
 *
 * Source: AlAdhan monthly calendar, method 13 (Diyanet İşleri Başkanlığı),
 * for the weather location (lat/lon). No key. AlAdhan computes the times
 * with Diyanet's parameters; small differences from the official Diyanet
 * table are possible. İmsak is the Fajr time (Diyanet's imsak). */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    KFB_PR_IMSAK = 0,
    KFB_PR_SUN,
    KFB_PR_DHUHR,
    KFB_PR_ASR,
    KFB_PR_MAGHRIB,
    KFB_PR_ISHA,
    KFB_PR_COUNT,
} kfb_pr_time_t;

typedef struct {
    uint16_t year;
    uint8_t month, day;
    uint16_t min[KFB_PR_COUNT];   /* minutes after local midnight */
    uint16_t hijri_year;
    uint8_t hijri_month, hijri_day;   /* 0 = unknown */
} kfb_pr_day_t;

#define KFB_PR_DAYS 62   /* this month and the next */

typedef struct {
    kfb_pr_day_t d[KFB_PR_DAYS];
    uint8_t n;
    float lat, lon;              /* the place the times are for */
    char place[32];
    int64_t fetched_at;
} kfb_prayer_t;

/* "05:59 (+03)" -> 359. -1 if not a time. */
int kfb_pr_parse_hhmm(const char *s);
/* AlAdhan /v1/calendar JSON: appends the days to out (up to KFB_PR_DAYS).
 * Returns how many were added. */
int kfb_pr_parse_month(const char *json, size_t len, kfb_prayer_t *out);
/* The stored day for a date, or NULL. */
const kfb_pr_day_t *kfb_pr_find(const kfb_prayer_t *p, int year, int month, int day);
/* The next time after minute_of_day today (or the first of tomorrow:
 * *tomorrow = true). -1 if neither day is known. */
int kfb_pr_next(const kfb_pr_day_t *today, const kfb_pr_day_t *tomorrow, int minute_of_day, bool *is_tomorrow);

const char *kfb_pr_name(kfb_pr_time_t t, bool turkish);
const char *kfb_pr_hijri_month(int month, bool turkish);   /* 1..12 */

#ifdef __cplusplus
}
#endif
