/* Kanguru waiting animation: the head of the character (ears, face, muzzle,
 * eyes) hopping and blinking. Used instead of a spinner while an app loads
 * (product spec 4.6). Independent of the main character: any number of
 * instances, each animated with plain lv_anim, deleted with its object. */
#include "kfb_kanguru.h"
#include "kfb_ui.h"

/* Head geometry from the main character (group G), on a 52 x 72 box. */
typedef struct {
    int16_t x, y, w, h;
} hb_t;

static const hb_t EARS[2] = {{3, 0, 17, 36}, {30, 0, 17, 36}};
static const hb_t EAR_INNER = {5, 7, 7, 22};
static const hb_t FACE = {0, 20, 50, 50};
static const hb_t MUZZLE = {13, 42, 24, 28};
static const hb_t NOSE = {19, 43, 12, 7};
static const int16_t EYE_CX[2] = {14, 36};
#define EYE_CY 36
#define BOX_W  52
#define BOX_H  72

typedef struct {
    int size;
} scale_t;

static int sc(const scale_t *s, int v)
{
    int r = (v * s->size + BOX_H / 2) / BOX_H;
    return r < 1 ? 1 : r;
}

static lv_obj_t *blob(lv_obj_t *parent, const scale_t *s, const hb_t *b, uint32_t color)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, sc(s, b->x), sc(s, b->y));
    lv_obj_set_size(o, sc(s, b->w), sc(s, b->h));
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static void hop_cb(void *obj, int32_t v)
{
    lv_obj_set_style_translate_y(obj, -v, 0);
}

/* Eye height animation; the eye stays centred on its row. */
static void blink_cb(void *obj, int32_t h)
{
    int cy = (int)(intptr_t)lv_obj_get_user_data(obj);
    lv_obj_set_height(obj, h);
    lv_obj_set_y(obj, cy - h / 2);
}

lv_obj_t *kfb_kanguru_loader_create(lv_obj_t *parent, int size)
{
    scale_t s = {.size = size < 16 ? 16 : size};
    int w = sc(&s, BOX_W), h = sc(&s, BOX_H), hop = sc(&s, 12);

    lv_obj_t *root = lv_obj_create(parent);
    lv_obj_remove_style_all(root);
    lv_obj_set_size(root, w, h + hop);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *head = lv_obj_create(root);
    lv_obj_remove_style_all(head);
    lv_obj_set_size(head, w, h);
    lv_obj_set_pos(head, 0, hop);
    lv_obj_remove_flag(head, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    for (int i = 0; i < 2; i++) {
        lv_obj_t *ear = blob(head, &s, &EARS[i], KFB_COLOR_KG_BODY);
        blob(ear, &s, &EAR_INNER, KFB_COLOR_KG_EAR_IN);
        lv_obj_set_style_transform_pivot_x(ear, sc(&s, 8), 0);
        lv_obj_set_style_transform_pivot_y(ear, sc(&s, 34), 0);
        lv_obj_set_style_transform_rotation(ear, i == 0 ? -120 : 120, 0);
    }
    blob(head, &s, &FACE, KFB_COLOR_KG_BODY);
    blob(head, &s, &MUZZLE, KFB_COLOR_KG_MUZZLE);
    blob(head, &s, &NOSE, KFB_COLOR_KG_DARK);

    int eye_h = sc(&s, 9);
    for (int i = 0; i < 2; i++) {
        hb_t e = {(int16_t)(EYE_CX[i] - 3), EYE_CY - 4, 7, 9};
        lv_obj_t *eye = blob(head, &s, &e, KFB_COLOR_KG_DARK);
        lv_obj_set_user_data(eye, (void *)(intptr_t)sc(&s, EYE_CY));
        lv_anim_t b;
        lv_anim_init(&b);
        lv_anim_set_var(&b, eye);
        lv_anim_set_exec_cb(&b, blink_cb);
        lv_anim_set_values(&b, eye_h, 1);
        lv_anim_set_duration(&b, 90);
        lv_anim_set_playback_duration(&b, 90);
        lv_anim_set_repeat_count(&b, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_repeat_delay(&b, 2400);
        lv_anim_set_delay(&b, 900);
        lv_anim_start(&b);
    }

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, head);
    lv_anim_set_exec_cb(&a, hop_cb);
    lv_anim_set_values(&a, 0, hop);
    lv_anim_set_duration(&a, 260);
    lv_anim_set_playback_duration(&a, 260);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_repeat_delay(&a, 180);
    lv_anim_start(&a);
    return root;
}
