/* Charging screen (product spec 9.3): a large battery with a moving charge
 * band, the estimated percentage, the state and the Kanguru. Shown when USB
 * power arrives (and when the screen wakes while charging); a tap or any
 * navigation gesture leaves it, apps keep working while charging. It goes
 * back home when the cable is pulled. No temperature: the board has no
 * battery temperature sensor. */
#include <stdio.h>
#include <string.h>
#include "kfb_i18n.h"
#include "kfb_kanguru.h"
#include "kfb_nav.h"
#include "kfb_power.h"
#include "kfb_ui.h"
#include "lvgl.h"

#define BAT_W   62
#define BAT_H   104
#define WALL    4
#define INNER_H (BAT_H - 2 * WALL - 4)
#define BAT_X   (-54)
#define NUM_X   106

static lv_obj_t *s_scr, *s_title, *s_fill, *s_band, *s_pct, *s_unit, *s_note;
static lv_timer_t *s_timer;
static int s_phase;
static uint32_t s_shown_at;

static bool tr(void)
{
    return kfb_i18n_lang() == KFB_LANG_TR;
}

static lv_obj_t *box(lv_obj_t *parent, int w, int h, uint32_t color, int radius)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static void update(lv_timer_t *t)
{
    (void)t;
    if (lv_screen_active() != s_scr && lv_tick_elaps(s_shown_at) > 1000) {
        lv_timer_delete(s_timer);   /* left by a gesture: stop drawing */
        s_timer = NULL;
        return;
    }
    kfb_power_status_t p;
    kfb_power_get(&p);
    bool full = p.charge.full;
    int pct = p.percent < 0 ? 0 : p.percent > 100 ? 100 : p.percent;
    uint32_t color = full ? KFB_COLOR_OK : KFB_COLOR_ACCENT;

    int h = INNER_H * pct / 100;
    if (h < 4) {
        h = 4;
    }
    lv_obj_set_height(s_fill, h);
    lv_obj_align(s_fill, LV_ALIGN_BOTTOM_MID, 0, -2);
    lv_obj_set_style_bg_color(s_fill, lv_color_hex(color), 0);

    /* charge band: rises from the fill level to the top, 2 s per pass */
    if (!full && pct < 98) {
        s_phase = (s_phase + 1) % 25;
        int room = INNER_H - h;
        int bh = room * (s_phase + 1) / 25;
        lv_obj_remove_flag(s_band, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_height(s_band, bh > 2 ? bh : 2);
        lv_obj_align(s_band, LV_ALIGN_BOTTOM_MID, 0, -2 - h);
        lv_obj_set_style_bg_opa(s_band, (lv_opa_t)(LV_OPA_40 - s_phase * 3), 0);
    } else {
        lv_obj_add_flag(s_band, LV_OBJ_FLAG_HIDDEN);
    }

    if (p.percent >= 0) {
        lv_label_set_text_fmt(s_pct, "%d", pct);
    } else {
        lv_label_set_text(s_pct, "--");
    }
    /* "%63" in Turkish, "63%" in English, starting right of the battery */
    lv_obj_update_layout(s_pct);
    if (tr()) {
        lv_obj_align(s_unit, LV_ALIGN_LEFT_MID, NUM_X, -18);
        lv_obj_align(s_pct, LV_ALIGN_LEFT_MID, NUM_X + 15, -6);
    } else {
        lv_obj_align(s_pct, LV_ALIGN_LEFT_MID, NUM_X, -6);
        lv_obj_align_to(s_unit, s_pct, LV_ALIGN_OUT_RIGHT_TOP, 2, 8);
    }
    lv_obj_align_to(s_note, s_pct, LV_ALIGN_OUT_BOTTOM_MID, 0, -2);

    const char *title = !p.charge.battery ? (tr() ? "USB gücü" : "USB power")
                        : full            ? (tr() ? "Pil dolu" : "Battery full")
                                          : (tr() ? "Şarj ediliyor" : "Charging");
    if (strcmp(lv_label_get_text(s_title), title) != 0) {
        lv_label_set_text(s_title, title);
    }
    lv_obj_set_style_text_color(s_title, lv_color_hex(color), 0);
}

static void on_tap(lv_event_t *e)
{
    (void)e;
    kfb_nav_home();
}

static void build(void)
{
    s_scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s_scr, lv_color_hex(KFB_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(s_scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_scr, on_tap, LV_EVENT_SHORT_CLICKED, NULL);

    s_title = lv_label_create(s_scr);
    lv_obj_set_style_text_font(s_title, &kfb_font_ui_18, 0);
    lv_label_set_text(s_title, "");
    lv_obj_align(s_title, LV_ALIGN_TOP_MID, 0, 30);

    /* battery: outline, cap, fill, band, bolt */
    lv_obj_t *cap = box(s_scr, 24, 8, KFB_COLOR_TEXT_MUTED, 3);
    lv_obj_align(cap, LV_ALIGN_CENTER, BAT_X, -BAT_H / 2 - 2);
    lv_obj_t *bat = box(s_scr, BAT_W, BAT_H, KFB_COLOR_BG, 12);
    lv_obj_set_style_border_width(bat, WALL, 0);
    lv_obj_set_style_border_color(bat, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
    lv_obj_set_style_pad_all(bat, 0, 0);
    lv_obj_align(bat, LV_ALIGN_CENTER, BAT_X, 4);
    s_fill = box(bat, BAT_W - 2 * WALL - 4, 10, KFB_COLOR_ACCENT, 6);
    s_band = box(bat, BAT_W - 2 * WALL - 4, 10, KFB_COLOR_ACCENT, 6);
    lv_obj_t *bolt = lv_label_create(bat);
    lv_obj_set_style_text_font(bolt, &lv_font_montserrat_32, 0);
    lv_obj_set_style_text_color(bolt, lv_color_hex(KFB_COLOR_TEXT), 0);
    lv_label_set_text(bolt, LV_SYMBOL_CHARGE);
    lv_obj_center(bolt);

    s_pct = lv_label_create(s_scr);
    lv_obj_set_style_text_font(s_pct, &kfb_font_clock_52, 0);
    lv_obj_set_style_text_color(s_pct, lv_color_hex(KFB_COLOR_TEXT), 0);
    s_unit = lv_label_create(s_scr);
    lv_obj_set_style_text_font(s_unit, &kfb_font_ui_18, 0);
    lv_obj_set_style_text_color(s_unit, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
    lv_label_set_text(s_unit, "%");
    s_note = lv_label_create(s_scr);
    lv_obj_set_style_text_font(s_note, &kfb_font_ui_14, 0);
    lv_obj_set_style_text_color(s_note, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
    lv_label_set_text(s_note, tr() ? "tahmini" : "estimate");

    lv_obj_t *kg = kfb_kanguru_loader_create(s_scr, 44);
    lv_obj_align(kg, LV_ALIGN_BOTTOM_MID, 0, -12);
}

void kfb_charge_screen_show(void)
{
    if (!s_scr) {
        build();
    }
    lv_label_set_text(s_note, tr() ? "tahmini" : "estimate");
    s_phase = 0;
    s_shown_at = lv_tick_get();
    if (!s_timer) {
        s_timer = lv_timer_create(update, 80, NULL);
    }
    if (lv_screen_active() != s_scr) {
        kfb_nav_show_external(s_scr);
    }
    update(NULL);
}

void kfb_charge_screen_hide(void)
{
    if (s_scr && kfb_nav_showing_external(s_scr)) {
        kfb_nav_home();
    }
}

bool kfb_charge_screen_showing(void)
{
    return s_scr && lv_screen_active() == s_scr;
}
