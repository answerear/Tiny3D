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


#include "HDRBloomComputeSources.h"

#include "../Common/SampleShaderSource.h"

#if defined(T3D_OS_WINDOWS)
#include "Generated/HDRBloomComputeShaders_hlsl.h"
#include "Generated/HDRBloomComputeShaders_gl4.h"
#elif defined(T3D_OS_LINUX)
#include "Generated/HDRBloomComputeShaders_gl4.h"
#elif defined(T3D_OS_OSX)
#include "Generated/HDRBloomComputeShaders_msl_osx.h"
#endif

#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    namespace
    {
#if defined(T3D_OS_WINDOWS)
        #define T3D_HDR_BLOOM_HLSL_BLOB(sym)    makeTextShaderBlob(HDRBloomComputeGenerated::sym)
        #define T3D_HDR_BLOOM_GL_BLOB(sym)      makeTextShaderBlob(HDRBloomComputeGenerated::sym##_GL)
        #define T3D_HDR_BLOOM_MSL_BLOB(sym)     SampleShaderBlob {}
#elif defined(T3D_OS_LINUX)
        #define T3D_HDR_BLOOM_HLSL_BLOB(sym)    SampleShaderBlob {}
        #define T3D_HDR_BLOOM_GL_BLOB(sym)      makeTextShaderBlob(HDRBloomComputeGenerated::sym##_GL)
        #define T3D_HDR_BLOOM_MSL_BLOB(sym)     SampleShaderBlob {}
#elif defined(T3D_OS_OSX)
        #define T3D_HDR_BLOOM_HLSL_BLOB(sym)    SampleShaderBlob {}
        #define T3D_HDR_BLOOM_GL_BLOB(sym)      SampleShaderBlob {}
        #define T3D_HDR_BLOOM_MSL_BLOB(sym)     makeTextShaderBlob(HDRBloomComputeGenerated::sym##_MSL_OSX)
#else
        #define T3D_HDR_BLOOM_HLSL_BLOB(sym)    SampleShaderBlob {}
        #define T3D_HDR_BLOOM_GL_BLOB(sym)      SampleShaderBlob {}
        #define T3D_HDR_BLOOM_MSL_BLOB(sym)     SampleShaderBlob {}
#endif

        bool makeComputeSourceSet(HDRBloomKernel kernel, PixelFormat format, SampleShaderSourceSet &outSet)
        {
            outSet = SampleShaderSourceSet {};
            outSet.sampleName = "HDRApp";
            outSet.stage = SHADER_STAGE::kCompute;

            const bool isUp = (kernel == HDRBloomKernel::kUpsample);
            switch (format)
            {
            case PixelFormat::E_PF_R16G16B16A16_FLOAT:
                if (isUp)
                {
                    outSet.shaderId = "hdr_bloom_upsample_cs[rgba16f]";
                    outSet.hlsl = T3D_HDR_BLOOM_HLSL_BLOB(HDR_BLOOM_UPSAMPLE_CS_RGBA16F);
                    outSet.glsl = T3D_HDR_BLOOM_GL_BLOB(HDR_BLOOM_UPSAMPLE_CS_RGBA16F);
                    outSet.mslMacOS = T3D_HDR_BLOOM_MSL_BLOB(HDR_BLOOM_UPSAMPLE_CS_RGBA16F);
                }
                else
                {
                    outSet.shaderId = "hdr_bloom_downsample_cs[rgba16f]";
                    outSet.hlsl = T3D_HDR_BLOOM_HLSL_BLOB(HDR_BLOOM_DOWNSAMPLE_CS_RGBA16F);
                    outSet.glsl = T3D_HDR_BLOOM_GL_BLOB(HDR_BLOOM_DOWNSAMPLE_CS_RGBA16F);
                    outSet.mslMacOS = T3D_HDR_BLOOM_MSL_BLOB(HDR_BLOOM_DOWNSAMPLE_CS_RGBA16F);
                }
                return true;

            case PixelFormat::E_PF_R32G32B32A32_FLOAT:
                if (isUp)
                {
                    outSet.shaderId = "hdr_bloom_upsample_cs[rgba32f]";
                    outSet.hlsl = T3D_HDR_BLOOM_HLSL_BLOB(HDR_BLOOM_UPSAMPLE_CS_RGBA32F);
                    outSet.glsl = T3D_HDR_BLOOM_GL_BLOB(HDR_BLOOM_UPSAMPLE_CS_RGBA32F);
                    outSet.mslMacOS = T3D_HDR_BLOOM_MSL_BLOB(HDR_BLOOM_UPSAMPLE_CS_RGBA32F);
                }
                else
                {
                    outSet.shaderId = "hdr_bloom_downsample_cs[rgba32f]";
                    outSet.hlsl = T3D_HDR_BLOOM_HLSL_BLOB(HDR_BLOOM_DOWNSAMPLE_CS_RGBA32F);
                    outSet.glsl = T3D_HDR_BLOOM_GL_BLOB(HDR_BLOOM_DOWNSAMPLE_CS_RGBA32F);
                    outSet.mslMacOS = T3D_HDR_BLOOM_MSL_BLOB(HDR_BLOOM_DOWNSAMPLE_CS_RGBA32F);
                }
                return true;

            case PixelFormat::E_PF_R11G11B10_FLOAT:
                if (isUp)
                {
                    outSet.shaderId = "hdr_bloom_upsample_cs[r11g11b10f]";
                    outSet.hlsl = T3D_HDR_BLOOM_HLSL_BLOB(HDR_BLOOM_UPSAMPLE_CS_R11G11B10F);
                    outSet.glsl = T3D_HDR_BLOOM_GL_BLOB(HDR_BLOOM_UPSAMPLE_CS_R11G11B10F);
                    outSet.mslMacOS = T3D_HDR_BLOOM_MSL_BLOB(HDR_BLOOM_UPSAMPLE_CS_R11G11B10F);
                }
                else
                {
                    outSet.shaderId = "hdr_bloom_downsample_cs[r11g11b10f]";
                    outSet.hlsl = T3D_HDR_BLOOM_HLSL_BLOB(HDR_BLOOM_DOWNSAMPLE_CS_R11G11B10F);
                    outSet.glsl = T3D_HDR_BLOOM_GL_BLOB(HDR_BLOOM_DOWNSAMPLE_CS_R11G11B10F);
                    outSet.mslMacOS = T3D_HDR_BLOOM_MSL_BLOB(HDR_BLOOM_DOWNSAMPLE_CS_R11G11B10F);
                }
                return true;

            case PixelFormat::E_PF_R8G8B8A8:
            case PixelFormat::E_PF_B8G8R8A8:
                if (isUp)
                {
                    outSet.shaderId = "hdr_bloom_upsample_cs[rgba8]";
                    outSet.hlsl = T3D_HDR_BLOOM_HLSL_BLOB(HDR_BLOOM_UPSAMPLE_CS_RGBA8);
                    outSet.glsl = T3D_HDR_BLOOM_GL_BLOB(HDR_BLOOM_UPSAMPLE_CS_RGBA8);
                    outSet.mslMacOS = T3D_HDR_BLOOM_MSL_BLOB(HDR_BLOOM_UPSAMPLE_CS_RGBA8);
                }
                else
                {
                    outSet.shaderId = "hdr_bloom_downsample_cs[rgba8]";
                    outSet.hlsl = T3D_HDR_BLOOM_HLSL_BLOB(HDR_BLOOM_DOWNSAMPLE_CS_RGBA8);
                    outSet.glsl = T3D_HDR_BLOOM_GL_BLOB(HDR_BLOOM_DOWNSAMPLE_CS_RGBA8);
                    outSet.mslMacOS = T3D_HDR_BLOOM_MSL_BLOB(HDR_BLOOM_DOWNSAMPLE_CS_RGBA8);
                }
                return true;

            default:
                T3D_LOG_WARNING(LOG_TAG_APP,
                    "HDRBloom : no embedded compute shader variant for format %s, falling back to pixel shaders.",
                    PixelFormatUtil::getName(format));
                return false;
            }
        }

        uint32_t nextKernelId()
        {
            static uint32_t counter = 0;
            return ++counter;
        }
    }

    //--------------------------------------------------------------------------

    ShaderPtr createHDRBloomComputeShader(HDRBloomKernel kernel, PixelFormat format)
    {
        SampleShaderSourceSet sourceSet {};
        if (!makeComputeSourceSet(kernel, format, sourceSet))
        {
            return nullptr;
        }

        ShaderVariantPtr variant = createSampleShaderVariant(sourceSet);
        if (variant == nullptr)
        {
            return nullptr;
        }

        const bool isUp = (kernel == HDRBloomKernel::kUpsample);
        const String suffix = std::to_string(nextKernelId());
        const String name = String(isUp ? "HDRBloomUpsampleCS-" : "HDRBloomDownsampleCS-") + suffix;
        PassPtr pass = Pass::create(name);
        if (pass == nullptr || T3D_FAILED(pass->addShaderVariant(variant->getShaderKeyword(), variant)))
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "HDRBloom : failed to add compute variant for %s", name.c_str());
            return nullptr;
        }

        TechniquePtr tech = Technique::create(name);
        if (tech == nullptr || !tech->addPass(pass))
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "HDRBloom : failed to create compute technique for %s", name.c_str());
            return nullptr;
        }

        ShaderPtr shader = T3D_SHADER_MGR.createShader("Hidden-" + name);
        if (shader == nullptr || !shader->addTechnique(tech))
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "HDRBloom : failed to create compute shader %s", name.c_str());
            return nullptr;
        }

        return shader;
    }
}
