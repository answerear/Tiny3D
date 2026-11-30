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

#ifndef __T3D_ANIMATION_CLIP_H__
#define __T3D_ANIMATION_CLIP_H__


#include "Animation/T3DAnimationTrack.h"


namespace Tiny3D
{
    /**
     * \brief 一段动画数据：名称、时长，以及按名称索引的 AnimationTrack 表
     */
    TCLASS()
    class T3D_ENGINE_API AnimationClip : public Object
    {
        TRTTI_ENABLE(Object)
        TRTTI_FRIEND

    public:
        /**
         * \brief 构造 AnimationClip，轨道表以移动方式写入
         * \param [in] name : 拷贝到 mName
         * \param [in] duration : 原样写入 mDuration（毫秒），不检查是否为 0
         * \param [in] tracks : 经 std::move 写入 mTracks
         * \return 新建对象的 AnimationClipPtr
         */
        static AnimationClipPtr create(const String &name, uint32_t duration, AnimationTracks &&tracks);

        /// 返回 mName 的常量引用
        TPROPERTY(RTTRFuncName="Name", RTTRFuncType="getter")
        const String &getName() const { return mName; }

        /// 返回 mDuration（毫秒）
        TPROPERTY(RTTRFuncName="Duration", RTTRFuncType="getter")
        uint32_t getDuration() const { return mDuration; }

        /// 返回 mTracks 的常量引用
        TPROPERTY(RTTRFuncName="Tracks", RTTRFuncType="getter")
        const AnimationTracks &getTracks() const { return mTracks; }

    private:
        /// 把 mName 设为 name。私有 setter，反射注册可通过 TRTTI_FRIEND 访问
        TPROPERTY(RTTRFuncName="Name", RTTRFuncType="setter")
        void setName(const String &name) { mName = name; }

        /// 把 mDuration 设为 duration，不检查是否为 0。私有 setter，反射注册可通过 TRTTI_FRIEND 访问
        TPROPERTY(RTTRFuncName="Duration", RTTRFuncType="setter")
        void setDuration(uint32_t duration) { mDuration = duration; }

        /// 用 tracks 拷贝赋值 mTracks。私有 setter，反射注册可通过 TRTTI_FRIEND 访问
        TPROPERTY(RTTRFuncName="Tracks", RTTRFuncType="setter")
        void setTracks(const AnimationTracks &tracks) { mTracks = tracks; }

    protected:
        /// 默认构造，名称为空，时长为 0，轨道表为空
        AnimationClip() = default;

        /**
         * \brief 用名称、时长和轨道表初始化
         * \param [in] name : 拷贝到 mName
         * \param [in] duration : 写入 mDuration（毫秒）
         * \param [in] tracks : 经 std::move 写入 mTracks
         */
        AnimationClip(const String &name, uint32_t duration, AnimationTracks &&tracks);
        
        /// 片段名称
        String mName {};

        /// 片段时长（毫秒）。播放器把它当作 elapsedMS 的上界
        uint32_t mDuration {0};

        /// 名称到 AnimationTrackPtr 的映射。播放器按骨骼 GameObject 名查找
        AnimationTracks mTracks {};
    };
}


#endif    /*__T3D_ANIMATION_CLIP_H__*/
