#include "kfb_power_math.h"

const uint16_t kfb_screen_timeouts_s[KFB_SCREEN_TIMEOUT_COUNT] = {15, 30, 60, 120, 300, 600, 0};

int kfb_screen_timeout_index(uint32_t seconds)
{
    for (int i = 0; i < KFB_SCREEN_TIMEOUT_COUNT; i++) {
        if (kfb_screen_timeouts_s[i] == seconds) {
            return i;
        }
    }
    return -1;
}

uint32_t kfb_screen_off_ms(uint32_t seconds, bool usb)
{
    if (seconds == 0) {
        return usb ? KFB_SCREEN_NEVER : KFB_SCREEN_NEVER_BATTERY_S * 1000u;
    }
    return seconds * 1000u;
}

kfb_screen_t kfb_screen_for_idle(uint32_t idle_ms, uint32_t off_ms)
{
    if (off_ms == KFB_SCREEN_NEVER) {
        return KFB_SCREEN_ON;
    }
    if (idle_ms >= off_ms) {
        return KFB_SCREEN_OFF;
    }
    if (idle_ms + KFB_SCREEN_DIM_BEFORE_MS >= off_ms) {
        return KFB_SCREEN_DIM;
    }
    return KFB_SCREEN_ON;
}

kfb_bat_level_t kfb_bat_level(int pct, kfb_bat_level_t prev)
{
    if (pct < 0) {
        return KFB_BAT_NORMAL;   /* no reading: never act on it */
    }
    kfb_bat_level_t raw = pct <= 5 ? KFB_BAT_CRITICAL : pct <= 15 ? KFB_BAT_SAVER : pct <= 30 ? KFB_BAT_LOW
                                                                                              : KFB_BAT_NORMAL;
    if (raw >= prev) {
        return raw;   /* worse (or same): at once */
    }
    /* better: only 3 % above the threshold, so noise does not flap */
    static const int top[] = {100, 30, 15, 5};   /* upper edge of each level */
    kfb_bat_level_t l = prev;
    while (l > raw && pct > top[l] + 3) {
        l = (kfb_bat_level_t)(l - 1);
    }
    return l;
}

int kfb_pct_scale(int raw, int top)
{
    if (raw < 0 || top < KFB_PCT_TOP_MIN || top >= 100) {
        return raw;
    }
    int v = (raw * 100 + top / 2) / top;
    return v > 100 ? 100 : v;
}

int kfb_pct_shown(int shown, int raw, bool charging)
{
    if (raw < 0 || shown < 0) {
        return raw;
    }
    if (charging ? raw > shown : raw < shown) {
        return raw;   /* the expected direction: follow */
    }
    if (charging ? raw <= shown - KFB_PCT_BACK : raw >= shown + KFB_PCT_BACK) {
        return raw;   /* a real move the other way */
    }
    return shown;
}

static bool plausible(uint32_t mv)
{
    return mv >= KFB_BAT_MIN_MV && mv <= KFB_BAT_MAX_MV;
}

void kfb_charge_init(kfb_charge_t *c, bool usb_raw, uint32_t mv)
{
    c->battery = plausible(mv);
    c->usb = c->battery ? false : usb_raw;   /* with a battery: protection on until a step */
    c->votes = 0;
    c->vote_dir = 0;
    c->mv = c->fast = c->slow = c->peak = c->top = (float)mv;
    c->top_t = 0;
    c->full_top = 0;
    c->sag_s = 0;
    c->full = false;
    c->high_since = 0;
    c->charging = c->usb && c->battery;
}

static bool usb_from_voltage(kfb_charge_t *c, float v)
{
    c->fast += (v - c->fast) * 0.3f;
    float step = c->fast - c->slow;
    int dir = step >= KFB_USB_STEP_MV ? 1 : step <= -KFB_USB_STEP_MV ? -1 : 0;
    bool usb = c->usb;
    if (dir != 0 && dir == c->vote_dir) {
        if (++c->votes >= KFB_USB_VOTES) {
            if (dir > 0 && !usb) {
                usb = true;
            } else if (dir < 0 && usb) {
                usb = false;
            }
            c->slow = c->fast;   /* the new level is the reference now */
            c->votes = 0;
            c->vote_dir = 0;
        }
    } else {
        c->vote_dir = (int8_t)dir;
        c->votes = dir != 0 ? 1 : 0;
    }
    if (c->vote_dir == 0) {
        c->slow += (c->fast - c->slow) / 60.0f;   /* frozen while a step is being counted */
    }
    if (usb && c->usb) {
        if (c->slow > c->peak) {
            c->peak = c->slow;
        } else if (c->slow < c->peak - KFB_USB_SAG_MV) {
            usb = false;   /* idle charger, unplugged without a step */
        }
    }
    return usb;
}

kfb_chg_event_t kfb_charge_update(kfb_charge_t *c, bool usb_raw, uint32_t mv, uint32_t now_s)
{
    kfb_chg_event_t ev = KFB_CHG_EV_NONE;
    c->battery = plausible(mv);
    bool usb;
    if (c->battery) {
        float v = (float)mv;
        /* ~20 s time constant; a jump (charger in / out) is followed fast */
        float d = v - c->mv;
        c->mv += d * ((d > 100.0f || d < -100.0f) ? 0.5f : 0.05f);
        usb = usb_from_voltage(c, v) && usb_raw;
        if (usb && c->usb && c->full && c->full_top > 0) {
            c->sag_s = c->mv < c->full_top - KFB_CHG_FULL_SAG_MV ? (uint16_t)(c->sag_s + 1) : 0;
            if (c->sag_s >= KFB_CHG_FULL_SAG_S) {
                usb = false;   /* full and sagging: off USB */
            }
        } else {
            c->sag_s = 0;
        }
    } else {
        usb = usb_raw;   /* no battery: something must be powering us */
    }
    if (usb != c->usb) {
        c->usb = usb;
        ev = usb ? KFB_CHG_EV_PLUGGED : KFB_CHG_EV_UNPLUGGED;
        c->full = false;
        c->high_since = 0;
        c->peak = c->slow;
        c->top = c->mv;
        c->top_t = now_s;
    }
    if (c->usb && c->battery) {
        if (c->mv > c->top + 3.0f) {
            c->top = c->mv;
            c->top_t = now_s;
        }
        bool plateau = c->top >= KFB_CHG_PLATEAU_MIN_MV && now_s - c->top_t >= KFB_CHG_PLATEAU_S &&
                       c->mv >= c->top - 150.0f;
        if (plateau && !c->full) {
            c->full = true;
            c->full_top = c->top;
            if (ev == KFB_CHG_EV_NONE) {
                ev = KFB_CHG_EV_FULL;
            }
        } else if (c->mv >= KFB_CHG_FULL_MV) {
            if (!c->high_since) {
                c->high_since = now_s ? now_s : 1;
            } else if (!c->full && now_s - c->high_since >= KFB_CHG_FULL_HOLD_S) {
                c->full = true;
                c->full_top = c->top;
                if (ev == KFB_CHG_EV_NONE) {
                    ev = KFB_CHG_EV_FULL;
                }
            }
        } else if (c->mv < (c->full ? KFB_CHG_FULL_MV - 250 : KFB_CHG_FULL_MV - 80)) {
            /* Once full, stay full while plugged in: the charger stops, the
             * device runs from the battery until the charger tops it up
             * again, and that cycle repeats. */
            c->high_since = 0;
            if (c->full) {
                c->top = c->mv;   /* a real drop after full: a fresh start for the plateau rule */
                c->top_t = now_s;
            }
            c->full = false;
        }
    }
    c->charging = c->usb && c->battery && !c->full;
    return ev;
}

int kfb_cal_offset(float raw_top)
{
    int off = (int)(KFB_CAL_FULL_MV - raw_top + (raw_top <= KFB_CAL_FULL_MV ? 0.5f : -0.5f));
    return off < KFB_CAL_MIN ? KFB_CAL_MIN : off > KFB_CAL_MAX ? KFB_CAL_MAX : off;
}

void kfb_charge_shift(kfb_charge_t *c, float delta)
{
    c->mv += delta;
    c->fast += delta;
    c->slow += delta;
    c->peak += delta;
    c->top += delta;
    if (c->full_top > 0) {
        c->full_top += delta;
    }
}

bool kfb_battery_empty(const kfb_charge_t *c, uint32_t *since_s, uint32_t now_s)
{
    if (c->usb || !c->battery || c->mv >= KFB_EMPTY_MV) {
        *since_s = 0;
        return false;
    }
    if (!*since_s) {
        *since_s = now_s ? now_s : 1;
        return false;
    }
    return now_s - *since_s >= KFB_EMPTY_HOLD_S;
}
