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

#ifndef __T3D_OSX_SYNC_OBJECT_H__
#define __T3D_OSX_SYNC_OBJECT_H__


#include "Adapter/Unix/T3DPosixSyncObject.h"


namespace Tiny3D
{
    /**
     * \brief macOS 临界区，加锁语义在 tryLock
     */
    class OSXCriticalSection : public PosixCriticalSection
    {
    public:
        /// 默认构造
        OSXCriticalSection() = default;

        /// 默认析构
        ~OSXCriticalSection() override = default;

        /**
         * \brief 尝试或阻塞获取本对象的 pthread 互斥量
         * \param [in] timeout : 为 0 时调用 pthread_mutex_trylock；非 0 时调用 pthread_mutex_lock，不使用该数值作为等待时长
         * \return timeout 为 0 且 trylock 返回 0 时返回 T3D_OK，trylock 非 0 时返回 T3D_ERR_TIMEOUT。timeout 非 0 时直接返回 T3D_OK，未检查 pthread_mutex_lock 的返回值
         */
        TResult tryLock(uint32_t timeout) override;
    };

    /**
     * \brief macOS 互斥量，加锁语义在 tryLock
     */
    class OSXMutex : public PosixMutex
    {
    public:
        /// 默认构造
        OSXMutex() = default;

        /// 默认析构
        ~OSXMutex() override = default;

        /**
         * \brief 尝试或阻塞获取本对象的 pthread 互斥量
         * \param [in] timeout : 为 0 时调用 pthread_mutex_trylock；非 0 时调用 pthread_mutex_lock，不使用该数值作为等待时长
         * \return timeout 为 0 且 trylock 返回 0 时返回 T3D_OK，trylock 非 0 时返回 T3D_ERR_TIMEOUT。timeout 非 0 时直接返回 T3D_OK，未检查 pthread_mutex_lock 的返回值
         */
        TResult tryLock(uint32_t timeout) override;
    };

    /**
     * \brief macOS 递归互斥量，加锁语义在 tryLock
     */
    class OSXRecursiveMutex : public PosixRecursiveMutex
    {
    public:
        /// 默认构造
        OSXRecursiveMutex() = default;

        /// 默认析构
        ~OSXRecursiveMutex() override = default;

        /**
         * \brief 尝试或阻塞获取本对象的 pthread 互斥量
         * \param [in] timeout : 为 0 时调用 pthread_mutex_trylock；非 0 时调用 pthread_mutex_lock，不使用该数值作为等待时长
         * \return timeout 为 0 且 trylock 返回 0 时返回 T3D_OK，trylock 非 0 时返回 T3D_ERR_TIMEOUT。timeout 非 0 时直接返回 T3D_OK，未检查 pthread_mutex_lock 的返回值
         */
        TResult tryLock(uint32_t timeout) override;
    };

    /**
     * \brief macOS 计数信号量；tryLock 只在无限等待时阻塞
     */
    class OSXSemaphore : public PosixSemaphore
    {
    public:
        /**
         * \brief 把计数参数传给 PosixSemaphore
         * \param [in] initCount : 初始计数，默认 0，写入基类 mCount
         * \param [in] maxCount : 计数上限，默认 1，写入基类 mMaxCount
         * \remarks 基类构造会初始化 pthread 互斥量与条件变量
         */
        OSXSemaphore(uint32_t initCount = 0, uint32_t maxCount = 1);

        /// 默认析构
        ~OSXSemaphore() override = default;

        /**
         * \brief 在有可用计数时减一，或在指定无限等待时阻塞到有计数
         * \param [in] timeout : 等于 (uint32_t)-1 时调用 lock() 等待；其他值不睡眠，只检查当前计数
         * \return 成功减计数返回 T3D_OK。非无限等待且计数为 0 时返回 T3D_ERR_TIMEOUT。lock() 路径在等到计数后减一，返回 T3D_OK
         */
        TResult tryLock(uint32_t timeout) override;
    };
}


#endif  /*__T3D_OSX_SYNC_OBJECT_H__*/
