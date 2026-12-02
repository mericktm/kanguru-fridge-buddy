#include "kfb_app_touchcal.h"

#include <stdio.h>
#include <stdlib.h>
#include "esp_log.h"
#include "kfb_app.h"
#include "kfb_i18n.h"
#include "kfb_ui.h"

static const char *TAG = "touchcal";

#define TARGETS   5
#define TARGET_D  36

static const int16_t TX[TARGETS] = {120, 120, 200, 120, 40};
static const int16_t TY[TARGETS] = {120, 40, 120, 200, 120};

static struct {
    lv_obj_t *target;
    lv_obj_t *info;
    int step;
    int err_sum;
    int err_max;
} s;

static void show_step(void)
{
    if (s.step < TARGETS) {
        lv_obj_set_pos(s.target, TX[s.step] - TARGET_D / 2, TY[s.step] - TARGET_D / 2);
        lv_label_set_text_fmt(s.info, "%s  %d/%d", kfb_tr(KFB_STR_TAP_TARGET), s.step + 1, TARGETS);
    } else {
        lv_obj_add_flag(s.target, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text_fmt(s.info, "%s\navg %d px  max %d px", kfb_tr(KFB_STR_DONE), s.err_sum / TARGETS, s.err_max);
        ESP_LOGI(TAG, "result: average error %d px, worst %d px", s.err_sum / TARGETS, s.err_max);
    }
}

static void create(lv_obj_t *scr)
{
    s.step = 0;
    s.err_sum = 0;
    s.err_max = 0;

    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, kfb_tr(KFB_STR_TOUCH_TEST));
    lv_obj_set_style_text_font(title, &kfb_font_ui_14, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 70);

    s.info = lv_label_create(scr);
    lv_obj_set_style_text_font(s.info, &kfb_font_ui_14, 0);
    lv_obj_set_style_text_color(s.info, lv_color_hex(KFB_COLOR_TEXT), 0);
    lv_obj_set_style_text_align(s.info, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s.info, LV_ALIGN_CENTER, 0, 40);

    s.target = kfb_icon_create(scr, KFB_ICON_TARGET, TARGET_D, lv_color_hex(KFB_COLOR_ACCENT));
    show_step();
}

static bool on_gesture(const kfb_gesture_t *g)
{
    if (g->type != KFB_GESTURE_TAP || s.step >= TARGETS) {
        return false;
    }
    int dx = g->x - TX[s.step], dy = g->y - TY[s.step];
    int err = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    s.err_sum += err;
    if (err > s.err_max) {
        s.err_max = err;
    }
    ESP_LOGI(TAG, "target %d at (%d,%d): touch (%d,%d), error dx %d dy %d", s.step + 1, TX[s.step], TY[s.step],
             g->x, g->y, dx, dy);
    s.step++;
    show_step();
    return true;
}

static const kfb_app_t s_app = {
    .id = "touchcal",
    .name_tr = "Dokunma testi",
    .name_en = "Touch test",
    .icon = KFB_ICON_TARGET,
    .flags = KFB_APP_HIDDEN,
    .create = create,
    .on_gesture = on_gesture,
};

void kfb_app_touchcal_register(void)
{
    kfb_app_register(&s_app);
}
