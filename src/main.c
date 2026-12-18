// candy 
// bubble ,under water 
// cotton like world with fluffy world 



/*
 * Bounce Up Mobile — mugfx (vk_mobile + fg_mobile + android_app)
 * Data-Oriented C architecture following mu_lib/AGENTS.md & dod-performance:
 *   - Homogeneous dense SoA tables + O(1) swap-remove deletion (no active/type hot branches)
 *   - Fixed 120 Hz simulation accumulator + render interpolation
 *   - Explicit MU_RESTRICT / MU_ALIGN / mu_pcg32 / mu_time_now()
 */

#include "mu/mu_common.h"
#include "mu/mu_macros.h"
#include "mu/mu_math.h"

/* Lifetime totals are part of SaveData, so pin the limb count in this TU. */
#define MU_BIGNUM_LIMBS 32u
#include "mu/mu_bignum.h"

/* mu_lib's atlas defaults to 256 sprites; this game ships a larger atlas. */
#define MU_ATLAS_MAX_SPRITES 512u
#define MU_ATLAS_HASH_CAP    1024u
#define MU_ATLAS_NAME_ARENA  32768u
#include "mu/mu_atlas.h"
#include "mu/mu_pcg.h"
#include "mu/mu_perf.h"
#include "mu/mu_net.h"

#include "android_app.h"
#include "pipeline_cache_file.h"
#include "spirv.h"
#include "audio.h"
#include "generated_content.h"
#ifdef MUGFX_DIAGNOSTICS
#include "diagnostics.h"
#endif

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif

#define TAG "bounceup"

/* ============================================================
 * CONSTANTS & FIXED-TIMESTEP CONTRACT
 * ============================================================ */

#define LOGICAL_W       400.0f
#define GRAVITY         1900.0f
#define BOUNCE_VY       -820.0f
#define SPRING_VY       -1500.0f
#define MAX_VX          520.0f
#define BALL_R          15.0f

#define SIM_HZ          120.0f
#define SIM_DT          (1.0f / SIM_HZ)
#define MAX_SIM_STEPS   8

#define CAP_SOLID       64u
#define CAP_MOVING      32u
#define CAP_SPRING      24u
#define CAP_CRUMBLE     32u

#define CAP_ELEV        16u
#define CAP_FLIP        16u
#define CAP_RAIN        24u
#define CAP_MONSTERS    24u
#define CAP_RUNES       24u
#define CAP_GEMS        48u
#define CAP_POWER       16u
#define CAP_PUFFS       128u
#define CAP_SPARKS      192u
#define CAP_RINGS       32u
#define CAP_SHARDS      64u
#define CAP_FLOATS      24u
#define CAP_CAGES       8u
#define CAP_BIRDS       8u
#define CAP_TOWERS      10u
#define BIRD_COLOR_COUNT 24u

#define MAX_LIVES_BASE  3
#define MAX_LIVES_CAP   6
#define TRAIL_LEN       14u
#define MAX_HIGHSCORES  5u

/* LAN race (mu_net): game packet types live above MU_NET_PKT_GAME_MIN. */
#define NET_PKT_SNAPSHOT 128u
#define NET_PKT_STATE    129u
#define NET_PKT_START    130u
#define NET_PKT_READY    131u
#define NET_MAX_REMOTES  7u
#define NET_SNAPSHOT_PERIOD_TICKS 12u /* 120 Hz sim / 12 = 10 Hz snapshots */

#define MAX_SPRITE_VERTS 16384u
#define MAX_QUAD_INDICES ((MAX_SPRITE_VERTS / 4u) * 6u)
#define MAX_BLOB_VERTS   1024u

#define SAVE_MAGIC      0x424F5532u
#define SEASON_COUNT    22
#define NIGHT_THEME     20
#define MUSHROOM_THEME  21

/* ============================================================
 * TUNING CONSTANTS
 * Named design values. Prefer `static const`: it has a type, is
 * visible to the debugger, and folds exactly like a literal. The
 * macros above stay for capacities, bit masks and preprocessor
 * tokens (array bounds, case labels, save flags).
 * ============================================================ */

/* Midnight Garden lighting (theme 20). */
static const float NIGHT_MIN_VISIBLE  = 0.01f;
static const float NIGHT_CULL_BEHIND  = 220.0f;
static const float NIGHT_CULL_AHEAD   = 90.0f;

static const float TOWER_CROWN_A      = 0.878f;
static const float TOWER_CROWN_B      = 0.892f;
static const float TOWER_GLOW_BASE    = 30.0f;
static const float TOWER_GLOW_PER_H   = 0.10f;
static const float TOWER_HALO_SCALE   = 0.86f;
static const float TOWER_CORE_SCALE   = 0.38f;
static const float TOWER_HALO_ALPHA   = 0.24f;
static const float TOWER_CORE_ALPHA   = 0.72f;

static const float LANTERN_PULSE_AMP  = 0.06f;
static const float LANTERN_PULSE_HZ   = 2.3f;
static const float LANTERN_HALO_W     = 100.0f;
static const float LANTERN_HALO_H     = 90.0f;
static const float LANTERN_HALO_ALPHA = 0.036f;
static const float LANTERN_CORE_W     = 54.0f;
static const float LANTERN_CORE_H     = 50.0f;
static const float LANTERN_CORE_ALPHA = 0.10f;
static const float LANTERN_POOL_W     = 40.0f;
static const float LANTERN_POOL_H     = 88.0f;
static const float LANTERN_POOL_DY    = 30.0f;
static const float LANTERN_POOL_ALPHA = 0.040f;

static const float LAMP_CULL_BEHIND   = 130.0f;
static const float LAMP_POST_INSET    = 16.0f;
static const float LAMP_HEAD_OFFSET   = 13.0f;
static const float LAMP_HEAD_DY       = 36.0f;
static const float LAMP_PULSE_BASE    = 0.90f;
static const float LAMP_PULSE_AMP     = 0.10f;
static const float LAMP_PULSE_HZ      = 1.9f;
static const float LAMP_HALO_SIZE     = 52.0f;
static const float LAMP_HALO_ALPHA    = 0.28f;
static const float LAMP_CORE_SIZE     = 24.0f;
static const float LAMP_CORE_ALPHA    = 0.95f;
static const float LAMP_SHAFT_W       = 34.0f;
static const float LAMP_SHAFT_H       = 46.0f;
static const float LAMP_SHAFT_DY      = 15.0f;
static const float LAMP_SHAFT_ALPHA   = 0.075f;
static const float LAMP_POOL_H        = 16.0f;
static const float LAMP_POOL_PAD      = 30.0f;
static const float LAMP_POOL_ALPHA    = 0.18f;
static const int   LAMP_FIREFLIES     = 2;
static const float FIREFLY_ORBIT_BASE = 9.0f;
static const float FIREFLY_ORBIT_AMP  = 4.5f;
static const float FIREFLY_HALO_SIZE  = 22.0f;
static const float FIREFLY_SPRITE_W   = 15.0f;
static const float FIREFLY_SPRITE_H   = 13.0f;
static const float FIREFLY_ALPHA      = 0.62f;

static const int   NIGHT_MOTE_COUNT   = 16;
static const float NIGHT_MOTE_SPAN_PAD = 150.0f;
static const int   COMPANION_MOTES    = 5;
static const float BIRD_CYCLE_S       = 15.0f;
static const float BIRD_FLIGHT_S      = 5.2f;
static const int   BIRD_FORMATION     = 3;

/* Mushroom Hollow (theme 21) parallax grove and ledge decor. */
static const float MUSHROOM_FAR_GAP       = 280.0f;
static const float MUSHROOM_FAR_PARALLAX  = 0.18f;
static const float MUSHROOM_FAR_TILE_W    = LOGICAL_W * 1.02f;
static const float MUSHROOM_FAR_TILE_H    = 280.0f;
static const float MUSHROOM_FAR_ALPHA     = 0.58f;
static const float MUSHROOM_HERO_GAP      = 780.0f;
static const float MUSHROOM_HERO_PARALLAX = 0.34f;
static const float MUSHROOM_HERO_OFFSET   = 90.0f;
static const float MUSHROOM_HERO_X_LEFT   = 0.22f;
static const float MUSHROOM_HERO_X_RIGHT  = 0.78f;
static const float MUSHROOM_HERO_W        = 170.0f;
static const float MUSHROOM_HERO_H        = 225.0f;
static const float MUSHROOM_HERO_ALPHA    = 0.86f;
static const float MUSHROOM_DECO_ALPHA    = 0.92f;
static const float MUSHROOM_CAP_W         = 28.0f;
static const float MUSHROOM_CAP_H         = 26.0f;
static const float MUSHROOM_FERN_W        = 31.0f;
static const float MUSHROOM_FERN_H        = 22.0f;

/* Near-camera petal/spore layer. */
static const int   FOREGROUND_PETALS  = 10;
static const float PETAL_SPAN_PAD     = 170.0f;
static const float PETAL_RUSH_VY      = 520.0f;
static const float PETAL_RUSH_RANGE   = 900.0f;
static const float PETAL_VISIBLE_MIN  = 0.01f;
static const float PETAL_BLOOM_DEPTH  = 0.78f;
static const float PETAL_TRAIL_DEPTH  = 0.72f;

/* Shared HUD/UI metrics. */
static const float UI_BTN_RADIUS  = 15.0f;
static const float UI_BTN_SMALL_RADIUS = 13.0f;
static const float UI_BTN_BORDER  = 1.5f;
static const float UI_CARD_RADIUS = 22.0f;
static const float UI_CARD_BORDER = 2.0f;

/* HUD palette. RGB is passed as three channels, so this is the
   documented multi-token macro exception, not a `static const`. */
#define UI_GOLD_RGB       0.99f, 0.78f, 0.30f
#define UI_DARK_RGB       0.15f, 0.11f, 0.22f
#define UI_PANEL_RGB      0.22f, 0.19f, 0.34f
#define UI_LINE_RGB       0.42f, 0.36f, 0.58f
#define UI_LINE_SOFT_RGB  0.38f, 0.32f, 0.52f
#define UI_CREAM_RGB      0.98f, 0.96f, 0.92f
#define UI_INK_RGB        0.10f, 0.08f, 0.17f
#define UI_BTN_SHADOW_RGB 0.62f, 0.34f, 0.12f

/* Hero face and body proportions shared by the local orb and LAN ghosts. */
static const float FACE_EYE_DX     = 5.2f;
static const float FACE_EYE_SIZE   = 8.6f;
static const float FACE_CHEEK_DX   = 7.8f;
static const float FACE_CHEEK_DY   = 3.8f;
static const float FACE_CHEEK_H    = 5.2f;
static const float FACE_MOUTH_DY   = 5.0f;
static const float FACE_MOUTH_SIZE = 6.4f;
static const float HERO_SPROUT_W   = 23.0f;
static const float HERO_SPROUT_H   = 18.5f;
static const float HERO_CHAR_SIZE  = 42.0f;

/* World generation / pickup placement. */
static const float PLAT_GAP_MAX        = 132.0f;
static const float PLAT_MOVING_GAP_MAX = 116.0f;
static const float PLAT_EDGE_MARGIN    = 8.0f;
static const float PICKUP_LIFT         = 34.0f;
static const float CAGE_LIFT           = 32.0f;
static const float PORTAL_LIFT         = 40.0f;

/* ============================================================
 * GPU ABI STRUCTS (matches shaders/bounce.slang)
 * ============================================================ */

typedef struct MU_ALIGN(16) FrameData {
    float sky_top[4];
    float sky_mid[4];
    float sky_hor[4];
    float hill_far[4];
    float hill_near[4];
    float cloud_col[4];
    float params[4];    /* x: time, y: altitude_m, z: star_alpha, w: aurora_alpha */
    float view[4];      /* x: world_w, y: world_h, z: cam_y, w: shake_y */
    float screen[4];    /* x: sw, y: sh, z: scale, w: flash */
    float season_fx[4]; /* x: petal_vis, y: snow_vis, z: monsoon_vis, w: warm_mote_vis */
    float sky_top_ok[4]; /* sky_top/mid/hor pre-converted to Oklab (see bounce.slang) */
    float sky_mid_ok[4];
    float sky_hor_ok[4];
    float night[4];      /* x: night mask 0..1 (Midnight Garden) */
} FrameData;

typedef struct MU_ALIGN(16) SpriteVert {
    float pos_uv[4];
    float color[4];
    float fx[4];
    float extra[4];
} SpriteVert;

typedef struct MU_ALIGN(16) BlobVert {
    float pos_uv[4];
    float g_mode[4];
    float col_top[4];
    float col_bot[4];
} BlobVert;

PUSH(BouncePush,
    float    view[4];
    float    cam[4];
    float    extra[4];
    uint32_t u0;
    uint32_t u1;
    uint32_t u2;
    uint32_t u3;
);

MU_STATIC_ASSERT(sizeof(FrameData)  == 14u * 16u, "FrameData ABI mismatch");
MU_STATIC_ASSERT(sizeof(SpriteVert) == 4u * 16u, "SpriteVert ABI mismatch");
MU_STATIC_ASSERT(sizeof(BlobVert)   == 4u * 16u, "BlobVert ABI mismatch");

/* ============================================================
 * ATLAS & FONT (Hot/Cold mu_atlas + Boot-Resolved SpriteId)
 * ============================================================ */

typedef enum SpriteId {
    SPR_SOLID_A = 0,
    SPR_SOLID_B,
    SPR_MOVING,
    SPR_CRUMBLE,
    SPR_SPRING,
    SPR_COIL,
    SPR_SCAP,
    SPR_SPROUT,
    SPR_GEM,
    SPR_CHILI,
    SPR_PSHIELD,
    SPR_BUBBLE,
    SPR_HEART,
    SPR_HEART0,
    SPR_GLOW,
    SPR_PUFF,
    SPR_SPARK,
    SPR_RING,
    SPR_SHARD_A,
    SPR_SHARD_B,
    SPR_EYE_OPEN,
    SPR_EYE_ANGRY,
    SPR_EYE_BLINK,
    SPR_EYE_HAPPY,
    SPR_EYE_EFFORT,
    SPR_CHEEK,
    SPR_MOUTH_O,
    SPR_MOUTH_SMILE,
    SPR_ICO_SOUND_ON,
    SPR_ICO_SOUND_OFF,
    SPR_ICO_PAUSE,
    SPR_ICO_PLAY,
    SPR_ICO_BTN_L,
    SPR_ICO_BTN_R,
    /* Wearable cosmetics (self-contained Storybook SVGs) */
    SPR_COS_SCARF,
    SPR_COS_GOGGLES,
    SPR_COS_WIZHAT,
    SPR_COS_FLOWER,
    SPR_COS_EARMUFFS,
    SPR_COS_HALO,
    SPR_COS_WING_R,
    SPR_COS_WING_L,
    SPR_COS_BFLY,
    SPR_COS_BACKPACK,
    SPR_COS_STRAW,
    SPR_COS_BEANIE,
    SPR_COS_CAPE,
    SPR_COS_CROWN,
    SPR_COS_RIBBON,
    /* 7-Season cohesive platforms, pickups & characters */
    SPR_PLAT_BLOSSOM,
    SPR_PLAT_BLOSSOM_B,
    SPR_PLAT_RAINY_A,
    SPR_PLAT_RAINY_B,
    SPR_PLAT_MONSOON,
    SPR_PLAT_CANOPY,
    SPR_PLAT_DESERT,
    SPR_PLAT_DESERT_B,
    SPR_PLAT_SUNFLOWER_A,
    SPR_PLAT_SUNFLOWER_B,
    SPR_PLAT_BAMBOO_A,
    SPR_PLAT_BAMBOO_B,
    SPR_PLAT_LAV_A,
    SPR_PLAT_LAV_B,
    SPR_PLAT_CORAL_A,
    SPR_PLAT_CORAL_B,
    SPR_PLAT_AUTUMN,
    SPR_PLAT_AUTUMN_B,
    SPR_PLAT_LANTERN_A,
    SPR_PLAT_LANTERN_B,
    SPR_PLAT_CAVERN_A,
    SPR_PLAT_CAVERN_B,
    SPR_PLAT_CANDY_A,
    SPR_PLAT_CANDY_B,
    SPR_PLAT_SNOW,
    SPR_PLAT_FROST,
    SPR_PLAT_EMBER_A,
    SPR_PLAT_EMBER_B,
    SPR_PLAT_SHRINE_A,
    SPR_PLAT_SHRINE_B,
    SPR_PLAT_CELESTIAL,
    SPR_PLAT_CRYSTAL,
    SPR_PLAT_BUD_CLOSED,
    SPR_PLAT_BUD_OPEN,
    SPR_PLAT_RAINBOW,
    SPR_PLAT_CANDYW_A,
    SPR_PLAT_CANDYW_B,
    SPR_PLAT_UNDERWATER_A,
    SPR_PLAT_UNDERWATER_B,
    SPR_PLAT_COTTON_A,
    SPR_PLAT_COTTON_B,
    SPR_PLAT_NOCTURNE_A,
    SPR_PLAT_NOCTURNE_B,
    SPR_PLAT_SHROOM_A,
    SPR_PLAT_SHROOM_B,
    SPR_BG_SHROOM_FAR,
    SPR_BG_SHROOM_HERO,
    SPR_DECO_SHROOM,
    SPR_DECO_FERN,
    SPR_NIGHT_TOWER_A,
    SPR_NIGHT_TOWER_B,
    SPR_NIGHT_LAMP,
    SPR_NIGHT_FIREFLY,
    SPR_NIGHT_PETAL,
    SPR_PLAT_PHASE,
    SPR_PLAT_PHASE_GHOST,
    SPR_PLAT_ELEV,
    SPR_STAR_BUMPER,
    SPR_MAGNET,
    SPR_COIN,
    SPR_PICKUP_GIANT,
    SPR_PICKUP_UMBRELLA,
    SPR_UMBRELLA_OPEN,
    SPR_PICKUP_CLOVER,
    SPR_PICKUP_NOTE_UP,
    SPR_PICKUP_NOTE_DOWN,
    SPR_BIRD_CAGE,
    SPR_SONGBIRD,
    SPR_SONGBIRD_GOLD,
    SPR_SONGBIRD_ROSE,
    SPR_SONGBIRD_MINT,
    SPR_SONGBIRD_VIOLET,
    SPR_SONGBIRD_CORAL,
    SPR_SONGBIRD_SNOW,
    SPR_SONGBIRD_MIDNIGHT,
    SPR_CRITTER_BUNNY,
    SPR_CRITTER_KITTY,
    SPR_CRITTER_PUPPY,
    SPR_CRITTER_PANDA,
    SPR_CRITTER_FOX,
    SPR_CRITTER_FROG,
    SPR_CRITTER_OWL,
    SPR_CRITTER_STAR,
    SPR_CRITTER_PENGUIN,
    SPR_CRITTER_KOALA,
    SPR_CRITTER_BEAR,
    SPR_CRITTER_DUCK,
    SPR_CRITTER_AXOLOTL,
    SPR_CRITTER_UNICORN,
    SPR_CRITTER_FAIRY,
    SPR_CRITTER_ASTRONAUT,
    SPR_ENEMY_CHASER,
    SPR_HAZARD_SHARD,
    SPR_CHEST,
    SPR_PORTAL,
    SPR_GUST,
    SPR_MOON,
    SPR_PLAT_BELL,
    SPR_PLAT_CONVEYOR,
    SPR_PLAT_WIND,
    SPR_PLAT_WARP,
    SPR_PLAT_GLASS_A,
    SPR_PLAT_GLASS_B,
    SPR_MON_SLIME,
    SPR_MON_URCHIN,
    SPR_MON_SWOOPER,
    SPR_MON_BOMBER,
    SPR_MON_CHARGER,
    SPR_COUNT
} SpriteId;

typedef struct Assets {
    Image    atlas_img;
    Image    paper_img;
    Image    font_img;
    mu_atlas atlas;
    mu_font  font;
    uint16_t spr[SPR_COUNT];
    uint16_t char_spr[CHAR_COUNT];
    uint16_t cos_spr[GEN_COS_COUNT];
} Assets;

MU_INLINE const mu_sprite_rect *spr_rect(const Assets *as, SpriteId id) {
    return mu_atlas_rect(&as->atlas, as->spr[id]);
}

/* ============================================================
 * WEARABLE COSMETICS (paper-doll slots over the soft-body hero)
 * ============================================================ */

typedef enum CosSlot {
    COS_SLOT_HEAD = 0,
    COS_SLOT_BACK,
    COS_SLOT_FACE,
    COS_SLOT_NECK,
    COS_SLOT_COUNT
} CosSlot;

typedef enum CosItem {
    COS_NONE = 0,
    COS_SCARF,
    COS_GOGGLES,
    COS_WIZHAT,
    COS_FLOWER,
    COS_EARMUFFS,
    COS_HALO,
    COS_WINGS,
    COS_BFLY,
    COS_BACKPACK,
    COS_STRAW,
    COS_BEANIE,
    COS_CAPE,
    COS_CROWN,
    COS_RIBBON,
    COS_ITEM_COUNT
} CosItem;

MU_INLINE uint32_t gen_char_price(int idx) {
    if (idx <= 0) return 0u;
    return 50u + (uint32_t)((idx - 1) % 12) * 20u + (uint32_t)((idx - 1) / 12) * 30u;
}
MU_INLINE CosSlot gen_cos_slot(int idx) {
    if (idx < 28) return COS_SLOT_HEAD;
    if (idx < 52) return COS_SLOT_FACE;
    if (idx < 78) return COS_SLOT_NECK;
    return COS_SLOT_BACK;
}
MU_INLINE uint32_t gen_cos_price(int idx) {
    return 40u + (uint32_t)(idx % 10) * 15u;
}

typedef enum CosStat {
    COS_STAT_ALT_RUN = 0,   /* metres reached in the current run */
    COS_STAT_GEMS_TOTAL,    /* lifetime gems */
    COS_STAT_CHILIS_TOTAL,  /* lifetime chilis */
    COS_STAT_RUNS,          /* completed runs */
    COS_STAT_RESCUES,       /* falls saved by a shield */
    COS_STAT_GEMS_RUN,      /* gems in the current run */
    COS_STAT_BESTS,         /* times the top score was beaten */
    COS_STAT_COUNT
} CosStat;

typedef struct CosmeticDef {
    SpriteId  spr_a, spr_b;
    CosSlot   slot;
    CosStat   stat;
    int32_t   goal;
    const char *label;
    float ox, oy;                       /* offset from hero center in BALL_R units */
    float w, h;                         /* drawn size in logical units */
    float ax, ay;                       /* anchor on sprite A */
    float ox2, oy2, w2, h2, ax2, ay2;   /* sprite B (wing pair) */
    float rot;                          /* base rotation */
} CosmeticDef;

static const CosmeticDef COS_DEFS[COS_ITEM_COUNT] = {
    [COS_NONE] = { .spr_a = SPR_COUNT, .spr_b = SPR_COUNT, .label = "NONE" },

    [COS_SCARF] = {
        .spr_a = SPR_COS_SCARF, .spr_b = SPR_COUNT, .slot = COS_SLOT_NECK,
        .stat = COS_STAT_ALT_RUN, .goal = 1000, .label = "SCARF",
        .ox = 0.0f, .oy = 0.48f, .w = 34.0f, .h = 15.0f, .ax = 0.5f, .ay = 0.35f,
    },
    [COS_GOGGLES] = {
        .spr_a = SPR_COS_GOGGLES, .spr_b = SPR_COUNT, .slot = COS_SLOT_FACE,
        .stat = COS_STAT_GEMS_TOTAL, .goal = 100, .label = "GOGGLES",
        .ox = 0.0f, .oy = -0.12f, .w = 31.0f, .h = 14.0f, .ax = 0.5f, .ay = 0.5f,
    },
    [COS_WIZHAT] = {
        .spr_a = SPR_COS_WIZHAT, .spr_b = SPR_COUNT, .slot = COS_SLOT_HEAD,
        .stat = COS_STAT_CHILIS_TOTAL, .goal = 10, .label = "WIZARD",
        .ox = 0.0f, .oy = -0.82f, .w = 35.0f, .h = 25.0f, .ax = 0.5f, .ay = 0.90f,
    },
    [COS_FLOWER] = {
        .spr_a = SPR_COS_FLOWER, .spr_b = SPR_COUNT, .slot = COS_SLOT_HEAD,
        .stat = COS_STAT_ALT_RUN, .goal = 2000, .label = "FLOWERS",
        .ox = 0.0f, .oy = -0.74f, .w = 33.0f, .h = 16.0f, .ax = 0.5f, .ay = 0.72f,
    },
    [COS_EARMUFFS] = {
        .spr_a = SPR_COS_EARMUFFS, .spr_b = SPR_COUNT, .slot = COS_SLOT_HEAD,
        .stat = COS_STAT_RUNS, .goal = 10, .label = "EARMUFFS",
        .ox = 0.0f, .oy = -0.75f, .w = 34.0f, .h = 22.0f, .ax = 0.5f, .ay = 0.74f,
    },
    [COS_HALO] = {
        .spr_a = SPR_COS_HALO, .spr_b = SPR_COUNT, .slot = COS_SLOT_HEAD,
        .stat = COS_STAT_RESCUES, .goal = 1, .label = "HALO",
        .ox = 0.0f, .oy = -1.48f, .w = 30.0f, .h = 11.0f, .ax = 0.5f, .ay = 0.5f,
    },
[COS_WINGS] = {
    .spr_a = SPR_COS_WING_L,  
    .spr_b = SPR_COS_WING_R,
    .slot = COS_SLOT_BACK,

    .stat = COS_STAT_RESCUES,
    .goal = 3,
    .label = "WINGS",

    // Keep original positions
    .ox =  0.92f,
    .oy = -0.06f,
    .w = 21.0f,
    .h = 19.0f,
    .ax = 0.12f,
    .ay = 0.55f,

    .ox2 = -0.92f,
    .oy2 = -0.06f,
    .w2 = 21.0f,
    .h2 = 19.0f,
    .ax2 = 0.88f,
    .ay2 = 0.55f,
},



    [COS_BFLY] = {
        .spr_a = SPR_COS_BFLY, .spr_b = SPR_COUNT, .slot = COS_SLOT_BACK,
        .stat = COS_STAT_GEMS_RUN, .goal = 30, .label = "BUTTERFLY",
        .ox = 0.0f, .oy = -0.06f, .w = 39.0f, .h = 25.0f, .ax = 0.5f, .ay = 0.5f,
    },
    [COS_BACKPACK] = {
        .spr_a = SPR_COS_BACKPACK, .spr_b = SPR_COUNT, .slot = COS_SLOT_BACK,
        .stat = COS_STAT_GEMS_TOTAL, .goal = 500, .label = "PACK",
        .ox = 0.0f, .oy = 0.52f, .w = 24.0f, .h = 20.0f, .ax = 0.5f, .ay = 0.5f,
    },
    [COS_STRAW] = {
        .spr_a = SPR_COS_STRAW, .spr_b = SPR_COUNT, .slot = COS_SLOT_HEAD,
        .stat = COS_STAT_BESTS, .goal = 3, .label = "SUN HAT",
        .ox = 0.0f, .oy = -0.80f, .w = 39.0f, .h = 26.0f, .ax = 0.5f, .ay = 0.85f,
    },
    [COS_BEANIE] = {
        .spr_a = SPR_COS_BEANIE, .spr_b = SPR_COUNT, .slot = COS_SLOT_HEAD,
        .stat = COS_STAT_RUNS, .goal = 25, .label = "BEANIE",
        .ox = 0.0f, .oy = -0.80f, .w = 31.0f, .h = 22.0f, .ax = 0.5f, .ay = 0.88f,
    },
    [COS_CAPE] = {
        .spr_a = SPR_COS_CAPE, .spr_b = SPR_COUNT, .slot = COS_SLOT_BACK,
        .stat = COS_STAT_ALT_RUN, .goal = 3000, .label = "CAPE",
        .ox = 0.0f, .oy = 0.12f, .w = 30.0f, .h = 32.0f, .ax = 0.5f, .ay = 0.08f,
    },
    [COS_CROWN] = {
        .spr_a = SPR_COS_CROWN, .spr_b = SPR_COUNT, .slot = COS_SLOT_HEAD,
        .stat = COS_STAT_BESTS, .goal = 5, .label = "CROWN",
        .ox = 0.0f, .oy = -0.82f, .w = 28.0f, .h = 17.0f, .ax = 0.5f, .ay = 0.88f,
    },
    [COS_RIBBON] = {
        .spr_a = SPR_COS_RIBBON, .spr_b = SPR_COUNT, .slot = COS_SLOT_NECK,
        .stat = COS_STAT_GEMS_TOTAL, .goal = 250, .label = "RIBBON",
        .ox = 0.0f, .oy = 0.50f, .w = 24.0f, .h = 14.0f, .ax = 0.5f, .ay = 0.40f,
    },
};

static const uint8_t COS_SLOT_ITEMS[COS_SLOT_COUNT][9] = {
    [COS_SLOT_HEAD] = { COS_NONE, COS_WIZHAT, COS_FLOWER, COS_EARMUFFS, COS_HALO, COS_STRAW, COS_BEANIE, COS_CROWN },
    [COS_SLOT_BACK] = { COS_NONE, COS_WINGS, COS_BFLY, COS_BACKPACK, COS_CAPE },
    [COS_SLOT_FACE] = { COS_NONE, COS_GOGGLES },
    [COS_SLOT_NECK] = { COS_NONE, COS_SCARF, COS_RIBBON },
};
static const uint8_t COS_SLOT_COUNTS[COS_SLOT_COUNT] = { 8, 5, 2, 3 };
static const char *const COS_SLOT_LABELS[COS_SLOT_COUNT] = { "HAT", "BACK", "FACE", "NECK" };

/* ============================================================
 * DATA-ORIENTED WORLD TABLES (SoA, existence-only, swap-remove)
 * ============================================================ */

typedef enum GameMode {
    MODE_START = 0,
    MODE_PLAYING,
    MODE_PAUSED,
    MODE_GAMEOVER,
    MODE_NET_LOBBY,
    MODE_NET_COUNTDOWN
} GameMode;

/* Shared dense SoA header view (passed as explicit non-aliasing column slices) */
typedef struct PlatCols {
    float    * MU_RESTRICT x;
    float    * MU_RESTRICT y;
    float    * MU_RESTRICT w;
    float    * MU_RESTRICT dip;
    float    * MU_RESTRICT dip_v;
    float    * MU_RESTRICT tilt;
    float    * MU_RESTRICT tilt_v;
    float    * MU_RESTRICT hit_flash;
    uint32_t * MU_RESTRICT count;
    uint32_t               cap;
} PlatCols;

typedef struct SolidPlats {
    MU_ALIGN(16) float   x[CAP_SOLID];
    MU_ALIGN(16) float   y[CAP_SOLID];
    MU_ALIGN(16) float   w[CAP_SOLID];
    MU_ALIGN(16) float   dip[CAP_SOLID];
    MU_ALIGN(16) float   dip_v[CAP_SOLID];
    MU_ALIGN(16) float   tilt[CAP_SOLID];
    MU_ALIGN(16) float   tilt_v[CAP_SOLID];
    MU_ALIGN(16) float   hit_flash[CAP_SOLID];
    /* variant: 0/1 moss, 2 snow, 3 frost, 4 phase, 5 crystal, 6 chevron(conveyor) */
    uint8_t              variant[CAP_SOLID];
    MU_ALIGN(16) float   base_y[CAP_SOLID];  /* phase tiles: true y (y[] hidden in ghost) */
    MU_ALIGN(16) float   phase[CAP_SOLID];   /* phase tiles: cycle timer */
    uint32_t             count;
} SolidPlats;

typedef struct MovingPlats {
    MU_ALIGN(16) float   x[CAP_MOVING];
    MU_ALIGN(16) float   y[CAP_MOVING];
    MU_ALIGN(16) float   w[CAP_MOVING];
    MU_ALIGN(16) float   dip[CAP_MOVING];
    MU_ALIGN(16) float   dip_v[CAP_MOVING];
    MU_ALIGN(16) float   tilt[CAP_MOVING];
    MU_ALIGN(16) float   tilt_v[CAP_MOVING];
    MU_ALIGN(16) float   hit_flash[CAP_MOVING];
    MU_ALIGN(16) float   dir[CAP_MOVING];
    MU_ALIGN(16) float   speed[CAP_MOVING];
    uint32_t             count;
} MovingPlats;

typedef struct SpringPlats {
    MU_ALIGN(16) float   x[CAP_SPRING];
    MU_ALIGN(16) float   y[CAP_SPRING];
    MU_ALIGN(16) float   w[CAP_SPRING];
    MU_ALIGN(16) float   dip[CAP_SPRING];
    MU_ALIGN(16) float   dip_v[CAP_SPRING];
    MU_ALIGN(16) float   tilt[CAP_SPRING];
    MU_ALIGN(16) float   tilt_v[CAP_SPRING];
    MU_ALIGN(16) float   hit_flash[CAP_SPRING];
    MU_ALIGN(16) float   anim[CAP_SPRING];
    uint8_t              variant[CAP_SPRING]; /* 0 = spring, 1 = bell pad */
    uint32_t             count;
} SpringPlats;

typedef struct CrumblePlats {
    MU_ALIGN(16) float   x[CAP_CRUMBLE];
    MU_ALIGN(16) float   y[CAP_CRUMBLE];
    MU_ALIGN(16) float   w[CAP_CRUMBLE];
    MU_ALIGN(16) float   dip[CAP_CRUMBLE];
    MU_ALIGN(16) float   dip_v[CAP_CRUMBLE];
    MU_ALIGN(16) float   tilt[CAP_CRUMBLE];
    MU_ALIGN(16) float   tilt_v[CAP_CRUMBLE];
    MU_ALIGN(16) float   hit_flash[CAP_CRUMBLE];
    uint32_t             count;
} CrumblePlats;

typedef struct ElevPlats {
    MU_ALIGN(16) float   x[CAP_ELEV];
    MU_ALIGN(16) float   y[CAP_ELEV];
    MU_ALIGN(16) float   w[CAP_ELEV];
    MU_ALIGN(16) float   dip[CAP_ELEV];
    MU_ALIGN(16) float   dip_v[CAP_ELEV];
    MU_ALIGN(16) float   tilt[CAP_ELEV];
    MU_ALIGN(16) float   tilt_v[CAP_ELEV];
    MU_ALIGN(16) float   hit_flash[CAP_ELEV];
    MU_ALIGN(16) float   base_y[CAP_ELEV];
    MU_ALIGN(16) float   phase[CAP_ELEV];
    MU_ALIGN(16) float   amp[CAP_ELEV];
    MU_ALIGN(16) float   speed[CAP_ELEV];
    uint32_t             count;
} ElevPlats;

typedef struct FlipPlats {
    MU_ALIGN(16) float   x[CAP_FLIP];
    MU_ALIGN(16) float   y[CAP_FLIP];
    MU_ALIGN(16) float   w[CAP_FLIP];
    MU_ALIGN(16) float   dip[CAP_FLIP];
    MU_ALIGN(16) float   dip_v[CAP_FLIP];
    MU_ALIGN(16) float   tilt[CAP_FLIP];
    MU_ALIGN(16) float   tilt_v[CAP_FLIP];
    MU_ALIGN(16) float   hit_flash[CAP_FLIP];
    MU_ALIGN(16) float   base_y[CAP_FLIP];
    MU_ALIGN(16) float   phase[CAP_FLIP];
    uint32_t             count;
} FlipPlats;

typedef struct HazTable {
    MU_ALIGN(16) float x[CAP_RAIN];
    MU_ALIGN(16) float y[CAP_RAIN];
    MU_ALIGN(16) float vy[CAP_RAIN];
    MU_ALIGN(16) float warn_t[CAP_RAIN];
    uint32_t           count;
} HazTable;

enum { MON_PATROL = 0, MON_URCHIN = 1, MON_SWOOPER = 2, MON_BOMBER = 3, MON_CHARGER = 4 };

typedef struct MonsterTable {
    MU_ALIGN(16) float x[CAP_MONSTERS];
    MU_ALIGN(16) float y[CAP_MONSTERS];
    MU_ALIGN(16) float base_x[CAP_MONSTERS];
    MU_ALIGN(16) float base_y[CAP_MONSTERS];
    MU_ALIGN(16) float vx[CAP_MONSTERS];
    MU_ALIGN(16) float phase[CAP_MONSTERS];
    MU_ALIGN(16) float range[CAP_MONSTERS];
    uint8_t            kind[CAP_MONSTERS];
    uint32_t           count;
} MonsterTable;

enum { RUNE_SEQ = 0, RUNE_SWITCH = 1 };

typedef struct RuneTable {
    MU_ALIGN(16) float x[CAP_RUNES];
    MU_ALIGN(16) float y[CAP_RUNES];
    MU_ALIGN(16) float bob[CAP_RUNES];
    uint8_t            kind[CAP_RUNES];
    uint8_t            step[CAP_RUNES];
    uint16_t           group[CAP_RUNES];
    uint32_t           count;
} RuneTable;

typedef struct PickupCols {
    float    * MU_RESTRICT x;
    float    * MU_RESTRICT y;
    float    * MU_RESTRICT bob;
    uint32_t * MU_RESTRICT count;
    uint32_t               cap;
} PickupCols;

typedef struct GemTable {
    MU_ALIGN(16) float x[CAP_GEMS];
    MU_ALIGN(16) float y[CAP_GEMS];
    MU_ALIGN(16) float bob[CAP_GEMS];
    uint32_t           count;
} GemTable;

typedef struct PowerupTable {
    MU_ALIGN(16) float x[CAP_POWER];
    MU_ALIGN(16) float y[CAP_POWER];
    MU_ALIGN(16) float bob[CAP_POWER];
    uint32_t           count;
} PowerupTable;

typedef struct KinPartCols {
    float    * MU_RESTRICT x;
    float    * MU_RESTRICT y;
    float    * MU_RESTRICT vx;
    float    * MU_RESTRICT vy;
    float    * MU_RESTRICT rot;
    float    * MU_RESTRICT vrot;
    float    * MU_RESTRICT life;
    float    * MU_RESTRICT inv_max_life;
    float    * MU_RESTRICT size;
    float    * MU_RESTRICT gravity;
    float    * MU_RESTRICT r;
    float    * MU_RESTRICT g;
    float    * MU_RESTRICT b;
    float    * MU_RESTRICT a;
    uint8_t  * MU_RESTRICT variant;
    uint32_t * MU_RESTRICT count;
    uint32_t               cap;
} KinPartCols;

#define DEFINE_KIN_PART_TABLE(Name, Cap)   \
    typedef struct Name {                  \
        MU_ALIGN(16) float x[Cap];         \
        MU_ALIGN(16) float y[Cap];         \
        MU_ALIGN(16) float vx[Cap];        \
        MU_ALIGN(16) float vy[Cap];        \
        MU_ALIGN(16) float rot[Cap];       \
        MU_ALIGN(16) float vrot[Cap];      \
        MU_ALIGN(16) float life[Cap];      \
        MU_ALIGN(16) float inv_max_life[Cap]; \
        MU_ALIGN(16) float size[Cap];      \
        MU_ALIGN(16) float gravity[Cap];   \
        MU_ALIGN(16) float r[Cap];         \
        MU_ALIGN(16) float g[Cap];         \
        MU_ALIGN(16) float b[Cap];         \
        MU_ALIGN(16) float a[Cap];         \
        uint8_t            variant[Cap];   \
        uint32_t           count;          \
    } Name

DEFINE_KIN_PART_TABLE(PuffTable,  CAP_PUFFS);
DEFINE_KIN_PART_TABLE(SparkTable, CAP_SPARKS);
DEFINE_KIN_PART_TABLE(ShardTable, CAP_SHARDS);

typedef struct RingTable {
    MU_ALIGN(16) float x[CAP_RINGS];
    MU_ALIGN(16) float y[CAP_RINGS];
    MU_ALIGN(16) float size[CAP_RINGS];
    MU_ALIGN(16) float life[CAP_RINGS];
    MU_ALIGN(16) float inv_max_life[CAP_RINGS];
    MU_ALIGN(16) float r[CAP_RINGS];
    MU_ALIGN(16) float g[CAP_RINGS];
    MU_ALIGN(16) float b[CAP_RINGS];
    MU_ALIGN(16) float a[CAP_RINGS];
    uint32_t           count;
} RingTable;

typedef struct FloatTable {
    MU_ALIGN(16) float x[CAP_FLOATS];
    MU_ALIGN(16) float y[CAP_FLOATS];
    MU_ALIGN(16) float life[CAP_FLOATS];
    MU_ALIGN(16) float inv_max_life[CAP_FLOATS];
    MU_ALIGN(16) float scale[CAP_FLOATS];
    MU_ALIGN(16) float r[CAP_FLOATS];
    MU_ALIGN(16) float g[CAP_FLOATS];
    MU_ALIGN(16) float b[CAP_FLOATS];
    char               text[CAP_FLOATS][24];
    uint32_t           count;
} FloatTable;

typedef struct HighScore {
    int32_t score;
    int32_t alt_m;
} HighScore;

#define SAVE_FLAG_MUTED   (1u << 0)
#define SAVE_FLAG_NO_WRAP (1u << 1)
#define SAVE_FLAG_TUTORIAL_DONE (1u << 2)
#define SAVE_FLAG_BTN_CTRL (1u << 3)
#define SAVE_FLAG_JUMP_HELPER (1u << 4)
#define SAVE_FLAG_NO_PETALS (1u << 5)
#define SAVE_FLAG_HAS_START_SEASON (1u << 6)

typedef struct SaveTotals {
    mu_bignum score;   /* lifetime journey score */
    mu_bignum birds;   /* lifetime birds freed */
    mu_bignum gems;
    mu_bignum chilis;
    mu_bignum rescues;
    mu_bignum runs;
    mu_bignum bests;
    mu_bignum coins;   /* lifetime coins earned */
} SaveTotals;

typedef struct SaveData {
    uint32_t  magic;
    uint32_t  flags;
    uint32_t  count;
    HighScore scores[MAX_HIGHSCORES];
    SaveTotals totals;
    uint32_t  unlocked;                 /* bit (1u << (CosItem - 1)) */
    uint32_t  coins;
    uint8_t   equipped[COS_SLOT_COUNT]; /* CosItem id per slot */
    uint8_t   tint_owned;               /* bit per MochiTint (legacy) */
    uint8_t   mochi_tint;               /* equipped MochiTint (legacy) */
    uint8_t   char_owned;               /* bit per CharId */
    uint8_t   char_eq;                  /* equipped CharId */
    uint8_t   max_lives_up;             /* 0..3 -> max lives = 3..6 */
    uint8_t   btn_opacity;              /* 20..90% (0 defaults to 50) */
    uint8_t   start_season;             /* 0..20, biome at the start of a run */
    uint8_t   difficulty;               /* 0 = Normal, 1 = Chill, 2 = Hard */
    uint8_t   btn_lift;                 /* 0..3 -> ergonomic height above bottom */
    uint8_t   pad[3];
    uint64_t  char_owned_mask;          /* 52 bits for 52 characters */
    uint32_t  cos_owned_bits[4];        /* 128 bits for 104 cosmetics */
    uint8_t   gen_equipped[COS_SLOT_COUNT]; /* 0 = none, 1..104 = cos_idx + 1 */
} SaveData;

MU_STATIC_ASSERT(sizeof(SaveData) <= 4096u, "SaveData unexpectedly large");

typedef struct BirdTable {
    MU_ALIGN(16) float x[CAP_BIRDS];
    MU_ALIGN(16) float y[CAP_BIRDS];
    MU_ALIGN(16) float vx[CAP_BIRDS];
    MU_ALIGN(16) float vy[CAP_BIRDS];
    MU_ALIGN(16) float life[CAP_BIRDS];
    uint8_t            variant[CAP_BIRDS];
    uint32_t           count;
} BirdTable;

/* Purely decorative midnight skyline. Towers live behind the playfield and
   scroll with the world; each one carries a warm lantern head drawn additively. */
typedef struct TowerTable {
    MU_ALIGN(16) float x[CAP_TOWERS];      /* center x */
    MU_ALIGN(16) float y[CAP_TOWERS];      /* base y (anchor bottom) */
    MU_ALIGN(16) float w[CAP_TOWERS];
    MU_ALIGN(16) float h[CAP_TOWERS];
    uint8_t            variant[CAP_TOWERS]; /* 0/1 art, high bit = mirrored */
    uint32_t           count;
    uint32_t           next;               /* ring insert slot */
} TowerTable;

/* Stable color per cage position: the preview seen in the cage is the bird
   that flies out when it is freed. */
static uint8_t bird_variant_for(float x, float y) {
    uint32_t h = (uint32_t)(int32_t)(x * 37.0f) * 0x9E3779B1u;
    h ^= (uint32_t)(int32_t)(y * 17.0f) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0xC2B2AE3Du;
    h ^= h >> 13;
    return (uint8_t)(h % BIRD_COLOR_COUNT);
}

typedef struct Rect {
    float x, y, w, h;
} Rect;

/* One opponent in a LAN race: latest two snapshots + interp timestamps.
 * Dense array in GameWorld; membership (i < remote_count) is existence. */
typedef struct RemotePlayer {
    uint32_t id;
    float    bx, by, vx, vy;
    float    prev_bx, prev_by;
    float    height_m;
    int32_t  score;
    uint32_t last_tick;
    uint64_t last_recv_ms;
    uint64_t prev_recv_ms;
    uint8_t  alive;
    uint8_t  lives;
    uint8_t  char_eq;
    uint8_t  tint;
    uint8_t  ready;
    uint8_t  has_pos;
} RemotePlayer;

typedef struct GameWorld {
    GameMode mode;
    float    scale;
    float    logical_h;
    float    sim_accum;

    // Hero orb + render interpolation snapshot
    float    bx, by, vx, vy;
    float    prev_bx, prev_by;
    float    squash_x, squash_y;
    float    spin;
    float    sprout_ang, sprout_ang_v;
    float    happy_t;
    float    blink_t;
    float    trail_x[TRAIL_LEN];
    float    trail_y[TRAIL_LEN];
    uint32_t trail_n;

    // Camera & scoring
    float    camera_y, prev_camera_y;
    float    max_height;
    int32_t  score;
    int32_t  gem_score;
    int32_t  bonus_score;
    int32_t  combo;
    float    last_plat_y;
    float    next_plat_y;
    float    safe_x;
    float    score_pop;

    // Powerups, lifelines & juice
    float    frost_t;
    float    magnet_t;
    int32_t  magnet_cd;
    int32_t  moon_cd;
    int32_t  run_coins;
    float    rain_t;
    float    rain_wait;
    float    rain_spawn_t;
    uint8_t  rain_kind;
    float    ambient_t;
    float    wind_t;
    bool     shop_open;
    float    angry_t;
    int32_t  angry_cd;
    float    angry_fx_t;
    float    giant_t;
    int32_t  giant_cd;
    float    umbrella_t;
    int32_t  umbrella_cd;
    float    clover_t;
    int32_t  clover_cd;
    uint8_t  note_step;      /* 0..5 pentatonic pitch */
    uint8_t  shop_tab;   /* 0=CHARS, 1=HEAD, 2=FACE, 3=NECK, 4=BACK, 5=UPGRADES */
    uint8_t  shop_page;
    float    shield_t;
    int32_t  shield_cd;
    int32_t  lives;
    int32_t  life_cd;
    float    life_invuln_t;
    float    life_pop_t;
    float    shake_mag;
    float    shake_x, shake_y;
    float    flash;
    float    bloom_boost;
    float    streak_spark_t;
    float    wrap_fx_t;
    float    wrap_fx_y;
    float    time;
    float    gameover_t;
    float    display_score;
    float    touch_hint_a;
    bool     tut_open;
    bool     is_new_best;
    bool     passed_best;
    int32_t  zone_stage;
    int32_t  season_stage;
    int32_t  mile_stage;
    int32_t  asc_stage;
    int32_t  sp_cd;
    int32_t  sp_left;
    int32_t  sp_counter;
    uint8_t  sp_kind;
    uint8_t  event_idx;
    float    moon_t;
    float    gust_t;
    float    gust_dir;
    float    banner_t;
    uint8_t  banner_kind;
    char     banner_text[32];

    /* Run-scoped cosmetic progress (committed to SaveData at game over) */
    int32_t  run_gems, run_chilis, run_rescues, run_birds;
    char     unlock_note[40];

    /* Sky Chaser enemy */
    bool     chaser_active;
    bool     killed_by_chaser;
    float    chaser_x, chaser_y;
    float    chaser_t, chaser_wait, chaser_warn_t;

    /* Focus/brain puzzle sequence state */
    uint16_t puzzle_group_seq;
    uint16_t active_seq_group;
    uint8_t  active_seq_next;
    float    seq_timer;

    // Touch input state
    int32_t  steer_id;
    float    touch_x;
    float    touch_start_x;
    bool     has_touch;
    bool     btn_l_down;
    bool     btn_r_down;
    bool     btn_l_tap;
    bool     btn_r_tap;
    int32_t  btn_l_id;
    int32_t  btn_r_id;
    int8_t   btn_last_dir;
    int8_t   btn_hold_dir;
    float    btn_hold_t;
    int32_t  pressed_btn;
    uint8_t  jump_help_charges;

    // Dense homogeneous entity tables
    SolidPlats   solid;
    MovingPlats  moving;
    SpringPlats  spring;
    CrumblePlats crumble;

    ElevPlats    elev;
    FlipPlats    flip;
    HazTable     hazards;
    MonsterTable monsters;
    RuneTable    runes;

    GemTable     gems;
    PowerupTable chilis;
    PowerupTable shields;
    PowerupTable hearts;
    PowerupTable magnets;
    PowerupTable coins_tbl;
    PowerupTable bumps;
    PowerupTable chests;
    PowerupTable portals;
    PowerupTable moons;
    PowerupTable giants;
    PowerupTable cages;
    PowerupTable umbrellas;
    PowerupTable clovers;
    PowerupTable notes_up;
    PowerupTable notes_down;
    BirdTable    birds;
    TowerTable   towers;

    PuffTable    puffs;
    SparkTable   sparks;
    ShardTable   shards;
    RingTable    rings;
    FloatTable   floats;

    mu_pcg32 rng;     /* sim RNG: gameplay events only (rain, birds, gust,
                         chaser). Never read by level generation. */
    mu_pcg32 fx_rng;  /* cosmetic RNG: particles, blink, shake. */
    mu_pcg32 lv_rng;  /* level RNG: reseeded from (run_seed, plat_index)
                         before every platform, so platform N is byte-for-byte
                         the same on every phone no matter what gameplay RNG
                         each local player consumed. */
    uint32_t plat_index;
    SaveData save;

    /* LAN race state (mu_net). Preserved across world_reset_seeded so the
       lobby connection survives run (re)starts; cleared by net_stop. */
    mu_net   net;
    uint8_t  net_active;
    uint8_t  net_result;      /* 0 undecided, 1 win, 2 lose */
    uint8_t  net_winner_id;   /* peer id of race winner, 0xFF = undecided */
    uint8_t  net_end_reason;  /* 1 target, 2 opponent died, 3 opponent left,
                                 4 you died, 5 opponent reached target */
    uint32_t net_tick;
    uint8_t  net_diff;            /* host difficulty for this race (layout/shared physics) */
    int32_t  net_target_m;        /* distance limit in alt-m; 0 = limitless */
    int32_t  net_limit_time_s;    /* time limit in seconds; 0 = limitless */
    int32_t  net_limit_dist_m;    /* host lobby setting for distance limit */
    float    net_race_t;          /* seconds elapsed in the current race */
    uint32_t net_local_ip;
    uint64_t net_now_ms;
    uint64_t run_seed;
    uint32_t run_counter;
    float    countdown_t;
    RemotePlayer remotes[NET_MAX_REMOTES];
    uint32_t remote_count;
    char     net_status[64];

#ifdef MUGFX_DIAGNOSTICS
    bool     dbg_open;
    bool     dbg_god;
    float    dbg_fps;
    uint32_t dbg_sim_us;
    float    dbg_refresh_hz;
    float    dbg_margin_ms;
    uint64_t dbg_misses;
    uint32_t dbg_rot_deg;
    bool     dbg_dt_valid;
#endif
} GameWorld;

typedef struct GpuRes {
    ShaderId  vs_screen, fs_sky, vs_sprite, fs_sprite, vs_blob, fs_blob, fs_bloom_pre, fs_comp;
    Pipe      pipe_sky, pipe_sprite, pipe_sprite_add, pipe_blob, pipe_bloom_pre, pipe_comp, pipe_ui;
    Format    swap_fmt;
    Sampler   samp_lin, samp_rep;
    Buffer    quad_idx_buf;
    Buffer    frame_bufs[3];
    uint8_t  *frame_ptrs[3];
    Assets    assets;
    bool      ready;
} GpuRes;

/* ============================================================
 * SMALL INLINE HELPERS & PERSISTENCE
 * ============================================================ */

MU_INLINE bool save_muted(const SaveData *sd) { return (sd->flags & SAVE_FLAG_MUTED) != 0u; }
MU_INLINE bool save_wrap(const SaveData *sd)  { return (sd->flags & SAVE_FLAG_NO_WRAP) == 0u; }
MU_INLINE bool save_tutorial_done(const SaveData *sd) { return (sd->flags & SAVE_FLAG_TUTORIAL_DONE) != 0u; }
MU_INLINE bool save_petals(const SaveData *sd) { return (sd->flags & SAVE_FLAG_NO_PETALS) == 0u; }

MU_INLINE float lerpf(float a, float b, float t) { return a + (b - a) * t; }
MU_INLINE float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

MU_INLINE bool pt_in_rect(float x, float y, Rect r) {
    return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
}

MU_INLINE float rng_f(GameWorld *w) {
    return (float)(mu_pcg32_next_u32(&w->rng) & 0xFFFFFFu) * (1.0f / 16777216.0f);
}

/* Cosmetic draws (particles/blink/shake) use fx_rng so particle counts can
 * never perturb the shared sim sequence between two LAN phones. */
MU_INLINE float rng_fx(GameWorld *w) {
    return (float)(mu_pcg32_next_u32(&w->fx_rng) & 0xFFFFFFu) * (1.0f / 16777216.0f);
}

/* Level-layout draws. The stream is reseeded per platform index, so the
 * layout is a pure function of (run_seed, index): device-local state can
 * change how often this stream is drawn from without moving later tiles. */
MU_INLINE float lv_f(GameWorld *w) {
    return (float)(mu_pcg32_next_u32(&w->lv_rng) & 0xFFFFFFu) * (1.0f / 16777216.0f);
}

MU_INLINE void add_shake(GameWorld *w, float amt) {
    w->shake_mag = fminf(16.0f, w->shake_mag + amt);
}

/* Column view constructors (compile away cleanly, prevent duplication across 4 platform tables) */
MU_INLINE PlatCols cols_solid(SolidPlats *p) {
    return (PlatCols){ p->x, p->y, p->w, p->dip, p->dip_v, p->tilt, p->tilt_v, p->hit_flash, &p->count, CAP_SOLID };
}
MU_INLINE PlatCols cols_moving(MovingPlats *p) {
    return (PlatCols){ p->x, p->y, p->w, p->dip, p->dip_v, p->tilt, p->tilt_v, p->hit_flash, &p->count, CAP_MOVING };
}
MU_INLINE PlatCols cols_spring(SpringPlats *p) {
    return (PlatCols){ p->x, p->y, p->w, p->dip, p->dip_v, p->tilt, p->tilt_v, p->hit_flash, &p->count, CAP_SPRING };
}
MU_INLINE PlatCols cols_crumble(CrumblePlats *p) {
    return (PlatCols){ p->x, p->y, p->w, p->dip, p->dip_v, p->tilt, p->tilt_v, p->hit_flash, &p->count, CAP_CRUMBLE };
}
MU_INLINE PlatCols cols_elev(ElevPlats *p) {
    return (PlatCols){ p->x, p->y, p->w, p->dip, p->dip_v, p->tilt, p->tilt_v, p->hit_flash, &p->count, CAP_ELEV };
}
MU_INLINE PlatCols cols_flip(FlipPlats *p) {
    return (PlatCols){ p->x, p->y, p->w, p->dip, p->dip_v, p->tilt, p->tilt_v, p->hit_flash, &p->count, CAP_FLIP };
}
MU_INLINE PickupCols cols_gems(GemTable *g)       { return (PickupCols){ g->x, g->y, g->bob, &g->count, CAP_GEMS }; }
MU_INLINE PickupCols cols_power(PowerupTable *p) { return (PickupCols){ p->x, p->y, p->bob, &p->count, CAP_POWER }; }

#define KIN_COLS(tbl, cap_val) \
    (KinPartCols){ (tbl)->x, (tbl)->y, (tbl)->vx, (tbl)->vy, (tbl)->rot, (tbl)->vrot, \
                   (tbl)->life, (tbl)->inv_max_life, (tbl)->size, (tbl)->gravity,      \
                   (tbl)->r, (tbl)->g, (tbl)->b, (tbl)->a, (tbl)->variant, &(tbl)->count, (cap_val) }

static int g_start_season = 0;
/* LAN races must agree on the biome too (tile variants and seasonal picks
 * are chosen from it). The host ships its base season with START and every
 * phone uses it until the race UI is left; -1 = use the local save. */
static int g_season_base_override = -1;

MU_INLINE int save_start_season(const SaveData *sd) {
    return (sd->start_season < SEASON_COUNT) ? (int)sd->start_season : 0;
}

static void save_sanitize_totals(SaveTotals *t) {
    mu_bignum_sanitize(&t->score);
    mu_bignum_sanitize(&t->birds);
    mu_bignum_sanitize(&t->gems);
    mu_bignum_sanitize(&t->chilis);
    mu_bignum_sanitize(&t->rescues);
    mu_bignum_sanitize(&t->runs);
    mu_bignum_sanitize(&t->bests);
    mu_bignum_sanitize(&t->coins);
}

static void save_load(struct android_app *native, SaveData *sd) {
    memset(sd, 0, sizeof *sd);
    sd->magic = SAVE_MAGIC;
    char path[512];
    if (MU_UNLIKELY(!app_data_path(native, "bounceup_save.bin", path, sizeof path))) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    SaveData tmp;
    memset(&tmp, 0, sizeof tmp);
    size_t got = fread(&tmp, 1, sizeof tmp, f);
    /* Requires the current layout; SAVE_MAGIC also invalidates old saves. */
    if (got == sizeof tmp && tmp.magic == SAVE_MAGIC && tmp.count <= MAX_HIGHSCORES) {
        *sd = tmp;
    }
    fclose(f);
    save_sanitize_totals(&sd->totals);

    for (uint32_t s = 0; s < COS_SLOT_COUNT; s++) {
        uint8_t it = sd->equipped[s];
        if (it >= COS_ITEM_COUNT || COS_DEFS[it].slot != (CosSlot)s) sd->equipped[s] = COS_NONE;
    }
    /* Veteran saves (pre-tutorial installs) skip the first-run tutorial. */
    if (!save_tutorial_done(sd) && (sd->count > 0u || !mu_bignum_is_zero(&sd->totals.runs))) {
        sd->flags |= SAVE_FLAG_TUTORIAL_DONE;
    }
    sd->tint_owned |= 1u; /* cream tint (0) is always owned */
    if (sd->mochi_tint > 3u || !(sd->tint_owned & (1u << sd->mochi_tint))) sd->mochi_tint = 0;
    sd->char_owned |= 1u; /* Sprout Mochi (0) is always owned */
    sd->char_owned_mask |= 1ull | (uint64_t)(sd->char_owned & 0x7fu);
    if (sd->char_eq >= CHAR_COUNT || !(sd->char_owned_mask & (1ull << sd->char_eq))) sd->char_eq = 0;
    if (sd->max_lives_up > 3u) sd->max_lives_up = 3u;
    if (sd->btn_opacity < 20u || sd->btn_opacity > 90u) sd->btn_opacity = 50u;
    if (sd->btn_lift > 3u) sd->btn_lift = 0u;
    if (!(sd->flags & SAVE_FLAG_HAS_START_SEASON) || sd->start_season >= SEASON_COUNT)
        sd->start_season = 0u;
    g_start_season = (int)sd->start_season;
    for (uint32_t s = 0; s < COS_SLOT_COUNT; s++) {
        uint8_t ge = sd->gen_equipped[s];
        if (ge > GEN_COS_COUNT) sd->gen_equipped[s] = 0u;
    }
}

MU_INLINE bool    save_cos_owned(const SaveData *sd, int idx) {
    return idx >= 0 && idx < GEN_COS_COUNT && (sd->cos_owned_bits[idx >> 5] & (1u << (idx & 31))) != 0u;
}
MU_INLINE void    save_cos_grant(SaveData *sd, int idx) {
    if (idx >= 0 && idx < GEN_COS_COUNT) sd->cos_owned_bits[idx >> 5] |= (1u << (idx & 31));
}

#define DIFF_NORMAL 0u
#define DIFF_CHILL  1u
#define DIFF_HARD   2u

typedef struct DiffParams {
    float gap_mul;
    float width_mul;
    float speed_mul;
    float mon_mul;
    float score_mul;
    float chaser_m;
    int32_t extra_lives;
} DiffParams;

MU_INLINE uint8_t save_difficulty(const SaveData *sd) {
    return (sd->difficulty <= DIFF_HARD) ? sd->difficulty : DIFF_NORMAL;
}
MU_INLINE const char *diff_name(uint8_t d) {
    return (d == DIFF_CHILL) ? "CHILL" : (d == DIFF_HARD) ? "HARD" : "NORMAL";
}
MU_INLINE DiffParams diff_params_for(uint8_t d) {
    if (d == DIFF_CHILL) return (DiffParams){ 0.88f, 1.12f, 0.76f, 0.65f, 1.00f, 2200.0f, 1 };
    if (d == DIFF_HARD)  return (DiffParams){ 1.08f, 0.90f, 1.24f, 1.45f, 1.25f,  800.0f, 0 };
    return (DiffParams){ 1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1400.0f, 0 };
}
MU_INLINE DiffParams diff_params(const GameWorld *w) {
    return diff_params_for(save_difficulty(&w->save));
}
/* Level layout must match on every phone: in a LAN race the host's
   difficulty wins, so gap/width/moving-platform speed are shared. */
MU_INLINE DiffParams level_diff_params(const GameWorld *w) {
    uint8_t d = (w->net_active && w->net_diff <= DIFF_HARD) ? w->net_diff
                                                            : save_difficulty(&w->save);
    return diff_params_for(d);
}
MU_INLINE bool    save_btn_ctrl(const SaveData *sd)  { return (sd->flags & SAVE_FLAG_BTN_CTRL) != 0u; }
MU_INLINE bool    save_jump_helper(const SaveData *sd) { return (sd->flags & SAVE_FLAG_JUMP_HELPER) != 0u; }
MU_INLINE float   save_btn_alpha(const SaveData *sd) { return (float)(sd->btn_opacity ? sd->btn_opacity : 50u) * 0.01f; }
MU_INLINE uint8_t save_btn_lift(const SaveData *sd)  { return (sd->btn_lift <= 3u) ? sd->btn_lift : 0u; }
MU_INLINE const char *btn_lift_name(uint8_t lift) {
    static const char *const names[4] = { "LOW", "MID", "HIGH", "TOP" };
    return names[lift <= 3u ? lift : 0u];
}
MU_INLINE int32_t world_max_lives(const GameWorld *w){
    return MAX_LIVES_BASE + (int32_t)w->save.max_lives_up + (save_difficulty(&w->save) == DIFF_CHILL ? 1 : 0);
}

MU_NOINLINE __attribute__((cold))
static void save_write(struct android_app *native, const SaveData *sd) {
    char path[512];
    if (MU_UNLIKELY(!app_data_path(native, "bounceup_save.bin", path, sizeof path))) return;
    FILE *f = fopen(path, "wb");
    if (MU_UNLIKELY(!f)) return;
    fwrite(sd, sizeof *sd, 1, f);
    fclose(f);
}

static void save_record_score(struct android_app *native, SaveData *sd, int32_t score, int32_t alt_m, bool *out_new_best) {
    int32_t prev_best = (sd->count > 0) ? sd->scores[0].score : 0;
    *out_new_best = (score > prev_best && score > 0);
    if (score <= 0) return;

    HighScore list[MAX_HIGHSCORES + 1u];
    uint32_t n = MU_MIN(sd->count, MAX_HIGHSCORES);
    for (uint32_t i = 0; i < n; i++) list[i] = sd->scores[i];
    list[n++] = (HighScore){ .score = score, .alt_m = alt_m };

    for (uint32_t i = 0; i < n; i++) {
        for (uint32_t j = i + 1; j < n; j++) {
            if (list[j].score > list[i].score) MU_SWAP(HighScore, list[i], list[j]);
        }
    }
    sd->count = MU_MIN(n, MAX_HIGHSCORES);
    for (uint32_t i = 0; i < sd->count; i++) sd->scores[i] = list[i];
    save_write(native, sd);
}

/* ============================================================
 * COSMETIC UNLOCKS & EQUIP CYCLING
 * ============================================================ */

MU_INLINE bool cosmetic_is_unlocked(const SaveData *sd, CosItem it) {
#ifdef MUGFX_DIAGNOSTICS
    (void)sd;
    return it > COS_NONE && it < COS_ITEM_COUNT;
#else
    return it > COS_NONE && it < COS_ITEM_COUNT &&
           (sd->unlocked & (1u << ((uint32_t)it - 1u))) != 0u;
#endif
}

static int32_t bignum_i32_sat(const mu_bignum *a) {
    uint64_t v = 0u;
    if (!mu_bignum_to_u64(a, &v) || v > (uint64_t)INT32_MAX) return INT32_MAX;
    return (int32_t)v;
}

static int32_t bignum_i32_plus_run(const mu_bignum *a, int32_t run) {
    int64_t v = (int64_t)bignum_i32_sat(a) + (int64_t)MU_MAX(run, 0);
    return v > INT32_MAX ? INT32_MAX : (int32_t)v;
}

static int32_t cosmetic_stat_now(const GameWorld *w, CosStat st) {
    switch (st) {
        case COS_STAT_ALT_RUN:      return (int32_t)(w->max_height / 10.0f);
        case COS_STAT_GEMS_TOTAL:   return bignum_i32_plus_run(&w->save.totals.gems, w->run_gems);
        case COS_STAT_CHILIS_TOTAL: return bignum_i32_plus_run(&w->save.totals.chilis, w->run_chilis);
        case COS_STAT_RUNS:         return bignum_i32_sat(&w->save.totals.runs);
        case COS_STAT_RESCUES:      return bignum_i32_plus_run(&w->save.totals.rescues, w->run_rescues);
        case COS_STAT_GEMS_RUN:     return w->run_gems;
        case COS_STAT_BESTS:        return bignum_i32_sat(&w->save.totals.bests);
        default:                    return 0;
    }
}

static uint32_t cosmetic_check_unlocks(GameWorld *w, struct android_app *native) {
    uint32_t newly = 0u;
    for (uint32_t i = (uint32_t)COS_NONE + 1u; i < (uint32_t)COS_ITEM_COUNT; i++) {
        if (cosmetic_is_unlocked(&w->save, (CosItem)i)) continue;
        if (cosmetic_stat_now(w, COS_DEFS[i].stat) < COS_DEFS[i].goal) continue;

        w->save.unlocked |= 1u << (i - 1u);
        newly |= 1u << (i - 1u);
        if (w->mode == MODE_GAMEOVER) {
            if (w->unlock_note[0] == '\0') {
                snprintf(w->unlock_note, sizeof w->unlock_note, "NEW: %s", COS_DEFS[i].label);
            }
        } else if (w->banner_t < 0.25f) {
            w->banner_t = 2.2f;
            w->banner_kind = 0;
            snprintf(w->banner_text, sizeof w->banner_text, "UNLOCKED %s", COS_DEFS[i].label);
        }
    }
    if (newly != 0u) save_write(native, &w->save);
    return newly;
}

static void cosmetic_commit_run(GameWorld *w, struct android_app *native) {
    if (w->is_new_best) (void)mu_bignum_add_u64(&w->save.totals.bests, 1u);
    (void)mu_bignum_add_u64(&w->save.totals.runs, 1u);
    (void)mu_bignum_add_u64(&w->save.totals.gems, (uint64_t)MU_MAX(w->run_gems, 0));
    (void)mu_bignum_add_u64(&w->save.totals.chilis, (uint64_t)MU_MAX(w->run_chilis, 0));
    (void)mu_bignum_add_u64(&w->save.totals.rescues, (uint64_t)MU_MAX(w->run_rescues, 0));
    (void)mu_bignum_add_u64(&w->save.totals.coins, (uint64_t)MU_MAX(w->run_coins, 0));
    (void)mu_bignum_add_u64(&w->save.totals.score, (uint64_t)MU_MAX(w->score, 0));
    w->save.coins += (uint32_t)MU_MAX(w->run_coins, 0);
    w->run_coins = 0;
    w->run_gems = 0; w->run_chilis = 0; w->run_rescues = 0;
    save_write(native, &w->save);
    (void)cosmetic_check_unlocks(w, native);
}

static void cosmetic_cycle(GameWorld *w, CosSlot slot, struct android_app *native) {
    const uint8_t *items = COS_SLOT_ITEMS[slot];
    uint32_t n = COS_SLOT_COUNTS[slot];
    uint32_t cur = 0u;
    for (uint32_t i = 0; i < n; i++) {
        if (items[i] == w->save.equipped[slot]) { cur = i; break; }
    }
    for (uint32_t k = 1; k < n; k++) {
        uint8_t cand = items[(cur + k) % n];
        if (cand == COS_NONE || cosmetic_is_unlocked(&w->save, (CosItem)cand)) {
            w->save.equipped[slot] = cand;
            save_write(native, &w->save);
            return;
        }
    }
}

static uint32_t cosmetic_unlocked_count(const SaveData *sd, CosSlot slot) {
    uint32_t n = COS_SLOT_COUNTS[slot], c = 0u;
    for (uint32_t i = 1; i < n; i++) {
        if (cosmetic_is_unlocked(sd, (CosItem)COS_SLOT_ITEMS[slot][i])) c++;
    }
    return c;
}

static uint32_t cosmetic_equipped_pos(const SaveData *sd, CosSlot slot) {
    uint8_t cur = sd->equipped[slot];
    uint32_t n = COS_SLOT_COUNTS[slot], c = 0u;
    for (uint32_t i = 0; i < n; i++) {
        uint8_t it = COS_SLOT_ITEMS[slot][i];
        if (it == COS_NONE || cosmetic_is_unlocked(sd, (CosItem)it)) {
            c++;
            if (it == cur) return c;
        }
    }
    return 0u;
}

/* ============================================================
 * ASSETS & PIPELINES (Straight-line init, zero error ladders)
 * ============================================================ */

static bool load_assets(AndroidApp *app, Assets *as) {
    memset(as, 0, sizeof *as);
    assets_set_android_manager(app->native->activity->assetManager);

    as->atlas_img = upload_texture(app->gpu, NULL, "art/atlas.png", NULL, NULL, NULL);
    as->paper_img = upload_texture(app->gpu, NULL, "art/paper.png", NULL, NULL, NULL);
    as->font_img  = upload_texture(app->gpu, NULL, "art/font.png",  NULL, NULL, NULL);
    if (MU_UNLIKELY(!HANDLE_VALID(as->atlas_img) || !HANDLE_VALID(as->paper_img) || !HANDLE_VALID(as->font_img))) {
        app_fallback(app, "ART LOAD FAILED", "Could not decode game textures from APK assets.");
        return false;
    }

    DataSpan at = app_asset_required(app->native, "art/atlas.txt");
    if (MU_UNLIKELY(!at.data)) return false;
    bool atlas_ok = mu_atlas_parse(&as->atlas, at.data, at.size);
    app_asset_free(at);
    if (MU_UNLIKELY(!atlas_ok)) return false;

    static const char *const SPR_NAMES[SPR_COUNT] = {
        [SPR_SOLID_A]       = "plat_solid_a",
        [SPR_SOLID_B]       = "plat_solid_b",
        [SPR_MOVING]        = "plat_moving",
        [SPR_CRUMBLE]       = "plat_crumble",
        [SPR_SPRING]        = "plat_spring",
        [SPR_COIL]          = "spring_coil",
        [SPR_SCAP]          = "spring_cap",
        [SPR_SPROUT]        = "sprout_leaf",
        [SPR_GEM]           = "gem",
        [SPR_CHILI]         = "pickup_chili",
        [SPR_PSHIELD]       = "pickup_shield",
        [SPR_BUBBLE]        = "shield_bubble",
        [SPR_HEART]         = "ico_heart",
        [SPR_HEART0]        = "ico_heart_empty",
        [SPR_GLOW]          = "soft_glow",
        [SPR_PUFF]          = "puff",
        [SPR_SPARK]         = "spark",
        [SPR_RING]          = "ring",
        [SPR_SHARD_A]       = "shard_a",
        [SPR_SHARD_B]       = "shard_b",
        [SPR_EYE_OPEN]      = "eye_open",
        [SPR_EYE_ANGRY]     = "eye_angry",
        [SPR_EYE_BLINK]     = "eye_blink",
        [SPR_EYE_HAPPY]     = "eye_happy",
        [SPR_EYE_EFFORT]    = "eye_effort",
        [SPR_CHEEK]         = "cheek",
        [SPR_MOUTH_O]       = "mouth_o",
        [SPR_MOUTH_SMILE]   = "mouth_smile",
        [SPR_ICO_SOUND_ON]  = "ico_sound_on",
        [SPR_ICO_SOUND_OFF] = "ico_sound_off",
        [SPR_ICO_PAUSE]     = "ico_pause",
        [SPR_ICO_PLAY]      = "ico_play",
        [SPR_ICO_BTN_L]     = "ico_btn_l",
        [SPR_ICO_BTN_R]     = "ico_btn_r",
        [SPR_COS_SCARF]     = "cos_scarf",
        [SPR_COS_GOGGLES]   = "cos_goggles",
        [SPR_COS_WIZHAT]    = "cos_wizhat",
        [SPR_COS_FLOWER]    = "cos_flower",
        [SPR_COS_EARMUFFS]  = "cos_earmuffs",
        [SPR_COS_HALO]      = "cos_halo",
        [SPR_COS_WING_R]    = "cos_wing_r",
        [SPR_COS_WING_L]    = "cos_wing_l",
        [SPR_COS_BFLY]      = "cos_bfly",
        [SPR_COS_BACKPACK]  = "cos_backpack",
        [SPR_COS_STRAW]     = "cos_strawhat",
        [SPR_COS_BEANIE]    = "cos_beanie",
        [SPR_COS_CAPE]      = "cos_cape",
        [SPR_COS_CROWN]     = "cos_crown",
        [SPR_COS_RIBBON]    = "cos_ribbon",
        [SPR_PLAT_BLOSSOM]     = "plat_blossom",
        [SPR_PLAT_BLOSSOM_B]   = "plat_blossom_b",
        [SPR_PLAT_RAINY_A]     = "plat_rainy_a",
        [SPR_PLAT_RAINY_B]     = "plat_rainy_b",
        [SPR_PLAT_MONSOON]     = "plat_monsoon",
        [SPR_PLAT_CANOPY]      = "plat_canopy",
        [SPR_PLAT_DESERT]      = "plat_desert",
        [SPR_PLAT_DESERT_B]    = "plat_desert_b",
        [SPR_PLAT_SUNFLOWER_A] = "plat_sunflower_a",
        [SPR_PLAT_SUNFLOWER_B] = "plat_sunflower_b",
        [SPR_PLAT_BAMBOO_A]    = "plat_bamboo_a",
        [SPR_PLAT_BAMBOO_B]    = "plat_bamboo_b",
        [SPR_PLAT_LAV_A]       = "plat_lav_a",
        [SPR_PLAT_LAV_B]       = "plat_lav_b",
        [SPR_PLAT_CORAL_A]     = "plat_coral_a",
        [SPR_PLAT_CORAL_B]     = "plat_coral_b",
        [SPR_PLAT_AUTUMN]      = "plat_autumn",
        [SPR_PLAT_AUTUMN_B]    = "plat_autumn_b",
        [SPR_PLAT_LANTERN_A]   = "plat_lantern_a",
        [SPR_PLAT_LANTERN_B]   = "plat_lantern_b",
        [SPR_PLAT_CAVERN_A]    = "plat_cavern_a",
        [SPR_PLAT_CAVERN_B]    = "plat_cavern_b",
        [SPR_PLAT_CANDY_A]     = "plat_candy_a",
        [SPR_PLAT_CANDY_B]     = "plat_candy_b",
        [SPR_PLAT_SNOW]        = "plat_snow",
        [SPR_PLAT_FROST]       = "plat_frost",
        [SPR_PLAT_EMBER_A]     = "plat_ember_a",
        [SPR_PLAT_EMBER_B]     = "plat_ember_b",
        [SPR_PLAT_SHRINE_A]    = "plat_shrine_a",
        [SPR_PLAT_SHRINE_B]    = "plat_shrine_b",
        [SPR_PLAT_CELESTIAL]   = "plat_celestial",
        [SPR_PLAT_CRYSTAL]     = "plat_crystal",
        [SPR_PLAT_BUD_CLOSED]  = "plat_bud_closed",
        [SPR_PLAT_BUD_OPEN]    = "plat_bud_open",
        [SPR_PLAT_RAINBOW]     = "plat_rainbow",
        [SPR_PLAT_CANDYW_A]    = "plat_candyw_a",
        [SPR_PLAT_CANDYW_B]    = "plat_candyw_b",
        [SPR_PLAT_UNDERWATER_A] = "plat_underwater_a",
        [SPR_PLAT_UNDERWATER_B] = "plat_underwater_b",
        [SPR_PLAT_COTTON_A]    = "plat_cotton_a",
        [SPR_PLAT_COTTON_B]    = "plat_cotton_b",
        [SPR_PLAT_NOCTURNE_A]  = "plat_nocturne_a",
        [SPR_PLAT_NOCTURNE_B]  = "plat_nocturne_b",
        [SPR_PLAT_SHROOM_A]    = "plat_shroom_a",
        [SPR_PLAT_SHROOM_B]    = "plat_shroom_b",
        [SPR_BG_SHROOM_FAR]    = "bg_shroom_far",
        [SPR_BG_SHROOM_HERO]   = "bg_shroom_hero",
        [SPR_DECO_SHROOM]      = "deco_shroom",
        [SPR_DECO_FERN]        = "deco_fern",
        [SPR_NIGHT_TOWER_A]    = "night_tower_a",
        [SPR_NIGHT_TOWER_B]    = "night_tower_b",
        [SPR_NIGHT_LAMP]       = "night_lamp",
        [SPR_NIGHT_FIREFLY]    = "night_firefly",
        [SPR_NIGHT_PETAL]      = "night_petal",
        [SPR_PLAT_PHASE]       = "plat_phase",
        [SPR_PLAT_PHASE_GHOST] = "plat_phase_ghost",
        [SPR_PLAT_ELEV]        = "plat_elev",
        [SPR_STAR_BUMPER]      = "star_bumper",
        [SPR_MAGNET]           = "pickup_magnet",
        [SPR_COIN]             = "pickup_coin",
        [SPR_PICKUP_GIANT]     = "pickup_giant",
        [SPR_PICKUP_UMBRELLA]  = "pickup_umbrella",
        [SPR_UMBRELLA_OPEN]    = "umbrella_open",
        [SPR_PICKUP_CLOVER]    = "pickup_clover",
        [SPR_PICKUP_NOTE_UP]   = "pickup_note_up",
        [SPR_PICKUP_NOTE_DOWN] = "pickup_note_down",
        [SPR_BIRD_CAGE]        = "bird_cage",
        [SPR_SONGBIRD]         = "songbird",
        [SPR_SONGBIRD_GOLD]    = "songbird_gold",
        [SPR_SONGBIRD_ROSE]    = "songbird_rose",
        [SPR_SONGBIRD_MINT]    = "songbird_mint",
        [SPR_SONGBIRD_VIOLET]  = "songbird_violet",
        [SPR_SONGBIRD_CORAL]   = "songbird_coral",
        [SPR_SONGBIRD_SNOW]    = "songbird_snow",
        [SPR_SONGBIRD_MIDNIGHT] = "songbird_midnight",
        [SPR_CRITTER_BUNNY]    = "critter_bunny",
        [SPR_CRITTER_KITTY]    = "critter_kitty",
        [SPR_CRITTER_PUPPY]    = "critter_puppy",
        [SPR_CRITTER_PANDA]    = "critter_panda",
        [SPR_CRITTER_FOX]      = "critter_fox",
        [SPR_CRITTER_FROG]     = "critter_frog",
        [SPR_CRITTER_OWL]      = "critter_owl",
        [SPR_CRITTER_STAR]     = "critter_star",
        [SPR_CRITTER_PENGUIN]  = "critter_penguin",
        [SPR_CRITTER_KOALA]    = "critter_koala",
        [SPR_CRITTER_BEAR]     = "critter_bear",
        [SPR_CRITTER_DUCK]     = "critter_duck",
        [SPR_CRITTER_AXOLOTL]  = "critter_axolotl",
        [SPR_CRITTER_UNICORN]  = "critter_unicorn",
        [SPR_CRITTER_FAIRY]    = "critter_fairy",
        [SPR_CRITTER_ASTRONAUT] = "critter_astronaut",
        [SPR_ENEMY_CHASER]     = "enemy_chaser",
        [SPR_HAZARD_SHARD]     = "hazard_shard",
        [SPR_CHEST]            = "treasure_chest",
        [SPR_PORTAL]           = "portal_disc",
        [SPR_GUST]             = "gust_swirl",
        [SPR_MOON]             = "moon_token",
        [SPR_PLAT_BELL]        = "plat_bell",
        [SPR_PLAT_CONVEYOR]    = "plat_conveyor",
        [SPR_PLAT_WIND]        = "plat_wind",
        [SPR_PLAT_WARP]        = "plat_warp",
        [SPR_PLAT_GLASS_A]     = "plat_glass_a",
        [SPR_PLAT_GLASS_B]     = "plat_glass_b",
        [SPR_MON_SLIME]        = "mon_slime",
        [SPR_MON_URCHIN]       = "mon_urchin",
        [SPR_MON_SWOOPER]      = "mon_swooper",
        [SPR_MON_BOMBER]       = "mon_bomber",
        [SPR_MON_CHARGER]      = "mon_charger",
    };
    if (MU_UNLIKELY(!mu_atlas_resolve(&as->atlas, SPR_NAMES, as->spr, SPR_COUNT))) {
        LOGW(TAG, "one or more sprites missing from art/atlas.txt");
    }
    mu_atlas_resolve(&as->atlas, GEN_CHAR_SPR, as->char_spr, CHAR_COUNT);
    mu_atlas_resolve(&as->atlas, GEN_COS_SPR,  as->cos_spr,  GEN_COS_COUNT);

    DataSpan ft = app_asset_required(app->native, "art/font.txt");
    if (MU_UNLIKELY(!ft.data)) return false;
    bool font_ok = mu_font_parse(&as->font, ft.data, ft.size);
    app_asset_free(ft);
    return atlas_ok && font_ok;
}

static DrawState make_draw_state(uint8_t blend) {
    return (DrawState){
        .samples       = SC_1,
        .blend         = blend,
        .depth_compare = CMP_NONE,
        .depth_write   = 0,
        .cull          = CULL_NONE,
        .topology      = TOPO_TRI,
        .write_mask    = 0xFu,
    };
}

static void init_gpu_res(AndroidApp *app, GpuRes *res) {
    memset(res, 0, sizeof *res);
    Gpu *g = app->gpu;

    res->vs_screen    = shader_load(g, &(ShaderDesc){ .code = { vs_screen_spv,    sizeof vs_screen_spv },    .entry = "vs_screen",    .stage = STAGE_VERTEX });
    res->fs_sky       = shader_load(g, &(ShaderDesc){ .code = { fs_sky_spv,       sizeof fs_sky_spv },       .entry = "fs_sky",       .stage = STAGE_FRAGMENT });
    res->vs_sprite    = shader_load(g, &(ShaderDesc){ .code = { vs_sprite_spv,    sizeof vs_sprite_spv },    .entry = "vs_sprite",    .stage = STAGE_VERTEX });
    res->fs_sprite    = shader_load(g, &(ShaderDesc){ .code = { fs_sprite_spv,    sizeof fs_sprite_spv },    .entry = "fs_sprite",    .stage = STAGE_FRAGMENT });
    res->vs_blob      = shader_load(g, &(ShaderDesc){ .code = { vs_blob_spv,      sizeof vs_blob_spv },      .entry = "vs_blob",      .stage = STAGE_VERTEX });
    res->fs_blob      = shader_load(g, &(ShaderDesc){ .code = { fs_blob_spv,      sizeof fs_blob_spv },      .entry = "fs_blob",      .stage = STAGE_FRAGMENT });
    res->fs_bloom_pre = shader_load(g, &(ShaderDesc){ .code = { fs_bloom_pre_spv, sizeof fs_bloom_pre_spv }, .entry = "fs_bloom_pre", .stage = STAGE_FRAGMENT });
    res->fs_comp      = shader_load(g, &(ShaderDesc){ .code = { fs_composite_spv, sizeof fs_composite_spv }, .entry = "fs_composite", .stage = STAGE_FRAGMENT });

    res->samp_lin = sampler_linear_clamp(g);
    res->samp_rep = sampler_linear_repeat(g);

    size_t fbuf_sz = 256u + MAX_SPRITE_VERTS * sizeof(SpriteVert) + MAX_BLOB_VERTS * sizeof(BlobVert);
    for (uint32_t i = 0; i < 3u; i++) {
        res->frame_bufs[i] = buffer_create(g, &(BufferDesc){
            .name         = "frame_buf",
            .size         = fbuf_sz,
            .usage        = BUF_UNIFORM | BUF_VERTEX | BUF_DEVICE,
            .host_visible = true,
        });
        res->frame_ptrs[i] = (uint8_t *)buffer_info(g, res->frame_bufs[i]).mapped;
    }

    uint16_t *idx = malloc(MAX_QUAD_INDICES * sizeof(uint16_t));
    for (uint32_t i = 0; i < MAX_SPRITE_VERTS / 4u; i++) {
        uint16_t b = (uint16_t)(i * 4u);
        idx[i * 6u + 0u] = b + 0u;
        idx[i * 6u + 1u] = b + 1u;
        idx[i * 6u + 2u] = b + 2u;
        idx[i * 6u + 3u] = b + 2u;
        idx[i * 6u + 4u] = b + 1u;
        idx[i * 6u + 5u] = b + 3u;
    }
    res->quad_idx_buf = buffer_create(g, &(BufferDesc){
        .name  = "quad_idx",
        .size  = MAX_QUAD_INDICES * sizeof(uint16_t),
        .usage = BUF_INDEX | BUF_XFER_DST,
    });
    Upload *u = upload_begin(g);
    upload_buffer(u, RANGE(res->quad_idx_buf, MAX_QUAD_INDICES * sizeof(uint16_t)),
                  (DataSpan){ idx, MAX_QUAD_INDICES * sizeof(uint16_t) });
    upload_end(g, u);
    free(idx);

    if (MU_UNLIKELY(!load_assets(app, &res->assets))) return;

    PassFormat scene_fmt = { .color_count = 1, .colors = { FMT_RGBA8_UNORM } };
    DrawState st_opaque  = make_draw_state(BLEND_OPAQUE);
    DrawState st_premul  = make_draw_state(BLEND_PREMUL);
    DrawState st_add     = make_draw_state(BLEND_ADD);

    VertexLayout sprite_layout = {
        .strides = { sizeof(SpriteVert), 0 },
        .attribs = {
            { .location = 0, .binding = 0, .offset = (uint16_t)offsetof(SpriteVert, pos_uv), .format = ATTR_FLOAT32x4 },
            { .location = 1, .binding = 0, .offset = (uint16_t)offsetof(SpriteVert, color),  .format = ATTR_FLOAT32x4 },
            { .location = 2, .binding = 0, .offset = (uint16_t)offsetof(SpriteVert, fx),     .format = ATTR_FLOAT32x4 },
            { .location = 3, .binding = 0, .offset = (uint16_t)offsetof(SpriteVert, extra),  .format = ATTR_FLOAT32x4 },
        },
        .attrib_count = 4,
    };

    VertexLayout blob_layout = {
        .strides = { sizeof(BlobVert), 0 },
        .attribs = {
            { .location = 0, .binding = 0, .offset = (uint16_t)offsetof(BlobVert, pos_uv),  .format = ATTR_FLOAT32x4 },
            { .location = 1, .binding = 0, .offset = (uint16_t)offsetof(BlobVert, g_mode),  .format = ATTR_FLOAT32x4 },
            { .location = 2, .binding = 0, .offset = (uint16_t)offsetof(BlobVert, col_top), .format = ATTR_FLOAT32x4 },
            { .location = 3, .binding = 0, .offset = (uint16_t)offsetof(BlobVert, col_bot), .format = ATTR_FLOAT32x4 },
        },
        .attrib_count = 4,
    };

    res->pipe_sky = pipe_create(g, &(PipeDesc){
        .name = "sky", .vertex = res->vs_screen, .fragment = res->fs_sky,
        .state = st_opaque, .format = scene_fmt,
    });
    res->pipe_sprite = pipe_create(g, &(PipeDesc){
        .name = "sprite", .vertex = res->vs_sprite, .fragment = res->fs_sprite,
        .state = st_premul, .format = scene_fmt, .vertex_layout = sprite_layout,
    });
    res->pipe_sprite_add = pipe_create(g, &(PipeDesc){
        .name = "sprite_add", .vertex = res->vs_sprite, .fragment = res->fs_sprite,
        .state = st_add, .format = scene_fmt, .vertex_layout = sprite_layout,
    });
    res->pipe_blob = pipe_create(g, &(PipeDesc){
        .name = "blob", .vertex = res->vs_blob, .fragment = res->fs_blob,
        .state = st_premul, .format = scene_fmt, .vertex_layout = blob_layout,
    });
    res->pipe_bloom_pre = pipe_create(g, &(PipeDesc){
        .name = "bloom_pre", .vertex = res->vs_screen, .fragment = res->fs_bloom_pre,
        .state = st_opaque, .format = scene_fmt,
    });

    res->swap_fmt = FMT_NONE;
    res->ready = true;
}

static void ensure_swap_pipes(Gpu *g, GpuRes *res, Format ffmt) {
    if (MU_LIKELY(res->swap_fmt == ffmt)) return;
    if (HANDLE_VALID(res->pipe_comp)) pipe_destroy(g, res->pipe_comp);
    if (HANDLE_VALID(res->pipe_ui))   pipe_destroy(g, res->pipe_ui);

    PassFormat swap_pf = { .color_count = 1, .colors = { ffmt } };
    DrawState st_opaque = make_draw_state(BLEND_OPAQUE);
    DrawState st_premul = make_draw_state(BLEND_PREMUL);

    VertexLayout sprite_layout = {
        .strides = { sizeof(SpriteVert), 0 },
        .attribs = {
            { .location = 0, .binding = 0, .offset = (uint16_t)offsetof(SpriteVert, pos_uv), .format = ATTR_FLOAT32x4 },
            { .location = 1, .binding = 0, .offset = (uint16_t)offsetof(SpriteVert, color),  .format = ATTR_FLOAT32x4 },
            { .location = 2, .binding = 0, .offset = (uint16_t)offsetof(SpriteVert, fx),     .format = ATTR_FLOAT32x4 },
            { .location = 3, .binding = 0, .offset = (uint16_t)offsetof(SpriteVert, extra),  .format = ATTR_FLOAT32x4 },
        },
        .attrib_count = 4,
    };

    res->pipe_comp = pipe_create(g, &(PipeDesc){
        .name = "comp", .vertex = res->vs_screen, .fragment = res->fs_comp,
        .state = st_opaque, .format = swap_pf,
    });
    res->pipe_ui = pipe_create(g, &(PipeDesc){
        .name = "ui", .vertex = res->vs_sprite, .fragment = res->fs_sprite,
        .state = st_premul, .format = swap_pf, .vertex_layout = sprite_layout,
    });
    res->swap_fmt = ffmt;
}

/* ============================================================
 * SOA TABLE INSERT / SWAP-REMOVE KERNELS
 * ============================================================ */

static uint32_t plat_push(PlatCols cols, float x, float y, float w) {
    uint32_t i = *cols.count;
    if (MU_UNLIKELY(i >= cols.cap)) return UINT32_MAX;
    cols.x[i] = x; cols.y[i] = y; cols.w[i] = w;
    cols.dip[i] = 0.0f; cols.dip_v[i] = 0.0f;
    cols.tilt[i] = 0.0f; cols.tilt_v[i] = 0.0f;
    cols.hit_flash[i] = 0.0f;
    *cols.count = i + 1u;
    return i;
}

/* variant: -1 = random moss (0/1); 2 snow, 3 frost, 4 phase, 5 crystal, 6 chevron */
static void add_solid_v(GameWorld *w, float x, float y, float width, int variant) {
    /* Draw before the insert: a full table must not shorten the stream. */
    uint8_t v     = (variant >= 0) ? (uint8_t)variant : (uint8_t)(mu_pcg32_next_u32(&w->lv_rng) & 1u);
    float   phase = lv_f(w) * 3.15f;
    uint32_t i = plat_push(cols_solid(&w->solid), x, y, width);
    if (i != UINT32_MAX) {
        w->solid.variant[i] = v;
        w->solid.base_y[i] = y;
        w->solid.phase[i]  = phase;
    }
}

static void add_solid(GameWorld *w, float x, float y, float width) {
    add_solid_v(w, x, y, width, -1);
}

static void add_moving(GameWorld *w, float x, float y, float width) {
    float hgt = -y;
    float d1  = clampf(hgt / 25000.0f, 0.0f, 1.0f);
    float d2  = clampf((hgt - 25000.0f) / 125000.0f, 0.0f, 1.0f);
    float asc = (hgt > 25000.0f) ? fminf(24.0f, 1.0f + (hgt - 25000.0f) / 50000.0f) : 0.0f;
    float dir = (lv_f(w) < 0.5f) ? -1.0f : 1.0f;
    float spd = (58.0f + 72.0f * lv_f(w)) * (1.0f + 0.25f * d1 + 1.8f * d2) * (1.0f + asc * 0.07f) * level_diff_params(w).speed_mul;
    uint32_t i = plat_push(cols_moving(&w->moving), x, y, width);
    if (i != UINT32_MAX) {
        w->moving.dir[i]   = dir;
        w->moving.speed[i] = spd;
    }
}

static void add_spring_v(GameWorld *w, float x, float y, float width, uint8_t variant) {
    uint32_t i = plat_push(cols_spring(&w->spring), x, y, width);
    if (i != UINT32_MAX) {
        w->spring.anim[i]    = 0.0f;
        w->spring.variant[i] = variant;
    }
}

static void add_elev(GameWorld *w, float x, float y, float width) {
    float asc2 = (-y > 20000.0f) ? fminf(24.0f, 1.0f + (-y - 20000.0f) / 50000.0f) : 0.0f;
    float phase = lv_f(w) * 6.283f;
    float speed = (1.1f + lv_f(w) * 0.7f) * (1.0f + asc2 * 0.05f);
    uint32_t i = plat_push(cols_elev(&w->elev), x, y, width);
    if (i == UINT32_MAX) return;
    w->elev.base_y[i] = y;
    w->elev.phase[i]  = phase;
    w->elev.amp[i]    = fminf(58.0f, 38.0f + asc2 * 1.5f);
    w->elev.speed[i]  = speed;
}

static void add_flip(GameWorld *w, float x, float y, float width) {
    float phase = lv_f(w) * 4.0f;
    uint32_t i = plat_push(cols_flip(&w->flip), x, y, width);
    if (i == UINT32_MAX) return;
    w->flip.base_y[i] = y;
    w->flip.phase[i]  = phase;
}

static void add_crumble(GameWorld *w, float x, float y, float width) {
    (void)plat_push(cols_crumble(&w->crumble), x, y, width);
}

static void add_monster(GameWorld *w, uint8_t kind, float x, float y, float range, float vx) {
    float ph = lv_f(w) * 6.283f;
    uint32_t i = w->monsters.count;
    if (MU_UNLIKELY(i >= CAP_MONSTERS)) return;
    w->monsters.x[i]      = x;
    w->monsters.y[i]      = y;
    w->monsters.base_x[i] = x;
    w->monsters.base_y[i] = y;
    w->monsters.vx[i]     = vx;
    w->monsters.phase[i]  = ph;
    w->monsters.range[i]  = range;
    w->monsters.kind[i]   = kind;
    w->monsters.count     = i + 1u;
}

static void add_rune(GameWorld *w, uint8_t kind, uint8_t step, uint16_t group, float x, float y) {
    float bob = lv_f(w) * 6.283f;
    uint32_t i = w->runes.count;
    if (MU_UNLIKELY(i >= CAP_RUNES)) return;
    w->runes.x[i]     = x;
    w->runes.y[i]     = y;
    w->runes.bob[i]   = bob;
    w->runes.kind[i]  = kind;
    w->runes.step[i]  = step;
    w->runes.group[i] = group;
    w->runes.count    = i + 1u;
}

static void pickup_push(PickupCols cols, GameWorld *w, float x, float y) {
    float bob = lv_f(w) * 6.283f;
    uint32_t i = *cols.count;
    if (MU_UNLIKELY(i >= cols.cap)) return;
    cols.x[i] = x; cols.y[i] = y; cols.bob[i] = bob;
    *cols.count = i + 1u;
}

static void spawn_kin_part(KinPartCols cols, GameWorld *w, float x, float y,
                           float vx, float vy, float size, float life, float grav,
                           float r, float g, float b, float a, uint8_t variant) {
    uint32_t i = *cols.count;
    if (MU_UNLIKELY(i >= cols.cap)) return;
    cols.x[i] = x; cols.y[i] = y; cols.vx[i] = vx; cols.vy[i] = vy;
    cols.rot[i] = rng_f(w) * 6.283f;
    cols.vrot[i] = (rng_f(w) - 0.5f) * 14.0f;
    cols.life[i] = life;
    cols.inv_max_life[i] = 1.0f / fmaxf(life, 0.001f);
    cols.size[i] = size;
    cols.gravity[i] = grav;
    cols.r[i] = r; cols.g[i] = g; cols.b[i] = b; cols.a[i] = a;
    cols.variant[i] = variant;
    *cols.count = i + 1u;
}

static void spawn_burst(KinPartCols cols, GameWorld *w, float x, float y,
                        float r, float g, float b, int n, float speed, bool upward, bool is_puff) {
    for (int i = 0; i < n; i++) {
        float ang  = upward ? (-MU_PI * (0.12f + 0.76f * rng_fx(w))) : (rng_fx(w) * 2*MU_PI);
        float sp   = speed * (0.42f + 0.75f * rng_fx(w));
        float life = 0.32f + 0.36f * rng_fx(w);
        float sz   = is_puff ? (8.0f + 9.0f * rng_fx(w)) : (5.0f + 7.0f * rng_fx(w));
        spawn_kin_part(cols, w, x, y, cosf(ang) * sp, sinf(ang) * sp, sz, life, 720.0f, r, g, b, 0.95f, 0u);
    }
}

static void spawn_ring(GameWorld *w, float x, float y, float size, float life,
                       float r, float g, float b, float a) {
    uint32_t i = w->rings.count;
    if (MU_UNLIKELY(i >= CAP_RINGS)) return;
    w->rings.x[i] = x; w->rings.y[i] = y; w->rings.size[i] = size;
    w->rings.life[i] = life; w->rings.inv_max_life[i] = 1.0f / fmaxf(life, 0.001f);
    w->rings.r[i] = r; w->rings.g[i] = g; w->rings.b[i] = b; w->rings.a[i] = a;
    w->rings.count = i + 1u;
}

static void spawn_float(GameWorld *w, float x, float y, const char *txt,
                        float r, float g, float b, float scale) {
    uint32_t i = w->floats.count;
    if (MU_UNLIKELY(i >= CAP_FLOATS)) return;
    w->floats.x[i] = clampf(x, 54.0f, LOGICAL_W - 54.0f);
    w->floats.y[i] = y;
    w->floats.life[i] = 0.85f;
    w->floats.inv_max_life[i] = 1.0f / 0.85f;
    w->floats.scale[i] = scale;
    w->floats.r[i] = r; w->floats.g[i] = g; w->floats.b[i] = b;
    snprintf(w->floats.text[i], sizeof w->floats.text[i], "%s", txt);
    w->floats.count = i + 1u;
}

/* ============================================================
 * PROCEDURAL WORLD GENERATION (Guaranteed Winnable Main Path)
 * ============================================================ */

/* 22 cohesive seasonal biomes (altitude metres):
   0 Spring Blossom, 1 Summer Meadow, 2 Rainy Petrichor, 3 Tropical Monsoon,
   4 Sunlit Desert, 5 Sunflower Meadow, 6 Bamboo Mist, 7 Lavender Provence,
   8 Coral Sea-Glass, 9 Autumn Harvest, 10 Lantern Market, 11 Crystal Cavern,
   12 Candy Cloudland, 13 Winter Frost, 14 Volcanic Ember, 15 Starlight Shrine,
   16 Aurora Cosmos, 17 Candy World, 18 Underwater Bubbles, 19 Cotton Fluff,
   20 Midnight Garden (38.5k..41k), 21 Mushroom Hollow (opens the post-41k
   cycle and is also selectable as the starting season), then the set cycles
   every 2.5k from 41k. */
#define CYCLE_START_M 41000.0f
#define CYCLE_STEP_M  2500.0f
static const float THEME_BOUNDS[SEASON_COUNT - 1] = {
    450.0f, 950.0f, 1500.0f, 2150.0f, 2900.0f, 3750.0f, 4700.0f, 5750.0f,
    6900.0f, 8150.0f, 9500.0f, 11000.0f, 12600.0f, 14300.0f, 16100.0f, 18000.0f,
    20000.0f, 22200.0f, 24500.0f, 27000.0f, 30000.0f
};
static const char *const THEME_NAMES[SEASON_COUNT] = {
    "SPRING BLOSSOM", "SUMMER MEADOW", "RAINY PETRICHOR", "TROPICAL MONSOON",
    "SUNLIT DESERT", "SUNFLOWER MEADOW", "BAMBOO MIST", "LAVENDER PROVENCE",
    "CORAL SEA-GLASS", "AUTUMN HARVEST", "LANTERN MARKET", "CRYSTAL CAVERN",
    "CANDY CLOUDLAND", "WINTER FROST", "VOLCANIC EMBER", "STARLIGHT SHRINE",
    "AURORA COSMOS", "CANDY WORLD", "UNDERWATER BUBBLES", "COTTON FLUFF",
    "MIDNIGHT GARDEN", "MUSHROOM HOLLOW",
};
#ifdef MUGFX_DIAGNOSTICS
/* Developer shortcut: `setprop debug.bounce.theme 20` (relaunch the app) pins a
   biome for art review without climbing to it. Read once; ignored in release. */
static int dbg_theme_override(void) {
    static int v = -2;
    if (v == -2) {
        char b[PROP_VALUE_MAX] = "";
        __system_property_get("debug.bounce.theme", b);
        v = (b[0] != '\0') ? atoi(b) : -1;
        if (v < 0 || v >= SEASON_COUNT) v = -1;
    }
    return v;
}
#endif
/* Base biome for the absolute theme rotation: a LAN race pins it to the
 * host's choice so everyone draws and sees the same tile set. */
static int season_base(void) {
    return (g_season_base_override >= 0) ? g_season_base_override : g_start_season;
}

static int theme_at_m(float alt_m) {
#ifdef MUGFX_DIAGNOSTICS
    int ov = dbg_theme_override();
    if (ov >= 0 && g_season_base_override < 0) return ov; /* dev pin; races win */
#endif
    int t;
    if (alt_m >= CYCLE_START_M) {
        /* The appended Mushroom Hollow opens each post-41k cycle, then the
           rest of the set repeats. This keeps the new biome reachable during
           a normal climb instead of only at the far end of the cycle. */
        t = ((int)((alt_m - CYCLE_START_M) / CYCLE_STEP_M) + (SEASON_COUNT - 1)) % SEASON_COUNT;
    } else {
        t = 0;
        while (t < SEASON_COUNT - 1 && alt_m >= THEME_BOUNDS[t]) t++;
    }
    return (t + season_base()) % SEASON_COUNT;
}
static int season_at(float height_px) { return theme_at_m(height_px * 0.1f); }

/* Ascension level: every 5000m past 2500m, capped — remix scaling for tiles. */
static int ascension_at_m(float alt_m) {
    if (alt_m < 2500.0f) return 0;
    int a = 1 + (int)((alt_m - 2500.0f) / 5000.0f);
    return a > 24 ? 24 : a;
}

/* Lantern towers are cosmetic world props. They live behind every gameplay
   sprite and reuse a ring buffer, so the draw path stays allocation-free. */
static void spawn_night_tower(GameWorld *w, float base_y) {
    TowerTable *t = &w->towers;
    uint32_t i;
    if (t->count < CAP_TOWERS) {
        i = t->count++;
    } else {
        i = t->next;
        t->next = (t->next + 1u) % CAP_TOWERS;
    }
    float side = (rng_fx(w) < 0.5f) ? 1.0f : -1.0f;
    t->x[i] = (0.5f + side * (0.20f + 0.24f * rng_fx(w))) * LOGICAL_W;
    t->y[i] = base_y + 70.0f + rng_fx(w) * 150.0f;
    t->w[i] = 50.0f + rng_fx(w) * 36.0f;
    t->h[i] = 170.0f + rng_fx(w) * 150.0f;
    uint8_t v = (rng_fx(w) < 0.5f) ? 0u : 1u;
    if (rng_fx(w) < 0.4f) v |= 0x80u; /* mirror so the skyline repeats less */
    t->variant[i] = v;
}

static void spawn_next_platform(GameWorld *w) {
    float height = -w->next_plat_y;

    /* Reseed the layout stream from (seed, index). Every phone gets the
       same platform N even if it has drawn a different number of gameplay
       randoms, is a different screen aspect, or fell and got rescued. */
    mu_pcg32_init(&w->lv_rng,
                  w->run_seed ^ ((uint64_t)w->plat_index * 0x9E3779B97F4A7C15ULL),
                  0x1EADBEEFULL);
    w->plat_index++;

    /* Stretched progression curve: 0..1500m onboarding/mastery, 1500m+ deep climb. */
    DiffParams dp = level_diff_params(w);
    float diff   = clampf(height / 18000.0f, 0.0f, 1.0f);
    float diff2  = clampf((height - 18000.0f) / 140000.0f, 0.0f, 1.0f);
    int   season = season_at(height);
    if (season == NIGHT_THEME && rng_fx(w) < 0.38f) spawn_night_tower(w, w->next_plat_y);
    float gap    = (62.0f + diff * 42.0f + diff2 * 14.0f + lv_f(w) * (20.0f + diff * 14.0f)) * dp.gap_mul;
    if (gap > PLAT_GAP_MAX) gap = PLAT_GAP_MAX;
    float pw     = fmaxf(50.0f, (fmaxf(54.0f - diff2 * 6.0f, 92.0f - diff * 30.0f)) * dp.width_mul);

    float r = lv_f(w);
    float r_bell = lv_f(w);
    bool is_spring = (r < 0.11f);
    bool is_moving = (!is_spring && height > 450.0f && r < 0.19f + 0.28f * diff + 0.18f * diff2);
    bool is_elev   = (!is_spring && !is_moving && height > 2000.0f && lv_f(w) < 0.09f + 0.07f * diff2);

    /* Setpiece director: structured, readable patterns + brain puzzles past 180m. */
    bool sp_active = false;
    bool force_arc = false, force_bumper = false, force_coin = false;
    bool force_seq = false, force_switch = false;
    int  force_variant = -1;
    if (height > 1800.0f) {
        if (w->sp_left <= 0 && --w->sp_cd <= 0) {
            w->sp_kind = (uint8_t)(w->sp_counter++ % 10);
            w->sp_left = (w->sp_kind == 6 || w->sp_kind == 7) ? 3 : 4;
            w->sp_cd = 9 + (int)(lv_f(w) * 6.0f);
            if (w->sp_kind == 6 || w->sp_kind == 7) w->puzzle_group_seq++;
        }
        if (w->sp_left > 0) {
            sp_active = true;
            switch (w->sp_kind) {
                case 0: is_spring = true; is_moving = false; is_elev = false; break;            /* spring/bell run */
                case 1: is_spring = false; is_moving = false; is_elev = true; break;            /* elevator run */
                case 2: force_bumper = true; break;                                             /* bumper slalom */
                case 3: force_arc = true; break;                                                /* gem stream */
                case 4: is_spring = false; is_moving = false; is_elev = false; force_variant = 46; break; /* rainbow bridge! */
                case 5: is_spring = false; is_moving = false; is_elev = false; force_variant = 6; break;  /* conveyor zoom run */
                case 6: is_spring = false; is_moving = false; is_elev = false; force_seq = true; break;   /* 1-2-3 focus sequence */
                case 7: force_switch = true; force_coin = (w->sp_left == 1); break;            /* switch & disarm puzzle */
                case 8: is_spring = false; is_moving = false; is_elev = false; force_variant = 7; break;  /* wind updraft run */
                default: is_spring = false; is_moving = false; is_elev = false; force_variant = 9; break; /* crystal glass bridge */
            }
        }
    }
    if ((is_moving || is_elev) && gap > PLAT_MOVING_GAP_MAX) gap = PLAT_MOVING_GAP_MAX;

    float max_dx = 172.0f - 0.28f * fmaxf(0.0f, gap - 80.0f);
    float delta  = (lv_f(w) * 2.0f - 1.0f) * max_dx;
    if (force_seq) {
        /* Alternate left/right deliberately so 1->2->3 requires active steering focus. */
        delta = ((w->sp_left & 1) ? 1.0f : -1.0f) * (95.0f + lv_f(w) * 45.0f);
    }
    float cx     = w->safe_x + delta;
    if (cx < 0.0f) cx += LOGICAL_W;
    if (cx >= LOGICAL_W) cx -= LOGICAL_W;
    float px     = clampf(cx - pw * 0.5f, PLAT_EDGE_MARGIN, LOGICAL_W - pw - PLAT_EDGE_MARGIN);

    if (is_spring) {
        uint8_t sv = (height > 1000.0f && r_bell < 0.42f) ? 1u : 0u;
        add_spring_v(w, px, w->next_plat_y, pw, sv);
    } else if (is_moving) {
        add_moving(w, px, w->next_plat_y, pw);
    } else if (is_elev) {
        add_elev(w, px, w->next_plat_y, pw);
    } else {
        /* Strictly season-locked cohesive tile art:
           10+s*2 / 10+s*2+1 = seasonal pairs, 3 = frost (Winter only),
           6 = chevron conveyor zoom, 44 = blooming bud, 46 = rainbow bridge. */
        int variant = force_variant;
        if (variant < 0) {
            /* Pre-roll all special-tile rolls so the branch taken
               (and therefore the stream position) is identical everywhere. */
            float v_frost  = lv_f(w);
            float v_bloom  = lv_f(w);
            float v_rain   = lv_f(w);
            float v_conv   = lv_f(w);
            float v_dyn    = lv_f(w);
            float v_pair   = lv_f(w);
            if (season == 13 && height > 2000.0f && v_frost < 0.34f) {
                variant = 3; /* Frost ice-skate ledge exclusively in Winter Frost */
            } else if ((season == 0 || season == 5 || season == 7) && v_bloom < 0.14f) {
                variant = 44; /* Blooming flower bud tile */
            } else if (season == 2 && v_rain < 0.09f) {
                variant = 46; /* Rare rainbow bridge in Rainy Petrichor */
            } else if (height > 1500.0f && v_conv < 0.08f) {
                variant = 6; /* Conveyor zoom tile */
            } else if (height > 900.0f && v_dyn < 0.06f) {
                variant = 7; /* Wind updraft tile */
            } else if (height > 1200.0f && v_dyn < 0.12f) {
                variant = 9; /* 2-hit crystal glass tile */
            } else if (height > 1800.0f && v_dyn < 0.17f) {
                variant = 8; /* Warp twin-bounce tile */
            } else {
                int base_v;
                if (season == MUSHROOM_THEME) base_v = 58;
                else if (season >= NIGHT_THEME) base_v = 56;
                else if (season >= 17) base_v = 48 + (season - 17) * 2;
                else base_v = 10 + season * 2;
                variant = base_v + (v_pair < 0.40f ? 1 : 0);
            }
        }
        add_solid_v(w, px, w->next_plat_y, pw, variant);
    }
    w->safe_x = px + pw * 0.5f;

    if (w->angry_cd > 0) w->angry_cd--;
    if (w->giant_cd > 0) w->giant_cd--;
    if (w->umbrella_cd > 0) w->umbrella_cd--;
    if (w->clover_cd > 0) w->clover_cd--;
    if (w->shield_cd > 0) w->shield_cd--;
    if (w->life_cd > 0) w->life_cd--;
    if (w->magnet_cd > 0) w->magnet_cd--;
    if (w->moon_cd > 0) w->moon_cd--;

    /* Pre-roll the whole pickup chain. Which rung fires may depend on local
       state (lives, cooldowns, table space), but the *number* of layout
       draws must not, or the next platform would land somewhere else. */
    float pk_heart  = lv_f(w);
    float pk_cage   = lv_f(w);
    float pk_umbr   = lv_f(w);
    float pk_clover = lv_f(w);
    float pk_chili  = lv_f(w);
    float pk_giant  = lv_f(w);
    float pk_magnet = lv_f(w);
    float pk_chest  = lv_f(w);
    float pk_portal = lv_f(w);
    float pk_moon   = lv_f(w);
    float pk_note   = lv_f(w);
    float pk_nsub   = lv_f(w);
    float pk_coins  = lv_f(w);
    float pk_gems   = lv_f(w);
    float pk_shield = lv_f(w);

    int32_t max_hp = world_max_lives(w);
    bool placed_pickup = false;
    if (force_coin) {
        pickup_push(cols_power(&w->coins_tbl), w, w->safe_x, w->next_plat_y - PICKUP_LIFT);
        placed_pickup = true;
    } else if (w->lives < max_hp && !is_spring && w->life_cd == 0 && pk_heart < (w->lives == 1 ? 0.16f : 0.09f)) {
        pickup_push(cols_power(&w->hearts), w, w->safe_x, w->next_plat_y - PICKUP_LIFT);
        w->life_cd = 10;
        placed_pickup = true;
    } else if (!is_spring && height > 1200.0f && pk_cage < 0.045f && w->cages.count < CAP_CAGES) {
        /* Caged cute animal / character encounter on platform! */
        pickup_push(cols_power(&w->cages), w, w->safe_x, w->next_plat_y - CAGE_LIFT);
        placed_pickup = true;
    } else if (!is_spring && height > 3500.0f && w->umbrella_cd == 0 && pk_umbr < (season == 2 ? 0.08f : 0.032f)) {
        pickup_push(cols_power(&w->umbrellas), w, w->safe_x, w->next_plat_y - PICKUP_LIFT);
        w->umbrella_cd = 22;
        placed_pickup = true;
    } else if (height > 3000.0f && w->clover_cd == 0 && pk_clover < 0.032f) {
        pickup_push(cols_power(&w->clovers), w, w->safe_x, w->next_plat_y - PICKUP_LIFT);
        w->clover_cd = 24;
        placed_pickup = true;
    } else if (!is_spring && height > 5500.0f && w->angry_cd == 0 && pk_chili < 0.022f) {
        pickup_push(cols_power(&w->chilis), w, w->safe_x, w->next_plat_y - PICKUP_LIFT);
        w->angry_cd = 34;
        placed_pickup = true;
    } else if (!is_spring && height > 4000.0f && w->giant_cd == 0 && pk_giant < 0.035f) {
        pickup_push(cols_power(&w->giants), w, w->safe_x, w->next_plat_y - PICKUP_LIFT);
        w->giant_cd = 24;
        placed_pickup = true;
    } else if (height > 3000.0f && w->magnet_cd == 0 && pk_magnet < 0.042f) {
        pickup_push(cols_power(&w->magnets), w, w->safe_x, w->next_plat_y - PICKUP_LIFT);
        w->magnet_cd = 24;
        placed_pickup = true;
    } else if (height > 20000.0f && pk_chest < 0.022f) {
        pickup_push(cols_power(&w->chests), w, w->safe_x, w->next_plat_y - PICKUP_LIFT);
        placed_pickup = true;
    } else if (height > 15000.0f && pk_portal < 0.015f) {
        pickup_push(cols_power(&w->portals), w, w->safe_x, w->next_plat_y - PORTAL_LIFT);
        placed_pickup = true;
    } else if (height > 6000.0f && w->moon_cd == 0 && pk_moon < 0.03f) {
        pickup_push(cols_power(&w->moons), w, w->safe_x, w->next_plat_y - PICKUP_LIFT);
        w->moon_cd = 24;
        placed_pickup = true;
    } else if (pk_note < 0.02f) {
        if (pk_nsub < 0.5f) pickup_push(cols_power(&w->notes_up), w, w->safe_x, w->next_plat_y - PICKUP_LIFT);
        else                pickup_push(cols_power(&w->notes_down), w, w->safe_x, w->next_plat_y - PICKUP_LIFT);
        placed_pickup = true;
    } else if (pk_coins < 0.13f) {
        pickup_push(cols_power(&w->coins_tbl), w, w->safe_x, w->next_plat_y - PICKUP_LIFT);
        placed_pickup = true;
    } else if (pk_gems < 0.24f) {
        pickup_push(cols_gems(&w->gems), w, w->safe_x, w->next_plat_y - PICKUP_LIFT);
        placed_pickup = true;
    } else if (!is_spring && height > 600.0f && w->shield_cd == 0 && pk_shield < 0.055f) {
        pickup_push(cols_power(&w->shields), w, w->safe_x, w->next_plat_y - PICKUP_LIFT);
        w->shield_cd = 18;
        placed_pickup = true;
    }

    /* Pre-roll the readable-event + off-path branch draws too (fixed count). */
    float pk_arc   = lv_f(w);
    float pk_bump  = lv_f(w);
    float pk_bside = lv_f(w);
    float pk_branch= lv_f(w);
    float pk_scx   = lv_f(w);
    float pk_scy   = lv_f(w);
    float pk_br    = lv_f(w);
    float pk_pr    = lv_f(w);

    /* Gem Stream micro-event: parabolic arc of 5 gems above the new platform. */
    if (force_arc || (height > 1400.0f && pk_arc < 0.065f)) {
        for (int k = 0; k < 5; k++) {
            float off = (float)(k - 2);
            float gx  = w->safe_x + off * 28.0f;
            if (gx < 10.0f) gx += LOGICAL_W;
            if (gx >= LOGICAL_W - 10.0f) gx -= LOGICAL_W;
            float gy  = w->next_plat_y - 42.0f - (1.0f - (off * off) * 0.25f) * 34.0f;
            pickup_push(cols_gems(&w->gems), w, gx, gy);
        }
    }

    /* Star Bumper: floating mid-gap orb past 180m altitude. */
    if (force_bumper || (height > 1800.0f && pk_bump < 0.075f)) {
        float bx2 = w->safe_x + (pk_bside < 0.5f ? 110.0f : -110.0f);
        if (bx2 < 16.0f) bx2 += LOGICAL_W;
        if (bx2 >= LOGICAL_W - 16.0f) bx2 -= LOGICAL_W;
        pickup_push(cols_power(&w->bumps), w, bx2, w->next_plat_y - gap * 0.5f);
    }

    /* Off-path risk/reward branch: crumble, phase tile, or flip tile + greedy pickup. */
    if (gap >= 72.0f && pk_branch < (0.15f + 0.24f * diff + 0.14f * diff2)) {
        float cw   = fmaxf(52.0f, pw - 4.0f);
        float c_cx = w->safe_x + LOGICAL_W * (0.38f + 0.24f * pk_scx);
        if (c_cx >= LOGICAL_W) c_cx -= LOGICAL_W;
        float c_px = clampf(c_cx - cw * 0.5f, PLAT_EDGE_MARGIN, LOGICAL_W - cw - PLAT_EDGE_MARGIN);
        float c_py = w->next_plat_y - gap * (0.38f + 0.24f * pk_scy);
        if (fabsf((c_px + cw * 0.5f) - w->safe_x) > pw * 0.75f) {
            if (height > 3000.0f && pk_br < 0.22f)      add_flip(w, c_px, c_py, cw);
            else if (height > 1200.0f && pk_br < 0.48f) add_solid_v(w, c_px, c_py, cw, 4); /* phase */
            else                                        add_crumble(w, c_px, c_py, cw);
            if (!placed_pickup) {
                if (height > 3500.0f && pk_pr < 0.08f) {
                    pickup_push(cols_power(&w->chests), w, c_px + cw * 0.5f, c_py - PICKUP_LIFT);
                } else if (height > 2000.0f && pk_pr < 0.06f && w->angry_cd == 0) {
                    pickup_push(cols_power(&w->chilis), w, c_px + cw * 0.5f, c_py - PICKUP_LIFT);
                    w->angry_cd = 34;
                } else if (height > 1500.0f && pk_pr < 0.22f && w->shield_cd == 0) {
                    pickup_push(cols_power(&w->shields), w, c_px + cw * 0.5f, c_py - PICKUP_LIFT);
                    w->shield_cd = 20;
                } else if (pk_pr < 0.48f) {
                    pickup_push(cols_gems(&w->gems), w, c_px + cw * 0.5f, c_py - PICKUP_LIFT);
                }
            }
        }
    }

    /* Pre-roll monster & puzzle draws (fixed count for deterministic stream). */
    float pk_mon   = lv_f(w);
    float pk_mkind = lv_f(w);
    float pk_mside = lv_f(w);
    float pk_mspd  = lv_f(w);

    if (force_seq) {
        uint8_t step_num = (uint8_t)(4 - w->sp_left); /* 1, 2, 3 */
        add_rune(w, RUNE_SEQ, step_num, w->puzzle_group_seq, w->safe_x, w->next_plat_y - 34.0f);
    } else if (force_switch) {
        if (w->sp_left == 3) {
            /* Crystal Switch off to the side */
            float sx = clampf(w->safe_x + (pk_mside < 0.5f ? -115.0f : 115.0f), 36.0f, LOGICAL_W - 36.0f);
            add_solid_v(w, clampf(sx - 32.0f, PLAT_EDGE_MARGIN, LOGICAL_W - 64.0f - PLAT_EDGE_MARGIN),
                        w->next_plat_y - 10.0f, 64.0f, 5);
            add_rune(w, RUNE_SWITCH, 0u, w->puzzle_group_seq, sx, w->next_plat_y - 44.0f);
        } else if (w->sp_left == 2) {
            /* Spiky Urchin guarding a gem reward above (disarmable via the switch!) */
            add_monster(w, MON_URCHIN, w->safe_x, w->next_plat_y - 42.0f, 24.0f, 0.0f);
            pickup_push(cols_gems(&w->gems), w, w->safe_x, w->next_plat_y - 78.0f);
        }
    } else if (!is_spring && height > 700.0f && pk_mon < (0.12f + 0.10f * diff) * dp.mon_mul) {
        if (height > 4000.0f && pk_mkind < 0.18f) {
            float cx_m = (pk_mside < 0.5f) ? 38.0f : (LOGICAL_W - 38.0f);
            float cvx = ((pk_mside < 0.5f) ? 1.0f : -1.0f) * (240.0f + 70.0f * pk_mspd) * dp.speed_mul;
            add_monster(w, MON_CHARGER, cx_m, w->next_plat_y - gap * 0.45f, 0.0f, cvx);
        } else if (height > 2200.0f && pk_mkind < 0.34f) {
            float bx_m = clampf(w->safe_x + (pk_mside < 0.5f ? -85.0f : 85.0f), 36.0f, LOGICAL_W - 36.0f);
            add_monster(w, MON_BOMBER, bx_m, w->next_plat_y - gap * 0.48f, 12.0f, 0.0f);
        } else if (height > 3200.0f && pk_mkind < 0.52f) {
            float sx = (pk_mside < 0.5f) ? 48.0f : (LOGICAL_W - 48.0f);
            float svx = ((pk_mside < 0.5f) ? 1.0f : -1.0f) * (72.0f + 42.0f * pk_mspd) * dp.speed_mul;
            add_monster(w, MON_SWOOPER, sx, w->next_plat_y - gap * 0.45f, 16.0f, svx);
        } else if (height > 1600.0f && pk_mkind < 0.72f) {
            float ux = clampf(w->safe_x + (pk_mside < 0.5f ? -96.0f : 96.0f), 34.0f, LOGICAL_W - 34.0f);
            add_monster(w, MON_URCHIN, ux, w->next_plat_y - gap * 0.5f, 18.0f, 0.0f);
        } else if (!is_moving && !is_elev) {
            float range = fmaxf(16.0f, pw * 0.38f);
            float pvx = ((pk_mside < 0.5f) ? 1.0f : -1.0f) * (46.0f + 34.0f * pk_mspd) * dp.speed_mul;
            add_monster(w, MON_PATROL, w->safe_x, w->next_plat_y - 18.0f, range, pvx);
        }
    }

    if (sp_active) w->sp_left--;
    w->next_plat_y -= gap;
}

static void world_reset_seeded(GameWorld *w, bool start_playing, uint64_t seed) {
    w->solid.count = 0; w->moving.count = 0; w->spring.count = 0; w->crumble.count = 0;
    w->elev.count = 0; w->flip.count = 0; w->hazards.count = 0;
    w->monsters.count = 0; w->runes.count = 0;
    w->puzzle_group_seq = 1u; w->active_seq_group = 0u; w->active_seq_next = 0u; w->seq_timer = 0.0f;
    w->gems.count  = 0; w->chilis.count = 0; w->shields.count = 0; w->hearts.count = 0;
    w->magnets.count = 0; w->coins_tbl.count = 0; w->bumps.count = 0;
    w->chests.count = 0; w->portals.count = 0; w->moons.count = 0; w->giants.count = 0;
    w->cages.count = 0; w->umbrellas.count = 0; w->clovers.count = 0;
    w->notes_up.count = 0; w->notes_down.count = 0; w->birds.count = 0;
    w->towers.count = 0; w->towers.next = 0;
    w->puffs.count = 0; w->sparks.count = 0; w->shards.count = 0; w->rings.count = 0;
    w->floats.count = 0;

    w->score = 0; w->gem_score = 0; w->bonus_score = 0; w->combo = 0;
    w->max_height = 0.0f;
    w->camera_y = -w->logical_h; w->prev_camera_y = w->camera_y;
    w->sim_accum = 0.0f;

    w->frost_t = 0.0f; w->magnet_t = 0.0f; w->magnet_cd = 14; w->moon_cd = 18; w->run_coins = 0;
    w->rain_t = 0.0f; w->rain_wait = 16.0f; w->rain_spawn_t = 0.0f; w->rain_kind = 0;
    w->ambient_t = 0.0f; w->wind_t = 0.0f; w->shop_open = false;
    w->angry_t = 0.0f; w->angry_cd = 6; w->angry_fx_t = 0.0f;
    w->giant_t = 0.0f; w->giant_cd = 10;
    w->umbrella_t = 0.0f; w->umbrella_cd = 12;
    w->clover_t = 0.0f; w->clover_cd = 14;
    w->note_step = 3;
    w->shield_t = 0.0f; w->shield_cd = 5;
    w->lives = world_max_lives(w); w->life_cd = 0; w->life_invuln_t = 0.0f; w->life_pop_t = 0.0f;
    w->jump_help_charges = 1u;
    w->shake_mag = 0.0f; w->shake_x = 0.0f; w->shake_y = 0.0f;
    w->flash = 0.0f; w->bloom_boost = 0.0f; w->streak_spark_t = 0.0f;
    w->wrap_fx_t = 0.0f; w->wrap_fx_y = 0.0f;
    w->score_pop = 0.0f; w->gameover_t = 0.0f; w->display_score = 0.0f;
    w->is_new_best = false; w->passed_best = false;
    w->zone_stage = 0; w->season_stage = 0; w->mile_stage = 0; w->asc_stage = 0;
    w->sp_cd = 12; w->sp_left = 0; w->sp_counter = 0; w->sp_kind = 0;
    w->event_idx = 0; w->moon_t = 0.0f; w->gust_t = 0.0f; w->gust_dir = 1.0f;
    w->banner_t = 0.0f; w->banner_kind = 0; w->banner_text[0] = '\0';
    w->run_gems = 0; w->run_chilis = 0; w->run_rescues = 0; w->run_birds = 0; w->unlock_note[0] = '\0';
    w->chaser_active = false; w->killed_by_chaser = false;
    w->chaser_x = LOGICAL_W * 0.5f; w->chaser_y = 0.0f;
    w->chaser_t = 0.0f; w->chaser_wait = 3.0f; w->chaser_warn_t = 0.0f;
    w->touch_hint_a = 1.0f; w->steer_id = -1; w->has_touch = false;
    w->btn_l_down = false; w->btn_r_down = false;
    w->btn_l_tap = false;  w->btn_r_tap = false;
    w->btn_l_id = -1;      w->btn_r_id = -1;
    w->btn_last_dir = 0;   w->btn_hold_dir = 0; w->btn_hold_t = 0.0f;
    w->tut_open = false;

    /* Seed streams before any platform generation below. seed==0 is the
       offline path (fresh random run); LAN passes the host's seed so every
       phone generates the identical level. Net/lobby state is untouched. */
    if (seed == 0u) {
        w->run_seed = mu_time_now() ^ ((uint64_t)(++w->run_counter + 0x9E3779B9u) << 32) ^ 0xD1B54A32D192ED03ULL;
    } else {
        w->run_seed = seed;
    }
    mu_pcg32_init(&w->rng, w->run_seed, 0xB0DCAFE1ULL);
    mu_pcg32_init(&w->fx_rng, mu_time_now() ^ (w->run_seed + 0x2545F4914F6CDD1DULL), 0x51AB33ULL);
    mu_pcg32_init(&w->lv_rng, w->run_seed, 0x1EADBEEFULL);
    w->plat_index = 0u;

    float start_y = start_playing ? -92.0f : (-w->logical_h * 0.65f);
    add_solid(w, LOGICAL_W * 0.5f - 62.0f, start_y, 124.0f);
    w->bx = LOGICAL_W * 0.5f;
    w->by = start_y - BALL_R - 2.0f;
    w->prev_bx = w->bx; w->prev_by = w->by;
    w->vx = 0.0f; w->vy = BOUNCE_VY;
    w->squash_x = 1.0f; w->squash_y = 1.0f;
    w->spin = 0.0f; w->sprout_ang = 0.0f; w->sprout_ang_v = 0.0f;
    w->happy_t = 0.0f; w->trail_n = 0;

    w->last_plat_y = -92.0f;
    w->next_plat_y = -172.0f;
    w->safe_x      = LOGICAL_W * 0.5f;
    while (w->next_plat_y > w->camera_y - 260.0f) {
        spawn_next_platform(w);
    }
    w->mode = start_playing ? MODE_PLAYING : MODE_START;
}

static void world_reset(GameWorld *w, bool start_playing) {
    world_reset_seeded(w, start_playing, 0u);
}

/* ============================================================
 * SOA SIMULATION SYSTEMS (Hot Loops — Zero Pointer Chasing)
 * ============================================================ */

static void apply_common_landing(GameWorld *w, AudioSys *au, PlatCols cols, uint32_t i, bool is_spring, bool is_crumble) {
    float p_cx = cols.x[i] + cols.w[i] * 0.5f;
    float py   = cols.y[i];
    float fall_vy = w->vy;
    cols.hit_flash[i] = 1.0f;
    cols.dip_v[i] = (is_spring ? 310.0f : 210.0f) * (fall_vy > 700.0f ? 1.25f : 1.0f);

    float dx_hit = w->bx - p_cx;
    if (save_wrap(&w->save)) {
        if (dx_hit >  LOGICAL_W * 0.5f) dx_hit -= LOGICAL_W;
        if (dx_hit < -LOGICAL_W * 0.5f) dx_hit += LOGICAL_W;
    }
    float hit_off = clampf(dx_hit / fmaxf(cols.w[i] * 0.5f, 1.0f), -1.0f, 1.0f);
    cols.tilt_v[i] += hit_off * (is_spring ? 1.85f : 1.45f);
    /* Edge-graze save juice: outer 14% of the tile. */
    if (!is_spring && fabsf(hit_off) > 0.86f) {
        cols.tilt_v[i] += hit_off * 0.9f;
        spawn_float(w, w->bx, py - 30.0f, "TIP-TOE!", 1.0f, 0.86f, 0.42f, 1.05f);
        spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, w->bx, py, 1.0f, 0.92f, 0.55f, 5, 170.0f, true, false);
    }

    if (py < w->last_plat_y - 1.0f) w->combo++;
    else w->combo = 0;
    w->last_plat_y = fminf(w->last_plat_y, py);
    w->jump_help_charges = 1u;

    float cx = w->bx;
    if (is_spring) {
        bool is_bell = (w->spring.variant[i] == 1u);
        w->spring.anim[i] = 1.0f;
        if (is_bell && fabsf(hit_off) <= 0.20f) {
            /* Dead-center bell hit: sweet-spot super boost. */
            w->vy = BOUNCE_VY * 1.35f;
            w->combo += 2;
            w->squash_x = 1.44f; w->squash_y = 0.58f;
            w->happy_t = 0.72f;
            add_shake(w, 6.5f);
            w->flash = fmaxf(w->flash, 0.10f);
            w->bloom_boost = fmaxf(w->bloom_boost, 0.80f);
            spawn_ring(w, cx, py, 18.0f, 0.30f, 1.0f, 0.84f, 0.30f, 0.90f);
            spawn_ring(w, cx, py, 30.0f, 0.42f, 1.0f, 0.90f, 0.48f, 0.70f);
            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, cx, py, 1.0f, 0.86f, 0.38f, 14, 320.0f, true, false);
            spawn_float(w, cx, py - 30.0f, "PERFECT!", 1.0f, 0.84f, 0.30f, 1.25f);
            audio_play(au, SND_STREAK, 1.5f);
        } else if (is_bell) {
            w->vy = BOUNCE_VY;
            w->squash_x = 1.32f; w->squash_y = 0.68f;
            add_shake(w, 3.0f);
            spawn_ring(w, cx, py, 14.0f, 0.25f, 1.0f, 0.84f, 0.30f, 0.60f);
            spawn_float(w, cx, py - 28.0f, "BELL", 1.0f, 0.88f, 0.48f, 1.0f);
            audio_play(au, SND_BONK, 1.35f);
        } else {
            w->vy = SPRING_VY;
            w->squash_x = 1.56f; w->squash_y = 0.48f;
            w->sprout_ang_v += (rng_fx(w) - 0.5f) * 14.0f;
            w->happy_t = 0.72f;
            add_shake(w, 8.5f);
            w->flash = fmaxf(w->flash, 0.08f);
            w->bloom_boost = fmaxf(w->bloom_boost, 0.65f);
            spawn_ring(w, cx, py, 20.0f, 0.36f, 1.0f, 0.90f, 0.48f, 0.82f);
            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, cx, py, 1.0f, 0.88f, 0.42f, 16, 380.0f, true, false);
            spawn_burst(KIN_COLS(&w->puffs,  CAP_PUFFS),  w, cx, py, 0.98f, 0.96f, 0.88f, 8, 200.0f, true, true);
            spawn_float(w, cx, py - 28.0f, "SPRING!", 1.0f, 0.90f, 0.44f, 1.15f);
            audio_play(au, SND_SPRING, 1.0f);
        }
    } else {
        static const float PITCH_PENT[8] = { 261.6f, 293.7f, 329.6f, 392.0f, 440.0f, 523.3f, 587.3f, 659.3f };
        w->vy = BOUNCE_VY;
        w->squash_x = 1.32f; w->squash_y = 0.68f;
        w->sprout_ang_v += -w->vx * 0.015f;
        add_shake(w, 3.0f);
        /* Octave lift per 1000m of altitude (capped at +2). */
        float oct = fminf((-py) / 10000.0f, 2.0f);
        audio_play(au, SND_BOUNCE, PITCH_PENT[(uint32_t)w->combo & 7u] * powf(2.0f, oct));
        spawn_ring(w, cx, py, 14.0f, 0.25f, 0.95f, 0.96f, 0.92f, 0.45f);
    }

    float rel_y = (w->by - w->camera_y) / fmaxf(w->logical_h, 1.0f);
    if (rel_y >= 0.80f && (!is_crumble || w->shield_t > 0.0f)) {
        w->happy_t = fmaxf(w->happy_t, 0.65f);
        w->bloom_boost = fmaxf(w->bloom_boost, 0.45f);
        spawn_ring(w, cx, py, 22.0f, 0.34f, 1.0f, 0.78f, 0.36f, 0.82f);
        spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, cx, py, 1.0f, 0.84f, 0.40f, 6, 220.0f, true, false);
        spawn_float(w, cx, py - 34.0f, (rel_y >= 0.88f) ? "SAVED!" : "CLOSE!", 1.0f, 0.86f, 0.42f, 1.15f);
    }

    if (w->combo > 0 && (w->combo % 5) == 0) {
        char buf[24];
        snprintf(buf, sizeof buf, "x%d STREAK!", w->combo);
        spawn_float(w, cx, py - 48.0f, buf, 1.0f, 0.88f, 0.52f, 1.15f);
        add_shake(w, 3.5f);
        w->bloom_boost = fmaxf(w->bloom_boost, 0.75f);
        float tier = 1.0f + 0.12f * fminf((float)(w->combo / 5 - 1), 4.0f);
        audio_play(au, SND_STREAK, tier);
    }
}

static int32_t plat_find_hit_soa(const float * MU_RESTRICT px, const float * MU_RESTRICT py,
                                 const float * MU_RESTRICT pw, uint32_t count,
                                 float bx, float prev_y, float cur_y, bool wrap_on) {
    float top_bound = prev_y + BALL_R - 6.0f;
    float bot_bound = cur_y + BALL_R;
    for (uint32_t i = 0; i < count; i++) {
        float y = py[i];
        if (y < top_bound || y > bot_bound) continue;
        float half_w = pw[i] * 0.5f;
        float dx = fabsf(bx - (px[i] + half_w));
        if (wrap_on && dx > LOGICAL_W * 0.5f) dx = LOGICAL_W - dx;
        if (dx < half_w + BALL_R * 0.6f) return (int32_t)i;
    }
    return -1;
}

static void plat_move_soa(float * MU_RESTRICT x, float * MU_RESTRICT dir,
                          const float * MU_RESTRICT w, const float * MU_RESTRICT speed,
                          uint32_t count, float dt) {
    for (uint32_t i = 0; i < count; i++) {
        float nx = x[i] + dir[i] * speed[i] * dt;
        float d  = dir[i];
        if (nx < 4.0f) { nx = 4.0f; d = 1.0f; }
        else if (nx + w[i] > LOGICAL_W - 4.0f) { nx = LOGICAL_W - 4.0f - w[i]; d = -1.0f; }
        x[i]   = nx;
        dir[i] = d;
    }
}

static void plat_step_fx_soa(PlatCols cols, float dt) {
    uint32_t count = *cols.count;
    float * MU_RESTRICT dip     = cols.dip;
    float * MU_RESTRICT dip_v   = cols.dip_v;
    float * MU_RESTRICT tilt    = cols.tilt;
    float * MU_RESTRICT tilt_v  = cols.tilt_v;
    float * MU_RESTRICT flash   = cols.hit_flash;

    for (uint32_t i = 0; i < count; i++) {
        if (flash[i] > 0.0f) flash[i] = fmaxf(0.0f, flash[i] - dt * 4.2f);
        float acc = -260.0f * dip[i] - 14.0f * dip_v[i];
        dip_v[i] += acc * dt;
        dip[i]   += dip_v[i] * dt;
        if (fabsf(dip[i]) < 0.02f && fabsf(dip_v[i]) < 0.1f) { dip[i] = 0.0f; dip_v[i] = 0.0f; }

        float t_acc = -210.0f * tilt[i] - 13.0f * tilt_v[i];
        tilt_v[i] += t_acc * dt;
        tilt[i]   += tilt_v[i] * dt;
        if (fabsf(tilt[i]) < 0.0005f && fabsf(tilt_v[i]) < 0.005f) { tilt[i] = 0.0f; tilt_v[i] = 0.0f; }
    }
}

MU_INLINE void plat_swap_row(PlatCols cols, uint32_t dst, uint32_t last) {
    cols.x[dst] = cols.x[last]; cols.y[dst] = cols.y[last]; cols.w[dst] = cols.w[last];
    cols.dip[dst] = cols.dip[last]; cols.dip_v[dst] = cols.dip_v[last];
    cols.tilt[dst] = cols.tilt[last]; cols.tilt_v[dst] = cols.tilt_v[last];
    cols.hit_flash[dst] = cols.hit_flash[last];
}

static void plat_cull_soa(PlatCols cols, float cull_y) {
    for (int32_t i = (int32_t)*cols.count - 1; i >= 0; i--) {
        if (cols.y[i] > cull_y) {
            uint32_t last = --(*cols.count);
            if ((uint32_t)i != last) plat_swap_row(cols, (uint32_t)i, last);
        }
    }
}

static void kin_part_step_soa(KinPartCols cols, float dt) {
    uint32_t i = 0;
    while (i < *cols.count) {
        float l = cols.life[i] - dt;
        if (l <= 0.0f) {
            uint32_t last = --(*cols.count);
            if (i != last) {
                cols.x[i] = cols.x[last]; cols.y[i] = cols.y[last];
                cols.vx[i] = cols.vx[last]; cols.vy[i] = cols.vy[last];
                cols.rot[i] = cols.rot[last]; cols.vrot[i] = cols.vrot[last];
                cols.life[i] = cols.life[last]; cols.inv_max_life[i] = cols.inv_max_life[last];
                cols.size[i] = cols.size[last]; cols.gravity[i] = cols.gravity[last];
                cols.r[i] = cols.r[last]; cols.g[i] = cols.g[last]; cols.b[i] = cols.b[last]; cols.a[i] = cols.a[last];
                cols.variant[i] = cols.variant[last];
            }
            continue;
        }
        cols.life[i] = l;
        cols.vy[i]  += cols.gravity[i] * dt;
        cols.x[i]   += cols.vx[i] * dt;
        cols.y[i]   += cols.vy[i] * dt;
        cols.rot[i] += cols.vrot[i] * dt;
        i++;
    }
}

static void ring_step_soa(RingTable *rt, float dt) {
    uint32_t i = 0;
    while (i < rt->count) {
        float l = rt->life[i] - dt;
        if (l <= 0.0f) {
            uint32_t last = --rt->count;
            if (i != last) {
                rt->x[i] = rt->x[last]; rt->y[i] = rt->y[last]; rt->size[i] = rt->size[last];
                rt->life[i] = rt->life[last]; rt->inv_max_life[i] = rt->inv_max_life[last];
                rt->r[i] = rt->r[last]; rt->g[i] = rt->g[last]; rt->b[i] = rt->b[last]; rt->a[i] = rt->a[last];
            }
            continue;
        }
        rt->life[i]  = l;
        rt->size[i] += 160.0f * dt;
        i++;
    }
}

static void pickup_swap_remove(PickupCols cols, uint32_t i) {
    uint32_t last = --(*cols.count);
    if (i != last) {
        cols.x[i] = cols.x[last]; cols.y[i] = cols.y[last]; cols.bob[i] = cols.bob[last];
    }
}

static void pickup_cull_and_bob(PickupCols cols, float cull_y, float dt) {
    uint32_t i = 0;
    while (i < *cols.count) {
        if (cols.y[i] > cull_y) { pickup_swap_remove(cols, i); continue; }
        cols.bob[i] += dt * 4.2f;
        i++;
    }
}

static float eval_panic(const GameWorld *w) {
    if (w->mode != MODE_PLAYING || w->vy <= 0.0f || w->shield_t > 0.0f) return 0.0f;
    float cam_bot    = w->camera_y + w->logical_h;
    float danger_top = w->camera_y + w->logical_h * 0.80f;
    return clampf((w->by - danger_top) / fmaxf(cam_bot - danger_top, 1.0f), 0.0f, 1.0f);
}

static void step_fx(GameWorld *w, float dt) {
    kin_part_step_soa(KIN_COLS(&w->puffs,  CAP_PUFFS),  dt);
    kin_part_step_soa(KIN_COLS(&w->sparks, CAP_SPARKS), dt);
    kin_part_step_soa(KIN_COLS(&w->shards, CAP_SHARDS), dt);
    ring_step_soa(&w->rings, dt);

    uint32_t fi = 0;
    while (fi < w->floats.count) {
        float l = w->floats.life[fi] - dt;
        if (l <= 0.0f) {
            uint32_t last = --w->floats.count;
            if (fi != last) {
                w->floats.x[fi] = w->floats.x[last]; w->floats.y[fi] = w->floats.y[last];
                w->floats.life[fi] = w->floats.life[last]; w->floats.inv_max_life[fi] = w->floats.inv_max_life[last];
                w->floats.scale[fi] = w->floats.scale[last];
                w->floats.r[fi] = w->floats.r[last]; w->floats.g[fi] = w->floats.g[last]; w->floats.b[fi] = w->floats.b[last];
                memcpy(w->floats.text[fi], w->floats.text[last], sizeof w->floats.text[fi]);
            }
            continue;
        }
        w->floats.life[fi] = l;
        w->floats.y[fi]   -= 48.0f * dt;
        fi++;
    }

    plat_step_fx_soa(cols_solid(&w->solid),     dt);
    plat_step_fx_soa(cols_moving(&w->moving),   dt);
    plat_step_fx_soa(cols_spring(&w->spring),   dt);
    plat_step_fx_soa(cols_crumble(&w->crumble), dt);
    plat_step_fx_soa(cols_elev(&w->elev),       dt);
    plat_step_fx_soa(cols_flip(&w->flip),       dt);
    for (uint32_t i = 0; i < w->spring.count; i++) {
        if (w->spring.anim[i] > 0.0f) w->spring.anim[i] = fmaxf(0.0f, w->spring.anim[i] - dt * 2.3f);
    }

    if (w->shake_mag > 0.0f) {
        w->shake_mag = fmaxf(0.0f, w->shake_mag - dt * 38.0f);
        w->shake_x = (rng_fx(w) * 2.0f - 1.0f) * w->shake_mag;
        w->shake_y = (rng_fx(w) * 2.0f - 1.0f) * w->shake_mag;
    } else {
        w->shake_x = w->shake_y = 0.0f;
    }
    if (w->flash > 0.0f)          w->flash = fmaxf(0.0f, w->flash - dt * 2.6f);
    if (w->bloom_boost > 0.0f)    w->bloom_boost = fmaxf(0.0f, w->bloom_boost - dt * 3.2f);
    if (w->wrap_fx_t > 0.0f)      w->wrap_fx_t = fmaxf(0.0f, w->wrap_fx_t - dt * 3.8f);
    if (w->banner_t > 0.0f)       w->banner_t = fmaxf(0.0f, w->banner_t - dt);
    if (w->life_pop_t > 0.0f)     w->life_pop_t = fmaxf(0.0f, w->life_pop_t - dt * 3.5f);
    if (w->score_pop > 0.0f)      w->score_pop = fmaxf(0.0f, w->score_pop - dt * 4.0f);
}

static void trigger_wrap_fx(GameWorld *w, AudioSys *au) {
    w->wrap_fx_t = 1.0f;
    w->wrap_fx_y = w->by;
    spawn_ring(w, 2.0f,             w->by, 12.0f, 0.24f, 1.0f, 0.92f, 0.62f, 0.60f);
    spawn_ring(w, LOGICAL_W - 2.0f, w->by, 12.0f, 0.24f, 1.0f, 0.92f, 0.62f, 0.60f);
    audio_play(au, SND_WRAP, 1.0f);
}

static void trigger_wall_bonk(GameWorld *w, AudioSys *au, float wall_x, float in_dir) {
    if (fabsf(w->vx) < 35.0f) return;
    w->squash_x = fminf(w->squash_x, 0.84f);
    w->squash_y = fmaxf(w->squash_y, 1.16f);
    add_shake(w, 0.85f);
    for (int k = 0; k < 3; k++) {
        spawn_kin_part(KIN_COLS(&w->puffs, CAP_PUFFS), w, wall_x, w->by + (rng_fx(w) - 0.5f) * 10.0f,
                       in_dir * (35.0f + 65.0f * rng_fx(w)), -35.0f - 55.0f * rng_fx(w),
                       8.0f + 4.0f * rng_fx(w), 0.24f, 0.0f, 0.96f, 0.95f, 0.90f, 0.72f, 0u);
    }
    audio_play(au, SND_BONK, 1.0f);
}

/* Both note directions are positive pickups: they walk a pentatonic pitch
 * ladder and pay the same bonus. Up is warm, down is cool. */
static void collect_notes(GameWorld *w, AudioSys *au, PowerupTable *tbl,
                          int dir, float hit_r2, bool wrap_on, float dt) {
    static const float PENTA[6] = { 1.0f, 1.125f, 1.25f, 1.5f, 1.667f, 2.0f };
    for (int32_t i = (int32_t)tbl->count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        tbl->bob[ui] += dt * 4.5f;
        float dx = tbl->x[ui] - w->bx, dy = tbl->y[ui] - w->by;
        if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
        if (dx * dx + dy * dy >= hit_r2) continue;

        float px = tbl->x[ui], py = tbl->y[ui];
        pickup_swap_remove(cols_power(tbl), ui);
        if (dir > 0) {
            if (w->note_step < 5u) w->note_step++;
        } else {
            if (w->note_step > 0u) w->note_step--;
        }
        float pitch = PENTA[w->note_step];
        float cr = dir > 0 ? 1.0f : 0.55f;
        float cg = dir > 0 ? 0.90f : 0.80f;
        float cb = dir > 0 ? 0.45f : 1.0f;
        w->bonus_score += 60;
        w->run_coins += 2;
        spawn_float(w, px, py - 16.0f, dir > 0 ? "+60 UP" : "+60 DOWN", cr, cg, cb, 1.1f);
        spawn_ring(w, px, py, 16.0f, 0.30f, cr, cg, cb, 0.9f);
        audio_play(au, SND_GEM, pitch);
    }
}

static void step_sim_fixed(GameWorld *w, AudioSys *au, struct android_app *native, float dt) {
    w->time += dt;
    w->prev_bx = w->bx;
    w->prev_by = w->by;
    w->prev_camera_y = w->camera_y;

    if (w->happy_t > 0.0f)      w->happy_t = fmaxf(0.0f, w->happy_t - dt);
    if (w->moon_t > 0.0f)       w->moon_t = fmaxf(0.0f, w->moon_t - dt);
    if (w->gust_t > 0.0f)       w->gust_t = fmaxf(0.0f, w->gust_t - dt);
    if (w->frost_t > 0.0f)      w->frost_t = fmaxf(0.0f, w->frost_t - dt);
    if (w->magnet_t > 0.0f)     w->magnet_t = fmaxf(0.0f, w->magnet_t - dt);
    if (w->giant_t > 0.0f)      w->giant_t = fmaxf(0.0f, w->giant_t - dt);
    if (w->umbrella_t > 0.0f)   w->umbrella_t = fmaxf(0.0f, w->umbrella_t - dt);
    if (w->clover_t > 0.0f)     w->clover_t = fmaxf(0.0f, w->clover_t - dt);
    if (w->shield_t > 0.0f)     w->shield_t = fmaxf(0.0f, w->shield_t - dt);
    if (w->life_invuln_t > 0.0f) w->life_invuln_t = fmaxf(0.0f, w->life_invuln_t - dt);
    w->blink_t -= dt;
    if (w->blink_t < -0.11f) w->blink_t = 2.4f + 2.6f * rng_fx(w);

    bool wrap_on = save_wrap(&w->save);
    float steer_rate = (w->frost_t > 0.0f) ? 7.5f : 15.0f;
    if (save_btn_ctrl(&w->save)) {
        bool l_down = w->btn_l_down || w->btn_l_tap;
        bool r_down = w->btn_r_down || w->btn_r_tap;
        w->btn_l_tap = false;
        w->btn_r_tap = false;
        if (l_down || r_down) {
            w->touch_hint_a = fmaxf(0.0f, w->touch_hint_a - dt * 3.5f);
            float dir;
            if (l_down && r_down) {
                dir = (float)w->btn_last_dir;
            } else {
                dir = (r_down ? 1.0f : 0.0f) - (l_down ? 1.0f : 0.0f);
            }
            int8_t idir = (dir > 0.0f) ? 1 : (dir < 0.0f ? -1 : 0);
            if (idir != w->btn_hold_dir) {
                w->btn_hold_t = 0.0f;
                w->btn_hold_dir = idir;
            }
            w->btn_hold_t = fminf(0.30f, w->btn_hold_t + dt);

            /* Tap-to-cruise curve: nimble 56% speed on short taps for precision
               landings, smoothly ramping to 94% full speed over ~140ms holds. */
            float ramp = clampf((w->btn_hold_t - 0.03f) / 0.13f, 0.0f, 1.0f);
            float speed_frac = 0.56f + (0.94f - 0.56f) * (ramp * ramp * (3.0f - 2.0f * ramp));
            float target = dir * MAX_VX * speed_frac;

            float btn_rate = (w->frost_t > 0.0f) ? 18.0f : 36.0f;
            if (dir * w->vx < 0.0f) btn_rate *= 1.85f;
            w->vx += (target - w->vx) * fminf(1.0f, dt * btn_rate);
        } else {
            w->btn_hold_t = 0.0f;
            w->btn_hold_dir = 0;
            float brake = (w->frost_t > 0.0f) ? 0.88f : 0.56f;
            w->vx *= powf(brake, dt * 60.0f);
        }
    } else if (w->has_touch) {
        w->touch_hint_a = fmaxf(0.0f, w->touch_hint_a - dt * 3.5f);
        float target;
        if (wrap_on && w->touch_x <= 24.0f && w->touch_x <= w->bx + 2.0f) {
            target = -MAX_VX;
        } else if (wrap_on && w->touch_x >= LOGICAL_W - 24.0f && w->touch_x >= w->bx - 2.0f) {
            target = MAX_VX;
        } else {
            target = clampf((w->touch_x - w->bx) * 8.5f, -MAX_VX, MAX_VX);
        }
        w->vx += (target - w->vx) * fminf(1.0f, dt * steer_rate);
    } else {
        w->vx *= powf(0.86f, dt * 60.0f);
    }
    if (w->gust_t > 0.0f) w->vx += w->gust_dir * 90.0f * dt;
    w->vx = clampf(w->vx, -MAX_VX, MAX_VX);

    float prev_y = w->by;
    if (w->angry_t > 0.0f) {
        w->angry_t = fmaxf(0.0f, w->angry_t - dt);
        w->vy += (-1120.0f - w->vy) * fminf(1.0f, dt * 14.0f);
        w->shake_mag = fmaxf(w->shake_mag, 1.3f);
        w->angry_fx_t += dt;
        if (w->angry_fx_t >= 0.038f) {
            w->angry_fx_t = 0.0f;
            spawn_kin_part(KIN_COLS(&w->sparks, CAP_SPARKS), w,
                           w->bx + (rng_fx(w) - 0.5f) * 20.0f, w->by + 10.0f + rng_fx(w) * 8.0f,
                           (rng_fx(w) - 0.5f) * 80.0f, 90.0f + rng_fx(w) * 110.0f,
                           7.0f + rng_fx(w) * 5.0f, 0.34f, 0.0f,
                           1.0f, 0.48f + 0.38f * rng_fx(w), 0.24f, 0.92f, 0u);
        }
    } else {
        float g_scale = (w->moon_t > 0.0f ? 0.75f : 1.0f);
        if (w->umbrella_t > 0.0f && w->vy > 0.0f) g_scale *= 0.42f; /* Leaf Umbrella gentle glide */
        w->vy += GRAVITY * g_scale * dt;
        if (w->umbrella_t > 0.0f && w->vy > 320.0f) w->vy = 320.0f;
    }
    w->bx += w->vx * dt;
    w->by += w->vy * dt;
    w->spin += (w->vx / BALL_R) * dt;

    if (wrap_on) {
        if (w->bx < 0.0f)          { w->bx += LOGICAL_W; trigger_wrap_fx(w, au); }
        else if (w->bx >= LOGICAL_W) { w->bx -= LOGICAL_W; trigger_wrap_fx(w, au); }
    } else {
        if (w->bx < BALL_R) {
            w->bx = BALL_R;
            if (w->vx < 0.0f) { trigger_wall_bonk(w, au, 2.0f, 1.0f); w->vx = -w->vx * 0.4f; }
        } else if (w->bx > LOGICAL_W - BALL_R) {
            w->bx = LOGICAL_W - BALL_R;
            if (w->vx > 0.0f) { trigger_wall_bonk(w, au, LOGICAL_W - 2.0f, -1.0f); w->vx = -w->vx * 0.4f; }
        }
    }

    for (int i = (int)TRAIL_LEN - 1; i >= 1; i--) {
        w->trail_x[i] = w->trail_x[i - 1];
        w->trail_y[i] = w->trail_y[i - 1];
    }
    w->trail_x[0] = w->bx; w->trail_y[0] = w->by;
    if (w->trail_n < TRAIL_LEN) w->trail_n++;

    if (w->combo >= 5) {
        w->streak_spark_t += dt;
        float interval = (w->combo >= 10) ? 0.055f : 0.090f;
        if (w->streak_spark_t >= interval) {
            w->streak_spark_t = 0.0f;
            float sg = (w->combo >= 10) ? 0.92f : 0.82f;
            float sb = (w->combo >= 10) ? 0.56f : 0.40f;
            spawn_kin_part(KIN_COLS(&w->sparks, CAP_SPARKS), w,
                           w->bx + (rng_fx(w) - 0.5f) * 18.0f, w->by + 8.0f + (rng_fx(w) - 0.5f) * 8.0f,
                           (rng_fx(w) - 0.5f) * 46.0f, 38.0f + rng_fx(w) * 48.0f,
                           6.0f + rng_fx(w) * 4.5f, 0.36f, 0.0f, 1.0f, sg, sb, 0.85f, 0u);
        }
    } else {
        w->streak_spark_t = 0.0f;
    }

    /* Update moving platforms in a single dense SoA pass */
    plat_move_soa(w->moving.x, w->moving.dir, w->moving.w, w->moving.speed, w->moving.count, dt);

    /* Elevator tiles: vertical sine around base_y. */
    for (uint32_t ei = 0; ei < w->elev.count; ei++) {
        w->elev.phase[ei] += dt * w->elev.speed[ei];
        w->elev.y[ei] = w->elev.base_y[ei] + sinf(w->elev.phase[ei]) * w->elev.amp[ei];
    }
    /* Phase/flip cycles quicken with Ascension level. */
    float asc_now = (float)ascension_at_m(w->max_height * 0.1f);
    float ph_scale = 1.0f / (1.0f + asc_now * 0.07f);
    float flip_scale = 1.0f / (1.0f + asc_now * 0.06f);
    float flip_hazard_at = 2.9f * flip_scale;
    /* Phase tiles: 1.6s solid -> 0.45s shimmer -> 1.1s ghost (y hidden = no collision). */
    for (uint32_t pi = 0; pi < w->solid.count; pi++) {
        if (w->solid.variant[pi] != 4u) continue;
        w->solid.phase[pi] += dt;
        float cyc = 3.15f * ph_scale;
        if (w->solid.phase[pi] >= cyc) w->solid.phase[pi] -= cyc;
        w->solid.y[pi] = (w->solid.phase[pi] >= 2.05f * ph_scale) ? 1.0e6f : w->solid.base_y[pi];
    }
    /* Flip tiles: 2.4s safe -> 0.5s warning -> hazard (y hidden; hazard checked below). */
    for (uint32_t fi = 0; fi < w->flip.count; fi++) {
        w->flip.phase[fi] += dt;
        float cyc = 4.5f * flip_scale;
        if (w->flip.phase[fi] >= cyc) w->flip.phase[fi] -= cyc;
        w->flip.y[fi] = (w->flip.phase[fi] >= flip_hazard_at) ? 1.0e6f : w->flip.base_y[fi];
    }

    /* Speed streaks + wind audio while rocketing upward. */
    if (w->vy < -1000.0f) {
        w->wind_t -= dt;
        if (w->wind_t <= 0.0f) {
            w->wind_t = 0.28f;
            audio_play(au, SND_WIND, clampf((-w->vy - 1000.0f) / 600.0f, 0.0f, 1.0f));
            spawn_kin_part(KIN_COLS(&w->sparks, CAP_SPARKS), w,
                           w->bx + (rng_fx(w) - 0.5f) * 34.0f, w->by + 16.0f,
                           -w->vx * 0.15f, 260.0f + rng_fx(w) * 120.0f,
                           11.0f, 0.30f, 0.0f, 1.0f, 0.97f, 0.88f, 0.75f, 0u);
        }
    }

    /* One-way platform landing test (outer vy > 0 check removes branch inside table scans) */
    if (w->vy > 0.0f) {
        int32_t hi = plat_find_hit_soa(w->spring.x, w->spring.y, w->spring.w, w->spring.count, w->bx, prev_y, w->by, wrap_on);
        if (hi >= 0) {
            uint32_t idx = (uint32_t)hi;
            w->by = w->spring.y[idx] - BALL_R;
            apply_common_landing(w, au, cols_spring(&w->spring), idx, true, false);
        } else if ((hi = plat_find_hit_soa(w->solid.x, w->solid.y, w->solid.w, w->solid.count, w->bx, prev_y, w->by, wrap_on)) >= 0) {
            uint32_t idx = (uint32_t)hi;
            w->by = w->solid.y[idx] - BALL_R;
            apply_common_landing(w, au, cols_solid(&w->solid), idx, false, false);
            spawn_burst(KIN_COLS(&w->puffs, CAP_PUFFS), w, w->bx, w->solid.y[idx], 0.85f, 0.96f, 0.88f, 7, 145.0f, true, true);
            if (w->solid.variant[idx] == 3u) { /* frost: slippery skate */
                w->frost_t = 0.55f;
                spawn_float(w, w->bx, w->solid.y[idx] - 30.0f, "FROST!", 0.65f, 0.90f, 1.0f, 1.05f);
                spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, w->bx, w->solid.y[idx], 0.70f, 0.92f, 1.0f, 8, 210.0f, true, false);
                audio_play(au, SND_BONK, 1.8f);
            } else if (w->solid.variant[idx] == 6u) { /* chevron conveyor kick */
                w->vx = clampf(w->vx + 240.0f, -MAX_VX, MAX_VX);
                spawn_float(w, w->bx, w->solid.y[idx] - 30.0f, "ZOOM!", 0.45f, 0.96f, 0.92f, 1.08f);
            } else if (w->solid.variant[idx] == 7u) { /* wind updraft tile */
                w->vy = BOUNCE_VY * 1.24f;
                w->jump_help_charges = 1u;
                w->squash_x = 1.38f; w->squash_y = 0.62f;
                spawn_ring(w, w->bx, w->solid.y[idx], 26.0f, 0.36f, 0.52f, 0.92f, 1.0f, 0.90f);
                spawn_float(w, w->bx, w->solid.y[idx] - 30.0f, "UPDRAFT!", 0.58f, 0.94f, 1.0f, 1.12f);
                audio_play(au, SND_WIND, 1.1f);
            } else if (w->solid.variant[idx] == 8u) { /* warp twin-bounce tile */
                float old_x = w->solid.x[idx];
                float nw_x = old_x + (rng_fx(w) < 0.5f ? -145.0f : 145.0f);
                if (nw_x < PLAT_EDGE_MARGIN) nw_x += LOGICAL_W - w->solid.w[idx] - PLAT_EDGE_MARGIN * 2.0f;
                if (nw_x > LOGICAL_W - w->solid.w[idx] - PLAT_EDGE_MARGIN) nw_x -= LOGICAL_W - w->solid.w[idx] - PLAT_EDGE_MARGIN * 2.0f;
                w->solid.x[idx] = clampf(nw_x, PLAT_EDGE_MARGIN, LOGICAL_W - w->solid.w[idx] - PLAT_EDGE_MARGIN);
                w->bonus_score += 40;
                spawn_ring(w, old_x + w->solid.w[idx] * 0.5f, w->solid.y[idx], 24.0f, 0.34f, 0.95f, 0.52f, 1.0f, 0.88f);
                spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, w->solid.x[idx] + w->solid.w[idx] * 0.5f, w->solid.y[idx], 0.95f, 0.58f, 1.0f, 10, 220.0f, true, false);
                spawn_float(w, w->bx, w->solid.y[idx] - 28.0f, "WARP +40!", 0.96f, 0.62f, 1.0f, 1.10f);
                audio_play(au, SND_GEM, 1.25f);
            } else if (w->solid.variant[idx] == 9u) { /* 2-hit crystal glass: first hit cracks */
                w->solid.variant[idx] = 47u;
                w->bonus_score += 25;
                spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, w->bx, w->solid.y[idx], 0.72f, 0.94f, 1.0f, 7, 170.0f, true, false);
                spawn_float(w, w->bx, w->solid.y[idx] - 26.0f, "CRACK!", 0.78f, 0.95f, 1.0f, 1.02f);
                audio_play(au, SND_BONK, 1.6f);
            } else if (w->solid.variant[idx] == 47u) { /* cracked glass: second hit shatters */
                float gy = w->solid.y[idx];
                spawn_burst(KIN_COLS(&w->shards, CAP_SHARDS), w, w->bx, gy, 0.72f, 0.94f, 1.0f, 10, 240.0f, true, false);
                spawn_float(w, w->bx, gy - 26.0f, "SHATTER!", 0.78f, 0.95f, 1.0f, 1.05f);
                audio_play(au, SND_CRUMBLE, 1.1f);
                uint32_t last = --w->solid.count;
                if (idx != last) {
                    plat_swap_row(cols_solid(&w->solid), idx, last);
                    w->solid.variant[idx] = w->solid.variant[last];
                    w->solid.base_y[idx]  = w->solid.base_y[last];
                    w->solid.phase[idx]   = w->solid.phase[last];
                }
            } else if (w->solid.variant[idx] == 44u) { /* Blooming Bud -> Open! */
                w->solid.variant[idx] = 45u;
                w->vy = BOUNCE_VY * 1.22f;
                w->bonus_score += 75;
                spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, w->bx, w->solid.y[idx], 1.0f, 0.75f, 0.88f, 12, 240.0f, true, false);
                spawn_float(w, w->bx, w->solid.y[idx] - 28.0f, "BLOOM +75!", 1.0f, 0.82f, 0.92f, 1.12f);
                audio_play(au, SND_GEM, 1.3f);
            } else if (w->solid.variant[idx] == 46u) { /* Rainbow Bridge! */
                w->bonus_score += 100;
                w->run_coins += 3;
                spawn_ring(w, w->bx, w->solid.y[idx], 24.0f, 0.35f, 1.0f, 0.86f, 0.55f, 0.9f);
                spawn_float(w, w->bx, w->solid.y[idx] - 28.0f, "RAINBOW +100!", 1.0f, 0.92f, 0.65f, 1.15f);
            } else if (w->solid.variant[idx] == 14u || w->solid.variant[idx] == 15u) { /* Rainy Lilypad/Puddle splash */
                spawn_ring(w, w->bx, w->solid.y[idx], 22.0f, 0.32f, 0.68f, 0.95f, 1.0f, 0.85f);
            }
        } else if ((hi = plat_find_hit_soa(w->moving.x, w->moving.y, w->moving.w, w->moving.count, w->bx, prev_y, w->by, wrap_on)) >= 0) {
            uint32_t idx = (uint32_t)hi;
            w->by = w->moving.y[idx] - BALL_R;
            apply_common_landing(w, au, cols_moving(&w->moving), idx, false, false);
            spawn_burst(KIN_COLS(&w->puffs, CAP_PUFFS), w, w->bx, w->moving.y[idx], 0.74f, 0.88f, 1.0f, 7, 150.0f, true, true);
        } else if ((hi = plat_find_hit_soa(w->crumble.x, w->crumble.y, w->crumble.w, w->crumble.count, w->bx, prev_y, w->by, wrap_on)) >= 0) {
            uint32_t idx = (uint32_t)hi;
            float cx = w->bx, cy = w->crumble.y[idx];
            float px = w->crumble.x[idx], pw = w->crumble.w[idx];
            w->by = cy - BALL_R;
            apply_common_landing(w, au, cols_crumble(&w->crumble), idx, false, true);
            if (w->shield_t > 0.0f) {
                spawn_burst(KIN_COLS(&w->puffs, CAP_PUFFS), w, cx, cy, 1.0f, 0.90f, 0.52f, 8, 160.0f, true, true);
            } else {
                w->bloom_boost = fmaxf(w->bloom_boost, 0.25f);
                audio_play(au, SND_CRUMBLE, 1.0f);
                spawn_burst(KIN_COLS(&w->puffs, CAP_PUFFS), w, cx, cy, 0.92f, 0.72f, 0.62f, 10, 180.0f, true, true);
                for (int k = 0; k < 4; k++) {
                    float sx = px + pw * (0.18f + 0.21f * (float)k);
                    float svx = ((float)k - 1.5f) * 68.0f + (rng_fx(w) - 0.5f) * 40.0f;
                    float svy = -70.0f - rng_fx(w) * 90.0f;
                    spawn_kin_part(KIN_COLS(&w->shards, CAP_SHARDS), w, sx, cy + 5.0f, svx, svy,
                                   16.0f, 0.72f, 980.0f, 1, 1, 1, 1, (uint8_t)(k & 1));
                }
                /* Existence-based deletion: unbroken rows only live in CrumblePlats */
                uint32_t last = --w->crumble.count;
                if (idx != last) plat_swap_row(cols_crumble(&w->crumble), idx, last);
            }
        } else if ((hi = plat_find_hit_soa(w->elev.x, w->elev.y, w->elev.w, w->elev.count, w->bx, prev_y, w->by, wrap_on)) >= 0) {
            uint32_t idx = (uint32_t)hi;
            w->by = w->elev.y[idx] - BALL_R;
            apply_common_landing(w, au, cols_elev(&w->elev), idx, false, false);
            spawn_burst(KIN_COLS(&w->puffs, CAP_PUFFS), w, w->bx, w->elev.y[idx], 1.0f, 0.94f, 0.78f, 6, 150.0f, true, true);
        } else if ((hi = plat_find_hit_soa(w->flip.x, w->flip.y, w->flip.w, w->flip.count, w->bx, prev_y, w->by, wrap_on)) >= 0) {
            uint32_t idx = (uint32_t)hi;
            w->by = w->flip.y[idx] - BALL_R;
            apply_common_landing(w, au, cols_flip(&w->flip), idx, false, false);
            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, w->bx, w->flip.y[idx], 0.72f, 0.62f, 1.0f, 7, 180.0f, true, false);
        }
    }

    /* Flip-tile hazard touch: falling onto the lava side costs a life
       (or smashes for +150 while shielded/angry). Routes through the
       fall-out rescue below by dropping the ball off-screen. */
    if (w->vy > 0.0f && w->life_invuln_t <= 0.0f) {
        for (uint32_t fi = 0; fi < w->flip.count; fi++) {
            if (w->flip.phase[fi] < flip_hazard_at) continue;
            float byy = w->flip.base_y[fi];
            bool crossed = (prev_y + BALL_R <= byy + 6.0f) && (w->by + BALL_R >= byy);
            float fdx = fabsf(w->bx - (w->flip.x[fi] + w->flip.w[fi] * 0.5f));
            if (wrap_on && fdx > LOGICAL_W * 0.5f) fdx = LOGICAL_W - fdx;
            if (crossed && fdx < w->flip.w[fi] * 0.5f + BALL_R * 0.6f) {
                float fcx = w->flip.x[fi] + w->flip.w[fi] * 0.5f;
                if (w->shield_t > 0.0f || w->angry_t > 0.0f) {
                    w->bonus_score += 150;
                    w->vy = BOUNCE_VY * 1.1f;
                    w->jump_help_charges = 1u;
                    w->by = byy - BALL_R;
                    spawn_float(w, fcx, byy - 30.0f, "SMASH +150!", 1.0f, 0.62f, 0.40f, 1.2f);
                    spawn_burst(KIN_COLS(&w->shards, CAP_SHARDS), w, fcx, byy, 1.0f, 0.55f, 0.30f, 10, 280.0f, true, false);
                    spawn_ring(w, fcx, byy, 22.0f, 0.36f, 1.0f, 0.55f, 0.30f, 0.9f);
                    add_shake(w, 5.0f);
                    audio_play(au, SND_BONK, 0.8f);
                } else {
                    spawn_float(w, fcx, byy - 30.0f, "OUCH!", 1.0f, 0.45f, 0.27f, 1.2f);
                    w->by = w->camera_y + w->logical_h + 60.0f;
                    w->vy = 600.0f;
                }
                w->flip.phase[fi] = 0.0f;
                w->flip.y[fi] = w->flip.base_y[fi];
                break;
            }
        }
    }

    /* Star Bumper orbs: 360-degree mid-air saver. */
    {
        float br2 = (BALL_R + 24.0f) * (BALL_R + 24.0f);
        for (int32_t i = (int32_t)w->bumps.count - 1; i >= 0; i--) {
            uint32_t ui = (uint32_t)i;
            w->bumps.bob[ui] += dt * 4.2f;
            float dx = w->bumps.x[ui] - w->bx, dy = w->bumps.y[ui] - w->by;
            if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
            if (dx * dx + dy * dy < br2) {
                float px = w->bumps.x[ui], py = w->bumps.y[ui];
                pickup_swap_remove(cols_power(&w->bumps), ui);
                w->vy = BOUNCE_VY * 1.05f;
                w->jump_help_charges = 1u;
                w->bonus_score += 75;
                w->squash_x = 1.40f; w->squash_y = 0.60f;
                w->happy_t = 0.6f;
                add_shake(w, 4.5f);
                w->flash = fmaxf(w->flash, 0.08f);
                w->bloom_boost = fmaxf(w->bloom_boost, 0.7f);
                spawn_ring(w, px, py, 26.0f, 0.38f, 0.75f, 0.88f, 1.0f, 0.9f);
                spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, px, py, 0.75f, 0.88f, 1.0f, 14, 320.0f, false, false);
                spawn_float(w, px, py - 24.0f, "STAR +75!", 0.75f, 0.88f, 1.0f, 1.15f);
                audio_play(au, SND_STREAK, 1.6f);
            }
        }
    }

    /* Angry gem magnet & collection over contiguous GemTable */
    float eff_r = BALL_R * (w->giant_t > 0.0f ? 1.42f : 1.0f);
    float hit_r2 = (eff_r + 14.0f) * (eff_r + 14.0f);
    for (int32_t i = (int32_t)w->gems.count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        w->gems.bob[ui] += dt * 4.2f;
        float dx = w->gems.x[ui] - w->bx;
        float dy = w->gems.y[ui] - w->by;
        if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
        float d2 = dx * dx + dy * dy;
        if ((w->angry_t > 0.0f || w->magnet_t > 0.0f) && d2 < 92.0f * 92.0f && d2 > 4.0f) {
            float inv = 480.0f * dt / sqrtf(d2);
            w->gems.x[ui] -= dx * inv;
            w->gems.y[ui] -= dy * inv;
        }
        if (d2 < hit_r2) {
            float gx = w->gems.x[ui], gy = w->gems.y[ui];
            pickup_swap_remove(cols_gems(&w->gems), ui);
            int32_t pts = (w->angry_t > 0.0f) ? 100 : 50;
            if (w->angry_t > 0.0f) w->bonus_score += 50;
            w->gem_score += 50;
            w->run_gems++;
            w->run_coins++;
            w->score_pop = 1.0f;
            w->flash = fmaxf(w->flash, 0.05f);
            w->bloom_boost = fmaxf(w->bloom_boost, 0.55f);
            spawn_ring(w, gx, gy, 14.0f, 0.30f, 1.0f, 0.85f, 0.35f, 0.9f);
            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, gx, gy, 1.0f, 0.86f, 0.38f, 12, 250.0f, false, false);
            spawn_float(w, gx, gy - 12.0f, (pts == 100) ? "+100" : "+50", 1.0f, 0.88f, 0.38f, 1.0f);
            add_shake(w, 2.8f);
            audio_play(au, SND_GEM, 1.0f);
        }
    }

    /* Chilis (Angry Mode) — runs 0 iterations when none exist */
    for (int32_t i = (int32_t)w->chilis.count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        w->chilis.bob[ui] += dt * 4.2f;
        float dx = w->chilis.x[ui] - w->bx, dy = w->chilis.y[ui] - w->by;
        if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
        if (dx * dx + dy * dy < hit_r2) {
            float px = w->chilis.x[ui], py = w->chilis.y[ui];
            pickup_swap_remove(cols_power(&w->chilis), ui);
            w->angry_t = 4.0f; w->angry_fx_t = 0.0f;
            w->run_chilis++;
            /* Anger mode is about doubled gems and smash power, not a super jump. */
            w->vy = fminf(w->vy, BOUNCE_VY);
            w->squash_x = 0.80f; w->squash_y = 1.24f; w->happy_t = 0.0f;
            w->bloom_boost = fmaxf(w->bloom_boost, 0.85f);
            add_shake(w, 8.0f);
            spawn_ring(w, px, py, 24.0f, 0.38f, 1.0f, 0.45f, 0.24f, 0.90f);
            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, px, py, 1.0f, 0.56f, 0.24f, 18, 380.0f, true, false);
            spawn_float(w, px, py - 18.0f, "ANGRY 2X!", 1.0f, 0.52f, 0.28f, 1.22f);
            audio_play(au, SND_ANGRY, 1.0f);
        }
    }

    /* Shields (Protected Mode) */
    for (int32_t i = (int32_t)w->shields.count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        w->shields.bob[ui] += dt * 4.2f;
        float dx = w->shields.x[ui] - w->bx, dy = w->shields.y[ui] - w->by;
        if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
        if (dx * dx + dy * dy < hit_r2) {
            float px = w->shields.x[ui], py = w->shields.y[ui];
            pickup_swap_remove(cols_power(&w->shields), ui);
            w->shield_t = 9.0f;
            w->happy_t = fmaxf(w->happy_t, 0.55f);
            w->bloom_boost = fmaxf(w->bloom_boost, 0.55f);
            add_shake(w, 3.5f);
            spawn_ring(w, px, py, 22.0f, 0.36f, 1.0f, 0.88f, 0.44f, 0.90f);
            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, px, py, 1.0f, 0.90f, 0.48f, 14, 280.0f, true, false);
            spawn_float(w, px, py - 16.0f, "SHIELD!", 1.0f, 0.92f, 0.48f, 1.18f);
            audio_play(au, SND_SHIELD, 1.0f);
        }
    }

    /* Life Refills */
    for (int32_t i = (int32_t)w->hearts.count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        w->hearts.bob[ui] += dt * 4.2f;
        float dx = w->hearts.x[ui] - w->bx, dy = w->hearts.y[ui] - w->by;
        if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
        if (dx * dx + dy * dy < hit_r2) {
            float px = w->hearts.x[ui], py = w->hearts.y[ui];
            pickup_swap_remove(cols_power(&w->hearts), ui);
            if (w->lives < world_max_lives(w)) {
                w->lives++; w->life_pop_t = 1.0f;
                spawn_float(w, px, py - 16.0f, "+1 LIFE!", 1.0f, 0.56f, 0.54f, 1.20f);
            } else {
                w->bonus_score += 100;
                spawn_float(w, px, py - 16.0f, "+100", 1.0f, 0.72f, 0.60f, 1.15f);
            }
            w->happy_t = fmaxf(w->happy_t, 0.60f);
            w->score_pop = 1.0f;
            w->bloom_boost = fmaxf(w->bloom_boost, 0.55f);
            add_shake(w, 3.0f);
            spawn_ring(w, px, py, 22.0f, 0.36f, 1.0f, 0.48f, 0.46f, 0.90f);
            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, px, py, 1.0f, 0.52f, 0.48f, 14, 280.0f, true, false);
            audio_play(au, SND_LIFE_UP, 1.0f);
        }
    }

    /* Magnets: timed gem attraction (angry-mode pull on a timer). */
    for (int32_t i = (int32_t)w->magnets.count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        w->magnets.bob[ui] += dt * 4.2f;
        float dx = w->magnets.x[ui] - w->bx, dy = w->magnets.y[ui] - w->by;
        if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
        if (dx * dx + dy * dy < hit_r2) {
            float px = w->magnets.x[ui], py = w->magnets.y[ui];
            pickup_swap_remove(cols_power(&w->magnets), ui);
            w->magnet_t = 6.0f;
            spawn_float(w, px, py - 18.0f, "MAGNET!", 0.55f, 0.72f, 1.0f, 1.18f);
            spawn_ring(w, px, py, 22.0f, 0.36f, 0.55f, 0.72f, 1.0f, 0.9f);
            add_shake(w, 3.0f);
            audio_play(au, SND_SHIELD, 1.4f);
        }
    }

    /* Coins: shop currency pickups. */
    for (int32_t i = (int32_t)w->coins_tbl.count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        w->coins_tbl.bob[ui] += dt * 4.2f;
        float dx = w->coins_tbl.x[ui] - w->bx, dy = w->coins_tbl.y[ui] - w->by;
        if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
        if (dx * dx + dy * dy < hit_r2) {
            float px = w->coins_tbl.x[ui], py = w->coins_tbl.y[ui];
            pickup_swap_remove(cols_power(&w->coins_tbl), ui);
            int32_t c_gain = 5 * (w->clover_t > 0.0f ? 2 : 1);
            w->run_coins += c_gain;
            spawn_float(w, px, py - 16.0f, c_gain > 5 ? "+10 COINS" : "+5 COINS", 1.0f, 0.84f, 0.30f, 1.1f);
            spawn_ring(w, px, py, 16.0f, 0.30f, 1.0f, 0.84f, 0.30f, 0.9f);
            audio_play(au, SND_GEM, 1.5f);
        }
    }

    /* Treasure chests: jackpot coin pickups past 2000m. */
    for (int32_t i = (int32_t)w->chests.count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        w->chests.bob[ui] += dt * 4.2f;
        float dx = w->chests.x[ui] - w->bx, dy = w->chests.y[ui] - w->by;
        if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
        if (dx * dx + dy * dy < hit_r2) {
            float px = w->chests.x[ui], py = w->chests.y[ui];
            pickup_swap_remove(cols_power(&w->chests), ui);
            w->run_coins += 25;
            w->bonus_score += 100;
            spawn_float(w, px, py - 18.0f, "JACKPOT +25!", 1.0f, 0.84f, 0.30f, 1.2f);
            spawn_ring(w, px, py, 24.0f, 0.40f, 1.0f, 0.84f, 0.30f, 0.9f);
            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, px, py, 1.0f, 0.84f, 0.30f, 16, 300.0f, false, false);
            add_shake(w, 4.0f);
            audio_play(au, SND_STREAK, 1.8f);
        }
    }

    /* Portals: warp 100m upward past 10000m altitude. */
    for (int32_t i = (int32_t)w->portals.count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        w->portals.bob[ui] += dt * 4.2f;
        float dx = w->portals.x[ui] - w->bx, dy = w->portals.y[ui] - w->by;
        if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
        if (dx * dx + dy * dy < hit_r2) {
            float px = w->portals.x[ui];
            pickup_swap_remove(cols_power(&w->portals), ui);
            w->by -= 1000.0f;
            w->prev_by = w->by;
            w->vy = BOUNCE_VY * 1.2f;
            w->camera_y = w->by - w->logical_h * 0.44f;
            w->prev_camera_y = w->camera_y;
            spawn_float(w, px, w->by - 24.0f, "PORTAL +100M!", 0.70f, 0.85f, 1.0f, 1.2f);
            spawn_ring(w, px, w->by, 30.0f, 0.42f, 0.70f, 0.85f, 1.0f, 0.9f);
            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, px, w->by, 0.70f, 0.85f, 1.0f, 16, 340.0f, false, false);
            w->flash = fmaxf(w->flash, 0.12f);
            audio_play(au, SND_WIND, 1.0f);
        }
    }

    /* Moon tokens: trigger Moon Drift (low gravity) on demand. */
    for (int32_t i = (int32_t)w->moons.count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        w->moons.bob[ui] += dt * 4.2f;
        float dx = w->moons.x[ui] - w->bx, dy = w->moons.y[ui] - w->by;
        if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
        if (dx * dx + dy * dy < hit_r2) {
            float px = w->moons.x[ui], py = w->moons.y[ui];
            pickup_swap_remove(cols_power(&w->moons), ui);
            w->moon_t = 12.0f;
            spawn_float(w, px, py - 18.0f, "MOON DRIFT!", 0.85f, 0.90f, 1.0f, 1.18f);
            spawn_ring(w, px, py, 22.0f, 0.36f, 0.85f, 0.90f, 1.0f, 0.9f);
            audio_play(au, SND_STREAK, 1.1f);
        }
    }

    /* Giant Berry: temporary size boost + wider catch + hazard smash. */
    for (int32_t i = (int32_t)w->giants.count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        w->giants.bob[ui] += dt * 4.2f;
        float dx = w->giants.x[ui] - w->bx, dy = w->giants.y[ui] - w->by;
        if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
        if (dx * dx + dy * dy < hit_r2) {
            float px = w->giants.x[ui], py = w->giants.y[ui];
            pickup_swap_remove(cols_power(&w->giants), ui);
            w->giant_t = 8.0f;
            w->bonus_score += 100;
            w->happy_t = fmaxf(w->happy_t, 0.7f);
            w->squash_x = 1.25f; w->squash_y = 0.82f;
            spawn_float(w, px, py - 18.0f, "GIANT BOOST!", 1.0f, 0.78f, 0.25f, 1.22f);
            spawn_ring(w, px, py, 26.0f, 0.38f, 1.0f, 0.80f, 0.28f, 0.9f);
            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, px, py, 1.0f, 0.80f, 0.30f, 14, 280.0f, true, false);
            add_shake(w, 4.5f);
            audio_play(au, SND_LIFE_UP, 1.15f);
        }
    }

    /* Caged Songbirds: bump/touch to free the bird! */
    for (int32_t i = (int32_t)w->cages.count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        w->cages.bob[ui] += dt * 3.0f;
        float dx = w->cages.x[ui] - w->bx, dy = w->cages.y[ui] - w->by;
        if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
        if (dx * dx + dy * dy < (eff_r + 22.0f) * (eff_r + 22.0f)) {
            float px = w->cages.x[ui], py = w->cages.y[ui];
            uint8_t bv = bird_variant_for(px, py);
            pickup_swap_remove(cols_power(&w->cages), ui);
            if (w->birds.count < CAP_BIRDS) {
                uint32_t bi = w->birds.count++;
                w->birds.x[bi]       = px;
                w->birds.y[bi]       = py;
                w->birds.vx[bi]      = (rng_f(w) < 0.5f ? -1.0f : 1.0f) * 55.0f;
                w->birds.vy[bi]      = -240.0f;
                w->birds.life[bi]    = 2.6f;
                w->birds.variant[bi] = bv;
            }
            (void)mu_bignum_add_u64(&w->save.totals.birds, 1u);
            w->run_birds++;
            w->run_coins += 15;
            w->bonus_score += 150;
            w->happy_t = fmaxf(w->happy_t, 0.8f);
            static const char *const FREED_MSG[BIRD_COLOR_COUNT] = {
                "BIRD FREED +15!", "GOLD BIRD +15!", "ROSE BIRD +15!", "MINT BIRD +15!",
                "VIOLET BIRD +15!", "CORAL BIRD +15!", "SNOW BIRD +15!", "NIGHT BIRD +15!",
                "BUNNY FREED +15!", "KITTY FREED +15!", "PUPPY FREED +15!", "PANDA FREED +15!",
                "FOX FREED +15!", "FROGGY FREED +15!", "OWL FREED +15!", "STAR PAL +15!",
                "PENGUIN FREED +15!", "KOALA FREED +15!", "BEAR CUB +15!", "DUCKLING +15!",
                "AXOLOTL +15!", "UNICORN +15!", "FAIRY PAL +15!", "ASTRO PAL +15!",
            };
            spawn_float(w, px, py - 20.0f, FREED_MSG[bv % BIRD_COLOR_COUNT], 0.55f, 0.92f, 1.0f, 1.22f);
            spawn_ring(w, px, py, 28.0f, 0.42f, 0.55f, 0.92f, 1.0f, 0.95f);
            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, px, py, 0.65f, 0.95f, 1.0f, 14, 280.0f, true, false);
            audio_play(au, SND_STREAK, 1.6f);
        }
    }
    /* Freed Songbirds: flutter upward joyfully */
    for (int32_t i = (int32_t)w->birds.count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        w->birds.life[ui] -= dt;
        w->birds.x[ui] += w->birds.vx[ui] * dt;
        w->birds.y[ui] += w->birds.vy[ui] * dt;
        w->birds.vy[ui] -= 35.0f * dt;
        if (w->birds.life[ui] <= 0.0f) {
            uint32_t last = --w->birds.count;
            if (ui != last) {
                w->birds.x[ui] = w->birds.x[last]; w->birds.y[ui] = w->birds.y[last];
                w->birds.vx[ui] = w->birds.vx[last]; w->birds.vy[ui] = w->birds.vy[last];
                w->birds.life[ui] = w->birds.life[last];
                w->birds.variant[ui] = w->birds.variant[last];
            }
        }
    }

    /* Leaf Umbrellas: gentle glide + auto-deflect rain hazards */
    for (int32_t i = (int32_t)w->umbrellas.count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        w->umbrellas.bob[ui] += dt * 4.0f;
        float dx = w->umbrellas.x[ui] - w->bx, dy = w->umbrellas.y[ui] - w->by;
        if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
        if (dx * dx + dy * dy < hit_r2) {
            float px = w->umbrellas.x[ui], py = w->umbrellas.y[ui];
            pickup_swap_remove(cols_power(&w->umbrellas), ui);
            w->umbrella_t = 9.0f;
            spawn_float(w, px, py - 18.0f, "UMBRELLA!", 0.55f, 0.95f, 0.68f, 1.18f);
            spawn_ring(w, px, py, 24.0f, 0.36f, 0.55f, 0.95f, 0.68f, 0.9f);
            audio_play(au, SND_SHIELD, 1.2f);
        }
    }

    /* Lucky Clovers: 2x coins for 10s */
    for (int32_t i = (int32_t)w->clovers.count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        w->clovers.bob[ui] += dt * 4.2f;
        float dx = w->clovers.x[ui] - w->bx, dy = w->clovers.y[ui] - w->by;
        if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
        if (dx * dx + dy * dy < hit_r2) {
            float px = w->clovers.x[ui], py = w->clovers.y[ui];
            pickup_swap_remove(cols_power(&w->clovers), ui);
            w->clover_t = 10.0f;
            spawn_float(w, px, py - 18.0f, "2X COINS!", 0.55f, 0.95f, 0.58f, 1.18f);
            spawn_ring(w, px, py, 22.0f, 0.35f, 0.55f, 0.95f, 0.58f, 0.9f);
            audio_play(au, SND_LIFE_UP, 1.3f);
        }
    }

    /* Musical Notes: up/down walk a pentatonic ladder, both pay +60/+2. */
    collect_notes(w, au, &w->notes_up,   +1, hit_r2, wrap_on, dt);
    collect_notes(w, au, &w->notes_down, -1, hit_r2, wrap_on, dt);

    /* Ambient 17-season particles + Rainy Season water-tile droplet splashes! */
    w->ambient_t += dt;
    if (w->ambient_t >= 0.11f) {
        w->ambient_t = 0.0f;
        int theme = season_at(w->max_height);
        float ar = 1.0f, ag = 0.95f, ab = 0.75f, vy0 = -28.0f;
        KinPartCols cols = KIN_COLS(&w->puffs, CAP_PUFFS);
        switch (theme) {
            case 0: ar = 1.00f; ag = 0.72f; ab = 0.86f; vy0 =  28.0f; break; /* Spring petals */
            case 1: case 5: ar = 1.00f; ag = 0.95f; ab = 0.65f; vy0 = -30.0f; break; /* Meadow/Sunflower pollen */
            case 2: case 3: ar = 0.72f; ag = 0.94f; ab = 1.00f; vy0 = 220.0f; cols = KIN_COLS(&w->sparks, CAP_SPARKS); break; /* Rainy/Monsoon */
            case 4: ar = 0.98f; ag = 0.84f; ab = 0.52f; vy0 = -22.0f; break; /* Desert dust */
            case 6: ar = 0.72f; ag = 0.96f; ab = 0.68f; vy0 =  24.0f; break; /* Bamboo leaves */
            case 7: ar = 0.86f; ag = 0.72f; ab = 1.00f; vy0 =  26.0f; break; /* Lavender petals */
            case 8: ar = 0.68f; ag = 0.98f; ab = 0.92f; vy0 = -26.0f; break; /* Sea-glass bubbles */
            case 9: ar = 1.00f; ag = 0.58f; ab = 0.26f; vy0 =  32.0f; break; /* Autumn leaves */
            case 10:ar = 1.00f; ag = 0.80f; ab = 0.42f; vy0 = -48.0f; cols = KIN_COLS(&w->sparks, CAP_SPARKS); break; /* Lanterns */
            case 11:ar = 0.75f; ag = 0.90f; ab = 1.00f; vy0 = -30.0f; cols = KIN_COLS(&w->sparks, CAP_SPARKS); break; /* Crystal */
            case 12:ar = 1.00f; ag = 0.82f; ab = 0.94f; vy0 =  24.0f; break; /* Candy sparkles */
            case 13:ar = 0.94f; ag = 0.98f; ab = 1.00f; vy0 =  48.0f; break; /* Winter snow */
            case 14:ar = 1.00f; ag = 0.55f; ab = 0.22f; vy0 = -65.0f; cols = KIN_COLS(&w->sparks, CAP_SPARKS); break; /* Embers */
            case 17: { /* Candy World sugar sparkles */
                float pick = rng_fx(w);
                if (pick < 0.33f)      { ar = 1.00f; ag = 0.58f; ab = 0.82f; }
                else if (pick < 0.66f) { ar = 0.54f; ag = 0.98f; ab = 0.88f; }
                else                   { ar = 1.00f; ag = 0.94f; ab = 0.56f; }
                vy0 = 26.0f;
                cols = KIN_COLS(&w->sparks, CAP_SPARKS);
                break;
            }
            case 18:ar = 0.72f; ag = 0.96f; ab = 1.00f; vy0 = -56.0f; break; /* Underwater rising bubbles */
            case 19:ar = 1.00f; ag = 0.97f; ab = 0.99f; vy0 = -16.0f; break; /* Cotton fluffy wisps */
            case 20: /* Midnight Garden: fireflies are drawn as their own glowing
                        sprites below, so no star-shaped ambient motes here. */
                break;
            case 21: ar = 0.62f; ag = 1.00f; ab = 0.82f; vy0 = -24.0f;
                     cols = KIN_COLS(&w->sparks, CAP_SPARKS); break; /* Mushroom spores */
            default:ar = 0.84f; ag = 0.92f; ab = 1.00f; vy0 = -28.0f; cols = KIN_COLS(&w->sparks, CAP_SPARKS); break; /* Shrine/Cosmos */
        }
        bool from_top = (vy0 > 0.0f);
        float py2 = from_top ? (w->camera_y - 16.0f) : (w->camera_y + w->logical_h + 16.0f);
        float vy_rnd = from_top ? (vy0 + rng_fx(w) * 32.0f) : (vy0 - rng_fx(w) * 36.0f);
        float psz = (theme == 19) ? (7.5f + rng_fx(w) * 6.0f) : (4.5f + rng_fx(w) * 3.8f);
        spawn_kin_part(cols, w,
                       rng_fx(w) * LOGICAL_W, py2,
                       (rng_fx(w) - 0.5f) * 36.0f, vy_rnd,
                       psz, (theme == 19) ? 2.8f : 2.1f, 0.0f, ar, ag, ab, 0.62f, 0u);
        if (theme == 18 && rng_fx(w) < 0.42f) {
            float bx_b = 20.0f + rng_fx(w) * (LOGICAL_W - 40.0f);
            float by_b = w->camera_y + (0.25f + 0.65f * rng_fx(w)) * w->logical_h;
            spawn_ring(w, bx_b, by_b, 10.0f + rng_fx(w) * 10.0f, 0.55f, 0.75f, 0.97f, 1.00f, 0.58f);
        }
        /* Rainy Season: occasional visible raindrop splashing onto a water/lilypad tile! */
        if (theme == 2 && w->solid.count > 0u && rng_fx(w) < 0.45f) {
            uint32_t pi = (uint32_t)(rng_fx(w) * (float)w->solid.count);
            if (pi < w->solid.count) {
                float sx = w->solid.x[pi] + (0.15f + 0.70f * rng_fx(w)) * w->solid.w[pi];
                float sy = w->solid.y[pi] + w->solid.dip[pi] - 2.0f;
                spawn_ring(w, sx, sy, 14.0f, 0.34f, 0.72f, 0.96f, 1.0f, 0.75f);
            }
        }
    }

    /* Fair, telegraphed Rain events: alternating Gem Rain / Storm Drops / Moon / Wind. */
    if (w->rain_t > 0.0f) {
        w->rain_t -= dt;
        if (w->rain_kind == 1u) {
            w->rain_spawn_t -= dt;
            if (w->rain_spawn_t <= 0.0f && w->hazards.count < CAP_RAIN) {
                w->rain_spawn_t = 0.42f;
                uint32_t hi2 = w->hazards.count++;
                w->hazards.x[hi2]      = 24.0f + rng_f(w) * (LOGICAL_W - 48.0f);
                w->hazards.y[hi2]      = w->camera_y + 18.0f;
                w->hazards.vy[hi2]     = 210.0f + rng_f(w) * 80.0f;
                w->hazards.warn_t[hi2] = 0.75f;
            }
        }
    } else {
        w->rain_wait -= dt;
        if (w->rain_wait <= 0.0f && w->max_height > 3500.0f) {
            w->rain_wait = 24.0f + rng_f(w) * 14.0f;
            uint8_t ev = (uint8_t)(w->event_idx++ % 4u);
            if (ev == 0u) {
                if (w->banner_t < 0.25f) { w->banner_t = 2.0f; w->banner_kind = 0; snprintf(w->banner_text, sizeof w->banner_text, "GEM RAIN!"); }
                for (int k = 0; k < 10; k++) {
                    float gx = 30.0f + (float)k * ((LOGICAL_W - 60.0f) / 9.0f);
                    float gy = w->by - 230.0f - sinf((float)k * 0.7f) * 26.0f;
                    pickup_push(cols_gems(&w->gems), w, gx, gy);
                }
                audio_play(au, SND_STREAK, 1.3f);
            } else if (ev == 1u) {
                w->rain_t = 5.5f;
                w->rain_spawn_t = 0.0f;
                w->rain_kind = 1u;
                if (w->shield_t <= 0.0f) {
                    pickup_push(cols_power(&w->shields), w, clampf(w->bx + (rng_f(w) < 0.5f ? -70.0f : 70.0f), 32.0f, LOGICAL_W - 32.0f), w->by - 150.0f);
                }
                if (w->banner_t < 0.25f) { w->banner_t = 2.2f; w->banner_kind = 1; snprintf(w->banner_text, sizeof w->banner_text, "STORM DROPS!"); }
                audio_play(au, SND_LIFE_LOST, 1.0f);
            } else if (ev == 2u) {
                w->moon_t = 12.0f;
                if (w->banner_t < 0.25f) { w->banner_t = 2.2f; w->banner_kind = 0; snprintf(w->banner_text, sizeof w->banner_text, "MOON DRIFT!"); }
                audio_play(au, SND_STREAK, 1.1f);
            } else {
                w->gust_t = 8.0f;
                w->gust_dir = (rng_f(w) < 0.5f) ? -1.0f : 1.0f;
                if (w->banner_t < 0.25f) { w->banner_t = 2.2f; w->banner_kind = 0; snprintf(w->banner_text, sizeof w->banner_text, "SOLAR WIND!"); }
                audio_play(au, SND_WIND, 1.0f);
            }
        }
    }
    /* Hazard drops: telegraph -> fall -> stomp/deflect or hit test. */
    for (int32_t i = (int32_t)w->hazards.count - 1; i >= 0; i--) {
        uint32_t ui = (uint32_t)i;
        if (w->hazards.warn_t[ui] > 0.0f) {
            w->hazards.warn_t[ui] = fmaxf(0.0f, w->hazards.warn_t[ui] - dt);
            w->hazards.y[ui] = w->camera_y + 22.0f;
            continue;
        }
        w->hazards.y[ui] += w->hazards.vy[ui] * dt;
        float dx = w->hazards.x[ui] - w->bx, dy = w->hazards.y[ui] - w->by;
        if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
        bool dead = (w->hazards.y[ui] > w->camera_y + w->logical_h + 60.0f);
        if (!dead && dx * dx + dy * dy < (eff_r + 12.0f) * (eff_r + 12.0f)) {
            dead = true;
            bool stomp = (w->vy > -120.0f && w->by < w->hazards.y[ui] + 8.0f);
            if (w->shield_t > 0.0f || w->angry_t > 0.0f || w->giant_t > 0.0f || w->umbrella_t > 0.0f || stomp) {
                w->bonus_score += 150;
                if (stomp) w->vy = fminf(w->vy, BOUNCE_VY * 0.92f);
                spawn_burst(KIN_COLS(&w->shards, CAP_SHARDS), w, w->hazards.x[ui], w->hazards.y[ui], 0.95f, 0.65f, 0.95f, 8, 240.0f, true, false);
                spawn_ring(w, w->hazards.x[ui], w->hazards.y[ui], 18.0f, 0.30f, 0.95f, 0.70f, 1.0f, 0.9f);
                spawn_float(w, w->hazards.x[ui], w->hazards.y[ui] - 14.0f, stomp ? "BOUNCE +150!" : "BLOCKED!", 0.85f, 0.92f, 1.0f, 1.12f);
                audio_play(au, SND_BOUNCE, 1.3f);
            } else if (w->life_invuln_t <= 0.0f) {
                spawn_float(w, w->bx, w->by - 28.0f, "OUCH!", 1.0f, 0.55f, 0.35f, 1.15f);
                w->by = w->camera_y + w->logical_h + 60.0f;
                w->vy = 520.0f;
            }
        }
        if (dead) {
            uint32_t last = --w->hazards.count;
            if (ui != last) {
                w->hazards.x[ui]      = w->hazards.x[last];
                w->hazards.y[ui]      = w->hazards.y[last];
                w->hazards.vy[ui]     = w->hazards.vy[last];
                w->hazards.warn_t[ui] = w->hazards.warn_t[last];
            }
        }
    }

    /* Sky Chaser enemy (altitude threshold & speed scale with Difficulty). */
    {
        static const float CHASER_DUR = 9.0f;
        float cur_alt_m = w->max_height / 10.0f;
        uint8_t diff = save_difficulty(&w->save);
        float max_vx = (diff == DIFF_CHILL) ? 75.0f : (diff == DIFF_HARD) ? 110.0f : 90.0f;
        float climb_vy = (diff == DIFF_CHILL) ? 115.0f : (diff == DIFF_HARD) ? 155.0f : 135.0f;

        if (!w->chaser_active) {
            if (w->chaser_warn_t > 0.0f) {
                w->chaser_warn_t -= dt;
                float dx = w->bx - w->chaser_x;
                if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) {
                    dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
                }
                w->chaser_x += clampf(dx * 1.5f, -max_vx, max_vx) * dt;
                if (wrap_on) {
                    if (w->chaser_x < 0.0f) w->chaser_x += LOGICAL_W;
                    if (w->chaser_x >= LOGICAL_W) w->chaser_x -= LOGICAL_W;
                } else {
                    w->chaser_x = clampf(w->chaser_x, 22.0f, LOGICAL_W - 22.0f);
                }
                if (w->chaser_warn_t <= 0.0f) {
                    w->chaser_warn_t = 0.0f;
                    w->chaser_active = true;
                    w->chaser_t      = CHASER_DUR;
                    w->chaser_y      = w->camera_y + w->logical_h + 24.0f;
                }
            } else if (cur_alt_m >= diff_params(w).chaser_m) {
                w->chaser_wait -= dt;
                if (w->chaser_wait <= 0.0f) {
                    w->chaser_warn_t = 1.6f;
                    w->chaser_x      = clampf(w->bx + (rng_f(w) < 0.5f ? -64.0f : 64.0f), 36.0f, LOGICAL_W - 36.0f);
                    if (w->banner_t < 0.25f) {
                        w->banner_t    = 2.2f;
                        w->banner_kind = 1;
                        snprintf(w->banner_text, sizeof w->banner_text, "SKY CHASER!");
                    }
                    audio_play(au, SND_LIFE_LOST, 0.6f);
                }
            }
        } else {
            w->chaser_t -= dt;
            float dx = w->bx - w->chaser_x;
            if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) {
                dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
            }
            float vx_ch = clampf(dx * 1.4f, -max_vx, max_vx);
            w->chaser_x += vx_ch * dt;
            if (wrap_on) {
                if (w->chaser_x < 0.0f) w->chaser_x += LOGICAL_W;
                if (w->chaser_x >= LOGICAL_W) w->chaser_x -= LOGICAL_W;
            } else {
                w->chaser_x = clampf(w->chaser_x, 22.0f, LOGICAL_W - 22.0f);
            }
            float dy = w->by - w->chaser_y;
            if (dy < 0.0f) {
                w->chaser_y -= climb_vy * dt;
            } else {
                /* Don't dive down after a player who dodged past it; drift slowly up. */
                w->chaser_y -= climb_vy * 0.25f * dt;
            }
            float hit_dx = w->chaser_x - w->bx;
            if (wrap_on && fabsf(hit_dx) > LOGICAL_W * 0.5f) {
                hit_dx = (hit_dx > 0.0f) ? (hit_dx - LOGICAL_W) : (hit_dx + LOGICAL_W);
            }
            float hit_dy = w->chaser_y - w->by;
            float hit_r = eff_r + 16.0f;
            if (hit_dx * hit_dx + hit_dy * hit_dy < hit_r * hit_r) {
                bool armored = (w->shield_t > 0.0f || w->angry_t > 0.0f || w->giant_t > 0.0f);
                bool stomp   = (w->vy > -60.0f && w->by < w->chaser_y + 6.0f);
                if (armored || stomp) {
                    w->chaser_active = false;
                    w->chaser_wait   = 26.0f + rng_f(w) * 14.0f;
                    w->bonus_score  += 250;
                    if (stomp && !armored) {
                        w->vy = BOUNCE_VY * 1.2f;
                        w->jump_help_charges = 1u;
                        w->squash_x = 1.40f; w->squash_y = 0.60f;
                    }
                    spawn_burst(KIN_COLS(&w->shards, CAP_SHARDS), w, w->chaser_x, w->chaser_y, 0.95f, 0.45f, 0.85f, 12, 280.0f, true, false);
                    spawn_ring(w, w->chaser_x, w->chaser_y, 24.0f, 0.36f, 1.0f, 0.72f, 0.40f, 0.95f);
                    spawn_float(w, w->chaser_x, w->chaser_y - 16.0f,
                                (stomp && !armored) ? "CHASER STOMPED +250!" : "CHASER SMASHED +250!",
                                1.0f, 0.88f, 0.42f, 1.18f);
                    add_shake(w, 5.0f);
                    audio_play(au, SND_BOUNCE, 1.3f);
                } else if (w->life_invuln_t <= 0.0f) {
                    w->chaser_active = false;
                    w->chaser_wait   = 26.0f + rng_f(w) * 14.0f;
                    bool god = false;
#ifdef MUGFX_DIAGNOSTICS
                    god = w->dbg_god;
#endif
                    spawn_burst(KIN_COLS(&w->shards, CAP_SHARDS), w, w->bx, w->by, 1.0f, 0.35f, 0.55f, 14, 300.0f, true, false);
                    spawn_ring(w, w->bx, w->by, 28.0f, 0.38f, 1.0f, 0.32f, 0.45f, 0.95f);
                    if (w->lives > 1 || god) {
                        if (!god) { w->lives--; w->life_cd = 0; w->life_pop_t = 1.0f; }
                        w->life_invuln_t = 1.8f;
                        w->combo = 0;
                        w->vy = SPRING_VY * 0.85f;
                        w->jump_help_charges = 1u;
                        w->squash_x = 1.42f; w->squash_y = 0.58f;
                        add_shake(w, 8.0f);
                        spawn_float(w, w->bx, w->by - 28.0f,
                                    god ? "GOD SAVE" : ((w->lives == 1) ? "LAST LIFE!" : "OUCH! -1 LIFE"),
                                    1.0f, 0.38f, 0.48f, 1.24f);
                        audio_play(au, SND_LIFE_LOST, 1.0f);
                    } else {
                        w->killed_by_chaser = true;
                        spawn_float(w, w->bx, w->by - 28.0f, "CAUGHT BY CHASER!", 1.0f, 0.38f, 0.48f, 1.24f);
                        w->by = w->camera_y + w->logical_h + 60.0f;
                        w->vy = 520.0f;
                    }
                }
            } else if (w->chaser_t <= 0.0f || w->chaser_y > w->camera_y + w->logical_h + 120.0f) {
                w->chaser_active = false;
                w->chaser_wait   = 26.0f + rng_f(w) * 14.0f;
                w->bonus_score += 100;
                float fy = fminf(w->chaser_y, w->camera_y + w->logical_h - 32.0f);
                spawn_burst(KIN_COLS(&w->puffs, CAP_PUFFS), w, w->chaser_x, fy, 0.75f, 0.55f, 0.90f, 10, 180.0f, true, true);
                spawn_float(w, w->chaser_x, fy - 14.0f, "ESCAPED +100!", 0.65f, 0.95f, 1.0f, 1.15f);
            }
        }
    }

    /* Monsters: Patrol Slime, Spiky Urchin, Sky Swooper, Spore Bomber, Horned Charger */
    {
        DiffParams dp_m = diff_params(w);
        for (int32_t i = (int32_t)w->monsters.count - 1; i >= 0; i--) {
            uint32_t ui = (uint32_t)i;
            uint8_t k = w->monsters.kind[ui];
            bool bomber_puffed = false;
            if (k == MON_PATROL) {
                w->monsters.phase[ui] += dt * 5.4f;
                w->monsters.x[ui] += w->monsters.vx[ui] * dt;
                float dx_b = w->monsters.x[ui] - w->monsters.base_x[ui];
                if (dx_b > w->monsters.range[ui])  { w->monsters.x[ui] = w->monsters.base_x[ui] + w->monsters.range[ui]; w->monsters.vx[ui] = -fabsf(w->monsters.vx[ui]); }
                if (dx_b < -w->monsters.range[ui]) { w->monsters.x[ui] = w->monsters.base_x[ui] - w->monsters.range[ui]; w->monsters.vx[ui] =  fabsf(w->monsters.vx[ui]); }
                w->monsters.y[ui] = w->monsters.base_y[ui] - fabsf(sinf(w->monsters.phase[ui])) * 7.0f;
            } else if (k == MON_URCHIN) {
                w->monsters.phase[ui] += dt * 3.2f;
                w->monsters.y[ui] = w->monsters.base_y[ui] + sinf(w->monsters.phase[ui]) * w->monsters.range[ui];
            } else if (k == MON_SWOOPER) {
                w->monsters.phase[ui] += dt * 5.4f;
                w->monsters.x[ui] += w->monsters.vx[ui] * dt;
                if (w->monsters.x[ui] < 24.0f) { w->monsters.x[ui] = 24.0f; w->monsters.vx[ui] = fabsf(w->monsters.vx[ui]); }
                if (w->monsters.x[ui] > LOGICAL_W - 24.0f) { w->monsters.x[ui] = LOGICAL_W - 24.0f; w->monsters.vx[ui] = -fabsf(w->monsters.vx[ui]); }
                w->monsters.y[ui] = w->monsters.base_y[ui] + sinf(w->monsters.phase[ui]) * w->monsters.range[ui];
            } else if (k == MON_BOMBER) {
                /* Rhythmic puffer: 0..2.2s calm/stompable -> 2.2..3.4s puffed/spiky */
                w->monsters.phase[ui] += dt;
                if (w->monsters.phase[ui] >= 3.4f) w->monsters.phase[ui] -= 3.4f;
                bomber_puffed = (w->monsters.phase[ui] >= 2.2f);
                w->monsters.y[ui] = w->monsters.base_y[ui] + sinf(w->time * 2.8f + (float)ui) * w->monsters.range[ui];
            } else { /* MON_CHARGER */
                /* 0..0.95s telegraph shake -> 0.95..2.2s horizontal dash -> pause */
                w->monsters.phase[ui] += dt;
                if (w->monsters.phase[ui] >= 2.5f) w->monsters.phase[ui] -= 2.5f;
                if (w->monsters.phase[ui] >= 0.95f && w->monsters.phase[ui] < 2.15f) {
                    w->monsters.x[ui] += w->monsters.vx[ui] * dt;
                    if (w->monsters.x[ui] < 28.0f) { w->monsters.x[ui] = 28.0f; w->monsters.vx[ui] = fabsf(w->monsters.vx[ui]); }
                    if (w->monsters.x[ui] > LOGICAL_W - 28.0f) { w->monsters.x[ui] = LOGICAL_W - 28.0f; w->monsters.vx[ui] = -fabsf(w->monsters.vx[ui]); }
                }
            }

            float dx = w->monsters.x[ui] - w->bx;
            float dy = w->monsters.y[ui] - w->by;
            if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
            float hit_r = eff_r + (bomber_puffed ? 22.0f : 14.0f);
            if (dx * dx + dy * dy < hit_r * hit_r) {
                bool stompable = (k != MON_URCHIN && !bomber_puffed);
                bool stomp = stompable && (w->vy > -60.0f && w->by < w->monsters.y[ui] + 6.0f);
                bool armored = (w->shield_t > 0.0f || w->angry_t > 0.0f || w->giant_t > 0.0f);
                if (stomp || armored) {
                    int32_t base_pts = (k == MON_CHARGER) ? 180 : (k == MON_SWOOPER || k == MON_BOMBER) ? 150 : 100;
                    int32_t pts = (int32_t)((float)base_pts * dp_m.score_mul);
                    w->bonus_score += pts;
                    if (stomp) {
                        w->vy = BOUNCE_VY * 1.15f;
                        w->jump_help_charges = 1u;
                        w->squash_x = 1.38f; w->squash_y = 0.62f;
                    }
                    char msg[24];
                    snprintf(msg, sizeof msg, stomp ? "STOMP +%d!" : "SMASH +%d!", (int)pts);
                    spawn_float(w, w->monsters.x[ui], w->monsters.y[ui] - 18.0f, msg, 1.0f, 0.86f, 0.42f, 1.15f);
                    spawn_burst(KIN_COLS(&w->shards, CAP_SHARDS), w, w->monsters.x[ui], w->monsters.y[ui], 0.95f, 0.45f, 0.78f, 10, 260.0f, true, false);
                    spawn_ring(w, w->monsters.x[ui], w->monsters.y[ui], 22.0f, 0.32f, 1.0f, 0.72f, 0.40f, 0.9f);
                    add_shake(w, 4.0f);
                    audio_play(au, SND_BOUNCE, 1.35f);
                    uint32_t last = --w->monsters.count;
                    if (ui != last) {
                        w->monsters.x[ui]      = w->monsters.x[last];
                        w->monsters.y[ui]      = w->monsters.y[last];
                        w->monsters.base_x[ui] = w->monsters.base_x[last];
                        w->monsters.base_y[ui] = w->monsters.base_y[last];
                        w->monsters.vx[ui]     = w->monsters.vx[last];
                        w->monsters.phase[ui]  = w->monsters.phase[last];
                        w->monsters.range[ui]  = w->monsters.range[last];
                        w->monsters.kind[ui]   = w->monsters.kind[last];
                    }
                } else if (w->life_invuln_t <= 0.0f) {
                    spawn_float(w, w->bx, w->by - 28.0f, "OUCH!", 1.0f, 0.45f, 0.32f, 1.18f);
                    w->by = w->camera_y + w->logical_h + 60.0f;
                    w->vy = 520.0f;
                }
            }
        }
    }

    /* Focus Sequence (1->2->3) & Crystal Switch Disarm Puzzles */
    if (w->seq_timer > 0.0f) {
        w->seq_timer = fmaxf(0.0f, w->seq_timer - dt);
        if (w->seq_timer <= 0.0f) { w->active_seq_group = 0u; w->active_seq_next = 0u; }
    }
    {
        DiffParams dp_r = diff_params(w);
        for (int32_t i = (int32_t)w->runes.count - 1; i >= 0; i--) {
            uint32_t ui = (uint32_t)i;
            w->runes.bob[ui] += dt * 4.5f;
            float rx = w->runes.x[ui], ry = w->runes.y[ui];
            float dx = rx - w->bx, dy = ry - w->by;
            if (wrap_on && fabsf(dx) > LOGICAL_W * 0.5f) dx = (dx > 0.0f) ? (dx - LOGICAL_W) : (dx + LOGICAL_W);
            float hit_r = eff_r + 18.0f;
            if (dx * dx + dy * dy < hit_r * hit_r) {
                bool remove_rune = false;
                if (w->runes.kind[ui] == RUNE_SWITCH) {
                    remove_rune = true;
                    int disarmed = 0;
                    for (int32_t mi = (int32_t)w->monsters.count - 1; mi >= 0; mi--) {
                        uint32_t mui = (uint32_t)mi;
                        if (w->monsters.kind[mui] != MON_URCHIN) continue;
                        if (fabsf(w->monsters.y[mui] - ry) < 320.0f) {
                            float mx = w->monsters.x[mui], my = w->monsters.y[mui];
                            pickup_push(cols_power(&w->coins_tbl), w, mx, my);
                            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, mx, my, 0.45f, 1.0f, 0.85f, 10, 240.0f, true, false);
                            uint32_t mlast = --w->monsters.count;
                            if (mui != mlast) {
                                w->monsters.x[mui] = w->monsters.x[mlast]; w->monsters.y[mui] = w->monsters.y[mlast];
                                w->monsters.base_x[mui] = w->monsters.base_x[mlast]; w->monsters.base_y[mui] = w->monsters.base_y[mlast];
                                w->monsters.vx[mui] = w->monsters.vx[mlast]; w->monsters.phase[mui] = w->monsters.phase[mlast];
                                w->monsters.range[mui] = w->monsters.range[mlast]; w->monsters.kind[mui] = w->monsters.kind[mlast];
                            }
                            disarmed++;
                        }
                    }
                    int32_t pts = (int32_t)((disarmed > 0 ? 180.0f : 100.0f) * dp_r.score_mul);
                    w->bonus_score += pts;
                    w->run_coins += 2;
                    add_solid_v(w, clampf(rx - 44.0f, PLAT_EDGE_MARGIN, LOGICAL_W - 88.0f - PLAT_EDGE_MARGIN), ry - 95.0f, 88.0f, 46);
                    spawn_ring(w, rx, ry, 28.0f, 0.38f, 0.42f, 1.0f, 0.84f, 0.95f);
                    spawn_float(w, rx, ry - 24.0f, disarmed > 0 ? "DISARMED +180!" : "SWITCH +100!", 0.45f, 1.0f, 0.86f, 1.18f);
                    audio_play(au, SND_STREAK, 1.45f);
                } else { /* RUNE_SEQ: 1 -> 2 -> 3 */
                    uint8_t st = w->runes.step[ui];
                    uint16_t grp = w->runes.group[ui];
                    if (st == 1u || (w->active_seq_group == grp && st == w->active_seq_next)) {
                        remove_rune = true;
                        if (st >= 3u) {
                            w->active_seq_group = 0u; w->active_seq_next = 0u; w->seq_timer = 0.0f;
                            int32_t pts = (int32_t)(300.0f * dp_r.score_mul);
                            w->bonus_score += pts;
                            w->run_coins += 5;
                            w->jump_help_charges = 1u;
                            w->shield_t = fmaxf(w->shield_t, 4.0f);
                            w->bloom_boost = fmaxf(w->bloom_boost, 0.70f);
                            spawn_ring(w, rx, ry, 34.0f, 0.44f, 0.45f, 0.95f, 1.0f, 0.95f);
                            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, rx, ry, 0.55f, 0.95f, 1.0f, 16, 320.0f, true, false);
                            spawn_float(w, rx, ry - 26.0f, "FOCUS +300!", 0.55f, 0.96f, 1.0f, 1.24f);
                            audio_play(au, SND_NEWBEST, 1.1f);
                        } else {
                            w->active_seq_group = grp;
                            w->active_seq_next  = (uint8_t)(st + 1u);
                            w->seq_timer        = 8.0f;
                            char sbuf[16];
                            snprintf(sbuf, sizeof sbuf, "RUNE %u/3!", (unsigned)st);
                            spawn_ring(w, rx, ry, 22.0f, 0.30f, 0.55f, 0.90f, 1.0f, 0.85f);
                            spawn_float(w, rx, ry - 20.0f, sbuf, 0.65f, 0.92f, 1.0f, 1.10f);
                            audio_play(au, SND_GEM, 1.1f + 0.2f * (float)st);
                        }
                    } else if (w->active_seq_group != grp || w->active_seq_next != st) {
                        w->active_seq_group = 0u; w->active_seq_next = 0u; w->seq_timer = 0.0f;
                        spawn_float(w, rx, ry - 20.0f, "HIT 1-2-3!", 1.0f, 0.75f, 0.45f, 1.02f);
                    }
                }
                if (remove_rune) {
                    uint32_t last = --w->runes.count;
                    if (ui != last) {
                        w->runes.x[ui] = w->runes.x[last]; w->runes.y[ui] = w->runes.y[last];
                        w->runes.bob[ui] = w->runes.bob[last]; w->runes.kind[ui] = w->runes.kind[last];
                        w->runes.step[ui] = w->runes.step[last]; w->runes.group[ui] = w->runes.group[last];
                    }
                }
            }
        }
    }

    float target_cam = w->by - w->logical_h * 0.44f;
    if (target_cam < w->camera_y) w->camera_y += (target_cam - w->camera_y) * fminf(1.0f, dt * 10.0f);

    float prev_max_h = w->max_height;
    w->max_height = fmaxf(w->max_height, -w->by);
    if (w->angry_t > 0.0f && w->max_height > prev_max_h) {
        int32_t d_alt = (int32_t)(w->max_height / 10.0f) - (int32_t)(prev_max_h / 10.0f);
        if (d_alt > 0) w->bonus_score += d_alt;
    }
    int32_t prev_hundreds = w->score / 100;
    w->score = (int32_t)(w->max_height / 10.0f) + w->gem_score + w->bonus_score;
    if (w->score / 100 > prev_hundreds) {
        w->score_pop = 1.0f;
        w->bloom_boost = fmaxf(w->bloom_boost, 0.40f);
    }

    if (w->save.count > 0u && w->save.scores[0].score > 0 && !w->passed_best && w->score > w->save.scores[0].score) {
        w->passed_best = true;
        w->banner_t = 2.2f; w->banner_kind = 1;
        snprintf(w->banner_text, sizeof w->banner_text, "NEW BEST!");
        w->bloom_boost = fmaxf(w->bloom_boost, 0.72f);
        w->happy_t = fmaxf(w->happy_t, 0.85f);
        spawn_ring(w, w->bx, w->by, 24.0f, 0.42f, 1.0f, 0.86f, 0.36f, 0.90f);
        spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, w->bx, w->by, 1.0f, 0.88f, 0.40f, 16, 360.0f, true, false);
        spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, w->bx, w->by, 1.0f, 0.50f, 0.42f, 10, 280.0f, true, false);
        audio_play(au, SND_NEWBEST, 1.0f);
#ifdef MUGFX_DIAGNOSTICS
        MUGFX_DLOG("NEW BEST passed: %d", w->score);
#endif
    }

    int32_t alt_m = (int32_t)(w->max_height / 10.0f);
    if (alt_m >= 500 && w->zone_stage < 1) {
        w->zone_stage = 1;
        if (w->banner_t < 0.25f) { w->banner_t = 2.0f; w->banner_kind = 0; snprintf(w->banner_text, sizeof w->banner_text, "500M BLOSSOM HEIGHTS"); }
        w->bloom_boost = fmaxf(w->bloom_boost, 0.38f);
    } else if (alt_m >= 1000 && w->zone_stage < 2) {
        w->zone_stage = 2;
        if (w->banner_t < 0.25f) { w->banner_t = 2.2f; w->banner_kind = 0; snprintf(w->banner_text, sizeof w->banner_text, "1000M GOLDEN CLIMB"); }
        w->bloom_boost = fmaxf(w->bloom_boost, 0.45f);
        audio_play(au, SND_STREAK, 1.25f);
    }

    /* Theme changes (every band) + Ascension + 1000m milestone rewards:
       the sky and tiles keep changing forever; every milestone pays out. */
    {
        int theme = theme_at_m((float)alt_m);
        int asc = ascension_at_m((float)alt_m);
        bool banner_busy = (w->banner_t >= 0.25f);
        if (theme != w->season_stage) {
            w->season_stage = theme;
            if (!banner_busy && theme > 0) {
                w->banner_t = 2.2f; w->banner_kind = 0;
                snprintf(w->banner_text, sizeof w->banner_text, "%s SEASON", THEME_NAMES[theme]);
                banner_busy = true;
            }
            w->bonus_score += 150;
            w->bloom_boost = fmaxf(w->bloom_boost, 0.5f);
        }
        if (asc > w->asc_stage) {
            w->asc_stage = asc;
            w->bonus_score += 250 * asc;
            spawn_ring(w, w->bx, w->by, 30.0f, 0.5f, 1.0f, 0.84f, 0.30f, 0.9f);
            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, w->bx, w->by, 1.0f, 0.84f, 0.30f, 18, 360.0f, false, false);
            for (int k = 0; k < 8; k++) {
                float gx = w->bx + (float)(k - 4) * 26.0f;
                if (gx < 12.0f) gx += LOGICAL_W;
                if (gx >= LOGICAL_W - 12.0f) gx -= LOGICAL_W;
                pickup_push(cols_power(&w->coins_tbl), w, gx, w->by - 190.0f - fabsf((float)k - 3.5f) * -14.0f);
            }
            if (!banner_busy) {
                w->banner_t = 2.4f; w->banner_kind = 1;
                snprintf(w->banner_text, sizeof w->banner_text, "ASCENSION %d!", asc);
                banner_busy = true;
            }
            audio_play(au, SND_NEWBEST, 1.0f);
        }
        int32_t mile = alt_m / 1000;
        if (mile > w->mile_stage) {
            w->mile_stage = mile;
            w->bonus_score += 50;
            for (int k = 0; k < 5; k++) {
                float gx = w->bx + (float)(k - 2) * 30.0f;
                if (gx < 12.0f) gx += LOGICAL_W;
                if (gx >= LOGICAL_W - 12.0f) gx -= LOGICAL_W;
                pickup_push(cols_power(&w->coins_tbl), w, gx, w->by - 170.0f);
            }
            if (!banner_busy && mile >= 2) {
                w->banner_t = 1.6f; w->banner_kind = 0;
                snprintf(w->banner_text, sizeof w->banner_text, "%dM!", (int)(mile * 1000));
            }
            audio_play(au, SND_STREAK, 1.15f);
        }
    }

    (void)cosmetic_check_unlocks(w, native);

    /* LAN persistent world: the same procedural chain must exist on every
       phone for the whole pack, not only around the local camera. Generate
       up to the highest racer and retain platforms until the lowest racer
       passes them. Both edges are bounded to 3/4 of a screen beyond the
       local view so the fixed SoA tables cannot overflow when the pack
       spreads out (off-screen ghosts are hidden by the HUD arrow anyway). */
    float gen_y  = w->camera_y - 240.0f;
    float cull_y = w->camera_y + w->logical_h + 110.0f;
    if (w->net_active) {
        float min_y = w->by, max_y = w->by;
        uint32_t ri;
        for (ri = 0; ri < w->remote_count; ++ri) {
            const RemotePlayer *r = &w->remotes[ri];
            if (!r->has_pos || !r->alive)
                continue;
            if (r->by < min_y) min_y = r->by;
            if (r->by > max_y) max_y = r->by;
        }
        if (min_y - 120.0f < gen_y) gen_y = min_y - 120.0f;
        if (max_y + 120.0f > cull_y) cull_y = max_y + 120.0f;
        float gen_floor  = w->camera_y - 240.0f - w->logical_h * 0.75f;
        float cull_ceil  = w->camera_y + w->logical_h + 110.0f + w->logical_h * 0.75f;
        if (gen_y < gen_floor) gen_y = gen_floor;
        if (cull_y > cull_ceil) cull_y = cull_ceil;
    }
    while (w->next_plat_y > gen_y) spawn_next_platform(w);
    for (int32_t i = (int32_t)w->monsters.count - 1; i >= 0; i--) {
        if (w->monsters.y[i] > cull_y) {
            uint32_t last = --w->monsters.count;
            if ((uint32_t)i != last) {
                w->monsters.x[i] = w->monsters.x[last]; w->monsters.y[i] = w->monsters.y[last];
                w->monsters.base_x[i] = w->monsters.base_x[last]; w->monsters.base_y[i] = w->monsters.base_y[last];
                w->monsters.vx[i] = w->monsters.vx[last]; w->monsters.phase[i] = w->monsters.phase[last];
                w->monsters.range[i] = w->monsters.range[last]; w->monsters.kind[i] = w->monsters.kind[last];
            }
        }
    }
    for (int32_t i = (int32_t)w->runes.count - 1; i >= 0; i--) {
        if (w->runes.y[i] > cull_y) {
            uint32_t last = --w->runes.count;
            if ((uint32_t)i != last) {
                w->runes.x[i] = w->runes.x[last]; w->runes.y[i] = w->runes.y[last];
                w->runes.bob[i] = w->runes.bob[last]; w->runes.kind[i] = w->runes.kind[last];
                w->runes.step[i] = w->runes.step[last]; w->runes.group[i] = w->runes.group[last];
            }
        }
    }
    for (int32_t i = (int32_t)w->solid.count - 1; i >= 0; i--) {
        if (w->solid.y[i] > cull_y) {
            uint32_t last = --w->solid.count;
            if ((uint32_t)i != last) {
                plat_swap_row(cols_solid(&w->solid), (uint32_t)i, last);
                w->solid.variant[i] = w->solid.variant[last];
                w->solid.base_y[i] = w->solid.base_y[last];
                w->solid.phase[i]  = w->solid.phase[last];
            }
        }
    }
    for (int32_t i = (int32_t)w->moving.count - 1; i >= 0; i--) {
        if (w->moving.y[i] > cull_y) {
            uint32_t last = --w->moving.count;
            if ((uint32_t)i != last) {
                plat_swap_row(cols_moving(&w->moving), (uint32_t)i, last);
                w->moving.dir[i]   = w->moving.dir[last];
                w->moving.speed[i] = w->moving.speed[last];
            }
        }
    }
    for (int32_t i = (int32_t)w->spring.count - 1; i >= 0; i--) {
        if (w->spring.y[i] > cull_y) {
            uint32_t last = --w->spring.count;
            if ((uint32_t)i != last) {
                plat_swap_row(cols_spring(&w->spring), (uint32_t)i, last);
                w->spring.anim[i] = w->spring.anim[last];
                w->spring.variant[i] = w->spring.variant[last];
            }
        }
    }
    plat_cull_soa(cols_crumble(&w->crumble), cull_y);
    for (int32_t i = (int32_t)w->elev.count - 1; i >= 0; i--) {
        if (w->elev.base_y[i] > cull_y) {
            uint32_t last = --w->elev.count;
            if ((uint32_t)i != last) {
                plat_swap_row(cols_elev(&w->elev), (uint32_t)i, last);
                w->elev.base_y[i] = w->elev.base_y[last]; w->elev.phase[i] = w->elev.phase[last];
                w->elev.amp[i] = w->elev.amp[last];       w->elev.speed[i] = w->elev.speed[last];
            }
        }
    }
    for (int32_t i = (int32_t)w->flip.count - 1; i >= 0; i--) {
        if (w->flip.base_y[i] > cull_y) {
            uint32_t last = --w->flip.count;
            if ((uint32_t)i != last) {
                plat_swap_row(cols_flip(&w->flip), (uint32_t)i, last);
                w->flip.base_y[i] = w->flip.base_y[last]; w->flip.phase[i] = w->flip.phase[last];
            }
        }
    }
    pickup_cull_and_bob(cols_gems(&w->gems),       cull_y, 0.0f);
    pickup_cull_and_bob(cols_power(&w->chilis),  cull_y, 0.0f);
    pickup_cull_and_bob(cols_power(&w->shields), cull_y, 0.0f);
    pickup_cull_and_bob(cols_power(&w->hearts),  cull_y, 0.0f);
    pickup_cull_and_bob(cols_power(&w->magnets),  cull_y, 0.0f);
    pickup_cull_and_bob(cols_power(&w->coins_tbl), cull_y, 0.0f);
    pickup_cull_and_bob(cols_power(&w->bumps),    cull_y, 0.0f);
    pickup_cull_and_bob(cols_power(&w->chests),   cull_y, 0.0f);
    pickup_cull_and_bob(cols_power(&w->portals),  cull_y, 0.0f);
    pickup_cull_and_bob(cols_power(&w->moons),     cull_y, 0.0f);
    pickup_cull_and_bob(cols_power(&w->giants),    cull_y, 0.0f);
    pickup_cull_and_bob(cols_power(&w->cages),     cull_y, 0.0f);
    pickup_cull_and_bob(cols_power(&w->umbrellas), cull_y, 0.0f);
    pickup_cull_and_bob(cols_power(&w->clovers),   cull_y, 0.0f);
    pickup_cull_and_bob(cols_power(&w->notes_up),   cull_y, 0.0f);
    pickup_cull_and_bob(cols_power(&w->notes_down), cull_y, 0.0f);

    if (w->shield_t > 0.0f && w->vy > 0.0f && w->by + BALL_R >= w->camera_y + w->logical_h - 6.0f) {
        w->by = w->camera_y + w->logical_h - BALL_R - 8.0f;
        w->vy = SPRING_VY * 0.96f;
        w->jump_help_charges = 1u;
        w->squash_x = 1.48f; w->squash_y = 0.54f;
        w->happy_t = 0.72f;
        w->bloom_boost = fmaxf(w->bloom_boost, 0.55f);
        add_shake(w, 6.0f);
        spawn_ring(w, w->bx, w->by + BALL_R, 24.0f, 0.38f, 1.0f, 0.90f, 0.46f, 0.90f);
        spawn_burst(KIN_COLS(&w->puffs, CAP_PUFFS), w, w->bx, w->by + BALL_R, 1.0f, 0.94f, 0.76f, 12, 240.0f, true, true);
        spawn_float(w, w->bx, w->by - 28.0f, "PROTECTED!", 1.0f, 0.92f, 0.48f, 1.18f);
        w->run_rescues++;
        audio_play(au, SND_SHIELD_SAVE, 1.0f);
    }

    if (w->by - BALL_R > w->camera_y + w->logical_h + 44.0f) {
        bool god_save = false;
#ifdef MUGFX_DIAGNOSTICS
        god_save = w->dbg_god;
#endif
        if (w->lives > 1 || god_save) {
            if (!god_save) { w->lives--; w->life_cd = 0; w->life_pop_t = 1.0f; }
            w->life_invuln_t = 1.5f;
            w->combo = 0;
            w->by = w->camera_y + w->logical_h - BALL_R - 8.0f;
            w->vy = SPRING_VY * 0.96f;
            w->jump_help_charges = 1u;
            w->squash_x = 1.46f; w->squash_y = 0.54f;
            w->happy_t = 0.45f;
            w->flash = 0.14f;
            w->bloom_boost = fmaxf(w->bloom_boost, 0.55f);
            add_shake(w, 7.5f);
            float rpx = clampf(w->bx - 52.0f, 8.0f, LOGICAL_W - 112.0f);
            add_solid(w, rpx, w->camera_y + w->logical_h - 46.0f, 104.0f);
            /* In a LAN race the shared lane must stay deterministic: a local
               rescue platform must not drag the whole level sideways.
               Solo runs keep the old "recentre on the player" behaviour. */
            if (!w->net_active) w->safe_x = rpx + 52.0f;
            spawn_ring(w, w->bx, w->by + BALL_R, 24.0f, 0.38f, 1.0f, 0.45f, 0.42f, 0.90f);
            spawn_burst(KIN_COLS(&w->puffs,  CAP_PUFFS),  w, w->bx, w->by + BALL_R, 1.0f, 0.82f, 0.78f, 14, 260.0f, true, true);
            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, w->bx, w->by + BALL_R, 1.0f, 0.65f, 0.50f, 12, 300.0f, true, false);
            spawn_float(w, w->bx, w->by - 32.0f, god_save ? "GOD SAVE" : ((w->lives == 1) ? "LAST LIFE!" : "2 LIVES LEFT!"),
                        1.0f, 0.65f, 0.55f, 1.20f);
            audio_play(au, SND_LIFE_LOST, 1.0f);
        } else {
            w->lives = 0;
            w->mode = MODE_GAMEOVER;
            w->gameover_t = 0.0f; w->display_score = 0.0f;
            add_shake(w, 13.0f);
            w->flash = 0.22f;
            w->bloom_boost = fmaxf(w->bloom_boost, 0.65f);
            spawn_burst(KIN_COLS(&w->puffs,  CAP_PUFFS),  w, w->bx, w->camera_y + w->logical_h - 8.0f, 1.0f, 0.72f, 0.32f, 16, 380.0f, true, true);
            spawn_burst(KIN_COLS(&w->sparks, CAP_SPARKS), w, w->bx, w->camera_y + w->logical_h - 8.0f, 1.0f, 0.88f, 0.45f, 14, 460.0f, true, false);
            audio_play(au, SND_DIE, 1.0f);
            save_record_score(native, &w->save, w->score, (int32_t)(w->max_height / 10.0f), &w->is_new_best);
            cosmetic_commit_run(w, native);
        }
    }

    w->squash_x += (1.0f - w->squash_x) * fminf(1.0f, dt * 12.0f);
    w->squash_y += (1.0f - w->squash_y) * fminf(1.0f, dt * 12.0f);
    float stretch = fminf(0.24f, fabsf(w->vy) / 5800.0f);
    w->squash_y = fmaxf(w->squash_y, 1.0f + stretch);
    w->squash_x = fminf(w->squash_x, 1.0f - stretch * 0.58f);

    float target_sprout = clampf(-w->vx * 0.0014f, -0.52f, 0.52f);
    float sp_acc = 180.0f * (target_sprout - w->sprout_ang) - 12.0f * w->sprout_ang_v;
    w->sprout_ang_v += sp_acc * dt;
    w->sprout_ang   += w->sprout_ang_v * dt;

    step_fx(w, dt);
}

/* ============================================================
 * LAN RACE (mu_net): seed-synced ghost racing for 2..8 players.
 * The host owns the lobby only; every phone simulates its own run
 * locally (same seed => same level) and streams 10 Hz snapshots.
 * The host relays snapshots/state between guests (star topology).
 * Limits are host-set at race start (distance and/or time, both
 * optional; limitless by default): reaching a limit ends the race for
 * everyone (distance: first there wins; time: highest wins), a player
 * who runs out of lives is eliminated, and in a limitless race the
 * last player still climbing wins.
 * ============================================================ */

static RemotePlayer *net_remote_get(GameWorld *w, uint32_t id, bool create)
{
    uint32_t i;
    for (i = 0; i < w->remote_count; ++i) {
        if (w->remotes[i].id == id)
            return &w->remotes[i];
    }
    if (!create || w->remote_count >= NET_MAX_REMOTES)
        return NULL;
    i = w->remote_count++;
    memset(&w->remotes[i], 0, sizeof(w->remotes[i]));
    w->remotes[i].id = id;
    w->remotes[i].alive = 1u;
    return &w->remotes[i];
}

static void net_remote_remove(GameWorld *w, uint32_t id)
{
    uint32_t i;
    for (i = 0; i < w->remote_count; ++i) {
        if (w->remotes[i].id == id) {
            w->remotes[i] = w->remotes[w->remote_count - 1u];
            w->remote_count--;
            return;
        }
    }
}

/* Opponents still in this race: have sent a snapshot and not died. */
static uint32_t net_alive_remote_count(GameWorld *w)
{
    uint32_t i, n = 0;
    for (i = 0; i < w->remote_count; ++i)
        n += (w->remotes[i].has_pos && w->remotes[i].alive) ? 1u : 0u;
    return n;
}

/* ---- LAN transport (mu_net): local multiplayer only ---- */
static bool net_hosting(GameWorld *w) { return w->net.role == MU_NET_ROLE_HOST; }
static bool net_scanning(GameWorld *w) { return w->net.role == MU_NET_ROLE_SCAN; }
static uint32_t net_peer_count(GameWorld *w) { return mu_net_peer_count(&w->net); }
static uint32_t net_peer_at(GameWorld *w, uint32_t i) { return mu_net_peer_id_at(&w->net, i); }
static void net_send_udp_all(GameWorld *w, uint8_t type, const uint8_t *pl, uint32_t len)
{
    (void)mu_net_send_udp_all(&w->net, type, pl, len);
}
static void net_send_tcp_all(GameWorld *w, uint8_t type, const uint8_t *pl, uint32_t len)
{
    (void)mu_net_send_tcp_all(&w->net, type, pl, len);
}
static bool net_send_udp_to(GameWorld *w, uint32_t pid, uint8_t type,
                            const uint8_t *pl, uint32_t len)
{
    return mu_net_send_udp(&w->net, pid, type, pl, len);
}
static bool net_send_tcp_to(GameWorld *w, uint32_t pid, uint8_t type,
                            const uint8_t *pl, uint32_t len)
{
    return mu_net_send_tcp(&w->net, pid, type, pl, len);
}

/* Snapshot payload (26 bytes, all little-endian):
 * tick u32, height_cm s32, bx_mm u16, by_mm s32, vx10 s16, vy10 s16,
 * score u32, flags u8 (bit0 alive), lives u8, char_eq u8, tint u8. */
#define NET_SNAPSHOT_BYTES 26u

static void net_send_snapshot(GameWorld *w)
{
    uint8_t pl[NET_SNAPSHOT_BYTES];
    if (!w->net_active || w->mode != MODE_PLAYING)
        return;
    mu_net__put_u32_le(pl + 0, w->net_tick);
    mu_net__put_u32_le(pl + 4, (uint32_t)(int32_t)(w->max_height * 10.0f));
    mu_net__put_u16_le(pl + 8, (uint16_t)(w->bx * 10.0f));
    mu_net__put_u32_le(pl + 10, (uint32_t)(int32_t)(w->by * 10.0f));
    mu_net__put_u16_le(pl + 14, (uint16_t)(int16_t)(w->vx * 10.0f));
    mu_net__put_u16_le(pl + 16, (uint16_t)(int16_t)(w->vy * 10.0f));
    mu_net__put_u32_le(pl + 18, (uint32_t)w->score);
    pl[22] = 1u; /* alive */
    pl[23] = (uint8_t)w->lives;
    pl[24] = w->save.char_eq;
    pl[25] = w->save.mochi_tint;
    net_send_udp_all(w, NET_PKT_SNAPSHOT, pl, sizeof(pl));
}

/* State payload (10 bytes): flags u8 (bit0 dead, bit1 reached target),
 * winner_id u8, score u32, height_cm u32. Reliable (TCP). */
static void net_send_state(GameWorld *w, uint8_t flags, uint8_t winner_id)
{
    uint8_t pl[10];
    pl[0] = flags;
    pl[1] = winner_id;
    mu_net__put_u32_le(pl + 2, (uint32_t)w->score);
    mu_net__put_u32_le(pl + 6, (uint32_t)(int32_t)(w->max_height * 10.0f));
    net_send_tcp_all(w, NET_PKT_STATE, pl, sizeof(pl));
}

/* Host forwards one packet to every peer except the sender. */
static void net_relay(GameWorld *w, uint32_t except_id, uint8_t type,
                      const uint8_t *payload, uint32_t len, bool udp)
{
    uint32_t i;
    if (!net_hosting(w))
        return;
    for (i = 0; i < net_peer_count(w); ++i) {
        uint32_t pid = net_peer_at(w, i);
        if (pid == except_id)
            continue;
        if (udp)
            (void)net_send_udp_to(w, pid, type, payload, len);
        else
            (void)net_send_tcp_to(w, pid, type, payload, len);
    }
}

/* End *this device's* race: commit the run like a game-over and tell the
 * room (except when we lost because someone else reached the target --
 * the host already relays that winner state to everyone). */
static void net_finish_run(GameWorld *w, AudioSys *au, struct android_app *native,
                           uint8_t result, uint8_t reason, uint8_t winner_id)
{
    if (!w->net_active || w->net_result)
        return;
    w->net_result = result;
    w->net_end_reason = reason;
    w->net_winner_id = winner_id;
    if (w->mode != MODE_GAMEOVER) {
        w->mode = MODE_GAMEOVER;
        w->gameover_t = 0.0f;
        w->display_score = 0.0f;
        save_record_score(native, &w->save, w->score,
                          (int32_t)(w->max_height / 10.0f), &w->is_new_best);
        cosmetic_commit_run(w, native);
        audio_play(au, result == 1u ? SND_STREAK : SND_DIE, 1.2f);
    }
    /* Only two outcomes are announced: our own elimination (reason 4,
       flags=dead) and our win by reaching a limit (reasons 1/6,
       flags=finished). Losses decided by someone else's STATE, and
       wins because everyone else already fell, send nothing. */
    if (reason == 4u) {
        net_send_state(w, 1u, winner_id);
    } else if (result == 1u && (reason == 1u || reason == 6u)) {
        net_send_state(w, 2u, winner_id);
    }
}

static void net_start_local_race(GameWorld *w, uint64_t seed, int32_t target_m, int32_t time_limit_s,
                                 uint8_t diff)
{
    uint32_t i;
    for (i = 0; i < w->remote_count; ++i) {
        w->remotes[i].has_pos = 0u;
        w->remotes[i].alive = 1u;
        w->remotes[i].score = 0;
        w->remotes[i].height_m = 0.0f;
        w->remotes[i].last_tick = 0;
    }
    /* Pin the shared level config before the reset pre-generates the start
       of the world, so every phone builds the very same platform chain. */
    w->net_diff = diff;
    w->net_active = 1u;
    world_reset_seeded(w, true, seed);
    w->net_target_m = target_m;
    w->net_limit_time_s = time_limit_s;
    w->net_race_t = 0.0f;
    w->net_result = 0u;
    w->net_end_reason = 0u;
    w->net_winner_id = 0xFFu;
    w->net_tick = 0;
    w->countdown_t = 3.0f;
    w->mode = MODE_NET_COUNTDOWN;
}

static void net_stop(GameWorld *w)
{
    mu_net_close(&w->net);
    w->net_active = 0u;
    w->net_result = 0u;
    w->net_end_reason = 0u;
    w->net_winner_id = 0xFFu;
    w->remote_count = 0;
    w->net_status[0] = '\0';
    g_season_base_override = -1;
}

/* Per-frame network pump: poll sockets, drain the inbox, update remotes. */
static void net_handle_packet(GameWorld *w, AudioSys *au, struct android_app *native,
                              const mu_net_packet *pktp)
{
    mu_net_packet pkt = *pktp;
    switch (pkt.type) {
        case MU_NET_PKT_HOST_FOUND:
            if (net_scanning(w))
                snprintf(w->net_status, sizeof(w->net_status), "TAP A GAME TO JOIN");
            break;
        case MU_NET_PKT_PEER_JOINED: {
            if (net_hosting(w)) {
                net_remote_get(w, pkt.peer, true);
                snprintf(w->net_status, sizeof(w->net_status),
                         "%u PLAYERS CONNECTED", (unsigned)(w->remote_count + 1u));
            }
            break;
        }
        case MU_NET_PKT_PEER_LEFT: {
            net_remote_remove(w, pkt.peer);
            if (w->net_active && !w->net_result && w->mode == MODE_PLAYING &&
                net_alive_remote_count(w) == 0u) {
                net_finish_run(w, au, native, 1u, 3u, w->net.local_id);
            } else if (w->mode == MODE_NET_LOBBY && net_hosting(w)) {
                snprintf(w->net_status, sizeof(w->net_status),
                         "%u PLAYERS CONNECTED", (unsigned)(w->remote_count + 1u));
            }
            break;
        }
        case MU_NET_PKT_CONNECT_FAILED:
            snprintf(w->net_status, sizeof(w->net_status), "CONNECT FAILED - CHECK WI-FI");
            break;
        case MU_NET_PKT_WELCOME: {
            if (w->net.role == MU_NET_ROLE_GUEST) {
                uint8_t ready[2];
                net_remote_get(w, 0u, true);
                ready[0] = w->save.char_eq;
                ready[1] = w->save.mochi_tint;
                mu_net_send_tcp(&w->net, 0u, NET_PKT_READY, ready, sizeof(ready));
                snprintf(w->net_status, sizeof(w->net_status), "CONNECTED - WAITING FOR HOST");
            }
            break;
        }
        case NET_PKT_READY: {
            RemotePlayer *r = net_remote_get(w, pkt.peer, true);
            if (r && pkt.len >= 2u) {
                r->ready = 1u;
                r->char_eq = pkt.payload[0];
                r->tint = pkt.payload[1];
            }
            if (net_hosting(w))
                snprintf(w->net_status, sizeof(w->net_status),
                         "%u PLAYERS - TAP START RACE", (unsigned)(w->remote_count + 1u));
            break;
        }
        case NET_PKT_START: {
            if ((w->mode == MODE_NET_LOBBY || w->mode == MODE_NET_COUNTDOWN) && pkt.len >= 16u) {
                uint64_t seed = (uint64_t)mu_net__get_u32_le(pkt.payload) |
                                ((uint64_t)mu_net__get_u32_le(pkt.payload + 4) << 32);
                int32_t target = (int32_t)mu_net__get_u32_le(pkt.payload + 8);
                int32_t time_limit_s = pkt.len >= 20u
                    ? (int32_t)mu_net__get_u32_le(pkt.payload + 16) : 0;
                uint8_t diff = (pkt.len >= 21u && pkt.payload[20] <= DIFF_HARD)
                    ? pkt.payload[20] : DIFF_NORMAL;
                if (pkt.len >= 16u) {
                    int32_t base = (int32_t)mu_net__get_u32_le(pkt.payload + 12);
                    if (base >= 0 && base < SEASON_COUNT) g_season_base_override = base;
                }
                net_start_local_race(w, seed, target, time_limit_s, diff);
            }
            break;
        }
        case NET_PKT_SNAPSHOT: {
            RemotePlayer *r;
            uint32_t tick;
            if (pkt.peer == w->net.local_id)
                break;
            if (net_hosting(w))
                net_relay(w, pkt.peer, NET_PKT_SNAPSHOT, pkt.payload, pkt.len, true);
            if (pkt.len < NET_SNAPSHOT_BYTES)
                break;
            r = net_remote_get(w, pkt.peer, true);
            if (!r)
                break;
            tick = mu_net__get_u32_le(pkt.payload);
            if (r->has_pos && tick <= r->last_tick)
                break; /* stale/out-of-order UDP datagram */
            {
                uint8_t was_alive = r->alive;
                r->prev_bx = r->bx;
                r->prev_by = r->by;
                r->prev_recv_ms = r->last_recv_ms;
                r->bx = mu_net__get_u16_le(pkt.payload + 8) / 10.0f;
                r->by = (int32_t)mu_net__get_u32_le(pkt.payload + 10) / 10.0f;
                r->vx = (int16_t)mu_net__get_u16_le(pkt.payload + 14) / 10.0f;
                r->vy = (int16_t)mu_net__get_u16_le(pkt.payload + 16) / 10.0f;
                r->height_m = (int32_t)mu_net__get_u32_le(pkt.payload + 4) / 100.0f;
                r->score = (int32_t)mu_net__get_u32_le(pkt.payload + 18);
                r->alive = (pkt.payload[22] & 1u) ? 1u : 0u;
                r->lives = pkt.payload[23];
                r->char_eq = pkt.payload[24];
                r->tint = pkt.payload[25];
                r->last_tick = tick;
                r->last_recv_ms = w->net_now_ms;
                r->has_pos = 1u;
                if (was_alive && !r->alive && w->net_active && !w->net_result &&
                    w->mode == MODE_PLAYING && net_alive_remote_count(w) == 0u)
                    net_finish_run(w, au, native, 1u, 2u, w->net.local_id);
            }
            break;
        }
        case NET_PKT_STATE: {
            RemotePlayer *r;
            if (pkt.len < 10u)
                break;
            if (net_hosting(w))
                net_relay(w, pkt.peer, NET_PKT_STATE, pkt.payload, pkt.len, false);
            r = net_remote_get(w, pkt.peer, true);
            if (r) {
                r->score = (int32_t)mu_net__get_u32_le(pkt.payload + 2);
                r->height_m = (int32_t)mu_net__get_u32_le(pkt.payload + 6) / 100.0f;
            }
            if (pkt.payload[0] & 2u) { /* reached the target: race over */
                if (w->net_active && !w->net_result)
                    net_finish_run(w, au, native, 2u, 5u, pkt.payload[1]);
            } else if (pkt.payload[0] & 1u) { /* eliminated */
                if (r)
                    r->alive = 0u;
                if (w->net_active && !w->net_result && w->mode == MODE_PLAYING &&
                    net_alive_remote_count(w) == 0u)
                    net_finish_run(w, au, native, 1u, 2u, w->net.local_id);
            }
            break;
        }
        default:
            break;
    }
}

static void net_pump(GameWorld *w, AudioSys *au, struct android_app *native)
{
    mu_net_packet pkt;
    if (w->net.role == MU_NET_ROLE_OFF)
        return;
    w->net_now_ms = mu_net_now_ms();

    mu_net_poll(&w->net, w->net_now_ms);
    while (mu_net_pop(&w->net, &pkt))
        net_handle_packet(w, au, native, &pkt);
}

static void step_world(GameWorld *w, AudioSys *au, struct android_app *native, float frame_dt) {
    float dt = fminf(frame_dt, 0.05f);
    if (w->mode == MODE_PLAYING) {
#ifdef MUGFX_DIAGNOSTICS
        uint64_t t0 = mu_time_now();
#endif
        w->sim_accum += dt;
        int steps = 0;
        while (w->sim_accum >= SIM_DT && steps < MAX_SIM_STEPS && w->mode == MODE_PLAYING) {
            step_sim_fixed(w, au, native, SIM_DT);
            w->sim_accum -= SIM_DT;
            steps++;
            if (w->net_active && w->mode == MODE_PLAYING) {
                w->net_tick++;
                if (w->net_tick % NET_SNAPSHOT_PERIOD_TICKS == 0u)
                    net_send_snapshot(w);
            }
        }
        if (w->sim_accum > SIM_DT * 2.0f) w->sim_accum = 0.0f;
        if (w->net_active && w->mode == MODE_PLAYING)
            w->net_race_t += dt;
#ifdef MUGFX_DIAGNOSTICS
        uint64_t dt_ns = mu_time_now() - t0;
        w->dbg_sim_us = (uint32_t)(dt_ns / 1000ull);
#endif
    } else {
        w->time += dt;
        step_fx(w, dt);
        if (w->mode == MODE_NET_COUNTDOWN) {
            w->countdown_t -= dt;
            if (w->countdown_t <= 0.0f) {
                w->mode = MODE_PLAYING;
                w->sim_accum = 0.0f;
            }
        } else if (w->mode == MODE_START) {
            float plat_y = -w->logical_h * 0.65f;
            if (w->solid.count > 0u) w->solid.y[0] = plat_y;
            float cycle   = fabsf(sinf(w->time * 2.8f));
            float vel_cos = cosf(w->time * 2.8f);
            w->by = plat_y - BALL_R - 2.0f - cycle * 56.0f;
            w->prev_bx = w->bx; w->prev_by = w->by;
            w->vy = -vel_cos * 320.0f;
            w->squash_y = 1.0f + fabsf(vel_cos) * 0.14f - (cycle < 0.08f ? 0.18f : 0.0f);
            w->squash_x = 2.0f - w->squash_y;
            if (cycle < 0.07f && vel_cos < 0.0f && w->solid.count > 0u) {
                w->solid.dip_v[0]     = fmaxf(w->solid.dip_v[0], 115.0f);
                w->solid.hit_flash[0] = fmaxf(w->solid.hit_flash[0], 0.35f);
            }
            w->sprout_ang = sinf(w->time * 2.8f) * 0.14f;
            w->camera_y = -w->logical_h; w->prev_camera_y = w->camera_y;
            w->blink_t -= dt;
            if (w->blink_t < -0.11f) w->blink_t = 2.4f + 2.6f * rng_fx(w);
        } else if (w->mode == MODE_GAMEOVER) {
            w->gameover_t += dt;
            float p    = clampf(w->gameover_t / 0.65f, 0.0f, 1.0f);
            float ease = 1.0f - (1.0f - p) * (1.0f - p) * (1.0f - p);
            w->display_score = (float)w->score * ease;
        }
    }

    /* LAN race end conditions (this device). Limits are optional and
       host-set: distance 0 / time 0 mean limitless, so a limitless race
       ends only when one player is left climbing. Reaching a limit ends
       it for everyone who hears our STATE; our own death (already
       committed by the sim) => eliminated, race continues for survivors. */
    if (w->net_active && !w->net_result) {
        if (w->mode == MODE_PLAYING && w->net_target_m > 0 &&
            w->max_height / 10.0f >= (float)w->net_target_m) {
            net_finish_run(w, au, native, 1u, 1u, w->net.local_id);
        } else if (w->mode == MODE_PLAYING && w->net_limit_time_s > 0 &&
                   w->net_race_t >= (float)w->net_limit_time_s) {
            float best_alt = w->max_height / 10.0f;
            uint8_t best_id = w->net.local_id;
            uint32_t ri;
            for (ri = 0; ri < w->remote_count; ++ri) {
                if (w->remotes[ri].has_pos && w->remotes[ri].height_m > best_alt) {
                    best_alt = w->remotes[ri].height_m;
                    best_id = (uint8_t)w->remotes[ri].id;
                }
            }
            if (best_id == w->net.local_id)
                net_finish_run(w, au, native, 1u, 6u, best_id);
            else
                net_finish_run(w, au, native, 2u, 6u, best_id);
        } else if (w->mode == MODE_GAMEOVER) {
            net_finish_run(w, au, native, 2u, 4u, 0xFFu);
        }
    }
}

/* ============================================================
 * GEOMETRY EMISSION HELPERS
 * ============================================================ */

typedef struct DrawBatch {
    SpriteVert * MU_RESTRICT verts;
    uint32_t    count;
    uint32_t    cap;
} DrawBatch;

MU_INLINE void push_quad(DrawBatch *b,
                         float x0, float y0, float x1, float y1,
                         float u0, float v0, float u1, float v1,
                         float r, float g, float bl, float a,
                         float fx0, float fx1, float fx2, float fx3,
                         float ex0, float ex1, float ex2, float ex3) {
    if (MU_UNLIKELY(b->count + 4u > b->cap)) return;
    SpriteVert *v = b->verts + b->count;
    v[0] = (SpriteVert){ .pos_uv = { x0, y0, u0, v0 }, .color = { r, g, bl, a }, .fx = { fx0, fx1, fx2, fx3 }, .extra = { ex0, ex1, ex2, ex3 } };
    v[1] = (SpriteVert){ .pos_uv = { x1, y0, u1, v0 }, .color = { r, g, bl, a }, .fx = { fx0, fx1, fx2, fx3 }, .extra = { ex0, ex1, ex2, ex3 } };
    v[2] = (SpriteVert){ .pos_uv = { x0, y1, u0, v1 }, .color = { r, g, bl, a }, .fx = { fx0, fx1, fx2, fx3 }, .extra = { ex0, ex1, ex2, ex3 } };
    v[3] = (SpriteVert){ .pos_uv = { x1, y1, u1, v1 }, .color = { r, g, bl, a }, .fx = { fx0, fx1, fx2, fx3 }, .extra = { ex0, ex1, ex2, ex3 } };
    b->count += 4u;
}

MU_INLINE void push_sprite(DrawBatch *b, const mu_sprite_rect *s,
                           float x, float y, float w, float h,
                           float r, float g, float bl, float a, float flash) {
    if (MU_UNLIKELY(b->count + 4u > b->cap)) return;
    float x0 = x - s->ax * w, y0 = y - s->ay * h;
    float x1 = x0 + w,        y1 = y0 + h;
    float u0 = s->u0, v0 = s->v0, u1 = s->u1, v1 = s->v1;
    SpriteVert *v = b->verts + b->count;
    v[0] = (SpriteVert){ .pos_uv = { x0, y0, u0, v0 }, .color = { r, g, bl, a }, .fx = { 0.0f, flash, 0.0f, 0.0f } };
    v[1] = (SpriteVert){ .pos_uv = { x1, y0, u1, v0 }, .color = { r, g, bl, a }, .fx = { 0.0f, flash, 0.0f, 0.0f } };
    v[2] = (SpriteVert){ .pos_uv = { x0, y1, u0, v1 }, .color = { r, g, bl, a }, .fx = { 0.0f, flash, 0.0f, 0.0f } };
    v[3] = (SpriteVert){ .pos_uv = { x1, y1, u1, v1 }, .color = { r, g, bl, a }, .fx = { 0.0f, flash, 0.0f, 0.0f } };
    b->count += 4u;
}

static void push_sprite_rot(DrawBatch *b, const mu_sprite_rect *s,
                            float x, float y, float w, float h, float rot,
                            float r, float g, float bl, float a, float flash) {
    if (rot == 0.0f) { push_sprite(b, s, x, y, w, h, r, g, bl, a, flash); return; }
    if (MU_UNLIKELY(b->count + 4u > b->cap)) return;
    float cs = cosf(rot), sn = sinf(rot);
    float lx0 = -s->ax * w, lx1 = lx0 + w;
    float ly0 = -s->ay * h, ly1 = ly0 + h;
    float u0 = s->u0, v0 = s->v0, u1 = s->u1, v1 = s->v1;
    SpriteVert *v = b->verts + b->count;
    v[0] = (SpriteVert){ .pos_uv = { x + cs * lx0 - sn * ly0, y + sn * lx0 + cs * ly0, u0, v0 }, .color = { r, g, bl, a }, .fx = { 0.0f, flash, 0.0f, 0.0f } };
    v[1] = (SpriteVert){ .pos_uv = { x + cs * lx1 - sn * ly0, y + sn * lx1 + cs * ly0, u1, v0 }, .color = { r, g, bl, a }, .fx = { 0.0f, flash, 0.0f, 0.0f } };
    v[2] = (SpriteVert){ .pos_uv = { x + cs * lx0 - sn * ly1, y + sn * lx0 + cs * ly1, u0, v1 }, .color = { r, g, bl, a }, .fx = { 0.0f, flash, 0.0f, 0.0f } };
    v[3] = (SpriteVert){ .pos_uv = { x + cs * lx1 - sn * ly1, y + sn * lx1 + cs * ly1, u1, v1 }, .color = { r, g, bl, a }, .fx = { 0.0f, flash, 0.0f, 0.0f } };
    b->count += 4u;
}

/* Sprite with a per-draw anchor (cosmetics need bottom/edge pivots, not atlas anchors). */
static void push_sprite_a(DrawBatch *b, const mu_sprite_rect *s,
                          float x, float y, float w, float h, float rot,
                          float ax, float ay,
                          float r, float g, float bl, float a, float flash) {
    if (MU_UNLIKELY(b->count + 4u > b->cap)) return;
    float cs = cosf(rot), sn = sinf(rot);
    float lx0 = -ax * w, lx1 = lx0 + w;
    float ly0 = -ay * h, ly1 = ly0 + h;
    float u0 = s->u0, v0 = s->v0, u1 = s->u1, v1 = s->v1;
    SpriteVert *v = b->verts + b->count;
    v[0] = (SpriteVert){ .pos_uv = { x + cs * lx0 - sn * ly0, y + sn * lx0 + cs * ly0, u0, v0 }, .color = { r, g, bl, a }, .fx = { 0.0f, flash, 0.0f, 0.0f } };
    v[1] = (SpriteVert){ .pos_uv = { x + cs * lx1 - sn * ly0, y + sn * lx1 + cs * ly0, u1, v0 }, .color = { r, g, bl, a }, .fx = { 0.0f, flash, 0.0f, 0.0f } };
    v[2] = (SpriteVert){ .pos_uv = { x + cs * lx0 - sn * ly1, y + sn * lx0 + cs * ly1, u0, v1 }, .color = { r, g, bl, a }, .fx = { 0.0f, flash, 0.0f, 0.0f } };
    v[3] = (SpriteVert){ .pos_uv = { x + cs * lx1 - sn * ly1, y + sn * lx1 + cs * ly1, u1, v1 }, .color = { r, g, bl, a }, .fx = { 0.0f, flash, 0.0f, 0.0f } };
    b->count += 4u;
}

static void push_sdf_box(DrawBatch *b, Rect rect, float radius, float border_w,
                         float r, float g, float bl, float a,
                         float br, float bg, float bb) {
    push_quad(b, rect.x, rect.y, rect.x + rect.w, rect.y + rect.h,
              -1.0f, -1.0f, 1.0f, 1.0f,
              r, g, bl, a,
              1.0f, radius, border_w, rect.w * 0.5f,
              rect.h * 0.5f, br, bg, bb);
}

static void push_text(DrawBatch *b, const Assets *as, const char *txt,
                      float x, float y, float px_h, int align,
                      float r, float g, float bl, float a, bool shadow) {
    const mu_font *fn = &as->font;
    float sc = px_h / fmaxf(fn->size, 1.0f);
    float tw = 0.0f;
    uint32_t ng = 0u;
    for (const unsigned char *c = (const unsigned char *)txt; *c; c++) {
        if (mu_font_has_glyph(fn, *c)) { tw += fn->glyphs[*c].adv * sc; ng++; }
    }
    if (MU_UNLIKELY(ng == 0u)) return;

    uint32_t need = (shadow ? 8u : 4u) * ng;
    if (MU_UNLIKELY(b->count + need > b->cap)) return;

    float pen_x = x - (align == 0 ? tw * 0.5f : (align > 0 ? tw : 0.0f));
    SpriteVert *dst_fg = b->verts + b->count + (shadow ? 4u * ng : 0u);
    SpriteVert *dst_sh = b->verts + b->count;
    float sh_dx = shadow ? fmaxf(1.5f, px_h * 0.06f) * 0.4f : 0.0f;
    float sh_dy = shadow ? fmaxf(1.5f, px_h * 0.06f) : 0.0f;
    float sh_a  = a * 0.52f;

    for (const unsigned char *c = (const unsigned char *)txt; *c; c++) {
        uint32_t code = *c;
        if (!mu_font_has_glyph(fn, code)) continue;
        const mu_glyph *gl = &fn->glyphs[code];
        float x0 = pen_x + gl->ox * sc, y0 = y + gl->oy * sc;
        float x1 = x0 + gl->w * sc,     y1 = y0 + gl->h * sc;
        float u0 = gl->u0, v0 = gl->v0, u1 = gl->u1, v1 = gl->v1;

        if (shadow) {
            float sx0 = x0 + sh_dx, sy0 = y0 + sh_dy;
            float sx1 = x1 + sh_dx, sy1 = y1 + sh_dy;
            dst_sh[0] = (SpriteVert){ .pos_uv = { sx0, sy0, u0, v0 }, .color = { 0.07f, 0.05f, 0.12f, sh_a }, .fx = { 2.0f, 0, 0, 0 } };
            dst_sh[1] = (SpriteVert){ .pos_uv = { sx1, sy0, u1, v0 }, .color = { 0.07f, 0.05f, 0.12f, sh_a }, .fx = { 2.0f, 0, 0, 0 } };
            dst_sh[2] = (SpriteVert){ .pos_uv = { sx0, sy1, u0, v1 }, .color = { 0.07f, 0.05f, 0.12f, sh_a }, .fx = { 2.0f, 0, 0, 0 } };
            dst_sh[3] = (SpriteVert){ .pos_uv = { sx1, sy1, u1, v1 }, .color = { 0.07f, 0.05f, 0.12f, sh_a }, .fx = { 2.0f, 0, 0, 0 } };
            dst_sh += 4;
        }
        dst_fg[0] = (SpriteVert){ .pos_uv = { x0, y0, u0, v0 }, .color = { r, g, bl, a }, .fx = { 2.0f, 0, 0, 0 } };
        dst_fg[1] = (SpriteVert){ .pos_uv = { x1, y0, u1, v0 }, .color = { r, g, bl, a }, .fx = { 2.0f, 0, 0, 0 } };
        dst_fg[2] = (SpriteVert){ .pos_uv = { x0, y1, u0, v1 }, .color = { r, g, bl, a }, .fx = { 2.0f, 0, 0, 0 } };
        dst_fg[3] = (SpriteVert){ .pos_uv = { x1, y1, u1, v1 }, .color = { r, g, bl, a }, .fx = { 2.0f, 0, 0, 0 } };
        dst_fg += 4;
        pen_x += gl->adv * sc;
    }
    b->count += need;
}

/* ============================================================
 * SOFT-BODY HERO ORB & RIBBON TRAIL MESH
 * ============================================================ */

static void emit_orb(BlobVert * MU_RESTRICT bv, uint32_t *cnt, uint32_t cap,
                     float cx, float cy, float rx, float ry, float tilt, float angry, int tint) {
    const int segs = 30;
    if (*cnt + (uint32_t)segs * 3u > cap) return;
    float cs = cosf(tilt), sn = sinf(tilt);
    /* MochiTint palettes: 0 cream, 1 rose, 2 mint, 3 lavender (shop skins). */
    static const float TINT_TOP[4][3] = { {1.00f,0.99f,0.94f}, {1.00f,0.88f,0.90f}, {0.88f,1.00f,0.94f}, {0.92f,0.88f,1.00f} };
    static const float TINT_BOT[4][3] = { {0.99f,0.80f,0.56f}, {0.98f,0.62f,0.68f}, {0.55f,0.92f,0.72f}, {0.68f,0.62f,0.96f} };
    int ti = (tint >= 0 && tint < 4) ? tint : 0;
    float am = angry * 0.55f;
    float top[4], bot[4];
    for (int c = 0; c < 3; c++) {
        top[c] = TINT_TOP[ti][c] * (1.0f - am) + (c == 0 ? 1.0f : (c == 1 ? 0.45f : 0.28f)) * am;
        bot[c] = TINT_BOT[ti][c] * (1.0f - am) + (c == 0 ? 0.99f : (c == 1 ? 0.46f : 0.28f)) * am;
    }
    top[3] = 1.0f; bot[3] = 1.0f;

    for (int i = 0; i < segs; i++) {
        float a0 = (float)i / (float)segs * 6.2831853f;
        float a1 = (float)(i + 1) / (float)segs * 6.2831853f;
        float gx0 = cosf(a0), gy0 = sinf(a0);
        float gx1 = cosf(a1), gy1 = sinf(a1);
        float m0  = 1.0f + 0.07f * fmaxf(0.0f, gy0) * (1.0f - fabsf(gy0) * 0.4f);
        float m1  = 1.0f + 0.07f * fmaxf(0.0f, gy1) * (1.0f - fabsf(gy1) * 0.4f);
        float lx0 = gx0 * rx * m0, ly0 = gy0 * ry;
        float lx1 = gx1 * rx * m1, ly1 = gy1 * ry;

        BlobVert *v = bv + *cnt;
        v[0] = (BlobVert){ .pos_uv = { cx, cy, 0, 0 }, .g_mode = { 0, 0, 0.0f, 0.0f },
                           .col_top = { top[0], top[1], top[2], top[3] }, .col_bot = { bot[0], bot[1], bot[2], bot[3] } };
        v[1] = (BlobVert){ .pos_uv = { cx + cs * lx0 - sn * ly0, cy + sn * lx0 + cs * ly0, 0, 0 }, .g_mode = { gx0, gy0, 1.04f, 0.0f },
                           .col_top = { top[0], top[1], top[2], top[3] }, .col_bot = { bot[0], bot[1], bot[2], bot[3] } };
        v[2] = (BlobVert){ .pos_uv = { cx + cs * lx1 - sn * ly1, cy + sn * lx1 + cs * ly1, 0, 0 }, .g_mode = { gx1, gy1, 1.04f, 0.0f },
                           .col_top = { top[0], top[1], top[2], top[3] }, .col_bot = { bot[0], bot[1], bot[2], bot[3] } };
        *cnt += 3u;
    }
}

static void emit_trail(BlobVert * MU_RESTRICT bv, uint32_t *cnt, uint32_t cap, const GameWorld *w, float cur_x, float cur_y) {
    if (w->trail_n < 2u) return;
    float boost  = clampf((-w->vy - 520.0f) / 600.0f, 0.0f, 1.0f);
    float flow   = clampf((float)(w->combo - 2) / 8.0f, 0.0f, 1.0f);
    float angry  = (w->angry_t > 0.0f) ? 1.0f : 0.0f;
    float energy = fmaxf(boost, fmaxf(flow, angry));
    float w_sc   = 1.0f + 0.30f * boost + 0.16f * flow + 0.22f * angry;
    float r0 = 0.94f + 0.06f * energy, g0 = 0.40f + 0.42f * energy - 0.12f * angry, b0 = 0.34f + 0.10f * energy - 0.18f * angry;
    float r1 = 0.98f + 0.02f * energy, g1 = 0.62f + 0.32f * energy - 0.10f * angry, b1 = 0.42f + 0.24f * energy - 0.18f * angry;

    for (uint32_t i = 0; i + 1u < w->trail_n; i++) {
        if (*cnt + 6u > cap) break;
        float x0 = (i == 0u) ? cur_x : w->trail_x[i];
        float y0 = (i == 0u) ? cur_y : w->trail_y[i];
        float x1 = w->trail_x[i + 1u], y1 = w->trail_y[i + 1u];
        float dx = x1 - x0, dy = y1 - y0;
        float len = sqrtf(dx * dx + dy * dy);
        if (len < 0.1f || len > 120.0f) continue;
        float nx = -dy / len, ny = dx / len;

        float t0 = (float)i / (float)(w->trail_n - 1u);
        float t1 = (float)(i + 1u) / (float)(w->trail_n - 1u);
        float w0 = BALL_R * 0.48f * w_sc * (1.0f - t0 * 0.85f);
        float w1 = BALL_R * 0.48f * w_sc * (1.0f - t1 * 0.85f);
        float a_base = 0.72f + 0.18f * energy;
        float a0 = a_base * (1.0f - t0) * (1.0f - t0);
        float a1 = a_base * (1.0f - t1) * (1.0f - t1);

        BlobVert *v = bv + *cnt;
        v[0] = (BlobVert){ .pos_uv = { x0 - nx * w0, y0 - ny * w0, 0, 0 }, .g_mode = { 0, 0, -1.0f, 1.0f }, .col_top = { r0, g0, b0, a0 } };
        v[1] = (BlobVert){ .pos_uv = { x0 + nx * w0, y0 + ny * w0, 0, 0 }, .g_mode = { 0, 0,  1.0f, 1.0f }, .col_top = { r0, g0, b0, a0 } };
        v[2] = (BlobVert){ .pos_uv = { x1 - nx * w1, y1 - ny * w1, 0, 0 }, .g_mode = { 0, 0, -1.0f, 1.0f }, .col_top = { r1, g1, b1, a1 } };
        v[3] = v[2];
        v[4] = v[1];
        v[5] = (BlobVert){ .pos_uv = { x1 + nx * w1, y1 + ny * w1, 0, 0 }, .g_mode = { 0, 0,  1.0f, 1.0f }, .col_top = { r1, g1, b1, a1 } };
        *cnt += 6u;
    }
}

/* Draw one equipped cosmetic over/under the hero. slot selects A or B sprite. */
static void draw_cosmetic(DrawBatch *b, const Assets *as, CosItem item, bool second,
                          float cx, float cy, float rx, float ry, float tilt,
                          float rot_extra, float dy_extra, float alpha) {
    if (item <= COS_NONE || item >= COS_ITEM_COUNT) return;
    const CosmeticDef *d = &COS_DEFS[item];
    SpriteId sid = second ? d->spr_b : d->spr_a;
    if (sid == SPR_COUNT) return;

    float sx = clampf(rx / BALL_R, 0.70f, 1.35f);
    float sy = clampf(ry / BALL_R, 0.70f, 1.35f);
    float ox = second ? d->ox2 : d->ox;
    float oy = second ? d->oy2 : d->oy;
    float w  = second ? d->w2  : d->w;
    float h  = second ? d->h2  : d->h;
    float ax = second ? d->ax2 : d->ax;
    float ay = second ? d->ay2 : d->ay;

    float cs = cosf(tilt), sn = sinf(tilt);
    float lx = ox * BALL_R * sx;
    float ly = oy * BALL_R * sy + dy_extra;
    float px = cx + cs * lx - sn * ly;
    float py = cy + sn * lx + cs * ly;
    push_sprite_a(b, spr_rect(as, sid), px, py, w * sx, h * sy,
                  tilt + d->rot + rot_extra, ax, ay, 1.0f, 1.0f, 1.0f, alpha, 0.0f);
}

static float cosmetic_sway(const GameWorld *w) {
    return clampf(-w->vx * 0.00055f, -0.28f, 0.28f);
}

static void draw_gen_cosmetic(DrawBatch *b, const Assets *as, uint8_t eq_1based, CosSlot slot,
                              float cx, float cy, float rx, float ry, float tilt,
                              float rot_extra, float alpha) {
    if (eq_1based == 0u || eq_1based > GEN_COS_COUNT) return;
    int idx = (int)eq_1based - 1;
    const mu_sprite_rect *sr = mu_atlas_rect(&as->atlas, as->cos_spr[idx]);
    float sx = clampf(rx / BALL_R, 0.70f, 1.45f);
    float sy = clampf(ry / BALL_R, 0.70f, 1.45f);
    static const float SLOT_OX[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    static const float SLOT_OY[4] = { -0.82f, 0.14f, -0.10f, 0.48f };
    static const float SLOT_W[4]  = { 34.0f, 36.0f, 31.0f, 32.0f };
    static const float SLOT_H[4]  = { 21.0f, 24.0f, 14.0f, 15.0f };
    float cs = cosf(tilt), sn = sinf(tilt);
    float lx = SLOT_OX[slot] * BALL_R * sx;
    float ly = SLOT_OY[slot] * BALL_R * sy;
    float px = cx + cs * lx - sn * ly;
    float py = cy + sn * lx + cs * ly;
    push_sprite_a(b, sr, px, py, SLOT_W[slot] * sx, SLOT_H[slot] * sy,
                  tilt + rot_extra, 0.5f, 0.5f, 1.0f, 1.0f, 1.0f, alpha, 0.0f);
}

static void draw_hero_cosmetics(DrawBatch *b, const Assets *as, const GameWorld *w,
                                bool back_pass, float cx, float cy, float rx, float ry,
                                float tilt, float alpha) {
    float sway = cosmetic_sway(w);
    if (back_pass) {
        if (w->save.gen_equipped[COS_SLOT_BACK] > 0u) {
            draw_gen_cosmetic(b, as, w->save.gen_equipped[COS_SLOT_BACK], COS_SLOT_BACK,
                              cx, cy, rx, ry, tilt, sway + sinf(w->time * 6.0f) * 0.05f, alpha);
            return;
        }
        CosItem it = (CosItem)w->save.equipped[COS_SLOT_BACK];
        if (it == COS_WINGS) {
            float flutter = sinf(w->time * 9.0f) * 0.08f;
            draw_cosmetic(b, as, it, false, cx, cy, rx, ry, tilt, sway + flutter, 0.0f, alpha);
            draw_cosmetic(b, as, it, true,  cx, cy, rx, ry, tilt, sway - flutter, 0.0f, alpha);
        } else if (it == COS_CAPE) {
            draw_cosmetic(b, as, it, false, cx, cy, rx, ry, tilt,
                          sway * 1.2f + sinf(w->time * 5.0f) * 0.05f, 0.0f, alpha);
        } else {
            draw_cosmetic(b, as, it, false, cx, cy, rx, ry, tilt, 0.0f, 0.0f, alpha);
        }
        return;
    }

    if (w->save.gen_equipped[COS_SLOT_FACE] > 0u) {
        draw_gen_cosmetic(b, as, w->save.gen_equipped[COS_SLOT_FACE], COS_SLOT_FACE, cx, cy, rx, ry, tilt, 0.0f, alpha);
    } else {
        draw_cosmetic(b, as, (CosItem)w->save.equipped[COS_SLOT_FACE], false, cx, cy, rx, ry, tilt, 0.0f, 0.0f, alpha);
    }

    if (w->save.gen_equipped[COS_SLOT_HEAD] > 0u) {
        draw_gen_cosmetic(b, as, w->save.gen_equipped[COS_SLOT_HEAD], COS_SLOT_HEAD,
                          cx, cy, rx, ry, tilt, sinf(w->time * 3.1f) * 0.025f, alpha);
    } else {
        CosItem head = (CosItem)w->save.equipped[COS_SLOT_HEAD];
        float bob = (head == COS_HALO) ? -1.3f * sinf(w->time * 2.6f) : 0.0f;
        float wobble = (head != COS_NONE) ? sinf(w->time * 3.1f) * 0.025f : 0.0f;
        draw_cosmetic(b, as, head, false, cx, cy, rx, ry, tilt, wobble, bob, alpha);
    }

    if (w->save.gen_equipped[COS_SLOT_NECK] > 0u) {
        draw_gen_cosmetic(b, as, w->save.gen_equipped[COS_SLOT_NECK], COS_SLOT_NECK,
                          cx, cy, rx, ry, tilt, sway * 0.5f + sinf(w->time * 6.0f) * 0.04f, alpha);
    } else {
        draw_cosmetic(b, as, (CosItem)w->save.equipped[COS_SLOT_NECK], false, cx, cy, rx, ry, tilt,
                      sway * 0.5f + sinf(w->time * 6.0f) * 0.04f, 0.0f, alpha);
    }
}

/* Oklab color space interpolation (sRGB -> Linear -> Oklab -> Linear -> sRGB) */
static void srgb_to_oklab(const float c[3], float out[4]) {
    float l = powf(fmaxf(c[0], 0.0f), 2.2f);
    float m = powf(fmaxf(c[1], 0.0f), 2.2f);
    float s = powf(fmaxf(c[2], 0.0f), 2.2f);
    float l_ = cbrtf(fmaxf(0.41222147f * l + 0.53633254f * m + 0.05144599f * s, 1e-6f));
    float m_ = cbrtf(fmaxf(0.21190350f * l + 0.68069955f * m + 0.10739696f * s, 1e-6f));
    float s_ = cbrtf(fmaxf(0.08830246f * l + 0.28171884f * m + 0.62997870f * s, 1e-6f));
    out[0] = 0.21045426f * l_ + 0.79361779f * m_ - 0.00407205f * s_;
    out[1] = 1.97799850f * l_ - 2.42859221f * m_ + 0.45059371f * s_;
    out[2] = 0.02590404f * l_ + 0.78277177f * m_ - 0.80867577f * s_;
    out[3] = 0.0f;
}

static void oklab_to_srgb(const float ok[3], float out[4]) {
    float L = ok[0], A = ok[1], B = ok[2];
    float l_ = L + 0.39633778f * A + 0.21580376f * B;
    float m_ = L - 0.10556135f * A - 0.06385417f * B;
    float s_ = L - 0.08948418f * A - 1.29148555f * B;
    float l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
    float lr = clampf(+4.07674166f * l - 3.30771159f * m + 0.23096993f * s, 0.0f, 1.0f);
    float lg = clampf(-1.26843800f * l + 2.60975740f * m - 0.34131940f * s, 0.0f, 1.0f);
    float lb2= clampf(-0.00419609f * l - 0.70341861f * m + 1.70761470f * s, 0.0f, 1.0f);
    out[0] = powf(lr, 1.0f / 2.2f);
    out[1] = powf(lg, 1.0f / 2.2f);
    out[2] = powf(lb2, 1.0f / 2.2f);
    out[3] = 1.0f;
}

static void oklab_lerp_rgb(const float a[3], const float b[3], float t, float out[4]) {
    float oka[4], okb[4], ok[3];
    srgb_to_oklab(a, oka);
    srgb_to_oklab(b, okb);
    ok[0] = oka[0] + (okb[0] - oka[0]) * t;
    ok[1] = oka[1] + (okb[1] - oka[1]) * t;
    ok[2] = oka[2] + (okb[2] - oka[2]) * t;
    oklab_to_srgb(ok, out);
}

typedef struct { float top[3], mid[3], hor[3], cld[3], far[3], near[3], sh_alt, star, aurora, fx[4]; } SeasonPal;
/* Cohesive seasonal palettes (0..20). The last band is Midnight Garden:
   a deep indigo night with a lantern moon, dense stars and a faint aurora.
   It is the only palette with a non-zero `night` flag, which turns on the
   moon, player lantern light, fireflies, spirit birds and lantern towers. */
static const SeasonPal THEME_PALS[SEASON_COUNT] = {
    /* 0  Spring    */ { {0.42f,0.52f,0.82f}, {0.86f,0.73f,0.87f}, {1.00f,0.91f,0.86f}, {1.00f,0.96f,0.98f}, {0.46f,0.63f,0.54f}, {0.31f,0.48f,0.42f}, 140.0f, 0.03f, 0.00f, {1.0f, 0.0f, 0.0f, 0.0f} },
    /* 1  Meadow    */ { {0.23f,0.52f,0.79f}, {0.51f,0.81f,0.90f}, {0.99f,0.88f,0.71f}, {1.00f,0.99f,0.96f}, {0.36f,0.59f,0.56f}, {0.20f,0.42f,0.41f}, 160.0f, 0.02f, 0.00f, {0.0f, 0.0f, 0.0f, 0.65f} },
    /* 2  Rainy     */ { {0.22f,0.42f,0.56f}, {0.42f,0.68f,0.76f}, {0.78f,0.92f,0.90f}, {0.88f,0.96f,0.98f}, {0.28f,0.50f,0.50f}, {0.18f,0.38f,0.39f}, 320.0f, 0.08f, 0.00f, {0.0f, 0.0f, 1.0f, 0.0f} },
    /* 3  Monsoon   */ { {0.15f,0.39f,0.47f}, {0.29f,0.59f,0.64f}, {0.66f,0.84f,0.78f}, {0.82f,0.93f,0.92f}, {0.23f,0.45f,0.41f}, {0.16f,0.34f,0.32f}, 420.0f, 0.15f, 0.05f, {0.0f, 0.0f, 0.8f, 0.0f} },
    /* 4  Desert    */ { {0.72f,0.46f,0.34f}, {0.93f,0.68f,0.44f}, {1.00f,0.88f,0.64f}, {1.00f,0.95f,0.84f}, {0.76f,0.56f,0.38f}, {0.60f,0.42f,0.29f}, 560.0f, 0.35f, 0.00f, {0.0f, 0.0f, 0.0f, 0.85f} },
    /* 5  Sunflower */ { {0.28f,0.58f,0.84f}, {0.64f,0.86f,0.92f}, {1.00f,0.93f,0.68f}, {1.00f,0.99f,0.92f}, {0.42f,0.66f,0.40f}, {0.26f,0.48f,0.26f}, 180.0f, 0.02f, 0.00f, {0.0f, 0.0f, 0.0f, 0.80f} },
    /* 6  Bamboo    */ { {0.22f,0.48f,0.42f}, {0.46f,0.74f,0.60f}, {0.82f,0.94f,0.78f}, {0.94f,0.99f,0.94f}, {0.28f,0.54f,0.38f}, {0.18f,0.38f,0.28f}, 280.0f, 0.05f, 0.00f, {0.0f, 0.0f, 0.0f, 0.50f} },
    /* 7  Lavender  */ { {0.44f,0.36f,0.72f}, {0.76f,0.60f,0.88f}, {1.00f,0.86f,0.82f}, {1.00f,0.94f,0.98f}, {0.48f,0.44f,0.66f}, {0.34f,0.30f,0.52f}, 480.0f, 0.25f, 0.10f, {0.8f, 0.0f, 0.0f, 0.0f} },
    /* 8  Coral     */ { {0.18f,0.56f,0.78f}, {0.42f,0.84f,0.88f}, {0.88f,0.98f,0.96f}, {0.98f,1.00f,1.00f}, {0.28f,0.64f,0.72f}, {0.18f,0.48f,0.58f}, 240.0f, 0.05f, 0.00f, {0.0f, 0.0f, 0.0f, 0.45f} },
    /* 9  Autumn    */ { {0.41f,0.27f,0.47f}, {0.84f,0.46f,0.36f}, {1.00f,0.73f,0.41f}, {1.00f,0.88f,0.74f}, {0.55f,0.41f,0.31f}, {0.42f,0.31f,0.25f}, 700.0f, 0.45f, 0.15f, {0.0f, 0.0f, 0.0f, 1.00f} },
    /* 10 Lantern   */ { {0.18f,0.16f,0.38f}, {0.48f,0.26f,0.46f}, {0.92f,0.54f,0.38f}, {0.96f,0.82f,0.72f}, {0.32f,0.22f,0.38f}, {0.20f,0.14f,0.28f}, 860.0f, 0.65f, 0.10f, {0.0f, 0.0f, 0.0f, 0.90f} },
    /* 11 Cavern    */ { {0.12f,0.16f,0.36f}, {0.24f,0.36f,0.64f}, {0.48f,0.68f,0.88f}, {0.72f,0.86f,0.98f}, {0.20f,0.28f,0.48f}, {0.14f,0.18f,0.36f}, 1100.0f, 0.75f, 0.45f, {0.0f, 0.2f, 0.0f, 0.0f} },
    /* 12 Candy     */ { {0.52f,0.58f,0.92f}, {0.96f,0.76f,0.90f}, {1.00f,0.94f,0.92f}, {1.00f,0.98f,1.00f}, {0.66f,0.64f,0.88f}, {0.52f,0.50f,0.76f}, 200.0f, 0.15f, 0.05f, {0.8f, 0.0f, 0.0f, 0.0f} },
    /* 13 Winter    */ { {0.36f,0.54f,0.77f}, {0.68f,0.83f,0.96f}, {0.94f,0.97f,1.00f}, {1.00f,1.00f,1.00f}, {0.56f,0.68f,0.83f}, {0.74f,0.84f,0.95f}, 240.0f, 0.25f, 0.22f, {0.0f, 1.0f, 0.0f, 0.0f} },
    /* 14 Ember     */ { {0.16f,0.10f,0.18f}, {0.44f,0.18f,0.22f}, {0.94f,0.46f,0.22f}, {0.62f,0.42f,0.38f}, {0.30f,0.18f,0.18f}, {0.18f,0.12f,0.14f}, 960.0f, 0.60f, 0.15f, {0.0f, 0.0f, 0.0f, 1.00f} },
    /* 15 Shrine    */ { {0.10f,0.14f,0.34f}, {0.22f,0.30f,0.56f}, {0.54f,0.58f,0.82f}, {0.78f,0.84f,0.98f}, {0.22f,0.26f,0.46f}, {0.14f,0.18f,0.34f}, 1200.0f, 0.90f, 0.55f, {0.4f, 0.0f, 0.0f, 0.0f} },
    /* 16 Cosmos    */ { {0.05f,0.06f,0.21f}, {0.13f,0.19f,0.40f}, {0.26f,0.36f,0.58f}, {0.48f,0.58f,0.84f}, {0.31f,0.42f,0.62f}, {0.19f,0.27f,0.46f}, 1500.0f, 1.00f, 1.00f, {0.0f, 0.0f, 0.0f, 0.0f} },
    /* 17 CandyWld  */ { {0.46f,0.72f,0.92f}, {0.99f,0.68f,0.86f}, {1.00f,0.94f,0.86f}, {1.00f,0.98f,0.99f}, {0.78f,0.60f,0.86f}, {0.62f,0.44f,0.74f}, 210.0f, 0.12f, 0.04f, {0.7f, 0.0f, 0.0f, 0.0f} },
    /* 18 Underwtr  */ { {0.04f,0.26f,0.48f}, {0.10f,0.52f,0.72f}, {0.34f,0.82f,0.88f}, {0.72f,0.96f,1.00f}, {0.08f,0.38f,0.54f}, {0.05f,0.28f,0.42f}, 420.0f, 0.10f, 0.55f, {0.0f, 0.0f, 0.0f, 0.45f} },
    /* 19 CottonFlf */ { {0.62f,0.76f,0.96f}, {0.90f,0.88f,0.98f}, {1.00f,0.95f,0.96f}, {1.00f,1.00f,1.00f}, {0.82f,0.84f,0.95f}, {0.72f,0.74f,0.89f}, 160.0f, 0.04f, 0.00f, {0.3f, 0.0f, 0.0f, 0.0f} },
    /* 20 Nocturne  */ { {0.006f,0.009f,0.032f}, {0.016f,0.030f,0.082f}, {0.034f,0.060f,0.132f}, {0.150f,0.200f,0.350f}, {0.030f,0.050f,0.108f}, {0.010f,0.018f,0.052f}, 1520.0f, 1.00f, 0.16f, {0.0f, 0.0f, 0.0f, 0.0f} },
    /* 21 Mushroom  */ { {0.045f,0.075f,0.130f}, {0.095f,0.175f,0.205f}, {0.32f,0.45f,0.39f}, {0.56f,0.68f,0.60f}, {0.10f,0.22f,0.20f}, {0.045f,0.12f,0.115f}, 760.0f, 0.38f, 0.12f, {0.0f, 0.0f, 0.0f, 0.0f} },
};

static void eval_sky_palette(float alt_m, FrameData *fd) {
    int theme = theme_at_m(alt_m);
    float band_start;
    if (alt_m >= CYCLE_START_M) {
        band_start = CYCLE_START_M +
                     (float)((int)((alt_m - CYCLE_START_M) / CYCLE_STEP_M)) * CYCLE_STEP_M;
    } else {
        int t = 0;
        while (t < SEASON_COUNT - 1 && alt_m >= THEME_BOUNDS[t]) t++;
        band_start = (t == 0) ? 0.0f : THEME_BOUNDS[t - 1];
    }
    float local = alt_m - band_start;
    float bt = (alt_m < 400.0f) ? 1.0f : clampf(local / 450.0f, 0.0f, 1.0f);
    bt = bt * bt * (3.0f - 2.0f * bt);
    int base_t = (theme - season_base() + SEASON_COUNT) % SEASON_COUNT;
    int prev_theme = (alt_m < CYCLE_START_M && base_t == 0)
                   ? theme
                   : (theme + SEASON_COUNT - 1) % SEASON_COUNT;
    const SeasonPal *pp = &THEME_PALS[prev_theme];
    const SeasonPal *cp = &THEME_PALS[theme];
#ifdef MUGFX_DIAGNOSTICS
    if (dbg_theme_override() >= 0) {
        pp = cp = &THEME_PALS[theme];
        /* Keep the preview honest: evaluate the sky at the biome's own
           atmosphere height so the sun, clouds and hills fade out. */
        bt = 1.0f;
    }
#endif

    const float *pa[6] = { pp->top, pp->mid, pp->hor, pp->cld, pp->far, pp->near };
    const float *ca[6] = { cp->top, cp->mid, cp->hor, cp->cld, cp->far, cp->near };
    float *dst[6] = { fd->sky_top, fd->sky_mid, fd->sky_hor, fd->cloud_col, fd->hill_far, fd->hill_near };
    for (int k = 0; k < 6; k++) {
        oklab_lerp_rgb(pa[k], ca[k], bt, dst[k]);
    }
    /* Hoist the forward Oklab transform out of the sky pixel shader: these are
       the same three stops, so convert once per frame instead of per pixel. */
    srgb_to_oklab(fd->sky_top, fd->sky_top_ok);
    srgb_to_oklab(fd->sky_mid, fd->sky_mid_ok);
    srgb_to_oklab(fd->sky_hor, fd->sky_hor_ok);
    fd->params[1] = pp->sh_alt + (cp->sh_alt - pp->sh_alt) * bt;
    fd->params[2] = pp->star + (cp->star - pp->star) * bt;
    fd->params[3] = pp->aurora + (cp->aurora - pp->aurora) * bt;
    for (int k = 0; k < 4; k++) {
        fd->season_fx[k] = pp->fx[k] + (cp->fx[k] - pp->fx[k]) * bt;
    }
    /* 0..1 night mask: fades in across the Midnight Garden band entrance and
       back out into the dawn of the next cycle. Drives moon, player lantern,
       fireflies, spirit birds and lantern towers. */
    float night_a = (prev_theme == NIGHT_THEME) ? 1.0f : 0.0f;
    float night_b = (theme == NIGHT_THEME) ? 1.0f : 0.0f;
    fd->night[0] = night_a + (night_b - night_a) * bt;
}

/* ============================================================
 * UI LAYOUT & INPUT
 * ============================================================ */

typedef struct UiLayout {
    float sw, sh, uis, safe_top;
    Rect  btn_pause;
    Rect  btn_sound;
    Rect  btn_sound_top;
    Rect  btn_wrap_top;
    Rect  btn_ctrl_top;
    Rect  btn_ctrl_l;
    Rect  btn_ctrl_r;
    Rect  btn_jump_help;
    Rect  btn_play;
    Rect  btn_resume;
    Rect  btn_restart;
    Rect  btn_sound_modal;
    Rect  btn_wrap_modal;
    Rect  btn_ctrl_modal;
    Rect  btn_opacity_modal;
    Rect  btn_menu;
    Rect  btn_replay;
    Rect  btn_menu_go;
    Rect  btn_help;
    Rect  tut_card;
    Rect  btn_tut;
    Rect  btn_shop;
    Rect  shop_card;
    Rect  shop_close;
    Rect  shop_tab_btn[6];
    Rect  shop_grid[8];
    Rect  shop_prev;
    Rect  shop_next;
    Rect  shop_life_up;
    Rect  cos_btn[COS_SLOT_COUNT];
    Rect  btn_net_host;
    Rect  btn_net_scan;
    Rect  btn_net_dist;
    Rect  btn_net_time;
    Rect  btn_net_start;
    Rect  btn_net_back;
    Rect  host_rows[MU_NET_MAX_HOSTS];
#ifdef MUGFX_DIAGNOSTICS
    Rect  btn_dbg;
    Rect  dbg_cmds[6];
#endif
} UiLayout;

static UiLayout compute_ui_layout(uint32_t sw_u, uint32_t sh_u, uint8_t btn_lift) {
    float sw = (float)sw_u;
    float sh = (float)sh_u;
    float uis = clampf(sw / 400.0f, 0.8f, 3.6f);
    float safe_top = fmaxf(42.0f * uis, sh * 0.045f);

    UiLayout ui = { .sw = sw, .sh = sh, .uis = uis, .safe_top = safe_top };
    float bsz = 44.0f * uis;
    ui.btn_pause     = (Rect){ sw - 16.0f * uis - bsz, safe_top, bsz, bsz };
    ui.btn_sound     = (Rect){ ui.btn_pause.x - 8.0f * uis - bsz, safe_top, bsz, bsz };
    ui.btn_sound_top = (Rect){ sw - 16.0f * uis - bsz, safe_top, bsz, bsz };
    float wrap_w    = 78.0f * uis;
    float ctrl_w    = 70.0f * uis;
    ui.btn_wrap_top = (Rect){ ui.btn_sound_top.x - 8.0f * uis - wrap_w, safe_top, wrap_w, bsz };
    ui.btn_ctrl_top = (Rect){ ui.btn_wrap_top.x - 6.0f * uis - ctrl_w, safe_top, ctrl_w, bsz };

    static const float BTN_LIFT_DP[4] = { 0.0f, 36.0f, 76.0f, 120.0f };
    float lift_px = BTN_LIFT_DP[btn_lift <= 3u ? btn_lift : 0u] * uis;
    float cbw = 132.0f * uis, cbh = 84.0f * uis, cpad = 14.0f * uis;
    float cby = sh - cbh - fmaxf(24.0f * uis, sh * 0.035f) - lift_px;
    ui.btn_ctrl_l = (Rect){ cpad, cby, cbw, cbh };
    ui.btn_ctrl_r = (Rect){ sw - cpad - cbw, cby, cbw, cbh };
    float jhw = 80.0f * uis, jhh = 58.0f * uis;
    ui.btn_jump_help = (Rect){ (sw - jhw) * 0.5f, cby + (cbh - jhh) * 0.5f, jhw, jhh };

    float play_w = 230.0f * uis;
    ui.btn_play = (Rect){ (sw - play_w) * 0.5f, sh * 0.415f, play_w, 62.0f * uis };

    float mw = 248.0f * uis, mh = 46.0f * uis, my = sh * 0.30f, mgap = 54.0f * uis;
    ui.btn_resume        = (Rect){ (sw - mw) * 0.5f, my, mw, mh };
    ui.btn_restart       = (Rect){ (sw - mw) * 0.5f, my + mgap, mw, mh };
    ui.btn_sound_modal   = (Rect){ (sw - mw) * 0.5f, my + mgap * 2.0f, mw, mh };
    ui.btn_wrap_modal    = (Rect){ (sw - mw) * 0.5f, my + mgap * 3.0f, mw, mh };
    ui.btn_ctrl_modal    = (Rect){ (sw - mw) * 0.5f, my + mgap * 4.0f, mw, mh };
    ui.btn_opacity_modal = (Rect){ (sw - mw) * 0.5f, my + mgap * 5.0f, mw, mh };
    ui.btn_menu          = (Rect){ (sw - mw) * 0.5f, my + mgap * 6.0f, mw, mh };
    {
        float go_bw = 148.0f * uis, go_gap = 12.0f * uis;
        float go_x0 = (sw - (2.0f * go_bw + go_gap)) * 0.5f;
        ui.btn_replay   = (Rect){ go_x0, sh * 0.44f, go_bw, 60.0f * uis };
        ui.btn_menu_go  = (Rect){ go_x0 + go_bw + go_gap, sh * 0.44f, go_bw, 60.0f * uis };
    }

    ui.btn_help = (Rect){ 16.0f * uis, safe_top, bsz, bsz };
    float tut_w = 320.0f * uis, tut_h = 368.0f * uis;
    ui.tut_card = (Rect){ (sw - tut_w) * 0.5f, sh * 0.5f - tut_h * 0.5f, tut_w, tut_h };
    float tut_bw = 210.0f * uis;
    ui.btn_tut = (Rect){ (sw - tut_bw) * 0.5f, ui.tut_card.y + tut_h - 62.0f * uis, tut_bw, 48.0f * uis };

    ui.btn_shop = (Rect){ ui.btn_help.x + ui.btn_help.w + 8.0f * uis, safe_top, 68.0f * uis, bsz };
    float shop_w = 348.0f * uis, shop_h = 440.0f * uis;
    ui.shop_card = (Rect){ (sw - shop_w) * 0.5f, sh * 0.5f - shop_h * 0.5f, shop_w, shop_h };
    ui.shop_close = (Rect){ (sw - tut_bw) * 0.5f, ui.shop_card.y + shop_h - 54.0f * uis, tut_bw, 42.0f * uis };
    /* 6 Shop Tabs */
    float tw = 50.0f * uis, tgap = 4.0f * uis;
    float tx0 = (sw - (6.0f * tw + 5.0f * tgap)) * 0.5f;
    for (int t = 0; t < 6; t++) {
        ui.shop_tab_btn[t] = (Rect){ tx0 + (float)t * (tw + tgap), ui.shop_card.y + 66.0f * uis, tw, 28.0f * uis };
    }
    /* 2x4 Item Grid (8 items per page) */
    float gw = 76.0f * uis, gh = 92.0f * uis, ggap = 6.0f * uis;
    float gx0 = (sw - (4.0f * gw + 3.0f * ggap)) * 0.5f;
    for (int g = 0; g < 8; g++) {
        int row = g / 4, col = g % 4;
        ui.shop_grid[g] = (Rect){ gx0 + (float)col * (gw + ggap),
                                  ui.shop_card.y + 104.0f * uis + (float)row * (gh + 8.0f * uis), gw, gh };
    }
    ui.shop_prev = (Rect){ ui.shop_card.x + 22.0f * uis, ui.shop_card.y + 318.0f * uis, 78.0f * uis, 34.0f * uis };
    ui.shop_next = (Rect){ ui.shop_card.x + shop_w - 100.0f * uis, ui.shop_card.y + 318.0f * uis, 78.0f * uis, 34.0f * uis };
    ui.shop_life_up = (Rect){ ui.shop_card.x + 20.0f * uis, ui.shop_card.y + 132.0f * uis,
                              shop_w - 40.0f * uis, 54.0f * uis };

    float cw = 88.0f * uis, cgap = 6.0f * uis;
    float ctotal = 4.0f * cw + 3.0f * cgap;
    float cx0 = (sw - ctotal) * 0.5f, cy  = sh * 0.365f;
    for (int s = 0; s < COS_SLOT_COUNT; s++) {
        ui.cos_btn[s] = (Rect){ cx0 + (float)s * (cw + cgap), cy, cw, 32.0f * uis };
    }

    /* LAN lobby controls (legacy-drawn; mui screens exclude net modes). */
    {
        float ly = sh * 0.26f;
        ui.btn_net_host  = (Rect){ (sw - mw) * 0.5f, ly, mw, mh };
        ui.btn_net_scan  = (Rect){ (sw - mw) * 0.5f, ly + mgap, mw, mh };
        ui.btn_net_dist  = (Rect){ (sw - mw) * 0.5f, ly + mgap * 2.0f, mw, mh };
        ui.btn_net_time  = (Rect){ (sw - mw) * 0.5f, ly + mgap * 3.0f, mw, mh };
        for (uint32_t hr = 0; hr < MU_NET_MAX_HOSTS; ++hr) {
            float rw = 300.0f * uis;
            ui.host_rows[hr] = (Rect){ (sw - rw) * 0.5f, ly + mgap * 4.0f + (float)hr * 42.0f * uis,
                                       rw, 36.0f * uis };
        }
        ui.btn_net_start = (Rect){ (sw - mw) * 0.5f, sh * 0.80f, mw, mh };
        ui.btn_net_back  = (Rect){ (sw - mw) * 0.5f, sh * 0.80f + mgap, mw, mh };
    }

#ifdef MUGFX_DIAGNOSTICS
    ui.btn_dbg = (Rect){ 14.0f * uis, safe_top + 62.0f * uis, 50.0f * uis, 24.0f * uis };
    float dw = 68.0f * uis, dh = 24.0f * uis, dgap = 5.0f * uis;
    float base_y = ui.btn_dbg.y + 44.0f * uis;
    for (int k = 0; k < 6; k++) {
        int col = k & 1, row = k >> 1;
        ui.dbg_cmds[k] = (Rect){ 14.0f * uis + (float)col * (dw + dgap), base_y + (float)row * (dh + dgap), dw, dh };
    }
#endif
    return ui;
}

/* ============================================================
 * MUI UI (screens owned by mui: menu / tutorial / shop / pause / game over)
 *
 * Custom MuiPlatform adapter over AndroidApp touch state. The stock
 * mui_platform_android() backend clobbers android_app->userData and the
 * lifecycle callbacks owned by android_app.c, so it cannot be used here.
 * Coordinate space matches the game: logical px (disp_w x disp_h after
 * pre-rotation swap), scale = disp_w / LOGICAL_W so 1 dp == 1 logical unit.
 * ============================================================ */

#include "mui/mui.h"
/* stb_image declarations only (implementation lives in vk_mobile.c). */
#include "stb_image.h"

typedef struct MuiPlat {
    AndroidApp *app;
    MuiEvent    queue[64];
    uint32_t    q_head, q_tail, q_count;
    uint32_t    fw, fh;       /* logical drawable px (post-rotation) */
    uint32_t    seen_w, seen_h;
    float       scale_v;
    /* Transition snapshot: mui_event_drain polls until poll() returns 0, so
     * events must be generated from state *changes*, never re-emitted from
     * live touch state (that loops forever while a finger is down). */
    bool        prev_down[APP_MAX_TOUCHES];
    bool        prev_released[APP_MAX_TOUCHES]; /* released is sticky per frame */
    float       prev_x[APP_MAX_TOUCHES], prev_y[APP_MAX_TOUCHES];
} MuiPlat;

static void mui_plat_push(MuiPlat *p, const MuiEvent *ev) {
    if (p->q_count >= 64u) return;
    p->queue[p->q_tail] = *ev;
    p->q_tail = (p->q_tail + 1u) & 63u;
    p->q_count++;
}

static void mui_plat_pointer(MuiPlat *p, MuiEvent *ev, uint16_t type, const TouchPoint *tp) {
    memset(ev, 0, sizeof *ev);
    ev->type = type;
    ev->pointer.id = (uint32_t)(tp->id < 0 ? 0 : tp->id);
    ev->pointer.pos = (MuiVec2){ tp->x, tp->y };
    ev->pointer.delta = (MuiVec2){ tp->dx, tp->dy };
    ev->pointer.pressure = 1.0f;
    ev->pointer.device = MUI_DEVICE_TOUCH;
    ev->pointer.down = (type == MUI_EVENT_POINTER_DOWN || type == MUI_EVENT_POINTER_MOVE);
    (void)p;
}

static uint32_t mui_plat_poll(void *user, MuiEvent *out, uint32_t cap) {
    MuiPlat *p = (MuiPlat *)user;
    AndroidApp *app = p->app;
    if (!app) return 0;
    if (p->fw != p->seen_w || p->fh != p->seen_h) {
        MuiEvent rev;
        memset(&rev, 0, sizeof rev);
        rev.type = MUI_EVENT_RESIZE;
        rev.resize.w = p->fw;
        rev.resize.h = p->fh;
        rev.resize.scale = p->scale_v;
        mui_plat_push(p, &rev);
        p->seen_w = p->fw;
        p->seen_h = p->fh;
    }
    for (uint32_t i = 0; i < APP_MAX_TOUCHES; i++) {
        const TouchPoint *tp = &app->input.touches[i];
        MuiEvent ev;
        bool was_down = p->prev_down[i];
        bool now_down = tp->down || tp->pressed;
        bool rel_edge = tp->released && !p->prev_released[i];
        if (!was_down && now_down) {
            mui_plat_pointer(p, &ev, MUI_EVENT_POINTER_DOWN, tp);
            mui_plat_push(p, &ev);
            if (rel_edge) { /* down+up landed in the same frame */
                mui_plat_pointer(p, &ev, MUI_EVENT_POINTER_UP, tp);
                mui_plat_push(p, &ev);
                now_down = false;
            }
        } else if (!was_down && rel_edge) {
            mui_plat_pointer(p, &ev, MUI_EVENT_POINTER_DOWN, tp);
            mui_plat_push(p, &ev);
            mui_plat_pointer(p, &ev, MUI_EVENT_POINTER_UP, tp);
            mui_plat_push(p, &ev);
        } else if (was_down && now_down) {
            if (tp->x != p->prev_x[i] || tp->y != p->prev_y[i]) {
                mui_plat_pointer(p, &ev, MUI_EVENT_POINTER_MOVE, tp);
                ev.pointer.delta = (MuiVec2){ tp->x - p->prev_x[i],
                                              tp->y - p->prev_y[i] };
                mui_plat_push(p, &ev);
            }
            if (rel_edge && !tp->down) {
                mui_plat_pointer(p, &ev, MUI_EVENT_POINTER_UP, tp);
                mui_plat_push(p, &ev);
                now_down = false;
            }
        } else if (was_down && !now_down) {
            mui_plat_pointer(p, &ev, MUI_EVENT_POINTER_UP, tp);
            mui_plat_push(p, &ev);
        }
        p->prev_down[i] = now_down;
        p->prev_released[i] = tp->released;
        p->prev_x[i] = tp->x;
        p->prev_y[i] = tp->y;
    }
    uint32_t n = 0;
    while (n < cap && p->q_count > 0u) {
        out[n++] = p->queue[p->q_head];
        p->q_head = (p->q_head + 1u) & 63u;
        p->q_count--;
    }
    return n;
}

static VkSurfaceKHR mui_plat_surface(void *user, VkInstance inst) {
    (void)inst;
    return ((MuiPlat *)user)->app ? ((MuiPlat *)user)->app->surface : VK_NULL_HANDLE;
}
static void mui_plat_drawable(void *user, uint32_t *w, uint32_t *h) {
    MuiPlat *p = (MuiPlat *)user;
    *w = p->fw ? p->fw : (p->app ? p->app->width : 0u);
    *h = p->fh ? p->fh : (p->app ? p->app->height : 0u);
}
static float mui_plat_scale(void *user) { return ((MuiPlat *)user)->scale_v; }
static MuiInsets mui_plat_insets(void *user) {
    MuiPlat *p = (MuiPlat *)user;
    float sc = (p && p->scale_v > 0.0f) ? p->scale_v : 1.0f;
    uint32_t fh = (p && p->fh) ? p->fh : (p && p->app ? p->app->height : 0u);
    float top = fmaxf(28.0f, ((float)fh * 0.042f) / sc);
    return (MuiInsets){ top, 0.0f, 14.0f, 0.0f };
}
static void mui_plat_text_input(void *user, bool visible, MuiRect caret_px) {
    (void)user; (void)visible; (void)caret_px;
}
static bool mui_plat_clip_get(void *user, char *buf, uint32_t cap) {
    (void)user; (void)buf; (void)cap; return false;
}
static bool mui_plat_clip_set(void *user, const char *text) {
    (void)user; (void)text; return false;
}
static double mui_plat_time(void *user) {
    (void)user;
    return (double)mu_time_now() / (double)mu_time_freq();
}
static void mui_plat_shutdown(void *user) { (void)user; }

typedef enum MuiAction {
    ACT_PLAY = 0,
    ACT_HELP_OPEN,
    ACT_TUT_CLOSE,
    ACT_SHOP_OPEN,
    ACT_SHOP_CLOSE,
    ACT_SOUND,
    ACT_WRAP,
    ACT_CTRL,
    ACT_OPACITY,
    ACT_BTN_LIFT,
    ACT_JUMP_HELP,
    ACT_PETALS,
    ACT_SEASON_PREV,
    ACT_SEASON_NEXT,
    ACT_DIFF,
    ACT_RESUME,
    ACT_RESTART,
    ACT_MENU_PAUSE,
    ACT_REPLAY,
    ACT_MENU_OVER,
    ACT_LIFEUP,
    ACT_PREV,
    ACT_NEXT,
    ACT_COS_BASE = 40,   /* + CosSlot */
    ACT_TAB_BASE = 60,   /* + tab */
    ACT_CELL_BASE = 80,  /* + grid cell 0..7 */
    ACT_LAN = 100,       /* menu -> LAN lobby */
} MuiAction;

typedef struct MuiCellPreview {
    MuiImage img;
    float    iw, ih;
} MuiCellPreview;

typedef struct MuiApp {
    MuiCtx    *ui;
    AndroidApp *app;
    GameWorld *world;
    AudioSys  *audio;
    GpuRes    *res;
    MuiPlat    plat;
    unsigned char *atlas_cpu;
    int        atlas_w, atlas_h;
    MuiImage   char_prev[CHAR_COUNT];
    MuiImage   cos_prev[GEN_COS_COUNT];
    MuiImage   spr_prev[SPR_COUNT];
    MuiCellPreview cell_prev[8];
    MuiCellPreview menu_hero_prev;
    MuiCellPreview leg_prev[4];
    MuiCellPreview tut_prev[6];
    MuiCellPreview lifeup_prev;
    int        act_codes[256];
    int        act_n;

    MuiId scr_menu, scr_tut, scr_shop, scr_pause, scr_over;
    MuiId menu_hero_canvas;
    MuiId btn_menu_shop, btn_menu_sound, btn_menu_wrap, btn_menu_ctrl, btn_menu_jump_help, btn_menu_season, btn_menu_diff, lbl_menu_stats;
    MuiId menu_hs_card, menu_hs_labels[5];
    MuiId cos_btns[COS_SLOT_COUNT];
    MuiId lbl_tut_lives, btn_tut;
    MuiId lbl_shop_coins, shop_tab_btns[6];
    MuiId shop_grid_rows[2], shop_cells[2][4];
    MuiId shop_cell_labels[8], shop_cell_canvas[8];
    MuiId shop_upg_box, btn_lifeup, lbl_stat_journey, lbl_stat_birds, lbl_stat_coins;
    MuiId shop_pagerow, lbl_shop_page;
    MuiId lbl_pause_stats, btn_pause_sound, btn_pause_wrap, btn_pause_ctrl, btn_pause_opacity, btn_pause_btn_lift, btn_pause_jump_help, btn_pause_petals, btn_pause_diff;
    MuiId lbl_over_score, lbl_over_stats, lbl_over_note, lbl_over_newbest, lbl_over_net;
    MuiId over_hs_card, over_hs_labels[5];

    char dyn[64][56];
    char shop_key[96];
    MuiTheme theme;
} MuiApp;

static MuiApp g_mui_app;

enum {
    DYN_MENU_SHOP = 0, DYN_MENU_SOUND, DYN_MENU_WRAP, DYN_MENU_CTRL, DYN_MENU_JUMP_HELP, DYN_MENU_SEASON, DYN_MENU_DIFF, DYN_MENU_STATS,
    DYN_TUT_LIVES, DYN_TUT_BTN,
    DYN_SHOP_COINS, DYN_SHOP_PAGE, DYN_LIFEUP,
    DYN_STAT_JOURNEY, DYN_STAT_BIRDS, DYN_STAT_COINS,
    DYN_PAUSE_STATS, DYN_PAUSE_SOUND, DYN_PAUSE_WRAP, DYN_PAUSE_CTRL, DYN_PAUSE_OPACITY, DYN_PAUSE_BTN_LIFT, DYN_PAUSE_JUMP_HELP, DYN_PAUSE_PETALS, DYN_PAUSE_DIFF,
    DYN_OVER_SCORE, DYN_OVER_STATS, DYN_OVER_NOTE, DYN_OVER_NET,
    DYN_MENU_HS0, DYN_MENU_HS1, DYN_MENU_HS2, DYN_MENU_HS3, DYN_MENU_HS4,
    DYN_OVER_HS0, DYN_OVER_HS1, DYN_OVER_HS2, DYN_OVER_HS3, DYN_OVER_HS4,
    DYN_COS0, DYN_COS1, DYN_COS2, DYN_COS3,
    DYN_CELL0, DYN_CELL1, DYN_CELL2, DYN_CELL3,
    DYN_CELL4, DYN_CELL5, DYN_CELL6, DYN_CELL7,
};

static void mui_dyn_set(MuiApp *ma, int slot, MuiId id, const char *text) {
    if (!mui_id_valid(id) || slot < 0 || slot >= 64) return;
    if (strcmp(ma->dyn[slot], text) != 0) {
        snprintf(ma->dyn[slot], sizeof ma->dyn[slot], "%s", text);
        mui_set_text(ma->ui, id, text);
    }
}

static void mui_do_action(MuiApp *ma, int action) {
    GameWorld *w = ma->world;
    AudioSys *au = ma->audio;
    struct android_app *native = ma->app ? ma->app->native : NULL;
    if (!w) return;

    if (action >= ACT_CELL_BASE && action < ACT_CELL_BASE + 8) {
        /* Shop grid purchase / equip (mirrors the legacy pressed_btn 70..77 path). */
        if (!(w->mode == MODE_START && w->shop_open && w->shop_tab < 5u)) return;
        static const int TAB_OFFS[5]   = { 0, 0, 28, 52, 78 };
        static const int TAB_COUNTS[5] = { CHAR_COUNT, 28, 24, 26, 26 };
        int g = action - ACT_CELL_BASE;
        int local_i = (int)w->shop_page * 8 + g;
        if (local_i >= TAB_COUNTS[w->shop_tab]) return;
        if (w->shop_tab == 0u) {
            if ((w->save.char_owned_mask & (1ull << local_i)) == 0ull) {
                uint32_t price = gen_char_price(local_i);
                if (w->save.coins >= price) {
                    w->save.coins -= price;
                    w->save.char_owned_mask |= (1ull << local_i);
                    audio_play(au, SND_GEM, 1.5f);
                } else { audio_play(au, SND_BONK, 1.0f); return; }
            } else { audio_play(au, SND_CLICK, 1.0f); }
            w->save.char_eq = (uint8_t)local_i;
            save_write(native, &w->save);
        } else {
            int cos_idx = TAB_OFFS[w->shop_tab] + local_i;
            CosSlot slot = gen_cos_slot(cos_idx);
            if (!save_cos_owned(&w->save, cos_idx)) {
                uint32_t price = gen_cos_price(cos_idx);
                if (w->save.coins >= price) {
                    w->save.coins -= price;
                    save_cos_grant(&w->save, cos_idx);
                    w->save.gen_equipped[slot] = (uint8_t)(cos_idx + 1);
                    audio_play(au, SND_GEM, 1.5f);
                } else { audio_play(au, SND_BONK, 1.0f); return; }
            } else {
                w->save.gen_equipped[slot] =
                    (w->save.gen_equipped[slot] == (uint8_t)(cos_idx + 1)) ? 0u : (uint8_t)(cos_idx + 1);
                audio_play(au, SND_CLICK, 1.0f);
            }
            save_write(native, &w->save);
        }
        return;
    }
    if (action >= ACT_TAB_BASE && action < ACT_TAB_BASE + 6) {
        if (w->mode == MODE_START && w->shop_open) {
            w->shop_tab = (uint8_t)(action - ACT_TAB_BASE);
            w->shop_page = 0u;
            audio_play(au, SND_CLICK, 1.0f);
        }
        return;
    }
    if (action >= ACT_COS_BASE && action < ACT_COS_BASE + COS_SLOT_COUNT) {
        if (w->mode == MODE_START && !w->tut_open && !w->shop_open) {
            cosmetic_cycle(w, (CosSlot)(action - ACT_COS_BASE), native);
            audio_play(au, SND_CLICK, 1.0f);
        }
        return;
    }

    switch (action) {
    case ACT_PLAY:
        if (w->mode == MODE_START && !w->tut_open && !w->shop_open) {
            audio_play(au, SND_CLICK, 1.0f);
            world_reset(w, true);
        }
        break;
    case ACT_HELP_OPEN:
        if (w->mode == MODE_START && !w->tut_open && !w->shop_open) {
            w->tut_open = true;
            audio_play(au, SND_CLICK, 1.0f);
        }
        break;
    case ACT_TUT_CLOSE:
        if (w->mode == MODE_START && w->tut_open) {
            bool first_run = !save_tutorial_done(&w->save);
            w->tut_open = false;
            audio_play(au, SND_CLICK, 1.0f);
            if (first_run) {
                w->save.flags |= SAVE_FLAG_TUTORIAL_DONE;
                save_write(native, &w->save);
                world_reset(w, true);
            }
        }
        break;
    case ACT_SHOP_OPEN:
        if (w->mode == MODE_START && !w->tut_open && !w->shop_open) {
            w->shop_open = true;
            audio_play(au, SND_CLICK, 1.0f);
        }
        break;
    case ACT_SHOP_CLOSE:
        if (w->mode == MODE_START && w->shop_open) {
            w->shop_open = false;
            audio_play(au, SND_CLICK, 1.0f);
        }
        break;
    case ACT_SOUND:
        w->save.flags ^= SAVE_FLAG_MUTED;
        if (au) atomic_store_explicit(&au->muted, save_muted(&w->save), memory_order_relaxed);
        save_write(native, &w->save);
        audio_play(au, SND_CLICK, 1.0f);
        break;
    case ACT_WRAP:
        w->save.flags ^= SAVE_FLAG_NO_WRAP;
        save_write(native, &w->save);
        audio_play(au, SND_CLICK, 1.0f);
        break;
    case ACT_CTRL:
        w->save.flags ^= SAVE_FLAG_BTN_CTRL;
        save_write(native, &w->save);
        audio_play(au, SND_CLICK, 1.0f);
        break;
    case ACT_OPACITY: {
        uint8_t op = w->save.btn_opacity ? w->save.btn_opacity : 50u;
        op = (op >= 90u) ? 20u : (uint8_t)(op + 15u);
        if (op > 90u) op = 90u;
        w->save.btn_opacity = op;
        save_write(native, &w->save);
        audio_play(au, SND_CLICK, 1.0f);
        break;
    }
    case ACT_BTN_LIFT:
        w->save.btn_lift = (uint8_t)((save_btn_lift(&w->save) + 1u) % 4u);
        save_write(native, &w->save);
        audio_play(au, SND_CLICK, 1.0f);
        break;
    case ACT_JUMP_HELP:
        w->save.flags ^= SAVE_FLAG_JUMP_HELPER;
        save_write(native, &w->save);
        audio_play(au, SND_CLICK, 1.0f);
        break;
    case ACT_PETALS:
        w->save.flags ^= SAVE_FLAG_NO_PETALS;
        save_write(native, &w->save);
        audio_play(au, SND_CLICK, 1.0f);
        break;
    case ACT_SEASON_PREV:
    case ACT_SEASON_NEXT: {
        int s = save_start_season(&w->save);
        s = (s + ((action == ACT_SEASON_NEXT) ? 1 : SEASON_COUNT - 1)) % SEASON_COUNT;
        w->save.start_season = (uint8_t)s;
        w->save.flags |= SAVE_FLAG_HAS_START_SEASON;
        g_start_season = s;
        save_write(native, &w->save);
        audio_play(au, SND_CLICK, 1.0f);
        break;
    }
    case ACT_DIFF: {
        uint8_t d = (uint8_t)((save_difficulty(&w->save) + 1u) % 3u);
        w->save.difficulty = d;
        save_write(native, &w->save);
        audio_play(au, SND_CLICK, 1.0f);
        break;
    }
    case ACT_RESUME:
        if (w->mode == MODE_PAUSED) {
            w->mode = MODE_PLAYING;
            audio_play(au, SND_CLICK, 1.0f);
        }
        break;
    case ACT_RESTART:
        if (w->mode == MODE_PAUSED) {
            audio_play(au, SND_CLICK, 1.0f);
            net_stop(w);
            world_reset(w, true);
        }
        break;
    case ACT_MENU_PAUSE:
        if (w->mode == MODE_PAUSED) {
            save_record_score(native, &w->save, w->score,
                              (int32_t)(w->max_height / 10.0f), &w->is_new_best);
            cosmetic_commit_run(w, native);
            audio_play(au, SND_CLICK, 1.0f);
            net_stop(w);
            world_reset(w, false);
        }
        break;
    case ACT_REPLAY:
        if (w->mode == MODE_GAMEOVER && w->gameover_t > 0.25f) {
            audio_play(au, SND_CLICK, 1.0f);
            net_stop(w);
            world_reset(w, true);
        }
        break;
    case ACT_MENU_OVER:
        if (w->mode == MODE_GAMEOVER && w->gameover_t > 0.25f) {
            audio_play(au, SND_CLICK, 1.0f);
            net_stop(w);
            world_reset(w, false);
        }
        break;
    case ACT_LIFEUP:
        if (w->mode == MODE_START && w->shop_open && w->save.max_lives_up < 3u) {
            uint32_t price = 120u * (1u + (uint32_t)w->save.max_lives_up);
            if (w->save.coins >= price) {
                w->save.coins -= price;
                w->save.max_lives_up++;
                w->lives = world_max_lives(w);
                save_write(native, &w->save);
                audio_play(au, SND_LIFE_UP, 1.2f);
            } else {
                audio_play(au, SND_BONK, 1.0f);
            }
        }
        break;
    case ACT_PREV:
    case ACT_NEXT:
        if (w->mode == MODE_START && w->shop_open && w->shop_tab < 5u) {
            static const int TAB_COUNTS[5] = { CHAR_COUNT, 28, 24, 26, 26 };
            int pages = (TAB_COUNTS[w->shop_tab] + 7) / 8;
            if (action == ACT_PREV)
                w->shop_page = (uint8_t)((w->shop_page + pages - 1) % pages);
            else
                w->shop_page = (uint8_t)((w->shop_page + 1) % pages);
            audio_play(au, SND_CLICK, 1.0f);
        }
        break;
    case ACT_LAN:
        if (w->mode == MODE_START && !w->tut_open && !w->shop_open) {
            w->mode = MODE_NET_LOBBY;
            snprintf(w->net_status, sizeof(w->net_status), "HOST A GAME OR FIND ONE");
            audio_play(au, SND_CLICK, 1.0f);
        }
        break;
    default:
        break;
    }
}

static bool mui_btn_handler(MuiCtx *ui, MuiId id, const MuiEvent *ev, void *user) {
    (void)ui; (void)id;
    if (ev->type != MUI_EVENT_ACTIVATE) return false;
    mui_do_action(&g_mui_app, *(const int *)user);
    return true;
}

static void mui_back_pressed(MuiApp *ma) {
    GameWorld *w = ma->world;
    AudioSys *au = ma->audio;
    struct android_app *native = ma->app ? ma->app->native : NULL;
    if (!w) return;
    (void)native;
    if (w->mode == MODE_START && w->tut_open) { w->tut_open = false; audio_play(au, SND_CLICK, 1.0f); }
    else if (w->mode == MODE_START && w->shop_open) { w->shop_open = false; audio_play(au, SND_CLICK, 1.0f); }
    else if (w->mode == MODE_PLAYING) { w->mode = MODE_PAUSED; audio_play(au, SND_CLICK, 1.0f); }
    else if (w->mode == MODE_PAUSED)  { w->mode = MODE_PLAYING; audio_play(au, SND_CLICK, 1.0f); }
    else if (w->mode == MODE_GAMEOVER){ net_stop(w); world_reset(w, false); audio_play(au, SND_CLICK, 1.0f); }
}

/* ------------------------------------------------------------ mui styles --- */

#define MUI_COL_GOLD   MUI_RGB(252, 199, 76)
#define MUI_COL_DARK   MUI_RGB(38, 28, 56)
#define MUI_COL_PANEL  MUI_RGBA(23, 18, 38, 242)
#define MUI_COL_PANEL2 MUI_RGBA(34, 29, 52, 250)
#define MUI_COL_LINE   MUI_RGB(99, 84, 140)
#define MUI_COL_TEXT   MUI_RGB(250, 247, 242)
#define MUI_COL_DIM    MUI_RGB(199, 194, 230)
#define MUI_COL_SCrim  MUI_RGBA(13, 10, 25, 168)

static void mui_apply_button_style(MuiApp *ma, MuiId id, bool primary, float font_size) {
    MuiStyle st = {0};
    st.bg = primary ? MUI_COL_GOLD : MUI_COL_PANEL2;
    st.fg = primary ? MUI_COL_DARK : MUI_COL_TEXT;
    st.border_color = primary ? MUI_RGBA(168, 104, 24, 255) : MUI_COL_LINE;
    st.border_width = primary ? 1.8f : 1.4f;
    st.radius[0] = st.radius[1] = st.radius[2] = st.radius[3] = 14.0f;
    st.gradient.kind = MUI_GRAD_LINEAR;
    st.gradient.stop_count = 2;
    st.gradient.angle = 90.0f;
    st.gradient.stop_pos[0] = 0.0f;
    st.gradient.stop_pos[1] = 1.0f;
    if (primary) {
        st.gradient.stop_color[0] = MUI_RGB(255, 214, 102);
        st.gradient.stop_color[1] = MUI_RGB(242, 168, 44);
        st.shadow_color = MUI_RGBA(12, 8, 22, 150);
        st.shadow_y = 4.0f;
        st.shadow_blur = 8.0f;
    } else {
        st.gradient.stop_color[0] = MUI_RGB(50, 42, 78);
        st.gradient.stop_color[1] = MUI_RGB(32, 27, 52);
        st.shadow_color = MUI_RGBA(10, 6, 18, 110);
        st.shadow_y = 2.0f;
        st.shadow_blur = 5.0f;
    }
    st.opacity = 1.0f;
    st.type.size = font_size;
    st.type.weight = MUI_WEIGHT_BOLD;
    st.type.align = MUI_TEXT_CENTER;
    mui_style(ma->ui, id, &st);
}

static void mui_apply_shop_cell_style(MuiApp *ma, MuiId id, bool worn, bool owned) {
    MuiStyle st = {0};
    st.bg = worn ? MUI_COL_GOLD : (owned ? MUI_RGBA(44, 78, 86, 255) : MUI_COL_PANEL2);
    st.fg = worn ? MUI_COL_DARK : MUI_COL_TEXT;
    st.border_color = worn ? MUI_RGBA(176, 118, 31, 255)
                           : (owned ? MUI_RGBA(96, 188, 170, 255) : MUI_COL_LINE);
    st.border_width = (worn || owned) ? 1.8f : 1.4f;
    st.radius[0] = st.radius[1] = st.radius[2] = st.radius[3] = 14.0f;
    st.gradient.kind = MUI_GRAD_LINEAR;
    st.gradient.stop_count = 2;
    st.gradient.angle = 90.0f;
    st.gradient.stop_pos[0] = 0.0f;
    st.gradient.stop_pos[1] = 1.0f;
    if (worn) {
        st.gradient.stop_color[0] = MUI_RGB(255, 214, 102);
        st.gradient.stop_color[1] = MUI_RGB(242, 168, 44);
        st.shadow_color = MUI_RGBA(252, 199, 76, 80);
        st.shadow_y = 2.0f;
        st.shadow_blur = 8.0f;
    } else if (owned) {
        st.gradient.stop_color[0] = MUI_RGB(52, 98, 104);
        st.gradient.stop_color[1] = MUI_RGB(34, 68, 76);
    } else {
        st.gradient.stop_color[0] = MUI_RGB(44, 37, 68);
        st.gradient.stop_color[1] = MUI_RGB(30, 25, 48);
    }
    st.opacity = 1.0f;
    st.type.size = 10.0f;
    st.type.weight = MUI_WEIGHT_BOLD;
    st.type.align = MUI_TEXT_CENTER;
    mui_style(ma->ui, id, &st);
}

static MuiId mui_make_button(MuiApp *ma, MuiId parent, const char *text, int action,
                             float w, float h, bool primary, float font_size) {
    MuiId id = mui_button(ma->ui, parent, text);
    mui_set_layout(ma->ui, id, &(MuiLayout){ .w = w, .h = h, .min_w = w, .min_h = h });
    mui_apply_button_style(ma, id, primary, font_size);
    int idx = ma->act_n++;
    if (idx < 256) {
        ma->act_codes[idx] = action;
        mui_set_handler(ma->ui, id, mui_btn_handler, &ma->act_codes[idx]);
    }
    return id;
}

static MuiId mui_make_label(MuiApp *ma, MuiId parent, const char *text,
                            float size, uint16_t weight, MuiColor color) {
    /* Full-width label box so MUI_TEXT_CENTER actually centers the text
     * (a hug-width label box makes centered text indistinguishable from
     * left-aligned). Row-context labels override this back to hug. */
    MuiId id = mui_styled_label(ma->ui, parent, text, size, weight, color, MUI_TEXT_CENTER);
    mui_set_layout(ma->ui, id, &(MuiLayout){ .w = MUI_INF, .h = NAN });
    return id;
}

static MuiId mui_make_card(MuiApp *ma, MuiId parent, float w, float pad, float gap) {
    MuiCardDesc desc = {
        .pad_dp = pad, .gap_dp = gap, .radius_dp = 20.0f, .border_w = 1.5f,
        .bg = MUI_COL_PANEL, .border_color = MUI_COL_LINE,
        .shadow_color = MUI_RGBA(0, 0, 0, 120), .shadow_blur = 12.0f, .shadow_y = 4.0f,
    };
    MuiId id = mui_card_ex(ma->ui, parent, &desc);
    mui_set_layout(ma->ui, id, &(MuiLayout){
        .mode = MUI_FLEX, .dir = MUI_COLUMN, .w = w, .gap = gap,
        .padding = { pad, pad, pad, pad }, .cross_align = MUI_ALIGN_CENTER,
    });
    return id;
}

static MuiId mui_make_screen(MuiApp *ma, bool scrim, float pad_top) {
    MuiId id = mui_box(ma->ui, mui_root(ma->ui), &(MuiLayout){
        .mode = MUI_FLEX, .dir = MUI_COLUMN, .flex_grow = 1.0f, .w = MUI_INF,
        .padding = { pad_top, 16.0f, 16.0f, 16.0f }, .gap = 12.0f,
        .cross_align = MUI_ALIGN_CENTER, .main_align = MUI_ALIGN_START,
    });
    if (scrim) {
        MuiStyle st = {0};
        st.bg = MUI_COL_SCrim;
        st.opacity = 1.0f;
        mui_style(ma->ui, id, &st);
    }
    mui_set_visible(ma->ui, id, false);
    return id;
}

static MuiId mui_make_row(MuiApp *ma, MuiId parent, float gap, uint8_t main_align) {
    return mui_box(ma->ui, parent, &(MuiLayout){
        .mode = MUI_FLEX, .dir = MUI_ROW, .gap = gap,
        .cross_align = MUI_ALIGN_CENTER, .main_align = main_align,
    });
}

/* -------------------------------------------------------- mui screen build --- */

/* ------------------------------------------- shop sprite previews --- */

/* Crop one atlas sprite into a cached mui image (created on first use). */
static MuiImage mui_crop_atlas_rect(MuiApp *ma, MuiImage *slot, uint16_t spr,
                                    float *out_w, float *out_h) {
    if (out_w) *out_w = 0.0f;
    if (out_h) *out_h = 0.0f;
    if (!ma->res || !ma->atlas_cpu || !ma->atlas_w || !slot) return MUI_IMAGE_NIL;
    const mu_sprite_rect *sr = mu_atlas_rect(&ma->res->assets.atlas, spr);
    if (!sr) return MUI_IMAGE_NIL;
    if (out_w) *out_w = sr->w;
    if (out_h) *out_h = sr->h;
    if (mui_id_valid(*slot)) return *slot;

    int x0 = (int)(sr->u0 * (float)ma->atlas_w);
    int y0 = (int)(sr->v0 * (float)ma->atlas_h);
    int rw = (int)((sr->u1 - sr->u0) * (float)ma->atlas_w + 0.5f);
    int rh = (int)((sr->v1 - sr->v0) * (float)ma->atlas_h + 0.5f);
    if (rw < 1 || rh < 1 || x0 < 0 || y0 < 0 ||
        x0 + rw > ma->atlas_w || y0 + rh > ma->atlas_h)
        return MUI_IMAGE_NIL;
    unsigned char *crop = (unsigned char *)malloc((size_t)rw * (size_t)rh * 4u);
    if (!crop) return MUI_IMAGE_NIL;
    for (int y = 0; y < rh; y++) {
        memcpy(crop + (size_t)y * (size_t)rw * 4u,
               ma->atlas_cpu + ((size_t)(y0 + y) * (size_t)ma->atlas_w + (size_t)x0) * 4u,
               (size_t)rw * 4u);
    }
    *slot = mui_image_from_bytes(ma->ui, (uint32_t)rw, (uint32_t)rh, crop, "preview");
    free(crop);
    return *slot;
}

static MuiImage mui_preview_for(MuiApp *ma, bool is_char, int idx,
                                float *out_w, float *out_h) {
    if (!ma->res) return MUI_IMAGE_NIL;
    if (is_char) {
        if (idx < 0 || idx >= CHAR_COUNT) return MUI_IMAGE_NIL;
        return mui_crop_atlas_rect(ma, &ma->char_prev[idx],
                                   ma->res->assets.char_spr[idx], out_w, out_h);
    }
    if (idx < 0 || idx >= GEN_COS_COUNT) return MUI_IMAGE_NIL;
    return mui_crop_atlas_rect(ma, &ma->cos_prev[idx],
                               ma->res->assets.cos_spr[idx], out_w, out_h);
}

static void mui_set_sprite_preview(MuiApp *ma, MuiCellPreview *cell, SpriteId sid) {
    if (!ma->res || sid >= SPR_COUNT) return;
    float pw = 0.0f, ph = 0.0f;
    uint16_t spr = ma->res->assets.spr[sid];
    MuiImage img = mui_crop_atlas_rect(ma, &ma->spr_prev[sid], spr, &pw, &ph);
    cell->img = img;
    cell->iw = pw;
    cell->ih = ph;
}

static void mui_cell_preview_paint(MuiCtx *ui, MuiId id, const MuiBox *box,
                                   const MuiStyle *style, void *user,
                                   MuiPaint *paint) {
    (void)ui; (void)id; (void)style;
    MuiCellPreview *cell = (MuiCellPreview *)user;
    if (!cell || !mui_id_valid(cell->img) || cell->iw <= 0.0f || cell->ih <= 0.0f)
        return;
    float s = box->w / cell->iw;
    float sh = box->h / cell->ih;
    if (sh < s) s = sh;
    if (s <= 0.0f) return;
    float w = cell->iw * s, h = cell->ih * s;
    MuiRect r = { box->x + (box->w - w) * 0.5f, box->y + (box->h - h) * 0.5f, w, h };
    mui_paint_image(paint, r, cell->img, MUI_RGBA(255, 255, 255, 255));
}

static void mui_build_screens(MuiApp *ma) {
    MuiCtx *ui = ma->ui;
    (void)ui;

    /* ---- main menu ---- */
    ma->scr_menu = mui_make_screen(ma, false, 8.0f);
    mui_set_layout(ui, ma->scr_menu, &(MuiLayout){
        .mode = MUI_FLEX, .dir = MUI_COLUMN, .flex_grow = 1.0f, .w = MUI_INF,
        .padding = { 8.0f, 12.0f, 12.0f, 12.0f }, .gap = 10.0f,
        .cross_align = MUI_ALIGN_CENTER, .main_align = MUI_ALIGN_START,
    });
    {
        MuiId top = mui_make_row(ma, ma->scr_menu, 5.0f, MUI_ALIGN_START);
        mui_set_layout(ui, top, &(MuiLayout){
            .mode = MUI_FLEX, .dir = MUI_ROW, .w = MUI_INF, .gap = 5.0f,
            .cross_align = MUI_ALIGN_CENTER, .main_align = MUI_ALIGN_START,
        });
        mui_make_button(ma, top, "?", ACT_HELP_OPEN, 38.0f, 38.0f, false, 17.0f);
        ma->btn_menu_shop = mui_make_button(ma, top, "SHOP", ACT_SHOP_OPEN, 84.0f, 38.0f, false, 11.0f);
        MuiId spacer = mui_box(ui, top, &(MuiLayout){ .flex_grow = 1.0f, .h = 1.0f });
        (void)spacer;
        ma->btn_menu_ctrl = mui_make_button(ma, top, "DRAG", ACT_CTRL, 56.0f, 38.0f, false, 11.0f);
        ma->btn_menu_wrap = mui_make_button(ma, top, "WRAP: ON", ACT_WRAP, 68.0f, 38.0f, false, 10.0f);
        ma->btn_menu_sound = mui_make_button(ma, top, "SOUND", ACT_SOUND, 54.0f, 38.0f, false, 10.0f);
    }
    /* mui flex centers a whole line by its widest child, so fixed-width
     * blocks under the full-width top row would hug the left edge. Wrap
     * them in full-width centered rows instead. Vertical spacers balance
     * the empty space below the content. */
    mui_box(ui, ma->scr_menu, &(MuiLayout){ .flex_grow = 1.0f, .w = 1.0f, .h = 1.0f });
    mui_make_label(ma, ma->scr_menu, "BOUNCE UP", 42.0f, MUI_WEIGHT_BOLD, MUI_COL_GOLD);
    {
        MuiId srow = mui_make_row(ma, ma->scr_menu, 0.0f, MUI_ALIGN_CENTER);
        mui_set_layout(ui, srow, &(MuiLayout){
            .mode = MUI_FLEX, .dir = MUI_ROW, .w = MUI_INF,
            .cross_align = MUI_ALIGN_CENTER, .main_align = MUI_ALIGN_CENTER,
        });
        MuiId sub = mui_styled_label(ui, srow, "Climb the sky, free friends & dodge the chaser.",
                                     12.5f, MUI_WEIGHT_MEDIUM, MUI_COL_TEXT, MUI_TEXT_CENTER);
        MuiStyle sst = {0};
        sst.bg = MUI_RGBA(23, 18, 38, 185);
        sst.fg = MUI_COL_TEXT;
        sst.radius[0] = sst.radius[1] = sst.radius[2] = sst.radius[3] = 10.0f;
        sst.padding[0] = 4.0f; sst.padding[2] = 4.0f;
        sst.padding[1] = 12.0f; sst.padding[3] = 12.0f;
        sst.opacity = 1.0f;
        sst.type.size = 12.5f; sst.type.weight = MUI_WEIGHT_MEDIUM; sst.type.align = MUI_TEXT_CENTER;
        mui_style(ui, sub, &sst);
    }
    {
        MuiId row = mui_make_row(ma, ma->scr_menu, 0.0f, MUI_ALIGN_CENTER);
        mui_set_layout(ui, row, &(MuiLayout){
            .mode = MUI_FLEX, .dir = MUI_ROW, .w = MUI_INF,
            .cross_align = MUI_ALIGN_CENTER, .main_align = MUI_ALIGN_CENTER,
        });
        mui_make_button(ma, row, "PLAY", ACT_PLAY, 232.0f, 56.0f, true, 22.0f);
    }
    {
        MuiId row = mui_make_row(ma, ma->scr_menu, 0.0f, MUI_ALIGN_CENTER);
        mui_set_layout(ui, row, &(MuiLayout){
            .mode = MUI_FLEX, .dir = MUI_ROW, .w = MUI_INF,
            .cross_align = MUI_ALIGN_CENTER, .main_align = MUI_ALIGN_CENTER,
        });
        mui_set_layout(ui, row, &(MuiLayout){
            .mode = MUI_FLEX, .dir = MUI_ROW, .w = MUI_INF, .gap = 5.0f,
            .cross_align = MUI_ALIGN_CENTER, .main_align = MUI_ALIGN_CENTER,
        });
        ma->btn_menu_jump_help = mui_make_button(ma, row, "JUMP: OFF", ACT_JUMP_HELP,
                                                 108.0f, 34.0f, false, 10.5f);
        mui_make_button(ma, row, "<", ACT_SEASON_PREV, 30.0f, 34.0f, false, 16.0f);
        ma->btn_menu_season = mui_make_button(ma, row, "START: SPRING", ACT_SEASON_NEXT,
                                              182.0f, 34.0f, false, 10.5f);
        mui_make_button(ma, row, ">", ACT_SEASON_NEXT, 30.0f, 34.0f, false, 16.0f);
    }
    {
        MuiId row = mui_make_row(ma, ma->scr_menu, 0.0f, MUI_ALIGN_CENTER);
        mui_set_layout(ui, row, &(MuiLayout){
            .mode = MUI_FLEX, .dir = MUI_ROW, .w = MUI_INF, .gap = 8.0f,
            .cross_align = MUI_ALIGN_CENTER, .main_align = MUI_ALIGN_CENTER,
        });
        ma->btn_menu_diff = mui_make_button(ma, row, "DIFF: NORMAL", ACT_DIFF, 148.0f, 38.0f, false, 12.5f);
        mui_make_button(ma, row, "LAN RACE", ACT_LAN, 148.0f, 38.0f, false, 13.5f);
    }
    {
        MuiId row = mui_make_row(ma, ma->scr_menu, 0.0f, MUI_ALIGN_CENTER);
        mui_set_layout(ui, row, &(MuiLayout){
            .mode = MUI_FLEX, .dir = MUI_ROW, .w = MUI_INF,
            .cross_align = MUI_ALIGN_CENTER, .main_align = MUI_ALIGN_CENTER,
        });
        MuiId leg = mui_make_card(ma, row, 328.0f, 10.0f, 4.0f);
        static const SpriteId leg_sids[4] = { SPR_SOLID_A, SPR_SPRING, SPR_MOVING, SPR_CRUMBLE };
        static const char *const leg_names[4] = { "Solid", "Spring", "Moving", "Fragile" };
        MuiId lrow = mui_make_row(ma, leg, 6.0f, MUI_ALIGN_CENTER);
        mui_set_layout(ui, lrow, &(MuiLayout){
            .mode = MUI_FLEX, .dir = MUI_ROW, .w = MUI_INF, .gap = 6.0f,
            .cross_align = MUI_ALIGN_CENTER, .main_align = MUI_ALIGN_CENTER,
        });
        for (int k = 0; k < 4; k++) {
            mui_set_sprite_preview(ma, &ma->leg_prev[k], leg_sids[k]);
            MuiId item = mui_box(ui, lrow, &(MuiLayout){
                .mode = MUI_FLEX, .dir = MUI_COLUMN, .w = 70.0f, .gap = 2.0f,
                .cross_align = MUI_ALIGN_CENTER,
            });
            MuiId cv = mui_canvas(ui, item, mui_cell_preview_paint, &ma->leg_prev[k]);
            mui_set_layout(ui, cv, &(MuiLayout){ .w = 46.0f, .h = 20.0f });
            mui_make_label(ma, item, leg_names[k], 11.0f, MUI_WEIGHT_MEDIUM, MUI_COL_DIM);
        }
    }
    {
        MuiId row = mui_make_row(ma, ma->scr_menu, 6.0f, MUI_ALIGN_CENTER);
        mui_set_layout(ui, row, &(MuiLayout){
            .mode = MUI_FLEX, .dir = MUI_ROW, .w = MUI_INF, .gap = 6.0f,
            .cross_align = MUI_ALIGN_CENTER, .main_align = MUI_ALIGN_CENTER,
        });
        for (int s = 0; s < (int)COS_SLOT_COUNT; s++)
            ma->cos_btns[s] = mui_make_button(ma, row, COS_SLOT_LABELS[s],
                                              ACT_COS_BASE + s, 78.0f, 42.0f, false, 10.0f);
    }
    {
        MuiId row = mui_make_row(ma, ma->scr_menu, 0.0f, MUI_ALIGN_CENTER);
        mui_set_layout(ui, row, &(MuiLayout){
            .mode = MUI_FLEX, .dir = MUI_ROW, .w = MUI_INF,
            .cross_align = MUI_ALIGN_CENTER, .main_align = MUI_ALIGN_CENTER,
        });
        ma->menu_hs_card = mui_make_card(ma, row, 280.0f, 10.0f, 6.0f);
        mui_make_label(ma, ma->menu_hs_card, "HIGH SCORES", 12.0f, MUI_WEIGHT_BOLD, MUI_COL_DIM);
        for (int i = 0; i < 5; i++)
            ma->menu_hs_labels[i] = mui_make_label(ma, ma->menu_hs_card, "", 14.0f,
                                                   MUI_WEIGHT_MEDIUM, MUI_COL_TEXT);
    }
    ma->lbl_menu_stats = mui_make_label(ma, ma->scr_menu, "", 13.0f,
                                        MUI_WEIGHT_BOLD, MUI_COL_GOLD);
    mui_box(ui, ma->scr_menu, &(MuiLayout){ .flex_grow = 1.0f, .w = 1.0f, .h = 1.0f });

    /* ---- tutorial ---- */
    ma->scr_tut = mui_make_screen(ma, true, 0.0f);
    {
        /* center the card vertically with a growing spacer on top */
        mui_box(ui, ma->scr_tut, &(MuiLayout){ .flex_grow = 1.0f, .w = 1.0f });
        MuiId card = mui_make_card(ma, ma->scr_tut, 326.0f, 16.0f, 9.0f);
        mui_make_label(ma, card, "HOW TO PLAY", 22.0f, MUI_WEIGHT_BOLD, MUI_COL_GOLD);
        static const SpriteId tut_sids[6] = {
            SPR_SPROUT, SPR_SPRING, SPR_BIRD_CAGE, SPR_CHILI, SPR_ENEMY_CHASER, SPR_PSHIELD
        };
        static const char *const lines[6] = {
            "Drag or tap buttons to steer Mochi",
            "Springs launch high - Fragile breaks fast!",
            "Free caged animals & pals for +15 coins",
            "Chili = ANGRY 2x  -  Shield saves you",
            "5000m+: Outclimb the Sky Chaser enemy!",
            "Don't stall or miss tiles when chased",
        };
        for (int k = 0; k < 6; k++) {
            mui_set_sprite_preview(ma, &ma->tut_prev[k], tut_sids[k]);
            MuiId trow = mui_make_row(ma, card, 10.0f, MUI_ALIGN_START);
            mui_set_layout(ui, trow, &(MuiLayout){
                .mode = MUI_FLEX, .dir = MUI_ROW, .w = MUI_INF, .gap = 10.0f,
                .cross_align = MUI_ALIGN_CENTER, .main_align = MUI_ALIGN_START,
            });
            MuiId cv = mui_canvas(ui, trow, mui_cell_preview_paint, &ma->tut_prev[k]);
            mui_set_layout(ui, cv, &(MuiLayout){ .w = 24.0f, .h = 24.0f });
            MuiId lbl = mui_styled_label(ui, trow, lines[k], 12.5f, MUI_WEIGHT_NORMAL,
                                         MUI_COL_TEXT, MUI_TEXT_LEFT);
            mui_set_layout(ui, lbl, &(MuiLayout){ .flex_grow = 1.0f, .h = NAN });
        }
        ma->lbl_tut_lives = mui_make_label(ma, card, "", 12.0f, MUI_WEIGHT_NORMAL, MUI_COL_DIM);
        ma->btn_tut = mui_make_button(ma, card, "PLAY!", ACT_TUT_CLOSE, 210.0f, 48.0f, true, 19.0f);
        mui_box(ui, ma->scr_tut, &(MuiLayout){ .flex_grow = 1.0f, .w = 1.0f });
    }

    /* ---- shop ---- */
    ma->scr_shop = mui_make_screen(ma, true, 0.0f);
    {
        mui_box(ui, ma->scr_shop, &(MuiLayout){ .flex_grow = 1.0f, .w = 1.0f });
        MuiId card = mui_make_card(ma, ma->scr_shop, 348.0f, 14.0f, 8.0f);
        mui_make_label(ma, card, "SHOP", 20.0f, MUI_WEIGHT_BOLD, MUI_COL_GOLD);
        ma->lbl_shop_coins = mui_make_label(ma, card, "", 14.0f, MUI_WEIGHT_BOLD, MUI_COL_GOLD);
        static const char *const tab_names[6] = { "CHARS", "HEAD", "FACE", "NECK", "BACK", "UPGR" };
        MuiId tabs = mui_make_row(ma, card, 4.0f, MUI_ALIGN_CENTER);
        for (int t = 0; t < 6; t++)
            ma->shop_tab_btns[t] = mui_make_button(ma, tabs, tab_names[t],
                                                   ACT_TAB_BASE + t, 50.0f, 30.0f, false, 9.0f);
        for (int r = 0; r < 2; r++) {
            ma->shop_grid_rows[r] = mui_make_row(ma, card, 6.0f, MUI_ALIGN_CENTER);
            for (int c = 0; c < 4; c++) {
                int g = r * 4 + c;
                MuiId cell = mui_box(ui, ma->shop_grid_rows[r], &(MuiLayout){
                    .mode = MUI_FLEX, .dir = MUI_COLUMN, .w = 74.0f, .h = 74.0f,
                    .padding = { 4.0f, 4.0f, 4.0f, 4.0f }, .gap = 2.0f,
                    .cross_align = MUI_ALIGN_CENTER,
                });
                mui_apply_button_style(ma, cell, false, 10.0f);
                mui_set_flags(ui, cell, MUI_FLAG_HIT, 0);
                int aidx = ma->act_n++;
                if (aidx < 256) {
                    ma->act_codes[aidx] = ACT_CELL_BASE + g;
                    mui_set_handler(ui, cell, mui_btn_handler, &ma->act_codes[aidx]);
                }
                MuiId cv = mui_canvas(ui, cell, mui_cell_preview_paint, &ma->cell_prev[g]);
                mui_set_layout(ui, cv, &(MuiLayout){ .w = MUI_INF, .h = 32.0f });
                ma->shop_cell_canvas[g] = cv;
                ma->shop_cell_labels[g] = mui_make_label(ma, cell, "", 10.0f,
                                                         MUI_WEIGHT_MEDIUM, MUI_COL_TEXT);
                ma->shop_cells[r][c] = cell;
            }
        }
        ma->shop_upg_box = mui_box(ui, card, &(MuiLayout){
            .mode = MUI_FLEX, .dir = MUI_COLUMN, .w = MUI_INF, .gap = 8.0f,
            .cross_align = MUI_ALIGN_CENTER,
        });
        {
            mui_set_sprite_preview(ma, &ma->lifeup_prev, SPR_HEART);
            MuiId urow = mui_make_row(ma, ma->shop_upg_box, 8.0f, MUI_ALIGN_CENTER);
            MuiId hcv = mui_canvas(ui, urow, mui_cell_preview_paint, &ma->lifeup_prev);
            mui_set_layout(ui, hcv, &(MuiLayout){ .w = 26.0f, .h = 26.0f });
            ma->btn_lifeup = mui_make_button(ma, urow, "", ACT_LIFEUP,
                                             272.0f, 48.0f, false, 13.0f);
        }
        ma->lbl_stat_journey = mui_make_label(ma, ma->shop_upg_box, "", 14.0f,
                                              MUI_WEIGHT_BOLD, MUI_COL_TEXT);
        ma->lbl_stat_birds = mui_make_label(ma, ma->shop_upg_box, "", 14.0f,
                                            MUI_WEIGHT_BOLD, MUI_COL_TEXT);
        ma->lbl_stat_coins = mui_make_label(ma, ma->shop_upg_box, "", 13.0f,
                                            MUI_WEIGHT_MEDIUM, MUI_COL_GOLD);
        ma->shop_pagerow = mui_make_row(ma, card, 8.0f, MUI_ALIGN_CENTER);
        mui_make_button(ma, ma->shop_pagerow, "< PREV", ACT_PREV, 78.0f, 34.0f, false, 11.0f);
        ma->lbl_shop_page = mui_make_label(ma, ma->shop_pagerow, "", 13.0f,
                                           MUI_WEIGHT_BOLD, MUI_COL_TEXT);
        /* row-context label: hug width again (full-width would starve NEXT) */
        mui_set_layout(ui, ma->lbl_shop_page, &(MuiLayout){ .w = NAN, .h = NAN });
        mui_make_button(ma, ma->shop_pagerow, "NEXT >", ACT_NEXT, 78.0f, 34.0f, false, 11.0f);
        mui_make_button(ma, card, "CLOSE", ACT_SHOP_CLOSE, 210.0f, 44.0f, true, 17.0f);
        mui_box(ui, ma->scr_shop, &(MuiLayout){ .flex_grow = 1.0f, .w = 1.0f });
    }

    /* ---- pause ---- */
    ma->scr_pause = mui_make_screen(ma, true, 0.0f);
    {
        mui_box(ui, ma->scr_pause, &(MuiLayout){ .flex_grow = 1.0f, .w = 1.0f });
        MuiId card = mui_make_card(ma, ma->scr_pause, 296.0f, 16.0f, 10.0f);
        mui_make_label(ma, card, "PAUSED", 26.0f, MUI_WEIGHT_BOLD, MUI_COL_TEXT);
        ma->lbl_pause_stats = mui_make_label(ma, card, "", 12.0f, MUI_WEIGHT_MEDIUM, MUI_COL_GOLD);
        mui_make_button(ma, card, "RESUME", ACT_RESUME, 248.0f, 48.0f, true, 19.0f);
        mui_make_button(ma, card, "RESTART", ACT_RESTART, 248.0f, 46.0f, false, 17.0f);
        ma->btn_pause_sound = mui_make_button(ma, card, "", ACT_SOUND, 248.0f, 46.0f, false, 16.0f);
        ma->btn_pause_wrap = mui_make_button(ma, card, "", ACT_WRAP, 248.0f, 46.0f, false, 16.0f);
        ma->btn_pause_ctrl = mui_make_button(ma, card, "", ACT_CTRL, 248.0f, 46.0f, false, 15.0f);
        {
            MuiId btn_row = mui_make_row(ma, card, 8.0f, MUI_ALIGN_CENTER);
            ma->btn_pause_opacity = mui_make_button(ma, btn_row, "", ACT_OPACITY, 120.0f, 46.0f, false, 13.5f);
            ma->btn_pause_btn_lift = mui_make_button(ma, btn_row, "", ACT_BTN_LIFT, 120.0f, 46.0f, false, 13.5f);
        }
        ma->btn_pause_jump_help = mui_make_button(ma, card, "", ACT_JUMP_HELP, 248.0f, 46.0f, false, 15.0f);
        ma->btn_pause_diff = mui_make_button(ma, card, "", ACT_DIFF, 248.0f, 46.0f, false, 15.0f);
        ma->btn_pause_petals = mui_make_button(ma, card, "", ACT_PETALS, 248.0f, 44.0f, false, 15.0f);
        mui_make_button(ma, card, "MENU", ACT_MENU_PAUSE, 248.0f, 46.0f, false, 17.0f);
        mui_box(ui, ma->scr_pause, &(MuiLayout){ .flex_grow = 1.0f, .w = 1.0f });
    }

    /* ---- game over ---- */
    ma->scr_over = mui_make_screen(ma, true, 0.0f);
    {
        mui_box(ui, ma->scr_over, &(MuiLayout){ .flex_grow = 1.0f, .w = 1.0f });
        MuiId card = mui_make_card(ma, ma->scr_over, 332.0f, 16.0f, 10.0f);
        mui_make_label(ma, card, "GAME OVER", 28.0f, MUI_WEIGHT_BOLD, MUI_COL_TEXT);
        ma->lbl_over_newbest = mui_make_label(ma, card, "NEW HIGH SCORE", 13.0f,
                                              MUI_WEIGHT_BOLD, MUI_COL_DARK);
        {
            MuiStyle bst = {0};
            bst.bg = MUI_COL_GOLD;
            bst.fg = MUI_COL_DARK;
            bst.radius[0] = bst.radius[1] = bst.radius[2] = bst.radius[3] = 12.0f;
            bst.padding[0] = 4.0f; bst.padding[2] = 4.0f;
            bst.padding[1] = 12.0f; bst.padding[3] = 12.0f;
            bst.opacity = 1.0f;
            bst.type.size = 13.0f; bst.type.weight = MUI_WEIGHT_BOLD; bst.type.align = MUI_TEXT_CENTER;
            mui_style(ui, ma->lbl_over_newbest, &bst);
        }
        ma->lbl_over_score = mui_make_label(ma, card, "0", 44.0f, MUI_WEIGHT_BOLD, MUI_COL_TEXT);
        ma->lbl_over_stats = mui_make_label(ma, card, "", 12.0f, MUI_WEIGHT_MEDIUM, MUI_COL_DIM);
        ma->lbl_over_note = mui_make_label(ma, card, "", 12.5f, MUI_WEIGHT_BOLD, MUI_COL_GOLD);
        ma->lbl_over_net = mui_make_label(ma, card, "", 14.0f, MUI_WEIGHT_BOLD, MUI_COL_GOLD);
        MuiId row = mui_make_row(ma, card, 10.0f, MUI_ALIGN_CENTER);
        mui_make_button(ma, row, "PLAY AGAIN", ACT_REPLAY, 142.0f, 50.0f, true, 16.0f);
        mui_make_button(ma, row, "MENU", ACT_MENU_OVER, 142.0f, 50.0f, false, 18.0f);
        ma->over_hs_card = mui_make_card(ma, card, 286.0f, 10.0f, 6.0f);
        mui_make_label(ma, ma->over_hs_card, "TOP SCORES", 12.0f, MUI_WEIGHT_BOLD, MUI_COL_DIM);
        for (int i = 0; i < 5; i++)
            ma->over_hs_labels[i] = mui_make_label(ma, ma->over_hs_card, "", 14.0f,
                                                   MUI_WEIGHT_MEDIUM, MUI_COL_TEXT);
        mui_box(ui, ma->scr_over, &(MuiLayout){ .flex_grow = 1.0f, .w = 1.0f });
    }

    mui_set_visible(ui, ma->menu_hs_card, false);
    mui_set_visible(ui, ma->over_hs_card, false);
    mui_set_visible(ui, ma->lbl_over_newbest, false);
    mui_set_visible(ui, ma->lbl_over_note, false);
    mui_set_visible(ui, ma->lbl_over_net, false);
}

/* --------------------------------------------------------- mui dynamic sync --- */

static void mui_sync_dynamic(MuiApp *ma) {
    GameWorld *w = ma->world;
    MuiCtx *ui = ma->ui;
    if (!w || !ui) return;
    char buf[96];
    char bn[48];

    bool is_menu = (w->mode == MODE_START && !w->tut_open && !w->shop_open);
    bool is_tut  = (w->mode == MODE_START && w->tut_open);
    bool is_shop = (w->mode == MODE_START && w->shop_open);
    mui_set_visible(ui, ma->scr_menu, is_menu);
    mui_set_visible(ui, ma->scr_tut, is_tut);
    mui_set_visible(ui, ma->scr_shop, is_shop);
    mui_set_visible(ui, ma->scr_pause, w->mode == MODE_PAUSED);
    mui_set_visible(ui, ma->scr_over, w->mode == MODE_GAMEOVER);

    /* menu dynamic bits */
    snprintf(buf, sizeof buf, "SHOP (%u)", w->save.coins);
    mui_dyn_set(ma, DYN_MENU_SHOP, ma->btn_menu_shop, buf);
    mui_dyn_set(ma, DYN_MENU_SOUND, ma->btn_menu_sound, save_muted(&w->save) ? "SND OFF" : "SND ON");
    mui_dyn_set(ma, DYN_MENU_WRAP, ma->btn_menu_wrap, save_wrap(&w->save) ? "WRAP: ON" : "WRAP: OFF");
    mui_dyn_set(ma, DYN_MENU_CTRL, ma->btn_menu_ctrl, save_btn_ctrl(&w->save) ? "BTNS" : "DRAG");
    mui_dyn_set(ma, DYN_MENU_JUMP_HELP, ma->btn_menu_jump_help, save_jump_helper(&w->save) ? "JUMP: ON" : "JUMP: OFF");
    snprintf(buf, sizeof buf, "START: %s", THEME_NAMES[save_start_season(&w->save)]);
    mui_dyn_set(ma, DYN_MENU_SEASON, ma->btn_menu_season, buf);
    snprintf(buf, sizeof buf, "DIFF: %s", diff_name(save_difficulty(&w->save)));
    mui_dyn_set(ma, DYN_MENU_DIFF, ma->btn_menu_diff, buf);
    mu_bignum_to_short(&w->save.totals.score, bn, sizeof bn);
    char pals_bn[48];
    mu_bignum_to_short(&w->save.totals.birds, pals_bn, sizeof pals_bn);
    snprintf(buf, sizeof buf, "JOURNEY %s  -  PALS FREED %s", bn, pals_bn);
    mui_dyn_set(ma, DYN_MENU_STATS, ma->lbl_menu_stats, buf);
    mui_set_visible(ui, ma->menu_hs_card, w->save.count > 0u);
    for (int i = 0; i < 5; i++) {
        if ((uint32_t)i < w->save.count) {
            snprintf(buf, sizeof buf, "%d. %d  %dm", i + 1,
                     w->save.scores[i].score, w->save.scores[i].alt_m);
            mui_dyn_set(ma, DYN_MENU_HS0 + i, ma->menu_hs_labels[i], buf);
            mui_set_visible(ui, ma->menu_hs_labels[i], true);
        } else {
            mui_set_visible(ui, ma->menu_hs_labels[i], false);
        }
    }
    for (int s = 0; s < (int)COS_SLOT_COUNT; s++) {
        uint32_t have = cosmetic_unlocked_count(&w->save, (CosSlot)s);
        uint32_t pos  = cosmetic_equipped_pos(&w->save, (CosSlot)s);
        snprintf(buf, sizeof buf, "%s %u/%u", COS_SLOT_LABELS[s], pos, have);
        mui_dyn_set(ma, DYN_COS0 + s, ma->cos_btns[s], buf);
    }

    /* tutorial */
    snprintf(buf, sizeof buf, "%d lives - climb high!",
             3 + (int)w->save.max_lives_up);
    mui_dyn_set(ma, DYN_TUT_LIVES, ma->lbl_tut_lives, buf);
    mui_dyn_set(ma, DYN_TUT_BTN, ma->btn_tut, save_tutorial_done(&w->save) ? "GOT IT!" : "PLAY!");

    /* shop */
    snprintf(buf, sizeof buf, "COINS: %u", w->save.coins);
    mui_dyn_set(ma, DYN_SHOP_COINS, ma->lbl_shop_coins, buf);
    bool is_upg = (w->shop_tab == 5u);
    mui_set_visible(ui, ma->shop_upg_box, is_upg);
    mui_set_visible(ui, ma->shop_pagerow, !is_upg);
    for (int r = 0; r < 2; r++) mui_set_visible(ui, ma->shop_grid_rows[r], !is_upg);
    if (is_upg) {
        if (w->save.max_lives_up < 3u) {
            uint32_t price = 120u * (1u + (uint32_t)w->save.max_lives_up);
            snprintf(buf, sizeof buf, "MAX HEARTS %d->%d (%u)", 3 + w->save.max_lives_up,
                     4 + w->save.max_lives_up, price);
        } else {
            snprintf(buf, sizeof buf, "MAX HEARTS: 6 (MAXED)");
        }
        mui_dyn_set(ma, DYN_LIFEUP, ma->btn_lifeup, buf);
        mu_bignum_to_short(&w->save.totals.score, bn, sizeof bn);
        snprintf(buf, sizeof buf, "JOURNEY SCORE: %s", bn);
        mui_dyn_set(ma, DYN_STAT_JOURNEY, ma->lbl_stat_journey, buf);
        mu_bignum_to_short(&w->save.totals.birds, bn, sizeof bn);
        snprintf(buf, sizeof buf, "FRIENDS FREED: %s", bn);
        mui_dyn_set(ma, DYN_STAT_BIRDS, ma->lbl_stat_birds, buf);
        mu_bignum_to_short(&w->save.totals.coins, bn, sizeof bn);
        snprintf(buf, sizeof buf, "LIFETIME COINS: %s", bn);
        mui_dyn_set(ma, DYN_STAT_COINS, ma->lbl_stat_coins, buf);
    } else {
        static const int TAB_OFFS[5]   = { 0, 0, 28, 52, 78 };
        static const int TAB_COUNTS[5] = { CHAR_COUNT, 28, 24, 26, 26 };
        int pages = (TAB_COUNTS[w->shop_tab] + 7) / 8;
        snprintf(buf, sizeof buf, "%d / %d", (int)w->shop_page + 1, pages);
        mui_dyn_set(ma, DYN_SHOP_PAGE, ma->lbl_shop_page, buf);
        for (int g = 0; g < 8; g++) {
            int local_i = (int)w->shop_page * 8 + g;
            MuiId cell = ma->shop_cells[g / 4][g % 4];
            bool vis = local_i < TAB_COUNTS[w->shop_tab];
            mui_set_visible(ui, cell, vis);
            if (!vis) continue;
            char name[48];
            const char *nm;
            bool owned, worn;
            if (w->shop_tab == 0u) {
                snprintf(name, sizeof name, "%s", GEN_CHAR_NAMES[local_i]);
                owned = (w->save.char_owned_mask & (1ull << local_i)) != 0ull;
                worn  = (w->save.char_eq == (uint8_t)local_i);
                nm = name;
                if (worn) snprintf(buf, sizeof buf, "%s\nWORN", nm);
                else if (owned) snprintf(buf, sizeof buf, "%s\nOWNED", nm);
                else snprintf(buf, sizeof buf, "%s\n%u", nm, gen_char_price(local_i));
            } else {
                int cos_idx = TAB_OFFS[w->shop_tab] + local_i;
                CosSlot slot = gen_cos_slot(cos_idx);
                owned = save_cos_owned(&w->save, cos_idx);
                worn  = (w->save.gen_equipped[slot] == (uint8_t)(cos_idx + 1));
                if (worn) snprintf(buf, sizeof buf, "#%d\nWORN", local_i + 1);
                else if (owned) snprintf(buf, sizeof buf, "#%d\nOWNED", local_i + 1);
                else snprintf(buf, sizeof buf, "#%d\n%u", local_i + 1, gen_cos_price(cos_idx));
            }
            {
                float pw = 0.0f, ph = 0.0f;
                int pidx = (w->shop_tab == 0u) ? local_i
                                               : TAB_OFFS[w->shop_tab] + local_i;
                MuiImage pim = mui_preview_for(ma, w->shop_tab == 0u, pidx, &pw, &ph);
                if (pim.index != ma->cell_prev[g].img.index ||
                    pim.gen != ma->cell_prev[g].img.gen) {
                    ma->cell_prev[g].img = pim;
                    ma->cell_prev[g].iw = pw;
                    ma->cell_prev[g].ih = ph;
                    mui_invalidate(ui, ma->shop_cell_canvas[g], MUI_DIRTY_PAINT);
                }
            }
            mui_dyn_set(ma, DYN_CELL0 + g, ma->shop_cell_labels[g], buf);
        }
    }

    /* restyle tabs/cells only when shop state key changes */
    {
        char key[96];
        snprintf(key, sizeof key, "%u|%u|%u|%u|%llu|%u|%u|%u|%u|%u|%u",
                 (unsigned)w->shop_tab, (unsigned)w->shop_page, w->save.coins,
                 (unsigned)w->save.char_eq,
                 (unsigned long long)w->save.char_owned_mask,
                 (unsigned)w->save.gen_equipped[0], (unsigned)w->save.gen_equipped[1],
                 (unsigned)w->save.gen_equipped[2], (unsigned)w->save.gen_equipped[3],
                 (unsigned)w->save.max_lives_up, w->save.count);
        if (strcmp(key, ma->shop_key) != 0) {
            snprintf(ma->shop_key, sizeof ma->shop_key, "%s", key);
            for (int t = 0; t < 6; t++)
                mui_apply_button_style(ma, ma->shop_tab_btns[t],
                                       w->shop_tab == (uint8_t)t, 9.0f);
            if (!is_upg) {
                static const int TAB_OFFS2[5]   = { 0, 0, 28, 52, 78 };
                static const int TAB_COUNTS2[5] = { CHAR_COUNT, 28, 24, 26, 26 };
                for (int g = 0; g < 8; g++) {
                    int local_i = (int)w->shop_page * 8 + g;
                    bool worn = false;
                    bool owned = false;
                    if (local_i < TAB_COUNTS2[w->shop_tab]) {
                        if (w->shop_tab == 0u) {
                            owned = (w->save.char_owned_mask & (1ull << local_i)) != 0ull;
                            worn  = (w->save.char_eq == (uint8_t)local_i);
                        } else {
                            int cos_idx = TAB_OFFS2[w->shop_tab] + local_i;
                            owned = save_cos_owned(&w->save, cos_idx);
                            worn  = (w->save.gen_equipped[gen_cos_slot(cos_idx)] ==
                                     (uint8_t)(cos_idx + 1));
                        }
                    }
                    mui_apply_shop_cell_style(ma, ma->shop_cells[g / 4][g % 4], worn, owned);
                }
            }
        }
    }

    /* pause */
    snprintf(buf, sizeof buf, "ALT %dm  -  +%d COINS  -  %d FREED",
             (int)(w->max_height / 10.0f), w->run_coins, w->run_birds);
    mui_dyn_set(ma, DYN_PAUSE_STATS, ma->lbl_pause_stats, buf);
    mui_dyn_set(ma, DYN_PAUSE_SOUND, ma->btn_pause_sound,
                save_muted(&w->save) ? "SOUND: OFF" : "SOUND: ON");
    mui_dyn_set(ma, DYN_PAUSE_WRAP, ma->btn_pause_wrap,
                save_wrap(&w->save) ? "EDGE WRAP: ON" : "EDGE WRAP: OFF");
    mui_dyn_set(ma, DYN_PAUSE_CTRL, ma->btn_pause_ctrl,
                save_btn_ctrl(&w->save) ? "CONTROLS: BUTTONS" : "CONTROLS: DRAG");
    snprintf(buf, sizeof buf, "OPACITY: %u%%",
             (unsigned)(w->save.btn_opacity ? w->save.btn_opacity : 50u));
    mui_dyn_set(ma, DYN_PAUSE_OPACITY, ma->btn_pause_opacity, buf);
    snprintf(buf, sizeof buf, "HEIGHT: %s", btn_lift_name(save_btn_lift(&w->save)));
    mui_dyn_set(ma, DYN_PAUSE_BTN_LIFT, ma->btn_pause_btn_lift, buf);
    mui_dyn_set(ma, DYN_PAUSE_JUMP_HELP, ma->btn_pause_jump_help,
                save_jump_helper(&w->save) ? "JUMP HELPER: ON" : "JUMP HELPER: OFF");
    mui_dyn_set(ma, DYN_PAUSE_PETALS, ma->btn_pause_petals,
                save_petals(&w->save) ? "PETALS: ON" : "PETALS: OFF");
    snprintf(buf, sizeof buf, "DIFFICULTY: %s", diff_name(save_difficulty(&w->save)));
    mui_dyn_set(ma, DYN_PAUSE_DIFF, ma->btn_pause_diff, buf);

    /* game over */
    int32_t shown = (int32_t)floorf(w->display_score + 0.5f);
    snprintf(buf, sizeof buf, "%d", shown);
    mui_dyn_set(ma, DYN_OVER_SCORE, ma->lbl_over_score, buf);
    snprintf(buf, sizeof buf, "ALT %dm  -  +%d COINS  -  %d FREED",
             (int)(w->max_height / 10.0f), w->run_coins, w->run_birds);
    mui_dyn_set(ma, DYN_OVER_STATS, ma->lbl_over_stats, buf);
    mui_set_visible(ui, ma->lbl_over_newbest, w->is_new_best);
    const char *over_note = w->unlock_note[0] != '\0'
                          ? w->unlock_note
                          : (w->killed_by_chaser ? "CAUGHT BY SKY CHASER!" : "");
    mui_set_visible(ui, ma->lbl_over_note, over_note[0] != '\0');
    if (over_note[0] != '\0') {
        MuiStyle nst = {0};
        bool chaser_kill = (w->unlock_note[0] == '\0' && w->killed_by_chaser);
        nst.bg = chaser_kill ? MUI_RGBA(158, 36, 58, 235) : MUI_RGBA(56, 46, 86, 230);
        nst.fg = chaser_kill ? MUI_RGB(255, 230, 235) : MUI_COL_GOLD;
        nst.border_color = chaser_kill ? MUI_RGB(255, 112, 138) : MUI_COL_GOLD;
        nst.border_width = 1.2f;
        nst.radius[0] = nst.radius[1] = nst.radius[2] = nst.radius[3] = 10.0f;
        nst.padding[0] = 5.0f; nst.padding[2] = 5.0f;
        nst.padding[1] = 10.0f; nst.padding[3] = 10.0f;
        nst.opacity = 1.0f;
        nst.type.size = 12.5f; nst.type.weight = MUI_WEIGHT_BOLD; nst.type.align = MUI_TEXT_CENTER;
        mui_style(ui, ma->lbl_over_note, &nst);
    }
    mui_dyn_set(ma, DYN_OVER_NOTE, ma->lbl_over_note, over_note);
    {
        const char *net_res = "";
        char net_buf[48];
        if (w->net_active && w->net_result == 1u) {
            net_res = (w->net_end_reason == 3u) ? "YOU WIN - OPPONENT LEFT!"
                      : (w->net_end_reason == 2u) ? "YOU WIN - LAST ONE CLIMBING!"
                      : (w->net_end_reason == 6u) ? "YOU WIN - HIGHEST AT TIME!"
                      : (w->net_end_reason == 1u) ? "YOU WIN - TARGET REACHED!"
                      : "YOU WIN!";
        } else if (w->net_active && w->net_result == 2u) {
            if ((w->net_end_reason == 5u || w->net_end_reason == 6u) && w->net_winner_id != 0xFFu) {
                snprintf(net_buf, sizeof(net_buf), "PLAYER %u WINS",
                         (unsigned)(w->net_winner_id + 1u));
                net_res = net_buf;
            } else {
                net_res = "YOU FELL!";
            }
        }
        mui_set_visible(ui, ma->lbl_over_net, net_res[0] != '\0');
        if (net_res[0] != '\0')
            mui_dyn_set(ma, DYN_OVER_NET, ma->lbl_over_net, net_res);
    }
    mui_set_visible(ui, ma->over_hs_card, w->save.count > 0u);
    for (int i = 0; i < 5; i++) {
        if ((uint32_t)i < w->save.count) {
            snprintf(buf, sizeof buf, "%d. %d  %dm", i + 1,
                     w->save.scores[i].score, w->save.scores[i].alt_m);
            mui_dyn_set(ma, DYN_OVER_HS0 + i, ma->over_hs_labels[i], buf);
            mui_set_visible(ui, ma->over_hs_labels[i], true);
        } else {
            mui_set_visible(ui, ma->over_hs_labels[i], false);
        }
    }
}

/* ------------------------------------------------------------ mui lifecycle --- */

static void mui_app_init(MuiApp *ma, AndroidApp *app, Gpu *gpu, GameWorld *world, AudioSys *audio,
                         GpuRes *res, uint32_t fw, uint32_t fh, float scale_v) {
    memset(ma, 0, sizeof *ma);
    ma->app = app;
    ma->world = world;
    ma->audio = audio;
    ma->res = res;
    ma->plat.app = app;
    ma->plat.fw = fw;
    ma->plat.fh = fh;
    ma->plat.scale_v = scale_v;

    ma->theme = mui_theme_dark();
    MuiPlatform plat = {
        .user = &ma->plat,
        .poll = mui_plat_poll,
        .surface = mui_plat_surface,
        .drawable_size = mui_plat_drawable,
        .scale = mui_plat_scale,
        .insets = mui_plat_insets,
        .text_input = mui_plat_text_input,
        .clipboard_get = mui_plat_clip_get,
        .clipboard_set = mui_plat_clip_set,
        .time = mui_plat_time,
        .shutdown = mui_plat_shutdown,
        .data_dir = NULL,
        .haptic = NULL,
        .open_settings = NULL,
    };
    MuiConfig cfg = {
        .max_nodes = 8192u,
        .render_damage = MUI_RENDER_KEEP,
        .theme = &ma->theme,
    };
    ma->ui = mui_create(gpu, &plat, &cfg);
    /* The default theme paints an opaque BG on the root node, which would
     * cover the game frame composited underneath (MUI_RENDER_KEEP).
     * Make the root background transparent (alpha 1: a fully-zero color
     * would be treated as "don't patch" by the style override). */
    {
        MuiStyle rst = {0};
        rst.bg = MUI_RGBA(0, 0, 0, 1);
        mui_style(ma->ui, mui_root(ma->ui), &rst);
    }
    /* Bundled UI font (matches the in-world font atlas): smooth coverage
     * instead of mui's 5x7 fallback. Falls back to mui's system-font paths
     * (Roboto/DroidSans) inside mui if the asset is missing. */
    if (ma->app && ma->app->native) {
        /* CPU copy of the atlas for shop preview crops (sprites are
         * UV-addressed; previews are re-uploaded as small mui images). */
        DataSpan atlas_asset = app_asset(ma->app->native, "art/atlas.png");
        if (atlas_asset.data && atlas_asset.size) {
            int ch = 0;
            ma->atlas_cpu = stbi_load_from_memory(
                (const unsigned char *)atlas_asset.data, (int)atlas_asset.size,
                &ma->atlas_w, &ma->atlas_h, &ch, 4);
        }
        app_asset_free(atlas_asset);
        DataSpan font_asset = app_asset(ma->app->native, "font/AdwaitaSans.ttf");
        if (font_asset.data && font_asset.size) {
            MuiFontId fid = mui_font_add(ma->ui, font_asset.data, font_asset.size);
            if (fid) mui_font_set_default(ma->ui, fid);
        }
        app_asset_free(font_asset);
    }
    mui_build_screens(ma);
}

static void mui_app_destroy(MuiApp *ma) {
    if (ma->ui) mui_destroy(ma->ui);
    ma->ui = NULL;
    free(ma->atlas_cpu);
    ma->atlas_cpu = NULL;
}

static void handle_input(AndroidApp *app, GameWorld *w, AudioSys *au, const UiLayout *ui) {
    if (app->input.back_pressed) {
        w->pressed_btn = 0;
        if (w->mode == MODE_START && w->tut_open) { w->tut_open = false; audio_play(au, SND_CLICK, 1.0f); }
        else if (w->mode == MODE_START && w->shop_open) { w->shop_open = false; audio_play(au, SND_CLICK, 1.0f); }
        else if (w->mode == MODE_PLAYING) { w->mode = MODE_PAUSED; audio_play(au, SND_CLICK, 1.0f); }
        else if (w->mode == MODE_PAUSED)  { w->mode = MODE_PLAYING; audio_play(au, SND_CLICK, 1.0f); }
        else if (w->mode == MODE_NET_LOBBY) { net_stop(w); world_reset(w, false); audio_play(au, SND_CLICK, 1.0f); }
        else if (w->mode == MODE_NET_COUNTDOWN) { w->mode = MODE_NET_LOBBY; w->net_active = 0u; w->net_result = 0u; audio_play(au, SND_CLICK, 1.0f); }
        else if (w->mode == MODE_GAMEOVER){ net_stop(w); world_reset(w, false); audio_play(au, SND_CLICK, 1.0f); }
    }

    for (uint32_t i = 0; i < APP_MAX_TOUCHES; i++) {
        TouchPoint *tp = &app->input.touches[i];
        if (!tp->pressed && !tp->down && !tp->released) continue;

        if (tp->pressed) {
            if (w->mode == MODE_PLAYING) {
                if (pt_in_rect(tp->x, tp->y, ui->btn_pause)) { w->pressed_btn = 2; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_sound)) { w->pressed_btn = 3; continue; }
                if (save_jump_helper(&w->save) && pt_in_rect(tp->x, tp->y, ui->btn_jump_help)) {
                    if (w->jump_help_charges > 0u) {
                        w->jump_help_charges = 0u;
                        w->vy = fminf(w->vy, BOUNCE_VY * 0.94f);
                        w->squash_x = 0.78f; w->squash_y = 1.28f;
                        w->happy_t = fmaxf(w->happy_t, 0.35f);
                        spawn_ring(w, w->bx, w->by + BALL_R * 0.5f, 18.0f, 0.30f, 0.52f, 0.94f, 0.72f, 0.85f);
                        spawn_burst(KIN_COLS(&w->puffs, CAP_PUFFS), w, w->bx, w->by + BALL_R * 0.5f, 0.82f, 0.98f, 0.88f, 8, 190.0f, true, true);
                        spawn_float(w, w->bx, w->by - 22.0f, "HOP!", 0.52f, 0.96f, 0.74f, 1.05f);
                        audio_play(au, SND_BOUNCE, 1.18f);
                    } else {
                        audio_play(au, SND_BONK, 0.85f);
                    }
                    continue;
                }
#ifdef MUGFX_DIAGNOSTICS
                if (pt_in_rect(tp->x, tp->y, ui->btn_dbg))   { w->pressed_btn = 9; continue; }
                if (w->dbg_open) {
                    int hit_cmd = -1;
                    for (int k = 0; k < 6; k++) { if (pt_in_rect(tp->x, tp->y, ui->dbg_cmds[k])) hit_cmd = k; }
                    if (hit_cmd >= 0) { w->pressed_btn = 10 + hit_cmd; continue; }
                }
#endif
                if (!save_btn_ctrl(&w->save)) {
                    w->steer_id = tp->id;
                    w->has_touch = true;
                    w->touch_x = tp->x / w->scale;
                    w->touch_start_x = w->touch_x;
                }
            } else if (w->mode == MODE_START) {
                if (w->tut_open) {
                    if (pt_in_rect(tp->x, tp->y, ui->btn_tut)) { w->pressed_btn = 24; continue; }
                    continue;
                }
                if (w->shop_open) {
                    if (pt_in_rect(tp->x, tp->y, ui->shop_close)) { w->pressed_btn = 27; continue; }
                    for (int t = 0; t < 6; t++) {
                        if (pt_in_rect(tp->x, tp->y, ui->shop_tab_btn[t])) { w->pressed_btn = 60 + t; break; }
                    }
                    if (w->pressed_btn >= 60) continue;
                    if (w->shop_tab == 5u) {
                        if (pt_in_rect(tp->x, tp->y, ui->shop_life_up)) { w->pressed_btn = 39; continue; }
                    } else {
                        if (pt_in_rect(tp->x, tp->y, ui->shop_prev)) { w->pressed_btn = 68; continue; }
                        if (pt_in_rect(tp->x, tp->y, ui->shop_next)) { w->pressed_btn = 69; continue; }
                        for (int g = 0; g < 8; g++) {
                            if (pt_in_rect(tp->x, tp->y, ui->shop_grid[g])) { w->pressed_btn = 70 + g; break; }
                        }
                    }
                    continue;
                }
                if (pt_in_rect(tp->x, tp->y, ui->btn_help))     { w->pressed_btn = 25; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_shop))     { w->pressed_btn = 26; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_sound_top)) { w->pressed_btn = 3; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_wrap_top)) { w->pressed_btn = 8; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_ctrl_top)) { w->pressed_btn = 50; continue; }
                int cos_hit = -1;
                for (int s = 0; s < COS_SLOT_COUNT; s++) {
                    if (pt_in_rect(tp->x, tp->y, ui->cos_btn[s])) { cos_hit = s; break; }
                }
                if (cos_hit >= 0) { w->pressed_btn = 20 + cos_hit; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_play))     { w->pressed_btn = 1; continue; }
            } else if (w->mode == MODE_NET_LOBBY) {
                if (pt_in_rect(tp->x, tp->y, ui->btn_net_host))  { w->pressed_btn = 101; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_net_scan))  { w->pressed_btn = 102; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_net_dist))  { w->pressed_btn = 105; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_net_time))  { w->pressed_btn = 106; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_net_start)) { w->pressed_btn = 104; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_net_back))  { w->pressed_btn = 103; continue; }
                if (net_scanning(w)) {
                    uint32_t hc = mu_net_host_count(&w->net);
                    if (hc > 4u) hc = 4u;
                    for (uint32_t hr = 0; hr < hc; ++hr) {
                        if (pt_in_rect(tp->x, tp->y, ui->host_rows[hr])) { w->pressed_btn = 110 + (int32_t)hr; break; }
                    }
                }
            } else if (w->mode == MODE_PAUSED) {
                if (pt_in_rect(tp->x, tp->y, ui->btn_pause) || pt_in_rect(tp->x, tp->y, ui->btn_resume)) { w->pressed_btn = 4; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_restart))       { w->pressed_btn = 5; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_sound_modal) || pt_in_rect(tp->x, tp->y, ui->btn_sound)) { w->pressed_btn = 6; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_wrap_modal))    { w->pressed_btn = 8; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_ctrl_modal))    { w->pressed_btn = 50; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_opacity_modal)) { w->pressed_btn = 51; continue; }
                if (pt_in_rect(tp->x, tp->y, ui->btn_menu))          { w->pressed_btn = 28; continue; }
            } else if (w->mode == MODE_GAMEOVER) {
                if (w->gameover_t > 0.25f && pt_in_rect(tp->x, tp->y, ui->btn_replay))   { w->pressed_btn = 7; continue; }
                if (w->gameover_t > 0.25f && pt_in_rect(tp->x, tp->y, ui->btn_menu_go))  { w->pressed_btn = 28; continue; }
            }
        }

        if (tp->released) {
            int32_t pb = w->pressed_btn;
            w->pressed_btn = 0;
            if ((pb == 105 || pb == 106) && w->mode == MODE_NET_LOBBY &&
                pt_in_rect(tp->x, tp->y, pb == 105 ? ui->btn_net_dist : ui->btn_net_time)) {
                /* Host-only settings; 0 = limitless (the default). */
                if (net_hosting(w)) {
                    static const int32_t dist_steps[] = { 0, 250, 500, 750, 1000, 1500, 2000 };
                    static const int32_t time_steps[] = { 0, 60, 120, 180, 300, 600 };
                    if (pb == 105) {
                        uint32_t i = 0;
                        while (dist_steps[i] != w->net_limit_dist_m && i < 6u) ++i;
                        w->net_limit_dist_m = dist_steps[(i + 1u) % 7u];
                    } else {
                        uint32_t i = 0;
                        while (time_steps[i] != w->net_limit_time_s && i < 5u) ++i;
                        w->net_limit_time_s = time_steps[(i + 1u) % 6u];
                    }
                    audio_play(au, SND_CLICK, 1.0f);
                } else {
                    audio_play(au, SND_BONK, 1.0f);
                }
                continue;
            } else if (pb == 101 && w->mode == MODE_NET_LOBBY && pt_in_rect(tp->x, tp->y, ui->btn_net_host)) {
                uint32_t room = (uint32_t)((mu_time_now() >> 10) % 90000u) + 10000u;
                if (mu_net_host_start(&w->net, room, MU_NET_DEFAULT_TCP_PORT,
                                      MU_NET_DEFAULT_UDP_PORT, MU_NET_DEFAULT_DISC_PORT)) {
                    w->remote_count = 0;
                    snprintf(w->net_status, sizeof(w->net_status), "ROOM %05u - WAITING FOR PLAYERS",
                             (unsigned)room);
                    audio_play(au, SND_CLICK, 1.0f);
                } else {
                    snprintf(w->net_status, sizeof(w->net_status), "HOST FAILED - CHECK WI-FI");
                    audio_play(au, SND_BONK, 1.0f);
                }
                continue;
            } else if (pb == 102 && w->mode == MODE_NET_LOBBY && pt_in_rect(tp->x, tp->y, ui->btn_net_scan)) {
                if (mu_net_scan_start(&w->net, MU_NET_DEFAULT_DISC_PORT)) {
                    w->remote_count = 0;
                    snprintf(w->net_status, sizeof(w->net_status), "SCANNING...");
                    audio_play(au, SND_CLICK, 1.0f);
                } else {
                    snprintf(w->net_status, sizeof(w->net_status), "SCAN FAILED - CHECK WI-FI");
                    audio_play(au, SND_BONK, 1.0f);
                }
                continue;
            } else if (pb >= 110 && pb < 114 && w->mode == MODE_NET_LOBBY &&
                       net_scanning(w) && pt_in_rect(tp->x, tp->y, ui->host_rows[pb - 110])) {
                uint32_t hr = (uint32_t)(pb - 110);
                if (hr < mu_net_host_count(&w->net)) {
                    mu_net_host_info host = mu_net_host_at(&w->net, hr);
                    if (mu_net_join(&w->net, host.ip, host.tcp_port, host.udp_port)) {
                        w->remote_count = 0;
                        snprintf(w->net_status, sizeof(w->net_status), "CONNECTING TO ROOM %05u...",
                                 (unsigned)host.room_code);
                    } else {
                        snprintf(w->net_status, sizeof(w->net_status), "CONNECT FAILED");
                    }
                }
                audio_play(au, SND_CLICK, 1.0f); continue;
            } else if (pb == 104 && w->mode == MODE_NET_LOBBY && net_hosting(w) &&
                       pt_in_rect(tp->x, tp->y, ui->btn_net_start)) {
                if (w->remote_count >= 1u) {
                    uint64_t seed = (mu_time_now() ^ ((uint64_t)w->net.room_code << 32)) | 1ULL;
                    uint8_t pl[21];
                    uint8_t diff = save_difficulty(&w->save);
                    /* Biome is part of the level identity: pin it for the race. */
                    g_season_base_override = g_start_season;
                    mu_net__put_u32_le(pl + 0, (uint32_t)(seed & 0xFFFFFFFFULL));
                    mu_net__put_u32_le(pl + 4, (uint32_t)(seed >> 32));
                    mu_net__put_u32_le(pl + 8, (uint32_t)w->net_limit_dist_m);
                    mu_net__put_u32_le(pl + 12, (uint32_t)g_start_season);
                    mu_net__put_u32_le(pl + 16, (uint32_t)w->net_limit_time_s);
                    pl[20] = diff;
                    net_send_tcp_all(w, NET_PKT_START, pl, sizeof(pl));
                    net_start_local_race(w, seed, w->net_limit_dist_m, w->net_limit_time_s, diff);
                    audio_play(au, SND_CLICK, 1.0f);
                } else {
                    audio_play(au, SND_BONK, 1.0f);
                }
                continue;
            } else if (pb == 103 && w->mode == MODE_NET_LOBBY && pt_in_rect(tp->x, tp->y, ui->btn_net_back)) {
                net_stop(w);
                audio_play(au, SND_CLICK, 1.0f); world_reset(w, false); continue;
            } else if (pb == 1 && w->mode == MODE_START && pt_in_rect(tp->x, tp->y, ui->btn_play)) {
                audio_play(au, SND_CLICK, 1.0f); world_reset(w, true); continue;
            } else if (pb == 25 && w->mode == MODE_START && !w->tut_open && pt_in_rect(tp->x, tp->y, ui->btn_help)) {
                w->tut_open = true; audio_play(au, SND_CLICK, 1.0f); continue;
            } else if (pb == 26 && w->mode == MODE_START && !w->tut_open && !w->shop_open && pt_in_rect(tp->x, tp->y, ui->btn_shop)) {
                w->shop_open = true; audio_play(au, SND_CLICK, 1.0f); continue;
            } else if (pb == 27 && w->mode == MODE_START && w->shop_open && pt_in_rect(tp->x, tp->y, ui->shop_close)) {
                w->shop_open = false; audio_play(au, SND_CLICK, 1.0f); continue;
            } else if (pb >= 60 && pb < 66 && w->mode == MODE_START && w->shop_open && pt_in_rect(tp->x, tp->y, ui->shop_tab_btn[pb - 60])) {
                w->shop_tab = (uint8_t)(pb - 60);
                w->shop_page = 0u;
                audio_play(au, SND_CLICK, 1.0f);
                continue;
            } else if ((pb == 68 || pb == 69) && w->mode == MODE_START && w->shop_open && w->shop_tab < 5u) {
                static const int TAB_COUNTS[5] = { CHAR_COUNT, 28, 24, 26, 26 };
                int pages = (TAB_COUNTS[w->shop_tab] + 7) / 8;
                if (pb == 68 && pt_in_rect(tp->x, tp->y, ui->shop_prev)) {
                    w->shop_page = (uint8_t)((w->shop_page + pages - 1) % pages);
                    audio_play(au, SND_CLICK, 1.0f);
                } else if (pb == 69 && pt_in_rect(tp->x, tp->y, ui->shop_next)) {
                    w->shop_page = (uint8_t)((w->shop_page + 1) % pages);
                    audio_play(au, SND_CLICK, 1.0f);
                }
                continue;
            } else if (pb >= 70 && pb < 78 && w->mode == MODE_START && w->shop_open && w->shop_tab < 5u && pt_in_rect(tp->x, tp->y, ui->shop_grid[pb - 70])) {
                static const int TAB_OFFS[5]   = { 0, 0, 28, 52, 78 };
                static const int TAB_COUNTS[5] = { CHAR_COUNT, 28, 24, 26, 26 };
                int local_i = (int)w->shop_page * 8 + (pb - 70);
                if (local_i >= TAB_COUNTS[w->shop_tab]) continue;
                if (w->shop_tab == 0u) {
                    if ((w->save.char_owned_mask & (1ull << local_i)) == 0ull) {
                        uint32_t price = gen_char_price(local_i);
                        if (w->save.coins >= price) {
                            w->save.coins -= price;
                            w->save.char_owned_mask |= (1ull << local_i);
                            audio_play(au, SND_GEM, 1.5f);
                        } else { audio_play(au, SND_BONK, 1.0f); continue; }
                    } else { audio_play(au, SND_CLICK, 1.0f); }
                    w->save.char_eq = (uint8_t)local_i;
                    save_write(app->native, &w->save);
                } else {
                    int cos_idx = TAB_OFFS[w->shop_tab] + local_i;
                    CosSlot slot = gen_cos_slot(cos_idx);
                    if (!save_cos_owned(&w->save, cos_idx)) {
                        uint32_t price = gen_cos_price(cos_idx);
                        if (w->save.coins >= price) {
                            w->save.coins -= price;
                            save_cos_grant(&w->save, cos_idx);
                            w->save.gen_equipped[slot] = (uint8_t)(cos_idx + 1);
                            audio_play(au, SND_GEM, 1.5f);
                        } else { audio_play(au, SND_BONK, 1.0f); continue; }
                    } else {
                        /* Toggle equip/unequip on owned accessory */
                        w->save.gen_equipped[slot] = (w->save.gen_equipped[slot] == (uint8_t)(cos_idx + 1)) ? 0u : (uint8_t)(cos_idx + 1);
                        audio_play(au, SND_CLICK, 1.0f);
                    }
                    save_write(app->native, &w->save);
                }
                continue;
            } else if (pb == 39 && w->mode == MODE_START && w->shop_open && pt_in_rect(tp->x, tp->y, ui->shop_life_up)) {
                if (w->save.max_lives_up < 3u) {
                    uint32_t price = 120u * (1u + (uint32_t)w->save.max_lives_up);
                    if (w->save.coins >= price) {
                        w->save.coins -= price;
                        w->save.max_lives_up++;
                        w->lives = world_max_lives(w);
                        save_write(app->native, &w->save);
                        audio_play(au, SND_LIFE_UP, 1.2f);
                    } else {
                        audio_play(au, SND_BONK, 1.0f);
                    }
                }
                continue;
            } else if (pb == 50 &&
                       ((w->mode == MODE_START && pt_in_rect(tp->x, tp->y, ui->btn_ctrl_top)) ||
                        (w->mode == MODE_PAUSED && pt_in_rect(tp->x, tp->y, ui->btn_ctrl_modal)))) {
                w->save.flags ^= SAVE_FLAG_BTN_CTRL;
                save_write(app->native, &w->save);
                audio_play(au, SND_CLICK, 1.0f);
                continue;
            } else if (pb == 51 && w->mode == MODE_PAUSED && pt_in_rect(tp->x, tp->y, ui->btn_opacity_modal)) {
                uint8_t op = w->save.btn_opacity ? w->save.btn_opacity : 50u;
                op = (op >= 90u) ? 20u : (uint8_t)(op + 15u);
                if (op > 90u) op = 90u;
                w->save.btn_opacity = op;
                save_write(app->native, &w->save);
                audio_play(au, SND_CLICK, 1.0f);
                continue;
            } else if (pb == 24 && w->mode == MODE_START && w->tut_open && pt_in_rect(tp->x, tp->y, ui->btn_tut)) {
                bool first_run = !save_tutorial_done(&w->save);
                w->tut_open = false;
                audio_play(au, SND_CLICK, 1.0f);
                if (first_run) {
                    w->save.flags |= SAVE_FLAG_TUTORIAL_DONE;
                    save_write(app->native, &w->save);
                    world_reset(w, true);
                }
                continue;
            } else if (pb == 2 && w->mode == MODE_PLAYING && pt_in_rect(tp->x, tp->y, ui->btn_pause)) {
                w->mode = MODE_PAUSED; w->steer_id = -1; w->has_touch = false;
                w->btn_l_down = false; w->btn_r_down = false;
                w->btn_l_tap = false;  w->btn_r_tap = false;
                w->btn_l_id = -1;      w->btn_r_id = -1;
                w->btn_last_dir = 0;   w->btn_hold_dir = 0; w->btn_hold_t = 0.0f;
                audio_play(au, SND_CLICK, 1.0f); continue;
            } else if ((pb == 3 || pb == 6) &&
                       (pt_in_rect(tp->x, tp->y, ui->btn_sound) ||
                        pt_in_rect(tp->x, tp->y, ui->btn_sound_top) ||
                        (w->mode == MODE_PAUSED && pt_in_rect(tp->x, tp->y, ui->btn_sound_modal)))) {
                w->save.flags ^= SAVE_FLAG_MUTED;
                atomic_store_explicit(&au->muted, save_muted(&w->save), memory_order_relaxed);
                save_write(app->native, &w->save); audio_play(au, SND_CLICK, 1.0f); continue;
            } else if (pb == 8 &&
                       ((w->mode == MODE_START && pt_in_rect(tp->x, tp->y, ui->btn_wrap_top)) ||
                        (w->mode == MODE_PAUSED && pt_in_rect(tp->x, tp->y, ui->btn_wrap_modal)))) {
                w->save.flags ^= SAVE_FLAG_NO_WRAP;
                save_write(app->native, &w->save); audio_play(au, SND_CLICK, 1.0f); continue;
            } else if (pb == 4 && w->mode == MODE_PAUSED && (pt_in_rect(tp->x, tp->y, ui->btn_resume) || pt_in_rect(tp->x, tp->y, ui->btn_pause))) {
                w->mode = MODE_PLAYING; audio_play(au, SND_CLICK, 1.0f); continue;
            } else if (pb == 5 && w->mode == MODE_PAUSED && pt_in_rect(tp->x, tp->y, ui->btn_restart)) {
                audio_play(au, SND_CLICK, 1.0f); net_stop(w); world_reset(w, true); continue;
            } else if (pb == 28 && w->mode == MODE_PAUSED && pt_in_rect(tp->x, tp->y, ui->btn_menu)) {
                /* Quit mid-run: commit the run like a game-over, then to menu. */
                save_record_score(app->native, &w->save, w->score, (int32_t)(w->max_height / 10.0f), &w->is_new_best);
                cosmetic_commit_run(w, app->native);
                audio_play(au, SND_CLICK, 1.0f); net_stop(w); world_reset(w, false); continue;
            } else if (pb == 28 && w->mode == MODE_GAMEOVER && w->gameover_t > 0.25f && pt_in_rect(tp->x, tp->y, ui->btn_menu_go)) {
                /* Run already committed at game-over: just return to menu. */
                audio_play(au, SND_CLICK, 1.0f); net_stop(w); world_reset(w, false); continue;
            } else if (pb == 7 && w->mode == MODE_GAMEOVER && pt_in_rect(tp->x, tp->y, ui->btn_replay)) {
                audio_play(au, SND_CLICK, 1.0f); net_stop(w); world_reset(w, true); continue;
            } else if (pb >= 20 && pb < 20 + COS_SLOT_COUNT && w->mode == MODE_START &&
                       pt_in_rect(tp->x, tp->y, ui->cos_btn[pb - 20])) {
                cosmetic_cycle(w, (CosSlot)(pb - 20), app->native);
                audio_play(au, SND_CLICK, 1.0f); continue;
            }
#ifdef MUGFX_DIAGNOSTICS
            else if (pb == 9 && w->mode == MODE_PLAYING && pt_in_rect(tp->x, tp->y, ui->btn_dbg)) {
                w->dbg_open = !w->dbg_open; audio_play(au, SND_CLICK, 1.0f); continue;
            } else if (pb >= 10 && pb < 16 && w->mode == MODE_PLAYING && w->dbg_open && pt_in_rect(tp->x, tp->y, ui->dbg_cmds[pb - 10])) {
                int cmd = pb - 10;
                audio_play(au, SND_CLICK, 1.0f);
                if (cmd == 0) {
                    w->angry_t = 4.0f; w->vy = BOUNCE_VY; audio_play(au, SND_ANGRY, 1.0f);
                } else if (cmd == 1) {
                    w->shield_t = 9.0f; audio_play(au, SND_SHIELD, 1.0f);
                } else if (cmd == 2 && w->lives > 1) {
                    w->lives--; w->life_pop_t = 1.0f; audio_play(au, SND_LIFE_LOST, 1.0f);
                } else if (cmd == 3) {
                    pickup_push(cols_power(&w->hearts), w, w->bx, w->by - 58.0f);
                } else if (cmd == 4) {
                    w->by -= 2500.0f; w->prev_by = w->by; w->vy = BOUNCE_VY;
                    w->max_height = fmaxf(w->max_height, -w->by);
                    w->camera_y = w->by - w->logical_h * 0.44f; w->prev_camera_y = w->camera_y;
                    w->next_plat_y = w->by - 70.0f; w->safe_x = w->bx;
                    add_solid(w, clampf(w->bx - 50.0f, 8.0f, LOGICAL_W - 108.0f), w->by + BALL_R + 20.0f, 100.0f);
                    while (w->next_plat_y > w->camera_y - 260.0f) spawn_next_platform(w);
                } else if (cmd == 5) {
                    w->dbg_god = !w->dbg_god;
                }
                continue;
            }
#endif
        }

        if (w->mode == MODE_PLAYING && tp->id == w->steer_id) {
            if (tp->released || !tp->down) { w->has_touch = false; w->steer_id = -1; }
            else { w->has_touch = true; w->touch_x = tp->x / w->scale; }
        }
    }
    /* Multi-touch Left/Right on-screen button state with pointer capture */
    w->btn_l_down = false;
    w->btn_r_down = false;
    if (w->mode == MODE_PLAYING && save_btn_ctrl(&w->save)) {
        float pad = 12.0f * ui->uis;
        float top_y = ui->btn_ctrl_l.y - pad;
        float bot_y = fminf(ui->sh, ui->btn_ctrl_l.y + ui->btn_ctrl_l.h + pad * 2.0f);
        Rect hit_l = { 0.0f, top_y, ui->btn_ctrl_l.x + ui->btn_ctrl_l.w + pad, bot_y - top_y };
        float r_x = ui->btn_ctrl_r.x - pad;
        Rect hit_r = { r_x, top_y, ui->sw - r_x, bot_y - top_y };
        float leash_y = ui->btn_ctrl_l.y - 48.0f * ui->uis;

        bool l_kept = false, r_kept = false;
        for (uint32_t i = 0; i < APP_MAX_TOUCHES; i++) {
            const TouchPoint *tp = &app->input.touches[i];
            if (!tp->down) continue;
            if (tp->id == w->btn_l_id) {
                if (tp->y < leash_y ||
                    (save_jump_helper(&w->save) && pt_in_rect(tp->x, tp->y, ui->btn_jump_help))) {
                    w->btn_l_id = -1;
                } else if (pt_in_rect(tp->x, tp->y, hit_r) && w->btn_r_id < 0) {
                    w->btn_l_id = -1;
                    w->btn_r_id = tp->id;
                    w->btn_last_dir = 1;
                    r_kept = true;
                } else {
                    l_kept = true;
                }
            } else if (tp->id == w->btn_r_id) {
                if (tp->y < leash_y ||
                    (save_jump_helper(&w->save) && pt_in_rect(tp->x, tp->y, ui->btn_jump_help))) {
                    w->btn_r_id = -1;
                } else if (pt_in_rect(tp->x, tp->y, hit_l) && w->btn_l_id < 0) {
                    w->btn_r_id = -1;
                    w->btn_l_id = tp->id;
                    w->btn_last_dir = -1;
                    l_kept = true;
                } else {
                    r_kept = true;
                }
            }
        }
        if (!l_kept) w->btn_l_id = -1;
        if (!r_kept) w->btn_r_id = -1;

        for (uint32_t i = 0; i < APP_MAX_TOUCHES; i++) {
            const TouchPoint *tp = &app->input.touches[i];
            if (!tp->pressed) continue;
            if (save_jump_helper(&w->save) && pt_in_rect(tp->x, tp->y, ui->btn_jump_help)) continue;
            if (pt_in_rect(tp->x, tp->y, ui->btn_pause) || pt_in_rect(tp->x, tp->y, ui->btn_sound)) continue;
            if (pt_in_rect(tp->x, tp->y, hit_l)) {
                w->btn_l_tap = true;
                w->btn_last_dir = -1;
                if (tp->down) w->btn_l_id = tp->id;
            } else if (pt_in_rect(tp->x, tp->y, hit_r)) {
                w->btn_r_tap = true;
                w->btn_last_dir = 1;
                if (tp->down) w->btn_r_id = tp->id;
            }
        }

        w->btn_l_down = (w->btn_l_id >= 0);
        w->btn_r_down = (w->btn_r_id >= 0);
        bool l_active = w->btn_l_down || w->btn_l_tap;
        bool r_active = w->btn_r_down || w->btn_r_tap;
        if (!l_active && !r_active) w->btn_last_dir = 0;
        else if (l_active && !r_active) w->btn_last_dir = -1;
        else if (r_active && !l_active) w->btn_last_dir = 1;
    } else {
        w->btn_l_id = -1;
        w->btn_r_id = -1;
    }
}

/* ============================================================
 * SOA BATCH RENDERER HELPERS
 * ============================================================ */

static void draw_plat_shadows_soa(DrawBatch *b, const mu_sprite_rect *sp_glow,
                                  const float * MU_RESTRICT px, const float * MU_RESTRICT py,
                                  const float * MU_RESTRICT pw, const float * MU_RESTRICT dip,
                                  const float * MU_RESTRICT tilt, uint32_t count,
                                  float rbx, float rby, bool wrap_on) {
    for (uint32_t i = 0; i < count; i++) {
        float y = py[i] + dip[i];
        float dist = y - (rby + BALL_R);
        if (dist < -8.0f || dist > 150.0f) continue;

        float cx_p  = px[i] + pw[i] * 0.5f;
        float rel_x = rbx - cx_p;
        if (wrap_on) {
            if (rel_x >  LOGICAL_W * 0.5f) rel_x -= LOGICAL_W;
            if (rel_x < -LOGICAL_W * 0.5f) rel_x += LOGICAL_W;
        }
        float edge_fade = clampf(1.0f - (fabsf(rel_x) - (pw[i] * 0.5f - 8.0f)) / (BALL_R * 0.85f), 0.0f, 1.0f);
        if (edge_fade <= 0.02f) continue;

        float h_t = clampf(dist / 150.0f, 0.0f, 1.0f);
        float rt  = tilt[i];
        float sx = (rt == 0.0f) ? (cx_p + rel_x) : (cx_p + cosf(rt) * rel_x);
        float sy = (rt == 0.0f) ? (y + 2.0f)     : (y + sinf(rt) * rel_x + 2.0f);
        push_sprite_rot(b, sp_glow, sx, sy,
                        (32.0f - 16.0f * h_t) * edge_fade, (9.0f - 4.0f * h_t) * edge_fade,
                        rt, 0.05f, 0.09f, 0.14f, 0.42f * (1.0f - h_t * 0.82f) * edge_fade, 0.0f);
    }
}

static void draw_plat_sprites_soa(DrawBatch *b, const mu_sprite_rect *sp, const PlatCols *c, float ph, uint32_t limit) {
    uint32_t n = MU_MIN(*c->count, limit);
    for (uint32_t i = 0; i < n; i++) {
        float py   = c->y[i] + c->dip[i];
        float flex = clampf(c->dip[i] * 0.0065f, -0.05f, 0.09f);
        push_sprite_rot(b, sp, c->x[i] + c->w[i] * 0.5f, py,
                        (c->w[i] + 14.0f) * (1.0f + flex), ph * (1.0f - flex * 0.7f),
                        c->tilt[i], 1, 1, 1, 1.0f, c->hit_flash[i] * 0.55f);
    }
}

static void draw_pickups_soa(DrawBatch *b, const mu_sprite_rect *sp, const PickupCols *c, float base_sz, float t) {
    uint32_t n = *c->count;
    for (uint32_t i = 0; i < n; i++) {
        float gy    = c->y[i] + sinf(c->bob[i]) * 4.0f;
        float rot   = sinf(t * 2.2f + c->bob[i]) * 0.18f;
        float pulse = 1.0f + 0.06f * sinf(t * 4.5f + c->bob[i]);
        push_sprite_rot(b, sp, c->x[i], gy, base_sz * pulse, base_sz * pulse, rot, 1, 1, 1, 1, 0.0f);
    }
}

static void draw_pickup_glows_soa(DrawBatch *b, const mu_sprite_rect *sp_glow, const PickupCols *c,
                                  float sz, float r, float g, float bl, float mul, float t) {
    uint32_t n = *c->count;
    for (uint32_t i = 0; i < n; i++) {
        float gy = c->y[i] + sinf(c->bob[i]) * 4.0f;
        float ga = (0.24f + 0.10f * sinf(t * 3.8f + c->bob[i])) * mul;
        push_sprite(b, sp_glow, c->x[i], gy, sz, sz, r, g, bl, ga, 0.0f);
    }
}

MU_INLINE void display_extent(Gpu *g, GpuInfo info, uint32_t *out_w, uint32_t *out_h, SurfaceTransform *out_tf) {
    SurfaceTransform tf = frame_transform(g);
    bool swap_axes = (tf == TRANSFORM_ROTATE_90 || tf == TRANSFORM_ROTATE_270);
    *out_w = swap_axes ? info.height : info.width;
    *out_h = swap_axes ? info.width  : info.height;
    if (out_tf) *out_tf = tf;
}

static void draw_frame(AndroidApp *app, GpuRes *res, GameWorld *w, const UiLayout *ui) {
    Gpu *g = app->gpu;
#ifdef MUGFX_DIAGNOSTICS
    static int perf_mode = -1;
    if (perf_mode < 0) {
        char pb[PROP_VALUE_MAX] = "";
        __system_property_get("debug.bounce.perf", pb);
        perf_mode = atoi(pb);
    }
#else
    const int perf_mode = 0;
#endif
    GpuInfo info = gpu_info(g);
    ensure_swap_pipes(g, res, frame_format(g));
    uint32_t disp_w = 0u, disp_h = 0u;
    SurfaceTransform tf = TRANSFORM_IDENTITY;
    display_extent(g, info, &disp_w, &disp_h, &tf);

    float alpha = (w->mode == MODE_PLAYING) ? clampf(w->sim_accum * SIM_HZ, 0.0f, 1.0f) : 1.0f;
    float rbx = (fabsf(w->bx - w->prev_bx) < LOGICAL_W * 0.5f) ? lerpf(w->prev_bx, w->bx, alpha) : w->bx;
    float rby = lerpf(w->prev_by, w->by, alpha);
    float rcam_y = lerpf(w->prev_camera_y, w->camera_y, alpha);

    uint32_t slot = app->frames % 3u;
    uint8_t *base = res->frame_ptrs[slot];
    size_t   ubo_sz = 256u;
    size_t   sp_off = ubo_sz;
    size_t   bl_off = sp_off + MAX_SPRITE_VERTS * sizeof(SpriteVert);

    FrameData *fd = (FrameData *)base;
    memset(fd, 0, sizeof *fd);
    eval_sky_palette(fmaxf(0.0f, -rcam_y / 10.0f), fd);
    bool petals_on = save_petals(&w->save);
    float night_mask = fd->night[0];
    fd->params[0] = w->time;
    fd->view[0]   = LOGICAL_W;
    fd->view[1]   = w->logical_h;
    fd->view[2]   = rcam_y;
    fd->view[3]   = w->shake_y;
    fd->screen[0] = (float)disp_w;
    fd->screen[1] = (float)disp_h;
    fd->screen[2] = w->scale;
    fd->screen[3] = w->flash;

    SpriteVert *sv = (SpriteVert *)(base + sp_off);
    BlobVert   *bv = (BlobVert   *)(base + bl_off);
    DrawBatch   batch_world     = { .verts = sv, .cap = MAX_SPRITE_VERTS };
    uint32_t    world_pre_start = 0;

    const Assets *as = &res->assets;
    const mu_sprite_rect *sp_solid_a = spr_rect(as, SPR_SOLID_A);
    const mu_sprite_rect *sp_solid_b = spr_rect(as, SPR_SOLID_B);
    const mu_sprite_rect *sp_moving  = spr_rect(as, SPR_MOVING);
    const mu_sprite_rect *sp_crumble = spr_rect(as, SPR_CRUMBLE);
    const mu_sprite_rect *sp_spring  = spr_rect(as, SPR_SPRING);
    const mu_sprite_rect *sp_bell    = spr_rect(as, SPR_PLAT_BELL);
    const mu_sprite_rect *sp_conveyor = spr_rect(as, SPR_PLAT_CONVEYOR);
    const mu_sprite_rect *sp_wind    = spr_rect(as, SPR_PLAT_WIND);
    const mu_sprite_rect *sp_warp    = spr_rect(as, SPR_PLAT_WARP);
    const mu_sprite_rect *sp_glass_a = spr_rect(as, SPR_PLAT_GLASS_A);
    const mu_sprite_rect *sp_glass_b = spr_rect(as, SPR_PLAT_GLASS_B);
    const mu_sprite_rect *sp_mon_slime   = spr_rect(as, SPR_MON_SLIME);
    const mu_sprite_rect *sp_mon_urchin  = spr_rect(as, SPR_MON_URCHIN);
    const mu_sprite_rect *sp_mon_swooper = spr_rect(as, SPR_MON_SWOOPER);
    const mu_sprite_rect *sp_mon_bomber  = spr_rect(as, SPR_MON_BOMBER);
    const mu_sprite_rect *sp_mon_charger = spr_rect(as, SPR_MON_CHARGER);
    const mu_sprite_rect *sp_coil    = spr_rect(as, SPR_COIL);
    const mu_sprite_rect *sp_scap    = spr_rect(as, SPR_SCAP);
    const mu_sprite_rect *sp_sprout  = spr_rect(as, SPR_SPROUT);
    const mu_sprite_rect *sp_gem     = spr_rect(as, SPR_GEM);
    const mu_sprite_rect *sp_chili   = spr_rect(as, SPR_CHILI);
    const mu_sprite_rect *sp_pshield = spr_rect(as, SPR_PSHIELD);
    const mu_sprite_rect *sp_bubble  = spr_rect(as, SPR_BUBBLE);
    const mu_sprite_rect *sp_heart   = spr_rect(as, SPR_HEART);
    const mu_sprite_rect *sp_heart0  = spr_rect(as, SPR_HEART0);
    const mu_sprite_rect *sp_glow    = spr_rect(as, SPR_GLOW);
    const mu_sprite_rect *sp_puff    = spr_rect(as, SPR_PUFF);
    const mu_sprite_rect *sp_spark   = spr_rect(as, SPR_SPARK);
    const mu_sprite_rect *sp_ring    = spr_rect(as, SPR_RING);
    const mu_sprite_rect *sp_shards[2] = { spr_rect(as, SPR_SHARD_A), spr_rect(as, SPR_SHARD_B) };
    const mu_sprite_rect *sp_snow    = spr_rect(as, SPR_PLAT_SNOW);
    const mu_sprite_rect *sp_frost   = spr_rect(as, SPR_PLAT_FROST);
    const mu_sprite_rect *sp_phase   = spr_rect(as, SPR_PLAT_PHASE);
    const mu_sprite_rect *sp_phase_g = spr_rect(as, SPR_PLAT_PHASE_GHOST);
    const mu_sprite_rect *sp_elev    = spr_rect(as, SPR_PLAT_ELEV);
    const mu_sprite_rect *sp_crystal = spr_rect(as, SPR_PLAT_CRYSTAL);
    const mu_sprite_rect *sp_bumper  = spr_rect(as, SPR_STAR_BUMPER);
    const mu_sprite_rect *sp_magnet  = spr_rect(as, SPR_MAGNET);
    const mu_sprite_rect *sp_coin    = spr_rect(as, SPR_COIN);
    const mu_sprite_rect *sp_giant   = spr_rect(as, SPR_PICKUP_GIANT);
    const mu_sprite_rect *sp_hazard  = spr_rect(as, SPR_HAZARD_SHARD);
    const mu_sprite_rect *sp_btn_l   = spr_rect(as, SPR_ICO_BTN_L);
    const mu_sprite_rect *sp_btn_r   = spr_rect(as, SPR_ICO_BTN_R);
    const mu_sprite_rect *sp_blossom_a   = spr_rect(as, SPR_PLAT_BLOSSOM);
    const mu_sprite_rect *sp_blossom_b   = spr_rect(as, SPR_PLAT_BLOSSOM_B);
    const mu_sprite_rect *sp_rainy_a     = spr_rect(as, SPR_PLAT_RAINY_A);
    const mu_sprite_rect *sp_rainy_b     = spr_rect(as, SPR_PLAT_RAINY_B);
    const mu_sprite_rect *sp_monsoon_a   = spr_rect(as, SPR_PLAT_MONSOON);
    const mu_sprite_rect *sp_monsoon_b   = spr_rect(as, SPR_PLAT_CANOPY);
    const mu_sprite_rect *sp_desert_a    = spr_rect(as, SPR_PLAT_DESERT);
    const mu_sprite_rect *sp_desert_b    = spr_rect(as, SPR_PLAT_DESERT_B);
    const mu_sprite_rect *sp_sunflower_a = spr_rect(as, SPR_PLAT_SUNFLOWER_A);
    const mu_sprite_rect *sp_sunflower_b = spr_rect(as, SPR_PLAT_SUNFLOWER_B);
    const mu_sprite_rect *sp_bamboo_a    = spr_rect(as, SPR_PLAT_BAMBOO_A);
    const mu_sprite_rect *sp_bamboo_b    = spr_rect(as, SPR_PLAT_BAMBOO_B);
    const mu_sprite_rect *sp_lav_a       = spr_rect(as, SPR_PLAT_LAV_A);
    const mu_sprite_rect *sp_lav_b       = spr_rect(as, SPR_PLAT_LAV_B);
    const mu_sprite_rect *sp_coral_a     = spr_rect(as, SPR_PLAT_CORAL_A);
    const mu_sprite_rect *sp_coral_b     = spr_rect(as, SPR_PLAT_CORAL_B);
    const mu_sprite_rect *sp_autumn_a    = spr_rect(as, SPR_PLAT_AUTUMN);
    const mu_sprite_rect *sp_autumn_b    = spr_rect(as, SPR_PLAT_AUTUMN_B);
    const mu_sprite_rect *sp_lantern_a   = spr_rect(as, SPR_PLAT_LANTERN_A);
    const mu_sprite_rect *sp_lantern_b   = spr_rect(as, SPR_PLAT_LANTERN_B);
    const mu_sprite_rect *sp_cavern_a    = spr_rect(as, SPR_PLAT_CAVERN_A);
    const mu_sprite_rect *sp_cavern_b    = spr_rect(as, SPR_PLAT_CAVERN_B);
    const mu_sprite_rect *sp_candy_a     = spr_rect(as, SPR_PLAT_CANDY_A);
    const mu_sprite_rect *sp_candy_b     = spr_rect(as, SPR_PLAT_CANDY_B);
    const mu_sprite_rect *sp_ember_a     = spr_rect(as, SPR_PLAT_EMBER_A);
    const mu_sprite_rect *sp_ember_b     = spr_rect(as, SPR_PLAT_EMBER_B);
    const mu_sprite_rect *sp_shrine_a    = spr_rect(as, SPR_PLAT_SHRINE_A);
    const mu_sprite_rect *sp_shrine_b    = spr_rect(as, SPR_PLAT_SHRINE_B);
    const mu_sprite_rect *sp_celest_a    = spr_rect(as, SPR_PLAT_CELESTIAL);
    const mu_sprite_rect *sp_bud_c       = spr_rect(as, SPR_PLAT_BUD_CLOSED);
    const mu_sprite_rect *sp_bud_o       = spr_rect(as, SPR_PLAT_BUD_OPEN);
    const mu_sprite_rect *sp_rainbow     = spr_rect(as, SPR_PLAT_RAINBOW);
    const mu_sprite_rect *sp_candyw_a    = spr_rect(as, SPR_PLAT_CANDYW_A);
    const mu_sprite_rect *sp_candyw_b    = spr_rect(as, SPR_PLAT_CANDYW_B);
    const mu_sprite_rect *sp_underw_a    = spr_rect(as, SPR_PLAT_UNDERWATER_A);
    const mu_sprite_rect *sp_underw_b    = spr_rect(as, SPR_PLAT_UNDERWATER_B);
    const mu_sprite_rect *sp_cotton_a    = spr_rect(as, SPR_PLAT_COTTON_A);
    const mu_sprite_rect *sp_cotton_b    = spr_rect(as, SPR_PLAT_COTTON_B);
    const mu_sprite_rect *sp_noct_a      = spr_rect(as, SPR_PLAT_NOCTURNE_A);
    const mu_sprite_rect *sp_noct_b      = spr_rect(as, SPR_PLAT_NOCTURNE_B);
    const mu_sprite_rect *sp_tower_a     = spr_rect(as, SPR_NIGHT_TOWER_A);
    const mu_sprite_rect *sp_tower_b     = spr_rect(as, SPR_NIGHT_TOWER_B);
    const mu_sprite_rect *sp_lamp        = spr_rect(as, SPR_NIGHT_LAMP);
    const mu_sprite_rect *sp_firefly     = spr_rect(as, SPR_NIGHT_FIREFLY);
    const mu_sprite_rect *sp_petal       = spr_rect(as, SPR_NIGHT_PETAL);
    const mu_sprite_rect *sp_cage        = spr_rect(as, SPR_BIRD_CAGE);
    static const SpriteId bird_spr_ids[BIRD_COLOR_COUNT] = {
        SPR_SONGBIRD, SPR_SONGBIRD_GOLD, SPR_SONGBIRD_ROSE, SPR_SONGBIRD_MINT,
        SPR_SONGBIRD_VIOLET, SPR_SONGBIRD_CORAL, SPR_SONGBIRD_SNOW, SPR_SONGBIRD_MIDNIGHT,
        SPR_CRITTER_BUNNY, SPR_CRITTER_KITTY, SPR_CRITTER_PUPPY, SPR_CRITTER_PANDA,
        SPR_CRITTER_FOX, SPR_CRITTER_FROG, SPR_CRITTER_OWL, SPR_CRITTER_STAR,
        SPR_CRITTER_PENGUIN, SPR_CRITTER_KOALA, SPR_CRITTER_BEAR, SPR_CRITTER_DUCK,
        SPR_CRITTER_AXOLOTL, SPR_CRITTER_UNICORN, SPR_CRITTER_FAIRY, SPR_CRITTER_ASTRONAUT,
    };
    const mu_sprite_rect *sp_bird[BIRD_COLOR_COUNT];
    for (uint32_t bvi = 0; bvi < BIRD_COLOR_COUNT; bvi++) sp_bird[bvi] = spr_rect(as, bird_spr_ids[bvi]);
    const mu_sprite_rect *sp_chaser      = spr_rect(as, SPR_ENEMY_CHASER);
    const mu_sprite_rect *sp_umb         = spr_rect(as, SPR_PICKUP_UMBRELLA);
    const mu_sprite_rect *sp_umb_open    = spr_rect(as, SPR_UMBRELLA_OPEN);
    const mu_sprite_rect *sp_clover      = spr_rect(as, SPR_PICKUP_CLOVER);
    const mu_sprite_rect *sp_note_up     = spr_rect(as, SPR_PICKUP_NOTE_UP);
    const mu_sprite_rect *sp_note_down   = spr_rect(as, SPR_PICKUP_NOTE_DOWN);
    const mu_sprite_rect *sp_chest       = spr_rect(as, SPR_CHEST);
    const mu_sprite_rect *sp_portal      = spr_rect(as, SPR_PORTAL);
    const mu_sprite_rect *sp_gust        = spr_rect(as, SPR_GUST);
    const mu_sprite_rect *sp_moon        = spr_rect(as, SPR_MOON);
    const mu_sprite_rect *sp_shroom_a    = spr_rect(as, SPR_PLAT_SHROOM_A);
    const mu_sprite_rect *sp_shroom_b    = spr_rect(as, SPR_PLAT_SHROOM_B);
    const mu_sprite_rect *sp_bg_far      = spr_rect(as, SPR_BG_SHROOM_FAR);
    const mu_sprite_rect *sp_bg_hero     = spr_rect(as, SPR_BG_SHROOM_HERO);
    const mu_sprite_rect *sp_deco_shroom = spr_rect(as, SPR_DECO_SHROOM);
    const mu_sprite_rect *sp_deco_fern   = spr_rect(as, SPR_DECO_FERN);

    // 1. Homogeneous Platform Tables
    bool wrap_on = save_wrap(&w->save);
    PlatCols sc = cols_solid(&w->solid);
    uint32_t solid_lim = (w->mode == MODE_START) ? MU_MIN(1u, w->solid.count) : w->solid.count;
    const mu_sprite_rect *solid_sp[60] = {
        [0]  = sp_solid_a,    [1]  = sp_solid_b,
        [2]  = sp_snow,       [3]  = sp_frost,      [4]  = sp_phase,      [5]  = sp_crystal,
        [6]  = sp_conveyor,   [7]  = sp_wind,       [8]  = sp_warp,       [9]  = sp_glass_a,
        [10] = sp_blossom_a,  [11] = sp_blossom_b,
        [12] = sp_solid_a,    [13] = sp_solid_b,
        [14] = sp_rainy_a,    [15] = sp_rainy_b,
        [16] = sp_monsoon_a,  [17] = sp_monsoon_b,
        [18] = sp_desert_a,   [19] = sp_desert_b,
        [20] = sp_sunflower_a,[21] = sp_sunflower_b,
        [22] = sp_bamboo_a,   [23] = sp_bamboo_b,
        [24] = sp_lav_a,      [25] = sp_lav_b,
        [26] = sp_coral_a,    [27] = sp_coral_b,
        [28] = sp_autumn_a,   [29] = sp_autumn_b,
        [30] = sp_lantern_a,  [31] = sp_lantern_b,
        [32] = sp_cavern_a,   [33] = sp_cavern_b,
        [34] = sp_candy_a,    [35] = sp_candy_b,
        [36] = sp_snow,       [37] = sp_snow,
        [38] = sp_ember_a,    [39] = sp_ember_b,
        [40] = sp_shrine_a,   [41] = sp_shrine_b,
        [42] = sp_celest_a,   [43] = sp_crystal,
        [44] = sp_bud_c,      [45] = sp_bud_o,      [46] = sp_rainbow,    [47] = sp_glass_b,
        [48] = sp_candyw_a,   [49] = sp_candyw_b,
        [50] = sp_underw_a,   [51] = sp_underw_b,
        [52] = sp_cotton_a,   [53] = sp_cotton_b,
        [54] = sp_solid_a,    [55] = sp_solid_a,
        [56] = sp_noct_a,     [57] = sp_noct_b,
        [58] = sp_shroom_a,   [59] = sp_shroom_b,
    };
    /* Mushroom Hollow: a slow parallax grove behind the climb. The far
       strip repeats gently; a giant landmark every 780px gives the biome a
       readable silhouette without a wall of overdraw. */
    int bg_theme = theme_at_m(fmaxf(0.0f, -rcam_y * 0.1f));
    if (bg_theme == MUSHROOM_THEME) {
        float far_start = fmodf(-MUSHROOM_FAR_PARALLAX * rcam_y, MUSHROOM_FAR_GAP);
        if (far_start < 0.0f) far_start += MUSHROOM_FAR_GAP;
        for (int k = -1; k <= 2; k++) {
            float sy = far_start + (float)k * MUSHROOM_FAR_GAP;
            push_sprite(&batch_world, sp_bg_far,
                        LOGICAL_W * 0.5f, rcam_y + sy,
                        MUSHROOM_FAR_TILE_W, MUSHROOM_FAR_TILE_H,
                        1.0f, 1.0f, 1.0f, MUSHROOM_FAR_ALPHA, 0.0f);
        }
        float hero_start = fmodf(-MUSHROOM_HERO_PARALLAX * rcam_y + MUSHROOM_HERO_OFFSET, MUSHROOM_HERO_GAP);
        if (hero_start < 0.0f) hero_start += MUSHROOM_HERO_GAP;
        for (int k = -1; k <= 1; k++) {
            float sy = hero_start + (float)k * MUSHROOM_HERO_GAP;
            /* Frame the center lane: landmarks alternate left/right so the
               menu hero and the climb path stay clear. */
            float hx = LOGICAL_W * ((k & 1) ? MUSHROOM_HERO_X_RIGHT : MUSHROOM_HERO_X_LEFT);
            push_sprite(&batch_world, sp_bg_hero,
                        hx, rcam_y + sy,
                        MUSHROOM_HERO_W, MUSHROOM_HERO_H,
                        1.0f, 1.0f, 1.0f, MUSHROOM_HERO_ALPHA, 0.0f);
        }
    }

    /* Midnight skyline: dark lantern towers sit behind every platform and
       scroll with the world, so the night biome reads as a place you climb
       through rather than a tinted skybox. */
    if (night_mask > NIGHT_MIN_VISIBLE) {
        for (uint32_t ti = 0; ti < w->towers.count; ti++) {
            float ty = w->towers.y[ti];
            float th = w->towers.h[ti];
            if (ty - th > rcam_y + w->logical_h + NIGHT_CULL_AHEAD || ty < rcam_y - NIGHT_CULL_BEHIND) continue;
            uint8_t tv = w->towers.variant[ti];
            const mu_sprite_rect *tsp = (tv & 1u) ? sp_tower_b : sp_tower_a;
            float tw = w->towers.w[ti] * ((tv & 0x80u) ? -1.0f : 1.0f);
            push_sprite(&batch_world, tsp, w->towers.x[ti], ty, tw, th,
                        0.86f, 0.90f, 1.0f, 0.92f, 0.0f);
        }
    }
    float ph_scale_d = 1.0f / (1.0f + (float)ascension_at_m(w->max_height * 0.1f) * 0.07f);
    for (uint32_t i = 0; i < solid_lim; i++) {
        if (w->solid.variant[i] == 4u && w->solid.phase[i] >= 2.05f * ph_scale_d) continue; /* phase ghost: gone */
        float py = w->solid.y[i] + w->solid.dip[i];
        float flex = clampf(w->solid.dip[i] * 0.0065f, -0.05f, 0.09f);
        float alpha = 1.0f;
        const mu_sprite_rect *ssp = solid_sp[w->solid.variant[i] < 60u ? w->solid.variant[i] : 0u];
        if (w->solid.variant[i] == 4u) {
            if (w->solid.phase[i] >= 1.6f * ph_scale_d) { /* shimmer telegraph */
                alpha = 0.45f + 0.30f * sinf(w->time * 26.0f);
                ssp = sp_phase_g;
            }
        }
        push_sprite_rot(&batch_world, ssp,
                        w->solid.x[i] + w->solid.w[i] * 0.5f, py,
                        (w->solid.w[i] + 14.0f) * (1.0f + flex), 34.0f * (1.0f - flex * 0.7f),
                        w->solid.tilt[i], 1, 1, 1, alpha, w->solid.hit_flash[i] * 0.55f);
        if (w->solid.variant[i] == 58u || w->solid.variant[i] == 59u) {
            int hsh = (int)(w->solid.x[i] * 0.37f) ^ (int)(w->solid.y[i] * 0.17f);
            if (hsh & 1) {
                float dx = ((hsh & 2) ? 0.24f : 0.76f) * w->solid.w[i];
                bool cap = (hsh & 4) != 0;
                push_sprite(&batch_world, cap ? sp_deco_shroom : sp_deco_fern,
                            w->solid.x[i] + dx, py + 1.0f,
                            cap ? MUSHROOM_CAP_W : MUSHROOM_FERN_W,
                            cap ? MUSHROOM_CAP_H : MUSHROOM_FERN_H,
                            1.0f, 1.0f, 1.0f, alpha * MUSHROOM_DECO_ALPHA, 0.0f);
            }
        }
    }
    if (w->mode != MODE_START) {
        PlatCols mc = cols_moving(&w->moving);
        PlatCols cc = cols_crumble(&w->crumble);
        draw_plat_sprites_soa(&batch_world, sp_moving,  &mc,  31.0f, w->moving.count);
        draw_plat_sprites_soa(&batch_world, sp_crumble, &cc,  33.0f, w->crumble.count);
        for (uint32_t i = 0; i < w->spring.count; i++) {
            const mu_sprite_rect *sp_s = (w->spring.variant[i] == 1u) ? sp_bell : sp_spring;
            push_sprite_rot(&batch_world, sp_s,
                            w->spring.x[i] + w->spring.w[i] * 0.5f, w->spring.y[i] + w->spring.dip[i],
                            w->spring.w[i] + 14.0f, 34.0f,
                            w->spring.tilt[i], 1.0f, 1.0f, 1.0f, 1.0f, w->spring.hit_flash[i] * 0.55f);
        }
        {
            PlatCols ec = cols_elev(&w->elev);
            draw_plat_sprites_soa(&batch_world, sp_elev, &ec, 30.0f, w->elev.count);
            float flip_scale_d = 1.0f / (1.0f + (float)ascension_at_m(w->max_height * 0.1f) * 0.06f);
            for (uint32_t i = 0; i < w->flip.count; i++) {
                bool hazard = w->flip.phase[i] >= 2.9f * flip_scale_d;
                bool warn   = !hazard && w->flip.phase[i] >= 2.4f * flip_scale_d;
                float fa = warn ? (0.5f + 0.5f * fabsf(sinf(w->time * 18.0f))) : 1.0f;
                push_sprite_rot(&batch_world, hazard ? sp_phase_g : sp_crystal,
                                w->flip.x[i] + w->flip.w[i] * 0.5f, w->flip.base_y[i] + w->flip.dip[i],
                                w->flip.w[i] + 14.0f, 34.0f,
                                w->flip.tilt[i], hazard ? 1.0f : 1.0f, hazard ? 0.35f : 1.0f, hazard ? 0.45f : 1.0f, fa, w->flip.hit_flash[i] * 0.55f);
            }
        }
        for (uint32_t i = 0; i < w->spring.count; i++) {
            float py   = w->spring.y[i] + w->spring.dip[i];
            float ph_s = 1.0f - w->spring.anim[i];
            float ext  = (w->spring.anim[i] > 0.0f)
                ? fmaxf(0.55f, 1.0f + sinf(ph_s * 12.56637f) * expf(-ph_s * 2.5f) * 1.45f)
                : 1.0f;
            float coil_h = 13.0f * ext;
            float cx_p   = w->spring.x[i] + w->spring.w[i] * 0.5f;
            float sn_p   = sinf(w->spring.tilt[i]), cs_p = cosf(w->spring.tilt[i]);
            float base_x = cx_p + sn_p * 1.0f, base_y = py - cs_p * 1.0f;
            float cap_x  = base_x + sn_p * (coil_h - 1.5f), cap_y = base_y - cs_p * (coil_h - 1.5f);
            float cap_w  = 28.0f * clampf(1.0f + (1.0f - ext) * 0.14f, 0.86f, 1.12f);
            push_sprite_rot(&batch_world, sp_coil, base_x, base_y, 22.0f, coil_h, w->spring.tilt[i], 1, 1, 1, 1, w->spring.hit_flash[i] * 0.4f);
            push_sprite_rot(&batch_world, sp_scap, cap_x,  cap_y,  cap_w, 9.5f,   w->spring.tilt[i], 1, 1, 1, 1, w->spring.hit_flash[i] * 0.6f);
        }
    }

    if (w->mode != MODE_GAMEOVER) {
        draw_plat_shadows_soa(&batch_world, sp_glow, sc.x, sc.y, sc.w, sc.dip, sc.tilt, solid_lim, rbx, rby, wrap_on);
        if (w->mode != MODE_START) {
            draw_plat_shadows_soa(&batch_world, sp_glow, w->moving.x,  w->moving.y,  w->moving.w,  w->moving.dip,  w->moving.tilt,  w->moving.count,  rbx, rby, wrap_on);
            draw_plat_shadows_soa(&batch_world, sp_glow, w->spring.x,  w->spring.y,  w->spring.w,  w->spring.dip,  w->spring.tilt,  w->spring.count,  rbx, rby, wrap_on);
            draw_plat_shadows_soa(&batch_world, sp_glow, w->crumble.x, w->crumble.y, w->crumble.w, w->crumble.dip, w->crumble.tilt, w->crumble.count, rbx, rby, wrap_on);
            draw_plat_shadows_soa(&batch_world, sp_glow, w->elev.x, w->elev.y, w->elev.w, w->elev.dip, w->elev.tilt, w->elev.count, rbx, rby, wrap_on);
            draw_plat_shadows_soa(&batch_world, sp_glow, w->flip.x, w->flip.base_y, w->flip.w, w->flip.dip, w->flip.tilt, w->flip.count, rbx, rby, wrap_on);
        }
    }

    /* Garden lampposts line the Midnight Garden climb: every other solid
       ledge carries a small moonlit post with a warm hanging lantern. The
       body is drawn here (behind the hero); its halo and route light are
       added in the additive pass below. */
    if (night_mask > 0.01f) {
        for (uint32_t pi = 0; pi < w->solid.count; pi++) {
            if (w->solid.variant[pi] == 4u) continue;
            float py0 = w->solid.y[pi];
            float px  = w->solid.x[pi] + w->solid.w[pi] * 0.5f;
            float py  = py0 + w->solid.dip[pi];
            if (py < rcam_y - 130.0f || py > rcam_y + w->logical_h + 90.0f) continue;
            int hsh = (int)(py0 * 0.173f) ^ (int)(px * 0.371f);
            if ((hsh & 1) == 0) continue;
            float side   = (hsh & 2) ? 1.0f : -1.0f;
            float post_x = px + side * (w->solid.w[pi] * 0.5f - 16.0f);
            push_sprite(&batch_world, sp_lamp, post_x, py + 1.0f,
                        -38.0f * side, 72.0f, 1.0f, 1.0f, 1.0f, 0.97f, 0.0f);
        }
    }

    // 2. Homogeneous Pickup Tables
    if (w->mode != MODE_START) {
        PickupCols gc = cols_gems(&w->gems);       draw_pickups_soa(&batch_world, sp_gem,     &gc, 24.0f, w->time);
        PickupCols cc = cols_power(&w->chilis);    draw_pickups_soa(&batch_world, sp_chili,   &cc, 27.0f, w->time);
        PickupCols shc = cols_power(&w->shields);  draw_pickups_soa(&batch_world, sp_pshield, &shc, 27.0f, w->time);
        PickupCols hc = cols_power(&w->hearts);    draw_pickups_soa(&batch_world, sp_heart,   &hc, 27.0f, w->time);
        PickupCols mgc = cols_power(&w->magnets);  draw_pickups_soa(&batch_world, sp_magnet,  &mgc, 27.0f, w->time);
        PickupCols conc = cols_power(&w->coins_tbl); draw_pickups_soa(&batch_world, sp_coin, &conc, 24.0f, w->time);
        PickupCols bpc = cols_power(&w->bumps);    draw_pickups_soa(&batch_world, sp_bumper,  &bpc, 42.0f, w->time);
        PickupCols chtc = cols_power(&w->chests);  draw_pickups_soa(&batch_world, sp_chest,   &chtc, 34.0f, w->time);
        PickupCols potc = cols_power(&w->portals); draw_pickups_soa(&batch_world, sp_portal,  &potc, 44.0f, w->time);
        PickupCols moonc = cols_power(&w->moons);  draw_pickups_soa(&batch_world, sp_moon,    &moonc, 30.0f, w->time);
        PickupCols gntc = cols_power(&w->giants);  draw_pickups_soa(&batch_world, sp_giant,   &gntc, 30.0f, w->time);
        /* Caged songbird preview: draw the bird first, then the cage bars over it. */
        for (uint32_t i = 0; i < w->cages.count; i++) {
            float gy    = w->cages.y[i] + sinf(w->cages.bob[i]) * 4.0f;
            float rot   = sinf(w->time * 2.2f + w->cages.bob[i]) * 0.18f;
            float pulse = 1.0f + 0.06f * sinf(w->time * 4.5f + w->cages.bob[i]);
            float d     = 5.2f * pulse;
            uint8_t bv  = bird_variant_for(w->cages.x[i], w->cages.y[i]);
            push_sprite_rot(&batch_world, sp_bird[bv],
                            w->cages.x[i] - sinf(rot) * d, gy + cosf(rot) * d,
                            22.0f * pulse, 20.0f * pulse, rot, 1, 1, 1, 1.0f, 0.0f);
        }
        PickupCols cagc = cols_power(&w->cages);   draw_pickups_soa(&batch_world, sp_cage,    &cagc, 38.0f, w->time);
        PickupCols umbc = cols_power(&w->umbrellas); draw_pickups_soa(&batch_world, sp_umb,   &umbc, 30.0f, w->time);
        PickupCols clvc = cols_power(&w->clovers); draw_pickups_soa(&batch_world, sp_clover,  &clvc, 28.0f, w->time);
        PickupCols nuc = cols_power(&w->notes_up);   draw_pickups_soa(&batch_world, sp_note_up,   &nuc, 26.0f, w->time);
        PickupCols ndc = cols_power(&w->notes_down); draw_pickups_soa(&batch_world, sp_note_down, &ndc, 26.0f, w->time);
        for (uint32_t i = 0; i < w->birds.count; i++) {
            float flap = 1.0f + 0.16f * sinf(w->time * 24.0f + (float)i);
            push_sprite_rot(&batch_world, sp_bird[w->birds.variant[i]], w->birds.x[i], w->birds.y[i],
                            30.0f, 26.0f * flap,
                            (w->birds.vx[i] < 0.0f) ? -0.15f : 0.15f, 1, 1, 1, 1.0f, 0.0f);
        }
        if (w->chaser_active) {
            float flap = 1.0f + 0.14f * sinf(w->time * 18.0f);
            float wob  = sinf(w->time * 8.0f) * 0.16f;
            float aura = 48.0f + 6.0f * sinf(w->time * 10.0f);
            push_sprite_rot(&batch_world, sp_puff, w->chaser_x, w->chaser_y,
                            aura, aura, w->time * 2.0f, 0.95f, 0.24f, 0.46f, 0.42f, 0.0f);
            push_sprite_rot(&batch_world, sp_chaser, w->chaser_x, w->chaser_y,
                            50.0f, 46.0f * flap, wob, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f);
        }
        /* Monsters: Patrol Slime, Spiky Urchin, Sky Swooper, Spore Bomber, Horned Charger */
        for (uint32_t i = 0; i < w->monsters.count; i++) {
            float mx = w->monsters.x[i], my = w->monsters.y[i];
            uint8_t k = w->monsters.kind[i];
            if (k == MON_PATROL) {
                float sq = 1.0f + 0.12f * sinf(w->monsters.phase[i] * 2.0f);
                push_sprite(&batch_world, sp_puff, mx, my + 4.0f, 34.0f, 24.0f, 0.95f, 0.25f, 0.45f, 0.30f, 0.0f);
                push_sprite_rot(&batch_world, sp_mon_slime, mx, my,
                                36.0f * sq, 34.0f / sq, (w->monsters.vx[i] < 0.0f ? -0.10f : 0.10f),
                                1.0f, 1.0f, 1.0f, 1.0f, 0.0f);
            } else if (k == MON_URCHIN) {
                float rot = w->time * 2.2f + (float)i;
                push_sprite(&batch_world, sp_ring, mx, my, 40.0f, 40.0f, 1.0f, 0.35f, 0.65f, 0.55f, 0.0f);
                push_sprite_rot(&batch_world, sp_mon_urchin, mx, my, 36.0f, 36.0f, rot, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f);
            } else if (k == MON_SWOOPER) {
                float flap = 1.0f + 0.16f * sinf(w->time * 20.0f + (float)i);
                push_sprite(&batch_world, sp_puff, mx, my, 36.0f, 30.0f, 0.45f, 0.72f, 1.0f, 0.28f, 0.0f);
                push_sprite_rot(&batch_world, sp_mon_swooper, mx, my,
                                40.0f, 36.0f * flap, (w->monsters.vx[i] < 0.0f ? -0.16f : 0.16f),
                                1.0f, 1.0f, 1.0f, 1.0f, 0.0f);
            } else if (k == MON_BOMBER) {
                bool puffed = (w->monsters.phase[i] >= 2.2f);
                bool warn   = (!puffed && w->monsters.phase[i] >= 1.75f);
                float sc    = puffed ? 1.38f : (warn ? (1.0f + 0.12f * sinf(w->time * 28.0f)) : 1.0f);
                if (puffed || warn) {
                    push_sprite(&batch_world, sp_ring, mx, my, 44.0f * sc, 44.0f * sc,
                                1.0f, puffed ? 0.32f : 0.75f, 0.22f, puffed ? 0.85f : 0.65f, 0.0f);
                }
                push_sprite_rot(&batch_world, sp_mon_bomber, mx, my, 36.0f * sc, 36.0f * sc,
                                sinf(w->time * 4.0f + (float)i) * 0.08f, 1.0f, puffed ? 0.75f : 1.0f, puffed ? 0.72f : 1.0f, 1.0f, 0.0f);
            } else { /* MON_CHARGER */
                bool tele = (w->monsters.phase[i] < 0.95f);
                float jx = tele ? sinf(w->time * 42.0f) * 2.5f : 0.0f;
                if (tele) {
                    push_sprite(&batch_world, sp_ring, mx, my, 44.0f, 44.0f, 1.0f, 0.35f, 0.28f, 0.75f, 0.0f);
                }
                push_sprite_rot(&batch_world, sp_mon_charger, mx + jx, my,
                                40.0f, 36.0f, (w->monsters.vx[i] < 0.0f ? -0.12f : 0.12f),
                                1.0f, 1.0f, 1.0f, 1.0f, 0.0f);
            }
        }
        /* Focus Runes (1->2->3) & Crystal Switches */
        for (uint32_t i = 0; i < w->runes.count; i++) {
            float rx = w->runes.x[i], ry = w->runes.y[i] + sinf(w->runes.bob[i]) * 4.0f;
            if (w->runes.kind[i] == RUNE_SWITCH) {
                float pulse = 36.0f + 5.0f * sinf(w->time * 6.0f);
                push_sprite(&batch_world, sp_ring, rx, ry, pulse, pulse, 0.40f, 1.0f, 0.84f, 0.82f, 0.0f);
                push_sprite_rot(&batch_world, sp_bumper, rx, ry, 28.0f, 28.0f, w->time * 2.0f, 0.45f, 1.0f, 0.88f, 1.0f, 0.0f);
                push_text(&batch_world, as, "SW", rx, ry - 5.0f, 10.5f, 1, 0.95f, 1.0f, 0.98f, 1.0f, true);
            } else {
                uint8_t st = w->runes.step[i];
                bool is_next = (st == 1u && w->active_seq_group == 0u) ||
                               (w->active_seq_group == w->runes.group[i] && st == w->active_seq_next);
                float sz = is_next ? (36.0f + 5.0f * sinf(w->time * 8.0f)) : 28.0f;
                float al = is_next ? 0.95f : 0.55f;
                float rr = (st == 1u) ? 0.42f : (st == 2u ? 1.0f : 0.95f);
                float rg = (st == 1u) ? 0.92f : (st == 2u ? 0.86f : 0.48f);
                float rb = (st == 1u) ? 1.0f  : (st == 2u ? 0.38f : 1.0f);
                push_sprite(&batch_world, sp_ring, rx, ry, sz, sz, rr, rg, rb, al, 0.0f);
                char nbuf[4];
                snprintf(nbuf, sizeof nbuf, "%u", (unsigned)st);
                push_text(&batch_world, as, nbuf, rx, ry - 6.0f, is_next ? 14.0f : 12.0f, 1, rr, rg, rb, 1.0f, true);
            }
        }
    }

    // 3. Homogeneous Pre-blend Particle Tables (puffs, rings, shards — zero type branch!)
    float puff_dim = 1.0f - 0.62f * night_mask;
    for (uint32_t i = 0; i < w->puffs.count; i++) {
        float t  = clampf(w->puffs.life[i] * w->puffs.inv_max_life[i], 0.0f, 1.0f);
        float sz = w->puffs.size[i] * (1.25f - 0.5f * t);
        push_sprite_rot(&batch_world, sp_puff, w->puffs.x[i], w->puffs.y[i], sz, sz,
                        w->puffs.rot[i], w->puffs.r[i] * puff_dim, w->puffs.g[i] * puff_dim,
                        w->puffs.b[i] * puff_dim, w->puffs.a[i] * t, 0);
    }
    for (uint32_t i = 0; i < w->rings.count; i++) {
        float t = clampf(w->rings.life[i] * w->rings.inv_max_life[i], 0.0f, 1.0f);
        push_sprite(&batch_world, sp_ring, w->rings.x[i], w->rings.y[i], w->rings.size[i], w->rings.size[i],
                    w->rings.r[i], w->rings.g[i], w->rings.b[i], w->rings.a[i] * t * t, 0.0f);
    }
    for (uint32_t i = 0; i < w->shards.count; i++) {
        float t = clampf(w->shards.life[i] * w->shards.inv_max_life[i], 0.0f, 1.0f);
        push_sprite_rot(&batch_world, sp_shards[w->shards.variant[i] & 1u], w->shards.x[i], w->shards.y[i],
                        w->shards.size[i], w->shards.size[i] * 0.85f, w->shards.rot[i], 1, 1, 1, t, 0);
    }
    for (uint32_t i = 0; i < w->hazards.count; i++) {
        if (w->hazards.warn_t[i] > 0.0f) {
            float pulse = 0.5f + 0.5f * sinf(w->time * 22.0f);
            float sz = 26.0f + 10.0f * pulse;
            push_sprite(&batch_world, sp_ring, w->hazards.x[i], w->hazards.y[i], sz, sz, 1.0f, 0.36f, 0.58f, 0.85f * pulse, 0.0f);
            push_sprite(&batch_world, sp_hazard, w->hazards.x[i], w->hazards.y[i], 16.0f, 20.0f, 1.0f, 0.65f, 0.80f, 0.70f, 0.0f);
        } else {
            push_sprite(&batch_world, sp_glow, w->hazards.x[i], w->hazards.y[i], 40.0f, 44.0f, 0.95f, 0.25f, 0.52f, 0.35f, 0.0f);
            push_sprite_rot(&batch_world, sp_hazard, w->hazards.x[i], w->hazards.y[i],
                            26.0f, 32.0f, sinf(w->time * 4.0f + (float)i) * 0.12f, 1, 1, 1, 0.98f, 0);
        }
    }
    if (w->gust_t > 0.0f && w->mode == MODE_PLAYING) {
        push_sprite_rot(&batch_world, sp_gust, rbx - w->gust_dir * 30.0f, rby + 4.0f,
                        54.0f, 32.0f, (w->gust_dir > 0.0f) ? 0.0f : 3.14159f, 1, 1, 1, 0.85f, 0);
    }

    uint32_t world_pre_count = (batch_world.count - world_pre_start) / 4u;
    uint32_t world_add_start = batch_world.count / 4u;

    // 4. Additive glows, ambient motes, speed streaks, hero halo, & sparks
    if (w->mode != MODE_START) {
        PickupCols gc  = cols_gems(&w->gems);      draw_pickup_glows_soa(&batch_world, sp_glow, &gc,  44.0f, 1.0f, 0.82f, 0.34f, 1.00f, w->time);
        PickupCols cc  = cols_power(&w->chilis);   draw_pickup_glows_soa(&batch_world, sp_glow, &cc,  50.0f, 1.0f, 0.45f, 0.22f, 1.25f, w->time);
        PickupCols shc = cols_power(&w->shields);  draw_pickup_glows_soa(&batch_world, sp_glow, &shc, 50.0f, 1.0f, 0.88f, 0.42f, 1.20f, w->time);
        PickupCols hc  = cols_power(&w->hearts);   draw_pickup_glows_soa(&batch_world, sp_glow, &hc,  50.0f, 1.0f, 0.48f, 0.46f, 1.30f, w->time);

        float span_h = w->logical_h + 80.0f;
        float alt_m  = fmaxf(0.0f, -rcam_y / 10.0f);
        float night  = clampf((alt_m - 600.0f) / 450.0f, 0.0f, 1.0f);
        for (int m = 0; m < 12; m++) {
            float seed = (float)m * 1.618f;
            float px   = 22.0f + fmodf((float)m * 97.0f + sinf(w->time * (0.45f + 0.07f * (float)(m & 3)) + seed * 4.0f) * 18.0f + LOGICAL_W, LOGICAL_W - 44.0f);
            float py_r = fmodf(seed * 240.0f + w->time * (8.0f + (float)(m % 3) * 4.0f) - rcam_y * (0.62f + 0.08f * (float)(m & 3)), span_h);
            if (py_r < 0.0f) py_r += span_h;
            float tw = 0.5f + 0.5f * sinf(w->time * (2.2f + (float)(m % 5) * 0.5f) + seed * 9.0f);
            float sz = (6.0f + (float)(m % 3) * 2.2f) * (0.85f + 0.30f * tw);
            push_sprite(&batch_world, sp_glow, px, rcam_y - 40.0f + py_r, sz, sz,
                        1.0f, 0.96f - 0.04f * night, 0.80f - 0.10f * night, (0.12f + 0.16f * night) * tw, 0.0f);
        }
    }
    if (w->mode == MODE_PLAYING && w->vy < -720.0f) {
        float surge  = clampf((-w->vy - 720.0f) / 420.0f, 0.0f, 1.0f);
        float span_h = w->logical_h + 120.0f;
        for (int s = 0; s < 7; s++) {
            float sx   = 28.0f + fmodf((float)s * 137.0f + 43.0f, LOGICAL_W - 56.0f);
            float sy_r = fmodf(w->time * (520.0f + (float)(s % 3) * 140.0f) + (float)s * 173.0f - rcam_y * 0.85f, span_h);
            if (sy_r < 0.0f) sy_r += span_h;
            push_sprite(&batch_world, sp_glow, sx, rcam_y - 60.0f + sy_r, 3.6f, 46.0f + (float)(s % 3) * 20.0f,
                        1.0f, 0.97f, 0.88f, (0.14f + 0.14f * surge) * surge, 0.0f);
        }
    }
    if (w->mode != MODE_GAMEOVER) {
        float streak_f = clampf((float)(w->combo - 4) / 6.0f, 0.0f, 1.0f);
        float speed_f  = clampf((-w->vy - 680.0f) / 480.0f, 0.0f, 1.0f);
        float angry_f  = (w->angry_t > 0.0f) ? 1.0f : 0.0f;
        float halo_sz  = 56.0f + 16.0f * streak_f + 10.0f * speed_f + 18.0f * angry_f + 4.0f * sinf(w->time * 8.0f) * fmaxf(streak_f, angry_f);
        float halo_a   = 0.22f + 0.16f * streak_f + 0.08f * speed_f + 0.20f * angry_f;
        float hg = lerpf(0.78f + 0.12f * streak_f, 0.46f, angry_f);
        float hb = lerpf(0.36f + 0.18f * streak_f, 0.20f, angry_f);
        push_sprite(&batch_world, sp_glow, rbx, rby, halo_sz, halo_sz, 1.0f, hg, hb, halo_a, 0.0f);
        if (wrap_on) {
            if (rbx < BALL_R + 8.0f)              push_sprite(&batch_world, sp_glow, rbx + LOGICAL_W, rby, halo_sz, halo_sz, 1.0f, hg, hb, halo_a, 0.0f);
            else if (rbx > LOGICAL_W - BALL_R - 8.0f) push_sprite(&batch_world, sp_glow, rbx - LOGICAL_W, rby, halo_sz, halo_sz, 1.0f, hg, hb, halo_a, 0.0f);
        }
    }
    if (w->wrap_fx_t > 0.01f && w->mode != MODE_START) {
        float ph = 84.0f * (1.25f - 0.35f * w->wrap_fx_t);
        float pa = 0.42f * w->wrap_fx_t;
        push_sprite(&batch_world, sp_glow, 0.0f,      w->wrap_fx_y, 20.0f, ph, 1.0f, 0.92f, 0.62f, pa, 0.0f);
        push_sprite(&batch_world, sp_glow, LOGICAL_W, w->wrap_fx_y, 20.0f, ph, 1.0f, 0.92f, 0.62f, pa, 0.0f);
    }

    /* Midnight Garden lighting. Everything here is emissive and additive so
       the existing quarter-resolution bloom supplies the falloff: lantern
       tower crowns, the hero's warm hand-lantern, fireflies and a rare
       flight of spirit birds. */
    if (night_mask > NIGHT_MIN_VISIBLE && w->mode != MODE_GAMEOVER) {
        float t  = w->time;
        float nm = night_mask;

        for (uint32_t ti = 0; ti < w->towers.count; ti++) {
            float ty = w->towers.y[ti], th = w->towers.h[ti];
            if (ty - th > rcam_y + w->logical_h + NIGHT_CULL_AHEAD || ty < rcam_y - NIGHT_CULL_BEHIND) continue;
            uint8_t tv = w->towers.variant[ti];
            float head_f = (tv & 1u) ? TOWER_CROWN_A : TOWER_CROWN_B;
            float hy = ty - th * head_f;
            float pulse = 0.82f + 0.18f * sinf(t * 1.35f + (float)ti * 1.7f);
            float gsz = TOWER_GLOW_BASE + th * TOWER_GLOW_PER_H;
            float gr = (tv & 1u) ? 0.55f : 1.00f;
            float gg = (tv & 1u) ? 0.86f : 0.72f;
            float gb = (tv & 1u) ? 1.00f : 0.38f;
            push_sprite(&batch_world, sp_glow, w->towers.x[ti], hy,
                        gsz * TOWER_HALO_SCALE, gsz * TOWER_HALO_SCALE,
                        gr, gg, gb, TOWER_HALO_ALPHA * nm * pulse, 0);
            push_sprite(&batch_world, sp_glow, w->towers.x[ti], hy,
                        gsz * TOWER_CORE_SCALE, gsz * TOWER_CORE_SCALE,
                        1.0f, 0.95f, 0.82f, TOWER_CORE_ALPHA * nm * pulse, 0);
        }

        /* The hero carries a small warm lantern: wide ambient halo, bright
           core, and a soft pool of light underfoot. */
        float np = (1.0f - LANTERN_PULSE_AMP) + LANTERN_PULSE_AMP * sinf(t * LANTERN_PULSE_HZ);
        push_sprite(&batch_world, sp_glow, rbx, rby,
                    LANTERN_HALO_W * np, LANTERN_HALO_H * np,
                    1.0f, 0.68f, 0.32f, LANTERN_HALO_ALPHA * nm, 0);
        push_sprite(&batch_world, sp_glow, rbx, rby,
                    LANTERN_CORE_W * np, LANTERN_CORE_H * np,
                    1.0f, 0.86f, 0.52f, LANTERN_CORE_ALPHA * nm, 0);
        push_sprite(&batch_world, sp_glow, rbx, rby + LANTERN_POOL_DY,
                    LANTERN_POOL_W, LANTERN_POOL_H,
                    1.0f, 0.66f, 0.28f, LANTERN_POOL_ALPHA * nm, 0);
        if (wrap_on) {
            float wx = (rbx < LOGICAL_W * 0.5f) ? rbx + LOGICAL_W : rbx - LOGICAL_W;
            push_sprite(&batch_world, sp_glow, wx, rby,
                        LANTERN_HALO_W * np, LANTERN_HALO_H * np,
                        1.0f, 0.68f, 0.32f, LANTERN_HALO_ALPHA * nm, 0);
        }

        /* Lamppost light: a warm crown, a soft shaft falling to the ledge and
           a pool that makes the next landing read at a glance. This is the
           street-lighting rhythm that guides the climb. */
        for (uint32_t pi = 0; pi < w->solid.count; pi++) {
            if (w->solid.variant[pi] == 4u) continue;
            float py0 = w->solid.y[pi];
            float px  = w->solid.x[pi] + w->solid.w[pi] * 0.5f;
            float py  = py0 + w->solid.dip[pi];
            if (py < rcam_y - LAMP_CULL_BEHIND || py > rcam_y + w->logical_h + NIGHT_CULL_AHEAD) continue;
            int hsh = (int)(py0 * 0.173f) ^ (int)(px * 0.371f);
            if ((hsh & 1) == 0) continue;
            float side   = (hsh & 2) ? 1.0f : -1.0f;
            float post_x = px + side * (w->solid.w[pi] * 0.5f - LAMP_POST_INSET);
            float head_x = post_x - side * LAMP_HEAD_OFFSET;
            float head_y = py + 1.0f - LAMP_HEAD_DY;
            float pulse  = LAMP_PULSE_BASE + LAMP_PULSE_AMP * sinf(t * LAMP_PULSE_HZ + py0 * 0.01f);
            /* The lamp is the light source: a layered spherical halo, a hot
               core and a pool bright enough to bloom. */
            push_sprite(&batch_world, sp_glow, head_x, head_y,
                        LAMP_HALO_SIZE * pulse, LAMP_HALO_SIZE * pulse,
                        1.0f, 0.80f, 0.44f, LAMP_HALO_ALPHA * nm, 0);
            push_sprite(&batch_world, sp_glow, head_x, head_y, LAMP_CORE_SIZE, LAMP_CORE_SIZE,
                        1.0f, 0.97f, 0.82f, LAMP_CORE_ALPHA * nm * pulse, 0);
            push_sprite_rot(&batch_world, sp_glow, head_x, py - LAMP_SHAFT_DY,
                            LAMP_SHAFT_W, LAMP_SHAFT_H, 0.0f,
                            1.0f, 0.68f, 0.30f, LAMP_SHAFT_ALPHA * nm, 0);
            push_sprite(&batch_world, sp_glow, px, py + 1.5f,
                        w->solid.w[pi] + LAMP_POOL_PAD, LAMP_POOL_H,
                        1.0f, 0.82f, 0.48f, LAMP_POOL_ALPHA * nm, 0);
            /* A pair of fireflies orbits every lamp, so the light has life. */
            for (int q = 0; q < LAMP_FIREFLIES; q++) {
                float qs  = (float)q * 2.4f + py0 * 0.031f;
                float ang = t * (0.85f + 0.30f * (float)q) + qs;
                float rr  = FIREFLY_ORBIT_BASE + FIREFLY_ORBIT_AMP * sinf(t * 1.3f + qs);
                float qx  = head_x + cosf(ang) * rr;
                float qy  = head_y + sinf(ang * 0.9f + qs) * rr * 0.82f;
                float fl  = 0.45f + 0.55f * sinf(t * 2.1f + qs * 2.0f);
                float qa  = FIREFLY_ALPHA * nm * (0.55f + 0.45f * fl);
                push_sprite(&batch_world, sp_glow, qx, qy, FIREFLY_HALO_SIZE, FIREFLY_HALO_SIZE,
                            0.62f, 1.0f, 0.36f, qa * 0.30f, 0);
                push_sprite_rot(&batch_world, sp_firefly, qx, qy,
                                FIREFLY_SPRITE_W, FIREFLY_SPRITE_H, sinf(t * 0.9f + qs) * 0.4f,
                                0.82f, 1.0f, 0.60f, qa, 0);
            }
        }

        /* Fireflies. Screen-space so they feel close to the camera; the
           three-pulse flicker makes the field breathe instead of glitter. */
        float span = w->logical_h + NIGHT_MOTE_SPAN_PAD;
        for (int f = 0; f < NIGHT_MOTE_COUNT; f++) {
            float seed = (float)f * 2.399963f;
            float spd  = 5.0f + (float)(f % 4) * 2.2f;
            float fy   = fmodf(seed * 83.0f + t * spd - rcam_y * 0.10f, span);
            if (fy < 0.0f) fy += span;
            float fx   = 12.0f + fmodf(seed * 61.0f +
                         sinf(t * (0.30f + 0.05f * (float)(f & 3)) + seed * 5.0f) * 30.0f +
                         800.0f, LOGICAL_W - 24.0f);
            float flick = 0.5f + 0.5f * sinf(t * (1.3f + (float)(f % 5) * 0.31f) + seed * 7.0f);
            bool  big   = (f % 4) == 0;                 /* a few readable heroes */
            float a  = (big ? 0.42f : 0.22f) + (big ? 0.38f : 0.28f) * flick * flick * flick;
            float sz = (big ? 15.0f : 9.0f) + (float)(f % 3) * 1.5f;
            bool cool = (f % 7) == 0;
            bool lime = !cool && (f % 3) == 1;
            float fr = cool ? 0.58f : (lime ? 0.72f : 1.00f);
            float fg = cool ? 0.92f : (lime ? 1.00f : 0.88f);
            float fb = cool ? 1.00f : (lime ? 0.40f : 0.44f);
            float wy = rcam_y - 75.0f + fy + 4.0f * sinf(t * 1.1f + seed * 2.0f);
            a *= nm;
            push_sprite(&batch_world, sp_glow, fx, wy, sz * 1.7f, sz * 1.7f,
                        fr, fg, fb, a * 0.28f, 0);
            push_sprite_rot(&batch_world, sp_firefly, fx, wy,
                            sz * (0.94f + 0.08f * sinf(t * 18.0f + seed)),
                            sz * 0.86f, sinf(t * 0.7f + seed) * 0.35f,
                            fr, fg, fb, a, 0);
        }

        /* A loose swarm of companion fireflies circles the hero's lantern,
           tying the warm light to something alive. */
        for (int f = 0; f < COMPANION_MOTES; f++) {
            float seed = (float)f * 2.1f;
            float ang  = t * (0.55f + 0.12f * (float)f) + seed * 2.3f;
            float rad  = 30.0f + 20.0f * sinf(t * 0.9f + seed);
            float cxp  = rbx + cosf(ang) * rad;
            float cyp  = rby + sinf(ang * 0.8f + seed) * rad * 0.72f;
            float fl   = 0.40f + 0.60f * sinf(t * (1.5f + 0.25f * (float)f) + seed * 3.0f);
            float a    = 0.50f * nm * (0.50f + 0.50f * fl);
            float sz   = 11.0f + 1.4f * (float)f;
            bool gold  = (f & 1) != 0;
            float fr = gold ? 1.00f : 0.74f;
            float fg = gold ? 0.88f : 1.00f;
            float fb = gold ? 0.44f : 0.46f;
            push_sprite(&batch_world, sp_glow, cxp, cyp, sz * 1.8f, sz * 1.8f,
                        fr, fg, fb, a * 0.28f, 0);
            push_sprite_rot(&batch_world, sp_firefly, cxp, cyp,
                            sz, sz * 0.88f, sinf(t * 0.8f + seed) * 0.4f,
                            fr, fg, fb, a, 0);
        }

        /* Spirit birds: one small V of light crosses every ~15 seconds. */
        float bcyc = fmodf(t + 4.0f, BIRD_CYCLE_S);
        if (bcyc < BIRD_FLIGHT_S) {
            float bp   = bcyc / BIRD_FLIGHT_S;
            float ease = bp * bp * (3.0f - 2.0f * bp);
            float fx0  = lerpf(-80.0f, LOGICAL_W + 80.0f, ease);
            float fy0  = rcam_y + w->logical_h * 0.30f + 26.0f * sinf(bp * 3.4f);
            for (int k = 0; k < BIRD_FORMATION; k++) {
                float fk = (float)k;
                float bx = fx0 - fk * 36.0f + 6.0f * sinf(t * 1.6f + fk);
                float by = fy0 + fk * 15.0f + 4.0f * sinf(t * 2.0f + fk * 1.7f);
                float flap = sinf(t * 7.5f + fk * 0.9f);
                float wa = 0.20f * nm;
                push_sprite_rot(&batch_world, sp_glow, bx - 9.0f, by,
                                24.0f + 5.0f * flap, 7.0f,
                                -0.45f - flap * 0.32f, 0.62f, 0.92f, 1.0f, wa, 0);
                push_sprite_rot(&batch_world, sp_glow, bx + 9.0f, by,
                                24.0f + 5.0f * flap, 7.0f,
                                 0.45f + flap * 0.32f, 0.62f, 0.92f, 1.0f, wa, 0);
                push_sprite(&batch_world, sp_glow, bx, by, 7.0f, 7.0f,
                            1.0f, 0.88f, 0.58f, 0.32f * nm, 0);
            }
        }
    }

    for (uint32_t i = 0; i < w->sparks.count; i++) {
        float t  = clampf(w->sparks.life[i] * w->sparks.inv_max_life[i], 0.0f, 1.0f);
        float sz = w->sparks.size[i] * (0.4f + 0.8f * t);
        push_sprite_rot(&batch_world, sp_spark, w->sparks.x[i], w->sparks.y[i], sz, sz,
                        w->sparks.rot[i], w->sparks.r[i], w->sparks.g[i], w->sparks.b[i], w->sparks.a[i] * t, 0);
    }
    uint32_t world_add_count = (batch_world.count / 4u) - world_add_start;

    // 5. Distinct Character + Soft-body Ribbon Trail + Face Expressions + Wearables
    uint32_t bv_cnt = 0;
    float big_f = (w->giant_t > 0.0f) ? 1.42f : ((w->angry_t > 0.0f) ? 1.20f : 1.0f);
    float rx = BALL_R * w->squash_x * big_f, ry = BALL_R * w->squash_y * big_f;
    float tilt = clampf(w->vx * 0.00055f, -0.26f, 0.26f);

    int copies = 1;
    float xs[2] = { rbx, 0 };
    if (wrap_on) {
        if (rbx < BALL_R + 8.0f)              { xs[1] = rbx + LOGICAL_W; copies = 2; }
        else if (rbx > LOGICAL_W - BALL_R - 8.0f) { xs[1] = rbx - LOGICAL_W; copies = 2; }
    }
    bool hero_visible = (w->mode != MODE_GAMEOVER) &&
                        (w->life_invuln_t <= 0.0f || fmodf(w->life_invuln_t, 0.16f) > 0.06f);

    // Back slot (wings / cape / backpack) goes behind the orb.
    uint32_t hero_back_start = batch_world.count / 4u;
    if (hero_visible) {
        for (int c = 0; c < copies; c++) {
            draw_hero_cosmetics(&batch_world, as, w, true, xs[c], rby, rx, ry, tilt, 1.0f);
        }
    }
    uint32_t hero_back_count = (batch_world.count / 4u) - hero_back_start;

    uint32_t face_start = batch_world.count / 4u;
    if (w->mode != MODE_GAMEOVER) {
        emit_trail(bv, &bv_cnt, MAX_BLOB_VERTS, w, rbx, rby);

        float panic    = eval_panic(w);
        bool  is_angry = (w->angry_t > 0.0f);
        const mu_sprite_rect *sp_eye = spr_rect(as, SPR_EYE_OPEN);
        if (is_angry) sp_eye = spr_rect(as, SPR_EYE_ANGRY);
        else if (w->blink_t < 0.0f && panic <= 0.05f) sp_eye = spr_rect(as, SPR_EYE_BLINK);
        else if (w->happy_t > 0.0f) sp_eye = spr_rect(as, SPR_EYE_HAPPY);
        else if (w->vy > 420.0f || panic > 0.05f) sp_eye = spr_rect(as, SPR_EYE_EFFORT);
        const mu_sprite_rect *sp_cheek = spr_rect(as, SPR_CHEEK);
        const mu_sprite_rect *sp_mouth = spr_rect(as, (is_angry || w->happy_t > 0.0f || w->vy > 480.0f || panic > 0.05f)
                                                       ? SPR_MOUTH_O : SPR_MOUTH_SMILE);
        float eye_sc = 1.0f + 0.16f * panic;
        float brow_l = is_angry ?  0.34f : 0.0f;
        float brow_r = is_angry ? -0.34f : 0.0f;
        float gaze_x = clampf(w->vx * 0.008f, -3.5f, 3.5f);
        float gaze_y = clampf(w->vy * 0.003f, -2.5f, 2.5f);
        float sn_t = sinf(tilt), cs_t = cosf(tilt);

        for (int c = 0; c < copies; c++) {
            float bx = xs[c];
            if (hero_visible) {
                uint8_t ceq = w->save.char_eq < CHAR_COUNT ? w->save.char_eq : 0u;
                if (ceq == 0u) {
                    emit_orb(bv, &bv_cnt, MAX_BLOB_VERTS, bx, rby, rx, ry, tilt, is_angry ? 1.0f : 0.0f, w->save.mochi_tint);
                    push_sprite_rot(&batch_world, sp_sprout, bx + sn_t * (ry * 0.84f), rby - cs_t * (ry * 0.84f),
                                    HERO_SPROUT_W * big_f, HERO_SPROUT_H * big_f, tilt + w->sprout_ang, 1, 1, 1, 1.0f, 0);
                } else {
                    float ch_sz = HERO_CHAR_SIZE * big_f;
                    push_sprite_rot(&batch_world, mu_atlas_rect(&as->atlas, as->char_spr[ceq]), bx, rby, ch_sz * w->squash_x, ch_sz * w->squash_y, tilt, 1, 1, 1, 1.0f, is_angry ? 0.25f : 0.0f);
                }
                if (w->umbrella_t > 0.0f && (w->umbrella_t >= 2.0f || fmodf(w->umbrella_t, 0.22f) > 0.08f)) {
                    push_sprite_rot(&batch_world, sp_umb_open, bx, rby - ry * 1.15f, 52.0f * big_f, 36.0f * big_f, tilt * 0.5f, 1, 1, 1, 0.96f, 0);
                }
                float ex = bx + gaze_x, ey = rby - 1.5f + gaze_y;
                push_sprite_rot(&batch_world, sp_cheek, ex - FACE_CHEEK_DX * w->squash_x * big_f, ey + FACE_CHEEK_DY * w->squash_y * big_f, FACE_EYE_SIZE * big_f, FACE_CHEEK_H * big_f, tilt, 1, 1, 1, 0.90f, 0);
                push_sprite_rot(&batch_world, sp_cheek, ex + FACE_CHEEK_DX * w->squash_x * big_f, ey + FACE_CHEEK_DY * w->squash_y * big_f, FACE_EYE_SIZE * big_f, FACE_CHEEK_H * big_f, tilt, 1, 1, 1, 0.90f, 0);
                push_sprite_rot(&batch_world, sp_eye,   ex - FACE_EYE_DX * w->squash_x * big_f, ey, FACE_EYE_SIZE * eye_sc * big_f, FACE_EYE_SIZE * eye_sc * big_f, tilt + brow_l, 1, 1, 1, 1.0f, 0);
                push_sprite_rot(&batch_world, sp_eye,   ex + FACE_EYE_DX * w->squash_x * big_f, ey, FACE_EYE_SIZE * eye_sc * big_f, FACE_EYE_SIZE * eye_sc * big_f, tilt + brow_r, 1, 1, 1, 1.0f, 0);
                push_sprite_rot(&batch_world, sp_mouth, ex, ey + FACE_MOUTH_DY * w->squash_y * big_f, FACE_MOUTH_SIZE * (1.0f + 0.12f * panic) * big_f, FACE_MOUTH_SIZE * (1.0f + 0.12f * panic) * big_f, tilt, 1, 1, 1, 0.95f, 0);
                draw_hero_cosmetics(&batch_world, as, w, false, bx, rby, rx, ry, tilt, 1.0f);
            }
            if (w->shield_t > 0.0f && (w->shield_t >= 2.0f || fmodf(w->shield_t, 0.24f) > 0.09f)) {
                float bsz = 54.0f * big_f * (1.0f + 0.04f * sinf(w->time * 6.0f));
                push_sprite_rot(&batch_world, sp_bubble, bx, rby, bsz, bsz, sinf(w->time * 2.0f) * 0.08f, 1, 1, 1, 0.92f, 0);
            }
        }
    }
    /* LAN ghosts: opponents interpolated between their 10 Hz snapshots,
       drawn in the same world space (their by is absolute world Y). */
    if (w->net_active) {
        const mu_sprite_rect *sp_r_eye   = spr_rect(as, SPR_EYE_OPEN);
        const mu_sprite_rect *sp_r_cheek = spr_rect(as, SPR_CHEEK);
        const mu_sprite_rect *sp_r_mouth = spr_rect(as, SPR_MOUTH_SMILE);
        for (uint32_t ri = 0; ri < w->remote_count; ++ri) {
            RemotePlayer *r = &w->remotes[ri];
            uint64_t interval;
            float rt, gx, gy, rtilt;
            int rcopy = 1;
            float rxs[2];
            uint8_t rceq;
            if (!r->has_pos || !r->alive)
                continue;
            interval = (r->last_recv_ms > r->prev_recv_ms) ? (r->last_recv_ms - r->prev_recv_ms) : 100u;
            rt = clampf((float)(w->net_now_ms - r->last_recv_ms) / (float)interval, 0.0f, 1.0f);
            gx = (fabsf(r->bx - r->prev_bx) < LOGICAL_W * 0.5f) ? lerpf(r->prev_bx, r->bx, rt) : r->bx;
            gy = lerpf(r->prev_by, r->by, rt);
            if (gy < rcam_y - 90.0f || gy > rcam_y + w->logical_h + 90.0f)
                continue; /* HUD arrow covers off-screen opponents */
            rtilt = clampf(r->vx * 0.00055f, -0.26f, 0.26f);
            rceq = r->char_eq < CHAR_COUNT ? r->char_eq : 0u;
            rxs[0] = gx; rxs[1] = 0.0f;
            if (wrap_on) {
                if (gx < BALL_R + 8.0f)              { rxs[1] = gx + LOGICAL_W; rcopy = 2; }
                else if (gx > LOGICAL_W - BALL_R - 8.0f) { rxs[1] = gx - LOGICAL_W; rcopy = 2; }
            }
            for (int c = 0; c < rcopy; ++c) {
                float bx2 = rxs[c];
                float ex = bx2 + clampf(r->vx * 0.008f, -3.5f, 3.5f);
                float ey = gy - 1.5f + clampf(r->vy * 0.003f, -2.5f, 2.5f);
                if (rceq == 0u) {
                    emit_orb(bv, &bv_cnt, MAX_BLOB_VERTS, bx2, gy, BALL_R, BALL_R, rtilt, 0.0f, r->tint);
                    push_sprite_rot(&batch_world, sp_sprout,
                                    bx2 + sinf(rtilt) * (BALL_R * 0.84f), gy - cosf(rtilt) * (BALL_R * 0.84f),
                                    HERO_SPROUT_W, HERO_SPROUT_H, rtilt, 1, 1, 1, 0.9f, 0);
                } else {
                    push_sprite_rot(&batch_world, mu_atlas_rect(&as->atlas, as->char_spr[rceq]), bx2, gy, HERO_CHAR_SIZE, HERO_CHAR_SIZE,
                                    rtilt, 1, 1, 1, 0.85f, 0);
                }
                push_sprite_rot(&batch_world, sp_r_cheek, ex - FACE_CHEEK_DX, ey + FACE_CHEEK_DY, FACE_EYE_SIZE, FACE_CHEEK_H, rtilt, 1, 1, 1, 0.85f, 0);
                push_sprite_rot(&batch_world, sp_r_cheek, ex + FACE_CHEEK_DX, ey + FACE_CHEEK_DY, FACE_EYE_SIZE, FACE_CHEEK_H, rtilt, 1, 1, 1, 0.85f, 0);
                push_sprite_rot(&batch_world, sp_r_eye, ex - FACE_EYE_DX, ey, FACE_EYE_SIZE, FACE_EYE_SIZE, rtilt, 1, 1, 1, 0.9f, 0);
                push_sprite_rot(&batch_world, sp_r_eye, ex + FACE_EYE_DX, ey, FACE_EYE_SIZE, FACE_EYE_SIZE, rtilt, 1, 1, 1, 0.9f, 0);
                push_sprite_rot(&batch_world, sp_r_mouth, ex, ey + FACE_MOUTH_DY, FACE_MOUTH_SIZE, FACE_MOUTH_SIZE, rtilt, 1, 1, 1, 0.9f, 0);
            }
        }
    }

    uint32_t face_count = (batch_world.count / 4u) - face_start;

    /* 6. Foreground petal drift — the near-camera layer. These are drawn after
       the hero so they occlude everything, are deliberately larger and
       softer than the sky petals, and carry a bokeh halo at close depths.
       Colours follow the season; the layer stays sparse (10 petals) so it
       never fights readability. */
    uint32_t fore_start = batch_world.count / 4u;
    {
        int ftheme = theme_at_m(fmaxf(0.0f, -rcam_y / 10.0f));
        float pr = 1.00f, pg = 0.82f, pb = 0.90f, fvis = 0.0f;
        switch (ftheme) {
            case 0:  pr = 1.00f; pg = 0.72f; pb = 0.82f; fvis = 1.00f; break; /* Spring blossom */
            case 5:  pr = 1.00f; pg = 0.95f; pb = 0.62f; fvis = 0.70f; break; /* Sunflower pollen */
            case 7:  pr = 0.88f; pg = 0.74f; pb = 1.00f; fvis = 1.00f; break; /* Lavender */
            case 9:  pr = 1.00f; pg = 0.58f; pb = 0.28f; fvis = 0.85f; break; /* Autumn leaves */
            case 12: pr = 1.00f; pg = 0.80f; pb = 0.95f; fvis = 0.75f; break; /* Candy petals */
            case 19: pr = 1.00f; pg = 0.96f; pb = 1.00f; fvis = 0.80f; break; /* Cotton wisps */
            case NIGHT_THEME:
                     pr = 0.80f; pg = 0.90f; pb = 1.00f; fvis = 1.00f; break; /* Moon petals */
            case MUSHROOM_THEME:
                     pr = 0.58f; pg = 1.00f; pb = 0.82f; fvis = 0.55f; break; /* Spores */
            default: fvis = 0.0f; break;
        }
        if (fvis > PETAL_VISIBLE_MIN && petals_on) {
            float span = w->logical_h + PETAL_SPAN_PAD;
            float rush = clampf((-w->vy - PETAL_RUSH_VY) / PETAL_RUSH_RANGE, 0.0f, 1.0f);
            for (int i = 0; i < FOREGROUND_PETALS; i++) {
                float seed  = (float)i * 1.731f + 0.37f;
                float depth = 0.38f + 0.62f * fmodf(seed * 3.1f, 1.0f);
                float fy    = fmodf(seed * 211.0f + w->time * (24.0f + depth * 72.0f) - rcam_y * 0.04f, span);
                if (fy < 0.0f) fy += span;
                float fx    = 10.0f + fmodf(seed * 97.0f +
                              sinf(w->time * (0.35f + depth * 0.55f) + seed * 4.0f) * 30.0f * depth +
                              900.0f, LOGICAL_W - 20.0f);
                float sz    = 9.0f + depth * 31.0f;
                float rot   = w->time * (0.35f + depth * 0.85f) * ((i & 1) ? 1.0f : -1.0f) + seed;
                float a     = (0.20f + 0.32f * depth) * fvis;
                float wy    = rcam_y - 85.0f + fy;
                if (depth > PETAL_BLOOM_DEPTH) {
                    push_sprite(&batch_world, sp_glow, fx, wy, sz * 2.6f, sz * 2.1f,
                                pr, pg, pb, a * 0.13f, 0.0f);
                }
                push_sprite_rot(&batch_world, sp_petal, fx, wy, sz, sz * 0.92f, rot,
                                pr, pg, pb, a, 0.0f);
                if (depth > PETAL_TRAIL_DEPTH) {
                    /* short motion echo sells the near-camera speed */
                    float trail = (24.0f + depth * 72.0f) * 0.05f * (1.0f + rush);
                    push_sprite_rot(&batch_world, sp_petal, fx, wy + trail, sz * 1.03f, sz * 0.88f,
                                    rot * 0.96f, pr, pg, pb, a * 0.22f, 0.0f);
                }
            }
        }
    }
    uint32_t fore_count = (batch_world.count / 4u) - fore_start;

    // 7. Screen-space UI (Composite pass: SDF cards + Atlas icons + Crisp Text)
    uint32_t ui_atlas_start = batch_world.count / 4u;
    float uis = ui->uis, sw = ui->sw, sh = ui->sh;
    /* Screens owned by mui (menu/tutorial/shop/pause/game over) are drawn by
     * mui_render() after fg_execute; the legacy blocks below are gated off. */
    const bool mui_owns = (w->mode == MODE_START || w->mode == MODE_PAUSED ||
                           w->mode == MODE_GAMEOVER);

    float panic_ui = eval_panic(w);
    if (panic_ui > 0.01f) {
        float pulse = 0.72f + 0.28f * sinf(w->time * 16.0f);
        push_sprite(&batch_world, sp_glow, sw * 0.5f, sh * 1.03f, sw * 1.55f, sh * 0.34f,
                    1.0f, 0.48f, 0.22f, 0.34f * panic_ui * pulse, 0.0f);
    }

    if (!mui_owns && (w->mode == MODE_PAUSED || w->mode == MODE_GAMEOVER || w->mode == MODE_NET_LOBBY)) {
        push_sdf_box(&batch_world, (Rect){ -4, -4, sw + 8, sh + 8 }, 0.0f, 0.0f, 0.05f, 0.04f, 0.10f, 0.68f, 0, 0, 0);
    }

    if (w->mode == MODE_PLAYING || w->mode == MODE_PAUSED) {
        Rect hud_pill = { 14.0f * uis, ui->safe_top - 4.0f * uis, 136.0f * uis, 74.0f * uis };
        push_sdf_box(&batch_world, hud_pill, 16.0f * uis, 1.5f * uis, 0.14f, 0.10f, 0.22f, 0.72f, 0.44f, 0.36f, 0.58f);

        int32_t max_hp = world_max_lives(w);
        Rect hpill = { 158.0f * uis, ui->safe_top + 4.0f * uis, (18.0f + 18.0f * (float)max_hp) * uis, 30.0f * uis };
        push_sdf_box(&batch_world, hpill, UI_BTN_RADIUS * uis, UI_BTN_BORDER * uis, 0.14f, 0.10f, 0.22f, 0.72f, 0.44f, 0.36f, 0.58f);
        for (int h = 0; h < max_hp; h++) {
            float hx  = hpill.x + (17.0f + 18.0f * (float)h) * uis;
            float hy  = hpill.y + 15.0f * uis;
            float hsc = (h < w->lives && w->life_pop_t > 0.0f) ? (1.0f + 0.26f * w->life_pop_t) : 1.0f;
            push_sprite(&batch_world, (h < w->lives) ? sp_heart : sp_heart0, hx, hy, 15.0f * uis * hsc, 15.0f * uis * hsc, 1, 1, 1, 0.98f, 0.0f);
        }

        if (w->mode == MODE_PLAYING && save_btn_ctrl(&w->save)) {
            float ba = save_btn_alpha(&w->save);
            float la = w->btn_l_down ? fminf(1.0f, ba + 0.30f) : ba;
            float ra = w->btn_r_down ? fminf(1.0f, ba + 0.30f) : ba;
            Rect rl = ui->btn_ctrl_l;
            Rect rr = ui->btn_ctrl_r;
            if (w->btn_l_down) rl.y += 2.5f * uis;
            if (w->btn_r_down) rr.y += 2.5f * uis;
            float l_ico = (w->btn_l_down ? 44.0f : 38.0f) * uis;
            float r_ico = (w->btn_r_down ? 44.0f : 38.0f) * uis;
            push_sdf_box(&batch_world, rl, UI_CARD_RADIUS * uis, UI_CARD_BORDER * uis, UI_DARK_RGB, la * 0.76f, UI_GOLD_RGB);
            push_sdf_box(&batch_world, rr, UI_CARD_RADIUS * uis, UI_CARD_BORDER * uis, UI_DARK_RGB, ra * 0.76f, UI_GOLD_RGB);
            push_sprite(&batch_world, sp_btn_l, rl.x + rl.w * 0.5f, rl.y + rl.h * 0.5f, l_ico, l_ico, 1, 1, 1, la, 0.0f);
            push_sprite(&batch_world, sp_btn_r, rr.x + rr.w * 0.5f, rr.y + rr.h * 0.5f, r_ico, r_ico, 1, 1, 1, ra, 0.0f);
        }
        if (w->mode == MODE_PLAYING && save_jump_helper(&w->save)) {
            bool ready = (w->jump_help_charges > 0u);
            float ba = save_btn_alpha(&w->save);
            float ja = ready ? fminf(1.0f, ba + 0.25f) : (ba * 0.48f);
            push_sdf_box(&batch_world, ui->btn_jump_help, 18.0f * uis, 2.0f * uis,
                         UI_DARK_RGB, ja * 0.78f,
                         ready ? 0.48f : 0.42f, ready ? 0.95f : 0.38f, ready ? 0.72f : 0.52f);
        }

        if (w->mode == MODE_PLAYING) {
            push_sdf_box(&batch_world, ui->btn_sound, UI_BTN_SMALL_RADIUS * uis, UI_BTN_BORDER * uis, UI_DARK_RGB, 0.62f, 0.36f, 0.30f, 0.48f);
            push_sdf_box(&batch_world, ui->btn_pause, UI_BTN_SMALL_RADIUS * uis, UI_BTN_BORDER * uis, UI_DARK_RGB, 0.62f, 0.36f, 0.30f, 0.48f);
            const mu_sprite_rect *ic_snd = spr_rect(as, save_muted(&w->save) ? SPR_ICO_SOUND_OFF : SPR_ICO_SOUND_ON);
            const mu_sprite_rect *ic_ps  = spr_rect(as, SPR_ICO_PAUSE);
            push_sprite(&batch_world, ic_snd, ui->btn_sound.x + ui->btn_sound.w * 0.5f, ui->btn_sound.y + ui->btn_sound.h * 0.5f, 22.0f * uis, 22.0f * uis, UI_CREAM_RGB, 0.96f, 0.0f);
            push_sprite(&batch_world, ic_ps,  ui->btn_pause.x + ui->btn_pause.w * 0.5f, ui->btn_pause.y + ui->btn_pause.h * 0.5f, 22.0f * uis, 22.0f * uis, UI_CREAM_RGB, 0.96f, 0.0f);
        }

        if (w->combo >= 3) {
#ifdef MUGFX_DIAGNOSTICS
            float sx_badge = 70.0f * uis;
#else
            float sx_badge = 14.0f * uis;
#endif
            Rect badge = { sx_badge, ui->safe_top + 75.0f * uis, 108.0f * uis, 26.0f * uis };
            push_sdf_box(&batch_world, badge, UI_BTN_SMALL_RADIUS * uis, UI_BTN_BORDER * uis, 0.98f, 0.78f, 0.30f, 0.98f, UI_DARK_RGB);
        }

        {
            int bar_slot = 0;
            float bar_x = sw - 134.0f * uis;
            if (w->angry_t > 0.01f) {
                float bar_y = ui->safe_top + (52.0f + 32.0f * (float)bar_slot++) * uis;
                push_sdf_box(&batch_world, (Rect){ bar_x, bar_y, 120.0f * uis, 26.0f * uis }, UI_BTN_SMALL_RADIUS * uis, UI_BTN_BORDER * uis, 0.92f, 0.30f, 0.22f, 0.94f, UI_DARK_RGB);
                float af = clampf(w->angry_t / 4.0f, 0.0f, 1.0f);
                push_sdf_box(&batch_world, (Rect){ bar_x + 4.0f * uis, bar_y + 20.0f * uis, 112.0f * uis * af, 3.0f * uis }, 1.5f * uis, 0, 1.0f, 0.88f, 0.42f, 0.96f, 0, 0, 0);
            }
            if (w->shield_t > 0.01f) {
                float bar_y = ui->safe_top + (52.0f + 32.0f * (float)bar_slot++) * uis;
                push_sdf_box(&batch_world, (Rect){ bar_x, bar_y, 120.0f * uis, 26.0f * uis }, UI_BTN_SMALL_RADIUS * uis, UI_BTN_BORDER * uis, 0.85f, 0.62f, 0.18f, 0.94f, UI_DARK_RGB);
                float sf = clampf(w->shield_t / 9.0f, 0.0f, 1.0f);
                push_sdf_box(&batch_world, (Rect){ bar_x + 4.0f * uis, bar_y + 20.0f * uis, 112.0f * uis * sf, 3.0f * uis }, 1.5f * uis, 0, 1.0f, 0.96f, 0.72f, 0.96f, 0, 0, 0);
            }
            if (w->magnet_t > 0.01f) {
                float bar_y = ui->safe_top + (52.0f + 32.0f * (float)bar_slot++) * uis;
                push_sdf_box(&batch_world, (Rect){ bar_x, bar_y, 120.0f * uis, 26.0f * uis }, UI_BTN_SMALL_RADIUS * uis, UI_BTN_BORDER * uis, 0.22f, 0.60f, 0.86f, 0.94f, UI_DARK_RGB);
                float mf = clampf(w->magnet_t / 9.0f, 0.0f, 1.0f);
                push_sdf_box(&batch_world, (Rect){ bar_x + 4.0f * uis, bar_y + 20.0f * uis, 112.0f * uis * mf, 3.0f * uis }, 1.5f * uis, 0, 0.72f, 0.96f, 1.0f, 0.96f, 0, 0, 0);
            }
            if (w->chaser_active) {
                float bar_y = ui->safe_top + (52.0f + 32.0f * (float)bar_slot++) * uis;
                float pulse = 0.75f + 0.25f * sinf(w->time * 12.0f);
                push_sdf_box(&batch_world, (Rect){ bar_x, bar_y, 120.0f * uis, 26.0f * uis }, UI_BTN_SMALL_RADIUS * uis, UI_BTN_BORDER * uis, 0.78f * pulse, 0.16f, 0.34f, 0.95f, 1.0f, 0.75f, 0.45f);
                float cf = clampf(w->chaser_t / 9.0f, 0.0f, 1.0f);
                push_sdf_box(&batch_world, (Rect){ bar_x + 4.0f * uis, bar_y + 20.0f * uis, 112.0f * uis * cf, 3.0f * uis }, 1.5f * uis, 0, 1.0f, 0.82f, 0.40f, 0.96f, 0, 0, 0);
            }
        }
        if (w->chaser_warn_t > 0.0f || (w->chaser_active && w->chaser_y > w->camera_y + w->logical_h - 32.0f)) {
            float wx = clampf(w->chaser_x * w->scale, 64.0f * uis, sw - 64.0f * uis);
            float pulse = (w->chaser_warn_t > 0.0f) ? (0.72f + 0.28f * sinf(w->time * 18.0f)) : 1.0f;
            push_sdf_box(&batch_world, (Rect){ wx - 62.0f * uis, sh - 34.0f * uis, 124.0f * uis, 22.0f * uis }, 11.0f * uis, 1.5f * uis, 0.85f * pulse, 0.16f, 0.34f, 0.92f, 1.0f, 0.78f, 0.38f);
        }

        if (w->banner_t > 0.01f) {
            float bf    = clampf(w->banner_t * 2.4f, 0.0f, 1.0f);
            float slide = (1.0f - clampf((2.2f - w->banner_t) * 5.0f, 0.0f, 1.0f)) * 10.0f * uis;
            float bw_ui = (w->banner_kind == 1) ? 168.0f * uis : 228.0f * uis;
            Rect  bpill = { (sw - bw_ui) * 0.5f, ui->safe_top + 98.0f * uis - slide, bw_ui, 30.0f * uis };
            if (w->banner_kind == 1) {
                push_sdf_box(&batch_world, bpill, 15.0f * uis, 1.8f * uis, UI_GOLD_RGB, 0.98f * bf, UI_DARK_RGB * bf);
            } else {
                push_sdf_box(&batch_world, bpill, UI_BTN_RADIUS * uis, UI_BTN_BORDER * uis, UI_DARK_RGB, 0.80f * bf, 0.38f, 0.32f, 0.54f * bf);
            }
        }

#ifdef MUGFX_DIAGNOSTICS
        if (w->mode == MODE_PLAYING) {
            push_sdf_box(&batch_world, ui->btn_dbg, 10.0f * uis, 1.2f * uis,
                         w->dbg_open ? 0.99f : 0.15f, w->dbg_open ? 0.78f : 0.11f, w->dbg_open ? 0.30f : 0.22f, 0.80f,
                         0.38f, 0.32f, 0.54f);
            if (w->dbg_open) {
                for (int k = 0; k < 6; k++) {
                    bool hi = (k == 5 && w->dbg_god);
                    push_sdf_box(&batch_world, ui->dbg_cmds[k], 8.0f * uis, 1.2f * uis,
                                 hi ? 0.99f : 0.15f, hi ? 0.78f : 0.11f, hi ? 0.30f : 0.22f, 0.88f, UI_LINE_RGB);
                }
            }
        }
#endif
    }

    if (!mui_owns && w->mode == MODE_START) {
        if (!w->tut_open && !w->shop_open) {
            push_sdf_box(&batch_world, ui->btn_ctrl_top, UI_BTN_SMALL_RADIUS * uis, UI_BTN_BORDER * uis, UI_DARK_RGB, 0.60f, 0.36f, 0.30f, 0.48f);
            push_sdf_box(&batch_world, ui->btn_wrap_top, UI_BTN_SMALL_RADIUS * uis, UI_BTN_BORDER * uis, UI_DARK_RGB, 0.60f, 0.36f, 0.30f, 0.48f);
            push_sdf_box(&batch_world, ui->btn_sound_top, UI_BTN_SMALL_RADIUS * uis, UI_BTN_BORDER * uis, UI_DARK_RGB, 0.60f, 0.36f, 0.30f, 0.48f);
            const mu_sprite_rect *ic_snd = spr_rect(as, save_muted(&w->save) ? SPR_ICO_SOUND_OFF : SPR_ICO_SOUND_ON);
            push_sprite(&batch_world, ic_snd, ui->btn_sound_top.x + ui->btn_sound_top.w * 0.5f, ui->btn_sound_top.y + ui->btn_sound_top.h * 0.5f, 22.0f * uis, 22.0f * uis, UI_CREAM_RGB, 0.96f, 0.0f);
            Rect hb = ui->btn_help;
            if (w->pressed_btn == 25) hb.y += 1.5f * uis;
            push_sdf_box(&batch_world, hb, UI_BTN_SMALL_RADIUS * uis, UI_BTN_BORDER * uis, UI_DARK_RGB, 0.60f, UI_GOLD_RGB);
            Rect sb2 = ui->btn_shop;
            if (w->pressed_btn == 26) sb2.y += 1.5f * uis;
            push_sdf_box(&batch_world, sb2, UI_BTN_SMALL_RADIUS * uis, UI_BTN_BORDER * uis, UI_DARK_RGB, 0.60f, 0.36f, 0.30f, 0.48f);
            push_sprite(&batch_world, sp_coin, sb2.x + 13.5f * uis, sb2.y + sb2.h * 0.5f, 18.0f * uis, 18.0f * uis, 1, 1, 1, 1.0f, 0.0f);
        }

        float p_dy = (w->pressed_btn == 1) ? 3.5f * uis : 0.0f;
        Rect bsh  = ui->btn_play; bsh.y  += 5.0f * uis;
        Rect pbtn = ui->btn_play; pbtn.y += p_dy;
        push_sdf_box(&batch_world, bsh,  18.0f * uis, 0.0f,       UI_BTN_SHADOW_RGB, 1.0f, 0, 0, 0);
        push_sdf_box(&batch_world, pbtn, 18.0f * uis, 2.0f * uis, UI_GOLD_RGB, 1.0f, UI_DARK_RGB);

        Rect leg = { (sw - 332.0f * uis) * 0.5f, sh * 0.525f, 332.0f * uis, 82.0f * uis };
        push_sdf_box(&batch_world, leg, 16.0f * uis, 1.5f * uis, UI_DARK_RGB, 0.78f, 0.36f, 0.30f, 0.48f);
        const mu_sprite_rect *leg_sp[4] = { sp_solid_a, sp_spring, sp_moving, sp_crumble };
        for (int k = 0; k < 4; k++) {
            float lx = leg.x + (44.0f + 81.0f * (float)k) * uis;
            float ly = leg.y + 27.0f * uis;
            push_sprite(&batch_world, leg_sp[k], lx, ly, 44.0f * uis + 14.0f, 21.0f * uis, 1, 1, 1, 1.0f, 0.0f);
            if (k == 1) {
                push_sprite(&batch_world, sp_coil, lx, ly - 0.5f * uis, 13.0f * uis, 7.5f * uis, 1, 1, 1, 1, 0.0f);
                push_sprite(&batch_world, sp_scap, lx, ly - 7.5f * uis, 18.0f * uis, 6.0f * uis, 1, 1, 1, 1, 0.0f);
            }
        }

        if (w->save.count > 0u) {
            float card_h = (44.0f + 26.0f * (float)w->save.count) * uis;
            Rect hs = { (sw - 280.0f * uis) * 0.5f, sh * 0.65f, 280.0f * uis, card_h };
            push_sdf_box(&batch_world, hs, 16.0f * uis, 1.5f * uis, UI_DARK_RGB, 0.76f, 0.36f, 0.30f, 0.48f);
        }

        for (int s = 0; s < COS_SLOT_COUNT; s++) {
            Rect r = ui->cos_btn[s];
            if (w->pressed_btn == 20 + s) r.y += 1.5f * uis;
            bool worn = w->save.equipped[s] != COS_NONE;
            push_sdf_box(&batch_world, r, 10.0f * uis, 1.2f * uis,
                         UI_PANEL_RGB, 0.92f,
                         worn ? 0.99f : 0.42f, worn ? 0.78f : 0.36f, worn ? 0.30f : 0.58f);
        }

        if (w->tut_open) {
            Rect tc = ui->tut_card;
            push_sdf_box(&batch_world, (Rect){ 0.0f, 0.0f, sw, sh }, 0.0f, 0.0f, 0.08f, 0.06f, 0.15f, 0.62f, 0, 0, 0);
            push_sdf_box(&batch_world, tc, UI_CARD_RADIUS * uis, UI_CARD_BORDER * uis, UI_DARK_RGB, 0.96f, UI_LINE_SOFT_RGB);
            float tb_dy = (w->pressed_btn == 24) ? 3.5f * uis : 0.0f;
            Rect tbsh = ui->btn_tut; tbsh.y += 5.0f * uis;
            Rect tbtn = ui->btn_tut; tbtn.y += tb_dy;
            push_sdf_box(&batch_world, tbsh, 15.0f * uis, 0.0f, UI_BTN_SHADOW_RGB, 1.0f, 0, 0, 0);
            push_sdf_box(&batch_world, tbtn, 15.0f * uis, 2.0f * uis, UI_GOLD_RGB, 1.0f, UI_DARK_RGB);
            const mu_sprite_rect *tut_sp[5] = { sp_sprout, sp_solid_a, sp_spring, sp_gem, sp_crumble };
            for (int k = 0; k < 5; k++) {
                float ry = tc.y + (86.0f + 44.0f * (float)k) * uis;
                push_sprite(&batch_world, tut_sp[k], tc.x + 42.0f * uis, ry, 40.0f * uis, 30.0f * uis, 1, 1, 1, 1.0f, 0.0f);
                if (k == 3) {
                    push_sprite(&batch_world, sp_chili, tc.x + 78.0f * uis, ry, 28.0f * uis, 28.0f * uis, 1, 1, 1, 1.0f, 0.0f);
                    push_sprite(&batch_world, sp_pshield, tc.x + 108.0f * uis, ry, 28.0f * uis, 28.0f * uis, 1, 1, 1, 1.0f, 0.0f);
                }
            }
        }

        if (w->shop_open) {
            Rect sc2 = ui->shop_card;
            push_sdf_box(&batch_world, (Rect){ 0.0f, 0.0f, sw, sh }, 0.0f, 0.0f, 0.08f, 0.06f, 0.15f, 0.62f, 0, 0, 0);
            push_sdf_box(&batch_world, sc2, UI_CARD_RADIUS * uis, UI_CARD_BORDER * uis, UI_DARK_RGB, 0.96f, UI_LINE_SOFT_RGB);
            for (int t = 0; t < 6; t++) {
                Rect r = ui->shop_tab_btn[t];
                bool act = (w->shop_tab == (uint8_t)t);
                push_sdf_box(&batch_world, r, 8.0f * uis, 1.2f * uis,
                             act ? 0.99f : 0.22f, act ? 0.78f : 0.19f, act ? 0.30f : 0.34f, 0.95f,
                             UI_LINE_RGB);
            }
            if (w->shop_tab == 5u) {
                Rect lr = ui->shop_life_up;
                if (w->pressed_btn == 39) lr.y += 1.5f * uis;
                bool can_up = w->save.max_lives_up < 3u;
                push_sdf_box(&batch_world, lr, 12.0f * uis, 1.5f * uis,
                             UI_PANEL_RGB, 0.92f,
                             can_up ? 0.99f : 0.42f, can_up ? 0.48f : 0.36f, can_up ? 0.52f : 0.58f);
                push_sprite(&batch_world, sp_heart, lr.x + 24.0f * uis, lr.y + lr.h * 0.5f, 22.0f * uis, 22.0f * uis, 1, 1, 1, 1.0f, 0.0f);
            } else {
                static const int TAB_OFFS[5]   = { 0, 0, 28, 52, 78 };
                static const int TAB_COUNTS[5] = { CHAR_COUNT, 28, 24, 26, 26 };
                for (int g = 0; g < 8; g++) {
                    int local_i = (int)w->shop_page * 8 + g;
                    if (local_i >= TAB_COUNTS[w->shop_tab]) continue;
                    Rect r = ui->shop_grid[g];
                    if (w->pressed_btn == 70 + g) r.y += 1.5f * uis;
                    bool owned, worn;
                    const mu_sprite_rect *sr;
                    if (w->shop_tab == 0u) {
                        owned = (w->save.char_owned_mask & (1ull << local_i)) != 0ull;
                        worn  = (w->save.char_eq == (uint8_t)local_i);
                        sr    = mu_atlas_rect(&as->atlas, as->char_spr[local_i]);
                    } else {
                        int cos_idx = TAB_OFFS[w->shop_tab] + local_i;
                        CosSlot slot = gen_cos_slot(cos_idx);
                        owned = save_cos_owned(&w->save, cos_idx);
                        worn  = (w->save.gen_equipped[slot] == (uint8_t)(cos_idx + 1));
                        sr    = mu_atlas_rect(&as->atlas, as->cos_spr[cos_idx]);
                    }
                    push_sdf_box(&batch_world, r, 10.0f * uis, 1.5f * uis,
                                 UI_PANEL_RGB, 0.92f,
                                 worn ? 0.99f : owned ? 0.52f : 0.42f,
                                 worn ? 0.78f : owned ? 0.92f : 0.36f,
                                 worn ? 0.30f : owned ? 0.68f : 0.58f);
                    push_sprite(&batch_world, sr, r.x + r.w * 0.5f, r.y + 42.0f * uis, 40.0f * uis, 34.0f * uis, 1, 1, 1, 1.0f, 0.0f);
                }
                push_sdf_box(&batch_world, ui->shop_prev, 10.0f * uis, 1.2f * uis, UI_PANEL_RGB, 0.94f, UI_LINE_RGB);
                push_sdf_box(&batch_world, ui->shop_next, 10.0f * uis, 1.2f * uis, UI_PANEL_RGB, 0.94f, UI_LINE_RGB);
            }
            float sh_dy = (w->pressed_btn == 27) ? 3.5f * uis : 0.0f;
            Rect shsh = ui->shop_close; shsh.y += 5.0f * uis;
            Rect shbtn = ui->shop_close; shbtn.y += sh_dy;
            push_sdf_box(&batch_world, shsh, 15.0f * uis, 0.0f, UI_BTN_SHADOW_RGB, 1.0f, 0, 0, 0);
            push_sdf_box(&batch_world, shbtn, 15.0f * uis, 2.0f * uis, UI_GOLD_RGB, 1.0f, UI_DARK_RGB);
        }
#ifdef MUGFX_DIAGNOSTICS
        if (!w->tut_open && !w->shop_open)
        push_sdf_box(&batch_world, (Rect){ 74.0f * uis, ui->safe_top + 64.0f * uis, 118.0f * uis, 24.0f * uis },
                     11.0f * uis, 1.2f * uis, UI_DARK_RGB, 0.72f, UI_GOLD_RGB);
#endif
    } else if (!mui_owns && w->mode == MODE_PAUSED) {
        Rect card = { (sw - 296.0f * uis) * 0.5f, sh * 0.19f, 296.0f * uis, 500.0f * uis };
        push_sdf_box(&batch_world, card, UI_CARD_RADIUS * uis, UI_CARD_BORDER * uis, UI_DARK_RGB, 0.94f, UI_LINE_SOFT_RGB);
        Rect rsh = ui->btn_resume; rsh.y += 4.0f * uis;
        push_sdf_box(&batch_world, rsh,                   15.0f * uis, 0,          UI_BTN_SHADOW_RGB, 1.0f, 0, 0, 0);
        push_sdf_box(&batch_world, ui->btn_resume,        15.0f * uis, 2.0f * uis, UI_GOLD_RGB, 1.0f, UI_DARK_RGB);
        push_sdf_box(&batch_world, ui->btn_restart,       UI_BTN_RADIUS * uis, UI_BTN_BORDER * uis, UI_PANEL_RGB, 1.0f, UI_LINE_RGB);
        push_sdf_box(&batch_world, ui->btn_sound_modal,   UI_BTN_RADIUS * uis, UI_BTN_BORDER * uis, UI_PANEL_RGB, 1.0f, UI_LINE_RGB);
        push_sdf_box(&batch_world, ui->btn_wrap_modal,    UI_BTN_RADIUS * uis, UI_BTN_BORDER * uis, UI_PANEL_RGB, 1.0f, UI_LINE_RGB);
        push_sdf_box(&batch_world, ui->btn_ctrl_modal,    UI_BTN_RADIUS * uis, UI_BTN_BORDER * uis, UI_PANEL_RGB, 1.0f, UI_LINE_RGB);
        push_sdf_box(&batch_world, ui->btn_opacity_modal, UI_BTN_RADIUS * uis, UI_BTN_BORDER * uis, UI_PANEL_RGB, 1.0f, UI_LINE_RGB);
        push_sdf_box(&batch_world, ui->btn_menu,          UI_BTN_RADIUS * uis, UI_BTN_BORDER * uis, UI_PANEL_RGB, 1.0f, UI_LINE_RGB);
    } else if (!mui_owns && w->mode == MODE_GAMEOVER) {
        float hs_h = (w->save.count > 0u) ? (44.0f + 24.0f * (float)w->save.count) * uis : 0.0f;
        float go_y = sh * 0.16f, hs_y = sh * 0.55f;
        float go_h = (w->save.count > 0u) ? ((hs_y - go_y) + hs_h + 24.0f * uis) : 330.0f * uis;
        push_sdf_box(&batch_world, (Rect){ (sw - 316.0f * uis) * 0.5f, go_y, 316.0f * uis, go_h }, UI_CARD_RADIUS * uis, UI_CARD_BORDER * uis, UI_DARK_RGB, 0.92f, UI_LINE_SOFT_RGB);
        if (w->is_new_best) {
            push_sdf_box(&batch_world, (Rect){ (sw - 178.0f * uis) * 0.5f, sh * 0.255f, 178.0f * uis, 26.0f * uis }, UI_BTN_SMALL_RADIUS * uis, UI_BTN_BORDER * uis, UI_GOLD_RGB, 1.0f, UI_DARK_RGB);
        }
        Rect bsh = ui->btn_replay; bsh.y += 5.0f * uis;
        push_sdf_box(&batch_world, bsh, 18.0f * uis, 0,          UI_BTN_SHADOW_RGB, 1.0f, 0, 0, 0);
        push_sdf_box(&batch_world, ui->btn_replay, 18.0f * uis, 2.0f * uis, UI_GOLD_RGB, 1.0f, UI_DARK_RGB);
        Rect msh = ui->btn_menu_go; msh.y += 5.0f * uis;
        push_sdf_box(&batch_world, msh, 18.0f * uis, 0,          UI_INK_RGB, 1.0f, 0, 0, 0);
        push_sdf_box(&batch_world, ui->btn_menu_go, 18.0f * uis, 1.5f * uis, UI_PANEL_RGB, 1.0f, UI_LINE_RGB);
        if (w->save.count > 0u) {
            push_sdf_box(&batch_world, (Rect){ (sw - 266.0f * uis) * 0.5f, hs_y, 266.0f * uis, hs_h }, 14.0f * uis, 1.5f * uis, UI_INK_RGB, 0.84f, 0.28f, 0.24f, 0.40f);
        }
    } else if (w->mode == MODE_NET_LOBBY) {
        Rect card = { (sw - 330.0f * uis) * 0.5f, sh * 0.13f, 330.0f * uis, sh * 0.76f };
        push_sdf_box(&batch_world, card, UI_CARD_RADIUS * uis, UI_CARD_BORDER * uis, UI_DARK_RGB, 0.94f, UI_LINE_SOFT_RGB);
        push_sdf_box(&batch_world, ui->btn_net_host,  UI_BTN_RADIUS * uis, UI_BTN_BORDER * uis, UI_PANEL_RGB, 1.0f, UI_LINE_RGB);
        push_sdf_box(&batch_world, ui->btn_net_scan,  UI_BTN_RADIUS * uis, UI_BTN_BORDER * uis, UI_PANEL_RGB, 1.0f, UI_LINE_RGB);
        push_sdf_box(&batch_world, ui->btn_net_dist,  UI_BTN_RADIUS * uis, UI_BTN_BORDER * uis, UI_PANEL_RGB, 1.0f, UI_LINE_RGB);
        push_sdf_box(&batch_world, ui->btn_net_time,  UI_BTN_RADIUS * uis, UI_BTN_BORDER * uis, UI_PANEL_RGB, 1.0f, UI_LINE_RGB);
        if (net_scanning(w)) {
            uint32_t hc = mu_net_host_count(&w->net);
            if (hc > 4u) hc = 4u;
            for (uint32_t hr = 0; hr < hc; ++hr) {
                Rect rr = ui->host_rows[hr];
                if (w->pressed_btn == 110 + (int32_t)hr) rr.y += 1.5f * uis;
                push_sdf_box(&batch_world, rr, 12.0f * uis, 1.5f * uis,
                             0.35f, 0.72f, 0.85f, 1.0f, 0.15f, 0.30f, 0.45f);
            }
        }
        {
            bool can_start = (net_hosting(w) && w->remote_count >= 1u);
            push_sdf_box(&batch_world, ui->btn_net_start, UI_BTN_RADIUS * uis, UI_BTN_BORDER * uis,
                         can_start ? 0.99f : 0.22f, can_start ? 0.78f : 0.19f, can_start ? 0.30f : 0.34f,
                         1.0f, UI_LINE_RGB);
        }
        push_sdf_box(&batch_world, ui->btn_net_back,  UI_BTN_RADIUS * uis, UI_BTN_BORDER * uis, UI_PANEL_RGB, 1.0f, UI_LINE_RGB);
    }

    uint32_t ui_atlas_count = (batch_world.count / 4u) - ui_atlas_start;
    uint32_t ui_text_start  = batch_world.count / 4u;

    // 7. Crisp Screen-space Text
    for (uint32_t i = 0; i < w->floats.count; i++) {
        float sx = w->floats.x[i] * w->scale + w->shake_x;
        float sy = (w->floats.y[i] - rcam_y) * w->scale + w->shake_y;
        float a  = clampf((w->floats.life[i] * w->floats.inv_max_life[i]) * 1.8f, 0.0f, 1.0f);
        push_text(&batch_world, as, w->floats.text[i], sx, sy, 19.0f * uis * w->floats.scale[i], 0,
                  w->floats.r[i], w->floats.g[i], w->floats.b[i], a, true);
    }

    char buf[96];
    char bignum_buf[40];
    if (w->mode == MODE_PLAYING || w->mode == MODE_PAUSED) {
        snprintf(buf, sizeof buf, "%d", w->score);
        push_text(&batch_world, as, buf, 26.0f * uis, ui->safe_top + 4.0f * uis,
                  32.0f * uis * (1.0f + 0.22f * w->score_pop), -1, 1.0f, 0.98f, 0.94f, 0.98f, true);

        int32_t best = (w->save.count > 0u && w->save.scores[0].score > w->score) ? w->save.scores[0].score : w->score;
        snprintf(buf, sizeof buf, "BEST %d", best);
        push_text(&batch_world, as, buf, 27.0f * uis, ui->safe_top + 36.0f * uis, 12.0f * uis, -1, 0.88f, 0.86f, 0.95f, 0.78f, false);
        snprintf(buf, sizeof buf, "%dm  +%dC", (int)(w->max_height / 10.0f), w->run_coins);
        push_text(&batch_world, as, buf, 27.0f * uis, ui->safe_top + 51.0f * uis, 11.5f * uis, -1, 1.0f, 0.86f, 0.44f, 0.94f, false);

        if (w->net_active) {
            int32_t local_alt = (int32_t)(w->max_height / 10.0f);
            if (w->net_target_m > 0 && w->net_limit_time_s > 0) {
                int32_t remain = w->net_limit_time_s - (int32_t)w->net_race_t;
                if (remain < 0) remain = 0;
                snprintf(buf, sizeof buf, "%dm/%dm  %d:%02d", (int)local_alt, (int)w->net_target_m,
                         (int)(remain / 60), (int)(remain % 60));
            } else if (w->net_target_m > 0) {
                snprintf(buf, sizeof buf, "%dm/%dm", (int)local_alt, (int)w->net_target_m);
            } else if (w->net_limit_time_s > 0) {
                int32_t remain = w->net_limit_time_s - (int32_t)w->net_race_t;
                if (remain < 0) remain = 0;
                snprintf(buf, sizeof buf, "%dm  %d:%02d", (int)local_alt,
                         (int)(remain / 60), (int)(remain % 60));
            } else {
                snprintf(buf, sizeof buf, "%dm", (int)local_alt);
            }
            push_text(&batch_world, as, buf, 27.0f * uis, ui->safe_top + 66.0f * uis, 11.0f * uis, -1, 0.55f, 0.90f, 0.98f, 0.95f, false);
            for (uint32_t ri = 0; ri < w->remote_count; ++ri) {
                RemotePlayer *r = &w->remotes[ri];
                float sy;
                int32_t diff;
                if (!r->has_pos || !r->alive)
                    continue;
                sy = (r->by - rcam_y) * w->scale;
                if (sy >= ui->safe_top + 80.0f * uis && sy <= ui->sh - 30.0f * uis)
                    continue; /* ghost itself is on screen */
                diff = (int32_t)(r->height_m - (float)local_alt);
                snprintf(buf, sizeof buf, "P%u %+dm", (unsigned)(r->id + 1u), (int)diff);
                push_text(&batch_world, as, buf,
                          clampf(r->bx * w->scale, 44.0f * uis, ui->sw - 44.0f * uis),
                          clampf(sy, ui->safe_top + 84.0f * uis, ui->sh - 26.0f * uis),
                          13.0f * uis, 0, diff >= 0 ? 1.0f : 0.55f, diff >= 0 ? 0.62f : 0.90f,
                          diff >= 0 ? 0.35f : 0.98f, 0.95f, false);
            }
        }

        if (w->combo >= 3) {
            snprintf(buf, sizeof buf, "x%d STREAK", w->combo);
#ifdef MUGFX_DIAGNOSTICS
            float stx = 124.0f * uis;
#else
            float stx = 68.0f * uis;
#endif
            push_text(&batch_world, as, buf, stx, ui->safe_top + 80.0f * uis, 14.0f * uis, 0, UI_DARK_RGB, 1.0f, false);
        }
        {
            int bar_slot = 0;
            if (w->angry_t > 0.01f) {
                float ty = ui->safe_top + (54.0f + 32.0f * (float)bar_slot++) * uis;
                push_text(&batch_world, as, "ANGRY 2X", sw - 74.0f * uis, ty, 12.5f * uis, 0, 1.0f, 0.97f, 0.92f, 0.98f, false);
            }
            if (w->shield_t > 0.01f) {
                float ty = ui->safe_top + (54.0f + 32.0f * (float)bar_slot++) * uis;
                push_text(&batch_world, as, "SHIELD", sw - 74.0f * uis, ty, 12.5f * uis, 0, UI_DARK_RGB, 0.98f, false);
            }
            if (w->magnet_t > 0.01f) {
                float ty = ui->safe_top + (54.0f + 32.0f * (float)bar_slot++) * uis;
                push_text(&batch_world, as, "MAGNET", sw - 74.0f * uis, ty, 12.5f * uis, 0, 0.96f, 0.98f, 1.0f, 0.98f, false);
            }
            if (w->chaser_active) {
                float ty = ui->safe_top + (54.0f + 32.0f * (float)bar_slot++) * uis;
                push_text(&batch_world, as, "CHASER!", sw - 74.0f * uis, ty, 12.5f * uis, 0, 1.0f, 0.95f, 0.88f, 0.98f, false);
            }
        }
        if (w->chaser_warn_t > 0.0f || (w->chaser_active && w->chaser_y > w->camera_y + w->logical_h - 32.0f)) {
            float wx = clampf(w->chaser_x * w->scale, 64.0f * uis, sw - 64.0f * uis);
            const char *wtxt = (w->chaser_warn_t > 0.0f) ? "CHASER INCOMING!" : "CHASER BELOW!";
            push_text(&batch_world, as, wtxt, wx, sh - 29.0f * uis, 11.0f * uis, 0, 1.0f, 0.95f, 0.88f, 0.98f, false);
        }
        if (w->banner_t > 0.01f) {
            float bf    = clampf(w->banner_t * 2.4f, 0.0f, 1.0f);
            float slide = (1.0f - clampf((2.2f - w->banner_t) * 5.0f, 0.0f, 1.0f)) * 10.0f * uis;
            float by_ui = ui->safe_top + 105.0f * uis - slide;
            if (w->banner_kind == 1) push_text(&batch_world, as, w->banner_text, sw * 0.5f, by_ui, 16.5f * uis, 0, UI_DARK_RGB, bf, false);
            else                     push_text(&batch_world, as, w->banner_text, sw * 0.5f, by_ui + 1.0f * uis, 14.5f * uis, 0, 1.0f, 0.96f, 0.88f, bf, false);
        }
        if (w->mode == MODE_PLAYING && w->touch_hint_a > 0.02f) {
            const char *hint = save_btn_ctrl(&w->save) ? "TAP OR HOLD ARROWS" : "DRAG TO STEER";
            float hy = save_btn_ctrl(&w->save) ? (ui->btn_ctrl_l.y - 34.0f * uis) : (sh * 0.82f);
            push_text(&batch_world, as, hint, sw * 0.5f, hy, 16.0f * uis, 0, 1.0f, 0.98f, 0.92f, 0.90f * w->touch_hint_a, true);
        }
        if (w->mode == MODE_PLAYING && save_jump_helper(&w->save)) {
            bool ready = (w->jump_help_charges > 0u);
            float jcx = ui->btn_jump_help.x + ui->btn_jump_help.w * 0.5f;
            float jcy = ui->btn_jump_help.y + ui->btn_jump_help.h * 0.5f - 8.0f * uis;
            push_text(&batch_world, as, ready ? "HOP" : "---", jcx, jcy, 16.0f * uis, 0,
                      ready ? 0.62f : 0.70f, ready ? 1.0f : 0.68f, ready ? 0.82f : 0.78f,
                      ready ? 0.98f : 0.55f, true);
        }
#ifdef MUGFX_DIAGNOSTICS
        if (w->mode == MODE_PLAYING) {
            push_text(&batch_world, as, "DBG", ui->btn_dbg.x + ui->btn_dbg.w * 0.5f, ui->btn_dbg.y + 6.0f * uis,
                      11.5f * uis, 0, w->dbg_open ? 0.15f : 0.98f, w->dbg_open ? 0.11f : 0.96f, w->dbg_open ? 0.22f : 0.92f, 0.96f, false);
            if (w->dbg_open) {
                const char *dlabels[6] = { "ANGRY", "SHIELD", "-LIFE", "+HEART", "+250M", w->dbg_god ? "GOD:ON" : "GOD:OFF" };
                for (int k = 0; k < 6; k++) {
                    bool hi = (k == 5 && w->dbg_god);
                    push_text(&batch_world, as, dlabels[k],
                              ui->dbg_cmds[k].x + ui->dbg_cmds[k].w * 0.5f, ui->dbg_cmds[k].y + 6.0f * uis,
                              11.0f * uis, 0, hi ? 0.15f : 0.96f, hi ? 0.11f : 0.95f, hi ? 0.22f : 0.92f, 0.96f, false);
                }
                if (w->dbg_dt_valid) {
                    snprintf(buf, sizeof buf, "FPS:%d SIM:%uus HZ:%.0f M:%.1f D:%llu R:%u",
                             (int)(w->dbg_fps + 0.5f), w->dbg_sim_us, w->dbg_refresh_hz,
                             w->dbg_margin_ms, (unsigned long long)w->dbg_misses, w->dbg_rot_deg);
                } else {
                    snprintf(buf, sizeof buf, "FPS:%d SIM:%uus P:%u+%u+%u+%u PT:%u R:%u",
                             (int)(w->dbg_fps + 0.5f), w->dbg_sim_us,
                             w->solid.count, w->moving.count, w->spring.count, w->crumble.count,
                             w->puffs.count + w->sparks.count + w->rings.count + w->shards.count, w->dbg_rot_deg);
                }
                push_text(&batch_world, as, buf, 14.0f * uis, ui->btn_dbg.y + 29.0f * uis,
                          10.5f * uis, -1, 1.0f, 0.96f, 0.80f, 0.95f, true);
            }
        }
#endif
    }

    if (!mui_owns && w->mode == MODE_START) {
      if (!w->tut_open && !w->shop_open) {
        push_text(&batch_world, as, save_btn_ctrl(&w->save) ? "BTNS" : "DRAG",
                  ui->btn_ctrl_top.x + ui->btn_ctrl_top.w * 0.5f, ui->btn_ctrl_top.y + 13.0f * uis,
                  13.5f * uis, 0, UI_CREAM_RGB, 0.96f, false);
        push_text(&batch_world, as, save_wrap(&w->save) ? "WRAP: ON" : "WRAP: OFF",
                  ui->btn_wrap_top.x + ui->btn_wrap_top.w * 0.5f, ui->btn_wrap_top.y + 14.0f * uis,
                  13.5f * uis, 0, UI_CREAM_RGB, 0.96f, false);
        push_text(&batch_world, as, "BOUNCE UP", sw * 0.5f, sh * 0.11f, 52.0f * uis, 0, 1.0f, 0.99f, 0.95f, 1.0f, true);
        push_text(&batch_world, as, "Climb the sunlit sky. Don't fall.", sw * 0.5f, sh * 0.195f, 16.0f * uis, 0, 1.0f, 0.97f, 0.92f, 0.92f, true);
        float p_dy = (w->pressed_btn == 1) ? 3.5f * uis : 0.0f;
        push_text(&batch_world, as, "PLAY", sw * 0.5f, ui->btn_play.y + 17.0f * uis + p_dy, 26.0f * uis, 0, UI_DARK_RGB, 1.0f, false);

        const char *labels[4] = { "Solid", "Spring", "Moving", "Fragile" };
        float leg_x0 = (sw - 332.0f * uis) * 0.5f;
        for (int k = 0; k < 4; k++) {
            push_text(&batch_world, as, labels[k], leg_x0 + (44.0f + 81.0f * (float)k) * uis, sh * 0.525f + 53.0f * uis,
                      13.0f * uis, 0, 0.92f, 0.92f, 0.96f, 0.92f, false);
        }
        if (w->save.count > 0u) {
            float hs_y = sh * 0.65f, hs_x = (sw - 280.0f * uis) * 0.5f;
            push_text(&batch_world, as, "HIGH SCORES", sw * 0.5f, hs_y + 12.0f * uis, 12.5f * uis, 0, 0.78f, 0.76f, 0.88f, 0.85f, false);
            for (uint32_t i = 0; i < w->save.count; i++) {
                float ry = hs_y + (36.0f + 24.0f * (float)i) * uis;
                snprintf(buf, sizeof buf, "%u.", i + 1u);
                push_text(&batch_world, as, buf, hs_x + 22.0f * uis, ry, 14.5f * uis, -1, 0.70f, 0.68f, 0.82f, 0.80f, false);
                snprintf(buf, sizeof buf, "%d", w->save.scores[i].score);
                push_text(&batch_world, as, buf, hs_x + 52.0f * uis, ry, 15.5f * uis, -1, 0.99f, 0.97f, 0.92f, 0.98f, false);
                snprintf(buf, sizeof buf, "%dm", w->save.scores[i].alt_m);
                push_text(&batch_world, as, buf, hs_x + 258.0f * uis, ry, 13.5f * uis, 1, 0.78f, 0.78f, 0.88f, 0.75f, false);
            }
        }

        for (int s = 0; s < COS_SLOT_COUNT; s++) {
            Rect r = ui->cos_btn[s];
            if (w->pressed_btn == 20 + s) r.y += 1.5f * uis;
            uint32_t have = cosmetic_unlocked_count(&w->save, (CosSlot)s);
            uint32_t pos  = cosmetic_equipped_pos(&w->save, (CosSlot)s);
            snprintf(buf, sizeof buf, "%s %u/%u", COS_SLOT_LABELS[s], pos, have);
            push_text(&batch_world, as, buf, r.x + r.w * 0.5f, r.y + 3.0f * uis, 8.5f * uis, 0,
                      0.82f, 0.80f, 0.92f, 0.90f, false);
            push_text(&batch_world, as, COS_DEFS[w->save.equipped[s]].label,
                      r.x + r.w * 0.5f, r.y + 15.0f * uis, 12.5f * uis, 0,
                      1.0f, 0.98f, 0.92f, 0.98f, false);
        }
      }
        if (!w->tut_open && !w->shop_open) {
            Rect hb = ui->btn_help;
            if (w->pressed_btn == 25) hb.y += 1.5f * uis;
            push_text(&batch_world, as, "?", hb.x + hb.w * 0.5f, hb.y + 9.0f * uis, 24.0f * uis, 0, UI_GOLD_RGB, 1.0f, false);
            Rect sb3 = ui->btn_shop;
            if (w->pressed_btn == 26) sb3.y += 1.5f * uis;
            push_text(&batch_world, as, "SHOP", sb3.x + sb3.w * 0.5f + 8.0f * uis, sb3.y + 14.0f * uis, 13.5f * uis, 0, UI_CREAM_RGB, 0.96f, false);
        } else if (w->tut_open) {
            Rect tc = ui->tut_card;
            push_text(&batch_world, as, "HOW TO PLAY", sw * 0.5f, tc.y + 16.0f * uis, 24.0f * uis, 0, 1.0f, 0.99f, 0.95f, 1.0f, true);
            const char *tut_lines[5] = {
                "Drag to steer Mochi",
                "Bounce! Don't fall.",
                "Springs launch you high",
                "Stars +50 points",
                "Fragile breaks fast!",
            };
            for (int k = 0; k < 5; k++) {
                float ry = tc.y + (86.0f + 44.0f * (float)k) * uis;
                push_text(&batch_world, as, tut_lines[k], tc.x + 132.0f * uis, ry - 7.0f * uis,
                          13.5f * uis, -1, 0.95f, 0.94f, 0.98f, 0.98f, false);
            }
            snprintf(buf, sizeof buf, "%d lives - climb as high as you can!", 3 + (int)w->save.max_lives_up);
            push_text(&batch_world, as, buf, sw * 0.5f, tc.y + 288.0f * uis,
                      12.5f * uis, 0, 0.82f, 0.80f, 0.92f, 0.95f, false);
            float tb_dy = (w->pressed_btn == 24) ? 3.5f * uis : 0.0f;
            push_text(&batch_world, as, save_tutorial_done(&w->save) ? "GOT IT!" : "PLAY!",
                      sw * 0.5f, ui->btn_tut.y + 13.0f * uis + tb_dy, 20.0f * uis, 0, UI_DARK_RGB, 1.0f, false);
        }
        if (w->shop_open) {
            Rect sc3 = ui->shop_card;
            push_text(&batch_world, as, "SHOP", sw * 0.5f, sc3.y + 12.0f * uis, 22.0f * uis, 0, 1.0f, 0.99f, 0.95f, 1.0f, true);
            snprintf(buf, sizeof buf, "COINS: %u", w->save.coins);
            push_text(&batch_world, as, buf, sw * 0.5f, sc3.y + 42.0f * uis, 14.5f * uis, 0, 1.0f, 0.84f, 0.30f, 1.0f, false);
            static const char *const TAB_NAMES[6] = { "CHARS", "HEAD", "FACE", "NECK", "BACK", "UPGR" };
            for (int t = 0; t < 6; t++) {
                Rect r = ui->shop_tab_btn[t];
                bool act = (w->shop_tab == (uint8_t)t);
                push_text(&batch_world, as, TAB_NAMES[t], r.x + r.w * 0.5f, r.y + 8.0f * uis, 9.5f * uis, 0,
                          act ? 0.15f : 0.95f, act ? 0.11f : 0.94f, act ? 0.22f : 0.98f, 1.0f, false);
            }
            if (w->shop_tab == 5u) {
                Rect lr = ui->shop_life_up;
                if (w->save.max_lives_up < 3u) {
                    uint32_t price = 120u * (1u + (uint32_t)w->save.max_lives_up);
                    snprintf(buf, sizeof buf, "MAX HEARTS %d->%d (%u)", 3 + w->save.max_lives_up, 4 + w->save.max_lives_up, price);
                } else {
                    snprintf(buf, sizeof buf, "MAX HEARTS: 6 (MAXED)");
                }
                push_text(&batch_world, as, buf, lr.x + lr.w * 0.5f + 10.0f * uis, lr.y + 18.0f * uis, 14.0f * uis, 0, 1.0f, 0.96f, 0.94f, 0.98f, false);
                mu_bignum_to_short(&w->save.totals.score, bignum_buf, sizeof bignum_buf);
                snprintf(buf, sizeof buf, "JOURNEY SCORE: %s", bignum_buf);
                push_text(&batch_world, as, buf, sw * 0.5f, sc3.y + 194.0f * uis, 15.0f * uis, 0, 1.0f, 0.98f, 0.94f, 0.95f, false);
                mu_bignum_to_short(&w->save.totals.birds, bignum_buf, sizeof bignum_buf);
                snprintf(buf, sizeof buf, "BIRDS FREED: %s", bignum_buf);
                push_text(&batch_world, as, buf, sw * 0.5f, sc3.y + 220.0f * uis, 15.0f * uis, 0, 0.72f, 0.94f, 1.0f, 0.95f, false);
                mu_bignum_to_short(&w->save.totals.coins, bignum_buf, sizeof bignum_buf);
                snprintf(buf, sizeof buf, "LIFETIME COINS: %s", bignum_buf);
                push_text(&batch_world, as, buf, sw * 0.5f, sc3.y + 246.0f * uis, 13.5f * uis, 0, 1.0f, 0.84f, 0.30f, 0.90f, false);
                push_text(&batch_world, as, "52 CHARACTERS  |  104 COSMETICS", sw * 0.5f, sc3.y + 284.0f * uis, 11.5f * uis, 0, 0.88f, 0.86f, 0.96f, 0.85f, false);
            } else {
                static const int TAB_OFFS[5]   = { 0, 0, 28, 52, 78 };
                static const int TAB_COUNTS[5] = { CHAR_COUNT, 28, 24, 26, 26 };
                for (int g = 0; g < 8; g++) {
                    int local_i = (int)w->shop_page * 8 + g;
                    if (local_i >= TAB_COUNTS[w->shop_tab]) continue;
                    Rect r = ui->shop_grid[g];
                    bool owned;
                    uint32_t price;
                    if (w->shop_tab == 0u) {
                        owned = (w->save.char_owned_mask & (1ull << local_i)) != 0ull;
                        price = gen_char_price(local_i);
                        push_text(&batch_world, as, GEN_CHAR_NAMES[local_i], r.x + r.w * 0.5f, r.y + 72.0f * uis, 8.2f * uis, 0,
                                  0.95f, 0.94f, 0.98f, 0.96f, false);
                    } else {
                        int cos_idx = TAB_OFFS[w->shop_tab] + local_i;
                        owned = save_cos_owned(&w->save, cos_idx);
                        price = gen_cos_price(cos_idx);
                        snprintf(buf, sizeof buf, "#%d", local_i + 1);
                        push_text(&batch_world, as, buf, r.x + r.w * 0.5f, r.y + 72.0f * uis, 9.0f * uis, 0,
                                  0.95f, 0.94f, 0.98f, 0.96f, false);
                    }
                    if (!owned) {
                        snprintf(buf, sizeof buf, "%u", price);
                        push_text(&batch_world, as, buf, r.x + r.w * 0.5f, r.y + 5.0f * uis, 9.5f * uis, 0, 1.0f, 0.84f, 0.30f, 0.96f, false);
                    }
                }
                int pages = (TAB_COUNTS[w->shop_tab] + 7) / 8;
                push_text(&batch_world, as, "< PREV", ui->shop_prev.x + ui->shop_prev.w * 0.5f, ui->shop_prev.y + 10.0f * uis, 11.5f * uis, 0, 0.96f, 0.95f, 0.98f, 0.96f, false);
                snprintf(buf, sizeof buf, "%d / %d", (int)w->shop_page + 1, pages);
                push_text(&batch_world, as, buf, sw * 0.5f, ui->shop_prev.y + 10.0f * uis, 13.0f * uis, 0, UI_CREAM_RGB, 0.96f, false);
                push_text(&batch_world, as, "NEXT >", ui->shop_next.x + ui->shop_next.w * 0.5f, ui->shop_next.y + 10.0f * uis, 11.5f * uis, 0, 0.96f, 0.95f, 0.98f, 0.96f, false);
            }
            float sh_dy2 = (w->pressed_btn == 27) ? 3.5f * uis : 0.0f;
            push_text(&batch_world, as, "CLOSE", sw * 0.5f, ui->shop_close.y + 11.0f * uis + sh_dy2, 18.0f * uis, 0, UI_DARK_RGB, 1.0f, false);
        }
#ifdef MUGFX_DIAGNOSTICS
        if (!w->tut_open && !w->shop_open) {
        push_text(&batch_world, as, "DEBUG BUILD", 74.0f * uis + 59.0f * uis, ui->safe_top + 70.0f * uis, 11.5f * uis, 0, 1.0f, 0.86f, 0.44f, 0.95f, false);
        push_sdf_box(&batch_world, (Rect){ 74.0f * uis, ui->safe_top + 64.0f * uis, 118.0f * uis, 24.0f * uis },
                     11.0f * uis, 1.2f * uis, UI_DARK_RGB, 0.72f, UI_GOLD_RGB);
        }
#endif
    } else if (!mui_owns && w->mode == MODE_PAUSED) {
        push_text(&batch_world, as, "PAUSED", sw * 0.5f, sh * 0.22f, 34.0f * uis, 0, 1.0f, 0.97f, 0.92f, 1.0f, true);
        push_text(&batch_world, as, "RESUME", sw * 0.5f, ui->btn_resume.y + 12.0f * uis, 20.0f * uis, 0, UI_DARK_RGB, 1.0f, false);
        push_text(&batch_world, as, "RESTART", sw * 0.5f, ui->btn_restart.y + 13.0f * uis, 18.0f * uis, 0, 0.95f, 0.94f, 0.98f, 0.95f, false);
        push_text(&batch_world, as, save_muted(&w->save) ? "SOUND: OFF" : "SOUND: ON",
                  sw * 0.5f, ui->btn_sound_modal.y + 13.0f * uis, 18.0f * uis, 0, 0.90f, 0.89f, 0.96f, 0.90f, false);
        push_text(&batch_world, as, save_wrap(&w->save) ? "EDGE WRAP: ON" : "EDGE WRAP: OFF",
                  sw * 0.5f, ui->btn_wrap_modal.y + 13.0f * uis, 18.0f * uis, 0, 0.90f, 0.89f, 0.96f, 0.90f, false);
        push_text(&batch_world, as, save_btn_ctrl(&w->save) ? "CONTROLS: BUTTONS" : "CONTROLS: DRAG",
                  sw * 0.5f, ui->btn_ctrl_modal.y + 13.0f * uis, 17.5f * uis, 0, 0.90f, 0.89f, 0.96f, 0.90f, false);
        snprintf(buf, sizeof buf, "BTN OPACITY: %u%%", (unsigned)(w->save.btn_opacity ? w->save.btn_opacity : 50u));
        push_text(&batch_world, as, buf, sw * 0.5f, ui->btn_opacity_modal.y + 13.0f * uis, 17.5f * uis, 0, 0.90f, 0.89f, 0.96f, 0.90f, false);
        push_text(&batch_world, as, "MENU", sw * 0.5f, ui->btn_menu.y + 13.0f * uis, 18.0f * uis, 0, 0.92f, 0.90f, 0.95f, 1.0f, false);
    } else if (!mui_owns && w->mode == MODE_GAMEOVER) {
        push_text(&batch_world, as, "GAME OVER", sw * 0.5f, sh * 0.195f, 34.0f * uis, 0, 1.0f, 0.97f, 0.92f, 1.0f, true);
        if (w->is_new_best) push_text(&batch_world, as, "NEW HIGH SCORE", sw * 0.5f, sh * 0.260f, 13.0f * uis, 0, UI_DARK_RGB, 1.0f, false);
        snprintf(buf, sizeof buf, "%d", (int32_t)floorf(w->display_score + 0.5f));
        push_text(&batch_world, as, buf, sw * 0.5f, sh * 0.31f, 62.0f * uis, 0, 0.99f, 0.78f, 0.32f, 1.0f, true);
        if (w->unlock_note[0] != '\0') {
            push_text(&batch_world, as, w->unlock_note, sw * 0.5f, sh * 0.392f, 13.5f * uis, 0, 1.0f, 0.86f, 0.42f, 1.0f, false);
        }
        push_text(&batch_world, as, "PLAY AGAIN", ui->btn_replay.x + ui->btn_replay.w * 0.5f, ui->btn_replay.y + 18.0f * uis, 20.0f * uis, 0, UI_DARK_RGB, 1.0f, false);
        push_text(&batch_world, as, "MENU", ui->btn_menu_go.x + ui->btn_menu_go.w * 0.5f, ui->btn_menu_go.y + 18.0f * uis, 20.0f * uis, 0, 0.92f, 0.90f, 0.95f, 1.0f, false);

        if (w->save.count > 0u) {
            float hs_y = sh * 0.55f, hs_x = (sw - 266.0f * uis) * 0.5f;
            push_text(&batch_world, as, "TOP SCORES", sw * 0.5f, hs_y + 11.0f * uis, 12.0f * uis, 0, 0.76f, 0.74f, 0.86f, 0.85f, false);
            bool hl_done = false;
            for (uint32_t i = 0; i < w->save.count; i++) {
                bool hl = (!hl_done && w->save.scores[i].score == w->score && w->score > 0);
                if (hl) hl_done = true;
                float ry = hs_y + (34.0f + 23.0f * (float)i) * uis;
                float cr = hl ? 0.99f : 0.94f, cg = hl ? 0.78f : 0.93f, cb = hl ? 0.32f : 0.97f;
                snprintf(buf, sizeof buf, "%u.", i + 1u);
                push_text(&batch_world, as, buf, hs_x + 20.0f * uis, ry, 14.0f * uis, -1, cr, cg, cb, hl ? 1.0f : 0.70f, false);
                snprintf(buf, sizeof buf, "%d", w->save.scores[i].score);
                push_text(&batch_world, as, buf, hs_x + 48.0f * uis, ry, 15.0f * uis, -1, cr, cg, cb, 0.96f, false);
                snprintf(buf, sizeof buf, "%dm", w->save.scores[i].alt_m);
                push_text(&batch_world, as, buf, hs_x + 246.0f * uis, ry, 13.0f * uis, 1, cr, cg, cb, 0.75f, false);
            }
        }
    } else if (w->mode == MODE_NET_LOBBY) {
        push_text(&batch_world, as, "LAN RACE", sw * 0.5f, sh * 0.17f, 34.0f * uis, 0, 1.0f, 0.97f, 0.92f, 1.0f, true);
        push_text(&batch_world, as, w->net_status, sw * 0.5f, sh * 0.215f, 14.0f * uis, 0, 0.88f, 0.86f, 0.95f, 0.95f, false);
        push_text(&batch_world, as, "HOST GAME", sw * 0.5f, ui->btn_net_host.y + 13.0f * uis, 18.0f * uis, 0, 0.95f, 0.94f, 0.98f, 0.95f, false);
        push_text(&batch_world, as, "FIND GAMES", sw * 0.5f, ui->btn_net_scan.y + 13.0f * uis, 18.0f * uis, 0, 0.95f, 0.94f, 0.98f, 0.95f, false);
        if (net_hosting(w)) {
            if (w->net_limit_dist_m > 0)
                snprintf(buf, sizeof buf, "DISTANCE: %dm", (int)w->net_limit_dist_m);
            else
                snprintf(buf, sizeof buf, "DISTANCE: LIMITLESS");
            push_text(&batch_world, as, buf, sw * 0.5f, ui->btn_net_dist.y + 13.0f * uis, 17.0f * uis, 0, 0.95f, 0.94f, 0.98f, 0.95f, false);
            if (w->net_limit_time_s > 0)
                snprintf(buf, sizeof buf, "TIME: %d:%02d", (int)(w->net_limit_time_s / 60), (int)(w->net_limit_time_s % 60));
            else
                snprintf(buf, sizeof buf, "TIME: LIMITLESS");
            push_text(&batch_world, as, buf, sw * 0.5f, ui->btn_net_time.y + 13.0f * uis, 17.0f * uis, 0, 0.95f, 0.94f, 0.98f, 0.95f, false);
        } else {
            push_text(&batch_world, as, "DISTANCE: HOST SETS", sw * 0.5f, ui->btn_net_dist.y + 13.0f * uis, 17.0f * uis, 0, 0.88f, 0.86f, 0.95f, 0.9f, false);
            push_text(&batch_world, as, "TIME: HOST SETS", sw * 0.5f, ui->btn_net_time.y + 13.0f * uis, 17.0f * uis, 0, 0.88f, 0.86f, 0.95f, 0.9f, false);
        }
        {
            bool can_start = (net_hosting(w) && w->remote_count >= 1u);
            push_text(&batch_world, as, "START RACE", sw * 0.5f, ui->btn_net_start.y + 13.0f * uis, 18.0f * uis, 0,
                      can_start ? 0.15f : 0.92f, can_start ? 0.11f : 0.90f, can_start ? 0.22f : 0.95f, 1.0f, false);
        }
        push_text(&batch_world, as, "BACK", sw * 0.5f, ui->btn_net_back.y + 13.0f * uis, 18.0f * uis, 0, 0.92f, 0.90f, 0.95f, 1.0f, false);
        if (net_hosting(w)) {
            snprintf(buf, sizeof buf, "ROOM CODE: %05u", (unsigned)w->net.room_code);
            push_text(&batch_world, as, buf, sw * 0.5f, ui->host_rows[0].y - 8.0f * uis, 16.0f * uis, 0, 0.55f, 0.90f, 0.98f, 0.95f, false);
            push_text(&batch_world, as, "FRIENDS TAP FIND GAMES", sw * 0.5f, ui->host_rows[0].y + 20.0f * uis, 12.0f * uis, 0, 0.88f, 0.86f, 0.95f, 0.8f, false);
        }
        if (net_scanning(w)) {
            uint32_t hc = mu_net_host_count(&w->net);
            if (hc > 4u) hc = 4u;
            for (uint32_t hr = 0; hr < hc; ++hr) {
                mu_net_host_info info = mu_net_host_at(&w->net, hr);
                snprintf(buf, sizeof buf, "ROOM %05u", (unsigned)info.room_code);
                push_text(&batch_world, as, buf, sw * 0.5f, ui->host_rows[hr].y + 9.0f * uis, 15.0f * uis, 0, UI_DARK_RGB, 1.0f, false);
            }
            if (hc == 0u) {
                push_text(&batch_world, as, "SEARCHING FOR GAMES ON WI-FI...", sw * 0.5f, ui->host_rows[0].y + 9.0f * uis, 14.0f * uis, 0, 0.88f, 0.86f, 0.95f, 0.85f, false);
            }
        }
    }

    if (w->mode == MODE_NET_COUNTDOWN) {
        int32_t n = (int32_t)ceilf(w->countdown_t);
        if (n < 1) n = 1;
        if (n > 3) n = 3;
        snprintf(buf, sizeof buf, "%d", (int)n);
        push_text(&batch_world, as, buf, sw * 0.5f, sh * 0.40f, 84.0f * uis, 0, 1.0f, 0.97f, 0.92f, 1.0f, true);
        push_text(&batch_world, as, "GET READY", sw * 0.5f, sh * 0.34f, 18.0f * uis, 0, 0.88f, 0.86f, 0.95f, 0.95f, false);
    }

    uint32_t ui_text_count = (batch_world.count / 4u) - ui_text_start;

    Range ubo_rng  = RANGE_AT(res->frame_bufs[slot], 0, ubo_sz);
    Range sp_vtx   = RANGE_AT(res->frame_bufs[slot], sp_off, MU_MAX(batch_world.count, 1u) * sizeof(SpriteVert));
    Range bl_vtx   = RANGE_AT(res->frame_bufs[slot], bl_off, MU_MAX(bv_cnt, 1u) * sizeof(BlobVert));
    Range qidx_rng = RANGE(res->quad_idx_buf, MAX_QUAD_INDICES * sizeof(uint16_t));

    BouncePush base_push = {
        .view = { (float)disp_w, (float)disp_h, w->scale, w->logical_h },
        .cam  = { 0.0f, rcam_y, w->shake_x, w->shake_y },
    };

    uint32_t bw = MU_MAX(disp_w >> 2, 1u);
    uint32_t bh = MU_MAX(disp_h >> 2, 1u);

    fg_begin(app->fg);
    FgImage  fg_sky   = fg_rt(app->fg, bw, bh, FMT_RGBA8_UNORM);
    FgImage  fg_scene = fg_rt(app->fg, disp_w, disp_h, FMT_RGBA8_UNORM);
    FgImage  fg_bloom = fg_rt(app->fg, bw, bh, FMT_RGBA8_UNORM);
    FgImage  fg_paper = fg_import(app->fg, as->paper_img);
    FgImage  fg_atlas = fg_import(app->fg, as->atlas_img);
    FgImage  fg_font  = fg_import(app->fg, as->font_img);
    FgImage  fg_swap  = fg_swapchain(app->fg, frame_image(g));
    FgBuffer fg_fbuf  = fg_buf(app->fg, res->frame_bufs[slot]);
    FgBuffer fg_qidx  = fg_buf(app->fg, res->quad_idx_buf);

    FG_PASS(app->fg, p, .name = "sky", .pipe = res->pipe_sky,
            .colors  = { rt_clear(fg_sky, 0, 0, 0, 1) },
            .images  = { tex(fg_paper) },
            .buffers = { ubo_stages(fg_fbuf, STAGE_FRAGMENT) }) {
        bind_uniform_buffer(p, ubo_rng);
        fg_bind_sampler_at(p, 0, res->samp_lin);
        fg_bind_sampler_at(p, 1, res->samp_rep);
        fg_bind_tex_at(app->fg, p, 0, fg_paper);
        if (perf_mode != 1) draw_push(p, base_push, 3, 1);
    }

    BouncePush bg = base_push;
    bg.u0 = 1u;
    FG_PASS(app->fg, p, .name = "scene", .pipe = res->pipe_sky,
            .colors  = { rt_clear(fg_scene, 0, 0, 0, 1) },
            .images  = { tex(fg_sky), tex(fg_atlas) },
            .buffers = { ubo_stages(fg_fbuf, STAGE_FRAGMENT),
                         { .buffer = fg_fbuf, .access = FG_READ_VERTEX, .stages = STAGE_VERTEX_INPUT },
                         { .buffer = fg_qidx, .access = FG_READ_INDEX,  .stages = STAGE_VERTEX_INPUT } }) {
        bind_uniform_buffer(p, ubo_rng);
        fg_bind_sampler_at(p, 0, res->samp_lin);
        fg_bind_sampler_at(p, 1, res->samp_rep);
        fg_bind_tex_at(app->fg, p, 0, fg_sky);
        draw_push(p, bg, 3, 1);

        if (world_pre_count > 0u || world_add_count > 0u || hero_back_count > 0u ||
            face_count > 0u || fore_count > 0u) {
            bind_index_buffer(p, qidx_rng, INDEX_U16);
            fg_bind_tex_at(app->fg, p, 7, fg_atlas);
        }
        if (world_pre_count > 0u) {
            bind_pipe(p, res->pipe_sprite);
            bind_vertex_buffers(p, sp_vtx, RANGE_NIL);
            draw_indexed(p, BYTE_SPAN(base_push), world_pre_count * 6u, 1u, world_pre_start * 6u, 0);
        }
        if (world_add_count > 0u) {
            bind_pipe(p, res->pipe_sprite_add);
            bind_vertex_buffers(p, sp_vtx, RANGE_NIL);
            draw_indexed(p, BYTE_SPAN(base_push), world_add_count * 6u, 1u, world_add_start * 6u, 0);
        }
        if (hero_back_count > 0u) {
            bind_pipe(p, res->pipe_sprite);
            bind_vertex_buffers(p, sp_vtx, RANGE_NIL);
            draw_indexed(p, BYTE_SPAN(base_push), hero_back_count * 6u, 1u, hero_back_start * 6u, 0);
        }
        if (bv_cnt > 0u) {
            bind_pipe(p, res->pipe_blob);
            bind_vertex_buffers(p, bl_vtx, RANGE_NIL);
            draw_push(p, base_push, bv_cnt, 1);
        }
        if (face_count > 0u) {
            bind_pipe(p, res->pipe_sprite);
            bind_vertex_buffers(p, sp_vtx, RANGE_NIL);
            draw_indexed(p, BYTE_SPAN(base_push), face_count * 6u, 1u, face_start * 6u, 0);
        }
        if (fore_count > 0u) {
            bind_pipe(p, res->pipe_sprite);
            bind_vertex_buffers(p, sp_vtx, RANGE_NIL);
            draw_indexed(p, BYTE_SPAN(base_push), fore_count * 6u, 1u, fore_start * 6u, 0);
        }
    }
    BouncePush bp = base_push;
    bp.extra[0] = w->bloom_boost;
    bp.extra[1] = 1.0f / (float)disp_w;
    bp.extra[2] = 1.0f / (float)disp_h;
    FG_PASS(app->fg, p, .name = "bloom_pre", .pipe = res->pipe_bloom_pre,
            .colors  = { rt_clear(fg_bloom, 0, 0, 0, 1) },
            .images  = { tex(fg_scene) },
            .buffers = { ubo_stages(fg_fbuf, STAGE_FRAGMENT) }) {
        bind_uniform_buffer(p, ubo_rng);
        fg_bind_sampler_at(p, 0, res->samp_lin);
        fg_bind_tex_at(app->fg, p, 0, fg_scene);
        if (perf_mode != 2) draw_push(p, bp, 3, 1);
    }
    Format ffmt = frame_format(g);
    BouncePush cp = base_push;
    /* Night gets extra bloom so the lanterns read as light sources against a
       nearly black environment; the scene itself stays dark. */
    cp.extra[0] = 0.12f + 0.13f * w->bloom_boost + 0.17f * night_mask;
    cp.extra[1] = 1.3f / (float)bw;
    cp.extra[2] = 1.3f / (float)bh;
    cp.u2       = (uint32_t)tf;
    cp.u3       = (ffmt == FMT_RGBA8_SRGB || ffmt == FMT_BGRA8_SRGB) ? 1u : 0u;

    FG_PASS(app->fg, p, .name = "composite", .pipe = res->pipe_comp,
            .colors  = { rt_write(fg_swap) },
            .images  = { tex(fg_scene), tex(fg_bloom), tex(fg_atlas), tex(fg_font) },
            .buffers = { ubo_stages(fg_fbuf, STAGE_FRAGMENT),
                         { .buffer = fg_fbuf, .access = FG_READ_VERTEX, .stages = STAGE_VERTEX_INPUT },
                         { .buffer = fg_qidx, .access = FG_READ_INDEX,  .stages = STAGE_VERTEX_INPUT } }) {
        bind_uniform_buffer(p, ubo_rng);
        fg_bind_sampler_at(p, 0, res->samp_lin);
        fg_bind_tex_at(app->fg, p, 0, fg_scene);
        fg_bind_tex_at(app->fg, p, 1, fg_bloom);
        if (perf_mode != 3) draw_push(p, cp, 3, 1);

        if (ui_atlas_count > 0u || ui_text_count > 0u) {
            BouncePush up = base_push;
            up.u0 = 1u;
            up.u2 = (uint32_t)tf;
            bind_pipe(p, res->pipe_ui);
            bind_vertex_buffers(p, sp_vtx, RANGE_NIL);
            bind_index_buffer(p, qidx_rng, INDEX_U16);
            if (ui_atlas_count > 0u) {
                fg_bind_tex_at(app->fg, p, 7, fg_atlas);
                draw_indexed(p, BYTE_SPAN(up), ui_atlas_count * 6u, 1u, ui_atlas_start * 6u, 0);
            }
            if (ui_text_count > 0u) {
                fg_bind_tex_at(app->fg, p, 7, fg_font);
                draw_indexed(p, BYTE_SPAN(up), ui_text_count * 6u, 1u, ui_text_start * 6u, 0);
            }
        }
    }
    if (MU_UNLIKELY(!fg_execute(app->fg, NULL))) {
        LOGE(TAG, "fg_execute failed: %s", gpu_error(g));
    }
}

/* ============================================================
 * ANDROID ENTRYPOINT
 * ============================================================ */

void android_main(struct android_app *native) {
    AndroidApp app = {0};
    GpuDesc desc = {
        .name = "bounceup",
        .vsync = true,
        .enable_async_frames = true,
        .handle_surface_pre_rotation = true,
        .size_of_cpu_pool       = 4u << 20,
        .size_of_gpu_pool       = 64u << 20,
        .size_of_transient_pool = 8u << 20,
        .size_of_staging_pool   = 32u << 20,
#ifdef MUGFX_DIAGNOSTICS
        .enable_graphics_profiler = true,
#endif
#ifdef ENABLE_VALIDATION
        .enable_validation = true,
#endif
    };
    if (!app_start_desc(&app, native, &desc)) return;

    char cache_path[512];
    bool has_cache = app_data_path(native, "bounceup_pipe.bin", cache_path, sizeof cache_path);
    if (has_cache) (void)mugfx_cache_file_load(app.gpu, cache_path, 2u);

    static GameWorld world; /* static: avoids blowing Android NativeActivity thread stack */
    static GpuRes res;
    memset(&world, 0, sizeof world);
    mu_net_init(&world.net);
    init_gpu_res(&app, &res);
    if (!res.ready) { app_quit(&app); return; }

    const double inv_freq = 1.0 / mu_time_freq();
    mu_pcg32_init(&world.rng, mu_time_now(), 0xB0DCAFE1u);
    save_load(native, &world.save);

    static AudioSys audio; /* static: mu_audio_context is large */
    audio_init(&audio);
    atomic_store_explicit(&audio.muted, save_muted(&world.save), memory_order_relaxed);

    GpuInfo info = gpu_info(app.gpu);
    uint32_t disp_w = 0u, disp_h = 0u;
    display_extent(app.gpu, info, &disp_w, &disp_h, NULL);
    world.scale     = (float)disp_w / LOGICAL_W;
    world.logical_h = (float)disp_h / world.scale;
    world_reset(&world, false);
    world.tut_open = !save_tutorial_done(&world.save);

    mui_app_init(&g_mui_app, &app, app.gpu, &world, &audio, &res, disp_w, disp_h,
                 (float)disp_w / LOGICAL_W);

    uint64_t last_t = mu_time_now();
    bool was_paused = false;

    while (app_poll(&app)) {
        if (app.paused || !app.focused) {
            if (!was_paused) {
                audio_pause(&audio);
                if (world.mode == MODE_PLAYING) world.mode = MODE_PAUSED;
                was_paused = true;
            }
        } else if (was_paused) {
            audio_resume(&audio);
            was_paused = false;
            last_t = mu_time_now();
        }

        if (!app_begin(&app)) { last_t = mu_time_now(); continue; }

        info = gpu_info(app.gpu);
        SurfaceTransform tf = TRANSFORM_IDENTITY;
        display_extent(app.gpu, info, &disp_w, &disp_h, &tf);
        world.scale     = (float)disp_w / LOGICAL_W;
        world.logical_h = (float)disp_h / world.scale;

        UiLayout ui = compute_ui_layout(disp_w, disp_h, save_btn_lift(&world.save));

        uint64_t cur_t = mu_time_now();
        float dt = (float)((double)(cur_t - last_t) * inv_freq);
        last_t = cur_t;
        if (dt < 0.0f) dt = 0.0f;
        if (dt > 0.10f) dt = 0.10f;

        /* mui owns menu/tutorial/shop/pause/game-over; legacy input only
         * drives gameplay (steering, HUD buttons, debug) while playing. */
        g_mui_app.plat.fw = disp_w;
        g_mui_app.plat.fh = disp_h;
        g_mui_app.plat.scale_v = (float)disp_w / LOGICAL_W;
        /* LAN lobby/countdown are legacy-drawn (no mui screen owns them),
           so they take the handle_input path like gameplay. */
        bool mui_active = (world.mode != MODE_PLAYING &&
                           world.mode != MODE_NET_LOBBY &&
                           world.mode != MODE_NET_COUNTDOWN);
        if (mui_active && g_mui_app.ui) {
            if (app.input.back_pressed) mui_back_pressed(&g_mui_app);
            mui_sync_dynamic(&g_mui_app);
            mui_new_frame(g_mui_app.ui, dt);
            mui_layout(g_mui_app.ui);
            mui_paint(g_mui_app.ui);
        } else {
            handle_input(&app, &world, &audio, &ui);
        }
#ifdef MUGFX_DIAGNOSTICS
        if (dt > 0.0005f) {
            float inst_fps = 1.0f / dt;
            world.dbg_fps = (world.dbg_fps <= 1.0f) ? inst_fps : lerpf(world.dbg_fps, inst_fps, 0.08f);
        }
        {
            FrameStats fs = frame_stats(app.gpu);
            world.dbg_dt_valid   = fs.display_timing_valid;
            world.dbg_refresh_hz = fs.refresh_hz;
            world.dbg_margin_ms  = fs.present_margin_ms;
            world.dbg_misses     = fs.present_misses;
            world.dbg_rot_deg    = (uint32_t)tf * 90u;
        }
#endif

        net_pump(&world, &audio, native);
        step_world(&world, &audio, native, dt);
        draw_frame(&app, &res, &world, &ui);
        if (mui_active && g_mui_app.ui) {
            mui_render(g_mui_app.ui);
            mui_end_frame(g_mui_app.ui);
        }
        app_end(&app);
#ifdef MUGFX_DIAGNOSTICS
        {
            static uint32_t perf_frames;
            static double   perf_ms;
            perf_frames++;
            perf_ms += (double)dt * 1000.0;
            if (perf_frames >= 60u) {
                GpuProfileResult pr;
                bool have = gpu_profile_result(app.gpu, &pr);
                FrameStats fs = frame_stats(app.gpu);
                LOGI(TAG, "PERF 60f: wall=%.2fms gpu=%.2fms cpu=%.2fms gpu_valid=%d margin=%.2fms misses=%llu refresh=%.1fHz",
                     perf_ms / (double)perf_frames,
                     have ? pr.frame_gpu_ms : -1.0f,
                     have ? pr.frame_cpu_ms : -1.0f,
                     have ? (int)pr.frame_gpu_valid : -1,
                     fs.present_margin_ms,
                     (unsigned long long)fs.present_misses,
                     fs.refresh_hz);
                if (have)
                    for (uint32_t pi = 0; pi < pr.pass_count; ++pi)
                        LOGI(TAG, "PERF pass %s: %.2fms valid=%d",
                             pr.passes[pi].name, pr.passes[pi].gpu_ms,
                             (int)pr.passes[pi].gpu_valid);
                perf_frames = 0u;
                perf_ms     = 0.0;
            }
        }
#endif
    }

    audio_quit(&audio);
    if (app.gpu) {
        gpu_wait_idle(app.gpu);
        mui_app_destroy(&g_mui_app);
        if (has_cache) (void)mugfx_cache_file_save(app.gpu, cache_path, 2u);
        if (HANDLE_VALID(res.pipe_comp)) pipe_destroy(app.gpu, res.pipe_comp);
        if (HANDLE_VALID(res.pipe_ui))   pipe_destroy(app.gpu, res.pipe_ui);
        pipe_destroy(app.gpu, res.pipe_sky);
        pipe_destroy(app.gpu, res.pipe_sprite);
        pipe_destroy(app.gpu, res.pipe_sprite_add);
        pipe_destroy(app.gpu, res.pipe_blob);
        pipe_destroy(app.gpu, res.pipe_bloom_pre);
        sampler_destroy(app.gpu, res.samp_lin);
        sampler_destroy(app.gpu, res.samp_rep);
        for (uint32_t i = 0; i < 3u; i++) buffer_destroy(app.gpu, res.frame_bufs[i]);
        buffer_destroy(app.gpu, res.quad_idx_buf);
        image_destroy(app.gpu, res.assets.atlas_img);
        image_destroy(app.gpu, res.assets.paper_img);
        image_destroy(app.gpu, res.assets.font_img);
    }
    app_quit(&app);
}
