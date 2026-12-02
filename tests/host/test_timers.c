/* Host tests for the timer logic (kfb_timers_core). Run: tests/host/run.sh */
#include <stdio.h>
#include <string.h>
#include "kfb_timers_core.h"

static int fails, checks;
#define CHECK(c, msg)                                          \
    do {                                                       \
        checks++;                                              \
        if (!(c)) {                                            \
            fails++;                                           \
            printf("FAIL %s:%d %s\n", __FILE__, __LINE__, msg); \
        }                                                      \
    } while (0)

#define S(x) ((int64_t)(x) * 1000000LL)
#define M(x) (S(x) * 60)

static void stopwatch(void)
{
    kfb_sw_t sw;
    memset(&sw, 0, sizeof(sw));
    CHECK(kfb_sw_lap(&sw, 0) == 0, "no lap while stopped");
    kfb_sw_start(&sw, S(10));
    CHECK(kfb_sw_elapsed_us(&sw, S(15)) == S(5), "elapsed");
    CHECK(kfb_sw_lap(&sw, S(13)) == 1 && kfb_sw_lap(&sw, S(18)) == 2, "laps");
    CHECK(kfb_sw_lap_split_us(&sw, 0) == S(3) && kfb_sw_lap_split_us(&sw, 1) == S(5), "splits");
    kfb_sw_stop(&sw, S(20));
    CHECK(kfb_sw_elapsed_us(&sw, S(100)) == S(10), "frozen while stopped");
    kfb_sw_start(&sw, S(200)); /* resume */
    CHECK(kfb_sw_elapsed_us(&sw, S(205)) == S(15), "resumed");
    for (int i = 0; i < 30; i++) {
        kfb_sw_lap(&sw, S(206 + i));
    }
    CHECK(sw.laps == KFB_SW_MAX_LAPS, "lap limit");
    kfb_sw_reset(&sw);
    CHECK(kfb_sw_elapsed_us(&sw, S(300)) == 0 && sw.laps == 0, "reset");
}

static void countdown(void)
{
    kfb_timers_t t;
    memset(&t, 0, sizeof(t));
    kfb_cd_start(&t.cd, 90, S(0));
    CHECK(kfb_timers_next_due_core(&t) == S(90), "due");
    CHECK(kfb_timers_poll_core(&t, S(89)) == 0, "not yet");
    kfb_cd_pause(&t.cd, S(30));
    CHECK(kfb_cd_left_us(&t.cd, S(500)) == S(60), "paused keeps 60 s");
    CHECK(kfb_timers_next_due_core(&t) == INT64_MAX, "paused: nothing due");
    kfb_cd_resume(&t.cd, S(500));
    CHECK(kfb_timers_poll_core(&t, S(559)) == 0, "559");
    /* the device slept past the end: reported once, on wake */
    CHECK(kfb_timers_poll_core(&t, S(900)) == KFB_TMR_EV_COUNTDOWN_DONE, "done");
    CHECK(t.cd.state == KFB_CD_DONE && kfb_timers_poll_core(&t, S(901)) == 0, "only once");
    kfb_cd_cancel(&t.cd);
    CHECK(t.cd.state == KFB_CD_IDLE, "cancel");
    kfb_cd_start(&t.cd, 0, 0);
    CHECK(t.cd.state == KFB_CD_IDLE, "zero ignored");
}

static void pomodoro(void)
{
    kfb_timers_t t;
    memset(&t, 0, sizeof(t));
    t.pomo.work_min = 25;
    t.pomo.break_min = 5;
    kfb_pomo_start(&t.pomo, 0);
    CHECK(kfb_timers_poll_core(&t, M(25) - 1) == 0, "work");
    CHECK(kfb_timers_poll_core(&t, M(25)) == KFB_TMR_EV_POMO_BREAK && t.pomo.done_work == 1, "break");
    CHECK(kfb_timers_poll_core(&t, M(30)) == KFB_TMR_EV_POMO_WORK, "work again");
    CHECK(kfb_pomo_left_us(&t.pomo, M(31)) == M(24), "left");
    /* slept from 31 to 101: work ends 55, 85; breaks end 60, 90 -> working until 115 */
    CHECK(kfb_timers_poll_core(&t, M(101)) == KFB_TMR_EV_POMO_WORK, "catch up");
    CHECK(t.pomo.done_work == 3, "count");
    CHECK(t.pomo.phase_end_us == M(115), "on schedule");
    kfb_pomo_stop(&t.pomo);
    CHECK(kfb_timers_next_due_core(&t) == INT64_MAX && kfb_timers_poll_core(&t, M(500)) == 0, "stopped");
}

int main(void)
{
    stopwatch();
    countdown();
    pomodoro();
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
