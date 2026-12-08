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


#ifndef __T3D_BOUND_H__
#define __T3D_BOUND_H__


#include "T3DPrerequisites.h"
#include "Component/T3DComponent.h"


namespace Tiny3D
{
    /**
     * \brief 碰撞体组件基类，按对方形状把相交测试分发给派生类，并保存分组与版本号惰性更新机制
     * \remarks test() 与派生类世界几何体访问器通过 ensureUpdated() 按 Transform3D 世界版本号惰性同步。
     *          启用开关统一复用 Component::mEnabled（默认 true，supportsEnabled() 返回 true）。
     */
    TCLASS()
    class T3D_ENGINE_API Bound : public Component
    {
        TRTTI_ENABLE(Component)
        TRTTI_FRIEND

    public:
        /**
         * \brief test() 用来分支的碰撞体形状
         */
        TENUM()
        enum class Type : uint32_t
        {
            /// 无对应分支。test() 遇到该值走 default，返回 false
            NONE = 0,
            /// 球体。test() 转为 SphereBound 并调用 testSphere
            SPHERE,
            /// 轴对齐包围盒。test() 转为 AabbBound 并调用 testAabb
            AABB,
            /// 有向包围盒。test() 转为 ObbBound 并调用 testObb
            OBB,
            /// 胶囊体。test() 转为 CapsuleBound 并调用 testCapsule
            CAPSULE,
            /// 视锥体。test() 转为 FrustumBound 并调用 testFrustum
            FRUSTUM,
        };

        /// 析构，函数体为空
        ~Bound() override;

        /**
         * \brief 本组件使用基类 Component::mEnabled 开关
         * \return 返回 true
         */
        bool supportsEnabled() const override { return true; }

        /**
         * \brief 返回本碰撞体的形状，供 test() 分发
         * \return 派生类给出的 Type。本类不提供实现
         */
        TFUNCTION("Description"="Bound Type")
        virtual Type getType() const = 0;

        /// 把 mGroupID 写成 groupID，不做校验
        TPROPERTY(RTTRFuncName="groupID", RTTRFuncType="setter", "Description"="Group ID")
        void setGroupID(ID groupID) { mGroupID = groupID; }

        /// 返回 mGroupID
        TPROPERTY(RTTRFuncName="groupID", RTTRFuncType="getter", "Description"="Group ID")
        ID getGroupID() const { return mGroupID; }

        /**
         * \brief 先刷新自身世界空间几何体，再按对方 getType() 取出其世界空间几何体并调用对应的 test*
         * \param [in] bound : 对方碰撞体。不检查空指针，直接调用 getType()
         * \return SPHERE、AABB、OBB、CAPSULE、FRUSTUM 返回对应 test* 的结果；NONE 及其他值返回 false
         * \remarks 按枚举静态转换为具体派生类
         */
        TFUNCTION()
        virtual bool test(Bound *bound) const;

        /// 把 mIsCollisionSource 写成 isSource，不做其他处理
        TPROPERTY(RTTRFuncName="collisionSource", RTTRFuncType="setter", "Description"="Collision Source")
        void setCollisionSource(bool isSource) { mIsCollisionSource = isSource; }

        /// 返回 mIsCollisionSource
        TPROPERTY(RTTRFuncName="collisionSource", RTTRFuncType="getter", "Description"="Collision Source")
        bool isCollisionSource() const { return mIsCollisionSource; }

        /**
         * \brief 取得可视化用的 Renderable
         * \return 纯虚函数。现有 AabbBound、SphereBound、ObbBound、CapsuleBound、FrustumBound 的实现都返回 nullptr
         */
        virtual Renderable *getRenderable() = 0;

    protected:
        /// 默认构造。UUID 保持 INVALID，不注册到组件表
        Bound() = default;

        /**
         * \brief 以指定 UUID 构造，并由 Component 注册到组件表
         * \param [in] uuid : 写入 mUUID 并作为组件表键的 UUID
         */
        Bound(const UUID &uuid);

        /**
         * \brief 检查宿主 Transform3D 世界版本号，必要时调用 update() 并同步 mCachedDirtyVersion
         */
        virtual void ensureUpdated() const;

        /**
         * \brief 按当前宿主变换重算世界空间几何体
         */
        virtual void update() const = 0;

        /**
         * \brief 用本碰撞体的世界空间几何体测试给定球体
         * \param [in] sphere : 世界空间球体
         * \return 由派生类实现决定
         */
        virtual bool testSphere(const Sphere &sphere) const = 0;

        /**
         * \brief 用本碰撞体的世界空间几何体测试给定 AABB
         * \param [in] aabb : 世界空间 AABB
         * \return 由派生类实现决定
         */
        virtual bool testAabb(const Aabb &aabb) const = 0;

        /**
         * \brief 用本碰撞体的世界空间几何体测试给定 OBB
         * \param [in] obb : 世界空间 OBB
         * \return 由派生类实现决定
         */
        virtual bool testObb(const Obb &obb) const = 0;

        /**
         * \brief 用本碰撞体的世界空间几何体测试给定胶囊体
         * \param [in] capsule : 世界空间胶囊体
         * \return 由派生类实现决定
         */
        virtual bool testCapsule(const Capsule &capsule) const = 0;

        /**
         * \brief 用本碰撞体的世界空间几何体测试给定视锥体
         * \param [in] frustum : 世界空间视锥体
         * \return 由派生类实现决定
         */
        virtual bool testFrustum(const Frustum &frustum) const = 0;

        /**
         * \brief 先调用 Component::cloneProperties，成功后再复制分组、可移动、碰撞源标志，并重置 mCachedDirtyVersion 为 0
         * \param [in] src : 源组件。基类返回 T3D_OK 后被静态转为 Bound 并解引用；不检查空指针或动态类型
         * \return 返回 Component::cloneProperties 的结果
         */
        TResult cloneProperties(const Component * const src) override;

    protected:
        /// 缓存的上一次同步的世界变换版本号（0 表示尚未同步）
        mutable uint64_t    mCachedDirtyVersion {0};
        
    private:
        /// 分组 ID，默认 T3D_INVALID_ID
        ID          mGroupID {T3D_INVALID_ID};
        /// 可移动标志，默认 false。没有访问器，只在 cloneProperties 里被复制
        bool        mIsMovable {false};
        /// 碰撞源标志，默认 false
        bool        mIsCollisionSource {false};
    };
}


#endif  /*__T3D_BOUND_H__*/
