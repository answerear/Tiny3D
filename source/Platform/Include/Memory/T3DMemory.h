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

#ifndef __T3D_MEMORY_H__
#define __T3D_MEMORY_H__


#include "Memory/T3DMemoryManager.h"


#if defined T3D_USE_CUSTOM_NEW
/// 展开为语言 new
#define T3D_NEW new
/// 展开为语言 delete
#define T3D_DELETE delete
/**
 * \brief 展开为 New<T>()，分配原始内存且不调用构造函数
 * \param [in] T : 类型名
 */
#define T3D_POD_NEW(T) New<T>()
/**
 * \brief 展开为 NewArray<T>(size)，分配原始内存且不构造元素
 * \param [in] T : 元素类型名
 * \param [in] size : 元素个数，传给 NewArray
 */
#define T3D_POD_NEW_ARRAY(T, size) NewArray<T>(size)
/**
 * \brief 展开为 Delete(ptr)，不调用析构函数
 * \param [in] ptr : 传给 Delete 的指针
 */
#define T3D_POD_DELETE(ptr) Delete(ptr)
/**
 * \brief 展开为 DeleteArray(ptr)，不调用元素析构函数
 * \param [in] ptr : 传给 DeleteArray 的指针
 */
#define T3D_POD_DELETE_ARRAY(ptr) DeleteArray(ptr)
// #define new CUSTOM_NEW
#else
/// 展开为语言 new。仅当未定义 T3D_USE_CUSTOM_NEW 时生效；当前包含的 T3DMemoryManager.h 会定义该宏
#define T3D_NEW new
/// 展开为语言 delete。仅当未定义 T3D_USE_CUSTOM_NEW 时生效
#define T3D_DELETE delete
/**
 * \brief 展开为 new T。仅当未定义 T3D_USE_CUSTOM_NEW 时生效
 * \param [in] T : 类型名
 */
#define T3D_POD_NEW(T) new T
/**
 * \brief 展开为 new T[size]。仅当未定义 T3D_USE_CUSTOM_NEW 时生效
 * \param [in] T : 元素类型名
 * \param [in] size : 元素个数
 */
#define T3D_POD_NEW_ARRAY(T, size) new T[size]
/**
 * \brief 展开为 delete ptr。仅当未定义 T3D_USE_CUSTOM_NEW 时生效
 * \param [in] ptr : 传给 delete 的指针
 */
#define T3D_POD_DELETE(ptr) delete ptr
/**
 * \brief 展开为 delete[] ptr。仅当未定义 T3D_USE_CUSTOM_NEW 时生效
 * \param [in] ptr : 传给 delete[] 的指针
 */
#define T3D_POD_DELETE_ARRAY(ptr) delete[] ptr
#endif


#endif  /*__T3D_MEMORY_H__*/
