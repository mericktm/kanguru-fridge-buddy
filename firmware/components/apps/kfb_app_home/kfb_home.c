#include "kfb_home.h"

#include <stdio.h>
#include <time.h>
#include "kfb_anim.h"
#include "kfb_battery.h"
#include "kfb_core.h"
#include "kfb_daily.h"
#include "kfb_display.h"
#include "kfb_i18n.h"
#include "kfb_kanguru.h"
#include "kfb_net.h"
#include "kfb_gesture.h"
#include "kfb_nav.h"
#include "kfb_notify.h"
#include "kfb_pet.h"
#include "kfb_ui.h"
#include "lvgl.h"

/* Layout (240 x 240 round panel). Status row and clock stay inside the
 * circle; the Kanguru sits in the lower half. Preview:
 * tools/preview/kanguru_preview.py */
#define STATUS_Y   16
#define CLOCK_Y    34
#define DATE_Y     80
#define KANGURU_BOTTOM_GAP 10
#define BUBBLE_Y   100

static lv_obj_t *s_scr;
static lv_obj_t *s_wifi;
static lv_obj_t *s_bat;
static lv_obj_t *s_clock;
static lv_obj_t *s_date;
static lv_obj_t *s_bubble;      /* daily content: opens the "daily" app */
static lv_obj_t *s_bubble_mark;

static int8_t s_bubble_state = -1;   /* -1 none, 0 seen, 1 new */

static int s_last_min = -1;
static int s_last_mday = -1;
static int s_last_pct = -100;
static bool s_auto_mood = true;
static bool s_force_redraw = true;

static const char *battery_symbol(int pct)
{
    if (pct < 0) return LV_SYMBOL_BATTERY_EMPTY;
    if (pct > 80) return LV_SYMBOL_BATTERY_FULL;
    if (pct > 55) return LV_SYMBOL_BATTERY_3;
    if (pct > 30) return LV_SYMBOL_BATTERY_2;
    if (pct > 10) return LV_SYMBOL_BATTERY_1;
    return LV_SYMBOL_BATTERY_EMPTY;
}

static void update_status(void)
{
    kfb_status_t st;
    kfb_status_get(&st);

    /* the smoothed value from kfb_power (one reading jumps with Wi-Fi and load) */
    int pct = st.bat_known ? st.bat_pct : -1;
    int key = pct * 2 + (st.bat_charging ? 1 : 0);
    if (key != s_last_pct || s_force_redraw) {
        s_last_pct = key;
        char num[12];
        char text[40];
        kfb_i18n_format_percent(pct, num, sizeof(num));
        snprintf(text, sizeof(text), "%s%s %s", st.bat_charging ? LV_SYMBOL_CHARGE " " : "", battery_symbol(pct), num);
        lv_label_set_text(s_bat, text);
        uint32_t color = pct < 0 ? KFB_COLOR_TEXT_MUTED : pct <= 15 ? KFB_COLOR_CRITICAL : KFB_COLOR_TEXT;
        lv_obj_set_style_text_color(s_bat, lv_color_hex(color), 0);
    }

    /* Offline-first: Wi-Fi is normally off, so the icon shows the result of
     * the last time sync instead of a live connection. */
    uint32_t wifi_color = KFB_COLOR_TEXT_MUTED;
    lv_opa_t wifi_opa = LV_OPA_COVER;
    if (!kfb_net_configured() || !kfb_net_enabled()) {
        wifi_opa = LV_OPA_40;
    } else {
        switch (kfb_net_sync_state()) {
        case KFB_SYNC_OK:     wifi_color = KFB_COLOR_ACCENT; break;
        case KFB_SYNC_FAILED: wifi_color = KFB_COLOR_WARN; break;
        default: break;
        }
    }
    lv_obj_set_style_text_color(s_wifi, lv_color_hex(wifi_color), 0);
    lv_obj_set_style_text_opa(s_wifi, wifi_opa, 0);
}

static void update_clock(void)
{
    time_t now = time(NULL);
    if (now < 1700000000) { /* clock never set: no NTP yet, no manual time */
        if (s_last_min != -2 || s_force_redraw) {
            s_last_min = -2;
            s_last_mday = -1;
            lv_label_set_text(s_clock, "--:--");
            lv_label_set_text(s_date, kfb_tr(KFB_STR_TIME_NOT_SET));
        }
        return;
    }
    struct tm t;
    localtime_r(&now, &t);
    int minute_of_day = t.tm_hour * 60 + t.tm_min;
    if (minute_of_day != s_last_min || s_force_redraw) {
        s_last_min = minute_of_day;
        lv_label_set_text_fmt(s_clock, "%02d:%02d", t.tm_hour, t.tm_min);
    }
    if (t.tm_mday != s_last_mday || s_force_redraw) {
        s_last_mday = t.tm_mday;
        char date[48];
        kfb_i18n_format_date(&t, date, sizeof(date));
        lv_label_set_text(s_date, date);
    }
}

/* Base mood from the mood state (kfb_pet): sleepy at night or when tired,
 * curious when there is something new, a little sad after a long time
 * without attention (one touch helps). Never a punishment. */
static void update_mood(void)
{
    if (!s_auto_mood) {
        return;
    }
    struct tm t;
    time_t now = time(NULL);
    localtime_r(&now, &t);
    int hour = now > 1700000000 ? t.tm_hour : 12;
    kfb_pet_t p;
    kfb_pet_get(&p);
    kfb_mood_t want = (kfb_mood_t)kfb_pet_mood(&p, hour, kfb_daily_unseen());
    if (kfb_kanguru_mood() != want) {
        kfb_kanguru_set_mood(want);
    }
}

static void bubble_scale(void *obj, int32_t v)
{
    lv_obj_set_style_transform_scale(obj, v, 0);
}

static void update_bubble(void)
{
    kfb_daily_t *d = lv_malloc(sizeof(kfb_daily_t));
    if (!d) {
        return;
    }
    kfb_daily_get(d, NULL);
    int8_t state = (d->has_fact || d->has_song) ? (kfb_daily_unseen() ? 1 : 0) : -1;
    lv_free(d);
    if (state == s_bubble_state && !s_force_redraw) {
        return;
    }
    bool became_new = state == 1 && s_bubble_state == 0;
    s_bubble_state = state;
    if (state < 0) {
        lv_obj_add_flag(s_bubble, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_remove_flag(s_bubble, LV_OBJ_FLAG_HIDDEN);
    lv_anim_delete(s_bubble, NULL);
    uint32_t bg = state == 1 ? KFB_COLOR_ACCENT : 0x1E3034;
    lv_obj_set_style_bg_color(lv_obj_get_child(s_bubble, 1), lv_color_hex(bg), 0);
    lv_obj_set_style_transform_scale(s_bubble, 256, 0);
    if (state == 1) {
        lv_obj_set_style_bg_color(s_bubble, lv_color_hex(KFB_COLOR_ACCENT), 0);
        lv_obj_set_style_text_color(s_bubble_mark, lv_color_hex(KFB_COLOR_BG), 0);
        lv_label_set_text(s_bubble_mark, "!");
        /* gentle pulse while new */
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, s_bubble);
        lv_anim_set_values(&a, 236, 276);
        lv_anim_set_duration(&a, 900);
        lv_anim_set_playback_duration(&a, 900);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_exec_cb(&a, bubble_scale);
        lv_anim_start(&a);
        if (became_new && lv_screen_active() == s_scr) {
            kfb_kanguru_play(KFB_KG_PRESENT);
        }
    } else {
        lv_obj_set_style_bg_color(s_bubble, lv_color_hex(0x1E3034), 0);
        lv_obj_set_style_text_color(s_bubble_mark, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
        lv_label_set_text(s_bubble_mark, "…");
    }
}

static void bubble_clicked(lv_event_t *e)
{
    (void)e;
    if (kfb_gesture_last_was_tap()) {
        kfb_nav_open("daily");
    }
}

static void kanguru_touched(kfb_kg_zone_t zone, int streak)
{
    static const kfb_pet_touch_t map[] = {KFB_PET_TOUCH_BODY, KFB_PET_TOUCH_HEAD, KFB_PET_TOUCH_NOSE,
                                          KFB_PET_TOUCH_CHEEK};
    kfb_pet_on_touch(streak == 0 ? KFB_PET_TOUCH_HOLD : map[zone], streak);
}

static void tick_cb(lv_timer_t *t)
{
    (void)t;
    update_clock();
    update_status();
    kfb_pet_tick();
    update_bubble();
    update_mood();
    s_force_redraw = false;
    /* A notification was shown (e.g. countdown finished): the Kanguru reacts
     * the next time the home screen is visible. */
    if (lv_screen_active() == s_scr && kfb_notify_take_kanguru()) {
        kfb_kanguru_play(KFB_KG_REACT_HOLD);
    }
}

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, "");
    return l;
}

void kfb_home_create(void)
{
    if (s_scr || !kfb_display_lock(1000)) {
        return;
    }
    kfb_anim_init(KFB_ANIM_FPS_NORMAL);

    s_scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s_scr, lv_color_hex(KFB_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(s_scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);

    s_wifi = make_label(s_scr, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED);
    lv_label_set_text(s_wifi, LV_SYMBOL_WIFI);
    lv_obj_align(s_wifi, LV_ALIGN_TOP_MID, -34, STATUS_Y);

    s_bat = make_label(s_scr, &kfb_font_ui_14, KFB_COLOR_TEXT);
    lv_obj_align(s_bat, LV_ALIGN_TOP_MID, 14, STATUS_Y);

    s_clock = make_label(s_scr, &kfb_font_clock_52, KFB_COLOR_TEXT);
    lv_label_set_text(s_clock, "--:--");
    lv_obj_align(s_clock, LV_ALIGN_TOP_MID, 0, CLOCK_Y);

    s_date = make_label(s_scr, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED);
    lv_obj_align(s_date, LV_ALIGN_TOP_MID, 0, DATE_Y);

    lv_obj_t *kg = kfb_kanguru_create(s_scr);
    lv_obj_align(kg, LV_ALIGN_BOTTOM_MID, 0, -KANGURU_BOTTOM_GAP);
    kfb_kanguru_set_touch_cb(kanguru_touched);

    /* Speech bubble by the Kanguru's right ear: "!" when today's fact and
     * song are new, a quiet "…" afterwards. The hit area is larger than the
     * bubble (fingers). */
    s_bubble = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_bubble);
    lv_obj_set_size(s_bubble, 26, 22);
    lv_obj_set_style_radius(s_bubble, 11, 0);
    lv_obj_set_style_bg_opa(s_bubble, LV_OPA_COVER, 0);
    lv_obj_set_ext_click_area(s_bubble, 12);
    lv_obj_set_style_transform_pivot_x(s_bubble, 4, 0);
    lv_obj_set_style_transform_pivot_y(s_bubble, 22, 0);
    lv_obj_align(s_bubble, LV_ALIGN_TOP_MID, 46, BUBBLE_Y);
    lv_obj_remove_flag(s_bubble, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_bubble, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(s_bubble, bubble_clicked, LV_EVENT_SHORT_CLICKED, NULL);
    s_bubble_mark = make_label(s_bubble, &kfb_font_ui_14, KFB_COLOR_BG);
    lv_obj_center(s_bubble_mark);
    /* little tail pointing at the ear */
    lv_obj_t *tail = lv_obj_create(s_bubble);
    lv_obj_remove_style_all(tail);
    lv_obj_set_size(tail, 7, 7);
    lv_obj_set_style_radius(tail, 3, 0);
    lv_obj_set_style_bg_opa(tail, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(tail, lv_color_hex(KFB_COLOR_ACCENT), 0);
    lv_obj_add_flag(tail, LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_FLOATING);
    lv_obj_set_pos(tail, -2, 17);
    lv_obj_remove_flag(tail, LV_OBJ_FLAG_CLICKABLE);

    s_force_redraw = true;
    tick_cb(NULL);
    lv_timer_create(tick_cb, 1000, NULL);

    kfb_display_unlock();
}

void kfb_home_show(void)
{
    if (!s_scr || !kfb_display_lock(1000)) {
        return;
    }
    lv_screen_load(s_scr);
    kfb_display_unlock();
}

void kfb_home_set_auto_mood(bool on)
{
    s_auto_mood = on;
}

void kfb_home_refresh(void)
{
    s_force_redraw = true; /* picked up by the next 1 s tick */
}

lv_obj_t *kfb_home_screen(void)
{
    return s_scr;
}
