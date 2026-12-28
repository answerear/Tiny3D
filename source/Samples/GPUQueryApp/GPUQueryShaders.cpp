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

#include "GPUQueryShaders.h"

#include <cstring>

#define LOG_TAG_APP "APP"

namespace Tiny3D
{
    namespace
    {
        // =====================================================================
        // Direct3D 11 HLSL
        // =====================================================================
        const char *kSolidVSHLSL = R"(
cbuffer type_GPUQueryCB : register(b0)
{
    float4 GPUQueryCB_tint;
    float4 GPUQueryCB_params; // x=workIters, y=time, z=offsetX, w=offsetY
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
    o.position = float4(input.position.x + GPUQueryCB_params.z,
                        input.position.y + GPUQueryCB_params.w,
                        input.position.z, 1.0f);
    o.uv = input.uv;
    o.color = input.color * GPUQueryCB_tint;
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

        const char *kWorkloadPSHLSL = R"(
cbuffer type_GPUQueryCB : register(b0)
{
    float4 GPUQueryCB_tint;
    float4 GPUQueryCB_params; // x=workIters, y=time, z=0, w=0
};
struct VSOut
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float4 color    : COLOR0;
};
float4 main(VSOut input) : SV_TARGET
{
    int iters = (int)max(GPUQueryCB_params.x, 1.0f);
    float acc = 0.0f;
    float2 p = input.uv * 6.2831853f + float2(GPUQueryCB_params.y, GPUQueryCB_params.y * 0.7f);
    [loop]
    for (int i = 0; i < iters; ++i)
    {
        float fi = (float)i * 0.071f;
        acc += sin(p.x + fi) * cos(p.y - fi) + sin(acc * 0.35f + fi);
    }
    float wave = 0.5f + 0.5f * sin(acc * 0.1f);
    return float4(input.color.rgb * (0.65f + 0.35f * wave), 1.0f);
}
)";

        // =====================================================================
        // OpenGL 4 (GLSL 430 core)
        // =====================================================================
        const char *kSolidVSGL4 = R"(#version 430 core
layout(std140, binding = 0) uniform GPUQueryCB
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
    gl_Position = vec4(inPosition.x + params.z, inPosition.y + params.w, inPosition.z, 1.0);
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

        const char *kWorkloadPSGL4 = R"(#version 430 core
layout(std140, binding = 0) uniform GPUQueryCB
{
    vec4 tint;
    vec4 params;
};
in vec2 vUV;
in vec4 vColor;
out vec4 fragColor;
void main()
{
    int iters = max(int(params.x), 1);
    float acc = 0.0;
    vec2 p = vUV * 6.2831853 + vec2(params.y, params.y * 0.7);
    for (int i = 0; i < iters; ++i)
    {
        float fi = float(i) * 0.071;
        acc += sin(p.x + fi) * cos(p.y - fi) + sin(acc * 0.35 + fi);
    }
    float wave = 0.5 + 0.5 * sin(acc * 0.1);
    fragColor = vec4(vColor.rgb * (0.65 + 0.35 * wave), 1.0);
}
)";

        // =====================================================================
        // OpenGL ES 3.0 (ESSL 300 es)
        // =====================================================================
        const char *kSolidVSGLES3 = R"(#version 300 es
precision highp float;
layout(std140) uniform GPUQueryCB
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
    gl_Position = vec4(inPosition.x + params.z, inPosition.y + params.w, inPosition.z, 1.0);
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

        const char *kWorkloadPSGLES3 = R"(#version 300 es
precision highp float;
layout(std140) uniform GPUQueryCB
{
    vec4 tint;
    vec4 params;
};
in vec2 vUV;
in vec4 vColor;
out vec4 fragColor;
void main()
{
    int iters = max(int(params.x), 1);
    float acc = 0.0;
    vec2 p = vUV * 6.2831853 + vec2(params.y, params.y * 0.7);
    for (int i = 0; i < iters; ++i)
    {
        float fi = float(i) * 0.071;
        acc += sin(p.x + fi) * cos(p.y - fi) + sin(acc * 0.35 + fi);
    }
    float wave = 0.5 + 0.5 * sin(acc * 0.1);
    fragColor = vec4(vColor.rgb * (0.65 + 0.35 * wave), 1.0);
}
)";

        // =====================================================================
        // Metal Shading Language (MSL)
        // =====================================================================
        const char *kSolidVSMSL = R"(
#include <metal_stdlib>
using namespace metal;
struct QueryCB { float4 tint; float4 params; };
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
vertex VSOut main0(VSIn in [[stage_in]], constant QueryCB& cb [[buffer(0)]]) {
    VSOut o;
    o.position = float4(in.position.x + cb.params.z,
                        in.position.y + cb.params.w,
                        in.position.z, 1.0);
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
                      sampler sampleruTex [[sampler(0)]]) {
    return uTex.sample(sampleruTex, in.uv);
}
)";

        const char *kWorkloadPSMSL = R"(
#include <metal_stdlib>
using namespace metal;
struct QueryCB { float4 tint; float4 params; };
struct VSOut {
    float4 position [[position]];
    float2 uv;
    float4 color;
};
fragment float4 main0(VSOut in [[stage_in]], constant QueryCB& cb [[buffer(0)]]) {
    int iters = max((int)cb.params.x, 1);
    float acc = 0.0;
    float2 p = in.uv * 6.2831853 + float2(cb.params.y, cb.params.y * 0.7);
    for (int i = 0; i < iters; ++i) {
        float fi = (float)i * 0.071;
        acc += sin(p.x + fi) * cos(p.y - fi) + sin(acc * 0.35 + fi);
    }
    float wave = 0.5 + 0.5 * sin(acc * 0.1);
    return float4(in.color.rgb * (0.65 + 0.35 * wave), 1.0);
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

    bool createGPUQueryShaders(GPUQueryShaderSet &outSet)
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "GPUQueryApp: no active RHI renderer !");
            return false;
        }

        const String &name = renderer->getName();
        const SHADER_LANGUAGE lang = renderer->getShadingLanguage();

        const char *solidVS = nullptr;
        const char *solidPS = nullptr;
        const char *samplePS = nullptr;
        const char *workPS = nullptr;

        if (name == RHIRenderer::DIRECT3D11)
        {
            solidVS = kSolidVSHLSL;
            solidPS = kSolidPSHLSL;
            samplePS = kSample2DPSHLSL;
            workPS = kWorkloadPSHLSL;
        }
        else if (name == RHIRenderer::OPENGL4)
        {
            solidVS = kSolidVSGL4;
            solidPS = kSolidPSGL4;
            samplePS = kSample2DPSGL4;
            workPS = kWorkloadPSGL4;
        }
        else if (name == RHIRenderer::OPENGLES3)
        {
            solidVS = kSolidVSGLES3;
            solidPS = kSolidPSGLES3;
            samplePS = kSample2DPSGLES3;
            workPS = kWorkloadPSGLES3;
        }
        else if (name == RHIRenderer::METAL)
        {
            solidVS = kSolidVSMSL;
            solidPS = kSolidPSMSL;
            samplePS = kSample2DPSMSL;
            workPS = kWorkloadPSMSL;
        }
        else
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "GPUQueryApp: renderer [%s] has no embedded shader sources yet.", name.c_str());
            return false;
        }

        outSet.solidVS = compileStage(SHADER_STAGE::kVertex, lang, solidVS);
        outSet.solidPS = compileStage(SHADER_STAGE::kPixel, lang, solidPS);
        outSet.sample2DPS = compileStage(SHADER_STAGE::kPixel, lang, samplePS);
        outSet.workloadPS = compileStage(SHADER_STAGE::kPixel, lang, workPS);

        if (outSet.solidVS == nullptr || outSet.solidPS == nullptr
            || outSet.sample2DPS == nullptr || outSet.workloadPS == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP,
                "GPUQueryApp: failed to compile shaders for renderer [%s] !", name.c_str());
            outSet = {};
            return false;
        }

        return true;
    }
}
