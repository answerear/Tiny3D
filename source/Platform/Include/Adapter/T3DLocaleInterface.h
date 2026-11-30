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

#ifndef __T3D_LOCALE_INTERFACE_H__
#define __T3D_LOCALE_INTERFACE_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "T3DMacro.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 本地编码、UTF-8 与宽字符串之间的转换
     */
    class ILocale : public Allocator
    {
        T3D_DECLARE_INTERFACE(ILocale);

    public:
        /**
         * \brief 把本地 ANSI 文本转成 UTF-8
         * \param [in] src : 源文本。Windows 按系统 ACP 解码；POSIX 实现原样返回
         * \return 转换后的 UTF-8 文本
         */
        virtual String ANSIToUTF8(const String &src) = 0;

        /**
         * \brief 把 UTF-8 文本转成本地 ANSI
         * \param [in] src : UTF-8 文本。POSIX 实现原样返回
         * \return 转换后的本地编码文本
         */
        virtual String UTF8ToANSI(const String &src) = 0;

        /**
         * \brief 把宽字符串转成 UTF-8
         * \param [in] src : 宽字符串。POSIX 实现遇到空串直接返回空串
         * \return UTF-8 文本。Windows 在转换调用失败时返回空串
         */
        virtual String UnicodeToUTF8(const WString &src) = 0;

        /**
         * \brief 把 UTF-8 文本转成宽字符串
         * \param [in] src : UTF-8 文本。POSIX 实现遇到空串直接返回空串，并跳过非法字节
         * \return 宽字符串
         */
        virtual WString UTF8ToUnicode(const String &src) = 0;
    };
}


#endif  /*__T3D_LOCALE_INTERFACE_H__*/
