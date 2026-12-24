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

#include "ReversedZShaders.h"


#define LOG_TAG_APP     "APP"

namespace Tiny3D
{
    namespace
    {
        // =====================================================================
        // 1. 通用 3D 顶点着色器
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
    float  viewDepth   : TEXCOORD3;
    float4 position    : SV_Position;
};

VSOutput main(VSInput input)
{
    VSOutput output;
    float4 worldPos = mul(Tiny3DPerDraw_tiny3d_ObjectToWorld, float4(input.position, 1.0f));
    float4 viewPos  = mul(Tiny3DPerFrame_tiny3d_MatrixV, worldPos);
    output.position    = mul(Tiny3DPerFrame_tiny3d_MatrixVP, worldPos);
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
layout(location = 3) out float out_var_TEXCOORD3;

void main()
{
    vec4 worldPos = vec4(in_var_POSITION, 1.0) * Tiny3DPerDraw.tiny3d_ObjectToWorld;
    vec4 viewPos  = worldPos * Tiny3DPerFrame.tiny3d_MatrixV;
    gl_Position       = worldPos * Tiny3DPerFrame.tiny3d_MatrixVP;
    out_var_TEXCOORD0 = in_var_TEXCOORD0;
    out_var_TEXCOORD1 = worldPos.xyz;
    out_var_TEXCOORD2 = normalize((vec4(in_var_NORMAL, 0.0) * Tiny3DPerDraw.tiny3d_ObjectToWorld).xyz);
    out_var_TEXCOORD3 = abs(viewPos.z);
}
)";

        // =====================================================================
        // 2. 方向光阴影投射 Pass（Standard-Z 正交深度，用于验证主相机 Reversed-Z 共存）
        // =====================================================================

        const char *kShadowVSHLSL = R"(
cbuffer type_Tiny3DPerDraw : register(b0)
{
    row_major float4x4 Tiny3DPerDraw_tiny3d_ObjectToWorld : packoffset(c0);
    row_major float4x4 Tiny3DPerDraw_tiny3d_WorldToObject : packoffset(c4);
};

cbuffer type_Tiny3DShadow : register(b1)
{
    row_major float4x4 Tiny3DShadow_tiny3d_MatrixLightSpaceVP : packoffset(c0);
};

struct VSInput
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD0;
};

struct VSOutput
{
    float4 position : SV_Position;
};

VSOutput main(VSInput input)
{
    VSOutput output;
    float4 worldPos = mul(Tiny3DPerDraw_tiny3d_ObjectToWorld, float4(input.position, 1.0f));
    output.position = mul(Tiny3DShadow_tiny3d_MatrixLightSpaceVP, worldPos);
    return output;
}
)";

        const char *kShadowVSGL = R"(#version 400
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

layout(std140) uniform type_Tiny3DShadow
{
    mat4 tiny3d_MatrixLightSpaceVP;
} Tiny3DShadow;

layout(location = 0) in vec3 in_var_POSITION;
layout(location = 1) in vec3 in_var_NORMAL;
layout(location = 2) in vec2 in_var_TEXCOORD0;

void main()
{
    vec4 worldPos = vec4(in_var_POSITION, 1.0) * Tiny3DPerDraw.tiny3d_ObjectToWorld;
    gl_Position = worldPos * Tiny3DShadow.tiny3d_MatrixLightSpaceVP;
}
)";

        const char *kShadowPSHLSL = R"(
void main()
{
}
)";

        const char *kShadowPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require
void main()
{
}
)";

        // =====================================================================
        // 3. 高空海峡大桥与远山空港地表光照着色器
        //    gSurfaceParams: x = roughness, y = metallic, z = style(0=standard,1=water,2=windowGrid,3=runway), w = time
        // =====================================================================

        const char *kStraitSurfacePSHLSL = R"(
cbuffer type_StraitParams : register(b2)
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
    float  viewDepth   : TEXCOORD3;
};

float4 main(PSInput input) : SV_Target
{
    float3 N = normalize(input.worldNormal);
    float3 V = normalize(gCameraPos.xyz - input.worldPos);
    float3 L = normalize(gLightDir.xyz);
    float rough = saturate(gSurfaceParams.x);
    float metal = saturate(gSurfaceParams.y);
    float style = gSurfaceParams.z;
    float t     = gSurfaceParams.w;

    float3 albedo = gBaseColor.rgb;

    if (style > 0.5f && style < 1.5f)
    {
        // 动态海峡波浪法线扰动
        float2 p = input.worldPos.xz * 0.012f;
        float w1 = sin(p.x * 1.9f + t * 1.15f) * cos(p.y * 1.4f - t * 0.85f);
        float w2 = sin((p.x - p.y) * 3.1f - t * 1.6f) * 0.5f;
        float w3 = cos(p.x * 7.2f + p.y * 5.8f + t * 2.1f) * 0.25f;
        N = normalize(float3((w1 + w2) * 0.055f, 1.0f, (w2 - w3) * 0.055f));
        float fres = pow(1.0f - saturate(dot(N, V)), 4.0f);
        albedo = lerp(gBaseColor.rgb, float3(0.32f, 0.52f, 0.72f), fres * 0.55f);
    }
    else if (style >= 1.5f && style < 2.5f)
    {
        // 摩天大楼玻璃幕墙与亮灯楼层
        float2 g = frac(input.worldPos.xy * 0.06f + input.worldPos.zy * 0.06f);
        float frame = (g.x < 0.14f || g.y < 0.18f) ? 1.0f : 0.0f;
        albedo = lerp(gBaseColor.rgb, gBaseColor.rgb * 0.42f, frame);
    }
    else if (style >= 2.5f)
    {
        // 机场跑道沥青微纹
        float grain = 0.94f + 0.06f * sin(input.worldPos.x * 0.35f) * cos(input.worldPos.z * 0.35f);
        albedo *= grain;
    }

    float ndotl = saturate(dot(N, L));
    float3 H = normalize(L + V);
    float ndoth = saturate(dot(N, H));
    float specPow = lerp(96.0f, 12.0f, rough);
    float spec = pow(ndoth, specPow) * lerp(0.18f, 1.15f, metal + (1.0f - rough) * 0.5f);

    float3 sunColor = float3(1.18f, 1.05f, 0.88f);
    float3 skyAmb   = lerp(float3(0.16f, 0.20f, 0.28f), float3(0.36f, 0.48f, 0.68f), saturate(N.y * 0.5f + 0.5f));
    float3 lit = albedo * (skyAmb + sunColor * ndotl * 0.95f) + sunColor * spec * ndotl;

    // 高空大气透视雾（兼顾 50m 到 18000m 跨度，远山与 4km 空港依然层次分明）
    float dist = input.viewDepth;
    float fogFactor = saturate(1.0f - exp(-dist * 0.000085f));
    float3 fogColor = float3(0.56f, 0.68f, 0.82f);
    float3 finalColor = lerp(lit, fogColor, fogFactor * 0.62f);

    finalColor = finalColor / (finalColor + 0.85f);
    finalColor = pow(max(finalColor, 0.0f), 1.0f / 2.2f);
    return float4(finalColor, 1.0f);
}
)";

        const char *kStraitSurfacePSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_StraitParams
{
    vec4 gBaseColor;
    vec4 gCameraPos;
    vec4 gLightDir;
    vec4 gSurfaceParams;
} StraitParams;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;
layout(location = 3) in float in_var_TEXCOORD3;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec3 N = normalize(in_var_TEXCOORD2);
    vec3 V = normalize(StraitParams.gCameraPos.xyz - in_var_TEXCOORD1);
    vec3 L = normalize(StraitParams.gLightDir.xyz);
    float rough = clamp(StraitParams.gSurfaceParams.x, 0.0, 1.0);
    float metal = clamp(StraitParams.gSurfaceParams.y, 0.0, 1.0);
    float style = StraitParams.gSurfaceParams.z;
    float t     = StraitParams.gSurfaceParams.w;

    vec3 albedo = StraitParams.gBaseColor.rgb;

    if (style > 0.5 && style < 1.5)
    {
        vec2 p = in_var_TEXCOORD1.xz * 0.012;
        float w1 = sin(p.x * 1.9 + t * 1.15) * cos(p.y * 1.4 - t * 0.85);
        float w2 = sin((p.x - p.y) * 3.1 - t * 1.6) * 0.5;
        float w3 = cos(p.x * 7.2 + p.y * 5.8 + t * 2.1) * 0.25;
        N = normalize(vec3((w1 + w2) * 0.055, 1.0, (w2 - w3) * 0.055));
        float fres = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), 4.0);
        albedo = mix(StraitParams.gBaseColor.rgb, vec3(0.32, 0.52, 0.72), fres * 0.55);
    }
    else if (style >= 1.5 && style < 2.5)
    {
        vec2 g = fract(in_var_TEXCOORD1.xy * 0.06 + in_var_TEXCOORD1.zy * 0.06);
        float frame = (g.x < 0.14 || g.y < 0.18) ? 1.0 : 0.0;
        albedo = mix(StraitParams.gBaseColor.rgb, StraitParams.gBaseColor.rgb * 0.42, frame);
    }
    else if (style >= 2.5)
    {
        float grain = 0.94 + 0.06 * sin(in_var_TEXCOORD1.x * 0.35) * cos(in_var_TEXCOORD1.z * 0.35);
        albedo *= grain;
    }

    float ndotl = clamp(dot(N, L), 0.0, 1.0);
    vec3 H = normalize(L + V);
    float ndoth = clamp(dot(N, H), 0.0, 1.0);
    float specPow = mix(96.0, 12.0, rough);
    float spec = pow(ndoth, specPow) * mix(0.18, 1.15, metal + (1.0 - rough) * 0.5);

    vec3 sunColor = vec3(1.18, 1.05, 0.88);
    vec3 skyAmb   = mix(vec3(0.16, 0.20, 0.28), vec3(0.36, 0.48, 0.68), clamp(N.y * 0.5 + 0.5, 0.0, 1.0));
    vec3 lit = albedo * (skyAmb + sunColor * ndotl * 0.95) + sunColor * spec * ndotl;

    float dist = in_var_TEXCOORD3;
    float fogFactor = clamp(1.0 - exp(-dist * 0.000085), 0.0, 1.0);
    vec3 fogColor = vec3(0.56, 0.68, 0.82);
    vec3 finalColor = mix(lit, fogColor, fogFactor * 0.62);

    finalColor = finalColor / (finalColor + vec3(0.85));
    finalColor = pow(max(finalColor, vec3(0.0)), vec3(1.0 / 2.2));
    out_var_SV_Target = vec4(finalColor, 1.0);
}
)";

        // =====================================================================
        // 4. 自发光信标 / 车流灯光着色器
        // =====================================================================

        const char *kBeaconEmissivePSHLSL = R"(
cbuffer type_BeaconParams : register(b2)
{
    float4 gEmissiveColor : packoffset(c0); // rgb = color, a = intensity
};

struct PSInput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float  viewDepth   : TEXCOORD3;
};

float4 main(PSInput input) : SV_Target
{
    float3 col = gEmissiveColor.rgb * gEmissiveColor.a;
    col = col / (col + 0.65f);
    col = pow(max(col, 0.0f), 1.0f / 2.2f);
    return float4(col, 1.0f);
}
)";

        const char *kBeaconEmissivePSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_BeaconParams
{
    vec4 gEmissiveColor;
} BeaconParams;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;
layout(location = 3) in float in_var_TEXCOORD3;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec3 col = BeaconParams.gEmissiveColor.rgb * BeaconParams.gEmissiveColor.a;
    col = col / (col + vec3(0.65));
    col = pow(max(col, vec3(0.0)), vec3(1.0 / 2.2));
    out_var_SV_Target = vec4(col, 1.0);
}
)";

        // =====================================================================
        // 5. 观测站双联实时望远对比巨幕着色器
        //    gMonitorParams: x = flipV(0/1), y = accentMode(0=Standard-Z红告警条, 1=Reversed-Z绿稳定条), z = activeReversedZ
        // =====================================================================

        const char *kMonitorPSHLSL = R"(
cbuffer type_MonitorParams : register(b2)
{
    float4 gMonitorParams : packoffset(c0);
};

Texture2D<float4> gFeedTex : register(t0);
SamplerState samplergFeedTex : register(s0);

struct PSInput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float  viewDepth   : TEXCOORD3;
};

float4 main(PSInput input) : SV_Target
{
    float2 uv = input.uv;
    // 外框
    if (uv.x < 0.025f || uv.x > 0.975f || uv.y < 0.035f || uv.y > 0.965f)
    {
        return float4(0.09f, 0.11f, 0.15f, 1.0f);
    }

    // 顶部状态指示条（左屏 Standard-Z 橙红警戒条，右屏 Reversed-Z 翡翠绿稳定条）
    if (uv.y < 0.11f)
    {
        float3 accent = (gMonitorParams.y > 0.5f)
            ? float3(0.12f, 0.85f, 0.48f)
            : float3(0.95f, 0.28f, 0.18f);
        float pulse = 0.82f + 0.18f * step(0.10f, frac(uv.x * 8.0f));
        return float4(accent * pulse, 1.0f);
    }

    float2 feedUV;
    feedUV.x = (uv.x - 0.025f) / 0.95f;
    feedUV.y = (uv.y - 0.11f) / 0.855f;
    if (gMonitorParams.x > 0.5f)
    {
        feedUV.y = 1.0f - feedUV.y;
    }

    float3 col = gFeedTex.Sample(samplergFeedTex, feedUV).rgb;
    // 瞄准十字微标（便于聚焦对比远距跑道斑马线与窗框）
    float2 d = abs(feedUV - float2(0.5f, 0.5f));
    bool cross = ((d.x < 0.0025f && d.y < 0.045f && d.y > 0.012f)
               || (d.y < 0.0040f && d.x < 0.035f && d.x > 0.010f));
    if (cross)
    {
        col = lerp(col, float3(1.0f, 1.0f, 0.85f), 0.7f);
    }
    return float4(col, 1.0f);
}
)";

        const char *kMonitorPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_MonitorParams
{
    vec4 gMonitorParams;
} MonitorParams;

uniform sampler2D gFeedTex;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;
layout(location = 3) in float in_var_TEXCOORD3;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec2 uv = in_var_TEXCOORD0;
    if (uv.x < 0.025 || uv.x > 0.975 || uv.y < 0.035 || uv.y > 0.965)
    {
        out_var_SV_Target = vec4(0.09, 0.11, 0.15, 1.0);
        return;
    }

    if (uv.y < 0.11)
    {
        vec3 accent = (MonitorParams.gMonitorParams.y > 0.5)
            ? vec3(0.12, 0.85, 0.48)
            : vec3(0.95, 0.28, 0.18);
        float pulse = 0.82 + 0.18 * step(0.10, fract(uv.x * 8.0));
        out_var_SV_Target = vec4(accent * pulse, 1.0);
        return;
    }

    vec2 feedUV;
    feedUV.x = (uv.x - 0.025) / 0.95;
    feedUV.y = (uv.y - 0.11) / 0.855;
    if (MonitorParams.gMonitorParams.x > 0.5)
    {
        feedUV.y = 1.0 - feedUV.y;
    }

    vec3 col = texture(gFeedTex, feedUV).rgb;
    vec2 d = abs(feedUV - vec2(0.5, 0.5));
    bool cross = ((d.x < 0.0025 && d.y < 0.045 && d.y > 0.012)
               || (d.y < 0.0040 && d.x < 0.035 && d.x > 0.010));
    if (cross)
    {
        col = mix(col, vec3(1.0, 1.0, 0.85), 0.7);
    }
    out_var_SV_Target = vec4(col, 1.0);
}
)";

        // =====================================================================
        // 6. 兼容 Standard-Z 与 Reversed-Z 的程序化渐变大气天穹天空盒
        //    使用 tiny3d_ProjectionParams.z（>0.5 为 Reversed-Z，远平面 z = 0.0）
        // =====================================================================

        const char *kSkyboxVSHLSL = R"(
cbuffer type_Tiny3DSkybox : register(b0)
{
    row_major float4x4 Tiny3DSkybox_tiny3d_MatrixInvVP : packoffset(c0);
};

cbuffer type_tiny3d_CameraParams : register(b1)
{
    float4 tiny3d_CameraParams_tiny3d_CameraWorldPos : packoffset(c0);
};

cbuffer type_tiny3d_ProjectionParamsCB : register(b2)
{
    float4 tiny3d_ProjectionParamsCB_tiny3d_ProjectionParams : packoffset(c0);
};

struct VSInput
{
    float3 position : POSITION;
};

struct VSOutput
{
    float3 direction : TEXCOORD0;
    float4 position  : SV_Position;
};

VSOutput main(VSInput input)
{
    VSOutput output;
    float farZ = (tiny3d_ProjectionParamsCB_tiny3d_ProjectionParams.z > 0.5f) ? 0.0f : 1.0f;
    float2 ndcXY = input.position.xy;
    ndcXY.y *= tiny3d_ProjectionParamsCB_tiny3d_ProjectionParams.x;

    float4 world = mul(Tiny3DSkybox_tiny3d_MatrixInvVP, float4(ndcXY, 0.5f, 1.0f));
    output.direction = world.xyz / world.w - tiny3d_CameraParams_tiny3d_CameraWorldPos.xyz;
    output.position  = float4(ndcXY, farZ, 1.0f);
    return output;
}
)";

        const char *kSkyboxVSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

out gl_PerVertex
{
    vec4 gl_Position;
};

layout(std140) uniform type_Tiny3DSkybox
{
    mat4 tiny3d_MatrixInvVP;
} Tiny3DSkybox;

layout(std140) uniform type_tiny3d_CameraParams
{
    vec4 tiny3d_CameraWorldPos;
} tiny3d_CameraParams;

layout(std140) uniform type_tiny3d_ProjectionParamsCB
{
    vec4 tiny3d_ProjectionParams;
} tiny3d_ProjectionParamsCB;

layout(location = 0) in vec3 in_var_POSITION;
layout(location = 0) out vec3 out_var_TEXCOORD0;

void main()
{
    float farZ = (tiny3d_ProjectionParamsCB.tiny3d_ProjectionParams.z > 0.5) ? 0.0 : 1.0;
    vec2 ndcXY = in_var_POSITION.xy;
    ndcXY.y *= tiny3d_ProjectionParamsCB.tiny3d_ProjectionParams.x;

    vec4 world = vec4(ndcXY, 0.5, 1.0) * Tiny3DSkybox.tiny3d_MatrixInvVP;
    out_var_TEXCOORD0 = world.xyz / world.w - tiny3d_CameraParams.tiny3d_CameraWorldPos.xyz;
    gl_Position = vec4(ndcXY, farZ, 1.0);
}
)";

        const char *kSkyboxPSHLSL = R"(
cbuffer type_SkyboxParams : register(b3)
{
    float4 gSunDir : packoffset(c0);
};

struct PSInput
{
    float3 direction : TEXCOORD0;
};

float4 main(PSInput input) : SV_Target
{
    float3 dir = normalize(input.direction);
    float h = saturate(dir.y);
    float3 zenith  = float3(0.11f, 0.25f, 0.52f);
    float3 horizon = float3(0.62f, 0.74f, 0.88f);
    float3 nadir   = float3(0.14f, 0.20f, 0.30f);

    float3 sky = (dir.y >= 0.0f)
        ? lerp(horizon, zenith, pow(h, 0.52f))
        : lerp(horizon, nadir, saturate(-dir.y * 4.0f));

    float3 sunDir = normalize(gSunDir.xyz);
    float sunDot = saturate(dot(dir, sunDir));
    float sunDisc = smoothstep(0.9992f, 0.9998f, sunDot);
    float sunHalo = pow(sunDot, 24.0f) * 0.45f;
    sky += float3(1.0f, 0.88f, 0.68f) * (sunHalo + sunDisc * 1.4f);

    sky = sky / (sky + 0.75f);
    sky = pow(max(sky, 0.0f), 1.0f / 2.2f);
    return float4(sky, 1.0f);
}
)";

        const char *kSkyboxPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_SkyboxParams
{
    vec4 gSunDir;
} SkyboxParams;

layout(location = 0) in vec3 in_var_TEXCOORD0;
layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    vec3 dir = normalize(in_var_TEXCOORD0);
    float h = clamp(dir.y, 0.0, 1.0);
    vec3 zenith  = vec3(0.11, 0.25, 0.52);
    vec3 horizon = vec3(0.62, 0.74, 0.88);
    vec3 nadir   = vec3(0.14, 0.20, 0.30);

    vec3 sky = (dir.y >= 0.0)
        ? mix(horizon, zenith, pow(h, 0.52))
        : mix(horizon, nadir, clamp(-dir.y * 4.0, 0.0, 1.0));

    vec3 sunDir = normalize(SkyboxParams.gSunDir.xyz);
    float sunDot = clamp(dot(dir, sunDir), 0.0, 1.0);
    float sunDisc = smoothstep(0.9992, 0.9998, sunDot);
    float sunHalo = pow(sunDot, 24.0) * 0.45;
    sky += vec3(1.0, 0.88, 0.68) * (sunHalo + sunDisc * 1.4);

    sky = sky / (sky + vec3(0.75));
    sky = pow(max(sky, vec3(0.0)), vec3(1.0 / 2.2));
    out_var_SV_Target = vec4(sky, 1.0);
}
)";

        // =====================================================================
        // 7. 纯色无光照验证着色器（3500m 共面色板 GPU 读回自检）
        // =====================================================================

        const char *kFlatVerifyPSHLSL = R"(
cbuffer type_FlatParams : register(b2)
{
    float4 gFlatColor : packoffset(c0);
};

struct PSInput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float  viewDepth   : TEXCOORD3;
};

float4 main(PSInput input) : SV_Target
{
    return gFlatColor;
}
)";

        const char *kFlatVerifyPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require

layout(std140) uniform type_FlatParams
{
    vec4 gFlatColor;
} FlatParams;

layout(location = 0) in vec2 in_var_TEXCOORD0;
layout(location = 1) in vec3 in_var_TEXCOORD1;
layout(location = 2) in vec3 in_var_TEXCOORD2;
layout(location = 3) in float in_var_TEXCOORD3;

layout(location = 0) out vec4 out_var_SV_Target;

void main()
{
    out_var_SV_Target = FlatParams.gFlatColor;
}
)";

        // =====================================================================
        // Metal Shading Language (MSL) 分支（沿用 03 入口与反射规则，不重复 Z 重映射）
        // =====================================================================

        const char *kSceneVSMSL = R"(#include <metal_stdlib>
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
    float  viewDepth;
};

vertex VSOut main0(
    VSIn in [[stage_in]],
    constant Tiny3DPerDraw &perDraw [[buffer(0)]],
    constant Tiny3DPerFrame &perFrame [[buffer(1)]])
{
    VSOut out;
    float4 worldPos = float4(in.position, 1.0f) * perDraw.tiny3d_ObjectToWorld;
    float4 viewPos  = worldPos * perFrame.tiny3d_MatrixV;
    out.position    = worldPos * perFrame.tiny3d_MatrixVP;
    out.uv          = in.uv;
    out.worldPos    = worldPos.xyz;
    out.worldNormal = normalize((float4(in.normal, 0.0f) * perDraw.tiny3d_ObjectToWorld).xyz);
    out.viewDepth   = fabs(viewPos.z);
    return out;
}
)";

        const char *kShadowVSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct Tiny3DPerDraw
{
    float4x4 tiny3d_ObjectToWorld;
    float4x4 tiny3d_WorldToObject;
};

struct Tiny3DShadow
{
    float4x4 tiny3d_MatrixLightSpaceVP;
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
};

vertex VSOut main0(
    VSIn in [[stage_in]],
    constant Tiny3DPerDraw &perDraw [[buffer(0)]],
    constant Tiny3DShadow &shadow [[buffer(1)]])
{
    VSOut out;
    float4 worldPos = float4(in.position, 1.0f) * perDraw.tiny3d_ObjectToWorld;
    out.position    = worldPos * shadow.tiny3d_MatrixLightSpaceVP;
    return out;
}
)";

        const char *kShadowPSMSL = R"(#include <metal_stdlib>
using namespace metal;

fragment void main0()
{
}
)";

        const char *kStraitSurfacePSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct StraitParams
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
    float  viewDepth;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant StraitParams &params [[buffer(0)]])
{
    float3 N = normalize(in.worldNormal);
    float3 V = normalize(params.gCameraPos.xyz - in.worldPos);
    float3 L = normalize(params.gLightDir.xyz);
    float rough = saturate(params.gSurfaceParams.x);
    float metal = saturate(params.gSurfaceParams.y);
    float style = params.gSurfaceParams.z;
    float t     = params.gSurfaceParams.w;

    float3 albedo = params.gBaseColor.rgb;

    if (style > 0.5f && style < 1.5f)
    {
        float2 p = in.worldPos.xz * 0.012f;
        float w1 = sin(p.x * 1.9f + t * 1.15f) * cos(p.y * 1.4f - t * 0.85f);
        float w2 = sin((p.x - p.y) * 3.1f - t * 1.6f) * 0.5f;
        float w3 = cos(p.x * 7.2f + p.y * 5.8f + t * 2.1f) * 0.25f;
        N = normalize(float3((w1 + w2) * 0.055f, 1.0f, (w2 - w3) * 0.055f));
        float fres = pow(1.0f - saturate(dot(N, V)), 4.0f);
        albedo = mix(params.gBaseColor.rgb, float3(0.32f, 0.52f, 0.72f), fres * 0.55f);
    }
    else if (style >= 1.5f && style < 2.5f)
    {
        float2 g = fract(in.worldPos.xy * 0.06f + in.worldPos.zy * 0.06f);
        float frame = (g.x < 0.14f || g.y < 0.18f) ? 1.0f : 0.0f;
        albedo = mix(params.gBaseColor.rgb, params.gBaseColor.rgb * 0.42f, frame);
    }
    else if (style >= 2.5f)
    {
        float grain = 0.94f + 0.06f * sin(in.worldPos.x * 0.35f) * cos(in.worldPos.z * 0.35f);
        albedo *= grain;
    }

    float ndotl = saturate(dot(N, L));
    float3 H = normalize(L + V);
    float ndoth = saturate(dot(N, H));
    float specPow = mix(96.0f, 12.0f, rough);
    float spec = pow(ndoth, specPow) * mix(0.18f, 1.15f, metal + (1.0f - rough) * 0.5f);

    float3 sunColor = float3(1.18f, 1.05f, 0.88f);
    float3 skyAmb   = mix(float3(0.16f, 0.20f, 0.28f), float3(0.36f, 0.48f, 0.68f), saturate(N.y * 0.5f + 0.5f));
    float3 lit = albedo * (skyAmb + sunColor * ndotl * 0.95f) + sunColor * spec * ndotl;

    float dist = in.viewDepth;
    float fogFactor = saturate(1.0f - exp(-dist * 0.000085f));
    float3 fogColor = float3(0.56f, 0.68f, 0.82f);
    float3 finalColor = mix(lit, fogColor, fogFactor * 0.62f);

    finalColor = finalColor / (finalColor + float3(0.85f));
    finalColor = pow(max(finalColor, float3(0.0f)), float3(1.0f / 2.2f));
    return float4(finalColor, 1.0f);
}
)";

        const char *kBeaconEmissivePSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct BeaconParams
{
    float4 gEmissiveColor;
};

struct PSIn
{
    float4 position [[position]];
    float2 uv;
    float3 worldPos;
    float3 worldNormal;
    float  viewDepth;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant BeaconParams &params [[buffer(0)]])
{
    float3 col = params.gEmissiveColor.rgb * params.gEmissiveColor.a;
    col = col / (col + float3(0.65f));
    col = pow(max(col, float3(0.0f)), float3(1.0f / 2.2f));
    return float4(col, 1.0f);
}
)";

        const char *kMonitorPSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct MonitorParams
{
    float4 gMonitorParams;
};

struct PSIn
{
    float4 position [[position]];
    float2 uv;
    float3 worldPos;
    float3 worldNormal;
    float  viewDepth;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant MonitorParams &params [[buffer(0)]],
    texture2d<float> gFeedTex [[texture(0)]],
    sampler samplergFeedTex [[sampler(0)]])
{
    float2 uv = in.uv;
    if (uv.x < 0.025f || uv.x > 0.975f || uv.y < 0.035f || uv.y > 0.965f)
    {
        return float4(0.09f, 0.11f, 0.15f, 1.0f);
    }

    if (uv.y < 0.11f)
    {
        float3 accent = (params.gMonitorParams.y > 0.5f)
            ? float3(0.12f, 0.85f, 0.48f)
            : float3(0.95f, 0.28f, 0.18f);
        float pulse = 0.82f + 0.18f * step(0.10f, fract(uv.x * 8.0f));
        return float4(accent * pulse, 1.0f);
    }

    float2 feedUV;
    feedUV.x = (uv.x - 0.025f) / 0.95f;
    feedUV.y = (uv.y - 0.11f) / 0.855f;
    if (params.gMonitorParams.x > 0.5f)
    {
        feedUV.y = 1.0f - feedUV.y;
    }

    float3 col = gFeedTex.sample(samplergFeedTex, feedUV).rgb;
    float2 d = fabs(feedUV - float2(0.5f, 0.5f));
    bool cross = ((d.x < 0.0025f && d.y < 0.045f && d.y > 0.012f)
               || (d.y < 0.0040f && d.x < 0.035f && d.x > 0.010f));
    if (cross)
    {
        col = mix(col, float3(1.0f, 1.0f, 0.85f), 0.7f);
    }
    return float4(col, 1.0f);
}
)";

        const char *kSkyboxVSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct Tiny3DSkybox
{
    float4x4 tiny3d_MatrixInvVP;
};

struct tiny3d_CameraParams
{
    float4 tiny3d_CameraWorldPos;
};

struct tiny3d_ProjectionParamsCB
{
    float4 tiny3d_ProjectionParams;
};

struct VSIn
{
    float3 position [[attribute(0)]];
};

struct VSOut
{
    float4 position [[position]];
    float3 direction;
};

vertex VSOut main0(
    VSIn in [[stage_in]],
    constant Tiny3DSkybox &skybox [[buffer(0)]],
    constant tiny3d_CameraParams &camParams [[buffer(1)]],
    constant tiny3d_ProjectionParamsCB &projParams [[buffer(2)]])
{
    VSOut out;
    float farZ = (projParams.tiny3d_ProjectionParams.z > 0.5f) ? 0.0f : 1.0f;
    float2 ndcXY = in.position.xy;
    ndcXY.y *= projParams.tiny3d_ProjectionParams.x;

    float4 world = float4(ndcXY, 0.5f, 1.0f) * skybox.tiny3d_MatrixInvVP;
    out.direction = world.xyz / world.w - camParams.tiny3d_CameraWorldPos.xyz;
    out.position  = float4(ndcXY, farZ, 1.0f);
    return out;
}
)";

        const char *kSkyboxPSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct SkyboxParams
{
    float4 gSunDir;
};

struct PSIn
{
    float4 position [[position]];
    float3 direction;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant SkyboxParams &params [[buffer(0)]])
{
    float3 dir = normalize(in.direction);
    float h = saturate(dir.y);
    float3 zenith  = float3(0.11f, 0.25f, 0.52f);
    float3 horizon = float3(0.62f, 0.74f, 0.88f);
    float3 nadir   = float3(0.14f, 0.20f, 0.30f);

    float3 sky = (dir.y >= 0.0f)
        ? mix(horizon, zenith, pow(h, 0.52f))
        : mix(horizon, nadir, saturate(-dir.y * 4.0f));

    float3 sunDir = normalize(params.gSunDir.xyz);
    float sunDot = saturate(dot(dir, sunDir));
    float sunDisc = smoothstep(0.9992f, 0.9998f, sunDot);
    float sunHalo = pow(sunDot, 24.0f) * 0.45f;
    sky += float3(1.0f, 0.88f, 0.68f) * (sunHalo + sunDisc * 1.4f);

    sky = sky / (sky + float3(0.75f));
    sky = pow(max(sky, float3(0.0f)), float3(1.0f / 2.2f));
    return float4(sky, 1.0f);
}
)";

        const char *kFlatVerifyPSMSL = R"(#include <metal_stdlib>
using namespace metal;

struct FlatParams
{
    float4 gFlatColor;
};

struct PSIn
{
    float4 position [[position]];
    float2 uv;
    float3 worldPos;
    float3 worldNormal;
    float  viewDepth;
};

fragment float4 main0(
    PSIn in [[stage_in]],
    constant FlatParams &params [[buffer(0)]])
{
    return params.gFlatColor;
}
)";

        const char *getShaderName(ReversedZShaderKind kind, bool doubleSided)
        {
            switch (kind)
            {
            case ReversedZShaderKind::kStraitSurface:     return doubleSided ? "RevZ-StraitSurface-2S" : "RevZ-StraitSurface";
            case ReversedZShaderKind::kBeaconEmissive:    return "RevZ-BeaconEmissive";
            case ReversedZShaderKind::kComparisonMonitor: return doubleSided ? "RevZ-CompMonitor-2S" : "RevZ-CompMonitor";
            case ReversedZShaderKind::kAtmosphericSkybox: return "RevZ-AtmosphericSkybox";
            case ReversedZShaderKind::kFlatVerifyFront:   return "RevZ-FlatVerifyFront";
            case ReversedZShaderKind::kFlatVerifyBack:    return "RevZ-FlatVerifyBack";
            default:                                      return "RevZ-Unknown";
            }
        }
    }

    //--------------------------------------------------------------------------

    ShaderPtr createReversedZShader(ReversedZShaderKind kind, bool doubleSided)
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "ReversedZApp : no active renderer, skip shader creation !");
            return nullptr;
        }

        const String &rendererName = renderer->getName();
        const bool isD3D11 = (rendererName == RHIRenderer::DIRECT3D11);
        const bool isGL4 = (rendererName == RHIRenderer::OPENGL4);
        const bool isMetal = (rendererName == RHIRenderer::METAL);
        if (!isD3D11 && !isGL4 && !isMetal)
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "ReversedZApp : renderer [%s] has no embedded shader sources yet, degrading gracefully !",
                rendererName.c_str());
            return nullptr;
        }

        const char *vsCode = nullptr;
        const char *psCode = nullptr;
        if (kind == ReversedZShaderKind::kAtmosphericSkybox)
        {
            vsCode = isMetal ? kSkyboxVSMSL : (isGL4 ? kSkyboxVSGL : kSkyboxVSHLSL);
            psCode = isMetal ? kSkyboxPSMSL : (isGL4 ? kSkyboxPSGL : kSkyboxPSHLSL);
        }
        else
        {
            vsCode = isMetal ? kSceneVSMSL : (isGL4 ? kSceneVSGL : kSceneVSHLSL);
            switch (kind)
            {
            case ReversedZShaderKind::kStraitSurface:     psCode = isMetal ? kStraitSurfacePSMSL  : (isGL4 ? kStraitSurfacePSGL  : kStraitSurfacePSHLSL);  break;
            case ReversedZShaderKind::kBeaconEmissive:    psCode = isMetal ? kBeaconEmissivePSMSL : (isGL4 ? kBeaconEmissivePSGL : kBeaconEmissivePSHLSL); break;
            case ReversedZShaderKind::kComparisonMonitor: psCode = isMetal ? kMonitorPSMSL        : (isGL4 ? kMonitorPSGL        : kMonitorPSHLSL);        break;
            case ReversedZShaderKind::kFlatVerifyFront:
            case ReversedZShaderKind::kFlatVerifyBack:    psCode = isMetal ? kFlatVerifyPSMSL     : (isGL4 ? kFlatVerifyPSGL     : kFlatVerifyPSHLSL);     break;
            default:                                      break;
            }
        }

        if (vsCode == nullptr || psCode == nullptr)
        {
            return nullptr;
        }

        const SHADER_LANGUAGE lang = renderer->getShadingLanguage();
        const char *shaderName = getShaderName(kind, doubleSided);

        auto buildPass = [&](const char *passName, const char *lightMode,
            const char *vSrc, const char *pSrc, const RenderStatePtr &rs) -> PassPtr
        {
            ShaderKeyword vkw;
            vkw.addKeyword("");
            vkw.generate();
            ShaderKeyword pkw(vkw);

            ShaderVariantPtr vs = ShaderVariant::create(std::move(vkw), vSrc, std::strlen(vSrc));
            vs->setShaderStage(SHADER_STAGE::kVertex);
            vs->setLanguage(lang);

            ShaderVariantPtr ps = ShaderVariant::create(std::move(pkw), pSrc, std::strlen(pSrc));
            ps->setShaderStage(SHADER_STAGE::kPixel);
            ps->setLanguage(lang);

            PassPtr pass = Pass::create(passName);
            pass->addTag(ShaderLab::kBuiltinTagLightMode, lightMode);
            if (T3D_FAILED(pass->addShaderVariant(vs->getShaderKeyword(), vs))
                || T3D_FAILED(pass->addShaderVariant(ps->getShaderKeyword(), ps)))
            {
                return nullptr;
            }
            pass->setRenderState(rs);
            return pass;
        };

        RenderStatePtr forwardRS = RenderState::create();
        forwardRS->setBlendDesc(BlendDesc());

        DepthStencilDesc dsDesc;
        if (kind == ReversedZShaderKind::kAtmosphericSkybox)
        {
            dsDesc.DepthTestEnable = true;
            dsDesc.DepthWriteEnable = false;
            dsDesc.DepthFunc = CompareFunction::kLessEqual; // 管线在 Reversed-Z 下自动翻转为 kGreaterEqual
        }
        else
        {
            dsDesc.DepthTestEnable = true;
            dsDesc.DepthWriteEnable = true;
            dsDesc.DepthFunc = (kind == ReversedZShaderKind::kFlatVerifyFront || kind == ReversedZShaderKind::kFlatVerifyBack)
                ? CompareFunction::kLessEqual
                : CompareFunction::kLess;      // 管线在 Reversed-Z 下自动翻转为 kGreater / kGreaterEqual
        }
        forwardRS->setDepthStencilDesc(dsDesc);

        RasterizerDesc rasterDesc;
        rasterDesc.CullMode = (doubleSided || kind == ReversedZShaderKind::kAtmosphericSkybox
                || kind == ReversedZShaderKind::kFlatVerifyFront || kind == ReversedZShaderKind::kFlatVerifyBack)
            ? CullingMode::kNone : CullingMode::kBack;
        forwardRS->setRasterizerDesc(rasterDesc);

        PassPtr forwardPass = buildPass("ForwardBase", ShaderLab::kBuiltinLightModeForwardBaseStr,
            vsCode, psCode, forwardRS);
        if (forwardPass == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "ReversedZApp : failed to build ForwardBase pass for [%s] !", shaderName);
            return nullptr;
        }

        TechniquePtr tech = Technique::create(String(shaderName) + "-Tech");
        tech->addPass(forwardPass);

        // 为主地表添加 ShadowCaster Pass，验证方向光 Standard-Z 阴影与 Reversed-Z 主相机共存
        if (kind == ReversedZShaderKind::kStraitSurface)
        {
            RenderStatePtr shadowRS = RenderState::create();
            shadowRS->setBlendDesc(BlendDesc());
            DepthStencilDesc shadowDS;
            shadowDS.DepthTestEnable = true;
            shadowDS.DepthWriteEnable = true;
            shadowDS.DepthFunc = CompareFunction::kLessEqual;
            shadowRS->setDepthStencilDesc(shadowDS);
            RasterizerDesc shadowRaster;
            shadowRaster.CullMode = CullingMode::kBack;
            shadowRS->setRasterizerDesc(shadowRaster);

            PassPtr shadowPass = buildPass("ShadowCaster", ShaderLab::kBuiltinLightModeShadowCasterStr,
                isMetal ? kShadowVSMSL : (isGL4 ? kShadowVSGL : kShadowVSHLSL),
                isMetal ? kShadowPSMSL : (isGL4 ? kShadowPSGL : kShadowPSHLSL),
                shadowRS);
            if (shadowPass != nullptr)
            {
                tech->addPass(shadowPass);
            }
        }

        const char *queueStr = ShaderLab::kBuiltinQueueGeometryStr;
        if (kind == ReversedZShaderKind::kAtmosphericSkybox)
        {
            queueStr = ShaderLab::kBuiltinQueueBkgndStr;
        }
        else if (kind == ReversedZShaderKind::kFlatVerifyBack)
        {
            queueStr = ShaderLab::kBuiltinQueueAlphaTestStr;
        }
        tech->addTag(ShaderLab::kBuiltinTagQueue, queueStr);

        ShaderPtr shader = T3D_SHADER_MGR.createShader(shaderName);
        if (shader == nullptr)
        {
            return nullptr;
        }
        shader->addTechnique(tech);
        return shader;
    }
}
