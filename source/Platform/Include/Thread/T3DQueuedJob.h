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

#ifndef __T3D_QUEUED_JOB_H__
#define __T3D_QUEUED_JOB_H__


#include "T3DType.h"
#include "T3DMacro.h"
#include "T3DPlatformPrerequisites.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 投递到 QueuedJobPool 的任务
     * \remarks QueuedThread::run 对取到的非空指针调用 execute。
     *          QueuedJobPoolDefault::destroy 清空队列前对每个任务调用 abandon；addQueuedJob 在加锁前发现 mTimeToDie 时也对传入任务调用 abandon
     */
    class IQueuedJob : public Allocator
    {
        T3D_DECLARE_INTERFACE(IQueuedJob)

    public:
        /**
         * \brief 在工作线程中执行任务
         * \remarks QueuedThread::run 在内层循环里对非空任务调用。本接口没有默认实现
         */
        virtual void execute() = 0;

        /**
         * \brief 任务不再被执行时由线程池调用
         * \remarks QueuedJobPoolDefault::destroy 对当时队列里的每个任务调用。
         *          addQueuedJob 在 mTimeToDie 为 true 时对传入任务调用后返回 T3D_OK。retractQueuedJob 移除队列项时不调用它
         */
        virtual void abandon() = 0;
    };
}


#endif  /*__T3D_QUEUED_JOB_H__*/
