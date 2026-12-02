#pragma once

/* Power decisions without hardware: screen timing, battery levels, charge
 * state. Pure C, host tested (tests/host/test_power.c). */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- screen (product spec 9.1): dim 5 s before off ---- */
#define KFB_SCREEN_OFF_MS          30000u
#define KFB_SCREEN_OFF_CRITICAL_MS 10000u
#define KFB_SCREEN_DIM_BEFORE_MS    5000u

typedef enum {
    KFB_SCREEN_ON = 0,
    KFB_SCREEN_DIM,
    KFB_SCREEN_OFF,
} kfb_screen_t;

kfb_screen_t kfb_screen_for_idle(uint32_t idle_ms, uint32_t off_ms);

/* Screen timeout chosen in Settings (seconds; 0 = never). "Never" holds
 * only on USB power: on battery it becomes KFB_SCREEN_NEVER_BATTERY_S. */
#define KFB_SCREEN_TIMEOUT_COUNT   7
#define KFB_SCREEN_TIMEOUT_DEFAULT 30
#define KFB_SCREEN_NEVER_BATTERY_S 300
#define KFB_SCREEN_NEVER           UINT32_MAX
extern const uint16_t kfb_screen_timeouts_s[KFB_SCREEN_TIMEOUT_COUNT];
int kfb_screen_timeout_index(uint32_t seconds);    /* -1 if not one of the choices */
uint32_t kfb_screen_off_ms(uint32_t seconds, bool usb);

/* ---- battery levels (spec 9.2) with 3 % hysteresis on the way up ---- */
typedef enum {
    KFB_BAT_NORMAL = 0,   /* 100-31 */
    KFB_BAT_LOW,          /* 30-16: suggest the power saver */
    KFB_BAT_SAVER,        /* 15-6: power saver switches on by itself */
    KFB_BAT_CRITICAL,     /* 5 and below: critical protection */
} kfb_bat_level_t;

kfb_bat_level_t kfb_bat_level(int percent, kfb_bat_level_t prev);

/* ---- charge state ----
 * There is no charge status pin on this board (the charger's CHRG output
 * only drives an LED). USB power is sensed on UART0 RX: the USB-UART
 * bridge is powered from USB, so its TX line idles high only when a cable
 * is plugged in. Charging = USB power + a battery reading. "Full" is an
 * estimate: the voltage held at the charge limit for a while. */
/* USB power, from the battery voltage. This board has no VBUS or charger
 * status line to the ESP32, and the CH343P's RX line stays high on battery
 * (only "low" is trustworthy: then there is surely no USB). Measured with a
 * 1200 mAh cell (0.9.8, 2026-11-30): plugging in lifts the battery voltage
 * by ~130 mV at once, unplugging drops it by 80-130 mV; Wi-Fi and the
 * screen move it by less than ~30 mV. So a quick step decides:
 *   fast (~3 s) minus slow (~60 s) average >= +STEP for VOTES s: plugged
 *                                         <= -STEP for VOTES s: unplugged
 * Safety net for unplugging while the charger is idle (full, no step):
 * the smoothed voltage falls SAG below the highest seen since plugging in.
 * At boot a battery means "on battery" (protection on) until a step. */
#define KFB_USB_STEP_MV      55
#define KFB_USB_VOTES        3
#define KFB_USB_SAG_MV       200
#define KFB_CHG_FULL_MV      4150
#define KFB_CHG_FULL_HOLD_S  (20 * 60)
/* "Full" also when, plugged in, the voltage has made no new high for
 * PLATEAU_S above PLATEAU_MIN_MV: the charger has stopped (or holds 4.2 V)
 * whatever the ADC reads. Measured 2026-11-30: the reading topped out at
 * 4097 mV and then sagged while still plugged in (charger terminated), so
 * this ADC reads ~100 mV low and the 4150 mV rule alone never fires. */
#define KFB_CHG_PLATEAU_S       (20 * 60)
#define KFB_CHG_PLATEAU_MIN_MV  4000
/* Calibration: at "full" the cell is at the charger's 4.2 V, so
 * offset = 4200 - raw top. Kept within these bounds. */
/* Unplugged while full: the charger was idle, so there is no voltage step.
 * On USB a full cell stays near its top; once off USB it sags under the
 * load (seen 2026-12-01: -80 mV within 2 min). So, while "full", a smoothed
 * voltage FULL_SAG_MV under the top for FULL_SAG_S means: on battery. If a
 * charger lets the cell sag that far, the next top-up is a rising step and
 * USB comes back (the safe side meanwhile: protection on). */
#define KFB_CHG_FULL_SAG_MV  60
#define KFB_CHG_FULL_SAG_S   30
#define KFB_CAL_FULL_MV   4200
#define KFB_CAL_MIN       (-60)
#define KFB_CAL_MAX       150
#define KFB_BAT_MIN_MV       2900   /* below: no battery / bad reading */
#define KFB_BAT_MAX_MV       4500

typedef struct {
    bool usb;            /* USB power (estimate when a battery is present) */
    bool charging;       /* usb && battery present && not full */
    bool full;
    bool battery;        /* plausible battery voltage */
    uint8_t votes;       /* consecutive samples for a step */
    int8_t vote_dir;     /* +1 rising step, -1 falling step */
    uint32_t high_since; /* seconds; 0 = not at the limit */
    float mv;            /* smoothed battery voltage (~20 s), shown */
    float fast;          /* ~3 s average */
    float slow;          /* ~60 s average */
    float peak;          /* highest slow value since plugging in */
    float top;           /* highest smoothed value since plugging in (plateau) */
    uint32_t top_t;      /* when it was reached */
    float full_top;      /* top at the moment "full" was decided (for calibration) */
    uint16_t sag_s;      /* seconds under full_top - FULL_SAG_MV while full */
} kfb_charge_t;

typedef enum {
    KFB_CHG_EV_NONE = 0,
    KFB_CHG_EV_PLUGGED,
    KFB_CHG_EV_UNPLUGGED,
    KFB_CHG_EV_FULL,
} kfb_chg_event_t;

/* Shown battery percent. The voltage-based estimate moves with load (Wi-Fi,
 * screen) and with the charger, so the number on screen only follows it in
 * the expected direction: down on battery, up while charging. A move the
 * other way needs KFB_PCT_BACK points. shown < 0: no value yet. */
#define KFB_PCT_BACK 4

/* The curve is for a resting cell; on battery the device's own load keeps
 * the reading lower, so a full cell showed ~87 % (2026-12-01). "top" is the
 * curve's percent 10 min after unplugging from full: that reading becomes
 * 100 % and the rest scales with it (0 stays 0). 0 = not learnt yet. */
#define KFB_PCT_TOP_MIN 75
int kfb_pct_scale(int raw, int top);
int kfb_pct_shown(int shown, int raw, bool charging);

void kfb_charge_init(kfb_charge_t *c, bool usb_raw, uint32_t mv);
/* One sample per second. usb_raw: the RX line (false = surely no USB). */
kfb_chg_event_t kfb_charge_update(kfb_charge_t *c, bool usb_raw, uint32_t mv, uint32_t now_s);

/* ---- critical protection: deep sleep when empty, on battery only ---- */
#define KFB_EMPTY_MV        3350   /* smoothed, under load */
#define KFB_EMPTY_HOLD_S    120
#define KFB_EMPTY_RESUME_MV 3450   /* boot after a protective sleep */

/* Offset that makes raw_top read KFB_CAL_FULL_MV, bounded. */
int kfb_cal_offset(float raw_top);
/* Move every voltage in c by delta mV (after the calibration changed). */
void kfb_charge_shift(kfb_charge_t *c, float delta);

bool kfb_battery_empty(const kfb_charge_t *c, uint32_t *since_s, uint32_t now_s);

#ifdef __cplusplus
}
#endif
