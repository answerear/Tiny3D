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

#include "ResizeWindowShaders.h"

#include <cstring>

#define LOG_TAG_APP "APP"

namespace Tiny3D
{
    namespace
    {
        // =====================================================================
        // Direct3D 11 HLSL（遵循 D3D11 反射的 type_<Block> / <Block>_<member> 约定）
        // =====================================================================
        const char *kSolidVSHLSL = R"(
cbuffer type_ResizeDemoCB : register(b0)
{
    float4 ResizeDemoCB_tint;
    float4 ResizeDemoCB_params;
};
struct VSIn
{
    float3 position : POSITION;
    float2 uv       : TEXCOORD0;
    float4 color    : COLOR0;
};
struct VSOut
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float4 color    : COLOR0;
};
VSOut main(VSIn input)
{
    VSOut o;
    o.position = float4(input.position, 1.0f);
    o.uv = input.uv;
    o.color = input.color * ResizeDemoCB_tint;
    return o;
}
)";

        const char *kSpinVSHLSL = R"(
cbuffer type_ResizeDemoCB : register(b0)
{
    float4 ResizeDemoCB_tint;
    float4 ResizeDemoCB_params; // x=angle, y=aspect, z=offsetX, w=offsetY
};
struct VSIn
{
    float3 position : POSITION;
    float2 uv       : TEXCOORD0;
    float4 color    : COLOR0;
};
struct VSOut
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float4 color    : COLOR0;
};
VSOut main(VSIn input)
{
    float c = cos(ResizeDemoCB_params.x);
    float s = sin(ResizeDemoCB_params.x);
    float2 p = float2(
        input.position.x * c - input.position.y * s,
        input.position.x * s + input.position.y * c);
    p.x /= max(ResizeDemoCB_params.y, 0.25f);
    p.x += ResizeDemoCB_params.z;
    p.y += ResizeDemoCB_params.w;
    VSOut o;
    o.position = float4(p.x, p.y, input.position.z, 1.0f);
    o.uv = input.uv;
    o.color = input.color * ResizeDemoCB_tint;
    return o;
}
)";

        const char *kSolidPSHLSL = R"(
struct VSOut
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float4 color    : COLOR0;
};
float4 main(VSOut input) : SV_TARGET
{
    return input.color;
}
)";

        const char *kSample2DPSHLSL = R"(
Texture2D<float4> uTex : register(t0);
SamplerState sampleruTex : register(s0);
struct VSOut
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float4 color    : COLOR0;
};
float4 main(VSOut input) : SV_TARGET
{
    return uTex.Sample(sampleruTex, input.uv);
}
)";

        // =====================================================================
        // OpenGL 4 (GLSL 430 core)
        // =====================================================================
        const char *kSolidVSGL4 = R"(#version 430 core
layout(std140, binding = 0) uniform ResizeDemoCB
{
    vec4 tint;
    vec4 params;
};
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec2 inUV;
layout(location = 2) in vec4 inColor;
out vec2 vUV;
out vec4 vColor;
void main()
{
    gl_Position = vec4(inPosition, 1.0);
    vUV = inUV;
    vColor = inColor * tint;
}
)";

        const char *kSpinVSGL4 = R"(#version 430 core
layout(std140, binding = 0) uniform ResizeDemoCB
{
    vec4 tint;
    vec4 params;
};
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec2 inUV;
layout(location = 2) in vec4 inColor;
out vec2 vUV;
out vec4 vColor;
void main()
{
    float c = cos(params.x);
    float s = sin(params.x);
    vec2 p = vec2(
        inPosition.x * c - inPosition.y * s,
        inPosition.x * s + inPosition.y * c);
    p.x /= max(params.y, 0.25);
    p.x += params.z;
    p.y += params.w;
    gl_Position = vec4(p.x, p.y, inPosition.z, 1.0);
    vUV = inUV;
    vColor = inColor * tint;
}
)";

        const char *kSolidPSGL4 = R"(#version 430 core
in vec2 vUV;
in vec4 vColor;
out vec4 fragColor;
void main()
{
    fragColor = vColor;
}
)";

        const char *kSample2DPSGL4 = R"(#version 430 core
layout(binding = 0) uniform sampler2D uTex;
in vec2 vUV;
in vec4 vColor;
out vec4 fragColor;
void main()
{
    fragColor = texture(uTex, vec2(vUV.x, 1.0 - vUV.y));
}
)";

        // =====================================================================
        // OpenGL ES 3.0 (ESSL 300 es, `#version` 必须顶格第一字符)
        // =====================================================================
        const char *kSolidVSGLES3 = R"(#version 300 es
precision highp float;
layout(std140) uniform ResizeDemoCB
{
    vec4 tint;
    vec4 params;
};
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec2 inUV;
layout(location = 2) in vec4 inColor;
out vec2 vUV;
out vec4 vColor;
void main()
{
    gl_Position = vec4(inPosition, 1.0);
    vUV = inUV;
    vColor = inColor * tint;
}
)";

        const char *kSpinVSGLES3 = R"(#version 300 es
precision highp float;
layout(std140) uniform ResizeDemoCB
{
    vec4 tint;
    vec4 params;
};
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec2 inUV;
layout(location = 2) in vec4 inColor;
out vec2 vUV;
out vec4 vColor;
void main()
{
    float c = cos(params.x);
    float s = sin(params.x);
    vec2 p = vec2(
        inPosition.x * c - inPosition.y * s,
        inPosition.x * s + inPosition.y * c);
    p.x /= max(params.y, 0.25);
    p.x += params.z;
    p.y += params.w;
    gl_Position = vec4(p.x, p.y, inPosition.z, 1.0);
    vUV = inUV;
    vColor = inColor * tint;
}
)";

        const char *kSolidPSGLES3 = R"(#version 300 es
precision highp float;
in vec2 vUV;
in vec4 vColor;
out vec4 fragColor;
void main()
{
    fragColor = vColor;
}
)";

        const char *kSample2DPSGLES3 = R"(#version 300 es
precision highp float;
uniform sampler2D uTex;
in vec2 vUV;
in vec4 vColor;
out vec4 fragColor;
void main()
{
    fragColor = texture(uTex, vec2(vUV.x, 1.0 - vUV.y));
}
)";

        // =====================================================================
        // Metal Shading Language (MSL)
        // =====================================================================
        const char *kSolidVSMSL = R"(
#include <metal_stdlib>
using namespace metal;
struct DemoCB { float4 tint; float4 params; };
struct VSIn {
    float3 position [[attribute(0)]];
    float2 uv       [[attribute(1)]];
    float4 color    [[attribute(2)]];
};
struct VSOut {
    float4 position [[position]];
    float2 uv;
    float4 color;
};
vertex VSOut main0(VSIn in [[stage_in]], constant DemoCB& cb [[buffer(0)]]) {
    VSOut o;
    o.position = float4(in.position, 1.0);
    o.uv = in.uv;
    o.color = in.color * cb.tint;
    return o;
}
)";

        const char *kSpinVSMSL = R"(
#include <metal_stdlib>
using namespace metal;
struct DemoCB { float4 tint; float4 params; };
struct VSIn {
    float3 position [[attribute(0)]];
    float2 uv       [[attribute(1)]];
    float4 color    [[attribute(2)]];
};
struct VSOut {
    float4 position [[position]];
    float2 uv;
    float4 color;
};
vertex VSOut main0(VSIn in [[stage_in]], constant DemoCB& cb [[buffer(0)]]) {
    float c = cos(cb.params.x);
    float s = sin(cb.params.x);
    float2 p = float2(
        in.position.x * c - in.position.y * s,
        in.position.x * s + in.position.y * c);
    p.x /= max(cb.params.y, 0.25);
    p.x += cb.params.z;
    p.y += cb.params.w;
    VSOut o;
    o.position = float4(p.x, p.y, in.position.z, 1.0);
    o.uv = in.uv;
    o.color = in.color * cb.tint;
    return o;
}
)";

        const char *kSolidPSMSL = R"(
#include <metal_stdlib>
using namespace metal;
struct VSOut {
    float4 position [[position]];
    float2 uv;
    float4 color;
};
fragment float4 main0(VSOut in [[stage_in]]) {
    return in.color;
}
)";

        const char *kSample2DPSMSL = R"(
#include <metal_stdlib>
using namespace metal;
struct VSOut {
    float4 position [[position]];
    float2 uv;
    float4 color;
};
fragment float4 main0(VSOut in [[stage_in]],
                      texture2d<float> uTex [[texture(0)]],
                      sampler uSamp [[sampler(0)]]) {
    return uTex.sample(uSamp, in.uv);
}
)";

        ShaderVariantPtr compileStage(SHADER_STAGE stage, SHADER_LANGUAGE lang, const char *code)
        {
            if (code == nullptr)
            {
                return nullptr;
            }
            ShaderKeyword kw;
            kw.addKeyword("");
            kw.generate();
            ShaderVariantPtr var = ShaderVariant::create(std::move(kw), code, std::strlen(code));
            if (var == nullptr)
            {
                return nullptr;
            }
            var->setShaderStage(stage);
            var->setLanguage(lang);
            if (T3D_FAILED(var->reflect()) || T3D_FAILED(var->compile()))
            {
                return nullptr;
            }
            return var;
        }
    }

    bool createResizeWindowShaders(ResizeWindowShaderSet &outSet)
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "ResizeWindowApp: no active RHI renderer !");
            return false;
        }

        const String &name = renderer->getName();
        const SHADER_LANGUAGE lang = renderer->getShadingLanguage();

        const char *solidVS = nullptr;
        const char *spinVS = nullptr;
        const char *solidPS = nullptr;
        const char *samplePS = nullptr;

        if (name == RHIRenderer::DIRECT3D11)
        {
            solidVS = kSolidVSHLSL;
            spinVS = kSpinVSHLSL;
            solidPS = kSolidPSHLSL;
            samplePS = kSample2DPSHLSL;
        }
        else if (name == RHIRenderer::OPENGL4)
        {
            solidVS = kSolidVSGL4;
            spinVS = kSpinVSGL4;
            solidPS = kSolidPSGL4;
            samplePS = kSample2DPSGL4;
        }
        else if (name == RHIRenderer::OPENGLES3)
        {
            solidVS = kSolidVSGLES3;
            spinVS = kSpinVSGLES3;
            solidPS = kSolidPSGLES3;
            samplePS = kSample2DPSGLES3;
        }
        else if (name == RHIRenderer::METAL)
        {
            solidVS = kSolidVSMSL;
            spinVS = kSpinVSMSL;
            solidPS = kSolidPSMSL;
            samplePS = kSample2DPSMSL;
        }
        else
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "ResizeWindowApp: renderer [%s] has no embedded shader sources yet.", name.c_str());
            return false;
        }

        outSet.solidVS = compileStage(SHADER_STAGE::kVertex, lang, solidVS);
        outSet.spinVS = compileStage(SHADER_STAGE::kVertex, lang, spinVS);
        outSet.solidPS = compileStage(SHADER_STAGE::kPixel, lang, solidPS);
        outSet.sample2DPS = compileStage(SHADER_STAGE::kPixel, lang, samplePS);

        if (outSet.solidVS == nullptr || outSet.spinVS == nullptr
            || outSet.solidPS == nullptr || outSet.sample2DPS == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP,
                "ResizeWindowApp: failed to compile shaders for renderer [%s] !", name.c_str());
            outSet = {};
            return false;
        }

        return true;
    }
}
