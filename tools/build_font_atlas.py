#!/usr/bin/env python3
"""
Builds 4 crisp anti-aliased proportional font atlases into assets/sprites/fonts_hd.pak.
Binary format:
  Header: "DFNT" (4 bytes), uint32 version=1, uint32 font_count=4
  Per font:
    uint32 atlas_w, atlas_h
    Glyph[95] (ASCII 32..126): uint16 x, y, w, h; int16 xoff, yoff; uint16 xadvance
    uint8 alpha[atlas_w * atlas_h]
"""
import os
import struct
from PIL import Image, ImageDraw, ImageFont

OUT_PATH = r"c:\Users\adam\code\Duffer\assets\sprites\fonts_hd.pak"

FONT_SPECS = [
    ("SM",    [r"C:\Windows\Fonts\segoeui.ttf",  r"C:\Windows\Fonts\arial.ttf"],  15, 0),
    ("MD",    [r"C:\Windows\Fonts\segoeuib.ttf", r"C:\Windows\Fonts\arialbd.ttf"], 19, 1),
    ("LG",    [r"C:\Windows\Fonts\segoeuib.ttf", r"C:\Windows\Fonts\arialbd.ttf"], 26, 1),
    ("TITLE", [r"C:\Windows\Fonts\georgiab.ttf", r"C:\Windows\Fonts\segoeuib.ttf", r"C:\Windows\Fonts\arialbd.ttf"], 54, 1),
]

FIRST_CH = 32
LAST_CH = 126
NUM_CH = LAST_CH - FIRST_CH + 1


def load_font(candidates, size):
    for path in candidates:
        if os.path.exists(path):
            return ImageFont.truetype(path, size=size), path
    return ImageFont.load_default(), "<default>"


def bake_atlas(name, candidates, size, extra_pad):
    font, fpath = load_font(candidates, size)
    ascent, descent = font.getmetrics() if hasattr(font, "getmetrics") else (size, max(4, size // 4))
    pad = 2 + extra_pad

    glyph_imgs = []
    metrics = []
    max_h = 0
    total_area = 0

    for code in range(FIRST_CH, LAST_CH + 1):
        ch = chr(code)
        adv = font.getlength(ch) if hasattr(font, "getlength") else size * 0.6
        bbox = font.getbbox(ch) if hasattr(font, "getbbox") else (0, 0, int(adv), size)
        bx0, by0, bx1, by1 = bbox
        gw = max(0, int(bx1 - bx0))
        gh = max(0, int(by1 - by0))
        if gw > 0 and gh > 0:
            im = Image.new("L", (gw + pad * 2, gh + pad * 2), 0)
            dr = ImageDraw.Draw(im)
            dr.text((pad - bx0, pad - by0), ch, fill=255, font=font)
            cw, ch_h = im.size
        else:
            im = None
            cw, ch_h = 0, 0
        glyph_imgs.append(im)
        metrics.append((cw, ch_h, int(bx0 - pad), int(by0 - pad), max(1, int(round(adv)))))
        if ch_h > max_h:
            max_h = ch_h
        total_area += (cw + 2) * (ch_h + 2)

    atlas_w = 512 if size <= 26 else 1024
    # Pack rows
    cx, cy, row_h = 1, 1, 0
    positions = []
    for im in glyph_imgs:
        if im is None:
            positions.append((0, 0))
            continue
        cw, ch_h = im.size
        if cx + cw + 2 >= atlas_w:
            cx = 1
            cy += row_h + 2
            row_h = 0
        positions.append((cx, cy))
        cx += cw + 2
        if ch_h > row_h:
            row_h = ch_h
    atlas_h = max(32, cy + row_h + 2)
    # Round atlas_h up to multiple of 4
    atlas_h = (atlas_h + 3) & ~3

    atlas = Image.new("L", (atlas_w, atlas_h), 0)
    packed_metrics = []
    for (cw, ch_h, xoff, yoff, xadv), (px, py), im in zip(metrics, positions, glyph_imgs):
        if im is not None:
            atlas.paste(im, (px, py))
        packed_metrics.append((px, py, cw, ch_h, xoff, yoff, xadv))

    print(f"  Baked {name:5s} ({os.path.basename(fpath)} @ {size}px): {atlas_w}x{atlas_h}, ascent={ascent}")
    return atlas_w, atlas_h, packed_metrics, atlas.tobytes()


def main():
    os.makedirs(os.path.dirname(OUT_PATH), exist_ok=True)
    print("Baking HD anti-aliased font atlases...")
    atlases = [bake_atlas(*spec) for spec in FONT_SPECS]
    with open(OUT_PATH, "wb") as f:
        f.write(b"DFNT")
        f.write(struct.pack("<II", 1, len(atlases)))
        for aw, ah, metrics, raw in atlases:
            f.write(struct.pack("<II", aw, ah))
            for px, py, cw, ch_h, xoff, yoff, xadv in metrics:
                f.write(struct.pack("<HHHHhhH", px, py, cw, ch_h, xoff, yoff, xadv))
            f.write(raw)
    sz_kb = os.path.getsize(OUT_PATH) / 1024.0
    print(f"Saved {OUT_PATH} ({sz_kb:.1f} KB)")


if __name__ == "__main__":
    main()
