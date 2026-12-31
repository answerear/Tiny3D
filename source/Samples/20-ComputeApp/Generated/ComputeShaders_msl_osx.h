/*******************************************************************************
 * MIT License
 *
 * Copyright (c) 2024 Answer Wong
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 ******************************************************************************/

// Hand-written macOS MSL for ComputeApp. Device buffers use logical tN/uN names.

#pragma once

namespace Tiny3D
{
namespace ComputeGenerated
{

static const char COMPUTE_LINEAR_WRITE_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 64 1 1\n"
    "kernel void main0(device uint *u0 [[buffer(0)]], uint id [[thread_position_in_grid]])\n"
    "{ u0[id] = id * 2u; }\n";

static const char COMPUTE_SAXPY_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 64 1 1\n"
    "struct SaxpyParams { float4 gScale; float4 gBias; };\n"
    "kernel void main0(constant SaxpyParams &cb [[buffer(0)]], device const float4 *t0 [[buffer(1)]],\n"
    "    device float4 *u0 [[buffer(2)]], uint id [[thread_position_in_grid]])\n"
    "{ u0[id] = t0[id] * cb.gScale + cb.gBias; }\n";

static const char COMPUTE_RAW_TYPED_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 64 1 1\n"
    "kernel void main0(device uint *u0 [[buffer(0)]], device uchar4 *u1 [[buffer(1)]],\n"
    "    uint id [[thread_position_in_grid]])\n"
    "{\n"
    "    u0[id] = id ^ 0xA5A5A5A5u;\n"
    "    u1[id] = uchar4(uchar(id & 255u), 0, 128, 255);\n"
    "}\n";

static const char COMPUTE_REDUCE_PASS0_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 256 1 1\n"
    "kernel void main0(device const uint *t0 [[buffer(0)]], device uint *u0 [[buffer(1)]],\n"
    "    uint id [[thread_position_in_grid]], uint gid [[threadgroup_position_in_grid]],\n"
    "    uint gi [[thread_index_in_threadgroup]])\n"
    "{\n"
    "    threadgroup uint gs[256];\n"
    "    gs[gi] = t0[id];\n"
    "    threadgroup_barrier(mem_flags::mem_threadgroup);\n"
    "    for (uint stride = 128u; stride > 0u; stride >>= 1u) {\n"
    "        if (gi < stride) gs[gi] += gs[gi + stride];\n"
    "        threadgroup_barrier(mem_flags::mem_threadgroup);\n"
    "    }\n"
    "    if (gi == 0u) u0[gid] = gs[0];\n"
    "}\n";

static const char COMPUTE_REDUCE_PASS1_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 256 1 1\n"
    "kernel void main0(device uint *u0 [[buffer(0)]], device uint *u1 [[buffer(1)]],\n"
    "    uint id [[thread_position_in_grid]], uint gi [[thread_index_in_threadgroup]])\n"
    "{\n"
    "    threadgroup uint gs[256];\n"
    "    gs[gi] = u0[id];\n"
    "    threadgroup_barrier(mem_flags::mem_threadgroup);\n"
    "    for (uint stride = 128u; stride > 0u; stride >>= 1u) {\n"
    "        if (gi < stride) gs[gi] += gs[gi + stride];\n"
    "        threadgroup_barrier(mem_flags::mem_threadgroup);\n"
    "    }\n"
    "    if (gi == 0u) u1[0] = gs[0];\n"
    "}\n";

static const char COMPUTE_TEXTURE_WRITE_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 8 8 1\n"
    "kernel void main0(texture2d<float, access::write> u0 [[texture(0)]],\n"
    "    uint2 gid [[thread_position_in_grid]])\n"
    "{\n"
    "    u0.write(float4(float(gid.x) / 255.0f, float(gid.y) / 255.0f, 128.0f / 255.0f, 1.0f), gid);\n"
    "}\n";

static const char COMPUTE_REFLECT_PROBE_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 8 8 1\n"
    "kernel void main0(device const float4 *t0 [[buffer(0)]], device const uint *t1 [[buffer(1)]],\n"
    "    device uint *u0 [[buffer(2)]], device uint *u1 [[buffer(3)]],\n"
    "    texture2d<float, access::write> u2 [[texture(0)]], uint2 gid [[thread_position_in_grid]])\n"
    "{\n"
    "    if (gid.x == 0u && gid.y == 0u) {\n"
    "        uint v = u0[0] + t1[0] + uint(t0[0].x);\n"
    "        u0[0] = v; u1[0] = v;\n"
    "    }\n"
    "    u2.write(float4(0.0f, 0.0f, 0.0f, 1.0f), gid);\n"
    "}\n";

static const char COMPUTE_MAKE_ARGS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 1 1 1\n"
    "kernel void main0(device uint *u0 [[buffer(0)]])\n"
    "{ u0[0] = 4u; u0[1] = 1u; u0[2] = 1u; }\n";

static const char COMPUTE_FILTER_COUNT_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 64 1 1\n"
    "kernel void main0(device uint *u0 [[buffer(0)]], device atomic_uint *u0_counter [[buffer(1)]],\n"
    "    uint id [[thread_position_in_grid]])\n"
    "{\n"
    "    if (id >= 1024u) return;\n"
    "    if ((id & 1u) == 0u) {\n"
    "        uint idx = atomic_fetch_add_explicit(u0_counter, 1u, memory_order_relaxed);\n"
    "        u0[idx] = id;\n"
    "    }\n"
    "}\n";

static const char COMPUTE_VERTEX_BUFFER_READ_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 64 1 1\n"
    "kernel void main0(device const uint *t0 [[buffer(0)]], device uint *u0 [[buffer(1)]],\n"
    "    uint id [[thread_position_in_grid]])\n"
    "{ u0[id] = t0[id] ^ 0x5A5A5A5Au; }\n";

static const char COMPUTE_STRUCTURED_READ_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 64 1 1\n"
    "kernel void main0(device const uint *t0 [[buffer(0)]], device uint *u0 [[buffer(1)]],\n"
    "    uint id [[thread_position_in_grid]])\n"
    "{ u0[id] = t0[id] ^ 0x5A5A5A5Au; }\n";

static const char COMPUTE_PARTICLE_UPDATE_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 256 1 1\n"
    "struct Particle { packed_float3 position; float life; packed_float3 velocity; float size; };\n"
    "struct ParticleParams { float4 gTimeParams; float4 gAttractor; };\n"
    "kernel void main0(constant ParticleParams &cb [[buffer(0)]], device Particle *u0 [[buffer(1)]],\n"
    "    uint id [[thread_position_in_grid]])\n"
    "{\n"
    "    Particle p = u0[id];\n"
    "    float dt = cb.gTimeParams.x;\n"
    "    float3 pos = float3(p.position);\n"
    "    float3 vel = float3(p.velocity);\n"
    "    float3 dir = cb.gAttractor.xyz - pos;\n"
    "    float len2 = dot(dir, dir) + 1e-4f;\n"
    "    vel += dir * (rsqrt(len2) * cb.gAttractor.w * dt);\n"
    "    vel *= 0.98f;\n"
    "    pos += vel * dt;\n"
    "    p.position = packed_float3(pos);\n"
    "    p.velocity = packed_float3(vel);\n"
    "    p.life -= dt;\n"
    "    if (p.life < 0.0f) {\n"
    "        p.life = 4.0f + fract(cb.gTimeParams.y + float(id) * 0.017f) * 4.0f;\n"
    "        p.position = packed_float3(fract(float(id) * 0.0123f) * 8.0f - 4.0f,\n"
    "            fract(float(id) * 0.0456f) * 8.0f - 4.0f,\n"
    "            fract(float(id) * 0.0789f) * 8.0f - 4.0f);\n"
    "        p.velocity = packed_float3(0.0f);\n"
    "    }\n"
    "    u0[id] = p;\n"
    "}\n";

static const char COMPUTE_PARTICLE_CULL_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 256 1 1\n"
    "struct Particle { packed_float3 position; float life; packed_float3 velocity; float size; };\n"
    "struct CullParams { float4x4 gViewProj; float4 gClipScale; };\n"
    "kernel void main0(constant CullParams &cb [[buffer(0)]], device const Particle *t0 [[buffer(1)]],\n"
    "    device uint *u0 [[buffer(2)]], device atomic_uint *u0_counter [[buffer(3)]],\n"
    "    uint id [[thread_position_in_grid]])\n"
    "{\n"
    "    Particle p = t0[id];\n"
    "    float4 clip = float4(float3(p.position), 1.0f) * cb.gViewProj;\n"
    "    float s = cb.gClipScale.x * clip.w;\n"
    "    bool visible = (abs(clip.x) <= s) && (abs(clip.y) <= s) && (clip.z >= 0.0f) && (clip.z <= clip.w);\n"
    "    if (visible) {\n"
    "        uint idx = atomic_fetch_add_explicit(u0_counter, 1u, memory_order_relaxed);\n"
    "        u0[idx] = id;\n"
    "    }\n"
    "}\n";

static const char COMPUTE_PARTICLE_DRAW_VS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "struct Particle { packed_float3 position; float life; packed_float3 velocity; float size; };\n"
    "struct DrawParams { float4x4 gView; float4x4 gProj; float4x4 gViewProj; float4 gMode; };\n"
    "struct VSOut { float4 position [[position]]; float4 color; };\n"
    "vertex VSOut main0(constant DrawParams &cb [[buffer(0)]], device const Particle *t0 [[buffer(1)]],\n"
    "    device const uint *t1 [[buffer(2)]], uint vid [[vertex_id]], uint iid [[instance_id]])\n"
    "{\n"
    "    uint particleIndex = (cb.gMode.x > 0.5f) ? t1[iid] : iid;\n"
    "    Particle p = t0[particleIndex];\n"
    "    const float2 corners[6] = { float2(-1,-1), float2(1,-1), float2(1,1), float2(-1,-1), float2(1,1), float2(-1,1) };\n"
    "    float2 corner = corners[vid % 6u];\n"
    "    float3 camRight = float3(cb.gView[0][0], cb.gView[0][1], cb.gView[0][2]);\n"
    "    float3 camUp = float3(cb.gView[1][0], cb.gView[1][1], cb.gView[1][2]);\n"
    "    float3 world = float3(p.position) + (camRight * corner.x + camUp * corner.y) * p.size;\n"
    "    VSOut o; o.position = float4(world, 1.0f) * cb.gViewProj;\n"
    "    float t = saturate(p.life * 0.25f); o.color = float4(t, 0.6f, 1.0f - t, 1.0f); return o;\n"
    "}\n";

static const char COMPUTE_PARTICLE_DRAW_CPU_VS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "struct DrawParams { float4x4 gView; float4x4 gProj; float4x4 gViewProj; float4 gMode; };\n"
    "struct VSIn { float3 position [[attribute(0)]]; float life [[attribute(1)]];\n"
    "    float3 velocity [[attribute(2)]]; float size [[attribute(3)]]; };\n"
    "struct VSOut { float4 position [[position]]; float4 color; };\n"
    "vertex VSOut main0(VSIn in [[stage_in]], constant DrawParams &cb [[buffer(0)]], uint vid [[vertex_id]])\n"
    "{\n"
    "    const float2 corners[6] = { float2(-1,-1), float2(1,-1), float2(1,1), float2(-1,-1), float2(1,1), float2(-1,1) };\n"
    "    float2 corner = corners[vid % 6u];\n"
    "    float3 camRight = float3(cb.gView[0][0], cb.gView[0][1], cb.gView[0][2]);\n"
    "    float3 camUp = float3(cb.gView[1][0], cb.gView[1][1], cb.gView[1][2]);\n"
    "    float3 world = in.position + (camRight * corner.x + camUp * corner.y) * in.size;\n"
    "    VSOut o; o.position = float4(world, 1.0f) * cb.gViewProj;\n"
    "    float t = saturate(in.life * 0.25f); o.color = float4(t, 0.6f, 1.0f - t, 1.0f); return o;\n"
    "}\n";

static const char COMPUTE_PARTICLE_DRAW_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "struct VSOut { float4 position [[position]]; float4 color; };\n"
    "fragment float4 main0(VSOut in [[stage_in]]) { return in.color; }\n";

static const char COMPUTE_FULLSCREEN_VS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "struct VSIn { float3 position [[attribute(0)]]; };\n"
    "struct VSOut { float4 position [[position]]; };\n"
    "vertex VSOut main0(VSIn in [[stage_in]]) { VSOut o; o.position = float4(in.position, 1.0f); return o; }\n";

static const char COMPUTE_SOLID_GREEN_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "fragment float4 main0() { return float4(0.0f, 1.0f, 0.0f, 1.0f); }\n";
static const char COMPUTE_SOLID_WHITE_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "fragment float4 main0() { return float4(1.0f, 1.0f, 1.0f, 1.0f); }\n";
static const char COMPUTE_SOLID_RED_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "fragment float4 main0() { return float4(1.0f, 0.0f, 0.0f, 1.0f); }\n";
static const char COMPUTE_SOLID_BLUE_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "fragment float4 main0() { return float4(0.0f, 0.0f, 1.0f, 1.0f); }\n";

static const char COMPUTE_SAMPLE_OUTSIDE_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "fragment float4 main0(texture2d<float> srcTex [[texture(0)]], sampler samplersrcTex [[sampler(0)]])\n"
    "{ return srcTex.sample(samplersrcTex, float2(1.5f), level(0.0f)); }\n";

static const char COMPUTE_SAMPLE_CENTER_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "fragment float4 main0(texture2d<float> srcTex [[texture(0)]], sampler samplersrcTex [[sampler(0)]])\n"
    "{ return srcTex.sample(samplersrcTex, float2(0.5f), level(0.0f)); }\n";

static const char COMPUTE_SAMPLE_TEXTURE_VS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "struct VSIn { float3 position [[attribute(0)]]; };\n"
    "struct VSOut { float4 position [[position]]; float4 vsColor; };\n"
    "vertex VSOut main0(VSIn in [[stage_in]], texture2d<float> vsTex [[texture(0)]], sampler samplervsTex [[sampler(0)]])\n"
    "{ VSOut o; o.position = float4(in.position, 1.0f); o.vsColor = vsTex.sample(samplervsTex, float2(0.5f), level(0.0f)); return o; }\n";

static const char COMPUTE_COMBINE_STAGE_TEXTURES_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "struct VSOut { float4 position [[position]]; float4 vsColor; };\n"
    "fragment float4 main0(VSOut in [[stage_in]], texture2d<float> psTex [[texture(0)]], sampler samplerpsTex [[sampler(0)]])\n"
    "{ float4 c = psTex.sample(samplerpsTex, float2(0.5f), level(0.0f)); return float4(c.x, in.vsColor.y, 0.0f, 1.0f); }\n";

static const char COMPUTE_MSAA_TEXTURE_INFO_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "fragment float4 main0(texture2d_ms<float> msTex [[texture(0)]])\n"
    "{ return float4(float(msTex.get_num_samples()) / 8.0f, float(msTex.get_width()) / 64.0f, float(msTex.get_height()) / 64.0f, 1.0f); }\n";

static const char COMPUTE_MSAA_ARRAY_TEXTURE_INFO_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "fragment float4 main0(texture2d_ms_array<float> msTex [[texture(0)]])\n"
    "{ return float4(float(msTex.get_num_samples()) / 8.0f, float(msTex.get_width()) / 64.0f, float(msTex.get_height()) / 64.0f, float(msTex.get_array_size()) / 8.0f); }\n";

static const char COMPUTE_CB_SLOTS_CS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 64 1 1\n"
    "struct CBSlotA { float4 gValueA; };\n"
    "struct CBSlotB { float4 gValueB; };\n"
    "kernel void main0(constant CBSlotA &a [[buffer(0)]], constant CBSlotB &b [[buffer(1)]],\n"
    "    device float4 *u0 [[buffer(2)]], uint id [[thread_position_in_grid]])\n"
    "{ if (id == 0u) u0[0] = a.gValueA; else if (id == 1u) u0[1] = b.gValueB; }\n";

static const char COMPUTE_CB_SLOT_COLOR_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "struct CBSlotA { float4 gValueA; };\n"
    "fragment float4 main0(constant CBSlotA &a [[buffer(0)]]) { return a.gValueA; }\n";

static const char COMPUTE_TWO_SAMPLERS_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "fragment float4 main0(texture2d<float> srcTex [[texture(0)]], sampler samplersrcTex [[sampler(0)]],\n"
    "    sampler samplerSecond [[sampler(1)]])\n"
    "{\n"
    "    float a = srcTex.sample(samplersrcTex, float2(0.375f, 0.5f), level(0.0f)).x;\n"
    "    float b = srcTex.sample(samplerSecond, float2(0.375f, 0.5f), level(0.0f)).x;\n"
    "    return float4(a, b, 0.0f, 1.0f);\n"
    "}\n";

static const char COMPUTE_INLINE_SAMPLER_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "fragment float4 main0(texture2d<float> tex [[texture(0)]], texture2d<float> dataTex [[texture(1)]],\n"
    "    sampler samplertex [[sampler(0)]], sampler samplerPointClamp [[sampler(1)]])\n"
    "{\n"
    "    float r = tex.sample(samplerPointClamp, float2(0.375f, 0.5f), level(0.0f)).x;\n"
    "    float g = tex.sample(samplerPointClamp, float2(1.25f, 0.5f), level(0.0f)).x;\n"
    "    float b = dataTex.read(uint2(0)).x;\n"
    "    float a = tex.sample(samplertex, float2(0.375f, 0.5f), level(0.0f)).x;\n"
    "    return float4(r, g, b, a);\n"
    "}\n";

static const char COMPUTE_REGISTER_ORDER_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "fragment float4 main0(texture2d<float> texB [[texture(0)]], texture2d<float> texA [[texture(1)]],\n"
    "    sampler samplerPoint [[sampler(0)]], sampler samplerLinear [[sampler(1)]])\n"
    "{\n"
    "    float a = texA.sample(samplerLinear, float2(0.375f, 0.5f), level(0.0f)).x;\n"
    "    float b = texB.sample(samplerPoint, float2(0.375f, 0.5f), level(0.0f)).x;\n"
    "    float c = texB.read(uint2(1, 0)).x;\n"
    "    return float4(a, b, c, 1.0f);\n"
    "}\n";

static const char COMPUTE_TEXTURE_ARRAY_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "fragment float4 main0(texture2d<float> texPlain [[texture(0)]], texture2d_array<float> texLayers [[texture(1)]],\n"
    "    sampler samplerPoint [[sampler(0)]], sampler samplerLinear [[sampler(1)]])\n"
    "{\n"
    "    float a = texLayers.sample(samplerLinear, float2(0.375f, 0.5f), 1, level(0.0f)).x;\n"
    "    float b = texLayers.sample(samplerPoint, float2(0.375f, 0.5f), 0, level(0.0f)).x;\n"
    "    float c = texLayers.read(uint2(1, 0), 1).x;\n"
    "    float d = texPlain.sample(samplerLinear, float2(0.625f, 0.5f), level(0.0f)).x;\n"
    "    return float4(a, b, c, d);\n"
    "}\n";

static const char COMPUTE_BUFFER_KINDS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 1 1 1\n"
    "struct Item { float4 value; };\n"
    "kernel void main0(device const float4 *t0 [[buffer(0)]], device const uint *t1 [[buffer(1)]],\n"
    "    device const uint *t2 [[buffer(2)]], device uint *u0 [[buffer(3)]], device uint *u1 [[buffer(4)]],\n"
    "    device uint *u2 [[buffer(5)]], device atomic_uint *u2_counter [[buffer(6)]],\n"
    "    device Item *u3 [[buffer(7)]], device atomic_uint *u3_counter [[buffer(8)]],\n"
    "    device Item *u4 [[buffer(9)]], device atomic_uint *u4_counter [[buffer(10)]])\n"
    "{\n"
    "    uint v = u0[0] + t1[0] + t2[0] + uint(t0[0].x);\n"
    "    u0[0] = v; u1[0] = v;\n"
    "    uint idx = atomic_fetch_add_explicit(u2_counter, 1u, memory_order_relaxed); u2[idx] = v;\n"
    "    uint c = atomic_fetch_sub_explicit(u4_counter, 1u, memory_order_relaxed); Item item = u4[c - 1u];\n"
    "    uint a = atomic_fetch_add_explicit(u3_counter, 1u, memory_order_relaxed); u3[a] = item;\n"
    "}\n";

static const char COMPUTE_BUFFER_COUNTERS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 64 1 1\n"
    "kernel void main0(device const uint *t0 [[buffer(0)]], device uint *u0 [[buffer(1)]],\n"
    "    device uint *u1 [[buffer(2)]], device atomic_uint *u1_counter [[buffer(3)]],\n"
    "    device uint *u2 [[buffer(4)]], device atomic_uint *u2_counter [[buffer(5)]],\n"
    "    device uint *u3 [[buffer(6)]], device atomic_uint *u3_counter [[buffer(7)]],\n"
    "    uint id [[thread_position_in_grid]])\n"
    "{\n"
    "    u0[id] = t0[id] ^ 0x5A5A5A5Au;\n"
    "    if ((id & 1u) == 0u) {\n"
    "        uint a = atomic_fetch_add_explicit(u1_counter, 1u, memory_order_relaxed); u1[a] = id;\n"
    "    }\n"
    "    uint c = atomic_fetch_sub_explicit(u2_counter, 1u, memory_order_relaxed);\n"
    "    uint idx = atomic_fetch_add_explicit(u3_counter, 1u, memory_order_relaxed);\n"
    "    u3[idx] = u2[c - 1u] + 1u;\n"
    "}\n";

static const char COMPUTE_SEMANTIC_POS_COLOR_VS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "struct VSIn { float3 position [[attribute(0)]]; float4 color [[attribute(1)]]; };\n"
    "struct VSOut { float4 position [[position]]; float4 color; };\n"
    "vertex VSOut main0(VSIn in [[stage_in]]) { VSOut o; o.position = float4(in.position, 1.0f); o.color = in.color; return o; }\n";

static const char COMPUTE_SEMANTIC_POS_ONLY_VS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "struct VSIn { float3 position [[attribute(0)]]; };\n"
    "struct VSOut { float4 position [[position]]; float4 color; };\n"
    "vertex VSOut main0(VSIn in [[stage_in]]) { VSOut o; o.position = float4(in.position, 1.0f); o.color = float4(0.0f, 1.0f, 0.0f, 1.0f); return o; }\n";

static const char COMPUTE_VERTEX_COLOR_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "struct VSOut { float4 position [[position]]; float4 color; };\n"
    "fragment float4 main0(VSOut in [[stage_in]]) { return in.color; }\n";

static const char COMPUTE_MRT_CB_COLORS_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "struct BlitMRTColors { float4 gColor0; float4 gColor1; float4 gColor2; };\n"
    "struct PSOut { float4 c0 [[color(0)]]; float4 c1 [[color(1)]]; float4 c2 [[color(2)]]; };\n"
    "fragment PSOut main0(constant BlitMRTColors &cb [[buffer(0)]])\n"
    "{ PSOut o; o.c0 = cb.gColor0; o.c1 = cb.gColor1; o.c2 = cb.gColor2; return o; }\n";

static const char COMPUTE_POINT_EXPAND_FULLSCREEN_GS_MSL_OSX[] = "";

static const char COMPUTE_COMBINE_HIGH_SLOT_SRV_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "struct VSOut { float4 position [[position]]; float4 vsColor; };\n"
    "fragment float4 main0(VSOut in [[stage_in]], texture2d<float> texLow [[texture(0)]],\n"
    "    texture2d<float> texHigh [[texture(9)]], sampler samplertexLow [[sampler(0)]], sampler samplertexHigh [[sampler(9)]])\n"
    "{\n"
    "    float r = texLow.sample(samplertexLow, float2(0.5f), level(0.0f)).x;\n"
    "    float g = texHigh.sample(samplertexHigh, float2(0.5f), level(0.0f)).y;\n"
    "    return float4(r, g, in.vsColor.z, 1.0f);\n"
    "}\n";

static const char COMPUTE_PS_UAV_WRITE_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "fragment float4 main0(device uint *u1 [[buffer(0)]])\n"
    "{ u1[0] = 0x13572468u; return float4(0.25f, 0.75f, 0.5f, 1.0f); }\n";

static const char COMPUTE_CS_UAV_WRITE_TEX_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "// tiny3d_thread_group_size 8 8 1\n"
    "kernel void main0(texture2d<float, access::write> u0 [[texture(0)]], uint2 gid [[thread_position_in_grid]])\n"
    "{ u0.write(float4(0.25f, 0.75f, 0.5f, 1.0f), gid); }\n";

static const char COMPUTE_VERTEX_COLOR_TWO_CB_PS_MSL_OSX[] =
    "#include <metal_stdlib>\nusing namespace metal;\n"
    "struct DynCB { float4 gMulColor; float4 gAddColor; };\n"
    "struct VSOut { float4 position [[position]]; float4 color; };\n"
    "fragment float4 main0(VSOut in [[stage_in]], constant DynCB &cb [[buffer(0)]])\n"
    "{ return clamp(in.color * cb.gMulColor + cb.gAddColor, 0.0f, 1.0f); }\n";

} // namespace ComputeGenerated
} // namespace Tiny3D
