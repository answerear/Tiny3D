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


#ifndef __T3D_DEPTH_STENCIL_STATE_H__
#define __T3D_DEPTH_STENCIL_STATE_H__


#include "Render/T3DRenderResource.h"
#include "Render/T3DRenderConstant.h"


namespace Tiny3D
{
    /**
     * \brief 单面的模板比较函数和三种模板操作。D3D11 与 GLES3 分别从 FrontFace、BackFace 读取
     */
    TSTRUCT()
    struct T3D_ENGINE_API StencilOpDesc
    {
        /// 该面的模板比较函数。D3D11 与 GLES3 写入对应面的 StencilFunc
        TPROPERTY()
        CompareFunction StencilFunc = CompareFunction::kAlwaysPass;

        /// 模板测试失败时的操作。D3D11 与 GLES3 写入对应面的 StencilFailOp
        TPROPERTY()
        StencilOp       StencilFailOp = StencilOp::kKeep;

        /// 模板测试通过且深度测试失败时的操作。D3D11 与 GLES3 写入对应面的 StencilDepthFailOp
        TPROPERTY()
        StencilOp       StencilDepthFailOp = StencilOp::kKeep;

        /// 模板与深度测试都通过时的操作。D3D11 与 GLES3 写入对应面的 StencilPassOp
        TPROPERTY()
        StencilOp       StencilPassOp = StencilOp::kKeep;
    };

    /**
     * \brief 深度与模板状态描述。DepthStencilState 保存它，onLoad 交给活动 RHI 的 createDepthStencilState
     */
    TSTRUCT()
    struct T3D_ENGINE_API DepthStencilDesc
    {
        /// 深度测试开关。D3D11 写入 DepthEnable，GLES3 写入 depthTestEnabled
        TPROPERTY()
        bool            DepthTestEnable = true;
        
        /// 深度写入开关。D3D11 为 true 时写 DEPTH_WRITE_MASK_ALL，否则写 DEPTH_WRITE_MASK_ZERO。GLES3 写入 depthWriteEnabled
        TPROPERTY()
        bool            DepthWriteEnable = true;
        
        /// 深度比较函数。D3D11 写入 DepthFunc，GLES3 写入 depthFunc
        TPROPERTY()
        CompareFunction DepthFunc = CompareFunction::kLess;

        /// 模板测试开关。D3D11 写入 StencilEnable，GLES3 写入 stencilEnabled
        TPROPERTY()
        bool            StencilEnable = false;
        
        /// 模板参考值。D3D11 记在状态对象上，绑定深度模板时传给 OMSetDepthStencilState。GLES3 写入 stencilRef，并作为 glStencilFuncSeparate 的参考值
        TPROPERTY()
        uint32_t        StencilRef = 0;
        
        /// 模板读掩码。D3D11 写入 StencilReadMask，GLES3 写入 stencilReadMask
        TPROPERTY()
        uint8_t         StencilReadMask = 0xFF;
        
        /// 模板写掩码。D3D11 写入 StencilWriteMask，GLES3 写入 stencilWriteMask
        TPROPERTY()
        uint8_t         StencilWriteMask = 0xFF;

        /// 正面模板比较与操作，D3D11 与 GLES3 从这里读取正面
        TPROPERTY()
        StencilOpDesc   FrontFace {};
        
        /// 背面模板比较与操作，D3D11 与 GLES3 从这里读取背面
        TPROPERTY()
        StencilOpDesc   BackFace {};
    };

    template class T3D_ENGINE_API RenderStateResource<DepthStencilDesc, RHIDepthStencilState>;
    
    /**
     * \brief 深度模板状态资源。构造只把哈希和描述交给基类，RHI 对象在 onLoad 里创建
     */
    class T3D_ENGINE_API DepthStencilState : public RenderStateResource<DepthStencilDesc, RHIDepthStencilState>
    {
    public:
        /**
         * \brief 构造 DepthStencilState 并返回，函数内不调用 onLoad
         * \param [in] desc : 深度模板状态描述，交给构造函数保存
         * \param [in] hash : 缓存哈希。为 0 时基类 RenderStateResource 对 desc 的对象表示做 CRC32
         * \return 新建的 DepthStencilState 智能指针
         * \remarks RHI 对象要等 RenderResourceManager::postLoad 调用 onLoad 才会创建
         */
        static DepthStencilStatePtr create(const DepthStencilDesc &desc, uint32_t hash = 0);
        
        /**
         * \brief 返回本资源的类型标识
         * \return Type::kDepthStencilState
         */
        Type getType() const override;

    protected:
        /**
         * \brief 把哈希与描述交给 RenderStateResource 构造
         * \param [in] hash : 缓存哈希。为 0 时基类对 desc 的对象表示做 CRC32
         * \param [in] desc : 深度模板状态描述，拷贝到基类 mDesc
         */
        DepthStencilState(uint32_t hash, const DepthStencilDesc &desc);
        
        /// 默认析构
        ~DepthStencilState() override = default;

        /**
         * \brief 调用活动 RHI 上下文的 createDepthStencilState，把返回值写入 mRHIResource
         * \return 不检查返回指针，始终返回 true。因此创建得到 nullptr 时 postLoad 仍返回 true
         */
        bool onLoad() override;

        /**
         * \brief 把 mRHIResource 置为 nullptr
         * \return 始终返回 true
         */
        bool onUnload() override;
    };
}


#endif  /*__T3D_DEPTH_STENCIL_STATE_H__*/
