#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* GC9A01 panel + LVGL (via esp_lvgl_port). LVGL runs in its own task on core 1.
 * Any LVGL call from another task must be wrapped in kfb_display_lock/unlock. */
esp_err_t kfb_display_init(void);
lv_display_t *kfb_display_get(void);

bool kfb_display_lock(uint32_t timeout_ms);
void kfb_display_unlock(void);

/* Backlight 0..100 % (LEDC PWM on GPIO2). */
void kfb_backlight_set(uint8_t percent);
uint8_t kfb_backlight_get(void);

/* Screen off: backlight 0, LVGL paused, panel in sleep mode.
 * Screen on: restores the previous brightness and redraws. */
esp_err_t kfb_display_sleep(bool sleep);
bool kfb_display_is_sleeping(void);

#ifdef __cplusplus
}
#endif
