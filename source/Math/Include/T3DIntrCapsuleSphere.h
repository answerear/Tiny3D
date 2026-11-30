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

#ifndef __T3D_INTR_CAPSULE_SPHERE_H__
#define __T3D_INTR_CAPSULE_SPHERE_H__


#include "T3DMathPrerequisites.h"
#include "T3DCapsule.h"
#include "T3DSphere.h"


namespace Tiny3D
{
    /**
     * \brief 持有胶囊体与球的非拥有指针，用球心到中心线段的距离与半径和判断相交
     * \tparam T : 坐标与半径使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrCapsuleSphere
    {
        /**
         * \brief 将胶囊体与球指针都置为 nullptr
         */
        TIntrCapsuleSphere();
        /**
         * \brief 保存胶囊体与球指针，不拷贝几何体
         * \param [in] capsule : 胶囊体指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] sphere : 球指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrCapsuleSphere(const TCapsule<T> *capsule, const TSphere<T> *sphere);
        /**
         * \brief 保存胶囊体与球实参的地址，不拷贝几何体
         * \param [in] capsule : 胶囊体；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] sphere : 球；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrCapsuleSphere(const TCapsule<T> &capsule, const TSphere<T> &sphere);

        /**
         * \brief 比较球心到胶囊中心线段的平方距离与两半径之和的平方
         * \return 任一指针为 nullptr 时返回 false。否则 r 为两半径之和，d2 为球心到端点线段的平方距离；
         *         d2 <= r*r（含相切）返回 true，否则返回 false。不写入交点或法线
         * \note 线段长度平方大于 0 时，把球心投影并钳制到参数 [0, 1]；长度平方为 0 时距离取到 point0
         */
        TFUNCTION()
        bool test();

        /// 返回胶囊体指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="capsule", RTTRFuncType="getter")
        const TCapsule<T> *getCapsule() const
        {
            return mCapsule;
        }

        /// 返回球指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="sphere", RTTRFuncType="getter")
        const TSphere<T> *getSphere() const
        {
            return mSphere;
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
         * \brief 保存球指针，不拷贝几何体
         * \param [in] sphere : 球指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="sphere", RTTRFuncType="setter")
        void setSphere(const TSphere<T> *sphere)
        {
            mSphere = sphere;
        }

    private:
        const TCapsule<T>   *mCapsule;
        const TSphere<T>    *mSphere;
    };
}


#include "T3DIntrCapsuleSphere.inl"


#endif  /*__T3D_INTR_CAPSULE_SPHERE_H__*/
