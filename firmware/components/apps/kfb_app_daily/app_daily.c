/* Daily content: two pages stacked vertically (swipe up / down).
 *   0  Günün bilgisi: the Kanguru's intro line, the year, the event.
 *   1  Günün şarkısı: title, artist, year and chart position, and a short
 *      line from the Kanguru. Text only: no sound, no lyrics.
 * Opening the app marks today's content as seen (the home bubble calms
 * down). Data: kfb_daily (cached; offline the last content stays). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "kfb_app_daily.h"
#include "kfb_daily.h"
#include "kfb_kanguru.h"
#include "tui.h"

enum { PG_FACT = 0, PG_SONG, PG_COUNT };

static lv_timer_t *s_timer;
static uint32_t s_gen = UINT32_MAX;
static int s_page;
static lv_obj_t *s_pg[PG_COUNT], *s_dot[PG_COUNT], *s_status;
static lv_obj_t *s_fact_intro, *s_fact_year, *s_fact_text;
static lv_obj_t *s_song_box, *s_song_title, *s_song_artist, *s_song_meta, *s_song_line, *s_song_empty, *s_loader;

static void set_text(lv_obj_t *l, const char *t)
{
    if (strcmp(lv_label_get_text(l), t) != 0) {
        lv_label_set_text(l, t);
    }
}

static lv_obj_t *centered(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int w)
{
    lv_obj_t *l = tui_label(parent, font, color, "");
    lv_obj_set_width(l, w);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    return l;
}

static lv_obj_t *column(lv_obj_t *parent, int y, int h)
{
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, 200, h);
    lv_obj_align(c, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return c;
}

/* A music note from primitives: a tilted oval and a stem with a flag. */
static void note_icon(lv_obj_t *parent)
{
    lv_obj_t *n = lv_obj_create(parent);
    lv_obj_remove_style_all(n);
    lv_obj_set_size(n, 18, 22);
    lv_obj_remove_flag(n, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_color_t c = lv_color_hex(KFB_COLOR_ACCENT);
    lv_obj_t *head = lv_obj_create(n);
    lv_obj_remove_style_all(head);
    lv_obj_set_size(head, 10, 7);
    lv_obj_set_pos(head, 0, 15);
    lv_obj_set_style_radius(head, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(head, c, 0);
    lv_obj_set_style_bg_opa(head, LV_OPA_COVER, 0);
    lv_obj_t *stem = lv_obj_create(n);
    lv_obj_remove_style_all(stem);
    lv_obj_set_size(stem, 2, 18);
    lv_obj_set_pos(stem, 8, 1);
    lv_obj_set_style_bg_color(stem, c, 0);
    lv_obj_set_style_bg_opa(stem, LV_OPA_COVER, 0);
    lv_obj_t *flag = lv_obj_create(n);
    lv_obj_remove_style_all(flag);
    lv_obj_set_size(flag, 7, 3);
    lv_obj_set_pos(flag, 9, 2);
    lv_obj_set_style_radius(flag, 2, 0);
    lv_obj_set_style_transform_rotation(flag, 350, 0);
    lv_obj_set_style_bg_color(flag, c, 0);
    lv_obj_set_style_bg_opa(flag, LV_OPA_COVER, 0);
}

static void show_page(int p)
{
    s_page = p < 0 ? 0 : p >= PG_COUNT ? PG_COUNT - 1 : p;
    for (int i = 0; i < PG_COUNT; i++) {
        if (i == s_page) {
            lv_obj_remove_flag(s_pg[i], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_pg[i], LV_OBJ_FLAG_HIDDEN);
        }
        lv_obj_set_style_bg_color(s_dot[i], lv_color_hex(i == s_page ? KFB_COLOR_ACCENT : 0x34444C), 0);
    }
}

static void refresh(lv_timer_t *t)
{
    (void)t;
    kfb_feed_status_t st;
    kfb_daily_t *d = malloc(sizeof(kfb_daily_t));
    if (!d) {
        return;
    }
    kfb_daily_get(d, &st);
    if (st.generation == s_gen && !(st.activity != KFB_FEED_IDLE) == !s_loader) {
        free(d);
        return;
    }
    s_gen = st.generation;
    bool tr = tui_tr();
    bool busy = st.activity != KFB_FEED_IDLE;
    int32_t day = d->day ? d->day : kfb_daily_today();
    struct tm now;
    int hour = tui_now(&now) ? now.tm_hour : 12;

    /* status: only when something is off; the content speaks for itself */
    const char *line = "";
    uint32_t color = KFB_COLOR_TEXT_MUTED;
    if (busy) {
        line = L("Güncelleniyor…", "Updating…");
        color = KFB_COLOR_ACCENT;
    } else if (d->day && d->day != kfb_daily_today() && kfb_daily_today()) {
        line = st.no_network ? L("Wi-Fi kapalı · dünkü içerik", "Wi-Fi off · yesterday's")
                             : L("Bugünkü henüz gelmedi", "Today's not here yet");
        color = KFB_COLOR_WARN;
    }
    set_text(s_status, line);
    lv_obj_set_style_text_color(s_status, lv_color_hex(color), 0);

    /* fact */
    char buf[48];
    if (d->fact_builtin || d->fact.year == 0) {
        set_text(s_fact_intro, L("Kanguru bilgisi", "Kangaroo fact"));
        set_text(s_fact_year, "");
        lv_obj_add_flag(s_fact_year, LV_OBJ_FLAG_HIDDEN);
    } else {
        set_text(s_fact_intro, kfb_daily_fact_intro(day, tr));
        if (d->fact.year < 0) {
            snprintf(buf, sizeof(buf), tr ? "MÖ %d" : "%d BC", -d->fact.year);
        } else {
            snprintf(buf, sizeof(buf), "%d", d->fact.year);
        }
        set_text(s_fact_year, buf);
        lv_obj_remove_flag(s_fact_year, LV_OBJ_FLAG_HIDDEN);
    }
    set_text(s_fact_text, d->has_fact ? d->fact.text : "");

    /* song */
    if (d->has_song) {
        lv_obj_remove_flag(s_song_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_song_empty, LV_OBJ_FLAG_HIDDEN);
        set_text(s_song_title, d->song.title);
        set_text(s_song_artist, d->song.artist);
        char meta[48];
        if (d->song.year > 0) {
            snprintf(meta, sizeof(meta), "%d · %s #%d", d->song.year, L("Türkiye", "Türkiye"), d->song.rank);
        } else {
            snprintf(meta, sizeof(meta), "%s #%d", L("Türkiye listesi", "Türkiye chart"), d->song.rank);
        }
        set_text(s_song_meta, meta);
        set_text(s_song_line, kfb_daily_song_intro(day, hour, tr));
    } else {
        lv_obj_add_flag(s_song_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_song_empty, LV_OBJ_FLAG_HIDDEN);
        set_text(lv_obj_get_child(s_song_empty, 0),
                 busy ? L("Şarkı seçiliyor…", "Picking a song…")
                      : st.no_network ? L("Şarkı için Wi-Fi gerekli", "Needs Wi-Fi for a song")
                                      : L("Şarkı henüz gelmedi", "No song yet"));
    }
    if (busy && !d->has_song && !s_loader) {
        s_loader = kfb_kanguru_loader_create(s_song_empty, 56);
        lv_obj_align(s_loader, LV_ALIGN_TOP_MID, 0, 0);
    } else if ((!busy || d->has_song) && s_loader) {
        lv_obj_delete(s_loader);
        s_loader = NULL;
    }
    free(d);
}

static bool on_gesture(const kfb_gesture_t *g)
{
    if (g->type != KFB_GESTURE_SWIPE || g->edge != KFB_EDGE_NONE) {
        return false;
    }
    if (g->dir == KFB_DIR_UP) {
        show_page(s_page + 1);
        return true;
    }
    if (g->dir == KFB_DIR_DOWN) {
        if (s_page == 0) {
            kfb_daily_request(KFB_FEED_REQ_MANUAL);   /* retries if today's is missing */
        } else {
            show_page(s_page - 1);
        }
        return true;
    }
    return false;
}

static lv_obj_t *page_obj(lv_obj_t *scr)
{
    lv_obj_t *p = lv_obj_create(scr);
    lv_obj_remove_style_all(p);
    lv_obj_set_size(p, 240, 240);
    lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return p;
}

static void create(lv_obj_t *scr)
{
    s_loader = NULL;
    for (int i = 0; i < PG_COUNT; i++) {
        s_pg[i] = page_obj(scr);
    }

    /* page 0: fact */
    lv_obj_t *t = tui_label(s_pg[PG_FACT], &kfb_font_ui_18, KFB_COLOR_ACCENT, L("Günün bilgisi", "Fact of the day"));
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 36);
    lv_obj_t *c = column(s_pg[PG_FACT], 60, 160);
    lv_obj_set_style_pad_row(c, 4, 0);
    s_fact_intro = centered(c, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, 180);
    s_fact_year = centered(c, &kfb_font_ui_18, KFB_COLOR_TEXT, 180);
    s_fact_text = centered(c, &kfb_font_ui_14, KFB_COLOR_TEXT, 186);

    /* page 1: song */
    lv_obj_t *row = lv_obj_create(s_pg[PG_SONG]);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 6, 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    note_icon(row);
    tui_label(row, &kfb_font_ui_18, KFB_COLOR_ACCENT, L("Günün şarkısı", "Song of the day"));
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 34);
    s_song_box = column(s_pg[PG_SONG], 60, 150);
    lv_obj_set_style_pad_row(s_song_box, 4, 0);
    s_song_title = centered(s_song_box, &kfb_font_ui_18, KFB_COLOR_TEXT, 186);
    s_song_artist = centered(s_song_box, &kfb_font_ui_14, KFB_COLOR_ACCENT, 180);
    s_song_meta = centered(s_song_box, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, 180);
    /* the Kanguru's line in a small bubble */
    lv_obj_t *bub = lv_obj_create(s_song_box);
    lv_obj_remove_style_all(bub);
    lv_obj_set_size(bub, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(bub, 10, 0);
    lv_obj_set_style_pad_ver(bub, 4, 0);
    lv_obj_set_style_radius(bub, 12, 0);
    lv_obj_set_style_bg_color(bub, lv_color_hex(0x16262A), 0);
    lv_obj_set_style_bg_opa(bub, LV_OPA_COVER, 0);
    lv_obj_set_style_margin_top(bub, 4, 0);
    lv_obj_remove_flag(bub, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    s_song_line = tui_label(bub, &kfb_font_ui_14, KFB_COLOR_TEXT, "");
    lv_obj_set_style_max_width(s_song_line, 196, 0);
    lv_label_set_long_mode(s_song_line, LV_LABEL_LONG_WRAP);

    s_song_empty = lv_obj_create(s_pg[PG_SONG]);
    lv_obj_remove_style_all(s_song_empty);
    lv_obj_set_size(s_song_empty, 200, 100);
    lv_obj_align(s_song_empty, LV_ALIGN_CENTER, 0, 14);
    lv_obj_remove_flag(s_song_empty, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *msg = tui_label(s_song_empty, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_align(msg, LV_ALIGN_BOTTOM_MID, 0, 0);

    s_status = tui_label(scr, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_set_width(s_status, 150);
    lv_obj_set_style_text_align(s_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_align(s_status, LV_ALIGN_TOP_MID, 0, 14);

    for (int i = 0; i < PG_COUNT; i++) {
        lv_obj_t *d = lv_obj_create(scr);
        lv_obj_remove_style_all(d);
        lv_obj_set_size(d, 6, 6);
        lv_obj_set_style_radius(d, 3, 0);
        lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
        lv_obj_align(d, LV_ALIGN_RIGHT_MID, -6, i * 12 - 6);
        s_dot[i] = d;
    }

    show_page(PG_FACT);
    s_gen = UINT32_MAX;
    refresh(NULL);
    s_timer = lv_timer_create(refresh, 500, NULL);
    kfb_daily_set_seen(true);
    kfb_daily_request(KFB_FEED_REQ_APP_OPEN);
}

static void destroy(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_loader = NULL;
}

const kfb_app_t kfb_app_daily = {
    .id = "daily",
    .name_tr = "Günün içeriği",
    .name_en = "Daily",
    .icon = KFB_ICON_CALENDAR,
    .flags = KFB_APP_HIDDEN,
    .create = create,
    .destroy = destroy,
    .on_gesture = on_gesture,
};
