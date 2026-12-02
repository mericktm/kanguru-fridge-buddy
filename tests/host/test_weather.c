/* Host tests for the Open-Meteo parser, WMO texts and the city list.
 * Run: tests/host/run.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kfb_wx_data.h"

static int fails, checks;
#define CHECK(c, ...)                                            \
    do {                                                         \
        checks++;                                                \
        if (!(c)) {                                              \
            fails++;                                             \
            printf("FAIL %s:%d ", __FILE__, __LINE__);           \
            printf(__VA_ARGS__);                                 \
            printf("\n");                                        \
        }                                                        \
    } while (0)
#define NEAR(a, b) ((a) - (b) < 0.01 && (b) - (a) < 0.01)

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

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "data";
    size_t len;
    char *j = slurp(dir, "openmeteo_erzin.json", &len);
    kfb_wx_t w;
    memset(&w, 0, sizeof(w));
    CHECK(kfb_wx_parse(j, len, &w), "parse");
    CHECK(NEAR(w.now.temp_c, 17.4f) && NEAR(w.now.feels_c, 15.9f), "temps");
    CHECK(w.now.humidity == 62 && w.now.code == 2 && w.now.is_day, "hum/code");
    CHECK(NEAR(w.now.wind_kmh, 12.3f) && w.now.wind_dir == 315 && NEAR(w.now.gust_kmh, 24.1f), "wind");
    CHECK(w.now.precip_pct == 20 && NEAR(w.now.pressure_hpa, 1016.8f), "precip/pressure");
    CHECK(w.utc_offset_s == 10800 && w.n_days == 5, "days %d", w.n_days);
    CHECK(w.day[1].code == 61 && NEAR(w.day[1].tmax_c, 18.0f) && w.day[1].precip_pct == 85, "day1");
    CHECK(w.day[4].precip_pct == 0 && NEAR(w.day[4].tmin_c, 7.5f), "day4");
    CHECK(w.sunrise == 1795147920 && w.sunset == 1795184640 && NEAR(w.uv_max, 3.45f), "sun/uv");
    free(j);

    /* Missing optional parts: still fine; missing current: rejected. */
    const char *minimal = "{\"current\":{\"temperature_2m\":-3.2,\"weather_code\":71}}";
    memset(&w, 0, sizeof(w));
    CHECK(kfb_wx_parse(minimal, strlen(minimal), &w), "minimal");
    CHECK(w.n_days == 0 && w.now.precip_pct == KFB_WX_UNKNOWN_PCT && w.uv_max < 0 && NEAR(w.now.feels_c, -3.2f),
          "minimal fields");
    const char *bad[] = {"{\"error\":true,\"reason\":\"Latitude must be in range\"}", "<html>", ""};
    for (int i = 0; i < 3; i++) {
        CHECK(!kfb_wx_parse(bad[i], strlen(bad[i]), &w), "bad %d", i);
    }

    char url[768];
    kfb_loc_t erzin;
    kfb_city_loc(0, &erzin);
    int n = kfb_wx_build_url(url, sizeof(url), "https://api.open-meteo.com", &erzin, "");
    CHECK(n > 0 && strstr(url, "latitude=36.9560&longitude=36.2000") && !strstr(url, "apikey"), "url %s", url);
    CHECK(strstr(url, "timeformat=unixtime") && strstr(url, "forecast_days=5") && strstr(url, "timezone=auto"), "url2");
    n = kfb_wx_build_url(url, sizeof(url), "https://customer-api.open-meteo.com", &erzin, "SECRET");
    CHECK(n > 0 && n < 600 && strstr(url, "&apikey=SECRET"), "apikey (%d chars)", n);
    CHECK(kfb_wx_build_url(url, 40, "https://api.open-meteo.com", &erzin, "") < 0, "small buffer");

    kfb_loc_t l;
    j = slurp(dir, "ipapi.json", &len);
    CHECK(kfb_wx_parse_ip_location(j, len, &l) && strcmp(l.name, "Adana") == 0 && l.source == KFB_LOC_IP, "ipapi");
    free(j);
    j = slurp(dir, "freeipapi.json", &len);
    CHECK(kfb_wx_parse_ip_location(j, len, &l) && strcmp(l.name, "Antakya") == 0 && NEAR(l.lat, 36.2025f), "freeipapi");
    free(j);
    const char *rl = "{\"error\":true,\"reason\":\"RateLimited\",\"latitude\":0,\"longitude\":0}";
    CHECK(!kfb_wx_parse_ip_location(rl, strlen(rl), &l), "rate limited");

    CHECK(strcmp(kfb_wx_code_text(0, true, true), "Güneşli") == 0 && strcmp(kfb_wx_code_text(0, false, true), "Açık") == 0,
          "clear");
    CHECK(kfb_wx_code_icon(95) == KFB_WXI_THUNDER && kfb_wx_code_icon(48) == KFB_WXI_FOG && kfb_wx_code_icon(42) == KFB_WXI_CLOUDY,
          "icons");
    CHECK(strcmp(kfb_wx_compass(315, true), "KB") == 0 && strcmp(kfb_wx_compass(350, false), "N") == 0 &&
          strcmp(kfb_wx_compass(180, true), "G") == 0 && strcmp(kfb_wx_compass(100, false), "E") == 0, "compass");

    CHECK(kfb_city_count() == 82 && strcmp(kfb_city_name(0), "Erzin") == 0, "cities");
    kfb_city_loc(0, &l);
    CHECK(l.source == KFB_LOC_DEFAULT, "default source");
    int hatay = -1;
    for (int i = 0; i < kfb_city_count(); i++) {
        if (strcmp(kfb_city_name(i), "Hatay") == 0) hatay = i;
    }
    kfb_city_loc(hatay, &l);
    CHECK(hatay > 0 && l.source == KFB_LOC_LIST && NEAR(l.lat, 36.202f), "hatay");
    CHECK(strcmp(kfb_city_name(1), "Adana") == 0 && strcmp(kfb_city_name(81), "Zonguldak") == 0, "order");

    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
