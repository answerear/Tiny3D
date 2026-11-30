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

#ifndef __T3D_NONCOPYABLE_H__
#define __T3D_NONCOPYABLE_H__


#include "T3DMacro.h"
#include "T3DPlatformPrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief 禁止拷贝和移动的基类。构造与析构使用默认实现，析构为虚函数
     */
    class T3D_PLATFORM_API Noncopyable
    {
    protected:
        /// 默认构造，访问级别为 protected
        Noncopyable() = default;
        /// 虚析构，默认实现
        virtual ~Noncopyable() = default;

    public:
        /// 禁止拷贝构造
        Noncopyable(const Noncopyable&) = delete;
        /// 禁止拷贝赋值
        Noncopyable& operator =(const Noncopyable&) = delete;

        /// 禁止移动构造
        Noncopyable(Noncopyable &&) = delete;
        /// 禁止移动赋值
        Noncopyable& operator =(Noncopyable &&) = delete;
    };
}

#endif  /*__T3D_NONCOPYABLE_H__*/
