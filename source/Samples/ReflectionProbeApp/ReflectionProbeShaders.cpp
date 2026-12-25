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

#include "ReflectionProbeShaders.h"
#include "Kernel/T3DAgent.h"
#include "Material/T3DPass.h"
#include "Material/T3DShaderKeyword.h"
#include "Material/T3DShaderVariant.h"
#include "Material/T3DTechnique.h"
#include "Render/T3DRenderState.h"
#include "Resource/T3DShader.h"
#include "Resource/T3DShaderManager.h"
#include "RHI/T3DRHIRenderer.h"

#include <cstring>

#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    namespace
    {
        // =====================================================================
        // Common Vertex Shader (HLSL / GLSL)
        // =====================================================================

        const char *kCommonVSHLSL = R"(
cbuffer type_Tiny3DPerDraw : register(b0)
{
    row_major float4x4 Tiny3DPerDraw_tiny3d_ObjectToWorld : packoffset(c0);
    row_major float4x4 Tiny3DPerDraw_tiny3d_WorldToObject : packoffset(c4);
};

cbuffer type_Tiny3DPerFrame : register(b1)
{
    row_major float4x4 Tiny3DPerFrame_tiny3d_MatrixV : packoffset(c0);
    row_major float4x4 Tiny3DPerFrame_tiny3d_MatrixP : packoffset(c4);
    row_major float4x4 Tiny3DPerFrame_tiny3d_MatrixVP : packoffset(c8);
};

struct VSInput
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD0;
};

struct VSOutput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float4 position    : SV_Position;
};

VSOutput main(VSInput input)
{
    VSOutput output;
    float4 worldPos = mul(Tiny3DPerDraw_tiny3d_ObjectToWorld, float4(input.position, 1.0f));
    output.position = mul(Tiny3DPerFrame_tiny3d_MatrixVP, worldPos);
    output.worldPos = worldPos.xyz;
    output.worldNormal = normalize(mul(Tiny3DPerDraw_tiny3d_ObjectToWorld, float4(input.normal, 0.0f)).xyz);
    output.uv = input.uv;
    return output;
}
)";

        const char *kCommonVSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

out gl_PerVertex
{
    vec4 gl_Position;
};

layout(std140) uniform type_Tiny3DPerDraw
{
    mat4 tiny3d_ObjectToWorld;
    mat4 tiny3d_WorldToObject;
} Tiny3DPerDraw;

layout(std140) uniform type_Tiny3DPerFrame
{
    mat4 tiny3d_MatrixV;
    mat4 tiny3d_MatrixP;
    mat4 tiny3d_MatrixVP;
} Tiny3DPerFrame;

layout(location = 0) in vec3 in_var_POSITION;
layout(location = 1) in vec3 in_var_NORMAL;
layout(location = 2) in vec2 in_var_TEXCOORD0;

layout(location = 0) out vec2 out_var_TEXCOORD0;
layout(location = 1) out vec3 out_var_TEXCOORD1;
layout(location = 2) out vec3 out_var_TEXCOORD2;

void main()
{
    vec4 worldPos = vec4(in_var_POSITION, 1.0) * Tiny3DPerDraw.tiny3d_ObjectToWorld;
    gl_Position = worldPos * Tiny3DPerFrame.tiny3d_MatrixVP;
    out_var_TEXCOORD0 = in_var_TEXCOORD0;
    out_var_TEXCOORD1 = worldPos.xyz;
    out_var_TEXCOORD2 = normalize((vec4(in_var_NORMAL, 0.0) * Tiny3DPerDraw.tiny3d_ObjectToWorld).xyz);
}
)";

        const char *kCommonVSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct Tiny3DPerDraw
{
    float4x4 tiny3d_ObjectToWorld;
    float4x4 tiny3d_WorldToObject;
};

struct Tiny3DPerFrame
{
    float4x4 tiny3d_MatrixV;
    float4x4 tiny3d_MatrixP;
    float4x4 tiny3d_MatrixVP;
};

struct VSIn
{
    float3 position [[attribute(0)]];
    float3 normal   [[attribute(1)]];
    float2 uv       [[attribute(2)]];
};

struct VSOut
{
    float4 position [[position]];
    float2 uv;
    float3 worldPos;
    float3 worldNormal;
};

vertex VSOut main0(
    VSIn in [[stage_in]],
    constant Tiny3DPerDraw &perDraw [[buffer(0)]],
    constant Tiny3DPerFrame &perFrame [[buffer(1)]])
{
    VSOut out;
    float4 worldPos = float4(in.position, 1.0f) * perDraw.tiny3d_ObjectToWorld;
    out.position = worldPos * perFrame.tiny3d_MatrixVP;
    out.uv = in.uv;
    out.worldPos = worldPos.xyz;
    out.worldNormal = normalize((float4(in.normal, 0.0f) * perDraw.tiny3d_ObjectToWorld).xyz);
    return out;
}
)";

        // =====================================================================
        // 1. Showroom Surface PS (展厅地板、四面彩墙、天花灯带、转台、移动灯箱广告)
        // gMatParams: x = mode (0=lit wall/turntable, 1=floor tile grid, 2=emissive lightbox),
        //             y = emissive boost, z = stripe phase, w = pattern freq
        // gBaseColor: rgb = linear base color / emissive color
        // gAccentColor: rgb = secondary color (checker / stripe / border)
        // =====================================================================

        const char *kShowroomPSHLSL = R"(
cbuffer type_ShowroomParams : register(b0)
{
    float4 ShowroomParams_gMatParams : packoffset(c0);
    float4 ShowroomParams_gBaseColor : packoffset(c1);
    float4 ShowroomParams_gAccentColor : packoffset(c2);
    float4 ShowroomParams_gCameraPos : packoffset(c3);
};

struct PSInput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float4 position    : SV_Position;
};

float3 linearToSRGB(float3 c)
{
    return pow(max(c, 0.0f), 1.0f / 2.2f);
}

float4 main(PSInput input) : SV_Target0
{
    float mode = ShowroomParams_gMatParams.x;
    float3 baseCol = ShowroomParams_gBaseColor.rgb;
    float3 accentCol = ShowroomParams_gAccentColor.rgb;

    if (mode > 1.5f)
    {
        // 移动灯箱广告 / 顶灯条：高饱和色块 + 动态横向条纹，在倒影中辨识度极高
        float border = step(0.05f, input.uv.x) * step(input.uv.x, 0.95f)
                     * step(0.08f, input.uv.y) * step(input.uv.y, 0.92f);
        float stripe = 0.5f + 0.5f * sin(input.uv.x * 12.56637f + ShowroomParams_gMatParams.z);
        float3 panel = lerp(baseCol, accentCol, stripe * 0.45f);
        float3 col = lerp(float3(1.0f, 1.0f, 1.0f), panel, border) * ShowroomParams_gMatParams.y;
        return float4(saturate(linearToSRGB(col)), 1.0f);
    }

    float3 N = normalize(input.worldNormal);
    float3 L1 = normalize(float3(0.35f, 0.90f, -0.25f));
    float3 L2 = normalize(float3(-0.55f, 0.65f, 0.45f));
    float diff = 0.36f + 0.46f * saturate(dot(N, L1)) + 0.22f * saturate(dot(N, L2));

    float3 albedo = baseCol;
    if (mode > 0.5f)
    {
        // 展厅大理石地砖棋盘 + 接缝
        float2 p = input.worldPos.xz * 0.75f;
        float2 cell = floor(p);
        float checker = fmod(abs(cell.x + cell.y), 2.0f);
        albedo = lerp(baseCol, accentCol, checker * 0.35f);
        float2 f = abs(frac(p) - 0.5f);
        float grout = smoothstep(0.46f, 0.495f, max(f.x, f.y));
        albedo = lerp(albedo, albedo * 0.55f, grout);
        float dist = length(input.worldPos.xz);
        albedo *= saturate(1.12f - dist * 0.032f);
    }
    else if (ShowroomParams_gMatParams.w > 0.5f)
    {
        // 展厅墙面装饰竖纹
        float band = smoothstep(0.35f, 0.65f, 0.5f + 0.5f * sin(input.uv.x * ShowroomParams_gMatParams.w));
        albedo = lerp(baseCol, accentCol, band * 0.28f);
    }

    float3 col = albedo * diff;
    return float4(saturate(linearToSRGB(col)), 1.0f);
}
)";

        const char *kShowroomPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_ShowroomParams
{
    vec4 gMatParams;
    vec4 gBaseColor;
    vec4 gAccentColor;
    vec4 gCameraPos;
} ShowroomParams;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;

layout(location = 0) out vec4 out_var_SV_Target;

vec3 linearToSRGB(vec3 c)
{
    return pow(max(c, vec3(0.0)), vec3(1.0 / 2.2));
}

void main()
{
    float mode = ShowroomParams.gMatParams.x;
    vec3 baseCol = ShowroomParams.gBaseColor.rgb;
    vec3 accentCol = ShowroomParams.gAccentColor.rgb;

    if (mode > 1.5)
    {
        float border = step(0.05, in_var_TEXCOORD0.x) * step(in_var_TEXCOORD0.x, 0.95)
                     * step(0.08, in_var_TEXCOORD0.y) * step(in_var_TEXCOORD0.y, 0.92);
        float stripe = 0.5 + 0.5 * sin(in_var_TEXCOORD0.x * 12.56637 + ShowroomParams.gMatParams.z);
        vec3 panel = mix(baseCol, accentCol, stripe * 0.45);
        vec3 col = mix(vec3(1.0), panel, border) * ShowroomParams.gMatParams.y;
        out_var_SV_Target = vec4(clamp(linearToSRGB(col), 0.0, 1.0), 1.0);
        return;
    }

    vec3 N = normalize(in_var_TEXCOORD2);
    vec3 L1 = normalize(vec3(0.35, 0.90, -0.25));
    vec3 L2 = normalize(vec3(-0.55, 0.65, 0.45));
    float diff = 0.36 + 0.46 * clamp(dot(N, L1), 0.0, 1.0) + 0.22 * clamp(dot(N, L2), 0.0, 1.0);

    vec3 albedo = baseCol;
    if (mode > 0.5)
    {
        vec2 p = in_var_TEXCOORD1.xz * 0.75;
        vec2 cell = floor(p);
        float checker = mod(abs(cell.x + cell.y), 2.0);
        albedo = mix(baseCol, accentCol, checker * 0.35);
        vec2 f = abs(fract(p) - 0.5);
        float grout = smoothstep(0.46, 0.495, max(f.x, f.y));
        albedo = mix(albedo, albedo * 0.55, grout);
        float dist = length(in_var_TEXCOORD1.xz);
        albedo *= clamp(1.12 - dist * 0.032, 0.0, 1.0);
    }
    else if (ShowroomParams.gMatParams.w > 0.5)
    {
        float band = smoothstep(0.35, 0.65, 0.5 + 0.5 * sin(in_var_TEXCOORD0.x * ShowroomParams.gMatParams.w));
        albedo = mix(baseCol, accentCol, band * 0.28);
    }

    vec3 col = albedo * diff;
    out_var_SV_Target = vec4(clamp(linearToSRGB(col), 0.0, 1.0), 1.0);
}
)";

        const char *kShowroomPSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct type_ShowroomParams
{
    float4 gMatParams;
    float4 gBaseColor;
    float4 gAccentColor;
    float4 gCameraPos;
};

struct PSIn
{
    float4 position [[position]];
    float2 uv;
    float3 worldPos;
    float3 worldNormal;
};

static inline float3 linearToSRGB(float3 c)
{
    return pow(max(c, float3(0.0f)), float3(1.0f / 2.2f));
}

fragment float4 main0(
    PSIn in [[stage_in]],
    constant type_ShowroomParams &ShowroomParams [[buffer(0)]])
{
    float mode = ShowroomParams.gMatParams.x;
    float3 baseCol = ShowroomParams.gBaseColor.rgb;
    float3 accentCol = ShowroomParams.gAccentColor.rgb;

    if (mode > 1.5f)
    {
        float border = step(0.05f, in.uv.x) * step(in.uv.x, 0.95f)
                     * step(0.08f, in.uv.y) * step(in.uv.y, 0.92f);
        float stripe = 0.5f + 0.5f * sin(in.uv.x * 12.56637f + ShowroomParams.gMatParams.z);
        float3 panel = mix(baseCol, accentCol, stripe * 0.45f);
        float3 col = mix(float3(1.0f, 1.0f, 1.0f), panel, border) * ShowroomParams.gMatParams.y;
        return float4(saturate(linearToSRGB(col)), 1.0f);
    }

    float3 N = normalize(in.worldNormal);
    float3 L1 = normalize(float3(0.35f, 0.90f, -0.25f));
    float3 L2 = normalize(float3(-0.55f, 0.65f, 0.45f));
    float diff = 0.36f + 0.46f * saturate(dot(N, L1)) + 0.22f * saturate(dot(N, L2));

    float3 albedo = baseCol;
    if (mode > 0.5f)
    {
        float2 p = in.worldPos.xz * 0.75f;
        float2 cell = floor(p);
        float checker = fmod(abs(cell.x + cell.y), 2.0f);
        albedo = mix(baseCol, accentCol, checker * 0.35f);
        float2 f = abs(fract(p) - 0.5f);
        float grout = smoothstep(0.46f, 0.495f, max(f.x, f.y));
        albedo = mix(albedo, albedo * 0.55f, grout);
        float dist = length(in.worldPos.xz);
        albedo *= saturate(1.12f - dist * 0.032f);
    }
    else if (ShowroomParams.gMatParams.w > 0.5f)
    {
        float band = smoothstep(0.35f, 0.65f, 0.5f + 0.5f * sin(in.uv.x * ShowroomParams.gMatParams.w));
        albedo = mix(baseCol, accentCol, band * 0.28f);
    }

    float3 col = albedo * diff;
    return float4(saturate(linearToSRGB(col)), 1.0f);
}
)";

        // =====================================================================
        // 2. Reflective Exhibit PS (车身车漆 + 镀铬/拉丝铝/磨砂金属展品)
        // t0/s0 : gEnvCube      - 实时反射探针高分辨率 Cube (带 mip 链, G-03 & G-04)
        // t1/s1 : gIrradCube    - 经 Cube 带缩放 blit 降采样后的低分辨率漫反射环境光 Cube (G-14)
        // t2/s2 : gAlbedoTex    - sRGB 基础色纹理 (G-02)
        // gMatParams : x = roughness [0..1], y = metallic [0..1],
        //              z = maxEnvMip,        w = diffuseEnvWeight
        // =====================================================================

        const char *kReflectivePSHLSL = R"(
cbuffer type_ReflectParams : register(b0)
{
    float4 ReflectParams_gMatParams : packoffset(c0);
    float4 ReflectParams_gBaseTint : packoffset(c1);
    float4 ReflectParams_gCameraPos : packoffset(c2);
    float4 ReflectParams_gLightDir : packoffset(c3);
};

TextureCube<float4> gEnvCube : register(t0);
SamplerState samplergEnvCube : register(s0);

TextureCube<float4> gIrradCube : register(t1);
SamplerState samplergIrradCube : register(s1);

Texture2D<float4> gAlbedoTex : register(t2);
SamplerState samplergAlbedoTex : register(s2);

struct PSInput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float4 position    : SV_Position;
};

float3 srgbToLinear(float3 c)
{
    return pow(max(c, 0.0f), 2.2f);
}

float3 linearToSRGB(float3 c)
{
    return pow(max(c, 0.0f), 1.0f / 2.2f);
}

float4 main(PSInput input) : SV_Target0
{
    float3 N = normalize(input.worldNormal);
    float3 V = normalize(ReflectParams_gCameraPos.xyz - input.worldPos);
    float3 R = reflect(-V, N);

    float roughness = saturate(ReflectParams_gMatParams.x);
    float metallic  = saturate(ReflectParams_gMatParams.y);
    float maxMip    = ReflectParams_gMatParams.z;
    float envDiffW  = ReflectParams_gMatParams.w;

    // gAlbedoTex 使用 sRGB 格式，硬件采样自动解码到线性空间（G-02）
    float3 albedo = gAlbedoTex.Sample(samplergAlbedoTex, input.uv).rgb * ReflectParams_gBaseTint.rgb;

    // 实时反射探针存储的是展厅 sRGB 渲染结果，按粗糙度选 mip（G-03 & G-04）并转线性
    float specMip = roughness * maxMip;
    float3 specEnv = srgbToLinear(gEnvCube.SampleLevel(samplergEnvCube, R, specMip).rgb);

    // 漫反射环境光：采样经 Cube 带缩放 blit 拷贝出的低分辨率环境 Cube（G-14）
    float3 irrad = srgbToLinear(gIrradCube.SampleLevel(samplergIrradCube, N, 0.0f).rgb);

    float ndotv = saturate(dot(N, V));
    float3 F0 = lerp(float3(0.05f, 0.05f, 0.05f), albedo, metallic);
    float3 fresnel = F0 + (max(float3(1.0f - roughness, 1.0f - roughness, 1.0f - roughness), F0) - F0) * pow(1.0f - ndotv, 4.0f);

    float3 L = normalize(ReflectParams_gLightDir.xyz);
    float3 H = normalize(L + V);
    float ndotl = saturate(dot(N, L));
    float ndoth = saturate(dot(N, H));
    float specPow = lerp(96.0f, 8.0f, roughness);
    float directSpec = pow(ndoth, specPow) * lerp(0.85f, 0.15f, roughness);

    // 非金属：漫反射由低分辨率环境 Cube + 主方向光提供，清漆层叠加 Fresnel 镜面反射
    // 金属：由环境 Cube 粗糙度 mip 主导反射
    float3 kD = (1.0f - fresnel) * (1.0f - metallic);
    float3 diffuseLight = irrad * envDiffW + float3(0.55f, 0.54f, 0.52f) * ndotl;
    float3 color = kD * albedo * diffuseLight
                 + specEnv * fresnel * lerp(1.15f, 0.85f, roughness)
                 + float3(1.0f, 0.98f, 0.95f) * directSpec * lerp(0.35f, 0.75f, metallic);

    return float4(saturate(linearToSRGB(color)), 1.0f);
}
)";

        const char *kReflectivePSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_ReflectParams
{
    vec4 gMatParams;
    vec4 gBaseTint;
    vec4 gCameraPos;
    vec4 gLightDir;
} ReflectParams;

uniform samplerCube T3D_Combined_t0s0l8gEnvCubesamplergEnvCube;
uniform samplerCube T3D_Combined_t1s1l10gIrradCubesamplergIrradCube;
uniform sampler2D   T3D_Combined_t2s2l10gAlbedoTexsamplergAlbedoTex;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;

layout(location = 0) out vec4 out_var_SV_Target;

vec3 srgbToLinear(vec3 c)
{
    return pow(max(c, vec3(0.0)), vec3(2.2));
}

vec3 linearToSRGB(vec3 c)
{
    return pow(max(c, vec3(0.0)), vec3(1.0 / 2.2));
}

void main()
{
    vec3 N = normalize(in_var_TEXCOORD2);
    vec3 V = normalize(ReflectParams.gCameraPos.xyz - in_var_TEXCOORD1);
    vec3 R = reflect(-V, N);

    float roughness = clamp(ReflectParams.gMatParams.x, 0.0, 1.0);
    float metallic  = clamp(ReflectParams.gMatParams.y, 0.0, 1.0);
    float maxMip    = ReflectParams.gMatParams.z;
    float envDiffW  = ReflectParams.gMatParams.w;

    vec3 albedo = texture(T3D_Combined_t2s2l10gAlbedoTexsamplergAlbedoTex, in_var_TEXCOORD0).rgb * ReflectParams.gBaseTint.rgb;

    float specMip = roughness * maxMip;
    vec3 specEnv = srgbToLinear(textureLod(T3D_Combined_t0s0l8gEnvCubesamplergEnvCube, R, specMip).rgb);
    vec3 irrad = srgbToLinear(textureLod(T3D_Combined_t1s1l10gIrradCubesamplergIrradCube, N, 0.0).rgb);

    float ndotv = clamp(dot(N, V), 0.0, 1.0);
    vec3 F0 = mix(vec3(0.05), albedo, metallic);
    vec3 fresnel = F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(1.0 - ndotv, 4.0);

    vec3 L = normalize(ReflectParams.gLightDir.xyz);
    vec3 H = normalize(L + V);
    float ndotl = clamp(dot(N, L), 0.0, 1.0);
    float ndoth = clamp(dot(N, H), 0.0, 1.0);
    float specPow = mix(96.0, 8.0, roughness);
    float directSpec = pow(ndoth, specPow) * mix(0.85, 0.15, roughness);

    vec3 kD = (vec3(1.0) - fresnel) * (1.0 - metallic);
    vec3 diffuseLight = irrad * envDiffW + vec3(0.55, 0.54, 0.52) * ndotl;
    vec3 color = kD * albedo * diffuseLight
               + specEnv * fresnel * mix(1.15, 0.85, roughness)
               + vec3(1.0, 0.98, 0.95) * directSpec * mix(0.35, 0.75, metallic);

    out_var_SV_Target = vec4(clamp(linearToSRGB(color), 0.0, 1.0), 1.0);
}
)";

        const char *kReflectivePSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct type_ReflectParams
{
    float4 gMatParams;
    float4 gBaseTint;
    float4 gCameraPos;
    float4 gLightDir;
};

struct PSIn
{
    float4 position [[position]];
    float2 uv;
    float3 worldPos;
    float3 worldNormal;
};

static inline float3 srgbToLinear(float3 c)
{
    return pow(max(c, float3(0.0f)), float3(2.2f));
}

static inline float3 linearToSRGB(float3 c)
{
    return pow(max(c, float3(0.0f)), float3(1.0f / 2.2f));
}

fragment float4 main0(
    PSIn in [[stage_in]],
    constant type_ReflectParams &ReflectParams [[buffer(0)]],
    texturecube<float> gEnvCube [[texture(0)]],
    sampler samplergEnvCube [[sampler(0)]],
    texturecube<float> gIrradCube [[texture(1)]],
    sampler samplergIrradCube [[sampler(1)]],
    texture2d<float> gAlbedoTex [[texture(2)]],
    sampler samplergAlbedoTex [[sampler(2)]])
{
    float3 N = normalize(in.worldNormal);
    float3 V = normalize(ReflectParams.gCameraPos.xyz - in.worldPos);
    float3 R = reflect(-V, N);

    float roughness = saturate(ReflectParams.gMatParams.x);
    float metallic  = saturate(ReflectParams.gMatParams.y);
    float maxMip    = ReflectParams.gMatParams.z;
    float envDiffW  = ReflectParams.gMatParams.w;

    float3 albedo = gAlbedoTex.sample(samplergAlbedoTex, in.uv).rgb * ReflectParams.gBaseTint.rgb;

    float specMip = roughness * maxMip;
    float3 specEnv = srgbToLinear(gEnvCube.sample(samplergEnvCube, R, level(specMip)).rgb);
    float3 irrad = srgbToLinear(gIrradCube.sample(samplergIrradCube, N, level(0.0f)).rgb);

    float ndotv = saturate(dot(N, V));
    float3 F0 = mix(float3(0.05f, 0.05f, 0.05f), albedo, metallic);
    float3 fresnel = F0 + (max(float3(1.0f - roughness, 1.0f - roughness, 1.0f - roughness), F0) - F0) * pow(1.0f - ndotv, 4.0f);

    float3 L = normalize(ReflectParams.gLightDir.xyz);
    float3 H = normalize(L + V);
    float ndotl = saturate(dot(N, L));
    float ndoth = saturate(dot(N, H));
    float specPow = mix(96.0f, 8.0f, roughness);
    float directSpec = pow(ndoth, specPow) * mix(0.85f, 0.15f, roughness);

    float3 kD = (float3(1.0f) - fresnel) * (1.0f - metallic);
    float3 diffuseLight = irrad * envDiffW + float3(0.55f, 0.54f, 0.52f) * ndotl;
    float3 color = kD * albedo * diffuseLight
                 + specEnv * fresnel * mix(1.15f, 0.85f, roughness)
                 + float3(1.0f, 0.98f, 0.95f) * directSpec * mix(0.35f, 0.75f, metallic);

    return float4(saturate(linearToSRGB(color)), 1.0f);
}
)";

        // =====================================================================
        // 3. Fallback Exhibit PS (后端缺少反射探针能力时的安全降级版本)
        // =====================================================================

        const char *kFallbackPSHLSL = R"(
cbuffer type_ReflectParams : register(b0)
{
    float4 ReflectParams_gMatParams : packoffset(c0);
    float4 ReflectParams_gBaseTint : packoffset(c1);
    float4 ReflectParams_gCameraPos : packoffset(c2);
    float4 ReflectParams_gLightDir : packoffset(c3);
};

struct PSInput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float4 position    : SV_Position;
};

float4 main(PSInput input) : SV_Target0
{
    float3 N = normalize(input.worldNormal);
    float3 L = normalize(ReflectParams_gLightDir.xyz);
    float3 V = normalize(ReflectParams_gCameraPos.xyz - input.worldPos);
    float3 H = normalize(L + V);
    float ndotl = saturate(dot(N, L));
    float spec = pow(saturate(dot(N, H)), 32.0f) * 0.4f;
    float3 col = ReflectParams_gBaseTint.rgb * (0.35f + 0.65f * ndotl) + spec;
    return float4(saturate(pow(max(col, 0.0f), 1.0f / 2.2f)), 1.0f);
}
)";

        const char *kFallbackPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_ReflectParams
{
    vec4 gMatParams;
    vec4 gBaseTint;
    vec4 gCameraPos;
    vec4 gLightDir;
} ReflectParams;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec3 N = normalize(in_var_TEXCOORD2);
    vec3 L = normalize(ReflectParams.gLightDir.xyz);
    vec3 V = normalize(ReflectParams.gCameraPos.xyz - in_var_TEXCOORD1);
    vec3 H = normalize(L + V);
    float ndotl = clamp(dot(N, L), 0.0, 1.0);
    float spec = pow(clamp(dot(N, H), 0.0, 1.0), 32.0) * 0.4;
    vec3 col = ReflectParams.gBaseTint.rgb * (0.35 + 0.65 * ndotl) + vec3(spec);
    out_var_SV_Target = vec4(clamp(pow(max(col, vec3(0.0)), vec3(1.0 / 2.2)), 0.0, 1.0), 1.0);
}
)";

        const char *kFallbackPSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct type_ReflectParams
{
    float4 gMatParams;
    float4 gBaseTint;
    float4 gCameraPos;
    float4 gLightDir;
};

struct PSIn
{
    float4 position [[position]];
    float2 uv;
    float3 worldPos;
    float3 worldNormal;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant type_ReflectParams &ReflectParams [[buffer(0)]])
{
    float3 N = normalize(in.worldNormal);
    float3 L = normalize(ReflectParams.gLightDir.xyz);
    float3 V = normalize(ReflectParams.gCameraPos.xyz - in.worldPos);
    float3 H = normalize(L + V);
    float ndotl = saturate(dot(N, L));
    float spec = pow(saturate(dot(N, H)), 32.0f) * 0.4f;
    float3 col = ReflectParams.gBaseTint.rgb * (0.35f + 0.65f * ndotl) + float3(spec);
    return float4(saturate(pow(max(col, float3(0.0f)), float3(1.0f / 2.2f))), 1.0f);
}
)";

        const char *getShaderName(ReflectionProbeShaderKind kind, bool doubleSided)
        {
            switch (kind)
            {
            case ReflectionProbeShaderKind::kShowroomSurface:
                return doubleSided ? "ReflProbe-Showroom-2S" : "ReflProbe-Showroom";
            case ReflectionProbeShaderKind::kReflectiveExhibit:
                return doubleSided ? "ReflProbe-Exhibit-2S" : "ReflProbe-Exhibit";
            case ReflectionProbeShaderKind::kReflectiveFallback:
                return doubleSided ? "ReflProbe-Fallback-2S" : "ReflProbe-Fallback";
            default:
                return "ReflProbe-Unknown";
            }
        }

        const char *getPSCode(ReflectionProbeShaderKind kind, bool isGL, bool isMetal)
        {
            switch (kind)
            {
            case ReflectionProbeShaderKind::kShowroomSurface:
                return isMetal ? kShowroomPSMSL : (isGL ? kShowroomPSGL : kShowroomPSHLSL);
            case ReflectionProbeShaderKind::kReflectiveExhibit:
                return isMetal ? kReflectivePSMSL : (isGL ? kReflectivePSGL : kReflectivePSHLSL);
            case ReflectionProbeShaderKind::kReflectiveFallback:
                return isMetal ? kFallbackPSMSL : (isGL ? kFallbackPSGL : kFallbackPSHLSL);
            default:
                return nullptr;
            }
        }
    }

    //--------------------------------------------------------------------------

    ShaderPtr createReflectionProbeShader(ReflectionProbeShaderKind kind, bool doubleSided)
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "ReflectionProbeApp : no active renderer, skip shader creation !");
            return nullptr;
        }

        const String &rendererName = renderer->getName();
        const bool isD3D11 = (rendererName == RHIRenderer::DIRECT3D11);
        const bool isGL4 = (rendererName == RHIRenderer::OPENGL4);
        const bool isMetal = (rendererName == RHIRenderer::METAL);
        if (!isD3D11 && !isGL4 && !isMetal)
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "ReflectionProbeApp : renderer [%s] has no embedded shader sources yet, degrading gracefully !",
                rendererName.c_str());
            return nullptr;
        }

        const char *vsCode = isMetal ? kCommonVSMSL : (isGL4 ? kCommonVSGL : kCommonVSHLSL);
        const char *psCode = getPSCode(kind, isGL4, isMetal);
        if (vsCode == nullptr || psCode == nullptr)
        {
            return nullptr;
        }

        const SHADER_LANGUAGE lang = renderer->getShadingLanguage();

        ShaderKeyword vkw;
        vkw.addKeyword("");
        vkw.generate();
        ShaderKeyword pkw(vkw);

        ShaderVariantPtr vs = ShaderVariant::create(std::move(vkw), vsCode, strlen(vsCode));
        vs->setShaderStage(SHADER_STAGE::kVertex);
        vs->setLanguage(lang);

        ShaderVariantPtr ps = ShaderVariant::create(std::move(pkw), psCode, strlen(psCode));
        ps->setShaderStage(SHADER_STAGE::kPixel);
        ps->setLanguage(lang);

        RenderStatePtr renderState = RenderState::create();
        renderState->setBlendDesc(BlendDesc());
        renderState->setDepthStencilDesc(DepthStencilDesc());

        RasterizerDesc rasterDesc;
        rasterDesc.CullMode = doubleSided ? CullingMode::kNone : CullingMode::kBack;
        renderState->setRasterizerDesc(rasterDesc);

        PassPtr pass = Pass::create("ForwardBase");
        pass->addTag(ShaderLab::kBuiltinTagLightMode, ShaderLab::kBuiltinLightModeForwardBaseStr);
        if (T3D_FAILED(pass->addShaderVariant(vs->getShaderKeyword(), vs)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "ReflectionProbeApp : failed to add VS for [%s] !", getShaderName(kind, doubleSided));
            return nullptr;
        }
        if (T3D_FAILED(pass->addShaderVariant(ps->getShaderKeyword(), ps)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "ReflectionProbeApp : failed to add PS for [%s] !", getShaderName(kind, doubleSided));
            return nullptr;
        }
        pass->setRenderState(renderState);

        TechniquePtr tech = Technique::create(String(getShaderName(kind, doubleSided)) + "-Tech");
        tech->addPass(pass);
        tech->addTag(ShaderLab::kBuiltinTagQueue, ShaderLab::kBuiltinQueueGeometryStr);

        ShaderPtr shader = T3D_SHADER_MGR.createShader(getShaderName(kind, doubleSided));
        if (shader == nullptr)
        {
            return nullptr;
        }
        shader->addTechnique(tech);
        return shader;
    }
}
