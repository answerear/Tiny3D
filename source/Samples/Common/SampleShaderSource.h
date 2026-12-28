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

#ifndef __SAMPLE_SHADER_SOURCE_H__
#define __SAMPLE_SHADER_SOURCE_H__

#include <Tiny3D.h>

#include <cstddef>
#include <cstdint>

namespace Tiny3D
{
    /**
     * \brief scc 离线生成的离散着色器目标后端
     * \remarks macOS Metal 与 iOS Metal 显式分开，不共用同一个 MSL 槽位
     */
    enum class SampleShaderTarget : uint32_t
    {
        kUnknown = 0,
        kHLSL,      ///< Direct3D 11 (-t hlsl)
        kGLSL,      ///< OpenGL 4 (-t glsl)
        kESSL,      ///< OpenGL ES 3 (-t essl)
        kSPIRV,     ///< Vulkan (-t spirv)
        kMslMacOS,  ///< macOS Metal (-t msl_macos)
        kMslIOS,    ///< iOS Metal (-t msl_ios)
    };

    /**
     * \brief 单个目标后端的内嵌原始负载视图
     * \remarks 文本负载的 size 不包含末尾 '\0'；SPIR-V 负载必须为 4 字节对齐的完整二进制字节流
     */
    struct SampleShaderBlob
    {
        const void *data {nullptr};
        size_t      size {0};

        bool isValid() const { return data != nullptr && size > 0; }
        const char *asChars() const { return static_cast<const char *>(data); }
    };

    /**
     * \brief 单个逻辑 Shader 在各目标后端上的内嵌源集合
     */
    struct SampleShaderSourceSet
    {
        const char      *sampleName {nullptr};
        const char      *shaderId   {nullptr};
        SHADER_STAGE     stage      {SHADER_STAGE::kUnknown};
        SampleShaderBlob hlsl       {};
        SampleShaderBlob glsl       {};
        SampleShaderBlob essl       {};
        SampleShaderBlob spirv      {};
        SampleShaderBlob mslMacOS   {};
        SampleShaderBlob mslIOS     {};
    };

    /**
     * \brief 按平台与 Renderer 选定后的具体着色器源码视图
     */
    struct SampleShaderSource
    {
        const char        *data     {nullptr}; ///< 指向静态内嵌源码文本或 SPIR-V 二进制数据
        size_t             size     {0};       ///< 有效字节长度（文本不含末尾 '\0'）
        SHADER_STAGE       stage    {SHADER_STAGE::kUnknown};
        SHADER_LANGUAGE    language {SHADER_LANGUAGE::kUnknown};
        SampleShaderTarget target   {SampleShaderTarget::kUnknown};

        bool isValid() const
        {
            return data != nullptr
                && size > 0
                && stage != SHADER_STAGE::kUnknown
                && language != SHADER_LANGUAGE::kUnknown
                && target != SampleShaderTarget::kUnknown;
        }
    };

    /// 由编译期字符串字面量构造文本负载（长度不含末尾 '\0'）
    template <size_t N>
    constexpr SampleShaderBlob makeTextShaderBlob(const char (&literal)[N])
    {
        return SampleShaderBlob { literal, (N > 0) ? (N - 1) : 0 };
    }

    /// 由以 '\0' 结尾的文本指针构造文本负载（仅用于文本，长度不含末尾 '\0'）
    SampleShaderBlob makeTextShaderBlob(const char *str);

    /// 由编译期字节数组构造二进制（SPIR-V）负载（绝不使用 strlen）
    template <size_t N>
    constexpr SampleShaderBlob makeBinaryShaderBlob(const unsigned char (&bytes)[N])
    {
        return SampleShaderBlob { bytes, N };
    }

    /// 由显式指针与长度构造二进制（SPIR-V）负载
    constexpr SampleShaderBlob makeBinaryShaderBlob(const unsigned char *bytes, size_t byteSize)
    {
        return SampleShaderBlob { bytes, byteSize };
    }

    /// 返回目标后端的可读名称（用于日志与诊断）
    const char *getSampleShaderTargetName(SampleShaderTarget target);

    /// 返回管线阶段的可读名称（用于日志与诊断）
    const char *getSampleShaderStageName(SHADER_STAGE stage);

    /// 将 SampleShaderTarget 映射为引擎 SHADER_LANGUAGE
    SHADER_LANGUAGE getSampleShaderLanguage(SampleShaderTarget target);

    /**
     * \brief 按显式平台标志与 Renderer 名称解析精确目标后端
     * \remarks 未知 Renderer 明确返回 kUnknown，绝不静默回退为 HLSL
     */
    SampleShaderTarget resolveSampleShaderTargetForPlatform(
        const String &rendererName,
        bool isMacOS,
        bool isIOS);

    /// 按当前编译平台与 Renderer 名称解析精确目标后端
    SampleShaderTarget resolveSampleShaderTarget(const String &rendererName);

    /// 按当前活动 RHI Renderer 解析精确目标后端
    SampleShaderTarget getActiveSampleShaderTarget();

    /**
     * \brief 按显式 target 从内嵌源集合中选择着色器数据
     * \param [in]  set          : 逻辑 Shader 的多后端内嵌集合
     * \param [in]  target       : 目标后端
     * \param [out] outSource    : 选中的数据指针、长度、阶段和语言；失败时置空
     * \param [in]  logOnMissing : 缺失目标或格式非法时是否打印错误日志
     * \return 成功返回 true；缺失或非法返回 false
     */
    bool selectSampleShaderSource(
        const SampleShaderSourceSet &set,
        SampleShaderTarget target,
        SampleShaderSource &outSource,
        bool logOnMissing = true);

    /**
     * \brief 按当前活动 RHI Renderer 从内嵌源集合中选择着色器数据
     * \remarks 若无活动 Renderer 或后端未知/缺失，打印含 Sample/Shader/Stage/Renderer 的日志并返回 false
     */
    bool selectSampleShaderSource(
        const SampleShaderSourceSet &set,
        SampleShaderSource &outSource,
        bool logOnMissing = true);

    /**
     * \brief 从已选定的 SampleShaderSource 创建未反射、未编译的 ShaderVariant
     * \remarks 使用空关键字；保留调用方对 reflect() / compile() / Pass 组装的完整控制
     */
    ShaderVariantPtr createSampleShaderVariant(const SampleShaderSource &source);

    /**
     * \brief 从已选定的 SampleShaderSource 与自定义关键字创建未反射、未编译的 ShaderVariant
     */
    ShaderVariantPtr createSampleShaderVariant(
        const SampleShaderSource &source,
        ShaderKeyword &&keyword);

    /**
     * \brief 便捷助手：按显式 target 选择数据并创建 ShaderVariant
     */
    ShaderVariantPtr createSampleShaderVariant(
        const SampleShaderSourceSet &set,
        SampleShaderTarget target,
        bool logOnMissing = true);

    /**
     * \brief 便捷助手：按当前活动 RHI Renderer 选择数据并创建 ShaderVariant
     */
    ShaderVariantPtr createSampleShaderVariant(
        const SampleShaderSourceSet &set,
        bool logOnMissing = true);
}

#endif /*__SAMPLE_SHADER_SOURCE_H__*/
