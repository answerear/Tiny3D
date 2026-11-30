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

#ifndef __T3D_RADIAN_H__
#define __T3D_RADIAN_H__


#include "T3DMathPrerequisites.h"
#include "T3DReal.h"


namespace Tiny3D
{
    // template <typename T> struct TDegree;
    
    /**
     * \brief 保存一个弧度值，并对其做四则运算、比较，以及换成角度数值
     * \tparam [in] T : 弧度数值类型，需支持加减乘除与比较，并作为 TReal<T> 的类型参数
     * \remarks 数值存在 mRadian。除法在除数为 TReal<T>::ZERO 时把结果置零。valueDegrees 的定义在 T3DMath.inl。
     */
    TSTRUCT()
    template <typename T>
    struct TRadian
    {
        TRTTI_FRIEND

    public:
        /// 零弧度常量。T3DRadian.inl 中的定义不写初始化式，由默认构造把 mRadian 设为 TReal<T>::ZERO
        static const TRadian kZero;
        
        /// 默认构造，把 mRadian 设为 TReal<T>::ZERO
        explicit TRadian();
        /**
         * \brief 用给定弧度值构造
         * \param [in] radian : 直接写入 mRadian
         */
        explicit TRadian(T radian);
        // TRadian(const TDegree<T> &degree);
        /**
         * \brief 复制另一个弧度对象的 mRadian
         * \param [in] other : 源对象
         */
        TRadian(const TRadian &other);

        /**
         * \brief 用实数弧度覆盖 mRadian
         * \param [in] radian : 新的弧度值
         * \return *this
         */
        TRadian &operator =(T radian);
        /**
         * \brief 复制另一个弧度对象的 mRadian
         * \param [in] other : 源对象
         * \return *this
         */
        TRadian &operator =(const TRadian &other);
        // TRadian &operator =(const TDegree<T> &degree);

        /// 一元正号，返回 *this
        const TRadian &operator +() const;
        /// 一元负号，返回以 -mRadian 构造的 TRadian
        TRadian operator -() const;

        /**
         * \brief 比较两个 mRadian 是否相等
         * \param [in] other : 右侧弧度
         * \return mRadian == other.mRadian
         */
        bool operator ==(const TRadian &other) const;
        /**
         * \brief 比较两个 mRadian 是否不等
         * \param [in] other : 右侧弧度
         * \return mRadian != other.mRadian
         */
        bool operator !=(const TRadian &other) const;
        /**
         * \brief 比较 mRadian 是否小于另一弧度
         * \param [in] other : 右侧弧度
         * \return mRadian < other.mRadian
         */
        bool operator <(const TRadian &other) const;
        /**
         * \brief 比较 mRadian 是否小于等于另一弧度
         * \param [in] other : 右侧弧度
         * \return mRadian <= other.mRadian
         */
        bool operator <=(const TRadian &other) const;
        /**
         * \brief 比较 mRadian 是否大于另一弧度
         * \param [in] other : 右侧弧度
         * \return mRadian > other.mRadian
         */
        bool operator >(const TRadian &other) const;
        /**
         * \brief 比较 mRadian 是否大于等于另一弧度
         * \param [in] other : 右侧弧度
         * \return mRadian >= other.mRadian
         */
        bool operator >=(const TRadian &other) const;

        /**
         * \brief 弧度相加
         * \param [in] other : 右侧加数
         * \return 以 mRadian + other.mRadian 构造的 TRadian
         */
        TRadian operator +(const TRadian &other) const;
        /**
         * \brief 弧度相减
         * \param [in] other : 右侧减数
         * \return 以 mRadian - other.mRadian 构造的 TRadian
         */
        TRadian operator -(const TRadian &other) const;

        // TRadian operator +(const TDegree<T> &degree) const;
        // TRadian operator -(const TDegree<T> &degree) const;

        /**
         * \brief 把另一弧度累加到 mRadian
         * \param [in] other : 右侧加数，将其 mRadian 加到本对象
         * \return *this
         */
        TRadian &operator +=(const TRadian &other);
        /**
         * \brief 从 mRadian 减去另一弧度
         * \param [in] other : 右侧减数，本对象执行 mRadian -= other.mRadian
         * \return *this
         */
        TRadian &operator -=(const TRadian &other);

        // TRadian &operator +=(const TDegree<T> &degree);
        // TRadian &operator -=(const TDegree<T> &degree);

        /**
         * \brief 弧度乘以标量
         * \param [in] scalar : 乘数
         * \return 以 mRadian * scalar 构造的 TRadian
         */
        TRadian operator *(T scalar) const;
        /**
         * \brief 弧度除以标量
         * \param [in] scalar : 除数
         * \return scalar != TReal<T>::ZERO 时返回以 mRadian / scalar 构造的 TRadian；否则返回默认构造的 TRadian（mRadian 为 TReal<T>::ZERO）
         */
        TRadian operator /(T scalar) const;

        /**
         * \brief 把 mRadian 乘以标量
         * \param [in] scalar : 乘数，执行 mRadian *= scalar
         * \return *this
         */
        TRadian &operator *=(T scalar);
        /**
         * \brief 把 mRadian 除以标量
         * \param [in] scalar : 除数。等于 TReal<T>::ZERO 时把 mRadian 写成 TReal<T>::ZERO，否则执行 mRadian /= scalar
         * \return *this
         */
        TRadian &operator /=(T scalar);

        /**
         * \brief 把 mRadian 换成角度数值
         * \return TMath<T>::radiansToDegrees(mRadian)，即 mRadian * RADIANS_TO_DEGREES
         * \note 定义在 T3DMath.inl。RADIANS_TO_DEGREES 初始化为 T(180.0f / (4.0f * ::atan(1)))
         */
        TFUNCTION()
        T valueDegrees() const;
        
        /// 返回 mRadian
        TPROPERTY(RTTRFuncName="value", RTTRFuncType="getter", "Description"="A real value")
        T valueRadians() const;

    private:
        /**
         * \brief 把 mRadian 写成 radian
         * \param [in] radian : 新的弧度值
         */
        TPROPERTY(RTTRFuncName="value", RTTRFuncType="setter", "Description"="A real value")
        void setValue(T radian) { mRadian = radian; }
        
        T    mRadian;
    };

    #include "T3DRadian.inl"

    /**
     * \brief 标量左乘弧度
     * \tparam [in] T : 弧度数值类型，需支持乘法
     * \param [in] scalar : 左侧乘数
     * \param [in] radians : 右侧弧度，取其 valueRadians()
     * \return 以 scalar * radians.valueRadians() 构造的 TRadian<T>
     */
    template <typename T>
    inline TRadian<T> operator *(T scalar, const TRadian<T> &radians)
    {
        return TRadian<T>(scalar * radians.valueRadians());
    }
}


#endif  /*__T3D_RADIAN_H__*/