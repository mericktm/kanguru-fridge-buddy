#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KFB_FS_BASE "/data"

/* NVS + LittleFS ("storage" partition mounted at /data). */
esp_err_t kfb_storage_init(void);
bool kfb_fs_mounted(void);
esp_err_t kfb_fs_info(size_t *total_bytes, size_t *used_bytes);

/* Write path.tmp, fsync, then rename over path. A power cut leaves either
 * the old or the new file, never a half-written one. */
esp_err_t kfb_fs_write_atomic(const char *path, const void *data, size_t len);

/* Reads up to cap bytes. *out_len receives the bytes read. */
esp_err_t kfb_fs_read(const char *path, void *buf, size_t cap, size_t *out_len);

/* Small typed NVS helpers (namespace + key, both <= 15 chars). */
esp_err_t kfb_nvs_get_str(const char *ns, const char *key, char *out, size_t cap);
esp_err_t kfb_nvs_set_str(const char *ns, const char *key, const char *value);
esp_err_t kfb_nvs_get_u32(const char *ns, const char *key, uint32_t *out);
esp_err_t kfb_nvs_set_u32(const char *ns, const char *key, uint32_t value);

/* Device identity: KFB-<year>-<last 3 bytes of base MAC>.
 * Generated on first boot, kept in its own NVS namespace ("kfb_id"),
 * which factory reset will never erase. */
esp_err_t kfb_identity_init(void);
const char *kfb_serial(void);

/* Factory reset (product spec 17): erases every NVS namespace except the
 * identity and hardware calibration, and every file in /data. The caller
 * restarts the device afterwards. */
esp_err_t kfb_factory_reset(void);

/* Power-cut test helpers for the atomic write (console: fs stress / fs check). */
esp_err_t kfb_fs_stress_write(uint32_t seq);
esp_err_t kfb_fs_stress_check(uint32_t *seq_out);

#ifdef __cplusplus
}
#endif
