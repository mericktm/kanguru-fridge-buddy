#pragma once

/* Kanguru mood state (product spec 5.2) without XP or levels: three values
 * 0..100 that move with time and touches and pick the base mood.
 * Pure C, host tested (tests/host/test_pet.c). Nothing is ever lost:
 * the values only shape how the Kanguru behaves. */

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    float happiness;
    float energy;
    float attention;
} kfb_pet_t;

typedef enum {
    KFB_PET_TOUCH_BODY = 0,
    KFB_PET_TOUCH_HEAD,
    KFB_PET_TOUCH_NOSE,
    KFB_PET_TOUCH_CHEEK,
    KFB_PET_TOUCH_HOLD,
} kfb_pet_touch_t;

/* Same order as kfb_mood_t. */
typedef enum {
    KFB_PET_MOOD_HAPPY = 0,
    KFB_PET_MOOD_SLEEPY,
    KFB_PET_MOOD_SURPRISED,
    KFB_PET_MOOD_SAD,
    KFB_PET_MOOD_ANGRY,
    KFB_PET_MOOD_CURIOUS,
} kfb_pet_mood_t;

void kfb_pet_default(kfb_pet_t *p);
/* Time passing: hours (capped at 7 days), night = local 23:00-07:00 share
 * of that time (0..1). */
void kfb_pet_elapse(kfb_pet_t *p, float hours, float night_share);
/* A touch; streak = taps in a row (8+ is too much poking). */
void kfb_pet_touch(kfb_pet_t *p, kfb_pet_touch_t t, int streak);
/* Base mood for the local hour; something new to show -> curious. */
kfb_pet_mood_t kfb_pet_mood(const kfb_pet_t *p, int hour, bool news);
