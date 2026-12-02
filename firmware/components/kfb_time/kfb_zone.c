#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "kfb_storage.h"
#include "kfb_tz.h"

#define NS  "kfb_cfg"
#define KEY "tz"

static int s_zone = KFB_TZ_ISTANBUL;

static void apply(void)
{
    char rule[64];
    if (kfb_tz_posix(kfb_tz_at(s_zone), rule, sizeof(rule)) > 0) {
        setenv("TZ", rule, 1);
        tzset();
    }
}

void kfb_zone_apply_saved(void)
{
    uint32_t v;
    if (kfb_nvs_get_u32(NS, KEY, &v) == ESP_OK && v < KFB_TZ_COUNT) {
        s_zone = (int)v;
    }
    apply();
}

int kfb_zone_get(void)
{
    return s_zone;
}

void kfb_zone_set(int index)
{
    if (index < 0 || index >= KFB_TZ_COUNT) {
        return;
    }
    s_zone = index;
    apply();
    kfb_nvs_set_u32(NS, KEY, (uint32_t)index);
}
