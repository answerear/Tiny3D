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

#include "../Common/SampleShaderSource.h"

#if defined(T3D_OS_WINDOWS)
#include "Generated/OITShaders_hlsl.h"
#include "Generated/OITShaders_gl4.h"
#elif defined(T3D_OS_LINUX)
#include "Generated/OITShaders_gl4.h"
#endif

#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    namespace
    {
        SampleShaderSourceSet makeCommonVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "OITApp";
            set.shaderId   = "oit_common_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(OITGenerated::OIT_COMMON_VS);
            set.glsl = makeTextShaderBlob(OITGenerated::OIT_COMMON_VS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(OITGenerated::OIT_COMMON_VS_GL);
#endif
            return set;
        }

        SampleShaderSourceSet makeOpaquePSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "OITApp";
            set.shaderId   = "oit_opaque_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(OITGenerated::OIT_OPAQUE_PS);
            set.glsl = makeTextShaderBlob(OITGenerated::OIT_OPAQUE_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(OITGenerated::OIT_OPAQUE_PS_GL);
#endif
            return set;
        }

        SampleShaderSourceSet makeStainedWindowPSSourceSet(bool dualSource)
        {
            SampleShaderSourceSet set {};
            set.sampleName = "OITApp";
            set.shaderId   = dualSource ? "oit_stained_window_ps[dual]" : "oit_stained_window_ps[fallback]";
            set.stage      = SHADER_STAGE::kPixel;
            if (dualSource)
            {
#if defined(T3D_OS_WINDOWS)
                set.hlsl = makeTextShaderBlob(OITGenerated::OIT_STAINED_WINDOW_PS_DUAL);
                set.glsl = makeTextShaderBlob(OITGenerated::OIT_STAINED_WINDOW_PS_DUAL_GL);
#elif defined(T3D_OS_LINUX)
                set.glsl = makeTextShaderBlob(OITGenerated::OIT_STAINED_WINDOW_PS_DUAL_GL);
#endif
            }
            else
            {
#if defined(T3D_OS_WINDOWS)
                set.hlsl = makeTextShaderBlob(OITGenerated::OIT_STAINED_WINDOW_PS_FALLBACK);
                set.glsl = makeTextShaderBlob(OITGenerated::OIT_STAINED_WINDOW_PS_FALLBACK_GL);
#elif defined(T3D_OS_LINUX)
                set.glsl = makeTextShaderBlob(OITGenerated::OIT_STAINED_WINDOW_PS_FALLBACK_GL);
#endif
            }
            return set;
        }

        SampleShaderSourceSet makeCaseGlassPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "OITApp";
            set.shaderId   = "oit_case_glass_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(OITGenerated::OIT_CASE_GLASS_PS);
            set.glsl = makeTextShaderBlob(OITGenerated::OIT_CASE_GLASS_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(OITGenerated::OIT_CASE_GLASS_PS_GL);
#endif
            return set;
        }

        SampleShaderSourceSet makeGlassForwardPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "OITApp";
            set.shaderId   = "oit_glass_forward_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(OITGenerated::OIT_GLASS_FORWARD_PS);
            set.glsl = makeTextShaderBlob(OITGenerated::OIT_GLASS_FORWARD_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(OITGenerated::OIT_GLASS_FORWARD_PS_GL);
#endif
            return set;
        }

        SampleShaderSourceSet makeGlassBuildPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "OITApp";
            set.shaderId   = "oit_glass_build_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(OITGenerated::OIT_GLASS_BUILD_PS);
            set.glsl = makeTextShaderBlob(OITGenerated::OIT_GLASS_BUILD_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(OITGenerated::OIT_GLASS_BUILD_PS_GL);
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
                    "OITApp : shader [%s/%s] unavailable on [%s], degrading gracefully.",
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

    ShaderPtr createOITBarOpaqueShader()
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
            dualSource ? "OITStainedWindowDualShader" : "OITStainedWindowFallbackShader");
        if (shader == nullptr || !shader->addTechnique(tech))
        {
            return nullptr;
        }
        return shader;
    }

    //--------------------------------------------------------------------------

    ShaderPtr createOITCaseGlassShader()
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
            makeCommonVSSourceSet(), makeGlassForwardPSSourceSet(), alphaBlend, glassDepth, twoSidedRaster);

        // Pass 2: OITBuild（引擎原生 PPLL OIT 链表构建 Pass，VS 签名与 ForwardBase 保持一致）
        BlendDesc noColorBlend;
        noColorBlend.RenderTargetStates[0].BlendEnable = false;
        noColorBlend.RenderTargetStates[0].ColorMask = 0;

        PassPtr oitBuildPass = buildPass("OITBuild", ShaderLab::kBuiltinLightModeOITBuildStr,
            makeCommonVSSourceSet(), makeGlassBuildPSSourceSet(), noColorBlend, glassDepth, twoSidedRaster);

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
