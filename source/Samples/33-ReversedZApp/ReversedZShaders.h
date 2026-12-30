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

#ifndef __REVERSED_Z_SHADERS_H__
#define __REVERSED_Z_SHADERS_H__

#include <Tiny3D.h>

namespace Tiny3D
{
    enum class ReversedZShaderKind : uint32_t
    {
        kStraitSurface = 0,     ///< 高空海峡、大桥、机场与山脉光照着色器（带大气远景雾与波纹海面）
        kBeaconEmissive,        ///< 车流灯光、导航信标与巡航飞行器自发光着色器
        kComparisonMonitor,     ///< 观测站双联望远对比巨幕着色器（左 Standard-Z / 右 Reversed-Z）
        kAtmosphericSkybox,     ///< 兼容 Standard-Z 与 Reversed-Z 的渐变大气天穹天空盒
        kFlatVerifyFront,       ///< 纯色无光照验证着色器（Queue=Geometry，先画前板）
        kFlatVerifyBack,        ///< 纯色无光照验证着色器（Queue=AlphaTest，后画后板，ZTest LEqual）
    };

    /// 按当前活动 RHI 后端编译并返回 ReversedZApp 专用 Shader（无 HLSL/GLSL 时返回 nullptr 以安全降级）
    ShaderPtr createReversedZShader(ReversedZShaderKind kind, bool doubleSided = false);
}

#endif  /*__REVERSED_Z_SHADERS_H__*/
