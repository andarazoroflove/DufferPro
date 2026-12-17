import os
from collections import deque
from PIL import Image, ImageDraw

ARTIFACT_DIR = r"C:\Users\adam\.gemini\antigravity\brain\1c635384-03d5-4087-b256-c838f707f215"
OUT_PNG_DIR = r"c:\Users\adam\code\Duffer\assets\sprites"
OUT_HEADER = r"c:\Users\adam\code\Duffer\src\sim_sprites.h"

SPRITE_SPECS = [
    ("SIM_SPR_CLUBHOUSE",  "clubhouse_bushwood_1797521844196.jpg", "clubhouse_bushwood.png", 148, 140, 0.50, 0.86),
    ("SIM_SPR_SNACK_SHACK","snack_shack_1797521843386.jpg",        "snack_shack.png",        82,  76,  0.52, 0.82),
    ("SIM_SPR_LIGHTHOUSE", "lighthouse_sprite_1797521851770.jpg",  "lighthouse.png",         104, 118, 0.48, 0.82),
    ("SIM_SPR_TV_TOWER",   "tv_tower_1797521849352.jpg",           "tv_tower.png",           72,  118, 0.50, 0.91),
    ("SIM_SPR_PINE",       "tree_pine_iso_1797521878467.jpg",      "tree_pine.png",          60,  86,  0.50, 0.94),
    ("SIM_SPR_OAK",        "tree_oak_1797521860364.jpg",           "tree_oak.png",           74,  78,  0.50, 0.92),
    ("SIM_SPR_FLOWERING",  "tree_flowering_1797521860664.jpg",     "tree_flowering.png",     68,  74,  0.50, 0.92),
    ("SIM_SPR_BRIDGE",     "bridge_wood_1797521863699.jpg",        "bridge_wood.png",        78,  52,  0.50, 0.65),
    ("SIM_SPR_CASTLE",     "castle_nocturnal_1797521858678.jpg",   "castle_nocturnal.png",   148, 140, 0.50, 0.86),
    ("SIM_SPR_CACTUS",     "cactus_saguaro_1797521861883.jpg",     "cactus_saguaro.png",     48,  72,  0.50, 0.95),
]


def is_pure_magenta(r, g, b):
    # Magenta has high R and B, significantly higher than G
    mag_delta = min(r, b) - g
    return mag_delta > 72 and r > 145 and b > 145


def chroma_key_magenta(img):
    img = img.convert("RGBA")
    w, h = img.size
    px = img.load()

    # Pass 1: Identify definite magenta pixels (outer + enclosed truss/branch holes)
    bg = [[False] * w for _ in range(h)]
    q = deque()

    for x in range(w):
        for y in (0, h - 1):
            r, g, b, _ = px[x, y]
            if min(r, b) - g > 30:
                bg[y][x] = True
                q.append((x, y))
    for y in range(h):
        for x in (0, w - 1):
            if not bg[y][x]:
                r, g, b, _ = px[x, y]
                if min(r, b) - g > 30:
                    bg[y][x] = True
                    q.append((x, y))

    # Flood fill from outer border + also seed enclosed pure-magenta holes
    for y in range(h):
        for x in range(w):
            r, g, b, _ = px[x, y]
            if is_pure_magenta(r, g, b) and not bg[y][x]:
                bg[y][x] = True
                q.append((x, y))

    while q:
        cx, cy = q.popleft()
        for nx, ny in ((cx - 1, cy), (cx + 1, cy), (cx, cy - 1), (cx, cy + 1)):
            if 0 <= nx < w and 0 <= ny < h and not bg[ny][nx]:
                r, g, b, _ = px[nx, ny]
                # Slightly looser threshold only when adjacent to confirmed background
                if (min(r, b) - g) > 52 and r > 130 and b > 130:
                    bg[ny][nx] = True
                    q.append((nx, ny))

    # Pass 2: Distance transform from bg mask (1..2 px fringe erosion/despill)
    for y in range(h):
        for x in range(w):
            if bg[y][x]:
                px[x, y] = (0, 0, 0, 0)
                continue

            # Check if bordering a bg pixel for soft anti-aliased edge + magenta despill
            near_bg = False
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < w and 0 <= ny < h and bg[ny][nx]:
                        near_bg = True
                        break
                if near_bg:
                    break

            r, g, b, a = px[x, y]
            mag_delta = min(r, b) - g
            if near_bg and mag_delta > 12:
                # Recover true color assuming pixel = alpha*FG + (1-alpha)*(255,0,255)
                # Compute spill proportion
                spill = min(1.0, mag_delta / 110.0)
                new_a = int(max(0, min(255, (1.0 - spill * 1.15) * 255)))
                if new_a < 24:
                    px[x, y] = (0, 0, 0, 0)
                else:
                    # Clamp R and B toward G proportionally to remove purple fringe
                    despill_cap = g + max(0, 12 - int(mag_delta * 0.25))
                    nr = min(r, max(g, despill_cap)) if r > g else r
                    nb = min(b, max(g, despill_cap)) if b > g else b
                    px[x, y] = (nr, g, nb, new_a)
            elif mag_delta > 38 and r > 150 and b > 150:
                # Despill any remaining magenta scatter inside delicate lattices/foliage
                despill_cap = g + 16
                nr = min(r, despill_cap)
                nb = min(b, despill_cap)
                px[x, y] = (nr, g, nb, a)

    return img


def process_sprite(spec):
    sym, src_name, dst_name, max_w, max_h, ax_frac, ay_frac = spec
    src_path = os.path.join(ARTIFACT_DIR, src_name)
    dst_path = os.path.join(OUT_PNG_DIR, dst_name)

    raw = Image.open(src_path)
    keyed = chroma_key_magenta(raw)

    # Trim transparent margins cleanly (ignore stray single-pixel dust with low alpha)
    alpha_band = keyed.split()[3]
    alpha_clean = alpha_band.point(lambda p: 255 if p >= 32 else 0)
    bbox = alpha_clean.getbbox()
    if bbox:
        pad = 1
        bbox = (
            max(0, bbox[0] - pad),
            max(0, bbox[1] - pad),
            min(keyed.width, bbox[2] + pad),
            min(keyed.height, bbox[3] + pad),
        )
        keyed = keyed.crop(bbox)

    # Resize preserving aspect ratio
    scale = min(max_w / float(keyed.width), max_h / float(keyed.height))
    tw = max(8, int(round(keyed.width * scale)))
    th = max(8, int(round(keyed.height * scale)))

    # Premultiplied alpha resize avoids black/gray fringes during LANCZOS
    rgba = keyed.convert("RGBA")
    r_ch, g_ch, b_ch, a_ch = rgba.split()
    # Clean RGB values of transparent pixels to neighbor average via fast premul
    r_bytes = bytearray(r_ch.tobytes())
    g_bytes = bytearray(g_ch.tobytes())
    b_bytes = bytearray(b_ch.tobytes())
    a_bytes = bytearray(a_ch.tobytes())
    for i in range(len(a_bytes)):
        af = a_bytes[i] / 255.0
        r_bytes[i] = int(r_bytes[i] * af)
        g_bytes[i] = int(g_bytes[i] * af)
        b_bytes[i] = int(b_bytes[i] * af)
    premul = Image.merge("RGBA", (
        Image.frombytes("L", rgba.size, bytes(r_bytes)),
        Image.frombytes("L", rgba.size, bytes(g_bytes)),
        Image.frombytes("L", rgba.size, bytes(b_bytes)),
        a_ch,
    ))
    resized = premul.resize((tw, th), Image.Resampling.LANCZOS)
    rr, rg, rb, ra = resized.split()
    rr_b = bytearray(rr.tobytes())
    rg_b = bytearray(rg.tobytes())
    rb_b = bytearray(rb.tobytes())
    ra_b = bytearray(ra.tobytes())
    for i in range(len(ra_b)):
        ai = ra_b[i]
        if ai < 14:
            ra_b[i] = 0
            rr_b[i] = rg_b[i] = rb_b[i] = 0
        else:
            af = ai / 255.0
            rr_b[i] = min(255, int(rr_b[i] / af))
            rg_b[i] = min(255, int(rg_b[i] / af))
            rb_b[i] = min(255, int(rb_b[i] / af))

    final_rgba = Image.merge("RGBA", (
        Image.frombytes("L", (tw, th), bytes(rr_b)),
        Image.frombytes("L", (tw, th), bytes(rg_b)),
        Image.frombytes("L", (tw, th), bytes(rb_b)),
        Image.frombytes("L", (tw, th), bytes(ra_b)),
    ))
    final_rgba.save(dst_path)

    # Quantize opaque/semi-opaque RGB cleanly into 255 colors (index 0 = transparent)
    # Force transparent pixels to dominant sprite green/gray neutral so quantizer doesn't allocate black
    opaque_rgb = final_rgba.convert("RGB")
    q_img = opaque_rgb.quantize(colors=255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    pal_raw = q_img.getpalette() or []
    palette_argb = [0x00000000] * 256
    for idx in range(min(255, len(pal_raw) // 3)):
        pr = pal_raw[idx * 3 + 0]
        pg = pal_raw[idx * 3 + 1]
        pb = pal_raw[idx * 3 + 2]
        palette_argb[idx + 1] = (0xFF << 24) | (pr << 16) | (pg << 8) | pb

    q_bytes = q_img.tobytes()
    out_indices = bytearray(tw * th)
    out_alphas = ra_b
    for i in range(tw * th):
        if out_alphas[i] == 0:
            out_indices[i] = 0
        else:
            out_indices[i] = q_bytes[i] + 1

    return {
        "sym": sym,
        "w": tw,
        "h": th,
        "anchor_x": int(round(tw * ax_frac)),
        "anchor_y": int(round(th * ay_frac)),
        "palette": palette_argb,
        "pixels": bytes(out_indices),
        "alphas": bytes(out_alphas),
        "preview_img": final_rgba,
    }


def main():
    os.makedirs(OUT_PNG_DIR, exist_ok=True)
    sprites = []
    for spec in SPRITE_SPECS:
        print(f"Processing {spec[0]}...")
        sprites.append(process_sprite(spec))

    # Build visual preview sheet (top row on SimGolf fairway green, bottom row on lake blue)
    cell_w, cell_h = 165, 155
    sheet_w = cell_w * len(sprites)
    sheet_h = cell_h * 2 + 24
    sheet = Image.new("RGBA", (sheet_w, sheet_h), (40, 128, 52, 255))
    draw = ImageDraw.Draw(sheet)
    draw.rectangle([0, cell_h, sheet_w, sheet_h], fill=(38, 102, 148, 255))
    draw.rectangle([0, cell_h * 2, sheet_w, sheet_h], fill=(20, 26, 36, 255))

    for i, sp in enumerate(sprites):
        img = sp["preview_img"]
        ox = i * cell_w + (cell_w - sp["w"]) // 2
        oy1 = (cell_h - sp["h"]) // 2
        oy2 = cell_h + (cell_h - sp["h"]) // 2
        sheet.paste(img, (ox, oy1), img)
        sheet.paste(img, (ox, oy2), img)
        draw.text((i * cell_w + 8, cell_h * 2 + 6), f"{sp['sym'][8:]} {sp['w']}x{sp['h']}", fill=(240, 240, 240, 255))

    sheet_path = os.path.join(OUT_PNG_DIR, "preview_sheet.png")
    sheet.save(sheet_path)
    print(f"Saved preview sheet: {sheet_path}")

    # Write C header src/sim_sprites.h
    total_bytes = 0
    with open(OUT_HEADER, "w", encoding="utf-8", newline="\n") as fp:
        fp.write("#ifndef SIM_SPRITES_H\n")
        fp.write("#define SIM_SPRITES_H\n\n")
        fp.write("#include <stdint.h>\n\n")
        fp.write("typedef enum {\n")
        for i, sp in enumerate(sprites):
            fp.write(f"    {sp['sym']} = {i},\n")
        fp.write(f"    SIM_SPR_COUNT = {len(sprites)}\n")
        fp.write("} SimSpriteId;\n\n")
        fp.write("typedef struct {\n")
        fp.write("    int32_t w;\n")
        fp.write("    int32_t h;\n")
        fp.write("    int32_t anchor_x;\n")
        fp.write("    int32_t anchor_y;\n")
        fp.write("    const uint32_t *palette;\n")
        fp.write("    const uint8_t *pixels;\n")
        fp.write("    const uint8_t *alphas;\n")
        fp.write("} SimSprite;\n\n")

        for sp in sprites:
            tag = sp["sym"].lower()
            fp.write(f"static const uint32_t {tag}_pal[256] = {{\n")
            for r in range(0, 256, 8):
                chunk = ", ".join(f"0x{sp['palette'][c]:08X}u" for c in range(r, r + 8))
                fp.write(f"    {chunk}{',' if r + 8 < 256 else ''}\n")
            fp.write("};\n\n")

            n = sp["w"] * sp["h"]
            total_bytes += n * 2 + 256 * 4

            fp.write(f"static const uint8_t {tag}_px[{n}] = {{\n")
            for r in range(0, n, 16):
                chunk = ",".join(f"{b:3d}" for b in sp["pixels"][r:r + 16])
                fp.write(f"    {chunk}{',' if r + 16 < n else ''}\n")
            fp.write("};\n\n")

            fp.write(f"static const uint8_t {tag}_al[{n}] = {{\n")
            for r in range(0, n, 16):
                chunk = ",".join(f"{b:3d}" for b in sp["alphas"][r:r + 16])
                fp.write(f"    {chunk}{',' if r + 16 < n else ''}\n")
            fp.write("};\n\n")

        fp.write("static const SimSprite g_sim_sprites[SIM_SPR_COUNT] = {\n")
        for i, sp in enumerate(sprites):
            tag = sp["sym"].lower()
            comma = "," if i + 1 < len(sprites) else ""
            fp.write(f"    {{ {sp['w']}, {sp['h']}, {sp['anchor_x']}, {sp['anchor_y']}, {tag}_pal, {tag}_px, {tag}_al }}{comma}\n")
        fp.write("};\n\n")
        fp.write("static inline const SimSprite *sim_get_sprite(SimSpriteId id) {\n")
        fp.write("    if (id < 0 || id >= SIM_SPR_COUNT) return &g_sim_sprites[0];\n")
        fp.write("    return &g_sim_sprites[id];\n")
        fp.write("}\n\n")
        fp.write("#endif /* SIM_SPRITES_H */\n")

    print(f"Generated {OUT_HEADER} ({total_bytes / 1024.0:.1f} KB data across {len(sprites)} sprites)")


if __name__ == "__main__":
    main()
