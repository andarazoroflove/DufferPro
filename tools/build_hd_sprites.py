#!/usr/bin/env python3
"""
Duffer Pro 3.0 — Late-2010s 4x HD Sprite Pack Builder (810 PBR-Shaded HD Sprites)
Generates:
  - assets/sprites/sprites_hd.pak  (DSPK v3 RLE-compressed binary pack)
  - src/sim_sprites.h              (810-sprite SimSpriteId enum + SIM_SPR_VARIANTS = 32)
  - src/sim_sprites.c              (Fast lazy RLE runtime loader for sprites_hd.pak)
  - assets/sprites/preview_hd_v3.png
"""
import math
import os
import struct
import subprocess
from collections import deque
from PIL import Image, ImageChops, ImageDraw, ImageEnhance, ImageFilter, ImageOps

ARTIFACT_DIR = r"C:\Users\adam\.gemini\antigravity\brain\1c635384-03d5-4087-b256-c838f707f215"
SPRITE_SRC_DIR = r"c:\Users\adam\code\Duffer\assets\sprites_src"
OUT_PNG_DIR = r"c:\Users\adam\code\Duffer\assets\sprites"
OUT_PAK = r"c:\Users\adam\code\Duffer\assets\sprites\sprites_hd.pak"
OUT_HEADER = r"c:\Users\adam\code\Duffer\src\sim_sprites.h"
OUT_SOURCE = r"c:\Users\adam\code\Duffer\src\sim_sprites.c"
OUT_PREVIEW = r"c:\Users\adam\code\Duffer\assets\sprites\preview_hd_v3.png"

SIM_SPR_VARIANTS = 32

# 10 Existing Hero Masters
HERO_MASTER_SPECS = [
    ("SIM_SPR_CLUBHOUSE",    "clubhouse_bushwood_1797521844196.jpg",                 304, 286, 0.50, 0.86),
    ("SIM_SPR_SNACK_SHACK",  "snack_shack_1797521843386.jpg",                        168, 156, 0.52, 0.82),
    ("SIM_SPR_LIGHTHOUSE",   "lighthouse_sprite_1797521851770.jpg",                  212, 240, 0.48, 0.82),
    ("SIM_SPR_TV_TOWER",     "tv_tower_1797521849352.jpg",                           148, 240, 0.50, 0.91),
    ("SIM_SPR_BRIDGE",       "bridge_wood_1797521863699.jpg",                        160, 108, 0.50, 0.65),
    ("SIM_SPR_CASTLE",       "castle_nocturnal_1797521858678.jpg",                   316, 296, 0.50, 0.86),
    ("SIM_SPR_BURNING_MAN",  "burning_man_effigy_sprite_hex_1797613387182.jpg",      276, 312, 0.50, 0.88),
    ("SIM_SPR_CADDY_SHACK",  "caddy_shack_iso_1797613340428.jpg",                    212, 192, 0.50, 0.84),
    ("SIM_SPR_GUMBALL_UP",   "gumball_machine_isometric_sprite_1797613344119.jpg",    50,  70, 0.50, 0.92),
    ("SIM_SPR_GUMBALL_DOWN", "knocked_over_gumball_machine_sprite_1797613339020.jpg", 70,  50, 0.50, 0.85),
]

# 19 Scenery Families (each expanded to 32 distinct late-2010s HD variants: 19 * 32 = 608!)
SCENERY_FAMILIES = [
    ("PINE", [
        ("tree_pine_iso_1797521878467.jpg",                      124, 176, 0.50, 0.94),
        ("douglas_fir_sprite_iso_1797621496987.jpg",             128, 180, 0.50, 0.94),
        ("scotch_pine_twin_isometric_sprite_1797621518206.jpg",  132, 176, 0.50, 0.94),
        ("simgolf_coastal_pine_sprite_1797621529574.jpg",        128, 180, 0.50, 0.94),
        ("tree_pine_1797521851429.jpg",                          122, 174, 0.50, 0.94),
        ("scotch_pine_twin_sprite_1797621476641.jpg",            130, 176, 0.50, 0.94),
    ]),
    ("OAK", [
        ("tree_oak_1797521860364.jpg",                           152, 160, 0.50, 0.92),
        ("simgolf_sugar_maple_sprite_1797621475988.jpg",         152, 164, 0.50, 0.92),
        ("weeping_willow_sprite_1797621530577.jpg",              156, 164, 0.50, 0.92),
        ("paper_birch_cluster_sprite_1797621487845.jpg",         148, 168, 0.50, 0.92),
    ]),
    ("FLOWERING", [
        ("tree_flowering_1797521860664.jpg",                     140, 152, 0.50, 0.92),
        ("southern_white_magnolia_sprite_1797621494259.jpg",     144, 156, 0.50, 0.92),
        ("laburnum_tree_sprite_iso_1797621562322.jpg",           144, 156, 0.50, 0.92),
        ("simgolf_redbud_crabapple_sprite_v2_1797621505267.jpg", 144, 156, 0.50, 0.92),
        ("simgolf_redbud_crabapple_tree_1797621479154.jpg",      140, 152, 0.50, 0.92),
        ("laburnum_tree_sprite_1797621537393.jpg",               142, 154, 0.50, 0.92),
    ]),
    ("BUSH_LUSH", [
        ("azalea_shrub_cluster_sprite_1797613454708.jpg",         84,  64, 0.50, 0.85),
        ("simgolf_boxwood_topiary_sprite_1797621529348.jpg",      88,  68, 0.50, 0.85),
        ("hydrangea_shrub_sprite_v2_1797621572121.jpg",           88,  68, 0.50, 0.85),
        ("simgolf_fern_holly_thicket_1797621491009.jpg",          88,  68, 0.50, 0.85),
        ("hydrangea_shrub_sprite_1797621546271.jpg",              86,  66, 0.50, 0.85),
    ]),
    ("ROCK_GRANITE", [
        ("mossy_granite_boulder_cluster_1797613348057.jpg",      100,  80, 0.50, 0.82),
        ("simgolf_granite_rock_outcrop_1797621545329.jpg",       104,  84, 0.50, 0.82),
        ("mossy_creek_cobblestones_simgolf_v2_1797621571202.jpg",100,  76, 0.50, 0.82),
        ("alpine_boulder_fern_sprite_1797621491975.jpg",         104,  84, 0.50, 0.82),
        ("mossy_creek_cobblestones_sprite_1797621554920.jpg",     98,  74, 0.50, 0.82),
    ]),
    ("FLOWERS", [
        ("simgolf_wildflower_garden_bed_1797613342716.jpg",       96,  64, 0.50, 0.82),
        ("tulip_garden_bed_sprite_1797621548104.jpg",             96,  64, 0.50, 0.82),
        ("simgolf_lavender_marigold_sprite_1797621567759.jpg",    96,  64, 0.50, 0.82),
        ("simgolf_wildflower_clump_v2_1797621593337.jpg",         96,  68, 0.50, 0.82),
        ("simgolf_wildflower_clump_1797621567435.jpg",            94,  64, 0.50, 0.82),
    ]),
    ("BENCH", [
        ("park_bench_sprite_1797613451678.jpg",                   88,  68, 0.50, 0.82),
        ("simgolf_stone_bench_se_1797621568410.jpg",              92,  72, 0.50, 0.82),
        ("simgolf_bench_sprite_1797621573001.jpg",                92,  72, 0.50, 0.82),
        ("park_bench_sprite_sw_1797621633792.jpg",                92,  72, 0.50, 0.82),
    ]),
    ("GOLF_CART", [
        ("golf_cart_sprite_3d_1797613361071.jpg",                120, 100, 0.50, 0.82),
        ("golf_cart_sprite_sw_1797621636265.jpg",                120, 100, 0.50, 0.82),
        ("vip_golf_cart_se_sprite_1797621635236.jpg",            124, 104, 0.50, 0.82),
        ("desert_resort_golf_cart_sprite_1797621632434.jpg",     124, 104, 0.50, 0.82),
        ("golf_cart_sprite_1797613340926.jpg",                   118,  98, 0.50, 0.82),
    ]),
    ("FOUNTAIN", [
        ("simgolf_fountain_basin_1797613341588.jpg",             148, 112, 0.50, 0.78),
        ("simgolf_lion_fountain_sprite_1797621635168.jpg",       152, 120, 0.50, 0.80),
        ("simgolf_boulder_waterfall_pond_sprite_1797621671209.jpg",156,124,0.50, 0.80),
        ("simgolf_victorian_fountain_sprite_1797621671787.jpg",  152, 136, 0.50, 0.82),
    ]),
    ("CACTUS", [
        ("cactus_saguaro_1797521861883.jpg",                     100, 148, 0.50, 0.95),
        ("saguaro_cactus_sprite_1797621674360.jpg",              108, 156, 0.50, 0.95),
        ("simgolf_cactus_cluster_1797621680190.jpg",             104, 116, 0.50, 0.90),
        ("organ_pipe_ocotillo_sprite_1797621675240.jpg",         112, 152, 0.50, 0.94),
    ]),
    ("DESERT_PALM", [
        ("desert_fan_palm_sprite_iso_1797613355025.jpg",         152, 192, 0.50, 0.94),
        ("oasis_palm_trees_sprite_1797621726538.jpg",            160, 196, 0.50, 0.94),
        ("date_palm_simgolf_sprite_1797621734519.jpg",           152, 192, 0.50, 0.94),
        ("simgolf_mexican_fan_palm_cluster_1797621738417.jpg",   160, 196, 0.50, 0.94),
        ("desert_fan_palm_sprite_1797613332727.jpg",             150, 190, 0.50, 0.94),
    ]),
    ("JOSHUA_TREE", [
        ("joshua_tree_isometric_sprite_v2_1797613458844.jpg",    128, 168, 0.50, 0.94),
        ("simgolf_joshua_tree_sprite_1797621729385.jpg",         136, 172, 0.50, 0.94),
        ("simgolf_yucca_joshua_trees_1797621729334.jpg",         132, 168, 0.50, 0.94),
        ("joshua_tree_simgolf_sprite_1797621736656.jpg",         136, 176, 0.50, 0.94),
        ("joshua_tree_isometric_sprite_1797613435801.jpg",       126, 166, 0.50, 0.94),
    ]),
    ("DESERT_ROCK", [
        ("desert_sandstone_boulder_sprite_1797613442368.jpg",    112,  92, 0.50, 0.82),
        ("red_sandstone_arch_sprite_1797621749724.jpg",          120, 100, 0.50, 0.84),
        ("desert_sandstone_cluster_1797621783833.jpg",           116,  92, 0.50, 0.82),
        ("desert_mesa_boulder_sprite_1797621739303.jpg",         116,  96, 0.50, 0.82),
    ]),
    ("DESERT_BUSH", [
        ("desert_agave_sagebrush_sprite_1797613463487.jpg",       88,  68, 0.50, 0.85),
        ("desert_shrub_sprite_1797621750246.jpg",                 92,  72, 0.50, 0.85),
        ("banana_yucca_sprite_1797621790483.jpg",                 92,  76, 0.50, 0.86),
        ("desert_sagebrush_bunchgrass_sprite_1797621784033.jpg",  92,  72, 0.50, 0.85),
    ]),
    ("FESTIVAL_TENT", [
        ("burning_man_dj_dome_sprite_1797613340775.jpg",         208, 176, 0.50, 0.84),
        ("desert_festival_stage_canopy_sprite_v2_1797621810551.jpg",212,180,0.50,0.84),
        ("bedouin_lounge_tent_sprite_1797621786871.jpg",         208, 176, 0.50, 0.84),
        ("simgolf_festival_pavilion_sprite_1797621833567.jpg",   212, 180, 0.50, 0.84),
        ("desert_festival_stage_canopy_sprite_1797621788289.jpg",208, 176, 0.50, 0.84),
    ]),
    ("VALK_DEAD_TREE", [
        ("spooky_gnarled_dead_oak_simgolf_v3_1797613487593.jpg", 148, 180, 0.50, 0.93),
        ("simgolf_dead_elm_tree_sprite_v2_1797621854117.jpg",    152, 184, 0.50, 0.93),
        ("simgolf_dead_swamp_tree_sprite_1797621833365.jpg",     152, 184, 0.50, 0.93),
        ("dead_willow_birch_crows_sprite_1797621831776.jpg",     152, 184, 0.50, 0.93),
        ("spooky_gnarled_dead_oak_simgolf_v2_1797613463042.jpg", 148, 180, 0.50, 0.93),
        ("simgolf_dead_elm_tree_sprite_1797621833765.jpg",       150, 182, 0.50, 0.93),
    ]),
    ("VALK_AUTUMN", [
        ("haunted_autumn_maple_tree_v3_1797613497792.jpg",       156, 176, 0.50, 0.92),
        ("haunted_autumn_oak_isometric_sprite_1797621930006.jpg",156, 176, 0.50, 0.92),
        ("haunted_birch_cluster_sprite_v2_1797621930030.jpg",    152, 176, 0.50, 0.92),
        ("aspen_tree_cluster_sprite_1797621902891.jpg",          152, 180, 0.50, 0.92),
        ("haunted_autumn_maple_tree_v2_1797613472211.jpg",       154, 174, 0.50, 0.92),
        ("haunted_autumn_oak_sprite_1797621909943.jpg",          154, 174, 0.50, 0.92),
    ]),
    ("VALK_TOMBSTONE", [
        ("valkenvania_graveyard_cluster_sprite_1797613453494.jpg",108, 96, 0.50, 0.84),
        ("gothic_angel_statue_sprite_1797621903115.jpg",         108, 116, 0.50, 0.86),
        ("simgolf_gothic_crypt_sprite_v2_1797621940685.jpg",     120, 108, 0.50, 0.84),
        ("simgolf_celtic_cross_lantern_sprite_1797621968375.jpg",108, 108, 0.50, 0.85),
        ("simgolf_gothic_crypt_sprite_1797621912476.jpg",        118, 106, 0.50, 0.84),
    ]),
    ("VALK_BUSH", [
        ("valkenvania_thorn_bramble_bush_iso_1797613365344.jpg",  88,  68, 0.50, 0.85),
        ("thorny_ivy_mushroom_bush_sprite_1797621968756.jpg",     88,  72, 0.50, 0.85),
        ("simgolf_spooky_pumpkin_patch_1797621969891.jpg",        92,  72, 0.50, 0.84),
        ("briar_thicket_sprite_1797621969838.jpg",                88,  72, 0.50, 0.85),
        ("valkenvania_thorn_bramble_bush_1797613338902.jpg",      86,  66, 0.50, 0.85),
    ]),
]

_KEY_CACHE = {}


def is_pure_magenta(r, g, b):
    return (min(r, b) - g) > 72 and r > 145 and b > 145


def chroma_key_magenta(img):
    # Pre-scale huge 1024x1024 masters to 512x512 first for 4x speedup with identical 2x-HD downsampled precision
    if img.width > 540 or img.height > 540:
        img = img.resize((512, 512), Image.Resampling.LANCZOS)
    img = img.convert("RGBA")
    w, h = img.size
    px = img.load()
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
                if (min(r, b) - g) > 52 and r > 130 and b > 130:
                    bg[ny][nx] = True
                    q.append((nx, ny))
    for y in range(h):
        for x in range(w):
            if bg[y][x]:
                px[x, y] = (0, 0, 0, 0)
                continue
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
                spill = min(1.0, mag_delta / 110.0)
                new_a = int(max(0, min(255, (1.0 - spill * 1.15) * 255)))
                if new_a < 24:
                    px[x, y] = (0, 0, 0, 0)
                else:
                    despill_cap = g + max(0, 12 - int(mag_delta * 0.25))
                    nr = min(r, max(g, despill_cap)) if r > g else r
                    nb = min(b, max(g, despill_cap)) if b > g else b
                    px[x, y] = (nr, g, nb, new_a)
            elif mag_delta > 38 and r > 150 and b > 150:
                despill_cap = g + 16
                px[x, y] = (min(r, despill_cap), g, min(b, despill_cap), a)
    return img


def load_keyed(filename, is_people=False):
    key = (filename, is_people)
    if key in _KEY_CACHE:
        return _KEY_CACHE[key]
    if is_people:
        p = os.path.join(SPRITE_SRC_DIR, filename)
        im = Image.open(p).convert("RGBA")
    else:
        p = os.path.join(ARTIFACT_DIR, filename)
        im = chroma_key_magenta(Image.open(p))
    _KEY_CACHE[key] = im
    return im


def apply_pbr_relight(rgba, warmth=1.05, contrast=1.11, sharpen=True):
    """Late-2010s 4x-Detail PBR sun-key + sky-fill + local depth AO + micro-relief pass (C-accelerated Pillow)."""
    w, h = rgba.size
    r, g, b, a = rgba.split()
    rgb = Image.merge("RGB", (r, g, b))
    if sharpen and w >= 36 and h >= 36:
        # Dual-band micro-detail + local canopy/masonry relief separation
        rgb = rgb.filter(ImageFilter.UnsharpMask(radius=2.1, percent=34, threshold=5))
        rgb = rgb.filter(ImageFilter.UnsharpMask(radius=0.85, percent=78, threshold=2))
    rgb = ImageEnhance.Contrast(rgb).enhance(contrast)
    rgb = ImageEnhance.Color(rgb).enhance(1.05)
    # Directional top-left warm golden sun key vs bottom-right cool sky shadow + deep base AO
    grad = Image.new("L", (w, h), 128)
    gpx = grad.load()
    for yy in range(h):
        vy = yy / max(1.0, float(h - 1))
        ao = 0.83 + 0.21 * (1.0 - vy * vy)
        for xx in range(w):
            vx = xx / max(1.0, float(w - 1))
            sun = 1.11 - 0.18 * (0.56 * vx + 0.44 * vy)
            gpx[xx, yy] = max(0, min(255, int(round(128.0 * sun * ao))))
    rc, gc, bc = rgb.split()
    rc = ImageChops.multiply(rc, grad.point(lambda p: min(255, int(p * 2.0 * warmth))))
    gc = ImageChops.multiply(gc, grad.point(lambda p: min(255, int(p * 1.99))))
    bc = ImageChops.multiply(bc, grad.point(lambda p: min(255, int(p * 1.95 + 7))))
    return Image.merge("RGBA", (rc, gc, bc, a))


def premul_resize_norelight(rgba, max_w, max_h, aspect_x=1.0, aspect_y=1.0):
    ac = rgba.split()[3].point(lambda p: 255 if p >= 28 else 0)
    bbox = ac.getbbox()
    if bbox:
        bbox = (max(0, bbox[0] - 1), max(0, bbox[1] - 1),
                min(rgba.width, bbox[2] + 1), min(rgba.height, bbox[3] + 1))
        rgba = rgba.crop(bbox)
    scale = min(max_w / max(1.0, rgba.width * aspect_x), max_h / max(1.0, rgba.height * aspect_y))
    tw = max(8, int(round(rgba.width * aspect_x * scale)))
    th = max(8, int(round(rgba.height * aspect_y * scale)))

    r_ch, g_ch, b_ch, a_ch = rgba.split()
    pm = Image.merge("RGBA", (
        ImageChops.multiply(r_ch, a_ch),
        ImageChops.multiply(g_ch, a_ch),
        ImageChops.multiply(b_ch, a_ch),
        a_ch,
    )).resize((tw, th), Image.Resampling.LANCZOS)

    rr, rg, rb2, ra = pm.split()
    rrb = bytearray(rr.tobytes())
    rgb = bytearray(rg.tobytes())
    rbb = bytearray(rb2.tobytes())
    rab = bytearray(ra.tobytes())
    for i in range(len(rab)):
        ai = rab[i]
        if ai < 14:
            rab[i] = 0
            rrb[i] = rgb[i] = rbb[i] = 0
        else:
            af = ai / 255.0
            rrb[i] = min(255, int(rrb[i] / af))
            rgb[i] = min(255, int(rgb[i] / af))
            rbb[i] = min(255, int(rbb[i] / af))
    return Image.merge("RGBA", (
        Image.frombytes("L", (tw, th), bytes(rrb)),
        Image.frombytes("L", (tw, th), bytes(rgb)),
        Image.frombytes("L", (tw, th), bytes(rbb)),
        Image.frombytes("L", (tw, th), bytes(rab)),
    ))


def premul_resize(rgba, max_w, max_h, aspect_x=1.0, aspect_y=1.0):
    return apply_pbr_relight(premul_resize_norelight(rgba, max_w, max_h, aspect_x, aspect_y))


def fast_grade_c(rgba, hue_deg, sat_mul, bri_mul, mirror=False, is_foliage=True, preserve_skin=False):
    """100% C-level Pillow HSV + LUT color/seasonal grading (< 0.3ms per sprite!)."""
    if mirror:
        rgba = ImageOps.mirror(rgba)
    if not is_foliage:
        hue_deg *= 0.28
        sat_mul = 0.96 + (sat_mul - 1.0) * 0.38
    r, g, b, a = rgba.split()
    rgb = Image.merge("RGB", (r, g, b))
    if abs(sat_mul - 1.0) > 0.01 and not preserve_skin:
        rgb = ImageEnhance.Color(rgb).enhance(sat_mul)
    if abs(bri_mul - 1.0) > 0.01:
        rgb = ImageEnhance.Brightness(rgb).enhance(bri_mul)
    if abs(hue_deg) > 0.8:
        h_ch, s_ch, v_ch = rgb.convert("HSV").split()
        shift = int(round((hue_deg / 360.0) * 256.0)) % 256
        h_shifted = h_ch.point(lambda p: (p + shift) & 255)
        if preserve_skin:
            # Protect human skin/khaki tones (hue 5..30 out of 255) while shifting vibrant polo/hat colors!
            s_mask = s_ch.point(lambda p: 255 if p > 92 else 0)
            not_skin_h = h_ch.point(lambda p: 0 if (5 <= p <= 30) else 255)
            mask = ImageChops.darker(s_mask, not_skin_h)
        else:
            mask = s_ch.point(lambda p: 255 if p > 34 else 0)
        h_final = Image.composite(h_shifted, h_ch, mask)
        rgb = Image.merge("HSV", (h_final, s_ch, v_ch)).convert("RGB")
    return Image.merge("RGBA", (*rgb.split(), a))


def compose_grove(img_a, img_b, img_c=None, wide=1.28, mir_b=True):
    """Composes 2 or 3 specimen sprites into a rich natural isometric grove/outcrop with depth AO."""
    b_im = ImageOps.mirror(img_b) if mir_b else img_b
    b_sc = b_im.resize((max(8, int(b_im.width * 0.80)), max(8, int(b_im.height * 0.80))), Image.Resampling.LANCZOS)
    # Darken back specimen slightly for depth separation
    br, bg, bb, ba = b_sc.split()
    b_sc = Image.merge("RGBA", (*ImageEnhance.Brightness(Image.merge("RGB", (br, bg, bb))).enhance(0.91).split(), ba))

    cw = int(max(img_a.width, b_sc.width) * wide) + 18
    ch = max(img_a.height, b_sc.height) + 16
    canvas = Image.new("RGBA", (cw, ch), (0, 0, 0, 0))

    # Back-right specimen
    bx = cw - b_sc.width - 2
    by = ch - b_sc.height - 8
    canvas.alpha_composite(b_sc, (max(0, bx), max(0, by)))

    if img_c is not None:
        c_sc = img_c.resize((max(8, int(img_c.width * 0.66)), max(8, int(img_c.height * 0.66))), Image.Resampling.LANCZOS)
        canvas.alpha_composite(c_sc, (2, max(0, ch - c_sc.height - 5)))
        ax = (cw - img_a.width) // 2 - 2
    else:
        ax = 2
    ay = ch - img_a.height
    canvas.alpha_composite(img_a, (max(0, ax), max(0, ay)))
    return canvas


# ==============================================================================
# PROCEDURAL 4x-DETAILED ARCHITECTURAL SIMGOLF RESORT BUILDINGS & LANDMARKS (16)
# ==============================================================================
def iso_pt(cx, cy, x, y, z):
    return (cx + (x - y) * 2.15, cy + (x + y) * 1.075 - z * 2.25)


def _tint(col, f):
    if len(col) == 4:
        return (max(0, min(255, int(col[0] * f))), max(0, min(255, int(col[1] * f))),
                max(0, min(255, int(col[2] * f))), col[3])
    return (max(0, min(255, int(col[0] * f))), max(0, min(255, int(col[1] * f))),
            max(0, min(255, int(col[2] * f))))


def draw_iso_box(dr, cx, cy, x0, y0, z0, x1, y1, z1, top_c, left_c, right_c,
                 outline=(24, 30, 38, 88), style="plain", quoins=False):
    p001 = iso_pt(cx, cy, x0, y0, z1)
    p101 = iso_pt(cx, cy, x1, y0, z1)
    p111 = iso_pt(cx, cy, x1, y1, z1)
    p011 = iso_pt(cx, cy, x0, y1, z1)
    p010 = iso_pt(cx, cy, x0, y1, z0)
    p110 = iso_pt(cx, cy, x1, y1, z0)
    p100 = iso_pt(cx, cy, x1, y0, z0)
    dr.polygon([p011, p111, p110, p010], fill=left_c, outline=outline)
    dr.polygon([p101, p111, p110, p100], fill=right_c, outline=outline)
    dr.polygon([p001, p101, p111, p011], fill=top_c, outline=outline)

    dz = z1 - z0
    if dz >= 8 and style in ("brick", "stone", "clapboard", "stucco"):
        step_z = 4.0 if style in ("brick", "clapboard") else 6.0
        n_rows = max(2, int(dz / step_z))
        for r_i in range(1, n_rows):
            zz = z0 + (dz * r_i) / n_rows
            a_l = iso_pt(cx, cy, x0, y1, zz)
            b_l = iso_pt(cx, cy, x1, y1, zz)
            c_r = iso_pt(cx, cy, x1, y0, zz)
            if style == "stucco":
                if r_i in (1, n_rows - 1):
                    dr.line([a_l, b_l], fill=_tint(left_c, 0.86), width=2)
                    dr.line([b_l, c_r], fill=_tint(right_c, 0.86), width=2)
            else:
                mc_l = _tint(left_c, 0.82 if style != "stone" else 0.78)
                mc_r = _tint(right_c, 0.82 if style != "stone" else 0.78)
                dr.line([a_l, b_l], fill=mc_l, width=1)
                dr.line([b_l, c_r], fill=mc_r, width=1)
                if style in ("brick", "stone"):
                    zz_prev = z0 + (dz * (r_i - 1)) / n_rows
                    span_x = max(1.0, x1 - x0)
                    span_y = max(1.0, y1 - y0)
                    b_w = 7.0 if style == "brick" else 10.0
                    off = 0.5 * b_w if (r_i & 1) else 0.0
                    xx = x0 + b_w - off
                    while xx < x1 - 1.5:
                        dr.line([iso_pt(cx, cy, xx, y1, zz_prev), iso_pt(cx, cy, xx, y1, zz)], fill=mc_l, width=1)
                        xx += b_w
                    yy = y0 + b_w - off
                    while yy < y1 - 1.5:
                        dr.line([iso_pt(cx, cy, x1, yy, zz_prev), iso_pt(cx, cy, x1, yy, zz)], fill=mc_r, width=1)
                        yy += b_w
        # Foundation plinth water-table band
        if dz >= 18:
            zp = z0 + min(4.5, dz * 0.14)
            dr.polygon([iso_pt(cx, cy, x0, y1, zp), iso_pt(cx, cy, x1, y1, zp), p110, p010],
                       fill=_tint(left_c, 0.84))
            dr.polygon([iso_pt(cx, cy, x1, y0, zp), iso_pt(cx, cy, x1, y1, zp), p110, p100],
                       fill=_tint(right_c, 0.84))

    if quoins and dz >= 16:
        q_l, q_r = (238, 232, 218), (206, 198, 184)
        for qz in range(int(z0) + 2, int(z1) - 3, 7):
            qw = 3.6 if ((qz // 7) & 1) == 0 else 2.2
            dr.polygon([iso_pt(cx, cy, x1 - qw, y1, qz + 4), iso_pt(cx, cy, x1, y1, qz + 4),
                        iso_pt(cx, cy, x1, y1, qz), iso_pt(cx, cy, x1 - qw, y1, qz)], fill=q_l)
            dr.polygon([iso_pt(cx, cy, x1, y1 - qw, qz + 4), iso_pt(cx, cy, x1, y1, qz + 4),
                        iso_pt(cx, cy, x1, y1, qz), iso_pt(cx, cy, x1, y1 - qw, qz)], fill=q_r)
            dr.polygon([iso_pt(cx, cy, x0, y1, qz + 4), iso_pt(cx, cy, x0 + qw, y1, qz + 4),
                        iso_pt(cx, cy, x0 + qw, y1, qz), iso_pt(cx, cy, x0, y1, qz)], fill=q_l)


def draw_iso_gable_roof(dr, cx, cy, x0, y0, x1, y1, z_base, z_peak, roof_l, roof_r, gable_c,
                        shingles=True, trim_c=(244, 238, 226)):
    ym = 0.5 * (y0 + y1)
    r0 = iso_pt(cx, cy, x0, ym, z_peak)
    r1 = iso_pt(cx, cy, x1, ym, z_peak)
    p00 = iso_pt(cx, cy, x0, y0, z_base)
    p10 = iso_pt(cx, cy, x1, y0, z_base)
    p11 = iso_pt(cx, cy, x1, y1, z_base)
    p01 = iso_pt(cx, cy, x0, y1, z_base)
    # Eave drop shadow under roof overhang
    s11 = iso_pt(cx, cy, x1 - 1.5, y1 - 0.5, z_base - 2.5)
    s01 = iso_pt(cx, cy, x0 + 1.5, y1 - 0.5, z_base - 2.5)
    dr.polygon([p01, p11, s11, s01], fill=(12, 16, 22, 85))

    dr.polygon([r0, r1, p10, p00], fill=roof_r, outline=(20, 24, 30, 110))
    dr.polygon([p10, p11, r1], fill=gable_c, outline=(36, 40, 48, 95))
    dr.polygon([r0, r1, p11, p01], fill=roof_l, outline=(20, 24, 30, 110))

    if shingles:
        n_courses = 7
        for ci in range(1, n_courses):
            s = ci / float(n_courses)
            la = (r0[0] + (p01[0] - r0[0]) * s, r0[1] + (p01[1] - r0[1]) * s)
            lb = (r1[0] + (p11[0] - r1[0]) * s, r1[1] + (p11[1] - r1[1]) * s)
            dr.line([la, lb], fill=_tint(roof_l, 0.76), width=2)
            hl_a = (la[0], la[1] - 1.2)
            hl_b = (lb[0], lb[1] - 1.2)
            dr.line([hl_a, hl_b], fill=_tint(roof_l, 1.14), width=1)
            # Individual shingle/tile joints
            n_tiles = max(4, int(abs(x1 - x0) / 5.5))
            s_prev = (ci - 1) / float(n_courses)
            pa0 = (r0[0] + (p01[0] - r0[0]) * s_prev, r0[1] + (p01[1] - r0[1]) * s_prev)
            pb0 = (r1[0] + (p11[0] - r1[0]) * s_prev, r1[1] + (p11[1] - r1[1]) * s_prev)
            for ti in range(1, n_tiles):
                u = (ti + (0.45 if (ci & 1) else 0.0)) / float(n_tiles)
                if u >= 0.98:
                    continue
                q0 = (pa0[0] + (pb0[0] - pa0[0]) * u, pa0[1] + (pb0[1] - pa0[1]) * u)
                q1 = (la[0] + (lb[0] - la[0]) * u, la[1] + (lb[1] - la[1]) * u)
                dr.line([q0, q1], fill=_tint(roof_l, 0.80), width=1)
    # Crisp fascia & ridge beam
    dr.line([p01, p11], fill=trim_c, width=3)
    dr.line([p11, r1], fill=trim_c, width=3)
    dr.line([p10, r1], fill=_tint(trim_c, 0.88), width=3)
    dr.line([r0, r1], fill=_tint(trim_c, 0.95), width=4)


def draw_iso_window_front(dr, cx, cy, x0, x1, y_wall, z0, z1, lit=True, shutters=None, flowerbox=False):
    """Multi-pane mullioned window on front-left (+Y) wall with sill, glass sheen, & warm interior glow."""
    p00 = iso_pt(cx, cy, x0, y_wall, z0)
    p10 = iso_pt(cx, cy, x1, y_wall, z0)
    p11 = iso_pt(cx, cy, x1, y_wall, z1)
    p01 = iso_pt(cx, cy, x0, y_wall, z1)
    # Outer white trim frame
    dr.polygon([p01, p11, p10, p00], fill=(244, 240, 232), outline=(64, 60, 54))
    # Inner glass pane
    ix0, ix1, iz0, iz1 = x0 + 0.9, x1 - 0.9, z0 + 1.0, z1 - 1.0
    g00 = iso_pt(cx, cy, ix0, y_wall, iz0)
    g10 = iso_pt(cx, cy, ix1, y_wall, iz0)
    g11 = iso_pt(cx, cy, ix1, y_wall, iz1)
    g01 = iso_pt(cx, cy, ix0, y_wall, iz1)
    glass_c = (255, 220, 132) if lit else (76, 112, 148)
    dr.polygon([g01, g11, g10, g00], fill=glass_c)
    # Upper glass sky reflection gradient
    gm0 = iso_pt(cx, cy, ix0, y_wall, 0.52 * (iz0 + iz1))
    gm1 = iso_pt(cx, cy, ix1, y_wall, 0.52 * (iz0 + iz1))
    dr.polygon([g01, g11, gm1, gm0], fill=(255, 242, 186) if lit else (112, 156, 194))
    # Mullion crossbars
    mx = 0.5 * (ix0 + ix1)
    dr.line([iso_pt(cx, cy, mx, y_wall, iz0), iso_pt(cx, cy, mx, y_wall, iz1)], fill=(242, 238, 228), width=2)
    dr.line([gm0, gm1], fill=(242, 238, 228), width=2)
    if shutters is not None:
        sw = 2.1
        for sx0, sx1 in ((x0 - sw, x0 - 0.2), (x1 + 0.2, x1 + sw)):
            dr.polygon([iso_pt(cx, cy, sx0, y_wall, z1), iso_pt(cx, cy, sx1, y_wall, z1),
                        iso_pt(cx, cy, sx1, y_wall, z0), iso_pt(cx, cy, sx0, y_wall, z0)],
                       fill=shutters, outline=_tint(shutters, 0.72))
    # Projecting stone sill
    draw_iso_box(dr, cx, cy, x0 - 0.8, y_wall, z0 - 1.4, x1 + 0.8, y_wall + 1.4, z0,
                 (240, 236, 226), (222, 216, 204), (192, 186, 174), outline=None)
    if flowerbox:
        draw_iso_box(dr, cx, cy, x0, y_wall + 0.4, z0 - 3.2, x1, y_wall + 2.4, z0 - 0.6,
                     (92, 64, 42), (124, 82, 52), (98, 66, 42), outline=None)
        for fx in (x0 + 1.5, 0.5 * (x0 + x1), x1 - 1.5):
            fp = iso_pt(cx, cy, fx, y_wall + 1.8, z0)
            dr.ellipse([fp[0] - 4, fp[1] - 4, fp[0] + 4, fp[1] + 3], fill=(54, 148, 62))
            dr.ellipse([fp[0] - 2, fp[1] - 5, fp[0] + 3, fp[1] - 1], fill=(238, 76, 92))


def draw_iso_window_right(dr, cx, cy, x_wall, y0, y1, z0, z1, lit=True, shutters=None):
    """Multi-pane mullioned window on front-right (+X) wall."""
    p00 = iso_pt(cx, cy, x_wall, y0, z0)
    p10 = iso_pt(cx, cy, x_wall, y1, z0)
    p11 = iso_pt(cx, cy, x_wall, y1, z1)
    p01 = iso_pt(cx, cy, x_wall, y0, z1)
    dr.polygon([p01, p11, p10, p00], fill=(224, 218, 208), outline=(56, 52, 46))
    iy0, iy1, iz0, iz1 = y0 + 0.9, y1 - 0.9, z0 + 1.0, z1 - 1.0
    g00 = iso_pt(cx, cy, x_wall, iy0, iz0)
    g10 = iso_pt(cx, cy, x_wall, iy1, iz0)
    g11 = iso_pt(cx, cy, x_wall, iy1, iz1)
    g01 = iso_pt(cx, cy, x_wall, iy0, iz1)
    dr.polygon([g01, g11, g10, g00], fill=(238, 198, 112) if lit else (62, 96, 128))
    my = 0.5 * (iy0 + iy1)
    mz = 0.52 * (iz0 + iz1)
    dr.line([iso_pt(cx, cy, x_wall, my, iz0), iso_pt(cx, cy, x_wall, my, iz1)], fill=(226, 220, 210), width=2)
    dr.line([iso_pt(cx, cy, x_wall, iy0, mz), iso_pt(cx, cy, x_wall, iy1, mz)], fill=(226, 220, 210), width=2)
    if shutters is not None:
        sw = 2.1
        sh_c = _tint(shutters, 0.86)
        for sy0, sy1 in ((y0 - sw, y0 - 0.2), (y1 + 0.2, y1 + sw)):
            dr.polygon([iso_pt(cx, cy, x_wall, sy0, z1), iso_pt(cx, cy, x_wall, sy1, z1),
                        iso_pt(cx, cy, x_wall, sy1, z0), iso_pt(cx, cy, x_wall, sy0, z0)],
                       fill=sh_c, outline=_tint(sh_c, 0.72))


def draw_iso_shrub(dr, cx, cy, x, y, z, rad=8, blossoms=None):
    """Layered 3D shaded foundation shrub / flower bush."""
    p = iso_pt(cx, cy, x, y, z)
    dr.ellipse([p[0] - rad * 1.2, p[1] - rad * 0.4, p[0] + rad * 1.2, p[1] + rad * 0.6], fill=(14, 26, 16, 105))
    for ox, oy, rr, gc in ((-rad * 0.38, 1, rad * 0.78, (36, 98, 44)),
                           (rad * 0.38, 2, rad * 0.74, (30, 84, 38)),
                           (0, -rad * 0.25, rad * 0.88, (54, 138, 58)),
                           (-rad * 0.2, -rad * 0.45, rad * 0.56, (82, 174, 74))):
        dr.ellipse([p[0] + ox - rr, p[1] + oy - rr * 0.85, p[0] + ox + rr, p[1] + oy + rr * 0.75], fill=gc)
    if blossoms:
        for bx, by in ((-rad * 0.4, -rad * 0.3), (rad * 0.25, -rad * 0.45), (rad * 0.45, -rad * 0.05), (-rad * 0.1, -rad * 0.1)):
            dr.ellipse([p[0] + bx - 2.5, p[1] + by - 2.5, p[0] + bx + 2.5, p[1] + by + 2.5], fill=blossoms)


def draw_striped_awning(dr, cx, cy, x0, x1, y_wall, y_out, z_top, z_bot, col_a, col_b=(248, 244, 234), n_stripes=7):
    dx = (x1 - x0) / float(n_stripes)
    for i in range(n_stripes):
        ax0, ax1 = x0 + i * dx, x0 + (i + 1) * dx
        c = col_a if (i % 2 == 0) else col_b
        p0 = iso_pt(cx, cy, ax0, y_wall, z_top)
        p1 = iso_pt(cx, cy, ax1, y_wall, z_top)
        p2 = iso_pt(cx, cy, ax1, y_out, z_bot)
        p3 = iso_pt(cx, cy, ax0, y_out, z_bot)
        dr.polygon([p0, p1, p2, p3], fill=c)
        # Scalloped valance fringe
        v2 = iso_pt(cx, cy, ax1, y_out, z_bot - 2.6)
        v3 = iso_pt(cx, cy, ax0, y_out, z_bot - 2.6)
        dr.polygon([p3, p2, v2, v3], fill=_tint(c, 0.86))


def build_simgolf_facility(kind, anim_phase=0.0):
    """Renders 16 richly detailed 4x-supersampled Architectural SimGolf Resort Facilities & Landmarks."""
    SS_W, SS_H = 640, 560
    im = Image.new("RGBA", (SS_W, SS_H), (0, 0, 0, 0))
    cx, cy = SS_W * 0.50, SS_H * 0.63

    # Multi-layered soft ground ambient-occlusion shadow pad
    sh = Image.new("RGBA", (SS_W, SS_H), (0, 0, 0, 0))
    sdr = ImageDraw.Draw(sh)
    sdr.ellipse([115, 245, 525, 475], fill=(8, 16, 10, 105))
    sh = sh.filter(ImageFilter.GaussianBlur(16))
    im.alpha_composite(sh)
    dr = ImageDraw.Draw(im)

    if kind == "PRO_SHOP":
        # Flagstone terrace + striped practice putting green + Tudor half-timbered brick Golf Pro Shop
        draw_iso_box(dr, cx, cy, -60, -54, 0, 60, 54, 3.5, (84, 178, 72), (56, 122, 48), (46, 102, 40))
        # Practice putting green with dual-mowed stripes & sand collar
        for st in range(6):
            yy0 = -46 + st * 15
            gc = (118, 222, 96) if (st % 2 == 0) else (104, 206, 84)
            draw_iso_box(dr, cx, cy, -8, yy0, 3.5, 54, yy0 + 15, 5.2, gc, (76, 154, 62), (66, 136, 54), outline=None)
        for px, py, fc in ((12, -26, (242, 204, 58)), (38, -10, (238, 68, 56)), (16, 20, (242, 204, 58)), (40, 28, (238, 68, 56))):
            p = iso_pt(cx, cy, px, py, 5.3)
            dr.ellipse([p[0] - 6, p[1] - 3, p[0] + 6, p[1] + 3], fill=(20, 30, 20))
            dr.line([p[0], p[1], p[0], p[1] - 38], fill=(248, 248, 250), width=3)
            dr.polygon([(p[0], p[1] - 38), (p[0] + 18, p[1] - 31), (p[0], p[1] - 24)], fill=fc)
            dr.ellipse([p[0] - 12, p[1] + 3, p[0] - 7, p[1] + 7], fill=(252, 252, 255))
        # Stone patio & Tudor brick/timber cottage
        draw_iso_box(dr, cx, cy, -54, -42, 3.5, -10, 42, 6, (206, 198, 184), (174, 166, 154), (152, 144, 132), style="stone")
        draw_iso_box(dr, cx, cy, -52, -36, 6, -14, 34, 24, (176, 86, 66), (166, 78, 58), (138, 62, 46), style="brick", quoins=True)
        draw_iso_box(dr, cx, cy, -53, -37, 24, -13, 35, 42, (244, 238, 224), (236, 228, 212), (208, 198, 182), style="stucco")
        # Tudor dark oak timber beams on upper story
        for tx in (-51, -39, -27, -15):
            dr.line([iso_pt(cx, cy, tx, 35.2, 24), iso_pt(cx, cy, tx, 35.2, 42)], fill=(74, 50, 34), width=4)
        for ty in (-35, -18, 0, 18, 33):
            dr.line([iso_pt(cx, cy, -12.8, ty, 24), iso_pt(cx, cy, -12.8, ty, 42)], fill=(62, 42, 28), width=4)
        draw_iso_window_front(dr, cx, cy, -46, -34, 35.3, 27, 38, lit=True, flowerbox=True)
        draw_iso_window_front(dr, cx, cy, -29, -18, 35.3, 27, 38, lit=True, flowerbox=True)
        draw_iso_window_right(dr, cx, cy, -13.8, -26, -10, 9, 21, lit=True)
        draw_iso_window_right(dr, cx, cy, -13.8, 8, 24, 9, 21, lit=True)
        # Striped country-club green & cream awning over display front
        draw_striped_awning(dr, cx, cy, -14, -14, -28, -28, 23, 18, (34, 118, 68))
        p_aw = [iso_pt(cx, cy, -14, -30, 23), iso_pt(cx, cy, -14, 28, 23),
                iso_pt(cx, cy, -6, 28, 17), iso_pt(cx, cy, -6, -30, 17)]
        dr.polygon(p_aw, fill=(36, 124, 72), outline=(244, 240, 228))
        for sy in range(-26, 26, 8):
            dr.polygon([iso_pt(cx, cy, -14, sy, 23), iso_pt(cx, cy, -14, sy + 4, 23),
                        iso_pt(cx, cy, -6, sy + 4, 17), iso_pt(cx, cy, -6, sy, 17)], fill=(246, 242, 230))
        draw_iso_gable_roof(dr, cx, cy, -56, -40, -10, 38, 42, 65, (52, 82, 74), (38, 64, 58), (228, 218, 202))
        # Brick chimney + foundation flowering hedges
        draw_iso_box(dr, cx, cy, -44, -12, 54, -36, -4, 72, (176, 84, 64), (162, 74, 56), (132, 58, 44), style="brick")
        for sx, sy in ((-50, 39), (-34, 39), (-18, 39), (-8, 36)):
            draw_iso_shrub(dr, cx, cy, sx, sy, 6, rad=8, blossoms=(244, 214, 92))
        return premul_resize(im, 236, 202)

    if kind == "DRIVING_RANGE":
        # Architectural Cedar & Steel Practice Range Pavilion + 4 Turf Bays + Dividers + Target Green
        draw_iso_box(dr, cx, cy, -64, -48, 0, 64, 48, 3.5, (82, 172, 68), (54, 118, 46), (46, 100, 38))
        for st in range(5):
            xx0 = -12 + st * 14
            fc = (98, 194, 78) if (st % 2 == 0) else (84, 176, 68)
            draw_iso_box(dr, cx, cy, xx0, -42, 3.5, xx0 + 14, 42, 4.2, fc, (56, 120, 48), (48, 104, 40), outline=None)
        draw_iso_box(dr, cx, cy, -58, -40, 3.5, -14, 40, 6.0, (208, 200, 188), (168, 160, 148), (146, 138, 128), style="stone")
        for i in range(4):
            yy = -32 + i * 18
            # Lush synthetic hitting mat + rubber tee + ball pyramid + golf bag stand
            draw_iso_box(dr, cx, cy, -32, yy, 6.0, -18, yy + 12, 7.2, (46, 164, 68), (34, 120, 50), (28, 104, 42))
            bp = iso_pt(cx, cy, -24, yy + 14, 7.2)
            for row_b in range(3):
                for cb in range(3 - row_b):
                    bx_p = bp[0] + (cb - (2 - row_b) * 0.5) * 4.5
                    by_p = bp[1] - row_b * 3.8
                    dr.ellipse([bx_p - 2.5, by_p - 2.5, bx_p + 2.5, by_p + 2.5], fill=(250, 250, 255), outline=(180, 186, 196))
            # Cedar bay divider bench & steel pillar
            draw_iso_box(dr, cx, cy, -48, yy - 2, 6, -36, yy, 14, (164, 112, 68), (142, 94, 56), (118, 78, 46))
            draw_iso_box(dr, cx, cy, -52, yy + 3, 6, -48, yy + 7, 38, (76, 86, 98), (64, 74, 86), (52, 60, 70))
        # Cantilevered timber-soffit pitched roof canopy
        p_b0 = iso_pt(cx, cy, -56, -43, 36)
        p_b1 = iso_pt(cx, cy, -56, 43, 36)
        p_f1 = iso_pt(cx, cy, -12, 43, 44)
        p_f0 = iso_pt(cx, cy, -12, -43, 44)
        dr.polygon([p_b0, p_b1, p_f1, p_f0], fill=(42, 106, 74), outline=(236, 228, 212))
        for ci in range(1, 8):
            u = ci / 8.0
            dr.line([(p_b0[0] + (p_b1[0] - p_b0[0]) * u, p_b0[1] + (p_b1[1] - p_b0[1]) * u),
                     (p_f0[0] + (p_f1[0] - p_f0[0]) * u, p_f0[1] + (p_f1[1] - p_f0[1]) * u)],
                    fill=(30, 82, 56), width=2)
        # Bunker-guarded 100-yd target green on right
        p = iso_pt(cx, cy, 36, 4, 4.5)
        dr.ellipse([p[0] - 34, p[1] - 17, p[0] + 34, p[1] + 17], fill=(236, 214, 156), outline=(182, 158, 108))
        dr.ellipse([p[0] - 24, p[1] - 12, p[0] + 24, p[1] + 12], fill=(116, 224, 96))
        dr.line([p[0], p[1], p[0], p[1] - 44], fill=(250, 250, 252), width=3)
        dr.polygon([(p[0], p[1] - 44), (p[0] + 19, p[1] - 37), (p[0], p[1] - 30)], fill=(238, 62, 52))
        return premul_resize(im, 246, 198)

    if kind == "RESORT_HOTEL":
        # Grand 3-Story Spanish-Revival / Country-Club Luxury Hotel with Colonnade, Balconies & Terracotta Roofs
        draw_iso_box(dr, cx, cy, -64, -48, 0, 64, 48, 5, (206, 196, 182), (172, 162, 148), (150, 140, 128), style="stone")
        # Main 3-story wing
        draw_iso_box(dr, cx, cy, -56, -34, 5, 52, 32, 70, (246, 238, 220), (238, 226, 204), (210, 196, 174),
                     style="stucco", quoins=True)
        # Stringcourse cornices between floors
        for fz in (26, 48, 69):
            draw_iso_box(dr, cx, cy, -57.2, -35.2, fz, 53.2, 33.2, fz + 2.2,
                         (248, 242, 228), (226, 214, 194), (196, 184, 164), outline=None)
        # Projecting central bell-gable lobby pavilion + red-carpet porte-cochere
        draw_iso_box(dr, cx, cy, -20, -24, 5, 22, 42, 86, (250, 244, 230), (242, 232, 212), (214, 202, 180),
                     style="stucco", quoins=True)
        # Red carpet grand entry stairs
        for st in range(3):
            draw_iso_box(dr, cx, cy, -10 + st, 42, 5, 12 - st, 48 - st * 1.5, 6.5 + st * 1.2,
                         (186, 46, 44), (154, 38, 36), (132, 32, 30), outline=None)
        # Arched dark-mahogany lobby entrance & upper terrace windows
        draw_iso_window_front(dr, cx, cy, -8, 10, 42.2, 8, 24, lit=True)
        draw_iso_window_front(dr, cx, cy, -11, -1, 42.2, 31, 45, lit=True, shutters=(46, 92, 68), flowerbox=True)
        draw_iso_window_front(dr, cx, cy, 3, 13, 42.2, 31, 45, lit=True, shutters=(46, 92, 68), flowerbox=True)
        draw_iso_window_front(dr, cx, cy, -7, 9, 42.2, 53, 68, lit=True, shutters=(46, 92, 68), flowerbox=True)
        # Wing windows + wrought-iron Juliet balconies across all 3 floors
        for fl, zz in enumerate((9, 31, 52)):
            for wx in (-48, -34):
                draw_iso_window_front(dr, cx, cy, wx, wx + 9, 32.2, zz, zz + 13, lit=True,
                                      shutters=(46, 92, 68), flowerbox=(fl > 0))
            for wx in (28, 40):
                draw_iso_window_front(dr, cx, cy, wx, wx + 9, 32.2, zz, zz + 13, lit=True,
                                      shutters=(46, 92, 68), flowerbox=(fl > 0))
            for wy in (-26, -10, 6, 20):
                draw_iso_window_right(dr, cx, cy, 52.2, wy, wy + 8, zz, zz + 13, lit=True, shutters=(46, 92, 68))
        # Terracotta tiled gable roofs + rooftop cupola lantern
        draw_iso_gable_roof(dr, cx, cy, -60, -38, 56, 36, 70, 95, (168, 72, 48), (136, 56, 36), (232, 220, 198))
        draw_iso_gable_roof(dr, cx, cy, -24, -28, 26, 46, 86, 111, (178, 78, 52), (144, 60, 40), (238, 226, 206))
        draw_iso_box(dr, cx, cy, -6, 4, 106, 8, 18, 120, (246, 238, 222), (236, 226, 208), (206, 194, 174))
        draw_iso_gable_roof(dr, cx, cy, -8, 2, 10, 20, 120, 130, (176, 76, 50), (142, 58, 38), (234, 222, 200), shingles=False)
        for sx in (-50, -36, -24, 26, 40, 50):
            draw_iso_shrub(dr, cx, cy, sx, 36 if abs(sx) > 23 else 45, 5, rad=8, blossoms=(238, 86, 104))
        return premul_resize(im, 292, 272)

    if kind == "TENNIS_COURT":
        # Championship Stadium Hardcourt with Perimeter Hedges, Woven Net, Umpire Chair & Player Canopy
        draw_iso_box(dr, cx, cy, -64, -46, 0, 64, 46, 3.5, (42, 122, 78), (32, 92, 58), (26, 78, 48))
        draw_iso_box(dr, cx, cy, -52, -32, 3.5, 52, 32, 4.3, (52, 112, 168), (40, 88, 132), (34, 74, 112))
        # Subtle dual-tone court sheen + anti-aliased regulation lines
        for lx0, ly0, lx1, ly1, lw in (
            (-48, -28, 48, -28, 3), (48, -28, 48, 28, 3), (48, 28, -48, 28, 3), (-48, 28, -48, -28, 3),
            (-48, -22, 48, -22, 2), (-48, 22, 48, 22, 2),
            (-24, -22, -24, 22, 2), (24, -22, 24, 22, 2), (-24, 0, 24, 0, 2)
        ):
            dr.line([iso_pt(cx, cy, lx0, ly0, 4.4), iso_pt(cx, cy, lx1, ly1, 4.4)], fill=(248, 250, 255), width=lw)
        # Brass net posts + woven mesh net + crisp white top tape
        for py_n in (-30, 30):
            draw_iso_box(dr, cx, cy, -1.5, py_n - 1.2, 4.3, 1.5, py_n + 1.2, 14.5, (72, 92, 78), (54, 72, 60), (42, 56, 46))
        for nz in (6, 8, 10, 12):
            dr.line([iso_pt(cx, cy, 0, -30, nz), iso_pt(cx, cy, 0, 30, nz)], fill=(220, 228, 236, 175), width=1)
        for ny in range(-28, 30, 4):
            dr.line([iso_pt(cx, cy, 0, ny, 4.5), iso_pt(cx, cy, 0, ny, 13.5)], fill=(210, 218, 226, 155), width=1)
        dr.line([iso_pt(cx, cy, 0, -30, 13.8), iso_pt(cx, cy, 0, 30, 13.8)], fill=(252, 252, 255), width=3)
        dr.line([iso_pt(cx, cy, 0, 0, 4.4), iso_pt(cx, cy, 0, 0, 13.8)], fill=(252, 252, 255), width=2)
        # Umpire high chair & green-striped player bench canopy at back
        draw_iso_box(dr, cx, cy, -4, -40, 3.5, 4, -34, 20, (232, 226, 214), (196, 188, 174), (168, 160, 146))
        draw_iso_box(dr, cx, cy, -36, -43, 3.5, -14, -36, 16, (38, 118, 74), (244, 240, 228), (28, 92, 58))
        for hx in (-58, -32, 32, 58):
            draw_iso_shrub(dr, cx, cy, hx, 41, 3.5, rad=7)
        return premul_resize(im, 240, 176)

    if kind == "MARINA":
        # Harbor Stone Seawall + Timber Pilings Pier + Clapboard Boathouse + Mahogany/White Sloop Yacht
        draw_iso_box(dr, cx, cy, -62, -46, 0, 62, 46, 2.5, (38, 116, 176), (28, 90, 142), (24, 76, 122))
        # Shimmering water ripples
        for rx, ry, rw in ((-12, 26, 18), (24, -18, 22), (38, 34, 16), (-36, 30, 15)):
            rp = iso_pt(cx, cy, rx, ry, 2.7)
            dr.arc([rp[0] - rw, rp[1] - 4, rp[0] + rw, rp[1] + 4], 15, 165, fill=(148, 216, 246, 180), width=2)
        # Timber pilings & planked pier
        for px, py in ((-48, 12), (-24, 12), (0, 12), (28, 12), (28, -14)):
            draw_iso_box(dr, cx, cy, px - 2.2, py - 2.2, 2.5, px + 2.2, py + 2.2, 13,
                         (138, 102, 66), (112, 80, 50), (88, 62, 38), outline=None)
        draw_iso_box(dr, cx, cy, -54, -16, 6, 32, 11, 9.5, (176, 134, 88), (144, 106, 68), (122, 88, 56), style="clapboard")
        # New England red clapboard boathouse with white trim, cupola & windows
        draw_iso_box(dr, cx, cy, -52, -40, 9.5, -10, -10, 38, (178, 62, 50), (166, 56, 44), (138, 44, 34),
                     style="clapboard", quoins=True)
        draw_iso_window_front(dr, cx, cy, -44, -33, -9.8, 16, 28, lit=True)
        draw_iso_window_front(dr, cx, cy, -27, -16, -9.8, 16, 28, lit=True)
        draw_iso_window_right(dr, cx, cy, -9.8, -32, -18, 16, 28, lit=True)
        draw_iso_gable_roof(dr, cx, cy, -56, -44, -6, -6, 38, 57, (76, 88, 104), (60, 70, 84), (236, 232, 222))
        # Sleek racing yacht moored alongside pier
        hull_pts = [iso_pt(cx, cy, -2, 22, 7), iso_pt(cx, cy, 18, 14, 8), iso_pt(cx, cy, 52, 23, 12),
                    iso_pt(cx, cy, 42, 34, 8), iso_pt(cx, cy, 8, 33, 7)]
        dr.polygon(hull_pts, fill=(248, 248, 252), outline=(34, 68, 118))
        # Mahogany cockpit & cabin trunk with brass portholes
        draw_iso_box(dr, cx, cy, 10, 19, 8, 34, 28, 14, (244, 244, 248), (156, 92, 52), (38, 76, 128))
        m_base = iso_pt(cx, cy, 24, 23, 14)
        m_top = (m_base[0], m_base[1] - 132)
        # Billowing shaded mainsail & jib + rigging lines
        dr.polygon([m_top, (m_base[0] - 50, m_base[1] - 18), (m_base[0] - 4, m_base[1] - 14)],
                   fill=(252, 250, 244), outline=(198, 194, 184))
        dr.polygon([m_top, (m_base[0] - 32, m_base[1] - 17), (m_base[0] - 4, m_base[1] - 14)],
                   fill=(238, 236, 228))
        dr.polygon([(m_top[0], m_top[1] + 14), (m_base[0] + 44, m_base[1] - 12), (m_base[0] + 4, m_base[1] - 14)],
                   fill=(246, 242, 234), outline=(198, 194, 184))
        dr.line([m_base, m_top], fill=(236, 228, 214), width=4)
        dr.line([(m_base[0], m_base[1] - 14), (m_base[0] - 52, m_base[1] - 18)], fill=(216, 208, 194), width=3)
        return premul_resize(im, 242, 218)

    if kind == "POOL_CABANA":
        # Travertine Resort Sun Deck + Mosaic Caustic Turquoise Pool + Cedar Tiki Cabana Bar + Loungers & Umbrellas
        draw_iso_box(dr, cx, cy, -60, -46, 0, 60, 46, 4.5, (234, 222, 200), (198, 186, 166), (176, 164, 146), style="stone")
        # Cobalt tile pool coping + glowing turquoise caustic water
        draw_iso_box(dr, cx, cy, -28, -26, 4.5, 44, 28, 5.1, (44, 118, 178), (36, 98, 152), (30, 82, 132), outline=None)
        draw_iso_box(dr, cx, cy, -25, -23, 4.5, 41, 25, 5.3, (64, 214, 232), (48, 182, 202), (42, 160, 180), outline=None)
        for wx, wy in ((-10, -8), (12, 4), (26, -10), (4, 14), (-14, 12)):
            wp = iso_pt(cx, cy, wx, wy, 5.4)
            dr.arc([wp[0] - 14, wp[1] - 5, wp[0] + 14, wp[1] + 5], 0, 180, fill=(186, 250, 255, 195), width=2)
        # Teak sun loungers with white cushions
        for ly in (-18, 2, 20):
            draw_iso_box(dr, cx, cy, 46, ly, 4.5, 56, ly + 7, 7.2, (250, 248, 244), (168, 118, 72), (142, 98, 58))
        # Cedar Cabana Bar pavilion with counter, barstools & thatched hipped roof
        draw_iso_box(dr, cx, cy, -54, -38, 4.5, -30, -2, 30, (196, 148, 98), (178, 132, 84), (152, 110, 68), style="clapboard")
        draw_iso_box(dr, cx, cy, -32, -34, 4.5, -24, -6, 16, (238, 226, 206), (164, 118, 74), (142, 100, 62))
        draw_iso_gable_roof(dr, cx, cy, -58, -42, -20, 2, 30, 50, (212, 162, 88), (182, 136, 70), (164, 120, 60))
        # Multi-panel striped resort umbrellas
        for ux, uy, col in ((12, -36, (232, 66, 58)), (-42, 24, (44, 132, 206))):
            up = iso_pt(cx, cy, ux, uy, 4.5)
            dr.line([up, (up[0], up[1] - 42)], fill=(232, 222, 206), width=3)
            dr.pieslice([up[0] - 28, up[1] - 56, up[0] + 28, up[1] - 26], 180, 360, fill=col, outline=(248, 246, 240))
            dr.pieslice([up[0] - 14, up[1] - 56, up[0] + 14, up[1] - 26], 180, 360, fill=(250, 248, 242))
        draw_iso_shrub(dr, cx, cy, -54, 38, 4.5, rad=8, blossoms=(246, 104, 132))
        return premul_resize(im, 232, 180)

    if kind == "WINDMILL":
        # Authentic Tapered Fieldstone & Timber Dutch/Links Windmill with Balcony Gallery & Lattice Sails
        draw_iso_box(dr, cx, cy, -34, -34, 0, 34, 34, 5, (104, 174, 82), (72, 126, 56), (60, 108, 46))
        for tier in range(5):
            r = 25 - tier * 2.8
            z0, z1 = 5 + tier * 17, 5 + (tier + 1) * 17
            c_l = (218 - tier * 4, 210 - tier * 4, 194 - tier * 3)
            c_r = (186 - tier * 4, 178 - tier * 4, 162 - tier * 3)
            draw_iso_box(dr, cx, cy, -r, -r, z0, r, r, z1, (228, 220, 206), c_l, c_r,
                         style="stone" if tier < 2 else "clapboard")
            if tier in (1, 3):
                draw_iso_window_front(dr, cx, cy, -4, 4, r + 0.2, z0 + 4, z1 - 3, lit=True)
        # Arched oak door + projecting timber gallery deck at tier 2
        draw_iso_window_right(dr, cx, cy, 25.2, -5, 5, 6, 20, lit=False)
        draw_iso_box(dr, cx, cy, -24, -24, 38, 24, 24, 41, (164, 116, 74), (138, 96, 58), (116, 80, 48))
        # Shingled wooden cap house
        draw_iso_box(dr, cx, cy, -14, -14, 90, 14, 14, 108, (104, 70, 46), (90, 60, 38), (74, 48, 30), style="clapboard")
        draw_iso_gable_roof(dr, cx, cy, -16, -16, 16, 16, 108, 122, (82, 56, 38), (66, 44, 30), (92, 62, 42))
        hub = iso_pt(cx, cy, 15, 3, 100)
        for base_ang in (28.0, 118.0, 208.0, 298.0):
            ang_deg = base_ang + anim_phase * 90.0
            rad = math.radians(ang_deg)
            # Isometric foreshortening on the right-facing (x=+15) sail plane!
            ux, uy = math.cos(rad) * 0.82, math.sin(rad) * 1.02 - math.cos(rad) * 0.24
            px, py = -uy * 15, ux * 15
            ex, ey = hub[0] + ux * 116, hub[1] + uy * 116
            s0 = (hub[0] + ux * 20, hub[1] + uy * 20)
            # Canvas sail panel + wooden lattice rungs
            dr.polygon([s0, (ex, ey), (ex + px, ey + py), (s0[0] + px, s0[1] + py)],
                       fill=(248, 240, 222, 236), outline=(116, 76, 42))
            for k in range(1, 8):
                fk = k / 8.0
                rx0 = s0[0] + (ex - s0[0]) * fk
                ry0 = s0[1] + (ey - s0[1]) * fk
                dr.line([(rx0, ry0), (rx0 + px, ry0 + py)], fill=(128, 86, 48), width=2)
            dr.line([(s0[0] + px * 0.5, s0[1] + py * 0.5), (ex + px * 0.5, ey + py * 0.5)], fill=(128, 86, 48), width=2)
            dr.line([hub, (ex, ey)], fill=(96, 62, 34), width=5)
        dr.ellipse([hub[0] - 9, hub[1] - 9, hub[0] + 9, hub[1] + 9], fill=(64, 42, 26), outline=(214, 180, 96), width=2)
        draw_iso_shrub(dr, cx, cy, -24, 28, 5, rad=8, blossoms=(242, 204, 84))
        draw_iso_shrub(dr, cx, cy, 26, -24, 5, rad=7, blossoms=(238, 92, 108))
        # Fixed crop box across all 8 sail rotation frames so tower base never shifts 1 pixel!
        fixed = im.crop((136, 12, 504, 492))
        r_ch, g_ch, b_ch, a_ch = fixed.split()
        pm = Image.merge("RGBA", (
            ImageChops.multiply(r_ch, a_ch),
            ImageChops.multiply(g_ch, a_ch),
            ImageChops.multiply(b_ch, a_ch),
            a_ch,
        )).resize((200, 260), Image.Resampling.LANCZOS)
        rr, rg, rb2, ra = pm.split()
        rrb, rgb_b, rbb, rab = bytearray(rr.tobytes()), bytearray(rg.tobytes()), bytearray(rb2.tobytes()), bytearray(ra.tobytes())
        for i in range(len(rab)):
            ai = rab[i]
            if ai < 14:
                rab[i] = rrb[i] = rgb_b[i] = rbb[i] = 0
            else:
                af = ai / 255.0
                rrb[i] = min(255, int(rrb[i] / af))
                rgb_b[i] = min(255, int(rgb_b[i] / af))
                rbb[i] = min(255, int(rbb[i] / af))
        out_wm = Image.merge("RGBA", (
            Image.frombytes("L", (200, 260), bytes(rrb)),
            Image.frombytes("L", (200, 260), bytes(rgb_b)),
            Image.frombytes("L", (200, 260), bytes(rbb)),
            Image.frombytes("L", (200, 260), bytes(rab)),
        ))
        return apply_pbr_relight(out_wm)

    if kind == "GAZEBO":
        # Ornate Victorian Carved-Wood Garden Gazebo with Balustrade, Frieze Arches, Copper Dome & Roses
        draw_iso_box(dr, cx, cy, -36, -36, 0, 36, 36, 4, (104, 178, 84), (72, 128, 56), (60, 108, 46))
        draw_iso_box(dr, cx, cy, -30, -30, 4, 30, 30, 10, (226, 220, 210), (202, 196, 186), (178, 172, 162), style="stone")
        # Turned white balustrade railing
        draw_iso_box(dr, cx, cy, -27, -27, 10, 27, 27, 21, (250, 250, 252), (238, 238, 244), (212, 214, 222))
        for bx in range(-22, 24, 6):
            dr.line([iso_pt(cx, cy, bx, 27.2, 11), iso_pt(cx, cy, bx, 27.2, 20)], fill=(156, 162, 174), width=2)
            dr.line([iso_pt(cx, cy, 27.2, bx, 11), iso_pt(cx, cy, 27.2, bx, 20)], fill=(142, 148, 160), width=2)
        # Classical columns + upper decorative frieze band
        for px, py in ((-25, -25), (25, -25), (-25, 25), (25, 25), (0, 26), (26, 0)):
            draw_iso_box(dr, cx, cy, px - 2.2, py - 2.2, 21, px + 2.2, py + 2.2, 56,
                         (252, 252, 255), (242, 242, 248), (216, 218, 226))
        draw_iso_box(dr, cx, cy, -28, -28, 52, 28, 28, 57, (250, 250, 252), (236, 238, 244), (210, 212, 220))
        # Ribbed verdigris patinated copper dome + gold finial
        p_l = iso_pt(cx, cy, -32, 32, 57)
        p_r = iso_pt(cx, cy, 32, -32, 57)
        p_f = iso_pt(cx, cy, 32, 32, 57)
        p_b = iso_pt(cx, cy, -32, -32, 57)
        apex = iso_pt(cx, cy, 0, 0, 88)
        dr.polygon([p_b, p_l, p_f, apex], fill=(82, 166, 144), outline=(44, 98, 84))
        dr.polygon([p_b, p_r, p_f, apex], fill=(64, 138, 118), outline=(44, 98, 84))
        for u in (0.25, 0.5, 0.75):
            rl = (p_l[0] + (p_f[0] - p_l[0]) * u, p_l[1] + (p_f[1] - p_l[1]) * u)
            rr = (p_f[0] + (p_r[0] - p_f[0]) * u, p_f[1] + (p_r[1] - p_f[1]) * u)
            dr.line([apex, rl], fill=(58, 126, 108), width=2)
            dr.line([apex, rr], fill=(48, 108, 92), width=2)
        dr.line([apex, (apex[0], apex[1] - 20)], fill=(232, 196, 92), width=4)
        dr.ellipse([apex[0] - 5, apex[1] - 24, apex[0] + 5, apex[1] - 14], fill=(248, 216, 108))
        for sx, sy in ((-28, 32), (32, 28), (32, -26)):
            draw_iso_shrub(dr, cx, cy, sx, sy, 4, rad=8, blossoms=(238, 74, 98))
        return premul_resize(im, 168, 180)

    if kind == "CHAMP_STATUE":
        # Fluted Neoclassical Marble Pedestal + Bronze Plaque + Sculpted Bronze Champion Golfer + Rose Wreath
        draw_iso_box(dr, cx, cy, -30, -30, 0, 30, 30, 4.5, (104, 178, 84), (72, 128, 56), (60, 108, 46))
        draw_iso_box(dr, cx, cy, -22, -22, 4.5, 22, 22, 10, (226, 220, 210), (202, 196, 186), (178, 172, 162), style="stone")
        draw_iso_box(dr, cx, cy, -16, -16, 10, 16, 16, 40, (242, 238, 228), (228, 222, 212), (198, 192, 182), quoins=True)
        # Engraved bronze dedication plaque on pedestal front
        draw_iso_window_front(dr, cx, cy, -9, 9, 16.2, 18, 30, lit=False)
        plq = [iso_pt(cx, cy, -8, 16.3, 29), iso_pt(cx, cy, 8, 16.3, 29),
               iso_pt(cx, cy, 8, 16.3, 19), iso_pt(cx, cy, -8, 16.3, 19)]
        dr.polygon(plq, fill=(148, 108, 56), outline=(212, 172, 98))
        draw_iso_box(dr, cx, cy, -19, -19, 40, 19, 19, 45, (248, 244, 236), (232, 226, 216), (204, 198, 188))
        b0 = iso_pt(cx, cy, 0, 0, 45)
        b_hi, b_md, b_dk = (218, 174, 98), (164, 122, 64), (108, 78, 38)
        dr.ellipse([b0[0] - 18, b0[1] - 6, b0[0] + 18, b0[1] + 6], fill=b_dk)
        dr.line([(b0[0] - 9, b0[1]), (b0[0] - 3, b0[1] - 40)], fill=b_dk, width=9)
        dr.line([(b0[0] + 9, b0[1]), (b0[0] + 3, b0[1] - 40)], fill=b_md, width=9)
        dr.line([(b0[0] + 7, b0[1] - 4), (b0[0] + 2, b0[1] - 38)], fill=b_hi, width=3)
        dr.polygon([(b0[0] - 13, b0[1] - 38), (b0[0] + 13, b0[1] - 38),
                    (b0[0] + 16, b0[1] - 74), (b0[0] - 11, b0[1] - 74)], fill=b_md, outline=b_dk)
        dr.line([(b0[0] - 2, b0[1] - 40), (b0[0] + 6, b0[1] - 72)], fill=b_hi, width=5)
        dr.ellipse([b0[0] - 9, b0[1] - 93, b0[0] + 9, b0[1] - 75], fill=b_hi, outline=b_dk)
        dr.line([(b0[0] - 9, b0[1] - 70), (b0[0] - 24, b0[1] - 96)], fill=b_hi, width=7)
        dr.line([(b0[0] + 10, b0[1] - 70), (b0[0] - 18, b0[1] - 94)], fill=b_md, width=6)
        dr.line([(b0[0] - 24, b0[1] - 96), (b0[0] + 28, b0[1] - 78)], fill=b_hi, width=3)
        for sx, sy in ((-20, 22), (22, 20), (22, -18), (-20, -18)):
            draw_iso_shrub(dr, cx, cy, sx, sy, 4.5, rad=7, blossoms=(244, 198, 72))
        return premul_resize(im, 132, 174)

    if kind == "CHAPEL":
        # Cut-Limestone Gothic Country Chapel with Buttresses, Stained-Glass Lancets, Slate Roof & Copper Spire
        draw_iso_box(dr, cx, cy, -44, -32, 0, 44, 32, 4, (102, 172, 82), (70, 124, 54), (58, 104, 44))
        draw_iso_box(dr, cx, cy, -38, -24, 4, 38, 24, 46, (218, 210, 196), (204, 194, 178), (176, 166, 150),
                     style="stone", quoins=True)
        # Gothic stone buttresses + glowing stained-glass windows along nave
        for bx in (-20, -2, 16, 34):
            draw_iso_box(dr, cx, cy, bx - 2, 24, 4, bx + 2, 27.5, 38, (222, 214, 200), (208, 198, 182), (172, 162, 146))
        for wx in (-12, 6, 24):
            draw_iso_window_front(dr, cx, cy, wx, wx + 8, 24.3, 15, 36, lit=True)
            # Jewel stained-glass tint
            g0 = iso_pt(cx, cy, wx + 1.5, 24.4, 17)
            g1 = iso_pt(cx, cy, wx + 6.5, 24.4, 34)
            dr.ellipse([g0[0], g1[1] - 4, g1[0], g1[1] + 6], fill=(236, 98, 132))
        # Arched oak chancel door + rose window on right gable
        draw_iso_window_right(dr, cx, cy, 38.2, -7, 7, 6, 26, lit=False)
        rp = iso_pt(cx, cy, 38.4, 0, 36)
        dr.ellipse([rp[0] - 9, rp[1] - 9, rp[0] + 9, rp[1] + 9], fill=(252, 192, 98), outline=(92, 82, 72), width=2)
        draw_iso_gable_roof(dr, cx, cy, -42, -28, 42, 28, 46, 70, (74, 84, 98), (58, 66, 78), (198, 188, 172))
        # Tall stone bell tower + belfry louvers + copper spire + golden cross
        draw_iso_box(dr, cx, cy, -38, -13, 46, -16, 13, 94, (222, 214, 200), (208, 198, 182), (180, 170, 154),
                     style="stone", quoins=True)
        draw_iso_window_front(dr, cx, cy, -31, -23, 13.2, 70, 86, lit=False)
        draw_iso_window_right(dr, cx, cy, -15.8, -4, 4, 70, 86, lit=False)
        sp_base = [iso_pt(cx, cy, -40, -15, 94), iso_pt(cx, cy, -14, -15, 94),
                   iso_pt(cx, cy, -14, 15, 94), iso_pt(cx, cy, -40, 15, 94)]
        sp_top = iso_pt(cx, cy, -27, 0, 138)
        dr.polygon([sp_base[0], sp_base[3], sp_base[2], sp_top], fill=(68, 138, 122), outline=(42, 88, 76))
        dr.polygon([sp_base[0], sp_base[1], sp_base[2], sp_top], fill=(52, 112, 98), outline=(42, 88, 76))
        dr.line([(sp_top[0], sp_top[1] - 18), (sp_top[0], sp_top[1] + 2)], fill=(246, 212, 96), width=3)
        dr.line([(sp_top[0] - 7, sp_top[1] - 11), (sp_top[0] + 7, sp_top[1] - 11)], fill=(246, 212, 96), width=3)
        return premul_resize(im, 220, 252)

    if kind == "STONEHENGE":
        # Craggy Weathered Sarsen Trilithon Circle with Lichen/Moss Dapple & Altar Stone
        draw_iso_box(dr, cx, cy, -56, -56, 0, 56, 56, 3.5, (92, 164, 74), (66, 118, 52), (54, 102, 44))
        p_c = iso_pt(cx, cy, 0, 0, 3.7)
        dr.ellipse([p_c[0] - 96, p_c[1] - 48, p_c[0] + 96, p_c[1] + 48], outline=(74, 138, 60), width=3)
        draw_iso_box(dr, cx, cy, -12, -6, 3.5, 12, 6, 8.5, (168, 166, 158), (144, 142, 134), (122, 120, 112), style="stone")
        ring = [(-36, -18), (-12, -38), (24, -28), (36, 8), (16, 36), (-24, 30)]
        for i, (sx, sy) in enumerate(ring):
            draw_iso_box(dr, cx, cy, sx - 6.5, sy - 5.5, 3.5, sx + 6.5, sy + 5.5, 44,
                         (188, 184, 174), (164, 160, 150), (134, 130, 122), style="stone")
            # Moss/lichen patch near top of megalith
            mp = iso_pt(cx, cy, sx, sy + 5.6, 34)
            dr.ellipse([mp[0] - 6, mp[1] - 4, mp[0] + 6, mp[1] + 4], fill=(124, 156, 88, 165))
            nx, ny = ring[(i + 1) % len(ring)]
            if i % 2 == 0:
                x0, x1 = min(sx, nx) - 7, max(sx, nx) + 7
                y0, y1 = min(sy, ny) - 6, max(sy, ny) + 6
                draw_iso_box(dr, cx, cy, nx - 6.5, ny - 5.5, 3.5, nx + 6.5, ny + 5.5, 44,
                             (188, 184, 174), (164, 160, 150), (134, 130, 122), style="stone")
                draw_iso_box(dr, cx, cy, x0, y0, 44, x1, y1, 53,
                             (200, 196, 186), (174, 170, 160), (144, 140, 130), style="stone")
        return premul_resize(im, 216, 172)

    if kind == "COVERED_BRIDGE":
        # Historic New England Barn-Red Timber-Truss Covered Bridge with Stone Abutments & Lattice Windows
        draw_iso_box(dr, cx, cy, -54, -22, 0, -38, 22, 8, (176, 170, 160), (152, 146, 136), (128, 122, 112), style="stone")
        draw_iso_box(dr, cx, cy, 38, -22, 0, 54, 22, 8, (176, 170, 160), (152, 146, 136), (128, 122, 112), style="stone")
        draw_iso_box(dr, cx, cy, -54, -18, 5, 54, 18, 9, (156, 116, 76), (132, 96, 60), (110, 78, 48), style="clapboard")
        draw_iso_box(dr, cx, cy, -44, -18, 9, 44, 18, 38, (182, 56, 46), (168, 48, 38), (136, 38, 30), style="clapboard")
        # White portal trim + open timber tunnel + side lattice windows
        for wx in (-28, -6, 16):
            draw_iso_window_front(dr, cx, cy, wx, wx + 12, 18.2, 22, 31, lit=False)
        draw_iso_box(dr, cx, cy, 41, -13, 9, 44.5, 13, 33, (242, 238, 228), (34, 24, 20), (26, 18, 16))
        draw_iso_gable_roof(dr, cx, cy, -48, -22, 48, 22, 38, 57, (108, 84, 66), (86, 66, 52), (162, 48, 38))
        return premul_resize(im, 192, 150)

    if kind == "CLOCK_TOWER":
        # Georgian Red-Brick & Limestone Quoin Tournament Starter Clock Tower with Gold Dials & Copper Spire
        draw_iso_box(dr, cx, cy, -26, -26, 0, 26, 26, 5, (102, 174, 82), (70, 126, 54), (58, 106, 44))
        draw_iso_box(dr, cx, cy, -20, -20, 5, 20, 20, 11, (224, 218, 206), (198, 192, 180), (174, 168, 156), style="stone")
        draw_iso_box(dr, cx, cy, -15, -15, 11, 15, 15, 84, (174, 78, 58), (160, 70, 50), (132, 56, 40),
                     style="brick", quoins=True)
        for wz in (28, 52):
            draw_iso_window_front(dr, cx, cy, -4, 4, 15.2, wz, wz + 14, lit=True)
            draw_iso_window_right(dr, cx, cy, 15.2, -4, 4, wz, wz + 14, lit=True)
        draw_iso_box(dr, cx, cy, -17, -17, 84, 17, 17, 108, (242, 236, 222), (228, 220, 206), (198, 190, 176), style="stucco")
        for fc in (iso_pt(cx, cy, 0, 17.4, 96), iso_pt(cx, cy, 17.4, 0, 96)):
            dr.ellipse([fc[0] - 13, fc[1] - 13, fc[0] + 13, fc[1] + 13], fill=(214, 172, 68))
            dr.ellipse([fc[0] - 10, fc[1] - 10, fc[0] + 10, fc[1] + 10], fill=(255, 250, 232))
            for h_ang in range(0, 360, 30):
                hr = math.radians(h_ang)
                dr.line([(fc[0] + math.cos(hr) * 7.5, fc[1] + math.sin(hr) * 7.5),
                         (fc[0] + math.cos(hr) * 9.5, fc[1] + math.sin(hr) * 9.5)], fill=(48, 44, 38), width=1)
            dr.line([fc, (fc[0], fc[1] - 7)], fill=(24, 28, 34), width=2)
            dr.line([fc, (fc[0] + 6, fc[1] + 2)], fill=(24, 28, 34), width=2)
        sp_b = [iso_pt(cx, cy, -19, -19, 108), iso_pt(cx, cy, 19, -19, 108),
                iso_pt(cx, cy, 19, 19, 108), iso_pt(cx, cy, -19, 19, 108)]
        sp_t = iso_pt(cx, cy, 0, 0, 138)
        dr.polygon([sp_b[0], sp_b[3], sp_b[2], sp_t], fill=(68, 148, 126), outline=(42, 92, 78))
        dr.polygon([sp_b[0], sp_b[1], sp_b[2], sp_t], fill=(52, 120, 102), outline=(42, 92, 78))
        dr.line([sp_t, (sp_t[0], sp_t[1] - 16)], fill=(242, 206, 88), width=3)
        for sx, sy in ((-18, 22), (22, 18)):
            draw_iso_shrub(dr, cx, cy, sx, sy, 5, rad=7, blossoms=(242, 96, 112))
        return premul_resize(im, 142, 234)

    if kind == "HELIPAD":
        # VIP Celebrity Helipad with Reinforced Apron, Safety Chevrons, LED Beacons & Striped Windsock
        draw_iso_box(dr, cx, cy, -54, -54, 0, 54, 54, 3.5, (92, 168, 76), (64, 118, 52), (54, 100, 44))
        draw_iso_box(dr, cx, cy, -48, -48, 3.5, 48, 48, 7, (76, 82, 92), (58, 64, 72), (46, 50, 58), style="stone")
        c = iso_pt(cx, cy, 0, 0, 7.2)
        dr.ellipse([c[0] - 72, c[1] - 36, c[0] + 72, c[1] + 36], outline=(248, 204, 52), width=6)
        dr.ellipse([c[0] - 58, c[1] - 29, c[0] + 58, c[1] + 29], outline=(244, 246, 250, 160), width=2)
        dr.line([(c[0] - 20, c[1] - 15), (c[0] - 20, c[1] + 15)], fill=(250, 250, 252), width=8)
        dr.line([(c[0] + 20, c[1] - 15), (c[0] + 20, c[1] + 15)], fill=(250, 250, 252), width=8)
        dr.line([(c[0] - 20, c[1]), (c[0] + 20, c[1])], fill=(250, 250, 252), width=8)
        for bx, by in ((-42, -42), (42, -42), (-42, 42), (42, 42), (0, 44), (44, 0)):
            bp = iso_pt(cx, cy, bx, by, 7.4)
            dr.ellipse([bp[0] - 7, bp[1] - 5, bp[0] + 7, bp[1] + 5], fill=(48, 242, 142, 120))
            dr.ellipse([bp[0] - 4, bp[1] - 3, bp[0] + 4, bp[1] + 3], fill=(142, 255, 196))
        # Orange/white striped aviation windsock mast
        wp = iso_pt(cx, cy, -44, -40, 7.2)
        dr.line([wp, (wp[0], wp[1] - 52)], fill=(224, 228, 236), width=3)
        for wi in range(4):
            wc = (244, 102, 38) if (wi % 2 == 0) else (250, 250, 252)
            dr.polygon([(wp[0] + wi * 7, wp[1] - 52 + wi), (wp[0] + (wi + 1) * 7, wp[1] - 51 + wi),
                        (wp[0] + (wi + 1) * 7, wp[1] - 45 + wi * 0.6), (wp[0] + wi * 7, wp[1] - 44 + wi * 0.6)], fill=wc)
        return premul_resize(im, 200, 134)

    if kind == "GRANDSTAND":
        # PGA Championship Tiered Green-Side VIP Grandstand with Seat Rows, Championship Banner & Canopy
        draw_iso_box(dr, cx, cy, -58, -36, 0, 58, 26, 3.5, (86, 168, 72), (58, 116, 48), (48, 98, 40))
        # Front emerald/gold tournament fascia wall
        draw_iso_box(dr, cx, cy, -54, 12, 3.5, 54, 20, 14, (32, 112, 68), (28, 98, 58), (22, 82, 48))
        dr.line([iso_pt(cx, cy, -48, 20.2, 9), iso_pt(cx, cy, 48, 20.2, 9)], fill=(246, 208, 86), width=3)
        for row in range(5):
            y0 = 10 - row * 10
            z1 = 14 + row * 8
            draw_iso_box(dr, cx, cy, -54, y0 - 9, 3.5, 54, y0, z1, (38, 124, 78), (192, 198, 208), (158, 164, 174))
            # Individual seat backs across bleacher tier
            for sx in range(-48, 50, 8):
                sp = iso_pt(cx, cy, sx, y0 - 4, z1 + 1.5)
                dr.rectangle([sp[0] - 4, sp[1] - 4, sp[0] + 4, sp[1] + 2],
                             fill=(42, 138, 86) if ((sx + row) % 3 != 0) else (244, 208, 88))
        for px in (-50, 0, 50):
            draw_iso_box(dr, cx, cy, px - 2, -32, 42, px + 2, -28, 74, (236, 240, 246), (208, 214, 222), (182, 188, 196))
        # Striped championship cantilevered roof canopy
        draw_iso_box(dr, cx, cy, -56, -34, 72, 56, 16, 78, (36, 126, 78), (244, 206, 82), (28, 98, 60))
        for sx in range(-52, 52, 16):
            dr.polygon([iso_pt(cx, cy, sx, -34, 78.2), iso_pt(cx, cy, sx + 8, -34, 78.2),
                        iso_pt(cx, cy, sx + 8, 16, 78.2), iso_pt(cx, cy, sx, 16, 78.2)], fill=(246, 242, 228))
        return premul_resize(im, 228, 194)

    # WEEDS (Lush multi-leaf dandelion & crabgrass patch for SimGolf Greenskeeper maintenance!)
    im_w = Image.new("RGBA", (220, 160), (0, 0, 0, 0))
    wdr = ImageDraw.Draw(im_w)
    wdr.ellipse([44, 72, 176, 126], fill=(16, 30, 14, 85))
    for k in range(34):
        ang = (k * 137.5) % 360.0
        rr = 12 + (k % 6) * 12
        bx = 110 + math.cos(math.radians(ang)) * rr * 1.28
        by = 96 + math.sin(math.radians(ang)) * rr * 0.62
        tx = bx + math.cos(math.radians(ang)) * 20
        ty = by - 22 - (k % 5) * 6
        wdr.line([(bx, by), (tx, ty)], fill=(88 + (k % 4) * 18, 144 + (k % 4) * 14, 34), width=4)
        if k % 3 == 0:
            wdr.ellipse([tx - 6, ty - 6, tx + 6, ty + 6],
                        fill=(252, 218, 44) if (k % 6 == 0) else (242, 246, 236))
    return premul_resize(im_w, 76, 54)


def build_ball_washer():
    im = Image.new("RGBA", (180, 260), (0, 0, 0, 0))
    dr = ImageDraw.Draw(im)
    dr.ellipse([50, 206, 130, 240], fill=(10, 18, 12, 115))
    # Cast-iron fluted pedestal + white golf towel hanging from ring + green enamel washer housing
    dr.ellipse([66, 208, 114, 226], fill=(42, 52, 46), outline=(24, 30, 26))
    dr.rectangle([83, 92, 97, 216], fill=(48, 58, 52))
    dr.line([(86, 94), (86, 214)], fill=(82, 96, 88), width=3)
    # Hanging white cotton golf towel with red stripe
    dr.polygon([(76, 108), (85, 108), (82, 168), (68, 164)], fill=(246, 246, 248), outline=(186, 190, 198))
    dr.line([(70, 154), (82, 157)], fill=(214, 56, 48), width=3)
    dr.rounded_rectangle([60, 56, 120, 110], radius=10, fill=(32, 124, 68), outline=(238, 210, 104), width=4)
    dr.rounded_rectangle([68, 66, 112, 82], radius=4, fill=(46, 152, 88))
    dr.rectangle([85, 30, 95, 58], fill=(224, 228, 236))
    dr.ellipse([74, 22, 106, 36], fill=(238, 66, 52), outline=(168, 38, 28), width=2)
    return premul_resize(im, 46, 68)


# ==============================================================================
# 16 HIGH-RES (220x330) TRUE BEHIND-THE-GOLFER LINKS 2003 / PGA 2K GOLFER FRAMES
# ==============================================================================
def _draw_shaded_limb(dr, p0, p1, r0, r1, col_mid, col_hi, col_sh):
    """Draws a 3D cylindrical shaded limb/torso segment with highlight & core shadow."""
    dx = p1[0] - p0[0]
    dy = p1[1] - p0[1]
    L = math.hypot(dx, dy)
    if L < 1.0:
        dr.ellipse([p0[0] - r0, p0[1] - r0, p0[0] + r0, p0[1] + r0], fill=col_mid)
        return
    nx, ny = -dy / L, dx / L
    # Ensure normal points generally toward upper-left sun
    if nx + ny > 0:
        nx, ny = -nx, -ny
    poly_sh = [(p0[0] - nx * r0, p0[1] - ny * r0), (p1[0] - nx * r1, p1[1] - ny * r1),
               (p1[0] + nx * r1, p1[1] + ny * r1), (p0[0] + nx * r0, p0[1] + ny * r0)]
    dr.polygon(poly_sh, fill=col_sh)
    dr.ellipse([p0[0] - r0, p0[1] - r0, p0[0] + r0, p0[1] + r0], fill=col_mid)
    dr.ellipse([p1[0] - r1, p1[1] - r1, p1[0] + r1, p1[1] + r1], fill=col_mid)
    poly_mid = [(p0[0] - nx * r0 * 0.35, p0[1] - ny * r0 * 0.35),
                (p1[0] - nx * r1 * 0.35, p1[1] - ny * r1 * 0.35),
                (p1[0] + nx * r1 * 0.92, p1[1] + ny * r1 * 0.92),
                (p0[0] + nx * r0 * 0.92, p0[1] + ny * r0 * 0.92)]
    dr.polygon(poly_mid, fill=col_mid)
    poly_hi = [(p0[0] + nx * r0 * 0.28, p0[1] + ny * r0 * 0.28),
               (p1[0] + nx * r1 * 0.28, p1[1] + ny * r1 * 0.28),
               (p1[0] + nx * r1 * 0.80, p1[1] + ny * r1 * 0.80),
               (p0[0] + nx * r0 * 0.80, p0[1] + ny * r0 * 0.80)]
    dr.polygon(poly_hi, fill=col_hi)


def _render_links_golfer_pose(pose_cfg):
    """
    Renders a 3x-supersampled (660x990 -> 220x330) behind-the-golfer down-the-target-line
    Links 2003 / PGA Tour 2K right-handed golfer!
    Camera is behind the golfer looking down the target line (+Z into screen):
      - Golfer stands on the LEFT of the ball, body turned sideways facing RIGHT (+X across the ball)!
      - Feet stay 100% locked to ground anchor (264, 924) so the golfer NEVER drifts during his swing!
      - At address, the clubhead rests cleanly at (546, 916) right behind the golf ball!
    """
    W, H = 660, 990
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    dr = ImageDraw.Draw(im)

    # Material palettes (Country-Club Crimson Polo, Pleated Khaki Chinos, Saddle Tour Shoes, White Visor & Glove)
    khaki_hi, khaki_md, khaki_sh = (228, 206, 168), (198, 174, 136), (148, 126, 94)
    polo_hi,  polo_md,  polo_sh  = (232, 64, 58),   (194, 40, 38),   (134, 24, 26)
    skin_hi,  skin_md,  skin_sh  = (244, 198, 164), (218, 168, 134), (176, 128, 98)
    shoe_w,   shoe_br,  shoe_so  = (244, 242, 236), (112, 68, 38),   (42, 36, 32)
    glove_w,  hair_br            = (246, 246, 250), (88, 56, 34)

    # Fixed foot anchors in 660x990 canvas:
    # In down-the-line view looking toward the pin:
    #   Left (lead/front) foot is slightly farther down-line (higher on screen, slightly left/inward)
    #   Right (trail/rear) foot is slightly closer to camera (lower on screen)
    l_ankle = (254, 882)
    r_ankle = (236, 924)
    r_heel_up = pose_cfg.get("r_heel_up", 0.0)  # 0.0 planted -> 1.0 balanced PGA finish on right toe!
    spine_lean = pose_cfg.get("spine_lean", 74) # +X lean over the ball
    torso_turn = pose_cfg.get("torso_turn", 0.0) # -1.0 coiled back -> 0.0 address -> +1.0 facing target down-line
    crouch = pose_cfg.get("crouch", 0)
    hands = pose_cfg["hands"]       # (hx, hy) grip position
    club_head = pose_cfg["club"]    # (cx, cy) or None
    club_kind = pose_cfg.get("club_kind", "driver")
    head_look = pose_cfg.get("look", "ball")  # "ball" (looking right/down at ball) or "target" (looking down fairway)

    # Hip & shoulder centers
    hip_x = 222 + int(torso_turn * 18)
    hip_y = 588 + crouch
    l_hip = (hip_x + 12, hip_y - 10)
    r_hip = (hip_x - 8,  hip_y + 8)

    sh_cx = hip_x + spine_lean - int(torso_turn * 16)
    sh_cy = 358 + crouch + int(abs(spine_lean) * 0.16)

    # Knees (athletic flex to the right +X toward ball line)
    knee_flex = 30 + crouch // 2
    l_knee = (256 + knee_flex - int(torso_turn * 8), 736 + crouch // 2)
    r_knee_x = 242 + knee_flex + int(r_heel_up * 26)
    r_knee_y = 758 + crouch // 2 - int(r_heel_up * 10)
    r_knee = (r_knee_x, r_knee_y)

    # 1. Lead (Left / Farther Down-Line) Shoe & Khaki Trouser Leg (drawn first as far leg)
    dr.ellipse([l_ankle[0] - 24, l_ankle[1] + 8, l_ankle[0] + 68, l_ankle[1] + 32], fill=shoe_so)
    dr.polygon([(l_ankle[0] - 20, l_ankle[1] + 18), (l_ankle[0] + 64, l_ankle[1] + 20),
                (l_ankle[0] + 56, l_ankle[1] + 4), (l_ankle[0] + 14, l_ankle[1] - 8),
                (l_ankle[0] - 18, l_ankle[1] - 2)], fill=shoe_w, outline=(96, 90, 82))
    dr.polygon([(l_ankle[0] + 4, l_ankle[1] - 4), (l_ankle[0] + 32, l_ankle[1] + 2),
                (l_ankle[0] + 28, l_ankle[1] + 18), (l_ankle[0] - 2, l_ankle[1] + 18)], fill=shoe_br)
    _draw_shaded_limb(dr, l_hip, l_knee, 38, 30, _tint(khaki_md, 0.90), _tint(khaki_hi, 0.90), _tint(khaki_sh, 0.88))
    _draw_shaded_limb(dr, l_knee, l_ankle, 29, 23, _tint(khaki_md, 0.90), _tint(khaki_hi, 0.90), _tint(khaki_sh, 0.88))

    # 2. Trail (Right / Closer to Camera) Shoe & Khaki Trouser Leg (continuous smooth heel lift 0.0 -> 1.0!)
    if r_heel_up > 0.04:
        hu = min(1.0, max(0.0, float(r_heel_up)))
        toe_pt = (r_ankle[0] + int(48 - 4 * hu), r_ankle[1] + 19)
        heel_pt = (r_ankle[0] - int(20 - 6 * hu), r_ankle[1] + int(12 - 46 * hu))
        _draw_shaded_limb(dr, heel_pt, toe_pt, 16, 15, shoe_w, shoe_w, shoe_so)
        dr.ellipse([toe_pt[0] - 16, toe_pt[1] - 8, toe_pt[0] + 22, toe_pt[1] + 12], fill=shoe_so)
        r_leg_end = (r_ankle[0] + int(6 * hu), r_ankle[1] - int(16 * hu))
    else:
        dr.ellipse([r_ankle[0] - 26, r_ankle[1] + 10, r_ankle[0] + 74, r_ankle[1] + 36], fill=shoe_so)
        dr.polygon([(r_ankle[0] - 22, r_ankle[1] + 20), (r_ankle[0] + 70, r_ankle[1] + 22),
                    (r_ankle[0] + 62, r_ankle[1] + 4), (r_ankle[0] + 16, r_ankle[1] - 10),
                    (r_ankle[0] - 20, r_ankle[1] - 2)], fill=shoe_w, outline=(86, 80, 74))
        dr.polygon([(r_ankle[0] + 4, r_ankle[1] - 5), (r_ankle[0] + 36, r_ankle[1] + 2),
                    (r_ankle[0] + 32, r_ankle[1] + 20), (r_ankle[0] - 2, r_ankle[1] + 20)], fill=shoe_br)
        r_leg_end = r_ankle
    _draw_shaded_limb(dr, r_hip, r_knee, 42, 32, khaki_md, khaki_hi, khaki_sh)
    _draw_shaded_limb(dr, r_knee, r_leg_end, 31, 24, khaki_md, khaki_hi, khaki_sh)
    # Pleat crease line for crisp trouser tailoring
    dr.line([(r_hip[0] + 12, r_hip[1] + 20), (r_knee[0] + 10, r_knee[1]), (r_leg_end[0] + 6, r_leg_end[1] - 8)],
            fill=khaki_hi, width=3)
    # Seat / Pelvis block + leather belt & brass buckle
    dr.ellipse([hip_x - 48, hip_y - 44, hip_x + 50, hip_y + 38], fill=khaki_md)
    dr.arc([hip_x - 48, hip_y - 44, hip_x + 50, hip_y + 38], 90, 260, fill=khaki_sh, width=10)

    # 3. Golf Club Shaft & Detailed 3D Clubhead (if behind body on finish, draw before torso; else after arms!)
    club_behind_torso = pose_cfg.get("club_behind", False)

    def draw_club():
        if club_head is None:
            return
        cx0, cy0 = hands
        cx1, cy1 = club_head
        # Tapered tour steel / graphite shaft with metallic specular highlight
        if club_kind == "driver":
            dr.line([(cx0, cy0), (cx1, cy1)], fill=(46, 52, 64), width=7)
            dr.line([(cx0, cy0 - 1), (cx1, cy1 - 1)], fill=(154, 168, 188), width=2)
        else:
            dr.line([(cx0, cy0), (cx1, cy1)], fill=(142, 152, 164), width=6)
            dr.line([(cx0, cy0 - 1), (cx1, cy1 - 1)], fill=(240, 246, 252), width=2)
        # Rubber grip above/through hands
        sdx, sdy = cx1 - cx0, cy1 - cy0
        sL = max(1.0, math.hypot(sdx, sdy))
        gx0, gy0 = cx0 - (sdx / sL) * 26, cy0 - (sdy / sL) * 26
        gx1, gy1 = cx0 + (sdx / sL) * 34, cy0 + (sdy / sL) * 34
        dr.line([(gx0, gy0), (gx1, gy1)], fill=(30, 32, 36), width=11)

        # Clubhead resting square behind ball at ground!
        if club_kind == "driver":
            # 460cc Pear-Shaped Titanium Driver Head (dark metallic crown + silver face facing +Z/down-line)
            dr.ellipse([cx1 - 10, cy1 - 22, cx1 + 46, cy1 + 12], fill=(32, 38, 48), outline=(168, 180, 196), width=2)
            dr.ellipse([cx1 + 2, cy1 - 18, cx1 + 32, cy1 - 4], fill=(92, 106, 126))
            dr.line([(cx1 - 4, cy1 - 16), (cx1 + 42, cy1 - 16)], fill=(224, 232, 244), width=3)
        elif club_kind == "iron":
            # Forged Chrome Blade Iron Head
            dr.polygon([(cx1 - 4, cy1 - 6), (cx1 + 34, cy1 - 14), (cx1 + 36, cy1 + 6), (cx1 - 2, cy1 + 8)],
                       fill=(196, 206, 218), outline=(78, 88, 100))
            dr.line([(cx1 + 2, cy1 - 4), (cx1 + 30, cy1 - 10)], fill=(248, 250, 255), width=3)
        elif club_kind == "putter":
            # Milled Anser-Style Blade Putter square to target line
            dr.rounded_rectangle([cx1 - 8, cy1 - 10, cx1 + 38, cy1 + 8], radius=4,
                                 fill=(186, 192, 202), outline=(68, 74, 84), width=2)
            dr.line([(cx1 + 14, cy1 - 9), (cx1 + 14, cy1 + 7)], fill=(238, 64, 52), width=3) # white/red sightline!

    if club_behind_torso:
        draw_club()

    # 4. Athletic Golf Torso (Red Country-Club Polo Shirt with Cloth Folds, Collar & Leather Belt)
    _draw_shaded_limb(dr, (hip_x, hip_y - 12), (sh_cx, sh_cy + 14), 52, 58, polo_md, polo_hi, polo_sh)
    # Leather belt around waist
    b_ang = math.atan2((sh_cy - hip_y), (sh_cx - hip_x)) + math.pi * 0.5
    bx_off, by_off = math.cos(b_ang) * 50, math.sin(b_ang) * 18
    dr.line([(hip_x - bx_off, hip_y - 16 - by_off), (hip_x + bx_off, hip_y - 16 + by_off)],
            fill=(64, 40, 24), width=14)
    dr.rectangle([hip_x + 30, hip_y - 24, hip_x + 44, hip_y - 10], fill=(224, 186, 86))

    # Shoulder joints depending on torso coil
    l_sh = (sh_cx + 18 - int(torso_turn * 24), sh_cy - 10)
    r_sh = (sh_cx - 14 + int(torso_turn * 22), sh_cy + 10)

    # 5. Head, Neck, Hair & White Tour Visor (Looking down-right at the ball, or down-fairway on finish!)
    neck_base = (sh_cx + 14, sh_cy - 22)
    if head_look == "target":
        # Looking straight ahead down the fairway (+Z into screen, slight 3/4 back-right view of head & visor brim!)
        head_c = (neck_base[0] + 6, neck_base[1] - 46)
        _draw_shaded_limb(dr, neck_base, head_c, 20, 22, skin_md, skin_hi, skin_sh)
        # Visor brim pointing forward-right into the fairway
        dr.polygon([(head_c[0] + 10, head_c[1] - 20), (head_c[0] + 54, head_c[1] - 26),
                    (head_c[0] + 44, head_c[1] - 8), (head_c[0] + 6, head_c[1] - 6)], fill=(238, 240, 246))
        dr.ellipse([head_c[0] - 36, head_c[1] - 42, head_c[0] + 34, head_c[1] + 28], fill=skin_md)
        # Back & crown of brown hair + white tour visor strap wrapping around head
        dr.pieslice([head_c[0] - 38, head_c[1] - 44, head_c[0] + 32, head_c[1] + 20], 130, 345, fill=hair_br)
        dr.arc([head_c[0] - 38, head_c[1] - 28, head_c[0] + 34, head_c[1] + 4], 150, 355, fill=(248, 248, 252), width=14)
    else:
        # Authentic Address / Swing Head Posture: tilted down-right looking directly at the golf ball!
        head_c = (neck_base[0] + 28, neck_base[1] - 32)
        _draw_shaded_limb(dr, neck_base, head_c, 20, 22, skin_md, skin_hi, skin_sh)
        # Side-profile face + jawline looking down-right at ball
        dr.ellipse([head_c[0] - 34, head_c[1] - 38, head_c[0] + 36, head_c[1] + 32], fill=skin_md)
        dr.polygon([(head_c[0] + 24, head_c[1] - 4), (head_c[0] + 42, head_c[1] + 6), (head_c[0] + 26, head_c[1] + 14)],
                   fill=skin_hi)  # subtle nose profile pointing toward ball
        dr.ellipse([head_c[0] - 6, head_c[1] - 6, head_c[0] + 6, head_c[1] + 10], fill=skin_hi) # right ear
        # Brown hair crown & nape + crisp white tour visor + angled front bill shading eyes toward ball
        dr.pieslice([head_c[0] - 36, head_c[1] - 40, head_c[0] + 34, head_c[1] + 18], 145, 330, fill=hair_br)
        dr.polygon([(head_c[0] - 34, head_c[1] - 18), (head_c[0] + 34, head_c[1] - 10),
                    (head_c[0] + 32, head_c[1] + 2), (head_c[0] - 34, head_c[1] - 6)], fill=(248, 248, 252))
        dr.polygon([(head_c[0] + 24, head_c[1] - 12), (head_c[0] + 64, head_c[1] + 4),
                    (head_c[0] + 52, head_c[1] + 12), (head_c[0] + 18, head_c[1] - 1)],
                   fill=(238, 240, 246), outline=(168, 174, 186))
    # Crisp Polo Shirt Collar around neck base
    dr.polygon([(neck_base[0] - 26, neck_base[1] - 8), (neck_base[0] + 18, neck_base[1] - 2),
                (neck_base[0] + 12, neck_base[1] + 16), (neck_base[0] - 30, neck_base[1] + 10)],
               fill=_tint(polo_hi, 1.04), outline=polo_sh)

    # 6. Lead (Left) Arm + White Tour Golf Glove
    l_elb = pose_cfg.get("l_elb", ((l_sh[0] + hands[0]) // 2 + 12, (l_sh[1] + hands[1]) // 2 + 6))
    l_slv = (int(l_sh[0] + (l_elb[0] - l_sh[0]) * 0.58), int(l_sh[1] + (l_elb[1] - l_sh[1]) * 0.58))
    _draw_shaded_limb(dr, l_sh, l_slv, 24, 21, polo_md, polo_hi, polo_sh)
    _draw_shaded_limb(dr, l_slv, l_elb, 18, 16, skin_md, skin_hi, skin_sh)
    _draw_shaded_limb(dr, l_elb, hands, 16, 13, skin_md, skin_hi, skin_sh)

    if not club_behind_torso:
        draw_club()

    # 7. Trail (Right / Closer to Camera) Arm + Interlocking Grip Hands
    r_elb = pose_cfg.get("r_elb", ((r_sh[0] + hands[0]) // 2 - 8, (r_sh[1] + hands[1]) // 2 + 14))
    r_slv = (int(r_sh[0] + (r_elb[0] - r_sh[0]) * 0.58), int(r_sh[1] + (r_elb[1] - r_sh[1]) * 0.58))
    _draw_shaded_limb(dr, r_sh, r_slv, 26, 22, polo_md, polo_hi, polo_sh)
    _draw_shaded_limb(dr, r_slv, r_elb, 19, 17, skin_md, skin_hi, skin_sh)
    _draw_shaded_limb(dr, r_elb, hands, 17, 14, skin_md, skin_hi, skin_sh)

    # White leather left glove + bare right hand gripping club together
    dr.ellipse([hands[0] - 18, hands[1] - 18, hands[0] + 16, hands[1] + 14], fill=glove_w, outline=(172, 176, 186))
    dr.ellipse([hands[0] - 10, hands[1] - 8, hands[0] + 20, hands[1] + 20], fill=skin_md, outline=skin_sh)

    # Optional multi-intensity downswing / impact / release swoosh arc
    swoosh_val = float(pose_cfg.get("swoosh", 0.0))
    if swoosh_val > 0.05:
        a1 = max(12, min(220, int(165 * swoosh_val)))
        a2 = max(16, min(245, int(225 * swoosh_val)))
        sa = int(pose_cfg.get("swoosh_a0", 332))
        ea = int(pose_cfg.get("swoosh_a1", 74))
        dr.arc([156, 256, 584, 934], sa, ea, fill=(255, 250, 224, a1), width=14)
        dr.arc([170, 270, 570, 920], sa + 6, ea - 4, fill=(255, 255, 255, a2), width=6)

    # Downsample 3x (660x990 -> 220x330) WITHOUT cropping so fixed foot anchor (0.40, 0.94) never shifts 1 pixel!
    r_ch, g_ch, b_ch, a_ch = im.split()
    pm = Image.merge("RGBA", (
        ImageChops.multiply(r_ch, a_ch),
        ImageChops.multiply(g_ch, a_ch),
        ImageChops.multiply(b_ch, a_ch),
        a_ch,
    )).resize((220, 330), Image.Resampling.LANCZOS)
    rr, rg, rb2, ra = pm.split()
    rrb, rgb_b, rbb, rab = bytearray(rr.tobytes()), bytearray(rg.tobytes()), bytearray(rb2.tobytes()), bytearray(ra.tobytes())
    for i in range(len(rab)):
        ai = rab[i]
        if ai < 14:
            rab[i] = rrb[i] = rgb_b[i] = rbb[i] = 0
        else:
            af = ai / 255.0
            rrb[i] = min(255, int(rrb[i] / af))
            rgb_b[i] = min(255, int(rgb_b[i] / af))
            rbb[i] = min(255, int(rbb[i] / af))
    out = Image.merge("RGBA", (
        Image.frombytes("L", (220, 330), bytes(rrb)),
        Image.frombytes("L", (220, 330), bytes(rgb_b)),
        Image.frombytes("L", (220, 330), bytes(rbb)),
        Image.frombytes("L", (220, 330), bytes(rab)),
    ))
    return apply_pbr_relight(out, warmth=1.04, contrast=1.09, sharpen=True)


def _fill_pose_defaults(p):
    p = dict(p)
    spine_lean = p.get("spine_lean", 74)
    torso_turn = p.get("torso_turn", 0.0)
    crouch = p.get("crouch", 0)
    hip_x = 222 + int(torso_turn * 18)
    sh_cx = hip_x + spine_lean - int(torso_turn * 16)
    sh_cy = 358 + crouch + int(abs(spine_lean) * 0.16)
    l_sh = (sh_cx + 18 - int(torso_turn * 24), sh_cy - 10)
    r_sh = (sh_cx - 14 + int(torso_turn * 22), sh_cy + 10)
    hands = p["hands"]
    if "l_elb" not in p:
        p["l_elb"] = ((l_sh[0] + hands[0]) // 2 + 12, (l_sh[1] + hands[1]) // 2 + 6)
    if "r_elb" not in p:
        p["r_elb"] = ((r_sh[0] + hands[0]) // 2 - 8, (r_sh[1] + hands[1]) // 2 + 14)
    p.setdefault("r_heel_up", 0.0)
    p.setdefault("club_behind", False)
    p.setdefault("swoosh", 0.0)
    return p


def _interp_pose(p0, p1, t):
    a = _fill_pose_defaults(p0)
    b = _fill_pose_defaults(p1)
    # Smooth cubic ease inside segment for organic tour tempo
    st = t * t * (3.0 - 2.0 * t)
    def lp(k):
        return a[k] + (b[k] - a[k]) * st
    def lp2(k):
        return (int(round(a[k][0] + (b[k][0] - a[k][0]) * st)),
                int(round(a[k][1] + (b[k][1] - a[k][1]) * st)))
    out = dict(
        spine_lean=int(round(lp("spine_lean"))),
        torso_turn=lp("torso_turn"),
        crouch=int(round(lp("crouch"))),
        hands=lp2("hands"),
        club=lp2("club"),
        l_elb=lp2("l_elb"),
        r_elb=lp2("r_elb"),
        r_heel_up=lp("r_heel_up"),
        club_kind=b.get("club_kind", a.get("club_kind", "driver")),
        look=b.get("look", "ball") if st >= 0.52 else a.get("look", "ball"),
        club_behind=b["club_behind"] if st >= 0.55 else a["club_behind"],
        swoosh=lp("swoosh"),
        swoosh_a0=int(round(a.get("swoosh_a0", 332) + (b.get("swoosh_a0", 332) - a.get("swoosh_a0", 332)) * st)),
        swoosh_a1=int(round(a.get("swoosh_a1", 74) + (b.get("swoosh_a1", 74) - a.get("swoosh_a1", 74)) * st)),
    )
    return out


def _sample_pose_chain(keyframes, out_count):
    """Samples `out_count` silky 60fps poses along a keyframe chain (t_norm, pose_dict)."""
    res = []
    for i in range(out_count):
        u = i / max(1.0, float(out_count - 1))
        seg = len(keyframes) - 2
        for k in range(len(keyframes) - 1):
            if u <= keyframes[k + 1][0] + 1e-6:
                seg = k
                break
        t0, p0 = keyframes[seg]
        t1, p1 = keyframes[seg + 1]
        lt = 0.0 if t1 <= t0 else max(0.0, min(1.0, (u - t0) / (t1 - t0)))
        res.append(_interp_pose(p0, p1, lt))
    return res


def build_links_3d_golfer_frames():
    """
    Builds 44 locked-anchor 220x330 behind-the-golfer Links 2003 / PGA Tour 2K 60fps frames:
      0..23  (24 frames): Continuous 60fps Driver / Fairway-Wood Full Tour Swing
      24..35 (12 frames): Continuous 60fps Forged Iron / Wedge Crisp 3/4 Swing
      36..41 ( 6 frames): Silky Pendulum Putting Stroke
      42     ( 1 frame ): Birdie Fist-Pump Celebration
      43     ( 1 frame ): Composed Fairway Shot-Watch
    """
    drv_keys = [
        (0.00, dict(spine_lean=76, torso_turn=0.00, crouch=0,   hands=(366, 560), club=(542, 916), club_kind="driver", look="ball")),
        (0.09, dict(spine_lean=74, torso_turn=-0.18, crouch=1,  hands=(344, 550), club=(456, 876), club_kind="driver", look="ball")),
        (0.20, dict(spine_lean=72, torso_turn=-0.38, crouch=2,  hands=(312, 530), club=(340, 792), club_kind="driver", look="ball")),
        (0.32, dict(spine_lean=68, torso_turn=-0.68, crouch=3,  hands=(246, 442), club=(146, 354),
                    l_elb=(272, 412), r_elb=(206, 448), club_kind="driver", look="ball")),
        (0.44, dict(spine_lean=64, torso_turn=-0.96, crouch=4,  hands=(212, 304), club=(388, 264),
                    l_elb=(246, 336), r_elb=(176, 366), club_behind=True, club_kind="driver", look="ball")),
        (0.52, dict(spine_lean=69, torso_turn=-0.46, crouch=9,  hands=(264, 412), club=(166, 274),
                    l_elb=(276, 392), r_elb=(224, 442), club_kind="driver", look="ball", swoosh=0.35, swoosh_a0=275, swoosh_a1=355)),
        (0.61, dict(spine_lean=73, torso_turn=-0.04, crouch=7,  hands=(326, 504), club=(284, 720),
                    l_elb=(310, 448), r_elb=(276, 492), club_kind="driver", look="ball", r_heel_up=0.10, swoosh=0.72, swoosh_a0=305, swoosh_a1=35)),
        (0.68, dict(spine_lean=74, torso_turn=0.30,  crouch=4,  hands=(368, 548), club=(542, 916),
                    club_kind="driver", look="ball", r_heel_up=0.28, swoosh=1.0, swoosh_a0=332, swoosh_a1=74)),
        (0.78, dict(spine_lean=60, torso_turn=0.74,  crouch=-4, hands=(368, 418), club=(492, 266),
                    l_elb=(328, 404), r_elb=(334, 434), club_kind="driver", look="target", r_heel_up=0.68, swoosh=0.45, swoosh_a0=10, swoosh_a1=88)),
        (0.90, dict(spine_lean=32, torso_turn=0.96,  crouch=-13,hands=(252, 306), club=(392, 312),
                    l_elb=(222, 342), r_elb=(268, 340), club_behind=True, club_kind="driver", look="target", r_heel_up=0.94)),
        (1.00, dict(spine_lean=25, torso_turn=1.00,  crouch=-16,hands=(214, 286), club=(362, 368),
                    l_elb=(194, 332), r_elb=(248, 330), club_behind=True, club_kind="driver", look="target", r_heel_up=1.00)),
    ]

    iron_keys = [
        (0.00, dict(spine_lean=78, torso_turn=0.00, crouch=6,   hands=(362, 566), club=(510, 916), club_kind="iron", look="ball")),
        (0.18, dict(spine_lean=74, torso_turn=-0.34, crouch=7,  hands=(314, 534), club=(346, 804), club_kind="iron", look="ball")),
        (0.36, dict(spine_lean=69, torso_turn=-0.66, crouch=7,  hands=(250, 444), club=(158, 350),
                    l_elb=(274, 416), r_elb=(210, 450), club_kind="iron", look="ball")),
        (0.50, dict(spine_lean=66, torso_turn=-0.88, crouch=8,  hands=(220, 322), club=(356, 256),
                    l_elb=(248, 348), r_elb=(182, 376), club_behind=True, club_kind="iron", look="ball")),
        (0.62, dict(spine_lean=72, torso_turn=-0.20, crouch=10, hands=(302, 480), club=(210, 420),
                    l_elb=(292, 430), r_elb=(254, 474), club_kind="iron", look="ball", r_heel_up=0.08, swoosh=0.58, swoosh_a0=295, swoosh_a1=24)),
        (0.71, dict(spine_lean=75, torso_turn=0.28,  crouch=6,  hands=(364, 554), club=(512, 916),
                    club_kind="iron", look="ball", r_heel_up=0.26, swoosh=0.95, swoosh_a0=332, swoosh_a1=72)),
        (0.84, dict(spine_lean=56, torso_turn=0.76,  crouch=-3, hands=(356, 414), club=(476, 272),
                    l_elb=(318, 400), r_elb=(326, 428), club_kind="iron", look="target", r_heel_up=0.70, swoosh=0.35)),
        (1.00, dict(spine_lean=28, torso_turn=0.98,  crouch=-12,hands=(222, 294), club=(354, 358),
                    l_elb=(202, 338), r_elb=(252, 336), club_behind=True, club_kind="iron", look="target", r_heel_up=0.96)),
    ]

    putt_keys = [
        (0.00, dict(spine_lean=88, torso_turn=0.00, crouch=22, hands=(366, 598), club=(468, 918),
                    l_elb=(340, 506), r_elb=(306, 522), club_kind="putter", look="ball")),
        (0.40, dict(spine_lean=88, torso_turn=-0.11, crouch=22, hands=(344, 600), club=(414, 913),
                    l_elb=(324, 508), r_elb=(290, 524), club_kind="putter", look="ball")),
        (0.64, dict(spine_lean=87, torso_turn=0.02, crouch=22, hands=(368, 597), club=(470, 918),
                    l_elb=(341, 506), r_elb=(308, 522), club_kind="putter", look="ball")),
        (1.00, dict(spine_lean=84, torso_turn=0.17, crouch=20, hands=(390, 589), club=(518, 900),
                    l_elb=(355, 502), r_elb=(327, 518), club_kind="putter", look="target")),
    ]

    poses = []
    poses.extend(_sample_pose_chain(drv_keys, 24))   # 0..23
    poses.extend(_sample_pose_chain(iron_keys, 12))  # 24..35
    poses.extend(_sample_pose_chain(putt_keys, 6))   # 36..41
    # 42: Birdie Fist-Pump Celebration
    poses.append(dict(spine_lean=22, torso_turn=0.85, crouch=-16, hands=(348, 268), club=(210, 620),
                      l_elb=(296, 336), r_elb=(314, 344), club_behind=True, club_kind="putter", look="target", r_heel_up=0.35))
    # 43: Composed Par/Approach Watch down the fairway
    poses.append(dict(spine_lean=32, torso_turn=0.75, crouch=-8, hands=(318, 556), club=(432, 916),
                      club_kind="iron", look="target"))

    frames = []
    for idx, cfg in enumerate(poses):
        rgba_r = _render_links_golfer_pose(cfg)
        rgba_l = apply_pbr_relight(ImageOps.mirror(rgba_r), warmth=1.02, contrast=1.03, sharpen=False)
        frames.append(pack_4dirs(
            f"SIM_SPR_LINKS_GOLFER_{idx}",
            [rgba_r, rgba_l, rgba_l, rgba_r],
            [0.385, 1.0 - 0.385, 1.0 - 0.385, 0.385],
            [0.935, 0.935, 0.935, 0.935],
        ))
    return frames


def _pack_single_rgba(rgba, ax_frac, ay_frac):
    """Stores full 32-bit True-Color RGBA (zero 256-color quantization!) for DSPK v5 lossless QOI packing."""
    tw, th = rgba.size
    return {
        "w": tw,
        "h": th,
        "ax": int(round(tw * ax_frac)),
        "ay": int(round(th * ay_frac)),
        "rgba_bytes": rgba.tobytes(),
        "raw_bytes": tw * th * 4,
        "img": rgba,
    }


def pack_4dirs(sym, imgs_4, ax_4, ay_4):
    """Packs equal 4 directional views [SE, SW, NW, NE] for a logical SimSpriteId."""
    if isinstance(ax_4, (int, float)):
        ax_4 = [ax_4] * 4
    if isinstance(ay_4, (int, float)):
        ay_4 = [ay_4] * 4
    dirs = [_pack_single_rgba(imgs_4[d], ax_4[d], ay_4[d]) for d in range(4)]
    return {
        "sym": sym,
        "w": dirs[0]["w"],
        "h": dirs[0]["h"],
        "dirs": dirs,
        "raw_bytes": sum(d["raw_bytes"] for d in dirs),
        "img": dirs[0]["img"],
    }


def make_4dirs_from_se_ne(raw_se, raw_ne, ax_frac=0.50, ay_frac=0.94):
    """Builds [SE, SW, NW, NE] with consistent upper-left sun PBR relighting AFTER mirroring."""
    im_se = apply_pbr_relight(raw_se)
    im_sw = apply_pbr_relight(ImageOps.mirror(raw_se))
    im_nw = apply_pbr_relight(ImageOps.mirror(raw_ne))
    im_ne = apply_pbr_relight(raw_ne)
    return [im_se, im_sw, im_nw, im_ne], [ax_frac, 1.0 - ax_frac, 1.0 - ax_frac, ax_frac], [ay_frac] * 4


def make_4dirs_scenery(raw_base, ax_frac=0.50, ay_frac=0.86, alt_back=None):
    """Builds 4 distinct rotational views [SE, SW, NW, NE] for architecture, foliage & props."""
    raw_b = alt_back if alt_back is not None else fast_grade_c(
        raw_base.resize((max(8, int(round(raw_base.width * 0.98))), max(8, int(round(raw_base.height * 1.01)))), Image.Resampling.LANCZOS),
        3.5, 0.97, 0.97, mirror=False, is_foliage=True
    )
    return make_4dirs_from_se_ne(raw_base, raw_b, ax_frac, ay_frac)


def pack_rgba(sym, rgba_already_relit, ax_frac, ay_frac):
    im_sw = apply_pbr_relight(ImageOps.mirror(rgba_already_relit), warmth=1.01, contrast=1.02, sharpen=False)
    im_ne = apply_pbr_relight(
        rgba_already_relit.resize((max(8, int(round(rgba_already_relit.width * 0.98))), rgba_already_relit.height), Image.Resampling.LANCZOS),
        warmth=1.00, contrast=1.03, sharpen=False
    )
    im_nw = apply_pbr_relight(ImageOps.mirror(im_ne), warmth=1.01, contrast=1.02, sharpen=False)
    return pack_4dirs(sym, [rgba_already_relit, im_sw, im_nw, im_ne],
                      [ax_frac, 1.0 - ax_frac, 1.0 - ax_frac, ax_frac], [ay_frac] * 4)


# 32-Variant Botanical / Grove / Silhouette Generator Recipe Table
GRADE_32 = [
    # (hue_deg, sat, bri, asp_x, asp_y, mirror)
    (  0.0, 1.00, 1.00, 1.00, 1.00, False),
    (  7.0, 1.10, 1.04, 0.94, 1.05, True),
    ( -8.0, 0.94, 0.95, 1.06, 0.96, False),
    ( 14.0, 1.15, 0.99, 0.91, 0.94, True),
    (-13.0, 1.06, 1.06, 1.05, 1.03, False),
    ( 20.0, 1.12, 1.02, 0.97, 1.08, True),
    (-18.0, 0.92, 0.93, 1.08, 0.92, True),
    (  5.0, 1.18, 1.07, 0.89, 0.90, False),
    (-10.0, 1.04, 0.97, 1.02, 1.06, True),
    ( 12.0, 0.96, 1.05, 0.95, 0.98, False),
]


def build_32_variants_for_family(fam, master_list):
    is_foliage = fam not in ("BENCH", "GOLF_CART", "FOUNTAIN", "FESTIVAL_TENT", "VALK_TOMBSTONE", "ROCK_GRANITE", "DESERT_ROCK")
    can_grove  = fam not in ("BENCH", "GOLF_CART", "FOUNTAIN", "FESTIVAL_TENT")

    # Dedicated true Rear-NE master for all 32 GOLF_CART variants (twin rear golf bags & taillights!)
    cart_rear_ne = None
    if fam == "GOLF_CART":
        cart_rear_ne = premul_resize_norelight(load_keyed("iso_golf_cart_ne_1797639232571.jpg"), 122, 102)

    bases = []
    for fname, mw, mh, ax, ay in master_list:
        raw = load_keyed(fname)
        bases.append((premul_resize_norelight(raw, mw, mh), mw, mh, ax, ay))

    nb = len(bases)
    out = []
    for v in range(SIM_SPR_VARIANTS):
        b_raw, mw, mh, ax, ay = bases[v % nb]
        if fam == "GOLF_CART":
            # True 4-directional Golf Carts: SE/SW front headlights & windshield, NW/NE rear golf bags & taillights!
            h_shifts = [0, 35, -40, 110, -115, 165, 72, -82]
            hd = h_shifts[v % len(h_shifts)] if v >= nb else 0.0
            sm = 1.0 + ((v % 4) - 1) * 0.08 if v >= nb else 1.0
            bm = 1.0 + ((v % 3) - 1) * 0.04 if v >= nb else 1.0
            se_v = fast_grade_c(b_raw, hd, sm, bm, mirror=False, is_foliage=True, preserve_skin=True)
            ne_v = fast_grade_c(cart_rear_ne, hd, sm, bm, mirror=False, is_foliage=True, preserve_skin=True)
            imgs4, ax4, ay4 = make_4dirs_from_se_ne(se_v, ne_v, ax, ay)
            out.append(pack_4dirs(f"SIM_SPR_{fam}_{v}", imgs4, ax4, ay4))
            continue

        if v < nb:
            raw_front = b_raw
            raw_back = bases[(v + 1) % nb][0] if (nb > 1 and is_foliage) else None
        elif v < 18 or not can_grove:
            g = GRADE_32[(v - nb) % len(GRADE_32)]
            graded = fast_grade_c(b_raw, g[0], g[1], g[2], mirror=g[5], is_foliage=is_foliage)
            scl = 0.86 + ((v * 7) % 5) * 0.055
            raw_front = premul_resize_norelight(graded, int(round(mw * scl * g[3])), int(round(mh * scl * g[4])), g[3], g[4])
            raw_back = None
        elif v < 27:
            b2_raw = bases[(v + 1 + (v // 3)) % nb][0]
            g1 = GRADE_32[v % len(GRADE_32)]
            g2 = GRADE_32[(v + 3) % len(GRADE_32)]
            a_im = fast_grade_c(b_raw, g1[0], g1[1], g1[2], mirror=(v % 2 == 1), is_foliage=is_foliage)
            b_im = fast_grade_c(b2_raw, g2[0], g2[1], g2[2], mirror=(v % 2 == 0), is_foliage=is_foliage)
            raw_front = premul_resize_norelight(compose_grove(a_im, b_im, None, wide=1.24, mir_b=False), int(round(mw * 1.24)), int(round(mh * 1.06)))
            raw_back  = premul_resize_norelight(compose_grove(b_im, a_im, None, wide=1.24, mir_b=True),  int(round(mw * 1.24)), int(round(mh * 1.06)))
        else:
            b2_raw = bases[(v + 1) % nb][0]
            b3_raw = bases[(v + 2) % nb][0]
            g1 = GRADE_32[v % len(GRADE_32)]
            a_im = fast_grade_c(b_raw, g1[0], g1[1], g1[2], mirror=(v & 1) == 1, is_foliage=is_foliage)
            raw_front = premul_resize_norelight(compose_grove(a_im, b2_raw, b3_raw, wide=1.34, mir_b=True),  int(round(mw * 1.32)), int(round(mh * 1.08)))
            raw_back  = premul_resize_norelight(compose_grove(b2_raw, a_im, b3_raw, wide=1.34, mir_b=False), int(round(mw * 1.32)), int(round(mh * 1.08)))

        imgs4, ax4, ay4 = make_4dirs_scenery(raw_front, ax, ay, alt_back=raw_back)
        out.append(pack_4dirs(f"SIM_SPR_{fam}_{v}", imgs4, ax4, ay4))
    return out


def build_people_group_4dir(prefix, pair_specs, count, mw, mh, ay=0.94):
    """
    Builds `count` characters/vehicles where EVERY entry has 4 authentic directional views:
      0: SE (Front-Right), 1: SW (Front-Left), 2: NW (Rear-Left), 3: NE (Rear-Right)!
    pair_specs: list of (se_file, is_people_se, ne_file, is_people_ne)
    """
    pairs = []
    for se_fn, se_isp, ne_fn, ne_isp in pair_specs:
        raw_se = premul_resize_norelight(load_keyed(se_fn, is_people=se_isp), mw, mh)
        raw_ne = premul_resize_norelight(load_keyed(ne_fn, is_people=ne_isp), mw, mh)
        pairs.append((raw_se, raw_ne))

    hues = [0, 32, -36, 74, -78, 122, -128, 168, 48, -54, 96, -104, 145, -152, 20, -22]
    sats = [1.0, 1.12, 0.92, 1.16, 0.89, 1.08, 0.95, 1.14]
    bris = [1.0, 1.05, 0.95, 1.03, 0.97, 1.06, 0.94, 1.02]
    out = []
    for i in range(count):
        base_se, base_ne = pairs[i % len(pairs)]
        if i < len(pairs):
            se_i, ne_i = base_se, base_ne
        else:
            k = i - len(pairs)
            hd, sm, bm = hues[k % len(hues)], sats[k % len(sats)], bris[k % len(bris)]
            se_i = fast_grade_c(base_se, hd, sm, bm, mirror=False, is_foliage=True, preserve_skin=True)
            ne_i = fast_grade_c(base_ne, hd, sm, bm, mirror=False, is_foliage=True, preserve_skin=True)
            scl = 0.96 + (k % 3) * 0.03
            if abs(scl - 1.0) > 0.005:
                se_i = se_i.resize((max(12, int(se_i.width * scl)), max(12, int(se_i.height * scl))), Image.Resampling.LANCZOS)
                ne_i = ne_i.resize((max(12, int(ne_i.width * scl)), max(12, int(ne_i.height * scl))), Image.Resampling.LANCZOS)
        imgs4, ax4, ay4 = make_4dirs_from_se_ne(se_i, ne_i, 0.50, ay)
        out.append(pack_4dirs(f"{prefix}_{i}", imgs4, ax4, ay4))
    return out


def main():
    os.makedirs(OUT_PNG_DIR, exist_ok=True)
    sprites = []

    print("1/4 Building 26 Hero Landmarks & Authentic SimGolf Resort Facilities...")
    for sym, fname, mw, mh, ax, ay in HERO_MASTER_SPECS:
        rgba = premul_resize(load_keyed(fname), mw, mh)
        sprites.append(pack_rgba(sym, rgba, ax, ay))

    SIMGOLF_FACILITY_SPECS = [
        ("SIM_SPR_PRO_SHOP",       "PRO_SHOP",       0.50, 0.82),
        ("SIM_SPR_DRIVING_RANGE",  "DRIVING_RANGE",  0.50, 0.82),
        ("SIM_SPR_RESORT_HOTEL",   "RESORT_HOTEL",   0.50, 0.85),
        ("SIM_SPR_TENNIS_COURT",   "TENNIS_COURT",   0.50, 0.78),
        ("SIM_SPR_MARINA",         "MARINA",         0.50, 0.82),
        ("SIM_SPR_POOL_CABANA",    "POOL_CABANA",    0.50, 0.80),
        ("SIM_SPR_GAZEBO",         "GAZEBO",         0.50, 0.86),
        ("SIM_SPR_CHAMP_STATUE",   "CHAMP_STATUE",   0.50, 0.90),
        ("SIM_SPR_CHAPEL",         "CHAPEL",         0.50, 0.86),
        ("SIM_SPR_STONEHENGE",     "STONEHENGE",     0.50, 0.78),
        ("SIM_SPR_COVERED_BRIDGE", "COVERED_BRIDGE", 0.50, 0.74),
        ("SIM_SPR_CLOCK_TOWER",    "CLOCK_TOWER",    0.50, 0.90),
        ("SIM_SPR_HELIPAD",        "HELIPAD",        0.50, 0.76),
        ("SIM_SPR_GRANDSTAND",     "GRANDSTAND",     0.50, 0.82),
        ("SIM_SPR_WEEDS",          "WEEDS",          0.50, 0.82),
    ]
    for sym, kind, ax, ay in SIMGOLF_FACILITY_SPECS:
        rgba = build_simgolf_facility(kind)
        sprites.append(pack_rgba(sym, rgba, ax, ay))
        print(f"  {sym}: {rgba.width}x{rgba.height}")

    # 8 Smooth Animated Dutch Windmill Sail-Rotation Frames (SIM_SPR_WINDMILL_0 .. 7 = 32 steps per 360 deg!)
    for wf in range(8):
        wm_rgba = build_simgolf_facility("WINDMILL", anim_phase=(wf / 8.0))
        sprites.append(pack_rgba(f"SIM_SPR_WINDMILL_{wf}", wm_rgba, 0.50, 0.88))
    print("  SIM_SPR_WINDMILL_0..7: 8 animated sail-rotation frames ready")

    print(f"2/4 Building 19 Scenery Families x {SIM_SPR_VARIANTS} HD Variants = {19 * SIM_SPR_VARIANTS} Sprites...")
    for fam, mlist in SCENERY_FAMILIES:
        fam_sprs = build_32_variants_for_family(fam, mlist)
        sprites.extend(fam_sprs)
        print(f"  {fam:15s}: {len(fam_sprs)} PBR HD variants ready")

    print("3/4 Building 44 Silky 60fps 3D Behind-The-Player Links/PGA Golfer Sprites...")
    links_sprs = build_links_3d_golfer_frames()
    sprites.extend(links_sprs)
    print(f"  LINKS_GOLFER: {len(links_sprs)} 3D behind-player frames ready")

    print("4/4 Building 160 True 4-Directional (SE/SW/NW/NE) HD Golfers, Guests, Staff, Spectators & Carts...")
    MALE_SE   = ("iso_golfer_male_se_1797639150042.jpg",   False)
    MALE_NE   = ("iso_golfer_male_ne_v3_1797639236715.jpg", False)
    FEMALE_SE = ("iso_golfer_female_se_3d_1797639180019.jpg", False)
    FEMALE_NE = ("iso_golfer_female_ne_1797639164318.jpg", False)
    CADDY_SE  = ("iso_caddy_se_1797639188886.jpg",         False)
    CADDY_NE  = ("iso_caddy_ne_1797639307704.jpg",         False)
    GK_SE     = ("iso_greenskeeper_se_3d_1797639296982.jpg", False)
    GK_NE     = ("iso_greenskeeper_ne_v3_1797639203511.jpg", False)
    BEV_SE    = ("iso_bev_cart_se_1797639253126.jpg",      False)
    BEV_NE    = ("iso_bev_cart_ne_1797639166726.jpg",      False)
    RNG_SE    = ("iso_ranger_cart_se_1797639249836.jpg",   False)
    RNG_NE    = ("iso_ranger_cart_ne_1797639159790.jpg",   False)

    sprites.extend(build_people_group_4dir("SIM_SPR_DANNY", [
        ("danny_0.png", True, *MALE_NE),
        ("danny_1.png", True, *MALE_NE),
        ("danny_2.png", True, *MALE_NE),
        (*MALE_SE,            *MALE_NE),
    ], 16, 84, 98))
    sprites.extend(build_people_group_4dir("SIM_SPR_CADDY", [
        (*CADDY_SE, *CADDY_NE),
        ("caddy_0.png", True, *CADDY_NE),
    ], 12, 86, 100))
    sprites.extend(build_people_group_4dir("SIM_SPR_RIVAL", [
        (*MALE_SE,   *MALE_NE),
        (*FEMALE_SE, *FEMALE_NE),
    ], 16, 84, 98))
    sprites.extend(build_people_group_4dir("SIM_SPR_GUEST", [
        (*MALE_SE,   *MALE_NE),
        (*FEMALE_SE, *FEMALE_NE),
        (*CADDY_SE,  *CADDY_NE),
    ], 32, 84, 98))
    sprites.extend(build_people_group_4dir("SIM_SPR_STAFF_GK", [
        (*GK_SE, *GK_NE),
    ], 8, 86, 100))
    sprites.extend(build_people_group_4dir("SIM_SPR_STAFF_MARSHAL", [
        (*RNG_SE,  *RNG_NE),
        (*MALE_SE, *MALE_NE),
    ], 8, 120, 104, 0.85))
    sprites.extend(build_people_group_4dir("SIM_SPR_SPEC", [
        ("spec_0.png", True, *MALE_NE),
        ("spec_1.png", True, *FEMALE_NE),
        (*MALE_SE,           *MALE_NE),
        (*FEMALE_SE,         *FEMALE_NE),
    ], 24, 80, 96))
    sprites.extend(build_people_group_4dir("SIM_SPR_SHACK_KID", [
        (*CADDY_SE, *CADDY_NE),
        (*MALE_SE,  *MALE_NE),
    ], 12, 80, 94))
    sprites.extend(build_people_group_4dir("SIM_SPR_FESTIVAL_GOER", [
        ("festival_0.png", True, *FEMALE_NE),
        ("festival_1.png", True, *MALE_NE),
        (*FEMALE_SE,             *FEMALE_NE),
        (*MALE_SE,               *MALE_NE),
    ], 16, 82, 96))
    sprites.extend(build_people_group_4dir("SIM_SPR_CARL", [
        (*GK_SE, *GK_NE),
    ], 8, 88, 100))
    sprites.extend(build_people_group_4dir("SIM_SPR_BEV_CART", [
        (*BEV_SE, *BEV_NE),
    ], 4, 134, 114, 0.84))

    sprites.extend(build_people_group_4dir("SIM_SPR_RANGER_TMP", [(*RNG_SE, *RNG_NE)], 1, 132, 112, 0.84))
    sprites[-1]["sym"] = "SIM_SPR_RANGER"
    sprites.extend(build_people_group_4dir("SIM_SPR_ASH_TMP", [("ash.png", True, *GK_NE)], 1, 84, 96, 0.94))
    sprites[-1]["sym"] = "SIM_SPR_ASH"
    sprites.extend(build_people_group_4dir("SIM_SPR_ZOMBIE_TMP", [("zombie.png", True, *GK_NE)], 1, 80, 94, 0.94))
    sprites[-1]["sym"] = "SIM_SPR_ZOMBIE"
    sprites.append(pack_rgba("SIM_SPR_BALL_WASHER", build_ball_washer(), 0.50, 0.92))

    # Write DSPK v5 True-Color 32-bit Lossless QOI binary pack via build/dspk5_pack.exe
    total_slots = len(sprites) * 4
    total_raw = sum(sp["raw_bytes"] for sp in sprites)
    raw_tmp = os.path.join(os.path.dirname(OUT_PAK), "_dspk5_raw.tmp")
    packer_exe = r"c:\Users\adam\code\Duffer\build\dspk5_pack.exe"
    if not os.path.exists(packer_exe):
        os.makedirs(os.path.dirname(packer_exe), exist_ok=True)
        subprocess.check_call([r"C:\mingw32\bin\gcc.exe", "-std=c99", "-O3",
                               r"c:\Users\adam\code\Duffer\tools\dspk5_pack.c", "-o", packer_exe])

    print(f"Packing {OUT_PAK} (DSPK v5 True-Color 32-bit RGBA: {len(sprites)} sprites x 4 dirs = {total_slots} slots, raw={total_raw / (1024*1024):.2f} MB)...")
    with open(raw_tmp, "wb") as f:
        f.write(struct.pack("<I", total_slots))
        for sp in sprites:
            for d_entry in sp["dirs"]:
                f.write(struct.pack("<iiii", d_entry["w"], d_entry["h"], d_entry["ax"], d_entry["ay"]))
                f.write(d_entry["rgba_bytes"])

    subprocess.check_call([packer_exe, raw_tmp, OUT_PAK])
    if os.path.exists(raw_tmp):
        os.remove(raw_tmp)

    pak_mb = os.path.getsize(OUT_PAK) / (1024.0 * 1024.0)
    print(f"Saved {OUT_PAK} ({pak_mb:.2f} MB lossless 32-bit True-Color QOI across {total_slots} 4-directional sprites!)")

    # Write src/sim_sprites.h (C & C++14 compatible!)
    with open(OUT_HEADER, "w", encoding="utf-8", newline="\n") as f:
        f.write("#ifndef SIM_SPRITES_H\n#define SIM_SPRITES_H\n\n")
        f.write("#include <stdint.h>\n#include <stdbool.h>\n\n")
        f.write("#ifdef __cplusplus\nextern \"C\" {\n#endif\n\n")
        f.write(f"#define SIM_SPR_VARIANTS {SIM_SPR_VARIANTS}\n")
        f.write("#define SIM_SPR_DIR_COUNT 4\n")
        f.write("#define SIM_SPR_GUEST_COUNT 32\n")
        f.write("#define SIM_SPR_WINDMILL_FRAMES 8\n")
        f.write(f"#define SIM_SPR_LINKS_GOLFER_COUNT {len(links_sprs)}\n\n")
        f.write("typedef enum {\n")
        for i, sp in enumerate(sprites):
            f.write(f"    {sp['sym']} = {i},\n")
        f.write(f"    SIM_SPR_COUNT = {len(sprites)}\n")
        f.write("} SimSpriteId;\n\n")
        f.write("#define SIM_SPR_TOTAL_SLOTS (SIM_SPR_COUNT * SIM_SPR_DIR_COUNT)\n\n")
        for fam, _ in SCENERY_FAMILIES:
            f.write(f"#define SIM_SPR_{fam} SIM_SPR_{fam}_0\n")
        f.write("#define SIM_SPR_WINDMILL SIM_SPR_WINDMILL_0\n")
        f.write("#define SIM_SPR_BEV_CART SIM_SPR_BEV_CART_0\n")
        f.write("#define SIM_SPR_LINKS_GOLFER SIM_SPR_LINKS_GOLFER_0\n")
        f.write("#define SIM_SPR_GUEST SIM_SPR_GUEST_0\n")
        f.write("#define SIM_SPR_STAFF_GK SIM_SPR_STAFF_GK_0\n")
        f.write("#define SIM_SPR_STAFF_MARSHAL SIM_SPR_STAFF_MARSHAL_0\n")
        f.write("""
typedef struct {
    int32_t w;
    int32_t h;
    int32_t anchor_x;
    int32_t anchor_y;
    const uint32_t *argb32; /* Lossless 32-bit True-Color 0xAARRGGBB pixels (DSPK v5) */
} SimSprite;

bool sim_sprites_load(void);
void sim_sprites_free(void);
const SimSprite *sim_get_sprite(SimSpriteId id);
const SimSprite *sim_get_sprite_dir(SimSpriteId id, int dir4);
bool sim_get_sprite_dims(SimSpriteId id, int32_t *out_w, int32_t *out_h, int32_t *out_ax, int32_t *out_ay);
bool sim_get_sprite_dims_dir(SimSpriteId id, int dir4, int32_t *out_w, int32_t *out_h, int32_t *out_ax, int32_t *out_ay);

#ifdef __cplusplus
}
#endif

#endif /* SIM_SPRITES_H */
""")

    # Write lazy 32-bit True-Color QOI runtime loader src/sim_sprites.c
    with open(OUT_SOURCE, "w", encoding="utf-8", newline="\n") as f:
        f.write('''#include "sim_sprites.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(USE_WIN32_GDI) && !defined(GBA_BUILD)
#include <SDL2/SDL.h>
#endif

typedef struct {
    int32_t  w, h, ax, ay;
    uint32_t qoi_len;
    uint8_t  *qoi_data;
    uint32_t *argb_dec;
} PackedEntry;

static PackedEntry s_entries[SIM_SPR_TOTAL_SLOTS];
static SimSprite   s_sprites[SIM_SPR_TOTAL_SLOTS];
static bool        s_loaded = false;

static void qoi_decode_argb(const uint8_t *src, uint32_t src_len, uint32_t *dst, size_t npix) {
    uint32_t index[64];
    memset(index, 0, sizeof(index));
    uint8_t pr = 0, pg = 0, pb = 0, pa = 0;
    uint32_t prev_key = 0;
    uint32_t prev_argb = 0;
    uint32_t si = 0;
    int run = 0;

    for (size_t di = 0; di < npix; ++di) {
        if (run > 0) {
            run--;
            dst[di] = prev_argb;
            continue;
        }
        if (si >= src_len) {
            dst[di] = prev_argb;
            continue;
        }
        uint8_t b0 = src[si++];
        if (b0 == 0xFEu) {
            if (si + 3 <= src_len) {
                pr = src[si++]; pg = src[si++]; pb = src[si++];
            }
            prev_key = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
            index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_key;
        } else if (b0 == 0xFFu) {
            if (si + 4 <= src_len) {
                pr = src[si++]; pg = src[si++]; pb = src[si++]; pa = src[si++];
            }
            prev_key = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
            index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_key;
        } else if ((b0 & 0xC0u) == 0x00u) {
            prev_key = index[b0 & 63u];
            pa = (uint8_t)(prev_key >> 24);
            pr = (uint8_t)((prev_key >> 16) & 63u);
            pg = (uint8_t)((prev_key >> 8) & 63u);
            pb = (uint8_t)(prev_key & 63u);
        } else if ((b0 & 0xC0u) == 0x40u) {
            pr = (uint8_t)((pr + ((int)((b0 >> 4) & 3u) - 2)) & 63);
            pg = (uint8_t)((pg + ((int)((b0 >> 2) & 3u) - 2)) & 63);
            pb = (uint8_t)((pb + ((int)(b0 & 3u) - 2)) & 63);
            prev_key = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
            index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_key;
        } else if ((b0 & 0xC0u) == 0x80u) {
            uint8_t b1 = (si < src_len) ? src[si++] : 0u;
            int dg = (int)(b0 & 0x3Fu) - 32;
            pr = (uint8_t)((pr + dg - 8 + (int)((b1 >> 4) & 0x0Fu)) & 63);
            pg = (uint8_t)((pg + dg) & 63);
            pb = (uint8_t)((pb + dg - 8 + (int)(b1 & 0x0Fu)) & 63);
            prev_key = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
            index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_key;
        } else {
            run = (int)(b0 & 0x3Fu);
            dst[di] = prev_argb;
            continue;
        }
        uint32_t r8 = ((uint32_t)pr << 2) | ((uint32_t)pr >> 4);
        uint32_t g8 = ((uint32_t)pg << 2) | ((uint32_t)pg >> 4);
        uint32_t b8 = ((uint32_t)pb << 2) | ((uint32_t)pb >> 4);
        prev_argb = (pa == 0) ? 0u : (((uint32_t)pa << 24) | (r8 << 16) | (g8 << 8) | b8);
        dst[di] = prev_argb;
    }
}

static FILE *open_pak(void) {
    FILE *fp = fopen("assets/sprites/sprites_hd.pak", "rb");
    if (fp) return fp;
#if !defined(USE_WIN32_GDI) && !defined(GBA_BUILD)
    char *base = SDL_GetBasePath();
    if (base) {
        char p[1024];
        snprintf(p, sizeof(p), "%sassets/sprites/sprites_hd.pak", base);
        fp = fopen(p, "rb");
        if (!fp) {
            snprintf(p, sizeof(p), "%s../Resources/assets/sprites/sprites_hd.pak", base);
            fp = fopen(p, "rb");
        }
        SDL_free(base);
        if (fp) return fp;
    }
#endif
    return fopen("ports/Duffer/assets/sprites/sprites_hd.pak", "rb");
}

bool sim_sprites_load(void) {
    if (s_loaded) return true;
    memset(s_entries, 0, sizeof(s_entries));
    memset(s_sprites, 0, sizeof(s_sprites));
    FILE *fp = open_pak();
    if (!fp) {
        fprintf(stderr, "sim_sprites_load: sprites_hd.pak not found!\\n");
        return false;
    }
    char magic[4];
    uint32_t ver = 0, count = 0;
    if (fread(magic, 1, 4, fp) != 4 || memcmp(magic, "DSPK", 4) != 0 ||
        fread(&ver, 4, 1, fp) != 1 || fread(&count, 4, 1, fp) != 1 ||
        ver != 5 || count != SIM_SPR_TOTAL_SLOTS) {
        fprintf(stderr, "sim_sprites_load: bad header ver=%u count=%u (expected 5 / %u)\\n",
                ver, count, (unsigned)SIM_SPR_TOTAL_SLOTS);
        fclose(fp);
        return false;
    }
    for (uint32_t i = 0; i < count; ++i) {
        int32_t hdr[4];
        uint32_t qlen = 0;
        if (fread(hdr, 4, 4, fp) != 4 || fread(&qlen, 4, 1, fp) != 1) {
            fclose(fp); sim_sprites_free(); return false;
        }
        PackedEntry *e = &s_entries[i];
        e->w = hdr[0]; e->h = hdr[1]; e->ax = hdr[2]; e->ay = hdr[3];
        e->qoi_len = qlen;
        e->qoi_data = (uint8_t *)malloc(qlen ? qlen : 1);
        if (!e->qoi_data || fread(e->qoi_data, 1, qlen, fp) != qlen) {
            fclose(fp); sim_sprites_free(); return false;
        }
        s_sprites[i].w = e->w;
        s_sprites[i].h = e->h;
        s_sprites[i].anchor_x = e->ax;
        s_sprites[i].anchor_y = e->ay;
        s_sprites[i].argb32 = NULL;
    }
    fclose(fp);
    s_loaded = true;
    return true;
}

void sim_sprites_free(void) {
    for (int i = 0; i < SIM_SPR_TOTAL_SLOTS; ++i) {
        free(s_entries[i].qoi_data);
        free(s_entries[i].argb_dec);
    }
    memset(s_entries, 0, sizeof(s_entries));
    memset(s_sprites, 0, sizeof(s_sprites));
    s_loaded = false;
}

bool sim_get_sprite_dims_dir(SimSpriteId id, int dir4, int32_t *out_w, int32_t *out_h, int32_t *out_ax, int32_t *out_ay) {
    if (!s_loaded && !sim_sprites_load()) return false;
    if (id < 0 || id >= SIM_SPR_COUNT) return false;
    int slot = ((int)id << 2) | (dir4 & 3);
    if (out_w)  *out_w  = s_entries[slot].w;
    if (out_h)  *out_h  = s_entries[slot].h;
    if (out_ax) *out_ax = s_entries[slot].ax;
    if (out_ay) *out_ay = s_entries[slot].ay;
    return true;
}

bool sim_get_sprite_dims(SimSpriteId id, int32_t *out_w, int32_t *out_h, int32_t *out_ax, int32_t *out_ay) {
    return sim_get_sprite_dims_dir(id, 0, out_w, out_h, out_ax, out_ay);
}

const SimSprite *sim_get_sprite_dir(SimSpriteId id, int dir4) {
    if (!s_loaded && !sim_sprites_load()) return &s_sprites[0];
    if (id < 0 || id >= SIM_SPR_COUNT) id = (SimSpriteId)0;
    int slot = ((int)id << 2) | (dir4 & 3);
    PackedEntry *e = &s_entries[slot];
    if (!e->argb_dec && e->w > 0 && e->h > 0) {
        size_t n = (size_t)e->w * (size_t)e->h;
        e->argb_dec = (uint32_t *)malloc(n * sizeof(uint32_t));
        if (e->argb_dec) {
            qoi_decode_argb(e->qoi_data, e->qoi_len, e->argb_dec, n);
            free(e->qoi_data); e->qoi_data = NULL; e->qoi_len = 0;
            s_sprites[slot].argb32 = e->argb_dec;
        }
    }
    return &s_sprites[slot];
}

const SimSprite *sim_get_sprite(SimSpriteId id) {
    return sim_get_sprite_dir(id, 0);
}
''')

    # Save visual 4-Directional Preview Sheet showing SE / SW / NW / NE side-by-side!
    dir_showcase = [
        "SIM_SPR_DANNY_3", "SIM_SPR_GUEST_1", "SIM_SPR_CADDY_0", "SIM_SPR_CARL_0",
        "SIM_SPR_GOLF_CART_0", "SIM_SPR_BEV_CART_0", "SIM_SPR_RANGER", "SIM_SPR_RESORT_HOTEL",
    ]
    by_sym = {sp["sym"]: sp for sp in sprites}
    cw, ch = 180, 175
    cols = 4
    rows = len(dir_showcase)
    sheet = Image.new("RGBA", (cw * cols, (ch + 24) * rows), (42, 108, 54, 255))
    dr = ImageDraw.Draw(sheet)
    dir_names = ["SE (Front-R)", "SW (Front-L)", "NW (Rear-L)", "NE (Rear-R)"]
    for r_i, sym in enumerate(dir_showcase):
        sp = by_sym[sym]
        for c_i in range(4):
            d_ent = sp["dirs"][c_i]
            x0, y0 = c_i * cw, r_i * (ch + 24)
            dr.rectangle([x0, y0, x0 + cw, y0 + ch], fill=(54, 128, 64) if ((r_i + c_i) % 2 == 0) else (38, 88, 124))
            dr.rectangle([x0, y0 + ch, x0 + cw, y0 + ch + 24], fill=(16, 22, 30))
            im = d_ent["img"]
            fit = min((cw - 14) / float(im.width), (ch - 14) / float(im.height), 1.0)
            pim = im if fit >= 0.99 else im.resize((int(im.width * fit), int(im.height * fit)), Image.Resampling.LANCZOS)
            sheet.paste(pim, (x0 + (cw - pim.width) // 2, y0 + (ch - pim.height) // 2), pim)
            dr.text((x0 + 6, y0 + ch + 6), f"{sym[8:]} {dir_names[c_i]}", fill=(242, 242, 242))
    sheet.save(OUT_PREVIEW)
    print(f"Saved 4-directional preview: {OUT_PREVIEW}")


if __name__ == "__main__":
    main()
