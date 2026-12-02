/* Setup wizard (product spec 10): language, Wi-Fi by phone, time zone,
 * date/time (only without internet time), done. Every step can be skipped;
 * the wizard comes back on the next boot until it is finished or skipped.
 * Settings > Wi-Fi opens the Wi-Fi step on its own. */
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include "kfb_app_setup.h"
#include "kfb_home.h"
#include "kfb_kanguru.h"
#include "kfb_nav.h"
#include "kfb_net.h"
#include "kfb_prov.h"
#include "kfb_storage.h"
#include "kfb_tz.h"
#include "tui.h"

#define CFG_NS   "kfb_cfg"
#define KEY_DONE "setup"

enum { ST_LANG = 0, ST_WIFI, ST_PROV, ST_TZ, ST_TIME, ST_DONE };

static lv_obj_t *s_scr, *s_page;
static lv_timer_t *s_timer;
static int s_step;
static bool s_wifi_only;
static uint32_t s_gen = UINT32_MAX;
static uint32_t s_ok_at;
static lv_obj_t *s_roll[5];
/* prov page widgets */
static lv_obj_t *s_p_title, *s_p_text, *s_p_qr, *s_p_loader;
static kfb_prov_state_t s_p_shown = (kfb_prov_state_t)-1;

static void go(int step);

bool kfb_setup_needed(void)
{
    uint32_t v = 0;
    return kfb_nvs_get_u32(CFG_NS, KEY_DONE, &v) != ESP_OK || v == 0;
}

void kfb_setup_start(bool wifi_only)
{
    s_wifi_only = wifi_only;
    kfb_nav_open("setup");
}

static void finish_async(void *arg);
static void back_async(void *arg)
{
    (void)arg;
    kfb_nav_back();
}

static void finish(void)
{
    kfb_nvs_set_u32(CFG_NS, KEY_DONE, 1);
    kfb_home_refresh();
    kfb_nav_home();
}

static void finish_async(void *arg)
{
    (void)arg;
    finish();
}

/* ---------------- helpers ---------------- */

static lv_obj_t *page(const char *title)
{
    if (s_page) {
        lv_obj_delete(s_page);
    }
    s_p_title = s_p_text = s_p_qr = s_p_loader = NULL;
    memset(s_roll, 0, sizeof(s_roll));
    s_page = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_page);
    lv_obj_set_size(s_page, 240, 240);
    lv_obj_remove_flag(s_page, LV_OBJ_FLAG_SCROLLABLE);
    if (title) {
        lv_obj_t *t = tui_label(s_page, &kfb_font_ui_18, KFB_COLOR_ACCENT, title);
        lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 26);
    }
    return s_page;
}

static lv_obj_t *text(lv_obj_t *parent, const char *t, uint32_t color, int w)
{
    lv_obj_t *l = tui_label(parent, &kfb_font_ui_14, color, t);
    lv_obj_set_width(l, w);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    return l;
}

static void go_async(void *arg)
{
    go((int)(intptr_t)arg);
}

/* Buttons are inside the page that the next step deletes: switch after the event. */
static void on_go(lv_event_t *e)
{
    lv_async_call(go_async, lv_event_get_user_data(e));
}

static lv_obj_t *button(const char *t, int step, int w, uint32_t bg)
{
    lv_obj_t *b = tui_pill_button(s_page, w, 38, t, on_go, (void *)(intptr_t)step);
    if (bg) {
        lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(b, 0), lv_color_hex(KFB_COLOR_BG), 0);
    }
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
    lv_roller_set_visible_row_count(r, 3);
    return r;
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

/* ---------------- steps ---------------- */

static void on_lang(lv_event_t *e)
{
    kfb_i18n_set_lang((kfb_lang_t)(intptr_t)lv_event_get_user_data(e));
    kfb_home_refresh();
    lv_async_call(go_async, (void *)(intptr_t)ST_WIFI);
}

static void on_skip_all(lv_event_t *e)
{
    (void)e;
    lv_async_call(finish_async, NULL);
}

static void step_lang(void)
{
    page(NULL);
    lv_obj_t *kg = kfb_kanguru_loader_create(s_page, 56);
    lv_obj_align(kg, LV_ALIGN_TOP_MID, 0, 22);
    lv_obj_t *t = tui_label(s_page, &kfb_font_ui_18, KFB_COLOR_ACCENT, "Merhaba! · Hello!");
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 84);
    lv_obj_t *tr = tui_pill_button(s_page, 150, 40, "Türkçe", on_lang, (void *)(intptr_t)KFB_LANG_TR);
    lv_obj_align(tr, LV_ALIGN_TOP_MID, 0, 116);
    lv_obj_t *en = tui_pill_button(s_page, 150, 40, "English", on_lang, (void *)(intptr_t)KFB_LANG_EN);
    lv_obj_align(en, LV_ALIGN_TOP_MID, 0, 162);
    lv_obj_t *skip = tui_label(s_page, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "Atla · Skip");
    lv_obj_add_flag(skip, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(skip, 10);
    lv_obj_add_event_cb(skip, on_skip_all, LV_EVENT_CLICKED, NULL);
    lv_obj_align(skip, LV_ALIGN_BOTTOM_MID, 0, -20);
}

static void step_wifi(void)
{
    page("Wi-Fi");
    char ssid[33] = "";
    bool has = kfb_net_get_ssid(ssid, sizeof(ssid)) == ESP_OK && ssid[0];
    char msg[160];
    if (has) {
        snprintf(msg, sizeof(msg), L("Kayıtlı ağ: %s\nDeğiştirmek için telefonla kurulum yapabilirsin.",
                                     "Saved network: %s\nYou can change it with your phone."), ssid);
    } else {
        snprintf(msg, sizeof(msg), "%s",
                 L("Hava durumu, haberler ve saat için internet gerekir. Wi-Fi'yi telefonunla kuralım.",
                   "Weather, news and the clock need the internet. Let's set up Wi-Fi with your phone."));
    }
    lv_obj_t *m = text(s_page, msg, KFB_COLOR_TEXT, 184);
    lv_obj_align(m, LV_ALIGN_TOP_MID, 0, 58);
    lv_obj_t *b = button(has ? L("Değiştir", "Change") : L("Telefonla kur", "Set up by phone"), ST_PROV, 160,
                         KFB_COLOR_ACCENT);
    lv_obj_align(b, LV_ALIGN_TOP_MID, 0, 144);
    int next = s_wifi_only ? ST_DONE : ST_TZ;
    lv_obj_t *skip = button(has ? L("Devam", "Continue") : L("Şimdilik atla", "Skip for now"), next, 130, 0);
    lv_obj_align(skip, LV_ALIGN_TOP_MID, 0, 190);
}

static void prov_show(const kfb_prov_info_t *p)
{
    if (p->state == s_p_shown && p->state != KFB_PROV_FAILED) {
        return;
    }
    s_p_shown = p->state;
    if (s_p_qr) {
        lv_obj_delete(s_p_qr);
        s_p_qr = NULL;
    }
    bool busy = p->state == KFB_PROV_STARTING || p->state == KFB_PROV_TESTING;
    if (busy && !s_p_loader) {
        s_p_loader = kfb_kanguru_loader_create(s_page, 64);
        lv_obj_align(s_p_loader, LV_ALIGN_CENTER, 0, -6);
    } else if (!busy && s_p_loader) {
        lv_obj_delete(s_p_loader);
        s_p_loader = NULL;
    }
    char b[160];
    const char *title = "";
    b[0] = '\0';
    switch (p->state) {
    case KFB_PROV_STARTING:
        title = L("Hazırlanıyor", "Getting ready");
        snprintf(b, sizeof(b), "%s", L("Ağlar taranıyor…", "Looking for networks…"));
        break;
    case KFB_PROV_WAITING: {
        title = L("1. Ağa katıl", "1. Join");
        char qr[80];
        kfb_prov_wifi_qr(p, qr, sizeof(qr));
        s_p_qr = tui_qr(s_page, qr, 112);
        snprintf(b, sizeof(b), "%s\n%s: %s", p->ap_ssid, L("Şifre", "Password"), p->ap_pass);
        break;
    }
    case KFB_PROV_PHONE:
        title = L("2. Sayfayı aç", "2. Open the page");
        s_p_qr = tui_qr(s_page, KFB_PROV_URL, 100);
        snprintf(b, sizeof(b), "%s\n192.168.4.1", L("Açılmazsa tarayıcıda:", "If it does not open:"));
        break;
    case KFB_PROV_FAILED:
        title = L("Bağlanamadı", "Failed");
        snprintf(b, sizeof(b), "%s\n\n%s", L("Şifreyi kontrol edip telefondaki sayfadan tekrar dene.",
                                              "Check the password and try again on the phone."),
                 kfb_net_reason_str(p->reason));
        break;
    case KFB_PROV_TESTING:
        title = L("Bağlanılıyor", "Connecting");
        snprintf(b, sizeof(b), "%s", p->ssid);
        break;
    case KFB_PROV_OK:
        title = L("Bağlandı!", "Connected!");
        snprintf(b, sizeof(b), "%s\n%s", p->ssid,
                 kfb_net_sync_state() == KFB_SYNC_OK ? L("Saat ayarlandı", "Clock set") : "");
        s_ok_at = lv_tick_get();
        break;
    case KFB_PROV_ERROR:
        title = L("Olmadı", "Did not work");
        snprintf(b, sizeof(b), "%s", L("Kurulum ağı açılamadı. Geri gidip tekrar dene.",
                                       "Could not open the setup network. Go back and try again."));
        break;
    default:
        break;
    }
    lv_label_set_text(s_p_title, title);
    lv_obj_set_style_text_color(s_p_title, lv_color_hex(p->state == KFB_PROV_OK ? KFB_COLOR_OK
                                                         : p->state == KFB_PROV_FAILED ? KFB_COLOR_WARN
                                                                                       : KFB_COLOR_ACCENT), 0);
    lv_label_set_text(s_p_text, b);
    if (s_p_qr) {
        lv_obj_align(s_p_qr, LV_ALIGN_TOP_MID, 0, 50);
        lv_obj_update_layout(s_p_qr);
        lv_obj_align(s_p_text, LV_ALIGN_TOP_MID, 0, 50 + lv_obj_get_height(s_p_qr) + 4);
    } else {
        lv_obj_align(s_p_text, LV_ALIGN_TOP_MID, 0, busy ? 160 : 80);
    }
}

static void step_prov(void)
{
    page(NULL);
    s_p_title = tui_label(s_page, &kfb_font_ui_18, KFB_COLOR_ACCENT, "");
    lv_obj_align(s_p_title, LV_ALIGN_TOP_MID, 0, 24);
    lv_obj_set_style_text_align(s_p_title, LV_TEXT_ALIGN_CENTER, 0);
    s_p_text = text(s_page, "", KFB_COLOR_TEXT, 170);
    s_p_shown = (kfb_prov_state_t)-1;
    lv_obj_t *skip = button(L("Atla", "Skip"), s_wifi_only ? ST_DONE : ST_TZ, 90, 0);
    lv_obj_set_height(skip, 30);
    lv_obj_align(skip, LV_ALIGN_BOTTOM_MID, 0, -10);
    kfb_prov_start();
    s_gen = UINT32_MAX;
}

static void on_tz_next(lv_event_t *e)
{
    (void)e;
    if (s_roll[0]) {
        kfb_zone_set((int)lv_roller_get_selected(s_roll[0]));
        kfb_home_refresh();
    }
    lv_async_call(go_async, (void *)(intptr_t)(kfb_time_valid() && kfb_net_sync_state() == KFB_SYNC_OK ? ST_DONE
                                                                                                      : ST_TIME));
}

static void step_tz(void)
{
    page(L("Saat dilimi", "Time zone"));
    char opts[160] = "";
    for (int i = 0; i < KFB_TZ_COUNT; i++) {
        const kfb_tz_t *z = kfb_tz_at(i);
        strlcat(opts, tui_tr() ? z->name_tr : z->name_en, sizeof(opts));
        if (i + 1 < KFB_TZ_COUNT) {
            strlcat(opts, "\n", sizeof(opts));
        }
    }
    s_roll[0] = roller(s_page, opts, kfb_zone_get(), 150);
    lv_obj_align(s_roll[0], LV_ALIGN_TOP_MID, 0, 62);
    lv_obj_t *b = tui_pill_button(s_page, 130, 38, L("Devam", "Continue"), on_tz_next, NULL);
    lv_obj_set_style_bg_color(b, lv_color_hex(KFB_COLOR_ACCENT), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(b, 0), lv_color_hex(KFB_COLOR_BG), 0);
    lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, -40);
}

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
    lv_async_call(go_async, (void *)(intptr_t)ST_DONE);
}

static void step_time(void)
{
    page(L("Saat ve tarih", "Date and time"));
    struct tm now;
    if (!tui_now(&now)) {
        memset(&now, 0, sizeof(now));
        now.tm_year = 2026 - 1900;
        now.tm_mday = 1;
    }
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
    s_roll[1] = roller(r1, tui_tr() ? "Oca\nŞub\nMar\nNis\nMay\nHaz\nTem\nAğu\nEyl\nEki\nKas\nAra"
                                    : "Jan\nFeb\nMar\nApr\nMay\nJun\nJul\nAug\nSep\nOct\nNov\nDec",
                       now.tm_mon, 56);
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
    lv_obj_t *b = tui_pill_button(s_page, 116, 38, L("Kaydet", "Save"), on_time_save, NULL);
    lv_obj_set_style_bg_color(b, lv_color_hex(KFB_COLOR_ACCENT), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(b, 0), lv_color_hex(KFB_COLOR_BG), 0);
    lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, -20);
}

static void on_finish(lv_event_t *e)
{
    (void)e;
    lv_async_call(finish_async, NULL);
}

static void step_done(void)
{
    kfb_prov_stop();
    if (s_wifi_only) {
        lv_async_call(back_async, NULL);
        return;
    }
    page(NULL);
    lv_obj_t *kg = kfb_kanguru_loader_create(s_page, 56);
    lv_obj_align(kg, LV_ALIGN_TOP_MID, 0, 24);
    lv_obj_t *t = tui_label(s_page, &kfb_font_ui_18, KFB_COLOR_ACCENT, L("Hazırız!", "All set!"));
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 86);
    lv_obj_t *m = text(s_page, L("Her şeyi sonra Ayarlar'dan değiştirebilirsin.",
                                 "You can change everything later in Settings."), KFB_COLOR_TEXT_MUTED, 180);
    lv_obj_align(m, LV_ALIGN_TOP_MID, 0, 114);
    lv_obj_t *b = tui_pill_button(s_page, 130, 40, L("Başla", "Start"), on_finish, NULL);
    lv_obj_set_style_bg_color(b, lv_color_hex(KFB_COLOR_ACCENT), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(b, 0), lv_color_hex(KFB_COLOR_BG), 0);
    lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, -22);
}

static void go(int step)
{
    if (!s_scr) {
        return;   /* the app was closed meanwhile */
    }
    if (s_step == ST_PROV && step != ST_PROV) {
        kfb_prov_stop();
    }
    s_step = step;
    switch (step) {
    case ST_LANG: step_lang(); break;
    case ST_WIFI: step_wifi(); break;
    case ST_PROV: step_prov(); break;
    case ST_TZ:   step_tz(); break;
    case ST_TIME: step_time(); break;
    default:      step_done(); break;
    }
}

static void tick(lv_timer_t *t)
{
    (void)t;
    if (s_step != ST_PROV || !s_p_text) {
        return;
    }
    kfb_prov_info_t p;
    kfb_prov_get(&p);
    if (p.generation != s_gen) {
        s_gen = p.generation;
        prov_show(&p);
    }
    if (p.state == KFB_PROV_OK && lv_tick_elaps(s_ok_at) > 2500) {
        go(s_wifi_only ? ST_DONE : ST_TZ);   /* timer callback: no event in flight */
    }
}

static void create(lv_obj_t *scr)
{
    s_scr = scr;
    s_page = NULL;
    s_step = -1;
    go(s_wifi_only ? ST_WIFI : ST_LANG);
    s_timer = lv_timer_create(tick, 300, NULL);
}

static void destroy(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    kfb_prov_stop();
    s_scr = s_page = NULL;
    s_p_title = s_p_text = s_p_qr = s_p_loader = NULL;
    s_wifi_only = false;
}

const kfb_app_t kfb_app_setup = {
    .id = "setup",
    .name_tr = "Kurulum",
    .name_en = "Setup",
    .icon = KFB_ICON_SETTINGS,
    .flags = KFB_APP_HIDDEN | KFB_APP_KEEP_AWAKE,
    .create = create,
    .destroy = destroy,
};
