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

#ifndef __T3D_MACRO_H__
#define __T3D_MACRO_H__

#include "T3DType.h"
#include <assert.h>


#if defined T3D_OS_WINDOWS      // Win32

    #ifdef _DEBUG   // debug
        /// 已定义 _DEBUG 时定义 T3D_DEBUG。T3D_ASSERT 用它决定是否调用 assert
        #define T3D_DEBUG
    #else           // release
        /// 未定义 _DEBUG 时取消 T3D_DEBUG
        #undef T3D_DEBUG
    #endif

//     #pragma warning(disable:4996)
    #pragma warning(disable:4251)
    #pragma warning(disable:4819)   // UTF-8 encode will trigger warning

    /// 展开为 _snprintf
    #define snprintf    _snprintf
    /// 展开为 _vsnprintf
    #define vsnprintf   _vsnprintf

    /// 展开为 strrchr
    #define csrchr     strrchr

	/// 展开为 __declspec(dllexport)
	#define T3D_EXPORT_API      __declspec(dllexport)
	/// 展开为 __declspec(dllimport)
	#define T3D_IMPORT_API      __declspec(dllimport)

    /// 展开为 __forceinline
    #define FORCEINLINE __forceinline

#elif defined T3D_OS_IOS || defined T3D_OS_OSX || defined T3D_OS_LINUX  // iOS or Mac OS x or Linux

    #ifdef DEBUG    // debug
        /// 已定义 DEBUG 时定义 T3D_DEBUG。T3D_ASSERT 用它决定是否调用 assert
        #define T3D_DEBUG
    #else           // release
        /// 未定义 DEBUG 时取消 T3D_DEBUG
        #undef T3D_DEBUG
    #endif

    /// 展开为 strcasecmp
    #define stricmp strcasecmp

	/// 展开为空
	#define T3D_EXPORT_API
	/// 展开为空
	#define T3D_IMPORT_API

    /// 展开为 inline __attribute__((always_inline))
    #define FORCEINLINE inline __attribute__((always_inline))

#elif defined T3D_OS_ANDROID    // Android

    #ifdef NDK_DEBUG    // debug
        /// 已定义 NDK_DEBUG 时定义 T3D_DEBUG。T3D_ASSERT 用它决定是否调用 assert
        #define T3D_DEBUG
    #else               // release
        /// 未定义 NDK_DEBUG 时取消 T3D_DEBUG
        #undef T3D_DEBUG
    #endif

    /// 展开为 strcasecmp
    #define stricmp strcasecmp

	/// 展开为 __attribute__ ((visibility ("default")))
	#define T3D_EXPORT_API      __attribute__ ((visibility ("default")))
	/// 展开为空
	#define T3D_IMPORT_API

    /// 展开为 inline __attribute__((always_inline))
    #define FORCEINLINE inline __attribute__((always_inline))

#endif


/// 包含本头之前若已经定义 T3D_ASSERT，则下面两支定义都不会生效
#ifndef T3D_ASSERT
    #ifdef T3D_DEBUG
        /// 已定义 T3D_DEBUG 时展开为 assert(exp)
        #define T3D_ASSERT(exp)   assert(exp)
    #else
        /// 未定义 T3D_DEBUG 时展开为空，不计算 exp
        #define T3D_ASSERT(exp)
    #endif
#endif


/// 展开为 (((h<<16)&0xFFFF0000)|(0xFFFF&l))
#define MK_DWORD(h, l)      (((h<<16)&0xFFFF0000)|(0xFFFF&l))
/// 展开为 (x&0xFFFF)
#define LO_WORD(x)          (x&0xFFFF)
/// 展开为 ((x>>16)&0xFFFF)
#define HI_WORD(x)          ((x>>16)&0xFFFF)
/// 展开为 (((h<<8)&0xFF00)|(0xFF&l))
#define MK_WORD(h, l)       (((h<<8)&0xFF00)|(0xFF&l))
/// 展开为 (x&0xFF)
#define LO_BYTE(x)          (x&0xFF)
/// 字面展开为 ((x&>>8)&0xFF)
#define HI_BYTE(x)          ((x&>>8)&0xFF)


/**
 * \brief 在 public 区声明 virtual ~T() = default
 * \param [in] T : 接口类名
 */
#define T3D_DECLARE_INTERFACE(T)    \
    public:     \
        virtual ~T() = default;

//#define T3D_DISABLE_COPY(T) \
//    private:    \
//        T(const T &);   \
//        T &operator =(const T &);

/**
 * \brief p 非空时 delete p，再把 p 置为 nullptr。p 为空时不做事
 */
#define T3D_SAFE_DELETE(p)  \
    if ((p) != nullptr)   \
    {   \
        delete (p);   \
        (p) = nullptr;    \
    }

/**
 * \brief p 非空时调用 Delete(p)，再把 p 置为 nullptr
 * \remarks Delete 把指针交给 MemoryManager::deallocate，第三个参数为 false。
 */
#define T3D_POD_SAFE_DELETE(p)  \
    if ((p) != nullptr)   \
    {   \
        Delete(p);   \
        (p) = nullptr;    \
    }

/**
 * \brief p 非空时 delete[] p，再把 p 置为 nullptr
 */
#define T3D_SAFE_DELETE_ARRAY(p)    \
    if ((p) != nullptr)   \
    {   \
        delete [](p); \
        (p) = nullptr;    \
    }

/**
 * \brief p 非空时调用 DeleteArray(p)，再把 p 置为 nullptr
 * \remarks DeleteArray 把指针交给 MemoryManager::deallocate，第三个参数为 true。
 */
#define T3D_POD_SAFE_DELETE_ARRAY(p)    \
    if ((p) != nullptr)   \
    {   \
        DeleteArray(p); \
        (p) = nullptr;    \
    }

/**
 * \brief p 非空时调用 p->release()，再把 p 置为 nullptr。不使用 release 的返回值
 */
#define T3D_SAFE_RELEASE(p) \
    if ((p) != nullptr)   \
    {   \
        (p)->release();   \
        (p) = nullptr;    \
    }

/**
 * \brief p 非空时调用 p->acquire()。不使用返回值，也不改 p
 */
#define T3D_SAFE_ACQUIRE(p) \
    if ((p) != nullptr)   \
    {   \
        (p)->acquire();   \
    }


#endif  /*__T3D_MACRO_H__*/
