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

#ifndef __T3D_VECTOR4_H__
#define __T3D_VECTOR4_H__


#include "T3DMathPrerequisites.h"
#include "T3DMath.h"
#include "T3DVector3.h"


namespace Tiny3D
{
    /**
     * \brief 四个标量分量的向量，按 _x、_y、_z、_w 连续存放，_x 带 alignas(16)
     * \tparam [in] T : 分量标量。默认构造写成 0.0；operator/、operator/= 与 normalize 和 TReal<T>::ZERO 比较；length 调用 TMath<T>::sqrt
     */
    TSTRUCT()
    template <typename T>
    struct TVector4
    {
        TRTTI_FRIEND

    public:
        /**
         * \brief 四个分量都初始化为 0.0
         */
        TVector4();
        /**
         * \brief 用四个标量分别写入 _x、_y、_z、_w
         * \param [in] x : 写入 _x
         * \param [in] y : 写入 _y
         * \param [in] z : 写入 _z
         * \param [in] w : 写入 _w
         */
        TVector4(T x, T y, T z, T w);
        /**
         * \brief 从三维向量拷贝 x、y、z，w 由参数写入
         * \param [in] v : 读取 v.x()、v.y()、v.z()
         * \param [in] w : 写入 _w
         */
        TVector4(const TVector3<T> &v, T w);
        /**
         * \brief 拷贝 other 的 _x、_y、_z、_w
         * \param [in] other : 源向量
         */
        TVector4(const TVector4 &other);

        /**
         * \brief 返回指向 _x 的常量指针
         * \return &_x。其后连续存放 _y、_z、_w
         */
        operator const T *() const;
        /**
         * \brief 返回指向 _x 的可写指针
         * \return &_x。通过它写入会直接改四个分量
         */
        operator T *();

        /**
         * \brief 按下标读取分量的副本
         * \param [in] i : 下标。T3D_DEBUG 下断言 i < 4，不检查 i >= 0
         * \return *(&_x + i)
         * \note 非调试构建中 T3D_ASSERT 为空宏，仍按 &_x + i 读取
         */
        T operator [](int32_t i) const;
        /**
         * \brief 按下标返回分量的可写引用
         * \param [in] i : 下标。T3D_DEBUG 下断言 i < 4，不检查 i >= 0
         * \return *(&_x + i) 的引用
         * \note 非调试构建中 T3D_ASSERT 为空宏，仍返回该地址上的引用
         */
        T &operator [](int32_t i);

        /**
         * \brief 返回 x 分量
         * \return _x
         */
        TPROPERTY(RTTRFuncName="x", RTTRFuncType="getter", "Description"="x component")
        T x() const;
        /**
         * \brief 返回 x 分量的可写引用
         * \return _x 的引用，写入会直接改向量
         */
        T &x();

        /**
         * \brief 返回 y 分量
         * \return _y
         */
        TPROPERTY(RTTRFuncName="y", RTTRFuncType="getter", "Description"="y component")
        T y() const;
        /**
         * \brief 返回 y 分量的可写引用
         * \return _y 的引用，写入会直接改向量
         */
        T &y();

        /**
         * \brief 返回 z 分量
         * \return _z
         */
        TPROPERTY(RTTRFuncName="z", RTTRFuncType="getter", "Description"="z component")
        T z() const;
        /**
         * \brief 返回 z 分量的可写引用
         * \return _z 的引用，写入会直接改向量
         */
        T &z();

        /**
         * \brief 返回 w 分量
         * \return _w
         */
        TPROPERTY(RTTRFuncName="w", RTTRFuncType="getter", "Description"="w component")
        T w() const;
        /**
         * \brief 返回 w 分量的可写引用
         * \return _w 的引用，写入会直接改向量
         */
        T &w();

        /**
         * \brief 把 other 的四个分量写入本向量
         * \param [in] other : 源向量
         * \return *this
         */
        TVector4 &operator =(const TVector4 &other);

        /**
         * \brief 四个分量分别用 == 比较
         * \param [in] other : 比较对象
         * \return _x、_y、_z、_w 全部与 other 对应分量相等时为 true
         */
        bool operator ==(const TVector4 &other) const;
        /**
         * \brief 四个分量分别用 != 比较
         * \param [in] other : 比较对象
         * \return 任一对应分量 != 时为 true
         */
        bool operator !=(const TVector4 &other) const;

        /**
         * \brief 返回四个分量分别相加的新向量
         * \param [in] other : 加数，使用其 _x、_y、_z、_w
         * \return TVector4(_x + other._x, _y + other._y, _z + other._z, _w + other._w)。两个操作数保持不变
         */
        TVector4 operator +(const TVector4 &other) const;
        /**
         * \brief 返回四个分量分别相减的新向量
         * \param [in] other : 减数，使用其四个分量
         * \return TVector4(_x - other._x, _y - other._y, _z - other._z, _w - other._w)。两个操作数保持不变
         */
        TVector4 operator -(const TVector4 &other) const;
        /**
         * \brief 返回四个分量分别乘以 scalar 的新向量
         * \param [in] scalar : 乘数。不与 TReal<T>::ZERO 比较
         * \return TVector4(scalar * _x, scalar * _y, scalar * _z, scalar * _w)。本向量保持不变
         */
        TVector4 operator *(T scalar) const;
        /**
         * \brief scalar 不等于 TReal<T>::ZERO 时返回逐分量相除的新向量，否则返回默认构造的向量
         * \param [in] scalar : 除数，与 TReal<T>::ZERO 做精确比较
         * \return scalar != TReal<T>::ZERO 时四个分量分别除以 scalar；否则结果保持默认构造，四个分量为 0.0。本向量保持不变
         */
        TVector4 operator /(T scalar) const;

        /**
         * \brief 返回四个分量各自取负的新向量
         * \return TVector4(-_x, -_y, -_z, -_w)。本向量保持不变
         */
        TVector4 operator -() const;

        /**
         * \brief 把 other 的四个分量加到本向量上
         * \param [in] other : 加数
         * \return *this
         */
        TVector4 &operator +=(const TVector4 &other);
        /**
         * \brief 从本向量的四个分量减去 other
         * \param [in] other : 减数
         * \return *this
         */
        TVector4 &operator -=(const TVector4 &other);
        /**
         * \brief 四个分量就地乘以 scalar
         * \param [in] scalar : 乘数。不与 TReal<T>::ZERO 比较
         * \return *this
         */
        TVector4 &operator *=(T scalar);
        /**
         * \brief scalar 不等于 TReal<T>::ZERO 时四个分量就地相除，否则写成 TReal<T>::ZERO
         * \param [in] scalar : 除数，与 TReal<T>::ZERO 做精确比较
         * \return 始终返回 *this
         */
        TVector4 &operator /=(T scalar);

        /**
         * \brief 返回四个分量平方和的平方根
         * \return TMath<T>::sqrt(_x * _x + _y * _y + _z * _z + _w * _w)
         */
        TFUNCTION("Description"="The length of the vector.")
        T length() const;
        /**
         * \brief 返回四个分量的平方和
         * \return _x * _x + _y * _y + _z * _z + _w * _w
         */
        TFUNCTION("Description"="The squared length of vector.")
        T length2() const;

        /**
         * \brief 返回与 other 相减后的 length()
         * \param [in] other : 减数，四个分量都参与
         * \return (*this - other).length()
         */
        TFUNCTION("Description"="Calculate the distance between two vector.")
        T distance(const TVector4 &other) const;
        /**
         * \brief 返回与 other 相减后的 length2()
         * \param [in] other : 减数，四个分量都参与
         * \return (*this - other).length2()
         */
        TFUNCTION("Description"="Calculate the squared distance between two vector.")
        T distance2(const TVector4 &other) const;

        /**
         * \brief 返回四个对应分量乘积之和
         * \param [in] other : 另一个向量，四个分量都参与
         * \return _x * other._x + _y * other._y + _z * other._z + _w * other._w
         */
        TFUNCTION("Description"="Calculate dot product.")
        T dot(const TVector4 &other) const;

        /**
         * \brief 按四分量公式返回新向量
         * \param [in] other : 右侧向量，四个分量都参与
         * \return (_y * other._z - _z * other._y, _z * other._w - _w * other._z, _w * other._x - _x * other._w, _x * other._y - _y * other._x)。两个操作数保持不变
         */
        TFUNCTION("Description"="Calculate cross product.")
        TVector4 cross(const TVector4 &other) const;

        /**
         * \brief length() 大于 TReal<T>::ZERO 时四个分量就地除以该长度，否则写成 TReal<T>::ZERO
         * \return length() 大于 TReal<T>::ZERO 时返回归一化前的长度；否则返回 TReal<T>::ZERO
         * \remarks float32_t 在 T3D_SIMD_SSE 或 T3D_SIMD_NEON 下，长度大于零时改为各分量乘以 1/len。长度不大于零时仍把四个分量置零并返回 TReal<float32_t>::ZERO
         */
        TFUNCTION("Description"="Normalize the vector")
        T normalize();

        /**
         * \brief 把四个分量格式化成字符串
         * \return std::stringstream 拼出的 "("、_x、", "、_y、", "、_z、", "、_w、")"
         */
        String getDebugString() const;

        /**
         * \brief 四个分量都是 0.0 的常量
         * \note 定义为 TVector4(0.0, 0.0, 0.0, 0.0)，走四参数构造
         */
        static const TVector4 ZERO;

    private:
        /**
         * \brief 把 _x 设为 x
         * \param [in] x : 写入 _x
         */
        TPROPERTY(RTTRFuncName="x", RTTRFuncType="setter", "Description"="x component")
        void setX(T x) { _x = x; }

        /**
         * \brief 把 _y 设为 y
         * \param [in] y : 写入 _y
         */
        TPROPERTY(RTTRFuncName="y", RTTRFuncType="setter", "Description"="y component")
        void setY(T y) { _y = y; }

        /**
         * \brief 把参数赋给 _y
         * \param [in] z : 赋给 _y 的值
         * \remarks 函数体是 _y = z
         */
        TPROPERTY(RTTRFuncName="z", RTTRFuncType="setter", "Description"="z component")
        void setZ(T z) { _y = z; }

        /**
         * \brief 把 _w 设为 w
         * \param [in] w : 写入 _w
         */
        TPROPERTY(RTTRFuncName="w", RTTRFuncType="setter", "Description"="w component")
        void setW(T w) { _w = w; }
        
        alignas(16) T    _x;
        T    _y;
        T    _z;
        T    _w;
    };
}


#include "T3DVector4.inl"


#endif  /*__T3D_VECTOR4_H__*/
