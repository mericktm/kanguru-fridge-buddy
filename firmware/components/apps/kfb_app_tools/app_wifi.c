/* Wi-Fi analyzer.
 * One page: state, SSID, RSSI (dBm) with a quality bar, channel and mode,
 * local IP, gateway, this device's MAC. Swipe down measures again.
 * (The nearby networks list was removed on 23.11.2026, at the owner's
 * request.)
 *
 * Offline-first: Wi-Fi is normally off, so opening the app starts a live
 * session (its own task owns it) that updates the RSSI every second and
 * closes itself after 3 minutes or when the app closes. The RSSI is signal
 * strength only; it says nothing about internet speed (there is no speed
 * test here, product spec 6.7). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "esp_timer.h"
#include "freertos/task.h"
#include "kfb_app_tools.h"
#include "kfb_net.h"
#include "tui.h"

#define LIVE_MAX_S     180

typedef enum {
    LIVE_IDLE = 0,
    LIVE_NO_CREDS,     /* no network saved */
    LIVE_OFF,          /* Wi-Fi switched off in quick settings */
    LIVE_CONNECTING,
    LIVE_CONNECTED,
    LIVE_FAILED,
    LIVE_ENDED,        /* timed out or stopped */
} live_state_t;

static struct {
    portMUX_TYPE mux;
    volatile bool running, stop, retry;
    volatile live_state_t state;
    esp_err_t err;
    kfb_net_link_t link;
    int64_t started_us;
    volatile uint32_t gen;
} L_ = {.mux = portMUX_INITIALIZER_UNLOCKED};

/* ---------------- live task ---------------- */

/* Opens the measuring session (or says why it cannot). */
static bool connect(void)
{
    if (!kfb_net_enabled()) {
        L_.state = LIVE_OFF;
        L_.gen++;
        return false;
    }
    if (!kfb_net_configured()) {
        L_.state = LIVE_NO_CREDS;
        L_.gen++;
        return false;
    }
    L_.state = LIVE_CONNECTING;
    L_.gen++;
    esp_err_t err = kfb_net_session_begin(15000);
    L_.err = err;
    L_.state = err == ESP_OK ? LIVE_CONNECTED : LIVE_FAILED;
    L_.gen++;
    return err == ESP_OK;
}

static void live_task(void *arg)
{
    (void)arg;
    bool session = connect();
    int64_t t0 = esp_timer_get_time();
    while (!L_.stop) {
        if (L_.retry) {
            L_.retry = false;
            if (!session) {
                session = connect();
            }
            t0 = esp_timer_get_time();
        }
        if (session) {
            kfb_net_link_t link;
            kfb_net_link_info(&link);
            portENTER_CRITICAL(&L_.mux);
            L_.link = link;
            portEXIT_CRITICAL(&L_.mux);
            if (!link.connected) {   /* lost the link: give the radio back */
                kfb_net_session_end();
                session = false;
                L_.state = LIVE_FAILED;
            }
            L_.gen++;
        }
        if (esp_timer_get_time() - t0 > (int64_t)LIVE_MAX_S * 1000000) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    if (session) {
        kfb_net_session_end();
    }
    if (L_.state == LIVE_CONNECTED || L_.state == LIVE_CONNECTING) {
        L_.state = LIVE_ENDED;
    }
    L_.gen++;
    L_.running = false;
    vTaskDelete(NULL);
}

static void live_start(void)
{
    L_.stop = false;
    if (L_.running) {
        L_.retry = true;   /* still alive: reconnect if needed, restart the 3 min */
        return;
    }
    L_.running = true;
    L_.state = LIVE_IDLE;
    L_.link.connected = false;
    L_.started_us = esp_timer_get_time();
    if (xTaskCreatePinnedToCore(live_task, "wifi_live", 4096, NULL, 2, NULL, 0) != pdPASS) {
        L_.running = false;
    }
}

/* ---------------- UI ---------------- */

static lv_timer_t *s_timer;
static uint32_t s_gen = UINT32_MAX;
static lv_obj_t *s_state, *s_ssid, *s_rssi, *s_unit, *s_bar[5], *s_quality, *s_info[4], *s_note, *s_tap;

static int quality(int rssi)
{
    return rssi >= -55 ? 5 : rssi >= -65 ? 4 : rssi >= -72 ? 3 : rssi >= -80 ? 2 : 1;
}

static const char *quality_text(int q)
{
    switch (q) {
    case 5: return L("Mükemmel", "Excellent");
    case 4: return L("İyi", "Good");
    case 3: return L("Orta", "Fair");
    case 2: return L("Zayıf", "Weak");
    default: return L("Çok zayıf", "Very weak");
    }
}

static void set_text(lv_obj_t *l, const char *t)
{
    if (strcmp(lv_label_get_text(l), t) != 0) {
        lv_label_set_text(l, t);
    }
}

static void refresh_link(void)
{
    kfb_net_link_t link;
    portENTER_CRITICAL(&L_.mux);
    link = L_.link;
    portEXIT_CRITICAL(&L_.mux);
    live_state_t st = L_.state;
    const char *state;
    uint32_t sc = KFB_COLOR_TEXT_MUTED;
    switch (st) {
    case LIVE_CONNECTING: state = L("Bağlanıyor…", "Connecting…"); sc = KFB_COLOR_ACCENT; break;
    case LIVE_CONNECTED: state = L("Bağlı", "Connected"); sc = KFB_COLOR_ACCENT; break;
    case LIVE_FAILED: state = L("Bağlanamadı", "Not connected"); sc = KFB_COLOR_WARN; break;
    case LIVE_OFF: state = L("Wi-Fi kapalı", "Wi-Fi off"); sc = KFB_COLOR_WARN; break;
    case LIVE_NO_CREDS: state = L("Kayıtlı ağ yok", "No network saved"); sc = KFB_COLOR_WARN; break;
    case LIVE_ENDED: state = L("Ölçüm durdu", "Measuring stopped"); break;
    default: state = ""; break;
    }
    set_text(s_state, state);
    lv_obj_set_style_text_color(s_state, lv_color_hex(sc), 0);

    bool live = st == LIVE_CONNECTED && link.connected;
    char b[48];
    set_text(s_ssid, link.connected ? link.ssid : "");
    if (live) {
        snprintf(b, sizeof(b), "%d", link.rssi);
        set_text(s_rssi, b);
    } else {
        set_text(s_rssi, "--");
    }
    int q = live ? quality(link.rssi) : 0;
    for (int i = 0; i < 5; i++) {
        lv_obj_set_style_bg_color(s_bar[i], lv_color_hex(i < q ? (q <= 2 ? KFB_COLOR_WARN : KFB_COLOR_ACCENT) : 0x23323A), 0);
    }
    set_text(s_quality, live ? quality_text(q) : "");

    lv_obj_align_to(s_unit, s_rssi, LV_ALIGN_OUT_RIGHT_BOTTOM, 4, -6);

    uint8_t *m = link.mac;
    char ch[48], ip[40], gw[48], mac[40];
    if (link.connected) {
        snprintf(ch, sizeof(ch), "%s %u · 802.11%c · %s", L("Kanal", "Channel"), link.channel, link.phy, link.auth);
        snprintf(ip, sizeof(ip), "IP %s", link.ip);
        snprintf(gw, sizeof(gw), "%s %s", L("Ağ geçidi", "Gateway"), link.gateway);
    } else {
        snprintf(ch, sizeof(ch), "%s --", L("Kanal", "Channel"));
        snprintf(ip, sizeof(ip), "IP --");
        snprintf(gw, sizeof(gw), "%s --", L("Ağ geçidi", "Gateway"));
    }
    snprintf(mac, sizeof(mac), "MAC %02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
    set_text(s_info[0], ch);
    set_text(s_info[1], ip);
    set_text(s_info[2], gw);
    set_text(s_info[3], mac);
    if (st == LIVE_ENDED || st == LIVE_FAILED) {
        lv_obj_remove_flag(s_tap, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_tap, LV_OBJ_FLAG_HIDDEN);
    }
}

static void refresh(lv_timer_t *t)
{
    (void)t;
    if (L_.gen == s_gen) {
        return;
    }
    s_gen = L_.gen;
    refresh_link();
}

static bool on_gesture(const kfb_gesture_t *g)
{
    if (g->type != KFB_GESTURE_SWIPE || g->edge != KFB_EDGE_NONE) {
        return false;
    }
    if (g->dir == KFB_DIR_DOWN) {
        live_start();   /* pull down = reconnect / measure again */
        return true;
    }
    return false;
}

static void retry_cb(lv_event_t *e)
{
    (void)e;
    live_start();
}

static void build_link(lv_obj_t *p)
{
    s_state = tui_label(p, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "");
    lv_obj_align(s_state, LV_ALIGN_TOP_MID, 0, 14);
    s_ssid = tui_label(p, &kfb_font_ui_18, KFB_COLOR_TEXT, "");
    lv_obj_set_width(s_ssid, 170);
    lv_obj_set_style_text_align(s_ssid, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_ssid, LV_LABEL_LONG_DOT);
    lv_obj_align(s_ssid, LV_ALIGN_TOP_MID, 0, 34);

    s_rssi = tui_label(p, &kfb_font_clock_52, KFB_COLOR_TEXT, "--");
    lv_obj_align(s_rssi, LV_ALIGN_TOP_MID, -16, 58);
    s_unit = tui_label(p, &kfb_font_ui_14, KFB_COLOR_TEXT_MUTED, "dBm");
    lv_obj_align_to(s_unit, s_rssi, LV_ALIGN_OUT_RIGHT_BOTTOM, 4, -6);

    for (int i = 0; i < 5; i++) {
        s_bar[i] = lv_obj_create(p);
        lv_obj_remove_style_all(s_bar[i]);
        lv_obj_set_size(s_bar[i], 10, 6 + i * 4);
        lv_obj_set_style_radius(s_bar[i], 2, 0);
        lv_obj_set_style_bg_opa(s_bar[i], LV_OPA_COVER, 0);
        lv_obj_align(s_bar[i], LV_ALIGN_TOP_LEFT, 74 + i * 13, 126 - (6 + i * 4));
    }
    s_quality = tui_label(p, &kfb_font_ui_14, KFB_COLOR_TEXT, "");
    lv_obj_align(s_quality, LV_ALIGN_TOP_LEFT, 142, 110);

    for (int i = 0; i < 4; i++) {
        s_info[i] = tui_label(p, &kfb_font_ui_14, i == 3 ? KFB_COLOR_TEXT_MUTED : KFB_COLOR_TEXT, "--");
        lv_obj_set_width(s_info[i], 200);
        lv_obj_set_style_text_align(s_info[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(s_info[i], LV_ALIGN_TOP_MID, 0, 134 + i * 18);
    }
    /* RSSI is signal strength only (spec 6.7): no speed test here. */
    s_note = tui_label(p, &kfb_font_ui_14, 0x5C6B74, L("Hız testi değildir", "Not a speed test"));
    lv_obj_align(s_note, LV_ALIGN_TOP_MID, 0, 208);
    s_tap = tui_pill_button(p, 110, 28, L("Yeniden ölç", "Measure again"), retry_cb, NULL);
    lv_obj_align(s_tap, LV_ALIGN_TOP_MID, 0, 84);
    lv_obj_add_flag(s_tap, LV_OBJ_FLAG_HIDDEN);
}

static void create(lv_obj_t *scr)
{
    build_link(scr);
    live_start();
    s_gen = UINT32_MAX;
    refresh(NULL);
    s_timer = lv_timer_create(refresh, 250, NULL);
}

static void destroy(void)
{
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    L_.stop = true;   /* the live task closes the session and ends */
}

const kfb_app_t kfb_app_wifi = {
    .id = "wifi",
    .name_tr = "Wi-Fi analiz",
    .name_en = "Wi-Fi analyzer",
    .icon = KFB_ICON_WIFI,
    .create = create,
    .destroy = destroy,
    .on_gesture = on_gesture,
};
