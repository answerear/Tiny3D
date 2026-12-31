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
#include "Material/T3DShaderResourceParam.h"
#include "Material/T3DShaderVariant.h"

#include <cstdio>
#include <cstring>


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
        const TResult ret = reflectMetalMSLAllBindings(
            code, length, shader->getShaderStage(), constantParams, samplerParams);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        MetalMSLReflectionDetail detail;
        if (T3D_SUCCEEDED(reflectMetalMSLDetail(code, length, shader->getShaderStage(), detail)))
        {
            ShaderResourceParams resourceParams;
            for (const auto &dev : detail.deviceBuffers)
            {
                if (dev.isCounter)
                {
                    continue;
                }
                ShaderResourceParam::Kind kind = ShaderResourceParam::Kind::kStructuredSRV;
                if (dev.writable)
                {
                    kind = ShaderResourceParam::Kind::kStructuredUAV;
                    for (const auto &counter : detail.deviceBuffers)
                    {
                        if (counter.isCounter && counter.logicalSlot == dev.logicalSlot)
                        {
                            kind = ShaderResourceParam::Kind::kStructuredUAV;
                            break;
                        }
                    }
                }
                bool hasCounter = false;
                for (const auto &counter : detail.deviceBuffers)
                {
                    if (counter.isCounter && counter.logicalSlot == dev.logicalSlot)
                    {
                        hasCounter = true;
                        break;
                    }
                }
                ShaderResourceParamPtr param = ShaderResourceParam::create(
                    dev.name, kind, dev.logicalSlot, 0, hasCounter);
                if (param != nullptr)
                {
                    resourceParams.emplace(dev.name, param);
                }
            }
            for (const auto &tex : detail.textures)
            {
                if (!tex.writable)
                {
                    continue;
                }
                ShaderResourceParamPtr param = ShaderResourceParam::create(
                    tex.name, ShaderResourceParam::Kind::kTextureUAV, tex.logicalSlot);
                if (param != nullptr)
                {
                    resourceParams.emplace(tex.name, param);
                }
            }
            shader->setShaderResourceParams(resourceParams);
        }

        if (shader->getShaderStage() == SHADER_STAGE::kCompute && code != nullptr && length > 0)
        {
            uint32_t gx = 0, gy = 0, gz = 0;
            shader->getThreadGroupSize(gx, gy, gz);
            if (gx == 0 || gy == 0 || gz == 0)
            {
                static const char kTag[] = "tiny3d_thread_group_size";
                const char *found = nullptr;
                for (size_t i = 0; i + sizeof(kTag) - 1 <= length; ++i)
                {
                    if (std::memcmp(code + i, kTag, sizeof(kTag) - 1) == 0)
                    {
                        found = code + i + sizeof(kTag) - 1;
                        break;
                    }
                }
                if (found != nullptr)
                {
                    unsigned x = 0, y = 0, z = 0;
                    if (std::sscanf(found, "%u %u %u", &x, &y, &z) == 3
                        && x > 0 && y > 0 && z > 0)
                    {
                        shader->setThreadGroupSize(x, y, z);
                    }
                }
            }
        }
        return T3D_OK;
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
