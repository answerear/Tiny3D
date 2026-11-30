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

#ifndef __T3D_SINGLETON_H__
#define __T3D_SINGLETON_H__


#if defined (T3D_OS_WINDOWS)
#include <malloc.h>
#else
#include <stdlib.h>
#endif

#include "T3DType.h"
#include "T3DMacro.h"
#include "T3DNoncopyable.h"
#include <vector>


#if defined (T3D_OS_WINDOWS)
#pragma warning(disable:4661)
#endif


// #define T3D_INIT_SINGLETON(T) //template<> T::pointer Singleton<T>::m_pInstance = nullptr;


namespace Tiny3D
{
    /**
     * \brief 单例基类。构造时把静态实例指针设为 this，析构时清空
     * \tparam T : 派生类类型。构造里用 static_cast<T*> 保存 this
     */
    template <typename T>
    class Singleton : public Noncopyable
    {
    public:
        /// 单例对象类型，即模板参数 T
        typedef T  value_type;
        /// 单例对象指针
        typedef T* pointer;
        /// 单例对象引用
        typedef T& reference;

        /**
         * \brief 把 m_pInstance 设为 this
         * \remarks 先执行 T3D_ASSERT(m_pInstance == nullptr)。未定义 T3D_DEBUG 时该断言展开为空，随后仍会覆盖已有指针。
         */
        Singleton()
        {
            T3D_ASSERT(m_pInstance == nullptr);
            m_pInstance = static_cast<pointer>(this);
        }

        /**
         * \brief 把 m_pInstance 置为 nullptr
         */
        virtual ~Singleton()
        {
            m_pInstance = nullptr;
        }

        /**
         * \brief 返回当前实例的引用
         * \return *m_pInstance。构造前和析构后 m_pInstance 为 nullptr，这里仍对它解引用
         */
        static reference getInstance()
        {
            return *m_pInstance;
        }

        /**
         * \brief 返回当前实例指针
         * \return m_pInstance。静态定义初始化为 nullptr，析构后也是 nullptr
         */
        static pointer getInstancePtr()
        {
            return m_pInstance;
        }

    protected:
        /// 当前实例。类外定义为 nullptr，构造时改为 this，析构时改回 nullptr
        static pointer m_pInstance;
    };

    template<typename T>
    typename Singleton<T>::pointer Singleton<T>::m_pInstance = nullptr;
}


#if defined(T3D_OS_WINDOWS)
    /// Windows 下展开为空
    #define T3D_EXTERN_SINGLETON(T)
    /// Windows 下展开为空
    #define T3D_INSTANTIATE_SINGLETON(T)
#else
    /// 展开为 extern template class Tiny3D::Singleton<T>;
    #define T3D_EXTERN_SINGLETON(T)         extern template class Tiny3D::Singleton<T>;
    /// 展开为 template class T3D_EXPORT_API Tiny3D::Singleton<T>;
    #define T3D_INSTANTIATE_SINGLETON(T)    template class T3D_EXPORT_API Tiny3D::Singleton<T>;
#endif


#endif  /*__T3D_SINGLETON_H__*/
