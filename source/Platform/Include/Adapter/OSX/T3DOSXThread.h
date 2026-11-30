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

#ifndef __T3D_OSX_THREAD_H__
#define __T3D_OSX_THREAD_H__


#include "Adapter/Unix/T3DPosixThread.h"


namespace Tiny3D
{
    /**
     * \brief macOS 线程；在 POSIX 线程之上设置 Mach 亲和标签
     */
    class OSXThread : public PosixThread
    {
    public:
        /// 默认构造
        OSXThread() = default;

        /// 默认析构
        ~OSXThread() override = default;

        /**
         * \brief 保存亲和性掩码；线程已创建时按最低置位设置 Mach 亲和标签
         * \param [in] mask : 位掩码。为 0 时亲和标签为 0；非 0 时标签是最低置位的序号加 1
         * \remarks mCreated 为 false 时只写入 mAffinityMask 并返回。已创建时对 pthread 对应的 mach 线程调用 thread_policy_set，返回值未检查
         */
        void setAffinityMask(uint64_t mask) override;
    };
}


#endif  /*__T3D_OSX_THREAD_H__*/
