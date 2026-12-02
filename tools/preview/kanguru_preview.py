#!/usr/bin/env python3
"""
Desktop preview of the code-drawn Kanguru (v2) and the home screen layout.

Mirrors firmware/components/kfb_kanguru/kfb_kanguru.c - keep both in sync.
Conventions follow LVGL: rotation in 0.1 degree, positive = clockwise around
the pivot (pivot relative to the part); arc angles 0 = 3 o'clock, clockwise.

All coordinates are root-local (root = 120 x 124). The upper group "G"
(ears + face) is a 120 x 80 container at (0, 0), so G coordinates equal
root coordinates; it moves as one piece for breathing.

    python3 kanguru_preview.py --out sheet.png [--zoom]
"""
import argparse
import os

from PIL import Image, ImageDraw, ImageFont

BODY, BELLY, MUZZLE, EAR_IN, DARK, CHEEK, POUCH = (
    "#9C5A2E", "#F0D9B5", "#E3BE90", "#E7B9A0", "#2E1A10", "#F29BA8", "#C99E70")
ACCENT, MUTED = "#2EC4B6", "#8A9BA8"

# ---- body parts: (x, y, w, h, color, rot, pivot_x, pivot_y) ----
TAIL_BASE = (78, 104, 30, 13, BODY, -60, 0, 6)
TAIL_TIP = (97, 98, 24, 9, BODY, -250, 1, 4)       # wags around its base
FEET = [(28, 112, 30, 10, BODY, 0, 0, 0), (62, 112, 30, 10, BODY, 0, 0, 0)]
LOWER_BODY = (32, 72, 56, 46, BODY, 0, 0, 0)
CHEST = (40, 60, 40, 36, BODY, 0, 0, 0)
BELLY_R = (46, 70, 28, 42, BELLY, 0, 0, 0)
POUCH = dict(cx=60, cy=98, size=18, start=20, end=160)
ARMS = [(47, 78, 6, 12, BODY, -300, 3, 2), (67, 78, 6, 12, BODY, 300, 3, 2)]

# ---- G: ears + face ----
EARS = [dict(x=38, y=4, w=17, h=36, px=8, py=34, side=-1), dict(x=65, y=4, w=17, h=36, px=8, py=34, side=1)]
EAR_INNER = (5, 7, 7, 22)
HEAD = (35, 24, 50, 50)
MUZZLE_R = (48, 46, 24, 32)
NOSE = (54, 47, 12, 7)
EYE_C = [(49, 40), (71, 40)]
BROW_C = [(49, 31), (71, 31)]
BROW_WH = (10, 3)
MOUTH_C = (60, 66)
CHEEKS = [(37, 52, 8, 6), (75, 52, 8, 6)]

MOODS = {
    "happy":     dict(ew=7, eh=9, edy=0, bl=0, br=0, bly=-1, bry=-1, ms=20, me=160, msz=12, mdy=0, ch=200, ear=150, tail=12),
    "sleepy":    dict(ew=8, eh=2, edy=2, bl=-60, br=60, bly=1, bry=1, ms=70, me=110, msz=8, mdy=2, ch=0, ear=380, tail=0),
    "surprised": dict(ew=9, eh=11, edy=-1, bl=0, br=0, bly=-3, bry=-3, ms=0, me=360, msz=8, mdy=2, ch=0, ear=60, tail=4),
    "sad":       dict(ew=7, eh=8, edy=1, bl=-160, br=160, bly=-1, bry=-1, ms=210, me=330, msz=12, mdy=5, ch=0, ear=450, tail=2),
    "angry":     dict(ew=7, eh=7, edy=1, bl=220, br=-220, bly=1, bry=1, ms=220, me=320, msz=10, mdy=5, ch=0, ear=110, tail=6),
    "curious":   dict(ew=8, eh=10, edy=0, bl=-120, br=0, bly=-3, bry=0, ms=50, me=130, msz=9, mdy=1, ch=60, ear=170, tail=8),
}


def rgba(c, a=255):
    v = Image.new("RGBA", (1, 1), c).getpixel((0, 0))
    return (v[0], v[1], v[2], a)


def pill(img, x, y, w, h, color, rot=0, px=None, py=None, alpha=255, radius=None):
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    r = min(w, h) / 2 if radius is None else radius
    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=r, fill=rgba(color, alpha))
    if rot:
        cx = x + (px if px is not None else w / 2)
        cy = y + (py if py is not None else h / 2)
        layer = layer.rotate(-rot / 10.0, resample=Image.BICUBIC, center=(cx, cy))
    img.alpha_composite(layer)


def part(img, ox, oy, p, s, alpha=255):
    x, y, w, h, c, rot, px, py = p
    pill(img, ox + x * s, oy + y * s, w * s, h * s, c, rot, px * s if rot else None, py * s if rot else None, alpha)


def arc(img, ox, oy, cx, cy, size, start, end, color, s, width=2):
    d = ImageDraw.Draw(img)
    box = [ox + (cx - size / 2) * s, oy + (cy - size / 2) * s, ox + (cx + size / 2) * s - 1, oy + (cy + size / 2) * s - 1]
    if end - start >= 360:
        d.ellipse(box, outline=color, width=width * s)
    else:
        d.arc(box, start, end, fill=color, width=width * s)


def draw_kanguru(img, ox, oy, mood, s=1):
    m = MOODS[mood]
    part(img, ox, oy, TAIL_BASE, s)
    part(img, ox, oy, TAIL_TIP, s)
    for f in FEET:
        part(img, ox, oy, f, s)
    part(img, ox, oy, LOWER_BODY, s)
    part(img, ox, oy, CHEST, s)
    part(img, ox, oy, BELLY_R, s)
    arc(img, ox, oy, POUCH["cx"], POUCH["cy"], POUCH["size"], POUCH["start"], POUCH["end"], POUCH_C, s)
    for a in ARMS:
        part(img, ox, oy, a, s)
    # G: ears (rotated with their inner part), head, face
    for e in EARS:
        layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
        ex, ey = ox + e["x"] * s, oy + e["y"] * s
        pill(layer, ex, ey, e["w"] * s, e["h"] * s, BODY)
        ix, iy, iw, ih = EAR_INNER
        pill(layer, ex + ix * s, ey + iy * s, iw * s, ih * s, EAR_IN)
        rot = e["side"] * m["ear"]
        if rot:
            layer = layer.rotate(-rot / 10.0, resample=Image.BICUBIC, center=(ex + e["px"] * s, ey + e["py"] * s))
        img.alpha_composite(layer)
    part(img, ox, oy, (*HEAD, BODY, 0, 0, 0), s)
    part(img, ox, oy, (*MUZZLE_R, MUZZLE, 0, 0, 0), s)
    for (cx, cy) in EYE_C:
        w, h = m["ew"], m["eh"]
        part(img, ox, oy, (cx - w // 2, cy - h // 2 + m["edy"], w, h, DARK, 0, 0, 0), s)
        if h >= 5:
            part(img, ox, oy, (cx - w // 2 + 1, cy - h // 2 + m["edy"] + 1, 3, 3, "#FFFFFF", 0, 0, 0), s)
    for i, (cx, cy) in enumerate(BROW_C):
        bw, bh = BROW_WH
        rot = m["bl"] if i == 0 else m["br"]
        dy = m["bly"] if i == 0 else m["bry"]
        part(img, ox, oy, (cx - bw // 2, cy - bh // 2 + dy, bw, bh, DARK, rot, bw // 2, bh // 2), s)
    part(img, ox, oy, (*NOSE, DARK, 0, 0, 0), s)
    arc(img, ox, oy, MOUTH_C[0], MOUTH_C[1] + m["mdy"], m["msz"], m["ms"], m["me"], DARK, s)
    if m["ch"]:
        for c in CHEEKS:
            part(img, ox, oy, (*c, CHEEK, 0, 0, 0), s, alpha=m["ch"])


POUCH_C = POUCH_COLOR = "#C99E70"


def font(path, size):
    try:
        return ImageFont.truetype(path, size)
    except OSError:
        return ImageFont.load_default()


def home(mood, inter, mono, scale=2):
    S = 240
    img = Image.new("RGBA", (S, S), (0, 0, 0, 255))
    d = ImageDraw.Draw(img)
    f14, f52 = font(inter, 14), font(mono, 52)
    d.text((120 - 34, 16 + 8), "wifi", font=font(inter, 9), fill=ACCENT, anchor="mm")
    d.text((120 + 14, 16 + 9), "[|||] %87", font=f14, fill="#FFFFFF", anchor="mm")
    d.text((120, 34 + 20), "14:07", font=f52, fill="#FFFFFF", anchor="mm")
    d.text((120, 80 + 9), "19 Kasım Perşembe", font=f14, fill=MUTED, anchor="mm")
    draw_kanguru(img, 60, 240 - 10 - 124, mood)
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).ellipse([0, 0, S - 1, S - 1], fill=255)
    out = Image.new("RGBA", (S, S), (40, 40, 40, 255))
    out.paste(img, (0, 0), mask)
    return out.resize((S * scale, S * scale), Image.LANCZOS)


def zoom_sheet(out):
    s = 4
    tiles = []
    for mood in MOODS:
        img = Image.new("RGBA", (124 * s, 128 * s), (0, 0, 0, 255))
        draw_kanguru(img, 2 * s, 2 * s, mood, s)
        tiles.append(img)
    w, h = tiles[0].size
    sheet = Image.new("RGBA", (w * 3 + 40, h * 2 + 30), (24, 24, 24, 255))
    for i, t in enumerate(tiles):
        sheet.paste(t, (10 + (i % 3) * (w + 10), 10 + (i // 3) * (h + 10)))
    sheet.save(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="kanguru_sheet.png")
    ap.add_argument("--zoom", action="store_true", help="large character-only sheet")
    ap.add_argument("--inter", default="/usr/share/fonts/opentype/inter/Inter-Medium.otf")
    ap.add_argument("--mono", default="/mnt/skills/examples/canvas-design/canvas-fonts/JetBrainsMono-Bold.ttf")
    a = ap.parse_args()
    if a.zoom:
        zoom_sheet(a.out)
        print("wrote", os.path.abspath(a.out))
        return
    tiles = [home(mood, a.inter, a.mono) for mood in MOODS]
    w, h = tiles[0].size
    sheet = Image.new("RGBA", (w * 3 + 40, h * 2 + 60), (24, 24, 24, 255))
    d = ImageDraw.Draw(sheet)
    for i, (mood, t) in enumerate(zip(MOODS, tiles)):
        x, y = 10 + (i % 3) * (w + 10), 10 + (i // 3) * (h + 30)
        sheet.paste(t, (x, y))
        d.text((x + w // 2, y + h + 12), mood, fill="#DDDDDD", anchor="mm", font=font(a.inter, 18))
    sheet.save(a.out)
    print("wrote", os.path.abspath(a.out))


if __name__ == "__main__":
    main()
