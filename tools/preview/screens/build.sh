#!/bin/sh
# Renders the phase-4 app screens on the PC with the real LVGL 9.2 and the
# real app code (ESP-IDF parts are stubbed), then writes
# docs/images/phase4_screens.png. Needs git, a C compiler, Python + Pillow.
#   tools/preview/screens/build.sh
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT="$HERE/../../.."
FW="$ROOT/firmware/components"
WORK="${TMPDIR:-/tmp}/kfb_screens"
mkdir -p "$WORK/obj" "$WORK/out"
[ -d "$WORK/cJSON" ] || git clone --depth 1 https://github.com/DaveGamble/cJSON.git "$WORK/cJSON"
[ -d "$WORK/lvgl" ] || git clone --depth 1 --branch v9.2.2 https://github.com/lvgl/lvgl.git "$WORK/lvgl"
if [ ! -f "$WORK/lv_conf.h" ]; then
  python3 - "$WORK" <<'PY'
import re, sys
w = sys.argv[1]
s = open(w + "/lvgl/lv_conf_template.h").read()
s = s.replace('#if 0 /*Set it to "1" to enable content*/', '#if 1')
s = re.sub(r'#define LV_COLOR_DEPTH \d+', '#define LV_COLOR_DEPTH 32', s)
s = re.sub(r'#define LV_MEM_SIZE \(.*?\)', '#define LV_MEM_SIZE (2048U * 1024U)', s)
for f in ("14", "20", "32"):
    s = s.replace(f"#define LV_FONT_MONTSERRAT_{f} 0", f"#define LV_FONT_MONTSERRAT_{f} 1")
open(w + "/lv_conf.h", "w").write(s)
PY
fi
mkdir -p /tmp/pwchk_prev && printf '#pragma once\n#include <stddef.h>\ntypedef void *httpd_handle_t; typedef struct { size_t content_len; } httpd_req_t;\n' > /tmp/pwchk_prev/esp_http_server.h
INC="-I$WORK -I$HERE/stub -I$WORK/lvgl -I$FW/kfb_ui/include -I$FW/kfb_ui -I$FW/kfb_navigation/include \
 -I$FW/kfb_navigation -I$FW/kfb_touch/include -I$FW/kfb_display/include -I$FW/kfb_storage/include \
 -I$FW/kfb_time/include -I$FW/kfb_timers/include -I$FW/apps/kfb_app_time/include -I$FW/apps/kfb_app_time \
 -I$FW/kfb_weather/include -I$FW/apps/kfb_app_weather/include -I$WORK/cJSON \
 -I$FW/kfb_feed/include -I$FW/kfb_market/include -I$FW/kfb_news/include -I$FW/kfb_kanguru/include -I$FW/kfb_core/include \
 -I$FW/kfb_network/include -I$FW/kfb_hardware/include -I$FW/apps/kfb_app_market/include -I$FW/apps/kfb_app_news/include \
 -I$FW/apps/kfb_app_tools/include -I$FW/apps/kfb_app_tools -I$FW/kfb_daily/include -I$FW/kfb_pet/include \
 -I$FW/apps/kfb_app_daily/include -I$FW/apps/kfb_app_home/include -I$FW/kfb_animations/include -I$FW/kfb_sensors/include -I$FW/kfb_power/include \
 -I$FW/apps/kfb_app_settings/include -I$FW/kfb_stocks/include -I$FW/kfb_prayer/include -I$FW/apps/kfb_app_run/include \
 -I$FW/apps/kfb_app_setup/include -I$FW/kfb_prov/include -I$FW/kfb_admin/include -I$FW/kfb_admin \
 -I/tmp/pwchk_prev"
if [ ! -f "$WORK/obj/liblvgl.a" ]; then
  for f in $(find "$WORK/lvgl/src" -name '*.c'); do
    cc -O1 -w -DLV_CONF_INCLUDE_SIMPLE $INC -c "$f" -o "$WORK/obj/$(echo "$f" | md5sum | cut -c1-12).o"
  done
  ar rcs "$WORK/obj/liblvgl.a" "$WORK"/obj/*.o
fi
cc -std=gnu11 -O2 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-missing-field-initializers -DLV_CONF_INCLUDE_SIMPLE \
  $INC "$HERE/harness.c" "$HERE/stubs.c" "$FW/kfb_ui/kfb_i18n.c" "$FW/kfb_ui/kfb_i18n_tr.c" "$FW/kfb_ui/kfb_i18n_en.c" \
  "$FW"/kfb_ui/fonts/*.c "$FW/kfb_navigation/kfb_icons.c" "$FW/kfb_navigation/kfb_notify.c" "$FW"/kfb_time/*.c \
  "$FW"/kfb_timers/*.c "$FW"/apps/kfb_app_time/*.c "$FW/kfb_ui/tui.c" \
  "$FW"/apps/kfb_app_weather/*.c "$FW/kfb_weather/kfb_wx_data.c" "$FW/kfb_weather/kfb_cities.c" "$HERE/weather_stub.c" \
  "$FW"/apps/kfb_app_market/*.c "$FW"/apps/kfb_app_news/*.c "$FW"/apps/kfb_app_tools/*.c \
  "$FW/kfb_market/kfb_mk_data.c" "$FW/kfb_stocks/kfb_st_data.c" "$FW/kfb_prayer/kfb_pr_data.c" "$FW/kfb_power/kfb_power_math.c" "$FW"/apps/kfb_app_run/*.c "$FW/kfb_news/kfb_rss.c" "$FW/kfb_kanguru/kfb_kanguru_loader.c" "$HERE/feeds_stub.c" \
  "$FW/kfb_daily/kfb_daily_data.c" "$FW/kfb_pet/kfb_pet_math.c" "$FW/kfb_pet/kfb_pet.c" "$FW/kfb_kanguru/kfb_kanguru.c" \
  "$FW"/apps/kfb_app_daily/*.c "$FW"/apps/kfb_app_home/*.c "$HERE/daily_stub.c" \
  "$FW/kfb_power/kfb_charge_screen.c" "$FW"/apps/kfb_app_settings/*.c "$HERE/power_stub.c" \
  "$FW"/apps/kfb_app_setup/*.c "$FW/kfb_admin/kfb_admin_app.c" "$FW/kfb_admin/kfb_admin_confirm.c" "$FW/kfb_ui/tui_qr.c" "$FW/kfb_ui/qrcodegen/qrcodegen.c" \
  "$WORK/cJSON/cJSON.c" "$WORK/obj/liblvgl.a" -lm -lpthread -o "$WORK/harness"
cd "$WORK"
export KFB_WX_SAMPLE="$ROOT/tests/host/data/openmeteo_erzin.json"
export KFB_DATA="$ROOT/tests/host/data"
./harness tr
./harness en
python3 "$HERE/sheet.py" "$WORK/out" "$ROOT/docs/images"
