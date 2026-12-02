#include "level_math.h"

#include <math.h>

#define RAD2DEG 57.2957795f

static float pick(const float raw[3], int m)
{
    int axis = m < 0 ? -m : m;
    float v = (axis >= 1 && axis <= 3) ? raw[axis - 1] : 0.0f;
    return m < 0 ? -v : v;
}

lv3_t level_map(const float raw[3], int mx, int my, int mz)
{
    return (lv3_t){pick(raw, mx), pick(raw, my), pick(raw, mz)};
}

level_angles_t level_angles(lv3_t g, level_mode_t prev)
{
    level_angles_t r = {.mode = prev};
    float n = sqrtf(g.x * g.x + g.y * g.y + g.z * g.z);
    if (n < 0.2f) {
        return r;   /* free fall / no data: keep the mode, zero angles */
    }
    float zr = fabsf(g.z) / n;
    /* Hysteresis: flat above ~35 deg from vertical... switch at 0.80 / 0.70. */
    if (prev == LEVEL_WALL && zr > 0.80f) {
        r.mode = LEVEL_FLAT;
    } else if (prev == LEVEL_FLAT && zr < 0.70f) {
        r.mode = LEVEL_WALL;
    }
    if (r.mode == LEVEL_FLAT) {
        float z = g.z >= 0 ? g.z : -g.z;   /* face down works the same */
        r.a = atan2f(g.x, z) * RAD2DEG;
        r.b = atan2f(g.y, z) * RAD2DEG;
        return r;
    }
    /* Rotation of "up" in the screen plane: 0 when the bottom edge is down. */
    float rot = atan2f(-g.x, g.y) * RAD2DEG;   /* -180..180, clockwise + */
    int q = (int)lroundf(rot / 90.0f);
    r.a = rot - (float)q * 90.0f;
    r.quadrant = (q % 4 + 4) % 4;
    r.b = atan2f(g.z, sqrtf(g.x * g.x + g.y * g.y)) * RAD2DEG;
    return r;
}

lv3_t level_filter(level_filter_t *st, lv3_t in, float alpha)
{
    if (!st->init) {
        st->f = in;
        st->init = true;
    } else {
        st->f.x += alpha * (in.x - st->f.x);
        st->f.y += alpha * (in.y - st->f.y);
        st->f.z += alpha * (in.z - st->f.z);
    }
    st->mag[st->i] = sqrtf(in.x * in.x + in.y * in.y + in.z * in.z);
    st->i = (uint8_t)((st->i + 1) % 16);
    if (st->n < 16) {
        st->n++;
    }
    return st->f;
}

float level_shake(const level_filter_t *st)
{
    if (st->n < 4) {
        return 0;
    }
    float mean = 0;
    for (int i = 0; i < st->n; i++) {
        mean += st->mag[i];
    }
    mean /= st->n;
    float var = 0;
    for (int i = 0; i < st->n; i++) {
        var += (st->mag[i] - mean) * (st->mag[i] - mean);
    }
    return sqrtf(var / st->n);
}
