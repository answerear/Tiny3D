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


#include "T3DMetalContext.h"
#include "T3DMetalWindow.h"
#include "T3DMetalRenderBuffer.h"
#include "T3DMetalShader.h"
#include "T3DMetalRenderState.h"
#include "T3DMetalMapping.h"
#include "T3DMetalError.h"
#include "T3DMetalMSLReflect.h"

#include "Render/T3DRenderWindow.h"
#include "Render/T3DRenderTarget.h"
#include "Render/T3DRenderTexture.h"
#include "Render/T3DVertexBuffer.h"
#include "Render/T3DIndexBuffer.h"
#include "Render/T3DConstantBuffer.h"
#include "Render/T3DPixelBuffer.h"
#include "Render/T3DVertexDeclaration.h"
#include "Resource/T3DTexture.h"
#include "Material/T3DShaderVariant.h"

#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#if !__has_feature(objc_arc)
#error "T3DMetalContext.mm must be compiled with ARC (-fobjc-arc)"
#endif

#include <algorithm>
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        struct VBSlot
        {
            id<MTLBuffer> buffer {nil};
            uint32_t      stride {0};
            uint32_t      offset {0};
        };

        struct CBSlot
        {
            id<MTLBuffer>       buffer {nil};
            ConstantBufferRange range {};
            uint32_t            offset {0};
        };

        struct StageBindings
        {
            CBSlot              cb[kMetalMaxConstantBufferSlots];
            id<MTLTexture>      tex[kMetalMaxTextureSlots] {nil};
            id<MTLSamplerState> sampler[kMetalMaxSamplerSlots] {nil};
            uint32_t            cbDirtyMask {0};
            uint32_t            texDirtyMask {0};
            uint32_t            samplerDirtyMask {0};

            void clearAll()
            {
                for (uint32_t i = 0; i < kMetalMaxConstantBufferSlots; ++i)
                {
                    cb[i] = CBSlot{};
                }
                for (uint32_t i = 0; i < kMetalMaxTextureSlots; ++i)
                {
                    tex[i] = nil;
                }
                for (uint32_t i = 0; i < kMetalMaxSamplerSlots; ++i)
                {
                    sampler[i] = nil;
                }
                cbDirtyMask = 0;
                texDirtyMask = 0;
                samplerDirtyMask = 0;
            }

            void markBoundDirty()
            {
                cbDirtyMask = 0;
                for (uint32_t i = 0; i < kMetalMaxConstantBufferSlots; ++i)
                {
                    if (cb[i].buffer != nil)
                    {
                        cbDirtyMask |= (1u << i);
                    }
                }
                texDirtyMask = 0;
                for (uint32_t i = 0; i < kMetalMaxTextureSlots; ++i)
                {
                    if (tex[i] != nil)
                    {
                        texDirtyMask |= (1u << i);
                    }
                }
                samplerDirtyMask = 0;
                for (uint32_t i = 0; i < kMetalMaxSamplerSlots; ++i)
                {
                    if (sampler[i] != nil)
                    {
                        samplerDirtyMask |= (1u << i);
                    }
                }
            }
        };

        inline void hashCombine(size_t &seed, size_t val)
        {
            seed ^= val + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
        }

        struct LibraryCacheKey
        {
            const void *devicePtr {nullptr};
            uint64_t    optionsKey {0};
            std::string source;

            bool operator==(const LibraryCacheKey &other) const
            {
                return devicePtr == other.devicePtr
                    && optionsKey == other.optionsKey
                    && source == other.source;
            }
        };

        struct LibraryCacheKeyHash
        {
            size_t operator()(const LibraryCacheKey &k) const
            {
                size_t h = std::hash<const void *>()(k.devicePtr);
                hashCombine(h, std::hash<uint64_t>()(k.optionsKey));
                hashCombine(h, std::hash<std::string>()(k.source));
                return h;
            }
        };

        struct CachedFunctionEntry
        {
            id<MTLFunction> function {nil};
            uint64_t        functionId {0};
        };

        struct CachedLibraryEntry
        {
            id<MTLLibrary> library {nil};
            std::unordered_map<std::string, CachedFunctionEntry> functions;
        };

        struct MetalPSOVertexAttrKey
        {
            uint32_t        index {0};
            MTLVertexFormat format {MTLVertexFormatInvalid};
            uint32_t        offset {0};
            uint32_t        bufferIndex {0};

            bool operator==(const MetalPSOVertexAttrKey &other) const
            {
                return index == other.index
                    && format == other.format
                    && offset == other.offset
                    && bufferIndex == other.bufferIndex;
            }
        };

        struct MetalPSOVertexLayoutKey
        {
            bool                  active {false};
            uint32_t              stride {0};
            MTLVertexStepFunction stepFunction {MTLVertexStepFunctionPerVertex};
            uint32_t              stepRate {1};

            bool operator==(const MetalPSOVertexLayoutKey &other) const
            {
                return active == other.active
                    && stride == other.stride
                    && stepFunction == other.stepFunction
                    && stepRate == other.stepRate;
            }
        };

        struct MetalPSORTBlendKey
        {
            bool              blendEnable {false};
            MTLBlendFactor    srcRGB {MTLBlendFactorOne};
            MTLBlendFactor    dstRGB {MTLBlendFactorZero};
            MTLBlendOperation opRGB {MTLBlendOperationAdd};
            MTLBlendFactor    srcAlpha {MTLBlendFactorOne};
            MTLBlendFactor    dstAlpha {MTLBlendFactorZero};
            MTLBlendOperation opAlpha {MTLBlendOperationAdd};
            MTLColorWriteMask writeMask {MTLColorWriteMaskAll};

            bool operator==(const MetalPSORTBlendKey &other) const
            {
                return blendEnable == other.blendEnable
                    && srcRGB == other.srcRGB
                    && dstRGB == other.dstRGB
                    && opRGB == other.opRGB
                    && srcAlpha == other.srcAlpha
                    && dstAlpha == other.dstAlpha
                    && opAlpha == other.opAlpha
                    && writeMask == other.writeMask;
            }
        };

        struct MetalPSOKey
        {
            uint64_t                vsFuncId {0};
            uint64_t                psFuncId {0};
            uint32_t                colorAttachmentCount {0};
            MTLPixelFormat          colorFormats[T3D_MAX_RENDER_TARGET] {};
            MTLPixelFormat          depthFormat {MTLPixelFormatInvalid};
            MTLPixelFormat          stencilFormat {MTLPixelFormatInvalid};
            uint32_t                sampleCount {1};
            bool                    alphaToCoverageEnable {false};
            bool                    independentBlendEnable {false};
            MetalPSORTBlendKey      rtBlends[T3D_MAX_RENDER_TARGET] {};
            uint32_t                vertexAttrCount {0};
            MetalPSOVertexAttrKey   vertexAttrs[kMetalMaxVertexAttributes] {};
            MetalPSOVertexLayoutKey vertexLayouts[kMetalMaxVertexBufferSlots] {};

            MetalPSOKey()
            {
                for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    colorFormats[i] = MTLPixelFormatInvalid;
                }
            }

            bool operator==(const MetalPSOKey &other) const
            {
                if (vsFuncId != other.vsFuncId
                    || psFuncId != other.psFuncId
                    || colorAttachmentCount != other.colorAttachmentCount
                    || depthFormat != other.depthFormat
                    || stencilFormat != other.stencilFormat
                    || sampleCount != other.sampleCount
                    || alphaToCoverageEnable != other.alphaToCoverageEnable
                    || independentBlendEnable != other.independentBlendEnable
                    || vertexAttrCount != other.vertexAttrCount)
                {
                    return false;
                }

                for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    if (colorFormats[i] != other.colorFormats[i] || !(rtBlends[i] == other.rtBlends[i]))
                    {
                        return false;
                    }
                }

                for (uint32_t i = 0; i < vertexAttrCount; ++i)
                {
                    if (!(vertexAttrs[i] == other.vertexAttrs[i]))
                    {
                        return false;
                    }
                }

                for (uint32_t i = 0; i < kMetalMaxVertexBufferSlots; ++i)
                {
                    if (!(vertexLayouts[i] == other.vertexLayouts[i]))
                    {
                        return false;
                    }
                }

                return true;
            }
        };

        struct MetalPSOKeyHash
        {
            size_t operator()(const MetalPSOKey &k) const
            {
                size_t h = std::hash<uint64_t>()(k.vsFuncId);
                hashCombine(h, std::hash<uint64_t>()(k.psFuncId));
                hashCombine(h, k.colorAttachmentCount);
                hashCombine(h, static_cast<size_t>(k.depthFormat));
                hashCombine(h, static_cast<size_t>(k.stencilFormat));
                hashCombine(h, k.sampleCount);
                hashCombine(h, k.alphaToCoverageEnable ? 1u : 0u);
                hashCombine(h, k.independentBlendEnable ? 1u : 0u);
                hashCombine(h, k.vertexAttrCount);

                for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    hashCombine(h, static_cast<size_t>(k.colorFormats[i]));
                    const auto &b = k.rtBlends[i];
                    hashCombine(h, b.blendEnable ? 1u : 0u);
                    hashCombine(h, static_cast<size_t>(b.srcRGB));
                    hashCombine(h, static_cast<size_t>(b.dstRGB));
                    hashCombine(h, static_cast<size_t>(b.opRGB));
                    hashCombine(h, static_cast<size_t>(b.srcAlpha));
                    hashCombine(h, static_cast<size_t>(b.dstAlpha));
                    hashCombine(h, static_cast<size_t>(b.opAlpha));
                    hashCombine(h, static_cast<size_t>(b.writeMask));
                }

                for (uint32_t i = 0; i < k.vertexAttrCount; ++i)
                {
                    const auto &a = k.vertexAttrs[i];
                    hashCombine(h, a.index);
                    hashCombine(h, static_cast<size_t>(a.format));
                    hashCombine(h, a.offset);
                    hashCombine(h, a.bufferIndex);
                }

                for (uint32_t i = 0; i < kMetalMaxVertexBufferSlots; ++i)
                {
                    const auto &l = k.vertexLayouts[i];
                    hashCombine(h, l.active ? 1u : 0u);
                    hashCombine(h, l.stride);
                    hashCombine(h, static_cast<size_t>(l.stepFunction));
                    hashCombine(h, l.stepRate);
                }

                return h;
            }
        };

        struct MetalPSOEntry
        {
            id<MTLRenderPipelineState> pso {nil};
            id<MTLFunction>            vsKeepAlive {nil};
            id<MTLFunction>            psKeepAlive {nil};
        };

        const char *GetStageName(SHADER_STAGE stage)
        {
            switch (stage)
            {
            case SHADER_STAGE::kVertex:   return "Vertex";
            case SHADER_STAGE::kPixel:    return "Pixel";
            case SHADER_STAGE::kCompute:  return "Compute";
            case SHADER_STAGE::kGeometry: return "Geometry";
            case SHADER_STAGE::kHull:     return "Hull";
            case SHADER_STAGE::kDomain:   return "Domain";
            default:                      return "Unknown";
            }
        }

        bool IsDepthFormat(PixelFormat format)
        {
            return PixelFormatUtil::isDepthFormat(format);
        }

        /// Metal 没有 CheckFormatSupport 类查询接口，按 Metal Feature Set Tables
        /// 中 macOS / Apple GPU 共同支持的能力保守填表
        uint32_t GetMetalFormatSupport(id<MTLDevice> device, PixelFormat format)
        {
            const bool msaa = [device supportsTextureSampleCount:4];
            bool float32Filter = false;
            if (@available(macOS 11.0, iOS 14.0, *))
            {
                float32Filter = [device supports32BitFloatFiltering];
            }

            switch (format)
            {
            case PixelFormat::E_PF_R8_UNORM:
            case PixelFormat::E_PF_R8G8_UNORM:
            case PixelFormat::E_PF_R8G8B8A8:
            case PixelFormat::E_PF_B8G8R8A8:
            case PixelFormat::E_PF_R8G8B8X8:
            case PixelFormat::E_PF_B8G8R8X8:
            case PixelFormat::E_PF_R16_UNORM:
            case PixelFormat::E_PF_R16G16_UNORM:
            case PixelFormat::E_PF_R10G10B10A2_UNORM:
            case PixelFormat::E_PF_R16_FLOAT:
            case PixelFormat::E_PF_R16G16_FLOAT:
            case PixelFormat::E_PF_R16G16B16A16_FLOAT:
            case PixelFormat::E_PF_R11G11B10_FLOAT:
                return kFormatSupportTexture | kFormatSupportLinearFilter | kFormatSupportRenderTarget
                    | kFormatSupportBlend | (msaa ? kFormatSupportMultisample : 0u);
            // sRGB 纹理没有 shaderWrite，本后端也没有 UAV，不报告 UnorderedAccess
            case PixelFormat::E_PF_R8G8B8A8_SRGB:
            case PixelFormat::E_PF_B8G8R8A8_SRGB:
                return kFormatSupportTexture | kFormatSupportLinearFilter | kFormatSupportRenderTarget
                    | kFormatSupportBlend | (msaa ? kFormatSupportMultisample : 0u);
#if TARGET_OS_OSX
            case PixelFormat::E_PF_BC1_UNORM:
            case PixelFormat::E_PF_BC1_SRGB:
            case PixelFormat::E_PF_BC2_UNORM:
            case PixelFormat::E_PF_BC2_SRGB:
            case PixelFormat::E_PF_BC3_UNORM:
            case PixelFormat::E_PF_BC3_SRGB:
            case PixelFormat::E_PF_BC4_UNORM:
            case PixelFormat::E_PF_BC4_SNORM:
            case PixelFormat::E_PF_BC5_UNORM:
            case PixelFormat::E_PF_BC5_SNORM:
            case PixelFormat::E_PF_BC6H_UF16:
            case PixelFormat::E_PF_BC6H_SF16:
            case PixelFormat::E_PF_BC7_UNORM:
            case PixelFormat::E_PF_BC7_SRGB:
                {
                    bool bc = true;
                    if (@available(macOS 11.0, *))
                    {
                        bc = [device supportsBCTextureCompression];
                    }
                    return bc ? (kFormatSupportTexture | kFormatSupportLinearFilter) : kFormatSupportNone;
                }
#endif
            case PixelFormat::E_PF_R32_FLOAT:
            case PixelFormat::E_PF_R32G32_FLOAT:
            case PixelFormat::E_PF_R32G32B32A32_FLOAT:
                return kFormatSupportTexture | kFormatSupportRenderTarget | kFormatSupportBlend
                    | (float32Filter ? kFormatSupportLinearFilter : 0u);
            case PixelFormat::E_PF_R8G8B8A8_UINT:
            case PixelFormat::E_PF_R16G16_UINT:
            case PixelFormat::E_PF_R32_UINT:
                return kFormatSupportTexture | kFormatSupportRenderTarget;
            case PixelFormat::E_PF_D24_UNORM_S8_UINT:
            case PixelFormat::E_PF_D32_FLOAT_S8X24_UINT:
            case PixelFormat::E_PF_D32_FLOAT:
            case PixelFormat::E_PF_D16_UNORM:
                return kFormatSupportTexture | kFormatSupportDepthStencil | (msaa ? kFormatSupportMultisample : 0u);
            default:
                // PALETTE8 / 16 位打包 / 24 位 RGB 没有对应的 MTLPixelFormat
                return kFormatSupportNone;
            }
        }

        bool HasStencil(MTLPixelFormat format)
        {
            return format == MTLPixelFormatDepth32Float_Stencil8
                || format == MTLPixelFormatDepth24Unorm_Stencil8;
        }

        uint32_t ClampSampleCount(id<MTLDevice> device, uint32_t count)
        {
            if (device == nil || count <= 1)
            {
                return 1;
            }

            while (count > 1 && ![device supportsTextureSampleCount:count])
            {
                count >>= 1;
            }
            return std::max(1u, count);
        }

        MetalPixelBuffer2D *GetMetalPB2D(Texture *texture)
        {
            if (texture == nullptr || texture->getPixelBuffer() == nullptr)
            {
                return nullptr;
            }

            return static_cast<MetalPixelBuffer2D *>(
                texture->getPixelBuffer()->getRHIResource().get());
        }

        id<MTLTexture> GetNativeTexture(Texture *texture)
        {
            MetalPixelBuffer2D *pb = GetMetalPB2D(texture);
            if (pb == nullptr || pb->getNativeObject() == nullptr)
            {
                return nil;
            }
            return (__bridge id<MTLTexture>)pb->getNativeObject();
        }

        id<MTLTexture> GetBlitSourceTexture(Texture *texture)
        {
            MetalPixelBuffer2D *pb = GetMetalPB2D(texture);
            if (pb == nullptr)
            {
                return nil;
            }
            if (pb->getResolveNative() != nullptr)
            {
                return (__bridge id<MTLTexture>)pb->getResolveNative();
            }
            return GetNativeTexture(texture);
        }
    }

    struct MetalContext::Impl
    {
        id<MTLDevice>               device {nil};
        id<MTLCommandQueue>         queue {nil};
        id<MTLCommandBuffer>        cmd {nil};
        id<MTLRenderCommandEncoder> encoder {nil};
        id<MTLTexture>              windowDepthTex {nil};
        id<MTLTexture>              currentColors[T3D_MAX_RENDER_TARGET] {nil};
        id<MTLTexture>              currentResolves[T3D_MAX_RENDER_TARGET] {nil};
        uint32_t                    currentColorCount {0};
        id<MTLTexture>              currentDepth {nil};
        id<MTLDepthStencilState>    defaultDSS {nil};

        MetalWindowPtr              window;
        RenderTarget               *currentRT {nullptr};
        MetalBlendStatePtr          blendState;
        MetalRasterizerStatePtr     rasterState;
        MetalDepthStencilStatePtr   depthState;
        MetalVertexDeclarationPtr   vertexDecl;
        MetalVertexShaderPtr        vs;
        MetalPixelShaderPtr         ps;
        MetalIndexBufferPtr         ib;

        VBSlot                      vb[kMetalMaxVertexBufferSlots];
        uint32_t                    vbDirtyMask {0};
        StageBindings               vsBindings;
        StageBindings               psBindings;

        PrimitiveType               primitive {PrimitiveType::kTriangleList};
        Viewport                    viewport {};
        MTLScissorRect              scissor {};
        bool                        hasScissor {false};
        /// setBlendConstant 设置的混合常量，每个新 encoder 都要重新设置
        float                       blendConstant[4] {0.0f, 0.0f, 0.0f, 0.0f};

        MTLClearColor               clearColors[T3D_MAX_RENDER_TARGET] {};
        double                      clearDepth {1.0};
        uint32_t                    clearStencil {0};
        bool                        pendingColorClears[T3D_MAX_RENDER_TARGET] {};
        bool                        pendingDepthClear {false};
        bool                        pendingStencilClear {false};

        MTLPixelFormat              colorFormats[T3D_MAX_RENDER_TARGET] {};
        uint32_t                    activeColorAttachmentCount {0};
        MTLPixelFormat              depthFormat {MTLPixelFormatInvalid};
        MTLPixelFormat              stencilFormat {MTLPixelFormatInvalid};
        uint32_t                    activeSampleCount {1};

        bool hasPendingColorClear() const
        {
            for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
            {
                if (pendingColorClears[i])
                    return true;
            }
            return false;
        }

        void clearPendingColorFlags()
        {
            for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
            {
                pendingColorClears[i] = false;
            }
        }

        void markBoundVBDirty()
        {
            vbDirtyMask = 0;
            for (uint32_t i = 0; i < kMetalMaxVertexBufferSlots; ++i)
            {
                if (vb[i].buffer != nil)
                {
                    vbDirtyMask |= (1u << i);
                }
            }
        }

        id<MTLBuffer> createMTLBuffer(size_t size, const void *data)
        {
            if (device == nil || size == 0)
            {
                return nil;
            }

            id<MTLBuffer> buffer = [device newBufferWithLength:size
                options:MTLResourceStorageModeShared];
            if (buffer == nil)
            {
                return nil;
            }

            if (data != nullptr)
            {
                memcpy([buffer contents], data, size);
            }

            return buffer;
        }

        id<MTLFunction> compileMSLFunction(ShaderVariant *shader, MTLFunctionType expectedType,
            uint64_t *outFunctionId, TResult *outError)
        {
            if (outFunctionId != nullptr)
            {
                *outFunctionId = 0;
            }
            if (outError != nullptr)
            {
                *outError = T3D_OK;
            }

            if (shader == nullptr || device == nil)
            {
                if (outError != nullptr)
                {
                    *outError = T3D_ERR_INVALID_POINTER;
                }
                return nil;
            }

            const SHADER_STAGE stage = shader->getShaderStage();
            if (stage == SHADER_STAGE::kHull
                || stage == SHADER_STAGE::kDomain
                || stage == SHADER_STAGE::kGeometry)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "compileMSLFunction: shader stage %s is not supported on Metal !",
                    GetStageName(stage));
                if (outError != nullptr)
                {
                    *outError = T3D_ERR_NOT_IMPLEMENT;
                }
                return nil;
            }

            size_t length = 0;
            const char *code = shader->getBytesCode(length);
            if (code == nullptr || length == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "compileMSLFunction(%s): shader source is empty !", GetStageName(stage));
                if (outError != nullptr)
                {
                    *outError = T3D_ERR_METAL_SHADER;
                }
                return nil;
            }

            NSString *src = [[NSString alloc] initWithBytes:code length:length
                encoding:NSUTF8StringEncoding];
            if (src == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "compileMSLFunction(%s): failed to decode MSL source as UTF-8 (len=%zu) !",
                    GetStageName(stage), length);
                if (outError != nullptr)
                {
                    *outError = T3D_ERR_METAL_SHADER;
                }
                return nil;
            }

            LibraryCacheKey libKey;
            libKey.devicePtr = (__bridge const void *)device;
            libKey.optionsKey = 0;
            libKey.source.assign(code, length);

            auto libIt = libraryCache.find(libKey);
            if (libIt == libraryCache.end())
            {
                NSError *error = nil;
                id<MTLLibrary> library = [device newLibraryWithSource:src options:nil error:&error];
                if (library == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "compileMSLFunction(%s): newLibraryWithSource failed: %s",
                        GetStageName(stage),
                        error != nil ? [[error localizedDescription] UTF8String] : "unknown");
                    if (outError != nullptr)
                    {
                        *outError = T3D_ERR_METAL_SHADER;
                    }
                    return nil;
                }
                CachedLibraryEntry entry;
                entry.library = library;
                auto inserted = libraryCache.emplace(std::move(libKey), std::move(entry));
                libIt = inserted.first;
                diagnostics.libraryCacheMisses++;
            }
            else
            {
                diagnostics.libraryCacheHits++;
            }

            static const char *kVertexNames[] = { "main0", "main", "vertex_main", "vs_main", nullptr };
            static const char *kFragmentNames[] = { "main0", "main", "fragment_main", "ps_main", nullptr };
            static const char *kKernelNames[] = { "main0", "main", "compute_main", "cs_main", nullptr };

            const char **candidates = nullptr;
            switch (expectedType)
            {
            case MTLFunctionTypeVertex:
                candidates = kVertexNames;
                break;
            case MTLFunctionTypeFragment:
                candidates = kFragmentNames;
                break;
            case MTLFunctionTypeKernel:
                candidates = kKernelNames;
                break;
            default:
                if (outError != nullptr)
                {
                    *outError = T3D_ERR_NOT_IMPLEMENT;
                }
                return nil;
            }

            CachedLibraryEntry &libEntry = libIt->second;
            for (int i = 0; candidates[i] != nullptr; ++i)
            {
                const std::string funcKey = std::to_string(static_cast<uint32_t>(expectedType))
                    + ":" + candidates[i];
                auto fnIt = libEntry.functions.find(funcKey);
                if (fnIt != libEntry.functions.end())
                {
                    if (outFunctionId != nullptr)
                    {
                        *outFunctionId = fnIt->second.functionId;
                    }
                    return fnIt->second.function;
                }

                NSString *nsName = [NSString stringWithUTF8String:candidates[i]];
                id<MTLFunction> fn = [libEntry.library newFunctionWithName:nsName];
                if (fn == nil)
                {
                    continue;
                }

                if (fn.functionType != expectedType)
                {
                    T3D_LOG_WARNING(LOG_TAG_METALRENDERER,
                        "compileMSLFunction(%s): candidate entry '%s' has mismatched MTLFunctionType %lu (expected %lu), skipping",
                        GetStageName(stage), candidates[i],
                        (unsigned long)fn.functionType, (unsigned long)expectedType);
                    continue;
                }

                CachedFunctionEntry fnEntry;
                fnEntry.function = fn;
                fnEntry.functionId = ++nextFunctionId;
                libEntry.functions.emplace(funcKey, fnEntry);
                if (outFunctionId != nullptr)
                {
                    *outFunctionId = fnEntry.functionId;
                }
                return fn;
            }

            NSArray<NSString *> *available = [libEntry.library functionNames];
            std::string availStr;
            for (NSString *n in available)
            {
                if (!availStr.empty())
                {
                    availStr += ", ";
                }
                availStr += [n UTF8String];
            }
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "compileMSLFunction(%s): no matching entry function found (expected type=%lu; available=[%s]) !",
                GetStageName(stage), (unsigned long)expectedType, availStr.c_str());
            if (outError != nullptr)
            {
                *outError = T3D_ERR_METAL_SHADER;
            }
            return nil;
        }

        std::unordered_map<LibraryCacheKey, CachedLibraryEntry, LibraryCacheKeyHash> libraryCache;
        uint64_t                    nextFunctionId {0};
        std::unordered_map<MetalPSOKey, MetalPSOEntry, MetalPSOKeyHash> psoCache;
        MetalDiagnostics            diagnostics {};

        /// 调试分组压在哪：编码器存在时压在编码器上，否则压在命令缓冲上。
        /// 编码器上的分组必须在 endEncoding 前弹完，弹完后 encoderGen 置 0 表示已关闭
        struct DebugGroupEntry
        {
            bool        onEncoder {false};
            uint64_t    encoderGen {0};
        };
        std::vector<DebugGroupEntry> debugGroups;
        /// 每创建一个渲染编码器加一，用来分辨分组属于哪个编码器
        uint64_t                    encoderGen {0};
        /// 编码器打开期间结束的命令缓冲分组，编码器结束后再弹
        uint32_t                    deferredCmdPops {0};

        /// 保护异步 addCompletedHandler 回调与析构之间的生命周期安全
        struct CallbackGuard
        {
            std::mutex mutex;
            bool alive {true};
        };
        std::shared_ptr<CallbackGuard> callbackGuard {std::make_shared<CallbackGuard>()};
    };

    //--------------------------------------------------------------------------

    MetalContextPtr MetalContext::create()
    {
        MetalContextPtr context = T3D_NEW MetalContext();
        if (context != nullptr && T3D_FAILED(context->init()))
        {
            context = nullptr;
        }
        return context;
    }

    //--------------------------------------------------------------------------

    MetalContext::MetalContext()
        : mImpl(new Impl())
    {
    }

    //--------------------------------------------------------------------------

    MetalContext::~MetalContext()
    {
        if (mImpl != nullptr)
        {
            if (mImpl->callbackGuard != nullptr)
            {
                std::lock_guard<std::mutex> lock(mImpl->callbackGuard->mutex);
                mImpl->callbackGuard->alive = false;
            }
            mImpl->encoder = nil;
            mImpl->cmd = nil;
            mImpl->psoCache.clear();
            mImpl->libraryCache.clear();
            delete mImpl;
            mImpl = nullptr;
        }
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::init()
    {
        TResult ret = T3D_OK;

        do
        {
            mImpl->device = MTLCreateSystemDefaultDevice();
            if (mImpl->device == nil)
            {
                ret = T3D_ERR_METAL_DEVICE;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "MTLCreateSystemDefaultDevice failed !");
                break;
            }

            mImpl->queue = [mImpl->device newCommandQueue];
            if (mImpl->queue == nil)
            {
                ret = T3D_ERR_METAL_DEVICE;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLCommandQueue !");
                break;
            }

            MTLDepthStencilDescriptor *dssDesc = [[MTLDepthStencilDescriptor alloc] init];
            dssDesc.depthCompareFunction = MTLCompareFunctionAlways;
            dssDesc.depthWriteEnabled = NO;
            mImpl->defaultDSS = [mImpl->device newDepthStencilStateWithDescriptor:dssDesc];

            collectInformation();
            fillCapabilities();
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    void MetalContext::fillCapabilities()
    {
        // 实例化与 per-instance step function 是 Metal 核心功能
        mCapabilities.supportsInstancing = true;
        mCapabilities.supportsBaseInstance = true;

        // compute / UAV / indirect 链路尚未接入，保持 false 走上层降级路径
        mCapabilities.supportsCompute = false;
        mCapabilities.supportsUnorderedAccess = false;
        mCapabilities.supportsStructuredBuffer = false;
        mCapabilities.supportsIndirectDraw = false;
        mCapabilities.supportsIndirectDispatch = false;
        mCapabilities.supportsAppendConsumeBuffer = false;

        for (uint32_t i = 0; i < kPixelFormatCount; ++i)
        {
            mCapabilities.formatSupport[i] = GetMetalFormatSupport(mImpl->device, static_cast<PixelFormat>(i));
        }
        mCapabilities.logFormatSupport(LOG_TAG_METALRENDERER);

        // GPU 查询（MTLCounterSampleBuffer / visibility result buffer）尚未接入
        mCapabilities.supportsOcclusionQuery = false;
        mCapabilities.supportsBinaryOcclusionQuery = false;
        mCapabilities.supportsTimestampQuery = false;
        mCapabilities.supportsPipelineStatisticsQuery = false;
        mCapabilities.supportsPredication = false;
        mCapabilities.supportsDebugAnnotations = true;
        // Source1Color 等双源因子在引擎支持的 macOS 10.12 / iOS 11 以上都可用
        mCapabilities.supportsDualSourceBlend = true;
        mCapabilities.supportsConstantBufferOffset = true;
        mCapabilities.supportsConstantBufferNoOverwrite = true;
        mCapabilities.constantBufferOffsetAlignment = 256u;
        mCapabilities.supportsDeviceLostDetection = true;
        // Metal MTLSamplerDescriptor 不支持硬件 Min / Max 归约采样模式
        mCapabilities.supportsSamplerMinMax = false;
        // Metal 原生使用 [0, 1] 裁剪空间深度，直接支持 Reversed-Z
        mClipDepthZeroToOne = true;
        mCapabilities.supportsReversedZ = true;
    }

    //--------------------------------------------------------------------------

    void *MetalContext::getNativeDevice() const
    {
        return (mImpl != nullptr) ? (__bridge void *)mImpl->device : nullptr;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::collectInformation()
    {
        if (mImpl != nullptr && mImpl->device != nil)
        {
            T3D_LOG_INFO(LOG_TAG_METALRENDERER, "Metal device: %s",
                [[mImpl->device name] UTF8String]);
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setViewProjectionTransform(const Matrix4 &viewMat, const Matrix4 &projMat, bool projDepthZeroToOne)
    {
        static Matrix4 conversionMat(
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.5f, 0.5f,
            0.0f, 0.0f, 0.0f, 1.0f);

        mViewMatrix = viewMat;
        mProjMatrix = projDepthZeroToOne ? projMat : (conversionMat * projMat);
        mProjViewMatrix = mProjMatrix * mViewMatrix;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIRenderTargetPtr MetalContext::createRenderWindow(RenderWindow *renderWindow)
    {
        MetalWindowPtr window = MetalWindow::create(renderWindow, getNativeDevice());
        if (window != nullptr)
        {
            mImpl->window = window;
        }
        return window;
    }

    //--------------------------------------------------------------------------

    void MetalContext::endEncoder()
    {
        if (mImpl != nullptr && mImpl->encoder != nil)
        {
            for (auto itr = mImpl->debugGroups.rbegin(); itr != mImpl->debugGroups.rend(); ++itr)
            {
                if (itr->onEncoder && itr->encoderGen == mImpl->encoderGen)
                {
                    [mImpl->encoder popDebugGroup];
                    itr->encoderGen = 0;
                }
            }
            [mImpl->encoder endEncoding];
            mImpl->encoder = nil;

            for (; mImpl->deferredCmdPops > 0; --mImpl->deferredCmdPops)
            {
                [mImpl->cmd popDebugGroup];
            }
        }
    }

    //--------------------------------------------------------------------------

    void MetalContext::getCurrentTargetSize(uint32_t &width, uint32_t &height) const
    {
        width = 0;
        height = 0;

        if (mImpl->currentColorCount > 0 && mImpl->currentColors[0] != nil)
        {
            width = (uint32_t)mImpl->currentColors[0].width;
            height = (uint32_t)mImpl->currentColors[0].height;
            return;
        }

        if (mImpl->currentDepth != nil)
        {
            width = (uint32_t)mImpl->currentDepth.width;
            height = (uint32_t)mImpl->currentDepth.height;
            return;
        }

        if (mImpl->window != nullptr)
        {
            width = mImpl->window->getWidth();
            height = mImpl->window->getHeight();
        }
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::ensureEncoder()
    {
        if (mImpl->encoder != nil)
        {
            return T3D_OK;
        }

        if (mImpl->cmd == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        id<MTLTexture> colorTexs[T3D_MAX_RENDER_TARGET] {nil};
        id<MTLTexture> resolveTexs[T3D_MAX_RENDER_TARGET] {nil};
        uint32_t colorCount = mImpl->currentColorCount;
        for (uint32_t i = 0; i < colorCount && i < T3D_MAX_RENDER_TARGET; ++i)
        {
            colorTexs[i] = mImpl->currentColors[i];
            resolveTexs[i] = mImpl->currentResolves[i];
        }
        id<MTLTexture> depthTex = mImpl->currentDepth;

        if (colorCount == 0
            && (mImpl->currentRT == nullptr
                || mImpl->currentRT->getType() == RenderTarget::Type::E_RT_WINDOW))
        {
            if (mImpl->window == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            id<CAMetalDrawable> drawable = (__bridge id<CAMetalDrawable>)mImpl->window->getDrawable();
            if (drawable == nil)
            {
                drawable = (__bridge id<CAMetalDrawable>)mImpl->window->acquireDrawable();
            }
            if (drawable == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "nextDrawable returned nil !");
                return T3D_ERR_METAL_DRAWABLE;
            }
            colorTexs[0] = drawable.texture;
            colorCount = 1;
        }

        bool hasAnyColor = false;
        for (uint32_t i = 0; i < colorCount && i < T3D_MAX_RENDER_TARGET; ++i)
        {
            if (colorTexs[i] != nil)
            {
                hasAnyColor = true;
                break;
            }
        }
        if (!hasAnyColor && depthTex == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (depthTex == nil && mImpl->window != nullptr && mImpl->currentRT != nullptr
            && mImpl->currentRT->getType() == RenderTarget::Type::E_RT_WINDOW
            && colorTexs[0] != nil)
        {
            const uint32_t w = (uint32_t)colorTexs[0].width;
            const uint32_t h = (uint32_t)colorTexs[0].height;
            if (mImpl->windowDepthTex == nil
                || mImpl->windowDepthTex.width != w
                || mImpl->windowDepthTex.height != h)
            {
                MTLTextureDescriptor *depthDesc = [MTLTextureDescriptor
                    texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
                    width:w height:h mipmapped:NO];
                depthDesc.storageMode = MTLStorageModePrivate;
                depthDesc.usage = MTLTextureUsageRenderTarget;
                mImpl->windowDepthTex = [mImpl->device newTextureWithDescriptor:depthDesc];
            }
            depthTex = mImpl->windowDepthTex;
        }

        // 校验所有有效颜色和深度附件的 sampleCount 一致性
        uint32_t detectedSampleCount = 0;
        for (uint32_t i = 0; i < colorCount && i < T3D_MAX_RENDER_TARGET; ++i)
        {
            if (colorTexs[i] == nil)
            {
                continue;
            }
            const uint32_t sc = std::max<uint32_t>(1u, static_cast<uint32_t>(colorTexs[i].sampleCount));
            if (detectedSampleCount == 0)
            {
                detectedSampleCount = sc;
            }
            else if (detectedSampleCount != sc)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "ensureEncoder: color attachment %u sampleCount (%u) mismatches (%u) !",
                    i, sc, detectedSampleCount);
                return T3D_ERR_INVALID_PARAM;
            }
        }
        if (depthTex != nil)
        {
            const uint32_t sc = std::max<uint32_t>(1u, static_cast<uint32_t>(depthTex.sampleCount));
            if (detectedSampleCount == 0)
            {
                detectedSampleCount = sc;
            }
            else if (detectedSampleCount != sc)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "ensureEncoder: depth attachment sampleCount (%u) mismatches color attachments (%u) !",
                    sc, detectedSampleCount);
                return T3D_ERR_INVALID_PARAM;
            }
        }
        mImpl->activeSampleCount = (detectedSampleCount > 0) ? detectedSampleCount : 1u;

        MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
        mImpl->activeColorAttachmentCount = colorCount;
        for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
        {
            mImpl->colorFormats[i] = MTLPixelFormatInvalid;
        }
        for (uint32_t i = 0; i < colorCount && i < T3D_MAX_RENDER_TARGET; ++i)
        {
            if (colorTexs[i] == nil)
                continue;
            pass.colorAttachments[i].texture = colorTexs[i];
            pass.colorAttachments[i].loadAction = mImpl->pendingColorClears[i]
                ? MTLLoadActionClear : MTLLoadActionLoad;
            pass.colorAttachments[i].clearColor = mImpl->clearColors[i];
            if (resolveTexs[i] != nil && colorTexs[i].sampleCount > 1)
            {
                pass.colorAttachments[i].storeAction = MTLStoreActionMultisampleResolve;
                pass.colorAttachments[i].resolveTexture = resolveTexs[i];
            }
            else
            {
                pass.colorAttachments[i].storeAction = MTLStoreActionStore;
            }
            mImpl->colorFormats[i] = colorTexs[i].pixelFormat;
        }

        if (depthTex != nil)
        {
            pass.depthAttachment.texture = depthTex;
            pass.depthAttachment.loadAction = mImpl->pendingDepthClear
                ? MTLLoadActionClear : MTLLoadActionLoad;
            pass.depthAttachment.storeAction = MTLStoreActionDontCare;
            pass.depthAttachment.clearDepth = mImpl->clearDepth;
            mImpl->depthFormat = depthTex.pixelFormat;

            if (HasStencil(depthTex.pixelFormat))
            {
                pass.stencilAttachment.texture = depthTex;
                pass.stencilAttachment.loadAction = mImpl->pendingStencilClear
                    ? MTLLoadActionClear : MTLLoadActionLoad;
                pass.stencilAttachment.storeAction = MTLStoreActionDontCare;
                pass.stencilAttachment.clearStencil = mImpl->clearStencil;
                mImpl->stencilFormat = depthTex.pixelFormat;
            }
            else
            {
                mImpl->stencilFormat = MTLPixelFormatInvalid;
            }
        }
        else
        {
            mImpl->depthFormat = MTLPixelFormatInvalid;
            mImpl->stencilFormat = MTLPixelFormatInvalid;
        }

        mImpl->clearPendingColorFlags();
        mImpl->pendingDepthClear = false;
        mImpl->pendingStencilClear = false;

        mImpl->encoder = [mImpl->cmd renderCommandEncoderWithDescriptor:pass];
        if (mImpl->encoder == nil)
        {
            return T3D_ERR_METAL_DEVICE;
        }
        mImpl->encoderGen++;
        mImpl->diagnostics.encoderCreations++;

        // 新 encoder 创建时将所有当前已绑定的有效槽标脏，供绘制前统一重放
        mImpl->markBoundVBDirty();
        mImpl->vsBindings.markBoundDirty();
        mImpl->psBindings.markBoundDirty();

        applyEncoderState();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void MetalContext::applyEncoderState()
    {
        if (mImpl->encoder == nil)
        {
            return;
        }

        uint32_t w = 0;
        uint32_t h = 0;
        getCurrentTargetSize(w, h);
        if (w == 0 || h == 0)
        {
            return;
        }

        MTLViewport vp;
        vp.originX = mImpl->viewport.Left * (double)w;
        vp.originY = mImpl->viewport.Top * (double)h;
        vp.width = std::max<double>(1.0, mImpl->viewport.Width * (double)w);
        vp.height = std::max<double>(1.0, mImpl->viewport.Height * (double)h);
        vp.znear = mImpl->viewport.MinDepth;
        vp.zfar = mImpl->viewport.MaxDepth;
        [mImpl->encoder setViewport:vp];

        if (mImpl->hasScissor)
        {
            [mImpl->encoder setScissorRect:mImpl->scissor];
        }

        if (mImpl->rasterState != nullptr)
        {
            const RasterizerDesc &rd = mImpl->rasterState->getDesc();
            [mImpl->encoder setCullMode:MetalMapCull(rd.CullMode)];
            [mImpl->encoder setFrontFacingWinding:MetalMapWinding(rd.FrontAnticlockwise)];
            [mImpl->encoder setTriangleFillMode:MetalMapFill(rd.FillMode)];
            [mImpl->encoder setDepthBias:rd.DepthBias slopeScale:rd.SlopeScaledDepthBias clamp:rd.DepthBiasClamp];
        }

        id<MTLDepthStencilState> dss = mImpl->defaultDSS;
        uint32_t stencilRef = 0;
        if (mImpl->depthState != nullptr && mImpl->depthState->getNativeObject() != nullptr)
        {
            dss = (__bridge id<MTLDepthStencilState>)mImpl->depthState->getNativeObject();
            stencilRef = mImpl->depthState->getStencilRef();
        }
        [mImpl->encoder setDepthStencilState:dss];
        [mImpl->encoder setStencilReferenceValue:stencilRef];
        [mImpl->encoder setBlendColorRed:mImpl->blendConstant[0] green:mImpl->blendConstant[1]
            blue:mImpl->blendConstant[2] alpha:mImpl->blendConstant[3]];
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::validateDrawPreconditions(bool indexed) const
    {
        if (mImpl == nullptr || mImpl->cmd == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (mImpl->vs == nullptr || mImpl->vs->getNativeObject() == nullptr
            || mImpl->ps == nullptr || mImpl->ps->getNativeObject() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "draw rejected: vertex or pixel shader is not bound !");
            return T3D_ERR_INVALID_POINTER;
        }

        if (indexed && (mImpl->ib == nullptr || mImpl->ib->getNativeObject() == nullptr))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "draw rejected: index buffer is not bound !");
            return T3D_ERR_INVALID_POINTER;
        }

        if (mImpl->vertexDecl != nullptr)
        {
            const VertexAttributes &attrs = mImpl->vertexDecl->getAttributes();
            if (attrs.size() > kMetalMaxVertexAttributes)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "draw rejected: vertex attribute count %zu exceeds limit %u !",
                    attrs.size(), kMetalMaxVertexAttributes);
                return T3D_ERR_INVALID_PARAM;
            }
            for (const VertexAttribute &a : attrs)
            {
                const uint32_t slot = a.getSlot();
                if (slot >= kMetalMaxVertexBufferSlots)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "draw rejected: vertex attribute slot %u exceeds limit %u !",
                        slot, kMetalMaxVertexBufferSlots);
                    return T3D_ERR_OUT_OF_BOUND;
                }
                if (mImpl->vb[slot].buffer == nil)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "draw rejected: vertex declaration requires VB slot %u, which is unbound !", slot);
                    return T3D_ERR_INVALID_POINTER;
                }
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::flushGraphicsBindings()
    {
        if (mImpl == nullptr || mImpl->encoder == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        id<MTLRenderCommandEncoder> enc = mImpl->encoder;

        // 顶点缓冲统一映射至 Metal buffer 23..30
        if (mImpl->vbDirtyMask != 0)
        {
            for (uint32_t slot = 0; slot < kMetalMaxVertexBufferSlots; ++slot)
            {
                const uint32_t bit = (1u << slot);
                if ((mImpl->vbDirtyMask & bit) == 0)
                {
                    continue;
                }
                const VBSlot &vbs = mImpl->vb[slot];
                const NSUInteger offset = (vbs.buffer != nil) ? static_cast<NSUInteger>(vbs.offset) : 0;
                [enc setVertexBuffer:vbs.buffer offset:offset atIndex:(kMetalVertexBufferIndexBase + slot)];
                mImpl->vbDirtyMask &= ~bit;
            }
        }

        // VS 常量缓冲 / 纹理 / 采样器（CB 占 0..22）
        if (mImpl->vsBindings.cbDirtyMask != 0)
        {
            for (uint32_t i = 0; i < kMetalMaxConstantBufferSlots; ++i)
            {
                const uint32_t bit = (1u << i);
                if ((mImpl->vsBindings.cbDirtyMask & bit) == 0)
                {
                    continue;
                }
                const CBSlot &cbs = mImpl->vsBindings.cb[i];
                const NSUInteger offset = (cbs.buffer != nil) ? static_cast<NSUInteger>(cbs.offset) : 0;
                [enc setVertexBuffer:cbs.buffer offset:offset atIndex:i];
                mImpl->vsBindings.cbDirtyMask &= ~bit;
            }
        }
        if (mImpl->vsBindings.texDirtyMask != 0)
        {
            for (uint32_t i = 0; i < kMetalMaxTextureSlots; ++i)
            {
                const uint32_t bit = (1u << i);
                if ((mImpl->vsBindings.texDirtyMask & bit) == 0)
                {
                    continue;
                }
                [enc setVertexTexture:mImpl->vsBindings.tex[i] atIndex:i];
                mImpl->vsBindings.texDirtyMask &= ~bit;
            }
        }
        if (mImpl->vsBindings.samplerDirtyMask != 0)
        {
            for (uint32_t i = 0; i < kMetalMaxSamplerSlots; ++i)
            {
                const uint32_t bit = (1u << i);
                if ((mImpl->vsBindings.samplerDirtyMask & bit) == 0)
                {
                    continue;
                }
                [enc setVertexSamplerState:mImpl->vsBindings.sampler[i] atIndex:i];
                mImpl->vsBindings.samplerDirtyMask &= ~bit;
            }
        }

        // PS 常量缓冲 / 纹理 / 采样器（CB 占 0..22）
        if (mImpl->psBindings.cbDirtyMask != 0)
        {
            for (uint32_t i = 0; i < kMetalMaxConstantBufferSlots; ++i)
            {
                const uint32_t bit = (1u << i);
                if ((mImpl->psBindings.cbDirtyMask & bit) == 0)
                {
                    continue;
                }
                const CBSlot &cbs = mImpl->psBindings.cb[i];
                const NSUInteger offset = (cbs.buffer != nil) ? static_cast<NSUInteger>(cbs.offset) : 0;
                [enc setFragmentBuffer:cbs.buffer offset:offset atIndex:i];
                mImpl->psBindings.cbDirtyMask &= ~bit;
            }
        }
        if (mImpl->psBindings.texDirtyMask != 0)
        {
            for (uint32_t i = 0; i < kMetalMaxTextureSlots; ++i)
            {
                const uint32_t bit = (1u << i);
                if ((mImpl->psBindings.texDirtyMask & bit) == 0)
                {
                    continue;
                }
                [enc setFragmentTexture:mImpl->psBindings.tex[i] atIndex:i];
                mImpl->psBindings.texDirtyMask &= ~bit;
            }
        }
        if (mImpl->psBindings.samplerDirtyMask != 0)
        {
            for (uint32_t i = 0; i < kMetalMaxSamplerSlots; ++i)
            {
                const uint32_t bit = (1u << i);
                if ((mImpl->psBindings.samplerDirtyMask & bit) == 0)
                {
                    continue;
                }
                [enc setFragmentSamplerState:mImpl->psBindings.sampler[i] atIndex:i];
                mImpl->psBindings.samplerDirtyMask &= ~bit;
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::bindCurrentPipeline()
    {
        if (mImpl->vs == nullptr || mImpl->vs->getNativeObject() == nullptr
            || mImpl->ps == nullptr || mImpl->ps->getNativeObject() == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        id<MTLFunction> vsFn = (__bridge id<MTLFunction>)mImpl->vs->getNativeObject();
        id<MTLFunction> psFn = (__bridge id<MTLFunction>)mImpl->ps->getNativeObject();
        if (vsFn == nil || psFn == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        // 先构造规范化的 MetalPSOKey，作为缓存键与 MTLRenderPipelineDescriptor 的单一事实来源
        MetalPSOKey key;
        key.vsFuncId = (mImpl->vs->getFunctionId() != 0)
            ? mImpl->vs->getFunctionId()
            : static_cast<uint64_t>(reinterpret_cast<uintptr_t>(mImpl->vs->getNativeObject()));
        key.psFuncId = (mImpl->ps->getFunctionId() != 0)
            ? mImpl->ps->getFunctionId()
            : static_cast<uint64_t>(reinterpret_cast<uintptr_t>(mImpl->ps->getNativeObject()));
        key.colorAttachmentCount = std::min<uint32_t>(mImpl->activeColorAttachmentCount, T3D_MAX_RENDER_TARGET);
        for (uint32_t i = 0; i < key.colorAttachmentCount; ++i)
        {
            key.colorFormats[i] = mImpl->colorFormats[i];
        }
        key.depthFormat = mImpl->depthFormat;
        key.stencilFormat = mImpl->stencilFormat;
        key.sampleCount = std::max<uint32_t>(1u, mImpl->activeSampleCount);

        if (mImpl->blendState != nullptr)
        {
            const BlendDesc &blendDesc = mImpl->blendState->getDesc();
            key.alphaToCoverageEnable = blendDesc.AlphaToCoverageEnable;
            key.independentBlendEnable = blendDesc.IndependentBlendEnable;
            for (uint32_t i = 0; i < key.colorAttachmentCount; ++i)
            {
                if (key.colorFormats[i] == MTLPixelFormatInvalid)
                {
                    continue;
                }
                const BlendDesc::RTBlendDesc &rt = blendDesc.IndependentBlendEnable
                    ? blendDesc.RenderTargetStates[i] : blendDesc.RenderTargetStates[0];
                MetalPSORTBlendKey &dst = key.rtBlends[i];
                dst.blendEnable = rt.BlendEnable;
                dst.writeMask = MetalMapColorWriteMask(rt.ColorMask);
                if (rt.BlendEnable)
                {
                    dst.srcRGB = MetalMapBlendFactor(rt.SrcBlend);
                    dst.dstRGB = MetalMapBlendFactor(rt.DestBlend);
                    dst.opRGB = MetalMapBlendOp(rt.BlendOp);
                    dst.srcAlpha = MetalMapBlendFactor(rt.SrcBlendAlpha);
                    dst.dstAlpha = MetalMapBlendFactor(rt.DstBlendAlpha);
                    dst.opAlpha = MetalMapBlendOp(rt.BlendOpAlpha);
                }
            }
        }

        if (mImpl->vertexDecl != nullptr)
        {
            const VertexAttributes &attrs = mImpl->vertexDecl->getAttributes();
            if (attrs.size() > kMetalMaxVertexAttributes)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "bindCurrentPipeline: vertex attribute count %zu exceeds %u !",
                    attrs.size(), kMetalMaxVertexAttributes);
                return T3D_ERR_INVALID_PARAM;
            }

            uint32_t minStrides[kMetalMaxVertexBufferSlots] = {0};
            bool slotUsed[kMetalMaxVertexBufferSlots] = {false};
            bool slotPerInstance[kMetalMaxVertexBufferSlots] = {false};
            uint32_t slotStepRate[kMetalMaxVertexBufferSlots] = {1};

            for (size_t i = 0; i < attrs.size(); ++i)
            {
                const VertexAttribute &a = attrs[i];
                const MTLVertexFormat fmt = MetalMapVertexFormat(a.getType());
                if (fmt == MTLVertexFormatInvalid)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "bindCurrentPipeline: attribute %zu has invalid vertex format (%d) !",
                        i, static_cast<int>(a.getType()));
                    return T3D_ERR_INVALID_PARAM;
                }

                const uint32_t slot = a.getSlot();
                if (slot >= kMetalMaxVertexBufferSlots)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "bindCurrentPipeline: attribute %zu slot %u exceeds %u !",
                        i, slot, kMetalMaxVertexBufferSlots);
                    return T3D_ERR_OUT_OF_BOUND;
                }

                const uint32_t attrOffset = a.getOffset();
                const uint32_t attrSize = a.getSize();
                if (attrSize == 0 || attrOffset > std::numeric_limits<uint32_t>::max() - attrSize)
                {
                    T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                        "bindCurrentPipeline: attribute %zu invalid offset/size (%u + %u) !",
                        i, attrOffset, attrSize);
                    return T3D_ERR_INVALID_PARAM;
                }

                const uint32_t end = attrOffset + attrSize;
                const bool isPerInst = (a.getInputRate() == VertexAttribute::InputRate::kPerInstance);
                const uint32_t effRate = isPerInst
                    ? ((a.getInstanceStepRate() > 0) ? a.getInstanceStepRate() : 1u)
                    : 1u;

                if (slotUsed[slot])
                {
                    if (slotPerInstance[slot] != isPerInst || slotStepRate[slot] != effRate)
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "bindCurrentPipeline: slot %u has inconsistent input rate or step rate !", slot);
                        return T3D_ERR_INVALID_PARAM;
                    }
                }
                else
                {
                    slotUsed[slot] = true;
                    slotPerInstance[slot] = isPerInst;
                    slotStepRate[slot] = effRate;
                }

                if (end > minStrides[slot])
                {
                    minStrides[slot] = end;
                }

                key.vertexAttrs[i].index = static_cast<uint32_t>(i);
                key.vertexAttrs[i].format = fmt;
                key.vertexAttrs[i].offset = attrOffset;
                key.vertexAttrs[i].bufferIndex = kMetalVertexBufferIndexBase + slot;
            }
            key.vertexAttrCount = static_cast<uint32_t>(attrs.size());

            for (uint32_t slot = 0; slot < kMetalMaxVertexBufferSlots; ++slot)
            {
                if (!slotUsed[slot])
                {
                    continue;
                }

                uint32_t effStride = minStrides[slot];
                if (mImpl->vb[slot].stride > 0)
                {
                    if (mImpl->vb[slot].stride < minStrides[slot])
                    {
                        T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                            "bindCurrentPipeline: VB slot %u stride (%u) is smaller than required attribute extent (%u) !",
                            slot, mImpl->vb[slot].stride, minStrides[slot]);
                        return T3D_ERR_INVALID_PARAM;
                    }
                    effStride = mImpl->vb[slot].stride;
                }

                MetalPSOVertexLayoutKey &layout = key.vertexLayouts[slot];
                layout.active = true;
                layout.stride = effStride;
                layout.stepFunction = slotPerInstance[slot]
                    ? MTLVertexStepFunctionPerInstance
                    : MTLVertexStepFunctionPerVertex;
                layout.stepRate = slotStepRate[slot];
            }
        }

        auto it = mImpl->psoCache.find(key);
        id<MTLRenderPipelineState> pso = nil;
        if (it != mImpl->psoCache.end())
        {
            pso = it->second.pso;
            mImpl->diagnostics.psoCacheHits++;
        }
        else
        {
            MTLRenderPipelineDescriptor *desc = [[MTLRenderPipelineDescriptor alloc] init];
            desc.vertexFunction = vsFn;
            desc.fragmentFunction = psFn;
            desc.rasterSampleCount = key.sampleCount;
            desc.alphaToCoverageEnabled = key.alphaToCoverageEnable ? YES : NO;

            for (uint32_t i = 0; i < key.colorAttachmentCount; ++i)
            {
                if (key.colorFormats[i] == MTLPixelFormatInvalid)
                {
                    continue;
                }
                MTLRenderPipelineColorAttachmentDescriptor *ca = desc.colorAttachments[i];
                ca.pixelFormat = key.colorFormats[i];
                const MetalPSORTBlendKey &b = key.rtBlends[i];
                ca.blendingEnabled = b.blendEnable ? YES : NO;
                ca.sourceRGBBlendFactor = b.srcRGB;
                ca.destinationRGBBlendFactor = b.dstRGB;
                ca.rgbBlendOperation = b.opRGB;
                ca.sourceAlphaBlendFactor = b.srcAlpha;
                ca.destinationAlphaBlendFactor = b.dstAlpha;
                ca.alphaBlendOperation = b.opAlpha;
                ca.writeMask = b.writeMask;
            }

            desc.depthAttachmentPixelFormat = key.depthFormat;
            desc.stencilAttachmentPixelFormat = key.stencilFormat;

            if (key.vertexAttrCount > 0)
            {
                MTLVertexDescriptor *vd = [[MTLVertexDescriptor alloc] init];
                for (uint32_t i = 0; i < key.vertexAttrCount; ++i)
                {
                    const MetalPSOVertexAttrKey &a = key.vertexAttrs[i];
                    vd.attributes[a.index].format = a.format;
                    vd.attributes[a.index].offset = a.offset;
                    vd.attributes[a.index].bufferIndex = a.bufferIndex;
                }
                for (uint32_t slot = 0; slot < kMetalMaxVertexBufferSlots; ++slot)
                {
                    const MetalPSOVertexLayoutKey &l = key.vertexLayouts[slot];
                    if (!l.active)
                    {
                        continue;
                    }
                    const uint32_t metalIndex = kMetalVertexBufferIndexBase + slot;
                    vd.layouts[metalIndex].stride = l.stride;
                    vd.layouts[metalIndex].stepFunction = l.stepFunction;
                    vd.layouts[metalIndex].stepRate = l.stepRate;
                }
                desc.vertexDescriptor = vd;
            }

            NSError *error = nil;
            pso = [mImpl->device newRenderPipelineStateWithDescriptor:desc error:&error];
            if (pso == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "Failed to create PSO (vs=%llu ps=%llu colors=%u depth=%lu stencil=%lu samples=%u attrs=%u): %s",
                    (unsigned long long)key.vsFuncId, (unsigned long long)key.psFuncId,
                    key.colorAttachmentCount, (unsigned long)key.depthFormat,
                    (unsigned long)key.stencilFormat, key.sampleCount, key.vertexAttrCount,
                    error != nil ? [[error localizedDescription] UTF8String] : "unknown");
                return T3D_ERR_METAL_PSO;
            }

            MetalPSOEntry entry;
            entry.pso = pso;
            entry.vsKeepAlive = vsFn;
            entry.psKeepAlive = psFn;
            mImpl->psoCache.emplace(key, std::move(entry));
            mImpl->diagnostics.psoCacheMisses++;
            mImpl->diagnostics.psoCacheSize = mImpl->psoCache.size();
        }

        [mImpl->encoder setRenderPipelineState:pso];
        applyEncoderState();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer2DPtr MetalContext::createRenderTexture(PixelBuffer2D *buffer)
    {
        if (buffer == nullptr || mImpl->device == nil)
        {
            return nullptr;
        }
        MetalPixelBuffer2DPtr metalBuffer = MetalPixelBuffer2D::create();

        const PixelBuffer2DDesc &desc = buffer->getDescriptor();
        const MTLPixelFormat format = MetalMapPixelFormat(desc.format);
        const uint32_t width = std::max(1u, desc.width);
        const uint32_t height = std::max(1u, desc.height);
        const uint32_t samples = ClampSampleCount(mImpl->device, desc.sampleDesc.Count);
        const bool isDepth = IsDepthFormat(desc.format);

        if (!mCapabilities.checkRenderTextureFormat(LOG_TAG_METALRENDERER, "createRenderTexture", desc.format,
            samples, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        if (desc.arraySize > 1 || desc.cubemap || desc.mipmaps > 1)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createRenderTexture : array / cube / multi-mip render textures "
                "are not supported on Metal yet (layers %u, cube %d, mips %u) !", desc.arraySize, desc.cubemap ? 1 : 0, desc.mipmaps);
            return nullptr;
        }

        if (samples != desc.sampleDesc.Count && desc.sampleDesc.Count > 1)
        {
            T3D_LOG_WARNING(LOG_TAG_METALRENDERER,
                "MSAA sample count %u is not supported, clamped to %u",
                desc.sampleDesc.Count, samples);
        }

        MTLTextureDescriptor *td = [[MTLTextureDescriptor alloc] init];
        td.pixelFormat = format;
        td.width = width;
        td.height = height;
        td.mipmapLevelCount = 1;
        td.storageMode = MTLStorageModePrivate;
        td.usage = MTLTextureUsageRenderTarget;
        if (!isDepth || desc.shaderReadable)
        {
            td.usage |= MTLTextureUsageShaderRead;
        }

        if (samples > 1)
        {
            td.textureType = MTLTextureType2DMultisample;
            td.sampleCount = samples;
        }
        else
        {
            td.textureType = MTLTextureType2D;
            td.sampleCount = 1;
        }

        id<MTLTexture> tex = [mImpl->device newTextureWithDescriptor:td];
        if (tex == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "Failed to create render texture %ux%u format=%d samples=%u",
                width, height, (int)desc.format, samples);
            return nullptr;
        }
        metalBuffer->setNativeObject((__bridge void *)tex);

        // MSAA 颜色目标需要 resolve 纹理，才能 blit 到窗口
        if (samples > 1 && !isDepth)
        {
            MTLTextureDescriptor *resolveDesc = [[MTLTextureDescriptor alloc] init];
            resolveDesc.textureType = MTLTextureType2D;
            resolveDesc.pixelFormat = format;
            resolveDesc.width = width;
            resolveDesc.height = height;
            resolveDesc.mipmapLevelCount = 1;
            resolveDesc.sampleCount = 1;
            resolveDesc.storageMode = MTLStorageModePrivate;
            resolveDesc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
            id<MTLTexture> resolveTex = [mImpl->device newTextureWithDescriptor:resolveDesc];
            if (resolveTex == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "Failed to create MSAA resolve texture %ux%u", width, height);
                return nullptr;
            }
            metalBuffer->setResolveNative((__bridge void *)resolveTex);
        }

        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setRenderTarget(RenderTarget *renderTarget)
    {
        // Metal 后端没有实现只读深度（supportsReadOnlyDepthStencil = false），这里统一拒绝
        if (!mCapabilities.checkReadOnlyDepthStencil(LOG_TAG_METALRENDERER, "setRenderTarget", renderTarget))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        endEncoder();

        mImpl->currentRT = renderTarget;
        for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
        {
            mImpl->currentColors[i] = nil;
            mImpl->currentResolves[i] = nil;
        }
        mImpl->currentColorCount = 0;
        mImpl->currentDepth = nil;

        if (renderTarget == nullptr)
        {
            return T3D_OK;
        }

        if (renderTarget->getType() == RenderTarget::Type::E_RT_WINDOW
            && renderTarget->getRenderWindow() != nullptr)
        {
            mImpl->window = static_cast<MetalWindow *>(
                renderTarget->getRenderWindow()->getRHIRenderWindow());
        }
        else if (renderTarget->getNumOfRenderTextures() > 0)
        {
            const uint32_t numRT = std::min<uint32_t>(renderTarget->getNumOfRenderTextures(), T3D_MAX_RENDER_TARGET);
            mImpl->currentColorCount = numRT;
            for (uint32_t i = 0; i < numRT; ++i)
            {
                RenderTexture *color = renderTarget->getRenderTexture(i);
                mImpl->currentColors[i] = GetNativeTexture(color);
                MetalPixelBuffer2D *pb = GetMetalPB2D(color);
                if (pb != nullptr && pb->getResolveNative() != nullptr)
                {
                    mImpl->currentResolves[i] = (__bridge id<MTLTexture>)pb->getResolveNative();
                }
            }
        }

        if (renderTarget->getDepthStencil() != nullptr)
        {
            mImpl->currentDepth = GetNativeTexture(renderTarget->getDepthStencil());
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::resetRenderTarget()
    {
        endEncoder();
        mImpl->currentRT = nullptr;
        for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
        {
            mImpl->currentColors[i] = nil;
            mImpl->currentResolves[i] = nil;
        }
        mImpl->currentColorCount = 0;
        mImpl->currentDepth = nil;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setViewport(const Viewport &viewport)
    {
        mImpl->viewport = viewport;
        if (mImpl->encoder != nil)
        {
            applyEncoderState();
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setScissorRect(int32_t x, int32_t y, uint32_t width, uint32_t height)
    {
        mImpl->scissor.x = (NSUInteger)std::max(0, x);
        mImpl->scissor.y = (NSUInteger)std::max(0, y);
        mImpl->scissor.width = width;
        mImpl->scissor.height = height;
        mImpl->hasScissor = true;
        if (mImpl->encoder != nil)
        {
            [mImpl->encoder setScissorRect:mImpl->scissor];
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::clearColor(const ColorRGBA &color)
    {
        const uint32_t count = (mImpl->currentRT != nullptr)
            ? std::min<uint32_t>(RHICapabilities::getColorOutputCount(mImpl->currentRT), T3D_MAX_RENDER_TARGET)
            : 1u;
        const MTLClearColor mtlColor = MTLClearColorMake(color.red(), color.green(), color.blue(), color.alpha());
        for (uint32_t i = 0; i < count; ++i)
        {
            mImpl->clearColors[i] = mtlColor;
            mImpl->pendingColorClears[i] = true;
        }
        endEncoder();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::clearColor(uint32_t attachmentIndex, const ColorRGBA &color)
    {
        if (mImpl->currentRT == nullptr)
        {
            return T3D_OK;
        }

        const TResult checkRet = RHICapabilities::checkClearColorAttachment(
            LOG_TAG_METALRENDERER, "clearColor", mImpl->currentRT, attachmentIndex);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        mImpl->clearColors[attachmentIndex] = MTLClearColorMake(color.red(), color.green(), color.blue(), color.alpha());
        mImpl->pendingColorClears[attachmentIndex] = true;
        endEncoder();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::clearColor(const ColorArray &colors)
    {
        if (mImpl->currentRT == nullptr || colors.empty())
        {
            return T3D_OK;
        }

        const uint32_t colorCount = static_cast<uint32_t>(colors.size());
        const TResult checkRet = RHICapabilities::checkClearColorArray(
            LOG_TAG_METALRENDERER, "clearColor", mImpl->currentRT, colorCount);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        for (uint32_t i = 0; i < colorCount; ++i)
        {
            const TResult attachRet = RHICapabilities::checkClearColorAttachment(
                LOG_TAG_METALRENDERER, "clearColor", mImpl->currentRT, i);
            if (T3D_FAILED(attachRet))
            {
                return attachRet;
            }
        }

        for (uint32_t i = 0; i < colorCount; ++i)
        {
            mImpl->clearColors[i] = MTLClearColorMake(colors[i].red(), colors[i].green(), colors[i].blue(), colors[i].alpha());
            mImpl->pendingColorClears[i] = true;
        }
        endEncoder();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::clearDepth(Real depth)
    {
        mImpl->clearDepth = depth;
        mImpl->pendingDepthClear = true;
        endEncoder();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::clearDepthStencil(Real depth, uint32_t stencil)
    {
        mImpl->clearDepth = depth;
        mImpl->clearStencil = stencil;
        mImpl->pendingDepthClear = true;
        mImpl->pendingStencilClear = true;
        endEncoder();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::clearStencil(uint32_t stencil)
    {
        mImpl->clearStencil = stencil;
        mImpl->pendingStencilClear = true;
        endEncoder();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIBlendStatePtr MetalContext::createBlendState(BlendState *state)
    {
        if (state != nullptr
            && !mCapabilities.checkBlendDesc(LOG_TAG_METALRENDERER, "createBlendState", state->getStateDesc()))
        {
            return nullptr;
        }

        MetalBlendStatePtr metalState = MetalBlendState::create();
        if (state != nullptr)
        {
            metalState->setDesc(state->getStateDesc());
        }
        return metalState;
    }

    //--------------------------------------------------------------------------

    RHIDepthStencilStatePtr MetalContext::createDepthStencilState(DepthStencilState *state)
    {
        if (state == nullptr || mImpl->device == nil)
        {
            return nullptr;
        }

        const DepthStencilDesc &desc = state->getStateDesc();
        MTLDepthStencilDescriptor *dss = [[MTLDepthStencilDescriptor alloc] init];
        dss.depthCompareFunction = desc.DepthTestEnable
            ? MetalMapCompare(desc.DepthFunc) : MTLCompareFunctionAlways;
        dss.depthWriteEnabled = desc.DepthWriteEnable;

        if (desc.StencilEnable)
        {
            MTLStencilDescriptor *front = [[MTLStencilDescriptor alloc] init];
            front.stencilCompareFunction = MetalMapCompare(desc.FrontFace.StencilFunc);
            front.stencilFailureOperation = MetalMapStencilOp(desc.FrontFace.StencilFailOp);
            front.depthFailureOperation = MetalMapStencilOp(desc.FrontFace.StencilDepthFailOp);
            front.depthStencilPassOperation = MetalMapStencilOp(desc.FrontFace.StencilPassOp);
            front.readMask = desc.StencilReadMask;
            front.writeMask = desc.StencilWriteMask;
            dss.frontFaceStencil = front;

            MTLStencilDescriptor *back = [[MTLStencilDescriptor alloc] init];
            back.stencilCompareFunction = MetalMapCompare(desc.BackFace.StencilFunc);
            back.stencilFailureOperation = MetalMapStencilOp(desc.BackFace.StencilFailOp);
            back.depthFailureOperation = MetalMapStencilOp(desc.BackFace.StencilDepthFailOp);
            back.depthStencilPassOperation = MetalMapStencilOp(desc.BackFace.StencilPassOp);
            back.readMask = desc.StencilReadMask;
            back.writeMask = desc.StencilWriteMask;
            dss.backFaceStencil = back;
        }

        id<MTLDepthStencilState> native = [mImpl->device newDepthStencilStateWithDescriptor:dss];
        if (native == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLDepthStencilState !");
            return nullptr;
        }

        MetalDepthStencilStatePtr metalState = MetalDepthStencilState::create();
        metalState->setNativeObject((__bridge void *)native);
        metalState->setStencilRef(desc.StencilRef);
        return metalState;
    }

    //--------------------------------------------------------------------------

    RHIRasterizerStatePtr MetalContext::createRasterizerState(RasterizerState *state)
    {
        MetalRasterizerStatePtr metalState = MetalRasterizerState::create();
        if (state != nullptr)
        {
            metalState->setDesc(state->getStateDesc());
        }
        return metalState;
    }

    //--------------------------------------------------------------------------

    RHISamplerStatePtr MetalContext::createSamplerState(SamplerState *state)
    {
        if (state == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createSamplerState : sampler state is null !");
            return nullptr;
        }

        const SamplerDesc &desc = state->getStateDesc();
        if (!mCapabilities.checkSamplerDesc(LOG_TAG_METALRENDERER, "createSamplerState", desc))
        {
            return nullptr;
        }

        if (mImpl->device == nil)
        {
            return nullptr;
        }

        MTLSamplerDescriptor *sd = [[MTLSamplerDescriptor alloc] init];
        sd.minFilter = MetalMapFilter(desc.MinFilter);
        sd.magFilter = MetalMapFilter(desc.MagFilter);
        sd.mipFilter = MetalMapMipFilter(desc.MipFilter);
        sd.sAddressMode = MetalMapAddress(desc.AddressU);
        sd.tAddressMode = MetalMapAddress(desc.AddressV);
        sd.rAddressMode = MetalMapAddress(desc.AddressW);
        sd.lodMinClamp = desc.MinLOD;
        sd.lodMaxClamp = desc.MaxLOD;
        sd.maxAnisotropy = std::max(1u, desc.MaxAnisotropy);
        sd.compareFunction = desc.IsComparison ? MetalMapCompare(desc.CompareFunc) : MTLCompareFunctionNever;

        id<MTLSamplerState> native = [mImpl->device newSamplerStateWithDescriptor:sd];
        if (native == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLSamplerState !");
            return nullptr;
        }

        MetalSamplerStatePtr metalState = MetalSamplerState::create();
        metalState->setNativeObject((__bridge void *)native);
        return metalState;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setBlendState(BlendState *state)
    {
        mImpl->blendState = (state != nullptr)
            ? smart_pointer_cast<MetalBlendState>(state->getRHIResource())
            : nullptr;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setBlendConstant(const ColorRGBA &color)
    {
        mImpl->blendConstant[0] = color.red();
        mImpl->blendConstant[1] = color.green();
        mImpl->blendConstant[2] = color.blue();
        mImpl->blendConstant[3] = color.alpha();
        if (mImpl->encoder != nil)
        {
            [mImpl->encoder setBlendColorRed:color.red() green:color.green() blue:color.blue() alpha:color.alpha()];
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setDepthStencilState(DepthStencilState *state)
    {
        mImpl->depthState = (state != nullptr)
            ? smart_pointer_cast<MetalDepthStencilState>(state->getRHIResource())
            : nullptr;
        if (mImpl->encoder != nil)
        {
            applyEncoderState();
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setRasterizerState(RasterizerState *state)
    {
        mImpl->rasterState = (state != nullptr)
            ? smart_pointer_cast<MetalRasterizerState>(state->getRHIResource())
            : nullptr;
        if (mImpl->encoder != nil)
        {
            applyEncoderState();
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIVertexDeclarationPtr MetalContext::createVertexDeclaration(VertexDeclaration *decl)
    {
        MetalVertexDeclarationPtr metalDecl = MetalVertexDeclaration::create();
        if (decl != nullptr)
        {
            metalDecl->setAttributes(decl->getAttributes());
        }
        return metalDecl;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setVertexDeclaration(VertexDeclaration *decl)
    {
        mImpl->vertexDecl = (decl != nullptr)
            ? smart_pointer_cast<MetalVertexDeclaration>(decl->getRHIResource())
            : nullptr;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIVertexBufferPtr MetalContext::createVertexBuffer(VertexBuffer *buffer)
    {
        if (buffer == nullptr)
        {
            return nullptr;
        }

        id<MTLBuffer> native = mImpl->createMTLBuffer(buffer->getBufferSize(), buffer->getBuffer().Data);
        if (native == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLBuffer for vertex buffer !");
            return nullptr;
        }
        MetalVertexBufferPtr metalBuffer = MetalVertexBuffer::create();
        metalBuffer->setNativeObject((__bridge void *)native);
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setVertexBuffers(uint32_t startSlot, const VertexBuffers &buffers,
        const VertexStrides &strides, const VertexOffsets &offsets)
    {
        if (startSlot > kMetalMaxVertexBufferSlots || buffers.size() > kMetalMaxVertexBufferSlots - startSlot)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "setVertexBuffers: slot range [%u, %zu) exceeds max vertex buffer slots (%u) !",
                startSlot, static_cast<size_t>(startSlot) + buffers.size(), kMetalMaxVertexBufferSlots);
            return T3D_ERR_OUT_OF_BOUND;
        }

        // 先全量校验，避免部分槽位修改
        for (size_t i = 0; i < buffers.size(); ++i)
        {
            if (buffers[i] == nullptr)
            {
                continue;
            }
            MetalVertexBufferPtr vb = smart_pointer_cast<MetalVertexBuffer>(buffers[i]->getRHIResource());
            if (vb == nullptr || vb->getNativeObject() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "setVertexBuffers: buffer at slot %u has no valid native MTLBuffer !",
                    startSlot + static_cast<uint32_t>(i));
                return T3D_ERR_INVALID_POINTER;
            }
        }

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            const uint32_t slot = startSlot + static_cast<uint32_t>(i);
            if (buffers[i] == nullptr)
            {
                mImpl->vb[slot] = VBSlot{};
            }
            else
            {
                MetalVertexBufferPtr vb = smart_pointer_cast<MetalVertexBuffer>(buffers[i]->getRHIResource());
                mImpl->vb[slot].buffer = (__bridge id<MTLBuffer>)vb->getNativeObject();
                mImpl->vb[slot].stride = (i < strides.size()) ? strides[i] : 0;
                mImpl->vb[slot].offset = (i < offsets.size()) ? offsets[i] : 0;
            }
            mImpl->vbDirtyMask |= (1u << slot);
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIIndexBufferPtr MetalContext::createIndexBuffer(IndexBuffer *buffer)
    {
        if (buffer == nullptr)
        {
            return nullptr;
        }

        id<MTLBuffer> native = mImpl->createMTLBuffer(buffer->getBufferSize(), buffer->getBuffer().Data);
        if (native == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLBuffer for index buffer !");
            return nullptr;
        }
        MetalIndexBufferPtr metalBuffer = MetalIndexBuffer::create();
        metalBuffer->setNativeObject((__bridge void *)native);
        metalBuffer->setIndexType(buffer->getIndexType());
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setIndexBuffer(IndexBuffer *buffer)
    {
        mImpl->ib = (buffer != nullptr)
            ? smart_pointer_cast<MetalIndexBuffer>(buffer->getRHIResource())
            : nullptr;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIConstantBufferPtr MetalContext::createConstantBuffer(ConstantBuffer *buffer)
    {
        if (buffer == nullptr)
        {
            return nullptr;
        }

        id<MTLBuffer> native = mImpl->createMTLBuffer(buffer->getBufferSize(), buffer->getBuffer().Data);
        if (native == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLBuffer for constant buffer !");
            return nullptr;
        }
        MetalConstantBufferPtr metalBuffer = MetalConstantBuffer::create();
        metalBuffer->setNativeObject((__bridge void *)native);
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    static void uploadTexture2D(id<MTLTexture> tex, const Buffer &buffer, PixelFormat format, uint32_t mipmaps)
    {
        if (tex == nil || buffer.Data == nullptr || buffer.DataSize == 0)
        {
            return;
        }

        if (MetalBytesPerPixel(format) == 0 && !PixelFormatUtil::isCompressed(format))
        {
            return;
        }

        // 压缩格式的 bytesPerRow 是一行 4x4 块的字节数，region 仍按像素给
        const uint32_t mipLevels = std::max<uint32_t>(1, mipmaps);
        size_t offset = 0;
        for (uint32_t level = 0; level < mipLevels && level < tex.mipmapLevelCount; ++level)
        {
            const NSUInteger mipW = std::max<NSUInteger>(1, tex.width >> level);
            const NSUInteger mipH = std::max<NSUInteger>(1, tex.height >> level);
            const NSUInteger bpr = PixelFormatUtil::getRowPitch(format, static_cast<uint32_t>(mipW));
            const size_t levelSize = PixelFormatUtil::getSliceSize(format,
                static_cast<uint32_t>(mipW), static_cast<uint32_t>(mipH));
            if (offset + levelSize > buffer.DataSize)
            {
                break;
            }
            MTLRegion region = MTLRegionMake2D(0, 0, mipW, mipH);
            [tex replaceRegion:region mipmapLevel:level withBytes:(buffer.Data + offset) bytesPerRow:bpr];
            offset += levelSize;
        }
    }

    RHIPixelBuffer1DPtr MetalContext::createPixelBuffer1D(PixelBuffer1D *buffer)
    {
        if (buffer == nullptr || mImpl->device == nil)
        {
            return nullptr;
        }

        const PixelBuffer1DDesc &desc = buffer->getDescriptor();
        MTLTextureDescriptor *td = [MTLTextureDescriptor
            texture2DDescriptorWithPixelFormat:MetalMapPixelFormat(desc.format)
            width:std::max(1u, desc.width) height:1 mipmapped:desc.mipmaps > 1];
        td.textureType = MTLTextureType1D;
        td.usage = MTLTextureUsageShaderRead;
        id<MTLTexture> tex = [mImpl->device newTextureWithDescriptor:td];
        if (tex == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLTexture1D !");
            return nullptr;
        }
        MetalPixelBuffer1DPtr metalBuffer = MetalPixelBuffer1D::create();
        metalBuffer->setNativeObject((__bridge void *)tex);
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer2DPtr MetalContext::createPixelBuffer2D(PixelBuffer2D *buffer)
    {
        if (buffer == nullptr || mImpl->device == nil)
        {
            return nullptr;
        }

        const PixelBuffer2DDesc &desc = buffer->getDescriptor();
        if (!mCapabilities.checkCompressedTextureFormat(LOG_TAG_METALRENDERER, "createPixelBuffer2D", desc.format,
            2, desc.width, desc.height, desc.sampleDesc.Count, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        MTLTextureDescriptor *td = [MTLTextureDescriptor
            texture2DDescriptorWithPixelFormat:MetalMapPixelFormat(desc.format)
            width:std::max(1u, desc.width) height:std::max(1u, desc.height)
            mipmapped:desc.mipmaps > 1];
        td.usage = MTLTextureUsageShaderRead;
        td.storageMode = MTLStorageModeShared;
        if (IsDepthFormat(desc.format))
        {
            td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
            td.storageMode = MTLStorageModePrivate;
        }
        id<MTLTexture> tex = [mImpl->device newTextureWithDescriptor:td];
        if (tex == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLTexture2D !");
            return nullptr;
        }
        if (td.storageMode != MTLStorageModePrivate)
        {
            uploadTexture2D(tex, buffer->getBuffer(), desc.format, desc.mipmaps);
        }
        MetalPixelBuffer2DPtr metalBuffer = MetalPixelBuffer2D::create();
        metalBuffer->setNativeObject((__bridge void *)tex);
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer3DPtr MetalContext::createPixelBuffer3D(PixelBuffer3D *buffer)
    {
        if (buffer == nullptr || mImpl->device == nil)
        {
            return nullptr;
        }

        const PixelBuffer3DDesc &desc = buffer->getDescriptor();
        MTLTextureDescriptor *td = [MTLTextureDescriptor
            texture2DDescriptorWithPixelFormat:MetalMapPixelFormat(desc.format)
            width:std::max(1u, desc.width) height:std::max(1u, desc.height) mipmapped:NO];
        td.textureType = MTLTextureType3D;
        td.depth = std::max(1u, desc.depth);
        td.usage = MTLTextureUsageShaderRead;
        id<MTLTexture> tex = [mImpl->device newTextureWithDescriptor:td];
        if (tex == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLTexture3D !");
            return nullptr;
        }
        MetalPixelBuffer3DPtr metalBuffer = MetalPixelBuffer3D::create();
        metalBuffer->setNativeObject((__bridge void *)tex);
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBufferCubemapPtr MetalContext::createPixelBufferCubemap(PixelBufferCubemap *buffer)
    {
        if (buffer == nullptr || mImpl->device == nil)
        {
            return nullptr;
        }

        const PixelBuffer2DDesc &desc = buffer->getDescriptor();
        if (!mCapabilities.checkCompressedTextureFormat(LOG_TAG_METALRENDERER, "createPixelBufferCubemap", desc.format,
            2, desc.width, desc.height, 1, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        MTLTextureDescriptor *td = [MTLTextureDescriptor
            textureCubeDescriptorWithPixelFormat:MetalMapPixelFormat(desc.format)
            size:std::max(1u, desc.width) mipmapped:desc.mipmaps > 1];
        td.usage = MTLTextureUsageShaderRead;
        id<MTLTexture> tex = [mImpl->device newTextureWithDescriptor:td];
        if (tex == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLTextureCube !");
            return nullptr;
        }
        MetalPixelBufferCubemapPtr metalBuffer = MetalPixelBufferCubemap::create();
        metalBuffer->setNativeObject((__bridge void *)tex);
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    RHIShaderPtr MetalContext::createVertexShader(ShaderVariant *shader)
    {
        if (shader == nullptr || shader->getShaderStage() != SHADER_STAGE::kVertex)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createVertexShader: invalid shader or stage mismatch !");
            return nullptr;
        }
        uint64_t fnId = 0;
        TResult err = T3D_OK;
        id<MTLFunction> fn = mImpl->compileMSLFunction(shader, MTLFunctionTypeVertex, &fnId, &err);
        if (fn == nil)
        {
            return nullptr;
        }
        MetalVertexShaderPtr metalShader = MetalVertexShader::create();
        metalShader->setNativeObject((__bridge void *)fn);
        metalShader->setFunctionId(fnId);
        return metalShader;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setVertexShader(ShaderVariant *shader)
    {
        mImpl->vs = (shader != nullptr)
            ? static_cast<MetalVertexShader *>(shader->getRHIShader())
            : nullptr;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    static TResult stageSetConstantBuffers(StageBindings &bindings, const RHICapabilities &caps,
        const char *funcName, uint32_t startSlot, const ConstantBuffers &buffers,
        const ConstantBufferRanges &ranges)
    {
        if (startSlot > kMetalMaxConstantBufferSlots || buffers.size() > kMetalMaxConstantBufferSlots - startSlot)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: slot range [%u, %zu) exceeds max constant buffer slots (%u) !",
                funcName, startSlot, static_cast<size_t>(startSlot) + buffers.size(),
                kMetalMaxConstantBufferSlots);
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (!caps.checkConstantBufferRanges(LOG_TAG_METALRENDERER, funcName, buffers, ranges, false))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        // 先全量校验再提交，避免部分槽位修改
        for (size_t i = 0; i < buffers.size(); ++i)
        {
            if (buffers[i] == nullptr)
            {
                continue;
            }
            RHIResourcePtr res = buffers[i]->getRHIResource();
            if (res == nullptr || res->getNativeObject() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: constant buffer at slot %u has no valid native MTLBuffer !",
                    funcName, startSlot + static_cast<uint32_t>(i));
                return T3D_ERR_INVALID_POINTER;
            }
        }

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            const uint32_t slot = startSlot + static_cast<uint32_t>(i);
            if (buffers[i] == nullptr)
            {
                bindings.cb[slot] = CBSlot{};
            }
            else
            {
                bindings.cb[slot].buffer = (__bridge id<MTLBuffer>)buffers[i]->getRHIResource()->getNativeObject();
                if (i < ranges.size())
                {
                    bindings.cb[slot].range = ranges[i];
                    bindings.cb[slot].offset = static_cast<uint32_t>(ranges[i].offset);
                }
                else
                {
                    bindings.cb[slot].range = ConstantBufferRange{};
                    bindings.cb[slot].offset = 0;
                }
            }
            bindings.cbDirtyMask |= (1u << slot);
        }

        return T3D_OK;
    }

    static TResult stageSetTextures(StageBindings &bindings, const char *funcName,
        uint32_t startSlot, const PixelBuffers &buffers)
    {
        if (startSlot > kMetalMaxTextureSlots || buffers.size() > kMetalMaxTextureSlots - startSlot)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: slot range [%u, %zu) exceeds max texture slots (%u) !",
                funcName, startSlot, static_cast<size_t>(startSlot) + buffers.size(),
                kMetalMaxTextureSlots);
            return T3D_ERR_OUT_OF_BOUND;
        }

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            if (buffers[i] == nullptr)
            {
                continue;
            }
            RHIResourcePtr res = buffers[i]->getRHIResource();
            if (res == nullptr || res->getNativeObject() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: texture at slot %u has no valid native MTLTexture !",
                    funcName, startSlot + static_cast<uint32_t>(i));
                return T3D_ERR_INVALID_POINTER;
            }
        }

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            const uint32_t slot = startSlot + static_cast<uint32_t>(i);
            bindings.tex[slot] = (buffers[i] != nullptr)
                ? (__bridge id<MTLTexture>)buffers[i]->getRHIResource()->getNativeObject()
                : nil;
            bindings.texDirtyMask |= (1u << slot);
        }

        return T3D_OK;
    }

    static TResult stageSetSamplers(StageBindings &bindings, const char *funcName,
        uint32_t startSlot, const Samplers &samplers)
    {
        if (startSlot > kMetalMaxSamplerSlots || samplers.size() > kMetalMaxSamplerSlots - startSlot)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "%s: slot range [%u, %zu) exceeds max sampler slots (%u) !",
                funcName, startSlot, static_cast<size_t>(startSlot) + samplers.size(),
                kMetalMaxSamplerSlots);
            return T3D_ERR_OUT_OF_BOUND;
        }

        for (size_t i = 0; i < samplers.size(); ++i)
        {
            if (samplers[i] == nullptr)
            {
                continue;
            }
            RHIResourcePtr res = samplers[i]->getRHIResource();
            if (res == nullptr || res->getNativeObject() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                    "%s: sampler at slot %u has no valid native MTLSamplerState !",
                    funcName, startSlot + static_cast<uint32_t>(i));
                return T3D_ERR_INVALID_POINTER;
            }
        }

        for (size_t i = 0; i < samplers.size(); ++i)
        {
            const uint32_t slot = startSlot + static_cast<uint32_t>(i);
            bindings.sampler[slot] = (samplers[i] != nullptr)
                ? (__bridge id<MTLSamplerState>)samplers[i]->getRHIResource()->getNativeObject()
                : nil;
            bindings.samplerDirtyMask |= (1u << slot);
        }

        return T3D_OK;
    }

    TResult MetalContext::setVSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return stageSetConstantBuffers(mImpl->vsBindings, mCapabilities, "setVSConstantBuffers",
            startSlot, buffers, ranges);
    }

    TResult MetalContext::setVSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        (void)subresources;
        return stageSetTextures(mImpl->vsBindings, "setVSPixelBuffers", startSlot, buffers);
    }

    TResult MetalContext::setVSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return stageSetSamplers(mImpl->vsBindings, "setVSSamplers", startSlot, samplers);
    }

    //--------------------------------------------------------------------------

    RHIShaderPtr MetalContext::createPixelShader(ShaderVariant *shader)
    {
        if (shader == nullptr || shader->getShaderStage() != SHADER_STAGE::kPixel)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createPixelShader: invalid shader or stage mismatch !");
            return nullptr;
        }
        uint64_t fnId = 0;
        TResult err = T3D_OK;
        id<MTLFunction> fn = mImpl->compileMSLFunction(shader, MTLFunctionTypeFragment, &fnId, &err);
        if (fn == nil)
        {
            return nullptr;
        }
        MetalPixelShaderPtr metalShader = MetalPixelShader::create();
        metalShader->setNativeObject((__bridge void *)fn);
        metalShader->setFunctionId(fnId);
        return metalShader;
    }

    TResult MetalContext::setPixelShader(ShaderVariant *shader)
    {
        mImpl->ps = (shader != nullptr)
            ? static_cast<MetalPixelShader *>(shader->getRHIShader())
            : nullptr;
        return T3D_OK;
    }

    TResult MetalContext::setPSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return stageSetConstantBuffers(mImpl->psBindings, mCapabilities, "setPSConstantBuffers",
            startSlot, buffers, ranges);
    }

    TResult MetalContext::setPSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        (void)subresources;
        return stageSetTextures(mImpl->psBindings, "setPSPixelBuffers", startSlot, buffers);
    }

    TResult MetalContext::setPSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return stageSetSamplers(mImpl->psBindings, "setPSSamplers", startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    // Metal 后端不支持 Hull / Domain / Geometry 阶段：
    // - 清除调用 set*Shader(nullptr) 允许返回 T3D_OK（PassInstance::bind 缺省清零路径）
    // - 所有非空创建、绑定与资源绑定请求明确返回 nullptr / T3D_ERR_NOT_IMPLEMENT

    RHIShaderPtr MetalContext::createHullShader(ShaderVariant *)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createHullShader: hull shader is not supported on Metal !");
        return nullptr;
    }
    TResult MetalContext::setHullShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            return T3D_OK;
        }
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setHullShader: hull shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setHSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setHSConstantBuffers: hull shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setHSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setHSPixelBuffers: hull shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setHSSamplers(uint32_t, const Samplers &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setHSSamplers: hull shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }

    RHIShaderPtr MetalContext::createDomainShader(ShaderVariant *)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createDomainShader: domain shader is not supported on Metal !");
        return nullptr;
    }
    TResult MetalContext::setDomainShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            return T3D_OK;
        }
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setDomainShader: domain shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setDSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setDSConstantBuffers: domain shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setDSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setDSPixelBuffers: domain shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setDSSamplers(uint32_t, const Samplers &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setDSSamplers: domain shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }

    RHIShaderPtr MetalContext::createGeometryShader(ShaderVariant *)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "createGeometryShader: geometry shader is not supported on Metal !");
        return nullptr;
    }
    TResult MetalContext::setGeometryShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            return T3D_OK;
        }
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setGeometryShader: geometry shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setGSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setGSConstantBuffers: geometry shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setGSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setGSPixelBuffers: geometry shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }
    TResult MetalContext::setGSSamplers(uint32_t, const Samplers &)
    {
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "setGSSamplers: geometry shader is not supported on Metal !");
        return T3D_ERR_NOT_IMPLEMENT;
    }

    RHIShaderPtr MetalContext::createComputeShader(ShaderVariant *shader)
    {
        if (shader == nullptr || shader->getShaderStage() != SHADER_STAGE::kCompute)
        {
            return nullptr;
        }
        uint64_t fnId = 0;
        TResult err = T3D_OK;
        id<MTLFunction> fn = mImpl->compileMSLFunction(shader, MTLFunctionTypeKernel, &fnId, &err);
        if (fn == nil)
        {
            return nullptr;
        }
        MetalComputeShaderPtr metalShader = MetalComputeShader::create();
        metalShader->setNativeObject((__bridge void *)fn);
        metalShader->setFunctionId(fnId);
        return metalShader;
    }

    // 这四个接口曾经返回 T3D_OK 但没有任何行为，调用方拿到「成功」却什么都没发生。
    // Metal 的 compute encoder 链路尚未接入，改为显式声明不支持，避免继续假成功。
    TResult MetalContext::setComputeShader(ShaderVariant *) { T3D_RHI_UNSUPPORTED(supportsCompute); }
    TResult MetalContext::setCSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) { T3D_RHI_UNSUPPORTED(supportsCompute); }
    TResult MetalContext::setCSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) { T3D_RHI_UNSUPPORTED(supportsCompute); }
    TResult MetalContext::setCSSamplers(uint32_t, const Samplers &) { T3D_RHI_UNSUPPORTED(supportsCompute); }

    RHIStructuredBufferPtr MetalContext::createStructuredBuffer(StructuredBuffer *) { T3D_RHI_UNSUPPORTED_PTR(supportsStructuredBuffer); }
    TResult MetalContext::setVSStructuredBuffers(uint32_t, const ShaderResourceBuffers &) { T3D_RHI_UNSUPPORTED(supportsStructuredBuffer); }
    TResult MetalContext::setPSStructuredBuffers(uint32_t, const ShaderResourceBuffers &) { T3D_RHI_UNSUPPORTED(supportsStructuredBuffer); }
    TResult MetalContext::setCSStructuredBuffers(uint32_t, const ShaderResourceBuffers &) { T3D_RHI_UNSUPPORTED(supportsStructuredBuffer); }
    TResult MetalContext::setCSUnorderedAccessBuffers(uint32_t, const UnorderedAccessBuffers &, const UAVInitialCounts &, const TextureSubresources &) { T3D_RHI_UNSUPPORTED(supportsUnorderedAccess); }
    TResult MetalContext::dispatch(uint32_t, uint32_t, uint32_t) { T3D_RHI_UNSUPPORTED(supportsCompute); }
    TResult MetalContext::dispatchIndirect(RenderBuffer *, size_t) { T3D_RHI_UNSUPPORTED(supportsIndirectDispatch); }
    TResult MetalContext::uavBarrier(const UnorderedAccessBuffers &) { T3D_RHI_UNSUPPORTED(supportsUnorderedAccess); }
    TResult MetalContext::copyStructureCount(RenderBuffer *, size_t, RenderBuffer *) { T3D_RHI_UNSUPPORTED(supportsAppendConsumeBuffer); }
    TResult MetalContext::renderIndexedIndirect(RenderBuffer *, size_t) { T3D_RHI_UNSUPPORTED(supportsIndirectDraw); }
    TResult MetalContext::renderIndirect(RenderBuffer *, size_t) { T3D_RHI_UNSUPPORTED(supportsIndirectDraw); }

    //--------------------------------------------------------------------------

    TResult MetalContext::compileShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        MTLFunctionType expectedType = MTLFunctionTypeVertex;
        switch (shader->getShaderStage())
        {
        case SHADER_STAGE::kVertex:
            expectedType = MTLFunctionTypeVertex;
            break;
        case SHADER_STAGE::kPixel:
            expectedType = MTLFunctionTypeFragment;
            break;
        case SHADER_STAGE::kCompute:
            expectedType = MTLFunctionTypeKernel;
            break;
        case SHADER_STAGE::kHull:
        case SHADER_STAGE::kDomain:
        case SHADER_STAGE::kGeometry:
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER,
                "compileShader: shader stage %s is not supported on Metal !",
                GetStageName(shader->getShaderStage()));
            return T3D_ERR_NOT_IMPLEMENT;
        default:
            return T3D_ERR_INVALID_PARAM;
        }

        TResult err = T3D_OK;
        id<MTLFunction> fn = mImpl->compileMSLFunction(shader, expectedType, nullptr, &err);
        if (fn == nil)
        {
            return T3D_FAILED(err) ? err : T3D_ERR_METAL_SHADER;
        }

        size_t length = 0;
        const char *code = shader->getBytesCode(length);
        if (code != nullptr && !shader->hasCompiled())
        {
            shader->setBytesCode(code, length);
        }
        return T3D_OK;
    }

    TResult MetalContext::reflectShaderAllBindings(ShaderVariant *shader,
        ShaderConstantParams &constantParams, ShaderSamplerParams &samplerParams)
    {
        if (shader == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }
        size_t length = 0;
        const char *code = shader->getBytesCode(length);
        return reflectMetalMSLAllBindings(code, length, shader->getShaderStage(), constantParams, samplerParams);
    }

    TResult MetalContext::reflectSamplerBindings(ShaderVariant *shader,
        ShaderSamplerParams &samplerParams)
    {
        if (shader == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }
        size_t length = 0;
        const char *code = shader->getBytesCode(length);
        return reflectMetalMSLSamplerBindings(code, length, shader->getShaderStage(), samplerParams);
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setPrimitiveType(PrimitiveType primitive)
    {
        mImpl->primitive = primitive;
        return T3D_OK;
    }

    TResult MetalContext::render(uint32_t indexCount, uint32_t startIndex, uint32_t baseVertex)
    {
        return renderIndexedInstanced(indexCount, 1, startIndex, (int32_t)baseVertex, 0);
    }

    TResult MetalContext::render(uint32_t vertexCount, uint32_t startVertex)
    {
        return renderInstanced(vertexCount, 1, startVertex, 0);
    }

    TResult MetalContext::renderIndexedInstanced(uint32_t indexCount, uint32_t instanceCount,
        uint32_t startIndex, int32_t baseVertex, uint32_t startInstance)
    {
        TResult ret = validateDrawPreconditions(true);
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        ret = ensureEncoder();
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        ret = bindCurrentPipeline();
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        ret = flushGraphicsBindings();
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        id<MTLBuffer> indexBuffer = (__bridge id<MTLBuffer>)mImpl->ib->getNativeObject();
        const MTLIndexType indexType = (mImpl->ib->getIndexType() == IndexType::E_IT_32BITS)
            ? MTLIndexTypeUInt32 : MTLIndexTypeUInt16;
        const NSUInteger indexSize = (indexType == MTLIndexTypeUInt32) ? 4 : 2;

        [mImpl->encoder drawIndexedPrimitives:MetalMapPrimitive(mImpl->primitive)
            indexCount:indexCount
            indexType:indexType
            indexBuffer:indexBuffer
            indexBufferOffset:(NSUInteger)startIndex * indexSize
            instanceCount:instanceCount
            baseVertex:baseVertex
            baseInstance:startInstance];
        mImpl->diagnostics.drawCalls++;
        return T3D_OK;
    }

    TResult MetalContext::renderInstanced(uint32_t vertexCount, uint32_t instanceCount,
        uint32_t startVertex, uint32_t startInstance)
    {
        TResult ret = validateDrawPreconditions(false);
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        ret = ensureEncoder();
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        ret = bindCurrentPipeline();
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        ret = flushGraphicsBindings();
        if (T3D_FAILED(ret))
        {
            mImpl->diagnostics.rejectedDraws++;
            return ret;
        }

        [mImpl->encoder drawPrimitives:MetalMapPrimitive(mImpl->primitive)
            vertexStart:startVertex
            vertexCount:vertexCount
            instanceCount:instanceCount
            baseInstance:startInstance];
        mImpl->diagnostics.drawCalls++;
        return T3D_OK;
    }

    TResult MetalContext::reset()
    {
        mImpl->blendState = nullptr;
        mImpl->rasterState = nullptr;
        mImpl->depthState = nullptr;
        mImpl->vertexDecl = nullptr;
        mImpl->vs = nullptr;
        mImpl->ps = nullptr;
        mImpl->ib = nullptr;
        for (auto &slot : mImpl->vb)
        {
            slot = VBSlot{};
        }
        mImpl->vbDirtyMask = 0;
        mImpl->vsBindings.clearAll();
        mImpl->psBindings.clearAll();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::blit(RenderTarget *src, RenderTarget *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        Texture *srcTex = nullptr;
        if (src->getNumOfRenderTextures() > 0)
        {
            srcTex = src->getRenderTexture();
        }
        if (srcTex == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }
        TextureSubresource effSrcSub = srcSubresource.isDefault() ? src->getColorSubresource(0) : srcSubresource;
        return blit(srcTex, dst, srcOffset, size, dstOffset, effSrcSub, dstSubresource);
    }

    TResult MetalContext::blit(Texture *src, RenderTarget *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr || mImpl->cmd == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        TResult checkRet = RHICapabilities::checkBlitSubresources(LOG_TAG_METALRENDERER, "blit",
            src, nullptr, nullptr, dst, srcOffset, size, dstOffset, srcSubresource, dstSubresource);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        // blit 前必须结束当前 render encoder，否则源纹理仍被绑定为 color attachment
        if (mImpl->hasPendingColorClear() || mImpl->pendingDepthClear || mImpl->pendingStencilClear)
        {
            TResult ret = ensureEncoder();
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }
        endEncoder();

        id<MTLTexture> srcTex = GetBlitSourceTexture(src);
        id<MTLTexture> dstTex = nil;
        TextureSubresource effDstSub = dstSubresource;

        if (dst->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            if (mImpl->window == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }
            id<CAMetalDrawable> drawable = (__bridge id<CAMetalDrawable>)mImpl->window->getDrawable();
            if (drawable == nil)
            {
                drawable = (__bridge id<CAMetalDrawable>)mImpl->window->acquireDrawable();
            }
            if (drawable == nil)
            {
                return T3D_ERR_METAL_DRAWABLE;
            }
            dstTex = drawable.texture;
        }
        else if (dst->getNumOfRenderTextures() > 0)
        {
            if (effDstSub.isDefault())
            {
                effDstSub = dst->getColorSubresource(0);
            }
            dstTex = GetBlitSourceTexture(dst->getRenderTexture());
        }

        if (srcTex == nil || dstTex == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "blit: source or destination texture is nil !");
            return T3D_ERR_METAL_TEXTURE;
        }

        const uint32_t srcSlices = (srcTex.textureType == MTLTextureTypeCube || srcTex.textureType == MTLTextureTypeCubeArray)
            ? static_cast<uint32_t>(srcTex.arrayLength * 6)
            : static_cast<uint32_t>(srcTex.arrayLength);
        const uint32_t dstSlices = (dstTex.textureType == MTLTextureTypeCube || dstTex.textureType == MTLTextureTypeCubeArray)
            ? static_cast<uint32_t>(dstTex.arrayLength * 6)
            : static_cast<uint32_t>(dstTex.arrayLength);

        TextureSubresource resolvedSrc {}, resolvedDst {};
        if (!srcSubresource.resolve(static_cast<uint32_t>(srcTex.mipmapLevelCount), srcSlices, resolvedSrc)
            || !effDstSub.resolve(static_cast<uint32_t>(dstTex.mipmapLevelCount), dstSlices, resolvedDst))
        {
            return T3D_ERR_OUT_OF_BOUND;
        }

        const NSUInteger srcMipW = TextureSubresource::getMipSize(static_cast<uint32_t>(srcTex.width), resolvedSrc.mipLevel);
        const NSUInteger srcMipH = TextureSubresource::getMipSize(static_cast<uint32_t>(srcTex.height), resolvedSrc.mipLevel);
        const NSUInteger dstMipW = TextureSubresource::getMipSize(static_cast<uint32_t>(dstTex.width), resolvedDst.mipLevel);
        const NSUInteger dstMipH = TextureSubresource::getMipSize(static_cast<uint32_t>(dstTex.height), resolvedDst.mipLevel);

        if (srcTex.pixelFormat != dstTex.pixelFormat || (size == Vector3::ZERO && (srcMipW != dstMipW || srcMipH != dstMipH)))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "blit: scaled or cross-format blit is not implemented on Metal yet !");
            return T3D_ERR_NOT_IMPLEMENT;
        }

        NSUInteger srcX = (NSUInteger)std::max(0.0f, srcOffset.x());
        NSUInteger srcY = (NSUInteger)std::max(0.0f, srcOffset.y());
        NSUInteger dstX = (NSUInteger)std::max(0.0f, dstOffset.x());
        NSUInteger dstY = (NSUInteger)std::max(0.0f, dstOffset.y());
        NSUInteger w = (size == Vector3::ZERO) ? std::min(srcMipW - srcX, dstMipW - dstX) : (NSUInteger)std::max(0.0f, size.x());
        NSUInteger h = (size == Vector3::ZERO) ? std::min(srcMipH - srcY, dstMipH - dstY) : (NSUInteger)std::max(0.0f, size.y());

        if (w == 0 || h == 0)
        {
            return T3D_OK;
        }

        id<MTLBlitCommandEncoder> blitEnc = [mImpl->cmd blitCommandEncoder];
        if (blitEnc == nil)
        {
            return T3D_ERR_METAL_DEVICE;
        }

        for (uint32_t i = 0; i < resolvedSrc.sliceCount; ++i)
        {
            [blitEnc copyFromTexture:srcTex
                sourceSlice:(resolvedSrc.firstSlice + i)
                sourceLevel:resolvedSrc.mipLevel
                sourceOrigin:MTLOriginMake(srcX, srcY, 0)
                sourceSize:MTLSizeMake(w, h, 1)
                toTexture:dstTex
                destinationSlice:(resolvedDst.firstSlice + i)
                destinationLevel:resolvedDst.mipLevel
                destinationOrigin:MTLOriginMake(dstX, dstY, 0)];
        }
        [blitEnc endEncoding];
        return T3D_OK;
    }

    TResult MetalContext::blit(RenderTarget *src, Texture *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }
        if (src->getNumOfRenderTextures() > 0)
        {
            TextureSubresource effSrcSub = srcSubresource.isDefault() ? src->getColorSubresource(0) : srcSubresource;
            return blit(static_cast<Texture *>(src->getRenderTexture().get()), dst, srcOffset, size, dstOffset, effSrcSub, dstSubresource);
        }
        return T3D_ERR_INVALID_PARAM;
    }

    TResult MetalContext::blit(Texture *src, Texture *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr || mImpl->cmd == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        TResult checkRet = RHICapabilities::checkBlitSubresources(LOG_TAG_METALRENDERER, "blit",
            src, nullptr, dst, nullptr, srcOffset, size, dstOffset, srcSubresource, dstSubresource);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        endEncoder();
        id<MTLTexture> srcTex = GetBlitSourceTexture(src);
        id<MTLTexture> dstTex = GetBlitSourceTexture(dst);
        if (srcTex == nil || dstTex == nil)
        {
            return T3D_ERR_METAL_TEXTURE;
        }

        const uint32_t srcSlices = (srcTex.textureType == MTLTextureTypeCube || srcTex.textureType == MTLTextureTypeCubeArray)
            ? static_cast<uint32_t>(srcTex.arrayLength * 6)
            : static_cast<uint32_t>(srcTex.arrayLength);
        const uint32_t dstSlices = (dstTex.textureType == MTLTextureTypeCube || dstTex.textureType == MTLTextureTypeCubeArray)
            ? static_cast<uint32_t>(dstTex.arrayLength * 6)
            : static_cast<uint32_t>(dstTex.arrayLength);

        TextureSubresource resolvedSrc {}, resolvedDst {};
        if (!srcSubresource.resolve(static_cast<uint32_t>(srcTex.mipmapLevelCount), srcSlices, resolvedSrc)
            || !dstSubresource.resolve(static_cast<uint32_t>(dstTex.mipmapLevelCount), dstSlices, resolvedDst))
        {
            return T3D_ERR_OUT_OF_BOUND;
        }

        const NSUInteger srcMipW = TextureSubresource::getMipSize(static_cast<uint32_t>(srcTex.width), resolvedSrc.mipLevel);
        const NSUInteger srcMipH = TextureSubresource::getMipSize(static_cast<uint32_t>(srcTex.height), resolvedSrc.mipLevel);
        const NSUInteger dstMipW = TextureSubresource::getMipSize(static_cast<uint32_t>(dstTex.width), resolvedDst.mipLevel);
        const NSUInteger dstMipH = TextureSubresource::getMipSize(static_cast<uint32_t>(dstTex.height), resolvedDst.mipLevel);

        if (srcTex.pixelFormat != dstTex.pixelFormat || (size == Vector3::ZERO && (srcMipW != dstMipW || srcMipH != dstMipH)))
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "blit: scaled or cross-format blit is not implemented on Metal yet !");
            return T3D_ERR_NOT_IMPLEMENT;
        }

        NSUInteger srcX = (NSUInteger)std::max(0.0f, srcOffset.x());
        NSUInteger srcY = (NSUInteger)std::max(0.0f, srcOffset.y());
        NSUInteger dstX = (NSUInteger)std::max(0.0f, dstOffset.x());
        NSUInteger dstY = (NSUInteger)std::max(0.0f, dstOffset.y());
        NSUInteger w = (size == Vector3::ZERO) ? std::min(srcMipW - srcX, dstMipW - dstX) : (NSUInteger)std::max(0.0f, size.x());
        NSUInteger h = (size == Vector3::ZERO) ? std::min(srcMipH - srcY, dstMipH - dstY) : (NSUInteger)std::max(0.0f, size.y());

        id<MTLBlitCommandEncoder> blitEnc = [mImpl->cmd blitCommandEncoder];
        if (blitEnc == nil)
        {
            return T3D_ERR_METAL_DEVICE;
        }
        for (uint32_t i = 0; i < resolvedSrc.sliceCount; ++i)
        {
            [blitEnc copyFromTexture:srcTex
                sourceSlice:(resolvedSrc.firstSlice + i)
                sourceLevel:resolvedSrc.mipLevel
                sourceOrigin:MTLOriginMake(srcX, srcY, 0)
                sourceSize:MTLSizeMake(w, h, 1)
                toTexture:dstTex
                destinationSlice:(resolvedDst.firstSlice + i)
                destinationLevel:resolvedDst.mipLevel
                destinationOrigin:MTLOriginMake(dstX, dstY, 0)];
        }
        [blitEnc endEncoding];
        return T3D_OK;
    }

    TResult MetalContext::generateMips(PixelBuffer *)
    {
        // 渲染纹理目前只有单级 mip，createRenderTexture 已拒绝 mipmaps > 1
        T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "generateMips : multi-mip render textures are not supported on Metal yet !");
        return T3D_ERR_INVALID_PARAM;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::copyTexture(PixelBuffer *src, PixelBuffer *dst,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource,
        const TextureBox &srcBox, uint32_t dstX, uint32_t dstY, uint32_t dstZ)
    {
        TextureCopyInfo info {};
        TResult checkRet = RHICapabilities::checkCopyTexture(LOG_TAG_METALRENDERER, "copyTexture",
            src, dst, srcSubresource, dstSubresource, srcBox, dstX, dstY, dstZ, info);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        if (mImpl->cmd == nil)
        {
            return T3D_ERR_METAL_DEVICE;
        }

        id<MTLTexture> srcTex = (__bridge id<MTLTexture>)src->getRHIResource()->getNativeObject();
        id<MTLTexture> dstTex = (__bridge id<MTLTexture>)dst->getRHIResource()->getNativeObject();
        if (srcTex == nil || dstTex == nil)
        {
            return T3D_ERR_METAL_TEXTURE;
        }

        id<MTLBlitCommandEncoder> blitEnc = [mImpl->cmd blitCommandEncoder];
        if (blitEnc == nil)
        {
            return T3D_ERR_METAL_DEVICE;
        }

        const bool singleMip = (info.resolvedSrc.mipCount == 1);
        for (uint32_t m = 0; m < info.resolvedSrc.mipCount; ++m)
        {
            const NSUInteger srcMip = info.resolvedSrc.mipLevel + m;
            const NSUInteger dstMip = info.resolvedDst.mipLevel + m;
            const NSUInteger w = singleMip ? info.copyWidth : TextureSubresource::getMipSize(static_cast<uint32_t>(srcTex.width), static_cast<uint32_t>(srcMip));
            const NSUInteger h = singleMip ? info.copyHeight : TextureSubresource::getMipSize(static_cast<uint32_t>(srcTex.height), static_cast<uint32_t>(srcMip));
            const NSUInteger d = singleMip ? info.copyDepth : TextureSubresource::getMipSize(static_cast<uint32_t>(srcTex.depth), static_cast<uint32_t>(srcMip));
            const MTLOrigin srcOrigin = singleMip ? MTLOriginMake(info.srcX, info.srcY, info.srcZ) : MTLOriginMake(0, 0, 0);
            const MTLOrigin dstOrigin = singleMip ? MTLOriginMake(info.dstX, info.dstY, info.dstZ) : MTLOriginMake(0, 0, 0);

            for (uint32_t s = 0; s < info.resolvedSrc.sliceCount; ++s)
            {
                [blitEnc copyFromTexture:srcTex
                    sourceSlice:(info.resolvedSrc.firstSlice + s)
                    sourceLevel:srcMip
                    sourceOrigin:srcOrigin
                    sourceSize:MTLSizeMake(w, h, d)
                    toTexture:dstTex
                    destinationSlice:(info.resolvedDst.firstSlice + s)
                    destinationLevel:dstMip
                    destinationOrigin:dstOrigin];
            }
        }
        [blitEnc endEncoding];
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::copyBuffer(RenderBuffer *src, RenderBuffer *dst, size_t srcOffset, size_t size, size_t dstOffset)
    {
        if (src == nullptr || dst == nullptr
            || src->getRHIResource() == nullptr || dst->getRHIResource() == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        id<MTLBuffer> srcBuf = (__bridge id<MTLBuffer>)src->getRHIResource()->getNativeObject();
        id<MTLBuffer> dstBuf = (__bridge id<MTLBuffer>)dst->getRHIResource()->getNativeObject();
        if (srcBuf == nil || dstBuf == nil)
        {
            return T3D_ERR_METAL_BUFFER;
        }

        const size_t copySize = (size == 0) ? (srcBuf.length - srcOffset) : size;
        if (srcOffset + copySize > srcBuf.length || dstOffset + copySize > dstBuf.length)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        memcpy((uint8_t *)[dstBuf contents] + dstOffset,
            (const uint8_t *)[srcBuf contents] + srcOffset, copySize);
        return T3D_OK;
    }

    ReadbackHandle MetalContext::map(RenderBuffer *src, size_t offset, size_t size)
    {
        T3D_RHI_UNSUPPORTED_VALUE(supportsReadback, ReadbackHandle::invalid());
    }

    ReadbackHandle MetalContext::map(RenderBuffer *src, const ReadbackRegion &region)
    {
        T3D_RHI_UNSUPPORTED_VALUE(supportsReadback, ReadbackHandle::invalid());
    }

    TResult MetalContext::unmap(ReadbackHandle handle, Buffer &dst)
    {
        T3D_RHI_UNSUPPORTED(supportsReadback);
    }

    TResult MetalContext::writeBuffer(RenderBuffer *renderBuffer, const Buffer &buffer, bool discardWholeBuffer, size_t dstOffset)
    {
        if (renderBuffer == nullptr || renderBuffer->getRHIResource() == nullptr || buffer.Data == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        const RenderResource::Type type = renderBuffer->getType();
        if (type == RenderResource::Type::kPixelBuffer1D
            || type == RenderResource::Type::kPixelBuffer2D
            || type == RenderResource::Type::kPixelBuffer3D
            || type == RenderResource::Type::kPixelBufferCubemap)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "writeBuffer : texture resources are not supported, use updateTexture() instead !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (discardWholeBuffer && dstOffset != 0)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        void *native = renderBuffer->getRHIResource()->getNativeObject();
        if (native == nullptr)
        {
            return T3D_ERR_METAL_BUFFER;
        }

        id<MTLBuffer> mtlBuffer = (__bridge id<MTLBuffer>)native;
        if (dstOffset + buffer.DataSize > (size_t)mtlBuffer.length)
        {
            return T3D_ERR_OUT_OF_BOUND;
        }
        memcpy(static_cast<uint8_t *>([mtlBuffer contents]) + dstOffset, buffer.Data, buffer.DataSize);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::updateTexture(PixelBuffer *buffer, uint32_t mipLevel, uint32_t arraySlice,
        const TextureBox &box, const void *data, uint32_t rowPitch, uint32_t depthPitch)
    {
        TextureUpdateInfo info;
        TResult ret = mCapabilities.checkUpdateTexture(LOG_TAG_METALRENDERER, "updateTexture",
            buffer, mipLevel, arraySlice, box, data, rowPitch, depthPitch, info);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        void *native = buffer->getRHIResource()->getNativeObject();
        if (native == nullptr)
        {
            return T3D_ERR_METAL_BUFFER;
        }

        id<MTLTexture> tex = (__bridge id<MTLTexture>)native;
        if (info.dimension == 1)
        {
            MTLRegion region = MTLRegionMake1D(info.offsetX, info.copyWidth);
            [tex replaceRegion:region mipmapLevel:mipLevel slice:arraySlice
                withBytes:data bytesPerRow:0 bytesPerImage:0];
        }
        else if (info.dimension == 2)
        {
            MTLRegion region = MTLRegionMake2D(info.offsetX, info.offsetY, info.copyWidth, info.copyHeight);
            [tex replaceRegion:region mipmapLevel:mipLevel slice:arraySlice
                withBytes:data bytesPerRow:info.srcRowPitch bytesPerImage:0];
        }
        else
        {
            MTLRegion region = MTLRegionMake3D(info.offsetX, info.offsetY, info.offsetZ,
                info.copyWidth, info.copyHeight, info.copyDepth);
            [tex replaceRegion:region mipmapLevel:mipLevel slice:0
                withBytes:data bytesPerRow:info.srcRowPitch bytesPerImage:info.srcDepthPitch];
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::beginRender()
    {
        if (mImpl->window == nullptr || mImpl->queue == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (mImpl->window->acquireDrawable() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to acquire CAMetalDrawable !");
            return T3D_ERR_METAL_DRAWABLE;
        }

        mImpl->cmd = [mImpl->queue commandBuffer];
        mImpl->encoder = nil;
        mImpl->clearPendingColorFlags();
        mImpl->pendingDepthClear = false;
        mImpl->pendingStencilClear = false;
        return T3D_OK;
    }

    TResult MetalContext::endRender()
    {
        endEncoder();

        if (mImpl->cmd == nil)
        {
            mImpl->debugGroups.clear();
            mImpl->deferredCmdPops = 0;
            return T3D_ERR_INVALID_POINTER;
        }

        // 没配对的命令缓冲分组在提交前补齐
        for (auto itr = mImpl->debugGroups.rbegin(); itr != mImpl->debugGroups.rend(); ++itr)
        {
            if (!itr->onEncoder)
            {
                [mImpl->cmd popDebugGroup];
            }
        }
        mImpl->debugGroups.clear();

        id<CAMetalDrawable> drawable = (mImpl->window != nullptr)
            ? (__bridge id<CAMetalDrawable>)mImpl->window->getDrawable() : nil;
        if (drawable != nil)
        {
            [mImpl->cmd presentDrawable:drawable];
        }

        if (!isDeviceLost() && mImpl->callbackGuard != nullptr)
        {
            std::shared_ptr<Impl::CallbackGuard> guard = mImpl->callbackGuard;
            MetalContext *self = this;
            [mImpl->cmd addCompletedHandler:^(id<MTLCommandBuffer> cb) {
                if (cb.status != MTLCommandBufferStatusError)
                {
                    return;
                }
                NSError *err = cb.error;
                const NSInteger code = (err != nil) ? err.code : 0;
                DeviceLostReason reason = DeviceLostReason::kNone;
                switch (code)
                {
                case MTLCommandBufferErrorTimeout:
                    reason = DeviceLostReason::kDeviceHung;
                    break;
                case MTLCommandBufferErrorInternal:
                case MTLCommandBufferErrorPageFault:
                    reason = DeviceLostReason::kDriverInternal;
                    break;
                case MTLCommandBufferErrorBlacklisted:
                case MTLCommandBufferErrorNotPermitted:
                    reason = DeviceLostReason::kDeviceRemoved;
                    break;
                case MTLCommandBufferErrorOutOfMemory:
                    reason = DeviceLostReason::kOutOfMemory;
                    break;
                default:
                    return;
                }

                std::lock_guard<std::mutex> lock(guard->mutex);
                if (!guard->alive)
                {
                    return;
                }

                DeviceLostInfo info;
                info.reason = reason;
                info.nativeCode = static_cast<int64_t>(code);
                info.backend = "Metal";
                info.operation = "MTLCommandBuffer::commit";
                info.message = (err != nil && err.localizedDescription != nil)
                    ? String([err.localizedDescription UTF8String])
                    : String("MTLCommandBuffer completed with fatal GPU error");
                self->reportDeviceLost(info);
            }];
        }

        [mImpl->cmd commit];
        mImpl->cmd = nil;
        if (mImpl->window != nullptr)
        {
            mImpl->window->releaseDrawable();
        }
        return T3D_OK;
    }

    TResult MetalContext::beginPass()
    {
        return ensureEncoder();
    }

    TResult MetalContext::endPass()
    {
        endEncoder();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::beginDebugGroup(const String &name)
    {
        if (mImpl->cmd == nil)
        {
            return T3D_OK;
        }

        NSString *label = [NSString stringWithUTF8String:name.c_str()];
        Impl::DebugGroupEntry entry;
        if (mImpl->encoder != nil)
        {
            [mImpl->encoder pushDebugGroup:label];
            entry.onEncoder = true;
            entry.encoderGen = mImpl->encoderGen;
        }
        else
        {
            [mImpl->cmd pushDebugGroup:label];
        }
        mImpl->debugGroups.push_back(entry);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::endDebugGroup()
    {
        if (mImpl->cmd == nil)
        {
            return T3D_OK;
        }

        if (mImpl->debugGroups.empty())
        {
            T3D_LOG_WARNING(LOG_TAG_METALRENDERER, "endDebugGroup without matching beginDebugGroup !");
            return T3D_OK;
        }

        const Impl::DebugGroupEntry entry = mImpl->debugGroups.back();
        mImpl->debugGroups.pop_back();
        if (entry.onEncoder)
        {
            // 编码器已经结束的话，分组在 endEncoder 里弹过了
            if (mImpl->encoder != nil && entry.encoderGen == mImpl->encoderGen)
            {
                [mImpl->encoder popDebugGroup];
            }
        }
        else if (mImpl->encoder != nil)
        {
            // 编码器打开时不能操作命令缓冲的分组
            mImpl->deferredCmdPops++;
        }
        else
        {
            [mImpl->cmd popDebugGroup];
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setDebugMarker(const String &name)
    {
        // signpost 只有编码器上有，编码器之外的标记丢掉
        if (mImpl->encoder != nil)
        {
            [mImpl->encoder insertDebugSignpost:[NSString stringWithUTF8String:name.c_str()]];
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setDebugName(RenderResource *resource)
    {
        if (resource == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        RHIResourcePtr rhiResource = resource->getRHIResource();
        if (rhiResource == nullptr || resource->getDebugName().empty())
        {
            return T3D_OK;
        }

        NSString *label = [NSString stringWithUTF8String:resource->getDebugName().c_str()];
        void *native = rhiResource->getNativeObject();

        switch (rhiResource->getResourceType())
        {
        case RHIResource::ResourceType::kVertexBuffer:
        case RHIResource::ResourceType::kIndexBuffer:
        case RHIResource::ResourceType::kConstantBuffer:
            if (native != nullptr)
            {
                ((__bridge id<MTLBuffer>)native).label = label;
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer1D:
        case RHIResource::ResourceType::kPixelBuffer3D:
        case RHIResource::ResourceType::kPixelBufferCubemap:
            if (native != nullptr)
            {
                ((__bridge id<MTLTexture>)native).label = label;
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer2D:
            {
                if (native != nullptr)
                {
                    ((__bridge id<MTLTexture>)native).label = label;
                }
                void *resolve = static_cast<MetalPixelBuffer2D *>(rhiResource.get())->getResolveNative();
                if (resolve != nullptr)
                {
                    ((__bridge id<MTLTexture>)resolve).label = [label stringByAppendingString:@" Resolve"];
                }
            }
            break;
        default:
            break;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    T3D_METALRENDERER_API MetalDiagnostics getMetalDiagnostics(RHIContext *ctx)
    {
        MetalContext *metalCtx = dynamic_cast<MetalContext *>(ctx);
        if (metalCtx == nullptr || metalCtx->mImpl == nullptr)
        {
            return MetalDiagnostics{};
        }
        MetalDiagnostics diag = metalCtx->mImpl->diagnostics;
        diag.psoCacheSize = metalCtx->mImpl->psoCache.size();
        return diag;
    }

    T3D_METALRENDERER_API void resetMetalDiagnostics(RHIContext *ctx)
    {
        MetalContext *metalCtx = dynamic_cast<MetalContext *>(ctx);
        if (metalCtx == nullptr || metalCtx->mImpl == nullptr)
        {
            return;
        }
        metalCtx->mImpl->diagnostics = MetalDiagnostics{};
        metalCtx->mImpl->diagnostics.psoCacheSize = metalCtx->mImpl->psoCache.size();
    }

    T3D_METALRENDERER_API void *getMetalCommandQueue(RHIContext *ctx)
    {
        MetalContext *metalCtx = dynamic_cast<MetalContext *>(ctx);
        if (metalCtx == nullptr || metalCtx->mImpl == nullptr)
        {
            return nullptr;
        }
        return (__bridge void *)metalCtx->mImpl->queue;
    }

    //--------------------------------------------------------------------------
}
