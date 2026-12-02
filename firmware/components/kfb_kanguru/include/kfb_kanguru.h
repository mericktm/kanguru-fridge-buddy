#pragma once

#include <stdbool.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Kanguru: code-drawn 2D character (120 x 124 px).
 *
 * Built from LVGL primitives (pills, an arc for the mouth) so every part
 * can move independently: blinking, looking around, breathing, tail wag,
 * ear twitches, jumps, yawning, nodding off. Touch zones (head, nose,
 * cheeks, body) give different reactions; taps in quick succession escalate
 * (giggle after 4, a short huff after 8). Animated through kfb_anim (FPS follows the power
 * profile). Geometry is mirrored in tools/preview/kanguru_preview.py.
 *
 * All functions must be called with the display lock held. */

typedef enum {
    KFB_MOOD_HAPPY = 0,
    KFB_MOOD_SLEEPY,
    KFB_MOOD_SURPRISED,
    KFB_MOOD_SAD,
    KFB_MOOD_ANGRY,
    KFB_MOOD_CURIOUS,
    KFB_MOOD_COUNT,
} kfb_mood_t;

typedef enum {
    KFB_KG_BLINK = 0,
    KFB_KG_LOOK,       /* glance left and right */
    KFB_KG_JUMP,
    KFB_KG_EAR_TWITCH,
    KFB_KG_REACT_TAP,  /* happy hop with blush, then back to the base mood */
    KFB_KG_REACT_HOLD, /* surprised, two hops, then back to the base mood */
    KFB_KG_YAWN,       /* mouth opens, eyes close, ears droop */
    KFB_KG_PRESENT,    /* curious look and a hop: "I have something for you" */
} kfb_kg_action_t;

/* Touch zones (product spec 5.8). */
typedef enum {
    KFB_KG_ZONE_BODY = 0,
    KFB_KG_ZONE_HEAD,    /* happy: eyes close, ears lie back */
    KFB_KG_ZONE_NOSE,    /* surprised */
    KFB_KG_ZONE_CHEEK,   /* cute: blush, squint */
} kfb_kg_zone_t;

/* Zone under a point in character-local pixels (0..119, 0..123). */
kfb_kg_zone_t kfb_kanguru_zone_at(int x, int y);

/* Called on every tap / long press of the character: zone, how many taps
 * in a row (within 2 s; 0 for a long press). For the mood state (kfb_pet). */
typedef void (*kfb_kg_touch_cb_t)(kfb_kg_zone_t zone, int streak);
void kfb_kanguru_set_touch_cb(kfb_kg_touch_cb_t cb);
/* The reaction for a tap on that zone (console tests; no touch callback). */
void kfb_kanguru_poke(kfb_kg_zone_t zone);

#define KFB_KANGURU_W 120
#define KFB_KANGURU_H 124

/* Creates the character inside parent and registers its animator. One instance. */
lv_obj_t *kfb_kanguru_create(lv_obj_t *parent);

/* Base mood: what the Kanguru returns to after a reaction. */
void kfb_kanguru_set_mood(kfb_mood_t mood);
kfb_mood_t kfb_kanguru_mood(void);

void kfb_kanguru_play(kfb_kg_action_t action);

const char *kfb_kanguru_mood_name(kfb_mood_t mood);
bool kfb_kanguru_mood_from_name(const char *name, kfb_mood_t *out);

/* Waiting animation (hopping, blinking Kanguru head) to show while an app
 * loads, instead of a spinner. size = head height in px; the object is a bit
 * taller for the hop. Any number of instances; delete it like any object. */
lv_obj_t *kfb_kanguru_loader_create(lv_obj_t *parent, int size);

/* Touch interactions since boot (diagnostics; XP was dropped from V1). */
uint32_t kfb_kanguru_interactions(void);

#ifdef __cplusplus
}
#endif
