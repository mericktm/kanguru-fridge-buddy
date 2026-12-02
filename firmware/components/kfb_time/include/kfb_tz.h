#pragma once

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* World clock time zones.
 *
 * The five cities of the V1 list, with the rules of their IANA zones written
 * as POSIX TZ rules (the same form the tz database compiles to for the
 * current rules). Conversion is done here instead of with setenv("TZ"),
 * which is global and would race with the device's own local time.
 *
 * POSIX semantics: DST starts at start.minute local *standard* time and ends
 * at end.minute local *daylight* time. All five zones are northern
 * hemisphere or without DST. Pure C, tested on the host
 * (tests/host/test_time.c) against Python's zoneinfo. */

typedef struct {
    uint8_t month;     /* 1..12 */
    uint8_t week;      /* 1..5, 5 = last */
    uint8_t wday;      /* 0 = Sunday */
    int16_t minute;    /* minutes after local midnight */
} kfb_tz_rule_t;

typedef struct {
    const char *iana;      /* "Europe/London" */
    const char *name_tr;
    const char *name_en;
    int16_t std_min;       /* UTC offset, minutes east */
    int16_t dst_min;       /* offset during DST; 0 = zone has no DST */
    kfb_tz_rule_t start;
    kfb_tz_rule_t end;
} kfb_tz_t;

enum {
    KFB_TZ_ISTANBUL = 0,
    KFB_TZ_LONDON,
    KFB_TZ_NEW_YORK,
    KFB_TZ_TOKYO,
    KFB_TZ_DUBAI,
    KFB_TZ_COUNT,
};

const kfb_tz_t *kfb_tz_at(int index);

/* UTC offset (minutes east) of tz at the instant utc. */
int kfb_tz_offset_min(const kfb_tz_t *tz, time_t utc);

/* Local broken-down time of utc in tz. Returns the offset used. */
int kfb_tz_localtime(const kfb_tz_t *tz, time_t utc, struct tm *out);

/* POSIX TZ string for setenv("TZ") (the device's own time zone), e.g.
 * "<+03>-3", "<+00>0<+01>,M3.5.0/1,M10.5.0/2". Returns the length or -1. */
int kfb_tz_posix(const kfb_tz_t *tz, char *out, size_t cap);

/* Device time zone (one of the list above), NVS kfb_cfg/tz; default
 * Istanbul. Applies setenv("TZ") + tzset(). (kfb_zone.c, needs NVS.) */
void kfb_zone_apply_saved(void);
int kfb_zone_get(void);
void kfb_zone_set(int index);

/* Calendar helpers shared with the holiday table. */
int32_t kfb_days_from_civil(int year, int month, int mday);   /* 1970-01-01 = 0 */
void kfb_civil_from_days(int32_t days, int *year, int *month, int *mday);
int kfb_weekday(int year, int month, int mday);               /* 0 = Sunday */
int kfb_days_in_month(int year, int month);

#ifdef __cplusplus
}
#endif
