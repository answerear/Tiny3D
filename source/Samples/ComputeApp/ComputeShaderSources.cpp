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

#include "ComputeShaderSources.h"


namespace
{
    // HLSL 的 cbuffer 必须写成 SPIRV-Cross 跨编译产物的形式：块名 type_<Block>、
    // 成员名 <Block>_<member>。D3D11 反射的 getOriginalName 按这个约定硬剥前缀，
    // 名字不合规时 substr 越界抛异常（T3DD3D11ContextBase.cpp:150-177）。
    // GL / GLES 侧的反射会容错处理前缀，故 GLSL 保持自然命名。
    //
    // ESSL 的 `#version` 必须是源码的第一个字符，连换行都不能有（桌面 GLSL 允许
    // 前面有空白和注释，ES profile 不允许）。所以 gles 串一律写成 `R"(#version
    // 310 es` 顶格起头，别顺手改成和 gl 串一样的换行缩进形式 —— 桌面上看不出来，
    // 只有真机会报 `'#version' : must occur first in shader`。
    const unsigned char kDummyVK[] = { 0x03, 0x02, 0x23, 0x07 };

    ComputeShaderSource make(const char *hlsl, const char *gl, const char *gles)
    {
        ComputeShaderSource src;
        src.hlsl = hlsl;
        src.gl = gl;
        src.gles = gles;
        src.vk = kDummyVK;
        src.vkSize = sizeof(kDummyVK);
        return src;
    }
}


ComputeShaderSource linearWriteSource()
{
    static const char *hlsl = R"(
RWStructuredBuffer<uint> gOutput : register(u0);
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    gOutput[id.x] = id.x * 2;
}
)";
    static const char *gl = R"(
#version 430
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
layout(std430, binding = 0) buffer gOutput { uint data[]; } gOutputBuf;
void main()
{
    gOutputBuf.data[gl_GlobalInvocationID.x] = gl_GlobalInvocationID.x * 2u;
}
)";
    static const char *gles = R"(#version 310 es
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
layout(std430, binding = 0) buffer gOutput { uint data[]; } gOutputBuf;
void main()
{
    gOutputBuf.data[gl_GlobalInvocationID.x] = gl_GlobalInvocationID.x * 2u;
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource saxpySource()
{
    static const char *hlsl = R"(
cbuffer type_SaxpyParams : register(b0)
{
    float4 SaxpyParams_gScale;
    float4 SaxpyParams_gBias;
};
StructuredBuffer<float4> gInput : register(t0);
RWStructuredBuffer<float4> gOutput : register(u0);
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    gOutput[id.x] = gInput[id.x] * SaxpyParams_gScale + SaxpyParams_gBias;
}
)";
    static const char *gl = R"(
#version 430
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
layout(std140, binding = 0) uniform SaxpyParams { vec4 gScale; vec4 gBias; };
layout(std430, binding = 0) readonly buffer gInput { vec4 data[]; } gInputBuf;
layout(std430, binding = 1) buffer gOutput { vec4 data[]; } gOutputBuf;
void main()
{
    uint i = gl_GlobalInvocationID.x;
    gOutputBuf.data[i] = gInputBuf.data[i] * gScale + gBias;
}
)";
    static const char *gles = R"(#version 310 es
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
layout(std140, binding = 0) uniform SaxpyParams { vec4 gScale; vec4 gBias; };
layout(std430, binding = 0) readonly buffer gInput { vec4 data[]; } gInputBuf;
layout(std430, binding = 1) buffer gOutput { vec4 data[]; } gOutputBuf;
void main()
{
    uint i = gl_GlobalInvocationID.x;
    gOutputBuf.data[i] = gInputBuf.data[i] * gScale + gBias;
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource rawTypedSource()
{
    static const char *hlsl = R"(
RWByteAddressBuffer gRaw : register(u0);
RWBuffer<float4> gTyped : register(u1);
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint i = id.x;
    gRaw.Store(i * 4, i ^ 0xA5A5A5A5u);
    gTyped[i] = float4((i & 255u) / 255.0f, 0.0f, 128.0f / 255.0f, 1.0f);
}
)";
    static const char *gl = R"(
#version 430
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
layout(std430, binding = 0) buffer gRaw { uint data[]; } gRawBuf;
layout(rgba8, binding = 1) uniform writeonly imageBuffer gTyped;
void main()
{
    uint i = gl_GlobalInvocationID.x;
    gRawBuf.data[i] = i ^ 0xA5A5A5A5u;
    imageStore(gTyped, int(i), vec4(float(i & 255u) / 255.0, 0.0, 128.0 / 255.0, 1.0));
}
)";
    static const char *gles = R"(#version 310 es
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
layout(std430, binding = 0) buffer gRaw { uint data[]; } gRawBuf;
layout(std430, binding = 1) buffer gTyped { vec4 data[]; } gTypedBuf;
void main()
{
    uint i = gl_GlobalInvocationID.x;
    gRawBuf.data[i] = i ^ 0xA5A5A5A5u;
    gTypedBuf.data[i] = vec4(float(i & 255u) / 255.0, 0.0, 128.0 / 255.0, 1.0);
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource reducePass0Source()
{
    static const char *hlsl = R"(
StructuredBuffer<uint> gInput : register(t0);
RWStructuredBuffer<uint> gPartial : register(u0);
groupshared uint gs[256];
[numthreads(256, 1, 1)]
void main(uint3 id : SV_DispatchThreadID, uint3 gid : SV_GroupID, uint gi : SV_GroupIndex)
{
    gs[gi] = gInput[id.x];
    GroupMemoryBarrierWithGroupSync();
    [unroll]
    for (uint stride = 128; stride > 0; stride >>= 1)
    {
        if (gi < stride) gs[gi] += gs[gi + stride];
        GroupMemoryBarrierWithGroupSync();
    }
    if (gi == 0) gPartial[gid.x] = gs[0];
}
)";
    static const char *gl = R"(
#version 430
layout(local_size_x = 256, local_size_y = 1, local_size_z = 1) in;
layout(std430, binding = 0) readonly buffer gInput { uint data[]; } gInputBuf;
layout(std430, binding = 1) buffer gPartial { uint data[]; } gPartialBuf;
shared uint gs[256];
void main()
{
    uint gi = gl_LocalInvocationIndex;
    gs[gi] = gInputBuf.data[gl_GlobalInvocationID.x];
    barrier();
    memoryBarrierShared();
    for (uint stride = 128u; stride > 0u; stride >>= 1u)
    {
        if (gi < stride) gs[gi] += gs[gi + stride];
        barrier();
        memoryBarrierShared();
    }
    if (gi == 0u) gPartialBuf.data[gl_WorkGroupID.x] = gs[0];
}
)";
    static const char *gles = R"(#version 310 es
layout(local_size_x = 256, local_size_y = 1, local_size_z = 1) in;
layout(std430, binding = 0) readonly buffer gInput { uint data[]; } gInputBuf;
layout(std430, binding = 1) buffer gPartial { uint data[]; } gPartialBuf;
shared uint gs[256];
void main()
{
    uint gi = gl_LocalInvocationIndex;
    gs[gi] = gInputBuf.data[gl_GlobalInvocationID.x];
    barrier();
    memoryBarrierShared();
    for (uint stride = 128u; stride > 0u; stride >>= 1u)
    {
        if (gi < stride) gs[gi] += gs[gi + stride];
        barrier();
        memoryBarrierShared();
    }
    if (gi == 0u) gPartialBuf.data[gl_WorkGroupID.x] = gs[0];
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource reducePass1Source()
{
    static const char *hlsl = R"(
RWStructuredBuffer<uint> gPartial : register(u0);
RWStructuredBuffer<uint> gResult : register(u1);
groupshared uint gs[256];
[numthreads(256, 1, 1)]
void main(uint3 id : SV_DispatchThreadID, uint gi : SV_GroupIndex)
{
    gs[gi] = gPartial[id.x];
    GroupMemoryBarrierWithGroupSync();
    [unroll]
    for (uint stride = 128; stride > 0; stride >>= 1)
    {
        if (gi < stride) gs[gi] += gs[gi + stride];
        GroupMemoryBarrierWithGroupSync();
    }
    if (gi == 0) gResult[0] = gs[0];
}
)";
    static const char *gl = R"(
#version 430
layout(local_size_x = 256, local_size_y = 1, local_size_z = 1) in;
layout(std430, binding = 0) buffer gPartial { uint data[]; } gPartialBuf;
layout(std430, binding = 1) buffer gResult { uint data[]; } gResultBuf;
shared uint gs[256];
void main()
{
    uint gi = gl_LocalInvocationIndex;
    gs[gi] = gPartialBuf.data[gl_GlobalInvocationID.x];
    barrier();
    memoryBarrierShared();
    for (uint stride = 128u; stride > 0u; stride >>= 1u)
    {
        if (gi < stride) gs[gi] += gs[gi + stride];
        barrier();
        memoryBarrierShared();
    }
    if (gi == 0u) gResultBuf.data[0] = gs[0];
}
)";
    static const char *gles = R"(#version 310 es
layout(local_size_x = 256, local_size_y = 1, local_size_z = 1) in;
layout(std430, binding = 0) buffer gPartial { uint data[]; } gPartialBuf;
layout(std430, binding = 1) buffer gResult { uint data[]; } gResultBuf;
shared uint gs[256];
void main()
{
    uint gi = gl_LocalInvocationIndex;
    gs[gi] = gPartialBuf.data[gl_GlobalInvocationID.x];
    barrier();
    memoryBarrierShared();
    for (uint stride = 128u; stride > 0u; stride >>= 1u)
    {
        if (gi < stride) gs[gi] += gs[gi + stride];
        barrier();
        memoryBarrierShared();
    }
    if (gi == 0u) gResultBuf.data[0] = gs[0];
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource textureWriteSource()
{
    static const char *hlsl = R"(
RWTexture2D<float4> gOutput : register(u0);
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    gOutput[id.xy] = float4(id.x / 255.0f, id.y / 255.0f, 128.0f / 255.0f, 1.0f);
}
)";
    static const char *gl = R"(
#version 430
layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;
layout(rgba8, binding = 0) uniform writeonly image2D gOutput;
void main()
{
    uvec2 id = gl_GlobalInvocationID.xy;
    imageStore(gOutput, ivec2(id), vec4(float(id.x) / 255.0, float(id.y) / 255.0, 128.0 / 255.0, 1.0));
}
)";
    static const char *gles = R"(#version 310 es
layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;
layout(rgba8, binding = 0) uniform highp writeonly image2D gOutput;
void main()
{
    uvec2 id = gl_GlobalInvocationID.xy;
    imageStore(gOutput, ivec2(id), vec4(float(id.x) / 255.0, float(id.y) / 255.0, 128.0 / 255.0, 1.0));
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource reflectProbeSource()
{
    static const char *hlsl = R"(
StructuredBuffer<float4> gStructuredSRV : register(t0);
ByteAddressBuffer gByteSRV : register(t1);
RWStructuredBuffer<uint> gStructuredUAV : register(u0);
RWByteAddressBuffer gByteUAV : register(u1);
RWTexture2D<float4> gTextureUAV : register(u2);
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    // 本用例只查反射结果，不查计算结果，但 fxc 会把「多线程无条件写同一元素」
    // 判成 X3694 race condition 直接编译失败，所以把标量写收敛到 0 号线程。
    if (id.x == 0 && id.y == 0)
    {
        uint v = gStructuredUAV[0] + gByteSRV.Load(0) + (uint)gStructuredSRV[0].x;
        gStructuredUAV[0] = v;
        gByteUAV.Store(0, v);
    }
    gTextureUAV[id.xy] = float4(0, 0, 0, 1);
}
)";
    static const char *gl = R"(
#version 430
layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;
layout(std430, binding = 0) readonly buffer gStructuredSRV { vec4 data[]; } gStructuredSRVBuf;
layout(std430, binding = 1) readonly buffer gByteSRV { uint data[]; } gByteSRVBuf;
layout(std430, binding = 2) buffer gStructuredUAV { uint data[]; } gStructuredUAVBuf;
layout(std430, binding = 3) buffer gByteUAV { uint data[]; } gByteUAVBuf;
layout(rgba8, binding = 2) uniform writeonly image2D gTextureUAV;
void main()
{
    uvec2 id = gl_GlobalInvocationID.xy;
    if (id.x == 0u && id.y == 0u)
    {
        uint v = gStructuredUAVBuf.data[0] + gByteSRVBuf.data[0] + uint(gStructuredSRVBuf.data[0].x);
        gStructuredUAVBuf.data[0] = v;
        gByteUAVBuf.data[0] = v;
    }
    imageStore(gTextureUAV, ivec2(id), vec4(0.0, 0.0, 0.0, 1.0));
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource makeArgsSource()
{
    static const char *hlsl = R"(
RWByteAddressBuffer gArgs : register(u0);
[numthreads(1, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    gArgs.Store(0, 4);
    gArgs.Store(4, 1);
    gArgs.Store(8, 1);
}
)";
    static const char *gl = R"(
#version 430
layout(local_size_x = 1, local_size_y = 1, local_size_z = 1) in;
layout(std430, binding = 0) buffer gArgs { uint data[]; } gArgsBuf;
void main()
{
    gArgsBuf.data[0] = 4u;
    gArgsBuf.data[1] = 1u;
    gArgsBuf.data[2] = 1u;
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource filterCountSource()
{
    static const char *hlsl = R"(
RWStructuredBuffer<uint> gVisible : register(u0);
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= 1024) return;
    if ((id.x & 1u) == 0u)
    {
        uint idx = gVisible.IncrementCounter();
        gVisible[idx] = id.x;
    }
}
)";
    static const char *gl = R"(
#version 430
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
layout(binding = 0, offset = 0) uniform atomic_uint gCounter;
layout(std430, binding = 0) buffer gVisible { uint data[]; } gVisibleBuf;
void main()
{
    uint i = gl_GlobalInvocationID.x;
    if (i >= 1024u) return;
    if ((i & 1u) == 0u)
    {
        uint idx = atomicCounterIncrement(gCounter);
        gVisibleBuf.data[idx] = i;
    }
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource vertexBufferReadSource()
{
    static const char *hlsl = R"(
ByteAddressBuffer gInputVB : register(t0);
RWStructuredBuffer<uint> gOutput : register(u0);
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint v = gInputVB.Load(id.x * 4);
    gOutput[id.x] = v ^ 0x5A5A5A5Au;
}
)";
    static const char *gl = R"(
#version 430
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
layout(std430, binding = 0) readonly buffer gInputVB { uint data[]; } gInputVBBuf;
layout(std430, binding = 1) buffer gOutput { uint data[]; } gOutputBuf;
void main()
{
    uint i = gl_GlobalInvocationID.x;
    gOutputBuf.data[i] = gInputVBBuf.data[i] ^ 0x5A5A5A5Au;
}
)";
    static const char *gles = R"(#version 310 es
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
layout(std430, binding = 0) readonly buffer gInputVB { uint data[]; } gInputVBBuf;
layout(std430, binding = 1) buffer gOutput { uint data[]; } gOutputBuf;
void main()
{
    uint i = gl_GlobalInvocationID.x;
    gOutputBuf.data[i] = gInputVBBuf.data[i] ^ 0x5A5A5A5Au;
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource structuredReadSource()
{
    static const char *hlsl = R"(
StructuredBuffer<uint> gInput : register(t0);
RWStructuredBuffer<uint> gOutput : register(u0);
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    gOutput[id.x] = gInput[id.x] ^ 0x5A5A5A5Au;
}
)";
    static const char *gl = R"(
#version 430
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
layout(std430, binding = 0) readonly buffer gInput { uint data[]; } gInputBuf;
layout(std430, binding = 1) buffer gOutput { uint data[]; } gOutputBuf;
void main()
{
    uint i = gl_GlobalInvocationID.x;
    gOutputBuf.data[i] = gInputBuf.data[i] ^ 0x5A5A5A5Au;
}
)";
    static const char *gles = R"(#version 310 es
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
layout(std430, binding = 0) readonly buffer gInput { uint data[]; } gInputBuf;
layout(std430, binding = 1) buffer gOutput { uint data[]; } gOutputBuf;
void main()
{
    uint i = gl_GlobalInvocationID.x;
    gOutputBuf.data[i] = gInputBuf.data[i] ^ 0x5A5A5A5Au;
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource particleUpdateSource()
{
    static const char *hlsl = R"(
struct Particle { float3 position; float life; float3 velocity; float size; };
cbuffer type_ParticleParams : register(b0)
{
    float4 ParticleParams_gTimeParams;
    float4 ParticleParams_gAttractor;
};
RWStructuredBuffer<Particle> gParticles : register(u0);
[numthreads(256, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    Particle p = gParticles[id.x];
    float dt = ParticleParams_gTimeParams.x;
    float3 dir = ParticleParams_gAttractor.xyz - p.position;
    float len2 = dot(dir, dir) + 1e-4f;
    p.velocity += dir * (rsqrt(len2) * ParticleParams_gAttractor.w * dt);
    p.velocity *= 0.98f;
    p.position += p.velocity * dt;
    p.life -= dt;
    if (p.life < 0.0f)
    {
        p.life = 4.0f + frac(ParticleParams_gTimeParams.y + id.x * 0.017f) * 4.0f;
        p.position = float3(frac(id.x * 0.0123f) * 8.0f - 4.0f,
                            frac(id.x * 0.0456f) * 8.0f - 4.0f,
                            frac(id.x * 0.0789f) * 8.0f - 4.0f);
        p.velocity = float3(0, 0, 0);
    }
    gParticles[id.x] = p;
}
)";
    static const char *gl = R"(
#version 430
layout(local_size_x = 256, local_size_y = 1, local_size_z = 1) in;
struct Particle { vec3 position; float life; vec3 velocity; float size; };
layout(std140, binding = 0) uniform ParticleParams { vec4 gTimeParams; vec4 gAttractor; };
layout(std430, binding = 0) buffer gParticles { Particle data[]; } gParticleBuf;
void main()
{
    uint i = gl_GlobalInvocationID.x;
    Particle p = gParticleBuf.data[i];
    float dt = gTimeParams.x;
    vec3 dir = gAttractor.xyz - p.position;
    float len2 = dot(dir, dir) + 1e-4;
    p.velocity += dir * (inversesqrt(len2) * gAttractor.w * dt);
    p.velocity *= 0.98;
    p.position += p.velocity * dt;
    p.life -= dt;
    if (p.life < 0.0)
    {
        p.life = 4.0 + fract(gTimeParams.y + float(i) * 0.017) * 4.0;
        p.position = vec3(fract(float(i) * 0.0123) * 8.0 - 4.0,
                          fract(float(i) * 0.0456) * 8.0 - 4.0,
                          fract(float(i) * 0.0789) * 8.0 - 4.0);
        p.velocity = vec3(0.0);
    }
    gParticleBuf.data[i] = p;
}
)";
    static const char *gles = R"(#version 310 es
layout(local_size_x = 256, local_size_y = 1, local_size_z = 1) in;
struct Particle { vec3 position; float life; vec3 velocity; float size; };
layout(std140, binding = 0) uniform ParticleParams { vec4 gTimeParams; vec4 gAttractor; };
layout(std430, binding = 0) buffer gParticles { Particle data[]; } gParticleBuf;
void main()
{
    uint i = gl_GlobalInvocationID.x;
    Particle p = gParticleBuf.data[i];
    float dt = gTimeParams.x;
    vec3 dir = gAttractor.xyz - p.position;
    float len2 = dot(dir, dir) + 1e-4;
    p.velocity += dir * (inversesqrt(len2) * gAttractor.w * dt);
    p.velocity *= 0.98;
    p.position += p.velocity * dt;
    p.life -= dt;
    if (p.life < 0.0)
    {
        p.life = 4.0 + fract(gTimeParams.y + float(i) * 0.017) * 4.0;
        p.position = vec3(fract(float(i) * 0.0123) * 8.0 - 4.0,
                          fract(float(i) * 0.0456) * 8.0 - 4.0,
                          fract(float(i) * 0.0789) * 8.0 - 4.0);
        p.velocity = vec3(0.0);
    }
    gParticleBuf.data[i] = p;
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource particleCullSource()
{
    static const char *hlsl = R"(
struct Particle { float3 position; float life; float3 velocity; float size; };
cbuffer type_CullParams : register(b0)
{
    row_major float4x4 CullParams_gViewProj;
    float4 CullParams_gClipScale;
};
StructuredBuffer<Particle> gParticles : register(t0);
RWStructuredBuffer<uint> gVisible : register(u0);
[numthreads(256, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    Particle p = gParticles[id.x];
    float4 clip = mul(CullParams_gViewProj, float4(p.position, 1.0f));
    float w = clip.w;
    float s = CullParams_gClipScale.x * w;
    bool visible = (abs(clip.x) <= s) && (abs(clip.y) <= s) && (clip.z >= 0.0f) && (clip.z <= w);
    if (visible)
    {
        uint idx = gVisible.IncrementCounter();
        gVisible[idx] = id.x;
    }
}
)";
    static const char *gl = R"(
#version 430
layout(local_size_x = 256, local_size_y = 1, local_size_z = 1) in;
struct Particle { vec3 position; float life; vec3 velocity; float size; };
layout(std140, binding = 0) uniform CullParams { mat4 gViewProj; vec4 gClipScale; };
layout(std430, binding = 0) readonly buffer gParticles { Particle data[]; } gParticleBuf;
layout(binding = 1, offset = 0) uniform atomic_uint gCounter;
layout(std430, binding = 1) buffer gVisible { uint data[]; } gVisibleBuf;
void main()
{
    uint i = gl_GlobalInvocationID.x;
    Particle p = gParticleBuf.data[i];
    vec4 clip = gViewProj * vec4(p.position, 1.0);
    float w = clip.w;
    float s = gClipScale.x * w;
    bool visible = (abs(clip.x) <= s) && (abs(clip.y) <= s) && (clip.z >= 0.0) && (clip.z <= w);
    if (visible)
    {
        uint idx = atomicCounterIncrement(gCounter);
        gVisibleBuf.data[idx] = i;
    }
}
)";
    static const char *gles = R"(#version 310 es
layout(local_size_x = 256, local_size_y = 1, local_size_z = 1) in;
struct Particle { vec3 position; float life; vec3 velocity; float size; };
layout(std140, binding = 0) uniform CullParams { mat4 gViewProj; vec4 gClipScale; };
layout(std430, binding = 0) readonly buffer gParticles { Particle data[]; } gParticleBuf;
layout(binding = 1, offset = 0) uniform atomic_uint gCounter;
layout(std430, binding = 1) buffer gVisible { uint data[]; } gVisibleBuf;
void main()
{
    uint i = gl_GlobalInvocationID.x;
    Particle p = gParticleBuf.data[i];
    vec4 clip = gViewProj * vec4(p.position, 1.0);
    float w = clip.w;
    float s = gClipScale.x * w;
    bool visible = (abs(clip.x) <= s) && (abs(clip.y) <= s) && (clip.z >= 0.0) && (clip.z <= w);
    if (visible)
    {
        uint idx = atomicCounterIncrement(gCounter);
        gVisibleBuf.data[idx] = i;
    }
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource particleDrawVSSource()
{
    static const char *hlsl = R"(
struct Particle { float3 position; float life; float3 velocity; float size; };
cbuffer type_DrawParams : register(b0)
{
    row_major float4x4 DrawParams_gView;
    row_major float4x4 DrawParams_gProj;
    row_major float4x4 DrawParams_gViewProj;
    float4 DrawParams_gMode;
};
StructuredBuffer<Particle> gParticles : register(t0);
StructuredBuffer<uint> gVisible : register(t1);
struct VertexOutput { float4 position : SV_POSITION; float4 color : COLOR0; };
VertexOutput main(uint vid : SV_VertexID, uint iid : SV_InstanceID)
{
    uint particleIndex = (DrawParams_gMode.x > 0.5f) ? gVisible[iid] : iid;
    Particle p = gParticles[particleIndex];
    float2 corners[6] = { float2(-1,-1), float2(1,-1), float2(1,1), float2(-1,-1), float2(1,1), float2(-1,1) };
    float2 corner = corners[vid % 6];
    float3 camRight = float3(DrawParams_gView._11, DrawParams_gView._12, DrawParams_gView._13);
    float3 camUp    = float3(DrawParams_gView._21, DrawParams_gView._22, DrawParams_gView._23);
    float3 world = p.position + (camRight * corner.x + camUp * corner.y) * p.size;
    VertexOutput o;
    o.position = mul(DrawParams_gViewProj, float4(world, 1.0f));
    float t = saturate(p.life * 0.25f);
    o.color = float4(t, 0.6f, 1.0f - t, 1.0f);
    return o;
}
)";
    static const char *gl = R"(
#version 430
struct Particle { vec3 position; float life; vec3 velocity; float size; };
layout(std140, binding = 0) uniform DrawParams { mat4 gView; mat4 gProj; mat4 gViewProj; vec4 gMode; };
layout(std430, binding = 0) readonly buffer gParticles { Particle data[]; } gParticleBuf;
layout(std430, binding = 1) readonly buffer gVisible { uint data[]; } gVisibleBuf;
out vec4 vColor;
void main()
{
    uint iid = uint(gl_InstanceID);
    uint vid = uint(gl_VertexID);
    uint particleIndex = (gMode.x > 0.5) ? gVisibleBuf.data[iid] : iid;
    Particle p = gParticleBuf.data[particleIndex];
    vec2 corners[6] = vec2[](vec2(-1.0,-1.0), vec2(1.0,-1.0), vec2(1.0,1.0), vec2(-1.0,-1.0), vec2(1.0,1.0), vec2(-1.0,1.0));
    vec2 corner = corners[vid % 6u];
    vec3 camRight = vec3(gView[0][0], gView[0][1], gView[0][2]);
    vec3 camUp    = vec3(gView[1][0], gView[1][1], gView[1][2]);
    vec3 world = p.position + (camRight * corner.x + camUp * corner.y) * p.size;
    gl_Position = gViewProj * vec4(world, 1.0);
    float t = clamp(p.life * 0.25, 0.0, 1.0);
    vColor = vec4(t, 0.6, 1.0 - t, 1.0);
}
)";
    static const char *gles = R"(#version 310 es
struct Particle { vec3 position; float life; vec3 velocity; float size; };
layout(std140, binding = 0) uniform DrawParams { mat4 gView; mat4 gProj; mat4 gViewProj; vec4 gMode; };
layout(std430, binding = 0) readonly buffer gParticles { Particle data[]; } gParticleBuf;
layout(std430, binding = 1) readonly buffer gVisible { uint data[]; } gVisibleBuf;
out vec4 vColor;
void main()
{
    uint iid = uint(gl_InstanceID);
    uint vid = uint(gl_VertexID);
    uint particleIndex = (gMode.x > 0.5) ? gVisibleBuf.data[iid] : iid;
    Particle p = gParticleBuf.data[particleIndex];
    vec2 corners[6] = vec2[](vec2(-1.0,-1.0), vec2(1.0,-1.0), vec2(1.0,1.0), vec2(-1.0,-1.0), vec2(1.0,1.0), vec2(-1.0,1.0));
    vec2 corner = corners[vid % 6u];
    vec3 camRight = vec3(gView[0][0], gView[0][1], gView[0][2]);
    vec3 camUp    = vec3(gView[1][0], gView[1][1], gView[1][2]);
    vec3 world = p.position + (camRight * corner.x + camUp * corner.y) * p.size;
    gl_Position = gViewProj * vec4(world, 1.0);
    float t = clamp(p.life * 0.25, 0.0, 1.0);
    vColor = vec4(t, 0.6, 1.0 - t, 1.0);
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource particleDrawCpuVSSource()
{
    static const char *hlsl = R"(
cbuffer type_DrawParams : register(b0)
{
    row_major float4x4 DrawParams_gView;
    row_major float4x4 DrawParams_gProj;
    row_major float4x4 DrawParams_gViewProj;
    float4 DrawParams_gMode;
};
struct VSIn
{
    float3 position : POSITION;
    float  life : TEXCOORD0;
    float3 velocity : TEXCOORD1;
    float  size : TEXCOORD2;
};
struct VertexOutput { float4 position : SV_POSITION; float4 color : COLOR0; };
VertexOutput main(VSIn input, uint vid : SV_VertexID)
{
    float2 corners[6] = { float2(-1,-1), float2(1,-1), float2(1,1), float2(-1,-1), float2(1,1), float2(-1,1) };
    float2 corner = corners[vid % 6];
    float3 camRight = float3(DrawParams_gView._11, DrawParams_gView._12, DrawParams_gView._13);
    float3 camUp    = float3(DrawParams_gView._21, DrawParams_gView._22, DrawParams_gView._23);
    float3 world = input.position + (camRight * corner.x + camUp * corner.y) * input.size;
    VertexOutput o;
    o.position = mul(DrawParams_gViewProj, float4(world, 1.0f));
    float t = saturate(input.life * 0.25f);
    o.color = float4(t, 0.6f, 1.0f - t, 1.0f);
    return o;
}
)";
    static const char *gl = R"(
#version 430
layout(std140, binding = 0) uniform DrawParams { mat4 gView; mat4 gProj; mat4 gViewProj; vec4 gMode; };
layout(location = 0) in vec3 inPosition;
layout(location = 1) in float inLife;
layout(location = 2) in vec3 inVelocity;
layout(location = 3) in float inSize;
out vec4 vColor;
void main()
{
    uint vid = uint(gl_VertexID);
    vec2 corners[6] = vec2[](vec2(-1.0,-1.0), vec2(1.0,-1.0), vec2(1.0,1.0), vec2(-1.0,-1.0), vec2(1.0,1.0), vec2(-1.0,1.0));
    vec2 corner = corners[vid % 6u];
    vec3 camRight = vec3(gView[0][0], gView[0][1], gView[0][2]);
    vec3 camUp    = vec3(gView[1][0], gView[1][1], gView[1][2]);
    vec3 world = inPosition + (camRight * corner.x + camUp * corner.y) * inSize;
    gl_Position = gViewProj * vec4(world, 1.0);
    float t = clamp(inLife * 0.25, 0.0, 1.0);
    vColor = vec4(t, 0.6, 1.0 - t, 1.0);
}
)";
    static const char *gles = R"(#version 310 es
layout(std140, binding = 0) uniform DrawParams { mat4 gView; mat4 gProj; mat4 gViewProj; vec4 gMode; };
layout(location = 0) in vec3 inPosition;
layout(location = 1) in float inLife;
layout(location = 2) in vec3 inVelocity;
layout(location = 3) in float inSize;
out vec4 vColor;
void main()
{
    uint vid = uint(gl_VertexID);
    vec2 corners[6] = vec2[](vec2(-1.0,-1.0), vec2(1.0,-1.0), vec2(1.0,1.0), vec2(-1.0,-1.0), vec2(1.0,1.0), vec2(-1.0,1.0));
    vec2 corner = corners[vid % 6u];
    vec3 camRight = vec3(gView[0][0], gView[0][1], gView[0][2]);
    vec3 camUp    = vec3(gView[1][0], gView[1][1], gView[1][2]);
    vec3 world = inPosition + (camRight * corner.x + camUp * corner.y) * inSize;
    gl_Position = gViewProj * vec4(world, 1.0);
    float t = clamp(inLife * 0.25, 0.0, 1.0);
    vColor = vec4(t, 0.6, 1.0 - t, 1.0);
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource particleDrawPSSource()
{
    static const char *hlsl = R"(
struct VertexOutput { float4 position : SV_POSITION; float4 color : COLOR0; };
float4 main(VertexOutput input) : SV_TARGET
{
    return input.color;
}
)";
    static const char *gl = R"(
#version 430
in vec4 vColor;
out vec4 fragColor;
void main()
{
    fragColor = vColor;
}
)";
    static const char *gles = R"(#version 310 es
precision mediump float;
in vec4 vColor;
out vec4 fragColor;
void main()
{
    fragColor = vColor;
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource fullscreenVSSource()
{
    static const char *hlsl = R"(
struct VSIn { float3 position : POSITION; };
struct VertexOutput { float4 position : SV_POSITION; };
VertexOutput main(VSIn input)
{
    VertexOutput o;
    o.position = float4(input.position, 1.0f);
    return o;
}
)";
    static const char *gl = R"(
#version 430
layout(location = 0) in vec3 inPosition;
void main()
{
    gl_Position = vec4(inPosition, 1.0);
}
)";
    static const char *gles = R"(#version 310 es
layout(location = 0) in vec3 inPosition;
void main()
{
    gl_Position = vec4(inPosition, 1.0);
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource solidGreenPSSource()
{
    static const char *hlsl = R"(
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    return float4(0.0f, 1.0f, 0.0f, 1.0f);
}
)";
    static const char *gl = R"(
#version 430
out vec4 fragColor;
void main()
{
    fragColor = vec4(0.0, 1.0, 0.0, 1.0);
}
)";
    static const char *gles = R"(#version 310 es
precision mediump float;
out vec4 fragColor;
void main()
{
    fragColor = vec4(0.0, 1.0, 0.0, 1.0);
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource solidWhitePSSource()
{
    static const char *hlsl = R"(
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    return float4(1.0f, 1.0f, 1.0f, 1.0f);
}
)";
    static const char *gl = R"(
#version 430
out vec4 fragColor;
void main()
{
    fragColor = vec4(1.0, 1.0, 1.0, 1.0);
}
)";
    static const char *gles = R"(#version 310 es
precision mediump float;
out vec4 fragColor;
void main()
{
    fragColor = vec4(1.0, 1.0, 1.0, 1.0);
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource solidRedPSSource()
{
    static const char *hlsl = R"(
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    return float4(1.0f, 0.0f, 0.0f, 1.0f);
}
)";
    static const char *gl = R"(
#version 430
out vec4 fragColor;
void main()
{
    fragColor = vec4(1.0, 0.0, 0.0, 1.0);
}
)";
    static const char *gles = R"(#version 310 es
precision mediump float;
out vec4 fragColor;
void main()
{
    fragColor = vec4(1.0, 0.0, 0.0, 1.0);
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource solidBluePSSource()
{
    static const char *hlsl = R"(
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    return float4(0.0f, 0.0f, 1.0f, 1.0f);
}
)";
    static const char *gl = R"(
#version 430
out vec4 fragColor;
void main()
{
    fragColor = vec4(0.0, 0.0, 1.0, 1.0);
}
)";
    static const char *gles = R"(#version 310 es
precision mediump float;
out vec4 fragColor;
void main()
{
    fragColor = vec4(0.0, 0.0, 1.0, 1.0);
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource sampleOutsidePSSource()
{
    // UV 落在 [0,1] 之外，Border 寻址下只会取到 BorderColor
    static const char *hlsl = R"(
Texture2D srcTex : register(t0);
SamplerState samplersrcTex : register(s0);
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    return srcTex.SampleLevel(samplersrcTex, float2(1.5f, 1.5f), 0.0f);
}
)";
    static const char *gl = R"(
#version 430
layout(binding = 0) uniform sampler2D srcTex;
out vec4 fragColor;
void main()
{
    fragColor = textureLod(srcTex, vec2(1.5, 1.5), 0.0);
}
)";
    static const char *gles = R"(#version 310 es
precision mediump float;
uniform highp sampler2D srcTex;
out vec4 fragColor;
void main()
{
    fragColor = textureLod(srcTex, vec2(1.5, 1.5), 0.0);
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource sampleCenterPSSource()
{
    static const char *hlsl = R"(
Texture2D srcTex : register(t0);
SamplerState samplersrcTex : register(s0);
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    return srcTex.SampleLevel(samplersrcTex, float2(0.5f, 0.5f), 0.0f);
}
)";
    static const char *gl = R"(
#version 430
layout(binding = 0) uniform sampler2D srcTex;
out vec4 fragColor;
void main()
{
    fragColor = textureLod(srcTex, vec2(0.5, 0.5), 0.0);
}
)";
    static const char *gles = R"(#version 310 es
precision mediump float;
uniform highp sampler2D srcTex;
out vec4 fragColor;
void main()
{
    fragColor = textureLod(srcTex, vec2(0.5, 0.5), 0.0);
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource sampleTextureVSSource()
{
    // 全屏三角形 VS，额外在 VS 里采样 t0 / s0 的中心并传给 PS
    static const char *hlsl = R"(
Texture2D vsTex : register(t0);
SamplerState samplervsTex : register(s0);
struct VSIn { float3 position : POSITION; };
struct VertexOutput
{
    float4 position : SV_POSITION;
    float4 vsColor : TEXCOORD0;
};
VertexOutput main(VSIn input)
{
    VertexOutput o;
    o.position = float4(input.position, 1.0f);
    o.vsColor = vsTex.SampleLevel(samplervsTex, float2(0.5f, 0.5f), 0.0f);
    return o;
}
)";
    static const char *gl = R"(
#version 430
layout(location = 0) in vec3 inPosition;
layout(binding = 0) uniform sampler2D vsTex;
layout(location = 0) out vec4 vsColor;
void main()
{
    gl_Position = vec4(inPosition, 1.0);
    vsColor = textureLod(vsTex, vec2(0.5, 0.5), 0.0);
}
)";
    static const char *gles = R"(#version 310 es
layout(location = 0) in vec3 inPosition;
uniform highp sampler2D vsTex;
layout(location = 0) out vec4 vsColor;
void main()
{
    gl_Position = vec4(inPosition, 1.0);
    vsColor = textureLod(vsTex, vec2(0.5, 0.5), 0.0);
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource combineStageTexturesPSSource()
{
    // R 取 PS 自己 t0 的红通道，G 取 VS 传来的绿通道
    static const char *hlsl = R"(
Texture2D psTex : register(t0);
SamplerState samplerpsTex : register(s0);
float4 main(float4 position : SV_POSITION, float4 vsColor : TEXCOORD0) : SV_TARGET
{
    float4 c = psTex.SampleLevel(samplerpsTex, float2(0.5f, 0.5f), 0.0f);
    return float4(c.r, vsColor.g, 0.0f, 1.0f);
}
)";
    static const char *gl = R"(
#version 430
layout(binding = 0) uniform sampler2D psTex;
layout(location = 0) in vec4 vsColor;
out vec4 fragColor;
void main()
{
    vec4 c = textureLod(psTex, vec2(0.5, 0.5), 0.0);
    fragColor = vec4(c.r, vsColor.g, 0.0, 1.0);
}
)";
    static const char *gles = R"(#version 310 es
precision mediump float;
uniform highp sampler2D psTex;
layout(location = 0) in vec4 vsColor;
out vec4 fragColor;
void main()
{
    vec4 c = textureLod(psTex, vec2(0.5, 0.5), 0.0);
    fragColor = vec4(c.r, vsColor.g, 0.0, 1.0);
}
)";
    return make(hlsl, gl, gles);
}

ComputeShaderSource msaaTextureInfoPSSource()
{
    // 输出 t0 的 (采样数 / 8, 宽 / 64, 高 / 64, 1)。纹理没有内容，只查询维度
    static const char *hlsl = R"(
Texture2DMS<float4> msTex : register(t0);
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    uint w, h, samples;
    msTex.GetDimensions(w, h, samples);
    return float4(samples / 8.0f, w / 64.0f, h / 64.0f, 1.0f);
}
)";
    // textureSamples 需要 GLSL 4.50
    static const char *gl = R"(
#version 450
layout(binding = 0) uniform sampler2DMS msTex;
out vec4 fragColor;
void main()
{
    ivec2 size = textureSize(msTex);
    int samples = textureSamples(msTex);
    fragColor = vec4(float(samples) / 8.0, float(size.x) / 64.0, float(size.y) / 64.0, 1.0);
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource msaaArrayTextureInfoPSSource()
{
    // 输出 t0 的 (采样数 / 8, 宽 / 64, 高 / 64, 层数 / 8)
    static const char *hlsl = R"(
Texture2DMSArray<float4> msTex : register(t0);
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    uint w, h, layers, samples;
    msTex.GetDimensions(w, h, layers, samples);
    return float4(samples / 8.0f, w / 64.0f, h / 64.0f, layers / 8.0f);
}
)";
    static const char *gl = R"(
#version 450
layout(binding = 0) uniform sampler2DMSArray msTex;
out vec4 fragColor;
void main()
{
    ivec3 size = textureSize(msTex);
    int samples = textureSamples(msTex);
    fragColor = vec4(float(samples) / 8.0, float(size.x) / 64.0, float(size.y) / 64.0, float(size.z) / 8.0);
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource cbSlotsCSSource()
{
    // 元素 0 写 b0（CBSlotA）的值，元素 1 写 b1（CBSlotB）的值
    static const char *hlsl = R"(
cbuffer type_CBSlotA : register(b0)
{
    float4 CBSlotA_gValueA;
};
cbuffer type_CBSlotB : register(b1)
{
    float4 CBSlotB_gValueB;
};
RWStructuredBuffer<float4> gOutput : register(u0);
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    if (id.x == 0)
        gOutput[0] = CBSlotA_gValueA;
    else if (id.x == 1)
        gOutput[1] = CBSlotB_gValueB;
}
)";
    static const char *gl = R"(
#version 430
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;
layout(std140, binding = 0) uniform CBSlotA { vec4 gValueA; };
layout(std140, binding = 1) uniform CBSlotB { vec4 gValueB; };
layout(std430, binding = 0) buffer gOutput { vec4 data[]; } gOutputBuf;
void main()
{
    uint i = gl_GlobalInvocationID.x;
    if (i == 0u)
        gOutputBuf.data[0] = gValueA;
    else if (i == 1u)
        gOutputBuf.data[1] = gValueB;
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource cbSlotColorPSSource()
{
    // 直接输出 b0（CBSlotA）的值，cbuffer 与 cbSlotsCSSource 的 b0 同名
    static const char *hlsl = R"(
cbuffer type_CBSlotA : register(b0)
{
    float4 CBSlotA_gValueA;
};
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    return CBSlotA_gValueA;
}
)";
    static const char *gl = R"(
#version 430
layout(std140, binding = 0) uniform CBSlotA { vec4 gValueA; };
out vec4 fragColor;
void main()
{
    fragColor = gValueA;
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource twoSamplersPSSource()
{
    // 同一张纹理 t0 分别用 s0、s1 在 u = 0.375 处采样，R 取 s0 的结果，G 取 s1 的结果。
    // GL 版写成两个合并采样器，用旧版 HLSLCross 不带寄存器号的名字，覆盖旧资源按顺序编号的路径
    static const char *hlsl = R"(
Texture2D srcTex : register(t0);
SamplerState samplersrcTex : register(s0);
SamplerState samplerSecond : register(s1);
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    float a = srcTex.SampleLevel(samplersrcTex, float2(0.375f, 0.5f), 0.0f).r;
    float b = srcTex.SampleLevel(samplerSecond, float2(0.375f, 0.5f), 0.0f).r;
    return float4(a, b, 0.0f, 1.0f);
}
)";
    static const char *gl = R"(
#version 430
uniform sampler2D SPIRV_Cross_CombinedsrcTexsamplersrcTex;
uniform sampler2D SPIRV_Cross_CombinedsrcTexsamplerSecond;
out vec4 fragColor;
void main()
{
    float a = textureLod(SPIRV_Cross_CombinedsrcTexsamplersrcTex, vec2(0.375, 0.5), 0.0).r;
    float b = textureLod(SPIRV_Cross_CombinedsrcTexsamplerSecond, vec2(0.375, 0.5), 0.0).r;
    fragColor = vec4(a, b, 0.0, 1.0);
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource inlineSamplerPSSource()
{
    // t0 配自带的 samplertex 与独立的 samplerPointClamp，t1 只做 Load。
    // R、G 用 samplerPointClamp 分别在 u = 0.375、1.25 处采样，B 是 t1 的 (0, 0)，A 用 samplertex 在 u = 0.375 处采样。
    // GL 版是 scc -t glsl 的原样输出
    static const char *hlsl = R"(
Texture2D tex : register(t0);
Texture2D dataTex : register(t1);
SamplerState samplertex : register(s0);
SamplerState samplerPointClamp : register(s1);
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    float r = tex.SampleLevel(samplerPointClamp, float2(0.375f, 0.5f), 0.0f).r;
    float g = tex.SampleLevel(samplerPointClamp, float2(1.25f, 0.5f), 0.0f).r;
    float b = dataTex.Load(int3(0, 0, 0)).r;
    float a = tex.SampleLevel(samplertex, float2(0.375f, 0.5f), 0.0f).r;
    return float4(r, g, b, a);
}
)";
    static const char *gl = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

struct PS_INPUT
{
    vec4 position;
};

uniform sampler2D T3D_Combined_t0s1l3texsamplerPointClamp;
uniform sampler2D T3D_Combined_t1sxl7dataTex;
uniform sampler2D T3D_Combined_t0s0l3texsamplertex;

layout(location = 0) out vec4 out_var_SV_Target;

vec4 src_frag(PS_INPUT _input)
{
    float r = textureLod(T3D_Combined_t0s1l3texsamplerPointClamp, vec2(0.375, 0.5), 0.0).x;
    float g = textureLod(T3D_Combined_t0s1l3texsamplerPointClamp, vec2(1.25, 0.5), 0.0).x;
    float b = texelFetch(T3D_Combined_t1sxl7dataTex, ivec3(0).xy, ivec3(0).z).x;
    float a = textureLod(T3D_Combined_t0s0l3texsamplertex, vec2(0.375, 0.5), 0.0).x;
    return vec4(r, g, b, a);
}

void main()
{
    PS_INPUT param_var_input;
    out_var_SV_Target = src_frag(param_var_input);
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource registerOrderPSSource()
{
    // 寄存器的声明顺序、使用顺序都与编号相反：先用 t1 / s1，再用 t0 / s0，最后对 t0 做 Load。
    // GL 版是 scc -t glsl 的原样输出，合并采样器名里带 HLSL 寄存器号
    static const char *hlsl = R"(
Texture2D texA : register(t1);
Texture2D texB : register(t0);
SamplerState samplerLinear : register(s1);
SamplerState samplerPoint : register(s0);
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    float a = texA.SampleLevel(samplerLinear, float2(0.375f, 0.5f), 0.0f).r;
    float b = texB.SampleLevel(samplerPoint, float2(0.375f, 0.5f), 0.0f).r;
    float c = texB.Load(int3(1, 0, 0)).r;
    return float4(a, b, c, 1.0f);
}
)";
    static const char *gl = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

struct PS_INPUT
{
    vec4 position;
};

uniform sampler2D T3D_Combined_t1s1l4texAsamplerLinear;
uniform sampler2D T3D_Combined_t0s0l4texBsamplerPoint;
uniform sampler2D T3D_Combined_t0sxl4texB;

layout(location = 0) out vec4 out_var_SV_Target;

vec4 src_frag(PS_INPUT _input)
{
    float a = textureLod(T3D_Combined_t1s1l4texAsamplerLinear, vec2(0.375, 0.5), 0.0).x;
    float b = textureLod(T3D_Combined_t0s0l4texBsamplerPoint, vec2(0.375, 0.5), 0.0).x;
    float c = texelFetch(T3D_Combined_t0sxl4texB, ivec3(1, 0, 0).xy, ivec3(1, 0, 0).z).x;
    return vec4(a, b, c, 1.0);
}

void main()
{
    PS_INPUT param_var_input;
    out_var_SV_Target = src_frag(param_var_input);
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource textureArrayPSSource()
{
    // Texture2DArray 与 Texture2D 混用，寄存器的声明顺序与编号相反。GL 版是 scc -t glsl 的原样输出
    static const char *hlsl = R"(
Texture2DArray texLayers : register(t1);
Texture2D texPlain : register(t0);
SamplerState samplerLinear : register(s1);
SamplerState samplerPoint : register(s0);
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    float a = texLayers.SampleLevel(samplerLinear, float3(0.375f, 0.5f, 1.0f), 0.0f).r;
    float b = texLayers.SampleLevel(samplerPoint, float3(0.375f, 0.5f, 0.0f), 0.0f).r;
    float c = texLayers.Load(int4(1, 0, 1, 0)).r;
    float d = texPlain.SampleLevel(samplerLinear, float2(0.625f, 0.5f), 0.0f).r;
    return float4(a, b, c, d);
}
)";
    static const char *gl = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

struct PS_INPUT
{
    vec4 position;
};

uniform sampler2DArray T3D_Combined_t1s1l9texLayerssamplerLinear;
uniform sampler2DArray T3D_Combined_t1s0l9texLayerssamplerPoint;
uniform sampler2DArray T3D_Combined_t1sxl9texLayers;
uniform sampler2D T3D_Combined_t0s1l8texPlainsamplerLinear;

layout(location = 0) out vec4 out_var_SV_Target;

vec4 src_frag(PS_INPUT _input)
{
    float a = textureLod(T3D_Combined_t1s1l9texLayerssamplerLinear, vec3(0.375, 0.5, 1.0), 0.0).x;
    float b = textureLod(T3D_Combined_t1s0l9texLayerssamplerPoint, vec3(0.375, 0.5, 0.0), 0.0).x;
    float c = texelFetch(T3D_Combined_t1sxl9texLayers, ivec4(1, 0, 1, 0).xyz, ivec4(1, 0, 1, 0).w).x;
    float d = textureLod(T3D_Combined_t0s1l8texPlainsamplerLinear, vec2(0.625, 0.5), 0.0).x;
    return vec4(a, b, c, d);
}

void main()
{
    PS_INPUT param_var_input;
    out_var_SV_Target = src_frag(param_var_input);
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource bufferKindsSource()
{
    // 只反射不派发。覆盖全部缓冲种类，两个 ByteAddressBuffer 同类型，gCounted 用了 IncrementCounter。
    // GL 版是 scc -t glsl 的原样输出，块名里带种类与原名，计数器是单独的块
    static const char *hlsl = R"(
struct Item { float4 value; };
StructuredBuffer<float4> gStructuredSRV : register(t0);
ByteAddressBuffer gByteSRV : register(t1);
ByteAddressBuffer gByteSRV2 : register(t2);
RWStructuredBuffer<uint> gStructuredUAV : register(u0);
RWByteAddressBuffer gByteUAV : register(u1);
RWStructuredBuffer<uint> gCounted : register(u2);
AppendStructuredBuffer<Item> gAppend : register(u3);
ConsumeStructuredBuffer<Item> gConsume : register(u4);
[numthreads(1, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    if (id.x == 0)
    {
        uint v = gStructuredUAV[0] + gByteSRV.Load(0) + gByteSRV2.Load(0) + (uint)gStructuredSRV[0].x;
        gStructuredUAV[0] = v;
        gByteUAV.Store(0, v);
        uint idx = gCounted.IncrementCounter();
        gCounted[idx] = v;
        Item item = gConsume.Consume();
        gAppend.Append(item);
    }
}
)";
    static const char *gl = R"(#version 450
layout(local_size_x = 1, local_size_y = 1, local_size_z = 1) in;

struct Item
{
    vec4 value;
};

layout(binding = 0, std430) readonly buffer T3D_Buffer_sbl14gStructuredSRV
{
    vec4 _m0[];
} T3D_Buffer_sbl14gStructuredSRV_1;

layout(binding = 1, std430) readonly buffer T3D_Buffer_babl8gByteSRV
{
    uint _m0[];
} T3D_Buffer_babl8gByteSRV_1;

layout(binding = 2, std430) readonly buffer T3D_Buffer_babl9gByteSRV2
{
    uint _m0[];
} T3D_Buffer_babl9gByteSRV2_1;

layout(binding = 0, std430) buffer T3D_Buffer_rwsbl14gStructuredUAV
{
    uint _m0[];
} T3D_Buffer_rwsbl14gStructuredUAV_1;

layout(binding = 1, std430) buffer T3D_Buffer_rwbabl8gByteUAV
{
    uint _m0[];
} T3D_Buffer_rwbabl8gByteUAV_1;

layout(binding = 7, std430) buffer T3D_Buffer_cntl8gCounted
{
    int counter;
} T3D_Buffer_cntl8gCounted_1;

layout(binding = 2, std430) buffer T3D_Buffer_rwsbl8gCounted
{
    uint _m0[];
} T3D_Buffer_rwsbl8gCounted_1;

layout(binding = 5, std430) buffer T3D_Buffer_cntl7gAppend
{
    int counter;
} T3D_Buffer_cntl7gAppend_1;

layout(binding = 3, std430) buffer T3D_Buffer_asbl7gAppend
{
    Item _m0[];
} T3D_Buffer_asbl7gAppend_1;

layout(binding = 6, std430) buffer T3D_Buffer_cntl8gConsume
{
    int counter;
} T3D_Buffer_cntl8gConsume_1;

layout(binding = 4, std430) buffer T3D_Buffer_csbl8gConsume
{
    Item _m0[];
} T3D_Buffer_csbl8gConsume_1;

void src_CSMain(uvec3 id)
{
    if (id.x == 0u)
    {
        uint v = ((T3D_Buffer_rwsbl14gStructuredUAV_1._m0[0u] + T3D_Buffer_babl8gByteSRV_1._m0[0u >> 2u]) + T3D_Buffer_babl9gByteSRV2_1._m0[0u >> 2u]) + uint(T3D_Buffer_sbl14gStructuredSRV_1._m0[0u].x);
        T3D_Buffer_rwsbl14gStructuredUAV_1._m0[0u] = v;
        T3D_Buffer_rwbabl8gByteUAV_1._m0[0u >> 2u] = v;
        int _90 = atomicAdd(T3D_Buffer_cntl8gCounted_1.counter, 1);
        uint idx = uint(_90);
        T3D_Buffer_rwsbl8gCounted_1._m0[idx] = v;
        int _97 = atomicAdd(T3D_Buffer_cntl8gConsume_1.counter, -1);
        Item item = Item(T3D_Buffer_csbl8gConsume_1._m0[_97 - 1].value);
        int _105 = atomicAdd(T3D_Buffer_cntl7gAppend_1.counter, 1);
        T3D_Buffer_asbl7gAppend_1._m0[_105] = Item(item.value);
    }
}

void main()
{
    uvec3 param_var_id = gl_GlobalInvocationID;
    src_CSMain(param_var_id);
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource bufferCountersSource()
{
    // t0 与 u0 同号，Append / Consume / IncrementCounter 各用一个计数器。
    // GL 版是 scc -t glsl 的原样输出：gInput 与 gOutput 的 binding 都是 0，三个计数器块的 binding 由 DXC 另行分配
    static const char *hlsl = R"(
StructuredBuffer<uint> gInput : register(t0);
RWStructuredBuffer<uint> gOutput : register(u0);
AppendStructuredBuffer<uint> gAppend : register(u1);
ConsumeStructuredBuffer<uint> gConsume : register(u2);
RWStructuredBuffer<uint> gCounted : register(u3);
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint i = id.x;
    gOutput[i] = gInput[i] ^ 0x5A5A5A5Au;
    if ((i & 1u) == 0u)
    {
        gAppend.Append(i);
    }
    uint c = gConsume.Consume();
    uint idx = gCounted.IncrementCounter();
    gCounted[idx] = c + 1u;
}
)";
    static const char *gl = R"(#version 450
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

layout(binding = 0, std430) readonly buffer T3D_Buffer_sbl6gInput
{
    uint _m0[];
} T3D_Buffer_sbl6gInput_1;

layout(binding = 0, std430) buffer T3D_Buffer_rwsbl7gOutput
{
    uint _m0[];
} T3D_Buffer_rwsbl7gOutput_1;

layout(binding = 4, std430) buffer T3D_Buffer_cntl7gAppend
{
    int counter;
} T3D_Buffer_cntl7gAppend_1;

layout(binding = 1, std430) buffer T3D_Buffer_asbl7gAppend
{
    uint _m0[];
} T3D_Buffer_asbl7gAppend_1;

layout(binding = 5, std430) buffer T3D_Buffer_cntl8gConsume
{
    int counter;
} T3D_Buffer_cntl8gConsume_1;

layout(binding = 2, std430) buffer T3D_Buffer_csbl8gConsume
{
    uint _m0[];
} T3D_Buffer_csbl8gConsume_1;

layout(binding = 6, std430) buffer T3D_Buffer_cntl8gCounted
{
    int counter;
} T3D_Buffer_cntl8gCounted_1;

layout(binding = 3, std430) buffer T3D_Buffer_rwsbl8gCounted
{
    uint _m0[];
} T3D_Buffer_rwsbl8gCounted_1;

void src_CSMain(uvec3 id)
{
    uint i = id.x;
    T3D_Buffer_rwsbl7gOutput_1._m0[i] = T3D_Buffer_sbl6gInput_1._m0[i] ^ 1515870810u;
    if ((i & 1u) == 0u)
    {
        int _63 = atomicAdd(T3D_Buffer_cntl7gAppend_1.counter, 1);
        T3D_Buffer_asbl7gAppend_1._m0[_63] = i;
    }
    int _67 = atomicAdd(T3D_Buffer_cntl8gConsume_1.counter, -1);
    uint c = T3D_Buffer_csbl8gConsume_1._m0[_67 - 1];
    int _72 = atomicAdd(T3D_Buffer_cntl8gCounted_1.counter, 1);
    uint idx = uint(_72);
    T3D_Buffer_rwsbl8gCounted_1._m0[idx] = c + 1u;
}

void main()
{
    uvec3 param_var_id = gl_GlobalInvocationID;
    src_CSMain(param_var_id);
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource semanticPositionColorVSSource()
{
    // GL 版是 scc -t glsl 的原样输出：POSITION 在 location 0，COLOR0 在 location 1
    static const char *hlsl = R"(
struct VSIn
{
    float3 position : POSITION;
    float4 color : COLOR0;
};
struct VSOut
{
    float4 position : SV_POSITION;
    float4 color : COLOR0;
};
VSOut main(VSIn input)
{
    VSOut o;
    o.position = float4(input.position, 1.0f);
    o.color = input.color;
    return o;
}
)";
    static const char *gl = R"(#version 450

out gl_PerVertex
{
    vec4 gl_Position;
};

struct VSIn
{
    vec3 position;
    vec4 color;
};

struct VSOut
{
    vec4 position;
    vec4 color;
};

layout(location = 0) in vec3 in_var_POSITION;
layout(location = 1) in vec4 in_var_COLOR0;
layout(location = 0) out vec4 out_var_COLOR0;

VSOut src_VSMain(VSIn _input)
{
    VSOut o;
    o.position = vec4(_input.position, 1.0);
    o.color = _input.color;
    return o;
}

void main()
{
    VSIn param_var_input = VSIn(in_var_POSITION, in_var_COLOR0);
    VSOut _26 = src_VSMain(param_var_input);
    gl_Position = _26.position;
    out_var_COLOR0 = _26.color;
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource semanticPositionOnlyVSSource()
{
    // 只读 POSITION，输出常量绿色。输入签名是上面那个 VS 的前缀，D3D11 允许复用同一个输入布局
    static const char *hlsl = R"(
struct VSIn
{
    float3 position : POSITION;
};
struct VSOut
{
    float4 position : SV_POSITION;
    float4 color : COLOR0;
};
VSOut main(VSIn input)
{
    VSOut o;
    o.position = float4(input.position, 1.0f);
    o.color = float4(0.0f, 1.0f, 0.0f, 1.0f);
    return o;
}
)";
    static const char *gl = R"(#version 450

out gl_PerVertex
{
    vec4 gl_Position;
};

struct VSIn
{
    vec3 position;
};

struct VSOut
{
    vec4 position;
    vec4 color;
};

layout(location = 0) in vec3 in_var_POSITION;
layout(location = 0) out vec4 out_var_COLOR0;

VSOut src_VSMain(VSIn _input)
{
    VSOut o;
    o.position = vec4(_input.position, 1.0);
    o.color = vec4(0.0, 1.0, 0.0, 1.0);
    return o;
}

void main()
{
    VSIn param_var_input = VSIn(in_var_POSITION);
    VSOut _25 = src_VSMain(param_var_input);
    gl_Position = _25.position;
    out_var_COLOR0 = _25.color;
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource vertexColorPSSource()
{
    static const char *hlsl = R"(
float4 main(float4 position : SV_POSITION, float4 color : COLOR0) : SV_TARGET
{
    return color;
}
)";
    static const char *gl = R"(#version 450

layout(location = 0) in vec4 in_var_COLOR0;
layout(location = 0) out vec4 out_var_SV_TARGET;

vec4 src_PSMain(vec4 position, vec4 color)
{
    return color;
}

void main()
{
    vec4 param_var_color = in_var_COLOR0;
    vec4 param_var_position;
    out_var_SV_TARGET = src_PSMain(param_var_position, param_var_color);
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource mrtCBColorsPSSource()
{
    // 从 b0 读取 3 个颜色分别写入 3 个 MRT 颜色附件，验证多 RTV 与 PS b0 偏移范围恢复
    static const char *hlsl = R"(
cbuffer BlitMRTColors : register(b0)
{
    float4 gColor0;
    float4 gColor1;
    float4 gColor2;
};
struct PSOut
{
    float4 c0 : SV_TARGET0;
    float4 c1 : SV_TARGET1;
    float4 c2 : SV_TARGET2;
};
PSOut main(float4 position : SV_POSITION)
{
    PSOut o;
    o.c0 = gColor0;
    o.c1 = gColor1;
    o.c2 = gColor2;
    return o;
}
)";
    static const char *gl = R"(
#version 430
layout(std140, binding = 0) uniform BlitMRTColors
{
    vec4 gColor0;
    vec4 gColor1;
    vec4 gColor2;
};
layout(location = 0) out vec4 outColor0;
layout(location = 1) out vec4 outColor1;
layout(location = 2) out vec4 outColor2;
void main()
{
    outColor0 = gColor0;
    outColor1 = gColor1;
    outColor2 = gColor2;
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource pointExpandFullscreenGSSource()
{
    // 将 1 个输入点扩展为覆盖整个 NDC 的全屏三角形，透传来自 VS 的颜色
    static const char *hlsl = R"(
struct GSIn
{
    float4 position : SV_POSITION;
    float4 vsColor  : TEXCOORD0;
};
[maxvertexcount(3)]
void main(point GSIn input[1], inout TriangleStream<GSIn> stream)
{
    const float2 pos[3] = { float2(-1.0f, -1.0f), float2(3.0f, -1.0f), float2(-1.0f, 3.0f) };
    [unroll]
    for (int i = 0; i < 3; ++i)
    {
        GSIn o;
        o.position = float4(pos[i], 0.0f, 1.0f);
        o.vsColor = input[0].vsColor;
        stream.Append(o);
    }
    stream.RestartStrip();
}
)";
    static const char *gl = R"(
#version 430
layout(points) in;
layout(triangle_strip, max_vertices = 3) out;
layout(location = 0) in vec4 inVsColor[];
layout(location = 0) out vec4 outVsColor;
void main()
{
    const vec2 pos[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
    for (int i = 0; i < 3; ++i)
    {
        gl_Position = vec4(pos[i], 0.0, 1.0);
        outVsColor = inVsColor[0];
        EmitVertex();
    }
    EndPrimitive();
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource combineHighSlotSRVAndVSColorPSSource()
{
    // R 来自 PS t0，G 来自 PS t9（超出旧版 0..7 槽位），B 来自 VS t0 经 GS 透传的 vsColor
    static const char *hlsl = R"(
Texture2D texLow  : register(t0);
Texture2D texHigh : register(t9);
SamplerState samplertexLow  : register(s0);
SamplerState samplertexHigh : register(s9);
float4 main(float4 position : SV_POSITION, float4 vsColor : TEXCOORD0) : SV_TARGET
{
    float r = texLow.SampleLevel(samplertexLow, float2(0.5f, 0.5f), 0.0f).r;
    float g = texHigh.SampleLevel(samplertexHigh, float2(0.5f, 0.5f), 0.0f).g;
    return float4(r, g, vsColor.b, 1.0f);
}
)";
    static const char *gl = R"(
#version 430
uniform sampler2D T3D_Combined_t0s0l6texLowsamplertexLow;
uniform sampler2D T3D_Combined_t9s9l7texHighsamplertexHigh;
layout(location = 0) in vec4 vsColor;
out vec4 fragColor;
void main()
{
    float r = textureLod(T3D_Combined_t0s0l6texLowsamplertexLow, vec2(0.5, 0.5), 0.0).r;
    float g = textureLod(T3D_Combined_t9s9l7texHighsamplertexHigh, vec2(0.5, 0.5), 0.0).g;
    fragColor = vec4(r, g, vsColor.b, 1.0);
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource psUavWritePSSource()
{
    // 输出颜色到 RTV0 同时向 PS UAV u1 写入校验魔数
    static const char *hlsl = R"(
RWStructuredBuffer<uint> gPsOut : register(u1);
float4 main(float4 position : SV_POSITION) : SV_TARGET
{
    gPsOut[0] = 0x13572468u;
    return float4(0.25f, 0.75f, 0.5f, 1.0f);
}
)";
    static const char *gl = R"(
#version 430
layout(std430, binding = 1) buffer gPsOut { uint data[]; } gPsOutBuf;
out vec4 fragColor;
void main()
{
    gPsOutBuf.data[0] = 0x13572468u;
    fragColor = vec4(0.25, 0.75, 0.5, 1.0);
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource csUavWriteTexSource()
{
    static const char *hlsl = R"(
RWTexture2D<float4> gOutTex : register(u0);
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    gOutTex[id.xy] = float4(0.25f, 0.75f, 0.5f, 1.0f);
}
)";
    static const char *gl = R"(
#version 430
layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;
layout(rgba8, binding = 0) writeonly uniform image2D gOutTex;
void main()
{
    imageStore(gOutTex, ivec2(gl_GlobalInvocationID.xy), vec4(0.25, 0.75, 0.5, 1.0));
}
)";
    return make(hlsl, gl, nullptr);
}

ComputeShaderSource vertexColorWithTwoCBColorsPSSource()
{
    static const char *hlsl = R"(
cbuffer DynCBWriteParams : register(b0)
{
    float4 gMulColor;
    float4 gAddColor;
};
float4 main(float4 position : SV_POSITION, float4 color : COLOR0) : SV_TARGET
{
    return saturate(color * gMulColor + gAddColor);
}
)";
    static const char *gl = R"(#version 450
layout(std140, binding = 0) uniform DynCBWriteParams
{
    vec4 gMulColor;
    vec4 gAddColor;
};
layout(location = 0) in vec4 in_var_COLOR0;
layout(location = 0) out vec4 out_var_SV_TARGET;
void main()
{
    out_var_SV_TARGET = clamp(in_var_COLOR0 * gMulColor + gAddColor, 0.0, 1.0);
}
)";
    return make(hlsl, gl, nullptr);
}
