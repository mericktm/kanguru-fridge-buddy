/* Host tests for the stock symbols and the two source formats.
 * The JSON samples follow the documented shapes (Yahoo chart v8, oanor
 * /v1/quote); they are not captured responses: check on the device.
 * Run: tests/host/run.sh */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "kfb_st_data.h"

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

static void symbols(void)
{
    char s[KFB_ST_SYM_LEN];
    CHECK(kfb_st_normalize(" thyao ", s, sizeof(s)) && !strcmp(s, "THYAO"), "trim + upper");
    CHECK(kfb_st_normalize("ASELS.IS", s, sizeof(s)) && !strcmp(s, "ASELS"), ".IS dropped");
    CHECK(kfb_st_normalize("asels.is", s, sizeof(s)) && !strcmp(s, "ASELS"), ".is dropped");
    CHECK(!kfb_st_normalize("A", s, sizeof(s)), "too short");
    CHECK(!kfb_st_normalize("THY AO", s, sizeof(s)), "space inside");
    CHECK(!kfb_st_normalize("THYAO.L", s, sizeof(s)), "other suffix");
    CHECK(!kfb_st_normalize("ABCDEFGHI", s, sizeof(s)), "too long");
    CHECK(!kfb_st_normalize("TH/AO", s, sizeof(s)), "slash");
    CHECK(!kfb_st_normalize("ÇELİK", s, sizeof(s)), "non-ASCII");

    char list[KFB_ST_MAX][KFB_ST_SYM_LEN];
    int bad = -1;
    int n = kfb_st_parse_list("thyao, ASELS;bimas, garan", list, KFB_ST_MAX, &bad);
    CHECK(n == 3 && !strcmp(list[0], "THYAO") && !strcmp(list[2], "BIMAS") && bad == 0, "three kept (%d)", n);
    n = kfb_st_parse_list("THYAO,thyao, x ,,ASELS", list, KFB_ST_MAX, &bad);
    CHECK(n == 2 && bad == 1, "duplicate and bad dropped (%d, %d)", n, bad);
    n = kfb_st_parse_list("", list, KFB_ST_MAX, &bad);
    CHECK(n == 0 && bad == 0, "empty");
    char joined[40];
    n = kfb_st_parse_list("THYAO,ASELS", list, KFB_ST_MAX, NULL);
    kfb_st_join(list, n, joined, sizeof(joined));
    CHECK(!strcmp(joined, "THYAO,ASELS"), "join");
}

static void yahoo(void)
{
    const char *j =
        "{\"chart\":{\"result\":[{\"meta\":{\"currency\":\"TRY\",\"symbol\":\"THYAO.IS\",\"regularMarketPrice\":302.25,"
        "\"chartPreviousClose\":298.5,\"regularMarketTime\":1795964400},"
        "\"timestamp\":[1795935600,1795936500,1795937400,1795938300],"
        "\"indicators\":{\"quote\":[{\"close\":[299.0,null,301.5,302.25]}]}}],\"error\":null}}";
    kfb_stock_t s = {0};
    CHECK(kfb_st_parse_yahoo(j, strlen(j), &s), "parsed");
    CHECK(s.ok && fabs(s.price - 302.25) < 1e-9 && fabs(s.prev_close - 298.5) < 1e-9, "price %.2f", s.price);
    CHECK(fabsf(s.change_pct - 1.2563f) < 0.001f, "change %.4f", s.change_pct);
    CHECK(s.market_time == 1795964400, "time");
    CHECK(s.n == 3 && fabsf(s.pts[1] - 301.5f) < 1e-4f, "nulls skipped (%u)", s.n);

    /* a long series is thinned to KFB_ST_POINTS, ends kept */
    char big[8192];
    int k = snprintf(big, sizeof(big),
                     "{\"chart\":{\"result\":[{\"meta\":{\"regularMarketPrice\":10,\"previousClose\":9},"
                     "\"indicators\":{\"quote\":[{\"close\":[");
    for (int i = 0; i < 100; i++) {
        k += snprintf(big + k, sizeof(big) - k, "%s%d", i ? "," : "", i);
    }
    snprintf(big + k, sizeof(big) - k, "]}]}}]}}");
    memset(&s, 0, sizeof(s));
    CHECK(kfb_st_parse_yahoo(big, strlen(big), &s), "big parsed");
    CHECK(s.n == KFB_ST_POINTS && s.pts[0] == 0.0f && s.pts[KFB_ST_POINTS - 1] == 99.0f, "thinned (%u, %.0f)", s.n,
          s.pts[KFB_ST_POINTS - 1]);
    CHECK(fabs(s.prev_close - 9) < 1e-9, "previousClose fallback");

    const char *err = "{\"chart\":{\"result\":null,\"error\":{\"code\":\"Not Found\",\"description\":\"No data found\"}}}";
    memset(&s, 0, sizeof(s));
    CHECK(!kfb_st_parse_yahoo(err, strlen(err), &s) && !s.ok, "unknown symbol");
    CHECK(!kfb_st_parse_yahoo("<html>", 6, &s), "not JSON");
}

static void oanor(void)
{
    const char *j = "{\"data\":{\"low\":301,\"date\":\"2026-06-12\",\"high\":311,\"close\":307.75,\"change\":14.5,"
                    "\"change_percent\":4.94,\"symbol\":\"THYAO\"}}";
    kfb_stock_t s = {0};
    CHECK(kfb_st_parse_oanor(j, strlen(j), &s), "parsed");
    CHECK(fabs(s.price - 307.75) < 1e-9 && fabs(s.prev_close - 293.25) < 1e-9, "price / prev");
    CHECK(fabsf(s.change_pct - 4.94f) < 1e-4f && s.n == 0, "change, no line");
    CHECK(s.market_time == 1781276400LL, "date: 18:00 Istanbul that day");
    CHECK(!kfb_st_parse_oanor("{\"error\":\"bad key\"}", 19, &s), "error body");
}

static void hours(void)
{
    /* 2026-11-30 is a Monday. 10:00 Istanbul = 07:00 UTC. */
    const long mon0 = 1795996800;   /* 2026-11-30 00:00 UTC */
    CHECK(!kfb_st_market_open(mon0 + 6 * 3600 + 59 * 60, 0), "09:59 closed");
    CHECK(kfb_st_market_open(mon0 + 7 * 3600, 0), "10:00 open");
    CHECK(kfb_st_market_open(mon0 + 14 * 3600 + 59 * 60, 0), "17:59 open");
    CHECK(!kfb_st_market_open(mon0 + 15 * 3600, 0), "18:00 closed");
    CHECK(kfb_st_market_open(mon0 + 15 * 3600 + 10 * 60, 20), "18:10 with margin");
    CHECK(!kfb_st_market_open(mon0 - 2 * 86400 + 9 * 3600, 0), "Saturday closed");
    CHECK(!kfb_st_market_open(mon0 - 86400 + 9 * 3600, 0), "Sunday closed");
}

int main(void)
{
    symbols();
    yahoo();
    oanor();
    hours();
    printf("test_stocks: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
