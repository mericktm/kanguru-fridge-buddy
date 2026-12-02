#pragma once

#include <stdbool.h>
#include "esp_http_server.h"

esp_err_t kfb_prov_send_page(httpd_req_t *req, bool turkish);
