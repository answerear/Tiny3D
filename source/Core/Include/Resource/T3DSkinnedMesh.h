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

#ifndef __T3D_SKINNED_MESH_H__
#define __T3D_SKINNED_MESH_H__


#include "Resource/T3DMesh.h"
#include "Component/T3DBone.h"


namespace Tiny3D
{
    /**
     * \brief 带骨架和骨骼动画引用的网格。isDynamicVertices 固定返回 true
     */
    TCLASS()
    class T3D_ENGINE_API SkinnedMesh : public Mesh
    {
        TRTTI_ENABLE(Mesh)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 按名称创建不含骨架引用的 SkinnedMesh
         * \param [in] name : 传给 Mesh 的资源名称
         * \return 新建对象。骨架与动画指针保持 nullptr，两个 UUID 保持类内初值
         */
        static SkinnedMeshPtr create(const String &name);

        /**
         * \brief 移动网格数据并绑定骨架与骨骼动画
         * \param [in] name : 资源名称
         * \param [in] attributes : 顶点属性，被移动
         * \param [in] vertices : CPU 顶点数据，被移动
         * \param [in] strides : 各 stream 顶点跨度，被移动
         * \param [in] offsets : 各 stream 顶点偏移，被移动
         * \param [in] submeshes : 子网格，被移动
         * \param [in] skeleton : 保存其指针，并写入 getUUID()。不能为 nullptr
         * \param [in] skeletalAni : 保存其指针，并写入 getUUID()。不能为 nullptr
         * \param [in] position : 节点平移
         * \param [in] orientation : 节点旋转
         * \param [in] scaling : 节点缩放
         * \param [in] meshNodeName : 节点名
         * \return 新建对象。基类构造会把 mCreatedFromData 置为 true
         */
        static SkinnedMeshPtr create(const String &name,
            VertexAttributes &&attributes, Vertices &&vertices,
            VertexStrides &&strides, VertexOffsets &&offsets,
            SubMeshes &&submeshes, Skeleton *skeleton,
            SkeletalAnimation *skeletalAni, 
            const Vector3 &position, const Quaternion &orientation, const Vector3 &scaling,
            const String &meshNodeName);

        /// 析构函数体为空。CPU 顶点仍由 Mesh 析构释放
        ~SkinnedMesh() override;

        /**
         * \brief 返回资源类型
         * \return 固定为 Type::kSkinnedMesh
         */
        Type getType() const override;

        /// 返回已保存的骨架 UUID mSkeletonUUID
        TPROPERTY(RTTRFuncName="SkeletonUUID", RTTRFuncType="getter")
        const UUID &getSkeletonUUID() const
        {
            return mSkeletonUUID;
        }
        
        /// 返回已保存的骨骼动画 UUID mSkeletalAniUUID
        TPROPERTY(RTTRFuncName="SkeletalAnimationUUID", RTTRFuncType="getter")
        const UUID &getSkeletalAnimationUUID() const
        {
            return mSkeletalAniUUID;
        }

        /**
         * \brief 返回运行时骨架
         * \return mSkeleton。默认构造和仅名称构造时为 nullptr；完整构造后为传入对象。generateRenderResource 会用按 UUID 加载的结果覆盖，加载为空则为 nullptr
         */
        Skeleton *getSkeleton() const { return mSkeleton; }
        
        /**
         * \brief 返回运行时骨骼动画
         * \return mSkeletalAni。默认构造和仅名称构造时为 nullptr；完整构造后为传入对象。generateRenderResource 会用按 UUID 加载的结果覆盖，加载为空则为 nullptr
         */
        SkeletalAnimation *getSkeletalAnimation() const { return mSkeletalAni; }

#if defined (T3D_DEBUG)
        /**
         * \brief 拼接关节树和骨骼动画关键帧的调试文本
         * \return 关节层级，加上 mSkeletalAni 每个 AnimationClip 的时长，以及各轨道的平移、旋转（YXZ 欧拉角，度）和缩放关键帧
         * \note mIsBonesDirty 为 true 时先重建关节树。直接使用 mJoints[mJointRootIdx] 和 mSkeletalAni，二者无效时未做检查
         */
        String getDebugInfo() const override;
#endif

    protected:
        /// 默认构造，成员保持类内初值
        SkinnedMesh() = default;
        
        /**
         * \brief 以名称构造，不绑定骨架和动画
         * \param [in] name : 传给 Mesh 的资源名称
         */
        SkinnedMesh(const String &name);

        /**
         * \brief 移动网格数据，并保存骨架、动画指针及其 UUID
         * \param [in] name : 资源名称
         * \param [in] attributes : 顶点属性，被移动
         * \param [in] vertices : CPU 顶点数据，被移动
         * \param [in] strides : 各 stream 顶点跨度，被移动
         * \param [in] offsets : 各 stream 顶点偏移，被移动
         * \param [in] submeshes : 子网格，被移动
         * \param [in] skeleton : 写入 mSkeleton，并用 getUUID() 写 mSkeletonUUID。不能为 nullptr
         * \param [in] skeletalAni : 写入 mSkeletalAni，并用 getUUID() 写 mSkeletalAniUUID。不能为 nullptr
         * \param [in] position : 节点平移
         * \param [in] orientation : 节点旋转
         * \param [in] scaling : 节点缩放
         * \param [in] meshNodeName : 节点名
         */
        SkinnedMesh(const String &name, VertexAttributes &&attributes,
            Vertices &&vertices, VertexStrides &&strides,
            VertexOffsets &&offsets, SubMeshes &&submeshes, Skeleton *skeleton,
            SkeletalAnimation *skeletalAni,
            const Vector3 &position, const Quaternion &orientation, const Vector3 &scaling,
            const String &meshNodeName);
        
        /**
         * \brief 用相同名称创建一个空 SkinnedMesh，并拷贝包围体种子
         * \return 新对象。不复制顶点、子网格、骨架 UUID、动画 UUID 和对应指针
         */
        ResourcePtr clone() const override;

        /**
         * \brief 只转发到 Mesh::cloneProperties
         * \param [in] src : 传给 Mesh::cloneProperties。为 nullptr 时父类不改包围体种子
         * \remarks 把 src 静态转为 SkinnedMesh 后未再使用，因此不复制骨架和动画字段
         */
        void cloneProperties(const Resource * const src) override;

        /**
         * \brief 转发到 Mesh::onCreate
         * \return Mesh::onCreate 的返回值。mCreatedFromData 为 true 时会进入本类 generateRenderResource(nullptr)
         */
        TResult onCreate() override;
        
        /**
         * \brief 转发到 Mesh::onLoad
         * \param [in] archive : 原样传给 Mesh::onLoad
         * \return Mesh::onLoad 的返回值。其内部会调用本类 generateRenderResource
         */
        TResult onLoad(Archive *archive) override;

        /**
         * \brief 先生成网格渲染资源，再按 UUID 加载骨架和骨骼动画
         * \param [in] archive : 传给 Mesh::generateRenderResource，以及 SkeletonManager::loadSkeleton 与 AnimationManager::loadSkeletalAnimation
         * \return 只返回 Mesh::generateRenderResource 的结果。骨架或动画加载为空不会改写该返回值
         * \remarks 无论网格渲染资源是否成功，都把两次 load 的结果写入 mSkeleton 与 mSkeletalAni。
         *          调试构建把 mIsBonesDirty 置 true 后立即重建关节树，并用不经检查的 mJoints[mJointRootIdx] 打日志
         */
        TResult generateRenderResource(Archive *archive) override;

    private:
        /// 把 mSkeletalAniUUID 写成 skeletalAniUUID
        TPROPERTY(RTTRFuncName="SkeletalAnimationUUID", RTTRFuncType="setter")
        void setSkeletalAnimationUUID(const UUID &skeletalAniUUID)
        {
            mSkeletalAniUUID = skeletalAniUUID;
        }
        
        /// 把 mSkeletonUUID 写成 skeletonUUID
        TPROPERTY(RTTRFuncName="SkeletonUUID", RTTRFuncType="setter")
        void setSkeletonUUID(const UUID &skeletonUUID)
        {
            mSkeletonUUID = skeletonUUID;
        }

        /**
         * \brief 蒙皮顶点使用可写的动态缓冲
         * \return 固定返回 true。Mesh::generateRenderResource 据此把 POSITION 与 NORMAL 所在槽建成 Dynamic、CPUWrite、kBoth
         */
        bool isDynamicVertices() const override { return true; }

#if defined (T3D_DEBUG)
        /**
         * \brief 按骨架根骨骼的深度优先顺序重建调试关节树
         * \remarks 先 clearJoints，再读取 mSkeleton->getRootBoneGameObject()，不检查 mSkeleton。根为空则直接返回。
         *          只收录带 Bone 组件的节点。没有父节点、或父节点不在这批骨骼里时写入 mJointRootIdx，多次命中时保留最后一次。结果存入 mJoints 与 mAllBoneGOs
         */
        void populateBoneHierarchy() const;

        /**
         * \brief 删除 mJoints 中的每个 JointNode 并清空数组
         * \remarks 不改 mJointRootIdx 和 mAllBoneGOs
         */
        void clearJoints() const;
#endif
        
    protected:
        /// 骨架 UUID。完整构造从 skeleton->getUUID() 写入，也可由 setter 写入
        UUID mSkeletonUUID {};
        /// 骨骼动画 UUID。完整构造从 skeletalAni->getUUID() 写入，也可由 setter 写入
        UUID mSkeletalAniUUID {};

        /// 运行时骨架。默认构造与仅名称构造时为 nullptr；generateRenderResource 会按 UUID 覆盖
        SkeletonPtr mSkeleton {nullptr};
        /// 运行时骨骼动画。默认构造与仅名称构造时为 nullptr；generateRenderResource 会按 UUID 覆盖
        SkeletalAnimationPtr mSkeletalAni {nullptr};

    private:
#if defined (T3D_DEBUG)
        /// 为 true 时 getDebugInfo 会先重建关节树。generateRenderResource 在调试构建里也会把它置 true 后立即重建
        mutable bool mIsBonesDirty {true};

        using JointChildren = TArray<uint16_t>;
        
        /**
         * \brief 调试关节树的一个节点，保存自身序号和子节点序号
         */
        struct JointNode
        {
            /// 默认构造。joint 为 Bone::kInvalidIndex，children 为空
            JointNode() = default;
            
            uint16_t joint {Bone::kInvalidIndex};
            JointChildren children {};
        };

        using Joints = TArray<JointNode*>;
        /// populateBoneHierarchy 写入的关节节点。clearJoints 会删除并清空
        mutable Joints mJoints {};
        /// 调试树根在 mJoints 中的下标。根骨骼为空时保持原值
        mutable uint16_t mJointRootIdx {Bone::kInvalidIndex};
        /// 深度优先收集到的骨骼 GameObject，下标与 mJoints 一致
        mutable TArray<GameObject*> mAllBoneGOs {};

        /**
         * \brief 递归格式化一棵关节子树
         * \param [in] node : 当前节点。用 node->joint 索引 mAllBoneGOs
         * \param [in] tabCount : 行首制表符个数。子节点调用时加一
         * \return 本节点名称；若有 Transform3D 再附局部平移、YXZ 欧拉角（度）和缩放，随后拼接每个子节点
         * \note 不检查 node 是否为空
         */
        String getBoneDebugString(JointNode *node, int32_t tabCount) const;
#endif
    };
}


#endif    /*__T3D_SKINNED_MESH_H__*/
