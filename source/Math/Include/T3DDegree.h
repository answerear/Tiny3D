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

#ifndef __T3D_DEGREE_H__
#define __T3D_DEGREE_H__


#include "T3DMathPrerequisites.h"
#include "T3DReal.h"


namespace Tiny3D
{
    // template <typename T> struct TRadian;
    
    /**
     * \brief 模板角度结构体，封装实数角度值并提供四则运算、比较及弧度转换能力
     * \tparam [in] T : 底层角度数值类型（通常为 float32_t / float64_t / fix32 / fix64）
     * \remarks 内部仅保存单个角度值成员 mDegree，运算与除零处理依赖 TReal<T> 与 TMath<T>。
     */
    TSTRUCT()
    template <typename T>
    struct TDegree
    {
        TRTTI_FRIEND

    public:
        /// 零度角常量，在 T3DDegree.inl 中以 0.0f 初始化
        static const TDegree kZero;
        
        /// 默认构造函数，将角度值 mDegree 初始化为 TReal<T>::ZERO
        explicit TDegree();

        /**
         * \brief 构造函数，用指定角度实数值初始化角度对象
         * \param [in] degree : 初始角度值，直接写入 mDegree
         */
        explicit TDegree(T degree);
        // 指定弧度对象的构造函数
        // TDegree(const TRadian<T> &radian);
        /**
         * \brief 拷贝构造函数，复制另一个角度对象的角度值
         * \param [in] other : 源角度对象，将其 mDegree 赋值给本对象
         */
        TDegree(const TDegree &other);

        /**
         * \brief 赋值运算符，用实数角度值覆盖当前角度值
         * \param [in] degree : 新的角度值，直接写入 mDegree
         * \return 返回当前对象的引用（*this）
         */
        TDegree &operator =(T degree);
        /**
         * \brief 拷贝赋值运算符，复制另一个角度对象的角度值
         * \param [in] other : 源角度对象，将其 mDegree 写入本对象
         * \return 返回当前对象的引用（*this）
         */
        TDegree &operator =(const TDegree &other);
        // 重载赋值操作符，从一个弧度对象赋值
        // TDegree &operator =(const TRadian<T> &radian);

        /// 一元正号运算符，原样返回当前角度对象的常引用（*this）
        const TDegree &operator +() const;
        /// 一元负号运算符，返回以 -mDegree 构造的新 TDegree 对象
        TDegree operator -() const;

        /**
         * \brief 相等比较运算符，直接比较两者的内部角度值 mDegree（无误差容限）
         * \param [in] other : 参与比较的右侧角度对象
         * \return mDegree == other.mDegree 时返回 true，否则返回 false
         */
        bool operator ==(const TDegree &other) const;
        /**
         * \brief 不等比较运算符，直接比较两者的内部角度值 mDegree（无误差容限）
         * \param [in] other : 参与比较的右侧角度对象
         * \return mDegree != other.mDegree 时返回 true，否则返回 false
         */
        bool operator !=(const TDegree &other) const;
        /**
         * \brief 小于比较运算符，直接比较两者的内部角度值 mDegree
         * \param [in] other : 参与比较的右侧角度对象
         * \return mDegree < other.mDegree 时返回 true，否则返回 false
         */
        bool operator <(const TDegree &other) const;
        /**
         * \brief 小于等于比较运算符，直接比较两者的内部角度值 mDegree
         * \param [in] other : 参与比较的右侧角度对象
         * \return mDegree <= other.mDegree 时返回 true，否则返回 false
         */
        bool operator <=(const TDegree &other) const;
        /**
         * \brief 大于比较运算符，直接比较两者的内部角度值 mDegree
         * \param [in] other : 参与比较的右侧角度对象
         * \return mDegree > other.mDegree 时返回 true，否则返回 false
         */
        bool operator >(const TDegree &other) const;
        /**
         * \brief 大于等于比较运算符，直接比较两者的内部角度值 mDegree
         * \param [in] other : 参与比较的右侧角度对象
         * \return mDegree >= other.mDegree 时返回 true，否则返回 false
         */
        bool operator >=(const TDegree &other) const;

        /**
         * \brief 角度加法运算符，计算当前角度与另一个角度的和
         * \param [in] other : 右侧角度加数
         * \return 返回以 mDegree + other.mDegree 构造的新 TDegree 对象
         */
        TDegree operator +(const TDegree &other) const;
        /**
         * \brief 角度减法运算符，计算当前角度减去另一个角度的差
         * \param [in] other : 右侧角度减数
         * \return 返回以 mDegree - other.mDegree 构造的新 TDegree 对象
         */
        TDegree operator -(const TDegree &other) const;

        // 重载加法操作符，跟另一个弧度对象相加
        // TDegree operator +(const TRadian<T> &radian) const;
        // 重载减法操作符，跟另一个弧度对象相减
        // TDegree operator -(const TRadian<T> &radian) const;

        /**
         * \brief 角度加法赋值运算符，将另一个角度值累加到当前角度
         * \param [in] other : 右侧角度加数，将其 mDegree 累加至本对象的 mDegree
         * \return 返回当前对象的引用（*this）
         */
        TDegree &operator +=(const TDegree &other);
        /**
         * \brief 角度减法赋值运算符，从当前角度减去另一个角度值
         * \param [in] other : 右侧角度减数，从本对象的 mDegree 中减去其 mDegree
         * \return 返回当前对象的引用（*this）
         */
        TDegree &operator -=(const TDegree &other);

        // 重载加法赋值操作符，跟另一个弧度对象相加
        // TDegree &operator +=(const TRadian<T> &radian);
        // 重载减法赋值操作符，跟另一个弧度对象相减
        // TDegree &operator -=(const TRadian<T> &radian);

        /**
         * \brief 角度标量右乘运算符，将角度值乘以标量
         * \param [in] scalar : 右侧标量乘数
         * \return 返回以 mDegree * scalar 构造的新 TDegree 对象
         */
        TDegree operator *(T scalar) const;
        /**
         * \brief 角度标量除法运算符，将角度值除以标量（含除零保护）
         * \param [in] scalar : 标量除数
         * \return scalar != TReal<T>::ZERO 时返回以 mDegree / scalar 构造的新 TDegree 对象；
         *         scalar == TReal<T>::ZERO 时返回默认构造的零角度对象（mDegree = TReal<T>::ZERO）
         */
        TDegree operator /(T scalar) const;

        /**
         * \brief 角度标量乘法赋值运算符，将当前角度值乘以标量
         * \param [in] scalar : 标量乘数
         * \return 返回当前对象的引用（*this）
         */
        TDegree &operator *=(T scalar);
        /**
         * \brief 角度标量除法赋值运算符，将当前角度值除以标量（含除零保护）
         * \param [in] scalar : 标量除数；若等于 TReal<T>::ZERO 则将 mDegree 置为 TReal<T>::ZERO
         * \return 返回当前对象的引用（*this）
         */
        TDegree &operator /=(T scalar);

        /// 返回内部存储的原始角度值 mDegree
        TPROPERTY(RTTRFuncName="value", RTTRFuncType="getter", "Description"="A real value")
        T valueDegrees() const;
        
        /**
         * \brief 将当前角度值转换为弧度值并返回
         * \return 返回通过 TMath<T>::degreesToRadians(mDegree) 计算得到的弧度值（mDegree * DEGREES_TO_RADIANS，其中 DEGREES_TO_RADIANS 为 π/180）
         * \note 该成员函数的定义位于 T3DMath.inl
         */
        TFUNCTION()
        T valueRadians() const;

    private:
        /**
         * \brief 设置内部角度值 mDegree（通过 TPROPERTY 注册为属性 setter）
         * \param [in] degree : 新的角度值，直接写入 mDegree
         */
        TPROPERTY(RTTRFuncName="value", RTTRFuncType="setter", "Description"="A real value")
        void setValue(T degree) { mDegree = degree; }
        
        /// 内部存储的原始角度值
        T    mDegree;
    };

    #include "T3DDegree.inl"

    /**
     * \brief 标量左乘角度运算符，计算标量与角度值的乘积
     * \tparam [in] T : 底层角度数值类型
     * \param [in] scalar : 左侧标量乘数
     * \param [in] degree : 右侧角度对象，通过 valueDegrees() 获取角度值参与乘法
     * \return 返回以 scalar * degree.valueDegrees() 构造的新 TDegree<T> 对象
     */
    template <typename T>
    inline TDegree<T> operator *(T scalar, const TDegree<T> &degree)
    {
        return TDegree<T>(scalar * degree.valueDegrees());
    }
}


#endif  /*__T3D_DEGREE_H__*/
