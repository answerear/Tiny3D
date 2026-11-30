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

#ifndef __T3D_TYPE_H__
#define __T3D_TYPE_H__

#define NOMINMAX

#include <typeinfo>
#include <string>
#include <sstream>
#include <iostream>
#include <memory>
#include <vector>
#include <list>
#include <queue>
#include <stack>
#include <set>
#include <map>
#include <unordered_set>
#include <unordered_map>
#include <algorithm>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <variant>

#include <string.h>
#include <memory.h>


/// signed char 的别名
typedef signed char         char_t;
/// unsigned char 的别名
typedef unsigned char       uchar_t;
/// signed short 的别名
typedef signed short        short_t;
/// unsigned short 的别名
typedef unsigned short      ushort_t;
/// signed int 的别名
typedef signed int          int_t;
/// unsigned int 的别名
typedef unsigned int        uint_t;

/// signed char 的别名
typedef signed char         int8_t;
/// unsigned char 的别名
typedef unsigned char       uint8_t;
/// signed short 的别名
typedef signed short        int16_t;
/// unsigned short 的别名
typedef unsigned short      uint16_t;
/// signed int 的别名
typedef signed int          int32_t;
/// unsigned int 的别名
typedef unsigned int        uint32_t;

#if !defined (T3D_OS_ANDROID) && !defined (T3D_OS_LINUX)
    /// signed long long 的别名。已定义 T3D_OS_ANDROID 或 T3D_OS_LINUX 时本文件不定义它
    typedef signed long long    int64_t;
    /// unsigned long long 的别名。已定义 T3D_OS_ANDROID 或 T3D_OS_LINUX 时本文件不定义它
    typedef unsigned long long  uint64_t;
#endif

#if defined (T3D_OS_X64)
    /**
     * \brief int64_t 的别名
     * \remarks source/CMakeLists.txt 在 CMAKE_SIZEOF_VOID_P 等于 8 时定义 T3D_OS_X64，本分支才会被编译。
     */
    typedef int64_t             long_t;
    /**
     * \brief uint64_t 的别名
     * \remarks 与 long_t 同一分支：已定义 T3D_OS_X64 时编译。
     */
    typedef uint64_t            ulong_t;
#else
    /// 未定义 T3D_OS_X64 时为 int32_t 的别名
    typedef int32_t             long_t;
    /// 未定义 T3D_OS_X64 时为 uint32_t 的别名
    typedef uint32_t            ulong_t;
#endif

/// float 的别名
typedef float               float32_t;
/// double 的别名
typedef double              float64_t;

/// std::string 的别名
typedef std::string         String;
/// std::wstring 的别名
typedef std::wstring        WString;

/// std::string 的别名
typedef std::string         UTF8String;
/// std::u16string 的别名
typedef std::u16string      UTF16String;
/// std::u32string 的别名
typedef std::u32string      UTF32String;

/// void* 的别名
typedef void*               THandle;

/// int32_t 的别名。函数用它返回 T3D_OK 或各模块错误码
typedef int32_t             TResult;

namespace Tiny3D
{
    /// uint32_t 的别名
    typedef uint32_t            ID;
}

/**
 * \brief 展开为 0
 * \remarks ITimerService::INVALID_TIMER_ID 等于它。TimerService::startTimer 在 callback 为空时返回它。stopTimer 收到它时返回 T3D_ERR_INVALID_TIMERID。
 */
#define T3D_INVALID_ID      0

/// std::thread 的别名
typedef std::thread                     TThread;
/// std::mutex 的别名
typedef std::mutex                      TMutex;
/// std::recursive_mutex 的别名
typedef std::recursive_mutex            TRecursiveMutex;
/// std::condition_variable 的别名
typedef std::condition_variable         TCondVariable;

/**
 * \brief std::unique_lock<T> 的别名
 * \tparam T : 锁类型，传给 std::unique_lock
 */
template <typename T>
using TAutoLock = std::unique_lock<T>;

/**
 * \brief std::vector<T> 的别名
 * \tparam T : 元素类型
 */
template <typename T>
using TArray = std::vector<T>;

/**
 * \brief std::list<T> 的别名
 * \tparam T : 元素类型
 */
template <typename T>
using TList = std::list<T>;

/**
 * \brief std::queue<T> 的别名
 * \tparam T : 元素类型
 */
template <typename T>
using TQueue = std::queue<T>;

/**
 * \brief std::deque<T> 的别名
 * \tparam T : 元素类型
 */
template <typename T>
using TDeque = std::deque<T>;

/**
 * \brief std::priority_queue<T, CONTAINER, CMP> 的别名
 * \tparam T : 元素类型
 * \tparam CONTAINER : 底层容器，默认 TArray<T>
 * \tparam CMP : 比较器，默认 std::less<CONTAINER::value_type>
 */
template <typename T, typename CONTAINER = TArray<T>, typename CMP = std::less<typename CONTAINER::value_type>>
using TPriorityQueue = std::priority_queue<T, CONTAINER, CMP>;

/**
 * \brief std::stack<T> 的别名
 * \tparam T : 元素类型
 */
template <typename T>
using TStack = std::stack<T>;

/**
 * \brief std::set<T> 的别名
 * \tparam T : 元素类型
 */
template <typename T>
using TSet = std::set<T>;

/**
 * \brief std::multiset<T> 的别名
 * \tparam T : 元素类型
 */
template <typename T>
using TMultiset = std::multiset<T>;

/**
 * \brief std::map<K, V> 的别名
 * \tparam K : 键类型
 * \tparam V : 值类型
 */
template <typename K, typename V>
using TMap = std::map<K, V>;

/**
 * \brief std::multimap<K, V> 的别名
 * \tparam K : 键类型
 * \tparam V : 值类型
 */
template <typename K, typename V>
using TMultimap = std::multimap<K, V>;

/**
 * \brief std::unordered_set<T> 的别名
 * \tparam T : 元素类型
 */
template <typename T>
using TUnorderedSet = std::unordered_set<T>;

/**
 * \brief std::unordered_multiset<T> 的别名
 * \tparam T : 元素类型
 */
template <typename T>
using UUnorderedMultiset = std::unordered_multiset<T>;

// template <typename K, typename V>
// using TUnorderedMap = std::unordered_map<K, V>;

/**
 * \brief std::unordered_map<K, V, HASHER, KEY_EQ, ALLOC> 的别名
 * \tparam K : 键类型
 * \tparam V : 值类型
 * \tparam HASHER : 哈希器，默认 std::hash<K>
 * \tparam KEY_EQ : 键相等比较，默认 std::equal_to<K>
 * \tparam ALLOC : 分配器，默认 std::allocator<std::pair<const K, V>>
 */
template <typename K, typename V, typename HASHER = std::hash<K>, typename KEY_EQ = std::equal_to<K>, typename ALLOC = std::allocator<std::pair<const K, V>>>
using TUnorderedMap = std::unordered_map<K, V, HASHER, KEY_EQ, ALLOC>;

/**
 * \brief std::unordered_multimap<K, V, HASHER, KEY_EQ, ALLOC> 的别名
 * \tparam K : 键类型
 * \tparam V : 值类型
 * \tparam HASHER : 哈希器，默认 std::hash<K>
 * \tparam KEY_EQ : 键相等比较，默认 std::equal_to<K>
 * \tparam ALLOC : 分配器，默认 std::allocator<std::pair<const K, V>>
 */
template <typename K, typename V, typename HASHER = std::hash<K>, typename KEY_EQ = std::equal_to<K>, typename ALLOC = std::allocator<std::pair<const K, V>>>
using TUnorderedMultimap = std::unordered_multimap<K, V, HASHER, KEY_EQ, ALLOC>;

/**
 * \brief std::pair<T1, T2> 的别名
 * \tparam T1 : 第一元类型
 * \tparam T2 : 第二元类型
 */
template <typename T1, typename T2>
using TPair = std::pair<T1, T2>;

/**
 * \brief std::function<T> 的别名
 * \tparam T : 函数类型
 */
template <typename T>
using TFunction = std::function<T>;

/**
 * \brief std::variant<Types...> 的别名
 * \tparam Types : 可容纳的类型
 */
template <typename ...Types>
using TVariant = std::variant<Types...>;

/**
 * \brief std::atomic<T> 的别名
 * \tparam T : 被原子包装的类型
 */
template <typename T>
using TAtomic = std::atomic<T>;

/**
 * \brief std::tuple<Types...> 的别名
 * \tparam Types : 元组元素类型
 */
template <typename ...Types>
using TTuple = std::tuple<Types...>;

#endif  /*__T3D_TYPE_H__*/
