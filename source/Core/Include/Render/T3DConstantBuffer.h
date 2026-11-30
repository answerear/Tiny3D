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


#ifndef __T3D_CONSTANT_BUFFER_H__
#define __T3D_CONSTANT_BUFFER_H__


#include "Render/T3DRenderBuffer.h"


namespace Tiny3D
{
    /**
     * \brief 常量缓冲。create 只保存名称与绑定槽，RHI 资源在 onLoad 时创建
     */
    class T3D_ENGINE_API ConstantBuffer : public RenderBuffer
    {
    public:
        /**
         * \brief 构造常量缓冲，不创建 RHI 资源
         * \param [in] name : 名称，原样保存到 mName
         * \param [in] binding : 绑定槽，原样保存
         * \param [in] buffer : 初始 CPU 数据，所有权规则见 RenderBuffer 构造函数
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲区用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] gpuAccess : GPU 访问权限，默认 kGPUNone。与 usage 冲突的 kGPUUnorderedAccess 由基类清掉
         * \return 新建的 ConstantBuffer 智能指针
         * \remarks RHI 资源由 RenderResourceManager::postLoad 调用 onLoad 创建。
         *          GL4 按该名称绑定 cbuffer，GLES3 用它作为待绑定 UBO 的键
         */
        static ConstantBufferPtr create(const String &name, uint32_t binding, const Buffer &buffer, MemoryType memType, Usage usage, uint32_t accMode, uint32_t gpuAccess = kGPUNone);
        
        /// 默认析构，基类会释放 CPU 镜像
        ~ConstantBuffer() override = default;

        /**
         * \brief 返回资源类型
         * \return Type::kConstantBuffer
         */
        Type getType() const override;

        /// 返回构造时保存的名称
        const String &getName() const { return mName; }

        /// 返回构造时保存的绑定槽
        uint32_t getBinding() const { return mBinding; }
        
    protected:
        /**
         * \brief 保存名称与绑定槽，其余参数转交给 RenderBuffer
         * \param [in] name : 名称，原样保存
         * \param [in] binding : 绑定槽，原样保存
         * \param [in] buffer : 初始 CPU 数据，所有权规则见 RenderBuffer 构造函数
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲区用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] gpuAccess : GPU 访问权限，默认 kGPUNone，由基类校验后保存
         */
        ConstantBuffer(const String &name, uint32_t binding, const Buffer &buffer, MemoryType memType, Usage usage, uint32_t accMode, uint32_t gpuAccess = kGPUNone);

        /**
         * \brief 用活动 RHI 上下文的 createConstantBuffer 创建资源并写入 mRHIResource
         * \return 返回 true。不检查上下文或创建结果是否为空；活动上下文为空时会解引用
         */
        bool onLoad() override;

        /**
         * \brief 把 mRHIResource 置为 nullptr。原先非空时 release 该 RHI 资源
         * \return 返回 true
         */
        bool onUnload() override;

        String  mName {};
        uint32_t mBinding {0};
    };
}


#endif  /*__T3D_CONSTANT_BUFFER_H__*/
