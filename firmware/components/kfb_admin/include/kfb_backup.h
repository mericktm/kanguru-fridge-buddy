#pragma once

/* Backup file (product spec 13.1, 13.2): versioned JSON with a CRC32.
 *
 *   {"format":"kanguru-fridge-buddy-backup","version":1,
 *    "firmware":"0.9.2+build.19","serial":"KFB-2026-A13E90","created":1763760000,
 *    "data":{"kfb_cfg":{"lang":0,"bright":80},"kfb_news":{"src0":"AA|https://..."}},
 *    "crc32":"1a2b3c4d"}
 *
 * Only the keys in the allowlist are written or restored: settings,
 * favourites, sources, the Kanguru's mood values, timer defaults. Wi-Fi
 * credentials, API keys, the serial number and hardware calibration are
 * never in a backup. Unknown keys in a file (other firmware) are skipped and
 * counted. Pure C + cJSON, host tested (tests/host/test_backup.c). */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KFB_BACKUP_FORMAT  "kanguru-fridge-buddy-backup"
#define KFB_BACKUP_VERSION 1
#define KFB_BACKUP_STR_MAX 200

typedef struct {
    const char *ns;
    const char *key;
    bool is_str;
} kfb_backup_key_t;

typedef struct {
    char ns[16];
    char key[16];
    bool is_str;
    uint32_t u32;
    char str[KFB_BACKUP_STR_MAX];
} kfb_backup_entry_t;

typedef struct {
    char firmware[32];
    char serial[24];
    int64_t created;
    int version;
} kfb_backup_meta_t;

/* The allowlist (NULL-terminated). */
const kfb_backup_key_t *kfb_backup_keys(void);
const kfb_backup_key_t *kfb_backup_find_key(const char *ns, const char *key);

uint32_t kfb_crc32(const void *data, size_t len);

/* malloc'd JSON text, NULL on error. */
char *kfb_backup_build(const kfb_backup_entry_t *e, int n, const kfb_backup_meta_t *meta);

typedef enum {
    KFB_BACKUP_OK = 0,
    KFB_BACKUP_E_JSON,       /* not JSON */
    KFB_BACKUP_E_FORMAT,     /* not a backup of this device type */
    KFB_BACKUP_E_VERSION,    /* newer format than this firmware knows */
    KFB_BACKUP_E_CRC,        /* changed or damaged */
} kfb_backup_err_t;

/* Validates everything before returning entries: nothing is applied by
 * this function. *skipped = keys not in the allowlist or with a wrong type. */
kfb_backup_err_t kfb_backup_parse(const char *json, size_t len, kfb_backup_entry_t *out, int max, int *n_out,
                                  int *skipped, kfb_backup_meta_t *meta);
const char *kfb_backup_err_str(kfb_backup_err_t e);

#ifdef __cplusplus
}
#endif
