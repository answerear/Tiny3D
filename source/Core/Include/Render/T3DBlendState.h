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


#ifndef __T3D_BLEND_STATE_H__
#define __T3D_BLEND_STATE_H__


#include "Render/T3DRenderResource.h"
#include "Render/T3DRenderConstant.h"


namespace Tiny3D
{
    /**
     * \brief 混合状态描述。BlendState 保存它，onLoad 交给活动 RHI 的 createBlendState
     * \remarks IndependentBlendEnable 为 false 时，RHICapabilities::checkBlendDesc 与 GLES3 的 createBlendState 只处理 RenderTargetStates[0]。D3D11 仍把该标志和全部槽位写入 D3D11_BLEND_DESC
     */
    TSTRUCT()
    struct T3D_ENGINE_API BlendDesc
    {
        /**
         * \brief 渲染目标槽位上限，等于 T3D_MAX_RENDER_TARGET
         */
        enum
        {
            kMaxRenderTarget = T3D_MAX_RENDER_TARGET
        };

        /**
         * \brief 一个渲染目标槽位的混合参数。D3D11 写入对应 RenderTarget；GLES3 在独立混合关闭时只填充槽位 0
         */
        TSTRUCT()
        struct T3D_ENGINE_API RTBlendDesc
        {
            /// 为 true 时该槽位启用混合。checkBlendDesc 在其为 false 时不检查该槽位的混合因子
            TPROPERTY()
            bool            BlendEnable = false;
            
            /// RGB 源混合因子。D3D11 写入 SrcBlend，GLES3 写入 srcRGB
            TPROPERTY()
            BlendFactor     SrcBlend = BlendFactor::kSrcAlpha;
            
            /// RGB 目标混合因子。D3D11 写入 DestBlend，GLES3 写入 dstRGB
            TPROPERTY()
            BlendFactor     DestBlend = BlendFactor::kOneMinusSrcAlpha;
            
            /// RGB 混合运算。D3D11 写入 BlendOp，GLES3 写入 opRGB
            TPROPERTY()
            BlendOperation  BlendOp = BlendOperation::kAdd;
            
            /// Alpha 源混合因子。D3D11 经 getAlphaBlend 写入 SrcBlendAlpha，GLES3 写入 srcAlpha
            TPROPERTY()
            BlendFactor     SrcBlendAlpha = BlendFactor::kOne;
            
            /// Alpha 目标混合因子。D3D11 经 getAlphaBlend 写入 DestBlendAlpha，GLES3 写入 dstAlpha
            TPROPERTY()
            BlendFactor     DstBlendAlpha = BlendFactor::kZero;
            
            /// Alpha 混合运算。D3D11 写入 BlendOpAlpha，GLES3 写入 opAlpha
            TPROPERTY()
            BlendOperation  BlendOpAlpha = BlendOperation::kAdd;
            
            /// 颜色写掩码，按 BlendColorWriteMask 按位组合。D3D11 经映射写入 RenderTargetWriteMask；GLES3 用 kWriteMaskRed/Green/Blue/Alpha 拆成四通道
            TPROPERTY()
            uint8_t         ColorMask = kWriteMaskAll;
        };

        /// Alpha-to-Coverage 开关。D3D11 写入 AlphaToCoverageEnable，GLES3 写入 alphaToCoverage
        TPROPERTY()
        bool    AlphaToCoverageEnable = false;
        
        /// 为 false 时 checkBlendDesc 与 GLES3 只使用 RenderTargetStates[0]。D3D11 仍把该标志写入 IndependentBlendEnable，并拷贝全部槽位
        TPROPERTY()
        bool    IndependentBlendEnable = false;
        
        /// 各渲染目标槽位的混合参数，数组长度为 kMaxRenderTarget
        TPROPERTY()
        RTBlendDesc    RenderTargetStates[kMaxRenderTarget]{};
    };
    
    /**
     * \brief 混合状态资源。构造只把哈希和描述交给基类，RHI 对象在 onLoad 里创建
     */
    class T3D_ENGINE_API BlendState : public RenderStateResource<BlendDesc, RHIBlendState>
    {
    public:
        /**
         * \brief 构造 BlendState 并返回，函数内不调用 onLoad
         * \param [in] desc : 混合状态描述，交给构造函数保存
         * \param [in] hash : 缓存哈希。为 0 时基类 RenderStateResource 对 desc 的对象表示做 CRC32
         * \return 新建的 BlendState 智能指针
         * \remarks RHI 对象要等 RenderResourceManager::postLoad 调用 onLoad 才会创建
         */
        static BlendStatePtr create(const BlendDesc &desc, uint32_t hash = 0);

        /**
         * \brief 返回本资源的类型标识
         * \return Type::kBlendState
         */
        Type getType() const override;
        
    protected:
        /**
         * \brief 把哈希与描述交给 RenderStateResource 构造
         * \param [in] hash : 缓存哈希。为 0 时基类对 desc 的对象表示做 CRC32
         * \param [in] desc : 混合状态描述，拷贝到基类 mDesc
         */
        BlendState(uint32_t hash, const BlendDesc &desc);

        /// 默认析构
        ~BlendState() override = default;
        
        /**
         * \brief 调用活动 RHI 上下文的 createBlendState，把返回值写入 mRHIResource
         * \return 不检查返回指针，始终返回 true。因此 createBlendState 得到 nullptr 时 postLoad 仍返回 true
         */
        bool onLoad() override;

        /**
         * \brief 把 mRHIResource 置为 nullptr
         * \return 始终返回 true
         */
        bool onUnload() override;
    };

    template class T3D_ENGINE_API RenderStateResource<BlendDesc, RHIBlendState>;
}


#endif  /*__T3D_BLEND_STATE_H__*/
