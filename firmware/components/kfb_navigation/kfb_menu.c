/*
 * Circular app menu: three icons visible, the centre one selected and large,
 * previous on the left, next on the right. The list never ends: it wraps.
 * Preview: tools/preview/menu_preview.py
 */
#include <stdio.h>
#include "kfb_i18n.h"
#include "kfb_nav_priv.h"
#include "kfb_ui.h"

#define SLOT_Y        104
#define SLOT_DX       80      /* distance between slot centres */
#define CENTER_D      92
#define SIDE_D        56
#define CENTER_ICON   48
#define SIDE_ICON     28
#define NAME_Y        162
#define FAV_Y         188
#define COUNT_Y       210
#define SLIDE_MS      160
#define LAUNCH_MS     140

static lv_obj_t *s_scr;
static lv_obj_t *s_slot[3];          /* left, centre, right */
static lv_obj_t *s_name;
static lv_obj_t *s_fav;
static lv_obj_t *s_count;
static lv_obj_t *s_title;
static int s_index;
static bool s_sliding;
static int s_slide_dir;
static void (*s_launch_done)(const kfb_app_t *app);

static lv_obj_t *make_slot(int pos, const kfb_app_t *app)
{
    bool centre = pos == 1;
    int d = centre ? CENTER_D : SIDE_D;
    lv_obj_t *c = lv_obj_create(s_scr);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, d, d);
    lv_obj_set_pos(c, 120 + (pos - 1) * SLOT_DX - d / 2, SLOT_Y - d / 2);
    lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(c, centre ? 2 : 1, 0);
    lv_obj_set_style_border_color(c, lv_color_hex(centre ? KFB_COLOR_ACCENT : KFB_COLOR_TEXT_MUTED), 0);
    lv_obj_set_style_border_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(0x0E1418), 0);
    lv_obj_set_style_bg_opa(c, centre ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_transform_pivot_x(c, d / 2, 0);
    lv_obj_set_style_transform_pivot_y(c, d / 2, 0);
    if (app) {
        lv_obj_t *icon = kfb_icon_create(c, app->icon, centre ? CENTER_ICON : SIDE_ICON,
                                         lv_color_hex(centre ? KFB_COLOR_TEXT : KFB_COLOR_TEXT_MUTED));
        lv_obj_center(icon);
    }
    return c;
}

static void rebuild(void)
{
    int n = kfb_app_menu_count();
    for (int i = 0; i < 3; i++) {
        if (s_slot[i]) {
            lv_obj_delete(s_slot[i]);
            s_slot[i] = NULL;
        }
    }
    if (n == 0) {
        return;
    }
    s_slot[0] = make_slot(0, n > 1 ? kfb_app_menu_at(s_index - 1) : NULL);
    s_slot[2] = make_slot(2, n > 2 ? kfb_app_menu_at(s_index + 1) : NULL);
    s_slot[1] = make_slot(1, kfb_app_menu_at(s_index));   /* last: drawn on top */

    const kfb_app_t *cur = kfb_app_menu_at(s_index);
    lv_label_set_text(s_title, kfb_tr(KFB_STR_APPS));
    lv_label_set_text(s_name, kfb_app_name(cur));
    if (kfb_fav_is(cur)) {
        lv_label_set_text_fmt(s_fav, "%s %s", LV_SYMBOL_OK, kfb_tr(KFB_STR_FAVORITE));
        lv_obj_remove_flag(s_fav, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_fav, LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text_fmt(s_count, "%d / %d", s_index + 1, n);
}

static lv_obj_t *label(const lv_font_t *font, uint32_t color, int y)
{
    lv_obj_t *l = lv_label_create(s_scr);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, "");
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    return l;
}

lv_obj_t *kfb_menu_create(void)
{
    if (s_scr) {
        return s_scr;
    }
    s_scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s_scr, lv_color_hex(KFB_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(s_scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);

    s_title = label(&kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, 26);
    s_name = label(&kfb_font_ui_18, KFB_COLOR_TEXT, NAME_Y);
    s_fav = label(&kfb_font_ui_14, KFB_COLOR_ACCENT, FAV_Y);
    s_count = label(&kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, COUNT_Y);
    rebuild();
    return s_scr;
}

void kfb_menu_refresh(void)
{
    if (s_scr && !s_sliding) {
        rebuild();
    }
}

const kfb_app_t *kfb_menu_current(void)
{
    return kfb_app_menu_at(s_index);
}

void kfb_menu_select(const kfb_app_t *app)
{
    int i = kfb_app_menu_index_of(app);
    if (i >= 0) {
        s_index = i;
        kfb_menu_refresh();
    }
}

/* ---------------- rotation ---------------- */

static void slide_exec(void *var, int32_t v)
{
    (void)var;
    for (int i = 0; i < 3; i++) {
        if (s_slot[i]) {
            lv_obj_set_style_translate_x(s_slot[i], v, 0);
        }
    }
}

static void slide_done(lv_anim_t *a)
{
    (void)a;
    s_index += s_slide_dir;
    int n = kfb_app_menu_count();
    if (n > 0) {
        s_index = ((s_index % n) + n) % n;
    }
    s_sliding = false;
    rebuild();
}

void kfb_menu_rotate(int dir)
{
    if (!s_scr || s_sliding || kfb_app_menu_count() < 2 || dir == 0) {
        return;
    }
    s_sliding = true;
    s_slide_dir = dir > 0 ? 1 : -1;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_scr);
    lv_anim_set_values(&a, 0, -s_slide_dir * SLOT_DX);
    lv_anim_set_duration(&a, SLIDE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, slide_exec);
    lv_anim_set_completed_cb(&a, slide_done);
    lv_anim_start(&a);
}

/* ---------------- launch ---------------- */

static void zoom_exec(void *var, int32_t v)
{
    lv_obj_set_style_transform_scale((lv_obj_t *)var, v, 0);
}

static void zoom_done(lv_anim_t *a)
{
    (void)a;
    if (s_launch_done) {
        s_launch_done(kfb_menu_current());
    }
}

void kfb_menu_launch(void (*done)(const kfb_app_t *app))
{
    if (!s_slot[1] || s_sliding) {
        return;
    }
    s_launch_done = done;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_slot[1]);
    lv_anim_set_values(&a, 256, 320);     /* 256 = 100 % */
    lv_anim_set_duration(&a, LAUNCH_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, zoom_exec);
    lv_anim_set_completed_cb(&a, zoom_done);
    lv_anim_start(&a);
}

void kfb_menu_reset_zoom(void)
{
    if (s_slot[1]) {
        lv_obj_set_style_transform_scale(s_slot[1], 256, 0);
    }
}
