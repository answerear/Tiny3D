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

#ifndef __T3D_DIRECTIONAL_LIGHT_H__
#define __T3D_DIRECTIONAL_LIGHT_H__


#include "T3DTypedef.h"
#include "Light/T3DLocalLight.h"

namespace Tiny3D
{
    /**
     * \brief 平行光组件
     * \remarks 前向管线把宿主 Transform3D 的 local-to-world 仿射矩阵列下标 2（元素 [0][2]、[1][2]、[2][2]，即局部 +Z）作为照射方向，并把 getSpecularIntensity() 写入该向量的 w。本类没有专有字段
     */
    TCLASS()
    class T3D_ENGINE_API DirectionalLight : public LocalLight
    {
        TRTTI_ENABLE(LocalLight)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 创建 UUID 为新生成值的 DirectionalLight
         * \return 新建实例的智能指针
         */
        static DirectionalLightPtr create();
        
        /// 默认析构
        ~DirectionalLight() override = default;

        /**
         * \brief 用 create() 生成带新 UUID 的实例，再调用 cloneProperties(this)
         * \return cloneProperties 成功时返回新组件；失败或 create() 返回空时返回 nullptr
         * \remarks 本类未覆写 cloneProperties，拷贝范围与 LocalLight 相同，不包括 mColor
         */
        ComponentPtr clone() const override;

        /**
         * \brief 返回本组件的光源类型
         * \return LightType::kDirectional
         */
        LightType getLightType() const override { return LightType::kDirectional; }
        
    protected:
        /// 默认构造，转调 LocalLight 的默认构造
        DirectionalLight() = default;

        /**
         * \brief 以指定 UUID 构造
         * \param [in] uuid : 传给 LocalLight 的构造函数
         */
        DirectionalLight(const UUID &uuid);
    };
}


#endif  /*__T3D_DIRECTIONAL_LIGHT_H__*/
