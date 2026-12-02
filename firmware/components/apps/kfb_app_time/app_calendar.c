/* Calendar: month grid (Monday first), today highlighted, official holidays
 * in amber, religious and important days marked with a dot in the cell's corner. Swipe up / down
 * for the next / previous month, tap the title to come back to today, tap a
 * day to read its special days. Everything is local data (kfb_days). */
#include <stdio.h>
#include <string.h>
#include "kfb_app_time.h"
#include "kfb_days.h"
#include "kfb_tz.h"
#include "tui.h"

#define CELL_W     26
#define CELL_H     21
#define GRID_TOP   70
#define GRID_LEFT  ((240 - 7 * CELL_W) / 2)
#define COLOR_HALF 0xC9965A      /* dimmer amber: afternoon off */
#define COLOR_WEEKEND 0xB8C4CC

static lv_obj_t *s_title, *s_info;
static lv_obj_t *s_cell[42];
static lv_obj_t *s_dot[42];
static int s_year, s_month;          /* shown month */
static int s_ty, s_tm, s_td;         /* today, 0 when unknown */
static int s_selected;               /* selected mday in the shown month, 0 = none */
static lv_timer_t *s_timer;

static const char *const k_wd_tr[7] = {"Pt", "Sa", "Ça", "Pe", "Cu", "Ct", "Pz"};
static const char *const k_wd_en[7] = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"};
static const char *const k_mon_tr[12] = {"Ocak", "Şubat", "Mart", "Nisan", "Mayıs", "Haziran",
                                         "Temmuz", "Ağustos", "Eylül", "Ekim", "Kasım", "Aralık"};
static const char *const k_mon_en[12] = {"January", "February", "March", "April", "May", "June",
                                         "July", "August", "September", "October", "November", "December"};
static const char *const k_mon3_tr[12] = {"Oca", "Şub", "Mar", "Nis", "May", "Haz",
                                          "Tem", "Ağu", "Eyl", "Eki", "Kas", "Ara"};
static const char *const k_mon3_en[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

static int first_col(void)
{
    return (kfb_weekday(s_year, s_month, 1) + 6) % 7;   /* Monday = column 0 */
}

static void show_info(void)
{
    char line[160];
    kfb_day_t d[3];
    bool tr = tui_tr();
    const char *const *m3 = tr ? k_mon3_tr : k_mon3_en;

    if (s_selected > 0) {
        int n = kfb_days_on(s_year, s_month, s_selected, d, 3);
        if (n == 0) {
            snprintf(line, sizeof(line), "%d %s · %s", s_selected, m3[s_month - 1], L("Özel gün yok", "No special day"));
        } else {
            char a[64], b[64];
            kfb_day_name(&d[0], tr, a, sizeof(a));
            if (n > 1) {
                kfb_day_name(&d[1], tr, b, sizeof(b));
                snprintf(line, sizeof(line), "%d %s · %s · %s", s_selected, m3[s_month - 1], a, b);
            } else {
                snprintf(line, sizeof(line), "%d %s · %s", s_selected, m3[s_month - 1], a);
            }
        }
    } else if (s_ty) {
        int ahead = kfb_days_next(s_ty, s_tm, s_td, 400, d);
        if (ahead < 0) {
            line[0] = '\0';
        } else {
            char a[64];
            kfb_day_name(&d[0], tr, a, sizeof(a));
            if (ahead == 0) {
                snprintf(line, sizeof(line), "%s · %s", L("Bugün", "Today"), a);
            } else if (ahead == 1) {
                snprintf(line, sizeof(line), "%s · %s", L("Yarın", "Tomorrow"), a);
            } else {
                int y, m, md;
                kfb_civil_from_days(kfb_days_from_civil(s_ty, s_tm, s_td) + ahead, &y, &m, &md);
                snprintf(line, sizeof(line), "%d %s · %s (%d %s)", md, m3[m - 1], a, ahead, L("gün", "days"));
            }
        }
    } else {
        snprintf(line, sizeof(line), "%s", kfb_tr(KFB_STR_TIME_NOT_SET));
    }
    if (s_year < kfb_days_table_first_year() || s_year > kfb_days_table_last_year()) {
        size_t len = strlen(line);
        snprintf(line + len, sizeof(line) - len, "%s%s", len ? " · " : "",
                 L("Dini günler bu yıl için yok", "No religious days for this year"));
    }
    lv_label_set_text(s_info, line);
}

static void render(void)
{
    bool tr = tui_tr();
    lv_label_set_text_fmt(s_title, "%s %d", (tr ? k_mon_tr : k_mon_en)[s_month - 1], s_year);

    int col0 = first_col();
    int dim = kfb_days_in_month(s_year, s_month);
    for (int i = 0; i < 42; i++) {
        lv_obj_t *c = s_cell[i];
        int mday = i - col0 + 1;
        if (mday < 1 || mday > dim) {
            lv_obj_add_flag(c, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(s_dot[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(c, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text_fmt(c, "%d", mday);

        uint8_t f = kfb_days_flags(s_year, s_month, mday);
        bool today = s_ty == s_year && s_tm == s_month && s_td == mday;
        int col = i % 7;
        uint32_t color = col >= 5 ? COLOR_WEEKEND : KFB_COLOR_TEXT;
        if (f & KFB_DAYF_HOLIDAY) {
            color = KFB_COLOR_WARN;
        } else if (f & KFB_DAYF_HALF) {
            color = COLOR_HALF;
        }
        if (today) {
            color = KFB_COLOR_BG;
        }
        lv_obj_set_style_text_color(c, lv_color_hex(color), 0);
        lv_obj_set_style_bg_opa(c, today ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(c, mday == s_selected && !today ? 1 : 0, 0);

        if (f & (KFB_DAYF_RELIGIOUS | KFB_DAYF_IMPORTANT)) {
            lv_obj_remove_flag(s_dot[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_bg_color(s_dot[i], lv_color_hex(f & KFB_DAYF_RELIGIOUS ? KFB_COLOR_ACCENT
                                                                                    : KFB_COLOR_TEXT_MUTED), 0);
        } else {
            lv_obj_add_flag(s_dot[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
    show_info();
}

static void go_month(int delta)
{
    s_month += delta;
    while (s_month > 12) {
        s_month -= 12;
        s_year++;
    }
    while (s_month < 1) {
        s_month += 12;
        s_year--;
    }
    s_selected = 0;
    render();
}

static void load_today(void)
{
    struct tm t;
    if (tui_now(&t)) {
        s_ty = t.tm_year + 1900;
        s_tm = t.tm_mon + 1;
        s_td = t.tm_mday;
    } else {
        s_ty = s_tm = s_td = 0;
    }
}

static void title_cb(lv_event_t *e)
{
    (void)e;
    load_today();
    if (s_ty) {
        s_year = s_ty;
        s_month = s_tm;
    }
    s_selected = 0;
    render();
}

static void cell_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    int mday = i - first_col() + 1;
    s_selected = (s_selected == mday) ? 0 : mday;
    render();
}

/* Midnight: move the highlight. */
static void tick(lv_timer_t *t)
{
    (void)t;
    int old = s_td;
    load_today();
    if (s_td != old) {
        render();
    }
}

static bool on_gesture(const kfb_gesture_t *g)
{
    if (g->type != KFB_GESTURE_SWIPE || g->edge != KFB_EDGE_NONE) {
        return false;   /* edge swipes stay with the navigation */
    }
    if (g->dir == KFB_DIR_UP) {
        go_month(+1);
        return true;
    }
    if (g->dir == KFB_DIR_DOWN) {
        go_month(-1);
        return true;
    }
    return false;       /* left / right: favorites */
}

static void create(lv_obj_t *scr)
{
    load_today();
    s_year = s_ty ? s_ty : kfb_days_table_first_year();
    s_month = s_ty ? s_tm : 1;
    s_selected = 0;

    s_title = tui_label(scr, &kfb_font_ui_18, KFB_COLOR_TEXT, "");
    lv_obj_align(s_title, LV_ALIGN_TOP_MID, 0, 22);
    lv_obj_add_flag(s_title, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(s_title, 10);
    lv_obj_add_event_cb(s_title, title_cb, LV_EVENT_CLICKED, NULL);

    const char *const *wd = tui_tr() ? k_wd_tr : k_wd_en;
    for (int c = 0; c < 7; c++) {
        lv_obj_t *h = tui_label(scr, &kfb_font_ui_14, c >= 5 ? KFB_COLOR_WARN : KFB_COLOR_TEXT_MUTED, wd[c]);
        lv_obj_set_width(h, CELL_W);
        lv_obj_set_style_text_align(h, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(h, GRID_LEFT + c * CELL_W, GRID_TOP - 20);
    }

    for (int i = 0; i < 42; i++) {
        int x = GRID_LEFT + (i % 7) * CELL_W, y = GRID_TOP + (i / 7) * CELL_H;
        lv_obj_t *c = tui_label(scr, &kfb_font_ui_14, KFB_COLOR_TEXT, "");
        lv_obj_set_size(c, CELL_W - 2, CELL_H - 2);
        lv_obj_set_pos(c, x + 1, y + 1);
        lv_obj_set_style_text_align(c, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_pad_top(c, 1, 0);
        lv_obj_set_style_radius(c, 9, 0);
        lv_obj_set_style_bg_color(c, lv_color_hex(KFB_COLOR_ACCENT), 0);
        lv_obj_set_style_border_color(c, lv_color_hex(KFB_COLOR_ACCENT), 0);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(c, cell_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        s_cell[i] = c;

        lv_obj_t *d = lv_obj_create(scr);
        lv_obj_remove_style_all(d);
        lv_obj_set_size(d, 4, 4);
        lv_obj_set_style_radius(d, 2, 0);
        lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
        lv_obj_set_pos(d, x + CELL_W - 5, y + 1);   /* top-right corner of the cell */
        lv_obj_remove_flag(d, LV_OBJ_FLAG_CLICKABLE);
        s_dot[i] = d;
    }

    s_info = tui_label(scr, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_set_width(s_info, 136);
    lv_obj_set_style_text_align(s_info, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_info, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_align(s_info, LV_ALIGN_TOP_MID, 0, GRID_TOP + 6 * CELL_H + 4);

    render();
    s_timer = lv_timer_create(tick, 30000, NULL);
}

static void destroy(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
}

const kfb_app_t kfb_app_calendar = {
    .id = "calendar",
    .name_tr = "Takvim",
    .name_en = "Calendar",
    .icon = KFB_ICON_CALENDAR,
    .create = create,
    .destroy = destroy,
    .on_gesture = on_gesture,
};
