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

#ifndef __T3D_TIEMR_SERVICE_H__
#define __T3D_TIEMR_SERVICE_H__


#include "Adapter/T3DTimerInterface.h"
#include "T3DPlatformErrorDef.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 后台线程按到期时间入队，由 pollEvents 在调用线程派发回调
     */
    class TimerService : public ITimerService
    {
    public:
        /// 将 mTimerID 置 0，mIsRunning 置 false
        TimerService();

        /**
         * \brief 若轮询线程在运行，则清除运行标记并 join
         */
        ~TimerService() override;

    protected:
        /**
         * \brief 登记一个定时器
         * \param [in] interval : 间隔毫秒，加到当前时间上作为到期键
         * \param [in] repeat : 为 true 时到期后按当前时间加 interval 重新插入
         * \param [in] callback : 到期回调；为 nullptr 时不登记
         * \return callback 为空返回 INVALID_TIMER_ID。否则返回新 ID：mTimerID 加 1，结果为 0xFFFFFFFF 时改为 1，并写回 mTimerID
         * \remarks 正在 pollEvents 回调中时写入 mToAddTimers，否则在 mTimerListMutex 下写入 mTimers
         */
        ID startTimer(uint32_t interval, bool repeat, const TimerCallback &callback) override;

        /**
         * \brief 停止指定定时器
         * \param [in] timerID : 要停止的 ID
         * \return timerID 等于 INVALID_TIMER_ID 时返回 T3D_ERR_INVALID_TIMERID，否则返回 T3D_OK
         * \remarks 把事件队列里第一个匹配项的 alive 置为 false。正在回调中时把 ID 放入 mToDeleteTimers，否则在锁内调用 deleteTimer。找不到该 ID 时仍返回 T3D_OK
         */
        TResult stopTimer(ID timerID) override;

        /**
         * \brief 启动执行 update 的轮询线程
         * \return 固定返回 T3D_OK
         * \note 把 mIsRunning 置为 true 并创建线程，不检查线程是否已经启动
         */
        TResult init() override;

        /**
         * \brief 派发到期回调，再合并回调期间暂存的增删
         * \return 固定返回 T3D_OK
         * \remarks 持有事件锁时把 mInCallback 置为 true，对 alive 的事件调用 callback，然后清空队列并把 mInCallback 置为 false。随后持有定时器锁，按 mToDeleteTimers 调用 deleteTimer，并把 mToAddTimers 插入 mTimers
         */
        TResult pollEvents() override;

        /**
         * \brief 轮询线程循环：到期项生成事件，然后休眠 10 毫秒
         * \remarks mIsRunning 为 false 时退出。键小于等于当前毫秒时间的项生成 TimerEvent，dt 为当前时间减 timestamp。repeat 为 true 时以当前时间加 interval 重新插入原记录。无论是否重复都从 mTimers 删除当前项。休眠调用 RunnableThread::sleep(10)
         */
        void update();

        /**
         * \brief 从 mTimers 删除第一个 timerID 匹配的项
         * \param [in] timerID : 要删除的 ID
         * \note 本函数不加锁。找不到则不做任何事
         */
        void deleteTimer(uint32_t timerID);

        /**
         * \brief 按到期时间放在 mTimers 里的定时器记录
         */
        struct Timer
        {
            /// 创建时的毫秒时间戳；重复插入时本字段不更新
            int64_t         timestamp {0};
            /// 间隔毫秒数
            int64_t         interval {0};
            /// 定时器 ID
            ID              timerID {INVALID_TIMER_ID};
            /// 到期回调
            TimerCallback   callback {nullptr};
            /// 为 true 时到期后按当前时间加 interval 重新插入
            bool            repeat {false};
            /// 创建时写为 true；update 与 pollEvents 未读取
            bool            alive {false};
        };

        /**
         * \brief 待在 pollEvents 中派发的一次到期事件
         */
        struct TimerEvent
        {
            /// 定时器 ID
            ID              timerID {INVALID_TIMER_ID};
            /// 当前时间与 timestamp 的毫秒差
            uint32_t        dt {0};
            /// 到期回调
            TimerCallback   callback {nullptr};
            /// 为 false 时 pollEvents 跳过回调；stopTimer 只把队列中第一个匹配 ID 标成 false
            bool            alive {true};
        };

        using Timers = TMultimap<int64_t, Timer>;
        using TimerEventQueue = TList<TimerEvent>;
        using DeadTimers = TList<uint32_t>;

        /// 已生效的定时器，键为到期时间
        Timers mTimers {};
        /// 回调期间 startTimer 暂存的定时器，pollEvents 派发结束后并入 mTimers
        Timers mToAddTimers {};
        /// 回调期间 stopTimer 暂存的 ID，pollEvents 派发结束后从 mTimers 删除
        DeadTimers mToDeleteTimers {};
        /// update 写入、pollEvents 派发后清空的事件队列
        TimerEventQueue mTimerEventQueue {};
        /// 最近分配的定时器 ID，构造时为 0
        ID      mTimerID {T3D_INVALID_ID};

        /// update 循环是否继续；析构时置 false 后 join
        bool    mIsRunning {false};

        /// pollEvents 正在执行回调；为 true 时 startTimer 与 stopTimer 改走待处理列表
        bool    mInCallback {false};

        /// 执行 update 的线程
        TThread mPollThread {};
        /// 保护 mTimers。非回调中的 startTimer、update，以及 pollEvents 合并待增删列表时持有
        TMutex mTimerListMutex {};
        /// 保护 mTimerEventQueue
        TRecursiveMutex mEventListMutex {};
    };
}


#endif  /*__T3D_TIEMR_SERVICE_H__*/
