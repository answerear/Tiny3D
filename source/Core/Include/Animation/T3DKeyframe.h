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

#ifndef __T3D_KEYFRAME_H__
#define __T3D_KEYFRAME_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief 关键帧基类，只保存时间戳；通道类型由派生类 getType 返回
     */
    TCLASS()
    class T3D_ENGINE_API Keyframe : public Object
    {
        TRTTI_ENABLE(Object)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 关键帧通道种类
         */
        enum class Type : uint32_t
        {
            Translation = 0,    ///< 平移通道
            Orientation,        ///< 旋转通道
            Scaling             ///< 缩放通道
        };
        
        /**
         * \brief 返回本关键帧的通道类型
         * \return 派生类实现分别固定返回 Translation、Orientation 或 Scaling
         */
        virtual Type getType() const = 0;

        /// 返回 mTime（毫秒）
        TPROPERTY(RTTRFuncName="Time", RTTRFuncType="getter")
        uint32_t getTime() const { return mTime; }

    private:
        /// 把 mTime 设为 time（毫秒）。私有 setter，反射注册可通过 TRTTI_FRIEND 访问
        TPROPERTY(RTTRFuncName="Time", RTTRFuncType="setter")
        void setTime(uint32_t time) { mTime = time; }
        
    protected:
        /// 默认构造，mTime 保持成员初值 0
        Keyframe() = default;

        /**
         * \brief 用给定时间戳构造
         * \param [in] time : 写入 mTime 的时间（毫秒）
         */
        Keyframe(uint32_t time);
        
        /// 关键帧时间（毫秒），与播放器的 elapsed 直接比较
        uint32_t mTime {0};
    };
    
    /**
     * \brief 平移关键帧，在时间戳之外保存一个 Vector3
     */
    TCLASS()
    class T3D_ENGINE_API KfTranslation : public Keyframe
    {
        TRTTI_ENABLE(Keyframe)
        TRTTI_FRIEND

    public:
        /**
         * \brief 以时间和位移构造 KfTranslation 并返回智能指针
         * \param [in] time : 传给基类的关键帧时间（毫秒）
         * \param [in] pos : 拷贝到 mTranslation
         * \return 新建对象的 KfTranslationPtr
         */
        static KfTranslationPtr create(uint32_t time, const Vector3 &pos);
        
        /// 固定返回 Type::Translation
        Type getType() const override { return Type::Translation; }

        /// 返回 mTranslation 的常量引用
        TPROPERTY(RTTRFuncName="Translation", RTTRFuncType="getter")
        const Vector3 &getTranslation() const { return mTranslation; }
        
    private:
        /// 把 mTranslation 设为 pos。私有 setter，反射注册可通过 TRTTI_FRIEND 访问
        TPROPERTY(RTTRFuncName="Translation", RTTRFuncType="setter")
        void setTranslation(const Vector3 &pos) { mTranslation = pos; }
        
    protected:
        /// 默认构造，时间戳为 0，mTranslation 为 (0, 0, 0)
        KfTranslation() = default;

        /**
         * \brief 用时间和位移初始化
         * \param [in] time : 传给 Keyframe 的时间戳（毫秒）
         * \param [in] translation : 拷贝到 mTranslation
         */
        KfTranslation(uint32_t time, const Vector3 &translation);
        
        /// 平移值，默认 (0, 0, 0)
        Vector3 mTranslation {0, 0, 0};
    };

    /**
     * \brief 旋转关键帧，在时间戳之外保存一个 Quaternion
     */
    TCLASS()
    class T3D_ENGINE_API KfOrientation : public Keyframe
    {
        TRTTI_ENABLE(Keyframe)
        TRTTI_FRIEND

    public:
        /**
         * \brief 以时间和朝向构造 KfOrientation 并返回智能指针
         * \param [in] time : 传给基类的关键帧时间（毫秒）
         * \param [in] orientation : 拷贝到 mOrientation
         * \return 新建对象的 KfOrientationPtr
         */
        static KfOrientationPtr create(uint32_t time, const Quaternion &orientation);

        /// 固定返回 Type::Orientation
        Type getType() const override { return Type::Orientation; }

        /// 返回 mOrientation 的常量引用
        TPROPERTY(RTTRFuncName="Orientation", RTTRFuncType="getter")
        const Quaternion &getOrientation() const { return mOrientation; }

    private:
        /// 把 mOrientation 设为 orientation。私有 setter，反射注册可通过 TRTTI_FRIEND 访问
        TPROPERTY(RTTRFuncName="Orientation", RTTRFuncType="setter")
        void setOrientation(const Quaternion &orientation) { mOrientation = orientation; }

    protected:
        /// 默认构造，时间戳为 0，mOrientation 为成员初值 (w, x, y, z) = (1, 0, 0, 0)
        KfOrientation() = default;

        /**
         * \brief 用时间和朝向初始化
         * \param [in] time : 传给 Keyframe 的时间戳（毫秒）
         * \param [in] orientation : 拷贝到 mOrientation
         */
        KfOrientation(uint32_t time, const Quaternion &orientation);
        
        /// 旋转值，默认 (w, x, y, z) = (1, 0, 0, 0)
        Quaternion mOrientation {1.0f, 0.0f, 0.0f, 0.0f};
    };

    /**
     * \brief 缩放关键帧，在时间戳之外保存一个 Vector3
     */
    TCLASS()
    class T3D_ENGINE_API KfScaling : public Keyframe
    {
        TRTTI_ENABLE(Keyframe)
        TRTTI_FRIEND

    public:
        /**
         * \brief 以时间和缩放构造 KfScaling 并返回智能指针
         * \param [in] time : 传给基类的关键帧时间（毫秒）
         * \param [in] scaling : 拷贝到 mScaling
         * \return 新建对象的 KfScalingPtr
         */
        static KfScalingPtr create(uint32_t time, const Vector3 &scaling);

        /// 固定返回 Type::Scaling
        Type getType() const override { return Type::Scaling; }

        /// 返回 mScaling 的常量引用
        TPROPERTY(RTTRFuncName="Scaling", RTTRFuncType="getter")
        const Vector3 &getScaling() const { return mScaling; }

    private:
        /// 把 mScaling 设为 scaling。私有 setter，反射注册可通过 TRTTI_FRIEND 访问
        TPROPERTY(RTTRFuncName="Scaling", RTTRFuncType="setter")
        void setScaling(const Vector3 &scaling) { mScaling = scaling; }
        
    protected:
        /// 默认构造，时间戳为 0，mScaling 为 (1, 1, 1)
        KfScaling() = default;

        /**
         * \brief 用时间和缩放初始化
         * \param [in] time : 传给 Keyframe 的时间戳（毫秒）
         * \param [in] scaling : 拷贝到 mScaling
         */
        KfScaling(uint32_t time, const Vector3 &scaling);
        
        /// 缩放值，默认 (1, 1, 1)
        Vector3 mScaling {1.0f, 1.0f, 1.0f};
    };

}


#endif    /*__T3D_KEYFRAME_H__*/
