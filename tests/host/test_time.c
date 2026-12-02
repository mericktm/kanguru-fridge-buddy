/* Host tests for kfb_time (world clock zones + special days).
 * Run: tests/host/run.sh */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "kfb_days.h"
#include "kfb_tz.h"

static int fails, checks;
#define CHECK(c, ...)                         \
    do {                                      \
        checks++;                             \
        if (!(c)) {                           \
            fails++;                          \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);              \
            printf("\n");                     \
        }                                     \
    } while (0)

typedef struct {
    int zone;
    long long utc;
    int off;
} tz_case_t;

static const tz_case_t tz_cases[] = {
#include "tz_expected.inc"
};

static void test_tz(void)
{
    for (size_t i = 0; i < sizeof(tz_cases) / sizeof(tz_cases[0]); i++) {
        const tz_case_t *c = &tz_cases[i];
        int got = kfb_tz_offset_min(kfb_tz_at(c->zone), (time_t)c->utc);
        CHECK(got == c->off, "zone %d at %lld: got %d want %d", c->zone, c->utc, got, c->off);
    }
    /* localtime agrees with gmtime + offset */
    struct tm t;
    kfb_tz_localtime(kfb_tz_at(KFB_TZ_NEW_YORK), 1793361600 /* 2026-10-30 12:00Z */, &t);
    CHECK(t.tm_hour == 8 && t.tm_mday == 30 && t.tm_mon == 9 && t.tm_isdst, "NY localtime %d:%d", t.tm_hour, t.tm_min);
    kfb_tz_localtime(kfb_tz_at(KFB_TZ_TOKYO), 1798750800 /* 2026-12-31 21:00Z */, &t);
    CHECK(t.tm_year == 127 && t.tm_mon == 0 && t.tm_mday == 1 && t.tm_hour == 6 && t.tm_wday == 5,
          "Tokyo new year %d-%d-%d %d wd%d", t.tm_year, t.tm_mon, t.tm_mday, t.tm_hour, t.tm_wday);
}

static void test_calendar_math(void)
{
    for (int32_t d = kfb_days_from_civil(1999, 1, 1); d < kfb_days_from_civil(2041, 1, 1); d++) {
        int y, m, md;
        kfb_civil_from_days(d, &y, &m, &md);
        CHECK(kfb_days_from_civil(y, m, md) == d, "roundtrip %d", (int)d);
        time_t tt = (time_t)d * 86400;
        struct tm g;
        gmtime_r(&tt, &g);
        CHECK(g.tm_year + 1900 == y && g.tm_mon + 1 == m && g.tm_mday == md && g.tm_wday == kfb_weekday(y, m, md),
              "civil %d", (int)d);
    }
    CHECK(kfb_days_in_month(2028, 2) == 29 && kfb_days_in_month(2026, 2) == 28 && kfb_days_in_month(2100, 2) == 28,
          "feb");
}

static int has(int y, int m, int d, kfb_day_id_t id, int n)
{
    kfb_day_t days[6];
    int c = kfb_days_on(y, m, d, days, 6);
    for (int i = 0; i < c; i++) {
        if (days[i].id == id && days[i].n == n) {
            return 1;
        }
    }
    return 0;
}

/* Weekdays as printed in the Diyanet lists (0 = Sunday). */
static void test_days(void)
{
    struct {
        int y, m, d, id, n, wd;
    } cases[] = {
        {2026, 3, 19, KFB_DAY_RAMADAN_EVE, 0, 4},     {2026, 3, 20, KFB_DAY_RAMADAN_FEAST, 1, 5},
        {2026, 3, 22, KFB_DAY_RAMADAN_FEAST, 3, 0},   {2026, 5, 26, KFB_DAY_SACRIFICE_EVE, 0, 2},
        {2026, 5, 30, KFB_DAY_SACRIFICE_FEAST, 4, 6}, {2026, 12, 10, KFB_DAY_REGAIB, 0, 4},
        {2027, 3, 8, KFB_DAY_RAMADAN_EVE, 0, 1},      {2027, 5, 19, KFB_DAY_SACRIFICE_FEAST, 4, 3},
        {2027, 1, 4, KFB_DAY_MIRAC, 0, 1},            {2027, 8, 13, KFB_DAY_MEVLID, 0, 5},
        {2028, 2, 25, KFB_DAY_RAMADAN_EVE, 0, 5},     {2028, 5, 4, KFB_DAY_SACRIFICE_EVE, 0, 4},
        {2028, 5, 8, KFB_DAY_SACRIFICE_FEAST, 4, 1},  {2029, 2, 13, KFB_DAY_RAMADAN_EVE, 0, 2},
        {2029, 4, 27, KFB_DAY_SACRIFICE_FEAST, 4, 5}, {2029, 12, 20, KFB_DAY_BERAT, 0, 4},
        {2030, 2, 3, KFB_DAY_RAMADAN_EVE, 0, 0},      {2030, 4, 16, KFB_DAY_SACRIFICE_FEAST, 4, 2},
        {2030, 12, 26, KFB_DAY_RAMADAN_START, 0, 4},  {2030, 11, 22, KFB_DAY_MIRAC, 0, 5},
        {2026, 5, 10, KFB_DAY_MOTHERS, 0, 0},         {2026, 6, 21, KFB_DAY_FATHERS, 0, 0},
        {2027, 5, 9, KFB_DAY_MOTHERS, 0, 0},          {2026, 10, 29, KFB_DAY_REPUBLIC, 0, 4},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        CHECK(has(cases[i].y, cases[i].m, cases[i].d, (kfb_day_id_t)cases[i].id, cases[i].n), "missing %d-%d-%d id %d",
              cases[i].y, cases[i].m, cases[i].d, cases[i].id);
        CHECK(kfb_weekday(cases[i].y, cases[i].m, cases[i].d) == cases[i].wd, "weekday %d-%d-%d", cases[i].y,
              cases[i].m, cases[i].d);
    }
    /* No fourth day of Ramazan Bayramı, ordinary day is ordinary. */
    CHECK(kfb_days_flags(2026, 3, 23) == 0, "23 Mar 2026");
    CHECK(kfb_days_flags(2026, 11, 20) == 0, "20 Nov 2026");
    CHECK(kfb_days_flags(2026, 3, 20) & KFB_DAYF_HOLIDAY, "bayram flag");
    CHECK(kfb_days_flags(2026, 3, 19) == KFB_DAYF_HALF, "arefe flag");
    CHECK(kfb_days_flags(2026, 8, 24) == KFB_DAYF_RELIGIOUS, "mevlid flag");
    /* Ordering: holiday before important (23 Nisan has only one). */
    kfb_day_t d[4];
    int n = kfb_days_on(2026, 12, 10, d, 4);
    CHECK(n == 2, "10 Dec 2026 has two entries (%d)", n);
    /* Next special day from 20 Nov 2026 is Öğretmenler Günü in 4 days. */
    int ahead = kfb_days_next(2026, 11, 20, 400, d);
    CHECK(ahead == 4 && d[0].id == KFB_DAY_TEACHERS, "next %d id %d", ahead, d[0].id);
    char name[64];
    kfb_day_t k = {.id = KFB_DAY_SACRIFICE_FEAST, .n = 2};
    kfb_day_name(&k, true, name, sizeof(name));
    CHECK(strcmp(name, "Kurban Bayramı 2. gün") == 0, "name '%s'", name);
    /* Table has no entries outside its years: no guessing. */
    CHECK(kfb_days_flags(2031, 1, 24) == 0 || kfb_days_flags(2031, 1, 24) == KFB_DAYF_IMPORTANT, "2031");
    CHECK(kfb_days_table_first_year() == 2026 && kfb_days_table_last_year() == 2030, "table years");
}

int main(void)
{
    test_tz();
    test_calendar_math();
    test_days();
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
