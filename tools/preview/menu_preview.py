#!/usr/bin/env python3
"""Desktop preview of the line icons (kfb_icons.c) and the 3-icon app menu (kfb_menu.c).
Geometry is mirrored by hand: keep in sync with the C files."""
import argparse
from PIL import Image, ImageDraw, ImageFont

INTER = "/usr/share/fonts/opentype/inter/Inter-Medium.otf"
WHITE, MUTED, ACCENT = (255, 255, 255), (138, 155, 168), (46, 196, 182)
C = "circle"
ICONS = {
    "clock":    [("o", 4, 4, 40, 40, C), ("f", 22, 12, 4, 14), ("f", 22, 22, 13, 4)],
    "world":    [("o", 4, 4, 40, 40, C), ("o", 15, 4, 18, 40, C), ("f", 6, 22, 36, 3)],
    "weather":  [("o", 14, 14, 20, 20, C), ("f", 22, 2, 4, 8), ("f", 22, 38, 4, 8), ("f", 2, 22, 8, 4), ("f", 38, 22, 8, 4),
                 ("f", 7, 7, 5, 5), ("f", 36, 7, 5, 5), ("f", 7, 36, 5, 5), ("f", 36, 36, 5, 5)],
    "gold":     [("o", 4, 28, 19, 13, 3), ("o", 25, 28, 19, 13, 3), ("o", 14, 13, 20, 13, 3)],
    "fx":       [("o", 4, 4, 40, 40, C), ("t", "$")],
    "calendar": [("o", 5, 9, 38, 34, 6), ("f", 5, 18, 38, 3), ("f", 13, 4, 4, 10), ("f", 31, 4, 4, 10), ("f", 14, 27, 5, 5)],
    "news":     [("o", 5, 7, 38, 34, 5), ("f", 12, 15, 24, 3), ("f", 12, 23, 24, 3), ("f", 12, 31, 15, 3)],
    "wifi":     [("t", "wifi")],
    "level":    [("o", 3, 16, 42, 16, C), ("f", 20, 20, 8, 8), ("f", 15, 10, 3, 5), ("f", 30, 10, 3, 5)],
    "timers":   [("o", 6, 9, 36, 36, C), ("f", 20, 2, 8, 5), ("f", 22, 16, 4, 12)],
    "decision": [("o", 7, 7, 34, 34, 7), ("f", 13, 13, 6, 6), ("f", 21, 21, 6, 6), ("f", 29, 29, 6, 6)],
    "settings": [("t", "gear")],
}


def icon(d, ox, oy, name, size, color, k=1):
    sc = lambda v: (v * size + 24) // 48
    stroke = max(2, sc(3))
    for p in ICONS[name]:
        if p[0] == "t":
            f = ImageFont.truetype(INTER, max(10, size // 2) * k)
            d.text((ox + size * k / 2, oy + size * k / 2), p[1], fill=color, font=f, anchor="mm")
            continue
        x, y, w, h = sc(p[1]), sc(p[2]), max(2, sc(p[3])), max(2, sc(p[4]))
        box = [ox + x * k, oy + y * k, ox + (x + w) * k - 1, oy + (y + h) * k - 1]
        if p[0] == "o":
            r = min(w, h) / 2 if p[5] == C else sc(p[5])
            d.rounded_rectangle(box, radius=r * k, outline=color, width=stroke * k)
        else:
            d.rounded_rectangle(box, radius=min(w, h) / 2 * k, fill=color)


def menu(apps, idx, k=2):
    S = 240
    img = Image.new("RGB", (S * k, S * k), (0, 0, 0))
    d = ImageDraw.Draw(img)
    f14, f18 = ImageFont.truetype(INTER, 14 * k), ImageFont.truetype(INTER, 18 * k)
    d.text((120 * k, 34 * k), "Uygulamalar", fill=MUTED, font=f14, anchor="mm")
    n = len(apps)
    for pos in (0, 2, 1):
        name = apps[(idx + pos - 1) % n]
        centre = pos == 1
        dia = 92 if centre else 56
        cx, cy = 120 + (pos - 1) * 80, 104
        box = [(cx - dia / 2) * k, (cy - dia / 2) * k, (cx + dia / 2) * k - 1, (cy + dia / 2) * k - 1]
        d.ellipse(box, fill=(14, 20, 24) if centre else None, outline=ACCENT if centre else MUTED, width=(2 if centre else 1) * k)
        isz = 48 if centre else 28
        icon(d, (cx - isz / 2) * k, (cy - isz / 2) * k, name, isz, WHITE if centre else MUTED, k)
    d.text((120 * k, 172 * k), apps[idx].capitalize(), fill=WHITE, font=f18, anchor="mm")
    d.text((120 * k, 196 * k), "✓ Favori", fill=ACCENT, font=f14, anchor="mm")
    d.text((120 * k, 218 * k), "%d / %d" % (idx + 1, n), fill=MUTED, font=f14, anchor="mm")
    mask = Image.new("L", img.size, 0)
    ImageDraw.Draw(mask).ellipse([0, 0, S * k - 1, S * k - 1], fill=255)
    out = Image.new("RGB", img.size, (40, 40, 40))
    out.paste(img, (0, 0), mask)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="menu_preview.png")
    a = ap.parse_args()
    names = list(ICONS)
    grid = Image.new("RGB", (6 * 130, 2 * 150 + 10), (16, 16, 16))
    d = ImageDraw.Draw(grid)
    for i, n in enumerate(names):
        x, y = 10 + (i % 6) * 130, 10 + (i // 6) * 150
        icon(d, x + 13, y + 5, n, 48, WHITE, 2)
        d.text((x + 61, y + 120), n, fill=MUTED, font=ImageFont.truetype(INTER, 14), anchor="mm")
    m = menu(names, 0)
    sheet = Image.new("RGB", (grid.width + m.width + 20, max(grid.height, m.height)), (16, 16, 16))
    sheet.paste(grid, (0, 0))
    sheet.paste(m, (grid.width + 10, 0))
    sheet.save(a.out)
    print("wrote", a.out)


if __name__ == "__main__":
    main()
