#include "kfb_timers_core.h"

#include <stddef.h>

#define MIN_US (60LL * 1000000LL)

/* ---------------- stopwatch ---------------- */

void kfb_sw_start(kfb_sw_t *sw, int64_t now)
{
    if (!sw->running) {
        sw->running = true;
        sw->start_us = now;
    }
}

void kfb_sw_stop(kfb_sw_t *sw, int64_t now)
{
    if (sw->running) {
        sw->base_us += now - sw->start_us;
        sw->running = false;
    }
}

void kfb_sw_reset(kfb_sw_t *sw)
{
    sw->running = false;
    sw->base_us = 0;
    sw->start_us = 0;
    sw->laps = 0;
}

int64_t kfb_sw_elapsed_us(const kfb_sw_t *sw, int64_t now)
{
    return sw->base_us + (sw->running ? now - sw->start_us : 0);
}

int kfb_sw_lap(kfb_sw_t *sw, int64_t now)
{
    if (!sw->running || sw->laps >= KFB_SW_MAX_LAPS) {
        return 0;
    }
    sw->lap_at_us[sw->laps++] = kfb_sw_elapsed_us(sw, now);
    return sw->laps;
}

int64_t kfb_sw_lap_split_us(const kfb_sw_t *sw, int i)
{
    if (i < 0 || i >= sw->laps) {
        return 0;
    }
    return sw->lap_at_us[i] - (i > 0 ? sw->lap_at_us[i - 1] : 0);
}

/* ---------------- countdown ---------------- */

void kfb_cd_start(kfb_cd_t *cd, uint32_t seconds, int64_t now)
{
    if (seconds == 0) {
        return;
    }
    cd->total_s = seconds;
    cd->end_us = now + (int64_t)seconds * 1000000LL;
    cd->left_us = 0;
    cd->state = KFB_CD_RUNNING;
}

void kfb_cd_pause(kfb_cd_t *cd, int64_t now)
{
    if (cd->state == KFB_CD_RUNNING) {
        int64_t left = cd->end_us - now;
        cd->left_us = left > 0 ? left : 0;
        cd->state = KFB_CD_PAUSED;
    }
}

void kfb_cd_resume(kfb_cd_t *cd, int64_t now)
{
    if (cd->state == KFB_CD_PAUSED) {
        cd->end_us = now + cd->left_us;
        cd->state = KFB_CD_RUNNING;
    }
}

void kfb_cd_cancel(kfb_cd_t *cd)
{
    cd->state = KFB_CD_IDLE;
    cd->left_us = 0;
}

int64_t kfb_cd_left_us(const kfb_cd_t *cd, int64_t now)
{
    switch (cd->state) {
    case KFB_CD_RUNNING: {
        int64_t left = cd->end_us - now;
        return left > 0 ? left : 0;
    }
    case KFB_CD_PAUSED:
        return cd->left_us;
    case KFB_CD_IDLE:
        return (int64_t)cd->total_s * 1000000LL;
    default:
        return 0;
    }
}

/* ---------------- pomodoro ---------------- */

static int64_t phase_len(const kfb_pomo_t *p, kfb_pomo_phase_t ph)
{
    uint16_t m = ph == KFB_POMO_WORK ? p->work_min : p->break_min;
    return (int64_t)(m ? m : 1) * MIN_US;
}

void kfb_pomo_start(kfb_pomo_t *p, int64_t now)
{
    p->phase = KFB_POMO_WORK;
    p->done_work = 0;
    p->phase_end_us = now + phase_len(p, KFB_POMO_WORK);
}

void kfb_pomo_stop(kfb_pomo_t *p)
{
    p->phase = KFB_POMO_OFF;
}

int64_t kfb_pomo_left_us(const kfb_pomo_t *p, int64_t now)
{
    if (p->phase == KFB_POMO_OFF) {
        return phase_len(p, KFB_POMO_WORK);
    }
    int64_t left = p->phase_end_us - now;
    return left > 0 ? left : 0;
}

/* ---------------- service ---------------- */

uint32_t kfb_timers_poll_core(kfb_timers_t *t, int64_t now)
{
    uint32_t ev = 0;
    if (t->cd.state == KFB_CD_RUNNING && now >= t->cd.end_us) {
        t->cd.state = KFB_CD_DONE;
        ev |= KFB_TMR_EV_COUNTDOWN_DONE;
    }
    if (t->pomo.phase != KFB_POMO_OFF && now >= t->pomo.phase_end_us) {
        /* Catch up: phases keep their nominal lengths, so the cycle stays on
         * schedule even if the device slept through several of them. */
        while (now >= t->pomo.phase_end_us) {
            if (t->pomo.phase == KFB_POMO_WORK) {
                t->pomo.done_work++;
                t->pomo.phase = KFB_POMO_BREAK;
            } else {
                t->pomo.phase = KFB_POMO_WORK;
            }
            t->pomo.phase_end_us += phase_len(&t->pomo, t->pomo.phase);
        }
        ev |= t->pomo.phase == KFB_POMO_BREAK ? KFB_TMR_EV_POMO_BREAK : KFB_TMR_EV_POMO_WORK;
    }
    return ev;
}

int64_t kfb_timers_next_due_core(const kfb_timers_t *t)
{
    int64_t due = INT64_MAX;
    if (t->cd.state == KFB_CD_RUNNING && t->cd.end_us < due) {
        due = t->cd.end_us;
    }
    if (t->pomo.phase != KFB_POMO_OFF && t->pomo.phase_end_us < due) {
        due = t->pomo.phase_end_us;
    }
    return due;
}
