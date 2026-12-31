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


#ifndef __T3D_RHI_CAPABILITIES_H__
#define __T3D_RHI_CAPABILITIES_H__


#include "T3DPrerequisites.h"
#include "Kernel/T3DPixelFormat.h"
#include "Render/T3DRenderConstant.h"
#include "RHI/T3DRHIQuery.h"


namespace Tiny3D
{
    /**
     * \brief clearUnorderedAccess 校验通过后交给后端的资源摘要
     * \remarks format 为 E_PF_UNKNOWN 时是结构化 / 原始 / 顶点 / 索引缓冲，按 32 位模式铺开，只能用整数清除。
     *          texture 为 true 时只清默认 UAV，也就是 mip 0 的全部层。byteSize 只对缓冲有意义
     */
    struct UAVClearTarget
    {
        PixelFormat format {PixelFormat::E_PF_UNKNOWN};
        bool        texture {false};
        size_t      byteSize {0};
    };

    /**
     * \brief updateTexture 校验通过后交给后端的解析参数
     * \remarks 偏移与尺寸均以纹素为单位；rowCount 与 tightRowPitch 按块计算
     *          （非压缩格式块大小为 1）。srcRowPitch 与 srcDepthPitch 已解析默认值。
     */
    struct TextureUpdateInfo
    {
        PixelFormat format {PixelFormat::E_PF_UNKNOWN};
        uint32_t    dimension {2};          ///< 1, 2 或 3
        bool        isCubemap {false};
        bool        isArray {false};
        bool        isCompressed {false};
        uint32_t    mipLevels {1};
        uint32_t    arraySize {1};          ///< Cube 时为总面数（6 * cubeCount）
        uint32_t    mipWidth {1};
        uint32_t    mipHeight {1};
        uint32_t    mipDepth {1};
        uint32_t    offsetX {0};
        uint32_t    offsetY {0};
        uint32_t    offsetZ {0};
        uint32_t    copyWidth {1};
        uint32_t    copyHeight {1};
        uint32_t    copyDepth {1};
        uint32_t    rowCount {1};           ///< 拷贝行数（压缩格式为块行数）
        uint32_t    tightRowPitch {0};      ///< 紧凑单行字节数
        uint32_t    tightSlicePitch {0};    ///< 紧凑单个 2D 切片字节数
        uint32_t    srcRowPitch {0};        ///< 调用方行距（0 已回填为 tightRowPitch）
        uint32_t    srcDepthPitch {0};      ///< 调用方切片距（0 已回填为 srcRowPitch * rowCount）
        size_t      tightTotalBytes {0};    ///< tightSlicePitch * copyDepth
        bool        isFullSubresource {false};
    };

    /**
     * \brief copyTexture 校验通过后交给后端的解析参数
     * \remarks 所有偏移与尺寸均以纹素为单位。当 resolvedSrc.mipCount > 1 时仅支持整层拷贝
     *          （srcX/Y/Z == 0、dstX/Y/Z == 0，且每一级 mip 的源与目标尺寸完全一致）。
     */
    struct TextureCopyInfo
    {
        PixelFormat         format {PixelFormat::E_PF_UNKNOWN};
        uint32_t            dimension {2};          ///< 1, 2 或 3（2D / 2DArray / Cube / CubeArray 均为 2）
        uint32_t            srcMipLevels {1};
        uint32_t            dstMipLevels {1};
        uint32_t            srcArraySize {1};       ///< Cube 为总面数（6 * cubeCount），3D 为 1
        uint32_t            dstArraySize {1};
        uint32_t            sampleCount {1};
        bool                isCompressed {false};
        bool                isDepth {false};
        TextureSubresource  resolvedSrc {};
        TextureSubresource  resolvedDst {};
        uint32_t            srcX {0};
        uint32_t            srcY {0};
        uint32_t            srcZ {0};
        uint32_t            dstX {0};
        uint32_t            dstY {0};
        uint32_t            dstZ {0};
        uint32_t            copyWidth {0};          ///< resolvedSrc.mipCount == 1 时为精确拷贝宽度
        uint32_t            copyHeight {0};
        uint32_t            copyDepth {0};
        bool                isFullSubresource {false};  ///< srcBox 全 0、dst 偏移全 0 且每级 mip 源/目标尺寸相等
        bool                isWholeResource {false};    ///< 可直接走整资源拷贝（CopyResource）
    };

    /**
     * \brief 像素格式用途位，按位或后写入 RHICapabilities::formatSupport
         * \remarks 各位独立。logFormatSupport 按 T、F、R、B、M、D、U、Y、G 的顺序打印这 9 位，未置位的打印 '-'。
     *          GL 在没有 ARB_internalformat_query2 的回退路径上，整数颜色格式有渲染目标位，没有线性过滤和混合位。
     */
    enum PixelFormatSupportFlags : uint32_t
    {
        /// 没有任何用途位
        kFormatSupportNone              = 0,
        /// 可作为着色器读取的纹理。D3D11 还要求 TEXTURE2D，并且具备 SHADER_LOAD 或 SHADER_SAMPLE；Vulkan 看 SAMPLED_IMAGE
        kFormatSupportTexture           = (1 << 0),
        /// 采样支持线性过滤。D3D11 对应 SHADER_SAMPLE，Vulkan 对应 SAMPLED_IMAGE_FILTER_LINEAR。整数格式通常没有这一位
        kFormatSupportLinearFilter      = (1 << 1),
        /// 可作为颜色渲染目标。深度格式走 kFormatSupportDepthStencil，不靠这一位
        kFormatSupportRenderTarget      = (1 << 2),
        /// 作为颜色渲染目标时支持混合
        kFormatSupportBlend             = (1 << 3),
        /// 可作为多重采样渲染目标。D3D11 的颜色格式还要求 MULTISAMPLE_RESOLVE；GL、GLES 与 Vulkan 不对整数格式置位
        kFormatSupportMultisample       = (1 << 4),
        /// 可作为深度或深度模板渲染目标
        kFormatSupportDepthStencil      = (1 << 5),
        /// 可作为 UAV 或 storage image 写入。后端只在 supportsUnorderedAccess 为 true 时置位
        kFormatSupportUnorderedAccess   = (1 << 6),
        /// 可作为 StructuredBufferKind::kTyped 的元素格式。后端只在 supportsStructuredBuffer 为 true 时置位
        kFormatSupportTypedBuffer       = (1 << 7),
        /// 可作为渲染纹理并由 GPU 自动生成 mip。D3D11 对应 MIP_AUTOGEN；GL4 / Vulkan / Metal 在可过滤颜色 RT 上置位。
        /// GLES3 当前不支持多级渲染纹理，不置这一位
        kFormatSupportGenerateMips      = (1 << 8),
    };

    /**
     * \brief 当前图形后端的设备能力，由各后端的 init 路径写入
     * \remarks 布尔成员默认 false，整数与 formatSupport 默认 0。
     *          compute、无序访问、结构化缓冲、indirect、Append/Consume、读回这些接口在对应位为 false 时
     *          走 T3D_RHI_UNSUPPORTED 系列宏：先 T3D_ASSERT 该位为 false（只在 T3D_DEBUG 下断言），
     *          再用 LOG_TAG_RENDER 打警告。T3D_RHI_UNSUPPORTED 返回 T3D_ERR_NOT_IMPLEMENT，
     *          T3D_RHI_UNSUPPORTED_PTR 返回 nullptr，T3D_RHI_UNSUPPORTED_VALUE 返回调用处给定的值。
     *          supportsDebugAnnotations 为 false 时，调试分组和调试标记直接返回 T3D_OK，不走上述宏。
     */
    struct T3D_ENGINE_API RHICapabilities
    {
        /// 实现了 compute shader 与 dispatch。为 false 时 dispatch 走 T3D_RHI_UNSUPPORTED(supportsCompute)
        bool        supportsCompute {false};
        /// 实现了 UAV / storage image。为 false 时 setCSUnorderedAccessBuffers 与 uavBarrier 走 T3D_RHI_UNSUPPORTED。
        /// 像素着色器的 UAV 另看 supportsPixelShaderUnorderedAccess
        bool        supportsUnorderedAccess {false};
        /// 实现了结构化缓冲。为 false 时 createStructuredBuffer 走 T3D_RHI_UNSUPPORTED_PTR，set*StructuredBuffers 走 T3D_RHI_UNSUPPORTED
        bool        supportsStructuredBuffer {false};
        /// 支持实例化绘制。D3D11、GL4、GLES 与 Vulkan 的填充路径都写 true
        bool        supportsInstancing {false};
        /// 实例化绘制的 startInstance 可以为非 0。GL 4.2 及以上为 true，GLES 固定 false，D3D11 与 Vulkan 为 true
        bool        supportsBaseInstance {false};
        /// 支持 indirect draw。为 false 时 renderIndirect 与 renderIndexedIndirect 走 T3D_RHI_UNSUPPORTED
        bool        supportsIndirectDraw {false};
        /// 支持 indirect dispatch。为 false 时 dispatchIndirect 走 T3D_RHI_UNSUPPORTED
        bool        supportsIndirectDispatch {false};
        /// 支持 Append/Consume 与带隐藏计数器的缓冲。为 false 时 copyStructureCount 走 T3D_RHI_UNSUPPORTED
        bool        supportsAppendConsumeBuffer {false};
        /// 支持 GPU 到 CPU 的 map / unmap。为 false 时 map 走 T3D_RHI_UNSUPPORTED_VALUE 并返回 ReadbackHandle::invalid()，unmap 走 T3D_RHI_UNSUPPORTED
        bool        supportsReadback {false};
        /// 能为 SRV 创建只覆盖部分 mip 或层的纹理视图。GL 4.3 及以上为 true；为 false 时 GL4 在需要这种视图时打错误日志并失败。
        /// D3D11 与 Vulkan 填 true。GLES 不写这一位，set*PixelBuffers 不读取 subresources 参数
        bool        supportsTextureSubresourceViews {false};
        /// 渲染目标可一次绑定数组或 Cube 的多层，由几何着色器选层。D3D11 在功能级别 10.0 及以上为 true，GL4 为 true。Vulkan 与 GLES 保持 false
        bool        supportsLayeredRendering {false};
        /// 深度或模板附件可以只读，同一张深度纹理可以同时做测试并作为 SRV 采样。
        /// D3D11 在功能级别 11.0 及以上为 true。GL4 与 GLES 在只读目标上关闭写掩码；Vulkan 使用只读深度布局
        bool        supportsReadOnlyDepthStencil {false};
        /// 支持 QueryType::kOcclusion，结果是通过深度或模板测试的样本数。GLES 固定 false，其核心查询只有 ANY_SAMPLES_PASSED
        bool        supportsOcclusionQuery {false};
        /// 支持 QueryType::kBinaryOcclusion，结果是 0 或 1。D3D11、GL4、GLES 与 Vulkan 的填充路径都写 true
        bool        supportsBinaryOcclusionQuery {false};
        /// 支持 QueryType::kTimestamp。GLES 需要 GL_EXT_disjoint_timer_query，且 glQueryCounterEXT 与 glGetQueryObjectui64vEXT 都取到。
        /// Vulkan 要求队列族 timestampValidBits 大于 0 且 timestampPeriod 大于 0。D3D11 与 GL4 为 true
        bool        supportsTimestampQuery {false};
        /// 支持 QueryType::kPipelineStatistics。GL 只看 GLAD_GL_ARB_pipeline_statistics_query 是否非 0。
        /// Vulkan 看设备特性 pipelineStatisticsQuery。GLES 固定 false，D3D11 为 true
        bool        supportsPipelineStatisticsQuery {false};
        /// 支持 RHIContext::setPredication，用 kBinaryOcclusion 的结果在 GPU 上跳过绘制。D3D11 与 GL4 为 true，GLES 与 Vulkan 为 false
        bool        supportsPredication {false};
        /// 为 true 时调试分组和调试标记才会转发到图形 API。为 false 时 beginDebugGroup、endDebugGroup 与 setDebugMarker 直接返回 T3D_OK。
        /// D3D11 的 setDebugName 不看这一位，仍然调用 SetPrivateData
        bool        supportsDebugAnnotations {false};
        /// 混合状态可以使用 BlendFactor::kSrc1Color 等双源因子。GLES 需要 GL_EXT_blend_func_extended，Vulkan 需要设备特性 dualSrcBlend。
        /// D3D11 在功能级别 10.0 及以上为 true，GL4 为 true
        bool        supportsDualSourceBlend {false};
        /// 像素着色器可以写 UAV（setPSUnorderedAccessBuffers）。为 false 时该接口走 T3D_RHI_UNSUPPORTED。
        /// D3D11 在功能级别 11.0 及以上为 true，GL4 与 supportsUnorderedAccess 一致，
        /// GLES 需要 3.1 且片元阶段的 SSBO 与 image uniform 上限都大于 0。Vulkan 与 Metal 为 false
        bool        supportsPixelShaderUnorderedAccess {false};
        /// 可以用 clearUnorderedAccess 把 UAV 写成同一个值。为 false 时调用方应退回自己写清除着色器。
        /// D3D11 与 supportsUnorderedAccess 一致。GL4 需要 glClearBufferData 与 glClearTexImage（4.3 有前者，4.4 才有后者）。
        /// GLES 只在取到 glClearTexImage / glClearTexImageEXT 时为 true，且只能清纹理，缓冲清除会失败。
        /// Vulkan 为 true：图像用 vkCmdClearColorImage，缓冲用 vkCmdFillBuffer（四个分量必须是同一个 32 位值）。Metal 为 false
        bool        supportsUnorderedAccessClear {false};

        /// 支持在 set*ConstantBuffers 中通过 ConstantBufferRanges 按偏移与大小子区间绑定常量缓冲。
        /// D3D11 要求 ID3D11DeviceContext1 且驱动报告 ConstantBufferOffsetting 为 TRUE；
        /// GL4、GLES3（glBindBufferRange）、Vulkan（VkDescriptorBufferInfo offset/range）与 Metal（setVertexBuffer:offset:）为 true
        bool        supportsConstantBufferOffset {false};
        /// 支持对动态常量缓冲执行不丢弃内容的局部写入（writeBuffer(..., discardWholeBuffer = false, dstOffset)）。
        /// D3D11 对应 D3D11_FEATURE_DATA_D3D11_OPTIONS::MapNoOverwriteOnDynamicConstantBuffer；GL4、GLES3、Vulkan 与 Metal 为 true
        bool        supportsConstantBufferNoOverwrite {false};
        /// 支持按像素矩形区域清除单个颜色附件（RHIContext::clearColorRect）。
        /// D3D11 要求 ID3D11DeviceContext1 且 D3D11_FEATURE_DATA_D3D11_OPTIONS::ClearView 为 TRUE；
        /// GL4 与 GLES3 通过临时开启 GL_SCISSOR_TEST + glClearBuffer* 实现，为 true；Vulkan 与 Metal 为 false
        bool        supportsClearColorRect {false};
        /// 支持检测并上报 GPU 设备丢失 / 图形上下文失效（RHIContext::isDeviceLost / checkDeviceLost）。
        /// D3D11（ID3D11Device::GetDeviceRemovedReason）、Vulkan（VK_ERROR_DEVICE_LOST）、
        /// GLES3（EGL_CONTEXT_LOST）与 Metal（MTLCommandBufferStatusError）为 true；
        /// GL4 仅在上下文提供 glGetGraphicsResetStatus（4.5 核心 / KHR / ARB robustness）
        /// 且实际查询的 GL_RESET_NOTIFICATION_STRATEGY 为 GL_LOSE_CONTEXT_ON_RESET 时为 true；
        /// Null 与离线 Console 后端为 false
        bool        supportsDeviceLostDetection {false};
        /// 支持 Min / Max 归约纹理采样器（SamplerDesc::ReductionMode 为 kMin 或 kMax）。
        /// D3D11 要求 FL 11.1+ 且 D3D11_FEATURE_DATA_D3D11_OPTIONS1::MinMaxFiltering 为 TRUE；
        /// GL4 要求 GL_ARB_texture_filter_minmax 或 GL_EXT_texture_filter_minmax；
        /// Vulkan 要求启用 VK_EXT_sampler_filter_minmax；GLES3 要求 GL_EXT_texture_filter_minmax；Metal / Null / Console 为 false
        bool        supportsSamplerMinMax {false};
        /// 支持统一的 [0, 1] 裁剪空间深度与 Reversed-Z（近平面 = 1、远平面 = 0、清 0 + Greater/GreaterEqual）。
        /// D3D11 / Vulkan / Metal 原生使用 [0, 1] 深度，恒为 true；
        /// GL4 要求 GL 4.5 核心或 GL_ARB_clip_control 并调用 glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE)；
        /// GLES3 要求 GL_EXT_clip_control 并调用 glClipControlEXT(GL_LOWER_LEFT_EXT, GL_ZERO_TO_ONE_EXT)；
        /// Null 与离线 Console 后端为 false
        bool        supportsReversedZ {false};

        /// 按偏移绑定常量缓冲时 ConstantBufferRange::offset 须满足的字节对齐要求。
        /// D3D11.1 与 Metal 为 256；GL4 / GLES3 取 GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT；Vulkan 取 minUniformBufferOffsetAlignment；不支持偏移绑定时为 0
        uint32_t    constantBufferOffsetAlignment {0};
        /// 每个维度可派发的线程组数量上限。dispatch 的任一分量大于对应元素时返回 T3D_ERR_INVALID_PARAM。未填写时为 0
        uint32_t    maxDispatchGroupCount[3] {0, 0, 0};
        /// 每个维度上单个线程组的最大线程数。D3D11、GL、GLES 与 Vulkan 各自写入设备上限。未填写时为 0
        uint32_t    maxComputeGroupSize[3] {0, 0, 0};
        /// 单个线程组可用的共享内存字节数。未填写时为 0
        uint32_t    maxComputeSharedMemory {0};
        /// 可同时绑定的 UAV 槽位数。GL4 的 setCSUnorderedAccessBuffers 用它拒绝越界的槽位区间
        uint32_t    maxUnorderedAccessSlots {0};
        /// 纹理 UAV 与 StructuredBufferKind::kTyped 的 UAV 可用槽位数，槽号须小于该值。
        /// GL 取 image unit 数与 maxUnorderedAccessSlots 的较小值，因此可能更小；D3D11 与 maxUnorderedAccessSlots 相同
        uint32_t    maxImageUnorderedAccessSlots {0};
        /// 带计数器的结构化缓冲 UAV 可用槽位数，槽号须小于该值。
        /// GL 取 atomic counter 绑定数与 maxUnorderedAccessSlots 的较小值；D3D11 与 maxUnorderedAccessSlots 相同
        uint32_t    maxCounterUnorderedAccessSlots {0};
        /// 可同时绑定的颜色渲染目标（MRT）数量上限，不超过 T3D_MAX_RENDER_TARGET。
        /// D3D11 FL 10.0+ 为 8；GL4 / GLES3 取 GL_MAX_COLOR_ATTACHMENTS 与 GL_MAX_DRAW_BUFFERS 的较小值；Vulkan 取 maxColorAttachments；未填写时为 0
        uint32_t    maxColorAttachments {0};

        /// 按 PixelFormat 下标存放的 PixelFormatSupportFlags 组合。下标 0 是 E_PF_UNKNOWN
        uint32_t    formatSupport[kPixelFormatCount] {};

        /**
         * \brief 读取某个像素格式的用途位
         * \param [in] format : 像素格式，转换成下标后访问 formatSupport
         * \return 下标小于 kPixelFormatCount 时返回 formatSupport 中的组合位，否则返回 kFormatSupportNone
         */
        uint32_t getFormatSupport(PixelFormat format) const
        {
            const uint32_t index = static_cast<uint32_t>(format);
            return (index < kPixelFormatCount) ? formatSupport[index] : kFormatSupportNone;
        }

        /**
         * \brief 判断格式是否同时具备 flags 里的每一位
         * \param [in] format : 像素格式
         * \param [in] flags : PixelFormatSupportFlags 的组合。为 0 时比较结果恒为 true
         * \return getFormatSupport(format) 包含 flags 的全部位时返回 true
         */
        bool supportsFormat(PixelFormat format, uint32_t flags) const
        {
            return (getFormatSupport(format) & flags) == flags;
        }

        /**
         * \brief 判断当前图形后端是否满足逐像素链表顺序无关透明（PPLL OIT）的全部硬件能力
         * \return 同时支持 PS UAV、结构化缓冲、带计数器缓冲、R32_UINT UAV 格式及 u1/u2 槽位上限时返回 true
         */
        bool supportsOITLinkedList() const
        {
            return supportsPixelShaderUnorderedAccess
                && supportsStructuredBuffer
                && supportsAppendConsumeBuffer
                && supportsFormat(PixelFormat::E_PF_R32_UINT, kFormatSupportUnorderedAccess)
                && maxUnorderedAccessSlots >= 3
                && maxImageUnorderedAccessSlots >= 2
                && maxCounterUnorderedAccessSlots >= 3;
        }

        /**
         * \brief 按 formatSupport 检查渲染纹理格式，失败时打错误日志
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] format : 渲染纹理格式
         * \param [in] sampleCount : 采样数。只有大于 1 才检查 kFormatSupportMultisample，0 和 1 都不检查
         * \param [in] wantsUAV : 为 true 时，仅在 sampleCount 不大于 1 的颜色格式上检查 kFormatSupportUnorderedAccess
         * \return 深度格式只要有 kFormatSupportDepthStencil 就返回 true，不检查多重采样和 UAV。
         *         颜色格式缺少渲染目标位、sampleCount 大于 1 却没有多重采样位、
         *         或 wantsUAV 为 true 且 sampleCount 不大于 1 却没有 UAV 位时，打错误日志并返回 false。
         *         其余情况返回 true
         * \note D3D11 与 GL4 在多重采样渲染纹理上会忽略 kGPUUnorderedAccess 并打警告；本函数对 sampleCount 大于 1 不检查 UAV 位
         */
        bool checkRenderTextureFormat(const char *tag, const char *func, PixelFormat format,
            uint32_t sampleCount, bool wantsUAV) const;

        /**
         * \brief 检查块压缩纹理的创建参数
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] format : 纹理格式。非压缩格式不再看后面的参数
         * \param [in] dimension : 压缩格式必须为 2。现有调用对 1D 传 1，对 3D 传 3，对 2D 和 Cubemap 传 2
         * \param [in] width : 宽度，压缩格式时必须能被 PixelFormatUtil::getBlockSize(format) 整除
         * \param [in] height : 高度，规则与 width 相同
         * \param [in] sampleCount : 压缩格式时大于 1 则失败
         * \param [in] wantsUAV : 压缩格式时为 true 则失败
         * \return 非压缩格式直接返回 true。压缩格式在 dimension 不是 2、没有 kFormatSupportTexture、
         *         宽或高不能被 blockSize 整除、sampleCount 大于 1 或 wantsUAV 为 true 时打错误日志并返回 false，否则返回 true
         * \note 失败日志写明压缩格式只支持 2D、2D 数组和 Cube
         */
        bool checkCompressedTextureFormat(const char *tag, const char *func, PixelFormat format,
            uint32_t dimension, uint32_t width, uint32_t height, uint32_t sampleCount, bool wantsUAV) const;

        /**
         * \brief 检查普通纹理（1D / 2D / 2DArray / 3D / Cubemap / CubemapArray）的尺寸、Cube 约束、MSAA 与 mip 链上限
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] dimension : 1、2 或 3
         * \param [in] width : 宽度（须大于 0）
         * \param [in] height : 高度（2D / 3D / Cube 须大于 0）
         * \param [in] depth : 深度（3D 须大于 0）
         * \param [in] arraySize : 层数；0 按默认（Cube 按 6，其余按 1）处理
         * \param [in] mipmaps : mip 级数；0 按 1 处理
         * \param [in] isCubemap : 是否立方体贴图（含立方体数组）
         * \param [in] sampleCount : 采样数；0 或 1 为非多重采样
         * \return 参数合法返回 true；尺寸为 0、Cube 非正方形/层数不是 6 的倍数/带 MSAA、
         *         3D 带 MSAA、MSAA 纹理多 mip、或 mipmaps 超过完整链上限时打错误日志并返回 false
         */
        static bool checkTextureLayout(const char *tag, const char *func, uint32_t dimension,
            uint32_t width, uint32_t height, uint32_t depth, uint32_t arraySize,
            uint32_t mipmaps, bool isCubemap, uint32_t sampleCount);

        /**
         * \brief 检查渲染纹理的 Cube、层数、mip 数和生成 mip 的格式条件，失败时打错误日志
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] desc : 渲染纹理描述。arraySize 和 mipmaps 为 0 时按 1 处理。采样数取 desc.sampleDesc.Count
         * \param [in] gpuAccess : 含 kGPUGenerateMips 时额外检查格式
         * \return Cube 的层数不是 6 的倍数或宽高不相等、采样数大于 1 但层数大于 1 或是 Cube 或 mip 数大于 1、
         *         mip 数超过 TextureSubresource::getFullMipCount(width, height)、
         *         或带 kGPUGenerateMips 却是深度格式、该格式不同时具备渲染目标与线性过滤、
         *         或没有 kFormatSupportGenerateMips 时，返回 false。
         *         其余情况返回 true
         */
        bool checkRenderTextureLayout(const char *tag, const char *func, const PixelBuffer2DDesc &desc,
            uint32_t gpuAccess) const;

        /**
         * \brief 检查 generateMips 的目标
         * \param [in] tag : 日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] buffer : 目标像素缓冲。nullptr，或 getRHIResource() 为 nullptr 时失败
         * \return buffer 为空、没有 RHI 资源、不是带 isRenderTexture() 的 PixelBuffer2D、
         *         或创建时没有 kGPUGenerateMips、或格式没有 kFormatSupportGenerateMips 时打错误日志并返回 false。
         *         mipmaps 不大于 1 时打警告日志并返回 false。其余情况返回 true
         */
        bool checkGenerateMips(const char *tag, const char *func, PixelBuffer *buffer) const;

        /**
         * \brief 检查渲染目标的只读深度或模板设置
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] renderTarget : 要绑定的渲染目标。nullptr 时直接通过
         * \return renderTarget 为 nullptr，或 getDepthStencilReadOnly() 为 kDepthStencilWritable 时返回 true。
         *         只读位已设置但不支持只读深度模板、没有外挂深度纹理或其像素缓冲为空、附件不是深度格式时，
         *         打错误日志并返回 false。外挂深度纹理格式是深度格式时返回 true
         */
        bool checkReadOnlyDepthStencil(const char *tag, const char *func, const RenderTarget *renderTarget) const;

        /**
         * \brief 去掉与渲染目标只读深度或模板重叠的清除部分
         * \param [in] tag : 警告日志标签。renderTarget 为 nullptr 或没有重叠位时不使用
         * \param [in] func : 写入警告日志的调用方函数名
         * \param [in] renderTarget : 当前渲染目标。nullptr 时不修改 parts
         * \param [in] parts : 要清除的部分，与 getDepthStencilReadOnly() 按位与。kReadOnlyDepth 表示深度，kReadOnlyStencil 表示模板
         * \return renderTarget 为 nullptr 时返回 parts。否则返回去掉二者重叠位之后的 parts。有重叠位时打警告日志
         */
        static uint32_t filterDepthStencilClear(const char *tag, const char *func, const RenderTarget *renderTarget,
            uint32_t parts);

        /**
         * \brief 绑定渲染目标前统一校验所有附件的有效性、用途、子资源、兼容性和后端上限
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] renderTarget : 待绑定的渲染目标；nullptr 返回 T3D_OK（对应解绑）
         * \return 合法返回 T3D_OK；附件数超限或子资源越界返回 T3D_ERR_OUT_OF_BOUND；
         *         空槽、窗口或附件缺少有效 RHI 资源返回 T3D_ERR_INVALID_POINTER；
         *         空 RT、颜色/深度用途错配、mipCount > 1、不支持分层、只读深度非法、
         *         或附件间所选 mip 尺寸 / MSAA 采样数与质量 / 层数不匹配返回 T3D_ERR_INVALID_PARAM
         * \remarks 拒绝稀疏 MRT（空槽）；允许 0 个颜色附件配有效深度附件的 depth-only RT
         */
        TResult checkRenderTarget(const char *tag, const char *func, const RenderTarget *renderTarget) const;

        /**
         * \brief 检查混合状态里的双源因子
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] desc : 混合状态描述。IndependentBlendEnable 为 false 时只看下标 0，为 true 时看全部 BlendDesc::kMaxRenderTarget 项
         * \return 启用了混合且 SrcBlend、DestBlend、SrcBlendAlpha、DstBlendAlpha 之一是
         *         kSrc1Color、kOneMinusSrc1Color、kSrc1Alpha 或 kOneMinusSrc1Alpha 时：
         *         supportsDualSourceBlend 为 false，或该目标下标不是 0，则打错误日志并返回 false。
         *         未启用混合的目标不读因子。其余情况返回 true
         */
        bool checkBlendDesc(const char *tag, const char *func, const BlendDesc &desc) const;

        /**
         * \brief 判断混合状态描述中启用了混合的目标是否使用了双源混合因子
         * \param [in] desc : 混合状态描述
         * \return 任一启用了混合的有效槽位使用了 kSrc1* 因子返回 true，否则返回 false
         */
        static bool usesDualSourceBlend(const BlendDesc &desc);

        /**
         * \brief 校验双源混合状态与当前渲染目标的单颜色输出限制（颜色输出数不得大于 1）
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] desc : 待绑定或当前混合状态描述
         * \param [in] renderTarget : 当前渲染目标，可为 nullptr
         * \return 未使用双源混合或当前颜色输出数 <= 1 时返回 true；否则打错误日志并返回 false
         */
        static bool checkDualSourceBlendRenderTarget(const char *tag, const char *func,
            const BlendDesc &desc, const RenderTarget *renderTarget);

        /**
         * \brief 校验双源混合标志与当前渲染目标的单颜色输出限制（颜色输出数不得大于 1）
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] usesDualSource : 当前混合状态是否启用了双源混合因子
         * \param [in] renderTarget : 当前渲染目标，可为 nullptr
         * \return usesDualSource 为 false 或当前颜色输出数 <= 1 时返回 true；否则打错误日志并返回 false
         */
        static bool checkDualSourceBlendRenderTarget(const char *tag, const char *func,
            bool usesDualSource, const RenderTarget *renderTarget);

        /**
         * \brief 检查采样器描述中的归约模式（Min / Max）与比较采样冲突
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] desc : 采样器描述
         * \return ReductionMode 为 kStandard 时返回 true。
         *         ReductionMode 非法、或为 kMin/kMax 但 supportsSamplerMinMax 为 false、
         *         或同时启用了 IsComparison 时打错误日志并返回 false
         */
        bool checkSamplerDesc(const char *tag, const char *func, const SamplerDesc &desc) const;

        /**
         * \brief 渲染目标占用的颜色输出槽数。D3D11 的 PS UAV 与颜色输出共用 u# 编号，UAV 槽号不能小于它
         * \param [in] renderTarget : 渲染目标。nullptr 时返回 0
         * \return 窗口型返回 1，纹理型返回颜色附件个数
         */
        static uint32_t getColorOutputCount(const RenderTarget *renderTarget);

        /**
         * \brief 检查 setPSUnorderedAccessBuffers 的参数，不检查 supportsPixelShaderUnorderedAccess
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] renderTarget : 当前渲染目标，可为 nullptr
         * \param [in] startSlot : 起始 UAV 槽号
         * \param [in] buffers : 要绑定的资源，nullptr 元素表示解绑
         * \param [in] initialCounts : 初始计数，长度须为 0 或与 buffers 等长
         * \param [in] subresources : 子资源，长度须为 0 或与 buffers 等长
         * \return initialCounts 或 subresources 的长度不合法、[startSlot, startSlot + buffers.size()) 超过 maxUnorderedAccessSlots、
         *         非空元素没有 kGPUUnorderedAccess、或非空元素的槽号小于 getColorOutputCount(renderTarget) 时打错误日志并返回 false。
         *         其余情况返回 true
         */
        bool checkPSUnorderedAccessBuffers(const char *tag, const char *func, const RenderTarget *renderTarget,
            uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts,
            const TextureSubresources &subresources) const;

        /**
         * \brief 检查 clearUnorderedAccess 的目标与数值类型是否匹配
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] buffer : 要清除的资源。须已创建 RHI 资源，且带 kGPUUnorderedAccess
         * \param [in] asFloat : true 表示浮点清除，false 表示整数清除
         * \param [out] out : 通过时写入格式、是否纹理和缓冲字节数。失败时不修改
         * \return 资源为空、没有 RHI 资源、没有 kGPUUnorderedAccess、类型不能作 UAV、
         *         纹理是多重采样 / 深度 / 压缩格式或没有 kFormatSupportUnorderedAccess、
         *         类型化缓冲没有 kFormatSupportTypedBuffer、缓冲字节数不是 4 的倍数，
         *         或整数格式用了浮点清除、浮点 / 归一化格式用了整数清除、原始缓冲用了浮点清除时，
         *         打错误日志并返回 false。其余情况返回 true
         * \note 不检查 supportsUnorderedAccessClear。隐藏计数器不在清除范围内。只描述 mip 0
         */
        bool checkClearUnorderedAccess(const char *tag, const char *func, const RenderBuffer *buffer,
            bool asFloat, UAVClearTarget &out) const;

        /**
         * \brief 按四个查询能力位判断类型是否可用
         * \param [in] type : 查询类型
         * \return kOcclusion、kBinaryOcclusion、kTimestamp、kPipelineStatistics 分别返回对应的 supports*Query 成员。其它值返回 false
         */
        bool supportsQuery(QueryType type) const;

        /**
         * \brief 检查 set*ConstantBuffers 的范围参数
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] buffers : 要绑定的常量缓冲数组
         * \param [in] ranges : 绑定范围数组，长度须为 0 或与 buffers 等长
         * \param [in] require256ByteSizeAlignment : D3D11.1 传 true，额外要求非默认范围的绑定大小是 256 字节的倍数且不超过 65536 字节
         * \return ranges 为空或全部为默认范围时直接返回 true。
         *         长度不匹配、存在非默认范围但 supportsConstantBufferOffset 为 false、
         *         对应槽位缓冲为空、offset 未按 constantBufferOffsetAlignment 对齐、
         *         范围越界或 size 不满足要求时，打错误日志并返回 false
         */
        bool checkConstantBufferRange(const char *tag, const char *func,
            uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range,
            bool require256ByteSizeAlignment = false) const;

        bool checkConstantBufferRanges(const char *tag, const char *func,
            const ConstantBuffers &buffers, const ConstantBufferRanges &ranges,
            bool require256ByteSizeAlignment = false) const;

        /**
         * \brief 在入队前校验 writeBuffer 的线性缓冲类型、用途、CPU 写权限、范围边界与动态常量缓冲 NO_OVERWRITE 能力
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] renderBuffer : 目标线性缓冲（VB / IB / CB / StructuredBuffer）
         * \param [in] buffer : CPU 侧源数据（Data 与 DataSize）
         * \param [in] discardWholeBuffer : 为 true 时丢弃整块缓冲（此时 dstOffset 须为 0）；为 false 时执行非丢弃写入
         * \param [in] dstOffset : 目标起始字节偏移
         * \param [in] requireDynamicUsage : 为 true 时要求 Usage::kDynamic（D3D11 Map 路径）
         * \return 合法返回 T3D_OK；缓冲/RHI 资源/源数据指针为空返回 T3D_ERR_INVALID_POINTER；
         *         越界或偏移加法溢出返回 T3D_ERR_OUT_OF_BOUND；
         *         动态常量缓冲在 supportsConstantBufferNoOverwrite == false 时执行非丢弃写入返回 T3D_ERR_NOT_IMPLEMENT；
         *         纹理资源、DataSize==0、不可变/非法用途、缺少 kCPUWrite 或 discardWholeBuffer && dstOffset!=0 返回 T3D_ERR_INVALID_PARAM
         */
        TResult checkWriteBuffer(const char *tag, const char *func,
            const RenderBuffer *renderBuffer, const Buffer &buffer,
            bool discardWholeBuffer, size_t dstOffset,
            bool requireDynamicUsage = false) const;

        /**
         * \brief 检查 createQuery 要创建的类型
         * \param [in] tag : 警告日志标签
         * \param [in] type : 查询类型，先交给 supportsQuery
         * \return supportsQuery 为 true 时返回 true。否则打警告日志并返回 false，日志带 getQueryTypeName(type)
         */
        bool checkQueryType(const char *tag, QueryType type) const;

        /**
         * \brief 检查 updateTexture 的目标资源、子区域、格式与行/切片步距
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] buffer : 目标像素缓冲
         * \param [in] mipLevel : 目标 mip 级别
         * \param [in] arraySlice : 目标数组切片（Cube 为面号，3D 须为 0）
         * \param [in] box : 目标更新区域（全 0 表示整层）
         * \param [in] data : CPU 源像素指针
         * \param [in] rowPitch : 源行距（字节），0 表示按 tightRowPitch 紧凑排列
         * \param [in] depthPitch : 源切片距（字节），0 表示按 srcRowPitch * rowCount 紧凑排列
         * \param [out] out : 通过校验时写入解析后的子区域与步距信息
         * \return 通过返回 T3D_OK；空指针返回 T3D_ERR_INVALID_POINTER；
         *         越界返回 T3D_ERR_OUT_OF_BOUND；其余非法参数返回 T3D_ERR_INVALID_PARAM
         */
        TResult checkUpdateTexture(const char *tag, const char *func, PixelBuffer *buffer,
            uint32_t mipLevel, uint32_t arraySlice, const TextureBox &box,
            const void *data, uint32_t rowPitch, uint32_t depthPitch, TextureUpdateInfo &out) const;

        /**
         * \brief 把调用方传入的像素数据按 tightRowPitch / tightSlicePitch 紧凑打包到 dst
         * \param [in] info : 由 checkUpdateTexture 输出的解析参数
         * \param [in] data : 调用方原始像素指针
         * \param [out] dst : 新分配的紧凑缓冲区，调用方负责释放
         * \remarks 适用于跨越线程边界向 RHI 线程传参或后端要求紧凑布局（GL/VK）的上传路径
         */
        static void packTextureUpdateData(const TextureUpdateInfo &info, const void *data, Buffer &dst);

        /**
         * \brief 校验按颜色附件下标清除时的目标与下标合法性
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] renderTarget : 当前渲染目标，可为 nullptr（nullptr 时返回 T3D_OK，由后端直接空操作）
         * \param [in] attachmentIndex : 颜色附件下标
         * \return 合法返回 T3D_OK；attachmentIndex 超出颜色输出数量返回 T3D_ERR_OUT_OF_BOUND；
         *         对应附件或 RHI 资源为空返回 T3D_ERR_INVALID_POINTER
         */
        static TResult checkClearColorAttachment(const char *tag, const char *func,
            const RenderTarget *renderTarget, uint32_t attachmentIndex);

        /**
         * \brief 校验按数组批量清除多个颜色附件时的数组长度
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] renderTarget : 当前渲染目标，可为 nullptr
         * \param [in] colorCount : 调用方传入的颜色数量
         * \return 合法返回 T3D_OK；colorCount 超出颜色输出数量返回 T3D_ERR_OUT_OF_BOUND
         */
        static TResult checkClearColorArray(const char *tag, const char *func,
            const RenderTarget *renderTarget, uint32_t colorCount);

        /**
         * \brief 校验按像素矩形清除单个颜色附件的参数，并将矩形裁剪到附件当前 mip 的像素边界内
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的调用方函数名
         * \param [in] renderTarget : 当前渲染目标，可为 nullptr
         * \param [in] attachmentIndex : 颜色附件下标
         * \param [in] rect : 待清除像素矩形（左上角原点、Y 轴向下）
         * \param [out] outX : 裁剪后的左上角 X
         * \param [out] outY : 裁剪后的左上角 Y
         * \param [out] outWidth : 裁剪后的宽度；为 0 表示空操作
         * \param [out] outHeight : 裁剪后的高度；为 0 表示空操作
         * \param [out] outTargetHeight : 目标附件当前 mip 的总高度（供 GL 翻转 Y 轴用）
         * \return 合法返回 T3D_OK；附件下标越界返回 T3D_ERR_OUT_OF_BOUND；
         *         附件为空返回 T3D_ERR_INVALID_POINTER；rect.x < 0 或 rect.y < 0 返回 T3D_ERR_INVALID_PARAM
         */
        static TResult checkClearColorRect(const char *tag, const char *func,
            const RenderTarget *renderTarget, uint32_t attachmentIndex, const ClearRect &rect,
            uint32_t &outX, uint32_t &outY, uint32_t &outWidth, uint32_t &outHeight, uint32_t &outTargetHeight);

        /**
         * \brief 校验 blit 源/目标（Texture 或 RenderTarget）的子资源范围、层数匹配、负偏移与可变性
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的函数名
         * \param [in] srcTex : 源纹理（与 srcRT 二选一）
         * \param [in] srcRT : 源渲染目标（与 srcTex 二选一）
         * \param [in] dstTex : 目标纹理（与 dstRT 二选一）
         * \param [in] dstRT : 目标渲染目标（与 dstTex 二选一）
         * \param [in] srcOffset : 源区域偏移
         * \param [in] size : 传输区域尺寸
         * \param [in] dstOffset : 目标区域偏移
         * \param [in] srcSubresource : 源子资源范围
         * \param [in] dstSubresource : 目标子资源范围
         * \param [out] outEffectiveSrcSub : 可选，校验通过时输出在提交时刻固化的源子资源（含默认态下从 RenderTarget 解析出的附件选择，即使解析后仍为全零）
         * \param [out] outEffectiveDstSub : 可选，校验通过时输出在提交时刻固化的目标子资源
         * \return 合法返回 T3D_OK；空指针返回 T3D_ERR_INVALID_POINTER；越界返回 T3D_ERR_OUT_OF_BOUND；
         *         其余非法或不兼容参数返回 T3D_ERR_INVALID_PARAM
         * \remarks 展开后的 mipCount 须一致。mipCount 大于 1 时只允许整层、无缩放拷贝，并逐级执行。
         *          深度 / 模板只允许完整子资源。压缩格式局部 blit 须块对齐。
         *          整数格式禁止缩放或跨格式 blit（不能走线性采样路径）。
         */
        static TResult checkBlitSubresources(const char *tag, const char *func,
            const Texture *srcTex, const RenderTarget *srcRT,
            const Texture *dstTex, const RenderTarget *dstRT,
            const Vector3 &srcOffset, const Vector3 &size, const Vector3 &dstOffset,
            const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource,
            TextureSubresource *outEffectiveSrcSub = nullptr,
            TextureSubresource *outEffectiveDstSub = nullptr);

        /**
         * \brief 校验 copyTexture 的源/目标像素缓冲、子资源范围、三维子区域盒、压缩块对齐与同资源重叠
         * \param [in] tag : 错误日志标签
         * \param [in] func : 写入日志的函数名
         * \param [in] src : 源像素缓冲
         * \param [in] dst : 目标像素缓冲
         * \param [in] srcSubresource : 源子资源范围
         * \param [in] dstSubresource : 目标子资源范围
         * \param [in] srcBox : 源子区域三维盒（全 0 表示整层）
         * \param [in] dstX : 目标 X 偏移
         * \param [in] dstY : 目标 Y 偏移
         * \param [in] dstZ : 目标 Z 偏移
         * \param [out] out : 校验通过时写入解析后的拷贝信息
         * \return 合法返回 T3D_OK；空指针返回 T3D_ERR_INVALID_POINTER；越界返回 T3D_ERR_OUT_OF_BOUND；
         *         格式/采样数/维度/对齐/重叠/不可变等非法参数返回 T3D_ERR_INVALID_PARAM
         */
        static TResult checkCopyTexture(const char *tag, const char *func,
            const PixelBuffer *src, const PixelBuffer *dst,
            const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource,
            const TextureBox &srcBox, uint32_t dstX, uint32_t dstY, uint32_t dstZ,
            TextureCopyInfo &out);

        /**
         * \brief 把 formatSupport 按格式打到日志
         * \param [in] tag : 日志标签
         * \note 跳过下标 0（E_PF_UNKNOWN），从 1 打印到 kPixelFormatCount - 1。每位用字母或 '-' 表示
         */
        void logFormatSupport(const char *tag) const;
    };
}


#endif  /*__T3D_RHI_CAPABILITIES_H__*/
