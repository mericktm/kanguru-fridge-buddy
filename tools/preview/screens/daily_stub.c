/* Host stand-ins for phase 8: daily content from the sample data, the
 * animation scheduler on an LVGL timer, and the bits the home screen needs. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "lvgl.h"
#include "kfb_anim.h"
#include "kfb_battery.h"
#include "kfb_daily.h"
#include "kfb_display.h"
#include "kfb_gesture.h"
#include "kfb_nav.h"
#include "kfb_net.h"
#include "kfb_tz.h"

/* ---- daily ---- */
kfb_daily_t g_daily;
kfb_feed_status_t g_daily_st;
static char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    char *buf = malloc(65536);
    *len = f ? fread(buf, 1, 65535, f) : 0;
    if (f) fclose(f);
    buf[*len] = 0;
    return buf;
}
int32_t kfb_daily_today(void)
{
    time_t now = time(NULL);
    struct tm lt;
    localtime_r(&now, &lt);
    return kfb_days_from_civil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
}
void daily_stub_load(const char *dir)
{
    char p[512];
    size_t len;
    kfb_fact_t f[8];
    kfb_song_t s[8];
    memset(&g_daily, 0, sizeof(g_daily));
    g_daily.day = kfb_daily_today();
    snprintf(p, sizeof(p), "%s/onthisday_tr.json", dir);
    char *b = slurp(p, &len);
    int n = kfb_daily_parse_onthisday(b, len, f, 8);
    free(b);
    if (n > 0) { g_daily.fact = f[0]; g_daily.has_fact = true; }
    snprintf(p, sizeof(p), "%s/apple_songs_tr.json", dir);
    b = slurp(p, &len);
    n = kfb_daily_parse_songs(b, len, s, 8);
    free(b);
    if (n > 0) { g_daily.song = s[2]; g_daily.has_song = true; }   /* the longest title */
    g_daily.fetched_at = time(NULL) - 3600;
    g_daily_st.generation++;
}
void kfb_daily_get(kfb_daily_t *out, kfb_feed_status_t *st)
{
    if (out) *out = g_daily;
    if (st) *st = g_daily_st;
}
void kfb_daily_request(kfb_feed_req_t why) { (void)why; }
bool kfb_daily_unseen(void) { return !g_daily.seen && (g_daily.has_fact || g_daily.has_song); }
void kfb_daily_set_seen(bool seen) { g_daily.seen = seen; }

/* ---- animation scheduler ---- */
typedef struct { kfb_anim_fn_t fn; void *user; uint32_t last; } an_t;
static void an_cb(lv_timer_t *t)
{
    an_t *a = lv_timer_get_user_data(t);
    uint32_t now = lv_tick_get();
    a->fn(now, now - a->last, a->user);
    a->last = now;
}
esp_err_t kfb_anim_init(uint8_t fps) { (void)fps; return ESP_OK; }
int kfb_anim_add(kfb_anim_fn_t fn, void *user)
{
    an_t *a = malloc(sizeof(an_t));
    a->fn = fn; a->user = user; a->last = lv_tick_get();
    lv_timer_create(an_cb, 40, a);
    return 0;
}
void kfb_anim_remove(int h) { (void)h; }
uint8_t kfb_anim_fps(void) { return 25; }
uint32_t kfb_anim_frame_count(void) { return 0; }

/* ---- home screen bits ---- */
int kfb_battery_percent(uint32_t mv) { (void)mv; return 76; }
bool kfb_display_lock(uint32_t t) { (void)t; return true; }
void kfb_display_unlock(void) {}
kfb_sync_state_t kfb_net_sync_state(void) { return KFB_SYNC_OK; }
bool kfb_gesture_last_was_tap(void) { return true; }
char g_nav_opened[16];
bool kfb_nav_open(const char *id) { snprintf(g_nav_opened, sizeof(g_nav_opened), "%s", id); return true; }
