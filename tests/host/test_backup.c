/* Host tests for the backup file format. Run: tests/host/run.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kfb_backup.h"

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

int main(void)
{
    CHECK(kfb_crc32("123456789", 9) == 0xCBF43926u, "crc32 check value");

    kfb_backup_entry_t in[6] = {
        {.ns = "kfb_cfg", .key = "lang", .u32 = 1},
        {.ns = "kfb_cfg", .key = "bright", .u32 = 65},
        {.ns = "kfb_news", .key = "src0", .is_str = true, .str = "AA|https://www.aa.com.tr/tr/rss/default?cat=guncel"},
        {.ns = "kfb_nav", .key = "favs", .is_str = true, .str = "clock,weather,news"},
        {.ns = "kfb_net", .key = "pass", .is_str = true, .str = "secret-wifi"},     /* must never be written */
        {.ns = "kfb_wx", .key = "apikey", .is_str = true, .str = "secret-key"},     /* must never be written */
    };
    kfb_backup_meta_t meta = {.firmware = "0.9.2+build.19", .serial = "KFB-2026-A13E90", .created = 1763760000};
    char *j = kfb_backup_build(in, 6, &meta);
    CHECK(j != NULL, "build");
    CHECK(!strstr(j, "secret") && !strstr(j, "kfb_net") && !strstr(j, "apikey"), "no secrets in the file:\n%s", j);
    CHECK(strstr(j, "\"crc32\"") && strstr(j, KFB_BACKUP_FORMAT), "header");

    kfb_backup_entry_t out[20];
    int n, skipped;
    kfb_backup_meta_t m2;
    kfb_backup_err_t e = kfb_backup_parse(j, strlen(j), out, 20, &n, &skipped, &m2);
    CHECK(e == KFB_BACKUP_OK && n == 4 && skipped == 0, "round trip: %s, %d entries, %d skipped",
          kfb_backup_err_str(e), n, skipped);
    CHECK(!strcmp(m2.serial, "KFB-2026-A13E90") && m2.created == 1763760000 && m2.version == 1, "meta");
    bool found = false;
    for (int i = 0; i < n; i++) {
        found |= !strcmp(out[i].key, "bright") && out[i].u32 == 65 && !out[i].is_str;
    }
    CHECK(found, "values");

    /* edited by hand: CRC catches it */
    char *bad = strdup(j);
    char *p = strstr(bad, "65");
    p[0] = '9';
    CHECK(kfb_backup_parse(bad, strlen(bad), out, 20, &n, &skipped, &m2) == KFB_BACKUP_E_CRC, "crc");
    free(bad);

    /* newer format, other file, garbage */
    CHECK(kfb_backup_parse("{\"format\":\"kanguru-fridge-buddy-backup\",\"version\":7,\"data\":{},\"crc32\":\"0\"}", 79,
                           out, 20, &n, &skipped, &m2) == KFB_BACKUP_E_VERSION, "version");
    CHECK(kfb_backup_parse("{\"format\":\"other\"}", 18, out, 20, &n, &skipped, &m2) == KFB_BACKUP_E_FORMAT, "format");
    CHECK(kfb_backup_parse("not json", 8, out, 20, &n, &skipped, &m2) == KFB_BACKUP_E_JSON, "json");

    /* a file from another firmware: unknown keys and wrong types are skipped,
     * secrets put there by hand are skipped too */
    const char *foreign_data = "{\"kfb_cfg\":{\"lang\":0,\"xp\":120,\"bright\":\"high\"},\"kfb_net\":{\"pass\":\"x\"},"
                               "\"kfb_wx\":{\"apikey\":\"k\",\"loc\":\"Erzin\"},\"kfb_game\":5}";
    char doc[600];
    /* crc over the unformatted data as cJSON would print it */
    snprintf(doc, sizeof(doc), "{\"format\":\"%s\",\"version\":1,\"data\":%s,\"crc32\":\"%08lx\"}", KFB_BACKUP_FORMAT,
             foreign_data, (unsigned long)kfb_crc32(foreign_data, strlen(foreign_data)));
    e = kfb_backup_parse(doc, strlen(doc), out, 20, &n, &skipped, &m2);
    CHECK(e == KFB_BACKUP_OK && n == 2 && skipped == 5, "foreign: %s, %d kept, %d skipped", kfb_backup_err_str(e), n,
          skipped);
    free(j);
    printf("test_backup: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
