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

#ifndef __CLEAR_COLOR_MRT_SHADERS_H__
#define __CLEAR_COLOR_MRT_SHADERS_H__


#include <Tiny3D.h>


namespace Tiny3D
{
    /**
     * \brief 创建不透明酒吧建筑与道具着色器（ForwardBase，标准引擎光源常量）
     */
    ShaderPtr createClearMRTBarOpaqueShader();

    /**
     * \brief 创建 2-RT WBOIT 彩色玻璃酒瓶累积着色器（IndependentBlendEnable=true，输出 SV_Target0 累积与 SV_Target1 透射率）
     */
    ShaderPtr createClearMRTWboitAccumShader();

    /**
     * \brief 创建全屏 WBOIT Resolve 着色器（无深度测试，采样 gWboitAccum / gWboitReveal，以 SrcAlpha/OneMinusSrcAlpha 叠加）
     */
    ShaderPtr createClearMRTWboitResolveShader();

    /**
     * \brief 创建彩色玻璃窗着色器（支持双源混合时使用 One/Src1Color，否则退回 Zero/SrcColor 乘法透射）
     */
    ShaderPtr createClearMRTStainedWindowShader(bool dualSource);

    /**
     * \brief 创建使用 Material::BlendConstant 动态淡出的展柜玻璃着色器
     */
    ShaderPtr createClearMRTCaseGlassShader();

    /**
     * \brief 创建全屏 Present 着色器（采样离屏 1x gSceneColor 输出到主窗口相机）
     */
    ShaderPtr createClearMRTPresentShader();
}


#endif  /*__CLEAR_COLOR_MRT_SHADERS_H__*/
