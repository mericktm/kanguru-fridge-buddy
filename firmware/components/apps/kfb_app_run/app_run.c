/* Kanguru Run: an endless runner with our own Kanguru, rocks and bushes.
 * Tap anywhere to hop, keep the finger down for a longer jump. The game
 * logic is in run_math.c (host tested); this file draws it at ~30 fps.
 * Best score in NVS (kfb_run/best). No sound (product rule). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "esp_random.h"
#include "kfb_app_run.h"
#include "kfb_power.h"
#include "kfb_storage.h"
#include "run_math.h"
#include "tui.h"

#define GROUND      172    /* screen row of the ground's top */
#define FRAME_MS    30
#define N_PEBBLES   5
#define N_CLOUDS    2
#define COL_ROCK    0x7A8590
#define COL_ROCK_L  0x66707B
#define COL_BUSH    0x3E8E5A
#define COL_GROUND  0x5A6470
#define COL_CLOUD   0x26303A

static struct {
    run_t r;
    lv_timer_t *timer;
    uint32_t last_ms, over_ms, hold_ms;
    uint32_t best;
    float anim_t;
    float pebble_x[N_PEBBLES], cloud_x[N_CLOUDS];
    int shown_score;
    int8_t styled[RUN_MAX_OBS];   /* obstacle type the slot is drawn as, -1 none */
    lv_obj_t *kg, *kg_foot, *obs[RUN_MAX_OBS], *obs_b[RUN_MAX_OBS];
    lv_obj_t *pebble[N_PEBBLES], *cloud[N_CLOUDS];
    lv_obj_t *score, *best_l, *msg;
} s;

static lv_obj_t *part(lv_obj_t *parent, int x, int y, int w, int h, int radius, uint32_t color)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}

/* Side view, facing right, inside RUN_KG_W x RUN_KG_H (28 x 32). */
static lv_obj_t *kanguru(lv_obj_t *parent)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, RUN_KG_W, RUN_KG_H);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    part(box, 0, 22, 12, 5, 3, KFB_COLOR_KG_BODY);                  /* tail */
    part(box, 6, 11, 15, 18, LV_RADIUS_CIRCLE, KFB_COLOR_KG_BODY);  /* body */
    part(box, 14, 16, 6, 10, LV_RADIUS_CIRCLE, KFB_COLOR_KG_BELLY); /* belly */
    part(box, 15, 0, 4, 9, 2, KFB_COLOR_KG_BODY);                   /* ear */
    part(box, 16, 2, 2, 5, 1, KFB_COLOR_KG_EAR_IN);
    part(box, 14, 5, 12, 10, 5, KFB_COLOR_KG_BODY);                 /* head */
    part(box, 22, 8, 6, 6, LV_RADIUS_CIRCLE, KFB_COLOR_KG_MUZZLE);  /* snout */
    part(box, 20, 8, 2, 2, 1, KFB_COLOR_KG_DARK);                   /* eye */
    part(box, 19, 17, 4, 7, 2, KFB_COLOR_KG_BODY);                  /* arm */
    s.kg_foot = part(box, 9, 28, 13, 4, 2, KFB_COLOR_KG_BODY);      /* foot */
    return box;
}

static void show_msg(const char *text)
{
    lv_label_set_text(s.msg, text);
    if (text[0]) {
        lv_obj_remove_flag(s.msg, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s.msg, LV_OBJ_FLAG_HIDDEN);
    }
}

static void show_best(void)
{
    char b[32];
    snprintf(b, sizeof(b), "%s %lu", L("En iyi", "Best"), (unsigned long)s.best);
    lv_label_set_text(s.best_l, b);
}

static void start(void)
{
    run_start(&s.r);
    s.shown_score = -1;
    s.hold_ms = 0;
    show_msg("");
    kfb_power_hold_for(30);
}

static void on_touch(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        if (s.r.phase == RUN_READY) {
            start();
        } else if (s.r.phase == RUN_OVER) {
            if (lv_tick_elaps(s.over_ms) > 600) {   /* a tap still meant as a jump must not restart */
                start();
            }
            return;
        }
        run_press(&s.r);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        run_release(&s.r);
    }
}

static void game_over(void)
{
    s.over_ms = lv_tick_get();
    int score = run_score(&s.r);
    char b[64];
    if ((uint32_t)score > s.best) {
        s.best = (uint32_t)score;
        kfb_nvs_set_u32("kfb_run", "best", s.best);
        snprintf(b, sizeof(b), "%s\n%s", L("Yeni rekor!", "New best!"), L("Dokun: tekrar", "Tap: again"));
        show_best();
    } else {
        snprintf(b, sizeof(b), "%s\n%s", L("Oyun bitti", "Game over"), L("Dokun: tekrar", "Tap: again"));
    }
    show_msg(b);
}

static void frame(lv_timer_t *t)
{
    (void)t;
    uint32_t el = lv_tick_elaps(s.last_ms);
    s.last_ms = lv_tick_get();
    float dt = (float)el / 1000.0f;
    bool playing = s.r.phase == RUN_PLAYING;
    if (playing && run_step(&s.r, dt)) {
        game_over();
        playing = false;
    }
    if (playing) {
        s.hold_ms += el;
        if (s.hold_ms > 10000) {   /* keep the screen on while playing */
            s.hold_ms = 0;
            kfb_power_hold_for(30);
        }
    }

    /* Kanguru: little hops while running on the ground, legs out in the air */
    float speed = playing ? s.r.speed : 0;
    s.anim_t += playing ? dt : 0;
    int bob = 0;
    if (s.r.y <= 0 && playing) {
        bob = (int)(fabsf(sinf(s.anim_t * 14.0f)) * 3.0f);
    }
    lv_obj_set_pos(s.kg, RUN_KG_X, GROUND - RUN_KG_H - (int)s.r.y - bob);
    lv_obj_set_x(s.kg_foot, s.r.y > 0 ? 12 : 9);

    for (int i = 0; i < RUN_MAX_OBS; i++) {
        const run_obs_t *o = &s.r.obs[i];
        if (!o->active || s.r.phase == RUN_READY) {
            lv_obj_add_flag(s.obs[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(s.obs[i], LV_OBJ_FLAG_HIDDEN);
        if (s.styled[i] != (int8_t)o->type) {
            /* the slot now holds another kind of obstacle: new look */
            s.styled[i] = (int8_t)o->type;
            lv_obj_set_size(s.obs[i], o->w, o->h);
            uint32_t col = o->type == RUN_BUSH ? COL_BUSH : o->type == RUN_ROCK_L ? COL_ROCK_L : COL_ROCK;
            lv_obj_set_style_bg_color(s.obs[i], lv_color_hex(col), 0);
            lv_obj_set_style_radius(s.obs[i], o->type == RUN_BUSH ? LV_RADIUS_CIRCLE : o->h / 2, 0);
            if (o->type == RUN_ROCKS2) {
                lv_obj_set_size(s.obs[i], 16, o->h);   /* two small rocks side by side */
                lv_obj_set_size(s.obs_b[i], 16, o->h);
                lv_obj_set_style_bg_color(s.obs_b[i], lv_color_hex(col), 0);
            }
        }
        lv_obj_set_pos(s.obs[i], (int)o->x, GROUND - o->h);
        if (o->type == RUN_ROCKS2) {
            lv_obj_remove_flag(s.obs_b[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_pos(s.obs_b[i], (int)o->x + o->w - 16, GROUND - o->h);
        } else {
            lv_obj_add_flag(s.obs_b[i], LV_OBJ_FLAG_HIDDEN);
        }
    }

    for (int i = 0; i < N_PEBBLES; i++) {
        s.pebble_x[i] -= speed * dt;
        if (s.pebble_x[i] < -4) {
            s.pebble_x[i] += 250 + (float)(esp_random() % 40);
        }
        lv_obj_set_x(s.pebble[i], (int)s.pebble_x[i]);
    }
    for (int i = 0; i < N_CLOUDS; i++) {
        s.cloud_x[i] -= speed * 0.15f * dt;
        if (s.cloud_x[i] < -36) {
            s.cloud_x[i] += 290;
        }
        lv_obj_set_x(s.cloud[i], (int)s.cloud_x[i]);
    }

    int score = run_score(&s.r);
    if (score != s.shown_score) {
        s.shown_score = score;
        char b[16];
        snprintf(b, sizeof(b), "%d", score);
        lv_label_set_text(s.score, b);
    }
}

static void create(lv_obj_t *scr)
{
    memset(&s, 0, sizeof(s));
    kfb_nvs_get_u32("kfb_run", "best", &s.best);
    run_init(&s.r, esp_random());

    for (int i = 0; i < N_CLOUDS; i++) {
        s.cloud_x[i] = 60.0f + i * 130.0f;
        s.cloud[i] = part(scr, (int)s.cloud_x[i], 72 + i * 28, 34, 9, 5, COL_CLOUD);
    }
    part(scr, 0, GROUND, 240, 2, 0, COL_GROUND);
    for (int i = 0; i < N_PEBBLES; i++) {
        s.pebble_x[i] = 20.0f + i * 47.0f;
        s.pebble[i] = part(scr, (int)s.pebble_x[i], GROUND + 6 + (i * 5) % 12, 3 + i % 2, 2, 1, COL_GROUND);
    }
    for (int i = 0; i < RUN_MAX_OBS; i++) {
        s.styled[i] = -1;
        s.obs[i] = part(scr, -40, GROUND - 10, 1, 1, 6, COL_ROCK);
        s.obs_b[i] = part(scr, -40, GROUND - 10, 16, 14, 7, COL_ROCK);
        lv_obj_add_flag(s.obs[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s.obs_b[i], LV_OBJ_FLAG_HIDDEN);
    }
    s.kg = kanguru(scr);

    s.score = tui_label(scr, &kfb_font_ui_18, KFB_COLOR_TEXT, "0");
    lv_obj_align(s.score, LV_ALIGN_TOP_MID, 0, 24);
    s.best_l = tui_label(scr, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_align(s.best_l, LV_ALIGN_TOP_MID, 0, 46);
    show_best();
    s.msg = tui_label(scr, &kfb_font_ui_14, KFB_COLOR_ACCENT, "");
    lv_obj_set_style_text_align(s.msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s.msg, LV_ALIGN_TOP_MID, 0, 196);
    char b[96];
    snprintf(b, sizeof(b), "%s\n%s", L("Dokun: zıpla", "Tap: hop"), L("Basılı tut: uzun zıpla", "Hold: long jump"));
    show_msg(b);
    lv_obj_align(s.msg, LV_ALIGN_TOP_MID, 0, 186);

    /* the whole screen is the button */
    lv_obj_t *hit = lv_obj_create(scr);
    lv_obj_remove_style_all(hit);
    lv_obj_set_size(hit, 240, 240);
    lv_obj_add_flag(hit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(hit, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(hit, on_touch, LV_EVENT_ALL, NULL);

    s.last_ms = lv_tick_get();
    frame(NULL);
    s.timer = lv_timer_create(frame, FRAME_MS, NULL);
}

static void destroy(void)
{
    if (s.timer) {
        lv_timer_delete(s.timer);
        s.timer = NULL;
    }
}

const kfb_app_t kfb_app_run = {
    .id = "run",
    .name_tr = "Kanguru Koşusu",
    .name_en = "Kanguru Run",
    .icon = KFB_ICON_RUN,
    .create = create,
    .destroy = destroy,
};
