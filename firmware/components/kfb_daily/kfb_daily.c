#include "kfb_daily.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_log.h"
#include "esp_rom_crc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "kfb_i18n.h"
#include "kfb_net.h"
#include "kfb_storage.h"
#include "kfb_tz.h"

static const char *TAG = "kfb_daily";

#define CACHE_PATH   KFB_FS_BASE "/daily.bin"
#define CACHE_MAGIC  0x31594C44u   /* "DLY1" */
#define WIKI_PREFIX  (48 * 1024)   /* the selected events come first */
#define SONGS_MAX    (96 * 1024)
#define MAX_FACTS    24
#define MAX_SONGS    25
/* Apple moved the feeds to rss.marketingtools.apple.com; the old host is the fallback. */
static const char *const k_songs_url[] = {
    "https://rss.marketingtools.apple.com/api/v2/tr/music/most-played/25/songs.json",
    "https://rss.applemarketingtools.com/api/v2/tr/music/most-played/25/songs.json",
};

typedef struct {
    uint32_t magic;
    uint32_t size;
    uint32_t crc;
} hdr_t;

static SemaphoreHandle_t s_mutex;
static kfb_daily_t s_data;
static volatile int32_t s_have_day;   /* day of the stored content (read by due()) */
static volatile uint8_t s_have_lang;  /* its language: a language change fetches again */
static esp_err_t daily_fetch(kfb_feed_t *f, void *user);
static bool daily_due(kfb_feed_t *f, void *user, int64_t now, bool clock_ok);

static kfb_feed_t s_feed = {
    .name = "daily",
    .title_tr = "Günün içeriği",
    .title_en = "Daily content",
    .icon = KFB_ICON_CALENDAR,
    .age_background_s = 0,
    .age_open_s = 24 * 3600,   /* only "due" decides; the app never forces */
    .fetch = daily_fetch,
    .due = daily_due,
};

static int32_t local_day(time_t t, struct tm *lt_out)
{
    struct tm lt;
    localtime_r(&t, &lt);
    if (lt_out) {
        *lt_out = lt;
    }
    return kfb_days_from_civil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
}

int32_t kfb_daily_today(void)
{
    time_t now = time(NULL);
    return now > 1700000000 ? local_day(now, NULL) : 0;
}

static bool daily_due(kfb_feed_t *f, void *user, int64_t now, bool clock_ok)
{
    (void)f;
    (void)user;
    if (!clock_ok) {
        return true;   /* the feed task syncs the clock first, then fetches */
    }
    return local_day((time_t)now, NULL) != s_have_day || s_have_lang != (uint8_t)kfb_i18n_lang();
}

static void cache_write(const kfb_daily_t *d)
{
    uint8_t buf[sizeof(hdr_t) + sizeof(kfb_daily_t)];
    hdr_t h = {.magic = CACHE_MAGIC, .size = sizeof(kfb_daily_t)};
    h.crc = esp_rom_crc32_le(0, (const uint8_t *)d, sizeof(*d));
    memcpy(buf, &h, sizeof(h));
    memcpy(buf + sizeof(h), d, sizeof(*d));
    if (kfb_fs_write_atomic(CACHE_PATH, buf, sizeof(buf)) != ESP_OK) {
        ESP_LOGW(TAG, "cache write failed");
    }
}

static bool cache_read(kfb_daily_t *d)
{
    uint8_t buf[sizeof(hdr_t) + sizeof(kfb_daily_t)];
    size_t len = 0;
    if (kfb_fs_read(CACHE_PATH, buf, sizeof(buf), &len) != ESP_OK || len != sizeof(buf)) {
        return false;
    }
    hdr_t h;
    memcpy(&h, buf, sizeof(h));
    if (h.magic != CACHE_MAGIC || h.size != sizeof(kfb_daily_t)) {
        return false;
    }
    memcpy(d, buf + sizeof(h), sizeof(*d));
    return esp_rom_crc32_le(0, (const uint8_t *)d, sizeof(*d)) == h.crc;
}

static bool fetch_fact(const struct tm *lt, bool tr, kfb_fact_t *out, int32_t day)
{
    char url[96];
    snprintf(url, sizeof(url), "https://%s.wikipedia.org/api/rest_v1/feed/onthisday/selected/%02d/%02d",
             tr ? "tr" : "en", lt->tm_mon + 1, lt->tm_mday);
    char *body = NULL;
    size_t len = 0;
    int status = 0;
    esp_err_t err = kfb_http_get_ex(url, WIKI_PREFIX, true, &body, &len, &status);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "wikipedia: %s (HTTP %d)", esp_err_to_name(err), status);
        return false;
    }
    kfb_fact_t *facts = calloc(MAX_FACTS, sizeof(kfb_fact_t));
    int n = facts ? kfb_daily_parse_onthisday(body, len, facts, MAX_FACTS) : 0;
    free(body);
    int i = kfb_daily_pick_fact(facts, n, day);
    ESP_LOGI(TAG, "wikipedia: %d events (%u bytes)", n, (unsigned)len);
    if (i >= 0) {
        *out = facts[i];
    }
    free(facts);
    return i >= 0;
}

static bool fetch_song(int32_t day, const kfb_daily_t *prev, kfb_song_t *out)
{
    char *body = NULL;
    size_t len = 0;
    int status = 0;
    esp_err_t err = ESP_FAIL;
    for (size_t u = 0; u < sizeof(k_songs_url) / sizeof(k_songs_url[0]); u++) {
        err = kfb_http_get_ex(k_songs_url[u], SONGS_MAX, false, &body, &len, &status);
        if (err == ESP_OK) {
            break;
        }
        ESP_LOGW(TAG, "songs (%s): %s (HTTP %d)", u ? "old host" : "new host", esp_err_to_name(err), status);
    }
    if (err != ESP_OK) {
        return false;
    }
    kfb_song_t *songs = calloc(MAX_SONGS, sizeof(kfb_song_t));
    int n = songs ? kfb_daily_parse_songs(body, len, songs, MAX_SONGS) : 0;
    free(body);
    int i = kfb_daily_pick_song(songs, n, day, prev->recent, prev->n_recent);
    ESP_LOGI(TAG, "songs: %d in the chart", n);
    if (i >= 0) {
        *out = songs[i];
    }
    free(songs);
    return i >= 0;
}

static esp_err_t daily_fetch(kfb_feed_t *f, void *user)
{
    (void)user;
    time_t now = time(NULL);
    struct tm lt;
    int32_t day = local_day(now, &lt);
    bool tr = kfb_i18n_lang() == KFB_LANG_TR;

    kfb_daily_t d;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    d = s_data;
    xSemaphoreGive(s_mutex);
    bool same_day = d.day == day;

    kfb_fact_t fact;
    kfb_song_t song;
    bool got_fact = fetch_fact(&lt, tr, &fact, day);
    bool got_song = fetch_song(day, &d, &song);
    if (!got_fact && !got_song) {
        return ESP_FAIL;   /* keep the old content; the feed retries with backoff */
    }
    if (!same_day) {
        d.seen = false;
        d.has_fact = d.has_song = false;
    }
    if (got_fact) {
        d.fact = fact;
        d.has_fact = true;
        d.fact_builtin = false;
    } else if (!d.has_fact) {
        d.fact.year = 0;
        snprintf(d.fact.text, sizeof(d.fact.text), "%s", kfb_daily_builtin_fact(day, tr));
        d.has_fact = d.fact_builtin = true;
    }
    if (got_song && !(same_day && d.has_song)) {
        d.song = song;
        d.has_song = true;
        memmove(d.recent + 1, d.recent, sizeof(d.recent) - sizeof(d.recent[0]));
        d.recent[0] = song.id;
        if (d.n_recent < KFB_DAILY_RECENT) {
            d.n_recent++;
        }
    }
    /* A complete day is not fetched again; a partial one is retried. */
    bool complete = got_fact && d.has_song;
    d.day = day;
    d.lang = (uint8_t)kfb_i18n_lang();
    d.fetched_at = now;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_data = d;
    xSemaphoreGive(s_mutex);
    if (complete) {
        s_have_day = day;
        s_have_lang = d.lang;
    }
    cache_write(&d);
    kfb_feed_set_last_ok(f, now);
    return complete ? ESP_OK : ESP_ERR_NOT_FOUND;
}

esp_err_t kfb_daily_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    if (!s_mutex) {
        return ESP_ERR_NO_MEM;
    }
    if (cache_read(&s_data)) {
        if (s_data.has_fact && s_data.has_song && !s_data.fact_builtin) {
            s_have_day = s_data.day;
            s_have_lang = s_data.lang;
        }
        kfb_feed_set_last_ok(&s_feed, s_data.fetched_at);
        ESP_LOGI(TAG, "cache: day %ld, %s", (long)s_data.day, s_data.seen ? "seen" : "new");
    } else {
        memset(&s_data, 0, sizeof(s_data));
        /* Nothing downloaded yet: the Kanguru still has something to tell. */
        bool tr = kfb_i18n_lang() == KFB_LANG_TR;
        snprintf(s_data.fact.text, sizeof(s_data.fact.text), "%s", kfb_daily_builtin_fact(0, tr));
        s_data.has_fact = s_data.fact_builtin = true;
        s_data.seen = true;   /* no bubble for the built-in fact */
    }
    return kfb_feed_register(&s_feed);
}

void kfb_daily_get(kfb_daily_t *out, kfb_feed_status_t *status)
{
    if (status) {
        kfb_feed_status(&s_feed, status);
    }
    if (!s_mutex) {
        memset(out, 0, sizeof(*out));
        return;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    *out = s_data;
    xSemaphoreGive(s_mutex);
}

void kfb_daily_request(kfb_feed_req_t why)
{
    kfb_feed_request(&s_feed, why);
}

bool kfb_daily_unseen(void)
{
    if (!s_mutex) {
        return false;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool r = !s_data.seen && (s_data.has_fact || s_data.has_song);
    xSemaphoreGive(s_mutex);
    return r;
}

void kfb_daily_set_seen(bool seen)
{
    if (!s_mutex) {
        return;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool was = s_data.seen;
    s_data.seen = seen;
    kfb_daily_t d = s_data;
    xSemaphoreGive(s_mutex);
    if (was != seen) {
        cache_write(&d);
    }
}
