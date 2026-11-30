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

#ifndef __T3D_UNIX_SHARED_LIBRARY_H__
#define __T3D_UNIX_SHARED_LIBRARY_H__


#include "T3DNoncopyable.h"
#include "Adapter/T3DSharedLibraryInterface.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 用 dlopen、dlsym、dlclose 加载动态库
     * \remarks Linux、OSX、Android、iOS 的平台工厂都 new 本类
     */
    class UnixSharedLibrary : public ISharedLibrary, public Noncopyable
    {
    public:
        /// 默认构造。句柄为 nullptr，错误文本为空
        UnixSharedLibrary() = default;

        /// 析构时调用 close()
        ~UnixSharedLibrary() override;

        /**
         * \brief 先关闭已打开的库，再用 dlopen 打开 path
         * \param [in] path : 动态库路径
         * \param [in] flags : 含 kSharedLibraryLazy 时用 RTLD_LAZY，否则用 RTLD_NOW。含 kSharedLibraryLocal 时再加 RTLD_LOCAL，否则若含 kSharedLibraryGlobal 则加 RTLD_GLOBAL；两者都没有时不附加可见性标志
         * \return 调用成功返回 T3D_OK。dlopen 返回空时返回 T3D_ERR_SHAREDLIB_OPEN，并把 dlerror 或 "dlopen failed" 写入 mLastError
         * \remarks 新的 dlopen 失败时，原先的库已经在入口处 close()
         */
        TResult open(const String &path, uint32_t flags) override;

        /**
         * \brief 关闭已打开的库
         * \remarks mHandle 非空时 dlclose 并置为 nullptr。不清除 mLastError
         */
        void close() override;

        /// mHandle 非空时返回 true
        bool isOpen() const override;

        /**
         * \brief 在已打开的库中取符号地址
         * \param [in] name : 符号名
         * \return 库未打开时把 mLastError 设为 "Shared library is not open" 并返回 nullptr。dlsym 返回空时写入 dlerror 或 "dlsym failed" 并返回 nullptr。否则返回符号地址
         * \remarks 符号非空时不清除已有的 mLastError
         */
        void *getSymbol(const String &name) const override;

        /// 返回 mLastError 的副本
        String getLastError() const override;

        /// 返回 dlopen 句柄；未打开时为 nullptr
        THandle getNativeHandle() const override;

        /**
         * \brief 用 dladdr 与 realpath 查询地址所在模块的路径
         * \param [in] address : 模块内地址
         * \return dladdr 失败或 dli_fname 为空时返回空串。realpath 成功返回解析后的路径；realpath 失败则返回 dli_fname 原文
         * \remarks realpath 失败且 Console 单例存在时，会向控制台打印失败原因
         */
        static String queryModulePath(const void *address);

        /**
         * \brief 判断地址能否被 dladdr 映射到已加载模块
         * \param [in] address : 待查询地址
         * \return dladdr 成功且 dli_fname 非空时返回 true，否则返回 false
         */
        static bool queryAddressMapped(const void *address);

    protected:
        THandle         mHandle {nullptr};
        mutable String  mLastError {};
    };
}


#endif  /*__T3D_UNIX_SHARED_LIBRARY_H__*/
