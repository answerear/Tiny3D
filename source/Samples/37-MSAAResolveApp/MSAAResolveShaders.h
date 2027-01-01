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

#ifndef __MSAA_RESOLVE_SHADERS_H__
#define __MSAA_RESOLVE_SHADERS_H__

#include <Tiny3D.h>

namespace Tiny3D
{
    enum class MSAAResolveShaderKind : uint32_t
    {
        kSurface = 0,       ///< 演播厅与导播室 3D 表面（含高对比斜条纹标定与自发光模式）
        kMonitor,           ///< 高架三联大屏 / 导播台双联小屏监视器着色器
        kDirectCopy,        ///< 离屏 RT-to-RT 纯材质直采着色器（不走显式 blit）
    };

    /// 按当前活动 RHI 后端编译并返回 MSAAResolveApp 专用 Shader（无对应目标源码时安全降级返回 nullptr）
    ShaderPtr createMSAAResolveShader(MSAAResolveShaderKind kind, bool enableMultisample = true, bool doubleSided = false);
}

#endif  /*__MSAA_RESOLVE_SHADERS_H__*/
