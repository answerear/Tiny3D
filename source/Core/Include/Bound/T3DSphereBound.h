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


#ifndef __T3D_SPHERE_BOUND_H__
#define __T3D_SPHERE_BOUND_H__


#include "Bound/T3DBound.h"


namespace Tiny3D
{
    /**
     * \brief 球体碰撞体。局部球保存在 mOriginalSphere，世界球由 update() 写入 mSphere
     */
    TCLASS()
    class T3D_ENGINE_API SphereBound : public Bound
    {
        TRTTI_ENABLE(Bound)
        TRTTI_FRIEND

    public:
        /**
         * \brief 用默认构造创建 SphereBound
         * \return 新建实例的智能指针。未传入 UUID，保持 INVALID，构造时不注册到组件表
         */
        static SphereBoundPtr create();

        /// 析构，函数体为空
        ~SphereBound() override;

        /**
         * \brief 返回本组件的形状
         * \return 固定为 Type::SPHERE
         */
        TFUNCTION()
        Type getType() const override;

        /**
         * \brief 默认构造一个新 SphereBound，再调用 cloneProperties 复制属性
         * \return T3D_FAILED(cloneProperties) 成立时返回 nullptr，否则返回新实例。新实例的 UUID 保持 INVALID
         */
        ComponentPtr clone() const override;

        /**
         * \brief 用球心和半径重建局部球体，并立刻把同一份数据写入 mSphere
         * \param [in] center : 局部球心
         * \param [in] radius : 局部半径，原样写入，不检查正负
         */
        TFUNCTION()
        void setParams(const Vector3 &center, Real radius)
        {
            Sphere sphere;
            sphere.setCenter(center);
            sphere.setRadius(radius);
            setOriginalSphere(sphere);
        }

        /// 返回世界空间 mSphere 的只读引用
        const Sphere &getSphere() const { return mSphere; }

        /// 返回局部空间 mOriginalSphere 的只读引用
        const Sphere& getOriginalSphere() const { return mOriginalSphere; }

        /**
         * \brief 返回局部球心
         * \return mOriginalSphere.getCenter() 的只读引用
         */
        TPROPERTY(RTTRFuncName="Center", RTTRFuncType="getter", "Description"="Sphere center in local space")
        const Vector3 &getCenter() const { return mOriginalSphere.getCenter(); }

        /// 返回 mOriginalSphere 的半径
        TPROPERTY(RTTRFuncName="Radius", RTTRFuncType="getter", "Description"="Sphere radius in local space")
        Real getRadius() const { return mOriginalSphere.getRadius(); }

        /**
         * \brief 取得可视化用的 Renderable
         * \return 固定返回 nullptr
         */
        Renderable *getRenderable() override;

    protected:
        /// 默认构造。UUID 保持 INVALID，不注册到组件表
        SphereBound() = default;

        /**
         * \brief 以指定 UUID 调用 Bound 构造
         * \param [in] uuid : 传给 Bound 的 UUID，由 Component 注册到组件表
         */
        SphereBound(const UUID &uuid);

        /**
         * \brief 用世界空间 mSphere 与给定球体调用 IntrSphereSphere::test()
         * \param [in] sphere : 世界空间球体
         * \return 两球心距离的平方小于两半径之和的平方时返回 true
         */
        bool testSphere(const Sphere &sphere) const override;

        /**
         * \brief 用世界空间 mSphere 与给定 AABB 调用 IntrSphereAabb::test()
         * \param [in] aabb : 世界空间 AABB
         * \return IntrSphereAabb::test() 的结果。该实现在两个指针都非空时直接返回 true；此处传入的是对象地址，因此当前恒为 true
         */
        bool testAabb(const Aabb &aabb) const override; 

        /**
         * \brief 用世界空间 mSphere 与给定 OBB 调用 IntrSphereObb::test()
         * \param [in] obb : 世界空间 OBB
         * \return IntrSphereObb::test() 的结果。该实现在两个指针都非空时直接返回 true；此处传入的是对象地址，因此当前恒为 true
         */
        bool testObb(const Obb &obb) const override;

        /**
         * \brief 用世界空间 mSphere 与给定胶囊体调用 IntrCapsuleSphere::test()
         * \param [in] capsule : 世界空间胶囊体
         * \return 球心到胶囊线段的距离平方小于等于两半径之和的平方时返回 true
         */
        bool testCapsule(const Capsule &capsule) const override;

        /**
         * \brief 用世界空间 mSphere 与给定视锥体调用 IntrFrustumSphere::test()
         * \param [in] frustum : 世界空间视锥体
         * \return 六个裁剪平面依次测试，任一平面判定球体完全在背面（结果小于 0）则返回 false，否则返回 true
         */
        bool testFrustum(const Frustum &frustum) const override;

        /**
         * \brief 基类复制成功后，复制 mOriginalSphere 与 mSphere
         * \param [in] src : 源组件。基类返回 T3D_OK 后静态转为 SphereBound 并解引用；不检查空指针或动态类型
         * \return 返回 Bound::cloneProperties 的结果；为 T3D_OK 时已复制这两个球体
         */
        TResult cloneProperties(const Component * const src) override;
        
        /**
         * \brief 用局部到世界变换重算 mSphere 的球心和半径
         * \note getGameObject() 为空时，定义了 T3D_DEBUG 会断言，否则断言宏为空并继续解引用。TransformNode 为空则不修改 mSphere。否则把它静态转为 Transform3D：球心用仿射矩阵按点变换（w 为 1），半径乘以 getScaling() 三分量的最大值，不取绝对值。不回写 mOriginalSphere，避免下一帧再乘一次变换
         */
        void update();

        /**
         * \brief 每帧回调，只调用 update()
         */
        void onUpdate() override;

    private:
        /**
         * \brief 把同一份球体写入 mOriginalSphere 和 mSphere
         * \param [in] sphere : 新的局部球体，同时原样写入世界空间副本
         * \remarks update() 要到下一帧才运行，这里先同步一份，避免剔除读到尚未写入的 mSphere
         */
        void setOriginalSphere(const Sphere &sphere)
        {
            mOriginalSphere = sphere;
            // update() 要等到下一帧才跑，这里先同步一份，避免剔除逻辑读到未初始化的世界球体
            mSphere = sphere;
        }

        /**
         * \brief 改局部球心并保持当前半径
         * \param [in] center : 新的局部球心
         */
        TPROPERTY(RTTRFuncName="Center", RTTRFuncType="setter", "Description"="Sphere center in local space")
        void setCenter(const Vector3 &center)
        {
            setParams(center, mOriginalSphere.getRadius());
        }

        /**
         * \brief 改局部半径并保持当前球心
         * \param [in] radius : 新的局部半径，原样写入
         */
        TPROPERTY(RTTRFuncName="Radius", RTTRFuncType="setter", "Description"="Sphere radius in local space")
        void setRadius(Real radius)
        {
            setParams(mOriginalSphere.getCenter(), radius);
        }

    private:
        /// 局部球体。setParams、setCenter、setRadius 经 setOriginalSphere 写入
        Sphere    mOriginalSphere {};
        /// 世界空间球体。update() 在 Transform 存在时重写；setOriginalSphere 也会写入同一份局部球
        Sphere    mSphere {};
    };
}

#endif  /*__T3D_SPHERE_BOUND_H__*/
