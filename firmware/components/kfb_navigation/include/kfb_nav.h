#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "kfb_app.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Navigation: gestures -> screens.
 *
 *   Home      swipe left/right   next / previous favorite (ring: home + favorites)
 *             swipe up           app menu
 *   Menu      swipe left/right   rotate (endless)
 *             tap centre icon    open app       tap side icon  rotate to it
 *             long press centre  add/remove favorite
 *             swipe down         home
 *   App       left edge -> right back (menu or home)
 *             bottom edge -> up  home
 *             swipe left/right   next / previous favorite (when opened as one)
 *   Anywhere  top edge -> down   quick settings; swipe up closes them
 *
 * The kfb_nav_* functions below take the display lock themselves (for the
 * console). Gesture handling runs in the LVGL task. */

esp_err_t kfb_nav_init(lv_obj_t *home_screen);

void kfb_nav_home(void);
void kfb_nav_menu(void);
bool kfb_nav_open(const char *app_id);
void kfb_nav_back(void);

/* Show a screen that is not an app (e.g. the phase-1 test screen). Edge
 * gestures (back / home) still leave it. The screen is not deleted. */
void kfb_nav_show_external(lv_obj_t *scr);

const char *kfb_nav_where(void);      /* "home", "menu", "app:<id>", ... */
void kfb_nav_set_gesture_log(bool on);

/* Quick settings (top-edge swipe down). */
void kfb_quick_open(void);
void kfb_quick_close(void);
bool kfb_quick_is_open(void);
void kfb_quick_apply_saved(void);     /* boot: brightness + power saver from NVS */
uint8_t kfb_quick_brightness(void);
bool kfb_quick_saver(void);
void kfb_quick_set_brightness(uint8_t percent);   /* saves to NVS */
void kfb_quick_set_saver(bool on);                /* saves to NVS */
/* Power manager (LVGL task or display lock held): */
void kfb_quick_reapply(void);                     /* brightness + fps again (after dim / wake) */
void kfb_quick_set_auto_saver(bool on);           /* battery <= 15 %: not saved */
bool kfb_quick_saver_active(void);                /* manual or automatic */
void kfb_quick_set_cap(uint8_t percent);          /* brightness ceiling, 100 = none */

/* The app on screen (NULL on home, menu, external screens). */
const kfb_app_t *kfb_nav_current_app(void);
bool kfb_nav_showing_external(lv_obj_t *scr);

#ifdef __cplusplus
}
#endif
