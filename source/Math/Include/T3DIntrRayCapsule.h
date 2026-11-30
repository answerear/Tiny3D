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

#ifndef __T3D_INTR_RAY_CAPSULE_H__
#define __T3D_INTR_RAY_CAPSULE_H__


#include "T3DMathPrerequisites.h"
#include "T3DRay.h"
#include "T3DCapsule.h"


namespace Tiny3D
{
    /**
     * \brief 持有射线与胶囊体的非拥有指针，用归一化方向上钳制后的最近点到中心线段的距离与半径判断相交
     * \tparam T : 坐标与半径使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrRayCapsule
    {
        /**
         * \brief 将射线与胶囊体指针都置为 nullptr
         */
        TIntrRayCapsule();
        /**
         * \brief 保存射线与胶囊体实参的地址，不拷贝几何体
         * \param [in] ray : 射线；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] capsule : 胶囊体；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrRayCapsule(const TRay<T> &ray, const TCapsule<T> &capsule);
        /**
         * \brief 保存射线与胶囊体指针，不拷贝几何体
         * \param [in] ray : 射线指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] capsule : 胶囊体指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrRayCapsule(const TRay<T> *ray, const TCapsule<T> *capsule);

        /// 返回射线指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="ray", RTTRFuncType="getter")
        const TRay<T> *getRay() const
        {
            return mRay;
        }

        /// 返回胶囊体指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="capsule", RTTRFuncType="getter")
        const TCapsule<T> *getCapsule() const
        {
            return mCapsule;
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
         * \brief 保存胶囊体指针，不拷贝几何体
         * \param [in] capsule : 胶囊体指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="capsule", RTTRFuncType="setter")
        void setCapsule(const TCapsule<T> *capsule)
        {
            mCapsule = capsule;
        }

        /**
         * \brief 归一化方向后，比较射线到胶囊中心线段的钳制平方距离与半径平方
         * \return 任一指针为 nullptr 时返回 false。方向先复制再 normalize，不修改射线；
         *         长度不大于 0 时该副本变为零向量。dist2 <= r*r（含相切）返回 true，否则返回 false。
         *         不写入交点或距离
         * \note |dir|^2*|d|^2-(dir·d)^2 大于 EPSILON 时，先取方向直线与中心线段所在直线的最近点参数；
         *       否则射线参数取 0，线段长度平方大于 EPSILON 时线段参数取 (origin-point0)·d/|d|^2，否则取 0。
         *       随后射线参数小于 0 则改为 0，线段参数钳到 [0, 1]；射线参数被钳制后不按原点重算线段参数。
         *       dist2 是这两个钳制点之差的 length2()。d 为 point1-point0
         */
        TFUNCTION()
        bool test();

        /**
         * \brief 在与无参 test 相同的最近点上，沿归一化方向从 rayT 回退 offset 后写入近似进入点
         * \param [out] intersection : 返回 false 时不写入。返回 true 时写为原点加归一化方向乘 tHit
         * \return 任一指针为 nullptr 时返回 false。dist2 > r*r 时返回 false。
         *         r*r > dist2 时 offset 为 sqrt(r*r-dist2)，二者相等时 offset 为 0。
         *         tHit 为 rayT-offset，小于 0 则改为 0，然后返回 true。相切视为相交
         * \note 实现注释将该点说明为沿射线朝胶囊轴的近似进入点。tHit 被钳到 0 时交点是原点，不再检查它是否在胶囊表面上。
         *       方向长度不大于 0 时归一化结果为零向量，交点为原点
         */
        TFUNCTION()
        bool test(TVector3<T> &intersection);

        /**
         * \brief 先求近似进入点，再写入该点到射线原点的欧氏长度
         * \param [out] distance : 仅当 test(TVector3<T> &) 返回 true 时写入；该调用返回 false 时不写入
         * \return test(TVector3<T> &) 返回 false 时返回 false。否则 distance 为交点与原点之差的 length()，并返回 true
         * \note 交点是原点加归一化方向乘 tHit，且 tHit >= 0，因此该长度等于 tHit 乘归一化方向的长度
         */
        TFUNCTION()
        bool test(T &distance);

    protected:
        const TRay<T>       *mRay;
        const TCapsule<T>   *mCapsule;
    };
}


#include "T3DIntrRayCapsule.inl"


#endif  /*__T3D_INTR_RAY_CAPSULE_H__*/
