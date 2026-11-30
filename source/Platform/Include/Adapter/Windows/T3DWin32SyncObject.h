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

#ifndef __T3D_WIN32_SYNC_OBJECT_H__
#define __T3D_WIN32_SYNC_OBJECT_H__


#include "T3DNoncopyable.h"
#include "Adapter/T3DSyncObjectinterface.h"
#include "Memory/T3DMemory.h"
#include <windows.h>


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    /**
     * \brief 基于 Windows CRITICAL_SECTION 的临界区实现
     */
    class Win32CriticalSection : public ICriticalSection, public Noncopyable
    {
    public:
        /// 构造并初始化内部 CRITICAL_SECTION 对象
        Win32CriticalSection();

        /// 析构并销毁内部 CRITICAL_SECTION 对象
        ~Win32CriticalSection() override;

        /**
         * \brief 阻塞进入临界区（调用 EnterCriticalSection）
         * \return 固定返回 T3D_OK
         */
        TResult lock() override;

        /**
         * \brief 尝试进入临界区，支持有限时间轮询等待
         * \param [in] timeout : 超时时间，单位：毫秒。传入 (uint32_t)-1 时仅尝试加锁一次不等待；其他值则每隔 1ms 轮询直至成功或到达超时
         * \return 成功进入临界区返回 T3D_OK，未获取到返回 T3D_ERR_TIMEOUT
         */
        TResult tryLock(uint32_t timeout) override;

        /**
         * \brief 离开临界区（调用 LeaveCriticalSection）
         * \return 固定返回 T3D_OK
         */
        TResult unlock() override;
        
    protected:
        /**
         * \brief 非阻塞尝试进入临界区（调用 TryEnterCriticalSection）
         * \return 成功进入返回 true，已被其他线程持有返回 false
         */
        bool try_lock();

        /// Windows 原生临界区对象
        CRITICAL_SECTION    mCS;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 基于 Windows Mutex 对象的跨线程互斥量实现
     */
    class Win32Mutex : public IMutex, public Noncopyable
    {
    public:
        /// 构造并创建未命名、初始无属主的 Win32 Mutex 对象
        Win32Mutex();

        /// 析构并关闭 mMutex 句柄（非空时）
        ~Win32Mutex() override;

        /**
         * \brief 无限阻塞等待并获取互斥量（内部调用 tryLock(-1)）
         * \return 获取成功返回 T3D_OK；原生句柄为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；等待失败返回 T3D_ERR_TIMEOUT
         */
        TResult lock() override;

        /**
         * \brief 在指定超时内等待并获取互斥量（调用 WaitForSingleObject）
         * \param [in] timeout : 超时时间，单位：毫秒（(uint32_t)-1 即 INFINITE 表示无限等待）
         * \return mMutex 为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；返回 WAIT_OBJECT_0 时返回 T3D_OK；否则返回 T3D_ERR_TIMEOUT
         */
        TResult tryLock(uint32_t timeout) override;

        /**
         * \brief 释放互斥量所有权（调用 ReleaseMutex）
         * \return mMutex 为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；ReleaseMutex 成功返回 T3D_OK，失败返回 T3D_ERR_TIMEOUT
         */
        TResult unlock() override;

    protected:
        /// 原生 Win32 Mutex 句柄
        HANDLE  mMutex = nullptr;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 基于 Windows Mutex 与线程重入计数的递归互斥量实现
     */
    class Win32RecursiveMutex : public IRecursiveMutex, public Noncopyable
    {
    public:
        /// 构造并创建未命名、初始无属主的 Win32 Mutex 对象
        Win32RecursiveMutex();

        /// 析构并关闭 mMutex 句柄（非空时）
        ~Win32RecursiveMutex() override;

        /**
         * \brief 无限阻塞等待并获取递归互斥量（内部调用 tryLock(-1)）
         * \return 获取成功返回 T3D_OK；原生句柄为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；等待失败返回 T3D_ERR_TIMEOUT
         */
        TResult lock() override;

        /**
         * \brief 在指定超时内等待并获取递归互斥量，同一线程重复加锁时递增重入计数
         * \param [in] timeout : 超时时间，单位：毫秒（(uint32_t)-1 即 INFINITE 表示无限等待）
         * \return mMutex 为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；当前线程已持有或 WaitForSingleObject 返回 WAIT_OBJECT_0 时返回 T3D_OK；否则返回 T3D_ERR_TIMEOUT
         */
        TResult tryLock(uint32_t timeout) override;

        /**
         * \brief 递减重入计数并在计数归零时释放底层互斥量
         * \return mMutex 为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；当前线程非属主返回 T3D_ERR_FAIL；成功递减（及归零释放）返回 T3D_OK
         */
        TResult unlock() override;

    protected:
        /// 原生 Win32 Mutex 句柄
        HANDLE  mMutex = nullptr;
        /// 当前持有锁的 Win32 线程 ID（无属主时为 0）
        DWORD   mOwner = 0;
        /// 当前属主线程的递归加锁计数
        int32_t mCount = 0;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 基于 Windows Semaphore 对象的信号量实现
     */
    class Win32Semaphore : public ISemaphore, public Noncopyable
    {
    public:
        /// 构造并创建初始计数为 1、最大计数为 MAXLONG 的 Win32 信号量对象
        Win32Semaphore();

        /// 析构并关闭 mSemaphore 句柄（非空时）
        ~Win32Semaphore() override;

        /**
         * \brief 无限阻塞等待并消费一个信号量计数（内部调用 tryLock(-1)）
         * \return 获取成功返回 T3D_OK；原生句柄为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；等待失败返回 T3D_ERR_TIMEOUT
         */
        TResult lock() override;

        /**
         * \brief 在指定超时内等待并消费一个信号量计数（调用 WaitForSingleObject）
         * \param [in] timeout : 超时时间，单位：毫秒（(uint32_t)-1 即 INFINITE 表示无限等待）
         * \return mSemaphore 为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；返回 WAIT_OBJECT_0 时返回 T3D_OK；否则返回 T3D_ERR_TIMEOUT
         */
        TResult tryLock(uint32_t timeout) override;

        /**
         * \brief 释放信号量，使信号量计数加 1（调用 ReleaseSemaphore）
         * \return mSemaphore 为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；ReleaseSemaphore 成功返回 T3D_OK，失败返回 T3D_ERR_FAIL
         */
        TResult unlock() override;

    protected:
        /// 原生 Win32 Semaphore 句柄
        HANDLE  mSemaphore = nullptr;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 基于 Windows Event 对象的同步事件实现（自动重置、初始无信号）
     */
    class Win32Event : public IEvent, public Noncopyable
    {
    public:
        /// 构造并创建自动重置、初始无信号的 Win32 Event 对象
        Win32Event();

        /// 析构并关闭 mEvent 句柄（非空时）
        ~Win32Event() override;

        /**
         * \brief 在指定超时内等待事件被触发（调用 WaitForSingleObject）
         * \param [in] timeout : 超时时间，单位：毫秒（(uint32_t)-1 即 INFINITE 表示无限等待）
         * \return mEvent 为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；返回 WAIT_OBJECT_0 时返回 T3D_OK；否则返回 T3D_ERR_TIMEOUT
         */
        TResult wait(uint32_t timeout) override;

        /**
         * \brief 将事件置为有信号状态（调用 SetEvent）
         * \return mEvent 为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；SetEvent 成功返回 T3D_OK，失败返回 T3D_ERR_FAIL
         */
        TResult trigger() override;

        /**
         * \brief 将事件重置为无信号状态（调用 ResetEvent）
         * \return mEvent 为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；ResetEvent 成功返回 T3D_OK，失败返回 T3D_ERR_FAIL
         */
        TResult reset() override;

    protected:
        /// 原生 Win32 Event 句柄
        HANDLE  mEvent = nullptr;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 基于 Windows CONDITION_VARIABLE 与内置 CRITICAL_SECTION 的条件变量实现
     */
    class Win32WaitCondition : public IWaitCondition, public Noncopyable
    {
    public:
        /// 构造并初始化内部 CRITICAL_SECTION 与 CONDITION_VARIABLE
        Win32WaitCondition();

        /// 析构并销毁内部 CRITICAL_SECTION
        ~Win32WaitCondition() override;

        /**
         * \brief 在内部临界区保护下等待条件变量被唤醒（调用 SleepConditionVariableCS）
         * \param [in] timeout : 超时时间，单位：毫秒（(uint32_t)-1 即 INFINITE 表示无限等待）
         * \return SleepConditionVariableCS 成功返回 T3D_OK，超时或失败返回 T3D_ERR_TIMEOUT
         */
        TResult wait(uint32_t timeout) override;

        /**
         * \brief 在内部临界区保护下唤醒一个等待线程（调用 WakeConditionVariable）
         * \return 固定返回 T3D_OK
         */
        TResult wakeOne() override;

        /**
         * \brief 在内部临界区保护下唤醒所有等待线程（调用 WakeAllConditionVariable）
         * \return 固定返回 T3D_OK
         */
        TResult wakeAll() override;

    protected:
        /// Windows 原生条件变量
        CONDITION_VARIABLE  mCV {nullptr };
        /// 与条件变量配套使用的内部临界区
        CRITICAL_SECTION    mCS;
    };
}

#endif  /*__T3D_WIN32_SYNC_OBJECT_H__*/
