/* Time tools: stopwatch, countdown, pomodoro on three pages.
 * Swipe up / down (or tap the title) to change page; left / right stay with
 * the favorites ring. The timers themselves live in kfb_timers and keep
 * running when the app is closed or the screen is off. */
#include <stdio.h>
#include <string.h>
#include "kfb_app_time.h"
#include "kfb_timers.h"
#include "tui.h"

enum { PAGE_SW = 0, PAGE_CD, PAGE_POMO, PAGE_COUNT };

#define BIG_Y     (92 - 120)     /* centre offsets from the screen centre */
#define SMALL_Y   (124 - 120)
#define BTN_Y     (162 - 120)

static int s_page;                 /* kept between openings */
static lv_timer_t *s_timer;
static lv_obj_t *s_title, *s_dot[PAGE_COUNT], *s_pg[PAGE_COUNT];

/* stopwatch */
static lv_obj_t *s_sw_big, *s_sw_small, *s_sw_main, *s_sw_side, *s_sw_lap;
/* countdown */
static lv_obj_t *s_cd_ring, *s_cd_big, *s_cd_note, *s_cd_set, *s_cd_run, *s_cd_main, *s_cd_cancel;
static uint32_t s_cd_value;
/* pomodoro */
static lv_obj_t *s_po_ring, *s_po_big, *s_po_note, *s_po_cfg, *s_po_run, *s_po_work, *s_po_break;

static const char *page_title(int p)
{
    switch (p) {
    case PAGE_SW: return L("Kronometre", "Stopwatch");
    case PAGE_CD: return L("Geri sayım", "Countdown");
    default: return "Pomodoro";
    }
}

static lv_obj_t *page_obj(lv_obj_t *scr)
{
    lv_obj_t *p = lv_obj_create(scr);
    lv_obj_remove_style_all(p);
    lv_obj_set_size(p, 240, 240);
    lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return p;
}

static lv_obj_t *group_obj(lv_obj_t *parent)
{
    lv_obj_t *g = page_obj(parent);
    lv_obj_set_size(g, 240, 240);
    return g;
}

static void show_hide(lv_obj_t *o, bool show)
{
    if (show) {
        lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
}

static void set_text(lv_obj_t *l, const char *t)
{
    if (strcmp(lv_label_get_text(l), t) != 0) {
        lv_label_set_text(l, t);
    }
}

/* ---------------- refresh ---------------- */

static void refresh_sw(const kfb_timers_t *t, int64_t now)
{
    int64_t us = kfb_sw_elapsed_us(&t->sw, now);
    int64_t ds = us / 100000;            /* tenths */
    int s = (int)(ds / 10);
    char big[16], small[16];
    if (s < 3600) {
        snprintf(big, sizeof(big), "%02d:%02d", s / 60, s % 60);
        snprintf(small, sizeof(small), ".%d", (int)(ds % 10));
    } else {
        snprintf(big, sizeof(big), "%02d:%02d", s / 3600, s / 60 % 60);
        snprintf(small, sizeof(small), ":%02d.%d", s % 60, (int)(ds % 10));
    }
    set_text(s_sw_big, big);
    set_text(s_sw_small, small);
    tui_button_set_text(s_sw_main, t->sw.running ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    tui_button_set_text(s_sw_side, t->sw.running ? L("Tur", "Lap") : LV_SYMBOL_REFRESH);
    show_hide(s_sw_side, t->sw.running || us > 0);

    if (t->sw.laps == 0) {
        set_text(s_sw_lap, "");
    } else {
        int i = t->sw.laps - 1;
        int64_t split = kfb_sw_lap_split_us(&t->sw, i) / 100000;
        char line[48];
        snprintf(line, sizeof(line), "%s %d  %02d:%02d.%d%s", L("Tur", "Lap"), i + 1, (int)(split / 600),
                 (int)(split / 10 % 60), (int)(split % 10), t->sw.laps >= KFB_SW_MAX_LAPS ? L(" (dolu)", " (full)") : "");
        set_text(s_sw_lap, line);
    }
}

static void refresh_cd(const kfb_timers_t *t, int64_t now)
{
    char big[16];
    bool idle = t->cd.state == KFB_CD_IDLE;
    show_hide(s_cd_set, idle);
    show_hide(s_cd_run, !idle);
    show_hide(s_cd_ring, !idle);
    if (idle) {
        tui_fmt_left((int64_t)s_cd_value * 1000000LL, big, sizeof(big));
        set_text(s_cd_big, big);
        lv_obj_set_style_text_color(s_cd_big, lv_color_hex(KFB_COLOR_TEXT), 0);
        set_text(s_cd_note, "");
        return;
    }
    int64_t left = kfb_cd_left_us(&t->cd, now);
    tui_fmt_left(left, big, sizeof(big));
    set_text(s_cd_big, big);
    int64_t total = (int64_t)t->cd.total_s * 1000000LL;
    lv_arc_set_value(s_cd_ring, total > 0 ? (int32_t)(left * 1000 / total) : 0);

    bool done = t->cd.state == KFB_CD_DONE;
    lv_obj_set_style_text_color(s_cd_big, lv_color_hex(done ? KFB_COLOR_WARN : KFB_COLOR_TEXT), 0);
    set_text(s_cd_note, done ? L("Süre doldu", "Time's up")
                             : t->cd.state == KFB_CD_PAUSED ? L("Duraklatıldı", "Paused") : "");
    tui_button_set_text(s_cd_main, done ? LV_SYMBOL_OK
                                        : t->cd.state == KFB_CD_RUNNING ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    show_hide(s_cd_cancel, !done);
}

static void refresh_po(const kfb_timers_t *t, int64_t now)
{
    char big[16], note[48];
    bool off = t->pomo.phase == KFB_POMO_OFF;
    show_hide(s_po_cfg, off);
    show_hide(s_po_run, !off);
    show_hide(s_po_ring, !off);
    tui_fmt_left(kfb_pomo_left_us(&t->pomo, now), big, sizeof(big));
    set_text(s_po_big, big);
    if (off) {
        set_text(s_po_note, L("Hazır", "Ready"));
        lv_obj_set_style_text_color(s_po_note, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
        char v[24];
        snprintf(v, sizeof(v), L("Çalışma %u dk", "Work %u min"), t->pomo.work_min);
        set_text(s_po_work, v);
        snprintf(v, sizeof(v), L("Mola %u dk", "Break %u min"), t->pomo.break_min);
        set_text(s_po_break, v);
        return;
    }
    bool work = t->pomo.phase == KFB_POMO_WORK;
    uint32_t color = work ? KFB_COLOR_ACCENT : KFB_COLOR_WARN;
    snprintf(note, sizeof(note), work ? L("Çalışma · %u. tur", "Work · round %u") : L("Mola · %u tur bitti", "Break · %u done"),
             work ? t->pomo.done_work + 1 : t->pomo.done_work);
    set_text(s_po_note, note);
    lv_obj_set_style_text_color(s_po_note, lv_color_hex(color), 0);
    lv_obj_set_style_arc_color(s_po_ring, lv_color_hex(color), LV_PART_INDICATOR);
    int64_t len = (int64_t)(work ? t->pomo.work_min : t->pomo.break_min) * 60000000LL;
    lv_arc_set_value(s_po_ring, len > 0 ? (int32_t)(kfb_pomo_left_us(&t->pomo, now) * 1000 / len) : 0);
}

static void refresh(lv_timer_t *tm)
{
    (void)tm;
    kfb_timers_t t;
    kfb_timers_get(&t);
    int64_t now = kfb_timers_now_us();
    switch (s_page) {
    case PAGE_SW: refresh_sw(&t, now); break;
    case PAGE_CD: refresh_cd(&t, now); break;
    default: refresh_po(&t, now); break;
    }
}

static void show_page(int p)
{
    s_page = (p + PAGE_COUNT) % PAGE_COUNT;
    for (int i = 0; i < PAGE_COUNT; i++) {
        show_hide(s_pg[i], i == s_page);
        lv_obj_set_style_bg_color(s_dot[i], lv_color_hex(i == s_page ? KFB_COLOR_ACCENT : 0x34444C), 0);
    }
    lv_label_set_text(s_title, page_title(s_page));
    refresh(NULL);
}

/* ---------------- events ---------------- */

static void sw_main_cb(lv_event_t *e)
{
    (void)e;
    kfb_timers_sw_start_stop();
    refresh(NULL);
}

static void sw_side_cb(lv_event_t *e)
{
    (void)e;
    kfb_timers_t t;
    kfb_timers_get(&t);
    if (t.sw.running) {
        kfb_timers_sw_lap();
    } else {
        kfb_timers_sw_reset();
    }
    refresh(NULL);
}

static void cd_step_cb(lv_event_t *e)
{
    int dir = (int)(intptr_t)lv_event_get_user_data(e);
    int step = (dir > 0 ? s_cd_value >= 600 : s_cd_value > 600) ? 60 : 30;
    int v = (int)s_cd_value + dir * step;
    if (v < 30) v = 30;
    if (v > 99 * 60) v = 99 * 60;
    s_cd_value = (uint32_t)v;
    refresh(NULL);
}

static void cd_preset_cb(lv_event_t *e)
{
    s_cd_value = (uint32_t)(intptr_t)lv_event_get_user_data(e) * 60;
    refresh(NULL);
}

static void cd_start_cb(lv_event_t *e)
{
    (void)e;
    kfb_timers_cd_start(s_cd_value);
    refresh(NULL);
}

static void cd_main_cb(lv_event_t *e)
{
    (void)e;
    kfb_timers_t t;
    kfb_timers_get(&t);
    if (t.cd.state == KFB_CD_DONE) {
        kfb_timers_cd_cancel();
    } else {
        kfb_timers_cd_pause_resume();
    }
    refresh(NULL);
}

static void cd_cancel_cb(lv_event_t *e)
{
    (void)e;
    kfb_timers_cd_cancel();
    refresh(NULL);
}

static void po_adj_cb(lv_event_t *e)
{
    int code = (int)(intptr_t)lv_event_get_user_data(e);   /* +-1 work (x5 min), +-2 break */
    kfb_timers_t t;
    kfb_timers_get(&t);
    int w = t.pomo.work_min, b = t.pomo.break_min;
    if (code == 1 || code == -1) {
        w += code * 5;
    } else {
        b += code / 2;
    }
    kfb_timers_pomo_set((uint16_t)(w < 0 ? 0 : w), (uint16_t)(b < 0 ? 0 : b));
    refresh(NULL);
}

static void po_start_cb(lv_event_t *e)
{
    (void)e;
    kfb_timers_pomo_start();
    refresh(NULL);
}

static void po_stop_cb(lv_event_t *e)
{
    (void)e;
    kfb_timers_pomo_stop();
    refresh(NULL);
}

static void title_cb(lv_event_t *e)
{
    (void)e;
    show_page(s_page + 1);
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
        show_page(s_page - 1);
        return true;
    }
    return false;
}

/* ---------------- build ---------------- */

static lv_obj_t *big_label(lv_obj_t *parent)
{
    lv_obj_t *l = tui_label(parent, &kfb_font_clock_52, KFB_COLOR_TEXT, "00:00");
    lv_obj_align(l, LV_ALIGN_CENTER, 0, BIG_Y);
    return l;
}

static lv_obj_t *note_label(lv_obj_t *parent, uint32_t color)
{
    lv_obj_t *l = tui_label(parent, &kfb_font_ui_14, color, "");
    lv_obj_align(l, LV_ALIGN_CENTER, 0, SMALL_Y + 2);
    return l;
}

static void build_sw(lv_obj_t *p)
{
    s_sw_big = big_label(p);
    s_sw_small = tui_label(p, &kfb_font_ui_18, KFB_COLOR_ACCENT, "");
    lv_obj_align(s_sw_small, LV_ALIGN_CENTER, 0, SMALL_Y);
    s_sw_main = tui_round_button(p, 56, KFB_COLOR_ACCENT, LV_SYMBOL_PLAY, sw_main_cb, NULL);
    lv_obj_align(s_sw_main, LV_ALIGN_CENTER, 34, BTN_Y);
    s_sw_side = tui_round_button(p, 44, 0x1C2A30, LV_SYMBOL_REFRESH, sw_side_cb, NULL);
    lv_obj_align(s_sw_side, LV_ALIGN_CENTER, -40, BTN_Y);
    s_sw_lap = tui_label(p, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_align(s_sw_lap, LV_ALIGN_CENTER, 0, 202 - 120);
}

static void build_cd(lv_obj_t *p)
{
    s_cd_ring = tui_ring(p, KFB_COLOR_ACCENT);
    s_cd_big = big_label(p);
    s_cd_note = note_label(p, KFB_COLOR_WARN);

    s_cd_set = group_obj(p);
    lv_obj_t *minus = tui_round_button(s_cd_set, 40, 0x1C2A30, LV_SYMBOL_MINUS, cd_step_cb, (void *)(intptr_t)-1);
    lv_obj_add_event_cb(minus, cd_step_cb, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)-1);
    lv_obj_align(minus, LV_ALIGN_CENTER, -64, 150 - 120);
    lv_obj_t *plus = tui_round_button(s_cd_set, 40, 0x1C2A30, LV_SYMBOL_PLUS, cd_step_cb, (void *)(intptr_t)1);
    lv_obj_add_event_cb(plus, cd_step_cb, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)1);
    lv_obj_align(plus, LV_ALIGN_CENTER, 64, 150 - 120);
    lv_obj_t *start = tui_round_button(s_cd_set, 52, KFB_COLOR_ACCENT, LV_SYMBOL_PLAY, cd_start_cb, NULL);
    lv_obj_align(start, LV_ALIGN_CENTER, 0, 150 - 120);

    static const uint8_t presets[] = {1, 5, 10, 25};
    for (int i = 0; i < 4; i++) {
        char txt[12];
        snprintf(txt, sizeof(txt), tui_tr() ? "%u dk" : "%um", presets[i]);
        lv_obj_t *b = tui_pill_button(s_cd_set, 40, 26, txt, cd_preset_cb, (void *)(intptr_t)presets[i]);
        lv_obj_align(b, LV_ALIGN_CENTER, -69 + i * 46, 190 - 120);
    }

    s_cd_run = group_obj(p);
    s_cd_cancel = tui_round_button(s_cd_run, 44, 0x1C2A30, LV_SYMBOL_CLOSE, cd_cancel_cb, NULL);
    lv_obj_align(s_cd_cancel, LV_ALIGN_CENTER, -40, 166 - 120);
    s_cd_main = tui_round_button(s_cd_run, 56, KFB_COLOR_ACCENT, LV_SYMBOL_PAUSE, cd_main_cb, NULL);
    lv_obj_align(s_cd_main, LV_ALIGN_CENTER, 34, 166 - 120);
}

static void adj_row(lv_obj_t *parent, int y, int code, lv_obj_t **label)
{
    lv_obj_t *m = tui_round_button(parent, 30, 0x1C2A30, LV_SYMBOL_MINUS, po_adj_cb, (void *)(intptr_t)-code);
    lv_obj_align(m, LV_ALIGN_CENTER, -70, y - 120);
    lv_obj_t *p = tui_round_button(parent, 30, 0x1C2A30, LV_SYMBOL_PLUS, po_adj_cb, (void *)(intptr_t)code);
    lv_obj_align(p, LV_ALIGN_CENTER, 70, y - 120);
    *label = tui_label(parent, &kfb_font_ui_14, KFB_COLOR_TEXT, "");
    lv_obj_align(*label, LV_ALIGN_CENTER, 0, y - 120);
}

static void build_po(lv_obj_t *p)
{
    s_po_ring = tui_ring(p, KFB_COLOR_ACCENT);
    s_po_big = big_label(p);
    s_po_note = note_label(p, KFB_COLOR_TEXT_MUTED);

    s_po_cfg = group_obj(p);
    adj_row(s_po_cfg, 150, 1, &s_po_work);
    adj_row(s_po_cfg, 182, 2, &s_po_break);
    lv_obj_t *start = tui_pill_button(s_po_cfg, 58, 24, LV_SYMBOL_PLAY, po_start_cb, NULL);
    lv_obj_align(start, LV_ALIGN_CENTER, 0, 212 - 120);

    s_po_run = group_obj(p);
    lv_obj_t *stop = tui_round_button(s_po_run, 48, 0x1C2A30, LV_SYMBOL_STOP, po_stop_cb, NULL);
    lv_obj_align(stop, LV_ALIGN_CENTER, 0, 166 - 120);
}

static void create(lv_obj_t *scr)
{
    s_cd_value = kfb_timers_cd_default_s();

    for (int i = 0; i < PAGE_COUNT; i++) {
        s_pg[i] = page_obj(scr);
    }
    build_sw(s_pg[PAGE_SW]);
    build_cd(s_pg[PAGE_CD]);
    build_po(s_pg[PAGE_POMO]);

    s_title = tui_label(scr, &kfb_font_ui_18, KFB_COLOR_TEXT, "");
    lv_obj_align(s_title, LV_ALIGN_TOP_MID, 0, 18);
    lv_obj_add_flag(s_title, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(s_title, 12);
    lv_obj_add_event_cb(s_title, title_cb, LV_EVENT_CLICKED, NULL);
    for (int i = 0; i < PAGE_COUNT; i++) {
        lv_obj_t *d = lv_obj_create(scr);
        lv_obj_remove_style_all(d);
        lv_obj_set_size(d, 6, 6);
        lv_obj_set_style_radius(d, 3, 0);
        lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
        lv_obj_align(d, LV_ALIGN_TOP_MID, (i - 1) * 12, 46);
        s_dot[i] = d;
    }

    show_page(s_page);
    s_timer = lv_timer_create(refresh, 100, NULL);
}

static void destroy(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
}

const kfb_app_t kfb_app_timers = {
    .id = "timers",
    .name_tr = "Zaman araçları",
    .name_en = "Timers",
    .icon = KFB_ICON_TIMER,
    .create = create,
    .destroy = destroy,
    .on_gesture = on_gesture,
};
