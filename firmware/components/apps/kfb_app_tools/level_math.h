/* Spirit level maths (pure C, host tested in tests/host/test_feeds.c). */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    float x, y, z;   /* g, screen frame: X right, Y up, Z towards the viewer */
} lv3_t;

/* raw[3] = IMU x, y, z; map = KFB_IMU_SCREEN_X/Y/Z (sign * axis 1..3). */
lv3_t level_map(const float raw[3], int map_x, int map_y, int map_z);

typedef enum {
    LEVEL_FLAT = 0,   /* lying on its back: 2D bubble */
    LEVEL_WALL,       /* standing (e.g. on the fridge door): rotation in the screen plane */
} level_mode_t;

typedef struct {
    level_mode_t mode;
    float a;          /* flat: tilt about the screen Y axis (+ = right side high); wall: rotation,
                         clockwise +, relative to the nearest multiple of 90 deg */
    float b;          /* flat: tilt about the screen X axis (+ = top side high); wall: lean, + = top
                         towards the viewer */
    int quadrant;     /* wall: which edge is down, 0 = bottom, 1 = left, 2 = top, 3 = right */
} level_angles_t;

/* Mode with hysteresis: prev is the mode of the last call. */
level_angles_t level_angles(lv3_t g, level_mode_t prev);

/* Exponential filter + vibration detector. */
typedef struct {
    lv3_t f;          /* filtered */
    float mag[16];    /* recent |g| for the vibration check */
    uint8_t i, n;
    bool init;
} level_filter_t;

lv3_t level_filter(level_filter_t *st, lv3_t in, float alpha);
/* Standard deviation of |g| over the last samples (g). */
float level_shake(const level_filter_t *st);
