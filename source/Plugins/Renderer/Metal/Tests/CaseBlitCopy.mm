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

#include "MetalRHIProbeApp.h"
#include "T3DMetalContext.h"
#include "T3DMetalError.h"
#include "T3DMetalPrerequisites.h"
#include "T3DMetalRenderBuffer.h"
#include "T3DMetalWindow.h"

#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#if !__has_feature(objc_arc)
#error "CaseBlitCopy.mm must be compiled with ARC (-fobjc-arc)"
#endif

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        bool CheckCond(bool cond, const char *msg)
        {
            if (!cond)
            {
                fprintf(stderr, "[blit-copy FAIL] %s\n", msg);
                return false;
            }
            return true;
        }

        bool CheckNearU8(uint8_t actual, uint8_t expected, int tol, const char *msg)
        {
            const int diff = std::abs(static_cast<int>(actual) - static_cast<int>(expected));
            if (diff > tol)
            {
                fprintf(stderr, "[blit-copy FAIL] %s (actual=%u, expected=%u, tol=%d)\n",
                    msg, static_cast<unsigned>(actual), static_cast<unsigned>(expected), tol);
                return false;
            }
            return true;
        }

        bool CheckPixelRGBA(const std::vector<uint8_t> &px, uint32_t w, uint32_t x, uint32_t y,
            uint8_t r, uint8_t g, uint8_t b, uint8_t a, int tol, const char *msg)
        {
            const size_t idx = (static_cast<size_t>(y) * w + x) * 4;
            if (idx + 3 >= px.size())
            {
                fprintf(stderr, "[blit-copy FAIL] %s (pixel out of bounds)\n", msg);
                return false;
            }
            return CheckNearU8(px[idx + 0], r, tol, msg)
                && CheckNearU8(px[idx + 1], g, tol, msg)
                && CheckNearU8(px[idx + 2], b, tol, msg)
                && CheckNearU8(px[idx + 3], a, tol, msg);
        }

        Buffer MakeOwnedBuffer(const void *data, size_t size)
        {
            Buffer buf;
            buf.Data = T3D_POD_NEW_ARRAY(uint8_t, size);
            buf.DataSize = size;
            memcpy(buf.Data, data, size);
            return buf;
        }

        ShaderVariantPtr CreateCompiledShader(SHADER_STAGE stage, const char *source)
        {
            ShaderKeyword kw;
            kw.addKeyword("");
            kw.generate();
            ShaderVariantPtr var = ShaderVariant::create(std::move(kw), source, strlen(source));
            if (var == nullptr)
            {
                return nullptr;
            }
            var->setShaderStage(stage);
            var->setLanguage(SHADER_LANGUAGE::kMSL);
            if (T3D_FAILED(var->reflect()) || T3D_FAILED(var->compile()))
            {
                return nullptr;
            }
            return var;
        }

        bool ReadbackNativeTexture(RHIContext *ctx, id<MTLTexture> tex,
            uint32_t mipLevel, uint32_t slice, uint32_t zSlice,
            uint32_t bpp, std::vector<uint8_t> &outData)
        {
            if (ctx == nullptr || tex == nil || tex.sampleCount != 1)
            {
                return false;
            }
            void *nativeQueue = getMetalCommandQueue(ctx);
            if (nativeQueue == nullptr)
            {
                return false;
            }
            id<MTLDevice> device = tex.device;
            id<MTLCommandQueue> queue = (__bridge id<MTLCommandQueue>)nativeQueue;
            const NSUInteger w = TextureSubresource::getMipSize(static_cast<uint32_t>(tex.width), mipLevel);
            const NSUInteger h = TextureSubresource::getMipSize(static_cast<uint32_t>(tex.height), mipLevel);
            const NSUInteger rowBytes = w * bpp;
            const NSUInteger alignedRowBytes = ((rowBytes + 255) / 256) * 256;
            const NSUInteger totalBytes = alignedRowBytes * h;

            id<MTLBuffer> staging = [device newBufferWithLength:totalBytes options:MTLResourceStorageModeShared];
            if (staging == nil)
            {
                return false;
            }

            id<MTLCommandBuffer> cb = [queue commandBuffer];
            id<MTLBlitCommandEncoder> blit = [cb blitCommandEncoder];
            [blit copyFromTexture:tex
                      sourceSlice:slice
                      sourceLevel:mipLevel
                     sourceOrigin:MTLOriginMake(0, 0, zSlice)
                       sourceSize:MTLSizeMake(w, h, 1)
                         toBuffer:staging
                destinationOffset:0
           destinationBytesPerRow:alignedRowBytes
         destinationBytesPerImage:totalBytes];
            [blit endEncoding];
            [cb commit];
            [cb waitUntilCompleted];
            if (cb.status != MTLCommandBufferStatusCompleted)
            {
                return false;
            }

            outData.resize(rowBytes * h);
            const uint8_t *src = static_cast<const uint8_t *>([staging contents]);
            for (NSUInteger y = 0; y < h; ++y)
            {
                memcpy(outData.data() + y * rowBytes, src + y * alignedRowBytes, rowBytes);
            }
            return true;
        }

        bool ReadbackTexture4Bpp(RHIContext *ctx, Texture *texObj, std::vector<uint8_t> &outData,
            uint32_t mipLevel = 0, uint32_t slice = 0, uint32_t zSlice = 0, bool preferResolve = true)
        {
            if (texObj == nullptr || texObj->getPixelBuffer() == nullptr
                || texObj->getPixelBuffer()->getRHIResource() == nullptr)
            {
                return false;
            }
            RHIResourcePtr res = texObj->getPixelBuffer()->getRHIResource();
            void *native = res->getNativeObject();
            if (preferResolve && res->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
            {
                auto *pb2d = static_cast<MetalPixelBuffer2D *>(res.get());
                if (pb2d->getResolveNative() != nullptr)
                {
                    native = pb2d->getResolveNative();
                }
            }
            if (native == nullptr)
            {
                return false;
            }
            return ReadbackNativeTexture(ctx, (__bridge id<MTLTexture>)native, mipLevel, slice, zSlice, 4, outData);
        }

        bool ReadbackLinearBuffer(RHIContext *ctx, RenderBuffer *bufObj, std::vector<uint8_t> &outData, size_t size)
        {
            if (ctx == nullptr || bufObj == nullptr || bufObj->getRHIResource() == nullptr)
            {
                return false;
            }
            RHIResourcePtr res = bufObj->getRHIResource();
            void *native = res->getNativeObject();
            size_t baseOffset = 0;
            if (res->getResourceType() == RHIResource::ResourceType::kVertexBuffer)
            {
                baseOffset = static_cast<MetalVertexBuffer *>(res.get())->getNativeOffset();
            }
            else if (res->getResourceType() == RHIResource::ResourceType::kIndexBuffer)
            {
                baseOffset = static_cast<MetalIndexBuffer *>(res.get())->getNativeOffset();
            }
            else if (res->getResourceType() == RHIResource::ResourceType::kConstantBuffer)
            {
                baseOffset = static_cast<MetalConstantBuffer *>(res.get())->getNativeOffset();
            }
            if (native == nullptr)
            {
                return false;
            }
            id<MTLBuffer> mtlBuf = (__bridge id<MTLBuffer>)native;
            if (mtlBuf.storageMode == MTLStorageModeShared)
            {
                outData.resize(size);
                memcpy(outData.data(), static_cast<const uint8_t *>([mtlBuf contents]) + baseOffset, size);
                return true;
            }
            // Private 缓冲通过同一队列拷到临时共享缓冲读回
            void *nativeQueue = getMetalCommandQueue(ctx);
            if (nativeQueue == nullptr)
            {
                return false;
            }
            id<MTLBuffer> staging = [mtlBuf.device newBufferWithLength:size options:MTLResourceStorageModeShared];
            if (staging == nil)
            {
                return false;
            }
            id<MTLCommandQueue> queue = (__bridge id<MTLCommandQueue>)nativeQueue;
            id<MTLCommandBuffer> cb = [queue commandBuffer];
            id<MTLBlitCommandEncoder> blit = [cb blitCommandEncoder];
            [blit copyFromBuffer:mtlBuf sourceOffset:baseOffset toBuffer:staging destinationOffset:0 size:size];
            [blit endEncoding];
            [cb commit];
            [cb waitUntilCompleted];
            if (cb.status != MTLCommandBufferStatusCompleted)
            {
                return false;
            }
            outData.resize(size);
            memcpy(outData.data(), [staging contents], size);
            return true;
        }

        uint16_t FloatToHalf(float f)
        {
            uint32_t x = 0;
            memcpy(&x, &f, sizeof(x));
            const uint32_t sign = (x >> 16) & 0x8000u;
            int32_t exp = static_cast<int32_t>((x >> 23) & 0xFFu) - 127 + 15;
            uint32_t mant = x & 0x007FFFFFu;
            if (exp <= 0)
            {
                return static_cast<uint16_t>(sign);
            }
            if (exp >= 31)
            {
                return static_cast<uint16_t>(sign | 0x7C00u);
            }
            return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exp) << 10) | (mant >> 13));
        }

        RenderTexturePtr CreateColorRT(const char *name, uint32_t w, uint32_t h, PixelFormat fmt, uint32_t samples = 1)
        {
            return T3D_TEXTURE_MGR.createRenderTexture(name, w, h, fmt, 1, samples, 0, true);
        }

        RenderTexturePtr CreateDepthRT(const char *name, uint32_t w, uint32_t h, PixelFormat fmt = PixelFormat::E_PF_D32_FLOAT, uint32_t samples = 1)
        {
            return T3D_TEXTURE_MGR.createRenderTexture(name, w, h, fmt, 1, samples, 0, true);
        }

        Texture2DPtr CreateTex2D(const char *name, uint32_t w, uint32_t h, PixelFormat fmt,
            const void *initData = nullptr, size_t initBytes = 0, uint32_t mipmaps = 1,
            Usage usage = Usage::kStatic, uint32_t accMode = kCPUWrite)
        {
            Buffer buf = (initData != nullptr && initBytes > 0) ? MakeOwnedBuffer(initData, initBytes) : Buffer{};
            return T3D_TEXTURE_MGR.createTexture2D(name, w, h, fmt, buf, mipmaps, 1, 0, UUID::INVALID, usage, accMode);
        }

        struct SimpleVert
        {
            float pos[3];
        };

        struct ColorCB
        {
            float color[4];
        };

        static const char *kFlatVS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct VSIn { float3 pos [[attribute(0)]]; };\n"
            "struct VSOut { float4 pos [[position]]; };\n"
            "vertex VSOut main0(VSIn in [[stage_in]])\n"
            "{\n"
            "    VSOut o;\n"
            "    o.pos = float4(in.pos, 1.0f);\n"
            "    return o;\n"
            "}\n";

        static const char *kFlatPS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct ColorParams { float4 uColor; };\n"
            "struct PSIn { float4 pos [[position]]; };\n"
            "fragment float4 main0(PSIn in [[stage_in]], constant ColorParams &cb [[buffer(0)]])\n"
            "{\n"
            "    return cb.uColor;\n"
            "}\n";

        struct WindowCaptureState
        {
            bool captured {false};
            uint32_t width {0};
            uint32_t height {0};
            MTLPixelFormat format {MTLPixelFormatInvalid};
            id<MTLBuffer> staging {nil};
            NSUInteger bytesPerRow {0};
        };

        void CaptureWindowPrePresent(void *cmdBufPtr, void *drawableTexPtr, void *userData)
        {
            auto *state = static_cast<WindowCaptureState *>(userData);
            if (state == nullptr || state->captured || cmdBufPtr == nullptr || drawableTexPtr == nullptr)
            {
                return;
            }
            id<MTLCommandBuffer> cb = (__bridge id<MTLCommandBuffer>)cmdBufPtr;
            id<MTLTexture> tex = (__bridge id<MTLTexture>)drawableTexPtr;
            if (cb == nil || tex == nil || tex.framebufferOnly)
            {
                return;
            }
            const NSUInteger w = tex.width;
            const NSUInteger h = tex.height;
            const NSUInteger rowBytes = ((w * 4 + 255) / 256) * 256;
            id<MTLBuffer> staging = [tex.device newBufferWithLength:(rowBytes * h) options:MTLResourceStorageModeShared];
            if (staging == nil)
            {
                return;
            }
            id<MTLBlitCommandEncoder> enc = [cb blitCommandEncoder];
            if (enc == nil)
            {
                return;
            }
            [enc copyFromTexture:tex
                     sourceSlice:0
                     sourceLevel:0
                    sourceOrigin:MTLOriginMake(0, 0, 0)
                      sourceSize:MTLSizeMake(w, h, 1)
                        toBuffer:staging
               destinationOffset:0
          destinationBytesPerRow:rowBytes
        destinationBytesPerImage:(rowBytes * h)];
            [enc endEncoding];

            state->captured = true;
            state->width = static_cast<uint32_t>(w);
            state->height = static_cast<uint32_t>(h);
            state->format = tex.pixelFormat;
            state->staging = staging;
            state->bytesPerRow = rowBytes;
        }

        class BlitCopyProbeCase : public IMetalProbeCase
        {
        public:
            const char *getName() const override { return "blit-copy"; }

            TResult setup(RHIContext *ctx) override
            {
                mWindowRT = RenderTarget::create(T3D_AGENT.getDefaultRenderWindow());
                if (!CheckCond(mWindowRT != nullptr, "window RenderTarget must be created"))
                {
                    return T3D_ERR_FAIL;
                }

                // 准备基础绘制管线（用于验证 MSAA 斜边、pending clear/draw 顺序、copyBuffer 后绘图）
                mVS = CreateCompiledShader(SHADER_STAGE::kVertex, kFlatVS);
                mPS = CreateCompiledShader(SHADER_STAGE::kPixel, kFlatPS);
                if (!CheckCond(mVS != nullptr && mPS != nullptr, "probe flat shaders must compile"))
                {
                    return T3D_ERR_FAIL;
                }

                VertexAttributes attrs(1);
                attrs[0] = VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
                    VertexAttribute::Semantic::E_VAS_POSITION, 0);
                mDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attrs, mVS.get());

                BlendDesc bd;
                mBlend = T3D_RENDER_STATE_MGR.loadBlendState(bd);
                RasterizerDesc rd;
                rd.CullMode = CullingMode::kNone;
                rd.ScissorEnable = true;
                mRaster = T3D_RENDER_STATE_MGR.loadRasterizerState(rd);
                DepthStencilDesc dsd;
                dsd.DepthTestEnable = false;
                dsd.DepthWriteEnable = false;
                mDepthOff = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsd);

                // 1. 四色角标 + 灰阶测试纹理（16x16 RGBA8，外圈 2px 品红哨兵 (255,0,255,255)，内 12x12 四色象限）
                std::vector<uint8_t> quadPixels(16 * 16 * 4, 0);
                for (uint32_t y = 0; y < 16; ++y)
                {
                    for (uint32_t x = 0; x < 16; ++x)
                    {
                        uint8_t *p = &quadPixels[(y * 16 + x) * 4];
                        if (x < 2 || x >= 14 || y < 2 || y >= 14)
                        {
                            // 外圈哨兵：品红 (255, 0, 255, 255)，用于验证线性采样 UV clamp 不漏采哨兵
                            p[0] = 255; p[1] = 0; p[2] = 255; p[3] = 255;
                        }
                        else
                        {
                            const bool right = (x >= 8);
                            const bool bottom = (y >= 8);
                            if (!right && !bottom)      { p[0] = 255; p[1] = 0;   p[2] = 0;   p[3] = 255; } // 左上红
                            else if (right && !bottom)  { p[0] = 0;   p[1] = 255; p[2] = 0;   p[3] = 255; } // 右上绿
                            else if (!right && bottom)  { p[0] = 0;   p[1] = 0;   p[2] = 255; p[3] = 255; } // 左下蓝
                            else                        { p[0] = 160; p[1] = 160; p[2] = 160; p[3] = 255; } // 右下灰阶
                        }
                    }
                }
                mQuadSrcTex = CreateTex2D("BC_QuadSrc", 16, 16, PixelFormat::E_PF_R8G8B8A8, quadPixels.data(), quadPixels.size());

                // 32x32 四色源纹理（用于缩小到 16x16）
                std::vector<uint8_t> quad32Pixels(32 * 32 * 4, 0);
                for (uint32_t y = 0; y < 32; ++y)
                {
                    for (uint32_t x = 0; x < 32; ++x)
                    {
                        uint8_t *p = &quad32Pixels[(y * 32 + x) * 4];
                        const bool right = (x >= 16);
                        const bool bottom = (y >= 16);
                        if (!right && !bottom)      { p[0] = 240; p[1] = 10;  p[2] = 20;  p[3] = 255; }
                        else if (right && !bottom)  { p[0] = 20;  p[1] = 230; p[2] = 30;  p[3] = 255; }
                        else if (!right && bottom)  { p[0] = 10;  p[1] = 40;  p[2] = 220; p[3] = 255; }
                        else                        { p[0] = 128; p[1] = 128; p[2] = 128; p[3] = 255; }
                    }
                }
                mQuad32SrcTex = CreateTex2D("BC_Quad32Src", 32, 32, PixelFormat::E_PF_R8G8B8A8, quad32Pixels.data(), quad32Pixels.size());

                // 窗口呈现用 BGRA8 纹理（16x16）
                std::vector<uint8_t> winSrcPixels(16 * 16 * 4, 0);
                for (uint32_t i = 0; i < 16 * 16; ++i)
                {
                    winSrcPixels[i * 4 + 0] = 40;
                    winSrcPixels[i * 4 + 1] = 200;
                    winSrcPixels[i * 4 + 2] = 60;
                    winSrcPixels[i * 4 + 3] = 255;
                }
                mWinSrcTex = CreateTex2D("BC_WinSrc", 16, 16, PixelFormat::E_PF_B8G8R8A8, winSrcPixels.data(), winSrcPixels.size());

                // 2. Blit 目标 RT / Tex
                mBlitNativeDstTex = CreateTex2D("BC_BlitNativeDst", 16, 16, PixelFormat::E_PF_R8G8B8A8);
                mBlitUpDstRT = CreateColorRT("BC_BlitUpDstRT", 32, 32, PixelFormat::E_PF_B8G8R8A8);
                mBlitDownDstRT = CreateColorRT("BC_BlitDownDstRT", 16, 16, PixelFormat::E_PF_B8G8R8A8);
                mBlitSubDstRT = CreateColorRT("BC_BlitSubDstRT", 32, 32, PixelFormat::E_PF_B8G8R8A8);
                mBlitPendingSrcRT = CreateColorRT("BC_BlitPendingSrcRT", 16, 16, PixelFormat::E_PF_R8G8B8A8);
                mBlitPendingDstTex = CreateTex2D("BC_BlitPendingDstTex", 16, 16, PixelFormat::E_PF_R8G8B8A8);

                // 3. sRGB 与浮点纹理
                std::vector<uint8_t> srgb128(16 * 16 * 4);
                for (uint32_t i = 0; i < 16 * 16; ++i)
                {
                    srgb128[i * 4 + 0] = 128; srgb128[i * 4 + 1] = 128; srgb128[i * 4 + 2] = 128; srgb128[i * 4 + 3] = 255;
                }
                mSrgbSrcTex = CreateTex2D("BC_SrgbSrc", 16, 16, PixelFormat::E_PF_R8G8B8A8_SRGB, srgb128.data(), srgb128.size());
                mSrgbSameDstTex = CreateTex2D("BC_SrgbSameDst", 16, 16, PixelFormat::E_PF_R8G8B8A8_SRGB);
                mSrgbDecodeDstRT = CreateColorRT("BC_SrgbDecodeDstRT", 16, 16, PixelFormat::E_PF_R8G8B8A8);
                mSrgbEncodeDstRT = CreateColorRT("BC_SrgbEncodeDstRT", 16, 16, PixelFormat::E_PF_R8G8B8A8_SRGB);

                std::vector<uint16_t> fp16Data(16 * 16 * 4);
                const uint16_t hR = FloatToHalf(0.5f);
                const uint16_t hG = FloatToHalf(0.25f);
                const uint16_t hB = FloatToHalf(1.5f); // 超过 1.0 验证无色调映射仅 clamp
                const uint16_t hA = FloatToHalf(1.0f);
                for (uint32_t i = 0; i < 16 * 16; ++i)
                {
                    fp16Data[i * 4 + 0] = hR; fp16Data[i * 4 + 1] = hG; fp16Data[i * 4 + 2] = hB; fp16Data[i * 4 + 3] = hA;
                }
                mFloatSrcTex = CreateTex2D("BC_FloatSrc", 16, 16, PixelFormat::E_PF_R16G16B16A16_FLOAT,
                    fp16Data.data(), fp16Data.size() * sizeof(uint16_t));
                mFloatDstRT = CreateColorRT("BC_FloatDstRT", 16, 16, PixelFormat::E_PF_B8G8R8A8);

                // 4. 整数纹理（R32_UINT）
                std::vector<uint32_t> uintData(16 * 16);
                for (uint32_t i = 0; i < 16 * 16; ++i)
                {
                    uintData[i] = 0x12340000u + i;
                }
                mUintSrcTex = CreateTex2D("BC_UintSrc", 16, 16, PixelFormat::E_PF_R32_UINT,
                    uintData.data(), uintData.size() * sizeof(uint32_t));
                mUintDstTex = CreateTex2D("BC_UintDst", 16, 16, PixelFormat::E_PF_R32_UINT);
                mUintScaledDstRT = CreateColorRT("BC_UintScaledDstRT", 32, 32, PixelFormat::E_PF_R32_UINT);

                // 5. 4x MSAA 颜色 RT（A 绘斜边三角形，B 用于 copyTexture 原图复制 + Resolve 失效验证）
                mMsaaSrcRT = CreateColorRT("BC_MsaaSrcRT", 32, 32, PixelFormat::E_PF_R8G8B8A8, 4);
                mMsaaCopyDstRT = CreateColorRT("BC_MsaaCopyDstRT", 32, 32, PixelFormat::E_PF_R8G8B8A8, 4);
                mMsaaBlitDstHwRT = CreateColorRT("BC_MsaaBlitDstHwRT", 32, 32, PixelFormat::E_PF_R8G8B8A8, 1);
                mMsaaBlitDstFallbackRT = CreateColorRT("BC_MsaaBlitDstFallbackRT", 32, 32, PixelFormat::E_PF_R8G8B8A8, 1);
                mMsaaAfterCopyBlitDstRT = CreateColorRT("BC_MsaaAfterCopyBlitDstRT", 32, 32, PixelFormat::E_PF_R8G8B8A8, 1);

                // 6. 负测用资源：不可变、深度、3D、Cubemap、2-mip
                mImmutableTex = CreateTex2D("BC_ImmutableTex", 16, 16, PixelFormat::E_PF_R8G8B8A8,
                    quadPixels.data(), quadPixels.size(), 1, Usage::kImmutable, kCPUNone);
                mDepthSrcRT = CreateDepthRT("BC_DepthSrcRT", 16, 16, PixelFormat::E_PF_D32_FLOAT, 1);
                mDepthDstRT = CreateDepthRT("BC_DepthDstRT", 16, 16, PixelFormat::E_PF_D32_FLOAT, 1);
                mDepthScaledDstRT = CreateDepthRT("BC_DepthScaledDstRT", 32, 32, PixelFormat::E_PF_D32_FLOAT, 1);

                {
                    std::vector<uint8_t> vol(4 * 4 * 4 * 4);
                    for (uint32_t z = 0; z < 4; ++z)
                    {
                        for (uint32_t i = 0; i < 16; ++i)
                        {
                            uint8_t *p = &vol[(z * 16 + i) * 4];
                            p[0] = static_cast<uint8_t>(20 + z * 50);
                            p[1] = static_cast<uint8_t>(10 + i * 10);
                            p[2] = 99;
                            p[3] = 255;
                        }
                    }
                    mTex3DSrc = T3D_TEXTURE_MGR.createTexture3D("BC_Tex3DSrc", 4, 4, 4, PixelFormat::E_PF_R8G8B8A8,
                        Buffer{}, 1, Usage::kStatic, kCPUWrite);
                    mTex3DDst = T3D_TEXTURE_MGR.createTexture3D("BC_Tex3DDst", 4, 4, 4, PixelFormat::E_PF_R8G8B8A8,
                        Buffer{}, 1, Usage::kStatic, kCPUWrite);
                    if (mTex3DSrc != nullptr && mTex3DSrc->getPixelBuffer() != nullptr
                        && mTex3DSrc->getPixelBuffer()->getRHIResource() != nullptr)
                    {
                        id<MTLTexture> t3 = (__bridge id<MTLTexture>)mTex3DSrc->getPixelBuffer()->getRHIResource()->getNativeObject();
                        if (t3 != nil)
                        {
                            [t3 replaceRegion:MTLRegionMake3D(0, 0, 0, 4, 4, 4)
                                  mipmapLevel:0
                                        slice:0
                                    withBytes:vol.data()
                                  bytesPerRow:(4 * 4)
                                bytesPerImage:(4 * 4 * 4)];
                        }
                    }
                }
                {
                    std::vector<uint8_t> cube(6 * 8 * 8 * 4);
                    for (uint32_t f = 0; f < 6; ++f)
                    {
                        for (uint32_t i = 0; i < 64; ++i)
                        {
                            uint8_t *p = &cube[(f * 64 + i) * 4];
                            p[0] = static_cast<uint8_t>(30 + f * 35);
                            p[1] = static_cast<uint8_t>(200 - f * 20);
                            p[2] = static_cast<uint8_t>(50 + f * 25);
                            p[3] = 255;
                        }
                    }
                    mCubeSrc = T3D_TEXTURE_MGR.createCubemap("BC_CubeSrc", 8, 8, PixelFormat::E_PF_R8G8B8A8,
                        Buffer{}, 1, 1, 0, UUID::INVALID, Usage::kStatic, kCPUWrite);
                    mCubeDst = T3D_TEXTURE_MGR.createCubemap("BC_CubeDst", 8, 8, PixelFormat::E_PF_R8G8B8A8,
                        Buffer{}, 1, 1, 0, UUID::INVALID, Usage::kStatic, kCPUWrite);
                    if (mCubeSrc != nullptr && mCubeSrc->getPixelBuffer() != nullptr
                        && mCubeSrc->getPixelBuffer()->getRHIResource() != nullptr)
                    {
                        id<MTLTexture> tc = (__bridge id<MTLTexture>)mCubeSrc->getPixelBuffer()->getRHIResource()->getNativeObject();
                        if (tc != nil)
                        {
                            for (uint32_t f = 0; f < 6; ++f)
                            {
                                [tc replaceRegion:MTLRegionMake2D(0, 0, 8, 8)
                                      mipmapLevel:0
                                            slice:f
                                        withBytes:(cube.data() + f * 8 * 8 * 4)
                                      bytesPerRow:(8 * 4)
                                    bytesPerImage:(8 * 8 * 4)];
                            }
                        }
                    }
                }

                // 7. copyTexture 顺序与多 mip / 子区域测试资源
                mOrderRT = CreateColorRT("BC_OrderRT", 32, 32, PixelFormat::E_PF_R8G8B8A8);
                mOrderCopyAfterClear = CreateTex2D("BC_OrderCopyClear", 32, 32, PixelFormat::E_PF_R8G8B8A8);
                mOrderCopyAfterDraw = CreateTex2D("BC_OrderCopyDraw", 32, 32, PixelFormat::E_PF_R8G8B8A8);

                mMipSrcTex = CreateTex2D("BC_MipSrc", 16, 16, PixelFormat::E_PF_R8G8B8A8, nullptr, 0, 2);
                mMipDstTex = CreateTex2D("BC_MipDst", 16, 16, PixelFormat::E_PF_R8G8B8A8, nullptr, 0, 2);
                {
                    std::vector<uint8_t> m0(16 * 16 * 4, 0);
                    for (uint32_t i = 0; i < 16 * 16; ++i)
                    {
                        m0[i * 4 + 0] = 11; m0[i * 4 + 1] = 22; m0[i * 4 + 2] = 33; m0[i * 4 + 3] = 255;
                    }
                    std::vector<uint8_t> m1(8 * 8 * 4, 0);
                    for (uint32_t i = 0; i < 8 * 8; ++i)
                    {
                        m1[i * 4 + 0] = 77; m1[i * 4 + 1] = 88; m1[i * 4 + 2] = 99; m1[i * 4 + 3] = 255;
                    }
                    ctx->updateTexture(mMipSrcTex->getPixelBuffer(), 0, 0, TextureBox{0, 0, 0, 16, 16, 1}, m0.data(), 16 * 4, 0);
                    ctx->updateTexture(mMipSrcTex->getPixelBuffer(), 1, 0, TextureBox{0, 0, 0, 8, 8, 1}, m1.data(), 8 * 4, 0);
                }

                // 子区域拷贝目标预填哨兵 (200, 100, 50, 255)
                std::vector<uint8_t> subBoxInit(32 * 32 * 4);
                for (uint32_t i = 0; i < 32 * 32; ++i)
                {
                    subBoxInit[i * 4 + 0] = 200; subBoxInit[i * 4 + 1] = 100; subBoxInit[i * 4 + 2] = 50; subBoxInit[i * 4 + 3] = 255;
                }
                mSubBoxDstTex = CreateTex2D("BC_SubBoxDst", 32, 32, PixelFormat::E_PF_R8G8B8A8, subBoxInit.data(), subBoxInit.size());

                // 帧外操作目标
                mOutOfFrameBlitDstRT = CreateColorRT("BC_OofBlitDstRT", 32, 32, PixelFormat::E_PF_B8G8R8A8);
                mOutOfFrameCopyDstTex = CreateTex2D("BC_OofCopyDst", 16, 16, PixelFormat::E_PF_R8G8B8A8);

                // 8. 绘图用 VB / CB 与 copyBuffer 测试缓冲
                const SimpleVert fullTri[3] = {
                    { { -1.0f, -1.0f, 0.0f } },
                    { {  3.0f, -1.0f, 0.0f } },
                    { { -1.0f,  3.0f, 0.0f } },
                };
                const SimpleVert diagTri[3] = {
                    { { -1.0f, -1.0f, 0.0f } },
                    { {  1.0f, -1.0f, 0.0f } },
                    { { -1.0f,  1.0f, 0.0f } },
                };
                mFullTriVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(SimpleVert), 3,
                    MakeOwnedBuffer(fullTri, sizeof(fullTri)), MemoryType::kVRAM, Usage::kStatic, kCPUWrite);
                mDiagTriVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(SimpleVert), 3,
                    MakeOwnedBuffer(diagTri, sizeof(diagTri)), MemoryType::kVRAM, Usage::kStatic, kCPUWrite);
                const ColorCB initCB { { 0.0f, 0.0f, 0.0f, 1.0f } };
                mDrawCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer("ColorParams", 0,
                    MakeOwnedBuffer(&initCB, sizeof(initCB)), MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);

                // copyBuffer 绘图验证：源 VB 带 16 字节前缀 + 36 字节顶点 + 12 字节后缀 = 64 字节
                std::vector<uint8_t> srcVBBytes(64, 0x33);
                memcpy(srcVBBytes.data() + 16, fullTri, sizeof(fullTri));
                std::vector<uint8_t> sentinelVBBytes(80, 0xA5);
                mCopySrcVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(1, 64,
                    MakeOwnedBuffer(srcVBBytes.data(), srcVBBytes.size()), MemoryType::kVRAM, Usage::kStatic, kCPUWrite);
                mCopyDstVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(1, 80,
                    MakeOwnedBuffer(sentinelVBBytes.data(), sentinelVBBytes.size()), MemoryType::kVRAM, Usage::kStatic, kCPUWrite);

                const ColorCB copyColor { { 0.25f, 0.75f, 0.5f, 1.0f } };
                mCopySrcCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer("ColorParamsSrc", 0,
                    MakeOwnedBuffer(&copyColor, sizeof(copyColor)), MemoryType::kVRAM, Usage::kStatic, kCPUWrite);
                const ColorCB zeroColor { { 0.0f, 0.0f, 0.0f, 1.0f } };
                mCopyDstCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer("ColorParamsDst", 0,
                    MakeOwnedBuffer(&zeroColor, sizeof(zeroColor)), MemoryType::kVRAM, Usage::kStatic, kCPUWrite);
                mCopyDrawRT = CreateColorRT("BC_CopyDrawRT", 16, 16, PixelFormat::E_PF_R8G8B8A8);

                // Immutable 目标缓冲（负测）
                mImmutableVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(1, 64,
                    MakeOwnedBuffer(srcVBBytes.data(), srcVBBytes.size()), MemoryType::kVRAM, Usage::kImmutable, kCPUNone);

                // Private 缓冲夹具：Shared -> Private1 -> Private2 -> SharedOut
                std::vector<uint8_t> privPattern(256, 0);
                for (uint32_t i = 0; i < 256; ++i)
                {
                    privPattern[i] = static_cast<uint8_t>((i * 37u + 13u) & 0xFFu);
                }
                std::vector<uint8_t> privOutInit(256, 0xCC);
                mPrivSrcVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(1, 256,
                    MakeOwnedBuffer(privPattern.data(), privPattern.size()), MemoryType::kVRAM, Usage::kStatic, kCPUWrite);
                mPrivMid1VB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(1, 256,
                    MakeOwnedBuffer(privOutInit.data(), privOutInit.size()), MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                mPrivMid2VB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(1, 256,
                    MakeOwnedBuffer(privOutInit.data(), privOutInit.size()), MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                mPrivOutInFrameVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(1, 256,
                    MakeOwnedBuffer(privOutInit.data(), privOutInit.size()), MemoryType::kVRAM, Usage::kStatic, kCPUWrite);
                mPrivOutOutFrameVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(1, 256,
                    MakeOwnedBuffer(privOutInit.data(), privOutInit.size()), MemoryType::kVRAM, Usage::kStatic, kCPUWrite);
                if (T3D_FAILED(replaceMetalBufferWithPrivateForTest(ctx, mPrivMid1VB.get(), 256))
                    || T3D_FAILED(replaceMetalBufferWithPrivateForTest(ctx, mPrivMid2VB.get(), 256)))
                {
                    return T3D_ERR_FAIL;
                }

                // 同缓冲非重叠与重叠测试
                std::vector<uint8_t> sameBufInit(64, 0);
                for (uint32_t i = 0; i < 16; ++i)
                {
                    sameBufInit[i] = static_cast<uint8_t>(0x10 + i);
                }
                mSameBufVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(1, 64,
                    MakeOwnedBuffer(sameBufInit.data(), sameBufInit.size()), MemoryType::kVRAM, Usage::kStatic, kCPUWrite);

                if (!CheckCond(mQuadSrcTex != nullptr && mBlitUpDstRT != nullptr && mMsaaSrcRT != nullptr
                    && mTex3DSrc != nullptr && mCubeSrc != nullptr && mCopySrcVB != nullptr,
                    "all probe test resources must be created"))
                {
                    return T3D_ERR_FAIL;
                }

                resetMetalDiagnostics(ctx);
                setMetalPrePresentCallback(ctx, &CaptureWindowPrePresent, &mWindowCapture);
                return T3D_OK;
            }

            TResult record(RHIContext *ctx) override
            {
                auto drawSolid = [&](RenderTarget *rt, VertexBuffer *vb, uint32_t vbOffset,
                    ConstantBuffer *cb, float r, float g, float b, float a,
                    bool updateCB, bool setState) -> TResult
                {
                    if (updateCB)
                    {
                        ColorCB c { { r, g, b, a } };
                        Buffer view;
                        view.Data = reinterpret_cast<uint8_t *>(&c);
                        view.DataSize = sizeof(c);
                        TResult wr = ctx->writeBuffer(cb, view, true, 0);
                        if (T3D_FAILED(wr))
                        {
                            return wr;
                        }
                    }
                    if (setState)
                    {
                        if (T3D_FAILED(ctx->setRenderTarget(rt))) return T3D_ERR_FAIL;
                        ctx->setBlendState(mBlend);
                        ctx->setRasterizerState(mRaster);
                        ctx->setDepthStencilState(mDepthOff);
                        ctx->setVertexDeclaration(mDecl);
                        ctx->setVertexShader(mVS);
                        ctx->setPixelShader(mPS);
                        ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                        VertexBuffers vbs { vb };
                        VertexStrides strides { sizeof(SimpleVert) };
                        VertexOffsets offsets { vbOffset };
                        ctx->setVertexBuffers(0, vbs, strides, offsets);
                        ConstantBuffers cbs { cb };
                        ctx->setPSConstantBuffers(0, cbs);
                    }
                    return ctx->render(3, 0);
                };

                // =============================================================
                // A. Blit 四个重载 + 原生复制 / 缩放 / 跨格式 / 哨兵保护
                // =============================================================
                // A1. Tex -> Tex 同格式等大原生复制
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(mQuadSrcTex.get(), mBlitNativeDstTex.get())),
                    "A1 blit(Tex, Tex) same-size same-format native copy"))
                {
                    return T3D_ERR_FAIL;
                }

                // A2. Tex -> RT 放大 + RGBA8 -> BGRA8 跨格式（16x16 -> 32x32）
                RenderTargetPtr upDstRT = RenderTarget::create(mBlitUpDstRT);
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(mQuadSrcTex.get(), upDstRT.get())),
                    "A2 blit(Tex, RT) upscale + RGBA8->BGRA8"))
                {
                    return T3D_ERR_FAIL;
                }

                // A3. Tex -> RT 缩小 + RGBA8 -> BGRA8 跨格式（32x32 -> 16x16）
                RenderTargetPtr downDstRT = RenderTarget::create(mBlitDownDstRT);
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(mQuad32SrcTex.get(), downDstRT.get())),
                    "A3 blit(Tex, RT) downscale + RGBA8->BGRA8"))
                {
                    return T3D_ERR_FAIL;
                }

                // A4. 局部子矩形 Blit：源切出内 12x12（避开外圈品红哨兵）并写到目标 (6,6) 处（目标先清为紫红哨兵）
                // 使用 size.z = 1.0f 同步覆盖 Core resolveForPostprocess 对 2D 切片深度的真实传参
                RenderTargetPtr subDstRT = RenderTarget::create(mBlitSubDstRT);
                ctx->setRenderTarget(subDstRT);
                ctx->clearColor(ColorRGBA(0.8f, 0.2f, 0.6f, 1.0f)); // 紫红哨兵
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(mQuadSrcTex.get(), subDstRT.get(),
                    Vector3(2.0f, 2.0f, 0.0f), Vector3(12.0f, 12.0f, 1.0f), Vector3(6.0f, 6.0f, 0.0f))),
                    "A4 blit(Tex, RT) sub-rect with srcOffset/dstOffset, depth=1 and sentinel preservation"))
                {
                    return T3D_ERR_FAIL;
                }

                // A5. RT -> Tex（先只 clearColor 待清除，立即 blit(RT, Tex)）
                RenderTargetPtr pendSrcRT = RenderTarget::create(mBlitPendingSrcRT);
                ctx->setRenderTarget(pendSrcRT);
                ctx->clearColor(ColorRGBA(0.0f, 0.5f, 1.0f, 1.0f));
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(pendSrcRT.get(), mBlitPendingDstTex.get())),
                    "A5 blit(RT, Tex) after pending clear only"))
                {
                    return T3D_ERR_FAIL;
                }

                // A6. sRGB 解码、编码、同格式不转码，以及 RGBA16F -> BGRA8 无色调映射
                RenderTargetPtr srgbDecodeRT = RenderTarget::create(mSrgbDecodeDstRT);
                RenderTargetPtr srgbEncodeRT = RenderTarget::create(mSrgbEncodeDstRT);
                RenderTargetPtr floatDstRT = RenderTarget::create(mFloatDstRT);
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(mSrgbSrcTex.get(), mSrgbSameDstTex.get())),
                    "A6a blit sRGB->sRGB native copy"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(mSrgbSrcTex.get(), srgbDecodeRT.get())),
                    "A6b blit sRGB->UNORM decode"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(srgbDecodeRT.get(), srgbEncodeRT.get())),
                    "A6c blit(RT, RT) UNORM->sRGB encode"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(mFloatSrcTex.get(), floatDstRT.get())),
                    "A6d blit RGBA16F->BGRA8 float conversion"))
                {
                    return T3D_ERR_FAIL;
                }

                // A7. 整数格式 R32_UINT 等大同格式精确复制
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(mUintSrcTex.get(), mUintDstTex.get())),
                    "A7 blit R32_UINT same-size same-format exact copy"))
                {
                    return T3D_ERR_FAIL;
                }

                // =============================================================
                // B. 真实 4x MSAA 斜边三角形 Resolve 后 Blit（硬件 Resolve + Fallback Resolve）
                // =============================================================
                RenderTargetPtr msaaSrcRT = RenderTarget::create(mMsaaSrcRT);
                RenderTargetPtr msaaCopyDstRT = RenderTarget::create(mMsaaCopyDstRT);
                RenderTargetPtr msaaHwDstRT = RenderTarget::create(mMsaaBlitDstHwRT);
                RenderTargetPtr msaaFbDstRT = RenderTarget::create(mMsaaBlitDstFallbackRT);
                RenderTargetPtr msaaAfterCopyDstRT = RenderTarget::create(mMsaaAfterCopyBlitDstRT);

                // 硬件 Resolve 路径：清黑 + 绘白色斜边三角形
                ctx->setRenderTarget(msaaSrcRT);
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->setScissorRect(0, 0, 32, 32);
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                if (!CheckCond(T3D_SUCCEEDED(drawSolid(msaaSrcRT.get(), mDiagTriVB.get(), 0, mDrawCB.get(),
                    1.0f, 1.0f, 1.0f, 1.0f, true, true)), "B1 draw diagonal triangle to 4x MSAA RT"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(msaaSrcRT.get(), msaaHwDstRT.get())),
                    "B2 blit(4x MSAA RT, single RT) via hardware resolve"))
                {
                    return T3D_ERR_FAIL;
                }

                // Fallback Resolve 路径：强制禁用 StoreAndMultisampleResolve，绘制后直接 blit
                MetalFaultInjectionConfig fi {};
                fi.forceDisableStoreAndResolve = true;
                setMetalFaultInjection(ctx, fi);
                ctx->setRenderTarget(msaaSrcRT);
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->setScissorRect(0, 0, 32, 32);
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                if (!CheckCond(T3D_SUCCEEDED(drawSolid(msaaSrcRT.get(), mDiagTriVB.get(), 0, mDrawCB.get(),
                    1.0f, 1.0f, 1.0f, 1.0f, true, true)), "B3 draw diagonal triangle to 4x MSAA RT (fallback)"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(msaaSrcRT.get(), msaaFbDstRT.get())),
                    "B4 blit(4x MSAA RT, single RT) via fallback resolve"))
                {
                    return T3D_ERR_FAIL;
                }
                setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});

                // 先把 msaaCopyDstRT 清为纯蓝并触发一次同步 Resolve，再通过 copyTexture 覆写其原图并验证 Resolve 失效
                ctx->setRenderTarget(msaaCopyDstRT);
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 1.0f, 1.0f));
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(msaaCopyDstRT.get(), msaaAfterCopyDstRT.get())),
                    "B5 prime msaaCopyDstRT resolve with blue"))
                {
                    return T3D_ERR_FAIL;
                }
                // 负测：blit 目标不能是 MSAA（必须拒绝，且不能篡改 msaaCopyDstRT 的 Resolve）
                if (!CheckCond(T3D_FAILED(ctx->blit(mQuad32SrcTex.get(), msaaCopyDstRT.get())),
                    "B6 negative: blit into MSAA destination must fail"))
                {
                    return T3D_ERR_FAIL;
                }
                // 用 copyTexture 将 msaaSrcRT（斜边三角形）原图复制到 msaaCopyDstRT，应立即使旧纯蓝 Resolve 失效
                if (!CheckCond(T3D_SUCCEEDED(ctx->copyTexture(mMsaaSrcRT->getPixelBuffer(), mMsaaCopyDstRT->getPixelBuffer())),
                    "B7 copyTexture 4x MSAA raw texture A -> B"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(msaaCopyDstRT.get(), msaaAfterCopyDstRT.get())),
                    "B8 blit from msaaCopyDstRT after copyTexture must re-resolve new content"))
                {
                    return T3D_ERR_FAIL;
                }

                // =============================================================
                // C. copyTexture 命令顺序、状态隔离与多资源维度
                // =============================================================
                RenderTargetPtr orderRT = RenderTarget::create(mOrderRT);
                ctx->setRenderTarget(orderRT);
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA(0.0f, 1.0f, 1.0f, 1.0f)); // cyan pending clear
                // 顺序 1：仅有待清除时直接 copyTexture（必须先落实清屏再拷贝）
                if (!CheckCond(T3D_SUCCEEDED(ctx->copyTexture(mOrderRT->getPixelBuffer(), mOrderCopyAfterClear->getPixelBuffer())),
                    "C1 copyTexture immediately after pending clear"))
                {
                    return T3D_ERR_FAIL;
                }
                // 顺序 2：带局部裁剪矩形绘制绿色（仅覆写左半边 [0..16)），然后 copyTexture
                ctx->setScissorRect(0, 0, 16, 32);
                if (!CheckCond(T3D_SUCCEEDED(drawSolid(orderRT.get(), mFullTriVB.get(), 0, mDrawCB.get(),
                    0.0f, 1.0f, 0.0f, 1.0f, true, true)), "C2 draw green left half with scissor"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(T3D_SUCCEEDED(ctx->copyTexture(mOrderRT->getPixelBuffer(), mOrderCopyAfterDraw->getPixelBuffer())),
                    "C3 copyTexture immediately after active draw"))
                {
                    return T3D_ERR_FAIL;
                }
                // 顺序 3：不重设 PSO / 视口 / 裁剪 / 顶点绑定，直接改色再画一次，验证 copyTexture 未污染用户状态
                if (!CheckCond(T3D_SUCCEEDED(drawSolid(orderRT.get(), mFullTriVB.get(), 0, mDrawCB.get(),
                    1.0f, 0.0f, 0.0f, 1.0f, true, false)), "C4 redraw red reusing preserved user state after copyTexture"))
                {
                    return T3D_ERR_FAIL;
                }
                ctx->setScissorRect(0, 0, 32, 32);

                // 多 mip 整资源拷贝
                TextureSubresource allMips;
                allMips.mipLevel = 0;
                allMips.mipCount = 2;
                allMips.firstSlice = 0;
                allMips.sliceCount = 1;
                if (!CheckCond(T3D_SUCCEEDED(ctx->copyTexture(mMipSrcTex->getPixelBuffer(), mMipDstTex->getPixelBuffer(), allMips, allMips)),
                    "C5 copyTexture multi-mip 2-level copy"))
                {
                    return T3D_ERR_FAIL;
                }
                // 子区域 + dstX/dstY 拷贝（从 mQuadSrcTex 内部 (2,2,12x12) 拷到 mSubBoxDstTex 的 (8,10)）
                if (!CheckCond(T3D_SUCCEEDED(ctx->copyTexture(mQuadSrcTex->getPixelBuffer(), mSubBoxDstTex->getPixelBuffer(),
                    TextureSubresource(), TextureSubresource(), TextureBox{2, 2, 0, 12, 12, 1}, 8, 10, 0)),
                    "C6 copyTexture sub-box with dstX/dstY"))
                {
                    return T3D_ERR_FAIL;
                }
                // 3D 与 Cubemap 拷贝
                if (!CheckCond(T3D_SUCCEEDED(ctx->copyTexture(mTex3DSrc->getPixelBuffer(), mTex3DDst->getPixelBuffer())),
                    "C7 copyTexture 3D texture"))
                {
                    return T3D_ERR_FAIL;
                }
                TextureSubresource allFaces;
                allFaces.mipLevel = 0;
                allFaces.mipCount = 1;
                allFaces.firstSlice = 0;
                allFaces.sliceCount = 6;
                if (!CheckCond(T3D_SUCCEEDED(ctx->copyTexture(mCubeSrc->getPixelBuffer(), mCubeDst->getPixelBuffer(), allFaces, allFaces)),
                    "C8 copyTexture cubemap 6 faces"))
                {
                    return T3D_ERR_FAIL;
                }
                // 深度整层拷贝
                RenderTargetPtr depthSrcRT = RenderTarget::create(mDepthSrcRT);
                ctx->setRenderTarget(depthSrcRT);
                ctx->clearDepth(0.5f);
                if (!CheckCond(T3D_SUCCEEDED(ctx->copyTexture(mDepthSrcRT->getPixelBuffer(), mDepthDstRT->getPixelBuffer())),
                    "C9 copyTexture depth texture full subresource"))
                {
                    return T3D_ERR_FAIL;
                }

                // =============================================================
                // D. copyBuffer 帧内（VB/CB 绘图验证 + 哨兵 + Private 缓冲 + 空范围 + 非重叠同缓冲）
                // =============================================================
                // D1. 带偏移复制 VB（16..52 -> 16..52，前后保持 0xA5 哨兵）
                if (!CheckCond(T3D_SUCCEEDED(ctx->copyBuffer(mCopySrcVB.get(), mCopyDstVB.get(), 16, sizeof(SimpleVert) * 3, 16)),
                    "D1 copyBuffer VB with srcOffset and dstOffset"))
                {
                    return T3D_ERR_FAIL;
                }
                // D2. size=0 复制整段 CB
                if (!CheckCond(T3D_SUCCEEDED(ctx->copyBuffer(mCopySrcCB.get(), mCopyDstCB.get(), 0, 0, 0)),
                    "D2 copyBuffer CB with size=0"))
                {
                    return T3D_ERR_FAIL;
                }
                // D3. 使用复制后的 VB（offset=16）与 CB 真正绘制三角形到 mCopyDrawRT
                RenderTargetPtr copyDrawRT = RenderTarget::create(mCopyDrawRT);
                ctx->setRenderTarget(copyDrawRT);
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->setScissorRect(0, 0, 16, 16);
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                if (!CheckCond(T3D_SUCCEEDED(drawSolid(copyDrawRT.get(), mCopyDstVB.get(), 16, mCopyDstCB.get(),
                    0.0f, 0.0f, 0.0f, 0.0f, false, true)), "D3 render triangle using copied VB and CB"))
                {
                    return T3D_ERR_FAIL;
                }
                // D4. 合法空范围（srcOffset == cap, size == 0）
                if (!CheckCond(T3D_SUCCEEDED(ctx->copyBuffer(mCopySrcVB.get(), mCopyDstVB.get(), 64, 0, 0)),
                    "D4 copyBuffer legal empty range (no-op)"))
                {
                    return T3D_ERR_FAIL;
                }
                // D5. 同缓冲非重叠复制 [0..16) -> [32..48)
                if (!CheckCond(T3D_SUCCEEDED(ctx->copyBuffer(mSameBufVB.get(), mSameBufVB.get(), 0, 16, 32)),
                    "D5 copyBuffer same buffer non-overlapping range"))
                {
                    return T3D_ERR_FAIL;
                }
                // D6. 帧内 Private 缓冲链：Shared -> Private1 -> Private2 -> SharedOutInFrame（带偏移保留前后哨兵）
                if (!CheckCond(T3D_SUCCEEDED(ctx->copyBuffer(mPrivSrcVB.get(), mPrivMid1VB.get(), 16, 128, 32))
                    && T3D_SUCCEEDED(ctx->copyBuffer(mPrivMid1VB.get(), mPrivMid2VB.get(), 32, 128, 48))
                    && T3D_SUCCEEDED(ctx->copyBuffer(mPrivMid2VB.get(), mPrivOutInFrameVB.get(), 48, 128, 64)),
                    "D6 in-frame copyBuffer Shared->Private->Private->Shared"))
                {
                    return T3D_ERR_FAIL;
                }

                // =============================================================
                // E. 窗口 Blit（Tex -> Window）+ framebufferOnly 源负测
                // =============================================================
                // 先切到窗口确保本帧已获取 drawable（仅渲染到窗口一次），再 blit 到窗口
                ctx->setRenderTarget(mWindowRT);
                ctx->clearColor(ColorRGBA(0.1f, 0.1f, 0.1f, 1.0f));
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(mWinSrcTex.get(), mWindowRT.get())),
                    "E1 blit(Tex, WindowRT) full window present"))
                {
                    return T3D_ERR_FAIL;
                }

                // 负测：若窗口 layer 设为 framebufferOnly=YES，用作源必须被拒绝
                if (mWindowRT->getRenderWindow() != nullptr && mWindowRT->getRenderWindow()->getRHIRenderWindow() != nullptr)
                {
                    auto *metalWin = dynamic_cast<MetalWindow *>(mWindowRT->getRenderWindow()->getRHIRenderWindow());
                    if (metalWin != nullptr && metalWin->getLayer() != nullptr)
                    {
                        CAMetalLayer *layer = (__bridge CAMetalLayer *)metalWin->getLayer();
                        const BOOL prevFBOnly = layer.framebufferOnly;
                        layer.framebufferOnly = YES;
                        const TResult fbOnlyRet = ctx->blit(mWindowRT.get(), upDstRT.get());
                        layer.framebufferOnly = prevFBOnly;
                        if (!CheckCond(T3D_FAILED(fbOnlyRet),
                            "E2 negative: framebufferOnly window as blit source must fail"))
                        {
                            return T3D_ERR_FAIL;
                        }
                    }
                }

                // =============================================================
                // F. Blit / copyTexture / copyBuffer 全量负测
                // =============================================================
                const float nanVal = std::numeric_limits<float>::quiet_NaN();
                RenderTargetPtr uintScaledRT = RenderTarget::create(mUintScaledDstRT);
                RenderTargetPtr depthScaledRT = RenderTarget::create(mDepthScaledDstRT);

                // Blit 负测
                if (!CheckCond(T3D_FAILED(ctx->blit(mQuadSrcTex.get(), mBlitNativeDstTex.get(),
                    Vector3::ZERO, Vector3(0.0f, 8.0f, 0.0f), Vector3::ZERO)),
                    "F1 negative blit: empty rectangle must fail (never return T3D_OK)")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->blit(mQuadSrcTex.get(), mBlitNativeDstTex.get(),
                    Vector3::ZERO, Vector3(0.0f, 0.0f, 1.0f), Vector3::ZERO)),
                    "F1b negative blit: zero XY with Z=1 must fail as empty rectangle")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->blit(mQuadSrcTex.get(), mBlitNativeDstTex.get(),
                    Vector3::ZERO, Vector3(8.0f, 8.0f, 2.0f), Vector3::ZERO)),
                    "F1c negative blit: Z size > 1 must fail on 2D blit")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->blit(mQuadSrcTex.get(), mBlitNativeDstTex.get(),
                    Vector3(0.0f, 0.0f, 1.0f), Vector3(8.0f, 8.0f, 1.0f), Vector3::ZERO)),
                    "F1d negative blit: non-zero Z offset must fail on 2D blit")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->blit(mQuadSrcTex.get(), mBlitNativeDstTex.get(),
                    Vector3(0.5f, 0.0f, 0.0f), Vector3(8.0f, 8.0f, 0.0f), Vector3::ZERO)),
                    "F2 negative blit: fractional offset must fail")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->blit(mQuadSrcTex.get(), mBlitNativeDstTex.get(),
                    Vector3(nanVal, 0.0f, 0.0f), Vector3(8.0f, 8.0f, 0.0f), Vector3::ZERO)),
                    "F3 negative blit: NaN offset must fail")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->blit(mQuadSrcTex.get(), mBlitNativeDstTex.get(),
                    Vector3(-1.0f, 0.0f, 0.0f), Vector3(8.0f, 8.0f, 0.0f), Vector3::ZERO)),
                    "F4 negative blit: negative offset must fail")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->blit(mQuadSrcTex.get(), mBlitNativeDstTex.get(),
                    Vector3(10.0f, 0.0f, 0.0f), Vector3(8.0f, 8.0f, 0.0f), Vector3::ZERO)),
                    "F5 negative blit: out of bounds rectangle must fail")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->blit(mQuadSrcTex.get(), mQuadSrcTex.get())),
                    "F6 negative blit: same subresource overlap must fail")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->blit(mQuadSrcTex.get(), mImmutableTex.get())),
                    "F7 negative blit: immutable destination must fail")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->blit(mUintSrcTex.get(), uintScaledRT.get())),
                    "F8 negative blit: integer scaled blit must fail")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->blit(mUintSrcTex.get(), upDstRT.get())),
                    "F9 negative blit: integer cross-format blit must fail")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->blit(depthSrcRT.get(), depthScaledRT.get())),
                    "F10 negative blit: depth scaled blit must fail")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->blit(mTex3DSrc.get(), mTex3DDst.get())),
                    "F11 negative blit: 3D texture blit must fail")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->blit(mQuad32SrcTex.get(), mBlitNativeDstTex.get())),
                    "F12 negative blit: scaled blit to non-RenderTarget Texture must fail")) return T3D_ERR_FAIL;

                // copyTexture 负测
                if (!CheckCond(T3D_FAILED(ctx->copyTexture(mQuadSrcTex->getPixelBuffer(), mImmutableTex->getPixelBuffer())),
                    "F13 negative copyTexture: immutable destination must fail")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->copyTexture(mQuadSrcTex->getPixelBuffer(), mWinSrcTex->getPixelBuffer())),
                    "F14 negative copyTexture: format mismatch must fail")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->copyTexture(mMsaaSrcRT->getPixelBuffer(), mOrderRT->getPixelBuffer())),
                    "F15 negative copyTexture: sampleCount mismatch must fail")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->copyTexture(mQuadSrcTex->getPixelBuffer(), mBlitNativeDstTex->getPixelBuffer(),
                    TextureSubresource(), TextureSubresource(), TextureBox{0, 0, 0, 16, 16, 1}, 8, 0, 0)),
                    "F16 negative copyTexture: out of bounds dstX must fail")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->copyTexture(mQuadSrcTex->getPixelBuffer(), mQuadSrcTex->getPixelBuffer())),
                    "F17 negative copyTexture: same resource overlap must fail")) return T3D_ERR_FAIL;

                // copyBuffer 负测（含精确错误码）
                if (!CheckCond(ctx->copyBuffer(nullptr, mCopyDstVB.get()) == T3D_ERR_INVALID_POINTER,
                    "F18 negative copyBuffer: null pointer must return T3D_ERR_INVALID_POINTER")) return T3D_ERR_FAIL;
                if (!CheckCond(ctx->copyBuffer(mCopySrcVB.get(), mCopyDstVB.get(), 68, 4, 0) == T3D_ERR_OUT_OF_BOUND,
                    "F19 negative copyBuffer: srcOffset out of bounds must return T3D_ERR_OUT_OF_BOUND")) return T3D_ERR_FAIL;
                if (!CheckCond(ctx->copyBuffer(mCopySrcVB.get(), mCopyDstVB.get(), 0, 64, 32) == T3D_ERR_OUT_OF_BOUND,
                    "F20 negative copyBuffer: dst range out of bounds must return T3D_ERR_OUT_OF_BOUND")) return T3D_ERR_FAIL;
                if (!CheckCond(ctx->copyBuffer(mSameBufVB.get(), mSameBufVB.get(), 0, 32, 16) == T3D_ERR_INVALID_PARAM,
                    "F21 negative copyBuffer: overlapping same buffer must return T3D_ERR_INVALID_PARAM")) return T3D_ERR_FAIL;
                if (!CheckCond(ctx->copyBuffer(mQuadSrcTex->getPixelBuffer(), mCopyDstVB.get(), 0, 16, 0) == T3D_ERR_INVALID_PARAM,
                    "F22 negative copyBuffer: texture pixel buffer must return T3D_ERR_INVALID_PARAM")) return T3D_ERR_FAIL;
                if (!CheckCond(ctx->copyBuffer(mCopySrcVB.get(), mImmutableVB.get(), 0, 16, 0) == T3D_ERR_INVALID_PARAM,
                    "F23 negative copyBuffer: immutable destination must return T3D_ERR_INVALID_PARAM")) return T3D_ERR_FAIL;
                if (!CheckCond(ctx->copyBuffer(mCopySrcVB.get(), mCopyDstVB.get(), 2, 16, 0) == T3D_ERR_INVALID_PARAM
                    && ctx->copyBuffer(mCopySrcVB.get(), mCopyDstVB.get(), 0, 16, 2) == T3D_ERR_INVALID_PARAM
                    && ctx->copyBuffer(mCopySrcVB.get(), mCopyDstVB.get(), 0, 6, 0) == T3D_ERR_INVALID_PARAM,
                    "F24 negative copyBuffer: unaligned 4-byte offset/size on macOS must return T3D_ERR_INVALID_PARAM")) return T3D_ERR_FAIL;

                return T3D_OK;
            }

            TResult verify(RHIContext *ctx) override
            {
                if (!CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)),
                    "waitForMetalFramesIdle must succeed"))
                {
                    return T3D_ERR_FAIL;
                }

                // =============================================================
                // G. 帧外独立提交验证（blit + copyTexture + copyBuffer + 帧外窗口 blit 拒绝）
                // =============================================================
                RenderTargetPtr oofBlitDstRT = RenderTarget::create(mOutOfFrameBlitDstRT);
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(mQuadSrcTex.get(), oofBlitDstRT.get())),
                    "G1 out-of-frame blit(Tex, RT) scaled cross-format")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_SUCCEEDED(ctx->copyTexture(mQuadSrcTex->getPixelBuffer(), mOutOfFrameCopyDstTex->getPixelBuffer())),
                    "G2 out-of-frame copyTexture")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_SUCCEEDED(ctx->copyBuffer(mPrivSrcVB.get(), mPrivMid1VB.get(), 8, 96, 16))
                    && T3D_SUCCEEDED(ctx->copyBuffer(mPrivMid1VB.get(), mPrivOutOutFrameVB.get(), 16, 96, 32)),
                    "G3 out-of-frame copyBuffer Shared->Private->Shared")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->blit(mWinSrcTex.get(), mWindowRT.get())),
                    "G4 negative: out-of-frame window blit must fail")) return T3D_ERR_FAIL;

                // 诊断计数核对：确保所有必测路径都真实命中
                const MetalDiagnostics diag = getMetalDiagnostics(ctx);
                fprintf(stdout, "[blit-copy] diag: blitTotal=%llu blitNative=%llu blitRender=%llu blitPSO=%llu blitOOF=%llu blitRej=%llu "
                    "fbRes=%llu copyTex=%llu copyTexOOF=%llu copyTexRej=%llu "
                    "copyBuf=%llu copyBufZero=%llu copyBufOOF=%llu copyBufRej=%llu\n",
                    (unsigned long long)diag.blitCalls,
                    (unsigned long long)diag.blitNativeCopyCalls,
                    (unsigned long long)diag.blitRenderPassCalls,
                    (unsigned long long)diag.blitPsoCreations,
                    (unsigned long long)diag.blitOutOfFrameCommits,
                    (unsigned long long)diag.blitRejectedCalls,
                    (unsigned long long)diag.fallbackResolves,
                    (unsigned long long)diag.copyTextureCalls,
                    (unsigned long long)diag.copyTextureOutOfFrameCommits,
                    (unsigned long long)diag.copyTextureRejectedCalls,
                    (unsigned long long)diag.copyBufferCalls,
                    (unsigned long long)diag.copyBufferZeroSizeNoOps,
                    (unsigned long long)diag.copyBufferOutOfFrameCommits,
                    (unsigned long long)diag.copyBufferRejectedCalls);
                if (!CheckCond(diag.blitNativeCopyCalls > 0
                    && diag.blitRenderPassCalls > 0
                    && diag.blitPsoCreations > 0
                    && diag.blitOutOfFrameCommits > 0
                    && diag.blitRejectedCalls >= 17
                    && diag.fallbackResolves > 0
                    && diag.copyTextureCalls >= 7
                    && diag.copyTextureOutOfFrameCommits > 0
                    && diag.copyTextureRejectedCalls >= 5
                    && diag.copyBufferCalls >= 8
                    && diag.copyBufferZeroSizeNoOps >= 1
                    && diag.copyBufferOutOfFrameCommits >= 2
                    && diag.copyBufferRejectedCalls >= 9,
                    "diagnostics must confirm all blit/copyTexture/copyBuffer paths were exercised"))
                {
                    fprintf(stderr, "  diag: blitNative=%llu blitRender=%llu blitPSO=%llu blitOOF=%llu blitRej=%llu "
                        "fbRes=%llu copyTex=%llu copyTexOOF=%llu copyTexRej=%llu "
                        "copyBuf=%llu copyBufZero=%llu copyBufOOF=%llu copyBufRej=%llu\n",
                        (unsigned long long)diag.blitNativeCopyCalls,
                        (unsigned long long)diag.blitRenderPassCalls,
                        (unsigned long long)diag.blitPsoCreations,
                        (unsigned long long)diag.blitOutOfFrameCommits,
                        (unsigned long long)diag.blitRejectedCalls,
                        (unsigned long long)diag.fallbackResolves,
                        (unsigned long long)diag.copyTextureCalls,
                        (unsigned long long)diag.copyTextureOutOfFrameCommits,
                        (unsigned long long)diag.copyTextureRejectedCalls,
                        (unsigned long long)diag.copyBufferCalls,
                        (unsigned long long)diag.copyBufferZeroSizeNoOps,
                        (unsigned long long)diag.copyBufferOutOfFrameCommits,
                        (unsigned long long)diag.copyBufferRejectedCalls);
                    return T3D_ERR_FAIL;
                }

                // =============================================================
                // H. 逐像素 / 逐字节回读核对
                // =============================================================
                std::vector<uint8_t> px;

                // H1. A1 原生复制 RGBA8 精确比对
                if (!CheckCond(ReadbackTexture4Bpp(ctx, mBlitNativeDstTex.get(), px), "H1 readback A1")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 16, 0, 0, 255, 0, 255, 255, 0, "H1 outer sentinel")
                    || !CheckPixelRGBA(px, 16, 4, 4, 255, 0, 0, 255, 0, "H1 top-left red")
                    || !CheckPixelRGBA(px, 16, 11, 4, 0, 255, 0, 255, 0, "H1 top-right green")
                    || !CheckPixelRGBA(px, 16, 4, 11, 0, 0, 255, 255, 0, "H1 bottom-left blue")
                    || !CheckPixelRGBA(px, 16, 11, 11, 160, 160, 160, 255, 0, "H1 bottom-right gray"))
                {
                    return T3D_ERR_FAIL;
                }

                // H2. A2 放大 + RGBA8 -> BGRA8（注意 BGRA 字节顺序为 [B, G, R, A]！）
                if (!CheckCond(ReadbackTexture4Bpp(ctx, mBlitUpDstRT.get(), px), "H2 readback A2")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 32, 9, 9, 0, 0, 255, 255, 2, "H2 BGRA top-left red -> [B=0,G=0,R=255]")
                    || !CheckPixelRGBA(px, 32, 22, 9, 0, 255, 0, 255, 2, "H2 BGRA top-right green")
                    || !CheckPixelRGBA(px, 32, 9, 22, 255, 0, 0, 255, 2, "H2 BGRA bottom-left blue -> [B=255,G=0,R=0]")
                    || !CheckPixelRGBA(px, 32, 22, 22, 160, 160, 160, 255, 2, "H2 BGRA bottom-right gray"))
                {
                    return T3D_ERR_FAIL;
                }

                // H3. A3 缩小 32x32 -> 16x16 + RGBA8 -> BGRA8
                if (!CheckCond(ReadbackTexture4Bpp(ctx, mBlitDownDstRT.get(), px), "H3 readback A3")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 16, 3, 3, 20, 10, 240, 255, 2, "H3 downscale BGRA TL")
                    || !CheckPixelRGBA(px, 16, 12, 3, 30, 230, 20, 255, 2, "H3 downscale BGRA TR")
                    || !CheckPixelRGBA(px, 16, 3, 12, 220, 40, 10, 255, 2, "H3 downscale BGRA BL")
                    || !CheckPixelRGBA(px, 16, 12, 12, 128, 128, 128, 255, 2, "H3 downscale BGRA BR"))
                {
                    return T3D_ERR_FAIL;
                }

                // H4. A4 局部子矩形 Blit（目标外紫红哨兵保留，目标内边缘不漏采源品红哨兵）
                if (!CheckCond(ReadbackTexture4Bpp(ctx, mBlitSubDstRT.get(), px), "H4 readback A4")) return T3D_ERR_FAIL;
                // 目标清屏色 ColorRGBA(0.8, 0.2, 0.6, 1.0) 写入 BGRA8 -> B=153, G=51, R=204
                if (!CheckPixelRGBA(px, 32, 2, 2, 153, 51, 204, 255, 2, "H4 dst outer sentinel TL preserved")
                    || !CheckPixelRGBA(px, 32, 25, 25, 153, 51, 204, 255, 2, "H4 dst outer sentinel BR preserved")
                    // 目标子矩形 [6..18) 的左上角边界像素 (6,6) 应为纯红 BGRA(0,0,255)，不能漏入源外圈品红 B=255
                    || !CheckPixelRGBA(px, 32, 6, 6, 0, 0, 255, 255, 2, "H4 dst inner edge TL no sentinel bleed")
                    || !CheckPixelRGBA(px, 32, 17, 6, 0, 255, 0, 255, 2, "H4 dst inner edge TR green")
                    || !CheckPixelRGBA(px, 32, 6, 17, 255, 0, 0, 255, 2, "H4 dst inner edge BL blue")
                    || !CheckPixelRGBA(px, 32, 17, 17, 160, 160, 160, 255, 2, "H4 dst inner edge BR gray"))
                {
                    return T3D_ERR_FAIL;
                }

                // H5. A5 RT pending clear -> Tex
                if (!CheckCond(ReadbackTexture4Bpp(ctx, mBlitPendingDstTex.get(), px), "H5 readback A5")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 16, 8, 8, 0, 128, 255, 255, 2, "H5 pending clear flushed before blit(RT, Tex)"))
                {
                    return T3D_ERR_FAIL;
                }

                // H6. sRGB 解码 / 编码 / 等格式不转码 / 浮点转换
                if (!CheckCond(ReadbackTexture4Bpp(ctx, mSrgbSameDstTex.get(), px), "H6a readback sRGB same")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 16, 8, 8, 128, 128, 128, 255, 0, "H6a sRGB->sRGB exact raw byte copy")) return T3D_ERR_FAIL;

                if (!CheckCond(ReadbackTexture4Bpp(ctx, mSrgbDecodeDstRT.get(), px), "H6b readback sRGB decode")) return T3D_ERR_FAIL;
                // sRGB 128/255 ≈ 0.502 -> linear ≈ 0.2159 -> 55
                if (!CheckPixelRGBA(px, 16, 8, 8, 55, 55, 55, 255, 3, "H6b sRGB->UNORM hardware decode")) return T3D_ERR_FAIL;

                if (!CheckCond(ReadbackTexture4Bpp(ctx, mSrgbEncodeDstRT.get(), px), "H6c readback sRGB encode")) return T3D_ERR_FAIL;
                // linear 55/255 -> sRGB ≈ 128
                if (!CheckPixelRGBA(px, 16, 8, 8, 128, 128, 128, 255, 3, "H6c UNORM->sRGB hardware encode")) return T3D_ERR_FAIL;

                if (!CheckCond(ReadbackTexture4Bpp(ctx, mFloatDstRT.get(), px), "H6d readback float->BGRA8")) return T3D_ERR_FAIL;
                // (R=0.5->128, G=0.25->64, B=1.5->clamped 255) in BGRA8 => [B=255, G=64, R=128, A=255]
                if (!CheckPixelRGBA(px, 16, 8, 8, 255, 64, 128, 255, 2, "H6d RGBA16F->BGRA8 clamp without tonemapping")) return T3D_ERR_FAIL;

                // H7. 整数 R32_UINT 精确复制
                if (!CheckCond(ReadbackTexture4Bpp(ctx, mUintDstTex.get(), px), "H7 readback R32_UINT")) return T3D_ERR_FAIL;
                for (uint32_t i = 0; i < 16 * 16; ++i)
                {
                    uint32_t val = 0;
                    memcpy(&val, &px[i * 4], sizeof(val));
                    if (val != 0x12340000u + i)
                    {
                        fprintf(stderr, "[blit-copy FAIL] H7 R32_UINT mismatch at %u: got 0x%08x\n", i, val);
                        return T3D_ERR_FAIL;
                    }
                }

                // H8. 4x MSAA Resolve 后 Blit（硬件 Resolve、Fallback Resolve、以及 copyTexture MSAA 后新 Resolve）
                auto verifyMsaaTri = [&](RenderTexture *rt, const char *label) -> bool {
                    std::vector<uint8_t> mpx;
                    if (!ReadbackTexture4Bpp(ctx, rt, mpx))
                    {
                        fprintf(stderr, "[blit-copy FAIL] %s readback failed\n", label);
                        return false;
                    }
                    // 左下角在三角形内部（白色），右上角在三角形外部（黑色）
                    if (!CheckPixelRGBA(mpx, 32, 4, 28, 255, 255, 255, 255, 2, label)
                        || !CheckPixelRGBA(mpx, 32, 28, 4, 0, 0, 0, 255, 2, label))
                    {
                        return false;
                    }
                    // 斜边上必须存在部分覆盖的中间灰度像素（既非 0 也非 255）
                    bool hasIntermediate = false;
                    for (uint32_t i = 0; i < 32 * 32; ++i)
                    {
                        const uint8_t v = mpx[i * 4 + 0];
                        if (v > 10 && v < 245)
                        {
                            hasIntermediate = true;
                            break;
                        }
                    }
                    if (!hasIntermediate)
                    {
                        fprintf(stderr, "[blit-copy FAIL] %s missing partial-coverage MSAA edge pixels\n", label);
                        return false;
                    }
                    return true;
                };
                if (!verifyMsaaTri(mMsaaBlitDstHwRT.get(), "H8a 4x MSAA hardware resolve blit")
                    || !verifyMsaaTri(mMsaaBlitDstFallbackRT.get(), "H8b 4x MSAA fallback resolve blit")
                    || !verifyMsaaTri(mMsaaAfterCopyBlitDstRT.get(), "H8c 4x MSAA copyTexture invalidated old resolve"))
                {
                    return T3D_ERR_FAIL;
                }

                // H9. copyTexture 命令顺序与用户状态保持
                // C1: 仅 pending clear 后 copyTexture 拿到 cyan (0,255,255)
                if (!CheckCond(ReadbackTexture4Bpp(ctx, mOrderCopyAfterClear.get(), px), "H9a readback C1")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 32, 8, 16, 0, 255, 255, 255, 2, "H9a C1 cyan after pending clear")) return T3D_ERR_FAIL;

                // C3: 活跃 Draw（左半边绿色 + 右半边保留 cyan）后 copyTexture
                if (!CheckCond(ReadbackTexture4Bpp(ctx, mOrderCopyAfterDraw.get(), px), "H9b readback C3")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 32, 8, 16, 0, 255, 0, 255, 2, "H9b C3 left half green")
                    || !CheckPixelRGBA(px, 32, 24, 16, 0, 255, 255, 255, 2, "H9b C3 right half cyan")) return T3D_ERR_FAIL;

                // C4: copyTexture 之后不重设状态直接重绘红色 -> 应仍受左半边 scissor 约束，左红右青
                if (!CheckCond(ReadbackTexture4Bpp(ctx, mOrderRT.get(), px), "H9c readback C4")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 32, 8, 16, 255, 0, 0, 255, 2, "H9c C4 left half red after redraw")
                    || !CheckPixelRGBA(px, 32, 24, 16, 0, 255, 255, 255, 2, "H9c C4 right half preserved by scissor")) return T3D_ERR_FAIL;

                // H10. 多 mip / 子区域 / 3D / Cubemap copyTexture 核对
                if (!CheckCond(ReadbackTexture4Bpp(ctx, mMipDstTex.get(), px, 0, 0, 0), "H10a readback mip0")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 16, 4, 4, 11, 22, 33, 255, 0, "H10a mip0 content")) return T3D_ERR_FAIL;
                if (!CheckCond(ReadbackTexture4Bpp(ctx, mMipDstTex.get(), px, 1, 0, 0), "H10b readback mip1")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 8, 4, 4, 77, 88, 99, 255, 0, "H10b mip1 content")) return T3D_ERR_FAIL;

                if (!CheckCond(ReadbackTexture4Bpp(ctx, mSubBoxDstTex.get(), px), "H10c readback sub-box")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 32, 2, 2, 200, 100, 50, 255, 0, "H10c outer sentinel preserved")
                    || !CheckPixelRGBA(px, 32, 8, 10, 255, 0, 0, 255, 0, "H10c copied box TL red")
                    || !CheckPixelRGBA(px, 32, 19, 21, 160, 160, 160, 255, 0, "H10c copied box BR gray")) return T3D_ERR_FAIL;

                if (!CheckCond(ReadbackTexture4Bpp(ctx, mTex3DDst.get(), px, 0, 0, 2), "H10d readback 3D z=2")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 4, 1, 0, 120, 20, 99, 255, 0, "H10d 3D z=2 pixel")) return T3D_ERR_FAIL;

                if (!CheckCond(ReadbackTexture4Bpp(ctx, mCubeDst.get(), px, 0, 4, 0), "H10e readback cube face 4")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 8, 3, 3, 170, 120, 150, 255, 0, "H10e cubemap face 4 pixel")) return T3D_ERR_FAIL;

                // H11. 窗口呈现核对（E1）
                if (!CheckCond(mWindowCapture.captured && mWindowCapture.staging != nil,
                    "H11 window pre-present capture must succeed")) return T3D_ERR_FAIL;
                {
                    const uint8_t *wPtr = static_cast<const uint8_t *>([mWindowCapture.staging contents]);
                    const uint32_t cx = mWindowCapture.width / 2;
                    const uint32_t cy = mWindowCapture.height / 2;
                    const uint8_t *p = wPtr + cy * mWindowCapture.bytesPerRow + cx * 4;
                    // mWinSrcTex 为 BGRA8(B=40, G=200, R=60, A=255)
                    if (mWindowCapture.format == MTLPixelFormatBGRA8Unorm || mWindowCapture.format == MTLPixelFormatBGRA8Unorm_sRGB)
                    {
                        if (!CheckNearU8(p[0], 40, 3, "H11 window B")
                            || !CheckNearU8(p[1], 200, 3, "H11 window G")
                            || !CheckNearU8(p[2], 60, 3, "H11 window R"))
                        {
                            return T3D_ERR_FAIL;
                        }
                    }
                }

                // H12. 帧外 blit 与 copyTexture 核对（G1, G2）
                if (!CheckCond(ReadbackTexture4Bpp(ctx, mOutOfFrameBlitDstRT.get(), px), "H12a readback G1")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 32, 9, 9, 0, 0, 255, 255, 2, "H12a OOF blit BGRA TL red")) return T3D_ERR_FAIL;
                if (!CheckCond(ReadbackTexture4Bpp(ctx, mOutOfFrameCopyDstTex.get(), px), "H12b readback G2")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 16, 4, 4, 255, 0, 0, 255, 0, "H12b OOF copyTexture TL red")) return T3D_ERR_FAIL;

                // H13. copyBuffer 绘图结果 + 前后哨兵 + 同缓冲非重叠 + 帧内/帧外 Private 缓冲链核对
                if (!CheckCond(ReadbackTexture4Bpp(ctx, mCopyDrawRT.get(), px), "H13a readback copyBuffer draw")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(px, 16, 8, 8, 64, 191, 128, 255, 2, "H13a triangle drawn from copied VB+CB")) return T3D_ERR_FAIL;

                std::vector<uint8_t> vbOut;
                if (!CheckCond(ReadbackLinearBuffer(ctx, mCopyDstVB.get(), vbOut, 80), "H13b readback copyDstVB")) return T3D_ERR_FAIL;
                for (size_t i = 0; i < 16; ++i)
                {
                    if (!CheckCond(vbOut[i] == 0xA5, "H13b copyDstVB leading sentinel preserved")) return T3D_ERR_FAIL;
                }
                for (size_t i = 16 + sizeof(SimpleVert) * 3; i < 80; ++i)
                {
                    if (!CheckCond(vbOut[i] == 0xA5, "H13b copyDstVB trailing sentinel preserved")) return T3D_ERR_FAIL;
                }

                std::vector<uint8_t> sameOut;
                if (!CheckCond(ReadbackLinearBuffer(ctx, mSameBufVB.get(), sameOut, 64), "H13c readback sameBufVB")) return T3D_ERR_FAIL;
                for (size_t i = 0; i < 16; ++i)
                {
                    if (!CheckCond(sameOut[32 + i] == static_cast<uint8_t>(0x10 + i),
                        "H13c same-buffer non-overlapping copy matches")) return T3D_ERR_FAIL;
                }

                std::vector<uint8_t> privInOut, privOofOut;
                if (!CheckCond(ReadbackLinearBuffer(ctx, mPrivOutInFrameVB.get(), privInOut, 256)
                    && ReadbackLinearBuffer(ctx, mPrivOutOutFrameVB.get(), privOofOut, 256),
                    "H13d readback private chain outputs")) return T3D_ERR_FAIL;
                for (size_t i = 0; i < 64; ++i)
                {
                    if (!CheckCond(privInOut[i] == 0xCC, "H13d in-frame private leading sentinel")) return T3D_ERR_FAIL;
                }
                for (size_t i = 0; i < 128; ++i)
                {
                    const uint8_t expected = static_cast<uint8_t>(((16 + i) * 37u + 13u) & 0xFFu);
                    if (!CheckCond(privInOut[64 + i] == expected, "H13d in-frame Shared->Private->Private->Shared byte match"))
                    {
                        return T3D_ERR_FAIL;
                    }
                }
                for (size_t i = 192; i < 256; ++i)
                {
                    if (!CheckCond(privInOut[i] == 0xCC, "H13d in-frame private trailing sentinel")) return T3D_ERR_FAIL;
                }
                for (size_t i = 0; i < 32; ++i)
                {
                    if (!CheckCond(privOofOut[i] == 0xCC, "H13e OOF private leading sentinel")) return T3D_ERR_FAIL;
                }
                for (size_t i = 0; i < 96; ++i)
                {
                    const uint8_t expected = static_cast<uint8_t>(((8 + i) * 37u + 13u) & 0xFFu);
                    if (!CheckCond(privOofOut[32 + i] == expected, "H13e OOF Shared->Private->Shared byte match"))
                    {
                        return T3D_ERR_FAIL;
                    }
                }
                for (size_t i = 128; i < 256; ++i)
                {
                    if (!CheckCond(privOofOut[i] == 0xCC, "H13e OOF private trailing sentinel")) return T3D_ERR_FAIL;
                }

                setMetalPrePresentCallback(ctx, nullptr, nullptr);
                return T3D_OK;
            }

            void cleanup() override
            {
                mWindowCapture.staging = nil;
                mWindowRT = nullptr;
                mVS = nullptr;
                mPS = nullptr;
                mDecl = nullptr;
                mBlend = nullptr;
                mRaster = nullptr;
                mDepthOff = nullptr;
                mQuadSrcTex = nullptr;
                mQuad32SrcTex = nullptr;
                mWinSrcTex = nullptr;
                mBlitNativeDstTex = nullptr;
                mBlitUpDstRT = nullptr;
                mBlitDownDstRT = nullptr;
                mBlitSubDstRT = nullptr;
                mBlitPendingSrcRT = nullptr;
                mBlitPendingDstTex = nullptr;
                mSrgbSrcTex = nullptr;
                mSrgbSameDstTex = nullptr;
                mSrgbDecodeDstRT = nullptr;
                mSrgbEncodeDstRT = nullptr;
                mFloatSrcTex = nullptr;
                mFloatDstRT = nullptr;
                mUintSrcTex = nullptr;
                mUintDstTex = nullptr;
                mUintScaledDstRT = nullptr;
                mMsaaSrcRT = nullptr;
                mMsaaCopyDstRT = nullptr;
                mMsaaBlitDstHwRT = nullptr;
                mMsaaBlitDstFallbackRT = nullptr;
                mMsaaAfterCopyBlitDstRT = nullptr;
                mImmutableTex = nullptr;
                mDepthSrcRT = nullptr;
                mDepthDstRT = nullptr;
                mDepthScaledDstRT = nullptr;
                mTex3DSrc = nullptr;
                mTex3DDst = nullptr;
                mCubeSrc = nullptr;
                mCubeDst = nullptr;
                mOrderRT = nullptr;
                mOrderCopyAfterClear = nullptr;
                mOrderCopyAfterDraw = nullptr;
                mMipSrcTex = nullptr;
                mMipDstTex = nullptr;
                mSubBoxDstTex = nullptr;
                mOutOfFrameBlitDstRT = nullptr;
                mOutOfFrameCopyDstTex = nullptr;
                mFullTriVB = nullptr;
                mDiagTriVB = nullptr;
                mDrawCB = nullptr;
                mCopySrcVB = nullptr;
                mCopyDstVB = nullptr;
                mCopySrcCB = nullptr;
                mCopyDstCB = nullptr;
                mCopyDrawRT = nullptr;
                mImmutableVB = nullptr;
                mPrivSrcVB = nullptr;
                mPrivMid1VB = nullptr;
                mPrivMid2VB = nullptr;
                mPrivOutInFrameVB = nullptr;
                mPrivOutOutFrameVB = nullptr;
                mSameBufVB = nullptr;
            }

        private:
            RenderTargetPtr     mWindowRT;
            WindowCaptureState  mWindowCapture {};

            ShaderVariantPtr    mVS;
            ShaderVariantPtr    mPS;
            VertexDeclarationPtr mDecl;
            BlendStatePtr       mBlend;
            RasterizerStatePtr  mRaster;
            DepthStencilStatePtr mDepthOff;

            Texture2DPtr        mQuadSrcTex;
            Texture2DPtr        mQuad32SrcTex;
            Texture2DPtr        mWinSrcTex;
            Texture2DPtr        mBlitNativeDstTex;
            RenderTexturePtr    mBlitUpDstRT;
            RenderTexturePtr    mBlitDownDstRT;
            RenderTexturePtr    mBlitSubDstRT;
            RenderTexturePtr    mBlitPendingSrcRT;
            Texture2DPtr        mBlitPendingDstTex;

            Texture2DPtr        mSrgbSrcTex;
            Texture2DPtr        mSrgbSameDstTex;
            RenderTexturePtr    mSrgbDecodeDstRT;
            RenderTexturePtr    mSrgbEncodeDstRT;
            Texture2DPtr        mFloatSrcTex;
            RenderTexturePtr    mFloatDstRT;

            Texture2DPtr        mUintSrcTex;
            Texture2DPtr        mUintDstTex;
            RenderTexturePtr    mUintScaledDstRT;

            RenderTexturePtr    mMsaaSrcRT;
            RenderTexturePtr    mMsaaCopyDstRT;
            RenderTexturePtr    mMsaaBlitDstHwRT;
            RenderTexturePtr    mMsaaBlitDstFallbackRT;
            RenderTexturePtr    mMsaaAfterCopyBlitDstRT;

            Texture2DPtr        mImmutableTex;
            RenderTexturePtr    mDepthSrcRT;
            RenderTexturePtr    mDepthDstRT;
            RenderTexturePtr    mDepthScaledDstRT;
            Texture3DPtr        mTex3DSrc;
            Texture3DPtr        mTex3DDst;
            CubemapPtr          mCubeSrc;
            CubemapPtr          mCubeDst;

            RenderTexturePtr    mOrderRT;
            Texture2DPtr        mOrderCopyAfterClear;
            Texture2DPtr        mOrderCopyAfterDraw;
            Texture2DPtr        mMipSrcTex;
            Texture2DPtr        mMipDstTex;
            Texture2DPtr        mSubBoxDstTex;
            RenderTexturePtr    mOutOfFrameBlitDstRT;
            Texture2DPtr        mOutOfFrameCopyDstTex;

            VertexBufferPtr     mFullTriVB;
            VertexBufferPtr     mDiagTriVB;
            ConstantBufferPtr   mDrawCB;
            VertexBufferPtr     mCopySrcVB;
            VertexBufferPtr     mCopyDstVB;
            ConstantBufferPtr   mCopySrcCB;
            ConstantBufferPtr   mCopyDstCB;
            RenderTexturePtr    mCopyDrawRT;
            VertexBufferPtr     mImmutableVB;
            VertexBufferPtr     mPrivSrcVB;
            VertexBufferPtr     mPrivMid1VB;
            VertexBufferPtr     mPrivMid2VB;
            VertexBufferPtr     mPrivOutInFrameVB;
            VertexBufferPtr     mPrivOutOutFrameVB;
            VertexBufferPtr     mSameBufVB;
        };
    }

    std::unique_ptr<IMetalProbeCase> createBlitCopyProbeCase()
    {
        return std::make_unique<BlitCopyProbeCase>();
    }
}
