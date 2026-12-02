/* Small UI helpers shared by the apps: labels, buttons with press feedback,
 * edge ring, time formatting, TR/EN literals. LVGL task only. */
#pragma once

#include <stdbool.h>
#include <time.h>
#include "kfb_i18n.h"
#include "kfb_ui.h"
#include "lvgl.h"

#define TUI_TIME_VALID_AFTER 1700000000

static inline bool tui_tr(void)
{
    return kfb_i18n_lang() == KFB_LANG_TR;
}

/* Turkish or English literal. */
#define L(tr_, en_) (tui_tr() ? (tr_) : (en_))

static inline bool tui_now(struct tm *t)
{
    time_t now = time(NULL);
    if (now < TUI_TIME_VALID_AFTER) {
        return false;
    }
    localtime_r(&now, t);
    return true;
}

lv_obj_t *tui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text);

/* Round button with a press flash and a slight grow. */
lv_obj_t *tui_round_button(lv_obj_t *parent, int size, uint32_t bg, const char *symbol, lv_event_cb_t cb,
                           void *user);
/* Pill button with text. */
lv_obj_t *tui_pill_button(lv_obj_t *parent, int w, int h, const char *text, lv_event_cb_t cb, void *user);
void tui_button_set_text(lv_obj_t *btn, const char *text);

/* Thin ring along the panel edge (progress or seconds). */
lv_obj_t *tui_ring(lv_obj_t *parent, uint32_t color);

/* "MM:SS" (minutes up to 99) or "H:MM:SS" from microseconds, rounded up to the second (countdowns). */
void tui_fmt_left(int64_t us, char *out, size_t cap);

/* QR code (black on white canvas, at most max_px wide), NULL if the text
 * does not fit version 10. */
lv_obj_t *tui_qr(lv_obj_t *parent, const char *text, int max_px);
