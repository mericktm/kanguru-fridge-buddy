#!/usr/bin/env python3
"""
Kanguru Fridge Buddy - LVGL 9 bitmap font generator.

Renders only the glyphs the firmware needs (ASCII, Turkish letters, a few
symbols) from a TTF/OTF font into LVGL's lv_font_fmt_txt C format
(4 bpp, plain bitmaps, no kerning). Works offline: needs Pillow only.

The packing follows lv_font_fmt_txt.c: every glyph starts on a byte
boundary, pixels are a continuous nibble stream (high nibble first)
that does NOT restart on each row.

Glyph placement (as LVGL draws it):
    top of box = line_top + (line_height - base_line) - box_h - ofs_y
so ofs_y is the bottom of the glyph box measured upward from the baseline.

Usage:
    python3 kfb_fontgen.py --font Inter-Medium.otf --size 16 --name kfb_font_ui_16 \
        --charset ui --out ../../firmware/components/kfb_ui/fonts/kfb_font_ui_16.c \
        --preview "Perşembe 19 Kasım" --preview-out /tmp/p.png
"""
import argparse
import os

from PIL import Image, ImageDraw, ImageFont

TURKISH = "çÇğĞıİöÖşŞüÜ"
CHARSETS = {
    # Printable ASCII + Turkish + degree, middle dot, en dash, ellipsis
    "ui": "".join(chr(c) for c in range(0x20, 0x7F)) + TURKISH + "°·–…",
    # Clock digits only
    "clock": "0123456789:- °",
}


def render_glyph(font, ch):
    """Returns (adv_px_float, box_w, box_h, ofs_x, ofs_y, alpha_rows[list[list[int]]])."""
    adv = font.getlength(ch)
    x0, y0, x1, y1 = font.getbbox(ch, anchor="ls")
    w, h = x1 - x0, y1 - y0
    if w <= 0 or h <= 0:
        return adv, 0, 0, 0, 0, []
    pad = 4
    img = Image.new("L", (w + 2 * pad, h + 2 * pad), 0)
    ImageDraw.Draw(img).text((pad - x0, pad - y0), ch, font=font, fill=255, anchor="ls")
    img = img.crop((pad, pad, pad + w, pad + h))
    rows = [[img.getpixel((x, y)) for x in range(w)] for y in range(h)]
    # trim fully empty rows/columns that antialiasing bboxes sometimes include
    while rows and not any(rows[0]):
        rows.pop(0); y0 += 1
    while rows and not any(rows[-1]):
        rows.pop(); y1 -= 1
    if not rows:
        return adv, 0, 0, 0, 0, []
    while all(r[0] == 0 for r in rows):
        rows = [r[1:] for r in rows]; x0 += 1
    while all(r[-1] == 0 for r in rows):
        rows = [r[:-1] for r in rows]; x1 -= 1
    w, h = x1 - x0, y1 - y0
    return adv, w, h, x0, -y1, rows


def pack4(rows):
    """Continuous nibble stream, high nibble first, padded to a byte."""
    out = bytearray()
    nib = []
    for r in rows:
        for v in r:
            nib.append((v * 15 + 127) // 255)
    if len(nib) % 2:
        nib.append(0)
    for i in range(0, len(nib), 2):
        out.append((nib[i] << 4) | nib[i + 1])
    return bytes(out)


def build(font_path, size, charset):
    font = ImageFont.truetype(font_path, size)
    chars = sorted(set(charset), key=ord)
    glyphs = []
    for ch in chars:
        adv, bw, bh, ox, oy, rows = render_glyph(font, ch)
        glyphs.append(dict(ch=ch, cp=ord(ch), adv=adv, w=bw, h=bh, ox=ox, oy=oy, data=pack4(rows) if rows else b""))
    ascent, descent = font.getmetrics()
    return font, glyphs, ascent, descent


def tight_metrics(glyphs):
    top = max((g["oy"] + g["h"]) for g in glyphs if g["h"]) if glyphs else 0
    bottom = min((g["oy"]) for g in glyphs if g["h"]) if glyphs else 0
    return top, max(0, -bottom)


def check_ranges(glyphs):
    for g in glyphs:
        assert 0 <= g["w"] <= 255 and 0 <= g["h"] <= 255, g["ch"]
        assert -128 <= g["ox"] <= 127 and -128 <= g["oy"] <= 127, g["ch"]
        assert round(g["adv"] * 16) < 4096, g["ch"]


def emit_c(name, font_path, size, glyphs, line_height, base_line, fallback, out_path):
    check_ranges(glyphs)
    # Contiguous runs of 3+ code points become FORMAT0_TINY cmaps; all other
    # code points go into one SPARSE_TINY cmap placed LAST. LVGL returns from
    # the first cmap whose range contains the letter, and contiguous ranges
    # only contain their own code points, so this order is safe.
    by_cp = sorted(glyphs, key=lambda g: g["cp"])
    runs, cur = [], [by_cp[0]]
    for g in by_cp[1:]:
        if g["cp"] == cur[-1]["cp"] + 1:
            cur.append(g)
        else:
            runs.append(cur); cur = [g]
    runs.append(cur)
    contiguous = [r for r in runs if len(r) >= 3]
    sparse = sorted([g for r in runs if len(r) < 3 for g in r], key=lambda g: g["cp"])
    ordered = [g for r in contiguous for g in r] + sparse

    bitmap = bytearray()
    dsc_lines = ["    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id 0: reserved */"]
    for g in ordered:
        idx = len(bitmap)
        bitmap += g["data"]
        dsc_lines.append(
            "    {.bitmap_index = %d, .adv_w = %d, .box_w = %d, .box_h = %d, .ofs_x = %d, .ofs_y = %d} /* U+%04X %s */"
            % (idx, round(g["adv"] * 16), g["w"], g["h"], g["ox"], g["oy"], g["cp"],
               g["ch"] if g["ch"] not in "\\*/" and g["cp"] > 0x20 else "")
        )
    assert len(bitmap) < (1 << 20)

    cmaps = []
    unicode_lists = ""
    next_id = 1
    for r in contiguous:
        cmaps.append(
            "    {.range_start = %d, .range_length = %d, .glyph_id_start = %d, .unicode_list = NULL, "
            ".glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY}"
            % (r[0]["cp"], len(r), next_id))
        next_id += len(r)
    if sparse:
        start = sparse[0]["cp"]
        offs = [g["cp"] - start for g in sparse]
        assert offs[-1] < 65536
        unicode_lists = "static const uint16_t unicode_list_sparse[] = {\n    %s\n};\n\n" % ", ".join("0x%x" % o for o in offs)
        cmaps.append(
            "    {.range_start = %d, .range_length = %d, .glyph_id_start = %d, .unicode_list = unicode_list_sparse, "
            ".glyph_id_ofs_list = NULL, .list_length = %d, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY}"
            % (start, offs[-1] + 1, next_id, len(offs)))

    hex_lines = []
    for i in range(0, len(bitmap), 16):
        hex_lines.append("    " + ", ".join("0x%02x" % b for b in bitmap[i:i + 16]) + ",")

    chars_desc = "".join(g["ch"] for g in ordered)
    fallback_decl = "LV_FONT_DECLARE(%s)\n" % fallback if fallback else ""
    src = f"""/*
 * {name} - generated by tools/fontgen/kfb_fontgen.py. Do not edit by hand.
 * Source font: {os.path.basename(font_path)} (SIL Open Font License 1.1, see LICENSE-fonts.txt)
 * Size: {size} px, 4 bpp, {len(ordered)} glyphs, line height {line_height}, base line {base_line}
 * Characters: {chars_desc.replace('*/', '* /')}
 */
#include "lvgl.h"

#ifndef LV_ATTRIBUTE_LARGE_CONST
#define LV_ATTRIBUTE_LARGE_CONST
#endif

{fallback_decl}
static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {{
{chr(10).join(hex_lines) if hex_lines else "    0x00,"}
}};

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {{
{("," + chr(10)).join(dsc_lines)}
}};

{unicode_lists}static const lv_font_fmt_txt_cmap_t cmaps[] = {{
{("," + chr(10)).join(cmaps)}
}};

static const lv_font_fmt_txt_dsc_t font_dsc = {{
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = {len(cmaps)},
    .bpp = 4,
    .kern_classes = 0,
    .bitmap_format = LV_FONT_FMT_TXT_PLAIN,
}};

const lv_font_t {name} = {{
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
    .line_height = {line_height},
    .base_line = {base_line},
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = -1,
    .underline_thickness = 1,
    .dsc = &font_dsc,
    .fallback = {('&' + fallback) if fallback else 'NULL'},
    .user_data = NULL,
}};
"""
    with open(out_path, "w", encoding="utf-8") as f:
        f.write(src)
    return ordered, bytes(bitmap)


def unpack4(data, w, h):
    """Decode exactly like lv_font_get_bitmap_fmt_txt (bpp 4, plain)."""
    px = []
    i = 0
    bi = 0
    for _ in range(h):
        row = []
        for _ in range(w):
            if i == 0:
                row.append((data[bi] >> 4) * 17)
            else:
                row.append((data[bi] & 0xF) * 17)
                bi += 1
            i ^= 1
        px.append(row)
    return px


def preview(ordered, bitmap, line_height, base_line, text, out_png, scale=3):
    """Lays out text with LVGL's placement rule from the packed data."""
    by_cp = {}
    idx = 0
    for g in ordered:
        by_cp[g["cp"]] = (g, idx)
        idx += len(g["data"])
    width = int(sum(by_cp[ord(c)][0]["adv"] for c in text if ord(c) in by_cp)) + 8
    img = Image.new("L", (width, line_height + 4), 0)
    pen = 4.0
    for c in text:
        if ord(c) not in by_cp:
            continue
        g, off = by_cp[ord(c)]
        if g["w"]:
            px = unpack4(bitmap[off:off + len(g["data"])], g["w"], g["h"])
            top = 2 + (line_height - base_line) - g["h"] - g["oy"]
            left = int(pen) + g["ox"]
            for y in range(g["h"]):
                for x in range(g["w"]):
                    if 0 <= left + x < img.width and 0 <= top + y < img.height:
                        img.putpixel((left + x, top + y), max(img.getpixel((left + x, top + y)), px[y][x]))
        pen += round(g["adv"] * 16) / 16.0
    img = img.resize((img.width * scale, img.height * scale), Image.NEAREST)
    img.save(out_png)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--font", required=True)
    ap.add_argument("--size", type=int, required=True)
    ap.add_argument("--name", required=True)
    ap.add_argument("--charset", default="ui", choices=sorted(CHARSETS))
    ap.add_argument("--tight", action="store_true", help="line height from the included glyphs only")
    ap.add_argument("--fallback", default="", help="LVGL font used for missing glyphs (e.g. symbols)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--preview", default="")
    ap.add_argument("--preview-out", default="")
    a = ap.parse_args()

    _, glyphs, ascent, descent = build(a.font, a.size, CHARSETS[a.charset])
    if a.tight:
        ascent, descent = tight_metrics(glyphs)
    line_height, base_line = ascent + descent, descent
    ordered, bitmap = emit_c(a.name, a.font, a.size, glyphs, line_height, base_line, a.fallback, a.out)
    print(f"{a.name}: {len(ordered)} glyphs, {len(bitmap)} bitmap bytes, line_height {line_height}, base_line {base_line}")
    if a.preview and a.preview_out:
        preview(ordered, bitmap, line_height, base_line, a.preview, a.preview_out)


if __name__ == "__main__":
    main()
