/* LVGL memory: objects, styles, timers and draw layers go to PSRAM.
 *
 * With the C library allocator every LVGL object (mostly < 512 bytes) landed
 * in internal RAM. Opening an app took up to ~40 KB of it for a moment; with
 * the admin panel open at the same time internal RAM fell to ~4 KB and the
 * DMA-capable part to 12 bytes (Phase 10, stress nav + panel). Internal RAM
 * is kept for Wi-Fi, the panel and the display's DMA draw buffers (those are
 * allocated by esp_lvgl_port with heap_caps, not through here).
 * Falls back to internal RAM only if PSRAM is full.
 *
 * Needs CONFIG_LV_USE_CUSTOM_MALLOC=y (sdkconfig.defaults). */
#include <string.h>
#include "lvgl.h"
#include "esp_heap_caps.h"

#if LV_USE_STDLIB_MALLOC != LV_STDLIB_CUSTOM
#error "LVGL must use the custom allocator: delete sdkconfig and build again (sdkconfig.defaults sets CONFIG_LV_USE_CUSTOM_MALLOC=y)"
#endif

#define CAPS_EXT (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define CAPS_ANY (MALLOC_CAP_8BIT)

void lv_mem_init(void) {}
void lv_mem_deinit(void) {}

lv_mem_pool_t lv_mem_add_pool(void *mem, size_t bytes)
{
    (void)mem;
    (void)bytes;
    return NULL;
}

void lv_mem_remove_pool(lv_mem_pool_t pool)
{
    (void)pool;
}

void *lv_malloc_core(size_t size)
{
    void *p = heap_caps_malloc(size, CAPS_EXT);
    return p ? p : heap_caps_malloc(size, CAPS_ANY);
}

void *lv_realloc_core(void *p, size_t new_size)
{
    void *q = heap_caps_realloc(p, new_size, CAPS_EXT);
    return q ? q : heap_caps_realloc(p, new_size, CAPS_ANY);
}

void lv_free_core(void *p)
{
    heap_caps_free(p);
}

void lv_mem_monitor_core(lv_mem_monitor_t *mon)
{
    memset(mon, 0, sizeof(*mon));
    mon->total_size = heap_caps_get_total_size(CAPS_EXT);
    mon->free_size = heap_caps_get_free_size(CAPS_EXT);
    mon->free_biggest_size = heap_caps_get_largest_free_block(CAPS_EXT);
    mon->used_pct = mon->total_size ? 100 - (uint8_t)(mon->free_size * 100 / mon->total_size) : 0;
}

lv_result_t lv_mem_test_core(void)
{
    return LV_RESULT_OK;
}
