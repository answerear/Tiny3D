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

#ifndef __T3D_AABB_H__
#define __T3D_AABB_H__


#include "T3DMathPrerequisites.h"
#include "T3DSphere.h"
#include "T3DVector3.h"


namespace Tiny3D
{
    /**
     * \brief 轴对齐包围盒，保存三轴最小/最大坐标以及一份内部包围球
     * \tparam [in] T : 坐标标量，实现中与 TReal、TMath、TVector3、TSphere 一起使用
     * \remarks build、setParam、setMin* 与 setMax* 会重写包围球。
     *          六分量构造、setWidth、setHeight、setDepth 只改边界，包围球保持原值。
     */
    TSTRUCT("Description"="Class represents an axis aligned bonding box.")
    template <typename T>
    struct TAabb
    {
        /// 三轴边界均为 0；包围球走 TSphere 默认构造（球心在原点，半径为 0）
        TAabb();

        /**
         * \brief 写入六个边界，不更新内部包围球
         * \param [in] fXMin : X 轴最小坐标
         * \param [in] fXMax : X 轴最大坐标
         * \param [in] fYMin : Y 轴最小坐标
         * \param [in] fYMax : Y 轴最大坐标
         * \param [in] fZMin : Z 轴最小坐标
         * \param [in] fZMax : Z 轴最大坐标
         * \note 包围球保持 TSphere 默认构造结果：球心在原点，半径为 0
         */
        TAabb(T fXMin, T fXMax, T fYMin, T fYMax, T fZMin, T fZMax);

        /**
         * \brief 用点集各轴极值重建边界，并写入包围球
         * \param [in] points : 点数组。count 大于 0 时按下标读取，不再判断空指针
         * \param [in] count : 点数量。为 0 时不进入循环
         * \note 进入循环前把最大边界设为 MINUS_INF、最小边界设为 INF。
         *       count 为 0 时这些初值会保留，并仍用来计算包围球。
         *       球心为各轴中点，半径为三轴跨度向量长度的一半。
         */
        void build(const TVector3<T> points[], size_t count);

        /// 返回 X 轴跨度 maxX - minX
        TFUNCTION("Description"="The width of the aligned axis box.")
        T getWidth() const;
        
        /// 返回 Y 轴跨度 maxY - minY
        TFUNCTION("Description"="The height of the aligned axis box.")
        T getHeight() const;
        
        /// 返回 Z 轴跨度 maxZ - minZ
        TFUNCTION("Description"="The depth of the aligned axis box.")
        T getDepth() const;

        /// 返回 X 轴最小坐标
        TPROPERTY(RTTRFuncName="minX", RTTRFuncType="getter", "Description"="The minimum in x-axis.")
        T getMinX() const;
        
        /// 返回 X 轴最大坐标
        TPROPERTY(RTTRFuncName="maxX", RTTRFuncType="getter", "Description"="The maximum in x-axis.")
        T getMaxX() const;

        /// 返回 Y 轴最小坐标
        TPROPERTY(RTTRFuncName="minY", RTTRFuncType="getter", "Description"="The minimum in y-axis.")
        T getMinY() const;
        
        /// 返回 Y 轴最大坐标
        TPROPERTY(RTTRFuncName="maxY", RTTRFuncType="getter", "Description"="The maximum in y-axis.")
        T getMaxY() const;

        /// 返回 Z 轴最小坐标
        TPROPERTY(RTTRFuncName="minZ", RTTRFuncType="getter", "Description"="The minimum in z-axis.")
        T getMinZ() const;
        
        /// 返回 Z 轴最大坐标
        TPROPERTY(RTTRFuncName="maxZ", RTTRFuncType="getter", "Description"="The maximum in z-axis.")
        T getMaxZ() const;

        /// 返回内部包围球球心的常量引用，不按当前边界重算
        TFUNCTION("Description"="The center in the aligned axis box.")
        const TVector3<T> &getCenter() const;

        /// 返回内部包围球半径，不按当前边界重算
        TFUNCTION("Description"="The radius of the sphere surrounding the aligned axis box.")
        T getRadius() const;

        /// 返回内部包围球的常量引用
        TFUNCTION("Description"="The sphere surrounding the aligned axis box.")
        const TSphere<T> &getSphere() const;

        /**
         * \brief 按给定宽度重设 X 轴边界，对称于当前包围球球心的 x
         * \param [in] fWidth : X 轴跨度。minX = 球心 x - fWidth / 2，maxX = 球心 x + fWidth / 2
         * \note 不修改包围球，也不修改 Y、Z 边界
         */
        TFUNCTION("Description"="The width of the aligned axis box.")
        void setWidth(T fWidth);

        /**
         * \brief 按给定高度重设 Y 轴边界，对称于当前包围球球心的 y
         * \param [in] fHeight : Y 轴跨度。minY = 球心 y - fHeight / 2，maxY = 球心 y + fHeight / 2
         * \note 不修改包围球，也不修改 X、Z 边界
         */
        TFUNCTION("Description"="The height of the aligned axis box.")
        void setHeight(T fHeight);

        /**
         * \brief 按给定深度重设 Z 轴边界，对称于当前包围球球心的 z
         * \param [in] fDepth : Z 轴跨度。minZ = 球心 z - fDepth / 2，maxZ = 球心 z + fDepth / 2
         * \note 不修改包围球，也不修改 X、Y 边界
         */
        TFUNCTION("Description"="The depth of the aligned axis box.")
        void setDepth(T fDepth);

        /**
         * \brief 写入 X 轴最小坐标，并重算包围球球心的 x 与半径
         * \param [in] x : 直接写入 minX
         * \note 球心 x 改为 (maxX + minX) / 2，y 与 z 不变。半径改为三轴跨度向量长度的一半。
         */
        TPROPERTY(RTTRFuncName="minX", RTTRFuncType="setter", "Description"="The minimum in x-axis.")
        void setMinX(T x);

        /**
         * \brief 写入 X 轴最大坐标，并重算包围球球心的 x 与半径
         * \param [in] x : 直接写入 maxX
         * \note 球心 x 改为 (maxX + minX) / 2，y 与 z 不变。半径改为三轴跨度向量长度的一半。
         */
        TPROPERTY(RTTRFuncName="maxX", RTTRFuncType="setter", "Description"="The maximum in x-axis.")
        void setMaxX(T x);

        /**
         * \brief 写入 Y 轴最小坐标，并重算包围球球心的 y 与半径
         * \param [in] y : 直接写入 minY
         * \note 球心 y 改为 (maxY + minY) / 2，x 与 z 不变。半径改为三轴跨度向量长度的一半。
         */
        TPROPERTY(RTTRFuncName="minY", RTTRFuncType="setter", "Description"="The minimum in y-axis.")
        void setMinY(T y);

        /**
         * \brief 写入 Y 轴最大坐标，并重算包围球球心的 y 与半径
         * \param [in] y : 直接写入 maxY
         * \note 球心 y 改为 (maxY + minY) / 2，x 与 z 不变。半径改为三轴跨度向量长度的一半。
         */
        TPROPERTY(RTTRFuncName="maxY", RTTRFuncType="setter", "Description"="The maximum in y-axis.")
        void setMaxY(T y);

        /**
         * \brief 写入 Z 轴最小坐标，并重算包围球球心的 z 与半径
         * \param [in] z : 直接写入 minZ
         * \note 球心 z 改为 (maxZ + minZ) / 2，x 与 y 不变。半径改为三轴跨度向量长度的一半。
         */
        TPROPERTY(RTTRFuncName="minZ", RTTRFuncType="setter", "Description"="The minimum in z-axis.")
        void setMinZ(T z);

        /**
         * \brief 写入 Z 轴最大坐标，并重算包围球球心的 z 与半径
         * \param [in] z : 直接写入 maxZ
         * \note 球心 z 改为 (maxZ + minZ) / 2，x 与 y 不变。半径改为三轴跨度向量长度的一半。
         */
        TPROPERTY(RTTRFuncName="maxZ", RTTRFuncType="setter", "Description"="The maximum in z-axis.")
        void setMaxZ(T z);

        /**
         * \brief 用最小点与最大点设置三轴边界，并重写包围球
         * \param [in] vMin : 最小点，x/y/z 分别写入 minX/minY/minZ
         * \param [in] vMax : 最大点，x/y/z 分别写入 maxX/maxY/maxZ
         * \note 球心为 vMin + (vMax - vMin) / 2，半径为 (vMax - vMin) 的长度
         */
        TFUNCTION()
        void setParam(const TVector3<T> &vMin, const TVector3<T> &vMax);

        /**
         * \brief 生成三轴区间的调试字符串
         * \return 依次拼接 X、Y、Z 的闭区间，形如 X: [min, max] Y: [min, max] Z: [min, max]，不含包围球
         */
        String getDebugString() const;

    private:
        T   mMinX;
        T   mMaxX;

        T   mMinY;
        T   mMaxY;

        T   mMinZ;
        T   mMaxZ;

        TSphere<T>  mSphere;
    };
}

#include "T3DAabb.inl"

#endif    /*__T3D_AABB_H__*/
