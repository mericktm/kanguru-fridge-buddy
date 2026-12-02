#include "kfb_pet_math.h"

static float clamp(float v)
{
    return v < 0 ? 0 : v > 100 ? 100 : v;
}

void kfb_pet_default(kfb_pet_t *p)
{
    p->happiness = 70;
    p->energy = 80;
    p->attention = 60;
}

void kfb_pet_elapse(kfb_pet_t *p, float hours, float night)
{
    if (hours <= 0) {
        return;
    }
    if (hours > 24 * 7) {
        hours = 24 * 7;
    }
    if (night < 0) {
        night = 0;
    }
    if (night > 1) {
        night = 1;
    }
    float day = 1.0f - night;
    /* Sleeping at night recharges, the day slowly tires. */
    p->energy = clamp(p->energy + hours * (12.0f * night - 3.0f * day));
    /* Without touches attention fades (about 16 h from full to empty). */
    p->attention = clamp(p->attention - hours * 6.0f);
    /* Happiness drifts back to 60; a long lonely stretch pulls it down a
     * little, but never below 25. */
    float target = p->attention < 20 ? 40.0f : 60.0f;
    float k = hours * 0.15f;
    if (k > 1) {
        k = 1;
    }
    p->happiness = clamp(p->happiness + (target - p->happiness) * k);
    if (p->happiness < 25) {
        p->happiness = 25;
    }
}

void kfb_pet_touch(kfb_pet_t *p, kfb_pet_touch_t t, int streak)
{
    if (streak >= 8) {
        p->happiness = clamp(p->happiness - 3);
        return;
    }
    float h = t == KFB_PET_TOUCH_CHEEK ? 8 : t == KFB_PET_TOUCH_HEAD ? 7 : t == KFB_PET_TOUCH_HOLD ? 6 : 4;
    p->happiness = clamp(p->happiness + h);
    p->attention = clamp(p->attention + 15);
    p->energy = clamp(p->energy - 0.5f);
}

kfb_pet_mood_t kfb_pet_mood(const kfb_pet_t *p, int hour, bool news)
{
    if (hour >= 23 || hour < 7 || p->energy < 20) {
        return KFB_PET_MOOD_SLEEPY;
    }
    if (news) {
        return KFB_PET_MOOD_CURIOUS;
    }
    if (p->attention < 10 && p->happiness < 45) {
        return KFB_PET_MOOD_SAD;   /* gently: one touch brings it back */
    }
    if (p->attention < 35) {
        return KFB_PET_MOOD_CURIOUS;   /* "what shall we discover today?" */
    }
    return KFB_PET_MOOD_HAPPY;
}
