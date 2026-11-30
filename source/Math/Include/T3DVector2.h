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

#ifndef __T3D_VECTOR_2_H__
#define __T3D_VECTOR_2_H__


#include "T3DMathPrerequisites.h"
#include "T3DMath.h"


namespace Tiny3D
{
    /**
     * \brief 由连续存放的 x、y 两个标量分量构成的二维向量
     * \tparam [in] T : 分量类型，实现中与 TMath、TReal 以及算术运算一起使用
     */
    TSTRUCT()
    template <typename T>
    struct TVector2
    {
        TRTTI_FRIEND

    public:
        /**
         * \brief 将 x、y 都设为 0.0
         */
        TVector2();

        /**
         * \brief 用给定分量构造
         * \param [in] x : x 分量
         * \param [in] y : y 分量
         */
        TVector2(T x, T y);

        /**
         * \brief 拷贝另一向量的 x、y
         * \param [in] other : 源向量
         */
        TVector2(const TVector2 &other);

        /**
         * \brief 返回 x 分量的常量地址；y 与之相邻，可当作长度为 2 的只读数组
         * \return 指向 _x 的常量指针
         */
        operator const T *() const;

        /**
         * \brief 返回 x 分量的可写地址；y 与之相邻，可当作长度为 2 的可写数组
         * \return 指向 _x 的指针
         */
        operator T *();

        /**
         * \brief 按下标读取分量，0 为 x，1 为 y
         * \param [in] i : 分量下标
         * \return *(&_x + i)
         * \note i >= 2 时触发 T3D_ASSERT。实现只判断 i < 2，不检查负下标。
         */
        T operator [](int32_t i) const;

        /**
         * \brief 按下标返回可写分量，0 为 x，1 为 y
         * \param [in] i : 分量下标
         * \return *(&_x + i) 的引用
         * \note i >= 2 时触发 T3D_ASSERT。实现只判断 i < 2，不检查负下标。
         */
        T &operator [](int32_t i);

        /// 返回 x 分量的副本
        TPROPERTY(RTTRFuncName="x", RTTRFuncType="getter", "Description"="x component")
        T x() const;
        /// 返回 x 分量的可写引用
        T &x();

        /// 返回 y 分量的副本
        TPROPERTY(RTTRFuncName="y", RTTRFuncType="getter", "Description"="y component")
        T y() const;
        /// 返回 y 分量的可写引用
        T &y();

        /**
         * \brief 用另一向量的 x、y 覆盖自身
         * \param [in] other : 源向量
         * \return 自身引用
         */
        TVector2 &operator =(const TVector2 &other);

        /**
         * \brief 判断两个分量是否分别相等
         * \param [in] other : 比较对象
         * \return _x == other._x 且 _y == other._y 时返回 true
         */
        bool operator ==(const TVector2 &other) const;

        /**
         * \brief 判断是否至少有一个分量不等
         * \param [in] other : 比较对象
         * \return _x != other._x 或 _y != other._y 时返回 true
         */
        bool operator !=(const TVector2 &other) const;

        /**
         * \brief 按内存字节序判断是否小于另一向量
         * \param [in] other : 比较对象
         * \return compareArrays 的结果小于 0 时返回 true
         * \note 从 _x 起对 2 * sizeof(T) 字节做 memcmp。operator== 另按分量相等判断。
         */
        bool operator <(const TVector2 &other) const;

        /**
         * \brief 按内存字节序判断是否小于等于另一向量
         * \param [in] other : 比较对象
         * \return compareArrays 的结果小于等于 0 时返回 true
         * \note 比较规则与 operator< 相同。
         */
        bool operator <=(const TVector2 &other) const;

        /**
         * \brief 按内存字节序判断是否大于另一向量
         * \param [in] other : 比较对象
         * \return compareArrays 的结果大于 0 时返回 true
         * \note 比较规则与 operator< 相同。
         */
        bool operator >(const TVector2 &other) const;

        /**
         * \brief 按内存字节序判断是否大于等于另一向量
         * \param [in] other : 比较对象
         * \return compareArrays 的结果大于等于 0 时返回 true
         * \note 比较规则与 operator< 相同。
         */
        bool operator >=(const TVector2 &other) const;

        /**
         * \brief 返回分量相加的新向量，不修改自身
         * \param [in] other : 加数
         * \return (_x + other._x, _y + other._y)
         */
        TVector2 operator +(const TVector2 &other) const;

        /**
         * \brief 返回分量相减的新向量，不修改自身
         * \param [in] other : 减数
         * \return (_x - other._x, _y - other._y)
         */
        TVector2 operator -(const TVector2 &other) const;

        /**
         * \brief 返回各分量乘以标量的新向量，不修改自身
         * \param [in] scalar : 标量
         * \return (scalar * _x, scalar * _y)
         */
        TVector2 operator *(T scalar) const;

        /**
         * \brief 返回各分量除以标量的新向量；标量为 0 时返回 (0, 0)，不修改自身
         * \param [in] scalar : 除数
         * \return scalar 不等于 TReal<T>::ZERO 时为 (_x / scalar, _y / scalar)；否则为默认构造的向量（x、y 均为 0）
         */
        TVector2 operator /(T scalar) const;

        /**
         * \brief 返回对应分量相乘的新向量，不修改自身
         * \param [in] other : 另一个向量
         * \return (_x * other._x, _y * other._y)
         */
        TVector2 operator *(const TVector2 &other) const;

        /**
         * \brief 返回各分量取相反数的新向量，不修改自身
         * \return (-_x, -_y)
         */
        TVector2 operator -() const;

        /**
         * \brief 把另一向量的分量加到自身
         * \param [in] other : 加数
         * \return 自身引用
         */
        TVector2 &operator +=(const TVector2 &other);

        /**
         * \brief 从自身减去另一向量的分量
         * \param [in] other : 减数
         * \return 自身引用
         */
        TVector2 &operator -=(const TVector2 &other);

        /**
         * \brief 将自身各分量乘以标量
         * \param [in] scalar : 标量
         * \return 自身引用
         */
        TVector2 &operator *=(T scalar);

        /**
         * \brief 将自身各分量乘以另一向量的对应分量
         * \param [in] other : 另一个向量
         * \return 自身引用
         */
        TVector2 &operator *=(const TVector2 &other);

        /**
         * \brief 将自身各分量除以标量；标量为 0 时把两个分量都写成 0
         * \param [in] fScalar : 除数
         * \return 自身引用。fScalar 不等于 TReal<T>::ZERO 时执行除法，否则 _x 与 _y 都设为 TReal<T>::ZERO
         */
        TVector2 &operator /=(T fScalar);

        /**
         * \brief 返回欧氏长度 sqrt(x * x + y * y)，不修改自身
         * \return 分量平方和的平方根
         */
        TFUNCTION("Description"="The length of the vector.")
        T length() const;

        /**
         * \brief 返回长度平方 x * x + y * y，不修改自身
         * \return 分量平方和
         */
        TFUNCTION("Description"="The squared length of vector.")
        T length2() const;

        /**
         * \brief 返回到另一向量的欧氏距离，不修改自身
         * \param [in] other : 另一向量
         * \return (*this - other).length()
         */
        TFUNCTION("Description"="Calculate the distance between two vector.")
        T distance(const TVector2 &other) const;

        /**
         * \brief 返回到另一向量的距离平方，不修改自身
         * \param [in] other : 另一向量
         * \return (*this - other).length2()
         */
        TFUNCTION("Description"="Calculate the squared distance between two vector.")
        T distance2(const TVector2 &other) const;

        /**
         * \brief 返回点积 x1 * x2 + y1 * y2，不要求单位向量，不修改自身
         * \param [in] other : 另一向量
         * \return _x * other._x + _y * other._y
         */
        TFUNCTION("Description"="Calculate dot product.")
        T dot(const TVector2 &other) const;

        /**
         * \brief 返回二维叉积标量 x1 * y2 - y1 * x2，不要求单位向量，不修改自身
         * \param [in] other : 另一向量
         * \return _x * other._y - _y * other._x
         */
        TFUNCTION("Description"="Calculate cross product.")
        T cross(const TVector2 &other) const;

        /**
         * \brief 就地归一化：长度大于 0 时各分量除以长度，否则把两个分量写成 0
         * \return 归一化前的长度；长度不大于 TReal<T>::ZERO 时返回 TReal<T>::ZERO，并把 _x、_y 设为 TReal<T>::ZERO
         */
        TFUNCTION("Description"="Normalize the vector")
        T normalize();

        /**
         * \brief 返回 y 分量取反的新向量，不修改自身
         * \return (_x, -_y)
         */
        TFUNCTION("Description"="Calculate the perpendicular vector (y,-x).")
        TVector2 perp() const;

        /**
         * \brief 拼出 "(x, y)" 形式的调试字符串
         * \return 由 "("、_x、", "、_y、")" 组成的 String
         */
        String getDebugString() const;

        /// 常量 (0, 0)，定义为 TVector2(0.0, 0.0)
        static const TVector2 ZERO;
        /// 常量 (1, 0)，定义为 TVector2(1.0, 0.0)
        static const TVector2 UNIT_X;
        /// 常量 (0, 1)，定义为 TVector2(0.0, 1.0)
        static const TVector2 UNIT_Y;
        /// 常量 (-1, 0)，定义为 TVector2(-1.0, 0.0)
        static const TVector2 NEGATIVE_UNIT_X;
        /// 常量 (0, -1)，定义为 TVector2(0.0, -1.0)
        static const TVector2 NEGATIVE_UNIT_Y;

    private:
        /**
         * \brief 从 _x 起对连续 2 * sizeof(T) 字节做 memcmp
         * \param [in] other : 比较对象
         * \return memcmp 的返回值，小于 0、等于 0 或大于 0
         */
        int32_t compareArrays(const TVector2 &other) const;

        /// 把 _x 写成给定值
        TPROPERTY(RTTRFuncName="x", RTTRFuncType="setter", "Description"="x component")
        void setX(T x) { _x = x; }

        /// 把 _y 写成给定值
        TPROPERTY(RTTRFuncName="y", RTTRFuncType="setter", "Description"="y component")
        void setY(T y) { _y = y; }
        
    private:
        T _x;    ///< x 分量
        T _y;    ///< y 分量
    };
}


#include "T3DVector2.inl"


#endif  /*__T3D_VECTOR_2_H__*/
