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

#pragma once


#include "EditorPrerequisites.h"

#include "CppBuildSystem.h"


namespace Tiny3D
{
    NS_BEGIN(Editor)

    /**
     * @brief Play / Stop 与业务插件加载的协调者
     * @remarks
     *   业务 DLL 在打开工程时就加载，而不是等到点 Play。这一点和 Unity 一致，原因
     *   在于反序列化：场景里挂着的自定义 Behaviour，如果加载场景时类型还没注册，
     *   会被静默丢弃（见 T3DRttrArchive），用户再随手保存一次场景，脚本挂载信息就
     *   永久没了。所以类型必须在场景之前就位。
     *
     *   而「编译时 DLL 被占用」这个真实痛点由影子拷贝解决，不靠推迟加载来回避。
     */
    class PlayModeController
        : public EventHandler
        , public Allocator
        , public Singleton<PlayModeController>
    {
    public:
        PlayModeController() = default;

        ~PlayModeController() override = default;

        /**
         * @brief 工程打开后、加载场景之前调用
         * @remarks 顺序不能颠倒：先让业务类型注册进 RTTR，场景里的自定义组件才认得出来
         */
        TResult onProjectOpened();

        /// 工程关闭前调用，卸载业务插件并清理影子副本
        void onProjectClosing();

        /**
         * @brief 每帧调用，推进后台 C++ 构建的状态机
         * @remarks 构建跑在后台线程上，这里只负责查状态。查到跑完就把后续动作（热重载 /
         *          进 Play / 报校验结论）投递到帧末安全点
         */
        void onFrameUpdate();

        /// 后台 C++ 构建是否正在进行（含跑完还没落地的那一小段）
        bool isBuildInFlight() const
        {
            return mPendingAction != PendingAction::kNone;
        }

        /// 当前是否在 Play 态
        bool isPlaying() const { return T3D_AGENT.isPlaying(); }

        /// 是否具备进入 Play 的条件（工程已打开且有运行时场景）
        bool canPlay() const;

        /**
         * @brief 请求进入 Play 态
         * @return 投递成功返回 T3D_OK；不具备 Play 条件返回错误码
         * @remarks 真正的切换推迟到帧末安全点执行。UI 回调跑在帧中间，那时 RHI 线程
         *          正拿着上一帧的命令在绘制，而进 Play 可能触发插件热重载，把整个场景
         *          连同它的 GPU 资源销毁重建，在这里做就是跨线程的 use-after-free
         */
        TResult play();

        /// 请求退出 Play 态并还原场景，同样推迟到帧末安全点执行
        TResult stop();

        /**
         * @brief 请求编译业务 C++ 插件，产物有更新则热重载
         * @remarks 业务代码只在打开工程和点 Play 时才编译，新写的 TCLASS 在那之前不在
         *          RTTR 里，Inspector 的 Add Component 因此看不到它。这个入口让用户改完
         *          代码随时让新类型生效。与 play 同样推迟到帧末安全点：热重载会把整个
         *          场景连同 GPU 资源销毁重建，在 UI 回调里做就是跨线程的 use-after-free
         */
        TResult compileCpp();

        /// 是否具备编译业务 C++ 的条件（工程有 C++ 源码、非 Play 态、无待执行的请求）
        bool canCompileCpp() const;

        /**
         * @brief 只编译 Runtime 变体，不做打包
         * @remarks Runtime 变体平时不参与构建，误用编辑器专有 API 要到导出时才暴露。
         *          这个入口让用户随时确认代码仍然是可发布的
         */
        TResult validateRuntimeBuild();

        /// 业务插件当前是否已加载
        bool isGamePluginLoaded() const { return !mLoadedShadowName.empty(); }

    protected:
        /// 后台构建跑完之后要接着做的事
        enum class PendingAction
        {
            kNone,
            /// 编译菜单：编完只热重载
            kReload,
            /// Play：编完热重载再进 Play
            kPlay,
            /// 校验 Runtime：编完只报结论，不动已加载的产物
            kValidate
        };

        /// play 的实际实现，只在帧末安全点被调用
        TResult doPlay();

        /// stop 的实际实现，只在帧末安全点被调用
        TResult doStop();

        /**
         * @brief 起一次后台构建，记下跑完要做什么
         * @return 投递成功返回 T3D_OK
         */
        TResult beginAsyncBuild(CppBuildSystem::Variant variant, PendingAction action);

        /// 后台构建落地，只在帧末安全点被调用
        void onBuildFinished(PendingAction action, bool succeeded);

        /**
         * @brief 产物比当前加载的那份新就热重载，没加载过则补加载
         * @remarks 产物可能是编辑器编的，也可能是 Visual Studio 编的——两边现在共用同一棵
         *          构建树、同一个输出目录，所以这里只看产物的修改时间，不关心谁编的
         */
        TResult applyBuiltAssembly();

        /// 影子拷贝 + loadPluginFromPath
        TResult loadGamePlugin();

        /// 卸载业务插件，并删掉刚解锁的那份影子副本
        TResult unloadGamePlugin();

        /**
         * @brief 热重载业务插件
         * @remarks 严格按序：销毁场景中所有对象 → 卸载旧 DLL（RTTR 自动注销旧类型）
         *          → 加载新 DLL → 重新加载场景。任何一个指向旧 DLL 内对象的残留引用
         *          都会在 FreeLibrary 之后变成悬垂指针，所以销毁必须彻底
         */
        TResult reloadGamePlugin();

        /// 场景有改动则先落盘，Stop 时要靠磁盘上的这份还原
        TResult saveSceneIfDirty();

        /// 卸载当前运行时场景，按指定资产 UUID（优先固定基线）从磁盘重新加载并通知各视图重建
        TResult reloadScene(const UUID &overrideSceneUUID = UUID::INVALID);

        /// 进入 Play 后对 runtime 场景尚未 Awake 的 Behaviour 补发 Awake / OnEnable / pending-start
        void awakeRuntimeBehaviours();

        /// 清掉编辑器侧对场景对象的引用（选中项与 Hierarchy 树），避免卸载后变成悬垂指针
        void clearEditorReferences();

        /**
         * @brief 立刻执行引擎的延迟销毁队列
         * @remarks GameObject::destroy 只是把对象排进队列，真正的 onDestroy 要等到
         *          Agent::endFrame。但组件是按 UUID 登记在全局表 Component::msComponents
         *          里的，注册用的是 emplace（撞 key 不覆盖）。卸载场景后马上按同一个
         *          UUID 把它重新加载回来时，旧组件还占着槽位，新组件注册不进去，
         *          TransformNode::setupHierarchy 查表拿到的全是旧对象，等帧末旧对象
         *          真被销毁，新场景树就成了一堆悬垂指针。所以卸载和重新加载之间必须
         *          把队列冲干净。同理，卸载业务 DLL 之前也必须冲，否则帧末对
         *          已 FreeLibrary 的 Behaviour 做虚调用会直接崩。
         */
        void flushPendingDestroys();

    protected:
        /// 当前已加载的影子副本逻辑名，为空表示业务插件未加载
        String mLoadedShadowName {};
        /// 已加载影子副本对应的产物修改时间，用来判断产物是否有更新
        long_t mLoadedAssemblyTime {0};
        /// 已投递但尚未执行的 Play / Stop 请求，防止同一帧内重复投递
        bool mPendingModeChange {false};
        /// 已投递但尚未执行的编译请求，编译期间菜单项置灰，防止重复投递
        bool mPendingCompile {false};
        /// 后台构建跑完之后要做的事，kNone 表示当前没有后台构建
        PendingAction mPendingAction {PendingAction::kNone};
        /// 构建结果已投递到帧末、还没执行，避免 onFrameUpdate 重复投递
        bool mPendingBuildResult {false};
    };

    #define PLAY_MODE_CTRL (PlayModeController::getInstance())

    NS_END
}
