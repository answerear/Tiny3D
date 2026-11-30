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

#ifndef __T3D_SHARED_LIBRARY_H__
#define __T3D_SHARED_LIBRARY_H__


#include "T3DMacro.h"
#include "T3DNoncopyable.h"
#include "T3DPlatformPrerequisites.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class ISharedLibrary;

    /**
     * \brief 传给 SharedLibrary::open 的加载标志
     * \remarks Now 与 Lazy、Local 与 Global 两两互斥。同时设置，或带有这四位以外的位时，open 返回 T3D_ERR_SHAREDLIB_FLAGS，且不卸载已打开的库。
     *          Windows 实现忽略这些位，源码注明 LoadLibrary 等价于 Now|Local。
     *          POSIX 在含 kSharedLibraryLazy 时使用 RTLD_LAZY，否则使用 RTLD_NOW；
     *          含 kSharedLibraryLocal 时再加 RTLD_LOCAL，否则含 kSharedLibraryGlobal 时加 RTLD_GLOBAL。
     *          可见性两位都不设时不附加 RTLD_LOCAL / RTLD_GLOBAL。
     */
    enum SharedLibraryFlags : uint32_t
    {
        /// 与 kSharedLibraryLazy 互斥。POSIX 在未设置 Lazy 时使用 RTLD_NOW，本标志不单独改变 dlopen 模式
        kSharedLibraryNow       = 1u << 0,
        /// 与 kSharedLibraryNow 互斥。POSIX 设置后 dlopen 使用 RTLD_LAZY
        kSharedLibraryLazy      = 1u << 1,
        /// 与 kSharedLibraryGlobal 互斥。POSIX 设置后附加 RTLD_LOCAL
        kSharedLibraryLocal     = 1u << 2,
        /// 与 kSharedLibraryLocal 互斥。POSIX 在未设置 Local 且设置本标志时附加 RTLD_GLOBAL
        kSharedLibraryGlobal    = 1u << 3,
    };

    /// open 的默认标志，值为 kSharedLibraryNow。Dylib 加载插件时传入
    constexpr uint32_t kSharedLibraryPlugin = kSharedLibraryNow;

    /// kSharedLibraryLazy 与 kSharedLibraryLocal 的组合。HLSLCross 加载 dxcompiler 时传入
    constexpr uint32_t kSharedLibraryIsolated = kSharedLibraryLazy | kSharedLibraryLocal;

    /**
     * \brief 平台无关的动态库加载
     * \remarks 构造时由 Platform 工厂创建实现：Windows 为 Win32SharedLibrary，Linux、OSX、Android、iOS 为 UnixSharedLibrary。
     *          open 把 path 原样交给系统加载器，不在本类拼接文件名或枚举候选目录。文件名用 makeFileName。
     */
    class T3D_PLATFORM_API SharedLibrary : public Allocator, public Noncopyable
    {
    public:
        /**
         * \brief 通过 Platform 工厂创建平台动态库实现
         * \remarks 调用 Platform::getInstance().getPlatformFactory().createPlatformSharedLibrary()。
         *          Platform 单例未创建时 getInstance() 会解引用空指针。
         */
        SharedLibrary();

        /**
         * \brief 卸载已打开的库并释放平台实现
         * \remarks 先调用 close()。实现指针非空时再 delete 该对象。库未打开时 close() 不调用 FreeLibrary 或 dlclose
         */
        ~SharedLibrary() override;

        /**
         * \brief 加载 path 指定的动态库
         * \param [in] path : 原样交给系统的路径或文件名。Windows 按 UTF-8 转为 UTF-16 后调用 LoadLibraryW；POSIX 按字节交给 dlopen。本函数不拼接前缀、扩展名，也不枚举目录
         * \param [in] flags : SharedLibraryFlags 位组合，默认 kSharedLibraryPlugin。Now 与 Lazy 不能同时设置，Local 与 Global 不能同时设置，也不能含这四位以外的位
         * \return 加载成功返回 T3D_OK。实现指针为空返回 T3D_ERR_IMPLEMENT_NOT_CREATED，错误文本为 "Shared library implementation is not created"。flags 非法返回 T3D_ERR_SHAREDLIB_FLAGS，错误文本为 "Invalid shared library flags : " 加 flags 的十进制值。系统加载失败返回 T3D_ERR_SHAREDLIB_OPEN，说明见 getLastError()
         * \remarks 先判断实现指针，再判断 flags。这两步失败都不会卸载当前已打开的库。通过后平台实现会先 close() 再加载，因此新的加载失败时原先的库已经卸掉。Windows 不使用 flags。POSIX 的模式见 SharedLibraryFlags
         */
        TResult open(const String &path, uint32_t flags = kSharedLibraryPlugin);

        /**
         * \brief 卸载当前动态库
         * \remarks 实现指针为空，或库未打开时不调用系统卸载函数。已打开时 Windows 调用 FreeLibrary，POSIX 调用 dlclose，并把句柄置空。不清除已记下的错误文本
         */
        void close();

        /// 实现已创建且底层句柄非空时返回 true，否则返回 false
        bool isOpen() const;

        /**
         * \brief 按导出符号名取地址
         * \param [in] name : 符号名，原样传给 GetProcAddress 或 dlsym
         * \return 实现指针为空、库未打开，或系统查询返回空时返回 nullptr
         * \remarks 库未打开时平台错误文本为 "Shared library is not open"。查询失败时 Windows 写入符号名、FormatMessage 与错误码；POSIX 写入 dlerror，没有 dlerror 时为 "dlsym failed"。查到符号时不清除已有错误文本。实现指针为空时本函数不改错误文本
         */
        void *getSymbol(const String &name) const;

        /**
         * \brief 返回当前记下的失败说明
         * \return 本类在 open 中写下的文本非空时返回该文本。实现指针为空时返回本类保存的文本，可能为空串。否则返回平台实现记下的文本；没有失败记录时为空串
         * \remarks 每次 open 入口会清空本类自己的文本。open 成功会清空平台文本。getSymbol 成功和 close 都不清空，因此返回值不一定对应最近一次调用。加载失败时 Windows 写入路径、FormatMessage（消息为空时用 "Unknown error"）与错误码，POSIX 写入 dlerror 或 "dlopen failed"。符号查询失败的文本见 getSymbol
         */
        String getLastError() const;

        /**
         * \brief 返回底层模块句柄
         * \return 已打开时为 HMODULE 或 dlopen 返回的句柄。实现未创建或库未打开时返回 nullptr
         */
        THandle getNativeHandle() const;

        /**
         * \brief 把逻辑名拼成当前平台的库文件名，不含目录
         * \param [in] logicalName : 参与拼接的名字。不检查是否为空，也不去掉已有前缀或扩展名
         * \return Windows 返回 logicalName + ".dll"。OSX 与 iOS 返回 "lib" + logicalName + ".dylib"。其余平台返回 "lib" + logicalName + ".so"
         */
        static String makeFileName(const String &logicalName);

        /**
         * \brief 查询 address 所在已加载模块的路径
         * \param [in] address : 落在模块映像内的地址
         * \return address 为空、Platform 单例为空，或其 getPlatformImpl() 为空时返回空串。平台查询失败也返回空串。查到时返回该模块路径
         * \remarks 现有实现里，Windows 用 GetModuleHandleExW(FROM_ADDRESS | UNCHANGED_REFCOUNT) 定位模块，不增加引用计数，再用 GetModuleFileNameW 取路径并转为 UTF-8；长度为 0，或缓冲区按倍增重试 8 次仍不够时返回空串。Android 与 OSX 转调 UnixSharedLibrary::queryModulePath：dladdr 失败或 dli_fname 为空返回空串；否则优先 realpath，失败则返回 dli_fname，并在 Console 单例存在时打印一行失败说明
         */
        static String getModulePath(const void *address);

        /**
         * \brief 取 address 所在模块路径中的目录部分
         * \param [in] address : 传给 getModulePath 的地址
         * \return getModulePath 为空时返回空串。否则返回最后一个正斜杠或反斜杠之前的子串，不含该分隔符。没有这两种分隔符，或分隔符在首字符时，该子串为空
         */
        static String getModuleDir(const void *address);

        /**
         * \brief 判断 address 是否落在某个已加载模块内
         * \param [in] address : 要检查的地址
         * \return address 为空、Platform 单例为空，或其 getPlatformImpl() 为空时返回 false。Windows 在 GetModuleHandleExW(FROM_ADDRESS | UNCHANGED_REFCOUNT) 成功时返回 true。Android 与 OSX 在 dladdr 成功且 dli_fname 非空时返回 true，否则返回 false
         */
        static bool isAddressMapped(const void *address);

    protected:
        ISharedLibrary  *mLib {nullptr};
        String          mLastError {};
    };
}


#endif  /*__T3D_SHARED_LIBRARY_H__*/
