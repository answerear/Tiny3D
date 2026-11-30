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

#ifndef __T3D_INTR_FRUSTUM_AABB_H__
#define __T3D_INTR_FRUSTUM_AABB_H__


#include "T3DMathPrerequisites.h"
#include "T3DFrustum.h"
#include "T3DAabb.h"
#include "T3DIntrAabbPlane.h"

namespace Tiny3D
{
    /**
     * \brief 持有视锥与 AABB 的非拥有指针，用六个面的半空间测试判断包围盒是否完全落在某一面的背面
     * \tparam [in] T : 视锥平面与 AABB 坐标使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrFrustumAabb
    {
        /**
         * \brief 将视锥与 AABB 指针都置为 nullptr
         */
        TIntrFrustumAabb();
        /**
         * \brief 保存视锥与 AABB 指针，不拷贝几何体
         * \param [in] frustum : 视锥指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] box : AABB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrFrustumAabb(const TFrustum<T> *frustum, const TAabb<T> *box);
        /**
         * \brief 保存视锥与 AABB 实参的地址，不拷贝几何体
         * \param [in] frustum : 视锥；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] box : AABB；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrFrustumAabb(const TFrustum<T> &frustum, const TAabb<T> &box);

        /**
         * \brief 沿法线比较 AABB 投影区间与六个视锥面的平面常数
         * \return 任一指针为 nullptr 时返回 false。否则按近、远、左、右、顶、底调用 TIntrAabbPlane::test；
         *         某次返回值 < 0 时立刻返回 false，六次都不是负数时返回 true。不写入交点或距离
         * \note 平面测试中 minD >= getDistance() 返回 1（整个包围盒在正面，含从正面相切，以及 minD 与 maxD 都等于平面常数）；
         *       否则 maxD <= getDistance() 返回 -1（整个包围盒在背面，含从背面相切）；区间严格跨过平面常数返回 0。
         *       因此从背面相切视为不相交，从正面相切或落在平面上不因此返回 false。
         *       getDistance() 为平面方程 n·x + D = 0 中的 -D。只根据这六个平面的返回值判定，没有其他分支
         */
        TFUNCTION()
        bool test();

        /// 返回视锥指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="frustum", RTTRFuncType="getter")
        const TFrustum<T> *getFrustum() const
        {
            return mFrustum;
        }

        /// 返回 AABB 指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="aabb", RTTRFuncType="getter")
        const TAabb<T> *getBox() const
        {
            return mBox;
        }

        /**
         * \brief 保存视锥指针，不拷贝几何体
         * \param [in] frustum : 视锥指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="frustum", RTTRFuncType="setter")
        void setFrustum(const TFrustum<T> *frustum)
        {
            mFrustum = frustum;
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

    private:
        const TFrustum<T>   *mFrustum;
        const TAabb<T>      *mBox;
    };
}


#include "T3DIntrFrustumAabb.inl"


#endif  /*__T3D_INTR_FRUSTUM_AABB_H__*/
