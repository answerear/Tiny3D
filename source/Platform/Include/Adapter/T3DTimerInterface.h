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

#ifndef __T3D_TIMER_INTERFACE_H__
#define __T3D_TIMER_INTERFACE_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "T3DMacro.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class ITimerListener;

    /**
     * \brief 定时器服务：后台按毫秒间隔入队，由 pollEvents 在调用线程派发回调
     */
    class ITimerService : public Allocator
    {
        T3D_DECLARE_INTERFACE(ITimerService);

    public:
        /// 无效定时器 ID，值等于 T3D_INVALID_ID
        static const ID INVALID_TIMER_ID;

        /**
         * \brief 启动一次性或重复定时器
         * \param [in] interval : 触发间隔，单位毫秒，加在当前毫秒时间戳上得到到期时间
         * \param [in] repeat : 为 true 时到期后按 interval 再次入队；为 false 时只触发一次
         * \param [in] callback : 到期回调。为 nullptr 时不创建定时器
         * \return callback 为 nullptr 时返回 INVALID_TIMER_ID；否则返回新的定时器 ID
         * \note 若在 pollEvents 派发回调期间调用，定时器会延后到本次派发结束再加入队列
         */
        virtual ID startTimer(uint32_t interval, bool repeat, const TimerCallback &callback) = 0;

        /**
         * \brief 停止指定定时器，并作废尚未派发的同 ID 事件
         * \param [in] timerID : startTimer 返回的 ID
         * \return timerID 为 INVALID_TIMER_ID 时返回 T3D_ERR_INVALID_TIMERID，否则返回 T3D_OK
         * \note 在 pollEvents 派发回调期间调用时，删除会延后到本次派发结束
         */
        virtual TResult stopTimer(ID timerID) = 0;

        /**
         * \brief 启动后台计时线程
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult init() = 0;

        /**
         * \brief 在调用线程上派发已到期的定时器回调，并提交回调期间积压的添加与删除
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult pollEvents() = 0;
    };
}


#endif  /*__T3D_TIMER_INTERFACE_H__*/