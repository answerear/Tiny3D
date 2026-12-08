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


#ifndef __T3D_FRUSTUM_BOUND_H__
#define __T3D_FRUSTUM_BOUND_H__


#include "Bound/T3DBound.h"


namespace Tiny3D
{
    /**
     * \brief 视锥体碰撞体。update() 用同对象 Camera 的投影矩阵乘视图矩阵重建六个裁剪平面
     * \remarks 通过 mCachedDirtyVersion（Transform3D 世界版本）与 mCachedProjMVersion（Camera 投影版本）
     *          惰性同步视锥；GameObject::frustumCulling 取相机对象上的 FrustumBound，再对其调用 test 决定是否提交 Renderable
     */
    TCLASS()
    class T3D_ENGINE_API FrustumBound : public Bound
    {
        TRTTI_ENABLE(Bound)
        TRTTI_FRIEND

    public:
        /**
         * \brief 用新生成的 UUID 构造 FrustumBound
         * \return 新建实例的智能指针。该构造会把 UUID 注册进组件表
         */
        static FrustumBoundPtr create();

        /// 析构，函数体为空
        ~FrustumBound() override;

        /**
         * \brief 返回本组件的形状
         * \return 固定为 Type::FRUSTUM
         */
        TFUNCTION("Description"="Bound Type")
        Type getType() const override;

        /**
         * \brief 默认构造一个新 FrustumBound，再调用 cloneProperties 复制属性
         * \return T3D_FAILED(cloneProperties) 成立时返回 nullptr，否则返回新实例。新实例的 UUID 保持 INVALID，mXformNode 仍为空
         */
        ComponentPtr clone() const override;

        /// 返回 mFrustum 的只读引用（必要时按 Transform3D 与 Camera 版本号惰性同步）
        const Frustum &getFrustum() const { ensureUpdated(); return mFrustum; }

        /**
         * \brief 显式从宿主 Camera 与 Transform3D 同步视锥体六个裁剪平面
         * \remarks 内部调用 ensureUpdated()，在 ForwardRenderPipeline::cull() 剔除前集中预热
         */
        void syncFromCamera() { ensureUpdated(); }

        /**
         * \brief 返回 mOriginalFrustum 的只读引用
         * \return 与 mFrustum 一起被 setFrustumFace、setFrustumFaces 和 setOriginalFrustum 写入的那一份
         * \remarks update() 每次同步也会更新这两份视锥体
         */
        const Frustum& getOriginalFrustum() const { return mOriginalFrustum; }

        /**
         * \brief 把同一裁剪平面写入 mFrustum 和 mOriginalFrustum 的指定面
         * \param [in] face : 面枚举。Frustum::setFace 在 face 不在 [0, E_MAX_FACE) 时断言
         * \param [in] plane : 写入该面的平面
         */
        TFUNCTION()
        void setFrustumFace(Face face, const Plane &plane);

        /**
         * \brief 按 Face 枚举顺序把若干平面同时写入两个视锥体
         * \param [in] plane : 平面数组。planeCount 大于 0 时不检查空指针，直接读取 plane[i]
         * \param [in] planeCount : 要写入的平面个数。大于 E_MAX_FACE 时断言
         * \remarks 下标 i 写入 (Face)i，0 对应 E_FACE_TOP。只改这些下标，其余面保持原值
         */
        TFUNCTION()
        void setFrustumFaces(Plane *plane, size_t planeCount);

        /**
         * \brief 取得可视化用的 Renderable
         * \return 固定返回 nullptr
         */
        Renderable *getRenderable() override;

    protected:
        /// 默认构造。UUID 保持 INVALID，不注册到组件表
        FrustumBound() = default;

        /**
         * \brief 以指定 UUID 调用 Bound 构造
         * \param [in] uuid : 传给 Bound 的 UUID，由 Component 注册到组件表
         */
        FrustumBound(const UUID &uuid);

        /**
         * \brief 用 mFrustum 与给定球体调用 IntrFrustumSphere::test()
         * \param [in] sphere : 世界空间球体
         * \return 六个裁剪平面依次测试，任一平面判定球体完全在背面（结果小于 0）则返回 false，否则返回 true
         */
        bool testSphere(const Sphere &sphere) const override;

        /**
         * \brief 用 mFrustum 与给定 AABB 调用 IntrFrustumAabb::test()
         * \param [in] aabb : 世界空间 AABB
         * \return 六个裁剪平面依次测试，任一平面判定 AABB 完全在背面（结果小于 0）则返回 false，否则返回 true
         */
        bool testAabb(const Aabb &aabb) const override;

        /**
         * \brief 用 mFrustum 与给定 OBB 调用 IntrFrustumObb::test()
         * \param [in] obb : 世界空间 OBB
         * \return 六个裁剪平面依次测试，任一平面判定 OBB 完全在背面（结果小于 0）则返回 false，否则返回 true
         */
        bool testObb(const Obb &obb) const override;

        /**
         * \brief 用 mFrustum 与给定胶囊体调用 IntrFrustumCapsule::test()
         * \param [in] capsule : 世界空间胶囊体
         * \return 六个裁剪平面依次测试，任一平面判定胶囊体完全在背面（结果小于 0）则返回 false，否则返回 true
         */
        bool testCapsule(const Capsule &capsule) const override;

        /**
         * \brief 视锥与视锥的测试入口
         * \param [in] frustum : 对方视锥体。函数体不读取该参数
         * \return 固定返回 false
         * \note 实现注明当前没有视锥与视锥的检测
         */
        bool testFrustum(const Frustum &frustum) const override;

        /**
         * \brief 检查宿主 Transform3D 世界版本号与 Camera 投影版本号，必要时调用 update() 并同步两个版本号
         * \remarks 宿主无 Transform3D 或 Camera 组件时安全跳过，避免手动构造测试视锥体时崩溃
         */
        void ensureUpdated() const override;

        /**
         * \brief 基类复制成功后，复制 mFrustum 与 mOriginalFrustum，并重置版本号缓存
         * \param [in] src : 源组件。基类返回 T3D_OK 后静态转为 FrustumBound 并解引用；不检查空指针或动态类型
         * \return 返回 Bound::cloneProperties 的结果；为 T3D_OK 时已复制这两个视锥体。不复制 mXformNode
         */
        TResult cloneProperties(const Component * const src) override;

        /**
         * \brief 从同对象 Camera 的投影矩阵乘视图矩阵提取六个裁剪平面，并写入两个视锥体
         * \note 宿主 GameObject 或 Camera 为空时安全跳过。近平面用第 3 行加第 2 行，远平面用第 3 行减第 2 行，与实现注释中的 OpenGL 行组合一致；每个平面都会 normalize
         */
        void update() const override;

        /**
         * \brief 先调用 Bound::onStart，再缓存所属对象的 Transform 节点
         * \note 不检查 getGameObject() 是否为空。把 getTransformNode() 静态转为 Transform3D 后赋给 mXformNode
         */
        void onStart() override;

        /**
         * \brief 把 mXformNode 置空，再调用 Bound::onDestroy
         */
        void onDestroy() override;

    private:
        /**
         * \brief 把同一份视锥体写入 mOriginalFrustum 和 mFrustum，并重置版本缓存
         * \param [in] frustum : 新的视锥体，同时原样写入两份
         */
        void setOriginalFrustum(const Frustum &frustum)
        {
            mOriginalFrustum = frustum;
            mFrustum = frustum;
            mCachedDirtyVersion = 0;
            mCachedProjMVersion = 0;
        }

    private:
        /// 视锥体。update()、setFrustumFace、setFrustumFaces、setOriginalFrustum 都会写入
        mutable Frustum mFrustum {};
        /// 与 mFrustum 成对写入的另一份视锥体。update() 也会更新它
        mutable Frustum mOriginalFrustum {};

        /// 缓存的 Camera 投影版本号（0 表示尚未同步）
        mutable uint64_t mCachedProjMVersion {0};

        /// onStart 写入、onDestroy 清空的 Transform3D
        Transform3DPtr  mXformNode {nullptr};
    };
}


#endif  /*__T3D_FRUSTUM_BOUND_H__*/
