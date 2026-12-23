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

#ifndef __SOFT_PARTICLE_SHADERS_H__
#define __SOFT_PARTICLE_SHADERS_H__


#include <Tiny3D.h>


namespace Tiny3D
{
    /**
     * \brief 创建夜间营地不透明几何标准引擎 Shader（Direct3D11 HLSL / OpenGL 4.3 GLSL）
     * \return 不支持的后端或编译失败时返回 nullptr
     */
    ShaderPtr createSPCampShader();

    /**
     * \brief 创建软粒子公告板标准引擎 Shader（烟雾 Alpha 混合 / 火焰 Additive 混合）
     * \param [in] additive : false 为烟雾（Queue=Transparent, Alpha Blend），true 为火焰（Queue=Transparent+1, Additive Blend）
     * \return 不支持的后端或编译失败时返回 nullptr
     */
    ShaderPtr createSPParticleShader(bool additive);

    /**
     * \brief 创建离屏颜色纹理全屏显示标准引擎 Shader
     * \return 不支持的后端或编译失败时返回 nullptr
     */
    ShaderPtr createSPPresentShader();
}


#endif  /*__SOFT_PARTICLE_SHADERS_H__*/
