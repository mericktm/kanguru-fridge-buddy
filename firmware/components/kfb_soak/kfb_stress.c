/* Stress runs for the long-run tests (phase 10), started from the console.
 *   nav:  opens every menu app in turn, Gold <-> Currency back and forth,
 *         home in between, one step every 400 ms
 *   wifi: Wi-Fi session up (connect + DHCP) and down again
 * Heap before / after is logged; a leak shows as a steadily lower value. */
#include <stdio.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "kfb_app.h"
#include "kfb_display.h"
#include "kfb_nav.h"
#include "kfb_net.h"
#include "kfb_power.h"
#include "kfb_soak.h"

static const char *TAG = "kfb_stress";

static struct {
    volatile kfb_stress_t kind;
    volatile bool stop;
    volatile uint32_t done, total, errors;
    TaskHandle_t task;
} s;

static void nav_step(uint32_t i)
{
    int n = kfb_app_menu_count();
    /* the pattern: app, Gold, Currency, Gold, home ... covers every app and the
     * shared-state pair that crashed in 0.9.3 */
    const kfb_app_t *a = NULL;
    switch (i % 5) {
    case 0: a = kfb_app_menu_at((int)((i / 5) % (uint32_t)n)); break;
    case 1: a = kfb_app_find("gold"); break;
    case 2: a = kfb_app_find("fx"); break;
    case 3: a = kfb_app_find("gold"); break;
    default: a = NULL; break;   /* home */
    }
    if (kfb_display_lock(1000)) {
        if (a) {
            kfb_nav_open(a->id);
        } else {
            kfb_nav_home();
        }
        kfb_display_unlock();
    } else {
        s.errors++;
    }
    vTaskDelay(pdMS_TO_TICKS(400));
}

static void wifi_step(void)
{
    if (kfb_net_session_begin(20000) == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(1500));
        kfb_net_session_end();
    } else {
        s.errors++;
    }
    vTaskDelay(pdMS_TO_TICKS(3000));
}

static void stress_task(void *arg)
{
    (void)arg;
    size_t before = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    size_t before_ps = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    ESP_LOGI(TAG, "%s x %lu: start, internal %u, psram %u", s.kind == KFB_STRESS_NAV ? "nav" : "wifi",
             (unsigned long)s.total, (unsigned)before, (unsigned)before_ps);
    kfb_soak_write_now(s.kind == KFB_STRESS_NAV ? "stress-nav-start" : "stress-wifi-start");
    /* screen on: LVGL must run (old screens are freed after their
     * animation) and Wi-Fi is only allowed with the screen on */
    kfb_power_hold_for(s.kind == KFB_STRESS_NAV ? s.total / 2 + 60 : s.total * 25 + 60);
    for (s.done = 0; s.done < s.total && !s.stop; s.done++) {
        if (s.kind == KFB_STRESS_NAV) {
            nav_step(s.done);
        } else {
            wifi_step();
        }
        if (s.done % 50 == 49) {
            ESP_LOGI(TAG, "%lu / %lu, internal %u (min %u), psram %u", (unsigned long)s.done + 1,
                     (unsigned long)s.total, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        }
    }
    if (s.kind == KFB_STRESS_NAV && kfb_display_lock(1000)) {
        kfb_nav_home();
        kfb_display_unlock();
    }
    vTaskDelay(pdMS_TO_TICKS(1500));   /* the last screen is deleted after its animation */
    kfb_power_hold_for(0);
    size_t after = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    size_t after_ps = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    ESP_LOGI(TAG, "done %lu, errors %lu: internal %u -> %u (%+d), psram %u -> %u (%+d)", (unsigned long)s.done,
             (unsigned long)s.errors, (unsigned)before, (unsigned)after, (int)after - (int)before,
             (unsigned)before_ps, (unsigned)after_ps, (int)after_ps - (int)before_ps);
    kfb_soak_write_now(s.kind == KFB_STRESS_NAV ? "stress-nav-end" : "stress-wifi-end");
    s.kind = KFB_STRESS_NONE;
    s.task = NULL;
    vTaskDelete(NULL);
}

esp_err_t kfb_stress_start(kfb_stress_t kind, uint32_t rounds)
{
    if (s.task) {
        return ESP_ERR_INVALID_STATE;
    }
    s.kind = kind;
    s.stop = false;
    s.done = s.errors = 0;
    s.total = rounds;
    BaseType_t ok = xTaskCreatePinnedToCore(stress_task, "stress", 4096, NULL, 2, &s.task, 0);
    if (ok != pdPASS) {
        s.kind = KFB_STRESS_NONE;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void kfb_stress_stop(void)
{
    s.stop = true;
}

bool kfb_stress_status(kfb_stress_t *kind, uint32_t *done, uint32_t *total, uint32_t *errors)
{
    *kind = s.kind;
    *done = s.done;
    *total = s.total;
    *errors = s.errors;
    return s.task != NULL;
}
