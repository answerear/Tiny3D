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

#ifndef __T3D_QUEUED_JOB_POOL_H__
#define __T3D_QUEUED_JOB_POOL_H__


#include "T3DType.h"
#include "T3DMacro.h"
#include "T3DNoncopyable.h"
#include "T3DPlatformPrerequisites.h"
#include "Thread/T3DThreadConstant.h"
#include "Thread/T3DSyncObject.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class IQueuedJob;
    class QueuedThread;

    /**
     * \brief 用若干工作线程执行 IQueuedJob 的线程池接口
     * \remarks 本目录中的实现是 QueuedJobPoolDefault。下列纯虚函数的失败码与队列行为以该实现为准
     */
    class T3D_PLATFORM_API QueuedJobPool : public Allocator
    {
        T3D_DECLARE_INTERFACE(QueuedJobPool)
        
    public:
        /**
         * \brief 创建指定数量的工作线程
         * \param [in] numOfQueuedThreads : 线程数量。QueuedJobPoolDefault 在其为 0 时返回 T3D_ERR_INVALID_PARAM
         * \param [in] stackSize : 传给每个工作线程的栈大小（字节），默认 32 * 1024。QueuedJobPoolDefault 在 msOverrideStackSize 更大时改用该静态值
         * \param [in] priority : 传给每个工作线程的优先级，默认 ThreadPriority::kNormal
         * \param [in] name : 线程名前缀，默认 "UnknownThreadPool"。QueuedJobPoolDefault 的实际线程名为该前缀、一个空格和下标
         * \return 调用成功返回 T3D_OK
         * \remarks QueuedJobPoolDefault 在 mQueuedThreads 非空时返回 T3D_ERR_THREAD_ALREADY_CREATED。
         *          某个 QueuedThread::create 失败时返回该错误码，delete 该线程，并在仍持有队列临界区时调用 destroy
         */
        virtual TResult create(uint32_t numOfQueuedThreads, uint32_t stackSize = (32 * 1024), ThreadPriority priority = ThreadPriority::kNormal, const String &name = "UnknownThreadPool") = 0;

        /**
         * \brief 停止并销毁池中的工作线程
         * \return 调用成功返回 T3D_OK
         * \remarks QueuedJobPoolDefault::destroy 忽略 killThread 的返回值，固定返回 T3D_OK，并在临界区内把 mTimeToDie 设为 true
         */
        virtual TResult destroy() = 0;

        /**
         * \brief 提交一个任务。有空闲线程则立即交给它，否则放进等待队列
         * \param [in] job : 要执行的任务
         * \return 调用成功返回 T3D_OK
         * \remarks QueuedJobPoolDefault 在 job 为空时返回 T3D_ERR_INVALID_PARAM。
         *          加锁前若 mTimeToDie 为 true，调用 job->abandon 并返回 T3D_OK，不入队
         */
        virtual TResult addQueuedJob(IQueuedJob *job) = 0;

        /**
         * \brief 从等待队列移除一个尚未开始的任务
         * \param [in] job : 要移除的任务
         * \return 调用成功返回 T3D_OK
         * \remarks QueuedJobPoolDefault 在 job 为空时返回 T3D_ERR_INVALID_PARAM；
         *          加锁前若 mTimeToDie 为 true，返回 T3D_OK 且不改队列；队列中找不到时返回 T3D_ERR_NOT_FOUND。不调用 abandon
         */
        virtual TResult retractQueuedJob(IQueuedJob *job) = 0;

        /**
         * \brief 返回池中的线程数量，含正在执行任务的线程
         * \return 派生类给出的线程数。QueuedJobPoolDefault 返回 mAllThreads.size()，不加锁
         */
        virtual size_t getNumOfThreads() const = 0;

    protected:
        /// 定义处初值为 0。QueuedJobPoolDefault::create 在它大于传入的 stackSize 时，用它替换栈大小
        static uint32_t msOverrideStackSize;
    };

    /**
     * \brief QueuedJobPool 的实现：有空闲线程则立刻执行，否则把任务放进 mQueuedJobs 队尾
     */
    class T3D_PLATFORM_API QueuedJobPoolDefault : public QueuedJobPool, public Noncopyable
    {
        friend class QueuedThread;
        
    public:
        /// 默认构造。mTimeToDie 由成员初值置为 false，三个容器默认空
        QueuedJobPoolDefault() = default;

        /**
         * \brief 析构时调用 destroy
         */
        ~QueuedJobPoolDefault() override;

        /**
         * \brief 创建 numOfQueuedThreads 个 QueuedThread，成功者同时进入空闲表和全量表
         * \param [in] numOfQueuedThreads : 要创建的线程数。为 0 时返回 T3D_ERR_INVALID_PARAM
         * \param [in] stackSize : 传给 QueuedThread::create。加锁后若 msOverrideStackSize 更大则改用该值
         * \param [in] priority : 传给 QueuedThread::create
         * \param [in] name : 线程名前缀。第 i 个线程的名字为 name、一个空格、i
         * \return 调用成功返回 T3D_OK。线程数为 0 时返回 T3D_ERR_INVALID_PARAM；
         *         mQueuedThreads 非空时返回 T3D_ERR_THREAD_ALREADY_CREATED；
         *         某个 QueuedThread::create 失败时返回该错误码
         * \remarks 线程数与空闲表是否为空的检查发生在加锁之前。
         *          任一线程创建失败会 delete 该对象，并在仍持有 mSyncQueue 时调用 destroy；destroy 会再次 lock 同一临界区。
         *          destroy 把 mTimeToDie 设为 true，本函数不会把它改回 false
         */
        TResult create(uint32_t numOfQueuedThreads, uint32_t stackSize, ThreadPriority priority, const String &name) override;

        /**
         * \brief 放弃队列中的任务，等全部线程回到空闲表后 killThread 并 delete
         * \return 固定返回 T3D_OK。不检查 killThread 的返回值
         * \remarks 在临界区内把 mTimeToDie 设为 true 并调用 memoryBarrier，再对 mQueuedJobs 每个任务调用 abandon 并清空队列。不检查任务指针是否为空。
         *          随后循环直到 mAllThreads 与 mQueuedThreads 数量相等：每次持有 mSyncQueue 做比较，数量不等时仍持有临界区并调用 RunnableThread::sleep(0)，离开内层作用域后才释放临界区。
         *          最后在临界区内对全量表每个线程 killThread 并 delete，再清空两个表
         */
        TResult destroy() final;

        /**
         * \brief 有空闲线程则从空闲表尾部取出并 executeJob，否则把任务放进队尾
         * \param [in] job : 要执行的任务。为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK。job 为空时返回 T3D_ERR_INVALID_PARAM
         * \remarks mTimeToDie 在加锁前读取。为 true 时调用 job->abandon 并返回 T3D_OK。
         *          取线程和入队在 mSyncQueue 内完成；有空闲线程时从尾部弹出，executeJob 在释放临界区之后调用
         */
        TResult addQueuedJob(IQueuedJob *job) override;

        /**
         * \brief 若 job 仍在 mQueuedJobs 中则移除，不调用 abandon
         * \param [in] job : 要撤销的任务。为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \return 调用成功返回 T3D_OK。job 为空时返回 T3D_ERR_INVALID_PARAM；
         *         加锁前 mTimeToDie 为 true 时返回 T3D_OK 且不改队列；找不到时返回 T3D_ERR_NOT_FOUND
         */
        TResult retractQueuedJob(IQueuedJob *job) override;

        /// 返回 mQueuedJobs.size()。不锁 mSyncQueue
        size_t getNumOfQueuedJobs() const { return mQueuedJobs.size(); }

        /// 返回 mAllThreads.size()。不锁 mSyncQueue
        size_t getNumOfThreads() const override { return mAllThreads.size(); }

    protected:
        /**
         * \brief 没有可取任务时把 thread 放回空闲表，否则返回队首任务
         * \param [in] thread : 刚执行完任务、准备领下一份的线程。本函数返回 nullptr 时被 push_back 到 mQueuedThreads
         * \return mTimeToDie 为 false 且 mQueuedJobs 非空时返回队首并把它移出队列；否则返回 nullptr
         * \remarks 全程持有 mSyncQueue。mTimeToDie 为 true 时断言队列为空，不从队列取任务，随后因返回值为空而把 thread 放回空闲表
         */
        IQueuedJob *returnToPoolAndGetNextJob(QueuedThread *thread);
        
    protected:
        using QueuedJobs = TList<IQueuedJob*>;
        using Threads = TList<QueuedThread*>;

        /// 尚未执行的任务。addQueuedJob 从尾部放入，returnToPoolAndGetNextJob 从头部取出
        QueuedJobs      mQueuedJobs;
        /// 空闲线程。addQueuedJob 从尾部取走，returnToPoolAndGetNextJob 在无任务时从尾部放回
        Threads         mQueuedThreads;
        /// create 成功放入池中的全部线程，含正在执行任务的
        Threads         mAllThreads;
        /// 保护上面三个容器。destroy 也在该临界区内写 mTimeToDie
        CriticalSection mSyncQueue;
        /// destroy 在临界区内置 true。addQueuedJob 与 retractQueuedJob 在加锁前读取它
        bool            mTimeToDie = false;
    };
}


#endif  /*__T3D_QUEUED_JOB_POOL_H__*/
