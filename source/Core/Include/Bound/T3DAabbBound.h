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


#ifndef __T3D_AABB_BOUND_H__
#define __T3D_AABB_BOUND_H__


#include "Bound/T3DBound.h"


namespace Tiny3D
{
    /**
     * \brief 轴对齐包围盒碰撞体。局部盒保存在 mOriginalAabb，世界盒由 update() 写入 mAabb
     */
    TCLASS()
    class T3D_ENGINE_API AabbBound : public Bound
    {
         TRTTI_ENABLE(Bound)
         TRTTI_FRIEND

    public:
        /**
         * \brief 用新生成的 UUID 构造 AabbBound
         * \return 新建实例的智能指针。该构造会把 UUID 注册进组件表
         */
        static AabbBoundPtr create();

        /// 析构，函数体为空
        ~AabbBound() override;

        /**
         * \brief 返回本组件的形状
         * \return 固定为 Type::AABB
         */
        TFUNCTION("Description"="Bound Type")
        Type getType() const override;

        /**
         * \brief 默认构造一个新 AabbBound，再调用 cloneProperties 复制属性
         * \return T3D_FAILED(cloneProperties) 成立时返回 nullptr，否则返回新实例。新实例的 UUID 保持 INVALID
         */
        ComponentPtr clone() const override;

        /// 返回世界空间 mAabb 的只读引用
        const Aabb &getAabb() const { return mAabb; }

        /// 返回局部空间 mOriginalAabb 的只读引用
        const Aabb& getOriginalAabb() const { return mOriginalAabb; }

        /**
         * \brief 返回局部 AABB 的中心
         * \return mOriginalAabb.getCenter() 的只读引用
         */
        TPROPERTY(RTTRFuncName="Center", RTTRFuncType="getter", "Description"="Box center in local space")
        const Vector3 &getCenter() const { return mOriginalAabb.getCenter(); }

        /**
         * \brief 返回局部 AABB 三轴全长
         * \return 以 getWidth、getHeight、getDepth 组成的 Vector3，即各轴 max 减 min
         */
        TPROPERTY(RTTRFuncName="Size", RTTRFuncType="getter", "Description"="Box size along the three axes in local space")
        Vector3 getSize() const
        {
            return Vector3(mOriginalAabb.getWidth(), mOriginalAabb.getHeight(),
                mOriginalAabb.getDepth());
        }

        /**
         * \brief 用各轴最小、最大值重建局部 AABB，并立刻把同一份数据写入 mAabb
         * \param [in] minX : 最小点的 X
         * \param [in] maxX : 最大点的 X
         * \param [in] minY : 最小点的 Y
         * \param [in] maxY : 最大点的 Y
         * \param [in] minZ : 最小点的 Z
         * \param [in] maxZ : 最大点的 Z
         * \remarks 不检查 min 与 max 的大小关系。世界空间重算要等到下一次 update()
         */
        TFUNCTION()
        void setParams(Real minX, Real maxX, Real minY, Real maxY, Real minZ, Real maxZ)
        {
            Aabb aabb;
            aabb.setParam(Vector3(minX, minY, minZ), Vector3(maxX, maxY, maxZ));
            setOriginalAabb(aabb);
        }

        /**
         * \brief 取得可视化用的 Renderable
         * \return 固定返回 nullptr
         */
        Renderable *getRenderable() override;
        
    protected:
        /// 默认构造。UUID 保持 INVALID，不注册到组件表
        AabbBound() = default;

        /**
         * \brief 以指定 UUID 调用 Bound 构造
         * \param [in] uuid : 传给 Bound 的 UUID，由 Component 注册到组件表
         */
        AabbBound(const UUID &uuid);

        /**
         * \brief 用世界空间 mAabb 与给定球体调用 IntrSphereAabb::test()
         * \param [in] sphere : 世界空间球体
         * \return IntrSphereAabb::test() 的结果。该实现在两个指针都非空时直接返回 true；此处传入的是对象地址，因此当前恒为 true
         */
        bool testSphere(const Sphere &sphere) const override;

        /**
         * \brief 用世界空间 mAabb 与给定 AABB 调用 IntrAabbAabb::test()
         * \param [in] aabb : 世界空间 AABB
         * \return IntrAabbAabb::test() 的结果。该实现在两个指针都非空时直接返回 true；此处传入的是对象地址，因此当前恒为 true
         */
        bool testAabb(const Aabb &aabb) const override;

        /**
         * \brief 用世界空间 mAabb 与给定 OBB 调用 IntrAabbObb::test()
         * \param [in] obb : 世界空间 OBB
         * \return IntrAabbObb::test() 的结果。该实现在两个指针都非空时直接返回 true；此处传入的是对象地址，因此当前恒为 true
         */
        bool testObb(const Obb &obb) const override;

        /**
         * \brief 用世界空间 mAabb 与给定胶囊体调用 IntrCapsuleAabb::test()
         * \param [in] capsule : 世界空间胶囊体
         * \return 胶囊线段到 mAabb 的距离平方小于等于半径平方时返回 true
         */
        bool testCapsule(const Capsule &capsule) const override;

        /**
         * \brief 用世界空间 mAabb 与给定视锥体调用 IntrFrustumAabb::test()
         * \param [in] frustum : 世界空间视锥体
         * \return 六个裁剪平面依次测试，任一平面判定 AABB 完全在背面（结果小于 0）则返回 false，否则返回 true
         */
        bool testFrustum(const Frustum &frustum) const override;

        /**
         * \brief 基类复制成功后，复制 mAabb 与 mOriginalAabb
         * \param [in] src : 源组件。基类返回 T3D_OK 后静态转为 AabbBound 并解引用；不检查空指针或动态类型
         * \return 返回 Bound::cloneProperties 的结果；为 T3D_OK 时已复制这两个 AABB
         */
        TResult cloneProperties(const Component * const src) override;
        
        /**
         * \brief 用所属 GameObject 的局部到世界变换重算 mAabb
         * \note getGameObject() 为空时，定义了 T3D_DEBUG 会断言，否则断言宏为空并继续解引用。TransformNode 为空则不修改 mAabb。否则把它静态转为 Transform3D，以平移为起点；仿射矩阵元素大于 0 时用对应 min 累加到最小点、用 max 累加到最大点，否则对调这两端
         */
        void update();

        /**
         * \brief 每帧回调，只调用 update()
         */
        void onUpdate() override;

    private:
        /**
         * \brief 把同一份 AABB 写入 mOriginalAabb 和 mAabb
         * \param [in] aabb : 新的局部空间 AABB，同时原样写入世界空间副本
         * \remarks update() 要到下一帧才运行，这里先同步一份，避免剔除读到尚未写入的 mAabb
         */
        void setOriginalAabb(const Aabb &aabb)
        {
            mOriginalAabb = aabb;
            // update() 要等到下一帧才跑，这里先同步一份，避免剔除逻辑读到未初始化的世界包围盒
            mAabb = aabb;
        }

        /**
         * \brief 改局部中心并保持当前三轴全长
         * \param [in] center : 新的局部中心，与 getSize() 一起重建 AABB
         */
        TPROPERTY(RTTRFuncName="Center", RTTRFuncType="setter", "Description"="Box center in local space")
        void setCenter(const Vector3 &center)
        {
            resetOriginalAabb(center, getSize());
        }

        /**
         * \brief 改局部三轴全长并保持当前中心
         * \param [in] size : 三轴全长，按值传入，与 getCenter() 一起重建 AABB
         */
        TPROPERTY(RTTRFuncName="Size", RTTRFuncType="setter", "Description"="Box size along the three axes in local space")
        void setSize(Vector3 size)
        {
            resetOriginalAabb(getCenter(), size);
        }

        /**
         * \brief 用中心和全长重建局部 AABB，并同步到 mAabb
         * \param [in] center : 局部中心
         * \param [in] size : 三轴全长。半长为各分量乘 REAL_HALF，再交给 setParam
         */
        void resetOriginalAabb(const Vector3 &center, const Vector3 &size)
        {
            const Vector3 half = size * REAL_HALF;
            Aabb aabb;
            aabb.setParam(center - half, center + half);
            setOriginalAabb(aabb);
        }

    private:
        /// 世界空间 AABB。update() 在 Transform 存在时重写；setOriginalAabb 也会写入同一份局部盒
        Aabb    mAabb {};
        /// 局部空间 AABB。setParams、setCenter、setSize 经 setOriginalAabb 写入
        Aabb    mOriginalAabb {};
    };
}

#endif  /*__T3D_AABB_BOUND_H__*/
