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

#ifndef __T3D_INTR_CAPSULE_TRIANGLE_H__
#define __T3D_INTR_CAPSULE_TRIANGLE_H__


#include "T3DMathPrerequisites.h"
#include "T3DCapsule.h"
#include "T3DTriangle.h"


namespace Tiny3D
{
    /**
     * \brief 持有胶囊体与三角形的非拥有指针，用中心线段到三角形候选点的平方距离与胶囊半径平方判断相交
     * \tparam T : 坐标与半径使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrCapsuleTriangle
    {
        /**
         * \brief 将胶囊体与三角形指针都置为 nullptr
         */
        TIntrCapsuleTriangle();
        /**
         * \brief 保存胶囊体与三角形指针，不拷贝几何体
         * \param [in] capsule : 胶囊体指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] triangle : 三角形指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrCapsuleTriangle(const TCapsule<T> *capsule, const TTriangle<T> *triangle);
        /**
         * \brief 保存胶囊体与三角形实参的地址，不拷贝几何体
         * \param [in] capsule : 胶囊体；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] triangle : 三角形；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrCapsuleTriangle(const TCapsule<T> &capsule, const TTriangle<T> &triangle);

        /**
         * \brief 比较胶囊中心线段到三角形候选点的平方距离与胶囊半径的平方
         * \return 任一指针为 nullptr 时返回 false。否则半径只取胶囊体，d2 为下述候选的最小值；
         *         d2 <= r*r（含相切）返回 true，否则返回 false。不写入交点或法线
         * \note 候选为两端点各自到三角形最近点的平方距离，以及中心线段与三条边的线段平方距离。
         *       仅当 (b-a)×(c-a) 的长度平方大于 EPSILON，且该叉积与 point1-point0 的点积不为 0，
         *       并且线段与平面交点的参数 t 落在 [0, 1] 时，再计入该交点到三角形最近点的平方距离。
         *       三点取 operator[] 的 0、1、2。最近点按顶点、边或内部区域选取；
         *       内部区域用三个量之和做分母，和为 0 时仍做除法
         */
        TFUNCTION()
        bool test();

        /// 返回胶囊体指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="capsule", RTTRFuncType="getter")
        const TCapsule<T> *getCapsule() const
        {
            return mCapsule;
        }

        /// 返回三角形指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="triangle", RTTRFuncType="getter")
        const TTriangle<T> *getTriangle() const
        {
            return mTriangle;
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
         * \brief 保存三角形指针，不拷贝几何体
         * \param [in] triangle : 三角形指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="triangle", RTTRFuncType="setter")
        void setTriangle(const TTriangle<T> *triangle)
        {
            mTriangle = triangle;
        }

    private:
        const TCapsule<T>   *mCapsule;
        const TTriangle<T>  *mTriangle;
    };
}


#include "T3DIntrCapsuleTriangle.inl"


#endif  /*__T3D_INTR_CAPSULE_TRIANGLE_H__*/
