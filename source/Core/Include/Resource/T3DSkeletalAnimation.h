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

#ifndef __T3D_SKELETAL_ANIMATION_H__
#define __T3D_SKELETAL_ANIMATION_H__


#include "Resource/T3DResource.h"


namespace Tiny3D
{
    /**
     * \brief 骨骼动画资源，保存 AnimationClips，并在加载时走空的渲染资源生成钩子
     */
    TCLASS()
    class T3D_ENGINE_API SkeletalAnimation : public Resource
    {
        TRTTI_ENABLE(Resource)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 按名称创建骨骼动画，片段表保持默认空
         * \param [in] name : 资源名称，传给 Resource 构造
         * \return 新建的 SkeletalAnimation 智能指针
         */
        static SkeletalAnimationPtr create(const String &name);

        /**
         * \brief 按名称创建骨骼动画，并拷贝 clips 到片段表
         * \param [in] name : 资源名称，传给 Resource 构造
         * \param [in] clips : 拷贝进 mAnimationClips 的片段集合
         * \return 新建的 SkeletalAnimation 智能指针
         */
        static SkeletalAnimationPtr create(const String &name, const AnimationClips &clips);

        /// 析构函数体为空
        ~SkeletalAnimation() override;

        /**
         * \brief 返回本资源的类型标识
         * \return Type::kSkeletalAnimation
         */
        Type getType() const override;

        /// 返回 mAnimationClips 的常量引用
        TPROPERTY(RTTRFuncName="AnimationClips", RTTRFuncType="getter")
        const AnimationClips &getAnimationClips() const { return mAnimationClips; }
        
    protected:
        /**
         * \brief 默认构造：名称为空，状态为 kUnloaded，UUID 由基类生成，片段表为空
         */
        SkeletalAnimation() = default;
        
        /**
         * \brief 以名称构造；状态为 kUnloaded，UUID 由基类生成，片段表为空
         * \param [in] name : 资源名称
         */
        SkeletalAnimation(const String &name);

        /**
         * \brief 以名称构造，并把 clips 拷贝到 mAnimationClips
         * \param [in] name : 资源名称
         * \param [in] clips : 拷贝进片段表的集合
         */
        SkeletalAnimation(const String &name, const AnimationClips &clips);
        
        /**
         * \brief 按当前名称新建一份 SkeletalAnimation，再调用 cloneProperties
         * \return 新智能指针；因 cloneProperties 不复制字段，片段表为空，UUID 为新建时生成的值
         */
        ResourcePtr clone() const override;

        /**
         * \brief 把 src 转成 SkeletalAnimation 指针后不再读取或复制
         * \param [in] src : 源资源；不调用 Resource::cloneProperties，也不复制 mAnimationClips
         */
        void cloneProperties(const Resource * const src) override;

        /**
         * \brief 调用 Resource::onCreate，把状态设为 kLoaded
         * \return 基类结果；当前实现返回 T3D_OK
         */
        TResult onCreate() override;
        
        /**
         * \brief 先调用 Resource::onLoad，成功后再调用 generateRenderResource
         * \param [in] archive : 传给基类 onLoad 与 generateRenderResource
         * \return 基类 onLoad 失败时返回其错误码；否则返回 generateRenderResource 的结果。当前该钩子恒为 T3D_OK
         */
        TResult onLoad(Archive *archive) override;
        
        /**
         * \brief 加载后的渲染资源生成钩子；函数体为空
         * \param [in] archive : 未使用
         * \return T3D_OK
         */
        TResult generateRenderResource(Archive *archive);

    private:
        /// 用 clips 整体替换 mAnimationClips
        TPROPERTY(RTTRFuncName="AnimationClips", RTTRFuncType="setter")
        void setAnimationClips(const AnimationClips &clips) { mAnimationClips = clips; }
        
    protected:
        /// 动画片段集合，经 AnimationClips 属性读写
        AnimationClips mAnimationClips {};
    };
}


#endif    /*__T3D_SKELETAL_ANIMATION_H__*/
