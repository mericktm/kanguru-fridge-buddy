#include "kfb_tz.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

/* Current rules of the IANA zones (tzdata 2025):
 *   Europe/Istanbul   <+03>-3                      (no DST since 2016)
 *   Europe/London     GMT0BST,M3.5.0/1,M10.5.0
 *   America/New_York  EST5EDT,M3.2.0,M11.1.0
 *   Asia/Tokyo        JST-9
 *   Asia/Dubai        <+04>-4
 * If a country changes its rules, update this table (OTA). */
static const kfb_tz_t s_zones[KFB_TZ_COUNT] = {
    [KFB_TZ_ISTANBUL] = {"Europe/Istanbul", "İstanbul", "Istanbul", 180, 0, {0}, {0}},
    [KFB_TZ_LONDON] = {"Europe/London", "Londra", "London", 0, 60, {3, 5, 0, 60}, {10, 5, 0, 120}},
    [KFB_TZ_NEW_YORK] = {"America/New_York", "New York", "New York", -300, -240, {3, 2, 0, 120}, {11, 1, 0, 120}},
    [KFB_TZ_TOKYO] = {"Asia/Tokyo", "Tokyo", "Tokyo", 540, 0, {0}, {0}},
    [KFB_TZ_DUBAI] = {"Asia/Dubai", "Dubai", "Dubai", 240, 0, {0}, {0}},
};

const kfb_tz_t *kfb_tz_at(int index)
{
    return (index >= 0 && index < KFB_TZ_COUNT) ? &s_zones[index] : NULL;
}

/* Howard Hinnant's days_from_civil / civil_from_days. */
int32_t kfb_days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153u * (unsigned)(m + (m > 2 ? -3 : 9)) + 2u) / 5u + (unsigned)d - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097 + (int32_t)doe - 719468;
}

void kfb_civil_from_days(int32_t z, int *year, int *month, int *mday)
{
    z += 719468;
    const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    const int y = (int)yoe + era * 400;
    const unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    const unsigned mp = (5u * doy + 2u) / 153u;
    const unsigned d = doy - (153u * mp + 2u) / 5u + 1u;
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;
    *year = y + (m <= 2);
    *month = (int)m;
    *mday = (int)d;
}

int kfb_weekday(int year, int month, int mday)
{
    int32_t z = kfb_days_from_civil(year, month, mday);
    return (int)(((z % 7) + 7 + 4) % 7); /* 1970-01-01 was a Thursday */
}

int kfb_days_in_month(int year, int month)
{
    static const uint8_t dim[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2) {
        int leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
        return 28 + leap;
    }
    return dim[month - 1];
}

/* Day number of the w-th weekday d of the month (w = 5: last one). */
static int32_t rule_day(int year, const kfb_tz_rule_t *r)
{
    int first_wd = kfb_weekday(year, r->month, 1);
    int mday = 1 + (r->wday - first_wd + 7) % 7 + (r->week - 1) * 7;
    int dim = kfb_days_in_month(year, r->month);
    while (mday > dim) {
        mday -= 7;
    }
    return kfb_days_from_civil(year, r->month, mday);
}

static int utc_year(time_t utc)
{
    int y, m, d;
    int64_t days = (int64_t)utc / 86400;
    if ((int64_t)utc % 86400 < 0) {
        days--;
    }
    kfb_civil_from_days((int32_t)days, &y, &m, &d);
    return y;
}

int kfb_tz_offset_min(const kfb_tz_t *tz, time_t utc)
{
    if (!tz) {
        return 0;
    }
    if (tz->dst_min == 0) {
        return tz->std_min;
    }
    /* Northern hemisphere: DST between start and end of the same year. The
     * transitions are far from new year, so the UTC year is the local year. */
    int year = utc_year(utc);
    int64_t start = (int64_t)rule_day(year, &tz->start) * 86400 + tz->start.minute * 60 - tz->std_min * 60;
    int64_t end = (int64_t)rule_day(year, &tz->end) * 86400 + tz->end.minute * 60 - tz->dst_min * 60;
    int64_t t = (int64_t)utc;
    return (t >= start && t < end) ? tz->dst_min : tz->std_min;
}

int kfb_tz_localtime(const kfb_tz_t *tz, time_t utc, struct tm *out)
{
    int off = kfb_tz_offset_min(tz, utc);
    int64_t local = (int64_t)utc + off * 60;
    int64_t days = local / 86400;
    int64_t secs = local % 86400;
    if (secs < 0) {
        secs += 86400;
        days--;
    }
    int y, m, d;
    kfb_civil_from_days((int32_t)days, &y, &m, &d);
    out->tm_year = y - 1900;
    out->tm_mon = m - 1;
    out->tm_mday = d;
    out->tm_hour = (int)(secs / 3600);
    out->tm_min = (int)(secs / 60 % 60);
    out->tm_sec = (int)(secs % 60);
    out->tm_wday = kfb_weekday(y, m, d);
    out->tm_yday = (int)(days - kfb_days_from_civil(y, 1, 1));
    out->tm_isdst = tz && tz->dst_min != 0 && off == tz->dst_min;
    return off;
}

/* "<+03>" / "<-0330>" style abbreviation and the POSIX offset (west positive). */
static int put_name(char *o, size_t cap, int east_min)
{
    int a = abs(east_min);
    if (a % 60) {
        return snprintf(o, cap, "<%c%02d%02d>", east_min < 0 ? '-' : '+', a / 60, a % 60);
    }
    return snprintf(o, cap, "<%c%02d>", east_min < 0 ? '-' : '+', a / 60);
}

static int put_offset(char *o, size_t cap, int east_min)
{
    int west = -east_min, a = abs(west);
    if (a % 60) {
        return snprintf(o, cap, "%s%d:%02d", west < 0 ? "-" : "", a / 60, a % 60);
    }
    return snprintf(o, cap, "%s%d", west < 0 ? "-" : "", a / 60);
}

static int put_rule(char *o, size_t cap, const kfb_tz_rule_t *r)
{
    int n = snprintf(o, cap, ",M%d.%d.%d", r->month, r->week, r->wday);
    if (n < 0 || (size_t)n >= cap) {
        return n;
    }
    if (r->minute % 60) {
        return n + snprintf(o + n, cap - (size_t)n, "/%d:%02d", r->minute / 60, r->minute % 60);
    }
    return n + snprintf(o + n, cap - (size_t)n, "/%d", r->minute / 60);
}

int kfb_tz_posix(const kfb_tz_t *tz, char *out, size_t cap)
{
    if (!tz || cap < 8) {
        return -1;
    }
    size_t n = 0;
#define ADD(call)                                  \
    do {                                           \
        int k = (call);                            \
        if (k < 0 || n + (size_t)k >= cap) {       \
            return -1;                             \
        }                                          \
        n += (size_t)k;                            \
    } while (0)
    ADD(put_name(out + n, cap - n, tz->std_min));
    ADD(put_offset(out + n, cap - n, tz->std_min));
    if (tz->dst_min) {
        ADD(put_name(out + n, cap - n, tz->dst_min));
        if (tz->dst_min - tz->std_min != 60) {
            ADD(put_offset(out + n, cap - n, tz->dst_min));
        }
        ADD(put_rule(out + n, cap - n, &tz->start));
        ADD(put_rule(out + n, cap - n, &tz->end));
    }
#undef ADD
    return (int)n;
}
