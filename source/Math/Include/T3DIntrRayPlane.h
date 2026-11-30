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

#ifndef __T3D_INTR_RAY_PLANE_H__
#define __T3D_INTR_RAY_PLANE_H__


#include "T3DMathPrerequisites.h"
#include "T3DRay.h"
#include "T3DPlane.h"


namespace Tiny3D
{
    /**
     * \brief 持有射线与平面的非拥有指针。无参 test 只看方向与法线点积是否小于 0；写出参的重载在点积小于 0 时计算 t 并写出结果
     * \tparam T : 坐标与平面系数使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrRayPlane
    {
        /**
         * \brief 将射线与平面指针都置为 nullptr
         */
        TIntrRayPlane();
        /**
         * \brief 保存射线与平面指针，不拷贝几何体
         * \param [in] ray : 射线指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] plane : 平面指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrRayPlane(const TRay<T> *ray, const TPlane<T> *plane);
        /**
         * \brief 保存射线与平面实参的地址，不拷贝几何体
         * \param [in] ray : 射线；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] plane : 平面；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrRayPlane(const TRay<T> &ray, const TPlane<T> &plane);

        /**
         * \brief 方向与法线点积小于 0 时返回 true，不计算交点
         * \return 任一指针为 nullptr 时返回 false。
         *         dot 为 direction·normal；dot >= TReal<T>::ZERO 返回 false，否则返回 true。
         *         不计算 t，也不对 mPlane 做下标
         */
        TFUNCTION()
        bool test();

        /**
         * \brief 方向与法线点积小于 0 时计算 t 并写入交点
         * \param [out] intersection : 返回 false 时不写入。返回 true 时写入 origin + t * direction
         * \return 任一指针为 nullptr，或 direction·normal >= TReal<T>::ZERO 时返回 false，不写 intersection。
         *         否则 t = (mPlane[3] - origin·normal) / dot，写入交点并返回 true。
         *         源码没有把 t 与 0 比较
         * \note mPlane 的类型是 const TPlane<T> *，mPlane[3] 是指针下标。方向不归一化
         */
        TFUNCTION()
        bool test(TVector3<T> &intersection);

        /**
         * \brief 与写交点的 test 使用同一套点积和 t，改为写入该点到原点的欧氏长度
         * \param [out] distance : 返回 false 时不写入。返回 true 时写入 (point - origin).length()，point 为 origin + t * direction
         * \return 任一指针为 nullptr，或 direction·normal >= TReal<T>::ZERO 时返回 false，不写 distance。
         *         否则 t 与 test(TVector3<T> &) 使用同一表达式，写入长度并返回 true。
         *         源码没有把 t 与 0 比较
         * \note 写入的是 (point - origin).length()，该向量等于 t * direction。mPlane[3] 同样是指针下标，方向不归一化
         */
        TFUNCTION()
        bool test(T &distance);

        /// 返回射线指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="ray", RTTRFuncType="getter")
        const TRay<T> *getRay() const
        {
            return mRay;
        }

        /// 返回平面指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="plane", RTTRFuncType="getter")
        const TPlane<T> *getPlane() const
        {
            return mPlane;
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
         * \brief 保存平面指针，不拷贝几何体
         * \param [in] plane : 平面指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="plane", RTTRFuncType="setter")
        void setPlane(const TPlane<T> *plane)
        {
            mPlane = plane;
        }

    private:
        const TRay<T>       *mRay;
        const TPlane<T>     *mPlane;
    };
}


#include "T3DIntrRayPlane.inl"


#endif  /*__T3D_INTR_RAY_PLANE_H__*/
