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

#ifndef __T3D_INTR_POINT_FRUSTUM_H__
#define __T3D_INTR_POINT_FRUSTUM_H__


#include "T3DMathPrerequisites.h"
#include "T3DVector3.h"
#include "T3DFrustum.h"


namespace Tiny3D
{
    /**
     * \brief 持有点与视锥的非拥有指针，用若干平面的 fastSideForPoint 是否等于指定负侧来判断
     * \tparam T : 坐标与平面系数使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrPointFrustum
    {
        /**
         * \brief 将点与视锥指针都置为 nullptr
         */
        TIntrPointFrustum();
        /**
         * \brief 保存点与视锥指针，不拷贝几何体
         * \param [in] point : 点指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] frustum : 视锥指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrPointFrustum(const TVector3<T> *point, const TFrustum<T> *frustum);
        /**
         * \brief 保存点与视锥实参的地址，不拷贝几何体
         * \param [in] point : 点；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] frustum : 视锥；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrPointFrustum(const TVector3<T> &point, const TFrustum<T> &frustum);

        /**
         * \brief 对近、远、顶、底平面做 fastSideForPoint；左、右两次仍检测远平面
         * \return 任一指针为 nullptr 时返回 false。否则依次检测近平面、远平面、左分支里的远平面、右分支里的远平面、
         *         顶平面、底平面；任一次 fastSideForPoint 等于 TPlane<T>::E_SIDE_NEGATIVE 则返回 false，
         *         六次都不是则返回 true。不写入交点
         * \note 取出左、右平面后，比较用的仍是远平面的 fastSideForPoint，leftPlane 与 rightPlane 未参与判断。
         *       fastSideForPoint 在 n·p+D < 0 时返回 Side::kNegative，等于 0 时返回 Side::kIntersect；
         *       本函数比较的 TPlane<T>::E_SIDE_NEGATIVE 不在当前 TPlane 定义里
         */
        TFUNCTION()
        bool test();

        /// 返回视锥指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="frustum", RTTRFuncType="getter")
        const TFrustum<T> *getFrustum() const
        {
            return mFrustum;
        }

        /// 返回点指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="point", RTTRFuncType="getter")
        const TVector3<T> *getPoint() const
        {
            return mPoint;
        }

        /**
         * \brief 保存视锥指针，不拷贝几何体
         * \param [in] frustum : 视锥指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="frustum", RTTRFuncType="setter")
        void setFrustum(const TFrustum<T> *frustum)
        {
            mFrustum = frustum;
        }

        /**
         * \brief 保存点指针，不拷贝几何体
         * \param [in] point : 点指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="point", RTTRFuncType="setter")
        void setPoint(const TVector3<T> *point)
        {
            mPoint = point;
        }

    private:
        const TVector3<T>   *mPoint;
        const TFrustum<T>   *mFrustum;
    };
}


#include "T3DIntrPointFrustum.inl"


#endif  /*__T3D_INTR_POINT_FRUSTUM_H__*/
