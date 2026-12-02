/* Host tests for the daily content parsers and the Kanguru mood state.
 * Run: tests/host/run.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kfb_daily_data.h"
#include "kfb_pet_math.h"

static int fails, checks;
#define CHECK(c, ...)                                  \
    do {                                               \
        checks++;                                      \
        if (!(c)) {                                    \
            fails++;                                   \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
        }                                              \
    } while (0)

static char *slurp(const char *dir, const char *name, size_t *len)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) {
        printf("cannot open %s\n", path);
        exit(2);
    }
    char *buf = malloc(65536);
    *len = fread(buf, 1, 65535, f);
    buf[*len] = 0;
    fclose(f);
    return buf;
}

static void facts(const char *dir)
{
    size_t len;
    char *j = slurp(dir, "onthisday_tr.json", &len);
    kfb_fact_t f[8];
    int n = kfb_daily_parse_onthisday(j, len, f, 8);
    CHECK(n == 3, "facts %d (the cut-off one is skipped)", n);
    CHECK(f[0].year == 1934 && !strcmp(f[0].text, "Türkiye'de Soyadı Kanunu kabul edildi."), "%d %s", f[0].year, f[0].text);
    CHECK(f[2].year == -44, "BC year %d", f[2].year);
    CHECK(strstr(f[2].text, "\"Tırnaklı\"") && strstr(f[2].text, "& ötesi") && strstr(f[2].text, " a harfli"),
          "escapes and glyph map: %s", f[2].text);
    CHECK(strlen(f[1].text) < KFB_DAILY_FACT, "long text bounded");
    for (int d = 0; d < 50; d++) {
        int i = kfb_daily_pick_fact(f, n, 20000 + d);
        CHECK(i == 0 || i == 2, "day %d picked the long one (%d)", d, i);
        CHECK(i == kfb_daily_pick_fact(f, n, 20000 + d), "stable");
    }
    CHECK(kfb_daily_pick_fact(f, 0, 1) == -1, "empty");
    /* a prefix cut inside a string */
    CHECK(kfb_daily_parse_onthisday(j, 40, f, 8) == 0, "tiny prefix");
    free(j);
}

static void songs(const char *dir)
{
    size_t len;
    char *j = slurp(dir, "apple_songs_tr.json", &len);
    kfb_song_t s[8];
    int n = kfb_daily_parse_songs(j, len, s, 8);
    CHECK(n == 4, "songs %d", n);
    CHECK(!strcmp(s[0].title, "Gidiyorum") && !strcmp(s[0].artist, "Sezen Aksu") && s[0].year == 2017 &&
              s[0].id == 1440000001u && s[0].rank == 1,
          "first %s %s %d %u", s[0].title, s[0].artist, s[0].year, (unsigned)s[0].id);
    CHECK(!strcmp(s[2].artist, "Tarkan & Friends") && !strcmp(s[2].title, "Şımarık (Remix)"), "%s / %s", s[2].artist,
          s[2].title);
    CHECK(s[3].rank == 4 && s[3].year == 2005, "rank after a skipped item %d", s[3].rank);
    CHECK(kfb_daily_parse_songs("{not json", 9, s, 8) == 0, "bad json");

    /* recent songs are skipped until everything was shown */
    uint32_t recent[KFB_DAILY_RECENT];
    int nr = 0;
    for (int d = 0; d < 4; d++) {
        int i = kfb_daily_pick_song(s, n, 30000 + d, recent, nr);
        for (int r = 0; r < nr; r++) {
            CHECK(recent[r] != s[i].id, "day %d repeats %u", d, (unsigned)s[i].id);
        }
        memmove(recent + 1, recent, sizeof(recent) - sizeof(recent[0]));
        recent[0] = s[i].id;
        nr++;
    }
    CHECK(kfb_daily_pick_song(s, n, 30010, recent, nr) >= 0, "all shown: still a song");
    free(j);
}

static void texts(void)
{
    for (int d = 0; d < 30; d++) {
        CHECK(kfb_daily_builtin_fact(d, true)[0] && kfb_daily_builtin_fact(d, false)[0], "builtin");
        CHECK(kfb_daily_fact_intro(d, true)[0] && kfb_daily_song_intro(d, 12, false)[0], "intro");
    }
    CHECK(strstr(kfb_daily_song_intro(5, 22, true), "Uyumadan"), "night line");
}

static void pet(void)
{
    kfb_pet_t p;
    kfb_pet_default(&p);
    CHECK(kfb_pet_mood(&p, 12, false) == KFB_PET_MOOD_HAPPY, "default happy");
    CHECK(kfb_pet_mood(&p, 23, false) == KFB_PET_MOOD_SLEEPY && kfb_pet_mood(&p, 6, true) == KFB_PET_MOOD_SLEEPY, "night");
    CHECK(kfb_pet_mood(&p, 12, true) == KFB_PET_MOOD_CURIOUS, "news -> curious");

    /* a week alone: never below the floors, mood gentle (not angry) */
    kfb_pet_elapse(&p, 24 * 30, 0.33f);   /* capped at 7 days */
    CHECK(p.happiness >= 25 && p.attention == 0 && p.energy >= 0, "floors %.1f %.1f %.1f", (double)p.happiness,
          (double)p.attention, (double)p.energy);
    kfb_pet_mood_t m = kfb_pet_mood(&p, 12, false);
    CHECK(m == KFB_PET_MOOD_SAD || m == KFB_PET_MOOD_SLEEPY, "lonely mood %d", m);

    /* one touch brings it back from sad */
    p.energy = 60;
    p.attention = 0;
    p.happiness = 40;
    CHECK(kfb_pet_mood(&p, 12, false) == KFB_PET_MOOD_SAD, "sad");
    kfb_pet_touch(&p, KFB_PET_TOUCH_HEAD, 1);
    CHECK(kfb_pet_mood(&p, 12, false) != KFB_PET_MOOD_SAD, "one touch helps");
    kfb_pet_touch(&p, KFB_PET_TOUCH_CHEEK, 2);
    kfb_pet_touch(&p, KFB_PET_TOUCH_BODY, 3);
    CHECK(kfb_pet_mood(&p, 12, false) == KFB_PET_MOOD_HAPPY, "three touches: happy (att %.0f)", (double)p.attention);

    /* poking too much: a little less happy, nothing else */
    float h = p.happiness, a = p.attention;
    kfb_pet_touch(&p, KFB_PET_TOUCH_NOSE, 9);
    CHECK(p.happiness == h - 3 && p.attention == a, "huff");

    /* a night recharges energy; low energy by day -> sleepy */
    p.energy = 10;
    CHECK(kfb_pet_mood(&p, 14, false) == KFB_PET_MOOD_SLEEPY, "tired");
    kfb_pet_elapse(&p, 8, 1.0f);
    CHECK(p.energy >= 100 - 0.01f, "rested %.1f", (double)p.energy);
    kfb_pet_elapse(&p, 0, 0);
    kfb_pet_elapse(&p, -5, 0);
    CHECK(p.energy >= 100 - 0.01f, "no-op");
    for (int i = 0; i < 200; i++) {
        kfb_pet_touch(&p, KFB_PET_TOUCH_CHEEK, 1);
    }
    CHECK(p.happiness <= 100 && p.attention <= 100, "ceiling");
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "data";
    facts(dir);
    songs(dir);
    texts();
    pet();
    printf("test_daily: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
