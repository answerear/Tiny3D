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

#ifndef __T3D_INTR_RAY_TRIANGLE_H__
#define __T3D_INTR_RAY_TRIANGLE_H__


#include "T3DMathPrerequisites.h"
#include "T3DMath.h"
#include "T3DRay.h"
#include "T3DTriangle.h"


namespace Tiny3D
{
    /**
     * \brief 持有射线与三角形的非拥有指针。方向与法线点积须小于 0，平面参数须落在 (0, 1]，再凭重心坐标判断是否在三角形内
     * \tparam T : 坐标使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrRayTriangle
    {
        /**
         * \brief 将射线与三角形指针都置为 nullptr
         */
        TIntrRayTriangle();
        /**
         * \brief 保存射线与三角形指针，不拷贝几何体
         * \param [in] ray : 射线指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] triangle : 三角形指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrRayTriangle(const TRay<T> *ray, const TTriangle<T> *triangle);
        /**
         * \brief 保存射线与三角形实参的地址，不拷贝几何体
         * \param [in] ray : 射线；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] triangle : 三角形；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrRayTriangle(const TRay<T> &ray, const TTriangle<T> &triangle);

        /**
         * \brief 判断参数落在 (0, 1] 的交点是否通过重心坐标，不写交点
         * \return 任一指针为 nullptr 时返回 false。
         *         e1 = v1 - v0，e2 = v2 - v1，n = e1 × e2，顶点取 operator[] 的 0、1、2。
         *         dot、d、t 声明为 float。dot 为 n·direction；dot >= TReal<T>::ZERO 返回 false。
         *         d 为 n·v0，分子 t 先取 d - n·origin；t >= TReal<T>::ZERO 或 t < dot 返回 false。
         *         通过后 t /= dot，p = origin + direction * t。
         *         丢掉 |n| 最大的分量，在另外两轴上计算重心坐标。
         *         分母 u1*v2 - v1*u2 等于 TReal<T>::ZERO，或 alpha、beta、gamma 任一小于 0，返回 false。
         *         三者都 >= 0 返回 true
         * \note 方向不归一化。dot >= 0 被拒绝后 dot 为负，分子 t >= 0 被拒绝后分子为负，且分子须 >= dot，故 t/dot 落在 (0, 1]。
         *       |n.x()|、|n.y()|、|n.z()| 用大于号比较，相等时走不大于的分支。gamma = TReal<T>::ONE - alpha - beta
         */
        TFUNCTION()
        bool test();

        /**
         * \brief 点积、分子和重心符号检查通过后写入交点
         * \param [out] intersection : 返回 false 时不写入。返回 true 时写入 origin + direction * t
         * \return 任一指针为 nullptr 时返回 false，不写 intersection。
         *         e1 = v1 - v0，e2 = v2 - v1，n = e1 × e2，顶点取 operator[] 的 0、1、2。
         *         dot、d、t 声明为 float。dot 为 n·direction；dot >= TReal<T>::ZERO 返回 false，不写 intersection。
         *         d 为 n·v0，分子 t 先取 d - n·origin；t >= TReal<T>::ZERO 或 t < dot 返回 false，不写 intersection。
         *         通过后 t /= dot，p = origin + direction * t，再在投影后的两轴上计算重心坐标。
         *         分母 u1*v2 - v1*u2 等于 TReal<T>::ZERO，或 alpha、beta、gamma 任一小于 0，返回 false，不写 intersection。
         *         三者都 >= 0 时写入 p 并返回 true
         * \note 方向不归一化。点积与分子的比较与无参 test() 相同，通过时 t/dot 落在 (0, 1]。gamma = TReal<T>::ONE - alpha - beta。
         *       |n.x()| 大于 |n.y()| 时，投影轴选择与无参 test() 相同。
         *       |n.x()| 不大于 |n.y()| 时，内层条件写成 TMath<T>::abs(n.y()) > TMath<T>::abs(n.z)，n.z 没有调用
         */
        TFUNCTION()
        bool test(TVector3<T> &intersection);

        /// 返回射线指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="ray", RTTRFuncType="getter")
        const TRay<T> *getRay() const
        {
            return mRay;
        }

        /// 返回三角形指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="triangle", RTTRFuncType="getter")
        const TTriangle<T> *getTriangle() const
        {
            return mTriangle;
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
         * \brief 保存三角形指针，不拷贝几何体
         * \param [in] triangle : 三角形指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="triangle", RTTRFuncType="setter")
        void setTriangle(const TTriangle<T> *triangle)
        {
            mTriangle = triangle;
        }

    private:
        const TRay<T>       *mRay;
        const TTriangle<T>  *mTriangle;
    };
}


#include "T3DIntrRayTriangle.inl"


#endif  /*__T3D_INTR_RAY_TRIANGLE_H__*/
