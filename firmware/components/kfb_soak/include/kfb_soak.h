#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Phase 10: long-run tests.
 *
 * Health log, /data/health.csv, one row every 10 minutes and one at every
 * boot (with the reset reason). About a week fits; older rows are dropped.
 *   time,uptime,boot,int_free,int_min,int_largest,psram_free,fs_used,
 *   feed_ok,feed_fail,abnormal,event,bat_mv,bat_pct,usb
 * (the last three since 0.9.11: smoothed battery voltage, shown %, USB guess)
 *
 * Crash reports, /data/crashes.csv: at boot, a core dump in flash that was
 * not reported yet is summarised (task, PC, cause, backtrace addresses,
 * build id) so the panel and the console can show it without a cable.
 * The core dump itself stays for `idf.py coredump-info`. Last 10 kept.
 *
 * Stress: open apps in a row (`stress nav N`) and Wi-Fi sessions in a row
 * (`stress wifi N`) to find leaks and navigation bugs in minutes. */

#define KFB_SOAK_PERIOD_S   (10 * 60)
#define KFB_SOAK_LOG        "/data/health.csv"
#define KFB_SOAK_CRASHES    "/data/crashes.csv"

typedef struct {
    int64_t time;
    uint32_t uptime_s;
    uint32_t boot;
    uint32_t int_free, int_min, int_largest, psram_free, fs_used;
    uint32_t feed_ok, feed_fail;
    uint32_t abnormal;
    char event[24];
    uint32_t bat_mv;   /* smoothed; 0 = no battery */
    int bat_pct;       /* shown %, -1 unknown */
    bool usb;
} kfb_soak_row_t;

/* After storage and the clock service; records the boot and any new crash. */
esp_err_t kfb_soak_start(void);
void kfb_soak_sample(kfb_soak_row_t *out, const char *event);   /* now, not written */
esp_err_t kfb_soak_write_now(const char *event);
void kfb_soak_clear(void);
uint32_t kfb_soak_boot(void);

/* Crash list: count since the file started; text lines for the console. */
int kfb_soak_crash_count(void);
void kfb_soak_crash_clear(void);
bool kfb_soak_last_crash(char *task, size_t task_cap, int64_t *when);

/* Stress runs (background task; one at a time). */
typedef enum {
    KFB_STRESS_NONE = 0,
    KFB_STRESS_NAV,
    KFB_STRESS_WIFI,
} kfb_stress_t;
esp_err_t kfb_stress_start(kfb_stress_t kind, uint32_t rounds);
void kfb_stress_stop(void);
bool kfb_stress_status(kfb_stress_t *kind, uint32_t *done, uint32_t *total, uint32_t *errors);

#ifdef __cplusplus
}
#endif
