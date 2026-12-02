#pragma once

/* Kanguru Run: an endless runner. Pure C, host tested (tests/host/test_run.c).
 * Units: pixels and seconds. x grows to the right, height above the ground
 * grows up. The Kanguru stays at RUN_KG_X; obstacles come from the right. */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RUN_KG_X        48     /* left edge of the Kanguru box */
#define RUN_KG_W        28
#define RUN_KG_H        32
#define RUN_SPAWN_X     250    /* new obstacles start here (off screen) */
#define RUN_MAX_OBS     4
#define RUN_JUMP_V      450.0f
#define RUN_G_HOLD      900.0f    /* while the finger stays down (first RUN_HOLD_S) */
#define RUN_G           2000.0f
#define RUN_HOLD_S      0.25f
#define RUN_SPEED_MIN   150.0f
#define RUN_SPEED_MAX   330.0f
#define RUN_PX_PER_PT   12.0f     /* score: one point per this many pixels */

typedef enum { RUN_ROCK_S = 0, RUN_ROCK_L, RUN_BUSH, RUN_ROCKS2, RUN_TYPES } run_type_t;

typedef struct {
    bool active;
    run_type_t type;
    float x;      /* left edge */
    int w, h;
} run_obs_t;

typedef enum { RUN_READY = 0, RUN_PLAYING, RUN_OVER } run_phase_t;

typedef struct {
    run_phase_t phase;
    float y, vy;          /* height of the feet above the ground, up speed */
    float hold_t;         /* seconds since the jump started (for the hold gravity) */
    bool holding;
    float speed;
    float dist;           /* pixels run */
    float next_gap;       /* pixels until the next obstacle may spawn */
    float t;              /* seconds played */
    run_obs_t obs[RUN_MAX_OBS];
    uint32_t rng;
} run_t;

void run_init(run_t *r, uint32_t seed);
void run_start(run_t *r);
/* Finger down: jumps if on the ground. Finger up: ends the long jump. */
void run_press(run_t *r);
void run_release(run_t *r);
/* Advance by dt (clamped). Returns true on the step the Kanguru hits something. */
bool run_step(run_t *r, float dt);
int run_score(const run_t *r);
void run_obs_size(run_type_t t, int *w, int *h);

#ifdef __cplusplus
}
#endif
