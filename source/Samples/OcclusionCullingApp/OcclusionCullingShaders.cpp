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


#include "OcclusionCullingShaders.h"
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

#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    namespace
    {
        const char *kVSHLSL = R"(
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
    float3 normal : NORMAL;
    float3 color : COLOR;
};
struct VSOut
{
    float4 position : SV_POSITION;
    float3 world : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 color : TEXCOORD2;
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

        const char *kPSHLSL = R"(
cbuffer tiny3d_CameraParams : register(b0)
{
    float4 tiny3d_CameraWorldPos;
};
cbuffer CityParams : register(b1)
{
    float4 gToSun;      // xyz - direction toward the sun
    float4 gSkyColor;   // rgb - sky color, w - fog density
};
struct VSOut
{
    float4 position : SV_POSITION;
    float3 world : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 color : TEXCOORD2;
};
float4 main(VSOut input) : SV_TARGET
{
    float3 n = normalize(input.normal);
    float ndl = saturate(dot(n, gToSun.xyz));
    float hemi = 0.5f + 0.5f * n.y;
    float3 lit = input.color * (0.22f + 0.18f * hemi + 0.75f * ndl);
    float dist = length(input.world - tiny3d_CameraWorldPos.xyz);
    float fog = 1.0f - exp(-dist * gSkyColor.w);
    return float4(lerp(lit, gSkyColor.rgb, fog), 1.0f);
}
)";

        const char *kVSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require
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
layout(location = 2) in vec3 in_var_COLOR;
layout(location = 0) out vec3 out_var_TEXCOORD0;
layout(location = 1) out vec3 out_var_TEXCOORD1;
layout(location = 2) out vec3 out_var_TEXCOORD2;
void main()
{
    vec4 worldPos = vec4(in_var_POSITION, 1.0) * Tiny3DPerDraw.tiny3d_ObjectToWorld;
    gl_Position = worldPos * Tiny3DPerFrame.tiny3d_MatrixVP;
    out_var_TEXCOORD0 = worldPos.xyz;
    out_var_TEXCOORD1 = in_var_NORMAL * mat3(Tiny3DPerDraw.tiny3d_ObjectToWorld);
    out_var_TEXCOORD2 = in_var_COLOR;
}
)";

        const char *kPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require
layout(std140) uniform type_tiny3d_CameraParams
{
    vec4 tiny3d_CameraWorldPos;
} tiny3d_CameraParams;
layout(std140) uniform type_CityParams
{
    vec4 gToSun;
    vec4 gSkyColor;
} CityParams;
layout(location = 0) in vec3 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;
layout(location = 0) out vec4 out_var_SV_Target;
void main()
{
    vec3 n = normalize(in_var_TEXCOORD1);
    float ndl = clamp(dot(n, CityParams.gToSun.xyz), 0.0, 1.0);
    float hemi = 0.5 + 0.5 * n.y;
    vec3 lit = in_var_TEXCOORD2 * (0.22 + 0.18 * hemi + 0.75 * ndl);
    float dist = length(in_var_TEXCOORD0 - tiny3d_CameraParams.tiny3d_CameraWorldPos.xyz);
    float fog = 1.0 - exp(-dist * CityParams.gSkyColor.w);
    out_var_SV_Target = vec4(mix(lit, CityParams.gSkyColor.rgb, fog), 1.0);
}
)";

        const char *kVSGLES = R"(#version 300 es
precision highp float;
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
layout(location = 2) in vec3 in_var_COLOR;
out vec3 out_var_TEXCOORD0;
out vec3 out_var_TEXCOORD1;
out vec3 out_var_TEXCOORD2;
void main()
{
    vec4 worldPos = vec4(in_var_POSITION, 1.0) * Tiny3DPerDraw.tiny3d_ObjectToWorld;
    gl_Position = worldPos * Tiny3DPerFrame.tiny3d_MatrixVP;
    out_var_TEXCOORD0 = worldPos.xyz;
    out_var_TEXCOORD1 = in_var_NORMAL * mat3(Tiny3DPerDraw.tiny3d_ObjectToWorld);
    out_var_TEXCOORD2 = in_var_COLOR;
}
)";

        const char *kPSGLES = R"(#version 300 es
precision mediump float;
layout(std140) uniform type_tiny3d_CameraParams
{
    vec4 tiny3d_CameraWorldPos;
} tiny3d_CameraParams;
layout(std140) uniform type_CityParams
{
    vec4 gToSun;
    vec4 gSkyColor;
} CityParams;
in vec3 out_var_TEXCOORD0;
in vec3 out_var_TEXCOORD1;
in vec3 out_var_TEXCOORD2;
out vec4 out_var_SV_Target;
void main()
{
    vec3 n = normalize(out_var_TEXCOORD1);
    float ndl = clamp(dot(n, CityParams.gToSun.xyz), 0.0, 1.0);
    float hemi = 0.5 + 0.5 * n.y;
    vec3 lit = out_var_TEXCOORD2 * (0.22 + 0.18 * hemi + 0.75 * ndl);
    float dist = length(out_var_TEXCOORD0 - tiny3d_CameraParams.tiny3d_CameraWorldPos.xyz);
    float fog = 1.0 - exp(-dist * CityParams.gSkyColor.w);
    out_var_SV_Target = vec4(mix(lit, CityParams.gSkyColor.rgb, fog), 1.0);
}
)";

        const char *kVSMSL = R"(#include <metal_stdlib>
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
    float4x4 tiny3d_MatrixLightSpaceVP;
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
    float3 world;
    float3 normal;
    float3 color;
};

vertex VSOut main0(
    VSIn in [[stage_in]],
    constant Tiny3DPerDraw &perDraw [[buffer(0)]],
    constant Tiny3DPerFrame &perFrame [[buffer(1)]])
{
    VSOut o;
    float4 worldPos = float4(in.position, 1.0) * perDraw.tiny3d_ObjectToWorld;
    o.position = worldPos * perFrame.tiny3d_MatrixVP;
    o.world = worldPos.xyz;
    float3x3 m3 = float3x3(
        perDraw.tiny3d_ObjectToWorld[0].xyz,
        perDraw.tiny3d_ObjectToWorld[1].xyz,
        perDraw.tiny3d_ObjectToWorld[2].xyz);
    o.normal = in.normal * m3;
    o.color = in.color;
    return o;
}
)";

        const char *kPSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct tiny3d_CameraParams
{
    float4 tiny3d_CameraWorldPos;
};

struct CityParams
{
    float4 gToSun;
    float4 gSkyColor;
};

struct VSOut
{
    float4 position [[position]];
    float3 world;
    float3 normal;
    float3 color;
};

fragment float4 main0(
    VSOut in [[stage_in]],
    constant tiny3d_CameraParams &cam [[buffer(0)]],
    constant CityParams &city [[buffer(1)]])
{
    float3 n = normalize(in.normal);
    float ndl = saturate(dot(n, city.gToSun.xyz));
    float hemi = 0.5 + 0.5 * n.y;
    float3 lit = in.color * (0.22 + 0.18 * hemi + 0.75 * ndl);
    float dist = length(in.world - cam.tiny3d_CameraWorldPos.xyz);
    float fog = 1.0 - exp(-dist * city.gSkyColor.w);
    return float4(mix(lit, city.gSkyColor.rgb, fog), 1.0);
}
)";
    }

    //--------------------------------------------------------------------------

    ShaderPtr createCityShader()
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            return nullptr;
        }

        const String &rendererName = renderer->getName();
        const SHADER_LANGUAGE lang = renderer->getShadingLanguage();
        const char *vsCode = nullptr;
        const char *psCode = nullptr;

        if (rendererName == RHIRenderer::DIRECT3D11)
        {
            vsCode = kVSHLSL;
            psCode = kPSHLSL;
        }
        else if (rendererName == RHIRenderer::OPENGL4)
        {
            vsCode = kVSGL;
            psCode = kPSGL;
        }
        else if (rendererName == RHIRenderer::OPENGLES3)
        {
            vsCode = kVSGLES;
            psCode = kPSGLES;
        }
        else if (rendererName == RHIRenderer::METAL)
        {
            vsCode = kVSMSL;
            psCode = kPSMSL;
        }
        else
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "OcclusionCulling : shader unavailable on %s.", rendererName.c_str());
            return nullptr;
        }

        ShaderKeyword vsKeyword;
        vsKeyword.addKeyword("");
        vsKeyword.generate();
        ShaderVariantPtr vs = ShaderVariant::create(std::move(vsKeyword), vsCode, strlen(vsCode));
        vs->setShaderStage(SHADER_STAGE::kVertex);
        vs->setLanguage(lang);

        ShaderKeyword psKeyword;
        psKeyword.addKeyword("");
        psKeyword.generate();
        ShaderVariantPtr ps = ShaderVariant::create(std::move(psKeyword), psCode, strlen(psCode));
        ps->setShaderStage(SHADER_STAGE::kPixel);
        ps->setLanguage(lang);

        PassPtr pass = Pass::create("ForwardBase");
        if (pass == nullptr
            || T3D_FAILED(pass->addShaderVariant(vs->getShaderKeyword(), vs))
            || T3D_FAILED(pass->addShaderVariant(ps->getShaderKeyword(), ps)))
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "OcclusionCulling : failed to add shader variants to ForwardBase pass !");
            return nullptr;
        }
        pass->addTag(ShaderLab::kBuiltinTagLightMode, ShaderLab::kBuiltinLightModeForwardBaseStr);

        RenderStatePtr renderState = RenderState::create();
        renderState->setBlendDesc(BlendDesc());
        renderState->setDepthStencilDesc(DepthStencilDesc());
        RasterizerDesc rasterDesc;
        rasterDesc.CullMode = CullingMode::kBack;
        renderState->setRasterizerDesc(rasterDesc);
        pass->setRenderState(renderState);

        TechniquePtr tech = Technique::create("Default-Technique");
        if (tech == nullptr || !tech->addPass(pass))
        {
            return nullptr;
        }
        tech->addTag(ShaderLab::kBuiltinTagQueue, ShaderLab::kBuiltinQueueGeometryStr);

        ShaderPtr shader = T3D_SHADER_MGR.createShader("CityShader");
        if (shader == nullptr || !shader->addTechnique(tech))
        {
            return nullptr;
        }

        return shader;
    }
}
