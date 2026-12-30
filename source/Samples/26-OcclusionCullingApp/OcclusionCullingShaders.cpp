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

#include "../Common/SampleShaderSource.h"

#if defined(T3D_OS_WINDOWS)
#include "Generated/OcclusionCullingShaders_hlsl.h"
#include "Generated/OcclusionCullingShaders_gl4.h"
#elif defined(T3D_OS_ANDROID)
#include "Generated/OcclusionCullingShaders_gles3.h"
#elif defined(T3D_OS_LINUX)
#include "Generated/OcclusionCullingShaders_gl4.h"
#elif defined(T3D_OS_OSX)
#include "Generated/OcclusionCullingShaders_msl_osx.h"
#elif defined(T3D_OS_IOS)
#include "Generated/OcclusionCullingShaders_msl_ios.h"
#endif

#define LOG_TAG_APP "APP"

namespace Tiny3D
{
    namespace
    {
        SampleShaderSourceSet makeCityVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "OcclusionCullingApp";
            set.shaderId   = "occlusion_city_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(OcclusionCullingGenerated::OCCLUSION_CITY_VS);
            set.glsl = makeTextShaderBlob(OcclusionCullingGenerated::OCCLUSION_CITY_VS_GL);
#elif defined(T3D_OS_ANDROID)
            set.essl = makeTextShaderBlob(OcclusionCullingGenerated::OCCLUSION_CITY_VS_GLES);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(OcclusionCullingGenerated::OCCLUSION_CITY_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(OcclusionCullingGenerated::OCCLUSION_CITY_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(OcclusionCullingGenerated::OCCLUSION_CITY_VS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeCityPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "OcclusionCullingApp";
            set.shaderId   = "occlusion_city_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(OcclusionCullingGenerated::OCCLUSION_CITY_PS);
            set.glsl = makeTextShaderBlob(OcclusionCullingGenerated::OCCLUSION_CITY_PS_GL);
#elif defined(T3D_OS_ANDROID)
            set.essl = makeTextShaderBlob(OcclusionCullingGenerated::OCCLUSION_CITY_PS_GLES);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(OcclusionCullingGenerated::OCCLUSION_CITY_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(OcclusionCullingGenerated::OCCLUSION_CITY_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(OcclusionCullingGenerated::OCCLUSION_CITY_PS_MSL_IOS);
#endif
            return set;
        }
    }

    //--------------------------------------------------------------------------

    ShaderPtr createCityShader()
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            return nullptr;
        }

        ShaderVariantPtr vs = createSampleShaderVariant(makeCityVSSourceSet());
        ShaderVariantPtr ps = createSampleShaderVariant(makeCityPSSourceSet());
        if (vs == nullptr || ps == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP,
                "OcclusionCulling : shader unavailable on %s.",
                renderer->getName().c_str());
            return nullptr;
        }

        PassPtr pass = Pass::create("ForwardBase");
        if (pass == nullptr
            || T3D_FAILED(pass->addShaderVariant(vs->getShaderKeyword(), vs))
            || T3D_FAILED(pass->addShaderVariant(ps->getShaderKeyword(), ps)))
        {
            T3D_LOG_ERROR(LOG_TAG_APP,
                "OcclusionCulling : failed to add shader variants to ForwardBase pass !");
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
