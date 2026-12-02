/* Weather icons (private to the weather app). LVGL task only. */
#pragma once

#include <stdbool.h>
#include "kfb_wx_data.h"
#include "lvgl.h"

lv_obj_t *wx_icon_create(lv_obj_t *parent, kfb_wx_icon_t icon, bool is_day, int size);
