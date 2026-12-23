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

#ifndef __T3D_THREAD_INTERFACE_H__
#define __T3D_THREAD_INTERFACE_H__


#include "T3DMacro.h"
#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "Thread/T3DThreadConstant.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class Runnable;
    class RunnableThread;

    using ThreadRoutine = TFunction<TResult(void*)>;
    
    /**
     * \brief 以挂起状态创建线程，再恢复、等待或结束它
     */
    class IThread : public Allocator
    {
        T3D_DECLARE_INTERFACE(IThread);

    public:
        /**
         * \brief 创建线程并使其处于挂起状态，需 resume 后才执行 routine
         * \param [in] routine : 线程入口。为 nullptr 时失败
         * \param [in] parameter : 传给 routine 的参数。为 nullptr 时失败
         * \param [in] stackSize : 栈大小（字节）。0 表示使用系统默认栈
         * \return 调用成功返回 T3D_OK。routine 或 parameter 为 nullptr 时返回 T3D_ERR_INVALID_PARAM；
         *         线程已创建时返回 T3D_ERR_THREAD_ALREADY_CREATED；系统创建失败时返回 T3D_ERR_THREAD_CREATED
         */
        virtual TResult start(ThreadRoutine routine, void *parameter, uint32_t stackSize) = 0;

        /**
         * \brief 挂起线程
         * \return 调用成功返回 T3D_OK。线程尚未创建时返回 T3D_ERR_THREAD_NOT_CREATED；系统调用失败时返回错误码
         * \remarks 跨平台契约：POSIX 平台（macOS/Linux/Android/iOS）仅保证对尚未启动或显式检查挂起点的线程生效（供 RunnableThread::start 初始化同步使用），不保证异步冻结正在运行的用户代码
         */
        virtual TResult suspend() = 0;

        /**
         * \brief 恢复线程，使 start 时传入的 routine 得以执行
         * \return 调用成功返回 T3D_OK。线程尚未创建时返回 T3D_ERR_THREAD_NOT_CREATED；系统调用失败时返回错误码
         */
        virtual TResult resume() = 0;

        /**
         * \brief 结束线程。runnable 非空时先调用其 stop()，再按 wait 决定是否等待退出
         * \param [in] wait : 为 true 时等待线程结束；为 false 时不等待
         * \param [in] runnable : 非 nullptr 时调用其 stop()。可以为 nullptr
         * \return 调用成功返回 T3D_OK。线程尚未创建时返回 T3D_ERR_THREAD_NOT_CREATED
         */
        virtual TResult terminate(bool wait, Runnable *runnable) = 0;

        /**
         * \brief 一直等待线程结束
         * \return 调用成功返回 T3D_OK。线程尚未创建时返回 T3D_ERR_THREAD_NOT_CREATED
         */
        virtual TResult wait() = 0;

        /**
         * \brief 线程 ID
         * \return 平台线程 ID
         */
        virtual ulong_t getID() const = 0;

        /**
         * \brief 当前记录的线程优先级
         * \return ThreadPriority 取值
         */
        virtual ThreadPriority getPriority() const = 0;

        /**
         * \brief 设置线程优先级
         * \param [in] priority : 目标优先级
         */
        virtual void setPriority(ThreadPriority priority) = 0;

        /**
         * \brief 已保存的 CPU 亲和性掩码
         * \return 掩码。尚未成功设置时为 0
         */
        virtual uint64_t getAffinityMask() const = 0;

        /**
         * \brief 设置 CPU 亲和性掩码
         * \param [in] mask : 位掩码，某一位为 1 表示允许在对应 CPU 上运行
         */
        virtual void setAffinityMask(uint64_t mask) = 0;
    };
}

#endif  /*__T3D_THREAD_INTERFACE_H__*/
