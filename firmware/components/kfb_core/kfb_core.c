#include "kfb_core.h"

#include <string.h>
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"

static const char *TAG = "kfb_core";

ESP_EVENT_DEFINE_BASE(KFB_EVENT);

static esp_event_loop_handle_t s_bus;
static kfb_status_t s_status;
static portMUX_TYPE s_status_mux = portMUX_INITIALIZER_UNLOCKED;

/* Survives software resets (not power loss). */
#define KFB_RTC_MAGIC 0x4B464231u /* "KFB1" */
static RTC_NOINIT_ATTR uint32_t s_rtc_magic;
static RTC_NOINIT_ATTR uint32_t s_rtc_abnormal;

static esp_reset_reason_t s_reason;

static bool reason_is_abnormal(esp_reset_reason_t r)
{
    switch (r) {
    case ESP_RST_PANIC:
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
    case ESP_RST_BROWNOUT:
        return true;
    default:
        return false;
    }
}

esp_err_t kfb_core_init(void)
{
    s_reason = esp_reset_reason();
    if (s_rtc_magic != KFB_RTC_MAGIC || s_reason == ESP_RST_POWERON) {
        s_rtc_magic = KFB_RTC_MAGIC;
        s_rtc_abnormal = 0;
    }
    if (reason_is_abnormal(s_reason)) {
        s_rtc_abnormal++;
    }
    ESP_LOGI(TAG, "reset reason: %s, abnormal resets in a row: %lu",
             kfb_core_reset_reason_str(), (unsigned long)s_rtc_abnormal);

    esp_event_loop_args_t args = {
        .queue_size = 32,
        .task_name = "kfb_bus",
        .task_priority = 4,
        .task_stack_size = 4096,
        .task_core_id = 0,
    };
    ESP_RETURN_ON_ERROR(esp_event_loop_create(&args, &s_bus), TAG, "event loop");
    return ESP_OK;
}

esp_event_loop_handle_t kfb_bus(void)
{
    return s_bus;
}

esp_err_t kfb_post(int32_t id, const void *data, size_t len)
{
    if (!s_bus) {
        return ESP_ERR_INVALID_STATE;
    }
    return esp_event_post_to(s_bus, KFB_EVENT, id, data, len, 0);
}

void kfb_status_get(kfb_status_t *out)
{
    portENTER_CRITICAL(&s_status_mux);
    memcpy(out, &s_status, sizeof(*out));
    portEXIT_CRITICAL(&s_status_mux);
}

void kfb_status_write(kfb_status_writer_t fn, void *arg)
{
    portENTER_CRITICAL(&s_status_mux);
    fn(&s_status, arg);
    portEXIT_CRITICAL(&s_status_mux);
}

const char *kfb_core_reset_reason_str(void)
{
    switch (s_reason) {
    case ESP_RST_POWERON:   return "power-on";
    case ESP_RST_EXT:       return "external";
    case ESP_RST_SW:        return "software";
    case ESP_RST_PANIC:     return "panic";
    case ESP_RST_INT_WDT:   return "interrupt watchdog";
    case ESP_RST_TASK_WDT:  return "task watchdog";
    case ESP_RST_WDT:       return "other watchdog";
    case ESP_RST_DEEPSLEEP: return "deep sleep wake";
    case ESP_RST_BROWNOUT:  return "brownout";
    case ESP_RST_SDIO:      return "sdio";
    case ESP_RST_USB:       return "usb";
    case ESP_RST_JTAG:      return "jtag";
    default:                return "unknown";
    }
}

uint32_t kfb_core_abnormal_resets(void)
{
    return s_rtc_abnormal;
}

void kfb_core_mark_stable(void)
{
    s_rtc_abnormal = 0;

    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(running, &state) == ESP_OK &&
        state == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_ota_mark_app_valid_cancel_rollback();
        ESP_LOGI(TAG, "new firmware confirmed, rollback cancelled");
    }
    ESP_LOGI(TAG, "system stable");
}
