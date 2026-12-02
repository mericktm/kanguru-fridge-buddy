#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Software gesture recognizer, fed with raw CST816S points.
 *
 * The chip's own gesture codes do not say where a swipe started, which the
 * navigation needs (edge swipes), so gestures are recognised here.
 * Recognition runs in the LVGL task (inside the touch read callback);
 * listeners are called there too and must not delete screens directly:
 * defer with lv_async_call(). Thresholds are initial values, tuned on
 * hardware in phase 3. */

typedef enum {
    KFB_GESTURE_TAP = 0,
    KFB_GESTURE_DOUBLE_TAP,     /* sent in addition to the second TAP */
    KFB_GESTURE_LONG_PRESS,     /* sent while still pressed, once */
    KFB_GESTURE_SWIPE,
} kfb_gesture_type_t;

typedef enum {
    KFB_DIR_NONE = 0,
    KFB_DIR_LEFT,               /* finger moved towards the left */
    KFB_DIR_RIGHT,
    KFB_DIR_UP,
    KFB_DIR_DOWN,
} kfb_dir_t;

typedef enum {
    KFB_EDGE_NONE = 0,          /* started inside the screen */
    KFB_EDGE_LEFT,
    KFB_EDGE_RIGHT,
    KFB_EDGE_TOP,
    KFB_EDGE_BOTTOM,
} kfb_edge_t;

typedef struct {
    kfb_gesture_type_t type;
    kfb_dir_t dir;              /* swipes only */
    kfb_edge_t edge;            /* where the touch started */
    int16_t x0, y0;             /* start point */
    int16_t x, y;               /* end point (or current point for LONG_PRESS) */
    uint16_t duration_ms;
} kfb_gesture_t;

#define KFB_GESTURE_EDGE_PX     36   /* start this close to a side = edge gesture */
#define KFB_GESTURE_TAP_MOVE    12   /* max movement for tap / long press */
#define KFB_GESTURE_TAP_MS      350
#define KFB_GESTURE_LONG_MS     600
#define KFB_GESTURE_DOUBLE_MS   300
#define KFB_GESTURE_SWIPE_PX    40

typedef void (*kfb_gesture_cb_t)(const kfb_gesture_t *g, void *user);

/* One listener (the navigation). */
void kfb_gesture_set_listener(kfb_gesture_cb_t cb, void *user);

/* Called by the touch driver on every sample. */
void kfb_gesture_feed(bool pressed, int16_t x, int16_t y, uint32_t now_ms);

/* The last completed gesture (for widgets that also get LVGL clicks:
 * a swipe that ends on an object must not count as a tap on it). */
bool kfb_gesture_last_was_tap(void);

const char *kfb_gesture_name(const kfb_gesture_t *g);

#ifdef __cplusplus
}
#endif
