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

#ifndef __T3D_TRIANGLE_H__
#define __T3D_TRIANGLE_H__


#include "T3DMathPrerequisites.h"
#include "T3DVector3.h"


namespace Tiny3D
{
    /**
     * \brief 保存三个顶点的三角形
     * \tparam [in] T : 顶点分量类型，作为 TVector3 与 TReal 的类型参数
     */
    TSTRUCT()
    template <typename T>
    struct TTriangle
    {
        TRTTI_FRIEND

    public:
        /**
         * \brief 把 vertices[0]、vertices[1]、vertices[2] 赋为 TReal<T>::ZERO
         */
        TTriangle();
        /**
         * \brief 从连续三个 TVector3 复制顶点
         * \param [in] verts : 读取 verts[0]、verts[1]、verts[2] 并分别写入三个顶点
         */
        TTriangle(const TVector3<T> *verts);
        /**
         * \brief 从九个连续标量复制三个顶点
         * \param [in] verts : 下标 0..2、3..5、6..8 分别组成第 0、1、2 个顶点的 x、y、z
         */
        TTriangle(const T *verts);

        /**
         * \brief 从连续三个 TVector3 覆盖顶点
         * \param [in] verts : 读取 verts[0]、verts[1]、verts[2] 并分别写入三个顶点
         */
        void setVertices(const TVector3<T> *verts);
        
        /**
         * \brief 从九个连续标量覆盖三个顶点
         * \param [in] verts : 下标 0..2、3..5、6..8 分别组成第 0、1、2 个顶点的 x、y、z
         */
        void setVertices(const T *verts);

        /**
         * \brief 返回第 idx 个顶点的常引用
         * \param [in] idx : 下标，函数体内执行 T3D_ASSERT(idx < 3)
         * \return vertices[idx]
         */
        const TVector3<T> &operator [](size_t idx) const;
        /**
         * \brief 返回第 idx 个顶点的可写引用
         * \param [in] idx : 下标，函数体内执行 T3D_ASSERT(idx < 3)
         * \return vertices[idx]
         */
        TVector3<T> &operator [](size_t idx);

        /**
         * \brief 拼出三个顶点的调试字符串
         * \return 以 "Triangle -" 开头，依次接 " V0 : "、" V1 : "、" V2 : " 与对应顶点的 getDebugString()
         */
        String getDebugString() const;
        
    protected:
        TPROPERTY()
        TVector3<T> vertices[3];
    };
}

#include "T3DTriangle.inl"

#endif  /*__T3D_TRIANGLE_H__*/
