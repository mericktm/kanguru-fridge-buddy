/* Weather: three pages stacked vertically.
 *   0 now        temperature, condition, feels like, high / low, humidity, wind, rain chance
 *   1 forecast   today and the next four days
 *   2 details    gusts, pressure, UV, sunrise / sunset, location, data source
 * Swipe up / down moves between pages; swiping down on the first page
 * refreshes (pull to refresh). Left / right stay with the favorites ring.
 * The data comes from kfb_weather (cache first, network when needed). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "kfb_app_weather.h"
#include "kfb_kanguru.h"
#include "kfb_weather.h"
#include "tui.h"
#include "wx_icons.h"

enum { PG_NOW = 0, PG_DAYS, PG_MORE, PG_COUNT };

#define ROW_TOP 46
#define ROW_H   31
#define DETAIL_ROWS 6

static int s_page;
static lv_timer_t *s_timer;
static uint32_t s_gen = UINT32_MAX;
static int64_t s_last_minute = -1;
static lv_obj_t *s_scr, *s_pg[PG_COUNT], *s_dot[PG_COUNT];

/* page 0 */
static lv_obj_t *s_status, *s_icon_slot, *s_icon, *s_temp, *s_cond, *s_sub, *s_cell_cap[3], *s_cell_val[3], *s_loader;
/* page 1 */
static lv_obj_t *s_day_name[KFB_WX_DAYS], *s_day_icon_slot[KFB_WX_DAYS], *s_day_icon[KFB_WX_DAYS],
    *s_day_pct[KFB_WX_DAYS], *s_day_hi[KFB_WX_DAYS], *s_day_lo[KFB_WX_DAYS], *s_days_empty;
/* page 2 */
static lv_obj_t *s_det_val[DETAIL_ROWS], *s_loc_btn, *s_source;
/* location picker */
static lv_obj_t *s_picker, *s_roller;

/* ---------------- formatting ---------------- */

static void fmt_temp(char *out, size_t cap, float c)
{
    int v = (int)lroundf(c);
    snprintf(out, cap, "%d°", v == 0 ? 0 : v);   /* no "-0°" */
}

static void fmt_age(char *out, size_t cap, int64_t secs)
{
    if (secs < 60) {
        snprintf(out, cap, "%s", L("az önce", "just now"));
    } else if (secs < 3600) {
        snprintf(out, cap, L("%d dk önce", "%d min ago"), (int)(secs / 60));
    } else if (secs < 86400) {
        snprintf(out, cap, L("%d sa önce", "%d h ago"), (int)(secs / 3600));
    } else {
        snprintf(out, cap, L("%d gün önce", "%d d ago"), (int)(secs / 86400));
    }
}

static void fmt_pct(char *out, size_t cap, uint8_t pct)
{
    if (pct == KFB_WX_UNKNOWN_PCT) {
        snprintf(out, cap, "--");
    } else {
        kfb_i18n_format_percent(pct, out, cap);
    }
}

/* Local time of the forecast location. */
static void loc_tm(int64_t t, int32_t offset, struct tm *out)
{
    time_t lt = (time_t)(t + offset);
    gmtime_r(&lt, out);
}

static void set_text(lv_obj_t *l, const char *t)
{
    if (strcmp(lv_label_get_text(l), t) != 0) {
        lv_label_set_text(l, t);
    }
}

static void replace_icon(lv_obj_t **icon, lv_obj_t *slot, kfb_wx_icon_t kind, bool day, int size)
{
    if (*icon) {
        lv_obj_delete(*icon);
        *icon = NULL;
    }
    if (slot) {
        *icon = wx_icon_create(slot, kind, day, size);
    }
}

/* ---------------- refresh ---------------- */

static void refresh_status(const kfb_wx_t *d, const kfb_wx_status_t *st, int64_t now)
{
    char line[96], age[24];
    uint32_t color = KFB_COLOR_TEXT_MUTED;
    bool busy = st->activity != KFB_WX_IDLE;
    if (busy) {
        snprintf(line, sizeof(line), "%s", st->activity == KFB_WX_LOCATING ? L("Konum aranıyor…", "Finding location…")
                                                                            : L("Güncelleniyor…", "Updating…"));
        color = KFB_COLOR_ACCENT;
    } else if (!st->has_data) {
        kfb_loc_t loc;
        kfb_weather_location(&loc);
        snprintf(line, sizeof(line), "%s", loc.name);
    } else {
        if (st->clock_unset) {
            snprintf(age, sizeof(age), "%s", L("saat yok", "no clock"));
        } else {
            fmt_age(age, sizeof(age), now - d->fetched_at);
        }
        if (st->fails > 0 && !st->no_network) {
            snprintf(line, sizeof(line), "%s · %s · %s", d->loc.name, L("güncellenemedi", "update failed"), age);
            color = KFB_COLOR_WARN;
        } else if (st->no_network) {
            snprintf(line, sizeof(line), "%s · %s · %s", d->loc.name, L("Wi-Fi kapalı", "Wi-Fi off"), age);
            color = KFB_COLOR_WARN;
        } else {
            snprintf(line, sizeof(line), "%s · %s", d->loc.name, age);
            if (!st->clock_unset && now - d->fetched_at > 3 * 3600) {
                color = KFB_COLOR_WARN;
            }
        }
    }
    set_text(s_status, line);
    lv_obj_set_style_text_color(s_status, lv_color_hex(color), 0);
}

/* While loading, the hopping Kanguru takes the place of the weather icon
 * (no spinner, product spec 4.6); cached data stays visible meanwhile. */
static void show_loader(bool on)
{
    if (on && !s_loader) {
        replace_icon(&s_icon, NULL, 0, true, 0);
        s_loader = kfb_kanguru_loader_create(s_icon_slot, 50);
        lv_obj_align(s_loader, LV_ALIGN_BOTTOM_MID, 0, 0);
    } else if (!on && s_loader) {
        lv_obj_delete(s_loader);
        s_loader = NULL;
    }
}

static void refresh_now(const kfb_wx_t *d, const kfb_wx_status_t *st)
{
    char buf[64], a[16], b[16];
    bool busy = st->activity != KFB_WX_IDLE;
    show_loader(busy);
    if (!st->has_data) {
        replace_icon(&s_icon, NULL, 0, true, 0);
        set_text(s_temp, "--°");
        set_text(s_cond, L("Henüz veri yok", "No data yet"));
        const char *hint = st->no_network ? L("Wi-Fi gerekli (hızlı ayarlar)", "Needs Wi-Fi (quick settings)")
                                          : L("Aşağı kaydır: yenile", "Swipe down to refresh");
        set_text(s_sub, hint);
        for (int i = 0; i < 3; i++) {
            set_text(s_cell_val[i], "--");
        }
        return;
    }
    const kfb_wx_now_t *n = &d->now;
    if (!busy) {
        replace_icon(&s_icon, s_icon_slot, kfb_wx_code_icon(n->code), n->is_day, 64);
    }
    fmt_temp(buf, sizeof(buf), n->temp_c);
    set_text(s_temp, buf);
    set_text(s_cond, kfb_wx_code_text(n->code, n->is_day, tui_tr()));
    fmt_temp(a, sizeof(a), n->feels_c);
    if (d->n_days > 0) {
        char hi[12], lo[12];
        fmt_temp(hi, sizeof(hi), d->day[0].tmax_c);
        fmt_temp(lo, sizeof(lo), d->day[0].tmin_c);
        snprintf(buf, sizeof(buf), "%s %s · " LV_SYMBOL_UP " %s  " LV_SYMBOL_DOWN " %s", L("Hissedilen", "Feels"), a, hi,
                 lo);
    } else {
        snprintf(buf, sizeof(buf), "%s %s", L("Hissedilen", "Feels like"), a);
    }
    set_text(s_sub, buf);

    fmt_pct(b, sizeof(b), n->humidity);
    set_text(s_cell_val[0], b);
    snprintf(buf, sizeof(buf), "%d %s", (int)lroundf(n->wind_kmh), L("km/sa", "km/h"));
    set_text(s_cell_val[1], buf);
    snprintf(buf, sizeof(buf), "%s %s", L("Rüzgar", "Wind"), kfb_wx_compass(n->wind_dir, tui_tr()));
    set_text(s_cell_cap[1], buf);
    fmt_pct(b, sizeof(b), n->precip_pct);
    set_text(s_cell_val[2], b);
}

static void refresh_days(const kfb_wx_t *d, const kfb_wx_status_t *st)
{
    static const char *const wd_tr[7] = {"Paz", "Pzt", "Sal", "Çar", "Per", "Cum", "Cmt"};
    static const char *const wd_en[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    int n = st->has_data ? d->n_days : 0;
    if (n == 0) {
        lv_obj_remove_flag(s_days_empty, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_days_empty, LV_OBJ_FLAG_HIDDEN);
    }
    for (int i = 0; i < KFB_WX_DAYS; i++) {
        lv_obj_t *row = lv_obj_get_parent(s_day_name[i]);
        if (i >= n) {
            lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(row, LV_OBJ_FLAG_HIDDEN);
        const kfb_wx_day_t *day = &d->day[i];
        struct tm t;
        loc_tm(day->date + 12 * 3600, 0, &t);   /* the date is local midnight already */
        const char *name = i == 0 ? L("Bugün", "Today") : i == 1 ? L("Yarın", "Tmrw")
                                                             : (tui_tr() ? wd_tr : wd_en)[t.tm_wday];
        set_text(s_day_name[i], name);
        replace_icon(&s_day_icon[i], s_day_icon_slot[i], kfb_wx_code_icon(day->code), true, 24);
        char buf[16];
        fmt_pct(buf, sizeof(buf), day->precip_pct);
        set_text(s_day_pct[i], day->precip_pct == KFB_WX_UNKNOWN_PCT || day->precip_pct < 10 ? "" : buf);
        lv_obj_set_style_text_color(s_day_pct[i],
                                    lv_color_hex(day->precip_pct >= 50 && day->precip_pct != KFB_WX_UNKNOWN_PCT
                                                     ? KFB_COLOR_ACCENT : KFB_COLOR_TEXT_MUTED), 0);
        fmt_temp(buf, sizeof(buf), day->tmax_c);
        set_text(s_day_hi[i], buf);
        fmt_temp(buf, sizeof(buf), day->tmin_c);
        set_text(s_day_lo[i], buf);
        lv_obj_align(s_day_lo[i], LV_ALIGN_RIGHT_MID, 0, 1);
        lv_obj_align(s_day_hi[i], LV_ALIGN_RIGHT_MID, -32, 0);
        lv_obj_align(s_day_pct[i], LV_ALIGN_RIGHT_MID, -68, 1);
    }
}

static void refresh_more(const kfb_wx_t *d, const kfb_wx_status_t *st)
{
    char v[DETAIL_ROWS][24];
    for (int i = 0; i < DETAIL_ROWS; i++) {
        snprintf(v[i], sizeof(v[i]), "--");
    }
    if (st->has_data) {
        fmt_temp(v[0], sizeof(v[0]), d->now.feels_c);
        snprintf(v[1], sizeof(v[1]), "%d %s", (int)lroundf(d->now.gust_kmh), L("km/sa", "km/h"));
        if (d->now.pressure_hpa > 0) {
            snprintf(v[2], sizeof(v[2]), "%d hPa", (int)lroundf(d->now.pressure_hpa));
        }
        if (d->uv_max >= 0) {
            snprintf(v[3], sizeof(v[3]), "%.1f", (double)d->uv_max);
        }
        struct tm t;
        if (d->sunrise) {
            loc_tm(d->sunrise, d->utc_offset_s, &t);
            snprintf(v[4], sizeof(v[4]), "%02d:%02d", t.tm_hour, t.tm_min);
        }
        if (d->sunset) {
            loc_tm(d->sunset, d->utc_offset_s, &t);
            snprintf(v[5], sizeof(v[5]), "%02d:%02d", t.tm_hour, t.tm_min);
        }
    }
    for (int i = 0; i < DETAIL_ROWS; i++) {
        set_text(s_det_val[i], v[i]);
    }
    kfb_loc_t loc;
    kfb_weather_location(&loc);
    char b[64];
    snprintf(b, sizeof(b), "%s%s  " LV_SYMBOL_RIGHT, loc.name, loc.source == KFB_LOC_IP ? " (IP)" : "");
    tui_button_set_text(s_loc_btn, b);
    if (st->ip_failed) {
        set_text(s_source, L("IP ile konum bulunamadı", "IP location not found"));
        lv_obj_set_style_text_color(s_source, lv_color_hex(KFB_COLOR_WARN), 0);
    } else {
        set_text(s_source, "Open-Meteo.com");
        lv_obj_set_style_text_color(s_source, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
    }
}

static void refresh(lv_timer_t *t)
{
    (void)t;
    uint32_t gen = kfb_weather_generation();
    int64_t now = time(NULL);
    if (gen == s_gen && now / 60 == s_last_minute) {
        return;
    }
    s_gen = gen;
    s_last_minute = now / 60;

    kfb_wx_t *d = lv_malloc(sizeof(kfb_wx_t));
    if (!d) {
        return;
    }
    kfb_wx_status_t st;
    kfb_weather_get(d, &st);
    refresh_status(d, &st, now);
    refresh_now(d, &st);
    refresh_days(d, &st);
    refresh_more(d, &st);
    lv_free(d);
}

/* ---------------- pages ---------------- */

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

static lv_obj_t *page_obj(lv_obj_t *scr)
{
    lv_obj_t *p = lv_obj_create(scr);
    lv_obj_remove_style_all(p);
    lv_obj_set_size(p, 240, 240);
    lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return p;
}

static lv_obj_t *icon_slot(lv_obj_t *parent, int size)
{
    lv_obj_t *s = lv_obj_create(parent);
    lv_obj_remove_style_all(s);
    lv_obj_set_size(s, size, size);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return s;
}

static int row_width(int top, int h, int margin)
{
    int bottom = top + h;
    int dy = abs(top - 120) > abs(bottom - 120) ? abs(top - 120) : abs(bottom - 120);
    return (int)(2.0f * sqrtf((float)(120 * 120 - dy * dy))) - margin;
}

static void build_now(lv_obj_t *p)
{
    s_icon_slot = icon_slot(p, 64);
    lv_obj_align(s_icon_slot, LV_ALIGN_CENTER, -54, -40);

    s_temp = tui_label(p, &kfb_font_clock_52, KFB_COLOR_TEXT, "--°");
    lv_obj_align(s_temp, LV_ALIGN_LEFT_MID, 104, -40);

    s_cond = tui_label(p, &kfb_font_ui_18, KFB_COLOR_TEXT, "");
    lv_obj_set_width(s_cond, 200);
    lv_obj_set_style_text_align(s_cond, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_cond, LV_LABEL_LONG_DOT);
    lv_obj_align(s_cond, LV_ALIGN_CENTER, 0, 4);

    s_sub = tui_label(p, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_align(s_sub, LV_ALIGN_CENTER, 0, 28);

    const char *caps[3] = {L("Nem", "Humidity"), L("Rüzgar", "Wind"), L("Yağış", "Rain")};
    for (int i = 0; i < 3; i++) {
        int x = (i - 1) * 64;
        s_cell_cap[i] = tui_label(p, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, caps[i]);
        lv_obj_align(s_cell_cap[i], LV_ALIGN_CENTER, x, 54);
        s_cell_val[i] = tui_label(p, &kfb_font_ui_14, KFB_COLOR_TEXT, "--");
        lv_obj_align(s_cell_val[i], LV_ALIGN_CENTER, x, 72);
    }
}

static void build_days(lv_obj_t *p)
{
    s_days_empty = tui_label(p, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, L("Tahmin yok", "No forecast"));
    lv_obj_center(s_days_empty);
    for (int i = 0; i < KFB_WX_DAYS; i++) {
        int top = ROW_TOP + i * ROW_H;
        int w = row_width(top, ROW_H, 8);
        if (w > 184) {
            w = 184;
        }
        lv_obj_t *row = lv_obj_create(p);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, w, ROW_H);
        lv_obj_align(row, LV_ALIGN_TOP_MID, 0, top);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

        /* Laid out from the right edge with content-sized labels (re-aligned
         * after every text change): low, high, rain chance, icon; the day name
         * takes what is left (the top row is the narrowest). */
        s_day_lo[i] = tui_label(row, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
        s_day_hi[i] = tui_label(row, &kfb_font_ui_18, KFB_COLOR_TEXT, "");
        s_day_pct[i] = tui_label(row, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
        s_day_icon_slot[i] = icon_slot(row, 24);
        lv_obj_align(s_day_icon_slot[i], LV_ALIGN_RIGHT_MID, -106, 0);
        s_day_name[i] = tui_label(row, &kfb_font_ui_14, i == 0 ? KFB_COLOR_ACCENT : KFB_COLOR_TEXT, "");
        lv_obj_align(s_day_name[i], LV_ALIGN_LEFT_MID, 0, 0);
    }
}

/* ---------------- location picker ---------------- */

/* Called from the picker's own buttons: the picker (their parent) must not
 * be deleted while LVGL is still handling the button's event, or the event
 * code touches freed memory (reboot after choosing a location). */
static void picker_close(void)
{
    if (s_picker) {
        lv_obj_delete_async(s_picker);
        s_picker = s_roller = NULL;
    }
}

static void pick_ok_cb(lv_event_t *e)
{
    (void)e;
    kfb_loc_t loc;
    kfb_city_loc((int)lv_roller_get_selected(s_roller), &loc);
    kfb_weather_set_location(&loc);
    picker_close();
    show_page(PG_NOW);
}

static void pick_ip_cb(lv_event_t *e)
{
    (void)e;
    kfb_weather_request_ip_location();
    picker_close();
    show_page(PG_NOW);
}

static void pick_cancel_cb(lv_event_t *e)
{
    (void)e;
    picker_close();
}

static void picker_open(lv_event_t *e)
{
    (void)e;
    if (s_picker) {
        return;
    }
    s_picker = page_obj(s_scr);
    lv_obj_set_style_bg_color(s_picker, lv_color_hex(KFB_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(s_picker, LV_OPA_COVER, 0);
    lv_obj_add_flag(s_picker, LV_OBJ_FLAG_CLICKABLE);   /* blocks the page below */

    lv_obj_t *title = tui_label(s_picker, &kfb_font_ui_18, KFB_COLOR_TEXT, L("Konum", "Location"));
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

    /* "Erzin\nAdana\n..." */
    size_t cap = 0;
    for (int i = 0; i < kfb_city_count(); i++) {
        cap += strlen(kfb_city_name(i)) + 1;
    }
    char *opts = lv_malloc(cap + 1);
    if (!opts) {
        picker_close();
        return;
    }
    opts[0] = '\0';
    kfb_loc_t cur;
    kfb_weather_location(&cur);
    int sel = 0;
    for (int i = 0; i < kfb_city_count(); i++) {
        if (i) {
            strcat(opts, "\n");
        }
        strcat(opts, kfb_city_name(i));
        if (strcmp(kfb_city_name(i), cur.name) == 0) {
            sel = i;
        }
    }
    s_roller = lv_roller_create(s_picker);
    lv_roller_set_options(s_roller, opts, LV_ROLLER_MODE_NORMAL);
    lv_free(opts);
    lv_roller_set_visible_row_count(s_roller, 3);
    lv_roller_set_selected(s_roller, (uint32_t)sel, LV_ANIM_OFF);
    lv_obj_set_width(s_roller, 170);
    lv_obj_set_style_text_font(s_roller, &kfb_font_ui_18, 0);
    lv_obj_set_style_text_line_space(s_roller, 6, 0);
    lv_obj_set_style_text_color(s_roller, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
    lv_obj_set_style_bg_opa(s_roller, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_roller, 0, 0);
    lv_obj_set_style_bg_color(s_roller, lv_color_hex(0x10262A), LV_PART_SELECTED);
    lv_obj_set_style_bg_opa(s_roller, LV_OPA_COVER, LV_PART_SELECTED);
    lv_obj_set_style_radius(s_roller, 12, LV_PART_SELECTED);
    lv_obj_set_style_text_color(s_roller, lv_color_hex(KFB_COLOR_ACCENT), LV_PART_SELECTED);
    lv_obj_align(s_roller, LV_ALIGN_CENTER, 0, -8);

    lv_obj_t *cancel = tui_round_button(s_picker, 36, 0x1C2A30, LV_SYMBOL_CLOSE, pick_cancel_cb, NULL);
    lv_obj_align(cancel, LV_ALIGN_CENTER, -68, 68);
    lv_obj_t *ip = tui_pill_button(s_picker, 70, 30, L("IP ile", "By IP"), pick_ip_cb, NULL);
    lv_obj_align(ip, LV_ALIGN_CENTER, 0, 68);
    lv_obj_t *ok = tui_round_button(s_picker, 44, KFB_COLOR_ACCENT, LV_SYMBOL_OK, pick_ok_cb, NULL);
    lv_obj_align(ok, LV_ALIGN_CENTER, 68, 68);
}

static void build_more(lv_obj_t *p)
{
    const char *labels[DETAIL_ROWS] = {
        L("Hissedilen", "Feels like"), L("Rüzgar hamlesi", "Wind gusts"), L("Basınç", "Pressure"),
        L("UV endeksi", "UV index"),   L("Gün doğumu", "Sunrise"),        L("Gün batımı", "Sunset"),
    };
    for (int i = 0; i < DETAIL_ROWS; i++) {
        int top = 34 + i * 21;
        int w = row_width(top, 21, 28);
        if (w > 176) {
            w = 176;
        }
        lv_obj_t *row = lv_obj_create(p);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, w, 21);
        lv_obj_align(row, LV_ALIGN_TOP_MID, 0, top);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_t *l = tui_label(row, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, labels[i]);
        lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
        s_det_val[i] = tui_label(row, &kfb_font_ui_14, KFB_COLOR_TEXT, "--");
        lv_obj_align(s_det_val[i], LV_ALIGN_RIGHT_MID, 0, 0);
    }
    s_loc_btn = tui_pill_button(p, 156, 30, "", picker_open, NULL);
    lv_obj_t *lbl = lv_obj_get_child(s_loc_btn, 0);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_width(lbl, 140);
    lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_loc_btn, LV_ALIGN_TOP_MID, 0, 168);
    s_source = tui_label(p, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "Open-Meteo.com");
    lv_obj_align(s_source, LV_ALIGN_TOP_MID, 0, 206);
}

/* ---------------- app ---------------- */

static bool on_gesture(const kfb_gesture_t *g)
{
    if (g->type != KFB_GESTURE_SWIPE || g->edge != KFB_EDGE_NONE) {
        return false;
    }
    if (s_picker) {
        /* The roller scrolls with vertical drags: keep them away from paging. */
        return g->dir == KFB_DIR_UP || g->dir == KFB_DIR_DOWN;
    }
    if (g->dir == KFB_DIR_UP) {
        show_page(s_page + 1);
        return true;
    }
    if (g->dir == KFB_DIR_DOWN) {
        if (s_page == PG_NOW) {
            kfb_weather_request(KFB_WX_REQ_MANUAL);   /* pull to refresh */
        } else {
            show_page(s_page - 1);
        }
        return true;
    }
    return false;
}

static void create(lv_obj_t *scr)
{
    s_scr = scr;
    s_icon = NULL;
    s_loader = NULL;
    for (int i = 0; i < KFB_WX_DAYS; i++) {
        s_day_icon[i] = NULL;
    }
    for (int i = 0; i < PG_COUNT; i++) {
        s_pg[i] = page_obj(scr);
    }
    build_now(s_pg[PG_NOW]);
    build_days(s_pg[PG_DAYS]);
    build_more(s_pg[PG_MORE]);

    /* status line on top of every page */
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
        lv_obj_align(d, LV_ALIGN_RIGHT_MID, -6, (i - 1) * 12);
        s_dot[i] = d;
    }

    show_page(PG_NOW);
    s_gen = UINT32_MAX;
    refresh(NULL);
    s_timer = lv_timer_create(refresh, 500, NULL);
    kfb_weather_request(KFB_WX_REQ_APP_OPEN);
}

static void destroy(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_picker = s_roller = NULL;   /* deleted with the screen */
}

const kfb_app_t kfb_app_weather = {
    .id = "weather",
    .name_tr = "Hava durumu",
    .name_en = "Weather",
    .icon = KFB_ICON_WEATHER,
    .create = create,
    .destroy = destroy,
    .on_gesture = on_gesture,
};
