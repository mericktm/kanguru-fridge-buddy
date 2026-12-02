#pragma once

#include "esp_err.h"
#include "kfb_feed.h"
#include "kfb_pr_data.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t kfb_prayer_init(void);    /* cache + feed registration */
/* Copy of the stored calendar (large: use a heap or static buffer). */
void kfb_prayer_get(kfb_prayer_t *out, kfb_feed_status_t *status);
void kfb_prayer_request(kfb_feed_req_t why);

#ifdef __cplusplus
}
#endif
