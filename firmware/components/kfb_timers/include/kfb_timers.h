#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "kfb_timers_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Timer service: stopwatch, countdown and pomodoro (one of each).
 *
 * Timers are absolute instants on esp_timer's clock, which keeps counting
 * through light sleep, so they continue while the screen is off. The service
 * task calls kfb_timers_poll(); a finished countdown or a pomodoro phase
 * change posts a visual notification (kfb_notify), which waits in the
 * queue until the screen is on. Nothing here wakes the device.
 *
 * kfb_timers_next_due_us() tells the power manager (phase 7) the next
 * instant a timer finishes; it is only a hint for an optional timer wakeup.
 *
 * All functions are thread safe. Timers live in RAM: a reboot clears them.
 * The countdown length and pomodoro durations are remembered in NVS. */

esp_err_t kfb_timers_init(void);
void kfb_timers_poll(void);
int64_t kfb_timers_now_us(void);
int64_t kfb_timers_next_due_us(void);   /* INT64_MAX = nothing pending */

/* Consistent copy for the UI. */
void kfb_timers_get(kfb_timers_t *out);

void kfb_timers_sw_start_stop(void);
int kfb_timers_sw_lap(void);
void kfb_timers_sw_reset(void);

void kfb_timers_cd_start(uint32_t seconds);   /* also saved as the default */
void kfb_timers_cd_pause_resume(void);
void kfb_timers_cd_cancel(void);
uint32_t kfb_timers_cd_default_s(void);

#define KFB_POMO_WORK_MIN_MIN   5
#define KFB_POMO_WORK_MAX_MIN   90
#define KFB_POMO_BREAK_MIN_MIN  1
#define KFB_POMO_BREAK_MAX_MIN  30

void kfb_timers_pomo_set(uint16_t work_min, uint16_t break_min);   /* clamps, saves */
void kfb_timers_pomo_start(void);
void kfb_timers_pomo_stop(void);

#ifdef __cplusplus
}
#endif
