#pragma once
#include "GhostScene.h"

//GhostMods.h

enum GhostModTypeId { GHOST_MOD_SKY = 0, GHOST_MOD_COUNT };

// Order must match the table in GhostMods.cpp
enum SkyParam
{
    SKY_ENABLED = 0,
    SKY_TIME, SKY_SPEED, SKY_TWILIGHT, SKY_SUN_YAW,
    SKY_HIDE_SUN, SKY_HIDE_SUN_START, SKY_HIDE_SUN_END,
    SKY_HIDE_MOON, SKY_HIDE_MOON_START, SKY_HIDE_MOON_END, SKY_HIDE_FADE,
    SKY_DAY_ZENITH, SKY_DAY_HORIZON, SKY_NIGHT_ZENITH, SKY_NIGHT_HORIZON,
    SKY_HORIZON_HEIGHT, SKY_HORIZON_WIDTH, SKY_GRAD_EXP, SKY_GROUND, SKY_GROUND_BLEND, SKY_DUSK, SKY_DUSK_STRENGTH,
    SKY_SUN_COLOR, SKY_SUN_SIZE, SKY_SUN_INTENSITY, SKY_SUN_GLOW, SKY_SUN_GLOW_SIZE,
    SKY_MOON_COLOR, SKY_MOON_SIZE, SKY_MOON_INTENSITY,
    SKY_BRIGHTNESS,
    SKY_DAY_TEX, SKY_DAY_LAYOUT, SKY_DAY_OPACITY, SKY_DAY_BRIGHT, SKY_DAY_TINT, SKY_DAY_YAW,
    SKY_DAY_SCROLL, SKY_DAY_BLACK, SKY_DAY_CUTOFF, SKY_DAY_SOFT, SKY_DAY_FLIP,
    SKY_NIGHT_TEX, SKY_NIGHT_LAYOUT, SKY_NIGHT_OPACITY, SKY_NIGHT_BRIGHT, SKY_NIGHT_TINT, SKY_NIGHT_YAW,
    SKY_NIGHT_SCROLL, SKY_NIGHT_BLACK, SKY_NIGHT_CUTOFF, SKY_NIGHT_SOFT, SKY_NIGHT_FLIP,
    SKY_SHOW_GROUND,
    SKY_AMB_ENABLE, SKY_AMB_START, SKY_AMB_END, SKY_AMB_FADE,
    SKY_AMB_LEVEL,
    SKY_AMB_AUTO,
    SKY_AMB_HOUR0,
    SKY_AMB_HOUR23 = SKY_AMB_HOUR0 + 23,          // 24 consecutive hour values
    SKY_MOON_GLOW, SKY_MOON_GLOW_SIZE,
    SKY_SUN_TEX, SKY_SUN_TEX_SIZE, SKY_SUN_TEX_BRIGHT, SKY_SUN_TEX_ROT, SKY_SUN_TEX_BLACK, SKY_SUN_TEX_REPLACE,
    SKY_MOON_TEX, SKY_MOON_TEX_SIZE, SKY_MOON_TEX_BRIGHT, SKY_MOON_TEX_ROT, SKY_MOON_TEX_BLACK, SKY_MOON_TEX_REPLACE,
    SKY_CLOUD_TEX, SKY_CLOUD_OPACITY, SKY_CLOUD_COVERAGE, SKY_CLOUD_DENSITY_SRC, SKY_CLOUD_BRIGHT, SKY_CLOUD_TINT,
    SKY_CLOUD_TILING, SKY_CLOUD_HORIZON, SKY_CLOUD_SCROLL_U, SKY_CLOUD_SCROLL_V,
    SKY_CLOUD_VARIATION, SKY_CLOUD_VAR_FREQ, SKY_CLOUD_NIGHT_BLEND, SKY_CLOUD_NIGHT_BRIGHT,
    SKY_SUN_TEX_OPACITY, SKY_SUN_HALO, SKY_SUN_HALO_SIZE, SKY_SUN_HALO_OVERLAP, SKY_SUN_HALO_COLOR,
    SKY_MOON_TEX_OPACITY, SKY_MOON_HALO, SKY_MOON_HALO_SIZE, SKY_MOON_HALO_OVERLAP, SKY_MOON_HALO_COLOR,
    SKY_SUN_GLARE, SKY_SUN_GLARE_SIZE, SKY_SUN_GLARE_OVEREXP, SKY_SUN_GLARE_LOOK, SKY_SUN_GLARE_COLOR,
    SKY_MOON_GLARE, SKY_MOON_GLARE_SIZE, SKY_MOON_GLARE_OVEREXP, SKY_MOON_GLARE_LOOK, SKY_MOON_GLARE_COLOR,
    SKY_MOON_CUT_TEX, SKY_MOON_PHASE_SRC, SKY_MOON_CUT_AMOUNT, SKY_MOON_CUT_ANGLE, SKY_MOON_CUT_SOFT, SKY_MOON_DAY,
    SKY_BODY_ON, SKY_BODY_SIZE, SKY_BODY_BRIGHT, SKY_BODY_EDGE, SKY_BODY_LIMB,
    SKY_HEAT_TEX, SKY_HEAT_STRENGTH, SKY_HEAT_TILING,
    SKY_PLASMA, SKY_PLASMA_SPEED, SKY_PLASMA_SCALE,
    SKY_SCATTER, SKY_SCATTER_DENSITY, SKY_REFRACT,
    SKY_CAUSTIC, SKY_CAUSTIC_SCALE, SKY_CAUSTIC_SPEED,
    SKY_SSS, SKY_SSS_COLOR,
    SKY_SUN_GLARE_OPACITY, SKY_MOON_GLARE_OPACITY, SKY_GLARE_BEHIND_CLOUDS,
    SKY_TIME_ANIM, SKY_CLOUD_ANIM,
    SKY_STAR_ON, SKY_STAR_OPACITY, SKY_STAR_BRIGHT, SKY_STAR_DENSITY, SKY_STAR_SIZE,
    SKY_STAR_CLUSTER, SKY_STAR_CLUSTER_SCALE, SKY_STAR_COLOR,
    SKY_STAR_SPARKLE, SKY_STAR_SPARKLE_SPEED, SKY_STAR_GLARE, SKY_STAR_RAYS, SKY_GLARE_BLEED, SKY_CLOUD_HIDE_STARS,
    // ---- Sky Culling (append only, keeps old scene files valid) ----
    SKY_CULL_SUN, SKY_CULL_MOON, SKY_CULL_MARGIN,
    SKY_CULL_SUN_DISC, SKY_CULL_SUN_TEX, SKY_CULL_SUN_BODY, SKY_CULL_SUN_GLARE,
    SKY_CULL_MOON_DISC, SKY_CULL_MOON_TEX, SKY_CULL_MOON_GLARE,
    // ---- Star culling + dome region (Phase 2, append only) ----
    SKY_STAR_CULL, SKY_STAR_CULL_MARGIN,
    SKY_STAR_DOME, SKY_STAR_ELEV_MIN, SKY_STAR_ELEV_MAX,
    SKY_STAR_AZ_CENTER, SKY_STAR_AZ_WIDTH, SKY_STAR_DOME_FEATHER,
    SKY_PARAM_COUNT
};

struct GhostModType
{
    const char* name;          // shown in the palette
    const char* saveName;      // used in scene files
    int                   maxPerScene;   // 0 = unlimited
    const GhostParamDesc* params;
    int                   paramCount;
};

const GhostModType* GhostMods_Type(int typeId);                 // nullptr if unknown
int   GhostMods_FindByName(const char* saveName);               // -1 if unknown
int   GhostMods_ParamOffset(int typeId, int param);             // index into GhostModEntity::values
int   GhostMods_ValueCount(int typeId);
void  GhostMods_Defaults(int typeId, std::vector<float>& out);
void  GhostMods_Clamp(int typeId, int param, float* v);         // v = 1 or 3 floats, edited in place
inline int GhostParam_Count(const GhostParamDesc& d) { return d.kind == GHOST_PARAM_COLOR ? 3 : 1; }

// nullptr at the per-type or total limit
GhostModEntity* GhostScene_AddMod(GhostScene& s, int typeId);

// ---- Sky ----
struct GhostSkyDraw { float sky[64]; int textureId; };



// Up to 10 draws: gradient, night layer, stars, sun, sun body, moon, glares, day layer, clouds
// Camera info the sky needs to cull sun / moon passes (filled by DrawSceneColor)
struct GhostSkyView
{
    float right[3], up[3], fwd[3];   // camera axes in world space
    float tanX, tanY;                // tan of the half FOV
    int   valid;
};

int   GhostSky_Build(const GhostModEntity& e, const std::vector<GhostTextureInfo>& textures,
    float dayScrollDeg, float nightScrollDeg, float cloudU, float cloudV, float timeSec, GhostSkyDraw out[12],
    const GhostSkyView* view = nullptr);     // null = no culling (old behaviour)

void  GhostSky_CloudSpeeds(const GhostModEntity& e, float& uPerSec, float& vPerSec);


float GhostSky_GetTime(const GhostModEntity& e);
void  GhostSky_SetTime(GhostModEntity& e, float hours);
void  GhostSky_AdvanceTime(GhostModEntity& e, float dtSeconds);
void  GhostSky_Speeds(const GhostModEntity& e, float& dayDegPerSec, float& nightDegPerSec);
float GhostSky_AmbientIntensity(const GhostModEntity& e, float baseIntensity);
// Lights that follow the sky: travelDir = the direction the light travels (what a Directional Light's yaw / pitch describe),
// weight = 0..1 (fades with the time of day, honours the Hide Sun / Moon windows). Returns false when there is no usable sky.
bool GhostSky_CelestialLight(const GhostModEntity& e, bool moon, GhostVec3& travelDir, float& weight);
int   GhostSky_TimeMode(const GhostModEntity& e);      // 0 paused, 1 play mode only, 2 editor + play mode
int   GhostSky_CloudMode(const GhostModEntity& e);
void  GhostSky_AdvancePreview(const GhostModEntity& e, float dtSeconds);   // editor preview offset (scene data untouched)
void  GhostSky_ResetPreview();