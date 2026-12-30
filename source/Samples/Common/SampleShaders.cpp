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

#include "SampleShaders.h"

#if defined(TINY3D_SAMPLE_SHADERS_INCLUDE_ALL_TARGETS_FOR_TEST)
    #define T3D_COMMON_HAS_HLSL     1
    #define T3D_COMMON_HAS_GLSL     1
    #define T3D_COMMON_HAS_ESSL     1
    #define T3D_COMMON_HAS_SPIRV    1
    #define T3D_COMMON_HAS_MSL_OSX  1
    #define T3D_COMMON_HAS_MSL_IOS  1
#elif defined(T3D_OS_WINDOWS)
    #define T3D_COMMON_HAS_HLSL     1
    #define T3D_COMMON_HAS_GLSL     1
    #define T3D_COMMON_HAS_ESSL     0
    #define T3D_COMMON_HAS_SPIRV    1
    #define T3D_COMMON_HAS_MSL_OSX  0
    #define T3D_COMMON_HAS_MSL_IOS  0
#elif defined(T3D_OS_ANDROID)
    #define T3D_COMMON_HAS_HLSL     0
    #define T3D_COMMON_HAS_GLSL     0
    #define T3D_COMMON_HAS_ESSL     1
    #define T3D_COMMON_HAS_SPIRV    1
    #define T3D_COMMON_HAS_MSL_OSX  0
    #define T3D_COMMON_HAS_MSL_IOS  0
#elif defined(T3D_OS_LINUX)
    #define T3D_COMMON_HAS_HLSL     0
    #define T3D_COMMON_HAS_GLSL     1
    #define T3D_COMMON_HAS_ESSL     0
    #define T3D_COMMON_HAS_SPIRV    1
    #define T3D_COMMON_HAS_MSL_OSX  0
    #define T3D_COMMON_HAS_MSL_IOS  0
#elif defined(T3D_OS_OSX)
    #define T3D_COMMON_HAS_HLSL     0
    #define T3D_COMMON_HAS_GLSL     0
    #define T3D_COMMON_HAS_ESSL     0
    #define T3D_COMMON_HAS_SPIRV    0
    #define T3D_COMMON_HAS_MSL_OSX  1
    #define T3D_COMMON_HAS_MSL_IOS  0
#elif defined(T3D_OS_IOS)
    #define T3D_COMMON_HAS_HLSL     0
    #define T3D_COMMON_HAS_GLSL     0
    #define T3D_COMMON_HAS_ESSL     0
    #define T3D_COMMON_HAS_SPIRV    0
    #define T3D_COMMON_HAS_MSL_OSX  0
    #define T3D_COMMON_HAS_MSL_IOS  1
#else
    #define T3D_COMMON_HAS_HLSL     0
    #define T3D_COMMON_HAS_GLSL     0
    #define T3D_COMMON_HAS_ESSL     0
    #define T3D_COMMON_HAS_SPIRV    0
    #define T3D_COMMON_HAS_MSL_OSX  0
    #define T3D_COMMON_HAS_MSL_IOS  0
#endif

#if T3D_COMMON_HAS_HLSL
#include "SampleShaders_hlsl.h"
#endif

#if T3D_COMMON_HAS_GLSL
#include "SampleShaders_gl4.h"
#endif

#if T3D_COMMON_HAS_ESSL
#include "SampleShaders_gles3.h"
#endif

#if T3D_COMMON_HAS_SPIRV
#include "SampleShaders_vk.h"
#endif

#if T3D_COMMON_HAS_MSL_OSX
#include "SampleShaders_msl_osx.h"
#endif

#if T3D_COMMON_HAS_MSL_IOS
#include "SampleShaders_msl_ios.h"
#endif

namespace Tiny3D
{
    namespace
    {
#if T3D_COMMON_HAS_HLSL
    #define T3D_COMMON_HLSL_BLOB(sym)    makeTextShaderBlob(CommonShadersGenerated::sym)
#else
    #define T3D_COMMON_HLSL_BLOB(sym)    SampleShaderBlob {}
#endif

#if T3D_COMMON_HAS_GLSL
    #define T3D_COMMON_GLSL_BLOB(sym)    makeTextShaderBlob(CommonShadersGenerated::sym##_GL)
#else
    #define T3D_COMMON_GLSL_BLOB(sym)    SampleShaderBlob {}
#endif

#if T3D_COMMON_HAS_ESSL
    #define T3D_COMMON_ESSL_BLOB(sym)    makeTextShaderBlob(CommonShadersGenerated::sym##_GLES)
#else
    #define T3D_COMMON_ESSL_BLOB(sym)    SampleShaderBlob {}
#endif

#if T3D_COMMON_HAS_SPIRV
    #define T3D_COMMON_SPIRV_BLOB(sym)   makeBinaryShaderBlob(CommonShadersGenerated::sym##_VK)
#else
    #define T3D_COMMON_SPIRV_BLOB(sym)   SampleShaderBlob {}
#endif

#if T3D_COMMON_HAS_MSL_OSX
    #define T3D_COMMON_MSL_OSX_BLOB(sym) makeTextShaderBlob(CommonShadersGenerated::sym##_MSL_OSX)
#else
    #define T3D_COMMON_MSL_OSX_BLOB(sym) SampleShaderBlob {}
#endif

#if T3D_COMMON_HAS_MSL_IOS
    #define T3D_COMMON_MSL_IOS_BLOB(sym) makeTextShaderBlob(CommonShadersGenerated::sym##_MSL_IOS)
#else
    #define T3D_COMMON_MSL_IOS_BLOB(sym) SampleShaderBlob {}
#endif

    #define T3D_COMMON_SET_ALL(idStr, stageVal, sym) \
        SampleShaderSourceSet { \
            "Common", \
            idStr, \
            stageVal, \
            T3D_COMMON_HLSL_BLOB(sym), \
            T3D_COMMON_GLSL_BLOB(sym), \
            T3D_COMMON_ESSL_BLOB(sym), \
            T3D_COMMON_SPIRV_BLOB(sym), \
            T3D_COMMON_MSL_OSX_BLOB(sym), \
            T3D_COMMON_MSL_IOS_BLOB(sym) \
        }

    #define T3D_COMMON_SET_DESKTOP(idStr, stageVal, sym) \
        SampleShaderSourceSet { \
            "Common", \
            idStr, \
            stageVal, \
            T3D_COMMON_HLSL_BLOB(sym), \
            T3D_COMMON_GLSL_BLOB(sym), \
            SampleShaderBlob {}, \
            T3D_COMMON_SPIRV_BLOB(sym), \
            T3D_COMMON_MSL_OSX_BLOB(sym), \
            T3D_COMMON_MSL_IOS_BLOB(sym) \
        }

        const SampleShaderSourceSet kCommonShaderSets[] =
        {
            T3D_COMMON_SET_ALL("sample_vertex",                 SHADER_STAGE::kVertex, SAMPLE_VERTEX_SHADER),
            T3D_COMMON_SET_ALL("sample_pixel",                  SHADER_STAGE::kPixel,  SAMPLE_PIXEL_SHADER),
            T3D_COMMON_SET_ALL("sample_lit_vertex",             SHADER_STAGE::kVertex, SAMPLE_LIT_VERTEX_SHADER),
            T3D_COMMON_SET_ALL("sample_lit_pixel",              SHADER_STAGE::kPixel,  SAMPLE_LIT_PIXEL_SHADER),
            T3D_COMMON_SET_ALL("shadow_vertex",                 SHADER_STAGE::kVertex, SHADOW_VERTEX_SHADER),
            T3D_COMMON_SET_ALL("forward_vertex",                SHADER_STAGE::kVertex, FORWARD_VERTEX_SHADER),
            T3D_COMMON_SET_ALL("forward_pixel",                 SHADER_STAGE::kPixel,  FORWARD_PIXEL_SHADER),
            T3D_COMMON_SET_ALL("skin_shadow_vertex",            SHADER_STAGE::kVertex, SKIN_SHADOW_VERTEX_SHADER),
            T3D_COMMON_SET_ALL("skin_forward_vertex",           SHADER_STAGE::kVertex, SKIN_FORWARD_VERTEX_SHADER),
            T3D_COMMON_SET_ALL("gpu_skin_shadow_vertex",        SHADER_STAGE::kVertex, GPU_SKIN_SHADOW_VERTEX_SHADER),
            T3D_COMMON_SET_ALL("gpu_skin_forward_vertex",       SHADER_STAGE::kVertex, GPU_SKIN_FORWARD_VERTEX_SHADER),
            T3D_COMMON_SET_ALL("postprocess_vertex",            SHADER_STAGE::kVertex, POSTPROCESS_VERTEX_SHADER),
            T3D_COMMON_SET_ALL("invert_pixel",                  SHADER_STAGE::kPixel,  INVERT_PIXEL_SHADER),
            T3D_COMMON_SET_ALL("tint_pixel",                    SHADER_STAGE::kPixel,  TINT_PIXEL_SHADER),
            T3D_COMMON_SET_ALL("grayscale_pixel",               SHADER_STAGE::kPixel,  GRAYSCALE_PIXEL_SHADER),
            T3D_COMMON_SET_DESKTOP("hdr_emissive_vertex",       SHADER_STAGE::kVertex, HDR_EMISSIVE_VERTEX_SHADER),
            T3D_COMMON_SET_DESKTOP("hdr_emissive_pixel",        SHADER_STAGE::kPixel,  HDR_EMISSIVE_PIXEL_SHADER),
            T3D_COMMON_SET_DESKTOP("hdr_bloom_prefilter_pixel", SHADER_STAGE::kPixel,  HDR_BLOOM_PREFILTER_PIXEL_SHADER),
            T3D_COMMON_SET_DESKTOP("hdr_bloom_downsample_pixel",SHADER_STAGE::kPixel,  HDR_BLOOM_DOWNSAMPLE_PIXEL_SHADER),
            T3D_COMMON_SET_DESKTOP("hdr_bloom_upsample_pixel",  SHADER_STAGE::kPixel,  HDR_BLOOM_UPSAMPLE_PIXEL_SHADER),
            T3D_COMMON_SET_DESKTOP("hdr_tonemap_pixel",         SHADER_STAGE::kPixel,  HDR_TONEMAP_PIXEL_SHADER),
            T3D_COMMON_SET_DESKTOP("srgb_pattern_pixel",        SHADER_STAGE::kPixel,  SRGB_PATTERN_PIXEL_SHADER),
            T3D_COMMON_SET_DESKTOP("srgb_composite_pixel",      SHADER_STAGE::kPixel,  SRGB_COMPOSITE_PIXEL_SHADER),
        };

        static_assert(
            sizeof(kCommonShaderSets) / sizeof(kCommonShaderSets[0]) == static_cast<size_t>(CommonSampleShader::kCount),
            "kCommonShaderSets must match CommonSampleShader enum entries");

        const SampleShaderSourceSet kInvalidShaderSet
        {
            "Common",
            "<invalid-common-shader>",
            SHADER_STAGE::kUnknown,
            {}, {}, {}, {}, {}, {}
        };

    #undef T3D_COMMON_SET_DESKTOP
    #undef T3D_COMMON_SET_ALL
    #undef T3D_COMMON_MSL_IOS_BLOB
    #undef T3D_COMMON_MSL_OSX_BLOB
    #undef T3D_COMMON_SPIRV_BLOB
    #undef T3D_COMMON_ESSL_BLOB
    #undef T3D_COMMON_GLSL_BLOB
    #undef T3D_COMMON_HLSL_BLOB
    }

    //--------------------------------------------------------------------------

    const SampleShaderSourceSet &getCommonSampleShaderSourceSet(CommonSampleShader id)
    {
        const uint32_t index = static_cast<uint32_t>(id);
        if (index >= static_cast<uint32_t>(CommonSampleShader::kCount))
        {
            return kInvalidShaderSet;
        }
        return kCommonShaderSets[index];
    }

    //--------------------------------------------------------------------------

    bool selectCommonSampleShaderSource(
        CommonSampleShader id,
        SampleShaderTarget target,
        SampleShaderSource &outSource,
        bool logOnMissing)
    {
        return selectSampleShaderSource(
            getCommonSampleShaderSourceSet(id), target, outSource, logOnMissing);
    }

    //--------------------------------------------------------------------------

    bool selectCommonSampleShaderSource(
        CommonSampleShader id,
        SampleShaderSource &outSource,
        bool logOnMissing)
    {
        return selectSampleShaderSource(
            getCommonSampleShaderSourceSet(id), outSource, logOnMissing);
    }

    //--------------------------------------------------------------------------

    ShaderVariantPtr createCommonSampleShaderVariant(
        CommonSampleShader id,
        bool logOnMissing)
    {
        return createSampleShaderVariant(
            getCommonSampleShaderSourceSet(id), logOnMissing);
    }

    //--------------------------------------------------------------------------

    ShaderVariantPtr createCommonSampleShaderVariant(
        CommonSampleShader id,
        ShaderKeyword &&keyword,
        bool logOnMissing)
    {
        SampleShaderSource source;
        if (!selectCommonSampleShaderSource(id, source, logOnMissing))
        {
            return nullptr;
        }
        return createSampleShaderVariant(source, std::move(keyword));
    }
}
