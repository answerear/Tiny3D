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

#ifndef __T3D_POSIX_SYNC_OBJECT_H__
#define __T3D_POSIX_SYNC_OBJECT_H__


#include "T3DNoncopyable.h"
#include "Adapter/T3DSyncObjectinterface.h"
#include "Memory/T3DMemory.h"
#include <pthread.h>


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    /**
     * \brief 默认属性 pthread 互斥量上的临界区。lock 与 unlock 忽略 pthread 的返回值
     * \remarks tryLock 在本类是纯虚函数
     */
    class PosixCriticalSection : public ICriticalSection, public Noncopyable
    {
    public:
        /// 用空属性调用 pthread_mutex_init
        PosixCriticalSection();

        /// 调用 pthread_mutex_destroy
        ~PosixCriticalSection() override;

        /**
         * \brief 调用 pthread_mutex_lock
         * \return 始终返回 T3D_OK
         */
        TResult lock() override;

        /**
         * \brief 纯虚。带超时的加锁留待派生类实现
         * \param [in] timeout : 传给派生类实现的超时参数
         * \return 由派生类实现决定
         */
        virtual TResult tryLock(uint32_t timeout) override = 0;

        /**
         * \brief 调用 pthread_mutex_unlock
         * \return 始终返回 T3D_OK
         */
        TResult unlock() override;

    protected:
        pthread_mutex_t mMutex;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 默认属性 pthread 互斥量。lock 与 unlock 忽略 pthread 的返回值
     * \remarks tryLock 在本类是纯虚函数
     */
    class PosixMutex : public IMutex, public Noncopyable
    {
    public:
        /// 用空属性调用 pthread_mutex_init
        PosixMutex();

        /// 调用 pthread_mutex_destroy
        ~PosixMutex() override;

        /**
         * \brief 调用 pthread_mutex_lock
         * \return 始终返回 T3D_OK
         */
        TResult lock() override;

        /**
         * \brief 纯虚。带超时的加锁留待派生类实现
         * \param [in] timeout : 传给派生类实现的超时参数
         * \return 由派生类实现决定
         */
        virtual TResult tryLock(uint32_t timeout) override = 0;

        /**
         * \brief 调用 pthread_mutex_unlock
         * \return 始终返回 T3D_OK
         */
        TResult unlock() override;

    protected:
        pthread_mutex_t mMutex;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief PTHREAD_MUTEX_RECURSIVE 互斥量。lock 与 unlock 忽略 pthread 的返回值
     * \remarks tryLock 在本类是纯虚函数
     */
    class PosixRecursiveMutex : public IRecursiveMutex, public Noncopyable
    {
    public:
        /// 创建递归互斥量属性并用于 pthread_mutex_init，然后销毁该属性
        PosixRecursiveMutex();

        /// 调用 pthread_mutex_destroy
        ~PosixRecursiveMutex() override;

        /**
         * \brief 调用 pthread_mutex_lock
         * \return 始终返回 T3D_OK
         */
        TResult lock() override;

        /**
         * \brief 纯虚。带超时的加锁留待派生类实现
         * \param [in] timeout : 传给派生类实现的超时参数
         * \return 由派生类实现决定
         */
        virtual TResult tryLock(uint32_t timeout) override = 0;

        /**
         * \brief 调用 pthread_mutex_unlock
         * \return 始终返回 T3D_OK
         */
        TResult unlock() override;

    protected:
        pthread_mutex_t mMutex;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 用互斥量、条件变量和计数实现的信号量
     * \remarks tryLock 在本类是纯虚函数
     */
    class PosixSemaphore : public ISemaphore, public Noncopyable
    {
    public:
        /**
         * \brief 记录初始计数和上限，并初始化互斥量与条件变量
         * \param [in] initCount : 初始计数，默认 0。不与 maxCount 做钳制
         * \param [in] maxCount : 计数上限，默认 1
         */
        PosixSemaphore(uint32_t initCount = 0, uint32_t maxCount = 1);

        /// 先销毁条件变量，再销毁互斥量
        ~PosixSemaphore() override;

        /**
         * \brief 计数为 0 时等待，然后把计数减一
         * \return 始终返回 T3D_OK
         */
        TResult lock() override;

        /**
         * \brief 纯虚。带超时的获取留待派生类实现
         * \param [in] timeout : 传给派生类实现的超时参数
         * \return 由派生类实现决定
         */
        virtual TResult tryLock(uint32_t timeout) override = 0;

        /**
         * \brief 计数未达上限时加一并唤醒一个等待者
         * \return 始终返回 T3D_OK
         * \remarks 计数已经等于 mMaxCount 时不增加、不唤醒
         */
        TResult unlock() override;

    protected:
        pthread_mutex_t mMutex;
        pthread_cond_t  mCond;
        uint32_t        mCount;
        uint32_t        mMaxCount;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 自动复位事件。wait 返回前会把触发标志清掉
     */
    class PosixEvent : public IEvent, public Noncopyable
    {
    public:
        /// 触发标志为 false，并初始化互斥量与条件变量
        PosixEvent();

        /// 先销毁条件变量，再销毁互斥量
        ~PosixEvent() override;

        /**
         * \brief 等到事件被触发，或超时
         * \param [in] timeout : 超时毫秒。(uint32_t)-1 表示用 pthread_cond_wait 一直等到 mTriggered 为 true
         * \return 超时且仍未触发时返回 T3D_ERR_TIMEOUT，否则返回 T3D_OK
         * \remarks 有限超时用 CLOCK_REALTIME 做 pthread_cond_timedwait。只有 ETIMEDOUT 会结束等待；其它错误且仍未触发时继续等。返回前一律把 mTriggered 置为 false
         */
        TResult wait(uint32_t timeout) override;

        /**
         * \brief 置位触发标志并 pthread_cond_signal 唤醒一个等待者
         * \return 始终返回 T3D_OK
         */
        TResult trigger() override;

        /**
         * \brief 清除触发标志
         * \return 始终返回 T3D_OK
         */
        TResult reset() override;

    protected:
        pthread_mutex_t mMutex;
        pthread_cond_t  mCond;
        bool            mTriggered;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief 条件变量等待。wait 不循环重试，一次唤醒或超时即返回
     */
    class PosixWaitCondition : public IWaitCondition, public Noncopyable
    {
    public:
        /// 初始化互斥量与条件变量
        PosixWaitCondition();

        /// 先销毁条件变量，再销毁互斥量
        ~PosixWaitCondition() override;

        /**
         * \brief 在条件变量上等待
         * \param [in] timeout : 超时毫秒。(uint32_t)-1 时调用一次 pthread_cond_wait
         * \return 有限等待收到 ETIMEDOUT 时返回 T3D_ERR_TIMEOUT，否则返回 T3D_OK
         * \remarks 有限超时用 CLOCK_REALTIME 做一次 pthread_cond_timedwait。非超时的错误码仍返回 T3D_OK
         */
        TResult wait(uint32_t timeout) override;

        /**
         * \brief 调用 pthread_cond_signal
         * \return 始终返回 T3D_OK
         * \remarks 发信号前不加锁
         */
        TResult wakeOne() override;

        /**
         * \brief 调用 pthread_cond_broadcast
         * \return 始终返回 T3D_OK
         * \remarks 发信号前不加锁
         */
        TResult wakeAll() override;

    protected:
        pthread_mutex_t mMutex;
        pthread_cond_t  mCond;
    };
}


#endif  /*__T3D_POSIX_SYNC_OBJECT_H__*/
