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

#ifndef __T3D_METAL_CONTEXT_BASE_H__
#define __T3D_METAL_CONTEXT_BASE_H__


#include "T3DMetalBasePrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief Metal Runtime 与 Console 共享的纯 C++ RHIContext 基类
     * \remarks 仅承载不依赖 Metal.framework / Cocoa / MTLDevice 的公共逻辑：
     *          Metal [0, 1] 深度投影变换、MSL 全量与采样器绑定反射。
     */
    class T3D_METALBASE_API MetalContextBase : public RHIContext
    {
    public:
        ~MetalContextBase() override = default;

        TResult setViewProjectionTransform(
            const Matrix4 &viewMat,
            const Matrix4 &projMat,
            bool projDepthZeroToOne = false) override;

        TResult reflectShaderAllBindings(
            ShaderVariant *shader,
            ShaderConstantParams &constantParams,
            ShaderSamplerParams &samplerParams) override;

        TResult reflectSamplerBindings(
            ShaderVariant *shader,
            ShaderSamplerParams &samplerParams) override;

    protected:
        MetalContextBase() = default;
    };
}


#endif  /*__T3D_METAL_CONTEXT_BASE_H__*/
