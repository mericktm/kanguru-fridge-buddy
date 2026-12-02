#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Frame clock for procedural animations.
 *
 * One LVGL timer drives every registered animator at the same rate, so the
 * whole UI can be slowed down or paused in one place (power profiles:
 * 24 FPS normal, 12 FPS power saving, 0 = paused). All callbacks run in the
 * LVGL task; every function here must be called with the display lock held
 * (or from the LVGL task itself). While the screen sleeps LVGL is stopped,
 * so no frames run at all. */

typedef void (*kfb_anim_fn_t)(uint32_t now_ms, uint32_t dt_ms, void *user);

#define KFB_ANIM_FPS_NORMAL  24
#define KFB_ANIM_FPS_SAVER   12
#define KFB_ANIM_MAX         8

esp_err_t kfb_anim_init(uint8_t fps);
int kfb_anim_add(kfb_anim_fn_t fn, void *user);   /* returns handle >= 0, or -1 */
void kfb_anim_remove(int handle);

void kfb_anim_set_fps(uint8_t fps);               /* 0 pauses, max 50 */
uint8_t kfb_anim_fps(void);
uint32_t kfb_anim_frame_count(void);              /* frames run since boot */

#ifdef __cplusplus
}
#endif
