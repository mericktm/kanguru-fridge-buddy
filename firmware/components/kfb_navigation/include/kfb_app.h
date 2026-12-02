#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "kfb_gesture.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------- Icons: minimalist white line icons ---------------- */
typedef enum {
    KFB_ICON_CLOCK = 0,
    KFB_ICON_WORLD,
    KFB_ICON_WEATHER,
    KFB_ICON_GOLD,
    KFB_ICON_FX,
    KFB_ICON_CALENDAR,
    KFB_ICON_NEWS,
    KFB_ICON_WIFI,
    KFB_ICON_LEVEL,
    KFB_ICON_TIMER,
    KFB_ICON_DICE,
    KFB_ICON_SETTINGS,
    KFB_ICON_TARGET,
    KFB_ICON_STOCKS,
    KFB_ICON_RUN,
    KFB_ICON_PRAYER,
    KFB_ICON_COUNT,
} kfb_icon_t;

/* size x size container with the icon drawn from LVGL primitives. */
lv_obj_t *kfb_icon_create(lv_obj_t *parent, kfb_icon_t icon, int size, lv_color_t color);

/* ---------------- Apps ----------------
 * Apps are compiled into the firmware and registered at boot. The
 * navigation creates a fresh screen when an app opens and deletes it when
 * the app closes, so only one app's widgets live in RAM at a time. */

#define KFB_APP_HIDDEN     (1u << 0)   /* not in the menu (diagnostic apps) */
#define KFB_APP_KEEP_AWAKE (1u << 1)   /* screen stays on while open (spirit level), max 10 min */

typedef struct {
    const char *id;                 /* "weather" */
    const char *name_tr;
    const char *name_en;
    kfb_icon_t icon;
    uint32_t flags;
    /* Build the UI into scr. Runs in the LVGL task. */
    void (*create)(lv_obj_t *scr);
    /* Optional: stop timers. The screen itself is deleted by the navigation. */
    void (*destroy)(void);
    /* Optional: return true to consume a gesture (e.g. an app that pages
     * with horizontal swipes). Edge gestures for back/home still work unless
     * consumed. */
    bool (*on_gesture)(const kfb_gesture_t *g);
} kfb_app_t;

esp_err_t kfb_app_register(const kfb_app_t *app);
int kfb_app_count(void);
const kfb_app_t *kfb_app_at(int index);
const kfb_app_t *kfb_app_find(const char *id);
const char *kfb_app_name(const kfb_app_t *app);   /* in the device language */

/* Menu order: all apps without KFB_APP_HIDDEN, in registration order. */
int kfb_app_menu_count(void);
const kfb_app_t *kfb_app_menu_at(int index);
int kfb_app_menu_index_of(const kfb_app_t *app);

/* ---------------- Favorites ----------------
 * Ordered list saved in NVS (kfb_nav/favs). Home and the favorites form a
 * ring that left/right swipes walk through. */
#define KFB_FAV_MAX 8

void kfb_fav_load(void);
int kfb_fav_count(void);
const kfb_app_t *kfb_fav_at(int index);
bool kfb_fav_is(const kfb_app_t *app);
esp_err_t kfb_fav_toggle(const kfb_app_t *app);
esp_err_t kfb_fav_move(const kfb_app_t *app, int new_index);
/* Replace the whole list (admin panel; display lock held). Unknown or
 * hidden ids are skipped. */
esp_err_t kfb_fav_set_list(const char *const *ids, int n);

#ifdef __cplusplus
}
#endif
