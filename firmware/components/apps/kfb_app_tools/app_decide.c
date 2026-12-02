/* Karar (decision): a yes / no wheel (owner's decision 23.11.2026: no coin,
 * no dice, no extra animation, no shaking). Tap: the result is chosen
 * first (hardware RNG), then the wheel turns for about one second and stops
 * with the winning half under the pointer at the top. No sound.
 *
 * The wheel is two arcs whose angles move (no object transforms, so no
 * extra layer memory); the labels follow on a circle. */
#include <math.h>
#include <stdio.h>
#include "esp_random.h"
#include "kfb_app_tools.h"
#include "kfb_gesture.h"
#include "tui.h"

#define CX       120
#define CY       126
#define R        82            /* outer radius */
#define SPIN_MS  1000

static lv_obj_t *s_arc[2], *s_word[2], *s_hub, *s_result, *s_hint;
static int32_t s_angle;        /* degrees: 0 = YES centred under the pointer */
static bool s_spinning;
static int s_winner = -1;      /* 0 yes, 1 no */
static uint32_t s_count[2];

static const uint32_t k_color[2] = {KFB_COLOR_ACCENT, KFB_COLOR_WARN};

static void place(int32_t a)
{
    s_angle = a;
    /* YES spans 180..360 at a = 0 (the upper half, LVGL angles go clockwise
     * from 3 o'clock); NO is the other half. */
    for (int i = 0; i < 2; i++) {
        int32_t start = ((i == 0 ? 180 : 0) + a) % 360;
        if (start < 0) {
            start += 360;
        }
        lv_arc_set_angles(s_arc[i], (lv_value_precise_t)start, (lv_value_precise_t)((start + 180) % 360));
        float mid = (float)((i == 0 ? 270 : 90) + a) * 3.14159265f / 180.0f;
        int x = CX + (int)lroundf(cosf(mid) * (R * 0.62f));
        int y = CY + (int)lroundf(sinf(mid) * (R * 0.62f));
        lv_obj_set_pos(s_word[i], x - lv_obj_get_width(s_word[i]) / 2, y - lv_obj_get_height(s_word[i]) / 2);
    }
}

static void anim_cb(void *var, int32_t v)
{
    (void)var;
    place(v);
}

static void show_result(void)
{
    for (int i = 0; i < 2; i++) {
        bool win = s_winner < 0 || i == s_winner;
        lv_obj_set_style_arc_opa(s_arc[i], win ? LV_OPA_COVER : LV_OPA_30, LV_PART_INDICATOR);
        lv_obj_set_style_text_opa(s_word[i], win ? LV_OPA_COVER : LV_OPA_40, 0);
    }
    if (s_winner < 0) {
        lv_label_set_text(s_result, "?");
        lv_obj_set_style_text_color(s_result, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
        return;
    }
    lv_label_set_text(s_result, s_winner == 0 ? L("EVET", "YES") : L("HAYIR", "NO"));
    lv_obj_set_style_text_color(s_result, lv_color_hex(k_color[s_winner]), 0);
    char b[48];
    snprintf(b, sizeof(b), tui_tr() ? "Evet %lu · Hayır %lu" : "Yes %lu · No %lu", (unsigned long)s_count[0],
             (unsigned long)s_count[1]);
    lv_label_set_text(s_hint, b);
}

static void spin_done(lv_anim_t *a)
{
    (void)a;
    s_spinning = false;
    s_angle %= 360;
    s_count[s_winner]++;
    show_result();
}

static void on_tap(lv_event_t *e)
{
    (void)e;
    if (s_spinning || !kfb_gesture_last_was_tap()) {
        return;
    }
    s_spinning = true;
    s_winner = (int)(esp_random() & 1u);   /* decided before anything moves */
    /* stop with the winner's centre within +-55 degrees of the pointer */
    int32_t off = (int32_t)(esp_random() % 111u) - 55;
    int32_t target_mod = (s_winner == 0 ? 0 : 180) + off;
    int32_t base = s_angle - (s_angle % 360);
    int32_t target = base + 2 * 360 + ((target_mod % 360) + 360) % 360;
    int32_t from = s_angle;
    /* winner shown faded until it stops */
    int w = s_winner;
    s_winner = -1;
    show_result();
    s_winner = w;
    lv_label_set_text(s_hint, "");

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_hub);
    lv_anim_set_values(&a, from, target);
    lv_anim_set_duration(&a, SPIN_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, anim_cb);
    lv_anim_set_completed_cb(&a, spin_done);
    lv_anim_start(&a);
}

static void create(lv_obj_t *scr)
{
    s_spinning = false;
    s_winner = -1;
    lv_obj_t *t = tui_label(scr, &kfb_font_ui_18, KFB_COLOR_ACCENT, L("Karar", "Decide"));
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 12);

    for (int i = 0; i < 2; i++) {
        lv_obj_t *a = lv_arc_create(scr);
        lv_obj_set_size(a, R * 2, R * 2);
        lv_obj_set_pos(a, CX - R, CY - R);
        lv_obj_remove_style(a, NULL, LV_PART_KNOB);
        lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_arc_width(a, R, LV_PART_INDICATOR);   /* a full half disc */
        lv_obj_set_style_arc_rounded(a, false, LV_PART_INDICATOR);
        lv_obj_set_style_arc_color(a, lv_color_hex(k_color[i]), LV_PART_INDICATOR);
        lv_arc_set_bg_angles(a, 0, 360);
        lv_arc_set_mode(a, LV_ARC_MODE_NORMAL);
        s_arc[i] = a;
    }
    for (int i = 0; i < 2; i++) {
        s_word[i] = tui_label(scr, &kfb_font_ui_18, KFB_COLOR_BG, i == 0 ? L("EVET", "YES") : L("HAYIR", "NO"));
        lv_obj_update_layout(s_word[i]);
    }
    /* hub with the result */
    s_hub = lv_obj_create(scr);
    lv_obj_remove_style_all(s_hub);
    lv_obj_set_size(s_hub, 70, 70);
    lv_obj_set_pos(s_hub, CX - 35, CY - 35);
    lv_obj_set_style_radius(s_hub, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_hub, lv_color_hex(KFB_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(s_hub, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_hub, 3, 0);
    lv_obj_set_style_border_color(s_hub, lv_color_hex(0x1A2428), 0);
    lv_obj_remove_flag(s_hub, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    s_result = tui_label(s_hub, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "?");
    lv_obj_center(s_result);

    /* pointer at the top: a small bar and a dot */
    lv_obj_t *p = lv_obj_create(scr);
    lv_obj_remove_style_all(p);
    lv_obj_set_size(p, 6, 14);
    lv_obj_set_style_radius(p, 3, 0);
    lv_obj_set_style_bg_color(p, lv_color_hex(KFB_COLOR_TEXT), 0);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
    lv_obj_set_pos(p, CX - 3, CY - R - 8);
    lv_obj_remove_flag(p, LV_OBJ_FLAG_CLICKABLE);

    s_hint = tui_label(scr, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, L("Dokun: çevir", "Tap to spin"));
    lv_obj_align(s_hint, LV_ALIGN_BOTTOM_MID, 0, -12);

    lv_obj_add_event_cb(scr, on_tap, LV_EVENT_SHORT_CLICKED, NULL);
    place(s_angle % 360);
    show_result();
    if (s_count[0] + s_count[1] == 0) {
        lv_label_set_text(s_hint, L("Dokun: çevir", "Tap to spin"));
    }
}

static void destroy(void)
{
    lv_anim_delete(s_hub, NULL);
    s_spinning = false;
}

const kfb_app_t kfb_app_decision = {
    .id = "decision",
    .name_tr = "Karar",
    .name_en = "Decide",
    .icon = KFB_ICON_DICE,
    .create = create,
    .destroy = destroy,
};
