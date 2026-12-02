/*
 * Minimalist line icons built from LVGL primitives (rings, rounded
 * outlines, bars, dots). Designed on a 48 x 48 grid with a 3 px stroke and
 * scaled to the requested size. Only axis-aligned shapes: no transforms,
 * so icons are cheap to draw and to slide around in the menu.
 * Desktop preview: tools/preview/menu_preview.py
 */
#include "kfb_app.h"
#include "kfb_ui.h"

typedef struct {
    lv_obj_t *box;
    int size;
    int stroke;
    lv_color_t color;
} pen_t;

static int sc(const pen_t *p, int v)
{
    return (v * p->size + 24) / 48;
}

static lv_obj_t *base(const pen_t *p, int x, int y, int w, int h)
{
    lv_obj_t *o = lv_obj_create(p->box);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, sc(p, x), sc(p, y));
    lv_obj_set_size(o, sc(p, w) > 1 ? sc(p, w) : 2, sc(p, h) > 1 ? sc(p, h) : 2);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

/* Outline with corner radius (LV_RADIUS_CIRCLE for rings). */
static void outline(const pen_t *p, int x, int y, int w, int h, int radius)
{
    lv_obj_t *o = base(p, x, y, w, h);
    lv_obj_set_style_border_width(o, p->stroke, 0);
    lv_obj_set_style_border_color(o, p->color, 0);
    lv_obj_set_style_border_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius == LV_RADIUS_CIRCLE ? LV_RADIUS_CIRCLE : sc(p, radius), 0);
}

/* Filled bar or dot with round ends. */
static void fill(const pen_t *p, int x, int y, int w, int h)
{
    lv_obj_t *o = base(p, x, y, w, h);
    lv_obj_set_style_bg_color(o, p->color, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
}

static void glyph(const pen_t *p, const char *text, const lv_font_t *font)
{
    lv_obj_t *l = lv_label_create(p->box);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, p->color, 0);
    lv_obj_center(l);
}

lv_obj_t *kfb_icon_create(lv_obj_t *parent, kfb_icon_t icon, int size, lv_color_t color)
{
    pen_t p = {.size = size, .color = color};
    p.stroke = sc(&p, 3) < 2 ? 2 : sc(&p, 3);
    p.box = lv_obj_create(parent);
    lv_obj_remove_style_all(p.box);
    lv_obj_set_size(p.box, size, size);
    lv_obj_remove_flag(p.box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    const bool big = size >= 40;
    const pen_t *q = &p;
    switch (icon) {
    case KFB_ICON_CLOCK:
        outline(q, 4, 4, 40, 40, LV_RADIUS_CIRCLE);
        fill(q, 22, 12, 4, 14);           /* hour hand: up */
        fill(q, 22, 22, 13, 4);           /* minute hand: right */
        break;
    case KFB_ICON_WORLD:
        outline(q, 4, 4, 40, 40, LV_RADIUS_CIRCLE);
        outline(q, 15, 4, 18, 40, LV_RADIUS_CIRCLE);   /* meridian */
        fill(q, 6, 22, 36, 3);            /* equator */
        break;
    case KFB_ICON_WEATHER:                /* sun */
        outline(q, 14, 14, 20, 20, LV_RADIUS_CIRCLE);
        fill(q, 22, 2, 4, 8);
        fill(q, 22, 38, 4, 8);
        fill(q, 2, 22, 8, 4);
        fill(q, 38, 22, 8, 4);
        fill(q, 7, 7, 5, 5);
        fill(q, 36, 7, 5, 5);
        fill(q, 7, 36, 5, 5);
        fill(q, 36, 36, 5, 5);
        break;
    case KFB_ICON_GOLD:                   /* stacked bars */
        outline(q, 4, 28, 19, 13, 3);
        outline(q, 25, 28, 19, 13, 3);
        outline(q, 14, 13, 20, 13, 3);
        break;
    case KFB_ICON_FX:
        outline(q, 4, 4, 40, 40, LV_RADIUS_CIRCLE);
        glyph(q, "$", big ? &kfb_font_ui_18 : &kfb_font_ui_14);
        break;
    case KFB_ICON_CALENDAR:
        outline(q, 5, 9, 38, 34, 6);
        fill(q, 5, 18, 38, 3);
        fill(q, 13, 4, 4, 10);
        fill(q, 31, 4, 4, 10);
        fill(q, 14, 27, 5, 5);
        break;
    case KFB_ICON_NEWS:
        outline(q, 5, 7, 38, 34, 5);
        fill(q, 12, 15, 24, 3);
        fill(q, 12, 23, 24, 3);
        fill(q, 12, 31, 15, 3);
        break;
    case KFB_ICON_WIFI:
        glyph(q, LV_SYMBOL_WIFI, big ? &lv_font_montserrat_32 : &lv_font_montserrat_20);
        break;
    case KFB_ICON_LEVEL:                  /* spirit level tube with bubble */
        outline(q, 3, 16, 42, 16, LV_RADIUS_CIRCLE);
        fill(q, 20, 20, 8, 8);
        fill(q, 15, 10, 3, 5);
        fill(q, 30, 10, 3, 5);
        break;
    case KFB_ICON_TIMER:                  /* stopwatch */
        outline(q, 6, 9, 36, 36, LV_RADIUS_CIRCLE);
        fill(q, 20, 2, 8, 5);
        fill(q, 22, 16, 4, 12);
        break;
    case KFB_ICON_DICE:                   /* decision: yes/no wheel with its pointer */
        outline(q, 6, 9, 36, 36, LV_RADIUS_CIRCLE);
        fill(q, 22, 9, 4, 36);
        fill(q, 19, 1, 10, 6);
        break;
    case KFB_ICON_SETTINGS:
        glyph(q, LV_SYMBOL_SETTINGS, big ? &lv_font_montserrat_32 : &lv_font_montserrat_20);
        break;
    case KFB_ICON_STOCKS:                 /* rising line over a base */
        fill(q, 4, 40, 40, 3);
        fill(q, 6, 26, 8, 12);
        fill(q, 20, 18, 8, 20);
        fill(q, 34, 8, 8, 30);
        break;
    case KFB_ICON_RUN:                    /* a hop over a rock */
        fill(q, 2, 40, 44, 3);
        outline(q, 6, 4, 18, 18, LV_RADIUS_CIRCLE);
        outline(q, 28, 28, 16, 12, 5);
        break;
    case KFB_ICON_PRAYER:                 /* dome and minaret */
        outline(q, 6, 16, 26, 26, LV_RADIUS_CIRCLE);
        fill(q, 4, 38, 30, 5);
        fill(q, 36, 8, 5, 35);
        fill(q, 35, 3, 7, 6);
        break;
    case KFB_ICON_TARGET:
    default:
        outline(q, 6, 6, 36, 36, LV_RADIUS_CIRCLE);
        fill(q, 22, 2, 4, 12);
        fill(q, 22, 34, 4, 12);
        fill(q, 2, 22, 12, 4);
        fill(q, 34, 22, 12, 4);
        fill(q, 21, 21, 6, 6);
        break;
    }
    return p.box;
}
