#pragma once

#include "esp_err.h"
#include "kfb_feed.h"
#include "kfb_st_data.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KFB_ST_NS        "kfb_st"
#define KFB_ST_KEY_SYMS  "syms"     /* "THYAO,ASELS,BIMAS" */
#define KFB_ST_KEY_API   "apikey"   /* oanor.com key (admin panel only) */
#define KFB_ST_KEY_BASE  "base"
#define KFB_ST_BASE_DEFAULT "https://api.oanor.com/borsaistanbul-api"

esp_err_t kfb_stocks_init(void);    /* cache + feed registration */
/* Values in the configured order; out->s[i].sym empty past the list. */
void kfb_stocks_get(kfb_stocks_t *out, kfb_feed_status_t *status);
int kfb_stocks_symbols(char out[KFB_ST_MAX][KFB_ST_SYM_LEN]);
/* Validates, stores and refreshes. Returns how many were kept; *bad counts
 * the rejected entries. */
int kfb_stocks_set_symbols(const char *list, int *bad);
void kfb_stocks_request(kfb_feed_req_t why);
/* "yahoo" or "oanor": the source the next refresh uses. */
const char *kfb_stocks_source(void);

#ifdef __cplusplus
}
#endif
