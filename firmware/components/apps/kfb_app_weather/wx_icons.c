/* Colour weather icons from LVGL primitives (circles, pills, one line for
 * the lightning bolt), designed on a 48 x 48 grid and scaled. */
#include "wx_icons.h"

#include "kfb_ui.h"

#define C_SUN     0xF5B940
#define C_MOON    0xDCE3EA
#define C_CLOUD   0xC5D0D8
#define C_CLOUD2  0x7D8B95
#define C_RAIN    KFB_COLOR_ACCENT
#define C_SNOW    0xFFFFFF
#define C_BOLT    0xF5B940

typedef struct {
    lv_obj_t *box;
    int size;
} pen_t;

static int sc(const pen_t *p, int v)
{
    return (v * p->size + 24) / 48;
}

static lv_obj_t *blob(const pen_t *p, int x, int y, int w, int h, uint32_t color, int radius)
{
    lv_obj_t *o = lv_obj_create(p->box);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, sc(p, x), sc(p, y));
    int sw = sc(p, w), sh = sc(p, h);
    lv_obj_set_size(o, sw > 1 ? sw : 2, sh > 1 ? sh : 2);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius < 0 ? LV_RADIUS_CIRCLE : sc(p, radius), 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static void sun(const pen_t *p, int x, int y, int d)
{
    /* body plus 8 short rays, (x, y) = top-left of a d x d box */
    int r = d * 5 / 24;                 /* body radius */
    int c = d / 2;
    blob(p, x + c - r, y + c - r, 2 * r, 2 * r, C_SUN, -1);
    int ray = d / 8 > 2 ? d / 8 : 2, w = d / 12 > 2 ? d / 12 : 2;
    int o = d / 2 - ray;                /* distance of a ray from the centre */
    int dg = o * 7 / 10;
    blob(p, x + c - w / 2, y, w, ray, C_SUN, -1);
    blob(p, x + c - w / 2, y + d - ray, w, ray, C_SUN, -1);
    blob(p, x, y + c - w / 2, ray, w, C_SUN, -1);
    blob(p, x + d - ray, y + c - w / 2, ray, w, C_SUN, -1);
    blob(p, x + c - dg - w, y + c - dg - w, w + 1, w + 1, C_SUN, -1);
    blob(p, x + c + dg - 1, y + c - dg - w, w + 1, w + 1, C_SUN, -1);
    blob(p, x + c - dg - w, y + c + dg - 1, w + 1, w + 1, C_SUN, -1);
    blob(p, x + c + dg - 1, y + c + dg - 1, w + 1, w + 1, C_SUN, -1);
}

static void moon(const pen_t *p, int x, int y, int d)
{
    blob(p, x, y, d, d, C_MOON, -1);
    blob(p, x + d * 2 / 5, y - d / 8, d * 4 / 5, d * 4 / 5, KFB_COLOR_BG, -1);   /* crescent cut */
}

/* Cloud occupying (x, y, 40 x 24) on the grid. */
static void cloud(const pen_t *p, int x, int y, uint32_t color)
{
    blob(p, x, y + 10, 16, 14, color, -1);
    blob(p, x + 8, y, 20, 20, color, -1);
    blob(p, x + 22, y + 6, 16, 16, color, -1);
    blob(p, x + 4, y + 14, 34, 10, color, 5);
}

static void line_deleted(lv_event_t *e)
{
    lv_free(lv_event_get_user_data(e));
}

static void bolt(const pen_t *p)
{
    static const int16_t g[][2] = {{27, 30}, {20, 40}, {27, 40}, {22, 48}};
    lv_point_precise_t *pts = lv_malloc(sizeof(lv_point_precise_t) * 4);
    if (!pts) {
        return;
    }
    for (int i = 0; i < 4; i++) {
        pts[i].x = sc(p, g[i][0]);
        pts[i].y = sc(p, g[i][1]) - 1;
    }
    lv_obj_t *l = lv_line_create(p->box);
    lv_line_set_points(l, pts, 4);
    lv_obj_set_style_line_width(l, sc(p, 4) > 2 ? sc(p, 4) : 2, 0);
    lv_obj_set_style_line_color(l, lv_color_hex(C_BOLT), 0);
    lv_obj_set_style_line_rounded(l, true, 0);
    lv_obj_add_event_cb(l, line_deleted, LV_EVENT_DELETE, pts);
}

lv_obj_t *wx_icon_create(lv_obj_t *parent, kfb_wx_icon_t icon, bool is_day, int size)
{
    pen_t p = {.size = size};
    p.box = lv_obj_create(parent);
    lv_obj_remove_style_all(p.box);
    lv_obj_set_size(p.box, size, size);
    lv_obj_remove_flag(p.box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    switch (icon) {
    case KFB_WXI_CLEAR:
        if (is_day) {
            sun(&p, 4, 4, 40);
        } else {
            moon(&p, 8, 8, 32);
        }
        break;
    case KFB_WXI_PARTLY:
        if (is_day) {
            sun(&p, 2, 2, 28);
        } else {
            moon(&p, 6, 6, 20);
        }
        cloud(&p, 8, 20, C_CLOUD);
        break;
    case KFB_WXI_CLOUDY:
        cloud(&p, 2, 8, C_CLOUD2);
        cloud(&p, 8, 16, C_CLOUD);
        break;
    case KFB_WXI_FOG:
        cloud(&p, 4, 4, C_CLOUD2);
        blob(&p, 6, 32, 36, 4, C_CLOUD, -1);
        blob(&p, 10, 39, 30, 4, C_CLOUD, -1);
        break;
    case KFB_WXI_DRIZZLE:
        cloud(&p, 4, 6, C_CLOUD);
        blob(&p, 14, 36, 4, 5, C_RAIN, -1);
        blob(&p, 23, 39, 4, 5, C_RAIN, -1);
        blob(&p, 32, 36, 4, 5, C_RAIN, -1);
        break;
    case KFB_WXI_RAIN:
        cloud(&p, 4, 4, C_CLOUD);
        blob(&p, 13, 33, 4, 11, C_RAIN, -1);
        blob(&p, 22, 36, 4, 11, C_RAIN, -1);
        blob(&p, 31, 33, 4, 11, C_RAIN, -1);
        break;
    case KFB_WXI_SNOW:
        cloud(&p, 4, 4, C_CLOUD);
        blob(&p, 12, 34, 6, 6, C_SNOW, -1);
        blob(&p, 22, 39, 6, 6, C_SNOW, -1);
        blob(&p, 32, 34, 6, 6, C_SNOW, -1);
        break;
    case KFB_WXI_THUNDER:
        cloud(&p, 4, 2, C_CLOUD2);
        bolt(&p);
        break;
    }
    return p.box;
}
