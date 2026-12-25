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

#include "HiZOcclusionShaders.h"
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
        // 1. 通用 3D 顶点着色器（输出世界坐标、法线、UV、裁剪空间坐标与视图深度）
        // =====================================================================

        const char *kSceneVSHLSL = R"(
cbuffer type_Tiny3DPerDraw : register(b0)
{
    row_major float4x4 Tiny3DPerDraw_tiny3d_ObjectToWorld : packoffset(c0);
    row_major float4x4 Tiny3DPerDraw_tiny3d_WorldToObject : packoffset(c4);
};

cbuffer type_Tiny3DPerFrame : register(b1)
{
    row_major float4x4 Tiny3DPerFrame_tiny3d_MatrixV  : packoffset(c0);
    row_major float4x4 Tiny3DPerFrame_tiny3d_MatrixP  : packoffset(c4);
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
    float4 clipPos     : TEXCOORD3;
    float  viewDepth   : TEXCOORD4;
    float4 position    : SV_Position;
};

VSOutput main(VSInput input)
{
    VSOutput output;
    float4 worldPos = mul(Tiny3DPerDraw_tiny3d_ObjectToWorld, float4(input.position, 1.0f));
    float4 viewPos  = mul(Tiny3DPerFrame_tiny3d_MatrixV, worldPos);
    float4 clipPos  = mul(Tiny3DPerFrame_tiny3d_MatrixVP, worldPos);
    output.position    = clipPos;
    output.clipPos     = clipPos;
    output.worldPos    = worldPos.xyz;
    output.worldNormal = normalize(mul(Tiny3DPerDraw_tiny3d_ObjectToWorld, float4(input.normal, 0.0f)).xyz);
    output.uv          = input.uv;
    output.viewDepth   = abs(viewPos.z);
    return output;
}
)";

        const char *kSceneVSGL = R"(#version 400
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
layout(location = 3) out vec4 out_var_TEXCOORD3;
layout(location = 4) out float out_var_TEXCOORD4;

void main()
{
    vec4 worldPos = vec4(in_var_POSITION, 1.0) * Tiny3DPerDraw.tiny3d_ObjectToWorld;
    vec4 viewPos  = worldPos * Tiny3DPerFrame.tiny3d_MatrixV;
    vec4 clipPos  = worldPos * Tiny3DPerFrame.tiny3d_MatrixVP;
    gl_Position       = clipPos;
    out_var_TEXCOORD0 = in_var_TEXCOORD0;
    out_var_TEXCOORD1 = worldPos.xyz;
    out_var_TEXCOORD2 = normalize((vec4(in_var_NORMAL, 0.0) * Tiny3DPerDraw.tiny3d_ObjectToWorld).xyz);
    out_var_TEXCOORD3 = clipPos;
    out_var_TEXCOORD4 = abs(viewPos.z);
}
)";

        // =====================================================================
        // 2. 全屏降采样顶点着色器：将 [-1, 1] 平面直接投射至全屏 NDC
        // =====================================================================

        const char *kFullscreenVSHLSL = R"(
struct VSInput
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD0;
};

struct VSOutput
{
    float2 uv       : TEXCOORD0;
    float4 position : SV_Position;
};

VSOutput main(VSInput input)
{
    VSOutput output;
    output.position = float4(input.position.xy, 0.5f, 1.0f);
    // D3D11 RT: NDC y=+1 对应纹理 v=0（顶部）
    output.uv = float2(input.position.x * 0.5f + 0.5f, 0.5f - input.position.y * 0.5f);
    return output;
}
)";

        const char *kFullscreenVSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

out gl_PerVertex
{
    vec4 gl_Position;
};

layout(location = 0) in vec3 in_var_POSITION;
layout(location = 1) in vec3 in_var_NORMAL;
layout(location = 2) in vec2 in_var_TEXCOORD0;

layout(location = 0) out vec2 out_var_TEXCOORD0;

void main()
{
    gl_Position = vec4(in_var_POSITION.xy, 0.5, 1.0);
    // GL4 RT: NDC y=+1 对应纹理 v=1（顶部）
    out_var_TEXCOORD0 = vec2(in_var_POSITION.x * 0.5 + 0.5, in_var_POSITION.y * 0.5 + 0.5);
}
)";

        // =====================================================================
        // 3. 前置线性深度 PS：将归一化线性深度写入 R32_FLOAT RT（0=近，1=远）
        // =====================================================================

        const char *kLinearDepthPSHLSL = R"(
cbuffer type_DepthParams : register(b2)
{
    float4 gDepthRange : packoffset(c0); // x=near, y=far
};

struct PSInput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float4 clipPos     : TEXCOORD3;
    float  viewDepth   : TEXCOORD4;
};

float4 main(PSInput input) : SV_Target
{
    float zNorm = saturate((input.viewDepth - gDepthRange.x) / max(gDepthRange.y - gDepthRange.x, 0.001f));
    return float4(zNorm, zNorm, zNorm, 1.0f);
}
)";

        const char *kLinearDepthPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_DepthParams
{
    vec4 gDepthRange;
} DepthParams;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;
layout(location = 3) in vec4 in_var_TEXCOORD3;
layout(location = 4) in float in_var_TEXCOORD4;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    float zNorm = clamp((in_var_TEXCOORD4 - DepthParams.gDepthRange.x)
        / max(DepthParams.gDepthRange.y - DepthParams.gDepthRange.x, 0.001), 0.0, 1.0);
    out_var_SV_Target = vec4(zNorm, zNorm, zNorm, 1.0);
}
)";

        // =====================================================================
        // 4. 硬件 Min/Max 归约降采样 PS：
        //    gReduceParams.x = srcMipLevel（从上一级 mip 采样）
        //    采样器本身已绑定 SamplerReductionMode::kMin 或 kMax + Linear Filter，
        //    单次 SampleLevel 在 2x2 块中心采样即可由硬件完成精确最小/最大归约！
        // =====================================================================

        const char *kHiZReduceHWPSHLSL = R"(
cbuffer type_ReduceParams : register(b2)
{
    float4 gReduceParams : packoffset(c0); // x=srcMip, y=invSrcW, z=invSrcH, w=mode(0=min,1=max)
};

Texture2D<float4> gSrcDepth : register(t0);
SamplerState samplergSrcDepth : register(s0);

struct PSInput
{
    float2 uv : TEXCOORD0;
};

float4 main(PSInput input) : SV_Target
{
    float v = gSrcDepth.SampleLevel(samplergSrcDepth, input.uv, gReduceParams.x).r;
    return float4(v, v, v, 1.0f);
}
)";

        const char *kHiZReduceHWPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_ReduceParams
{
    vec4 gReduceParams;
} ReduceParams;

uniform sampler2D gSrcDepth;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    float v = textureLod(gSrcDepth, in_var_TEXCOORD0, ReduceParams.gReduceParams.x).r;
    out_var_SV_Target = vec4(v, v, v, 1.0);
}
)";

        // =====================================================================
        // 5. 软件 4-tap 归约降采样 PS（supportsSamplerMinMax == false 降级路径）
        // =====================================================================

        const char *kHiZReduceSWPSHLSL = R"(
cbuffer type_ReduceParams : register(b2)
{
    float4 gReduceParams : packoffset(c0); // x=srcMip, y=invSrcW, z=invSrcH, w=mode(0=min,1=max)
};

Texture2D<float4> gSrcDepth : register(t0);
SamplerState samplergSrcDepth : register(s0);

struct PSInput
{
    float2 uv : TEXCOORD0;
};

float4 main(PSInput input) : SV_Target
{
    float2 halfTexel = float2(gReduceParams.y, gReduceParams.z) * 0.5f;
    float lod = gReduceParams.x;
    float a = gSrcDepth.SampleLevel(samplergSrcDepth, input.uv + float2(-halfTexel.x, -halfTexel.y), lod).r;
    float b = gSrcDepth.SampleLevel(samplergSrcDepth, input.uv + float2( halfTexel.x, -halfTexel.y), lod).r;
    float c = gSrcDepth.SampleLevel(samplergSrcDepth, input.uv + float2(-halfTexel.x,  halfTexel.y), lod).r;
    float d = gSrcDepth.SampleLevel(samplergSrcDepth, input.uv + float2( halfTexel.x,  halfTexel.y), lod).r;
    float rMin = min(min(a, b), min(c, d));
    float rMax = max(max(a, b), max(c, d));
    float v = (gReduceParams.w > 0.5f) ? rMax : rMin;
    return float4(v, v, v, 1.0f);
}
)";

        const char *kHiZReduceSWPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_ReduceParams
{
    vec4 gReduceParams;
} ReduceParams;

uniform sampler2D gSrcDepth;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec2 halfTexel = vec2(ReduceParams.gReduceParams.y, ReduceParams.gReduceParams.z) * 0.5;
    float lod = ReduceParams.gReduceParams.x;
    float a = textureLod(gSrcDepth, in_var_TEXCOORD0 + vec2(-halfTexel.x, -halfTexel.y), lod).r;
    float b = textureLod(gSrcDepth, in_var_TEXCOORD0 + vec2( halfTexel.x, -halfTexel.y), lod).r;
    float c = textureLod(gSrcDepth, in_var_TEXCOORD0 + vec2(-halfTexel.x,  halfTexel.y), lod).r;
    float d = textureLod(gSrcDepth, in_var_TEXCOORD0 + vec2( halfTexel.x,  halfTexel.y), lod).r;
    float rMin = min(min(a, b), min(c, d));
    float rMax = max(max(a, b), max(c, d));
    float v = (ReduceParams.gReduceParams.w > 0.5) ? rMax : rMin;
    out_var_SV_Target = vec4(v, v, v, 1.0);
}
)";

        // =====================================================================
        // 6. 港口建筑/集装箱/码头表面 PS：
        //    - 程序化工业条纹 / 混凝土拼缝 / 海面波纹（按 gSurfaceParams.x 模式区分）
        //    - 黄昏暖阳主光 + 冷蓝天光半球照明 + 菲涅尔高光
        //    - 结合硬件 Hi-Z Max-Z 与 Min-Z 金字塔 (mip 2) 计算真实深度跳变轮廓
        //      deltaZ = maxZ - minZ，仅在集装箱/哨塔/立柱剪影边缘叠加夕阳丁达尔轮廓光！
        //      （若 Min/Max 归约失效退化为普通平均，maxZ == minZ，轮廓光彻底消失）
        // =====================================================================

        const char *kHarborSurfacePSHLSL = R"(
cbuffer type_HarborParams : register(b2)
{
    float4 gBaseColor     : packoffset(c0); // rgb=基础反照率, a=金属/高光强度
    float4 gCameraPos     : packoffset(c1); // xyz=相机世界坐标, w=time
    float4 gLightDir      : packoffset(c2); // xyz=夕阳主光方向, w=hizEdgeGain (主相机=1, 安防相机=0)
    float4 gSurfaceParams : packoffset(c3); // x=表面类型(0=混凝土,1=集装箱瓦楞,2=海面,3=金属钢架), y=tile, z=hizLod, w=nearFarScale
};

Texture2D<float4> gHiZMax : register(t0);
SamplerState samplergHiZMax : register(s0);
Texture2D<float4> gHiZMin : register(t1);
SamplerState samplergHiZMin : register(s1);

struct PSInput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float4 clipPos     : TEXCOORD3;
    float  viewDepth   : TEXCOORD4;
};

float4 main(PSInput input) : SV_Target
{
    float3 N = normalize(input.worldNormal);
    float3 L = normalize(gLightDir.xyz);
    float3 V = normalize(gCameraPos.xyz - input.worldPos);
    float  t = gCameraPos.w;
    float  surfType = gSurfaceParams.x;
    float  tile = max(gSurfaceParams.y, 1.0f);

    float3 albedo = gBaseColor.rgb;
    float  specPow = 32.0f;
    float  specScale = max(gBaseColor.a, 0.08f);

    if (surfType < 0.5f)
    {
        // 码头混凝土地板：伸缩缝 + 潮湿微反射
        float2 p = input.worldPos.xz * 0.28f;
        float2 g = abs(frac(p) - 0.5f);
        float seam = smoothstep(0.46f, 0.495f, max(g.x, g.y));
        float puddle = 0.5f + 0.5f * sin(p.x * 1.9f + 0.6f) * cos(p.y * 1.7f - 0.4f);
        albedo *= lerp(0.86f, 1.08f, puddle) * (1.0f - 0.22f * seam);
        specScale = lerp(0.18f, 0.55f, puddle);
        specPow = 48.0f;
    }
    else if (surfType < 1.5f)
    {
        // 港口工业集装箱：瓦楞凹凸条纹 + 顶部警戒白线
        float rib = 0.5f + 0.5f * sin(input.uv.x * 3.14159f * tile * 2.0f);
        float band = smoothstep(0.82f, 0.88f, input.uv.y) * (1.0f - smoothstep(0.92f, 0.96f, input.uv.y));
        albedo = albedo * (0.80f + 0.24f * rib) + float3(0.22f, 0.21f, 0.19f) * band;
        specPow = 28.0f;
    }
    else if (surfType < 2.5f)
    {
        // 黄昏港湾海面：动态波纹法线扰动 + 晚霞倒影高光
        float2 wp = input.worldPos.xz * 0.45f;
        float w1 = sin(wp.x * 1.8f + t * 1.6f) * cos(wp.y * 1.4f - t * 1.2f);
        float w2 = sin(wp.x * 3.1f - wp.y * 2.4f + t * 2.3f);
        N = normalize(N + float3(w1 * 0.14f, 0.0f, w2 * 0.14f));
        albedo = lerp(gBaseColor.rgb, float3(0.06f, 0.18f, 0.28f), 0.5f + 0.5f * w1);
        specPow = 96.0f;
        specScale = 0.95f;
    }
    else
    {
        // 钢结构龙门吊与灯塔桁架：金属感斜纹
        float diag = 0.5f + 0.5f * sin((input.uv.x + input.uv.y) * 3.14159f * tile);
        albedo *= (0.85f + 0.20f * diag);
        specPow = 64.0f;
        specScale = 0.65f;
    }

    float ndotl = saturate(dot(N, L));
    float ndotv = saturate(dot(N, V));
    float3 H = normalize(L + V);
    float spec = pow(saturate(dot(N, H)), specPow) * specScale;
    float fresnel = pow(1.0f - ndotv, 4.0f);

    float3 sunColor = float3(1.18f, 0.76f, 0.46f);
    float3 skyColor = float3(0.20f, 0.34f, 0.58f);
    float3 groundColor = float3(0.11f, 0.10f, 0.13f);
    float3 hemi = lerp(groundColor, skyColor, N.y * 0.5f + 0.5f);

    float3 col = albedo * (hemi * 0.55f + sunColor * ndotl * 0.95f)
               + sunColor * spec + skyColor * fresnel * 0.24f;

    // 基于硬件 Hi-Z Max-Z / Min-Z 归约金字塔的精细剪影深度跳变暖金轮廓光（采样 mip 1）
    if (gLightDir.w > 0.01f)
    {
        float2 ndc = input.clipPos.xy / max(input.clipPos.w, 1e-4f);
        float2 screenUV = float2(ndc.x * 0.5f + 0.5f, 0.5f - ndc.y * 0.5f);
        float lod = max(gSurfaceParams.z - 1.0f, 1.0f);
        float maxZ = gHiZMax.SampleLevel(samplergHiZMax, screenUV, lod).r;
        float minZ = gHiZMin.SampleLevel(samplergHiZMin, screenUV, lod).r;
        float zSpread = max(maxZ - minZ, 0.0f);
        float curZ = saturate((input.viewDepth - 0.5f) / 119.5f);
        float fgMask = 1.0f - smoothstep(0.015f, 0.09f, curZ - minZ);
        float edgeMask = smoothstep(0.06f, 0.28f, zSpread) * fgMask;
        float rimWeight = 0.22f + 0.78f * pow(1.0f - ndotv, 2.2f);
        float3 scatterTint = lerp(float3(1.25f, 0.70f, 0.24f), float3(0.42f, 0.88f, 1.05f), saturate(minZ * 2.0f));
        col += scatterTint * (edgeMask * rimWeight * 0.62f * gLightDir.w);
    }

    // 港湾晚霞远景大气雾
    float fog = saturate((input.viewDepth - 22.0f) / 62.0f);
    float3 fogColor = float3(0.14f, 0.17f, 0.26f);
    col = lerp(col, fogColor, fog * 0.65f);

    // Reinhard tone map + gamma
    col = col / (col + float3(1.0f, 1.0f, 1.0f));
    col = pow(max(col, 0.0f), 1.0f / 2.2f);
    return float4(col, 1.0f);
}
)";

        const char *kHarborSurfacePSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_HarborParams
{
    vec4 gBaseColor;
    vec4 gCameraPos;
    vec4 gLightDir;
    vec4 gSurfaceParams;
} HarborParams;

uniform sampler2D gHiZMax;
uniform sampler2D gHiZMin;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;
layout(location = 3) in vec4 in_var_TEXCOORD3;
layout(location = 4) in float in_var_TEXCOORD4;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec3 N = normalize(in_var_TEXCOORD2);
    vec3 L = normalize(HarborParams.gLightDir.xyz);
    vec3 V = normalize(HarborParams.gCameraPos.xyz - in_var_TEXCOORD1);
    float t = HarborParams.gCameraPos.w;
    float surfType = HarborParams.gSurfaceParams.x;
    float tile = max(HarborParams.gSurfaceParams.y, 1.0);

    vec3 albedo = HarborParams.gBaseColor.rgb;
    float specPow = 32.0;
    float specScale = max(HarborParams.gBaseColor.a, 0.08);

    if (surfType < 0.5)
    {
        vec2 p = in_var_TEXCOORD1.xz * 0.28;
        vec2 g = abs(fract(p) - 0.5);
        float seam = smoothstep(0.46, 0.495, max(g.x, g.y));
        float puddle = 0.5 + 0.5 * sin(p.x * 1.9 + 0.6) * cos(p.y * 1.7 - 0.4);
        albedo *= mix(0.86, 1.08, puddle) * (1.0 - 0.22 * seam);
        specScale = mix(0.18, 0.55, puddle);
        specPow = 48.0;
    }
    else if (surfType < 1.5)
    {
        float rib = 0.5 + 0.5 * sin(in_var_TEXCOORD0.x * 3.14159 * tile * 2.0);
        float band = smoothstep(0.82, 0.88, in_var_TEXCOORD0.y) * (1.0 - smoothstep(0.92, 0.96, in_var_TEXCOORD0.y));
        albedo = albedo * (0.80 + 0.24 * rib) + vec3(0.22, 0.21, 0.19) * band;
        specPow = 28.0;
    }
    else if (surfType < 2.5)
    {
        vec2 wp = in_var_TEXCOORD1.xz * 0.45;
        float w1 = sin(wp.x * 1.8 + t * 1.6) * cos(wp.y * 1.4 - t * 1.2);
        float w2 = sin(wp.x * 3.1 - wp.y * 2.4 + t * 2.3);
        N = normalize(N + vec3(w1 * 0.14, 0.0, w2 * 0.14));
        albedo = mix(HarborParams.gBaseColor.rgb, vec3(0.06, 0.18, 0.28), 0.5 + 0.5 * w1);
        specPow = 96.0;
        specScale = 0.95;
    }
    else
    {
        float diag = 0.5 + 0.5 * sin((in_var_TEXCOORD0.x + in_var_TEXCOORD0.y) * 3.14159 * tile);
        albedo *= (0.85 + 0.20 * diag);
        specPow = 64.0;
        specScale = 0.65;
    }

    float ndotl = clamp(dot(N, L), 0.0, 1.0);
    float ndotv = clamp(dot(N, V), 0.0, 1.0);
    vec3 H = normalize(L + V);
    float spec = pow(clamp(dot(N, H), 0.0, 1.0), specPow) * specScale;
    float fresnel = pow(1.0 - ndotv, 4.0);

    vec3 sunColor = vec3(1.18, 0.76, 0.46);
    vec3 skyColor = vec3(0.20, 0.34, 0.58);
    vec3 groundColor = vec3(0.11, 0.10, 0.13);
    vec3 hemi = mix(groundColor, skyColor, N.y * 0.5 + 0.5);

    vec3 col = albedo * (hemi * 0.55 + sunColor * ndotl * 0.95)
             + sunColor * spec + skyColor * fresnel * 0.24;

    if (HarborParams.gLightDir.w > 0.01)
    {
        vec2 ndc = in_var_TEXCOORD3.xy / max(in_var_TEXCOORD3.w, 1e-4);
        vec2 screenUV = vec2(ndc.x * 0.5 + 0.5, ndc.y * 0.5 + 0.5);
        float lod = max(HarborParams.gSurfaceParams.z - 1.0, 1.0);
        float maxZ = textureLod(gHiZMax, screenUV, lod).r;
        float minZ = textureLod(gHiZMin, screenUV, lod).r;
        float zSpread = max(maxZ - minZ, 0.0);
        float curZ = clamp((in_var_TEXCOORD4 - 0.5) / 119.5, 0.0, 1.0);
        float fgMask = 1.0 - smoothstep(0.015, 0.09, curZ - minZ);
        float edgeMask = smoothstep(0.06, 0.28, zSpread) * fgMask;
        float rimWeight = 0.22 + 0.78 * pow(1.0 - ndotv, 2.2);
        vec3 scatterTint = mix(vec3(1.25, 0.70, 0.24), vec3(0.42, 0.88, 1.05), clamp(minZ * 2.0, 0.0, 1.0));
        col += scatterTint * (edgeMask * rimWeight * 0.62 * HarborParams.gLightDir.w);
    }

    float fog = clamp((in_var_TEXCOORD4 - 22.0) / 62.0, 0.0, 1.0);
    vec3 fogColor = vec3(0.14, 0.17, 0.26);
    col = mix(col, fogColor, fog * 0.65);

    col = col / (col + vec3(1.0));
    col = pow(max(col, vec3(0.0)), vec3(1.0 / 2.2));
    out_var_SV_Target = vec4(col, 1.0);
}
)";

        // =====================================================================
        // 7. 巡检无人机 / 灯塔航标发光体 PS：自发光脉冲 + Hi-Z 深度边界感知增强
        // =====================================================================

        const char *kDroneBeaconPSHLSL = R"(
cbuffer type_BeaconParams : register(b2)
{
    float4 gBeaconColor : packoffset(c0); // rgb=航标发光色, a=强度
    float4 gBeaconMisc  : packoffset(c1); // x=time, y=near, z=far, w=hizLod
};

Texture2D<float4> gHiZMax : register(t0);
SamplerState samplergHiZMax : register(s0);
Texture2D<float4> gHiZMin : register(t1);
SamplerState samplergHiZMin : register(s1);

struct PSInput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float4 clipPos     : TEXCOORD3;
    float  viewDepth   : TEXCOORD4;
};

float4 main(PSInput input) : SV_Target
{
    float pulse = 0.82f + 0.18f * sin(gBeaconMisc.x * 4.5f + input.worldPos.x);
    float2 ndc = input.clipPos.xy / max(input.clipPos.w, 1e-4f);
    float2 screenUV = float2(ndc.x * 0.5f + 0.5f, 0.5f - ndc.y * 0.5f);
    float maxZ = gHiZMax.SampleLevel(samplergHiZMax, screenUV, gBeaconMisc.w).r;
    float minZ = gHiZMin.SampleLevel(samplergHiZMin, screenUV, gBeaconMisc.w).r;
    float zNorm = saturate((input.viewDepth - gBeaconMisc.y) / max(gBeaconMisc.z - gBeaconMisc.y, 0.001f));
    // 当无人机擦过大型遮挡物边缘（maxZ - minZ 显著）且可见时激发衍射星芒光环
    float edgeBoost = 1.0f + 0.75f * smoothstep(0.05f, 0.25f, max(maxZ - minZ, 0.0f));
    float vis = (zNorm <= maxZ + 0.04f) ? 1.0f : 0.35f;
    float3 col = gBeaconColor.rgb * (gBeaconColor.a * pulse * edgeBoost * vis);
    col = col / (col + float3(1.0f, 1.0f, 1.0f));
    col = pow(max(col, 0.0f), 1.0f / 2.2f);
    return float4(col, 1.0f);
}
)";

        const char *kDroneBeaconPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_BeaconParams
{
    vec4 gBeaconColor;
    vec4 gBeaconMisc;
} BeaconParams;

uniform sampler2D gHiZMax;
uniform sampler2D gHiZMin;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;
layout(location = 3) in vec4 in_var_TEXCOORD3;
layout(location = 4) in float in_var_TEXCOORD4;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    float pulse = 0.82 + 0.18 * sin(BeaconParams.gBeaconMisc.x * 4.5 + in_var_TEXCOORD1.x);
    vec2 ndc = in_var_TEXCOORD3.xy / max(in_var_TEXCOORD3.w, 1e-4);
    vec2 screenUV = vec2(ndc.x * 0.5 + 0.5, ndc.y * 0.5 + 0.5);
    float maxZ = textureLod(gHiZMax, screenUV, BeaconParams.gBeaconMisc.w).r;
    float minZ = textureLod(gHiZMin, screenUV, BeaconParams.gBeaconMisc.w).r;
    float zNorm = clamp((in_var_TEXCOORD4 - BeaconParams.gBeaconMisc.y)
        / max(BeaconParams.gBeaconMisc.z - BeaconParams.gBeaconMisc.y, 0.001), 0.0, 1.0);
    float edgeBoost = 1.0 + 0.75 * smoothstep(0.05, 0.25, max(maxZ - minZ, 0.0));
    float vis = (zNorm <= maxZ + 0.04) ? 1.0 : 0.35;
    vec3 col = BeaconParams.gBeaconColor.rgb * (BeaconParams.gBeaconColor.a * pulse * edgeBoost * vis);
    col = col / (col + vec3(1.0));
    col = pow(max(col, vec3(0.0)), vec3(1.0 / 2.2));
    out_var_SV_Target = vec4(col, 1.0);
}
)";

        // =====================================================================
        // 8. 指挥中心双路实时监控大屏 PS：
        //    上部 78%：显示经 Texture::copyTo 局部子区域精确 GPU 拷贝拼接的双相机实时画面
        //    下部 22%：大屏内部嵌入的三联实时深度雷达条（左=HiZ Min-Z, 中=HiZ Max-Z, 右=Max-Min 差值）
        // =====================================================================

        const char *kMonitorBoardPSHLSL = R"(
cbuffer type_MonitorParams : register(b2)
{
    float4 gMonitorInfo : packoffset(c0); // x=time, y=hizPreviewLod, z=hwMinMax(1/0), w=unused
};

Texture2D<float4> gBoardTex : register(t0);
SamplerState samplergBoardTex : register(s0);
Texture2D<float4> gHiZMax : register(t1);
SamplerState samplergHiZMax : register(s1);
Texture2D<float4> gHiZMin : register(t2);
SamplerState samplergHiZMin : register(s2);

struct PSInput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float4 clipPos     : TEXCOORD3;
    float  viewDepth   : TEXCOORD4;
};

float4 main(PSInput input) : SV_Target
{
    float2 uv = input.uv;
    float scanline = 0.94f + 0.06f * sin(uv.y * 220.0f + gMonitorInfo.x * 6.0f);

    // 外边框金属发光包边
    if (uv.x < 0.015f || uv.x > 0.985f || uv.y < 0.025f || uv.y > 0.975f)
    {
        return float4(0.10f, 0.16f, 0.24f, 1.0f);
    }

    // D3D11 CubeMesh UV.y=0 在上方或下方取决于生成方向，以 uv.y < 0.74 为主监控双画幅，uv.y >= 0.74 为底栏深度态势条
    if (uv.y < 0.74f)
    {
        float2 feedUV = float2(uv.x, uv.y / 0.74f);
        float3 feed = gBoardTex.SampleLevel(samplergBoardTex, feedUV, 0.0f).rgb;
        // 左右分屏细线
        float div = 1.0f - smoothstep(0.0f, 0.008f, abs(uv.x - 0.5f));
        float3 col = lerp(feed * scanline, float3(0.25f, 0.78f, 0.96f), div * 0.85f);
        return float4(col, 1.0f);
    }
    else
    {
        float stripV = (uv.y - 0.76f) / 0.21f;
        if (stripV < 0.0f || stripV > 1.0f)
        {
            return float4(0.06f, 0.10f, 0.15f, 1.0f);
        }
        float lod = gMonitorInfo.y;
        float3 col = float3(0.05f, 0.08f, 0.12f);
        if (uv.x < 0.33f)
        {
            float2 subUV = float2(uv.x / 0.33f, stripV);
            float zMin = gHiZMin.SampleLevel(samplergHiZMin, subUV, lod).r;
            col = lerp(float3(0.10f, 0.88f, 0.95f), float3(0.04f, 0.12f, 0.28f), zMin);
        }
        else if (uv.x < 0.66f)
        {
            float2 subUV = float2((uv.x - 0.33f) / 0.33f, stripV);
            float zMax = gHiZMax.SampleLevel(samplergHiZMax, subUV, lod).r;
            col = lerp(float3(1.00f, 0.62f, 0.18f), float3(0.14f, 0.06f, 0.12f), zMax);
        }
        else
        {
            float2 subUV = float2((uv.x - 0.66f) / 0.34f, stripV);
            float zMax = gHiZMax.SampleLevel(samplergHiZMax, subUV, lod).r;
            float zMin = gHiZMin.SampleLevel(samplergHiZMin, subUV, lod).r;
            float diff = saturate((zMax - zMin) * 3.5f);
            col = lerp(float3(0.05f, 0.07f, 0.11f), float3(0.98f, 0.92f, 0.25f), diff);
        }
        return float4(col * scanline, 1.0f);
    }
}
)";

        const char *kMonitorBoardPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_MonitorParams
{
    vec4 gMonitorInfo;
} MonitorParams;

uniform sampler2D gBoardTex;
uniform sampler2D gHiZMax;
uniform sampler2D gHiZMin;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;
layout(location = 3) in vec4 in_var_TEXCOORD3;
layout(location = 4) in float in_var_TEXCOORD4;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec2 uv = in_var_TEXCOORD0;
    float scanline = 0.94 + 0.06 * sin(uv.y * 220.0 + MonitorParams.gMonitorInfo.x * 6.0);

    if (uv.x < 0.015 || uv.x > 0.985 || uv.y < 0.025 || uv.y > 0.975)
    {
        out_var_SV_Target = vec4(0.10, 0.16, 0.24, 1.0);
        return;
    }

    if (uv.y < 0.74)
    {
        vec2 feedUV = vec2(uv.x, uv.y / 0.74);
        vec3 feed = textureLod(gBoardTex, feedUV, 0.0).rgb;
        float div = 1.0 - smoothstep(0.0, 0.008, abs(uv.x - 0.5));
        vec3 col = mix(feed * scanline, vec3(0.25, 0.78, 0.96), div * 0.85);
        out_var_SV_Target = vec4(col, 1.0);
    }
    else
    {
        float stripV = (uv.y - 0.76) / 0.21;
        if (stripV < 0.0 || stripV > 1.0)
        {
            out_var_SV_Target = vec4(0.06, 0.10, 0.15, 1.0);
            return;
        }
        float glV = stripV;
        float lod = MonitorParams.gMonitorInfo.y;
        vec3 col = vec3(0.05, 0.08, 0.12);
        if (uv.x < 0.33)
        {
            vec2 subUV = vec2(uv.x / 0.33, glV);
            float zMin = textureLod(gHiZMin, subUV, lod).r;
            col = mix(vec3(0.10, 0.88, 0.95), vec3(0.04, 0.12, 0.28), zMin);
        }
        else if (uv.x < 0.66)
        {
            vec2 subUV = vec2((uv.x - 0.33) / 0.33, glV);
            float zMax = textureLod(gHiZMax, subUV, lod).r;
            col = mix(vec3(1.00, 0.62, 0.18), vec3(0.14, 0.06, 0.12), zMax);
        }
        else
        {
            vec2 subUV = vec2((uv.x - 0.66) / 0.34, glV);
            float zMax = textureLod(gHiZMax, subUV, lod).r;
            float zMin = textureLod(gHiZMin, subUV, lod).r;
            float diff = clamp((zMax - zMin) * 3.5, 0.0, 1.0);
            col = mix(vec3(0.05, 0.07, 0.11), vec3(0.98, 0.92, 0.25), diff);
        }
        out_var_SV_Target = vec4(col * scanline, 1.0);
    }
}
)";

        // =====================================================================
        // 9. 无 Hi-Z 降级主表面 PS
        // =====================================================================

        const char *kSurfaceFallbackPSHLSL = R"(
cbuffer type_HarborParams : register(b2)
{
    float4 gBaseColor     : packoffset(c0);
    float4 gCameraPos     : packoffset(c1);
    float4 gLightDir      : packoffset(c2);
    float4 gSurfaceParams : packoffset(c3);
};

struct PSInput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float4 clipPos     : TEXCOORD3;
    float  viewDepth   : TEXCOORD4;
};

float4 main(PSInput input) : SV_Target
{
    float3 N = normalize(input.worldNormal);
    float3 L = normalize(gLightDir.xyz);
    float ndotl = saturate(dot(N, L));
    float3 col = gBaseColor.rgb * (0.35f + 0.65f * ndotl);
    col = pow(max(col, 0.0f), 1.0f / 2.2f);
    return float4(col, 1.0f);
}
)";

        const char *kSurfaceFallbackPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_HarborParams
{
    vec4 gBaseColor;
    vec4 gCameraPos;
    vec4 gLightDir;
    vec4 gSurfaceParams;
} HarborParams;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;
layout(location = 3) in vec4 in_var_TEXCOORD3;
layout(location = 4) in float in_var_TEXCOORD4;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec3 N = normalize(in_var_TEXCOORD2);
    vec3 L = normalize(HarborParams.gLightDir.xyz);
    float ndotl = clamp(dot(N, L), 0.0, 1.0);
    vec3 col = HarborParams.gBaseColor.rgb * (0.35 + 0.65 * ndotl);
    col = pow(max(col, vec3(0.0)), vec3(1.0 / 2.2));
    out_var_SV_Target = vec4(col, 1.0);
}
)";

        // =====================================================================
        // Metal Shading Language (MSL) 源码（E-5b）
        // =====================================================================

        const char *kSceneVSMSL = R"(
#include <metal_stdlib>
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
    float4 clipPos;
    float  viewDepth;
};

vertex VSOut main0(
    VSIn in [[stage_in]],
    constant Tiny3DPerDraw &perDraw [[buffer(0)]],
    constant Tiny3DPerFrame &perFrame [[buffer(1)]])
{
    VSOut out;
    float4 worldPos = float4(in.position, 1.0) * perDraw.tiny3d_ObjectToWorld;
    float4 viewPos  = worldPos * perFrame.tiny3d_MatrixV;
    float4 clipPos  = worldPos * perFrame.tiny3d_MatrixVP;
    out.position    = clipPos;
    out.clipPos     = clipPos;
    out.worldPos    = worldPos.xyz;
    out.worldNormal = normalize((float4(in.normal, 0.0) * perDraw.tiny3d_ObjectToWorld).xyz);
    out.uv          = in.uv;
    out.viewDepth   = abs(viewPos.z);
    return out;
}
)";

        const char *kFullscreenVSMSL = R"(
#include <metal_stdlib>
using namespace metal;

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
};

vertex VSOut main0(VSIn in [[stage_in]])
{
    VSOut out;
    out.position = float4(in.position.xy, 0.5, 1.0);
    // Metal RT: NDC y=+1 对应纹理 v=0（顶部）
    out.uv = float2(in.position.x * 0.5 + 0.5, 0.5 - in.position.y * 0.5);
    return out;
}
)";

        const char *kLinearDepthPSMSL = R"(
#include <metal_stdlib>
using namespace metal;

struct DepthParams
{
    float4 gDepthRange;
};

struct PSIn
{
    float4 position [[position]];
    float2 uv;
    float3 worldPos;
    float3 worldNormal;
    float4 clipPos;
    float  viewDepth;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant DepthParams &params [[buffer(2)]])
{
    float zNorm = saturate((in.viewDepth - params.gDepthRange.x)
        / max(params.gDepthRange.y - params.gDepthRange.x, 0.001));
    return float4(zNorm, zNorm, zNorm, 1.0);
}
)";

        const char *kHiZReduceHWPSMSL = R"(
#include <metal_stdlib>
using namespace metal;

struct ReduceParams
{
    float4 gReduceParams;
};

struct PSIn
{
    float4 position [[position]];
    float2 uv;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant ReduceParams &params [[buffer(2)]],
    texture2d<float> gSrcDepth [[texture(0)]],
    sampler samplergSrcDepth [[sampler(0)]])
{
    float v = gSrcDepth.sample(samplergSrcDepth, in.uv, level(params.gReduceParams.x)).r;
    return float4(v, v, v, 1.0);
}
)";

        const char *kHiZReduceSWPSMSL = R"(
#include <metal_stdlib>
using namespace metal;

struct ReduceParams
{
    float4 gReduceParams;
};

struct PSIn
{
    float4 position [[position]];
    float2 uv;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant ReduceParams &params [[buffer(2)]],
    texture2d<float> gSrcDepth [[texture(0)]],
    sampler samplergSrcDepth [[sampler(0)]])
{
    float2 halfTexel = float2(params.gReduceParams.y, params.gReduceParams.z) * 0.5;
    float lod = params.gReduceParams.x;
    float a = gSrcDepth.sample(samplergSrcDepth, in.uv + float2(-halfTexel.x, -halfTexel.y), level(lod)).r;
    float b = gSrcDepth.sample(samplergSrcDepth, in.uv + float2( halfTexel.x, -halfTexel.y), level(lod)).r;
    float c = gSrcDepth.sample(samplergSrcDepth, in.uv + float2(-halfTexel.x,  halfTexel.y), level(lod)).r;
    float d = gSrcDepth.sample(samplergSrcDepth, in.uv + float2( halfTexel.x,  halfTexel.y), level(lod)).r;
    float rMin = min(min(a, b), min(c, d));
    float rMax = max(max(a, b), max(c, d));
    float v = (params.gReduceParams.w > 0.5) ? rMax : rMin;
    return float4(v, v, v, 1.0);
}
)";

        const char *kHarborSurfacePSMSL = R"(
#include <metal_stdlib>
using namespace metal;

struct HarborParams
{
    float4 gBaseColor;
    float4 gCameraPos;
    float4 gLightDir;
    float4 gSurfaceParams;
};

struct PSIn
{
    float4 position [[position]];
    float2 uv;
    float3 worldPos;
    float3 worldNormal;
    float4 clipPos;
    float  viewDepth;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant HarborParams &params [[buffer(2)]],
    texture2d<float> gHiZMax [[texture(0)]],
    sampler samplergHiZMax [[sampler(0)]],
    texture2d<float> gHiZMin [[texture(1)]],
    sampler samplergHiZMin [[sampler(1)]])
{
    float3 N = normalize(in.worldNormal);
    float3 L = normalize(params.gLightDir.xyz);
    float3 V = normalize(params.gCameraPos.xyz - in.worldPos);
    float  t = params.gCameraPos.w;
    float  surfType = params.gSurfaceParams.x;
    float  tile = max(params.gSurfaceParams.y, 1.0);

    float3 albedo = params.gBaseColor.rgb;
    float  specPow = 32.0;
    float  specScale = max(params.gBaseColor.a, 0.08);

    if (surfType < 0.5)
    {
        float2 p = in.worldPos.xz * 0.28;
        float2 g = abs(fract(p) - 0.5);
        float seam = smoothstep(0.46, 0.495, max(g.x, g.y));
        float puddle = 0.5 + 0.5 * sin(p.x * 1.9 + 0.6) * cos(p.y * 1.7 - 0.4);
        albedo *= mix(0.86, 1.08, puddle) * (1.0 - 0.22 * seam);
        specScale = mix(0.18, 0.55, puddle);
        specPow = 48.0;
    }
    else if (surfType < 1.5)
    {
        float rib = 0.5 + 0.5 * sin(in.uv.x * 3.14159 * tile * 2.0);
        float band = smoothstep(0.82, 0.88, in.uv.y) * (1.0 - smoothstep(0.92, 0.96, in.uv.y));
        albedo = albedo * (0.80 + 0.24 * rib) + float3(0.22, 0.21, 0.19) * band;
        specPow = 28.0;
    }
    else if (surfType < 2.5)
    {
        float2 wp = in.worldPos.xz * 0.45;
        float w1 = sin(wp.x * 1.8 + t * 1.6) * cos(wp.y * 1.4 - t * 1.2);
        float w2 = sin(wp.x * 3.1 - wp.y * 2.4 + t * 2.3);
        N = normalize(N + float3(w1 * 0.14, 0.0, w2 * 0.14));
        albedo = mix(params.gBaseColor.rgb, float3(0.06, 0.18, 0.28), 0.5 + 0.5 * w1);
        specPow = 96.0;
        specScale = 0.95;
    }
    else
    {
        float diag = 0.5 + 0.5 * sin((in.uv.x + in.uv.y) * 3.14159 * tile);
        albedo *= (0.85 + 0.20 * diag);
        specPow = 64.0;
        specScale = 0.65;
    }

    float ndotl = saturate(dot(N, L));
    float ndotv = saturate(dot(N, V));
    float3 H = normalize(L + V);
    float spec = pow(saturate(dot(N, H)), specPow) * specScale;
    float fresnel = pow(1.0 - ndotv, 4.0);

    float3 sunColor = float3(1.18, 0.76, 0.46);
    float3 skyColor = float3(0.20, 0.34, 0.58);
    float3 groundColor = float3(0.11, 0.10, 0.13);
    float3 hemi = mix(groundColor, skyColor, N.y * 0.5 + 0.5);

    float3 col = albedo * (hemi * 0.55 + sunColor * ndotl * 0.95)
               + sunColor * spec + skyColor * fresnel * 0.24;

    if (params.gLightDir.w > 0.01)
    {
        float2 ndc = in.clipPos.xy / max(in.clipPos.w, 1e-4);
        float2 screenUV = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
        float lod = max(params.gSurfaceParams.z - 1.0, 1.0);
        float maxZ = gHiZMax.sample(samplergHiZMax, screenUV, level(lod)).r;
        float minZ = gHiZMin.sample(samplergHiZMin, screenUV, level(lod)).r;
        float zSpread = max(maxZ - minZ, 0.0);
        float curZ = saturate((in.viewDepth - 0.5) / 119.5);
        float fgMask = 1.0 - smoothstep(0.015, 0.09, curZ - minZ);
        float edgeMask = smoothstep(0.06, 0.28, zSpread) * fgMask;
        float rimWeight = 0.22 + 0.78 * pow(1.0 - ndotv, 2.2);
        float3 scatterTint = mix(float3(1.25, 0.70, 0.24), float3(0.42, 0.88, 1.05), saturate(minZ * 2.0));
        col += scatterTint * (edgeMask * rimWeight * 0.62 * params.gLightDir.w);
    }

    float fog = saturate((in.viewDepth - 22.0) / 62.0);
    float3 fogColor = float3(0.14, 0.17, 0.26);
    col = mix(col, fogColor, fog * 0.65);

    col = col / (col + float3(1.0, 1.0, 1.0));
    col = pow(max(col, float3(0.0)), float3(1.0 / 2.2));
    return float4(col, 1.0);
}
)";

        const char *kDroneBeaconPSMSL = R"(
#include <metal_stdlib>
using namespace metal;

struct BeaconParams
{
    float4 gBeaconColor;
    float4 gBeaconMisc;
};

struct PSIn
{
    float4 position [[position]];
    float2 uv;
    float3 worldPos;
    float3 worldNormal;
    float4 clipPos;
    float  viewDepth;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant BeaconParams &params [[buffer(2)]],
    texture2d<float> gHiZMax [[texture(0)]],
    sampler samplergHiZMax [[sampler(0)]],
    texture2d<float> gHiZMin [[texture(1)]],
    sampler samplergHiZMin [[sampler(1)]])
{
    float pulse = 0.82 + 0.18 * sin(params.gBeaconMisc.x * 4.5 + in.worldPos.x);
    float2 ndc = in.clipPos.xy / max(in.clipPos.w, 1e-4);
    float2 screenUV = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
    float maxZ = gHiZMax.sample(samplergHiZMax, screenUV, level(params.gBeaconMisc.w)).r;
    float minZ = gHiZMin.sample(samplergHiZMin, screenUV, level(params.gBeaconMisc.w)).r;
    float zNorm = saturate((in.viewDepth - params.gBeaconMisc.y)
        / max(params.gBeaconMisc.z - params.gBeaconMisc.y, 0.001));
    float edgeBoost = 1.0 + 0.75 * smoothstep(0.05, 0.25, max(maxZ - minZ, 0.0));
    float vis = (zNorm <= maxZ + 0.04) ? 1.0 : 0.35;
    float3 col = params.gBeaconColor.rgb * (params.gBeaconColor.a * pulse * edgeBoost * vis);
    col = col / (col + float3(1.0, 1.0, 1.0));
    col = pow(max(col, float3(0.0)), float3(1.0 / 2.2));
    return float4(col, 1.0);
}
)";

        const char *kMonitorBoardPSMSL = R"(
#include <metal_stdlib>
using namespace metal;

struct MonitorParams
{
    float4 gMonitorInfo;
};

struct PSIn
{
    float4 position [[position]];
    float2 uv;
    float3 worldPos;
    float3 worldNormal;
    float4 clipPos;
    float  viewDepth;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant MonitorParams &params [[buffer(2)]],
    texture2d<float> gBoardTex [[texture(0)]],
    sampler samplergBoardTex [[sampler(0)]],
    texture2d<float> gHiZMax [[texture(1)]],
    sampler samplergHiZMax [[sampler(1)]],
    texture2d<float> gHiZMin [[texture(2)]],
    sampler samplergHiZMin [[sampler(2)]])
{
    float2 uv = in.uv;
    float scanline = 0.94 + 0.06 * sin(uv.y * 220.0 + params.gMonitorInfo.x * 6.0);

    if (uv.x < 0.015 || uv.x > 0.985 || uv.y < 0.025 || uv.y > 0.975)
    {
        return float4(0.10, 0.16, 0.24, 1.0);
    }

    if (uv.y < 0.74)
    {
        float2 feedUV = float2(uv.x, uv.y / 0.74);
        float3 feed = gBoardTex.sample(samplergBoardTex, feedUV, level(0.0)).rgb;
        float div = 1.0 - smoothstep(0.0, 0.008, abs(uv.x - 0.5));
        float3 col = mix(feed * scanline, float3(0.25, 0.78, 0.96), div * 0.85);
        return float4(col, 1.0);
    }
    else
    {
        float stripV = (uv.y - 0.76) / 0.21;
        if (stripV < 0.0 || stripV > 1.0)
        {
            return float4(0.06, 0.10, 0.15, 1.0);
        }
        float lod = params.gMonitorInfo.y;
        float3 col = float3(0.05, 0.08, 0.12);
        if (uv.x < 0.33)
        {
            float2 subUV = float2(uv.x / 0.33, stripV);
            float zMin = gHiZMin.sample(samplergHiZMin, subUV, level(lod)).r;
            col = mix(float3(0.10, 0.88, 0.95), float3(0.04, 0.12, 0.28), zMin);
        }
        else if (uv.x < 0.66)
        {
            float2 subUV = float2((uv.x - 0.33) / 0.33, stripV);
            float zMax = gHiZMax.sample(samplergHiZMax, subUV, level(lod)).r;
            col = mix(float3(1.00, 0.62, 0.18), float3(0.14, 0.06, 0.12), zMax);
        }
        else
        {
            float2 subUV = float2((uv.x - 0.66) / 0.34, stripV);
            float zMax = gHiZMax.sample(samplergHiZMax, subUV, level(lod)).r;
            float zMin = gHiZMin.sample(samplergHiZMin, subUV, level(lod)).r;
            float diff = saturate((zMax - zMin) * 3.5);
            col = mix(float3(0.05, 0.07, 0.11), float3(0.98, 0.92, 0.25), diff);
        }
        return float4(col * scanline, 1.0);
    }
}
)";

        const char *kSurfaceFallbackPSMSL = R"(
#include <metal_stdlib>
using namespace metal;

struct HarborParams
{
    float4 gBaseColor;
    float4 gCameraPos;
    float4 gLightDir;
    float4 gSurfaceParams;
};

struct PSIn
{
    float4 position [[position]];
    float2 uv;
    float3 worldPos;
    float3 worldNormal;
    float4 clipPos;
    float  viewDepth;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant HarborParams &params [[buffer(2)]])
{
    float3 N = normalize(in.worldNormal);
    float3 L = normalize(params.gLightDir.xyz);
    float ndotl = saturate(dot(N, L));
    float3 col = params.gBaseColor.rgb * (0.35 + 0.65 * ndotl);
    col = pow(max(col, float3(0.0)), float3(1.0 / 2.2));
    return float4(col, 1.0);
}
)";

        const char *getShaderName(HiZShaderKind kind, bool doubleSided, bool disableDepth)
        {
            switch (kind)
            {
            case HiZShaderKind::kLinearDepth:     return doubleSided ? "HiZ-LinearDepth-2S" : "HiZ-LinearDepth";
            case HiZShaderKind::kHiZReduceHW:     return disableDepth ? "HiZ-ReduceHW-NoZ" : "HiZ-ReduceHW";
            case HiZShaderKind::kHiZReduceSW:     return disableDepth ? "HiZ-ReduceSW-NoZ" : "HiZ-ReduceSW";
            case HiZShaderKind::kHarborSurface:   return doubleSided ? "HiZ-HarborSurface-2S" : "HiZ-HarborSurface";
            case HiZShaderKind::kDroneBeacon:     return "HiZ-DroneBeacon";
            case HiZShaderKind::kMonitorBoard:    return doubleSided ? "HiZ-MonitorBoard-2S" : "HiZ-MonitorBoard";
            case HiZShaderKind::kSurfaceFallback: return "HiZ-SurfaceFallback";
            default:                              return "HiZ-Unknown";
            }
        }

        const char *getVSCode(HiZShaderKind kind, bool isGL, bool isMetal)
        {
            if (kind == HiZShaderKind::kHiZReduceHW || kind == HiZShaderKind::kHiZReduceSW)
            {
                return isMetal ? kFullscreenVSMSL : (isGL ? kFullscreenVSGL : kFullscreenVSHLSL);
            }
            return isMetal ? kSceneVSMSL : (isGL ? kSceneVSGL : kSceneVSHLSL);
        }

        const char *getPSCode(HiZShaderKind kind, bool isGL, bool isMetal)
        {
            switch (kind)
            {
            case HiZShaderKind::kLinearDepth:
                return isMetal ? kLinearDepthPSMSL : (isGL ? kLinearDepthPSGL : kLinearDepthPSHLSL);
            case HiZShaderKind::kHiZReduceHW:
                return isMetal ? kHiZReduceHWPSMSL : (isGL ? kHiZReduceHWPSGL : kHiZReduceHWPSHLSL);
            case HiZShaderKind::kHiZReduceSW:
                return isMetal ? kHiZReduceSWPSMSL : (isGL ? kHiZReduceSWPSGL : kHiZReduceSWPSHLSL);
            case HiZShaderKind::kHarborSurface:
                return isMetal ? kHarborSurfacePSMSL : (isGL ? kHarborSurfacePSGL : kHarborSurfacePSHLSL);
            case HiZShaderKind::kDroneBeacon:
                return isMetal ? kDroneBeaconPSMSL : (isGL ? kDroneBeaconPSGL : kDroneBeaconPSHLSL);
            case HiZShaderKind::kMonitorBoard:
                return isMetal ? kMonitorBoardPSMSL : (isGL ? kMonitorBoardPSGL : kMonitorBoardPSHLSL);
            case HiZShaderKind::kSurfaceFallback:
                return isMetal ? kSurfaceFallbackPSMSL : (isGL ? kSurfaceFallbackPSGL : kSurfaceFallbackPSHLSL);
            default:
                return nullptr;
            }
        }
    }

    //--------------------------------------------------------------------------

    ShaderPtr createHiZOcclusionShader(HiZShaderKind kind, bool doubleSided, bool disableDepth)
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "HiZOcclusionApp : no active renderer, skip shader creation !");
            return nullptr;
        }

        const String &rendererName = renderer->getName();
        const bool isD3D11 = (rendererName == RHIRenderer::DIRECT3D11);
        const bool isGL4 = (rendererName == RHIRenderer::OPENGL4);
        const bool isMetal = (rendererName == RHIRenderer::METAL);
        if (!isD3D11 && !isGL4 && !isMetal)
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "HiZOcclusionApp : renderer [%s] has no embedded shader sources yet, degrading gracefully !",
                rendererName.c_str());
            return nullptr;
        }

        const char *vsCode = getVSCode(kind, isGL4, isMetal);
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

        ShaderVariantPtr vs = ShaderVariant::create(std::move(vkw), vsCode, std::strlen(vsCode));
        vs->setShaderStage(SHADER_STAGE::kVertex);
        vs->setLanguage(lang);

        ShaderVariantPtr ps = ShaderVariant::create(std::move(pkw), psCode, std::strlen(psCode));
        ps->setShaderStage(SHADER_STAGE::kPixel);
        ps->setLanguage(lang);

        RenderStatePtr renderState = RenderState::create();
        renderState->setBlendDesc(BlendDesc());

        DepthStencilDesc dsDesc;
        if (disableDepth)
        {
            dsDesc.DepthTestEnable = false;
            dsDesc.DepthWriteEnable = false;
        }
        renderState->setDepthStencilDesc(dsDesc);

        RasterizerDesc rasterDesc;
        rasterDesc.CullMode = (doubleSided || disableDepth) ? CullingMode::kNone : CullingMode::kBack;
        renderState->setRasterizerDesc(rasterDesc);

        const char *shaderName = getShaderName(kind, doubleSided, disableDepth);
        PassPtr pass = Pass::create("ForwardBase");
        pass->addTag(ShaderLab::kBuiltinTagLightMode, ShaderLab::kBuiltinLightModeForwardBaseStr);
        if (T3D_FAILED(pass->addShaderVariant(vs->getShaderKeyword(), vs)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "HiZOcclusionApp : failed to add VS for [%s] !", shaderName);
            return nullptr;
        }
        if (T3D_FAILED(pass->addShaderVariant(ps->getShaderKeyword(), ps)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "HiZOcclusionApp : failed to add PS for [%s] !", shaderName);
            return nullptr;
        }
        pass->setRenderState(renderState);

        TechniquePtr tech = Technique::create(String(shaderName) + "-Tech");
        tech->addPass(pass);
        tech->addTag(ShaderLab::kBuiltinTagQueue, ShaderLab::kBuiltinQueueGeometryStr);

        ShaderPtr shader = T3D_SHADER_MGR.createShader(shaderName);
        if (shader == nullptr)
        {
            return nullptr;
        }
        shader->addTechnique(tech);
        return shader;
    }
}
