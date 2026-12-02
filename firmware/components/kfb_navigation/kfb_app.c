#include "kfb_app.h"

#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "kfb_i18n.h"
#include "kfb_storage.h"

static const char *TAG = "kfb_app";

#define MAX_APPS 24
#define FAV_NS   "kfb_nav"
#define FAV_KEY  "favs"
#define FAV_DEFAULT "clock,weather,timers"

static const kfb_app_t *s_apps[MAX_APPS];
static int s_app_count;

static const kfb_app_t *s_menu[MAX_APPS];
static int s_menu_count;

static const kfb_app_t *s_favs[KFB_FAV_MAX];
static int s_fav_count;

esp_err_t kfb_app_register(const kfb_app_t *app)
{
    if (!app || !app->id || !app->create || s_app_count >= MAX_APPS) {
        return ESP_ERR_INVALID_ARG;
    }
    if (kfb_app_find(app->id)) {
        return ESP_ERR_INVALID_STATE;
    }
    s_apps[s_app_count++] = app;
    if (!(app->flags & KFB_APP_HIDDEN)) {
        s_menu[s_menu_count++] = app;
    }
    return ESP_OK;
}

int kfb_app_count(void)
{
    return s_app_count;
}

const kfb_app_t *kfb_app_at(int index)
{
    return (index >= 0 && index < s_app_count) ? s_apps[index] : NULL;
}

const kfb_app_t *kfb_app_find(const char *id)
{
    for (int i = 0; i < s_app_count; i++) {
        if (strcmp(s_apps[i]->id, id) == 0) {
            return s_apps[i];
        }
    }
    return NULL;
}

const char *kfb_app_name(const kfb_app_t *app)
{
    if (!app) {
        return "";
    }
    if (kfb_i18n_lang() == KFB_LANG_TR && app->name_tr) {
        return app->name_tr;
    }
    return app->name_en ? app->name_en : app->id;
}

int kfb_app_menu_count(void)
{
    return s_menu_count;
}

const kfb_app_t *kfb_app_menu_at(int index)
{
    if (s_menu_count == 0) {
        return NULL;
    }
    index %= s_menu_count;
    if (index < 0) {
        index += s_menu_count;
    }
    return s_menu[index];
}

int kfb_app_menu_index_of(const kfb_app_t *app)
{
    for (int i = 0; i < s_menu_count; i++) {
        if (s_menu[i] == app) {
            return i;
        }
    }
    return -1;
}

/* ---------------- favorites ---------------- */

static void fav_save(void)
{
    char buf[KFB_FAV_MAX * 16 + 8] = "";
    for (int i = 0; i < s_fav_count; i++) {
        if (i) {
            strlcat(buf, ",", sizeof(buf));
        }
        strlcat(buf, s_favs[i]->id, sizeof(buf));
    }
    if (kfb_nvs_set_str(FAV_NS, FAV_KEY, buf[0] ? buf : "-") != ESP_OK) {
        ESP_LOGW(TAG, "favorites not saved");
    }
}

void kfb_fav_load(void)
{
    char buf[KFB_FAV_MAX * 16 + 8];
    if (kfb_nvs_get_str(FAV_NS, FAV_KEY, buf, sizeof(buf)) != ESP_OK) {
        strlcpy(buf, FAV_DEFAULT, sizeof(buf));
    }
    s_fav_count = 0;
    char *save = NULL;
    for (char *tok = strtok_r(buf, ",", &save); tok && s_fav_count < KFB_FAV_MAX; tok = strtok_r(NULL, ",", &save)) {
        const kfb_app_t *a = kfb_app_find(tok);
        if (a && !(a->flags & KFB_APP_HIDDEN) && !kfb_fav_is(a)) {
            s_favs[s_fav_count++] = a;
        }
    }
}

int kfb_fav_count(void)
{
    return s_fav_count;
}

const kfb_app_t *kfb_fav_at(int index)
{
    return (index >= 0 && index < s_fav_count) ? s_favs[index] : NULL;
}

bool kfb_fav_is(const kfb_app_t *app)
{
    for (int i = 0; i < s_fav_count; i++) {
        if (s_favs[i] == app) {
            return true;
        }
    }
    return false;
}

esp_err_t kfb_fav_toggle(const kfb_app_t *app)
{
    if (!app || (app->flags & KFB_APP_HIDDEN)) {
        return ESP_ERR_INVALID_ARG;
    }
    for (int i = 0; i < s_fav_count; i++) {
        if (s_favs[i] == app) {
            memmove(&s_favs[i], &s_favs[i + 1], (s_fav_count - i - 1) * sizeof(s_favs[0]));
            s_fav_count--;
            fav_save();
            return ESP_OK;
        }
    }
    if (s_fav_count >= KFB_FAV_MAX) {
        return ESP_ERR_NO_MEM;
    }
    s_favs[s_fav_count++] = app;
    fav_save();
    return ESP_OK;
}

esp_err_t kfb_fav_move(const kfb_app_t *app, int new_index)
{
    int from = -1;
    for (int i = 0; i < s_fav_count; i++) {
        if (s_favs[i] == app) {
            from = i;
        }
    }
    if (from < 0) {
        return ESP_ERR_NOT_FOUND;
    }
    if (new_index < 0) {
        new_index = 0;
    }
    if (new_index >= s_fav_count) {
        new_index = s_fav_count - 1;
    }
    const kfb_app_t *a = s_favs[from];
    if (new_index < from) {
        memmove(&s_favs[new_index + 1], &s_favs[new_index], (from - new_index) * sizeof(s_favs[0]));
    } else if (new_index > from) {
        memmove(&s_favs[from], &s_favs[from + 1], (new_index - from) * sizeof(s_favs[0]));
    }
    s_favs[new_index] = a;
    fav_save();
    return ESP_OK;
}

esp_err_t kfb_fav_set_list(const char *const *ids, int n)
{
    const kfb_app_t *list[KFB_FAV_MAX];
    int c = 0;
    for (int i = 0; i < n && c < KFB_FAV_MAX; i++) {
        const kfb_app_t *a = kfb_app_find(ids[i]);
        bool dup = false;
        for (int k = 0; k < c; k++) {
            dup |= list[k] == a;
        }
        if (a && !(a->flags & KFB_APP_HIDDEN) && !dup) {
            list[c++] = a;
        }
    }
    memcpy(s_favs, list, sizeof(list[0]) * (size_t)c);
    s_fav_count = c;
    fav_save();
    return ESP_OK;
}
