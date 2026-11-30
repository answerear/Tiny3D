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

#ifndef __T3D_WIN32_LOCALE_H__
#define __T3D_WIN32_LOCALE_H__


#include "Adapter/T3DLocaleInterface.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 基于 Windows API 的字符编码转换实现
     */
    class Win32Locale : public ILocale
    {
    public:
        /// 默认构造
        Win32Locale();
        /// 默认析构
        virtual ~Win32Locale();

        /**
         * \brief 将 ANSI（CP_ACP）编码字符串转换为 UTF-8 编码字符串
         * \param [in] src : ANSI 编码的源字符串
         * \return 转换后的 UTF-8 编码字符串
         * \remarks 内部通过 MultiByteToWideChar（CP_ACP）与 WideCharToMultiByte（CP_UTF8）两步中转，临时缓冲区通过 T3D_POD_NEW_ARRAY 分配
         */
        String ANSIToUTF8(const String &src) override;

        /**
         * \brief 将 UTF-8 编码字符串转换为 ANSI（CP_ACP）编码字符串
         * \param [in] src : UTF-8 编码的源字符串
         * \return 转换后的 ANSI 编码字符串
         * \remarks 内部通过 MultiByteToWideChar（CP_UTF8）与 WideCharToMultiByte（CP_ACP）两步中转，临时缓冲区通过 T3D_POD_NEW_ARRAY 分配
         */
        String UTF8ToANSI(const String &src) override;

        /**
         * \brief 将 UTF-16 宽字符串（WString）转换为 UTF-8 编码字符串
         * \param [in] src : UTF-16 宽字符串
         * \return WideCharToMultiByte（CP_UTF8）返回值大于 0 时返回转换后的 UTF-8 字符串，否则返回空串 ""
         */
        String UnicodeToUTF8(const WString &src) override;

        /**
         * \brief 将 UTF-8 编码字符串转换为 UTF-16 宽字符串（WString）
         * \param [in] src : UTF-8 编码的源字符串
         * \return 通过 MultiByteToWideChar（CP_UTF8）转换得到的 UTF-16 宽字符串
         */
        WString UTF8ToUnicode(const String &src) override;
    };
}


#endif  /*__T3D_WIN32_LOCALE_H__*/