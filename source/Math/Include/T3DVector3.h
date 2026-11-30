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

#ifndef __T3D_VECTOR3_H__
#define __T3D_VECTOR3_H__


#include "T3DMathPrerequisites.h"
#include "T3DMath.h"
#include "T3DReal.h"


namespace Tiny3D
{
    /**
     * \brief 三分量向量，成员按 _x、_y、_z 顺序存放
     * \tparam [in] T : 分量标量。默认构造用 0.0 初始化，实现做四则运算，分量用 == 比较，与 TReal<T>::ZERO 比较，length 调用 TMath<T>::sqrt
     */
    TSTRUCT()
    template <typename T>
    struct TVector3
    {
        TRTTI_FRIEND

    public:
        /**
         * \brief 三个分量都初始化为 0.0
         */
        TVector3();
        /**
         * \brief 用三个参数初始化 _x、_y、_z
         * \param [in] x : 写入 _x
         * \param [in] y : 写入 _y
         * \param [in] z : 写入 _z
         */
        TVector3(T x, T y, T z);
        /**
         * \brief 拷贝 other 的三个分量
         * \param [in] other : 源向量
         */
        TVector3(const TVector3 &other);

        /**
         * \brief 返回 _x 的常量地址
         * \return &_x
         */
        operator const T *() const;
        /**
         * \brief 返回 _x 的可写地址
         * \return &_x，通过它写入会直接改分量
         */
        operator T *();

        /**
         * \brief 按下标返回分量副本
         * \param [in] i : 从 _x 起的偏移。T3D_DEBUG 下只断言 i < 3，不检查下界
         * \return *(&_x + i)
         * \note 非调试构建中 T3D_ASSERT 为空宏，仍返回该地址上的值
         */
        T operator [](int32_t i) const;
        /**
         * \brief 按下标返回分量引用
         * \param [in] i : 从 _x 起的偏移。T3D_DEBUG 下只断言 i < 3，不检查下界
         * \return *(&_x + i) 的引用，写入会直接改该分量
         * \note 非调试构建中 T3D_ASSERT 为空宏，仍返回该引用
         */
        T &operator [](int32_t i);

        /**
         * \brief 返回 x 分量的副本
         * \return _x
         */
        TPROPERTY(RTTRFuncName="x", RTTRFuncType="getter", "Description"="x component")
        T x() const;
        /**
         * \brief 返回 x 分量的引用
         * \return _x 的引用，写入会直接改该分量
         */
        T &x();

        /**
         * \brief 返回 y 分量的副本
         * \return _y
         */
        TPROPERTY(RTTRFuncName="y", RTTRFuncType="getter", "Description"="y component")
        T y() const;
        /**
         * \brief 返回 y 分量的引用
         * \return _y 的引用，写入会直接改该分量
         */
        T &y();

        /**
         * \brief 返回 z 分量的副本
         * \return _z
         */
        TPROPERTY(RTTRFuncName="z", RTTRFuncType="getter", "Description"="z component")
        T z() const;
        /**
         * \brief 返回 z 分量的引用
         * \return _z 的引用，写入会直接改该分量
         */
        T &z();

        /**
         * \brief 把 other 的三个分量写入本向量
         * \param [in] other : 源向量
         * \return *this
         */
        TVector3 &operator =(const TVector3 &other);

        /**
         * \brief 三个分量分别用 == 比较
         * \param [in] other : 比较对象
         * \return _x == other._x 且 _y == other._y 且 _z == other._z
         */
        bool operator ==(const TVector3 &other) const;
        /**
         * \brief 任一对应分量用 != 比较为真则为真
         * \param [in] other : 比较对象
         * \return _x != other._x 或 _y != other._y 或 _z != other._z
         */
        bool operator !=(const TVector3 &other) const;
        /**
         * \brief 按 memcmp 的结果判断本向量是否更小
         * \param [in] other : 比较对象
         * \return compareArrays(other) < 0
         */
        bool operator <(const TVector3 &other) const;
        /**
         * \brief 按 memcmp 的结果判断本向量是否更小或内存相同
         * \param [in] other : 比较对象
         * \return compareArrays(other) <= 0
         */
        bool operator <=(const TVector3 &other) const;
        /**
         * \brief 按 memcmp 的结果判断本向量是否更大
         * \param [in] other : 比较对象
         * \return compareArrays(other) > 0
         */
        bool operator >(const TVector3 &other) const;
        /**
         * \brief 按 memcmp 的结果判断本向量是否更大或内存相同
         * \param [in] other : 比较对象
         * \return compareArrays(other) >= 0
         */
        bool operator >=(const TVector3 &other) const;

        /**
         * \brief 返回对应分量相加的新向量
         * \param [in] other : 加数向量
         * \return (_x + other._x, _y + other._y, _z + other._z)，两个操作数保持不变
         */
        TVector3 operator +(const TVector3 &other) const;
        /**
         * \brief 返回对应分量相减的新向量
         * \param [in] other : 减数向量
         * \return (_x - other._x, _y - other._y, _z - other._z)，两个操作数保持不变
         */
        TVector3 operator -(const TVector3 &other) const;
        /**
         * \brief 返回每个分量乘以 scalar 的新向量
         * \param [in] scalar : 乘数。不与 TReal<T>::ZERO 比较
         * \return (scalar * _x, scalar * _y, scalar * _z)，本向量保持不变
         */
        TVector3 operator *(T scalar) const;
        /**
         * \brief scalar 非零时返回逐分量相除的新向量，为零时返回零向量
         * \param [in] scalar : 除数，与 TReal<T>::ZERO 做精确比较
         * \return scalar != TReal<T>::ZERO 时三个分量分别除以 scalar；否则返回默认构造的向量，三个分量为 0.0。本向量保持不变
         */
        TVector3 operator /(T scalar) const;
        /**
         * \brief 返回对应分量相乘的新向量
         * \param [in] other : 乘数向量
         * \return (_x * other._x, _y * other._y, _z * other._z)，两个操作数保持不变
         */
        TVector3 operator *(const TVector3 &other) const;

        /**
         * \brief 返回三个分量各自取负的新向量
         * \return (-_x, -_y, -_z)，本向量保持不变
         */
        TVector3 operator -() const;
        /**
         * \brief 把 other 的对应分量加到本向量上
         * \param [in] other : 加数向量
         * \return *this
         */
        TVector3 &operator +=(const TVector3 &other);
        /**
         * \brief 从本向量的对应分量减去 other
         * \param [in] other : 减数向量
         * \return *this
         */
        TVector3 &operator -=(const TVector3 &other);
        /**
         * \brief 三个分量就地乘以 fScalar
         * \param [in] fScalar : 乘数。不与 TReal<T>::ZERO 比较
         * \return *this
         */
        TVector3 &operator *=(T fScalar);
        /**
         * \brief 三个分量就地乘以 rkV 的对应分量
         * \param [in] rkV : 乘数向量
         * \return *this
         */
        TVector3 &operator *=(const TVector3 &rkV);
        /**
         * \brief scalar 非零时就地相除，为零时把三个分量写成零
         * \param [in] scalar : 除数，与 TReal<T>::ZERO 做精确比较
         * \return scalar != TReal<T>::ZERO 时三个分量已除以 scalar；否则三个分量已写成 TReal<T>::ZERO。始终返回 *this
         */
        TVector3 &operator /=(T scalar);

        /**
         * \brief 返回三个分量平方和的平方根
         * \return TMath<T>::sqrt(_x * _x + _y * _y + _z * _z)
         */
        TFUNCTION("Description"="The length of the vector.")
        T length() const;
        /**
         * \brief 返回三个分量的平方和
         * \return _x * _x + _y * _y + _z * _z，不调用 sqrt
         */
        TFUNCTION("Description"="The squared length of vector.")
        T length2() const;

        /**
         * \brief 返回本向量到 other 的距离
         * \param [in] other : 另一个向量，保持不变
         * \return (*this - other).length()，本向量保持不变
         */
        TFUNCTION("Description"="Calculate the distance between two vector.")
        T distance(const TVector3 &other) const;
        /**
         * \brief 返回本向量到 other 的距离平方
         * \param [in] other : 另一个向量，保持不变
         * \return (*this - other).length2()，本向量保持不变
         */
        TFUNCTION("Description"="Calculate the squared distance between two vector.")
        T distance2(const TVector3 &other) const;

        /**
         * \brief 返回对应分量乘积之和
         * \param [in] other : 另一个向量，保持不变
         * \return _x * other._x + _y * other._y + _z * other._z，本向量保持不变
         */
        TFUNCTION("Description"="Calculate dot product.")
        T dot(const TVector3 &other) const;

        /**
         * \brief 返回叉积新向量
         * \param [in] other : 右侧向量，保持不变
         * \return (_y * other._z - _z * other._y, _z * other._x - _x * other._z, _x * other._y - _y * other._x)，本向量保持不变
         */
        TFUNCTION("Description"="Calculate cross product.")
        TVector3 cross(const TVector3 &other) const;

        /**
         * \brief 按长度就地缩放；长度不大于零时把三个分量写成零
         * \return length() 大于 TReal<T>::ZERO 时返回该长度，且三个分量已按该长度缩放；否则三个分量写成 TReal<T>::ZERO，返回 TReal<T>::ZERO
         * \remarks 标量实现在长度大于零时各分量除以该长度。float32_t 在 T3D_SIMD_SSE 或 T3D_SIMD_NEON 下改为各分量乘以 1.0f / len。两条路径的分支相同
         */
        TFUNCTION("Description"="Normalize the vector")
        T normalize();

        /**
         * \brief 把 t 限制到 [0, 1] 后，将本向量写成 start 到 end 的插值
         * \param [in] start : 起点，保持不变
         * \param [in] end : 终点，保持不变
         * \param [in] t : 插值系数，按值传入。小于 0.0f 时改用 0.0f，大于 1.0f 时改用 1.0f
         * \return *this，已写成 start * (1.0f - t) + end * t
         */
        TVector3 &lerp(const TVector3 &start, const TVector3 &end, T t);

        /**
         * \brief 把三个分量格式化成字符串
         * \return "("、_x、", "、_y、", "、_z、")" 依次拼成的字符串
         */
        String getDebugString() const;
        
        /**
         * \brief 三个分量都是 0 的常量
         * \note 定义为 TVector3(0.0, 0.0, 0.0)
         */
        static const TVector3 ZERO;
        /**
         * \brief 三个分量都是 1 的常量
         * \note 定义为 TVector3(1.0, 1.0, 1.0)
         */
        static const TVector3 UNIT_SCALE;
        /**
         * \brief x 为 1、y 与 z 为 0 的常量
         * \note 定义为 TVector3(1.0, 0.0, 0.0)
         */
        static const TVector3 UNIT_X;
        /**
         * \brief y 为 1、x 与 z 为 0 的常量
         * \note 定义为 TVector3(0.0, 1.0, 0.0)
         */
        static const TVector3 UNIT_Y;
        /**
         * \brief z 为 1、x 与 y 为 0 的常量
         * \note 定义为 TVector3(0.0, 0.0, 1.0)
         */
        static const TVector3 UNIT_Z;
        /**
         * \brief x 为 -1、y 与 z 为 0 的常量
         * \note 定义为 TVector3(-1.0, 0.0, 0.0)
         */
        static const TVector3 NEGATIVE_UNIT_X;
        /**
         * \brief y 为 -1、x 与 z 为 0 的常量
         * \note 定义为 TVector3(0.0, -1.0, 0.0)
         */
        static const TVector3 NEGATIVE_UNIT_Y;
        /**
         * \brief z 为 -1、x 与 y 为 0 的常量
         * \note 定义为 TVector3(0.0, 0.0, -1.0)
         */
        static const TVector3 NEGATIVE_UNIT_Z;
        /**
         * \brief 常量为 (1, 0, 0)
         * \note 定义为 TVector3(1.0f, 0.0f, 0.0f)
         */
        static const TVector3 RIGHT;
        /**
         * \brief 常量为 (0, 1, 0)
         * \note 定义为 TVector3(0.0f, 1.0f, 0.0f)
         */
        static const TVector3 UP;
        /**
         * \brief 常量为 (0, 0, 1)
         * \note 定义为 TVector3(0.0, 0.0, 1.0)
         */
        static const TVector3 FORWARD;

    private:
        /**
         * \brief 用 memcmp 比较从 _x 起的 3 * sizeof(T) 个字节
         * \param [in] other : 被比较的向量
         * \return memcmp(&_x, &other._x, 3 * sizeof(T)) 的返回值
         */
        int32_t compareArrays(const TVector3 &other) const;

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
         * \brief 把 _z 设为 z
         * \param [in] z : 写入 _z
         */
        TPROPERTY(RTTRFuncName="z", RTTRFuncType="setter", "Description"="z component")
        void setZ(T z) { _z = z; }
        
    private:
        T    _x;
        T    _y;
        T    _z;
    };

    /**
     * \brief 标量左乘向量，用三个分量分别乘以 scalar 构造新向量
     * \tparam [in] T : 向量分量的标量类型
     * \param [in] scalar : 左乘标量。不与 TReal<T>::ZERO 比较
     * \param [in] rkV : 右乘向量，通过 x()、y()、z() 读取，保持不变
     * \return TVector3<T>(scalar * rkV.x(), scalar * rkV.y(), scalar * rkV.z())
     */
    template <typename T>
    TVector3<T> operator *(T scalar, const TVector3<T> &rkV);
}


#include "T3DVector3.inl"


#endif  /*__T3D_VECTOR3_H__*/
