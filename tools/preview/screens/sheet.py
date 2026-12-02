"""Contact sheet of the rendered screens, masked to the round panel."""
import sys
from PIL import Image, ImageDraw

SHEETS = {
    "phase4_screens.png": ["clock", "world", "calendar", "calendar_may", "timers_sw",
                           "timers_cd_set", "timers_cd_run", "timers_pomo_set", "timers_pomo_run", "notify_cd_done"],
    "phase5_screens.png": ["weather_now", "weather_days", "weather_more", "weather_picker",
                           "weather_storm", "weather_empty"],
    "phase67_screens.png": ["gold", "fx", "gold_loading", "news", "wifi_link",
                            "level_wall", "level_flat", "weather_now"],
    "phase8_screens.png": ["home_new", "home_seen", "kg_head", "kg_nose", "kg_cheek", "kg_yawn",
                           "daily_fact", "daily_song", "daily_song_wait", "daily_builtin"],
    "phase9a_screens.png": ["charge", "charge_full", "settings", "settings_scrolled", "settings_tz",
                            "settings_time", "settings_about", "settings_reset", "settings_reset2", "settings_en"],
    "phase9b_screens.png": ["setup_lang", "setup_wifi", "setup_prov_start", "setup_prov_wait", "setup_prov_phone",
                            "setup_prov_test", "setup_prov_fail", "setup_prov_ok", "setup_tz", "setup_done"],
    "phase9c_screens.png": ["admin_off", "admin_starting", "admin_on", "admin_qr", "admin_failed",
                            "admin_confirm", "admin_confirm_hold", "admin_progress", "admin_done", "settings_admin"],
    "phase9d_screens.png": ["decide_idle", "decide_spin", "decide_a", "decide_b", "wifi_link"],
}
src, dst_dir = sys.argv[1], sys.argv[2]
mask = Image.new("L", (240, 240), 0)
ImageDraw.Draw(mask).ellipse((0, 0, 239, 239), fill=255)
for out, names in SHEETS.items():
    cols = 3 if len(names) in (6, 9) else min(len(names), 5)
    rows = (len(names) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * 250 + 10, rows * 250 + 10), (24, 24, 24))
    for i, name in enumerate(names):
        im = Image.open(f"{src}/{name}_tr.ppm").convert("RGB")
        sheet.paste(im, (10 + (i % cols) * 250, 10 + (i // cols) * 250), mask)
    sheet.save(f"{dst_dir}/{out}")
