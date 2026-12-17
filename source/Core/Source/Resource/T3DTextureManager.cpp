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


#include "Resource/T3DTextureManager.h"
#include "Resource/T3DTexture.h"
#include "Resource/T3DImage.h"
#include "Render/T3DPixelBuffer.h"
#include "Render/T3DRenderTexture.h"
#include "Serializer/T3DSerializerManager.h"


namespace Tiny3D
{   
    //--------------------------------------------------------------------------

    TextureManagerPtr TextureManager::create()
    {
        return T3D_NEW TextureManager();
    }
    
    //--------------------------------------------------------------------------

    RenderTexturePtr TextureManager::createRenderTexture(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, bool shaderReadable, uint32_t accMode, uint32_t gpuAccess)
    {
        return smart_pointer_cast<RenderTexture>(createResource(name, 10,
            TEXTURE_TYPE::TT_RENDER_TEXTURE, width, height, format, mipmaps, MSAACount, MSAAQuality, shaderReadable, accMode, gpuAccess));
    }

    //--------------------------------------------------------------------------

    RenderTexturePtr TextureManager::createRenderTexture(const String &name, TEXTURE_TYPE dimension, uint32_t width, uint32_t height, uint32_t arraySize, PixelFormat format, uint32_t mipmaps, bool shaderReadable, uint32_t accMode, uint32_t gpuAccess)
    {
        uint32_t MSAACount = 1;
        uint32_t MSAAQuality = 0;
        return smart_pointer_cast<RenderTexture>(createResource(name, 12,
            TEXTURE_TYPE::TT_RENDER_TEXTURE, width, height, format, mipmaps, MSAACount, MSAAQuality, shaderReadable, accMode, gpuAccess,
            dimension, arraySize));
    }

    //--------------------------------------------------------------------------

    Texture1DPtr TextureManager::createTexture1D(const String &name, uint32_t width,
        PixelFormat format, const Buffer &data, uint32_t mipmaps/* = 1*/,
        Usage usage/* = Usage::kImmutable*/, uint32_t accMode/* = kCPUNone*/)
    {
        return smart_pointer_cast<Texture1D>(createResource(name, 8,
            TEXTURE_TYPE::TT_1D, width, format,
            data.Data, data.DataSize, mipmaps,
            static_cast<uint32_t>(usage), accMode));
    }

    //--------------------------------------------------------------------------
    
    Texture2DPtr TextureManager::createTexture2D(const String &name, uint32_t width, uint32_t height,
        PixelFormat format, const Buffer &data, uint32_t mipmaps/* = 1*/, uint32_t MSAACount/* = 1*/, uint32_t MSAAQuality/* = 0*/,
        const UUID &uuid/* = UUID::INVALID*/, Usage usage/* = Usage::kImmutable*/, uint32_t accMode/* = kCPUNone*/)
    {
#if defined (T3D_EDITOR)
        // 编辑器/工具环境下允许指定 UUID（用于保留已有资源 guid），创建时即设好
        return smart_pointer_cast<Texture2D>(createResource(name, 12,
            TEXTURE_TYPE::TT_2D, width, height, format,
            data.Data, data.DataSize, mipmaps, MSAACount, MSAAQuality,
            static_cast<uint32_t>(usage), accMode, &uuid));
#else
        return smart_pointer_cast<Texture2D>(createResource(name, 11,
            TEXTURE_TYPE::TT_2D, width, height, format,
            data.Data, data.DataSize, mipmaps, MSAACount, MSAAQuality,
            static_cast<uint32_t>(usage), accMode));
#endif
    }

    //--------------------------------------------------------------------------

    Texture2DPtr TextureManager::createTexture2D(const String &name, Image *image, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality,
        const UUID &uuid/* = UUID::INVALID*/, Usage usage/* = Usage::kImmutable*/, uint32_t accMode/* = kCPUNone*/)
    {
#if defined (T3D_EDITOR)
        // 编辑器/工具环境下允许指定 UUID（用于保留已有资源 guid），创建时即设好
        return smart_pointer_cast<Texture2D>(createResource(name, 8, TEXTURE_TYPE::TT_2D, image, mipmaps, MSAACount, MSAAQuality,
            static_cast<uint32_t>(usage), accMode, &uuid));
#else
        return smart_pointer_cast<Texture2D>(createResource(name, 7, TEXTURE_TYPE::TT_2D, image, mipmaps, MSAACount, MSAAQuality,
            static_cast<uint32_t>(usage), accMode));
#endif
    }

    //--------------------------------------------------------------------------
    
    Texture2DArrayPtr TextureManager::createTexture2DArray(const String &name, uint32_t width, uint32_t height,
        PixelFormat format, uint32_t arraySize, const Buffer &data, uint32_t mipmaps/* = 1*/, uint32_t MSAACount/* = 1*/, uint32_t MSAAQuality/* = 0*/,
        Usage usage/* = Usage::kImmutable*/, uint32_t accMode/* = kCPUNone*/)
    {
        return smart_pointer_cast<Texture2DArray>(createResource(name, 12,
            TEXTURE_TYPE::TT_2D_ARRAY, width, height, format, arraySize,
            data.Data, data.DataSize, mipmaps, MSAACount, MSAAQuality,
            static_cast<uint32_t>(usage), accMode));
    }

    //--------------------------------------------------------------------------
    
    Texture3DPtr TextureManager::createTexture3D(const String &name, uint32_t width, uint32_t height, uint32_t depth,
        PixelFormat format, const Buffer &data, uint32_t mipmaps/* = 1*/,
        Usage usage/* = Usage::kImmutable*/, uint32_t accMode/* = kCPUNone*/)
    {
        return smart_pointer_cast<Texture3D>(createResource(name, 10,
            TEXTURE_TYPE::TT_3D, width, height, depth, format,
            data.Data, data.DataSize, mipmaps,
            static_cast<uint32_t>(usage), accMode));
    }

    //--------------------------------------------------------------------------
    
    CubemapPtr TextureManager::createCubemap(const String &name, uint32_t width, uint32_t height,
        PixelFormat format, const Buffer &data, uint32_t mipmaps/* = 1*/, uint32_t MSAACount/* = 1*/, uint32_t MSAAQuality/* = 0*/,
        const UUID &uuid/* = UUID::INVALID*/, Usage usage/* = Usage::kImmutable*/, uint32_t accMode/* = kCPUNone*/)
    {
#if defined (T3D_EDITOR)
        // 编辑器/工具环境下允许指定 UUID（用于保留已有资源 guid），创建时即设好
        return smart_pointer_cast<Cubemap>(createResource(name, 12,
            TEXTURE_TYPE::TT_CUBE, width, height, format,
            data.Data, data.DataSize, mipmaps, MSAACount, MSAAQuality,
            static_cast<uint32_t>(usage), accMode, &uuid));
#else
        return smart_pointer_cast<Cubemap>(createResource(name, 11,
            TEXTURE_TYPE::TT_CUBE, width, height, format,
            data.Data, data.DataSize, mipmaps, MSAACount, MSAAQuality,
            static_cast<uint32_t>(usage), accMode));
#endif
    }

    //--------------------------------------------------------------------------

    CubemapPtr TextureManager::createCubemapFromImages(const String &name, Image * const faces[6],
        uint32_t mipmaps/* = 1*/, const UUID &uuid/* = UUID::INVALID*/,
        Usage usage/* = Usage::kImmutable*/, uint32_t accMode/* = kCPUNone*/)
    {
        if (faces == nullptr || faces[0] == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Invalid cubemap face images for %s !", name.c_str());
            return nullptr;
        }

        const uint32_t width = faces[0]->getWidth();
        const uint32_t height = faces[0]->getHeight();
        const PixelFormat format = faces[0]->getFormat();
        const uint32_t pitch = faces[0]->getPitch();
        const size_t faceSize = faces[0]->getSize();

        for (uint32_t i = 1; i < Cubemap::FACE_COUNT; ++i)
        {
            Image *face = faces[i];
            if (face == nullptr || face->getWidth() != width || face->getHeight() != height
                || face->getFormat() != format || face->getPitch() != pitch)
            {
                T3D_LOG_ERROR(LOG_TAG_RESOURCE,
                    "Cubemap face #%u of %s mismatches face #0 in size or pixel format !", i, name.c_str());
                return nullptr;
            }
        }

        Buffer data;
        data.DataSize = faceSize * Cubemap::FACE_COUNT;
        data.Data = T3D_POD_NEW_ARRAY(uint8_t, data.DataSize);

        for (uint32_t i = 0; i < Cubemap::FACE_COUNT; ++i)
        {
            memcpy(data.Data + faceSize * i, faces[i]->getData(), faceSize);
        }

        // Cubemap 直接接管 data.Data，这里不能再 release
        return createCubemap(name, width, height, format, data, mipmaps, 1, 0, uuid, usage, accMode);
    }

    //--------------------------------------------------------------------------
    
    CubemapArrayPtr TextureManager::createCubemapArray(const String &name, uint32_t width, uint32_t height,
        PixelFormat format, uint32_t arraySize, const Buffer &data, uint32_t mipmaps/* = 1*/, uint32_t MSAACount/* = 1*/, uint32_t MSAAQuality/* = 0*/,
        Usage usage/* = Usage::kImmutable*/, uint32_t accMode/* = kCPUNone*/)
    {
        return smart_pointer_cast<CubemapArray>(createResource(name, 12,
            TEXTURE_TYPE::TT_CUBE_ARRAY, width, height, format, arraySize,
            data.Data, data.DataSize, mipmaps, MSAACount, MSAAQuality,
            static_cast<uint32_t>(usage), accMode));
    }

    //--------------------------------------------------------------------------

    ResourcePtr TextureManager::newResource(const String &name, int32_t argc, va_list args)
    {
        T3D_ASSERT(argc > 1);
        
        TEXTURE_TYPE texType = va_arg(args, TEXTURE_TYPE);

        TexturePtr texture;
        
        switch (texType)
        {
        case TEXTURE_TYPE::TT_1D:
            {
                T3D_ASSERT(argc == 8);
                uint32_t width = va_arg(args, uint32_t);
                PixelFormat format = va_arg(args, PixelFormat);
                Buffer data;
                data.Data = va_arg(args, uint8_t*);
                data.DataSize = va_arg(args, size_t);
                uint32_t mipmaps = va_arg(args, uint32_t);
                Usage usage = static_cast<Usage>(va_arg(args, uint32_t));
                uint32_t accMode = va_arg(args, uint32_t);
                texture = Texture1D::create(name, width, format, mipmaps, data, usage, accMode);
            }
            break;
        case TEXTURE_TYPE::TT_2D:
            {
                T3D_ASSERT(argc == 7 || argc == 8 || argc == 11 || argc == 12);
                if (argc == 11 || argc == 12)
                {
                    uint32_t width = va_arg(args, uint32_t);
                    uint32_t height = va_arg(args, uint32_t);
                    PixelFormat format = va_arg(args, PixelFormat);
                    Buffer data;
                    data.Data = va_arg(args, uint8_t*);
                    data.DataSize = va_arg(args, size_t);
                    uint32_t mipmaps = va_arg(args, uint32_t);
                    uint32_t MSAACount = va_arg(args, uint32_t);
                    uint32_t MSAAQuality = va_arg(args, uint32_t);
                    Usage usage = static_cast<Usage>(va_arg(args, uint32_t));
                    uint32_t accMode = va_arg(args, uint32_t);
                    texture = Texture2D::create(name, width, height, format, mipmaps, MSAACount, MSAAQuality, data, usage, accMode);
#if defined (T3D_EDITOR)
                    if (argc == 12)
                    {
                        const UUID *uuid = va_arg(args, const UUID*);
                        applyCreationUUID(texture, uuid != nullptr ? *uuid : UUID::INVALID);
                    }
#endif
                }
                else if (argc == 7 || argc == 8)
                {
                    Image *image = va_arg(args, Image*);
                    uint32_t mipmaps = va_arg(args, uint32_t);
                    uint32_t MSAACount = va_arg(args, uint32_t);
                    uint32_t MSAAQuality = va_arg(args, uint32_t);
                    Usage usage = static_cast<Usage>(va_arg(args, uint32_t));
                    uint32_t accMode = va_arg(args, uint32_t);
                    texture = Texture2D::create(name, image, mipmaps, MSAACount, MSAAQuality, usage, accMode);
#if defined (T3D_EDITOR)
                    if (argc == 8)
                    {
                        const UUID *uuid = va_arg(args, const UUID*);
                        applyCreationUUID(texture, uuid != nullptr ? *uuid : UUID::INVALID);
                    }
#endif
                }
            }
            break;
        case TEXTURE_TYPE::TT_2D_ARRAY:
            {
                T3D_ASSERT(argc == 12);
                uint32_t width = va_arg(args, uint32_t);
                uint32_t height = va_arg(args, uint32_t);
                PixelFormat format = va_arg(args, PixelFormat);
                uint32_t arraySize = va_arg(args, uint32_t);
                Buffer data;
                data.Data = va_arg(args, uint8_t*);
                data.DataSize = va_arg(args, size_t);
                uint32_t mipmaps = va_arg(args, uint32_t);
                uint32_t MSAACount = va_arg(args, uint32_t);
                uint32_t MSAAQuality = va_arg(args, uint32_t);
                Usage usage = static_cast<Usage>(va_arg(args, uint32_t));
                uint32_t accMode = va_arg(args, uint32_t);
                texture = Texture2DArray::create(name, width, height, format, arraySize, mipmaps, MSAACount, MSAAQuality, data, usage, accMode);
            }
            break;
        case TEXTURE_TYPE::TT_3D:
            {
                T3D_ASSERT(argc == 10);
                uint32_t width = va_arg(args, uint32_t);
                uint32_t height = va_arg(args, uint32_t);
                uint32_t depth = va_arg(args, uint32_t);
                PixelFormat format = va_arg(args, PixelFormat);
                Buffer data;
                data.Data = va_arg(args, uint8_t*);
                data.DataSize = va_arg(args, size_t);
                uint32_t mipmaps = va_arg(args, uint32_t);
                Usage usage = static_cast<Usage>(va_arg(args, uint32_t));
                uint32_t accMode = va_arg(args, uint32_t);
                texture = Texture3D::create(name, width, height, depth, format, mipmaps, data, usage, accMode);
            }
            break;
        case TEXTURE_TYPE::TT_CUBE:
            {
                T3D_ASSERT(argc == 11 || argc == 12);
                uint32_t width = va_arg(args, uint32_t);
                uint32_t height = va_arg(args, uint32_t);
                PixelFormat format = va_arg(args, PixelFormat);
                Buffer data;
                data.Data = va_arg(args, uint8_t*);
                data.DataSize = va_arg(args, size_t);
                uint32_t mipmaps = va_arg(args, uint32_t);
                uint32_t MSAACount = va_arg(args, uint32_t);
                uint32_t MSAAQuality = va_arg(args, uint32_t);
                Usage usage = static_cast<Usage>(va_arg(args, uint32_t));
                uint32_t accMode = va_arg(args, uint32_t);
                texture = Cubemap::create(name, width, height, format, mipmaps, MSAACount, MSAAQuality, data, usage, accMode);
#if defined (T3D_EDITOR)
                if (argc == 12)
                {
                    const UUID *uuid = va_arg(args, const UUID*);
                    applyCreationUUID(texture, uuid != nullptr ? *uuid : UUID::INVALID);
                }
#endif
            }
            break;
        case TEXTURE_TYPE::TT_CUBE_ARRAY:
            {
                T3D_ASSERT(argc == 12);
                uint32_t width = va_arg(args, uint32_t);
                uint32_t height = va_arg(args, uint32_t);
                PixelFormat format = va_arg(args, PixelFormat);
                uint32_t arraySize = va_arg(args, uint32_t);
                Buffer data;
                data.Data = va_arg(args, uint8_t*);
                data.DataSize = va_arg(args, size_t);
                uint32_t mipmaps = va_arg(args, uint32_t);
                uint32_t MSAACount = va_arg(args, uint32_t);
                uint32_t MSAAQuality = va_arg(args, uint32_t);
                Usage usage = static_cast<Usage>(va_arg(args, uint32_t));
                uint32_t accMode = va_arg(args, uint32_t);
                texture = CubemapArray::create(name, width, height, format, arraySize, mipmaps, MSAACount, MSAAQuality, data, usage, accMode);
            }
            break;
        case TEXTURE_TYPE::TT_RENDER_TEXTURE:
            {
                T3D_ASSERT(argc == 10 || argc == 12);
                uint32_t width = va_arg(args, uint32_t);
                uint32_t height = va_arg(args, uint32_t);
                PixelFormat format = va_arg(args, PixelFormat);
                uint32_t mipmaps = va_arg(args, uint32_t);
                uint32_t MSAACount = va_arg(args, uint32_t);
                uint32_t MSAAQuality = va_arg(args, uint32_t);
                bool shaderReadable = static_cast<bool>(va_arg(args, int));
                uint32_t accMode = va_arg(args, uint32_t);
                uint32_t gpuAccess = va_arg(args, uint32_t);
                if (argc == 12)
                {
                    TEXTURE_TYPE dimension = va_arg(args, TEXTURE_TYPE);
                    uint32_t arraySize = va_arg(args, uint32_t);
                    texture = RenderTexture::create(name, dimension, width, height, arraySize, format, mipmaps, shaderReadable, accMode, gpuAccess);
                }
                else
                {
                    texture = RenderTexture::create(name, width, height, format, mipmaps, MSAACount, MSAAQuality, shaderReadable, accMode, gpuAccess);
                }
            }
            break;
        }
        
        return texture;
    }

    //--------------------------------------------------------------------------

    TexturePtr TextureManager::loadTexture(Archive *archive, const String &filename)
    {
        return smart_pointer_cast<Texture>(load(archive, filename));
    }

    //--------------------------------------------------------------------------

    TexturePtr TextureManager::loadTexture(Archive *archive, const UUID &uuid)
    {
        return smart_pointer_cast<Texture>(load(archive, uuid));
    }

    //--------------------------------------------------------------------------

    ResourcePtr TextureManager::loadResource(const String &name, DataStream &stream)
    {
        return loadResource(stream);
    }

    //--------------------------------------------------------------------------

    ResourcePtr TextureManager::loadResource(DataStream &stream)
    {
        return T3D_SERIALIZER_MGR.deserialize<Texture>(stream);
    }

    //--------------------------------------------------------------------------

    TResult TextureManager::saveTexture(Archive *archive, const String &filename, Texture *texture)
    {
        return save(archive, filename, texture);
    }

    //--------------------------------------------------------------------------

    TResult TextureManager::saveTexture(Archive *archive, Texture *texture)
    {
        return save(archive, texture);
    }
    
    //--------------------------------------------------------------------------

    TResult TextureManager::saveResource(DataStream &stream, Resource *res)
    {
        Texture *texture = static_cast<Texture*>(res);
        T3D_SERIALIZER_MGR.serialize(stream, texture);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    T3D_INSTANTIATE_SINGLETON(TextureManager)
}

