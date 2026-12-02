#include "kfb_daily_data.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "kfb_news_data.h"   /* kfb_text_clean */

/* ---------------- JSON string scanning (for document prefixes) ---------------- */

static void put_utf8(char **o, char *end, uint32_t cp)
{
    char b[4];
    int n;
    if (cp < 0x80) {
        b[0] = (char)cp;
        n = 1;
    } else if (cp < 0x800) {
        b[0] = (char)(0xC0 | (cp >> 6));
        b[1] = (char)(0x80 | (cp & 0x3F));
        n = 2;
    } else if (cp < 0x10000) {
        b[0] = (char)(0xE0 | (cp >> 12));
        b[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        b[2] = (char)(0x80 | (cp & 0x3F));
        n = 3;
    } else {
        b[0] = (char)(0xF0 | (cp >> 18));
        b[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        b[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        b[3] = (char)(0x80 | (cp & 0x3F));
        n = 4;
    }
    if (*o + n < end) {
        memcpy(*o, b, (size_t)n);
        *o += n;
    }
}

static uint32_t hex4(const char *p)
{
    char h[5] = {p[0], p[1], p[2], p[3], 0};
    return (uint32_t)strtoul(h, NULL, 16);
}

/* Decodes the JSON string starting after the opening quote at p. Returns
 * the position after the closing quote, or NULL if it runs past end. */
static const char *json_string(const char *p, const char *end, char *out, size_t cap)
{
    char *o = out, *oe = out + cap - 1;
    while (p < end && *p != '"') {
        if (*p == '\\' && p + 1 < end) {
            char c = p[1];
            p += 2;
            if (c == 'u' && p + 4 <= end) {
                uint32_t cp = hex4(p);
                p += 4;
                if (cp >= 0xD800 && cp < 0xDC00 && p + 6 <= end && p[0] == '\\' && p[1] == 'u') {
                    uint32_t lo = hex4(p + 2);
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    p += 6;
                }
                put_utf8(&o, oe, cp);
            } else {
                char m = c == 'n' || c == 't' || c == 'r' ? ' ' : c == 'b' || c == 'f' ? ' ' : c;
                if (o < oe) {
                    *o++ = m;
                }
            }
        } else {
            if (o < oe) {
                *o++ = *p;
            }
            p++;
        }
    }
    *o = '\0';
    return p < end ? p + 1 : NULL;
}

static const char *find(const char *p, const char *end, const char *needle)
{
    size_t n = strlen(needle);
    for (; p + n <= end; p++) {
        if (*p == *needle && !memcmp(p, needle, n)) {
            return p;
        }
    }
    return NULL;
}

static const char *skip_ws(const char *p, const char *end)
{
    while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) {
        p++;
    }
    return p;
}

/* Skips a JSON string body (after the opening quote). */
static const char *skip_string(const char *p, const char *end)
{
    while (p < end && *p != '"') {
        p += (*p == '\\') ? 2 : 1;
    }
    return p < end ? p + 1 : NULL;
}

/* A small streaming scan of "selected":[{...},{...}] that only looks at the
 * keys of each event object (depth 1): "text" and "year". Nested objects
 * (the pages, with their own "text" keys) are skipped. Works on a prefix. */
int kfb_daily_parse_onthisday(const char *json, size_t len, kfb_fact_t *out, int max)
{
    const char *end = json + len;
    const char *p = find(json, end, "\"selected\"");
    if (!p) {
        return 0;
    }
    p = skip_ws(p + 10, end);
    if (p >= end || *p != ':') {
        return 0;
    }
    p = skip_ws(p + 1, end);
    if (p >= end || *p != '[') {
        return 0;
    }
    p++;
    char *buf = malloc(1024);
    if (!buf) {
        return 0;
    }
    int n = 0, depth = 0;
    bool have_text = false, have_year = false, expect_key = false;
    int year = 0;
    while (p < end && n < max) {
        char c = *p;
        if (c == '"') {
            const char *str = p + 1;
            const char *after = skip_string(str, end);
            if (!after) {
                break;   /* cut inside a string */
            }
            if (depth == 1 && expect_key) {
                const char *v = skip_ws(after, end);
                if (v < end && *v == ':') {
                    v = skip_ws(v + 1, end);
                    size_t kl = (size_t)(after - 1 - str);
                    if (kl == 4 && !memcmp(str, "text", 4) && v < end && *v == '"') {
                        const char *ve = json_string(v + 1, end, buf, 1024);
                        if (!ve) {
                            break;
                        }
                        have_text = true;
                        after = ve;
                    } else if (kl == 4 && !memcmp(str, "year", 4)) {
                        char *e2;
                        long y = strtol(v, &e2, 10);
                        if (e2 > v && e2 < end) {
                            year = (int)y;
                            have_year = true;
                            after = e2;
                        }
                    } else {
                        after = v;   /* value follows: not a key */
                    }
                    expect_key = false;
                }
            }
            p = after;
            continue;
        }
        if (c == '{' || c == '[') {
            depth++;
            if (depth == 1) {
                have_text = have_year = false;
                year = 0;
            }
            expect_key = c == '{' && depth == 1;
        } else if (c == '}' || c == ']') {
            if (depth == 0) {
                break;   /* end of "selected" */
            }
            if (depth == 1 && c == '}' && have_text && have_year && year != 0) {
                kfb_text_clean(buf, KFB_DAILY_FACT);
                if (buf[0]) {
                    out[n].year = (int16_t)year;
                    snprintf(out[n].text, sizeof(out[n].text), "%s", buf);
                    n++;
                }
            }
            depth--;
        } else if (c == ',' && depth == 1) {
            expect_key = true;
        }
        p++;
    }
    free(buf);
    return n;
}

int kfb_daily_parse_songs(const char *json, size_t len, kfb_song_t *out, int max)
{
    cJSON *root = cJSON_ParseWithLength(json, len);
    const cJSON *feed = cJSON_GetObjectItemCaseSensitive(root, "feed");
    const cJSON *res = cJSON_GetObjectItemCaseSensitive(feed, "results");
    int n = 0;
    const cJSON *it;
    cJSON_ArrayForEach(it, res)
    {
        if (n >= max) {
            break;
        }
        const cJSON *name = cJSON_GetObjectItemCaseSensitive(it, "name");
        const cJSON *artist = cJSON_GetObjectItemCaseSensitive(it, "artistName");
        if (!cJSON_IsString(name) || !cJSON_IsString(artist)) {
            continue;
        }
        kfb_song_t *s = &out[n];
        memset(s, 0, sizeof(*s));
        char tmp[160];
        snprintf(tmp, sizeof(tmp), "%s", name->valuestring);
        kfb_text_clean(tmp, sizeof(s->title));
        snprintf(s->title, sizeof(s->title), "%.*s", (int)sizeof(s->title) - 1, tmp);
        snprintf(tmp, sizeof(tmp), "%s", artist->valuestring);
        kfb_text_clean(tmp, sizeof(s->artist));
        snprintf(s->artist, sizeof(s->artist), "%.*s", (int)sizeof(s->artist) - 1, tmp);
        const cJSON *rd = cJSON_GetObjectItemCaseSensitive(it, "releaseDate");
        if (cJSON_IsString(rd)) {
            s->year = (int16_t)atoi(rd->valuestring);
        }
        const cJSON *id = cJSON_GetObjectItemCaseSensitive(it, "id");
        s->id = cJSON_IsString(id) ? (uint32_t)strtoul(id->valuestring, NULL, 10) : (uint32_t)(n + 1);
        s->rank = (uint8_t)(n + 1);
        if (s->title[0]) {
            n++;
        }
    }
    cJSON_Delete(root);
    return n;
}

/* ---------------- choosing ---------------- */

static uint32_t mix(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

int kfb_daily_pick_fact(const kfb_fact_t *f, int n, int32_t day)
{
    if (n <= 0) {
        return -1;
    }
    int start = (int)(mix((uint32_t)day) % (uint32_t)n);
    for (int k = 0; k < n; k++) {   /* first short one from a day-dependent start */
        int i = (start + k) % n;
        if (strlen(f[i].text) <= 160) {
            return i;
        }
    }
    return start;
}

int kfb_daily_pick_song(const kfb_song_t *s, int n, int32_t day, const uint32_t *recent, int n_recent)
{
    if (n <= 0) {
        return -1;
    }
    int start = (int)(mix((uint32_t)day * 31u + 7u) % (uint32_t)n);
    for (int k = 0; k < n; k++) {
        int i = (start + k) % n;
        bool shown = false;
        for (int r = 0; r < n_recent; r++) {
            shown |= recent[r] == s[i].id;
        }
        if (!shown) {
            return i;
        }
    }
    return start;   /* everything shown recently: repeat */
}

/* ---------------- offline facts and Kanguru's lines ---------------- */

static const char *const k_facts_tr[] = {
    "Kanguru yavrusuna \"joey\" denir; doğduğunda yaklaşık bir fasulye tanesi kadardır.",
    "Kangurular geri geri yürüyemez; kuyrukları ve büyük ayakları buna izin vermez.",
    "Kırmızı kanguru, yaşayan en büyük keseli hayvandır.",
    "Kangurular zıplarken uzun kuyruklarını denge için kullanır.",
    "Bir kanguru tek sıçrayışta birkaç metre yol alabilir.",
    "Kanguru yavruları ilk aylarını annelerinin kesesinde geçirir.",
    "Kanguru sürüsüne İngilizcede \"mob\" denir.",
    "Kangurular yalnızca Avustralya ve çevresindeki adalarda doğal olarak yaşar.",
};
static const char *const k_facts_en[] = {
    "A baby kangaroo is called a joey; at birth it is about the size of a bean.",
    "Kangaroos can't easily walk backwards: their tail and big feet get in the way.",
    "The red kangaroo is the largest living marsupial.",
    "Kangaroos use their long tail for balance when they hop.",
    "A kangaroo can cover several metres in a single hop.",
    "Joeys spend their first months in their mother's pouch.",
    "A group of kangaroos is called a mob.",
    "Kangaroos live wild only in Australia and nearby islands.",
};

const char *kfb_daily_builtin_fact(int32_t day, bool tr)
{
    size_t n = sizeof(k_facts_tr) / sizeof(k_facts_tr[0]);
    size_t i = mix((uint32_t)day) % n;
    return tr ? k_facts_tr[i] : k_facts_en[i];
}

const char *kfb_daily_fact_intro(int32_t day, bool tr)
{
    static const char *const t[] = {"Biliyor muydun?", "Tarihte bugün…", "Bugün öğrendiğim şey:", "Kulağıma çalınan bilgi:"};
    static const char *const e[] = {"Did you know?", "On this day…", "Something I learned today:", "A little fact for you:"};
    size_t i = (size_t)((uint32_t)day % 4u);
    return tr ? t[i] : e[i];
}

const char *kfb_daily_song_intro(int32_t day, int hour, bool tr)
{
    if (hour >= 21 || hour < 6) {
        return tr ? "Uyumadan önce bir şarkı…" : "A song before sleep…";
    }
    static const char *const t[] = {"Bugün bunu mırıldanıyorum!", "Kulaklarım bu şarkıda!", "Türkiye bugün bunu dinliyor:",
                                    "Zıplamalık bir şarkı!"};
    static const char *const e[] = {"I'm humming this today!", "My ears are on this one!", "Türkiye is listening to:",
                                    "A song worth hopping to!"};
    size_t i = (size_t)(((uint32_t)day / 3u) % 4u);
    return tr ? t[i] : e[i];
}
