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

#ifndef __T3D_WIN32_STD_THREAD_H__
#define __T3D_WIN32_STD_THREAD_H__


#include "T3DNoncopyable.h"
#include "Adapter/Common/T3DSTDThread.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 基于 STDThread 的 Windows 平台线程实现
     * \remarks 当前类中优先级与亲缘性相关覆盖方法均未接入 Win32 线程句柄，仅为空实现或返回占位值
     */
    class Win32STDThread : public STDThread, public Noncopyable
    {
    public:
        /// 默认构造
        Win32STDThread() = default;

        /// 默认析构
        ~Win32STDThread() override = default;

        /**
         * \brief 获取线程优先级（当前未实现）
         * \return 返回一个局部未初始化的 ThreadPriority 变量
         */
        ThreadPriority getPriority() const override;

        /**
         * \brief 设置线程优先级（当前为空实现，无任何操作）
         * \param [in] priority : 线程优先级，当前实现中未使用
         */
        void setPriority(ThreadPriority priority) override;

        /**
         * \brief 获取线程 CPU 亲缘性掩码（当前未实现）
         * \return 固定返回 0
         */
        uint64_t getAffinityMask() const override;

        /**
         * \brief 设置线程 CPU 亲缘性掩码（当前为空实现，无任何操作）
         * \param [in] mask : 亲缘性掩码，当前实现中未使用
         */
        void setAffinityMask(uint64_t mask) override;
    };
}

#endif  /*__T3D_WIN32_STD_THREAD_H__*/
