#include "kfb_nav.h"

#include <stdio.h>
#include <stdlib.h>
#include "esp_log.h"
#include "kfb_display.h"
#include "kfb_gesture.h"
#include "kfb_nav_priv.h"
#include "kfb_ui.h"

static const char *TAG = "kfb_nav";

#define LOAD_MS     250
#define BUSY_MS     320     /* ignore gestures while a transition runs */
#define QUEUE_LEN   8

typedef enum {
    NAV_HOME = 0,
    NAV_MENU,
    NAV_APP,
    NAV_EXTERNAL,
} nav_state_t;

static struct {
    lv_obj_t *home;
    lv_obj_t *menu;
    nav_state_t state;
    const kfb_app_t *app;      /* when NAV_APP */
    bool app_from_menu;
    int fav_pos;               /* -1 = home, 0..n-1 = favorite shown */
    uint32_t busy_until;
    bool log;

    kfb_gesture_t queue[QUEUE_LEN];
    volatile uint8_t q_head, q_tail;
    char where[40];
} s = {.fav_pos = -1};

/* ---------------- screen switching (LVGL task, lock held) ---------------- */

static void mark_busy(void)
{
    s.busy_until = lv_tick_get() + BUSY_MS;
}

static void leave_current(void)
{
    if (s.state == NAV_APP && s.app && s.app->destroy) {
        s.app->destroy();
    }
}

/* Old app screens are deleted after the animation; home, menu and external
 * screens are persistent. */
static void load(lv_obj_t *scr, lv_screen_load_anim_t anim)
{
    bool delete_old = s.state == NAV_APP;
    lv_screen_load_anim(scr, anim, LOAD_MS, 0, delete_old);
    mark_busy();
}

static void go_home(lv_screen_load_anim_t anim)
{
    if (s.state == NAV_HOME) {
        return;
    }
    leave_current();
    load(s.home, anim);
    s.state = NAV_HOME;
    s.app = NULL;
    s.fav_pos = -1;
}

static void go_menu(lv_screen_load_anim_t anim)
{
    if (s.state == NAV_MENU) {
        return;
    }
    leave_current();
    kfb_menu_reset_zoom();
    kfb_menu_refresh();
    load(s.menu, anim);
    s.state = NAV_MENU;
    s.app = NULL;
    s.fav_pos = -1;
}

static void open_app(const kfb_app_t *app, lv_screen_load_anim_t anim, bool from_menu, int fav_pos)
{
    if (!app) {
        return;
    }
    /* The old app's destroy() runs BEFORE the new create(): two apps can
     * share one source file and its static state (Gold / Currency). The old
     * screen stays visible for the animation; its timers are already gone. */
    leave_current();
    s.app = NULL;   /* destroyed; s.state still says the old screen is an app (deleted after the animation) */

    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, lv_color_hex(KFB_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    app->create(scr);

    load(scr, anim);
    s.state = NAV_APP;
    s.app = app;
    s.app_from_menu = from_menu;
    s.fav_pos = fav_pos;
    ESP_LOGI(TAG, "open %s", app->id);
}

static void launch_from_menu(const kfb_app_t *app)
{
    open_app(app, LV_SCR_LOAD_ANIM_FADE_IN, true, -1);
}

/* Home + favorites form a ring: -1 (home), 0 .. n-1. */
static void fav_step(int step)
{
    int n = kfb_fav_count();
    if (n == 0) {
        return;
    }
    int pos = s.fav_pos + step;
    if (pos >= n) {
        pos = -1;
    } else if (pos < -1) {
        pos = n - 1;
    }
    lv_screen_load_anim_t anim = step > 0 ? LV_SCR_LOAD_ANIM_MOVE_LEFT : LV_SCR_LOAD_ANIM_MOVE_RIGHT;
    if (pos == -1) {
        go_home(anim);
    } else {
        open_app(kfb_fav_at(pos), anim, false, pos);
    }
}

static void back(void)
{
    if (s.state == NAV_APP && s.app_from_menu) {
        go_menu(LV_SCR_LOAD_ANIM_MOVE_RIGHT);
    } else if (s.state != NAV_HOME) {
        go_home(LV_SCR_LOAD_ANIM_MOVE_RIGHT);
    }
}

/* ---------------- gesture handling ---------------- */

static bool is_swipe(const kfb_gesture_t *g, kfb_dir_t dir)
{
    return g->type == KFB_GESTURE_SWIPE && g->dir == dir;
}

static void handle(const kfb_gesture_t *g)
{
    if (s.log) {
        printf("gesture: %s  edge %d  (%d,%d) -> (%d,%d)  %u ms\n", kfb_gesture_name(g), g->edge, g->x0, g->y0,
               g->x, g->y, g->duration_ms);
    }
    if ((int32_t)(lv_tick_get() - s.busy_until) < 0) {
        return;
    }

    /* Quick settings own the screen while open. */
    if (kfb_quick_is_open()) {
        if (is_swipe(g, KFB_DIR_UP)) {
            kfb_quick_close_internal();
        }
        return;
    }
    if (is_swipe(g, KFB_DIR_DOWN) && g->edge == KFB_EDGE_TOP) {
        kfb_quick_open_internal();
        return;
    }

    /* The app may consume gestures first. */
    if (s.state == NAV_APP && s.app && s.app->on_gesture && s.app->on_gesture(g)) {
        return;
    }

    /* System edge gestures, everywhere except home. */
    if (s.state != NAV_HOME) {
        if (is_swipe(g, KFB_DIR_UP) && g->edge == KFB_EDGE_BOTTOM) {
            go_home(LV_SCR_LOAD_ANIM_MOVE_TOP);
            return;
        }
        if (is_swipe(g, KFB_DIR_RIGHT) && g->edge == KFB_EDGE_LEFT) {
            back();
            return;
        }
    }

    switch (s.state) {
    case NAV_HOME:
        if (is_swipe(g, KFB_DIR_LEFT)) {
            fav_step(+1);
        } else if (is_swipe(g, KFB_DIR_RIGHT)) {
            fav_step(-1);
        } else if (is_swipe(g, KFB_DIR_UP)) {
            go_menu(LV_SCR_LOAD_ANIM_MOVE_TOP);
        }
        break;

    case NAV_MENU:
        if (is_swipe(g, KFB_DIR_LEFT)) {
            kfb_menu_rotate(+1);
        } else if (is_swipe(g, KFB_DIR_RIGHT)) {
            kfb_menu_rotate(-1);
        } else if (is_swipe(g, KFB_DIR_DOWN)) {
            go_home(LV_SCR_LOAD_ANIM_MOVE_BOTTOM);
        } else if (g->type == KFB_GESTURE_TAP) {
            int dx = g->x - 120, dy = g->y - 104;
            if (dx * dx + dy * dy <= 50 * 50) {
                kfb_menu_launch(launch_from_menu);
                mark_busy();
            } else if (g->x < 80) {
                kfb_menu_rotate(-1);
            } else if (g->x > 160) {
                kfb_menu_rotate(+1);
            }
        } else if (g->type == KFB_GESTURE_LONG_PRESS) {
            int dx = g->x - 120, dy = g->y - 104;
            if (dx * dx + dy * dy <= 50 * 50) {
                kfb_fav_toggle(kfb_menu_current());
                kfb_menu_refresh();
            }
        }
        break;

    case NAV_APP:
        if (s.fav_pos >= 0 && g->edge == KFB_EDGE_NONE) {
            if (is_swipe(g, KFB_DIR_LEFT)) {
                fav_step(+1);
            } else if (is_swipe(g, KFB_DIR_RIGHT)) {
                fav_step(-1);
            }
        }
        break;

    case NAV_EXTERNAL:
        break;
    }
}

/* Runs in the LVGL task after the current input cycle: safe to switch screens. */
static void drain(void *arg)
{
    (void)arg;
    while (s.q_tail != s.q_head) {
        kfb_gesture_t g = s.queue[s.q_tail];
        s.q_tail = (uint8_t)((s.q_tail + 1) % QUEUE_LEN);
        handle(&g);
    }
}

/* Called from the touch read callback (LVGL task). */
static void on_gesture(const kfb_gesture_t *g, void *user)
{
    (void)user;
    uint8_t next = (uint8_t)((s.q_head + 1) % QUEUE_LEN);
    if (next == s.q_tail) {
        return; /* full: drop */
    }
    s.queue[s.q_head] = *g;
    s.q_head = next;
    lv_async_call(drain, NULL);
}

/* ---------------- public API ---------------- */

esp_err_t kfb_nav_init(lv_obj_t *home_screen)
{
    if (!home_screen || !kfb_display_lock(1000)) {
        return ESP_ERR_INVALID_STATE;
    }
    s.home = home_screen;
    s.menu = kfb_menu_create();
    s.state = NAV_HOME;
    kfb_fav_load();
    kfb_quick_apply_saved();
    kfb_notify_init_internal();
    kfb_display_unlock();
    kfb_gesture_set_listener(on_gesture, NULL);
    ESP_LOGI(TAG, "navigation ready: %d apps, %d favorites", kfb_app_count(), kfb_fav_count());
    return ESP_OK;
}

void kfb_nav_home(void)
{
    if (kfb_display_lock(500)) {
        if (s.state == NAV_HOME) {
            lv_screen_load(s.home);  /* re-show, e.g. after the boot screen */
        }
        go_home(LV_SCR_LOAD_ANIM_FADE_IN);
        kfb_display_unlock();
    }
}

void kfb_nav_menu(void)
{
    if (kfb_display_lock(500)) {
        go_menu(LV_SCR_LOAD_ANIM_FADE_IN);
        kfb_display_unlock();
    }
}

bool kfb_nav_open(const char *app_id)
{
    const kfb_app_t *app = kfb_app_find(app_id);
    if (!app || !kfb_display_lock(500)) {
        return false;
    }
    if (!(app->flags & KFB_APP_HIDDEN)) {
        kfb_menu_select(app);
    }
    open_app(app, LV_SCR_LOAD_ANIM_FADE_IN, !(app->flags & KFB_APP_HIDDEN), -1);
    kfb_display_unlock();
    return true;
}

void kfb_nav_back(void)
{
    if (kfb_display_lock(500)) {
        back();
        kfb_display_unlock();
    }
}

void kfb_nav_show_external(lv_obj_t *scr)
{
    if (!scr || !kfb_display_lock(500)) {
        return;
    }
    leave_current();
    load(scr, LV_SCR_LOAD_ANIM_FADE_IN);
    s.state = NAV_EXTERNAL;
    s.app = NULL;
    s.fav_pos = -1;
    kfb_display_unlock();
}

const char *kfb_nav_where(void)
{
    switch (s.state) {
    case NAV_HOME: return "home";
    case NAV_MENU: return "menu";
    case NAV_EXTERNAL: return "external screen";
    case NAV_APP:
        snprintf(s.where, sizeof(s.where), "app:%s%s", s.app ? s.app->id : "?",
                 s.fav_pos >= 0 ? " (favorite)" : s.app_from_menu ? " (from menu)" : "");
        return s.where;
    }
    return "?";
}

void kfb_nav_set_gesture_log(bool on)
{
    s.log = on;
}

const kfb_app_t *kfb_nav_current_app(void)
{
    return s.state == NAV_APP ? s.app : NULL;
}

bool kfb_nav_showing_external(lv_obj_t *scr)
{
    return s.state == NAV_EXTERNAL && lv_screen_active() == scr;
}
