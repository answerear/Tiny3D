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

#ifndef __T3D_LOCAL_LIGHT_H__
#define __T3D_LOCAL_LIGHT_H__


#include "Light/T3DLight.h"


namespace Tiny3D
{
    /**
     * \brief 带颜色、漫反射强度和镜面反射强度的 Light 中间基类
     * \remarks 未实现 getLightType，仍是抽象类。派生类为 DirectionalLight、PointLight 与 SpotLight。
     *          前向管线把 getColor() 的 RGB 与 getDiffuseIntensity()（写入 alpha）作为光源颜色，把 getSpecularIntensity() 写入平行光方向或点光、聚光位置的 w。
     *          cloneProperties 不写 mColor
     */
    TCLASS()
    class T3D_ENGINE_API LocalLight : public Light
    {
        TRTTI_ENABLE(Light)
        TRTTI_FRIEND
        
    public:        
        /// 默认析构
        ~LocalLight() override = default;

        /// 返回 mColor
        TPROPERTY(RTTRFuncName="Color", RTTRFuncType="getter")
        const ColorRGB& getColor() const { return mColor; }

        /// 把 mColor 设为 color
        TPROPERTY(RTTRFuncName="Color", RTTRFuncType="setter")
        void setColor(const ColorRGB &color) { mColor = color; }
        
        /// 返回 mDiffuseIntensity
        TPROPERTY(RTTRFuncName="DiffuseIntensity", RTTRFuncType="getter")
        float getDiffuseIntensity() const { return mDiffuseIntensity; }

        /// 把 mDiffuseIntensity 设为 intensity
        TPROPERTY(RTTRFuncName="DiffuseIntensity", RTTRFuncType="setter")
        void setDiffuseIntensity(float intensity) { mDiffuseIntensity = intensity; }

        /// 返回 mSpecularIntensity
        TPROPERTY(RTTRFuncName="SpecularIntensity", RTTRFuncType="getter")
        float getSpecularIntensity() const { return mSpecularIntensity; }

        /// 把 mSpecularIntensity 设为 intensity
        TPROPERTY(RTTRFuncName="SpecularIntensity", RTTRFuncType="setter")
        void setSpecularIntensity(float intensity) { mSpecularIntensity = intensity; }
        
    protected:
        /// 默认构造，转调 Light 的默认构造
        LocalLight() = default;

        /**
         * \brief 以指定 UUID 构造
         * \param [in] uuid : 传给 Light 的构造函数
         */
        LocalLight(const UUID &uuid);

        /**
         * \brief 拷贝漫反射强度与镜面反射强度，不写 mColor
         * \param [in] src : 源组件。先交给 Light::cloneProperties；成功后按 LocalLight 静态转换并读取两种强度。为 nullptr 时会在转型后解引用
         * \return Light::cloneProperties 失败时返回其结果，否则返回 T3D_OK
         */
        TResult cloneProperties(const Component * const src) override;

    protected:
        /// 光照颜色，默认 ColorRGB::WHITE
        ColorRGB mColor { ColorRGB::WHITE };
        /// 漫反射强度，默认 1.0
        float mDiffuseIntensity { 1.0f };
        /// 镜面反射强度，默认 1.0
        float mSpecularIntensity { 1.0f };
    };
}


#endif  /*__T3D_LOCAL_LIGHT_H__*/

