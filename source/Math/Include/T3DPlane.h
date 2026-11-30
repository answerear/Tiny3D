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

#ifndef __T3D_PLANE_H__
#define __T3D_PLANE_H__


#include "T3DMathPrerequisites.h"
#include "T3DVector3.h"
#include "T3DReal.h"


namespace Tiny3D
{
    /**
     * \brief 点相对平面的半空间标记，供 sideForPoint 与 fastSideForPoint 返回
     */
    TENUM()
    enum class Side : uint32_t
    {
        /// 带符号值等于 TReal<T>::ZERO
        kIntersect = 0,
        /// 带符号值大于 TReal<T>::ZERO
        kPositive,
        /// 带符号值小于 TReal<T>::ZERO
        kNegative,
    };
    
    /**
     * \brief 用四个系数保存平面 Ax+By+Cz+D=0
     * \tparam [in] T : 系数类型，需支持加减乘除与比较，并作为 TVector3 与 TReal 的类型参数
     * \remarks mCoeff[0]、mCoeff[1]、mCoeff[2]、mCoeff[3] 依次为 A、B、C、D。distanceToPoint 返回该式在点上的值，getDistance 返回 -D。
     */
    TSTRUCT()
    template <typename T>
    struct TPlane
    {
        TRTTI_FRIEND

    public:
        /**
         * \brief 把系数设为 A=TReal<T>::ZERO、B=TReal<T>::ONE、C=TReal<T>::ZERO、D=TReal<T>::ZERO
         */
        TPlane();
        /**
         * \brief 用法线分量与给定距离写入系数
         * \param [in] rkNormal : 按分量写入 A、B、C
         * \param [in] fDistance : D 写成 -fDistance
         */
        TPlane(const TVector3<T> &rkNormal, T fDistance);
        /**
         * \brief 用法线与平面上一点写入系数
         * \param [in] rkNormal : 按分量写入 A、B、C
         * \param [in] rkPos : 参与计算 D 的点
         * \remarks D = -rkNormal.dot(rkPos)
         */
        TPlane(const TVector3<T> &rkNormal, const TVector3<T> &rkPos);
        /**
         * \brief 由三点叉乘并归一化后写入系数
         * \param [in] rkPos1 : 平面上的点，同时用于计算 D
         * \param [in] rkPos2 : 第二点
         * \param [in] rkPos3 : 第三点
         * \remarks normal = (rkPos2 - rkPos1) × (rkPos3 - rkPos2)，再调用 TVector3::normalize。
         *          该 normalize 在长度大于 TReal<T>::ZERO 时把各分量除以长度，否则把各分量写成 TReal<T>::ZERO。
         *          随后 A、B、C 取 normal 的三个分量，D = -normal.dot(rkPos1)。
         */
        TPlane(const TVector3<T> &rkPos1, const TVector3<T> &rkPos2, const TVector3<T> &rkPos3);
        /**
         * \brief 复制另一平面的四个系数
         * \param [in] rkOther : 源平面
         */
        TPlane(const TPlane<T> &rkOther);

        /**
         * \brief 把四个系数从 rkOther 抄入本对象
         * \param [in] rkOther : 源平面
         * \return *this
         */
        TPlane<T> &operator =(const TPlane<T> &rkOther);

        /**
         * \brief 四个系数是否都相等
         * \param [in] rkOther : 右侧平面
         * \return 四个系数均用 == 比较且全部成立时返回 true
         */
        bool operator ==(const TPlane<T> &rkOther) const;
        /**
         * \brief 四个系数是否不完全相等
         * \param [in] rkOther : 右侧平面
         * \return operator== 的否定
         */
        bool operator !=(const TPlane<T> &rkOther) const;

        /**
         * \brief 按值返回第 idx 个系数
         * \param [in] idx : 下标，函数体内执行 T3D_ASSERT(idx >= 0 && idx < 4)
         * \return mCoeff[idx]
         */
        const T operator [](int32_t idx) const;
        /**
         * \brief 返回第 idx 个系数的引用
         * \param [in] idx : 下标，函数体内执行 T3D_ASSERT(idx >= 0 && idx < 4)
         * \return mCoeff[idx] 的引用
         */
        T &operator [](int32_t idx);

        /**
         * \brief 把点代入 A、B、C、D
         * \param [in] rkPos : 空间点
         * \return 以 (mCoeff[0], mCoeff[1], mCoeff[2]) 构造法线，返回 normal.dot(rkPos) + mCoeff[3]
         */
        TFUNCTION()
        T distanceToPoint(const TVector3<T> &rkPos) const;

        /**
         * \brief 把点代入 A、B、C、D
         * \param [in] rkPos : 空间点
         * \return 函数体与 distanceToPoint 相同，返回 normal.dot(rkPos) + mCoeff[3]
         */
        TFUNCTION()
        T fastDistanceToPoint(const TVector3<T> &rkPos) const;

        /**
         * \brief 用 distanceToPoint 的结果给点分类
         * \param [in] rkPos : 空间点
         * \return 结果小于 TReal<T>::ZERO 时返回 Side::kNegative；大于时返回 Side::kPositive；等于时返回 Side::kIntersect
         */
        TFUNCTION()
        Side sideForPoint(const TVector3<T> &rkPos) const;

        /**
         * \brief 用 fastDistanceToPoint 的结果给点分类
         * \param [in] rkPos : 空间点
         * \return 比较规则与 sideForPoint 相同，距离来自 fastDistanceToPoint
         */
        TFUNCTION()
        Side fastSideForPoint(const TVector3<T> &rkPos) const;

        /**
         * \brief 取出 A、B、C 组成向量
         * \return TVector3<T>(mCoeff[0], mCoeff[1], mCoeff[2])
         */
        TFUNCTION()
        TVector3<T> getNormal() const;

        /**
         * \brief 返回 -D
         * \return -mCoeff[3]
         */
        TFUNCTION()
        T getDistance() const;

        /**
         * \brief 用 A、B、C 的长度去除四个系数
         * \remarks length = TMath<T>::sqrt(A*A+B*B+C*C)，随后 A、B、C、D 都除以 length。length 为 0 时仍执行除法
         */
        TFUNCTION()
        void normalize();

        /**
         * \brief 拼出四个系数的调试字符串
         * \return 格式为 "A : <mCoeff[0]> B : <mCoeff[1]> C : <mCoeff[2]> D : <mCoeff[3]>"
         */
        String getDebugString() const;
        
    protected:
        /// 把 mCoeff[0] 写成 coeff
        TPROPERTY(RTTRFuncName="A", RTTRFuncType="setter", "Description"="Coefficient A in plane euqation.")
        void setACoeff(const T &coeff) { mCoeff[0] = coeff; }

        /// 返回 mCoeff[0]
        TPROPERTY(RTTRFuncName="A", RTTRFuncType="getter", "Description"="Coefficient A in plane euqation.")
        const T &getACoeff() const { return mCoeff[0]; }

        /// 把 mCoeff[1] 写成 coeff
        TPROPERTY(RTTRFuncName="B", RTTRFuncType="setter", "Description"="Coefficient B in plane euqation.")
        void setBCoeff(const T &coeff) { mCoeff[1] = coeff; }

        /// 返回 mCoeff[1]
        TPROPERTY(RTTRFuncName="B", RTTRFuncType="getter", "Description"="Coefficient B in plane euqation.")
        const T &getBCoeff() const { return mCoeff[1]; }

        /// 把 mCoeff[2] 写成 coeff
        TPROPERTY(RTTRFuncName="C", RTTRFuncType="setter", "Description"="Coefficient C in plane euqation.")
        void setCCoeff(const T &coeff) { mCoeff[2] = coeff; }

        /// 返回 mCoeff[2]
        TPROPERTY(RTTRFuncName="C", RTTRFuncType="getter", "Description"="Coefficient C in plane euqation.")
        const T &getCCoeff() const { return mCoeff[2]; }

        /// 把 mCoeff[3] 写成 coeff
        TPROPERTY(RTTRFuncName="D", RTTRFuncType="setter", "Description"="Coefficient D in plane euqation.")
        void setDCoeff(const T &coeff) { mCoeff[3] = coeff; }

        /// 返回 mCoeff[3]
        TPROPERTY(RTTRFuncName="D", RTTRFuncType="getter", "Description"="Coefficient D in plane euqation.")
        const T &getDCoeff() const { return mCoeff[3]; }
        
        T    mCoeff[4];
    };
}

#include "T3DPlane.inl"


#endif    /*__T3D_PLANE_H__*/
