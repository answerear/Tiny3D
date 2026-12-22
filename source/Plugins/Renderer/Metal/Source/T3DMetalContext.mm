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

#include <algorithm>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        struct VBSlot
        {
            id<MTLBuffer> buffer {nil};
            uint32_t stride {0};
            uint32_t offset {0};
        };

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

        VBSlot                      vb[8];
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

        std::unordered_map<uint64_t, id<MTLRenderPipelineState>> psoCache;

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

    void *MetalContext::createMTLBuffer(size_t size, const void *data)
    {
        if (mImpl == nullptr || mImpl->device == nil || size == 0)
        {
            return nullptr;
        }

        id<MTLBuffer> buffer = [mImpl->device newBufferWithLength:size
            options:MTLResourceStorageModeShared];
        if (buffer == nil)
        {
            return nullptr;
        }

        if (data != nullptr)
        {
            memcpy([buffer contents], data, size);
        }

        return (__bridge void *)buffer;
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

        if ((colorCount == 0 || colorTexs[0] == nil) && depthTex == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (depthTex == nil && mImpl->window != nullptr && mImpl->currentRT != nullptr
            && mImpl->currentRT->getType() == RenderTarget::Type::E_RT_WINDOW)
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

    TResult MetalContext::bindCurrentPipeline()
    {
        if (mImpl->vs == nullptr || mImpl->ps == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        uint64_t colorFmtHash = mImpl->activeColorAttachmentCount;
        for (uint32_t i = 0; i < mImpl->activeColorAttachmentCount && i < T3D_MAX_RENDER_TARGET; ++i)
        {
            colorFmtHash ^= ((uint64_t)mImpl->colorFormats[i] + 0x9e3779b9u + (colorFmtHash << 6) + (colorFmtHash >> 2));
        }

        const uint64_t key =
            ((uint64_t)(uintptr_t)mImpl->vs->getNativeObject() << 1)
            ^ (uint64_t)(uintptr_t)mImpl->ps->getNativeObject()
            ^ ((uint64_t)(uintptr_t)mImpl->blendState.get() << 8)
            ^ ((uint64_t)(uintptr_t)mImpl->vertexDecl.get() << 16)
            ^ (colorFmtHash << 24)
            ^ ((uint64_t)mImpl->depthFormat << 32)
            ^ ((uint64_t)mImpl->stencilFormat << 40);

        auto it = mImpl->psoCache.find(key);
        id<MTLRenderPipelineState> pso = nil;
        if (it != mImpl->psoCache.end())
        {
            pso = it->second;
        }
        else
        {
            MTLRenderPipelineDescriptor *desc = [[MTLRenderPipelineDescriptor alloc] init];
            desc.vertexFunction = (__bridge id<MTLFunction>)mImpl->vs->getNativeObject();
            desc.fragmentFunction = (__bridge id<MTLFunction>)mImpl->ps->getNativeObject();
            for (uint32_t i = 0; i < mImpl->activeColorAttachmentCount && i < T3D_MAX_RENDER_TARGET; ++i)
            {
                desc.colorAttachments[i].pixelFormat = mImpl->colorFormats[i];
            }
            desc.depthAttachmentPixelFormat = mImpl->depthFormat;
            desc.stencilAttachmentPixelFormat = mImpl->stencilFormat;

            if (mImpl->blendState != nullptr)
            {
                const BlendDesc &blendDesc = mImpl->blendState->getDesc();
                for (uint32_t i = 0; i < mImpl->activeColorAttachmentCount && i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    const BlendDesc::RTBlendDesc &rt = blendDesc.IndependentBlendEnable
                        ? blendDesc.RenderTargetStates[i] : blendDesc.RenderTargetStates[0];
                    MTLRenderPipelineColorAttachmentDescriptor *ca = desc.colorAttachments[i];
                    ca.blendingEnabled = rt.BlendEnable;
                    ca.sourceRGBBlendFactor = MetalMapBlendFactor(rt.SrcBlend);
                    ca.destinationRGBBlendFactor = MetalMapBlendFactor(rt.DestBlend);
                    ca.rgbBlendOperation = MetalMapBlendOp(rt.BlendOp);
                    ca.sourceAlphaBlendFactor = MetalMapBlendFactor(rt.SrcBlendAlpha);
                    ca.destinationAlphaBlendFactor = MetalMapBlendFactor(rt.DstBlendAlpha);
                    ca.alphaBlendOperation = MetalMapBlendOp(rt.BlendOpAlpha);
                    ca.writeMask = (MTLColorWriteMask)rt.ColorMask;
                }
            }

            if (mImpl->vertexDecl != nullptr)
            {
                MTLVertexDescriptor *vd = [[MTLVertexDescriptor alloc] init];
                const VertexAttributes &attrs = mImpl->vertexDecl->getAttributes();
                uint32_t strides[8] = {0};
                bool perInstance[8] = {false};
                uint32_t stepRates[8] = {0};
                for (size_t i = 0; i < attrs.size(); ++i)
                {
                    const VertexAttribute &a = attrs[i];
                    const uint32_t slot = a.getSlot();
                    vd.attributes[i].format = MetalMapVertexFormat(a.getType());
                    vd.attributes[i].offset = a.getOffset();
                    vd.attributes[i].bufferIndex = slot;
                    const uint32_t end = a.getOffset() + a.getSize();
                    if (end > strides[slot])
                    {
                        strides[slot] = end;
                    }
                    // 同 slot 的 InputRate 已由 VertexDeclaration::validateInputRates() 保证一致
                    perInstance[slot] = (a.getInputRate() == VertexAttribute::InputRate::kPerInstance);
                    stepRates[slot] = a.getInstanceStepRate();
                }
                for (uint32_t slot = 0; slot < 8; ++slot)
                {
                    if (strides[slot] > 0)
                    {
                        vd.layouts[slot].stride = strides[slot];
                        if (perInstance[slot])
                        {
                            vd.layouts[slot].stepFunction = MTLVertexStepFunctionPerInstance;
                            vd.layouts[slot].stepRate = (stepRates[slot] > 0) ? stepRates[slot] : 1;
                        }
                        else
                        {
                            vd.layouts[slot].stepFunction = MTLVertexStepFunctionPerVertex;
                            vd.layouts[slot].stepRate = 1;
                        }
                    }
                }
                desc.vertexDescriptor = vd;
            }

            NSError *error = nil;
            pso = [mImpl->device newRenderPipelineStateWithDescriptor:desc error:&error];
            if (pso == nil)
            {
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create PSO: %s",
                    error != nil ? [[error localizedDescription] UTF8String] : "unknown");
                return T3D_ERR_METAL_PSO;
            }
            mImpl->psoCache[key] = pso;
        }

        [mImpl->encoder setRenderPipelineState:pso];
        applyEncoderState();

        for (uint32_t i = 0; i < 8; ++i)
        {
            if (mImpl->vb[i].buffer != nil)
            {
                [mImpl->encoder setVertexBuffer:mImpl->vb[i].buffer
                    offset:mImpl->vb[i].offset atIndex:i];
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void *MetalContext::compileMSLFunction(ShaderVariant *shader)
    {
        if (shader == nullptr || mImpl->device == nil)
        {
            return nullptr;
        }

        size_t length = 0;
        const char *code = shader->getBytesCode(length);
        if (code == nullptr || length == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Shader source is empty !");
            return nullptr;
        }

        NSString *src = [[NSString alloc] initWithBytes:code length:length
            encoding:NSUTF8StringEncoding];
        if (src == nil)
        {
            src = [[NSString alloc] initWithBytes:code length:length
                encoding:NSASCIIStringEncoding];
        }

        NSError *error = nil;
        id<MTLLibrary> library = [mImpl->device newLibraryWithSource:src options:nil error:&error];
        if (library == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "newLibraryWithSource failed: %s",
                error != nil ? [[error localizedDescription] UTF8String] : "unknown");
            return nullptr;
        }

        const char *names[] = { "main", "vertex_main", "fragment_main", "vs_main", "ps_main", nullptr };
        id<MTLFunction> function = nil;
        for (int i = 0; names[i] != nullptr && function == nil; ++i)
        {
            function = [library newFunctionWithName:[NSString stringWithUTF8String:names[i]]];
        }

        if (function == nil)
        {
            NSArray<NSString *> *fnNames = [library functionNames];
            if (fnNames.count > 0)
            {
                function = [library newFunctionWithName:fnNames.firstObject];
            }
        }

        if (function == nil)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "No Metal function found in shader library !");
            return nullptr;
        }

        return (__bridge void *)function;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer2DPtr MetalContext::createRenderTexture(PixelBuffer2D *buffer)
    {
        MetalPixelBuffer2DPtr metalBuffer = MetalPixelBuffer2D::create();
        if (buffer == nullptr || mImpl->device == nil)
        {
            return metalBuffer;
        }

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
        MetalDepthStencilStatePtr metalState = MetalDepthStencilState::create();
        if (state == nullptr || mImpl->device == nil)
        {
            return metalState;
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

        MetalSamplerStatePtr metalState = MetalSamplerState::create();
        if (mImpl->device == nil)
        {
            return metalState;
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
        MetalVertexBufferPtr metalBuffer = MetalVertexBuffer::create();
        if (buffer == nullptr)
        {
            return nullptr;
        }

        void *native = createMTLBuffer(buffer->getBufferSize(), buffer->getBuffer().Data);
        if (native == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLBuffer for vertex buffer !");
            return nullptr;
        }
        metalBuffer->setNativeObject(native);
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    TResult MetalContext::setVertexBuffers(uint32_t startSlot, const VertexBuffers &buffers,
        const VertexStrides &strides, const VertexOffsets &offsets)
    {
        for (size_t i = 0; i < buffers.size(); ++i)
        {
            const uint32_t slot = startSlot + (uint32_t)i;
            if (slot >= 8 || buffers[i] == nullptr)
            {
                continue;
            }

            MetalVertexBufferPtr vb = smart_pointer_cast<MetalVertexBuffer>(buffers[i]->getRHIResource());
            mImpl->vb[slot].buffer = (vb != nullptr)
                ? (__bridge id<MTLBuffer>)vb->getNativeObject() : nil;
            mImpl->vb[slot].stride = (i < strides.size()) ? strides[i] : 0;
            mImpl->vb[slot].offset = (i < offsets.size()) ? offsets[i] : 0;

            if (mImpl->encoder != nil && mImpl->vb[slot].buffer != nil)
            {
                [mImpl->encoder setVertexBuffer:mImpl->vb[slot].buffer
                    offset:mImpl->vb[slot].offset atIndex:slot];
            }
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIIndexBufferPtr MetalContext::createIndexBuffer(IndexBuffer *buffer)
    {
        MetalIndexBufferPtr metalBuffer = MetalIndexBuffer::create();
        if (buffer == nullptr)
        {
            return nullptr;
        }

        void *native = createMTLBuffer(buffer->getBufferSize(), buffer->getBuffer().Data);
        if (native == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLBuffer for index buffer !");
            return nullptr;
        }
        metalBuffer->setNativeObject(native);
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
        MetalConstantBufferPtr metalBuffer = MetalConstantBuffer::create();
        if (buffer == nullptr)
        {
            return nullptr;
        }

        void *native = createMTLBuffer(buffer->getBufferSize(), buffer->getBuffer().Data);
        if (native == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to create MTLBuffer for constant buffer !");
            return nullptr;
        }
        metalBuffer->setNativeObject(native);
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
        MetalPixelBuffer1DPtr metalBuffer = MetalPixelBuffer1D::create();
        if (buffer == nullptr || mImpl->device == nil)
        {
            return metalBuffer;
        }

        const PixelBuffer1DDesc &desc = buffer->getDescriptor();
        MTLTextureDescriptor *td = [MTLTextureDescriptor
            texture2DDescriptorWithPixelFormat:MetalMapPixelFormat(desc.format)
            width:std::max(1u, desc.width) height:1 mipmapped:desc.mipmaps > 1];
        td.textureType = MTLTextureType1D;
        td.usage = MTLTextureUsageShaderRead;
        id<MTLTexture> tex = [mImpl->device newTextureWithDescriptor:td];
        metalBuffer->setNativeObject((__bridge void *)tex);
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer2DPtr MetalContext::createPixelBuffer2D(PixelBuffer2D *buffer)
    {
        MetalPixelBuffer2DPtr metalBuffer = MetalPixelBuffer2D::create();
        if (buffer == nullptr || mImpl->device == nil)
        {
            return metalBuffer;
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
        metalBuffer->setNativeObject((__bridge void *)tex);
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer3DPtr MetalContext::createPixelBuffer3D(PixelBuffer3D *buffer)
    {
        MetalPixelBuffer3DPtr metalBuffer = MetalPixelBuffer3D::create();
        if (buffer == nullptr || mImpl->device == nil)
        {
            return metalBuffer;
        }

        const PixelBuffer3DDesc &desc = buffer->getDescriptor();
        MTLTextureDescriptor *td = [MTLTextureDescriptor
            texture2DDescriptorWithPixelFormat:MetalMapPixelFormat(desc.format)
            width:std::max(1u, desc.width) height:std::max(1u, desc.height) mipmapped:NO];
        td.textureType = MTLTextureType3D;
        td.depth = std::max(1u, desc.depth);
        td.usage = MTLTextureUsageShaderRead;
        id<MTLTexture> tex = [mImpl->device newTextureWithDescriptor:td];
        metalBuffer->setNativeObject((__bridge void *)tex);
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBufferCubemapPtr MetalContext::createPixelBufferCubemap(PixelBufferCubemap *buffer)
    {
        MetalPixelBufferCubemapPtr metalBuffer = MetalPixelBufferCubemap::create();
        if (buffer == nullptr || mImpl->device == nil)
        {
            return metalBuffer;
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
        metalBuffer->setNativeObject((__bridge void *)tex);
        return metalBuffer;
    }

    //--------------------------------------------------------------------------

    RHIShaderPtr MetalContext::createVertexShader(ShaderVariant *shader)
    {
        MetalVertexShaderPtr metalShader = MetalVertexShader::create();
        void *fn = compileMSLFunction(shader);
        if (fn == nullptr)
        {
            return nullptr;
        }
        metalShader->setNativeObject(fn);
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

    static void bindConstantBuffers(id<MTLRenderCommandEncoder> encoder, bool vertex,
        uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        if (encoder == nil)
        {
            return;
        }

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            if (buffers[i] == nullptr)
            {
                continue;
            }
            void *native = buffers[i]->getRHIResource() != nullptr
                ? buffers[i]->getRHIResource()->getNativeObject() : nullptr;
            if (native == nullptr)
            {
                continue;
            }
            id<MTLBuffer> buf = (__bridge id<MTLBuffer>)native;
            const uint32_t index = startSlot + (uint32_t)i;
            const NSUInteger offset = (i < ranges.size()) ? static_cast<NSUInteger>(ranges[i].offset) : 0;
            if (vertex)
            {
                [encoder setVertexBuffer:buf offset:offset atIndex:index];
            }
            else
            {
                [encoder setFragmentBuffer:buf offset:offset atIndex:index];
            }
        }
    }

    static void bindTextures(id<MTLRenderCommandEncoder> encoder, bool vertex,
        uint32_t startSlot, const PixelBuffers &buffers)
    {
        if (encoder == nil)
        {
            return;
        }

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            if (buffers[i] == nullptr || buffers[i]->getRHIResource() == nullptr)
            {
                continue;
            }
            id<MTLTexture> tex = (__bridge id<MTLTexture>)buffers[i]->getRHIResource()->getNativeObject();
            const uint32_t index = startSlot + (uint32_t)i;
            if (vertex)
            {
                [encoder setVertexTexture:tex atIndex:index];
            }
            else
            {
                [encoder setFragmentTexture:tex atIndex:index];
            }
        }
    }

    static void bindSamplers(id<MTLRenderCommandEncoder> encoder, bool vertex,
        uint32_t startSlot, const Samplers &samplers)
    {
        if (encoder == nil)
        {
            return;
        }

        for (size_t i = 0; i < samplers.size(); ++i)
        {
            if (samplers[i] == nullptr || samplers[i]->getRHIResource() == nullptr)
            {
                continue;
            }
            id<MTLSamplerState> s = (__bridge id<MTLSamplerState>)samplers[i]->getRHIResource()->getNativeObject();
            const uint32_t index = startSlot + (uint32_t)i;
            if (vertex)
            {
                [encoder setVertexSamplerState:s atIndex:index];
            }
            else
            {
                [encoder setFragmentSamplerState:s atIndex:index];
            }
        }
    }

    TResult MetalContext::setVSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        if (!mCapabilities.checkConstantBufferRanges(LOG_TAG_METALRENDERER, "setVSConstantBuffers", buffers, ranges, false))
        {
            return T3D_ERR_INVALID_PARAM;
        }
        bindConstantBuffers(mImpl->encoder, true, startSlot, buffers, ranges);
        return T3D_OK;
    }

    TResult MetalContext::setVSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        bindTextures(mImpl->encoder, true, startSlot, buffers);
        return T3D_OK;
    }

    TResult MetalContext::setVSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        bindSamplers(mImpl->encoder, true, startSlot, samplers);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIShaderPtr MetalContext::createPixelShader(ShaderVariant *shader)
    {
        MetalPixelShaderPtr metalShader = MetalPixelShader::create();
        void *fn = compileMSLFunction(shader);
        if (fn == nullptr)
        {
            return nullptr;
        }
        metalShader->setNativeObject(fn);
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
        if (!mCapabilities.checkConstantBufferRanges(LOG_TAG_METALRENDERER, "setPSConstantBuffers", buffers, ranges, false))
        {
            return T3D_ERR_INVALID_PARAM;
        }
        bindConstantBuffers(mImpl->encoder, false, startSlot, buffers, ranges);
        return T3D_OK;
    }

    TResult MetalContext::setPSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        bindTextures(mImpl->encoder, false, startSlot, buffers);
        return T3D_OK;
    }

    TResult MetalContext::setPSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        bindSamplers(mImpl->encoder, false, startSlot, samplers);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIShaderPtr MetalContext::createHullShader(ShaderVariant *) { return MetalHullShader::create(); }
    TResult MetalContext::setHullShader(ShaderVariant *) { return T3D_OK; }
    TResult MetalContext::setHSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) { return T3D_OK; }
    TResult MetalContext::setHSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) { return T3D_OK; }
    TResult MetalContext::setHSSamplers(uint32_t, const Samplers &) { return T3D_OK; }

    RHIShaderPtr MetalContext::createDomainShader(ShaderVariant *) { return MetalDomainShader::create(); }
    TResult MetalContext::setDomainShader(ShaderVariant *) { return T3D_OK; }
    TResult MetalContext::setDSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) { return T3D_OK; }
    TResult MetalContext::setDSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) { return T3D_OK; }
    TResult MetalContext::setDSSamplers(uint32_t, const Samplers &) { return T3D_OK; }

    RHIShaderPtr MetalContext::createGeometryShader(ShaderVariant *) { return MetalGeometryShader::create(); }
    TResult MetalContext::setGeometryShader(ShaderVariant *) { return T3D_OK; }
    TResult MetalContext::setGSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) { return T3D_OK; }
    TResult MetalContext::setGSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) { return T3D_OK; }
    TResult MetalContext::setGSSamplers(uint32_t, const Samplers &) { return T3D_OK; }

    RHIShaderPtr MetalContext::createComputeShader(ShaderVariant *shader)
    {
        MetalComputeShaderPtr metalShader = MetalComputeShader::create();
        void *fn = compileMSLFunction(shader);
        if (fn != nullptr)
        {
            metalShader->setNativeObject(fn);
        }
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
        void *fn = compileMSLFunction(shader);
        if (fn == nullptr)
        {
            return T3D_ERR_METAL_SHADER;
        }

        size_t length = 0;
        const char *code = shader->getBytesCode(length);
        if (code != nullptr && !shader->hasCompiled())
        {
            shader->setBytesCode(code, length);
        }
        return T3D_OK;
    }

    TResult MetalContext::reflectShaderAllBindings(ShaderVariant *, ShaderConstantParams &, ShaderSamplerParams &)
    {
        return T3D_OK;
    }

    TResult MetalContext::reflectSamplerBindings(ShaderVariant *, ShaderSamplerParams &)
    {
        return T3D_OK;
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
        TResult ret = ensureEncoder();
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        ret = bindCurrentPipeline();
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        if (mImpl->ib == nullptr || mImpl->ib->getNativeObject() == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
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
        return T3D_OK;
    }

    TResult MetalContext::renderInstanced(uint32_t vertexCount, uint32_t instanceCount,
        uint32_t startVertex, uint32_t startInstance)
    {
        TResult ret = ensureEncoder();
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        ret = bindCurrentPipeline();
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        [mImpl->encoder drawPrimitives:MetalMapPrimitive(mImpl->primitive)
            vertexStart:startVertex
            vertexCount:vertexCount
            instanceCount:instanceCount
            baseInstance:startInstance];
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
            slot = VBSlot();
        }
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
}
