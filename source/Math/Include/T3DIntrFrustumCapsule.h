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

#ifndef __T3D_INTR_FRUSTUM_CAPSULE_H__
#define __T3D_INTR_FRUSTUM_CAPSULE_H__


#include "T3DMathPrerequisites.h"
#include "T3DCapsule.h"
#include "T3DFrustum.h"


namespace Tiny3D
{
    /**
     * \brief 持有视锥与胶囊体的非拥有指针，用两端点到各面的有符号距离与半径做半空间测试
     * \tparam [in] T : 视锥平面、胶囊端点与半径使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrFrustumCapsule
    {
        /**
         * \brief 将视锥与胶囊体指针都置为 nullptr
         */
        TIntrFrustumCapsule();
        /**
         * \brief 保存视锥与胶囊体指针，不拷贝几何体
         * \param [in] frustum : 视锥指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] capsule : 胶囊体指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrFrustumCapsule(const TFrustum<T> *frustum, const TCapsule<T> *capsule);
        /**
         * \brief 保存视锥与胶囊体实参的地址，不拷贝几何体
         * \param [in] frustum : 视锥；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] capsule : 胶囊体；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrFrustumCapsule(const TFrustum<T> &frustum, const TCapsule<T> &capsule);

        /**
         * \brief 用胶囊两端点到六个视锥面的有符号距离与半径做半空间测试
         * \return 任一指针为 nullptr 时返回 false。否则按近、远、左、右、顶、底调用 TIntrCapsulePlane::test；
         *         某次返回值 < 0 时立刻返回 false，六次都不是负数时返回 true。不写入交点或距离
         * \note 有符号距离来自两端点的 fastDistanceToPoint（n·p + D），该路径不归一化平面法线。
         *       较小值 >= 半径返回 1（在正面，含从正面相切）；较大值 <= -半径返回 -1（在背面，含从背面相切）；其余返回 0。
         *       因此从背面相切视为不相交，从正面相切不因此返回 false。只根据这六个平面的返回值判定，没有其他分支
         */
        TFUNCTION()
        bool test();

        /// 返回视锥指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="frustum", RTTRFuncType="getter")
        const TFrustum<T> *getFrustum() const
        {
            return mFrustum;
        }

        /// 返回胶囊体指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="capsule", RTTRFuncType="getter")
        const TCapsule<T> *getCapsule() const
        {
            return mCapsule;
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
         * \brief 保存胶囊体指针，不拷贝几何体
         * \param [in] capsule : 胶囊体指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="capsule", RTTRFuncType="setter")
        void setCapsule(const TCapsule<T> *capsule)
        {
            mCapsule = capsule;
        }

    private:
        const TFrustum<T>   *mFrustum;
        const TCapsule<T>   *mCapsule;
    };
}


#include "T3DIntrFrustumCapsule.inl"


#endif  /*__T3D_INTR_FRUSTUM_CAPSULE_H__*/
