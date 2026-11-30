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


#ifndef __T3D_CONSOLE_APPLICATION_H__
#define __T3D_CONSOLE_APPLICATION_H__


#include "T3DApplication.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 控制台应用。只覆盖 getType，固定返回 kConsoleApp
     * \remarks applicationDidFinishLaunching、applicationDidEnterBackground、applicationWillEnterForeground、applicationWillTerminate、applicationLowMemory 仍是纯虚函数，本类不能单独实例化。未覆盖的 pollEvents 使用 Application 的实现，返回值作为 bool 为 false
     */
    class T3D_PLATFORM_API ConsoleApplication : public Application
    {
    public:
        /// 默认构造，不额外初始化
        ConsoleApplication() = default;

        /// 默认析构
        ~ConsoleApplication() override = default;

        /**
         * \brief 返回控制台应用类型
         * \return Type::kConsoleApp
         */
        Type getType() const override { return Type::kConsoleApp; }
    };

    /// 展开为 (ConsoleApplication::getInstance())
    #define T3D_CONSOLE_APPLICATION     (ConsoleApplication::getInstance())
}



#endif  /*__T3D_CONSOLE_APPLICATION_H__*/
