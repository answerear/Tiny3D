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

#ifndef __SAMPLE_SHADERS_H__
#define __SAMPLE_SHADERS_H__

#include "SampleShaderSource.h"

namespace Tiny3D
{
    /**
     * \brief 公共 Sample 内嵌着色器逻辑标识（与 source/Tools/SampleShaderEmbedder/shaders.json Common 组一一对应）
     */
    enum class CommonSampleShader : uint32_t
    {
        kSampleVS = 0,
        kSamplePS,
        kSampleLitVS,
        kSampleLitPS,
        kShadowVS,
        kForwardVS,
        kForwardPS,
        kSkinShadowVS,
        kSkinForwardVS,
        kGpuSkinShadowVS,
        kGpuSkinForwardVS,
        kPostProcessVS,
        kInvertPS,
        kTintPS,
        kGrayscalePS,
        kHdrEmissiveVS,
        kHdrEmissivePS,
        kHdrBloomPrefilterPS,
        kHdrBloomDownsamplePS,
        kHdrBloomUpsamplePS,
        kHdrTonemapPS,
        kSrgbPatternPS,
        kSrgbCompositePS,
        kCount,
    };

    /**
     * \brief 获取指定公共 Shader 的多后端内嵌源集合
     */
    const SampleShaderSourceSet &getCommonSampleShaderSourceSet(CommonSampleShader id);

    /**
     * \brief 按显式目标后端选择公共 Shader 源码视图
     */
    bool selectCommonSampleShaderSource(
        CommonSampleShader id,
        SampleShaderTarget target,
        SampleShaderSource &outSource,
        bool logOnMissing = true);

    /**
     * \brief 按当前活动 RHI Renderer 选择公共 Shader 源码视图
     */
    bool selectCommonSampleShaderSource(
        CommonSampleShader id,
        SampleShaderSource &outSource,
        bool logOnMissing = true);

    /**
     * \brief 按当前活动 RHI Renderer 创建使用默认空关键字的未编译 ShaderVariant
     */
    ShaderVariantPtr createCommonSampleShaderVariant(
        CommonSampleShader id,
        bool logOnMissing = true);

    /**
     * \brief 按当前活动 RHI Renderer 创建使用自定义关键字的未编译 ShaderVariant
     */
    ShaderVariantPtr createCommonSampleShaderVariant(
        CommonSampleShader id,
        ShaderKeyword &&keyword,
        bool logOnMissing = true);
}

#endif /*__SAMPLE_SHADERS_H__*/
