#include "kfb_days.h"

#include <stdio.h>
#include "kfb_tz.h"

/* ---------------- religious days: Diyanet "Dini Günler" lists ----------------
 * Sources: vakithesaplama.diyanet.gov.tr (Dini Günler 2026-2030) and news
 * reports of the published 2026 / 2027 lists. One entry = year-2000, month,
 * day, day id. Kandils are listed on the evening they are observed.
 * RAMADAN_FEAST / SACRIFICE_FEAST hold the first day; the arefe (day before)
 * and the other days are derived. Update when Diyanet publishes 2031. */
typedef struct {
    uint8_t y, m, d, id;
} entry_t;

#define E(y, m, d, id) {(y) - 2000, m, d, KFB_DAY_##id}

static const entry_t s_table[] = {
    /* 2026 (Hicri 1447 / 1448) */
    E(2026, 1, 15, MIRAC), E(2026, 2, 2, BERAT), E(2026, 2, 19, RAMADAN_START),
    E(2026, 3, 16, KADIR), E(2026, 3, 20, RAMADAN_FEAST), E(2026, 5, 27, SACRIFICE_FEAST),
    E(2026, 6, 16, HIJRI_NEW_YEAR), E(2026, 6, 25, ASHURA), E(2026, 8, 24, MEVLID),
    E(2026, 12, 10, THREE_MONTHS), E(2026, 12, 10, REGAIB),
    /* 2027 (1448 / 1449) */
    E(2027, 1, 4, MIRAC), E(2027, 1, 22, BERAT), E(2027, 2, 8, RAMADAN_START),
    E(2027, 3, 5, KADIR), E(2027, 3, 9, RAMADAN_FEAST), E(2027, 5, 16, SACRIFICE_FEAST),
    E(2027, 6, 6, HIJRI_NEW_YEAR), E(2027, 6, 15, ASHURA), E(2027, 8, 13, MEVLID),
    E(2027, 11, 29, THREE_MONTHS), E(2027, 12, 2, REGAIB), E(2027, 12, 24, MIRAC),
    /* 2028 (1449 / 1450) */
    E(2028, 1, 11, BERAT), E(2028, 1, 28, RAMADAN_START), E(2028, 2, 22, KADIR),
    E(2028, 2, 26, RAMADAN_FEAST), E(2028, 5, 5, SACRIFICE_FEAST), E(2028, 5, 25, HIJRI_NEW_YEAR),
    E(2028, 6, 3, ASHURA), E(2028, 8, 2, MEVLID), E(2028, 11, 18, THREE_MONTHS),
    E(2028, 11, 23, REGAIB), E(2028, 12, 13, MIRAC), E(2028, 12, 30, BERAT),
    /* 2029 (1450 / 1451) */
    E(2029, 1, 16, RAMADAN_START), E(2029, 2, 10, KADIR), E(2029, 2, 14, RAMADAN_FEAST),
    E(2029, 4, 24, SACRIFICE_FEAST), E(2029, 5, 14, HIJRI_NEW_YEAR), E(2029, 5, 23, ASHURA),
    E(2029, 7, 23, MEVLID), E(2029, 11, 7, THREE_MONTHS), E(2029, 11, 8, REGAIB),
    E(2029, 12, 2, MIRAC), E(2029, 12, 20, BERAT),
    /* 2030 (1451 / 1452): Ramazan starts twice */
    E(2030, 1, 5, RAMADAN_START), E(2030, 1, 30, KADIR), E(2030, 2, 4, RAMADAN_FEAST),
    E(2030, 4, 13, SACRIFICE_FEAST), E(2030, 5, 3, HIJRI_NEW_YEAR), E(2030, 5, 12, ASHURA),
    E(2030, 7, 12, MEVLID), E(2030, 10, 28, THREE_MONTHS), E(2030, 10, 31, REGAIB),
    E(2030, 11, 22, MIRAC), E(2030, 12, 9, BERAT), E(2030, 12, 26, RAMADAN_START),
};

#define TABLE_LEN ((int)(sizeof(s_table) / sizeof(s_table[0])))

int kfb_days_table_first_year(void)
{
    return 2000 + s_table[0].y;
}

int kfb_days_table_last_year(void)
{
    return 2000 + s_table[TABLE_LEN - 1].y;
}

/* ---------------- names ---------------- */

typedef struct {
    const char *tr, *en;
    uint8_t flags;
} meta_t;

static const meta_t s_meta[KFB_DAY_COUNT] = {
    [KFB_DAY_NEW_YEAR] = {"Yılbaşı", "New Year's Day", KFB_DAYF_HOLIDAY},
    [KFB_DAY_SOVEREIGNTY] = {"Ulusal Egemenlik ve Çocuk Bayramı", "National Sovereignty and Children's Day",
                             KFB_DAYF_HOLIDAY},
    [KFB_DAY_LABOUR] = {"Emek ve Dayanışma Günü", "Labour and Solidarity Day", KFB_DAYF_HOLIDAY},
    [KFB_DAY_YOUTH] = {"Atatürk'ü Anma, Gençlik ve Spor Bayramı", "Youth and Sports Day", KFB_DAYF_HOLIDAY},
    [KFB_DAY_DEMOCRACY] = {"Demokrasi ve Milli Birlik Günü", "Democracy and National Unity Day", KFB_DAYF_HOLIDAY},
    [KFB_DAY_VICTORY] = {"Zafer Bayramı", "Victory Day", KFB_DAYF_HOLIDAY},
    [KFB_DAY_REPUBLIC_EVE] = {"Cumhuriyet Bayramı arifesi", "Republic Day eve", KFB_DAYF_HALF},
    [KFB_DAY_REPUBLIC] = {"Cumhuriyet Bayramı", "Republic Day", KFB_DAYF_HOLIDAY},
    [KFB_DAY_RAMADAN_EVE] = {"Ramazan Bayramı arefesi", "Eid al-Fitr eve", KFB_DAYF_HALF},
    [KFB_DAY_RAMADAN_FEAST] = {"Ramazan Bayramı", "Eid al-Fitr", KFB_DAYF_HOLIDAY},
    [KFB_DAY_SACRIFICE_EVE] = {"Kurban Bayramı arefesi", "Eid al-Adha eve", KFB_DAYF_HALF},
    [KFB_DAY_SACRIFICE_FEAST] = {"Kurban Bayramı", "Eid al-Adha", KFB_DAYF_HOLIDAY},
    [KFB_DAY_THREE_MONTHS] = {"Üç ayların başlangıcı", "Start of the three holy months", KFB_DAYF_RELIGIOUS},
    [KFB_DAY_REGAIB] = {"Regaip Kandili", "Regaib Night", KFB_DAYF_RELIGIOUS},
    [KFB_DAY_MIRAC] = {"Miraç Kandili", "Miraj Night", KFB_DAYF_RELIGIOUS},
    [KFB_DAY_BERAT] = {"Berat Kandili", "Berat Night", KFB_DAYF_RELIGIOUS},
    [KFB_DAY_RAMADAN_START] = {"Ramazan başlangıcı", "First day of Ramadan", KFB_DAYF_RELIGIOUS},
    [KFB_DAY_KADIR] = {"Kadir Gecesi", "Night of Power", KFB_DAYF_RELIGIOUS},
    [KFB_DAY_HIJRI_NEW_YEAR] = {"Hicri yılbaşı", "Islamic New Year", KFB_DAYF_RELIGIOUS},
    [KFB_DAY_ASHURA] = {"Aşure Günü", "Day of Ashura", KFB_DAYF_RELIGIOUS},
    [KFB_DAY_MEVLID] = {"Mevlid Kandili", "Mawlid Night", KFB_DAYF_RELIGIOUS},
    [KFB_DAY_WOMEN] = {"Dünya Kadınlar Günü", "International Women's Day", KFB_DAYF_IMPORTANT},
    [KFB_DAY_CANAKKALE] = {"Çanakkale Zaferi ve Şehitleri Anma Günü", "Çanakkale Victory and Martyrs' Day",
                           KFB_DAYF_IMPORTANT},
    [KFB_DAY_MOTHERS] = {"Anneler Günü", "Mother's Day", KFB_DAYF_IMPORTANT},
    [KFB_DAY_FATHERS] = {"Babalar Günü", "Father's Day", KFB_DAYF_IMPORTANT},
    [KFB_DAY_ATATURK] = {"Atatürk'ü Anma Günü", "Atatürk Memorial Day", KFB_DAYF_IMPORTANT},
    [KFB_DAY_TEACHERS] = {"Öğretmenler Günü", "Teachers' Day", KFB_DAYF_IMPORTANT},
};

void kfb_day_name(const kfb_day_t *d, bool turkish, char *out, int cap)
{
    if (!d || d->id >= KFB_DAY_COUNT || cap <= 0) {
        if (cap > 0) {
            out[0] = '\0';
        }
        return;
    }
    const char *name = turkish ? s_meta[d->id].tr : s_meta[d->id].en;
    if (d->n > 0) {
        snprintf(out, (size_t)cap, turkish ? "%s %u. gün" : "%s, day %u", name, d->n);
    } else {
        snprintf(out, (size_t)cap, "%s", name);
    }
}

/* ---------------- lookup ---------------- */

typedef struct {
    kfb_day_t *out;
    int max, count;
} sink_t;

static void add(sink_t *s, kfb_day_id_t id, int n)
{
    if (s->count < s->max) {
        s->out[s->count] = (kfb_day_t){.id = (uint8_t)id, .n = (uint8_t)n, .flags = s_meta[id].flags};
    }
    s->count++;
}

static int nth_sunday(int year, int month, int nth)
{
    int first = kfb_weekday(year, month, 1);
    return 1 + (7 - first) % 7 + (nth - 1) * 7;
}

static void fixed_days(sink_t *s, int year, int month, int mday)
{
    static const struct {
        uint8_t m, d, id;
    } fixed[] = {
        {1, 1, KFB_DAY_NEW_YEAR},     {3, 8, KFB_DAY_WOMEN},     {3, 18, KFB_DAY_CANAKKALE},
        {4, 23, KFB_DAY_SOVEREIGNTY}, {5, 1, KFB_DAY_LABOUR},    {5, 19, KFB_DAY_YOUTH},
        {7, 15, KFB_DAY_DEMOCRACY},   {8, 30, KFB_DAY_VICTORY},  {10, 28, KFB_DAY_REPUBLIC_EVE},
        {10, 29, KFB_DAY_REPUBLIC},   {11, 10, KFB_DAY_ATATURK}, {11, 24, KFB_DAY_TEACHERS},
    };
    for (unsigned i = 0; i < sizeof(fixed) / sizeof(fixed[0]); i++) {
        if (fixed[i].m == month && fixed[i].d == mday) {
            add(s, (kfb_day_id_t)fixed[i].id, 0);
        }
    }
    if (month == 5 && mday == nth_sunday(year, 5, 2)) {
        add(s, KFB_DAY_MOTHERS, 0);
    }
    if (month == 6 && mday == nth_sunday(year, 6, 3)) {
        add(s, KFB_DAY_FATHERS, 0);
    }
}

static void table_days(sink_t *s, int32_t day)
{
    for (int i = 0; i < TABLE_LEN; i++) {
        const entry_t *e = &s_table[i];
        int32_t first = kfb_days_from_civil(2000 + e->y, e->m, e->d);
        int32_t diff = day - first;
        if (diff < -1 || diff > 3) {
            continue;
        }
        switch (e->id) {
        case KFB_DAY_RAMADAN_FEAST:
            if (diff == -1) {
                add(s, KFB_DAY_RAMADAN_EVE, 0);
            } else if (diff <= 2) {
                add(s, KFB_DAY_RAMADAN_FEAST, diff + 1);
            }
            break;
        case KFB_DAY_SACRIFICE_FEAST:
            if (diff == -1) {
                add(s, KFB_DAY_SACRIFICE_EVE, 0);
            } else {
                add(s, KFB_DAY_SACRIFICE_FEAST, diff + 1);
            }
            break;
        default:
            if (diff == 0) {
                add(s, (kfb_day_id_t)e->id, 0);
            }
            break;
        }
    }
}

int kfb_days_on(int year, int month, int mday, kfb_day_t *out, int max)
{
    sink_t s = {.out = out, .max = max, .count = 0};
    /* Official holidays first: they decide the colour and the first line. */
    table_days(&s, kfb_days_from_civil(year, month, mday));
    fixed_days(&s, year, month, mday);
    int n = s.count < max ? s.count : max;
    /* Order: holiday, half day, religious, important. */
    for (int i = 1; i < n; i++) {
        kfb_day_t v = out[i];
        int j = i - 1;
        while (j >= 0 && out[j].flags > v.flags) {
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = v;
    }
    return n;
}

uint8_t kfb_days_flags(int year, int month, int mday)
{
    kfb_day_t d[4];
    int n = kfb_days_on(year, month, mday, d, 4);
    uint8_t f = 0;
    for (int i = 0; i < n; i++) {
        f |= d[i].flags;
    }
    return f;
}

int kfb_days_next(int year, int month, int mday, int horizon, kfb_day_t *out)
{
    int32_t day = kfb_days_from_civil(year, month, mday);
    for (int ahead = 0; ahead <= horizon; ahead++) {
        int y, m, d;
        kfb_civil_from_days(day + ahead, &y, &m, &d);
        if (kfb_days_on(y, m, d, out, 1) > 0) {
            return ahead;
        }
    }
    return -1;
}
