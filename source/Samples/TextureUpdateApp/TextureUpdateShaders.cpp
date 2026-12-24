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

#include "TextureUpdateShaders.h"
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
        // 输入：POSITION, NORMAL, TEXCOORD0
        // 输出：TEXCOORD0 = uv, TEXCOORD1 = worldPos, TEXCOORD2 = worldNormal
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
        // 1. Solid Lit Shader (展厅地面网格 + 展台底座)
        // gParams.x > 0.5 时绘制世界坐标地面网格；gTint.rgb 为主色调
        // =====================================================================

        const char *kSolidLitPSHLSL = R"(
cbuffer type_TexUpdateParams : register(b0)
{
    float4 TexUpdateParams_gParams : packoffset(c0);
    float4 TexUpdateParams_gCameraPos : packoffset(c1);
    float4 TexUpdateParams_gTint : packoffset(c2);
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
    float3 n = normalize(input.worldNormal);
    float3 lightDir = normalize(float3(0.45f, 0.85f, -0.35f));
    float ndl = saturate(dot(n, lightDir));
    float3 baseCol = TexUpdateParams_gTint.rgb;

    if (TexUpdateParams_gParams.x > 0.5f)
    {
        float2 grid = abs(frac(input.worldPos.xz) - 0.5f);
        float lineMask = 1.0f - smoothstep(0.45f, 0.49f, max(grid.x, grid.y));
        baseCol = lerp(baseCol * 1.6f, baseCol, lineMask);
        float dist = length(input.worldPos.xz);
        baseCol *= saturate(1.15f - dist * 0.035f);
    }

    float3 col = baseCol * (0.42f + 0.58f * ndl);
    return float4(col, 1.0f);
}
)";

        const char *kSolidLitPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_TexUpdateParams
{
    vec4 gParams;
    vec4 gCameraPos;
    vec4 gTint;
} TexUpdateParams;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec3 n = normalize(in_var_TEXCOORD2);
    vec3 lightDir = normalize(vec3(0.45, 0.85, -0.35));
    float ndl = clamp(dot(n, lightDir), 0.0, 1.0);
    vec3 baseCol = TexUpdateParams.gTint.rgb;

    if (TexUpdateParams.gParams.x > 0.5)
    {
        vec2 grid = abs(fract(in_var_TEXCOORD1.xz) - 0.5);
        float lineMask = 1.0 - smoothstep(0.45, 0.49, max(grid.x, grid.y));
        baseCol = mix(baseCol * 1.6, baseCol, lineMask);
        float dist = length(in_var_TEXCOORD1.xz);
        baseCol *= clamp(1.15 - dist * 0.035, 0.0, 1.0);
    }

    vec3 col = baseCol * (0.42 + 0.58 * ndl);
    out_var_SV_Target = vec4(col, 1.0);
}
)";

        const char *kSolidLitPSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct type_TexUpdateParams
{
    float4 gParams;
    float4 gCameraPos;
    float4 gTint;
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
    constant type_TexUpdateParams &TexUpdateParams [[buffer(0)]])
{
    float3 N = normalize(in.worldNormal);
    float3 L = normalize(float3(0.45f, 0.82f, 0.35f));
    float ndl = saturate(dot(N, L));
    float3 baseCol = TexUpdateParams.gTint.rgb;

    if (TexUpdateParams.gParams.x > 0.5f)
    {
        float2 cell = abs(fract(in.worldPos.xz * 0.5f + 0.5f) - 0.5f);
        float line = smoothstep(0.03f, 0.0f, min(cell.x, cell.y));
        baseCol = mix(baseCol, float3(0.28f, 0.34f, 0.42f), line * 0.65f);
    }

    float3 col = baseCol * (0.42f + 0.58f * ndl);
    return float4(col, 1.0f);
}
)";

        // =====================================================================
        // 2. Texture2D Sample Shader (展台 1 / 2 / 3)
        // gParams.x : mipLevel (< 0 时常规 Sample，>= 0 时 SampleLevel)
        // =====================================================================

        const char *kTex2DPSHLSL = R"(
cbuffer type_TexUpdateParams : register(b0)
{
    float4 TexUpdateParams_gParams : packoffset(c0);
    float4 TexUpdateParams_gCameraPos : packoffset(c1);
    float4 TexUpdateParams_gTint : packoffset(c2);
};

Texture2D<float4> gTex : register(t0);
SamplerState samplergTex : register(s1);

struct PSInput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float4 position    : SV_Position;
};

float4 main(PSInput input) : SV_Target0
{
    float4 c;
    if (TexUpdateParams_gParams.x >= 0.0f)
    {
        c = gTex.SampleLevel(samplergTex, input.uv, TexUpdateParams_gParams.x);
    }
    else
    {
        c = gTex.Sample(samplergTex, input.uv);
    }
    return float4(c.rgb * TexUpdateParams_gTint.rgb, 1.0f);
}
)";

        const char *kTex2DPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_TexUpdateParams
{
    vec4 gParams;
    vec4 gCameraPos;
    vec4 gTint;
} TexUpdateParams;

uniform sampler2D T3D_Combined_t0s1l4gTexsamplergTex;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec4 c;
    if (TexUpdateParams.gParams.x >= 0.0)
    {
        c = textureLod(T3D_Combined_t0s1l4gTexsamplergTex, in_var_TEXCOORD0, TexUpdateParams.gParams.x);
    }
    else
    {
        c = texture(T3D_Combined_t0s1l4gTexsamplergTex, in_var_TEXCOORD0);
    }
    out_var_SV_Target = vec4(c.rgb * TexUpdateParams.gTint.rgb, 1.0);
}
)";

        const char *kTex2DPSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct type_TexUpdateParams
{
    float4 gParams;
    float4 gCameraPos;
    float4 gTint;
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
    constant type_TexUpdateParams &TexUpdateParams [[buffer(0)]],
    texture2d<float> gTex [[texture(0)]],
    sampler samplergTex [[sampler(0)]])
{
    float4 c;
    if (TexUpdateParams.gParams.x >= 0.0f)
    {
        c = gTex.sample(samplergTex, in.uv, level(TexUpdateParams.gParams.x));
    }
    else
    {
        c = gTex.sample(samplergTex, in.uv);
    }
    return float4(c.rgb * TexUpdateParams.gTint.rgb, 1.0f);
}
)";

        // =====================================================================
        // 3. Texture2DArray Shader (展台 4)
        // gParams.x : sliceIndex, gParams.y : mipLevel
        // =====================================================================

        const char *kTex2DArrayPSHLSL = R"(
cbuffer type_TexUpdateParams : register(b0)
{
    float4 TexUpdateParams_gParams : packoffset(c0);
    float4 TexUpdateParams_gCameraPos : packoffset(c1);
    float4 TexUpdateParams_gTint : packoffset(c2);
};

Texture2DArray<float4> gTex : register(t0);
SamplerState samplergTex : register(s1);

struct PSInput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float4 position    : SV_Position;
};

float4 main(PSInput input) : SV_Target0
{
    float3 uvw = float3(input.uv, TexUpdateParams_gParams.x);
    float4 c = gTex.SampleLevel(samplergTex, uvw, max(0.0f, TexUpdateParams_gParams.y));
    return float4(c.rgb * TexUpdateParams_gTint.rgb, 1.0f);
}
)";

        const char *kTex2DArrayPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_TexUpdateParams
{
    vec4 gParams;
    vec4 gCameraPos;
    vec4 gTint;
} TexUpdateParams;

uniform sampler2DArray T3D_Combined_t0s1l4gTexsamplergTex;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec3 uvw = vec3(in_var_TEXCOORD0, TexUpdateParams.gParams.x);
    vec4 c = textureLod(T3D_Combined_t0s1l4gTexsamplergTex, uvw, max(0.0, TexUpdateParams.gParams.y));
    out_var_SV_Target = vec4(c.rgb * TexUpdateParams.gTint.rgb, 1.0);
}
)";

        const char *kTex2DArrayPSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct type_TexUpdateParams
{
    float4 gParams;
    float4 gCameraPos;
    float4 gTint;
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
    constant type_TexUpdateParams &TexUpdateParams [[buffer(0)]],
    texture2d_array<float> gTex [[texture(0)]],
    sampler samplergTex [[sampler(0)]])
{
    uint sliceIdx = static_cast<uint>(max(0.0f, round(TexUpdateParams.gParams.x)));
    float4 c = gTex.sample(samplergTex, in.uv, sliceIdx, level(max(0.0f, TexUpdateParams.gParams.y)));
    return float4(c.rgb * TexUpdateParams.gTint.rgb, 1.0f);
}
)";

        // =====================================================================
        // 4. Texture3D Slice Shader (展台 5)
        // gParams.x : sliceW in [0, 1]
        // =====================================================================

        const char *kTex3DPSHLSL = R"(
cbuffer type_TexUpdateParams : register(b0)
{
    float4 TexUpdateParams_gParams : packoffset(c0);
    float4 TexUpdateParams_gCameraPos : packoffset(c1);
    float4 TexUpdateParams_gTint : packoffset(c2);
};

Texture3D<float4> gTex : register(t0);
SamplerState samplergTex : register(s1);

struct PSInput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float4 position    : SV_Position;
};

float4 main(PSInput input) : SV_Target0
{
    float3 uvw = float3(input.uv, TexUpdateParams_gParams.x);
    float4 c = gTex.SampleLevel(samplergTex, uvw, 0.0f);
    float edge = step(0.02f, input.uv.x) * step(input.uv.x, 0.98f)
               * step(0.02f, input.uv.y) * step(input.uv.y, 0.98f);
    float3 col = lerp(TexUpdateParams_gTint.rgb, c.rgb, edge);
    return float4(col, 1.0f);
}
)";

        const char *kTex3DPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_TexUpdateParams
{
    vec4 gParams;
    vec4 gCameraPos;
    vec4 gTint;
} TexUpdateParams;

uniform sampler3D T3D_Combined_t0s1l4gTexsamplergTex;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec3 uvw = vec3(in_var_TEXCOORD0, TexUpdateParams.gParams.x);
    vec4 c = textureLod(T3D_Combined_t0s1l4gTexsamplergTex, uvw, 0.0);
    float edge = step(0.02, in_var_TEXCOORD0.x) * step(in_var_TEXCOORD0.x, 0.98)
               * step(0.02, in_var_TEXCOORD0.y) * step(in_var_TEXCOORD0.y, 0.98);
    vec3 col = mix(TexUpdateParams.gTint.rgb, c.rgb, edge);
    out_var_SV_Target = vec4(col, 1.0);
}
)";

        const char *kTex3DPSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct type_TexUpdateParams
{
    float4 gParams;
    float4 gCameraPos;
    float4 gTint;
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
    constant type_TexUpdateParams &TexUpdateParams [[buffer(0)]],
    texture3d<float> gTex [[texture(0)]],
    sampler samplergTex [[sampler(0)]])
{
    float3 uvw = float3(in.uv, TexUpdateParams.gParams.x);
    float4 c = gTex.sample(samplergTex, uvw, level(0.0f));
    float edge = step(0.02f, in.uv.x) * step(in.uv.x, 0.98f)
               * step(0.02f, in.uv.y) * step(in.uv.y, 0.98f);
    float3 col = mix(TexUpdateParams.gTint.rgb, c.rgb, edge);
    return float4(col, 1.0f);
}
)";

        // =====================================================================
        // 5. TextureCube Reflect Shader (展台 6)
        // gParams.x : mipLevel, gCameraPos.xyz : camera world position
        // =====================================================================

        const char *kTexCubePSHLSL = R"(
cbuffer type_TexUpdateParams : register(b0)
{
    float4 TexUpdateParams_gParams : packoffset(c0);
    float4 TexUpdateParams_gCameraPos : packoffset(c1);
    float4 TexUpdateParams_gTint : packoffset(c2);
};

TextureCube<float4> gTex : register(t0);
SamplerState samplergTex : register(s1);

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
    float3 I = normalize(input.worldPos - TexUpdateParams_gCameraPos.xyz);
    float3 R = reflect(I, N);
    float4 env = gTex.SampleLevel(samplergTex, R, max(0.0f, TexUpdateParams_gParams.x));
    float fresnel = pow(1.0f - saturate(dot(-I, N)), 3.0f);
    float3 col = env.rgb * TexUpdateParams_gTint.rgb + fresnel * 0.2f;
    return float4(col, 1.0f);
}
)";

        const char *kTexCubePSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_TexUpdateParams
{
    vec4 gParams;
    vec4 gCameraPos;
    vec4 gTint;
} TexUpdateParams;

uniform samplerCube T3D_Combined_t0s1l4gTexsamplergTex;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec3 N = normalize(in_var_TEXCOORD2);
    vec3 I = normalize(in_var_TEXCOORD1 - TexUpdateParams.gCameraPos.xyz);
    vec3 R = reflect(I, N);
    vec4 env = textureLod(T3D_Combined_t0s1l4gTexsamplergTex, R, max(0.0, TexUpdateParams.gParams.x));
    float fresnel = pow(1.0 - clamp(dot(-I, N), 0.0, 1.0), 3.0);
    vec3 col = env.rgb * TexUpdateParams.gTint.rgb + vec3(fresnel * 0.2);
    out_var_SV_Target = vec4(col, 1.0);
}
)";

        const char *kTexCubePSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct type_TexUpdateParams
{
    float4 gParams;
    float4 gCameraPos;
    float4 gTint;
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
    constant type_TexUpdateParams &TexUpdateParams [[buffer(0)]],
    texturecube<float> gTex [[texture(0)]],
    sampler samplergTex [[sampler(0)]])
{
    float3 N = normalize(in.worldNormal);
    float3 I = normalize(in.worldPos - TexUpdateParams.gCameraPos.xyz);
    float3 R = reflect(I, N);
    float4 env = gTex.sample(samplergTex, R, level(max(0.0f, TexUpdateParams.gParams.x)));
    float fresnel = pow(1.0f - saturate(dot(-I, N)), 3.0f);
    float3 col = env.rgb * TexUpdateParams.gTint.rgb + float3(fresnel * 0.2f);
    return float4(col, 1.0f);
}
)";

        const char *getShaderName(TextureUpdateShaderKind kind, bool doubleSided)
        {
            switch (kind)
            {
            case TextureUpdateShaderKind::kSolidLit:
                return doubleSided ? "TexUpdate-SolidLit-2S" : "TexUpdate-SolidLit";
            case TextureUpdateShaderKind::kTex2DSample:
                return doubleSided ? "TexUpdate-Tex2D-2S" : "TexUpdate-Tex2D";
            case TextureUpdateShaderKind::kTex2DArray:
                return doubleSided ? "TexUpdate-Tex2DArray-2S" : "TexUpdate-Tex2DArray";
            case TextureUpdateShaderKind::kTex3DSlice:
                return doubleSided ? "TexUpdate-Tex3DSlice-2S" : "TexUpdate-Tex3DSlice";
            case TextureUpdateShaderKind::kTexCubeReflect:
                return doubleSided ? "TexUpdate-TexCubeReflect-2S" : "TexUpdate-TexCubeReflect";
            default:
                return "TexUpdate-Unknown";
            }
        }

        const char *getPSCode(TextureUpdateShaderKind kind, bool isGL, bool isMetal)
        {
            switch (kind)
            {
            case TextureUpdateShaderKind::kSolidLit:
                return isMetal ? kSolidLitPSMSL : (isGL ? kSolidLitPSGL : kSolidLitPSHLSL);
            case TextureUpdateShaderKind::kTex2DSample:
                return isMetal ? kTex2DPSMSL : (isGL ? kTex2DPSGL : kTex2DPSHLSL);
            case TextureUpdateShaderKind::kTex2DArray:
                return isMetal ? kTex2DArrayPSMSL : (isGL ? kTex2DArrayPSGL : kTex2DArrayPSHLSL);
            case TextureUpdateShaderKind::kTex3DSlice:
                return isMetal ? kTex3DPSMSL : (isGL ? kTex3DPSGL : kTex3DPSHLSL);
            case TextureUpdateShaderKind::kTexCubeReflect:
                return isMetal ? kTexCubePSMSL : (isGL ? kTexCubePSGL : kTexCubePSHLSL);
            default:
                return nullptr;
            }
        }
    }

    //--------------------------------------------------------------------------

    ShaderPtr createTextureUpdateShader(TextureUpdateShaderKind kind, bool doubleSided)
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "TextureUpdateApp : no active renderer, skip shader creation !");
            return nullptr;
        }

        const String &rendererName = renderer->getName();
        const bool isD3D11 = (rendererName == RHIRenderer::DIRECT3D11);
        const bool isGL4 = (rendererName == RHIRenderer::OPENGL4);
        const bool isMetal = (rendererName == RHIRenderer::METAL);
        if (!isD3D11 && !isGL4 && !isMetal)
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "TextureUpdateApp : renderer [%s] has no embedded shader sources yet, degrading gracefully !",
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
            T3D_LOG_WARNING(LOG_TAG_APP, "TextureUpdateApp : failed to add VS for [%s] !", getShaderName(kind, doubleSided));
            return nullptr;
        }
        if (T3D_FAILED(pass->addShaderVariant(ps->getShaderKeyword(), ps)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "TextureUpdateApp : failed to add PS for [%s] !", getShaderName(kind, doubleSided));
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
