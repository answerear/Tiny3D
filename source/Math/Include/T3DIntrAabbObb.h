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

#ifndef __T3D_INTR_AABB_OBB_H__
#define __T3D_INTR_AABB_OBB_H__


#include "T3DMathPrerequisites.h"
#include "T3DAabb.h"
#include "T3DObb.h"


namespace Tiny3D
{
    /**
     * \brief 持有 AABB 与 OBB 的非拥有指针；test() 只检查指针是否为空
     * \tparam T : 包围盒坐标使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrAabbObb
    {
        /**
         * \brief 将 AABB 与 OBB 指针都置为 nullptr
         */
        TIntrAabbObb();
        /**
         * \brief 保存 AABB 与 OBB 指针，不拷贝几何体
         * \param [in] aabb : AABB 指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] obb : OBB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrAabbObb(const TAabb<T> *aabb, const TObb<T> *obb);
        /**
         * \brief 保存 AABB 与 OBB 实参的地址，不拷贝几何体
         * \param [in] aabb : AABB；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] obb : OBB；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrAabbObb(const TAabb<T> &aabb, const TObb<T> &obb);

        /**
         * \brief 只根据 AABB 与 OBB 指针是否为空给出结果，不比较几何体
         * \return mAabb 或 mObb 为 nullptr 时返回 false；两者都非空时直接返回 true。
         *         不读取 AABB 端点，也不读取 OBB 的中心、轴或 extent，不做分离轴判定，也不写入交点
         */
        TFUNCTION()
        bool test();

        /// 返回 AABB 指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="aabb", RTTRFuncType="getter")
        const TAabb<T> *getAabb() const
        {
            return mAabb;
        }

        /// 返回 OBB 指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="obb", RTTRFuncType="getter")
        const TObb<T> *getObb() const
        {
            return mObb;
        }

        /**
         * \brief 保存 AABB 指针，不拷贝几何体
         * \param [in] aabb : AABB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="aabb", RTTRFuncType="setter")
        void setAabb(const TAabb<T> *aabb)
        {
            mAabb = aabb;
        }

        /**
         * \brief 保存 OBB 指针，不拷贝几何体
         * \param [in] obb : OBB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="obb", RTTRFuncType="setter")
        void setObb(const TObb<T> *obb)
        {
            mObb = obb;
        }

    private:
        const TAabb<T>  *mAabb;
        const TObb<T>   *mObb;
    };
}


#include "T3DIntrAabbObb.inl"


#endif  /*__T3D_INTR_AABB_OBB_H__*/
