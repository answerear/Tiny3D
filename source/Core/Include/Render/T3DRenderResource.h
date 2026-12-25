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


#ifndef __T3D_RENDER_RESOURCE_H__
#define __T3D_RENDER_RESOURCE_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "RHI/T3DRHIResource.h"


namespace Tiny3D
{
    /**
     * \brief 渲染资源基类，保存底层 RHI 资源指针与调试名称，并定义加载/卸载回调接口
     */
    TCLASS()
    class T3D_ENGINE_API RenderResource : public Object
    {
        friend class RenderResourceManager;
        
        TRTTI_ENABLE(Object)
        TRTTI_FRIEND

    public:
        /**
         * \brief 渲染资源具体类型标识，由派生类在 getType() 中返回
         * \remarks 为避免既有日志中的数值含义发生漂移，新增枚举项须追加在末尾
         */
        enum class Type : uint32_t
        {
            /// 无效或未指定类型（数值 0）
            kNone = 0,
            /// 混合状态
            kBlendState,
            /// 深度/模板状态
            kDepthStencilState,
            /// 光栅化状态
            kRasterizerState,
            /// 采样器状态
            kSamplerState,
            /// 顶点缓冲
            kVertexBuffer,
            /// 索引缓冲
            kIndexBuffer,
            /// 一维像素缓冲
            kPixelBuffer1D,
            /// 二维像素缓冲
            kPixelBuffer2D,
            /// 三维像素缓冲
            kPixelBuffer3D,
            /// 立方体贴图像素缓冲
            kPixelBufferCubemap,
            /// 常量缓冲
            kConstantBuffer,
            /// 顶点声明
            kVertexDeclaration,
            // 新增类型一律追加在末尾，避免既有日志里已出现过的数值含义漂移
            /// 结构化缓冲
            kStructuredBuffer,
        };
        
        /// 默认析构
        ~RenderResource() override = default;

        /**
         * \brief 返回派生类对应的渲染资源类型
         * \return 派生类实现的 Type 枚举值
         */
        virtual Type getType() const = 0;

        /// 获取底层 RHI 资源指针；onLoad 之前或 onUnload 之后为 nullptr
        RHIResourcePtr getRHIResource() const { return mRHIResource; }

        /// 获取底层 RHI 资源创建状态；无底层资源时返回 kFailed
        RHIResource::CreationState getCreationState() const
        {
            return mRHIResource != nullptr ? mRHIResource->getCreationState() : RHIResource::CreationState::kFailed;
        }

        /// 获取底层 RHI 资源创建失败错误码；无底层资源时返回 T3D_ERR_INVALID_POINTER
        TResult getCreationError() const
        {
            return mRHIResource != nullptr ? mRHIResource->getCreationError() : T3D_ERR_INVALID_POINTER;
        }

        /// 底层 RHI 资源是否存在且已就绪
        bool isRHIResourceReady() const { return mRHIResource != nullptr && mRHIResource->isReady(); }

        /// 底层 RHI 资源是否存在且仍在 RHI 线程队列中等待创建
        bool isRHIResourcePending() const { return mRHIResource != nullptr && mRHIResource->isPending(); }

        /// 底层 RHI 资源是否缺失或已在 GPU 侧创建失败
        bool isRHIResourceFailed() const { return mRHIResource == nullptr || mRHIResource->isFailed(); }

        /// 底层 RHI 资源是否存在且未失败（kReady 或 kPending）
        bool hasValidRHIResource() const { return mRHIResource != nullptr && !mRHIResource->isFailed(); }

        /**
         * \brief 保存调试名，并在开启 RHI 调试标注且条件满足时转发给当前 RHI 上下文
         * \param [in] name : 写入 mDebugName 的名称；为空字符串时只保存，不调用 RHIContext::setDebugName
         * \remarks 当 T3D_ENABLE_RHI_DEBUG_ANNOTATION 未开启时仅写 mDebugName；
         *          开启后需同时满足 mRHIResource 非空、mDebugName 非空且活动 RHIContext 非空才调用 RHIContext::setDebugName(this)
         */
        void setDebugName(const String &name);

        /// 获取保存的调试名，默认为空字符串
        const String &getDebugName() const { return mDebugName; }

    protected:
        /// 默认构造
        RenderResource() = default;

        /**
         * \brief 由派生类实现，创建并保存底层 RHI 资源；由 RenderResourceManager::postLoad 在资源非空时调用
         * \return 加载是否成功，由派生类决定；postLoad 直接返回该值
         */
        virtual bool onLoad() = 0;

        /**
         * \brief 由派生类实现，释放或置空底层 RHI 资源；由 RenderResourceManager::preUnload 在资源非空时调用
         * \return 卸载是否成功，由派生类决定；preUnload 直接返回该值
         */
        virtual bool onUnload() = 0;
        
        /// 底层 RHI 资源指针；基类不在 onLoad / onUnload 中修改它，由派生类负责写入或置空
        RHIResourcePtr mRHIResource {nullptr};
        /// 通过 setDebugName 保存的调试名称
        String mDebugName {};
    };
    
    /**
     * \brief 渲染状态资源模板基类，保存状态描述与哈希值
     * \tparam DESC_TYPE : 状态描述类型，保存于 mDesc 并在传入 hash 为 0 时对其整块内存计算 CRC32
     * \tparam RHI_STATE_TYPE : 对应的 RHI 状态类型，供 getRHIState 转换返回
     */
    template<typename DESC_TYPE, typename RHI_STATE_TYPE>
    class T3D_ENGINE_API RenderStateResource : public RenderResource
    {
    public:
        /// 状态描述类型别名
        using desc_t = DESC_TYPE;
        /// 底层 RHI 状态类型别名
        using rhi_state_t = RHI_STATE_TYPE;

        /// 获取状态描述哈希值
        uint32_t hash() const { return mHash; }

        /// 获取保存的状态描述常引用
        const DESC_TYPE &getStateDesc() const { return mDesc; }

        /**
         * \brief 将 mRHIResource 转换为对应的 RHI 状态智能指针
         * \return 转换后的 RHI 状态智能指针；mRHIResource 为 nullptr 时返回 nullptr
         */
        SmartPtr<rhi_state_t> getRHIState() const { return smart_pointer_cast<rhi_state_t>(mRHIResource); }
        
    protected:
        /**
         * \brief 保存哈希值与状态描述；传入 hash 为 0 时对 desc 整块内存计算 CRC32
         * \param [in] hash : 初始哈希值；为 0 时使用 CRC::crc32 覆盖
         * \param [in] desc : 状态描述，按值拷贝到 mDesc，并在 hash 为 0 时作为 CRC 输入
         */
        RenderStateResource(uint32_t hash, const desc_t &desc)
            : mHash(hash)
            , mDesc(desc)
        {
            if (mHash == 0)
            {
                mHash = CRC::crc32((uint8_t*)&desc, sizeof(desc));
            }
        }

        /// 默认析构
        ~RenderStateResource() override = default;

        /// 构造时写入的哈希值；入参为 0 时改为描述整块内存的 CRC32
        uint32_t                mHash {0};
        /// 构造时拷贝的状态描述
        desc_t                  mDesc {};
    };
}


#endif  /*__T3D_RENDER_RESOURCE_H__*/
