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


#ifndef __T3D_RENDER_BUFFER_H__
#define __T3D_RENDER_BUFFER_H__


#include "Render/T3DRenderResource.h"
#include "Render/T3DRenderConstant.h"


namespace Tiny3D
{
    /// readData 异步重载的完成回调。形参为字节数和目标内存。当前该重载不会调用它
    using RenderBuffeReadCallback = TFunction<void(size_t size, void *dst)>;
    
    /**
     * \brief 渲染缓冲基类，持有 CPU 镜像并提供读写与 GPU 读回
     */
    class T3D_ENGINE_API RenderBuffer : public RenderResource
    {
    public:
        /**
         * \brief 从 CPU 镜像把一段数据拷到 dst
         * \param [in] offset : 起始字节偏移
         * \param [in] size : 请求读取的字节数
         * \param [out] dst : 目标内存。本函数不检查空指针，调用方需保证可写入
         * \return 实际拷贝的字节数。仅当 usage 为 kStatic 且内存类型不是 kVRAM 时读取：
         *         offset + size 不超过 DataSize 时返回 size，否则返回 DataSize - offset。
         *         不满足上述条件时返回 0。不检查 offset 是否超过 DataSize；
         *         超过时 size_t 减法回绕，仍按回绕后的长度 memcpy
         */
        virtual size_t readData(size_t offset, size_t size, void *dst);

        /**
         * \brief 做异步读回的前置校验；通过后不发起读回，也不调用 callback
         * \param [in] offset : 起始字节偏移，当前实现未使用
         * \param [in] size : 请求读取的字节数，当前实现未使用
         * \param [in] callback : 完成回调，当前实现不会调用
         * \return usage 为 kStatic，或内存类型为 kRAM 时，返回 T3D_ERR_RENDER_BUFFER_READ_SYNC；
         *         访问模式不含 kCPURead 时返回 T3D_ERR_FAIL；其余情况返回 T3D_OK
         * \note 回调式读回尚未实现。要把 GPU 数据取回 CPU，使用 map / unmap。
         */
        virtual TResult readData(size_t offset, size_t size, RenderBuffeReadCallback callback);

        /**
         * \brief 让活动 RHI 上下文发起本缓冲的 GPU→CPU 读回
         * \param [in] offset : 起始字节偏移，原样传给 RHIContext::map
         * \param [in] size : 读回字节数，原样传给 RHIContext::map。该接口约定 0 表示从 offset 读到缓冲末尾
         * \return 没有活动 RHI 上下文，或创建时未带 kCPURead 时，打错误日志并返回 ReadbackHandle::invalid()；
         *         否则返回上下文 map 的结果
         * \remarks RHIContext::map 只把拷贝录进当前命令流，立即返回。该接口要求在 beginRender / endRender
         *          之间调用（应用层为 onRender），配对的 unmap 在 endRender 之后（onPostRender）。
         */
        ReadbackHandle map(size_t offset = 0, size_t size = 0);

        /**
         * \brief 把 map 的票据交给活动 RHI 上下文完成读回
         * \param [in] handle : map 返回的票据
         * \param [out] dst : 传给 RHIContext::unmap 的输出缓冲。成功时由该接口分配并填充，调用方负责 release()
         * \return 没有活动 RHI 上下文时返回 T3D_ERR_INVALID_POINTER；否则返回上下文 unmap 的结果
         * \warning RHIContext::unmap 会阻塞等待 GPU，用于验证或截帧，不要放进游戏热路径
         */
        TResult unmap(ReadbackHandle handle, Buffer &dst);

        /**
         * \brief 经 RHI 写入 buffer，并在 CPU 镜像指针非空时同步这一段
         * \param [in] offset : 目标缓冲的起始字节偏移，同时传给 RHIContext::writeBuffer
         * \param [in] buffer : 待写入数据，整体传给 RHIContext::writeBuffer
         * \param [in] discardWholeBuffer : 原样传给 RHIContext::writeBuffer；为 true 时 offset 须为 0；
         *                                  对动态常量缓冲传 false 时要求 supportsConstantBufferNoOverwrite == true
         * \return 写入成功返回 buffer.DataSize。usage 为 kImmutable、访问模式不含 kCPUWrite、
         *         buffer.Data 为空或 DataSize 为 0、无活动 RHI 上下文、范围超出缓冲容量，
         *         或 writeBuffer 失败（含不支持动态 CB NO_OVERWRITE）时返回 0，且保持 CPU 镜像不变
         * \remarks 成功且 CPU 镜像指针非空、区间在镜像容量内时，从 offset 拷入镜像，不修改 DataSize
         */
        virtual size_t writeData(size_t offset, const Buffer &buffer, bool discardWholeBuffer = false);

        /**
         * \brief 从另一块 RenderBuffer 拷贝指定区间
         * \param [in] srcBuffer : 源缓冲，当前实现未使用
         * \param [in] srcOffset : 源起始偏移，当前实现未使用
         * \param [in] dstOffset : 目标起始偏移，当前实现未使用
         * \param [in] size : 拷贝字节数，当前实现未使用
         * \param [in] discardWholeBuffer : 是否丢弃整个目标缓冲，当前实现未使用
         * \return 始终返回 0
         * \note 尚未实现
         */
        virtual size_t copyData(RenderBufferPtr srcBuffer, size_t srcOffset, size_t dstOffset, size_t size, bool discardWholeBuffer = false);

        /**
         * \brief 从另一块 RenderBuffer 拷贝全部数据
         * \param [in] srcBuffer : 源缓冲，当前实现未使用
         * \return 始终返回 0
         * \note 尚未实现
         */
        virtual size_t copyData(RenderBufferPtr srcBuffer);

        /// 返回 CPU 镜像
        const Buffer &getBuffer() const { return mBuffer; }

        /// 返回 CPU 镜像的 DataSize
        size_t getBufferSize() const { return mBuffer.DataSize; }

        /**
         * \brief 返回 GPU 侧字节大小
         * \return 默认等于 CPU 镜像的 DataSize
         * \remarks 派生类可改写。StructuredBuffer 改为 elementSize * elementCount，
         *          indirect 参数的越界检查读的是这个值
         */
        virtual size_t getGPUSizeInBytes() const { return mBuffer.DataSize; }

        /// 返回构造时保存的内存驻留类型
        MemoryType getMemoryType() const { return mMemoryType; }
        
        /// 返回构造时保存的缓冲区用途
        Usage getUsage() const { return mUsage; }
        
        /// 返回构造时保存的 CPU 访问模式
        uint32_t getCPUAccessMode() const { return mAccessMode; }

        /**
         * \brief 返回构造时经 validateGPUAccess 修正后的 GPU 访问权限
         * \return GPUAccessFlags 组合
         * \remarks 后端创建原生资源时读取该值
         */
        uint32_t getGPUAccess() const { return mGPUAccess; }
        
    protected:
        /**
         * \brief 保存用途与访问权限，并建立 CPU 镜像
         * \param [in] buffer : 初始数据。内存类型为 kBoth 时按 DataSize 分配新数组并拷贝，不检查 Data 是否为空；
         *                      其他类型直接保存 Data 指针，析构时 release() 会释放这块内存
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲区用途
         * \param [in] accMode : CPU 访问模式，原样保存
         * \param [in] gpuAccess : GPU 访问权限，先经 validateGPUAccess 再保存，默认 kGPUNone
         */
        RenderBuffer(const Buffer &buffer, MemoryType memType, Usage usage, uint32_t accMode,
            uint32_t gpuAccess = kGPUNone);

        /**
         * \brief 析构时 release() CPU 镜像
         */
        ~RenderBuffer() override;

        /**
         * \brief 去掉与 usage 冲突的 kGPUUnorderedAccess
         * \param [in] gpuAccess : 待校验的 GPUAccessFlags 组合
         * \param [in] usage : 缓冲区用途
         * \return 带 kGPUUnorderedAccess 且 usage 为 kImmutable、kDynamic 或 kCopy 时，
         *         打错误日志并清掉该位；其余位原样返回
         */
        static uint32_t validateGPUAccess(uint32_t gpuAccess, Usage usage);
        
        Buffer      mBuffer {};
        MemoryType  mMemoryType {MemoryType::kVRAM};
        Usage       mUsage {Usage::kStatic};
        uint32_t    mAccessMode {kCPUNone};
        /// 经 validateGPUAccess 修正后保存的 GPU 访问权限
        uint32_t    mGPUAccess {kGPUNone};
    };
}


#endif  /*__T3D_RENDER_BUFFER_H__*/
