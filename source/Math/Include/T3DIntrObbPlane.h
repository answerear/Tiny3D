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

#ifndef __T3D_INTR_OBB_PLANE_H__
#define __T3D_INTR_OBB_PLANE_H__


#include "T3DMathPrerequisites.h"
#include "T3DObb.h"
#include "T3DPlane.h"


namespace Tiny3D
{
    /**
     * \brief 持有 OBB 与平面的非拥有指针，用三轴矩阵的逆变换平面后再按投影区间分类
     * \tparam T : 坐标、半长与平面系数使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrObbPlane
    {
        /**
         * \brief 将 OBB 与平面指针都置为 nullptr
         */
        TIntrObbPlane();
        /**
         * \brief 保存 OBB 与平面指针，不拷贝几何体
         * \param [in] box : OBB 指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] plane : 平面指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrObbPlane(const TObb<T> *box, const TPlane<T> *plane);
        /**
         * \brief 保存 OBB 与平面实参的地址，不拷贝几何体
         * \param [in] box : OBB；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] plane : 平面；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrObbPlane(const TObb<T> &box, const TPlane<T> &plane);

        /**
         * \brief 把平面法线乘 OBB 三轴矩阵的逆并单位化，再按原点处 AABB 与该平面的投影分类
         * \return 任一指针为 nullptr 时返回 -1。否则用三根轴作为列构造矩阵并求逆，法线乘该逆矩阵后单位化；
         *         距离取平面 getDistance() 减去原法线与 OBB 中心的点积。再以各轴 ±getExtent 为边界构造原点处的 AABB，
         *         交给 TIntrAabbPlane::test()：最小投影 >= 平面距离返回 1（含相等），最大投影 <= 平面距离返回 -1（含相等），
         *         距离严格落在两投影之间返回 0。不写入交点
         * \note 空指针返回的 -1 与「最大投影 <= 平面距离」相同。轴矩阵行列式绝对值为 0 时 inverse() 返回零矩阵，本函数不另作判断
         */
        TFUNCTION()
        int32_t test();

        /// 返回所保存的 OBB 指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="obb", RTTRFuncType="getter")
        const TObb<T> *getBox0() const
        {
            return mBox;
        }

        /// 返回所保存的平面指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="plane", RTTRFuncType="getter")
        const TPlane<T> *getBox1() const
        {
            return mPlane;
        }

        /**
         * \brief 保存 OBB 指针，不拷贝几何体
         * \param [in] box : OBB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="obb", RTTRFuncType="setter")
        void setBox(const TObb<T> *box)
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
        const TObb<T>   *mBox;
        const TPlane<T> *mPlane;
    };
}


#include "T3DIntrObbPlane.inl"


#endif  /*__T3D_INTR_OBB_PLANE_H__*/
