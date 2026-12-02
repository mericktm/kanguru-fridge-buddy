#pragma once

#include "kfb_app.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Phase 4 time apps. Registered by kfb_app_stubs_register() in menu order. */
extern const kfb_app_t kfb_app_clock;
extern const kfb_app_t kfb_app_world;
extern const kfb_app_t kfb_app_calendar;
extern const kfb_app_t kfb_app_timers;
/* Prayer times for the weather location (kfb_prayer). */
extern const kfb_app_t kfb_app_prayer;

#ifdef __cplusplus
}
#endif
