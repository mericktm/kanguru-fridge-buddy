/* Host tests for Kanguru Run (physics, spawning, hits). Run: tests/host/run.sh */
#include <stdio.h>
#include "run_math.h"

static int fails, checks;
#define CHECK(c, ...)                                  \
    do {                                               \
        checks++;                                      \
        if (!(c)) {                                    \
            fails++;                                   \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
        }                                              \
    } while (0)

#define DT (1.0f / 30.0f)

static float peak(bool hold)
{
    run_t r;
    run_init(&r, 7);
    run_start(&r);
    run_press(&r);
    if (!hold) {
        run_release(&r);
    }
    float top = 0;
    for (int i = 0; i < 60; i++) {
        run_step(&r, DT);
        top = r.y > top ? r.y : top;
    }
    return top;
}

/* A simple player: jump when the next obstacle is close, hold for wide ones. */
static float bot(uint32_t seed, float seconds)
{
    run_t r;
    run_init(&r, seed);
    run_start(&r);
    for (int i = 0; i < (int)(seconds / DT); i++) {
        const run_obs_t *next = NULL;
        for (int k = 0; k < RUN_MAX_OBS; k++) {
            const run_obs_t *o = &r.obs[k];
            if (o->active && o->x + o->w > RUN_KG_X && (!next || o->x < next->x)) {
                next = o;
            }
        }
        if (next && r.y <= 0 && r.vy <= 0) {
            run_release(&r);
            /* jump so the top of the arc is over the obstacle */
            float d = (next->x + next->w / 2.0f) - (RUN_KG_X + RUN_KG_W / 2.0f);
            if (d < r.speed * (RUN_JUMP_V / RUN_G) * (next->w > 24 ? 1.15f : 1.0f)) {
                run_press(&r);
                if (next->w <= 24) {
                    run_release(&r);   /* a tap for the narrow ones */
                }
            }
        }
        if (run_step(&r, DT)) {
            return r.t;
        }
    }
    return seconds;
}

int main(void)
{
    float tap = peak(false), hold = peak(true);
    CHECK(tap > 40 && tap < 56, "tap jump ~45 px at 30 fps (%.1f)", tap);
    CHECK(hold > 80 && hold < 105, "held jump ~95 px (%.1f)", hold);
    CHECK(hold > 22 + 20 && tap > 22 + 10, "both clear the tallest rock");

    /* standing still: hit within a few seconds */
    run_t r;
    run_init(&r, 3);
    run_start(&r);
    float t = 0;
    while (!run_step(&r, DT) && t < 30) {
        t += DT;
    }
    CHECK(r.phase == RUN_OVER && t < 6, "no jumping: over in %.1f s", t);
    CHECK(run_score(&r) > 0, "some score");

    /* the game is playable: the bot survives a long time on several seeds */
    int long_runs = 0;
    for (uint32_t s = 1; s <= 20; s++) {
        float alive = bot(s, 180);
        long_runs += alive >= 180;
        if (alive < 180) {
            printf("  seed %u: bot hit at %.1f s\n", s, alive);
        }
    }
    CHECK(long_runs >= 18, "bot survives 3 min on %d/20 seeds", long_runs);

    /* speed rises and is capped */
    run_init(&r, 5);
    run_start(&r);
    r.dist = 1e6f;
    r.obs[0].active = false;
    run_step(&r, DT);
    CHECK(r.speed == RUN_SPEED_MAX, "speed cap");

    /* press while in the air does not jump again */
    run_init(&r, 9);
    run_start(&r);
    run_press(&r);
    run_step(&r, DT);
    float vy = r.vy;
    run_press(&r);
    CHECK(r.vy == vy, "no double jump");

    /* not playing: nothing moves */
    run_init(&r, 9);
    CHECK(!run_step(&r, DT) && r.dist == 0, "ready: still");
    printf("test_run: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
