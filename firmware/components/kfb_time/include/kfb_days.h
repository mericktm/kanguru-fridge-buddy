#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Special days for the calendar, all offline.
 *
 *  - Official holidays with a fixed date (Law 2429) and important days
 *    (Mother's Day, Teachers' Day, ...) are computed by rule, every year.
 *  - Religious days follow the lunar calendar, so they come from the
 *    Diyanet "Dini Günler" lists in a compact table: 4 bytes per entry,
 *    58 entries for 2026-2030 (232 bytes). Bayram arefe and the remaining
 *    bayram days are derived from the first day.
 *  - Outside the table's years religious days are simply not shown; nothing
 *    is guessed. */

typedef enum {
    /* official, by rule */
    KFB_DAY_NEW_YEAR = 0,
    KFB_DAY_SOVEREIGNTY,     /* 23 Nisan */
    KFB_DAY_LABOUR,          /* 1 Mayıs */
    KFB_DAY_YOUTH,           /* 19 Mayıs */
    KFB_DAY_DEMOCRACY,       /* 15 Temmuz */
    KFB_DAY_VICTORY,         /* 30 Ağustos */
    KFB_DAY_REPUBLIC_EVE,    /* 28 Ekim, half day */
    KFB_DAY_REPUBLIC,        /* 29 Ekim */
    /* official, from the table */
    KFB_DAY_RAMADAN_EVE,     /* Ramazan Bayramı arefesi, half day */
    KFB_DAY_RAMADAN_FEAST,   /* n = 1..3 */
    KFB_DAY_SACRIFICE_EVE,   /* Kurban Bayramı arefesi, half day */
    KFB_DAY_SACRIFICE_FEAST, /* n = 1..4 */
    /* religious days and nights, from the table */
    KFB_DAY_THREE_MONTHS,    /* Üç ayların başlangıcı */
    KFB_DAY_REGAIB,
    KFB_DAY_MIRAC,
    KFB_DAY_BERAT,
    KFB_DAY_RAMADAN_START,
    KFB_DAY_KADIR,
    KFB_DAY_HIJRI_NEW_YEAR,
    KFB_DAY_ASHURA,
    KFB_DAY_MEVLID,
    /* important days, by rule */
    KFB_DAY_WOMEN,           /* 8 Mart */
    KFB_DAY_CANAKKALE,       /* 18 Mart */
    KFB_DAY_MOTHERS,         /* second Sunday of May */
    KFB_DAY_FATHERS,         /* third Sunday of June */
    KFB_DAY_ATATURK,         /* 10 Kasım */
    KFB_DAY_TEACHERS,        /* 24 Kasım */
    KFB_DAY_COUNT,
} kfb_day_id_t;

/* Kinds, also used as calendar colours. */
#define KFB_DAYF_HOLIDAY    (1u << 0)   /* official holiday, full day */
#define KFB_DAYF_HALF       (1u << 1)   /* official, afternoon off (arefe, 28 Ekim) */
#define KFB_DAYF_RELIGIOUS  (1u << 2)   /* kandil, Ramazan start, Aşure... */
#define KFB_DAYF_IMPORTANT  (1u << 3)   /* commemorations, not a day off */

typedef struct {
    uint8_t id;        /* kfb_day_id_t */
    uint8_t n;         /* day number within a bayram, else 0 */
    uint8_t flags;     /* KFB_DAYF_* */
} kfb_day_t;

/* Special days on a date. Returns how many were written (<= max). */
int kfb_days_on(int year, int month, int mday, kfb_day_t *out, int max);

/* OR of the flags of every special day on the date (0 = ordinary day). */
uint8_t kfb_days_flags(int year, int month, int mday);

/* First special day on or after the date, within horizon days. Returns the
 * number of days ahead (0 = that day) or -1. *out gets the day. */
int kfb_days_next(int year, int month, int mday, int horizon, kfb_day_t *out);

/* "Ramazan Bayramı 2. gün" / "Eid al-Fitr, day 2" */
void kfb_day_name(const kfb_day_t *d, bool turkish, char *out, int cap);

/* Years the religious table covers. */
int kfb_days_table_first_year(void);
int kfb_days_table_last_year(void);

#ifdef __cplusplus
}
#endif
