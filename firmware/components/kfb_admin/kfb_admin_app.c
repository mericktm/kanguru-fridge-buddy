/* Device screen for the admin panel (Settings > Admin panel):
 *   off      -> "Turn on" (manual, spec 14.1)
 *   starting -> Kanguru waiting
 *   on       -> address, IP, time left; "QR code" shows the address as a QR
 *               (two steps, spec 14.3); "Turn off"
 *   failed   -> no Wi-Fi: retry */
#include <stdio.h>
#include <string.h>
#include "kfb_admin.h"
#include "kfb_kanguru.h"
#include "kfb_nav.h"
#include "tui.h"

static lv_obj_t *s_scr, *s_page;
static lv_timer_t *s_timer;
static int s_shown = -1;
static bool s_qr;
static lv_obj_t *s_left, *s_title;

static void build(void);
static void update_left(const kfb_admin_info_t *a);

static void rebuild_async(void *arg)
{
    (void)arg;
    if (s_scr) {
        build();
    }
}

static void on_start(lv_event_t *e)
{
    (void)e;
    kfb_admin_start();
    lv_async_call(rebuild_async, NULL);
}

static void on_stop(lv_event_t *e)
{
    (void)e;
    s_qr = false;
    kfb_admin_stop();
}

static void on_qr(lv_event_t *e)
{
    (void)e;
    s_qr = !s_qr;
    lv_async_call(rebuild_async, NULL);
}

static lv_obj_t *pill(const char *t, lv_event_cb_t cb, bool accent, int w)
{
    lv_obj_t *b = tui_pill_button(s_page, w, 38, t, cb, NULL);
    if (accent) {
        lv_obj_set_style_bg_color(b, lv_color_hex(KFB_COLOR_ACCENT), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(b, 0), lv_color_hex(KFB_COLOR_BG), 0);
    }
    return b;
}

static lv_obj_t *centered(const char *t, uint32_t color, const lv_font_t *f, int y)
{
    lv_obj_t *l = tui_label(s_page, f, color, t);
    lv_obj_set_width(l, 190);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    return l;
}

static void build(void)
{
    kfb_admin_info_t a;
    kfb_admin_get(&a);
    if (s_page) {
        lv_obj_delete(s_page);
    }
    s_left = NULL;
    s_page = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_page);
    lv_obj_set_size(s_page, 240, 240);
    lv_obj_remove_flag(s_page, LV_OBJ_FLAG_SCROLLABLE);
    s_shown = (int)a.state * 2 + (s_qr ? 1 : 0);
    s_title = tui_label(s_page, &kfb_font_ui_18, KFB_COLOR_ACCENT, L("Yönetim paneli", "Admin panel"));
    lv_obj_align(s_title, LV_ALIGN_TOP_MID, 0, 24);

    switch (a.state) {
    case KFB_ADMIN_OFF: {
        centered(L("Bilgisayar veya telefondan ayarlar, yedekleme ve güncelleme. Yalnızca ev ağında açılır; "
                   "15 dk işlem olmazsa kapanır.",
                   "Settings, backup and updates from a computer or phone. Home network only; closes after "
                   "15 min without use."),
                 KFB_COLOR_TEXT, &kfb_font_ui_14, 56);
        lv_obj_t *b = pill(L("Aç", "Turn on"), on_start, true, 130);
        lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, -34);
        break;
    }
    case KFB_ADMIN_STARTING: {
        lv_obj_t *kg = kfb_kanguru_loader_create(s_page, 64);
        lv_obj_align(kg, LV_ALIGN_CENTER, 0, -6);
        centered(L("Wi-Fi'ye bağlanılıyor…", "Connecting to Wi-Fi…"), KFB_COLOR_TEXT_MUTED, &kfb_font_ui_14, 162);
        break;
    }
    case KFB_ADMIN_ON: {
        char url[40];
        snprintf(url, sizeof(url), "http://%s", a.ip);
        if (s_qr) {
            lv_obj_add_flag(s_title, LV_OBJ_FLAG_HIDDEN);
            lv_obj_t *q = tui_qr(s_page, url, 120);
            if (q) {
                lv_obj_align(q, LV_ALIGN_TOP_MID, 0, 34);
            }
            centered(url, KFB_COLOR_TEXT, &kfb_font_ui_14, 160);
            lv_obj_t *b = pill(L("Geri", "Back"), on_qr, false, 96);
            lv_obj_set_height(b, 32);
            lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, -16);
        } else {
            centered(KFB_ADMIN_HOST ".local", KFB_COLOR_TEXT, &kfb_font_ui_18, 60);
            char ip[48];
            snprintf(ip, sizeof(ip), "%s %s", L("veya", "or"), url);
            centered(ip, KFB_COLOR_TEXT_MUTED, &kfb_font_ui_14, 88);
            s_left = centered("", KFB_COLOR_TEXT_MUTED, &kfb_font_ui_14, 112);
            update_left(&a);
            lv_obj_t *q = pill(L("QR kodu", "QR code"), on_qr, false, 120);
            lv_obj_align(q, LV_ALIGN_TOP_MID, 0, 140);
            lv_obj_t *b = pill(L("Kapat", "Turn off"), on_stop, true, 120);
            lv_obj_align(b, LV_ALIGN_TOP_MID, 0, 186);
        }
        break;
    }
    case KFB_ADMIN_FAILED: {
        centered(L("Wi-Fi'ye bağlanılamadı. Kayıtlı ağ var mı, Wi-Fi açık mı?",
                   "Could not join Wi-Fi. Is a network saved and Wi-Fi on?"),
                 KFB_COLOR_WARN, &kfb_font_ui_14, 62);
        lv_obj_t *b = pill(L("Tekrar dene", "Try again"), on_start, true, 140);
        lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, -40);
        break;
    }
    }
}

static void update_left(const kfb_admin_info_t *a)
{
    char b[64];
    if (a->busy) {
        snprintf(b, sizeof(b), "%s", L("İşlem sürüyor…", "Working…"));
    } else {
        snprintf(b, sizeof(b), tui_tr() ? "%lu:%02lu sonra kapanır" : "closes in %lu:%02lu",
                 (unsigned long)(a->left_s / 60), (unsigned long)(a->left_s % 60));
    }
    lv_label_set_text(s_left, b);
}

static void tick(lv_timer_t *t)
{
    (void)t;
    kfb_admin_info_t a;
    kfb_admin_get(&a);
    if ((int)a.state * 2 + (s_qr ? 1 : 0) != s_shown) {
        if (a.state != KFB_ADMIN_ON) {
            s_qr = false;
        }
        build();
        return;
    }
    if (s_left && a.state == KFB_ADMIN_ON) {
        update_left(&a);
    }
}

static void create(lv_obj_t *scr)
{
    s_scr = scr;
    s_page = NULL;
    s_qr = false;
    build();
    s_timer = lv_timer_create(tick, 500, NULL);
}

static void destroy(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_scr = s_page = s_left = NULL;   /* admin mode keeps running in the background */
}

const kfb_app_t kfb_app_admin = {
    .id = "admin",
    .name_tr = "Yönetim paneli",
    .name_en = "Admin panel",
    .icon = KFB_ICON_SETTINGS,
    .flags = KFB_APP_HIDDEN,
    .create = create,
    .destroy = destroy,
};
