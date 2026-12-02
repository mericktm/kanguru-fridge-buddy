#pragma once
#include <stdint.h>
typedef const char *esp_event_base_t;
typedef void *esp_event_loop_handle_t;
#define ESP_EVENT_DECLARE_BASE(x) extern esp_event_base_t x
