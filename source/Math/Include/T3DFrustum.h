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

#ifndef __T3D_FRUSTUM_H__
#define __T3D_FRUSTUM_H__


#include "T3DMathPrerequisites.h"
#include "T3DPlane.h"


namespace Tiny3D
{
    /**
     * \brief 视锥六个面的数组下标
     */
    TENUM()
    enum Face
    {
        /// 顶面，显式取 0
        E_FACE_TOP = 0,
        /// 底面
        E_FACE_BOTTOM,
        /// 左面
        E_FACE_LEFT,
        /// 右面
        E_FACE_RIGHT,
        /// 近平面
        E_FACE_NEAR,
        /// 远平面
        E_FACE_FAR,
        /// 面槽数量，值为 6，用作平面数组长度，不能作为面下标
        E_MAX_FACE
    };

    /**
     * \brief 由六个平面组成的视锥，用 Face 下标索引
     * \tparam [in] T : 平面系数的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TFrustum
    {
        TRTTI_FRIEND

    public:
        /**
         * \brief 六个面都用 TPlane 的默认构造结果
         * \note 默认平面法线为 (0, 1, 0)，第四个系数为 0，getDistance() 为 0
         */
        TFrustum()
        {
        }

        /**
         * \brief 把指定面替换为给定平面
         * \param [in] face : 面下标，断言要求 0 <= face < E_MAX_FACE
         * \param [in] plane : 写入该槽位的平面，原样赋值
         * \note 只改这一个面。T3D_DEBUG 下越界触发 assert；非调试构建中 T3D_ASSERT 为空宏，仍执行赋值。
         */
        TFUNCTION()
        void setFace(Face face, const TPlane<T> &plane)
        {
            T3D_ASSERT(face >= 0 && face < E_MAX_FACE);
            mFaces[face] = plane;
        }

        /**
         * \brief 返回指定下标的平面
         * \param [in] face : 面下标，断言要求 0 <= face < E_MAX_FACE
         * \return 该下标处平面的常量引用
         * \note T3D_DEBUG 下越界触发 assert；非调试构建中 T3D_ASSERT 为空宏，仍返回该下标处的平面。
         */
        TFUNCTION()
        const TPlane<T> &getFace(Face face) const
        {
            T3D_ASSERT(face >= 0 && face < E_MAX_FACE);
            return mFaces[face];
        }

        /**
         * \brief 生成六个面的调试字符串
         * \return 以 "Frustum -" 开头，再依次拼接 Top、Bottom、Left、Right、Near、Far 及对应平面的 getDebugString()
         */
        String getDebugString() const
        {
            std::stringstream ss;
            ss << "Frustum -";
            ss << " Top: " << mFaces[Face::E_FACE_TOP].getDebugString();
            ss << " Bottom: " << mFaces[Face::E_FACE_BOTTOM].getDebugString();
            ss << " Left: " << mFaces[Face::E_FACE_LEFT].getDebugString();
            ss << " Right: " << mFaces[Face::E_FACE_RIGHT].getDebugString();
            ss << " Near: " << mFaces[Face::E_FACE_NEAR].getDebugString();
            ss << " Far: " << mFaces[Face::E_FACE_FAR].getDebugString();
            return ss.str();
        }
        
    protected:
        // TPROPERTY(RTTRFuncName="faces", RTTRFuncType="getter", "Description"="Six faces in frustum")
        // TArray<TPlane<T>> getFaces() const { return TArray<TPlane<T>>(mFaces, mFaces+E_MAX_FACE); }
        //
        // TPROPERTY(RTTRFuncName="faces", RTTRFuncType="setter", "Description"="Six faces in frustum")
        // void setFaces(TArray<TPlane<T>> faces)
        // {
        //     size_t i = 0;
        //     for (const auto &face : faces)
        //     {
        //         mFaces[i++] = face;
        //     }
        // }

        /// 返回顶面，即 getFace(E_FACE_TOP)
        TPROPERTY(RTTRFuncName="top", RTTRFuncType="getter", "Description"="Top face in frustum")
        const TPlane<T> &getTop() const { return getFace(E_FACE_TOP); }

        /// 用 plane 替换顶面，即 setFace(E_FACE_TOP, plane)
        TPROPERTY(RTTRFuncName="top", RTTRFuncType="setter", "Description"="Top face in frustum")
        void setTop(const TPlane<T> &plane) { setFace(E_FACE_TOP, plane); }

        /// 返回底面，即 getFace(E_FACE_BOTTOM)
        TPROPERTY(RTTRFuncName="bottom", RTTRFuncType="getter", "Description"="Bottom face in frustum")
        const TPlane<T> &getBottom() const { return getFace(E_FACE_BOTTOM); }

        /// 用 plane 替换底面，即 setFace(E_FACE_BOTTOM, plane)
        TPROPERTY(RTTRFuncName="bottom", RTTRFuncType="setter", "Description"="Bottom face in frustum")
        void setBottom(const TPlane<T> &plane) { setFace(E_FACE_BOTTOM, plane); }

        /// 返回左面，即 getFace(E_FACE_LEFT)
        TPROPERTY(RTTRFuncName="left", RTTRFuncType="getter", "Description"="Left face in frustum")
        const TPlane<T> &getLeft() const { return getFace(E_FACE_LEFT); }

        /// 用 plane 替换左面，即 setFace(E_FACE_LEFT, plane)
        TPROPERTY(RTTRFuncName="left", RTTRFuncType="setter", "Description"="Left face in frustum")
        void setLeft(const TPlane<T> &plane) { setFace(E_FACE_LEFT, plane); }

        /// 返回右面，即 getFace(E_FACE_RIGHT)
        TPROPERTY(RTTRFuncName="right", RTTRFuncType="getter", "Description"="Right face in frustum")
        const TPlane<T> &getRight() const { return getFace(E_FACE_RIGHT); }

        /// 用 plane 替换右面，即 setFace(E_FACE_RIGHT, plane)
        TPROPERTY(RTTRFuncName="right", RTTRFuncType="setter", "Description"="Right face in frustum")
        void setRight(const TPlane<T> &plane) { setFace(E_FACE_RIGHT, plane); }

        /// 返回近平面，即 getFace(E_FACE_NEAR)
        TPROPERTY(RTTRFuncName="near", RTTRFuncType="getter", "Description"="Near plane in frustum")
        const TPlane<T> &getNear() const { return getFace(E_FACE_NEAR); }

        /// 用 plane 替换近平面，即 setFace(E_FACE_NEAR, plane)
        TPROPERTY(RTTRFuncName="near", RTTRFuncType="setter", "Description"="Near plane in frustum")
        void setNear(const TPlane<T> &plane) { setFace(E_FACE_NEAR, plane); }

        /// 返回远平面，即 getFace(E_FACE_FAR)
        TPROPERTY(RTTRFuncName="far", RTTRFuncType="getter", "Description"="Far plane in frustum")
        const TPlane<T> &getFar() const { return getFace(E_FACE_FAR); }

        /// 用 plane 替换远平面，即 setFace(E_FACE_FAR, plane)
        TPROPERTY(RTTRFuncName="far", RTTRFuncType="setter", "Description"="Far plane in frustum")
        void setFar(const TPlane<T> &plane) { setFace(E_FACE_FAR, plane); }
        
        TPlane<T>   mFaces[E_MAX_FACE];
    };
}


#endif  /*__T3D_FRUSTUM_H__*/
