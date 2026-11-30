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


#ifndef __T3D_APPLICATION_H__
#define __T3D_APPLICATION_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DSingleton.h"
#include "Application/T3DAppEvents.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class Platform;

    /**
     * \brief 应用事件监听器。notifyEventListeners 对每个非空监听器调用 onAppEvent
     */
    class T3D_PLATFORM_API IAppEventListener
    {
    public:
        /// 默认析构
        virtual ~IAppEventListener() = default;

        /**
         * \brief 纯虚。收到一条应用事件
         * \param [in] event : notifyEventListeners 传入的事件
         */
        virtual void onAppEvent(const AppEvent &event) = 0;
    };

    /**
     * \brief 应用单例。持有 Platform 与事件监听器，并提供生命周期与帧回调
     * \remarks 继承 Singleton<Application>。WindowApplication 与 ConsoleApplication 共用这一实例槽
     */
    class T3D_PLATFORM_API Application : public Allocator, public Singleton<Application>
    {
    public:
        /**
         * \brief getType 返回的应用种类
         */
        enum class Type : uint32_t
        {
            /// 数值 0。ConsoleApplication::getType 返回它
            kConsoleApp = 0,
            /// 数值 1。WindowApplication::getType 返回它
            kWindowApp = 1,
        };
        
        /**
         * \brief 用 T3D_NEW Platform() 初始化 mPlatform
         */
        Application();
     
        /**
         * \brief 用 T3D_SAFE_DELETE 释放 mPlatform
         */
        ~Application();

        /**
         * \brief 纯虚。返回具体应用类型
         * \return WindowApplication 返回 kWindowApp，ConsoleApplication 返回 kConsoleApp
         */
        virtual Type getType() const = 0;

        /**
         * \brief 初始化构造时创建的 Platform
         * \return mPlatform 为 nullptr 时返回 T3D_ERR_INVALID_POINTER，否则返回 mPlatform->init() 的结果
         */
        virtual TResult init();

        /**
         * \brief 调用 T3D_PLATFORM.poll
         * \return 返回 T3D_OK。其值为 0，作为 bool 即 false
         */
        virtual bool pollEvents();

        /**
         * \brief 基类不处理事件
         * \param [in] event : 未使用
         * \return 固定返回 true
         */
        virtual bool processEvents(const AppEvent &event);

        /// 基类空实现
        virtual void release();

        /**
         * \brief 基类没有原生应用对象
         * \return 固定返回 nullptr
         */
        virtual void *getNativeAppObject() const;

        /**
         * \brief 基类空实现，不保存 enable
         * \param [in] enable : 未使用
         */
        virtual void setRunInBackground(bool enable);

        /**
         * \brief 基类固定视为允许后台运行
         * \return 固定返回 true
         */
        virtual bool isRunInBackground() const;
     
        /**
         * \brief 纯虚。Agent::init 在插件、渲染器、可选窗口与 UI 就绪且 mIsRunning 置 true 之后调用
         * \param [in] argc : 传给 Agent::init 的参数个数
         * \param [in] argv : 传给 Agent::init 的参数数组
         * \return 由派生类决定。Agent::init 用 T3D_FAILED 判断，失败则中断初始化
         */
        virtual TResult applicationDidFinishLaunching(int32_t argc, char* argv[]) = 0;

        /**
         * \brief 纯虚。进入后台时由平台事件调用
         * \remarks SDL 事件监视在 SDL_APP_DIDENTERBACKGROUND 时调用。SDLApplication::processEvents 在 APP_WINDOWEVENT_MINIMIZED 且未允许后台运行时也会调用
         */
        virtual void applicationDidEnterBackground() = 0;

        /**
         * \brief 纯虚。回到前台时由平台事件调用
         * \remarks SDL 事件监视在 SDL_APP_WILLENTERFOREGROUND 时调用。SDLApplication::processEvents 在从最小化还原且未允许后台运行时也会调用
         */
        virtual void applicationWillEnterForeground() = 0;

        /**
         * \brief 纯虚。应用即将终止时调用
         * \remarks SDL 事件监视在 SDL_APP_TERMINATING 时调用。Agent::run 与 Agent::runForEditor 在主循环退出后也会调用
         */
        virtual void applicationWillTerminate() = 0;

        /**
         * \brief 纯虚。SDL 事件监视在 SDL_APP_LOWMEMORY 时调用
         */
        virtual void applicationLowMemory() = 0;

        /**
         * \brief 基类空实现。SDLApplication::processEvents 在 APP_WINDOWEVENT_FOCUS_GAINED 时调用
         */
        virtual void applicationFocusGained();

        /**
         * \brief 基类空实现。SDLApplication::processEvents 在 APP_WINDOWEVENT_FOCUS_LOST 时调用
         */
        virtual void applicationFocusLost();

        /**
         * \brief 基类空实现。Agent::renderOneFrame 在 RHIContext::beginRender 之前调用
         * \remarks Agent 对该 beginRender 的注释是：Vulkan 上为 waitFence、acquire 与 beginCmdBuf
         */
        virtual void onPreRender() {}

        /**
         * \brief 基类空实现。Agent::renderOneFrame 在管线 render 之后、RHIContext::endRender 之前调用
         * \remarks Agent 注释写明此处可发起 blit、copyBuffer 与 GPU 读回的 Copy。GLES3Context::finishReadback 在复制命令未录制时提示 map 应在 onRender 中调用
         */
        virtual void onRender() {}

        /**
         * \brief 基类空实现。Agent::renderOneFrame 在 RHIContext::endRender 之后、各窗口 swapBuffers 之前调用
         * \remarks Agent 对该 endRender 的注释是：Vulkan 上为 endCmdBuf 与 submit。GLES3Context::finishReadback 提示 unmap 应在 onPostRender 中调用
         */
        virtual void onPostRender() {}

        /**
         * \brief 登记事件监听器。同一指针已在列表中时不再加入
         * \param [in] listener : 监听器。为 nullptr 时直接返回
         */
        void addEventListener(IAppEventListener *listener);

        /**
         * \brief 从列表中删掉第一个等于 listener 的指针
         * \param [in] listener : 要移除的监听器。列表中没有它时不改列表
         */
        void removeEventListener(IAppEventListener *listener);

        /**
         * \brief 按登记顺序调用每个非空监听器的 onAppEvent
         * \param [in] event : 传给 onAppEvent 的事件
         * \remarks SDLApplication::pollEvents 在 processEvents 之前调用本函数
         */
        void notifyEventListeners(const AppEvent &event);

    private:
        /// 构造时 T3D_NEW Platform()，析构时 T3D_SAFE_DELETE
        Platform                    *mPlatform;
        /// addEventListener 追加、removeEventListener 删除、notifyEventListeners 遍历
        TArray<IAppEventListener*>  mEventListeners;
    };

    /// 展开为 (Application::getInstance())
    #define T3D_APPLICATION     (Application::getInstance())

    T3D_EXTERN_SINGLETON(Application)
}



#endif  /*__T3D_APPLICATION_H__*/
