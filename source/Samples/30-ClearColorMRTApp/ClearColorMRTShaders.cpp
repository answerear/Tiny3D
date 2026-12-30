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

#include "../Common/SampleShaderSource.h"

#if defined(T3D_OS_WINDOWS)
#include "Generated/ClearColorMRTShaders_hlsl.h"
#include "Generated/ClearColorMRTShaders_gl4.h"
#elif defined(T3D_OS_LINUX)
#include "Generated/ClearColorMRTShaders_gl4.h"
#elif defined(T3D_OS_OSX)
#include "Generated/ClearColorMRTShaders_msl_osx.h"
#elif defined(T3D_OS_IOS)
#include "Generated/ClearColorMRTShaders_msl_ios.h"
#endif


#define LOG_TAG_APP     "APP"

namespace Tiny3D
{
    namespace
    {
        SampleShaderSourceSet makeCommonVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ClearColorMRTApp";
            set.shaderId   = "clear_mrt_common_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_COMMON_VS);
            set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_COMMON_VS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_COMMON_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_COMMON_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_COMMON_VS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeFullscreenVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ClearColorMRTApp";
            set.shaderId   = "clear_mrt_fullscreen_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_FULLSCREEN_VS);
            set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_FULLSCREEN_VS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_FULLSCREEN_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_FULLSCREEN_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_FULLSCREEN_VS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeOpaquePSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ClearColorMRTApp";
            set.shaderId   = "clear_mrt_opaque_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_OPAQUE_PS);
            set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_OPAQUE_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_OPAQUE_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_OPAQUE_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_OPAQUE_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeWboitAccumPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ClearColorMRTApp";
            set.shaderId   = "clear_mrt_wboit_accum_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_WBOIT_ACCUM_PS);
            set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_WBOIT_ACCUM_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_WBOIT_ACCUM_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_WBOIT_ACCUM_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_WBOIT_ACCUM_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeWboitResolvePSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ClearColorMRTApp";
            set.shaderId   = "clear_mrt_wboit_resolve_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_WBOIT_RESOLVE_PS);
            set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_WBOIT_RESOLVE_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_WBOIT_RESOLVE_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_WBOIT_RESOLVE_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_WBOIT_RESOLVE_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeStainedWindowPSSourceSet(bool dualSource)
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ClearColorMRTApp";
            set.shaderId   = dualSource ? "clear_mrt_stained_window_ps[dual]" : "clear_mrt_stained_window_ps[fallback]";
            set.stage      = SHADER_STAGE::kPixel;
            if (dualSource)
            {
#if defined(T3D_OS_WINDOWS)
                set.hlsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_STAINED_WINDOW_PS_DUAL);
                set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_STAINED_WINDOW_PS_DUAL_GL);
#elif defined(T3D_OS_LINUX)
                set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_STAINED_WINDOW_PS_DUAL_GL);
#elif defined(T3D_OS_OSX)
                set.mslMacOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_STAINED_WINDOW_PS_DUAL_MSL_OSX);
#elif defined(T3D_OS_IOS)
                set.mslIOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_STAINED_WINDOW_PS_DUAL_MSL_IOS);
#endif
            }
            else
            {
#if defined(T3D_OS_WINDOWS)
                set.hlsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_STAINED_WINDOW_PS_FALLBACK);
                set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_STAINED_WINDOW_PS_FALLBACK_GL);
#elif defined(T3D_OS_LINUX)
                set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_STAINED_WINDOW_PS_FALLBACK_GL);
#elif defined(T3D_OS_OSX)
                set.mslMacOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_STAINED_WINDOW_PS_FALLBACK_MSL_OSX);
#elif defined(T3D_OS_IOS)
                set.mslIOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_STAINED_WINDOW_PS_FALLBACK_MSL_IOS);
#endif
            }
            return set;
        }

        SampleShaderSourceSet makeCaseGlassPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ClearColorMRTApp";
            set.shaderId   = "clear_mrt_case_glass_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_CASE_GLASS_PS);
            set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_CASE_GLASS_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_CASE_GLASS_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_CASE_GLASS_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_CASE_GLASS_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makePresentPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ClearColorMRTApp";
            set.shaderId   = "clear_mrt_present_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_PRESENT_PS);
            set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_PRESENT_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_PRESENT_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_PRESENT_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ClearColorMRTGenerated::CLEAR_MRT_PRESENT_PS_MSL_IOS);
#endif
            return set;
        }

        PassPtr buildPass(const String &passName, const String &lightMode,
            const SampleShaderSourceSet &vsSources,
            const SampleShaderSourceSet &psSources,
            const BlendDesc &blendDesc, const DepthStencilDesc &depthDesc,
            const RasterizerDesc &rasterDesc)
        {
            RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
            if (renderer == nullptr)
            {
                return nullptr;
            }

            ShaderVariantPtr vs = createSampleShaderVariant(vsSources);
            ShaderVariantPtr ps = createSampleShaderVariant(psSources);
            if (vs == nullptr || ps == nullptr)
            {
                T3D_LOG_WARNING(LOG_TAG_APP,
                    "ClearColorMRT : shader [%s/%s] unavailable on [%s], degrading gracefully.",
                    vsSources.shaderId != nullptr ? vsSources.shaderId : "",
                    psSources.shaderId != nullptr ? psSources.shaderId : "",
                    renderer->getName().c_str());
                return nullptr;
            }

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
    }

    //--------------------------------------------------------------------------

    ShaderPtr createClearMRTBarOpaqueShader()
    {
        BlendDesc blend;
        DepthStencilDesc depth;
        RasterizerDesc raster;
        raster.CullMode = CullingMode::kNone;

        PassPtr pass = buildPass("ForwardBase", ShaderLab::kBuiltinLightModeForwardBaseStr,
            makeCommonVSSourceSet(), makeOpaquePSSourceSet(), blend, depth, raster);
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
            makeCommonVSSourceSet(), makeWboitAccumPSSourceSet(), blend, depth, raster);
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
            makeFullscreenVSSourceSet(), makeWboitResolvePSSourceSet(), blend, depth, raster);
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
            makeCommonVSSourceSet(), makeStainedWindowPSSourceSet(dualSource), blend, depth, raster);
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
            makeCommonVSSourceSet(), makeCaseGlassPSSourceSet(), blend, depth, raster);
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
        BlendDesc blend;
        DepthStencilDesc depth;
        depth.DepthTestEnable = false;
        depth.DepthWriteEnable = false;
        RasterizerDesc raster;
        raster.CullMode = CullingMode::kNone;

        PassPtr pass = buildPass("ForwardBase", ShaderLab::kBuiltinLightModeForwardBaseStr,
            makeFullscreenVSSourceSet(), makePresentPSSourceSet(), blend, depth, raster);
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
