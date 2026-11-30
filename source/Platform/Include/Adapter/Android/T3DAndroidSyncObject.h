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

#ifndef __T3D_ANDROID_SYNC_OBJECT_H__
#define __T3D_ANDROID_SYNC_OBJECT_H__


#include "Adapter/Unix/T3DPosixSyncObject.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    /**
     * \brief Android 临界区，在 PosixCriticalSection 的 mutex 上做带超时的加锁
     */
    class AndroidCriticalSection : public PosixCriticalSection
    {
    public:
        /**
         * \brief 默认构造，由 PosixCriticalSection 以默认属性初始化 pthread mutex
         */
        AndroidCriticalSection() = default;

        /**
         * \brief 默认析构，由 PosixCriticalSection 销毁 mutex
         */
        ~AndroidCriticalSection() override = default;

        /**
         * \brief 在限定时间内锁住基类 mutex
         * \param [in] timeout : 超时毫秒。0 为 pthread_mutex_trylock；(uint32_t)-1 为 pthread_mutex_lock；其余用 CLOCK_REALTIME 做 pthread_mutex_timedlock
         * \return 加锁成功返回 T3D_OK。timeout 为 0 且 trylock 非 0 时返回 T3D_ERR_TIMEOUT。timedlock 超时返回 T3D_ERR_TIMEOUT，其他非 0 返回 T3D_ERR_FAIL
         */
        TResult tryLock(uint32_t timeout) override;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief Android 互斥量，在 PosixMutex 的 mutex 上做带超时的加锁
     */
    class AndroidMutex : public PosixMutex
    {
    public:
        /**
         * \brief 默认构造，由 PosixMutex 以默认属性初始化 pthread mutex
         */
        AndroidMutex() = default;

        /**
         * \brief 默认析构，由 PosixMutex 销毁 mutex
         */
        ~AndroidMutex() override = default;

        /**
         * \brief 在限定时间内锁住基类 mutex
         * \param [in] timeout : 超时毫秒。0 为 pthread_mutex_trylock；(uint32_t)-1 为 pthread_mutex_lock；其余用 CLOCK_REALTIME 做 pthread_mutex_timedlock
         * \return 加锁成功返回 T3D_OK。timeout 为 0 且 trylock 非 0 时返回 T3D_ERR_TIMEOUT。timedlock 超时返回 T3D_ERR_TIMEOUT，其他非 0 返回 T3D_ERR_FAIL
         */
        TResult tryLock(uint32_t timeout) override;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief Android 递归互斥量，在 PosixRecursiveMutex 的递归 mutex 上做带超时的加锁
     */
    class AndroidRecursiveMutex : public PosixRecursiveMutex
    {
    public:
        /**
         * \brief 默认构造，由 PosixRecursiveMutex 创建 PTHREAD_MUTEX_RECURSIVE 互斥量
         */
        AndroidRecursiveMutex() = default;

        /**
         * \brief 默认析构，由 PosixRecursiveMutex 销毁 mutex
         */
        ~AndroidRecursiveMutex() override = default;

        /**
         * \brief 在限定时间内锁住基类递归 mutex
         * \param [in] timeout : 超时毫秒。0 为 pthread_mutex_trylock；(uint32_t)-1 为 pthread_mutex_lock；其余用 CLOCK_REALTIME 做 pthread_mutex_timedlock
         * \return 加锁成功返回 T3D_OK。timeout 为 0 且 trylock 非 0 时返回 T3D_ERR_TIMEOUT。timedlock 超时返回 T3D_ERR_TIMEOUT，其他非 0 返回 T3D_ERR_FAIL
         * \note 互斥量类型为 PTHREAD_MUTEX_RECURSIVE，同一线程可以再次加锁。
         */
        TResult tryLock(uint32_t timeout) override;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief Android 计数信号量，在 PosixSemaphore 的计数与条件变量上等待
     */
    class AndroidSemaphore : public PosixSemaphore
    {
    public:
        /**
         * \brief 转发到 PosixSemaphore，记录初始计数与最大计数，并初始化 mutex 与条件变量
         * \param [in] initCount : 初始计数值，默认 0
         * \param [in] maxCount : 最大计数值，默认 1；本类 tryLock 不读取它
         */
        AndroidSemaphore(uint32_t initCount = 0, uint32_t maxCount = 1);

        /**
         * \brief 默认析构，由 PosixSemaphore 销毁条件变量与 mutex
         */
        ~AndroidSemaphore() override = default;

        /**
         * \brief 在限定时间内把计数减一
         * \param [in] timeout : 超时毫秒。(uint32_t)-1 转调 lock()；0 为非阻塞；其余按毫秒换算 CLOCK_REALTIME 后 pthread_cond_timedwait
         * \return (uint32_t)-1 时返回 lock() 的结果（等到计数大于 0 后减一，基类返回 T3D_OK）。timeout 为 0 且计数为 0 时返回 T3D_ERR_TIMEOUT。等待得到 ETIMEDOUT 时返回 T3D_ERR_TIMEOUT。计数大于 0 并减一后返回 T3D_OK
         * \note 条件等待除 ETIMEDOUT 以外的返回在计数仍为 0 时继续等，不单独映射成错误码。
         */
        TResult tryLock(uint32_t timeout) override;
    };
}


#endif  /*__T3D_ANDROID_SYNC_OBJECT_H__*/
