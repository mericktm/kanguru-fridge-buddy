/* Host stand-ins for phase 9: power status, quick settings, navigation. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lvgl.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_mac.h"
#include "kfb_nav.h"
#include "kfb_power.h"
#include "kfb_storage.h"

kfb_power_status_t g_pwr = {.percent = 63, .charge = {.usb = true, .battery = true, .charging = true, .mv = 3980}};
void kfb_power_get(kfb_power_status_t *o) { *o = g_pwr; }
static bool s_chg_on;
bool kfb_power_charge_keep_on(void) { return s_chg_on; }
void kfb_power_set_charge_keep_on(bool on) { s_chg_on = on; }

static uint8_t s_bright = 80;
static bool s_saver;
uint8_t kfb_quick_brightness(void) { return s_bright; }
bool kfb_quick_saver(void) { return s_saver; }
void kfb_quick_set_brightness(uint8_t p) { s_bright = p; }
void kfb_quick_set_saver(bool on) { s_saver = on; }
void kfb_backlight_set(uint8_t p) { (void)p; }

void kfb_nav_show_external(lv_obj_t *scr) { lv_screen_load(scr); }
void kfb_nav_home(void) {}
bool kfb_nav_showing_external(lv_obj_t *scr) { return lv_screen_active() == scr; }

const char *kfb_serial(void) { return "KFB-2026-A13E90"; }
esp_err_t kfb_factory_reset(void) { return ESP_OK; }
void esp_restart(void) { exit(0); }
const esp_app_desc_t *esp_app_get_description(void)
{
    static esp_app_desc_t d = {.version = "0.9.0+build.17"};
    return &d;
}
esp_err_t esp_read_mac(uint8_t *m, int t)
{
    (void)t;
    uint8_t v[6] = {0x24, 0x58, 0x7C, 0xA1, 0x3E, 0x90};
    memcpy(m, v, 6);
    return ESP_OK;
}
size_t heap_caps_get_free_size(unsigned c) { return c == MALLOC_CAP_INTERNAL ? 141 * 1024 : 1730 * 1024; }

/* ---- setup by phone ---- */
#include "kfb_prov.h"
#include "kfb_net.h"
kfb_prov_info_t g_prov = {.state = KFB_PROV_WAITING, .ap_ssid = "Kanguru-3E90", .ap_pass = "48213907", .generation = 1};
esp_err_t kfb_prov_start(void) { return ESP_OK; }
void kfb_prov_stop(void) {}
void kfb_prov_get(kfb_prov_info_t *o) { *o = g_prov; }
void kfb_prov_wifi_qr(const kfb_prov_info_t *p, char *out, size_t cap)
{
    snprintf(out, cap, "WIFI:T:WPA;S:%s;P:%s;;", p->ap_ssid, p->ap_pass);
}
esp_err_t kfb_net_get_ssid(char *out, size_t cap) { snprintf(out, cap, "TurkTelekom_TP03C8_2.4GHz"); return ESP_OK; }
const char *kfb_net_reason_str(uint8_t r) { return r == 15 ? "4WAY_HANDSHAKE_TIMEOUT" : "AUTH_FAIL"; }
bool kfb_time_valid(void) { return true; }
void kfb_nav_back(void) {}

/* ---- admin panel ---- */
#include "kfb_admin.h"
kfb_admin_info_t g_admin = {.state = KFB_ADMIN_OFF};
void kfb_admin_get(kfb_admin_info_t *o) { *o = g_admin; }
esp_err_t kfb_admin_start(void) { g_admin.state = KFB_ADMIN_STARTING; return ESP_OK; }
void kfb_admin_stop(void) { g_admin.state = KFB_ADMIN_OFF; }
void kfb_power_wake(void) {}
uint32_t esp_random(void) { static uint32_t n = 0x9E3779B9u; n = n * 1664525u + 1013904223u; return n >> 8; }

void kfb_power_hold_for(uint32_t seconds) { (void)seconds; }
static uint32_t s_timeout = 30;
uint32_t kfb_power_screen_timeout(void) { return s_timeout; }
bool kfb_power_set_screen_timeout(uint32_t v) { s_timeout = v; return true; }
