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

#ifndef __T3D_MATH_H__
#define __T3D_MATH_H__


#include "T3DMathPrerequisites.h"
#include <math.h>
#include "T3DFix32.h"
#include "T3DFix64.h"
#include "T3DRadian.h"
#include "T3DDegree.h"


namespace Tiny3D
{
    /**
     * \brief 标量上的静态数学函数与常量，包括平方、开方、绝对值、容差比较、三角函数和角度与弧度换算
     * \tparam [in] T : 标量类型。函数把它传给 C 数学库并把结果转回 T；常量以及 TReal<T>、TDegree<T>、TRadian<T> 使用同一类型
     */
    TSTRUCT()
    template <typename T>
    struct TMath
    {
        /**
         * \brief 返回 value 与自身的乘积
         * \param [in] value : 被平方的值
         * \return value * value
         */
        TFUNCTION()
        static T sqr(T value);
        
        /**
         * \brief 调用 ::sqrt(value)，并把返回值转换为 T
         * \param [in] value : 传给 ::sqrt 的值；函数内不判断是否为负
         * \return ::sqrt(value) 转换为 T 的结果
         */
        TFUNCTION()
        static T sqrt(T value);
        
        /**
         * \brief 用 TReal<T>::ONE 除以 ::sqrt(value)，并把商转换为 T
         * \param [in] value : 传给 ::sqrt 的值；函数内不判断是否为 0 或负数
         * \return TReal<T>::ONE / ::sqrt(value) 转换为 T 的结果
         */
        TFUNCTION()
        static T invSqrt(T value);

        /**
         * \brief 用 fabs(value) 的结果构造 T
         * \param [in] value : 传给 fabs 的值
         * \return T(fabs(value))
         */
        TFUNCTION()
        static T abs(T value);

        /**
         * \brief 对角度存储值取 fabs 后构造 TDegree<T>
         * \param [in] value : 角度。使用 value.valueDegrees()，即存储值 mDegree
         * \return TDegree<T>(fabs(value.valueDegrees()))
         */
        TFUNCTION()
        static TDegree<T> abs(const TDegree<T>& value);
        
        /**
         * \brief 对弧度存储值取 fabs 后构造 TRadian<T>
         * \param [in] value : 弧度。使用 value.valueRadians()，即存储值 mRadian
         * \return TRadian<T>(fabs(value.valueRadians()))
         */
        TFUNCTION()
        static TRadian<T> abs(const TRadian<T>& value);

        /**
         * \brief 用 fabs(b - a) 与容差比较两个值
         * \param [in] a : 第一个值
         * \param [in] b : 第二个值
         * \param [in] tolerance : 容差，默认 std::numeric_limits<T>::epsilon()。比较使用 <=
         * \return fabs(b - a) <= tolerance 时返回 true，否则返回 false
         */
        TFUNCTION()
        static bool realEqual(T a, T b, 
            T tolerance = std::numeric_limits<T>::epsilon());

        /**
         * \brief 把角度换成弧度后调用 ::sin，再把结果转换为 T
         * \param [in] degrees : 角度。先调用 valueRadians()，即 TMath<T>::degreesToRadians(mDegree)
         * \return T(::sin(degrees.valueRadians()))
         */
        TFUNCTION()
        static T sin(const TDegree<T> &degrees);
        
        /**
         * \brief 用弧度存储值调用 ::sin，再把结果转换为 T
         * \param [in] radians : 弧度。valueRadians() 返回 mRadian
         * \return T(::sin(radians.valueRadians()))
         */
        TFUNCTION()
        static T sin(const TRadian<T> &radians);
        
        /**
         * \brief 把角度换成弧度后调用 ::cos，再把结果转换为 T
         * \param [in] degrees : 角度。先调用 valueRadians()，即 TMath<T>::degreesToRadians(mDegree)
         * \return T(::cos(degrees.valueRadians()))
         */
        TFUNCTION()
        static T cos(const TDegree<T> &degrees);
        
        /**
         * \brief 用弧度存储值调用 ::cos，再把结果转换为 T
         * \param [in] radians : 弧度。valueRadians() 返回 mRadian
         * \return T(::cos(radians.valueRadians()))
         */
        TFUNCTION()
        static T cos(const TRadian<T> &radians);
        
        /**
         * \brief 把角度换成弧度后调用 ::tan，再把结果转换为 T
         * \param [in] degrees : 角度。先调用 valueRadians()，即 TMath<T>::degreesToRadians(mDegree)
         * \return T(::tan(degrees.valueRadians()))
         */
        TFUNCTION()
        static T tan(const TDegree<T> &degrees);
        
        /**
         * \brief 用弧度存储值调用 ::tan，再把结果转换为 T
         * \param [in] radians : 弧度。valueRadians() 返回 mRadian
         * \return T(::tan(radians.valueRadians()))
         */
        TFUNCTION()
        static T tan(const TRadian<T> &radians);

        /**
         * \brief 用 ::asin(value) 构造 TRadian<T>
         * \param [in] value : 传给 ::asin 的值；函数内不把 value 夹到 [-1, 1]
         * \return TRadian<T>(::asin(value))
         */
        TFUNCTION()
        static TRadian<T> asin(T value);
        
        /**
         * \brief 用 ::acos(value) 构造 TRadian<T>
         * \param [in] value : 传给 ::acos 的值；函数内不把 value 夹到 [-1, 1]
         * \return TRadian<T>(::acos(value))
         */
        TFUNCTION()
        static TRadian<T> acos(T value);
        
        /**
         * \brief 用 ::atan(value) 构造 TRadian<T>
         * \param [in] value : 传给 ::atan 的值
         * \return TRadian<T>(::atan(value))
         */
        TFUNCTION()
        static TRadian<T> atan(T value);
        
        /**
         * \brief 按 ::atan2(y, x) 的参数顺序求反正切，并用结果构造 TRadian<T>
         * \param [in] y : 传给 ::atan2 的第一个参数
         * \param [in] x : 传给 ::atan2 的第二个参数
         * \return TRadian<T>(::atan2(y, x))
         */
        TFUNCTION()
        static TRadian<T> atan2(T y, T x);

        /**
         * \brief 返回角度数值乘以 DEGREES_TO_RADIANS
         * \param [in] degrees : 角度数值
         * \return degrees * DEGREES_TO_RADIANS。该常量初始化为 T(4.0f * ::atan(1) / 180.0f)
         */
        TFUNCTION()
        static T degreesToRadians(T degrees);

        /**
         * \brief 返回弧度数值乘以 RADIANS_TO_DEGREES
         * \param [in] radians : 弧度数值
         * \return radians * RADIANS_TO_DEGREES。该常量初始化为 T(180.0f / (4.0f * ::atan(1)))
         */
        TFUNCTION()
        static T radiansToDegrees(T radians);

        /**
         * \brief 返回两个值中较大的一个；相等时返回 b
         * \param [in] a : 第一个值
         * \param [in] b : 第二个值
         * \return a > b 时返回 a，否则返回 b
         */
        TFUNCTION()
        static T max(T a, T b);

        /**
         * \brief 返回两个值中较小的一个；相等时返回 b
         * \param [in] a : 第一个值
         * \param [in] b : 第二个值
         * \return a < b 时返回 a，否则返回 b
         */
        TFUNCTION()
        static T min(T a, T b);

        /// 初始化为 TReal<T>::INF
        static const T POS_INFINITY;
        /// 初始化为 TReal<T>::MINUS_INF
        static const T NEG_INFINITY;
        /// 初始化为 T(4.0f * ::atan(1))
        static const T PI;
        /// 初始化为 T(8.0f * ::atan(1))
        static const T TWO_PI;
        /// 初始化为 T(2.0f * ::atan(1))
        static const T HALF_PI;
        /// 初始化为 T(4.0f * ::atan(1) / 180.0f)
        static const T DEGREES_TO_RADIANS;
        /// 初始化为 T(180.0f / (4.0f * ::atan(1)))
        static const T RADIANS_TO_DEGREES;
    };
}


#include "T3DMath.inl"


#endif  /*__T3D_MATH_H__*/
