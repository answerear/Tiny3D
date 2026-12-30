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

#ifndef __POINT_LIGHT_SHADOW_SHADERS_H__
#define __POINT_LIGHT_SHADOW_SHADERS_H__


#include <Tiny3D.h>


namespace Tiny3D
{
    enum class PointLightShadowShaderKind : uint32_t
    {
        /// 阴影距离 Pass：写入归一化光源距离矩 (d, d^2) 到 Cubemap 面
        kShadowDistance = 0,
        /// 主场景 VSM 点光源软阴影 Pass：采样带 mip 链的 gDistanceCube
        kLitRoom,
        /// 光源标记小球自发光 Pass
        kLightMarker,
        /// 安全降级 Pass：后端不支持浮点 Cube RT 时渲染无阴影基础点光源光照
        kFallback,
    };

    /**
     * \brief 创建 PointLightShadowApp 所需的标准 ForwardBase Shader
     * \param [in] kind : 着色器类型
     * \return 当前渲染后端无对应内嵌源码或构建失败时打 WARNING 并返回 nullptr
     */
    ShaderPtr createPointLightShadowShader(PointLightShadowShaderKind kind);
}


#endif  /*__POINT_LIGHT_SHADOW_SHADERS_H__*/
