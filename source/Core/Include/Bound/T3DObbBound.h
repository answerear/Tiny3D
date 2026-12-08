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


#ifndef __T3D_OBB_BOUND_H__
#define __T3D_OBB_BOUND_H__


#include "Bound/T3DBound.h"


namespace Tiny3D
{
    /**
     * \brief 有向包围盒碰撞体。局部 OBB 保存在 mOriginalObb，世界 OBB 由 update() 写入 mObb
     */
    TCLASS()
    class T3D_ENGINE_API ObbBound : public Bound
    {
        TRTTI_ENABLE(Bound)
        TRTTI_FRIEND

    public:
        /**
         * \brief 用新生成的 UUID 构造 ObbBound
         * \return 新建实例的智能指针。该构造会把 UUID 注册进组件表
         */
        static ObbBoundPtr create();

        /// 析构，函数体为空
        ~ObbBound() override;

        /**
         * \brief 返回本组件的形状
         * \return 固定为 Type::OBB
         */
        TFUNCTION("Description"="Bound Type")
        Type getType() const override;

        /**
         * \brief 默认构造一个新 ObbBound，再调用 cloneProperties 复制属性
         * \return T3D_FAILED(cloneProperties) 成立时返回 nullptr，否则返回新实例。新实例的 UUID 保持 INVALID
         */
        ComponentPtr clone() const override;

        /// 返回世界空间 mObb 的只读引用（必要时按 Transform3D 世界版本号惰性重算）
        const Obb &getObb() const { ensureUpdated(); return mObb; }

        /// 返回局部空间 mOriginalObb 的只读引用
        const Obb& getOriginalObb() const { return mOriginalObb; }

        /**
         * \brief 返回局部 OBB 的中心
         * \return mOriginalObb.getCenter() 的只读引用
         */
        TPROPERTY(RTTRFuncName="Center", RTTRFuncType="getter", "Description"="Box center in local space")
        const Vector3 &getCenter() const { return mOriginalObb.getCenter(); }

        /// 返回 mOriginalObb 第 0 轴的只读引用。getAxis 会断言下标在 [0, 3) 内
        TPROPERTY(RTTRFuncName="XAxis", RTTRFuncType="getter", "Description"="First axis direction in local space")
        const Vector3 &getXAxis() const { return mOriginalObb.getAxis(0); }

        /// 返回 mOriginalObb 第 1 轴的只读引用
        TPROPERTY(RTTRFuncName="YAxis", RTTRFuncType="getter", "Description"="Second axis direction in local space")
        const Vector3 &getYAxis() const { return mOriginalObb.getAxis(1); }

        /// 返回 mOriginalObb 第 2 轴的只读引用
        TPROPERTY(RTTRFuncName="ZAxis", RTTRFuncType="getter", "Description"="Third axis direction in local space")
        const Vector3 &getZAxis() const { return mOriginalObb.getAxis(2); }

        /**
         * \brief 返回局部 OBB 的三轴半长
         * \return 由 getExtent(0/1/2) 组成的 Vector3，按值返回
         */
        TPROPERTY(RTTRFuncName="Extents", RTTRFuncType="getter", "Description"="Half extents along the three axes in local space")
        Vector3 getExtents() const
        {
            return Vector3(mOriginalObb.getExtent(0), mOriginalObb.getExtent(1),
                mOriginalObb.getExtent(2));
        }

        /**
         * \brief 把同一中心写入 mObb 和 mOriginalObb，并重置 mCachedDirtyVersion
         * \param [in] center : 新中心。轴和半长保持原值
         */
        TPROPERTY(RTTRFuncName="Center", RTTRFuncType="setter", "Description"="Box center in local space")
        void setCenter(const Vector3 &center)
        {
            mObb.setCenter(center);
            mOriginalObb.setCenter(center);
            mCachedDirtyVersion = 0;
        }

        /**
         * \brief 把同一组三轴方向写入 mObb 和 mOriginalObb，并重置 mCachedDirtyVersion
         * \param [in] axis0 : 第 0 轴方向，原样写入，不归一化
         * \param [in] axis1 : 第 1 轴方向，原样写入，不归一化
         * \param [in] axis2 : 第 2 轴方向，原样写入，不归一化
         */
        TFUNCTION()
        void setAxis(const Vector3 &axis0, const Vector3 &axis1, const Vector3 &axis2)
        {
            mObb.setAxis(axis0, axis1, axis2);
            mOriginalObb.setAxis(axis0, axis1, axis2);
            mCachedDirtyVersion = 0;
        }

        /**
         * \brief 把同一组三轴半长写入 mObb 和 mOriginalObb，并重置 mCachedDirtyVersion
         * \param [in] extent0 : 第 0 轴半长
         * \param [in] extent1 : 第 1 轴半长
         * \param [in] extent2 : 第 2 轴半长
         */
        TFUNCTION()
        void setExtent(Real extent0, Real extent1, Real extent2)
        {
            mObb.setExtent(0, extent0);
            mObb.setExtent(1, extent1);
            mObb.setExtent(2, extent2);

            mOriginalObb.setExtent(0, extent0);
            mOriginalObb.setExtent(1, extent1);
            mOriginalObb.setExtent(2, extent2);
            mCachedDirtyVersion = 0;
        }

        /**
         * \brief 取得可视化用的 Renderable
         * \return 固定返回 nullptr
         */
        Renderable *getRenderable() override;

    protected:
        /// 默认构造。UUID 保持 INVALID，不注册到组件表
        ObbBound() = default;

        /**
         * \brief 以指定 UUID 调用 Bound 构造
         * \param [in] uuid : 传给 Bound 的 UUID，由 Component 注册到组件表
         */
        ObbBound(const UUID &uuid);

        /**
         * \brief 用世界空间 mObb 与给定球体调用 IntrSphereObb::test()
         * \param [in] sphere : 世界空间球体
         * \return IntrSphereObb::test() 的结果。该实现在两个指针都非空时直接返回 true；此处传入的是对象地址，因此当前恒为 true
         */
        bool testSphere(const Sphere &sphere) const override;

        /**
         * \brief 用世界空间 mObb 与给定 AABB 调用 IntrAabbObb::test()
         * \param [in] aabb : 世界空间 AABB
         * \return IntrAabbObb::test() 的结果。该实现在两个指针都非空时直接返回 true；此处传入的是对象地址，因此当前恒为 true
         */
        bool testAabb(const Aabb &aabb) const override;

        /**
         * \brief 用世界空间 mObb 与给定 OBB 调用 IntrObbObb::test()
         * \param [in] obb : 世界空间 OBB
         * \return IntrObbObb::test() 的结果。该实现在两个指针都非空时直接返回 true；此处传入的是对象地址，因此当前恒为 true
         */
        bool testObb(const Obb &obb) const override;

        /**
         * \brief 用世界空间 mObb 与给定胶囊体调用 IntrCapsuleObb::test()
         * \param [in] capsule : 世界空间胶囊体
         * \return 端点减去 OBB 中心后与三轴点积得到局部胶囊，再对半长构成的 AABB 做 IntrCapsuleAabb::test()：线段距离平方小于等于半径平方时返回 true
         */
        bool testCapsule(const Capsule &capsule) const override;

        /**
         * \brief 用世界空间 mObb 与给定视锥体调用 IntrFrustumObb::test()
         * \param [in] frustum : 世界空间视锥体
         * \return 六个裁剪平面依次测试，任一平面判定 OBB 完全在背面（结果小于 0）则返回 false，否则返回 true
         */
        bool testFrustum(const Frustum &frustum) const override;

        /**
         * \brief 基类复制成功后，复制 mObb 与 mOriginalObb
         * \param [in] src : 源组件。基类返回 T3D_OK 后静态转为 ObbBound 并解引用；不检查空指针或动态类型
         * \return 返回 Bound::cloneProperties 的结果；为 T3D_OK 时已复制这两个 OBB
         */
        TResult cloneProperties(const Component * const src) override;
        
        /**
         * \brief 用局部到世界的仿射矩阵重算 mObb
         * \note getGameObject() 为空时，定义了 T3D_DEBUG 会断言，否则断言宏为空并继续解引用。TransformNode 为空则不修改 mObb。否则中心按点变换；各轴先乘半长再按点变换，长度作为新半长，然后除以该长度得到方向。长度为 0 时没有保护。不回写 mOriginalObb
         */
        void update() const override;

    private:
        /**
         * \brief 把同一份 OBB 写入 mOriginalObb 和 mObb，并重置 mCachedDirtyVersion 以触发下次重算
         * \param [in] obb : 新的局部 OBB，同时原样写入世界空间副本
         */
        void setOriginalObb(const Obb &obb)
        {
            mOriginalObb = obb;
            mObb = obb;
            mCachedDirtyVersion = 0;
        }

        /**
         * \brief 替换第 0 轴，保留当前第 1、第 2 轴，并同时写入两个 OBB
         * \param [in] axis : 新的第 0 轴方向
         * \remarks getYAxis 与 getZAxis 返回 mOriginalObb 内部轴的引用，这里先按值拷贝再调用 setAxis
         */
        TPROPERTY(RTTRFuncName="XAxis", RTTRFuncType="setter", "Description"="First axis direction in local space")
        void setXAxis(const Vector3 &axis)
        {
            const Vector3 y = getYAxis();
            const Vector3 z = getZAxis();
            setAxis(axis, y, z);
        }

        /**
         * \brief 替换第 1 轴，保留当前第 0、第 2 轴，并同时写入两个 OBB
         * \param [in] axis : 新的第 1 轴方向
         * \remarks 另外两轴先按值拷贝，再调用 setAxis
         */
        TPROPERTY(RTTRFuncName="YAxis", RTTRFuncType="setter", "Description"="Second axis direction in local space")
        void setYAxis(const Vector3 &axis)
        {
            const Vector3 x = getXAxis();
            const Vector3 z = getZAxis();
            setAxis(x, axis, z);
        }

        /**
         * \brief 替换第 2 轴，保留当前第 0、第 1 轴，并同时写入两个 OBB
         * \param [in] axis : 新的第 2 轴方向
         * \remarks 另外两轴先按值拷贝，再调用 setAxis
         */
        TPROPERTY(RTTRFuncName="ZAxis", RTTRFuncType="setter", "Description"="Third axis direction in local space")
        void setZAxis(const Vector3 &axis)
        {
            const Vector3 x = getXAxis();
            const Vector3 y = getYAxis();
            setAxis(x, y, axis);
        }

        /**
         * \brief 用一个 Vector3 同时设置三轴半长
         * \param [in] extents : 三轴半长，按值传入，再拆成 x、y、z 调用 setExtent
         */
        TPROPERTY(RTTRFuncName="Extents", RTTRFuncType="setter", "Description"="Half extents along the three axes in local space")
        void setExtents(Vector3 extents)
        {
            setExtent(extents.x(), extents.y(), extents.z());
        }
        
    private:
        /// 世界空间 OBB。update() 在 Transform 存在时重写；setCenter、setAxis、setExtent、setOriginalObb 也会写入
        mutable Obb mObb {};
        /// 局部 OBB。上述 setter 与 setOriginalObb 写入；轴的 getter 读这里
        Obb         mOriginalObb {};
    };
}


#endif  /*__T3D_OBB_BOUND_H__*/
