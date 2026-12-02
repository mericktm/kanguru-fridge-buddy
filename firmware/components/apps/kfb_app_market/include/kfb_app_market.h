#pragma once

#include "kfb_app.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Phase 6: gold and currency (two apps, one data feed). */
extern const kfb_app_t kfb_app_gold;
extern const kfb_app_t kfb_app_fx;
/* Borsa Istanbul: three stocks chosen in the admin panel (kfb_stocks). */
extern const kfb_app_t kfb_app_stocks;

#ifdef __cplusplus
}
#endif
