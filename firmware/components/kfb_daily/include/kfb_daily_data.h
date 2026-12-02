#pragma once

/* Daily content: "Günün bilgisi" (fact) and "Günün şarkısı" (song).
 * Parsing and selection are pure C (cJSON for the song list), host tested. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KFB_DAILY_FACT   220
#define KFB_DAILY_RECENT 14

typedef struct {
    int16_t year;
    char text[KFB_DAILY_FACT];
} kfb_fact_t;

typedef struct {
    char title[72];
    char artist[56];
    int16_t year;        /* release year, 0 if unknown */
    uint32_t id;         /* chart item id (for "not shown recently") */
    uint8_t rank;        /* 1-based chart position */
} kfb_song_t;

typedef struct {
    int32_t day;                  /* local date (days since 1970) of this content, 0 = none */
    uint8_t lang;                 /* kfb_lang_t when fetched */
    bool has_fact, fact_builtin;
    kfb_fact_t fact;
    bool has_song;
    kfb_song_t song;
    uint32_t recent[KFB_DAILY_RECENT];   /* last songs shown, newest first */
    uint8_t n_recent;
    bool seen;                    /* opened by the user today */
    int64_t fetched_at;
} kfb_daily_t;

/* Wikipedia "On this day" (selected): {"selected":[{"text":..,"pages":[..],"year":N},..]}.
 * Works on a prefix of the document (the pages make it long); items whose
 * year was cut off are skipped. Returns the number of facts written. */
int kfb_daily_parse_onthisday(const char *json, size_t len, kfb_fact_t *out, int max);

/* Apple Music chart RSS (feed.results[].name / artistName / releaseDate / id). */
int kfb_daily_parse_songs(const char *json, size_t len, kfb_song_t *out, int max);

/* Fact of the day: a stable choice for the date, preferring short texts. */
int kfb_daily_pick_fact(const kfb_fact_t *f, int n, int32_t day);
/* Song of the day: stable for the date, skipping songs shown recently. */
int kfb_daily_pick_song(const kfb_song_t *s, int n, int32_t day, const uint32_t *recent, int n_recent);

/* Offline fallback: a Kanguru fact (no network yet). */
const char *kfb_daily_builtin_fact(int32_t day, bool turkish);

/* Kanguru's line introducing each card (varies by day). */
const char *kfb_daily_fact_intro(int32_t day, bool turkish);
const char *kfb_daily_song_intro(int32_t day, int hour, bool turkish);

#ifdef __cplusplus
}
#endif
