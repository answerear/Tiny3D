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

#ifndef __REFLECTION_PROBE_SHADERS_H__
#define __REFLECTION_PROBE_SHADERS_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    enum class ReflectionProbeShaderKind : uint32_t
    {
        kShowroomSurface = 0,   ///< 展厅墙面、地板、转台、灯箱广告（支持纯色/棋盘/自发光灯箱）
        kReflectiveExhibit,     ///< 车漆与金属展品（粗糙度 mip 反射 + 低分辨率 Cube 漫反射环境光 + sRGB 基础色）
        kReflectiveFallback,    ///< 降级版本（后端缺少 Cube RT / generateMips 时仍正常渲染场景）
    };

    /**
     * \brief 创建 ReflectionProbeApp 所需的 ForwardBase Shader
     * \param [in] kind : 着色器类型
     * \param [in] doubleSided : 是否关闭背面剔除
     * \return 当前后端无对应 shader 源码时打 WARNING 并返回 nullptr（安全降级）
     */
    ShaderPtr createReflectionProbeShader(ReflectionProbeShaderKind kind, bool doubleSided = false);
}


#endif  /*__REFLECTION_PROBE_SHADERS_H__*/
