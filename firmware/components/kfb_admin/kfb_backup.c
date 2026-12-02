#include "kfb_backup.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"

static const kfb_backup_key_t k_keys[] = {
    {"kfb_cfg", "lang", false},    {"kfb_cfg", "bright", false},  {"kfb_cfg", "saver", false},
    {"kfb_cfg", "chg_on", false},  {"kfb_cfg", "tz", false},      {"kfb_nav", "favs", true},
    {"kfb_wx", "loc", true},       {"kfb_wx", "base", true},      {"kfb_news", "src0", true},
    {"kfb_news", "src1", true},    {"kfb_news", "src2", true},    {"kfb_news", "src3", true},
    {"kfb_mk", "url", true},       {"kfb_pet", "hea", false},     {"kfb_tmr", "cd_s", false},
    {"kfb_tmr", "pomo_w", false},  {"kfb_tmr", "pomo_b", false},  {"kfb_st", "syms", true},
    {"kfb_st", "base", true},      {"kfb_run", "best", false},    {"kfb_cfg", "scr_off", false},
    {NULL, NULL, false},
};

const kfb_backup_key_t *kfb_backup_keys(void)
{
    return k_keys;
}

const kfb_backup_key_t *kfb_backup_find_key(const char *ns, const char *key)
{
    for (const kfb_backup_key_t *k = k_keys; k->ns; k++) {
        if (!strcmp(k->ns, ns) && !strcmp(k->key, key)) {
            return k;
        }
    }
    return NULL;
}

uint32_t kfb_crc32(const void *data, size_t len)
{
    const uint8_t *p = data;
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) {
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        }
    }
    return ~c;
}

static uint32_t data_crc(const cJSON *data)
{
    char *txt = cJSON_PrintUnformatted(data);
    if (!txt) {
        return 0;
    }
    uint32_t c = kfb_crc32(txt, strlen(txt));
    cJSON_free(txt);
    return c;
}

char *kfb_backup_build(const kfb_backup_entry_t *e, int n, const kfb_backup_meta_t *meta)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *data = cJSON_CreateObject();
    if (!root || !data) {
        cJSON_Delete(root);
        cJSON_Delete(data);
        return NULL;
    }
    cJSON_AddStringToObject(root, "format", KFB_BACKUP_FORMAT);
    cJSON_AddNumberToObject(root, "version", KFB_BACKUP_VERSION);
    cJSON_AddStringToObject(root, "firmware", meta->firmware);
    cJSON_AddStringToObject(root, "serial", meta->serial);
    cJSON_AddNumberToObject(root, "created", (double)meta->created);
    for (int i = 0; i < n; i++) {
        if (!kfb_backup_find_key(e[i].ns, e[i].key)) {
            continue;   /* never write anything outside the allowlist */
        }
        cJSON *ns = cJSON_GetObjectItemCaseSensitive(data, e[i].ns);
        if (!ns) {
            ns = cJSON_AddObjectToObject(data, e[i].ns);
        }
        if (e[i].is_str) {
            cJSON_AddStringToObject(ns, e[i].key, e[i].str);
        } else {
            cJSON_AddNumberToObject(ns, e[i].key, (double)e[i].u32);
        }
    }
    char crc[12];
    snprintf(crc, sizeof(crc), "%08lx", (unsigned long)data_crc(data));
    cJSON_AddItemToObject(root, "data", data);
    cJSON_AddStringToObject(root, "crc32", crc);
    char *out = cJSON_Print(root);
    cJSON_Delete(root);
    return out;
}

kfb_backup_err_t kfb_backup_parse(const char *json, size_t len, kfb_backup_entry_t *out, int max, int *n_out,
                                  int *skipped, kfb_backup_meta_t *meta)
{
    *n_out = 0;
    *skipped = 0;
    memset(meta, 0, sizeof(*meta));
    cJSON *root = cJSON_ParseWithLength(json, len);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return KFB_BACKUP_E_JSON;
    }
    kfb_backup_err_t err = KFB_BACKUP_OK;
    const cJSON *fmt = cJSON_GetObjectItemCaseSensitive(root, "format");
    const cJSON *ver = cJSON_GetObjectItemCaseSensitive(root, "version");
    const cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "data");
    const cJSON *crc = cJSON_GetObjectItemCaseSensitive(root, "crc32");
    if (!cJSON_IsString(fmt) || strcmp(fmt->valuestring, KFB_BACKUP_FORMAT) || !cJSON_IsNumber(ver) ||
        !cJSON_IsObject(data) || !cJSON_IsString(crc)) {
        err = KFB_BACKUP_E_FORMAT;
    } else if (ver->valueint > KFB_BACKUP_VERSION || ver->valueint < 1) {
        err = KFB_BACKUP_E_VERSION;
    } else if (strtoul(crc->valuestring, NULL, 16) != data_crc(data)) {
        err = KFB_BACKUP_E_CRC;
    }
    if (err == KFB_BACKUP_OK) {
        meta->version = ver->valueint;
        const cJSON *f = cJSON_GetObjectItemCaseSensitive(root, "firmware");
        const cJSON *s = cJSON_GetObjectItemCaseSensitive(root, "serial");
        const cJSON *c = cJSON_GetObjectItemCaseSensitive(root, "created");
        if (cJSON_IsString(f)) {
            snprintf(meta->firmware, sizeof(meta->firmware), "%.*s", (int)sizeof(meta->firmware) - 1, f->valuestring);
        }
        if (cJSON_IsString(s)) {
            snprintf(meta->serial, sizeof(meta->serial), "%.*s", (int)sizeof(meta->serial) - 1, s->valuestring);
        }
        meta->created = cJSON_IsNumber(c) ? (int64_t)c->valuedouble : 0;

        const cJSON *ns;
        cJSON_ArrayForEach(ns, data)
        {
            const cJSON *item;
            cJSON_ArrayForEach(item, ns)
            {
                const kfb_backup_key_t *k =
                    cJSON_IsObject(ns) ? kfb_backup_find_key(ns->string, item->string) : NULL;
                bool ok = k && (k->is_str ? cJSON_IsString(item) && strlen(item->valuestring) < KFB_BACKUP_STR_MAX
                                          : cJSON_IsNumber(item) && item->valuedouble >= 0 &&
                                                item->valuedouble <= 4294967295.0);
                if (!ok || *n_out >= max) {
                    (*skipped)++;
                    continue;
                }
                kfb_backup_entry_t *e = &out[(*n_out)++];
                memset(e, 0, sizeof(*e));
                snprintf(e->ns, sizeof(e->ns), "%s", k->ns);
                snprintf(e->key, sizeof(e->key), "%s", k->key);
                e->is_str = k->is_str;
                if (k->is_str) {
                    snprintf(e->str, sizeof(e->str), "%s", item->valuestring);
                } else {
                    e->u32 = (uint32_t)item->valuedouble;
                }
            }
            if (!cJSON_IsObject(ns)) {
                (*skipped)++;
            }
        }
    }
    cJSON_Delete(root);
    return err;
}

const char *kfb_backup_err_str(kfb_backup_err_t e)
{
    switch (e) {
    case KFB_BACKUP_OK:        return "ok";
    case KFB_BACKUP_E_JSON:    return "not a JSON file";
    case KFB_BACKUP_E_FORMAT:  return "not a Kanguru Fridge Buddy backup";
    case KFB_BACKUP_E_VERSION: return "made by a newer firmware";
    case KFB_BACKUP_E_CRC:     return "damaged or edited (CRC mismatch)";
    }
    return "?";
}
