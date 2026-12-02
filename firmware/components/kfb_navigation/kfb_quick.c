/*
 * Quick settings: a rounded card that slides down over any screen
 * (top-edge swipe down). Wi-Fi on/off, power saver, brightness, time and
 * battery. Swipe up or tap outside the card to close.
 */
#include <stdio.h>
#include <time.h>
#include "kfb_anim.h"
#include "kfb_battery.h"
#include "kfb_core.h"
#include "kfb_display.h"
#include "kfb_i18n.h"
#include "kfb_nav.h"
#include "kfb_nav_priv.h"
#include "kfb_net.h"
#include "kfb_storage.h"
#include "kfb_ui.h"

#define CFG_NS        "kfb_cfg"
#define KEY_BRIGHT    "bright"
#define KEY_SAVER     "saver"
#define SAVER_BL_CAP  40
#define CARD_W        204
#define CARD_H        156
#define SLIDE_MS      180

static lv_obj_t *s_backdrop;
static lv_obj_t *s_card;
static uint8_t s_bright = 80;
static bool s_saver;
static bool s_auto_saver;      /* battery <= 15 %: not saved, the user's choice stays */
static uint8_t s_cap = 100;    /* critical battery / charging night light */
static bool s_closing;

static void apply(void)
{
    bool saver = s_saver || s_auto_saver;
    uint8_t bl = s_bright;
    if (saver && bl > SAVER_BL_CAP) {
        bl = SAVER_BL_CAP;
    }
    if (bl > s_cap) {
        bl = s_cap;
    }
    if (!kfb_display_is_sleeping()) {
        kfb_backlight_set(bl);
    }
    kfb_anim_set_fps(saver ? KFB_ANIM_FPS_SAVER : KFB_ANIM_FPS_NORMAL);
}

void kfb_quick_reapply(void)
{
    apply();
}

void kfb_quick_set_auto_saver(bool on)
{
    s_auto_saver = on;
    apply();
}

bool kfb_quick_saver_active(void)
{
    return s_saver || s_auto_saver;
}

void kfb_quick_set_cap(uint8_t percent)
{
    s_cap = percent < 5 ? 5 : percent > 100 ? 100 : percent;
    apply();
}

void kfb_quick_apply_saved(void)
{
    uint32_t v;
    if (kfb_nvs_get_u32(CFG_NS, KEY_BRIGHT, &v) == ESP_OK && v >= 5 && v <= 100) {
        s_bright = (uint8_t)v;
    }
    if (kfb_nvs_get_u32(CFG_NS, KEY_SAVER, &v) == ESP_OK) {
        s_saver = v != 0;
    }
    apply();
}

uint8_t kfb_quick_brightness(void)
{
    return s_bright;
}

bool kfb_quick_saver(void)
{
    return s_saver;
}

void kfb_quick_set_brightness(uint8_t percent)
{
    s_bright = percent < 5 ? 5 : percent > 100 ? 100 : percent;
    apply();
    kfb_nvs_set_u32(CFG_NS, KEY_BRIGHT, s_bright);
}

void kfb_quick_set_saver(bool on)
{
    s_saver = on;
    apply();
    kfb_nvs_set_u32(CFG_NS, KEY_SAVER, on ? 1 : 0);
}

/* ---------------- widgets ---------------- */

static void on_wifi(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    kfb_net_set_enabled(lv_obj_has_state(btn, LV_STATE_CHECKED));
}

static void on_saver(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    s_saver = lv_obj_has_state(btn, LV_STATE_CHECKED);
    apply();
    kfb_nvs_set_u32(CFG_NS, KEY_SAVER, s_saver ? 1 : 0);
}

static void on_slider(lv_event_t *e)
{
    lv_obj_t *sl = lv_event_get_target(e);
    s_bright = (uint8_t)lv_slider_get_value(sl);
    apply();
    if (lv_event_get_code(e) == LV_EVENT_RELEASED) {
        kfb_nvs_set_u32(CFG_NS, KEY_BRIGHT, s_bright);   /* write flash once, on release */
    }
}

static void on_backdrop(lv_event_t *e)
{
    if (lv_event_get_target(e) == s_backdrop) {
        kfb_quick_close_internal();
    }
}

static lv_obj_t *toggle(lv_obj_t *parent, const char *symbol, const char *text, bool on, lv_event_cb_t cb)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, 88, 44);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CHECKABLE);
    lv_obj_set_style_radius(b, 22, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x22303A), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(KFB_COLOR_ACCENT), LV_STATE_CHECKED);
    if (on) {
        lv_obj_add_state(b, LV_STATE_CHECKED);
    }
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text_fmt(l, "%s %s", symbol, text);
    lv_obj_set_style_text_font(l, &kfb_font_ui_14, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(KFB_COLOR_TEXT), 0);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, cb, LV_EVENT_VALUE_CHANGED, NULL);
    return b;
}

static void card_y_exec(void *var, int32_t v)
{
    lv_obj_set_style_translate_y((lv_obj_t *)var, v, 0);
}

static void closed(lv_anim_t *a)
{
    (void)a;
    if (s_backdrop) {
        lv_obj_delete_async(s_backdrop);
        s_backdrop = NULL;
        s_card = NULL;
    }
    s_closing = false;
}

void kfb_quick_open_internal(void)
{
    if (s_backdrop) {
        return;
    }
    s_backdrop = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_backdrop);
    lv_obj_set_size(s_backdrop, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_backdrop, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_backdrop, LV_OPA_60, 0);
    lv_obj_remove_flag(s_backdrop, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_backdrop, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_backdrop, on_backdrop, LV_EVENT_CLICKED, NULL);

    s_card = lv_obj_create(s_backdrop);
    lv_obj_remove_style_all(s_card);
    lv_obj_set_size(s_card, CARD_W, CARD_H);
    lv_obj_align(s_card, LV_ALIGN_CENTER, 0, -4);
    lv_obj_set_style_radius(s_card, 28, 0);
    lv_obj_set_style_bg_color(s_card, lv_color_hex(0x11181D), 0);
    lv_obj_set_style_bg_opa(s_card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_card, 1, 0);
    lv_obj_set_style_border_color(s_card, lv_color_hex(0x22303A), 0);
    lv_obj_remove_flag(s_card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_card, LV_OBJ_FLAG_CLICKABLE);   /* taps on the card do not close it */

    /* Row 1: time and battery */
    char clock[8] = "--:--";
    time_t now = time(NULL);
    if (now > 1700000000) {
        struct tm t;
        localtime_r(&now, &t);
        snprintf(clock, sizeof(clock), "%02d:%02d", t.tm_hour, t.tm_min);
    }
    kfb_status_t st;
    kfb_status_get(&st);
    char pct[12];
    kfb_i18n_format_percent(st.bat_known ? st.bat_pct : -1, pct, sizeof(pct));

    lv_obj_t *time_l = lv_label_create(s_card);
    lv_label_set_text(time_l, clock);
    lv_obj_set_style_text_font(time_l, &kfb_font_ui_18, 0);
    lv_obj_set_style_text_color(time_l, lv_color_hex(KFB_COLOR_TEXT), 0);
    lv_obj_align(time_l, LV_ALIGN_TOP_LEFT, 22, 14);

    lv_obj_t *bat_l = lv_label_create(s_card);
    lv_label_set_text_fmt(bat_l, "%s %s", LV_SYMBOL_BATTERY_3, pct);
    lv_obj_set_style_text_font(bat_l, &kfb_font_ui_14, 0);
    lv_obj_set_style_text_color(bat_l, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
    lv_obj_align(bat_l, LV_ALIGN_TOP_RIGHT, -22, 17);

    /* Row 2: toggles */
    lv_obj_t *wifi = toggle(s_card, LV_SYMBOL_WIFI, kfb_tr(KFB_STR_WIFI), kfb_net_enabled(), on_wifi);
    lv_obj_align(wifi, LV_ALIGN_TOP_LEFT, 10, 46);
    lv_obj_t *saver = toggle(s_card, LV_SYMBOL_BATTERY_1, kfb_tr(KFB_STR_SAVER), s_saver, on_saver);
    lv_obj_align(saver, LV_ALIGN_TOP_RIGHT, -10, 46);

    /* Row 3: brightness */
    lv_obj_t *bl = lv_label_create(s_card);
    lv_label_set_text(bl, kfb_tr(KFB_STR_BRIGHTNESS));
    lv_obj_set_style_text_font(bl, &kfb_font_ui_14, 0);
    lv_obj_set_style_text_color(bl, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
    lv_obj_align(bl, LV_ALIGN_TOP_MID, 0, 98);

    lv_obj_t *sl = lv_slider_create(s_card);
    lv_obj_set_size(sl, 150, 8);
    lv_slider_set_range(sl, 5, 100);
    lv_slider_set_value(sl, s_bright, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(sl, lv_color_hex(0x22303A), LV_PART_MAIN);
    lv_obj_set_style_bg_color(sl, lv_color_hex(KFB_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sl, lv_color_hex(KFB_COLOR_TEXT), LV_PART_KNOB);
    lv_obj_align(sl, LV_ALIGN_TOP_MID, 0, 126);
    lv_obj_add_event_cb(sl, on_slider, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(sl, on_slider, LV_EVENT_RELEASED, NULL);

    /* Slide in from the top. */
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_card);
    lv_anim_set_values(&a, -200, 0);
    lv_anim_set_duration(&a, SLIDE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, card_y_exec);
    lv_anim_start(&a);
}

void kfb_quick_close_internal(void)
{
    if (!s_backdrop || s_closing) {
        return;
    }
    s_closing = true;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_card);
    lv_anim_set_values(&a, 0, -220);
    lv_anim_set_duration(&a, SLIDE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in);
    lv_anim_set_exec_cb(&a, card_y_exec);
    lv_anim_set_completed_cb(&a, closed);
    lv_anim_start(&a);
}

bool kfb_quick_is_open(void)
{
    return s_backdrop != NULL;
}

void kfb_quick_open(void)
{
    if (kfb_display_lock(500)) {
        kfb_quick_open_internal();
        kfb_display_unlock();
    }
}

void kfb_quick_close(void)
{
    if (kfb_display_lock(500)) {
        kfb_quick_close_internal();
        kfb_display_unlock();
    }
}
