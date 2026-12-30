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

#ifndef __RESIZE_WINDOW_SHADERS_H__
#define __RESIZE_WINDOW_SHADERS_H__

#include <Tiny3D.h>

namespace Tiny3D
{
    struct ResizeWindowShaderSet
    {
        ShaderVariantPtr solidVS;
        ShaderVariantPtr spinVS;
        ShaderVariantPtr solidPS;
        ShaderVariantPtr sample2DPS;
    };

    /**
     * \brief 按当前活动 RHI 渲染器（D3D11 / OpenGL4 / OpenGLES3 / Metal）反射并编译跨平台着色器集合
     */
    bool createResizeWindowShaders(ResizeWindowShaderSet &outSet);
}

#endif /*__RESIZE_WINDOW_SHADERS_H__*/
