#pragma once

#include "kfb_app.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Tools: Wi-Fi analyzer, spirit level, decision (yes / no wheel). */
extern const kfb_app_t kfb_app_wifi;
extern const kfb_app_t kfb_app_level;
extern const kfb_app_t kfb_app_decision;

/* Console: screen-frame gravity (g), calibrated angles (deg), mode (0 flat, 1 upright). */
void kfb_level_debug(float *x, float *y, float *z, float *a, float *b, int *mode);
void kfb_level_reset_zero(void);

#ifdef __cplusplus
}
#endif
