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


#ifndef __T3D_RENDER_STATE_H__
#define __T3D_RENDER_STATE_H__


#include "Render/T3DBlendState.h"
#include "Render/T3DDepthStencilState.h"
#include "Render/T3DRasterizerState.h"


namespace Tiny3D
{
    /**
     * \brief 同时保存混合、深度模板、光栅化三份描述。描述变化或当前状态指针为空时，向 RenderStateManager 取对应状态
     */
    TCLASS()
    class T3D_ENGINE_API RenderState : public Object
    {
        TRTTI_ENABLE(Object)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 默认构造一个 RenderState
         * \return 新建的 RenderState 智能指针。三份状态指针按成员初始值是 nullptr，三份描述按成员初始值做值初始化
         */
        static RenderStatePtr create();
        
        /// 返回 mBlendState。构造后为 nullptr；setBlendDesc 写入 loadBlendState 的结果，postLoad 失败时该结果为 nullptr
        BlendStatePtr getBlendState() const { return mBlendState; }

        /// 返回 mDepthStencilState。构造后为 nullptr；setDepthStencilDesc 写入 loadDepthStencilState 的结果，postLoad 失败时该结果为 nullptr
        DepthStencilStatePtr getDepthStencilState() const { return mDepthStencilState; }

        /// 返回 mRasterizerState。构造后为 nullptr；setRasterizerDesc 写入 loadRasterizerState 的结果，postLoad 失败时该结果为 nullptr
        RasterizerStatePtr getRasterizerState() const { return mRasterizerState; }
        
        /// 返回当前保存的 mBlendDesc
        TPROPERTY(RTTRFuncName="BlendDesc", RTTRFuncType="getter")
        const BlendDesc &getBlendDesc() const { return mBlendDesc; }

        /**
         * \brief 用 CRC32 比较混合描述，不同或 mBlendState 为空时更新描述并加载混合状态
         * \param [in] desc : 新的混合描述
         * \remarks CRC 按 sizeof 覆盖整个对象表示。与 mBlendDesc 的 CRC 相同且 mBlendState 非空时直接返回。
         *          否则写入 mBlendDesc，再把 RenderStateManager::loadBlendState(mBlendDesc, 新描述的 CRC) 的结果赋给 mBlendState
         */
        TPROPERTY(RTTRFuncName="BlendDesc", RTTRFuncType="setter")
        void setBlendDesc(const BlendDesc &desc);

        /// 返回当前保存的 mDepthStencilDesc
        TPROPERTY(RTTRFuncName="DepthStencilDesc", RTTRFuncType="getter")
        const DepthStencilDesc &getDepthStencilDesc() const { return mDepthStencilDesc; }

        /**
         * \brief 用 CRC32 比较深度模板描述，不同或 mDepthStencilState 为空时更新描述并加载深度模板状态
         * \param [in] desc : 新的深度模板描述
         * \remarks CRC 按 sizeof 覆盖整个对象表示。与 mDepthStencilDesc 的 CRC 相同且 mDepthStencilState 非空时直接返回。
         *          否则写入描述，再把 loadDepthStencilState 的结果赋给 mDepthStencilState
         */
        TPROPERTY(RTTRFuncName="DepthStencilDesc", RTTRFuncType="setter")
        void setDepthStencilDesc(const DepthStencilDesc &desc);

        /// 返回当前保存的 mRasterizerDesc
        TPROPERTY(RTTRFuncName="RasterizerDesc", RTTRFuncType="getter")
        const RasterizerDesc &getRasterizerDesc() const { return mRasterizerDesc; }

        /**
         * \brief 用 CRC32 比较光栅化描述，不同或 mRasterizerState 为空时更新描述并加载光栅化状态
         * \param [in] desc : 新的光栅化描述
         * \remarks CRC 按 sizeof 覆盖整个对象表示。与 mRasterizerDesc 的 CRC 相同且 mRasterizerState 非空时直接返回。
         *          否则写入描述，再把 loadRasterizerState 的结果赋给 mRasterizerState
         */
        TPROPERTY(RTTRFuncName="RasterizerDesc", RTTRFuncType="setter")
        void setRasterizerDesc(const RasterizerDesc &desc);

    protected:
        /// 当前混合描述。仅 setBlendDesc 在 CRC 不同或 mBlendState 为空时写入
        BlendDesc           mBlendDesc {};
        /// 当前深度模板描述。仅 setDepthStencilDesc 在 CRC 不同或 mDepthStencilState 为空时写入
        DepthStencilDesc    mDepthStencilDesc {};
        /// 当前光栅化描述。仅 setRasterizerDesc 在 CRC 不同或 mRasterizerState 为空时写入
        RasterizerDesc      mRasterizerDesc{};

        /// loadBlendState 的结果。postLoad 失败时为 nullptr
        BlendStatePtr           mBlendState {nullptr};
        /// loadDepthStencilState 的结果。postLoad 失败时为 nullptr
        DepthStencilStatePtr    mDepthStencilState {nullptr};
        /// loadRasterizerState 的结果。postLoad 失败时为 nullptr
        RasterizerStatePtr      mRasterizerState {nullptr};
    };
}


#endif  /*__T3D_RENDER_STATE_H__*/
