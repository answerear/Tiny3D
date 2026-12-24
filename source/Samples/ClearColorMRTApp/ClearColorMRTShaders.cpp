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


#include "ClearColorMRTShaders.h"


#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    namespace
    {
        // =====================================================================
        // D3D11 HLSL 着色器（使用引擎标准 Tiny3DPerDraw / Tiny3DPerFrame / 光源 / 相机常量）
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

        const char *kFullscreenVSHLSL = R"(
struct VSIn
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float4 color    : COLOR;
};
struct FullscreenVSOut
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};
FullscreenVSOut main(VSIn input)
{
    FullscreenVSOut o;
    o.position = float4(input.position.xy, 0.5f, 1.0f);
    // D3D11 RT: NDC y=+1 对应纹理 v=0（顶部）
    o.uv = float2(input.position.x * 0.5f + 0.5f, 0.5f - input.position.y * 0.5f);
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

        const char *kWboitAccumPSBodyHLSL = R"(
struct WboitPSOut
{
    float4 accum  : SV_Target0;
    float4 reveal : SV_Target1;
};
WboitPSOut main(VSOut input)
{
    float3 n = facing(input);
    float3 v = normalize(tiny3d_CameraWorldPos.xyz - input.world);
    float3 diffuse, specular;
    shade(input.world, n, diffuse, specular);
    float f = 1.0f - abs(dot(n, v));
    float fresnel = f * f * f;
    float3 rgb = input.color.rgb * (diffuse + float3(0.28f, 0.28f, 0.28f))
        + specular * 1.15f + float3(0.55f, 0.45f, 0.35f) * fresnel;
    float alpha = saturate(0.42f + 0.45f * fresnel);
    float dist = length(tiny3d_CameraWorldPos.xyz - input.world);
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
struct FullscreenPSIn
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};
float4 main(FullscreenPSIn input) : SV_TARGET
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

        const char *kPresentPSHLSL = R"(
Texture2D<float4> gSceneColor : register(t0);
SamplerState samplergSceneColor : register(s0);
struct FullscreenPSIn
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};
float4 main(FullscreenPSIn input) : SV_TARGET
{
    float4 col = gSceneColor.SampleLevel(samplergSceneColor, input.uv, 0.0f);
    return float4(col.rgb, 1.0f);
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

        const char *kFullscreenVSGL = R"(#version 430
layout(location = 0) in vec3 in_var_POSITION;
layout(location = 1) in vec3 in_var_NORMAL;
layout(location = 2) in vec4 in_var_COLOR;
layout(location = 0) out vec2 out_var_TEXCOORD0;
void main()
{
    gl_Position = vec4(in_var_POSITION.xy, 0.5, 1.0);
    // GL4 RT: NDC y=+1 对应纹理 v=1（顶部）
    out_var_TEXCOORD0 = vec2(in_var_POSITION.x * 0.5 + 0.5, in_var_POSITION.y * 0.5 + 0.5);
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

        const char *kWboitAccumPSBodyGL = R"(
layout(location = 0) out vec4 fragAccum;
layout(location = 1) out vec4 fragReveal;
void main()
{
    vec3 n = facing();
    vec3 v = normalize(Tiny3DCameraParams.tiny3d_CameraWorldPos.xyz - in_var_TEXCOORD0);
    vec3 diffuse, specular;
    shade(in_var_TEXCOORD0, n, diffuse, specular);
    float f = 1.0 - abs(dot(n, v));
    float fresnel = f * f * f;
    vec3 rgb = in_var_TEXCOORD2.rgb * (diffuse + vec3(0.28))
        + specular * 1.15 + vec3(0.55, 0.45, 0.35) * fresnel;
    float alpha = clamp(0.42 + 0.45 * fresnel, 0.0, 1.0);
    float dist = length(Tiny3DCameraParams.tiny3d_CameraWorldPos.xyz - in_var_TEXCOORD0);
    float weight = alpha * clamp(0.45 / (0.15 + pow(dist / 6.0, 2.5)), 0.02, 2.0);
    fragAccum = vec4(rgb * alpha * weight, alpha * weight);
    fragReveal = vec4(alpha, alpha, alpha, alpha);
}
)";

        const char *kWboitResolvePSGL = R"(#version 430
uniform sampler2D gWboitAccum;
uniform sampler2D gWboitReveal;
layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 0) out vec4 out_var_SV_Target;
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
    out_var_SV_Target = vec4(avgColor, clamp(1.0 - reveal, 0.0, 1.0));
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
        // Metal MSL 着色器（矩阵行主序上传，采用 float4 * float4x4）
        // =====================================================================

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
    float4x4 tiny3d_MatrixLightSpaceVP;
};
struct VSIn
{
    float3 position [[attribute(0)]];
    float3 normal   [[attribute(1)]];
    float4 color    [[attribute(2)]];
};
struct VSOut
{
    float4 position [[position]];
    float3 world;
    float3 normal;
    float4 color;
};
vertex VSOut main0(
    VSIn in [[stage_in]],
    constant Tiny3DPerDraw &perDraw [[buffer(0)]],
    constant Tiny3DPerFrame &perFrame [[buffer(1)]])
{
    VSOut o;
    float4 worldPos = float4(in.position, 1.0f) * perDraw.tiny3d_ObjectToWorld;
    o.position = worldPos * perFrame.tiny3d_MatrixVP;
    float3x3 nmat = float3x3(
        perDraw.tiny3d_ObjectToWorld[0].xyz,
        perDraw.tiny3d_ObjectToWorld[1].xyz,
        perDraw.tiny3d_ObjectToWorld[2].xyz);
    o.world = worldPos.xyz;
    o.normal = in.normal * nmat;
    o.color = in.color;
    return o;
}
)";

        const char *kFullscreenVSMSL = R"(#include <metal_stdlib>
using namespace metal;
struct VSIn
{
    float3 position [[attribute(0)]];
    float3 normal   [[attribute(1)]];
    float4 color    [[attribute(2)]];
};
struct FullscreenVSOut
{
    float4 position [[position]];
    float2 uv;
};
vertex FullscreenVSOut main0(VSIn in [[stage_in]])
{
    FullscreenVSOut o;
    o.position = float4(in.position.xy, 0.5f, 1.0f);
    // Metal RT: NDC y=+1 对应纹理 v=0（顶部）
    o.uv = float2(in.position.x * 0.5f + 0.5f, 0.5f - in.position.y * 0.5f);
    return o;
}
)";

        const char *kCommonPSHeaderMSL = R"(#include <metal_stdlib>
using namespace metal;
struct Tiny3DCameraParams
{
    float4 tiny3d_CameraWorldPos;
};
struct Tiny3DLighting
{
    float4 tiny3d_AmbientLight;
    float4 tiny3d_PointLightColor[4];
    float4 tiny3d_PointLightPos[4];
    float4 tiny3d_PointLightAttenuation[4];
};
struct VSOut
{
    float4 position [[position]];
    float3 world;
    float3 normal;
    float4 color;
};
static inline void shade(
    constant Tiny3DCameraParams &cam,
    constant Tiny3DLighting &lighting,
    float3 world, float3 n,
    thread float3 &diffuse, thread float3 &specular)
{
    float3 v = normalize(cam.tiny3d_CameraWorldPos.xyz - world);
    diffuse = lighting.tiny3d_AmbientLight.rgb;
    specular = float3(0.0f);
    for (int i = 0; i < 4; ++i)
    {
        float3 l = lighting.tiny3d_PointLightPos[i].xyz - world;
        float dist = max(length(l), 0.001f);
        l /= dist;
        float4 att = lighting.tiny3d_PointLightAttenuation[i];
        float atten = 1.0f / max(att.x + att.y * dist + att.z * dist * dist, 0.001f);
        float ndl = saturate(dot(n, l));
        float3 lcol = lighting.tiny3d_PointLightColor[i].rgb * lighting.tiny3d_PointLightColor[i].a;
        diffuse += lcol * ndl * atten;
        float ndh = saturate(dot(n, normalize(l + v)));
        specular += lighting.tiny3d_PointLightColor[i].rgb * lighting.tiny3d_PointLightPos[i].w * pow(ndh, 48.0f) * ndl * atten;
    }
}
static inline float3 facing(constant Tiny3DCameraParams &cam, VSOut input)
{
    float3 n = normalize(input.normal);
    return dot(n, cam.tiny3d_CameraWorldPos.xyz - input.world) < 0.0f ? -n : n;
}
static inline float3 transmittance(VSOut input)
{
    float ripple = 0.95f + 0.05f * sin(input.world.x * 41.0f + 1.5f * sin(input.world.y * 7.0f));
    return saturate(input.color.rgb * ripple);
}
static inline float3 reflection(constant Tiny3DCameraParams &cam, VSOut input, float3 n)
{
    float f = 1.0f - abs(dot(n, normalize(cam.tiny3d_CameraWorldPos.xyz - input.world)));
    return float3(0.5f, 0.4f, 0.32f) * (f * f * f);
}
)";

        const char *kOpaquePSBodyMSL = R"(
fragment float4 main0(
    VSOut input [[stage_in]],
    constant Tiny3DCameraParams &cam [[buffer(0)]],
    constant Tiny3DLighting &lighting [[buffer(1)]])
{
    if (dot(input.normal, input.normal) < 0.01f)
        return float4(input.color.rgb, 1.0f);
    float3 diffuse, specular;
    shade(cam, lighting, input.world, normalize(input.normal), diffuse, specular);
    return float4(input.color.rgb * diffuse + specular * 0.35f, 1.0f);
}
)";

        const char *kWboitAccumPSBodyMSL = R"(
struct WboitPSOut
{
    float4 accum  [[color(0)]];
    float4 reveal [[color(1)]];
};
fragment WboitPSOut main0(
    VSOut input [[stage_in]],
    constant Tiny3DCameraParams &cam [[buffer(0)]],
    constant Tiny3DLighting &lighting [[buffer(1)]])
{
    float3 n = facing(cam, input);
    float3 v = normalize(cam.tiny3d_CameraWorldPos.xyz - input.world);
    float3 diffuse, specular;
    shade(cam, lighting, input.world, n, diffuse, specular);
    float f = 1.0f - abs(dot(n, v));
    float fresnel = f * f * f;
    float3 rgb = input.color.rgb * (diffuse + float3(0.28f))
        + specular * 1.15f + float3(0.55f, 0.45f, 0.35f) * fresnel;
    float alpha = saturate(0.42f + 0.45f * fresnel);
    float dist = length(cam.tiny3d_CameraWorldPos.xyz - input.world);
    float weight = alpha * clamp(0.45f / (0.15f + pow(dist / 6.0f, 2.5f)), 0.02f, 2.0f);
    WboitPSOut o;
    o.accum = float4(rgb * alpha * weight, alpha * weight);
    o.reveal = float4(alpha, alpha, alpha, alpha);
    return o;
}
)";

        const char *kWboitResolvePSMSL = R"(#include <metal_stdlib>
using namespace metal;
struct FullscreenPSIn
{
    float4 position [[position]];
    float2 uv;
};
fragment float4 main0(
    FullscreenPSIn input [[stage_in]],
    texture2d<float> gWboitAccum [[texture(0)]],
    texture2d<float> gWboitReveal [[texture(1)]])
{
    uint2 coord = uint2(input.position.xy);
    float4 accum = gWboitAccum.read(coord, 0);
    float reveal = gWboitReveal.read(coord, 0).r;
    if (reveal >= 0.9999f && accum.a <= 1e-5f)
        discard_fragment();
    float3 avgColor = accum.rgb / max(accum.a, 1e-5f);
    return float4(avgColor, saturate(1.0f - reveal));
}
)";

        const char *kWindowDualPSBodyMSL = R"(
struct PSOut
{
    float4 scatter  [[color(0), index(0)]];
    float4 transmit [[color(0), index(1)]];
};
fragment PSOut main0(
    VSOut input [[stage_in]],
    constant Tiny3DCameraParams &cam [[buffer(0)]],
    constant Tiny3DLighting &lighting [[buffer(1)]])
{
    float3 diffuse, specular;
    shade(cam, lighting, input.world, facing(cam, input), diffuse, specular);
    float3 t = transmittance(input);
    PSOut o;
    o.scatter = float4(t * diffuse * 0.18f + specular * 0.9f, 1.0f);
    o.transmit = float4(t, 1.0f);
    return o;
}
)";

        const char *kWindowFallbackPSBodyMSL = R"(
fragment float4 main0(
    VSOut input [[stage_in]],
    constant Tiny3DCameraParams &cam [[buffer(0)]],
    constant Tiny3DLighting &lighting [[buffer(1)]])
{
    (void)cam;
    (void)lighting;
    return float4(transmittance(input), 1.0f);
}
)";

        const char *kCaseGlassPSBodyMSL = R"(
fragment float4 main0(
    VSOut input [[stage_in]],
    constant Tiny3DCameraParams &cam [[buffer(0)]],
    constant Tiny3DLighting &lighting [[buffer(1)]])
{
    float3 n = facing(cam, input);
    float3 diffuse, specular;
    shade(cam, lighting, input.world, n, diffuse, specular);
    return float4(input.color.rgb * diffuse + specular * 0.9f + reflection(cam, input, n), 1.0f);
}
)";

        const char *kPresentPSMSL = R"(#include <metal_stdlib>
using namespace metal;
struct FullscreenPSIn
{
    float4 position [[position]];
    float2 uv;
};
fragment float4 main0(
    FullscreenPSIn input [[stage_in]],
    texture2d<float> gSceneColor [[texture(0)]],
    sampler samplergSceneColor [[sampler(0)]])
{
    float4 col = gSceneColor.sample(samplergSceneColor, input.uv, level(0.0f));
    return float4(col.rgb, 1.0f);
}
)";

        enum class ShaderBackend
        {
            kD3D11,
            kOpenGL4,
            kMetal,
        };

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

        bool resolveRendererLanguage(ShaderBackend &outBackend, SHADER_LANGUAGE &outLang)
        {
            RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
            if (renderer == nullptr)
            {
                return false;
            }
            const String &name = renderer->getName();
            if (name == RHIRenderer::DIRECT3D11)
            {
                outBackend = ShaderBackend::kD3D11;
                outLang = renderer->getShadingLanguage();
                return true;
            }
            if (name == RHIRenderer::OPENGL4)
            {
                outBackend = ShaderBackend::kOpenGL4;
                outLang = renderer->getShadingLanguage();
                return true;
            }
            if (name == RHIRenderer::METAL)
            {
                outBackend = ShaderBackend::kMetal;
                outLang = renderer->getShadingLanguage();
                return true;
            }
            T3D_LOG_ERROR(LOG_TAG_APP,
                "ClearColorMRT : unsupported renderer %s (requires Direct3D11, OpenGL4 or Metal).",
                name.c_str());
            return false;
        }
    }

    //--------------------------------------------------------------------------

    ShaderPtr createClearMRTBarOpaqueShader()
    {
        ShaderBackend backend = ShaderBackend::kD3D11;
        SHADER_LANGUAGE lang = SHADER_LANGUAGE::kHLSL;
        if (!resolveRendererLanguage(backend, lang))
        {
            return nullptr;
        }

        const String vsCode = (backend == ShaderBackend::kD3D11)
            ? kCommonVSHLSL
            : ((backend == ShaderBackend::kMetal) ? kCommonVSMSL : kCommonVSGL);
        const String psCode = (backend == ShaderBackend::kD3D11)
            ? (String(kCommonPSHeaderHLSL) + kOpaquePSBodyHLSL)
            : ((backend == ShaderBackend::kMetal)
                ? (String(kCommonPSHeaderMSL) + kOpaquePSBodyMSL)
                : (String(kCommonPSHeaderGL) + kOpaquePSBodyGL));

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

        ShaderPtr shader = T3D_SHADER_MGR.createShader("ClearMRTBarOpaqueShader");
        if (shader == nullptr || !shader->addTechnique(tech))
        {
            return nullptr;
        }
        return shader;
    }

    //--------------------------------------------------------------------------

    ShaderPtr createClearMRTWboitAccumShader()
    {
        ShaderBackend backend = ShaderBackend::kD3D11;
        SHADER_LANGUAGE lang = SHADER_LANGUAGE::kHLSL;
        if (!resolveRendererLanguage(backend, lang))
        {
            return nullptr;
        }

        const String vsCode = (backend == ShaderBackend::kD3D11)
            ? kCommonVSHLSL
            : ((backend == ShaderBackend::kMetal) ? kCommonVSMSL : kCommonVSGL);
        const String psCode = (backend == ShaderBackend::kD3D11)
            ? (String(kCommonPSHeaderHLSL) + kWboitAccumPSBodyHLSL)
            : ((backend == ShaderBackend::kMetal)
                ? (String(kCommonPSHeaderMSL) + kWboitAccumPSBodyMSL)
                : (String(kCommonPSHeaderGL) + kWboitAccumPSBodyGL));

        BlendDesc blend;
        blend.IndependentBlendEnable = true;
        BlendDesc::RTBlendDesc &rt0 = blend.RenderTargetStates[0];
        rt0.BlendEnable = true;
        rt0.SrcBlend = BlendFactor::kOne;
        rt0.DestBlend = BlendFactor::kOne;
        rt0.SrcBlendAlpha = BlendFactor::kOne;
        rt0.DstBlendAlpha = BlendFactor::kOne;
        BlendDesc::RTBlendDesc &rt1 = blend.RenderTargetStates[1];
        rt1.BlendEnable = true;
        rt1.SrcBlend = BlendFactor::kZero;
        rt1.DestBlend = BlendFactor::kOneMinusSrcColor;
        rt1.SrcBlendAlpha = BlendFactor::kZero;
        rt1.DstBlendAlpha = BlendFactor::kOneMinusSrcAlpha;

        DepthStencilDesc depth;
        depth.DepthWriteEnable = false;
        depth.DepthFunc = CompareFunction::kLessEqual;

        RasterizerDesc raster;
        raster.CullMode = CullingMode::kNone;

        PassPtr pass = buildPass("ForwardBase", ShaderLab::kBuiltinLightModeForwardBaseStr,
            vsCode, psCode, lang, blend, depth, raster);
        TechniquePtr tech = Technique::create("WboitAccumTechnique");
        if (pass == nullptr || tech == nullptr || !tech->addPass(pass))
        {
            return nullptr;
        }
        tech->addTag(ShaderLab::kBuiltinTagQueue, ShaderLab::kBuiltinQueueTransparentStr);

        ShaderPtr shader = T3D_SHADER_MGR.createShader("ClearMRTWboitAccumShader");
        if (shader == nullptr || !shader->addTechnique(tech))
        {
            return nullptr;
        }
        return shader;
    }

    //--------------------------------------------------------------------------

    ShaderPtr createClearMRTWboitResolveShader()
    {
        ShaderBackend backend = ShaderBackend::kD3D11;
        SHADER_LANGUAGE lang = SHADER_LANGUAGE::kHLSL;
        if (!resolveRendererLanguage(backend, lang))
        {
            return nullptr;
        }

        const String vsCode = (backend == ShaderBackend::kD3D11)
            ? kFullscreenVSHLSL
            : ((backend == ShaderBackend::kMetal) ? kFullscreenVSMSL : kFullscreenVSGL);
        const String psCode = (backend == ShaderBackend::kD3D11)
            ? kWboitResolvePSHLSL
            : ((backend == ShaderBackend::kMetal) ? kWboitResolvePSMSL : kWboitResolvePSGL);

        BlendDesc blend;
        BlendDesc::RTBlendDesc &rt = blend.RenderTargetStates[0];
        rt.BlendEnable = true;
        rt.SrcBlend = BlendFactor::kSrcAlpha;
        rt.DestBlend = BlendFactor::kOneMinusSrcAlpha;
        rt.SrcBlendAlpha = BlendFactor::kZero;
        rt.DstBlendAlpha = BlendFactor::kOne;

        DepthStencilDesc depth;
        depth.DepthTestEnable = false;
        depth.DepthWriteEnable = false;

        RasterizerDesc raster;
        raster.CullMode = CullingMode::kNone;

        PassPtr pass = buildPass("ForwardBase", ShaderLab::kBuiltinLightModeForwardBaseStr,
            vsCode, psCode, lang, blend, depth, raster);
        TechniquePtr tech = Technique::create("WboitResolveTechnique");
        if (pass == nullptr || tech == nullptr || !tech->addPass(pass))
        {
            return nullptr;
        }
        // 使用 Geometry 队列，确保在 GlassAndResolveCamera 中先于 Transparent 队列的玻璃窗与展柜玻璃叠加
        tech->addTag(ShaderLab::kBuiltinTagQueue, ShaderLab::kBuiltinQueueGeometryStr);

        ShaderPtr shader = T3D_SHADER_MGR.createShader("ClearMRTWboitResolveShader");
        if (shader == nullptr || !shader->addTechnique(tech))
        {
            return nullptr;
        }
        return shader;
    }

    //--------------------------------------------------------------------------

    ShaderPtr createClearMRTStainedWindowShader(bool dualSource)
    {
        ShaderBackend backend = ShaderBackend::kD3D11;
        SHADER_LANGUAGE lang = SHADER_LANGUAGE::kHLSL;
        if (!resolveRendererLanguage(backend, lang))
        {
            return nullptr;
        }

        const String vsCode = (backend == ShaderBackend::kD3D11)
            ? kCommonVSHLSL
            : ((backend == ShaderBackend::kMetal) ? kCommonVSMSL : kCommonVSGL);
        const char *psHeader = nullptr;
        const char *psBody = nullptr;
        if (backend == ShaderBackend::kD3D11)
        {
            psHeader = kCommonPSHeaderHLSL;
            psBody = dualSource ? kWindowDualPSBodyHLSL : kWindowFallbackPSBodyHLSL;
        }
        else if (backend == ShaderBackend::kMetal)
        {
            psHeader = kCommonPSHeaderMSL;
            psBody = dualSource ? kWindowDualPSBodyMSL : kWindowFallbackPSBodyMSL;
        }
        else
        {
            psHeader = kCommonPSHeaderGL;
            psBody = dualSource ? kWindowDualPSBodyGL : kWindowFallbackPSBodyGL;
        }
        const String psCode = String(psHeader) + psBody;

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

        ShaderPtr shader = T3D_SHADER_MGR.createShader(
            dualSource ? "ClearMRTStainedWindowDualShader" : "ClearMRTStainedWindowFallbackShader");
        if (shader == nullptr || !shader->addTechnique(tech))
        {
            return nullptr;
        }
        return shader;
    }

    //--------------------------------------------------------------------------

    ShaderPtr createClearMRTCaseGlassShader()
    {
        ShaderBackend backend = ShaderBackend::kD3D11;
        SHADER_LANGUAGE lang = SHADER_LANGUAGE::kHLSL;
        if (!resolveRendererLanguage(backend, lang))
        {
            return nullptr;
        }

        const String vsCode = (backend == ShaderBackend::kD3D11)
            ? kCommonVSHLSL
            : ((backend == ShaderBackend::kMetal) ? kCommonVSMSL : kCommonVSGL);
        const String psCode = (backend == ShaderBackend::kD3D11)
            ? (String(kCommonPSHeaderHLSL) + kCaseGlassPSBodyHLSL)
            : ((backend == ShaderBackend::kMetal)
                ? (String(kCommonPSHeaderMSL) + kCaseGlassPSBodyMSL)
                : (String(kCommonPSHeaderGL) + kCaseGlassPSBodyGL));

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

        ShaderPtr shader = T3D_SHADER_MGR.createShader("ClearMRTCaseGlassShader");
        if (shader == nullptr || !shader->addTechnique(tech))
        {
            return nullptr;
        }
        return shader;
    }

    //--------------------------------------------------------------------------

    ShaderPtr createClearMRTPresentShader()
    {
        ShaderBackend backend = ShaderBackend::kD3D11;
        SHADER_LANGUAGE lang = SHADER_LANGUAGE::kHLSL;
        if (!resolveRendererLanguage(backend, lang))
        {
            return nullptr;
        }

        const String vsCode = (backend == ShaderBackend::kD3D11)
            ? kFullscreenVSHLSL
            : ((backend == ShaderBackend::kMetal) ? kFullscreenVSMSL : kFullscreenVSGL);
        const String psCode = (backend == ShaderBackend::kD3D11)
            ? kPresentPSHLSL
            : ((backend == ShaderBackend::kMetal) ? kPresentPSMSL : kPresentPSGL);

        BlendDesc blend;
        DepthStencilDesc depth;
        depth.DepthTestEnable = false;
        depth.DepthWriteEnable = false;
        RasterizerDesc raster;
        raster.CullMode = CullingMode::kNone;

        PassPtr pass = buildPass("ForwardBase", ShaderLab::kBuiltinLightModeForwardBaseStr,
            vsCode, psCode, lang, blend, depth, raster);
        TechniquePtr tech = Technique::create("PresentTechnique");
        if (pass == nullptr || tech == nullptr || !tech->addPass(pass))
        {
            return nullptr;
        }
        tech->addTag(ShaderLab::kBuiltinTagQueue, ShaderLab::kBuiltinQueueGeometryStr);

        ShaderPtr shader = T3D_SHADER_MGR.createShader("ClearMRTPresentShader");
        if (shader == nullptr || !shader->addTechnique(tech))
        {
            return nullptr;
        }
        return shader;
    }
}
