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

#ifndef __T3D_SHARED_LIBRARY_INTERFACE_H__
#define __T3D_SHARED_LIBRARY_INTERFACE_H__


#include "T3DMacro.h"
#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 动态库加载。path 原样交给系统，不拼接库名前缀、扩展名，也不搜索目录
     */
    class ISharedLibrary : public Allocator
    {
        T3D_DECLARE_INTERFACE(ISharedLibrary);

    public:
        /**
         * \brief 打开动态库。若已打开，会先关闭当前库
         * \param [in] path : 原样交给 LoadLibrary 或 dlopen 的路径
         * \param [in] flags : SharedLibraryFlags 组合。Windows 实现忽略该参数；
         *         POSIX 实现把 kSharedLibraryLazy 映射为 RTLD_LAZY（否则为 RTLD_NOW），
         *         并按 kSharedLibraryLocal / kSharedLibraryGlobal 加上 RTLD_LOCAL / RTLD_GLOBAL
         * \return 调用成功返回 T3D_OK。系统加载失败返回 T3D_ERR_SHAREDLIB_OPEN，原因见 getLastError()
         */
        virtual TResult open(const String &path, uint32_t flags) = 0;

        /**
         * \brief 关闭动态库。未打开时不做事
         */
        virtual void close() = 0;

        /**
         * \brief 动态库是否处于打开状态
         * \return 已打开返回 true，否则返回 false
         */
        virtual bool isOpen() const = 0;

        /**
         * \brief 按导出符号名取地址
         * \param [in] name : 导出符号名
         * \return 未打开或找不到时返回 nullptr，并把原因写入 getLastError()
         */
        virtual void *getSymbol(const String &name) const = 0;

        /**
         * \brief 最近一次失败说明
         * \return 失败时写入的文本。Windows 来自 FormatMessage，POSIX 来自 dlerror；没有失败记录时为空串
         */
        virtual String getLastError() const = 0;

        /**
         * \brief 原生模块句柄
         * \return 已打开时为 HMODULE 或 dlopen 句柄，未打开时为 nullptr
         */
        virtual THandle getNativeHandle() const = 0;
    };
}


#endif  /*__T3D_SHARED_LIBRARY_INTERFACE_H__*/
