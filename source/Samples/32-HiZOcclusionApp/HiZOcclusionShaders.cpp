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

#include "HiZOcclusionShaders.h"

#include "../Common/SampleShaderSource.h"

#if defined(T3D_OS_WINDOWS)
#include "Generated/HiZOcclusionShaders_hlsl.h"
#include "Generated/HiZOcclusionShaders_gl4.h"
#elif defined(T3D_OS_LINUX)
#include "Generated/HiZOcclusionShaders_gl4.h"
#elif defined(T3D_OS_OSX)
#include "Generated/HiZOcclusionShaders_msl_osx.h"
#elif defined(T3D_OS_IOS)
#include "Generated/HiZOcclusionShaders_msl_ios.h"
#endif

#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    namespace
    {
        SampleShaderSourceSet makeSceneVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "HiZOcclusionApp";
            set.shaderId   = "hiz_scene_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_SCENE_VS);
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_SCENE_VS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_SCENE_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_SCENE_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_SCENE_VS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeFullscreenVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "HiZOcclusionApp";
            set.shaderId   = "hiz_fullscreen_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_FULLSCREEN_VS);
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_FULLSCREEN_VS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_FULLSCREEN_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_FULLSCREEN_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_FULLSCREEN_VS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeLinearDepthPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "HiZOcclusionApp";
            set.shaderId   = "hiz_linear_depth_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_LINEAR_DEPTH_PS);
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_LINEAR_DEPTH_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_LINEAR_DEPTH_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_LINEAR_DEPTH_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_LINEAR_DEPTH_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeHiZReduceHWPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "HiZOcclusionApp";
            set.shaderId   = "hiz_reduce_hw_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_REDUCE_HW_PS);
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_REDUCE_HW_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_REDUCE_HW_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_REDUCE_HW_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_REDUCE_HW_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeHiZReduceSWPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "HiZOcclusionApp";
            set.shaderId   = "hiz_reduce_sw_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_REDUCE_SW_PS);
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_REDUCE_SW_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_REDUCE_SW_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_REDUCE_SW_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_REDUCE_SW_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeHarborSurfacePSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "HiZOcclusionApp";
            set.shaderId   = "hiz_harbor_surface_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_HARBOR_SURFACE_PS);
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_HARBOR_SURFACE_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_HARBOR_SURFACE_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_HARBOR_SURFACE_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_HARBOR_SURFACE_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeDroneBeaconPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "HiZOcclusionApp";
            set.shaderId   = "hiz_drone_beacon_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_DRONE_BEACON_PS);
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_DRONE_BEACON_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_DRONE_BEACON_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_DRONE_BEACON_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_DRONE_BEACON_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeMonitorBoardPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "HiZOcclusionApp";
            set.shaderId   = "hiz_monitor_board_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_MONITOR_BOARD_PS);
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_MONITOR_BOARD_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_MONITOR_BOARD_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_MONITOR_BOARD_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_MONITOR_BOARD_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeSurfaceFallbackPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "HiZOcclusionApp";
            set.shaderId   = "hiz_surface_fallback_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_SURFACE_FALLBACK_PS);
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_SURFACE_FALLBACK_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_SURFACE_FALLBACK_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_SURFACE_FALLBACK_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(HiZOcclusionGenerated::HIZ_SURFACE_FALLBACK_PS_MSL_IOS);
#endif
            return set;
        }

        const char *getShaderName(HiZShaderKind kind, bool doubleSided, bool disableDepth)
        {
            switch (kind)
            {
            case HiZShaderKind::kLinearDepth:     return doubleSided ? "HiZ-LinearDepth-2S" : "HiZ-LinearDepth";
            case HiZShaderKind::kHiZReduceHW:     return disableDepth ? "HiZ-ReduceHW-NoZ" : "HiZ-ReduceHW";
            case HiZShaderKind::kHiZReduceSW:     return disableDepth ? "HiZ-ReduceSW-NoZ" : "HiZ-ReduceSW";
            case HiZShaderKind::kHarborSurface:   return doubleSided ? "HiZ-HarborSurface-2S" : "HiZ-HarborSurface";
            case HiZShaderKind::kDroneBeacon:     return "HiZ-DroneBeacon";
            case HiZShaderKind::kMonitorBoard:    return doubleSided ? "HiZ-MonitorBoard-2S" : "HiZ-MonitorBoard";
            case HiZShaderKind::kSurfaceFallback: return "HiZ-SurfaceFallback";
            default:                              return "HiZ-Unknown";
            }
        }

        SampleShaderSourceSet getVSSourceSet(HiZShaderKind kind)
        {
            if (kind == HiZShaderKind::kHiZReduceHW || kind == HiZShaderKind::kHiZReduceSW)
            {
                return makeFullscreenVSSourceSet();
            }
            return makeSceneVSSourceSet();
        }

        bool getPSSourceSet(HiZShaderKind kind, SampleShaderSourceSet &outSet)
        {
            switch (kind)
            {
            case HiZShaderKind::kLinearDepth:     outSet = makeLinearDepthPSSourceSet(); return true;
            case HiZShaderKind::kHiZReduceHW:     outSet = makeHiZReduceHWPSSourceSet(); return true;
            case HiZShaderKind::kHiZReduceSW:     outSet = makeHiZReduceSWPSSourceSet(); return true;
            case HiZShaderKind::kHarborSurface:   outSet = makeHarborSurfacePSSourceSet(); return true;
            case HiZShaderKind::kDroneBeacon:     outSet = makeDroneBeaconPSSourceSet(); return true;
            case HiZShaderKind::kMonitorBoard:    outSet = makeMonitorBoardPSSourceSet(); return true;
            case HiZShaderKind::kSurfaceFallback: outSet = makeSurfaceFallbackPSSourceSet(); return true;
            default:                              return false;
            }
        }
    }

    //--------------------------------------------------------------------------

    ShaderPtr createHiZOcclusionShader(HiZShaderKind kind, bool doubleSided, bool disableDepth)
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "HiZOcclusionApp : no active renderer, skip shader creation !");
            return nullptr;
        }

        SampleShaderSourceSet psSet {};
        if (!getPSSourceSet(kind, psSet))
        {
            return nullptr;
        }
        const SampleShaderSourceSet vsSet = getVSSourceSet(kind);
        const char *shaderName = getShaderName(kind, doubleSided, disableDepth);

        ShaderVariantPtr vs = createSampleShaderVariant(vsSet);
        ShaderVariantPtr ps = createSampleShaderVariant(psSet);
        if (vs == nullptr || ps == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "HiZOcclusionApp : shader [%s] unavailable on [%s], degrading gracefully !",
                shaderName, renderer->getName().c_str());
            return nullptr;
        }

        RenderStatePtr renderState = RenderState::create();
        renderState->setBlendDesc(BlendDesc());

        DepthStencilDesc dsDesc;
        if (disableDepth)
        {
            dsDesc.DepthTestEnable = false;
            dsDesc.DepthWriteEnable = false;
        }
        renderState->setDepthStencilDesc(dsDesc);

        RasterizerDesc rasterDesc;
        rasterDesc.CullMode = (doubleSided || disableDepth) ? CullingMode::kNone : CullingMode::kBack;
        renderState->setRasterizerDesc(rasterDesc);

        PassPtr pass = Pass::create("ForwardBase");
        pass->addTag(ShaderLab::kBuiltinTagLightMode, ShaderLab::kBuiltinLightModeForwardBaseStr);
        if (T3D_FAILED(pass->addShaderVariant(vs->getShaderKeyword(), vs)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "HiZOcclusionApp : failed to add VS for [%s] !", shaderName);
            return nullptr;
        }
        if (T3D_FAILED(pass->addShaderVariant(ps->getShaderKeyword(), ps)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "HiZOcclusionApp : failed to add PS for [%s] !", shaderName);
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
