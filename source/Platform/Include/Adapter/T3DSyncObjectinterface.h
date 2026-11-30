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

#ifndef __T3D_SYNC_OBJECT_INTERFACE_H__
#define __T3D_SYNC_OBJECT_INTERFACE_H__


#include "T3DMacro.h"
#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 临界区。lock 阻塞直到进入，unlock 离开
     */
    class ICriticalSection : public Allocator
    {
        T3D_DECLARE_INTERFACE(ICriticalSection);

    public:
        /**
         * \brief 阻塞直到进入临界区
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult lock() = 0;
     
        /**
         * \brief 在 timeout 内尝试进入临界区
         * \param [in] timeout : 超时时间，单位毫秒
         * \return 进入成功返回 T3D_OK；未能进入时返回错误码
         */
        virtual TResult tryLock(uint32_t timeout) = 0;

        /**
         * \brief 离开临界区
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult unlock() = 0;
    };

    /**
     * \brief 互斥量。lock 阻塞直到获得，unlock 释放
     */
    class IMutex : public Allocator
    {
        T3D_DECLARE_INTERFACE(IMutex);

    public:
        /**
         * \brief 阻塞直到获得互斥量
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult lock() = 0;
     
        /**
         * \brief 在 timeout 内尝试获得互斥量
         * \param [in] timeout : 超时时间，单位毫秒
         * \return 获得成功返回 T3D_OK；未能获得时返回错误码
         */
        virtual TResult tryLock(uint32_t timeout) = 0;

        /**
         * \brief 释放互斥量
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult unlock() = 0;
    };

    /**
     * \brief 同一线程可重复获得的互斥量
     */
    class IRecursiveMutex : public Allocator
    {
        T3D_DECLARE_INTERFACE(IRecursiveMutex);

    public:
        /**
         * \brief 阻塞直到获得递归互斥量。同一线程再次调用会增加持有计数
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult lock() = 0;
        
        /**
         * \brief 在 timeout 内尝试获得递归互斥量
         * \param [in] timeout : 超时时间，单位毫秒
         * \return 获得成功返回 T3D_OK；未能获得时返回错误码
         */
        virtual TResult tryLock(uint32_t timeout) = 0;

        /**
         * \brief 减少持有计数，降到 0 时释放递归互斥量
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult unlock() = 0;
    };

    /**
     * \brief 信号量。lock 消耗一个计数，unlock 归还一个计数
     */
    class ISemaphore : public Allocator
    {
        T3D_DECLARE_INTERFACE(ISemaphore);

    public:
        /**
         * \brief 阻塞直到信号量计数大于 0，然后将其减 1
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult lock() = 0;
     
        /**
         * \brief 在 timeout 内尝试将信号量计数减 1
         * \param [in] timeout : 超时时间，单位毫秒
         * \return 成功返回 T3D_OK；未能获得时返回错误码
         */
        virtual TResult tryLock(uint32_t timeout) = 0;

        /**
         * \brief 将信号量计数加 1，并唤醒一个等待者
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult unlock() = 0;
    };

    /**
     * \brief 自动复位事件。wait 等到 trigger，返回后事件回到未触发
     */
    class IEvent : public Allocator
    {
        T3D_DECLARE_INTERFACE(IEvent);

    public:
        /**
         * \brief 等待 trigger 将事件置为已触发
         * \param [in] timeout : 超时时间，单位毫秒。(uint32_t)-1 表示一直等待
         * \return 等到触发返回 T3D_OK；超时返回 T3D_ERR_TIMEOUT
         */
        virtual TResult wait(uint32_t timeout) = 0;

        /**
         * \brief 将事件置为已触发并唤醒等待者
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult trigger() = 0;

        /**
         * \brief 将事件置回未触发
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult reset() = 0;
    };

    /**
     * \brief 条件变量。wait 在对象内部的互斥量上等待，wakeOne / wakeAll 唤醒等待者
     */
    class IWaitCondition : public Allocator
    {
        T3D_DECLARE_INTERFACE(IWaitCondition);

    public:
        /**
         * \brief 在对象内部的互斥量上等待唤醒
         * \param [in] timeout : 超时时间，单位毫秒。(uint32_t)-1 表示一直等待
         * \return 被唤醒返回 T3D_OK；超时返回 T3D_ERR_TIMEOUT
         */
        virtual TResult wait(uint32_t timeout) = 0;

        /**
         * \brief 唤醒一个等待者
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult wakeOne() = 0;

        /**
         * \brief 唤醒全部等待者
         * \return 调用成功返回 T3D_OK
         */
        virtual TResult wakeAll() = 0;
    };
}

#endif  /*__T3D_SYNC_OBJECT_INTERFACE_H__*/
