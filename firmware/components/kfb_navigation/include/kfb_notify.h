#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "kfb_app.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Visual notifications (there is no sound in V1).
 *
 * Any task may post. Notifications wait in a small queue and are shown one
 * at a time as a pill banner over the current screen while the screen is
 * on. Posting never turns the screen on: a notification raised while the
 * device sleeps waits until the user wakes it (touch / motion). The banner
 * closes after 8 s (quiet ones 2.5 s, critical ones only on a tap) or on a
 * tap.
 *
 * Each shown notification also asks the Kanguru for a reaction; the home
 * screen plays it as soon as it is visible (kfb_notify_take_kanguru). */

#define KFB_NOTIFY_QUEUE 4

/* Levels from the product spec. Critical (low battery, serious faults) goes
 * to the front of the queue, has a red border and stays until tapped. */
typedef enum {
    KFB_NOTIFY_NORMAL = 0,     /* news, daily info, "data updated" */
    KFB_NOTIFY_IMPORTANT,      /* timer finished, level up, rewards */
    KFB_NOTIFY_CRITICAL,
} kfb_notify_level_t;

typedef struct {
    kfb_notify_level_t level;
    kfb_icon_t icon;
    const char *title;
    const char *body;          /* may be NULL */
    bool quiet;                /* short (2.5 s), no Kanguru reaction */
} kfb_notify_t;

void kfb_notify_post_ex(const kfb_notify_t *n);

/* Important level, normal duration, with a Kanguru reaction. */
void kfb_notify_post(kfb_icon_t icon, const char *title, const char *body);
int kfb_notify_queued(void);       /* waiting, not yet shown */
bool kfb_notify_showing(void);
void kfb_notify_dismiss(void);     /* LVGL task / lock held */

/* The last KFB_NOTIFY_HISTORY notifications, newest first (admin panel). */
#define KFB_NOTIFY_HISTORY 20
typedef struct {
    uint8_t level;             /* kfb_notify_level_t */
    int64_t time;              /* unix time, 0 if the clock was unset */
    uint32_t seq;
    char title[40];
    char body[64];
} kfb_notify_record_t;
int kfb_notify_history(kfb_notify_record_t *out, int max);

/* Home screen: true once per shown notification. */
bool kfb_notify_take_kanguru(void);

#ifdef __cplusplus
}
#endif
