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


#include "Material/T3DPassInstance.h"
#include "Material/T3DShaderVariantInstance.h"
#include "Material/T3DShaderVariantSet.h"
#include "Material/T3DPass.h"
#include "Material/T3DTechniqueInstance.h"
#include "RHI/T3DRHIContext.h"
#include "T3DErrorDef.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    PassInstancePtr PassInstance::create(TechniqueInstance *parent, PassPtr pass)
    {
        return T3D_NEW PassInstance(parent, pass);
    }

    //--------------------------------------------------------------------------

    PassInstance::PassInstance(TechniqueInstance *parent, PassPtr pass)
        : mTechInstance(parent)
        , mPass(pass)
    {
        if (mPass != nullptr)
        {
            mCurrentKeyword = pass->getCurrentKeyword();
            switchKeyword(mCurrentKeyword);
        }
    }

    //--------------------------------------------------------------------------

    PassInstancePtr PassInstance::clone(TechniqueInstance *parent) const
    {
        PassInstancePtr newInstance = T3D_NEW PassInstance();

        if (newInstance != nullptr && T3D_FAILED(newInstance->cloneProperties(parent, this)))
        {
            newInstance = nullptr;
        }
        
        return newInstance;
    }

    //--------------------------------------------------------------------------

    TResult PassInstance::cloneProperties(TechniqueInstance *parent, const PassInstance *const src)
    {
        TResult ret = T3D_OK;

        do
        {
            if (parent != nullptr)
            {
                mTechInstance = parent;
            }
            else
            {
                mTechInstance = src->getTechInstance();
            }

            mPass = src->getPass();
            mCurrentKeyword = src->getCurrentKeyword();

            auto cloneShaderVariantInstance = [this](ShaderVariantInstance *src)
            {
                ShaderVariantInstancePtr dst;
                if (src != nullptr)
                {
                    dst = src->clone(this);
                }
                return dst;
            };
            
            mCurrentVS = cloneShaderVariantInstance(src->getCurrentVertexShader());
            mCurrentPS = cloneShaderVariantInstance(src->getCurrentPixelShader());
            mCurrentGS = cloneShaderVariantInstance(src->getCurrentGeometryShader());
            mCurrentHS = cloneShaderVariantInstance(src->getCurrentHullShader());
            mCurrentDS = cloneShaderVariantInstance(src->getCurrentDomainShader());
            mCurrentCS = cloneShaderVariantInstance(src->getCurrentComputeShader());
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------
    
    TResult PassInstance::switchShaderVariants(const ShaderKeyword &keyword, const ShaderVariantSets &shaderVariants, ShaderVariantInstancePtr &currentVariant)
    {
        TResult ret = T3D_OK;

        do
        {
            if (shaderVariants.empty())
            {
                // 没有对应 stage 的着色器
                currentVariant = nullptr;
                break;
            }
            
            auto itr = shaderVariants.find(keyword);
            if (itr == shaderVariants.end())
            {
                // 着色器里面没有对应的 keyword
                T3D_LOG_WARNING(LOG_TAG_RESOURCE, "Could not find shader variant when switch keyword (%s) !", keyword.getName().c_str());
                break;
            }

            // 禁用当前 shader
            currentVariant = nullptr;

            // 从多语言集合中取当前渲染后端语言对应的变体
            ShaderVariantSetPtr set = itr->second;
            if (set != nullptr)
            {
                ShaderVariantPtr variant = set->getActiveVariant();
                if (variant != nullptr)
                {
                    currentVariant = ShaderVariantInstance::create(this, variant);
                }
                else
                {
                    T3D_LOG_WARNING(LOG_TAG_RESOURCE, "No shader variant matched current shading language for keyword (%s) !", keyword.getName().c_str());
                }
            }
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult PassInstance::switchKeywords(const StringArray &enableKeys, const StringArray &disableKeys)
    {
        TResult ret = T3D_OK;

        do
        {
            ShaderKeyword kw = mCurrentKeyword;
            for (const auto &key : enableKeys)
            {
                kw.addKeyword(key);
            }

            for (const auto &key : disableKeys)
            {
                kw.removeKeyword(key);
            }

            kw.generate();

            if (kw == mCurrentKeyword)
            {
                // 跟当前相同的关键字，不做任何事情，直接退出
                break;
            }

            ret = switchKeyword(kw);
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult PassInstance::switchKeyword(const ShaderKeyword &kw)
    {
        TResult ret = T3D_OK;

        do
        {
            // vertex shader
            ShaderVariantInstancePtr currentVS = mCurrentVS;
            ret = switchShaderVariants(kw, mPass->getVertexShaders(), currentVS);
            if (T3D_FAILED(ret))
            {
                break;
            }

            // hull shader
            ShaderVariantInstancePtr currentHS = mCurrentHS;
            ret = switchShaderVariants(kw, mPass->getHullShaders(), currentHS);
            if (T3D_FAILED(ret))
            {
                break;
            }

            // domain shader
            ShaderVariantInstancePtr currentDS = mCurrentDS;
            ret = switchShaderVariants(kw, mPass->getDomainShaders(), currentDS);
            if (T3D_FAILED(ret))
            {
                break;
            }

            // geometry shader
            ShaderVariantInstancePtr currentGS = mCurrentGS;
            ret = switchShaderVariants(kw, mPass->getGeometryShaders(), currentGS);
            if (T3D_FAILED(ret))
            {
                break;
            }

            // pixel shader
            ShaderVariantInstancePtr currentPS = mCurrentPS;
            ret = switchShaderVariants(kw, mPass->getPixelShaders(), currentPS);
            if (T3D_FAILED(ret))
            {
                break;
            }

            // compute shader
            ShaderVariantInstancePtr currentCS = mCurrentCS;
            ret = switchShaderVariants(kw, mPass->getComputeShaders(), currentCS);
            if (T3D_FAILED(ret))
            {
                break;
            }
            
            // 全部都成功，才统一切当前的 shader
            mCurrentVS = currentVS;
            mCurrentHS = currentHS;
            mCurrentDS = currentDS;
            mCurrentGS = currentGS;
            mCurrentPS = currentPS;
            mCurrentCS = currentCS;

            mCurrentKeyword = kw;
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    namespace
    {
        using SetCBuffer = TResult (RHIContext::*)(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &);
        using SetSamplerState = TResult (RHIContext::*)(uint32_t, const Samplers &);
        using SetPixelBuffer = TResult (RHIContext::*)(uint32_t, const PixelBuffers &, const TextureSubresources &);

        TResult bindConstants(RHIContext *ctx, SetCBuffer setCBuffer, Material *material, ShaderVariantInstance *shader)
        {
            if (material == nullptr || shader == nullptr)
            {
                return T3D_ERR_INVALID_PARAM;
            }

            uint32_t startSlot = 0;
            shader->updateConstantBuffers(startSlot);
            if (!shader->getConstantBuffers().empty())
            {
                return (ctx->*setCBuffer)(startSlot, shader->getConstantBuffers(), ConstantBufferRanges());
            }
            return T3D_OK;
        }

        bool hasCustomSubresource(const TextureSubresources &subs)
        {
            for (const TextureSubresource &sub : subs)
            {
                if (!sub.isDefault())
                {
                    return true;
                }
            }
            return false;
        }

        bool hasCustomInitialCount(const UAVInitialCounts &counts)
        {
            for (uint32_t c : counts)
            {
                if (c != kKeepUAVCounter)
                {
                    return true;
                }
            }
            return false;
        }

        TResult bindSamplers(RHIContext *ctx, SetSamplerState setSamplerState, SetPixelBuffer setPixelBuffer,
            Material *material, ShaderVariantInstance *shader)
        {
            if (material == nullptr || shader == nullptr)
            {
                return T3D_ERR_INVALID_PARAM;
            }

            TResult ret = T3D_OK;

            // 只用 Load 的 shader 有纹理没有采样器，两者分开判断
            if (!shader->getSamplers().empty())
            {
                ret = (ctx->*setSamplerState)(shader->getSamplerStartSlot(), shader->getSamplers());
            }
            if (T3D_SUCCEEDED(ret) && !shader->getPixelBuffers().empty())
            {
                const TextureSubresources &subs = shader->getPixelBufferSubresources();
                ret = (ctx->*setPixelBuffer)(shader->getPixelBufferStartSlot(), shader->getPixelBuffers(),
                    hasCustomSubresource(subs) ? subs : TextureSubresources());
            }
            return ret;
        }

        TResult bindCSUAVs(RHIContext *ctx, ShaderVariantInstance *shader)
        {
            if (shader == nullptr || shader->getUAVBuffers().empty())
            {
                return T3D_OK;
            }

            const UAVInitialCounts &counts = shader->getUAVInitialCounts();
            const TextureSubresources &subs = shader->getUAVSubresources();
            return ctx->setCSUnorderedAccessBuffers(shader->getUAVStartSlot(), shader->getUAVBuffers(),
                hasCustomInitialCount(counts) ? counts : UAVInitialCounts(),
                hasCustomSubresource(subs) ? subs : TextureSubresources());
        }
    }

    TResult PassInstance::bind(RHIContext *ctx, Material *material)
    {
        if (ctx == nullptr || material == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        ShaderVariantInstance *vertexShader = getCurrentVertexShader();
        ShaderVariantInstance *hullShader = getCurrentHullShader();
        ShaderVariantInstance *domainShader = getCurrentDomainShader();
        ShaderVariantInstance *geometryShader = getCurrentGeometryShader();
        ShaderVariantInstance *pixelShader = getCurrentPixelShader();
        ShaderVariantInstance *computeShader = getCurrentComputeShader();

        const bool hasGraphicsStage = (vertexShader != nullptr || hullShader != nullptr
            || domainShader != nullptr || geometryShader != nullptr || pixelShader != nullptr);

        if (hasGraphicsStage)
        {
            bindConstants(ctx, &RHIContext::setVSConstantBuffers, material, vertexShader);
            bindConstants(ctx, &RHIContext::setHSConstantBuffers, material, hullShader);
            bindConstants(ctx, &RHIContext::setDSConstantBuffers, material, domainShader);
            bindConstants(ctx, &RHIContext::setGSConstantBuffers, material, geometryShader);
            bindConstants(ctx, &RHIContext::setPSConstantBuffers, material, pixelShader);

            bindSamplers(ctx, &RHIContext::setVSSamplers, &RHIContext::setVSPixelBuffers, material, vertexShader);
            bindSamplers(ctx, &RHIContext::setHSSamplers, &RHIContext::setHSPixelBuffers, material, hullShader);
            bindSamplers(ctx, &RHIContext::setDSSamplers, &RHIContext::setDSPixelBuffers, material, domainShader);
            bindSamplers(ctx, &RHIContext::setGSSamplers, &RHIContext::setGSPixelBuffers, material, geometryShader);
            bindSamplers(ctx, &RHIContext::setPSSamplers, &RHIContext::setPSPixelBuffers, material, pixelShader);

            if (vertexShader != nullptr)
            {
                ctx->setVertexShader(vertexShader->getShaderVariant());
            }
            ctx->setHullShader(hullShader != nullptr ? hullShader->getShaderVariant() : nullptr);
            ctx->setDomainShader(domainShader != nullptr ? domainShader->getShaderVariant() : nullptr);
            ctx->setGeometryShader(geometryShader != nullptr ? geometryShader->getShaderVariant() : nullptr);
            ctx->setPixelShader(pixelShader != nullptr ? pixelShader->getShaderVariant() : nullptr);
        }

        if (computeShader != nullptr)
        {
            bindConstants(ctx, &RHIContext::setCSConstantBuffers, material, computeShader);
            bindSamplers(ctx, &RHIContext::setCSSamplers, &RHIContext::setCSPixelBuffers, material, computeShader);
            bindCSUAVs(ctx, computeShader);
            ctx->setComputeShader(computeShader->getShaderVariant());
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult PassInstance::dispatch(RHIContext *ctx, Material *material,
        uint32_t groupsX, uint32_t groupsY /* = 1 */, uint32_t groupsZ /* = 1 */)
    {
        ShaderVariantInstance *computeShader = getCurrentComputeShader();
        if (ctx == nullptr || material == nullptr
            || computeShader == nullptr || computeShader->getShaderVariant() == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TResult ret = ctx->setComputeShader(computeShader->getShaderVariant());
        if (T3D_SUCCEEDED(ret))
        {
            ret = bindConstants(ctx, &RHIContext::setCSConstantBuffers, material, computeShader);
        }
        if (T3D_SUCCEEDED(ret))
        {
            ret = bindSamplers(ctx, &RHIContext::setCSSamplers, &RHIContext::setCSPixelBuffers, material, computeShader);
        }
        if (T3D_SUCCEEDED(ret))
        {
            ret = bindCSUAVs(ctx, computeShader);
        }
        if (T3D_SUCCEEDED(ret))
        {
            ret = ctx->dispatch(groupsX, groupsY, groupsZ);
        }

        // 派发后执行 UAV 屏障并解绑本次占用的 CS UAV / SRV / Compute Shader，
        // 避免后续 Pass 以 SRV 读取刚写入的 UAV 资源时触发 D3D11 SRV/UAV Hazard。
        const UnorderedAccessBuffers &uavs = computeShader->getUAVBuffers();
        if (!uavs.empty())
        {
            if (T3D_SUCCEEDED(ret))
            {
                ctx->uavBarrier(uavs);
            }
            ctx->setCSUnorderedAccessBuffers(computeShader->getUAVStartSlot(),
                UnorderedAccessBuffers(uavs.size(), nullptr));
        }

        const PixelBuffers &srvs = computeShader->getPixelBuffers();
        if (!srvs.empty())
        {
            ctx->setCSPixelBuffers(computeShader->getPixelBufferStartSlot(),
                PixelBuffers(srvs.size(), nullptr));
        }

        ctx->setComputeShader(nullptr);

        return ret;
    }

    //--------------------------------------------------------------------------
}


