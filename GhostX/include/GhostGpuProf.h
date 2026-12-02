// GhostGpuProf.h - tiny GPU timestamp profiler. Header only.
#pragma once
#include "IGhostRHI.h"
#include <Windows.h>
#include <d3d12.h>
#include <wrl/client.h>
#include <string.h>
#include <map>
#include <vector>

enum GhostProfMark
{
    GP_BEGIN = 0,
    GP_PRESHADOW,   // 1  clears / setup
    GP_SHADOW,      // 2  shadows
    GP_SCENE,       // 3  sky + objects + particles + foliage
    GP_RESOLVE,     // 4  MSAA resolve (0 when MSAA is off)
    GP_POSTFX,      // 5  AO, GI, fog, light shafts, TAA resolve
    GP_SSRCAP,      // 6  SSR history capture
    GP_LENS,        // 7  depth of field, motion blur, sharpen
    GP_OVERLAYFX,   // 8  Overlay Filter FX
    GP_BLOOM,       // 9  auto exposure + bloom
    GP_TONEMAP,     // 10 tone map (+ SMAA / FXAA)
    GP_END,         // 11 icons, overlays, UI, blit
    GP_COUNT
};

inline const char* GhostProf_SegName(int i)
{
    static const char* n[GP_COUNT] = { "begin", "clr", "shadow", "scene", "msaa", "ao/gi/fog",
                                       "ssrcap", "lens", "ofx", "bloom", "tonemap", "ui" };
    return (i >= 0 && i < GP_COUNT) ? n[i] : "?";
}

struct GhostGpuProf
{
    Microsoft::WRL::ComPtr<ID3D12QueryHeap> heap;
    Microsoft::WRL::ComPtr<ID3D12Resource>  readback;
    UINT64        freq = 0;
    LARGE_INTEGER qpcFreq = {}, t0 = {};
    bool  ready = false, active = false, valid = false;
    bool  marked[GP_COUNT] = {};
    float seg[GP_COUNT] = {};          // smoothed ms of the segment that ENDS at this mark
    float total = 0.0f, cpuMs = 0.0f;  // GPU total, CPU command recording time (the GPU wait is not included)
};

inline void GhostProf_Init(IGhostRHI* rhi, GhostGpuProf& p)
{
    p.ready = false;
    ID3D12Device* dev = rhi ? rhi->GetDevice() : nullptr;
    if (!dev) return;

    D3D12_COMMAND_QUEUE_DESC qd = {};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> q;                 // only used to ask for the timestamp frequency
    if (FAILED(dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&q))) || FAILED(q->GetTimestampFrequency(&p.freq)) || p.freq == 0) return;

    D3D12_QUERY_HEAP_DESC hd = {};
    hd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    hd.Count = GP_COUNT;
    if (FAILED(dev->CreateQueryHeap(&hd, IID_PPV_ARGS(&p.heap)))) return;

    D3D12_HEAP_PROPERTIES hp = {};
    hp.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC rd = {};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = sizeof(UINT64) * GP_COUNT;
    rd.Height = 1; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
    rd.Format = DXGI_FORMAT_UNKNOWN;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST,
        nullptr, IID_PPV_ARGS(&p.readback)))) return;

    QueryPerformanceFrequency(&p.qpcFreq);
    p.ready = true;
}

inline void GhostProf_Shutdown(GhostGpuProf& p) { p.heap.Reset(); p.readback.Reset(); p.ready = p.active = p.valid = false; }

// Once per viewport frame, right after BeginFrame. on = this is the main view
inline void GhostProf_Begin(GhostGpuProf& p, bool on)
{
    p.active = on && p.ready;
    for (bool& m : p.marked) m = false;
    if (p.active) QueryPerformanceCounter(&p.t0);
}

inline void GhostProf_Mark(IGhostRHI* rhi, GhostGpuProf& p, int id)
{
    if (!p.active || id < 0 || id >= GP_COUNT) return;
    rhi->GetCmdList()->EndQuery(p.heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, (UINT)id);
    p.marked[id] = true;
}

// Just before EndFrame
inline void GhostProf_Resolve(IGhostRHI* rhi, GhostGpuProf& p)
{
    if (!p.active) return;
    LARGE_INTEGER t1; QueryPerformanceCounter(&t1);
    const float cpu = (float)((double)(t1.QuadPart - p.t0.QuadPart) * 1000.0 / (double)p.qpcFreq.QuadPart);
    p.cpuMs = p.cpuMs > 0.0f ? p.cpuMs + (cpu - p.cpuMs) * 0.1f : cpu;
    for (bool m : p.marked) if (!m) { p.active = false; return; }      // a mark was skipped: drop this frame
    rhi->GetCmdList()->ResolveQueryData(p.heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, GP_COUNT, p.readback.Get(), 0);
}

// Right after EndFrame (EndFrame waits for the GPU, so the data is ready)
inline void GhostProf_Collect(GhostGpuProf& p)
{
    if (!p.active) return;
    p.active = false;
    UINT64* src = nullptr;
    D3D12_RANGE rr = { 0, sizeof(UINT64) * GP_COUNT };
    if (FAILED(p.readback->Map(0, &rr, (void**)&src)) || !src) return;
    UINT64 ts[GP_COUNT];
    memcpy(ts, src, sizeof ts);
    D3D12_RANGE wr = { 0, 0 };
    p.readback->Unmap(0, &wr);
    for (int i = 1; i < GP_COUNT; i++) if (ts[i] < ts[i - 1]) return;  // not finished / garbage

    const float k = 1000.0f / (float)p.freq;
    float tot = 0.0f;
    for (int i = 1; i < GP_COUNT; i++)
    {
        const float ms = (float)(ts[i] - ts[i - 1]) * k;
        p.seg[i] = p.valid ? p.seg[i] + (ms - p.seg[i]) * 0.1f : ms;
        tot += p.seg[i];
    }
    p.total = tot;
    p.valid = true;
}

constexpr int GHOST_OBJPROF_MAX = 4096;                 // timestamps per frame
enum GhostProfKind { PK_OTHER = 0, PK_SHADOW_SETUP, PK_SHADOW_OBJ, PK_SHADOW_FOLIAGE, PK_SKY, PK_OBJ, PK_FOLIAGE, PK_TRANSLUCENT, PK_PARTICLES, PK_COUNT };

struct GhostObjProf
{
    Microsoft::WRL::ComPtr<ID3D12QueryHeap> heap;
    Microsoft::WRL::ComPtr<ID3D12Resource>  readback;
    UINT64 freq = 0;
    bool   ready = false, want = false, active = false, valid = false;
    int    count = 0;
    int    tagId[GHOST_OBJPROF_MAX] = {}, tagKind[GHOST_OBJPROF_MAX] = {};
    struct Acc { float obj = 0.0f, shadow = 0.0f; };
    std::map<int, Acc> acc;                              // object id -> smoothed ms
    float  bucket[PK_COUNT] = {};
};

inline void GhostObjProf_Init(IGhostRHI* rhi, GhostObjProf& o, UINT64 freq)
{
    o.ready = false;
    ID3D12Device* dev = rhi ? rhi->GetDevice() : nullptr;
    if (!dev || freq == 0) return;
    D3D12_QUERY_HEAP_DESC hd = {};
    hd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    hd.Count = GHOST_OBJPROF_MAX;
    if (FAILED(dev->CreateQueryHeap(&hd, IID_PPV_ARGS(&o.heap)))) return;
    D3D12_HEAP_PROPERTIES hp = {};
    hp.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC rd = {};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = sizeof(UINT64) * GHOST_OBJPROF_MAX;
    rd.Height = 1; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
    rd.Format = DXGI_FORMAT_UNKNOWN;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&o.readback)))) return;
    o.freq = freq;
    o.ready = true;
}

inline void GhostObjProf_Shutdown(GhostObjProf& o) { o.heap.Reset(); o.readback.Reset(); o.ready = o.active = o.valid = false; }

inline void GhostObjProf_Begin(GhostObjProf& o, bool mainView)
{
    o.active = mainView && o.ready && o.want;
    o.count = 0;
    if (!o.want) { o.valid = false; o.acc.clear(); }
}

// "Everything after this point belongs to (id, kind)" until the next mark
inline void GhostObjProf_Mark(IGhostRHI* rhi, GhostObjProf& o, int id, int kind)
{
    if (!o.active || o.count >= GHOST_OBJPROF_MAX - 1) return;
    rhi->GetCmdList()->EndQuery(o.heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, (UINT)o.count);
    o.tagId[o.count] = id; o.tagKind[o.count] = kind;
    o.count++;
}

inline void GhostObjProf_Resolve(IGhostRHI* rhi, GhostObjProf& o)         // just before EndFrame
{
    if (!o.active) return;
    if (o.count < 2) { o.active = false; return; }
    rhi->GetCmdList()->ResolveQueryData(o.heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, (UINT)o.count, o.readback.Get(), 0);
}

inline void GhostObjProf_Collect(GhostObjProf& o)                         // right after EndFrame (it waits for the GPU)
{
    if (!o.active) return;
    o.active = false;
    const int n = o.count;
    if (n < 2) return;
    UINT64* src = nullptr;
    D3D12_RANGE rr = { 0, sizeof(UINT64) * (SIZE_T)n };
    if (FAILED(o.readback->Map(0, &rr, (void**)&src)) || !src) return;
    static std::vector<UINT64> ts;
    ts.assign(src, src + n);
    D3D12_RANGE wr = { 0, 0 };
    o.readback->Unmap(0, &wr);

    const float k = 1000.0f / (float)o.freq;
    std::map<int, GhostObjProf::Acc> frame;
    float bk[PK_COUNT] = {};
    for (int i = 0; i + 1 < n; i++)
    {
        if (ts[(size_t)i + 1] < ts[(size_t)i]) continue;
        const float ms = (float)(ts[(size_t)i + 1] - ts[(size_t)i]) * k;
        const int kind = o.tagKind[i];
        if (kind >= 0 && kind < PK_COUNT) bk[kind] += ms;
        if (kind == PK_OBJ) frame[o.tagId[i]].obj += ms;
        else if (kind == PK_SHADOW_OBJ) frame[o.tagId[i]].shadow += ms;
    }
    std::map<int, GhostObjProf::Acc> next;
    for (const auto& kv : frame)
    {
        auto old = o.acc.find(kv.first);
        GhostObjProf::Acc a = kv.second;
        if (old != o.acc.end()) { a.obj = old->second.obj + (a.obj - old->second.obj) * 0.15f; a.shadow = old->second.shadow + (a.shadow - old->second.shadow) * 0.15f; }
        next[kv.first] = a;
    }
    o.acc.swap(next);                                                    // objects that stopped drawing drop out
    for (int i = 0; i < PK_COUNT; i++) o.bucket[i] = o.valid ? o.bucket[i] + (bk[i] - o.bucket[i]) * 0.15f : bk[i];
    o.valid = true;
}