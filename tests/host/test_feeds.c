/* Host tests for the gold / currency and news parsers. Run: tests/host/run.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kfb_mk_data.h"
#include "kfb_news_data.h"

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
#define NEAR(a, b) ((a) - (b) < 0.001 && (b) - (a) < 0.001)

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

static void market(const char *dir)
{
    size_t len;
    kfb_market_t m;
    char *j = slurp(dir, "truncgil_v4.json", &len);
    CHECK(kfb_mk_parse(j, len, &m), "v4");
    CHECK(m.p[KFB_MK_GRAM].ok && NEAR(m.p[KFB_MK_GRAM].buy, 6125.34) && NEAR(m.p[KFB_MK_GRAM].sell, 6126.37), "gram");
    CHECK(NEAR(m.p[KFB_MK_REPUBLIC].sell, 41661.95) && NEAR(m.p[KFB_MK_USD].sell, 45.9027), "republic/usd");
    CHECK(m.p[KFB_MK_GBP].ok && m.p[KFB_MK_EUR].change_pct < 0, "gbp/eur");
    CHECK(m.source_time == 1795126445, "time %lld", (long long)m.source_time);   /* 2026-11-20 01:14:05 +03 */
    free(j);

    j = slurp(dir, "truncgil_old.json", &len);
    CHECK(kfb_mk_parse(j, len, &m), "old");
    CHECK(NEAR(m.p[KFB_MK_QUARTER].buy, 336.19) && NEAR(m.p[KFB_MK_REPUBLIC].sell, 1413.0), "old values");
    CHECK(NEAR(m.p[KFB_MK_USD].change_pct, -0.12f) && !m.p[KFB_MK_EUR].ok, "old usd / no eur");
    free(j);

    const char *rates = "{\"Rates\":{\"USD\":{\"Buying\":\"45,10\",\"Selling\":\"45,20\"}}}";
    CHECK(kfb_mk_parse(rates, strlen(rates), &m) && NEAR(m.p[KFB_MK_USD].sell, 45.2), "rates layout");
    const char *bad[] = {"[]", "{}", "{\"USD\":{\"Buying\":0,\"Selling\":0}}", "html"};
    for (int i = 0; i < 4; i++) {
        CHECK(!kfb_mk_parse(bad[i], strlen(bad[i]), &m), "bad %d", i);
    }

    char b[32];
    kfb_mk_format(6125.34, 2, true, b, sizeof(b));
    CHECK(!strcmp(b, "6.125,34"), "fmt tr %s", b);
    kfb_mk_format(41661.95, 0, true, b, sizeof(b));
    CHECK(!strcmp(b, "41.662"), "fmt 0 %s", b);
    kfb_mk_format(1234567.5, 2, false, b, sizeof(b));
    CHECK(!strcmp(b, "1,234,567.50"), "fmt en %s", b);
    kfb_mk_format(45.9027, 2, true, b, sizeof(b));
    CHECK(!strcmp(b, "45,90"), "fmt usd %s", b);
    kfb_mk_format(-0.5, 2, true, b, sizeof(b));
    CHECK(!strcmp(b, "-0,50"), "fmt neg %s", b);
    kfb_mk_format(999.999, 2, true, b, sizeof(b));
    CHECK(!strcmp(b, "1.000,00"), "fmt round %s", b);
}

static void news(const char *dir)
{
    size_t len;
    kfb_news_item_t it[40];
    char *x = slurp(dir, "rss_aa.xml", &len);
    int n = kfb_rss_parse(x, len, 0, it, 40);
    CHECK(n == 3, "aa items %d (cut-off item skipped)", n);
    CHECK(!strcmp(it[0].title, "Bakan açıkladı: \"Yeni dönem\" başlıyor"), "entities '%s'", it[0].title);
    CHECK(it[0].pub == 1795124712, "date +0300 %lld", (long long)it[0].pub);
    CHECK(!strcmp(it[1].title, "İstanbul'da \"kar\" uyarısı – 3 gün sürecek…"), "cdata/quotes '%s'", it[1].title);
    CHECK(it[1].pub == 1795123800, "date GMT %lld", (long long)it[1].pub);
    CHECK(!strcmp(it[2].title, "Kağıt fiyatları ve Türk lirası & dolar"), "double escape / emoji / â '%s'", it[2].title);
    free(x);

    x = slurp(dir, "rss_bbc.xml", &len);
    int m = kfb_rss_parse(x, len, 1, it + n, 40 - n);
    CHECK(m == 3 && it[n].src == 1, "bbc items %d", m);
    CHECK(strlen(it[n + 2].title) <= KFB_NEWS_TITLE - 1 && strstr(it[n + 2].title, "…"), "long title cut '%s'",
          it[n + 2].title);
    free(x);
    n += m;
    int k = kfb_news_merge(it, n);
    CHECK(k == 5, "merged %d (one duplicate)", k);
    for (int i = 1; i < k; i++) {
        CHECK(it[i - 1].pub >= it[i].pub, "order %d", i);
    }
    CHECK(!strncmp(it[0].title, "Dünya", 6) && !strncmp(it[1].title, "Bakan", 5), "newest first");

    x = slurp(dir, "atom.xml", &len);
    n = kfb_rss_parse(x, len, 2, it, 40);
    CHECK(n == 2 && !strcmp(it[0].title, "Atom başlığı") && it[0].pub == 1795125600 && it[1].pub == 1795118400,
          "atom %d %lld %lld", n, (long long)it[0].pub, (long long)it[1].pub);
    free(x);

    CHECK(kfb_rss_parse_date("Fri, 20 Nov 2026 10:00 +0300") == 1795158000, "no seconds");
    CHECK(kfb_rss_parse_date("2026-11-20T10:00:00.123Z") == 1795168800, "iso fraction");
    CHECK(kfb_rss_parse_date("yarın") == 0, "garbage");
    char t[64] = "  çok   boşluklu\n\tbaşlık  ";
    kfb_text_clean(t, sizeof(t));
    CHECK(!strcmp(t, "çok boşluklu başlık"), "spaces '%s'", t);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "data";
    market(dir);
    news(dir);
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
