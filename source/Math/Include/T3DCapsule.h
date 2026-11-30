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

#ifndef __T3D_CAPSULE_H__
#define __T3D_CAPSULE_H__


#include "T3DMathPrerequisites.h"
#include "T3DVector3.h"
#include "T3DReal.h"


namespace Tiny3D
{
    /**
     * \brief 胶囊体：以两端点为球心的线段，加上统一半径
     * \tparam [in] T : 坐标与半径的标量类型，实现中与 TReal、TMath、TVector3 一起使用
     */
    TSTRUCT()
    template <typename T>
    struct TCapsule
    {
        TRTTI_FRIEND

    public:
        /// 两端点与半径均为 0
        TCapsule();

        /**
         * \brief 用两端点与半径构造，三个参数原样保存
         * \param [in] p0 : 端点 0
         * \param [in] p1 : 端点 1
         * \param [in] radius : 半径
         */
        TCapsule(const TVector3<T> &p0, const TVector3<T> &p1, const T &radius);

        /**
         * \brief 用中心、圆柱半高、半径和轴向生成两端点
         * \param [in] center : 胶囊中心
         * \param [in] cylinderHalfHeight : 沿 axis 从中心到端点的系数。axis 为单位向量时即圆柱半高（不含两端半球）
         * \param [in] radius : 半径，原样保存
         * \param [in] axis : 轴向，原样参与乘法。端点为 center - axis * cylinderHalfHeight 与 center + axis * cylinderHalfHeight
         */
        TCapsule(const TVector3<T> &center, const T &cylinderHalfHeight,
            const T &radius, const TVector3<T> &axis);

        /**
         * \brief 拷贝两端点与半径
         * \param [in] other : 源胶囊
         */
        TCapsule(const TCapsule &other);

        /**
         * \brief 拷贝两端点与半径
         * \param [in] other : 源胶囊
         * \return 自身引用
         */
        TCapsule &operator =(const TCapsule &other);

        /**
         * \brief 用点集拟合胶囊：协方差最大特征向量为主轴，半径取最大垂距，再求两端点
         * \param [in] points : 点数组。为 nullptr 或 count 为 0 时不会被读取
         * \param [in] count : 点数量。大于 0 时按下标读取 points，不再判断空指针
         * \remarks points 为 nullptr 或 count 为 0 时，两端点与半径都置为 0 并返回。
         *          主轴原长不超过 EPSILON 时改用 UNIT_Y。
         *          各点相对质心的轴向坐标记为 t、垂距记为 r：s0 取 t + sqrt(R^2 - r^2) 的最小值，
         *          s1 取 t - sqrt(R^2 - r^2) 的最大值；R^2 - r^2 不为正时开方项按 0 计。
         *          s1 < s0 时两端点都设为质心，否则为质心 + axis * s0 与质心 + axis * s1。
         * \note 协方差用 Jacobi 对角化，最多 32 轮；上三角三个非对角元的绝对值之和不超过 EPSILON 时提前结束。
         */
        void build(const TVector3<T> points[], size_t count);

        /// 返回端点 0 的常量引用
        TPROPERTY(RTTRFuncName="point0", RTTRFuncType="getter")
        const TVector3<T> &getPoint0() const;
        /// 返回端点 0 的可写引用
        TVector3<T> &getPoint0();

        /// 返回端点 1 的常量引用
        TPROPERTY(RTTRFuncName="point1", RTTRFuncType="getter")
        const TVector3<T> &getPoint1() const;
        /// 返回端点 1 的可写引用
        TVector3<T> &getPoint1();

        /// 返回半径的常量引用
        TPROPERTY(RTTRFuncName="radius", RTTRFuncType="getter")
        const T &getRadius() const;
        /// 返回半径的可写引用
        T &getRadius();

        /// 将端点 0 设为 p0
        TPROPERTY(RTTRFuncName="point0", RTTRFuncType="setter")
        void setPoint0(const TVector3<T> &p0);

        /// 将端点 1 设为 p1
        TPROPERTY(RTTRFuncName="point1", RTTRFuncType="setter")
        void setPoint1(const TVector3<T> &p1);

        /// 将半径设为 radius
        TPROPERTY(RTTRFuncName="radius", RTTRFuncType="setter")
        void setRadius(const T &radius);

        /// 返回两端点中点 (p0 + p1) / 2
        TFUNCTION()
        TVector3<T> getCenter() const;

        /**
         * \brief 返回从端点 0 指向端点 1 的单位向量
         * \return p1 - p0 的长度大于 0 时返回其归一化结果；长度等于 0 时返回 UNIT_Y
         */
        TFUNCTION()
        TVector3<T> getAxis() const;

        /// 返回两端点距离 |p1 - p0|
        TFUNCTION()
        T getSegmentLength() const;

        /// 返回线段长度与两端半径之和 |p1 - p0| + 2 * radius
        TFUNCTION()
        T getHeight() const;

        /**
         * \brief 判断点到线段 p0-p1 的距离是否不超过半径（含表面）
         * \param [in] point : 待测点
         * \return 点到线段上最近点的距离平方不大于半径平方时返回 true
         * \note 投影参数夹到 [0, 1]。p0 与 p1 重合时最近点就是 p0。
         */
        TFUNCTION()
        bool contains(const TVector3<T> &point) const;

        /**
         * \brief 生成两端点与半径的调试字符串
         * \return 依次拼接 Point0、Point1 的 getDebugString() 以及 Radius 数值
         */
        String getDebugString() const;

    private:
        /// 线段端点 0，该端半球的球心
        TVector3<T> mPoint0;
        /// 线段端点 1，该端半球的球心
        TVector3<T> mPoint1;
        /// 半径
        T           mRadius;
    };
}

#include "T3DCapsule.inl"

#endif    /*__T3D_CAPSULE_H__*/