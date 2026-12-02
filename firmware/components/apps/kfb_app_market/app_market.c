/* Gold and Currency: two separate apps (product spec) on one shared feed
 * (kfb_market). Each row: name and daily change, then buying (Alış) and
 * selling (Satış) price. The status line shows the source's update time.
 * Swipe down refreshes; cached prices stay on screen meanwhile. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "kfb_app_market.h"
#include "kfb_kanguru.h"
#include "kfb_market.h"
#include "tui.h"

#define MAX_ROWS 4

typedef struct {
    const kfb_mk_item_t *items;
    int n;
    int decimals_small, decimals_big;   /* below / from 10 000 TRY */
    int row_top, row_h;
} view_t;

static const kfb_mk_item_t k_gold[] = {KFB_MK_GRAM, KFB_MK_QUARTER, KFB_MK_HALF, KFB_MK_REPUBLIC};
static const kfb_mk_item_t k_fx[] = {KFB_MK_USD, KFB_MK_EUR, KFB_MK_GBP};
static const view_t k_gold_view = {k_gold, 4, 2, 0, 52, 38};
static const view_t k_fx_view = {k_fx, 3, 4, 2, 60, 46};

static const view_t *s_view;
static lv_timer_t *s_timer;
static uint32_t s_gen = UINT32_MAX;
static int64_t s_minute = -1;
static lv_obj_t *s_status, *s_head, *s_empty, *s_loader;
static lv_obj_t *s_name[MAX_ROWS], *s_chg[MAX_ROWS], *s_buy[MAX_ROWS], *s_sell[MAX_ROWS];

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
    return (int)(2.0f * sqrtf((float)(120 * 120 - dy * dy))) - margin;
}

static void refresh(lv_timer_t *t)
{
    (void)t;
    kfb_market_t m;
    kfb_feed_status_t st;
    kfb_market_get(&m, &st);
    int64_t now = time(NULL);
    if (st.generation == s_gen && now / 60 == s_minute) {
        return;
    }
    s_gen = st.generation;
    s_minute = now / 60;

    bool any = false;
    for (int i = 0; i < s_view->n; i++) {
        any |= m.p[s_view->items[i]].ok;
    }
    bool busy = st.activity != KFB_FEED_IDLE;

    /* status line */
    char line[80], age[24];
    uint32_t color = KFB_COLOR_TEXT_MUTED;
    if (busy) {
        snprintf(line, sizeof(line), "%s", L("Güncelleniyor…", "Updating…"));
        color = KFB_COLOR_ACCENT;
    } else if (!any) {
        snprintf(line, sizeof(line), "%s", st.no_network ? L("Wi-Fi kapalı", "Wi-Fi off") : "");
        color = KFB_COLOR_WARN;
    } else {
        int64_t shown = m.source_time ? m.source_time : m.fetched_at;
        struct tm lt;
        time_t tt = (time_t)shown;
        localtime_r(&tt, &lt);
        if (st.fails > 0 && !st.no_network) {
            kfb_feed_format_age(now - m.fetched_at, tui_tr(), age, sizeof(age));
            snprintf(line, sizeof(line), "%s · %s", L("güncellenemedi", "update failed"), age);
            color = KFB_COLOR_WARN;
        } else if (st.no_network) {
            snprintf(line, sizeof(line), "%s · %02d:%02d", L("Wi-Fi kapalı", "Wi-Fi off"), lt.tm_hour, lt.tm_min);
            color = KFB_COLOR_WARN;
        } else {
            snprintf(line, sizeof(line), "%s %02d:%02d", L("Güncelleme", "Updated"), lt.tm_hour, lt.tm_min);
            if (!st.clock_unset && now - m.fetched_at > 6 * 3600) {
                color = KFB_COLOR_WARN;
            }
        }
    }
    set_text(s_status, line);
    lv_obj_set_style_text_color(s_status, lv_color_hex(color), 0);

    /* empty state: the waiting Kanguru instead of a spinner */
    if (!any) {
        lv_obj_remove_flag(s_empty, LV_OBJ_FLAG_HIDDEN);
        set_text(lv_obj_get_child(s_empty, 0),
                 busy ? L("Fiyatlar alınıyor…", "Getting prices…")
                      : st.no_network ? L("Wi-Fi gerekli", "Needs Wi-Fi") : L("Aşağı kaydır: yenile", "Swipe down to refresh"));
        if (busy && !s_loader) {
            s_loader = kfb_kanguru_loader_create(s_empty, 56);
            lv_obj_align(s_loader, LV_ALIGN_TOP_MID, 0, 0);
        } else if (!busy && s_loader) {
            lv_obj_delete(s_loader);
            s_loader = NULL;
        }
    } else {
        lv_obj_add_flag(s_empty, LV_OBJ_FLAG_HIDDEN);
    }
    if (any) {
        lv_obj_remove_flag(s_head, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_head, LV_OBJ_FLAG_HIDDEN);
    }

    for (int i = 0; i < s_view->n; i++) {
        lv_obj_t *row = lv_obj_get_parent(s_name[i]);
        const kfb_mk_price_t *p = &m.p[s_view->items[i]];
        if (!any) {
            lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(row, LV_OBJ_FLAG_HIDDEN);
        char b[24];
        if (!p->ok) {
            set_text(s_buy[i], "--");
            set_text(s_sell[i], "--");
            set_text(s_chg[i], "");
            continue;
        }
        int dec = p->sell >= 10000 ? s_view->decimals_big : s_view->decimals_small;
        kfb_mk_format(p->buy, dec, tui_tr(), b, sizeof(b));
        set_text(s_buy[i], b);
        kfb_mk_format(p->sell, dec, tui_tr(), b, sizeof(b));
        set_text(s_sell[i], b);
        if (fabsf(p->change_pct) < 0.005f) {
            set_text(s_chg[i], "");
        } else {
            char pc[16];
            kfb_mk_format(fabsf(p->change_pct), 2, tui_tr(), pc, sizeof(pc));
            snprintf(b, sizeof(b), "%s %s%s%s", p->change_pct > 0 ? LV_SYMBOL_UP : LV_SYMBOL_DOWN,
                     tui_tr() ? "%" : "", pc, tui_tr() ? "" : "%");
            set_text(s_chg[i], b);
            lv_obj_set_style_text_color(s_chg[i], lv_color_hex(p->change_pct > 0 ? KFB_COLOR_ACCENT : KFB_COLOR_CRITICAL), 0);
        }
    }
}

static bool on_gesture(const kfb_gesture_t *g)
{
    if (g->type == KFB_GESTURE_SWIPE && g->edge == KFB_EDGE_NONE && g->dir == KFB_DIR_DOWN) {
        kfb_market_request(KFB_FEED_REQ_MANUAL);
        return true;
    }
    return false;
}

static void build(lv_obj_t *scr, const view_t *v)
{
    s_view = v;
    s_loader = NULL;
    s_status = tui_label(scr, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_set_width(s_status, 150);
    lv_obj_set_style_text_align(s_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_align(s_status, LV_ALIGN_TOP_MID, 0, 14);

    int w0 = row_width(v->row_top, v->row_h, 22);
    if (w0 > 180) {
        w0 = 180;
    }
    s_head = lv_obj_create(scr);
    lv_obj_remove_style_all(s_head);
    lv_obj_set_size(s_head, w0, 18);
    lv_obj_align(s_head, LV_ALIGN_TOP_MID, 0, v->row_top - 18);
    lv_obj_remove_flag(s_head, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *hb = tui_label(s_head, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, L("Alış", "Buy"));
    lv_obj_align(hb, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t *hs = tui_label(s_head, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, L("Satış", "Sell"));
    lv_obj_align(hs, LV_ALIGN_RIGHT_MID, 0, 0);

    for (int i = 0; i < v->n; i++) {
        int top = v->row_top + i * v->row_h;
        int w = row_width(top, v->row_h, 22);
        if (w > 180) {
            w = 180;
        }
        lv_obj_t *row = lv_obj_create(scr);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, w, v->row_h);
        lv_obj_align(row, LV_ALIGN_TOP_MID, 0, top);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

        s_name[i] = tui_label(row, &kfb_font_ui_14, KFB_COLOR_ACCENT, kfb_mk_name(v->items[i], tui_tr()));
        lv_obj_align(s_name[i], LV_ALIGN_TOP_LEFT, 0, 0);
        s_chg[i] = tui_label(row, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
        lv_obj_align(s_chg[i], LV_ALIGN_TOP_RIGHT, 0, 0);
        s_buy[i] = tui_label(row, &kfb_font_ui_18, KFB_COLOR_TEXT_MUTED, "");
        lv_obj_align(s_buy[i], LV_ALIGN_TOP_LEFT, 0, 15);
        s_sell[i] = tui_label(row, &kfb_font_ui_18, KFB_COLOR_TEXT, "");
        lv_obj_align(s_sell[i], LV_ALIGN_TOP_RIGHT, 0, 15);
    }

    s_empty = lv_obj_create(scr);
    lv_obj_remove_style_all(s_empty);
    lv_obj_set_size(s_empty, 200, 110);
    lv_obj_align(s_empty, LV_ALIGN_CENTER, 0, 6);
    lv_obj_remove_flag(s_empty, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *msg = tui_label(s_empty, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_align(msg, LV_ALIGN_BOTTOM_MID, 0, 0);

    s_gen = UINT32_MAX;
    refresh(NULL);
    if (s_timer) {
        lv_timer_delete(s_timer);   /* never two refresh timers on the shared state */
    }
    s_timer = lv_timer_create(refresh, 500, NULL);
    kfb_market_request(KFB_FEED_REQ_APP_OPEN);
}

static void destroy(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_loader = NULL;
}

static void create_gold(lv_obj_t *scr)
{
    build(scr, &k_gold_view);
}

static void create_fx(lv_obj_t *scr)
{
    build(scr, &k_fx_view);
}

const kfb_app_t kfb_app_gold = {
    .id = "gold",
    .name_tr = "Altın",
    .name_en = "Gold",
    .icon = KFB_ICON_GOLD,
    .create = create_gold,
    .destroy = destroy,
    .on_gesture = on_gesture,
};

const kfb_app_t kfb_app_fx = {
    .id = "fx",
    .name_tr = "Döviz",
    .name_en = "Currency",
    .icon = KFB_ICON_FX,
    .create = create_fx,
    .destroy = destroy,
    .on_gesture = on_gesture,
};
