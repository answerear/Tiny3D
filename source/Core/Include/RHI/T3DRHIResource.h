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


#ifndef __T3D_RHI_RESOURCE_H__
#define __T3D_RHI_RESOURCE_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include <atomic>


namespace Tiny3D
{
    /**
     * \brief 所有 RHI GPU 资源与管线状态对象的抽象基类，提供类型标识与后端原生对象访问接口
     */
    class T3D_ENGINE_API RHIResource : public Object
    {
    public:
        /// 默认构造
        RHIResource() = default;

        /// 默认虚析构
        ~RHIResource() override = default;

        /**
         * \brief RHI 资源的 GPU 侧创建就绪状态
         * \remarks 用于区分单线程/同步创建成功（kReady）、RHI 线程异步入队待执行（kPending）与异步执行失败（kFailed）。
         *          同步/占位后端对象默认构造为 kReady；使用 RHI 线程异步创建的后端在入队前设为 kPending，执行完成后置为 kReady 或 kFailed。
         */
        enum class CreationState : uint32_t
        {
            kReady = 0,             ///< GPU 对象已创建完成并可用
            kPending,               ///< 异步创建命令已入队，尚未在 RHI 线程完成执行
            kFailed,                ///< 异步创建在 RHI 线程执行失败，GPU 对象不可用
        };

        /**
         * \brief RHI 资源类型标识枚举
         */
        enum class ResourceType : uint32_t
        {
            kNone = 0,              ///< 未指定或空资源类型
            kBlendState,            ///< 颜色混合状态（RHIBlendState）
            kDepthStencilState,     ///< 深度与模板状态（RHIDepthStencilState）
            kRasterizerState,       ///< 光栅化状态（RHIRasterizerState）
            kSamplerState,          ///< 纹理采样状态（RHISamplerState）
            kVertexBuffer,          ///< 顶点缓冲（RHIVertexBuffer）
            kIndexBuffer,           ///< 索引缓冲（RHIIndexBuffer）
            kPixelBuffer1D,         ///< 一维像素缓冲（RHIPixelBuffer1D）
            kPixelBuffer2D,         ///< 二维像素缓冲（RHIPixelBuffer2D）
            kPixelBuffer3D,         ///< 三维像素缓冲（RHIPixelBuffer3D）
            kPixelBufferCubemap,    ///< 立方体贴图像素缓冲（RHIPixelBufferCubemap）
            kConstantBuffer,        ///< 常量缓冲（RHIConstantBuffer）
            kVertexDeclaration,     ///< 顶点输入声明（RHIVertexDeclaration）
            kRenderWindow,          ///< 渲染窗口（RHIRenderWindow）
            kRenderTexture,         ///< 渲染纹理（RHIRenderTexture）
            kShader,                ///< 着色器（RHIShader）
            // 新增类型一律追加在末尾，避免既有日志里已出现过的数值含义漂移
            kStructuredBuffer,      ///< 结构化缓冲（RHIStructuredBuffer）
            kQuery,                 ///< GPU 查询对象（RHIQuery）
        };

        /**
         * \brief 获取本 RHI 对象的资源类型标识
         * \return 返回对应的 ResourceType 枚举值
         */
        virtual ResourceType getResourceType() const = 0;

        /**
         * \brief 获取后端原生 GPU 对象句柄或内部状态指针
         * \return 底层原生对象指针；底层句柄尚未创建、当前平台不支持或该资源在对应后端无独立对象时返回 nullptr
         * \remarks 各后端返回语义不同：
         *          - D3D11：返回对应 COM 接口指针（缓冲返回 ID3D11Buffer*，像素缓冲返回 ID3D11ShaderResourceView*，
         *            渲染窗口返回 IDXGISwapChain*，状态/输入布局/着色器/查询返回各自 ID3D11* 对象）；
         *          - OpenGL4 / OpenGLES3：缓冲、纹理、VAO、采样器、着色器、查询及 GLES3 窗口默认 FBO 返回
         *            GLuint 句柄经整数转指针的结果；Blend/DepthStencil/Rasterizer 状态返回内部状态数据结构体指针；
         *            GL4 窗口在 Windows/Linux 返回 GLContext，其它平台返回 nullptr；
         *          - Vulkan：缓冲返回 VkBuffer、纹理返回 VkImage、渲染窗口返回 VkSwapchainKHR、
         *            着色器返回 VkShaderModule、查询返回 VkQueryPool；顶点声明与四种渲染状态返回 nullptr
         */
        virtual void *getNativeObject() const = 0;

        /// 获取当前 GPU 创建就绪状态（线程安全）
        CreationState getCreationState() const
        {
            return static_cast<CreationState>(mCreationState.load(std::memory_order_acquire));
        }

        /// 获取创建失败时的错误码；未失败时为 T3D_OK（线程安全）
        TResult getCreationError() const
        {
            (void)mCreationState.load(std::memory_order_acquire);
            return mCreationError.load(std::memory_order_relaxed);
        }

        /// 是否已完成 GPU 对象创建并就绪
        bool isReady() const { return getCreationState() == CreationState::kReady; }

        /// 是否仍在 RHI 线程队列中等待创建
        bool isPending() const { return getCreationState() == CreationState::kPending; }

        /// 是否已在 GPU 侧创建失败
        bool isFailed() const { return getCreationState() == CreationState::kFailed; }

        /// 是否尚未失败（kReady 或 kPending，允许继续在主线程录制命令；kFailed 为 false）
        bool isUsable() const { return getCreationState() != CreationState::kFailed; }

        /**
         * \brief 更新底层 GPU 创建状态与错误码（供 RHI 后端在主线程入队前及 RHI 线程执行后调用）
         * \param [in] state : 目标创建状态
         * \param [in] error : 失败时的错误码；kReady / kPending 时通常为 T3D_OK
         */
        void setCreationState(CreationState state, TResult error = T3D_OK)
        {
            mCreationError.store(error, std::memory_order_relaxed);
            mCreationState.store(static_cast<uint32_t>(state), std::memory_order_release);
        }

    protected:
        /// GPU 侧创建状态（原子，acquire/release 同步 mCreationError）
        std::atomic<uint32_t>   mCreationState {static_cast<uint32_t>(CreationState::kReady)};
        /// 创建失败错误码
        std::atomic<TResult>    mCreationError {T3D_OK};
    };

    /**
     * \brief 异步 RHI 资源创建失败通知条目，由 RHI 线程写入并供主线程查询或消费
     */
    struct ResourceCreationFailure
    {
        RHIResource::ResourceType   resourceType {RHIResource::ResourceType::kNone};
        TResult                     errorCode {T3D_OK};
        String                      resourceName {};
        String                      message {};
    };
}


#endif  /*__T3D_RHI_RESOURCE_H__*/
