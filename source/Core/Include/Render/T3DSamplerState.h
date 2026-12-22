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


#ifndef __T3D_SAMPLER_STATE_H__
#define __T3D_SAMPLER_STATE_H__


#include "Render/T3DRenderResource.h"
#include "Render/T3DRenderConstant.h"


namespace Tiny3D
{
    /**
     * \brief 采样器描述。SamplerState 保存它，onLoad 交给活动 RHI 的 createSamplerState
     * \remarks GLES3 的 createSamplerState 不读取 MipLODBias。
     *          Vulkan 不读取 BorderColor，边界色固定为 VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE。
     *          GL4 把大于 1000 的 MaxLOD 写成 1000。Vulkan 在 MipFilter 为 kNone 时把 maxLod 写成 0
     */
    TSTRUCT()
    struct T3D_ENGINE_API SamplerDesc
    {
        /// 缩小过滤。与 MipFilter 一起决定 GLES3/GL4 的 min filter。D3D11 把它和 MagFilter、MipFilter、IsComparison 合成 Filter。Vulkan 写入 minFilter
        TPROPERTY()
        FilterOptions       MinFilter {FilterOptions::kLinear};
        
        /// 放大过滤。D3D11 参与合成 Filter。GLES3/GL4 写入 mag filter。Vulkan 写入 magFilter
        TPROPERTY()
        FilterOptions       MagFilter {FilterOptions::kLinear};
        
        /// mip 过滤。与 MinFilter 合成 GLES3/GL4 的 min filter，并参与 D3D11 的 Filter。Vulkan 在其为 kNone 时把 maxLod 写成 0
        TPROPERTY()
        FilterOptions       MipFilter {FilterOptions::kLinear};
        
        /// U 方向寻址。D3D11 写入 AddressU，GLES3/GL4 写入 WRAP_S，Vulkan 写入 addressModeU
        TPROPERTY()
        TextureAddressMode  AddressU {TextureAddressMode::kWrap};
        
        /// V 方向寻址。D3D11 写入 AddressV，GLES3/GL4 写入 WRAP_T，Vulkan 写入 addressModeV
        TPROPERTY()
        TextureAddressMode  AddressV {TextureAddressMode::kWrap};
        
        /// W 方向寻址。D3D11 写入 AddressW，GLES3/GL4 写入 WRAP_R，Vulkan 写入 addressModeW
        TPROPERTY()
        TextureAddressMode  AddressW {TextureAddressMode::kWrap};
        
        /// mip LOD 偏移。D3D11 写入 MipLODBias，GL4 写入 GL_TEXTURE_LOD_BIAS，Vulkan 写入 mipLodBias。GLES3 的 createSamplerState 不读取
        TPROPERTY()
        Real                MipLODBias {0.0f};
        
        /// 各向异性上限。D3D11 与 GL4 原样写入。GLES3 仅在大于 1 且扩展可用时设置，并钳到实现上限。Vulkan 始终写入 maxAnisotropy，大于 1 时才打开各向异性
        TPROPERTY()
        uint32_t            MaxAnisotropy {1};
        
        /// 比较函数。D3D11 始终写入 ComparisonFunc。GLES3 与 GL4 仅在 IsComparison 为 true 时设置比较模式和该函数。Vulkan 写入 compareOp
        TPROPERTY()
        CompareFunction     CompareFunc {CompareFunction::kAlwaysFail};
        
        /// 边界颜色。D3D11 写入 BorderColor。GL4 始终设置 GL_TEXTURE_BORDER_COLOR。GLES3 仅在某一轴为 kBorder 且支持边界钳制时设置。Vulkan 不读取，固定为 VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE
        TPROPERTY()
        ColorRGBA           BorderColor {ColorRGBA::WHITE};
        
        /// 最小 LOD。D3D11 写入 MinLOD，GL4 写入 GL_TEXTURE_MIN_LOD，GLES3 使用该值，Vulkan 写入 minLod
        TPROPERTY()
        Real                MinLOD {0.0f};
        
        /// 最大 LOD。D3D11 原样写入 MaxLOD。GL4 把大于 1000 的值写成 1000。Vulkan 在 MipFilter 为 kNone 时改写为 0，否则原样写入。GLES3 使用该值
        TPROPERTY()
        Real                MaxLOD {FLT_MAX};

        /// 过滤归约模式。kMin / kMax 需要 RHICapabilities::supportsSamplerMinMax，且不能与 IsComparison 同时启用
        TPROPERTY()
        SamplerReductionMode ReductionMode {SamplerReductionMode::kStandard};

        /// 比较采样开关。为 true 时 GLES3/GL4 使用 GL_COMPARE_REF_TO_TEXTURE，为 false 时两者都写成 GL_NONE。D3D11 据此选择比较型 Filter。Vulkan 写入 compareEnable
        TPROPERTY()
        bool                IsComparison {false};
    };

    template class T3D_ENGINE_API RenderStateResource<SamplerDesc, RHISamplerState>;
    
    /**
     * \brief 采样器状态资源。构造只把哈希和描述交给基类，RHI 对象在 onLoad 里创建
     */
    class T3D_ENGINE_API SamplerState : public RenderStateResource<SamplerDesc, RHISamplerState>
    {
    public:
        /**
         * \brief 构造 SamplerState 并返回，函数内不调用 onLoad
         * \param [in] desc : 采样器描述，交给构造函数保存
         * \param [in] hash : 缓存哈希。为 0 时基类 RenderStateResource 对 desc 的对象表示做 CRC32
         * \return 新建的 SamplerState 智能指针
         * \remarks RHI 对象要等 RenderResourceManager::postLoad 调用 onLoad 才会创建
         */
        static SamplerStatePtr create(const SamplerDesc &desc, uint32_t hash = 0);

        /**
         * \brief 按采样器名字改写 desc 里被识别的过滤、寻址和比较字段
         * \param [in] name : 采样器名。长度大于 "sampler" 且不区分大小写地以该前缀开头时去掉前缀，否则整串参与拆词
         * \param [in,out] desc : 被识别的字段就地改写，其余字段保持调用前的值
         * \return 至少识别出一个关键字时返回 true。一个都没有时返回 false，且不改 desc
         * \remarks 先按非字母数字、大小写边界和数字边界拆词，再转成小写匹配，未识别的词跳过。
         *          连续大写算一个词，最后一个大写字母后跟小写时归下一个词。
         *          point 把 Min/Mag/Mip 都设为 kPoint；linear 与 bilinear 把 Min/Mag 设为 kLinear、Mip 设为 kPoint；
         *          trilinear 把三项都设为 kLinear。
         *          repeat 与 wrap 为 kWrap，clamp 为 kClamp，border 为 kBorder；
         *          mirror 为 kMirror，单词 mirroronce 或 mirror 后紧跟 once 为 kMirrorOnce。
         *          寻址词后面若是只含 u/v/w 且长度不超过 3 的词，则只改这些轴，否则 U/V/W 一起改。
         *          compare 与 comparison 把 IsComparison 设为 true，CompareFunc 设为 kLessEqual
         */
        static bool inferDescFromName(const String &name, SamplerDesc &desc);
        
        /**
         * \brief 返回本资源的类型标识
         * \return Type::kSamplerState
         */
        Type getType() const override;
        
    protected:
        /**
         * \brief 把哈希与描述交给 RenderStateResource 构造
         * \param [in] hash : 缓存哈希。为 0 时基类对 desc 的对象表示做 CRC32
         * \param [in] desc : 采样器描述，拷贝到基类 mDesc
         */
        SamplerState(uint32_t hash, const SamplerDesc &desc);

        /// 默认析构
        ~SamplerState() override = default;
        
        /**
         * \brief 调用活动 RHI 上下文的 createSamplerState，把返回值写入 mRHIResource
         * \return 底层创建成功（mRHIResource 非空）返回 true；失败或被能力校验拒绝返回 false
         */
        bool onLoad() override;

        /**
         * \brief 把 mRHIResource 置为 nullptr
         * \return 始终返回 true
         */
        bool onUnload() override;
    };
}


#endif  /*__T3D_SAMPLER_STATE_H__*/
