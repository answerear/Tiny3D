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

#ifndef __T3D_MATRIX4_H__
#define __T3D_MATRIX4_H__


#include "T3DMathPrerequisites.h"
#include "T3DMath.h"
#include "T3DMatrix3.h"
#include "T3DQuaternion.h"
#include "T3DVector4.h"


namespace Tiny3D
{
    /**
     * \brief 行主序存储的 4x4 矩阵，默认按列向量左乘（M * v）约定进行变换
     * \tparam T : 矩阵元素的标量类型，实现中与 TReal、TMath 配合使用
     * \remarks 内部以 16 字节对齐的 4x4 数组存储，平移分量位于第 4 列 m4x4[0..2][3]
     */
    TSTRUCT()
    template <typename T>
    struct TMatrix4
    {
        TRTTI_FRIEND

    public:
        /// 构造单位矩阵（调用 makeIdentity()）
        TMatrix4();

        /**
         * \brief 根据标志构造零矩阵或单位矩阵
         * \param [in] isZero : 为 true 时构造全零矩阵，为 false 时构造单位矩阵
         */
        TMatrix4(bool isZero);

        /**
         * \brief 拷贝构造函数，按内存块复制全部 16 个矩阵元素
         * \param [in] other : 源矩阵对象
         */
        TMatrix4(const TMatrix4& other);

        /**
         * \brief 按行主序指定全部 16 个元素构造矩阵
         * \param [in] m00 : 第 0 行第 0 列元素
         * \param [in] m01 : 第 0 行第 1 列元素
         * \param [in] m02 : 第 0 行第 2 列元素
         * \param [in] m03 : 第 0 行第 3 列元素
         * \param [in] m10 : 第 1 行第 0 列元素
         * \param [in] m11 : 第 1 行第 1 列元素
         * \param [in] m12 : 第 1 行第 2 列元素
         * \param [in] m13 : 第 1 行第 3 列元素
         * \param [in] m20 : 第 2 行第 0 列元素
         * \param [in] m21 : 第 2 行第 1 列元素
         * \param [in] m22 : 第 2 行第 2 列元素
         * \param [in] m23 : 第 2 行第 3 列元素
         * \param [in] m30 : 第 3 行第 0 列元素
         * \param [in] m31 : 第 3 行第 1 列元素
         * \param [in] m32 : 第 3 行第 2 列元素
         * \param [in] m33 : 第 3 行第 3 列元素
         */
        TMatrix4(T m00, T m01, T m02, T m03,
            T m10, T m11, T m12, T m13,
            T m20, T m21, T m22, T m23,
            T m30, T m31, T m32, T m33);

        /**
         * \brief 由 3x3 矩阵构造仿射 4x4 矩阵，左上角 3x3 填入 rkMat，其余仿射补全
         * \param [in] rkMat : 填入左上角 3x3 子矩阵的源矩阵；第 4 列前 3 项与第 4 行前 3 项置 0，m4x4[3][3] 置 1
         */
        TMatrix4(const TMatrix3<T>& rkMat);

        /**
         * \brief 由四元数转换得到的 3x3 旋转矩阵构造无平移仿射 4x4 矩阵
         * \param [in] rkRot : 源四元数，通过 toRotationMatrix() 直接转为左上角 3x3（不先行归一化）；平移与底行前 3 项置 0，m4x4[3][3] 置 1
         */
        TMatrix4(const TQuaternion<T>& rkRot);

        /**
         * \brief 由三维平移向量构造纯平移仿射矩阵
         * \param [in] rkPos : 平移向量，依次写入第 4 列前 3 项；左上角 3x3 与 m4x4[3][3] 为单位矩阵元素
         */
        TMatrix4(const TVector3<T>& rkPos);

        /**
         * \brief 构造对角矩阵，主对角线取指定值，其余元素置 0
         * \param [in] m00 : 第 0 行第 0 列对角元素
         * \param [in] m11 : 第 1 行第 1 列对角元素
         * \param [in] m22 : 第 2 行第 2 列对角元素
         * \param [in] m33 : 第 3 行第 3 列对角元素
         */
        TMatrix4(T m00, T m11, T m22, T m33);

        /**
         * \brief 以三个三维向量作为左上角 3x3 子矩阵的前三列构造无平移仿射矩阵
         * \param [in] X : 第 0 列向量 (m4x4[0..2][0])；原样写入，不校验正交性或单位化
         * \param [in] Y : 第 1 列向量 (m4x4[0..2][1])；原样写入，不校验正交性或单位化
         * \param [in] Z : 第 2 列向量 (m4x4[0..2][2])；原样写入，不校验正交性或单位化
         */
        TMatrix4(const TVector3<T>& X, const TVector3<T>& Y, const TVector3<T>& Z);

        /// 将全部 16 个矩阵元素设为 0
        TFUNCTION()
        void makeZero();

        /// 将矩阵设为 4x4 单位矩阵
        TFUNCTION()
        void makeIdentity();

        /**
         * \brief 按行主序直接设置矩阵全部 16 个元素
         * \param [in] m00 : 第 0 行第 0 列元素
         * \param [in] m01 : 第 0 行第 1 列元素
         * \param [in] m02 : 第 0 行第 2 列元素
         * \param [in] m03 : 第 0 行第 3 列元素
         * \param [in] m10 : 第 1 行第 0 列元素
         * \param [in] m11 : 第 1 行第 1 列元素
         * \param [in] m12 : 第 1 行第 2 列元素
         * \param [in] m13 : 第 1 行第 3 列元素
         * \param [in] m20 : 第 2 行第 0 列元素
         * \param [in] m21 : 第 2 行第 1 列元素
         * \param [in] m22 : 第 2 行第 2 列元素
         * \param [in] m23 : 第 2 行第 3 列元素
         * \param [in] m30 : 第 3 行第 0 列元素
         * \param [in] m31 : 第 3 行第 1 列元素
         * \param [in] m32 : 第 3 行第 2 列元素
         * \param [in] m33 : 第 3 行第 3 列元素
         */
        TFUNCTION()
        void make(T m00, T m01, T m02, T m03,
            T m10, T m11, T m12, T m13,
            T m20, T m21, T m22, T m23,
            T m30, T m31, T m32, T m33);

        // 返回成员变量的数组首地址.
        //operator const T *() const;
        //operator T *();

        /**
         * \brief 获取指定行的只读元素数组首指针
         * \param [in] row : 行索引，断言 row < 4
         * \return 指向第 row 行第 0 列元素的只读指针 (m4x4[row])
         */
        const T* operator [](size_t row) const;

        /**
         * \brief 获取指定行的可写元素数组首指针
         * \param [in] row : 行索引，断言 row < 4
         * \return 指向第 row 行第 0 列元素的可写指针 (m4x4[row])
         */
        T* operator [](size_t row);

        /**
         * \brief 获取指定行、列元素的只读副本
         * \param [in] row : 行索引 [0, 3]，实现不做越界检查
         * \param [in] col : 列索引 [0, 3]，实现不做越界检查
         * \return m4x4[row][col] 的值
         */
        T operator ()(size_t row, size_t col) const;

        /**
         * \brief 获取指定行、列元素的可写引用
         * \param [in] row : 行索引 [0, 3]，实现不做越界检查
         * \param [in] col : 列索引 [0, 3]，实现不做越界检查
         * \return m4x4[row][col] 的可写引用
         */
        T& operator ()(size_t row, size_t col);

        /**
         * \brief 拷贝赋值运算符，按内存块复制 16 个矩阵元素
         * \param [in] other : 源矩阵对象
         * \return 当前矩阵的自身引用
         */
        TMatrix4& operator =(const TMatrix4& other);

        /**
         * \brief 将 3x3 矩阵的值赋给左上角 3x3 子矩阵
         * \param [in] rkMat : 源 3x3 矩阵；仅覆盖 m4x4[0..2][0..2]，第 4 列与第 4 行保持原值不变
         * \return 当前矩阵的自身引用
         */
        TMatrix4& operator =(const TMatrix3<T>& rkMat);

        /**
         * \brief 按底层字节判断两矩阵是否完全相等
         * \param [in] other : 参与比较的另一矩阵
         * \return compareArrays(other) == 0 时返回 true，否则返回 false（按字节精确比较，不做浮点容差判断）
         */
        bool operator ==(const TMatrix4& other) const;

        /**
         * \brief 按底层字节判断两矩阵是否不相等
         * \param [in] other : 参与比较的另一矩阵
         * \return compareArrays(other) != 0 时返回 true，否则返回 false
         */
        bool operator !=(const TMatrix4& other) const;

        /**
         * \brief 按底层字节序判断当前矩阵是否小于另一矩阵
         * \param [in] other : 参与比较的另一矩阵
         * \return compareArrays(other) < 0 时返回 true，否则返回 false
         */
        bool operator <(const TMatrix4& other) const;

        /**
         * \brief 按底层字节序判断当前矩阵是否小于等于另一矩阵
         * \param [in] other : 参与比较的另一矩阵
         * \return compareArrays(other) <= 0 时返回 true，否则返回 false
         */
        bool operator <=(const TMatrix4& other) const;

        /**
         * \brief 按底层字节序判断当前矩阵是否大于另一矩阵
         * \param [in] other : 参与比较的另一矩阵
         * \return compareArrays(other) > 0 时返回 true，否则返回 false
         */
        bool operator >(const TMatrix4& other) const;

        /**
         * \brief 按底层字节序判断当前矩阵是否大于等于另一矩阵
         * \param [in] other : 参与比较的另一矩阵
         * \return compareArrays(other) >= 0 时返回 true，否则返回 false
         */
        bool operator >=(const TMatrix4& other) const;

        /**
         * \brief 矩阵逐元素相加
         * \param [in] other : 右操作数矩阵
         * \return 相加后得到的新矩阵
         */
        TMatrix4 operator +(const TMatrix4& other) const;

        /**
         * \brief 矩阵逐元素相减
         * \param [in] other : 右操作数矩阵
         * \return 当前矩阵减去 other 后得到的新矩阵
         */
        TMatrix4 operator -(const TMatrix4& other) const;

        /**
         * \brief 矩阵乘法，计算当前矩阵左乘 other 的乘积
         * \param [in] other : 右侧相乘的矩阵
         * \return 乘积矩阵 (*this) * other
         */
        TMatrix4 operator *(const TMatrix4& other) const;

        /**
         * \brief 矩阵数乘，各元素分别乘以标量
         * \param [in] scalar : 标量乘数
         * \return 缩放后的新矩阵
         */
        TMatrix4 operator *(T scalar) const;

        /**
         * \brief 矩阵数除，各元素除以标量
         * \param [in] scalar : 标量除数；若等于 TReal<T>::ZERO，不执行除零而使结果各元素乘以 0（返回零矩阵）
         * \return 除法结果矩阵；scalar 非零时各元素乘以倒数 TReal<T>::ONE / scalar
         */
        TMatrix4 operator /(T scalar) const;

        /**
         * \brief 矩阵逐元素取负
         * \return 所有元素符号取反后的新矩阵
         */
        TMatrix4 operator -() const;

        /**
         * \brief 原地矩阵加法
         * \param [in] other : 要累加的矩阵
         * \return 当前矩阵的自身引用
         */
        TMatrix4& operator +=(const TMatrix4& other);

        /**
         * \brief 原地矩阵减法
         * \param [in] other : 要减去的矩阵
         * \return 当前矩阵的自身引用
         */
        TMatrix4& operator -=(const TMatrix4& other);

        /**
         * \brief 原地矩阵数乘
         * \param [in] scalar : 标量乘数
         * \return 当前矩阵的自身引用
         */
        TMatrix4& operator *=(T scalar);

        /**
         * \brief 原地矩阵数除
         * \param [in] scalar : 标量除数；若等于 TReal<T>::ZERO，则以 0 乘各元素（矩阵清零）
         * \return 当前矩阵的自身引用
         */
        TMatrix4& operator /=(T scalar);

        /**
         * \brief 矩阵左乘四维列向量 (M * rkV)
         * \param [in] rkV : 四维列向量
         * \return 变换后的四维向量，各分量为对应行与 rkV 的点积
         */
        TVector4<T> operator *(const TVector4<T>& rkV) const;

        /**
         * \brief 按齐次点 (x, y, z, 1) 左乘矩阵变换三维向量，并在 w 非零时作透视除法
         * \param [in] rkV : 输入三维向量（隐含第 4 分量为 1）
         * \return 变换后的三维向量；齐次分量 w 不为 0 时前三分量分别除以 w，w 为 0 时直接返回未除法的前三分量
         */
        TVector3<T> operator *(const TVector3<T>& rkV) const;

        /**
         * \brief 计算当前矩阵的转置矩阵
         * \return 转置后的新矩阵 (M^T)
         */
        TFUNCTION()
        TMatrix4 transpose() const;

        /**
         * \brief 计算一般 4x4 矩阵的逆矩阵
         * \return 当前矩阵的逆矩阵；实现不检查奇异矩阵，行列式为 0 时直接执行 1 / det 导致除零（浮点下产生无穷大或 NaN）
         */
        TFUNCTION()
        TMatrix4 inverse() const;

        /**
         * \brief 计算仿射变换矩阵的逆矩阵
         * \return 逆仿射矩阵，最后一行固定设为 (0, 0, 0, 1)
         * \note 实现会断言 isAffine()，且不检查左上角 3x3 子矩阵是否可逆，其行列式为 0 时会直接执行 1 / det
         */
        TFUNCTION()
        TMatrix4 inverseAffine() const;

        /**
         * \brief 判断当前矩阵是否为仿射变换矩阵
         * \return 当且仅当第 4 行严格等于 (0, 0, 0, 1) 时返回 true，否则返回 false
         */
        TFUNCTION()
        bool isAffine() const;

        /**
         * \brief 检测左上角 3x3 子矩阵的三列是否包含非单位缩放
         * \return 任一列向量（前 3 行）的长度平方与 1 的误差超过 1e-04 时返回 true，否则返回 false
         */
        TFUNCTION()
        bool hasScale() const;

        /**
         * \brief 计算当前矩阵的伴随矩阵（代数余子式矩阵的转置）
         * \return 4x4 伴随矩阵
         */
        TFUNCTION()
        TMatrix4 adjoint() const;

        /**
         * \brief 计算当前 4x4 矩阵的行列式
         * \return 沿第 0 行按 3x3 余子式展开求得的行列式值
         */
        TFUNCTION()
        T determinant() const;

        /**
         * \brief 将当前仿射矩阵左乘另一仿射矩阵，生成组合后的仿射变换矩阵
         * \param [in] other : 右侧仿射矩阵
         * \return 乘积仿射矩阵 (*this) * other，最后一行固定设为 (0, 0, 0, 1)
         * \note 实现会断言当前矩阵与 other 都满足 isAffine()
         */
        TFUNCTION()
        TMatrix4 concatenateAffine(const TMatrix4& other) const;

        /**
         * \brief 将仿射矩阵分解为平移、缩放和旋转四元数
         * \param [out] position : 输出第 4 列前 3 项对应的平移向量
         * \param [out] scale : 输出左上角 3x3 经 QDU 分解得到的各轴缩放分量
         * \param [out] orientation : 输出正交矩阵 Q 转换得到的旋转四元数
         * \note 实现会断言 isAffine()，并忽略 QDU 分解产生的剪切分量
         */
        TFUNCTION()
        void decomposition(TVector3<T>& position, TVector3<T>& scale,
                TQuaternion<T>& orientation) const;

        /**
         * \brief 提取左上角 3x3 子矩阵
         * \param [out] rkMat : 用于接收 m4x4[0..2][0..2] 元素的 3x3 矩阵
         */
        TFUNCTION()
        void extractMatrix(TMatrix3<T>& rkMat) const;

        /**
         * \brief 从左上角 3x3 子矩阵构造并返回四元数
         * \return 由 m4x4[0..2][0..2] 直接转换得到的四元数（不先行移除缩放或正交化）
         */
        TFUNCTION()
        TQuaternion<T> extractQuaternion() const;

        /**
         * \brief 提取第 4 列前 3 项表示的平移向量
         * \return 平移向量 (m4x4[0][3], m4x4[1][3], m4x4[2][3])
         */
        TFUNCTION()
        TVector3<T> extractTranslation() const;

        /**
         * \brief 按“先缩放、再旋转、后平移”构造仿射变换矩阵 (T * R * S)
         * \param [in] position : 平移向量，写入第 4 列前 3 项
         * \param [in] scale : 各轴缩放系数，分别乘以旋转矩阵对应列
         * \param [in] orientation : 旋转四元数，通过 toRotationMatrix() 生成旋转部分
         * \note 底行固定设为 (0, 0, 0, 1)
         */
        TFUNCTION()
        void makeTransform(const TVector3<T>& position,
                const TVector3<T>& scale, const TQuaternion<T>& orientation);

        /**
         * \brief 构造与指定平移、缩放、旋转变换相反的逆仿射变换矩阵（先逆平移、再逆旋转、后逆缩放）
         * \param [in] position : 原正向变换的平移向量
         * \param [in] scale : 原正向变换的缩放向量；实现不检查零分量，直接计算各分量的倒数 1 / scale
         * \param [in] orientation : 原正向变换的旋转四元数，通过 inverse() 取逆；若模长为 0 则退化为零四元数
         * \note 底行固定设为 (0, 0, 0, 1)
         */
        TFUNCTION()
        void makeInverseTransform(const TVector3<T>& position,
                const TVector3<T>& scale, const TQuaternion<T>& orientation);

        /**
         * \brief 构造纯平移仿射矩阵，重置其余元素为单位矩阵形式
         * \param [in] position : 平移向量，写入第 4 列前 3 项；左上角 3x3 与底行分别重置为单位阵与 (0, 0, 0, 1)
         */
        TFUNCTION()
        void makeTranslate(const TVector3<T>& position);

        /**
         * \brief 由三个轴向位移分量构造纯平移仿射矩阵，重置其余元素为单位矩阵形式
         * \param [in] tx : X 轴平移量，写入 m4x4[0][3]
         * \param [in] ty : Y 轴平移量，写入 m4x4[1][3]
         * \param [in] tz : Z 轴平移量，写入 m4x4[2][3]
         */
        TFUNCTION()
        void makeTranslate(T tx, T ty, T tz);

        /**
         * \brief 仅覆盖主对角线前三个元素以设置缩放分量
         * \param [in] scale : 分别写入 m4x4[0][0]、m4x4[1][1]、m4x4[2][2] 的缩放值；矩阵其余元素保持不变
         */
        TFUNCTION()
        void setScale(const TVector3<T>& scale);

        /**
         * \brief 仅覆盖第 4 列前三个元素以设置平移分量
         * \param [in] position : 分别写入 m4x4[0..2][3] 的平移向量；矩阵其余元素保持不变
         */
        TFUNCTION()
        void setTranslate(const TVector3<T>& position);

        /**
         * \brief 用仿射矩阵左乘三维点坐标 (v.x, v.y, v.z, 1)
         * \param [in] v : 输入三维向量（隐含齐次分量 w 为 1）
         * \return 变换后的三维向量（不做透视除法）
         * \note 实现会断言 isAffine()
         */
        TFUNCTION()
        TVector3<T> transformAffine(const TVector3<T>& v) const;

        /**
         * \brief 用仿射矩阵左乘四维向量
         * \param [in] v : 输入四维向量
         * \return 变换后的四维向量，前三分量由矩阵前 3 行与 v 点积得到，第 4 分量直接沿用 v.w()
         * \note 实现会断言 isAffine()
         */
        TFUNCTION()
        TVector4<T> transformAffine(const TVector4<T>& v) const;

        /**
         * \brief 构造左手坐标系下的 OpenGL 风格透视投影矩阵（覆盖全部元素）
         * \param [in] fovY : 垂直视场角（弧度）
         * \param [in] aspect : 视口宽高比（width / height）
         * \param [in] zNear : 近裁剪面距离
         * \param [in] zFar : 远裁剪面距离
         * \remarks 采用列向量左乘约定与 OpenGL NDC 深度区间 [-1, 1]（m4x4[3][2] = 1）。
         *          实现不做参数校验，tan(fovY * 0.5) == 0、aspect == 0 或 zFar == zNear 时会直接除零
         */
        TFUNCTION()
        void perspective_LH(const TRadian<T> &fovY, T aspect, T zNear, T zFar);

        /**
         * \brief 构造右手坐标系下的 OpenGL 风格透视投影矩阵（覆盖全部元素）
         * \param [in] fovY : 垂直视场角（弧度）
         * \param [in] aspect : 视口宽高比（width / height）
         * \param [in] zNear : 近裁剪面距离
         * \param [in] zFar : 远裁剪面距离
         * \remarks 采用列向量左乘约定与 OpenGL NDC 深度区间 [-1, 1]（m4x4[3][2] = -1）。
         *          实现不做参数校验，tan(fovY * 0.5) == 0、aspect == 0 或 zFar == zNear 时会直接除零
         */
        TFUNCTION()
        void perspective_RH(const TRadian<T> &fovY, T aspect, T zNear, T zFar);

        /**
         * \brief 构造左手坐标系下的对称 OpenGL 风格正交投影矩阵（覆盖全部元素）
         * \param [in] width : 视景体宽度，将 [-width/2, width/2] 映射到 [-1, 1]
         * \param [in] height : 视景体高度，将 [-height/2, height/2] 映射到 [-1, 1]
         * \param [in] zNear : 近裁剪面距离
         * \param [in] zFar : 远裁剪面距离
         * \remarks 采用列向量左乘约定与 OpenGL NDC 深度区间 [-1, 1]。
         *          实现不做参数校验，width == 0、height == 0 或 zFar == zNear 时会直接除零
         */
        TFUNCTION()
        void orthographic_LH(T width, T height, T zNear, T zFar);

        /**
         * \brief 构造右手坐标系下的对称 OpenGL 风格正交投影矩阵（覆盖全部元素）
         * \param [in] width : 视景体宽度，将 [-width/2, width/2] 映射到 [-1, 1]
         * \param [in] height : 视景体高度，将 [-height/2, height/2] 映射到 [-1, 1]
         * \param [in] zNear : 近裁剪面距离
         * \param [in] zFar : 远裁剪面距离
         * \remarks 采用列向量左乘约定与 OpenGL NDC 深度区间 [-1, 1]。
         *          实现不做参数校验，width == 0、height == 0 或 zFar == zNear 时会直接除零
         */
        TFUNCTION()
        void orthographic_RH(T width, T height, T zNear, T zFar);

        /**
         * \brief 构造左手坐标系下的 [0, 1] 深度区间透视投影矩阵（zNear -> 0, zFar -> 1）
         * \param [in] fovY : 垂直视场角（弧度）
         * \param [in] aspect : 视口宽高比（width / height）
         * \param [in] zNear : 近裁剪面距离
         * \param [in] zFar : 远裁剪面距离
         * \remarks 直接按 [0, 1] 裁剪空间深度构造，避免先算 [-1, 1] 再线性重映射造成的精度损失
         */
        TFUNCTION()
        void perspectiveZeroToOne_LH(const TRadian<T> &fovY, T aspect, T zNear, T zFar);

        /**
         * \brief 构造右手坐标系下的 [0, 1] 深度区间透视投影矩阵（zNear -> 0, zFar -> 1）
         * \param [in] fovY : 垂直视场角（弧度）
         * \param [in] aspect : 视口宽高比（width / height）
         * \param [in] zNear : 近裁剪面距离
         * \param [in] zFar : 远裁剪面距离
         * \remarks 直接按 [0, 1] 裁剪空间深度构造，避免先算 [-1, 1] 再线性重映射造成的精度损失
         */
        TFUNCTION()
        void perspectiveZeroToOne_RH(const TRadian<T> &fovY, T aspect, T zNear, T zFar);

        /**
         * \brief 构造左手坐标系下的 Reversed-Z 透视投影矩阵（zNear -> 1, zFar -> 0，NDC 深度区间 [0, 1]）
         * \param [in] fovY : 垂直视场角（弧度）
         * \param [in] aspect : 视口宽高比（width / height）
         * \param [in] zNear : 近裁剪面距离
         * \param [in] zFar : 远裁剪面距离（支持正无穷大以构造无限远平面）
         * \remarks 直接按 Reversed-Z [0, 1] 公式构造，充分利用浮点深度在 0 附近的指数分布精度
         */
        TFUNCTION()
        void perspectiveReversedZ_LH(const TRadian<T> &fovY, T aspect, T zNear, T zFar);

        /**
         * \brief 构造右手坐标系下的 Reversed-Z 透视投影矩阵（zNear -> 1, zFar -> 0，NDC 深度区间 [0, 1]）
         * \param [in] fovY : 垂直视场角（弧度）
         * \param [in] aspect : 视口宽高比（width / height）
         * \param [in] zNear : 近裁剪面距离
         * \param [in] zFar : 远裁剪面距离（支持正无穷大以构造无限远平面）
         * \remarks 直接按 Reversed-Z [0, 1] 公式构造，充分利用浮点深度在 0 附近的指数分布精度
         */
        TFUNCTION()
        void perspectiveReversedZ_RH(const TRadian<T> &fovY, T aspect, T zNear, T zFar);

        /**
         * \brief 构造左手坐标系下的 [0, 1] 深度区间正交投影矩阵（zNear -> 0, zFar -> 1）
         */
        TFUNCTION()
        void orthographicZeroToOne_LH(T width, T height, T zNear, T zFar);

        /**
         * \brief 构造右手坐标系下的 [0, 1] 深度区间正交投影矩阵（zNear -> 0, zFar -> 1）
         */
        TFUNCTION()
        void orthographicZeroToOne_RH(T width, T height, T zNear, T zFar);

        /**
         * \brief 构造左手坐标系下的 Reversed-Z 正交投影矩阵（zNear -> 1, zFar -> 0，NDC 深度区间 [0, 1]）
         */
        TFUNCTION()
        void orthographicReversedZ_LH(T width, T height, T zNear, T zFar);

        /**
         * \brief 构造右手坐标系下的 Reversed-Z 正交投影矩阵（zNear -> 1, zFar -> 0，NDC 深度区间 [0, 1]）
         */
        TFUNCTION()
        void orthographicReversedZ_RH(T width, T height, T zNear, T zFar);

        /**
         * \brief 构造左手坐标系观察变换矩阵（覆盖全部元素）
         * \param [in] eye : 相机世界坐标位置
         * \param [in] at : 相机注视目标点，前向 +Z 轴 N = normalize(at - eye)
         * \param [in] up : 世界空间参考上方向，与 N 叉乘生成正交右轴 U 与上轴 V
         * \remarks 将基轴 U、V、N 按行写入前 3 行，平移写入第 4 列 (-U·eye, -V·eye, -N·eye)，底行设为 (0, 0, 0, 1)。
         *          若 at == eye 或 up 为零/与视线共线，normalize() 会使退化基轴变为零向量
         */
        TFUNCTION()
        void lookAt_LH(const TVector3<T> &eye, const TVector3<T> &at, const TVector3<T> &up);

        /**
         * \brief 构造右手坐标系观察变换矩阵（覆盖全部元素）
         * \param [in] eye : 相机世界坐标位置
         * \param [in] at : 相机注视目标点，视图 +Z 轴 N = normalize(eye - at)（相机朝向 -Z）
         * \param [in] up : 世界空间参考上方向，与 N 叉乘生成正交右轴 U 与上轴 V
         * \remarks 将基轴 U、V、N 按行写入前 3 行，平移写入第 4 列 (-U·eye, -V·eye, -N·eye)，底行设为 (0, 0, 0, 1)。
         *          若 at == eye 或 up 为零/与视线共线，normalize() 会使退化基轴变为零向量
         */
        TFUNCTION()
        void lookAt_RH(const TVector3<T> &eye, const TVector3<T> &at, const TVector3<T> &up);

        /**
         * \brief 生成矩阵元素的格式化调试字符串
         * \param [in] newline : 为 true 时按 4 行输出并在每行末尾换行（std::endl），为 false 时单行以空格分隔输出全部 16 个元素
         * \return 格式化后的字符串
         */
        String getDebugString(bool newline = false) const;

        static const TMatrix4 ZERO;      ///< 全零 4x4 矩阵常量（16 个元素均初始化为 0.0）
        static const TMatrix4 IDENTITY;  ///< 4x4 单位矩阵常量（主对角线为 1.0，其余元素为 0.0）

    protected:
        /**
         * \brief 按底层字节数组比较两矩阵元素存储区
         * \param [in] other : 参与比较的另一矩阵
         * \return memcmp(mTuples, other.mTuples, sizeof(mTuples)) 的返回值：0 表示字节完全一致，小于 0 或大于 0 表示字节序比较结果
         */
        int32_t compareArrays(const TMatrix4& other) const;

    private:
        /**
         * \brief 获取指向矩阵内部存储区的浅引用缓冲视图（供 RTTR 属性反射使用）
         * \return Buffer 对象，其中 Data 直接指向内部数组 mTuples（未拷贝且不转移所有权），DataSize 为 sizeof(mTuples)
         * \note 返回的 Data 指向对象内部内存，不可调用 Buffer::release() 释放或在对象销毁后使用
         */
        TPROPERTY(RTTRFuncName = "data", RTTRFuncType = "getter")
        Buffer getData() const;

        /**
         * \brief 从外部缓冲拷入矩阵数据并释放该缓冲内存（供 RTTR 属性反射使用）
         * \param [in] data : 输入数据缓冲；断言 data.DataSize == sizeof(mTuples)，拷入后内部通过 T3D_POD_SAFE_DELETE_ARRAY 释放 data.Data
         */
        TPROPERTY(RTTRFuncName = "data", RTTRFuncType = "setter")
        void setData(Buffer data);

        union alignas(16)
        {
            T m4x4[4][4];
            T mTuples[16];
        };
    };

    /**
     * \brief 标量左乘矩阵，计算各元素与标量的乘积
     * \tparam T : 矩阵元素的标量类型
     * \param [in] scalar : 标量乘数
     * \param [in] rkM : 被乘矩阵
     * \return 数乘后得到的新矩阵
     */
    template <typename T>
    TMatrix4<T> operator *(T scalar, const TMatrix4<T>& rkM);

    /**
     * \brief 四维行向量右乘矩阵 (rkV * rkM)
     * \tparam T : 向量与矩阵元素的标量类型
     * \param [in] rkV : 四维行向量
     * \param [in] rkM : 右乘的 4x4 矩阵
     * \return 变换后的四维向量，各分量为 rkV 与 rkM 对应列的点积
     */
    template <typename T>
    TVector4<T> operator *(const TVector4<T>& rkV, const TMatrix4<T>& rkM);
}


#include "T3DMatrix4.inl"


#endif  /*__T3D_MATRIX4_H__*/
