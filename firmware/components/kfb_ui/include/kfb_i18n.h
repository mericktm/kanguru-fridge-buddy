#pragma once

#include <stddef.h>
#include <time.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Device UI language. Strings live in kfb_i18n_tr.c / kfb_i18n_en.c.
 * A missing translation (NULL) falls back to English.
 * Safe mode never uses this: it is English only by specification. */

typedef enum {
    KFB_LANG_TR = 0,
    KFB_LANG_EN,
    KFB_LANG_COUNT,
} kfb_lang_t;

typedef enum {
    KFB_STR_TIME_NOT_SET = 0,
    KFB_STR_HELLO,
    KFB_STR_APPS,
    KFB_STR_FAVORITE,
    KFB_STR_COMING_SOON,
    KFB_STR_BRIGHTNESS,
    KFB_STR_SAVER,
    KFB_STR_WIFI,
    KFB_STR_TOUCH_TEST,
    KFB_STR_TAP_TARGET,
    KFB_STR_DONE,
    KFB_STR_COUNT,
} kfb_str_t;

/* Loads the saved language (NVS kfb_cfg/lang), default Turkish. */
void kfb_i18n_init(void);
kfb_lang_t kfb_i18n_lang(void);
esp_err_t kfb_i18n_set_lang(kfb_lang_t lang);   /* saves to NVS */

const char *kfb_tr(kfb_str_t id);

/* "19 Kasım Perşembe" / "Thursday, 19 November" */
void kfb_i18n_format_date(const struct tm *t, char *out, size_t cap);

/* "%87" in Turkish, "87%" in English. */
void kfb_i18n_format_percent(int percent, char *out, size_t cap);

#ifdef __cplusplus
}
#endif
