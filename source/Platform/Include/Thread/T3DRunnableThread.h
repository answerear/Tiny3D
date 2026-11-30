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

#ifndef __T3D_RUNNABLE_THREAD_H__
#define __T3D_RUNNABLE_THREAD_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DNoncopyable.h"
#include "T3DType.h"
#include "Thread/T3DSyncObject.h"
#include "Thread/T3DThreadConstant.h"
#include "T3DSingleton.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class IThread;
    class Runnable;

    /**
     * \brief 持有平台 IThread，在独立线程中执行一个 Runnable
     * \remarks 构造时经平台工厂创建 IThread。start 让平台以挂起状态创建线程，写入优先级和亲和性后再 resume。
     *          线程入口先按线程 ID 登记到 ThreadManager，再进入 run。析构调用 terminate(true)，再从 ThreadManager 移除并释放平台线程。
     */
    class T3D_PLATFORM_API RunnableThread : public Allocator, public Noncopyable
    {
    public:
        /**
         * \brief 调用 T3D_PLATFORM_FACTORY.createPlatformThread，将返回指针存入 mThread
         * \remarks 不检查工厂返回值。工厂返回空时 mThread 保持为空
         */
        RunnableThread();

        /**
         * \brief 调用 terminate(true)，再按本对象的线程 ID 从 ThreadManager 移除，并释放 mThread
         * \remarks 不检查 terminate 的返回值。removeThread 使用 getID()，因此发生在释放 mThread 之前。mThread 为空时 T3D_SAFE_DELETE 不删除
         */
        ~RunnableThread() override;

        /**
         * \brief 以挂起状态创建平台线程，设置优先级与亲和性后 resume，并等待 Runnable::init 结束
         * \param [in] runnable : 交给线程执行的对象。为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \param [in] name : 平台 start 成功后写入 mName。start 失败时不写 mName，也不改 mRunnable
         * \param [in] stackSize : 原样传给平台 start，默认 0。Win32 与 STACK_SIZE_PARAM_IS_A_RESERVATION、CREATE_SUSPENDED 一起传给 CreateThread；Posix 仅在大于 0 时调用 pthread_attr_setstacksize，并在 pthread_create 前把挂起标志设为 true
         * \param [in] priority : 传给平台 setPriority，默认 ThreadPriority::kNormal
         * \param [in] affinityMask : 传给平台 setAffinityMask，默认 kNoAffinityMask
         * \return 调用成功返回 T3D_OK。mThread 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED；
         *         runnable 为空时返回 T3D_ERR_INVALID_PARAM；平台 start 失败时返回其错误码；
         *         mInitSyncEvent.wait 失败时返回该等待的结果
         * \remarks 不检查 setPriority、setAffinityMask 和 resume 的返回值；resume 失败时仍等待 init 事件。
         *          线程入口先 ThreadManager::addThread，再调用 run。init 返回 false 时 run 仍 trigger 同步事件并返回 T3D_ERR_THREAD_INIT，该错误码不是 start 的返回值。
         *          wait 使用 Event::wait 的默认超时 (uint32_t)-1
         */
        TResult start(Runnable *runnable, const String &name, uint32_t stackSize = 0, ThreadPriority priority = ThreadPriority::kNormal, uint64_t affinityMask = kNoAffinityMask);

        /**
         * \brief 挂起平台线程
         * \return mThread 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回 mThread->suspend() 的结果
         */
        TResult suspend();

        /**
         * \brief 恢复平台线程
         * \return mThread 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回 mThread->resume() 的结果
         */
        TResult resume();

        /**
         * \brief 把当前 mRunnable 交给平台 terminate
         * \param [in] wait : 原样传给 mThread->terminate
         * \return mThread 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回平台 terminate 的结果
         * \remarks Win32 与 Posix 在传入的 Runnable 非空时先调用 stop。run 在 exit 之后把 mRunnable 置为 nullptr，此后传给平台的是空指针。
         *          Win32 在 wait 为 true 时无限等待后 CloseHandle，wait 为 false 时不等待仍 CloseHandle。
         *          Posix 会先 resume；wait 为 true 时 pthread_join，否则 pthread_detach
         */
        TResult terminate(bool wait);

        /**
         * \brief 等待平台线程结束
         * \return mThread 为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED，否则返回 mThread->wait() 的结果
         * \remarks Win32 对线程句柄 WaitForSingleObject 无限等待，不关闭句柄。Posix 在已创建时 pthread_join，并把已创建标志清掉
         */
        TResult wait();

        /**
         * \brief 返回平台线程 ID
         * \return mThread 为空时返回 (ulong_t)-1，否则返回 mThread->getID()
         */
        ulong_t getID() const;

        /**
         * \brief 返回平台记录的线程优先级
         * \return mThread 为空时返回 ThreadPriority::kMax，否则返回 mThread->getPriority()
         */
        ThreadPriority getPriority() const;

        /**
         * \brief 设置平台线程优先级
         * \param [in] priority : 传给 mThread->setPriority
         * \remarks mThread 为空时直接返回，不调用平台
         */
        void setPriority(ThreadPriority priority);

        /**
         * \brief 返回平台保存的亲和性掩码
         * \return mThread 为空时返回 0，否则返回 mThread->getAffinityMask()
         */
        uint64_t getAffinityMask() const;

        /**
         * \brief 设置平台线程亲和性掩码
         * \param [in] mask : 传给 mThread->setAffinityMask
         * \remarks mThread 为空时直接返回，不调用平台
         */
        void setAffinityMask(uint64_t mask);

        /// 返回 mName 的副本。start 成功写入前为空字符串
        const String getName() const { return mName; }

        /**
         * \brief 返回当前线程 ID
         * \return 平台 getCurrentThreadID 的结果。本函数不检查 getPlatformImpl 是否为空
         */
        static ulong_t getCurrentThreadID();

        /**
         * \brief 返回平台对象构造时所在线程的 ID
         * \return 平台 getMainThreadID 的结果。Win32、OSX、Android 都在平台对象构造时记下当时的线程 ID。本函数不检查 getPlatformImpl 是否为空
         */
        static ulong_t getMainThreadID();

        /**
         * \brief 让当前线程休眠
         * \param [in] msec : 休眠毫秒数，原样传给平台 sleepCurrentThread
         * \remarks Win32 调用 Sleep；OSX 与 Android 调用 usleep(msec * 1000)。本函数不检查 getPlatformImpl 是否为空
         */
        static void sleep(uint32_t msec);

        /**
         * \brief 返回平台报告的硬件并发数
         * \return Win32 与 Android 返回 std::thread::hardware_concurrency()。
         *         OSX 先读 hw.logicalcpu，调用失败或值小于等于 0 时再读 hw.ncpu，最终小于等于 0 时返回 1
         * \remarks 本函数不检查 getPlatformImpl 是否为空
         */
        static uint32_t getThreadHardwareConcurrency();
        
    protected:
        /**
         * \brief 线程过程：init 成功则执行 Runnable::run 与 exit，否则返回 T3D_ERR_THREAD_INIT
         * \return mRunnable->init 返回 true 时返回 mRunnable->run() 的结果；返回 false 时返回 T3D_ERR_THREAD_INIT
         * \remarks 两条路径都会 trigger mInitSyncEvent。init 为 false 时不调用 exit。
         *          init 为 true 时，exit 之后把 mRunnable 置为 nullptr。本函数不检查 mRunnable 是否为空
         */
        TResult run();
        
        String      mName {};
        Event       mInitSyncEvent {};
        Runnable    *mRunnable {nullptr};
        IThread     *mThread {nullptr};
    };
}

#endif  /*__T3D_RUNNABLE_THREAD_H__*/
