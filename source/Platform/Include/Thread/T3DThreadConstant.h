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

#ifndef __T3D_THREAD_CONSTANT_H__
#define __T3D_THREAD_CONSTANT_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 传给平台 setPriority 的优先级
     * \remarks Win32Thread::toWin32Priority 将 kIdle、kLowest、kLow、kNormal、kHigh、kHighest、kTimeCritical
     *          分别映射为 THREAD_PRIORITY_IDLE、LOWEST、BELOW_NORMAL、NORMAL、ABOVE_NORMAL、HIGHEST、TIME_CRITICAL。
     *          kInherit 与 default（含 kMax）映射为 THREAD_PRIORITY_NORMAL。
     *          PosixThread::setPriority 在线程尚未创建时直接返回，不写 mPriority。已创建时按当前策略的最小到最大优先级分段：
     *          kIdle 取最小，kTimeCritical 取最大，kLowest、kLow、kNormal、kHigh、kHighest 依次为区间的 1/6、1/3、1/2、2/3、5/6。
     *          kInherit 与 default（含 kMax）不修改已读出的 sched_priority，随后仍调用 pthread_setschedparam，并把 mPriority 写成传入值。
     *          RunnableThread::getPriority 在平台线程指针为空时返回 kMax。
     */
    enum class ThreadPriority : uint32_t
    {
        kIdle = 0,
        kLowest,
        kLow,
        kNormal,
        kHigh,
        kHighest,
        kTimeCritical,
        kInherit,
        kMax
    };

    /**
     * \brief 传给平台 setAffinityMask 的掩码常量
     * \remarks kNoAffinityMask 的 64 位全为 1，是 RunnableThread::start 的 affinityMask 默认值，原样交给平台。
     *          Win32 调用 SetThreadAffinityMask，返回非 0 时才把掩码记入 mAffinityMask。
     *          Android 在线程未创建时直接返回；已创建时按置位调用 sched_setaffinity(0, ...)，返回 0 才写入 mAffinityMask。
     *          OSX 先写入 mAffinityMask；线程未创建时随后返回。已创建时取最低置位的下标加 1 作为 affinity_tag，全 1 掩码得到 tag 1。
     */
    enum ThreadAffinityMask : uint64_t
    {
        /// 64 位全 1。RunnableThread::start 未传入 affinityMask 时使用该值
        kNoAffinityMask = 0xFFFFFFFFFFFFFFFF,
    };
}

#endif  /*__T3D_THREAD_CONSTANT_H__*/
