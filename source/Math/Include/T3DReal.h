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

#ifndef __T3D_REAL_H__
#define __T3D_REAL_H__


#include "T3DMathPrerequisites.h"
#include "T3DFix32.h"
#include "T3DFix64.h"

namespace Tiny3D
{
    /**
     * \brief 按类型 T 提供一组实数常量
     * \tparam [in] T : 常量的数值类型
     * \remarks 主模板的常量在本头文件下方定义，定义处没有初始化式。float32_t、float64_t、fix32_t、fix64_t 的显式特化在 T3DReal.cpp 中赋值。
     */
    template <typename T>
    class TReal
    {
    public:
        /// 主模板定义不写初始化式
        static const T ZERO;
        /// 主模板定义不写初始化式
        static const T ONE;
        /// 主模板定义不写初始化式
        static const T HALF;
        /// 主模板定义不写初始化式
        static const T MINUS_ONE;
        /// 主模板定义不写初始化式
        static const T INF;
        /// 主模板定义不写初始化式
        static const T MINUS_INF;
        /// 主模板定义不写初始化式
        static const T EPSILON;
    };

    template <typename T> const T TReal<T>::ZERO;
    template <typename T> const T TReal<T>::ONE;
    template <typename T> const T TReal<T>::HALF;
    template <typename T> const T TReal<T>::MINUS_ONE;
    template <typename T> const T TReal<T>::INF;
    template <typename T> const T TReal<T>::MINUS_INF;
    template <typename T> const T TReal<T>::EPSILON;

    /**
     * \brief float32_t 的实数常量，初值在 T3DReal.cpp
     */
    template <>
    class T3D_MATH_API TReal<float32_t>
    {
    public:
        /// T3DReal.cpp 中初始化为 0.0f
        static const float32_t ZERO;
        /// T3DReal.cpp 中初始化为 1.0f
        static const float32_t ONE;
        /// T3DReal.cpp 中初始化为 0.5f
        static const float32_t HALF;
        /// T3DReal.cpp 中初始化为 -1.0f
        static const float32_t MINUS_ONE;
        /// T3DReal.cpp 中初始化为 std::numeric_limits<float32_t>::infinity()
        static const float32_t INF;
        /// T3DReal.cpp 中初始化为 -std::numeric_limits<float32_t>::infinity()
        static const float32_t MINUS_INF;
        /// T3DReal.cpp 中初始化为 1e-5f
        static const float32_t EPSILON;
    };

    /**
     * \brief float64_t 的实数常量，初值在 T3DReal.cpp
     */
    template <>
    class T3D_MATH_API TReal<float64_t>
    {
    public:
        /// T3DReal.cpp 中初始化为 0.0
        static const float64_t ZERO;
        /// T3DReal.cpp 中初始化为 1.0
        static const float64_t ONE;
        /// T3DReal.cpp 中初始化为 0.5
        static const float64_t HALF;
        /// T3DReal.cpp 中初始化为 -1.0
        static const float64_t MINUS_ONE;
        /// T3DReal.cpp 中初始化为 std::numeric_limits<float64_t>::infinity()
        static const float64_t INF;
        /// T3DReal.cpp 中初始化为 -std::numeric_limits<float64_t>::infinity()
        static const float64_t MINUS_INF;
        /// T3DReal.cpp 中初始化为 1e-5
        static const float64_t EPSILON;
    };

    /**
     * \brief fix32_t 的实数常量，初值在 T3DReal.cpp
     */
    template <>
    class T3D_MATH_API TReal<fix32_t>
    {
    public:
        /// T3DReal.cpp 中初始化为 fix32_t::ZERO
        static const fix32_t ZERO;
        /// T3DReal.cpp 中初始化为 fix32_t::ONE
        static const fix32_t ONE;
        /// T3DReal.cpp 中初始化为 fix32_t::HALF
        static const fix32_t HALF;
        /// T3DReal.cpp 中初始化为 fix32_t::MINUS_ONE
        static const fix32_t MINUS_ONE;
        /// T3DReal.cpp 中初始化为 fix32_t::INF
        static const fix32_t INF;
        /// T3DReal.cpp 中初始化为 fix32_t::MINUSINF
        static const fix32_t MINUS_INF;
        /// T3DReal.cpp 中初始化为字面量 1e-5
        static const fix32_t EPSILON;
    };

    /**
     * \brief fix64_t 的实数常量，初值在 T3DReal.cpp
     */
    template <>
    class T3D_MATH_API TReal<fix64_t>
    {
    public:
        /// T3DReal.cpp 中初始化为 fix64_t::ZERO
        static const fix64_t ZERO;
        /// T3DReal.cpp 中初始化为 fix64_t::ONE
        static const fix64_t ONE;
        /// T3DReal.cpp 中初始化为 fix64_t::HALF
        static const fix64_t HALF;
        /// T3DReal.cpp 中初始化为 fix64_t::MINUS_ONE
        static const fix64_t MINUS_ONE;
        /// T3DReal.cpp 中初始化为 fix64_t::INF
        static const fix64_t INF;
        /// T3DReal.cpp 中初始化为 fix64_t::MINUSINF
        static const fix64_t MINUS_INF;
        /// T3DReal.cpp 中初始化为字面量 1e-5
        static const fix64_t EPSILON;
    };
}

// #include "T3DReal.inl"

#endif    /*__T3D_REAL_H__*/
