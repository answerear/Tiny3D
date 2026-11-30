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

#ifndef __T3D_INTR_RAY_SPHERE_H__
#define __T3D_INTR_RAY_SPHERE_H__


#include "T3DMathPrerequisites.h"
#include "T3DRay.h"
#include "T3DSphere.h"


namespace Tiny3D
{
    /**
     * \brief 持有射线与球的非拥有指针。方向先拷贝并 normalize()，再用球心投影与球心到射线的平方距离对照半径平方
     * \tparam T : 坐标与半径使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrRaySphere
    {
        /**
         * \brief 将射线与球指针都置为 nullptr
         */
        TIntrRaySphere();
        /**
         * \brief 保存射线与球实参的地址，不拷贝几何体
         * \param [in] ray : 射线；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] sphere : 球；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrRaySphere(const TRay<T> &ray, const TSphere<T> &sphere);
        /**
         * \brief 保存射线与球指针，不拷贝几何体
         * \param [in] ray : 射线指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] sphere : 球指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrRaySphere(const TRay<T> *ray, const TSphere<T> *sphere);

        /// 返回射线指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="ray", RTTRFuncType="getter")
        const TRay<T> *getRay() const
        {
            return mRay;
        }

        /// 返回球指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="sphere", RTTRFuncType="getter")
        const TSphere<T> *getSphere() const
        {
            return mSphere;
        }

        /**
         * \brief 保存射线指针，不拷贝几何体
         * \param [in] ray : 射线指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="ray", RTTRFuncType="setter")
        void setRay(const TRay<T> *ray)
        {
            mRay = ray;
        }

        /**
         * \brief 保存球指针，不拷贝几何体
         * \param [in] sphere : 球指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="sphere", RTTRFuncType="setter")
        void setSphere(const TSphere<T> *sphere)
        {
            mSphere = sphere;
        }

        /**
         * \brief 归一化方向拷贝后，用球心到射线的平方距离与半径平方判断相交
         * \return 任一指针为 nullptr 时返回 false。
         *         方向被拷贝后 normalize()，不修改射线；长度不大于 0 时该拷贝被置为零向量。
         *         proj 为 (center - origin) 与该拷贝的点积；proj < TReal<T>::ZERO 返回 false。
         *         d = |center - origin|^2 - proj^2；d > radius^2 返回 false。
         *         d <= radius^2 返回 true。不写交点或距离
         * \note proj < 0 时直接返回，不再比较半径平方
         */
        TFUNCTION()
        bool test();

        /**
         * \brief 投影与半径平方通过后，按半径与 d2 的差写入一个交点
         * \param [out] intersection : 返回 false 时不写入。返回 true 时写入 origin + t0 * dir，dir 为归一化后的方向拷贝
         * \return 任一指针为 nullptr 时返回 false，不写 intersection。
         *         方向被拷贝后 normalize()，不修改射线；长度不大于 0 时该拷贝被置为零向量。
         *         proj 为 (center - origin) 与该拷贝的点积；proj < TReal<T>::ZERO 返回 false，不写 intersection。
         *         d2 = |center - origin|^2 - proj^2；d2 > radius^2 返回 false，不写 intersection。
         *         若 getRadius() - d2 < TReal<T>::EPSILON，t0 为 proj，否则 t0 为 proj - TMath<T>::sqrt(d2)。
         *         写入交点后返回 true。t0 不与 0 比较
         * \note 同一分支还把 t1 设为 proj 或 proj + TMath<T>::sqrt(d2)，之后没有参与写入。
         *       proj < 0 时直接返回，不再比较半径平方
         */
        TFUNCTION()
        bool test(TVector3<T> &intersection);

        /**
         * \brief 不检查空指针；投影与半径平方通过后写入球心到射线的距离
         * \param [out] distance : 返回 false 时不写入。返回 true 时写入 TMath<T>::sqrt(d2)
         * \return 不检查空指针，直接使用 mRay 与 mSphere。
         *         方向被拷贝后 normalize()，不修改射线；长度不大于 0 时该拷贝被置为零向量。
         *         proj 为 (center - origin) 与该拷贝的点积；proj < TReal<T>::ZERO 返回 false，不写 distance。
         *         d2 = |center - origin|^2 - proj^2；d2 > radius^2 返回 false，不写 distance。
         *         d2 <= radius^2 时写入 TMath<T>::sqrt(d2) 并返回 true
         * \note 方向拷贝为单位向量时，sqrt(d2) 是球心到该方向所在直线的距离；拷贝为零向量时 proj 为 0，写入的是 |center - origin|。
         *       proj < 0 时不写 distance
         */
        TFUNCTION()
        bool test(T &distance);

    protected:
        const TRay<T>       *mRay;
        const TSphere<T>    *mSphere;
    };
}


#include "T3DIntrRaySphere.inl"


#endif  /*__T3D_INTR_RAY_SPHERE_H__*/
