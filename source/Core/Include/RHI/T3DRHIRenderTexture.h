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


#ifndef __T3D_RHI_RENDER_TEXTURE_H__
#define __T3D_RHI_RENDER_TEXTURE_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "RHI/T3DRHIResource.h"


namespace Tiny3D
{
    /**
     * \brief RHI 层渲染纹理抽象基类
     * \remarks 当前仓库中无具体派生类，RHIContext::createRenderTexture 实际返回 RHIPixelBuffer2DPtr
     */
    class T3D_ENGINE_API RHIRenderTexture : public RHIResource
    {
    public:
        /// 默认虚析构
        ~RHIRenderTexture() override = default;

        /**
         * \brief 返回本资源的 RHI 类型标识
         * \return 固定返回 ResourceType::kRenderTexture
         */
        ResourceType getResourceType() const override { return ResourceType::kRenderTexture; }

    protected:
        /// 受保护默认构造
        RHIRenderTexture() = default;
    };
}


#endif  /*__T3D_RHI_RENDER_TEXTURE_H__*/
