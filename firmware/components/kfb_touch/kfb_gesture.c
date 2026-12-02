#include "kfb_gesture.h"

#include <stdlib.h>
#include "board_pins.h"

static struct {
    kfb_gesture_cb_t cb;
    void *user;

    bool down;
    bool long_sent;
    bool moved;
    int16_t x0, y0, x, y;
    uint32_t t0;
    kfb_edge_t edge;

    uint32_t last_tap_ms;
    int16_t last_tap_x, last_tap_y;
    bool last_was_tap;
} g;

static kfb_edge_t edge_of(int16_t x, int16_t y)
{
    const int e = KFB_GESTURE_EDGE_PX;
    if (y < e) return KFB_EDGE_TOP;
    if (y >= KFB_LCD_V_RES - e) return KFB_EDGE_BOTTOM;
    if (x < e) return KFB_EDGE_LEFT;
    if (x >= KFB_LCD_H_RES - e) return KFB_EDGE_RIGHT;
    return KFB_EDGE_NONE;
}

static void emit(kfb_gesture_type_t type, kfb_dir_t dir, uint32_t now)
{
    if (!g.cb) {
        return;
    }
    kfb_gesture_t ev = {
        .type = type,
        .dir = dir,
        .edge = g.edge,
        .x0 = g.x0,
        .y0 = g.y0,
        .x = g.x,
        .y = g.y,
        .duration_ms = (uint16_t)((now - g.t0) > 65535 ? 65535 : (now - g.t0)),
    };
    g.cb(&ev, g.user);
}

void kfb_gesture_set_listener(kfb_gesture_cb_t cb, void *user)
{
    g.cb = cb;
    g.user = user;
}

void kfb_gesture_feed(bool pressed, int16_t x, int16_t y, uint32_t now)
{
    if (pressed && !g.down) {                     /* touch start */
        g.down = true;
        g.long_sent = false;
        g.moved = false;
        g.x0 = g.x = x;
        g.y0 = g.y = y;
        g.t0 = now;
        g.edge = edge_of(x, y);
        return;
    }
    if (pressed && g.down) {                      /* moving / holding */
        g.x = x;
        g.y = y;
        if (abs(x - g.x0) > KFB_GESTURE_TAP_MOVE || abs(y - g.y0) > KFB_GESTURE_TAP_MOVE) {
            g.moved = true;
        }
        if (!g.moved && !g.long_sent && (now - g.t0) >= KFB_GESTURE_LONG_MS) {
            g.long_sent = true;
            g.last_was_tap = false;
            emit(KFB_GESTURE_LONG_PRESS, KFB_DIR_NONE, now);
        }
        return;
    }
    if (!pressed && g.down) {                     /* release: classify */
        g.down = false;
        int dx = g.x - g.x0;
        int dy = g.y - g.y0;
        int adx = abs(dx), ady = abs(dy);
        g.last_was_tap = false;

        if (g.long_sent) {
            return;                               /* already handled */
        }
        if (adx >= KFB_GESTURE_SWIPE_PX || ady >= KFB_GESTURE_SWIPE_PX) {
            kfb_dir_t dir = adx >= ady ? (dx < 0 ? KFB_DIR_LEFT : KFB_DIR_RIGHT)
                                       : (dy < 0 ? KFB_DIR_UP : KFB_DIR_DOWN);
            emit(KFB_GESTURE_SWIPE, dir, now);
            return;
        }
        if (!g.moved && (now - g.t0) <= KFB_GESTURE_TAP_MS) {
            g.last_was_tap = true;
            emit(KFB_GESTURE_TAP, KFB_DIR_NONE, now);
            bool is_double = (now - g.last_tap_ms) <= KFB_GESTURE_DOUBLE_MS &&
                             abs(g.x - g.last_tap_x) < 30 && abs(g.y - g.last_tap_y) < 30;
            if (is_double) {
                emit(KFB_GESTURE_DOUBLE_TAP, KFB_DIR_NONE, now);
                g.last_tap_ms = 0;               /* a third tap starts over */
            } else {
                g.last_tap_ms = now;
                g.last_tap_x = g.x;
                g.last_tap_y = g.y;
            }
        }
    }
}

bool kfb_gesture_last_was_tap(void)
{
    return g.last_was_tap;
}

const char *kfb_gesture_name(const kfb_gesture_t *ev)
{
    switch (ev->type) {
    case KFB_GESTURE_TAP:        return "tap";
    case KFB_GESTURE_DOUBLE_TAP: return "double tap";
    case KFB_GESTURE_LONG_PRESS: return "long press";
    case KFB_GESTURE_SWIPE:
        switch (ev->dir) {
        case KFB_DIR_LEFT:  return "swipe left";
        case KFB_DIR_RIGHT: return "swipe right";
        case KFB_DIR_UP:    return "swipe up";
        case KFB_DIR_DOWN:  return "swipe down";
        default:            return "swipe";
        }
    }
    return "?";
}
