#include "kfb_soak.h"
#include "kfb_power.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_app_desc.h"
#include "esp_core_dump.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "kfb_core.h"
#include "kfb_feed.h"
#include "kfb_storage.h"

static const char *TAG = "kfb_soak";

#define NS            "kfb_soak"
#define LOG_MAX       (96 * 1024)     /* ~7 days of rows */
#define CRASH_KEEP    10

static SemaphoreHandle_t s_mutex;
static uint32_t s_boot;
static int s_crashes;

static void lock(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
}

static void unlock(void)
{
    xSemaphoreGive(s_mutex);
}

uint32_t kfb_soak_boot(void)
{
    return s_boot;
}

void kfb_soak_sample(kfb_soak_row_t *r, const char *event)
{
    memset(r, 0, sizeof(*r));
    r->time = (int64_t)time(NULL);
    r->uptime_s = (uint32_t)(esp_timer_get_time() / 1000000);
    r->boot = s_boot;
    r->int_free = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    r->int_min = (uint32_t)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
    r->int_largest = (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    r->psram_free = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    size_t total = 0, used = 0;
    kfb_fs_info(&total, &used);
    r->fs_used = (uint32_t)used;
    kfb_feed_totals(&r->feed_ok, &r->feed_fail);
    r->abnormal = kfb_core_abnormal_resets();
    snprintf(r->event, sizeof(r->event), "%s", event ? event : "");
    kfb_power_status_t p;
    kfb_power_get(&p);
    r->bat_mv = p.charge.battery ? (uint32_t)p.charge.mv : 0;
    r->bat_pct = p.percent;
    r->usb = p.charge.usb;
}

/* Keeps the newest half when the file grows past LOG_MAX. */
static void trim(const char *path, long max)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        return;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    if (size <= max) {
        fclose(f);
        return;
    }
    fseek(f, size - max / 2, SEEK_SET);
    char tmp[strlen(path) + 5];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *o = fopen(tmp, "w");
    if (!o) {
        fclose(f);
        return;
    }
    char line[200];
    bool first = true;
    while (fgets(line, sizeof(line), f)) {
        if (first) {
            first = false;   /* probably cut in the middle */
            continue;
        }
        fputs(line, o);
    }
    fclose(f);
    fclose(o);
    rename(tmp, path);
}

esp_err_t kfb_soak_write_now(const char *event)
{
    if (!s_mutex || !kfb_fs_mounted()) {
        return ESP_ERR_INVALID_STATE;
    }
    kfb_soak_row_t r;
    kfb_soak_sample(&r, event);
    lock();
    FILE *f = fopen(KFB_SOAK_LOG, "a");
    if (f) {
        fprintf(f, "%lld,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%s,%lu,%d,%d\n", (long long)r.time,
                (unsigned long)r.uptime_s, (unsigned long)r.boot, (unsigned long)r.int_free,
                (unsigned long)r.int_min, (unsigned long)r.int_largest, (unsigned long)r.psram_free,
                (unsigned long)r.fs_used, (unsigned long)r.feed_ok, (unsigned long)r.feed_fail,
                (unsigned long)r.abnormal, r.event, (unsigned long)r.bat_mv, r.bat_pct, r.usb ? 1 : 0);
        fclose(f);
    }
    trim(KFB_SOAK_LOG, LOG_MAX);
    unlock();
    return f ? ESP_OK : ESP_FAIL;
}

void kfb_soak_clear(void)
{
    if (!s_mutex) {
        return;
    }
    lock();
    remove(KFB_SOAK_LOG);
    unlock();
}

/* ---------------- crashes ---------------- */

static int count_lines(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        return 0;
    }
    int n = 0, c;
    while ((c = fgetc(f)) != EOF) {
        n += c == '\n';
    }
    fclose(f);
    return n;
}

static void keep_last(const char *path, int keep)
{
    int n = count_lines(path);
    if (n <= keep) {
        return;
    }
    FILE *f = fopen(path, "r");
    char tmp[strlen(path) + 5];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *o = f ? fopen(tmp, "w") : NULL;
    if (!o) {
        if (f) {
            fclose(f);
        }
        return;
    }
    char line[256];
    int i = 0;
    while (fgets(line, sizeof(line), f)) {
        if (i++ >= n - keep) {
            fputs(line, o);
        }
    }
    fclose(f);
    fclose(o);
    rename(tmp, path);
}

static void capture_crash(void)
{
    if (esp_core_dump_image_check() != ESP_OK) {
        return;   /* no (valid) core dump in flash */
    }
    esp_core_dump_summary_t *sum = calloc(1, sizeof(*sum));
    if (!sum || esp_core_dump_get_summary(sum) != ESP_OK) {
        free(sum);
        return;
    }
    /* the same dump stays in flash across boots: report it once */
    uint32_t id = sum->exc_pc ^ (sum->exc_tcb << 1);
    for (uint32_t i = 0; i < sum->exc_bt_info.depth && i < 16; i++) {
        id = id * 31u + sum->exc_bt_info.bt[i];
    }
    uint32_t seen = 0;
    kfb_nvs_get_u32(NS, "crash_id", &seen);
    if (seen == id) {
        free(sum);
        return;
    }
    kfb_nvs_set_u32(NS, "crash_id", id);

    char bt[16 * 11 + 1] = "";
    for (uint32_t i = 0; i < sum->exc_bt_info.depth && i < 16; i++) {
        char a[12];
        snprintf(a, sizeof(a), "%s0x%08lx", i ? " " : "", (unsigned long)sum->exc_bt_info.bt[i]);
        strlcat(bt, a, sizeof(bt));
    }
    /* same build? The dump keeps the start of the crashed firmware's ELF
     * SHA-256 as a hex string (CONFIG_APP_RETRIEVE_LEN_ELF_SHA characters). */
    char sha_now[17] = "", sha_dump[17] = "";
    esp_app_get_elf_sha256(sha_now, sizeof(sha_now));
    snprintf(sha_dump, sizeof(sha_dump), "%.*s", (int)sizeof(sum->app_elf_sha256) < 16 ? (int)sizeof(sum->app_elf_sha256) : 16,
             (const char *)sum->app_elf_sha256);
    size_t sl = strlen(sha_dump);
    char task[17];
    snprintf(task, sizeof(task), "%.16s", sum->exc_task);
    for (char *c = task; *c; c++) {
        if (*c == ',') {
            *c = ' ';
        }
    }
    FILE *f = fopen(KFB_SOAK_CRASHES, "a");
    if (f) {
        /* time,boot,task,pc,cause,vaddr,elf_sha,same_build,backtrace */
        fprintf(f, "%lld,%lu,%s,0x%08lx,%lu,0x%08lx,%s,%d,%s\n", (long long)time(NULL), (unsigned long)s_boot, task,
                (unsigned long)sum->exc_pc, (unsigned long)sum->ex_info.exc_cause,
                (unsigned long)sum->ex_info.exc_vaddr, sha_dump, sl > 0 && strncmp(sha_now, sha_dump, sl) == 0, bt);
        fclose(f);
    }
    ESP_LOGW(TAG, "crash report saved: task %s, pc 0x%08lx (see `crash`)", task, (unsigned long)sum->exc_pc);
    free(sum);
    keep_last(KFB_SOAK_CRASHES, CRASH_KEEP);
}

int kfb_soak_crash_count(void)
{
    return s_crashes;
}

void kfb_soak_crash_clear(void)
{
    remove(KFB_SOAK_CRASHES);
    s_crashes = 0;
}

bool kfb_soak_last_crash(char *task, size_t task_cap, int64_t *when)
{
    FILE *f = fopen(KFB_SOAK_CRASHES, "r");
    if (!f) {
        return false;
    }
    char line[256], last[256] = "";
    while (fgets(line, sizeof(line), f)) {
        strlcpy(last, line, sizeof(last));
    }
    fclose(f);
    if (!last[0]) {
        return false;
    }
    *when = atoll(last);
    char *p = strchr(last, ',');
    p = p ? strchr(p + 1, ',') : NULL;
    if (!p) {
        return false;
    }
    p++;
    size_t n = strcspn(p, ",");
    snprintf(task, task_cap, "%.*s", (int)n, p);
    return true;
}

/* ---------------- periodic task ---------------- */

static void soak_task(void *arg)
{
    (void)arg;
    /* Real time (esp_timer), not FreeRTOS ticks: during light sleep (on
     * battery, screen off) the tick count stands still, so a 10 min
     * vTaskDelay took hours of awake time. Seen 2026-11-30: no row for
     * 10.8 h overnight. A 1 s poll runs in every short timer wake. */
    int64_t next = esp_timer_get_time() + 90LL * 1000000;   /* the boot row is already there */
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        int64_t now = esp_timer_get_time();
        if (now < next) {
            continue;
        }
        kfb_power_stay_awake_for(5);   /* finish the write before the next sleep; screen untouched */
        kfb_soak_write_now("");
        next = now + (int64_t)KFB_SOAK_PERIOD_S * 1000000;
    }
}

esp_err_t kfb_soak_start(void)
{
    s_mutex = xSemaphoreCreateMutex();
    if (!s_mutex) {
        return ESP_ERR_NO_MEM;
    }
    kfb_nvs_get_u32(NS, "boots", &s_boot);
    s_boot++;
    kfb_nvs_set_u32(NS, "boots", s_boot);
    if (kfb_fs_mounted()) {
        capture_crash();
        s_crashes = count_lines(KFB_SOAK_CRASHES);
        char ev[24];
        snprintf(ev, sizeof(ev), "boot:%s", kfb_core_reset_reason_str());
        for (char *c = ev; *c; c++) {
            if (*c == ' ' || *c == ',') {
                *c = '-';
            }
        }
        kfb_soak_write_now(ev);
    }
    BaseType_t ok = xTaskCreatePinnedToCore(soak_task, "soak", 3072, NULL, 1, NULL, 0);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
