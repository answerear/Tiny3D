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

#ifndef __T3D_CAMERA_BEHAVIOUR_H__
#define __T3D_CAMERA_BEHAVIOUR_H__


#include "Component/T3DBehaviour.h"


namespace Tiny3D
{
    /**
     * \brief 挂在相机 GameObject 上，在该相机绘制前后接收回调的 Behaviour
     * \remarks 回调为 protected，由友元 ForwardRenderPipeline 调用。管线只取该相机自身
     *          GameObject 上 isActiveAndEnabled() 的实例，不遍历场景树。
     *          onPreRender 在清屏与 setRenderTarget 之前；onPostRender 在场景 pass 的
     *          endPass 之后、UI 与效果链之前。
     */
    TCLASS()
    class T3D_ENGINE_API CameraBehaviour : public Behaviour
    {
        friend class ForwardRenderPipeline;

        TRTTI_ENABLE(Behaviour)
        TRTTI_FRIEND

    public:
        /// 析构
        ~CameraBehaviour() override;

    protected:
        /// 默认构造
        CameraBehaviour() = default;

        /**
         * \brief 以指定 UUID 构造，并交给 Behaviour
         * \param [in] uuid : 组件唯一标识
         */
        explicit CameraBehaviour(const UUID &uuid);

        /**
         * \brief 本相机清屏与 setRenderTarget 之前的回调，基类为空
         * \param [in] ctx : 前向管线传入的 RHI 上下文；基类不使用
         * \remarks 本帧要绑定的 RenderTarget 在调用前已经取出，返回后管线才 setRenderTarget，
         *          再按相机当前 viewport 与 clear 参数清屏。回调里改 viewport / clear 会作用到本帧；
         *          此处 Camera::setRenderTarget 不会替换本帧已取出的目标。
         */
        virtual void onPreRender(RHIContext *ctx);

        /**
         * \brief 本相机场景绘制 endPass 之后的回调，基类为空
         * \param [in] ctx : 前向管线传入的 RHI 上下文；基类不使用
         * \remarks 返回后若存在 UISystem，则绘制 kBeforePostProcess 的 UI，再按条件跑效果链。
         *          ctx->reset() 在该相机本帧渲染末尾才执行，回调改过的 RHI 状态会留给后续步骤。
         */
        virtual void onPostRender(RHIContext *ctx);
    };
}


#endif  /*__T3D_CAMERA_BEHAVIOUR_H__*/
