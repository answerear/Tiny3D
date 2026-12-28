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

#include "PointLightShadowShaders.h"

#include "../Common/SampleShaderSource.h"

#if defined(T3D_OS_WINDOWS)
#include "Generated/PointLightShadowShaders_hlsl.h"
#include "Generated/PointLightShadowShaders_gl4.h"
#elif defined(T3D_OS_LINUX)
#include "Generated/PointLightShadowShaders_gl4.h"
#elif defined(T3D_OS_OSX)
#include "Generated/PointLightShadowShaders_msl_osx.h"
#elif defined(T3D_OS_IOS)
#include "Generated/PointLightShadowShaders_msl_ios.h"
#endif

#define LOG_TAG_APP     "APP"

namespace Tiny3D
{
    namespace
    {
        const char *getShaderName(PointLightShadowShaderKind kind)
        {
            switch (kind)
            {
            case PointLightShadowShaderKind::kShadowDistance:
                return "PointLightShadow-Distance";
            case PointLightShadowShaderKind::kLitRoom:
                return "PointLightShadow-LitRoom";
            case PointLightShadowShaderKind::kLightMarker:
                return "PointLightShadow-LightMarker";
            case PointLightShadowShaderKind::kFallback:
                return "PointLightShadow-Fallback";
            default:
                return "PointLightShadow-Unknown";
            }
        }

        SampleShaderSourceSet makeCommonVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "PointLightShadowApp";
            set.shaderId   = "pointlight_shadow_common_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_COMMON_VS);
            set.glsl = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_COMMON_VS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_COMMON_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_COMMON_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_COMMON_VS_MSL_IOS);
#endif
            return set;
        }

        bool makePSSourceSet(PointLightShadowShaderKind kind, SampleShaderSourceSet &outSet)
        {
            outSet = SampleShaderSourceSet {};
            outSet.sampleName = "PointLightShadowApp";
            outSet.stage      = SHADER_STAGE::kPixel;

            switch (kind)
            {
            case PointLightShadowShaderKind::kShadowDistance:
                outSet.shaderId = "pointlight_shadow_distance_ps";
#if defined(T3D_OS_WINDOWS)
                outSet.hlsl = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_DISTANCE_PS);
                outSet.glsl = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_DISTANCE_PS_GL);
#elif defined(T3D_OS_LINUX)
                outSet.glsl = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_DISTANCE_PS_GL);
#elif defined(T3D_OS_OSX)
                outSet.mslMacOS = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_DISTANCE_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
                outSet.mslIOS = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_DISTANCE_PS_MSL_IOS);
#endif
                return true;

            case PointLightShadowShaderKind::kLitRoom:
                outSet.shaderId = "pointlight_shadow_lit_room_ps";
#if defined(T3D_OS_WINDOWS)
                outSet.hlsl = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_LIT_ROOM_PS);
                outSet.glsl = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_LIT_ROOM_PS_GL);
#elif defined(T3D_OS_LINUX)
                outSet.glsl = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_LIT_ROOM_PS_GL);
#elif defined(T3D_OS_OSX)
                outSet.mslMacOS = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_LIT_ROOM_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
                outSet.mslIOS = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_LIT_ROOM_PS_MSL_IOS);
#endif
                return true;

            case PointLightShadowShaderKind::kLightMarker:
                outSet.shaderId = "pointlight_shadow_marker_ps";
#if defined(T3D_OS_WINDOWS)
                outSet.hlsl = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_MARKER_PS);
                outSet.glsl = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_MARKER_PS_GL);
#elif defined(T3D_OS_LINUX)
                outSet.glsl = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_MARKER_PS_GL);
#elif defined(T3D_OS_OSX)
                outSet.mslMacOS = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_MARKER_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
                outSet.mslIOS = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_MARKER_PS_MSL_IOS);
#endif
                return true;

            case PointLightShadowShaderKind::kFallback:
                outSet.shaderId = "pointlight_shadow_fallback_ps";
#if defined(T3D_OS_WINDOWS)
                outSet.hlsl = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_FALLBACK_PS);
                outSet.glsl = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_FALLBACK_PS_GL);
#elif defined(T3D_OS_LINUX)
                outSet.glsl = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_FALLBACK_PS_GL);
#elif defined(T3D_OS_OSX)
                outSet.mslMacOS = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_FALLBACK_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
                outSet.mslIOS = makeTextShaderBlob(PointLightShadowGenerated::POINTLIGHT_SHADOW_FALLBACK_PS_MSL_IOS);
#endif
                return true;

            default:
                return false;
            }
        }
    }

    //--------------------------------------------------------------------------

    ShaderPtr createPointLightShadowShader(PointLightShadowShaderKind kind)
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "PointLightShadowApp : no active renderer, skip shader creation !");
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
                "PointLightShadowApp : shader [%s] unavailable on [%s], degrading gracefully !",
                getShaderName(kind), renderer->getName().c_str());
            return nullptr;
        }

        // 房间外壳向内看且 Cubemap 阴影面与主相机共同渲染，关闭背面剔除保持双面一致
        RenderStatePtr renderState = RenderState::create();
        renderState->setBlendDesc(BlendDesc());
        renderState->setDepthStencilDesc(DepthStencilDesc());

        RasterizerDesc rasterDesc;
        rasterDesc.CullMode = CullingMode::kNone;
        renderState->setRasterizerDesc(rasterDesc);

        const char *shaderName = getShaderName(kind);
        PassPtr pass = Pass::create("ForwardBase");
        pass->addTag(ShaderLab::kBuiltinTagLightMode, ShaderLab::kBuiltinLightModeForwardBaseStr);
        if (T3D_FAILED(pass->addShaderVariant(vs->getShaderKeyword(), vs)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "PointLightShadowApp : failed to add VS for [%s] !", shaderName);
            return nullptr;
        }
        if (T3D_FAILED(pass->addShaderVariant(ps->getShaderKeyword(), ps)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "PointLightShadowApp : failed to add PS for [%s] !", shaderName);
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
