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


namespace Tiny3D
{
    /**
     * \brief 运行时 UI 的绘制阶段。ForwardRenderPipeline::renderForward 对每台相机按阶段各调用一次 UISystem::render
     */
    enum class UIRenderPhase : uint32_t
    {
        /// 场景 pass 已 endPass、相机 PostRender Behaviour 之后，后处理与 blit 之前。目标是相机源 RenderTarget，源目标为空时用相机 RenderTarget。源目标与最终目标不同时，画进该目标的内容会进入后处理
        kBeforePostProcess = 0,
        /// blit 之后。目标是 camera->getRenderTarget()，这一阶段的绘制不再进入后处理
        kOverlay,
    };

    /**
     * \brief 运行时 UI 接口。插件经 Agent::setUISystem 登记，未登记时 Agent::getUISystem() 为 nullptr
     * \remarks 已有实现时再次登记会被拒绝。方法体由派生类实现，仓库内的覆盖是 RmlUiSystem。
     */
    class T3D_ENGINE_API UISystem : public Object
    {
    public:
        /**
         * \brief 析构
         * \remarks 定义在 T3DUISystem.cpp，函数体为空
         */
        ~UISystem() override;

        /**
         * \brief 返回实现名称
         * \return 名称常量引用。Agent 在重复登记、startup 失败和析构关闭时把它写入日志
         */
        virtual const String &getName() const = 0;

        /**
         * \brief 启动 UI 实现
         * \return 调用成功返回 T3D_OK。RmlUiSystem 在 Rml::Initialise 失败时返回 T3D_ERR_FAIL
         * \remarks Agent::init 在 initRenderer 之后调用；autoCreateWindow 为 true 时默认窗口已经创建。mIsRunning 为 true 时 setUISystem 会立刻调用。
         *          失败时 Agent 记录日志，把登记指针和 mUISystemStarted 都清掉，引擎初始化继续。
         *          RmlUiSystem 已经初始化则直接返回 T3D_OK；初始化失败时删掉刚创建的接口。成功且 Application 实例存在时，把输入桥注册为事件监听。
         */
        virtual TResult startup() = 0;

        /**
         * \brief 关闭 UI 实现
         * \remarks ~Agent 仅在 startup 已成功时调用，位于销毁活动 RHI 与卸载场景之前，返回后立刻清空登记指针。
         *          RmlUiPlugin::shutdown 也会调用。RmlUiSystem 未初始化时直接返回；否则先 releaseAll，卸下文本输入处理器，
         *          Application 实例仍在时移除输入桥监听，再 Rml::Shutdown 并删除 File、System、Render、Input、Text 接口。
         */
        virtual void shutdown() = 0;

        /**
         * \brief 每帧更新 UI
         * \remarks Agent::update 在当前场景的 Scene::update 之后调用；没有当前场景时同样调用。
         *          RmlUiSystem 未初始化时直接返回。没有画布时清空已入队输入并复位性能计数后返回。
         *          有画布时记录性能；输入实例存在且已启用、并且 F8 刚按下时切换调试器。输入被关掉时清空队列，否则把输入投递给画布。
         *          然后尝试加载字体，播放中处理文件变更，再对激活且已有 Context 的画布调用 Context::Update。
         */
        virtual void update() = 0;

        /**
         * \brief 绘制一台相机在指定阶段的 UI
         * \param [in] ctx : 本帧 RHI 上下文。ForwardRenderPipeline 传入活动渲染器的 Context，可以为 nullptr
         * \param [in] camera : 当前正在渲染的相机。前向管线调用前已解引用该指针；RmlUiSystem 仍把 nullptr 当早退
         * \param [in] target : 本阶段绘制目标，可以为 nullptr。kBeforePostProcess 为相机源 RenderTarget，源目标为空时改为相机 RenderTarget；kOverlay 为 camera->getRenderTarget()
         * \param [in] phase : 绘制阶段
         * \remarks RmlUiSystem 在未初始化，或 ctx、camera、target 任一为 nullptr 时直接返回。
         *          只收集 GameObject 与该相机相同、isActiveAndEnabled 为真、阶段匹配且已有 Context 的画布，按 SortOrder 升序绘制；没有这样的画布、取不到大于 0 的目标宽高，或视口宽高不大于 0 时返回。
         *          否则 setRenderTarget、setViewport、beginPass；beginFrame 成功时对画布 Context::Render 并 endFrame，然后 endPass。不调用 clear，也不调用 Context::Update。
         */
        virtual void render(RHIContext *ctx, Camera *camera, RenderTarget *target, UIRenderPhase phase) = 0;

        /**
         * \brief 指针是否落在 UI 上
         * \return 任一 Context 非空的画布 IsMouseInteracting 为真时返回 true，否则 false
         * \remarks RmlUiSystem 不检查 mInitialised，也不检查画布是否激活
         */
        virtual bool isPointerOverUI() const = 0;

        /**
         * \brief UI 文本输入是否占用键盘
         * \return 文本输入处理器存在且其 TextInputContext 非空时返回 true，否则 false
         * \remarks 编辑器在返回 true 时不把 IME 交给 ImGui，也不因 ImGui 的 WantTextInput 关闭引擎输入
         */
        virtual bool wantsKeyboard() const = 0;

        /**
         * \brief 卸掉全部已登记画布的 Rml context
         * \remarks PlayModeController::unloadGamePlugin 在卸载业务插件之前调用。RmlUiSystem::shutdown 一开始也会调用。
         *          T3D_RMLUI_DEBUGGER 下若调试器已启动则 Rml::Debugger::Shutdown，然后清空画布表，并对每个画布 RemoveContext。不调用 Rml::Shutdown，mInitialised 保持原值。
         */
        virtual void releaseAll() = 0;
    };
}


#endif  /*__T3D_UI_SYSTEM_H__*/
