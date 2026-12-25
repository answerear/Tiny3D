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

#include "PointLightShadowShaders.h"


#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    namespace
    {
        // =====================================================================
        // Common Vertex Shader (HLSL / GLSL)
        // 使用引擎标准 Tiny3DPerDraw + Tiny3DPerFrame 常量缓冲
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
    float3 color    : COLOR;
};

struct VSOutput
{
    float3 worldPos    : TEXCOORD0;
    float3 worldNormal : TEXCOORD1;
    float3 color       : TEXCOORD2;
    float4 position    : SV_Position;
};

VSOutput main(VSInput input)
{
    VSOutput output;
    float4 worldPos = mul(Tiny3DPerDraw_tiny3d_ObjectToWorld, float4(input.position, 1.0f));
    output.position = mul(Tiny3DPerFrame_tiny3d_MatrixVP, worldPos);
    output.worldPos = worldPos.xyz;
    output.worldNormal = mul(Tiny3DPerDraw_tiny3d_ObjectToWorld, float4(input.normal, 0.0f)).xyz;
    output.color = input.color;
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
layout(location = 2) in vec3 in_var_COLOR;

layout(location = 0) out vec3 out_var_TEXCOORD0;
layout(location = 1) out vec3 out_var_TEXCOORD1;
layout(location = 2) out vec3 out_var_TEXCOORD2;

void main()
{
    vec4 worldPos = vec4(in_var_POSITION, 1.0) * Tiny3DPerDraw.tiny3d_ObjectToWorld;
    gl_Position = worldPos * Tiny3DPerFrame.tiny3d_MatrixVP;
    out_var_TEXCOORD0 = worldPos.xyz;
    out_var_TEXCOORD1 = (vec4(in_var_NORMAL, 0.0) * Tiny3DPerDraw.tiny3d_ObjectToWorld).xyz;
    out_var_TEXCOORD2 = in_var_COLOR;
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
    float3 color    [[attribute(2)]];
};

struct VSOut
{
    float4 position [[position]];
    float3 worldPos;
    float3 worldNormal;
    float3 color;
};

vertex VSOut main0(
    VSIn in [[stage_in]],
    constant Tiny3DPerDraw &perDraw [[buffer(0)]],
    constant Tiny3DPerFrame &perFrame [[buffer(1)]])
{
    VSOut out;
    float4 worldPos = float4(in.position, 1.0f) * perDraw.tiny3d_ObjectToWorld;
    out.position = worldPos * perFrame.tiny3d_MatrixVP;
    out.worldPos = worldPos.xyz;
    out.worldNormal = (float4(in.normal, 0.0f) * perDraw.tiny3d_ObjectToWorld).xyz;
    out.color = in.color;
    return out;
}
)";

        // =====================================================================
        // 1. Shadow Distance PS：输出归一化线性距离矩 (d, d^2)
        // =====================================================================

        const char *kShadowDistancePSHLSL = R"(
cbuffer type_PLShadowParams : register(b0)
{
    float4 PLShadowParams_gLightPosRange : packoffset(c0);
};

struct PSInput
{
    float3 worldPos    : TEXCOORD0;
    float3 worldNormal : TEXCOORD1;
    float3 color       : TEXCOORD2;
    float4 position    : SV_Position;
};

float4 main(PSInput input) : SV_Target0
{
    float d = length(input.worldPos - PLShadowParams_gLightPosRange.xyz) / PLShadowParams_gLightPosRange.w;
    return float4(d, d * d, 0.0f, 1.0f);
}
)";

        const char *kShadowDistancePSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_PLShadowParams
{
    vec4 gLightPosRange;
} PLShadowParams;

layout(location = 0) in vec3 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    float d = length(in_var_TEXCOORD0 - PLShadowParams.gLightPosRange.xyz) / PLShadowParams.gLightPosRange.w;
    out_var_SV_Target = vec4(d, d * d, 0.0, 1.0);
}
)";

        const char *kShadowDistancePSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct type_PLShadowParams
{
    float4 gLightPosRange;
};

struct PSIn
{
    float4 position [[position]];
    float3 worldPos;
    float3 worldNormal;
    float3 color;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant type_PLShadowParams &PLShadowParams [[buffer(0)]])
{
    float d = length(in.worldPos - PLShadowParams.gLightPosRange.xyz) / PLShadowParams.gLightPosRange.w;
    return float4(d, d * d, 0.0f, 1.0f);
}
)";

        // =====================================================================
        // 2. Lit Room PS：主场景点光源 VSM 软阴影（采样 gDistanceCube 的 mip）
        // =====================================================================

        const char *kLitRoomPSHLSL = R"(
cbuffer type_PLSceneParams : register(b0)
{
    float4 PLSceneParams_gLightPosRange : packoffset(c0); // xyz = light pos, w = range
    float4 PLSceneParams_gLightColor    : packoffset(c1); // rgb = light color
    float4 PLSceneParams_gShadowParams  : packoffset(c2); // x = mip, y = minVariance, z = bleedReduction, w = enable
};

TextureCube<float4> gDistanceCube : register(t0);
SamplerState samplergDistanceCube : register(s0);

struct PSInput
{
    float3 worldPos    : TEXCOORD0;
    float3 worldNormal : TEXCOORD1;
    float3 color       : TEXCOORD2;
    float4 position    : SV_Position;
};

float4 main(PSInput input) : SV_Target0
{
    float3 n = normalize(input.worldNormal);
    float3 toLight = PLSceneParams_gLightPosRange.xyz - input.worldPos;
    float dist = max(length(toLight), 1e-4f);
    float3 l = toLight / dist;
    float ndl = saturate(dot(n, l));
    float atten = saturate(1.0f - dist / PLSceneParams_gLightPosRange.w);
    atten *= atten;

    float lit = 1.0f;
    if (PLSceneParams_gShadowParams.w > 0.5f)
    {
        float2 m = gDistanceCube.SampleLevel(samplergDistanceCube, -l, PLSceneParams_gShadowParams.x).xy;
        float d = dist / PLSceneParams_gLightPosRange.w;
        if (d > m.x)
        {
            float variance = max(m.y - m.x * m.x, PLSceneParams_gShadowParams.y);
            float diff = d - m.x;
            float p = variance / (variance + diff * diff);
            lit = saturate((p - PLSceneParams_gShadowParams.z) / (1.0f - PLSceneParams_gShadowParams.z));
        }
    }

    float3 color = input.color * (0.06f + PLSceneParams_gLightColor.rgb * ndl * atten * lit);
    return float4(color, 1.0f);
}
)";

        const char *kLitRoomPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_PLSceneParams
{
    vec4 gLightPosRange;
    vec4 gLightColor;
    vec4 gShadowParams;
} PLSceneParams;

uniform samplerCube T3D_Combined_t0s0l13gDistanceCubesamplergDistanceCube;

layout(location = 0) in vec3 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec3 n = normalize(in_var_TEXCOORD1);
    vec3 toLight = PLSceneParams.gLightPosRange.xyz - in_var_TEXCOORD0;
    float dist = max(length(toLight), 1e-4);
    vec3 l = toLight / dist;
    float ndl = clamp(dot(n, l), 0.0, 1.0);
    float atten = clamp(1.0 - dist / PLSceneParams.gLightPosRange.w, 0.0, 1.0);
    atten *= atten;

    float lit = 1.0;
    if (PLSceneParams.gShadowParams.w > 0.5)
    {
        vec2 m = textureLod(T3D_Combined_t0s0l13gDistanceCubesamplergDistanceCube, -l, PLSceneParams.gShadowParams.x).xy;
        float d = dist / PLSceneParams.gLightPosRange.w;
        if (d > m.x)
        {
            float variance = max(m.y - m.x * m.x, PLSceneParams.gShadowParams.y);
            float diff = d - m.x;
            float p = variance / (variance + diff * diff);
            lit = clamp((p - PLSceneParams.gShadowParams.z) / (1.0 - PLSceneParams.gShadowParams.z), 0.0, 1.0);
        }
    }

    vec3 color = in_var_TEXCOORD2 * (0.06 + PLSceneParams.gLightColor.rgb * ndl * atten * lit);
    out_var_SV_Target = vec4(color, 1.0);
}
)";

        const char *kLitRoomPSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct type_PLSceneParams
{
    float4 gLightPosRange;
    float4 gLightColor;
    float4 gShadowParams;
};

struct PSIn
{
    float4 position [[position]];
    float3 worldPos;
    float3 worldNormal;
    float3 color;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant type_PLSceneParams &PLSceneParams [[buffer(0)]],
    texturecube<float> gDistanceCube [[texture(0)]],
    sampler samplergDistanceCube [[sampler(0)]])
{
    float3 n = normalize(in.worldNormal);
    float3 toLight = PLSceneParams.gLightPosRange.xyz - in.worldPos;
    float dist = max(length(toLight), 1e-4f);
    float3 l = toLight / dist;
    float ndl = saturate(dot(n, l));
    float atten = saturate(1.0f - dist / PLSceneParams.gLightPosRange.w);
    atten *= atten;

    float lit = 1.0f;
    if (PLSceneParams.gShadowParams.w > 0.5f)
    {
        float2 m = gDistanceCube.sample(samplergDistanceCube, -l, level(PLSceneParams.gShadowParams.x)).xy;
        float d = dist / PLSceneParams.gLightPosRange.w;
        if (d > m.x)
        {
            float variance = max(m.y - m.x * m.x, PLSceneParams.gShadowParams.y);
            float diff = d - m.x;
            float p = variance / (variance + diff * diff);
            lit = saturate((p - PLSceneParams.gShadowParams.z) / (1.0f - PLSceneParams.gShadowParams.z));
        }
    }

    float3 color = in.color * (0.06f + PLSceneParams.gLightColor.rgb * ndl * atten * lit);
    return float4(color, 1.0f);
}
)";

        // =====================================================================
        // 3. Light Marker PS：光源标记小球自发光着色
        // =====================================================================

        const char *kLightMarkerPSHLSL = R"(
struct PSInput
{
    float3 worldPos    : TEXCOORD0;
    float3 worldNormal : TEXCOORD1;
    float3 color       : TEXCOORD2;
    float4 position    : SV_Position;
};

float4 main(PSInput input) : SV_Target0
{
    return float4(input.color, 1.0f);
}
)";

        const char *kLightMarkerPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(location = 0) in vec3 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    out_var_SV_Target = vec4(in_var_TEXCOORD2, 1.0);
}
)";

        const char *kLightMarkerPSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct PSIn
{
    float4 position [[position]];
    float3 worldPos;
    float3 worldNormal;
    float3 color;
};

fragment float4 main0(PSIn in [[stage_in]])
{
    return float4(in.color, 1.0f);
}
)";

        // =====================================================================
        // 4. Fallback Room PS：不含 VSM 阴影采样的基础点光源漫反射着色
        // =====================================================================

        const char *kFallbackPSHLSL = R"(
cbuffer type_PLSceneParams : register(b0)
{
    float4 PLSceneParams_gLightPosRange : packoffset(c0);
    float4 PLSceneParams_gLightColor    : packoffset(c1);
    float4 PLSceneParams_gShadowParams  : packoffset(c2);
};

struct PSInput
{
    float3 worldPos    : TEXCOORD0;
    float3 worldNormal : TEXCOORD1;
    float3 color       : TEXCOORD2;
    float4 position    : SV_Position;
};

float4 main(PSInput input) : SV_Target0
{
    float3 n = normalize(input.worldNormal);
    float3 toLight = PLSceneParams_gLightPosRange.xyz - input.worldPos;
    float dist = max(length(toLight), 1e-4f);
    float3 l = toLight / dist;
    float ndl = saturate(dot(n, l));
    float atten = saturate(1.0f - dist / PLSceneParams_gLightPosRange.w);
    atten *= atten;

    float3 color = input.color * (0.06f + PLSceneParams_gLightColor.rgb * ndl * atten);
    return float4(color, 1.0f);
}
)";

        const char *kFallbackPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_PLSceneParams
{
    vec4 gLightPosRange;
    vec4 gLightColor;
    vec4 gShadowParams;
} PLSceneParams;

layout(location = 0) in vec3 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec3 n = normalize(in_var_TEXCOORD1);
    vec3 toLight = PLSceneParams.gLightPosRange.xyz - in_var_TEXCOORD0;
    float dist = max(length(toLight), 1e-4);
    vec3 l = toLight / dist;
    float ndl = clamp(dot(n, l), 0.0, 1.0);
    float atten = clamp(1.0 - dist / PLSceneParams.gLightPosRange.w, 0.0, 1.0);
    atten *= atten;

    vec3 color = in_var_TEXCOORD2 * (0.06 + PLSceneParams.gLightColor.rgb * ndl * atten);
    out_var_SV_Target = vec4(color, 1.0);
}
)";

        const char *kFallbackPSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct type_PLSceneParams
{
    float4 gLightPosRange;
    float4 gLightColor;
    float4 gShadowParams;
};

struct PSIn
{
    float4 position [[position]];
    float3 worldPos;
    float3 worldNormal;
    float3 color;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant type_PLSceneParams &PLSceneParams [[buffer(0)]])
{
    float3 n = normalize(in.worldNormal);
    float3 toLight = PLSceneParams.gLightPosRange.xyz - in.worldPos;
    float dist = max(length(toLight), 1e-4f);
    float3 l = toLight / dist;
    float ndl = saturate(dot(n, l));
    float atten = saturate(1.0f - dist / PLSceneParams.gLightPosRange.w);
    atten *= atten;

    float3 color = in.color * (0.06f + PLSceneParams.gLightColor.rgb * ndl * atten);
    return float4(color, 1.0f);
}
)";

        const char *getShaderName(PointLightShadowShaderKind kind)
        {
            switch (kind)
            {
            case PointLightShadowShaderKind::kShadowDistance:
                return "PointLightShadow-Distance";
            case PointLightShadowShaderKind::kLitRoom:
                return "PointLightShadow-LitRoom";
            case PointLightShadowShaderKind::kLightMarker:
                return "PointLightShadow-LightMarker";
            case PointLightShadowShaderKind::kFallback:
                return "PointLightShadow-Fallback";
            default:
                return "PointLightShadow-Unknown";
            }
        }

        const char *getPSCode(PointLightShadowShaderKind kind, bool isGL, bool isMetal)
        {
            switch (kind)
            {
            case PointLightShadowShaderKind::kShadowDistance:
                return isMetal ? kShadowDistancePSMSL : (isGL ? kShadowDistancePSGL : kShadowDistancePSHLSL);
            case PointLightShadowShaderKind::kLitRoom:
                return isMetal ? kLitRoomPSMSL : (isGL ? kLitRoomPSGL : kLitRoomPSHLSL);
            case PointLightShadowShaderKind::kLightMarker:
                return isMetal ? kLightMarkerPSMSL : (isGL ? kLightMarkerPSGL : kLightMarkerPSHLSL);
            case PointLightShadowShaderKind::kFallback:
                return isMetal ? kFallbackPSMSL : (isGL ? kFallbackPSGL : kFallbackPSHLSL);
            default:
                return nullptr;
            }
        }
    }

    //--------------------------------------------------------------------------

    ShaderPtr createPointLightShadowShader(PointLightShadowShaderKind kind)
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "PointLightShadowApp : no active renderer, skip shader creation !");
            return nullptr;
        }

        const String &rendererName = renderer->getName();
        const bool isD3D11 = (rendererName == RHIRenderer::DIRECT3D11);
        const bool isGL4 = (rendererName == RHIRenderer::OPENGL4);
        const bool isMetal = (rendererName == RHIRenderer::METAL);
        if (!isD3D11 && !isGL4 && !isMetal)
        {
            static bool sWarnedUnsupported = false;
            if (!sWarnedUnsupported)
            {
                sWarnedUnsupported = true;
                T3D_LOG_WARNING(LOG_TAG_APP,
                    "PointLightShadowApp : renderer [%s] has no embedded shader sources yet, degrading gracefully !",
                    rendererName.c_str());
            }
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

        // 房间外壳向内看且 Cubemap 阴影面与主相机共同渲染，关闭背面剔除保持双面一致
        RenderStatePtr renderState = RenderState::create();
        renderState->setBlendDesc(BlendDesc());
        renderState->setDepthStencilDesc(DepthStencilDesc());

        RasterizerDesc rasterDesc;
        rasterDesc.CullMode = CullingMode::kNone;
        renderState->setRasterizerDesc(rasterDesc);

        const char *shaderName = getShaderName(kind);
        PassPtr pass = Pass::create("ForwardBase");
        pass->addTag(ShaderLab::kBuiltinTagLightMode, ShaderLab::kBuiltinLightModeForwardBaseStr);
        if (T3D_FAILED(pass->addShaderVariant(vs->getShaderKeyword(), vs)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "PointLightShadowApp : failed to add VS for [%s] !", shaderName);
            return nullptr;
        }
        if (T3D_FAILED(pass->addShaderVariant(ps->getShaderKeyword(), ps)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "PointLightShadowApp : failed to add PS for [%s] !", shaderName);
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
