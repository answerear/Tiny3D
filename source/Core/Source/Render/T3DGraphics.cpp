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


#include "Render/T3DGraphics.h"
#include "Kernel/T3DAgent.h"
#include "Material/T3DPass.h"
#include "Material/T3DPassInstance.h"
#include "Material/T3DShaderVariant.h"
#include "Material/T3DShaderVariantInstance.h"
#include "Material/T3DTechnique.h"
#include "Material/T3DTechniqueInstance.h"
#include "Render/T3DRenderResourceManager.h"
#include "Render/T3DRenderState.h"
#include "Render/T3DRenderTarget.h"
#include "Render/T3DRenderTexture.h"
#include "Render/T3DVertexAttribute.h"
#include "Render/T3DVertexBuffer.h"
#include "Render/T3DVertexDeclaration.h"
#include "Render/T3DViewport.h"
#include "Resource/T3DMaterial.h"
#include "Resource/T3DTexture.h"
#include "RHI/T3DRHIContext.h"
#include "T3DErrorDef.h"


namespace Tiny3D
{
    namespace
    {
        uint32_t getTextureMipmapCount(Texture *texture)
        {
            if (texture == nullptr)
            {
                return 0;
            }

            switch (texture->getTextureType())
            {
            case TEXTURE_TYPE::TT_1D:
                return static_cast<Texture1D *>(texture)->getMipmaps();
            case TEXTURE_TYPE::TT_2D:
            case TEXTURE_TYPE::TT_2D_ARRAY:
            case TEXTURE_TYPE::TT_CUBE:
            case TEXTURE_TYPE::TT_CUBE_ARRAY:
            case TEXTURE_TYPE::TT_RENDER_TEXTURE:
                return static_cast<Texture2D *>(texture)->getMipmaps();
            case TEXTURE_TYPE::TT_3D:
                return static_cast<Texture3D *>(texture)->getMipmaps();
            default:
                return 1;
            }
        }
    }

    T3D_INSTANTIATE_SINGLETON(Graphics)

    //--------------------------------------------------------------------------

    GraphicsPtr Graphics::create()
    {
        return T3D_NEW Graphics();
    }

    //--------------------------------------------------------------------------

    Graphics::~Graphics()
    {
        destroy();
    }

    //--------------------------------------------------------------------------

    void Graphics::destroy()
    {
        mFullscreenVB = nullptr;
        mBlitVertexDecl = nullptr;
        mBlitVertexDeclShader = nullptr;
    }

    //--------------------------------------------------------------------------

    TResult Graphics::ensureFullscreenVB()
    {
        if (mFullscreenVB != nullptr)
        {
            return T3D_OK;
        }

        const Vector3 vertices[3] =
        {
            Vector3(-REAL_ONE, -REAL_ONE, REAL_ONE),
            Vector3( 3 * REAL_ONE, -REAL_ONE, REAL_ONE),
            Vector3(-REAL_ONE,  3 * REAL_ONE, REAL_ONE),
        };

        Buffer vbData;
        vbData.DataSize = sizeof(vertices);
        vbData.Data = T3D_POD_NEW_ARRAY(uint8_t, vbData.DataSize);
        memcpy(vbData.Data, vertices, vbData.DataSize);

        mFullscreenVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
            sizeof(Vector3), 3, vbData,
            MemoryType::kVRAM, Usage::kImmutable, kCPUNone);

        if (mFullscreenVB == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Graphics::ensureFullscreenVB : failed to create fullscreen vertex buffer !");
            return T3D_ERR_RES_LOAD_FAILED;
        }
        mFullscreenVB->setDebugName("Graphics Fullscreen Triangle VB");

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Graphics::blit(Texture *src, RenderTexture *dst, Material *material /* = nullptr */)
    {
        if (!T3D_AGENT.isInRenderFrame())
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER,
                "Graphics::blit : must be called within an active render frame (onRenderImage / Application::onRender) !");
            return T3D_ERR_FAIL;
        }

        if (dst == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        RHIContext *ctx = T3D_AGENT.getActiveRHIContext().get();
        if (ctx == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Graphics::blit : no active RHI context !");
            return T3D_ERR_INVALID_POINTER;
        }

        if (material == nullptr)
        {
            if (src == nullptr)
            {
                return T3D_ERR_INVALID_PARAM;
            }

            RenderTargetPtr rt = RenderTarget::create(dst);
            if (rt == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            TResult ret = ctx->blit(src, rt.get());
            ctx->reset();
            return ret;
        }

        return drawFullscreen(ctx, material, src, dst);
    }

    //--------------------------------------------------------------------------

    TResult Graphics::drawFullscreen(RHIContext *ctx, Material *material, Texture *src, RenderTexture *dst)
    {
        if (ctx == nullptr || material == nullptr || dst == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TResult vbRet = ensureFullscreenVB();
        if (T3D_FAILED(vbRet))
        {
            return vbRet;
        }

        TechniqueInstancePtr tech = material->getCurrentTechnique();
        if (tech == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Graphics::blit : material has no current technique");
            return T3D_ERR_INVALID_PARAM;
        }

        const auto itrPass = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardBase);
        if (itrPass == tech->getPassInstances().end() || itrPass->second == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Graphics::blit : material has no ForwardBase pass");
            return T3D_ERR_INVALID_PARAM;
        }

        PassInstance *pass = itrPass->second;
        ShaderVariantInstance *vsInstance = pass->getCurrentVertexShader();
        if (vsInstance == nullptr || vsInstance->getShaderVariant() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Graphics::blit : material has no vertex shader");
            return T3D_ERR_INVALID_PARAM;
        }

        if (mBlitVertexDecl == nullptr
            || mBlitVertexDeclShader != vsInstance->getShaderVariant())
        {
            VertexAttributes attrs;
            attrs.push_back(VertexAttribute(
                0, 0,
                VertexAttribute::Type::E_VAT_FLOAT3,
                VertexAttribute::Semantic::E_VAS_POSITION, 0));

            mBlitVertexDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attrs, vsInstance->getShaderVariant());
            mBlitVertexDeclShader = vsInstance->getShaderVariant();
            if (mBlitVertexDecl == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_RENDER, "Graphics::blit : failed to create fullscreen vertex declaration !");
                return T3D_ERR_RES_LOAD_FAILED;
            }
        }

        if (src != nullptr)
        {
            // 单 mip 纹理在 GL 上若带 MipFilter != kNone（如默认 GL_LINEAR_MIPMAP_LINEAR）会被判为
            // incomplete 导致采样恒返回黑。此处仅保护 MipFilter 或补建缺省采样器，保留调用方已设置的 Min/Mag/Address。
            if (src->getSamplerState() == nullptr)
            {
                SamplerDesc samplerDesc;
                samplerDesc.MinFilter = FilterOptions::kPoint;
                samplerDesc.MagFilter = FilterOptions::kPoint;
                samplerDesc.MipFilter = FilterOptions::kNone;
                samplerDesc.AddressU = TextureAddressMode::kClamp;
                samplerDesc.AddressV = TextureAddressMode::kClamp;
                samplerDesc.AddressW = TextureAddressMode::kClamp;
                src->setSamplerDesc(samplerDesc);
            }
            else if (getTextureMipmapCount(src) <= 1 && src->getSamplerDesc().MipFilter != FilterOptions::kNone)
            {
                SamplerDesc samplerDesc = src->getSamplerDesc();
                samplerDesc.MipFilter = FilterOptions::kNone;
                src->setSamplerDesc(samplerDesc);
            }

            material->setTexture("_MainTex", src->getUUID());
        }

        RenderTargetPtr rt = RenderTarget::create(dst);
        if (rt == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        ctx->setRenderTarget(rt);
        Viewport vp;
        ctx->setViewport(vp);
        ctx->clearColor(ColorRGB::BLACK);

        RenderState *renderState = pass->getPass()->getRenderState();
        if (renderState == nullptr)
        {
            renderState = tech->getTechnique()->getRenderState();
        }

        if (renderState != nullptr)
        {
            if (BlendState *blendState = renderState->getBlendState())
            {
                ctx->setBlendState(blendState);
            }
            if (DepthStencilState *depthStencilState = renderState->getDepthStencilState())
            {
                ctx->setDepthStencilState(depthStencilState);
            }
            if (RasterizerState *rasterState = renderState->getRasterizerState())
            {
                ctx->setRasterizerState(rasterState);
            }
        }
        ctx->setBlendConstant(material->getBlendConstant());

        pass->bind(ctx, material);

        ctx->beginPass();
        ctx->setPrimitiveType(PrimitiveType::kTriangleList);
        ctx->setVertexDeclaration(mBlitVertexDecl);
        ctx->setVertexBuffer(0, mFullscreenVB.get(), sizeof(Vector3), 0);
        ctx->render(3, 0);
        ctx->endPass();
        ctx->reset();

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Graphics::copyTexture(Texture *src, Texture *dst,
        const TextureSubresource &srcSubresource /* = TextureSubresource() */,
        const TextureSubresource &dstSubresource /* = TextureSubresource() */,
        const TextureBox &srcBox /* = TextureBox() */,
        uint32_t dstX /* = 0 */, uint32_t dstY /* = 0 */, uint32_t dstZ /* = 0 */)
    {
        if (src == nullptr || dst == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Graphics::copyTexture : invalid source or destination texture !");
            return T3D_ERR_INVALID_PARAM;
        }

        return src->copyTo(dst, srcSubresource, dstSubresource, srcBox, dstX, dstY, dstZ);
    }

    //--------------------------------------------------------------------------

    TResult Graphics::dispatchCompute(Material *material,
        uint32_t widthOrGroupsX, uint32_t heightOrGroupsY /* = 1 */, uint32_t depthOrGroupsZ /* = 1 */,
        bool sizeInPixels /* = true */)
    {
        if (!T3D_AGENT.isInRenderFrame())
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER,
                "Graphics::dispatchCompute : must be called within an active render frame (onRenderImage / Application::onRender) !");
            return T3D_ERR_FAIL;
        }

        if (material == nullptr || widthOrGroupsX == 0 || heightOrGroupsY == 0 || depthOrGroupsZ == 0)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        RHIContext *ctx = T3D_AGENT.getActiveRHIContext().get();
        if (ctx == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Graphics::dispatchCompute : no active RHI context !");
            return T3D_ERR_INVALID_POINTER;
        }

        TechniqueInstancePtr tech = material->getCurrentTechnique();
        if (tech == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Graphics::dispatchCompute : material has no current technique !");
            return T3D_ERR_INVALID_PARAM;
        }

        PassInstance *computePass = nullptr;
        for (const auto &kv : tech->getPassInstances())
        {
            if (kv.second != nullptr && kv.second->getCurrentComputeShader() != nullptr)
            {
                computePass = kv.second.get();
                break;
            }
        }

        if (computePass == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Graphics::dispatchCompute : material has no compute pass !");
            return T3D_ERR_INVALID_PARAM;
        }

        uint32_t groupsX = widthOrGroupsX;
        uint32_t groupsY = heightOrGroupsY;
        uint32_t groupsZ = depthOrGroupsZ;
        if (sizeInPixels)
        {
            ShaderVariant *variant = computePass->getCurrentComputeShader()->getShaderVariant().get();
            if (variant == nullptr)
            {
                return T3D_ERR_INVALID_PARAM;
            }

            uint32_t gx = 0, gy = 0, gz = 0;
            variant->getThreadGroupSize(gx, gy, gz);
            if (gx == 0 || gy == 0 || gz == 0)
            {
                T3D_LOG_WARNING(LOG_TAG_RENDER,
                    "Graphics::dispatchCompute : compute shader has zero thread group size (%u, %u, %u), clamping zero axes to 1.",
                    gx, gy, gz);
                gx = (gx == 0) ? 1 : gx;
                gy = (gy == 0) ? 1 : gy;
                gz = (gz == 0) ? 1 : gz;
            }

            groupsX = (widthOrGroupsX + gx - 1) / gx;
            groupsY = (heightOrGroupsY + gy - 1) / gy;
            groupsZ = (depthOrGroupsZ + gz - 1) / gz;
        }

        return computePass->dispatch(ctx, material, groupsX, groupsY, groupsZ);
    }
}
