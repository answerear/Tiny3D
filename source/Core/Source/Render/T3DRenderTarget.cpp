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


#include "Render/T3DRenderTarget.h"
#include "Render/T3DRenderTexture.h"
#include "Render/T3DRenderWindow.h"
#include "Kernel/T3DAgent.h"
#include "RHI/T3DRHIContext.h"
#include "RHI/T3DRHIRenderTarget.h"
#include "Resource/T3DTextureManager.h"
#include <algorithm>


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    RenderTargetPtr RenderTarget::create(RenderWindow *renderWindow, RenderTexture *depthStencil)
    {
        return T3D_NEW RenderTarget(renderWindow, depthStencil);
    }
    
    //--------------------------------------------------------------------------

    RenderTargetPtr RenderTarget::create(RenderTexture *renderTexture, RenderTexture *depthStencil)
    {
        return T3D_NEW RenderTarget(renderTexture, depthStencil);
    }
    
    //--------------------------------------------------------------------------

    RenderTargetPtr RenderTarget::create(const RenderTextures &renderTextures, RenderTexture *depthStencil)
    {
        if (renderTextures.size() > T3D_MAX_RENDER_TARGET)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER,
                "RenderTarget::create : color attachment count %zu exceeds T3D_MAX_RENDER_TARGET (%u) !",
                renderTextures.size(), T3D_MAX_RENDER_TARGET);
            return nullptr;
        }

        for (size_t i = 0; i < renderTextures.size(); ++i)
        {
            if (renderTextures[i] == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_RENDER,
                    "RenderTarget::create : color attachment at slot %zu is null (sparse MRT is not supported) !", i);
                return nullptr;
            }
        }

        return T3D_NEW RenderTarget(renderTextures, depthStencil);
    }
    
    //--------------------------------------------------------------------------
    
    RenderTargetPtr RenderTarget::create(RenderTexture *renderTexture, const TextureSubresource &colorSubresource,
        RenderTexture *depthStencil, const TextureSubresource &depthSubresource)
    {
        RenderTargetPtr rt = T3D_NEW RenderTarget(renderTexture, depthStencil);
        if (renderTexture != nullptr)
        {
            rt->mColorSubresources[0] = colorSubresource;
        }
        rt->mDepthSubresource = depthSubresource;
        return rt;
    }
    
    //--------------------------------------------------------------------------
    
    RenderTarget::RenderTarget(RenderWindow *renderWindow, RenderTexture *depthStencil)
        : mRenderWindow(renderWindow)
        , mDepthStencil(depthStencil)
    {

    }
    
    //--------------------------------------------------------------------------

    RenderTarget::RenderTarget(RenderTexture *renderTexture, RenderTexture *depthStencil)
        : mDepthStencil(depthStencil)
    {
        if (renderTexture != nullptr)
        {
            mRenderTextures[0] = renderTexture;
            mNumOfTextures = 1;
        }
        else
        {
            mNumOfTextures = 0;
        }
    }
    
    //--------------------------------------------------------------------------

    RenderTarget::RenderTarget(const RenderTextures &renderTextures, RenderTexture *depthStencil)
        : mDepthStencil(depthStencil)
    {
        const size_t count = std::min<size_t>(renderTextures.size(), T3D_MAX_RENDER_TARGET);
        for (size_t i = 0; i < count; ++i)
        {
            mRenderTextures[i] = renderTextures[i];
        }

        mNumOfTextures = static_cast<uint32_t>(count);
    }
    
    //--------------------------------------------------------------------------

    RenderTarget::~RenderTarget()
    {

    }

    //--------------------------------------------------------------------------

    const RenderTexturePtr &RenderTarget::getRenderTexture(uint32_t index) const
    {
        static const RenderTexturePtr kNullTexture;
        if (index >= mNumOfTextures || index >= T3D_MAX_RENDER_TARGET)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER,
                "RenderTarget::getRenderTexture : index %u out of range (color attachment count = %u, max = %u) !",
                index, mNumOfTextures, T3D_MAX_RENDER_TARGET);
            return kNullTexture;
        }
        return mRenderTextures[index];
    }

    //--------------------------------------------------------------------------

    TResult RenderTarget::setColorSubresource(uint32_t index, const TextureSubresource &subresource)
    {
        if (index >= mNumOfTextures || index >= T3D_MAX_RENDER_TARGET)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER,
                "RenderTarget::setColorSubresource : index %u out of range (color attachment count = %u, max = %u) !",
                index, mNumOfTextures, T3D_MAX_RENDER_TARGET);
            return T3D_ERR_OUT_OF_BOUND;
        }

        mColorSubresources[index] = subresource;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    const TextureSubresource &RenderTarget::getColorSubresource(uint32_t index) const
    {
        static const TextureSubresource kDefaultSubresource;
        if (index >= mNumOfTextures || index >= T3D_MAX_RENDER_TARGET)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER,
                "RenderTarget::getColorSubresource : index %u out of range (color attachment count = %u, max = %u) !",
                index, mNumOfTextures, T3D_MAX_RENDER_TARGET);
            return kDefaultSubresource;
        }
        return mColorSubresources[index];
    }

    //--------------------------------------------------------------------------

    bool RenderTarget::hasSubresources() const
    {
        const uint32_t count = std::min<uint32_t>(mNumOfTextures, T3D_MAX_RENDER_TARGET);
        for (uint32_t i = 0; i < count; ++i)
        {
            if (!mColorSubresources[i].isDefault())
            {
                return true;
            }
        }
        return !mDepthSubresource.isDefault();
    }

    //--------------------------------------------------------------------------

    bool RenderTarget::getAttachmentSize(uint32_t &width, uint32_t &height) const
    {
        const RenderTexture *texture = nullptr;
        uint32_t mipLevel = 0;
        if (mNumOfTextures > 0 && mRenderTextures[0] != nullptr)
        {
            texture = mRenderTextures[0];
            mipLevel = mColorSubresources[0].mipLevel;
        }
        else if (mDepthStencil != nullptr)
        {
            texture = mDepthStencil;
            mipLevel = mDepthSubresource.mipLevel;
        }

        if (texture == nullptr)
        {
            return false;
        }

        width = TextureSubresource::getMipSize(texture->getWidth(), mipLevel);
        height = TextureSubresource::getMipSize(texture->getHeight(), mipLevel);
        return true;
    }

    //--------------------------------------------------------------------------

    TResult RenderTarget::clearColor(const ColorRGBA &color)
    {
        RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
        if (ctx == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "RenderTarget::clearColor : active RHI context is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        TResult ret = ctx->setRenderTarget(this);
        if (T3D_SUCCEEDED(ret))
        {
            ret = ctx->clearColor(color);
        }
        ctx->reset();
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult RenderTarget::clearColor(uint32_t attachmentIndex, const ColorRGBA &color)
    {
        RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
        if (ctx == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "RenderTarget::clearColor : active RHI context is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        TResult ret = ctx->setRenderTarget(this);
        if (T3D_SUCCEEDED(ret))
        {
            ret = ctx->clearColor(attachmentIndex, color);
        }
        ctx->reset();
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult RenderTarget::clearColor(const ColorArray &colors)
    {
        RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
        if (ctx == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "RenderTarget::clearColor : active RHI context is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        TResult ret = ctx->setRenderTarget(this);
        if (T3D_SUCCEEDED(ret))
        {
            ret = ctx->clearColor(colors);
        }
        ctx->reset();
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult RenderTarget::clearColorRect(uint32_t attachmentIndex, const ColorRGBA &color, const ClearRect &rect)
    {
        RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
        if (ctx == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "RenderTarget::clearColorRect : active RHI context is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        TResult ret = ctx->setRenderTarget(this);
        if (T3D_SUCCEEDED(ret))
        {
            ret = ctx->clearColorRect(attachmentIndex, color, rect);
        }
        ctx->reset();
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult RenderTarget::clearDepthStencil(Real depth, uint8_t stencil)
    {
        RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
        if (ctx == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "RenderTarget::clearDepthStencil : active RHI context is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        TResult ret = ctx->setRenderTarget(this);
        if (T3D_SUCCEEDED(ret))
        {
            ret = ctx->clearDepthStencil(depth, stencil);
        }
        ctx->reset();
        return ret;
    }

    //--------------------------------------------------------------------------

    void RenderTarget::releaseAllResources()
    {
        for (RenderTexturePtr &rt : mRenderTextures)
        {
            if (rt != nullptr)
            {
                T3D_TEXTURE_MGR.unload(rt);
                rt = nullptr;
            }
        }

        mNumOfTextures = 0;

        if (mDepthStencil != nullptr)
        {
            T3D_TEXTURE_MGR.unload(mDepthStencil);
            mDepthStencil = nullptr;
        }   
    }

    //--------------------------------------------------------------------------
}

