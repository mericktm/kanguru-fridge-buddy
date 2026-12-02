/* News: a scrollable list of headlines (newest first). Each item shows the
 * headline, its source and when it was published; the status line shows
 * when the list was last updated. Pull down at the top of the list to
 * refresh. Data: kfb_news (RSS, cached for offline use). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "kfb_app_news.h"
#include "kfb_kanguru.h"
#include "kfb_news.h"
#include "tui.h"

static lv_timer_t *s_timer;
static uint32_t s_gen = UINT32_MAX;
static int64_t s_shown_fetch = -1;
static int64_t s_minute = -1;
static int32_t s_scroll_at_press;
static lv_obj_t *s_status, *s_list, *s_empty, *s_loader;

static void set_text(lv_obj_t *l, const char *t)
{
    if (strcmp(lv_label_get_text(l), t) != 0) {
        lv_label_set_text(l, t);
    }
}

/* "14:32", "dün 21:30" / "yesterday 21:30", "18 Kas" / "18 Nov" */
static void fmt_when(int64_t pub, int64_t now, char *out, size_t cap)
{
    static const char *const mon_tr[12] = {"Oca", "Şub", "Mar", "Nis", "May", "Haz",
                                           "Tem", "Ağu", "Eyl", "Eki", "Kas", "Ara"};
    static const char *const mon_en[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                           "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    if (pub <= 0) {
        out[0] = '\0';
        return;
    }
    struct tm p, n;
    time_t tp = (time_t)pub, tn = (time_t)now;
    localtime_r(&tp, &p);
    localtime_r(&tn, &n);
    int dp = p.tm_year * 400 + p.tm_yday, dn = n.tm_year * 400 + n.tm_yday;
    if (dp == dn) {
        snprintf(out, cap, "%02d:%02d", p.tm_hour, p.tm_min);
    } else if (dn - dp == 1 || (n.tm_yday == 0 && dn - dp > 300)) {
        snprintf(out, cap, "%s %02d:%02d", L("dün", "yesterday"), p.tm_hour, p.tm_min);
    } else {
        snprintf(out, cap, "%d %s", p.tm_mday, (tui_tr() ? mon_tr : mon_en)[p.tm_mon]);
    }
}

static void list_pressed(lv_event_t *e)
{
    (void)e;
    s_scroll_at_press = lv_obj_get_scroll_y(s_list);
}

static void rebuild(const kfb_news_t *d, int64_t now)
{
    lv_obj_clean(s_list);
    for (int i = 0; i < d->count; i++) {
        const kfb_news_item_t *it = &d->item[i];
        lv_obj_t *box = lv_obj_create(s_list);
        lv_obj_remove_style_all(box);
        lv_obj_set_width(box, lv_pct(100));
        lv_obj_set_height(box, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_ver(box, 7, 0);
        lv_obj_set_style_pad_row(box, 2, 0);
        lv_obj_set_style_border_side(box, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(box, 1, 0);
        lv_obj_set_style_border_color(box, lv_color_hex(0x1A2428), 0);
        lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(box, LV_OBJ_FLAG_EVENT_BUBBLE);

        lv_obj_t *t = tui_label(box, &kfb_font_ui_14, KFB_COLOR_TEXT, it->title);
        lv_obj_set_width(t, lv_pct(100));
        lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);

        char when[32], meta[64];
        fmt_when(it->pub, now, when, sizeof(when));
        const char *src = it->src < KFB_NEWS_SOURCES ? d->src_name[it->src] : "";
        snprintf(meta, sizeof(meta), "%s%s%s", src, when[0] && src[0] ? " · " : "", when);
        lv_obj_t *m = tui_label(box, &kfb_font_ui_14, i == 0 ? KFB_COLOR_ACCENT : KFB_COLOR_TEXT_MUTED, meta);
        (void)m;
    }
    /* Room at the end so the last item can scroll into the wide part of the circle. */
    lv_obj_t *pad = lv_obj_create(s_list);
    lv_obj_remove_style_all(pad);
    lv_obj_set_size(pad, 10, 40);
}

static void refresh(lv_timer_t *t)
{
    (void)t;
    kfb_feed_status_t st;
    kfb_news_get(NULL, &st);
    int64_t now = time(NULL);
    if (st.generation == s_gen && now / 60 == s_minute) {
        return;
    }
    s_gen = st.generation;
    s_minute = now / 60;

    kfb_news_t *d = malloc(sizeof(kfb_news_t));
    if (!d) {
        return;
    }
    kfb_news_get(d, NULL);
    bool busy = st.activity != KFB_FEED_IDLE;

    char line[80], age[24];
    uint32_t color = KFB_COLOR_TEXT_MUTED;
    if (busy) {
        snprintf(line, sizeof(line), "%s", L("Güncelleniyor…", "Updating…"));
        color = KFB_COLOR_ACCENT;
    } else if (d->count == 0) {
        line[0] = '\0';
    } else {
        struct tm lt;
        time_t tt = (time_t)d->fetched_at;
        localtime_r(&tt, &lt);
        kfb_feed_format_age(now - d->fetched_at, tui_tr(), age, sizeof(age));
        if (st.fails > 0 && !st.no_network) {
            snprintf(line, sizeof(line), "%s · %s", L("güncellenemedi", "update failed"), age);
            color = KFB_COLOR_WARN;
        } else if (st.no_network) {
            snprintf(line, sizeof(line), "%s · %s", L("Wi-Fi kapalı", "Wi-Fi off"), age);
            color = KFB_COLOR_WARN;
        } else {
            snprintf(line, sizeof(line), "%s %02d:%02d", L("Güncelleme", "Updated"), lt.tm_hour, lt.tm_min);
        }
    }
    set_text(s_status, line);
    lv_obj_set_style_text_color(s_status, lv_color_hex(color), 0);

    if (d->count == 0) {
        lv_obj_add_flag(s_list, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_empty, LV_OBJ_FLAG_HIDDEN);
        set_text(lv_obj_get_child(s_empty, 0),
                 busy ? L("Haberler alınıyor…", "Getting the news…")
                      : st.no_network ? L("Wi-Fi gerekli", "Needs Wi-Fi") : L("Aşağı kaydır: yenile", "Swipe down to refresh"));
        if (busy && !s_loader) {
            s_loader = kfb_kanguru_loader_create(s_empty, 56);
            lv_obj_align(s_loader, LV_ALIGN_TOP_MID, 0, 0);
        } else if (!busy && s_loader) {
            lv_obj_delete(s_loader);
            s_loader = NULL;
        }
    } else {
        lv_obj_remove_flag(s_list, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_empty, LV_OBJ_FLAG_HIDDEN);
        if (d->fetched_at != s_shown_fetch) {   /* new headlines: rebuild, back to the top */
            s_shown_fetch = d->fetched_at;
            rebuild(d, now);
            lv_obj_scroll_to_y(s_list, 0, LV_ANIM_OFF);
        }
    }
    free(d);
}

static bool on_gesture(const kfb_gesture_t *g)
{
    if (g->type == KFB_GESTURE_SWIPE && g->edge == KFB_EDGE_NONE && g->dir == KFB_DIR_DOWN &&
        (lv_obj_has_flag(s_list, LV_OBJ_FLAG_HIDDEN) || s_scroll_at_press <= 0)) {
        kfb_news_request(KFB_FEED_REQ_MANUAL);   /* pulled down at the top of the list */
        return true;
    }
    return false;
}

static void create(lv_obj_t *scr)
{
    s_loader = NULL;
    s_shown_fetch = -1;
    s_scroll_at_press = 0;

    s_list = lv_obj_create(scr);
    lv_obj_remove_style_all(s_list);
    lv_obj_set_size(s_list, 184, 204);
    lv_obj_align(s_list, LV_ALIGN_TOP_MID, 0, 34);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(s_list, list_pressed, LV_EVENT_PRESSED, NULL);

    s_status = tui_label(scr, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_set_width(s_status, 150);
    lv_obj_set_style_text_align(s_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_align(s_status, LV_ALIGN_TOP_MID, 0, 14);

    s_empty = lv_obj_create(scr);
    lv_obj_remove_style_all(s_empty);
    lv_obj_set_size(s_empty, 200, 110);
    lv_obj_align(s_empty, LV_ALIGN_CENTER, 0, 6);
    lv_obj_remove_flag(s_empty, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *msg = tui_label(s_empty, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_align(msg, LV_ALIGN_BOTTOM_MID, 0, 0);

    s_gen = UINT32_MAX;
    refresh(NULL);
    s_timer = lv_timer_create(refresh, 500, NULL);
    kfb_news_request(KFB_FEED_REQ_APP_OPEN);
}

static void destroy(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_loader = NULL;
}

const kfb_app_t kfb_app_news = {
    .id = "news",
    .name_tr = "Haberler",
    .name_en = "News",
    .icon = KFB_ICON_NEWS,
    .create = create,
    .destroy = destroy,
    .on_gesture = on_gesture,
};
