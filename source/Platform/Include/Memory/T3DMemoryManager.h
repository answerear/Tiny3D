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

#ifndef __T3D_MEMORY_MANAGER_H__
#define __T3D_MEMORY_MANAGER_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DMacro.h"
#include <new>

/// 让 T3DMemory.h 的 T3D_POD_* 走 New / Delete。本行无条件定义
#define T3D_USE_CUSTOM_NEW

namespace Tiny3D
{
    /**
     * \brief 平台内存分配的纯虚接口。getInstance 按操作系统和 T3D_DEBUG 返回具体单例
     */
    class T3D_PLATFORM_API MemoryManager
    {
    public:
        /**
         * \brief 返回当前平台 MemoryManager 的函数内静态单例
         * \return Windows 且定义 T3D_DEBUG 时为 DebugMemManager，否则为 Win32MemManager；Android 且定义 T3D_DEBUG 时为 AndroidDebugMemManager，否则为 AndroidMemManager；OSX 为 OSXMemManager
         * \remarks 非 Windows、Android、OSX 时进入 #else 并 #error。Linux 与 iOS 走这条路径，不能通过编译
         */
        static MemoryManager &getInstance();
        
        /// 虚析构，使用默认函数体
        virtual ~MemoryManager() = default;
        
        /**
         * \brief 分配内存。size 为 0、alignment 与失败返回值的处理由派生类决定
         * \param [in] size : 请求的字节数
         * \param [in] alignment : 对齐字节数，派生类各自解释
         * \param [in] isArray : 是否数组分配，派生类各自解释
         * \return 派生类给出的指针
         * \remarks Allocator、New、NewArray 传入的 alignment 都是 0。
         *          Win32MemManager 与 AndroidMemManager 忽略 alignment 和 isArray，返回 ::operator new(size)。
         *          OSXMemManager 在 alignment 小于等于 1 时 malloc，size 为 0 会先改成 1；alignment 大于 1 时若小于 sizeof(void*) 则提升后再 posix_memalign，失败返回 nullptr。isArray 未使用。
         *          DebugMemManager 与 AndroidDebugMemManager 在 size 为 0 或 malloc 失败时返回 nullptr；alignment 只记成是否大于 0，不按该值对齐地址。
         */
        virtual void *allocate(size_t size, uint32_t alignment, bool isArray) = 0;

        /**
         * \brief 释放 allocate 得到的内存。空指针与参数校验由派生类决定
         * \param [in] addr : 待释放地址
         * \param [in] alignment : 对齐字节数，派生类各自解释
         * \param [in] isArray : 是否按数组释放，派生类各自解释
         * \remarks Win32MemManager 与 AndroidMemManager 忽略 alignment、isArray，调用 ::operator delete(addr)。
         *          OSXMemManager 忽略这两个参数并 free(addr)。
         *          DebugMemManager 与 AndroidDebugMemManager 在 addr 为 nullptr 时直接返回；否则断言首尾哨兵、isArray 以及 (alignment > 0) 与分配时一致，再 free。
         */
        virtual void deallocate(uint8_t *addr, uint32_t alignment, bool isArray) = 0;

        /**
         * \brief 做退出时的平台相关处理
         * \remarks Win32MemManager、AndroidMemManager、AndroidDebugMemManager、OSXMemManager 的函数体为空。
         *          DebugMemManager 遍历尚未释放的块，用 DbgHelp 把每帧地址解析进 Block 的源文件与行号。
         *          Agent 析构末尾，以及 ReflectionPreprocessor 的 main 在关闭日志之后，会调用本函数。
         */
        virtual void exit() = 0;

    protected:
        /// 初始化为 false。仓库内没有其它代码读写它
        bool mEnable {false};
    };

    /**
     * \brief 把类域 operator new / delete 转到 MemoryManager::getInstance()
     * \remarks 多个平台、系统与工具类型公开继承本结构，从而使用这些重载
     */
    struct T3D_PLATFORM_API Allocator
    {
        /// 默认构造
        Allocator() = default;
    
        /**
         * \brief 分配单个对象的内存
         * \param [in] size : 字节数
         * \return allocate(size, 0, false) 的指针
         */
        void *operator new(size_t size);
    
        // T3D_PLATFORM_API void *operator new(size_t size, void *ptr, const char *file, int32_t line) noexcept;
    
        /**
         * \brief 分配单个对象的内存，声明为 noexcept
         * \param [in] size : 字节数
         * \return allocate(size, 0, false) 的指针
         * \note std::nothrow_t 参数未读取
         */
        void *operator new(size_t size, const std::nothrow_t &) noexcept;
    
        /**
         * \brief 分配数组内存
         * \param [in] size : 字节数
         * \return allocate(size, 0, true) 的指针
         */
        void *operator new[](size_t size);
    
        /**
         * \brief 分配数组内存，声明为 noexcept
         * \param [in] size : 字节数
         * \return allocate(size, 0, true) 的指针
         * \note std::nothrow_t 参数未读取
         */
        void *operator new[](size_t size, const std::nothrow_t &) noexcept;
    
        /**
         * \brief 释放单个对象的内存
         * \param [in] addr : 转为 uint8_t* 后交给 deallocate(addr, 0, false)。此处不判断空指针
         */
        void operator delete(void *addr);
    
        /**
         * \brief 释放单个对象的内存，声明为 noexcept
         * \param [in] addr : 转为 uint8_t* 后交给 deallocate(addr, 0, false)。此处不判断空指针
         * \note std::nothrow_t 参数未读取
         */
        void operator delete(void *addr, const std::nothrow_t &) noexcept;
    
        // T3D_PLATFORM_API void operator delete(void *addr, void *, const char *file, int32_t line) noexcept;
    
        /**
         * \brief 释放单个对象的内存，声明为 noexcept。size 不传给 deallocate
         * \param [in] addr : 转为 uint8_t* 后交给 deallocate(addr, 0, false)。此处不判断空指针
         * \param [in] size : 未使用
         */
        void operator delete(void *addr, std::size_t size) noexcept;
    
        /**
         * \brief 释放单个对象的内存，声明为 noexcept。size 不传给 deallocate
         * \param [in] addr : 转为 uint8_t* 后交给 deallocate(addr, 0, false)。此处不判断空指针
         * \param [in] size : 未使用
         * \note std::nothrow_t 参数未读取
         */
        void operator delete(void *addr, size_t size, const std::nothrow_t &) noexcept;
    
        /**
         * \brief 释放数组内存
         * \param [in] addr : 转为 uint8_t* 后交给 deallocate(addr, 0, true)。此处不判断空指针
         */
        void operator delete[](void *addr);
    
        /**
         * \brief 释放数组内存，声明为 noexcept
         * \param [in] addr : 转为 uint8_t* 后交给 deallocate(addr, 0, true)。此处不判断空指针
         * \note std::nothrow_t 参数未读取
         */
        void operator delete[](void *addr, const std::nothrow_t &) noexcept;
    
        /**
         * \brief 释放数组内存。size 不传给 deallocate
         * \param [in] addr : 转为 uint8_t* 后交给 deallocate(addr, 0, true)。此处不判断空指针
         * \param [in] size : 未使用
         */
        void operator delete[](void *addr, size_t size);
    
        /**
         * \brief 释放数组内存，声明为 noexcept。size 不传给 deallocate
         * \param [in] addr : 转为 uint8_t* 后交给 deallocate(addr, 0, true)。此处不判断空指针
         * \param [in] size : 未使用
         * \note std::nothrow_t 参数未读取
         */
        void operator delete[](void *addr, size_t size, const std::nothrow_t &) noexcept;
    };

    /**
     * \brief 分配 sizeof(T) 字节的原始内存，不调用构造函数
     * \tparam T : 只用于 sizeof 和返回值的 static_cast
     * \return static_cast<T*>(allocate(sizeof(T), 0, false))。是否为 nullptr 由平台 allocate 决定
     */
    template <typename T>
    T *New()
    {
        return static_cast<T*>(MemoryManager::getInstance().allocate(sizeof(T), 0, false));
    }

    /**
     * \brief 分配 sizeof(T) * n 字节的原始内存，不构造元素
     * \tparam T : 元素类型，只用于 sizeof 和返回值转换
     * \param [in] n : 元素个数，与 sizeof(T) 相乘后传入 allocate，不检查 0 或溢出
     * \return static_cast<T*>(allocate(sizeof(T) * n, 0, true))。是否为 nullptr 由平台 allocate 决定
     */
    template <typename T>
    T *NewArray(size_t n)
    {
        return static_cast<T*>(MemoryManager::getInstance().allocate(sizeof(T) * n, 0, true));
    }

    /**
     * \brief 按非数组块释放，不调用析构函数
     * \tparam T : 只用于把指针转成 uint8_t*
     * \param [in] ptr : 转成 uint8_t* 后调用 deallocate(ptr, 0, false)。此处不判断空指针
     */
    template <typename T>
    void Delete(T *ptr)
    {
        MemoryManager::getInstance().deallocate((uint8_t*)ptr, 0, false);
    }

    /**
     * \brief 按数组块释放，不调用元素析构函数
     * \tparam T : 只用于把指针转成 uint8_t*
     * \param [in] ptr : 转成 uint8_t* 后调用 deallocate(ptr, 0, true)。此处不判断空指针
     */
    template <typename T>
    void DeleteArray(T *ptr)
    {
        MemoryManager::getInstance().deallocate((uint8_t*)ptr, 0, true);
    }
}

#if defined (T3D_USE_CUSTOM_NEW)

// extern "C++"
// {
    // #undef new

#if 1
    // FORCEINLINE void *operator new(size_t size)
    // {
    //     return Tiny3D::MemoryManager::getInstance().allocate(size, 0, false);
    // }
    //
    // // void *operator new(size_t size, void *ptr, const char *file, int32_t line)
    // // {
    // //     return ptr;
    // // }
    //
    // FORCEINLINE void *operator new(size_t size, const std::nothrow_t&) noexcept
    // {
    //     return Tiny3D::MemoryManager::getInstance().allocate(size, 0, false);
    // }
    //
    // FORCEINLINE void *operator new[](size_t size)
    // {
    //     return Tiny3D::MemoryManager::getInstance().allocate(size, 0, true);
    // }
    //
    // FORCEINLINE void *operator new[](size_t size, const std::nothrow_t&) noexcept
    // {
    //     return Tiny3D::MemoryManager::getInstance().allocate(size, 0, true);
    // }
    //
    // FORCEINLINE void operator delete(void *addr)
    // {
    //     Tiny3D::MemoryManager::getInstance().deallocate((uint8_t*)addr, 0, false);
    // }
    //
    // FORCEINLINE void operator delete(void *addr, const std::nothrow_t&) noexcept
    // {
    //     Tiny3D::MemoryManager::getInstance().deallocate((uint8_t*)addr, 0, false);
    // }
    //
    // FORCEINLINE void operator delete(void *addr, std::size_t size)
    // {
    //     Tiny3D::MemoryManager::getInstance().deallocate((uint8_t*)addr, 0, false);
    // }
    //
    // FORCEINLINE void operator delete(void *addr, size_t size, const std::nothrow_t&) noexcept
    // {
    //     Tiny3D::MemoryManager::getInstance().deallocate((uint8_t*)addr, 0, false);
    // }
    //
    // // void operator delete(void *addr, void *, const char *file, int32_t line) noexcept 
    // // { 
    // //     return;
    // // }
    //
    // FORCEINLINE void operator delete[](void *addr)
    // {
    //     Tiny3D::MemoryManager::getInstance().deallocate((uint8_t*)addr, 0, true);
    // }
    //
    // FORCEINLINE void operator delete[](void *addr, const std::nothrow_t&) noexcept
    // {
    //     Tiny3D::MemoryManager::getInstance().deallocate((uint8_t*)addr, 0, true);
    // }
    //
    // FORCEINLINE void operator delete[](void *addr, size_t size)
    // {
    //     Tiny3D::MemoryManager::getInstance().deallocate((uint8_t*)addr, 0, true);
    // }
    //
    // FORCEINLINE void operator delete[](void *addr, size_t size, const std::nothrow_t&) noexcept
    // {
    //     Tiny3D::MemoryManager::getInstance().deallocate((uint8_t*)addr, 0, true);
    // }
#else
    /**
     * \brief 分配 size 字节。本声明在 #if 1 的 else 中；cpp 里对应函数体在 #if 0 中，调用 allocate(size, 0, false)
     * \param [in] size : 字节数
     * \param [in] file : 该函数体未读取
     * \param [in] line : 该函数体未读取
     * \return allocate 返回的指针
     */
    T3D_PLATFORM_API void *operator new(size_t size, const char *file, int32_t line);
    
    // T3D_PLATFORM_API void *operator new(size_t size, void *ptr, const char *file, int32_t line) noexcept;
    
    /**
     * \brief 分配 size 字节，声明为 noexcept。函数体在 cpp 的 #if 0 中，调用 allocate(size, 0, false)
     * \param [in] size : 字节数
     * \param [in] file : 该函数体未读取
     * \param [in] line : 该函数体未读取
     * \return allocate 返回的指针
     * \note std::nothrow_t 参数在该函数体中未读取。本声明位于 #if 1 的 else
     */
    T3D_PLATFORM_API void *operator new(size_t size, const std::nothrow_t &, const char *file, int32_t line) noexcept;
    
    /**
     * \brief 按数组分配 size 字节。函数体在 cpp 的 #if 0 中，调用 allocate(size, 0, true)
     * \param [in] size : 字节数
     * \param [in] file : 该函数体未读取
     * \param [in] line : 该函数体未读取
     * \return allocate 返回的指针
     * \note 本声明位于 #if 1 的 else
     */
    T3D_PLATFORM_API void *operator new[](size_t size, const char *file, int32_t line);
    
    /**
     * \brief 按数组分配 size 字节，声明为 noexcept。函数体在 cpp 的 #if 0 中，调用 allocate(size, 0, true)
     * \param [in] size : 字节数
     * \param [in] file : 该函数体未读取
     * \param [in] line : 该函数体未读取
     * \return allocate 返回的指针
     * \note std::nothrow_t 参数在该函数体中未读取。本声明位于 #if 1 的 else
     */
    T3D_PLATFORM_API void *operator new[](size_t size, const std::nothrow_t &, const char *file, int32_t line) noexcept;
    
    /**
     * \brief 释放单个对象。函数体在 cpp 的 #if 0 中，调用 deallocate((uint8_t*)addr, 0, false)，不判断空指针
     * \param [in] addr : 传给 deallocate 的地址
     * \param [in] file : 该函数体未读取
     * \param [in] line : 该函数体未读取
     * \note 本声明位于 #if 1 的 else
     */
    T3D_PLATFORM_API void operator delete(void *addr, const char *file, int32_t line);
    
    /**
     * \brief 释放单个对象，声明为 noexcept。函数体在 cpp 的 #if 0 中，调用 deallocate((uint8_t*)addr, 0, false)，不判断空指针
     * \param [in] addr : 传给 deallocate 的地址
     * \param [in] file : 该函数体未读取
     * \param [in] line : 该函数体未读取
     * \note std::nothrow_t 参数在该函数体中未读取。本声明位于 #if 1 的 else
     */
    T3D_PLATFORM_API void operator delete(void *addr, const std::nothrow_t &, const char *file, int32_t line) noexcept;
    
    // T3D_PLATFORM_API void operator delete(void *addr, void *, const char *file, int32_t line) noexcept;
    
    /**
     * \brief 释放单个对象，声明为 noexcept。函数体在 cpp 的 #if 0 中，调用 deallocate((uint8_t*)addr, 0, false)，size 不传入
     * \param [in] addr : 传给 deallocate 的地址。该函数体不判断空指针
     * \param [in] size : 该函数体未读取
     * \param [in] file : 该函数体未读取
     * \param [in] line : 该函数体未读取
     * \note 本声明位于 #if 1 的 else。cpp 中被排除的定义没有 noexcept
     */
    T3D_PLATFORM_API void operator delete(void *addr, std::size_t size, const char *file, int32_t line) noexcept;
    
    /**
     * \brief 释放单个对象，声明为 noexcept。函数体在 cpp 的 #if 0 中，调用 deallocate((uint8_t*)addr, 0, false)，size 不传入
     * \param [in] addr : 传给 deallocate 的地址。该函数体不判断空指针
     * \param [in] size : 该函数体未读取
     * \param [in] file : 该函数体未读取
     * \param [in] line : 该函数体未读取
     * \note std::nothrow_t 参数在该函数体中未读取。本声明位于 #if 1 的 else
     */
    T3D_PLATFORM_API void operator delete(void *addr, size_t size, const std::nothrow_t &, const char *file, int32_t line) noexcept;
    
    /**
     * \brief 释放数组。函数体在 cpp 的 #if 0 中，调用 deallocate((uint8_t*)addr, 0, true)，不判断空指针
     * \param [in] addr : 传给 deallocate 的地址
     * \param [in] file : 该函数体未读取
     * \param [in] line : 该函数体未读取
     * \note 本声明位于 #if 1 的 else
     */
    T3D_PLATFORM_API void operator delete[](void *addr, const char *file, int32_t line);
    
    /**
     * \brief 释放数组，声明为 noexcept。函数体在 cpp 的 #if 0 中，调用 deallocate((uint8_t*)addr, 0, true)，不判断空指针
     * \param [in] addr : 传给 deallocate 的地址
     * \param [in] file : 该函数体未读取
     * \param [in] line : 该函数体未读取
     * \note std::nothrow_t 参数在该函数体中未读取。本声明位于 #if 1 的 else
     */
    T3D_PLATFORM_API void operator delete[](void *addr, const std::nothrow_t &, const char *file, int32_t line) noexcept;
    
    /**
     * \brief 释放数组。函数体在 cpp 的 #if 0 中，调用 deallocate((uint8_t*)addr, 0, true)，size 不传入
     * \param [in] addr : 传给 deallocate 的地址。该函数体不判断空指针
     * \param [in] size : 该函数体未读取
     * \param [in] file : 该函数体未读取
     * \param [in] line : 该函数体未读取
     * \note 本声明位于 #if 1 的 else
     */
    T3D_PLATFORM_API void operator delete[](void *addr, size_t size, const char *file, int32_t line);
    
    /**
     * \brief 释放数组，声明为 noexcept。函数体在 cpp 的 #if 0 中，调用 deallocate((uint8_t*)addr, 0, true)，size 不传入
     * \param [in] addr : 传给 deallocate 的地址。该函数体不判断空指针
     * \param [in] size : 该函数体未读取
     * \param [in] file : 该函数体未读取
     * \param [in] line : 该函数体未读取
     * \note std::nothrow_t 参数在该函数体中未读取。本声明位于 #if 1 的 else
     */
    T3D_PLATFORM_API void operator delete[](void *addr, size_t size, const std::nothrow_t &, const char *file, int32_t line) noexcept;
#endif
    
    // #define CUSTOM_NEW new
    // #define CUSTOM_DELETE delete
// }
#else
    /// 未定义 T3D_USE_CUSTOM_NEW 时展开为语言 new。本文件上方已经定义该宏，此分支当前不会编译
    #define CUSTOM_NEW new
    /// 未定义 T3D_USE_CUSTOM_NEW 时展开为语言 delete。此分支当前不会编译
    #define CUSTOM_DELETE delete
#endif

#endif  /*__T3D_MEMORY_MANAGER_H__*/
