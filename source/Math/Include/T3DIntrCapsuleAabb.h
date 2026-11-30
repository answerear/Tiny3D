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

#ifndef __T3D_INTR_CAPSULE_AABB_H__
#define __T3D_INTR_CAPSULE_AABB_H__


#include "T3DMathPrerequisites.h"
#include "T3DCapsule.h"
#include "T3DAabb.h"


namespace Tiny3D
{
    /**
     * \brief 持有胶囊体与 AABB 的非拥有指针，用中心线段到包围盒的距离判断相交
     * \tparam T : 坐标与半径使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrCapsuleAabb
    {
        /**
         * \brief 将胶囊体与 AABB 指针都置为 nullptr
         */
        TIntrCapsuleAabb();
        /**
         * \brief 保存胶囊体与 AABB 指针，不拷贝几何体
         * \param [in] capsule : 胶囊体指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] box : AABB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrCapsuleAabb(const TCapsule<T> *capsule, const TAabb<T> *box);
        /**
         * \brief 保存胶囊体与 AABB 实参的地址，不拷贝几何体
         * \param [in] capsule : 胶囊体；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] box : AABB；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrCapsuleAabb(const TCapsule<T> &capsule, const TAabb<T> &box);

        /**
         * \brief 比较中心线段到 AABB 的平方距离与半径平方
         * \return 任一指针为 nullptr 时返回 false。否则在端点线段的参数 [0, 1] 上做 24 次三分搜索，
         *         取剩余区间中点，计算该点到 AABB 的平方距离 d2；d2 <= 半径平方（含相切）返回 true，否则返回 false。
         *         不写入交点或法线
         * \note 点落在 AABB 内部或表面上时，该点到 AABB 的平方距离为 0。三分搜索得到的是近似最近点，不是线段到 AABB 的闭式距离
         */
        TFUNCTION()
        bool test();

        /// 返回胶囊体指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="capsule", RTTRFuncType="getter")
        const TCapsule<T> *getCapsule() const
        {
            return mCapsule;
        }

        /// 返回 AABB 指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="box", RTTRFuncType="getter")
        const TAabb<T> *getBox() const
        {
            return mBox;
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
         * \brief 保存 AABB 指针，不拷贝几何体
         * \param [in] box : AABB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="box", RTTRFuncType="setter")
        void setBox(const TAabb<T> *box)
        {
            mBox = box;
        }

    private:
        const TCapsule<T>   *mCapsule;
        const TAabb<T>      *mBox;
    };
}


#include "T3DIntrCapsuleAabb.inl"


#endif  /*__T3D_INTR_CAPSULE_AABB_H__*/
