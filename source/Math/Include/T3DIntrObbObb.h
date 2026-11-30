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

#ifndef __T3D_INTR_OBB_OBB_H__
#define __T3D_INTR_OBB_OBB_H__


#include "T3DMathPrerequisites.h"
#include "T3DObb.h"


namespace Tiny3D
{
    /**
     * \brief 持有两个 OBB 的非拥有指针；test 在两者都非空时直接返回 true，不比较几何
     * \tparam T : 坐标与半长使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TIntrObbObb
    {
        /**
         * \brief 将两个 OBB 指针都置为 nullptr
         */
        TIntrObbObb();
        /**
         * \brief 保存两个 OBB 指针，不拷贝几何体
         * \param [in] box0 : OBB 指针，允许 nullptr；原样保存，不拥有对象
         * \param [in] box1 : OBB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TIntrObbObb(const TObb<T> *box0, const TObb<T> *box1);
        /**
         * \brief 保存两个 OBB 实参的地址，不拷贝几何体
         * \param [in] box0 : OBB；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         * \param [in] box1 : OBB；保存其地址，不拥有对象，实参须在本对象使用期间保持有效
         */
        TIntrObbObb(const TObb<T> &box0, const TObb<T> &box1);

        /**
         * \brief 只检查两个 OBB 指针是否都已设置
         * \return 任一指针为 nullptr 时返回 false；否则返回 true。不读取中心、轴或半长，不做分离轴比较，不写入交点
         */
        TFUNCTION()
        bool test();

        /// 返回第一个 OBB 指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="obb0", RTTRFuncType="getter")
        const TObb<T> *getBox0() const
        {
            return mBox0;
        }

        /// 返回第二个 OBB 指针；未设置时为 nullptr
        TPROPERTY(RTTRFuncName="obb1", RTTRFuncType="getter")
        const TObb<T> *getBox1() const
        {
            return mBox1;
        }

        /**
         * \brief 保存第一个 OBB 指针，不拷贝几何体
         * \param [in] box : OBB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="obb0", RTTRFuncType="setter")
        void setBox0(const TObb<T> *box)
        {
            mBox0 = box;
        }

        /**
         * \brief 保存第二个 OBB 指针，不拷贝几何体
         * \param [in] box : OBB 指针，允许 nullptr；原样保存，不拥有对象
         */
        TPROPERTY(RTTRFuncName="obb1", RTTRFuncType="setter")
        void setBox1(const TObb<T> *box)
        {
            mBox1 = box;
        }

    private:
        const TObb<T>   *mBox0;
        const TObb<T>   *mBox1;
    };
}


#include "T3DIntrObbObb.inl"


#endif  /*__T3D_INTR_OBB_OBB_H__*/
