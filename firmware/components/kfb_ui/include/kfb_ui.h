#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------- Theme: dark only, turquoise accents ---------------- */
#define KFB_COLOR_BG          0x000000
#define KFB_COLOR_TEXT        0xFFFFFF
#define KFB_COLOR_TEXT_MUTED  0x8A9BA8
#define KFB_COLOR_ACCENT      0x2EC4B6   /* turquoise */
#define KFB_COLOR_WARN        0xF2A541   /* amber */
#define KFB_COLOR_CRITICAL    0xE5484D
#define KFB_COLOR_OK          0x5CC97B   /* green: battery full */

/* Kanguru palette (red-brown kangaroo; v2 design, see docs/images) */
#define KFB_COLOR_KG_BODY     0x9C5A2E   /* red-brown */
#define KFB_COLOR_KG_BELLY    0xF0D9B5   /* cream */
#define KFB_COLOR_KG_MUZZLE   0xE3BE90   /* light tan snout */
#define KFB_COLOR_KG_EAR_IN   0xE7B9A0   /* pinkish inner ear */
#define KFB_COLOR_KG_POUCH    0xC99E70   /* pouch line */
#define KFB_COLOR_KG_DARK     0x2E1A10   /* eyes, nose, brows, mouth */
#define KFB_COLOR_KG_CHEEK    0xF29BA8   /* pink */

/* ---------------- Fonts (tools/fontgen, OFL 1.1) ----------------
 * ui_14 / ui_18: Inter, ASCII + Turkish + ° · – …; fall back to
 * Montserrat 14 for LV_SYMBOL_* icons.
 * clock_52: JetBrains Mono Bold, digits, ":" "-" "°" and space only. */
LV_FONT_DECLARE(kfb_font_ui_14)
LV_FONT_DECLARE(kfb_font_ui_18)
LV_FONT_DECLARE(kfb_font_clock_52)

#ifdef __cplusplus
}
#endif
