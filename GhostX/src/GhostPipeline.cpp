// GhostPipeline.cpp
#include "../include/GhostPipeline.h"
#include "../include/GhostMath.h"
#include <d3d12.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <string>
#include <cstdio>
#include <filesystem>
#include <map>

using Microsoft::WRL::ComPtr;

// ============================================================
//  Geometry data
// ============================================================

static GhostVertex CubeVertices[] =
{
    // Front face (normal 0,0,-1)
    { -0.5f,  0.5f, -0.5f,  1,0,0,1,  0, 0,-1,  0,0 },
    {  0.5f,  0.5f, -0.5f,  1,0,0,1,  0, 0,-1,  1,0 },
    {  0.5f, -0.5f, -0.5f,  1,0,0,1,  0, 0,-1,  1,1 },
    { -0.5f, -0.5f, -0.5f,  1,0,0,1,  0, 0,-1,  0,1 },
    // Back face (normal 0,0,1)
    {  0.5f,  0.5f,  0.5f,  0,1,0,1,  0, 0, 1,  0,0 },
    { -0.5f,  0.5f,  0.5f,  0,1,0,1,  0, 0, 1,  1,0 },
    { -0.5f, -0.5f,  0.5f,  0,1,0,1,  0, 0, 1,  1,1 },
    {  0.5f, -0.5f,  0.5f,  0,1,0,1,  0, 0, 1,  0,1 },
    // Top face (normal 0,1,0)
    { -0.5f,  0.5f,  0.5f,  0,0,1,1,  0, 1, 0,  0,0 },
    {  0.5f,  0.5f,  0.5f,  0,0,1,1,  0, 1, 0,  1,0 },
    {  0.5f,  0.5f, -0.5f,  0,0,1,1,  0, 1, 0,  1,1 },
    { -0.5f,  0.5f, -0.5f,  0,0,1,1,  0, 1, 0,  0,1 },
    // Bottom face (normal 0,-1,0)
    { -0.5f, -0.5f, -0.5f,  1,1,0,1,  0,-1, 0,  0,0 },
    {  0.5f, -0.5f, -0.5f,  1,1,0,1,  0,-1, 0,  1,0 },
    {  0.5f, -0.5f,  0.5f,  1,1,0,1,  0,-1, 0,  1,1 },
    { -0.5f, -0.5f,  0.5f,  1,1,0,1,  0,-1, 0,  0,1 },
    // Left face (normal -1,0,0)
    { -0.5f,  0.5f,  0.5f,  0,1,1,1, -1, 0, 0,  0,0 },
    { -0.5f,  0.5f, -0.5f,  0,1,1,1, -1, 0, 0,  1,0 },
    { -0.5f, -0.5f, -0.5f,  0,1,1,1, -1, 0, 0,  1,1 },
    { -0.5f, -0.5f,  0.5f,  0,1,1,1, -1, 0, 0,  0,1 },
    // Right face (normal 1,0,0)
    {  0.5f,  0.5f, -0.5f,  1,0,1,1,  1, 0, 0,  0,0 },
    {  0.5f,  0.5f,  0.5f,  1,0,1,1,  1, 0, 0,  1,0 },
    {  0.5f, -0.5f,  0.5f,  1,0,1,1,  1, 0, 0,  1,1 },
    {  0.5f, -0.5f, -0.5f,  1,0,1,1,  1, 0, 0,  0,1 },
};

static unsigned short CubeIndices[] =
{
     0, 1, 2,   0, 2, 3,   // front
     4, 5, 6,   4, 6, 7,   // back
     8, 9,10,   8,10,11,   // top
    12,13,14,  12,14,15,   // bottom
    16,17,18,  16,18,19,   // left
    20,21,22,  20,22,23,   // right
};

static GhostVertex TriangleVertices[] =
{
    {  0.0f,  1.0f,  0.0f,  1,1,1,1,  0,0,1,  0.5f, 0.0f },
    { -0.5f,  0.0f,  0.0f,  1,0,1,1,  0,0,1,  0.0f, 1.0f },
    {  0.5f,  0.0f,  0.0f,  0,1,1,1,  0,0,1,  1.0f, 1.0f },
};
static unsigned short TriangleIndices[] = { 0, 1, 2 };


static GhostVertex ShipVertices[] =
{
    {  3.0f,  0.0f,  0.0f,  0,1,0,1,   0.6f, 0.0f,-0.8f,  1.0f,0.5f },
    {  0.0f,  3.0f, -3.0f,  0,0,1,1,   0.0f, 0.8f,-0.6f,  0.5f,0.0f },
    {  0.0f,  0.0f, 10.0f,  1,0,0,1,   0.0f, 0.4f, 0.9f,  0.5f,1.0f },
    { -3.0f,  0.0f,  0.0f,  0,1,1,1,  -0.6f, 0.0f,-0.8f,  0.0f,0.5f },
    {  3.2f, -1.0f, -3.0f,  0,0,1,1,   0.7f,-0.3f,-0.6f,  1.0f,0.0f },
    {  3.2f, -1.0f, 11.0f,  0,1,0,1,   0.7f,-0.3f, 0.6f,  1.0f,1.0f },
    {  2.0f,  1.0f,  2.0f,  1,0,0,1,   0.6f, 0.6f, 0.4f,  0.8f,0.3f },
    { -3.2f, -1.0f, -3.0f,  0,0,1,1,  -0.7f,-0.3f,-0.6f,  0.0f,0.0f },
    { -3.2f, -1.0f, 11.0f,  0,1,0,1,  -0.7f,-0.3f, 0.6f,  0.0f,1.0f },
    { -2.0f,  1.0f,  2.0f,  1,0,0,1,  -0.6f, 0.6f, 0.4f,  0.2f,0.3f },
};

static unsigned short ShipIndices[] =
{
    0,1,2,  2,1,3,  3,1,0,  0,2,3,
    4,5,6,  7,8,9,
};
static GhostVertex QuadVertices[] =
{
    { -0.5f,  0.5f, 0.0f,  1,1,1,1,  0,0,-1,  0,0 },
    { 0.5f,  0.5f, 0.0f,  1,1,1,1,  0,0,-1,  1,0 },
    { 0.5f, -0.5f, 0.0f,  1,1,1,1,  0,0,-1,  1,1 },
    { -0.5f, -0.5f, 0.0f,  1,1,1,1,  0,0,-1,  0,1 },
};
static unsigned short QuadIndices[] = { 0, 1, 2,  0, 2, 3 };

// ============================================================
//  Procedural geometry helpers
// ============================================================
#define PRIM_PI 3.14159265358979323846f

// ---- Cylinder (16 segments, separate top/bottom/side faces) ----
// Top face: indices 0..15  (16 tris = 48 indices)
// Bottom face: indices 48..95
// Side face: indices 96..191 (32 tris)
static std::vector<GhostVertex> s_CylinderVerts;
static std::vector<unsigned short> s_CylinderIdx;

static void BuildCylinder()
{
    if (!s_CylinderVerts.empty()) return;
    const int SEG = 16;
    // center top, center bottom, then SEG*2 ring verts (top ring, bottom ring)
    // plus SEG*2 side verts with correct normals
    const float y0 = -0.5f, y1 = 0.5f;

    // Top cap center
    s_CylinderVerts.push_back({ 0,y1,0, 1,1,1,1, 0,1,0, 0.5f,0.5f });
    // Bottom cap center  
    s_CylinderVerts.push_back({ 0,y0,0, 1,1,1,1, 0,-1,0, 0.5f,0.5f });

    // Top ring verts (for caps, normal = up/down)
    for (int i = 0; i < SEG; i++) {
        float a = 2.f * PRIM_PI * i / SEG;
        float x = cosf(a) * 0.5f, z = sinf(a) * 0.5f;
        s_CylinderVerts.push_back({ x,y1,z, 1,1,1,1, 0,1,0, x + 0.5f, z + 0.5f });
    }
    // Bottom ring verts (for caps)
    for (int i = 0; i < SEG; i++) {
        float a = 2.f * PRIM_PI * i / SEG;
        float x = cosf(a) * 0.5f, z = sinf(a) * 0.5f;
        s_CylinderVerts.push_back({ x,y0,z, 1,1,1,1, 0,-1,0, x + 0.5f, z + 0.5f });
    }
    // Side verts (top then bottom, outward normals, per-segment UV)
    for (int i = 0; i <= SEG; i++) {
        float a = 2.f * PRIM_PI * i / SEG;
        float x = cosf(a) * 0.5f, z = sinf(a) * 0.5f;
        float nx = cosf(a), nz = sinf(a);
        float u = (float)i / SEG;
        s_CylinderVerts.push_back({ x,y1,z, 1,1,1,1, nx,0,nz, u,0 });
        s_CylinderVerts.push_back({ x,y0,z, 1,1,1,1, nx,0,nz, u,1 });
    }

    // Top cap tris (fan from vertex 0)
    for (int i = 0; i < SEG; i++) {
        int a = 2 + i, b = 2 + (i + 1) % SEG;
        s_CylinderIdx.push_back(0); s_CylinderIdx.push_back(a); s_CylinderIdx.push_back(b);
    }
    // Bottom cap tris (fan from vertex 1, wound CW from below)
    for (int i = 0; i < SEG; i++) {
        int a = 2 + SEG + i, b = 2 + SEG + (i + 1) % SEG;
        s_CylinderIdx.push_back(1); s_CylinderIdx.push_back(b); s_CylinderIdx.push_back(a);
    }
    // Side tris
    int base = 2 + SEG * 2;
    for (int i = 0; i < SEG; i++) {
        int tl = base + i * 2, tr = base + (i + 1) * 2;
        int bl = tl + 1, br = tr + 1;
        s_CylinderIdx.push_back(tl); s_CylinderIdx.push_back(bl); s_CylinderIdx.push_back(tr);
        s_CylinderIdx.push_back(bl); s_CylinderIdx.push_back(br); s_CylinderIdx.push_back(tr);
    }
}

// ---- Cone (16 segments) ----
static std::vector<GhostVertex> s_ConeVerts;
static std::vector<unsigned short> s_ConeIdx;

static void BuildCone()
{
    if (!s_ConeVerts.empty()) return;
    const int SEG = 16;
    const float yBot = -0.5f, yTop = 0.5f;

    // Bottom cap center
    s_ConeVerts.push_back({ 0,yBot,0, 1,1,1,1, 0,-1,0, 0.5f,0.5f });
    // Bottom ring
    for (int i = 0; i < SEG; i++) {
        float a = 2.f * PRIM_PI * i / SEG;
        float x = cosf(a) * 0.5f, z = sinf(a) * 0.5f;
        s_ConeVerts.push_back({ x,yBot,z, 1,1,1,1, 0,-1,0, x + 0.5f,z + 0.5f });
    }
    // Side: apex + ring with outward-slanted normals
    // apex (repeated SEG times for correct normals)
    float slopeY = 0.5f / sqrtf(0.5f * 0.5f + 1.0f * 1.0f); // sin of slope angle
    float slopeR = 1.0f / sqrtf(0.5f * 0.5f + 1.0f * 1.0f); // cos
    for (int i = 0; i < SEG; i++) {
        float a = 2.f * PRIM_PI * (i + 0.5f) / SEG;
        float nx = cosf(a) * slopeR, nz = sinf(a) * slopeR;
        s_ConeVerts.push_back({ 0,yTop,0, 1,1,1,1, nx,slopeY,nz, (float)(i + 0.5f) / SEG,0 });
    }
    // Side ring
    for (int i = 0; i <= SEG; i++) {
        float a = 2.f * PRIM_PI * i / SEG;
        float x = cosf(a) * 0.5f, z = sinf(a) * 0.5f;
        float nx = cosf(a) * slopeR, nz = sinf(a) * slopeR;
        s_ConeVerts.push_back({ x,yBot,z, 1,1,1,1, nx,slopeY,nz, (float)i / SEG,1 });
    }

    // Bottom cap
    for (int i = 0; i < SEG; i++) {
        int a = 1 + i, b = 1 + (i + 1) % SEG;
        s_ConeIdx.push_back(0); s_ConeIdx.push_back(b); s_ConeIdx.push_back(a);
    }
    // Side tris
    int apexBase = 1 + SEG, ringBase = apexBase + SEG;
    for (int i = 0; i < SEG; i++) {
        s_ConeIdx.push_back((unsigned short)(apexBase + i));
        s_ConeIdx.push_back((unsigned short)(ringBase + i));
        s_ConeIdx.push_back((unsigned short)(ringBase + i + 1));
    }
}

// ---- Capsule (16 seg, 8 rings each hemisphere + 1 cylinder ring) ----
static std::vector<GhostVertex> s_CapsuleVerts;
static std::vector<unsigned short> s_CapsuleIdx;

static void BuildCapsule()
{
    if (!s_CapsuleVerts.empty()) return;
    const int SEG = 16, RINGS = 6;
    // Top hemisphere, cylinder band, bottom hemisphere
    // Total height: 2 units (-1 to 1), radius 0.5
    const float R = 0.5f, cH = 0.5f; // cylinder half-height

    auto addVert = [&](float x, float y, float z, float u, float v) {
        float len = sqrtf(x * x + y * y + z * z);
        float nx = x / len, ny = y / len, nz = z / len;
        s_CapsuleVerts.push_back({ x,y,z,1,1,1,1,nx,ny,nz,u,v });
        };

    // Top cap (RINGS rings from top pole downward to equator)
    for (int r = 0; r <= RINGS; r++) {
        float phi = PRIM_PI * 0.5f * r / RINGS; // 0 = top pole, pi/2 = equator
        float cy = cH + R * cosf(phi);
        float cr = R * sinf(phi);
        for (int i = 0; i <= SEG; i++) {
            float a = 2.f * PRIM_PI * i / SEG;
            float u = (float)i / SEG, v = (float)r / (RINGS * 2 + 1);
            addVert(cr * cosf(a), cy, cr * sinf(a), u, v);
        }
    }
    // Bottom cap (RINGS rings from equator down to bottom pole)
    for (int r = 0; r <= RINGS; r++) {
        float phi = PRIM_PI * 0.5f + PRIM_PI * 0.5f * r / RINGS;
        float cy = -cH + R * cosf(phi);
        float cr = R * sinf(phi);
        for (int i = 0; i <= SEG; i++) {
            float a = 2.f * PRIM_PI * i / SEG;
            float u = (float)i / SEG, v = (float)(RINGS + r) / (RINGS * 2 + 1);
            addVert(cr * cosf(a), cy, cr * sinf(a), u, v);
        }
    }

    int stride = SEG + 1;
    int totalRings = (RINGS + 1) * 2;
    for (int r = 0; r < totalRings - 1; r++) {
        for (int i = 0; i < SEG; i++) {
            int tl = r * stride + i, tr = tl + 1, bl = tl + stride, br = bl + 1;
            s_CapsuleIdx.push_back(tl); s_CapsuleIdx.push_back(bl); s_CapsuleIdx.push_back(tr);
            s_CapsuleIdx.push_back(bl); s_CapsuleIdx.push_back(br); s_CapsuleIdx.push_back(tr);
        }
    }
}

// ---- Plane (subdivided 1x1 quad, 10x10 grid) ----
static std::vector<GhostVertex> s_PlaneVerts;
static std::vector<unsigned short> s_PlaneIdx;

static void BuildPlane()
{
    if (!s_PlaneVerts.empty()) return;
    const int N = 10;
    for (int z = 0; z <= N; z++)
        for (int x = 0; x <= N; x++) {
            float fx = (float)x / N - 0.5f, fz = (float)z / N - 0.5f;
            s_PlaneVerts.push_back({ fx,0,fz, 1,1,1,1, 0,1,0, (float)x / N,(float)z / N });
        }
    for (int z = 0; z < N; z++)
        for (int x = 0; x < N; x++) {
            int tl = z * (N + 1) + x, tr = tl + 1, bl = tl + (N + 1), br = bl + 1;
            s_PlaneIdx.push_back(tl); s_PlaneIdx.push_back(bl); s_PlaneIdx.push_back(tr);
            s_PlaneIdx.push_back(bl); s_PlaneIdx.push_back(br); s_PlaneIdx.push_back(tr);
        }
}

// ---- UV Sphere (16 seg x 12 rings) ----
static std::vector<GhostVertex> s_UVSphereVerts;
static std::vector<unsigned short> s_UVSphereIdx;

static void BuildUVSphere()
{
    if (!s_UVSphereVerts.empty()) return;
    const int SEG = 16, RINGS = 12;
    for (int r = 0; r <= RINGS; r++) {
        float phi = PRIM_PI * r / RINGS;
        float y = cosf(phi) * 0.5f, cr = sinf(phi) * 0.5f;
        for (int i = 0; i <= SEG; i++) {
            float a = 2.f * PRIM_PI * i / SEG;
            float x = cr * cosf(a), z = cr * sinf(a);
            float len = sqrtf(x * x + y * y + z * z);
            s_UVSphereVerts.push_back({ x,y,z,1,1,1,1, x / len,y / len,z / len, (float)i / SEG,(float)r / RINGS });
        }
    }
    int stride = SEG + 1;
    for (int r = 0; r < RINGS; r++)
        for (int i = 0; i < SEG; i++) {
            int tl = r * stride + i, tr = tl + 1, bl = tl + stride, br = bl + 1;
            s_UVSphereIdx.push_back(tl); s_UVSphereIdx.push_back(bl); s_UVSphereIdx.push_back(tr);
            s_UVSphereIdx.push_back(bl); s_UVSphereIdx.push_back(br); s_UVSphereIdx.push_back(tr);
        }
}

// ---- Ico Sphere (subdivided icosahedron, 2 passes = 320 tris) ----
static std::vector<GhostVertex> s_IcoVerts;
static std::vector<unsigned short> s_IcoIdx;

static void BuildIcoSphere()
{
    if (!s_IcoVerts.empty()) return;

    const float t = (1.f + sqrtf(5.f)) * 0.5f;
    struct F3 { float x, y, z; };
    struct I3 { int a, b, c; };

    F3 raw[12] = {
        { -1,t,0 },{ 1,t,0 },{ -1,-t,0 },{ 1,-t,0 },
        { 0,-1,t },{ 0,1,t },{ 0,-1,-t },{ 0,1,-t },
        { t,0,-1 },{ t,0,1 },{ -t,0,-1 },{ -t,0,1 }
    };

    std::vector<F3> pts;
    for (auto& p : raw) {
        float len = sqrtf(p.x * p.x + p.y * p.y + p.z * p.z);
        pts.push_back({ p.x / len * 0.5f, p.y / len * 0.5f, p.z / len * 0.5f });
    }

    std::vector<I3> faces = {
        { 0,11,5 },{ 0,5,1 },{ 0,1,7 },{ 0,7,10 },{ 0,10,11 },
        { 1,5,9 },{ 5,11,4 },{ 11,10,2 },{ 10,7,6 },{ 7,1,8 },
        { 3,9,4 },{ 3,4,2 },{ 3,2,6 },{ 3,6,8 },{ 3,8,9 },
        { 4,9,5 },{ 2,4,11 },{ 6,2,10 },{ 8,6,7 },{ 9,8,1 }
    };

    for (int sub = 0; sub < 2; sub++) {
        std::vector<I3> newFaces;
        for (auto& f : faces) {
            auto mid = [&](int x, int y) -> int {
                float mx = (pts[x].x + pts[y].x) * 0.5f;
                float my = (pts[x].y + pts[y].y) * 0.5f;
                float mz = (pts[x].z + pts[y].z) * 0.5f;
                float len = sqrtf(mx * mx + my * my + mz * mz);
                pts.push_back({ mx / len * 0.5f, my / len * 0.5f, mz / len * 0.5f });
                return (int)pts.size() - 1;
                };
            int ab = mid(f.a, f.b), bc = mid(f.b, f.c), ca = mid(f.c, f.a);
            newFaces.push_back({ f.a, ab, ca });
            newFaces.push_back({ f.b, bc, ab });
            newFaces.push_back({ f.c, ca, bc });
            newFaces.push_back({ ab, bc, ca });
        }
        faces = newFaces;
    }

    for (auto& p : pts) {
        float nx = p.x * 2.f, ny = p.y * 2.f, nz = p.z * 2.f;
        float u = atan2f(nz, nx) / (2.f * PRIM_PI) + 0.5f;
        float v = asinf(ny < -1.f ? -1.f : (ny > 1.f ? 1.f : ny)) / PRIM_PI + 0.5f;
        s_IcoVerts.push_back({ p.x, p.y, p.z, 1,1,1,1, nx, ny, nz, u, v });
    }
    for (auto& f : faces) {
        s_IcoIdx.push_back((unsigned short)f.a);
        s_IcoIdx.push_back((unsigned short)f.b);
        s_IcoIdx.push_back((unsigned short)f.c);
    }
}

// ---- Torus (24 major x 12 minor) ----
static std::vector<GhostVertex> s_TorusVerts;
static std::vector<unsigned short> s_TorusIdx;

static void BuildTorus()
{
    if (!s_TorusVerts.empty()) return;
    const int MAJ = 24, MIN = 12;
    const float R = 0.35f, r = 0.15f; // major/minor radii (fits in 1x0.3x1 box)
    for (int j = 0; j <= MAJ; j++) {
        float phi = 2.f * PRIM_PI * j / MAJ;
        float cx = R * cosf(phi), cz = R * sinf(phi);
        for (int i = 0; i <= MIN; i++) {
            float theta = 2.f * PRIM_PI * i / MIN;
            float px = (R + r * cosf(theta)) * cosf(phi);
            float py = r * sinf(theta);
            float pz = (R + r * cosf(theta)) * sinf(phi);
            float nx = cosf(theta) * cosf(phi);
            float ny = sinf(theta);
            float nz = cosf(theta) * sinf(phi);
            s_TorusVerts.push_back({ px,py,pz,1,1,1,1,nx,ny,nz,(float)j / MAJ,(float)i / MIN });
        }
    }
    int stride = MIN + 1;
    for (int j = 0; j < MAJ; j++)
        for (int i = 0; i < MIN; i++) {
            int tl = j * stride + i, tr = tl + 1, bl = tl + stride, br = bl + 1;
            s_TorusIdx.push_back(tl); s_TorusIdx.push_back(bl); s_TorusIdx.push_back(tr);
            s_TorusIdx.push_back(bl); s_TorusIdx.push_back(br); s_TorusIdx.push_back(tr);
        }
}

// ---- Pyramid (square base) ----
static GhostVertex PyramidVertices[] = {
    // Bottom face
    { -0.5f,-0.5f,-0.5f, 1,1,1,1, 0,-1,0, 0,0 },
    { 0.5f,-0.5f,-0.5f, 1,1,1,1, 0,-1,0, 1,0 },
    { 0.5f,-0.5f, 0.5f, 1,1,1,1, 0,-1,0, 1,1 },
    { -0.5f,-0.5f, 0.5f, 1,1,1,1, 0,-1,0, 0,1 },
    // Front face
    { -0.5f,-0.5f,-0.5f, 1,1,1,1, 0,0.4472f,-0.8944f, 0,1 },
    { 0.5f,-0.5f,-0.5f, 1,1,1,1, 0,0.4472f,-0.8944f, 1,1 },
    { 0.0f, 0.5f, 0.0f, 1,1,1,1, 0,0.4472f,-0.8944f, 0.5f,0 },
    // Back face
    { 0.5f,-0.5f, 0.5f, 1,1,1,1, 0,0.4472f, 0.8944f, 0,1 },
    { -0.5f,-0.5f, 0.5f, 1,1,1,1, 0,0.4472f, 0.8944f, 1,1 },
    { 0.0f, 0.5f, 0.0f, 1,1,1,1, 0,0.4472f, 0.8944f, 0.5f,0 },
    // Left face
    { -0.5f,-0.5f, 0.5f, 1,1,1,1, -0.8944f,0.4472f,0, 0,1 },
    { -0.5f,-0.5f,-0.5f, 1,1,1,1, -0.8944f,0.4472f,0, 1,1 },
    { 0.0f, 0.5f, 0.0f, 1,1,1,1, -0.8944f,0.4472f,0, 0.5f,0 },
    // Right face
    { 0.5f,-0.5f,-0.5f, 1,1,1,1, 0.8944f,0.4472f,0, 0,1 },
    { 0.5f,-0.5f, 0.5f, 1,1,1,1, 0.8944f,0.4472f,0, 1,1 },
    { 0.0f, 0.5f, 0.0f, 1,1,1,1, 0.8944f,0.4472f,0, 0.5f,0 },
};
static unsigned short PyramidIndices[] = {
    0,1,2,  0,2,3,        // bottom
    4,5,6,                 // front
    7,8,9,                 // back
    10,11,12,              // left
    13,14,15,              // right
};

// ---- Wedge (ramp) ----
static GhostVertex WedgeVertices[] = {
    // Bottom
    { -0.5f,-0.5f,-0.5f, 1,1,1,1, 0,-1,0, 0,0 },
    { 0.5f,-0.5f,-0.5f, 1,1,1,1, 0,-1,0, 1,0 },
    { 0.5f,-0.5f, 0.5f, 1,1,1,1, 0,-1,0, 1,1 },
    { -0.5f,-0.5f, 0.5f, 1,1,1,1, 0,-1,0, 0,1 },
    // Back (vertical)
    { -0.5f,-0.5f, 0.5f, 1,1,1,1, 0,0,1, 0,1 },
    { 0.5f,-0.5f, 0.5f, 1,1,1,1, 0,0,1, 1,1 },
    { 0.5f, 0.5f, 0.5f, 1,1,1,1, 0,0,1, 1,0 },
    { -0.5f, 0.5f, 0.5f, 1,1,1,1, 0,0,1, 0,0 },
    // Slope
    { -0.5f,-0.5f,-0.5f, 1,1,1,1, 0,0.7071f,-0.7071f, 0,1 },
    { 0.5f,-0.5f,-0.5f, 1,1,1,1, 0,0.7071f,-0.7071f, 1,1 },
    { 0.5f, 0.5f, 0.5f, 1,1,1,1, 0,0.7071f,-0.7071f, 1,0 },
    { -0.5f, 0.5f, 0.5f, 1,1,1,1, 0,0.7071f,-0.7071f, 0,0 },
    // Left
    { -0.5f,-0.5f,-0.5f, 1,1,1,1, -1,0,0, 0,1 },
    { -0.5f,-0.5f, 0.5f, 1,1,1,1, -1,0,0, 1,1 },
    { -0.5f, 0.5f, 0.5f, 1,1,1,1, -1,0,0, 1,0 },
    // Right
    { 0.5f,-0.5f, 0.5f, 1,1,1,1, 1,0,0, 0,1 },
    { 0.5f,-0.5f,-0.5f, 1,1,1,1, 1,0,0, 1,1 },
    { 0.5f, 0.5f, 0.5f, 1,1,1,1, 1,0,0, 1,0 },
};
static unsigned short WedgeIndices[] = {
    0,1,2,  0,2,3,   // bottom
    4,5,6,  4,6,7,   // back
    8,9,10, 8,10,11, // slope
    12,13,14,        // left tri
    15,16,17,        // right tri
};

// ---- Disc (16 segments, flat cylinder) ----
static std::vector<GhostVertex> s_DiscVerts;
static std::vector<unsigned short> s_DiscIdx;

static void BuildDisc()
{
    if (!s_DiscVerts.empty()) return;
    const int SEG = 16;
    const float h = 0.02f;
    // Same layout as cylinder but very flat
    s_DiscVerts.push_back({ 0, h,0, 1,1,1,1, 0,1,0, 0.5f,0.5f }); // top center
    s_DiscVerts.push_back({ 0,-h,0, 1,1,1,1, 0,-1,0, 0.5f,0.5f }); // bot center
    for (int i = 0; i < SEG; i++) {
        float a = 2.f * PRIM_PI * i / SEG;
        float x = cosf(a) * 0.5f, z = sinf(a) * 0.5f;
        s_DiscVerts.push_back({ x, h,z,1,1,1,1,0,1,0,x + 0.5f,z + 0.5f });
    }
    for (int i = 0; i < SEG; i++) {
        float a = 2.f * PRIM_PI * i / SEG;
        float x = cosf(a) * 0.5f, z = sinf(a) * 0.5f;
        s_DiscVerts.push_back({ x,-h,z,1,1,1,1,0,-1,0,x + 0.5f,z + 0.5f });
    }
    for (int i = 0; i <= SEG; i++) {
        float a = 2.f * PRIM_PI * i / SEG;
        float x = cosf(a) * 0.5f, z = sinf(a) * 0.5f;
        s_DiscVerts.push_back({ x, h,z,1,1,1,1,cosf(a),0,sinf(a),(float)i / SEG,0 });
        s_DiscVerts.push_back({ x,-h,z,1,1,1,1,cosf(a),0,sinf(a),(float)i / SEG,1 });
    }
    for (int i = 0; i < SEG; i++) { int a = 2 + i, b = 2 + (i + 1) % SEG; s_DiscIdx.push_back(0); s_DiscIdx.push_back(a); s_DiscIdx.push_back(b); }
    for (int i = 0; i < SEG; i++) { int a = 2 + SEG + i, b = 2 + SEG + (i + 1) % SEG; s_DiscIdx.push_back(1); s_DiscIdx.push_back(b); s_DiscIdx.push_back(a); }
    int base = 2 + SEG * 2;
    for (int i = 0; i < SEG; i++) { int tl = base + i * 2, tr = base + (i + 1) * 2, bl = tl + 1, br = tr + 1; s_DiscIdx.push_back(tl); s_DiscIdx.push_back(bl); s_DiscIdx.push_back(tr); s_DiscIdx.push_back(bl); s_DiscIdx.push_back(br); s_DiscIdx.push_back(tr); }
}



bool GhostGetMeshCPU(GhostPipeline* p, int meshId, GhostMeshCPU* out)
{
    *out = GhostMeshCPU();
    switch (meshId)
    {
    case GHOST_MESH_CUBE:
    case GHOST_MESH_SQUARE:
        out->verts = CubeVertices;  out->vertexCount = sizeof(CubeVertices) / sizeof(CubeVertices[0]);
        out->idx16 = CubeIndices;   out->indexCount = sizeof(CubeIndices) / sizeof(CubeIndices[0]);
        return true;
    case GHOST_MESH_TRIANGLE:
        out->verts = TriangleVertices;  out->vertexCount = sizeof(TriangleVertices) / sizeof(TriangleVertices[0]);
        out->idx16 = TriangleIndices;   out->indexCount = sizeof(TriangleIndices) / sizeof(TriangleIndices[0]);
        return true;
    case GHOST_MESH_SHIP:
        out->verts = ShipVertices;  out->vertexCount = sizeof(ShipVertices) / sizeof(ShipVertices[0]);
        out->idx16 = ShipIndices;   out->indexCount = sizeof(ShipIndices) / sizeof(ShipIndices[0]);
        return true;
    case GHOST_MESH_QUAD:
        out->verts = QuadVertices;  out->vertexCount = sizeof(QuadVertices) / sizeof(QuadVertices[0]);
        out->idx16 = QuadIndices;   out->indexCount = sizeof(QuadIndices) / sizeof(QuadIndices[0]);
        return true;
    case GHOST_MESH_CYLINDER:
        BuildCylinder();
        out->verts = s_CylinderVerts.data(); out->vertexCount = (unsigned int)s_CylinderVerts.size();
        out->idx16 = s_CylinderIdx.data();   out->indexCount = (unsigned int)s_CylinderIdx.size();
        return true;
    case GHOST_MESH_CONE:
        BuildCone();
        out->verts = s_ConeVerts.data(); out->vertexCount = (unsigned int)s_ConeVerts.size();
        out->idx16 = s_ConeIdx.data();   out->indexCount = (unsigned int)s_ConeIdx.size();
        return true;
    case GHOST_MESH_CAPSULE:
        BuildCapsule();
        out->verts = s_CapsuleVerts.data(); out->vertexCount = (unsigned int)s_CapsuleVerts.size();
        out->idx16 = s_CapsuleIdx.data();   out->indexCount = (unsigned int)s_CapsuleIdx.size();
        return true;
    case GHOST_MESH_PLANE:
        BuildPlane();
        out->verts = s_PlaneVerts.data(); out->vertexCount = (unsigned int)s_PlaneVerts.size();
        out->idx16 = s_PlaneIdx.data();   out->indexCount = (unsigned int)s_PlaneIdx.size();
        return true;
    case GHOST_MESH_UVSPHERE:
        BuildUVSphere();
        out->verts = s_UVSphereVerts.data(); out->vertexCount = (unsigned int)s_UVSphereVerts.size();
        out->idx16 = s_UVSphereIdx.data();   out->indexCount = (unsigned int)s_UVSphereIdx.size();
        return true;
    case GHOST_MESH_ICOSPHERE:
        BuildIcoSphere();
        out->verts = s_IcoVerts.data(); out->vertexCount = (unsigned int)s_IcoVerts.size();
        out->idx16 = s_IcoIdx.data();   out->indexCount = (unsigned int)s_IcoIdx.size();
        return true;
    case GHOST_MESH_TORUS:
        BuildTorus();
        out->verts = s_TorusVerts.data(); out->vertexCount = (unsigned int)s_TorusVerts.size();
        out->idx16 = s_TorusIdx.data();   out->indexCount = (unsigned int)s_TorusIdx.size();
        return true;
    case GHOST_MESH_PYRAMID:
        out->verts = PyramidVertices; out->vertexCount = sizeof(PyramidVertices) / sizeof(PyramidVertices[0]);
        out->idx16 = PyramidIndices;  out->indexCount = sizeof(PyramidIndices) / sizeof(PyramidIndices[0]);
        return true;
    case GHOST_MESH_WEDGE:
        out->verts = WedgeVertices; out->vertexCount = sizeof(WedgeVertices) / sizeof(WedgeVertices[0]);
        out->idx16 = WedgeIndices;  out->indexCount = sizeof(WedgeIndices) / sizeof(WedgeIndices[0]);
        return true;
    case GHOST_MESH_DISC:
        BuildDisc();
        out->verts = s_DiscVerts.data(); out->vertexCount = (unsigned int)s_DiscVerts.size();
        out->idx16 = s_DiscIdx.data();   out->indexCount = (unsigned int)s_DiscIdx.size();
        return true;
    }


    if (p && meshId >= GHOST_MESH_COUNT && meshId < GHOST_MAX_MESHES)
    {
        const GhostMesh& m = p->meshes[meshId];
        if (m.cpuVerts.empty() || m.cpuIdx.empty()) return false;
        out->verts = m.cpuVerts.data();  out->vertexCount = (unsigned int)m.cpuVerts.size();
        out->idx32 = m.cpuIdx.data();    out->indexCount = (unsigned int)m.cpuIdx.size();
        return true;
    }
    return false;
}

static GhostResult CreateUploadBuffer(ID3D12Device* device,
    unsigned long long size,
    ID3D12Resource** out)
{
    D3D12_HEAP_PROPERTIES hp = {};
    hp.Type = D3D12_HEAP_TYPE_UPLOAD;

    D3D12_RESOURCE_DESC rd = {};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = size;
    rd.Height = 1;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = DXGI_FORMAT_UNKNOWN;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    HRESULT hr = device->CreateCommittedResource(
        &hp, D3D12_HEAP_FLAG_NONE, &rd,
        D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(out));
    return FAILED(hr) ? GHOST_FAIL : GHOST_OK;
}

static GhostResult CreateDefaultBuffer(ID3D12Device* device, unsigned long long size, ID3D12Resource** out)
{
    D3D12_HEAP_PROPERTIES hp = {};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd = {};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = size;
    rd.Height = 1;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = DXGI_FORMAT_UNKNOWN;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    return FAILED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(out))) ? GHOST_FAIL : GHOST_OK;
}


GhostResult GhostUploadMeshData(IGhostRHI* rhi, GhostPipeline* p, int meshId,
    const void* verts, unsigned int vertexCount, const unsigned int* indices, unsigned int indexCount)
{
    if (meshId < GHOST_MESH_COUNT || meshId >= GHOST_MAX_MESHES || !verts || !indices ||
        vertexCount == 0 || indexCount < 3) return GHOST_FAIL;

    const unsigned long long vbSize = (unsigned long long)vertexCount * sizeof(GhostVertex);
    const unsigned long long ibSize = (unsigned long long)indexCount * sizeof(unsigned int);
    if (vbSize > 0xFFFFFFFFull || ibSize > 0xFFFFFFFFull) return GHOST_FAIL;     // buffer views use 32-bit sizes

    ID3D12Device* d = rhi->GetDevice();
    GhostMesh m;
    D3D12_RANGE rr = { 0, 0 };
    void* ptr = nullptr;

    if (CreateUploadBuffer(d, vbSize, &m.vb) != GHOST_OK) return GHOST_FAIL;
    m.vb->Map(0, &rr, &ptr);
    memcpy(ptr, verts, (size_t)vbSize);
    m.vb->Unmap(0, nullptr);
    m.vbView = { m.vb->GetGPUVirtualAddress(), (UINT)vbSize, sizeof(GhostVertex) };

    if (CreateUploadBuffer(d, ibSize, &m.ib) != GHOST_OK) return GHOST_FAIL;
    m.ib->Map(0, &rr, &ptr);
    memcpy(ptr, indices, (size_t)ibSize);
    m.ib->Unmap(0, nullptr);
    m.ibView = { m.ib->GetGPUVirtualAddress(), (UINT)ibSize, DXGI_FORMAT_R32_UINT };
    m.indexCount = indexCount;

    m.cpuVerts.resize(vertexCount);
    memcpy(m.cpuVerts.data(), verts, (size_t)vbSize);
    m.cpuIdx.assign(indices, indices + indexCount);

    p->meshes[meshId] = std::move(m);
    return GHOST_OK;
}

GhostResult GhostCreateSkinMesh(IGhostRHI* rhi, GhostPipeline* p, int slot, int srcMeshId, unsigned int vertexCount)
{
    if (slot < 0 || slot >= (int)GHOST_MAX_SKINS || srcMeshId < GHOST_MESH_COUNT || srcMeshId >= GHOST_MAX_MESHES || vertexCount == 0)
        return GHOST_FAIL;
    const GhostMesh& src = p->meshes[srcMeshId];
    if (!src.ib) return GHOST_FAIL;

    GhostReleaseSkinMesh(p, slot);
    GhostMesh& m = p->meshes[GHOST_MAX_MESHES + slot];
    const unsigned long long vbSize = (unsigned long long)vertexCount * sizeof(GhostVertex);
    if (vbSize > 0xFFFFFFFFull) return GHOST_FAIL;

    if (CreateUploadBuffer(rhi->GetDevice(), vbSize, &m.vb) != GHOST_OK) return GHOST_FAIL;
    D3D12_RANGE rr = { 0, 0 };
    void* ptr = nullptr;
    m.vb->Map(0, &rr, &ptr);
    p->skinMapped[slot] = ptr;
    m.vbView = { m.vb->GetGPUVirtualAddress(), (UINT)vbSize, sizeof(GhostVertex) };
    m.ib = src.ib;                         // same triangles as the static mesh
    m.ibView = src.ibView;
    m.indexCount = src.indexCount;
    return GHOST_OK;
}

void* GhostSkinMapped(GhostPipeline* p, int slot)
{
    return (slot >= 0 && slot < (int)GHOST_MAX_SKINS) ? p->skinMapped[slot] : nullptr;
}

void GhostReleaseSkinMesh(GhostPipeline* p, int slot)
{
    if (!p || slot < 0 || slot >= (int)GHOST_MAX_SKINS) return;
    GhostMesh& m = p->meshes[GHOST_MAX_MESHES + slot];
    if (p->skinMapped[slot] && m.vb) m.vb->Unmap(0, nullptr);
    p->skinMapped[slot] = nullptr;
    m = GhostMesh();
}

GhostResult GhostUploadTileMesh(IGhostRHI* rhi, GhostPipeline* p, int slot,
    const GhostVertex* verts, unsigned int vertexCount, const unsigned int* indices, unsigned int indexCount)
{
    if (!rhi || !p || slot < 0 || slot >= (int)GHOST_MAX_TILEMAPS || !verts || !indices ||
        vertexCount == 0 || indexCount < 3) return GHOST_FAIL;

    const unsigned long long vbSize = (unsigned long long)vertexCount * sizeof(GhostVertex);
    const unsigned long long ibSize = (unsigned long long)indexCount * sizeof(unsigned int);
    if (vbSize > 0x7FFFFFFFull || ibSize > 0x7FFFFFFFull) return GHOST_FAIL;

    ID3D12Device* d = rhi->GetDevice();
    GhostMesh& m = p->meshes[GHOST_TILE_MESH_BASE + slot];

    // 1. fill the shared staging buffer (vertices, then indices on a 256 byte boundary)
    const unsigned long long ibOff = (vbSize + 255ull) & ~255ull;
    const unsigned long long need = ibOff + ibSize;
    if (!p->tileStage || p->tileStageCap < need)
    {
        ComPtr<ID3D12Resource> nb;
        const unsigned long long cap = need + need / 4;                       // headroom: a slightly bigger cell doesn't reallocate
        if (CreateUploadBuffer(d, cap, &nb) != GHOST_OK) return GHOST_FAIL;
        void* ptr = nullptr;
        D3D12_RANGE rr = { 0, 0 };
        if (FAILED(nb->Map(0, &rr, &ptr)) || !ptr) return GHOST_FAIL;
        p->tileStage = nb;                                                     // the GPU is idle between frames, so the old one can go
        p->tileStageMapped = ptr;
        p->tileStageCap = cap;
    }
    memcpy(p->tileStageMapped, verts, (size_t)vbSize);
    memcpy((char*)p->tileStageMapped + ibOff, indices, (size_t)ibSize);

    // 2. the VRAM buffers, only (re)created when the cell needs more room than the slot has
    if (!m.vb || p->tileVBGpuCap[slot] < vbSize)
    {
        ComPtr<ID3D12Resource> g;
        const unsigned long long cap = vbSize + vbSize / 8;
        if (CreateDefaultBuffer(d, cap, &g) != GHOST_OK) return GHOST_FAIL;
        m.vb = g;
        p->tileVBGpuCap[slot] = (unsigned int)cap;
        p->tileVBState[slot] = D3D12_RESOURCE_STATE_COPY_DEST;
    }
    if (!m.ib || p->tileIBGpuCap[slot] < ibSize)
    {
        ComPtr<ID3D12Resource> g;
        const unsigned long long cap = ibSize + ibSize / 8;
        if (CreateDefaultBuffer(d, cap, &g) != GHOST_OK) return GHOST_FAIL;
        m.ib = g;
        p->tileIBGpuCap[slot] = (unsigned int)cap;
        p->tileIBState[slot] = D3D12_RESOURCE_STATE_COPY_DEST;
    }

    // 3. copy staging -> VRAM and put the buffers in their read states
    ID3D12Resource* vbGpu = m.vb.Get();
    ID3D12Resource* ibGpu = m.ib.Get();
    ID3D12Resource* stage = p->tileStage.Get();
    const D3D12_RESOURCE_STATES vbBefore = p->tileVBState[slot], ibBefore = p->tileIBState[slot];
    auto trans = [](ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b)
        {
            D3D12_RESOURCE_BARRIER x = {};
            x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            x.Transition.pResource = r;
            x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            x.Transition.StateBefore = a;
            x.Transition.StateAfter = b;
            return x;
        };
    GhostResult r = rhi->ExecuteOneShot([&](ID3D12GraphicsCommandList* cmd)
        {
            D3D12_RESOURCE_BARRIER b[2];
            UINT n = 0;
            if (vbBefore != D3D12_RESOURCE_STATE_COPY_DEST) b[n++] = trans(vbGpu, vbBefore, D3D12_RESOURCE_STATE_COPY_DEST);
            if (ibBefore != D3D12_RESOURCE_STATE_COPY_DEST) b[n++] = trans(ibGpu, ibBefore, D3D12_RESOURCE_STATE_COPY_DEST);
            if (n) cmd->ResourceBarrier(n, b);
            cmd->CopyBufferRegion(vbGpu, 0, stage, 0, vbSize);
            cmd->CopyBufferRegion(ibGpu, 0, stage, ibOff, ibSize);
            b[0] = trans(vbGpu, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);
            b[1] = trans(ibGpu, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_INDEX_BUFFER);
            cmd->ResourceBarrier(2, b);
        });
    if (r != GHOST_OK) return GHOST_FAIL;
    p->tileVBState[slot] = D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;
    p->tileIBState[slot] = D3D12_RESOURCE_STATE_INDEX_BUFFER;

    m.vbView = { m.vb->GetGPUVirtualAddress(), (UINT)vbSize, sizeof(GhostVertex) };
    m.ibView = { m.ib->GetGPUVirtualAddress(), (UINT)ibSize, DXGI_FORMAT_R32_UINT };
    m.indexCount = indexCount;
    return GHOST_OK;
}

void GhostReleaseTileMesh(GhostPipeline* p, int slot)
{
    if (!p || slot < 0 || slot >= (int)GHOST_MAX_TILEMAPS) return;
    p->meshes[GHOST_TILE_MESH_BASE + slot] = GhostMesh();
    p->tileVBMapped[slot] = p->tileIBMapped[slot] = nullptr;
    p->tileVBCap[slot] = p->tileIBCap[slot] = 0;
    p->tileVBGpuCap[slot] = p->tileIBGpuCap[slot] = 0;
    p->tileVBState[slot] = p->tileIBState[slot] = D3D12_RESOURCE_STATE_COMMON;
}



bool GhostUpdateTextureLevel0(IGhostRHI* rhi, GhostPipeline* p, int index,
    const unsigned char* rgba, unsigned int w, unsigned int h)
{
    if (!rhi || !p || !rgba || index < 0 || index >= (int)p->textureCount || !p->textures[index]) return false;
    ID3D12Device* device = rhi->GetDevice();
    ID3D12Resource* tex = p->textures[index].Get();
    const D3D12_RESOURCE_DESC td = tex->GetDesc();
    if (td.Width != w || td.Height != h) return false;

    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp = {};
    UINT numRows = 0;
    UINT64 rowBytes = 0, total = 0;
    device->GetCopyableFootprints(&td, 0, 1, 0, &fp, &numRows, &rowBytes, &total);

    if (!p->splatUpload || p->splatUploadSize < total)
    {
        p->splatUpload.Reset();
        if (CreateUploadBuffer(device, total, &p->splatUpload) != GHOST_OK) return false;
        p->splatUploadSize = total;
    }
    unsigned char* dst = nullptr;
    D3D12_RANGE rr = { 0, 0 };
    p->splatUpload->Map(0, &rr, (void**)&dst);
    for (UINT row = 0; row < numRows; row++)
        memcpy(dst + fp.Offset + (UINT64)row * fp.Footprint.RowPitch, rgba + (size_t)row * w * 4, (size_t)w * 4);
    p->splatUpload->Unmap(0, nullptr);

    ID3D12Resource* up = p->splatUpload.Get();
    GhostResult r = rhi->ExecuteOneShot([&](ID3D12GraphicsCommandList* cmd)
        {
            D3D12_RESOURCE_BARRIER b = {};
            b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b.Transition.pResource = tex;
            b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            b.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
            cmd->ResourceBarrier(1, &b);

            D3D12_TEXTURE_COPY_LOCATION dl = {};
            dl.pResource = tex;
            dl.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            dl.SubresourceIndex = 0;
            D3D12_TEXTURE_COPY_LOCATION sl = {};
            sl.pResource = up;
            sl.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            sl.PlacedFootprint = fp;
            cmd->CopyTextureRegion(&dl, 0, 0, 0, &sl, nullptr);

            b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
            b.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            cmd->ResourceBarrier(1, &b);
        });
    return r == GHOST_OK;
}

// ============================================================
//  Internal helpers  (no RHI dependency — take raw device)
// ============================================================

static GhostResult CreateDepthBuffer(ID3D12Device* device,
    unsigned int width, unsigned int height,
    GhostPipeline* p, int surfaceId)
{
    if (surfaceId < 0 || surfaceId >= GHOST_MAX_SURFACES) return GHOST_FAIL;
    p->depthBuffers[surfaceId].Reset();
    p->depthW[surfaceId] = p->depthH[surfaceId] = 0;

    D3D12_HEAP_PROPERTIES depthHeapProps = {};
    depthHeapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

    D3D12_RESOURCE_DESC depthDesc = {};
    depthDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    depthDesc.Width = width;
    depthDesc.Height = height;
    depthDesc.DepthOrArraySize = 1;
    depthDesc.MipLevels = 1;  
    depthDesc.Format = DXGI_FORMAT_R24G8_TYPELESS;                 // was D24_UNORM_S8_UINT: typeless so the fog pass can read it
    depthDesc.SampleDesc.Count = 1;
    depthDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

    D3D12_CLEAR_VALUE depthClear = {};
    depthClear.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depthClear.DepthStencil.Depth = 1.0f;
    depthClear.DepthStencil.Stencil = 0;

    HRESULT hr = device->CreateCommittedResource(
        &depthHeapProps, D3D12_HEAP_FLAG_NONE, &depthDesc,
        D3D12_RESOURCE_STATE_DEPTH_WRITE, &depthClear,
        IID_PPV_ARGS(&p->depthBuffers[surfaceId]));
    if (FAILED(hr)) return GHOST_FAIL;

    D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
    dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;

    D3D12_CPU_DESCRIPTOR_HANDLE h = p->dsvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += (SIZE_T)surfaceId * p->dsvIncrement;
    device->CreateDepthStencilView(p->depthBuffers[surfaceId].Get(), &dsvDesc, h);
    p->depthW[surfaceId] = width;
    p->depthH[surfaceId] = height;
    return GHOST_OK;
}

// Release builds must not skip optimization: GhostPS.hlsl is a very large pixel shader
static UINT GhostShaderFlags()
{
#if defined(_DEBUG)
    return D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
    return D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif
}

static void NoteShader(const wchar_t* path, const char* entry)
{
    std::wstring w(path ? path : L"");
    const size_t s = w.find_last_of(L"\\/");
    if (s != std::wstring::npos) w = w.substr(s + 1);
    char buf[200];
    snprintf(buf, sizeof buf, "%ls : %s", w.c_str(), entry ? entry : "");
    GhostLoadNote("Shader", buf);
}

static GhostResult CompileShaderCached(const wchar_t* path, const char* entry, const char* target,
    ID3DInclude* include, ID3DBlob** out)
{
    namespace fs = std::filesystem;
    static std::map<std::wstring, ComPtr<ID3DBlob>> memory;

    const UINT flags = GhostShaderFlags();
    const std::wstring wEntry(entry, entry + strlen(entry));
    const std::wstring wTarget(target, target + strlen(target));
    const fs::path src(path);
    const std::wstring name = src.stem().wstring() + L"_" + wEntry + L"_" + wTarget + L"_" +
        std::to_wstring(flags) + L".cso";

    // 1. already loaded this run (MSAA switches land here)
    auto hit = memory.find(name);
    if (hit != memory.end()) return SUCCEEDED(hit->second.CopyTo(out)) ? GHOST_OK : GHOST_FAIL;

    NoteShader(path, entry);

    // 2. saved by an earlier run, and no .hlsl has changed since
    std::error_code ec;
    const fs::path dir = src.parent_path() / L"cache";
    const fs::path cso = dir / name;
    const auto built = fs::last_write_time(cso, ec);
    bool fresh = !ec;
    if (fresh)
        for (const auto& f : fs::directory_iterator(src.parent_path(), ec))
            if (f.path().extension() == L".hlsl" && f.last_write_time(ec) > built) { fresh = false; break; }

    ComPtr<ID3DBlob> blob;
    if (!fresh || FAILED(D3DReadFileToBlob(cso.c_str(), &blob)))
    {
        // 3. compile, then save
        ComPtr<ID3DBlob> err;
        blob.Reset();
        if (FAILED(D3DCompileFromFile(path, nullptr, include, entry, target, flags, 0, &blob, &err)))
        {
            if (err) OutputDebugStringA((char*)err->GetBufferPointer());
            return GHOST_FAIL;
        }
        fs::create_directories(dir, ec);
        D3DWriteBlobToFile(blob.Get(), cso.c_str(), TRUE);   // if this fails, it compiles again next run
    }
    memory[name] = blob;
    return SUCCEEDED(blob.CopyTo(out)) ? GHOST_OK : GHOST_FAIL;
}

static GhostResult CompileShaderFromFile(const wchar_t* path, const char* entry, const char* target, ID3DBlob** out)
{
    return CompileShaderCached(path, entry, target, nullptr, out);
}

static GhostResult CompileShaderFromFileInc(const wchar_t* path, const char* entry, const char* target, ID3DBlob** out)
{
    return CompileShaderCached(path, entry, target, D3D_COMPILE_STANDARD_FILE_INCLUDE, out);
}

// Folder that GhostX.dll lives in (with the trailing backslash)
static std::wstring ModuleDir()
{
    HMODULE h = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        (LPCWSTR)&ModuleDir, &h);
    wchar_t buf[1024];
    DWORD n = GetModuleFileNameW(h, buf, 1024);
    std::wstring p(buf, n);
    size_t slash = p.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"" : p.substr(0, slash + 1);
}

// shaders\<file> next to the DLL, falling back to the old working-directory path
static std::wstring ShaderPath(const wchar_t* file)
{
    std::wstring a = ModuleDir() + L"shaders\\" + file;
    if (GetFileAttributesW(a.c_str()) != INVALID_FILE_ATTRIBUTES) return a;
    return std::wstring(L"shaders/") + file;
}
std::wstring GhostShaderPath(const wchar_t* file) { return ShaderPath(file); }

static const D3D12_INPUT_ELEMENT_DESC kFoliLayout[6] =
{
    { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0,  0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 28, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 40, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    { "INSTPOS",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1,  0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
    { "INSTROT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
};

// The instanced scene PSO: GhostVS.hlsl FoliageVS + the normal PSMain. Rebuilt with the MSAA sample count. Keeps the old one if it fails.
static GhostResult BuildFoliageScenePSO(ID3D12Device* device, GhostPipeline* p, ID3DBlob* ps, unsigned int samples)
{
    ComPtr<ID3DBlob> vs;
    if (CompileShaderFromFile(ShaderPath(L"GhostVS.hlsl").c_str(), "FoliageVS", "vs_5_1", &vs) != GHOST_OK) return GHOST_FAIL;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {};
    d.pRootSignature = p->rootSignature.Get();
    d.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
    d.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
    d.InputLayout = { kFoliLayout, 6 };
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.RTVFormats[0] = GHOST_DATA_FORMAT;
    d.NumRenderTargets = 1;
    d.SampleDesc.Count = samples < 1 ? 1 : samples;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = TRUE;
    d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.DepthStencilState.DepthEnable = TRUE;
    d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
    d.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
    ComPtr<ID3D12PipelineState> pso;
    if (FAILED(device->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&pso)))) return GHOST_FAIL;
    p->foliagePso = pso;
    return GHOST_OK;
}

static const D3D12_INPUT_ELEMENT_DESC kInstLayout[7] =
{
    { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0,  0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 28, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 40, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    { "INSTM",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1,  0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
    { "INSTM",    1, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
    { "INSTM",    2, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 32, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
};

static GhostResult BuildInstancedScenePSO(ID3D12Device* device, GhostPipeline* p, ID3DBlob* ps, unsigned int samples)
{
    ComPtr<ID3DBlob> vs;
    if (CompileShaderFromFile(ShaderPath(L"GhostVS.hlsl").c_str(), "InstancedVS", "vs_5_1", &vs) != GHOST_OK) return GHOST_FAIL;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {};
    d.pRootSignature = p->rootSignature.Get();
    d.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
    d.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
    d.InputLayout = { kInstLayout, 7 };
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.RTVFormats[0] = GHOST_DATA_FORMAT;
    d.NumRenderTargets = 1;
    d.SampleDesc.Count = samples < 1 ? 1 : samples;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = TRUE;
    d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.DepthStencilState.DepthEnable = TRUE;
    d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
    d.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
    ComPtr<ID3D12PipelineState> pso;
    if (FAILED(device->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&pso)))) return GHOST_FAIL;
    p->instPso = pso;
    return GHOST_OK;
}

static const D3D12_INPUT_ELEMENT_DESC kSkinLayout[10] =
{
    { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },   // static mesh: colour + uv only
    { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 40, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    { "SKINPOS",  0, DXGI_FORMAT_R32G32B32_FLOAT,    1,  0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },   // GhostSkinVert
    { "SKINNRM",  0, DXGI_FORMAT_R32G32B32_FLOAT,    1, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    { "SKINJ",    0, DXGI_FORMAT_R16G16B16A16_UINT,  1, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    { "SKINW",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    { "INSTM",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 2,  0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
    { "INSTM",    1, DXGI_FORMAT_R32G32B32A32_FLOAT, 2, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
    { "INSTM",    2, DXGI_FORMAT_R32G32B32A32_FLOAT, 2, 32, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
    { "INSTBONE", 0, DXGI_FORMAT_R32_UINT,           2, 48, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
};

// Opaque + translucent skinned scene PSOs. Rebuilt with the MSAA sample count. The old ones stay if this fails.
static GhostResult BuildSkinnedScenePSOs(ID3D12Device* device, GhostPipeline* p, ID3DBlob* ps, unsigned int samples)
{
    ComPtr<ID3DBlob> vs;
    if (CompileShaderFromFile(ShaderPath(L"GhostVS.hlsl").c_str(), "SkinnedVS", "vs_5_1", &vs) != GHOST_OK) return GHOST_FAIL;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {};
    d.pRootSignature = p->rootSignature.Get();
    d.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
    d.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
    d.InputLayout = { kSkinLayout, 10 };
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.RTVFormats[0] = GHOST_DATA_FORMAT;
    d.NumRenderTargets = 1;
    d.SampleDesc.Count = samples < 1 ? 1 : samples;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = TRUE;
    d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.DepthStencilState.DepthEnable = TRUE;
    d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
    d.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

    D3D12_GRAPHICS_PIPELINE_STATE_DESC bd = d;                       // translucent: premultiplied, no depth write
    D3D12_RENDER_TARGET_BLEND_DESC& tb = bd.BlendState.RenderTarget[0];
    tb.BlendEnable = TRUE;
    tb.SrcBlend = D3D12_BLEND_ONE;       tb.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;       tb.BlendOp = D3D12_BLEND_OP_ADD;
    tb.SrcBlendAlpha = D3D12_BLEND_ONE;  tb.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;  tb.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    tb.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    bd.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;

    ComPtr<ID3D12PipelineState> a, b;
    if (FAILED(device->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&a))) ||
        FAILED(device->CreateGraphicsPipelineState(&bd, IID_PPV_ARGS(&b)))) return GHOST_FAIL;
    p->skinPso = a;
    p->skinBlendPso = b;
    return GHOST_OK;
}

// Every draw that uses the main root signature binds the shadow maps (parameter 3) and the material map table (parameter 4)
static void BindShadowTable(ID3D12GraphicsCommandList* cmd, GhostPipeline* p)
{
    D3D12_GPU_DESCRIPTOR_HANDLE h = p->cbvHeap->GetGPUDescriptorHandleForHeapStart();
    h.ptr += (UINT64)GHOST_SHADOW_SRV_INDEX * p->srvIncrement;
    cmd->SetGraphicsRootDescriptorTable(3, h);

    D3D12_GPU_DESCRIPTOR_HANDLE m = p->cbvHeap->GetGPUDescriptorHandleForHeapStart();
    m.ptr += (UINT64)GHOST_DATA_SRV_BASE * p->srvIncrement;
    cmd->SetGraphicsRootDescriptorTable(4, m);
}
// ---- Mip chain (box filter in linear space, RGBA8 sRGB in/out) ----
struct MipLevel { unsigned int w, h; std::vector<unsigned char> px; };

static float SrgbToLinear(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static float LinearToSrgb(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * powf(c, 1.0f / 2.4f) - 0.055f; }

static void BuildMipChain(const unsigned char* rgba, unsigned int w, unsigned int h,
    std::vector<MipLevel>& out)
{
    float lut[256];
    for (int i = 0; i < 256; i++) lut[i] = SrgbToLinear(i / 255.0f);
    unsigned char enc[4096];
    for (int i = 0; i < 4096; i++)
        enc[i] = (unsigned char)(LinearToSrgb(i / 4095.0f) * 255.0f + 0.5f);

    out.clear();
    MipLevel m0;
    m0.w = w; m0.h = h;
    m0.px.assign(rgba, rgba + (size_t)w * h * 4);
    out.push_back(std::move(m0));

    while (out.back().w > 1 || out.back().h > 1)
    {
        const MipLevel& s = out.back();
        MipLevel d;
        d.w = s.w > 1 ? s.w / 2 : 1;
        d.h = s.h > 1 ? s.h / 2 : 1;
        d.px.resize((size_t)d.w * d.h * 4);

        for (unsigned int y = 0; y < d.h; y++)
            for (unsigned int x = 0; x < d.w; x++)
            {
                unsigned int x0 = x * 2, y0 = y * 2;
                unsigned int x1 = (x0 + 1 < s.w) ? x0 + 1 : s.w - 1;
                unsigned int y1 = (y0 + 1 < s.h) ? y0 + 1 : s.h - 1;
                const unsigned char* a = &s.px[((size_t)y0 * s.w + x0) * 4];
                const unsigned char* b = &s.px[((size_t)y0 * s.w + x1) * 4];
                const unsigned char* c = &s.px[((size_t)y1 * s.w + x0) * 4];
                const unsigned char* e = &s.px[((size_t)y1 * s.w + x1) * 4];
                unsigned char* o = &d.px[((size_t)y * d.w + x) * 4];

                for (int k = 0; k < 3; k++)
                {
                    float v = (lut[a[k]] + lut[b[k]] + lut[c[k]] + lut[e[k]]) * 0.25f;
                    v = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
                    o[k] = enc[(int)(v * 4095.0f + 0.5f)];
                }
                o[3] = (unsigned char)(((int)a[3] + b[3] + c[3] + e[3] + 2) / 4);
            }
        out.push_back(std::move(d));
    }
}

// Builds the shadow map array at `size` x `size`, its DSVs and its SRV. Nothing changes if the allocation fails.
static GhostResult CreateShadowMap(ID3D12Device* device, GhostPipeline* p, unsigned int size)
{
    D3D12_HEAP_PROPERTIES hp = {};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;

    D3D12_RESOURCE_DESC rd = {};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = size;
    rd.Height = size;
    rd.DepthOrArraySize = GHOST_SHADOW_SLICES;
    rd.MipLevels = 1;
    rd.Format = DXGI_FORMAT_R32_TYPELESS;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

    D3D12_CLEAR_VALUE cv = {};
    cv.Format = DXGI_FORMAT_D32_FLOAT;
    cv.DepthStencil.Depth = 1.0f;

    ComPtr<ID3D12Resource> map;
    if (FAILED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &cv, IID_PPV_ARGS(&map))))
        return GHOST_FAIL;

    for (UINT i = 0; i < GHOST_SHADOW_SLICES; i++)
    {
        D3D12_DEPTH_STENCIL_VIEW_DESC dv = {};
        dv.Format = DXGI_FORMAT_D32_FLOAT;
        dv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
        dv.Texture2DArray.MipSlice = 0;
        dv.Texture2DArray.FirstArraySlice = i;
        dv.Texture2DArray.ArraySize = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE h = p->shadowDsvHeap->GetCPUDescriptorHandleForHeapStart();
        h.ptr += (SIZE_T)i * p->shadowDsvInc;
        device->CreateDepthStencilView(map.Get(), &dv, h);
    }

    D3D12_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = DXGI_FORMAT_R32_FLOAT;
    sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
    sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sv.Texture2DArray.MostDetailedMip = 0;
    sv.Texture2DArray.MipLevels = 1;
    sv.Texture2DArray.FirstArraySlice = 0;
    sv.Texture2DArray.ArraySize = GHOST_SHADOW_SLICES;
    D3D12_CPU_DESCRIPTOR_HANDLE sh = p->cbvHeap->GetCPUDescriptorHandleForHeapStart();
    sh.ptr += (SIZE_T)GHOST_SHADOW_SRV_INDEX * p->srvIncrement;
    device->CreateShaderResourceView(map.Get(), &sv, sh);

    p->shadowMap = map;                         // the GPU is idle between frames, so the old map can be released here
    return GHOST_OK;
}

GhostResult GhostSetShadowSize(IGhostRHI* rhi, GhostPipeline* p, unsigned int size)
{
    if (!rhi || !p || !p->shadowDsvHeap) return GHOST_FAIL;
    if (size == p->shadowSize) return GHOST_OK;
    if (CreateShadowMap(rhi->GetDevice(), p, size) != GHOST_OK) return GHOST_FAIL;
    p->shadowSize = size;
    return GHOST_OK;
}







static GhostResult UploadMesh(ID3D12Device* device, GhostMesh& m,
    const void* verts, unsigned int vbSize,
    const unsigned short* idx, unsigned int ibSize)
{
    D3D12_RANGE rr = { 0, 0 };
    void* p = nullptr;

    if (CreateUploadBuffer(device, vbSize, &m.vb) != GHOST_OK) return GHOST_FAIL;
    m.vb->Map(0, &rr, &p);
    memcpy(p, verts, vbSize);
    m.vb->Unmap(0, nullptr);
    m.vbView = { m.vb->GetGPUVirtualAddress(), vbSize, sizeof(GhostVertex) };

    if (CreateUploadBuffer(device, ibSize, &m.ib) != GHOST_OK) return GHOST_FAIL;
    m.ib->Map(0, &rr, &p);
    memcpy(p, idx, ibSize);
    m.ib->Unmap(0, nullptr);
    m.ibView = { m.ib->GetGPUVirtualAddress(), ibSize, DXGI_FORMAT_R16_UINT };
    m.indexCount = ibSize / sizeof(unsigned short);
    return GHOST_OK;
}

// ============================================================
//  GhostPipelineCreate
// ============================================================

struct UIVertex { float x, y, u, v, r, g, b, a; };      // 32 bytes

GhostResult GhostPipelineCreate(IGhostRHI* rhi,
    const GhostPipelineDesc* desc,
    GhostPipeline** outPipeline)
{
    GhostPipeline* p = new GhostPipeline();
    ID3D12Device* device = rhi->GetDevice();

    p->viewport = { 0, 0, (float)desc->width, (float)desc->height, 0.0f, 1.0f };
    p->scissorRect = { 0, 0, (long)desc->width,  (long)desc->height };

    // ---- Root Signature — b0 (per-object), b1 (scene), table t0 (texture), 4 static samplers ----
    D3D12_DESCRIPTOR_RANGE srvRange = {};
    srvRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    srvRange.NumDescriptors = 1;
    srvRange.BaseShaderRegister = 0;
    srvRange.RegisterSpace = 0;
    srvRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    // add after SRV range block this may be incorrrect
    D3D12_DESCRIPTOR_RANGE shadowRange = {};
    shadowRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    shadowRange.NumDescriptors = 1 + GHOST_MAX_PROBES + 4;   // t1 shadow, t2..t9 probes, t10/t11 fog, t12/t13 SSR history
    shadowRange.BaseShaderRegister = 1;                       // t1
    shadowRange.RegisterSpace = 0;
    shadowRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    D3D12_DESCRIPTOR_RANGE mapRange = {};                       // gTex[256] : register(t0, space1)
    mapRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    mapRange.NumDescriptors = GHOST_MAX_TEXTURES + 1;
    mapRange.BaseShaderRegister = 0;
    mapRange.RegisterSpace = 1;
    mapRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    D3D12_ROOT_PARAMETER rp[5] = {};

    // b0 — per-object CB (transform + material), VS and PS.
    rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rp[0].Descriptor.ShaderRegister = 0;
    rp[0].Descriptor.RegisterSpace = 0;
    rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;     // was D3D12_SHADER_VISIBILITY_VERTEX

    // b1 — scene CB (ambient + lights), pixel shader only
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rp[1].Descriptor.ShaderRegister = 1;
    rp[1].Descriptor.RegisterSpace = 0;
    rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    // t0 — the object's texture, pixel shader only
    rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rp[2].DescriptorTable.NumDescriptorRanges = 1;
    rp[2].DescriptorTable.pDescriptorRanges = &srvRange;
    rp[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    // t1 — the shadow maps (texture array), pixel shader only
    rp[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rp[3].DescriptorTable.NumDescriptorRanges = 1;
    rp[3].DescriptorTable.pDescriptorRanges = &shadowRange;
    rp[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    rp[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rp[4].DescriptorTable.NumDescriptorRanges = 1;
    rp[4].DescriptorTable.pDescriptorRanges = &mapRange;
    rp[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;        // the vertex shader samples the WPO map too

    // s0 linear/wrap, s1 linear/clamp, s2 point/wrap, s3 point/clamp
    D3D12_STATIC_SAMPLER_DESC samplers[13] = {};
    const D3D12_FILTER filters[4] = {
        D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_FILTER_MIN_MAG_MIP_LINEAR,
        D3D12_FILTER_MIN_MAG_MIP_POINT,  D3D12_FILTER_MIN_MAG_MIP_POINT };
    const D3D12_TEXTURE_ADDRESS_MODE modes[4] = {
        D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
        D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP };
    for (int i = 0; i < 4; i++)
    {
        samplers[i].Filter = filters[i];
        samplers[i].AddressU = modes[i];
        samplers[i].AddressV = modes[i];
        samplers[i].AddressW = modes[i];
        samplers[i].MipLODBias = 0.0f;
        samplers[i].MaxAnisotropy = 1;
        samplers[i].ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        samplers[i].BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_BLACK;
        samplers[i].MinLOD = 0.0f;
        samplers[i].MaxLOD = D3D12_FLOAT32_MAX;
        samplers[i].ShaderRegister = (UINT)i;
        samplers[i].RegisterSpace = 0;
        samplers[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    }
    // s4: comparison sampler for hardware PCF shadow lookups
    samplers[4] = samplers[1];                       // linear + clamp, same visibility
    samplers[4].Filter = D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    samplers[4].ComparisonFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
    samplers[4].ShaderRegister = 4;
    for (int k = 0; k < 4; k++)                                   // s5..s12: anisotropic 2x / 4x / 8x / 16x, each wrap then clamp
        for (int c = 0; c < 2; c++)
        {
            D3D12_STATIC_SAMPLER_DESC& a = samplers[5 + k * 2 + c];
            a = samplers[c];                                      // linear wrap / linear clamp
            a.Filter = D3D12_FILTER_ANISOTROPIC;
            a.MaxAnisotropy = 2u << k;
            a.ShaderRegister = (UINT)(5 + k * 2 + c);
        }
    D3D12_ROOT_SIGNATURE_DESC rsd = {};
    rsd.NumParameters = 5;
    rsd.pParameters = rp;
    rsd.NumStaticSamplers = 13;
    rsd.pStaticSamplers = samplers;
    rsd.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    ComPtr<ID3DBlob> rsBlob, rsErr;
    if (FAILED(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1,
        &rsBlob, &rsErr)))
    {
        delete p; return GHOST_FAIL;
    }

    if (FAILED(device->CreateRootSignature(0, rsBlob->GetBufferPointer(),
        rsBlob->GetBufferSize(),
        IID_PPV_ARGS(&p->rootSignature))))
    {
        delete p; return GHOST_FAIL;
    }
    // ---- Shadow root signature: b0 object, b2 root constants (light matrix etc.), t0 texture (sprite alpha) ----
    D3D12_ROOT_PARAMETER sp[4] = {};
    sp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    sp[0].Descriptor.ShaderRegister = 0;
    sp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    sp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    sp[1].Constants.ShaderRegister = 2;
    sp[1].Constants.RegisterSpace = 0;
    sp[1].Constants.Num32BitValues = 24;
    sp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    sp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    sp[2].DescriptorTable.NumDescriptorRanges = 1;
    sp[2].DescriptorTable.pDescriptorRanges = &srvRange;
    sp[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    sp[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;        // bone matrices (t0, space2), vertex shader only
    sp[3].Descriptor.ShaderRegister = 0;
    sp[3].Descriptor.RegisterSpace = 2;
    sp[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;


    D3D12_ROOT_SIGNATURE_DESC ssd = {};
    ssd.NumParameters = 4;
    ssd.pParameters = sp;
    ssd.NumStaticSamplers = 4;
    ssd.pStaticSamplers = samplers;
    ssd.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    ComPtr<ID3DBlob> ssBlob, ssErr;
    if (FAILED(D3D12SerializeRootSignature(&ssd, D3D_ROOT_SIGNATURE_VERSION_1, &ssBlob, &ssErr)) ||
        FAILED(device->CreateRootSignature(0, ssBlob->GetBufferPointer(), ssBlob->GetBufferSize(),
            IID_PPV_ARGS(&p->shadowRootSig))))
    {
        delete p; return GHOST_FAIL;
    }
    // ---- Shaders ----
    ComPtr<ID3DBlob> vs, ps;
    if (CompileShaderFromFile(ShaderPath(L"GhostVS.hlsl").c_str(), "VSMain", "vs_5_1", &vs) != GHOST_OK)
    {
        delete p; return GHOST_FAIL;
    }
    if (CompileShaderFromFile(ShaderPath(L"GhostPS.hlsl").c_str(), "PSMain", "ps_5_1", &ps) != GHOST_OK)
    {
        delete p; return GHOST_FAIL;
    }

    // ---- PSO ----
    D3D12_INPUT_ELEMENT_DESC layout[] =
    {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0,  0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 28, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 40, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    };
 
    D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
    psoDesc.pRootSignature = p->rootSignature.Get();
    psoDesc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
    psoDesc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
    psoDesc.InputLayout = { layout, 4 }; 
    psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    psoDesc.RTVFormats[0] = GHOST_DATA_FORMAT;          // was DXGI_FORMAT_R8G8B8A8_UNORM. pso, blendPso, addPso and skyPso derive from this
    /*
    psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    */
    psoDesc.NumRenderTargets = 1;
    psoDesc.SampleDesc.Count = 1;
    psoDesc.SampleMask = UINT_MAX;
    psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    psoDesc.RasterizerState.FrontCounterClockwise = FALSE;
    psoDesc.RasterizerState.DepthClipEnable = TRUE;
    psoDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    psoDesc.DepthStencilState.DepthEnable = TRUE;
    psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
    psoDesc.DepthStencilState.StencilEnable = FALSE;
    psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

    if (FAILED(device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&p->pso))))
    {
        delete p; return GHOST_FAIL;
    }
  
    {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC bd = psoDesc;         // translucent: premultiplied blend, no depth write
        D3D12_RENDER_TARGET_BLEND_DESC& tb = bd.BlendState.RenderTarget[0];
        tb.BlendEnable = TRUE;
        tb.SrcBlend = D3D12_BLEND_ONE;            tb.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;   tb.BlendOp = D3D12_BLEND_OP_ADD;
        tb.SrcBlendAlpha = D3D12_BLEND_ONE;       tb.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA; tb.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        tb.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        bd.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        if (FAILED(device->CreateGraphicsPipelineState(&bd, IID_PPV_ARGS(&p->blendPso)))) { delete p; return GHOST_FAIL; }
    }

    {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC ad = psoDesc;          // Tile Map layers: added on top of the first pass (same geometry, same depth)
        D3D12_RENDER_TARGET_BLEND_DESC& ab = ad.BlendState.RenderTarget[0];
        ab.BlendEnable = TRUE;
        ab.SrcBlend = D3D12_BLEND_ONE;       ab.DestBlend = D3D12_BLEND_ONE;       ab.BlendOp = D3D12_BLEND_OP_ADD;
        ab.SrcBlendAlpha = D3D12_BLEND_ZERO; ab.DestBlendAlpha = D3D12_BLEND_ONE;  ab.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        ab.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN | D3D12_COLOR_WRITE_ENABLE_BLUE;
        ad.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        ad.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        if (FAILED(device->CreateGraphicsPipelineState(&ad, IID_PPV_ARGS(&p->addPso)))) { delete p; return GHOST_FAIL; }
    }


    // ---- Icon PSO: unlit billboard quads, no vertex buffer, drawn on top ----
    ComPtr<ID3DBlob> ivs, ips;
    if (CompileShaderFromFile(ShaderPath(L"GhostVS.hlsl").c_str(), "IconVS", "vs_5_1", &ivs) != GHOST_OK ||
        CompileShaderFromFile(ShaderPath(L"GhostPS.hlsl").c_str(), "IconPS", "ps_5_1", &ips) != GHOST_OK)
    {
        delete p; return GHOST_FAIL;
    }
    // ---- Blit PSO: fullscreen quad that shows an offscreen image, no depth ----
    ComPtr<ID3DBlob> bvs, bps;
    if (CompileShaderFromFile(ShaderPath(L"GhostVS.hlsl").c_str(), "BlitVS", "vs_5_1", &bvs) != GHOST_OK ||
        CompileShaderFromFile(ShaderPath(L"GhostPS.hlsl").c_str(), "BlitPS", "ps_5_1", &bps) != GHOST_OK)
    {
        delete p; return GHOST_FAIL;
    }



    D3D12_GRAPHICS_PIPELINE_STATE_DESC blitDesc = psoDesc;
    blitDesc.VS = { bvs->GetBufferPointer(), bvs->GetBufferSize() };
    blitDesc.PS = { bps->GetBufferPointer(), bps->GetBufferSize() };
    blitDesc.InputLayout = { nullptr, 0 };
    blitDesc.DepthStencilState.DepthEnable = FALSE;
    blitDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    blitDesc.DSVFormat = DXGI_FORMAT_UNKNOWN;
    blitDesc.RTVFormats[0] = GhostFmt().display;

    if (FAILED(device->CreateGraphicsPipelineState(&blitDesc, IID_PPV_ARGS(&p->blitPso))))
    {
        delete p; return GHOST_FAIL;
    }

    // ---- UI PSO: alpha-blended quads, no depth ----
    ComPtr<ID3DBlob> uvs, ups;
    if (CompileShaderFromFile(ShaderPath(L"GhostVS.hlsl").c_str(), "UIVS", "vs_5_1", &uvs) != GHOST_OK ||
        CompileShaderFromFile(ShaderPath(L"GhostPS.hlsl").c_str(), "UIPS", "ps_5_1", &ups) != GHOST_OK)
    {
        delete p; return GHOST_FAIL;
    }

    D3D12_INPUT_ELEMENT_DESC uiLayout[] =
    {
        { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,       0,  0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0,  8, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    };

    D3D12_GRAPHICS_PIPELINE_STATE_DESC uiDesc = psoDesc;
    uiDesc.VS = { uvs->GetBufferPointer(), uvs->GetBufferSize() };
    uiDesc.PS = { ups->GetBufferPointer(), ups->GetBufferSize() };
    uiDesc.InputLayout = { uiLayout, 3 };
    uiDesc.RTVFormats[0] = GhostFmt().display;
    uiDesc.DepthStencilState.DepthEnable = FALSE;
    uiDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    D3D12_RENDER_TARGET_BLEND_DESC& bl = uiDesc.BlendState.RenderTarget[0];
    bl.BlendEnable = TRUE;
    bl.SrcBlend = D3D12_BLEND_SRC_ALPHA;
    bl.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    bl.BlendOp = D3D12_BLEND_OP_ADD;
    bl.SrcBlendAlpha = D3D12_BLEND_ONE;
    bl.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
    bl.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    bl.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

    if (FAILED(device->CreateGraphicsPipelineState(&uiDesc, IID_PPV_ARGS(&p->uiPso))))
    {
        delete p; return GHOST_FAIL;
    }

    if (CreateUploadBuffer(device, sizeof(UIVertex) * 6 * GHOST_UI_MAX_QUADS, &p->uiVB) != GHOST_OK)
    {
        delete p; return GHOST_FAIL;
    }
    D3D12_RANGE uiRange = { 0, 0 };
    p->uiVB->Map(0, &uiRange, &p->uiMapped);

    // ---- Overlay PSOs: float3 position, so grid lines can be depth tested ----
    ComPtr<ID3DBlob> ovs;
    if (CompileShaderFromFile(ShaderPath(L"GhostVS.hlsl").c_str(), "OverlayVS", "vs_5_1", &ovs) != GHOST_OK)
    {
        delete p; return GHOST_FAIL;
    }
    D3D12_INPUT_ELEMENT_DESC ovLayout[] =
    {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0,  0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 20, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    };

    D3D12_GRAPHICS_PIPELINE_STATE_DESC ovTop = uiDesc;               // alpha blended, no depth, pixel shader UIPS
    ovTop.VS = { ovs->GetBufferPointer(), ovs->GetBufferSize() };
    ovTop.InputLayout = { ovLayout, 3 };
    if (FAILED(device->CreateGraphicsPipelineState(&ovTop, IID_PPV_ARGS(&p->overlayTopPso))))
    {
        delete p; return GHOST_FAIL;
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC ovDepth = ovTop;
    ovDepth.DepthStencilState.DepthEnable = TRUE;
    ovDepth.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    ovDepth.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
    if (FAILED(device->CreateGraphicsPipelineState(&ovDepth, IID_PPV_ARGS(&p->overlayDepthPso))))
    {
        delete p; return GHOST_FAIL;
    }

    if (CreateUploadBuffer(device, sizeof(GhostOverlayVertex) * GHOST_OVERLAY_MAX_VERTS, &p->ovVB) != GHOST_OK)
    {
        delete p; return GHOST_FAIL;
    }
    D3D12_RANGE ovRange = { 0, 0 };
    p->ovVB->Map(0, &ovRange, &p->ovMapped);


    // ---- Sky PSO: full-screen triangle, alpha blended, no depth ----
    ComPtr<ID3DBlob> svs, sps;
    if (CompileShaderFromFile(ShaderPath(L"GhostVS.hlsl").c_str(), "SkyVS", "vs_5_1", &svs) != GHOST_OK ||
        CompileShaderFromFile(ShaderPath(L"GhostPS.hlsl").c_str(), "SkyPS", "ps_5_1", &sps) != GHOST_OK)
    {
        delete p; return GHOST_FAIL;
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC skyDesc = psoDesc;
    skyDesc.VS = { svs->GetBufferPointer(), svs->GetBufferSize() };
    skyDesc.PS = { sps->GetBufferPointer(), sps->GetBufferSize() };
    skyDesc.InputLayout = { nullptr, 0 };
    skyDesc.DepthStencilState.DepthEnable = FALSE;
    skyDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    D3D12_RENDER_TARGET_BLEND_DESC& sb = skyDesc.BlendState.RenderTarget[0];
    sb.BlendEnable = TRUE;
    sb.SrcBlend = D3D12_BLEND_SRC_ALPHA;
    sb.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    sb.BlendOp = D3D12_BLEND_OP_ADD;
    sb.SrcBlendAlpha = D3D12_BLEND_ONE;
    sb.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
    sb.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    sb.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

    if (FAILED(device->CreateGraphicsPipelineState(&skyDesc, IID_PPV_ARGS(&p->skyPso))))
    {
        delete p; return GHOST_FAIL;
    }

    // ---- Shadow PSO: depth only, double sided, the pixel shader writes the depth ----
    ComPtr<ID3DBlob> shv, shp;
    if (CompileShaderFromFile(ShaderPath(L"GhostVS.hlsl").c_str(), "ShadowVS", "vs_5_1", &shv) != GHOST_OK ||
        CompileShaderFromFile(ShaderPath(L"GhostPS.hlsl").c_str(), "ShadowPS", "ps_5_1", &shp) != GHOST_OK)
    {
        delete p; return GHOST_FAIL;
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC shd = {};
    shd.pRootSignature = p->shadowRootSig.Get();
    shd.VS = { shv->GetBufferPointer(), shv->GetBufferSize() };
    shd.PS = { shp->GetBufferPointer(), shp->GetBufferSize() };
    shd.InputLayout = { layout, 4 };
    shd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    shd.NumRenderTargets = 0;
    shd.SampleDesc.Count = 1;
    shd.SampleMask = UINT_MAX;
    shd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    shd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    shd.RasterizerState.DepthClipEnable = FALSE;            // casters in front of the light's near plane still count
    shd.DepthStencilState.DepthEnable = TRUE;
    shd.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    shd.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
    shd.DSVFormat = DXGI_FORMAT_D32_FLOAT;

    if (FAILED(device->CreateGraphicsPipelineState(&shd, IID_PPV_ARGS(&p->shadowPso))))
    {
        delete p; return GHOST_FAIL;
    }


    D3D12_GRAPHICS_PIPELINE_STATE_DESC iconDesc = psoDesc;
    iconDesc.VS = { ivs->GetBufferPointer(), ivs->GetBufferSize() };
    iconDesc.PS = { ips->GetBufferPointer(), ips->GetBufferSize() };
    iconDesc.InputLayout = { nullptr, 0 };
    iconDesc.RTVFormats[0] = GhostFmt().display;
    iconDesc.DepthStencilState.DepthEnable = FALSE;
    iconDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;

    if (FAILED(device->CreateGraphicsPipelineState(&iconDesc, IID_PPV_ARGS(&p->iconPso))))
    {
        delete p; return GHOST_FAIL;
    }

    {   // Volumetric fog pass. Optional: if it fails to compile, fog stays off and everything else keeps working
        ComPtr<ID3DBlob> fvs, fps;
        if (CompileShaderFromFile(ShaderPath(L"GhostVS.hlsl").c_str(), "FogVS", "vs_5_1", &fvs) == GHOST_OK &&
            CompileShaderFromFileInc(ShaderPath(L"GhostFog.hlsl").c_str(), "FogPS", "ps_5_1", &fps) == GHOST_OK)
        {
            D3D12_GRAPHICS_PIPELINE_STATE_DESC fd = psoDesc;                 // HDR format, 1 sample, main root signature
            fd.VS = { fvs->GetBufferPointer(), fvs->GetBufferSize() };
            fd.PS = { fps->GetBufferPointer(), fps->GetBufferSize() };
            fd.InputLayout = { nullptr, 0 };
            fd.DepthStencilState.DepthEnable = FALSE;
            fd.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
            fd.DSVFormat = DXGI_FORMAT_UNKNOWN;
            if (FAILED(device->CreateGraphicsPipelineState(&fd, IID_PPV_ARGS(&p->fogPso)))) p->fogPso.Reset();
        }
        else OutputDebugStringA("[GhostX] Fog shader failed to compile: volumetric fog is disabled.\n");
    }

    if (BuildFoliageScenePSO(device, p, ps.Get(), 1) != GHOST_OK)
        OutputDebugStringA("[GhostX] Foliage shader failed to compile: foliage is disabled.\n");
    {   // instanced shadow PSO (shd / shp are the shadow desc + pixel shader from above)
        ComPtr<ID3DBlob> fsv;
        if (CompileShaderFromFile(ShaderPath(L"GhostVS.hlsl").c_str(), "FoliageShadowVS", "vs_5_1", &fsv) == GHOST_OK)
        {
            D3D12_GRAPHICS_PIPELINE_STATE_DESC fd = shd;
            fd.VS = { fsv->GetBufferPointer(), fsv->GetBufferSize() };
            fd.InputLayout = { kFoliLayout, 6 };
            if (FAILED(device->CreateGraphicsPipelineState(&fd, IID_PPV_ARGS(&p->foliageShadowPso)))) p->foliageShadowPso.Reset();
        }
    }

    if (BuildInstancedScenePSO(device, p, ps.Get(), 1) != GHOST_OK)
        OutputDebugStringA("[GhostX] Instancing shader failed: objects draw one at a time.\n");
    {
        ComPtr<ID3DBlob> isv;
        if (CompileShaderFromFile(ShaderPath(L"GhostVS.hlsl").c_str(), "InstancedShadowVS", "vs_5_1", &isv) == GHOST_OK)
        {
            D3D12_GRAPHICS_PIPELINE_STATE_DESC d = shd;
            d.VS = { isv->GetBufferPointer(), isv->GetBufferSize() };
            d.InputLayout = { kInstLayout, 7 };
            if (FAILED(device->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&p->instShadowPso)))) p->instShadowPso.Reset();
        }
    }
    if (CreateUploadBuffer(device, (unsigned long long)GHOST_MAX_INSTANCES * sizeof(GhostInstanceXform), &p->instBuf) == GHOST_OK)
    {
        D3D12_RANGE none = { 0, 0 };
        if (FAILED(p->instBuf->Map(0, &none, &p->instMapped))) p->instMapped = nullptr;
    }

    // ---- GPU skinning: PSOs, bone matrices, skinned instance stream ----
    if (BuildSkinnedScenePSOs(device, p, ps.Get(), 1) != GHOST_OK)
        OutputDebugStringA("[GhostX] Skinning shader failed: animated models use the CPU path.\n");
    {
        ComPtr<ID3DBlob> ssv;
        if (CompileShaderFromFile(ShaderPath(L"GhostVS.hlsl").c_str(), "SkinnedShadowVS", "vs_5_1", &ssv) == GHOST_OK)
        {
            D3D12_GRAPHICS_PIPELINE_STATE_DESC d = shd;
            d.VS = { ssv->GetBufferPointer(), ssv->GetBufferSize() };
            d.InputLayout = { kSkinLayout, 10 };
            if (FAILED(device->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&p->skinShadowPso)))) p->skinShadowPso.Reset();
        }
    }
    if (CreateUploadBuffer(device, (unsigned long long)GHOST_MAX_BONE_MATS * 48ull, &p->boneBuf) != GHOST_OK) { delete p; return GHOST_FAIL; }
    {
        D3D12_RANGE none0 = { 0, 0 };
        if (FAILED(p->boneBuf->Map(0, &none0, &p->boneMapped))) p->boneMapped = nullptr;
    }
    if (CreateUploadBuffer(device, (unsigned long long)GHOST_MAX_SKIN_INSTANCES * sizeof(GhostSkinInstance), &p->skinInstBuf) == GHOST_OK)
    {
        D3D12_RANGE none1 = { 0, 0 };
        if (FAILED(p->skinInstBuf->Map(0, &none1, &p->skinInstMapped))) p->skinInstMapped = nullptr;
    }



     // ---- Constant Buffer ----
    const unsigned long long cbSizeTotal = GHOST_OBJECT_CB_STRIDE * GHOST_MAX_OBJECTS;

    if (CreateUploadBuffer(device, cbSizeTotal, &p->constantBuffer) != GHOST_OK)
    {
        delete p; return GHOST_FAIL;
    }

    D3D12_RANGE rr = { 0, 0 };
    p->constantBuffer->Map(0, &rr, &p->cbvMappedData);

    if (CreateUploadBuffer(device, GHOST_SCENE_CB_SIZE, &p->sceneBuffer) != GHOST_OK)
    {
        delete p; return GHOST_FAIL;
    }
    p->sceneBuffer->Map(0, &rr, &p->sceneMappedData);
    memset(p->sceneMappedData, 0, (size_t)GHOST_SCENE_CB_SIZE);

    if (CreateUploadBuffer(device, GHOST_OBJECT_CB_STRIDE, &p->blitCB) != GHOST_OK)
    {
        delete p; return GHOST_FAIL;
    }
    p->blitCB->Map(0, &rr, &p->blitCBMapped);

    // ---- CBV Heap ----
    D3D12_DESCRIPTOR_HEAP_DESC hd = {};
    hd.NumDescriptors = GHOST_DATA_SRV_BASE + GHOST_MAX_TEXTURES + 1;
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&p->cbvHeap));
    p->srvIncrement = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    {   // fill the linear-view region with null descriptors, so unused array slots are always valid
        D3D12_SHADER_RESOURCE_VIEW_DESC nd = {};
        nd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        nd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        nd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        nd.Texture2D.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE nh = p->cbvHeap->GetCPUDescriptorHandleForHeapStart();
        nh.ptr += (SIZE_T)GHOST_DATA_SRV_BASE * p->srvIncrement;
        for (unsigned int i = 0; i < GHOST_MAX_TEXTURES; i++) { device->CreateShaderResourceView(nullptr, &nd, nh); nh.ptr += p->srvIncrement; }
    }
    {   // bone matrices: structured buffer SRV, 16-byte elements (3 per bone)
        D3D12_SHADER_RESOURCE_VIEW_DESC bs = {};
        bs.Format = DXGI_FORMAT_UNKNOWN;
        bs.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
        bs.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        bs.Buffer.FirstElement = 0;
        bs.Buffer.NumElements = GHOST_MAX_BONE_MATS * 3;
        bs.Buffer.StructureByteStride = 16;
        D3D12_CPU_DESCRIPTOR_HANDLE bh = p->cbvHeap->GetCPUDescriptorHandleForHeapStart();
        bh.ptr += (SIZE_T)GHOST_BONE_SRV_INDEX * p->srvIncrement;
        device->CreateShaderResourceView(p->boneBuf.Get(), &bs, bh);
    }
    {   // probe slots: null cube descriptors, so the shadow/probe table is always fully valid
        D3D12_SHADER_RESOURCE_VIEW_DESC cd = {};
        cd.Format = GHOST_DATA_FORMAT;
        cd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
        cd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        cd.TextureCube.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE ch = p->cbvHeap->GetCPUDescriptorHandleForHeapStart();
        ch.ptr += (SIZE_T)GHOST_PROBE_SRV_BASE * p->srvIncrement;
        for (unsigned int i = 0; i < GHOST_MAX_PROBES; i++) { device->CreateShaderResourceView(nullptr, &cd, ch); ch.ptr += p->srvIncrement; }
    }
    {   // the two fog slots: null 2D descriptors until the fog pass writes them
        D3D12_SHADER_RESOURCE_VIEW_DESC nd = {};
        nd.Format = GHOST_DATA_FORMAT;
        nd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        nd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        nd.Texture2D.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE fh = p->cbvHeap->GetCPUDescriptorHandleForHeapStart();
        fh.ptr += (SIZE_T)GHOST_FOG_SRV_BASE * p->srvIncrement;
        for (int i = 0; i < 2; i++) { device->CreateShaderResourceView(nullptr, &nd, fh); fh.ptr += p->srvIncrement; }
    }
    {   // the two SSR history slots: null descriptors until a viewport binds its history
        D3D12_SHADER_RESOURCE_VIEW_DESC nd = {};
        nd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        nd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        nd.Texture2D.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE sh = p->cbvHeap->GetCPUDescriptorHandleForHeapStart();
        sh.ptr += (SIZE_T)GHOST_SSR_SRV_BASE * p->srvIncrement;
        nd.Format = GHOST_DATA_FORMAT;
        device->CreateShaderResourceView(nullptr, &nd, sh);
        sh.ptr += p->srvIncrement;
        nd.Format = DXGI_FORMAT_R32_FLOAT;
        device->CreateShaderResourceView(nullptr, &nd, sh);
    }

    // ---- DSV Heap + Depth Buffer ----
    D3D12_DESCRIPTOR_HEAP_DESC dsvHeapDesc = {};
    dsvHeapDesc.NumDescriptors = GHOST_MAX_SURFACES;
    dsvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
    dsvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    device->CreateDescriptorHeap(&dsvHeapDesc, IID_PPV_ARGS(&p->dsvHeap));
    p->dsvIncrement = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
    // RTV Descriptor
    D3D12_DESCRIPTOR_HEAP_DESC offRtvDesc = {};
    offRtvDesc.NumDescriptors = GHOST_MAX_SURFACES;
    offRtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    offRtvDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    device->CreateDescriptorHeap(&offRtvDesc, IID_PPV_ARGS(&p->offRtvHeap));
    p->rtvIncrement = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    CreateDepthBuffer(device, desc->width, desc->height, p, 0);

       // ---- Shadow maps: one array texture, a DSV per slice, one SRV over the whole array ----
    {
        D3D12_DESCRIPTOR_HEAP_DESC sdh = {};
        sdh.NumDescriptors = GHOST_SHADOW_SLICES;
        sdh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
        if (FAILED(device->CreateDescriptorHeap(&sdh, IID_PPV_ARGS(&p->shadowDsvHeap))))
        {
            delete p; return GHOST_FAIL;
        }
        p->shadowDsvInc = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);

        p->shadowSize = GHOST_SHADOW_SIZE;
        if (CreateShadowMap(device, p, p->shadowSize) != GHOST_OK)
        {
            delete p; return GHOST_FAIL;
        }
        //GHOST_MAX_SHADOW_CASTERS,
        if (CreateUploadBuffer(device, GHOST_OBJECT_CB_STRIDE * GHOST_SHADOW_CB_SLOTS, &p->shadowCB) != GHOST_OK)
        {
            delete p; return GHOST_FAIL;
        }
        D3D12_RANGE srr = { 0, 0 };
        p->shadowCB->Map(0, &srr, &p->shadowCBMapped);
    }
    *outPipeline = p;
    return GHOST_OK;
}

void GhostUpdateSceneCB(GhostPipeline* p, const GhostSceneCB* cb)
{
    memcpy(p->sceneMappedData, cb, sizeof(GhostSceneCB));
}

int GhostCreateTexture(IGhostRHI* rhi, GhostPipeline* p,
    const unsigned char* rgba, unsigned int width, unsigned int height, int replaceIndex)
{
    if (!rgba || width == 0 || height == 0) return -1;
    if (replaceIndex < 0 && p->textureCount >= GHOST_MAX_TEXTURES) return -1;
    if (replaceIndex >= (int)p->textureCount) return -1;

    ID3D12Device* device = rhi->GetDevice();

    std::vector<MipLevel> mips;
    BuildMipChain(rgba, width, height, mips);
    const UINT mipCount = (UINT)mips.size();

    D3D12_HEAP_PROPERTIES hp = {};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;

    D3D12_RESOURCE_DESC td = {};
    td.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    td.Width = width;
    td.Height = height;
    td.DepthOrArraySize = 1;
    td.MipLevels = (UINT16)mipCount;
    td.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;       // sRGB view for color, linear view for data maps
    td.SampleDesc.Count = 1;
    td.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

    ComPtr<ID3D12Resource> tex;
    if (FAILED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &td,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&tex)))) return -1;

    std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> fp(mipCount);
    std::vector<UINT>   numRows(mipCount);
    std::vector<UINT64> rowBytes(mipCount);
    UINT64 total = 0;
    device->GetCopyableFootprints(&td, 0, mipCount, 0, fp.data(), numRows.data(), rowBytes.data(), &total);

    ComPtr<ID3D12Resource> upload;
    if (CreateUploadBuffer(device, total, &upload) != GHOST_OK) return -1;

    unsigned char* dst = nullptr;
    D3D12_RANGE rr = { 0, 0 };
    upload->Map(0, &rr, (void**)&dst);
    for (UINT i = 0; i < mipCount; i++)
        for (UINT row = 0; row < numRows[i]; row++)
            memcpy(dst + fp[i].Offset + (UINT64)row * fp[i].Footprint.RowPitch,
                mips[i].px.data() + (size_t)row * mips[i].w * 4,
                (size_t)mips[i].w * 4);
    upload->Unmap(0, nullptr);

    ID3D12Resource* texPtr = tex.Get();
    ID3D12Resource* upPtr = upload.Get();
    GhostResult r = rhi->ExecuteOneShot([&](ID3D12GraphicsCommandList* cmd)
        {
            for (UINT i = 0; i < mipCount; i++)
            {
                D3D12_TEXTURE_COPY_LOCATION dl = {};
                dl.pResource = texPtr;
                dl.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                dl.SubresourceIndex = i;

                D3D12_TEXTURE_COPY_LOCATION sl = {};
                sl.pResource = upPtr;
                sl.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                sl.PlacedFootprint = fp[i];

                cmd->CopyTextureRegion(&dl, 0, 0, 0, &sl, nullptr);
            }

            D3D12_RESOURCE_BARRIER b = {};
            b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b.Transition.pResource = texPtr;
            b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
            b.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            cmd->ResourceBarrier(1, &b);
        });
    if (r != GHOST_OK) return -1;            // GPU is idle again here, so the upload buffer can go

    const unsigned int idx = (replaceIndex >= 0) ? (unsigned int)replaceIndex : p->textureCount++;
    p->textures[idx] = tex;       // when replacing, the old resource is released here; the GPU is idle

    D3D12_SHADER_RESOURCE_VIEW_DESC sd = {};
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sd.Texture2D.MipLevels = mipCount;

    D3D12_CPU_DESCRIPTOR_HANDLE h = p->cbvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += (SIZE_T)idx * p->srvIncrement;
    device->CreateShaderResourceView(tex.Get(), &sd, h);

    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;          // linear view for normal / roughness / AO / ... maps
    D3D12_CPU_DESCRIPTOR_HANDLE hl = p->cbvHeap->GetCPUDescriptorHandleForHeapStart();
    hl.ptr += (SIZE_T)(GHOST_DATA_SRV_BASE + idx) * p->srvIncrement;
    device->CreateShaderResourceView(tex.Get(), &sd, hl);

    return (int)idx;
}


void GhostUpdateObjectCB(GhostPipeline* p, unsigned int slot, const GhostObjectCB* cb)
{
    if (slot >= GHOST_MAX_OBJECTS) return;
    memcpy((char*)p->cbvMappedData + slot * GHOST_OBJECT_CB_STRIDE, cb, sizeof(GhostObjectCB));
}

GhostResult GhostUploadMeshes(IGhostRHI* rhi, GhostPipeline* p)
{
    ID3D12Device* d = rhi->GetDevice();
    if (UploadMesh(d, p->meshes[GHOST_MESH_CUBE],
        CubeVertices, sizeof(CubeVertices), CubeIndices, sizeof(CubeIndices)) != GHOST_OK) return GHOST_FAIL;
    if (UploadMesh(d, p->meshes[GHOST_MESH_TRIANGLE],
        TriangleVertices, sizeof(TriangleVertices), TriangleIndices, sizeof(TriangleIndices)) != GHOST_OK) return GHOST_FAIL;
    if (UploadMesh(d, p->meshes[GHOST_MESH_SHIP],
        ShipVertices, sizeof(ShipVertices), ShipIndices, sizeof(ShipIndices)) != GHOST_OK) return GHOST_FAIL;
    if (UploadMesh(d, p->meshes[GHOST_MESH_SQUARE],
        CubeVertices, sizeof(CubeVertices), CubeIndices, sizeof(CubeIndices)) != GHOST_OK) return GHOST_FAIL;
    if (UploadMesh(d, p->meshes[GHOST_MESH_QUAD],
        QuadVertices, sizeof(QuadVertices), QuadIndices, sizeof(QuadIndices)) != GHOST_OK) return GHOST_FAIL;
    // New primitives — built lazily then uploaded
    {
        GhostMeshCPU c; GhostGetMeshCPU(nullptr, GHOST_MESH_CYLINDER, &c);
        if (UploadMesh(d, p->meshes[GHOST_MESH_CYLINDER], c.verts,
            c.vertexCount * sizeof(GhostVertex), c.idx16, c.indexCount * sizeof(unsigned short)) != GHOST_OK) return GHOST_FAIL;
    }
    {
        GhostMeshCPU c; GhostGetMeshCPU(nullptr, GHOST_MESH_CONE, &c);
        if (UploadMesh(d, p->meshes[GHOST_MESH_CONE], c.verts,
            c.vertexCount * sizeof(GhostVertex), c.idx16, c.indexCount * sizeof(unsigned short)) != GHOST_OK) return GHOST_FAIL;
    }
    {
        GhostMeshCPU c; GhostGetMeshCPU(nullptr, GHOST_MESH_CAPSULE, &c);
        if (UploadMesh(d, p->meshes[GHOST_MESH_CAPSULE], c.verts,
            c.vertexCount * sizeof(GhostVertex), c.idx16, c.indexCount * sizeof(unsigned short)) != GHOST_OK) return GHOST_FAIL;
    }
    {
        GhostMeshCPU c; GhostGetMeshCPU(nullptr, GHOST_MESH_PLANE, &c);
        if (UploadMesh(d, p->meshes[GHOST_MESH_PLANE], c.verts,
            c.vertexCount * sizeof(GhostVertex), c.idx16, c.indexCount * sizeof(unsigned short)) != GHOST_OK) return GHOST_FAIL;
    }
    {
        GhostMeshCPU c; GhostGetMeshCPU(nullptr, GHOST_MESH_UVSPHERE, &c);
        if (UploadMesh(d, p->meshes[GHOST_MESH_UVSPHERE], c.verts,
            c.vertexCount * sizeof(GhostVertex), c.idx16, c.indexCount * sizeof(unsigned short)) != GHOST_OK) return GHOST_FAIL;
    }
    {
        GhostMeshCPU c; GhostGetMeshCPU(nullptr, GHOST_MESH_ICOSPHERE, &c);
        if (UploadMesh(d, p->meshes[GHOST_MESH_ICOSPHERE], c.verts,
            c.vertexCount * sizeof(GhostVertex), c.idx16, c.indexCount * sizeof(unsigned short)) != GHOST_OK) return GHOST_FAIL;
    }
    {
        GhostMeshCPU c; GhostGetMeshCPU(nullptr, GHOST_MESH_TORUS, &c);
        if (UploadMesh(d, p->meshes[GHOST_MESH_TORUS], c.verts,
            c.vertexCount * sizeof(GhostVertex), c.idx16, c.indexCount * sizeof(unsigned short)) != GHOST_OK) return GHOST_FAIL;
    }
    if (UploadMesh(d, p->meshes[GHOST_MESH_PYRAMID], PyramidVertices, sizeof(PyramidVertices),
        PyramidIndices, sizeof(PyramidIndices)) != GHOST_OK) return GHOST_FAIL;
    if (UploadMesh(d, p->meshes[GHOST_MESH_WEDGE], WedgeVertices, sizeof(WedgeVertices),
        WedgeIndices, sizeof(WedgeIndices)) != GHOST_OK) return GHOST_FAIL;
    {
        GhostMeshCPU c; GhostGetMeshCPU(nullptr, GHOST_MESH_DISC, &c);
        if (UploadMesh(d, p->meshes[GHOST_MESH_DISC], c.verts,
            c.vertexCount * sizeof(GhostVertex), c.idx16, c.indexCount * sizeof(unsigned short)) != GHOST_OK) return GHOST_FAIL;
    }
    return GHOST_OK;
}
void GhostDrawIcon(IGhostRHI* rhi, GhostPipeline* p, unsigned int slot)
{
    if (slot >= GHOST_MAX_OBJECTS) return;
    auto* cmd = rhi->GetCmdList();

    ID3D12DescriptorHeap* heaps[] = { p->cbvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetPipelineState(p->iconPso.Get());
    cmd->SetGraphicsRootSignature(p->rootSignature.Get());
    BindShadowTable(cmd, p);
    cmd->SetGraphicsRootConstantBufferView(
        0, p->constantBuffer->GetGPUVirtualAddress() + slot * GHOST_OBJECT_CB_STRIDE);
    cmd->SetGraphicsRootConstantBufferView(1, p->sceneBuffer->GetGPUVirtualAddress());
    cmd->SetGraphicsRootDescriptorTable(2, p->cbvHeap->GetGPUDescriptorHandleForHeapStart());
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = p->rtvOverrideActive ? p->rtvOverride : rhi->GetRTV();
    D3D12_CPU_DESCRIPTOR_HANDLE dsv = GhostGetDSV(p, rhi->GetCurrentSurface());
    cmd->OMSetRenderTargets(1, &rtv, FALSE, &dsv);

    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd->DrawInstanced(6, 1, 0, 0);       // one quad, corners generated from SV_VertexID
}

void GhostDrawMesh(IGhostRHI* rhi, GhostPipeline* p, int meshId, unsigned int slot,
    unsigned int textureIndex, unsigned int firstIndex, unsigned int indexCount, bool translucent, bool additive)
{
       
    if (meshId < 0 || meshId >= (int)(GHOST_MAX_MESHES + GHOST_MAX_SKINS + GHOST_MAX_TILEMAPS) || slot >= GHOST_MAX_OBJECTS) return;
    const GhostMesh& m = p->meshes[meshId];
    if (!m.vb) return;

    auto* cmd = rhi->GetCmdList();
    ID3D12DescriptorHeap* heaps[] = { p->cbvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);

    ID3D12PipelineState* pso = p->pso.Get();
    if (additive && p->addPso)                 pso = p->addPso.Get();     // Tile Map layers 1..n: ONE/ONE blend, LESS_EQUAL, no depth write
    else if (translucent && p->blendPso)       pso = p->blendPso.Get();
    cmd->SetPipelineState(pso);

    cmd->SetGraphicsRootSignature(p->rootSignature.Get());
    BindShadowTable(cmd, p);

    cmd->SetGraphicsRootConstantBufferView(
        0, p->constantBuffer->GetGPUVirtualAddress() + slot * GHOST_OBJECT_CB_STRIDE);
    cmd->SetGraphicsRootConstantBufferView(1, p->sceneBuffer->GetGPUVirtualAddress());
    if (textureIndex >= p->textureCount) textureIndex = 0;
    D3D12_GPU_DESCRIPTOR_HANDLE srv = p->cbvHeap->GetGPUDescriptorHandleForHeapStart();
    srv.ptr += (UINT64)textureIndex * p->srvIncrement;
    cmd->SetGraphicsRootDescriptorTable(2, srv);
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = p->rtvOverrideActive ? p->rtvOverride : rhi->GetRTV();
    D3D12_CPU_DESCRIPTOR_HANDLE dsv = GhostGetDSV(p, rhi->GetCurrentSurface());
    cmd->OMSetRenderTargets(1, &rtv, FALSE, &dsv);

    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd->IASetVertexBuffers(0, 1, &m.vbView);
    cmd->IASetIndexBuffer(&m.ibView);
 
    {
        const unsigned int ic = indexCount ? indexCount : m.indexCount; GhostDrawStats& st = GhostDrawStats_Cur();
        st.draws++; st.tris += ic / 3; st.catDraws[st.cat & 7]++; st.catTris[st.cat & 7] += ic / 3;
    }

    cmd->DrawIndexedInstanced(indexCount ? indexCount : m.indexCount, 1, firstIndex, 0, 0);
}


// ============================================================
//  Resize + Destroy
// ============================================================

GhostResult GhostResizeDepthBuffer(IGhostRHI* rhi, GhostPipeline* pipeline, int surfaceId,
    unsigned int width, unsigned int height)
{
    return CreateDepthBuffer(rhi->GetDevice(), width, height, pipeline, surfaceId);
}

D3D12_CPU_DESCRIPTOR_HANDLE GhostGetDSV(GhostPipeline* p, int surfaceId)
{
    if (p->dsvOverrideActive) return p->dsvOverride;          // MSAA depth while an MSAA frame is being drawn
    D3D12_CPU_DESCRIPTOR_HANDLE h = p->dsvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += (SIZE_T)surfaceId * p->dsvIncrement;
    return h;
}

void GhostReleaseDepth(GhostPipeline* p, int surfaceId)
{
    if (surfaceId >= 0 && surfaceId < GHOST_MAX_SURFACES)
    {
        p->depthBuffers[surfaceId].Reset();
        p->depthW[surfaceId] = p->depthH[surfaceId] = 0;
    }
}

void GhostPipelineDestroy(GhostPipeline* pipeline)
{
    if (!pipeline) return;
    if (pipeline->cbvMappedData)
        pipeline->constantBuffer->Unmap(0, nullptr);
    if (pipeline->sceneMappedData)
        pipeline->sceneBuffer->Unmap(0, nullptr);
    if (pipeline->uiMapped)
        pipeline->uiVB->Unmap(0, nullptr);
    if (pipeline->shadowCBMapped)
        pipeline->shadowCB->Unmap(0, nullptr);
    if (pipeline->ovMapped)
        pipeline->ovVB->Unmap(0, nullptr);
    if (pipeline->blitCBMapped)
        pipeline->blitCB->Unmap(0, nullptr);
    for (unsigned int i = 0; i < GHOST_MAX_SKINS; i++) GhostReleaseSkinMesh(pipeline, (int)i);
    delete pipeline;
}

// ============================================================
//  Render resolution: offscreen targets + blit
//  (every frame ends with a GPU flush, so resources can be replaced between frames)
// ============================================================
GhostResult GhostEnsureDepth(IGhostRHI* rhi, GhostPipeline* p, int id, unsigned int w, unsigned int h)
{
    if (id < 0 || id >= GHOST_MAX_SURFACES || w == 0 || h == 0) return GHOST_FAIL;
    if (p->depthBuffers[id] && p->depthW[id] == w && p->depthH[id] == h) return GHOST_OK;
    return CreateDepthBuffer(rhi->GetDevice(), w, h, p, id);
}

GhostResult GhostEnsureOffscreen(IGhostRHI* rhi, GhostPipeline* p, int id, unsigned int w, unsigned int h)
{
    if (id < 0 || id >= GHOST_MAX_SURFACES || w == 0 || h == 0) return GHOST_FAIL;
    if (p->offTargets[id] && p->offW[id] == w && p->offH[id] == h) return GHOST_OK;

    ID3D12Device* device = rhi->GetDevice();
    p->offTargets[id].Reset();
    p->offW[id] = p->offH[id] = 0;

    D3D12_HEAP_PROPERTIES hp = {};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;

    D3D12_RESOURCE_DESC rd = {};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = w;
    rd.Height = h;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = GhostFmt().display;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

    if (FAILED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&p->offTargets[id]))))
        return GHOST_FAIL;

    D3D12_CPU_DESCRIPTOR_HANDLE rtv = GhostGetOffscreenRTV(p, id);
    device->CreateRenderTargetView(p->offTargets[id].Get(), nullptr, rtv);

    D3D12_SHADER_RESOURCE_VIEW_DESC sd = {};
    sd.Format = rd.Format;
    sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sd.Texture2D.MipLevels = 1;
    D3D12_CPU_DESCRIPTOR_HANDLE srv = p->cbvHeap->GetCPUDescriptorHandleForHeapStart();
    srv.ptr += (SIZE_T)(GHOST_MAX_TEXTURES + id) * p->srvIncrement;
    device->CreateShaderResourceView(p->offTargets[id].Get(), &sd, srv);

    p->offW[id] = w;
    p->offH[id] = h;
    return GHOST_OK;
}

void GhostReleaseOffscreen(GhostPipeline* p, int id)
{
    if (id < 0 || id >= GHOST_MAX_SURFACES) return;
    p->offTargets[id].Reset();
    p->offW[id] = p->offH[id] = 0;
}

D3D12_CPU_DESCRIPTOR_HANDLE GhostGetOffscreenRTV(GhostPipeline* p, int id)
{
    D3D12_CPU_DESCRIPTOR_HANDLE h = p->offRtvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += (SIZE_T)id * p->rtvIncrement;
    return h;
}

void GhostBeginOffscreen(IGhostRHI* rhi, GhostPipeline* p, int id,
    const GhostColor* clear, unsigned int w, unsigned int h)
{
    auto* cmd = rhi->GetCmdList();

    D3D12_RESOURCE_BARRIER b = {};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = p->offTargets[id].Get();
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    cmd->ResourceBarrier(1, &b);

    D3D12_CPU_DESCRIPTOR_HANDLE rtv = GhostGetOffscreenRTV(p, id);
    D3D12_CPU_DESCRIPTOR_HANDLE dsv = GhostGetDSV(p, id);
    float c[4] = { clear->r, clear->g, clear->b, clear->a };
    cmd->ClearRenderTargetView(rtv, c, 0, nullptr);
    cmd->OMSetRenderTargets(1, &rtv, FALSE, &dsv);

    D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f };
    D3D12_RECT sc = { 0, 0, (LONG)w, (LONG)h };
    cmd->RSSetViewports(1, &vp);
    cmd->RSSetScissorRects(1, &sc);

    p->rtvOverride = rtv;
    p->rtvOverrideActive = true;
}

void GhostEndOffscreen(IGhostRHI* rhi, GhostPipeline* p, int id)
{
    auto* cmd = rhi->GetCmdList();

    D3D12_RESOURCE_BARRIER b = {};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = p->offTargets[id].Get();
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    cmd->ResourceBarrier(1, &b);

    p->rtvOverrideActive = false;
}

void GhostDrawBlit(IGhostRHI* rhi, GhostPipeline* p, int id, float x, float y, float w, float h, int pointFilter)
{
    auto* cmd = rhi->GetCmdList();

    D3D12_GPU_VIRTUAL_ADDRESS cbAddr = p->constantBuffer->GetGPUVirtualAddress();
    if (p->blitCBMapped)
    {
        GhostObjectCB cb = {};
        cb.model = GhostMat4::Identity();
        cb.view = GhostMat4::Identity();
        cb.proj = GhostMat4::Identity();
        cb.color[0] = cb.color[1] = cb.color[2] = cb.color[3] = 1.0f;
        cb.mapParams[2] = 1.0f;                         // clamp
        cb.mapParams[3] = pointFilter ? 1.0f : 0.0f;    // 0 linear, 1 point
        memcpy(p->blitCBMapped, &cb, sizeof cb);
        cbAddr = p->blitCB->GetGPUVirtualAddress();
    }

    ID3D12DescriptorHeap* heaps[] = { p->cbvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetPipelineState(p->blitPso.Get());
    cmd->SetGraphicsRootSignature(p->rootSignature.Get());
    BindShadowTable(cmd, p);
    cmd->SetGraphicsRootConstantBufferView(0, cbAddr);
    cmd->SetGraphicsRootConstantBufferView(1, p->sceneBuffer->GetGPUVirtualAddress());

    D3D12_GPU_DESCRIPTOR_HANDLE srv = p->cbvHeap->GetGPUDescriptorHandleForHeapStart();
    srv.ptr += (UINT64)(GHOST_MAX_TEXTURES + id) * p->srvIncrement;
    cmd->SetGraphicsRootDescriptorTable(2, srv);

    D3D12_CPU_DESCRIPTOR_HANDLE rtv = rhi->GetRTV();
    cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);

    D3D12_VIEWPORT vp = { x, y, w, h, 0.0f, 1.0f };
    D3D12_RECT sc = { (LONG)x, (LONG)y, (LONG)(x + w), (LONG)(y + h) };
    cmd->RSSetViewports(1, &vp);
    cmd->RSSetScissorRects(1, &sc);

    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd->DrawInstanced(6, 1, 0, 0);
}

void GhostDrawUI(IGhostRHI* rhi, GhostPipeline* p, const std::vector<GhostUIQuad>& quads,
    unsigned int w, unsigned int h, float scale)
{
    if (quads.empty() || !p->uiPso || !p->uiMapped || w == 0 || h == 0) return;
    const size_t n = quads.size() < GHOST_UI_MAX_QUADS ? quads.size() : GHOST_UI_MAX_QUADS;

    struct Run { int tex; UINT first, count; };
    std::vector<Run> runs;

    UIVertex* v = (UIVertex*)p->uiMapped;
    const float sx = 2.0f * scale / (float)w, sy = 2.0f * scale / (float)h;

    for (size_t i = 0; i < n; i++)
    {
        const GhostUIQuad& q = quads[i];
        const float x0 = q.x * sx - 1.0f, x1 = (q.x + q.w) * sx - 1.0f;
        const float y0 = 1.0f - q.y * sy, y1 = 1.0f - (q.y + q.h) * sy;

        const UIVertex tl = { x0, y0, q.u0, q.v0, q.color[0], q.color[1], q.color[2], q.color[3] };
        const UIVertex tr = { x1, y0, q.u1, q.v0, q.color[0], q.color[1], q.color[2], q.color[3] };
        const UIVertex br = { x1, y1, q.u1, q.v1, q.color[0], q.color[1], q.color[2], q.color[3] };
        const UIVertex bl = { x0, y1, q.u0, q.v1, q.color[0], q.color[1], q.color[2], q.color[3] };

        UIVertex* o = v + i * 6;
        o[0] = tl; o[1] = tr; o[2] = br;
        o[3] = tl; o[4] = br; o[5] = bl;

        if (!runs.empty() && runs.back().tex == q.textureId) runs.back().count += 6;
        else runs.push_back({ q.textureId, (UINT)(i * 6), 6 });
    }

    auto* cmd = rhi->GetCmdList();
    ID3D12DescriptorHeap* heaps[] = { p->cbvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetPipelineState(p->uiPso.Get());
    cmd->SetGraphicsRootSignature(p->rootSignature.Get());
    BindShadowTable(cmd, p);
    cmd->SetGraphicsRootConstantBufferView(0, p->constantBuffer->GetGPUVirtualAddress());
    cmd->SetGraphicsRootConstantBufferView(1, p->sceneBuffer->GetGPUVirtualAddress());

    D3D12_CPU_DESCRIPTOR_HANDLE rtv = p->rtvOverrideActive ? p->rtvOverride : rhi->GetRTV();
    D3D12_CPU_DESCRIPTOR_HANDLE dsv = GhostGetDSV(p, rhi->GetCurrentSurface());
    cmd->OMSetRenderTargets(1, &rtv, FALSE, &dsv);

    D3D12_VERTEX_BUFFER_VIEW vbv = { p->uiVB->GetGPUVirtualAddress(), (UINT)(n * 6 * sizeof(UIVertex)), sizeof(UIVertex) };
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd->IASetVertexBuffers(0, 1, &vbv);

    for (const Run& r : runs)
    {
        unsigned int ti = (r.tex >= 0 && (unsigned int)r.tex < p->textureCount) ? (unsigned int)r.tex : 0;
        D3D12_GPU_DESCRIPTOR_HANDLE srv = p->cbvHeap->GetGPUDescriptorHandleForHeapStart();
        srv.ptr += (UINT64)ti * p->srvIncrement;
        cmd->SetGraphicsRootDescriptorTable(2, srv);
        cmd->DrawInstanced(r.count, 1, r.first, 0);
    }
}

void GhostDrawSky(IGhostRHI* rhi, GhostPipeline* p, unsigned int slot, unsigned int textureIndex)
{
    if (slot >= GHOST_MAX_OBJECTS || !p->skyPso) return;
    if (textureIndex >= p->textureCount) textureIndex = 0;
    auto* cmd = rhi->GetCmdList();

    ID3D12DescriptorHeap* heaps[] = { p->cbvHeap.Get() };

    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetPipelineState(p->skyPso.Get());
    cmd->SetGraphicsRootSignature(p->rootSignature.Get());
    BindShadowTable(cmd, p);

    cmd->SetGraphicsRootConstantBufferView(
        0, p->constantBuffer->GetGPUVirtualAddress() + slot * GHOST_OBJECT_CB_STRIDE);
    cmd->SetGraphicsRootConstantBufferView(1, p->sceneBuffer->GetGPUVirtualAddress());

    D3D12_GPU_DESCRIPTOR_HANDLE srv = p->cbvHeap->GetGPUDescriptorHandleForHeapStart();
    srv.ptr += (UINT64)textureIndex * p->srvIncrement;
    cmd->SetGraphicsRootDescriptorTable(2, srv);

    D3D12_CPU_DESCRIPTOR_HANDLE rtv = p->rtvOverrideActive ? p->rtvOverride : rhi->GetRTV();
    D3D12_CPU_DESCRIPTOR_HANDLE dsv = GhostGetDSV(p, rhi->GetCurrentSurface());
    cmd->OMSetRenderTargets(1, &rtv, FALSE, &dsv);

    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd->DrawInstanced(3, 1, 0, 0);
}

void GhostDrawFog(IGhostRHI* rhi, GhostPipeline* p, ID3D12Resource* sceneCopy, ID3D12Resource* depth,
    D3D12_CPU_DESCRIPTOR_HANDLE dstRTV, unsigned int w, unsigned int h)
{
    if (!rhi || !p || !p->fogPso || !sceneCopy || !depth || w == 0 || h == 0) return;
    ID3D12Device* device = rhi->GetDevice();
    auto* cmd = rhi->GetCmdList();

    // The two per-frame descriptors (the GPU is idle between viewport frames, so rewriting them is safe)
    D3D12_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sv.Texture2D.MipLevels = 1;
    D3D12_CPU_DESCRIPTOR_HANDLE hd = p->cbvHeap->GetCPUDescriptorHandleForHeapStart();
    hd.ptr += (SIZE_T)GHOST_FOG_SRV_BASE * p->srvIncrement;
    sv.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    device->CreateShaderResourceView(depth, &sv, hd);
    hd.ptr += p->srvIncrement;
    sv.Format = GHOST_DATA_FORMAT;
    device->CreateShaderResourceView(sceneCopy, &sv, hd);

    D3D12_RESOURCE_BARRIER b = {};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = depth;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_DEPTH_WRITE;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    cmd->ResourceBarrier(1, &b);

    cmd->OMSetRenderTargets(1, &dstRTV, FALSE, nullptr);
    D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f };
    D3D12_RECT sc = { 0, 0, (LONG)w, (LONG)h };
    cmd->RSSetViewports(1, &vp);
    cmd->RSSetScissorRects(1, &sc);

    ID3D12DescriptorHeap* heaps[] = { p->cbvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetPipelineState(p->fogPso.Get());
    cmd->SetGraphicsRootSignature(p->rootSignature.Get());
    BindShadowTable(cmd, p);                                    // shadow maps, probes, and the two fog slots
    cmd->SetGraphicsRootConstantBufferView(0, p->constantBuffer->GetGPUVirtualAddress());
    cmd->SetGraphicsRootConstantBufferView(1, p->sceneBuffer->GetGPUVirtualAddress());
    cmd->SetGraphicsRootDescriptorTable(2, p->cbvHeap->GetGPUDescriptorHandleForHeapStart());
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd->DrawInstanced(3, 1, 0, 0);

    b.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_DEPTH_WRITE;
    cmd->ResourceBarrier(1, &b);
}

// ============================================================
//  Shadow pass
// ============================================================
void GhostUpdateShadowCB(GhostPipeline* p, unsigned int slot, const GhostObjectCB* cb)
{
    if (slot >= GHOST_SHADOW_CB_SLOTS || !p->shadowCBMapped) return;
    memcpy((char*)p->shadowCBMapped + slot * GHOST_OBJECT_CB_STRIDE, cb, sizeof(GhostObjectCB));
}

void GhostShadowBegin(IGhostRHI* rhi, GhostPipeline* p)
{
    auto* cmd = rhi->GetCmdList();

    D3D12_RESOURCE_BARRIER b = {};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = p->shadowMap.Get();
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_DEPTH_WRITE;
    cmd->ResourceBarrier(1, &b);

    ID3D12DescriptorHeap* heaps[] = { p->cbvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetPipelineState(p->shadowPso.Get());
    cmd->SetGraphicsRootSignature(p->shadowRootSig.Get());
    if (p->boneBuf) cmd->SetGraphicsRootShaderResourceView(3, p->boneBuf->GetGPUVirtualAddress());
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

void GhostShadowSlice(IGhostRHI* rhi, GhostPipeline* p, int slice, const float* vp16, const float* posFar4, float mode)
{
    auto* cmd = rhi->GetCmdList();

    D3D12_CPU_DESCRIPTOR_HANDLE dsv = p->shadowDsvHeap->GetCPUDescriptorHandleForHeapStart();
    dsv.ptr += (SIZE_T)slice * p->shadowDsvInc;
    cmd->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
    cmd->OMSetRenderTargets(0, nullptr, FALSE, &dsv);

    D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)p->shadowSize, (float)p->shadowSize, 0.0f, 1.0f };
    D3D12_RECT sc = { 0, 0, (LONG)p->shadowSize, (LONG)p->shadowSize };
    cmd->RSSetViewports(1, &vp);
    cmd->RSSetScissorRects(1, &sc);

    float k[24] = {};
    memcpy(k, vp16, 16 * sizeof(float));
    memcpy(k + 16, posFar4, 4 * sizeof(float));
    k[20] = mode;
    cmd->SetGraphicsRoot32BitConstants(1, 24, k, 0);
    cmd->SetPipelineState(p->shadowPso.Get());      // an instanced draw of the previous slice may have changed it
}

void GhostShadowDraw(IGhostRHI* rhi, GhostPipeline* p, int meshId, unsigned int slot, unsigned int texIndex,
    unsigned int firstIndex, unsigned int indexCount)
{
    if (meshId < 0 || meshId >= (int)(GHOST_MAX_MESHES + GHOST_MAX_SKINS + GHOST_MAX_TILEMAPS) || slot >= GHOST_SHADOW_CB_SLOTS) return;
    const GhostMesh& m = p->meshes[meshId];
    if (!m.vb) return;

    auto* cmd = rhi->GetCmdList();

    cmd->SetGraphicsRootConstantBufferView(0, p->shadowCB->GetGPUVirtualAddress() + slot * GHOST_OBJECT_CB_STRIDE);

    if (texIndex >= p->textureCount) texIndex = 0;
    D3D12_GPU_DESCRIPTOR_HANDLE srv = p->cbvHeap->GetGPUDescriptorHandleForHeapStart();
    srv.ptr += (UINT64)texIndex * p->srvIncrement;
    cmd->SetGraphicsRootDescriptorTable(2, srv);

    cmd->IASetVertexBuffers(0, 1, &m.vbView);
    cmd->IASetIndexBuffer(&m.ibView);
 

    { const unsigned int ic = indexCount ? indexCount : m.indexCount; GhostDrawStats& st = GhostDrawStats_Cur(); st.shadowDraws++; st.shadowTris += ic / 3; }
  
    cmd->DrawIndexedInstanced(indexCount ? indexCount : m.indexCount, 1, firstIndex, 0, 0);
}
// Back to a readable texture, and restore the viewport the main pass expects
void GhostShadowEnd(IGhostRHI* rhi, GhostPipeline* p, unsigned int w, unsigned int h)
{
    auto* cmd = rhi->GetCmdList();

    D3D12_RESOURCE_BARRIER b = {};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = p->shadowMap.Get();
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_DEPTH_WRITE;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    cmd->ResourceBarrier(1, &b);

    D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f };
    D3D12_RECT sc = { 0, 0, (LONG)w, (LONG)h };
    cmd->RSSetViewports(1, &vp);
    cmd->RSSetScissorRects(1, &sc);
}


void GhostOverlayBegin(GhostPipeline* p) { p->ovCursor = 0; }

void GhostDrawOverlay(IGhostRHI* rhi, GhostPipeline* p, const std::vector<GhostOverlayVertex>& v, int mode, int textureId)
{
    if (v.empty() || !p->ovMapped || !p->overlayTopPso) return;
    size_t n = v.size() - v.size() % 3;
    if ((size_t)p->ovCursor + n > GHOST_OVERLAY_MAX_VERTS)
    {
        n = GHOST_OVERLAY_MAX_VERTS - p->ovCursor;
        n -= n % 3;
    }
    if (n == 0) return;

    GhostOverlayVertex* dst = (GhostOverlayVertex*)p->ovMapped + p->ovCursor;
    memcpy(dst, v.data(), n * sizeof(GhostOverlayVertex));

    auto* cmd = rhi->GetCmdList();
    ID3D12DescriptorHeap* heaps[] = { p->cbvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetPipelineState(mode == 0 ? p->overlayDepthPso.Get() : p->overlayTopPso.Get());
    cmd->SetGraphicsRootSignature(p->rootSignature.Get());
    BindShadowTable(cmd, p);
    cmd->SetGraphicsRootConstantBufferView(0, p->constantBuffer->GetGPUVirtualAddress());
    cmd->SetGraphicsRootConstantBufferView(1, p->sceneBuffer->GetGPUVirtualAddress());

    unsigned int ti = (textureId >= 0 && (unsigned int)textureId < p->textureCount) ? (unsigned int)textureId : 0;
    D3D12_GPU_DESCRIPTOR_HANDLE srv = p->cbvHeap->GetGPUDescriptorHandleForHeapStart();
    srv.ptr += (UINT64)ti * p->srvIncrement;
    cmd->SetGraphicsRootDescriptorTable(2, srv);

    D3D12_CPU_DESCRIPTOR_HANDLE rtv = p->rtvOverrideActive ? p->rtvOverride : rhi->GetRTV();
    D3D12_CPU_DESCRIPTOR_HANDLE dsv = GhostGetDSV(p, rhi->GetCurrentSurface());
    cmd->OMSetRenderTargets(1, &rtv, FALSE, &dsv);

    D3D12_VERTEX_BUFFER_VIEW vbv = { p->ovVB->GetGPUVirtualAddress() + (UINT64)p->ovCursor * sizeof(GhostOverlayVertex),
                                     (UINT)(n * sizeof(GhostOverlayVertex)), sizeof(GhostOverlayVertex) };
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd->IASetVertexBuffers(0, 1, &vbv);
    cmd->DrawInstanced((UINT)n, 1, 0, 0);
    p->ovCursor += (unsigned int)n;
}


GhostResult GhostRebuildScenePSOs(IGhostRHI* rhi, GhostPipeline* p, unsigned int sampleCount)
{
    if (!rhi || !p || !p->rootSignature) return GHOST_FAIL;
    if (sampleCount < 1) sampleCount = 1;
    ID3D12Device* device = rhi->GetDevice();

    const std::wstring vsPath = ShaderPath(L"GhostVS.hlsl");
    const std::wstring psPath = ShaderPath(L"GhostPS.hlsl");

    ComPtr<ID3DBlob> vs, ps, svs, sps;
    if (CompileShaderFromFile(vsPath.c_str(), "VSMain", "vs_5_1", &vs) != GHOST_OK ||
        CompileShaderFromFile(psPath.c_str(), "PSMain", "ps_5_1", &ps) != GHOST_OK ||
        CompileShaderFromFile(vsPath.c_str(), "SkyVS", "vs_5_1", &svs) != GHOST_OK ||
        CompileShaderFromFile(psPath.c_str(), "SkyPS", "ps_5_1", &sps) != GHOST_OK)
        return GHOST_FAIL;

    D3D12_INPUT_ELEMENT_DESC layout[] =
    {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0,  0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 28, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 40, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    };

    D3D12_GRAPHICS_PIPELINE_STATE_DESC base = {};
    base.pRootSignature = p->rootSignature.Get();
    base.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
    base.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
    base.InputLayout = { layout, 4 };
    base.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    base.RTVFormats[0] = GHOST_DATA_FORMAT;
    base.NumRenderTargets = 1;
    base.SampleDesc.Count = sampleCount;
    base.SampleDesc.Quality = 0;
    base.SampleMask = UINT_MAX;
    base.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    base.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    base.RasterizerState.FrontCounterClockwise = FALSE;
    base.RasterizerState.DepthClipEnable = TRUE;
    base.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    base.DepthStencilState.DepthEnable = TRUE;
    base.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    base.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
    base.DepthStencilState.StencilEnable = FALSE;
    base.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

    D3D12_GRAPHICS_PIPELINE_STATE_DESC skyD = base;           // full-screen triangle, alpha blended, no depth
    skyD.VS = { svs->GetBufferPointer(), svs->GetBufferSize() };
    skyD.PS = { sps->GetBufferPointer(), sps->GetBufferSize() };
    skyD.InputLayout = { nullptr, 0 };
    skyD.DepthStencilState.DepthEnable = FALSE;
    skyD.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    {
        D3D12_RENDER_TARGET_BLEND_DESC& b = skyD.BlendState.RenderTarget[0];
        b.BlendEnable = TRUE;
        b.SrcBlend = D3D12_BLEND_SRC_ALPHA;      b.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;      b.BlendOp = D3D12_BLEND_OP_ADD;
        b.SrcBlendAlpha = D3D12_BLEND_ONE;       b.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA; b.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        b.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC blendD = base;         // translucent: premultiplied, no depth write
    {
        D3D12_RENDER_TARGET_BLEND_DESC& tb = blendD.BlendState.RenderTarget[0];
        tb.BlendEnable = TRUE;
        tb.SrcBlend = D3D12_BLEND_ONE;       tb.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;       tb.BlendOp = D3D12_BLEND_OP_ADD;
        tb.SrcBlendAlpha = D3D12_BLEND_ONE;  tb.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;  tb.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        tb.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        blendD.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC addD = base;           // Tile Map layers / additive particles
    {
        D3D12_RENDER_TARGET_BLEND_DESC& ab = addD.BlendState.RenderTarget[0];
        ab.BlendEnable = TRUE;
        ab.SrcBlend = D3D12_BLEND_ONE;       ab.DestBlend = D3D12_BLEND_ONE;       ab.BlendOp = D3D12_BLEND_OP_ADD;
        ab.SrcBlendAlpha = D3D12_BLEND_ZERO; ab.DestBlendAlpha = D3D12_BLEND_ONE;  ab.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        ab.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN | D3D12_COLOR_WRITE_ENABLE_BLUE;
        addD.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        addD.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
    }

    ComPtr<ID3D12PipelineState> nMain, nSky, nBlend, nAdd;
    if (FAILED(device->CreateGraphicsPipelineState(&base, IID_PPV_ARGS(&nMain))) ||
        FAILED(device->CreateGraphicsPipelineState(&skyD, IID_PPV_ARGS(&nSky))) ||
        FAILED(device->CreateGraphicsPipelineState(&blendD, IID_PPV_ARGS(&nBlend))) ||
        FAILED(device->CreateGraphicsPipelineState(&addD, IID_PPV_ARGS(&nAdd))))
        return GHOST_FAIL;

    if (BuildFoliageScenePSO(device, p, ps.Get(), sampleCount) != GHOST_OK) p->foliagePso.Reset();
    if (BuildInstancedScenePSO(device, p, ps.Get(), sampleCount) != GHOST_OK) p->instPso.Reset();
    if (BuildSkinnedScenePSOs(device, p, ps.Get(), sampleCount) != GHOST_OK) { p->skinPso.Reset(); p->skinBlendPso.Reset(); }
    p->pso = nMain;                                            // the GPU is idle between frames, so the old ones can go
    p->skyPso = nSky;
    p->blendPso = nBlend;
    p->addPso = nAdd;
    p->sampleCount = sampleCount;
    return GHOST_OK;
}


// ============================================================
//  Foliage: instance buffers + instanced draws
// ============================================================
void GhostInstanceBuffer_Release(GhostInstanceBuffer& b)
{
    if (b.res && b.mapped) b.res->Unmap(0, nullptr);
    b.mapped = nullptr;
    b.res.Reset();
    b.capacity = 0;
    b.view = {};
}

// Upload heap, persistently mapped: edits just memcpy. The GPU is idle between frames, so replacing the buffer is safe.
GhostResult GhostInstanceBuffer_Update(IGhostRHI* rhi, GhostInstanceBuffer& b, const void* data, unsigned int count, unsigned int stride)
{
    if (!rhi || !data || count == 0 || stride == 0) return GHOST_FAIL;
    if (!b.res || b.capacity < count)
    {
        GhostInstanceBuffer_Release(b);
        const unsigned int cap = count + count / 2 + 16;               // headroom: painting grows a chunk a few instances at a time
        if (CreateUploadBuffer(rhi->GetDevice(), (unsigned long long)cap * stride, &b.res) != GHOST_OK) return GHOST_FAIL;
        D3D12_RANGE rr = { 0, 0 };
        if (FAILED(b.res->Map(0, &rr, &b.mapped)) || !b.mapped) { b.res.Reset(); return GHOST_FAIL; }
        b.capacity = cap;
    }
    memcpy(b.mapped, data, (size_t)count * stride);
    b.view = { b.res->GetGPUVirtualAddress(), count * stride, stride };
    return GHOST_OK;
}

void GhostDrawMeshInstanced(IGhostRHI* rhi, GhostPipeline* p, int meshId, unsigned int slot, unsigned int textureIndex,
    const GhostInstanceBuffer& inst, unsigned int instanceCount, unsigned int firstIndex, unsigned int indexCount)
{
    if (!p->foliagePso || !inst.res || instanceCount == 0 || meshId < 0 || meshId >= (int)GHOST_MAX_MESHES || slot >= GHOST_MAX_OBJECTS) return;
    const GhostMesh& m = p->meshes[meshId];
    if (!m.vb) return;

    auto* cmd = rhi->GetCmdList();
    ID3D12DescriptorHeap* heaps[] = { p->cbvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetPipelineState(p->foliagePso.Get());
    cmd->SetGraphicsRootSignature(p->rootSignature.Get());
    BindShadowTable(cmd, p);
    cmd->SetGraphicsRootConstantBufferView(0, p->constantBuffer->GetGPUVirtualAddress() + slot * GHOST_OBJECT_CB_STRIDE);
    cmd->SetGraphicsRootConstantBufferView(1, p->sceneBuffer->GetGPUVirtualAddress());
    if (textureIndex >= p->textureCount) textureIndex = 0;
    D3D12_GPU_DESCRIPTOR_HANDLE srv = p->cbvHeap->GetGPUDescriptorHandleForHeapStart();
    srv.ptr += (UINT64)textureIndex * p->srvIncrement;
    cmd->SetGraphicsRootDescriptorTable(2, srv);
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = p->rtvOverrideActive ? p->rtvOverride : rhi->GetRTV();
    D3D12_CPU_DESCRIPTOR_HANDLE dsv = GhostGetDSV(p, rhi->GetCurrentSurface());
    cmd->OMSetRenderTargets(1, &rtv, FALSE, &dsv);

    D3D12_VERTEX_BUFFER_VIEW vbs[2] = { m.vbView, inst.view };
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd->IASetVertexBuffers(0, 2, vbs);
    cmd->IASetIndexBuffer(&m.ibView);

    {
        const unsigned int ic = indexCount ? indexCount : m.indexCount; GhostDrawStats& st = GhostDrawStats_Cur();
        st.instDraws++; st.instTris += (ic / 3) * instanceCount; st.catDraws[st.cat & 7]++; st.catTris[st.cat & 7] += (ic / 3) * instanceCount;
    }

    cmd->DrawIndexedInstanced(indexCount ? indexCount : m.indexCount, instanceCount, firstIndex, 0, 0);
}

void GhostShadowDrawInstanced(IGhostRHI* rhi, GhostPipeline* p, int meshId, unsigned int slot, unsigned int texIndex,
    const GhostInstanceBuffer& inst, unsigned int instanceCount, unsigned int firstIndex, unsigned int indexCount)
{
    if (!p->foliageShadowPso || !inst.res || instanceCount == 0 || meshId < 0 || meshId >= (int)GHOST_MAX_MESHES || slot >= GHOST_SHADOW_CB_SLOTS) return;
    const GhostMesh& m = p->meshes[meshId];
    if (!m.vb) return;
    auto* cmd = rhi->GetCmdList();
    cmd->SetPipelineState(p->foliageShadowPso.Get());       // GhostShadowSlice puts the normal one back for the next slice
    cmd->SetGraphicsRootConstantBufferView(0, p->shadowCB->GetGPUVirtualAddress() + slot * GHOST_OBJECT_CB_STRIDE);
    if (texIndex >= p->textureCount) texIndex = 0;
    D3D12_GPU_DESCRIPTOR_HANDLE srv = p->cbvHeap->GetGPUDescriptorHandleForHeapStart();
    srv.ptr += (UINT64)texIndex * p->srvIncrement;
    cmd->SetGraphicsRootDescriptorTable(2, srv);
    D3D12_VERTEX_BUFFER_VIEW vbs[2] = { m.vbView, inst.view };
    cmd->IASetVertexBuffers(0, 2, vbs);
    cmd->IASetIndexBuffer(&m.ibView);
 
    { const unsigned int ic = indexCount ? indexCount : m.indexCount; GhostDrawStats& st = GhostDrawStats_Cur(); st.shadowDraws++; st.shadowTris += (ic / 3) * instanceCount; }
    cmd->DrawIndexedInstanced(indexCount ? indexCount : m.indexCount, instanceCount, firstIndex, 0, 0);
}

// ============================================================
//  Object instancing
// ============================================================
void GhostInstancing_Reset(GhostPipeline* p) { if (p) { p->instCursor = 0; p->skinInstCursor = 0; } }

static bool PushInstances(GhostPipeline* p, const GhostInstanceXform* xf, unsigned int n, D3D12_VERTEX_BUFFER_VIEW& v)
{
    if (!p->instMapped || n == 0 || n > GHOST_MAX_INSTANCES - p->instCursor) return false;
    memcpy((GhostInstanceXform*)p->instMapped + p->instCursor, xf, (size_t)n * sizeof(GhostInstanceXform));
    v.BufferLocation = p->instBuf->GetGPUVirtualAddress() + (UINT64)p->instCursor * sizeof(GhostInstanceXform);
    v.SizeInBytes = n * (UINT)sizeof(GhostInstanceXform);
    v.StrideInBytes = (UINT)sizeof(GhostInstanceXform);
    p->instCursor += n;
    return true;
}

void GhostDrawMeshBatch(IGhostRHI* rhi, GhostPipeline* p, int meshId, unsigned int slot, unsigned int textureIndex,
    const GhostInstanceXform* xf, unsigned int n, unsigned int firstIndex, unsigned int indexCount)
{
    if (!p->instPso || meshId < 0 || meshId >= (int)GHOST_MAX_MESHES || slot >= GHOST_MAX_OBJECTS) return;
    const GhostMesh& m = p->meshes[meshId];
    D3D12_VERTEX_BUFFER_VIEW iv = {};
    if (!m.vb || !PushInstances(p, xf, n, iv)) return;

    auto* cmd = rhi->GetCmdList();
    ID3D12DescriptorHeap* heaps[] = { p->cbvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetPipelineState(p->instPso.Get());
    cmd->SetGraphicsRootSignature(p->rootSignature.Get());
    BindShadowTable(cmd, p);
    cmd->SetGraphicsRootConstantBufferView(0, p->constantBuffer->GetGPUVirtualAddress() + slot * GHOST_OBJECT_CB_STRIDE);
    cmd->SetGraphicsRootConstantBufferView(1, p->sceneBuffer->GetGPUVirtualAddress());
    if (textureIndex >= p->textureCount) textureIndex = 0;
    D3D12_GPU_DESCRIPTOR_HANDLE srv = p->cbvHeap->GetGPUDescriptorHandleForHeapStart();
    srv.ptr += (UINT64)textureIndex * p->srvIncrement;
    cmd->SetGraphicsRootDescriptorTable(2, srv);
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = p->rtvOverrideActive ? p->rtvOverride : rhi->GetRTV();
    D3D12_CPU_DESCRIPTOR_HANDLE dsv = GhostGetDSV(p, rhi->GetCurrentSurface());
    cmd->OMSetRenderTargets(1, &rtv, FALSE, &dsv);

    D3D12_VERTEX_BUFFER_VIEW vbs[2] = { m.vbView, iv };
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd->IASetVertexBuffers(0, 2, vbs);
    cmd->IASetIndexBuffer(&m.ibView);

    const unsigned int ic = indexCount ? indexCount : m.indexCount;
    GhostDrawStats& st = GhostDrawStats_Cur();
    st.instDraws++; st.instTris += (ic / 3) * n; st.catDraws[st.cat & 7]++; st.catTris[st.cat & 7] += (ic / 3) * n;
    cmd->DrawIndexedInstanced(ic, n, firstIndex, 0, 0);
}

void GhostShadowDrawBatch(IGhostRHI* rhi, GhostPipeline* p, int meshId, unsigned int slot, unsigned int textureIndex,
    const GhostInstanceXform* xf, unsigned int n, unsigned int firstIndex, unsigned int indexCount)
{
    if (!p->instShadowPso || meshId < 0 || meshId >= (int)GHOST_MAX_MESHES || slot >= GHOST_SHADOW_CB_SLOTS) return;
    const GhostMesh& m = p->meshes[meshId];
    D3D12_VERTEX_BUFFER_VIEW iv = {};
    if (!m.vb || !PushInstances(p, xf, n, iv)) return;

    auto* cmd = rhi->GetCmdList();
    cmd->SetPipelineState(p->instShadowPso.Get());
    cmd->SetGraphicsRootConstantBufferView(0, p->shadowCB->GetGPUVirtualAddress() + slot * GHOST_OBJECT_CB_STRIDE);
    if (textureIndex >= p->textureCount) textureIndex = 0;
    D3D12_GPU_DESCRIPTOR_HANDLE srv = p->cbvHeap->GetGPUDescriptorHandleForHeapStart();
    srv.ptr += (UINT64)textureIndex * p->srvIncrement;
    cmd->SetGraphicsRootDescriptorTable(2, srv);
    D3D12_VERTEX_BUFFER_VIEW vbs[2] = { m.vbView, iv };
    cmd->IASetVertexBuffers(0, 2, vbs);
    cmd->IASetIndexBuffer(&m.ibView);

    const unsigned int ic = indexCount ? indexCount : m.indexCount;
    GhostDrawStats& st = GhostDrawStats_Cur();
    st.shadowDraws++; st.shadowTris += (ic / 3) * n;
    cmd->DrawIndexedInstanced(ic, n, firstIndex, 0, 0);
    cmd->SetPipelineState(p->shadowPso.Get());          // restore for the next single draw
}

// ============================================================
//  GPU skinning draws
// ============================================================
static bool PushSkinInstances(GhostPipeline* p, const GhostSkinInstance* xf, unsigned int n, D3D12_VERTEX_BUFFER_VIEW& v)
{
    if (!p->skinInstMapped || n == 0 || n > GHOST_MAX_SKIN_INSTANCES - p->skinInstCursor) return false;
    memcpy((GhostSkinInstance*)p->skinInstMapped + p->skinInstCursor, xf, (size_t)n * sizeof(GhostSkinInstance));
    v.BufferLocation = p->skinInstBuf->GetGPUVirtualAddress() + (UINT64)p->skinInstCursor * sizeof(GhostSkinInstance);
    v.SizeInBytes = n * (UINT)sizeof(GhostSkinInstance);
    v.StrideInBytes = (UINT)sizeof(GhostSkinInstance);
    p->skinInstCursor += n;
    return true;
}

void GhostDrawSkinnedBatch(IGhostRHI* rhi, GhostPipeline* p, int meshId, const GhostInstanceBuffer& stream,
    unsigned int slot, unsigned int textureIndex, const GhostSkinInstance* xf, unsigned int n,
    unsigned int firstIndex, unsigned int indexCount, bool translucent)
{
    ID3D12PipelineState* pso = (translucent && p->skinBlendPso) ? p->skinBlendPso.Get() : p->skinPso.Get();
    if (!pso || !stream.res || meshId < GHOST_MESH_COUNT || meshId >= (int)GHOST_MAX_MESHES || slot >= GHOST_MAX_OBJECTS) return;
    const GhostMesh& m = p->meshes[meshId];
    D3D12_VERTEX_BUFFER_VIEW iv = {};
    if (!m.vb || !PushSkinInstances(p, xf, n, iv)) return;

    auto* cmd = rhi->GetCmdList();
    ID3D12DescriptorHeap* heaps[] = { p->cbvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetPipelineState(pso);
    cmd->SetGraphicsRootSignature(p->rootSignature.Get());
    BindShadowTable(cmd, p);                                    // also binds the gTex table, which now holds the bone buffer
    cmd->SetGraphicsRootConstantBufferView(0, p->constantBuffer->GetGPUVirtualAddress() + slot * GHOST_OBJECT_CB_STRIDE);
    cmd->SetGraphicsRootConstantBufferView(1, p->sceneBuffer->GetGPUVirtualAddress());
    if (textureIndex >= p->textureCount) textureIndex = 0;
    D3D12_GPU_DESCRIPTOR_HANDLE srv = p->cbvHeap->GetGPUDescriptorHandleForHeapStart();
    srv.ptr += (UINT64)textureIndex * p->srvIncrement;
    cmd->SetGraphicsRootDescriptorTable(2, srv);
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = p->rtvOverrideActive ? p->rtvOverride : rhi->GetRTV();
    D3D12_CPU_DESCRIPTOR_HANDLE dsv = GhostGetDSV(p, rhi->GetCurrentSurface());
    cmd->OMSetRenderTargets(1, &rtv, FALSE, &dsv);

    D3D12_VERTEX_BUFFER_VIEW vbs[3] = { m.vbView, stream.view, iv };
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd->IASetVertexBuffers(0, 3, vbs);
    cmd->IASetIndexBuffer(&m.ibView);

    const unsigned int ic = indexCount ? indexCount : m.indexCount;
    GhostDrawStats& st = GhostDrawStats_Cur();
    st.instDraws++; st.instTris += (ic / 3) * n; st.catDraws[st.cat & 7]++; st.catTris[st.cat & 7] += (ic / 3) * n;
    cmd->DrawIndexedInstanced(ic, n, firstIndex, 0, 0);
}

void GhostShadowDrawSkinnedBatch(IGhostRHI* rhi, GhostPipeline* p, int meshId, const GhostInstanceBuffer& stream,
    unsigned int slot, unsigned int textureIndex, const GhostSkinInstance* xf, unsigned int n,
    unsigned int firstIndex, unsigned int indexCount)
{
    if (!p->skinShadowPso || !stream.res || meshId < GHOST_MESH_COUNT || meshId >= (int)GHOST_MAX_MESHES || slot >= GHOST_SHADOW_CB_SLOTS) return;
    const GhostMesh& m = p->meshes[meshId];
    D3D12_VERTEX_BUFFER_VIEW iv = {};
    if (!m.vb || !PushSkinInstances(p, xf, n, iv)) return;

    auto* cmd = rhi->GetCmdList();
    cmd->SetPipelineState(p->skinShadowPso.Get());
    cmd->SetGraphicsRootConstantBufferView(0, p->shadowCB->GetGPUVirtualAddress() + slot * GHOST_OBJECT_CB_STRIDE);
    if (textureIndex >= p->textureCount) textureIndex = 0;
    D3D12_GPU_DESCRIPTOR_HANDLE srv = p->cbvHeap->GetGPUDescriptorHandleForHeapStart();
    srv.ptr += (UINT64)textureIndex * p->srvIncrement;
    cmd->SetGraphicsRootDescriptorTable(2, srv);
    D3D12_VERTEX_BUFFER_VIEW vbs[3] = { m.vbView, stream.view, iv };
    cmd->IASetVertexBuffers(0, 3, vbs);
    cmd->IASetIndexBuffer(&m.ibView);

    const unsigned int ic = indexCount ? indexCount : m.indexCount;
    GhostDrawStats& st = GhostDrawStats_Cur();
    st.shadowDraws++; st.shadowTris += (ic / 3) * n;
    cmd->DrawIndexedInstanced(ic, n, firstIndex, 0, 0);
    cmd->SetPipelineState(p->shadowPso.Get());                  // restore for the next single draw
}