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

#ifndef __T3D_INTR_RAY_AABB_H__
#define __T3D_INTR_RAY_AABB_H__


#include "T3DMathPrerequisites.h"
#include "T3DMath.h"
#include "T3DRay.h"
#include "T3DAabb.h"


namespace Tiny3D
{
    /**
     * \brief 持有射线与 AABB 的非拥有指针；三个 test 各自判定，互不调用
     * \tparam T : 坐标使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrRayAabb
    {
        /**
         * \brief 将射线与 AABB 指针都置为 nullptr
         */
        TIntrRayAabb();
        /**
         * \brief 保存射线与 AABB 指针，不拷贝几何体
         * \param [in] ray : 射线指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] aabb : AABB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrRayAabb(const TRay<T> *ray, const TAabb<T> *aabb);
        /**
         * \brief 保存射线与 AABB 实参的地址，不拷贝几何体
         * \param [in] ray : 射线；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] aabb : AABB；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrRayAabb(const TRay<T> &ray, const TAabb<T> &aabb);

        /**
         * \brief 用各轴平板的进入参数与离开参数判断相交，不写交点或距离
         * \return 射线或 AABB 指针为 nullptr 时返回 false。
         *         某轴方向分量的绝对值小于 EPSILON 时，原点在该轴范围外则返回 false，否则该轴不收紧参数。
         *         否则方向分量 >= 0 时，进入参数为 (min-origin)/dir、离开参数为 (max-origin)/dir，分量为负时对调。
         *         t0 为三轴进入参数的最大值，t1 为三轴离开参数的最小值。t0 < t1 返回 true；t0 == t1 返回 false。
         *         不与 0 或 1 比较，也不归一化方向
         */
        TFUNCTION()
        bool test();

        /**
         * \brief 按原点相对六个面的位置尝试写入交点，不调用无参 test()
         * \param [out] intersection : 返回 false 时不写入。三轴都在闭区间内时写入 TVector3<T>::ZERO，不是射线原点。
         *         仅当候选参数 t 恰好等于 0、1 或 2 且该 case 里另外两轴都落在盒内时，写入该 case 算出的点。
         *         未进入任何 case 时不写入
         * \return 射线或 AABB 指针为 nullptr 时返回 false。
         *         原点分量小于该轴 min 时，间隙为 min-origin；间隙大于方向分量则返回 false，否则候选参数为间隙除以方向分量，侧面标志为 MINUS_ONE。
         *         大于 max 时，间隙为 max-origin；间隙小于方向分量则返回 false，否则候选参数为间隙除以方向分量，侧面标志为 ONE。
         *         落在闭区间内的轴不设侧面标志，候选参数为 MINUS_ONE。三轴都在闭区间内则返回 true。
         *         否则 t 为 xt、yt、zt 的最大值，同时把 which 设为 0、1 或 2，但 switch 的条件是 t 而不是 which。
         *         进入 case 后，另外两轴用 origin+direction*t 检查，越出盒则返回 false；否则写入交点并返回 true。
         *         t 不等于 0、1、2 时返回 true
         * \note Z 轴是否在盒外仍用 minZ/maxZ 判断，但间隙以及 case 2 写入的 Z 分量使用 getMinY/getMaxY。
         *       侧面标志不是 MINUS_ONE 或 ONE 时，对应分量没有赋值仍被写入。不归一化方向
         */
        TFUNCTION()
        bool test(TVector3<T> &intersection);

        /**
         * \brief 与写交点的 test 使用同一套分支，进入 case 时改为写入该点到射线原点的欧氏长度
         * \param [out] distance : 返回 false 时不写入。三轴都在闭区间内时写入 0。
         *         仅当 t 恰好等于 0、1 或 2 且另外两轴都在盒内时，写入该点与原点之差的 length()。
         *         未进入任何 case 时不写入
         * \return 空指针、间隙比较和 case 内越界检查与 test(TVector3<T> &) 相同。
         *         这些失败路径返回 false。盒内、case 写完距离、或 t 不等于 0、1、2 时返回 true
         * \note 写入的是欧氏长度，不是射线参数 t。Z 轴间隙与 case 2 的 Z 分量同样使用 getMinY/getMaxY。
         *       switch 条件是标量 t，which 不参与选择
         */
        TFUNCTION()
        bool test(T &distance);

        /// 返回射线指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="ray", RTTRFuncType="getter")
        const TRay<T> *getRay() const
        {
            return mRay;
        }

        /// 返回 AABB 指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="aabb", RTTRFuncType="getter")
        const TAabb<T> *getAabb() const
        {
            return mAabb;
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
         * \brief 保存 AABB 指针，不拷贝几何体
         * \param [in] aabb : AABB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="aabb", RTTRFuncType="setter")
        void setAabb(const TAabb<T> *aabb)
        {
            mAabb = aabb;
        }

    protected:
        const TRay<T>   *mRay;
        const TAabb<T>  *mAabb;
    };
}


#include "T3DIntrRayAabb.inl"


#endif  /*__T3D_INTR_RAY_AABB_H__*/
