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


#ifndef __T3D_APPLICATION_INTERFACE_H__
#define __T3D_APPLICATION_INTERFACE_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "T3DMacro.h"
#include "Application/T3DAppEvents.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 应用事件循环：初始化、轮询事件，并在退出时释放
     */
    class IApplication : public Allocator
    {
        T3D_DECLARE_INTERFACE(IApplication);

    public:
        /**
         * \brief 初始化视频、事件与定时器子系统，并登记应用生命周期事件监视
         * \return 调用成功返回 T3D_OK；子系统初始化失败返回 T3D_ERR_FAIL
         */
        virtual TResult init() = 0;

        /**
         * \brief 取出待处理事件，通知监听者并交给 processEvents
         * \return processEvents 返回 false（收到 APP_QUIT）时返回 false，否则返回 true
         */
        virtual bool pollEvents() = 0;

        /**
         * \brief 处理一条应用事件
         * \param [in] event : 待处理的 AppEvent
         * \return 事件类型为 APP_QUIT 时返回 false，否则返回 true
         * \note 窗口最小化与从最小化恢复时，若未 setRunInBackground(true)，会分别通知进入后台与回到前台
         */
        virtual bool processEvents(const AppEvent &event) = 0;

        /**
         * \brief 退出已初始化的子系统
         */
        virtual void release() = 0;

        /**
         * \brief 平台原生应用对象
         * \return 现有实现返回 nullptr
         */
        virtual void *getNativeAppObject() = 0;

        /**
         * \brief 设置窗口最小化时是否跳过进入后台与回到前台的通知
         * \param [in] enable : 为 true 时，最小化与从最小化恢复不再发这两次通知
         */
        virtual void setRunInBackground(bool enable) = 0;

        /// 是否已要求在最小化时跳过后台与前台通知
        virtual bool isRunInBackground() const = 0;
    };
}



#endif  /*__T3D_APPLICATION_INTERFACE_H__*/
