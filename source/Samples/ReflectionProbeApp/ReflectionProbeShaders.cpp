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

#include "ReflectionProbeShaders.h"

#include "../Common/SampleShaderSource.h"

#if defined(T3D_OS_WINDOWS)
#include "Generated/ReflectionProbeShaders_hlsl.h"
#include "Generated/ReflectionProbeShaders_gl4.h"
#elif defined(T3D_OS_LINUX)
#include "Generated/ReflectionProbeShaders_gl4.h"
#elif defined(T3D_OS_OSX)
#include "Generated/ReflectionProbeShaders_msl_osx.h"
#elif defined(T3D_OS_IOS)
#include "Generated/ReflectionProbeShaders_msl_ios.h"
#endif

#define LOG_TAG_APP     "APP"

namespace Tiny3D
{
    namespace
    {
        const char *getShaderName(ReflectionProbeShaderKind kind, bool doubleSided)
        {
            switch (kind)
            {
            case ReflectionProbeShaderKind::kShowroomSurface:
                return doubleSided ? "ReflProbe-Showroom-2S" : "ReflProbe-Showroom";
            case ReflectionProbeShaderKind::kReflectiveExhibit:
                return doubleSided ? "ReflProbe-Exhibit-2S" : "ReflProbe-Exhibit";
            case ReflectionProbeShaderKind::kReflectiveFallback:
                return doubleSided ? "ReflProbe-Fallback-2S" : "ReflProbe-Fallback";
            default:
                return "ReflProbe-Unknown";
            }
        }

        SampleShaderSourceSet makeCommonVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ReflectionProbeApp";
            set.shaderId   = "reflection_probe_common_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_COMMON_VS);
            set.glsl = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_COMMON_VS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_COMMON_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_COMMON_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_COMMON_VS_MSL_IOS);
#endif
            return set;
        }

        bool makePSSourceSet(ReflectionProbeShaderKind kind, SampleShaderSourceSet &outSet)
        {
            outSet = SampleShaderSourceSet {};
            outSet.sampleName = "ReflectionProbeApp";
            outSet.stage      = SHADER_STAGE::kPixel;

            switch (kind)
            {
            case ReflectionProbeShaderKind::kShowroomSurface:
                outSet.shaderId = "reflection_probe_showroom_ps";
#if defined(T3D_OS_WINDOWS)
                outSet.hlsl = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_SHOWROOM_PS);
                outSet.glsl = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_SHOWROOM_PS_GL);
#elif defined(T3D_OS_LINUX)
                outSet.glsl = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_SHOWROOM_PS_GL);
#elif defined(T3D_OS_OSX)
                outSet.mslMacOS = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_SHOWROOM_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
                outSet.mslIOS = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_SHOWROOM_PS_MSL_IOS);
#endif
                return true;

            case ReflectionProbeShaderKind::kReflectiveExhibit:
                outSet.shaderId = "reflection_probe_exhibit_ps";
#if defined(T3D_OS_WINDOWS)
                outSet.hlsl = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_EXHIBIT_PS);
                outSet.glsl = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_EXHIBIT_PS_GL);
#elif defined(T3D_OS_LINUX)
                outSet.glsl = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_EXHIBIT_PS_GL);
#elif defined(T3D_OS_OSX)
                outSet.mslMacOS = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_EXHIBIT_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
                outSet.mslIOS = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_EXHIBIT_PS_MSL_IOS);
#endif
                return true;

            case ReflectionProbeShaderKind::kReflectiveFallback:
                outSet.shaderId = "reflection_probe_fallback_ps";
#if defined(T3D_OS_WINDOWS)
                outSet.hlsl = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_FALLBACK_PS);
                outSet.glsl = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_FALLBACK_PS_GL);
#elif defined(T3D_OS_LINUX)
                outSet.glsl = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_FALLBACK_PS_GL);
#elif defined(T3D_OS_OSX)
                outSet.mslMacOS = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_FALLBACK_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
                outSet.mslIOS = makeTextShaderBlob(ReflectionProbeGenerated::REFLECTION_PROBE_FALLBACK_PS_MSL_IOS);
#endif
                return true;

            default:
                return false;
            }
        }
    }

    //--------------------------------------------------------------------------

    ShaderPtr createReflectionProbeShader(ReflectionProbeShaderKind kind, bool doubleSided)
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "ReflectionProbeApp : no active renderer, skip shader creation !");
            return nullptr;
        }

        SampleShaderSourceSet psSet {};
        if (!makePSSourceSet(kind, psSet))
        {
            return nullptr;
        }

        ShaderVariantPtr vs = createSampleShaderVariant(makeCommonVSSourceSet());
        ShaderVariantPtr ps = createSampleShaderVariant(psSet);
        if (vs == nullptr || ps == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "ReflectionProbeApp : shader [%s] unavailable on [%s], degrading gracefully !",
                getShaderName(kind, doubleSided), renderer->getName().c_str());
            return nullptr;
        }

        RenderStatePtr renderState = RenderState::create();
        renderState->setBlendDesc(BlendDesc());
        renderState->setDepthStencilDesc(DepthStencilDesc());

        RasterizerDesc rasterDesc;
        rasterDesc.CullMode = doubleSided ? CullingMode::kNone : CullingMode::kBack;
        renderState->setRasterizerDesc(rasterDesc);

        const char *shaderName = getShaderName(kind, doubleSided);
        PassPtr pass = Pass::create("ForwardBase");
        pass->addTag(ShaderLab::kBuiltinTagLightMode, ShaderLab::kBuiltinLightModeForwardBaseStr);
        if (T3D_FAILED(pass->addShaderVariant(vs->getShaderKeyword(), vs)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "ReflectionProbeApp : failed to add VS for [%s] !", shaderName);
            return nullptr;
        }
        if (T3D_FAILED(pass->addShaderVariant(ps->getShaderKeyword(), ps)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "ReflectionProbeApp : failed to add PS for [%s] !", shaderName);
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
