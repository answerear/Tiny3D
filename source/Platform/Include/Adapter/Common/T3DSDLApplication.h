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

#ifndef __T3D_SDL_APPLICATION_H__
#define __T3D_SDL_APPLICATION_H__

#include "Adapter/T3DApplicationInterface.h"
#include "Memory/T3DMemory.h"
#include <SDL.h>

namespace Tiny3D
{
    /**
     * \brief 基于 SDL 初始化和事件循环的应用程序适配
     */
    class SDLApplication : public IApplication
    {
    public:
        /// 默认构造，函数体为空
        SDLApplication();

        /// 析构，函数体为空
        virtual ~SDLApplication();

        /**
         * \brief 初始化 SDL 视频、事件与定时器子系统，并注册应用事件监视
         * \return 调用成功返回 T3D_OK。SDL_Init(0) 或 SDL_InitSubSystem 失败返回 T3D_ERR_FAIL
         * \remarks 先把 SDL_HINT_IME_SHOW_UI 设为 "1"，再初始化 VIDEO、EVENTS、TIMER，然后 SDL_AddEventWatch
         */
        TResult init() override;

        /**
         * \brief 取出 SDL 事件，通知监听者并交给 processEvents
         * \return processEvents 返回 false 时返回 false；没有事件或未要求退出时返回 true
         * \note 把 SDL_Event 按字节拷到 AppEvent，并断言两者大小相同
         */
        bool pollEvents() override;

        /**
         * \brief 处理退出与窗口焦点、最小化、最大化、还原
         * \param [in] event : 已拷贝的应用事件
         * \return 事件类型为 APP_QUIT 时返回 false，其余返回 true
         * \remarks 获得焦点调用 applicationFocusGained，失去焦点调用 applicationFocusLost。最小化时若未允许后台运行则调用 applicationDidEnterBackground，并把状态设为 kMinimized。最大化只把状态设为 kMaxmized。从最小化还原且未允许后台运行时调用 applicationWillEnterForeground，并把状态设为 kNormal
         */
        bool processEvents(const AppEvent &event) override;

        /**
         * \brief 调用 SDL_Quit
         */
        void release() override;

        /**
         * \brief 返回平台原生应用对象
         * \return 固定返回 nullptr
         */
        void *getNativeAppObject() override;

        /**
         * \brief 设置最小化时是否仍按前台处理
         * \param [in] enable : 写入 mRunInBackground
         */
        void setRunInBackground(bool enable) override { mRunInBackground = enable; }

        /**
         * \brief 返回是否允许在最小化时跳过后台/前台切换通知
         * \return mRunInBackground，默认 false
         */
        bool isRunInBackground() const override { return mRunInBackground; }

    protected:
        /**
         * \brief processEvents 根据窗口事件更新的状态
         */
        enum class WindowState : uint32_t
        {
            /// 初始值，以及收到 APP_WINDOWEVENT_RESTORED 之后
            kNormal,
            /// 收到 APP_WINDOWEVENT_MINIMIZED
            kMinimized,
            /// 收到 APP_WINDOWEVENT_MAXIMIZED
            kMaxmized,
        };

        /// 由 processEvents 根据最小化、最大化、还原更新
        WindowState mState {WindowState::kNormal};
        /// 为 true 时，最小化不调用 applicationDidEnterBackground，从最小化还原也不调用 applicationWillEnterForeground
        bool mRunInBackground {false};
    };
}


#endif  /*__T3D_SDL_APPLICATION_H__*/
