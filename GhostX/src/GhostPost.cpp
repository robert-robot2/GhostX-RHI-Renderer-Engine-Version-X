// GhostPost.cpp
#include "../include/GhostPost.h"
#include <d3dcompiler.h>
#include <math.h>
#include <string.h>
#include <string>

// ============================================================
//  Tone map. The scene target holds GAMMA-ENCODED floats (what PSMain writes, minus the clamp).
//  decode -> exposure -> + bloom -> curve -> encode. Mode 0 is exactly the old pow(saturate(x), 1/2.2).
// ============================================================
static const char* kTonemapHLSL = R"HLSL(
Texture2D<float4> gHdr   : register(t0);
Texture2D<float4> gBloom : register(t1);
Texture2D<float> gExpo : register(t2);
SamplerState sLin : register(s0);
cbuffer TmCB : register(b0)
{
    float4 tm;      // x exposure (linear multiplier), y mode, z white point, w bloom on (0 / 1)
    float4 bl;      // rgb = bloom tint * intensity
    float4 outp;
};

float4 TmVS(uint vid : SV_VertexID) : SV_POSITION
{
    float2 c = float2((vid << 1) & 2, vid & 2);
    return float4(c * 2.0f - 1.0f, 0.0f, 1.0f);
}

float3 TmReinhard(float3 c, float w) { return c * (1.0f + c / (w * w)) / (1.0f + c); }

float3 TmACES(float3 x)
{
    return saturate((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f));
}

float3 TmNeutral(float3 c)                      // Khronos PBR Neutral: keeps hue and saturation, compresses only the highlights
{
    const float start = 0.76f;
    const float x = min(c.r, min(c.g, c.b));
    const float offset = (x < 0.08f) ? x - 6.25f * x * x : 0.04f;
    c -= offset;
    const float peak = max(c.r, max(c.g, c.b));
    if (peak < start) return c;
    const float d = 1.0f - start;
    const float newPeak = 1.0f - d * d / (peak + d - start);
    c *= newPeak / peak;
    const float g = 1.0f - 1.0f / (0.15f * (peak - newPeak) + 1.0f);
    return lerp(c, float3(newPeak, newPeak, newPeak), g);
}

static const float3x3 M709to2020 = {
    0.6274040, 0.3292820, 0.0433136,
    0.0690970, 0.9195400, 0.0113612,
    0.0163916, 0.0880132, 0.8955950 };

float3 PQEncode(float3 nits)
{
    const float m1 = 0.1593017578125, m2 = 78.84375, c1 = 0.8359375, c2 = 18.8515625, c3 = 18.6875;
    float3 y = pow(saturate(nits / 10000.0f), m1);
    return pow((c1 + c2 * y) / (1.0f + c3 * y), m2);
}

float3 HdrRolloff(float3 c, float headroom)     // 1.0 = paper white. Untouched below the knee, approaches 'headroom' above it, keeps hue
{
    const float knee = 0.75f;
    float peak = max(c.r, max(c.g, c.b));
    if (peak <= knee) return c;
    float over = peak - knee, room = max(headroom - knee, 0.01f);
    return c * ((knee + room * over / (over + room)) / peak);
}

float4 TmPS(float4 pos : SV_POSITION) : SV_TARGET
{
    float3 enc = gHdr.Load(int3(int2(pos.xy), 0)).rgb;
      float ex = tm.x;
    if (outp.z > 0.5f) ex *= exp2(gExpo.Load(int3(0, 0, 0)));            // auto exposure on top of the manual EV
    float3 lin = pow(max(enc, 0.0f), 2.2f) * ex;
    if (tm.w > 0.5f)                                                     // bloom is already linear and already exposed
    {
        uint bw, bh;
        gHdr.GetDimensions(bw, bh);
        lin += gBloom.SampleLevel(sLin, pos.xy / float2((float)bw, (float)bh), 0).rgb * bl.rgb;
    }

    int outMode = (int)(bl.w + 0.5f);
    if (outMode != 0)                                                     // HDR output: no 0..1 clamp
    {
        lin = HdrRolloff(max(lin, 0.0f), max(outp.y / outp.x, 1.0f));
        if (outMode == 2) return float4(lin * (outp.x / 80.0f), 1.0f);    // scRGB: linear, 1.0 = 80 nits
        return float4(PQEncode(mul(M709to2020, lin) * outp.x), 1.0f);     // HDR10: Rec.2020 + PQ
    }
    int mode = (int)(tm.y + 0.5f);
    if (mode == 1)      lin = TmReinhard(lin, max(tm.z, 1.0f));
    else if (mode == 2) lin = TmACES(lin);
    else if (mode == 3) lin = TmNeutral(lin);
    return float4(pow(saturate(lin), 1.0f / 2.2f), 1.0f);
}
)HLSL";

// ============================================================
//  Bloom passes. Prefilter reads the gamma-encoded HDR scene, everything after works in linear.
// ============================================================
static const char* kBloomHLSL = R"HLSL(
Texture2D<float4> gSrc : register(t0);
Texture2D<float> gExpo : register(t1);
SamplerState sLin : register(s0);               // linear, clamp
cbuffer BloomCB : register(b0)
{
    float4 pa;      // xy = source texel size, z = threshold, w = knee (threshold * soft knee)
    float4 pb;      // x = exposure multiplier
};

struct VSOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };

VSOut BloomVS(uint vid : SV_VertexID)
{
    float2 c = float2((vid << 1) & 2, vid & 2);
    VSOut o;
    o.pos = float4(c * 2.0f - 1.0f, 0.0f, 1.0f);
    o.uv  = float2(c.x, 1.0f - c.y);
    return o;
}

float Luma(float3 c) { return dot(c, float3(0.2126f, 0.7152f, 0.0722f)); }

float3 Thresh(float3 c)                          // soft knee
{
    float br   = max(c.r, max(c.g, c.b));
    float knee = pa.w;
    float soft = clamp(br - pa.z + knee, 0.0f, 2.0f * knee);
    soft = soft * soft / (4.0f * knee + 1e-5f);
    float contrib = max(soft, br - pa.z) / max(br, 1e-5f);
    return c * contrib;
}

float3 TapPre(float2 uv, float2 o)
{
    float3 enc = gSrc.SampleLevel(sLin, uv + o * pa.xy, 0).rgb;
    float ex = pb.x * (pb.y > 0.5f ? exp2(gExpo.Load(int3(0, 0, 0))) : 1.0f);
    return Thresh(pow(max(enc, 0.0f), 2.2f) * ex);
}

float3 TapLin(float2 uv, float2 o) { return gSrc.SampleLevel(sLin, uv + o * pa.xy, 0).rgb; }

// 13 taps (offsets in source texels), threshold per tap, Karis average over the five 4-tap groups so one hot pixel can't flicker
float4 BloomPrefilterPS(VSOut i) : SV_TARGET
{
    float2 uv = i.uv;
    float3 A = TapPre(uv, float2(-2,  2)), B = TapPre(uv, float2(0,  2)), C = TapPre(uv, float2(2,  2));
    float3 D = TapPre(uv, float2(-2,  0)), E = TapPre(uv, float2(0,  0)), F = TapPre(uv, float2(2,  0));
    float3 G = TapPre(uv, float2(-2, -2)), H = TapPre(uv, float2(0, -2)), K = TapPre(uv, float2(2, -2));
    float3 J = TapPre(uv, float2(-1,  1)), L = TapPre(uv, float2(1,  1));
    float3 M = TapPre(uv, float2(-1, -1)), N = TapPre(uv, float2(1, -1));

    float3 g0 = (A + B + D + E) * 0.25f, g1 = (B + C + E + F) * 0.25f;
    float3 g2 = (D + E + G + H) * 0.25f, g3 = (E + F + H + K) * 0.25f;
    float3 g4 = (J + L + M + N) * 0.25f;
    float w0 = 0.125f / (1.0f + Luma(g0)), w1 = 0.125f / (1.0f + Luma(g1));
    float w2 = 0.125f / (1.0f + Luma(g2)), w3 = 0.125f / (1.0f + Luma(g3));
    float w4 = 0.5f   / (1.0f + Luma(g4));
    float3 res = (g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3 + g4 * w4) / (w0 + w1 + w2 + w3 + w4);
    return float4(res, 1.0f);
}

float4 BloomDownPS(VSOut i) : SV_TARGET
{
    float2 uv = i.uv;
    float3 A = TapLin(uv, float2(-2,  2)), B = TapLin(uv, float2(0,  2)), C = TapLin(uv, float2(2,  2));
    float3 D = TapLin(uv, float2(-2,  0)), E = TapLin(uv, float2(0,  0)), F = TapLin(uv, float2(2,  0));
    float3 G = TapLin(uv, float2(-2, -2)), H = TapLin(uv, float2(0, -2)), K = TapLin(uv, float2(2, -2));
    float3 J = TapLin(uv, float2(-1,  1)), L = TapLin(uv, float2(1,  1));
    float3 M = TapLin(uv, float2(-1, -1)), N = TapLin(uv, float2(1, -1));
    float3 res = E * 0.125f + (A + C + G + K) * 0.03125f + (B + D + F + H) * 0.0625f + (J + L + M + N) * 0.125f;
    return float4(res, 1.0f);
}

float4 BloomUpPS(VSOut i) : SV_TARGET            // 3x3 tent. The scatter blend weight is applied by the blend state
{
    float2 uv = i.uv;
    float3 s = TapLin(uv, float2(-1,  1)) + 2.0f * TapLin(uv, float2(0,  1)) + TapLin(uv, float2(1,  1))
             + 2.0f * TapLin(uv, float2(-1,  0)) + 4.0f * TapLin(uv, float2(0,  0)) + 2.0f * TapLin(uv, float2(1,  0))
             + TapLin(uv, float2(-1, -1)) + 2.0f * TapLin(uv, float2(0, -1)) + TapLin(uv, float2(1, -1));
    return float4(s * (1.0f / 16.0f), 1.0f);
}
)HLSL";

// ============================================================
//  Helpers
// ============================================================
static D3D12_RESOURCE_BARRIER PostTransSub(ID3D12Resource* r, UINT sub, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to)
{
    D3D12_RESOURCE_BARRIER b = {};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = r;
    b.Transition.Subresource = sub;
    b.Transition.StateBefore = from;
    b.Transition.StateAfter = to;
    return b;
}

static D3D12_RESOURCE_BARRIER PostTrans(ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to)
{
    return PostTransSub(r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to);
}

static D3D12_CPU_DESCRIPTOR_HANDLE PostHandle(ID3D12DescriptorHeap* heap, unsigned int index, unsigned int inc)
{
    D3D12_CPU_DESCRIPTOR_HANDLE h = heap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += (SIZE_T)index * inc;
    return h;
}

// Auto exposure targets live after the per-surface [hdr, bloom...] slots, in both the SRV and RTV heaps
static unsigned int AeSlot(int id, int k) { return (unsigned int)GHOST_MAX_SURFACES * GHOST_POST_SRV_STRIDE + (unsigned int)id * 2u + (unsigned int)k; }

static bool CompilePost(const char* src, const char* entry, const char* target, ID3DBlob** out)
{
    ComPtr<ID3DBlob> err;
    if (FAILED(D3DCompile(src, strlen(src), "GhostPost", nullptr, nullptr, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, out, &err)))
    {
        if (err) OutputDebugStringA((char*)err->GetBufferPointer());
        return false;
    }
    return true;
}

static D3D12_STATIC_SAMPLER_DESC LinearClampSampler()
{
    D3D12_STATIC_SAMPLER_DESC s = {};
    s.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    s.AddressU = s.AddressV = s.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    s.MaxAnisotropy = 1;
    s.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    s.BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_BLACK;
    s.MaxLOD = D3D12_FLOAT32_MAX;
    s.ShaderRegister = 0;
    s.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    return s;
}

// ============================================================
//  SSAO shaders
// ============================================================
static const char* kSsaoHLSL = R"HLSL(
Texture2D<float>  gDepth : register(t0);
Texture2D<float4> gTexA  : register(t1);     // blur: AO in.  composite: scene copy
Texture2D<float4> gTexB  : register(t2);     // composite: AO
SamplerState sLin : register(s0);

cbuffer SsaoCB : register(b0)
{
    float4 cam;     // p00, p11, p02, p12
    float4 cam2;    // p22, p23, full width, full height
    float4 prm0;    // x radius, y intensity, z bias, w samples
    float4 prm1;    // x resolution divisor, y noise offset, z strength, w direct light fade
    float4 prm2;    // x fade distance, y show AO only, z blur dir x, w blur dir y
};

float4 SsaoVS(uint vid : SV_VertexID) : SV_POSITION
{
    float2 c = float2((vid << 1) & 2, vid & 2);
    return float4(c * 2.0f - 1.0f, 0.0f, 1.0f);
}

float LinZ(int2 px)                              // view depth, 1e6 for the sky
{
    px = clamp(px, int2(0, 0), int2(cam2.zw) - 1);
    float d = gDepth.Load(int3(px, 0));
    return d >= 0.99999f ? 1e6f : cam2.y / (d - cam2.x);
}

float3 ViewPos(int2 px, float z)
{
    float2 ndc = float2(((float)px.x + 0.5f) / cam2.z * 2.0f - 1.0f, 1.0f - ((float)px.y + 0.5f) / cam2.w * 2.0f);
    return float3((ndc.x - cam.z) / cam.x, (ndc.y - cam.w) / cam.y, 1.0f) * z;
}

float3 ReconNormal(int2 px, float3 P)
{
    float zl = LinZ(px + int2(-1, 0)), zr = LinZ(px + int2(1, 0));
    float zu = LinZ(px + int2(0, -1)), zd = LinZ(px + int2(0, 1));
    float3 dx, dy;                               // the closer neighbour on each axis, so silhouettes don't stretch
    if (abs(zr - P.z) < abs(zl - P.z)) dx = ViewPos(px + int2(1, 0), zr) - P;  else dx = P - ViewPos(px + int2(-1, 0), zl);
    if (abs(zd - P.z) < abs(zu - P.z)) dy = ViewPos(px + int2(0, 1), zd) - P;  else dy = P - ViewPos(px + int2(0, -1), zu);
    float3 n = normalize(cross(dx, dy));
    if (dot(n, P) > 0.0f) n = -n;                // always face the camera
    return n;
}

float4 SsaoPS(float4 sp : SV_POSITION) : SV_TARGET
{
    const int div = (int)(prm1.x + 0.5f);
    const int2 px = int2(sp.xy) * div;
    const float z = LinZ(px);
    if (z > 9e5f) return float4(1, 1, 1, 1);
    if (prm2.x > 0.0f && z > prm2.x) return float4(1, 1, 1, 1);

    const float3 P = ViewPos(px, z);
    const float3 N = ReconNormal(px, P);
    const float3 up = abs(N.y) < 0.99f ? float3(0, 1, 0) : float3(1, 0, 0);
    const float3 T = normalize(cross(up, N));
    const float3 B = cross(N, T);

    const float ign  = frac(52.9829189f * frac(dot(float2(px) + prm1.y, float2(0.06711056f, 0.00583715f))));
    const float ign2 = frac(52.9829189f * frac(dot(float2(px) + prm1.y + 17.0f, float2(0.06711056f, 0.00583715f))));

    const float pxPerUnit = cam.y * 0.5f * cam2.w / z;            // pixels per world unit at this depth
    const float R = min(prm0.x, 96.0f / max(pxPerUnit, 1e-4f));   // never reach more than ~96 pixels away
    const float bias = prm0.z + z * 0.001f;
    const int   count = clamp((int)(prm0.w + 0.5f), 4, 32);

    float occ = 0.0f;
    [loop] for (int i = 0; i < count; i++)
    {
        const float h = ((float)i + 0.5f) / (float)count;
        const float phi = (float)i * 2.39996323f + ign * 6.2831853f;
        const float r = sqrt(h), c = sqrt(1.0f - h);                // cosine-weighted hemisphere
        const float3 d = float3(r * cos(phi), r * sin(phi), c);
        const float t = frac((float)i * 0.618034f + ign2);
        const float s = lerp(0.1f, 1.0f, t * t);                    // more samples close to the pixel
        const float3 S = P + (T * d.x + B * d.y + N * d.z) * (R * s);
        if (S.z <= 0.01f) continue;

        const float2 ndc = float2(S.x / S.z * cam.x + cam.z, S.y / S.z * cam.y + cam.w);
        const float2 suv = float2(ndc.x * 0.5f + 0.5f, 0.5f - ndc.y * 0.5f);
        if (suv.x < 0.0f || suv.x > 1.0f || suv.y < 0.0f || suv.y > 1.0f) continue;
        const float zs = LinZ(int2(suv * cam2.zw));
        const float rangeW = smoothstep(0.0f, 1.0f, R / max(abs(P.z - zs), 1e-3f));
        occ += ((S.z - zs) > bias ? 1.0f : 0.0f) * rangeW;
    }

    float ao = pow(saturate(1.0f - occ / (float)count), prm0.y);
    if (prm2.x > 0.0f) ao = lerp(ao, 1.0f, smoothstep(prm2.x * 0.7f, prm2.x, z));
    return float4(ao, ao, ao, 1.0f);
}

float4 SsaoBlurPS(float4 sp : SV_POSITION) : SV_TARGET
{
    const int div = (int)(prm1.x + 0.5f);
    uint aw, ah;
    gTexA.GetDimensions(aw, ah);
    const int2 pc = int2(sp.xy);
    const int2 dir = int2(prm2.z + 0.5f, prm2.w + 0.5f);
    const float zc = LinZ(pc * div);
    float sum = gTexA.Load(int3(pc, 0)).r, ws = 1.0f;
    [unroll] for (int k = -3; k <= 3; k++)
    {
        if (k == 0) continue;
        const int2 q = clamp(pc + dir * k, int2(0, 0), int2((int)aw - 1, (int)ah - 1));
        const float zq = LinZ(q * div);
        const float w = exp(-0.5f * (float)(k * k) / 4.0f) * exp(-abs(zq - zc) / (0.03f * zc + 0.02f));
        sum += gTexA.Load(int3(q, 0)).r * w;
        ws += w;
    }
    const float r = sum / ws;
    return float4(r, r, r, 1.0f);
}

float4 SsaoCompPS(float4 sp : SV_POSITION) : SV_TARGET
{
    const float3 enc = gTexA.Load(int3(int2(sp.xy), 0)).rgb;
    const float ao = gTexB.SampleLevel(sLin, sp.xy / cam2.zw, 0).r;
    if (prm2.y > 0.5f) return float4(ao, ao, ao, 1.0f);
    const float3 lin = pow(max(enc, 0.0f), 2.2f);
    const float lum = dot(lin, float3(0.2126f, 0.7152f, 0.0722f));
    const float influence = prm1.z * (1.0f - prm1.w * smoothstep(0.15f, 1.5f, lum));   // lit surfaces keep their highlights
    const float f = lerp(1.0f, ao, influence);
    if (f >= 0.9999f) return float4(enc, 1.0f);
    return float4(pow(max(lin * f, 0.0f), 1.0f / 2.2f), 1.0f);
}
)HLSL";

static void InitSsao(ID3D12Device* dev, GhostPost& t)
{
    t.ssaoReady = false;

    D3D12_DESCRIPTOR_RANGE rg[3] = {};
    D3D12_ROOT_PARAMETER rp[4] = {};
    for (int i = 0; i < 3; i++)
    {
        rg[i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        rg[i].NumDescriptors = 1;
        rg[i].BaseShaderRegister = (UINT)i;
        rg[i].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
        rp[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rp[i].DescriptorTable.NumDescriptorRanges = 1;
        rp[i].DescriptorTable.pDescriptorRanges = &rg[i];
        rp[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    }
    rp[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    rp[3].Constants.ShaderRegister = 0;
    rp[3].Constants.Num32BitValues = 20;
    rp[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_STATIC_SAMPLER_DESC samp = LinearClampSampler();
    D3D12_ROOT_SIGNATURE_DESC rsd = {};
    rsd.NumParameters = 4;
    rsd.pParameters = rp;
    rsd.NumStaticSamplers = 1;
    rsd.pStaticSamplers = &samp;
    ComPtr<ID3DBlob> blob, err;
    if (FAILED(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)) ||
        FAILED(dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&t.ssaoRootSig))))
        return;

    ComPtr<ID3DBlob> vs, p1, p2, p3;
    if (!CompilePost(kSsaoHLSL, "SsaoVS", "vs_5_1", &vs) || !CompilePost(kSsaoHLSL, "SsaoPS", "ps_5_1", &p1) ||
        !CompilePost(kSsaoHLSL, "SsaoBlurPS", "ps_5_1", &p2) || !CompilePost(kSsaoHLSL, "SsaoCompPS", "ps_5_1", &p3))
    {
        OutputDebugStringA("[GhostX] SSAO shader failed to compile: SSAO is disabled.\n");
        return;
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {};
    d.pRootSignature = t.ssaoRootSig.Get();
    d.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
    d.InputLayout = { nullptr, 0 };
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.NumRenderTargets = 1;
    d.SampleDesc.Count = 1;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = TRUE;
    d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.DepthStencilState.DepthEnable = FALSE;
    d.DSVFormat = DXGI_FORMAT_UNKNOWN;

    D3D12_GRAPHICS_PIPELINE_STATE_DESC ao = d, bl = d, cp = d;
    ao.RTVFormats[0] = DXGI_FORMAT_R8_UNORM;  ao.PS = { p1->GetBufferPointer(), p1->GetBufferSize() };
    bl.RTVFormats[0] = DXGI_FORMAT_R8_UNORM;  bl.PS = { p2->GetBufferPointer(), p2->GetBufferSize() };
    cp.RTVFormats[0] = GHOST_DATA_FORMAT;    cp.PS = { p3->GetBufferPointer(), p3->GetBufferSize() };
    if (FAILED(dev->CreateGraphicsPipelineState(&ao, IID_PPV_ARGS(&t.ssaoPso))) ||
        FAILED(dev->CreateGraphicsPipelineState(&bl, IID_PPV_ARGS(&t.ssaoBlurPso))) ||
        FAILED(dev->CreateGraphicsPipelineState(&cp, IID_PPV_ARGS(&t.ssaoCompPso))))
        return;

    D3D12_DESCRIPTOR_HEAP_DESC rh = {};
    rh.NumDescriptors = GHOST_MAX_SURFACES * 2;
    rh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    D3D12_DESCRIPTOR_HEAP_DESC sh = {};
    sh.NumDescriptors = GHOST_MAX_SURFACES * 4;
    sh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    sh.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(dev->CreateDescriptorHeap(&rh, IID_PPV_ARGS(&t.ssaoRtvHeap))) ||
        FAILED(dev->CreateDescriptorHeap(&sh, IID_PPV_ARGS(&t.ssaoSrvHeap))))
        return;
    t.ssaoRtvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    t.ssaoSrvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    t.ssaoReady = true;
}

// ============================================================
//  SSR history capture shader: depth -> view-space depth
// ============================================================
static const char* kSsrCapHLSL = R"HLSL(
Texture2D<float> gDepth : register(t0);
cbuffer SsrCapCB : register(b0) { float4 k; };       // x = proj[2][2], y = proj[2][3]

float4 CapVS(uint vid : SV_VertexID) : SV_POSITION
{
    float2 c = float2((vid << 1) & 2, vid & 2);
    return float4(c * 2.0f - 1.0f, 0.0f, 1.0f);
}

float CapPS(float4 pos : SV_POSITION) : SV_TARGET
{
    float d = gDepth.Load(int3(int2(pos.xy), 0));
    return d >= 0.99999f ? 1e6f : k.y / (d - k.x);
}
)HLSL";

static void InitSsr(ID3D12Device* dev, GhostPost& t)
{
    t.ssrReady = false;

    D3D12_DESCRIPTOR_RANGE range = {};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
    D3D12_ROOT_PARAMETER rp[2] = {};
    rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rp[0].DescriptorTable.NumDescriptorRanges = 1;
    rp[0].DescriptorTable.pDescriptorRanges = &range;
    rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    rp[1].Constants.ShaderRegister = 0;
    rp[1].Constants.Num32BitValues = 4;
    rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rsd = {};
    rsd.NumParameters = 2;
    rsd.pParameters = rp;
    ComPtr<ID3DBlob> blob, err;
    if (FAILED(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)) ||
        FAILED(dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&t.ssrRootSig))))
        return;

    ComPtr<ID3DBlob> vs, ps;
    if (!CompilePost(kSsrCapHLSL, "CapVS", "vs_5_1", &vs) || !CompilePost(kSsrCapHLSL, "CapPS", "ps_5_1", &ps))
    {
        OutputDebugStringA("[GhostX] SSR capture shader failed to compile: SSR is disabled.\n");
        return;
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {};
    d.pRootSignature = t.ssrRootSig.Get();
    d.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
    d.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
    d.InputLayout = { nullptr, 0 };
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.NumRenderTargets = 1;
    d.RTVFormats[0] = DXGI_FORMAT_R32_FLOAT;
    d.SampleDesc.Count = 1;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = TRUE;
    d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.DepthStencilState.DepthEnable = FALSE;
    d.DSVFormat = DXGI_FORMAT_UNKNOWN;
    if (FAILED(dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&t.ssrDepthPso)))) return;

    D3D12_DESCRIPTOR_HEAP_DESC rh = {};
    rh.NumDescriptors = GHOST_MAX_SURFACES;
    rh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    D3D12_DESCRIPTOR_HEAP_DESC sh = {};
    sh.NumDescriptors = 1;
    sh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    sh.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(dev->CreateDescriptorHeap(&rh, IID_PPV_ARGS(&t.ssrRtvHeap))) ||
        FAILED(dev->CreateDescriptorHeap(&sh, IID_PPV_ARGS(&t.ssrSrvHeap))))
        return;
    t.ssrRtvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    t.ssrSrvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    t.ssrReady = true;
}

// ============================================================
//  SSGI shaders
// ============================================================
static const char* kSsgiHLSL = R"HLSL(
Texture2D<float>  gDepth : register(t0);
Texture2D<float4> gTexA  : register(t1);     // gather / composite: scene colour.  blur: its input
Texture2D<float4> gTexB  : register(t2);     // gather: history.  composite: the blurred bounce light
SamplerState sLin : register(s0);

cbuffer GiCB : register(b0)
{
    float4 cam;     // p00, p11, p02, p12
    float4 cam2;    // p22, p23, full width, full height
    float4 eyeP;
    float4 rightP;
    float4 upP;
    float4 fwdP;
    float4 prm0;    // x radius, y intensity, w samples
    float4 prm1;    // x noise offset, y history weight, z fade distance, w show only
    float4 prm2;    // xy blur step, z ignore history (1)
    float4 prm3;    // xy half-res size
    row_major float4x4 prevVP;
};

float4 GiVS(uint vid : SV_VertexID) : SV_POSITION
{
    float2 c = float2((vid << 1) & 2, vid & 2);
    return float4(c * 2.0f - 1.0f, 0.0f, 1.0f);
}

float LinZ(int2 px)                              // view depth, 1e6 for the sky
{
    px = clamp(px, int2(0, 0), int2(cam2.zw) - 1);
    float d = gDepth.Load(int3(px, 0));
    return d >= 0.99999f ? 1e6f : cam2.y / (d - cam2.x);
}

float3 ViewPos(int2 px, float z)
{
    float2 ndc = float2(((float)px.x + 0.5f) / cam2.z * 2.0f - 1.0f, 1.0f - ((float)px.y + 0.5f) / cam2.w * 2.0f);
    return float3((ndc.x - cam.z) / cam.x, (ndc.y - cam.w) / cam.y, 1.0f) * z;
}

float3 ReconNormal(int2 px, float3 P)
{
    float zl = LinZ(px + int2(-1, 0)), zr = LinZ(px + int2(1, 0));
    float zu = LinZ(px + int2(0, -1)), zd = LinZ(px + int2(0, 1));
    float3 dx, dy;
    if (abs(zr - P.z) < abs(zl - P.z)) dx = ViewPos(px + int2(1, 0), zr) - P;  else dx = P - ViewPos(px + int2(-1, 0), zl);
    if (abs(zd - P.z) < abs(zu - P.z)) dy = ViewPos(px + int2(0, 1), zd) - P;  else dy = P - ViewPos(px + int2(0, -1), zu);
    float3 n = normalize(cross(dx, dy));
    if (dot(n, P) > 0.0f) n = -n;
    return n;
}

// Half resolution: gather bounce light from nearby screen pixels, then blend with last frame's result (reprojected)
float4 GiGatherPS(float4 sp : SV_POSITION) : SV_TARGET
{
    const int2 hp = int2(sp.xy);
    const int2 px = hp * 2;
    const float z = LinZ(px);
    if (z > 9e5f) return float4(0.0f, 0.0f, 0.0f, 60000.0f);
    const float zOut = min(z, 59000.0f);
    if (prm1.z > 0.0f && z > prm1.z) return float4(0.0f, 0.0f, 0.0f, zOut);

    const float3 P = ViewPos(px, z);
    const float3 N = ReconNormal(px, P);
    const float pxPerUnit = cam.y * 0.5f * cam2.w / z;
    const float pxR = min(prm0.x * pxPerUnit, 160.0f);              // never reach more than ~160 pixels away
    const float R = pxR / max(pxPerUnit, 1e-4f);
    const int   count = clamp((int)(prm0.w + 0.5f), 4, 32);
    const float ign  = frac(52.9829189f * frac(dot(float2(px) + prm1.x, float2(0.06711056f, 0.00583715f))));
    const float ign2 = frac(52.9829189f * frac(dot(float2(px) + prm1.x + 17.0f, float2(0.06711056f, 0.00583715f))));

    float3 gi = float3(0.0f, 0.0f, 0.0f);
    if (pxR >= 3.0f)
    {
        [loop] for (int i = 0; i < count; i++)
        {
            const float hh = frac(((float)i + 0.5f) / (float)count + ign2);
            const float phi = (float)i * 2.39996323f + ign * 6.2831853f;
            const float2 off = float2(cos(phi), sin(phi)) * (pxR * sqrt(max(hh, 0.02f)));
            const int2 q = px + int2(round(off));
            if (q.x < 0 || q.y < 0 || q.x >= (int)cam2.z || q.y >= (int)cam2.w) continue;
            const float zq = LinZ(q);
            if (zq > 9e5f) continue;
            const float3 Q = ViewPos(q, zq);
            const float3 v = Q - P;
            const float dist = length(v);
            if (dist < 1e-3f || dist > R * 1.5f) continue;
            const float3 dir = v / dist;
            const float wr = saturate(dot(N, dir) - 0.05f);          // the sample must be above this surface
            if (wr <= 0.0f) continue;
            const float we = saturate(dot(ReconNormal(q, Q), -dir)); // and its surface must face us
            if (we <= 0.0f) continue;
            const float fall = 1.0f / (1.0f + 4.0f * dist * dist / (R * R));
            const float3 L = min(pow(max(gTexA.Load(int3(q, 0)).rgb, 0.0f), 2.2f), float3(8.0f, 8.0f, 8.0f));
            gi += L * (wr * we * fall);
        }
        gi *= 4.0f / (float)count;
    }
    if (prm1.z > 0.0f) gi *= 1.0f - smoothstep(prm1.z * 0.7f, prm1.z, z);

    // ---- temporal: reproject into the previous frame, reject on a depth mismatch ----
    const float3 W = eyeP.xyz + rightP.xyz * P.x + upP.xyz * P.y + fwdP.xyz * P.z;
    const float4 pc = mul(prevVP, float4(W, 1.0f));                  // pc.w = the previous frame's view depth
    float wgt = 0.0f;
    float3 hist = float3(0.0f, 0.0f, 0.0f);
    if (pc.w > 1e-4f && prm2.z < 0.5f)
    {
        const float2 pn = pc.xy / pc.w;
        const float2 puv = float2(pn.x * 0.5f + 0.5f, 0.5f - pn.y * 0.5f);
        if (all(puv >= float2(0.0f, 0.0f)) && all(puv <= float2(1.0f, 1.0f)))
        {
            const int2 hq = clamp(int2(puv * prm3.xy), int2(0, 0), int2(prm3.xy) - 1);
            const float hz = gTexB.Load(int3(hq, 0)).a;
            if (abs(hz - pc.w) < 0.08f * pc.w + 0.05f)
            {
                hist = gTexB.SampleLevel(sLin, puv, 0).rgb;
                wgt = prm1.y;
            }
        }
    }
    return float4(lerp(gi, hist, wgt), zOut);
}

float4 GiBlurPS(float4 sp : SV_POSITION) : SV_TARGET
{
    const int2 pc = int2(sp.xy);
    const int2 dir = int2(prm2.x + 0.5f, prm2.y + 0.5f);              // stride 2 half-res pixels
    const int2 hd = int2(prm3.xy);
    const float4 c0 = gTexA.Load(int3(pc, 0));
    if (c0.a > 59000.0f) return c0;
    float3 sum = c0.rgb;
    float ws = 1.0f;
    [unroll] for (int k = -3; k <= 3; k++)
    {
        if (k == 0) continue;
        const int2 q = clamp(pc + dir * k, int2(0, 0), hd - 1);
        const float4 c = gTexA.Load(int3(q, 0));
        const float w = exp(-0.5f * (float)(k * k) / 4.0f) * exp(-abs(c.a - c0.a) / (0.03f * c0.a + 0.02f));
        sum += c.rgb * w;
        ws += w;
    }
    return float4(sum / ws, c0.a);
}

float4 GiCompPS(float4 sp : SV_POSITION) : SV_TARGET
{
    const int2 px = int2(sp.xy);
    const float3 enc = gTexA.Load(int3(px, 0)).rgb;
    const float z = LinZ(px);
    const int2 hd = int2(prm3.xy);

    float3 gi = float3(0.0f, 0.0f, 0.0f);
    if (z < 9e5f)                                                      // joint bilateral upsample from half resolution
    {
        const float2 hpos = (float2(px) + 0.5f) * 0.5f - 0.5f;
        const int2 h0 = int2(floor(hpos));
        const float2 f = hpos - float2(h0);
        float3 acc = float3(0.0f, 0.0f, 0.0f);
        float ws = 0.0f;
        [unroll] for (int j = 0; j < 4; j++)
        {
            const int dx = j & 1, dy = j >> 1;
            const int2 q = clamp(h0 + int2(dx, dy), int2(0, 0), hd - 1);
            const float4 g = gTexB.Load(int3(q, 0));
            const float bw = (dx != 0 ? f.x : 1.0f - f.x) * (dy != 0 ? f.y : 1.0f - f.y);
            const float dw = exp(-abs(g.a - z) / (0.02f * z + 0.02f));
            const float w = bw * dw + 1e-5f;
            acc += g.rgb * w;
            ws += w;
        }
        gi = acc / ws;
    }
    gi *= prm0.y;
    if (prm1.w > 0.5f) return float4(pow(saturate(gi), 1.0f / 2.2f), 1.0f);

    const float3 lin = pow(max(enc, 0.0f), 2.2f);
    const float lum = max(dot(lin, float3(0.2126f, 0.7152f, 0.0722f)), 1e-4f);
    const float3 tint = min(lin / lum, float3(1.5f, 1.5f, 1.5f));      // the surface's colour ratio stands in for its albedo
    const float3 res = lin + gi * tint * 0.6f;
    return float4(pow(clamp(res, 0.0f, 1000.0f), 1.0f / 2.2f), 1.0f);
}
)HLSL";

static void InitSsgi(ID3D12Device* dev, GhostPost& t)
{
    t.ssgiReady = false;

    D3D12_DESCRIPTOR_RANGE rg[3] = {};
    D3D12_ROOT_PARAMETER rp[4] = {};
    for (int i = 0; i < 3; i++)
    {
        rg[i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        rg[i].NumDescriptors = 1;
        rg[i].BaseShaderRegister = (UINT)i;
        rg[i].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
        rp[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rp[i].DescriptorTable.NumDescriptorRanges = 1;
        rp[i].DescriptorTable.pDescriptorRanges = &rg[i];
        rp[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    }
    rp[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    rp[3].Constants.ShaderRegister = 0;
    rp[3].Constants.Num32BitValues = 56;                         // 3 tables + 56 constants = 59 of the 64 root DWORDs
    rp[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_STATIC_SAMPLER_DESC samp = LinearClampSampler();
    D3D12_ROOT_SIGNATURE_DESC rsd = {};
    rsd.NumParameters = 4;
    rsd.pParameters = rp;
    rsd.NumStaticSamplers = 1;
    rsd.pStaticSamplers = &samp;
    ComPtr<ID3DBlob> blob, err;
    if (FAILED(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)) ||
        FAILED(dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&t.ssgiRootSig))))
        return;

    ComPtr<ID3DBlob> vs, p1, p2, p3;
    if (!CompilePost(kSsgiHLSL, "GiVS", "vs_5_1", &vs) || !CompilePost(kSsgiHLSL, "GiGatherPS", "ps_5_1", &p1) ||
        !CompilePost(kSsgiHLSL, "GiBlurPS", "ps_5_1", &p2) || !CompilePost(kSsgiHLSL, "GiCompPS", "ps_5_1", &p3))
    {
        OutputDebugStringA("[GhostX] SSGI shader failed to compile: SSGI is disabled.\n");
        return;
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {};
    d.pRootSignature = t.ssgiRootSig.Get();
    d.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
    d.InputLayout = { nullptr, 0 };
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.NumRenderTargets = 1;
    d.RTVFormats[0] = GHOST_DATA_FORMAT;
    d.SampleDesc.Count = 1;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = TRUE;
    d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.DepthStencilState.DepthEnable = FALSE;
    d.DSVFormat = DXGI_FORMAT_UNKNOWN;

    D3D12_GRAPHICS_PIPELINE_STATE_DESC g = d, b = d, c = d;
    c.RTVFormats[0] = GHOST_DATA_FORMAT; // NEW: the composite draws into the scene colour target
    g.PS = { p1->GetBufferPointer(), p1->GetBufferSize() };
    b.PS = { p2->GetBufferPointer(), p2->GetBufferSize() };
    c.PS = { p3->GetBufferPointer(), p3->GetBufferSize() };
    if (FAILED(dev->CreateGraphicsPipelineState(&g, IID_PPV_ARGS(&t.ssgiGatherPso))) ||
        FAILED(dev->CreateGraphicsPipelineState(&b, IID_PPV_ARGS(&t.ssgiBlurPso))) ||
        FAILED(dev->CreateGraphicsPipelineState(&c, IID_PPV_ARGS(&t.ssgiCompPso))))
        return;

    D3D12_DESCRIPTOR_HEAP_DESC rh = {};
    rh.NumDescriptors = GHOST_MAX_SURFACES * 4;
    rh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    D3D12_DESCRIPTOR_HEAP_DESC sh = {};
    sh.NumDescriptors = GHOST_MAX_SURFACES * 6;
    sh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    sh.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(dev->CreateDescriptorHeap(&rh, IID_PPV_ARGS(&t.ssgiRtvHeap))) ||
        FAILED(dev->CreateDescriptorHeap(&sh, IID_PPV_ARGS(&t.ssgiSrvHeap))))
        return;
    t.ssgiRtvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    t.ssgiSrvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    t.ssgiReady = true;
}


// ============================================================
//  Overlay Filter FX shader. The parameter indexes (OFX_*) are generated from GHOST_OFX_PARAMS, so they always match the C++ side.
// ============================================================
static const char* kOverlayFxHLSL_A = R"HLSL(
Texture2D<float>  gDepth : register(t0);
Texture2D<float4> gScene : register(t1);
Texture2D<float4> gT0    : register(t2);     // grain / noise texture
Texture2D<float4> gT1    : register(t3);     // lens dirt
Texture2D<float4> gT2    : register(t4);     // distortion map
Texture2D<float4> gT3    : register(t5);     // overlay texture
SamplerState sClamp : register(s0);
SamplerState sWrap  : register(s1);

cbuffer FxCB : register(b0)
{
    float4 cam;      // p00 p11 p02 p12
    float4 cam2;     // p22 p23 width height
    float4 misc;     // x time, z aspect, w texture bits
    float4 row0;
    float4 row1;
    float4 row2;
    float4 bctr;     // xyz centre, w feather
    float4 bhalf;    // xyz half size, w mask mode
    float4 sun;      // xy uv, z visibility
    float4 sunCol;
    float4 prm[OFX_VEC4S];
};

static const uint FX_GRAIN = 1u, FX_GLARE = 2u, FX_NOISE = 4u, FX_BASE = 8u, FX_VIGNETTE = 16u, FX_CHROMA = 32u, FX_GRADE = 64u,
                  FX_SEPIA = 128u, FX_GRAY = 256u, FX_NIGHT = 512u, FX_INFRARED = 1024u, FX_BLUR = 2048u, FX_DISTORT = 4096u;

float  P(int i)  { return prm[i >> 2][i & 3]; }
float3 P3(int i) { return float3(P(i), P(i + 1), P(i + 2)); }
bool   On(uint bit) { return (((uint)(P(OFX_MASK) + 0.5f)) & bit) != 0u; }
bool   HasTex(int k) { return (((uint)(misc.w + 0.5f)) & (1u << k)) != 0u; }
float  Sq(float x) { return x * x; }
float  Luma(float3 c) { return dot(c, float3(0.2126f, 0.7152f, 0.0722f)); }

float Hash12(float2 p) { float3 p3 = frac(float3(p.xyx) * 0.1031f); p3 += dot(p3, p3.yzx + 33.33f); return frac((p3.x + p3.y) * p3.z); }
float3 Hash32(float2 p)
{
    float3 p3 = frac(float3(p.xyx) * float3(0.1031f, 0.1030f, 0.0973f));
    p3 += dot(p3, p3.yxz + 33.33f);
    return frac((p3.xxy + p3.yzz) * p3.zyx);
}
float VNoise(float2 p)
{
    float2 i = floor(p), f = frac(p);
    f = f * f * (3.0f - 2.0f * f);
    return lerp(lerp(Hash12(i), Hash12(i + float2(1, 0)), f.x), lerp(Hash12(i + float2(0, 1)), Hash12(i + float2(1, 1)), f.x), f.y);
}

float4 FxVS(uint vid : SV_VertexID) : SV_POSITION
{
    float2 c = float2((vid << 1) & 2, vid & 2);
    return float4(c * 2.0f - 1.0f, 0.0f, 1.0f);
}

float3 ViewPos(int2 px, float z)
{
    float2 ndc = float2(((float)px.x + 0.5f) / cam2.z * 2.0f - 1.0f, 1.0f - ((float)px.y + 0.5f) / cam2.w * 2.0f);
    return float3((ndc.x - cam.z) / cam.x, (ndc.y - cam.w) / cam.y, 1.0f) * z;
}

// Object / Landscape scope: is the pixel's 3D position inside the box? Feather fades outward from the box edge.
float ScopeMask(int2 px)
{
    if (bhalf.w < 0.5f) return 1.0f;
    float d = gDepth.Load(int3(px, 0));
    if (d >= 0.99999f) return 0.0f;                                  // the sky is never part of an object or the landscape
    float3 v = ViewPos(px, cam2.y / (d - cam2.x));
    float3 l = float3(dot(row0.xyz, v) + row0.w, dot(row1.xyz, v) + row1.w, dot(row2.xyz, v) + row2.w);
    float3 q = abs((l - bctr.xyz) / max(bhalf.xyz, 1e-4f));
    float m = max(q.x, max(q.y, q.z));
    return saturate((1.0f + bctr.w - m) / max(bctr.w, 0.001f));
}

float3 SceneAt(float2 uv) { return gScene.SampleLevel(sClamp, uv, 0).rgb; }

float2 Distort(float2 uv)
{
    const float amt = P(OFX_DIST_AMOUNT), fq = P(OFX_DIST_FREQ);
    const int   ty = (int)(P(OFX_DIST_TYPE) + 0.5f);
    const float t = misc.x * P(OFX_DIST_SPEED);
    const float2 c = uv - 0.5f;
    if (ty == 0)                                                     // lens: + / - flips barrel / pincushion
    {
        const float2 a = float2(c.x * misc.z, c.y);
        return 0.5f + c * (1.0f + amt * dot(a, a) * 2.0f);
    }
    if (ty == 1) return uv + float2(sin(uv.y * fq + t), cos(uv.x * fq + t * 0.8f)) * amt * 0.05f;
    if (ty == 2)                                                     // ripple from the screen centre
    {
        const float d = length(float2(c.x * misc.z, c.y));
        return uv + c / max(length(c), 1e-4f) * sin(d * fq - t) * amt * 0.05f;
    }
    if (HasTex(2))                                                   // texture map (normal / flow map), scrolled
    {
        const float2 m = gT2.SampleLevel(sWrap, uv * (fq * 0.125f) + t * 0.02f, 0).rg * 2.0f - 1.0f;
        return uv + m * amt * 0.2f;
    }
    return uv;
}

float3 BlurAt(float2 uv)
{
    const int    ty = (int)(P(OFX_BLUR_TYPE) + 0.5f);
    const float  r = P(OFX_BLUR_RADIUS);
    const float2 px = 1.0f / cam2.zw;
    const float  a = radians(P(OFX_BLUR_ANGLE));
    float3 acc = float3(0, 0, 0);
    [unroll] for (int i = 0; i < 16; i++)
    {
        const float t = ((float)i + 0.5f) / 16.0f;
        float2 o;
        if (ty == 1)      o = (0.5f - uv) * t * r * 0.01f;                                                   // radial / zoom
        else if (ty == 2) o = float2(cos(a), sin(a)) * (t - 0.5f) * 2.0f * r * px;                           // directional
        else              o = float2(cos((float)i * 2.39996f), sin((float)i * 2.39996f)) * sqrt(t) * r * px; // soft disc
        acc += SceneAt(uv + o);
    }
    return lerp(SceneAt(uv), acc / 16.0f, P(OFX_BLUR_AMOUNT));
}

float3 BaseFetch(float2 uv) { return On(FX_BLUR) ? BlurAt(uv) : SceneAt(uv); }

float3 Fetch(float2 uv)                                              // scene colour, with blur and chromatic aberration applied
{
    if (!On(FX_CHROMA)) return BaseFetch(uv);
    const float  amt = P(OFX_CA_AMOUNT), pw = P(OFX_CA_POWER);
    const float2 c = uv - 0.5f;
    const float  a = radians(P(OFX_CA_ANGLE));
    const float2 off = (pw < 0.001f) ? float2(cos(a), sin(a)) * amt : c * amt * 2.0f * pow(saturate(length(c) * 2.0f), pw);
    return float3(BaseFetch(uv + off).r, BaseFetch(uv).g, BaseFetch(uv - off).b);
}
)HLSL";

static const char* kOverlayFxHLSL_B = R"HLSL(
float3 HueShift(float3 c, float deg)
{
    const float a = radians(deg), cs = cos(a), sn = sin(a);
    const float3 k = float3(0.57735f, 0.57735f, 0.57735f);
    return c * cs + cross(k, c) * sn + k * dot(k, c) * (1.0f - cs);
}

float3 Thermal(float t)
{
    t = saturate(t);
    float3 c = lerp(float3(0.0f, 0.0f, 0.1f), float3(0.5f, 0.0f, 0.6f), smoothstep(0.0f, 0.25f, t));
    c = lerp(c, float3(1.0f, 0.1f, 0.1f), smoothstep(0.25f, 0.5f, t));
    c = lerp(c, float3(1.0f, 0.85f, 0.1f), smoothstep(0.5f, 0.8f, t));
    return lerp(c, float3(1.0f, 1.0f, 1.0f), smoothstep(0.8f, 1.0f, t));
}

float3 Grade(float3 c)
{
    c = c * P(OFX_CG_GAIN) + P(OFX_CG_LIFT) + P(OFX_CG_BRIGHT);
    c = (c - 0.5f) * P(OFX_CG_CONTRAST) + 0.5f;
    c = pow(max(c, 0.0f), 1.0f / max(P(OFX_CG_GAMMA), 0.01f));
    c = lerp(Luma(c).xxx, c, P(OFX_CG_SAT));
    c.r *= 1.0f + P(OFX_CG_TEMP) * 0.25f;
    c.b *= 1.0f - P(OFX_CG_TEMP) * 0.25f;
    c.g *= 1.0f - P(OFX_CG_TINT) * 0.2f;
    return HueShift(c, P(OFX_CG_HUE));
}

float3 Sepia(float3 c)
{
    return float3(dot(c, float3(0.393f, 0.769f, 0.189f)), dot(c, float3(0.349f, 0.686f, 0.168f)), dot(c, float3(0.272f, 0.534f, 0.131f)));
}

float3 NightVision(float3 c, float2 uv, int2 px)
{
    float l = Luma(c) * P(OFX_NV_GAIN);
    l = 1.0f - exp(-l * 1.5f);
    l += (Hash12(float2(px) + floor(misc.x * 30.0f) * 7.31f) - 0.5f) * P(OFX_NV_NOISE);
    l *= 1.0f - P(OFX_NV_SCAN) * 0.5f * (float)(px.y & 1);
    const float2 q = (uv - 0.5f) * float2(misc.z, 1.0f);
    l *= 1.0f - smoothstep(0.55f, 0.95f, length(q)) * 0.6f;          // goggle-style dark edge
    return saturate(l) * P3(OFX_NV_R);
}

float3 Infrared(float3 c)
{
    const float foliage = saturate((c.g - max(c.r, c.b)) * 4.0f);    // "green things" stand in for foliage
    const float l = saturate(Luma(c) + foliage * P(OFX_IR_FOLIAGE) * 0.6f);
    float3 aero = float3(c.g, c.r, c.b);                              // false colour film: foliage turns pink / red
    aero = lerp(aero, float3(1.0f, 0.35f, 0.5f) * (0.6f + l), foliage * P(OFX_IR_FOLIAGE));
    const float3 res = lerp(aero, Thermal(l), P(OFX_IR_HEAT));
    return saturate((res - 0.5f) * P(OFX_IR_CONTRAST) + 0.5f);
}

float3 BaseColor(float3 c, float2 uv)
{
    float3 b = P3(OFX_BASE_R);
    float  a = P(OFX_BASE_AMOUNT);
    if (HasTex(3))
    {
        const float4 t = gT3.SampleLevel(sWrap, uv * P(OFX_BASE_TILE), 0);
        b = lerp(b, t.rgb, P(OFX_BASE_TEX));
        a *= lerp(1.0f, t.a, P(OFX_BASE_TEX));
    }
    const int m = (int)(P(OFX_BASE_BLEND) + 0.5f);
    float3 r = b;
    if (m == 1) r = c * b;
    else if (m == 2) r = 1.0f - (1.0f - c) * (1.0f - b);
    else if (m == 3) r = c + b;
    else if (m == 4) r = lerp(2.0f * c * b, 1.0f - 2.0f * (1.0f - c) * (1.0f - b), step(0.5f, c));
    return lerp(c, r, saturate(a));
}

float3 Vignette(float3 c, float2 uv)
{
    float2 q = (uv - 0.5f) * 2.0f;
    const float sx = lerp(1.0f, misc.z, P(OFX_VIG_ROUND));
    q.x *= sx;
    const float r = length(q) / length(float2(sx, 1.0f));            // the screen corner = 1
    const float f = smoothstep(P(OFX_VIG_RADIUS), P(OFX_VIG_RADIUS) + P(OFX_VIG_SOFT), r);
    return lerp(c, P3(OFX_VIG_R), f * P(OFX_VIG_INTENSITY));
}

float SunOcclusion()
{
    if (P(OFX_GLARE_OCCLUDE) < 0.5f) return 1.0f;
    static const float2 kO[5] = { float2(0, 0), float2(10, 0), float2(-10, 0), float2(0, 10), float2(0, -10) };
    float vis = 0.0f;
    [unroll] for (int i = 0; i < 5; i++)
    {
        const int2 q = clamp(int2(sun.xy * cam2.zw + kO[i]), int2(0, 0), int2(cam2.zw) - 1);
        vis += (gDepth.Load(int3(q, 0)) >= 0.99999f) ? 0.2f : 0.0f;   // sky at the sun's position = visible
    }
    return vis;
}

float3 Glare(float2 uv)
{
    if (sun.z <= 0.001f) return float3(0, 0, 0);
    const float2 asp = float2(misc.z, 1.0f);
    const float2 d = (uv - sun.xy) * asp;
    const float  r = length(d);
    const float  sz = max(P(OFX_GLARE_SIZE), 0.02f);
    const float  core = exp(-Sq(r / (sz * 0.12f)));
    const float  halo = 0.35f / (1.0f + Sq(r / (sz * 0.45f)));
    const float  streak = exp(-abs(d.y) / (sz * 0.025f)) * exp(-abs(d.x) / (sz * 1.6f))
                        + 0.4f * exp(-abs(d.x) / (sz * 0.025f)) * exp(-abs(d.y) / (sz * 1.2f));
    float ghost = 0.0f;
    const float2 axis = float2(0.5f, 0.5f) - sun.xy;
    [unroll] for (int k = 1; k <= 3; k++)                              // lens ghost rings along the line through the screen centre
    {
        const float2 gp = sun.xy + axis * (0.55f * (float)k);
        const float  gr = length((uv - gp) * asp);
        ghost += exp(-Sq((gr - sz * 0.18f * (float)k) / (sz * 0.06f))) * (0.25f / (float)k);
    }
    float dirt = 1.0f;
    if (HasTex(1)) dirt = lerp(1.0f, Luma(gT1.SampleLevel(sWrap, uv, 0).rgb) * 3.0f, P(OFX_GLARE_DIRT));
    return P3(OFX_GLARE_R) * sunCol.rgb * P(OFX_GLARE_INTENSITY) * sun.z * SunOcclusion()
         * (core + halo * dirt + streak * P(OFX_GLARE_STREAKS) + ghost);
}

float3 NoiseFx(float3 c, int2 px, float2 uv)
{
    const float  sz = max(P(OFX_NOISE_SCALE), 1.0f);
    const float  t = floor(misc.x * P(OFX_NOISE_SPEED));
    const int    ty = (int)(P(OFX_NOISE_TYPE) + 0.5f);
    const float2 gp = floor(float2(px) / sz);
    float3 n;
    if (ty == 0) n = Hash12(gp + t * 13.7f).xxx;
    else if (ty == 1) n = Hash32(gp + t * 13.7f);
    else if (ty == 2) n = (VNoise(float2(px) / (sz * 24.0f) + t * 0.37f) * 0.65f + VNoise(float2(px) / (sz * 8.0f) - t * 0.21f) * 0.35f).xxx;
    else n = HasTex(0) ? gT0.SampleLevel(sWrap, float2(px) / (256.0f * sz) + t * float2(0.13f, 0.07f), 0).rgb : float3(0.5f, 0.5f, 0.5f);
    const float a = P(OFX_NOISE_AMOUNT);
    const int   bm = (int)(P(OFX_NOISE_BLEND) + 0.5f);
    if (bm == 1) return c * (1.0f + (n - 0.5f) * 2.0f * a);
    if (bm == 2) return lerp(c, n, a);
    return c + (n - 0.5f) * 2.0f * a;
}

float3 Grain(float3 c, int2 px)
{
    const float  sz = max(P(OFX_GRAIN_SIZE), 1.0f);
    const float  t = floor(misc.x * P(OFX_GRAIN_SPEED));
    const float3 n3 = Hash32(floor(float2(px) / sz) + t * float2(37.1f, 17.3f));
    float3 n = lerp(n3.xxx, n3, P(OFX_GRAIN_COLOR));
    if (HasTex(0) && P(OFX_GRAIN_TEX) > 0.001f)
    {
        const float2 tuv = float2(px) / (256.0f * sz) + Hash12(float2(t, 1.7f)) * float2(1.0f, 0.37f);
        n = lerp(n, gT0.SampleLevel(sWrap, tuv, 0).rgb, P(OFX_GRAIN_TEX));
    }
    const float resp = lerp(1.0f, 1.0f - smoothstep(0.25f, 1.0f, Luma(c)), P(OFX_GRAIN_LUMA));   // grain lives in the darks
    return c + (n - 0.5f) * 2.0f * P(OFX_GRAIN_AMOUNT) * resp;
}

float4 FxPS(float4 sp : SV_POSITION) : SV_TARGET
{
    const int2   px = int2(sp.xy);
    const float2 uv = sp.xy / cam2.zw;
    const float3 orig = gScene.Load(int3(px, 0)).rgb;
    const float  w = P(OFX_WEIGHT) * ScopeMask(px);
    if (w <= 0.001f) return float4(orig, 1.0f);

    float3 c = Fetch(On(FX_DISTORT) ? Distort(uv) : uv);
    if (On(FX_GRADE))    c = Grade(c);
    if (On(FX_SEPIA))    c = lerp(c, Sepia(c), P(OFX_SEPIA_AMOUNT));
    if (On(FX_GRAY))     c = lerp(c, Luma(c).xxx, P(OFX_GRAY_AMOUNT));
    if (On(FX_INFRARED)) c = lerp(c, Infrared(c), P(OFX_IR_AMOUNT));
    if (On(FX_NIGHT))    c = lerp(c, NightVision(c, uv, px), P(OFX_NV_AMOUNT));
    if (On(FX_BASE))     c = BaseColor(c, uv);
    if (On(FX_VIGNETTE)) c = Vignette(c, uv);
    if (On(FX_GLARE))    c += Glare(uv);
    if (On(FX_NOISE))    c = NoiseFx(c, px, uv);
    if (On(FX_GRAIN))    c = Grain(c, px);
    return float4(lerp(orig, max(c, 0.0f), w), 1.0f);
}
)HLSL";

// "#define OFX_<name> <index>" for every parameter, generated from the same table as the C++ enum
static std::string FxDefines()
{
    std::string s;
    int i = 0;
#define X(n, d, lo, hi) s += "#define OFX_" #n " " + std::to_string(i++) + "\n";
    GHOST_OFX_PARAMS(X)
#undef X
        s += "#define OFX_VEC4S " + std::to_string(GHOST_VOL_PARAMS / 4) + "\n";
    return s;
}

static void InitOverlayFx(ID3D12Device* dev, GhostPost& t)
{
    t.fxReady = false;

    D3D12_DESCRIPTOR_RANGE range = {};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 6;                                  // depth, scene copy, 4 textures
    range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
    D3D12_ROOT_PARAMETER rp[2] = {};
    rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rp[0].Descriptor.ShaderRegister = 0;
    rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rp[1].DescriptorTable.NumDescriptorRanges = 1;
    rp[1].DescriptorTable.pDescriptorRanges = &range;
    rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_STATIC_SAMPLER_DESC samp[2] = { LinearClampSampler(), LinearClampSampler() };
    samp[1].AddressU = samp[1].AddressV = samp[1].AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    samp[1].ShaderRegister = 1;

    D3D12_ROOT_SIGNATURE_DESC rsd = {};
    rsd.NumParameters = 2;
    rsd.pParameters = rp;
    rsd.NumStaticSamplers = 2;
    rsd.pStaticSamplers = samp;
    ComPtr<ID3DBlob> blob, err;
    if (FAILED(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)) ||
        FAILED(dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&t.fxRootSig))))
        return;

    const std::string src = FxDefines() + kOverlayFxHLSL_A + kOverlayFxHLSL_B;
    ComPtr<ID3DBlob> vs, ps;
    if (!CompilePost(src.c_str(), "FxVS", "vs_5_1", &vs) || !CompilePost(src.c_str(), "FxPS", "ps_5_1", &ps))
    {
        OutputDebugStringA("[GhostX] Overlay FX shader failed to compile: Overlay Filter FX is disabled.\n");
        return;
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {};
    d.pRootSignature = t.fxRootSig.Get();
    d.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
    d.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
    d.InputLayout = { nullptr, 0 };
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.NumRenderTargets = 1;
    d.RTVFormats[0] = GHOST_DATA_FORMAT;
    d.SampleDesc.Count = 1;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = TRUE;
    d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.DepthStencilState.DepthEnable = FALSE;
    d.DSVFormat = DXGI_FORMAT_UNKNOWN;
    if (FAILED(dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&t.fxPso)))) return;

    D3D12_DESCRIPTOR_HEAP_DESC sh = {};
    sh.NumDescriptors = GHOST_MAX_SURFACES * GHOST_FX_MAX_PASSES * 6;
    sh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    sh.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(dev->CreateDescriptorHeap(&sh, IID_PPV_ARGS(&t.fxSrvHeap)))) return;
    t.fxSrvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    D3D12_HEAP_PROPERTIES hp = {};
    hp.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC rd = {};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = (UINT64)GHOST_FX_CB_STRIDE * GHOST_MAX_SURFACES * GHOST_FX_MAX_PASSES;
    rd.Height = 1; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
    rd.Format = DXGI_FORMAT_UNKNOWN;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&t.fxCB)))) return;
    D3D12_RANGE rr = { 0, 0 };
    if (FAILED(t.fxCB->Map(0, &rr, &t.fxCBMapped)) || !t.fxCBMapped) return;
    t.fxReady = true;
}

// ============================================================
//  Lens: depth of field (gather), camera motion blur (depth reprojection), sharpen (contrast adaptive)
// ============================================================
static const char* kLensHLSL = R"HLSL(
Texture2D<float>  gDepth : register(t0);
Texture2D<float4> gScene : register(t1);
SamplerState sClamp : register(s0);

cbuffer LensCB : register(b0)
{
    float4 cam;      // p00 p11 p02 p12
    float4 cam2;     // p22 p23 width height
    float4 dof;      // x focus distance, y blur px at full error, z max radius px, w taps
    float4 dof2;     // x in-focus range, y on, z near blur on, w noise offset
    float4 mb;       // x strength, y max px, z taps
    float4 shp;      // x amount, y radius px
    float4 eyeP;
    float4 rightP;
    float4 upP;
    float4 fwdP;
    row_major float4x4 prevVP;
};

float4 LensVS(uint vid : SV_VertexID) : SV_POSITION
{
    float2 c = float2((vid << 1) & 2, vid & 2);
    return float4(c * 2.0f - 1.0f, 0.0f, 1.0f);
}

float LinZ(int2 px)
{
    px = clamp(px, int2(0, 0), int2(cam2.zw) - 1);
    float d = gDepth.Load(int3(px, 0));
    return d >= 0.99999f ? 1e6f : cam2.y / (d - cam2.x);
}

float IGN(int2 px) { return frac(52.9829189f * frac(dot(float2(px) + dof2.w, float2(0.06711056f, 0.00583715f)))); }

// signed blur radius in pixels: + behind the focus, - in front of it
float Coc(float z)
{
    if (dof2.y < 0.5f) return 0.0f;
    const float dz = z - dof.x;
    if (dz < 0.0f && dof2.z < 0.5f) return 0.0f;
    const float outside = max(abs(dz) - dof2.x, 0.0f);
    const float c = min(outside / max(z, 0.1f) * dof.y, dof.z);
    return dz < 0.0f ? -c : c;
}

float4 DofPS(float4 sp : SV_POSITION) : SV_TARGET
{
    const int2 px = int2(sp.xy);
    const float3 c0 = gScene.Load(int3(px, 0)).rgb;
    const float z = LinZ(px);
    const float coc = Coc(z);
    const float cz = abs(coc);
    const float Rg = max(cz, dof2.z > 0.5f ? dof.z * 0.35f : 0.0f);      // in-focus pixels still gather a little: near objects bleed over them
    if (Rg < 0.75f) return float4(c0, 1.0f);

    const int n = clamp((int)(dof.w + 0.5f), 8, 48);
    const float ign = IGN(px);
    float3 acc = c0;
    float ws = 1.0f;
    [loop] for (int i = 0; i < n; i++)
    {
        const float a = (float)i * 2.39996323f + ign * 6.2831853f;
        const float r = sqrt(((float)i + 0.5f) / (float)n);
        const float d = r * Rg;
        const int2 q = clamp(px + int2(round(float2(cos(a), sin(a)) * d)), int2(0, 0), int2(cam2.zw) - 1);
        const float zq = LinZ(q);
        float w = saturate(abs(Coc(zq)) - d + 1.0f);                     // the sample's own blur disc reaches this pixel
        if (zq > z) w *= saturate(cz - d + 1.0f);                        // a farther sample only blends in if this pixel is blurred that far itself
        acc += gScene.Load(int3(q, 0)).rgb * w;
        ws += w;
    }
    return float4(acc / ws, 1.0f);
}

float2 Velocity(int2 px, float z)
{
    const float zz = min(z, 2000.0f);                                    // the sky only follows camera rotation
    const float2 ndc = float2(((float)px.x + 0.5f) / cam2.z * 2.0f - 1.0f, 1.0f - ((float)px.y + 0.5f) / cam2.w * 2.0f);
    const float3 P = float3((ndc.x - cam.z) / cam.x, (ndc.y - cam.w) / cam.y, 1.0f) * zz;
    const float3 W = eyeP.xyz + rightP.xyz * P.x + upP.xyz * P.y + fwdP.xyz * P.z;
    const float4 pc = mul(prevVP, float4(W, 1.0f));
    if (pc.w <= 1e-4f) return float2(0.0f, 0.0f);
    const float2 pn = pc.xy / pc.w;
    return ((float2(px) + 0.5f) / cam2.zw) - float2(pn.x * 0.5f + 0.5f, 0.5f - pn.y * 0.5f);
}

float4 MotionPS(float4 sp : SV_POSITION) : SV_TARGET
{
    const int2 px = int2(sp.xy);
    const float2 uv = sp.xy / cam2.zw;
    const float3 c0 = gScene.Load(int3(px, 0)).rgb;
    const float z = LinZ(px);
    float2 v = Velocity(px, z) * mb.x;
    float len = length(v * cam2.zw);
    if (len > mb.y) { v *= mb.y / len; len = mb.y; }
    if (len < 0.75f) return float4(c0, 1.0f);

    const int n = clamp((int)(mb.z + 0.5f), 4, 24);
    const float ign = IGN(px);
    float3 acc = c0;
    float ws = 1.0f;
    [loop] for (int i = 0; i < n; i++)
    {
        const float t = ((float)i + ign) / (float)n - 0.5f;
        const int2 q = clamp(int2((uv + v * t) * cam2.zw), int2(0, 0), int2(cam2.zw) - 1);
        const float zq = LinZ(q);
        const float w = saturate(1.0f - max(z - zq, 0.0f) / (0.3f * z + 0.5f));   // much closer samples don't smear over this pixel
        acc += gScene.Load(int3(q, 0)).rgb * w;
        ws += w;
    }
    return float4(acc / ws, 1.0f);
}

float4 SharpPS(float4 sp : SV_POSITION) : SV_TARGET
{
    const float2 uv = sp.xy / cam2.zw;
    const float2 o = shp.y / cam2.zw;
    const float3 c  = gScene.Load(int3(int2(sp.xy), 0)).rgb;
    const float3 up = gScene.SampleLevel(sClamp, uv + float2(0.0f, -o.y), 0).rgb;
    const float3 dn = gScene.SampleLevel(sClamp, uv + float2(0.0f,  o.y), 0).rgb;
    const float3 lf = gScene.SampleLevel(sClamp, uv + float2(-o.x, 0.0f), 0).rgb;
    const float3 rt = gScene.SampleLevel(sClamp, uv + float2( o.x, 0.0f), 0).rgb;
    const float3 mn = min(c, min(min(up, dn), min(lf, rt)));
    const float3 mx = max(c, max(max(up, dn), max(lf, rt)));
    const float3 amp = sqrt(saturate(min(mn, 1.0f - mx) / max(mx, 1e-3f)));      // less on edges that are already contrasty or HDR-bright
    const float3 wgt = amp * lerp(-0.125f, -0.2f, saturate(shp.x));
    const float3 res = (c + (up + dn + lf + rt) * wgt) / (1.0f + 4.0f * wgt);
    return float4(max(lerp(c, res, saturate(shp.x * 1.5f)), 0.0f), 1.0f);
}
)HLSL";

static void InitLens(ID3D12Device* dev, GhostPost& t)
{
    t.lensReady = false;
    D3D12_DESCRIPTOR_RANGE range = {};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 2;                                 // depth, scene copy
    range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
    D3D12_ROOT_PARAMETER rp[2] = {};
    rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rp[0].DescriptorTable.NumDescriptorRanges = 1;
    rp[0].DescriptorTable.pDescriptorRanges = &range;
    rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    rp[1].Constants.ShaderRegister = 0;
    rp[1].Constants.Num32BitValues = 56;
    rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC samp = LinearClampSampler();
    D3D12_ROOT_SIGNATURE_DESC rsd = {};
    rsd.NumParameters = 2; rsd.pParameters = rp; rsd.NumStaticSamplers = 1; rsd.pStaticSamplers = &samp;
    ComPtr<ID3DBlob> blob, err;
    if (FAILED(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)) ||
        FAILED(dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&t.lensRootSig))))
        return;

    ComPtr<ID3DBlob> vs, p1, p2, p3;
    if (!CompilePost(kLensHLSL, "LensVS", "vs_5_1", &vs) || !CompilePost(kLensHLSL, "DofPS", "ps_5_1", &p1) ||
        !CompilePost(kLensHLSL, "MotionPS", "ps_5_1", &p2) || !CompilePost(kLensHLSL, "SharpPS", "ps_5_1", &p3))
    {
        OutputDebugStringA("[GhostX] Lens shader failed to compile: depth of field / motion blur / sharpen are disabled.\n");
        return;
    }
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {};
    d.pRootSignature = t.lensRootSig.Get();
    d.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
    d.InputLayout = { nullptr, 0 };
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.NumRenderTargets = 1;
    d.RTVFormats[0] = GHOST_DATA_FORMAT;
    d.SampleDesc.Count = 1;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = TRUE;
    d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.DepthStencilState.DepthEnable = FALSE;
    d.DSVFormat = DXGI_FORMAT_UNKNOWN;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC a = d, b = d, c = d;
    a.PS = { p1->GetBufferPointer(), p1->GetBufferSize() };
    b.PS = { p2->GetBufferPointer(), p2->GetBufferSize() };
    c.PS = { p3->GetBufferPointer(), p3->GetBufferSize() };
    if (FAILED(dev->CreateGraphicsPipelineState(&a, IID_PPV_ARGS(&t.lensDofPso))) ||
        FAILED(dev->CreateGraphicsPipelineState(&b, IID_PPV_ARGS(&t.lensMbPso))) ||
        FAILED(dev->CreateGraphicsPipelineState(&c, IID_PPV_ARGS(&t.lensSharpPso))))
        return;

    D3D12_DESCRIPTOR_HEAP_DESC sh = {};
    sh.NumDescriptors = GHOST_MAX_SURFACES * 2;
    sh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    sh.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(dev->CreateDescriptorHeap(&sh, IID_PPV_ARGS(&t.lensSrvHeap)))) return;
    t.lensSrvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    t.lensReady = true;
}

// ============================================================
//  Auto exposure: a single pixel measures the scene (16x16 grid, centre weighted, log average) and adapts over time
// ============================================================
static const char* kAeHLSL = R"HLSL(
Texture2D<float4> gHdr  : register(t0);
Texture2D<float>  gPrev : register(t1);
SamplerState sLin : register(s0);
cbuffer AeCB : register(b0)
{
    float4 a;       // x min EV, y max EV, z key, w reset (1 = jump straight to the target)
    float4 b;       // x speed when brightening, y speed when darkening, z dt
};

float4 AeVS(uint vid : SV_VertexID) : SV_POSITION
{
    float2 c = float2((vid << 1) & 2, vid & 2);
    return float4(c * 2.0f - 1.0f, 0.0f, 1.0f);
}

float AePS(float4 pos : SV_POSITION) : SV_TARGET
{
    float sum = 0.0f, wsum = 0.0f;
    [loop] for (int y = 0; y < 16; y++)
        [loop] for (int x = 0; x < 16; x++)
        {
            const float2 uv = (float2((float)x, (float)y) + 0.5f) / 16.0f;
            const float3 lin = pow(max(gHdr.SampleLevel(sLin, uv, 0).rgb, 0.0f), 2.2f);
            const float lum = dot(lin, float3(0.2126f, 0.7152f, 0.0722f));
            const float2 q = uv - 0.5f;
            const float w = exp(-dot(q, q) * 6.0f);
            sum += log2(max(lum, 1e-4f)) * w;
            wsum += w;
        }
    const float target = clamp(log2(a.z) - sum / wsum, a.x, a.y);        // the exposure (in stops) that brings the average to the key
    if (a.w > 0.5f) return target;
    const float prev = gPrev.Load(int3(0, 0, 0));
    const float speed = target < prev ? b.y : b.x;
    return prev + (target - prev) * (1.0f - exp(-b.z * speed));
}
)HLSL";

static void InitAutoExposure(ID3D12Device* dev, GhostPost& t)
{
    t.aeReady = false;
    D3D12_DESCRIPTOR_RANGE rg[2] = {};
    D3D12_ROOT_PARAMETER rp[3] = {};
    for (int i = 0; i < 2; i++)
    {
        rg[i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        rg[i].NumDescriptors = 1;
        rg[i].BaseShaderRegister = (UINT)i;
        rg[i].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
        rp[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rp[i].DescriptorTable.NumDescriptorRanges = 1;
        rp[i].DescriptorTable.pDescriptorRanges = &rg[i];
        rp[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    }
    rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    rp[2].Constants.ShaderRegister = 0;
    rp[2].Constants.Num32BitValues = 8;
    rp[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC samp = LinearClampSampler();
    D3D12_ROOT_SIGNATURE_DESC rsd = {};
    rsd.NumParameters = 3; rsd.pParameters = rp; rsd.NumStaticSamplers = 1; rsd.pStaticSamplers = &samp;
    ComPtr<ID3DBlob> blob, err;
    if (FAILED(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)) ||
        FAILED(dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&t.aeRootSig))))
        return;
    ComPtr<ID3DBlob> vs, ps;
    if (!CompilePost(kAeHLSL, "AeVS", "vs_5_1", &vs) || !CompilePost(kAeHLSL, "AePS", "ps_5_1", &ps))
    {
        OutputDebugStringA("[GhostX] Auto exposure shader failed to compile: auto exposure is disabled.\n");
        return;
    }
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {};
    d.pRootSignature = t.aeRootSig.Get();
    d.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
    d.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
    d.InputLayout = { nullptr, 0 };
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.NumRenderTargets = 1;
    d.RTVFormats[0] = DXGI_FORMAT_R32_FLOAT;
    d.SampleDesc.Count = 1;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = TRUE;
    d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.DepthStencilState.DepthEnable = FALSE;
    d.DSVFormat = DXGI_FORMAT_UNKNOWN;
    if (FAILED(dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&t.aePso)))) return;
    t.aeReady = true;
}

 
// ============================================================
//  Lifecycle
// ============================================================
GhostResult GhostPost_Init(IGhostRHI* rhi, GhostPost& t)
{
    t.ready = false;
    ID3D12Device* dev = rhi ? rhi->GetDevice() : nullptr;
    if (!dev) return GHOST_FAIL;

    D3D12_STATIC_SAMPLER_DESC samp = LinearClampSampler();

    // ---- tone map root signature: table of 2 SRVs (hdr, bloom mip 0) + 8 constants + sampler ----
    {
        D3D12_DESCRIPTOR_RANGE range = {};
        range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        range.NumDescriptors = 2;
        range.BaseShaderRegister = 0;
        range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

        D3D12_ROOT_PARAMETER rp[3] = {};
        rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rp[0].DescriptorTable.NumDescriptorRanges = 1;
        rp[0].DescriptorTable.pDescriptorRanges = &range;
        rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        rp[1].Constants.ShaderRegister = 0;
        rp[1].Constants.Num32BitValues = 12;
        rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_DESCRIPTOR_RANGE exr = {};                           // t2: the auto exposure value
        exr.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        exr.NumDescriptors = 1;
        exr.BaseShaderRegister = 2;
        exr.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
        rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rp[2].DescriptorTable.NumDescriptorRanges = 1;
        rp[2].DescriptorTable.pDescriptorRanges = &exr;
        rp[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;


        D3D12_ROOT_SIGNATURE_DESC rsd = {};
        rsd.NumParameters = 3;
        rsd.pParameters = rp;
        rsd.NumStaticSamplers = 1;
        rsd.pStaticSamplers = &samp;
        ComPtr<ID3DBlob> blob, err;
        if (FAILED(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)) ||
            FAILED(dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&t.rootSig))))
            return GHOST_FAIL;
    }
    // ---- bloom root signature: t0 source, 8 constants, t1 exposure + sampler ----
    {
        D3D12_DESCRIPTOR_RANGE range = {};
        range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        range.NumDescriptors = 1;
        range.BaseShaderRegister = 0;               // t0: source image
        range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

        D3D12_DESCRIPTOR_RANGE exr = range;
        exr.BaseShaderRegister = 1;                 // t1: auto exposure

        D3D12_ROOT_PARAMETER rp[3] = {};
        rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rp[0].DescriptorTable.NumDescriptorRanges = 1;
        rp[0].DescriptorTable.pDescriptorRanges = &range;
        rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        rp[1].Constants.ShaderRegister = 0;
        rp[1].Constants.Num32BitValues = 8;
        rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rp[2].DescriptorTable.NumDescriptorRanges = 1;
        rp[2].DescriptorTable.pDescriptorRanges = &exr;
        rp[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_ROOT_SIGNATURE_DESC rsd = {};
        rsd.NumParameters = 3;
        rsd.pParameters = rp;
        rsd.NumStaticSamplers = 1;
        rsd.pStaticSamplers = &samp;
        ComPtr<ID3DBlob> blob, err;
        if (FAILED(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)) ||
            FAILED(dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&t.bloomRootSig))))
            return GHOST_FAIL;
    }

    // ---- shaders ----
    ComPtr<ID3DBlob> tmVS, tmPS, bVS, bPre, bDown, bUp;
    if (!CompilePost(kTonemapHLSL, "TmVS", "vs_5_1", &tmVS) || !CompilePost(kTonemapHLSL, "TmPS", "ps_5_1", &tmPS) ||
        !CompilePost(kBloomHLSL, "BloomVS", "vs_5_1", &bVS) || !CompilePost(kBloomHLSL, "BloomPrefilterPS", "ps_5_1", &bPre) ||
        !CompilePost(kBloomHLSL, "BloomDownPS", "ps_5_1", &bDown) || !CompilePost(kBloomHLSL, "BloomUpPS", "ps_5_1", &bUp))
        return GHOST_FAIL;

    // ---- PSOs ----
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {};
    d.InputLayout = { nullptr, 0 };
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.NumRenderTargets = 1;
    d.SampleDesc.Count = 1;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = TRUE;
    d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.DepthStencilState.DepthEnable = FALSE;
    d.DSVFormat = DXGI_FORMAT_UNKNOWN;

    D3D12_GRAPHICS_PIPELINE_STATE_DESC tm = d;                         // HDR (+ bloom) -> backbuffer / offscreen
    tm.pRootSignature = t.rootSig.Get();
    tm.VS = { tmVS->GetBufferPointer(), tmVS->GetBufferSize() };
    tm.PS = { tmPS->GetBufferPointer(), tmPS->GetBufferSize() };
    tm.RTVFormats[0] = GhostFmt().display;
    if (FAILED(dev->CreateGraphicsPipelineState(&tm, IID_PPV_ARGS(&t.tonemapPso)))) return GHOST_FAIL;

    D3D12_GRAPHICS_PIPELINE_STATE_DESC bl = d;                         // bloom chain targets are float
    bl.pRootSignature = t.bloomRootSig.Get();
    bl.VS = { bVS->GetBufferPointer(), bVS->GetBufferSize() };
    bl.RTVFormats[0] = GHOST_DATA_FORMAT;

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pre = bl;
    pre.PS = { bPre->GetBufferPointer(), bPre->GetBufferSize() };
    D3D12_GRAPHICS_PIPELINE_STATE_DESC dn = bl;
    dn.PS = { bDown->GetBufferPointer(), bDown->GetBufferSize() };
    D3D12_GRAPHICS_PIPELINE_STATE_DESC up = bl;                        // lerp(destination, source, blend factor) = the scatter control
    up.PS = { bUp->GetBufferPointer(), bUp->GetBufferSize() };
    {
        D3D12_RENDER_TARGET_BLEND_DESC& b = up.BlendState.RenderTarget[0];
        b.BlendEnable = TRUE;
        b.SrcBlend = D3D12_BLEND_BLEND_FACTOR;      b.DestBlend = D3D12_BLEND_INV_BLEND_FACTOR;   b.BlendOp = D3D12_BLEND_OP_ADD;
        b.SrcBlendAlpha = D3D12_BLEND_ONE;          b.DestBlendAlpha = D3D12_BLEND_ZERO;          b.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        b.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    }
    if (FAILED(dev->CreateGraphicsPipelineState(&pre, IID_PPV_ARGS(&t.bloomPrefilterPso))) ||
        FAILED(dev->CreateGraphicsPipelineState(&dn, IID_PPV_ARGS(&t.bloomDownPso))) ||
        FAILED(dev->CreateGraphicsPipelineState(&up, IID_PPV_ARGS(&t.bloomUpPso))))
        return GHOST_FAIL;

    // ---- heaps: per surface [hdr, bloom mip 0..5] ----
    D3D12_DESCRIPTOR_HEAP_DESC rh = {};
    rh.NumDescriptors = GHOST_MAX_SURFACES * GHOST_POST_SRV_STRIDE + GHOST_MAX_SURFACES * 2;
    rh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    D3D12_DESCRIPTOR_HEAP_DESC sh = {};
    sh.NumDescriptors = GHOST_MAX_SURFACES * GHOST_POST_SRV_STRIDE + GHOST_MAX_SURFACES * 2;
    sh.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    sh.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(dev->CreateDescriptorHeap(&rh, IID_PPV_ARGS(&t.rtvHeap))) ||
        FAILED(dev->CreateDescriptorHeap(&sh, IID_PPV_ARGS(&t.srvHeap))))
        return GHOST_FAIL;
    t.rtvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    t.srvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    {   // exposure slots: null descriptors until a surface creates its 1x1 targets (tone map and bloom always bind them)
        D3D12_SHADER_RESOURCE_VIEW_DESC nd = {};
        nd.Format = DXGI_FORMAT_R32_FLOAT;
        nd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        nd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        nd.Texture2D.MipLevels = 1;
        for (unsigned int i = 0; i < (unsigned int)GHOST_MAX_SURFACES * 2u; i++)
            dev->CreateShaderResourceView(nullptr, &nd, PostHandle(t.srvHeap.Get(), (unsigned int)GHOST_MAX_SURFACES * GHOST_POST_SRV_STRIDE + i, t.srvInc));
    }
    InitSsao(dev, t);                                          // optional: a failure only disables SSAO
    InitSsr(dev, t);                                           // optional: a failure only disables SSR
    InitSsgi(dev, t);                                          // optional: a failure only disables SSGI
    InitOverlayFx(dev, t);                                     // optional: a failure only disables Overlay Filter FX
    InitLens(dev, t);                                          // optional: a failure only disables DOF / motion blur / sharpen
    InitAutoExposure(dev, t);                                  // optional: a failure only disables auto exposure
    t.ready = true;
    return GHOST_OK;
}

void GhostPost_Release(GhostPost& t, int id)
{
    if (id < 0 || id >= GHOST_MAX_SURFACES) return;
    t.hdr[id].Reset();
    t.bloom[id].Reset();
    t.w[id] = t.h[id] = 0;
    t.bloomW[id] = t.bloomH[id] = t.bloomLevels[id] = 0;
    t.bloomValid[id] = false;
    t.fogCopy[id].Reset();
    t.ssaoA[id].Reset(); t.ssaoB[id].Reset();
    t.ssaoW[id] = t.ssaoH[id] = 0;
    t.ssrColor[id].Reset(); t.ssrDepth[id].Reset();
    t.ssrW[id] = t.ssrH[id] = 0;
    t.ssrHave[id] = false;
    for (int k = 0; k < 2; k++) { t.ssgiT[k][id].Reset(); t.ssgiBlur[k][id].Reset(); }
    t.ssgiW[id] = t.ssgiH[id] = 0;
    t.ssgiHave[id] = false;
    t.aeTex[0][id].Reset(); t.aeTex[1][id].Reset(); t.aeRead[id] = 0; t.aeHave[id] = false;
    t.lensHave[id] = false;
}

void GhostPost_Shutdown(GhostPost& t)
{
    for (int i = 0; i < GHOST_MAX_SURFACES; i++) GhostPost_Release(t, i);
    t.tonemapPso.Reset();
    t.bloomPrefilterPso.Reset();
    t.bloomDownPso.Reset();
    t.bloomUpPso.Reset();
    t.rootSig.Reset();
    t.bloomRootSig.Reset();
    t.rtvHeap.Reset();
    t.srvHeap.Reset();
    if (t.fxCB && t.fxCBMapped) t.fxCB->Unmap(0, nullptr);
    t.fxCBMapped = nullptr;
    t.fxCB.Reset(); t.fxPso.Reset(); t.fxRootSig.Reset(); t.fxSrvHeap.Reset();
    t.fxReady = false;
    t.lensDofPso.Reset(); t.lensMbPso.Reset(); t.lensSharpPso.Reset(); t.lensRootSig.Reset(); t.lensSrvHeap.Reset(); t.lensReady = false;
    t.aePso.Reset(); t.aeRootSig.Reset(); t.aeReady = false;
    t.ready = false;
    t.ssaoPso.Reset(); t.ssaoBlurPso.Reset(); t.ssaoCompPso.Reset();
    t.ssaoRootSig.Reset(); t.ssaoRtvHeap.Reset(); t.ssaoSrvHeap.Reset();
    t.ssaoReady = false;
    t.ssrDepthPso.Reset(); t.ssrRootSig.Reset(); t.ssrRtvHeap.Reset(); t.ssrSrvHeap.Reset();
    t.ssrReady = false;
    t.ssgiGatherPso.Reset(); t.ssgiBlurPso.Reset(); t.ssgiCompPso.Reset();
    t.ssgiRootSig.Reset(); t.ssgiRtvHeap.Reset(); t.ssgiSrvHeap.Reset();
    t.ssgiReady = false;

}

GhostResult GhostPost_Ensure(IGhostRHI* rhi, GhostPost& t, int id, unsigned int w, unsigned int h)
{
    if (!t.ready || id < 0 || id >= GHOST_MAX_SURFACES || w == 0 || h == 0) return GHOST_FAIL;
    if (t.hdr[id] && t.bloom[id] && t.w[id] == w && t.h[id] == h) return GHOST_OK;

    ID3D12Device* dev = rhi->GetDevice();
    GhostPost_Release(t, id);                                 // the GPU is idle between frames

    D3D12_HEAP_PROPERTIES hp = {};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd = {};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = w;
    rd.Height = h;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = GHOST_DATA_FORMAT;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

    const unsigned int base = (unsigned int)id * GHOST_POST_SRV_STRIDE;

    ComPtr<ID3D12Resource> r;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&r))))
        return GHOST_FAIL;

    D3D12_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = GHOST_DATA_FORMAT;
    sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sv.Texture2D.MipLevels = 1;
    dev->CreateRenderTargetView(r.Get(), nullptr, PostHandle(t.rtvHeap.Get(), base, t.rtvInc));
    dev->CreateShaderResourceView(r.Get(), &sv, PostHandle(t.srvHeap.Get(), base, t.srvInc));

    // ---- bloom chain: half resolution, smallest mip stays at least 4 pixels ----
    const unsigned int bw = (w / 2) ? (w / 2) : 1u, bh = (h / 2) ? (h / 2) : 1u;
    const unsigned int mn = bw < bh ? bw : bh;
    unsigned int levels = 1;
    while (levels < GHOST_BLOOM_MAX_MIPS && (mn >> levels) >= 4) levels++;

    rd.Width = bw;
    rd.Height = bh;
    rd.MipLevels = (UINT16)levels;
    ComPtr<ID3D12Resource> bc;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&bc))))
        return GHOST_FAIL;

    for (unsigned int m = 0; m < levels; m++)
    {
        D3D12_RENDER_TARGET_VIEW_DESC rv = {};
        rv.Format = GHOST_DATA_FORMAT;
        rv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        rv.Texture2D.MipSlice = m;
        dev->CreateRenderTargetView(bc.Get(), &rv, PostHandle(t.rtvHeap.Get(), base + 1 + m, t.rtvInc));

        D3D12_SHADER_RESOURCE_VIEW_DESC bv = sv;
        bv.Texture2D.MostDetailedMip = m;
        bv.Texture2D.MipLevels = 1;
        dev->CreateShaderResourceView(bc.Get(), &bv, PostHandle(t.srvHeap.Get(), base + 1 + m, t.srvInc));
    }
    if (t.aeReady)                                            // auto exposure: two 1x1 R32F targets (ping-pong)
    {
        D3D12_RESOURCE_DESC ad = rd;
        ad.Width = 1; ad.Height = 1; ad.MipLevels = 1; ad.Format = DXGI_FORMAT_R32_FLOAT;
        for (int k = 0; k < 2; k++)
        {
            if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &ad,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&t.aeTex[k][id])))) {
                t.aeTex[k][id].Reset(); continue;
            }
            dev->CreateRenderTargetView(t.aeTex[k][id].Get(), nullptr, PostHandle(t.rtvHeap.Get(), AeSlot(id, k), t.rtvInc));
            D3D12_SHADER_RESOURCE_VIEW_DESC ev = {};
            ev.Format = DXGI_FORMAT_R32_FLOAT;
            ev.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            ev.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            ev.Texture2D.MipLevels = 1;
            dev->CreateShaderResourceView(t.aeTex[k][id].Get(), &ev, PostHandle(t.srvHeap.Get(), AeSlot(id, k), t.srvInc));
        }
    }
    t.hdr[id] = r;
    t.bloom[id] = bc;
    t.w[id] = w;
    t.h[id] = h;
    t.bloomW[id] = bw;
    t.bloomH[id] = bh;
    t.bloomLevels[id] = levels;
    t.bloomValid[id] = false;
    return GHOST_OK;
}

ID3D12Resource* GhostPost_Resource(GhostPost& t, int id)
{
    return (id >= 0 && id < GHOST_MAX_SURFACES) ? t.hdr[id].Get() : nullptr;
}

D3D12_CPU_DESCRIPTOR_HANDLE GhostPost_RTV(GhostPost& t, int id)
{
    return PostHandle(t.rtvHeap.Get(), (unsigned int)id * GHOST_POST_SRV_STRIDE, t.rtvInc);
}

void GhostPost_ToRT(IGhostRHI* rhi, GhostPost& t, int id)
{
    if (id < 0 || id >= GHOST_MAX_SURFACES || !t.hdr[id]) return;
    D3D12_RESOURCE_BARRIER b = PostTrans(t.hdr[id].Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    rhi->GetCmdList()->ResourceBarrier(1, &b);
}

void GhostPost_ToSRV(IGhostRHI* rhi, GhostPost& t, int id)
{
    if (id < 0 || id >= GHOST_MAX_SURFACES || !t.hdr[id]) return;
    D3D12_RESOURCE_BARRIER b = PostTrans(t.hdr[id].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    rhi->GetCmdList()->ResourceBarrier(1, &b);
}

void GhostPost_BeginScene(IGhostRHI* rhi, GhostPipeline* p, GhostPost& t, int id, const GhostColor* clear,
    D3D12_CPU_DESCRIPTOR_HANDLE dsv, unsigned int w, unsigned int h)
{
    if (id < 0 || id >= GHOST_MAX_SURFACES || !t.hdr[id]) return;
    auto* cmd = rhi->GetCmdList();
    GhostPost_ToRT(rhi, t, id);

    D3D12_CPU_DESCRIPTOR_HANDLE rtv = GhostPost_RTV(t, id);
    const float c[4] = { clear->r, clear->g, clear->b, clear->a };
    cmd->ClearRenderTargetView(rtv, c, 0, nullptr);
    cmd->OMSetRenderTargets(1, &rtv, FALSE, &dsv);

    D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f };
    D3D12_RECT sc = { 0, 0, (LONG)w, (LONG)h };
    cmd->RSSetViewports(1, &vp);
    cmd->RSSetScissorRects(1, &sc);

    p->rtvOverride = rtv;
    p->rtvOverrideActive = true;
}

void GhostPost_EndScene(IGhostRHI* rhi, GhostPipeline* p, GhostPost& t, int id)
{
    p->rtvOverrideActive = false;
    GhostPost_ToSRV(rhi, t, id);
}

// ============================================================
//  Bloom
// ============================================================
bool GhostPost_Bloom(IGhostRHI* rhi, GhostPost& t, int id, unsigned int w, unsigned int h, const GhostPostSettings& s)
{
    (void)w; (void)h;
    if (id >= 0 && id < GHOST_MAX_SURFACES) t.bloomValid[id] = false;
    if (!t.ready || id < 0 || id >= GHOST_MAX_SURFACES || !s.bloomEnabled || s.bloomIntensity <= 0.0f ||
        !t.hdr[id] || !t.bloom[id]) return false;

    unsigned int levels = t.bloomLevels[id];
    if (levels > (unsigned int)s.bloomMips) levels = (unsigned int)s.bloomMips;
    if (levels < 2) return false;

    auto* cmd = rhi->GetCmdList();
    ID3D12Resource* chain = t.bloom[id].Get();
    const unsigned int base = (unsigned int)id * GHOST_POST_SRV_STRIDE;
    const unsigned int bw = t.bloomW[id], bh = t.bloomH[id];
    auto mipW = [&](unsigned int m) { unsigned int v = bw >> m; return v ? v : 1u; };
    auto mipH = [&](unsigned int m) { unsigned int v = bh >> m; return v ? v : 1u; };

    const float thr = s.bloomThreshold;
    const float knee = thr * s.bloomKnee;
    const float exposure = exp2f(s.exposureEV);
    const float blendF[4] = { s.bloomScatter, s.bloomScatter, s.bloomScatter, s.bloomScatter };

    ID3D12DescriptorHeap* heaps[] = { t.srvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetGraphicsRootSignature(t.bloomRootSig.Get());
    const float aeOn = (s.autoExposure && t.aeReady && t.aeHave[id]) ? 1.0f : 0.0f;
    D3D12_GPU_DESCRIPTOR_HANDLE exh = t.srvHeap->GetGPUDescriptorHandleForHeapStart();
    exh.ptr += (UINT64)AeSlot(id, t.aeRead[id]) * t.srvInc;
    cmd->SetGraphicsRootDescriptorTable(2, exh);
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // one full-screen pass: srcSlot = 0 (the HDR scene) or 1 + mip, dstMip = bloom mip written
    auto pass = [&](ID3D12PipelineState* pso, unsigned int srcSlot, float srcW, float srcH, unsigned int dstMip, bool blend)
        {
            D3D12_RESOURCE_BARRIER b = PostTransSub(chain, dstMip, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
            cmd->ResourceBarrier(1, &b);

            D3D12_CPU_DESCRIPTOR_HANDLE rtv = PostHandle(t.rtvHeap.Get(), base + 1 + dstMip, t.rtvInc);
            cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);

            const unsigned int dw = mipW(dstMip), dh = mipH(dstMip);
            D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)dw, (float)dh, 0.0f, 1.0f };
            D3D12_RECT sc = { 0, 0, (LONG)dw, (LONG)dh };
            cmd->RSSetViewports(1, &vp);
            cmd->RSSetScissorRects(1, &sc);

            cmd->SetPipelineState(pso);
            D3D12_GPU_DESCRIPTOR_HANDLE g = t.srvHeap->GetGPUDescriptorHandleForHeapStart();
            g.ptr += (UINT64)(base + srcSlot) * t.srvInc;
            cmd->SetGraphicsRootDescriptorTable(0, g);

            const float k[8] = { 1.0f / srcW, 1.0f / srcH, thr, knee, exposure, aeOn, 0.0f, 0.0f };
            cmd->SetGraphicsRoot32BitConstants(1, 8, k, 0);
            if (blend) cmd->OMSetBlendFactor(blendF);
            cmd->DrawInstanced(3, 1, 0, 0);

            b = PostTransSub(chain, dstMip, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            cmd->ResourceBarrier(1, &b);
        };

    pass(t.bloomPrefilterPso.Get(), 0, (float)t.w[id], (float)t.h[id], 0, false);                    // HDR -> mip 0 (threshold)
    for (unsigned int m = 1; m < levels; m++)                                                         // down
        pass(t.bloomDownPso.Get(), 1 + (m - 1), (float)mipW(m - 1), (float)mipH(m - 1), m, false);
    for (int m = (int)levels - 2; m >= 0; m--)                                                        // up, blended into the level above
        pass(t.bloomUpPso.Get(), 1 + (unsigned int)(m + 1), (float)mipW((unsigned int)m + 1), (float)mipH((unsigned int)m + 1), (unsigned int)m, true);

    t.bloomValid[id] = true;
    return true;
}

// ============================================================
//  Tone map (+ bloom composite)
// ============================================================
void GhostPost_Tonemap(IGhostRHI* rhi, GhostPost& t, int id, D3D12_CPU_DESCRIPTOR_HANDLE dest,
    unsigned int w, unsigned int h, const GhostPostSettings& s)
{
    if (!t.ready || id < 0 || id >= GHOST_MAX_SURFACES || !t.hdr[id]) return;
    auto* cmd = rhi->GetCmdList();

    cmd->OMSetRenderTargets(1, &dest, FALSE, nullptr);
    D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f };
    D3D12_RECT sc = { 0, 0, (LONG)w, (LONG)h };
    cmd->RSSetViewports(1, &vp);
    cmd->RSSetScissorRects(1, &sc);

    ID3D12DescriptorHeap* heaps[] = { t.srvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetPipelineState(t.tonemapPso.Get());
    cmd->SetGraphicsRootSignature(t.rootSig.Get());

    D3D12_GPU_DESCRIPTOR_HANDLE tbl = t.srvHeap->GetGPUDescriptorHandleForHeapStart();
    tbl.ptr += (UINT64)((unsigned int)id * GHOST_POST_SRV_STRIDE) * t.srvInc;      // [hdr, bloom mip 0]
    cmd->SetGraphicsRootDescriptorTable(0, tbl);
    D3D12_GPU_DESCRIPTOR_HANDLE exh = t.srvHeap->GetGPUDescriptorHandleForHeapStart();
    exh.ptr += (UINT64)AeSlot(id, t.aeRead[id]) * t.srvInc;
    cmd->SetGraphicsRootDescriptorTable(2, exh);
    const float bi = s.bloomIntensity;
    const GhostFormats& F = GhostFmt();
    const float k[12] = { exp2f(s.exposureEV), (float)s.toneMode, s.whitePoint, t.bloomValid[id] ? 1.0f : 0.0f,
                          s.bloomTint[0] * bi, s.bloomTint[1] * bi, s.bloomTint[2] * bi, (float)(int)F.mode,
            F.paperWhite, F.peakNits, (s.autoExposure && t.aeReady && t.aeHave[id]) ? 1.0f : 0.0f, 0.0f };
    cmd->SetGraphicsRoot32BitConstants(1, 12, k, 0);

    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd->DrawInstanced(3, 1, 0, 0);
}

static GhostResult EnsureFogCopy(IGhostRHI* rhi, GhostPost& t, int id, unsigned int w, unsigned int h)
{
    if (t.fogCopy[id])
    {
        const D3D12_RESOURCE_DESC d = t.fogCopy[id]->GetDesc();
        if (d.Width == w && d.Height == h) return GHOST_OK;
    }
    t.fogCopy[id].Reset();                                    // the GPU is idle between frames
    D3D12_HEAP_PROPERTIES hp = {};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd = {};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = w;
    rd.Height = h;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = GHOST_DATA_FORMAT;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    return FAILED(rhi->GetDevice()->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&t.fogCopy[id]))) ? GHOST_FAIL : GHOST_OK;
}

void GhostPost_Fog(IGhostRHI* rhi, GhostPipeline* p, GhostPost& t, int id, ID3D12Resource* color,
    D3D12_CPU_DESCRIPTOR_HANDLE colorRTV, ID3D12Resource* depth, unsigned int w, unsigned int h)
{
    if (!t.ready || !p || !p->fogPso || !color || !depth || id < 0 || id >= GHOST_MAX_SURFACES) return;
    if (EnsureFogCopy(rhi, t, id, w, h) != GHOST_OK) return;
    auto* cmd = rhi->GetCmdList();
    ID3D12Resource* cp = t.fogCopy[id].Get();

    D3D12_RESOURCE_BARRIER b[2];
    b[0] = PostTrans(color, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
    b[1] = PostTrans(cp, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    cmd->ResourceBarrier(2, b);
    cmd->CopyResource(cp, color);
    b[0] = PostTrans(color, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    b[1] = PostTrans(cp, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    cmd->ResourceBarrier(2, b);

    GhostDrawFog(rhi, p, cp, depth, colorRTV, w, h);
}

static GhostResult EnsureSsaoTargets(IGhostRHI* rhi, GhostPost& t, int id, unsigned int aw, unsigned int ah)
{
    if (t.ssaoA[id] && t.ssaoB[id] && t.ssaoW[id] == aw && t.ssaoH[id] == ah) return GHOST_OK;
    ID3D12Device* dev = rhi->GetDevice();
    t.ssaoA[id].Reset();                                      // the GPU is idle between frames
    t.ssaoB[id].Reset();

    D3D12_HEAP_PROPERTIES hp = {};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd = {};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = aw;
    rd.Height = ah;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = DXGI_FORMAT_R8_UNORM;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

    ComPtr<ID3D12Resource> a, b;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&a))) ||
        FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&b))))
        return GHOST_FAIL;

    const unsigned int rb = (unsigned int)id * 2, sb = (unsigned int)id * 4;
    dev->CreateRenderTargetView(a.Get(), nullptr, PostHandle(t.ssaoRtvHeap.Get(), rb + 0, t.ssaoRtvInc));
    dev->CreateRenderTargetView(b.Get(), nullptr, PostHandle(t.ssaoRtvHeap.Get(), rb + 1, t.ssaoRtvInc));
    D3D12_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = DXGI_FORMAT_R8_UNORM;
    sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sv.Texture2D.MipLevels = 1;
    dev->CreateShaderResourceView(a.Get(), &sv, PostHandle(t.ssaoSrvHeap.Get(), sb + 2, t.ssaoSrvInc));
    dev->CreateShaderResourceView(b.Get(), &sv, PostHandle(t.ssaoSrvHeap.Get(), sb + 3, t.ssaoSrvInc));

    t.ssaoA[id] = a;
    t.ssaoB[id] = b;
    t.ssaoW[id] = aw;
    t.ssaoH[id] = ah;
    return GHOST_OK;
}

void GhostPost_SSAO(IGhostRHI* rhi, GhostPost& t, int id, ID3D12Resource* color, D3D12_CPU_DESCRIPTOR_HANDLE colorRTV,
    ID3D12Resource* depth, unsigned int w, unsigned int h, const GhostPostSettings& s, const float* proj6, float noiseOffset)
{
    if (!t.ready || !t.ssaoReady || !s.ssaoEnabled || !color || !depth || !proj6 || id < 0 || id >= GHOST_MAX_SURFACES) return;
    const unsigned int div = s.ssaoHalfRes ? 2u : 1u;
    const unsigned int aw = (w + div - 1) / div, ah = (h + div - 1) / div;
    if (EnsureSsaoTargets(rhi, t, id, aw, ah) != GHOST_OK || EnsureFogCopy(rhi, t, id, w, h) != GHOST_OK) return;

    ID3D12Device* dev = rhi->GetDevice();
    auto* cmd = rhi->GetCmdList();
    ID3D12Resource* cp = t.fogCopy[id].Get();
    ID3D12Resource* aoA = t.ssaoA[id].Get();
    ID3D12Resource* aoB = t.ssaoB[id].Get();
    const unsigned int sb = (unsigned int)id * 4, rb = (unsigned int)id * 2;

    // descriptors for this frame: slot 0 = depth, slot 1 = scene copy (slots 2, 3 = the AO targets, written at creation)
    D3D12_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sv.Texture2D.MipLevels = 1;
    sv.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    dev->CreateShaderResourceView(depth, &sv, PostHandle(t.ssaoSrvHeap.Get(), sb + 0, t.ssaoSrvInc));
    sv.Format = GHOST_DATA_FORMAT;
    dev->CreateShaderResourceView(cp, &sv, PostHandle(t.ssaoSrvHeap.Get(), sb + 1, t.ssaoSrvInc));

    auto gpu = [&](unsigned int slot)
        {
            D3D12_GPU_DESCRIPTOR_HANDLE g = t.ssaoSrvHeap->GetGPUDescriptorHandleForHeapStart();
            g.ptr += (UINT64)(sb + slot) * t.ssaoSrvInc;
            return g;
        };
    auto setup = [&](ID3D12PipelineState* pso, D3D12_CPU_DESCRIPTOR_HANDLE rtv, unsigned int tw, unsigned int th,
        unsigned int slotB, unsigned int slotC, float dx, float dy)
        {
            cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
            D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)tw, (float)th, 0.0f, 1.0f };
            D3D12_RECT sc = { 0, 0, (LONG)tw, (LONG)th };
            cmd->RSSetViewports(1, &vp);
            cmd->RSSetScissorRects(1, &sc);
            cmd->SetPipelineState(pso);
            cmd->SetGraphicsRootDescriptorTable(0, gpu(0));
            cmd->SetGraphicsRootDescriptorTable(1, gpu(slotB));
            cmd->SetGraphicsRootDescriptorTable(2, gpu(slotC));
            const float k[20] = { proj6[0], proj6[1], proj6[2], proj6[3],
                                  proj6[4], proj6[5], (float)w, (float)h,
                                  s.ssaoRadius, s.ssaoIntensity, s.ssaoBias, (float)s.ssaoSamples,
                                  (float)div, noiseOffset, s.ssaoStrength, s.ssaoDirectFade,
                                  s.ssaoFadeDist, (float)s.ssaoShowOnly, dx, dy };
            cmd->SetGraphicsRoot32BitConstants(3, 20, k, 0);
            cmd->DrawInstanced(3, 1, 0, 0);
        };

    D3D12_RESOURCE_BARRIER b = PostTrans(depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    cmd->ResourceBarrier(1, &b);

    ID3D12DescriptorHeap* heaps[] = { t.ssaoSrvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetGraphicsRootSignature(t.ssaoRootSig.Get());
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // 1. raw AO -> A
    b = PostTrans(aoA, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    cmd->ResourceBarrier(1, &b);
    setup(t.ssaoPso.Get(), PostHandle(t.ssaoRtvHeap.Get(), rb + 0, t.ssaoRtvInc), aw, ah, 0, 0, 0.0f, 0.0f);
    b = PostTrans(aoA, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    cmd->ResourceBarrier(1, &b);

    // 2. blur horizontal A -> B, 3. blur vertical B -> A
    b = PostTrans(aoB, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    cmd->ResourceBarrier(1, &b);
    setup(t.ssaoBlurPso.Get(), PostHandle(t.ssaoRtvHeap.Get(), rb + 1, t.ssaoRtvInc), aw, ah, 2, 0, 1.0f, 0.0f);
    b = PostTrans(aoB, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    cmd->ResourceBarrier(1, &b);

    b = PostTrans(aoA, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    cmd->ResourceBarrier(1, &b);
    setup(t.ssaoBlurPso.Get(), PostHandle(t.ssaoRtvHeap.Get(), rb + 0, t.ssaoRtvInc), aw, ah, 3, 0, 0.0f, 1.0f);
    b = PostTrans(aoA, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    cmd->ResourceBarrier(1, &b);

    // 4. copy the scene, then composite (scene copy * AO) over it
    D3D12_RESOURCE_BARRIER cb[2];
    cb[0] = PostTrans(color, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
    cb[1] = PostTrans(cp, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    cmd->ResourceBarrier(2, cb);
    cmd->CopyResource(cp, color);
    cb[0] = PostTrans(color, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    cb[1] = PostTrans(cp, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    cmd->ResourceBarrier(2, cb);
    setup(t.ssaoCompPso.Get(), colorRTV, w, h, 1, 2, 0.0f, 0.0f);

    b = PostTrans(depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    cmd->ResourceBarrier(1, &b);
}


void GhostPost_SSRUpdateTargets(IGhostRHI* rhi, GhostPost& t, int id, bool wanted, unsigned int w, unsigned int h)
{
    if (id < 0 || id >= GHOST_MAX_SURFACES) return;
    if (!wanted || !t.ssrReady || w == 0 || h == 0)
    {
        if (t.ssrColor[id] || t.ssrDepth[id])
        {
            t.ssrColor[id].Reset();                            // the GPU is idle between frames. GhostPost_SSRBind then writes null descriptors
            t.ssrDepth[id].Reset();
            t.ssrW[id] = t.ssrH[id] = 0;
        }
        t.ssrHave[id] = false;
        return;
    }
    if (t.ssrColor[id] && t.ssrDepth[id] && t.ssrW[id] == w && t.ssrH[id] == h) return;

    ID3D12Device* dev = rhi->GetDevice();
    t.ssrColor[id].Reset();
    t.ssrDepth[id].Reset();
    t.ssrHave[id] = false;

    D3D12_HEAP_PROPERTIES hp = {};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd = {};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = w;
    rd.Height = h;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

    ComPtr<ID3D12Resource> c, d;
    rd.Format = GHOST_DATA_FORMAT;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&c)))) return;
    rd.Format = DXGI_FORMAT_R32_FLOAT;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&d)))) return;

    dev->CreateRenderTargetView(d.Get(), nullptr, PostHandle(t.ssrRtvHeap.Get(), (unsigned int)id, t.ssrRtvInc));
    t.ssrColor[id] = c;
    t.ssrDepth[id] = d;
    t.ssrW[id] = w;
    t.ssrH[id] = h;
}

void GhostPost_SSRBind(IGhostRHI* rhi, GhostPipeline* p, GhostPost& t, int id)
{
    if (!rhi || !p || !p->cbvHeap) return;
    ID3D12Device* dev = rhi->GetDevice();
    const bool has = id >= 0 && id < GHOST_MAX_SURFACES && t.ssrColor[id] && t.ssrDepth[id];

    D3D12_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sv.Texture2D.MipLevels = 1;
    D3D12_CPU_DESCRIPTOR_HANDLE h = p->cbvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += (SIZE_T)GHOST_SSR_SRV_BASE * p->srvIncrement;
    sv.Format = GHOST_DATA_FORMAT;
    dev->CreateShaderResourceView(has ? t.ssrColor[id].Get() : nullptr, &sv, h);
    h.ptr += p->srvIncrement;
    sv.Format = DXGI_FORMAT_R32_FLOAT;
    dev->CreateShaderResourceView(has ? t.ssrDepth[id].Get() : nullptr, &sv, h);
}

void GhostPost_SSRCapture(IGhostRHI* rhi, GhostPost& t, int id, ID3D12Resource* color, ID3D12Resource* depth,
    unsigned int w, unsigned int h, const float* view12, const float* proj8)
{
    if (!t.ready || !t.ssrReady || id < 0 || id >= GHOST_MAX_SURFACES || !color || !depth || !view12 || !proj8 ||
        !t.ssrColor[id] || !t.ssrDepth[id] || t.ssrW[id] != w || t.ssrH[id] != h) return;
    ID3D12Device* dev = rhi->GetDevice();
    auto* cmd = rhi->GetCmdList();
    ID3D12Resource* hc = t.ssrColor[id].Get();
    ID3D12Resource* hd = t.ssrDepth[id].Get();

    // ---- colour: straight copy of the finished HDR image ----
    D3D12_RESOURCE_BARRIER b[2];
    b[0] = PostTrans(color, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE);
    b[1] = PostTrans(hc, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    cmd->ResourceBarrier(2, b);
    cmd->CopyResource(hc, color);
    b[0] = PostTrans(color, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    b[1] = PostTrans(hc, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    cmd->ResourceBarrier(2, b);

    // ---- depth: converted to view-space depth ----
    D3D12_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sv.Texture2D.MipLevels = 1;
    dev->CreateShaderResourceView(depth, &sv, t.ssrSrvHeap->GetCPUDescriptorHandleForHeapStart());

    b[0] = PostTrans(depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    b[1] = PostTrans(hd, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    cmd->ResourceBarrier(2, b);

    D3D12_CPU_DESCRIPTOR_HANDLE rtv = PostHandle(t.ssrRtvHeap.Get(), (unsigned int)id, t.ssrRtvInc);
    cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f };
    D3D12_RECT sc = { 0, 0, (LONG)w, (LONG)h };
    cmd->RSSetViewports(1, &vp);
    cmd->RSSetScissorRects(1, &sc);

    ID3D12DescriptorHeap* heaps[] = { t.ssrSrvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetPipelineState(t.ssrDepthPso.Get());
    cmd->SetGraphicsRootSignature(t.ssrRootSig.Get());
    cmd->SetGraphicsRootDescriptorTable(0, t.ssrSrvHeap->GetGPUDescriptorHandleForHeapStart());
    const float k[4] = { proj8[4], proj8[5], 0.0f, 0.0f };      // p22, p23
    cmd->SetGraphicsRoot32BitConstants(1, 4, k, 0);
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd->DrawInstanced(3, 1, 0, 0);

    b[0] = PostTrans(depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    b[1] = PostTrans(hd, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    cmd->ResourceBarrier(2, b);

    memcpy(t.ssrPrevView[id], view12, sizeof(float) * 12);
    memcpy(t.ssrPrevProj[id], proj8, sizeof(float) * 8);
    t.ssrHave[id] = true;
}

static GhostResult EnsureSsgiTargets(IGhostRHI* rhi, GhostPost& t, int id, unsigned int hw, unsigned int hh)
{
    if (t.ssgiT[0][id] && t.ssgiT[1][id] && t.ssgiBlur[0][id] && t.ssgiBlur[1][id] && t.ssgiW[id] == hw && t.ssgiH[id] == hh)
        return GHOST_OK;
    ID3D12Device* dev = rhi->GetDevice();
    for (int k = 0; k < 2; k++) { t.ssgiT[k][id].Reset(); t.ssgiBlur[k][id].Reset(); }   // the GPU is idle between frames
    t.ssgiHave[id] = false;
    t.ssgiRead[id] = 0;

    D3D12_HEAP_PROPERTIES hp = {};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd = {};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = hw;
    rd.Height = hh;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = GHOST_DATA_FORMAT;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

    ComPtr<ID3D12Resource> r[4];
    for (int i = 0; i < 4; i++)
        if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&r[i]))))
            return GHOST_FAIL;

    const unsigned int rb = (unsigned int)id * 4, sb = (unsigned int)id * 6;
    D3D12_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = GHOST_DATA_FORMAT;
    sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sv.Texture2D.MipLevels = 1;
    for (int i = 0; i < 4; i++)                                  // RTV slots 0..3 and SRV slots 2..5 = T0, T1, blurA, blurB
    {
        dev->CreateRenderTargetView(r[i].Get(), nullptr, PostHandle(t.ssgiRtvHeap.Get(), rb + (unsigned int)i, t.ssgiRtvInc));
        dev->CreateShaderResourceView(r[i].Get(), &sv, PostHandle(t.ssgiSrvHeap.Get(), sb + 2 + (unsigned int)i, t.ssgiSrvInc));
    }
    t.ssgiT[0][id] = r[0];  t.ssgiT[1][id] = r[1];
    t.ssgiBlur[0][id] = r[2];  t.ssgiBlur[1][id] = r[3];
    t.ssgiW[id] = hw;
    t.ssgiH[id] = hh;
    return GHOST_OK;
}

void GhostPost_SSGI(IGhostRHI* rhi, GhostPost& t, int id, ID3D12Resource* color, D3D12_CPU_DESCRIPTOR_HANDLE colorRTV,
    ID3D12Resource* depth, unsigned int w, unsigned int h, const GhostPostSettings& s, const float* proj6,
    const GhostSsgiFrame& f, float noiseOffset)
{
    if (!t.ready || !t.ssgiReady || !s.ssgiEnabled || !color || !depth || !proj6 || id < 0 || id >= GHOST_MAX_SURFACES) return;
    const unsigned int hw = (w + 1) / 2, hh = (h + 1) / 2;
    if (EnsureSsgiTargets(rhi, t, id, hw, hh) != GHOST_OK || EnsureFogCopy(rhi, t, id, w, h) != GHOST_OK) return;

    ID3D12Device* dev = rhi->GetDevice();
    auto* cmd = rhi->GetCmdList();
    ID3D12Resource* cp = t.fogCopy[id].Get();
    const int rd = t.ssgiRead[id], wr = rd ^ 1;
    const bool reset = !t.ssgiHave[id];
    const unsigned int sb = (unsigned int)id * 6, rb = (unsigned int)id * 4;

    // per-frame descriptors: slot 0 = depth, slot 1 = scene copy (slots 2..5 were written when the targets were created)
    D3D12_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sv.Texture2D.MipLevels = 1;
    sv.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    dev->CreateShaderResourceView(depth, &sv, PostHandle(t.ssgiSrvHeap.Get(), sb + 0, t.ssgiSrvInc));
    //GHOST_DATA_FORMAT

    sv.Format = GHOST_DATA_FORMAT;
    dev->CreateShaderResourceView(cp, &sv, PostHandle(t.ssgiSrvHeap.Get(), sb + 1, t.ssgiSrvInc));

    auto gpu = [&](unsigned int slot)
        {
            D3D12_GPU_DESCRIPTOR_HANDLE g = t.ssgiSrvHeap->GetGPUDescriptorHandleForHeapStart();
            g.ptr += (UINT64)(sb + slot) * t.ssgiSrvInc;
            return g;
        };
    auto setup = [&](ID3D12PipelineState* pso, D3D12_CPU_DESCRIPTOR_HANDLE rtv, unsigned int tw, unsigned int th,
        unsigned int s0, unsigned int s1, unsigned int s2, float dx, float dy)
        {
            cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
            D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)tw, (float)th, 0.0f, 1.0f };
            D3D12_RECT sc = { 0, 0, (LONG)tw, (LONG)th };
            cmd->RSSetViewports(1, &vp);
            cmd->RSSetScissorRects(1, &sc);
            cmd->SetPipelineState(pso);
            cmd->SetGraphicsRootDescriptorTable(0, gpu(s0));
            cmd->SetGraphicsRootDescriptorTable(1, gpu(s1));
            cmd->SetGraphicsRootDescriptorTable(2, gpu(s2));

            float k[56] = {};
            k[0] = proj6[0]; k[1] = proj6[1]; k[2] = proj6[2]; k[3] = proj6[3];
            k[4] = proj6[4]; k[5] = proj6[5]; k[6] = (float)w; k[7] = (float)h;
            k[8] = f.eye[0];   k[9] = f.eye[1];   k[10] = f.eye[2];
            k[12] = f.right[0]; k[13] = f.right[1]; k[14] = f.right[2];
            k[16] = f.up[0];   k[17] = f.up[1];   k[18] = f.up[2];
            k[20] = f.fwd[0];  k[21] = f.fwd[1];  k[22] = f.fwd[2];
            k[24] = s.ssgiRadius; k[25] = s.ssgiIntensity; k[27] = (float)s.ssgiSamples;
            k[28] = noiseOffset; k[29] = s.ssgiTemporal; k[30] = s.ssgiFadeDist; k[31] = (float)s.ssgiShowOnly;
            k[32] = dx; k[33] = dy; k[34] = reset ? 1.0f : 0.0f;
            k[36] = (float)hw; k[37] = (float)hh;
            memcpy(k + 40, t.ssgiPrevVP[id], sizeof(float) * 16);
            cmd->SetGraphicsRoot32BitConstants(3, 56, k, 0);
            cmd->DrawInstanced(3, 1, 0, 0);
        };
    auto toRT = [&](ID3D12Resource* r) { D3D12_RESOURCE_BARRIER b = PostTrans(r, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET); cmd->ResourceBarrier(1, &b); };
    auto toSRV = [&](ID3D12Resource* r) { D3D12_RESOURCE_BARRIER b = PostTrans(r, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); cmd->ResourceBarrier(1, &b); };
    auto rtv = [&](unsigned int i) { return PostHandle(t.ssgiRtvHeap.Get(), rb + i, t.ssgiRtvInc); };

    // depth becomes readable; the scene is copied (the composite reads the copy and draws over the original)
    D3D12_RESOURCE_BARRIER b = PostTrans(depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    cmd->ResourceBarrier(1, &b);
    D3D12_RESOURCE_BARRIER cb[2];
    cb[0] = PostTrans(color, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
    cb[1] = PostTrans(cp, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    cmd->ResourceBarrier(2, cb);
    cmd->CopyResource(cp, color);
    cb[0] = PostTrans(color, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    cb[1] = PostTrans(cp, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    cmd->ResourceBarrier(2, cb);

    ID3D12DescriptorHeap* heaps[] = { t.ssgiSrvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetGraphicsRootSignature(t.ssgiRootSig.Get());
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // 1. gather + temporal: depth, scene, history(rd) -> T[wr]
    toRT(t.ssgiT[wr][id].Get());
    setup(t.ssgiGatherPso.Get(), rtv((unsigned int)wr), hw, hh, 0, 1, 2 + (unsigned int)rd, 0.0f, 0.0f);
    toSRV(t.ssgiT[wr][id].Get());

    // 2. blur horizontal: T[wr] -> blurA     3. blur vertical: blurA -> blurB
    toRT(t.ssgiBlur[0][id].Get());
    setup(t.ssgiBlurPso.Get(), rtv(2), hw, hh, 0, 2 + (unsigned int)wr, 0, 2.0f, 0.0f);
    toSRV(t.ssgiBlur[0][id].Get());
    toRT(t.ssgiBlur[1][id].Get());
    setup(t.ssgiBlurPso.Get(), rtv(3), hw, hh, 0, 4, 0, 0.0f, 2.0f);
    toSRV(t.ssgiBlur[1][id].Get());

    // 4. composite over the scene (full resolution)
    setup(t.ssgiCompPso.Get(), colorRTV, w, h, 0, 1, 5, 0.0f, 0.0f);

    b = PostTrans(depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    cmd->ResourceBarrier(1, &b);

    memcpy(t.ssgiPrevVP[id], f.vp, sizeof(float) * 16);
    t.ssgiRead[id] = wr;
    t.ssgiHave[id] = true;
}


// ============================================================
//  Overlay Filter FX: one full-screen pass per job. Each pass copies the scene, then draws the filtered copy over it.
// ============================================================
void GhostPost_Overlay(IGhostRHI* rhi, GhostPipeline* p, GhostPost& t, int id, ID3D12Resource* color,
    D3D12_CPU_DESCRIPTOR_HANDLE colorRTV, ID3D12Resource* depth, unsigned int w, unsigned int h,
    const GhostFxJob* jobs, int count)
{
    if (!t.ready || !t.fxReady || !p || !color || !depth || !jobs || count <= 0 || id < 0 || id >= GHOST_MAX_SURFACES) return;
    if (count > (int)GHOST_FX_MAX_PASSES) count = (int)GHOST_FX_MAX_PASSES;
    if (EnsureFogCopy(rhi, t, id, w, h) != GHOST_OK) return;

    ID3D12Device* dev = rhi->GetDevice();
    auto* cmd = rhi->GetCmdList();
    ID3D12Resource* cp = t.fogCopy[id].Get();

    D3D12_RESOURCE_BARRIER dbar = PostTrans(depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    cmd->ResourceBarrier(1, &dbar);

    for (int k = 0; k < count; k++)
    {
        const GhostFxJob& j = jobs[k];
        const unsigned int slot = (unsigned int)id * GHOST_FX_MAX_PASSES + (unsigned int)k;   // every pass has its own descriptors and CB slot
        const unsigned int sb = slot * 6;

        D3D12_SHADER_RESOURCE_VIEW_DESC sv = {};
        sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        sv.Texture2D.MipLevels = 1;
        sv.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        dev->CreateShaderResourceView(depth, &sv, PostHandle(t.fxSrvHeap.Get(), sb + 0, t.fxSrvInc));
        sv.Format = GHOST_DATA_FORMAT;
        dev->CreateShaderResourceView(cp, &sv, PostHandle(t.fxSrvHeap.Get(), sb + 1, t.fxSrvInc));
        for (int s = 0; s < 4; s++)                              // the four optional textures (linear view), null descriptor when unused
        {
            D3D12_SHADER_RESOURCE_VIEW_DESC tv = {};
            tv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            tv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            tv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            tv.Texture2D.MipLevels = 1;
            ID3D12Resource* res = nullptr;
            const int ti = j.tex[s];
            if (ti > 0 && ti < (int)p->textureCount && p->textures[ti])
            {
                res = p->textures[ti].Get();
                tv.Texture2D.MipLevels = res->GetDesc().MipLevels;
            }
            dev->CreateShaderResourceView(res, &tv, PostHandle(t.fxSrvHeap.Get(), sb + 2 + (unsigned int)s, t.fxSrvInc));
        }
        memcpy((char*)t.fxCBMapped + (size_t)slot * GHOST_FX_CB_STRIDE, &j.cb, sizeof(GhostFxCB));

        D3D12_RESOURCE_BARRIER bar[2];                           // copy the scene so this pass can read it while writing over it
        bar[0] = PostTrans(color, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
        bar[1] = PostTrans(cp, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
        cmd->ResourceBarrier(2, bar);
        cmd->CopyResource(cp, color);
        bar[0] = PostTrans(color, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        bar[1] = PostTrans(cp, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        cmd->ResourceBarrier(2, bar);

        cmd->OMSetRenderTargets(1, &colorRTV, FALSE, nullptr);
        D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f };
        D3D12_RECT sc = { 0, 0, (LONG)w, (LONG)h };
        cmd->RSSetViewports(1, &vp);
        cmd->RSSetScissorRects(1, &sc);

        ID3D12DescriptorHeap* heaps[] = { t.fxSrvHeap.Get() };
        cmd->SetDescriptorHeaps(1, heaps);
        cmd->SetPipelineState(t.fxPso.Get());
        cmd->SetGraphicsRootSignature(t.fxRootSig.Get());
        cmd->SetGraphicsRootConstantBufferView(0, t.fxCB->GetGPUVirtualAddress() + (UINT64)slot * GHOST_FX_CB_STRIDE);
        D3D12_GPU_DESCRIPTOR_HANDLE g = t.fxSrvHeap->GetGPUDescriptorHandleForHeapStart();
        g.ptr += (UINT64)sb * t.fxSrvInc;
        cmd->SetGraphicsRootDescriptorTable(1, g);
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->DrawInstanced(3, 1, 0, 0);
    }

    dbar = PostTrans(depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    cmd->ResourceBarrier(1, &dbar);
}

// ============================================================
//  Lens passes
// ============================================================
void GhostPost_Lens(IGhostRHI* rhi, GhostPost& t, int id, ID3D12Resource* color, D3D12_CPU_DESCRIPTOR_HANDLE colorRTV,
    ID3D12Resource* depth, unsigned int w, unsigned int h, GhostLensJob job, const float* vpClean, bool dof, bool mb, bool sharp)
{
    if (id < 0 || id >= GHOST_MAX_SURFACES || !vpClean) return;
    memcpy(job.prevVP, t.lensHave[id] ? t.lensPrevVP[id] : vpClean, sizeof(float) * 16);   // first frame: no motion
    GhostPost_LensTrack(t, id, vpClean);
    if (!t.ready || !t.lensReady || !color || !depth || (!dof && !mb && !sharp)) return;
    if (EnsureFogCopy(rhi, t, id, w, h) != GHOST_OK) return;

    ID3D12Device* dev = rhi->GetDevice();
    auto* cmd = rhi->GetCmdList();
    ID3D12Resource* cp = t.fogCopy[id].Get();
    const unsigned int sb = (unsigned int)id * 2;

    D3D12_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sv.Texture2D.MipLevels = 1;
    sv.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    dev->CreateShaderResourceView(depth, &sv, PostHandle(t.lensSrvHeap.Get(), sb + 0, t.lensSrvInc));
    sv.Format = GHOST_DATA_FORMAT;
    dev->CreateShaderResourceView(cp, &sv, PostHandle(t.lensSrvHeap.Get(), sb + 1, t.lensSrvInc));

    D3D12_RESOURCE_BARRIER db = PostTrans(depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    cmd->ResourceBarrier(1, &db);

    ID3D12DescriptorHeap* heaps[] = { t.lensSrvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetGraphicsRootSignature(t.lensRootSig.Get());
    D3D12_GPU_DESCRIPTOR_HANDLE g = t.lensSrvHeap->GetGPUDescriptorHandleForHeapStart();
    g.ptr += (UINT64)sb * t.lensSrvInc;
    cmd->SetGraphicsRootDescriptorTable(0, g);
    cmd->SetGraphicsRoot32BitConstants(1, 56, &job, 0);
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    auto pass = [&](ID3D12PipelineState* pso)                 // copy the current image, then draw the filtered copy over it
        {
            D3D12_RESOURCE_BARRIER bar[2];
            bar[0] = PostTrans(color, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
            bar[1] = PostTrans(cp, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
            cmd->ResourceBarrier(2, bar);
            cmd->CopyResource(cp, color);
            bar[0] = PostTrans(color, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
            bar[1] = PostTrans(cp, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            cmd->ResourceBarrier(2, bar);
            cmd->OMSetRenderTargets(1, &colorRTV, FALSE, nullptr);
            D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f };
            D3D12_RECT sc = { 0, 0, (LONG)w, (LONG)h };
            cmd->RSSetViewports(1, &vp);
            cmd->RSSetScissorRects(1, &sc);
            cmd->SetPipelineState(pso);
            cmd->DrawInstanced(3, 1, 0, 0);
        };
    if (dof)   pass(t.lensDofPso.Get());
    if (mb)    pass(t.lensMbPso.Get());
    if (sharp) pass(t.lensSharpPso.Get());

    db = PostTrans(depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    cmd->ResourceBarrier(1, &db);
}

// ============================================================
//  Auto exposure meter
// ============================================================
void GhostPost_Exposure(IGhostRHI* rhi, GhostPost& t, int id, const GhostPostSettings& s, float dt)
{
    if (!t.ready || !t.aeReady || !s.autoExposure || id < 0 || id >= GHOST_MAX_SURFACES || !t.hdr[id] || !t.aeTex[0][id] || !t.aeTex[1][id]) return;
    auto* cmd = rhi->GetCmdList();
    const int rd = t.aeRead[id], wr = rd ^ 1;
    ID3D12Resource* dst = t.aeTex[wr][id].Get();

    D3D12_RESOURCE_BARRIER b = PostTrans(dst, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    cmd->ResourceBarrier(1, &b);
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = PostHandle(t.rtvHeap.Get(), AeSlot(id, wr), t.rtvInc);
    cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    D3D12_VIEWPORT vp = { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
    D3D12_RECT sc = { 0, 0, 1, 1 };
    cmd->RSSetViewports(1, &vp);
    cmd->RSSetScissorRects(1, &sc);

    ID3D12DescriptorHeap* heaps[] = { t.srvHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetPipelineState(t.aePso.Get());
    cmd->SetGraphicsRootSignature(t.aeRootSig.Get());
    D3D12_GPU_DESCRIPTOR_HANDLE h0 = t.srvHeap->GetGPUDescriptorHandleForHeapStart(), h1 = h0;
    h0.ptr += (UINT64)((unsigned int)id * GHOST_POST_SRV_STRIDE) * t.srvInc;      // the HDR image
    h1.ptr += (UINT64)AeSlot(id, rd) * t.srvInc;                                   // last frame's exposure
    cmd->SetGraphicsRootDescriptorTable(0, h0);
    cmd->SetGraphicsRootDescriptorTable(1, h1);
    const float k[8] = { s.aeMinEV, s.aeMaxEV, s.aeKey, t.aeHave[id] ? 0.0f : 1.0f, s.aeSpeedUp, s.aeSpeedDown, dt, 0.0f };
    cmd->SetGraphicsRoot32BitConstants(2, 8, k, 0);
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd->DrawInstanced(3, 1, 0, 0);

    b = PostTrans(dst, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    cmd->ResourceBarrier(1, &b);
    t.aeRead[id] = wr;
    t.aeHave[id] = true;
}