/* World clock: the five cities of the V1 list with their IANA rules
 * (kfb_tz), difference to Turkey and the day relative to here. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "kfb_app_time.h"
#include "kfb_tz.h"
#include "tui.h"

#define ROW_TOP   30
#define ROW_H     37

static lv_timer_t *s_timer;
static lv_obj_t *s_city[KFB_TZ_COUNT], *s_time[KFB_TZ_COUNT], *s_info[KFB_TZ_COUNT];
static int s_last_min = -1;

static void refresh(lv_timer_t *t)
{
    (void)t;
    time_t now = time(NULL);
    bool valid = now >= TUI_TIME_VALID_AFTER;
    int minute = valid ? (int)(now / 60) : -2;
    if (minute == s_last_min) {
        return;
    }
    s_last_min = minute;

    struct tm here;
    int here_off = kfb_tz_localtime(kfb_tz_at(KFB_TZ_ISTANBUL), now, &here);
    int32_t here_day = kfb_days_from_civil(here.tm_year + 1900, here.tm_mon + 1, here.tm_mday);

    for (int i = 0; i < KFB_TZ_COUNT; i++) {
        const kfb_tz_t *tz = kfb_tz_at(i);
        if (!valid) {
            lv_label_set_text(s_time[i], "--:--");
            lv_label_set_text(s_info[i], "");
            continue;
        }
        struct tm lt;
        int off = kfb_tz_localtime(tz, now, &lt);
        lv_label_set_text_fmt(s_time[i], "%02d:%02d", lt.tm_hour, lt.tm_min);

        int32_t day = kfb_days_from_civil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
        const char *rel = day > here_day ? L("Yarın", "Tomorrow") : day < here_day ? L("Dün", "Yesterday")
                                                                                   : L("Bugün", "Today");
        int diff = off - here_off;
        char d[16];
        if (diff == 0) {
            snprintf(d, sizeof(d), "%s", i == KFB_TZ_ISTANBUL ? L("Türkiye", "Turkey") : L("aynı saat", "same time"));
        } else if (diff % 60 == 0) {
            snprintf(d, sizeof(d), "%+d %s", diff / 60, L("sa", "h"));
        } else {
            snprintf(d, sizeof(d), "%+d:%02d", diff / 60, (diff < 0 ? -diff : diff) % 60);
        }
        lv_label_set_text_fmt(s_info[i], "%s · %s%s", rel, d, lt.tm_isdst ? L(" · yaz", " · DST") : "");
    }
}

static void create(lv_obj_t *scr)
{
    for (int i = 0; i < KFB_TZ_COUNT; i++) {
        const kfb_tz_t *tz = kfb_tz_at(i);
        /* Row width follows the round panel: the chord at the row's edge
         * farthest from the centre, minus a margin. */
        int top = ROW_TOP + i * ROW_H, bottom = top + ROW_H;
        int dy = abs(top - 120) > abs(bottom - 120) ? abs(top - 120) : abs(bottom - 120);
        int row_w = (int)(2.0f * sqrtf((float)(120 * 120 - dy * dy))) - 18;
        if (row_w > 176) {
            row_w = 176;
        }
        lv_obj_t *row = lv_obj_create(scr);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, row_w, ROW_H);
        lv_obj_align(row, LV_ALIGN_TOP_MID, 0, ROW_TOP + i * ROW_H);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

        if (i > 0) {
            lv_obj_t *sep = lv_obj_create(row);
            lv_obj_remove_style_all(sep);
            lv_obj_set_size(sep, row_w - 24, 1);
            lv_obj_set_style_bg_color(sep, lv_color_hex(0x1A2428), 0);
            lv_obj_set_style_bg_opa(sep, LV_OPA_COVER, 0);
            lv_obj_align(sep, LV_ALIGN_TOP_MID, 0, 0);
        }

        uint32_t accent = i == KFB_TZ_ISTANBUL ? KFB_COLOR_ACCENT : KFB_COLOR_TEXT;
        s_city[i] = tui_label(row, &kfb_font_ui_18, accent, tui_tr() ? tz->name_tr : tz->name_en);
        lv_obj_align(s_city[i], LV_ALIGN_TOP_LEFT, 0, 2);

        s_info[i] = tui_label(row, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
        lv_obj_align(s_info[i], LV_ALIGN_TOP_LEFT, 0, 20);

        s_time[i] = tui_label(row, &kfb_font_ui_18, accent, "--:--");
        lv_obj_align(s_time[i], LV_ALIGN_TOP_RIGHT, 0, 2);
    }
    s_last_min = -1;
    refresh(NULL);
    s_timer = lv_timer_create(refresh, 500, NULL);
}

static void destroy(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
}

const kfb_app_t kfb_app_world = {
    .id = "world",
    .name_tr = "Dünya saati",
    .name_en = "World clock",
    .icon = KFB_ICON_WORLD,
    .create = create,
    .destroy = destroy,
};
