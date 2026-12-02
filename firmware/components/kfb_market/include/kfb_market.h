#pragma once

#include "esp_err.h"
#include "kfb_feed.h"
#include "kfb_mk_data.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t kfb_market_init(void);    /* cache + feed registration */
void kfb_market_get(kfb_market_t *out, kfb_feed_status_t *status);
void kfb_market_request(kfb_feed_req_t why);

#ifdef __cplusplus
}
#endif
