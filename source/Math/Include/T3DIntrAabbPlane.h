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

#ifndef __T3D_INTR_AABB_PLANE_H__
#define __T3D_INTR_AABB_PLANE_H__


#include "T3DMathPrerequisites.h"
#include "T3DAabb.h"
#include "T3DPlane.h"


namespace Tiny3D
{
    /**
     * \brief 持有 AABB 与平面的非拥有指针，按平面方程判断包围盒在平面的哪一侧
     * \tparam T : 坐标与平面系数使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrAabbPlane
    {
        /**
         * \brief 将 AABB 与平面指针都置为 nullptr
         */
        TIntrAabbPlane();
        /**
         * \brief 保存 AABB 与平面指针，不拷贝几何体
         * \param [in] box : AABB 指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] plane : 平面指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrAabbPlane(const TAabb<T> *box, const TPlane<T> *plane);
        /**
         * \brief 保存 AABB 与平面实参的地址，不拷贝几何体
         * \param [in] box : AABB；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] plane : 平面；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrAabbPlane(const TAabb<T> &box, const TPlane<T> &plane);

        /**
         * \brief 比较 AABB 沿法线的投影区间与平面常数，区分正面、跨平面与背面
         * \return 投影下界 minD >= getDistance() 时返回 1（整个包围盒在正面，含从正面相切，以及 minD 与 maxD 都等于平面常数、包围盒落在平面上）；
         *         否则投影上界 maxD <= getDistance() 时返回 -1（整个包围盒在背面，含从背面相切）；
         *         区间严格跨过平面常数时返回 0。不写入交点或法线
         * \note 投影是法线与包围盒角点的点积 n·x，平面常数为 getDistance()（平面方程 n·x + D = 0 中的 -D）。
         *       mBox 或 mPlane 为 nullptr 时直接返回 -1，与完全位于背面的返回值相同
         */
        TFUNCTION()
        int32_t test();

        /// 返回 AABB 指针 mBox；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="aabb", RTTRFuncType="getter")
        const TAabb<T> *getBox() const
        {
            return mBox;
        }

        /// 返回 mBox（当前 AABB 指针，可为 nullptr）；函数体不读取 mPlane
        TPROPERTY(RTTRFuncName="plane", RTTRFuncType="getter")
        const TAabb<T> *getPlane() const
        {
            return mBox;
        }

        /**
         * \brief 保存 AABB 指针，不拷贝几何体
         * \param [in] box : AABB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="aabb", RTTRFuncType="setter")
        void setBox(const TAabb<T> *box)
        {
            mBox = box;
        }

        /**
         * \brief 保存平面指针，不拷贝几何体
         * \param [in] plane : 平面指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="plane", RTTRFuncType="setter")
        void setPlane(const TPlane<T> *plane)
        {
            mPlane = plane;
        }

    private:
        const TAabb<T>  *mBox;
        const TPlane<T> *mPlane;
    };
}


#include "T3DIntrAabbPlane.inl"


#endif  /*__T3D_INTR_AABB_PLANE_H__*/
