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

#ifndef __T3D_INTR_CAPSULE_PLANE_H__
#define __T3D_INTR_CAPSULE_PLANE_H__


#include "T3DMathPrerequisites.h"
#include "T3DCapsule.h"
#include "T3DPlane.h"


namespace Tiny3D
{
    /**
     * \brief 持有胶囊体与平面的非拥有指针，用两端点的有符号距离与半径区分正背与相交
     * \tparam T : 坐标与半径使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrCapsulePlane
    {
        /**
         * \brief 将胶囊体与平面指针都置为 nullptr
         */
        TIntrCapsulePlane();
        /**
         * \brief 保存胶囊体与平面指针，不拷贝几何体
         * \param [in] capsule : 胶囊体指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] plane : 平面指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrCapsulePlane(const TCapsule<T> *capsule, const TPlane<T> *plane);
        /**
         * \brief 保存胶囊体与平面实参的地址，不拷贝几何体
         * \param [in] capsule : 胶囊体；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] plane : 平面；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrCapsulePlane(const TCapsule<T> &capsule, const TPlane<T> &plane);

        /**
         * \brief 用两端点到平面的有符号距离与半径比较，区分正面、相交与背面
         * \return 两端点有符号距离的较小值 >= 半径时返回 1（胶囊在正面，含从正面相切）；
         *         较大值 <= -半径时返回 -1（胶囊在背面，含从背面相切）；
         *         其余情况返回 0。不写入交点或法线
         * \note 有符号距离来自 fastDistanceToPoint（n·p + D）。距离绝对值等于半径时不算相交。
         *       mCapsule 或 mPlane 为 nullptr 时直接返回 -1，与完全位于背面的返回值相同。本函数不归一化平面法线
         */
        TFUNCTION()
        int32_t test();

        /// 返回胶囊体指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="capsule", RTTRFuncType="getter")
        const TCapsule<T> *getCapsule() const
        {
            return mCapsule;
        }

        /// 返回平面指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="plane", RTTRFuncType="getter")
        const TPlane<T> *getPlane() const
        {
            return mPlane;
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
         * \brief 保存平面指针，不拷贝几何体
         * \param [in] plane : 平面指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="plane", RTTRFuncType="setter")
        void setPlane(const TPlane<T> *plane)
        {
            mPlane = plane;
        }

    private:
        const TCapsule<T>   *mCapsule;
        const TPlane<T>     *mPlane;
    };
}


#include "T3DIntrCapsulePlane.inl"


#endif  /*__T3D_INTR_CAPSULE_PLANE_H__*/
