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

#ifndef __T3D_LOCALE_H__
#define __T3D_LOCALE_H__


#include "T3DSingleton.h"
#include "T3DPlatformPrerequisites.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class ILocale;
    
    /**
     * \brief 单例编码转换门面，把文本转换交给平台 ILocale
     */
    class T3D_PLATFORM_API Locale : public Allocator, public Singleton<Locale>
    {
    public:
        /**
         * \brief 调用 T3D_PLATFORM_FACTORY.createPlatformLocale()，把返回的 ILocale 保存到 mLocale
         * \remarks 不检查工厂返回值是否为 nullptr
         */
        Locale();

        /**
         * \brief 释放 mLocale 指向的平台编码转换对象
         * \remarks mLocale 非空时 delete 并置为 nullptr；为空则不做事
         */
        ~Locale() override;

        /**
         * \brief 把 src 交给 mLocale 做本地 ANSI 到 UTF-8 的转换
         * \param [in] src : 待转换文本
         * \return mLocale 非空时返回其 ANSIToUTF8 的结果；mLocale 为 nullptr 时返回空字符串
         */
        String ANSIToUTF8(const String &src);

        /**
         * \brief 把 src 交给 mLocale 做 UTF-8 到本地 ANSI 的转换
         * \param [in] src : 待转换文本
         * \return mLocale 非空时返回其 UTF8ToANSI 的结果；mLocale 为 nullptr 时返回空字符串
         */
        String UTF8ToANSI(const String &src);

        /**
         * \brief 把 src 交给 mLocale 做宽字符串到 UTF-8 的转换
         * \param [in] src : 待转换宽字符串
         * \return mLocale 非空时返回其 UnicodeToUTF8 的结果；mLocale 为 nullptr 时返回空字符串
         */
        String UnicodeToUTF8(const WString &src);

        /**
         * \brief 把 src 交给 mLocale 做 UTF-8 到宽字符串的转换
         * \param [in] src : 待转换文本
         * \return mLocale 非空时返回其 UTF8ToUnicode 的结果；mLocale 为 nullptr 时返回空宽字符串
         */
        WString UTF8ToUnicode(const String &src);

    protected:
        /// 平台编码转换实现。构造时赋值，析构时释放
        ILocale *mLocale {nullptr};
    };

    /// 展开为 Locale::getInstance()。getInstance 对实例指针解引用
    #define T3D_LOCALE  Locale::getInstance()

    T3D_EXTERN_SINGLETON(Locale)
}

#endif  /*__T3D_LOCALE_H__*/
