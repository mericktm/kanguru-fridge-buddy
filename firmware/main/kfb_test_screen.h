#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Phase-1 bring-up screen: round-edge ring, R/G/B colour dots, live status
 * text, touch dot and an optional 120x120 moving square for the FPS test.
 * Text is ASCII only: Turkish glyph fonts arrive in phase 2. */
void kfb_test_screen_create(void);
void kfb_test_screen_show(void);
#include "lvgl.h"
lv_obj_t *kfb_test_screen_obj(void);
void kfb_test_screen_set_anim(bool on);
bool kfb_test_screen_anim(void);
uint32_t kfb_test_screen_fps(void);
