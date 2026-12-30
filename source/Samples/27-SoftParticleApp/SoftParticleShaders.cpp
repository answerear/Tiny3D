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

#include "../Common/SampleShaderSource.h"

#if defined(T3D_OS_WINDOWS)
#include "Generated/SoftParticleShaders_hlsl.h"
#include "Generated/SoftParticleShaders_gl4.h"
#elif defined(T3D_OS_LINUX)
#include "Generated/SoftParticleShaders_gl4.h"
#elif defined(T3D_OS_OSX)
#include "Generated/SoftParticleShaders_msl_osx.h"
#elif defined(T3D_OS_IOS)
#include "Generated/SoftParticleShaders_msl_ios.h"
#endif

#define LOG_TAG_APP     "APP"

namespace Tiny3D
{
    namespace
    {
        SampleShaderSourceSet makeCampVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "SoftParticleApp";
            set.shaderId   = "soft_particle_camp_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_CAMP_VS);
            set.glsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_CAMP_VS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_CAMP_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_CAMP_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_CAMP_VS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeCampPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "SoftParticleApp";
            set.shaderId   = "soft_particle_camp_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_CAMP_PS);
            set.glsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_CAMP_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_CAMP_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_CAMP_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_CAMP_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeParticleVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "SoftParticleApp";
            set.shaderId   = "soft_particle_particle_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PARTICLE_VS);
            set.glsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PARTICLE_VS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PARTICLE_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PARTICLE_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PARTICLE_VS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeParticlePSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "SoftParticleApp";
            set.shaderId   = "soft_particle_particle_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PARTICLE_PS);
            set.glsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PARTICLE_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PARTICLE_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PARTICLE_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PARTICLE_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makePresentVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "SoftParticleApp";
            set.shaderId   = "soft_particle_present_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PRESENT_VS);
            set.glsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PRESENT_VS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PRESENT_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PRESENT_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PRESENT_VS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makePresentPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "SoftParticleApp";
            set.shaderId   = "soft_particle_present_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PRESENT_PS);
            set.glsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PRESENT_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PRESENT_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PRESENT_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(SoftParticleGenerated::SOFT_PARTICLE_PRESENT_PS_MSL_IOS);
#endif
            return set;
        }

        ShaderPtr buildSinglePassShader(const String &shaderName, const String &techName,
            const String &queueTag,
            const SampleShaderSourceSet &vsSet, const SampleShaderSourceSet &psSet,
            const BlendDesc &blendDesc, const DepthStencilDesc &depthDesc, const RasterizerDesc &rasterDesc)
        {
            RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
            if (renderer == nullptr)
            {
                return nullptr;
            }

            ShaderVariantPtr vs = createSampleShaderVariant(vsSet);
            ShaderVariantPtr ps = createSampleShaderVariant(psSet);
            if (vs == nullptr || ps == nullptr)
            {
                T3D_LOG_WARNING(LOG_TAG_APP,
                    "SoftParticle : shader [%s] unavailable on [%s], degrading gracefully.",
                    shaderName.c_str(), renderer->getName().c_str());
                return nullptr;
            }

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
            makeCampVSSourceSet(),
            makeCampPSSourceSet(),
            blend, depth, raster);
    }

    //--------------------------------------------------------------------------

    ShaderPtr createSPParticleShader(bool additive)
    {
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
            makeParticleVSSourceSet(),
            makeParticlePSSourceSet(),
            blend, depth, raster);
    }

    //--------------------------------------------------------------------------

    ShaderPtr createSPPresentShader()
    {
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
            makePresentVSSourceSet(),
            makePresentPSSourceSet(),
            blend, depth, raster);
    }
}
