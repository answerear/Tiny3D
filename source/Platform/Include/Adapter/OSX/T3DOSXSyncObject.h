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
         * \brief 尝试或按超时时间获取本对象的 pthread 互斥量
         * \param [in] timeout : 超时毫秒。为 0 时非阻塞尝试；为 (uint32_t)-1 时无限阻塞等待；其他值按单调时钟等待至超时
         * \return 获取成功返回 T3D_OK；超时返回 T3D_ERR_TIMEOUT；系统错误返回 T3D_ERR_FAIL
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
         * \brief 尝试或按超时时间获取本对象的 pthread 互斥量
         * \param [in] timeout : 超时毫秒。为 0 时非阻塞尝试；为 (uint32_t)-1 时无限阻塞等待；其他值按单调时钟等待至超时
         * \return 获取成功返回 T3D_OK；超时返回 T3D_ERR_TIMEOUT；系统错误返回 T3D_ERR_FAIL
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
         * \brief 尝试或按超时时间获取本对象的 pthread 互斥量
         * \param [in] timeout : 超时毫秒。为 0 时非阻塞尝试；为 (uint32_t)-1 时无限阻塞等待；其他值按单调时钟等待至超时
         * \return 获取成功返回 T3D_OK；超时返回 T3D_ERR_TIMEOUT；系统错误返回 T3D_ERR_FAIL
         */
        TResult tryLock(uint32_t timeout) override;
    };

    /**
     * \brief macOS 计数信号量；支持非阻塞、有限超时与无限等待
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
         * \brief 在有可用计数时减一，或按超时时间等待至计数可用
         * \param [in] timeout : 超时毫秒。为 0 时非阻塞检查；为 (uint32_t)-1 时无限阻塞等待；其他值通过 pthread_cond_timedwait 等待至超时
         * \return 成功减计数返回 T3D_OK；超时返回 T3D_ERR_TIMEOUT；系统错误返回 T3D_ERR_FAIL
         */
        TResult tryLock(uint32_t timeout) override;
    };
}


#endif  /*__T3D_OSX_SYNC_OBJECT_H__*/
