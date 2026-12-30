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

#include "../Common/SampleShaderSource.h"

#if defined(T3D_OS_WINDOWS)
#include "Generated/ReversedZShaders_hlsl.h"
#include "Generated/ReversedZShaders_gl4.h"
#elif defined(T3D_OS_LINUX)
#include "Generated/ReversedZShaders_gl4.h"
#elif defined(T3D_OS_OSX)
#include "Generated/ReversedZShaders_msl_osx.h"
#elif defined(T3D_OS_IOS)
#include "Generated/ReversedZShaders_msl_ios.h"
#endif

#define LOG_TAG_APP     "APP"

namespace Tiny3D
{
    namespace
    {
        SampleShaderSourceSet makeSceneVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ReversedZApp";
            set.shaderId   = "reversed_z_scene_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SCENE_VS);
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SCENE_VS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SCENE_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SCENE_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SCENE_VS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeShadowVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ReversedZApp";
            set.shaderId   = "reversed_z_shadow_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SHADOW_VS);
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SHADOW_VS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SHADOW_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SHADOW_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SHADOW_VS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeShadowPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ReversedZApp";
            set.shaderId   = "reversed_z_shadow_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SHADOW_PS);
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SHADOW_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SHADOW_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SHADOW_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SHADOW_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeStraitSurfacePSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ReversedZApp";
            set.shaderId   = "reversed_z_strait_surface_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_STRAIT_SURFACE_PS);
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_STRAIT_SURFACE_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_STRAIT_SURFACE_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_STRAIT_SURFACE_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_STRAIT_SURFACE_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeBeaconEmissivePSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ReversedZApp";
            set.shaderId   = "reversed_z_beacon_emissive_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_BEACON_EMISSIVE_PS);
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_BEACON_EMISSIVE_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_BEACON_EMISSIVE_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_BEACON_EMISSIVE_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_BEACON_EMISSIVE_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeMonitorPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ReversedZApp";
            set.shaderId   = "reversed_z_monitor_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_MONITOR_PS);
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_MONITOR_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_MONITOR_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_MONITOR_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_MONITOR_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeSkyboxVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ReversedZApp";
            set.shaderId   = "reversed_z_skybox_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SKYBOX_VS);
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SKYBOX_VS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SKYBOX_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SKYBOX_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SKYBOX_VS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeSkyboxPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ReversedZApp";
            set.shaderId   = "reversed_z_skybox_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SKYBOX_PS);
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SKYBOX_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SKYBOX_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SKYBOX_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_SKYBOX_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeFlatVerifyPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ReversedZApp";
            set.shaderId   = "reversed_z_flat_verify_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_FLAT_VERIFY_PS);
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_FLAT_VERIFY_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_FLAT_VERIFY_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_FLAT_VERIFY_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ReversedZGenerated::REVERSED_Z_FLAT_VERIFY_PS_MSL_IOS);
#endif
            return set;
        }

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

        PassPtr buildPass(const char *passName, const char *lightMode,
            const SampleShaderSourceSet &vsSet, const SampleShaderSourceSet &psSet,
            const RenderStatePtr &rs)
        {
            ShaderVariantPtr vs = createSampleShaderVariant(vsSet);
            ShaderVariantPtr ps = createSampleShaderVariant(psSet);
            if (vs == nullptr || ps == nullptr)
            {
                return nullptr;
            }

            PassPtr pass = Pass::create(passName);
            if (pass == nullptr)
            {
                return nullptr;
            }
            pass->addTag(ShaderLab::kBuiltinTagLightMode, lightMode);
            if (T3D_FAILED(pass->addShaderVariant(vs->getShaderKeyword(), vs))
                || T3D_FAILED(pass->addShaderVariant(ps->getShaderKeyword(), ps)))
            {
                return nullptr;
            }
            pass->setRenderState(rs);
            return pass;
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

        SampleShaderSourceSet vsSet {};
        SampleShaderSourceSet psSet {};
        if (kind == ReversedZShaderKind::kAtmosphericSkybox)
        {
            vsSet = makeSkyboxVSSourceSet();
            psSet = makeSkyboxPSSourceSet();
        }
        else
        {
            vsSet = makeSceneVSSourceSet();
            switch (kind)
            {
            case ReversedZShaderKind::kStraitSurface:     psSet = makeStraitSurfacePSSourceSet(); break;
            case ReversedZShaderKind::kBeaconEmissive:    psSet = makeBeaconEmissivePSSourceSet(); break;
            case ReversedZShaderKind::kComparisonMonitor: psSet = makeMonitorPSSourceSet(); break;
            case ReversedZShaderKind::kFlatVerifyFront:
            case ReversedZShaderKind::kFlatVerifyBack:    psSet = makeFlatVerifyPSSourceSet(); break;
            default:                                      return nullptr;
            }
        }

        const char *shaderName = getShaderName(kind, doubleSided);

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
            vsSet, psSet, forwardRS);
        if (forwardPass == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "ReversedZApp : shader [%s] unavailable on [%s], degrading gracefully !",
                shaderName, renderer->getName().c_str());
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
                makeShadowVSSourceSet(), makeShadowPSSourceSet(), shadowRS);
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
