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

#ifndef __T3D_POSIX_THREAD_H__
#define __T3D_POSIX_THREAD_H__


#include "T3DNoncopyable.h"
#include "Adapter/T3DThreadInterface.h"
#include "Memory/T3DMemory.h"
#include <pthread.h>


namespace Tiny3D
{
    /**
     * \brief 用 pthread 实现的线程。创建后先停在入口，直到 resume
     * \remarks setAffinityMask 为纯虚。suspend 只改挂起标志，线程只在入口检查一次
     */
    class PosixThread : public IThread, public Noncopyable
    {
    public:
        /**
         * \brief 初始化线程状态，并创建挂起用的互斥量与条件变量
         * \remarks mCreated 为 false，mThread 为 0，mAffinityMask 为 0，mPriority 为 ThreadPriority::kNormal，mSuspended 为 false
         */
        PosixThread();

        /**
         * \brief 销毁挂起用的条件变量和互斥量
         * \remarks 不 join、不取消仍在运行的线程
         */
        virtual ~PosixThread() override;

        /**
         * \brief 创建处于挂起状态的 pthread，入口为 threadEntry
         * \param [in] routine : 线程例程。为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \param [in] parameter : 传给例程的参数。为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \param [in] stackSize : 大于 0 时设为 pthread 栈大小；0 表示不调用 pthread_attr_setstacksize
         * \return 调用成功返回 T3D_OK。已经创建返回 T3D_ERR_THREAD_ALREADY_CREATED；参数为空返回 T3D_ERR_INVALID_PARAM；pthread_create 失败返回 T3D_ERR_THREAD_CREATED
         * \remarks 创建前把 mSuspended 置为 true，线程在入口 checkSuspend 处等待，直到 resume
         */
        TResult start(ThreadRoutine routine, void *parameter, uint32_t stackSize) override;

        /**
         * \brief 把挂起标志置为 true
         * \return 线程已创建时返回 T3D_OK，否则返回 T3D_ERR_THREAD_NOT_CREATED
         * \remarks 线程只在入口 checkSuspend 中等待该标志。已经离开入口的线程不会因此停住
         */
        TResult suspend() override;

        /**
         * \brief 清除挂起标志并唤醒停在 checkSuspend 的线程
         * \return 线程已创建时返回 T3D_OK，否则返回 T3D_ERR_THREAD_NOT_CREATED
         */
        TResult resume() override;

        /**
         * \brief 请求线程结束，然后 join 或 detach
         * \param [in] wait : 为 true 时 pthread_join，为 false 时 pthread_detach
         * \param [in] runnable : 非 nullptr 时先调用其 stop()；为 nullptr 时不调用
         * \return 线程已创建时返回 T3D_OK，否则返回 T3D_ERR_THREAD_NOT_CREATED
         * \remarks 会先 resume()，避免线程停在入口。不调用 pthread_cancel。结束后 mCreated 为 false
         */
        TResult terminate(bool wait, Runnable *runnable) override;

        /**
         * \brief 等待线程结束并 join
         * \return 线程已创建时返回 T3D_OK，否则返回 T3D_ERR_THREAD_NOT_CREATED
         * \remarks 不检查 pthread_join 的返回值。线程仍停在入口挂起点时 join 会一直阻塞。结束后 mCreated 为 false
         */
        TResult wait() override;

        /// 返回 (ulong_t)mThread。构造后、start 成功前为 0
        ulong_t getID() const override;

        /// 返回 mPriority。构造时为 ThreadPriority::kNormal，setPriority 会更新它
        ThreadPriority getPriority() const override;

        /**
         * \brief 按当前调度策略的优先级区间改写线程优先级
         * \param [in] priority : 目标优先级。线程尚未创建时直接返回
         * \remarks 已创建时读取当前策略的最小、最大优先级。kIdle 取最小，kTimeCritical 取最大，kLowest 为最小加区间的 1/6，kLow 为 1/3，kNormal 为 1/2，kHigh 为 2/3，kHighest 为 5/6。kInherit 保持 pthread_getschedparam 读到的优先级。随后调用 pthread_setschedparam，并把 mPriority 设为 priority。不检查 setschedparam 的返回值
         */
        void setPriority(ThreadPriority priority) override;

        /// 返回 mAffinityMask。本类实现只在构造时把它置 0
        uint64_t getAffinityMask() const override;

        /**
         * \brief 纯虚。设置 CPU 亲和性留待派生类实现
         * \param [in] mask : 传给派生类实现的亲和性掩码
         */
        virtual void setAffinityMask(uint64_t mask) override = 0;

    protected:
        /**
         * \brief pthread 入口：先 checkSuspend，再调用 mThreadRoutine
         * \param [in] param : 指向 PosixThread 的指针
         * \return 把例程的 TResult 按 intptr_t 转成 void*
         */
        static void *threadEntry(void *param);

        /// mSuspended 为 true 时在条件变量上等待，直到变为 false
        void checkSuspend();

        pthread_t       mThread;
        bool            mCreated;
        uint64_t        mAffinityMask;
        ThreadPriority  mPriority;
        ThreadRoutine   mThreadRoutine;
        void           *mParameter;

        // suspend/resume simulation
        pthread_mutex_t mSuspendMutex;
        pthread_cond_t  mSuspendCond;
        bool            mSuspended;
    };
}


#endif  /*__T3D_POSIX_THREAD_H__*/
