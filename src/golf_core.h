#ifndef GOLF_CORE_H
#define GOLF_CORE_H

#include <stdint.h>
#include <stdbool.h>
#include "fixed_math.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Version Identification
 * Versioning Protocol:
 * - Current Release: 1.00-noonan (SemVer: 1.0.0)
 * - Step Changes: Increment 0.0.xx for each step (0.7.5 -> 0.7.6 -> 0.7.7...)
 * - Rollover: When reaching x.x.99, increment middle step (e.g., 0.7.99 -> 0.8.0)
 * - Formal Releases: Published strictly on multiples of 5 (0.7.5, 0.7.10, 0.7.15...)
 */
#define DUFFER_VERSION      "1.00-noonan"
#define DUFFER_VERSION_NAME "1.00-noonan"
#define DUFFER_SEMVER       "1.0.0"

/* Canonical 4-Directional Sprite Views (Equal 4 views for EVERY sprite in Overview & 3D Ultra!) */
typedef enum {
    SPR_DIR_SE    = 0, /* Front-Right (+X grid / Down-Right isometric) */
    SPR_DIR_SW    = 1, /* Front-Left  (+Y grid / Down-Left isometric)  */
    SPR_DIR_NW    = 2, /* Back-Left   (-X grid / Up-Left isometric)    */
    SPR_DIR_NE    = 3, /* Back-Right  (-Y grid / Up-Right isometric)   */
    SPR_DIR_COUNT = 4
} SpriteDir4;

static inline SpriteDir4 golf_angle_to_dir4(uint8_t angle) {
    return (SpriteDir4)((((int)angle + 32) >> 6) & 3);
}
static inline uint8_t golf_tile_get_variant(uint8_t raw_var) {
    return raw_var & 31u;
}
static inline SpriteDir4 golf_tile_get_dir4(uint8_t raw_var) {
    return (SpriteDir4)((raw_var >> 5) & 3u);
}
static inline uint8_t golf_tile_pack_var_dir(uint8_t var32, uint8_t dir4) {
    return (uint8_t)((var32 & 31u) | ((dir4 & 3u) << 5));
}

/* Grid Dimensions (compact on bare-metal GBA, 96x96 giant resort on desktop/handheld) */
#if defined(GBA_BUILD)
#define MAX_GRID_W          32
#define MAX_GRID_H          64
#define MAX_HOLES           1
#define HEIGHT_STEP_PX      12
#else
#define MAX_GRID_W          96
#define MAX_GRID_H          96
#define MAX_HOLES           9
#define HEIGHT_STEP_PX      24     /* 2x doubled HD elevation step */
#endif
#define GRID_W              MAX_GRID_W
#define GRID_H              MAX_GRID_H
#define YARDS_PER_TILE      7      /* ~7 yards per tile */
#define MAX_ELEVATION_TIER  6      /* 0..6 discrete tiers */
#define CHUNK_SIZE          8
#define MAX_CHUNKS_X        ((MAX_GRID_W + CHUNK_SIZE - 1) / CHUNK_SIZE)
#define MAX_CHUNKS_Y        ((MAX_GRID_H + CHUNK_SIZE - 1) / CHUNK_SIZE)

/* Multi-Hole Course Routing Descriptor */
typedef struct {
    int32_t tee_gx, tee_gy;
    int32_t pin_gx, pin_gy;
    int32_t dogleg_gx, dogleg_gy;
    int32_t par;
    int32_t yards;
    int32_t strokes;
    bool completed;
    bool active;
} HoleInfo;

/* Elevation Tiers */
typedef enum {
    ELEV_WATER      = 0,
    ELEV_LOWLAND    = 1,
    ELEV_VALLEY     = 2,
    ELEV_RIDGE      = 3,
    ELEV_PLATEAU    = 4,
    ELEV_HILLTOP    = 5,
    ELEV_PEAK       = 6
} ElevationTier;

/* Surface Materials */
typedef enum {
    SURF_WATER    = 0,
    SURF_ROUGH    = 1,
    SURF_FAIRWAY  = 2,
    SURF_GREEN    = 3,
    SURF_SAND     = 4,
    SURF_TEE      = 5,
    SURF_CARTPATH = 6,
    SURF_BRIDGE   = 7,
    SURF_COUNT
} SurfaceType;

/* Natural Features / Buildings / Obstacles */
typedef enum {
    FEAT_NONE = 0,
    FEAT_PINE = 1,
    FEAT_OAK = 2,
    FEAT_PALM = 3,
    FEAT_FLOWERING = 4,
    FEAT_BUSH = 5,
    FEAT_FLOWERS = 6,
    FEAT_ROCK = 7,
    FEAT_BENCH = 8,
    FEAT_CART = 9,
    FEAT_CLUBHOUSE = 10,  /* Occupied by clubhouse */
    FEAT_SNACK_SHACK = 11,/* Halfway House / Snack Shack */
    FEAT_FOUNTAIN = 12,   /* Sparkling Water Fountain */
    FEAT_LIGHTHOUSE = 13, /* Harbor Lighthouse & Boathouse */
    FEAT_TV_TOWER = 14,   /* WCKS TV Broadcast Tower */
    FEAT_CADDY_SHACK = 15,/* Standalone Caddy Shack Building */
    FEAT_FESTIVAL_TENT = 16, /* Burning Man Festival Rave Dome */
    FEAT_JOSHUA_TREE = 17,/* La Playa Mojave Joshua Tree */
    FEAT_CACTUS = 18,     /* Explicit Desert Saguaro / Barrel Cactus */
    FEAT_DESERT_PALM = 19,/* Explicit Oasis / Date / Fan Palm */
    FEAT_DESERT_ROCK = 20,/* Explicit Desert Sandstone / Canyon Boulder */
    FEAT_DESERT_BUSH = 21,/* Explicit Desert Agave / Sagebrush / Creosote */
    FEAT_DEAD_TREE = 22,  /* Explicit Haunted Gnarled / Dead Tree */
    FEAT_AUTUMN_TREE = 23,/* Explicit Crimson / Amber Autumn Maple/Oak */
    FEAT_TOMBSTONE = 24,  /* Explicit Cemetery Tombstone / Crypt */
    FEAT_THORN_BUSH = 25, /* Explicit Thorn Bramble / Briar Bush */
    /* Authentic Sid Meier's SimGolf Resort Facilities & Landmarks */
    FEAT_PRO_SHOP = 26,
    FEAT_DRIVING_RANGE = 27,
    FEAT_RESORT_HOTEL = 28,
    FEAT_TENNIS_COURT = 29,
    FEAT_MARINA = 30,
    FEAT_POOL_CABANA = 31,
    FEAT_WINDMILL = 32,
    FEAT_GAZEBO = 33,
    FEAT_CHAMP_STATUE = 34,
    FEAT_CHAPEL = 35,
    FEAT_STONEHENGE = 36,
    FEAT_COVERED_BRIDGE = 37,
    FEAT_CLOCK_TOWER = 38,
    FEAT_HELIPAD = 39,
    FEAT_GRANDSTAND = 40,
    FEAT_WEEDS = 41,
    FEAT_BALL_WASHER = 42,
    FEAT_COUNT
} FeatureType;

/* Autotile Masks (4 cardinal diamond edges: NW, NE, SE, SW)
 * Bit 3: NW, Bit 2: NE, Bit 1: SE, Bit 0: SW */
#define MASK_NW (1 << 3)
#define MASK_NE (1 << 2)
#define MASK_SE (1 << 1)
#define MASK_SW (1 << 0)

/* Tile representation */
typedef struct {
    uint8_t elevation;      /* 0..MAX_ELEVATION_TIER */
    uint8_t surface;        /* SurfaceType */
    uint8_t feature;        /* FeatureType */
    uint8_t autotile_mask;  /* 0..15 edge transition mask */
    uint8_t variant;        /* Subtle aesthetic variation (0..3) */
} GolfTile;

/* Course Themes / Color Schemes */
typedef enum {
    THEME_BUSHWOOD = 0,     /* Classic country club greens & whites */
    THEME_LA_PLAYA,         /* Desert beige, cactus, tumbleweeds, expanded Burning Man festival */
    THEME_VALKENVANIA,      /* Haunted Transylvania/Valkenvania purples, gnarled dead trees & wolves */
    THEME_COUNT
} CourseTheme;

/* Game Modes */
typedef enum {
    MODE_SPLASH = 0,
    MODE_SETUP,
    MODE_PLAY,
    MODE_BUILD
} GameMode;

/* Build Category Tabs for SimGolf Resort & Course Architect */
typedef enum {
    BUILD_CAT_TERRAIN = 0,
    BUILD_CAT_COURSE,
    BUILD_CAT_SCENERY,
    BUILD_CAT_RESORT,
    BUILD_CAT_LANDMARKS,
    BUILD_CAT_COUNT
} BuildCategory;

/* Active Hole View Camera Mode (SimGolf Isometric Overview vs PGA 2K / Links 3D View) */
typedef enum {
    PLAY_CAM_OVERVIEW_ISO = 0,
    PLAY_CAM_LINKS_3D     = 1,
    PLAY_CAM_SCOUT_3D     = 2
} PlayCameraMode;

/* Build Tools */
typedef enum {
    /* Terrain Tab */
    TOOL_FAIRWAY = 0,
    TOOL_GREEN,
    TOOL_SAND,
    TOOL_ROUGH,
    TOOL_WATER,
    TOOL_CARTPATH,
    TOOL_RAISE,
    TOOL_LOWER,
    TOOL_BULLDOZE,
    
    /* Course Tab */
    TOOL_TEE,
    TOOL_PIN,
    TOOL_BRIDGE,
    TOOL_BENCH,
    TOOL_CART,
    
    /* Scenery & Buildings */
    TOOL_PINE,
    TOOL_OAK,
    TOOL_PALM,
    TOOL_FLOWERING,
    TOOL_BUSH,
    TOOL_FLOWERS,
    TOOL_ROCK,
    TOOL_FOUNTAIN,
    TOOL_SNACK_SHACK,
    TOOL_LIGHTHOUSE,
    TOOL_TV_TOWER,
    TOOL_CLUBHOUSE,
    TOOL_CADDY_SHACK,
    TOOL_FESTIVAL_TENT,
    TOOL_JOSHUA_TREE,
    TOOL_CACTUS,
    TOOL_DESERT_PALM,
    TOOL_DESERT_ROCK,
    TOOL_DESERT_BUSH,
    TOOL_DEAD_TREE,
    TOOL_AUTUMN_TREE,
    TOOL_TOMBSTONE,
    TOOL_THORN_BUSH,
    TOOL_LANDSCAPE_MIX,   /* Smart harmonious grove & garden brush */
    /* SimGolf Resort Facilities, Landmarks & Staff Tools */
    TOOL_PRO_SHOP,
    TOOL_DRIVING_RANGE,
    TOOL_RESORT_HOTEL,
    TOOL_TENNIS_COURT,
    TOOL_MARINA,
    TOOL_POOL_CABANA,
    TOOL_WINDMILL,
    TOOL_GAZEBO,
    TOOL_CHAMP_STATUE,
    TOOL_CHAPEL,
    TOOL_STONEHENGE,
    TOOL_COVERED_BRIDGE,
    TOOL_CLOCK_TOWER,
    TOOL_HELIPAD,
    TOOL_GRANDSTAND,
    TOOL_BALL_WASHER,
    TOOL_HIRE_GREENSKEEPER,
    TOOL_HIRE_MARSHAL,
    TOOL_HIRE_BEV_CART,
    TOOL_AUTO_NEXT_HOLE,
    
    TOOL_COUNT
} BuildTool;

/* Shot Shaping (SimGolf style) */
typedef enum {
    SHOT_NORMAL = 0,
    SHOT_HIGH_LOB,
    SHOT_LOW_PUNCH,
    SHOT_DRAW,
    SHOT_FADE,
    SHOT_SHAPE_COUNT
} ShotShape;

/* Golfer Attitude / Mood */
typedef enum {
    ATTITUDE_IN_THE_ZONE = 0,
    ATTITUDE_HAPPY,
    ATTITUDE_CALM,
    ATTITUDE_NERVOUS,
    ATTITUDE_STEAMING
} GolferAttitude;

/* Build Mode Sub-Phases */
typedef enum {
    EDIT_PHASE_CHOOSING = 0,
    EDIT_PHASE_PLACING
} EditPhase;

/* Golf Clubs (Descending order of power/distance) */
typedef enum {
    CLUB_DRV = 0,   /* Driver */
    CLUB_1W,        /* 1 Wood */
    CLUB_2W,        /* 2 Wood */
    CLUB_3W,        /* 3 Wood */
    CLUB_4I,        /* 4 Iron */
    CLUB_5I,        /* 5 Iron */
    CLUB_6I,        /* 6 Iron */
    CLUB_7I,        /* 7 Iron */
    CLUB_8I,        /* 8 Iron */
    CLUB_9I,        /* 9 Iron */
    CLUB_PW,        /* Pitching Wedge */
    CLUB_SW,        /* Sand Wedge */
    CLUB_LW,        /* Lob Wedge */
    CLUB_PT,        /* Putter */
    CLUB_COUNT
} ClubType;

typedef struct {
    const char *name;
    const char *short_name;
    int32_t nominal_yards;
    fixed launch_speed_h;     /* Horizontal speed in tiles/tick (fixed 16.16) */
    fixed launch_speed_v;     /* Vertical speed in pixels/tick (fixed 16.16) */
    fixed restitution;        /* Bounce damping factor (fixed 16.16) */
    fixed roll_friction;      /* Roll friction multiplier (fixed 16.16) */
    bool is_putter;
} ClubData;

/* Ball Flight Physics State */
typedef enum {
    BALL_IDLE = 0,
    BALL_IN_FLIGHT,
    BALL_BOUNCING,
    BALL_ROLLING,
    BALL_HOLED,
    BALL_WATER,
    BALL_OUT_OF_BOUNDS
} BallState;

typedef struct {
    fixed x, y, z;          /* Position: x,y in grid units (fixed); z in vertical px (fixed) */
    fixed vx, vy, vz;       /* Velocities per simulation tick */
    BallState state;
    fixed ground_z;         /* Ground height at current (x,y) */
    SurfaceType current_surf;
    int32_t air_ticks;
    int32_t bounce_count;
    fixed spin_rate;
} BallEntity;

/* 3-Click Swing Gauge */
typedef enum {
    SWING_STATE_READY = 0,
    SWING_STATE_POWER,       /* Moving up towards 100% */
    SWING_STATE_ACCURACY,    /* Moving down past sweetspot */
    SWING_STATE_RESOLVED     /* Shot triggered */
} SwingGaugeState;

typedef struct {
    SwingGaugeState state;
    fixed cursor_pos;       /* 0 to FIXED_ONE (0..100%) */
    fixed cursor_speed;     /* Speed per tick */
    fixed locked_power;     /* Locked power (0..FIXED_ONE) */
    fixed locked_accuracy;  /* Locked snap offset (-FIXED_ONE to +FIXED_ONE; 0 = sweetspot) */
    bool moving_up;
    int32_t sweetspot_center; /* Position in gauge (fixed) */
    int32_t sweetspot_width;  /* Snap tolerance (fixed) */
} SwingGauge;

/* Golfer Character State */
typedef enum {
    GOLFER_STATE_READY = 0, /* Standing beside ball ready to address & swing */
    GOLFER_STATE_SWINGING,  /* In swing motion */
    GOLFER_STATE_WATCHING,  /* Watching shot flight / roll */
    GOLFER_STATE_WALKING,   /* Walking to the ball */
    GOLFER_STATE_JUMPING,   /* Leaping up onto vertical column */
    GOLFER_STATE_DRINKING   /* Taking a refreshing drink from cart girl */
} GolferState;

typedef struct {
    fixed x, y;             /* Current position in grid coordinates (16.16 fixed) */
    fixed current_z;        /* Smoothed ground elevation (16.16 fixed) */
    fixed target_x, target_y;
    GolferState state;
    uint8_t facing_angle;   /* 0..255 */
    int32_t walk_anim_frame;/* 0..3 */
    int32_t walk_ticks;
    int32_t step_timer;
    int32_t jump_timer;     /* Ticks into jump arc */
    int32_t jump_duration;  /* Total ticks for jump */
    fixed jump_start_z;     /* Elevation at jump launch */
    int32_t drink_timer;    /* Ticks drinking beverage */
} GolferEntity;

/* Caddy Character Entity */
typedef enum {
    CADDY_STATE_READY = 0,
    CADDY_STATE_FOLLOWING,
    CADDY_STATE_CELEBRATING,
    CADDY_STATE_DISAPPOINTED
} CaddyState;

typedef struct {
    fixed x, y;
    fixed current_z;
    CaddyState state;
    uint8_t facing_angle;
    int32_t walk_anim_frame;
    int32_t anim_timer;
    int32_t mood_timer;
} CaddyEntity;

/* Spectator / Gallery Entity */
#define MAX_SPECTATORS 24

typedef enum {
    SPEC_STATE_IDLE = 0,
    SPEC_STATE_WATCHING,
    SPEC_STATE_CLAPPING,
    SPEC_STATE_CHEERING
} SpectatorState;

typedef struct {
    int32_t gx, gy;
    fixed current_z;
    SpectatorState state;
    uint8_t shirt_color_idx; /* 0..5 */
    uint8_t facing_angle;
    int32_t anim_frame;
    int32_t timer;
    bool active;
} SpectatorEntity;

/* Beverage Cart Entity */
typedef enum {
    BEV_STATE_DRIVING = 0,
    BEV_STATE_SERVICING,
    BEV_STATE_PAUSED,
    BEV_STATE_APPROACHING_PLAYER, /* Cart drives over to the player */
    BEV_STATE_DRINKING,           /* Player drinks cold beverage */
    BEV_STATE_BURPING             /* Player burps */
} BeverageCartState;

typedef struct {
    fixed x, y;             /* Continuous grid position (16.16 fixed) */
    fixed current_z;
    fixed target_x, target_y;
    BeverageCartState state;
    uint8_t facing_angle;
    fixed speed;
    int32_t whistle_timer;  /* Ticks until next cheerful whistle */
    int32_t speech_timer;   /* Speech bubble "COLD DRINKS!" */
    int32_t wait_timer;
    int32_t interaction_timer;
    int32_t interaction_cooldown; /* Cooldown until next drink service */
    bool active;
} BeverageCartEntity;

/* Gopher Entity & Hole Hazards (Caddyshack Style) */
#define MAX_GOPHER_HOLES 16

typedef enum {
    GOPHER_STATE_HIDDEN = 0,    /* Underground waiting for timer */
    GOPHER_STATE_POPPING_UP,   /* Rising from dirt mound (frames 0..1) */
    GOPHER_STATE_TAUNTING,     /* Dancing / laughing / head bopping (frames 2..3) */
    GOPHER_STATE_RETREATING    /* Ducking back down */
} GopherState;

typedef struct {
    int32_t gx, gy;            /* Tile coordinates of gopher hole */
    fixed current_z;           /* Ground elevation */
    bool active;
} GopherHole;

typedef struct {
    fixed x, y;                /* Continuous course position (16.16 fixed) */
    fixed current_z;
    int32_t gx, gy;            /* Current tile */
    GopherState state;
    uint8_t facing_angle;
    int32_t anim_frame;        /* Frame index: 0..3 */
    int32_t timer;             /* Ticks in current state */
    int32_t pop_cooldown;      /* Ticks until next random pop-up */
    bool visible;              /* True if gopher body is above ground */
    GopherHole holes[MAX_GOPHER_HOLES];
    int32_t hole_count;
} GopherEntity;

/* Carl Spackler Greenskeeper Entity (Caddyshack Nemesis) */
typedef enum {
    CARL_STATE_INACTIVE = 0,
    CARL_STATE_APPROACHING,     /* Sneaking toward gopher hole */
    CARL_STATE_DYNAMITE_PLANT,  /* Placing TNT plunger box & wire */
    CARL_STATE_DYNAMITE_PLUNGE, /* Pushing plunger handle down -> BOOM! */
    CARL_STATE_HOSE_SPRAY,      /* Blasting water hose into burrow -> FLOOD! */
    CARL_STATE_CELEBRATING,     /* Taunting/admiring damage ("Cinderella story!") */
    CARL_STATE_LEAVING          /* Walking off */
} CarlState;

typedef enum {
    CARL_ATTACK_DYNAMITE = 0,
    CARL_ATTACK_HOSE
} CarlAttackType;

typedef struct {
    fixed x, y;                 /* Continuous course position (16.16 fixed) */
    fixed current_z;
    fixed start_x, start_y;     /* Entry and exit position */
    fixed plunger_x, plunger_y; /* Plunger detonator box position */
    int32_t target_gx, target_gy;/* Target gopher hole */
    CarlState state;
    CarlAttackType attack_type;
    uint8_t facing_angle;
    int32_t timer;              /* Ticks in current phase */
    int32_t anim_frame;         /* Animation frame */
    bool active;
    bool triggered_effect;      /* True once crater or flood has occurred */
} CarlEntity;

/* Audio Events Triggered by Physics & Actions */
typedef enum {
    AUDIO_EVT_NONE = 0,
    AUDIO_EVT_SWING_DRIVER = 1,
    AUDIO_EVT_SWING_IRON = 2,
    AUDIO_EVT_SWING_WEDGE = 3,
    AUDIO_EVT_SWING_PUTTER = 4,
    AUDIO_EVT_BALL_BOUNCE = 5,
    AUDIO_EVT_TREE_HIT = 6,
    AUDIO_EVT_ROCK_HIT = 7,
    AUDIO_EVT_WATER_SPLASH = 8,
    AUDIO_EVT_FOOTSTEP_GRASS = 9,
    AUDIO_EVT_FOOTSTEP_SAND = 10,
    AUDIO_EVT_FOOTSTEP_ROUGH = 11,
    AUDIO_EVT_FOOTSTEP_WOOD = 12,
    AUDIO_EVT_CUP_SINK = 13,
    AUDIO_EVT_SWEETSPOT = 14,
    AUDIO_EVT_APPLAUSE_GOLF = 15,
    AUDIO_EVT_CROWD_CHEER = 16,
    AUDIO_EVT_CROWD_OOH = 17,
    AUDIO_EVT_BUILD_PLACE = 18,
    AUDIO_EVT_TERRAIN_SCULPT = 19,
    AUDIO_EVT_BEV_WHISTLE = 20,
    AUDIO_EVT_GOPHER_CHUCKLE = 21,
    AUDIO_EVT_GOPHER_GULP = 22,
    AUDIO_EVT_CARL_EXPLOSION = 23,
    AUDIO_EVT_CARL_HOSE = 24,
    AUDIO_EVT_SIREN = 25,
    AUDIO_EVT_SHOTGUN = 26,
    AUDIO_EVT_CHAINSAW = 27,
    AUDIO_EVT_ZOMBIE = 28,
    AUDIO_EVT_SEAMONSTER = 29,
    AUDIO_EVT_BURP = 30,
    AUDIO_EVT_GOLFER_JUMP = 31,
    AUDIO_EVT_SAND_SPLASH = 32,
    AUDIO_EVT_UI_CLICK = 33,
    AUDIO_EVT_CASH_REGISTER = 34,
    AUDIO_EVT_SAD_TROMBONE = 35,
    AUDIO_EVT_BIRDIE_FANFARE = 36,
    AUDIO_EVT_MOOD_HAPPY = 37,
    AUDIO_EVT_MOOD_GRUMBLE = 38,
    AUDIO_EVT_FIZZ_POUR = 39,
    AUDIO_EVT_FIST_FIGHT = 40,
    AUDIO_EVT_GUMBALL_CRASH = 41,
    AUDIO_EVT_DOG_BARK = 42,
    AUDIO_EVT_WEREWOLF_HOWL = 43
} GolfAudioEvent;

/* Stand-alone Caddy Shack Kids (milling around, fighting, knocking over gumball machine) */
#define MAX_SHACK_KIDS 5
typedef enum {
    SHACK_KID_IDLE = 0,
    SHACK_KID_WALKING,
    SHACK_KID_FIGHTING,
    SHACK_KID_PICKING_UP
} ShackKidState;

typedef struct {
    bool active;
    fixed x, y, current_z;
    fixed target_x, target_y;
    uint32_t shirt_color;
    uint32_t hat_color;
    ShackKidState state;
    uint8_t facing_angle;
    int32_t timer;
    int32_t anim_frame;
    int32_t partner_idx;
    char speech_text[48];
    int32_t speech_timer;
} ShackKidEntity;

/* Expanded Burning Man Festival-Goers wandering across La Playa */
#define MAX_FESTIVAL_GOERS 16
typedef struct {
    bool active;
    fixed x, y, current_z;
    fixed target_x, target_y;
    uint32_t shirt_color;
    uint32_t hat_color;
    uint32_t glow_color;
    uint8_t facing_angle;
    int32_t anim_frame;
    int32_t wait_timer;
    bool dancing;
    char speech_text[44];
    int32_t speech_timer;
} FestivalGoerEntity;

/* Living AI Rival Golfer & Ball Flight Trails */
#define MAX_RIVALS 5
#define RIVAL_TRAIL_LEN 12
#define PLAYER_TRAIL_LEN 16

typedef enum {
    RIVAL_STATE_WAITING = 0,
    RIVAL_STATE_AIMING,
    RIVAL_STATE_WATCHING,
    RIVAL_STATE_WALKING,
    RIVAL_STATE_FINISHED
} RivalState;

typedef struct {
    char name[20];
    bool on_course;
    int32_t hole_idx;
    fixed partner_ox, partner_oy;
    uint32_t shirt_color;
    uint32_t hat_color;
    int32_t skill;          /* 1..10 */
    fixed x, y, current_z;
    fixed target_x, target_y;
    fixed ball_x, ball_y, ball_z, ball_ground_z;
    fixed ball_vx, ball_vy, ball_vz;
    bool ball_in_flight;
    int32_t strokes;
    int32_t total_rel_par;
    int32_t holes_finished;
    RivalState state;
    uint8_t facing_angle;
    int32_t mood;           /* 0..100 */
    int32_t walk_frame;
    int32_t wait_timer;
    char speech_text[44];
    int32_t speech_timer;
    fixed trail_x[RIVAL_TRAIL_LEN];
    fixed trail_y[RIVAL_TRAIL_LEN];
    fixed trail_z[RIVAL_TRAIL_LEN];
    int32_t trail_len;
} RivalGolfer;

/* Tumbleweeds for La Playa Desert Theme */
#define MAX_TUMBLEWEEDS 8
typedef struct {
    fixed x, y;
    fixed vx, vy;
    fixed current_z;
    int32_t rotation;
    bool active;
    bool stuck;
} TumbleweedEntity;

/* Sea Monster for Nocturnal Green Theme */
typedef struct {
    fixed x, y;
    fixed current_z;
    int32_t state;       /* 0: hidden, 1: eyes/head peeking, 2: tentacle swiping ball */
    int32_t timer;
    int32_t anim_frame;
    bool active;
} SeaMonsterEntity;

/* Course Ranger Entity for Sneak On Mode */
typedef enum {
    RANGER_STATE_INACTIVE = 0,
    RANGER_STATE_PATROLLING,
    RANGER_STATE_CHASING,
    RANGER_STATE_SCOLDING
} RangerState;

typedef struct {
    fixed x, y;
    fixed current_z;
    fixed target_x, target_y;
    RangerState state;
    uint8_t facing_angle;
    fixed speed;
    int32_t timer;
    int32_t speech_timer;
    int32_t cooldown;
    char speech_msg[64];
    bool active;
} RangerEntity;

/* Wind system */
typedef struct {
    uint8_t angle;          /* 0..255 direction */
    fixed speed;            /* 0..30 mph in fixed units */
} Wind;

#if !defined(GBA_BUILD)
#define MAX_SIM_GUESTS   14
#define MAX_SIM_STAFF    10
#define MAX_SIM_CARTS     6
#define MAX_CASH_FLOATS  12

typedef enum {
    STAFF_GREENSKEEPER = 0,
    STAFF_MARSHAL      = 1
} SimStaffType;

typedef struct {
    bool active;
    SimStaffType type;
    fixed x, y, current_z;
    fixed target_x, target_y;
    int32_t target_gx, target_gy;
    uint8_t facing_angle;
    int32_t anim_frame;
    int32_t timer;
    uint8_t sprite_variant;
    char speech_text[36];
    int32_t speech_timer;
} SimStaff;

typedef struct {
    bool active;
    fixed x, y, current_z;
    fixed target_x, target_y;
    fixed speed;
    uint8_t facing_angle;
    uint8_t variant;       /* 0..31 -> SIM_SPR_GOLF_CART_0..31 */
    int32_t hole_idx;
    int32_t wait_timer;
} SimCartEntity;

typedef enum {
    GUEST_WALK_TO_TEE = 0,
    GUEST_TEEING_OFF,
    GUEST_PLAYING_HOLE,
    GUEST_VISITING_FACILITY,
    GUEST_LEAVING
} SimGuestState;

typedef struct {
    bool active;
    bool is_vip;
    char name[20];
    SimGuestState state;
    int32_t hole_idx;
    int32_t hole_strokes;
    fixed x, y, current_z;
    fixed target_x, target_y;
    fixed partner_ox, partner_oy;
    int32_t energy;         /* 0..100 (restored by benches) */
    int32_t thirst;         /* 0..100 (satisfied by snack bar / bev cart / cabana) */
    int32_t happiness;      /* 0..100 */
    int32_t wallet;         /* Dollars ready to spend */
    int32_t skill_len;      /* 1..10 */
    int32_t skill_acc;      /* 1..10 */
    int32_t skill_imag;     /* 1..10 */
    int32_t timer;
    int32_t anim_frame;
    uint8_t facing_angle;
    uint8_t sprite_idx;     /* 0..31 -> SIM_SPR_GUEST_0..31 */
    char thought[56];
    int32_t thought_timer;
} SimGuest;

typedef struct {
    bool active;
    fixed x, y, z;
    int32_t amount;         /* +green / -red */
    char label[28];
    int32_t timer;          /* counts down from 90 */
} CashFloat;
#endif

/* Full Game Simulation State */
typedef struct {
    GolfTile grid[GRID_W][GRID_H];
    uint8_t locked_elevation[GRID_W][GRID_H]; /* Locked terrain elevation map */
    bool elevation_locked;
    
    /* Active Grid Dimensions (32x64 for 1-Hole/Sneak On, 96x96 for 9-Hole Resort) */
    int32_t grid_w;
    int32_t grid_h;
    uint32_t terrain_rev;
    uint8_t chunk_dirty[MAX_CHUNKS_X][MAX_CHUNKS_Y];

    /* 9-Hole Giant Resort State */
    HoleInfo holes[MAX_HOLES];
    int32_t hole_count;          /* 1 or 9 */
    int32_t current_hole;        /* 0..hole_count-1 */
    int32_t total_strokes;
    int32_t total_par;
    bool course_completed;
    bool harmonious_build;       /* Smart complementary variant & grove mixing */
    int32_t setup_hole_count;    /* Selected format on Setup Screen (1 or 9) */

    /* Routing coordinates (current active hole) */
    int32_t tee_gx, tee_gy;
    int32_t pin_gx, pin_gy;
    bool has_tee;
    bool has_pin;
    
    /* Clubhouse Footprint */
    int32_t clubhouse_gx, clubhouse_gy;
    bool has_clubhouse;
    
    /* Score & Course Stats */
    int32_t hole_yards;
    int32_t par;
    int32_t strokes;
    int32_t score_rel_par;  /* strokes - par */
    bool hole_completed;
    
    /* SimGolf Hole Rating & Economics */
    int32_t fun_rating;     /* 0..100 (maps to 0..5 stars) */
    int32_t happiness_rating; /* 0..100 SimGolf Guest Happiness */
    int32_t difficulty_rating; /* 1..10 */
    int32_t challenge_rating_x100; /* e.g. 174 = 1.74 */
    int32_t club_funds;     /* Dollars */
    int32_t tournament_purse; /* Dollars */
    int32_t sim_speed;      /* 0=Paused, 1=Normal, 2=Fast */
    
    /* Course Theme & Generation Scales (1..5) */
    CourseTheme theme;
    int32_t tree_scale;     /* 1..5, default 3 */
    int32_t bush_scale;     /* 1..5, default 3 */
    int32_t rock_scale;     /* 1..5, default 3 */
    int32_t water_scale;    /* 1..5, default 3 */
    bool is_sneak_on;       /* True if sneak-on mode */
    uint32_t current_seed;

    /* Replay Hole Snapshot */
    GolfTile initial_grid[GRID_W][GRID_H];
    int32_t initial_tee_gx, initial_tee_gy;
    int32_t initial_pin_gx, initial_pin_gy;
    int32_t initial_ch_gx, initial_ch_gy;
    bool initial_has_ch;

    /* Game State */
    GameMode mode;
    BuildCategory build_category;
    BuildTool current_tool;
    EditPhase edit_phase;   /* Choosing item vs Placing on map */
    int32_t brush_size;     /* 1 or 2 */
    uint8_t build_dir4;     /* 0..3 active placement rotation (SPR_DIR_SE..NE) */
    
    /* Player in Play Mode + PGA 2K / Microsoft Links 3D Controls */
    PlayCameraMode play_cam_mode;
    int32_t target_power_pct; /* 25..125% adjustable distance/power slider */
    int32_t shot_spin;        /* -2 (topspin) .. 0 .. +2 (max backspin) */
    int32_t lie_quality_pct;  /* 55..100% carry efficiency from current lie */
    bool is_career_mode;      /* True in 1:1 SimGolf Career / Tycoon progression */
    bool putt_reverse_cam;    /* Links 2003 reverse green-reading camera from behind cup */
    int32_t overview_shot_plant_timer; /* Brief visual confirmation after planting shot in Overview -> switches to 3D */
    int32_t swing_windup_ticks;        /* Pre-impact stationary golfer swing animation countdown */
    int32_t swing_windup_total;        /* Total ticks of active pre-impact windup */
    fixed pending_shot_pwr;            /* Queued shot power released at exact club-ball impact */
    fixed pending_shot_acc;            /* Queued shot accuracy released at exact club-ball impact */
    bool has_pending_shot;             /* True while golfer is swinging down toward impact */
    int32_t post_impact_ticks;         /* Continuous ticks elapsed since ball impact across flight/bounce/roll */
    int32_t post_shot_settle_ticks;    /* Flyover camera settle pause on stopped ball before cutting to golfer */
#if !defined(GBA_BUILD)
    /* 1:1 Sid Meier's SimGolf 4-Pillar Course Ratings & Resort Economy */
    int32_t rating_length;       /* 0..100 */
    int32_t rating_accuracy;     /* 0..100 */
    int32_t rating_imagination;  /* 0..100 */
    int32_t rating_scenery;      /* 0..100 */
    int32_t green_fee;           /* $25..$250 per round */
    int32_t monthly_upkeep;      /* Staff + turf maintenance */
    int32_t revenue_today;
    int32_t expenses_today;
    int32_t guests_served;
    int32_t tournaments_won;
    int32_t weed_count;
    int32_t weed_spawn_timer;
    int32_t upkeep_timer;
    int32_t guest_spawn_timer;
    /* Player Golfer RPG Skill Progression (earned via SimGolf Skill Shots!) */
    int32_t skill_power;         /* 1..10 */
    int32_t skill_accuracy;      /* 1..10 */
    int32_t skill_imagination;   /* 1..10 */
    int32_t skill_putting;       /* 1..10 */
    int32_t skill_points;        /* Unspent upgrade points */
    SimGuest guests[MAX_SIM_GUESTS];
    SimStaff staff[MAX_SIM_STAFF];
    SimCartEntity sim_carts[MAX_SIM_CARTS];
    int16_t smooth_elev_q8[GRID_W][GRID_H]; /* Continuous relaxed Q8.8 golf grading heightfield */
    int32_t greenskeeper_count;
    int32_t marshal_count;
    CashFloat cash_floats[MAX_CASH_FLOATS];
#endif
    ClubType current_club;
    ShotShape shot_shape;
    int32_t golfer_mood;    /* 0..100 */
    char golfer_speech[48];
    int32_t golfer_speech_timer;
    uint8_t aim_angle;      /* 0..255 */
    fixed aim_target_x;     /* Aim landing spot in grid units (fixed 16.16) */
    fixed aim_target_y;
    int32_t aim_distance_yds; /* Distance in yards to aim target */
    bool has_custom_aim;    /* True if player explicitly placed aim spot */
    bool has_custom_club;   /* True if player explicitly cycled/selected club */
    bool aim_planted;       /* True if player locked aim flag and camera returned to golfer */
    bool shooting_mode;     /* True only after user clicks course / enters shot mode; false = free browse */
    int32_t shot_origin_gx; /* Launch tile coordinates to allow hitting out of obstacles */
    int32_t shot_origin_gy;
    fixed ball_trail_x[PLAYER_TRAIL_LEN];
    fixed ball_trail_y[PLAYER_TRAIL_LEN];
    fixed ball_trail_z[PLAYER_TRAIL_LEN];
    int32_t ball_trail_len;
    SwingGauge swing;
    BallEntity ball;
    GolferEntity golfer;
    CaddyEntity caddy;
    RivalGolfer rivals[MAX_RIVALS];
    SpectatorEntity spectators[MAX_SPECTATORS];
    int32_t spectator_count;
    BeverageCartEntity bev_cart;
    GopherEntity gopher;
    CarlEntity carl;
    char carl_speech[48];
    int32_t carl_speech_timer;
    int32_t gopher_encounter_count;
    int32_t carl_cooldown;

    /* Theme Entities & Event Timers */
    TumbleweedEntity tumbleweeds[MAX_TUMBLEWEEDS];
    SeaMonsterEntity sea_monster;
    RangerEntity ranger;
    bool caddy_eaten;
    int32_t caddy_eaten_timer;
    int32_t raver_passed_out_timer;

    /* Dedicated Clickable Caddy Shack near Pro Shop (every board) */
    int32_t caddy_shack_gx, caddy_shack_gy;
    bool has_caddy_shack;
    bool gumball_knocked;
    int32_t gumball_knock_timer;
    int32_t shack_fight_cooldown;
    int32_t shack_quote_idx;
    char shack_quote_text[72];
    int32_t shack_quote_timer;
    ShackKidEntity shack_kids[MAX_SHACK_KIDS];

    /* Expanded Burning Man Festival Plaza & Wandering Crowd (La Playa) */
    int32_t festival_gx, festival_gy;
    bool has_festival;
    FestivalGoerEntity festival_goers[MAX_FESTIVAL_GOERS];

    Wind wind;
    GolfAudioEvent audio_event; /* Audio event generated this tick */
    int32_t voice_cue;          /* 0=none, 1..8=caddy quote idx+1, 100+id=character voice quote */
    
    /* Lie at ball starting position */
    int32_t prev_ball_gx, prev_ball_gy;
    
    /* Notification banner */
    char banner_text[64];
    int32_t banner_timer;   /* in ticks */
} GolfState;

/* Core Function Prototypes */
void golf_init(GolfState *gs);
void golf_generate_terrain(GolfState *gs, uint32_t seed);
void golf_generate_terrain_scaled(GolfState *gs, uint32_t seed, int trees, int bushes, int rocks, int water);
void golf_place_default_routing(GolfState *gs);
void golf_generate_hole_keep_theme(GolfState *gs, uint32_t seed);
void golf_generate_9hole_course(GolfState *gs, uint32_t seed);
void golf_advance_to_next_hole(GolfState *gs);
void golf_select_hole(GolfState *gs, int32_t hole_idx);
void golf_mark_chunk_dirty(GolfState *gs, int32_t gx, int32_t gy);
void golf_mark_all_chunks_dirty(GolfState *gs);
void golf_randomize_hole(GolfState *gs, uint32_t seed);
void golf_replay_hole(GolfState *gs);
void golf_start_sneak_on(GolfState *gs);
void golf_set_theme(GolfState *gs, CourseTheme theme);
void golf_update_autotile_masks(GolfState *gs);
void golf_recalc_hole_stats(GolfState *gs);
void golf_recalc_course_rating(GolfState *gs);
void golf_set_banner(GolfState *gs, const char *msg, int32_t ticks);

/* Build Mode Operations */
bool golf_build_apply_tool(GolfState *gs, int32_t gx, int32_t gy);
void golf_set_tool(GolfState *gs, BuildTool tool);
void golf_set_build_category(GolfState *gs, BuildCategory cat);
bool golf_raise_terrain(GolfState *gs, int32_t gx, int32_t gy, int32_t brush_size);
bool golf_lower_terrain(GolfState *gs, int32_t gx, int32_t gy, int32_t brush_size);
bool golf_place_clubhouse(GolfState *gs, int32_t gx, int32_t gy);
void golf_remove_clubhouse(GolfState *gs);

/* Play Mode Operations */
void golf_set_mode(GolfState *gs, GameMode mode);
void golf_select_club(GolfState *gs, ClubType club);
void golf_change_club(GolfState *gs, int delta);
void golf_adjust_aim(GolfState *gs, int delta_angle);
void golf_set_aim_target(GolfState *gs, fixed target_x, fixed target_y);
void golf_swing_click(GolfState *gs);
void golf_execute_shot(GolfState *gs);
void golf_reset_ball_to_tee(GolfState *gs);
void golf_set_shot_shape(GolfState *gs, ShotShape shape);
const char *golf_get_shot_shape_name(ShotShape shape);
GolferAttitude golf_get_attitude(const GolfState *gs);
const char *golf_get_attitude_name(GolferAttitude att);
int32_t golf_get_tool_cost(BuildTool tool);
const char *golf_get_tournament_name(CourseTheme theme);

/* Physics & Simulation Tick (60 Hz deterministic fixed-point) */
void golf_tick(GolfState *gs);

/* Helper queries */
fixed golf_get_ground_z_fixed(const GolfState *gs, fixed fx, fixed fy);
SurfaceType golf_get_surface_at(const GolfState *gs, fixed fx, fixed fy);
int32_t golf_distance_to_pin_yards(const GolfState *gs);
const ClubData* golf_get_club_data(ClubType club);
int golf_get_water_proximity(const GolfState *gs, fixed view_x, fixed view_y);
int golf_get_clubhouse_proximity(const GolfState *gs, fixed view_x, fixed view_y);
int golf_get_festival_proximity(const GolfState *gs, fixed view_x, fixed view_y);
bool golf_click_caddy_shack(GolfState *gs);
void golf_golfer_arrive_at_ball(GolfState *gs);
bool golf_is_high_column(const GolfState *gs, int32_t gx, int32_t gy);
const char *golf_get_tool_name(BuildTool tool);
const char *golf_get_tool_category_name(BuildTool tool);
const char *golf_get_surface_name(SurfaceType surf);

/* 1:1 SimGolf Tycoon & PGA 2K / Microsoft Links 3D Controls */
void golf_start_simgolf_career(GolfState *gs, uint32_t seed);
bool golf_auto_route_next_hole(GolfState *gs);
bool golf_hire_staff(GolfState *gs, int32_t staff_type);
void golf_adjust_green_fee(GolfState *gs, int32_t delta);
bool golf_upgrade_skill(GolfState *gs, int32_t skill_idx);
void golf_set_target_power_pct(GolfState *gs, int32_t pct);
void golf_set_shot_spin(GolfState *gs, int32_t spin);
void golf_enter_links_3d_play(GolfState *gs);
void golf_exit_to_overview_place_tee(GolfState *gs);
void golf_enter_overview_place_shot(GolfState *gs);
void golf_plant_overview_shot_and_enter_3d(GolfState *gs, fixed target_fx, fixed target_fy);
void golf_nudge_aim_fine(GolfState *gs, int32_t dir, bool fine);
int32_t golf_get_lie_quality_pct(SurfaceType surf);
fixed golf_get_green_undulation_fixed(const GolfState *gs, fixed fx, fixed fy);
fixed golf_get_ground_z_smooth(const GolfState *gs, float wx, float wy);
void golf_smooth_course_grading(GolfState *gs);
void golf_rotate_build_dir(GolfState *gs);

#ifdef __cplusplus
}
#endif

#endif /* GOLF_CORE_H */
