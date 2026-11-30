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

#ifndef __T3D_MATRIX2_H__
#define __T3D_MATRIX2_H__


#include "T3DMathPrerequisites.h"
#include "T3DMath.h"
#include "T3DVector2.h"


namespace Tiny3D
{
    /**
     * \brief 2×2 矩阵，四个元素在 mTuples 里按行优先连续存放，顺序为 m00、m01、m10、m11
     * \tparam [in] T : 元素标量。实现里用 T(0.0)、T(1.0) 赋值，做四则运算，与 TReal<T>::ZERO 比较，并调用 TMath<T> 的 cos、sin、atan2、sqrt
     */
    TSTRUCT()
    template <typename T>
    struct TMatrix2
    {
        TRTTI_FRIEND

    public:
        /**
         * \brief 调用 makeZero，四个元素都写成 T(0.0)
         */
        TMatrix2();
        /**
         * \brief isZero 为 true 时调用 makeZero，否则调用 makeIdentity
         * \param [in] isZero : true 得到全零矩阵；false 得到对角线为 T(1.0)、非对角为 T(0.0) 的矩阵
         */
        TMatrix2(bool isZero);
        /**
         * \brief 用 memcpy 把 other 的四个元素拷进 mTuples
         * \param [in] other : 源矩阵
         */
        TMatrix2(const TMatrix2 &other);
        /**
         * \brief 按行优先把四个参数写入 m00、m01、m10、m11
         * \param [in] m00 : 第一行第一列，写入 mTuples[0]
         * \param [in] m01 : 第一行第二列，写入 mTuples[1]
         * \param [in] m10 : 第二行第一列，写入 mTuples[2]
         * \param [in] m11 : 第二行第二列，写入 mTuples[3]
         */
        TMatrix2(T m00, T m01, T m10, T m11);
        /**
         * \brief 从四个标量的数组填入矩阵，isRowMajor 决定数组顺序
         * \param [in] tuple : 四个元素，不检查空指针
         * \param [in] isRowMajor : true 时按原顺序 memcpy；false 时把数组当作列优先 [m00, m10, m01, m11]，分别写入 mTuples[0]、mTuples[2]、mTuples[1]、mTuples[3]
         */
        TMatrix2(T tuple[4], bool isRowMajor);
        /**
         * \brief 用两个向量填满矩阵，isColumns 决定它们是列还是行
         * \param [in] rkU : isColumns 为 true 时作为第 0 列，否则作为第 0 行
         * \param [in] rkV : isColumns 为 true 时作为第 1 列，否则作为第 1 行
         * \param [in] isColumns : true 时 m00、m10 取自 rkU，m01、m11 取自 rkV；false 时第一行是 rkU，第二行是 rkV
         */
        TMatrix2(const TVector2<T> &rkU, const TVector2<T> &rkV, bool isColumns);
        /**
         * \brief 从连续两个向量填满矩阵，isColumns 决定按列还是按行
         * \param [in] akV : 读取 akV[0] 与 akV[1]，不检查空指针
         * \param [in] isColumns : true 时这两个向量是第 0、1 列；false 时是第 0、1 行
         */
        TMatrix2(const TVector2<T> *akV, bool isColumns);
        /**
         * \brief 调用 makeDiagonal，对角元为 m00 与 m11，非对角元为 T(0.0)
         * \param [in] m00 : 写入 mTuples[0]
         * \param [in] m11 : 写入 mTuples[3]
         */
        TMatrix2(T m00, T m11);
        /**
         * \brief 调用 fromAngle，写成 [[cos θ, -sin θ], [sin θ, cos θ]]
         * \param [in] rkRadians : 传给 TMath<T>::cos 与 TMath<T>::sin 的弧度
         */
        TMatrix2(const TRadian<T> &rkRadians);
        /**
         * \brief 调用 makeTensorProduct，元素 (i, j) 写成 rkU[i] * rkV[j]
         * \param [in] rkU : 外积左向量，使用 [0] 和 [1]
         * \param [in] rkV : 外积右向量，使用 [0] 和 [1]
         */
        TMatrix2(const TVector2<T> &rkU, const TVector2<T> &rkV);

        /**
         * \brief 就地把四个元素都写成 T(0.0)
         */
        TFUNCTION()
        void makeZero();

        /**
         * \brief 就地写成对角线 T(1.0)、非对角 T(0.0)
         */
        TFUNCTION()
        void makeIdentity();

        /**
         * \brief 就地写成对角矩阵，两个非对角元为 T(0.0)
         * \param [in] m00 : 写入 mTuples[0]
         * \param [in] m11 : 写入 mTuples[3]
         */
        TFUNCTION()
        void makeDiagonal(T m00, T m11);

        /**
         * \brief 就地写成外积，位置 (i, j) 为 rkU[i] * rkV[j]
         * \param [in] rkU : 左向量，使用 [0] 和 [1]
         * \param [in] rkV : 右向量，使用 [0] 和 [1]
         */
        TFUNCTION()
        void makeTensorProduct(const TVector2<T> &rkU, const TVector2<T> &rkV);

        /**
         * \brief 就地写成 [[cos θ, -sin θ], [sin θ, cos θ]]
         * \param [in] radians : 传给 TMath<T>::cos 与 TMath<T>::sin。cos 写入 mTuples[0] 和 mTuples[3]，sin 写入 mTuples[2]，其相反数写入 mTuples[1]
         */
        TFUNCTION()
        void fromAngle(const TRadian<T> &radians);

        /**
         * \brief 用 atan2(mTuples[2], mTuples[0]) 得到弧度
         * \return TMath<T>::atan2(mTuples[2], mTuples[0])
         */
        TFUNCTION()
        TRadian<T> toAngle() const;

        /**
         * \brief 返回内部四个元素的常量指针
         * \return 指向 mTuples 的 const T *，顺序为 m00、m01、m10、m11
         */
        operator const T *() const;
        /**
         * \brief 返回内部四个元素的可写指针
         * \return 指向 mTuples 的 T *，通过它写入会直接改矩阵
         */
        operator T *();

        /**
         * \brief 返回指定行两个元素的常量起始地址
         * \param [in] row : 行号。T3D_DEBUG 下断言 0 <= row < 2
         * \return &mTuples[row << 1]
         * \note 非调试构建中 T3D_ASSERT 为空宏，越界时仍按 row << 1 计算地址
         */
        const T *operator [](int32_t row) const;
        /**
         * \brief 返回指定行两个元素的可写起始地址
         * \param [in] row : 行号。T3D_DEBUG 下断言 0 <= row < 2
         * \return 可写的 &mTuples[row << 1]
         * \note 非调试构建中 T3D_ASSERT 为空宏，越界时仍返回该地址
         */
        T *operator [](int32_t row);

        /**
         * \brief 按行、列读取一个元素的副本
         * \param [in] row : 行号。T3D_DEBUG 下与 col 一起断言都在 [0, 2)
         * \param [in] col : 列号
         * \return mTuples[(row << 1) + col] 的值
         * \note 非调试构建中 T3D_ASSERT 为空宏，越界时仍按下标读取
         */
        T operator ()(int32_t row, int32_t col) const;
        /**
         * \brief 按行、列返回元素的引用
         * \param [in] row : 行号。T3D_DEBUG 下与 col 一起断言都在 [0, 2)
         * \param [in] col : 列号
         * \return mTuples[(row << 1) + col] 的引用
         * \note 非调试构建中 T3D_ASSERT 为空宏，越界时仍返回该引用
         */
        T &operator ()(int32_t row, int32_t col);

        /**
         * \brief 把 rkV 的两个分量写入指定行
         * \param [in] row : 行号。T3D_DEBUG 下断言 0 <= row < 2
         * \param [in] rkV : rkV[0] 写入该行第 0 列，rkV[1] 写入第 1 列
         * \note 非调试构建中 T3D_ASSERT 为空宏，越界时仍从 row << 1 起写两个元素
         */
        TFUNCTION()
        void setRow(int32_t row, const TVector2<T> &rkV);

        /**
         * \brief 用指定行的两个元素构造向量并返回
         * \param [in] row : 行号。T3D_DEBUG 下断言 0 <= row < 2
         * \return TVector2(mTuples[row << 1], mTuples[(row << 1) + 1])
         * \note 非调试构建中 T3D_ASSERT 为空宏，越界时仍读这两个元素
         */
        TFUNCTION()
        TVector2<T> getRow(int32_t row) const;

        /**
         * \brief 把 rkV 的两个分量写入指定列
         * \param [in] col : 列号。T3D_DEBUG 下断言 0 <= col < 2
         * \param [in] rkV : rkV[0] 写入 mTuples[col]，rkV[1] 写入 mTuples[2 + col]
         * \note 非调试构建中 T3D_ASSERT 为空宏，越界时仍写这两个位置
         */
        TFUNCTION()
        void setColumn(int32_t col, const TVector2<T> &rkV);

        /**
         * \brief 用指定列的两个元素构造向量并返回
         * \param [in] col : 列号。T3D_DEBUG 下断言 0 <= col < 2
         * \return TVector2(mTuples[col], mTuples[2 + col])
         * \note 非调试构建中 T3D_ASSERT 为空宏，越界时仍读这两个位置
         */
        TFUNCTION()
        TVector2<T> getColumn(int32_t col) const;

        /**
         * \brief 按列优先把四个元素写到调用方缓冲
         * \param [out] columns : 写入四个标量，顺序为 m00、m10、m01、m11。不检查空指针
         */
        TFUNCTION()
        void getColumnMajor(T *columns) const;

        /**
         * \brief 用 memcpy 把 other 的四个元素覆盖到本矩阵
         * \param [in] other : 源矩阵
         * \return *this
         * \note 没有自赋值分支，直接对 mTuples 做 memcpy
         */
        TMatrix2 &operator =(const TMatrix2 &other);

        /**
         * \brief 用 memcmp 判断两个矩阵的元素内存是否相同
         * \param [in] other : 比较对象
         * \return compareArrays(other) == 0
         */
        bool operator ==(const TMatrix2 &other) const;
        /**
         * \brief 用 memcmp 判断两个矩阵的元素内存是否有差异
         * \param [in] other : 比较对象
         * \return compareArrays(other) != 0
         */
        bool operator !=(const TMatrix2 &other) const;
        /**
         * \brief 按 memcmp 的结果判断本矩阵是否更小
         * \param [in] other : 比较对象
         * \return compareArrays(other) < 0
         */
        bool operator <(const TMatrix2 &other) const;
        /**
         * \brief 按 memcmp 的结果判断本矩阵是否更小或相同
         * \param [in] other : 比较对象
         * \return compareArrays(other) <= 0
         */
        bool operator <=(const TMatrix2 &other) const;
        /**
         * \brief 按 memcmp 的结果判断本矩阵是否更大
         * \param [in] other : 比较对象
         * \return compareArrays(other) > 0
         */
        bool operator >(const TMatrix2 &other) const;
        /**
         * \brief 按 memcmp 的结果判断本矩阵是否更大或相同
         * \param [in] other : 比较对象
         * \return compareArrays(other) >= 0
         */
        bool operator >=(const TMatrix2 &other) const;

        /**
         * \brief 返回对应元素相加得到的新矩阵
         * \param [in] other : 加数矩阵
         * \return 四个元素分别相加的新矩阵，两个操作数保持不变
         */
        TMatrix2 operator +(const TMatrix2 &other) const;
        /**
         * \brief 返回对应元素相减得到的新矩阵
         * \param [in] other : 减数矩阵
         * \return 四个元素分别是本矩阵减去 other 的新矩阵，两个操作数保持不变
         */
        TMatrix2 operator -(const TMatrix2 &other) const;

        /**
         * \brief 用本矩阵与 other 的元素组合成新矩阵
         * \param [in] other : 右侧矩阵
         * \return 新矩阵，两个操作数保持不变
         * \note 结果第一行是本矩阵第一行与 other 两列的点积。结果第二行两项的左因子都取 mTuples[2]
         */
        TMatrix2 operator *(const TMatrix2 &other) const;

        /**
         * \brief 返回每个元素乘以 scalar 的新矩阵
         * \param [in] scalar : 乘数。等于 TReal<T>::ZERO 时仍逐元素相乘，没有单独分支
         * \return 新矩阵，本矩阵保持不变
         */
        TMatrix2 operator *(T scalar) const;
        /**
         * \brief scalar 非零时返回逐元素相除的新矩阵，为零时返回 ZERO
         * \param [in] scalar : 除数，与 TReal<T>::ZERO 做精确比较
         * \return scalar != TReal<T>::ZERO 时四个元素分别除以 scalar；否则返回静态常量 ZERO。本矩阵保持不变
         */
        TMatrix2 operator /(T scalar) const;

        /**
         * \brief 返回四个元素各自取负的新矩阵
         * \return 新矩阵，本矩阵保持不变
         */
        TMatrix2 operator -() const;

        /**
         * \brief 把 other 的对应元素加到本矩阵上
         * \param [in] other : 加数矩阵
         * \return *this
         */
        TMatrix2 &operator +=(const TMatrix2 &other);
        /**
         * \brief 从本矩阵的对应元素减去 other
         * \param [in] other : 减数矩阵
         * \return *this
         */
        TMatrix2 &operator -=(const TMatrix2 &other);
        /**
         * \brief 四个元素就地乘以 scalar
         * \param [in] scalar : 乘数。不与 TReal<T>::ZERO 比较
         * \return *this
         */
        TMatrix2 &operator *=(T scalar);
        /**
         * \brief scalar 非零时就地相除，为零时把本矩阵改成全零
         * \param [in] scalar : 除数，与 TReal<T>::ZERO 做精确比较
         * \return scalar != TReal<T>::ZERO 时四个元素已除以 scalar；否则已调用 makeZero()。始终返回 *this
         */
        TMatrix2 &operator /=(T scalar);

        /**
         * \brief 按行优先用矩阵左乘列向量
         * \param [in] rkV : 右侧向量，读取 [0] 和 [1]
         * \return 新向量 (m00*rkV[0] + m01*rkV[1], m10*rkV[0] + m11*rkV[1])，本矩阵保持不变
         */
        TVector2<T> operator *(const TVector2<T> &rkV) const;

        /**
         * \brief 返回主对角不变、两个非对角元对调的新矩阵
         * \return TMatrix2(m00, m10, m01, m11)，本矩阵保持不变
         */
        TFUNCTION()
        TMatrix2 transpose() const;

        /**
         * \brief 返回本矩阵转置后再乘 other 的新矩阵
         * \param [in] other : 右乘矩阵
         * \return 四项乘积与 (M^T) * other 一致的新矩阵，两个操作数保持不变
         */
        TFUNCTION()
        TMatrix2 transposeTimes(const TMatrix2 &other) const;

        /**
         * \brief 用本矩阵与 other 的元素组合成新矩阵
         * \param [in] other : 参与组合的矩阵
         * \return 新矩阵，两个操作数保持不变
         * \note 结果 m00 是本矩阵第一行与 other 第 0 列的点积，结果 m10 是第一行与 other 第 1 列的点积。结果 m01 与 m11 的左因子都取 mTuples[2]
         */
        TFUNCTION()
        TMatrix2 timesTranspose(const TMatrix2 &other) const;

        /**
         * \brief 行列式非零时返回二阶逆矩阵，否则返回零矩阵
         * \return det = m00*m11 - m01*m10。det != TReal<T>::ZERO 时返回 [[m11, -m01], [-m10, m00]] 各项除以 det 的新矩阵；否则返回默认构造的零矩阵。本矩阵保持不变
         */
        TFUNCTION()
        TMatrix2 inverse() const;

        /**
         * \brief 返回 [[m11, -m01], [-m10, m00]]
         * \return 该新矩阵。不除以行列式，本矩阵保持不变
         */
        TFUNCTION()
        TMatrix2 adjoint() const;

        /**
         * \brief 返回 m00*m11 - m01*m10
         * \return 该差值，本矩阵保持不变
         */
        TFUNCTION()
        T determinant() const;

        /**
         * \brief 返回 rkU 与矩阵左乘 rkV 的点积
         * \param [in] rkU : 点积左侧，交给 TVector2::dot
         * \param [in] rkV : 先按 operator*(const TVector2<T> &) 做左乘
         * \return rkU.dot((*this) * rkV)，本矩阵保持不变
         */
        TFUNCTION()
        T qform(const TVector2<T> &rkU, const TVector2<T> &rkV) const;

        /**
         * \brief 就地对第 0 列和第 1 列做 Gram-Schmidt
         * \note 第 0 列是 (m00, m10)，第 1 列是 (m01, m11)。先把第 0 列除以自身长度，再从第 1 列减去它在新第 0 列上的投影，并除以剩余长度。长度来自 TMath<T>::sqrt，随后直接作除数
         */
        TFUNCTION()
        void orthonormalize();

        /**
         * \brief 把两个特征值写入 rDiag 的对角线，并按较长的候选行填写 rRot
         * \param [out] rRot : 选中行 (x, y) 的 length() 大于 TReal<T>::ZERO 时写成 [[y, x], [-x, y]]，不除以长度；否则写成单位矩阵
         * \param [out] rDiag : 对角元为 (trace - discr) / 2 与 (trace + discr) / 2，非对角元为 T(0.0)。trace 为 m00 + m11，discr 为 sqrt((m00 - m11)^2 + 4 * m01 * m01)
         * \note 第一行长度大于第二行时候选行为 (m00 - λ0, m01)，否则为 (m01, m11 - λ0)；λ0 是写入 rDiag 的第一个对角元。判别式与这两个候选行只读 mTuples[1]。本矩阵保持不变
         */
        TFUNCTION()
        void eigendecomposition(TMatrix2 &rRot, TMatrix2 &rDiag) const;

        /**
         * \brief 把四个行优先元素格式化成字符串
         * \param [in] newlinw : 默认 false。true 时偶数下标元素后加空格、奇数下标元素后加换行；false 时四个元素以空格分隔，最后一个后面不加空格
         * \return 上述内容的字符串，元素顺序为 m00、m01、m10、m11
         */
        String getDebugString(bool newlinw = false) const;

        /**
         * \brief 四个元素都是 0 的常量
         * \note 定义为 TMatrix2(0.0, 0.0, 0.0, 0.0)，走四参数构造
         */
        static const TMatrix2 ZERO;
        /**
         * \brief 行优先单位矩阵常量
         * \note 定义为 TMatrix2(1.0, 0.0, 0.0, 1.0)，走四参数构造
         */
        static const TMatrix2 IDENTITY;

    private:
        /**
         * \brief 用 memcmp 比较两个矩阵四个元素的内存字节
         * \param [in] other : 被比较的矩阵
         * \return memcmp(mTuples, other.mTuples, sizeof(mTuples)) 的返回值
         */
        int32_t compareArrays(const TMatrix2 &other) const;

    private:
        /**
         * \brief 用 mTuples 的地址和字节数填一个 Buffer
         * \return Data 指向 mTuples，DataSize 为 sizeof(mTuples)，不另分配内存
         */
        TPROPERTY(RTTRFuncName="data", RTTRFuncType="getter")
        Buffer getData() const;

        /**
         * \brief 把 data.Data 拷入 mTuples，再释放这份数据
         * \param [in] data : 按值传入。T3D_DEBUG 下断言 DataSize == sizeof(mTuples)。不检查 Data 是否为空
         * \note 非调试构建中 T3D_ASSERT 为空宏，仍按 DataSize 做 memcpy。T3D_SAFE_DELETE_ARRAY 对按值副本 delete[] 这块数组，并只把副本的 Data 置空
         */
        TPROPERTY(RTTRFuncName="data", RTTRFuncType="setter")
        void setData(Buffer data);
        
        T    mTuples[4];       ///< 行优先四个元素，顺序为 m00、m01、m10、m11
    };

    /**
     * \brief 标量左乘矩阵，转调 TMatrix2::operator*(T)
     * \tparam [in] T : 矩阵元素的标量类型
     * \param [in] scalar : 左乘标量，交给成员标量乘法
     * \param [in] rkM : 右乘矩阵，保持不变
     * \return rkM * scalar
     */
    template <typename T>
    TMatrix2<T> operator *(T scalar, const TMatrix2<T> &rkM);

    /**
     * \brief 行向量乘矩阵
     * \tparam [in] T : 向量与矩阵的元素标量类型
     * \param [in] rkV : 左侧向量，读取 [0] 和 [1]，保持不变
     * \param [in] rkM : 右侧矩阵，通过 operator[] 读取两行，保持不变
     * \return 新向量 (rkV[0]*m00 + rkV[1]*m10, rkV[0]*m01 + rkV[1]*m11)
     */
    template <typename T>
    TVector2<T> operator *(const TVector2<T> &rkV, const TMatrix2<T> &rkM);
}


#include "T3DMatrix2.inl"


#endif  /*__T3D_MATRIX2_H__*/
