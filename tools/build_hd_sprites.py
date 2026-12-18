#!/usr/bin/env python3
"""
Duffer Pro 2.0 — 2x HD Sprite Pack Builder (194 True 2x-HD Sprites)
Generates:
  - assets/sprites/sprites_hd.pak  (DSPK v2 binary pack: pal[256] + px[w*h] + al[w*h])
  - src/sim_sprites.h              (194-sprite SimSpriteId enum + SIM_SPR_VARIANTS = 8)
  - src/sim_sprites.c              (Lightweight runtime loader for sprites_hd.pak)
  - assets/sprites/preview_hd_sample.png
"""
import colorsys
import os
import struct
from collections import deque
from PIL import Image, ImageDraw, ImageEnhance, ImageOps

ARTIFACT_DIR = r"C:\Users\adam\.gemini\antigravity\brain\1c635384-03d5-4087-b256-c838f707f215"
SPRITE_SRC_DIR = r"c:\Users\adam\code\Duffer\assets\sprites_src"
OUT_PNG_DIR = r"c:\Users\adam\code\Duffer\assets\sprites"
OUT_PAK = r"c:\Users\adam\code\Duffer\assets\sprites\sprites_hd.pak"
OUT_HEADER = r"c:\Users\adam\code\Duffer\src\sim_sprites.h"
OUT_SOURCE = r"c:\Users\adam\code\Duffer\src\sim_sprites.c"
OUT_PREVIEW = r"c:\Users\adam\code\Duffer\assets\sprites\preview_hd_sample.png"

# 10 Hero Landmarks at TRUE 2x HD (2x linear = 4x pixel area!)
HERO_SPECS = [
    ("SIM_SPR_CLUBHOUSE",   "clubhouse_bushwood_1797521844196.jpg",                 296, 280, 0.50, 0.86),
    ("SIM_SPR_SNACK_SHACK", "snack_shack_1797521843386.jpg",                        164, 152, 0.52, 0.82),
    ("SIM_SPR_LIGHTHOUSE",  "lighthouse_sprite_1797521851770.jpg",                  208, 236, 0.48, 0.82),
    ("SIM_SPR_TV_TOWER",    "tv_tower_1797521849352.jpg",                           144, 236, 0.50, 0.91),
    ("SIM_SPR_BRIDGE",      "bridge_wood_1797521863699.jpg",                        156, 104, 0.50, 0.65),
    ("SIM_SPR_CASTLE",      "castle_nocturnal_1797521858678.jpg",                   312, 292, 0.50, 0.86),
    ("SIM_SPR_BURNING_MAN", "burning_man_effigy_sprite_hex_1797613387182.jpg",      272, 308, 0.50, 0.88),
    ("SIM_SPR_CADDY_SHACK", "caddy_shack_iso_1797613340428.jpg",                    208, 188, 0.50, 0.84),
    ("SIM_SPR_GUMBALL_UP",  "gumball_machine_isometric_sprite_1797613344119.jpg",    48,  68, 0.50, 0.92),
    ("SIM_SPR_GUMBALL_DOWN","knocked_over_gumball_machine_sprite_1797613339020.jpg", 68,  48, 0.50, 0.85),
]

# 19 Repeatable Scenery Families x 8 Distinct HD Variants (0..3 direct 2x masters, 4..7 botanical/seasonal/mirrored/scaled!)
SCENERY_FAMILIES = [
    ("PINE", [
        ("tree_pine_iso_1797521878467.jpg",                      120, 172, 0.50, 0.94),
        ("douglas_fir_sprite_iso_1797621496987.jpg",             124, 176, 0.50, 0.94),
        ("scotch_pine_twin_isometric_sprite_1797621518206.jpg",  128, 172, 0.50, 0.94),
        ("simgolf_coastal_pine_sprite_1797621529574.jpg",        124, 176, 0.50, 0.94),
    ]),
    ("OAK", [
        ("tree_oak_1797521860364.jpg",                           148, 156, 0.50, 0.92),
        ("simgolf_sugar_maple_sprite_1797621475988.jpg",         148, 160, 0.50, 0.92),
        ("weeping_willow_sprite_1797621530577.jpg",              152, 160, 0.50, 0.92),
        ("paper_birch_cluster_sprite_1797621487845.jpg",         144, 164, 0.50, 0.92),
    ]),
    ("FLOWERING", [
        ("tree_flowering_1797521860664.jpg",                     136, 148, 0.50, 0.92),
        ("southern_white_magnolia_sprite_1797621494259.jpg",     140, 152, 0.50, 0.92),
        ("laburnum_tree_sprite_iso_1797621562322.jpg",           140, 152, 0.50, 0.92),
        ("simgolf_redbud_crabapple_sprite_v2_1797621505267.jpg", 140, 152, 0.50, 0.92),
    ]),
    ("BUSH_LUSH", [
        ("azalea_shrub_cluster_sprite_1797613454708.jpg",         80,  60, 0.50, 0.85),
        ("simgolf_boxwood_topiary_sprite_1797621529348.jpg",      84,  64, 0.50, 0.85),
        ("hydrangea_shrub_sprite_v2_1797621572121.jpg",           84,  64, 0.50, 0.85),
        ("simgolf_fern_holly_thicket_1797621491009.jpg",          84,  64, 0.50, 0.85),
    ]),
    ("ROCK_GRANITE", [
        ("mossy_granite_boulder_cluster_1797613348057.jpg",       96,  76, 0.50, 0.82),
        ("simgolf_granite_rock_outcrop_1797621545329.jpg",       100,  80, 0.50, 0.82),
        ("mossy_creek_cobblestones_simgolf_v2_1797621571202.jpg", 96,  72, 0.50, 0.82),
        ("alpine_boulder_fern_sprite_1797621491975.jpg",         100,  80, 0.50, 0.82),
    ]),
    ("FLOWERS", [
        ("simgolf_wildflower_garden_bed_1797613342716.jpg",       92,  60, 0.50, 0.82),
        ("tulip_garden_bed_sprite_1797621548104.jpg",             92,  60, 0.50, 0.82),
        ("simgolf_lavender_marigold_sprite_1797621567759.jpg",    92,  60, 0.50, 0.82),
        ("simgolf_wildflower_clump_v2_1797621593337.jpg",         92,  64, 0.50, 0.82),
    ]),
    ("BENCH", [
        ("park_bench_sprite_1797613451678.jpg",                   84,  64, 0.50, 0.82),
        ("simgolf_stone_bench_se_1797621568410.jpg",              88,  68, 0.50, 0.82),
        ("simgolf_bench_sprite_1797621573001.jpg",                88,  68, 0.50, 0.82),
        ("park_bench_sprite_sw_1797621633792.jpg",                88,  68, 0.50, 0.82),
    ]),
    ("GOLF_CART", [
        ("golf_cart_sprite_3d_1797613361071.jpg",                116,  96, 0.50, 0.82),
        ("golf_cart_sprite_sw_1797621636265.jpg",                116,  96, 0.50, 0.82),
        ("vip_golf_cart_se_sprite_1797621635236.jpg",            120, 100, 0.50, 0.82),
        ("desert_resort_golf_cart_sprite_1797621632434.jpg",     120, 100, 0.50, 0.82),
    ]),
    ("FOUNTAIN", [
        ("simgolf_fountain_basin_1797613341588.jpg",             144, 108, 0.50, 0.78),
        ("simgolf_lion_fountain_sprite_1797621635168.jpg",       148, 116, 0.50, 0.80),
        ("simgolf_boulder_waterfall_pond_sprite_1797621671209.jpg",152,120,0.50, 0.80),
        ("simgolf_victorian_fountain_sprite_1797621671787.jpg",  148, 132, 0.50, 0.82),
    ]),
    ("CACTUS", [
        ("cactus_saguaro_1797521861883.jpg",                      96, 144, 0.50, 0.95),
        ("saguaro_cactus_sprite_1797621674360.jpg",              104, 152, 0.50, 0.95),
        ("simgolf_cactus_cluster_1797621680190.jpg",             100, 112, 0.50, 0.90),
        ("organ_pipe_ocotillo_sprite_1797621675240.jpg",         108, 148, 0.50, 0.94),
    ]),
    ("DESERT_PALM", [
        ("desert_fan_palm_sprite_iso_1797613355025.jpg",         148, 188, 0.50, 0.94),
        ("oasis_palm_trees_sprite_1797621726538.jpg",            156, 192, 0.50, 0.94),
        ("date_palm_simgolf_sprite_1797621734519.jpg",           148, 188, 0.50, 0.94),
        ("simgolf_mexican_fan_palm_cluster_1797621738417.jpg",   156, 192, 0.50, 0.94),
    ]),
    ("JOSHUA_TREE", [
        ("joshua_tree_isometric_sprite_v2_1797613458844.jpg",    124, 164, 0.50, 0.94),
        ("simgolf_joshua_tree_sprite_1797621729385.jpg",         132, 168, 0.50, 0.94),
        ("simgolf_yucca_joshua_trees_1797621729334.jpg",         128, 164, 0.50, 0.94),
        ("joshua_tree_simgolf_sprite_1797621736656.jpg",         132, 172, 0.50, 0.94),
    ]),
    ("DESERT_ROCK", [
        ("desert_sandstone_boulder_sprite_1797613442368.jpg",    108,  88, 0.50, 0.82),
        ("red_sandstone_arch_sprite_1797621749724.jpg",          116,  96, 0.50, 0.84),
        ("desert_sandstone_cluster_1797621783833.jpg",           112,  88, 0.50, 0.82),
        ("desert_mesa_boulder_sprite_1797621739303.jpg",         112,  92, 0.50, 0.82),
    ]),
    ("DESERT_BUSH", [
        ("desert_agave_sagebrush_sprite_1797613463487.jpg",       84,  64, 0.50, 0.85),
        ("desert_shrub_sprite_1797621750246.jpg",                 88,  68, 0.50, 0.85),
        ("banana_yucca_sprite_1797621790483.jpg",                 88,  72, 0.50, 0.86),
        ("desert_sagebrush_bunchgrass_sprite_1797621784033.jpg",  88,  68, 0.50, 0.85),
    ]),
    ("FESTIVAL_TENT", [
        ("burning_man_dj_dome_sprite_1797613340775.jpg",         204, 172, 0.50, 0.84),
        ("desert_festival_stage_canopy_sprite_v2_1797621810551.jpg",208,176,0.50,0.84),
        ("bedouin_lounge_tent_sprite_1797621786871.jpg",         204, 172, 0.50, 0.84),
        ("simgolf_festival_pavilion_sprite_1797621833567.jpg",   208, 176, 0.50, 0.84),
    ]),
    ("VALK_DEAD_TREE", [
        ("spooky_gnarled_dead_oak_simgolf_v3_1797613487593.jpg", 144, 176, 0.50, 0.93),
        ("simgolf_dead_elm_tree_sprite_v2_1797621854117.jpg",    148, 180, 0.50, 0.93),
        ("simgolf_dead_swamp_tree_sprite_1797621833365.jpg",     148, 180, 0.50, 0.93),
        ("dead_willow_birch_crows_sprite_1797621831776.jpg",     148, 180, 0.50, 0.93),
    ]),
    ("VALK_AUTUMN", [
        ("haunted_autumn_maple_tree_v3_1797613497792.jpg",       152, 172, 0.50, 0.92),
        ("haunted_autumn_oak_isometric_sprite_1797621930006.jpg",152, 172, 0.50, 0.92),
        ("haunted_birch_cluster_sprite_v2_1797621930030.jpg",    148, 172, 0.50, 0.92),
        ("aspen_tree_cluster_sprite_1797621902891.jpg",          148, 176, 0.50, 0.92),
    ]),
    ("VALK_TOMBSTONE", [
        ("valkenvania_graveyard_cluster_sprite_1797613453494.jpg",104, 92, 0.50, 0.84),
        ("gothic_angel_statue_sprite_1797621903115.jpg",         104, 112, 0.50, 0.86),
        ("simgolf_gothic_crypt_sprite_v2_1797621940685.jpg",     116, 104, 0.50, 0.84),
        ("simgolf_celtic_cross_lantern_sprite_1797621968375.jpg",104, 104, 0.50, 0.85),
    ]),
    ("VALK_BUSH", [
        ("valkenvania_thorn_bramble_bush_iso_1797613365344.jpg",  84,  64, 0.50, 0.85),
        ("thorny_ivy_mushroom_bush_sprite_1797621968756.jpg",     84,  68, 0.50, 0.85),
        ("simgolf_spooky_pumpkin_patch_1797621969891.jpg",        88,  68, 0.50, 0.84),
        ("briar_thicket_sprite_1797621969838.jpg",                84,  68, 0.50, 0.85),
    ]),
]

PEOPLE_SPECS = [
    ("SIM_SPR_DANNY_0",         "danny_0.png",      80, 96, 0.50, 0.94),
    ("SIM_SPR_DANNY_1",         "danny_1.png",      84, 96, 0.50, 0.94),
    ("SIM_SPR_DANNY_2",         "danny_2.png",      84, 96, 0.50, 0.94),
    ("SIM_SPR_DANNY_3",         "danny_3.png",      80, 96, 0.50, 0.94),
    ("SIM_SPR_CADDY_0",         "caddy_0.png",      84, 96, 0.50, 0.94),
    ("SIM_SPR_CADDY_1",         "caddy_1.png",      84, 96, 0.50, 0.94),
    ("SIM_SPR_CADDY_2",         "caddy_2.png",      84, 96, 0.50, 0.94),
    ("SIM_SPR_CADDY_3",         "caddy_3.png",      84, 96, 0.50, 0.94),
    ("SIM_SPR_RIVAL_0",         "rival_0.png",      80, 96, 0.50, 0.94),
    ("SIM_SPR_RIVAL_1",         "rival_1.png",      80, 96, 0.50, 0.94),
    ("SIM_SPR_RIVAL_2",         "rival_2.png",      84, 96, 0.50, 0.94),
    ("SIM_SPR_RIVAL_3",         "rival_3.png",      80, 96, 0.50, 0.94),
    ("SIM_SPR_SPEC_0",          "spec_0.png",       76, 92, 0.50, 0.94),
    ("SIM_SPR_SPEC_1",          "spec_1.png",       76, 92, 0.50, 0.94),
    ("SIM_SPR_SPEC_2",          "spec_2.png",       76, 92, 0.50, 0.94),
    ("SIM_SPR_SPEC_3",          "spec_3.png",       76, 92, 0.50, 0.94),
    ("SIM_SPR_SHACK_KID_0",     "shack_kid_0.png",  76, 92, 0.50, 0.94),
    ("SIM_SPR_SHACK_KID_1",     "shack_kid_1.png",  80, 92, 0.50, 0.94),
    ("SIM_SPR_SHACK_KID_2",     "shack_kid_2.png",  76, 92, 0.50, 0.94),
    ("SIM_SPR_SHACK_KID_3",     "shack_kid_3.png",  80, 92, 0.50, 0.94),
    ("SIM_SPR_FESTIVAL_GOER_0", "festival_0.png",   80, 96, 0.50, 0.94),
    ("SIM_SPR_FESTIVAL_GOER_1", "festival_1.png",   80, 96, 0.50, 0.94),
    ("SIM_SPR_FESTIVAL_GOER_2", "festival_2.png",   80, 96, 0.50, 0.94),
    ("SIM_SPR_FESTIVAL_GOER_3", "festival_3.png",   80, 96, 0.50, 0.94),
    ("SIM_SPR_CARL_0",          "carl_0.png",       80, 96, 0.50, 0.94),
    ("SIM_SPR_CARL_1",          "carl_1.png",       84, 96, 0.50, 0.94),
    ("SIM_SPR_CARL_2",          "carl_2.png",       84, 96, 0.50, 0.94),
    ("SIM_SPR_CARL_3",          "carl_3.png",       84, 96, 0.50, 0.94),
    ("SIM_SPR_BEV_CART",        "bev_cart.png",    128,108, 0.50, 0.84),
    ("SIM_SPR_RANGER",          "ranger.png",      128,108, 0.50, 0.84),
    ("SIM_SPR_ASH",             "ash.png",          84, 96, 0.50, 0.94),
    ("SIM_SPR_ZOMBIE",          "zombie.png",       80, 92, 0.50, 0.94),
]

# Botanical / seasonal / stone grading presets for variants 4..7
VARIANT_GRADES = [
    # (hue_shift_deg, sat_mul, bri_mul, scale_mul, mirror)
    (  8.0, 1.12, 1.06, 0.92, True),
    ( -9.0, 0.92, 0.94, 1.06, True),
    ( 16.0, 1.18, 0.98, 0.88, False),
    (-14.0, 1.06, 1.08, 1.04, True),
]


def is_pure_magenta(r, g, b):
    return (min(r, b) - g) > 72 and r > 145 and b > 145


def chroma_key_magenta(img):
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


def premul_resize(rgba, max_w, max_h):
    # Trim transparent margins
    ac = rgba.split()[3].point(lambda p: 255 if p >= 32 else 0)
    bbox = ac.getbbox()
    if bbox:
        bbox = (max(0, bbox[0] - 1), max(0, bbox[1] - 1),
                min(rgba.width, bbox[2] + 1), min(rgba.height, bbox[3] + 1))
        rgba = rgba.crop(bbox)
    scale = min(max_w / float(rgba.width), max_h / float(rgba.height))
    tw = max(8, int(round(rgba.width * scale)))
    th = max(8, int(round(rgba.height * scale)))

    r_ch, g_ch, b_ch, a_ch = rgba.split()
    rb = bytearray(r_ch.tobytes())
    gb = bytearray(g_ch.tobytes())
    bb = bytearray(b_ch.tobytes())
    ab = bytearray(a_ch.tobytes())
    for i in range(len(ab)):
        af = ab[i] / 255.0
        rb[i] = int(rb[i] * af)
        gb[i] = int(gb[i] * af)
        bb[i] = int(bb[i] * af)
    pm = Image.merge("RGBA", (
        Image.frombytes("L", rgba.size, bytes(rb)),
        Image.frombytes("L", rgba.size, bytes(gb)),
        Image.frombytes("L", rgba.size, bytes(bb)),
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


def apply_grade(rgba, hue_deg, sat_mul, bri_mul, mirror, is_foliage=True):
    if mirror:
        rgba = ImageOps.mirror(rgba)
    if not is_foliage:
        # Mild warm/cool stone or painted surface tint only
        hue_deg *= 0.25
        sat_mul = 0.96 + (sat_mul - 1.0) * 0.35
    r_ch, g_ch, b_ch, a_ch = rgba.split()
    rgb = Image.merge("RGB", (r_ch, g_ch, b_ch))
    rgb = ImageEnhance.Color(rgb).enhance(sat_mul)
    rgb = ImageEnhance.Brightness(rgb).enhance(bri_mul)
    if abs(hue_deg) > 1.0:
        px = rgb.load()
        apx = a_ch.load()
        h_shift = hue_deg / 360.0
        for y in range(rgb.height):
            for x in range(rgb.width):
                if apx[x, y] < 16:
                    continue
                r, g, b = px[x, y]
                hh, ss, vv = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
                if ss > 0.14:
                    hh = (hh + h_shift) % 1.0
                    nr, ng, nb = colorsys.hsv_to_rgb(hh, ss, vv)
                    px[x, y] = (int(nr * 255), int(ng * 255), int(nb * 255))
    out = Image.merge("RGBA", (*rgb.split(), a_ch))
    return out


def pack_rgba(sym, rgba, ax_frac, ay_frac):
    tw, th = rgba.size
    ra_b = bytearray(rgba.split()[3].tobytes())
    q_img = rgba.convert("RGB").quantize(colors=255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    pal_raw = q_img.getpalette() or []
    pal = [0] * 256
    for idx in range(min(255, len(pal_raw) // 3)):
        pal[idx + 1] = (0xFF << 24) | (pal_raw[idx * 3] << 16) | (pal_raw[idx * 3 + 1] << 8) | pal_raw[idx * 3 + 2]
    q_bytes = q_img.tobytes()
    px_out = bytearray(tw * th)
    for i in range(tw * th):
        if ra_b[i] != 0:
            px_out[i] = q_bytes[i] + 1
    return {
        "sym": sym,
        "w": tw,
        "h": th,
        "ax": int(round(tw * ax_frac)),
        "ay": int(round(th * ay_frac)),
        "pal": pal,
        "px": bytes(px_out),
        "al": bytes(ra_b),
        "img": rgba,
    }


def load_keyed(filename, is_people=False):
    if is_people:
        p = os.path.join(SPRITE_SRC_DIR, filename)
        im = Image.open(p).convert("RGBA")
        return im
    p = os.path.join(ARTIFACT_DIR, filename)
    im = Image.open(p)
    return chroma_key_magenta(im)


def main():
    os.makedirs(OUT_PNG_DIR, exist_ok=True)
    sprites = []

    print("1/3 Building 10 Hero Landmarks at 2x HD...")
    for sym, fname, mw, mh, ax, ay in HERO_SPECS:
        rgba = premul_resize(load_keyed(fname), mw, mh)
        sprites.append(pack_rgba(sym, rgba, ax, ay))
        print(f"  {sym}: {rgba.width}x{rgba.height}")

    print("2/3 Building 19 Scenery Families x 8 HD Variants = 152 Sprites...")
    for fam, variants in SCENERY_FAMILIES:
        is_foliage = fam not in ("BENCH", "GOLF_CART", "FOUNTAIN", "FESTIVAL_TENT", "VALK_TOMBSTONE", "ROCK_GRANITE", "DESERT_ROCK")
        base_imgs = []
        for v_idx, (fname, mw, mh, ax, ay) in enumerate(variants):
            raw_keyed = load_keyed(fname)
            rgba = premul_resize(raw_keyed, mw, mh)
            base_imgs.append((rgba, mw, mh, ax, ay))
            sprites.append(pack_rgba(f"SIM_SPR_{fam}_{v_idx}", rgba, ax, ay))
        # Generate 4 extra botanical/seasonal/mirrored/scaled variants (4..7) from the 4 masters
        for e_idx in range(4):
            hue_d, sat_m, bri_m, scl_m, mir = VARIANT_GRADES[e_idx]
            src_rgba, mw, mh, ax, ay = base_imgs[e_idx]
            graded = apply_grade(src_rgba, hue_d, sat_m, bri_m, mir, is_foliage=is_foliage)
            graded = premul_resize(graded, int(round(mw * scl_m)), int(round(mh * scl_m)))
            sprites.append(pack_rgba(f"SIM_SPR_{fam}_{4 + e_idx}", graded, ax, ay))
        print(f"  {fam}: 8 HD variants ready")

    print("3/3 Building 32 Realistic 2x-HD People Sprites...")
    for sym, fname, mw, mh, ax, ay in PEOPLE_SPECS:
        rgba = premul_resize(load_keyed(fname, is_people=True), mw, mh)
        sprites.append(pack_rgba(sym, rgba, ax, ay))

    # Write compact binary DSPK v2 pack
    print(f"Writing {OUT_PAK} ({len(sprites)} HD sprites)...")
    with open(OUT_PAK, "wb") as f:
        f.write(b"DSPK")
        f.write(struct.pack("<II", 2, len(sprites)))
        for sp in sprites:
            f.write(struct.pack("<iiii", sp["w"], sp["h"], sp["ax"], sp["ay"]))
            f.write(struct.pack("<256I", *sp["pal"]))
            f.write(sp["px"])
            f.write(sp["al"])

    pak_mb = os.path.getsize(OUT_PAK) / (1024.0 * 1024.0)
    print(f"Saved {OUT_PAK} ({pak_mb:.2f} MB across {len(sprites)} sprites)")

    # Write src/sim_sprites.h
    with open(OUT_HEADER, "w", encoding="utf-8", newline="\n") as f:
        f.write("#ifndef SIM_SPRITES_H\n#define SIM_SPRITES_H\n\n")
        f.write("#include <stdint.h>\n#include <stdbool.h>\n\n")
        f.write("#define SIM_SPR_VARIANTS 8\n\n")
        f.write("typedef enum {\n")
        for i, sp in enumerate(sprites):
            f.write(f"    {sp['sym']} = {i},\n")
        f.write(f"    SIM_SPR_COUNT = {len(sprites)}\n")
        f.write("} SimSpriteId;\n\n")
        for fam, _ in SCENERY_FAMILIES:
            f.write(f"#define SIM_SPR_{fam} SIM_SPR_{fam}_0\n")
        f.write("""
typedef struct {
    int32_t w;
    int32_t h;
    int32_t anchor_x;
    int32_t anchor_y;
    const uint32_t *palette;
    const uint8_t *pixels;
    const uint8_t *alphas;
} SimSprite;

bool sim_sprites_load(void);
void sim_sprites_free(void);
const SimSprite *sim_get_sprite(SimSpriteId id);

#endif /* SIM_SPRITES_H */
""")

    # Write lightweight runtime loader src/sim_sprites.c (replaces giant C array blob!)
    with open(OUT_SOURCE, "w", encoding="utf-8", newline="\n") as f:
        f.write('''#include "sim_sprites.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(USE_WIN32_GDI) && !defined(GBA_BUILD)
#include <SDL2/SDL.h>
#endif

static SimSprite s_sprites[SIM_SPR_COUNT];
static uint32_t *s_pal_buf[SIM_SPR_COUNT];
static uint8_t  *s_px_buf[SIM_SPR_COUNT];
static uint8_t  *s_al_buf[SIM_SPR_COUNT];
static bool      s_loaded = false;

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
    FILE *fp = open_pak();
    if (!fp) {
        fprintf(stderr, "sim_sprites_load: sprites_hd.pak not found!\\n");
        return false;
    }
    char magic[4];
    uint32_t ver = 0, count = 0;
    if (fread(magic, 1, 4, fp) != 4 || memcmp(magic, "DSPK", 4) != 0 ||
        fread(&ver, 4, 1, fp) != 1 || fread(&count, 4, 1, fp) != 1 ||
        ver != 2 || count != SIM_SPR_COUNT) {
        fprintf(stderr, "sim_sprites_load: bad header ver=%u count=%u (expected %u)\\n", ver, count, (unsigned)SIM_SPR_COUNT);
        fclose(fp);
        return false;
    }
    for (uint32_t i = 0; i < count; ++i) {
        int32_t hdr[4];
        if (fread(hdr, 4, 4, fp) != 4) { fclose(fp); sim_sprites_free(); return false; }
        int32_t w = hdr[0], h = hdr[1], ax = hdr[2], ay = hdr[3];
        size_t n = (size_t)w * (size_t)h;
        s_pal_buf[i] = (uint32_t *)malloc(256 * sizeof(uint32_t));
        s_px_buf[i]  = (uint8_t *)malloc(n);
        s_al_buf[i]  = (uint8_t *)malloc(n);
        if (!s_pal_buf[i] || !s_px_buf[i] || !s_al_buf[i] ||
            fread(s_pal_buf[i], 4, 256, fp) != 256 ||
            fread(s_px_buf[i], 1, n, fp) != n ||
            fread(s_al_buf[i], 1, n, fp) != n) {
            fclose(fp);
            sim_sprites_free();
            return false;
        }
        s_sprites[i].w = w;
        s_sprites[i].h = h;
        s_sprites[i].anchor_x = ax;
        s_sprites[i].anchor_y = ay;
        s_sprites[i].palette = s_pal_buf[i];
        s_sprites[i].pixels  = s_px_buf[i];
        s_sprites[i].alphas  = s_al_buf[i];
    }
    fclose(fp);
    s_loaded = true;
    return true;
}

void sim_sprites_free(void) {
    for (int i = 0; i < SIM_SPR_COUNT; ++i) {
        free(s_pal_buf[i]); s_pal_buf[i] = NULL;
        free(s_px_buf[i]);  s_px_buf[i]  = NULL;
        free(s_al_buf[i]);  s_al_buf[i]  = NULL;
        memset(&s_sprites[i], 0, sizeof(SimSprite));
    }
    s_loaded = false;
}

const SimSprite *sim_get_sprite(SimSpriteId id) {
    if (!s_loaded) sim_sprites_load();
    if (id < 0 || id >= SIM_SPR_COUNT) return &s_sprites[0];
    return &s_sprites[id];
}
''')

    # Save visual preview sheet (Clubhouse, Castle, Burning Man, 8 Oaks, 8 Pines, Danny/Caddy/Rivals/BevCart/Ranger)
    sample_syms = [
        "SIM_SPR_CLUBHOUSE", "SIM_SPR_CASTLE", "SIM_SPR_BURNING_MAN", "SIM_SPR_CADDY_SHACK",
        "SIM_SPR_OAK_0", "SIM_SPR_OAK_1", "SIM_SPR_OAK_2", "SIM_SPR_OAK_3",
        "SIM_SPR_OAK_4", "SIM_SPR_OAK_5", "SIM_SPR_OAK_6", "SIM_SPR_OAK_7",
        "SIM_SPR_PINE_0", "SIM_SPR_PINE_1", "SIM_SPR_PINE_2", "SIM_SPR_PINE_3",
        "SIM_SPR_PINE_4", "SIM_SPR_PINE_5", "SIM_SPR_PINE_6", "SIM_SPR_PINE_7",
        "SIM_SPR_DANNY_0", "SIM_SPR_DANNY_1", "SIM_SPR_CADDY_0", "SIM_SPR_RIVAL_1",
        "SIM_SPR_RIVAL_2", "SIM_SPR_CARL_1", "SIM_SPR_BEV_CART", "SIM_SPR_RANGER",
    ]
    by_sym = {sp["sym"]: sp for sp in sprites}
    cw, ch = 220, 210
    cols = 4
    rows = (len(sample_syms) + cols - 1) // cols
    sheet = Image.new("RGBA", (cw * cols, (ch + 24) * rows), (46, 118, 56, 255))
    dr = ImageDraw.Draw(sheet)
    for i, sym in enumerate(sample_syms):
        sp = by_sym[sym]
        r_i, c_i = divmod(i, cols)
        x0, y0 = c_i * cw, r_i * (ch + 24)
        dr.rectangle([x0, y0, x0 + cw, y0 + ch], fill=(56, 132, 66) if ((r_i + c_i) % 2 == 0) else (44, 102, 138))
        dr.rectangle([x0, y0 + ch, x0 + cw, y0 + ch + 24], fill=(18, 24, 34))
        im = sp["img"]
        fit = min((cw - 12) / float(im.width), (ch - 12) / float(im.height), 1.0)
        pim = im if fit >= 0.99 else im.resize((int(im.width * fit), int(im.height * fit)), Image.Resampling.LANCZOS)
        sheet.paste(pim, (x0 + (cw - pim.width) // 2, y0 + (ch - pim.height) // 2), pim)
        dr.text((x0 + 8, y0 + ch + 6), f"{sym[8:]} {sp['w']}x{sp['h']}", fill=(242, 242, 242))
    sheet.save(OUT_PREVIEW)
    print(f"Saved preview: {OUT_PREVIEW}")


if __name__ == "__main__":
    main()
