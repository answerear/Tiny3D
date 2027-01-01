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

#include "MSAAResolveShaders.h"

#include "../Common/SampleShaderSource.h"

#if defined(T3D_OS_WINDOWS)
#include "Generated/MSAAResolveShaders_hlsl.h"
#include "Generated/MSAAResolveShaders_gl4.h"
#elif defined(T3D_OS_LINUX)
#include "Generated/MSAAResolveShaders_gl4.h"
#elif defined(T3D_OS_ANDROID)
#include "Generated/MSAAResolveShaders_gles3.h"
#elif defined(T3D_OS_OSX)
#include "Generated/MSAAResolveShaders_msl_osx.h"
#elif defined(T3D_OS_IOS)
#include "Generated/MSAAResolveShaders_msl_ios.h"
#endif

#define LOG_TAG_APP     "APP"

namespace Tiny3D
{
    namespace
    {
        SampleShaderSourceSet makeSceneVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "MSAAResolveApp";
            set.shaderId   = "msaa_resolve_scene_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_SCENE_VS);
            set.glsl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_SCENE_VS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_SCENE_VS_GL);
#elif defined(T3D_OS_ANDROID)
            set.essl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_SCENE_VS_GLES3);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_SCENE_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_SCENE_VS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeSurfacePSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "MSAAResolveApp";
            set.shaderId   = "msaa_resolve_surface_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_SURFACE_PS);
            set.glsl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_SURFACE_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_SURFACE_PS_GL);
#elif defined(T3D_OS_ANDROID)
            set.essl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_SURFACE_PS_GLES3);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_SURFACE_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_SURFACE_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeMonitorPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "MSAAResolveApp";
            set.shaderId   = "msaa_resolve_monitor_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_MONITOR_PS);
            set.glsl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_MONITOR_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_MONITOR_PS_GL);
#elif defined(T3D_OS_ANDROID)
            set.essl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_MONITOR_PS_GLES3);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_MONITOR_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_MONITOR_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeCopyPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "MSAAResolveApp";
            set.shaderId   = "msaa_resolve_copy_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_COPY_PS);
            set.glsl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_COPY_PS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_COPY_PS_GL);
#elif defined(T3D_OS_ANDROID)
            set.essl = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_COPY_PS_GLES3);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_COPY_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(MSAAResolveGenerated::MSAA_RESOLVE_COPY_PS_MSL_IOS);
#endif
            return set;
        }

        String getShaderName(MSAAResolveShaderKind kind, bool enableMultisample, bool doubleSided)
        {
            String name = "MSAAResolve-";
            switch (kind)
            {
            case MSAAResolveShaderKind::kSurface:    name += "Surface"; break;
            case MSAAResolveShaderKind::kMonitor:    name += "Monitor"; break;
            case MSAAResolveShaderKind::kDirectCopy: name += "DirectCopy"; break;
            default:                                 name += "Unknown"; break;
            }
            if (enableMultisample) { name += "-MS"; }
            if (doubleSided) { name += "-DS"; }
            return name;
        }
    }

    //--------------------------------------------------------------------------

    ShaderPtr createMSAAResolveShader(MSAAResolveShaderKind kind, bool enableMultisample, bool doubleSided)
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "MSAAResolveApp : no active renderer, skip shader creation !");
            return nullptr;
        }

        SampleShaderSourceSet vsSet = makeSceneVSSourceSet();
        SampleShaderSourceSet psSet {};
        switch (kind)
        {
        case MSAAResolveShaderKind::kSurface:    psSet = makeSurfacePSSourceSet(); break;
        case MSAAResolveShaderKind::kMonitor:    psSet = makeMonitorPSSourceSet(); break;
        case MSAAResolveShaderKind::kDirectCopy: psSet = makeCopyPSSourceSet(); break;
        default:                                 return nullptr;
        }

        ShaderVariantPtr vs = createSampleShaderVariant(vsSet);
        ShaderVariantPtr ps = createSampleShaderVariant(psSet);
        if (vs == nullptr || ps == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "MSAAResolveApp : shader [%s] unavailable on [%s], degrading gracefully !",
                getShaderName(kind, enableMultisample, doubleSided).c_str(), renderer->getName().c_str());
            return nullptr;
        }

        RenderStatePtr rs = RenderState::create();
        rs->setBlendDesc(BlendDesc());

        DepthStencilDesc dsDesc;
        if (kind == MSAAResolveShaderKind::kDirectCopy)
        {
            dsDesc.DepthTestEnable = false;
            dsDesc.DepthWriteEnable = false;
        }
        else
        {
            dsDesc.DepthTestEnable = true;
            dsDesc.DepthWriteEnable = true;
            dsDesc.DepthFunc = CompareFunction::kLess;
        }
        rs->setDepthStencilDesc(dsDesc);

        RasterizerDesc rasterDesc;
        rasterDesc.CullMode = (doubleSided || kind == MSAAResolveShaderKind::kDirectCopy)
            ? CullingMode::kNone : CullingMode::kBack;
        rasterDesc.MultisampleEnable = enableMultisample;
        rs->setRasterizerDesc(rasterDesc);

        PassPtr pass = Pass::create("ForwardBase");
        if (pass == nullptr)
        {
            return nullptr;
        }
        pass->addTag(ShaderLab::kBuiltinTagLightMode, ShaderLab::kBuiltinLightModeForwardBaseStr);
        if (T3D_FAILED(pass->addShaderVariant(vs->getShaderKeyword(), vs))
            || T3D_FAILED(pass->addShaderVariant(ps->getShaderKeyword(), ps)))
        {
            return nullptr;
        }
        pass->setRenderState(rs);

        const String shaderName = getShaderName(kind, enableMultisample, doubleSided);
        TechniquePtr tech = Technique::create(shaderName + "-Tech");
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
