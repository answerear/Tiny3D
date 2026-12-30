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

#include "../Common/SampleShaderSource.h"

#if defined(T3D_OS_WINDOWS)
#include "Generated/GPUQueryShaders_hlsl.h"
#include "Generated/GPUQueryShaders_gl4.h"
#elif defined(T3D_OS_ANDROID)
#include "Generated/GPUQueryShaders_gles3.h"
#elif defined(T3D_OS_LINUX)
#include "Generated/GPUQueryShaders_gl4.h"
#elif defined(T3D_OS_OSX)
#include "Generated/GPUQueryShaders_msl_osx.h"
#elif defined(T3D_OS_IOS)
#include "Generated/GPUQueryShaders_msl_ios.h"
#endif

#define LOG_TAG_APP "APP"

namespace Tiny3D
{
    namespace
    {
        SampleShaderSourceSet makeSolidVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "GPUQueryApp";
            set.shaderId   = "gpuquery_solid_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SOLID_VS);
            set.glsl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SOLID_VS_GL);
#elif defined(T3D_OS_ANDROID)
            set.essl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SOLID_VS_GLES);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SOLID_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SOLID_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SOLID_VS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeSolidPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "GPUQueryApp";
            set.shaderId   = "gpuquery_solid_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SOLID_PS);
            set.glsl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SOLID_PS_GL);
#elif defined(T3D_OS_ANDROID)
            set.essl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SOLID_PS_GLES);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SOLID_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SOLID_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SOLID_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeSample2DPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "GPUQueryApp";
            set.shaderId   = "gpuquery_sample2d_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SAMPLE2D_PS);
            set.glsl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SAMPLE2D_PS_GL);
#elif defined(T3D_OS_ANDROID)
            set.essl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SAMPLE2D_PS_GLES);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SAMPLE2D_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SAMPLE2D_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_SAMPLE2D_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeWorkloadPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "GPUQueryApp";
            set.shaderId   = "gpuquery_workload_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_WORKLOAD_PS);
            set.glsl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_WORKLOAD_PS_GL);
#elif defined(T3D_OS_ANDROID)
            set.essl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_WORKLOAD_PS_GLES);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_WORKLOAD_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_WORKLOAD_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(GPUQueryGenerated::GPUQUERY_WORKLOAD_PS_MSL_IOS);
#endif
            return set;
        }

        ShaderVariantPtr compileStage(const SampleShaderSourceSet &sourceSet)
        {
            ShaderVariantPtr var = createSampleShaderVariant(sourceSet);
            if (var == nullptr)
            {
                return nullptr;
            }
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

        outSet.solidVS    = compileStage(makeSolidVSSourceSet());
        outSet.solidPS    = compileStage(makeSolidPSSourceSet());
        outSet.sample2DPS = compileStage(makeSample2DPSSourceSet());
        outSet.workloadPS = compileStage(makeWorkloadPSSourceSet());

        if (outSet.solidVS == nullptr || outSet.solidPS == nullptr
            || outSet.sample2DPS == nullptr || outSet.workloadPS == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP,
                "GPUQueryApp: failed to compile shaders for renderer [%s] !",
                renderer->getName().c_str());
            outSet = {};
            return false;
        }

        return true;
    }
}
