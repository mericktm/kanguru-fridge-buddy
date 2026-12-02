#include "kfb_notify.h"

#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "kfb_display.h"
#include "kfb_nav_priv.h"
#include "kfb_ui.h"

#define BANNER_W     200
#define BANNER_H     62
#define BANNER_Y     36
#define SHOW_MS      8000
#define QUIET_MS     2500
#define SLIDE_MS     220
#define CHECK_MS     300

typedef struct {
    kfb_icon_t icon;
    uint8_t level;
    bool quiet;
    char title[40];
    char body[64];
} note_t;

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static note_t s_queue[KFB_NOTIFY_QUEUE];
static uint8_t s_head, s_count;
static volatile bool s_kanguru;

/* LVGL task only */
static lv_obj_t *s_banner;
static uint32_t s_shown_at;
static uint32_t s_show_ms;    /* 0 = until tapped */

/* History for the admin panel (product spec 14.11): the last 20, in RAM. */
static kfb_notify_record_t s_hist[KFB_NOTIFY_HISTORY];
static uint32_t s_hist_n;   /* total ever posted */

int kfb_notify_history(kfb_notify_record_t *out, int max)
{
    int n = 0;
    portENTER_CRITICAL(&s_mux);
    uint32_t total = s_hist_n;
    for (uint32_t k = 0; k < KFB_NOTIFY_HISTORY && k < total && n < max; k++) {
        out[n++] = s_hist[(total - 1 - k) % KFB_NOTIFY_HISTORY];   /* newest first */
    }
    portEXIT_CRITICAL(&s_mux);
    return n;
}

void kfb_notify_post_ex(const kfb_notify_t *in)
{
    kfb_notify_record_t r = {.level = (uint8_t)in->level, .time = (int64_t)time(NULL), .seq = 0};
    strlcpy(r.title, in->title ? in->title : "", sizeof(r.title));
    strlcpy(r.body, in->body ? in->body : "", sizeof(r.body));
    note_t n = {.icon = in->icon, .level = (uint8_t)in->level, .quiet = in->quiet};
    strlcpy(n.title, in->title ? in->title : "", sizeof(n.title));
    strlcpy(n.body, in->body ? in->body : "", sizeof(n.body));
    portENTER_CRITICAL(&s_mux);
    if (s_count == KFB_NOTIFY_QUEUE) { /* full: drop the oldest */
        s_head = (uint8_t)((s_head + 1) % KFB_NOTIFY_QUEUE);
        s_count--;
    }
    if (n.level == KFB_NOTIFY_CRITICAL) { /* jumps the queue */
        s_head = (uint8_t)((s_head + KFB_NOTIFY_QUEUE - 1) % KFB_NOTIFY_QUEUE);
        s_queue[s_head] = n;
    } else {
        s_queue[(s_head + s_count) % KFB_NOTIFY_QUEUE] = n;
    }
    s_count++;
    r.seq = ++s_hist_n;
    s_hist[(s_hist_n - 1) % KFB_NOTIFY_HISTORY] = r;
    portEXIT_CRITICAL(&s_mux);
}

void kfb_notify_post(kfb_icon_t icon, const char *title, const char *body)
{
    kfb_notify_t n = {.level = KFB_NOTIFY_IMPORTANT, .icon = icon, .title = title, .body = body};
    kfb_notify_post_ex(&n);
}

int kfb_notify_queued(void)
{
    return s_count;
}

bool kfb_notify_showing(void)
{
    return s_banner != NULL;
}

bool kfb_notify_take_kanguru(void)
{
    bool v = s_kanguru;
    s_kanguru = false;
    return v;
}

static bool pop(note_t *out)
{
    bool ok = false;
    portENTER_CRITICAL(&s_mux);
    if (s_count) {
        *out = s_queue[s_head];
        s_head = (uint8_t)((s_head + 1) % KFB_NOTIFY_QUEUE);
        s_count--;
        ok = true;
    }
    portEXIT_CRITICAL(&s_mux);
    return ok;
}

static void set_y(void *obj, int32_t v)
{
    lv_obj_set_y(obj, v);
}

static void deleted_cb(lv_anim_t *a)
{
    lv_obj_delete(a->var);
}

void kfb_notify_dismiss(void)
{
    if (!s_banner) {
        return;
    }
    lv_obj_t *b = s_banner;
    s_banner = NULL;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, b);
    lv_anim_set_exec_cb(&a, set_y);
    lv_anim_set_values(&a, lv_obj_get_y(b), -BANNER_H - 4);
    lv_anim_set_duration(&a, SLIDE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in);
    lv_anim_set_completed_cb(&a, deleted_cb);
    lv_anim_start(&a);
}

static void tap_cb(lv_event_t *e)
{
    (void)e;
    kfb_notify_dismiss();
}

static void show(const note_t *n)
{
    lv_obj_t *b = lv_obj_create(lv_layer_top());
    s_banner = b;
    s_shown_at = lv_tick_get();
    bool critical = n->level == KFB_NOTIFY_CRITICAL;
    s_show_ms = critical ? 0 : n->quiet ? QUIET_MS : SHOW_MS;
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, BANNER_W, BANNER_H);
    lv_obj_set_style_radius(b, BANNER_H / 2, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x10262A), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(critical ? KFB_COLOR_CRITICAL : KFB_COLOR_ACCENT), 0);
    lv_obj_set_style_border_width(b, 2, 0);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(b, tap_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_align(b, LV_ALIGN_TOP_MID, 0, -BANNER_H - 4);

    lv_obj_t *icon = kfb_icon_create(b, n->icon, 30, lv_color_hex(critical ? KFB_COLOR_CRITICAL : KFB_COLOR_ACCENT));
    lv_obj_align(icon, LV_ALIGN_LEFT_MID, 18, 0);

    lv_obj_t *t = lv_label_create(b);
    lv_obj_set_style_text_font(t, &kfb_font_ui_18, 0);
    lv_obj_set_style_text_color(t, lv_color_hex(KFB_COLOR_TEXT), 0);
    lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
    lv_obj_set_size(t, BANNER_W - 80, lv_font_get_line_height(&kfb_font_ui_18));
    lv_label_set_text(t, n->title);
    lv_obj_align(t, LV_ALIGN_TOP_LEFT, 58, n->body[0] ? 9 : 19);

    if (n->body[0]) {
        lv_obj_t *d = lv_label_create(b);
        lv_obj_set_style_text_font(d, &kfb_font_ui_14, 0);
        lv_obj_set_style_text_color(d, lv_color_hex(KFB_COLOR_TEXT_MUTED), 0);
        lv_label_set_long_mode(d, LV_LABEL_LONG_SCROLL_CIRCULAR);   /* long text scrolls */
        lv_obj_set_size(d, BANNER_W - 80, lv_font_get_line_height(&kfb_font_ui_14));
        lv_label_set_text(d, n->body);
        lv_obj_align(d, LV_ALIGN_TOP_LEFT, 58, 33);
    }

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, b);
    lv_anim_set_exec_cb(&a, set_y);
    lv_anim_set_values(&a, -BANNER_H - 4, BANNER_Y);
    lv_anim_set_duration(&a, SLIDE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_overshoot);
    lv_anim_start(&a);

    if (!n->quiet) {
        s_kanguru = true;
    }
}

static void check_cb(lv_timer_t *t)
{
    (void)t;
    if (s_banner) {
        if (s_show_ms && lv_tick_elaps(s_shown_at) > s_show_ms) {
            kfb_notify_dismiss();
        }
        return;
    }
    /* Never wakes the screen: queued notifications wait for the user. */
    if (kfb_display_is_sleeping()) {
        return;
    }
    note_t n;
    if (pop(&n)) {
        show(&n);
    }
}

void kfb_notify_init_internal(void)
{
    lv_timer_create(check_cb, CHECK_MS, NULL);
}
