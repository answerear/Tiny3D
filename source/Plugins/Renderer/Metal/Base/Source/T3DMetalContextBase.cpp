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

#include "T3DMetalContextBase.h"
#include "T3DMetalMSLReflect.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    TResult MetalContextBase::setViewProjectionTransform(
        const Matrix4 &viewMat,
        const Matrix4 &projMat,
        bool projDepthZeroToOne)
    {
        static const Matrix4 kConversionMat(
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.5f, 0.5f,
            0.0f, 0.0f, 0.0f, 1.0f);

        mViewMatrix = viewMat;
        mProjMatrix = projDepthZeroToOne ? projMat : (kConversionMat * projMat);
        mProjViewMatrix = mProjMatrix * mViewMatrix;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContextBase::reflectShaderAllBindings(
        ShaderVariant *shader,
        ShaderConstantParams &constantParams,
        ShaderSamplerParams &samplerParams)
    {
        if (shader == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        size_t length = 0;
        const char *code = shader->getBytesCode(length);
        return reflectMetalMSLAllBindings(
            code, length, shader->getShaderStage(), constantParams, samplerParams);
    }

    //--------------------------------------------------------------------------

    TResult MetalContextBase::reflectSamplerBindings(
        ShaderVariant *shader,
        ShaderSamplerParams &samplerParams)
    {
        if (shader == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        size_t length = 0;
        const char *code = shader->getBytesCode(length);
        return reflectMetalMSLSamplerBindings(
            code, length, shader->getShaderStage(), samplerParams);
    }
}
