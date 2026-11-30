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

#ifndef __T3D_WIN32_SHARED_LIBRARY_H__
#define __T3D_WIN32_SHARED_LIBRARY_H__


#include "T3DNoncopyable.h"
#include "Adapter/T3DSharedLibraryInterface.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 基于 LoadLibraryW / GetProcAddress 的 Windows 动态库加载实现
     */
    class Win32SharedLibrary : public ISharedLibrary, public Noncopyable
    {
    public:
        /// 默认构造，原生模块句柄初始化为 nullptr
        Win32SharedLibrary() = default;

        /**
         * \brief 析构并释放已打开的动态库（内部调用 close()）
         */
        ~Win32SharedLibrary() override;

        /**
         * \brief 通过 LoadLibraryW 加载指定动态库
         * \param [in] path : UTF-8 编码的库路径或文件名，原样转为 UTF-16 后传给 LoadLibraryW
         * \param [in] flags : 加载标志，Windows 下忽略此参数（LoadLibraryW 语义等价于 Now | Local）
         * \return 加载成功清空 mLastError 并返回 T3D_OK；失败记录错误信息到 mLastError 并返回 T3D_ERR_SHAREDLIB_OPEN
         * \remarks 若当前已有打开的模块，会先调用 close() 释放原模块
         */
        TResult open(const String &path, uint32_t flags) override;

        /**
         * \brief 若模块已打开，调用 FreeLibrary 释放句柄并将 mModule 置为 nullptr
         */
        void close() override;

        /// 判断当前是否已成功加载模块（mModule != nullptr）
        bool isOpen() const override;

        /**
         * \brief 通过 GetProcAddress 按符号名查询导出函数地址
         * \param [in] name : 导出符号名
         * \return 成功返回符号地址；未打开模块或查询失败时将原因写入 mLastError 并返回 nullptr
         */
        void *getSymbol(const String &name) const override;

        /// 返回最近一次 open 或 getSymbol 失败时记录的错误信息字符串
        String getLastError() const override;

        /// 返回底层 HMODULE 句柄（未打开时为 nullptr）
        THandle getNativeHandle() const override;

        /**
         * \brief 反查给定内存地址所属已加载模块的完整路径
         * \param [in] address : 模块内的任意内存地址（如静态函数指针或全局对象地址）
         * \return 成功返回 UTF-8 编码的模块完整路径；地址未映射或查询失败返回空串
         * \remarks 内部使用 GetModuleHandleExW(FROM_ADDRESS | UNCHANGED_REFCOUNT) 与 GetModuleFileNameW（缓冲区倍增至多 8 次），不会增加模块引用计数，不能对所得句柄调用 FreeLibrary
         */
        static String queryModulePath(const void *address);

        /**
         * \brief 判断给定内存地址是否仍映射在某个已加载模块内
         * \param [in] address : 待检测的内存地址
         * \return GetModuleHandleExW(FROM_ADDRESS | UNCHANGED_REFCOUNT) 成功返回 true，否则返回 false
         */
        static bool queryAddressMapped(const void *address);

    protected:
        /// 已加载模块的 HMODULE 句柄
        THandle         mModule {nullptr};
        /// 最近一次失败的错误描述文本
        mutable String  mLastError {};
    };
}


#endif  /*__T3D_WIN32_SHARED_LIBRARY_H__*/
