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

#ifndef __T3D_INTR_AABB_AABB_H__
#define __T3D_INTR_AABB_AABB_H__


#include "T3DMathPrerequisites.h"
#include "T3DAabb.h"


namespace Tiny3D
{
    /**
     * \brief 持有两个 AABB 的非拥有指针；test() 只检查指针是否为空
     * \tparam T : 包围盒坐标使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrAabbAabb
    {
        /**
         * \brief 将两个 AABB 指针都置为 nullptr
         */
        TIntrAabbAabb();
        /**
         * \brief 保存两个 AABB 指针，不拷贝几何体
         * \param [in] box0 : 第一个 AABB，允许 nullptr；原样保存，不拥有对象
         * \param [in] box1 : 第二个 AABB，允许 nullptr；原样保存，不拥有对象
         */
        TIntrAabbAabb(const TAabb<T> *box0, const TAabb<T> *box1);
        /**
         * \brief 保存两个 AABB 实参的地址，不拷贝几何体
         * \param [in] box0 : 第一个 AABB；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] box1 : 第二个 AABB；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrAabbAabb(const TAabb<T> &box0, const TAabb<T> &box1);

        /**
         * \brief 只根据两个指针是否为空给出结果，不比较两个包围盒
         * \return mBox0 或 mBox1 为 nullptr 时返回 false；两者都非空时直接返回 true。
         *         不读取最小点或最大点，不做各轴区间重叠判断，也不写入交点
         */
        TFUNCTION()
        bool test();

        /// 返回第一个 AABB 指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="box0", RTTRFuncType="getter")
        const TAabb<T> *getBox0() const
        {
            return mBox0;
        }

        /// 返回第二个 AABB 指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="box1", RTTRFuncTYpe="getter")
        const TAabb<T> *getBox1() const
        {
            return mBox1;
        }

        /**
         * \brief 保存第一个 AABB 指针，不拷贝几何体
         * \param [in] box : AABB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="box0", RTTRFuncType="setter")
        void setBox0(const TAabb<T> *box)
        {
            mBox0 = box;
        }

        /**
         * \brief 保存第二个 AABB 指针，不拷贝几何体
         * \param [in] box : AABB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="box1", RTTRFuncType="setter")
        void setBox1(const TAabb<T> *box)
        {
            mBox1 = box;
        }

    private:
        const TAabb<T>  *mBox0;
        const TAabb<T>  *mBox1;
    };
}


#include "T3DIntrAabbAabb.inl"


#endif  /*__T3D_INTR_AABB_AABB_H__*/
