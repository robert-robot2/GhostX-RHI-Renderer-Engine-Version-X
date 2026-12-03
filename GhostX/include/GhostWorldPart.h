// GhostWorldPart.h - landscape world partition: settings, stats, view frustum, config file. Header only.
#pragma once
#include "GhostMath.h"
#include <Windows.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

struct GhostWorldCfg
{
    int   streaming = 1;        // cells stream in / out by distance
    int   lod = 1;              // terrain LOD by distance
    int   cull = 1;             // frustum culling (objects + terrain bands)
    int   showCells = 0;        // debug: draw every cell's box, coloured by state
    int   maxLoads = 2;         // cells built per frame (the first load of a frame is always allowed)
    float loadDist = 0.0f;      // 0 = auto (view distance + 10)
    float unloadPad = 40.0f;    // a cell unloads this far beyond the load distance (hysteresis)
    float msBudget = 4.0f;      // stop starting new cell loads after this many ms in one frame
    float lodDist1 = 70.0f;     // terrain drops to half resolution beyond this
    float lodDist2 = 160.0f;    // ... and to quarter resolution beyond this
    float farPlane = 100.0f;    // view distance
    float nearPlane = 0.1f;
    // ---- Phase 2: Game FX ----
    float fovOverride = 0.0f;       // main view FOV, 0 = the camera's own
    float cullMarginDeg = 6.0f;     // frustum culling is widened by this (fixes pop-out at the screen edges)
    int   landCullMode = 2;         // 0 off, 1 whole cells only, 2 cells + row bands
    float landCullPad = 6.0f;       // world units of padding on terrain boxes
    float landCullSafe = 25.0f;     // terrain closer than this to the camera is never culled
    float landDrawDist = 0.0f;      // 0 = view distance
    float lodBias = 1.0f;           // multiplies the LOD distances
    int   lodForce = -1;            // -1 auto, 0..2 = force that LOD
    float objDrawDist = 0.0f;       // default object draw distance, 0 = off
    float objFadeLen = 15.0f;       // the last part of the draw distance dissolves
    int   occlusion = 0;
    float occMinDist = 20.0f;
    float occMargin = 0.5f;
    int   dynRes = 0;
    float dynTargetFps = 60.0f;
    float dynMin = 0.6f, dynMax = 1.0f;
    int   fxInEditor = 0;           // 0 = distance fade, occlusion and dynamic resolution only while playing
    // ---- Phase 3: Quality ----
    int   aniso = 1;                // 1 off, 2, 4, 8, 16
    int   texMip = 0;               // 0..4 mip levels dropped
    int   lightQuality = 3;         // 0 low .. 3 ultra (3 = the scene's own values)
    int   reflQuality = 3;
    int shadowQuality = 3, aoQuality = 3, giQuality = 3, shaftQuality = 3, lensQuality = 3, ssrQuality = 3;
    int shadowCull = 1;
    int terrainSinglePass = 1;
};

struct GhostWorldStats
{
    int cells = 0, resident = 0, starved = 0, loadsLast = 0, cellsDrawn = 0;
    int bandsDrawn = 0, bandsCulled = 0, trisDrawn = 0, objectsCulled = 0;
    float lastLoadMs = 0.0f;
    int objectsOccluded = 0, objectsDistCulled = 0;
    float renderScale = 1.0f;
    int shadowSlices = 0, shadowDraws = 0, shadowLightsOff = 0;
};

inline float GhostW_Cf(float v, float lo, float hi) { return v != v ? lo : (v < lo ? lo : (v > hi ? hi : v)); }

inline void GhostWorld_Sanitize(GhostWorldCfg& c)
{
    c.streaming = c.streaming ? 1 : 0;  c.lod = c.lod ? 1 : 0;
    c.cull = c.cull ? 1 : 0;            c.showCells = c.showCells ? 1 : 0;
    c.maxLoads = c.maxLoads < 1 ? 1 : (c.maxLoads > 16 ? 16 : c.maxLoads);
    c.loadDist = GhostW_Cf(c.loadDist, 0.0f, 5000.0f);
    c.unloadPad = GhostW_Cf(c.unloadPad, 5.0f, 1000.0f);
    c.msBudget = GhostW_Cf(c.msBudget, 0.5f, 50.0f);
    c.lodDist1 = GhostW_Cf(c.lodDist1, 10.0f, 5000.0f);
    c.lodDist2 = GhostW_Cf(c.lodDist2, c.lodDist1 * 1.2f, 10000.0f);
    c.farPlane = GhostW_Cf(c.farPlane, 20.0f, 3000.0f);
    c.nearPlane = GhostW_Cf(c.nearPlane, 0.02f, 5.0f);
    if (c.nearPlane > c.farPlane * 0.1f) c.nearPlane = c.farPlane * 0.1f;
    c.fovOverride = c.fovOverride > 0.0f ? GhostW_Cf(c.fovOverride, 20.0f, 120.0f) : 0.0f;
    c.cullMarginDeg = GhostW_Cf(c.cullMarginDeg, 0.0f, 40.0f);
    c.landCullMode = c.landCullMode < 0 ? 0 : (c.landCullMode > 2 ? 2 : c.landCullMode);
    c.landCullPad = GhostW_Cf(c.landCullPad, 0.0f, 200.0f);
    c.landCullSafe = GhostW_Cf(c.landCullSafe, 0.0f, 1000.0f);
    c.landDrawDist = GhostW_Cf(c.landDrawDist, 0.0f, 10000.0f);
    c.lodBias = GhostW_Cf(c.lodBias, 0.1f, 10.0f);
    c.lodForce = c.lodForce < -1 ? -1 : (c.lodForce > 2 ? 2 : c.lodForce);
    c.objDrawDist = GhostW_Cf(c.objDrawDist, 0.0f, 100000.0f);
    c.objFadeLen = GhostW_Cf(c.objFadeLen, 0.1f, 1000.0f);
    c.occlusion = c.occlusion ? 1 : 0;
    c.occMinDist = GhostW_Cf(c.occMinDist, 0.0f, 1000.0f);
    c.occMargin = GhostW_Cf(c.occMargin, 0.0f, 10.0f);
    c.dynRes = c.dynRes ? 1 : 0;
    c.dynTargetFps = GhostW_Cf(c.dynTargetFps, 20.0f, 240.0f);
    c.dynMin = GhostW_Cf(c.dynMin, 0.25f, 1.0f);
    c.dynMax = GhostW_Cf(c.dynMax, c.dynMin, 1.0f);
    c.fxInEditor = c.fxInEditor ? 1 : 0;
    c.aniso = c.aniso >= 16 ? 16 : (c.aniso >= 8 ? 8 : (c.aniso >= 4 ? 4 : (c.aniso >= 2 ? 2 : 1)));
    c.texMip = c.texMip < 0 ? 0 : (c.texMip > 4 ? 4 : c.texMip);
    c.lightQuality = c.lightQuality < 0 ? 0 : (c.lightQuality > 3 ? 3 : c.lightQuality);
    c.reflQuality = c.reflQuality < 0 ? 0 : (c.reflQuality > 3 ? 3 : c.reflQuality);
    c.shadowQuality = c.shadowQuality < 0 ? 0 : (c.shadowQuality > 3 ? 3 : c.shadowQuality);
    c.aoQuality = c.aoQuality < 0 ? 0 : (c.aoQuality > 3 ? 3 : c.aoQuality);
    c.giQuality = c.giQuality < 0 ? 0 : (c.giQuality > 3 ? 3 : c.giQuality);
    c.shaftQuality = c.shaftQuality < 0 ? 0 : (c.shaftQuality > 3 ? 3 : c.shaftQuality);
    c.lensQuality = c.lensQuality < 0 ? 0 : (c.lensQuality > 3 ? 3 : c.lensQuality);
    c.ssrQuality = c.ssrQuality < 0 ? 0 : (c.ssrQuality > 3 ? 3 : c.ssrQuality);
    c.shadowCull = c.shadowCull ? 1 : 0;
    c.terrainSinglePass = c.terrainSinglePass ? 1 : 0;
}

// Per-machine settings file (until the settings move into the .ghostscene)
inline bool GhostWorld_CfgPath(char* out, size_t n)
{
    char base[MAX_PATH];
    const DWORD len = GetEnvironmentVariableA("LOCALAPPDATA", base, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return false;
    snprintf(out, n, "%s\\GhostX", base);
    CreateDirectoryA(out, nullptr);
    snprintf(out, n, "%s\\GhostX\\world.cfg", base);
    return true;
}

inline void GhostWorld_Save(const GhostWorldCfg& c)
{
    char path[MAX_PATH + 32];
    if (!GhostWorld_CfgPath(path, sizeof path)) return;
    FILE* f = nullptr;
    if (fopen_s(&f, path, "w") != 0 || !f) return;
    fprintf(f, "streaming %d\nlod %d\ncull %d\nshowCells %d\nmaxLoads %d\n", c.streaming, c.lod, c.cull, c.showCells, c.maxLoads);
    fprintf(f, "loadDist %g\nunloadPad %g\nmsBudget %g\nlodDist1 %g\nlodDist2 %g\nfarPlane %g\nnearPlane %g\n",
        c.loadDist, c.unloadPad, c.msBudget, c.lodDist1, c.lodDist2, c.farPlane, c.nearPlane);
    fprintf(f, "fovOverride %g\ncullMarginDeg %g\nlandCullMode %d\nlandCullPad %g\nlandCullSafe %g\nlandDrawDist %g\nlodBias %g\nlodForce %d\n",
        c.fovOverride, c.cullMarginDeg, c.landCullMode, c.landCullPad, c.landCullSafe, c.landDrawDist, c.lodBias, c.lodForce);
    fprintf(f, "objDrawDist %g\nobjFadeLen %g\nocclusion %d\noccMinDist %g\noccMargin %g\ndynRes %d\ndynTargetFps %g\ndynMin %g\ndynMax %g\nfxInEditor %d\n",
        c.objDrawDist, c.objFadeLen, c.occlusion, c.occMinDist, c.occMargin, c.dynRes, c.dynTargetFps, c.dynMin, c.dynMax, c.fxInEditor);
    fprintf(f, "aniso %d\ntexMip %d\nlightQuality %d\nreflQuality %d\n", c.aniso, c.texMip, c.lightQuality, c.reflQuality);
    fprintf(f, "shadowQuality %d\naoQuality %d\ngiQuality %d\nshaftQuality %d\nlensQuality %d\nssrQuality %d\n",
        c.shadowQuality, c.aoQuality, c.giQuality, c.shaftQuality, c.lensQuality, c.ssrQuality);
    fprintf(f, "shadowCull %d\n", c.shadowCull);
    fprintf(f, "terrainSinglePass %d\n", c.terrainSinglePass);
    fclose(f);
}

inline void GhostWorld_Load(GhostWorldCfg& c)
{
    char path[MAX_PATH + 32];
    // Make sure c.lightQuality has already been initialized before calling GhostWorld_Load().
    c.shadowQuality = c.lightQuality;
    c.aoQuality = c.lightQuality;
    c.giQuality = c.lightQuality;
    c.shaftQuality = c.lightQuality;
    c.lensQuality = c.lightQuality;
    c.ssrQuality = c.lightQuality;
    if (!GhostWorld_CfgPath(path, sizeof path)) { GhostWorld_Sanitize(c); return; }
    FILE* f = nullptr;
    if (fopen_s(&f, path, "r") == 0 && f)
    {
        char key[64]; float v;
        while (fscanf_s(f, "%63s %f", key, (unsigned)sizeof key, &v) == 2)
        {
            if (!strcmp(key, "streaming")) c.streaming = (int)v;
            else if (!strcmp(key, "lod")) c.lod = (int)v;
            else if (!strcmp(key, "cull")) c.cull = (int)v;
            else if (!strcmp(key, "showCells")) c.showCells = (int)v;
            else if (!strcmp(key, "maxLoads")) c.maxLoads = (int)v;
            else if (!strcmp(key, "loadDist")) c.loadDist = v;
            else if (!strcmp(key, "unloadPad")) c.unloadPad = v;
            else if (!strcmp(key, "msBudget")) c.msBudget = v;
            else if (!strcmp(key, "lodDist1")) c.lodDist1 = v;
            else if (!strcmp(key, "lodDist2")) c.lodDist2 = v;
            else if (!strcmp(key, "farPlane")) c.farPlane = v;
            else if (!strcmp(key, "nearPlane")) c.nearPlane = v;
            else if (!strcmp(key, "fovOverride")) c.fovOverride = v;
            else if (!strcmp(key, "cullMarginDeg")) c.cullMarginDeg = v;
            else if (!strcmp(key, "landCullMode")) c.landCullMode = (int)v;
            else if (!strcmp(key, "landCullPad")) c.landCullPad = v;
            else if (!strcmp(key, "landCullSafe")) c.landCullSafe = v;
            else if (!strcmp(key, "landDrawDist")) c.landDrawDist = v;
            else if (!strcmp(key, "lodBias")) c.lodBias = v;
            else if (!strcmp(key, "lodForce")) c.lodForce = (int)v;
            else if (!strcmp(key, "objDrawDist")) c.objDrawDist = v;
            else if (!strcmp(key, "objFadeLen")) c.objFadeLen = v;
            else if (!strcmp(key, "occlusion")) c.occlusion = (int)v;
            else if (!strcmp(key, "occMinDist")) c.occMinDist = v;
            else if (!strcmp(key, "occMargin")) c.occMargin = v;
            else if (!strcmp(key, "dynRes")) c.dynRes = (int)v;
            else if (!strcmp(key, "dynTargetFps")) c.dynTargetFps = v;
            else if (!strcmp(key, "dynMin")) c.dynMin = v;
            else if (!strcmp(key, "dynMax")) c.dynMax = v;
            else if (!strcmp(key, "fxInEditor")) c.fxInEditor = (int)v;
            else if (!strcmp(key, "aniso")) c.aniso = (int)v;
            else if (!strcmp(key, "texMip")) c.texMip = (int)v;
            else if (!strcmp(key, "lightQuality")) c.lightQuality = (int)v;
            else if (!strcmp(key, "reflQuality")) c.reflQuality = (int)v;
            else if (!strcmp(key, "shadowQuality")) c.shadowQuality = (int)v;
            else if (!strcmp(key, "aoQuality")) c.aoQuality = (int)v;
            else if (!strcmp(key, "giQuality")) c.giQuality = (int)v;
            else if (!strcmp(key, "shaftQuality")) c.shaftQuality = (int)v;
            else if (!strcmp(key, "lensQuality")) c.lensQuality = (int)v;
            else if (!strcmp(key, "ssrQuality")) c.ssrQuality = (int)v;
            else if (!strcmp(key, "shadowCull")) c.shadowCull = (int)v;
            else if (!strcmp(key, "terrainSinglePass")) c.terrainSinglePass = (int)v;
        }
        fclose(f);
    }
    GhostWorld_Sanitize(c);
}

// ---- View frustum (6 planes, inside = a*x + b*y + c*z + d >= 0). Matrices here are column-vector: clip = VP * v ----
struct GhostFrustum { float p[6][4] = {}; };

inline void GhostFrustum_FromVP(GhostFrustum& f, const GhostMat4& vp)
{
    const float* m = &vp.m[0][0];
    const float* r0 = m, * r1 = m + 4, * r2 = m + 8, * r3 = m + 12;
    for (int k = 0; k < 4; k++)
    {
        f.p[0][k] = r3[k] + r0[k];     // left
        f.p[1][k] = r3[k] - r0[k];     // right
        f.p[2][k] = r3[k] + r1[k];     // bottom
        f.p[3][k] = r3[k] - r1[k];     // top
        f.p[4][k] = r2[k];             // near  (D3D depth 0..w)
        f.p[5][k] = r3[k] - r2[k];     // far
    }
    for (int i = 0; i < 6; i++)
    {
        const float l = sqrtf(f.p[i][0] * f.p[i][0] + f.p[i][1] * f.p[i][1] + f.p[i][2] * f.p[i][2]);
        if (l > 1e-8f) for (int k = 0; k < 4; k++) f.p[i][k] /= l;
    }
}

inline bool GhostFrustum_Sphere(const GhostFrustum& f, const GhostVec3& c, float r)
{
    for (int i = 0; i < 6; i++)
        if (f.p[i][0] * c.x + f.p[i][1] * c.y + f.p[i][2] * c.z + f.p[i][3] < -r) return false;
    return true;
}

// 8 corners of a (possibly rotated) box. Visible unless every corner is outside the same plane.
inline bool GhostFrustum_Box8(const GhostFrustum& f, const GhostVec3* c, float slack)
{
    for (int i = 0; i < 6; i++)
    {
        bool anyIn = false;
        for (int k = 0; k < 8 && !anyIn; k++)
            if (f.p[i][0] * c[k].x + f.p[i][1] * c[k].y + f.p[i][2] * c[k].z + f.p[i][3] >= -slack) anyIn = true;
        if (!anyIn) return false;
    }
    return true;
}
