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


#ifndef __T3D_RASTERIZER_STATE_H__
#define __T3D_RASTERIZER_STATE_H__


#include "T3DConfig.h"
#include "Render/T3DRenderResource.h"
#include "Render/T3DRenderConstant.h"


namespace Tiny3D
{
    /**
     * \brief 光栅化状态描述。RasterizerState 保存它，onLoad 交给活动 RHI 的 createRasterizerState
     * \remarks GLES3 的 createRasterizerState 不读取 FillMode、DepthBiasClamp、DepthClipEnable、AntialiasedLineEnable。
     *          Vulkan 的 createRasterizerState 不读取描述；setRasterizerState 保存整份描述后，管线读取 FillMode、CullMode、FrontAnticlockwise、DepthBias、DepthBiasClamp、SlopeScaledDepthBias。
     *          已查看的 createRasterizerState 都不读取 Conservative，Vulkan 管线也不按该字段名读取
     */
    TSTRUCT()
    struct T3D_ENGINE_API RasterizerDesc
    {
        /// 填充模式。D3D11 与 GL4 的 createRasterizerState 写入 FillMode。Vulkan 管线把它映射成 polygonMode。GLES3 的 createRasterizerState 不读取
        TPROPERTY()
        PolygonMode FillMode = PolygonMode::kSolid;
        
        /// 剔除模式。CullMode 为 kNone 时 GLES3 与 GL4 关闭剔除。D3D11 写入 CullMode。Vulkan 管线映射 cullMode
        TPROPERTY()
        CullingMode CullMode = CullingMode::kBack;

        /// 为 true 时把逆时针三角形当作正面。D3D11 写入 FrontCounterClockwise，GL4 与 GLES3 写入 frontCCW，Vulkan 管线据此选择 FRONT_FACE。T3D_COORDINATION_RH 非 0 时默认 true，为 0 时默认 false
        TPROPERTY()
#if (T3D_COORDINATION_RH)
        bool        FrontAnticlockwise = true;
#else
        bool        FrontAnticlockwise = false;
#endif
        
        /// 深度偏移常量。D3D11 转成 INT 后写入 DepthBias，GL4 与 GLES3 写入 depthBias。Vulkan 管线读取该值
        TPROPERTY()
        Real        DepthBias = 0.0f;
        
        /// 深度偏移钳制。D3D11 与 GL4 的 createRasterizerState 读取。Vulkan 管线读取。GLES3 的 createRasterizerState 不读取
        TPROPERTY()
        Real        DepthBiasClamp = 0.0f;
        
        /// 按多边形斜率缩放的深度偏移。D3D11、GL4、GLES3 的 createRasterizerState 都写入。Vulkan 管线读取该值
        TPROPERTY()
        Real        SlopeScaledDepthBias = 0.0f;
        
        /// 深度裁剪开关。D3D11 与 GL4 的 createRasterizerState 读取。GLES3 的 createRasterizerState 不读取
        TPROPERTY()
        bool        DepthClipEnable = true;
        
        /// 裁剪矩形开关。D3D11 写入 ScissorEnable，GL4 与 GLES3 写入 scissorEnabled。RHIContext::setScissorRect 注明须为 true 才生效
        TPROPERTY()
        bool        ScissorEnable = false;
        
        /// 多重采样开关。D3D11 写入 MultisampleEnable，GL4 与 GLES3 写入 multisampleEnabled
        TPROPERTY()
        bool        MultisampleEnable = false;
        
        /// 线框抗锯齿开关。D3D11 与 GL4 的 createRasterizerState 读取。GLES3 的 createRasterizerState 不读取
        TPROPERTY()
        bool        AntialiasedLineEnable = false;

        /// 着色器交叉编译写入的保守光栅化开关。已查看的 createRasterizerState 均不读取，Vulkan 管线也不按该字段名读取
        TPROPERTY()
        bool        Conservative = false;
    };

    template class T3D_ENGINE_API RenderStateResource<RasterizerDesc, RHIRasterizerState>;
    
    /**
     * \brief 光栅化状态资源。构造只把哈希和描述交给基类，RHI 对象在 onLoad 里创建
     */
    class T3D_ENGINE_API RasterizerState : public RenderStateResource<RasterizerDesc, RHIRasterizerState>
    {
    public:
        /**
         * \brief 构造 RasterizerState 并返回，函数内不调用 onLoad
         * \param [in] desc : 光栅化状态描述，交给构造函数保存
         * \param [in] hash : 缓存哈希。为 0 时基类 RenderStateResource 对 desc 的对象表示做 CRC32
         * \return 新建的 RasterizerState 智能指针
         * \remarks RHI 对象要等 RenderResourceManager::postLoad 调用 onLoad 才会创建
         */
        static RasterizerStatePtr create(const RasterizerDesc &desc, uint32_t hash = 0);
        
        /**
         * \brief 返回本资源的类型标识
         * \return Type::kRasterizerState
         */
        Type getType() const override;

    protected:
        /**
         * \brief 把哈希与描述交给 RenderStateResource 构造
         * \param [in] hash : 缓存哈希。为 0 时基类对 desc 的对象表示做 CRC32
         * \param [in] desc : 光栅化状态描述，拷贝到基类 mDesc
         */
        RasterizerState(uint32_t hash, const RasterizerDesc &desc);

        /// 默认析构
        ~RasterizerState() override = default;
        
        /**
         * \brief 调用活动 RHI 上下文的 createRasterizerState，把返回值写入 mRHIResource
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


#endif  /*__T3D_RASTERIZER_STATE_H__*/
