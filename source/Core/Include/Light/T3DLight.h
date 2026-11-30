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

#ifndef __T3D_LIGHT_H__
#define __T3D_LIGHT_H__


#include "Component/T3DComponent.h"
#include "Light/T3DLightType.h"


namespace Tiny3D
{
    /**
     * \brief 光源组件的抽象基类，不保存颜色、强度或衰减
     * \remarks 派生类实现 getLightType()。GameObject::setupLights 只把 isEnabled() 为 true 的 Light 交给渲染管线
     */
    TCLASS()
    class T3D_ENGINE_API Light : public Component
    {
        TRTTI_ENABLE(Component)
        TRTTI_FRIEND
        
    public:        
        /// 默认析构
        ~Light() override = default;

        /**
         * \brief enabled 开关对本组件有效
         * \return 恒返回 true
         * \remarks GameObject::setupLights 会跳过 isEnabled() 为 false 的 Light
         */
        bool supportsEnabled() const override { return true; }

        /**
         * \brief 返回本光源的类型
         * \return 由派生类决定的 LightType
         */
        virtual LightType getLightType() const = 0;
        
    protected:
        /// 默认构造，转调 Component 的默认构造
        Light() = default;

        /**
         * \brief 以指定 UUID 构造
         * \param [in] uuid : 传给 Component 的构造函数
         */
        Light(const UUID &uuid);

        /**
         * \brief 转调 Component::cloneProperties，本类没有要拷贝的字段
         * \param [in] src : 源组件，只传给基类。基类在 src 为 nullptr 时不拷贝 enabled
         * \return 基类失败时返回其结果，否则返回 T3D_OK
         */
        TResult cloneProperties(const Component * const src) override;
    };
}


#endif  /*__T3D_LIGHT_H__*/

