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

#ifndef __T3D_INTR_CAPSULE_OBB_H__
#define __T3D_INTR_CAPSULE_OBB_H__


#include "T3DMathPrerequisites.h"
#include "T3DCapsule.h"
#include "T3DObb.h"


namespace Tiny3D
{
    /**
     * \brief 持有胶囊体与 OBB 的非拥有指针，投影到 OBB 轴向后按胶囊与 AABB 判断相交
     * \tparam T : 坐标与半径使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrCapsuleObb
    {
        /**
         * \brief 将胶囊体与 OBB 指针都置为 nullptr
         */
        TIntrCapsuleObb();
        /**
         * \brief 保存胶囊体与 OBB 指针，不拷贝几何体
         * \param [in] capsule : 胶囊体指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] box : OBB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrCapsuleObb(const TCapsule<T> *capsule, const TObb<T> *box);
        /**
         * \brief 保存胶囊体与 OBB 实参的地址，不拷贝几何体
         * \param [in] capsule : 胶囊体；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] box : OBB；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrCapsuleObb(const TCapsule<T> &capsule, const TObb<T> &box);

        /**
         * \brief 将胶囊端点投影到 OBB 三轴上，再委托胶囊与局部 AABB 的距离测试
         * \return 任一指针为 nullptr 时返回 false。否则端点相对 OBB 中心的向量依次与 axis0、axis1、axis2 做点积得到局部端点，半径保持不变；
         *         局部 AABB 为 [-extent0, extent0] × [-extent1, extent1] × [-extent2, extent2]。
         *         返回值与 TIntrCapsuleAabb::test 相同：24 次三分搜索得到的平方距离 <= 半径平方（含相切）为 true。
         *         不写入交点或法线
         * \note 局部坐标只与轴做点积，不单位化也不正交化这三条轴
         */
        TFUNCTION()
        bool test();

        /// 返回胶囊体指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="capsule", RTTRFuncType="getter")
        const TCapsule<T> *getCapsule() const
        {
            return mCapsule;
        }

        /// 返回 OBB 指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="box", RTTRFuncType="getter")
        const TObb<T> *getBox() const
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
         * \brief 保存 OBB 指针，不拷贝几何体
         * \param [in] box : OBB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="box", RTTRFuncType="setter")
        void setBox(const TObb<T> *box)
        {
            mBox = box;
        }

    private:
        const TCapsule<T>   *mCapsule;
        const TObb<T>       *mBox;
    };
}


#include "T3DIntrCapsuleObb.inl"


#endif  /*__T3D_INTR_CAPSULE_OBB_H__*/
