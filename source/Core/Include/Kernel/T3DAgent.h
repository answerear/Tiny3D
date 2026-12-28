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

#ifndef __T3D_AGENT_H__
#define __T3D_AGENT_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "Kernel/T3DSettings.h"
#include "ImageCodec/T3DImageCodecBase.h"
#include "Performance/T3DFPSCounter.h"
#include "RHI/T3DRHICapabilities.h"


namespace Tiny3D
{
    // using PollEvents = TFunction<bool()>;
    /// runForEditor 里 Agent::update 之后调用的逻辑更新回调
    using Update = TFunction<void()>;
    /// beginRender 之前的回调
    using PreEngineRender = TFunction<void()>;
    /// pipeline.render 之后、endRender 之前的回调
    using OnEngineRender = TFunction<void()>;
    /// endRender 之后、swapBuffers 之前的回调
    using PostEngineRender = TFunction<void()>;
    /// 帧末安全点执行的任务，由 postFrameEndTask 投递
    using FrameEndTask = TFunction<void()>;
    /// GPU 设备丢失通知回调（由 Agent 在主线程安全点触发，每次设备丢失仅触发一次）
    using DeviceLostCallback = TFunction<void(const DeviceLostInfo &)>;
    /// 设备丢失回调注册句柄（0 表示无效句柄）
    using DeviceLostCallbackHandle = uint64_t;

    /**
     * \brief 主线程与 RHI 线程单帧分项耗时快照（单位：毫秒）
     */
    struct T3D_ENGINE_API FrameTimingStats
    {
        double   cpuFrameMs {0.0};        ///< 整帧墙钟耗时（beginFrame 到 endFrame 结束，ms）
        double   beginFrameClearMs {0.0}; ///< beginFrame 中 RHIThread::exchange() 析构上一批命令耗时（ms）
        double   mainUpdateMs {0.0};      ///< 主线程 update() 耗时（ms）
        double   mainRecordMs {0.0};      ///< 主线程 renderOneFrame()（剔除 + 渲染录制 + swapBuffers 入队 + GC）耗时（ms）
        double   waitRHIMs {0.0};         ///< waitRHIBatch() 等待 RHI 线程执行完成耗时（ms）
        double   rhiExecuteMs {0.0};      ///< RHI 线程执行上一批命令耗时（ms）
        uint32_t rhiCommandCount {0};     ///< 上一批 RHI 命令条数
    };

    /**
     * \brief 编辑器主循环注入回调（供 runForEditor 使用）
     * \remarks update 在 Agent::update 之后、渲染之前调用；
     *          preRender / onRender / postRender 分别在 RHI beginRender 前、
     *          endRender 前、endRender 后调用。
     *          三个 typedef 底层都是 TFunction<void()>，分开命名只为让调用点看得出时序。
     */
    struct EditorRunningData
    {
        // PollEvents          pollEvents {nullptr};
        Update              update {nullptr};       ///< 可选：Agent::update 之后
        PreEngineRender     preRender {nullptr};    ///< 可选：beginRender 之前
        OnEngineRender      onRender {nullptr};     ///< 可选：pipeline.render 之后、endRender 之前
        PostEngineRender    postRender {nullptr};   ///< 可选：endRender 之后、swapBuffers 之前
    };

    /**
     * \brief 引擎入口单例，串联配置、插件、RHI、场景更新与渲染帧循环
     */
    class T3D_ENGINE_API Agent : public Singleton<Agent>
    {
    public:
        /// 默认构造，函数体为空，不创建子系统
        Agent();

        /**
         * \brief 拆掉引擎：清空帧末任务，关闭已 startup 的 UISystem，停止 RHI 线程并 destroy 活动渲染器与管线，卸载场景与各类资源，销毁待删组件与 GameObject，卸载插件，再销毁 Input、Time、事件、对象追踪与日志，最后 MemoryManager::exit
         */
        virtual ~Agent();

        /**
         * \brief 获取整数版本号
         * \return 编译期版本常量（当前为 0x00000001）
         */
        uint32_t getVersion() const;

        /**
         * \brief 获取版本号字符串
         * \return 静态字面量（当前为 "0.0.0.1"）
         */
        const char *getVersionString() const;

        /**
         * \brief 获取版本代号名
         * \return 静态字面量（当前为 "Rosetta"）
         */
        const char *getVersionName() const;

        /// 返回引擎配置常量引用
        const Settings &getSettings() const { return mSettings; }

        /// 返回引擎配置可变引用（调用方可直接修改，无额外校验）
        Settings &getSettings() { return mSettings; }

        /**
         * \brief 活动渲染器非空时，把 info 与默认窗口交给 RHIRenderer::getEditorInfo
         * \param [in] info : 原样转发，本函数不读写其内容；无活动渲染器时为空操作
         */
        void getEditorInfo(void *info) const;

        /**
         * \brief 从配置文件初始化引擎
         * \param [in] argc : 参数个数，必须 ≥ 1（使用 argv[0] 作为应用路径）
         * \param [in] argv : 命令行参数
         * \param [in] autoCreateWindow : 是否在 initRenderer 后创建并登记默认窗口
         * \param [in] isWindowApp : true 创建真实窗口，false 创建 NullRenderWindow
         * \param [in] config : 配置文件名，默认 "Tiny3D.cfg"
         * \param [in] maxEvent : 事件管理器容量，传给 EventManager
         * \return 调用成功返回 T3D_OK；argc==0 返回 T3D_ERR_INVALID_PARAM；任一步失败返回该步错误码
         * \note ArchiveManager 在 loadConfig 里创建。成功路径会 initTime，管线非空时按 renderSettings.enableDynamicBatch 打开动态合批，并在末尾把 mIsRunning 置 true 后调用 applicationDidFinishLaunching
         */
        TResult init(int32_t argc, char *argv[], bool autoCreateWindow, bool isWindowApp, const String &config = "Tiny3D.cfg", uint32_t maxEvent = 0);

        /**
         * \brief 用内存中的 Settings 初始化引擎（不读配置文件）
         * \param [in] argc : 参数个数，必须 ≥ 1
         * \param [in] argv : 命令行参数
         * \param [in] autoCreateWindow : 是否创建并登记默认窗口
         * \param [in] isWindowApp : true 创建真实窗口，false 创建 NullRenderWindow
         * \param [in] settings : 赋给 mSettings。不调用 loadConfig
         * \param [in] maxEvent : 事件管理器容量
         * \return 调用成功返回 T3D_OK；argc==0 返回 T3D_ERR_INVALID_PARAM；任一步失败返回该步错误码
         * \note initSystem 之后写入 mSettings、initTime，并在管线非空时 enableDynamicBatch。ArchiveManager 在这里 create，因为本重载不走 loadConfig
         */
        TResult init(int32_t argc, char *argv[], bool autoCreateWindow, bool isWindowApp, const Settings &settings, uint32_t maxEvent = 0);

        /**
         * \brief 按 mSettings.renderSettings 创建默认渲染窗口，并写入 mDefaultWindow
         * \param [out] window : 创建出的窗口
         * \param [in] isWindowApp : true 用 RenderWindow，false 用 NullRenderWindow
         * \return 成功返回 T3D_OK；创建失败返回 T3D_ERR_RENDER_CREATE_WINDOW
         * \note 窗口标题会改写成 "Tiny3D " + 版本代号 + "(" + 版本号 + ") - " + 原标题。MSAA.Count 固定为 4，Quality 固定为 0，不读 renderSettings.MSAA
         */
        TResult createDefaultRenderWindow(RenderWindowPtr &window, bool isWindowApp);

        /**
         * \brief 将窗口按名称加入 mRenderWindows
         * \param [in] window : 窗口对象，不可为 nullptr
         * \return 成功返回 T3D_OK；空指针返回 T3D_ERR_INVALID_POINTER；无活动 RHI 返回 T3D_ERR_SYS_NOT_INIT
         */
        TResult addRenderWindow(RenderWindowPtr window);

        /**
         * \brief 按名称从 mRenderWindows 移除窗口
         * \param [in] name : 窗口名称
         * \return 成功返回 T3D_OK（名称不存在亦返回 OK）；无活动 RHI 返回 T3D_ERR_SYS_NOT_INIT
         */
        TResult removeRenderWindow(const String &name);

        /**
         * \brief 按名称从 mRenderWindows 查找渲染窗口
         * \param [in] name : 窗口名称
         * \return 找到则返回对应的 RenderWindowPtr；未找到或无活动 RHI 时返回 nullptr
         */
        RenderWindowPtr getRenderWindow(const String &name) const;

        /// 返回默认渲染窗口（可能为 nullptr）
        RenderWindowPtr getDefaultRenderWindow() const { return mDefaultWindow; }

        /**
         * \brief 运行标准主循环直至 mIsRunning 为 false
         * \return 恒返回 true
         * \remarks 帧序：beginFrame → pollEvents → update → renderOneFrame → endFrame；
         *          退出后调用 applicationWillTerminate。
         */
        bool run();

        /**
         * \brief 带编辑器回调的主循环，直到 mIsRunning 为 false
         * \param [in] updateData : update 在 Agent::update 之后调用；preRender / onRender / postRender 与 Application 的同槽回调合并，两者都非空时先跑编辑器回调
         * \return 恒返回 true
         * \remarks 帧序与 run 相同。退出循环后调用 applicationWillTerminate
         */
        bool runForEditor(const EditorRunningData &updateData);

        /**
         * \brief 是否处于播放态
         * \return mIsPlaying，默认 true
         * \remarks Behaviour 的 onUpdate 等仅在播放态或 executeInEditMode 时执行；
         *          Agent 帧循环本身不读取此标志。
         */
        bool isPlaying() const { return mIsPlaying; }

        /// 进入播放态（mIsPlaying = true）
        void enterPlayMode() { mIsPlaying = true; }

        /// 退出播放态（mIsPlaying = false）
        void exitPlayMode() { mIsPlaying = false; }

        /// 渲染一帧（无 pre/post 回调）
        void renderOneFrame();

        /// 通知日志子系统进入后台；Input 单例存在时再 reset
        void appDidEnterBackground();

        /// 回到前台时通知日志子系统
        void appWillEnterForeground();

        /**
         * \brief 处理应用事件；当前仅响应默认窗口的 RESIZED
         * \param [in] event : 应用事件
         * \return 恒返回 true
         */
        bool processEvents(const AppEvent &event);

        /// 返回插件目录路径（loadPlugins 后为 appPath + pluginPath）
        const String &getPluginsPath() const { return mPluginsPath; }

        /**
         * \brief 注册并启动插件（install → startup）
         * \param [in] plugin : 插件实例，不可为 nullptr
         * \return 成功返回 T3D_OK；空指针返回 T3D_ERR_INVALID_POINTER；
         *         重名返回 T3D_ERR_PLG_DUPLICATED；install 或 startup 失败时从插件表 erase 并返回对应错误码。startup 失败不会再调用 uninstall
         */
        TResult installPlugin(Plugin *plugin);

        /**
         * \brief 关闭并卸载插件（shutdown → uninstall），再从插件表移除
         * \param [in] plugin : 插件实例，不可为 nullptr
         * \return 成功返回 T3D_OK；空指针返回 T3D_ERR_INVALID_POINTER；
         *         shutdown/uninstall 失败时不 erase，返回对应错误码
         */
        TResult uninstallPlugin(Plugin *plugin);

        /**
         * \brief 调用 loadPluginFromPath(name, "")
         * \param [in] name : 动态库资源名
         * \return 与 loadPluginFromPath 相同
         */
        TResult loadPlugin(const String &name);

        /**
         * \brief 从目录加载动态库并调用 dllStartPlugin；该 name 已在 mDylibs 中则直接返回
         * \param [in] name : 动态库资源名，传给 DylibManager::loadDylib
         * \param [in] dir : 传给 loadDylib 的目录。loadPlugin 传入空字符串
         * \return 已加载，或 dllStartPlugin 成功，返回 T3D_OK。loadDylib 得到空指针返回 T3D_ERR_INVALID_POINTER；类型不是 kDylib 返回 T3D_ERR_PLG_NOT_DYLIB；没有 dllStartPlugin 返回 T3D_ERR_PLG_NO_FUNCTION；dllStartPlugin 失败返回其错误码，且不写入 mDylibs
         */
        TResult loadPluginFromPath(const String &name, const String &dir);

        /**
         * \brief 先 drainRHICommands，再调用 dllStopPlugin，成功后从 mDylibs 移除并 unloadDylib
         * \param [in] name : mDylibs 的键
         * \return 成功返回 T3D_OK；不在表中返回 T3D_ERR_PLG_NOT_EXISTS；没有 dllStopPlugin 返回 T3D_ERR_PLG_NO_FUNCTION 且不移除；dllStopPlugin 失败返回其错误码，不移除也不 unloadDylib
         */
        TResult unloadPlugin(const String &name);

        /**
         * \brief 枚举已注册的 RHI 渲染器
         * \param [out] renderers : 先 clear 再赋值为 mRenderers 的拷贝
         */
        void enumerateAvailableRenderers(RHIRenderers &renderers) const;

        /**
         * \brief 切换活动 RHI。与当前渲染器是同一指针时直接返回
         * \param [in] renderer : 目标渲染器。实现未判空；与 mActiveRHIRenderer 相同则不再 init
         * \return 指针相同返回 T3D_OK。否则先 destroy 管线、停止 RHI 线程并 destroy 旧渲染器，再调用 renderer->init()，仅 init 成功才写入 mActiveRHIRenderer。随后无论 init 是否成功都调用 initRenderThread，并用它的返回值覆盖 init 的结果；线程启动失败则清空活动渲染器并返回该错误码。管线非空时再 init 管线，失败则停线程、清空活动渲染器并返回该错误码
         */
        TResult setActiveRHIRenderer(RHIRendererPtr renderer);

        /// 返回当前活动 RHI 渲染器（可能为 nullptr）
        RHIRendererPtr getActiveRHIRenderer() const;

        /**
         * \brief 返回活动 RHI 的 Context
         * \return 活动渲染器为空时返回 nullptr；否则返回对应的 RHIContext 智能指针
         */
        RHIContextPtr getActiveRHIContext() const;

        /**
         * \brief 返回当前活动渲染器的能力集（只读门面）
         * \return 存在活动 RHI 上下文时返回其 RHICapabilities；否则返回全 false/0 默认能力集
         */
        const RHICapabilities &getRenderCapabilities() const;

        /**
         * \brief 查询当前活动渲染设备是否已丢失（只读门面，线程安全）
         * \return 存在活动 RHI 上下文且已发生设备丢失时返回 true，否则返回 false
         */
        bool isDeviceLost() const;

        /**
         * \brief 获取首次触发 GPU 设备丢失的诊断信息快照
         * \return 存在活动 RHI 上下文时返回其 DeviceLostInfo；否则返回默认空快照
         */
        DeviceLostInfo getDeviceLostInfo() const;

        /**
         * \brief 主动检测当前活动渲染设备状态并在丢失时分发通知
         * \return 设备正常或无活动上下文时返回 T3D_OK；检测到设备丢失时返回 T3D_ERR_RENDER_DEVICE_LOST
         */
        TResult checkDeviceLost();

        /**
         * \brief 注册 GPU 设备丢失回调（始终在主线程安全点调用，每个失效设备仅触发一次）
         * \param [in] callback : 回调函数；为空时返回 0
         * \return 非零注册句柄，用于后续 removeDeviceLostCallback 注销
         */
        DeviceLostCallbackHandle addDeviceLostCallback(DeviceLostCallback callback);

        /**
         * \brief 按句柄注销 GPU 设备丢失回调（允许在回调执行期间安全注销）
         * \param [in] handle : addDeviceLostCallback 返回的句柄；0 或不存在的句柄将被忽略
         */
        void removeDeviceLostCallback(DeviceLostCallbackHandle handle);

        /**
         * \brief 设置发生不可恢复的 GPU 设备丢失时是否自动退出主循环
         * \param [in] enable : true（默认）在触发完所有回调后自动将 mIsRunning 置为 false 以干净退出；
         *                      false 交由上层回调自行决定弹窗提示或退出时机（可调用 requestExit()）
         */
        void setExitOnDeviceLost(bool enable) { mExitOnDeviceLost = enable; }

        /// 查询发生 GPU 设备丢失时是否默认自动退出主循环
        bool isExitOnDeviceLost() const { return mExitOnDeviceLost; }

        /// 请求干净退出主循环（将 mIsRunning 置为 false）
        void requestExit() { mIsRunning = false; }

        /// 返回当前渲染管线（默认是 ForwardRenderPipeline，初始化前为 nullptr）
        RenderPipeline *getRenderPipeline() const;

        /// 返回高层图形门面单例（初始化前为 nullptr）
        Graphics *getGraphics() const;

        /// 查询当前是否处于一帧渲染命令录制窗口内（beginRender 与 endRender 之间）
        bool isInRenderFrame() const { return mIsInRenderFrame; }

        /// 设置应用是否在后台继续运行（转发 Application）
        void setRunInBackground(bool enable) { T3D_APPLICATION.setRunInBackground(enable); }

        /// 查询应用是否在后台继续运行
        bool isRunInBackground() const { return T3D_APPLICATION.isRunInBackground(); }

        /**
         * \brief 按 renderer->getName() 插入 mRenderers，不改为活动渲染器
         * \param [in] renderer : 渲染器。实现未判空
         * \return 插入成功返回 T3D_OK；同名已存在返回 T3D_ERR_DUPLICATED_ITEM
         */
        TResult addRHIRenderer(RHIRendererPtr renderer);

        /**
         * \brief 登记运行时 UI。传入空指针则清空 mUISystem 与启动标志
         * \param [in] system : UI 实现。已有非空实现时不替换
         * \return 传入空指针，或仅登记成功，返回 T3D_OK；已有实现返回 T3D_ERR_DUPLICATED_ITEM。mIsRunning 为 true 时立刻 startupUISystem，startup 失败导致实现被清空时返回 T3D_ERR_FAIL
         * \remarks mIsRunning 为 false 时只登记。init 在创建窗口之后调用 startupUISystem
         */
        TResult setUISystem(UISystemPtr system);

        /// 当前 UI 实现；未加载 UI 时为 nullptr
        UISystem *getUISystem() const { return mUISystem.get(); }

        /**
         * \brief 按 renderer->getName() 从 mRenderers 擦除，不调用 destroy
         * \param [in] renderer : 渲染器。实现未判空。擦除的是同名项，不比较指针是否同一对象
         * \return 找到并擦除返回 T3D_OK；名称不在表中返回 T3D_ERR_NOT_FOUND
         */
        TResult removeRHIRenderer(RHIRendererPtr renderer);

        /**
         * \brief 按名称查找已注册 RHI 渲染器
         * \param [in] name : 渲染器名称
         * \return 命中返回对象，否则返回 nullptr
         */
        RHIRendererPtr getRHIRenderer(const String &name) const;

        /**
         * \brief T3D_ENABLE_RHI_THREAD 开启时 trigger mRHIEvent
         * \note 不调用 RHIThread::resume，因此不会 exchange 命令表
         */
        void resumeEngineThread();

        /**
         * \brief 转发到 mImageCodec->addImageCodec
         * \param [in] type : 文件类型
         * \param [in] codec : 编解码器。是否接受空指针由 ImageCodec 决定，本函数不检查
         * \return mImageCodec->addImageCodec 的返回值。mImageCodec 为空时会解引用
         */
        TResult addImageCodec(ImageCodecBase::FileType type, ImageCodecBase *codec);

        /**
         * \brief 转发到 mImageCodec->removeImageCodec
         * \param [in] type : 文件类型
         * \return mImageCodec->removeImageCodec 的返回值。mImageCodec 为空时会解引用
         */
        TResult removeImageCodec(ImageCodecBase::FileType type);

        /**
         * \brief 启用 RHI 线程且工作线程仍在运行时，resume 并等待 mRHIEvent
         * \remarks T3D_ENABLE_RHI_THREAD 未定义时函数体为空。mRHIRunnable 为空或 isRunning 为 false 时直接返回。RHIThread::resume 会先 exchange 再 trigger 事件
         */
        void flushRHICommands();

        /**
         * \brief 连续调用两次 flushRHICommands
         * \remarks 实现注释写明：一次 flush 只把入队表推去执行，执行完的表要等下一次 exchange 才清空，所以做两次。unloadPlugin 与 unloadPlugins 在卸载动态库前会调用本函数
         */
        void drainRHICommands();

        /**
         * \brief 先 waitRHIBatch，再 drainRHICommands
         * \remarks 仅在 T3D_ENABLE_RHI_THREAD 下有操作。工作线程未运行时直接返回。实现注释写明：不等 beginFrame 那一批就 flush，exchange 会在 RHI 线程遍历命令表时清表。waitRHIBatch 用 mRHIBatchInFlight 记账，endFrame 不会再等同一次
         */
        void syncRHIThread();

        /**
         * \brief 投递一个在帧末安全点执行的任务
         * \param [in] task : 待执行任务，空任务被忽略
         * \remarks 帧中间 RHI 线程正在执行上一帧的命令，此时销毁 GPU 资源就是跨线程
         *          的 use-after-free；而本帧刚入队的命令要到下一帧才执行，只等一次
         *          帧同步也不够。凡是要销毁场景 / 渲染目标 / 插件的操作都应该投递到
         *          这里，由 endFrame 在 RHI 线程空闲且命令排空之后执行
         */
        void postFrameEndTask(FrameEndTask task);

        /// 获取完整 FPS 统计快照
        const FPSStats &getFPSStats() const { return mFPSCounter.getStats(); }

        /// 获取当前采样窗口 FPS
        double getCurrentFPS() const { return mFPSCounter.getCurrentFPS(); }

        /// 获取平均 FPS
        double getAverageFPS() const { return mFPSCounter.getAverageFPS(); }

        /// 获取最高 FPS
        double getMaxFPS() const { return mFPSCounter.getMaxFPS(); }

        /// 获取最低 FPS
        double getMinFPS() const { return mFPSCounter.getMinFPS(); }

        /// 重置 FPS 统计（平均、最高、最低与帧计数清零）
        void resetFPSStats() { mFPSCounter.reset(); }

        /// 获取最近一个完整帧的主线程 / RHI 线程分项耗时统计
        const FrameTimingStats &getFrameTimingStats() const { return mLastFrameTiming; }

    protected:
        /**
         * \brief 初始化平台路径、CRC、Application、日志、事件、ObjectTracer 与各 Manager
         * \param [in] appPath : 应用路径（通常为 argv[0]）
         * \param [in] maxEvent : 事件队列容量
         * \return 成功返回 T3D_OK；任一步失败返回该步错误码
         */
        TResult initSystem(const String &appPath, uint32_t maxEvent);

        /**
         * \brief 初始化 Application 单例
         * \return 成功返回 Application::init 结果；单例不存在返回 T3D_ERR_INVALID_POINTER
         */
        TResult initApplication();

        /**
         * \brief 创建 Logger，并以 startup(1000, "Agent", true, true) 启动
         * \return mLogger 为空时返回 T3D_ERR_FAIL，否则返回 startup 的结果
         * \note 不读取 Settings::logSettings
         */
        TResult initLogSystem();

        /**
         * \brief 创建 EventManager
         * \param [in] maxEvent : 事件容量
         * \return 恒返回 T3D_OK
         */
        TResult initEventSystem(uint32_t maxEvent);

        /**
         * \brief 创建 ObjectTracer（启用追踪）
         * \return 恒返回 T3D_OK
         */
        TResult initObjectTracer();

        /**
         * \brief 创建资源、渲染、序列化等管理器、ImageCodec、ForwardRenderPipeline 与 Input；Application 已存在时把 Input 登记为事件监听
         * \return 恒返回 T3D_OK
         * \note 不创建 ArchiveManager，也不检查各 create 的返回值
         */
        TResult initManagers();

        /**
         * \brief 创建 ArchiveManager，加载平台档案插件，并把 cfgPath 反序列化进 mSettings
         * \param [in] cfgPath : 传给 archive->read 的文件名
         * \return 插件加载或反序列化失败时返回该步错误码，否则返回 T3D_OK
         * \note Android 加载 "AndroidAssetArchive"，档案名为空字符串、类型 "AndroidAsset"。其它平台加载 "FileSystemArchive"，档案名为 mAppPath、类型 "FileSystem"。loadArchive 的返回值未判空
         */
        TResult loadConfig(const String &cfgPath);

        /**
         * \brief 设置 mPluginsPath，并按 pluginSettings.plugins 逐个 loadPlugin
         * \return 成功返回 T3D_OK；首个失败插件的错误码
         */
        TResult loadPlugins();

        /**
         * \brief 先 drainRHICommands；对每个 dylib，若取到 dllStopPlugin 则调用，返回 T3D_OK 时才 unloadDylib；最后无条件 clear mDylibs
         * \return 最后一次实际调用的 dllStopPlugin 结果；没有任何符号被调用时保持 T3D_OK
         */
        TResult unloadPlugins();

        /**
         * \brief 按 renderSettings.renderer 名称取渲染器并 setActiveRHIRenderer
         * \return 未找到返回 T3D_ERR_PLG_NOT_LOADED，否则返回 setActiveRHIRenderer 结果
         */
        TResult initRenderer();

        /**
         * \brief 在渲染器与窗口就绪后启动已登记的 UISystem
         * \remarks startup 失败时注销该实现，不中断引擎初始化。
         */
        void startupUISystem();

        /**
         * \brief 场景管理器初始化
         * \return 没有函数体，无法判断成功或失败时的取值
         * \note Core 内没有这个函数的定义
         */
        TResult initSceneManager();

        /**
         * \brief 创建 Time 单例（若尚未创建），注入 timeSettings，并调用 start()
         */
        void initTime();

        /**
         * \brief 创建 RHIThread runnable；T3D_ENABLE_RHI_THREAD 开启时以名称 "RHIThread" 启动工作线程
         * \return 未启用 RHI 线程时返回 T3D_OK，否则返回 mRHIThread.start 的结果
         */
        TResult initRenderThread();

        /**
         * \brief mRHIRunnable 非空时停止 RHI 线程：启用 RHI 线程则先 resume 并等待 mRHIEvent，然后 stop 并 wait
         */
        void stopRenderThread();

        /**
         * \brief 渲染一帧：preRender、beginRender、管线 cull/render、onRender、endRender、postRender、各窗口 swapBuffers，再 GC 渲染状态与渲染缓冲
         * \param [in] preRender : beginRender 之前调用；空函数则跳过
         * \param [in] onRender : pipeline->render 之后、endRender 之前调用；空函数则跳过
         * \param [in] postRender : endRender 之后、swapBuffers 之前调用；空函数则跳过
         * \note 直接调用 mActiveRHIRenderer->getContext()，活动渲染器为空时会解引用。管线非空时 cull(mSceneMgr->getCurrentScene()) 再 render
         */
        void renderOneFrame(const PreEngineRender &preRender, const OnEngineRender &onRender, const PostEngineRender &postRender);

        /**
         * \brief 派发事件；当前场景非空时 flushPendingStart，再按 Time::stepFixed 最多调用 8 次 Scene::fixedUpdate，然后 Scene::update。UISystem 非空时无论有无场景都 update
         * \note Scene::update 先 GameObject::update 再 lateUpdate。单帧固定步上限是 Agent.cpp 里的 kMaxFixedStepsPerFrame
         */
        void update();

        /**
         * \brief 帧开始：Time 单例存在时 tick；T3D_ENABLE_RHI_THREAD 开启时 resume RHI 线程并把 mRHIBatchInFlight 置为 true
         */
        void beginFrame();

        /**
         * \brief 帧结束：Input 单例存在时 endFrame，然后 waitRHIBatch、动画 update、AssignableObject::assign、销毁待删组件与 GameObject，最后 runFrameEndTasks
         */
        void endFrame();

        /**
         * \brief 队列为空则返回；否则先 flushRHICommands，再交换出当前任务列表并逐个执行
         * \remarks endFrame 在 waitRHIBatch 和延迟销毁之后调用。执行期间新投递的任务留在 mFrameEndTasks，本次不跑
         */
        void runFrameEndTasks();

        /**
         * \brief 等 beginFrame 发出的那批 RHI 命令执行完毕，最多等一次
         * \remarks 用 mRHIBatchInFlight 记账，endFrame 与 syncRHIThread 谁先调到谁等，
         *          另一个直接跳过，避免多等一次 mRHIEvent 把自己挂死
         */
        void waitRHIBatch();

        /**
         * \brief 在主线程安全点消费活动 RHI 上下文待分发的设备丢失事件，通知上层回调并按策略决定是否干净退出
         */
        void dispatchPendingDeviceLost();

    protected:
        typedef TMap<String, Plugin*>       Plugins;
        typedef Plugins::iterator           PluginsItr;
        typedef Plugins::const_iterator     PluginsConstItr;
        typedef Plugins::value_type         PluginsValue;

        typedef TMap<String, DylibPtr>      Dylibs;
        typedef Dylibs::iterator            DylibsItr;
        typedef Dylibs::const_iterator      DylibsConstItr;
        typedef Dylibs::value_type          DylibsValue;

        using RenderWindows = TMap<String, RenderWindowPtr>;

        using FrameEndTasks = TList<FrameEndTask>;

        struct DeviceLostCallbackEntry
        {
            DeviceLostCallbackHandle    handle {0};
            DeviceLostCallback          callback {nullptr};
        };
        using DeviceLostCallbacks = TArray<DeviceLostCallbackEntry>;

        AssignableObjectManagerPtr  mAssignableObjMgr {nullptr};    ///< 异步赋值对象管理器

        Logger                  *mLogger {nullptr};                 ///< 日志对象
        EventManager            *mEventMgr {nullptr};               ///< 事件管理器
        ObjectTracer            *mObjTracer {nullptr};              ///< 对象内存跟踪

        RenderPipelinePtr       mRenderPipeline {nullptr};          ///< 渲染管线
        GraphicsPtr             mGraphics {nullptr};                ///< 高层图形门面单例
        RenderWindowPtr         mDefaultWindow {nullptr};           ///< 默认渲染窗口
        RHIRendererPtr          mActiveRHIRenderer {nullptr};       ///< 当前活动 RHI
        UISystemPtr             mUISystem {nullptr};                ///< 当前运行时 UI 实现
        bool                    mUISystemStarted {false};           ///< UISystem::startup 是否已成功

        AnimationPlayerMgrPtr   mAniPlayerMgr {nullptr};            ///< 动画播放器管理器
        ArchiveManagerPtr       mArchiveMgr {nullptr};              ///< 档案管理器
        SerializerManagerPtr    mSerializerMgr {nullptr};           ///< 序列化管理器
        DylibManagerPtr         mDylibMgr {nullptr};                ///< 动态库管理器
        MeshManagerPtr          mMeshMgr {nullptr};                 ///< 网格资源管理器
        SkeletonManagerPtr      mSkeletonMgr {nullptr};             ///< 骨架资源管理器
        AnimationManagerPtr     mAnimationMgr {nullptr};            ///< 动画资源管理器
        PrefabManagerPtr        mPrefabMgr {nullptr};               ///< 预制体资源管理器
        ShaderManagerPtr        mShaderMgr {nullptr};               ///< 着色器资源管理器
        MaterialManagerPtr      mMaterialMgr {nullptr};             ///< 材质资源管理器
        TextureManagerPtr       mTextureMgr {nullptr};              ///< 纹理资源管理器
        SceneManagerPtr         mSceneMgr {nullptr};                ///< 场景资源管理器
        AssetManagerPtr         mAssetMgr {nullptr};                ///< 资源加载门面
        ImageCodecPtr           mImageCodec {nullptr};              ///< 图像编解码器
        ImageManagerPtr         mImageMgr {nullptr};                ///< 图像管理器

        RenderStateManagerPtr   mRenderStateMgr {nullptr};          ///< 渲染状态管理器
        RenderBufferManagerPtr  mRenderBufferMgr {nullptr};         ///< 渲染缓冲区管理器

        Plugins                 mPlugins {};                        ///< 已 install 的插件表
        Dylibs                  mDylibs {};                         ///< 已加载的动态库
        RHIRenderers            mRenderers {};                      ///< 已注册的 RHI 渲染器

        RenderWindows           mRenderWindows {};                  ///< 已登记的渲染窗口

        String                  mAppPath {};                        ///< 程序路径
        String                  mAppName {};                        ///< 程序名称
        String                  mPluginsPath {"."};                 ///< 插件目录
        String                  mProjectPath {};                    ///< 游戏项目路径

        Settings                mSettings {};                       ///< 引擎配置

        Time                   *mTime {nullptr};                    ///< 全局时间单例
        Input                  *mInput {nullptr};                   ///< 全局输入单例
        FPSCounter              mFPSCounter {};                     ///< 帧率统计器
        FrameTimingStats        mPendingFrameTiming {};             ///< 当前帧正在采集的分项耗时
        FrameTimingStats        mLastFrameTiming {};                ///< 最近完整一帧的分项耗时快照
        int64_t                 mFrameStartUs {0};                  ///< 当前帧 beginFrame 起始微秒时间戳
        int64_t                 mAccumulatedWaitRHIUs {0};          ///< 当前帧累计 waitRHIBatch 微秒耗时
        bool                    mIsPlaying {true};                  ///< 播放态标志

        RunnableThread          mRHIThread {};                      ///< RHI 工作线程
        RHIThreadPtr            mRHIRunnable {nullptr};             ///< RHI 线程执行体
        Event                   mRHIEvent {};                       ///< 与 RHI 线程同步的事件
        bool                    mRHIBatchInFlight {false};          ///< beginFrame 发出的那批命令是否还没等过

        FrameEndTasks           mFrameEndTasks {};                  ///< 帧末安全点待执行的任务
        DeviceLostCallbacks     mDeviceLostCallbacks {};            ///< GPU 设备丢失回调列表
        DeviceLostCallbackHandle mNextDeviceLostCallbackHandle {1}; ///< 下一个分配的设备丢失回调句柄
        bool                    mExitOnDeviceLost {true};           ///< 设备丢失后是否默认干净退出主循环

        bool                    mIsRunning {false};                 ///< 主循环是否在运行
        bool                    mIsInRenderFrame {false};           ///< 是否处于 beginRender 与 endRender 之间的帧录制窗口
        bool                    mIsWindowApp {true};                ///< 是否为窗口应用（离线控制台工具为 false，不初始化前向渲染管线）
    };

    #define T3D_AGENT   Agent::getInstance()

    T3D_EXTERN_SINGLETON(Agent)
}


#endif    /*__T3D_AGENT_H__*/
