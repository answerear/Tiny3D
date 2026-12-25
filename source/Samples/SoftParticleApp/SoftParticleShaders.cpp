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


#include "SoftParticleShaders.h"


#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    namespace
    {
        // =====================================================================
        // D3D11 HLSL 着色器（使用引擎内置 Tiny3DPerDraw / Tiny3DPerFrame）
        // =====================================================================

        const char *kCampVSHLSL = R"(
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
    float3 color    : COLOR;
};
struct VSOut
{
    float4 position : SV_POSITION;
    float3 world    : TEXCOORD0;
    float3 normal   : TEXCOORD1;
    float3 color    : TEXCOORD2;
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

        const char *kCampPSHLSL = R"(
cbuffer SPSceneParams : register(b0)
{
    float4 gFirePosRange;   // xyz - fire light position, w - range
    float4 gFireColor;      // rgb - flickering fire color times intensity
    float4 gMoonDir;        // xyz - direction towards the moon
    float4 gMoonColor;
    float4 gAmbient;
    float4 gEyeFog;         // xyz - camera position, w - fog density
    float4 gFogColor;
};
struct VSOut
{
    float4 position : SV_POSITION;
    float3 world    : TEXCOORD0;
    float3 normal   : TEXCOORD1;
    float3 color    : TEXCOORD2;
};
float4 main(VSOut input) : SV_TARGET
{
    // Glowing embers have no normal and are drawn unlit
    if (dot(input.normal, input.normal) < 0.01f)
        return float4(input.color, 1.0f);

    float3 n = normalize(input.normal);
    float3 toFire = gFirePosRange.xyz - input.world;
    float dist = max(length(toFire), 1e-4f);
    float ndl = saturate(dot(n, toFire / dist) * 0.85f + 0.15f);
    float atten = saturate(1.0f - dist / gFirePosRange.w);
    atten *= atten;
    float moon = saturate(dot(n, gMoonDir.xyz));

    float3 color = input.color * (gAmbient.rgb + gMoonColor.rgb * moon + gFireColor.rgb * ndl * atten);
    float fog = 1.0f - exp(-gEyeFog.w * length(input.world - gEyeFog.xyz));
    return float4(lerp(color, gFogColor.rgb, fog), 1.0f);
}
)";

        const char *kParticleVSHLSL = R"(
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
    float4 color    : COLOR;
    float3 params   : TEXCOORD0;
};
struct VSOut
{
    float4 position : SV_POSITION;
    float4 color    : TEXCOORD0;
    float3 params   : TEXCOORD1;
    float  viewZ    : TEXCOORD2;
};
VSOut main(VSIn input)
{
    VSOut o;
    float4 worldPos = mul(tiny3d_ObjectToWorld, float4(input.position, 1.0f));
    o.position = mul(tiny3d_MatrixVP, worldPos);
    o.color = input.color;
    o.params = input.params;
    o.viewZ = o.position.w;
    return o;
}
)";

        // D3D11 直接使用 Load 按像素坐标读取只读深度缓冲，无需采样器，与 GL texelFetch 逐像素对齐
        const char *kParticlePSHLSL = R"(
cbuffer SPParticleParams : register(b0)
{
    // x = near, y = far, z = softMode (0 = hard, +1 = soft Standard-Z, -1 = soft Reversed-Z), w = near plane fade distance
    float4 gSoftParams;
};
Texture2D<float> gSceneDepth : register(t0);
struct VSOut
{
    float4 position : SV_POSITION;
    float4 color    : TEXCOORD0;
    float3 params   : TEXCOORD1;  // xy - corner uv, z - soft fade distance
    float  viewZ    : TEXCOORD2;
};
float4 main(VSOut input) : SV_TARGET
{
    float2 d = input.params.xy * 2.0f - 1.0f;
    float r2 = dot(d, d);
    if (r2 >= 1.0f)
        discard;
    float shape = 1.0f - r2;
    float alpha = input.color.a * shape * shape;

    if (abs(gSoftParams.z) > 0.5f)
    {
        float raw = gSceneDepth.Load(int3(int2(input.position.xy), 0));
        float n = gSoftParams.x;
        float f = gSoftParams.y;
        float sceneZ = (gSoftParams.z < 0.0f)
            ? (n * f / (n + raw * (f - n)))
            : (n * f / (f - raw * (f - n)));
        alpha *= saturate((sceneZ - input.viewZ) / input.params.z);
    }
    alpha *= saturate((input.viewZ - gSoftParams.x) / gSoftParams.w);
    return float4(input.color.rgb, alpha);
}
)";

        const char *kPresentVSHLSL = R"(
struct VSIn
{
    float3 position : POSITION;
};
struct VSOut
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};
VSOut main(VSIn input)
{
    VSOut o;
    o.position = float4(input.position.xy, 0.5f, 1.0f);
    // D3D11 RT: NDC y=+1 对应纹理 v=0（顶部）
    o.uv = float2(input.position.x * 0.5f + 0.5f, 0.5f - input.position.y * 0.5f);
    return o;
}
)";

        const char *kPresentPSHLSL = R"(
Texture2D<float4> gSceneColor : register(t0);
SamplerState samplergSceneColor : register(s0);
struct PSIn
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};
float4 main(PSIn input) : SV_TARGET
{
    float4 col = gSceneColor.SampleLevel(samplergSceneColor, input.uv, 0.0f);
    return float4(col.rgb, 1.0f);
}
)";

        // =====================================================================
        // OpenGL 4.3 GLSL 着色器（矩阵行主序上传，采用 vec4 * mat4）
        // =====================================================================

        const char *kCampVSGL = R"(#version 430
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

        const char *kCampPSGL = R"(#version 430
layout(std140) uniform type_SPSceneParams
{
    vec4 gFirePosRange;
    vec4 gFireColor;
    vec4 gMoonDir;
    vec4 gMoonColor;
    vec4 gAmbient;
    vec4 gEyeFog;
    vec4 gFogColor;
} SPSceneParams;
layout(location = 0) in vec3 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;
layout(location = 0) out vec4 out_var_SV_Target;
void main()
{
    if (dot(in_var_TEXCOORD1, in_var_TEXCOORD1) < 0.01)
    {
        out_var_SV_Target = vec4(in_var_TEXCOORD2, 1.0);
        return;
    }

    vec3 n = normalize(in_var_TEXCOORD1);
    vec3 toFire = SPSceneParams.gFirePosRange.xyz - in_var_TEXCOORD0;
    float dist = max(length(toFire), 1e-4);
    float ndl = clamp(dot(n, toFire / dist) * 0.85 + 0.15, 0.0, 1.0);
    float atten = clamp(1.0 - dist / SPSceneParams.gFirePosRange.w, 0.0, 1.0);
    atten *= atten;
    float moon = clamp(dot(n, SPSceneParams.gMoonDir.xyz), 0.0, 1.0);

    vec3 color = in_var_TEXCOORD2 * (SPSceneParams.gAmbient.rgb + SPSceneParams.gMoonColor.rgb * moon + SPSceneParams.gFireColor.rgb * ndl * atten);
    float fog = 1.0 - exp(-SPSceneParams.gEyeFog.w * length(in_var_TEXCOORD0 - SPSceneParams.gEyeFog.xyz));
    out_var_SV_Target = vec4(mix(color, SPSceneParams.gFogColor.rgb, fog), 1.0);
}
)";

        const char *kParticleVSGL = R"(#version 430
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
layout(location = 1) in vec4 in_var_COLOR;
layout(location = 2) in vec3 in_var_TEXCOORD0;
layout(location = 0) out vec4 out_var_TEXCOORD0;
layout(location = 1) out vec3 out_var_TEXCOORD1;
layout(location = 2) out float out_var_TEXCOORD2;
void main()
{
    vec4 worldPos = vec4(in_var_POSITION, 1.0) * Tiny3DPerDraw.tiny3d_ObjectToWorld;
    gl_Position = worldPos * Tiny3DPerFrame.tiny3d_MatrixVP;
    out_var_TEXCOORD0 = in_var_COLOR;
    out_var_TEXCOORD1 = in_var_TEXCOORD0;
    out_var_TEXCOORD2 = gl_Position.w;
}
)";

        const char *kParticlePSGL = R"(#version 430
layout(std140) uniform type_SPParticleParams
{
    vec4 gSoftParams;
} SPParticleParams;
uniform sampler2D gSceneDepth;
layout(location = 0) in vec4 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in float in_var_TEXCOORD2;
layout(location = 0) out vec4 out_var_SV_Target;
void main()
{
    vec2 d = in_var_TEXCOORD1.xy * 2.0 - 1.0;
    float r2 = dot(d, d);
    if (r2 >= 1.0)
        discard;
    float shape = 1.0 - r2;
    float alpha = in_var_TEXCOORD0.a * shape * shape;

    if (abs(SPParticleParams.gSoftParams.z) > 0.5)
    {
        float raw = texelFetch(gSceneDepth, ivec2(gl_FragCoord.xy), 0).r;
        float n = SPParticleParams.gSoftParams.x;
        float f = SPParticleParams.gSoftParams.y;
        float sceneZ = (SPParticleParams.gSoftParams.z < 0.0)
            ? (n * f / (n + raw * (f - n)))
            : (n * f / (f - raw * (f - n)));
        alpha *= clamp((sceneZ - in_var_TEXCOORD2) / in_var_TEXCOORD1.z, 0.0, 1.0);
    }
    alpha *= clamp((in_var_TEXCOORD2 - SPParticleParams.gSoftParams.x) / SPParticleParams.gSoftParams.w, 0.0, 1.0);
    out_var_SV_Target = vec4(in_var_TEXCOORD0.rgb, alpha);
}
)";

        const char *kPresentVSGL = R"(#version 430
layout(location = 0) in vec3 in_var_POSITION;
layout(location = 0) out vec2 out_var_TEXCOORD0;
void main()
{
    gl_Position = vec4(in_var_POSITION.xy, 0.5, 1.0);
    // GL4 RT: NDC y=+1 对应纹理 v=1（顶部）
    out_var_TEXCOORD0 = vec2(in_var_POSITION.x * 0.5 + 0.5, in_var_POSITION.y * 0.5 + 0.5);
}
)";

        const char *kPresentPSGL = R"(#version 430
uniform sampler2D gSceneColor;
layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 0) out vec4 out_var_SV_Target;
void main()
{
    vec4 col = textureLod(gSceneColor, in_var_TEXCOORD0, 0.0);
    out_var_SV_Target = vec4(col.rgb, 1.0);
}
)";

        // =====================================================================
        // macOS Metal MSL 着色器（矩阵行主序上传，采用 vec4 * mat4）
        // =====================================================================

        const char *kCampVSMSL = R"(#include <metal_stdlib>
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
    float4 worldPos = float4(in.position, 1.0f) * perDraw.tiny3d_ObjectToWorld;
    o.position = worldPos * perFrame.tiny3d_MatrixVP;
    o.world = worldPos.xyz;
    float3x3 nmat = float3x3(
        perDraw.tiny3d_ObjectToWorld[0].xyz,
        perDraw.tiny3d_ObjectToWorld[1].xyz,
        perDraw.tiny3d_ObjectToWorld[2].xyz);
    o.normal = in.normal * nmat;
    o.color = in.color;
    return o;
}
)";

        const char *kCampPSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct type_SPSceneParams
{
    float4 gFirePosRange;
    float4 gFireColor;
    float4 gMoonDir;
    float4 gMoonColor;
    float4 gAmbient;
    float4 gEyeFog;
    float4 gFogColor;
};

struct PSIn
{
    float4 position [[position]];
    float3 world;
    float3 normal;
    float3 color;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant type_SPSceneParams &SPSceneParams [[buffer(0)]])
{
    if (dot(in.normal, in.normal) < 0.01f)
    {
        return float4(in.color, 1.0f);
    }

    float3 n = normalize(in.normal);
    float3 toFire = SPSceneParams.gFirePosRange.xyz - in.world;
    float dist = max(length(toFire), 1e-4f);
    float ndl = saturate(dot(n, toFire / dist) * 0.85f + 0.15f);
    float atten = saturate(1.0f - dist / SPSceneParams.gFirePosRange.w);
    atten *= atten;
    float moon = saturate(dot(n, SPSceneParams.gMoonDir.xyz));

    float3 color = in.color * (SPSceneParams.gAmbient.rgb
        + SPSceneParams.gMoonColor.rgb * moon
        + SPSceneParams.gFireColor.rgb * ndl * atten);
    float fog = 1.0f - exp(-SPSceneParams.gEyeFog.w * length(in.world - SPSceneParams.gEyeFog.xyz));
    return float4(mix(color, SPSceneParams.gFogColor.rgb, fog), 1.0f);
}
)";

        const char *kParticleVSMSL = R"(#include <metal_stdlib>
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
    float4 color    [[attribute(1)]];
    float3 params   [[attribute(2)]];
};

struct VSOut
{
    float4 position [[position]];
    float4 color;
    float3 params;
    float  viewZ;
};

vertex VSOut main0(
    VSIn in [[stage_in]],
    constant Tiny3DPerDraw &perDraw [[buffer(0)]],
    constant Tiny3DPerFrame &perFrame [[buffer(1)]])
{
    VSOut o;
    float4 worldPos = float4(in.position, 1.0f) * perDraw.tiny3d_ObjectToWorld;
    o.position = worldPos * perFrame.tiny3d_MatrixVP;
    o.color = in.color;
    o.params = in.params;
    o.viewZ = o.position.w;
    return o;
}
)";

        // Metal 直接通过 texture2d<float>::read 按像素坐标读取只读深度缓冲，无需采样器，与 D3D11 Load 逐像素对齐
        const char *kParticlePSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct type_SPParticleParams
{
    float4 gSoftParams;
};

struct PSIn
{
    float4 position [[position]];
    float4 color;
    float3 params;
    float  viewZ;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant type_SPParticleParams &SPParticleParams [[buffer(0)]],
    texture2d<float> gSceneDepth [[texture(0)]])
{
    float2 d = in.params.xy * 2.0f - 1.0f;
    float r2 = dot(d, d);
    if (r2 >= 1.0f)
    {
        discard_fragment();
    }
    float shape = 1.0f - r2;
    float alpha = in.color.a * shape * shape;

    if (fabs(SPParticleParams.gSoftParams.z) > 0.5f)
    {
        float raw = gSceneDepth.read(uint2(in.position.xy), 0).x;
        float n = SPParticleParams.gSoftParams.x;
        float f = SPParticleParams.gSoftParams.y;
        float sceneZ = (SPParticleParams.gSoftParams.z < 0.0f)
            ? (n * f / (n + raw * (f - n)))
            : (n * f / (f - raw * (f - n)));
        alpha *= saturate((sceneZ - in.viewZ) / in.params.z);
    }
    alpha *= saturate((in.viewZ - SPParticleParams.gSoftParams.x) / SPParticleParams.gSoftParams.w);
    return float4(in.color.rgb, alpha);
}
)";

        const char *kPresentVSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct VSIn
{
    float3 position [[attribute(0)]];
};

struct VSOut
{
    float4 position [[position]];
    float2 uv;
};

vertex VSOut main0(VSIn in [[stage_in]])
{
    VSOut o;
    o.position = float4(in.position.xy, 0.5f, 1.0f);
    // Metal RT 与 D3D11 一致：NDC y=+1 对应纹理 v=0（顶部）
    o.uv = float2(in.position.x * 0.5f + 0.5f, 0.5f - in.position.y * 0.5f);
    return o;
}
)";

        const char *kPresentPSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct PSIn
{
    float4 position [[position]];
    float2 uv;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    texture2d<float> gSceneColor [[texture(0)]],
    sampler samplergSceneColor [[sampler(0)]])
{
    float4 col = gSceneColor.sample(samplergSceneColor, in.uv, level(0.0f));
    return float4(col.rgb, 1.0f);
}
)";

        enum class BackendShaderKind
        {
            kHLSL,
            kGLSL,
            kMSL,
        };

        bool resolveRendererLanguage(BackendShaderKind &outKind, SHADER_LANGUAGE &outLang)
        {
            RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
            if (renderer == nullptr)
            {
                return false;
            }
            const String &name = renderer->getName();
            if (name == RHIRenderer::DIRECT3D11)
            {
                outKind = BackendShaderKind::kHLSL;
                outLang = renderer->getShadingLanguage();
                return true;
            }
            if (name == RHIRenderer::OPENGL4)
            {
                outKind = BackendShaderKind::kGLSL;
                outLang = renderer->getShadingLanguage();
                return true;
            }
            if (name == RHIRenderer::METAL)
            {
                outKind = BackendShaderKind::kMSL;
                outLang = renderer->getShadingLanguage();
                return true;
            }
            T3D_LOG_WARNING(LOG_TAG_APP,
                "SoftParticle : renderer [%s] has no embedded HLSL/GLSL/MSL shader sources, degrading gracefully.",
                name.c_str());
            return false;
        }

        const char *selectShaderSource(BackendShaderKind kind,
            const char *hlsl, const char *glsl, const char *msl)
        {
            switch (kind)
            {
            case BackendShaderKind::kHLSL: return hlsl;
            case BackendShaderKind::kGLSL: return glsl;
            case BackendShaderKind::kMSL:  return msl;
            default:                       return hlsl;
            }
        }

        ShaderPtr buildSinglePassShader(const String &shaderName, const String &techName,
            const String &queueTag, const String &vsCode, const String &psCode, SHADER_LANGUAGE lang,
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

            PassPtr pass = Pass::create("ForwardBase");
            if (pass == nullptr
                || T3D_FAILED(pass->addShaderVariant(vs->getShaderKeyword(), vs))
                || T3D_FAILED(pass->addShaderVariant(ps->getShaderKeyword(), ps)))
            {
                return nullptr;
            }
            pass->addTag(ShaderLab::kBuiltinTagLightMode, ShaderLab::kBuiltinLightModeForwardBaseStr);

            RenderStatePtr rs = RenderState::create();
            rs->setBlendDesc(blendDesc);
            rs->setDepthStencilDesc(depthDesc);
            rs->setRasterizerDesc(rasterDesc);
            pass->setRenderState(rs);

            TechniquePtr tech = Technique::create(techName);
            if (tech == nullptr || !tech->addPass(pass))
            {
                return nullptr;
            }
            tech->addTag(ShaderLab::kBuiltinTagQueue, queueTag);

            ShaderPtr shader = T3D_SHADER_MGR.createShader(shaderName);
            if (shader == nullptr || !shader->addTechnique(tech))
            {
                return nullptr;
            }
            return shader;
        }
    }

    //--------------------------------------------------------------------------

    ShaderPtr createSPCampShader()
    {
        BackendShaderKind kind = BackendShaderKind::kHLSL;
        SHADER_LANGUAGE lang = SHADER_LANGUAGE::kHLSL;
        if (!resolveRendererLanguage(kind, lang))
        {
            return nullptr;
        }

        BlendDesc blend;
        DepthStencilDesc depth;
        depth.DepthTestEnable = true;
        depth.DepthWriteEnable = true;
        depth.DepthFunc = CompareFunction::kLessEqual;
        RasterizerDesc raster;
        raster.CullMode = CullingMode::kNone;

        return buildSinglePassShader(
            "SoftParticleCampShader",
            "CampTechnique",
            ShaderLab::kBuiltinQueueGeometryStr,
            selectShaderSource(kind, kCampVSHLSL, kCampVSGL, kCampVSMSL),
            selectShaderSource(kind, kCampPSHLSL, kCampPSGL, kCampPSMSL),
            lang, blend, depth, raster);
    }

    //--------------------------------------------------------------------------

    ShaderPtr createSPParticleShader(bool additive)
    {
        BackendShaderKind kind = BackendShaderKind::kHLSL;
        SHADER_LANGUAGE lang = SHADER_LANGUAGE::kHLSL;
        if (!resolveRendererLanguage(kind, lang))
        {
            return nullptr;
        }

        BlendDesc blend;
        BlendDesc::RTBlendDesc &rt0 = blend.RenderTargetStates[0];
        rt0.BlendEnable = true;
        rt0.SrcBlend = BlendFactor::kSrcAlpha;
        rt0.DestBlend = additive ? BlendFactor::kOne : BlendFactor::kOneMinusSrcAlpha;
        rt0.SrcBlendAlpha = BlendFactor::kZero;
        rt0.DstBlendAlpha = BlendFactor::kOne;

        // 深度测试开启、深度写入关闭；Reversed-Z 下管线自动将 kLessEqual 翻转为 kGreaterEqual
        DepthStencilDesc depth;
        depth.DepthTestEnable = true;
        depth.DepthWriteEnable = false;
        depth.DepthFunc = CompareFunction::kLessEqual;

        RasterizerDesc raster;
        raster.CullMode = CullingMode::kNone;

        return buildSinglePassShader(
            additive ? "SoftParticleFireShader" : "SoftParticleSmokeShader",
            additive ? "FireTechnique" : "SmokeTechnique",
            additive ? (String(ShaderLab::kBuiltinQueueTransparentStr) + "+1") : String(ShaderLab::kBuiltinQueueTransparentStr),
            selectShaderSource(kind, kParticleVSHLSL, kParticleVSGL, kParticleVSMSL),
            selectShaderSource(kind, kParticlePSHLSL, kParticlePSGL, kParticlePSMSL),
            lang, blend, depth, raster);
    }

    //--------------------------------------------------------------------------

    ShaderPtr createSPPresentShader()
    {
        BackendShaderKind kind = BackendShaderKind::kHLSL;
        SHADER_LANGUAGE lang = SHADER_LANGUAGE::kHLSL;
        if (!resolveRendererLanguage(kind, lang))
        {
            return nullptr;
        }

        BlendDesc blend;
        DepthStencilDesc depth;
        depth.DepthTestEnable = false;
        depth.DepthWriteEnable = false;
        RasterizerDesc raster;
        raster.CullMode = CullingMode::kNone;

        return buildSinglePassShader(
            "SoftParticlePresentShader",
            "PresentTechnique",
            ShaderLab::kBuiltinQueueGeometryStr,
            selectShaderSource(kind, kPresentVSHLSL, kPresentVSGL, kPresentVSMSL),
            selectShaderSource(kind, kPresentPSHLSL, kPresentPSGL, kPresentPSMSL),
            lang, blend, depth, raster);
    }
}
