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

#ifndef __T3D_WIN32_CONSOLE_H__
#define __T3D_WIN32_CONSOLE_H__


#include "Adapter/T3DConsoleInterface.h"
#include "T3DNoncopyable.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 基于 Windows 控制台与调试输出器的 IConsole 实现
     */
    class Win32Console : public IConsole, public Noncopyable
    {
    public:
        /// 默认构造
        Win32Console();

    protected:
        /**
         * \brief 向标准输出和 Windows 调试器窗口打印文本
         * \param [in] pText : 以 '\0' 结尾的 UTF-8 文本字符串，同时作为格式化串直接传入 printf
         * \remarks 先调用 printf(pText)，再通过 T3D_LOCALE.UTF8ToUnicode 转为宽字符后调用 OutputDebugStringW
         */
        virtual void print(const char *pText);
    };
}


#endif  /*__T3D_WIN32_CONSOLE_H__*/
