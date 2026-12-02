#include "kfb_pet.h"

#include <math.h>
#include <string.h>
#include <time.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "kfb_storage.h"

static const char *TAG = "kfb_pet";

#define NS            "kfb_pet"
#define SAVE_EVERY_S  (15 * 60)

static kfb_pet_t s_pet;
static int64_t s_last_us;        /* monotonic, for elapsed time while running */
static int64_t s_last_save_us;
static bool s_dirty;
static time_t s_pending_at;      /* saved time, waiting for the clock to be synced */

static bool clock_valid(time_t t)
{
    return t > 1700000000;
}

/* Share of [from, to) that falls in 23:00-07:00 local time, by sampling. */
static float night_share(time_t from, time_t to)
{
    if (!clock_valid(from) || to <= from) {
        return 0.33f;
    }
    int n = 0, night = 0;
    time_t step = (to - from) / 24 + 1;
    for (time_t t = from; t < to; t += step, n++) {
        struct tm lt;
        localtime_r(&t, &lt);
        night += lt.tm_hour >= 23 || lt.tm_hour < 7;
    }
    return n ? (float)night / (float)n : 0.33f;
}

void kfb_pet_save(void)
{
    uint32_t v = (uint32_t)lroundf(s_pet.happiness) | (uint32_t)lroundf(s_pet.energy) << 8 |
                 (uint32_t)lroundf(s_pet.attention) << 16;
    kfb_nvs_set_u32(NS, "hea", v);
    time_t now = time(NULL);
    if (clock_valid(now)) {
        kfb_nvs_set_u32(NS, "at", (uint32_t)now);
    }
    s_last_save_us = esp_timer_get_time();
    s_dirty = false;
}

void kfb_pet_init(void)
{
    kfb_pet_default(&s_pet);
    uint32_t v, at;
    if (kfb_nvs_get_u32(NS, "hea", &v) == ESP_OK) {
        s_pet.happiness = (float)(v & 0xFF);
        s_pet.energy = (float)((v >> 8) & 0xFF);
        s_pet.attention = (float)((v >> 16) & 0xFF);
        time_t now = time(NULL);
        if (kfb_nvs_get_u32(NS, "at", &at) == ESP_OK) {
            if (clock_valid(now) && (time_t)at < now) {
                /* The device was off: catch up. */
                kfb_pet_elapse(&s_pet, (float)(now - (time_t)at) / 3600.0f, night_share((time_t)at, now));
            } else if (!clock_valid(now)) {
                s_pending_at = (time_t)at;   /* after the first NTP sync */
            }
        }
    }
    s_last_us = s_last_save_us = esp_timer_get_time();
    ESP_LOGI(TAG, "happiness %.0f, energy %.0f, attention %.0f", (double)s_pet.happiness, (double)s_pet.energy,
             (double)s_pet.attention);
}

void kfb_pet_tick(void)
{
    int64_t now_us = esp_timer_get_time();
    float hours = (float)(now_us - s_last_us) / 3.6e9f;
    if (hours < 1.0f / 60.0f) {
        return;   /* once a minute is plenty */
    }
    time_t now = time(NULL);
    if (s_pending_at && clock_valid(now)) {
        /* Clock synced after boot: add the time the device was off (the
         * running time is counted below as usual). */
        time_t boot = now - (time_t)(now_us / 1000000);
        if (boot > s_pending_at) {
            kfb_pet_elapse(&s_pet, (float)(boot - s_pending_at) / 3600.0f, night_share(s_pending_at, boot));
        }
        s_pending_at = 0;
    }
    struct tm lt;
    localtime_r(&now, &lt);
    float night = clock_valid(now) ? (float)(lt.tm_hour >= 23 || lt.tm_hour < 7) : 0.33f;
    kfb_pet_elapse(&s_pet, hours, night);
    s_last_us = now_us;
    s_dirty = true;
    if (now_us - s_last_save_us > (int64_t)SAVE_EVERY_S * 1000000) {
        kfb_pet_save();
    }
}

void kfb_pet_on_touch(kfb_pet_touch_t t, int streak)
{
    kfb_pet_touch(&s_pet, t, streak);
    s_dirty = true;
}

void kfb_pet_get(kfb_pet_t *out)
{
    *out = s_pet;
}

void kfb_pet_set(const kfb_pet_t *p)
{
    s_pet = *p;
    kfb_pet_save();
}
