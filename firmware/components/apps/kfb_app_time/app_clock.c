/* Clock: large 24-hour time, seconds as a ring along the edge, date and
 * ISO week. */
#include <stdio.h>
#include "kfb_app_time.h"
#include "kfb_tz.h"
#include "tui.h"

/* ISO 8601 week number. */
static int iso_week(int year, int month, int mday)
{
    int32_t d = kfb_days_from_civil(year, month, mday);
    int wd = (kfb_weekday(year, month, mday) + 6) % 7;   /* Monday = 0 */
    int32_t thursday = d - wd + 3;
    int ty, tm, td;
    kfb_civil_from_days(thursday, &ty, &tm, &td);
    int32_t jan1 = kfb_days_from_civil(ty, 1, 1);
    return (int)((thursday - jan1) / 7 + 1);
}

static lv_timer_t *s_timer;
static lv_obj_t *s_ring, *s_time, *s_sec, *s_date, *s_week;
static int s_last_sec = -1;
static int s_last_mday = -1;

static void tick(lv_timer_t *t)
{
    (void)t;
    struct tm now;
    if (!tui_now(&now)) {
        if (s_last_sec != -2) {
            s_last_sec = -2;
            lv_label_set_text(s_time, "--:--");
            lv_label_set_text(s_sec, "");
            lv_label_set_text(s_date, kfb_tr(KFB_STR_TIME_NOT_SET));
            lv_label_set_text(s_week, "");
            lv_arc_set_value(s_ring, 0);
        }
        return;
    }
    if (now.tm_sec == s_last_sec) {
        return;
    }
    s_last_sec = now.tm_sec;
    lv_label_set_text_fmt(s_time, "%02d:%02d", now.tm_hour, now.tm_min);
    lv_label_set_text_fmt(s_sec, "%02d", now.tm_sec);
    lv_arc_set_value(s_ring, (now.tm_sec + 1) * 1000 / 60);
    if (now.tm_mday != s_last_mday) {
        s_last_mday = now.tm_mday;
        char date[48];
        kfb_i18n_format_date(&now, date, sizeof(date));
        lv_label_set_text(s_date, date);
        int wk = iso_week(now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);
        lv_label_set_text_fmt(s_week, tui_tr() ? "%d. hafta" : "Week %d", wk);
    }
}

static void create(lv_obj_t *scr)
{
    s_ring = tui_ring(scr, KFB_COLOR_ACCENT);

    s_week = tui_label(scr, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_align(s_week, LV_ALIGN_CENTER, 0, -64);

    s_time = tui_label(scr, &kfb_font_clock_52, KFB_COLOR_TEXT, "--:--");
    lv_obj_align(s_time, LV_ALIGN_CENTER, 0, -18);

    s_sec = tui_label(scr, &kfb_font_ui_18, KFB_COLOR_ACCENT, "");
    lv_obj_align(s_sec, LV_ALIGN_CENTER, 0, 26);

    s_date = tui_label(scr, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_align(s_date, LV_ALIGN_CENTER, 0, 58);

    s_last_sec = -1;
    s_last_mday = -1;
    tick(NULL);
    s_timer = lv_timer_create(tick, 100, NULL);
}

static void destroy(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
}

const kfb_app_t kfb_app_clock = {
    .id = "clock",
    .name_tr = "Saat",
    .name_en = "Clock",
    .icon = KFB_ICON_CLOCK,
    .create = create,
    .destroy = destroy,
};
