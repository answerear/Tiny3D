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


#ifndef __T3D_MULTISAMPLER_DESC_H__
#define __T3D_MULTISAMPLER_DESC_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief 多重采样的数量与质量
     * \remarks PixelBuffer2DDesc::sampleDesc 与 RenderWindowDesc::MSAA 保存它。本结构没有方法
     */
    TSTRUCT()
    struct T3D_ENGINE_API MultisamplerDesc
    {
        /// 采样数，默认 1。checkRenderTextureLayout 在大于 1 时要求单层、非立方体且只有一个 mip。D3D11 与 GL4 的渲染纹理把 0 提升为 1。GL4 窗口先用 std::max(Count, 1)，请求值不支持时再逐级减半
        TPROPERTY()
        uint32_t    Count {1};
        /// 质量等级，默认 0。D3D11 渲染纹理在 Count 为 0 时把质量写成 0；Count 非 0 且 CheckMultisampleQualityLevels 成功且等级数大于 0 时写成该数量减 1，查询失败或等级数为 0 则创建失败。createPixelBuffer2D 经映射保留原 Quality，只把 Count 提升到至少 1
        TPROPERTY()
        uint32_t    Quality {0};
    };
}


#endif  /*__T3D_MULTISAMPLER_DESC_H__*/
