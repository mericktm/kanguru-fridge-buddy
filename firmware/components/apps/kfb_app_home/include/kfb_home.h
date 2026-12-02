#pragma once

#include <stdbool.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Home screen: Wi-Fi and battery status, large 24-hour clock, date and the
 * Kanguru in the middle. These functions take the display lock themselves. */
void kfb_home_create(void);
void kfb_home_show(void);
lv_obj_t *kfb_home_screen(void);   /* for the navigation */

/* Auto mood: sleepy from 23:00 to 07:00, happy otherwise. Turned off when a
 * mood is forced from the console; `kanguru mood auto` turns it back on. */
void kfb_home_set_auto_mood(bool on);

/* Re-draws texts that depend on the language. */
void kfb_home_refresh(void);

#ifdef __cplusplus
}
#endif
