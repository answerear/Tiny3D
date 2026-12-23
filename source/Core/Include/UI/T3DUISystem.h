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


#ifndef __T3D_UI_SYSTEM_H__
#define __T3D_UI_SYSTEM_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "UI/T3DUICanvas.h"
#include <memory>


namespace Tiny3D
{
    /**
     * \brief 运行时 UI 接口。插件经 Agent::setUISystem 登记，未登记时 Agent::getUISystem() 为 nullptr
     * \remarks Core 管理画布身份、业务回调和请求状态；后端管理实际组件、文档和模型快照。
     */
    class T3D_ENGINE_API UISystem : public Object
    {
        friend class UICanvas;
        friend class UIConnection;
    public:
        ~UISystem() override;

        /// 主线程调用。每个激活的相机宿主仅允许一块受管画布，不接管场景已有组件。
        TResult createCanvas(Camera *camera, const UICanvasDesc &desc, UICanvas &out);

        /**
         * \brief 返回实现名称
         * \return 名称常量引用。Agent 在重复登记、startup 失败和析构关闭时把它写入日志
         */
        virtual const String &getName() const = 0;

        /**
         * \brief 启动 UI 实现
         * \return 成功返回 T3D_OK，失败后实现应回滚已创建的资源。
         * \remarks Agent::init 在 initRenderer 之后调用；autoCreateWindow 为 true 时默认窗口已经创建。mIsRunning 为 true 时 setUISystem 会立刻调用。
         *          失败时 Agent 记录日志，把登记指针和 mUISystemStarted 都清掉，引擎初始化继续。
         */
        virtual TResult startup() = 0;

        /**
         * \brief 关闭 UI 实现
         * \remarks ~Agent 仅在 startup 已成功时调用，位于销毁活动 RHI 与卸载场景之前，返回后立刻清空登记指针。
         *          实现须先 releaseAll 再关闭后端。插件退出时可重复调用。
         */
        virtual void shutdown() = 0;

        /**
         * \brief 每帧更新 UI
         * \remarks Agent::update 在当前场景的 Scene::update 之后调用；没有当前场景时同样调用。
         *          后端投递输入后调用 dispatchActions，再提交模型变更，每块活动画布更新一次布局。
         */
        virtual void update() = 0;

        /**
         * \brief 绘制一台相机在指定阶段的 UI
         * \param [in] ctx : 本帧 RHI 上下文。ForwardRenderPipeline 传入活动渲染器的 Context，可以为 nullptr
         * \param [in] camera : 当前正在渲染的相机
         * \param [in] target : 本阶段绘制目标，可以为 nullptr。kBeforePostProcess 为相机源 RenderTarget，源目标为空时改为相机 RenderTarget；kOverlay 为 camera->getRenderTarget()
         * \param [in] phase : 绘制阶段
         * \remarks 仅按排序绘制该相机和阶段的活动画布，不清屏、不更新布局、不调业务代码。
         */
        virtual void render(RHIContext *ctx, Camera *camera, RenderTarget *target, UIRenderPhase phase) = 0;

        /**
         * \brief 指针是否落在 UI 上
         * \return 最近一次处理输入后，指针是否与活动画布交互
         */
        virtual bool isPointerOverUI() const = 0;

        /**
         * \brief UI 文本输入是否占用键盘
         * \return 文本输入处理器存在且其 TextInputContext 非空时返回 true，否则 false
         * \remarks 编辑器在返回 true 时不把 IME 交给 ImGui，也不因 ImGui 的 WantTextInput 关闭引擎输入
         */
        virtual bool wantsKeyboard() const = 0;

        /**
         * \brief 清除全部业务订阅并释放画布，保留系统供下一次 Play 使用。
         * \remarks 卸载业务 DLL 前必须在回调栈之外调用。动作内调用只会在本批派发结束时完成后端清理。
         */
        void releaseAll();

    protected:
        UISystem();
        virtual TResult createCanvasImpl(uint64_t id, Camera *camera, const UICanvasDesc &desc) = 0;
        virtual TResult bindModelImpl(uint64_t id, const String &name, const UIState &initial) = 0;
        virtual TResult setValueImpl(uint64_t id, const String &key, const UIValue &value) = 0;
        virtual TResult declareActionImpl(uint64_t id, const String &name) = 0;
        virtual void loadDocumentImpl(uint64_t id, const String &path) = 0;
        virtual void closeCanvasImpl(uint64_t id) = 0;
        virtual void releaseAllImpl() = 0;

        /// 输入遍历期间只入队，退出后端输入栈后再派发。
        void queueAction(uint64_t id, const String &name);
        void dispatchActions();
        void discardActions(uint64_t id);
        void markDocumentPending(uint64_t id);
        void reportDocumentStatus(uint64_t id, TResult result, const String &message = {});
        void invalidateCanvas(uint64_t id);

    private:
        struct State;
        std::unique_ptr<State> mState;
        void requestDocument(uint64_t id, const String &path);
    };
}


#endif  /*__T3D_UI_SYSTEM_H__*/
