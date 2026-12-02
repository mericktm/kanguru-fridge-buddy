/* Host renderer for the phase-4 apps: real LVGL 9.2 + real app code,
 * fake clock for the timers. See build.sh. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "lvgl.h"
#include "kfb_app.h"
#include "kfb_app_time.h"
#include "kfb_i18n.h"
#include "kfb_notify.h"
#include "kfb_timers.h"
#include "kfb_app_weather.h"
#include "kfb_weather.h"
#include "kfb_app_market.h"
#include "kfb_app_run.h"
extern int g_st_mode;
#include "kfb_app_news.h"
#include "kfb_app_tools.h"
#include "kfb_feed.h"
#include <unistd.h>
#include "kfb_app_daily.h"
#include "kfb_daily.h"
#include "kfb_home.h"
#include "kfb_kanguru.h"
#include "kfb_pet.h"
#include "kfb_power.h"
#include "kfb_app_settings.h"
#include "kfb_app_setup.h"
#include "kfb_prov.h"
#include "kfb_admin.h"
#include "kfb_admin_priv.h"
extern kfb_admin_info_t g_admin;
extern kfb_prov_info_t g_prov;
extern kfb_power_status_t g_pwr;
extern kfb_daily_t g_daily;
extern kfb_feed_status_t g_daily_st;
extern char g_nav_opened[16];
void daily_stub_load(const char *dir);

extern int64_t g_fake_us;
extern bool g_sleeping;
extern kfb_wx_status_t g_wx_st;
extern kfb_wx_t g_wx;
void wx_stub_load(const char *path);
void mk_stub_load(const char *path);
void news_stub_load(const char *aa, const char *bbc);
extern kfb_feed_status_t g_feed_st;
extern bool g_mk_empty;
extern float g_acc[3];
void kfb_notify_init_internal(void);

static uint32_t fb[240 * 240];
static uint32_t s_tick;
static uint32_t tick_cb(void) { return s_tick; }

static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    int w = lv_area_get_width(a);
    for (int y = a->y1; y <= a->y2; y++) {
        memcpy(&fb[y * 240 + a->x1], px + (size_t)(y - a->y1) * w * 4, (size_t)w * 4);
    }
    lv_display_flush_ready(d);
}

static void run(int ms)
{
    for (int i = 0; i < ms; i += 5) {
        s_tick += 5;
        g_fake_us += 5000;
        lv_timer_handler();
    }
}

static void dump(const char *name)
{
    lv_obj_invalidate(lv_screen_active());
    run(50);
    char path[128];
    snprintf(path, sizeof(path), "out/%s.ppm", name);  /* run from the work dir */
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6 240 240 255\n");
    for (int i = 0; i < 240 * 240; i++) {
        uint8_t rgb[3] = {(fb[i] >> 16) & 0xFF, (fb[i] >> 8) & 0xFF, fb[i] & 0xFF};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static lv_obj_t *open_app(const kfb_app_t *app)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, lv_color_hex(0), 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    app->create(scr);
    lv_screen_load(scr);
    return scr;
}

static void close_app(const kfb_app_t *app, lv_obj_t *scr)
{
    if (app->destroy) app->destroy();
    lv_obj_t *b = lv_obj_create(NULL);
    lv_screen_load(b);
    lv_obj_delete(scr);
}

static void swipe(const kfb_app_t *app, kfb_dir_t dir)
{
    kfb_gesture_t g = {.type = KFB_GESTURE_SWIPE, .dir = dir, .edge = KFB_EDGE_NONE};
    app->on_gesture(&g);
}


int main(int argc, char **argv)
{
    const char *lang = argc > 1 ? argv[1] : "tr";
    setenv("TZ", "<+03>-3", 1);
    tzset();
    lv_init();
    lv_tick_set_cb(tick_cb);
    lv_display_t *d = lv_display_create(240, 240);
    static uint32_t buf[240 * 240];
    lv_display_set_buffers(d, buf, NULL, sizeof(buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush);
    kfb_i18n_set_lang(strcmp(lang, "en") == 0 ? KFB_LANG_EN : KFB_LANG_TR);
    kfb_timers_init();
    kfb_notify_init_internal();
    g_fake_us = 1000000;

    char n[64];
#define NAME(x) (snprintf(n, sizeof(n), "%s_%s", x, lang), n)
    lv_obj_t *s;
    s = open_app(&kfb_app_clock); run(300); dump(NAME("clock")); close_app(&kfb_app_clock, s);
    s = open_app(&kfb_app_world); run(300); dump(NAME("world")); close_app(&kfb_app_world, s);
    s = open_app(&kfb_app_calendar); run(300); dump(NAME("calendar"));
    swipe(&kfb_app_calendar, KFB_DIR_DOWN); swipe(&kfb_app_calendar, KFB_DIR_DOWN);
    swipe(&kfb_app_calendar, KFB_DIR_DOWN); swipe(&kfb_app_calendar, KFB_DIR_DOWN);
    swipe(&kfb_app_calendar, KFB_DIR_DOWN); swipe(&kfb_app_calendar, KFB_DIR_DOWN); /* May 2026 */
    run(100); dump(NAME("calendar_may"));
    close_app(&kfb_app_calendar, s);

    /* timers: stopwatch running with laps */
    kfb_timers_sw_start_stop();
    g_fake_us += 12300000; kfb_timers_sw_lap();
    g_fake_us += 9800000; kfb_timers_sw_lap();
    g_fake_us += 4000000;
    s = open_app(&kfb_app_timers); run(300); dump(NAME("timers_sw"));
    swipe(&kfb_app_timers, KFB_DIR_UP); run(200); dump(NAME("timers_cd_set"));
    kfb_timers_cd_start(300); g_fake_us += 72000000; run(300); dump(NAME("timers_cd_run"));
    swipe(&kfb_app_timers, KFB_DIR_UP); run(200); dump(NAME("timers_pomo_set"));
    kfb_timers_pomo_start(); g_fake_us += 600000000LL; run(300); dump(NAME("timers_pomo_run"));
    /* countdown finishes while the screen is off: queued, not shown */
    g_sleeping = true;
    g_fake_us += 300000000LL;
    kfb_timers_poll();
    run(1000);
    printf("asleep: queued=%d showing=%d\n", kfb_notify_queued(), kfb_notify_showing());
    g_sleeping = false;
    swipe(&kfb_app_timers, KFB_DIR_DOWN);
    run(800);
    printf("awake: queued=%d showing=%d\n", kfb_notify_queued(), kfb_notify_showing());
    dump(NAME("notify_cd_done"));
    run(9000);
    printf("after 9 s: showing=%d kanguru=%d\n", kfb_notify_showing(), kfb_notify_take_kanguru());
    close_app(&kfb_app_timers, s);

    /* weather: sample data (tests/host/data) */
    wx_stub_load(getenv("KFB_WX_SAMPLE") ? getenv("KFB_WX_SAMPLE") : "openmeteo_erzin.json");
    /* worst case widths seen on the device: %100, thunder icons */
    g_wx.day[0].precip_pct = 100; g_wx.day[1].code = 95; g_wx.day[1].precip_pct = 90;
    g_wx.day[2].precip_pct = 100; g_wx.day[2].code = 95; g_wx.day[4].tmax_c = -12.4f; g_wx.day[4].tmin_c = -18.0f;
    g_wx_st.generation++;
    s = open_app(&kfb_app_weather); run(300); dump(NAME("weather_now"));
    swipe(&kfb_app_weather, KFB_DIR_UP); run(200); dump(NAME("weather_days"));
    swipe(&kfb_app_weather, KFB_DIR_UP); run(200); dump(NAME("weather_more"));
    lv_obj_t *pill = NULL;
    for (uint32_t i = 0; i < lv_obj_get_child_count(lv_screen_active()); i++) {
        lv_obj_t *pg = lv_obj_get_child(lv_screen_active(), i);
        for (uint32_t k = 0; k < lv_obj_get_child_count(pg); k++) {
            if (lv_obj_check_type(lv_obj_get_child(pg, k), &lv_button_class)) pill = lv_obj_get_child(pg, k);
        }
    }
    if (pill) { lv_obj_send_event(pill, LV_EVENT_CLICKED, NULL); run(300); dump(NAME("weather_picker")); }
    close_app(&kfb_app_weather, s);
    /* night, thunder, failing update */
    g_wx.now.code = 95; g_wx.now.is_day = false; g_wx.now.temp_c = -12.4f;
    g_wx_st.fails = 2; g_wx_st.generation++;
    s = open_app(&kfb_app_weather); run(300); dump(NAME("weather_storm"));
    close_app(&kfb_app_weather, s);
    g_wx_st.has_data = false; g_wx_st.fails = 0; g_wx_st.activity = KFB_WX_UPDATING; g_wx_st.generation++;
    s = open_app(&kfb_app_weather); run(400); dump(NAME("weather_empty"));
    close_app(&kfb_app_weather, s);

    /* phases 6-7 */
    const char *data = getenv("KFB_DATA") ? getenv("KFB_DATA") : ".";
    char p1[512], p2[512];
    snprintf(p1, sizeof(p1), "%s/truncgil_v4.json", data);
    mk_stub_load(p1);
    s = open_app(&kfb_app_gold); run(300); dump(NAME("gold"));
    close_app(&kfb_app_gold, s);
    s = open_app(&kfb_app_fx); run(300); dump(NAME("fx"));
    close_app(&kfb_app_fx, s);
    g_mk_empty = true; g_feed_st.activity = KFB_FEED_UPDATING; g_feed_st.generation++;
    s = open_app(&kfb_app_gold); run(500); dump(NAME("gold_loading"));
    close_app(&kfb_app_gold, s);
    g_mk_empty = false; g_feed_st.activity = KFB_FEED_IDLE; g_feed_st.generation++;

    s = open_app(&kfb_app_prayer); run(300); dump(NAME("prayer"));
    close_app(&kfb_app_prayer, s);

    /* stocks (sample values) and Kanguru Run */
    s = open_app(&kfb_app_stocks); run(300); dump(NAME("stocks"));
    close_app(&kfb_app_stocks, s);
    g_st_mode = 1; g_feed_st.generation++;
    s = open_app(&kfb_app_stocks); run(300); dump(NAME("stocks_none"));
    close_app(&kfb_app_stocks, s);
    g_st_mode = 0; g_feed_st.generation++;
    s = open_app(&kfb_app_run); run(200); dump(NAME("run_ready"));
    {
        lv_obj_t *hit = lv_obj_get_child(s, -1);
        lv_obj_send_event(hit, LV_EVENT_PRESSED, NULL);   /* start */
        lv_obj_send_event(hit, LV_EVENT_RELEASED, NULL);
        run(1850); dump(NAME("run_play"));
        lv_obj_send_event(hit, LV_EVENT_PRESSED, NULL);   /* jump over the first rock */
        run(240); dump(NAME("run_jump"));
        lv_obj_send_event(hit, LV_EVENT_RELEASED, NULL);
        run(20000); dump(NAME("run_over"));
    }
    close_app(&kfb_app_run, s);

    snprintf(p1, sizeof(p1), "%s/rss_aa.xml", data);
    snprintf(p2, sizeof(p2), "%s/rss_bbc.xml", data);
    news_stub_load(p1, p2);
    s = open_app(&kfb_app_news); run(300); dump(NAME("news"));
    close_app(&kfb_app_news, s);

    s = open_app(&kfb_app_wifi);
    for (int i = 0; i < 40; i++) { run(30); usleep(30000); }
    dump(NAME("wifi_link"));
    close_app(&kfb_app_wifi, s);
    usleep(1200000);

    s = open_app(&kfb_app_level); run(1500); dump(NAME("level_wall"));
    close_app(&kfb_app_level, s);
    g_acc[0] = 0.06f; g_acc[1] = -0.03f; g_acc[2] = 0.998f;   /* flat, slightly tilted */
    s = open_app(&kfb_app_level); run(1500); dump(NAME("level_flat"));
    close_app(&kfb_app_level, s);

    /* phase 8: home with the bubble, touch zones, yawn, daily app */
    daily_stub_load(data);
    kfb_pet_init();
    kfb_home_create();
    kfb_home_show();
    kfb_home_set_auto_mood(false);
    kfb_kanguru_set_mood(KFB_MOOD_HAPPY);
    run(1500); dump(NAME("home_new"));
    /* tap the bubble (its centre on screen) */
    lv_obj_t *home = lv_screen_active();
    lv_obj_t *bubble = NULL;
    for (uint32_t i = 0; i < lv_obj_get_child_count(home); i++) {
        lv_obj_t *c = lv_obj_get_child(home, i);
        if (lv_obj_get_width(c) == 26 && lv_obj_get_height(c) == 22) bubble = c;
    }
    if (bubble) lv_obj_send_event(bubble, LV_EVENT_SHORT_CLICKED, NULL);
    printf("bubble opens: %s\n", g_nav_opened);
    g_daily.seen = true;
    run(1200); dump(NAME("home_seen"));
    kfb_kanguru_poke(KFB_KG_ZONE_HEAD); run(400); dump(NAME("kg_head"));
    run(2000);
    kfb_kanguru_poke(KFB_KG_ZONE_NOSE); run(300); dump(NAME("kg_nose"));
    run(2000);
    kfb_kanguru_poke(KFB_KG_ZONE_CHEEK); run(400); dump(NAME("kg_cheek"));
    run(2500);
    kfb_kanguru_set_mood(KFB_MOOD_SLEEPY);
    kfb_kanguru_play(KFB_KG_YAWN); run(800); dump(NAME("kg_yawn"));
    run(2000);
    printf("zones: head %d nose %d cheek %d body %d\n", kfb_kanguru_zone_at(60, 10), kfb_kanguru_zone_at(60, 50),
           kfb_kanguru_zone_at(40, 55), kfb_kanguru_zone_at(60, 100));

    s = open_app(&kfb_app_daily); run(300); dump(NAME("daily_fact"));
    swipe(&kfb_app_daily, KFB_DIR_UP); run(200); dump(NAME("daily_song"));
    close_app(&kfb_app_daily, s);
    g_daily.has_song = false; g_daily_st.activity = KFB_FEED_UPDATING; g_daily_st.generation++;
    s = open_app(&kfb_app_daily); swipe(&kfb_app_daily, KFB_DIR_UP); run(500); dump(NAME("daily_song_wait"));
    close_app(&kfb_app_daily, s);
    g_daily_st.activity = KFB_FEED_IDLE;
    g_daily.fact_builtin = true; g_daily.fact.year = 0; g_daily_st.generation++;
    snprintf(g_daily.fact.text, sizeof(g_daily.fact.text), "%s", kfb_daily_builtin_fact(3, kfb_i18n_lang() == KFB_LANG_TR));
    s = open_app(&kfb_app_daily); run(300); dump(NAME("daily_builtin"));
    close_app(&kfb_app_daily, s);

    /* phase 9a: charging screen, settings */
    kfb_charge_screen_show(); run(1000); dump(NAME("charge"));
    g_pwr.percent = 100; g_pwr.charge.full = true; g_pwr.charge.charging = false; g_pwr.charge.mv = 4190;
    run(300); dump(NAME("charge_full"));
    g_pwr.percent = 72; g_pwr.charge.full = false; g_pwr.charge.usb = false; g_pwr.charge.mv = 3920;

    s = open_app(&kfb_app_settings); run(300); dump(NAME("settings"));
    lv_obj_t *list = lv_obj_get_child(s, 0);
    lv_obj_scroll_to_y(list, 200, LV_ANIM_OFF); run(200); dump(NAME("settings_scrolled"));
    /* open the pages through their rows: link rows are the clickable children */
    lv_obj_t *links[8]; int nl = 0;
    for (uint32_t i = 0; i < lv_obj_get_child_count(list) && nl < 8; i++) {
        lv_obj_t *c = lv_obj_get_child(list, i);
        if (lv_obj_has_flag(c, LV_OBJ_FLAG_CLICKABLE) && lv_obj_get_child_count(c) == 2) links[nl++] = c;
    }
    printf("settings: %d link rows\n", nl);
    kfb_gesture_t back = {.type = KFB_GESTURE_SWIPE, .dir = KFB_DIR_RIGHT, .edge = KFB_EDGE_LEFT};
    /* rows: Wi-Fi, time zone, date/time, about, setup wizard, factory reset */
    const char *pages[6] = {NULL, "settings_tz", "settings_time", "settings_about", NULL, "settings_reset"};
    for (int i = 0; i < nl && i < 6; i++) {
        if (!pages[i]) continue;
        lv_obj_send_event(links[i], LV_EVENT_SHORT_CLICKED, NULL); run(300); dump(NAME(pages[i]));
        if (i == 5) {
            /* first confirmation */
            lv_obj_t *pg = lv_obj_get_child(s, lv_obj_get_child_count(s) - 1);
            for (uint32_t k = 0; k < lv_obj_get_child_count(pg); k++) {
                lv_obj_t *b = lv_obj_get_child(pg, k);
                if (lv_obj_check_type(b, &lv_button_class)) { lv_obj_send_event(b, LV_EVENT_CLICKED, NULL); break; }
            }
            run(200); dump(NAME("settings_reset2"));
        }
        kfb_app_settings.on_gesture(&back); run(100);
    }
    close_app(&kfb_app_settings, s);
    kfb_i18n_set_lang(KFB_LANG_EN);
    s = open_app(&kfb_app_settings); run(300); dump(NAME("settings_en"));
    close_app(&kfb_app_settings, s);
    kfb_i18n_set_lang(strcmp(lang, "en") == 0 ? KFB_LANG_EN : KFB_LANG_TR);

    /* phase 9b: setup wizard */
    s = open_app(&kfb_app_setup); run(400); dump(NAME("setup_lang"));
    /* tap "Türkçe"/"English" of the current language: the second / third child button */
    lv_obj_t *pg = lv_obj_get_child(s, 0);
    int nb = 0;
    for (uint32_t k = 0; k < lv_obj_get_child_count(pg); k++) {
        lv_obj_t *b = lv_obj_get_child(pg, k);
        if (lv_obj_check_type(b, &lv_button_class) && nb++ == (strcmp(lang, "en") == 0 ? 1 : 0)) {
            lv_obj_send_event(b, LV_EVENT_CLICKED, NULL);
            break;
        }
    }
    run(400); dump(NAME("setup_wifi"));
    pg = lv_obj_get_child(s, lv_obj_get_child_count(s) - 1);
    for (uint32_t k = 0; k < lv_obj_get_child_count(pg); k++) {
        lv_obj_t *b = lv_obj_get_child(pg, k);
        if (lv_obj_check_type(b, &lv_button_class)) { lv_obj_send_event(b, LV_EVENT_CLICKED, NULL); break; }
    }
    static const struct { kfb_prov_state_t st; const char *name; } ps[] = {
        {KFB_PROV_STARTING, "setup_prov_start"}, {KFB_PROV_WAITING, "setup_prov_wait"},
        {KFB_PROV_PHONE, "setup_prov_phone"}, {KFB_PROV_TESTING, "setup_prov_test"},
        {KFB_PROV_FAILED, "setup_prov_fail"}, {KFB_PROV_OK, "setup_prov_ok"}};
    strcpy(g_prov.ssid, "TurkTelekom_TP03C8_2.4GHz");
    g_prov.reason = 15;
    for (size_t k = 0; k < sizeof(ps) / sizeof(ps[0]); k++) {
        g_prov.state = ps[k].st; g_prov.generation++;
        run(700); dump(NAME(ps[k].name));
    }
    run(3000); dump(NAME("setup_tz"));
    pg = lv_obj_get_child(s, lv_obj_get_child_count(s) - 1);
    for (uint32_t k = 0; k < lv_obj_get_child_count(pg); k++) {
        lv_obj_t *b = lv_obj_get_child(pg, k);
        if (lv_obj_check_type(b, &lv_button_class)) { lv_obj_send_event(b, LV_EVENT_CLICKED, NULL); break; }
    }
    run(400); dump(NAME("setup_done"));
    close_app(&kfb_app_setup, s);

    /* phase 9c: admin panel screen, device confirmation, progress */
    g_admin.state = KFB_ADMIN_OFF;
    s = open_app(&kfb_app_admin); run(400); dump(NAME("admin_off"));
    g_admin.state = KFB_ADMIN_STARTING; run(700); dump(NAME("admin_starting"));
    g_admin.state = KFB_ADMIN_ON; strcpy(g_admin.ip, "192.168.1.47"); g_admin.left_s = 842; run(700); dump(NAME("admin_on"));
    pg = lv_obj_get_child(s, lv_obj_get_child_count(s) - 1);
    for (uint32_t k = 0; k < lv_obj_get_child_count(pg); k++) {
        lv_obj_t *b = lv_obj_get_child(pg, k);
        if (lv_obj_check_type(b, &lv_button_class)) { lv_obj_send_event(b, LV_EVENT_CLICKED, NULL); break; }
    }
    run(400); dump(NAME("admin_qr"));
    g_admin.state = KFB_ADMIN_FAILED; run(700); dump(NAME("admin_failed"));
    g_admin.state = KFB_ADMIN_ON; run(700);
    uint32_t cid = kfb_admin_confirm_request(strcmp(lang, "en") == 0 ? "Firmware update" : "Yazılım güncellemesi", "ota");
    g_fake_us += 4000000; run(300); dump(NAME("admin_confirm"));
    lv_obj_t *card = lv_obj_get_child(lv_layer_top(), 0);
    lv_obj_t *hold = NULL;
    for (uint32_t k = 0; k < lv_obj_get_child_count(card); k++) {
        lv_obj_t *b = lv_obj_get_child(card, k);
        if (lv_obj_check_type(b, &lv_button_class)) { hold = b; break; }
    }
    lv_obj_add_state(hold, LV_STATE_PRESSED); lv_obj_send_event(hold, LV_EVENT_PRESSED, NULL);
    run(1200); dump(NAME("admin_confirm_hold"));
    run(1000); lv_obj_remove_state(hold, LV_STATE_PRESSED); run(200);
    printf("confirm: %s, take %d, again %d\n", kfb_admin_confirm_state_str(kfb_admin_confirm_state(cid)),
           kfb_admin_confirm_take(cid, "ota"), kfb_admin_confirm_take(cid, "ota"));
    kfb_admin_progress_show(strcmp(lang, "en") == 0 ? "Updating" : "Güncelleniyor", strcmp(lang, "en") == 0 ? "Writing" : "Yazılıyor", 64);
    run(500); dump(NAME("admin_progress"));
    kfb_admin_progress_show(strcmp(lang, "en") == 0 ? "Updated!" : "Güncellendi!", strcmp(lang, "en") == 0 ? "Restarting…" : "Yeniden başlıyor…", 100);
    run(500); dump(NAME("admin_done"));
    kfb_admin_progress_hide();
    close_app(&kfb_app_admin, s);
    s = open_app(&kfb_app_settings);
    lv_obj_scroll_to_y(lv_obj_get_child(s, 0), 260, LV_ANIM_OFF); run(300); dump(NAME("settings_admin"));
    close_app(&kfb_app_settings, s);

    /* yes / no wheel */
    s = open_app(&kfb_app_decision); run(300); dump(NAME("decide_idle"));
    lv_obj_send_event(s, LV_EVENT_SHORT_CLICKED, NULL);
    run(350); dump(NAME("decide_spin"));
    run(1000); dump(NAME("decide_a"));
    lv_obj_send_event(s, LV_EVENT_SHORT_CLICKED, NULL);
    run(1300); dump(NAME("decide_b"));
    close_app(&kfb_app_decision, s);
    return 0;
}
