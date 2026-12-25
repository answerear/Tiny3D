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


#include "Resource/T3DTexture.h"
#include "Render/T3DRenderResourceManager.h" 
#include "Render/T3DPixelBuffer.h"
#include "Resource/T3DImage.h"
#include "Kernel/T3DAgent.h"
#include "RHI/T3DRHIContext.h"
#include "T3DErrorDef.h"

namespace Tiny3D
{
    //--------------------------------------------------------------------------

    Texture::Texture(const String &name)
        : Resource(name)
    {
        
    }

    //--------------------------------------------------------------------------

    Resource::Type Texture::getType() const
    {
        return Type::kTexture;
    }

    //--------------------------------------------------------------------------

    RHIResource::CreationState Texture::getCreationState() const
    {
        const PixelBuffer *pb = getPixelBuffer();
        if (pb == nullptr)
        {
            return RHIResource::CreationState::kFailed;
        }
        return pb->getCreationState();
    }

    //--------------------------------------------------------------------------

    TResult Texture::getCreationError() const
    {
        const PixelBuffer *pb = getPixelBuffer();
        if (pb == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }
        return pb->getCreationError();
    }

    //--------------------------------------------------------------------------

    bool Texture::isReady() const
    {
        const PixelBuffer *pb = getPixelBuffer();
        return pb != nullptr && pb->isRHIResourceReady();
    }

    //--------------------------------------------------------------------------

    bool Texture::isPending() const
    {
        const PixelBuffer *pb = getPixelBuffer();
        return pb != nullptr && pb->isRHIResourcePending();
    }

    //--------------------------------------------------------------------------

    bool Texture::isCreationFailed() const
    {
        const PixelBuffer *pb = getPixelBuffer();
        return pb == nullptr || pb->isRHIResourceFailed();
    }

    //--------------------------------------------------------------------------

    bool Texture::isInvalidated() const
    {
        if (getState() != State::kLoaded)
        {
            return false;
        }
        const PixelBuffer *pb = getPixelBuffer();
        return pb == nullptr || pb->isRHIResourceFailed();
    }

    //--------------------------------------------------------------------------
    
    void Texture::cloneProperties(const Resource *const src)
    {
        Resource::cloneProperties(src);
        const Texture *texture = static_cast<const Texture*>(src);
        mPremultipliedAlpha = texture->mPremultipliedAlpha;
        mUsage = texture->mUsage;
        mCPUAccessMode = texture->mCPUAccessMode;
    }
    
    //--------------------------------------------------------------------------

    void Texture::setSamplerDesc(const SamplerDesc &desc)
    {
        applySamplerDesc(desc);
    }

    //--------------------------------------------------------------------------

    bool Texture::applySamplerDesc(const SamplerDesc &desc)
    {
        uint32_t hashSrc = 0;
        if (mSamplerState != nullptr && mSamplerState->getRHIState() != nullptr)
        {
            hashSrc = CRC::crc32((uint8_t*)&mSamplerState->getStateDesc(), sizeof(SamplerDesc));
        }

        uint32_t hashDst = CRC::crc32((uint8_t*)&desc, sizeof(SamplerDesc));

        if (hashSrc != hashDst)
        {
            // 新生成一个 sampler state 对象；若底层创建失败（如不支持 Min/Max），保留旧采样器避免后续解引用空指针
            SamplerStatePtr newState = T3D_RENDER_STATE_MGR.loadSamplerState(desc, hashDst);
            if (newState == nullptr || newState->getRHIState() == nullptr)
            {
                return false;
            }
            mSamplerState = newState;
        }
        return true;
    }

    //--------------------------------------------------------------------------

    void Texture::ensureDefaultSampler()
    {
        if (mSamplerState != nullptr)
        {
            return;
        }

        SamplerDesc samplerDesc;
        samplerDesc.MinFilter = FilterOptions::kLinear;
        samplerDesc.MagFilter = FilterOptions::kLinear;
        // RT / 未显式设采样器的纹理通常只有 mip 0。GL 上 MipFilter=kLinear
        // 会变成 GL_LINEAR_MIPMAP_LINEAR，缺 mip 链时采样恒为黑。
        samplerDesc.MipFilter = FilterOptions::kNone;
        samplerDesc.AddressU = TextureAddressMode::kClamp;
        samplerDesc.AddressV = TextureAddressMode::kClamp;
        samplerDesc.AddressW = TextureAddressMode::kClamp;
        setSamplerDesc(samplerDesc);
    }

    //--------------------------------------------------------------------------

    ReadbackHandle Texture::map(const ReadbackRegion &region)
    {
        PixelBuffer *pixelBuffer = getPixelBuffer();
        if (pixelBuffer == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_ENGINE, "Texture::map : texture [%s] has no pixel buffer !", getName().c_str());
            return ReadbackHandle::invalid();
        }

        RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
        if (ctx == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_ENGINE, "Texture::map : no active RHI context !");
            return ReadbackHandle::invalid();
        }

        if ((pixelBuffer->getCPUAccessMode() & kCPURead) != kCPURead)
        {
            T3D_LOG_ERROR(LOG_TAG_ENGINE, "Texture::map : [%s] was not created with kCPURead, "
                "readback is rejected. Declare kCPURead at creation time; it does not turn the "
                "resource into a STAGING one !", getName().c_str());
            return ReadbackHandle::invalid();
        }

        return ctx->map(pixelBuffer, region);
    }

    //--------------------------------------------------------------------------

    TResult Texture::unmap(ReadbackHandle handle, Buffer &dst)
    {
        RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
        if (ctx == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_ENGINE, "Texture::unmap : no active RHI context !");
            return T3D_ERR_INVALID_POINTER;
        }

        return ctx->unmap(handle, dst);
    }

    //--------------------------------------------------------------------------

    TResult Texture::update(uint32_t mipLevel, uint32_t arraySlice, const TextureBox &box,
        const void *data, uint32_t rowPitch /* = 0 */, uint32_t depthPitch /* = 0 */)
    {
        PixelBuffer *pixelBuffer = getPixelBuffer();
        if (pixelBuffer == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_ENGINE, "Texture::update : texture [%s] has no pixel buffer !", getName().c_str());
            return T3D_ERR_INVALID_POINTER;
        }

        RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
        if (ctx == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_ENGINE, "Texture::update : no active RHI context !");
            return T3D_ERR_INVALID_POINTER;
        }

        return ctx->updateTexture(pixelBuffer, mipLevel, arraySlice, box, data, rowPitch, depthPitch);
    }

    //--------------------------------------------------------------------------

    TResult Texture::blitTo(Texture *dst, const Vector3 &srcOffset /* = Vector3::ZERO */,
        const Vector3 &srcSize /* = Vector3::ZERO */, const Vector3 &dstOffset /* = Vector3::ZERO */,
        const TextureSubresource &srcSubresource /* = TextureSubresource() */,
        const TextureSubresource &dstSubresource /* = TextureSubresource() */) const
    {
        if (getPixelBuffer() == nullptr || dst == nullptr || dst->getPixelBuffer() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_ENGINE, "Texture::blitTo : invalid source [%s] or destination texture !", getName().c_str());
            return T3D_ERR_INVALID_POINTER;
        }

        RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
        if (ctx == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_ENGINE, "Texture::blitTo : no active RHI context !");
            return T3D_ERR_INVALID_POINTER;
        }

        return ctx->blit(const_cast<Texture *>(this), dst, srcOffset, srcSize, dstOffset, srcSubresource, dstSubresource);
    }

    //--------------------------------------------------------------------------

    TResult Texture::copyTo(Texture *dst,
        const TextureSubresource &srcSubresource /* = TextureSubresource() */,
        const TextureSubresource &dstSubresource /* = TextureSubresource() */,
        const TextureBox &srcBox /* = TextureBox() */,
        uint32_t dstX /* = 0 */, uint32_t dstY /* = 0 */, uint32_t dstZ /* = 0 */) const
    {
        if (getPixelBuffer() == nullptr || dst == nullptr || dst->getPixelBuffer() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_ENGINE, "Texture::copyTo : invalid source [%s] or destination texture !", getName().c_str());
            return T3D_ERR_INVALID_POINTER;
        }

        RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
        if (ctx == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_ENGINE, "Texture::copyTo : no active RHI context !");
            return T3D_ERR_INVALID_POINTER;
        }

        return ctx->copyTexture(getPixelBuffer(), dst->getPixelBuffer(),
            srcSubresource, dstSubresource, srcBox, dstX, dstY, dstZ);
    }

    //--------------------------------------------------------------------------

    Texture1DPtr Texture1D::create(const String &name, uint32_t width, PixelFormat format, uint32_t mipmaps, const Buffer &data, Usage usage, uint32_t accMode)
    {
        return T3D_NEW Texture1D(name, width, format, mipmaps, data, usage, accMode);
    }

    //--------------------------------------------------------------------------

    Texture1D::Texture1D(const String &name, uint32_t width, PixelFormat format, uint32_t mipmaps, const Buffer &data, Usage usage, uint32_t accMode)
        : Texture(name)
    {
        mUsage = usage;
        mCPUAccessMode = accMode;
        mDesc.width = width;
        mDesc.format = format;
        mDesc.mipmaps = mipmaps;
        mDesc.arraySize = 1;
        mDesc.buffer = data;
    }

    //--------------------------------------------------------------------------

    Texture1D::~Texture1D()
    {
        // 与 Mesh/SubMesh 一致：kVRAM 下 PixelBuffer 接管 Data 指针并由其析构释放；
        // 离线/工具态未生成渲染资源时由 Texture 释放自身持有的 CPU 像素数据。
        const bool ownedByPB = (mPixelBuffer != nullptr)
            && (mDesc.buffer.Data == mPixelBuffer->getBuffer().Data);
        if (!ownedByPB)
        {
            mDesc.buffer.release();
        }
    }

    //--------------------------------------------------------------------------

    void Texture1D::setBuffer(const Buffer &data)
    {
        if (mDesc.buffer.Data != data.Data)
        {
            mDesc.buffer.release();
        }
        mDesc.buffer = data;
    }

    //--------------------------------------------------------------------------

    TEXTURE_TYPE Texture1D::getTextureType() const
    {
        return TEXTURE_TYPE::TT_1D;
    }

    //--------------------------------------------------------------------------

    PixelBuffer *Texture1D::getPixelBuffer() const
    {
        return mPixelBuffer;
    }

    //--------------------------------------------------------------------------

    TResult Texture1D::onCreate()
    {
        TResult ret;

        do
        {
            ret = Texture::onCreate();
            if (T3D_FAILED(ret))
            {
                break;
            }

            mPixelBuffer = T3D_RENDER_BUFFER_MGR.loadPixelBuffer1D(&mDesc, MemoryType::kVRAM, mUsage, mCPUAccessMode);
            if (mPixelBuffer == nullptr)
            {
                ret = T3D_ERR_RES_LOAD_FAILED;
                break;
            }
            mPixelBuffer->setDebugName(getName());

            ensureDefaultSampler();
        } while (false);
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult Texture1D::onLoad(Archive *archive)
    {
        TResult ret;

        do
        {
            ret = Texture::onLoad(archive);
            if (T3D_FAILED(ret))
            {
                break;
            }
            mPixelBuffer = T3D_RENDER_BUFFER_MGR.loadPixelBuffer1D(&mDesc, MemoryType::kVRAM, mUsage, mCPUAccessMode);
            if (mPixelBuffer == nullptr)
            {
                ret = T3D_ERR_RES_LOAD_FAILED;
                break;
            }
            mPixelBuffer->setDebugName(getName());

            ensureDefaultSampler();
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    ResourcePtr Texture1D::clone() const
    {
        Texture1DPtr texture = create(getName(), mDesc.width, mDesc.format, mDesc.mipmaps, mDesc.buffer, mUsage, mCPUAccessMode);
        texture->cloneProperties(this);
        return texture;
    }
    
    //--------------------------------------------------------------------------
    
    Texture2DPtr Texture2D::create(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, Usage usage, uint32_t accMode)
    {
        return T3D_NEW Texture2D(name, width, height, format, mipmaps, MSAACount, MSAAQuality, data, false, usage, accMode);
    }

    //--------------------------------------------------------------------------

    Texture2D::Texture2D(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, bool shaderReadable, Usage usage, uint32_t accMode)
        : Texture(name)
    {
        mUsage = usage;
        mCPUAccessMode = accMode;
        mDesc.width = width;
        mDesc.height = height;
        mDesc.format = format;
        mDesc.mipmaps = mipmaps;
        mDesc.arraySize = 1;
        mDesc.sampleDesc.Count = MSAACount;
        mDesc.sampleDesc.Quality = MSAAQuality;
        mDesc.buffer = data;
        mDesc.shaderReadable = shaderReadable;
    }

    //--------------------------------------------------------------------------

    Texture2D::~Texture2D()
    {
        // 与 Mesh/SubMesh 一致：kVRAM 下 PixelBuffer 接管 Data 指针并由其析构释放；
        // 离线/工具态未生成渲染资源时由 Texture 释放自身持有的 CPU 像素数据。
        const bool ownedByPB = (mPixelBuffer != nullptr)
            && (mDesc.buffer.Data == mPixelBuffer->getBuffer().Data);
        if (!ownedByPB)
        {
            mDesc.buffer.release();
        }
    }

    //--------------------------------------------------------------------------

    void Texture2D::setBuffer(const Buffer &data)
    {
        if (mDesc.buffer.Data != data.Data)
        {
            mDesc.buffer.release();
        }
        mDesc.buffer = data;
    }

    //--------------------------------------------------------------------------

    Texture2DPtr Texture2D::create(const String &name, Image *image, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, Usage usage, uint32_t accMode)
    {
        return T3D_NEW Texture2D(name, image, mipmaps, MSAACount, MSAAQuality, false, usage, accMode);
    }

    //--------------------------------------------------------------------------

    Texture2D::Texture2D(const String &name, Image *image, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, bool shaderReadable, Usage usage, uint32_t accMode)
        : Texture(name)
    {
        T3D_ASSERT(image != nullptr);

        mUsage = usage;
        mCPUAccessMode = accMode;
        
        mDesc.width = image->getWidth();
        mDesc.height = image->getHeight();
        mDesc.format = image->getFormat();
        mDesc.mipmaps = mipmaps;
        mDesc.arraySize = 1;
        mDesc.sampleDesc.Count = MSAACount;
        mDesc.sampleDesc.Quality = MSAAQuality;
        mDesc.buffer.setData(image->getData(), image->getSize());
        mDesc.shaderReadable = shaderReadable;
        mImage = image;
    }

    //--------------------------------------------------------------------------

    TEXTURE_TYPE Texture2D::getTextureType() const
    {
        return TEXTURE_TYPE::TT_2D;
    }

    //--------------------------------------------------------------------------

    PixelBuffer *Texture2D::getPixelBuffer() const
    {
        return mPixelBuffer;
    }

    //--------------------------------------------------------------------------

    TResult Texture2D::onCreate()
    {
        TResult ret;

        do
        {
            ret = Texture::onCreate();
            if (T3D_FAILED(ret))
            {
                break;
            }

            mPixelBuffer = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&mDesc, MemoryType::kVRAM, mUsage, mCPUAccessMode);
            if (mPixelBuffer == nullptr)
            {
                ret = T3D_ERR_RES_LOAD_FAILED;
                break;
            }
            mPixelBuffer->setDebugName(getName());

            // 普通纹理与可采样 RT 都必须带默认 SamplerState，否则 PS 绑定的是空采样器
            ensureDefaultSampler();
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult Texture2D::onLoad(Archive *archive)
    {
        TResult ret;

        do
        {
            ret = Texture::onLoad(archive);
            if (T3D_FAILED(ret))
            {
                break;
            }
            mPixelBuffer = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&mDesc, MemoryType::kVRAM, mUsage, mCPUAccessMode);
            if (mPixelBuffer == nullptr)
            {
                ret = T3D_ERR_RES_LOAD_FAILED;
                break;
            }
            mPixelBuffer->setDebugName(getName());

            ensureDefaultSampler();
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult Texture2D::onUnload()
    {
        TResult ret;

        do
        {
            ret = Texture::onUnload();
            if (T3D_FAILED(ret))
            {
                break;
            }

            mImage = nullptr;
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    ResourcePtr Texture2D::clone() const
    {
        Texture2DPtr texture = create(getName(), mDesc.width, mDesc.height, mDesc.format, mDesc.mipmaps, mDesc.sampleDesc.Count, mDesc.sampleDesc.Quality, mDesc.buffer, mUsage, mCPUAccessMode);
        texture->cloneProperties(this);
        return texture;
    }
    
    //--------------------------------------------------------------------------

    Texture2DArrayPtr Texture2DArray::create(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t arraySize, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, Usage usage, uint32_t accMode)
    {
        return T3D_NEW Texture2DArray(name, width, height, format, arraySize, mipmaps, MSAACount, MSAAQuality, data, usage, accMode);
    }

    //--------------------------------------------------------------------------

    Texture2DArray::Texture2DArray(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t arraySize, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, Usage usage, uint32_t accMode)
        : Texture2D(name, width, height, format, mipmaps, MSAACount, MSAAQuality, data, false, usage, accMode)
    {
        mDesc.arraySize = arraySize;
    }

    //--------------------------------------------------------------------------

    TEXTURE_TYPE Texture2DArray::getTextureType() const
    {
        return TEXTURE_TYPE::TT_2D_ARRAY;
    }

    //--------------------------------------------------------------------------

    TResult Texture2DArray::onCreate()
    {
        TResult ret;

        do
        {
            ret = Texture2D::onCreate();
            if (T3D_FAILED(ret))
            {
                break;
            }
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult Texture2DArray::onLoad(Archive *archive)
    {
        TResult ret;

        do
        {
            ret = Texture2D::onLoad(archive);
            if (T3D_FAILED(ret))
            {
                break;
            }
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    ResourcePtr Texture2DArray::clone() const
    {
        Texture2DArrayPtr texture = create(getName(), mDesc.width, mDesc.height, mDesc.format, mDesc.arraySize, mDesc.mipmaps, mDesc.sampleDesc.Count, mDesc.sampleDesc.Quality, mDesc.buffer, mUsage, mCPUAccessMode);
        texture->cloneProperties(this);
        return texture;
    }
    
    //--------------------------------------------------------------------------

    Texture3DPtr Texture3D::create(const String &name, uint32_t width, uint32_t height, uint32_t depth, PixelFormat format, uint32_t mipmaps, const Buffer &data, Usage usage, uint32_t accMode)
    {
        return T3D_NEW Texture3D(name, width, height, depth, format, mipmaps, data, usage, accMode);
    }

    //--------------------------------------------------------------------------

    Texture3D::Texture3D(const String &name, uint32_t width, uint32_t height, uint32_t depth, PixelFormat format, uint32_t mipmaps, const Buffer &data, Usage usage, uint32_t accMode)
        : Texture(name)
    {
        mUsage = usage;
        mCPUAccessMode = accMode;
        mDesc.width = width;
        mDesc.height = height;
        mDesc.depth = depth;
        mDesc.format = format;
        mDesc.mipmaps = mipmaps;
        mDesc.buffer = data;
    }

    //--------------------------------------------------------------------------

    Texture3D::~Texture3D()
    {
        // 与 Mesh/SubMesh 一致：kVRAM 下 PixelBuffer 接管 Data 指针并由其析构释放；
        // 离线/工具态未生成渲染资源时由 Texture 释放自身持有的 CPU 像素数据。
        const bool ownedByPB = (mPixelBuffer != nullptr)
            && (mDesc.buffer.Data == mPixelBuffer->getBuffer().Data);
        if (!ownedByPB)
        {
            mDesc.buffer.release();
        }
    }

    //--------------------------------------------------------------------------

    void Texture3D::setBuffer(const Buffer &data)
    {
        if (mDesc.buffer.Data != data.Data)
        {
            mDesc.buffer.release();
        }
        mDesc.buffer = data;
    }

    //--------------------------------------------------------------------------

    TEXTURE_TYPE Texture3D::getTextureType() const
    {
        return TEXTURE_TYPE::TT_3D;
    }

    //--------------------------------------------------------------------------

    PixelBuffer *Texture3D::getPixelBuffer() const
    {
        return mPixelBuffer;
    }

    //--------------------------------------------------------------------------

    TResult Texture3D::onCreate()
    {
        TResult ret;

        do
        {
            ret = Texture::onCreate();
            if (T3D_FAILED(ret))
            {
                break;
            }

            mPixelBuffer = T3D_RENDER_BUFFER_MGR.loadPixelBuffer3D(&mDesc, MemoryType::kVRAM, mUsage, mCPUAccessMode);
            if (mPixelBuffer == nullptr)
            {
                ret = T3D_ERR_RES_LOAD_FAILED;
                break;
            }
            mPixelBuffer->setDebugName(getName());

            ensureDefaultSampler();
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult Texture3D::onLoad(Archive *archive)
    {
        TResult ret;

        do
        {
            ret = Texture::onLoad(archive);
            if (T3D_FAILED(ret))
            {
                break;
            }

            mPixelBuffer = T3D_RENDER_BUFFER_MGR.loadPixelBuffer3D(&mDesc, MemoryType::kVRAM, mUsage, mCPUAccessMode);
            if (mPixelBuffer == nullptr)
            {
                ret = T3D_ERR_RES_LOAD_FAILED;
                break;
            }
            mPixelBuffer->setDebugName(getName());

            ensureDefaultSampler();
        } while (false);
        return ret;
    }
    
    //--------------------------------------------------------------------------

    ResourcePtr Texture3D::clone() const
    {
        Texture3DPtr texture = create(getName(), mDesc.width, mDesc.height, mDesc.depth, mDesc.format, mDesc.mipmaps, mDesc.buffer, mUsage, mCPUAccessMode);
        texture->cloneProperties(this);
        return texture;
    }
    
    //--------------------------------------------------------------------------

    CubemapPtr Cubemap::create(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, Usage usage, uint32_t accMode)
    {
        return T3D_NEW Cubemap(name, width, height, format, mipmaps, MSAACount, MSAAQuality, data, usage, accMode);
    }

    //--------------------------------------------------------------------------

    Cubemap::Cubemap(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, Usage usage, uint32_t accMode)
        : Texture2D(name, width, height, format, mipmaps, MSAACount, MSAAQuality, data, false, usage, accMode)
    {
        mDesc.arraySize = 6;
    }

    //--------------------------------------------------------------------------

    Cubemap::~Cubemap()
    {
        // 数据指针已经交给 PixelBufferCubemap 管理时，要把它从 mDesc 里摘掉，
        // 否则 ~Texture2D 看不到 mCubePixelBuffer，会当作无主数据再释放一次
        if (mCubePixelBuffer != nullptr
            && mDesc.buffer.Data == mCubePixelBuffer->getBuffer().Data)
        {
            mDesc.buffer.Data = nullptr;
            mDesc.buffer.DataSize = 0;
        }
    }

    //--------------------------------------------------------------------------

    TEXTURE_TYPE Cubemap::getTextureType() const
    {
        return TEXTURE_TYPE::TT_CUBE;
    }

    //--------------------------------------------------------------------------

    PixelBuffer *Cubemap::getPixelBuffer() const
    {
        return mCubePixelBuffer;
    }

    //--------------------------------------------------------------------------

    TResult Cubemap::createCubePixelBuffer()
    {
        // arraySize 没有 TPROPERTY，反序列化出来是默认值 1，这里兜底修正；
        // CubemapArray 自己维护 n*6，不能被覆盖
        if (getTextureType() == TEXTURE_TYPE::TT_CUBE)
        {
            mDesc.arraySize = PixelBufferCubemap::FACE_COUNT;
        }

        mCubePixelBuffer = T3D_RENDER_BUFFER_MGR.loadPixelBufferCubemap(&mDesc, MemoryType::kVRAM, mUsage, mCPUAccessMode);
        if (mCubePixelBuffer == nullptr)
        {
            return T3D_ERR_RES_LOAD_FAILED;
        }
        mCubePixelBuffer->setDebugName(getName());

        // cube 的边缘采样必须 Clamp，默认的 Wrap 会在面接缝处出错
        if (mSamplerState == nullptr)
        {
            SamplerDesc samplerDesc;
            samplerDesc.AddressU = TextureAddressMode::kClamp;
            samplerDesc.AddressV = TextureAddressMode::kClamp;
            samplerDesc.AddressW = TextureAddressMode::kClamp;
            setSamplerDesc(samplerDesc);
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Cubemap::onCreate()
    {
        TResult ret;

        do
        {
            // 跳过 Texture2D::onCreate，避免建出 2D 的 PixelBuffer
            ret = Texture::onCreate();
            if (T3D_FAILED(ret))
            {
                break;
            }

            ret = createCubePixelBuffer();
        } while (false);
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult Cubemap::onLoad(Archive *archive)
    {
        TResult ret;

        do
        {
            ret = Texture::onLoad(archive);
            if (T3D_FAILED(ret))
            {
                break;
            }

            ret = createCubePixelBuffer();
        } while (false);
        return ret;
    }
    
    //--------------------------------------------------------------------------
    
    ResourcePtr Cubemap::clone() const
    {
        CubemapPtr texture = create(getName(), mDesc.width, mDesc.height, mDesc.format, mDesc.mipmaps, mDesc.sampleDesc.Count, mDesc.sampleDesc.Quality, mDesc.buffer, mUsage, mCPUAccessMode);
        texture->cloneProperties(this);
        return texture;
    }
    
    //--------------------------------------------------------------------------

    CubemapArrayPtr CubemapArray::create(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t arraySize, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, Usage usage, uint32_t accMode)
    {
        return T3D_NEW CubemapArray(name, width, height, format, arraySize, mipmaps, MSAACount, MSAAQuality, data, usage, accMode);
    }

    //--------------------------------------------------------------------------

    CubemapArray::CubemapArray(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t arraySize, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, Usage usage, uint32_t accMode)
        : Cubemap(name, width, height, format, mipmaps, MSAACount, MSAAQuality, data, usage, accMode)
    {
        mDesc.arraySize = arraySize;
    }

    //--------------------------------------------------------------------------

    TEXTURE_TYPE CubemapArray::getTextureType() const
    {
        return TEXTURE_TYPE::TT_CUBE_ARRAY;
    }

    //--------------------------------------------------------------------------
    
    TResult CubemapArray::onCreate()
    {
        TResult ret;

        do
        {
            ret = Cubemap::onCreate();
            if (T3D_FAILED(ret))
            {
                break;
            }
            
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult CubemapArray::onLoad(Archive *archive)
    {
        TResult ret;

        do
        {
            ret = Cubemap::onLoad(archive);
            if (T3D_FAILED(ret))
            {
                break;
            }
            
        } while (false);
        
        return ret;
    }
    
    //--------------------------------------------------------------------------
    
    ResourcePtr CubemapArray::clone() const
    {
        CubemapArrayPtr texture = create(getName(), mDesc.width, mDesc.height, mDesc.format, mDesc.arraySize, mDesc.mipmaps, mDesc.sampleDesc.Count, mDesc.sampleDesc.Quality, mDesc.buffer, mUsage, mCPUAccessMode);
        texture->cloneProperties(this);
        return texture;
    }

    //--------------------------------------------------------------------------
}
