#include "run_math.h"

#include <string.h>

static uint32_t rnd(run_t *r)
{
    /* xorshift32 */
    uint32_t x = r->rng ? r->rng : 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    r->rng = x;
    return x;
}

static float rndf(run_t *r)
{
    return (float)(rnd(r) & 0xFFFF) / 65535.0f;
}

void run_obs_size(run_type_t t, int *w, int *h)
{
    static const int sz[RUN_TYPES][2] = {
        [RUN_ROCK_S] = {16, 14},
        [RUN_ROCK_L] = {22, 22},
        [RUN_BUSH] = {30, 18},
        [RUN_ROCKS2] = {38, 14},   /* two small rocks: a long jump (hold) at low speed */
    };
    *w = sz[t][0];
    *h = sz[t][1];
}

void run_init(run_t *r, uint32_t seed)
{
    memset(r, 0, sizeof(*r));
    r->rng = seed ? seed : 1;
    r->speed = RUN_SPEED_MIN;
    r->phase = RUN_READY;
}

void run_start(run_t *r)
{
    uint32_t seed = r->rng;
    run_init(r, seed);
    r->phase = RUN_PLAYING;
    r->next_gap = 160;   /* a moment before the first obstacle */
}

void run_press(run_t *r)
{
    r->holding = true;
    if (r->phase == RUN_PLAYING && r->y <= 0.0f) {
        r->vy = RUN_JUMP_V;
        r->hold_t = 0;
    }
}

void run_release(run_t *r)
{
    r->holding = false;
}

static void spawn(run_t *r)
{
    for (int i = 0; i < RUN_MAX_OBS; i++) {
        run_obs_t *o = &r->obs[i];
        if (o->active) {
            continue;
        }
        /* the long double rock only once the game is under way */
        int types = r->dist > 1500 ? RUN_TYPES : RUN_ROCKS2;
        o->type = (run_type_t)(rnd(r) % (uint32_t)types);
        run_obs_size(o->type, &o->w, &o->h);
        o->x = RUN_SPAWN_X;
        o->active = true;
        /* gap: enough to land and jump again at this speed, plus a random part */
        r->next_gap = r->speed * 0.55f + 90.0f + o->w + rndf(r) * r->speed * 0.7f;
        return;
    }
}

bool run_step(run_t *r, float dt)
{
    if (r->phase != RUN_PLAYING) {
        return false;
    }
    if (dt > 0.05f) {
        dt = 0.05f;
    }
    if (dt <= 0) {
        return false;
    }
    r->t += dt;

    /* vertical: lower gravity while rising with the finger down (long jump) */
    if (r->y > 0.0f || r->vy > 0.0f) {
        bool soft = r->holding && r->vy > 0.0f && r->hold_t < RUN_HOLD_S;
        r->vy -= (soft ? RUN_G_HOLD : RUN_G) * dt;
        r->y += r->vy * dt;
        r->hold_t += dt;
        if (r->y <= 0.0f) {
            r->y = 0.0f;
            r->vy = 0.0f;
        }
    }

    /* horizontal */
    float dx = r->speed * dt;
    r->dist += dx;
    r->speed = RUN_SPEED_MIN + r->dist * 0.012f;
    if (r->speed > RUN_SPEED_MAX) {
        r->speed = RUN_SPEED_MAX;
    }
    r->next_gap -= dx;
    for (int i = 0; i < RUN_MAX_OBS; i++) {
        run_obs_t *o = &r->obs[i];
        if (o->active) {
            o->x -= dx;
            if (o->x + o->w < -10) {
                o->active = false;
            }
        }
    }
    if (r->next_gap <= 0) {
        spawn(r);
    }

    /* hit test: a smaller box than the drawing (feet and head are round) */
    float kx0 = RUN_KG_X + 6, kx1 = RUN_KG_X + RUN_KG_W - 6;
    float ky0 = r->y + 2;   /* feet */
    for (int i = 0; i < RUN_MAX_OBS; i++) {
        const run_obs_t *o = &r->obs[i];
        if (!o->active) {
            continue;
        }
        float ox0 = o->x + 3, ox1 = o->x + o->w - 3;
        float oy1 = (float)o->h - 3;   /* top of the obstacle */
        if (kx1 > ox0 && kx0 < ox1 && ky0 < oy1) {
            r->phase = RUN_OVER;
            return true;
        }
    }
    return false;
}

int run_score(const run_t *r)
{
    return (int)(r->dist / RUN_PX_PER_PT);
}
