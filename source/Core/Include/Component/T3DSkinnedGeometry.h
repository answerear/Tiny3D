/*******************************************************************************
 * MIT License
 *
 * Copyright (c) 2024 Answer Wong
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, publish, distribute, sublicense, and/or sell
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

#ifndef __T3D_SKINNED_GEOMETRY_H__
#define __T3D_SKINNED_GEOMETRY_H__


#include "Component/T3DGeometry.h"
#include "Animation/T3DAnimationPlayer.h"


namespace Tiny3D
{
    /**
     * \brief 蒙皮网格渲染组件，从骨架模板克隆运行时骨骼子树，并用 AnimationPlayer 播放动画
     */
    TCLASS()
    class T3D_ENGINE_API SkinnedGeometry : public Geometry
    {
        TRTTI_ENABLE(Geometry)
        TRTTI_FRIEND
        
    public:
        /// 释放所持有的 AnimationPlayer
        ~SkinnedGeometry() override;

        /**
         * \brief 默认构造一个 SkinnedGeometry，并拷贝当前实例的属性
         * \return cloneProperties 成功返回新组件；失败返回 nullptr
         * \note 走默认构造，因此新实例的 AnimationPlayer 为空；骨骼子树也不在此处克隆
         */
        ComponentPtr clone() const override;
    
        /**
         * \brief 按当前 SkinnedMesh 的骨架模板克隆一份运行时骨骼子树，并建立名称表与 DFS 索引
         * \return 成功返回 T3D_OK。Mesh 为空、Skeleton 为空、模板根骨骼为空、克隆失败，或宿主没有 TransformNode 时，返回 T3D_ERR_RES_INVALID_OBJECT
         * \remarks 已有骨骼根时先置空并清空骨骼表。当前 Mesh 按 SkinnedMesh 使用，不做类型判断。
         *          只收录带 Bone 组件的节点：名称表以 GameObject 名称为键，数组按模板 DFS 顺序压入。
         *          宿主 TransformNode 有父节点时，把克隆根挂到该父节点下；没有父节点时不挂接，仍返回 T3D_OK。
         *          宿主 TransformNode 无效时会丢掉已克隆的根再返回错误。
         */
        TResult populateAllChildren();

        /// 返回骨骼名称到 GameObject 的映射
        const BoneGameObjectsMap &getAllBones() const { return mAllBones; }

        /// 返回骨骼 GameObject 数组；populateAllChildren 按骨架模板的 DFS 顺序写入
        const BoneGameObjects &getBoneGameObjects() const { return mBoneGameObjects; }

        /// 返回默认动画剪辑名称
        TPROPERTY(RTTRFuncName="DefaultClip", RTTRFuncType="getter")
        const String &getDefaultClipName() const { return mDefaultClipName; }

        /// 设置默认动画剪辑名称
        TPROPERTY(RTTRFuncName="DefaultClip", RTTRFuncType="setter")
        void setDefaultClipName(const String &name) { mDefaultClipName = name; }

        /// 返回是否使用 GPU 蒙皮
        TPROPERTY(RTTRFuncName="GPUSkinning", RTTRFuncType="getter")
        bool isGPUSkinning() const { return mIsGPUSkinning; }

        /// 设置是否使用 GPU 蒙皮
        TPROPERTY(RTTRFuncName="GPUSkinning", RTTRFuncType="setter")
        void setGPUSkinning(bool isGPUSkinning) { mIsGPUSkinning = isGPUSkinning; }

        /**
         * \brief 播放一个动画剪辑，不启用交叉淡入
         * \param [in] clipName : 剪辑名称，交给 AnimationPlayer::playClip
         * \param [in] isLoop : 是否循环播放
         * \return playClip 得到的播放 ID 不是 AnimationPlayer::INVALID_ID 时返回 true，否则返回 false
         * \note 断言 mAnimationPlayer 非空。isBlending 固定传 false，isGPUSkinning 使用当前开关。成功与否都会把返回的 ID 写入 mPlaybackID。
         */
        bool play(const String &clipName, bool isLoop);
        
        /**
         * \brief 停止 mPlaybackID 对应的播放，并把播放 ID 置为无效
         * \return stopPlayback 返回成功时为 true，否则为 false
         * \note 断言 mAnimationPlayer 非空。无论 stopPlayback 是否成功，都会把 mPlaybackID 设为 AnimationPlayer::INVALID_ID。
         */
        bool stop();

        /**
         * \brief 暂停 mPlaybackID 对应的播放
         * \return pausePlayback 返回成功时为 true，否则为 false
         * \note 断言 mAnimationPlayer 非空
         */
        bool pause();

        /**
         * \brief 恢复 mPlaybackID 对应的播放
         * \return resumePlayback 返回成功时为 true，否则为 false
         * \note 断言 mAnimationPlayer 非空
         */
        bool resume();

        /// 返回 AnimationPlayer；默认构造的实例为 nullptr
        AnimationPlayerPtr getAnimationPlayer() const { return mAnimationPlayer; }

        /// 返回当前播放 ID，缺省为 AnimationPlayer::INVALID_ID
        ID getPlaybackID() const { return mPlaybackID; }
        
    protected:
        /// 默认构造；AnimationPlayer 保持为空
        SkinnedGeometry() = default;

        /**
         * \brief 以指定 UUID 构造，并创建绑定到自身的 AnimationPlayer
         * \param [in] uuid : 转交给 Geometry 的组件标识
         */
        SkinnedGeometry(const UUID &uuid);

        /**
         * \brief 拷贝默认剪辑名与 GPU 蒙皮开关
         * \param [in] src : 源组件，按 SkinnedGeometry 静态转换后读取
         * \return 先调用 Geometry::cloneProperties，失败则返回其错误码，否则返回 T3D_OK
         * \note 不拷贝骨骼表、骨骼根、AnimationPlayer 与播放 ID
         */
        TResult cloneProperties(const Component * const src) override;

        /// 转调 Geometry::onPostLoad
        void onPostLoad() override;

        /**
         * \brief 先按 Geometry 加载网格与材质，再构建骨骼子树
         * \param [in] archive : 原样传给 Geometry::onLoadResource
         * \note 无论网格是否加载成功，都会调用 populateAllChildren
         */
        void onLoadResource(Archive *archive) override;

        /// 转调 Geometry::onStart
        void onStart() override;

        /**
         * \brief 调用 AnimationPlayer::updateAnimation
         * \note 调用前断言 mAnimationPlayer 非空
         */
        void onUpdate() override;

        /**
         * \brief 置空骨骼根、清空骨骼表后转调 Geometry::onDestroy
         */
        void onDestroy() override;
        
        /**
         * \brief 按 SubMesh 的材质 UUID 克隆独立实例材质，供蒙皮实例单独使用
         * \remarks mSubMesh 为空时记警告并返回。材质未加载时记错误并返回。
         *          成功时把 mIsDynamicBatch 设为 false，mMaterial 与 mSharedMaterial 都指向同一份克隆材质。
         */
        void generateRenderMaterial() override;
        
    protected:
        /// 动画播放器
        AnimationPlayerPtr mAnimationPlayer {nullptr};

        /// 克隆出的骨骼根节点 GameObject（该实例独占的运行时骨骼副本）
        GameObjectPtr mRootBoneGameObject {nullptr};

        /// 骨骼名称到 GameObject 的映射
        BoneGameObjectsMap mAllBones {};
        /// 按模板 DFS 顺序排列的骨骼 GameObject 数组
        BoneGameObjects mBoneGameObjects {};

        /// 默认动画剪辑名称
        String mDefaultClipName {};
        
        /// 当前播放会话 ID
        ID mPlaybackID {AnimationPlayer::INVALID_ID};
        
        /// 是否 GPU 蒙皮
        bool mIsGPUSkinning {false};
    };
}


#endif  /*__T3D_SKINNED_GEOMETRY_H__*/
