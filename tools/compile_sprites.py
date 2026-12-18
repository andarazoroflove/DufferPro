import os
from collections import deque
from PIL import Image, ImageDraw

ARTIFACT_DIR = r"C:\Users\adam\.gemini\antigravity\brain\1c635384-03d5-4087-b256-c838f707f215"
SPRITE_SRC_DIR = r"c:\Users\adam\code\Duffer\assets\sprites_src"
OUT_PNG_DIR = r"c:\Users\adam\code\Duffer\assets\sprites"
OUT_HEADER = r"c:\Users\adam\code\Duffer\src\sim_sprites.h"
OUT_SOURCE = r"c:\Users\adam\code\Duffer\src\sim_sprites.c"

SPRITE_SPECS = [
    # 10 Hero Landmarks & Unique Structures
    ("SIM_SPR_CLUBHOUSE",   "clubhouse_bushwood_1797521844196.jpg",                "clubhouse_bushwood.png", 148, 140, 0.50, 0.86),
    ("SIM_SPR_SNACK_SHACK", "snack_shack_1797521843386.jpg",                       "snack_shack.png",        82,  76,  0.52, 0.82),
    ("SIM_SPR_LIGHTHOUSE",  "lighthouse_sprite_1797521851770.jpg",                 "lighthouse.png",         104, 118, 0.48, 0.82),
    ("SIM_SPR_TV_TOWER",    "tv_tower_1797521849352.jpg",                          "tv_tower.png",           72,  118, 0.50, 0.91),
    ("SIM_SPR_BRIDGE",      "bridge_wood_1797521863699.jpg",                       "bridge_wood.png",        78,  52,  0.50, 0.65),
    ("SIM_SPR_CASTLE",      "castle_nocturnal_1797521858678.jpg",                  "castle_nocturnal.png",   156, 146, 0.50, 0.86),
    ("SIM_SPR_BURNING_MAN", "burning_man_effigy_sprite_hex_1797613387182.jpg",     "burning_man.png",        136, 154, 0.50, 0.88),
    ("SIM_SPR_CADDY_SHACK", "caddy_shack_iso_1797613340428.jpg",                   "caddy_shack.png",        104, 94,  0.50, 0.84),
    ("SIM_SPR_GUMBALL_UP",  "gumball_machine_isometric_sprite_1797613344119.jpg",  "gumball_up.png",         24,  34,  0.50, 0.92),
    ("SIM_SPR_GUMBALL_DOWN","knocked_over_gumball_machine_sprite_1797613339020.jpg","gumball_down.png",      34,  24,  0.50, 0.85),

    # 19 Repeatable Scenery / Prop Families x 4 Distinct Variants (0..3) = 76 Sprites
    # Bushwood Evergreens
    ("SIM_SPR_PINE_0",      "tree_pine_iso_1797521878467.jpg",                     "tree_pine.png",          60,  86,  0.50, 0.94),
    ("SIM_SPR_PINE_1",      "douglas_fir_sprite_iso_1797621496987.jpg",            "tree_pine_1.png",        62,  88,  0.50, 0.94),
    ("SIM_SPR_PINE_2",      "scotch_pine_twin_isometric_sprite_1797621518206.jpg", "tree_pine_2.png",        64,  86,  0.50, 0.94),
    ("SIM_SPR_PINE_3",      "simgolf_coastal_pine_sprite_1797621529574.jpg",       "tree_pine_3.png",        62,  88,  0.50, 0.94),

    # Bushwood Hardwoods
    ("SIM_SPR_OAK_0",       "tree_oak_1797521860364.jpg",                          "tree_oak.png",           74,  78,  0.50, 0.92),
    ("SIM_SPR_OAK_1",       "simgolf_sugar_maple_sprite_1797621475988.jpg",        "tree_oak_1.png",         74,  80,  0.50, 0.92),
    ("SIM_SPR_OAK_2",       "weeping_willow_sprite_1797621530577.jpg",             "tree_oak_2.png",         76,  80,  0.50, 0.92),
    ("SIM_SPR_OAK_3",       "paper_birch_cluster_sprite_1797621487845.jpg",        "tree_oak_3.png",         72,  82,  0.50, 0.92),

    # Flowering Specimen Trees
    ("SIM_SPR_FLOWERING_0", "tree_flowering_1797521860664.jpg",                    "tree_flowering.png",     68,  74,  0.50, 0.92),
    ("SIM_SPR_FLOWERING_1", "southern_white_magnolia_sprite_1797621494259.jpg",    "tree_flowering_1.png",   70,  76,  0.50, 0.92),
    ("SIM_SPR_FLOWERING_2", "laburnum_tree_sprite_iso_1797621562322.jpg",          "tree_flowering_2.png",   70,  76,  0.50, 0.92),
    ("SIM_SPR_FLOWERING_3", "simgolf_redbud_crabapple_sprite_v2_1797621505267.jpg","tree_flowering_3.png",   70,  76,  0.50, 0.92),

    # Lush Bushes
    ("SIM_SPR_BUSH_LUSH_0", "azalea_shrub_cluster_sprite_1797613454708.jpg",       "bush_lush.png",          40,  30,  0.50, 0.85),
    ("SIM_SPR_BUSH_LUSH_1", "simgolf_boxwood_topiary_sprite_1797621529348.jpg",    "bush_lush_1.png",        42,  32,  0.50, 0.85),
    ("SIM_SPR_BUSH_LUSH_2", "hydrangea_shrub_sprite_v2_1797621572121.jpg",         "bush_lush_2.png",        42,  32,  0.50, 0.85),
    ("SIM_SPR_BUSH_LUSH_3", "simgolf_fern_holly_thicket_1797621491009.jpg",        "bush_lush_3.png",        42,  32,  0.50, 0.85),

    # Granite / Woodland Rocks
    ("SIM_SPR_ROCK_GRANITE_0","mossy_granite_boulder_cluster_1797613348057.jpg",   "rock_granite.png",       48,  38,  0.50, 0.82),
    ("SIM_SPR_ROCK_GRANITE_1","simgolf_granite_rock_outcrop_1797621545329.jpg",    "rock_granite_1.png",     50,  40,  0.50, 0.82),
    ("SIM_SPR_ROCK_GRANITE_2","mossy_creek_cobblestones_simgolf_v2_1797621571202.jpg","rock_granite_2.png",  48,  36,  0.50, 0.82),
    ("SIM_SPR_ROCK_GRANITE_3","alpine_boulder_fern_sprite_1797621491975.jpg",      "rock_granite_3.png",     50,  40,  0.50, 0.82),

    # Ornamental Flower Beds
    ("SIM_SPR_FLOWERS_0",   "simgolf_wildflower_garden_bed_1797613342716.jpg",     "flowers_bed.png",        46,  30,  0.50, 0.82),
    ("SIM_SPR_FLOWERS_1",   "tulip_garden_bed_sprite_1797621548104.jpg",           "flowers_bed_1.png",      46,  30,  0.50, 0.82),
    ("SIM_SPR_FLOWERS_2",   "simgolf_lavender_marigold_sprite_1797621567759.jpg",  "flowers_bed_2.png",      46,  30,  0.50, 0.82),
    ("SIM_SPR_FLOWERS_3",   "simgolf_wildflower_clump_v2_1797621593337.jpg",       "flowers_bed_3.png",      46,  32,  0.50, 0.82),

    # Park Benches
    ("SIM_SPR_BENCH_0",     "park_bench_sprite_1797613451678.jpg",                 "park_bench.png",         42,  32,  0.50, 0.82),
    ("SIM_SPR_BENCH_1",     "simgolf_stone_bench_se_1797621568410.jpg",            "park_bench_1.png",       44,  34,  0.50, 0.82),
    ("SIM_SPR_BENCH_2",     "simgolf_bench_sprite_1797621573001.jpg",              "park_bench_2.png",       44,  34,  0.50, 0.82),
    ("SIM_SPR_BENCH_3",     "park_bench_sprite_sw_1797621633792.jpg",              "park_bench_3.png",       44,  34,  0.50, 0.82),

    # Luxury Golf Carts
    ("SIM_SPR_GOLF_CART_0", "golf_cart_sprite_3d_1797613361071.jpg",               "golf_cart.png",          58,  48,  0.50, 0.82),
    ("SIM_SPR_GOLF_CART_1", "golf_cart_sprite_sw_1797621636265.jpg",               "golf_cart_1.png",        58,  48,  0.50, 0.82),
    ("SIM_SPR_GOLF_CART_2", "vip_golf_cart_se_sprite_1797621635236.jpg",           "golf_cart_2.png",        60,  50,  0.50, 0.82),
    ("SIM_SPR_GOLF_CART_3", "desert_resort_golf_cart_sprite_1797621632434.jpg",    "golf_cart_3.png",        60,  50,  0.50, 0.82),

    # Fountains
    ("SIM_SPR_FOUNTAIN_0",  "simgolf_fountain_basin_1797613341588.jpg",            "fountain.png",           72,  54,  0.50, 0.78),
    ("SIM_SPR_FOUNTAIN_1",  "simgolf_lion_fountain_sprite_1797621635168.jpg",      "fountain_1.png",         74,  58,  0.50, 0.80),
    ("SIM_SPR_FOUNTAIN_2",  "simgolf_boulder_waterfall_pond_sprite_1797621671209.jpg","fountain_2.png",      76,  60,  0.50, 0.80),
    ("SIM_SPR_FOUNTAIN_3",  "simgolf_victorian_fountain_sprite_1797621671787.jpg", "fountain_3.png",         74,  66,  0.50, 0.82),

    # La Playa Desert Cacti
    ("SIM_SPR_CACTUS_0",    "cactus_saguaro_1797521861883.jpg",                    "cactus_saguaro.png",     48,  72,  0.50, 0.95),
    ("SIM_SPR_CACTUS_1",    "saguaro_cactus_sprite_1797621674360.jpg",             "cactus_1.png",           52,  76,  0.50, 0.95),
    ("SIM_SPR_CACTUS_2",    "simgolf_cactus_cluster_1797621680190.jpg",            "cactus_2.png",           50,  56,  0.50, 0.90),
    ("SIM_SPR_CACTUS_3",    "organ_pipe_ocotillo_sprite_1797621675240.jpg",        "cactus_3.png",           54,  74,  0.50, 0.94),

    # Desert / Oasis Fan Palms
    ("SIM_SPR_DESERT_PALM_0","desert_fan_palm_sprite_iso_1797613355025.jpg",       "desert_palm.png",        74,  94,  0.50, 0.94),
    ("SIM_SPR_DESERT_PALM_1","oasis_palm_trees_sprite_1797621726538.jpg",          "desert_palm_1.png",      78,  96,  0.50, 0.94),
    ("SIM_SPR_DESERT_PALM_2","date_palm_simgolf_sprite_1797621734519.jpg",         "desert_palm_2.png",      74,  94,  0.50, 0.94),
    ("SIM_SPR_DESERT_PALM_3","simgolf_mexican_fan_palm_cluster_1797621738417.jpg", "desert_palm_3.png",      78,  96,  0.50, 0.94),

    # Mojave Joshua Trees
    ("SIM_SPR_JOSHUA_TREE_0","joshua_tree_isometric_sprite_v2_1797613458844.jpg",  "joshua_tree.png",        62,  82,  0.50, 0.94),
    ("SIM_SPR_JOSHUA_TREE_1","simgolf_joshua_tree_sprite_1797621729385.jpg",       "joshua_tree_1.png",      66,  84,  0.50, 0.94),
    ("SIM_SPR_JOSHUA_TREE_2","simgolf_yucca_joshua_trees_1797621729334.jpg",       "joshua_tree_2.png",      64,  82,  0.50, 0.94),
    ("SIM_SPR_JOSHUA_TREE_3","joshua_tree_simgolf_sprite_1797621736656.jpg",       "joshua_tree_3.png",      66,  86,  0.50, 0.94),

    # Desert Sandstone Boulders
    ("SIM_SPR_DESERT_ROCK_0","desert_sandstone_boulder_sprite_1797613442368.jpg",  "desert_rock.png",        54,  44,  0.50, 0.82),
    ("SIM_SPR_DESERT_ROCK_1","red_sandstone_arch_sprite_1797621749724.jpg",        "desert_rock_1.png",      58,  48,  0.50, 0.84),
    ("SIM_SPR_DESERT_ROCK_2","desert_sandstone_cluster_1797621783833.jpg",         "desert_rock_2.png",      56,  44,  0.50, 0.82),
    ("SIM_SPR_DESERT_ROCK_3","desert_mesa_boulder_sprite_1797621739303.jpg",       "desert_rock_3.png",      56,  46,  0.50, 0.82),

    # Desert Scrub / Agave / Yucca
    ("SIM_SPR_DESERT_BUSH_0","desert_agave_sagebrush_sprite_1797613463487.jpg",    "desert_bush.png",        42,  32,  0.50, 0.85),
    ("SIM_SPR_DESERT_BUSH_1","desert_shrub_sprite_1797621750246.jpg",              "desert_bush_1.png",      44,  34,  0.50, 0.85),
    ("SIM_SPR_DESERT_BUSH_2","banana_yucca_sprite_1797621790483.jpg",              "desert_bush_2.png",      44,  36,  0.50, 0.86),
    ("SIM_SPR_DESERT_BUSH_3","desert_sagebrush_bunchgrass_sprite_1797621784033.jpg","desert_bush_3.png",     44,  34,  0.50, 0.85),

    # Burning Man Festival Tents / Canopies
    ("SIM_SPR_FESTIVAL_TENT_0","burning_man_dj_dome_sprite_1797613340775.jpg",     "festival_tent.png",      102, 86,  0.50, 0.84),
    ("SIM_SPR_FESTIVAL_TENT_1","desert_festival_stage_canopy_sprite_v2_1797621810551.jpg","festival_tent_1.png",104,88,0.50,0.84),
    ("SIM_SPR_FESTIVAL_TENT_2","bedouin_lounge_tent_sprite_1797621786871.jpg",     "festival_tent_2.png",    102, 86,  0.50, 0.84),
    ("SIM_SPR_FESTIVAL_TENT_3","simgolf_festival_pavilion_sprite_1797621833567.jpg","festival_tent_3.png",   104, 88,  0.50, 0.84),

    # Valkenvania Haunted Dead Trees
    ("SIM_SPR_VALK_DEAD_TREE_0","spooky_gnarled_dead_oak_simgolf_v3_1797613487593.jpg","valk_dead_tree.png", 72,  88,  0.50, 0.93),
    ("SIM_SPR_VALK_DEAD_TREE_1","simgolf_dead_elm_tree_sprite_v2_1797621854117.jpg","valk_dead_tree_1.png",  74,  90,  0.50, 0.93),
    ("SIM_SPR_VALK_DEAD_TREE_2","simgolf_dead_swamp_tree_sprite_1797621833365.jpg","valk_dead_tree_2.png",   74,  90,  0.50, 0.93),
    ("SIM_SPR_VALK_DEAD_TREE_3","dead_willow_birch_crows_sprite_1797621831776.jpg","valk_dead_tree_3.png",   74,  90,  0.50, 0.93),

    # Valkenvania Haunted Autumn Foliage
    ("SIM_SPR_VALK_AUTUMN_0","haunted_autumn_maple_tree_v3_1797613497792.jpg",     "valk_autumn_tree.png",   76,  86,  0.50, 0.92),
    ("SIM_SPR_VALK_AUTUMN_1","haunted_autumn_oak_isometric_sprite_1797621930006.jpg","valk_autumn_1.png",    76,  86,  0.50, 0.92),
    ("SIM_SPR_VALK_AUTUMN_2","haunted_birch_cluster_sprite_v2_1797621930030.jpg",  "valk_autumn_2.png",      74,  86,  0.50, 0.92),
    ("SIM_SPR_VALK_AUTUMN_3","aspen_tree_cluster_sprite_1797621902891.jpg",        "valk_autumn_3.png",      74,  88,  0.50, 0.92),

    # Valkenvania Cemetery Tombstones & Crypts
    ("SIM_SPR_VALK_TOMBSTONE_0","valkenvania_graveyard_cluster_sprite_1797613453494.jpg","valk_tombstone.png",52,  46,  0.50, 0.84),
    ("SIM_SPR_VALK_TOMBSTONE_1","gothic_angel_statue_sprite_1797621903115.jpg",    "valk_tombstone_1.png",   52,  56,  0.50, 0.86),
    ("SIM_SPR_VALK_TOMBSTONE_2","simgolf_gothic_crypt_sprite_v2_1797621940685.jpg","valk_tombstone_2.png",   58,  52,  0.50, 0.84),
    ("SIM_SPR_VALK_TOMBSTONE_3","simgolf_celtic_cross_lantern_sprite_1797621968375.jpg","valk_tombstone_3.png",52, 52,  0.50, 0.85),

    # Valkenvania Thorn Brambles & Haunted Undergrowth
    ("SIM_SPR_VALK_BUSH_0", "valkenvania_thorn_bramble_bush_iso_1797613365344.jpg","valk_bush.png",          42,  32,  0.50, 0.85),
    ("SIM_SPR_VALK_BUSH_1", "thorny_ivy_mushroom_bush_sprite_1797621968756.jpg",   "valk_bush_1.png",        42,  34,  0.50, 0.85),
    ("SIM_SPR_VALK_BUSH_2", "simgolf_spooky_pumpkin_patch_1797621969891.jpg",      "valk_bush_2.png",        44,  34,  0.50, 0.84),
    ("SIM_SPR_VALK_BUSH_3", "briar_thicket_sprite_1797621969838.jpg",              "valk_bush_3.png",        42,  34,  0.50, 0.85),

    # 32 Realistic SimGolf 2.5D People Sprites (4x Variants Per Character Type)
    ("SIM_SPR_DANNY_0",         "danny_0.png",      "danny_0.png",         40, 48, 0.50, 0.94),
    ("SIM_SPR_DANNY_1",         "danny_1.png",      "danny_1.png",         42, 48, 0.50, 0.94),
    ("SIM_SPR_DANNY_2",         "danny_2.png",      "danny_2.png",         42, 48, 0.50, 0.94),
    ("SIM_SPR_DANNY_3",         "danny_3.png",      "danny_3.png",         40, 48, 0.50, 0.94),

    ("SIM_SPR_CADDY_0",         "caddy_0.png",      "caddy_0.png",         42, 48, 0.50, 0.94),
    ("SIM_SPR_CADDY_1",         "caddy_1.png",      "caddy_1.png",         42, 48, 0.50, 0.94),
    ("SIM_SPR_CADDY_2",         "caddy_2.png",      "caddy_2.png",         42, 48, 0.50, 0.94),
    ("SIM_SPR_CADDY_3",         "caddy_3.png",      "caddy_3.png",         42, 48, 0.50, 0.94),

    ("SIM_SPR_RIVAL_0",         "rival_0.png",      "rival_0.png",         40, 48, 0.50, 0.94),
    ("SIM_SPR_RIVAL_1",         "rival_1.png",      "rival_1.png",         40, 48, 0.50, 0.94),
    ("SIM_SPR_RIVAL_2",         "rival_2.png",      "rival_2.png",         42, 48, 0.50, 0.94),
    ("SIM_SPR_RIVAL_3",         "rival_3.png",      "rival_3.png",         40, 48, 0.50, 0.94),

    ("SIM_SPR_SPEC_0",          "spec_0.png",       "spec_0.png",          38, 46, 0.50, 0.94),
    ("SIM_SPR_SPEC_1",          "spec_1.png",       "spec_1.png",          38, 46, 0.50, 0.94),
    ("SIM_SPR_SPEC_2",          "spec_2.png",       "spec_2.png",          38, 46, 0.50, 0.94),
    ("SIM_SPR_SPEC_3",          "spec_3.png",       "spec_3.png",          38, 46, 0.50, 0.94),

    ("SIM_SPR_SHACK_KID_0",     "shack_kid_0.png",  "shack_kid_0.png",     38, 46, 0.50, 0.94),
    ("SIM_SPR_SHACK_KID_1",     "shack_kid_1.png",  "shack_kid_1.png",     40, 46, 0.50, 0.94),
    ("SIM_SPR_SHACK_KID_2",     "shack_kid_2.png",  "shack_kid_2.png",     38, 46, 0.50, 0.94),
    ("SIM_SPR_SHACK_KID_3",     "shack_kid_3.png",  "shack_kid_3.png",     40, 46, 0.50, 0.94),

    ("SIM_SPR_FESTIVAL_GOER_0", "festival_0.png",   "festival_0.png",      40, 48, 0.50, 0.94),
    ("SIM_SPR_FESTIVAL_GOER_1", "festival_1.png",   "festival_1.png",      40, 48, 0.50, 0.94),
    ("SIM_SPR_FESTIVAL_GOER_2", "festival_2.png",   "festival_2.png",      40, 48, 0.50, 0.94),
    ("SIM_SPR_FESTIVAL_GOER_3", "festival_3.png",   "festival_3.png",      40, 48, 0.50, 0.94),

    ("SIM_SPR_CARL_0",          "carl_0.png",       "carl_0.png",          40, 48, 0.50, 0.94),
    ("SIM_SPR_CARL_1",          "carl_1.png",       "carl_1.png",          42, 48, 0.50, 0.94),
    ("SIM_SPR_CARL_2",          "carl_2.png",       "carl_2.png",          42, 48, 0.50, 0.94),
    ("SIM_SPR_CARL_3",          "carl_3.png",       "carl_3.png",          42, 48, 0.50, 0.94),

    ("SIM_SPR_BEV_CART",        "bev_cart.png",     "bev_cart.png",        64, 54, 0.50, 0.84),
    ("SIM_SPR_RANGER",          "ranger.png",       "ranger.png",          64, 54, 0.50, 0.84),
    ("SIM_SPR_ASH",             "ash.png",          "ash.png",             42, 48, 0.50, 0.94),
    ("SIM_SPR_ZOMBIE",          "zombie.png",       "zombie.png",          40, 46, 0.50, 0.94),
]

BASE_ALIASES = [
    ("SIM_SPR_PINE", "SIM_SPR_PINE_0"),
    ("SIM_SPR_OAK", "SIM_SPR_OAK_0"),
    ("SIM_SPR_FLOWERING", "SIM_SPR_FLOWERING_0"),
    ("SIM_SPR_BUSH_LUSH", "SIM_SPR_BUSH_LUSH_0"),
    ("SIM_SPR_ROCK_GRANITE", "SIM_SPR_ROCK_GRANITE_0"),
    ("SIM_SPR_FLOWERS", "SIM_SPR_FLOWERS_0"),
    ("SIM_SPR_BENCH", "SIM_SPR_BENCH_0"),
    ("SIM_SPR_GOLF_CART", "SIM_SPR_GOLF_CART_0"),
    ("SIM_SPR_FOUNTAIN", "SIM_SPR_FOUNTAIN_0"),
    ("SIM_SPR_CACTUS", "SIM_SPR_CACTUS_0"),
    ("SIM_SPR_DESERT_PALM", "SIM_SPR_DESERT_PALM_0"),
    ("SIM_SPR_JOSHUA_TREE", "SIM_SPR_JOSHUA_TREE_0"),
    ("SIM_SPR_DESERT_ROCK", "SIM_SPR_DESERT_ROCK_0"),
    ("SIM_SPR_DESERT_BUSH", "SIM_SPR_DESERT_BUSH_0"),
    ("SIM_SPR_FESTIVAL_TENT", "SIM_SPR_FESTIVAL_TENT_0"),
    ("SIM_SPR_VALK_DEAD_TREE", "SIM_SPR_VALK_DEAD_TREE_0"),
    ("SIM_SPR_VALK_AUTUMN", "SIM_SPR_VALK_AUTUMN_0"),
    ("SIM_SPR_VALK_TOMBSTONE", "SIM_SPR_VALK_TOMBSTONE_0"),
    ("SIM_SPR_VALK_BUSH", "SIM_SPR_VALK_BUSH_0"),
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
    src_local = os.path.join(SPRITE_SRC_DIR, src_name)
    dst_path = os.path.join(OUT_PNG_DIR, dst_name)
    if os.path.exists(src_local):
        src_path = src_local
    elif os.path.exists(dst_path):
        # Fast reuse of already keyed & resized scenery PNGs
        final_rgba = Image.open(dst_path).convert("RGBA")
        tw, th = final_rgba.size
        ra_b = bytearray(final_rgba.split()[3].tobytes())
        opaque_rgb = final_rgba.convert("RGB")
        q_img = opaque_rgb.quantize(colors=255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        pal_raw = q_img.getpalette() or []
        palette_argb = [0x00000000] * 256
        for idx in range(min(255, len(pal_raw) // 3)):
            pr, pg, pb = pal_raw[idx * 3], pal_raw[idx * 3 + 1], pal_raw[idx * 3 + 2]
            palette_argb[idx + 1] = (0xFF << 24) | (pr << 16) | (pg << 8) | pb
        q_bytes = q_img.tobytes()
        out_indices = bytearray(tw * th)
        for i in range(tw * th):
            if ra_b[i] != 0:
                out_indices[i] = q_bytes[i] + 1
        return {
            "sym": sym, "w": tw, "h": th,
            "anchor_x": int(round(tw * ax_frac)), "anchor_y": int(round(th * ay_frac)),
            "palette": palette_argb, "pixels": bytes(out_indices), "alphas": bytes(ra_b),
            "preview_img": final_rgba,
        }
    else:
        src_path = os.path.join(ARTIFACT_DIR, src_name)

    raw = Image.open(src_path)
    if raw.mode == "RGBA" and raw.getextrema()[3][0] < 250:
        keyed = raw
    else:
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
    cell_w, cell_h = 158, 155
    cols = 10
    rows = (len(sprites) + cols - 1) // cols
    sheet_w = cell_w * cols
    sheet_h = (cell_h + 22) * rows
    sheet = Image.new("RGBA", (sheet_w, sheet_h), (40, 128, 52, 255))
    draw = ImageDraw.Draw(sheet)

    for i, sp in enumerate(sprites):
        r_idx = i // cols
        c_idx = i % cols
        y0 = r_idx * (cell_h + 22)
        x0 = c_idx * cell_w
        bg_col = (40, 128, 52, 255) if (i % 2 == 0) else (38, 102, 148, 255)
        draw.rectangle([x0, y0, x0 + cell_w, y0 + cell_h], fill=bg_col)
        draw.rectangle([x0, y0 + cell_h, x0 + cell_w, y0 + cell_h + 22], fill=(20, 26, 36, 255))
        img = sp["preview_img"]
        ox = x0 + (cell_w - sp["w"]) // 2
        oy = y0 + (cell_h - sp["h"]) // 2
        sheet.paste(img, (ox, oy), img)
        draw.text((x0 + 6, y0 + cell_h + 5), f"{sp['sym'][8:]} {sp['w']}x{sp['h']}", fill=(240, 240, 240, 255))

    sheet_path = os.path.join(OUT_PNG_DIR, "preview_sheet_all.png")
    sheet.save(sheet_path)
    print(f"Saved preview sheet: {sheet_path}")

    # Dedicated 2x magnified People Sprites Preview Sheet (last 32 entries)
    people = [sp for sp in sprites if sp["sym"] != "SIM_SPR_CADDY_SHACK" and any(sp["sym"].startswith(p) for p in (
        "SIM_SPR_DANNY_", "SIM_SPR_CADDY_", "SIM_SPR_RIVAL_", "SIM_SPR_SPEC_",
        "SIM_SPR_SHACK_KID_", "SIM_SPR_FESTIVAL_GOER_", "SIM_SPR_CARL_",
        "SIM_SPR_BEV_CART", "SIM_SPR_RANGER", "SIM_SPR_ASH", "SIM_SPR_ZOMBIE"
    ))]
    if people:
        p_cell_w, p_cell_h = 152, 134
        p_cols = 4
        p_rows = (len(people) + p_cols - 1) // p_cols
        psheet = Image.new("RGBA", (p_cell_w * p_cols, (p_cell_h + 24) * p_rows), (52, 128, 62, 255))
        pdraw = ImageDraw.Draw(psheet)
        for i, sp in enumerate(people):
            r_idx = i // p_cols
            c_idx = i % p_cols
            x0 = c_idx * p_cell_w
            y0 = r_idx * (p_cell_h + 24)
            bg = (58, 136, 68, 255) if ((r_idx + c_idx) % 2 == 0) else (196, 178, 132, 255)
            pdraw.rectangle([x0, y0, x0 + p_cell_w, y0 + p_cell_h], fill=bg)
            pdraw.rectangle([x0, y0 + p_cell_h, x0 + p_cell_w, y0 + p_cell_h + 24], fill=(18, 24, 34, 255))
            up = sp["preview_img"].resize((sp["w"] * 2, sp["h"] * 2), Image.Resampling.NEAREST)
            ox = x0 + (p_cell_w - up.width) // 2
            oy = y0 + (p_cell_h - up.height) // 2
            psheet.paste(up, (ox, oy), up)
            pdraw.text((x0 + 6, y0 + p_cell_h + 6), f"{sp['sym'][8:]} {sp['w']}x{sp['h']}", fill=(245, 245, 245, 255))
        psheet_path = os.path.join(OUT_PNG_DIR, "preview_sheet_people.png")
        psheet.save(psheet_path)
        print(f"Saved people preview sheet: {psheet_path}")

    # Write lightweight C header src/sim_sprites.h + compiled arrays src/sim_sprites.c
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
        for alias, target in BASE_ALIASES:
            fp.write(f"#define {alias} {target}\n")
        fp.write("\ntypedef struct {\n")
        fp.write("    int32_t w;\n")
        fp.write("    int32_t h;\n")
        fp.write("    int32_t anchor_x;\n")
        fp.write("    int32_t anchor_y;\n")
        fp.write("    const uint32_t *palette;\n")
        fp.write("    const uint8_t *pixels;\n")
        fp.write("    const uint8_t *alphas;\n")
        fp.write("} SimSprite;\n\n")
        fp.write("const SimSprite *sim_get_sprite(SimSpriteId id);\n\n")
        fp.write("#endif /* SIM_SPRITES_H */\n")

    with open(OUT_SOURCE, "w", encoding="utf-8", newline="\n") as fp:
        fp.write('#include "sim_sprites.h"\n\n')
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
        fp.write("const SimSprite *sim_get_sprite(SimSpriteId id) {\n")
        fp.write("    if (id < 0 || id >= SIM_SPR_COUNT) return &g_sim_sprites[0];\n")
        fp.write("    return &g_sim_sprites[id];\n")
        fp.write("}\n")

    print(f"Generated {OUT_HEADER} + {OUT_SOURCE} ({total_bytes / 1024.0:.1f} KB data across {len(sprites)} sprites)")


if __name__ == "__main__":
    main()
