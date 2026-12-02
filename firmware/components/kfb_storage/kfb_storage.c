#include "kfb_storage.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include "esp_check.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_rom_crc.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "kfb_storage";
static bool s_fs_mounted;

esp_err_t kfb_storage_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS layout changed, erasing");
        ESP_RETURN_ON_ERROR(nvs_flash_erase(), TAG, "nvs erase");
        err = nvs_flash_init();
    }
    ESP_RETURN_ON_ERROR(err, TAG, "nvs init");

    esp_vfs_littlefs_conf_t conf = {
        .base_path = KFB_FS_BASE,
        .partition_label = "storage",
        .format_if_mount_failed = true,
        .dont_mount = false,
    };
    err = esp_vfs_littlefs_register(&conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LittleFS mount failed: %s", esp_err_to_name(err));
        return err;
    }
    s_fs_mounted = true;

    size_t total = 0, used = 0;
    kfb_fs_info(&total, &used);
    ESP_LOGI(TAG, "LittleFS mounted at %s: %u / %u KB used", KFB_FS_BASE,
             (unsigned)(used / 1024), (unsigned)(total / 1024));
    return ESP_OK;
}

bool kfb_fs_mounted(void)
{
    return s_fs_mounted;
}

esp_err_t kfb_fs_info(size_t *total_bytes, size_t *used_bytes)
{
    return esp_littlefs_info("storage", total_bytes, used_bytes);
}

esp_err_t kfb_fs_write_atomic(const char *path, const void *data, size_t len)
{
    if (!s_fs_mounted) {
        return ESP_ERR_INVALID_STATE;
    }
    char tmp[96];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (n <= 0 || n >= (int)sizeof(tmp)) {
        return ESP_ERR_INVALID_ARG;
    }

    FILE *f = fopen(tmp, "wb");
    if (!f) {
        return ESP_FAIL;
    }
    size_t written = fwrite(data, 1, len, f);
    fflush(f);
    fsync(fileno(f));
    fclose(f);

    if (written != len) {
        unlink(tmp);
        return ESP_FAIL;
    }
    /* LittleFS rename replaces the destination atomically. */
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t kfb_fs_read(const char *path, void *buf, size_t cap, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        return ESP_ERR_NOT_FOUND;
    }
    size_t r = fread(buf, 1, cap, f);
    fclose(f);
    if (out_len) {
        *out_len = r;
    }
    return ESP_OK;
}

/* ---------------- NVS helpers ---------------- */

esp_err_t kfb_nvs_get_str(const char *ns, const char *key, char *out, size_t cap)
{
    nvs_handle_t h;
    esp_err_t open_err = nvs_open(ns, NVS_READONLY, &h); /* NOT_FOUND on first boot is normal */
    if (open_err != ESP_OK) {
        return open_err;
    }
    size_t len = cap;
    esp_err_t err = nvs_get_str(h, key, out, &len);
    nvs_close(h);
    return err;
}

esp_err_t kfb_nvs_set_str(const char *ns, const char *key, const char *value)
{
    nvs_handle_t h;
    ESP_RETURN_ON_ERROR(nvs_open(ns, NVS_READWRITE, &h), TAG, "nvs open %s", ns);
    esp_err_t err = nvs_set_str(h, key, value);
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);
    return err;
}

esp_err_t kfb_nvs_get_u32(const char *ns, const char *key, uint32_t *out)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(ns, NVS_READONLY, &h);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_get_u32(h, key, out);
    nvs_close(h);
    return err;
}

esp_err_t kfb_nvs_set_u32(const char *ns, const char *key, uint32_t value)
{
    nvs_handle_t h;
    ESP_RETURN_ON_ERROR(nvs_open(ns, NVS_READWRITE, &h), TAG, "nvs open %s", ns);
    esp_err_t err = nvs_set_u32(h, key, value);
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);
    return err;
}

/* ---------------- Power-cut stress test ---------------- */

#define STRESS_PATH  KFB_FS_BASE "/stress.bin"
#define STRESS_MAGIC 0x5354524Bu /* "STRK" */
#define STRESS_BYTES 4000

typedef struct {
    uint32_t magic;
    uint32_t seq;
    uint8_t payload[STRESS_BYTES];
    uint32_t crc;
} stress_record_t;

esp_err_t kfb_fs_stress_write(uint32_t seq)
{
    static stress_record_t rec; /* 4 KB: keep it off the console task stack */
    rec.magic = STRESS_MAGIC;
    rec.seq = seq;
    for (int i = 0; i < STRESS_BYTES; i++) {
        rec.payload[i] = (uint8_t)(seq + i);
    }
    rec.crc = esp_rom_crc32_le(0, (const uint8_t *)&rec, offsetof(stress_record_t, crc));
    return kfb_fs_write_atomic(STRESS_PATH, &rec, sizeof(rec));
}

esp_err_t kfb_fs_stress_check(uint32_t *seq_out)
{
    static stress_record_t rec;
    size_t len = 0;
    esp_err_t err = kfb_fs_read(STRESS_PATH, &rec, sizeof(rec), &len);
    if (err != ESP_OK) {
        return err;
    }
    if (len != sizeof(rec) || rec.magic != STRESS_MAGIC) {
        return ESP_ERR_INVALID_SIZE;
    }
    uint32_t crc = esp_rom_crc32_le(0, (const uint8_t *)&rec, offsetof(stress_record_t, crc));
    if (crc != rec.crc) {
        return ESP_ERR_INVALID_CRC;
    }
    if (seq_out) {
        *seq_out = rec.seq;
    }
    return ESP_OK;
}

/* Namespaces that survive a factory reset: identity and hardware
 * calibration (battery divider correction). */
static bool keep_ns(const char *ns)
{
    static const char *const keep[] = {"kfb_id", "kfb_cal", NULL};
    for (int i = 0; keep[i]; i++) {
        if (strcmp(ns, keep[i]) == 0) {
            return true;
        }
    }
    return false;
}

esp_err_t kfb_factory_reset(void)
{
    /* collect the namespaces first: erasing while iterating is not allowed */
    char names[24][16];
    int n = 0;
    nvs_iterator_t it = NULL;
    esp_err_t err = nvs_entry_find(NVS_DEFAULT_PART_NAME, NULL, NVS_TYPE_ANY, &it);
    while (err == ESP_OK) {
        nvs_entry_info_t info;
        nvs_entry_info(it, &info);
        bool seen = keep_ns(info.namespace_name);
        for (int i = 0; i < n && !seen; i++) {
            seen = strcmp(names[i], info.namespace_name) == 0;
        }
        if (!seen && n < 24) {
            strlcpy(names[n++], info.namespace_name, sizeof(names[0]));
        }
        err = nvs_entry_next(&it);
    }
    nvs_release_iterator(it);

    for (int i = 0; i < n; i++) {
        nvs_handle_t h;
        if (nvs_open(names[i], NVS_READWRITE, &h) == ESP_OK) {
            nvs_erase_all(h);
            nvs_commit(h);
            nvs_close(h);
            ESP_LOGW(TAG, "factory reset: erased NVS namespace %s", names[i]);
        }
    }

    /* cached data and logs in LittleFS */
    if (s_fs_mounted) {
        DIR *d = opendir(KFB_FS_BASE);
        if (d) {
            struct dirent *e;
            char path[300];
            while ((e = readdir(d)) != NULL) {
                if (e->d_name[0] == '.') {
                    continue;
                }
                snprintf(path, sizeof(path), KFB_FS_BASE "/%s", e->d_name);
                if (unlink(path) == 0) {
                    ESP_LOGW(TAG, "factory reset: removed %s", path);
                }
            }
            closedir(d);
        }
    }
    return ESP_OK;
}
