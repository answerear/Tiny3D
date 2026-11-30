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

#ifndef __T3D_RAY_H__
#define __T3D_RAY_H__


#include "T3DMathPrerequisites.h"
#include "T3DVector3.h"


namespace Tiny3D
{
    /**
     * \brief 保存射线的原点与方向向量
     * \tparam [in] T : 分量类型，默认构造使用 T(0)，并作为 TVector3 的类型参数
     */
    TSTRUCT()
    template <typename T>
    struct TRay
    {
        TRTTI_FRIEND

    public:
        /**
         * \brief 原点与方向都初始化为 TVector3<T>(T(0), T(0), T(0))
         */
        TRay()
            : mOrigin(T(0), T(0), T(0))
            , mDirection(T(0), T(0), T(0))
        {
        }

        /**
         * \brief 用给定原点与方向初始化
         * \param [in] rkOrigin : 写入 mOrigin
         * \param [in] rkDirection : 按值传入后写入 mDirection
         */
        TRay(const TVector3<T> &rkOrigin, const TVector3<T> rkDirection)
            : mOrigin(rkOrigin)
            , mDirection(rkDirection)
        {
        }

        /// 返回 mOrigin 的常引用
        TPROPERTY(RTTRFuncName="origin", RTTRFuncType="getter")
        const TVector3<T> &getOrigin() const
        {
            return mOrigin;
        }
        
        /**
         * \brief 返回 mOrigin 的可写引用
         * \return mOrigin
         */
        TVector3<T> &getOrigin()
        {
            return mOrigin;
        }

        /// 返回 mDirection 的常引用
        TPROPERTY(RTTRFuncName="direction", RTTRFuncType="setter")
        const TVector3<T> &getDirection() const
        {
            return mDirection;
        }

        /**
         * \brief 返回 mDirection 的可写引用
         * \return mDirection
         */
        TVector3<T> &getDirection()
        {
            return mDirection;
        }

        /// 把 origin 写入 mOrigin
        TPROPERTY(RTTRFuncName="origin", RTTRFuncTYpe="setter")
        void setOrigin(const TVector3<T> &origin)
        {
            mOrigin = origin;
        }

        /// 把 direction 写入 mDirection
        TPROPERTY(RTTRFuncName="direction", RTTRFuncTYpe="setter")
        void setDirection(const TVector3<T> &direction)
        {
            mDirection = direction;
        }

        /**
         * \brief 拼出原点与方向的调试字符串
         * \return "Origin : " 接 mOrigin.getDebugString()，再接 " Direction : " 与 mDirection.getDebugString()
         */
        String getDebugString() const
        {
            std::stringstream ss;
            ss << "Origin : " << mOrigin.getDebugString() << " Direction : " << mDirection.getDebugString();
            return ss.str();
        }

    private:
        /// 射线原点
        TVector3<T> mOrigin;
        /// 射线方向
        TVector3<T> mDirection;
    };
}


#endif    /*__T3D_RAY_H__*/
