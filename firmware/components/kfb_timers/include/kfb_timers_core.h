#pragma once

/* Timer logic without ESP-IDF: every function takes the current monotonic
 * time in microseconds. kfb_timers.c wraps it with esp_timer_get_time(),
 * a lock and notifications; tests/host/test_timers.c drives it directly.
 *
 * Nothing ticks: each timer stores absolute instants, so the values stay
 * correct across light sleep (esp_timer keeps counting through it) and the
 * service only needs to look at them when it wakes up. */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KFB_SW_MAX_LAPS 20

typedef struct {
    bool running;
    int64_t base_us;       /* time accumulated before the current run */
    int64_t start_us;      /* when the current run started */
    uint8_t laps;          /* number of laps recorded (<= KFB_SW_MAX_LAPS) */
    int64_t lap_at_us[KFB_SW_MAX_LAPS];   /* total elapsed at each lap press */
} kfb_sw_t;

typedef enum {
    KFB_CD_IDLE = 0,
    KFB_CD_RUNNING,
    KFB_CD_PAUSED,
    KFB_CD_DONE,
} kfb_cd_state_t;

typedef struct {
    kfb_cd_state_t state;
    uint32_t total_s;
    int64_t end_us;        /* RUNNING */
    int64_t left_us;       /* PAUSED */
} kfb_cd_t;

typedef enum {
    KFB_POMO_OFF = 0,
    KFB_POMO_WORK,
    KFB_POMO_BREAK,
} kfb_pomo_phase_t;

typedef struct {
    kfb_pomo_phase_t phase;
    uint16_t work_min;
    uint16_t break_min;
    int64_t phase_end_us;
    uint16_t done_work;    /* finished work periods since start */
} kfb_pomo_t;

/* Events returned by poll (bit mask). */
#define KFB_TMR_EV_COUNTDOWN_DONE (1u << 0)
#define KFB_TMR_EV_POMO_BREAK     (1u << 1)   /* a work period ended */
#define KFB_TMR_EV_POMO_WORK      (1u << 2)   /* a break ended */

void kfb_sw_start(kfb_sw_t *sw, int64_t now);
void kfb_sw_stop(kfb_sw_t *sw, int64_t now);
void kfb_sw_reset(kfb_sw_t *sw);
int64_t kfb_sw_elapsed_us(const kfb_sw_t *sw, int64_t now);
/* Records a lap while running. Returns the lap number (1..) or 0 if full / stopped. */
int kfb_sw_lap(kfb_sw_t *sw, int64_t now);
int64_t kfb_sw_lap_split_us(const kfb_sw_t *sw, int lap_index);   /* duration of lap i (0-based) */

void kfb_cd_start(kfb_cd_t *cd, uint32_t seconds, int64_t now);
void kfb_cd_pause(kfb_cd_t *cd, int64_t now);
void kfb_cd_resume(kfb_cd_t *cd, int64_t now);
void kfb_cd_cancel(kfb_cd_t *cd);           /* back to IDLE, also clears DONE */
int64_t kfb_cd_left_us(const kfb_cd_t *cd, int64_t now);

void kfb_pomo_start(kfb_pomo_t *p, int64_t now);   /* uses work_min / break_min */
void kfb_pomo_stop(kfb_pomo_t *p);
int64_t kfb_pomo_left_us(const kfb_pomo_t *p, int64_t now);

typedef struct {
    kfb_sw_t sw;
    kfb_cd_t cd;
    kfb_pomo_t pomo;
} kfb_timers_t;

/* Advances finished timers. After a long sleep a pomodoro may have passed
 * several periods; it catches up and reports the current phase once. */
uint32_t kfb_timers_poll_core(kfb_timers_t *t, int64_t now);

/* Next instant something finishes, or INT64_MAX. For the power manager:
 * it may sleep until then, it does not need to wake earlier. */
int64_t kfb_timers_next_due_core(const kfb_timers_t *t);

#ifdef __cplusplus
}
#endif
