#include "kfb_i18n.h"

#include <stdio.h>
#include "kfb_i18n_tables.h"
#include "kfb_storage.h"

#define LANG_NS  "kfb_cfg"
#define LANG_KEY "lang"

static kfb_lang_t s_lang = KFB_LANG_TR;

static const kfb_i18n_table_t *table(kfb_lang_t lang)
{
    return lang == KFB_LANG_EN ? &kfb_i18n_en_table : &kfb_i18n_tr_table;
}

void kfb_i18n_init(void)
{
    uint32_t v = 0;
    if (kfb_nvs_get_u32(LANG_NS, LANG_KEY, &v) == ESP_OK && v < KFB_LANG_COUNT) {
        s_lang = (kfb_lang_t)v;
    }
}

kfb_lang_t kfb_i18n_lang(void)
{
    return s_lang;
}

esp_err_t kfb_i18n_set_lang(kfb_lang_t lang)
{
    if (lang >= KFB_LANG_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }
    s_lang = lang;
    return kfb_nvs_set_u32(LANG_NS, LANG_KEY, (uint32_t)lang);
}

const char *kfb_tr(kfb_str_t id)
{
    if (id >= KFB_STR_COUNT) {
        return "";
    }
    const char *s = table(s_lang)->strings[id];
    if (!s) {
        s = kfb_i18n_en_table.strings[id];
    }
    return s ? s : "";
}

void kfb_i18n_format_date(const struct tm *t, char *out, size_t cap)
{
    const kfb_i18n_table_t *tb = table(s_lang);
    int wd = (t->tm_wday >= 0 && t->tm_wday < 7) ? t->tm_wday : 0;
    int mo = (t->tm_mon >= 0 && t->tm_mon < 12) ? t->tm_mon : 0;
    if (s_lang == KFB_LANG_EN) {
        snprintf(out, cap, "%s, %d %s", tb->days[wd], t->tm_mday, tb->months[mo]);
    } else {
        snprintf(out, cap, "%d %s %s", t->tm_mday, tb->months[mo], tb->days[wd]);
    }
}

void kfb_i18n_format_percent(int percent, char *out, size_t cap)
{
    if (percent < 0) {
        snprintf(out, cap, "--");
    } else if (s_lang == KFB_LANG_TR) {
        snprintf(out, cap, "%%%d", percent);
    } else {
        snprintf(out, cap, "%d%%", percent);
    }
}
