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

#include "SampleShaderSource.h"

#include <cstring>

#ifndef LOG_TAG_APP
#define LOG_TAG_APP "APP"
#endif

namespace Tiny3D
{
    namespace
    {
        constexpr size_t kSpirvHeaderBytes = 20;

        const char *safeName(const char *name, const char *fallback)
        {
            return (name != nullptr && name[0] != '\0') ? name : fallback;
        }

        const SampleShaderBlob &pickBlobForTarget(
            const SampleShaderSourceSet &set,
            SampleShaderTarget target)
        {
            static const SampleShaderBlob kEmptyBlob {};
            switch (target)
            {
            case SampleShaderTarget::kHLSL:     return set.hlsl;
            case SampleShaderTarget::kGLSL:     return set.glsl;
            case SampleShaderTarget::kESSL:     return set.essl;
            case SampleShaderTarget::kSPIRV:    return set.spirv;
            case SampleShaderTarget::kMslMacOS: return set.mslMacOS;
            case SampleShaderTarget::kMslIOS:   return set.mslIOS;
            case SampleShaderTarget::kUnknown:
            default:                            return kEmptyBlob;
            }
        }

        bool validateSpirvBlob(const SampleShaderBlob &blob, const char *&outReason)
        {
            if (blob.data == nullptr || blob.size < kSpirvHeaderBytes)
            {
                outReason = "SPIR-V payload is smaller than 20-byte header";
                return false;
            }
            if ((blob.size % 4) != 0)
            {
                outReason = "SPIR-V payload size is not 4-byte aligned";
                return false;
            }
            if ((reinterpret_cast<uintptr_t>(blob.data) % 4) != 0)
            {
                outReason = "SPIR-V payload pointer is not 4-byte aligned";
                return false;
            }
            const auto *bytes = static_cast<const unsigned char *>(blob.data);
            if (bytes[0] != 0x03 || bytes[1] != 0x02 || bytes[2] != 0x23 || bytes[3] != 0x07)
            {
                outReason = "SPIR-V magic number mismatch (expected 0x07230203)";
                return false;
            }
            outReason = nullptr;
            return true;
        }
    }

    //--------------------------------------------------------------------------

    SampleShaderBlob makeTextShaderBlob(const char *str)
    {
        if (str == nullptr)
        {
            return SampleShaderBlob { nullptr, 0 };
        }
        return SampleShaderBlob { str, std::strlen(str) };
    }

    //--------------------------------------------------------------------------

    const char *getSampleShaderTargetName(SampleShaderTarget target)
    {
        switch (target)
        {
        case SampleShaderTarget::kHLSL:     return "hlsl";
        case SampleShaderTarget::kGLSL:     return "glsl";
        case SampleShaderTarget::kESSL:     return "essl";
        case SampleShaderTarget::kSPIRV:    return "spirv";
        case SampleShaderTarget::kMslMacOS: return "msl_macos";
        case SampleShaderTarget::kMslIOS:   return "msl_ios";
        case SampleShaderTarget::kUnknown:
        default:                            return "unknown";
        }
    }

    //--------------------------------------------------------------------------

    const char *getSampleShaderStageName(SHADER_STAGE stage)
    {
        switch (stage)
        {
        case SHADER_STAGE::kVertex:   return "vertex";
        case SHADER_STAGE::kPixel:    return "fragment";
        case SHADER_STAGE::kCompute:  return "compute";
        case SHADER_STAGE::kGeometry: return "geometry";
        case SHADER_STAGE::kHull:     return "hull";
        case SHADER_STAGE::kDomain:   return "domain";
        case SHADER_STAGE::kUnknown:
        case SHADER_STAGE::kMax:
        default:                      return "unknown";
        }
    }

    //--------------------------------------------------------------------------

    SHADER_LANGUAGE getSampleShaderLanguage(SampleShaderTarget target)
    {
        switch (target)
        {
        case SampleShaderTarget::kHLSL:     return SHADER_LANGUAGE::kHLSL;
        case SampleShaderTarget::kGLSL:     return SHADER_LANGUAGE::kGLSL;
        case SampleShaderTarget::kESSL:     return SHADER_LANGUAGE::kESSL;
        case SampleShaderTarget::kSPIRV:    return SHADER_LANGUAGE::kSPIRV;
        case SampleShaderTarget::kMslMacOS:
        case SampleShaderTarget::kMslIOS:   return SHADER_LANGUAGE::kMSL;
        case SampleShaderTarget::kUnknown:
        default:                            return SHADER_LANGUAGE::kUnknown;
        }
    }

    //--------------------------------------------------------------------------

    SampleShaderTarget resolveSampleShaderTargetForPlatform(
        const String &rendererName,
        bool isMacOS,
        bool isIOS)
    {
        if (rendererName == RHIRenderer::DIRECT3D11
            || rendererName == RHIRenderer::DIRECT3D11_CONSOLE)
        {
            return SampleShaderTarget::kHLSL;
        }
        if (rendererName == RHIRenderer::OPENGL4
            || rendererName == RHIRenderer::OPENGL4_CONSOLE)
        {
            return SampleShaderTarget::kGLSL;
        }
        if (rendererName == RHIRenderer::OPENGLES3)
        {
            return SampleShaderTarget::kESSL;
        }
        if (rendererName == RHIRenderer::VULKAN
            || rendererName == RHIRenderer::VULKAN_CONSOLE)
        {
            return SampleShaderTarget::kSPIRV;
        }
        if (rendererName == RHIRenderer::METAL)
        {
            if (isIOS && !isMacOS)
            {
                return SampleShaderTarget::kMslIOS;
            }
            if (isMacOS && !isIOS)
            {
                return SampleShaderTarget::kMslMacOS;
            }
            return SampleShaderTarget::kUnknown;
        }
        // 明确不将未知/不支持的后端默认映射为 HLSL
        return SampleShaderTarget::kUnknown;
    }

    //--------------------------------------------------------------------------

    SampleShaderTarget resolveSampleShaderTarget(const String &rendererName)
    {
#if defined(T3D_OS_IOS)
        constexpr bool kIsMacOS = false;
        constexpr bool kIsIOS = true;
#elif defined(T3D_OS_OSX)
        constexpr bool kIsMacOS = true;
        constexpr bool kIsIOS = false;
#else
        constexpr bool kIsMacOS = false;
        constexpr bool kIsIOS = false;
#endif
        return resolveSampleShaderTargetForPlatform(rendererName, kIsMacOS, kIsIOS);
    }

    //--------------------------------------------------------------------------

    SampleShaderTarget getActiveSampleShaderTarget()
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            return SampleShaderTarget::kUnknown;
        }
        return resolveSampleShaderTarget(renderer->getName());
    }

    //--------------------------------------------------------------------------

    bool selectSampleShaderSource(
        const SampleShaderSourceSet &set,
        SampleShaderTarget target,
        SampleShaderSource &outSource,
        bool logOnMissing)
    {
        outSource = {};

        const char *sample = safeName(set.sampleName, "<unknown-sample>");
        const char *shader = safeName(set.shaderId, "<unknown-shader>");
        const char *stage = getSampleShaderStageName(set.stage);
        const char *targetName = getSampleShaderTargetName(target);

        if (set.stage == SHADER_STAGE::kUnknown || set.stage == SHADER_STAGE::kMax)
        {
            if (logOnMissing)
            {
                T3D_LOG_ERROR(LOG_TAG_APP,
                    "SampleShaderSource: invalid shader stage for sample=[%s] shader=[%s] target=[%s].",
                    sample, shader, targetName);
            }
            return false;
        }

        const SHADER_LANGUAGE lang = getSampleShaderLanguage(target);
        if (target == SampleShaderTarget::kUnknown || lang == SHADER_LANGUAGE::kUnknown)
        {
            if (logOnMissing)
            {
                T3D_LOG_ERROR(LOG_TAG_APP,
                    "SampleShaderSource: unsupported or unknown target [%s] for sample=[%s] shader=[%s] stage=[%s].",
                    targetName, sample, shader, stage);
            }
            return false;
        }

        const SampleShaderBlob &blob = pickBlobForTarget(set, target);
        if (!blob.isValid())
        {
            if (logOnMissing)
            {
                T3D_LOG_ERROR(LOG_TAG_APP,
                    "SampleShaderSource: missing embedded shader source for sample=[%s] shader=[%s] stage=[%s] target=[%s].",
                    sample, shader, stage, targetName);
            }
            return false;
        }

        if (target == SampleShaderTarget::kSPIRV)
        {
            const char *reason = nullptr;
            if (!validateSpirvBlob(blob, reason))
            {
                if (logOnMissing)
                {
                    T3D_LOG_ERROR(LOG_TAG_APP,
                        "SampleShaderSource: invalid SPIR-V data (%s) for sample=[%s] shader=[%s] stage=[%s] target=[%s].",
                        reason, sample, shader, stage, targetName);
                }
                return false;
            }
        }

        outSource.data = blob.asChars();
        outSource.size = blob.size;
        outSource.stage = set.stage;
        outSource.language = lang;
        outSource.target = target;
        return true;
    }

    //--------------------------------------------------------------------------

    bool selectSampleShaderSource(
        const SampleShaderSourceSet &set,
        SampleShaderSource &outSource,
        bool logOnMissing)
    {
        outSource = {};

        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            if (logOnMissing)
            {
                T3D_LOG_ERROR(LOG_TAG_APP,
                    "SampleShaderSource: no active RHI renderer for sample=[%s] shader=[%s] stage=[%s].",
                    safeName(set.sampleName, "<unknown-sample>"),
                    safeName(set.shaderId, "<unknown-shader>"),
                    getSampleShaderStageName(set.stage));
            }
            return false;
        }

        const String &rendererName = renderer->getName();
        const SampleShaderTarget target = resolveSampleShaderTarget(rendererName);
        if (target == SampleShaderTarget::kUnknown)
        {
            if (logOnMissing)
            {
                T3D_LOG_ERROR(LOG_TAG_APP,
                    "SampleShaderSource: unsupported RHI renderer [%s] for sample=[%s] shader=[%s] stage=[%s].",
                    rendererName.c_str(),
                    safeName(set.sampleName, "<unknown-sample>"),
                    safeName(set.shaderId, "<unknown-shader>"),
                    getSampleShaderStageName(set.stage));
            }
            return false;
        }

        return selectSampleShaderSource(set, target, outSource, logOnMissing);
    }

    //--------------------------------------------------------------------------

    ShaderVariantPtr createSampleShaderVariant(
        const SampleShaderSource &source,
        ShaderKeyword &&keyword)
    {
        if (!source.isValid())
        {
            return nullptr;
        }

        ShaderVariantPtr variant = ShaderVariant::create(
            std::move(keyword), source.data, source.size);
        if (variant == nullptr)
        {
            return nullptr;
        }

        variant->setShaderStage(source.stage);
        variant->setLanguage(source.language);
        return variant;
    }

    //--------------------------------------------------------------------------

    ShaderVariantPtr createSampleShaderVariant(const SampleShaderSource &source)
    {
        ShaderKeyword kw;
        kw.addKeyword("");
        kw.generate();
        return createSampleShaderVariant(source, std::move(kw));
    }

    //--------------------------------------------------------------------------

    ShaderVariantPtr createSampleShaderVariant(
        const SampleShaderSourceSet &set,
        SampleShaderTarget target,
        bool logOnMissing)
    {
        SampleShaderSource source;
        if (!selectSampleShaderSource(set, target, source, logOnMissing))
        {
            return nullptr;
        }
        return createSampleShaderVariant(source);
    }

    //--------------------------------------------------------------------------

    ShaderVariantPtr createSampleShaderVariant(
        const SampleShaderSourceSet &set,
        bool logOnMissing)
    {
        SampleShaderSource source;
        if (!selectSampleShaderSource(set, source, logOnMissing))
        {
            return nullptr;
        }
        return createSampleShaderVariant(source);
    }
}
