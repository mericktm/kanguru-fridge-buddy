/* Host tests for the spirit level maths. Run: tests/host/run.sh */
#include <math.h>
#include <stdio.h>
#include "level_math.h"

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
#define NEAR(a, b, e) (fabsf((a) - (b)) < (e))
#define D2R 0.01745329f

int main(void)
{
    float raw[3] = {0.1f, -0.2f, 0.9f};
    lv3_t m = level_map(raw, -2, +1, +3);
    CHECK(NEAR(m.x, 0.2f, 1e-6) && NEAR(m.y, 0.1f, 1e-6) && NEAR(m.z, 0.9f, 1e-6), "map");

    /* flat, right side raised 3 deg */
    lv3_t g = {sinf(3 * D2R), 0, cosf(3 * D2R)};
    level_angles_t a = level_angles(g, LEVEL_FLAT);
    CHECK(a.mode == LEVEL_FLAT && NEAR(a.a, 3, 0.01) && NEAR(a.b, 0, 0.01), "flat x %f", a.a);
    g = (lv3_t){0, -sinf(5 * D2R), -cosf(5 * D2R)};   /* face down, top lowered */
    a = level_angles(g, LEVEL_FLAT);
    CHECK(NEAR(a.b, -5, 0.01), "face down %f", a.b);

    /* standing upright, rotated 2 deg clockwise */
    g = (lv3_t){-sinf(2 * D2R), cosf(2 * D2R), 0};
    a = level_angles(g, LEVEL_FLAT);   /* switches mode */
    CHECK(a.mode == LEVEL_WALL && NEAR(a.a, 2, 0.01) && a.quadrant == 0, "wall %f q%d", a.a, a.quadrant);
    /* on its left edge, 1 deg off */
    g = (lv3_t){cosf(1 * D2R), sinf(1 * D2R), 0};
    a = level_angles(g, LEVEL_WALL);
    CHECK(NEAR(fabsf(a.a), 1, 0.01) && (a.quadrant == 3 || a.quadrant == 1), "side %f q%d", a.a, a.quadrant);
    /* leaning back 10 deg: still wall, lean -10 */
    g = (lv3_t){0, cosf(10 * D2R), -sinf(10 * D2R)};
    a = level_angles(g, LEVEL_WALL);
    CHECK(a.mode == LEVEL_WALL && NEAR(a.b, -10, 0.01), "lean %f", a.b);
    /* hysteresis: 40 deg from flat stays flat, 50 deg switches */
    g = (lv3_t){0, sinf(40 * D2R), cosf(40 * D2R)};
    CHECK(level_angles(g, LEVEL_FLAT).mode == LEVEL_FLAT, "hyst flat");
    g = (lv3_t){0, sinf(50 * D2R), cosf(50 * D2R)};
    CHECK(level_angles(g, LEVEL_FLAT).mode == LEVEL_WALL, "to wall");
    CHECK(level_angles((lv3_t){0, 0, 0}, LEVEL_WALL).mode == LEVEL_WALL, "no data");

    level_filter_t f = {0};
    for (int i = 0; i < 100; i++) {
        level_filter(&f, (lv3_t){0, 1, 0}, 0.15f);
    }
    CHECK(level_shake(&f) < 1e-4 && NEAR(f.f.y, 1, 1e-4), "steady");
    for (int i = 0; i < 16; i++) {
        level_filter(&f, (lv3_t){0, i % 2 ? 1.3f : 0.7f, 0}, 0.15f);
    }
    CHECK(level_shake(&f) > 0.2f, "shake %f", level_shake(&f));

    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
