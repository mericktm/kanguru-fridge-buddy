#include "tui.h"

#include <stdio.h>
#include <string.h>

lv_obj_t *tui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, text ? text : "");
    return l;
}

static void style_press(lv_obj_t *b, int w, int h)
{
    lv_obj_set_style_transform_pivot_x(b, w / 2, 0);
    lv_obj_set_style_transform_pivot_y(b, h / 2, 0);
    lv_obj_set_style_transform_scale(b, 276, LV_STATE_PRESSED);   /* +8 % */
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_shadow_width(b, 16, LV_STATE_PRESSED);        /* flash */
    lv_obj_set_style_shadow_color(b, lv_color_hex(KFB_COLOR_ACCENT), LV_STATE_PRESSED);
    lv_obj_set_style_shadow_opa(b, LV_OPA_70, LV_STATE_PRESSED);

    static const lv_style_prop_t props[] = {LV_STYLE_TRANSFORM_SCALE_X, LV_STYLE_TRANSFORM_SCALE_Y,
                                            LV_STYLE_SHADOW_WIDTH, 0};
    static lv_style_transition_dsc_t tr;
    static bool init;
    if (!init) {
        lv_style_transition_dsc_init(&tr, props, lv_anim_path_ease_out, 90, 0, NULL);
        init = true;
    }
    lv_obj_set_style_transition(b, &tr, 0);
    lv_obj_set_style_transition(b, &tr, LV_STATE_PRESSED);
}

lv_obj_t *tui_round_button(lv_obj_t *parent, int size, uint32_t bg, const char *symbol, lv_event_cb_t cb,
                           void *user)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, size, size);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_color(b, lv_color_lighten(lv_color_hex(bg), LV_OPA_30), LV_STATE_PRESSED);
    style_press(b, size, size);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, size >= 48 ? &lv_font_montserrat_20 : &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(bg == KFB_COLOR_ACCENT ? KFB_COLOR_BG : KFB_COLOR_TEXT), 0);
    lv_label_set_text(l, symbol);
    lv_obj_center(l);
    if (cb) {
        lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
    }
    return b;
}

lv_obj_t *tui_pill_button(lv_obj_t *parent, int w, int h, const char *text, lv_event_cb_t cb, void *user)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, h / 2, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x1C2A30), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x2A4048), LV_STATE_PRESSED);
    lv_obj_set_style_pad_all(b, 0, 0);
    style_press(b, w, h);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &kfb_font_ui_14, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(KFB_COLOR_TEXT), 0);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    if (cb) {
        lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
    }
    return b;
}

void tui_button_set_text(lv_obj_t *btn, const char *text)
{
    lv_obj_t *l = lv_obj_get_child(btn, 0);
    if (l && strcmp(lv_label_get_text(l), text) != 0) {
        lv_label_set_text(l, text);
    }
}

lv_obj_t *tui_ring(lv_obj_t *parent, uint32_t color)
{
    lv_obj_t *a = lv_arc_create(parent);
    lv_obj_set_size(a, 234, 234);
    lv_obj_center(a);
    lv_arc_set_rotation(a, 270);
    lv_arc_set_bg_angles(a, 0, 360);
    lv_arc_set_range(a, 0, 1000);
    lv_arc_set_value(a, 0);
    lv_obj_remove_style(a, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(a, 4, LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, 4, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(0x1A2428), LV_PART_MAIN);
    lv_obj_set_style_arc_color(a, lv_color_hex(color), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(a, true, LV_PART_INDICATOR);
    return a;
}

void tui_fmt_left(int64_t us, char *out, size_t cap)
{
    int64_t s = (us + 999999) / 1000000;
    if (s >= 100 * 60) {
        snprintf(out, cap, "%d:%02d:%02d", (int)(s / 3600), (int)(s / 60 % 60), (int)(s % 60));
    } else {
        snprintf(out, cap, "%02d:%02d", (int)(s / 60), (int)(s % 60));
    }
}
