/* Prayer times (Ezan vakitleri): today's six times for the weather location,
 * the next one highlighted with the time left. Data: kfb_prayer (AlAdhan,
 * Diyanet method, cached for two months). Swipe down refreshes. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "kfb_app_time.h"
#include "kfb_kanguru.h"
#include "kfb_prayer.h"
#include "tui.h"

#define ROW_TOP 90
#define ROW_H   21
#define ROW_W   140

static lv_timer_t *s_timer;
static kfb_prayer_t *s_p;
static uint32_t s_gen = UINT32_MAX;
static int s_minute = -1;
static lv_obj_t *s_place, *s_until, *s_left, *s_empty, *s_loader;
static lv_obj_t *s_row[KFB_PR_COUNT], *s_name[KFB_PR_COUNT], *s_time[KFB_PR_COUNT];

static void set_text(lv_obj_t *l, const char *t)
{
    if (strcmp(lv_label_get_text(l), t) != 0) {
        lv_label_set_text(l, t);
    }
}

static void set_color(lv_obj_t *l, uint32_t c)
{
    lv_obj_set_style_text_color(l, lv_color_hex(c), 0);
}

static void show_rows(bool on)
{
    for (int i = 0; i < KFB_PR_COUNT; i++) {
        if (on) {
            lv_obj_remove_flag(s_row[i], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_row[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (on) {
        lv_obj_add_flag(s_empty, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(s_empty, LV_OBJ_FLAG_HIDDEN);
    }
}

static void refresh(lv_timer_t *t)
{
    (void)t;
    kfb_feed_status_t st;
    kfb_prayer_get(NULL, &st);
    struct tm now;
    bool clock = tui_now(&now);
    int minute = clock ? now.tm_hour * 60 + now.tm_min : -1;
    if (st.generation == s_gen && minute == s_minute) {
        return;
    }
    s_gen = st.generation;
    s_minute = minute;
    kfb_prayer_get(s_p, NULL);
    bool busy = st.activity != KFB_FEED_IDLE;

    const kfb_pr_day_t *today = NULL, *tomorrow = NULL;
    if (clock) {
        today = kfb_pr_find(s_p, now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);
        struct tm tm2 = now;
        tm2.tm_mday += 1;
        tm2.tm_isdst = -1;
        time_t t2 = mktime(&tm2);
        struct tm nx;
        localtime_r(&t2, &nx);
        tomorrow = kfb_pr_find(s_p, nx.tm_year + 1900, nx.tm_mon + 1, nx.tm_mday);
    }

    /* place and Hijri date */
    char line[96];
    if (today && today->hijri_month) {
        snprintf(line, sizeof(line), "%s · %u %s %u", s_p->place, today->hijri_day,
                 kfb_pr_hijri_month(today->hijri_month, tui_tr()), today->hijri_year);
    } else {
        snprintf(line, sizeof(line), "%s", s_p->place);
    }
    set_text(s_place, line);

    if (!today) {
        show_rows(false);
        set_text(s_until, "");
        set_text(s_left, "");
        const char *msg = !clock            ? L("Saat ayarlanmadı", "Clock not set")
                          : busy            ? L("Vakitler alınıyor…", "Getting the times…")
                          : st.no_network   ? L("Wi-Fi gerekli", "Needs Wi-Fi")
                          : st.fails        ? L("Alınamadı · aşağı kaydır", "Failed · swipe down")
                                            : L("Aşağı kaydır: yenile", "Swipe down to refresh");
        set_text(lv_obj_get_child(s_empty, 0), msg);
        if (busy && !s_loader) {
            s_loader = kfb_kanguru_loader_create(s_empty, 56);
            lv_obj_align(s_loader, LV_ALIGN_TOP_MID, 0, 0);
        } else if (!busy && s_loader) {
            lv_obj_delete(s_loader);
            s_loader = NULL;
        }
        return;
    }
    if (s_loader) {
        lv_obj_delete(s_loader);
        s_loader = NULL;
    }
    show_rows(true);

    bool next_tomorrow = false;
    int next = kfb_pr_next(today, tomorrow, minute, &next_tomorrow);
    for (int i = 0; i < KFB_PR_COUNT; i++) {
        char b[8];
        snprintf(b, sizeof(b), "%02d:%02d", today->min[i] / 60, today->min[i] % 60);
        set_text(s_time[i], b);
        uint32_t c = (i == next && !next_tomorrow) ? KFB_COLOR_ACCENT
                     : today->min[i] <= minute    ? KFB_COLOR_TEXT_MUTED
                                                  : KFB_COLOR_TEXT;
        set_color(s_name[i], c);
        set_color(s_time[i], c);
    }

    if (next < 0) {
        set_text(s_until, "");
        set_text(s_left, "");
        return;
    }
    int target = next_tomorrow ? 1440 + tomorrow->min[next] : today->min[next];
    int left = target - minute;
    snprintf(line, sizeof(line), tui_tr() ? "%s vaktine" : "until %s", kfb_pr_name((kfb_pr_time_t)next, tui_tr()));
    set_text(s_until, line);
    if (left >= 60) {
        snprintf(line, sizeof(line), tui_tr() ? "%d sa %d dk" : "%d h %d min", left / 60, left % 60);
    } else if (left >= 1) {
        snprintf(line, sizeof(line), tui_tr() ? "%d dk" : "%d min", left);
    } else {
        snprintf(line, sizeof(line), "%s", L("şimdi", "now"));
    }
    set_text(s_left, line);
}

static bool on_gesture(const kfb_gesture_t *g)
{
    if (g->type == KFB_GESTURE_SWIPE && g->edge == KFB_EDGE_NONE && g->dir == KFB_DIR_DOWN) {
        kfb_prayer_request(KFB_FEED_REQ_MANUAL);
        return true;
    }
    return false;
}

static void create(lv_obj_t *scr)
{
    s_loader = NULL;
    if (!s_p) {
        s_p = malloc(sizeof(kfb_prayer_t));   /* > 512 B: PSRAM */
    }
    memset(s_p, 0, sizeof(*s_p));

    s_place = tui_label(scr, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_set_width(s_place, 160);
    lv_obj_set_style_text_align(s_place, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_place, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_align(s_place, LV_ALIGN_TOP_MID, 0, 14);
    s_until = tui_label(scr, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_align(s_until, LV_ALIGN_TOP_MID, 0, 38);
    s_left = tui_label(scr, &kfb_font_ui_18, KFB_COLOR_ACCENT, "");
    lv_obj_align(s_left, LV_ALIGN_TOP_MID, 0, 56);

    for (int i = 0; i < KFB_PR_COUNT; i++) {
        lv_obj_t *row = lv_obj_create(scr);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, ROW_W, ROW_H);
        lv_obj_align(row, LV_ALIGN_TOP_MID, 0, ROW_TOP + i * ROW_H);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        s_row[i] = row;
        s_name[i] = tui_label(row, &kfb_font_ui_18, KFB_COLOR_TEXT, kfb_pr_name((kfb_pr_time_t)i, tui_tr()));
        lv_obj_align(s_name[i], LV_ALIGN_LEFT_MID, 0, 0);
        s_time[i] = tui_label(row, &kfb_font_ui_18, KFB_COLOR_TEXT, "--:--");
        lv_obj_align(s_time[i], LV_ALIGN_RIGHT_MID, 0, 0);
    }

    s_empty = lv_obj_create(scr);
    lv_obj_remove_style_all(s_empty);
    lv_obj_set_size(s_empty, 200, 110);
    lv_obj_align(s_empty, LV_ALIGN_CENTER, 0, 20);
    lv_obj_remove_flag(s_empty, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *msg = tui_label(s_empty, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(msg, LV_ALIGN_BOTTOM_MID, 0, 0);

    s_gen = UINT32_MAX;
    s_minute = -2;
    refresh(NULL);
    s_timer = lv_timer_create(refresh, 1000, NULL);
    kfb_prayer_request(KFB_FEED_REQ_APP_OPEN);
}

static void destroy(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_loader = NULL;
}

const kfb_app_t kfb_app_prayer = {
    .id = "prayer",
    .name_tr = "Ezan Vakitleri",
    .name_en = "Prayer Times",
    .icon = KFB_ICON_PRAYER,
    .create = create,
    .destroy = destroy,
    .on_gesture = on_gesture,
};
