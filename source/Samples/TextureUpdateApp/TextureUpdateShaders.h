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

#ifndef __TEXTURE_UPDATE_SHADERS_H__
#define __TEXTURE_UPDATE_SHADERS_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    enum class TextureUpdateShaderKind : uint32_t
    {
        kSolidLit = 0,       ///< 展厅地面网格与展台底座
        kTex2DSample,        ///< 展台 1 / 2 / 3：2D 纹理（可选指定 mip）
        kTex2DArray,         ///< 展台 4：2D 纹理数组（指定 slice 与 mip）
        kTex3DSlice,         ///< 展台 5：3D 体积切片（指定 sliceW）
        kTexCubeReflect,     ///< 展台 6：Cubemap 环境反射球（指定 mip）
    };

    /**
     * \brief 创建 TextureUpdateApp 所需的标准 ForwardBase Shader
     * \param [in] kind : 着色器类型
     * \param [in] doubleSided : 是否关闭背面剔除（屏幕/切片面为 true）
     * \return 当前后端无对应 shader 源码时打 WARNING 并返回 nullptr（不中断主循环）
     */
    ShaderPtr createTextureUpdateShader(TextureUpdateShaderKind kind, bool doubleSided = false);
}


#endif  /*__TEXTURE_UPDATE_SHADERS_H__*/
