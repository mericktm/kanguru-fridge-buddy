#include "kfb_test_screen.h"

#include <stdio.h>
#include <time.h>
#include "kfb_core.h"
#include "kfb_display.h"
#include "kfb_storage.h"
#include "kfb_touch.h"
#include "lvgl.h"

#define COLOR_BG      0x000000
#define COLOR_ACCENT  0x2EC4B6   /* turquoise */
#define COLOR_TEXT    0xFFFFFF
#define COLOR_MUTED   0x8A9BA8

static lv_obj_t *s_scr;
static lv_obj_t *s_info;
static lv_obj_t *s_fps_label;
static lv_obj_t *s_dot;
static lv_obj_t *s_square;

static volatile uint32_t s_frames;
static uint32_t s_fps;
static bool s_anim;
static int s_sq_x = -60;
static int s_sq_dx = 4;

static void on_render_ready(lv_event_t *e)
{
    (void)e;
    s_frames++;
}

static void fps_timer_cb(lv_timer_t *t)
{
    (void)t;
    s_fps = s_frames;
    s_frames = 0;
    lv_label_set_text_fmt(s_fps_label, "%lu fps", (unsigned long)s_fps);
}

static void anim_timer_cb(lv_timer_t *t)
{
    (void)t;
    if (!s_anim) {
        return;
    }
    s_sq_x += s_sq_dx;
    if (s_sq_x > 60 || s_sq_x < -60) {
        s_sq_dx = -s_sq_dx;
    }
    lv_obj_align(s_square, LV_ALIGN_CENTER, s_sq_x, 0);
}

static void info_timer_cb(lv_timer_t *t)
{
    (void)t;
    kfb_status_t st;
    kfb_status_get(&st);
    kfb_touch_state_t tp;
    kfb_touch_get(&tp);

    char clock[16] = "--:--:--";
    if (st.time_valid) {
        time_t now = time(NULL);
        struct tm tm_now;
        localtime_r(&now, &tm_now);
        strftime(clock, sizeof(clock), "%H:%M:%S", &tm_now);
    }

    char text[256];
    snprintf(text, sizeof(text),
             "%s\n"
             "BAT %lu mV%s\n"
             "IMU R %.1f  P %.1f\n"
             "TOUCH %d,%d  #%lu\n"
             "WIFI %s  %s",
             kfb_serial(),
             (unsigned long)st.bat_mv, st.bat_rising ? " (rising)" : "",
             st.roll_deg, st.pitch_deg,
             tp.x, tp.y, (unsigned long)tp.press_count,
             st.wifi_connected ? "on" : "off", clock);
    lv_label_set_text(s_info, text);

    if (tp.pressed) {
        lv_obj_set_pos(s_dot, tp.x - 8, tp.y - 8);
        lv_obj_remove_flag(s_dot, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_dot, LV_OBJ_FLAG_HIDDEN);
    }
}

static lv_obj_t *make_circle(lv_obj_t *parent, int size, uint32_t color)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, size, size);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

void kfb_test_screen_create(void)
{
    if (!kfb_display_lock(1000)) {
        return;
    }
    s_scr = lv_obj_create(NULL); /* own screen: shown with `ui test` */
    lv_obj_t *scr = s_scr;
    lv_obj_set_style_bg_color(scr, lv_color_hex(COLOR_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    /* Ring on the visible edge: shows whether the round panel is centred. */
    lv_obj_t *ring = lv_obj_create(scr);
    lv_obj_remove_style_all(ring);
    lv_obj_set_size(ring, 238, 238);
    lv_obj_center(ring);
    lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(ring, 2, 0);
    lv_obj_set_style_border_color(ring, lv_color_hex(COLOR_ACCENT), 0);
    lv_obj_set_style_border_opa(ring, LV_OPA_COVER, 0);
    lv_obj_remove_flag(ring, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    /* Colour order check: left to right must read red, green, blue. */
    lv_obj_t *r = make_circle(scr, 18, 0xFF0000);
    lv_obj_t *g = make_circle(scr, 18, 0x00FF00);
    lv_obj_t *b = make_circle(scr, 18, 0x0000FF);
    lv_obj_align(r, LV_ALIGN_TOP_MID, -28, 34);
    lv_obj_align(g, LV_ALIGN_TOP_MID, 0, 34);
    lv_obj_align(b, LV_ALIGN_TOP_MID, 28, 34);

    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "KFB PHASE 1");
    lv_obj_set_style_text_color(title, lv_color_hex(COLOR_ACCENT), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 60);

    s_info = lv_label_create(scr);
    lv_obj_set_style_text_color(s_info, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_style_text_align(s_info, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s_info, "");
    lv_obj_align(s_info, LV_ALIGN_CENTER, 0, 14);

    s_fps_label = lv_label_create(scr);
    lv_obj_set_style_text_color(s_fps_label, lv_color_hex(COLOR_MUTED), 0);
    lv_label_set_text(s_fps_label, "- fps");
    lv_obj_align(s_fps_label, LV_ALIGN_BOTTOM_MID, 0, -22);

    /* FPS test object: 120 x 120, hidden until `lcd anim on`. */
    s_square = lv_obj_create(scr);
    lv_obj_remove_style_all(s_square);
    lv_obj_set_size(s_square, 120, 120);
    lv_obj_set_style_radius(s_square, 16, 0);
    lv_obj_set_style_bg_color(s_square, lv_color_hex(COLOR_ACCENT), 0);
    lv_obj_set_style_bg_opa(s_square, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_square, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(s_square, LV_ALIGN_CENTER, s_sq_x, 0);
    lv_obj_add_flag(s_square, LV_OBJ_FLAG_HIDDEN);

    s_dot = make_circle(scr, 16, COLOR_TEXT);
    lv_obj_add_flag(s_dot, LV_OBJ_FLAG_HIDDEN);

    lv_display_add_event_cb(kfb_display_get(), on_render_ready, LV_EVENT_RENDER_READY, NULL);
    lv_timer_create(fps_timer_cb, 1000, NULL);
    lv_timer_create(anim_timer_cb, 16, NULL);
    lv_timer_create(info_timer_cb, 250, NULL);

    kfb_display_unlock();
}

void kfb_test_screen_set_anim(bool on)
{
    if (!s_square || !kfb_display_lock(500)) {
        return;
    }
    s_anim = on;
    if (on) {
        lv_obj_remove_flag(s_square, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_square, LV_OBJ_FLAG_HIDDEN);
    }
    kfb_display_unlock();
}

bool kfb_test_screen_anim(void)
{
    return s_anim;
}

uint32_t kfb_test_screen_fps(void)
{
    return s_fps;
}

void kfb_test_screen_show(void)
{
    if (!s_scr || !kfb_display_lock(1000)) {
        return;
    }
    lv_screen_load(s_scr);
    kfb_display_unlock();
}

lv_obj_t *kfb_test_screen_obj(void)
{
    return s_scr;
}
