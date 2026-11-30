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

#ifndef __T3D_CONSOLE_H__
#define __T3D_CONSOLE_H__


#include "T3DSingleton.h"
#include "T3DPlatformPrerequisites.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class IConsole;

    /**
     * \brief 单例控制台，把 printf 风格文本格式化后交给平台 IConsole 输出
     */
    class T3D_PLATFORM_API Console : public Allocator, public Singleton<Console>
    {
    public:
        /// 单次 print 格式化缓冲区的字节数，定义为 4096
        static const uint32_t MAX_CONTENT_SIZE;

        /**
         * \brief 调用 T3D_PLATFORM_FACTORY.createPlatformConsole()，把返回的 IConsole 保存到 mConsole
         * \remarks 不检查工厂返回值是否为 nullptr
         */
        Console();

        /**
         * \brief 释放 mConsole 指向的平台控制台
         * \remarks mConsole 非空时 delete 并置为 nullptr；为空则不做事
         */
        virtual ~Console();

        /**
         * \brief 用 pText 与变参做 printf 格式化，再交给 mConsole 输出
         * \param [in] pText : printf 风格格式串。不检查是否为 nullptr，直接传给 vsnprintf
         * \remarks mConsole 为 nullptr 时直接返回。否则写入 MAX_CONTENT_SIZE 字节的缓冲区，超长内容由 vsnprintf 截断，且不检查其返回值
         */
        void print(const char *pText, ...);

    protected:
        /// 平台控制台实现。构造时赋值，析构时释放
        IConsole    *mConsole;
    };


    /// 展开为 Console::getInstance()。getInstance 对实例指针解引用
    #define T3D_CONSOLE     Console::getInstance()

    T3D_EXTERN_SINGLETON(Console)
}


#endif  /*__T3D_CONSOLE_H__*/