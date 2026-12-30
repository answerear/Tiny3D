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

#ifndef __OIT_SHADERS_H__
#define __OIT_SHADERS_H__


#include <Tiny3D.h>


namespace Tiny3D
{
    /**
     * \brief 创建不透明酒吧建筑与道具着色器（ForwardBase，标准引擎光源常量）
     */
    ShaderPtr createOITBarOpaqueShader();

    /**
     * \brief 创建彩色玻璃窗着色器（支持双源混合时使用 One/Src1Color，否则退回 Zero/SrcColor 乘法透射）
     */
    ShaderPtr createOITStainedWindowShader(bool dualSource);

    /**
     * \brief 创建使用 Material::BlendConstant 动态淡出的展柜/前景玻璃着色器
     */
    ShaderPtr createOITCaseGlassShader();

    /**
     * \brief 创建同时包含 ForwardBase（常规排序 Alpha 回退）与 OITBuild（引擎原生 PPLL 链表构建）Pass 的透明玻璃着色器
     */
    ShaderPtr createOITGlassPPLLShader();
}


#endif  /*__OIT_SHADERS_H__*/
