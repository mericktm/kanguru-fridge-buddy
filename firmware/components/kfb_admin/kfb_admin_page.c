/* The panel page (panel/panel.html, embedded by CMake). */
#include "kfb_admin_priv.h"

extern const char panel_html_start[] asm("_binary_panel_html_start");
extern const char panel_html_end[] asm("_binary_panel_html_end");

esp_err_t kfb_admin_send_page(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    /* EMBED_TXTFILES adds a terminating 0: do not send it */
    return httpd_resp_send(req, panel_html_start, panel_html_end - panel_html_start - 1);
}
