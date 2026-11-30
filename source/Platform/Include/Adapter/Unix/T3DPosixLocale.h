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

#ifndef __T3D_POSIX_LOCALE_H__
#define __T3D_POSIX_LOCALE_H__


#include "T3DNoncopyable.h"
#include "Adapter/T3DLocaleInterface.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief POSIX 字符串编码转换。ANSI 与 UTF-8 互转为恒等，宽字符与 UTF-8 按码点手工编解码
     */
    class PosixLocale : public ILocale, public Noncopyable
    {
    public:
        /// 默认构造
        PosixLocale() = default;

        /// 默认析构
        ~PosixLocale() override = default;

        /**
         * \brief 把输入当作 UTF-8 原样返回
         * \param [in] src : 源字节串
         * \return 与 src 相同的字符串
         */
        String ANSIToUTF8(const String &src) override;

        /**
         * \brief 把输入当作 UTF-8 原样返回
         * \param [in] src : 源字节串
         * \return 与 src 相同的字符串
         */
        String UTF8ToANSI(const String &src) override;

        /**
         * \brief 把宽字符串按码点编成 UTF-8
         * \param [in] src : 宽字符串。空串得到空结果
         * \return UTF-8 字节串。码点小于等于 0x10FFFF 时写入对应字节；更大的 wchar_t 跳过
         */
        String UnicodeToUTF8(const WString &src) override;

        /**
         * \brief 把 UTF-8 字节串解成宽字符串
         * \param [in] src : UTF-8 字节串。空串得到空结果
         * \return 解码后的宽字符串。非法首字节跳过且不写入。多字节序列长度不足时仍写入已拼出的码点，并按该序列的字节数前进
         */
        WString UTF8ToUnicode(const String &src) override;
    };
}


#endif  /*__T3D_POSIX_LOCALE_H__*/
