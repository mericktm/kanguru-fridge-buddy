/* QR code drawn into an LVGL canvas (black on white, 2-module quiet zone).
 * Uses the Nayuki generator (qrcodegen/, MIT) so LVGL's own QR option does
 * not have to be switched on in sdkconfig. */
#include "qrcodegen/qrcodegen.h"
#include "tui.h"

static void free_buf(lv_event_t *e)
{
    lv_free(lv_event_get_user_data(e));
}

lv_obj_t *tui_qr(lv_obj_t *parent, const char *text, int max_px)
{
    static uint8_t qr[kfbqr_BUFFER_LEN_FOR_VERSION(10)];
    static uint8_t tmp[kfbqr_BUFFER_LEN_FOR_VERSION(10)];
    if (!kfbqr_encodeText(text, tmp, qr, kfbqr_Ecc_LOW, 1, 10, kfbqr_Mask_AUTO, true)) {
        return NULL;
    }
    int n = kfbqr_getSize(qr);
    int quiet = 2;
    int scale = max_px / (n + 2 * quiet);
    if (scale < 1) {
        scale = 1;
    }
    int px = (n + 2 * quiet) * scale;
    size_t bytes = (size_t)LV_CANVAS_BUF_SIZE(px, px, 16, LV_DRAW_BUF_STRIDE_ALIGN);
    uint8_t *buf = lv_malloc(bytes);
    if (!buf) {
        return NULL;
    }
    lv_obj_t *c = lv_canvas_create(parent);
    lv_canvas_set_buffer(c, lv_draw_buf_align(buf, LV_COLOR_FORMAT_RGB565), px, px, LV_COLOR_FORMAT_RGB565);
    lv_canvas_fill_bg(c, lv_color_hex(0xFFFFFF), LV_OPA_COVER);
    lv_color_t black = lv_color_hex(0x000000);
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            if (!kfbqr_getModule(qr, x, y)) {
                continue;
            }
            for (int dy = 0; dy < scale; dy++) {
                for (int dx = 0; dx < scale; dx++) {
                    lv_canvas_set_px(c, (x + quiet) * scale + dx, (y + quiet) * scale + dy, black, LV_OPA_COVER);
                }
            }
        }
    }
    lv_obj_add_event_cb(c, free_buf, LV_EVENT_DELETE, buf);
    return c;
}
