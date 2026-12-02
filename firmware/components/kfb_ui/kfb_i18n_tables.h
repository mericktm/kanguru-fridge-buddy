/* Private: one table per language, defined in kfb_i18n_<lang>.c */
#pragma once

#include "kfb_i18n.h"

typedef struct {
    const char *strings[KFB_STR_COUNT];
    const char *days[7];     /* tm_wday order: Sunday first */
    const char *months[12];
} kfb_i18n_table_t;

extern const kfb_i18n_table_t kfb_i18n_tr_table;
extern const kfb_i18n_table_t kfb_i18n_en_table;
