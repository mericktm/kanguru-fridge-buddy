/* Host tests for the power decisions and the device time zone strings.
 * Run: tests/host/run.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "kfb_power_math.h"
#include "kfb_tz.h"

static int fails, checks;
#define CHECK(c, ...)                                  \
    do {                                               \
        checks++;                                      \
        if (!(c)) {                                    \
            fails++;                                   \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
        }                                              \
    } while (0)

/* 2026-11-30, 14:15-15:55: plugged in at 3931 mV, the reading climbed to
 * 4097 and then sagged while still plugged in (charger done). */
static void plateau_and_cal(void)
{
    kfb_charge_t c;
    uint32_t t = 1000;
    int fulls = 0;
    kfb_charge_init(&c, true, 3931);
    for (int i = 0; i < 120; i++) {
        kfb_charge_update(&c, true, 3931, t++);
    }
    for (int i = 0; i < 10; i++) {
        kfb_charge_update(&c, true, 4060, t++);   /* plug: +130 mV */
    }
    CHECK(c.usb && c.charging, "plugged");
    for (int i = 0; i < 2400; i++) {             /* 40 min climbing to 4097 */
        fulls += kfb_charge_update(&c, true, 4060 + i * 37 / 2400, t++) == KFB_CHG_EV_FULL;
    }
    CHECK(fulls == 0 && !c.full, "still climbing: not full");
    for (int i = 0; i < 3000 && !c.full; i++) {  /* then sagging, plugged */
        fulls += kfb_charge_update(&c, true, 4097 - i * 92 / 3000, t++) == KFB_CHG_EV_FULL;
    }
    CHECK(fulls == 1 && c.full && c.usb, "plateau: full while plugged in");
    CHECK(c.full_top > 4085 && c.full_top < 4100, "top %.0f", c.full_top);
    CHECK(kfb_cal_offset(c.full_top) > 95 && kfb_cal_offset(c.full_top) < 115, "offset %d", kfb_cal_offset(c.full_top));
    CHECK(kfb_cal_offset(3900) == KFB_CAL_MAX && kfb_cal_offset(4300) == KFB_CAL_MIN, "bounds");

    /* a slow charge from empty: new highs keep coming, no early full */
    kfb_charge_init(&c, true, 3600);
    fulls = 0;
    for (int i = 0; i < 10; i++) {
        kfb_charge_update(&c, true, 3600, t++);
    }
    for (int i = 0; i < 10; i++) {
        kfb_charge_update(&c, true, 3730, t++);
    }
    for (int i = 0; i < 4000; i++) {
        fulls += kfb_charge_update(&c, true, 3730 + i * 330 / 4000, t++) == KFB_CHG_EV_FULL;
    }
    CHECK(c.usb && fulls == 0, "charging up: no false full (%d)", fulls);

    /* plugged but stuck low (weak charger, heavy load): never full */
    kfb_charge_init(&c, true, 3820);
    for (int i = 0; i < 10; i++) {
        kfb_charge_update(&c, true, 3820, t++);
    }
    for (int i = 0; i < 3000; i++) {
        fulls += kfb_charge_update(&c, true, 3950, t++) == KFB_CHG_EV_FULL;
    }
    CHECK(c.usb, "plugged (stuck)");
    CHECK(fulls == 0, "stuck below the plateau minimum: no full");

    /* 2026-12-01: full, then unplugged with the charger idle: no step, the
     * cell sags ~80 mV in 2 min. Calibrated values (top 4200). */
    kfb_charge_t f;
    kfb_charge_init(&f, true, 4000);
    for (int i = 0; i < 10; i++) {
        kfb_charge_update(&f, true, 4000, t++);
    }
    for (int i = 0; i < 10; i++) {
        kfb_charge_update(&f, true, 4130, t++);
    }
    for (int i = 0; i < 1800; i++) {
        kfb_charge_update(&f, true, 4130 + (i < 600 ? i * 70 / 600 : 70), t++);
    }
    CHECK(f.full && f.usb, "full on USB");
    int unplugs = 0;
    for (int i = 0; i < 600; i++) {            /* plugged, full, holding: stays */
        unplugs += kfb_charge_update(&f, true, 4198, t++) == KFB_CHG_EV_UNPLUGGED;
    }
    CHECK(unplugs == 0 && f.usb, "full and holding: still USB");
    int at = -1;
    for (int i = 0; i < 600 && at < 0; i++) {  /* unplugged: -80 mV over 2 min */
        if (kfb_charge_update(&f, true, 4198 - (i < 120 ? i * 80 / 120 : 80), t++) == KFB_CHG_EV_UNPLUGGED) {
            at = i;
        }
    }
    CHECK(at > 0 && at < 300 && !f.usb && !f.full, "idle unplug found after %d s", at);
    float mv0 = c.mv, top0 = c.top;
    kfb_charge_shift(&c, 100);
    CHECK(c.mv == mv0 + 100 && c.top == top0 + 100, "shift");
}

static void screen_timeout(void)
{
    CHECK(kfb_screen_off_ms(30, false) == 30000 && kfb_screen_off_ms(600, true) == 600000, "seconds");
    CHECK(kfb_screen_off_ms(0, true) == KFB_SCREEN_NEVER, "never on USB");
    CHECK(kfb_screen_off_ms(0, false) == KFB_SCREEN_NEVER_BATTERY_S * 1000u, "never: 5 min on battery");
    CHECK(kfb_screen_for_idle(0xFFFFFFF0u, KFB_SCREEN_NEVER) == KFB_SCREEN_ON, "never: always on");
    CHECK(kfb_screen_for_idle(296000, 300000) == KFB_SCREEN_DIM, "dims 5 s before");
    CHECK(kfb_screen_timeout_index(30) == 1 && kfb_screen_timeout_index(0) == 6, "choices");
    CHECK(kfb_screen_timeout_index(45) == -1, "not a choice");
}

static void screen(void)
{
    CHECK(kfb_screen_for_idle(0, KFB_SCREEN_OFF_MS) == KFB_SCREEN_ON, "on");
    CHECK(kfb_screen_for_idle(24999, KFB_SCREEN_OFF_MS) == KFB_SCREEN_ON, "24.9 s on");
    CHECK(kfb_screen_for_idle(25000, KFB_SCREEN_OFF_MS) == KFB_SCREEN_DIM, "25 s dim");
    CHECK(kfb_screen_for_idle(29999, KFB_SCREEN_OFF_MS) == KFB_SCREEN_DIM, "29.9 s dim");
    CHECK(kfb_screen_for_idle(30000, KFB_SCREEN_OFF_MS) == KFB_SCREEN_OFF, "30 s off");
    CHECK(kfb_screen_for_idle(5000, KFB_SCREEN_OFF_CRITICAL_MS) == KFB_SCREEN_DIM, "critical: dim at 5 s");
    CHECK(kfb_screen_for_idle(10000, KFB_SCREEN_OFF_CRITICAL_MS) == KFB_SCREEN_OFF, "critical: off at 10 s");
}

static void levels(void)
{
    kfb_bat_level_t l = KFB_BAT_NORMAL;
    l = kfb_bat_level(31, l);
    CHECK(l == KFB_BAT_NORMAL, "31 normal");
    l = kfb_bat_level(30, l);
    CHECK(l == KFB_BAT_LOW, "30 low");
    l = kfb_bat_level(32, l);
    CHECK(l == KFB_BAT_LOW, "32 still low (hysteresis)");
    l = kfb_bat_level(34, l);
    CHECK(l == KFB_BAT_NORMAL, "34 normal again");
    l = kfb_bat_level(15, l);
    CHECK(l == KFB_BAT_SAVER, "15 saver (skips low)");
    l = kfb_bat_level(5, l);
    CHECK(l == KFB_BAT_CRITICAL, "5 critical");
    l = kfb_bat_level(8, l);
    CHECK(l == KFB_BAT_CRITICAL, "8 still critical");
    l = kfb_bat_level(9, l);
    CHECK(l == KFB_BAT_SAVER, "9 saver");
    l = kfb_bat_level(60, l);
    CHECK(l == KFB_BAT_NORMAL, "60 normal (charged)");
    CHECK(kfb_bat_level(-1, KFB_BAT_CRITICAL) == KFB_BAT_NORMAL, "no reading: never act");
}

static void charge(void)
{
    kfb_charge_t c;
    uint32_t t = 100;
    int plug = 0, unplug = 0, fulls = 0;
#define RUN(n, mvexpr, raw)                                                          \
    for (int i = 0; i < (n); i++) {                                                  \
        kfb_chg_event_t e_ = kfb_charge_update(&c, (raw), (uint32_t)(mvexpr), t++); \
        plug += e_ == KFB_CHG_EV_PLUGGED;                                            \
        unplug += e_ == KFB_CHG_EV_UNPLUGGED;                                        \
        fulls += e_ == KFB_CHG_EV_FULL;                                              \
    }
    /* boot with a battery and USB in: "on battery" (protection on) */
    kfb_charge_init(&c, true, 4086);
    CHECK(!c.usb && c.battery && !c.charging, "boot: battery first");
    /* the RX line stays high on battery (measured): only the voltage decides */
    RUN(240, 3951 + (i % 3) * 3, true);           /* settled on battery */
    CHECK(!c.usb && plug == 0, "battery: no plug");
    /* Wi-Fi session: -30 mV for 20 s and back: nothing */
    RUN(20, 3921 + (i % 3) * 3, true);
    RUN(60, 3951 + (i % 3) * 3, true);
    CHECK(!c.usb && plug == 0, "wifi dip ignored");
    /* plug in: +130 mV (00:20 and 00:36 on 2026-11-30) */
    RUN(10, 4083 + (i % 3) * 3, true);
    CHECK(c.usb && c.charging && plug == 1, "plugged by the step (%d)", plug);
    RUN(230, 4083 + (i % 3) * 3, true);
    RUN(20, 4053 + (i % 3) * 3, true);            /* Wi-Fi while charging */
    RUN(60, 4083 + (i % 3) * 3, true);
    CHECK(c.usb && unplug == 0, "charging: stable, wifi dip ignored");
    /* unplug, the smaller case: -80 mV, then the cell keeps relaxing */
    RUN(240, 4008 - i / 8, true);
    CHECK(!c.usb && unplug == 1, "unplugged by the step (%d)", unplug);
    /* the RX line low: surely no USB, even with a step */
    RUN(10, 4083, false);
    CHECK(!c.usb && plug == 1, "rx low: no usb");
    /* plug, charge to the limit, full once */
    RUN(10, 3990, true);
    RUN(10, 4120, true);
    CHECK(c.usb && plug == 2, "plugged again");
    RUN(25 * 60, 4190, true);
    CHECK(fulls == 1 && c.full && !c.charging, "full once (%d)", fulls);
    /* A charger without a power path would let the full cell sag to its
     * top-up point while plugged in: that now reads as "on battery" (the safe
     * side), and the top-up's rising step brings USB back. */
    RUN(900, 4190 - i * 130 / 900, true);
    CHECK(!c.usb && unplug == 2, "sag while full: battery side (%d)", unplug);
    RUN(300, 4190, true);
    CHECK(c.usb && plug == 3, "top-up step: USB again (%d)", plug);
    /* idle charger and a slow sag without "full" (none yet this time): the 200 mV net */
    RUN(4000, 4180 - i / 15, true);
    CHECK(!c.usb && unplug == 3, "idle charger unplug caught by the sag (%d)", unplug);
#undef RUN
    /* USB without a battery: never "charging" */
    kfb_charge_init(&c, true, 0);
    kfb_charge_update(&c, true, 0, t++);
    CHECK(c.usb && !c.battery && !c.charging, "no battery");

    /* smoothing: noise does not jump, a charger step does */
    kfb_charge_init(&c, false, 3800);
    for (int i = 0; i < 10; i++) {
        kfb_charge_update(&c, false, i % 2 ? 3760 : 3840, t++);
    }
    CHECK(c.mv > 3780 && c.mv < 3820, "noise smoothed %.0f", (double)c.mv);
}

static void shown_pct(void)
{
    /* 2026-12-01: full, unplugged, the curve said 87 */
    CHECK(kfb_pct_scale(87, 87) == 100 && kfb_pct_scale(82, 87) == 94, "scaled top");
    CHECK(kfb_pct_scale(0, 87) == 0 && kfb_pct_scale(44, 87) == 51, "scaled low end");
    CHECK(kfb_pct_scale(95, 87) == 100, "capped");
    CHECK(kfb_pct_scale(60, 0) == 60 && kfb_pct_scale(60, 50) == 60, "not learnt / implausible: unchanged");
    CHECK(kfb_pct_scale(-1, 87) == -1, "unknown stays unknown");
    CHECK(kfb_pct_shown(-1, 57, false) == 57, "first value");
    CHECK(kfb_pct_shown(57, -1, false) == -1, "lost reading");
    /* on battery: down follows, small ups (Wi-Fi off, screen off) do not */
    CHECK(kfb_pct_shown(57, 55, false) == 55, "down on battery");
    CHECK(kfb_pct_shown(55, 58, false) == 55, "+3 ignored on battery");
    CHECK(kfb_pct_shown(55, 59, false) == 59, "+4 follows on battery");
    /* charging: the mirror image */
    CHECK(kfb_pct_shown(55, 57, true) == 57, "up while charging");
    CHECK(kfb_pct_shown(57, 54, true) == 57, "-3 ignored while charging");
    CHECK(kfb_pct_shown(57, 53, true) == 53, "-4 follows while charging");
    /* noisy flat part of the curve (3.80-3.85 V = 40-55 %): no flapping */
    int shown = 50, changes = 0;
    for (int i = 0; i < 100; i++) {
        int n = kfb_pct_shown(shown, i % 2 ? 48 : 51, false);
        changes += n != shown;
        shown = n;
    }
    CHECK(changes == 1 && shown == 48, "noise: one step down, then stable (%d)", changes);
}

static void empty(void)
{
    kfb_charge_t c;
    kfb_charge_init(&c, false, 3300);
    uint32_t since = 0, t = 1000;
    bool e = false;
    for (int i = 0; i < 119 && !e; i++) {
        e = kfb_battery_empty(&c, &since, t++);
    }
    CHECK(!e, "not before 2 min");
    t += 5;
    CHECK(kfb_battery_empty(&c, &since, t), "empty after 2 min");
    c.usb = true;
    CHECK(!kfb_battery_empty(&c, &since, t + 10) && since == 0, "USB: never");
    c.usb = false;
    c.battery = false;
    CHECK(!kfb_battery_empty(&c, &since, t + 20), "no battery reading: never");
}

static void zones(void)
{
    char rule[64];
    for (int z = 0; z < KFB_TZ_COUNT; z++) {
        const kfb_tz_t *tz = kfb_tz_at(z);
        int n = kfb_tz_posix(tz, rule, sizeof(rule));
        CHECK(n > 0 && (size_t)n == strlen(rule), "%s: %d", tz->iana, n);
        setenv("TZ", rule, 1);
        tzset();
        int bad = 0;
        /* every 6 h through 2026-2030, plus the hours around each switch */
        for (time_t t = 1767225600; t < 1924992000; t += 6 * 3600 + 1234) {
            struct tm lt;
            localtime_r(&t, &lt);
            int libc = (int)(lt.tm_gmtoff / 60);
            if (libc != kfb_tz_offset_min(tz, t)) {
                bad++;
            }
        }
        CHECK(bad == 0, "%s (%s): %d mismatches", tz->iana, rule, bad);
    }
    const char *exp[] = {"<+03>-3", "<+00>0<+01>,M3.5.0/1,M10.5.0/2", "<-05>5<-04>,M3.2.0/2,M11.1.0/2", "<+09>-9",
                         "<+04>-4"};
    for (int z = 0; z < KFB_TZ_COUNT; z++) {
        kfb_tz_posix(kfb_tz_at(z), rule, sizeof(rule));
        CHECK(!strcmp(rule, exp[z]), "%d: %s", z, rule);
    }
    CHECK(kfb_tz_posix(kfb_tz_at(1), rule, 10) == -1, "too small");
}

int main(void)
{
    plateau_and_cal();
    screen_timeout();
    shown_pct();
    screen();
    levels();
    charge();
    empty();
    zones();
    printf("test_power: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
