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

#ifndef __T3D_INTR_POINT_CAPSULE_H__
#define __T3D_INTR_POINT_CAPSULE_H__


#include "T3DMathPrerequisites.h"
#include "T3DCapsule.h"
#include "T3DVector3.h"


namespace Tiny3D
{
    /**
     * \brief 持有点与胶囊的非拥有指针，用点到中心线段的平方距离与半径平方判断包含
     * \tparam T : 坐标与半径使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrPointCapsule
    {
        /**
         * \brief 将点与胶囊指针都置为 nullptr
         */
        TIntrPointCapsule();
        /**
         * \brief 保存点与胶囊指针，不拷贝几何体
         * \param [in] point : 点指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] capsule : 胶囊指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrPointCapsule(const TVector3<T> *point, const TCapsule<T> *capsule);
        /**
         * \brief 保存点与胶囊实参的地址，不拷贝几何体
         * \param [in] point : 点；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] capsule : 胶囊；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrPointCapsule(const TVector3<T> &point, const TCapsule<T> &capsule);

        /**
         * \brief 调用胶囊的 contains，比较点到两端点线段的平方距离与半径平方
         * \return 任一指针为 nullptr 时返回 false。否则把点投影到 point0 与 point1 的线段并钳制到参数 [0, 1]，
         *         平方距离 <= 半径平方（含表面）返回 true，否则返回 false。不写入交点
         * \note 线段长度平方为 0 时最近点取 point0
         */
        TFUNCTION()
        bool test();

        /// 返回点指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="point", RTTRFuncType="getter")
        const TVector3<T> *getPoint() const
        {
            return mPoint;
        }

        /// 返回胶囊指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="capsule", RTTRFuncType="getter")
        const TCapsule<T> *getCapsule() const
        {
            return mCapsule;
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

        /**
         * \brief 保存胶囊指针，不拷贝几何体
         * \param [in] capsule : 胶囊指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="capsule", RTTRFuncType="setter")
        void setCapsule(const TCapsule<T> *capsule)
        {
            mCapsule = capsule;
        }

    private:
        const TVector3<T>   *mPoint;
        const TCapsule<T>   *mCapsule;
    };
}


#include "T3DIntrPointCapsule.inl"


#endif  /*__T3D_INTR_POINT_CAPSULE_H__*/
