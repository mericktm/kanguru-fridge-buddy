#pragma once

#include <stdbool.h>
#include "kfb_pet_math.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Persistent mood state (NVS "kfb_pet"), advanced by time (also the time the
 * device was off, when the clock is known) and by touches. LVGL task. */
void kfb_pet_init(void);
void kfb_pet_tick(void);                       /* call every few seconds */
void kfb_pet_on_touch(kfb_pet_touch_t t, int streak);
void kfb_pet_get(kfb_pet_t *out);
void kfb_pet_set(const kfb_pet_t *p);          /* console */
void kfb_pet_save(void);                       /* also before sleep (phase 9) */

#ifdef __cplusplus
}
#endif
