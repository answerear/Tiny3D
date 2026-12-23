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

#ifndef __T3D_METAL_MSL_REFLECT_H__
#define __T3D_METAL_MSL_REFLECT_H__


#include "T3DMetalPrerequisites.h"
#include "Material/T3DShaderVariant.h"


namespace Tiny3D
{
    /**
     * \brief 解析 MSL 源码中指定阶段选定入口的常量缓冲、纹理与采样器绑定
     * \param [in] source : MSL 源码文本指针
     * \param [in] length : MSL 源码字节长度
     * \param [in] stage : 着色器阶段（当前支持 kVertex / kPixel）
     * \param [out] constantParams : 成功时写入完整常量反射表；失败时不修改
     * \param [out] samplerParams : 成功时写入完整纹理与采样器反射表；失败时不修改
     * \param [out] outEntryName : 可选，输出选中的入口函数名
     * \return 成功返回 T3D_OK；不支持阶段返回 T3D_ERR_NOT_IMPLEMENT；解析或校验失败返回 T3D_ERR_METAL_SHADER
     */
    TResult reflectMetalMSLAllBindings(
        const char *source,
        size_t length,
        SHADER_STAGE stage,
        ShaderConstantParams &constantParams,
        ShaderSamplerParams &samplerParams,
        String *outEntryName = nullptr);

    /**
     * \brief 复用 MSL 反射结果，仅更新已有 samplerParams 中的纹理/采样器绑定槽与使用标记
     * \param [in] source : MSL 源码文本指针
     * \param [in] length : MSL 源码字节长度
     * \param [in] stage : 着色器阶段（当前支持 kVertex / kPixel）
     * \param [in,out] samplerParams : 已有采样器参数表；成功时按名称回填绑定槽，失败时不修改
     * \param [out] outEntryName : 可选，输出选中的入口函数名
     * \return 成功返回 T3D_OK；不支持阶段返回 T3D_ERR_NOT_IMPLEMENT；解析或校验失败返回 T3D_ERR_METAL_SHADER
     */
    TResult reflectMetalMSLSamplerBindings(
        const char *source,
        size_t length,
        SHADER_STAGE stage,
        ShaderSamplerParams &samplerParams,
        String *outEntryName = nullptr);
}


#endif  /*__T3D_METAL_MSL_REFLECT_H__*/
