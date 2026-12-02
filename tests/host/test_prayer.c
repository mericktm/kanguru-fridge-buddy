/* Host tests for the prayer times parser. The JSON follows AlAdhan's
 * documented /v1/calendar shape (not a captured response): check on the
 * device. Run: tests/host/run.sh */
#include <stdio.h>
#include <string.h>
#include "kfb_pr_data.h"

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

static const char *DAY =
    "{\"timings\":{\"Fajr\":\"06:%02d (+03)\",\"Sunrise\":\"07:3%d (+03)\",\"Dhuhr\":\"12:4%d (+03)\",\"Asr\":\"15:1%d (+03)\","
    "\"Sunset\":\"17:40 (+03)\",\"Maghrib\":\"17:4%d (+03)\",\"Isha\":\"19:0%d (+03)\",\"Imsak\":\"05:50 (+03)\"},"
    "\"date\":{\"readable\":\"x\",\"gregorian\":{\"date\":\"%02d-12-2026\",\"day\":\"%02d\",\"month\":{\"number\":12,\"en\":\"December\"},"
    "\"year\":\"2026\"},\"hijri\":{\"day\":\"%d\",\"month\":{\"number\":6,\"en\":\"Jumada al-akhirah\"},\"year\":\"1448\"}},"
    "\"meta\":{\"method\":{\"id\":13}}}";

int main(void)
{
    CHECK(kfb_pr_parse_hhmm("05:59 (+03)") == 359, "with zone");
    CHECK(kfb_pr_parse_hhmm("23:59") == 1439, "plain");
    CHECK(kfb_pr_parse_hhmm("24:00") == -1 && kfb_pr_parse_hhmm("5:59") == -1 && kfb_pr_parse_hhmm(NULL) == -1, "bad");

    static char json[64 * 1024];
    int k = snprintf(json, sizeof(json), "{\"code\":200,\"status\":\"OK\",\"data\":[");
    for (int d = 1; d <= 31; d++) {
        k += snprintf(json + k, sizeof(json) - k, d > 1 ? "," : "");
        k += snprintf(json + k, sizeof(json) - k, DAY, d % 60, d % 10, d % 10, d % 10, d % 10, d % 10, d, d, d + 9);
    }
    snprintf(json + k, sizeof(json) - k, "]}");
    static kfb_prayer_t p;
    memset(&p, 0, sizeof(p));
    CHECK(kfb_pr_parse_month(json, strlen(json), &p) == 31 && p.n == 31, "31 days (%u)", p.n);
    const kfb_pr_day_t *d = kfb_pr_find(&p, 2026, 12, 5);
    CHECK(d && d->min[KFB_PR_IMSAK] == 6 * 60 + 5, "imsak is Fajr, not Imsak");
    CHECK(d && d->min[KFB_PR_MAGHRIB] == 17 * 60 + 45, "maghrib");
    CHECK(d && d->hijri_day == 14 && d->hijri_month == 6 && d->hijri_year == 1448, "hijri");
    CHECK(!kfb_pr_find(&p, 2026, 11, 30), "not there");
    CHECK(kfb_pr_parse_month(json, strlen(json), &p) == 0 && p.n == 31, "no duplicates");

    bool tm;
    CHECK(kfb_pr_next(d, d, 0, &tm) == KFB_PR_IMSAK && !tm, "before imsak");
    CHECK(kfb_pr_next(d, d, 13 * 60, &tm) == KFB_PR_ASR && !tm, "afternoon: asr");
    CHECK(kfb_pr_next(d, d, 17 * 60 + 45, &tm) == KFB_PR_ISHA, "at maghrib: isha next");
    CHECK(kfb_pr_next(d, d, 22 * 60, &tm) == KFB_PR_IMSAK && tm, "night: tomorrow's imsak");
    CHECK(kfb_pr_next(d, NULL, 22 * 60, &tm) == -1, "tomorrow unknown");

    CHECK(!strcmp(kfb_pr_name(KFB_PR_ASR, true), "İkindi") && !strcmp(kfb_pr_hijri_month(9, true), "Ramazan"), "names");
    CHECK(kfb_pr_parse_month("{\"code\":400,\"data\":\"Invalid\"}", 31, &p) == 0, "error body");
    printf("test_prayer: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
