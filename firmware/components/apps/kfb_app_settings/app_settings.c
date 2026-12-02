/* Settings (product spec 10, 17): a scrolling list of rows.
 *   Parlaklık (slider), Ekran süresi ›, Pil tasarrufu, Şarjda ekran açık, Dil,
 *   Wi-Fi ›, Saat dilimi ›, Saat ve tarih ›, Hakkında ›, Kurulum sihirbazı ›, Fabrika ayarları ›
 * Rows with › open a page over the list; the left-edge swipe (or the
 * button at the bottom) closes it. The setup wizard
 * and Wi-Fi rows open the setup app (by phone, QR code). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "kfb_app_settings.h"
#include "kfb_app_setup.h"
#include "kfb_admin.h"
#include "kfb_battery.h"
#include "kfb_core.h"
#include "kfb_display.h"
#include "kfb_home.h"
#include "kfb_nav.h"
#include "kfb_net.h"
#include "kfb_power.h"
#include "kfb_power_math.h"
#include "kfb_storage.h"
#include "kfb_tz.h"
#include "tui.h"

#define ROW_W  188
#define SUB_BG 0x000000

static lv_obj_t *s_scr, *s_list, *s_page;
static lv_timer_t *s_page_timer;
static lv_obj_t *s_about[10];
static lv_obj_t *s_roll[5];
static int s_reset_step;

static void build_list(void);
static void close_page(void);

/* ---------------- list rows ---------------- */

static lv_obj_t *row(lv_obj_t *parent, int h)
{
    lv_obj_t *r = lv_obj_create(parent);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, ROW_W, h);
    lv_obj_set_style_border_side(r, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(r, 1, 0);
    lv_obj_set_style_border_color(r, lv_color_hex(0x1A2428), 0);
    lv_obj_remove_flag(r, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);   /* drags scroll the list */
    lv_obj_add_flag(r, LV_OBJ_FLAG_EVENT_BUBBLE);
    return r;
}

static lv_obj_t *row_label(lv_obj_t *r, const char *text, uint32_t color)
{
    lv_obj_t *l = tui_label(r, &kfb_font_ui_14, color, text);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 4, 0);
    return l;
}

static void style_switch(lv_obj_t *sw)
{
    lv_obj_set_size(sw, 44, 24);
    lv_obj_set_style_bg_color(sw, lv_color_hex(0x22303A), 0);
    lv_obj_set_style_bg_color(sw, lv_color_hex(KFB_COLOR_ACCENT), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw, lv_color_hex(KFB_COLOR_TEXT), LV_PART_KNOB);
}

static lv_obj_t *switch_row(const char *text, bool on, lv_event_cb_t cb)
{
    lv_obj_t *r = row(s_list, 44);
    row_label(r, text, KFB_COLOR_TEXT);
    lv_obj_t *sw = lv_switch_create(r);
    style_switch(sw);
    if (on) {
        lv_obj_add_state(sw, LV_STATE_CHECKED);
    }
    lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -4, 0);
    lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, NULL);
    return r;
}

static lv_obj_t *link_row(const char *text, const char *value, uint32_t color, lv_event_cb_t cb)
{
    lv_obj_t *r = row(s_list, 44);
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(r, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_style_bg_color(r, lv_color_hex(0x10191C), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, LV_STATE_PRESSED);
    row_label(r, text, color);
    lv_obj_t *v = tui_label(r, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, value ? value : "");
    lv_label_set_text_fmt(v, "%s  " LV_SYMBOL_RIGHT, value ? value : "");
    lv_obj_align(v, LV_ALIGN_RIGHT_MID, -4, 0);
    lv_obj_add_event_cb(r, cb, LV_EVENT_SHORT_CLICKED, NULL);
    return r;
}

/* ---------------- row actions ---------------- */

static void on_bright(lv_event_t *e)
{
    lv_obj_t *sl = lv_event_get_target(e);
    int v = lv_slider_get_value(sl);
    if (lv_event_get_code(e) == LV_EVENT_RELEASED) {
        kfb_quick_set_brightness((uint8_t)v);   /* saves once, on release */
    } else {
        kfb_backlight_set((uint8_t)v);           /* live preview */
    }
}

static void on_saver(lv_event_t *e)
{
    kfb_quick_set_saver(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void on_charge_on(lv_event_t *e)
{
    kfb_power_set_charge_keep_on(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void rebuild_async(void *arg)
{
    (void)arg;
    if (s_list) {
        build_list();
    }
}

static void on_lang(lv_event_t *e)
{
    kfb_lang_t lang = (kfb_lang_t)(intptr_t)lv_event_get_user_data(e);
    if (lang == kfb_i18n_lang()) {
        return;
    }
    kfb_i18n_set_lang(lang);
    kfb_home_refresh();
    lv_async_call(rebuild_async, NULL);   /* the button handling this event is in the list */
}

/* ---------------- pages ---------------- */

static lv_obj_t *page_open(const char *title)
{
    close_page();
    s_page = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_page);
    lv_obj_set_size(s_page, 240, 240);
    lv_obj_set_style_bg_color(s_page, lv_color_hex(SUB_BG), 0);
    lv_obj_set_style_bg_opa(s_page, LV_OPA_COVER, 0);
    lv_obj_add_flag(s_page, LV_OBJ_FLAG_CLICKABLE);   /* blocks the list below */
    lv_obj_remove_flag(s_page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *t = tui_label(s_page, &kfb_font_ui_18, KFB_COLOR_ACCENT, title);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 22);
    return s_page;
}

static void close_page_async(void *arg)
{
    (void)arg;
    close_page();
}

static void close_page(void)
{
    if (s_page_timer) {
        lv_timer_delete(s_page_timer);
        s_page_timer = NULL;
    }
    if (s_page) {
        lv_obj_delete(s_page);
        s_page = NULL;
    }
    memset(s_about, 0, sizeof(s_about));
    memset(s_roll, 0, sizeof(s_roll));
}

static void on_close(lv_event_t *e)
{
    (void)e;
    lv_async_call(close_page_async, NULL);   /* the button is inside the page */
}

static lv_obj_t *bottom_button(const char *text, lv_event_cb_t cb, uint32_t bg)
{
    lv_obj_t *b = tui_pill_button(s_page, 116, 38, text, cb, NULL);
    if (bg) {
        lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
    }
    lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, -20);
    return b;
}

static lv_obj_t *roller(lv_obj_t *parent, const char *opts, int sel, int w)
{
    lv_obj_t *r = lv_roller_create(parent);
    lv_roller_set_options(r, opts, LV_ROLLER_MODE_NORMAL);
    lv_roller_set_selected(r, (uint32_t)sel, LV_ANIM_OFF);
    lv_obj_set_width(r, w);
    lv_obj_set_style_text_font(r, &kfb_font_ui_14, 0);
    lv_obj_set_style_text_color(r, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
    lv_obj_set_style_bg_color(r, lv_color_hex(0x0B1214), 0);
    lv_obj_set_style_border_width(r, 0, 0);
    lv_obj_set_style_text_color(r, lv_color_hex(KFB_COLOR_TEXT), LV_PART_SELECTED);
    lv_obj_set_style_bg_color(r, lv_color_hex(0x1C3A3A), LV_PART_SELECTED);
    lv_obj_set_style_text_line_space(r, 4, 0);
    lv_obj_set_style_pad_ver(r, 2, 0);
    lv_roller_set_visible_row_count(r, 3);   /* after the font: the height depends on it */
    return r;
}

/* -- time zone -- */

static void on_tz_save(lv_event_t *e)
{
    (void)e;
    if (s_roll[0]) {
        kfb_zone_set((int)lv_roller_get_selected(s_roll[0]));
        kfb_home_refresh();
    }
    lv_async_call(close_page_async, NULL);
    lv_async_call(rebuild_async, NULL);
}

static void open_tz(lv_event_t *e)
{
    (void)e;
    page_open(L("Saat dilimi", "Time zone"));
    char opts[160] = "";
    for (int i = 0; i < KFB_TZ_COUNT; i++) {
        const kfb_tz_t *z = kfb_tz_at(i);
        strlcat(opts, tui_tr() ? z->name_tr : z->name_en, sizeof(opts));
        if (i + 1 < KFB_TZ_COUNT) {
            strlcat(opts, "\n", sizeof(opts));
        }
    }
    s_roll[0] = roller(s_page, opts, kfb_zone_get(), 150);
    lv_obj_align(s_roll[0], LV_ALIGN_CENTER, 0, -8);
    bottom_button(L("Kaydet", "Save"), on_tz_save, KFB_COLOR_ACCENT);
}

/* -- screen timeout -- */

static const char *timeout_name(uint32_t sec, char *buf, size_t cap)
{
    if (sec == 0) {
        snprintf(buf, cap, "%s", L("Hiç", "Never"));
    } else if (sec < 60) {
        snprintf(buf, cap, tui_tr() ? "%lu sn" : "%lu s", (unsigned long)sec);
    } else {
        snprintf(buf, cap, tui_tr() ? "%lu dk" : "%lu min", (unsigned long)(sec / 60));
    }
    return buf;
}

static void on_timeout_save(lv_event_t *e)
{
    (void)e;
    if (s_roll[0]) {
        kfb_power_set_screen_timeout(kfb_screen_timeouts_s[lv_roller_get_selected(s_roll[0])]);
    }
    lv_async_call(close_page_async, NULL);
    lv_async_call(rebuild_async, NULL);
}

static void open_timeout(lv_event_t *e)
{
    (void)e;
    page_open(L("Ekran süresi", "Screen off after"));
    char opts[96] = "", b[16];
    for (int i = 0; i < KFB_SCREEN_TIMEOUT_COUNT; i++) {
        strlcat(opts, timeout_name(kfb_screen_timeouts_s[i], b, sizeof(b)), sizeof(opts));
        if (i + 1 < KFB_SCREEN_TIMEOUT_COUNT) {
            strlcat(opts, "\n", sizeof(opts));
        }
    }
    int sel = kfb_screen_timeout_index(kfb_power_screen_timeout());
    s_roll[0] = roller(s_page, opts, sel < 0 ? 1 : sel, 110);
    lv_obj_align(s_roll[0], LV_ALIGN_CENTER, 0, -14);
    lv_obj_t *note = tui_label(s_page, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED,
                               L("\"Hiç\": pilde 5 dk", "\"Never\": 5 min on battery"));
    lv_obj_align(note, LV_ALIGN_CENTER, 0, 40);
    bottom_button(L("Kaydet", "Save"), on_timeout_save, KFB_COLOR_ACCENT);
}

/* -- date and time -- */

static void on_time_save(lv_event_t *e)
{
    (void)e;
    struct tm t = {0};
    t.tm_mday = (int)lv_roller_get_selected(s_roll[0]) + 1;
    t.tm_mon = (int)lv_roller_get_selected(s_roll[1]);
    t.tm_year = 2025 + (int)lv_roller_get_selected(s_roll[2]) - 1900;
    t.tm_hour = (int)lv_roller_get_selected(s_roll[3]);
    t.tm_min = (int)lv_roller_get_selected(s_roll[4]);
    t.tm_isdst = -1;
    int dim = kfb_days_in_month(t.tm_year + 1900, t.tm_mon + 1);
    if (t.tm_mday > dim) {
        t.tm_mday = dim;
    }
    time_t v = mktime(&t);
    if (v > 0) {
        struct timeval tv = {.tv_sec = v};
        settimeofday(&tv, NULL);
        kfb_home_refresh();
    }
    lv_async_call(close_page_async, NULL);
}

static void numbers(char *out, size_t cap, int from, int to, bool pad)
{
    out[0] = '\0';
    for (int i = from; i <= to; i++) {
        char b[8];
        snprintf(b, sizeof(b), pad ? "%02d%s" : "%d%s", i, i < to ? "\n" : "");
        strlcat(out, b, cap);
    }
}

static void open_time(lv_event_t *e)
{
    (void)e;
    page_open(L("Saat ve tarih", "Date and time"));
    struct tm now;
    if (!tui_now(&now)) {
        memset(&now, 0, sizeof(now));
        now.tm_year = 2026 - 1900;
        now.tm_mday = 1;
    }
    static const char *mon_tr = "Oca\nŞub\nMar\nNis\nMay\nHaz\nTem\nAğu\nEyl\nEki\nKas\nAra";
    static const char *mon_en = "Jan\nFeb\nMar\nApr\nMay\nJun\nJul\nAug\nSep\nOct\nNov\nDec";
    char opts[200];
    lv_obj_t *r1 = lv_obj_create(s_page);
    lv_obj_remove_style_all(r1);
    lv_obj_set_size(r1, 200, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(r1, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r1, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(r1, 4, 0);
    lv_obj_align(r1, LV_ALIGN_TOP_MID, 0, 48);
    numbers(opts, sizeof(opts), 1, 31, false);
    s_roll[0] = roller(r1, opts, now.tm_mday - 1, 48);
    s_roll[1] = roller(r1, tui_tr() ? mon_tr : mon_en, now.tm_mon, 56);
    numbers(opts, sizeof(opts), 2025, 2040, false);
    int y = now.tm_year + 1900 - 2025;
    s_roll[2] = roller(r1, opts, y < 0 ? 0 : y > 15 ? 15 : y, 64);

    lv_obj_t *r2 = lv_obj_create(s_page);
    lv_obj_remove_style_all(r2);
    lv_obj_set_size(r2, 140, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(r2, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r2, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(r2, 4, 0);
    lv_obj_align(r2, LV_ALIGN_TOP_MID, 0, 112);
    numbers(opts, sizeof(opts), 0, 23, true);
    s_roll[3] = roller(r2, opts, now.tm_hour, 52);
    tui_label(r2, &kfb_font_ui_18, KFB_COLOR_TEXT, ":");
    numbers(opts, sizeof(opts), 0, 59, true);
    s_roll[4] = roller(r2, opts, now.tm_min, 52);

    bottom_button(L("Kaydet", "Save"), on_time_save, KFB_COLOR_ACCENT);
}

/* -- about -- */

static void about_update(lv_timer_t *t)
{
    (void)t;
    if (!s_about[0]) {
        return;
    }
    char b[64];
    kfb_power_status_t p;
    kfb_power_get(&p);
    kfb_net_link_t link;
    bool ip = kfb_net_link_info(&link) == ESP_OK && link.connected;
    int64_t up = esp_timer_get_time() / 1000000;

    if (p.charge.battery) {
        if (tui_tr()) {
            snprintf(b, sizeof(b), "Pil: %.2f V · %%%d", (double)p.charge.mv / 1000.0, p.percent);
        } else {
            snprintf(b, sizeof(b), "Battery: %.2f V · %d%%", (double)p.charge.mv / 1000.0, p.percent);
        }
    } else {
        snprintf(b, sizeof(b), "%s", L("Pil: okunamadı", "Battery: no reading"));
    }
    lv_label_set_text(s_about[4], b);
    snprintf(b, sizeof(b), "USB: %s%s", p.charge.usb ? L("var", "yes") : L("yok", "no"),
             p.charge.full ? L(" · dolu", " · full") : p.charge.charging ? L(" · şarj", " · charging") : "");
    lv_label_set_text(s_about[5], b);
    snprintf(b, sizeof(b), "IP: %s", ip ? link.ip : L("Wi-Fi kapalı", "Wi-Fi off"));
    lv_label_set_text(s_about[6], b);
    snprintf(b, sizeof(b), "%s: %u / %u KB", L("Bellek", "Memory"),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
    lv_label_set_text(s_about[7], b);
    snprintf(b, sizeof(b), "%s: %lld:%02lld:%02lld", L("Çalışma", "Uptime"), (long long)(up / 3600),
             (long long)(up / 60 % 60), (long long)(up % 60));
    lv_label_set_text(s_about[8], b);
}

static void open_about(lv_event_t *e)
{
    (void)e;
    page_open(L("Hakkında", "About"));
    lv_obj_t *c = lv_obj_create(s_page);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, 190, 150);
    lv_obj_align(c, LV_ALIGN_TOP_MID, 0, 50);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(c, 1, 0);
    lv_obj_set_scroll_dir(c, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(c, LV_SCROLLBAR_MODE_OFF);

    char b[64];
    const esp_app_desc_t *app = esp_app_get_description();
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    s_about[0] = tui_label(c, &kfb_font_ui_14, KFB_COLOR_TEXT, "Kanguru Fridge Buddy");
    snprintf(b, sizeof(b), "%s %s", L("Sürüm", "Version"), app->version);
    s_about[1] = tui_label(c, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, b);
    snprintf(b, sizeof(b), "%s", kfb_serial());
    s_about[2] = tui_label(c, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, b);
    snprintf(b, sizeof(b), "MAC %02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    s_about[3] = tui_label(c, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, b);
    for (int i = 4; i <= 8; i++) {
        s_about[i] = tui_label(c, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    }
    s_about[9] = NULL;
    about_update(NULL);
    s_page_timer = lv_timer_create(about_update, 1000, NULL);
}

/* -- factory reset: two confirmations -- */

static void do_reset_async(void *arg)
{
    (void)arg;
    kfb_factory_reset();
    esp_restart();
}

static void on_reset(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *msg = (lv_obj_t *)lv_event_get_user_data(e);
    s_reset_step++;
    if (s_reset_step == 1) {
        lv_label_set_text(msg, L("Emin misin? Bu işlem geri alınamaz.", "Are you sure? This cannot be undone."));
        tui_button_set_text(btn, L("Evet, sıfırla", "Yes, reset"));
    } else {
        lv_label_set_text(msg, L("Sıfırlanıyor…", "Resetting…"));
        lv_obj_add_state(btn, LV_STATE_DISABLED);
        lv_refr_now(NULL);
        lv_async_call(do_reset_async, NULL);
    }
}

static void open_reset(lv_event_t *e)
{
    (void)e;
    s_reset_step = 0;
    page_open(L("Fabrika ayarları", "Factory reset"));
    lv_obj_t *msg = tui_label(s_page, &kfb_font_ui_14, KFB_COLOR_TEXT, "");
    lv_obj_set_width(msg, 184);
    lv_label_set_long_mode(msg, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(msg, L("Ayarlar, Wi-Fi ve kayıtlı veriler silinir. Seri numarası korunur.\n"
                             "Önce yedek almayı unutma.",
                             "Settings, Wi-Fi and saved data are erased. The serial number is kept.\n"
                             "Make a backup first."));
    lv_obj_set_width(msg, 176);
    lv_obj_align(msg, LV_ALIGN_TOP_MID, 0, 54);
    lv_obj_t *b = tui_pill_button(s_page, 136, 38, L("Sıfırla", "Reset"), NULL, NULL);
    lv_obj_set_style_bg_color(b, lv_color_hex(KFB_COLOR_CRITICAL), 0);
    lv_obj_add_event_cb(b, on_reset, LV_EVENT_CLICKED, msg);
    lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, -46);
    lv_obj_t *cancel = tui_pill_button(s_page, 100, 30, L("Vazgeç", "Cancel"), on_close, NULL);
    lv_obj_align(cancel, LV_ALIGN_BOTTOM_MID, 0, -10);
}

/* -- Wi-Fi and the setup wizard live in the setup app -- */

static void setup_async(void *arg)
{
    kfb_setup_start(arg != NULL);
}

static void open_wifi(lv_event_t *e)
{
    (void)e;
    lv_async_call(setup_async, (void *)1);   /* this screen is replaced */
}

static void admin_async(void *arg)
{
    (void)arg;
    kfb_nav_open("admin");
}

static void open_admin(lv_event_t *e)
{
    (void)e;
    lv_async_call(admin_async, NULL);
}

static void open_setup(lv_event_t *e)
{
    (void)e;
    lv_async_call(setup_async, NULL);
}

/* ---------------- list ---------------- */

static void build_list(void)
{
    lv_obj_clean(s_list);

    lv_obj_t *t = tui_label(s_list, &kfb_font_ui_18, KFB_COLOR_ACCENT, L("Ayarlar", "Settings"));
    lv_obj_set_style_margin_bottom(t, 6, 0);

    /* brightness */
    lv_obj_t *r = row(s_list, 56);
    lv_obj_t *l = row_label(r, L("Parlaklık", "Brightness"), KFB_COLOR_TEXT);
    lv_obj_align(l, LV_ALIGN_TOP_LEFT, 4, 4);
    lv_obj_t *sl = lv_slider_create(r);
    lv_obj_set_size(sl, ROW_W - 28, 8);
    lv_slider_set_range(sl, 5, 100);
    lv_slider_set_value(sl, kfb_quick_brightness(), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(sl, lv_color_hex(0x22303A), 0);
    lv_obj_set_style_bg_color(sl, lv_color_hex(KFB_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sl, lv_color_hex(KFB_COLOR_TEXT), LV_PART_KNOB);
    lv_obj_set_ext_click_area(sl, 10);
    lv_obj_align(sl, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_add_event_cb(sl, on_bright, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(sl, on_bright, LV_EVENT_RELEASED, NULL);

    char tb[16];
    link_row(L("Ekran süresi", "Screen off"), timeout_name(kfb_power_screen_timeout(), tb, sizeof(tb)),
             KFB_COLOR_TEXT, open_timeout);
    switch_row(L("Pil tasarrufu", "Power saver"), kfb_quick_saver(), on_saver);
    switch_row(L("Şarjda ekran açık", "Screen on charging"), kfb_power_charge_keep_on(), on_charge_on);

    /* language */
    r = row(s_list, 44);
    row_label(r, L("Dil", "Language"), KFB_COLOR_TEXT);
    static const struct {
        const char *name;
        kfb_lang_t lang;
    } langs[] = {{"TR", KFB_LANG_TR}, {"EN", KFB_LANG_EN}};
    for (int i = 0; i < 2; i++) {
        lv_obj_t *b = tui_pill_button(r, 46, 28, langs[i].name, on_lang, (void *)(intptr_t)langs[i].lang);
        bool sel = kfb_i18n_lang() == langs[i].lang;
        lv_obj_set_style_bg_color(b, lv_color_hex(sel ? KFB_COLOR_ACCENT : 0x1C2A30), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(b, 0), lv_color_hex(sel ? KFB_COLOR_BG : KFB_COLOR_TEXT), 0);
        lv_obj_align(b, LV_ALIGN_RIGHT_MID, i == 0 ? -56 : -4, 0);
    }

    char ssid[33] = "";
    if (kfb_net_get_ssid(ssid, sizeof(ssid)) != ESP_OK || !ssid[0]) {
        snprintf(ssid, sizeof(ssid), "%s", L("Yok", "None"));
    } else if (strlen(ssid) > 12) {
        int k = 10;
        while (k > 0 && (ssid[k] & 0xC0) == 0x80) {
            k--;   /* do not cut a UTF-8 character in half */
        }
        strcpy(ssid + k, "…");
    }
    link_row("Wi-Fi", ssid, KFB_COLOR_TEXT, open_wifi);
    const kfb_tz_t *z = kfb_tz_at(kfb_zone_get());
    link_row(L("Saat dilimi", "Time zone"), tui_tr() ? z->name_tr : z->name_en, KFB_COLOR_TEXT, open_tz);
    link_row(L("Saat ve tarih", "Date and time"), NULL, KFB_COLOR_TEXT, open_time);
    link_row(L("Hakkında", "About"), NULL, KFB_COLOR_TEXT, open_about);
    kfb_admin_info_t ai;
    kfb_admin_get(&ai);
    link_row(L("Yönetim paneli", "Admin panel"), ai.state == KFB_ADMIN_ON ? L("Açık", "On") : NULL, KFB_COLOR_TEXT,
             open_admin);
    link_row(L("Kurulum sihirbazı", "Setup wizard"), NULL, KFB_COLOR_TEXT, open_setup);
    link_row(L("Fabrika ayarları", "Factory reset"), NULL, KFB_COLOR_CRITICAL, open_reset);

    /* room to scroll the last row into the wide part of the circle */
    lv_obj_t *pad = lv_obj_create(s_list);
    lv_obj_remove_style_all(pad);
    lv_obj_set_size(pad, 10, 50);
}

static bool on_gesture(const kfb_gesture_t *g)
{
    if (s_page && g->type == KFB_GESTURE_SWIPE && g->edge == KFB_EDGE_LEFT && g->dir == KFB_DIR_RIGHT) {
        close_page();   /* back closes the page first */
        return true;
    }
    if (s_page && g->type == KFB_GESTURE_SWIPE && g->edge == KFB_EDGE_NONE) {
        return true;    /* rollers use vertical drags */
    }
    return false;
}

static void create(lv_obj_t *scr)
{
    s_scr = scr;
    s_page = NULL;
    s_page_timer = NULL;
    s_list = lv_obj_create(scr);
    lv_obj_remove_style_all(s_list);
    lv_obj_set_size(s_list, ROW_W + 8, 240);
    lv_obj_align(s_list, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_pad_top(s_list, 22, 0);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
    build_list();
}

static void destroy(void)
{
    if (s_page_timer) {
        lv_timer_delete(s_page_timer);
        s_page_timer = NULL;
    }
    s_page = NULL;
    s_list = NULL;
    memset(s_about, 0, sizeof(s_about));
    memset(s_roll, 0, sizeof(s_roll));
}

const kfb_app_t kfb_app_settings = {
    .id = "settings",
    .name_tr = "Ayarlar",
    .name_en = "Settings",
    .icon = KFB_ICON_SETTINGS,
    .create = create,
    .destroy = destroy,
    .on_gesture = on_gesture,
};
