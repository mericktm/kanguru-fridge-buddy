#include "kfb_kanguru.h"

#include <math.h>
#include <string.h>
#include "esp_random.h"
#include "kfb_anim.h"
#include "kfb_gesture.h"
#include "kfb_ui.h"

/* ------------------------------------------------------------------
 * Geometry v2 (root-local pixels, root = 120 x 124).
 * Keep in sync with tools/preview/kanguru_preview.py.
 *
 * The upper group G (ears + face) is a 120 x 80 container at (0, 0), so its
 * coordinates equal root coordinates. Every part stays INSIDE its parent's
 * box: LVGL only redraws inside an object's box when it moves, so parts
 * sticking out (the v1 ears) were clipped on the device.
 * ------------------------------------------------------------------ */
typedef struct {
    int16_t x, y, w, h;
} box_t;

static const box_t TAIL_BASE = {78, 104, 30, 13};
#define TAIL_BASE_ROT (-60)
static const box_t TAIL_TIP = {97, 98, 24, 9};
#define TAIL_TIP_ROT (-250)          /* wags around this */
static const box_t FEET[2] = {{28, 112, 30, 10}, {62, 112, 30, 10}};
static const box_t LOWER_BODY = {32, 72, 56, 46};
static const box_t CHEST = {40, 60, 40, 36};
static const box_t BELLY = {46, 70, 28, 42};
#define POUCH_CX 60
#define POUCH_CY 98
#define POUCH_SIZE 18
static const box_t ARMS[2] = {{47, 78, 6, 12}, {67, 78, 6, 12}};
#define ARM_ROT 300

#define G_W 120
#define G_H 80
static const box_t EARS[2] = {{38, 4, 17, 36}, {65, 4, 17, 36}};
#define EAR_PIVOT_X 8
#define EAR_PIVOT_Y 34
static const box_t EAR_INNER = {5, 7, 7, 22};
static const box_t FACE = {35, 24, 50, 50};
static const box_t MUZZLE = {48, 46, 24, 32};
static const box_t NOSE = {54, 47, 12, 7};
static const int16_t EYE_CX[2] = {49, 71};
#define EYE_CY 40
static const int16_t BROW_CX[2] = {49, 71};
#define BROW_CY 31
#define BROW_W 10
#define BROW_H 3
#define MOUTH_CX 60
#define MOUTH_CY 66
static const box_t CHEEKS[2] = {{37, 52, 8, 6}, {75, 52, 8, 6}};

#define JUMP_MS 260
#define JUMP_H  10

typedef struct {
    uint8_t ew, eh;          /* eye size */
    int8_t edy;              /* eye vertical offset */
    int16_t bl, br;          /* brow rotation, 0.1 deg */
    int8_t bly, bry;         /* brow vertical offset */
    int16_t ms, me;          /* mouth arc start/end angle (0 = 3 o'clock, clockwise) */
    uint8_t msz;             /* mouth arc box size */
    int8_t mdy;              /* mouth vertical offset */
    uint8_t cheeks;          /* cheek opacity */
    int16_t ear;             /* outward ear tilt, 0.1 deg */
    uint8_t tail_amp;        /* tail tip wag amplitude, deg */
} mood_def_t;

static const mood_def_t MOODS[KFB_MOOD_COUNT] = {
    [KFB_MOOD_HAPPY]     = {7, 9, 0, 0, 0, -1, -1, 20, 160, 12, 0, 200, 150, 12},
    [KFB_MOOD_SLEEPY]    = {8, 2, 2, -60, 60, 1, 1, 70, 110, 8, 2, 0, 380, 0},
    [KFB_MOOD_SURPRISED] = {9, 11, -1, 0, 0, -3, -3, 0, 360, 8, 2, 0, 60, 4},
    [KFB_MOOD_SAD]       = {7, 8, 1, -160, 160, -1, -1, 210, 330, 12, 5, 0, 450, 2},
    [KFB_MOOD_ANGRY]     = {7, 7, 1, 220, -220, 1, 1, 220, 320, 10, 5, 0, 110, 6},
    [KFB_MOOD_CURIOUS]   = {8, 10, 0, -120, 0, -3, 0, 50, 130, 9, 1, 60, 170, 8},
};

static const char *const MOOD_NAMES[KFB_MOOD_COUNT] = {
    "happy", "sleepy", "surprised", "sad", "angry", "curious",
};

#define STREAK_MS 2000

typedef enum {
    FX_NONE = 0,
    FX_PAT,      /* head: eyes closed, ears back */
    FX_CHEEK,    /* cheeks: full blush, squint */
} fx_t;

static struct {
    lv_obj_t *root, *tail_tip, *group, *ear[2], *eye[2], *shine[2], *brow[2], *mouth, *mouth_open, *cheek[2], *zzz;
    kfb_mood_t base_mood;      /* set by the app */
    kfb_mood_t shown_mood;     /* currently drawn (may be a reaction) */
    uint32_t react_until;

    uint32_t next_blink, blink_end;
    bool eyes_closed;
    uint32_t next_look, look_start;
    bool looking;
    int8_t look_dx;
    uint32_t next_twitch, twitch_end;
    int twitch_side;
    uint32_t jump_start;
    uint8_t jumps_left;

    int16_t tail_rot;
    int8_t breath, jump_y, nod;
    uint32_t interactions;
    int anim_handle;

    fx_t fx;                 /* extra touch effect over the reaction mood */
    uint32_t yawn_start, next_yawn, nod_start, next_nod;
    bool yawning;
    int8_t yawn_h;
    uint32_t last_tap;
    int streak;
    kfb_kg_touch_cb_t touch_cb;
} s = {.anim_handle = -1};

static uint32_t rnd(uint32_t lo, uint32_t hi)
{
    return lo + esp_random() % (hi - lo + 1);
}

static lv_obj_t *part(lv_obj_t *parent, const box_t *b, uint32_t color)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, b->x, b->y);
    lv_obj_set_size(o, b->w, b->h);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static void rotate(lv_obj_t *o, int px, int py, int rot)
{
    lv_obj_set_style_transform_pivot_x(o, px, 0);
    lv_obj_set_style_transform_pivot_y(o, py, 0);
    lv_obj_set_style_transform_rotation(o, rot, 0);
}

/* Thin arc (mouth, pouch line) with no knob, no indicator, not clickable. */
static lv_obj_t *line_arc(lv_obj_t *parent, uint32_t color)
{
    lv_obj_t *a = lv_arc_create(parent);
    lv_obj_remove_style(a, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(a, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(a, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, 2, LV_PART_MAIN);
    lv_obj_set_style_arc_color(a, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(a, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(a, true, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_INDICATOR);
    lv_arc_set_rotation(a, 0);
    return a;
}

/* ---------------- drawing a mood ---------------- */

static void set_eye(int i, int w, int h, int dy)
{
    lv_obj_set_pos(s.eye[i], EYE_CX[i] - w / 2, EYE_CY - h / 2 + dy);
    lv_obj_set_size(s.eye[i], w, h);
    if (h >= 5) {
        lv_obj_remove_flag(s.shine[i], LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s.shine[i], LV_OBJ_FLAG_HIDDEN);
    }
}

static void draw_eyes(void)
{
    const mood_def_t *m = &MOODS[s.shown_mood];
    bool closed = s.eyes_closed || s.fx != FX_NONE || (s.yawning && s.yawn_h > 4);
    for (int i = 0; i < 2; i++) {
        if (closed) {
            set_eye(i, m->ew + 1, 2, m->edy);
        } else {
            set_eye(i, m->ew, m->eh, m->edy);
        }
    }
}

static void draw_ears(void)
{
    const mood_def_t *m = &MOODS[s.shown_mood];
    for (int i = 0; i < 2; i++) {
        int side = i == 0 ? -1 : 1;
        int rot = side * m->ear;
        if (s.twitch_end && s.twitch_side == i) {
            rot += side * 90;
        }
        if (s.fx == FX_PAT) {
            rot += side * 250;   /* ears lie back while being patted */
        } else if (s.yawning) {
            rot += side * (s.yawn_h * 15);
        }
        lv_obj_set_style_transform_rotation(s.ear[i], rot, 0);
    }
}

static void apply_mood(kfb_mood_t mood)
{
    s.shown_mood = mood;
    const mood_def_t *m = &MOODS[mood];

    s.eyes_closed = false;
    draw_eyes();

    const int16_t brow_rot[2] = {m->bl, m->br};
    const int8_t brow_dy[2] = {m->bly, m->bry};
    for (int i = 0; i < 2; i++) {
        lv_obj_set_pos(s.brow[i], BROW_CX[i] - BROW_W / 2, BROW_CY - BROW_H / 2 + brow_dy[i]);
        lv_obj_set_style_transform_rotation(s.brow[i], brow_rot[i], 0);
        lv_obj_set_style_bg_opa(s.cheek[i], s.fx == FX_CHEEK ? LV_OPA_COVER : m->cheeks, 0);
    }

    lv_obj_set_size(s.mouth, m->msz, m->msz);
    lv_obj_set_pos(s.mouth, MOUTH_CX - m->msz / 2, MOUTH_CY - m->msz / 2 + m->mdy);
    lv_arc_set_bg_angles(s.mouth, m->ms, m->me);

    draw_ears();

    if (mood == KFB_MOOD_SLEEPY) {
        lv_obj_remove_flag(s.zzz, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s.zzz, LV_OBJ_FLAG_HIDDEN);
    }
}

/* ---------------- animator: runs every frame ---------------- */

static void animator(uint32_t now, uint32_t dt, void *user)
{
    (void)dt;
    (void)user;

    /* Reaction finished: back to the base mood. */
    if (s.react_until && (int32_t)(now - s.react_until) >= 0) {
        s.react_until = 0;
        s.fx = FX_NONE;
        apply_mood(s.base_mood);
    }
    if (s.streak && now - s.last_tap > STREAK_MS) {
        s.streak = 0;
    }
    const mood_def_t *m = &MOODS[s.shown_mood];
    bool sleepy = s.shown_mood == KFB_MOOD_SLEEPY;

    /* Blink every 2.5-6 s (eyes are already closed when sleepy). */
    if (!sleepy) {
        if ((int32_t)(now - s.next_blink) >= 0) {
            s.blink_end = now + 130;
            s.next_blink = now + rnd(2500, 6000);
        }
        bool closed = (int32_t)(s.blink_end - now) > 0;
        if (closed != s.eyes_closed) {
            s.eyes_closed = closed;
            draw_eyes();
        }
    }

    /* Look left then right. */
    if (!sleepy && !s.looking && (int32_t)(now - s.next_look) >= 0) {
        s.looking = true;
        s.look_start = now;
        s.next_look = now + (s.shown_mood == KFB_MOOD_CURIOUS ? rnd(2500, 5000) : rnd(5000, 11000));
    }
    int8_t dx = 0;
    if (s.looking) {
        uint32_t e = now - s.look_start;
        if (e < 600) {
            dx = -2;
        } else if (e < 1200) {
            dx = 2;
        } else {
            s.looking = false;
        }
    }
    if (dx != s.look_dx) {
        s.look_dx = dx;
        lv_obj_set_style_translate_x(s.eye[0], dx, 0);
        lv_obj_set_style_translate_x(s.eye[1], dx, 0);
    }

    /* Ear twitch every 6-14 s. */
    if (!s.twitch_end && (int32_t)(now - s.next_twitch) >= 0) {
        s.twitch_end = now + 180;
        s.twitch_side = (int)(esp_random() & 1);
        s.next_twitch = now + rnd(6000, 14000);
        draw_ears();
    } else if (s.twitch_end && (int32_t)(now - s.twitch_end) >= 0) {
        s.twitch_end = 0;
        draw_ears();
    }

    /* Tail tip wag. */
    int16_t tail = TAIL_TIP_ROT;
    if (m->tail_amp) {
        float phase = (float)(now % 1400) / 1400.0f * 6.2831853f;
        tail += (int16_t)(m->tail_amp * 10 * sinf(phase));
    }
    if (tail - s.tail_rot >= 5 || s.tail_rot - tail >= 5) {
        s.tail_rot = tail;
        lv_obj_set_style_transform_rotation(s.tail_tip, tail, 0);
    }

    /* Sleepy: a yawn every 25-70 s and the head nodding off now and then. */
    if (sleepy && !s.yawning && !s.react_until && (int32_t)(now - s.next_yawn) >= 0) {
        s.yawning = true;
        s.yawn_start = now;
        s.next_yawn = now + rnd(25000, 70000);
    }
    if (s.yawning) {
        uint32_t e = now - s.yawn_start;
        int8_t h;
        if (e >= 1800) {
            s.yawning = false;
            h = 0;
        } else {
            float p = (float)e / 1800.0f;   /* opens fast, holds, closes */
            float k = p < 0.3f ? p / 0.3f : p < 0.7f ? 1.0f : (1.0f - p) / 0.3f;
            h = (int8_t)(12.0f * k);
        }
        if (h != s.yawn_h) {
            s.yawn_h = h;
            if (h > 1) {
                lv_obj_remove_flag(s.mouth_open, LV_OBJ_FLAG_HIDDEN);
                lv_obj_add_flag(s.mouth, LV_OBJ_FLAG_HIDDEN);
                lv_obj_set_size(s.mouth_open, 8 + h / 2, h);
                lv_obj_set_pos(s.mouth_open, MOUTH_CX - (8 + h / 2) / 2, MOUTH_CY - 2);
            } else {
                lv_obj_add_flag(s.mouth_open, LV_OBJ_FLAG_HIDDEN);
                lv_obj_remove_flag(s.mouth, LV_OBJ_FLAG_HIDDEN);
            }
            draw_eyes();
            draw_ears();
        }
    }
    int8_t nod = 0;
    if (sleepy && !s.react_until) {
        if ((int32_t)(now - s.next_nod) >= 0) {
            s.nod_start = now;
            s.next_nod = now + rnd(6000, 11000);
        }
        uint32_t e = now - s.nod_start;
        if (e < 900) {
            nod = (int8_t)(3.0f * sinf((float)e / 900.0f * 3.14159f));
        }
    }

    /* Breathing: ears and face rise 1 px for part of a 3.2 s cycle (slower when sleepy). */
    uint32_t period = sleepy ? 4800 : 3200;
    int8_t breath = sinf((float)(now % period) / (float)period * 6.2831853f) > 0.3f ? -1 : 0;
    if (breath != s.breath || nod != s.nod) {
        s.breath = breath;
        s.nod = nod;
        lv_obj_set_style_translate_y(s.group, breath + nod, 0);
    }

    /* Jumps: parabolic hop of JUMP_H px. */
    int8_t jy = 0;
    if (s.jumps_left) {
        uint32_t e = now - s.jump_start;
        if (e >= JUMP_MS) {
            s.jumps_left--;
            s.jump_start = now;
            e = 0;
        }
        if (s.jumps_left) {
            float p = (float)e / JUMP_MS;
            jy = (int8_t)(-JUMP_H * 4.0f * p * (1.0f - p));
        }
    }
    if (jy != s.jump_y) {
        s.jump_y = jy;
        lv_obj_set_style_translate_y(s.root, jy, 0);
    }

    /* Floating "z" while sleepy. */
    if (sleepy) {
        float p = (float)(now % 2000) / 2000.0f;
        lv_obj_set_style_translate_y(s.zzz, (int32_t)(-14 * p), 0);
        lv_obj_set_style_text_opa(s.zzz, (lv_opa_t)(255 * (1.0f - p)), 0);
    }
}

/* ---------------- touch ---------------- */

kfb_kg_zone_t kfb_kanguru_zone_at(int x, int y)
{
    /* nose first (it sits between the cheeks), generous margins for fingers */
    if (x >= NOSE.x - 6 && x < NOSE.x + NOSE.w + 6 && y >= NOSE.y - 6 && y < NOSE.y + NOSE.h + 6) {
        return KFB_KG_ZONE_NOSE;
    }
    for (int i = 0; i < 2; i++) {
        const box_t *c = &CHEEKS[i];
        if (x >= c->x - 7 && x < c->x + c->w + 7 && y >= c->y - 7 && y < c->y + c->h + 7) {
            return KFB_KG_ZONE_CHEEK;
        }
    }
    if (x >= 30 && x < 90 && y < FACE.y + FACE.h) {
        return KFB_KG_ZONE_HEAD;   /* ears, forehead, chin */
    }
    return KFB_KG_ZONE_BODY;
}

static void react(kfb_kg_zone_t zone, int streak)
{
    uint32_t now = lv_tick_get();
    s.fx = FX_NONE;
    s.yawning = false;
    s.yawn_h = 0;
    lv_obj_add_flag(s.mouth_open, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s.mouth, LV_OBJ_FLAG_HIDDEN);
    if (streak >= 8) {
        /* Enough poking: a short huff, then calm again. Nothing is lost. */
        apply_mood(KFB_MOOD_ANGRY);
        s.react_until = now + 2200;
        s.streak = 0;
        return;
    }
    if (streak >= 4) {   /* giggling: three quick hops */
        apply_mood(KFB_MOOD_HAPPY);
        s.react_until = now + 1800;
        s.jump_start = now;
        s.jumps_left = 4;
        return;
    }
    switch (zone) {
    case KFB_KG_ZONE_HEAD:
        s.fx = FX_PAT;
        apply_mood(KFB_MOOD_HAPPY);
        s.react_until = now + 1600;
        break;
    case KFB_KG_ZONE_NOSE:
        apply_mood(KFB_MOOD_SURPRISED);
        s.react_until = now + 1200;
        s.twitch_end = 0;
        s.next_twitch = now;
        break;
    case KFB_KG_ZONE_CHEEK:
        s.fx = FX_CHEEK;
        apply_mood(KFB_MOOD_HAPPY);
        s.react_until = now + 1800;
        break;
    default:
        kfb_kanguru_play(KFB_KG_REACT_TAP);
        break;
    }
    draw_eyes();
    draw_ears();
}

static kfb_kg_zone_t touched_zone(void)
{
    lv_indev_t *in = lv_indev_active();
    if (!in) {
        return KFB_KG_ZONE_BODY;
    }
    lv_point_t p;
    lv_indev_get_point(in, &p);
    lv_area_t a;
    lv_obj_get_coords(s.root, &a);
    /* undo the hop so a zone stays where it looks */
    return kfb_kanguru_zone_at(p.x - a.x1, p.y - a.y1 - s.jump_y);
}

static void on_tap(lv_event_t *e)
{
    (void)e;
    if (!kfb_gesture_last_was_tap()) {
        return; /* a swipe that happened to end on the Kanguru */
    }
    uint32_t now = lv_tick_get();
    s.streak = (s.streak && now - s.last_tap <= STREAK_MS) ? s.streak + 1 : 1;
    s.last_tap = now;
    s.interactions++;
    kfb_kg_zone_t zone = touched_zone();
    int streak = s.streak;
    react(zone, streak);
    if (s.touch_cb) {
        s.touch_cb(zone, streak);
    }
}

static void on_hold(lv_event_t *e)
{
    (void)e;
    s.interactions++;
    s.fx = FX_NONE;
    kfb_kanguru_play(KFB_KG_REACT_HOLD);
    if (s.touch_cb) {
        s.touch_cb(touched_zone(), 0);
    }
}

void kfb_kanguru_poke(kfb_kg_zone_t zone)
{
    if (s.root) {
        react(zone, 1);
    }
}

void kfb_kanguru_set_touch_cb(kfb_kg_touch_cb_t cb)
{
    s.touch_cb = cb;
}

/* ---------------- public API ---------------- */

lv_obj_t *kfb_kanguru_create(lv_obj_t *parent)
{
    if (s.root) {
        return s.root;
    }
    s.root = lv_obj_create(parent);
    lv_obj_remove_style_all(s.root);
    lv_obj_set_size(s.root, KFB_KANGURU_W, KFB_KANGURU_H);
    lv_obj_remove_flag(s.root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s.root, LV_OBJ_FLAG_CLICKABLE);

    /* Back to front. */
    lv_obj_t *tail = part(s.root, &TAIL_BASE, KFB_COLOR_KG_BODY);
    rotate(tail, 0, TAIL_BASE.h / 2, TAIL_BASE_ROT);
    s.tail_tip = part(s.root, &TAIL_TIP, KFB_COLOR_KG_BODY);
    rotate(s.tail_tip, 1, TAIL_TIP.h / 2, TAIL_TIP_ROT);
    s.tail_rot = TAIL_TIP_ROT;

    part(s.root, &FEET[0], KFB_COLOR_KG_BODY);
    part(s.root, &FEET[1], KFB_COLOR_KG_BODY);
    part(s.root, &LOWER_BODY, KFB_COLOR_KG_BODY);
    part(s.root, &CHEST, KFB_COLOR_KG_BODY);
    part(s.root, &BELLY, KFB_COLOR_KG_BELLY);

    lv_obj_t *pouch = line_arc(s.root, KFB_COLOR_KG_POUCH);
    lv_obj_set_pos(pouch, POUCH_CX - POUCH_SIZE / 2, POUCH_CY - POUCH_SIZE / 2);
    lv_obj_set_size(pouch, POUCH_SIZE, POUCH_SIZE);
    lv_arc_set_bg_angles(pouch, 20, 160);

    lv_obj_t *arm_l = part(s.root, &ARMS[0], KFB_COLOR_KG_BODY);
    rotate(arm_l, 3, 2, -ARM_ROT);
    lv_obj_t *arm_r = part(s.root, &ARMS[1], KFB_COLOR_KG_BODY);
    rotate(arm_r, 3, 2, ARM_ROT);

    /* G: ears + face, moves as one piece (breathing). */
    s.group = lv_obj_create(s.root);
    lv_obj_remove_style_all(s.group);
    lv_obj_set_pos(s.group, 0, 0);
    lv_obj_set_size(s.group, G_W, G_H);
    lv_obj_remove_flag(s.group, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    for (int i = 0; i < 2; i++) {
        s.ear[i] = part(s.group, &EARS[i], KFB_COLOR_KG_BODY);
        part(s.ear[i], &EAR_INNER, KFB_COLOR_KG_EAR_IN);
        rotate(s.ear[i], EAR_PIVOT_X, EAR_PIVOT_Y, 0);
    }
    part(s.group, &FACE, KFB_COLOR_KG_BODY);
    part(s.group, &MUZZLE, KFB_COLOR_KG_MUZZLE);

    for (int i = 0; i < 2; i++) {
        const box_t eye = {EYE_CX[i] - 3, EYE_CY - 4, 7, 9};
        s.eye[i] = part(s.group, &eye, KFB_COLOR_KG_DARK);
        const box_t shine = {1, 1, 3, 3};
        s.shine[i] = part(s.eye[i], &shine, 0xFFFFFF);
        const box_t brow = {BROW_CX[i] - BROW_W / 2, BROW_CY - 1, BROW_W, BROW_H};
        s.brow[i] = part(s.group, &brow, KFB_COLOR_KG_DARK);
        rotate(s.brow[i], BROW_W / 2, BROW_H / 2, 0);
    }
    part(s.group, &NOSE, KFB_COLOR_KG_DARK);
    s.mouth = line_arc(s.group, KFB_COLOR_KG_DARK);
    const box_t mo = {MOUTH_CX - 4, MOUTH_CY - 2, 8, 2};
    s.mouth_open = part(s.group, &mo, KFB_COLOR_KG_DARK);   /* yawn */
    lv_obj_add_flag(s.mouth_open, LV_OBJ_FLAG_HIDDEN);
    s.cheek[0] = part(s.group, &CHEEKS[0], KFB_COLOR_KG_CHEEK);
    s.cheek[1] = part(s.group, &CHEEKS[1], KFB_COLOR_KG_CHEEK);

    s.zzz = lv_label_create(s.root);
    lv_label_set_text(s.zzz, "z");
    lv_obj_set_style_text_font(s.zzz, &kfb_font_ui_18, 0);
    lv_obj_set_style_text_color(s.zzz, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
    lv_obj_set_pos(s.zzz, 96, 20);

    lv_obj_add_event_cb(s.root, on_tap, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(s.root, on_hold, LV_EVENT_LONG_PRESSED, NULL);

    uint32_t now = lv_tick_get();
    s.next_blink = now + 1500;
    s.next_look = now + 4000;
    s.next_twitch = now + 7000;
    s.next_yawn = now + 15000;
    s.next_nod = now + 5000;
    s.base_mood = KFB_MOOD_HAPPY;
    apply_mood(KFB_MOOD_HAPPY);

    if (s.anim_handle < 0) {
        s.anim_handle = kfb_anim_add(animator, NULL);
    }
    return s.root;
}

void kfb_kanguru_set_mood(kfb_mood_t mood)
{
    if (mood >= KFB_MOOD_COUNT || !s.root) {
        return;
    }
    s.base_mood = mood;
    if (!s.react_until) {
        apply_mood(mood);
    }
}

kfb_mood_t kfb_kanguru_mood(void)
{
    return s.base_mood;
}

void kfb_kanguru_play(kfb_kg_action_t action)
{
    if (!s.root) {
        return;
    }
    uint32_t now = lv_tick_get();
    switch (action) {
    case KFB_KG_BLINK:
        s.next_blink = now;
        break;
    case KFB_KG_LOOK:
        s.next_look = now;
        break;
    case KFB_KG_JUMP:
        s.jump_start = now;
        s.jumps_left = 1;
        break;
    case KFB_KG_EAR_TWITCH:
        s.next_twitch = now;
        s.twitch_end = 0;
        break;
    case KFB_KG_REACT_TAP:
        apply_mood(KFB_MOOD_HAPPY);
        s.react_until = now + 2500;
        s.jump_start = now;
        s.jumps_left = 1;
        break;
    case KFB_KG_REACT_HOLD:
        apply_mood(KFB_MOOD_SURPRISED);
        s.react_until = now + 1200;
        s.jump_start = now;
        s.jumps_left = 2;
        break;
    case KFB_KG_YAWN:
        s.yawning = true;
        s.yawn_start = now;
        break;
    case KFB_KG_PRESENT:
        s.fx = FX_NONE;
        apply_mood(KFB_MOOD_CURIOUS);
        s.react_until = now + 2600;
        s.next_look = now;
        s.jump_start = now;
        s.jumps_left = 2;
        break;
    }
}

const char *kfb_kanguru_mood_name(kfb_mood_t mood)
{
    return mood < KFB_MOOD_COUNT ? MOOD_NAMES[mood] : "?";
}

bool kfb_kanguru_mood_from_name(const char *name, kfb_mood_t *out)
{
    for (int i = 0; i < KFB_MOOD_COUNT; i++) {
        if (strcmp(name, MOOD_NAMES[i]) == 0) {
            *out = (kfb_mood_t)i;
            return true;
        }
    }
    return false;
}

uint32_t kfb_kanguru_interactions(void)
{
    return s.interactions;
}
