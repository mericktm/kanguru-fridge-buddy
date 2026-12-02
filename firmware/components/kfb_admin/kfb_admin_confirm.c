/* Device confirmation for panel operations (spec 14.2): a card over every
 * screen, "hold for 2 seconds" ring, 30 s countdown, Reject button. The
 * screen wakes for it. Also the progress card for update / restore. */
#include <stdio.h>
#include <string.h>
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "kfb_admin_priv.h"
#include "kfb_display.h"
#include "kfb_i18n.h"
#include "kfb_kanguru.h"
#include "kfb_power.h"
#include "kfb_ui.h"
#include "lvgl.h"

#define HOLD_MS     2000
#define WINDOW_S    30
#define TAKE_S      60

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static struct {
    uint32_t id;
    char action[12];
    kfb_confirm_state_t state;
    int64_t until_us;        /* pending: deadline; approved: last moment to use it */
} s;

/* LVGL objects (LVGL task / lock) */
static lv_obj_t *s_card, *s_arc, *s_count, *s_hold;
static lv_timer_t *s_timer;
static uint32_t s_press_at;

static lv_obj_t *s_prog, *s_prog_title, *s_prog_stage, *s_prog_bar, *s_prog_pct;

static bool tr(void)
{
    return kfb_i18n_lang() == KFB_LANG_TR;
}

const char *kfb_admin_confirm_state_str(kfb_confirm_state_t st)
{
    static const char *const n[] = {"none", "pending", "approved", "denied", "expired", "used"};
    return n[st <= KFB_CF_USED ? st : 0];
}

static void close_card(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    if (s_card) {
        lv_obj_delete(s_card);
        s_card = NULL;
    }
}

static void finish(kfb_confirm_state_t st)
{
    portENTER_CRITICAL(&s_mux);
    if (s.state == KFB_CF_PENDING) {
        s.state = st;
        s.until_us = esp_timer_get_time() + (int64_t)TAKE_S * 1000000;
    }
    portEXIT_CRITICAL(&s_mux);
}

static void close_async(void *arg)
{
    (void)arg;
    close_card();
}

static void tick(lv_timer_t *t)
{
    (void)t;
    int64_t now = esp_timer_get_time();
    kfb_confirm_state_t st;
    int64_t until;
    portENTER_CRITICAL(&s_mux);
    st = s.state;
    until = s.until_us;
    portEXIT_CRITICAL(&s_mux);
    if (st != KFB_CF_PENDING) {
        close_card();
        return;
    }
    if (now >= until) {
        finish(KFB_CF_EXPIRED);   /* 30 s without a decision: cancelled */
        close_card();
        return;
    }
    lv_label_set_text_fmt(s_count, "%d", (int)((until - now) / 1000000) + 1);
    if (s_press_at && lv_obj_has_state(s_hold, LV_STATE_PRESSED)) {
        uint32_t held = lv_tick_elaps(s_press_at);
        lv_arc_set_value(s_arc, (int32_t)(held * 100 / HOLD_MS));
        if (held >= HOLD_MS) {
            finish(KFB_CF_APPROVED);
            lv_async_call(close_async, NULL);
        }
    } else {
        s_press_at = 0;
        lv_arc_set_value(s_arc, 0);
    }
}

static void on_press(lv_event_t *e)
{
    (void)e;
    s_press_at = lv_tick_get();
}

static void on_reject(lv_event_t *e)
{
    (void)e;
    finish(KFB_CF_DENIED);
    lv_async_call(close_async, NULL);
}

static void open_card(const char *what)
{
    close_card();
    s_card = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_card);
    lv_obj_set_size(s_card, 240, 240);
    lv_obj_set_style_bg_color(s_card, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_card, LV_OPA_COVER, 0);
    lv_obj_add_flag(s_card, LV_OBJ_FLAG_CLICKABLE);   /* nothing below reacts meanwhile */
    lv_obj_remove_flag(s_card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *t = lv_label_create(s_card);
    lv_obj_set_style_text_font(t, &kfb_font_ui_14, 0);
    lv_obj_set_style_text_color(t, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
    lv_label_set_text(t, tr() ? "Yönetim paneli istiyor:" : "The admin panel asks for:");
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 26);
    lv_obj_t *w = lv_label_create(s_card);
    lv_obj_set_style_text_font(w, &kfb_font_ui_18, 0);
    lv_obj_set_style_text_color(w, lv_color_hex(KFB_COLOR_WARN), 0);
    lv_label_set_text(w, what);
    lv_obj_align(w, LV_ALIGN_TOP_MID, 0, 46);

    /* hold button with a progress ring */
    s_arc = lv_arc_create(s_card);
    lv_obj_set_size(s_arc, 104, 104);
    lv_arc_set_rotation(s_arc, 270);
    lv_arc_set_bg_angles(s_arc, 0, 360);
    lv_arc_set_range(s_arc, 0, 100);
    lv_arc_set_value(s_arc, 0);
    lv_obj_remove_style(s_arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(s_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(s_arc, 6, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_arc, 6, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_arc, lv_color_hex(0x1A2428), LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_arc, lv_color_hex(KFB_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_align(s_arc, LV_ALIGN_CENTER, 0, 10);
    s_hold = lv_button_create(s_card);
    lv_obj_set_size(s_hold, 84, 84);
    lv_obj_set_style_radius(s_hold, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_hold, lv_color_hex(0x1C2A30), 0);
    lv_obj_set_style_bg_color(s_hold, lv_color_hex(0x1C3A3A), LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(s_hold, 0, 0);
    lv_obj_align(s_hold, LV_ALIGN_CENTER, 0, 10);
    lv_obj_add_event_cb(s_hold, on_press, LV_EVENT_PRESSED, NULL);
    lv_obj_t *hl = lv_label_create(s_hold);
    lv_obj_set_style_text_font(hl, &kfb_font_ui_14, 0);
    lv_obj_set_style_text_align(hl, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(hl, tr() ? "2 sn\nbasılı tut" : "Hold\n2 s");
    lv_obj_center(hl);

    s_count = lv_label_create(s_card);
    lv_obj_set_style_text_font(s_count, &kfb_font_ui_14, 0);
    lv_obj_set_style_text_color(s_count, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
    lv_obj_align(s_count, LV_ALIGN_CENTER, 74, 10);

    lv_obj_t *rej = lv_button_create(s_card);
    lv_obj_set_size(rej, 96, 30);
    lv_obj_set_style_radius(rej, 15, 0);
    lv_obj_set_style_bg_color(rej, lv_color_hex(0x1C2A30), 0);
    lv_obj_set_style_shadow_width(rej, 0, 0);
    lv_obj_align(rej, LV_ALIGN_BOTTOM_MID, 0, -16);
    lv_obj_add_event_cb(rej, on_reject, LV_EVENT_CLICKED, NULL);
    lv_obj_t *rl = lv_label_create(rej);
    lv_obj_set_style_text_font(rl, &kfb_font_ui_14, 0);
    lv_label_set_text(rl, tr() ? "Reddet" : "Reject");
    lv_obj_center(rl);

    s_press_at = 0;
    s_timer = lv_timer_create(tick, 100, NULL);
    tick(NULL);
}

uint32_t kfb_admin_confirm_request(const char *what, const char *action)
{
    int64_t now = esp_timer_get_time();
    uint32_t id = 0;
    portENTER_CRITICAL(&s_mux);
    bool busy = s.state == KFB_CF_PENDING && now < s.until_us;
    if (!busy) {
        do {
            id = esp_random() & 0x7FFFFFFF;
        } while (id == 0);
        s.id = id;
        strlcpy(s.action, action, sizeof(s.action));
        s.state = KFB_CF_PENDING;
        s.until_us = now + (int64_t)WINDOW_S * 1000000;
    }
    portEXIT_CRITICAL(&s_mux);
    if (busy) {
        return 0;
    }
    kfb_power_wake();   /* the user has to see it */
    if (kfb_display_lock(1000)) {
        open_card(what);
        kfb_display_unlock();
    }
    return id;
}

kfb_confirm_state_t kfb_admin_confirm_state(uint32_t id)
{
    kfb_confirm_state_t st = KFB_CF_NONE;
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_mux);
    if (id && id == s.id) {
        if (s.state == KFB_CF_PENDING && now >= s.until_us) {
            s.state = KFB_CF_EXPIRED;
        }
        st = s.state;
    }
    portEXIT_CRITICAL(&s_mux);
    return st;
}

bool kfb_admin_confirm_take(uint32_t id, const char *action)
{
    bool ok = false;
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_mux);
    if (id && id == s.id && s.state == KFB_CF_APPROVED && now < s.until_us && !strcmp(s.action, action)) {
        s.state = KFB_CF_USED;   /* single use */
        ok = true;
    }
    portEXIT_CRITICAL(&s_mux);
    return ok;
}

/* ---------------- progress card ---------------- */

void kfb_admin_progress_show(const char *title, const char *stage, int percent)
{
    kfb_power_wake();   /* keep the screen on while it runs */
    if (!kfb_display_lock(500)) {
        return;
    }
    if (!s_prog) {
        s_prog = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(s_prog);
        lv_obj_set_size(s_prog, 240, 240);
        lv_obj_set_style_bg_color(s_prog, lv_color_hex(KFB_COLOR_BG), 0);
        lv_obj_set_style_bg_opa(s_prog, LV_OPA_COVER, 0);
        lv_obj_add_flag(s_prog, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(s_prog, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *kg = kfb_kanguru_loader_create(s_prog, 64);
        lv_obj_align(kg, LV_ALIGN_TOP_MID, 0, 28);
        s_prog_title = lv_label_create(s_prog);
        lv_obj_set_style_text_font(s_prog_title, &kfb_font_ui_18, 0);
        lv_obj_set_style_text_color(s_prog_title, lv_color_hex(KFB_COLOR_ACCENT), 0);
        lv_obj_align(s_prog_title, LV_ALIGN_TOP_MID, 0, 100);
        s_prog_bar = lv_bar_create(s_prog);
        lv_obj_set_size(s_prog_bar, 160, 10);
        lv_bar_set_range(s_prog_bar, 0, 100);
        lv_obj_set_style_bg_color(s_prog_bar, lv_color_hex(0x1A2428), 0);
        lv_obj_set_style_bg_color(s_prog_bar, lv_color_hex(KFB_COLOR_ACCENT), LV_PART_INDICATOR);
        lv_obj_align(s_prog_bar, LV_ALIGN_TOP_MID, 0, 134);
        s_prog_pct = lv_label_create(s_prog);
        lv_obj_set_style_text_font(s_prog_pct, &kfb_font_ui_18, 0);
        lv_obj_set_style_text_color(s_prog_pct, lv_color_hex(KFB_COLOR_TEXT), 0);
        lv_obj_align(s_prog_pct, LV_ALIGN_TOP_MID, 0, 150);
        s_prog_stage = lv_label_create(s_prog);
        lv_obj_set_style_text_font(s_prog_stage, &kfb_font_ui_14, 0);
        lv_obj_set_style_text_color(s_prog_stage, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
        lv_obj_set_width(s_prog_stage, 180);
        lv_obj_set_style_text_align(s_prog_stage, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(s_prog_stage, LV_LABEL_LONG_WRAP);
        lv_obj_align(s_prog_stage, LV_ALIGN_TOP_MID, 0, 178);
    }
    lv_label_set_text(s_prog_title, title);
    lv_label_set_text(s_prog_stage, stage);
    if (percent >= 0) {
        lv_obj_remove_flag(s_prog_bar, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_prog_pct, LV_OBJ_FLAG_HIDDEN);
        lv_bar_set_value(s_prog_bar, percent, LV_ANIM_OFF);
        lv_label_set_text_fmt(s_prog_pct, tr() ? "%%%d" : "%d%%", percent);
    } else {
        lv_obj_add_flag(s_prog_bar, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_prog_pct, LV_OBJ_FLAG_HIDDEN);
    }
    kfb_display_unlock();
}

void kfb_admin_progress_hide(void)
{
    if (!kfb_display_lock(500)) {
        return;
    }
    if (s_prog) {
        lv_obj_delete(s_prog);
        s_prog = NULL;
    }
    kfb_display_unlock();
}
