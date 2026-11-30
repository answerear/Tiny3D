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

#ifndef __T3D_ANDROID_THREAD_H__
#define __T3D_ANDROID_THREAD_H__


#include "Adapter/Unix/T3DPosixThread.h"


namespace Tiny3D
{
    /**
     * \brief Android 线程，在已创建时设置调用线程的 CPU 亲和性
     */
    class AndroidThread : public PosixThread
    {
    public:
        /**
         * \brief 默认构造，转交 PosixThread 的默认构造
         */
        AndroidThread() = default;

        /**
         * \brief 默认析构，转交 PosixThread 的析构
         */
        ~AndroidThread() override = default;

        /**
         * \brief 按位掩码设置 CPU 亲和性
         * \param [in] mask : bit 0–63 置位表示对应 CPU；sched_setaffinity 成功后写入 mAffinityMask
         * \note mCreated 为 false 时直接返回。掩码填入 cpu_set_t 后对 pid 0（调用线程）调用 sched_setaffinity；失败则不改 mAffinityMask。
         */
        void setAffinityMask(uint64_t mask) override;
    };
}


#endif  /*__T3D_ANDROID_THREAD_H__*/
