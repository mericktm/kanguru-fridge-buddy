/* Firmware update from the panel (spec 16): the browser sends the .bin
 * after the device confirmed it. Checks before anything is written:
 * battery (USB power or >= 50 %), image magic, project name and chip from
 * the image's app description. esp_ota_end() verifies the image hash; the
 * bootloader rolls back if the new firmware does not reach "stable" (60 s,
 * kfb_core_mark_stable). Image signatures: see docs/admin-panel.md. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "kfb_admin.h"
#include "kfb_admin_priv.h"
#include "kfb_i18n.h"
#include "kfb_power.h"

static const char *TAG = "kfb_ota";

#define CHUNK 4096

static bool tr(void)
{
    return kfb_i18n_lang() == KFB_LANG_TR;
}

static void log_it(httpd_req_t *req, const char *result)
{
    char ip[48];
    kfb_admin_client_ip(req, ip, sizeof(ip));
    kfb_admin_log(ip, "firmware update", result);
}

static esp_err_t fail(httpd_req_t *req, esp_ota_handle_t h, const char *why)
{
    ESP_LOGW(TAG, "update failed: %s", why);
    if (h) {
        esp_ota_abort(h);
    }
    log_it(req, why);
    kfb_admin_progress_show(tr() ? "Güncelleme olmadı" : "Update failed", why, -1);
    kfb_admin_set_busy(false);
    vTaskDelay(pdMS_TO_TICKS(4000));
    kfb_admin_progress_hide();
    return kfb_admin_send_err(req, 400, why);
}

esp_err_t kfb_admin_h_ota(httpd_req_t *req)
{
    kfb_admin_touch(req);
    uint32_t token = 0;
    if (!kfb_admin_query_u32(req, "token", &token) || !kfb_admin_confirm_take(token, "ota")) {
        return kfb_admin_send_err(req, 403, "not confirmed on the device");
    }
    kfb_power_status_t p;
    kfb_power_get(&p);
    if (!p.charge.usb && p.percent >= 0 && p.percent < 50) {
        log_it(req, "battery below 50 %");
        return kfb_admin_send_err(req, 400, "battery below 50 %: charge first (spec 16.6)");
    }
    const esp_partition_t *part = esp_ota_get_next_update_partition(NULL);
    size_t total = req->content_len;
    if (!part) {
        return kfb_admin_send_err(req, 400, "no update partition");
    }
    if (total < 64 * 1024) {
        return kfb_admin_send_err(req, 400, "too small for a firmware image (bootloader or partition table?)");
    }
    if (total > part->size) {
        return kfb_admin_send_err(req, 400, "larger than the update partition (4 MB)");
    }
    uint8_t *buf = malloc(CHUNK);
    if (!buf) {
        return httpd_resp_send_500(req);
    }
    kfb_admin_set_busy(true);
    kfb_admin_progress_show(tr() ? "Güncelleniyor" : "Updating", tr() ? "Dosya alınıyor" : "Receiving", 0);
    ESP_LOGI(TAG, "update: %u bytes into %s", (unsigned)total, part->label);

    esp_ota_handle_t h = 0;
    size_t got = 0;
    int last_pct = -1;
    bool checked = false;
    esp_err_t err = ESP_OK;
    while (got < total) {
        int r = httpd_req_recv(req, (char *)buf, total - got < CHUNK ? total - got : CHUNK);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (r <= 0) {
            free(buf);
            return fail(req, h, "connection lost");
        }
        if (!checked) {
            /* the first chunk holds the image header and the app description */
            size_t off = sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t);
            if ((size_t)r < off + sizeof(esp_app_desc_t) || buf[0] != ESP_IMAGE_HEADER_MAGIC) {
                free(buf);
                return fail(req, h, "not an ESP32 firmware image");
            }
            const esp_image_header_t *ih = (const esp_image_header_t *)buf;
            const esp_app_desc_t *nd = (const esp_app_desc_t *)(buf + off);
            const esp_app_desc_t *cur = esp_app_get_description();
            if (nd->magic_word != ESP_APP_DESC_MAGIC_WORD || strcmp(nd->project_name, cur->project_name)) {
                free(buf);
                return fail(req, h, "not a Kanguru Fridge Buddy firmware");
            }
            if (ih->chip_id != ESP_CHIP_ID_ESP32S3) {
                free(buf);
                return fail(req, h, "firmware is for another chip");
            }
            ESP_LOGI(TAG, "update %s -> %s", cur->version, nd->version);
            err = esp_ota_begin(part, total, &h);
            if (err != ESP_OK) {
                free(buf);
                return fail(req, 0, "could not prepare the update partition");
            }
            checked = true;
        }
        err = esp_ota_write(h, buf, (size_t)r);
        if (err != ESP_OK) {
            free(buf);
            return fail(req, h, "write failed");
        }
        got += (size_t)r;
        int pct = (int)(got * 100 / total);
        if (pct != last_pct && (pct - last_pct >= 2 || pct == 100)) {
            last_pct = pct;
            kfb_admin_progress_show(tr() ? "Güncelleniyor" : "Updating", tr() ? "Yazılıyor" : "Writing", pct);
            kfb_admin_touch(req);
        }
    }
    free(buf);
    kfb_admin_progress_show(tr() ? "Güncelleniyor" : "Updating", tr() ? "Doğrulanıyor" : "Verifying", 100);
    err = esp_ota_end(h);
    if (err != ESP_OK) {
#ifdef CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT
        /* this build accepts only images signed with the same key as itself */
        return fail(req, 0, err == ESP_ERR_OTA_VALIDATE_FAILED
                                ? "image check failed: damaged file, or not signed with this device's key"
                                : "finish failed");
#else
        return fail(req, 0, err == ESP_ERR_OTA_VALIDATE_FAILED ? "image check failed (damaged file)" : "finish failed");
#endif
    }
    err = esp_ota_set_boot_partition(part);
    if (err != ESP_OK) {
        return fail(req, 0, "could not select the new firmware");
    }
    esp_app_desc_t nd;
    char msg[96] = "ok";
    if (esp_ota_get_partition_description(part, &nd) == ESP_OK) {
        snprintf(msg, sizeof(msg), "ok: %s, restarting", nd.version);
    }
    log_it(req, msg);
    kfb_admin_progress_show(tr() ? "Güncellendi!" : "Updated!", tr() ? "Yeniden başlıyor…" : "Restarting…", 100);
    char out[96];
    snprintf(out, sizeof(out), "{\"ok\":true,\"version\":\"%s\"}", nd.version);
    kfb_admin_send_json(req, out);
    kfb_admin_restart_later(3000);
    return ESP_OK;
}
