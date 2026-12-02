#include "kfb_diag.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_chip_info.h"
#include "esp_console.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_psram.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "kfb_diag";
static esp_console_repl_t *s_repl;

esp_err_t kfb_diag_console_init(void)
{
    esp_console_repl_config_t repl_cfg = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_cfg.prompt = "kfb>";
    repl_cfg.max_cmdline_length = 256;
    repl_cfg.task_stack_size = 6144;
    esp_console_dev_uart_config_t uart_cfg = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    esp_err_t err = esp_console_new_repl_uart(&uart_cfg, &repl_cfg, &s_repl);
    if (err == ESP_OK) {
        esp_console_register_help_command();
    }
    return err;
}

esp_err_t kfb_diag_console_start(void)
{
    if (!s_repl) {
        return ESP_ERR_INVALID_STATE;
    }
    return esp_console_start_repl(s_repl);
}

/* ---------------- CPU load ---------------- */

typedef struct {
    TaskHandle_t handle;
    char name[configMAX_TASK_NAME_LEN];
    configRUN_TIME_COUNTER_TYPE runtime;
    BaseType_t core;
} task_sample_t;

static int take_sample(task_sample_t *out, int cap)
{
    UBaseType_t n = uxTaskGetNumberOfTasks();
    TaskStatus_t *st = malloc(sizeof(TaskStatus_t) * (n + 4));
    if (!st) {
        return -1;
    }
    configRUN_TIME_COUNTER_TYPE total;
    n = uxTaskGetSystemState(st, n + 4, &total);
    int count = 0;
    for (UBaseType_t i = 0; i < n && count < cap; i++) {
        out[count].handle = st[i].xHandle;
        strlcpy(out[count].name, st[i].pcTaskName, sizeof(out[count].name));
        out[count].runtime = st[i].ulRunTimeCounter;
        out[count].core = st[i].xCoreID;
        count++;
    }
    free(st);
    return count;
}

esp_err_t kfb_diag_print_cpu(uint32_t window_ms)
{
    const int cap = 48;
    task_sample_t *a = calloc(cap, sizeof(task_sample_t));
    task_sample_t *b = calloc(cap, sizeof(task_sample_t));
    if (!a || !b) {
        free(a);
        free(b);
        return ESP_ERR_NO_MEM;
    }
    int64_t t0 = esp_timer_get_time();
    int na = take_sample(a, cap);
    vTaskDelay(pdMS_TO_TICKS(window_ms));
    int nb = take_sample(b, cap);
    int64_t elapsed_us = esp_timer_get_time() - t0;

    if (na < 0 || nb < 0 || elapsed_us <= 0) {
        free(a);
        free(b);
        return ESP_FAIL;
    }

    /* Run-time counter ticks in microseconds (esp_timer based in ESP-IDF). */
    double idle_pct[2] = {100.0, 100.0};
    printf("%-16s %4s %7s\n", "task", "core", "cpu%");
    for (int i = 0; i < nb; i++) {
        configRUN_TIME_COUNTER_TYPE before = 0;
        for (int j = 0; j < na; j++) {
            if (a[j].handle == b[i].handle) {
                before = a[j].runtime;
                break;
            }
        }
        double pct = 100.0 * (double)(b[i].runtime - before) / (double)elapsed_us;
        if (strcmp(b[i].name, "IDLE0") == 0) {
            idle_pct[0] = pct;
        } else if (strcmp(b[i].name, "IDLE1") == 0) {
            idle_pct[1] = pct;
        }
        if (pct >= 0.1) {
            int core = (b[i].core == tskNO_AFFINITY) ? -1 : (int)b[i].core;
            printf("%-16s %4d %6.1f%%\n", b[i].name, core, pct);
        }
    }
    printf("core 0 load: %5.1f%%\ncore 1 load: %5.1f%%\n(window %lu ms)\n",
           100.0 - idle_pct[0], 100.0 - idle_pct[1], (unsigned long)window_ms);
    free(a);
    free(b);
    return ESP_OK;
}

/* ---------------- Heap ---------------- */

static void heap_line(const char *label, uint32_t caps)
{
    printf("%-10s free %7u  min %7u  largest %7u\n", label,
           (unsigned)heap_caps_get_free_size(caps),
           (unsigned)heap_caps_get_minimum_free_size(caps),
           (unsigned)heap_caps_get_largest_free_block(caps));
}

void kfb_diag_print_heap(void)
{
    heap_line("internal", MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    heap_line("dma", MALLOC_CAP_DMA);
    heap_line("psram", MALLOC_CAP_SPIRAM);
}

/* ---------------- Inventory ---------------- */

void kfb_diag_print_inventory(void)
{
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    uint32_t flash_size = 0;
    esp_flash_get_size(NULL, &flash_size);
    uint8_t mac[6] = {0};
    esp_efuse_mac_get_default(mac);
    const esp_app_desc_t *app = esp_app_get_description();

    printf("board     Waveshare ESP32-S3-Touch-LCD-1.28 (static config)\n");
    printf("chip      ESP32-S3 rev %d.%d, %d cores\n", chip.revision / 100, chip.revision % 100, chip.cores);
    printf("flash     %lu MB\n", (unsigned long)(flash_size / (1024 * 1024)));
    printf("psram     %u KB\n", (unsigned)(esp_psram_get_size() / 1024));
    printf("mac       %02X:%02X:%02X:%02X:%02X:%02X\n", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    printf("firmware  %s (%s %s)\n", app->version, app->date, app->time);
    printf("idf       %s\n", esp_get_idf_version());
    ESP_LOGD(TAG, "inventory printed");
}
