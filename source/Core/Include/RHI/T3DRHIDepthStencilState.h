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


#ifndef __T3D_RHI_DEPTH_STENCIL_STATE_H__
#define __T3D_RHI_DEPTH_STENCIL_STATE_H__


#include "RHI/T3DRHIResource.h"


namespace Tiny3D
{
    /**
     * \brief 深度/模板状态的 RHI 资源基类。无数据成员，构造函数体为空
     * \remarks 未覆盖 RHIResource::getNativeObject，本类仍是抽象类
     */
    class T3D_ENGINE_API RHIDepthStencilState : public RHIResource
    {
    public:
        /**
         * \brief 覆盖基类实现，固定返回深度/模板状态类型
         * \return ResourceType::kDepthStencilState
         */
        ResourceType getResourceType() const override
        {
            return ResourceType::kDepthStencilState;
        }

    protected:
        /**
         * \brief 空构造。访问级别为 protected，仅派生类可调用
         */
        RHIDepthStencilState();
    };
}


#endif  /*__T3D_RHI_DEPTH_STENCIL_STATE_H__*/
