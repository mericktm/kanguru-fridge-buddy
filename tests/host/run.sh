#!/bin/sh
# Host unit tests (no ESP-IDF needed): ./tests/host/run.sh
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
FW="$HERE/../../firmware/components"
OUT=$(mktemp -d)
# -O2 like the firmware (format-truncation warnings), plus sanitizers.
CFLAGS="-std=c11 -O2 -g -D_DEFAULT_SOURCE -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all"
python3 "$HERE/gen_tz_expected.py" "$OUT/tz_expected.inc"
cc $CFLAGS -I"$FW/kfb_time/include" -I"$OUT" \
   "$HERE/test_time.c" "$FW/kfb_time/kfb_tz.c" "$FW/kfb_time/kfb_days.c" -o "$OUT/test_time"
"$OUT/test_time"
cc $CFLAGS -I"$FW/kfb_timers/include" \
   "$HERE/test_timers.c" "$FW/kfb_timers/kfb_timers_core.c" -o "$OUT/test_timers"
"$OUT/test_timers"
CJSON="${CJSON_DIR:-$OUT/cJSON}"
[ -f "$CJSON/cJSON.c" ] || git clone -q --depth 1 https://github.com/DaveGamble/cJSON.git "$CJSON"
cc $CFLAGS -I"$FW/kfb_weather/include" -I"$CJSON" \
   "$HERE/test_weather.c" "$FW/kfb_weather/kfb_wx_data.c" "$FW/kfb_weather/kfb_cities.c" "$CJSON/cJSON.c" -lm -o "$OUT/test_weather"
"$OUT/test_weather" "$HERE/data"
cc $CFLAGS -I"$FW/kfb_market/include" -I"$FW/kfb_news/include" \
   -I"$FW/kfb_time/include" -I"$CJSON" "$HERE/test_feeds.c" "$FW/kfb_market/kfb_mk_data.c" "$FW/kfb_news/kfb_rss.c" \
   "$FW/kfb_time/kfb_tz.c" "$CJSON/cJSON.c" -lm -o "$OUT/test_feeds"
"$OUT/test_feeds" "$HERE/data"
cc $CFLAGS -I"$FW/apps/kfb_app_tools" "$HERE/test_level.c" "$FW/apps/kfb_app_tools/level_math.c" -lm -o "$OUT/test_level"
"$OUT/test_level"
cc $CFLAGS -I"$FW/kfb_daily/include" -I"$FW/kfb_news/include" -I"$FW/kfb_pet/include" -I"$FW/kfb_time/include" \
   -I"$CJSON" "$HERE/test_daily.c" "$FW/kfb_daily/kfb_daily_data.c" "$FW/kfb_news/kfb_rss.c" "$FW/kfb_pet/kfb_pet_math.c" \
   "$FW/kfb_time/kfb_tz.c" "$CJSON/cJSON.c" -lm -o "$OUT/test_daily"
"$OUT/test_daily" "$HERE/data"
cc $CFLAGS -I"$FW/kfb_power/include" -I"$FW/kfb_time/include" "$HERE/test_power.c" "$FW/kfb_power/kfb_power_math.c" \
   "$FW/kfb_time/kfb_tz.c" -o "$OUT/test_power"
"$OUT/test_power"
cc $CFLAGS -I"$FW/kfb_admin/include" -I"$CJSON" "$HERE/test_backup.c" "$FW/kfb_admin/kfb_backup.c" "$CJSON/cJSON.c" \
   -lm -o "$OUT/test_backup"
"$OUT/test_backup"
cc $CFLAGS -I"$FW/kfb_stocks/include" -I"$FW/kfb_time/include" -I"$CJSON" "$HERE/test_stocks.c" \
   "$FW/kfb_stocks/kfb_st_data.c" "$FW/kfb_time/kfb_tz.c" "$CJSON/cJSON.c" -lm -o "$OUT/test_stocks"
"$OUT/test_stocks"
cc $CFLAGS -I"$FW/apps/kfb_app_run/include" "$HERE/test_run.c" "$FW/apps/kfb_app_run/run_math.c" -lm -o "$OUT/test_run"
"$OUT/test_run"
cc $CFLAGS -I"$FW/kfb_prayer/include" -I"$CJSON" "$HERE/test_prayer.c" "$FW/kfb_prayer/kfb_pr_data.c" "$CJSON/cJSON.c" \
   -lm -o "$OUT/test_prayer"
"$OUT/test_prayer"
rm -rf "$OUT"
