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

#ifndef __T3D_CAMERA_EFFECT_BEHAVIOUR_H__
#define __T3D_CAMERA_EFFECT_BEHAVIOUR_H__


#include "Component/T3DBehaviour.h"


namespace Tiny3D
{
    /**
     * \brief 挂在相机 GameObject 上、按排序键串成后处理链的 Behaviour
     * \remarks 与 CameraBehaviour 并列继承 Behaviour。前向管线用 asCameraEffectBehaviour
     *          从该相机自身的全部组件里收集 isActiveAndEnabled() 的实例，再按 getEffectOrder 升序调用。
     *          仅当源颜色纹理非空，且与最终 RenderTarget 的颜色纹理不是同一张时才会进入效果链。
     */
    TCLASS()
    class T3D_ENGINE_API CameraEffectBehaviour : public Behaviour
    {
        TRTTI_ENABLE(Behaviour)
        TRTTI_FRIEND

    public:
        /// 析构
        ~CameraEffectBehaviour() override;

        /**
         * \brief 供效果链识别本组件
         * \return 恒返回 this
         */
        CameraEffectBehaviour *asCameraEffectBehaviour() override { return this; }

        /**
         * \brief 返回效果链排序键，默认实现读 mEffectOrder
         * \return mEffectOrder，成员缺省为 0；越小越先执行
         * \remarks 相等时保留收集顺序。收集遍历的是 TUnorderedMultimap，该次序不稳定
         */
        TPROPERTY(RTTRFuncName="EffectOrder", RTTRFuncType="getter", "TOOLTIP"="Smaller values run first in the camera effect chain.")
        virtual int32_t getEffectOrder() const { return mEffectOrder; }

        /**
         * \brief 把 mEffectOrder 设为 order
         * \param [in] order : 新的排序键，无范围校验
         * \remarks 派生类若重写 getEffectOrder 且不读 mEffectOrder，本函数不影响链内顺序
         */
        TPROPERTY(RTTRFuncName="EffectOrder", RTTRFuncType="setter")
        void setEffectOrder(int32_t order) { mEffectOrder = order; }

        /**
         * \brief 效果链中的一环：读取 src，把本环节结果写入 dst
         * \param [in] ctx : 前向管线传入的 RHI 上下文；调用前不会 reset
         * \param [in] src : 上一环节的颜色纹理。链首是场景绘制结果；MSAA 或不可作为着色器资源采样时，
         *                   管线会先 blit 到同尺寸同格式的临时 RT，申请失败则仍传入原纹理
         * \param [in] dst : 本环节输出。管线按 src 的宽、高、像素格式从临时 RT 池取出，调用前不清屏；
         *                   申请失败时不会调用本函数
         * \param [in] depth : 相机源 RenderTarget 的深度/模板纹理。没有源 RenderTarget，
         *                     或该目标没有深度附件时为 nullptr
         * \remarks 返回后管线把 dst 整张交给下一环节；链结束且结果与最终颜色纹理不同时，按相机 viewport
         *          把结果 blit 到最终 RenderTarget。不检查 dst 是否写满，未覆盖的像素会留在 dst 中进入后续环节。
         *          进入前若存在 UISystem，会先调用其 kBeforePostProcess；该接口约定自行 setRenderTarget 再绘制。
         *          管线在调用前不 reset，不能假定当前 RT、viewport 或 shader 仍是场景 pass 的状态。
         */
        virtual void onRenderImage(RHIContext *ctx,
                                   RenderTexture *src,
                                   RenderTexture *dst,
                                   RenderTexture *depth) = 0;

    protected:
        /// 默认构造
        CameraEffectBehaviour() = default;

        /**
         * \brief 以指定 UUID 构造，并交给 Behaviour
         * \param [in] uuid : 组件唯一标识
         */
        explicit CameraEffectBehaviour(const UUID &uuid);

        /**
         * \brief 把 src 整张 blit 到 dst，然后 reset 上下文
         * \param [in] ctx : RHI 上下文；为 nullptr 时直接返回
         * \param [in] src : 源纹理；为 nullptr 时直接返回
         * \param [in] dst : 目标纹理；为 nullptr，或无法据此创建 RenderTarget 时直接返回
         * \remarks 用 dst 创建仅含颜色附件的 RenderTarget，再以默认参数调用 ctx->blit。
         *          D3D11、OpenGL4、OpenGLES3 与 Vulkan 窗口后端把 size 为零当作整张传输。
         *          不检查 blit 的返回值；只要 RenderTarget 创建成功就会接着 ctx->reset()。
         */
        void blitCopy(RHIContext *ctx, RenderTexture *src, RenderTexture *dst);

        /// 效果链排序键，缺省 0；getEffectOrder 的默认实现返回它
        int32_t mEffectOrder {0};
    };
}


#endif  /*__T3D_CAMERA_EFFECT_BEHAVIOUR_H__*/
