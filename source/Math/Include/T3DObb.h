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

#ifndef __T3D_OBB_H__
#define __T3D_OBB_H__


#include "T3DMathPrerequisites.h"
#include "T3DVector3.h"


namespace Tiny3D
{
    /**
     * \brief TObb::build 选择点集构建分支的枚举，底层类型为 uint32_t
     */
    TENUM()
    enum class ObbBuildOption : uint32_t
    {
        /// 值为 0。build() 调用 buildByAABB，用各分量最小、最大构造轴对齐盒
        kByAABB = 0,
        /// 值为 1。build() 调用 buildByCovariance；该函数只执行 T3D_ASSERT(0)，不写成员
        kByCovariance = 1,
    };
    
    /**
     * \brief 保存中心、三条轴和三个半长的有向包围盒
     * \tparam [in] T : 中心分量、轴分量与半长使用的标量类型
     */
    TSTRUCT()
    template <typename T>
    struct TObb
    {
        TRTTI_FRIEND

    public:
        /**
         * \brief 中心与三条轴设为 TVector3<T>::ZERO，即 (0, 0, 0)；三个半长设为 0.0
         */
        TObb();
        /**
         * \brief 拷贝中心，并从指针读取三条轴和三个半长
         * \param [in] rkCenter : 赋给 mCenter
         * \param [in] akAxis : 读取 [0]、[1]、[2] 赋给 mAxis；不检查 nullptr，不保存指针
         * \param [in] afExtent : 读取 [0]、[1]、[2] 赋给 mExtent；不检查 nullptr，不保存指针
         */
        TObb(const TVector3<T> &rkCenter, const TVector3<T> *akAxis,
            const T *afExtent);
        /**
         * \brief 按参数分别写入中心、三条轴和三个半长
         * \param [in] rkCenter : 赋给 mCenter
         * \param [in] rkAxis0 : 赋给 mAxis[0]
         * \param [in] rkAxis1 : 赋给 mAxis[1]
         * \param [in] rkAxis2 : 赋给 mAxis[2]
         * \param [in] fExtent0 : 赋给 mExtent[0]
         * \param [in] fExtent1 : 赋给 mExtent[1]
         * \param [in] fExtent2 : 赋给 mExtent[2]
         */
        TObb(const TVector3<T> &rkCenter, const TVector3<T> &rkAxis0,
            const TVector3<T> &rkAxis1, const TVector3<T> &rkAxis2,
            T fExtent0, T fExtent1, T fExtent2);

        /**
         * \brief 按 option 调用构建函数。kByAABB 调用 buildByAABB，kByCovariance 调用 buildByCovariance；switch 没有 default，其他值不修改成员
         * \param [in] points : 传给对应构建函数的点数组
         * \param [in] count : 传给对应构建函数的点数
         * \param [in] option : 分支选择，默认 ObbBuildOption::kByAABB
         */
        TFUNCTION()
        void build(const TVector3<T> points[], size_t count, 
            ObbBuildOption option = ObbBuildOption::kByAABB);

        /**
         * \brief 把中心沿三条半长乘轴的八种符号组合写入 8 个角点
         * \param [out] akVertex : 输出数组。不检查 nullptr。e0、e1、e2 为 mExtent[i] * mAxis[i]。
         *        [0] 为 mCenter-e0-e1-e2，[1] 为 mCenter+e0-e1-e2，[2] 为 mCenter+e0+e1-e2，[3] 为 mCenter-e0+e1-e2，
         *        [4] 为 mCenter-e0-e1+e2，[5] 为 mCenter+e0-e1+e2，[6] 为 mCenter+e0+e1+e2，[7] 为 mCenter-e0+e1+e2
         */
        TFUNCTION()
        void computeVertices(TVector3<T> *akVertex) const;

        /// 返回 mCenter
        TPROPERTY(RTTRFuncName="center", RTTRFuncType="getter")
        const TVector3<T> &getCenter() const;

        /**
         * \brief 断言下标后返回 mAxis[idx]
         * \param [in] idx : 轴下标。调用 T3D_ASSERT(idx >= 0 && idx < 3)。T3D_DEBUG 下该宏展开为 assert，否则展开为空，随后仍 return mAxis[idx]
         * \return mAxis[idx]
         */
        TFUNCTION()
        const TVector3<T> &getAxis(int32_t idx) const;

        /// 返回 mAxis 的首地址
        const TVector3<T> *getAxis() const;

        /**
         * \brief 返回 mExtent[idx]，不检查 idx
         * \param [in] idx : 用作 mExtent 的下标
         * \return mExtent[idx]
         */
        TFUNCTION()
        T getExtent(int32_t idx) const;

        /// 返回 mExtent 的首地址
        const T *getExtent() const;

        /**
         * \brief 把 rkCenter 写入 mCenter
         * \param [in] rkCenter : 新的中心
         */
        TPROPERTY(RTTRFuncName="center", RTTRFuncType="setter")
        void setCenter(const TVector3<T> &rkCenter);

        /**
         * \brief 把三条轴分别写入 mAxis[0]、mAxis[1]、mAxis[2]
         * \param [in] rkAxis0 : 写入 mAxis[0]
         * \param [in] rkAxis1 : 写入 mAxis[1]
         * \param [in] rkAxis2 : 写入 mAxis[2]
         */
        TFUNCTION()
        void setAxis(const TVector3<T> &rkAxis0, const TVector3<T> &rkAxis1,
            const TVector3<T> &rkAxis2);

        /**
         * \brief 断言下标后把 fExtent 写入 mExtent[idx]
         * \param [in] idx : 半长下标。调用 T3D_ASSERT(idx >= 0 && idx < 3)。T3D_DEBUG 下该宏展开为 assert，否则展开为空，随后仍写入 mExtent[idx]
         * \param [in] fExtent : 写入的半长
         */
        TFUNCTION()
        void setExtent(int32_t idx, T fExtent);

        /**
         * \brief 用 stringstream 拼接中心、三条轴和三个半长
         * \return 文本以 "Obb -" 开头，随后 " Center : " 与 mCenter.getDebugString()，" Axis : " 与三条轴的 getDebugString()（", " 分隔），" Extention : " 与 mExtent[0]、mExtent[1]、mExtent[2]（", " 分隔）
         */
        String getDebugString() const;

    protected:
        /**
         * \brief 遍历点集求各分量最小、最大，中心取中点，轴设为坐标轴单位向量，半长取 (max-min) 的一半
         * \param [in] points : 点数组。循环读取 points[i].x()、y()、z()；不检查 nullptr
         * \param [in] count : 循环次数
         * \note 最大初值是 TReal<T>::MINUS_INF，最小初值是 TReal<T>::INF。
         *       mCenter 各分量为 (min+max)*TReal<T>::HALF。
         *       mAxis[0]、[1]、[2] 分别赋 TVector3<T>::UNIT_X、UNIT_Y、UNIT_Z，即 (1, 0, 0)、(0, 1, 0)、(0, 0, 1)。
         *       mExtent 各分量为 (max-min)*TReal<T>::HALF。
         *       count 为 0 时循环不执行，仍用上述初值计算并写入中心、轴和半长
         */
        void buildByAABB(const TVector3<T> points[], size_t count);

        /**
         * \brief 协方差构建入口，当前不修改成员
         * \param [in] points : 未读取
         * \param [in] count : 未读取
         * \note 函数体只有「暂未实现」注释和 T3D_ASSERT(0)
         */
        void buildByCovariance(const TVector3<T> points[], size_t count);

        /// 返回 mAxis[0]
        TPROPERTY(RTTRFuncName="xAxis", RTTRFuncType="getter", "Description"="X Axis")
        const TVector3<T> &getXAxis() const;
        
        /**
         * \brief 把 axis 写入 mAxis[0]
         * \param [in] axis : 新的第 0 条轴
         */
        TPROPERTY(RTTRFuncName="xAxis", RTTRFuncType="setter", "Description"="X Axis")
        void setXAxis(const TVector3<T> &axis);

        /// 返回 mAxis[1]
        TPROPERTY(RTTRFuncName="yAxis", RTTRFuncType="getter", "Description"="Y Axis")
        const TVector3<T> &getYAxis() const;
        
        /**
         * \brief 把 axis 写入 mAxis[1]
         * \param [in] axis : 新的第 1 条轴
         */
        TPROPERTY(RTTRFuncName="yAxis", RTTRFuncType="setter", "Description"="Y Axis")
        void setYAxis(const TVector3<T> &axis);

        /// 返回 mAxis[2]
        TPROPERTY(RTTRFuncName="zAxis", RTTRFuncType="getter", "Description"="Z Axis")
        const TVector3<T> &getZAxis() const;
        
        /**
         * \brief 把 axis 写入 mAxis[2]
         * \param [in] axis : 新的第 2 条轴
         */
        TPROPERTY(RTTRFuncName="zAxis", RTTRFuncType="setter", "Description"="Z Axis")
        void setZAxis(const TVector3<T> &axis);

        /// 返回 mExtent[0]
        TPROPERTY(RTTRFuncName="xExtent", RTTRFuncType="getter", "Description"="Extent along x-axis")
        const T &getXExtent() const;

        /**
         * \brief 把 extent 写入 mExtent[0]
         * \param [in] extent : 新的第 0 个半长
         */
        TPROPERTY(RTTRFuncName="xExtent", RTTRFuncType="setter", "Description"="Extent along x-axis")
        void setXExtent(const T &extent);

        /// 返回 mExtent[1]
        TPROPERTY(RTTRFuncName="yExtent", RTTRFuncType="getter", "Description"="Extent along y-axis")
        const T &getYExtent() const;

        /**
         * \brief 把 extent 写入 mExtent[1]
         * \param [in] extent : 新的第 1 个半长
         */
        TPROPERTY(RTTRFuncName="yExtent", RTTRFuncType="setter", "Description"="Extent along y-axis")
        void setYExtent(const T &extent);

        /// 返回 mExtent[2]
        TPROPERTY(RTTRFuncName="zExtent", RTTRFuncType="getter", "Description"="Extent along z-axis")
        const T &getZExtent() const;

        /**
         * \brief 把 extent 写入 mExtent[2]
         * \param [in] extent : 新的第 2 个半长
         */
        TPROPERTY(RTTRFuncName="zExtent", RTTRFuncType="setter", "Description"="Extent along z-axis")
        void setZExtent(const T &extent);
        
    private:
        TVector3<T> mCenter;
        TVector3<T> mAxis[3];
        T           mExtent[3];
    };
}

#include "T3DObb.inl"

#endif    /*__T3D_OBB_H__*/
