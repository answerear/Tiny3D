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

#include "ResizeWindowShaders.h"

#include "../Common/SampleShaderSource.h"

#if defined(T3D_OS_WINDOWS)
#include "Generated/ResizeWindowShaders_hlsl.h"
#include "Generated/ResizeWindowShaders_gl4.h"
#elif defined(T3D_OS_ANDROID)
#include "Generated/ResizeWindowShaders_gles3.h"
#elif defined(T3D_OS_LINUX)
#include "Generated/ResizeWindowShaders_gl4.h"
#elif defined(T3D_OS_OSX)
#include "Generated/ResizeWindowShaders_msl_osx.h"
#elif defined(T3D_OS_IOS)
#include "Generated/ResizeWindowShaders_msl_ios.h"
#endif

#define LOG_TAG_APP "APP"

namespace Tiny3D
{
    namespace
    {
        SampleShaderSourceSet makeSolidVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ResizeWindowApp";
            set.shaderId   = "resize_solid_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SOLID_VS);
            set.glsl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SOLID_VS_GL);
#elif defined(T3D_OS_ANDROID)
            set.essl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SOLID_VS_GLES);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SOLID_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SOLID_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SOLID_VS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeSpinVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ResizeWindowApp";
            set.shaderId   = "resize_spin_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SPIN_VS);
            set.glsl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SPIN_VS_GL);
#elif defined(T3D_OS_ANDROID)
            set.essl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SPIN_VS_GLES);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SPIN_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SPIN_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SPIN_VS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeSolidPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ResizeWindowApp";
            set.shaderId   = "resize_solid_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SOLID_PS);
            set.glsl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SOLID_PS_GL);
#elif defined(T3D_OS_ANDROID)
            set.essl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SOLID_PS_GLES);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SOLID_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SOLID_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SOLID_PS_MSL_IOS);
#endif
            return set;
        }

        SampleShaderSourceSet makeSample2DPSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "ResizeWindowApp";
            set.shaderId   = "resize_sample2d_ps";
            set.stage      = SHADER_STAGE::kPixel;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SAMPLE2D_PS);
            set.glsl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SAMPLE2D_PS_GL);
#elif defined(T3D_OS_ANDROID)
            set.essl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SAMPLE2D_PS_GLES);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SAMPLE2D_PS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SAMPLE2D_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(ResizeWindowGenerated::RESIZE_SAMPLE2D_PS_MSL_IOS);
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

    bool createResizeWindowShaders(ResizeWindowShaderSet &outSet)
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "ResizeWindowApp: no active RHI renderer !");
            return false;
        }

        outSet.solidVS    = compileStage(makeSolidVSSourceSet());
        outSet.spinVS     = compileStage(makeSpinVSSourceSet());
        outSet.solidPS    = compileStage(makeSolidPSSourceSet());
        outSet.sample2DPS = compileStage(makeSample2DPSSourceSet());

        if (outSet.solidVS == nullptr || outSet.spinVS == nullptr
            || outSet.solidPS == nullptr || outSet.sample2DPS == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP,
                "ResizeWindowApp: failed to compile shaders for renderer [%s] !",
                renderer->getName().c_str());
            outSet = {};
            return false;
        }

        return true;
    }
}
