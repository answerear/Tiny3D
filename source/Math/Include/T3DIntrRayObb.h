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

#ifndef __T3D_INTR_RAY_OBB_H__
#define __T3D_INTR_RAY_OBB_H__


#include "T3DMathPrerequisites.h"
#include "T3DMath.h"
#include "T3DObb.h"
#include "T3DRay.h"


namespace Tiny3D
{
    /**
     * \brief 持有射线与 OBB 的非拥有指针，测试时用轴矩阵的逆变换射线后委托 TIntrRayAabb
     * \tparam T : 坐标使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrRayObb
    {
        /**
         * \brief 将射线与 OBB 指针都置为 nullptr
         */
        TIntrRayObb();
        /**
         * \brief 保存射线与 OBB 指针，不拷贝几何体
         * \param [in] ray : 射线指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] obb : OBB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrRayObb(const TRay<T> *ray, const TObb<T> *obb);
        /**
         * \brief 保存射线与 OBB 实参的地址，不拷贝几何体
         * \param [in] ray : 射线；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] obb : OBB；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrRayObb(const TRay<T> &ray, const TObb<T> &obb);

        /**
         * \brief 用轴矩阵的逆变换射线，再对带中心分量的 AABB 调用 TIntrRayAabb::test
         * \return 不检查空指针，直接使用 mRay 与 mObb。三条轴按列构造矩阵并 inverse()，左乘原点与方向，不减去 OBB 中心。
         *         AABB 的 X 范围为 center.x ± extent(0)*TReal<T>::HALF，Y、Z 用 center 的对应分量与 extent(1)、extent(2)。
         *         返回该 AABB 无参 test() 的结果，不写交点或距离
         * \note inverse() 在其内部 sum 的绝对值为 0 时返回零矩阵，原点与方向会变成零向量后仍继续测试。
         *       委托结果沿用 TIntrRayAabb::test()：t0 < t1 为相交，t0 == t1 不相交
         */
        TFUNCTION()
        bool test();

        /**
         * \brief 用轴矩阵的逆变换射线，再对以原点为中心的 AABB 调用 TIntrRayAabb::test 并传出交点
         * \param [out] intersection : 原样传给 TIntrRayAabb::test；本函数不把结果乘回轴矩阵
         * \return 不检查空指针，直接使用 mRay 与 mObb。返回值即该调用的返回值
         * \note 原点与方向在实现中声明为 T，初始化式是矩阵乘 TVector3。
         *       AABB 各轴为 ±extent(i)*TReal<T>::HALF，不用 OBB 中心，也不把射线减去中心。与无参 test() 的 AABB 不同
         */
        TFUNCTION()
        bool test(TVector3<T> &intersection);

        /**
         * \brief 用轴矩阵的逆变换射线，再对以原点为中心的 AABB 调用 TIntrRayAabb::test 并传出距离
         * \param [out] distance : 原样传给 TIntrRayAabb::test；本函数不另作缩放或坐标变换
         * \return 不检查空指针，直接使用 mRay 与 mObb。返回值即该调用的返回值
         * \note 原点与方向在实现中声明为 T，初始化式是矩阵乘 TVector3。
         *       AABB 与 test(TVector3<T> &) 相同，各轴为 ±extent(i)*TReal<T>::HALF，与无参 test() 不同
         */
        TFUNCTION()
        bool test(T &distance);

        /// 返回射线指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="ray", RTTRFuncType="getter")
        const TRay<T> *getRay() const
        {
            return mRay;
        }

        /// 返回成员 mObb；声明类型为 const TAabb<T> *，成员类型为 const TObb<T> *
        TPROPERTY(RTTRFuncName="obb", RTTRFuncType="getter")
        const TAabb<T> *getObb() const
        {
            return mObb;
        }

        /**
         * \brief 保存射线指针，不拷贝几何体
         * \param [in] ray : 射线指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="ray", RTTRFuncType="setter")
        void setRay(const TRay<T> *ray)
        {
            mRay = ray;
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

    protected:
        const TRay<T>   *mRay;
        const TObb<T>   *mObb;
    };
}


#include "T3DIntrRayObb.inl"


#endif  /*__T3D_INTR_RAY_OBB_H__*/
