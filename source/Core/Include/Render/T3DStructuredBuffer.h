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


#ifndef __T3D_STRUCTURED_BUFFER_H__
#define __T3D_STRUCTURED_BUFFER_H__


#include "Render/T3DRenderBuffer.h"
#include "Render/T3DRenderBufferDesc.h"


namespace Tiny3D
{
    /**
     * \brief 结构化缓冲。create 先校验描述，RHI 资源在 onLoad 时创建
     * \remarks 本类不创建 SRV / UAV。GPU 权限交给基类保存，后端创建原生资源时读取 getGPUAccess()。
     */
    class T3D_ENGINE_API StructuredBuffer : public RenderBuffer
    {
    public:
        /**
         * \brief 校验描述的副本，合法则构造结构化缓冲
         * \param [in] desc : 结构化缓冲描述。本函数先拷贝再校验，kByteAddress 对 elementSize 的改写不会回写调用方
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲区用途。与 kGPUUnorderedAccess 冲突时本函数仍会成功，该位在基类构造里被清掉
         * \param [in] accMode : CPU 访问模式
         * \param [in] gpuAccess : GPU 访问权限，参与 validateDescriptor，并交给基类
         * \return 校验失败时打错误日志并返回 nullptr；否则返回新建对象。不在此处创建 RHI 资源
         */
        static StructuredBufferPtr create(const StructuredBufferDesc &desc, MemoryType memType,
            Usage usage, uint32_t accMode, uint32_t gpuAccess);

        /**
         * \brief 返回资源类型
         * \return Type::kStructuredBuffer
         */
        Type getType() const override;

        /// 返回构造后的描述。其中 buffer 的 Data 已被置空、DataSize 置 0
        const StructuredBufferDesc &getDescriptor() const { return mDesc; }

        /// 返回描述中的元素个数
        uint32_t getElementCount() const { return mDesc.elementCount; }

        /**
         * \brief 返回描述中的 elementSize
         * \return mDesc.elementSize。经 create 成功构造后，kByteAddress 的该值已被改为 4
         */
        uint32_t getElementSize() const { return mDesc.elementSize; }

        /**
         * \brief 描述是否带隐藏计数器或 Append/Consume 计数
         * \return hasCounter 或 isAppendConsume 为 true 时返回 true
         * \note copyStructureCount 要求源缓冲满足该条件
         */
        bool hasUAVCounter() const { return mDesc.hasCounter || mDesc.isAppendConsume; }

        /**
         * \brief 返回 GPU 侧字节大小
         * \return elementSize 与 elementCount 的乘积，不读取 CPU 镜像长度
         */
        size_t getGPUSizeInBytes() const override
        {
            return (size_t)mDesc.elementSize * mDesc.elementCount;
        }

    protected:
        /**
         * \brief 用描述中的 buffer 构造基类，再清空描述副本里的 buffer
         * \param [in] desc : 已通过 validateDescriptor 的描述，按值保存
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲区用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] gpuAccess : GPU 访问权限，交给基类校验后保存
         * \remarks CPU 数据的指针由基类 mBuffer 持有。构造结束时把 mDesc.buffer.Data 置空、
         *          DataSize 置 0，避免描述副本与基类别名同一块内存
         */
        StructuredBuffer(const StructuredBufferDesc &desc, MemoryType memType, Usage usage,
            uint32_t accMode, uint32_t gpuAccess);

        /// 默认析构，基类会释放 CPU 镜像
        ~StructuredBuffer() override = default;

        /**
         * \brief 校验描述，并把 kByteAddress 的 elementSize 改成 4
         * \param [in,out] desc : 待校验的描述。仅 kByteAddress 会改写 elementSize
         * \param [in] gpuAccess : GPU 访问权限。计数器或 Append/Consume 要求带 kGPUUnorderedAccess；
         *                         带 kGPUIndirectArgs 时总字节数必须是 4 的倍数
         * \return elementCount 为 0、kStructured 的 elementSize 为 0 或不是 4 的倍数、
         *         kTyped 的 format 为 E_PF_UNKNOWN 或 elementSize 为 0、同时设置 hasCounter 与 isAppendConsume、
         *         需要计数器却没有 kGPUUnorderedAccess，或 indirect 总字节数不是 4 的倍数时，打错误日志并返回 false；
         *         否则返回 true
         */
        static bool validateDescriptor(StructuredBufferDesc &desc, uint32_t gpuAccess);

        /**
         * \brief 用活动 RHI 上下文的 createStructuredBuffer 创建资源并写入 mRHIResource
         * \return 返回 true。不检查上下文或创建结果是否为空；活动上下文为空时会解引用
         */
        bool onLoad() override;

        /**
         * \brief 把 mRHIResource 置为 nullptr。原先非空时 release 该 RHI 资源
         * \return 返回 true
         */
        bool onUnload() override;

        /// 构造时保存的描述。buffer 的 Data 与 DataSize 已被清掉
        StructuredBufferDesc    mDesc {};
    };
}


#endif  /*__T3D_STRUCTURED_BUFFER_H__*/
