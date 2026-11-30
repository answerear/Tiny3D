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

#ifndef __T3D_INTR_SHPERE_SPHERE_H__
#define __T3D_INTR_SHPERE_SPHERE_H__


#include "T3DMathPrerequisites.h"
#include "T3DMath.h"
#include "T3DSphere.h"


namespace Tiny3D
{
    /**
     * \brief 持有两个球的非拥有指针，用球心距离平方与半径和的平方做严格小于比较
     * \tparam T : 坐标与半径使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrSphereSphere
    {
        /**
         * \brief 将两个球指针都置为 nullptr
         */
        TIntrSphereSphere();
        /**
         * \brief 保存两个球指针，不拷贝几何体
         * \param [in] s0 : 第一个球指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] s1 : 第二个球指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrSphereSphere(const TSphere<T> *s0, const TSphere<T> *s1);
        /**
         * \brief 保存两个球实参的地址，不拷贝几何体
         * \param [in] s0 : 第一个球；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] s1 : 第二个球；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrSphereSphere(const TSphere<T> &s0, const TSphere<T> &s1);

        /**
         * \brief 比较两球心距离的平方与两半径之和的平方
         * \return mSphere0 或 mSphere1 为 nullptr 时返回 false。否则 r 为两半径之和，r2 为 r*r，
         *         d2 为两球心之差的 length2()；d2 < r2 时返回 true，否则返回 false。
         *         d2 == r2（含相切）返回 false。不写入交点或法线
         */
        TFUNCTION()
        bool test();

        /// 返回第一个球指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="sphere0", RTTRFuncType="getter")
        const TSphere<T> *getSphere0() const
        {
            return mSphere0;
        }

        /// 返回第二个球指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="sphere1", RTTRFuncType="getter")
        const TSphere<T> *getSphere1() const
        {
            return mSphere1;
        }

        /**
         * \brief 保存第一个球指针，不拷贝几何体
         * \param [in] sphere : 球指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="sphere0", RTTRFuncType="setter")
        void setSphere0(const TSphere<T> *sphere)
        {
            mSphere0 = sphere;
        }

        /**
         * \brief 保存第二个球指针，不拷贝几何体
         * \param [in] sphere : 球指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="sphere1", RTTRFuncType="setter")
        void setSphere1(const TSphere<T> *sphere)
        {
            mSphere1 = sphere;
        }

    private:
        const TSphere<T>    *mSphere0;
        const TSphere<T>    *mSphere1;
    };
}


#include "T3DIntrSphereSphere.inl"


#endif  /*__T3D_INTR_SHPERE_SPHERE_H__*/
