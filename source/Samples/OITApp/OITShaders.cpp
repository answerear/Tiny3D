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
#include "Render/T3DBlendState.h"
#include "Render/T3DDepthStencilState.h"
#include "Render/T3DRasterizerState.h"
#include "Render/T3DRenderConstant.h"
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
        // D3D11 HLSL 着色器（使用引擎标准 Tiny3DPerDraw / Tiny3DPerFrame / 光源 / 相机 / OITParams 常量）
        // =====================================================================

        const char *kCommonVSHLSL = R"(
cbuffer Tiny3DPerDraw : register(b0)
{
    row_major float4x4 tiny3d_ObjectToWorld;
    row_major float4x4 tiny3d_WorldToObject;
};
cbuffer Tiny3DPerFrame : register(b1)
{
    row_major float4x4 tiny3d_MatrixV;
    row_major float4x4 tiny3d_MatrixP;
    row_major float4x4 tiny3d_MatrixVP;
    row_major float4x4 tiny3d_MatrixLightSpaceVP;
};
struct VSIn
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float4 color    : COLOR;
};
struct VSOut
{
    float4 position : SV_POSITION;
    float3 world    : TEXCOORD0;
    float3 normal   : TEXCOORD1;
    float4 color    : TEXCOORD2;
};
VSOut main(VSIn input)
{
    VSOut o;
    float4 worldPos = mul(tiny3d_ObjectToWorld, float4(input.position, 1.0f));
    o.position = mul(tiny3d_MatrixVP, worldPos);
    o.world = worldPos.xyz;
    o.normal = mul((float3x3)tiny3d_ObjectToWorld, input.normal);
    o.color = input.color;
    return o;
}
)";

        const char *kCommonPSHeaderHLSL = R"(
cbuffer Tiny3DCameraParams : register(b0)
{
    float4 tiny3d_CameraWorldPos;
};
cbuffer Tiny3DLighting : register(b1)
{
    float4 tiny3d_AmbientLight;
    float4 tiny3d_PointLightColor[4];
    float4 tiny3d_PointLightPos[4];
    float4 tiny3d_PointLightAttenuation[4];
};
struct VSOut
{
    float4 position : SV_POSITION;
    float3 world    : TEXCOORD0;
    float3 normal   : TEXCOORD1;
    float4 color    : TEXCOORD2;
};
void shade(float3 world, float3 n, out float3 diffuse, out float3 specular)
{
    float3 v = normalize(tiny3d_CameraWorldPos.xyz - world);
    diffuse = tiny3d_AmbientLight.rgb;
    specular = float3(0.0f, 0.0f, 0.0f);
    for (int i = 0; i < 4; ++i)
    {
        float3 l = tiny3d_PointLightPos[i].xyz - world;
        float dist = max(length(l), 0.001f);
        l /= dist;
        float4 att = tiny3d_PointLightAttenuation[i];
        float atten = 1.0f / max(att.x + att.y * dist + att.z * dist * dist, 0.001f);
        float ndl = saturate(dot(n, l));
        float3 lcol = tiny3d_PointLightColor[i].rgb * tiny3d_PointLightColor[i].a;
        diffuse += lcol * ndl * atten;
        float ndh = saturate(dot(n, normalize(l + v)));
        specular += tiny3d_PointLightColor[i].rgb * tiny3d_PointLightPos[i].w * pow(ndh, 48.0f) * ndl * atten;
    }
}
float3 facing(VSOut input)
{
    float3 n = normalize(input.normal);
    return dot(n, tiny3d_CameraWorldPos.xyz - input.world) < 0.0f ? -n : n;
}
float3 transmittance(VSOut input)
{
    float ripple = 0.95f + 0.05f * sin(input.world.x * 41.0f + 1.5f * sin(input.world.y * 7.0f));
    return saturate(input.color.rgb * ripple);
}
float3 reflection(VSOut input, float3 n)
{
    float f = 1.0f - abs(dot(n, normalize(tiny3d_CameraWorldPos.xyz - input.world)));
    return float3(0.5f, 0.4f, 0.32f) * (f * f * f);
}
float4 computeGlassColor(VSOut input)
{
    float3 n = facing(input);
    float3 v = normalize(tiny3d_CameraWorldPos.xyz - input.world);
    float3 diffuse, specular;
    shade(input.world, n, diffuse, specular);
    float f = 1.0f - abs(dot(n, v));
    float fresnel = f * f * f;
    float3 rgb = input.color.rgb * diffuse + specular * 0.9f + float3(0.5f, 0.4f, 0.32f) * fresnel;
    return float4(rgb, saturate(input.color.a + 0.5f * fresnel));
}
)";

        const char *kOpaquePSBodyHLSL = R"(
float4 main(VSOut input) : SV_TARGET
{
    if (dot(input.normal, input.normal) < 0.01f)
        return float4(input.color.rgb, 1.0f);
    float3 diffuse, specular;
    shade(input.world, normalize(input.normal), diffuse, specular);
    return float4(input.color.rgb * diffuse + specular * 0.35f, 1.0f);
}
)";

        const char *kWindowDualPSBodyHLSL = R"(
struct PSOut
{
    float4 scatter  : SV_Target0;
    float4 transmit : SV_Target1;
};
PSOut main(VSOut input)
{
    float3 diffuse, specular;
    shade(input.world, facing(input), diffuse, specular);
    float3 t = transmittance(input);
    PSOut o;
    o.scatter = float4(t * diffuse * 0.18f + specular * 0.9f, 1.0f);
    o.transmit = float4(t, 1.0f);
    return o;
}
)";

        const char *kWindowFallbackPSBodyHLSL = R"(
float4 main(VSOut input) : SV_TARGET
{
    return float4(transmittance(input), 1.0f);
}
)";

        const char *kCaseGlassPSBodyHLSL = R"(
float4 main(VSOut input) : SV_TARGET
{
    float3 n = facing(input);
    float3 diffuse, specular;
    shade(input.world, n, diffuse, specular);
    return float4(input.color.rgb * diffuse + specular * 0.9f + reflection(input, n), 1.0f);
}
)";

        const char *kGlassForwardPSBodyHLSL = R"(
float4 main(VSOut input) : SV_TARGET
{
    return computeGlassColor(input);
}
)";

        const char *kGlassOITBuildPSBodyHLSL = R"(
cbuffer Tiny3DOITParams : register(b2)
{
    float4 tiny3d_OITParams; // x = capacity, y = width, z = height
};
struct OITNode
{
    uint color;
    float depth;
    uint next;
    uint pad;
};
RWTexture2D<uint> gHeads : register(u1);
RWStructuredBuffer<OITNode> gNodes : register(u2);
uint packColor(float4 c)
{
    uint4 u = uint4(saturate(c) * 255.0f + 0.5f);
    return u.r | (u.g << 8) | (u.b << 16) | (u.a << 24);
}
[earlydepthstencil]
float4 main(VSOut input) : SV_TARGET
{
    float4 c = computeGlassColor(input);
    uint index = gNodes.IncrementCounter();
    if (index < (uint)tiny3d_OITParams.x)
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

        // =====================================================================
        // OpenGL 4.3 GLSL 着色器（矩阵行主序上传，采用 vec4 * mat4）
        // =====================================================================

        const char *kCommonVSGL = R"(#version 430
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
    mat4 tiny3d_MatrixLightSpaceVP;
} Tiny3DPerFrame;
layout(location = 0) in vec3 in_var_POSITION;
layout(location = 1) in vec3 in_var_NORMAL;
layout(location = 2) in vec4 in_var_COLOR;
layout(location = 0) out vec3 out_var_TEXCOORD0;
layout(location = 1) out vec3 out_var_TEXCOORD1;
layout(location = 2) out vec4 out_var_TEXCOORD2;
void main()
{
    vec4 worldPos = vec4(in_var_POSITION, 1.0) * Tiny3DPerDraw.tiny3d_ObjectToWorld;
    gl_Position = worldPos * Tiny3DPerFrame.tiny3d_MatrixVP;
    out_var_TEXCOORD0 = worldPos.xyz;
    out_var_TEXCOORD1 = in_var_NORMAL * mat3(Tiny3DPerDraw.tiny3d_ObjectToWorld);
    out_var_TEXCOORD2 = in_var_COLOR;
}
)";

        const char *kCommonPSHeaderGL = R"(#version 430
layout(std140) uniform type_Tiny3DCameraParams
{
    vec4 tiny3d_CameraWorldPos;
} Tiny3DCameraParams;
layout(std140) uniform type_Tiny3DLighting
{
    vec4 tiny3d_AmbientLight;
    vec4 tiny3d_PointLightColor[4];
    vec4 tiny3d_PointLightPos[4];
    vec4 tiny3d_PointLightAttenuation[4];
} Tiny3DLighting;
layout(location = 0) in vec3 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec4 in_var_TEXCOORD2;
void shade(vec3 world, vec3 n, out vec3 diffuse, out vec3 specular)
{
    vec3 v = normalize(Tiny3DCameraParams.tiny3d_CameraWorldPos.xyz - world);
    diffuse = Tiny3DLighting.tiny3d_AmbientLight.rgb;
    specular = vec3(0.0);
    for (int i = 0; i < 4; ++i)
    {
        vec3 l = Tiny3DLighting.tiny3d_PointLightPos[i].xyz - world;
        float dist = max(length(l), 0.001);
        l /= dist;
        vec4 att = Tiny3DLighting.tiny3d_PointLightAttenuation[i];
        float atten = 1.0 / max(att.x + att.y * dist + att.z * dist * dist, 0.001);
        float ndl = clamp(dot(n, l), 0.0, 1.0);
        vec3 lcol = Tiny3DLighting.tiny3d_PointLightColor[i].rgb * Tiny3DLighting.tiny3d_PointLightColor[i].a;
        diffuse += lcol * ndl * atten;
        float ndh = clamp(dot(n, normalize(l + v)), 0.0, 1.0);
        specular += Tiny3DLighting.tiny3d_PointLightColor[i].rgb * Tiny3DLighting.tiny3d_PointLightPos[i].w * pow(ndh, 48.0) * ndl * atten;
    }
}
vec3 facing()
{
    vec3 n = normalize(in_var_TEXCOORD1);
    return dot(n, Tiny3DCameraParams.tiny3d_CameraWorldPos.xyz - in_var_TEXCOORD0) < 0.0 ? -n : n;
}
vec3 transmittance()
{
    float ripple = 0.95 + 0.05 * sin(in_var_TEXCOORD0.x * 41.0 + 1.5 * sin(in_var_TEXCOORD0.y * 7.0));
    return clamp(in_var_TEXCOORD2.rgb * ripple, 0.0, 1.0);
}
vec3 reflection(vec3 n)
{
    float f = 1.0 - abs(dot(n, normalize(Tiny3DCameraParams.tiny3d_CameraWorldPos.xyz - in_var_TEXCOORD0)));
    return vec3(0.5, 0.4, 0.32) * (f * f * f);
}
vec4 computeGlassColor()
{
    vec3 n = facing();
    vec3 v = normalize(Tiny3DCameraParams.tiny3d_CameraWorldPos.xyz - in_var_TEXCOORD0);
    vec3 diffuse, specular;
    shade(in_var_TEXCOORD0, n, diffuse, specular);
    float f = 1.0 - abs(dot(n, v));
    float fresnel = f * f * f;
    vec3 rgb = in_var_TEXCOORD2.rgb * diffuse + specular * 0.9 + vec3(0.5, 0.4, 0.32) * fresnel;
    return vec4(rgb, clamp(in_var_TEXCOORD2.a + 0.5 * fresnel, 0.0, 1.0));
}
)";

        const char *kOpaquePSBodyGL = R"(
layout(location = 0) out vec4 out_var_SV_Target;
void main()
{
    if (dot(in_var_TEXCOORD1, in_var_TEXCOORD1) < 0.01)
    {
        out_var_SV_Target = vec4(in_var_TEXCOORD2.rgb, 1.0);
        return;
    }
    vec3 diffuse, specular;
    shade(in_var_TEXCOORD0, normalize(in_var_TEXCOORD1), diffuse, specular);
    out_var_SV_Target = vec4(in_var_TEXCOORD2.rgb * diffuse + specular * 0.35, 1.0);
}
)";

        const char *kWindowDualPSBodyGL = R"(
layout(location = 0, index = 0) out vec4 fragScatter;
layout(location = 0, index = 1) out vec4 fragTransmit;
void main()
{
    vec3 diffuse, specular;
    shade(in_var_TEXCOORD0, facing(), diffuse, specular);
    vec3 t = transmittance();
    fragScatter = vec4(t * diffuse * 0.18 + specular * 0.9, 1.0);
    fragTransmit = vec4(t, 1.0);
}
)";

        const char *kWindowFallbackPSBodyGL = R"(
layout(location = 0) out vec4 out_var_SV_Target;
void main()
{
    out_var_SV_Target = vec4(transmittance(), 1.0);
}
)";

        const char *kCaseGlassPSBodyGL = R"(
layout(location = 0) out vec4 out_var_SV_Target;
void main()
{
    vec3 n = facing();
    vec3 diffuse, specular;
    shade(in_var_TEXCOORD0, n, diffuse, specular);
    out_var_SV_Target = vec4(in_var_TEXCOORD2.rgb * diffuse + specular * 0.9 + reflection(n), 1.0);
}
)";

        const char *kGlassForwardPSBodyGL = R"(
layout(location = 0) out vec4 out_var_SV_Target;
void main()
{
    out_var_SV_Target = computeGlassColor();
}
)";

        const char *kGlassOITBuildPSBodyGL = R"(
layout(early_fragment_tests) in;
layout(std140) uniform type_Tiny3DOITParams
{
    vec4 tiny3d_OITParams;
} Tiny3DOITParams;
struct OITNode
{
    uint color;
    float depth;
    uint next;
    uint pad;
};
layout(r32ui, binding = 1) uniform coherent uimage2D gHeads;
layout(std430, binding = 2) buffer OITNodes
{
    OITNode gNodes[];
};
layout(binding = 2, offset = 0) uniform atomic_uint gNodeCount;
layout(location = 0) out vec4 out_var_SV_Target;
void main()
{
    vec4 c = computeGlassColor();
    uint index = atomicCounterIncrement(gNodeCount);
    if (index < uint(Tiny3DOITParams.tiny3d_OITParams.x))
    {
        uint prev = imageAtomicExchange(gHeads, ivec2(gl_FragCoord.xy), index);
        gNodes[index].color = packUnorm4x8(c);
        gNodes[index].depth = gl_FragCoord.z;
        gNodes[index].next = prev;
        gNodes[index].pad = 0u;
    }
    out_var_SV_Target = vec4(0.0);
}
)";

        PassPtr buildPass(const String &passName, const String &lightMode,
            const String &vsCode, const String &psCode, SHADER_LANGUAGE lang,
            const BlendDesc &blendDesc, const DepthStencilDesc &depthDesc, const RasterizerDesc &rasterDesc)
        {
            ShaderKeyword vsKw;
            vsKw.addKeyword("");
            vsKw.generate();
            ShaderVariantPtr vs = ShaderVariant::create(std::move(vsKw), vsCode.c_str(), vsCode.size());
            if (vs == nullptr)
            {
                return nullptr;
            }
            vs->setShaderStage(SHADER_STAGE::kVertex);
            vs->setLanguage(lang);

            ShaderKeyword psKw;
            psKw.addKeyword("");
            psKw.generate();
            ShaderVariantPtr ps = ShaderVariant::create(std::move(psKw), psCode.c_str(), psCode.size());
            if (ps == nullptr)
            {
                return nullptr;
            }
            ps->setShaderStage(SHADER_STAGE::kPixel);
            ps->setLanguage(lang);

            PassPtr pass = Pass::create(passName);
            if (pass == nullptr
                || T3D_FAILED(pass->addShaderVariant(vs->getShaderKeyword(), vs))
                || T3D_FAILED(pass->addShaderVariant(ps->getShaderKeyword(), ps)))
            {
                return nullptr;
            }
            pass->addTag(ShaderLab::kBuiltinTagLightMode, lightMode);

            RenderStatePtr rs = RenderState::create();
            rs->setBlendDesc(blendDesc);
            rs->setDepthStencilDesc(depthDesc);
            rs->setRasterizerDesc(rasterDesc);
            pass->setRenderState(rs);
            return pass;
        }

        bool resolveRendererLanguage(bool &outIsD3D11, SHADER_LANGUAGE &outLang)
        {
            RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
            if (renderer == nullptr)
            {
                return false;
            }
            const String &name = renderer->getName();
            if (name == RHIRenderer::DIRECT3D11)
            {
                outIsD3D11 = true;
                outLang = renderer->getShadingLanguage();
                return true;
            }
            if (name == RHIRenderer::OPENGL4)
            {
                outIsD3D11 = false;
                outLang = renderer->getShadingLanguage();
                return true;
            }
            T3D_LOG_ERROR(LOG_TAG_APP, "OITApp : unsupported renderer %s (requires Direct3D11 or OpenGL4).", name.c_str());
            return false;
        }
    }

    //--------------------------------------------------------------------------

    ShaderPtr createOITBarOpaqueShader()
    {
        bool isD3D11 = false;
        SHADER_LANGUAGE lang = SHADER_LANGUAGE::kHLSL;
        if (!resolveRendererLanguage(isD3D11, lang))
        {
            return nullptr;
        }

        const String vsCode = isD3D11 ? kCommonVSHLSL : kCommonVSGL;
        const String psCode = isD3D11
            ? (String(kCommonPSHeaderHLSL) + kOpaquePSBodyHLSL)
            : (String(kCommonPSHeaderGL) + kOpaquePSBodyGL);

        BlendDesc blend;
        DepthStencilDesc depth;
        RasterizerDesc raster;
        raster.CullMode = CullingMode::kNone;

        PassPtr pass = buildPass("ForwardBase", ShaderLab::kBuiltinLightModeForwardBaseStr,
            vsCode, psCode, lang, blend, depth, raster);
        TechniquePtr tech = Technique::create("OpaqueTechnique");
        if (pass == nullptr || tech == nullptr || !tech->addPass(pass))
        {
            return nullptr;
        }
        tech->addTag(ShaderLab::kBuiltinTagQueue, ShaderLab::kBuiltinQueueGeometryStr);

        ShaderPtr shader = T3D_SHADER_MGR.createShader("OITBarOpaqueShader");
        if (shader == nullptr || !shader->addTechnique(tech))
        {
            return nullptr;
        }
        return shader;
    }

    //--------------------------------------------------------------------------

    ShaderPtr createOITStainedWindowShader(bool dualSource)
    {
        bool isD3D11 = false;
        SHADER_LANGUAGE lang = SHADER_LANGUAGE::kHLSL;
        if (!resolveRendererLanguage(isD3D11, lang))
        {
            return nullptr;
        }

        const String vsCode = isD3D11 ? kCommonVSHLSL : kCommonVSGL;
        const char *psBody = nullptr;
        if (isD3D11)
        {
            psBody = dualSource ? kWindowDualPSBodyHLSL : kWindowFallbackPSBodyHLSL;
        }
        else
        {
            psBody = dualSource ? kWindowDualPSBodyGL : kWindowFallbackPSBodyGL;
        }
        const String psCode = (isD3D11 ? String(kCommonPSHeaderHLSL) : String(kCommonPSHeaderGL)) + psBody;

        BlendDesc blend;
        BlendDesc::RTBlendDesc &rt = blend.RenderTargetStates[0];
        rt.BlendEnable = true;
        if (dualSource)
        {
            rt.SrcBlend = BlendFactor::kOne;
            rt.DestBlend = BlendFactor::kSrc1Color;
        }
        else
        {
            rt.SrcBlend = BlendFactor::kZero;
            rt.DestBlend = BlendFactor::kSrcColor;
        }
        rt.SrcBlendAlpha = BlendFactor::kZero;
        rt.DstBlendAlpha = BlendFactor::kOne;

        DepthStencilDesc depth;
        depth.DepthWriteEnable = false;
        RasterizerDesc raster;
        raster.CullMode = CullingMode::kNone;

        PassPtr pass = buildPass("ForwardBase", ShaderLab::kBuiltinLightModeForwardBaseStr,
            vsCode, psCode, lang, blend, depth, raster);
        TechniquePtr tech = Technique::create("StainedWindowTechnique");
        if (pass == nullptr || tech == nullptr || !tech->addPass(pass))
        {
            return nullptr;
        }
        tech->addTag(ShaderLab::kBuiltinTagQueue, ShaderLab::kBuiltinQueueTransparentStr);

        ShaderPtr shader = T3D_SHADER_MGR.createShader(dualSource ? "OITStainedWindowDualShader" : "OITStainedWindowFallbackShader");
        if (shader == nullptr || !shader->addTechnique(tech))
        {
            return nullptr;
        }
        return shader;
    }

    //--------------------------------------------------------------------------

    ShaderPtr createOITCaseGlassShader()
    {
        bool isD3D11 = false;
        SHADER_LANGUAGE lang = SHADER_LANGUAGE::kHLSL;
        if (!resolveRendererLanguage(isD3D11, lang))
        {
            return nullptr;
        }

        const String vsCode = isD3D11 ? kCommonVSHLSL : kCommonVSGL;
        const String psCode = isD3D11
            ? (String(kCommonPSHeaderHLSL) + kCaseGlassPSBodyHLSL)
            : (String(kCommonPSHeaderGL) + kCaseGlassPSBodyGL);

        BlendDesc blend;
        BlendDesc::RTBlendDesc &rt = blend.RenderTargetStates[0];
        rt.BlendEnable = true;
        rt.SrcBlend = BlendFactor::kBlendConstant;
        rt.DestBlend = BlendFactor::kOneMinusBlendConstant;
        rt.SrcBlendAlpha = BlendFactor::kZero;
        rt.DstBlendAlpha = BlendFactor::kOne;

        DepthStencilDesc depth;
        depth.DepthWriteEnable = false;
        RasterizerDesc raster;
        raster.CullMode = CullingMode::kNone;

        PassPtr pass = buildPass("ForwardBase", ShaderLab::kBuiltinLightModeForwardBaseStr,
            vsCode, psCode, lang, blend, depth, raster);
        TechniquePtr tech = Technique::create("CaseGlassTechnique");
        if (pass == nullptr || tech == nullptr || !tech->addPass(pass))
        {
            return nullptr;
        }
        tech->addTag(ShaderLab::kBuiltinTagQueue, ShaderLab::kBuiltinQueueTransparentStr);

        ShaderPtr shader = T3D_SHADER_MGR.createShader("OITCaseGlassShader");
        if (shader == nullptr || !shader->addTechnique(tech))
        {
            return nullptr;
        }
        return shader;
    }

    //--------------------------------------------------------------------------

    ShaderPtr createOITGlassPPLLShader()
    {
        bool isD3D11 = false;
        SHADER_LANGUAGE lang = SHADER_LANGUAGE::kHLSL;
        if (!resolveRendererLanguage(isD3D11, lang))
        {
            return nullptr;
        }

        const String vsCode = isD3D11 ? kCommonVSHLSL : kCommonVSGL;
        const String forwardPSCode = isD3D11
            ? (String(kCommonPSHeaderHLSL) + kGlassForwardPSBodyHLSL)
            : (String(kCommonPSHeaderGL) + kGlassForwardPSBodyGL);
        const String oitBuildPSCode = isD3D11
            ? (String(kCommonPSHeaderHLSL) + kGlassOITBuildPSBodyHLSL)
            : (String(kCommonPSHeaderGL) + kGlassOITBuildPSBodyGL);

        // Pass 1: ForwardBase（kSortedAlpha 或后端不支持 PS UAV 时的常规 Alpha 混合回退）
        BlendDesc alphaBlend;
        BlendDesc::RTBlendDesc &rt = alphaBlend.RenderTargetStates[0];
        rt.BlendEnable = true;
        rt.SrcBlend = BlendFactor::kSrcAlpha;
        rt.DestBlend = BlendFactor::kOneMinusSrcAlpha;
        rt.SrcBlendAlpha = BlendFactor::kZero;
        rt.DstBlendAlpha = BlendFactor::kOne;

        DepthStencilDesc glassDepth;
        glassDepth.DepthWriteEnable = false;
        glassDepth.DepthFunc = CompareFunction::kLessEqual;

        RasterizerDesc twoSidedRaster;
        twoSidedRaster.CullMode = CullingMode::kNone;

        PassPtr forwardPass = buildPass("ForwardBase", ShaderLab::kBuiltinLightModeForwardBaseStr,
            vsCode, forwardPSCode, lang, alphaBlend, glassDepth, twoSidedRaster);

        // Pass 2: OITBuild（引擎原生 PPLL OIT 链表构建 Pass，VS 签名与 ForwardBase 保持一致）
        BlendDesc noColorBlend;
        noColorBlend.RenderTargetStates[0].BlendEnable = false;
        noColorBlend.RenderTargetStates[0].ColorMask = 0;

        PassPtr oitBuildPass = buildPass("OITBuild", ShaderLab::kBuiltinLightModeOITBuildStr,
            vsCode, oitBuildPSCode, lang, noColorBlend, glassDepth, twoSidedRaster);

        TechniquePtr tech = Technique::create("GlassPPLLTechnique");
        if (forwardPass == nullptr || oitBuildPass == nullptr || tech == nullptr
            || !tech->addPass(forwardPass) || !tech->addPass(oitBuildPass))
        {
            return nullptr;
        }
        tech->addTag(ShaderLab::kBuiltinTagQueue, ShaderLab::kBuiltinQueueTransparentStr);

        ShaderPtr shader = T3D_SHADER_MGR.createShader("OITGlassPPLLShader");
        if (shader == nullptr || !shader->addTechnique(tech))
        {
            return nullptr;
        }
        return shader;
    }
}
