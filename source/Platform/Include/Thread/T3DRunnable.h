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

#ifndef __T3D_RUNNABLE_H__
#define __T3D_RUNNABLE_H__


#include "T3DType.h"
#include "T3DMacro.h"
#include "T3DPlatformPrerequisites.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 交给 RunnableThread 在线程里执行的对象
     * \remarks RunnableThread::run 先调用 init。返回 true 时再调用 run 与 exit；返回 false 时两者都不调用，线程过程返回 T3D_ERR_THREAD_INIT。
     *          stop 由平台 terminate 在传入的 Runnable 非空时调用。基类 init 固定返回 true，stop 与 exit 的函数体为空
     */
    class T3D_PLATFORM_API Runnable : public Allocator
    {
        friend class RunnableThread;

    public:
        /**
         * \brief 线程过程开始时的回调。基类直接返回 true
         * \return 返回 true 时 RunnableThread::run 继续调用 run 与 exit；返回 false 时不调用二者，线程过程返回 T3D_ERR_THREAD_INIT
         * \remarks 两条路径都会 trigger RunnableThread 的 init 同步事件。该返回值不是 RunnableThread::start 的返回值
         */
        virtual bool init();

        /**
         * \brief 线程主体。仅当 init 返回 true 时由 RunnableThread::run 调用
         * \return 作为 RunnableThread::run 的返回值。start 等待的是 init 结束事件，不会把这个返回值传回 start 的调用方
         */
        virtual TResult run() = 0;

        /**
         * \brief 结束线程前的回调。基类函数体为空
         * \remarks Win32Thread::terminate 与 PosixThread::terminate 在 runnable 非空时先调用它。
         *          Win32 随后在 wait 为 true 时无限等待，无论 wait 取值都 CloseHandle。
         *          Posix 随后先 resume；wait 为 true 时 pthread_join，否则 pthread_detach
         */
        virtual void stop();

        /**
         * \brief run 返回之后的回调。基类函数体为空
         * \remarks 仅 init 返回 true 时由 RunnableThread::run 调用，且发生在把 mRunnable 置空之前
         */
        virtual void exit();
    };
}

#endif  /*__T3D_RUNNABLE_H__*/
