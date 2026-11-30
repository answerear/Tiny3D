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

#ifndef __T3D_INTR_SPHERE_TRIANGLE_H__
#define __T3D_INTR_SPHERE_TRIANGLE_H__


#include "T3DMathPrerequisites.h"
#include "T3DMath.h"
#include "T3DSphere.h"
#include "T3DTriangle.h"


namespace Tiny3D
{
    /**
     * \brief 持有球与三角形的非拥有指针；test() 只检查指针是否为空
     * \tparam T : 坐标与半径使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrSphereTriangle
    {
        /**
         * \brief 将球与三角形指针都置为 nullptr
         */
        TIntrSphereTriangle();
        /**
         * \brief 保存球与三角形指针，不拷贝几何体
         * \param [in] sphere : 球指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] triangle : 三角形指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrSphereTriangle(const TSphere<T> *sphere, const TTriangle<T> *triangle);
        /**
         * \brief 保存球与三角形实参的地址，不拷贝几何体
         * \param [in] sphere : 球；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] triangle : 三角形；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrSphereTriangle(const TSphere<T> &sphere, const TTriangle<T> &triangle);

        /**
         * \brief 只根据球与三角形指针是否为空给出结果，不比较几何体
         * \return mSphere 或 mTriangle 为 nullptr 时返回 false；两者都非空时直接返回 true。
         *         不读取球心或半径，也不读取三角形顶点，不做距离比较，也不写入交点
         */
        TFUNCTION()
        bool test();

        /// 返回球指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="sphere", RTTRFuncType="getter")
        const TSphere<T> *getSphere() const
        {
            return mSphere;
        }

        /// 返回三角形指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="triangle", RTTRFuncType="getter")
        const TTriangle<T> *getTriangle() const
        {
            return mTriangle;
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
         * \brief 保存三角形指针，不拷贝几何体
         * \param [in] triangle : 三角形指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="triangle", RTTRFuncType="setter")
        void setTriangle(const TTriangle<T> *triangle)
        {
            mTriangle = triangle;
        }

    private:
        const TSphere<T>    *mSphere;
        const TTriangle<T>  *mTriangle;
    };
}


#include "T3DIntrSphereTriangle.inl"


#endif  /*__T3D_INTR_SPHERE_TRIANGLE_H__*/
