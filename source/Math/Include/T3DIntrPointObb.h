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

#ifndef __T3D_INTR_POINT_OBB_H__
#define __T3D_INTR_POINT_OBB_H__


#include "T3DMathPrerequisites.h"
#include "T3DVector3.h"
#include "T3DObb.h"


namespace Tiny3D
{
    /**
     * \brief 持有点与 OBB 的非拥有指针，把点相对中心在三根轴上的投影与半长比较
     * \tparam T : 坐标与半长使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrPointObb
    {
        /**
         * \brief 将点与 OBB 指针都置为 nullptr
         */
        TIntrPointObb();
        /**
         * \brief 保存点与 OBB 指针，不拷贝几何体
         * \param [in] point : 点指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] box : OBB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrPointObb(const TVector3<T> *point, const TObb<T> *box);
        /**
         * \brief 保存点与 OBB 实参的地址，不拷贝几何体
         * \param [in] point : 点；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] box : OBB；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrPointObb(const TVector3<T> &point, const TObb<T> &box);

        /**
         * \brief 把点减去 OBB 中心后，依次与轴 0、1、2 做点积并与对应半长比较
         * \return 任一指针为 nullptr 时返回 false。任一投影大于对应正半长或小于对应负半长则返回 false；
         *         三轴投影都落在 [-半长, 半长] 上（含落在面上）则返回 true。不写入交点
         * \note 投影先写入 float 再与 getExtent 比较
         */
        TFUNCTION()
        bool test();

        /// 返回点指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="point", RTTRFuncType="getter")
        const TVector3<T> *getPoint() const
        {
            return mPoint;
        }

        /// 返回 OBB 指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="obb", RTTRFuncType="getter")
        const TObb<T> *getBox() const
        {
            return mBox;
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
         * \brief 保存 OBB 指针，不拷贝几何体
         * \param [in] box : OBB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="obb", RTTRFuncType="setter")
        void setBox(const TObb<T> *box)
        {
            mBox = box;
        }

    private:
        const TVector3<T>   *mPoint;
        const TObb<T>       *mBox;
    };
}


#include "T3DIntrPointObb.inl"


#endif  /*__T3D_INTR_POINT_OBB_H__*/
