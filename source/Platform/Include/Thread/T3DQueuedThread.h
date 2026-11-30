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

#ifndef __T3D_QUEUED_THREAD_H__
#define __T3D_QUEUED_THREAD_H__


#include "Thread/T3DRunnable.h"
#include "Thread/T3DSyncObject.h"
#include "Thread/T3DThreadConstant.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class IQueuedJob;
    class QueuedJobPoolDefault;
    class RunnableThread;
    
    /**
     * \brief 在自有 RunnableThread 上循环执行 IQueuedJob 的工作线程
     * \remarks run 在 mTimeToDie 变为 true 之前等待 mJobEvent。executeJob 写入任务并 trigger 该事件；killThread 置标志后再 trigger，使等待返回
     */
    class T3D_PLATFORM_API QueuedThread
        : public Runnable
        , public Noncopyable
    {
    public:
        /// 默认构造。mTimeToDie 初值为 false，mQueuedJob、mOwner、mThread 为空
        QueuedThread() = default;

        /// 默认析构。不调用 killThread，也不 delete mThread
        ~QueuedThread() override = default;
        
        /**
         * \brief new 一个 RunnableThread，并以本对象为 Runnable 调用其 start
         * \param [in] pool : 写入 mOwner。不检查空指针
         * \param [in] stackSize : 传给 RunnableThread::start，默认 0
         * \param [in] priority : 传给 RunnableThread::start，默认 ThreadPriority::kNormal
         * \param [in] name : 线程名。空字符串时使用 "PoolThread 0"
         * \return mThread->start 的返回值。start 失败时仍保留新建的 RunnableThread 指针
         * \remarks 名称为空时读取函数内的静态序号，该序号初值为 0 且本函数从不递增。
         *          每次调用都把新 RunnableThread 赋给 mThread，不释放原先的指针。
         *          未传入亲和性，start 使用默认 kNoAffinityMask
         */
        virtual TResult create(QueuedJobPoolDefault *pool, uint32_t stackSize = 0, ThreadPriority priority = ThreadPriority::kNormal, const String &name = "");

        /**
         * \brief 把 mTimeToDie 置为 true，触发 mJobEvent，等待 mThread 结束后 delete 它
         * \return mThread->wait 的返回值。wait 之后的 delete 不再改变这个返回值
         * \remarks 不检查 mThread 是否为空。delete 之后不把 mThread 置空。
         *          delete 会执行 RunnableThread 析构，其中再次调用 terminate(true)
         */
        TResult killThread();

        /**
         * \brief 把 job 写入 mQueuedJob 并 trigger mJobEvent
         * \param [in] job : 交给 run 执行的任务。不检查空指针，直接覆盖 mQueuedJob 里原有的指针
         */
        void executeJob(IQueuedJob *job);
        
    protected:
        /**
         * \brief 在 mTimeToDie 变为 true 之前等待事件并执行任务
         * \return 外层循环退出时返回 T3D_OK
         * \remarks 循环条件以 memory_order_relaxed 读取 mTimeToDie。等到事件后取走 mQueuedJob，将其置空并调用 memoryBarrier，再用 relaxed 读一次 mTimeToDie。
         *          任务指针为空且这次读取仍为 false 时断言。
         *          非空任务先 execute，再经 mOwner->returnToPoolAndGetNextJob 取下一个；返回空则结束内层循环。不检查 mOwner 是否为空
         */
        TResult run() override;
        
        Event                   mJobEvent;
        TAtomic<bool>           mTimeToDie { false };
        IQueuedJob* volatile    mQueuedJob = nullptr;
        QueuedJobPoolDefault    *mOwner = nullptr;
        RunnableThread          *mThread = nullptr;
    };
}


#endif  /*__T3D_QUEUED_THREAD_H__*/
