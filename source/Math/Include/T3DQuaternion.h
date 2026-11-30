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

#ifndef __T3D_QUATERNION_H__
#define __T3D_QUATERNION_H__


#include "T3DMathPrerequisites.h"
#include "T3DMath.h"
#include "T3DMatrix3.h"


namespace Tiny3D
{
    /**
     * \brief 按内存顺序 w、x、y、z 存储的四元数
     * \tparam [in] T : 分量标量类型，实现中配合 TMath、TReal、TVector3、TMatrix3 与 TRadian 使用
     * \remarks 两个四元数相乘使用 Hamilton 积。_w 带 alignas(16)，随后连续存放 _x、_y、_z
     */
    TSTRUCT()
    template <typename T>
    struct TQuaternion
    {
        TRTTI_FRIEND

    public:
        /**
         * \brief 默认构造为单位四元数，w = 1，x = y = z = 0
         */
        TQuaternion();
        /**
         * \brief 拷贝 other 的 w、x、y、z
         * \param [in] other : 源四元数
         */
        TQuaternion(const TQuaternion &other);
        /**
         * \brief 按给定的 w、x、y、z 构造，不单位化
         * \param [in] w : 实部
         * \param [in] x : 虚部 x
         * \param [in] y : 虚部 y
         * \param [in] z : 虚部 z
         */
        TQuaternion(T w, T x, T y, T z);
        /**
         * \brief 调用 fromRotationMatrix(rkRot)
         * \param [in] rkRot : 源矩阵。不检查是否正交或为单位旋转
         */
        TQuaternion(const TMatrix3<T> &rkRot);
        /**
         * \brief 调用 fromAngleAxis(rkAngle, rkAxis)
         * \param [in] rkAngle : 旋转弧度
         * \param [in] rkAxis : 旋转轴。不单位化，零轴也不另作失败
         */
        TQuaternion(const TRadian<T> &rkAngle, const TVector3<T> &rkAxis);
        /**
         * \brief 调用 fromAxis(rkXAxis, rkYAxis, rkZAxis)
         * \param [in] rkXAxis : 写入矩阵第 0 列
         * \param [in] rkYAxis : 写入矩阵第 1 列
         * \param [in] rkZAxis : 写入矩阵第 2 列
         */
        TQuaternion(
            const TVector3<T> &rkXAxis, 
            const TVector3<T> &rkYAxis, 
            const TVector3<T> &rkZAxis);
        /**
         * \brief 调用 fromAxis(akAxis)，读取 akAxis[0]、akAxis[1]、akAxis[2]
         * \param [in] akAxis : 三轴数组首地址。不检查空指针
         */
        TQuaternion(const TVector3<T> *akAxis);
        /**
         * \brief 用数组前四个元素构造，依次为 w、x、y、z，不单位化
         * \param [in] values : 至少四个元素的数组。不检查空指针
         */
        TQuaternion(T *values);

        /**
         * \brief 返回指向 _w 的只读指针，顺序为 w、x、y、z
         * \return &_w
         */
        operator const T *() const;
        /**
         * \brief 返回指向 _w 的可写指针，顺序为 w、x、y、z
         * \return &_w。通过它写入会直接改分量
         */
        operator T *();

        /**
         * \brief 按下标返回分量副本
         * \param [in] i : 从 _w 起的偏移。0 为 w，1 为 x，2 为 y，3 为 z。T3D_DEBUG 下断言 0 <= i < 4
         * \return *(&_w + i)
         * \note 非调试构建中 T3D_ASSERT 为空宏，仍返回该地址上的值
         */
        T operator [](int32_t i) const;
        /**
         * \brief 按下标返回分量的可写引用
         * \param [in] i : 从 _w 起的偏移。0 为 w，1 为 x，2 为 y，3 为 z。T3D_DEBUG 下断言 0 <= i < 4
         * \return *(&_w + i) 的引用，写入会直接改该分量
         * \note 非调试构建中 T3D_ASSERT 为空宏，仍返回该引用
         */
        T &operator [](int32_t i);

        /**
         * \brief 返回 x 分量的副本
         * \return _x
         */
        TPROPERTY(RTTRFuncName="x", RTTRFuncType="getter")
        T x() const;
        /**
         * \brief 返回 x 分量的可写引用
         * \return _x 的引用，写入会直接改四元数
         */
        T &x();

        /**
         * \brief 返回 y 分量的副本
         * \return _y
         */
        TPROPERTY(RTTRFuncName="y", RTTRFuncType="getter")
        T y() const;
        /**
         * \brief 返回 y 分量的可写引用
         * \return _y 的引用，写入会直接改四元数
         */
        T &y();

        /**
         * \brief 返回 z 分量的副本
         * \return _z
         */
        TPROPERTY(RTTRFuncName="z", RTTRFuncType="getter")
        T z() const;
        /**
         * \brief 返回 z 分量的可写引用
         * \return _z 的引用，写入会直接改四元数
         */
        T &z();

        /**
         * \brief 返回 w 分量的副本
         * \return _w
         */
        TPROPERTY(RTTRFuncName="w", RTTRFuncType="getter")
        T w() const;
        /**
         * \brief 返回 w 分量的可写引用
         * \return _w 的引用，写入会直接改四元数
         */
        T &w();

        /**
         * \brief 四个分量分别用 == 比较
         * \param [in] other : 比较对象
         * \return w、x、y、z 全部与 other 对应分量相等时为 true
         */
        bool operator ==(const TQuaternion &other) const;
        /**
         * \brief 判断与 other 是否不完全相等
         * \param [in] other : 比较对象
         * \return operator==(other) 为 false 时返回 true
         */
        bool operator !=(const TQuaternion &other) const;

        /**
         * \brief 把 other 的四个分量写入本对象
         * \param [in] other : 源四元数
         * \return *this
         */
        TQuaternion &operator =(const TQuaternion &other);

        /**
         * \brief 四个分量分别相加
         * \param [in] other : 加数
         * \return 各分量为对应分量之和的新四元数，不修改自身
         */
        TQuaternion operator +(const TQuaternion &other) const;
        /**
         * \brief 四个分量分别相减
         * \param [in] other : 减数
         * \return 各分量为对应分量之差的新四元数，不修改自身
         */
        TQuaternion operator -(const TQuaternion &other) const;
        /**
         * \brief 计算本对象在左、other 在右的 Hamilton 积
         * \param [in] other : 右侧四元数
         * \return 新四元数。记本对象为 (w1,x1,y1,z1)、other 为 (w2,x2,y2,z2)，则 w = w1*w2 - x1*x2 - y1*y2 - z1*z2，x = w1*x2 + x1*w2 + y1*z2 - z1*y2，y = w1*y2 + y1*w2 + z1*x2 - x1*z2，z = w1*z2 + z1*w2 + x1*y2 - y1*x2
         */
        TQuaternion operator *(const TQuaternion &other) const;
        /**
         * \brief 四个分量分别乘以 scalar
         * \param [in] scalar : 乘数
         * \return 各分量为原分量乘 scalar 的新四元数，不修改自身
         */
        TQuaternion operator *(T scalar) const;
        /**
         * \brief 四个分量分别除以 scalar
         * \param [in] scalar : 除数。等于 TReal<T>::ZERO 时按 0 缩放
         * \return scalar 不为 0 时各分量为原分量乘 1/scalar；scalar 为 0 时四个分量都为 0
         */
        TQuaternion operator /(T scalar) const;

        /**
         * \brief 四个分量分别加上 other 的对应分量
         * \param [in] other : 加数
         * \return *this
         */
        TQuaternion &operator +=(const TQuaternion &other);
        /**
         * \brief 四个分量分别减去 other 的对应分量
         * \param [in] other : 减数
         * \return *this
         */
        TQuaternion &operator -=(const TQuaternion &other);
        /**
         * \brief 用本对象在左、other 在右的 Hamilton 积覆盖自身
         * \param [in] other : 右侧四元数
         * \return *this。分量公式与 operator*(const TQuaternion &) 相同
         */
        TQuaternion &operator *=(const TQuaternion &other);
        /**
         * \brief 四个分量分别乘以 scalar
         * \param [in] scalar : 乘数
         * \return *this
         */
        TQuaternion &operator *=(T scalar);
        /**
         * \brief 四个分量分别除以 scalar
         * \param [in] scalar : 除数。等于 TReal<T>::ZERO 时按 0 缩放
         * \return *this。scalar 不为 0 时各分量乘 1/scalar；scalar 为 0 时四个分量都变为 0
         */
        TQuaternion &operator /=(T scalar);

        /**
         * \brief 返回四个分量全部取反的新四元数
         * \return (-w, -x, -y, -z)，不修改自身
         */
        TQuaternion operator -() const;

        /**
         * \brief 用虚部 u = (x, y, z) 计算 rkVector + 2*w*(u 叉积 rkVector) + 2*(u 叉积 (u 叉积 rkVector))
         * \param [in] rkVector : 被作用的向量
         * \return 上式的结果
         * \note 不单位化四元数，也不修改自身
         */
        TVector3<T> operator* (const TVector3<T> &rkVector) const;

        /**
         * \brief 返回四个对应分量的乘积之和
         * \param [in] other : 另一个四元数，w、x、y、z 都参与
         * \return x*other.x + y*other.y + z*other.z + w*other.w
         * \remarks float32_t 在 T3D_SIMD_SSE 下四个乘积按 (w 积 + x 积) + (y 积 + z 积) 相加，在 T3D_SIMD_NEON 下按 (w 积 + y 积) + (x 积 + z 积) 相加；标量路径按 x、y、z、w 从左到右相加
         */
        TFUNCTION()
        T dot(const TQuaternion &other) const;

        /**
         * \brief 返回四个分量的平方和
         * \return w*w + x*x + y*y + z*z，不开平方
         * \remarks float32_t 在 T3D_SIMD_SSE 下四个平方按 (w*w + x*x) + (y*y + z*z) 相加，在 T3D_SIMD_NEON 下按 (w*w + y*y) + (x*x + z*z) 相加；标量路径按 w、x、y、z 从左到右相加
         */
        TFUNCTION()
        T norm() const;
        /**
         * \brief 用 1/sqrt(norm()) 缩放四个分量
         * \return 缩放前的 norm()，即分量平方和，不是欧氏长度
         * \note 平方和为 0 时仍计算 1/sqrt(0)，没有提前返回
         * \remarks float32_t 在 T3D_SIMD_SSE 或 T3D_SIMD_NEON 下，平方和来自 SIMD 特化的 norm()，再将各分量乘以 1/sqrt(该平方和)；返回的仍是该平方和
         */
        TFUNCTION()
        T normalize();

        /**
         * \brief 分量平方和大于 0 时返回共轭除以该平方和，否则返回 ZERO
         * \return f = w*w + x*x + y*y + z*z 大于 0 时为 (w/f, -x/f, -y/f, -z/f)；否则为 ZERO
         */
        TFUNCTION()
        TQuaternion inverse() const;

        /**
         * \brief 按半角写入轴角四元数：w = cos(θ/2)，(x, y, z) = sin(θ/2) * rkAxis
         * \param [in] rkRadians : 旋转弧度 θ
         * \param [in] rkAxis : 旋转轴，按分量直接相乘，不单位化
         * \note 轴为 0 时虚部为 0，w 仍为 cos(θ/2)，不另作失败处理
         */
        TFUNCTION()
        void fromAngleAxis(const TRadian<T> &rkRadians, const TVector3<T> &rkAxis);

        /**
         * \brief 把三根轴写成矩阵的三列后调用 fromRotationMatrix
         * \param [in] rkXAxis : 第 0 列，(m00, m10, m20) = (x, y, z)
         * \param [in] rkYAxis : 第 1 列
         * \param [in] rkZAxis : 第 2 列
         * \note 不检查三轴是否正交、单位长度或为零
         */
        TFUNCTION()
        void fromAxis(
            const TVector3<T> &rkXAxis, 
            const TVector3<T> &rkYAxis, 
            const TVector3<T> &rkZAxis);

        /**
         * \brief 把 akAxis[0]、akAxis[1]、akAxis[2] 写成矩阵的三列后调用 fromRotationMatrix
         * \param [in] akAxis : 三轴数组首地址。不检查空指针
         * \note 列的摆放与三向量重载相同，不检查正交、单位长度或零轴
         */
        TFUNCTION()
        void fromAxis(const TVector3<T> *akAxis);

        /**
         * \brief 用 Shoemake 分支由矩阵元素写入 w、x、y、z
         * \param [in] rkRot : 源矩阵，按 [行][列] 读取。不检查是否正交或行列式
         * \note 迹 t = m00+m11+m22。t 大于 0 时令 s = sqrt(t+1)，w = s/2，系数 = 1/(2*s)，x = (m21-m12)*系数，y = (m02-m20)*系数，z = (m10-m01)*系数。t 不大于 0 时在 m00、m11、m22 中取严格更大者，相等则保留较小下标 i；j、k 按 {1,2,0} 取 i 之后的两个下标。令 s = sqrt(m[i][i]-m[j][j]-m[k][k]+1)，下标 i 对应的虚部分量（0 为 x、1 为 y、2 为 z）为 s/2，再令系数 = 1/(2*s)，w = (m[k][j]-m[j][k])*系数，下标 j 的虚部分量为 (m[j][i]+m[i][j])*系数，下标 k 的虚部分量为 (m[k][i]+m[i][k])*系数。后一分支不检查根号内是否非负，s 为 0 时仍做除法
         */
        TFUNCTION()
        void fromRotationMatrix(const TMatrix3<T> &rkRot);

        /**
         * \brief 按 Rx(pitch)*Ry(yaw)*Rz(roll) 生成矩阵后调用 fromRotationMatrix
         * \param [in] pitch : 绕 X 轴的弧度
         * \param [in] yaw : 绕 Y 轴的弧度
         * \param [in] roll : 绕 Z 轴的弧度
         */
        TFUNCTION()
        void fromEulerAnglesXYZ(const TRadian<T> &pitch, const TRadian<T> &yaw, const TRadian<T> &roll);

        /**
         * \brief 按 Rx(pitch)*Rz(roll)*Ry(yaw) 生成矩阵后调用 fromRotationMatrix
         * \param [in] pitch : 绕 X 轴的弧度
         * \param [in] roll : 绕 Z 轴的弧度
         * \param [in] yaw : 绕 Y 轴的弧度
         */
        TFUNCTION()
        void fromEulerAnglesXZY(const TRadian<T> &pitch, const TRadian<T> &roll, const TRadian<T> &yaw);

        /**
         * \brief 按 Ry(yaw)*Rx(pitch)*Rz(roll) 生成矩阵后调用 fromRotationMatrix
         * \param [in] yaw : 绕 Y 轴的弧度
         * \param [in] pitch : 绕 X 轴的弧度
         * \param [in] roll : 绕 Z 轴的弧度
         */
        TFUNCTION()
        void fromEulerAnglesYXZ(const TRadian<T> &yaw, const TRadian<T> &pitch, const TRadian<T> &roll);

        /**
         * \brief 按 Ry(yaw)*Rz(roll)*Rx(pitch) 生成矩阵后调用 fromRotationMatrix
         * \param [in] yaw : 绕 Y 轴的弧度
         * \param [in] roll : 绕 Z 轴的弧度
         * \param [in] pitch : 绕 X 轴的弧度
         */
        TFUNCTION()
        void fromEulerAnglesYZX(const TRadian<T> &yaw, const TRadian<T> &roll, const TRadian<T> &pitch);

        /**
         * \brief 按 Rz(roll)*Rx(pitch)*Ry(yaw) 生成矩阵后调用 fromRotationMatrix
         * \param [in] roll : 绕 Z 轴的弧度
         * \param [in] pitch : 绕 X 轴的弧度
         * \param [in] yaw : 绕 Y 轴的弧度
         */
        TFUNCTION()
        void fromEulerAnglesZXY(const TRadian<T> &roll, const TRadian<T> &pitch, const TRadian<T> &yaw);

        /**
         * \brief 按 Rz(roll)*Ry(yaw)*Rx(pitch) 生成矩阵后调用 fromRotationMatrix
         * \param [in] roll : 绕 Z 轴的弧度
         * \param [in] yaw : 绕 Y 轴的弧度
         * \param [in] pitch : 绕 X 轴的弧度
         */
        TFUNCTION()
        void fromEulerAnglesZYX(const TRadian<T> &roll, const TRadian<T> &yaw, const TRadian<T> &pitch);

        /**
         * \brief 由虚部长度和 w 写出弧度与轴
         * \param [out] rAngle : 虚部平方和大于 0 时写 2*acos(w)，否则写 0
         * \param [out] rAxis : 虚部平方和大于 0 时写虚部除以其长度；否则写 (1, 0, 0)
         * \note 不先单位化。虚部平方和大于 0 时把 w 直接传给 TMath<T>::acos，不限制到 [-1, 1]；|w| 大于 1 时 ::acos 可能得到 NaN
         */
        TFUNCTION()
        void toAngleAxis(TRadian<T> &rAngle, TVector3<T> &rAxis) const;
        
        /**
         * \brief 调用弧度重载后，把角换成角度写入 rAngle
         * \param [out] rAngle : 弧度结果的 valueDegrees()
         * \param [out] rAxis : 与弧度重载写入的轴相同
         */
        TFUNCTION()
        void toAngleAxis(TDegree<T> &rAngle, TVector3<T> &rAxis) const;

        /**
         * \brief 调用 toRotationMatrix 后，把矩阵三列写入 aAxis[0]、aAxis[1]、aAxis[2]
         * \param [out] aAxis : 至少三个 TVector3。aAxis[i][0] = R[0][i]，aAxis[i][1] = R[1][i]，aAxis[i][2] = R[2][i]
         * \note 不检查 aAxis 是否为空，也不单位化四元数
         */
        TFUNCTION()
        void toAngleAxis(TVector3<T> *aAxis) const;

        /**
         * \brief 按二倍分量展开把 3x3 矩阵写入 rRot
         * \param [out] rRot : 接收矩阵。r00 = 1-(2*y*y+2*z*z)，r01 = 2*x*y-2*z*w，r02 = 2*x*z+2*y*w，r10 = 2*x*y+2*z*w，r11 = 1-(2*x*x+2*z*z)，r12 = 2*y*z-2*x*w，r20 = 2*x*z-2*y*w，r21 = 2*y*z+2*x*w，r22 = 1-(2*x*x+2*y*y)
         * \note 不单位化四元数
         */
        TFUNCTION()
        void toRotationMatrix(TMatrix3<T> &rRot) const;

        /**
         * \brief 先 toRotationMatrix，再按 Rx(pitch)*Ry(yaw)*Rz(roll) 分解写入三个角
         * \param [out] pitch : 绕 X 轴的弧度。yaw 不严格落在 (-PI/2, PI/2) 时，在 roll 被置 0 后反解
         * \param [out] yaw : 绕 Y 轴的弧度
         * \param [out] roll : 绕 Z 轴的弧度。上述分支中置为 0
         * \note TMatrix3::toEulerAnglesXYZ 在该分支返回 false，本函数丢弃返回值，三个角仍被写入。不先单位化四元数。矩阵分解对 asin 的参数不做 [-1, 1] 钳制
         */
        TFUNCTION()
        void toEulerAnglesXYZ(TRadian<T> &pitch, TRadian<T> &yaw, TRadian<T> &roll) const;

        /**
         * \brief 先 toRotationMatrix，再按 Rx(pitch)*Rz(roll)*Ry(yaw) 分解写入三个角
         * \param [out] pitch : 绕 X 轴的弧度。roll 不严格落在 (-PI/2, PI/2) 时，在 yaw 被置 0 后反解
         * \param [out] roll : 绕 Z 轴的弧度
         * \param [out] yaw : 绕 Y 轴的弧度。上述分支中置为 0
         * \note TMatrix3::toEulerAnglesXZY 在该分支返回 false，本函数丢弃返回值，三个角仍被写入。不先单位化四元数。矩阵分解对 asin 的参数不做 [-1, 1] 钳制
         */
        TFUNCTION()
        void toEulerAnglesXZY(TRadian<T> &pitch, TRadian<T> &roll, TRadian<T> &yaw) const;

        /**
         * \brief 先 toRotationMatrix，再按 Ry(yaw)*Rx(pitch)*Rz(roll) 分解写入三个角
         * \param [out] yaw : 绕 Y 轴的弧度。pitch 不严格落在 (-PI/2, PI/2) 时，在 roll 被置 0 后反解
         * \param [out] pitch : 绕 X 轴的弧度
         * \param [out] roll : 绕 Z 轴的弧度。上述分支中置为 0
         * \note TMatrix3::toEulerAnglesYXZ 在该分支返回 false，本函数丢弃返回值，三个角仍被写入。不先单位化四元数。矩阵分解对 asin 的参数不做 [-1, 1] 钳制
         */
        TFUNCTION()
        void toEulerAnglesYXZ(TRadian<T> &yaw, TRadian<T> &pitch, TRadian<T> &roll) const;

        /**
         * \brief 先 toRotationMatrix，再按 Ry(yaw)*Rz(roll)*Rx(pitch) 分解写入三个角
         * \param [out] yaw : 绕 Y 轴的弧度。roll 不严格落在 (-PI/2, PI/2) 时，在 pitch 被置 0 后反解
         * \param [out] roll : 绕 Z 轴的弧度
         * \param [out] pitch : 绕 X 轴的弧度。上述分支中置为 0
         * \note TMatrix3::toEulerAnglesYZX 在该分支返回 false，本函数丢弃返回值，三个角仍被写入。不先单位化四元数。矩阵分解对 asin 的参数不做 [-1, 1] 钳制
         */
        TFUNCTION()
        void toEulerAnglesYZX(TRadian<T> &yaw, TRadian<T> &roll, TRadian<T> &pitch) const;

        /**
         * \brief 先 toRotationMatrix，再按 Rz(roll)*Rx(pitch)*Ry(yaw) 分解写入三个角
         * \param [out] roll : 绕 Z 轴的弧度。pitch 不严格落在 (-PI/2, PI/2) 时，在 yaw 被置 0 后反解
         * \param [out] pitch : 绕 X 轴的弧度
         * \param [out] yaw : 绕 Y 轴的弧度。上述分支中置为 0
         * \note TMatrix3::toEulerAnglesZXY 在该分支返回 false，本函数丢弃返回值，三个角仍被写入。不先单位化四元数。矩阵分解对 asin 的参数不做 [-1, 1] 钳制
         */
        TFUNCTION()
        void toEulerAnglesZXY(TRadian<T> &roll, TRadian<T> &pitch, TRadian<T> &yaw) const;

        /**
         * \brief 先 toRotationMatrix，再按 Rz(roll)*Ry(yaw)*Rx(pitch) 分解写入三个角
         * \param [out] roll : 绕 Z 轴的弧度。yaw 不严格落在 (-PI/2, PI/2) 时，在 pitch 被置 0 后反解
         * \param [out] yaw : 绕 Y 轴的弧度
         * \param [out] pitch : 绕 X 轴的弧度。上述分支中置为 0
         * \note TMatrix3::toEulerAnglesZYX 在该分支返回 false，本函数丢弃返回值，三个角仍被写入。不先单位化四元数。矩阵分解对 asin 的参数不做 [-1, 1] 钳制
         */
        TFUNCTION()
        void toEulerAnglesZYX(TRadian<T> &roll, TRadian<T> &yaw, TRadian<T> &pitch) const;

        /**
         * \brief 计算俯仰角（弧度）
         * \param [in] reprojectAxis : 为 true（默认）时返回 atan2(局部 Y 轴的 z, 局部 Y 轴的 y)，这两个分量与 yAxis() 的 z、y 相同；为 false 时返回 atan2(2*(y*z+w*x), w*w-x*x-y*y+z*z)
         * \return 上述公式得到的 TRadian
         */
        TFUNCTION()
        TRadian<T> getPitch(bool reprojectAxis = true) const;

        /**
         * \brief 计算翻滚角（弧度）
         * \param [in] reprojectAxis : 为 true（默认）时返回 atan2(局部 X 轴的 y, 局部 X 轴的 x)，这两个分量与 xAxis() 的 y、x 相同；为 false 时返回 atan2(2*(x*y+w*z), w*w+x*x-y*y-z*z)
         * \return 上述公式得到的 TRadian
         */
        TFUNCTION()
        TRadian<T> getRoll(bool reprojectAxis = true) const;

        /**
         * \brief 计算偏航角（弧度）
         * \param [in] reprojectAxis : 为 true（默认）时返回 atan2(局部 Z 轴的 x, 局部 Z 轴的 z)，这两个分量与 zAxis() 的 x、z 相同；为 false 时返回 asin(-2*(x*z-w*y))
         * \return 上述公式得到的 TRadian
         * \note false 分支直接调用 TMath<T>::asin，不把参数限制到 [-1, 1]；参数绝对值大于 1 时 ::asin 可能得到 NaN
         */
        TFUNCTION()
        TRadian<T> getYaw(bool reprojectAxis = true) const;

        /**
         * \brief 返回与 toRotationMatrix 第 0 列相同的向量
         * \return (1-(2*y*y+2*z*z), 2*x*y+2*z*w, 2*x*z-2*y*w)
         * \note 不单位化四元数
         */
        TFUNCTION()
        TVector3<T> xAxis() const;

        /**
         * \brief 返回与 toRotationMatrix 第 1 列相同的向量
         * \return (2*x*y-2*z*w, 1-(2*x*x+2*z*z), 2*y*z+2*x*w)
         * \note 不单位化四元数
         */
        TFUNCTION()
        TVector3<T> yAxis() const;

        /**
         * \brief 返回与 toRotationMatrix 第 2 列相同的向量
         * \return (2*x*z+2*y*w, 2*y*z-2*x*w, 1-(2*x*x+2*y*y))
         * \note 不单位化四元数
         */
        TFUNCTION()
        TVector3<T> zAxis() const;

        /**
         * \brief 在 rkP 与 rkQ 之间插值并写入自身；|点积| 小于 1 - epsilon 时用球面插值，否则用线性组合，两条路径都会 normalize()
         * \param [in] rkP : 起点。参与点积前不单位化
         * \param [in] rkQ : 终点。参与点积前不单位化
         * \param [in] times : 插值参数，不限制在 [0, 1]
         * \param [in] shortestPath : 为 true（默认）且 rkP.dot(rkQ) 小于 0 时，把 rkQ 与该点积同时取反后再插值；为 false 时不取反
         * \param [in] epsilon : |点积| 与 1 比较的余量，默认 TReal<T>::EPSILON。|点积| < 1 - epsilon 时走球面公式
         * \return *this
         * \note 点积是 rkP.dot(rkQ)，不除以两端模长。球面分支系数为 sin((1-t)*θ)/sin(θ) 与 sin(t*θ)/sin(θ)，其中 cos(θ) 为可能已取反的点积。另一分支为 (1-t)*rkP + t*rkT 后再 normalize()，rkT 为可能已取反的 rkQ。结果平方和为 0 时，normalize() 仍计算 1/sqrt(0)
         */
        TFUNCTION()
        TQuaternion &slerp(const TQuaternion &rkP, const TQuaternion &rkQ, 
            T times, bool shortestPath = true, T epsilon = TReal<T>::EPSILON);

        /**
         * \brief 把四个分量格式化成字符串
         * \return std::stringstream 拼出的 "("、_w、", "、_x、", "、_y、", "、_z、")"
         */
        String getDebugString() const;
        
        /**
         * \brief 单位四元数，构造实参为 (1, 0, 0, 0)，即 w = 1、x = y = z = 0
         */
        static const TQuaternion IDENTITY;
        /**
         * \brief 四个分量都为 0 的四元数
         */
        static const TQuaternion ZERO;

    private:
        /**
         * \brief 把 x 分量写成给定值
         * \param [in] x : 新的 x 分量
         */
        TPROPERTY(RTTRFuncName="x", RTTRFuncType="setter")
        void setX(T x) { _x = x;}

        /**
         * \brief 把 y 分量写成给定值
         * \param [in] y : 新的 y 分量
         */
        TPROPERTY(RTTRFuncName="y", RTTRFuncType="setter")
        void setY(T y) { _y = y;}

        /**
         * \brief 把 z 分量写成给定值
         * \param [in] z : 新的 z 分量
         */
        TPROPERTY(RTTRFuncName="z", RTTRFuncType="setter")
        void setZ(T z) { _z = z;}

        /**
         * \brief 把 w 分量写成给定值
         * \param [in] w : 新的 w 分量
         */
        TPROPERTY(RTTRFuncName="w", RTTRFuncType="setter")
        void setW(T w) { _w = w;}
        
        alignas(16) T    _w;
        T    _x;
        T    _y;
        T    _z;
    };

    /**
     * \brief 标量乘以四元数，四个分量分别相乘
     * \param [in] scalar : 标量
     * \param [in] rkQ : 四元数
     * \return (scalar*w, scalar*x, scalar*y, scalar*z)
     */
    template <typename T>
    TQuaternion<T> operator *(T scalar, const TQuaternion<T> &rkQ);
}


#include "T3DQuaternion.inl"


#endif  /*__T3D_QUATERNION_H__*/
