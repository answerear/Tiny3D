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

#ifndef __T3D_MATRIX3_H__
#define __T3D_MATRIX3_H__


#include "T3DMathPrerequisites.h"
#include "T3DMath.h"
#include "T3DVector3.h"


namespace Tiny3D
{
    /**
     * \brief 行主序存储的 3x3 矩阵，通过联合体将 9 元素一维数组与 3x3 二维数组共享同一段内存
     * \tparam [in] T : 矩阵元素的标量类型，实现中配合 TMath、TReal、TVector3 与 TRadian 使用
     */
    TSTRUCT()
    template <typename T>
    struct TMatrix3
    {
        TRTTI_FRIEND

    public:
        /**
         * \brief 默认构造函数，调用 makeZero() 将所有元素初始化为 T(0.0)
         */
        TMatrix3();

        /**
         * \brief 构造零矩阵或单位矩阵
         * \param [in] isZero : 为 true 时调用 makeZero() 初始化为零矩阵；为 false 时调用 makeIdentity() 初始化为单位矩阵
         */
        TMatrix3(bool isZero);

        /**
         * \brief 拷贝构造函数，按字节拷贝 other.mTuples 到本矩阵
         * \param [in] other : 源矩阵
         */
        TMatrix3(const TMatrix3 &other);

        /**
         * \brief 按行主序直接写入 9 个矩阵元素
         * \param [in] m00 : 第 0 行第 0 列元素
         * \param [in] m01 : 第 0 行第 1 列元素
         * \param [in] m02 : 第 0 行第 2 列元素
         * \param [in] m10 : 第 1 行第 0 列元素
         * \param [in] m11 : 第 1 行第 1 列元素
         * \param [in] m12 : 第 1 行第 2 列元素
         * \param [in] m20 : 第 2 行第 0 列元素
         * \param [in] m21 : 第 2 行第 1 列元素
         * \param [in] m22 : 第 2 行第 2 列元素
         */
        TMatrix3(T m00, T m01, T m02, T m10, T m11, T m12, 
            T m20, T m21, T m22);

        /**
         * \brief 从长度为 9 的数组按行主序或列主序读取元素构造矩阵
         * \param [in] tuple : 含 9 个元素的输入数组，实现不检查空指针
         * \param [in] isRowMajor : 为 true 时按行主序直接 memcpy 拷入；为 false 时按列主序转置为内部行主序存储
         */
        TMatrix3(T tuple[9], bool isRowMajor);

        /**
         * \brief 用三个三维向量作为列向量或行向量构造矩阵
         * \param [in] rkU : 第 0 列或第 0 行向量
         * \param [in] rkV : 第 1 列或第 1 行向量
         * \param [in] rkW : 第 2 列或第 2 行向量
         * \param [in] isColumns : 为 true 时将三个向量分别写入第 0、1、2 列；为 false 时分别写入第 0、1、2 行
         */
        TMatrix3(const TVector3<T> &rkU, const TVector3<T> &rkV, 
            const TVector3<T> &rkW, bool isColumns);

        /**
         * \brief 从三维向量数组的前 3 个元素按列或按行构造矩阵
         * \param [in] akV : 至少包含 3 个 TVector3<T> 元素的数组指针，实现不检查空指针或数组长度
         * \param [in] isColumns : 为 true 时将 akV[0..2] 作为第 0、1、2 列写入；为 false 时作为第 0、1、2 行写入
         */
        TMatrix3(const TVector3<T> *akV, bool isColumns);

        /**
         * \brief 构造对角矩阵，调用 makeDiagonal() 设置主对角线并将非对角元素置为 T(0.0)
         * \param [in] m00 : 第 0 行第 0 列对角元素
         * \param [in] m11 : 第 1 行第 1 列对角元素
         * \param [in] m22 : 第 2 行第 2 列对角元素
         */
        TMatrix3(T m00, T m11, T m22);

        /**
         * \brief 通过旋转轴与旋转弧度构造旋转矩阵，内部委托 fromAxisAngle()
         * \param [in] rkAxis : 旋转轴向量，实现中直接参与计算，不主动归一化
         * \param [in] rkRadians : 旋转弧度
         */
        TMatrix3(const TVector3<T> &rkAxis, const TRadian<T> &rkRadians);

        /**
         * \brief 通过两个向量的张量积 M = rkU * rkV^T 构造矩阵，内部委托 makeTensorProduct()
         * \param [in] rkU : 左向量（提供行分量）
         * \param [in] rkV : 右向量（提供列分量）
         */
        TMatrix3(const TVector3<T> &rkU, const TVector3<T> &rkV);

        /**
         * \brief 将矩阵全部 9 个元素设为 T(0.0)
         */
        TFUNCTION()
        void makeZero();
        
        /**
         * \brief 将矩阵设为单位矩阵（主对角线为 T(1.0)，其余元素为 T(0.0)）
         */
        TFUNCTION()
        void makeIdentity();
        
        /**
         * \brief 将矩阵设为对角矩阵，主对角线写入给定值，其余元素设为 T(0.0)
         * \param [in] m00 : 第 0 行第 0 列对角元素
         * \param [in] m11 : 第 1 行第 1 列对角元素
         * \param [in] m22 : 第 2 行第 2 列对角元素
         */
        TFUNCTION()
        void makeDiagonal(T m00, T m11, T m22);
        
        /**
         * \brief 将本矩阵设为两向量张量积 M = rkU * rkV^T，元素 (i, j) 为 rkU[i] * rkV[j]
         * \param [in] rkU : 左向量（提供行分量）
         * \param [in] rkV : 右向量（提供列分量）
         */
        TFUNCTION()
        void makeTensorProduct(const TVector3<T> &rkU, const TVector3<T> &rkV);

        /**
         * \brief 按罗德里格斯公式由旋转轴与旋转弧度生成旋转矩阵（假定 rkAxis 为单位向量）
         * \param [in] rkAxis : 旋转轴向量，实现中不主动归一化，非单位向量会导致结果非正交
         * \param [in] radians : 旋转弧度
         */
        TFUNCTION()
        void fromAxisAngle(const TVector3<T> &rkAxis, const TRadian<T> &radians);
        
        /**
         * \brief 从矩阵提取旋转轴与旋转弧度（以当前矩阵为旋转矩阵，实现中不校验正交性）
         * \param [out] rAxis : 输出单位旋转轴；旋转角为 0 时设为 (1, 0, 0)；在 (0, PI) 内取反对称差向量并归一化
         * \param [out] rRadians : 输出旋转弧度，由 acos(0.5 * (trace - 1)) 求得，落在 [0, PI] 区间
         * \note 实现直接对 0.5 * (trace - 1) 调用 TMath<T>::acos（未对 [-1, 1] 钳制），迹越界时可能产生 NaN；
         *       角度为 PI 时按最大对角元开方求解轴分量，未对分母做除零检查。
         */
        TFUNCTION()
        void toAxisAngle(TVector3<T> &rAxis, TRadian<T> &rRadians) const;

        // 获取矩阵元素数组首地址.
        //operator const T *() const;
        //operator T *();

        /**
         * \brief 获取指定行的只读首元素指针
         * \param [in] row : 行索引（有效范围 0..2），通过 T3D_ASSERT 断言检查越界
         * \return 指向 m3x3[row] 首元素的只读指针
         */
        const T *operator [](size_t row) const;

        /**
         * \brief 获取指定行的可写首元素指针
         * \param [in] row : 行索引（有效范围 0..2），通过 T3D_ASSERT 断言检查越界
         * \return 指向 m3x3[row] 首元素的可写指针
         */
        T *operator [](size_t row);

        /**
         * \brief 按行列下标获取矩阵元素的副本
         * \param [in] row : 行索引（有效范围 0..2），通过 T3D_ASSERT 断言检查越界
         * \param [in] col : 列索引（有效范围 0..2），通过 T3D_ASSERT 断言检查越界
         * \return 位于 (row, col) 的元素值
         */
        T operator ()(size_t row, size_t col) const;

        /**
         * \brief 按行列下标获取矩阵元素的可写引用
         * \param [in] row : 行索引（有效范围 0..2），通过 T3D_ASSERT 断言检查越界
         * \param [in] col : 列索引（有效范围 0..2），通过 T3D_ASSERT 断言检查越界
         * \return 位于 (row, col) 的元素引用
         */
        T &operator ()(size_t row, size_t col);

        /**
         * \brief 用三维向量覆盖写入指定行的 3 个元素
         * \param [in] row : 行索引（有效范围 0..2），通过 T3D_ASSERT 断言检查越界
         * \param [in] rkV : 待写入的行向量
         */
        TFUNCTION()
        void setRow(size_t row, const TVector3<T> &rkV);

        /**
         * \brief 以三维向量形式返回指定行的 3 个元素
         * \param [in] row : 行索引（有效范围 0..2），通过 T3D_ASSERT 断言检查越界
         * \return 由该行 3 个元素构造的 TVector3<T>
         */
        TFUNCTION()
        TVector3<T> getRow(size_t row) const;

        /**
         * \brief 用三维向量覆盖写入指定列的 3 个元素
         * \param [in] col : 列索引（有效范围 0..2），通过 T3D_ASSERT 断言检查越界
         * \param [in] rkV : 待写入的列向量
         */
        TFUNCTION()
        void setColumn(size_t col, const TVector3<T> &rkV);

        /**
         * \brief 以三维向量形式返回指定列的 3 个元素
         * \param [in] col : 列索引（有效范围 0..2），通过 T3D_ASSERT 断言检查越界
         * \return 由该列 3 个元素构造的 TVector3<T>
         */
        TFUNCTION()
        TVector3<T> getColumn(size_t col) const;

        /**
         * \brief 将内部行主序元素按列主序拷贝到输出数组
         * \param [out] columns : 至少可容纳 9 个 T 元素的输出缓冲区，实现不检查空指针
         */
        TFUNCTION()
        void getColumnMajor(T *columns) const;

        /**
         * \brief 拷贝赋值运算符，按字节将 other.mTuples 复制到本矩阵
         * \param [in] other : 源矩阵
         * \return 本矩阵自身引用
         */
        TMatrix3 &operator =(const TMatrix3 &other);

        /**
         * \brief 按内存字节比较两矩阵是否完全相等（委托 compareArrays()）
         * \param [in] other : 待比较矩阵
         * \return memcmp 返回 0 时返回 true，否则返回 false
         * \note 不使用浮点误差容差，按原始内存字节比较。
         */
        bool operator ==(const TMatrix3 &other) const;

        /**
         * \brief 按内存字节比较两矩阵是否不相等（委托 compareArrays()）
         * \param [in] other : 待比较矩阵
         * \return memcmp 返回值非 0 时返回 true，否则返回 false
         */
        bool operator !=(const TMatrix3 &other) const;

        /**
         * \brief 按内存字节字典序比较本矩阵是否小于 other（委托 compareArrays()）
         * \param [in] other : 待比较矩阵
         * \return memcmp 返回值小于 0 时返回 true，否则返回 false
         */
        bool operator <(const TMatrix3 &other) const;

        /**
         * \brief 按内存字节字典序比较本矩阵是否小于等于 other（委托 compareArrays()）
         * \param [in] other : 待比较矩阵
         * \return memcmp 返回值小于等于 0 时返回 true，否则返回 false
         */
        bool operator <=(const TMatrix3 &other) const;

        /**
         * \brief 按内存字节字典序比较本矩阵是否大于 other（委托 compareArrays()）
         * \param [in] other : 待比较矩阵
         * \return memcmp 返回值大于 0 时返回 true，否则返回 false
         */
        bool operator >(const TMatrix3 &other) const;

        /**
         * \brief 按内存字节字典序比较本矩阵是否大于等于 other（委托 compareArrays()）
         * \param [in] other : 待比较矩阵
         * \return memcmp 返回值大于等于 0 时返回 true，否则返回 false
         */
        bool operator >=(const TMatrix3 &other) const;

        /**
         * \brief 矩阵加法，逐元素相加后返回新矩阵
         * \param [in] other : 右操作数矩阵
         * \return 各对应元素相加得到的新矩阵
         */
        TMatrix3 operator +(const TMatrix3 &other) const;

        /**
         * \brief 矩阵减法，逐元素相减后返回新矩阵
         * \param [in] other : 右操作数矩阵
         * \return 本矩阵减去 other 后得到的新矩阵
         */
        TMatrix3 operator -(const TMatrix3 &other) const;

        /**
         * \brief 矩阵乘法，计算 (*this) * other 并返回新矩阵
         * \param [in] other : 右乘矩阵
         * \return 矩阵乘积结果
         */
        TMatrix3 operator *(const TMatrix3 &other) const;

        /**
         * \brief 矩阵右乘标量，逐元素乘以 scalar 后返回新矩阵
         * \param [in] scalar : 标量乘数
         * \return 缩放后的新矩阵
         */
        TMatrix3 operator *(T scalar) const;

        /**
         * \brief 矩阵除以标量，逐元素除以 scalar 后返回新矩阵
         * \param [in] scalar : 标量除数
         * \return scalar 不等于 TReal<T>::ZERO 时返回逐元素相除后的新矩阵；等于 TReal<T>::ZERO 时返回 ZERO
         */
        TMatrix3 operator /(T scalar) const;

        /**
         * \brief 一元取反运算符，返回各元素取负后的新矩阵
         * \return 各元素取相反数后的新矩阵
         */
        TMatrix3 operator -() const;

        /**
         * \brief 就地矩阵加法，将 other 各元素累加到本矩阵
         * \param [in] other : 右操作数矩阵
         * \return 本矩阵自身引用
         */
        TMatrix3 &operator +=(const TMatrix3 &other);

        /**
         * \brief 就地矩阵减法，从本矩阵各元素中减去 other 对应元素
         * \param [in] other : 右操作数矩阵
         * \return 本矩阵自身引用
         */
        TMatrix3 &operator -=(const TMatrix3 &other);

        /**
         * \brief 就地标量乘法，将本矩阵各元素乘以 scalar
         * \param [in] scalar : 标量乘数
         * \return 本矩阵自身引用
         */
        TMatrix3 &operator *=(T scalar);

        /**
         * \brief 就地标量除法，按 scalar 缩放本矩阵；除数为零时清零
         * \param [in] scalar : 标量除数；等于 TReal<T>::ZERO 时调用 makeZero() 将本矩阵置零
         * \return 本矩阵自身引用
         */
        TMatrix3 &operator /=(T scalar);

        /**
         * \brief 矩阵左乘列向量 M * rkV，将每行与 rkV 做点积
         * \param [in] rkV : 右侧列向量
         * \return 变换后的三维向量
         */
        TVector3<T> operator *(const TVector3<T> &rkV) const;

        /**
         * \brief 返回本矩阵的转置矩阵 M^T（不修改本矩阵）
         * \return 转置后的新矩阵
         */
        TFUNCTION()
        TMatrix3 transpose() const;

        /**
         * \brief 计算本矩阵转置与另一矩阵的乘积 M^T * other
         * \param [in] other : 右乘矩阵
         * \return M^T * other 的乘积矩阵
         */
        TFUNCTION()
        TMatrix3 transposeTimes(const TMatrix3 &other) const;

        /**
         * \brief 计算本矩阵与另一矩阵转置的乘积 M * other^T
         * \param [in] other : 转置后参与右乘的矩阵
         * \return M * other^T 的乘积矩阵
         */
        TFUNCTION()
        TMatrix3 timesTranspose(const TMatrix3 &other) const;

        /**
         * \brief 使用伴随矩阵与行列式计算逆矩阵（不修改本矩阵）
         * \return 行列式绝对值不为 TReal<T>::ZERO 时返回逆矩阵；为 TReal<T>::ZERO（奇异矩阵）时返回 ZERO
         * \note 奇异判定采用 TMath<T>::abs(det) == TReal<T>::ZERO 精确比较，未使用 EPSILON 容差。
         */
        TFUNCTION()
        TMatrix3 inverse() const;

        /**
         * \brief 计算本矩阵的伴随矩阵（代数余子式矩阵的转置）
         * \return 伴随矩阵
         */
        TFUNCTION()
        TMatrix3 adjoint() const;

        /**
         * \brief 按第一行代数余子式展开计算 3x3 矩阵的行列式
         * \return 矩阵的行列式标量值
         */
        TFUNCTION()
        T determinant() const;

        /**
         * \brief 计算二次型 rkU^T * M * rkV
         * \param [in] rkU : 左侧向量
         * \param [in] rkV : 右侧向量
         * \return rkU 与 ((*this) * rkV) 的点积结果
         */
        TFUNCTION()
        T qform(const TVector3<T> &rkU, const TVector3<T> &rkV) const;

        /**
         * \brief 计算本矩阵右乘对角矩阵 M * diag(rkDiag)，第 j 列各元素分别乘以 rkDiag[j]
         * \param [in] rkDiag : 提供对角线三个元素的三维向量
         * \return 乘积结果矩阵
         */
        TFUNCTION()
        TMatrix3 timesDiagonal(const TVector3<T> &rkDiag) const;

        /**
         * \brief 计算对角矩阵左乘本矩阵 diag(rkDiag) * M，第 i 行各元素分别乘以 rkDiag[i]
         * \param [in] rkDiag : 提供对角线三个元素的三维向量
         * \return 乘积结果矩阵
         */
        TFUNCTION()
        TMatrix3 diagonalTimes(const TVector3<T> &rkDiag) const;

        /**
         * \brief 使用 Gram-Schmidt 算法就地对矩阵的三列向量进行标准正交化
         * \note 实现直接以列向量长度作除数，未检查零长度或列向量线性相关导致的除零问题；也不保证结果行列式为 +1。
         */
        TFUNCTION()
        void orthonormalize();

        // 以下欧拉角分解/合成接口所用的单轴旋转矩阵约定（正交旋转矩阵）：
        //
        //        +-                       -+
        //        |    1       0       0    |
        // R(x) = |    0     cos(x) -sin(x) |
        //        |    0     sin(x)  cos(x) |
        //        +-                       -+
        //
        //        +-                       -+
        //        |  cos(y)    0     sin(y) |
        // R(y) = |    0       1       0    |
        //        | -sin(y)    0     cos(y) |
        //        +-                       -+
        //
        //        +-                       -+
        //        |  cos(z) -sin(z)    0    |
        // R(z) = |  sin(z)  cos(z)    0    |
        //        |    0       0       1    |
        //        +-                       -+

        /**
         * \brief 按 M = Rx(rkPitch) * Ry(rkYaw) * Rz(rkRoll) 构造欧拉角旋转矩阵
         * \param [in] rkPitch : 绕 X 轴的旋转弧度
         * \param [in] rkYaw : 绕 Y 轴的旋转弧度
         * \param [in] rkRoll : 绕 Z 轴的旋转弧度
         */
        TFUNCTION()
        void fromEulerAnglesXYZ(
            const TRadian<T> &rkPitch, 
            const TRadian<T> &rkYaw, 
            const TRadian<T> &rkRoll);

        /**
         * \brief 按 M = Rx(rkPitch) * Rz(rkRoll) * Ry(rkYaw) 构造欧拉角旋转矩阵
         * \param [in] rkPitch : 绕 X 轴的旋转弧度
         * \param [in] rkRoll : 绕 Z 轴的旋转弧度
         * \param [in] rkYaw : 绕 Y 轴的旋转弧度
         */
        TFUNCTION()
        void fromEulerAnglesXZY(
            const TRadian<T> &rkPitch, 
            const TRadian<T> &rkRoll, 
            const TRadian<T> &rkYaw);

        /**
         * \brief 按 M = Ry(rkYaw) * Rx(rkPitch) * Rz(rkRoll) 构造欧拉角旋转矩阵
         * \param [in] rkYaw : 绕 Y 轴的旋转弧度
         * \param [in] rkPitch : 绕 X 轴的旋转弧度
         * \param [in] rkRoll : 绕 Z 轴的旋转弧度
         */
        TFUNCTION()
        void fromEulerAnglesYXZ(
            const TRadian<T> &rkYaw, 
            const TRadian<T> &rkPitch, 
            const TRadian<T> &rkRoll);

        /**
         * \brief 按 M = Ry(rkYaw) * Rz(rkRoll) * Rx(rkPitch) 构造欧拉角旋转矩阵
         * \param [in] rkYaw : 绕 Y 轴的旋转弧度
         * \param [in] rkRoll : 绕 Z 轴的旋转弧度
         * \param [in] rkPitch : 绕 X 轴的旋转弧度
         */
        TFUNCTION()
        void fromEulerAnglesYZX(
            const TRadian<T> &rkYaw, 
            const TRadian<T> &rkRoll, 
            const TRadian<T> &rkPitch);

        /**
         * \brief 按 M = Rz(rkRoll) * Rx(rkPitch) * Ry(rkYaw) 构造欧拉角旋转矩阵
         * \param [in] rkRoll : 绕 Z 轴的旋转弧度
         * \param [in] rkPitch : 绕 X 轴的旋转弧度
         * \param [in] rkYaw : 绕 Y 轴的旋转弧度
         */
        TFUNCTION()
        void fromEulerAnglesZXY(
            const TRadian<T> &rkRoll, 
            const TRadian<T> &rkPitch, 
            const TRadian<T> &rkYaw);

        /**
         * \brief 按 M = Rz(krRoll) * Ry(rkYaw) * Rx(rkPitch) 构造欧拉角旋转矩阵
         * \param [in] krRoll : 绕 Z 轴的旋转弧度
         * \param [in] rkYaw : 绕 Y 轴的旋转弧度
         * \param [in] rkPitch : 绕 X 轴的旋转弧度
         */
        TFUNCTION()
        void fromEulerAnglesZYX(
            const TRadian<T> &krRoll, 
            const TRadian<T> &rkYaw, 
            const TRadian<T> &rkPitch);

        /**
         * \brief 按 M = Rx(rPitch) * Ry(rYaw) * Rz(rRoll) 分解提取欧拉角（不校验矩阵正交性）
         * \param [out] rPitch : 输出绕 X 轴旋转弧度；万向锁分支下固定 rRoll 为 0 后反解
         * \param [out] rYaw : 输出绕 Y 轴旋转弧度，由 asin(m[0][2]) 求得
         * \param [out] rRoll : 输出绕 Z 轴旋转弧度；万向锁分支下置为 0
         * \return rYaw 严格落在 (-PI/2, PI/2) 内（解唯一）时返回 true；处于 ±PI/2 万向锁分支（解不唯一）时返回 false
         * \note 实现直接调用 TMath<T>::asin（未对 [-1, 1] 钳制），若矩阵未正交化且元素越界可能产生 NaN。
         */
        TFUNCTION()
        bool toEulerAnglesXYZ(TRadian<T> &rPitch, TRadian<T> &rYaw, TRadian<T> &rRoll) const;

        /**
         * \brief 按 M = Rx(rPitch) * Rz(rRoll) * Ry(rYaw) 分解提取欧拉角（不校验矩阵正交性）
         * \param [out] rPitch : 输出绕 X 轴旋转弧度；万向锁分支下固定 rYaw 为 0 后反解
         * \param [out] rRoll : 输出绕 Z 轴旋转弧度，由 asin(-m[0][1]) 求得
         * \param [out] rYaw : 输出绕 Y 轴旋转弧度；万向锁分支下置为 0
         * \return rRoll 严格落在 (-PI/2, PI/2) 内（解唯一）时返回 true；处于 ±PI/2 万向锁分支（解不唯一）时返回 false
         * \note 实现直接调用 TMath<T>::asin（未对 [-1, 1] 钳制），若矩阵未正交化且元素越界可能产生 NaN。
         */
        TFUNCTION()
        bool toEulerAnglesXZY(TRadian<T> &rPitch, TRadian<T> &rRoll, TRadian<T> &rYaw) const;

        /**
         * \brief 按 M = Ry(rYaw) * Rx(rPitch) * Rz(rRoll) 分解提取欧拉角（不校验矩阵正交性）
         * \param [out] rYaw : 输出绕 Y 轴旋转弧度；万向锁分支下固定 rRoll 为 0 后反解
         * \param [out] rPitch : 输出绕 X 轴旋转弧度，由 asin(-m[1][2]) 求得
         * \param [out] rRoll : 输出绕 Z 轴旋转弧度；万向锁分支下置为 0
         * \return rPitch 严格落在 (-PI/2, PI/2) 内（解唯一）时返回 true；处于 ±PI/2 万向锁分支（解不唯一）时返回 false
         * \note 实现直接调用 TMath<T>::asin（未对 [-1, 1] 钳制），若矩阵未正交化且元素越界可能产生 NaN。
         */
        TFUNCTION()
        bool toEulerAnglesYXZ(TRadian<T> &rYaw, TRadian<T> &rPitch, TRadian<T> &rRoll) const;

        /**
         * \brief 按 M = Ry(rYaw) * Rz(rRoll) * Rx(rPitch) 分解提取欧拉角（不校验矩阵正交性）
         * \param [out] rYaw : 输出绕 Y 轴旋转弧度；万向锁分支下固定 rPitch 为 0 后反解
         * \param [out] rRoll : 输出绕 Z 轴旋转弧度，由 asin(m[1][0]) 求得
         * \param [out] rPitch : 输出绕 X 轴旋转弧度；万向锁分支下置为 0
         * \return rRoll 严格落在 (-PI/2, PI/2) 内（解唯一）时返回 true；处于 ±PI/2 万向锁分支（解不唯一）时返回 false
         * \note 实现直接调用 TMath<T>::asin（未对 [-1, 1] 钳制），若矩阵未正交化且元素越界可能产生 NaN。
         */
        TFUNCTION()
        bool toEulerAnglesYZX(TRadian<T> &rYaw, TRadian<T> &rRoll, TRadian<T> &rPitch) const;

        /**
         * \brief 按 M = Rz(rRoll) * Rx(rPitch) * Ry(rYaw) 分解提取欧拉角（不校验矩阵正交性）
         * \param [out] rRoll : 输出绕 Z 轴旋转弧度；万向锁分支下固定 rYaw 为 0 后反解
         * \param [out] rPitch : 输出绕 X 轴旋转弧度，由 asin(m[2][1]) 求得
         * \param [out] rYaw : 输出绕 Y 轴旋转弧度；万向锁分支下置为 0
         * \return rPitch 严格落在 (-PI/2, PI/2) 内（解唯一）时返回 true；处于 ±PI/2 万向锁分支（解不唯一）时返回 false
         * \note 实现直接调用 TMath<T>::asin（未对 [-1, 1] 钳制），若矩阵未正交化且元素越界可能产生 NaN。
         */
        TFUNCTION()
        bool toEulerAnglesZXY(TRadian<T> &rRoll, TRadian<T> &rPitch, TRadian<T> &rYaw) const;

        /**
         * \brief 按 M = Rz(rRoll) * Ry(rYaw) * Rx(rPitch) 分解提取欧拉角（不校验矩阵正交性）
         * \param [out] rRoll : 输出绕 Z 轴旋转弧度；万向锁分支下固定 rPitch 为 0 后反解
         * \param [out] rYaw : 输出绕 Y 轴旋转弧度，由 asin(-m[2][0]) 求得
         * \param [out] rPitch : 输出绕 X 轴旋转弧度；万向锁分支下置为 0
         * \return rYaw 严格落在 (-PI/2, PI/2) 内（解唯一）时返回 true；处于 ±PI/2 万向锁分支（解不唯一）时返回 false
         * \note 实现直接调用 TMath<T>::asin（未对 [-1, 1] 钳制），若矩阵未正交化且元素越界可能产生 NaN。
         */
        TFUNCTION()
        bool toEulerAnglesZYX(TRadian<T> &rRoll, TRadian<T> &rYaw, TRadian<T> &rPitch) const;

        /**
         * \brief 通过 Gram-Schmidt QR 分解将矩阵拆分为旋转矩阵 rQ、缩放向量 rD 与切变向量 rU（M = rQ * D * U）
         * \param [out] rQ : 输出正交旋转矩阵；若正交化后行列式小于 TReal<T>::ZERO 则全元素取反，以保证行列式为 +1
         * \param [out] rD : 输出缩放对角元素向量，依次为上三角矩阵 R 的对角元 (r00, r11, r22)
         * \param [out] rU : 输出切变因子向量，依次为 (r01 / r00, r02 / r00, r12 / r11)
         * \note 实现中对列向量调用 TMath<T>::invSqrt 且切变计算直接除以 rD[0] 与 rD[1]，未对零列、奇异或零缩放做除零保护。
         */
        TFUNCTION()
        void QDUDecomposition(TMatrix3 &rQ, TVector3<T> &rD, TVector3<T> &rU) const;

        /**
         * \brief 构造左手坐标系朝向矩阵，将右向量 U、上向量 V、前向向量 N 分别写入第 0、1、2 列
         * \param [in] eye : 观察者位置
         * \param [in] at : 目标观察点，N 取 (at - eye) 归一化结果
         * \param [in] up : 参考上方向，U = normalize(normalize(up) x N)，V = normalize(N x U)
         * \note 当 eye 与 at 重合或 up 与视线共线时，TVector3::normalize() 会将退化向量置零，不会报错或回退。
         */
        TFUNCTION()
        void lookAt_LH(const TVector3<T> &eye, const TVector3<T> &at, const TVector3<T> &up);

        /**
         * \brief 构造右手坐标系朝向矩阵，将右向量 U、上向量 V、反视线向量 N 分别写入第 0、1、2 列
         * \param [in] eye : 观察者位置，N 取 (eye - at) 归一化结果
         * \param [in] at : 目标观察点
         * \param [in] up : 参考上方向，U = normalize(normalize(up) x N)，V = normalize(N x U)
         * \note 当 eye 与 at 重合或 up 与视线共线时，TVector3::normalize() 会将退化向量置零，不会报错或回退。
         */
        TFUNCTION()
        void lookAt_RH(const TVector3<T> &eye, const TVector3<T> &at, const TVector3<T> &up);

        /**
         * \brief 将矩阵 9 个元素格式化为调试字符串
         * \param [in] newline : 为 true 时按 3x3 行列输出并在每行末尾追加换行；为 false 时单行以空格分隔输出全部 9 个元素
         * \return 格式化后的调试字符串
         */
        String getDebugString(bool newline = false) const;
        
    public:
        /// 零矩阵，全部 9 个元素均为 T(0.0)
        static const TMatrix3 ZERO;
        /// 单位矩阵，主对角线元素为 T(1.0)，其余元素为 T(0.0)
        static const TMatrix3 IDENTITY;

    private:
        /**
         * \brief 按原始字节比较两个矩阵的 mTuples 数组
         * \param [in] other : 待比较的另一个矩阵
         * \return memcmp(mTuples, other.mTuples, sizeof(mTuples)) 的返回值（0 表示按字节完全一致）
         */
        int32_t compareArrays(const TMatrix3 &other) const;

    private:
        /**
         * \brief 获取指向内部元素缓冲区的非拥有 Buffer 描述（供 RTTR 属性读取使用）
         * \return Data 指向本矩阵 mTuples 首地址、DataSize 为 sizeof(mTuples) 的 Buffer（不拷贝数据，不转移所有权）
         */
        TPROPERTY(RTTRFuncName="data", RTTRFuncType="getter")
        Buffer getData() const;

        /**
         * \brief 从 Buffer 拷贝元素数据写入 mTuples，并在拷贝后释放 data.Data（供 RTTR 属性写入使用）
         * \param [in] data : 输入数据缓冲；通过 T3D_ASSERT 断言 data.DataSize == sizeof(mTuples)
         * \note 实现未判空 data.Data 即执行 memcpy，随后调用 T3D_SAFE_DELETE_ARRAY(data.Data) 释放该数组内存，
         *       因此传入缓冲必须以数组 new 分配且调用后不可再使用。
         */
        TPROPERTY(RTTRFuncName="data", RTTRFuncType="setter")
        void setData(Buffer data);
        
        union
        {
            T    mTuples[9];
            T    m3x3[3][3];
        };
    };

    /**
     * \brief 标量左乘矩阵，内部委托 rkM * scalar
     * \tparam [in] T : 矩阵元素的标量类型
     * \param [in] scalar : 左侧标量乘数
     * \param [in] rkM : 右侧矩阵
     * \return 各元素乘以 scalar 后的新矩阵
     */
    template <typename T>
    TMatrix3<T> operator *(T scalar, const TMatrix3<T> &rkM);

    /**
     * \brief 行向量右乘矩阵（rkV * rkM），将 rkV 与 rkM 的每一列做点积
     * \tparam [in] T : 向量与矩阵元素的标量类型
     * \param [in] rkV : 左侧行向量
     * \param [in] rkM : 右侧矩阵
     * \return 变换后的三维向量
     */
    template <typename T>
    TVector3<T> operator *(const TVector3<T> &rkV, const TMatrix3<T> &rkM);
}


#include "T3DMatrix3.inl"


#endif  /*__T3D_MATRIX3_H__*/
