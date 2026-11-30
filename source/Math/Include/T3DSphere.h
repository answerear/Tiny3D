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

#ifndef __T3D_SPHERE_H__
#define __T3D_SPHERE_H__


#include "T3DMathPrerequisites.h"
#include "T3DVector3.h"
#include "T3DMatrix3.h"
#include "T3DReal.h"


namespace Tiny3D
{
    /**
     * \brief 点集生成球时传给 TSphere::build 的算法选择
     */
    TENUM()
    enum class SphereBuildOption : uint32_t
    {
        kByWelzl = 0,   ///< 调用 buildByWelzl，用 recurseMinSphere 的结果覆盖当前球
        kByRitter,      ///< 调用 buildByRitter，按轴向端点差的长度平方选初始球再逐点外扩
        kByAverage,     ///< 调用 buildByAverage，球心为点的算术平均，半径为到球心的最大距离
    };

    /**
     * \brief 用球心和半径表示的球，可从点或点集写回这两个量，并按点到球心的欧氏长度判断是否在半径内
     * \tparam [in] T : 标量类型，实现中与 TVector3、TMatrix3、TReal、TMath 一起运算
     */
    TSTRUCT()
    template <typename T>
    struct TSphere
    {
        TRTTI_FRIEND

    public:
        /**
         * \brief 构造球心在原点、半径为 0 的球
         */
        TSphere();

        /**
         * \brief 用单点构造球：球心为该点，半径为 TReal<T>::ZERO
         * \param [in] p0 : 球心
         */
        TSphere(const TVector3<T> &p0);

        /**
         * \brief 由两点设置半径与球心
         * \param [in] p0 : 第一个点
         * \param [in] p1 : 第二个点
         * \note 令 o = TReal<T>::HALF * (p1 - p0)。半径为 o.normalize() 的返回值：
         *       长度大于 TReal<T>::ZERO 时返回该长度，否则返回 0 并把 o 清零。球心为 p0 + o。
         *       长度大于 0 时 normalize 已把 o 变成单位向量，球心是 p0 沿 (p1 - p0) 走出的单位长度。
         *       两点重合时球心为 p0、半径为 0。
         */
        TSphere(const TVector3<T> &p0, const TVector3<T> &p1);
//         TSphere(const TVector3<T> &p0, const TVector3<T> &p1,
//             const TVector3<T> &p2);
//         /// 通过空间四点构造包围球
//         TSphere(const TVector3<T> &p0, const TVector3<T> &p1,
//             const TVector3<T> &p2, const TVector3<T> &p3);
        /**
         * \brief 按给定球心和半径构造，不检查半径正负
         * \param [in] center : 球心
         * \param [in] radius : 半径，原样写入
         */
        TSphere(const TVector3<T> &center, const T &radius);

        /**
         * \brief 拷贝球心与半径
         * \param [in] sphere : 源球
         */
        TSphere(const TSphere &sphere);

        /**
         * \brief 用另一球的球心与半径覆盖自身
         * \param [in] sphere : 源球
         * \return 自身引用
         */
        TSphere &operator =(const TSphere &sphere);

        /**
         * \brief 按选项用点集覆盖当前球；选项不是已知枚举值时直接返回
         * \param [in] points : 点数组，实现不检查空指针。选项为 kByRitter 且 count 为 0 时会读取 points[0]
         * \param [in] count : 点的个数
         * \param [in] option : 算法，默认 SphereBuildOption::kByRitter
         * \note kByWelzl、kByRitter、kByAverage 分别转给对应的 buildBy*。
         *       其他值走 default 分支，不修改自身。
         */
        TFUNCTION()
        void build(const TVector3<T> points[], size_t count, 
            SphereBuildOption option = SphereBuildOption::kByRitter);

        /**
         * \brief 由三点计算偏移并写回球心与半径；分母为 0 时失败且不修改自身
         * \param [in] p0 : 第一个点，偏移从这里起算
         * \param [in] p1 : 第二个点
         * \param [in] p2 : 第三个点
         * \return 分母不为 0 时写回并返回 true，否则返回 false
         * \note 令 a = p1 - p0，b = p2 - p0，n = a × b，分母 = 2 * (n · n)。
         *       分母等于 TReal<T>::ZERO 时立即返回。否则
         *       o = (|b|^2 * (n × a) + |a|^2 * (b × n)) / 分母，
         *       半径 = o.normalize() 的返回值，球心 = p0 + o。
         *       长度大于 TReal<T>::ZERO 时 normalize 会把 o 改成单位向量，半径是归一化前的长度。
         */
        TFUNCTION()
        bool build(const TVector3<T> &p0, const TVector3<T> &p1,
            const TVector3<T> &p2);

        /**
         * \brief 由四点计算偏移并写回球心与半径；行列式为 0 时失败且不修改自身
         * \param [in] p0 : 第一个点，偏移从这里起算
         * \param [in] p1 : 第二个点
         * \param [in] p2 : 第三个点
         * \param [in] p3 : 第四个点
         * \return 分母不为 0 时写回并返回 true，否则返回 false
         * \note 令 a = p1 - p0，b = p2 - p0，c = p3 - p0，
         *       以 a、b、c 为行构造 TMatrix3，分母 = 2 * 行列式。
         *       分母等于 TReal<T>::ZERO 时立即返回。否则令 n = a × b，
         *       o = (|c|^2 * n + |b|^2 * (c × a) + |a|^2 * (b × c)) / 分母，
         *       半径 = o.normalize() 的返回值，球心 = p0 + o。
         *       长度大于 TReal<T>::ZERO 时 normalize 会把 o 改成单位向量，半径是归一化前的长度。
         */
        TFUNCTION()
        bool build(const TVector3<T> &p0, const TVector3<T> &p1,
            const TVector3<T> &p2, const TVector3<T> &p3);
        
        /// 返回球心的常量引用
        TPROPERTY(RTTRFuncName="center", RTTRFuncType="getter")
        const TVector3<T> &getCenter() const;
        /// 返回球心的可修改引用
        TVector3<T> &getCenter();

        /// 返回半径的常量引用
        TPROPERTY(RTTRFuncName="radius", RTTRFuncType="getter")
        const T &getRadius() const;
        /// 返回半径的可修改引用
        T &getRadius();

        /// 用给定向量覆盖球心
        TPROPERTY(RTTRFuncName="center", RTTRFuncType="setter")
        void setCenter(const TVector3<T> &center);

        /// 用给定值覆盖半径，不检查正负
        TPROPERTY(RTTRFuncName="radius", RTTRFuncType="setter")
        void setRadius(const T &radius);

        /**
         * \brief 判断点到球心的欧氏长度是否小于等于半径
         * \param [in] point : 待测点
         * \return (point - mCenter).length() <= mRadius 时返回 true，相等也算在球内。length() 非负，半径为负时返回 false
         */
        TFUNCTION()
        bool contains(const TVector3<T> &point) const;

        /**
         * \brief 拼调试字符串："Center : "、球心的 getDebugString()、" Radius : " 与半径
         * \return 上述内容组成的 String
         */
        String getDebugString() const;

    protected:
        /**
         * \brief 建指针数组调用 recurseMinSphere，把返回球赋给自身，再断言各点到球心的长度不超过半径
         * \param [in] points : 点数组，只读取坐标
         * \param [in] count : 点个数。为 0 时循环不执行，结果是原点、半径 0 的默认球
         * \note 断言使用 T3D_ASSERT，仅在定义 T3D_DEBUG 时生效。
         */
        void buildByWelzl(const TVector3<T> points[], size_t count);

        /**
         * \brief 按边界点数构造候选球，并把到球心平方距离大于 0 的点换到指针数组前端后递归
         * \param [in,out] points : 点指针数组。边界点在当前指针之前（points[-1] 起共 b 个）；扫描时只交换指针顺序，不改点坐标
         * \param [in] count : 本次扫描的指针个数
         * \param [in] b : 边界点个数，默认 0
         * \return 递归结束后的球。b 为 4 时构造完立即返回，不再扫描
         * \note b 为 0：原点、半径 0。b 为 1：单点、半径 0。b 为 2：两点构造。
         *       b 为 3 或 4：对边界点调用对应 build。build 返回 false 时再调用
         *       recurseMinSphere(points + 1, b, b)，返回值被丢弃，候选球保持默认球。
         *       b 为 4 时无论 build 成败都在此返回，不扫描；b 为 3 时无论成败都继续扫描。
         *       b 不是 0 到 4 时，候选球保持默认构造（原点、半径 0）再进入扫描。
         *       扫描中平方距离大于 TReal<T>::ZERO 时，把该指针换到数组前端，并以
         *       recurseMinSphere(points + 1, i, b + 1) 的结果替换候选球，i 为当前下标。比较的是平方距离，不看半径。
         */
        TSphere recurseMinSphere(TVector3<T> *points[], size_t count, size_t b = 0);

        /**
         * \brief 按轴向端点差的长度平方选一对端点作初始球，再把平方距离超过半径平方的点并入并外扩
         * \param [in] points : 点数组。count 为 0 时仍会读取 points[0]
         * \param [in] count : 点个数。端点扫描从下标 1 到 count - 1，初始端点下标为 0
         * \note 在 x、y、z 上各取分量最小与最大的点，比较这两点之差的长度平方 dx、dy、dz。
         *       dz 严格大于 dx 和 dy 时选 z；否则 dy 严格大于 dx 和 dz 时选 y；其余情况（含并列）选 x。
         *       球心初值为所选两端点的中点，半径初值为中点到 max 端点的长度。
         *       若某点相对当前球心的平方距离大于半径平方，令距离为该平方距离的平方根，
         *       新半径 = (距离 + 原半径) * TReal<T>::HALF，k = (新半径 - 原半径) / 距离，
         *       然后把半径改为新半径，球心加上 (点 - 原球心) * k。
         *       最后写入 mCenter 与 mRadius。
         */
        void buildByRitter(const TVector3<T> points[], size_t count);

        /**
         * \brief 球心取点坐标的算术平均，半径取各点到球心的最大距离
         * \param [in] points : 点数组
         * \param [in] count : 点个数
         * \note count 大于 0 时，球心为各点之和除以 T(count)，半径为最大平方距离的平方根。
         *       count 为 0 时不进入循环，球心保持 TVector3 默认值 (0, 0, 0)，半径保持 TReal<T>::MINUS_ONE。
         */
        void buildByAverage(const TVector3<T> points[], size_t count);

    private:
        TVector3<T> mCenter;    ///< 球心
        T           mRadius;    ///< 半径
    };
}

#include "T3DSphere.inl"

#endif    /*__T3D_SPHERE_H__*/
