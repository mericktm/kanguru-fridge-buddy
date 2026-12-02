#pragma once

#include <stdbool.h>
#include "kfb_app.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Phase 9: setup wizard (hidden app "setup"). */
extern const kfb_app_t kfb_app_setup;

/* First boot, or after a factory reset: not finished and not skipped. */
bool kfb_setup_needed(void);
/* LVGL task / lock held. wifi_only: just the Wi-Fi step (Settings > Wi-Fi). */
void kfb_setup_start(bool wifi_only);

#ifdef __cplusplus
}
#endif
