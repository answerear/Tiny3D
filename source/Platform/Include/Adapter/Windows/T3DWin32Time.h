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

#ifndef __T3D_WIN32_TIME_H__
#define __T3D_WIN32_TIME_H__


#include "Adapter/T3DTimeInterface.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 基于 Windows 系统时间的 ITime 适配实现
     */
    class Win32Time : public ITime
    {
    public:
        /// 默认构造
        Win32Time();

        /// 默认析构
        virtual ~Win32Time();

        /**
         * \brief 获取自 Unix 纪元（1970-01-01 00:00:00 UTC）起的当前毫秒数
         * \return 通过 GetSystemTime 与 SystemTimeToFileTime 计算得到的当前 UTC 毫秒时间戳
         */
        virtual int64_t currentMSecsSinceEpoch() override;

        /**
         * \brief 获取自 Unix 纪元（1970-01-01 00:00:00 UTC）起的当前秒数
         * \return 通过 GetSystemTime 与 SystemTimeToFileTime 计算得到的当前 UTC 秒时间戳
         */
        virtual int64_t currentSecsSinceEpoch() override;

    protected:
        /// Windows FILETIME 纪元（1601-01-01）与 Unix 纪元（1970-01-01）之间的 100 纳秒间隔数
        static const uint64_t EPOCH;
    };
}


#endif  /*__T3D_WINDOW_INTERFACE_H__*/