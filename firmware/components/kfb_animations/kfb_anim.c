#include "kfb_anim.h"

#include "lvgl.h"

typedef struct {
    kfb_anim_fn_t fn;
    void *user;
} slot_t;

static slot_t s_slots[KFB_ANIM_MAX];
static lv_timer_t *s_timer;
static uint8_t s_fps;
static uint32_t s_last_ms;
static uint32_t s_frames;

static void frame_cb(lv_timer_t *t)
{
    (void)t;
    uint32_t now = lv_tick_get();
    uint32_t dt = now - s_last_ms;
    s_last_ms = now;
    if (dt > 250) {
        dt = 250; /* after a pause or sleep: no giant jumps */
    }
    for (int i = 0; i < KFB_ANIM_MAX; i++) {
        if (s_slots[i].fn) {
            s_slots[i].fn(now, dt, s_slots[i].user);
        }
    }
    s_frames++;
}

esp_err_t kfb_anim_init(uint8_t fps)
{
    if (s_timer) {
        return ESP_OK;
    }
    s_last_ms = lv_tick_get();
    s_timer = lv_timer_create(frame_cb, 1000 / KFB_ANIM_FPS_NORMAL, NULL);
    if (!s_timer) {
        return ESP_ERR_NO_MEM;
    }
    kfb_anim_set_fps(fps);
    return ESP_OK;
}

int kfb_anim_add(kfb_anim_fn_t fn, void *user)
{
    for (int i = 0; i < KFB_ANIM_MAX; i++) {
        if (!s_slots[i].fn) {
            s_slots[i].fn = fn;
            s_slots[i].user = user;
            return i;
        }
    }
    return -1;
}

void kfb_anim_remove(int handle)
{
    if (handle >= 0 && handle < KFB_ANIM_MAX) {
        s_slots[handle].fn = NULL;
        s_slots[handle].user = NULL;
    }
}

void kfb_anim_set_fps(uint8_t fps)
{
    if (fps > 50) {
        fps = 50;
    }
    s_fps = fps;
    if (!s_timer) {
        return;
    }
    if (fps == 0) {
        lv_timer_pause(s_timer);
    } else {
        lv_timer_set_period(s_timer, 1000 / fps);
        s_last_ms = lv_tick_get();
        lv_timer_resume(s_timer);
    }
}

uint8_t kfb_anim_fps(void)
{
    return s_fps;
}

uint32_t kfb_anim_frame_count(void)
{
    return s_frames;
}
