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

#ifndef __T3D_INTR_CAPSULE_CAPSULE_H__
#define __T3D_INTR_CAPSULE_CAPSULE_H__


#include "T3DMathPrerequisites.h"
#include "T3DCapsule.h"


namespace Tiny3D
{
    /**
     * \brief 持有两个胶囊体的非拥有指针，用中心线段距离与半径和判断相交
     * \tparam T : 坐标与半径使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrCapsuleCapsule
    {
        /**
         * \brief 将两个胶囊体指针都置为 nullptr
         */
        TIntrCapsuleCapsule();
        /**
         * \brief 保存两个胶囊体指针，不拷贝几何体
         * \param [in] c0 : 第一个胶囊体，允许 nullptr；原样保存，不拥有对象
         * \param [in] c1 : 第二个胶囊体，允许 nullptr；原样保存，不拥有对象
         */
        TIntrCapsuleCapsule(const TCapsule<T> *c0, const TCapsule<T> *c1);
        /**
         * \brief 保存两个胶囊体实参的地址，不拷贝几何体
         * \param [in] c0 : 第一个胶囊体；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] c1 : 第二个胶囊体；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrCapsuleCapsule(const TCapsule<T> &c0, const TCapsule<T> &c1);

        /**
         * \brief 比较两条中心线段的平方距离与两半径之和的平方
         * \return 任一指针为 nullptr 时返回 false。否则 r 为两半径之和，d2 为两条端点线段的平方距离；
         *         d2 <= r*r（含相切）返回 true，否则返回 false。不写入交点或法线
         * \note 线段方向长度平方不超过 TReal<T>::EPSILON 时将该线段当作点：两条都退化则取两个 point0 之差的平方长度；
         *       只有一条退化则把该线段参数固定为 0，再在另一条参数 [0, 1] 上取最近点
         */
        TFUNCTION()
        bool test();

        /// 返回第一个胶囊体指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="capsule0", RTTRFuncType="getter")
        const TCapsule<T> *getCapsule0() const
        {
            return mCapsule0;
        }

        /// 返回第二个胶囊体指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="capsule1", RTTRFuncType="getter")
        const TCapsule<T> *getCapsule1() const
        {
            return mCapsule1;
        }

        /**
         * \brief 保存第一个胶囊体指针，不拷贝几何体
         * \param [in] capsule : 胶囊体指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="capsule0", RTTRFuncType="setter")
        void setCapsule0(const TCapsule<T> *capsule)
        {
            mCapsule0 = capsule;
        }

        /**
         * \brief 保存第二个胶囊体指针，不拷贝几何体
         * \param [in] capsule : 胶囊体指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="capsule1", RTTRFuncType="setter")
        void setCapsule1(const TCapsule<T> *capsule)
        {
            mCapsule1 = capsule;
        }

    private:
        const TCapsule<T>   *mCapsule0;
        const TCapsule<T>   *mCapsule1;
    };
}


#include "T3DIntrCapsuleCapsule.inl"


#endif  /*__T3D_INTR_CAPSULE_CAPSULE_H__*/
