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

#ifndef __T3D_ANIMATION_TRACK_H__
#define __T3D_ANIMATION_TRACK_H__


#include "Animation/T3DKeyframe.h"


namespace Tiny3D
{
    /**
     * \brief 一条轨道上的平移、旋转、缩放三组关键帧数组
     */
    TCLASS()
    class T3D_ENGINE_API AnimationTrack : public Object
    {
        TRTTI_ENABLE(Object)
        TRTTI_FRIEND

    public:
        /**
         * \brief 拷贝三组关键帧数组并构造 AnimationTrack
         * \param [in] trackT : 拷贝到 mTranslationTrack
         * \param [in] trackO : 拷贝到 mOrientationTrack
         * \param [in] trackS : 拷贝到 mScalingTrack
         * \return 新建对象的 AnimationTrackPtr
         */
        static AnimationTrackPtr create(const TranslationTrack &trackT,
            const OrientationTrack &trackO, const ScalingTrack &trackS);

        /// 返回 mTranslationTrack 的常量引用
        TPROPERTY(RTTRFuncName="TranslationTrack", RTTRFuncType="getter")
        const TranslationTrack &getTranslationTrack() const { return mTranslationTrack; }

        /// 返回 mOrientationTrack 的常量引用
        TPROPERTY(RTTRFuncName="OrientationTrack", RTTRFuncType="getter")
        const OrientationTrack &getOrientationTrack() const { return mOrientationTrack; }

        /// 返回 mScalingTrack 的常量引用
        TPROPERTY(RTTRFuncName="ScalingTrack", RTTRFuncType="getter")
        const ScalingTrack &getScalingTrack() const { return mScalingTrack; }

    private:
        /// 用 track 拷贝赋值 mTranslationTrack。私有 setter，反射注册可通过 TRTTI_FRIEND 访问
        TPROPERTY(RTTRFuncName="TranslationTrack", RTTRFuncType="setter")
        void setTranslationTrack(const TranslationTrack &track) { mTranslationTrack = track; }

        /// 用 track 拷贝赋值 mOrientationTrack。私有 setter，反射注册可通过 TRTTI_FRIEND 访问
        TPROPERTY(RTTRFuncName="OrientationTrack", RTTRFuncType="setter")
        void setOrientationTrack(const OrientationTrack &track) { mOrientationTrack = track; }

        /// 用 track 拷贝赋值 mScalingTrack。私有 setter，反射注册可通过 TRTTI_FRIEND 访问
        TPROPERTY(RTTRFuncName="ScalingTrack", RTTRFuncType="setter")
        void setScalingTrack(const ScalingTrack &track) { mScalingTrack = track; }
        
    protected:
        /// 默认构造，三组关键帧数组均为空
        AnimationTrack() = default;

        /**
         * \brief 用三组关键帧数组拷贝构造
         * \param [in] trackT : 拷贝到 mTranslationTrack
         * \param [in] trackO : 拷贝到 mOrientationTrack
         * \param [in] trackS : 拷贝到 mScalingTrack
         */
        AnimationTrack(const TranslationTrack &trackT,
            const OrientationTrack &trackO, const ScalingTrack &trackS);
        
        /// 平移关键帧数组
        TranslationTrack mTranslationTrack {};
        /// 旋转关键帧数组
        OrientationTrack mOrientationTrack {};
        /// 缩放关键帧数组
        ScalingTrack mScalingTrack {};
    };
}


#endif    /*__T3D_ANIMATION_TRACK_H__*/
