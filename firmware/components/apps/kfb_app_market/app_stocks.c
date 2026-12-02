/* Stocks (Borsa Istanbul): up to three symbols chosen in the admin panel.
 * Each row: symbol and daily change, then the last price and the day's
 * 15-minute line (Yahoo source; the oanor source has no line). Prices are
 * delayed; the status line says so. Swipe down refreshes. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "kfb_app_market.h"
#include "kfb_kanguru.h"
#include "kfb_mk_data.h"
#include "kfb_stocks.h"
#include "tui.h"

#define ROW_TOP 60
#define ROW_H   46
#define LINE_W  66
#define LINE_H  22

static lv_timer_t *s_timer;
static uint32_t s_gen = UINT32_MAX;
static int64_t s_minute = -1;
static lv_obj_t *s_status, *s_empty, *s_loader;
static lv_obj_t *s_row[KFB_ST_MAX], *s_sym[KFB_ST_MAX], *s_chg[KFB_ST_MAX], *s_price[KFB_ST_MAX], *s_line[KFB_ST_MAX];
static lv_point_precise_t s_pts[KFB_ST_MAX][KFB_ST_POINTS];

static void set_text(lv_obj_t *l, const char *t)
{
    if (strcmp(lv_label_get_text(l), t) != 0) {
        lv_label_set_text(l, t);
    }
}

static int row_width(int top, int h, int margin)
{
    int bottom = top + h;
    int dy = abs(top - 120) > abs(bottom - 120) ? abs(top - 120) : abs(bottom - 120);
    int w = (int)(2.0f * sqrtf((float)(120 * 120 - dy * dy))) - margin;
    return w > 184 ? 184 : w;
}

static void draw_line(int i, const kfb_stock_t *s)
{
    if (s->n < 2) {
        lv_obj_add_flag(s_line[i], LV_OBJ_FLAG_HIDDEN);
        return;
    }
    float lo = s->pts[0], hi = s->pts[0];
    for (int k = 1; k < s->n; k++) {
        lo = fminf(lo, s->pts[k]);
        hi = fmaxf(hi, s->pts[k]);
    }
    if (s->prev_close > 0) {   /* keep yesterday's close in view: the line's colour is measured against it */
        lo = fminf(lo, (float)s->prev_close);
        hi = fmaxf(hi, (float)s->prev_close);
    }
    float span = hi - lo > 1e-6f ? hi - lo : 1.0f;
    for (int k = 0; k < s->n; k++) {
        s_pts[i][k].x = (lv_value_precise_t)(k * (LINE_W - 1) / (s->n - 1));
        s_pts[i][k].y = (lv_value_precise_t)((LINE_H - 2) - (s->pts[k] - lo) / span * (LINE_H - 3));
    }
    lv_line_set_points(s_line[i], s_pts[i], s->n);
    lv_obj_set_style_line_color(s_line[i], lv_color_hex(s->change_pct >= 0 ? KFB_COLOR_ACCENT : KFB_COLOR_CRITICAL), 0);
    lv_obj_remove_flag(s_line[i], LV_OBJ_FLAG_HIDDEN);
}

static void refresh(lv_timer_t *t)
{
    (void)t;
    kfb_stocks_t d;
    kfb_feed_status_t st;
    kfb_stocks_get(&d, &st);
    int64_t now = time(NULL);
    if (st.generation == s_gen && now / 60 == s_minute) {
        return;
    }
    s_gen = st.generation;
    s_minute = now / 60;

    int n = 0;
    bool any = false;
    int64_t newest = 0;
    for (int i = 0; i < KFB_ST_MAX; i++) {
        if (d.s[i].sym[0]) {
            n++;
        }
        if (d.s[i].ok) {
            any = true;
            newest = d.s[i].market_time > newest ? d.s[i].market_time : newest;
        }
    }
    bool busy = st.activity != KFB_FEED_IDLE;

    /* status line */
    char line[80], age[24];
    uint32_t color = KFB_COLOR_TEXT_MUTED;
    if (n == 0) {
        line[0] = '\0';
    } else if (busy) {
        snprintf(line, sizeof(line), "%s", L("Güncelleniyor…", "Updating…"));
        color = KFB_COLOR_ACCENT;
    } else if (!any) {
        snprintf(line, sizeof(line), "%s", st.no_network ? L("Wi-Fi kapalı", "Wi-Fi off") : "");
        color = KFB_COLOR_WARN;
    } else if (st.fails > 0 && !st.no_network) {
        kfb_feed_format_age(now - d.fetched_at, tui_tr(), age, sizeof(age));
        snprintf(line, sizeof(line), "%s · %s", L("güncellenemedi", "update failed"), age);
        color = KFB_COLOR_WARN;
    } else {
        struct tm lt;
        time_t tt = (time_t)(newest ? newest : d.fetched_at);
        localtime_r(&tt, &lt);
        if (!st.clock_unset && kfb_st_market_open(now, 0)) {
            snprintf(line, sizeof(line), "%02d:%02d · %s", lt.tm_hour, lt.tm_min, L("gecikmeli", "delayed"));
        } else {
            snprintf(line, sizeof(line), "%s %02d.%02d", L("Kapanış", "Close"), lt.tm_mday, lt.tm_mon + 1);
        }
    }
    set_text(s_status, line);
    lv_obj_set_style_text_color(s_status, lv_color_hex(color), 0);

    /* empty states */
    if (n == 0 || !any) {
        lv_obj_remove_flag(s_empty, LV_OBJ_FLAG_HIDDEN);
        const char *msg = n == 0 ? L("Hisseleri yönetim\npanelinden seç", "Choose stocks in\nthe admin panel")
                          : busy ? L("Fiyatlar alınıyor…", "Getting prices…")
                          : st.no_network ? L("Wi-Fi gerekli", "Needs Wi-Fi")
                                          : L("Aşağı kaydır: yenile", "Swipe down to refresh");
        set_text(lv_obj_get_child(s_empty, 0), msg);
        if (busy && n > 0 && !s_loader) {
            s_loader = kfb_kanguru_loader_create(s_empty, 56);
            lv_obj_align(s_loader, LV_ALIGN_TOP_MID, 0, 0);
        } else if (!(busy && n > 0) && s_loader) {
            lv_obj_delete(s_loader);
            s_loader = NULL;
        }
    } else {
        lv_obj_add_flag(s_empty, LV_OBJ_FLAG_HIDDEN);
    }

    for (int i = 0; i < KFB_ST_MAX; i++) {
        const kfb_stock_t *s = &d.s[i];
        if (!any || !s->sym[0]) {
            lv_obj_add_flag(s_row[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(s_row[i], LV_OBJ_FLAG_HIDDEN);
        set_text(s_sym[i], s->sym);
        if (!s->ok) {
            set_text(s_price[i], "--");
            set_text(s_chg[i], "");
            lv_obj_add_flag(s_line[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        char b[24], pc[16];
        kfb_mk_format(s->price, 2, tui_tr(), b, sizeof(b));
        set_text(s_price[i], b);
        kfb_mk_format(fabsf(s->change_pct), 2, tui_tr(), pc, sizeof(pc));
        if (fabsf(s->change_pct) < 0.005f) {
            snprintf(b, sizeof(b), "%s0%s", tui_tr() ? "%" : "", tui_tr() ? "" : "%");
            lv_obj_set_style_text_color(s_chg[i], lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
        } else {
            snprintf(b, sizeof(b), "%s %s%s%s", s->change_pct > 0 ? LV_SYMBOL_UP : LV_SYMBOL_DOWN,
                     tui_tr() ? "%" : "", pc, tui_tr() ? "" : "%");
            lv_obj_set_style_text_color(s_chg[i], lv_color_hex(s->change_pct > 0 ? KFB_COLOR_ACCENT : KFB_COLOR_CRITICAL), 0);
        }
        set_text(s_chg[i], b);
        draw_line(i, s);
    }
}

static bool on_gesture(const kfb_gesture_t *g)
{
    if (g->type == KFB_GESTURE_SWIPE && g->edge == KFB_EDGE_NONE && g->dir == KFB_DIR_DOWN) {
        kfb_stocks_request(KFB_FEED_REQ_MANUAL);
        return true;
    }
    return false;
}

static void create(lv_obj_t *scr)
{
    s_loader = NULL;
    s_status = tui_label(scr, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_set_width(s_status, 150);
    lv_obj_set_style_text_align(s_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_align(s_status, LV_ALIGN_TOP_MID, 0, 14);

    for (int i = 0; i < KFB_ST_MAX; i++) {
        int top = ROW_TOP + i * ROW_H;
        lv_obj_t *row = lv_obj_create(scr);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, row_width(top, ROW_H, 22), ROW_H);
        lv_obj_align(row, LV_ALIGN_TOP_MID, 0, top);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        s_row[i] = row;
        s_sym[i] = tui_label(row, &kfb_font_ui_14, KFB_COLOR_ACCENT, "");
        lv_obj_align(s_sym[i], LV_ALIGN_TOP_LEFT, 0, 0);
        s_chg[i] = tui_label(row, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
        lv_obj_align(s_chg[i], LV_ALIGN_TOP_RIGHT, 0, 0);
        s_price[i] = tui_label(row, &kfb_font_ui_18, KFB_COLOR_TEXT, "");
        lv_obj_align(s_price[i], LV_ALIGN_TOP_LEFT, 0, 15);
        s_line[i] = lv_line_create(row);
        lv_obj_set_size(s_line[i], LINE_W, LINE_H);
        lv_obj_set_style_line_width(s_line[i], 2, 0);
        lv_obj_set_style_line_rounded(s_line[i], true, 0);
        lv_obj_align(s_line[i], LV_ALIGN_TOP_RIGHT, 0, 18);
        lv_obj_add_flag(s_line[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
    }

    s_empty = lv_obj_create(scr);
    lv_obj_remove_style_all(s_empty);
    lv_obj_set_size(s_empty, 200, 120);
    lv_obj_align(s_empty, LV_ALIGN_CENTER, 0, 8);
    lv_obj_remove_flag(s_empty, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *msg = tui_label(s_empty, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(msg, LV_ALIGN_BOTTOM_MID, 0, 0);

    s_gen = UINT32_MAX;
    refresh(NULL);
    s_timer = lv_timer_create(refresh, 500, NULL);
    kfb_stocks_request(KFB_FEED_REQ_APP_OPEN);
}

static void destroy(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_loader = NULL;
}

const kfb_app_t kfb_app_stocks = {
    .id = "stocks",
    .name_tr = "Borsa",
    .name_en = "Stocks",
    .icon = KFB_ICON_STOCKS,
    .create = create,
    .destroy = destroy,
    .on_gesture = on_gesture,
};
