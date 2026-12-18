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


#include "OITShaders.h"
#include "Kernel/T3DAgent.h"
#include "Material/T3DPass.h"
#include "Material/T3DShaderKeyword.h"
#include "Material/T3DShaderVariant.h"
#include "Material/T3DTechnique.h"
#include "Resource/T3DShader.h"
#include "Resource/T3DShaderManager.h"
#include "RHI/T3DRHIRenderer.h"

#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    const char *const kOITSceneParamsName = "OITSceneParams";
    const char *const kOITGlassParamsName = "OITGlassParams";

    namespace
    {
        // HLSL matrices are row_major and multiplied as mul(M, v); the GL side uploads the
        // transpose and multiplies M * v, so both read the same Matrix4.

        const char *kCommonHLSL = R"(
cbuffer OITSceneParams : register(b0)
{
    row_major float4x4 gViewProj;
    float4 gLightPos[4];    // xyz - position, w - range
    float4 gLightColor[4];
    float4 gAmbient;
    float4 gEye;
    float4 gParams;         // x - scene specular, y - stained glass scatter, z - glass specular
};
struct VSOut
{
    float4 position : SV_POSITION;
    float3 world : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 color : TEXCOORD2;
};
void shade(float3 world, float3 n, out float3 diffuse, out float3 specular)
{
    float3 v = normalize(gEye.xyz - world);
    diffuse = gAmbient.rgb;
    specular = float3(0.0f, 0.0f, 0.0f);
    for (int i = 0; i < 4; ++i)
    {
        float3 l = gLightPos[i].xyz - world;
        float dist = length(l);
        l /= dist;
        float atten = saturate(1.0f - dist / gLightPos[i].w);
        atten *= atten;
        float ndl = saturate(dot(n, l));
        diffuse += gLightColor[i].rgb * ndl * atten;
        float ndh = saturate(dot(n, normalize(l + v)));
        specular += gLightColor[i].rgb * pow(ndh, 48.0f) * ndl * atten;
    }
}
// Glass is seen from both sides
float3 facing(VSOut input)
{
    float3 n = normalize(input.normal);
    return dot(n, gEye.xyz - input.world) < 0.0f ? -n : n;
}
// Uneven thickness of hand made glass
float3 transmittance(VSOut input)
{
    float ripple = 0.95f + 0.05f * sin(input.world.x * 41.0f + 1.5f * sin(input.world.y * 7.0f));
    return saturate(input.color * ripple);
}
// The warm room reflected at grazing angles
float3 reflection(VSOut input, float3 n)
{
    float f = 1.0f - abs(dot(n, normalize(gEye.xyz - input.world)));
    return float3(0.5f, 0.4f, 0.32f) * (f * f * f);
}
)";

        const char *kSceneVSHLSL = R"(
struct VSIn { float3 position : POSITION; float3 normal : NORMAL; float3 color : COLOR; };
VSOut main(VSIn input)
{
    VSOut o;
    o.position = mul(gViewProj, float4(input.position, 1.0f));
    o.world = input.position;
    o.normal = input.normal;
    o.color = input.color;
    return o;
}
)";

        const char *kScenePSHLSL = R"(
float4 main(VSOut input) : SV_TARGET
{
    // Lamp bulbs and the sunlit yard behind the window have no normal and are drawn unlit
    if (dot(input.normal, input.normal) < 0.01f)
        return float4(input.color, 1.0f);
    float3 diffuse, specular;
    shade(input.world, normalize(input.normal), diffuse, specular);
    return float4(input.color * diffuse + specular * gParams.x, 1.0f);
}
)";

        // Blend: dst = src0 * 1 + dst * src1, i.e. scattered light plus what the glass lets through
        const char *kWindowPSHLSL = R"(
struct PSOut
{
    float4 scatter : SV_Target0;
    float4 transmit : SV_Target1;
};
PSOut main(VSOut input)
{
    float3 diffuse, specular;
    shade(input.world, facing(input), diffuse, specular);
    float3 t = transmittance(input);
    PSOut o;
    o.scatter = float4(t * diffuse * gParams.y + specular * gParams.z, 1.0f);
    o.transmit = float4(t, 1.0f);
    return o;
}
)";

        const char *kWindowFallbackPSHLSL = R"(
float4 main(VSOut input) : SV_TARGET
{
    return float4(transmittance(input), 1.0f);
}
)";

        const char *kCaseGlassPSHLSL = R"(
float4 main(VSOut input) : SV_TARGET
{
    float3 n = facing(input);
    float3 diffuse, specular;
    shade(input.world, n, diffuse, specular);
    return float4(input.color * diffuse + specular * gParams.z + reflection(input, n), 1.0f);
}
)";

        // Per pixel linked lists: u1 holds the newest node of each pixel, u2 the nodes.
        // u0 is taken by the color target, D3D11 numbers pixel shader UAVs after the render targets.
        const char *kGlassCommonHLSL = R"(
cbuffer OITGlassParams : register(b1)
{
    row_major float4x4 gModel;
    float4 gOIT;            // x - node capacity
};
struct GlassVSOut
{
    float4 position : SV_POSITION;
    float3 world : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 color : TEXCOORD2;
    float alpha : TEXCOORD3;
};
struct OITNode
{
    uint color;
    float depth;
    uint next;
    uint pad;
};
static const uint kOITEnd = 0xFFFFFFFF;
// Lit glass color; grazing angles reflect more and let less through
float4 glassColor(GlassVSOut input)
{
    float3 n = normalize(input.normal);
    float3 v = normalize(gEye.xyz - input.world);
    n = dot(n, v) < 0.0f ? -n : n;
    float3 diffuse, specular;
    shade(input.world, n, diffuse, specular);
    float f = 1.0f - abs(dot(n, v));
    float fresnel = f * f * f;
    float3 rgb = input.color * diffuse + specular * gParams.z + float3(0.5f, 0.4f, 0.32f) * fresnel;
    return float4(rgb, saturate(input.alpha + 0.5f * fresnel));
}
)";

        const char *kGlassVSHLSL = R"(
struct GlassVSIn { float3 position : POSITION; float3 normal : NORMAL; float4 color : COLOR; };
GlassVSOut main(GlassVSIn input)
{
    GlassVSOut o;
    float3 world = mul(gModel, float4(input.position, 1.0f)).xyz;
    o.position = mul(gViewProj, float4(world, 1.0f));
    o.world = world;
    o.normal = mul((float3x3)gModel, input.normal);
    o.color = input.color.rgb;
    o.alpha = input.color.a;
    return o;
}
)";

        const char *kFullscreenVSHLSL = R"(
struct VSIn { float3 position : POSITION; float3 normal : NORMAL; float3 color : COLOR; };
VSOut main(VSIn input)
{
    VSOut o;
    o.position = float4(input.position.xy, 0.0f, 1.0f);
    o.world = float3(0.0f, 0.0f, 0.0f);
    o.normal = input.normal;
    o.color = input.color;
    return o;
}
)";

        const char *kOITClearPSHLSL = R"(
RWTexture2D<uint> gHeads : register(u1);
float4 main(VSOut input) : SV_TARGET
{
    gHeads[uint2(input.position.xy)] = kOITEnd;
    return float4(0.0f, 0.0f, 0.0f, 0.0f);
}
)";

        // The depth test has to run before the UAV writes, or fragments behind the bar get listed too
        const char *kOITBuildPSHLSL = R"(
RWTexture2D<uint> gHeads : register(u1);
RWStructuredBuffer<OITNode> gNodes : register(u2);
uint packColor(float4 c)
{
    uint4 u = uint4(saturate(c) * 255.0f + 0.5f);
    return u.r | (u.g << 8) | (u.b << 16) | (u.a << 24);
}
[earlydepthstencil]
float4 main(GlassVSOut input) : SV_TARGET
{
    float4 c = glassColor(input);
    uint index = gNodes.IncrementCounter();
    if (index < (uint)gOIT.x)
    {
        uint prev;
        InterlockedExchange(gHeads[uint2(input.position.xy)], index, prev);
        OITNode node;
        node.color = packColor(c);
        node.depth = input.position.z;
        node.next = prev;
        node.pad = 0;
        gNodes[index] = node;
    }
    return float4(0.0f, 0.0f, 0.0f, 0.0f);
}
)";

        // Blend: dst = src.rgb + dst * src.a
        const char *kOITResolvePSHLSL = R"(
RWTexture2D<uint> gHeads : register(u1);
RWStructuredBuffer<OITNode> gNodes : register(u2);
float4 unpackColor(uint c)
{
    return float4(c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF, c >> 24) / 255.0f;
}
float4 main(VSOut input) : SV_TARGET
{
    uint index = gHeads[uint2(input.position.xy)];
    if (index == kOITEnd)
        discard;

    uint colors[16];
    float depths[16];
    uint count = 0;
    [loop] while (index != kOITEnd && count < 16)
    {
        OITNode node = gNodes[index];
        colors[count] = node.color;
        depths[count] = node.depth;
        ++count;
        index = node.next;
    }

    // Insertion sort, farthest first
    [loop] for (uint i = 1; i < count; ++i)
    {
        uint c = colors[i];
        float d = depths[i];
        int j = int(i) - 1;
        [loop] while (j >= 0)
        {
            if (depths[j] >= d)
                break;
            colors[j + 1] = colors[j];
            depths[j + 1] = depths[j];
            --j;
        }
        colors[j + 1] = c;
        depths[j + 1] = d;
    }

    float3 color = float3(0.0f, 0.0f, 0.0f);
    float transmit = 1.0f;
    [loop] for (uint k = 0; k < count; ++k)
    {
        float4 c = unpackColor(colors[k]);
        color = lerp(color, c.rgb, c.a);
        transmit *= 1.0f - c.a;
    }
    return float4(color, transmit);
}
)";

        const char *kGlassFallbackPSHLSL = R"(
float4 main(GlassVSOut input) : SV_TARGET
{
    return glassColor(input);
}
)";

        // Weighted Blended OIT (McGuire & Bavoil 2013) for colored glass bottles:
        // RT0 (RGBA16F) must be cleared to (0, 0, 0, 0) (alpha == 0) and uses additive blending (One, One).
        // RT1 (RGBA8)   must be cleared to (1, 1, 1, 1) and uses multiplicative blending (Zero, OneMinusSrcColor).
        const char *kWboitAccumPSHLSL = R"(
struct WboitPSOut
{
    float4 accum  : SV_Target0;
    float4 reveal : SV_Target1;
};
WboitPSOut main(VSOut input)
{
    float3 n = facing(input);
    float3 v = normalize(gEye.xyz - input.world);
    float3 diffuse, specular;
    shade(input.world, n, diffuse, specular);
    float f = 1.0f - abs(dot(n, v));
    float fresnel = f * f * f;
    float3 rgb = input.color * (diffuse + float3(0.28f, 0.28f, 0.28f))
        + specular * 1.15f + float3(0.55f, 0.45f, 0.35f) * fresnel;
    float alpha = saturate(0.42f + 0.45f * fresnel);
    float dist = length(gEye.xyz - input.world);
    float weight = alpha * clamp(0.45f / (0.15f + pow(dist / 6.0f, 2.5f)), 0.02f, 2.0f);
    WboitPSOut o;
    o.accum = float4(rgb * alpha * weight, alpha * weight);
    o.reveal = float4(alpha, alpha, alpha, alpha);
    return o;
}
)";

        const char *kWboitResolvePSHLSL = R"(
Texture2D<float4> gWboitAccum  : register(t0);
Texture2D<float4> gWboitReveal : register(t1);
float4 main(VSOut input) : SV_TARGET
{
    int3 coord = int3(int2(input.position.xy), 0);
    float4 accum = gWboitAccum.Load(coord);
    float reveal = gWboitReveal.Load(coord).r;
    if (reveal >= 0.9999f && accum.a <= 1e-5f)
        discard;
    float3 avgColor = accum.rgb / max(accum.a, 1e-5f);
    return float4(avgColor, saturate(1.0f - reveal));
}
)";

        const char *kCommonGL = R"(#version 430
layout(std140, binding = 0) uniform OITSceneParams
{
    mat4 gViewProj;
    vec4 gLightPos[4];
    vec4 gLightColor[4];
    vec4 gAmbient;
    vec4 gEye;
    vec4 gParams;
};
)";

        const char *kCommonPSGL = R"(
in vec3 vWorld;
in vec3 vNormal;
in vec3 vColor;
void shade(vec3 world, vec3 n, out vec3 diffuse, out vec3 specular)
{
    vec3 v = normalize(gEye.xyz - world);
    diffuse = gAmbient.rgb;
    specular = vec3(0.0);
    for (int i = 0; i < 4; ++i)
    {
        vec3 l = gLightPos[i].xyz - world;
        float dist = length(l);
        l /= dist;
        float atten = clamp(1.0 - dist / gLightPos[i].w, 0.0, 1.0);
        atten *= atten;
        float ndl = clamp(dot(n, l), 0.0, 1.0);
        diffuse += gLightColor[i].rgb * ndl * atten;
        float ndh = clamp(dot(n, normalize(l + v)), 0.0, 1.0);
        specular += gLightColor[i].rgb * pow(ndh, 48.0) * ndl * atten;
    }
}
vec3 facing()
{
    vec3 n = normalize(vNormal);
    return dot(n, gEye.xyz - vWorld) < 0.0 ? -n : n;
}
vec3 transmittance()
{
    float ripple = 0.95 + 0.05 * sin(vWorld.x * 41.0 + 1.5 * sin(vWorld.y * 7.0));
    return clamp(vColor * ripple, 0.0, 1.0);
}
vec3 reflection(vec3 n)
{
    float f = 1.0 - abs(dot(n, normalize(gEye.xyz - vWorld)));
    return vec3(0.5, 0.4, 0.32) * (f * f * f);
}
)";

        const char *kSceneVSGL = R"(
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inColor;
out vec3 vWorld;
out vec3 vNormal;
out vec3 vColor;
void main()
{
    gl_Position = gViewProj * vec4(inPosition, 1.0);
    vWorld = inPosition;
    vNormal = inNormal;
    vColor = inColor;
}
)";

        const char *kScenePSGL = R"(
out vec4 fragColor;
void main()
{
    if (dot(vNormal, vNormal) < 0.01)
    {
        fragColor = vec4(vColor, 1.0);
        return;
    }
    vec3 diffuse, specular;
    shade(vWorld, normalize(vNormal), diffuse, specular);
    fragColor = vec4(vColor * diffuse + specular * gParams.x, 1.0);
}
)";

        const char *kWindowPSGL = R"(
layout(location = 0, index = 0) out vec4 fragScatter;
layout(location = 0, index = 1) out vec4 fragTransmit;
void main()
{
    vec3 diffuse, specular;
    shade(vWorld, facing(), diffuse, specular);
    vec3 t = transmittance();
    fragScatter = vec4(t * diffuse * gParams.y + specular * gParams.z, 1.0);
    fragTransmit = vec4(t, 1.0);
}
)";

        const char *kWindowFallbackPSGL = R"(
out vec4 fragColor;
void main()
{
    fragColor = vec4(transmittance(), 1.0);
}
)";

        const char *kCaseGlassPSGL = R"(
out vec4 fragColor;
void main()
{
    vec3 n = facing();
    vec3 diffuse, specular;
    shade(vWorld, n, diffuse, specular);
    fragColor = vec4(vColor * diffuse + specular * gParams.z + reflection(n), 1.0);
}
)";

        // Same slots as HLSL: image unit 1 for the heads, SSBO and atomic counter binding 2 for the nodes
        const char *kGlassCommonGL = R"(
layout(std140, binding = 1) uniform OITGlassParams
{
    mat4 gModel;
    vec4 gOIT;
};
struct OITNode
{
    uint color;
    float depth;
    uint next;
    uint pad;
};
const uint kOITEnd = 0xFFFFFFFFu;
)";

        const char *kGlassPSGL = R"(
in float vAlpha;
vec4 glassColor()
{
    vec3 n = facing();
    vec3 v = normalize(gEye.xyz - vWorld);
    vec3 diffuse, specular;
    shade(vWorld, n, diffuse, specular);
    float f = 1.0 - abs(dot(n, v));
    float fresnel = f * f * f;
    vec3 rgb = vColor * diffuse + specular * gParams.z + vec3(0.5, 0.4, 0.32) * fresnel;
    return vec4(rgb, clamp(vAlpha + 0.5 * fresnel, 0.0, 1.0));
}
)";

        const char *kGlassVSGL = R"(
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inColor;
out vec3 vWorld;
out vec3 vNormal;
out vec3 vColor;
out float vAlpha;
void main()
{
    vec4 world = gModel * vec4(inPosition, 1.0);
    gl_Position = gViewProj * world;
    vWorld = world.xyz;
    vNormal = mat3(gModel) * inNormal;
    vColor = inColor.rgb;
    vAlpha = inColor.a;
}
)";

        const char *kFullscreenVSGL = R"(
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inColor;
out vec3 vWorld;
out vec3 vNormal;
out vec3 vColor;
void main()
{
    gl_Position = vec4(inPosition.xy, 0.0, 1.0);
    vWorld = vec3(0.0);
    vNormal = inNormal;
    vColor = inColor;
}
)";

        const char *kOITClearPSGL = R"(
layout(r32ui, binding = 1) uniform writeonly uimage2D gHeads;
out vec4 fragColor;
void main()
{
    imageStore(gHeads, ivec2(gl_FragCoord.xy), uvec4(kOITEnd));
    fragColor = vec4(0.0);
}
)";

        const char *kOITBuildPSGL = R"(
layout(early_fragment_tests) in;
layout(r32ui, binding = 1) uniform coherent uimage2D gHeads;
layout(std430, binding = 2) buffer OITNodes
{
    OITNode gNodes[];
};
layout(binding = 2, offset = 0) uniform atomic_uint gNodeCount;
out vec4 fragColor;
void main()
{
    vec4 c = glassColor();
    uint index = atomicCounterIncrement(gNodeCount);
    if (index < uint(gOIT.x))
    {
        uint prev = imageAtomicExchange(gHeads, ivec2(gl_FragCoord.xy), index);
        gNodes[index].color = packUnorm4x8(c);
        gNodes[index].depth = gl_FragCoord.z;
        gNodes[index].next = prev;
        gNodes[index].pad = 0u;
    }
    fragColor = vec4(0.0);
}
)";

        const char *kOITResolvePSGL = R"(
layout(r32ui, binding = 1) uniform readonly uimage2D gHeads;
layout(std430, binding = 2) readonly buffer OITNodes
{
    OITNode gNodes[];
};
out vec4 fragColor;
void main()
{
    uint index = imageLoad(gHeads, ivec2(gl_FragCoord.xy)).r;
    if (index == kOITEnd)
    {
        discard;
    }

    uint colors[16];
    float depths[16];
    int count = 0;
    while (index != kOITEnd && count < 16)
    {
        colors[count] = gNodes[index].color;
        depths[count] = gNodes[index].depth;
        ++count;
        index = gNodes[index].next;
    }

    for (int i = 1; i < count; ++i)
    {
        uint c = colors[i];
        float d = depths[i];
        int j = i - 1;
        while (j >= 0 && depths[j] < d)
        {
            colors[j + 1] = colors[j];
            depths[j + 1] = depths[j];
            --j;
        }
        colors[j + 1] = c;
        depths[j + 1] = d;
    }

    vec3 color = vec3(0.0);
    float transmit = 1.0;
    for (int k = 0; k < count; ++k)
    {
        vec4 c = unpackUnorm4x8(colors[k]);
        color = mix(color, c.rgb, c.a);
        transmit *= 1.0 - c.a;
    }
    fragColor = vec4(color, transmit);
}
)";

        const char *kGlassFallbackPSGL = R"(
out vec4 fragColor;
void main()
{
    fragColor = glassColor();
}
)";

        const char *kWboitAccumPSGL = R"(
layout(location = 0) out vec4 fragAccum;
layout(location = 1) out vec4 fragReveal;
void main()
{
    vec3 n = facing();
    vec3 v = normalize(gEye.xyz - vWorld);
    vec3 diffuse, specular;
    shade(vWorld, n, diffuse, specular);
    float f = 1.0 - abs(dot(n, v));
    float fresnel = f * f * f;
    vec3 rgb = vColor * (diffuse + vec3(0.28))
        + specular * 1.15 + vec3(0.55, 0.45, 0.35) * fresnel;
    float alpha = clamp(0.42 + 0.45 * fresnel, 0.0, 1.0);
    float dist = length(gEye.xyz - vWorld);
    float weight = alpha * clamp(0.45 / (0.15 + pow(dist / 6.0, 2.5)), 0.02, 2.0);
    fragAccum = vec4(rgb * alpha * weight, alpha * weight);
    fragReveal = vec4(alpha, alpha, alpha, alpha);
}
)";

        const char *kWboitResolvePSGL = R"(
layout(binding = 0) uniform sampler2D gWboitAccum;
layout(binding = 1) uniform sampler2D gWboitReveal;
out vec4 fragColor;
void main()
{
    ivec2 coord = ivec2(gl_FragCoord.xy);
    vec4 accum = texelFetch(gWboitAccum, coord, 0);
    float reveal = texelFetch(gWboitReveal, coord, 0).r;
    if (reveal >= 0.9999 && accum.a <= 1e-5)
    {
        discard;
    }
    vec3 avgColor = accum.rgb / max(accum.a, 1e-5);
    fragColor = vec4(avgColor, clamp(1.0 - reveal, 0.0, 1.0));
}
)";

        struct Source
        {
            const char *hlsl;
            const char *gl;
            SHADER_STAGE stage;
            const char *name;
            /// Prepend the OITGlassParams / list declarations
            bool glass;
            /// GL pixel shader reads vAlpha and glassColor()
            bool glassPS;
        };

        const Source &lookup(OITShader id)
        {
            static const Source kSources[] =
            {
                { kSceneVSHLSL, kSceneVSGL, SHADER_STAGE::kVertex, "OITSceneVS", false, false },
                { kScenePSHLSL, kScenePSGL, SHADER_STAGE::kPixel, "OITScenePS", false, false },
                { kWindowPSHLSL, kWindowPSGL, SHADER_STAGE::kPixel, "OITWindowPS", false, false },
                { kWindowFallbackPSHLSL, kWindowFallbackPSGL, SHADER_STAGE::kPixel, "OITWindowFallbackPS", false, false },
                { kCaseGlassPSHLSL, kCaseGlassPSGL, SHADER_STAGE::kPixel, "OITCaseGlassPS", false, false },
                { kGlassVSHLSL, kGlassVSGL, SHADER_STAGE::kVertex, "OITGlassVS", true, false },
                { kFullscreenVSHLSL, kFullscreenVSGL, SHADER_STAGE::kVertex, "OITFullscreenVS", true, false },
                { kOITClearPSHLSL, kOITClearPSGL, SHADER_STAGE::kPixel, "OITClearPS", true, false },
                { kOITBuildPSHLSL, kOITBuildPSGL, SHADER_STAGE::kPixel, "OITBuildPS", true, true },
                { kOITResolvePSHLSL, kOITResolvePSGL, SHADER_STAGE::kPixel, "OITResolvePS", true, false },
                { kGlassFallbackPSHLSL, kGlassFallbackPSGL, SHADER_STAGE::kPixel, "OITGlassFallbackPS", true, true },
                { kWboitAccumPSHLSL, kWboitAccumPSGL, SHADER_STAGE::kPixel, "OITWboitAccumPS", false, false },
                { kWboitResolvePSHLSL, kWboitResolvePSGL, SHADER_STAGE::kPixel, "OITWboitResolvePS", false, false },
            };
            return kSources[static_cast<uint32_t>(id)];
        }

        uint32_t nextShaderId()
        {
            static uint32_t counter = 0;
            return ++counter;
        }
    }

    //--------------------------------------------------------------------------

    ShaderVariantPtr createOITShader(OITShader id, ShaderPtr &dummyShader)
    {
        dummyShader = nullptr;

        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            return nullptr;
        }

        const Source &source = lookup(id);
        String code;
        const String &rendererName = renderer->getName();
        if (rendererName == RHIRenderer::DIRECT3D11)
        {
            code = String(kCommonHLSL) + (source.glass ? kGlassCommonHLSL : "") + source.hlsl;
        }
        else if (rendererName == RHIRenderer::OPENGL4)
        {
            code = String(kCommonGL) + (source.glass ? kGlassCommonGL : "")
                + (source.stage == SHADER_STAGE::kPixel ? kCommonPSGL : "") + (source.glassPS ? kGlassPSGL : "") + source.gl;
        }
        else
        {
            return nullptr;
        }

        ShaderKeyword keyword;
        keyword.addKeyword("");
        keyword.generate();

        ShaderVariantPtr variant = ShaderVariant::create(std::move(keyword), code.c_str(), code.size());
        if (variant == nullptr)
        {
            return nullptr;
        }
        variant->setShaderStage(source.stage);
        variant->setLanguage(renderer->getShadingLanguage());

        // D3D11 compileShader walks Pass -> Shader for the name, so every variant hangs on a
        // dummy pass that never enters a material; the names must be unique per variant.
        const String name = String(source.name) + "-" + std::to_string(nextShaderId());
        ShaderPtr shader = T3D_SHADER_MGR.createShader("Hidden-" + name);
        TechniquePtr tech = Technique::create(name);
        PassPtr pass = Pass::create(name);
        if (shader == nullptr || tech == nullptr || pass == nullptr
            || !tech->addPass(pass) || !shader->addTechnique(tech))
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "OIT : failed to create dummy pass for %s", name.c_str());
            return nullptr;
        }
        variant->setPass(pass);

        TResult ret = variant->compile();
        if (T3D_SUCCEEDED(ret))
        {
            ret = variant->reflect();
        }
        if (T3D_FAILED(ret))
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "OIT : failed to build %s ! ERROR [%d]", name.c_str(), ret);
            return nullptr;
        }

        dummyShader = shader;
        return variant;
    }
}
