#pragma once
#include <stdio.h>
#define ESP_LOGI(t, ...) do { printf("I %s: ", t); printf(__VA_ARGS__); printf("\n"); } while (0)
#define ESP_LOGW ESP_LOGI
#define ESP_LOGE ESP_LOGI
#define ESP_LOGD(t, ...) do {} while (0)
