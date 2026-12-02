#include "kfb_news_data.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kfb_tz.h"

/* ---------------- small bounded string helpers ---------------- */

static const char *find(const char *p, const char *end, const char *needle)
{
    size_t n = strlen(needle);
    for (; p + n <= end; p++) {
        if (*p == *needle && memcmp(p, needle, n) == 0) {
            return p;
        }
    }
    return NULL;
}

/* Content of the first <tag ...>...</tag> inside [p, end). */
static bool element(const char *p, const char *end, const char *tag, const char **c0, const char **c1)
{
    char open[24], close[28];
    snprintf(open, sizeof(open), "<%s", tag);
    snprintf(close, sizeof(close), "</%s>", tag);
    size_t ol = strlen(open);
    for (const char *s = find(p, end, open); s; s = find(s + 1, end, open)) {
        char after = s + ol < end ? s[ol] : 0;
        if (after != '>' && after != ' ' && after != '\t' && after != '\n' && after != '\r') {
            continue;   /* <titleX>: another element */
        }
        const char *gt = find(s, end, ">");
        if (!gt) {
            return false;
        }
        if (gt[-1] == '/') {
            continue;   /* <title/> */
        }
        const char *e = find(gt + 1, end, close);
        if (!e) {
            return false;
        }
        *c0 = gt + 1;
        *c1 = e;
        return true;
    }
    return false;
}

/* ---------------- text cleaning ---------------- */

static void put_utf8(char **o, uint32_t cp)
{
    char *p = *o;
    if (cp < 0x80) {
        *p++ = (char)cp;
    } else if (cp < 0x800) {
        *p++ = (char)(0xC0 | (cp >> 6));
        *p++ = (char)(0x80 | (cp & 0x3F));
    } else {
        *p++ = (char)(0xE0 | (cp >> 12));
        *p++ = (char)(0x80 | ((cp >> 6) & 0x3F));
        *p++ = (char)(0x80 | (cp & 0x3F));
    }
    *o = p;
}

/* Decodes &...; entities in place. Output never grows (an entity is at
 * least as long as its UTF-8 form). */
static void decode_entities(char *s)
{
    char *o = s;
    for (char *p = s; *p;) {
        if (*p != '&') {
            *o++ = *p++;
            continue;
        }
        char *semi = strchr(p, ';');
        if (!semi || semi - p > 10) {
            *o++ = *p++;
            continue;
        }
        size_t n = (size_t)(semi - p - 1);
        const char *name = p + 1;
        uint32_t cp = 0;
        if (n >= 2 && name[0] == '#') {
            cp = (name[1] == 'x' || name[1] == 'X') ? (uint32_t)strtoul(name + 2, NULL, 16)
                                                    : (uint32_t)strtoul(name + 1, NULL, 10);
        } else if (n == 3 && !strncmp(name, "amp", 3)) {
            cp = '&';
        } else if (n == 2 && !strncmp(name, "lt", 2)) {
            cp = '<';
        } else if (n == 2 && !strncmp(name, "gt", 2)) {
            cp = '>';
        } else if (n == 4 && !strncmp(name, "quot", 4)) {
            cp = '"';
        } else if (n == 4 && !strncmp(name, "apos", 4)) {
            cp = '\'';
        } else if (n == 4 && !strncmp(name, "nbsp", 4)) {
            cp = ' ';
        } else if (n == 5 && !strncmp(name, "rsquo", 5)) {
            cp = 0x2019;
        } else if (n == 5 && !strncmp(name, "lsquo", 5)) {
            cp = 0x2018;
        } else if (n == 5 && !strncmp(name, "rdquo", 5)) {
            cp = 0x201D;
        } else if (n == 5 && !strncmp(name, "ldquo", 5)) {
            cp = 0x201C;
        } else if (n == 5 && !strncmp(name, "ndash", 5)) {
            cp = 0x2013;
        } else if (n == 5 && !strncmp(name, "mdash", 5)) {
            cp = 0x2014;
        } else if (n == 6 && !strncmp(name, "hellip", 6)) {
            cp = 0x2026;
        }
        if (cp == 0 || cp > 0xFFFF) {
            *o++ = *p++;   /* unknown: keep as text */
            continue;
        }
        put_utf8(&o, cp);
        p = semi + 1;
    }
    *o = '\0';
}

static uint32_t next_cp(const unsigned char **pp)
{
    const unsigned char *p = *pp;
    uint32_t cp;
    int extra;
    if (p[0] < 0x80) {
        cp = p[0];
        extra = 0;
    } else if ((p[0] & 0xE0) == 0xC0) {
        cp = p[0] & 0x1F;
        extra = 1;
    } else if ((p[0] & 0xF0) == 0xE0) {
        cp = p[0] & 0x0F;
        extra = 2;
    } else if ((p[0] & 0xF8) == 0xF0) {
        cp = p[0] & 0x07;
        extra = 3;
    } else {
        *pp = p + 1;
        return 0xFFFD;
    }
    for (int i = 1; i <= extra; i++) {
        if ((p[i] & 0xC0) != 0x80) {
            *pp = p + i;
            return 0xFFFD;
        }
        cp = (cp << 6) | (p[i] & 0x3F);
    }
    *pp = p + 1 + extra;
    return cp;
}

/* Glyphs of kfb_font_ui_14/18: ASCII, Turkish letters, ° · – … */
static uint32_t map_cp(uint32_t cp, const char **ascii)
{
    *ascii = NULL;
    if (cp >= 0x20 && cp < 0x7F) {
        return cp;
    }
    switch (cp) {
    case 0xC7: case 0xD6: case 0xDC: case 0xE7: case 0xF6: case 0xFC:   /* Ç Ö Ü ç ö ü */
    case 0x11E: case 0x11F: case 0x130: case 0x131: case 0x15E: case 0x15F:
    case 0xB0: case 0xB7: case 0x2013: case 0x2026:
        return cp;
    case '\t': case '\n': case '\r': case 0xA0: case 0x2009: case 0x200A: case 0x202F:
        return ' ';
    case 0x2018: case 0x2019: case 0x201A: case 0x2032:
        return '\'';
    case 0x201C: case 0x201D: case 0x201E: case 0xAB: case 0xBB:
        return '"';
    case 0x2014: case 0x2012: case 0x2015: case 0x2212:
        return 0x2013;
    case 0xE0: case 0xE1: case 0xE2: case 0xE3: case 0xE4: case 0xE5:
        return 'a';
    case 0xC0: case 0xC1: case 0xC2: case 0xC3: case 0xC4: case 0xC5:
        return 'A';
    case 0xE8: case 0xE9: case 0xEA: case 0xEB:
        return 'e';
    case 0xC8: case 0xC9: case 0xCA: case 0xCB:
        return 'E';
    case 0xEC: case 0xED: case 0xEE: case 0xEF:
        return 'i';
    case 0xCC: case 0xCD: case 0xCE: case 0xCF:
        return 'I';
    case 0xF2: case 0xF3: case 0xF4: case 0xF5:
        return 'o';
    case 0xD2: case 0xD3: case 0xD4: case 0xD5:
        return 'O';
    case 0xF9: case 0xFA: case 0xFB:
        return 'u';
    case 0xD9: case 0xDA: case 0xDB:
        return 'U';
    case 0xF1:
        return 'n';
    case 0xD1:
        return 'N';
    case 0xDF:
        *ascii = "ss";
        return 0;
    case 0x20AC:
        *ascii = "EUR";
        return 0;
    default:
        return 0;   /* emoji, other scripts: dropped */
    }
}

void kfb_text_clean(char *s, size_t max)
{
    /* 1. CDATA markers and tags. */
    char *o = s;
    for (char *p = s; *p;) {
        if (!strncmp(p, "<![CDATA[", 9)) {
            p += 9;
        } else if (!strncmp(p, "]]>", 3)) {
            p += 3;
        } else if (*p == '<') {
            char *gt = strchr(p, '>');
            p = gt ? gt + 1 : p + strlen(p);
            *o++ = ' ';
        } else {
            *o++ = *p++;
        }
    }
    *o = '\0';
    /* 2. Entities, twice for feeds that escape them again (&amp;quot;). */
    decode_entities(s);
    if (strchr(s, '&')) {
        decode_entities(s);
    }
    /* 3. Glyph mapping and whitespace, written back in place. Mapped output
     * is never longer than the input character, except "ss"/"EUR". */
    char *buf = malloc(strlen(s) * 2 + 4);
    if (!buf) {
        return;
    }
    char *w = buf;
    bool space = true;   /* drops leading spaces */
    for (const unsigned char *p = (const unsigned char *)s; *p;) {
        const char *ascii;
        uint32_t cp = map_cp(next_cp(&p), &ascii);
        if (ascii) {
            size_t n = strlen(ascii);
            memcpy(w, ascii, n);
            w += n;
            space = false;
        } else if (cp == ' ') {
            if (!space) {
                *w++ = ' ';
                space = true;
            }
        } else if (cp) {
            put_utf8(&w, cp);
            space = false;
        }
    }
    while (w > buf && w[-1] == ' ') {
        w--;
    }
    *w = '\0';
    /* 4. Cut at a character boundary, with an ellipsis. */
    size_t len = (size_t)(w - buf);
    if (len >= max) {
        size_t cut = max - 4;   /* room for "…" (3 bytes) and NUL */
        while (cut > 0 && ((unsigned char)buf[cut] & 0xC0) == 0x80) {
            cut--;
        }
        while (cut > 0 && buf[cut - 1] == ' ') {
            cut--;
        }
        memcpy(buf + cut, "\xE2\x80\xA6", 4);
        len = cut + 3;
    }
    /* s is at least as long as buf here except for the "ss"/"EUR" cases,
     * and never shorter than what fits in max: copy only what exists. */
    size_t room = strlen(s);
    if (len > room) {
        len = room;
        while (len > 0 && ((unsigned char)buf[len] & 0xC0) == 0x80) {
            len--;
        }
    }
    memcpy(s, buf, len);
    s[len] = '\0';
    free(buf);
}

/* ---------------- dates ---------------- */

static int month_of(const char *m)
{
    static const char *const names[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    for (int i = 0; i < 12; i++) {
        if (!strncasecmp(m, names[i], 3)) {
            return i + 1;
        }
    }
    return 0;
}

static int zone_minutes(const char *z)
{
    while (*z == ' ') {
        z++;
    }
    if (*z == '+' || *z == '-') {
        int sign = *z == '-' ? -1 : 1;
        int hh = 0, mm = 0;
        if (isdigit((unsigned char)z[1]) && isdigit((unsigned char)z[2])) {
            hh = (z[1] - '0') * 10 + (z[2] - '0');
            const char *m = z + 3;
            if (*m == ':') {
                m++;
            }
            if (isdigit((unsigned char)m[0]) && isdigit((unsigned char)m[1])) {
                mm = (m[0] - '0') * 10 + (m[1] - '0');
            }
        }
        return sign * (hh * 60 + mm);
    }
    if (!strncmp(z, "EEST", 4) || !strncmp(z, "TRT", 3)) {
        return 180;
    }
    if (!strncmp(z, "CEST", 4)) {
        return 120;
    }
    if (!strncmp(z, "CET", 3) || !strncmp(z, "BST", 3)) {
        return 60;
    }
    return 0;   /* GMT, UT, UTC, Z, unknown */
}

int64_t kfb_rss_parse_date(const char *s)
{
    while (*s == ' ' || *s == '\n' || *s == '\t' || *s == '\r') {
        s++;
    }
    int y, mo = 0, d, h, mi, sec = 0;
    char mon[4] = "";
    const char *zone = NULL;
    if (isdigit((unsigned char)s[0]) && s[4] == '-') {
        /* ISO 8601 */
        int n = 0;
        if (sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d%n", &y, &mo, &d, &h, &mi, &sec, &n) >= 5) {
            const char *z = s + (n ? n : 16);
            if (*z == '.') {   /* fraction */
                while (isdigit((unsigned char)*++z)) {
                }
            }
            zone = z;
        } else {
            return 0;
        }
    } else {
        /* RFC 822: optional "Fri, " */
        const char *p = strchr(s, ',');
        p = p ? p + 1 : s;
        int n = 0;
        if (sscanf(p, " %d %3s %d %d:%d:%d%n", &d, mon, &y, &h, &mi, &sec, &n) < 6) {
            n = 0;
            if (sscanf(p, " %d %3s %d %d:%d%n", &d, mon, &y, &h, &mi, &n) < 5) {
                return 0;
            }
        }
        mo = month_of(mon);
        if (y < 100) {
            y += 2000;
        }
        zone = p + n;
    }
    if (mo < 1 || mo > 12 || d < 1 || d > 31 || y < 1990 || y > 2200) {
        return 0;
    }
    int64_t t = (int64_t)kfb_days_from_civil(y, mo, d) * 86400 + h * 3600 + mi * 60 + sec;
    return t - (int64_t)zone_minutes(zone) * 60;
}

/* ---------------- items ---------------- */

int kfb_rss_parse(const char *xml, size_t len, uint8_t src, kfb_news_item_t *out, int max)
{
    const char *end = xml + len;
    const char *tag = find(xml, end, "<item") ? "item" : "entry";   /* RSS or Atom */
    char open[8], close[10];
    snprintf(open, sizeof(open), "<%s", tag);
    snprintf(close, sizeof(close), "</%s>", tag);
    int n = 0;
    const char *p = xml;
    while (n < max) {
        const char *s = find(p, end, open);
        if (!s) {
            break;
        }
        char after = s + strlen(open) < end ? s[strlen(open)] : 0;
        if (after != '>' && after != ' ' && after != '\n' && after != '\r' && after != '\t') {
            p = s + 1;   /* <items>, <entryX> */
            continue;
        }
        const char *e = find(s, end, close);
        if (!e) {
            break;       /* cut off at the end of a prefix */
        }
        const char *t0, *t1;
        if (element(s, e, "title", &t0, &t1) && t1 > t0) {
            kfb_news_item_t *it = &out[n];
            memset(it, 0, sizeof(*it));
            size_t tl = (size_t)(t1 - t0);
            char *tmp = malloc(tl + 1);
            if (tmp) {
                memcpy(tmp, t0, tl);
                tmp[tl] = '\0';
                kfb_text_clean(tmp, KFB_NEWS_TITLE);
                snprintf(it->title, sizeof(it->title), "%s", tmp);
                free(tmp);
            }
            const char *d0, *d1;
            if (element(s, e, "pubDate", &d0, &d1) || element(s, e, "dc:date", &d0, &d1) ||
                element(s, e, "published", &d0, &d1) || element(s, e, "updated", &d0, &d1)) {
                char date[64];
                size_t dl = (size_t)(d1 - d0) < sizeof(date) - 1 ? (size_t)(d1 - d0) : sizeof(date) - 1;
                memcpy(date, d0, dl);
                date[dl] = '\0';
                it->pub = kfb_rss_parse_date(date);
            }
            it->src = src;
            if (it->title[0]) {
                n++;
            }
        }
        p = e + strlen(close);
    }
    return n;
}

static int by_time_desc(const void *a, const void *b)
{
    const kfb_news_item_t *x = a, *y = b;
    return (x->pub < y->pub) - (x->pub > y->pub);
}

int kfb_news_merge(kfb_news_item_t *items, int n)
{
    qsort(items, (size_t)n, sizeof(items[0]), by_time_desc);
    int w = 0;
    for (int i = 0; i < n && w < KFB_NEWS_MAX; i++) {
        bool dup = false;
        for (int j = 0; j < w; j++) {
            if (!strcmp(items[j].title, items[i].title)) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            if (w != i) {
                items[w] = items[i];
            }
            w++;
        }
    }
    return w;
}
