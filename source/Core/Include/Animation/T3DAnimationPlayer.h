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

#ifndef __T3D_ANIMATION_PLAYER_H__
#define __T3D_ANIMATION_PLAYER_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "T3DConfig.h"


namespace Tiny3D
{
    /**
     * \brief 一根骨骼的局部平移、旋转、缩放，以及各通道是否写过采样结果
     */
    struct T3D_ENGINE_API BonePose
    {
        static constexpr uint8_t VALID_TRANSLATION = 0x01; ///< validMask 的平移位
        static constexpr uint8_t VALID_ORIENTATION = 0x02; ///< validMask 的旋转位
        static constexpr uint8_t VALID_SCALING     = 0x04; ///< validMask 的缩放位

        Vector3     translation {Vector3::ZERO};
        Quaternion  orientation {Quaternion::IDENTITY};
        Vector3     scaling     {Vector3::UNIT_SCALE};
        uint8_t     validMask   {0}; ///< 与 VALID_* 按位对应。0 表示三个通道都没有采样结果
    };

    /**
     * \brief 骨骼局部姿势数组。容量是 T3D_MAX_SKIN_BONES，有效项数由 boneCount 给出
     */
    struct T3D_ENGINE_API SkeletonPose
    {
        BonePose    bones[T3D_MAX_SKIN_BONES];
        size_t      boneCount {0}; ///< 采样和混合实际使用的骨骼数量
    };

    /**
     * \brief 绑定一个 SkinnedGeometry，把动画片段采样进骨骼局部变换，并按 CPU 或 GPU 路径蒙皮
     */
    class T3D_ENGINE_API AnimationPlayer : public Object
    {
    public:
        /// 无效播放 ID，值等于 T3D_INVALID_ID
        static const ID INVALID_ID;

        /// 补交叉混合时长时使用的毫秒数，也是 mBlendDurationMS 的初值
        static constexpr uint32_t DEFAULT_BLEND_DURATION_MS = 250;

        /**
         * \brief 一段动画在播放器里的运行时状态
         */
        struct T3D_ENGINE_API ClipState
        {
            String          clipName {};
            AnimationClip  *clip {nullptr}; ///< 不增加引用。为空且 clipName 非空时，sampleClipPose 会再查找
            Real            elapsedMS {REAL_ZERO};  ///< 已播放毫秒。advanceClipState 按 dtMS * speed 累加
            Real            speed {REAL_ONE};       ///< 时间缩放系数
            Real            weight {REAL_ONE};      ///< 多片段加权混合时使用的权重
            bool            isLoop {false};         ///< 为 true 时播完后对时长取模并清空关键帧游标
            uint32_t        frameT[T3D_MAX_SKIN_BONES] {0}; ///< 各骨骼平移轨道的搜索起点
            uint32_t        frameO[T3D_MAX_SKIN_BONES] {0}; ///< 各骨骼旋转轨道的搜索起点
            uint32_t        frameS[T3D_MAX_SKIN_BONES] {0}; ///< 各骨骼缩放轨道的搜索起点

            /// 把 frameT、frameO、frameS 整表置 0
            void resetFrames();

            /**
             * \brief 用已播放时间除以片段时长得到归一化进度
             * \return clip 为空或时长为 0 时返回 0；否则把 elapsedMS / duration 限制在 [0, 1]
             */
            Real getNormalizedTime() const;

            /**
             * \brief 按归一化进度重写 elapsedMS
             * \param [in] normalizedTime : 先限制到 [0, 1]，再乘以片段时长
             * \note clip 为空时直接返回。新时间小于当前 elapsedMS 时会 resetFrames
             */
            void setNormalizedTime(Real normalizedTime);
        };
        
        /**
         * \brief 新建 AnimationPlayer 并绑定蒙皮几何体
         * \param [in] geometry : 传给构造函数。本函数不另行判空
         * \return 新建对象的 AnimationPlayerPtr。此时尚未加入 AnimationPlayerMgr
         */
        static AnimationPlayerPtr create(SkinnedGeometry *geometry);
        
        /**
         * \brief 播放一个片段；正在播放另一片段且 isBlending 为 true 时改为交叉淡入
         * \param [in] clipName : 交给 findClip 的片段名
         * \param [in] isBlending : 为 true，且当前正在播放、主片段指针非空、名称与 clipName 不同时，保留主轨道并淡入新片段；否则重开主轨道并清空目标轨道
         * \param [in] isLoop : 直接开播时写入主轨道。交叉淡入时只写入目标轨道，主轨道原有循环标记保持不变
         * \param [in] isGPUSkinning : 传给 applyGPUSkinningMode
         * \return findClip 失败返回 INVALID_ID。成功则生成新的播放 ID，置为正在播放且未暂停，并调用 addPlayer
         * \note 两条路径都会先清空 mLayeredClips。交叉淡入前，若未暂停，先用墙钟增量推进主轨道；mToClipStartedMS 置 0，混合已进行时间置 0。
         *       mBlendDurationMS 为 0 时改为 DEFAULT_BLEND_DURATION_MS。addPlayer 的返回值被忽略
         */
        ID playClip(const String &clipName, bool isBlending, bool isLoop = false, bool isGPUSkinning = false);

        /**
         * \brief 从 from 片段播到指定时刻后，再与 to 片段交叉混合
         * \param [in] fromClipName : 主轨道片段名。找不到则本函数不改状态
         * \param [in] toClipName : 目标轨道片段名。找不到则本函数不改状态
         * \param [in] toClipStartedMS : 主轨道 elapsedMS 达到该值后才推进目标轨道并累计混合时间
         * \param [in] isLoop : 只写入目标轨道。主轨道 isLoop 固定写成 false
         * \param [in] isGPUSkinning : 传给 applyGPUSkinningMode
         * \return 两段都能找到时返回新的播放 ID；任一段找不到返回 INVALID_ID
         * \note toClipStartedMS 为 0 时，混合时长设为 DEFAULT_BLEND_DURATION_MS。
         *       否则取 min(主片段剩余时间, 目标片段时长)；主片段剩余不足或目标时长为 0 时，对应一项改用 DEFAULT_BLEND_DURATION_MS，计算结果为 0 时仍回退到该默认值。
         *       会清空 mLayeredClips 并调用 addPlayer，忽略其返回值
         */
        ID playClip(const String &fromClipName, const String &toClipName, uint32_t toClipStartedMS, bool isLoop = false, bool isGPUSkinning = false);
        
        /**
         * \brief 以相等权重同时播放多段循环片段
         * \param [in] clipNames : 片段名列表。空列表，或任一名称经 findClip 失败时不改当前状态
         * \param [in] isGPUSkinning : 传给 applyGPUSkinningMode
         * \return 全部找到时返回新的播放 ID；否则返回 INVALID_ID
         * \note 每段 weight 为 1/N，isLoop 为 true，speed 为 1，结果放进 mLayeredClips。
         *       mPrimaryClip 只写入第一个名称，片段指针保持为空；mTargetClip 被清空。addPlayer 的返回值被忽略
         */
        ID playClips(const StringArray &clipNames, bool isGPUSkinning = false);

        /**
         * \brief 停止播放，并请求管理器稍后从映射中移除本播放器
         * \param [in] playbackID : 期望的播放 ID。INVALID_ID 不校验 ID
         * \return 正在播放，且 playbackID 不是 INVALID_ID 也不等于 mCurrentPlaybackID 时返回 T3D_ERR_INVALID_PARAM；否则清空播放状态并返回 T3D_OK
         * \note 移除走 AnimationPlayerMgr::removePlayer，映射项要到管理器 update 才删除。未在播放时，即使 ID 不匹配也会清空状态并返回 T3D_OK
         */
        TResult stopPlayback(ID playbackID);

        /**
         * \brief 暂停播放。若尚未暂停，先把墙钟增量计入当前轨道
         * \param [in] playbackID : 期望的播放 ID。INVALID_ID 不校验 ID
         * \return 未在播放，或 playbackID 不是 INVALID_ID 且不等于当前 ID 时返回 T3D_ERR_INVALID_PARAM；否则返回 T3D_OK
         * \note 已经暂停时不再推进时间。mLayeredClips 非空时推进其中每一层；否则推进主轨道，若目标片段非空且推进后的主轨道已达到 mToClipStartedMS，再用同一增量推进目标并累加 mBlendElapsedMS
         */
        TResult pausePlayback(ID playbackID);

        /**
         * \brief 结束暂停，让之后的时间增量从当前墙钟重新计
         * \param [in] playbackID : 期望的播放 ID。INVALID_ID 不校验 ID
         * \return 未在播放，或 playbackID 不是 INVALID_ID 且不等于当前 ID 时返回 T3D_ERR_INVALID_PARAM；否则返回 T3D_OK
         * \note 仅在当前已暂停时把 mLastUpdateTimestamp 设为现在并清除暂停标记。暂停期间的墙钟间隔不会加进 elapsedMS。未暂停时不改状态
         */
        TResult resumePlayback(ID playbackID);

        /**
         * \brief 在正在播放且未暂停时调用 updateBones
         * \note 不执行蒙皮。未播放或已暂停时直接返回
         */
        void updateAnimation();

        /**
         * \brief 按 mIsGPUSkinning 调用 GPUSkinning 或 CPUSkinning
         * \note 不检查是否正在播放
         */
        void skinning();

        /// 返回 mIsPlaying
        bool isPlaying() const { return mIsPlaying; }

        /// 返回 mIsPaused
        bool isPaused() const { return mIsPaused; }

        /// mTargetClip.clip 非空时返回 true，包括尚未到达 mToClipStartedMS 的阶段
        bool isCrossFading() const { return mTargetClip.clip != nullptr; }

        /// 返回 mCurrentPlaybackID。stopPlayback 成功后为 INVALID_ID
        ID getCurrentPlaybackID() const { return mCurrentPlaybackID; }

        /// 返回 mPrimaryClip.clipName。交叉混合完成前这是起始片段名
        const String &getCurrentClipName() const { return mPrimaryClip.clipName; }

        /**
         * \brief 写入 mBlendDurationMS
         * \param [in] durationMS : 大于 0 时原样保存，为 0 时保存 1
         * \note 不重置 mBlendElapsedMS
         */
        void setBlendDuration(uint32_t durationMS) { mBlendDurationMS = (durationMS > 0) ? durationMS : 1; }

        /// 返回 mBlendDurationMS（毫秒）
        uint32_t getBlendDuration() const { return mBlendDurationMS; }

        /**
         * \brief 返回当前交叉混合系数
         * \return 目标片段指针为空，或 mBlendDurationMS 为 0 时返回 0；否则把 mBlendElapsedMS / mBlendDurationMS 限制在 [0, 1]
         */
        Real getBlendAlpha() const
        {
            if (mTargetClip.clip == nullptr || mBlendDurationMS == 0)
            {
                return REAL_ZERO;
            }
            return std::clamp(mBlendElapsedMS / static_cast<Real>(mBlendDurationMS), REAL_ZERO, REAL_ONE);
        }

        /// 返回 mPrimaryClip 的常量引用
        const ClipState &getPrimaryClipState() const { return mPrimaryClip; }

        /// 返回 mTargetClip 的常量引用
        const ClipState &getTargetClipState() const { return mTargetClip; }

        /**
         * \brief 按通道对两个姿势插值
         * \param [in] poseA : 系数为 0 时采用的姿势
         * \param [in] poseB : 系数为 1 时采用的姿势
         * \param [in] alpha : 插值系数，先限制到 [0, 1]
         * \param [out] outPose : boneCount 取两者 boneCount 的较大值，且不超过 T3D_MAX_SKIN_BONES
         * \note 平移和缩放用 lerp，旋转用 slerp 且 shortestPath 为 true。某通道只有一侧 valid 时拷贝该侧，validMask 为两侧按位或
         */
        static void blendPoses(const SkeletonPose &poseA, const SkeletonPose &poseB,
            Real alpha, SkeletonPose &outPose);

        /**
         * \brief 按权重混合多套姿势
         * \param [in] poses : 姿势数组
         * \param [in] weights : 与 poses 对应的权重。小于等于 0 的项不参与
         * \param [in] count : 参与混合的数量
         * \param [out] outPose : 各通道按有效权重归一化后的结果
         * \note poses 或 weights 为 nullptr，或 count 为 0 时，把 outPose.boneCount 置 0 并返回，不改已有骨骼数据。
         *       旋转只有 1 个有效项时直接拷贝，2 个时 slerp，多于 2 个时相对第一个有效四元数对齐半球后加权并归一化
         */
        static void blendPosesWeighted(const SkeletonPose *poses, const Real *weights,
            size_t count, SkeletonPose &outPose);

        /**
         * \brief 以 layerWeight 为系数调用 blendPoses
         * \param [in] basePose : 作为 blendPoses 的 poseA
         * \param [in] layerPose : 作为 blendPoses 的 poseB
         * \param [in] layerWeight : 插值系数，由 blendPoses 限制到 [0, 1]
         * \param [out] outPose : 混合结果
         */
        static void blendPosesLayered(const SkeletonPose &basePose, const SkeletonPose &layerPose,
            Real layerWeight, SkeletonPose &outPose);
        
    protected:        
        /**
         * \brief 保存蒙皮几何体指针
         * \param [in] geometry : 存入 mSkinnedGeometry。调试构建下断言非空
         */
        AnimationPlayer(SkinnedGeometry *geometry);

        /// 先把 msGeneratedID 加一再返回。计数初值是 INVALID_ID
        ID generateID() const { return ++msGeneratedID; }

        /**
         * \brief 从绑定网格的 SkeletalAnimation 里按名称取片段
         * \param [in] clipName : 片段名。空字符串直接失败
         * \return 命中时返回片段表里的裸指针，不增加引用。名称是 "default" 且未命中、片段表非空时改用 begin() 的片段。
         *         几何体、网格、骨骼动画为空，名称空，未命中，或表项指针为空时返回 nullptr
         */
        AnimationClip *findClip(const String &clipName) const;

        /**
         * \brief 在模式变化时更新 mIsGPUSkinning，并切换材质关键字 T3D_GPU_SKIN
         * \param [in] isGPUSkinning : 为 true 时把关键字放进启用列表并尝试从禁用列表去掉，否则相反
         * \note 与当前标志相同时直接返回。几何体或材质为空时只改标志
         */
        void applyGPUSkinningMode(bool isGPUSkinning);

        /**
         * \brief 按 dtMS * speed 推进一条 ClipState
         * \param [in,out] state : 更新 elapsedMS。循环回绕时还会 resetFrames。片段指针为空时不修改
         * \param [in] dtMS : 墙钟增量（毫秒），再乘 state.speed
         * \return 片段指针为空，或非循环且已达到时长时返回 true；否则返回 false
         * \note 循环时对 max(1, duration) 取模。非循环到达末尾时把 elapsedMS 夹到时长
         */
        bool advanceClipState(ClipState &state, Real dtMS);

        /**
         * \brief 按 ClipState 的已播放时间采样整套骨骼局部姿势
         * \param [in,out] state : 读取片段、时间和游标，并写回各骨骼的 frameT/frameO/frameS。clip 为空且 clipName 非空时会 findClip
         * \param [in] bones : 按骨骼下标排列的 GameObject。空指针或没有同名轨道的项保持默认姿势，validMask 为 0
         * \param [out] outPose : boneCount 为 min(bones.size(), T3D_MAX_SKIN_BONES)。片段仍为空时，该范围内每根骨骼都被写成默认 BonePose
         * \note 采样时间先把不小于 0 的 elapsedMS 截成 uint32_t，再夹到片段时长。某通道插值返回 uint32_t(-1) 时不置对应 valid 位
         */
        void sampleClipPose(ClipState &state, const BoneGameObjects &bones, SkeletonPose &outPose);

        /**
         * \brief 按骨骼数组顺序把有效通道写到局部 Transform3D
         * \param [in] pose : 采样或混合得到的姿势
         * \param [in] bones : 与姿势下标对应的 GameObject
         * \note 处理数量是 pose.boneCount 与 bones.size() 的较小值。跳过 validMask 为 0、GameObject 为空或没有 Transform3D 的项。
         *       只对掩码中的通道调用 setPosition、setOrientation 或 setScaling
         */
        void applySkeletonPose(const SkeletonPose &pose, const BoneGameObjects &bones);

        /**
         * \brief 按时间在平移关键帧上取值或线性插值
         * \param [in] startFrame : 搜索起点。未越过数组末尾时，若 time 早于这一帧则改从 0 搜索；已越过末尾时改为和最后一帧比较
         * \param [in] time : 采样时间（毫秒）
         * \param [in] track : 平移关键帧数组
         * \param [out] translation : 结果。轨道为空时不写入
         * \return 落在两帧之间时返回左端索引；走到末帧时返回末帧索引；搜索没进入轨道且轨道非空时返回最后一帧索引；轨道为空返回 uint32_t(-1)
         * \note 两帧之间用 Vector3::lerp。时间早于全部关键帧时，搜索会落到末帧并返回末帧的值
         */
        uint32_t interpolateTranslation(uint32_t startFrame, uint32_t time, const TranslationTrack &track, Vector3 &translation);

        /**
         * \brief 按时间在旋转关键帧上取值或球面插值
         * \param [in] startFrame : 搜索起点。未越过数组末尾时，若 time 早于这一帧则改从 0 搜索；已越过末尾时改为和最后一帧比较
         * \param [in] time : 采样时间（毫秒）
         * \param [in] track : 旋转关键帧数组
         * \param [out] orientation : 结果。轨道为空时不写入
         * \return 落在两帧之间时返回左端索引；走到末帧时返回末帧索引；搜索没进入轨道且轨道非空时返回最后一帧索引；轨道为空返回 uint32_t(-1)
         * \note 两帧之间调用 Quaternion::slerp，shortestPath 使用默认值 true。时间早于全部关键帧时返回末帧的值。
         *       搜索没进入轨道且轨道非空时，取最后一帧并输出一条警告日志
         */
        uint32_t interpolateOrientation(uint32_t startFrame, uint32_t time, const OrientationTrack &track, Quaternion &orientation);

        /**
         * \brief 按时间在缩放关键帧上取值或线性插值
         * \param [in] startFrame : 搜索起点。未越过数组末尾时，若 time 早于这一帧则改从 0 搜索；已越过末尾时改为和最后一帧比较
         * \param [in] time : 采样时间（毫秒）
         * \param [in] track : 缩放关键帧数组
         * \param [out] scaling : 结果。轨道为空时不写入
         * \return 落在两帧之间时返回左端索引；走到末帧时返回末帧索引；搜索没进入轨道且轨道非空时返回最后一帧索引；轨道为空返回 uint32_t(-1)
         * \note 两帧之间用 Vector3::lerp。时间早于全部关键帧时返回末帧的值
         */
        uint32_t interpolateScaling(uint32_t startFrame, uint32_t time, const ScalingTrack &track, Vector3 &scaling);

        /**
         * \brief 计算 time 在两个关键帧时间之间的比例
         * \param [in] kf0 : 左端关键帧，读取其时间
         * \param [in] kf1 : 右端关键帧，读取其时间
         * \param [in] time : 采样时间（毫秒）
         * \return (time - t0) / (t1 - t0)
         * \note 不检查空指针，也不处理两端时间相等
         */
        Real getInterplationTime(Keyframe *kf0, Keyframe *kf1, uint32_t time) const;

        /**
         * \brief 用墙钟增量采样骨骼姿势并写回局部 Transform3D
         * \note mSkinnedGeometry 为空则直接返回，且不更新时间戳。mLayeredClips 非空时推进每一层、加权混合后写回，不自动停止。
         *       否则在更新时间戳后采样主轨道。主片段指针为空且名称非空时会再查找，仍为空则返回。
         *       目标片段非空时，主轨道达到 mToClipStartedMS 后才混合；系数达到 1 后把目标轨道换成主轨道并清空目标。
         *       只有没有目标片段、主片段非循环且已到末尾时才 stopPlayback
         */
        void updateBones();

        /**
         * \brief 用当前骨骼矩阵在 CPU 上变换位置和法线，并写回顶点缓冲
         * \note 每个顶点混合 T3D_MAX_BLEND_BONES 个影响。索引 0xFF 使用单位矩阵，否则用骨骼世界仿射矩阵乘偏移矩阵；没有 Bone 组件时偏移矩阵用单位矩阵。
         *       位置的齐次 w 为 1，法线的齐次 w 为 0。位置与法线同一顶点槽时只 writeData 一次，否则各写一次
         */
        void CPUSkinning();

        /**
         * \brief 收集骨骼矩阵并写入材质参数 tiny3d_BoneMatrices
         * \note 断言 mSkinnedGeometry 与材质非空。每项是骨骼世界仿射矩阵乘 Bone::getOffsetMatrix，没有 Bone 组件时偏移用单位矩阵。
         *       矩阵缓冲长度为 T3D_MAX_SKIN_BONES 且初值是单位矩阵，循环上界是骨骼数组长度
         */
        void GPUSkinning();

    private:
        /// generateID 递增的静态计数，初值是 INVALID_ID
        static ID msGeneratedID;
        
    protected:
        /// 构造时保存的蒙皮几何体，播放器不拥有
        SkinnedGeometry *mSkinnedGeometry {nullptr};

        /// 最近一次成功 playClip / playClips 生成的 ID。停止后为 INVALID_ID
        ID mCurrentPlaybackID {INVALID_ID};

        /// 单片段或交叉混合的起始轨道。playClips 只写入第一个片段名
        ClipState mPrimaryClip {};
        /// 交叉混合的目标轨道。clip 为空表示当前没有目标片段
        ClipState mTargetClip {};
        /// playClips 写入的并行轨道。非空时 updateBones 只走加权混合
        TArray<ClipState> mLayeredClips {};

        /// 主轨道 elapsedMS 达到该毫秒值后才推进 mTargetClip。0 表示从一开始就满足
        uint32_t mToClipStartedMS {0};
        /// 交叉混合时长（毫秒），用作混合系数的分母
        uint32_t mBlendDurationMS {DEFAULT_BLEND_DURATION_MS};
        /// 已计入混合的毫秒数。只在目标轨道开始推进后累加
        Real mBlendElapsedMS {REAL_ZERO};

        /// 为 true 时 updateAnimation 不再调用 updateBones
        bool mIsPaused {false};
        /// 上次把墙钟同步进播放状态的毫秒时间戳
        int64_t mLastUpdateTimestamp {0};
        /// 最近一次 playClip / playClips 开始时的墙钟毫秒
        int64_t mStartTimestamp {0};

        /// 为 true 表示 play 之后尚未 stop
        bool mIsPlaying {false};
        /// 为 true 时 skinning 走 GPUSkinning
        bool mIsGPUSkinning {false};
    };
}


#endif    /*__T3D_ANIMATION_PLAYER_H__*/
