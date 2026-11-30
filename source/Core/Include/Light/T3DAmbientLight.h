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

#ifndef __T3D_AMBIENT_LIGHT_H__
#define __T3D_AMBIENT_LIGHT_H__


#include "Light/T3DIndirectLight.h"

namespace Tiny3D
{
    /**
     * \brief 环境光组件，保存颜色与强度
     * \remarks 前向管线把 getColor() 的 RGB 与 getIntensity()（写入 alpha）赋给 tiny3d_AmbientLight，且只写入第 0 个光照批次。遍历多盏环境光时后出现的覆盖先前写入的值
     */
    TCLASS()
    class T3D_ENGINE_API AmbientLight : public IndirectLight
    {
        TRTTI_ENABLE(IndirectLight)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 创建 UUID 为新生成值的 AmbientLight
         * \return 新建实例的智能指针
         */
        static AmbientLightPtr create();
        
        /// 默认析构
        ~AmbientLight() override = default;

        /**
         * \brief 用 create() 生成带新 UUID 的实例，再调用 cloneProperties(this)
         * \return cloneProperties 成功时返回新组件；失败或 create() 返回空时返回 nullptr
         * \remarks 拷贝范围由 cloneProperties 决定，其中不包括 mColor
         */
        ComponentPtr clone() const override;

        /**
         * \brief 返回本组件的光源类型
         * \return LightType::kAmbient
         */
        LightType getLightType() const override { return LightType::kAmbient; }

        /// 返回 mColor
        TPROPERTY(RTTRFuncName="Color", RTTRFuncType="getter")
        const ColorRGB& getColor() const { return mColor; }

        /// 把 mColor 设为 color
        TPROPERTY(RTTRFuncName="Color", RTTRFuncType="setter")
        void setColor(const ColorRGB &color) { mColor = color; }
        
        /// 返回 mIntensity
        TPROPERTY(RTTRFuncName="Intensity", RTTRFuncType="getter")
        float getIntensity() const { return mIntensity; }

        /// 把 mIntensity 设为 intensity
        TPROPERTY(RTTRFuncName="Intensity", RTTRFuncType="setter")
        void setIntensity(float intensity) { mIntensity = intensity; }
        
    protected:
        /// 默认构造，转调 IndirectLight 的默认构造
        AmbientLight() = default;

        /**
         * \brief 以指定 UUID 构造
         * \param [in] uuid : 传给 IndirectLight 的构造函数
         */
        AmbientLight(const UUID &uuid);

        /**
         * \brief 拷贝强度，不写 mColor
         * \param [in] src : 源组件。先交给 Light::cloneProperties；成功后按 AmbientLight 静态转换并读取强度。为 nullptr 时会在转型后解引用
         * \return Light::cloneProperties 失败时返回其结果，否则返回 T3D_OK
         */
        TResult cloneProperties(const Component * const src) override;
        
    protected:
        /// 环境光颜色，默认 ColorRGB::WHITE
        ColorRGB mColor { ColorRGB::WHITE };
        /// 环境光强度，默认 0.5
        float mIntensity {0.5f};
    };
}


#endif  /*__T3D_AMBIENT_LIGHT_H__*/
