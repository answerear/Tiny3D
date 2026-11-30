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


#ifndef __T3D_CAPSULE_BOUND_H__
#define __T3D_CAPSULE_BOUND_H__


#include "Bound/T3DBound.h"


namespace Tiny3D
{
    /**
     * \brief 胶囊体碰撞体。局部胶囊保存在 mOriginalCapsule，世界胶囊由 update() 写入 mCapsule
     */
    TCLASS()
    class T3D_ENGINE_API CapsuleBound : public Bound
    {
        TRTTI_ENABLE(Bound)
        TRTTI_FRIEND

    public:
        /**
         * \brief 用默认构造创建 CapsuleBound
         * \return 新建实例的智能指针。未传入 UUID，保持 INVALID，构造时不注册到组件表
         */
        static CapsuleBoundPtr create();

        /// 析构，函数体为空
        ~CapsuleBound() override;

        /**
         * \brief 返回本组件的形状
         * \return 固定为 Type::CAPSULE
         */
        TFUNCTION()
        Type getType() const override;

        /**
         * \brief 默认构造一个新 CapsuleBound，再调用 cloneProperties 复制属性
         * \return T3D_FAILED(cloneProperties) 成立时返回 nullptr，否则返回新实例。新实例的 UUID 保持 INVALID
         */
        ComponentPtr clone() const override;

        /**
         * \brief 用两端点和半径重建局部胶囊，并立刻把同一份数据写入 mCapsule
         * \param [in] p0 : 线段端点 0
         * \param [in] p1 : 线段端点 1
         * \param [in] radius : 半径，原样写入，不检查正负
         */
        TFUNCTION()
        void setParams(const Vector3 &p0, const Vector3 &p1, Real radius)
        {
            setOriginalCapsule(Capsule(p0, p1, radius));
        }

        /**
         * \brief 用中心、圆柱半高、半径和轴重建局部胶囊，并立刻把同一份数据写入 mCapsule
         * \param [in] center : 胶囊中心
         * \param [in] cylinderHalfHeight : 圆柱段半高。端点为 center ± axis * cylinderHalfHeight
         * \param [in] radius : 半径，原样写入
         * \param [in] axis : 轴向。本函数不把它归一化
         */
        TFUNCTION()
        void setParams(const Vector3 &center, Real cylinderHalfHeight,
            Real radius, const Vector3 &axis)
        {
            setOriginalCapsule(Capsule(center, cylinderHalfHeight, radius, axis));
        }

        /// 返回世界空间 mCapsule 的只读引用
        const Capsule &getCapsule() const { return mCapsule; }

        /// 返回局部空间 mOriginalCapsule 的只读引用
        const Capsule &getOriginalCapsule() const { return mOriginalCapsule; }

        /**
         * \brief 返回局部胶囊的端点 0
         * \return mOriginalCapsule.getPoint0() 的只读引用
         */
        TPROPERTY(RTTRFuncName="Point0", RTTRFuncType="getter", "Description"="Capsule segment endpoint 0 in local space")
        const Vector3 &getPoint0() const { return mOriginalCapsule.getPoint0(); }

        /**
         * \brief 返回局部胶囊的端点 1
         * \return mOriginalCapsule.getPoint1() 的只读引用
         */
        TPROPERTY(RTTRFuncName="Point1", RTTRFuncType="getter", "Description"="Capsule segment endpoint 1 in local space")
        const Vector3 &getPoint1() const { return mOriginalCapsule.getPoint1(); }

        /// 返回 mOriginalCapsule 的半径
        TPROPERTY(RTTRFuncName="Radius", RTTRFuncType="getter", "Description"="Capsule radius in local space")
        Real getRadius() const { return mOriginalCapsule.getRadius(); }

        /**
         * \brief 取得可视化用的 Renderable
         * \return 固定返回 nullptr
         */
        Renderable *getRenderable() override;

    protected:
        /// 默认构造。UUID 保持 INVALID，不注册到组件表
        CapsuleBound() = default;

        /**
         * \brief 以指定 UUID 调用 Bound 构造
         * \param [in] uuid : 传给 Bound 的 UUID，由 Component 注册到组件表
         */
        CapsuleBound(const UUID &uuid);

        /**
         * \brief 用世界空间 mCapsule 与给定球体调用 IntrCapsuleSphere::test()
         * \param [in] sphere : 世界空间球体
         * \return 球心到胶囊线段的距离平方小于等于两半径之和的平方时返回 true
         */
        bool testSphere(const Sphere &sphere) const override;

        /**
         * \brief 用世界空间 mCapsule 与给定 AABB 调用 IntrCapsuleAabb::test()
         * \param [in] aabb : 世界空间 AABB
         * \return 胶囊线段到 AABB 的距离平方小于等于半径平方时返回 true
         */
        bool testAabb(const Aabb &aabb) const override;

        /**
         * \brief 用世界空间 mCapsule 与给定 OBB 调用 IntrCapsuleObb::test()
         * \param [in] obb : 世界空间 OBB
         * \return 端点减去 OBB 中心后与三轴点积得到局部胶囊，再对半长构成的 AABB 做 IntrCapsuleAabb::test()：线段距离平方小于等于半径平方时返回 true
         */
        bool testObb(const Obb &obb) const override;

        /**
         * \brief 用世界空间 mCapsule 与给定胶囊体调用 IntrCapsuleCapsule::test()
         * \param [in] capsule : 世界空间胶囊体
         * \return 两条线段的距离平方小于等于两半径之和的平方时返回 true
         */
        bool testCapsule(const Capsule &capsule) const override;

        /**
         * \brief 用世界空间 mCapsule 与给定视锥体调用 IntrFrustumCapsule::test()
         * \param [in] frustum : 世界空间视锥体
         * \return 六个裁剪平面依次测试，任一平面判定胶囊体完全在背面（结果小于 0）则返回 false，否则返回 true
         */
        bool testFrustum(const Frustum &frustum) const override;

        /**
         * \brief 基类复制成功后，复制 mOriginalCapsule 与 mCapsule
         * \param [in] src : 源组件。基类返回 T3D_OK 后静态转为 CapsuleBound 并解引用；不检查空指针或动态类型
         * \return 返回 Bound::cloneProperties 的结果；为 T3D_OK 时已复制这两个胶囊体
         */
        TResult cloneProperties(const Component * const src) override;

        /**
         * \brief 用局部到世界变换重算 mCapsule 的端点和半径
         * \note getGameObject() 为空时，定义了 T3D_DEBUG 会断言，否则断言宏为空并继续解引用。TransformNode 为空则不修改 mCapsule。否则两端点用仿射矩阵按点变换，半径乘以 getScaling() 三分量的最大值，不取绝对值。不回写 mOriginalCapsule
         */
        void update();

        /**
         * \brief 每帧回调，只调用 update()
         */
        void onUpdate() override;

    private:
        /**
         * \brief 把同一份胶囊体写入 mOriginalCapsule 和 mCapsule
         * \param [in] capsule : 新的局部胶囊体，同时原样写入世界空间副本
         * \remarks update() 要到下一帧才运行，这里先同步一份，避免剔除读到尚未写入的 mCapsule
         */
        void setOriginalCapsule(const Capsule &capsule)
        {
            mOriginalCapsule = capsule;
            // update() 要等到下一帧才跑，这里先同步一份，避免剔除逻辑读到未初始化的世界胶囊体
            mCapsule = capsule;
        }

        /**
         * \brief 改局部端点 0，保留端点 1 和半径
         * \param [in] p0 : 新的端点 0
         */
        TPROPERTY(RTTRFuncName="Point0", RTTRFuncType="setter", "Description"="Capsule segment endpoint 0 in local space")
        void setPoint0(const Vector3 &p0)
        {
            setOriginalCapsule(Capsule(p0, mOriginalCapsule.getPoint1(),
                mOriginalCapsule.getRadius()));
        }

        /**
         * \brief 改局部端点 1，保留端点 0 和半径
         * \param [in] p1 : 新的端点 1
         */
        TPROPERTY(RTTRFuncName="Point1", RTTRFuncType="setter", "Description"="Capsule segment endpoint 1 in local space")
        void setPoint1(const Vector3 &p1)
        {
            setOriginalCapsule(Capsule(mOriginalCapsule.getPoint0(), p1,
                mOriginalCapsule.getRadius()));
        }

        /**
         * \brief 改局部半径，保留两端点
         * \param [in] radius : 新的半径，原样写入
         */
        TPROPERTY(RTTRFuncName="Radius", RTTRFuncType="setter", "Description"="Capsule radius in local space")
        void setRadius(Real radius)
        {
            setOriginalCapsule(Capsule(mOriginalCapsule.getPoint0(),
                mOriginalCapsule.getPoint1(), radius));
        }

    private:
        /// 局部胶囊体。setParams 与各 setter 经 setOriginalCapsule 写入
        Capsule mOriginalCapsule {};
        /// 世界空间胶囊体。update() 在 Transform 存在时重写；setOriginalCapsule 也会写入同一份局部胶囊
        Capsule mCapsule {};
    };
}

#endif  /*__T3D_CAPSULE_BOUND_H__*/
