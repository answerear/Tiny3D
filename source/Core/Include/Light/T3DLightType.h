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

#ifndef __T3D_LIGHT_TYPE_H__
#define __T3D_LIGHT_TYPE_H__


#include "Kernel/T3DConstant.h"


namespace Tiny3D
{
    /**
     * \brief 光源类型标识，由 Light::getLightType 返回
     * \remarks ForwardRenderPipeline::buildLightBatches 按此值分支收集环境光、平行光、点光源和聚光灯
     */
    TENUM()
    enum class LightType : uint32_t
    {
        /// 值为 0；buildLightBatches 的 default 分支不收集它
        kNone = 0,
        /// AmbientLight::getLightType 的返回值
        kAmbient,
        /// DirectionalLight::getLightType 的返回值
        kDirectional,
        /// PointLight::getLightType 的返回值
        kPoint,
        /// SpotLight::getLightType 的返回值
        kSpot,
    };
}


#endif  /*__T3D_LIGHT_TYPE_H__*/
