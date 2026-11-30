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

#ifndef __T3D_SPOT_LIGHT_H__
#define __T3D_SPOT_LIGHT_H__


#include "Light/T3DLocalLight.h"


namespace Tiny3D
{
    /**
     * \brief 聚光灯组件，在 LocalLight 之上保存衰减系数与两个锥角
     * \remarks 前向管线用宿主 Transform3D 的世界平移作为位置，用 getLocalTransform() 仿射矩阵的列下标 2（局部 +Z）作为方向。
     *          getInnerCutoffAngle() 与 getCutoffAngle() 各乘 0.5 后取余弦，分别写入 tiny3d_SpotLightDir 与 tiny3d_SpotLightAttenuation 的 w；衰减 xyz 写入后者的 xyz
     */
    TCLASS()
    class T3D_ENGINE_API SpotLight : public LocalLight
    {
        TRTTI_ENABLE(Light)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 创建 UUID 为新生成值的 SpotLight
         * \return 新建实例的智能指针
         */
        static SpotLightPtr create();
        
        /// 默认析构
        ~SpotLight() override = default;

        /**
         * \brief 用 create() 生成带新 UUID 的实例，再调用 cloneProperties(this)
         * \return cloneProperties 成功时返回新组件；失败或 create() 返回空时返回 nullptr
         * \remarks 拷贝范围由 cloneProperties 决定，其中不包括 mColor
         */
        ComponentPtr clone() const override;

        /**
         * \brief 返回本组件的光源类型
         * \return LightType::kSpot
         */
        LightType getLightType() const override { return LightType::kSpot; }

        /// 返回衰减常数项 mAttenuation.x()
        float getAttenuationConstant() const { return mAttenuation.x(); }

        /// 把 mAttenuation.x() 设为 value
        void setAttenuationConstant(float value) { mAttenuation.x() = value; }

        /// 返回衰减一次项 mAttenuation.y()
        float getAttenuationLinear() const { return mAttenuation.y(); }

        /// 把 mAttenuation.y() 设为 value
        void setAttenuationLinear(float value) { mAttenuation.y() = value; }

        /// 返回衰减二次项 mAttenuation.z()
        float getAttenuationQuadratic() const { return mAttenuation.z(); }

        /// 把 mAttenuation.z() 设为 value
        void setAttenuationQuadratic(float value) { mAttenuation.z() = value; }

        /// 返回 mCutoffAngle
        TPROPERTY(RTTRFuncName="CutoffAngle", RTTRFuncType="getter");
        const Degree &getCutoffAngle() const { return mCutoffAngle; }

        /// 把 mCutoffAngle 设为 value
        TPROPERTY(RTTRFuncName="CutoffAngle", RTTRFuncType="setter");
        void setCutoffAngle(const Degree &value) { mCutoffAngle = value; }

        /// 返回 mInnerCutoffAngle
        TPROPERTY(RTTRFuncName="InnerCutoffAngle", RTTRFuncType="getter");
        const Degree &getInnerCutoffAngle() const { return mInnerCutoffAngle; }

        /// 把 mInnerCutoffAngle 设为 value
        TPROPERTY(RTTRFuncName="InnerCutoffAngle", RTTRFuncType="setter");
        void setInnerCutoffAngle(const Degree &value) { mInnerCutoffAngle = value; }
        
    protected:
        /// 默认构造，转调 LocalLight 的默认构造
        SpotLight() = default;

        /**
         * \brief 以指定 UUID 构造
         * \param [in] uuid : 传给 LocalLight 的构造函数
         */
        SpotLight(const UUID &uuid);

        /**
         * \brief 拷贝衰减向量以及内外锥角
         * \param [in] src : 源组件。先交给 LocalLight::cloneProperties；成功后按 SpotLight 静态转换并读取 mAttenuation、mCutoffAngle、mInnerCutoffAngle。为 nullptr 时会在转型后解引用
         * \return LocalLight::cloneProperties 失败时返回其结果，否则返回 T3D_OK
         * \remarks 颜色与两种强度沿用 LocalLight::cloneProperties，其中不写 mColor
         */
        TResult cloneProperties(const Component * const src) override;

        /// 返回 mAttenuation
        TPROPERTY(RTTRFuncName="Attenuation", RTTRFuncType="getter");
        const Vector3 &getAttenuation() const { return mAttenuation; }

        /// 把 mAttenuation 设为 value
        TPROPERTY(RTTRFuncName="Attenuation", RTTRFuncType="setter");
        void setAttenuation(const Vector3 &value) { mAttenuation = value; }

    protected:
        /// 衰减系数，x/y/z 为常数项、一次项、二次项，默认 Vector3::ZERO
        Vector3 mAttenuation { Vector3::ZERO };

        /// 内锥角，默认 0 度。前向管线取余弦前会先乘 0.5
        Degree mInnerCutoffAngle { 0.0f };
        /// 外锥角，默认 0 度。前向管线取余弦前会先乘 0.5
        Degree mCutoffAngle { 0.0f };
    };
}


#endif  /*__T3D_SPOT_LIGHT_H__*/
