/* Spirit level (QMI8658 accelerometer, no compass: there is no magnetometer).
 *
 * Two modes chosen from gravity, with hysteresis:
 *   flat  device on its back: 2D bubble in rings, X / Y tilt
 *   wall  device standing (e.g. on the fridge door): a line that stays level,
 *         a tube with a bubble, rotation relative to the nearest 90 deg and
 *         the forward / backward lean
 * The screen orientation is fixed (spec 9.5); the IMU axes are mapped to the
 * screen in board_pins.h (KFB_IMU_SCREEN_*). Filtering: exponential smoothing
 * plus a vibration check that freezes the reading while the device shakes.
 * Calibration: hold "Sıfırla" to make the current position zero (per mode,
 * saved in NVS). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board_pins.h"
#include "kfb_app_tools.h"
#include "kfb_core.h"
#include "kfb_storage.h"
#include "level_math.h"
#include "tui.h"

#define NS          "kfb_lvl"
#define PX_PER_DEG  8.0f
#define BUBBLE      30
#define RING_MAX    90
#define LEVEL_OK    0.3f      /* degrees: shown as level */
#define SHAKE_G     0.03f
#define ALPHA       0.12f

static lv_timer_t *s_timer;
static level_filter_t s_filt;
static level_mode_t s_mode = LEVEL_WALL;
static float s_off[2][2];      /* [mode][a/b] calibration, degrees */
static float s_shown_a = 1e9f, s_shown_b = 1e9f;
static uint32_t s_msg_until;

static lv_obj_t *s_flat, *s_wall, *s_status;
static lv_obj_t *s_bubble, *s_flat_vals;
static lv_obj_t *s_line, *s_tube, *s_tube_bubble, *s_big, *s_small, *s_lean;
static lv_point_precise_t s_line_pts[2];

/* ---------------- calibration ---------------- */

static void load_offsets(void)
{
    static const char *const keys[2][2] = {{"fa", "fb"}, {"wa", "wb"}};
    for (int m = 0; m < 2; m++) {
        for (int k = 0; k < 2; k++) {
            uint32_t v;
            s_off[m][k] = kfb_nvs_get_u32(NS, keys[m][k], &v) == ESP_OK ? (float)(int32_t)v / 100.0f : 0.0f;
        }
    }
}

static void save_offsets(int m)
{
    static const char *const keys[2][2] = {{"fa", "fb"}, {"wa", "wb"}};
    for (int k = 0; k < 2; k++) {
        kfb_nvs_set_u32(NS, keys[m][k], (uint32_t)(int32_t)lroundf(s_off[m][k] * 100.0f));
    }
}

/* ---------------- reading ---------------- */

static level_angles_t s_raw_angles;   /* before calibration */

static void sample(void)
{
    kfb_status_t st;
    kfb_status_get(&st);
    float raw[3] = {st.ax, st.ay, st.az};
    lv3_t g = level_map(raw, KFB_IMU_SCREEN_X, KFB_IMU_SCREEN_Y, KFB_IMU_SCREEN_Z);
    lv3_t f = level_filter(&s_filt, g, ALPHA);
    s_raw_angles = level_angles(f, s_mode);
}

/* "1,2°" / "1.2°" with one decimal; sign kept. */
static void fmt_deg(float v, char *out, size_t cap)
{
    int t = (int)lroundf(v * 10.0f);
    snprintf(out, cap, "%s%d%c%d°", t < 0 ? "-" : "", abs(t) / 10, tui_tr() ? ',' : '.', abs(t) % 10);
}

static void set_text(lv_obj_t *l, const char *t)
{
    if (strcmp(lv_label_get_text(l), t) != 0) {
        lv_label_set_text(l, t);
    }
}

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static void tick(lv_timer_t *t)
{
    (void)t;
    kfb_status_t st;
    kfb_status_get(&st);
    if (!st.imu_ok) {
        set_text(s_status, L("Hareket sensörü yok", "No motion sensor"));
        return;
    }
    sample();
    level_mode_t mode = s_raw_angles.mode;
    if (mode != s_mode) {
        s_mode = mode;
        s_shown_a = s_shown_b = 1e9f;
        if (mode == LEVEL_FLAT) {
            lv_obj_remove_flag(s_flat, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(s_wall, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_flat, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(s_wall, LV_OBJ_FLAG_HIDDEN);
        }
    }
    float a = s_raw_angles.a - s_off[mode][0];
    float b = s_raw_angles.b - s_off[mode][1];

    bool shaking = level_shake(&s_filt) > SHAKE_G;
    if (lv_tick_get() < s_msg_until) {
        /* keep the calibration message for a moment */
    } else if (shaking) {
        set_text(s_status, L("Titreşim: bekleyin", "Vibration: hold still"));
        lv_obj_set_style_text_color(s_status, lv_color_hex(KFB_COLOR_WARN), 0);
        return;   /* freeze the reading */
    } else {
        set_text(s_status, mode == LEVEL_FLAT ? L("Yatay", "Flat") : L("Dikey", "Upright"));
        lv_obj_set_style_text_color(s_status, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
    }

    /* Hysteresis on the shown value against flicker. */
    if (fabsf(a - s_shown_a) >= 0.08f || fabsf(b - s_shown_b) >= 0.08f) {
        s_shown_a = a;
        s_shown_b = b;
    }
    a = s_shown_a;
    b = s_shown_b;
    bool level = fabsf(a) < LEVEL_OK && (mode == LEVEL_WALL || fabsf(b) < LEVEL_OK);
    uint32_t hl = level ? KFB_COLOR_ACCENT : 0xE8EEF2;
    char sa[16], sb[16], buf[48];
    fmt_deg(a, sa, sizeof(sa));
    fmt_deg(b, sb, sizeof(sb));

    if (mode == LEVEL_FLAT) {
        float x = a * PX_PER_DEG, y = -b * PX_PER_DEG;   /* the bubble goes to the high side */
        float r = sqrtf(x * x + y * y);
        if (r > RING_MAX) {
            x *= RING_MAX / r;
            y *= RING_MAX / r;
        }
        lv_obj_align(s_bubble, LV_ALIGN_CENTER, (int)x, (int)y);
        lv_obj_set_style_bg_color(s_bubble, lv_color_hex(hl), 0);
        snprintf(buf, sizeof(buf), "X %s   Y %s", sa, sb);
        set_text(s_flat_vals, buf);
        lv_obj_set_style_text_color(s_flat_vals, lv_color_hex(level ? KFB_COLOR_ACCENT : KFB_COLOR_TEXT), 0);
    } else {
        /* World-level line: the device turned clockwise by a, so draw it turned back. */
        float rad = a * 0.0174533f;
        s_line_pts[0].x = 120 - 100 * cosf(rad);
        s_line_pts[0].y = 120 + 100 * sinf(rad);
        s_line_pts[1].x = 120 + 100 * cosf(rad);
        s_line_pts[1].y = 120 - 100 * sinf(rad);
        lv_line_set_points(s_line, s_line_pts, 2);
        lv_obj_set_style_line_color(s_line, lv_color_hex(level ? KFB_COLOR_ACCENT : 0x5C6B74), 0);

        int tx = (int)clampf(-a * PX_PER_DEG, -55, 55);
        lv_obj_align(s_tube_bubble, LV_ALIGN_CENTER, tx, 0);
        lv_obj_set_style_bg_color(s_tube_bubble, lv_color_hex(hl), 0);

        /* "-1" big, ",2°" small */
        int tenths = (int)lroundf(a * 10.0f);
        snprintf(buf, sizeof(buf), "%s%d", tenths < 0 ? "-" : "", abs(tenths) / 10);
        set_text(s_big, buf);
        snprintf(buf, sizeof(buf), "%c%d°", tui_tr() ? ',' : '.', abs(tenths) % 10);
        set_text(s_small, buf);
        lv_obj_set_style_text_color(s_big, lv_color_hex(level ? KFB_COLOR_ACCENT : KFB_COLOR_TEXT), 0);
        lv_obj_set_style_text_color(s_small, lv_color_hex(level ? KFB_COLOR_ACCENT : KFB_COLOR_TEXT), 0);
        lv_obj_align_to(s_small, s_big, LV_ALIGN_OUT_RIGHT_BOTTOM, 2, -6);
        snprintf(buf, sizeof(buf), "%s %s", L("Öne/arkaya", "Lean"), sb);
        set_text(s_lean, buf);
    }
}

/* ---------------- calibration button ---------------- */

static void cal_click(lv_event_t *e)
{
    (void)e;
    set_text(s_status, L("Sıfırlamak için basılı tut", "Hold to set zero"));
    lv_obj_set_style_text_color(s_status, lv_color_hex(KFB_COLOR_ACCENT), 0);
    s_msg_until = lv_tick_get() + 1500;
}

static void cal_hold(lv_event_t *e)
{
    (void)e;
    s_off[s_mode][0] = s_raw_angles.a;
    s_off[s_mode][1] = s_raw_angles.b;
    save_offsets(s_mode);
    s_shown_a = s_shown_b = 1e9f;
    set_text(s_status, L("Sıfırlandı", "Zero set"));
    lv_obj_set_style_text_color(s_status, lv_color_hex(KFB_COLOR_ACCENT), 0);
    s_msg_until = lv_tick_get() + 1500;
}

/* ---------------- build ---------------- */

static lv_obj_t *layer(lv_obj_t *scr)
{
    lv_obj_t *p = lv_obj_create(scr);
    lv_obj_remove_style_all(p);
    lv_obj_set_size(p, 240, 240);
    lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return p;
}

static lv_obj_t *circle(lv_obj_t *parent, int d, uint32_t border, uint32_t fill, bool filled)
{
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, d, d);
    lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_color(c, lv_color_hex(border), 0);
    lv_obj_set_style_border_width(c, filled ? 0 : 1, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(fill), 0);
    lv_obj_set_style_bg_opa(c, filled ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_center(c);
    return c;
}

static void build_flat(lv_obj_t *p)
{
    circle(p, 2 * RING_MAX + BUBBLE, 0x2A3A42, 0, false);
    circle(p, RING_MAX + BUBBLE / 2, 0x2A3A42, 0, false);
    circle(p, BUBBLE + 6, KFB_COLOR_ACCENT, 0, false);   /* target */
    lv_obj_t *h = lv_obj_create(p);
    lv_obj_remove_style_all(h);
    lv_obj_set_size(h, 2 * RING_MAX + BUBBLE, 1);
    lv_obj_set_style_bg_color(h, lv_color_hex(0x1E2B31), 0);
    lv_obj_set_style_bg_opa(h, LV_OPA_COVER, 0);
    lv_obj_center(h);
    lv_obj_t *v = lv_obj_create(p);
    lv_obj_remove_style_all(v);
    lv_obj_set_size(v, 1, 2 * RING_MAX + BUBBLE);
    lv_obj_set_style_bg_color(v, lv_color_hex(0x1E2B31), 0);
    lv_obj_set_style_bg_opa(v, LV_OPA_COVER, 0);
    lv_obj_center(v);
    s_bubble = circle(p, BUBBLE, 0, 0xE8EEF2, true);
    lv_obj_set_style_bg_opa(s_bubble, LV_OPA_80, 0);
    s_flat_vals = tui_label(p, &kfb_font_ui_18, KFB_COLOR_TEXT, "");
    lv_obj_align(s_flat_vals, LV_ALIGN_CENTER, 0, 56);
}

static void build_wall(lv_obj_t *p)
{
    s_line = lv_line_create(p);
    s_line_pts[0] = (lv_point_precise_t){20, 120};
    s_line_pts[1] = (lv_point_precise_t){220, 120};
    lv_line_set_points(s_line, s_line_pts, 2);
    lv_obj_set_style_line_width(s_line, 3, 0);
    lv_obj_set_style_line_rounded(s_line, true, 0);
    lv_obj_set_style_line_color(s_line, lv_color_hex(0x5C6B74), 0);
    lv_obj_set_pos(s_line, 0, 0);
    /* device-level marks at the edges */
    for (int i = 0; i < 2; i++) {
        lv_obj_t *m = lv_obj_create(p);
        lv_obj_remove_style_all(m);
        lv_obj_set_size(m, 12, 3);
        lv_obj_set_style_bg_color(m, lv_color_hex(KFB_COLOR_ACCENT), 0);
        lv_obj_set_style_bg_opa(m, LV_OPA_COVER, 0);
        lv_obj_align(m, LV_ALIGN_LEFT_MID, i ? 222 : 6, 0);
    }
    s_big = tui_label(p, &kfb_font_clock_52, KFB_COLOR_TEXT, "0");
    lv_obj_align(s_big, LV_ALIGN_CENTER, -10, -46);
    s_small = tui_label(p, &kfb_font_ui_18, KFB_COLOR_TEXT, ",0°");
    s_lean = tui_label(p, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_align(s_lean, LV_ALIGN_CENTER, 0, 30);

    s_tube = lv_obj_create(p);
    lv_obj_remove_style_all(s_tube);
    lv_obj_set_size(s_tube, 140, 26);
    lv_obj_set_style_radius(s_tube, 13, 0);
    lv_obj_set_style_border_color(s_tube, lv_color_hex(0x2A3A42), 0);
    lv_obj_set_style_border_width(s_tube, 2, 0);
    lv_obj_remove_flag(s_tube, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(s_tube, LV_ALIGN_CENTER, 0, 62);
    for (int i = -1; i <= 1; i += 2) {
        lv_obj_t *m = lv_obj_create(s_tube);
        lv_obj_remove_style_all(m);
        lv_obj_set_size(m, 2, 18);
        lv_obj_set_style_bg_color(m, lv_color_hex(KFB_COLOR_ACCENT), 0);
        lv_obj_set_style_bg_opa(m, LV_OPA_COVER, 0);
        lv_obj_align(m, LV_ALIGN_CENTER, i * 14, 0);
    }
    s_tube_bubble = lv_obj_create(s_tube);
    lv_obj_remove_style_all(s_tube_bubble);
    lv_obj_set_size(s_tube_bubble, 22, 16);
    lv_obj_set_style_radius(s_tube_bubble, 8, 0);
    lv_obj_set_style_bg_color(s_tube_bubble, lv_color_hex(0xE8EEF2), 0);
    lv_obj_set_style_bg_opa(s_tube_bubble, LV_OPA_80, 0);
    lv_obj_center(s_tube_bubble);
}

static void create(lv_obj_t *scr)
{
    load_offsets();
    memset(&s_filt, 0, sizeof(s_filt));
    s_shown_a = s_shown_b = 1e9f;
    s_msg_until = 0;

    s_flat = layer(scr);
    s_wall = layer(scr);
    build_flat(s_flat);
    build_wall(s_wall);

    s_status = tui_label(scr, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_align(s_status, LV_ALIGN_TOP_MID, 0, 14);
    lv_obj_t *cal = tui_pill_button(scr, 84, 24, L("Sıfırla", "Zero"), cal_click, NULL);
    lv_obj_add_event_cb(cal, cal_hold, LV_EVENT_LONG_PRESSED, NULL);
    lv_obj_align(cal, LV_ALIGN_BOTTOM_MID, 0, -10);

    /* Start in the mode gravity says, without waiting for the filter. */
    kfb_status_t st;
    kfb_status_get(&st);
    float raw[3] = {st.ax, st.ay, st.az};
    lv3_t g = level_map(raw, KFB_IMU_SCREEN_X, KFB_IMU_SCREEN_Y, KFB_IMU_SCREEN_Z);
    float n = sqrtf(g.x * g.x + g.y * g.y + g.z * g.z);
    s_mode = (n > 0.2f && fabsf(g.z) / n > 0.75f) ? LEVEL_FLAT : LEVEL_WALL;
    if (s_mode == LEVEL_FLAT) {
        lv_obj_add_flag(s_wall, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_flat, LV_OBJ_FLAG_HIDDEN);
    }
    tick(NULL);
    s_timer = lv_timer_create(tick, 33, NULL);
}

static void destroy(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
}

const kfb_app_t kfb_app_level = {
    .id = "level",
    .name_tr = "Su terazisi",
    .name_en = "Spirit level",
    .icon = KFB_ICON_LEVEL,
    .flags = KFB_APP_KEEP_AWAKE,   /* hands are busy holding the level */
    .create = create,
    .destroy = destroy,
};

/* Console helper: filtered screen-frame gravity and angles. */
void kfb_level_debug(float *x, float *y, float *z, float *a, float *b, int *mode)
{
    load_offsets();
    kfb_status_t st;
    kfb_status_get(&st);
    float raw[3] = {st.ax, st.ay, st.az};
    lv3_t g = level_map(raw, KFB_IMU_SCREEN_X, KFB_IMU_SCREEN_Y, KFB_IMU_SCREEN_Z);
    level_angles_t an = level_angles(g, s_mode);
    *x = g.x;
    *y = g.y;
    *z = g.z;
    *a = an.a - s_off[an.mode][0];
    *b = an.b - s_off[an.mode][1];
    *mode = an.mode;
}

void kfb_level_reset_zero(void)
{
    memset(s_off, 0, sizeof(s_off));
    save_offsets(0);
    save_offsets(1);
}
