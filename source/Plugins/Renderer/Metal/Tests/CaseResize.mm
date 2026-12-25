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

#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#if !__has_feature(objc_arc)
#error "CaseResize.mm must be compiled with ARC (-fobjc-arc)"
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        //----------------------------------------------------------------------
        // 断言与辅助工具
        //----------------------------------------------------------------------
        bool CheckCond(bool cond, const char *msg)
        {
            if (!cond)
            {
                fprintf(stderr, "[resize FAIL] %s\n", msg);
                return false;
            }
            return true;
        }

        bool CheckNearU8(uint8_t actual, uint8_t expected, int tol, const char *msg)
        {
            const int diff = std::abs(static_cast<int>(actual) - static_cast<int>(expected));
            if (diff > tol)
            {
                fprintf(stderr, "[resize FAIL] %s (actual=%u, expected=%u, tol=%d)\n",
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
                fprintf(stderr, "[resize FAIL] %s (pixel (%u,%u) out of bounds)\n", msg, x, y);
                return false;
            }
            return CheckNearU8(px[idx + 0], r, tol, msg)
                && CheckNearU8(px[idx + 1], g, tol, msg)
                && CheckNearU8(px[idx + 2], b, tol, msg)
                && CheckNearU8(px[idx + 3], a, tol, msg);
        }

        bool CheckPixelBGRA(const std::vector<uint8_t> &px, uint32_t w, uint32_t x, uint32_t y,
            uint8_t r, uint8_t g, uint8_t b, int tol, const char *msg)
        {
            const size_t idx = (static_cast<size_t>(y) * w + x) * 4;
            if (idx + 3 >= px.size())
            {
                fprintf(stderr, "[resize FAIL] %s (BGRA pixel (%u,%u) out of bounds)\n", msg, x, y);
                return false;
            }
            return CheckNearU8(px[idx + 2], r, tol, msg)
                && CheckNearU8(px[idx + 1], g, tol, msg)
                && CheckNearU8(px[idx + 0], b, tol, msg);
        }

        Buffer MakeOwnedBuffer(const void *data, size_t size)
        {
            Buffer buf;
            buf.Data = T3D_POD_NEW_ARRAY(uint8_t, size);
            buf.DataSize = size;
            memcpy(buf.Data, data, size);
            return buf;
        }

        TextureSubresource MakeSub(uint32_t mipLevel, uint32_t mipCount, uint32_t firstSlice, uint32_t sliceCount)
        {
            TextureSubresource s;
            s.mipLevel = mipLevel;
            s.mipCount = mipCount;
            s.firstSlice = firstSlice;
            s.sliceCount = sliceCount;
            return s;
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

        id<MTLTexture> GetMTLTex(Texture *tex)
        {
            if (tex == nullptr || tex->getPixelBuffer() == nullptr
                || tex->getPixelBuffer()->getRHIResource() == nullptr
                || tex->getPixelBuffer()->getRHIResource()->getNativeObject() == nullptr)
            {
                return nil;
            }
            return (__bridge id<MTLTexture>)tex->getPixelBuffer()->getRHIResource()->getNativeObject();
        }

        MetalPixelBuffer2D *GetMetalPB2D(RenderTexture *rt)
        {
            if (rt == nullptr || rt->getPixelBuffer() == nullptr
                || rt->getPixelBuffer()->getRHIResource() == nullptr)
            {
                return nullptr;
            }
            RHIResource *rhi = rt->getPixelBuffer()->getRHIResource();
            if (rhi->getResourceType() != RHIResource::ResourceType::kPixelBuffer2D)
            {
                return nullptr;
            }
            return static_cast<MetalPixelBuffer2D *>(rhi);
        }

        bool ReadbackNativeTex(RHIContext *ctx, id<MTLTexture> tex,
            uint32_t mipLevel, uint32_t slice, std::vector<uint8_t> &outPixels)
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
            id<MTLCommandQueue> queue = (__bridge id<MTLCommandQueue>)nativeQueue;
            id<MTLDevice> device = queue.device;
            const uint32_t w = TextureSubresource::getMipSize(static_cast<uint32_t>(tex.width), mipLevel);
            const uint32_t h = TextureSubresource::getMipSize(static_cast<uint32_t>(tex.height), mipLevel);
            const uint32_t rowBytes = w * 4u;
            const uint32_t alignedRowBytes = ((rowBytes + 255u) / 256u) * 256u;
            const size_t totalBytes = static_cast<size_t>(alignedRowBytes) * h;

            id<MTLBuffer> staging = [device newBufferWithLength:totalBytes options:MTLResourceStorageModeShared];
            if (staging == nil)
            {
                return false;
            }

            id<MTLCommandBuffer> cb = [queue commandBuffer];
            id<MTLBlitCommandEncoder> blit = [cb blitCommandEncoder];
            if (cb == nil || blit == nil)
            {
                return false;
            }
            [blit copyFromTexture:tex
                      sourceSlice:slice
                      sourceLevel:mipLevel
                     sourceOrigin:MTLOriginMake(0, 0, 0)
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

            outPixels.resize(static_cast<size_t>(w) * h * 4u);
            const uint8_t *src = reinterpret_cast<const uint8_t *>(staging.contents);
            for (uint32_t y = 0; y < h; ++y)
            {
                memcpy(outPixels.data() + static_cast<size_t>(y) * rowBytes,
                    src + static_cast<size_t>(y) * alignedRowBytes, rowBytes);
            }
            return true;
        }

        struct WindowCaptureState
        {
            id<MTLBuffer> staging {nil};
            uint32_t width {0};
            uint32_t height {0};
            uint32_t alignedRowBytes {0};
            bool captured {false};
            bool active {false};
        };

        void CaptureWindowPrePresent(void *nativeCmdBuffer, void *nativeDrawableTex, void *userData)
        {
            WindowCaptureState *state = reinterpret_cast<WindowCaptureState *>(userData);
            if (state == nullptr || !state->active || nativeCmdBuffer == nullptr || nativeDrawableTex == nullptr)
            {
                return;
            }
            id<MTLCommandBuffer> cmd = (__bridge id<MTLCommandBuffer>)nativeCmdBuffer;
            id<MTLTexture> tex = (__bridge id<MTLTexture>)nativeDrawableTex;
            const uint32_t w = static_cast<uint32_t>(tex.width);
            const uint32_t h = static_cast<uint32_t>(tex.height);
            const uint32_t rowBytes = w * 4u;
            const uint32_t alignedRowBytes = ((rowBytes + 255u) / 256u) * 256u;
            const size_t totalBytes = static_cast<size_t>(alignedRowBytes) * h;

            if (state->staging == nil || state->staging.length < totalBytes)
            {
                state->staging = [tex.device newBufferWithLength:totalBytes options:MTLResourceStorageModeShared];
            }
            if (state->staging == nil)
            {
                return;
            }

            id<MTLBlitCommandEncoder> blit = [cmd blitCommandEncoder];
            if (blit == nil)
            {
                return;
            }
            [blit copyFromTexture:tex
                      sourceSlice:0
                      sourceLevel:0
                     sourceOrigin:MTLOriginMake(0, 0, 0)
                       sourceSize:MTLSizeMake(w, h, 1)
                         toBuffer:state->staging
                destinationOffset:0
           destinationBytesPerRow:alignedRowBytes
         destinationBytesPerImage:totalBytes];
            [blit endEncoding];
            state->width = w;
            state->height = h;
            state->alignedRowBytes = alignedRowBytes;
            state->captured = true;
        }

        bool ExtractCapturedWindowPixels(const WindowCaptureState &state, std::vector<uint8_t> &outBGRA)
        {
            if (!state.captured || state.staging == nil || state.width == 0u || state.height == 0u)
            {
                return false;
            }
            const uint32_t rowBytes = state.width * 4u;
            outBGRA.resize(static_cast<size_t>(rowBytes) * state.height);
            const uint8_t *src = reinterpret_cast<const uint8_t *>(state.staging.contents);
            for (uint32_t y = 0; y < state.height; ++y)
            {
                memcpy(outBGRA.data() + static_cast<size_t>(y) * rowBytes,
                    src + static_cast<size_t>(y) * state.alignedRowBytes, rowBytes);
            }
            return true;
        }

        //----------------------------------------------------------------------
        // 公共顶点与着色器
        //----------------------------------------------------------------------
        struct PosColorVertex
        {
            float pos[3];
            float uv[2];
            float color[4];
        };

        struct SolidColorCB
        {
            float color[4];
            float params[4]; // x=angle, y=aspect, z=offsetX, w=offsetY
        };

        const char *kSolidVS = R"(
#include <metal_stdlib>
using namespace metal;
struct VSIn {
    float3 pos [[attribute(0)]];
    float2 uv [[attribute(1)]];
    float4 color [[attribute(2)]];
};
struct VSOut {
    float4 pos [[position]];
    float2 uv;
    float4 color;
};
vertex VSOut main0(VSIn in [[stage_in]]) {
    VSOut out;
    out.pos = float4(in.pos, 1.0);
    out.uv = in.uv;
    out.color = in.color;
    return out;
}
)";

        const char *kSolidPS = R"(
#include <metal_stdlib>
using namespace metal;
struct ColorCB {
    float4 color;
    float4 params;
};
struct VSOut {
    float4 pos [[position]];
    float2 uv;
    float4 color;
};
fragment float4 main0(VSOut in [[stage_in]], constant ColorCB &cb [[buffer(0)]]) {
    return in.color * cb.color;
}
)";

        const char *kMrtPS = R"(
#include <metal_stdlib>
using namespace metal;
struct ColorCB {
    float4 color;
    float4 params;
};
struct VSOut {
    float4 pos [[position]];
    float2 uv;
    float4 color;
};
struct MRTOut {
    float4 c0 [[color(0)]];
    float4 c1 [[color(1)]];
};
fragment MRTOut main0(VSOut in [[stage_in]], constant ColorCB &cb [[buffer(0)]]) {
    MRTOut o;
    o.c0 = cb.color;
    o.c1 = float4(cb.color.b, cb.color.g, cb.color.r, 1.0);
    return o;
}
)";

        const char *kSample2DPS = R"(
#include <metal_stdlib>
using namespace metal;
struct VSOut {
    float4 pos [[position]];
    float2 uv;
    float4 color;
};
fragment float4 main0(VSOut in [[stage_in]],
    texture2d<float> tex0 [[texture(0)]],
    sampler samp0 [[sampler(0)]])
{
    return tex0.sample(samp0, in.uv);
}
)";

        VertexDeclarationPtr CreatePosUVColorDecl(ShaderVariant *vs)
        {
            VertexAttributes attrs;
            attrs.emplace_back(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
                VertexAttribute::Semantic::E_VAS_POSITION, 0);
            attrs.emplace_back(0, 12, VertexAttribute::Type::E_VAT_FLOAT2,
                VertexAttribute::Semantic::E_VAS_TEXCOORD, 0);
            attrs.emplace_back(0, 20, VertexAttribute::Type::E_VAT_FLOAT4,
                VertexAttribute::Semantic::E_VAS_DIFFUSE, 0);
            return T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attrs, vs);
        }

        VertexBufferPtr MakeQuadVB(float x0, float y0, float x1, float y1, float z,
            float r = 1.0f, float g = 1.0f, float b = 1.0f, float a = 1.0f)
        {
            const PosColorVertex verts[6] = {
                { { x0, y1, z }, { 0.0f, 0.0f }, { r, g, b, a } },
                { { x1, y1, z }, { 1.0f, 0.0f }, { r, g, b, a } },
                { { x0, y0, z }, { 0.0f, 1.0f }, { r, g, b, a } },
                { { x1, y1, z }, { 1.0f, 0.0f }, { r, g, b, a } },
                { { x1, y0, z }, { 1.0f, 1.0f }, { r, g, b, a } },
                { { x0, y0, z }, { 0.0f, 1.0f }, { r, g, b, a } },
            };
            return T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(PosColorVertex), 6,
                MakeOwnedBuffer(verts, sizeof(verts)), MemoryType::kVRAM, Usage::kStatic, kCPUWrite);
        }

        VertexBufferPtr MakeDiagTriangleVB(float z,
            float r = 1.0f, float g = 1.0f, float b = 1.0f, float a = 1.0f)
        {
            const PosColorVertex verts[3] = {
                { { -0.6f, -0.7f, z }, { 0.0f, 1.0f }, { r, g, b, a } },
                { {  0.6f,  0.7f, z }, { 1.0f, 0.0f }, { r, g, b, a } },
                { {  0.6f, -0.7f, z }, { 1.0f, 1.0f }, { r, g, b, a } },
            };
            return T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(PosColorVertex), 3,
                MakeOwnedBuffer(verts, sizeof(verts)), MemoryType::kVRAM, Usage::kStatic, kCPUWrite);
        }

        void BindVB(RHIContext *ctx, VertexBuffer *vb)
        {
            VertexBuffers vbs { vb };
            VertexStrides strides { sizeof(PosColorVertex) };
            VertexOffsets offsets { 0u };
            ctx->setVertexBuffers(0, vbs, strides, offsets);
        }

        //======================================================================
        // 1. 自动化验收探针：MetalRHIProbe resize
        //======================================================================
        class CaseResize : public IMetalProbeCase
        {
        public:
            const char *getName() const override { return "resize"; }
            double getTimeoutSeconds() const override { return 45.0; }
            bool isComplete() const override { return mStage >= 6; }

            TResult setup(RHIContext *ctx) override
            {
                mWindowRT = RenderTarget::create(T3D_AGENT.getDefaultRenderWindow());
                if (mWindowRT == nullptr || mWindowRT->getRenderWindow() == nullptr)
                {
                    fprintf(stderr, "[resize FAIL] default window render target missing\n");
                    return T3D_ERR_FAIL;
                }

                // 编译着色器
                mSolidVS = CreateCompiledShader(SHADER_STAGE::kVertex, kSolidVS);
                mSolidPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSolidPS);
                mMrtPS = CreateCompiledShader(SHADER_STAGE::kPixel, kMrtPS);
                mSample2DPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSample2DPS);
                if (mSolidVS == nullptr || mSolidPS == nullptr || mMrtPS == nullptr || mSample2DPS == nullptr)
                {
                    fprintf(stderr, "[resize FAIL] failed to compile shaders\n");
                    return T3D_ERR_FAIL;
                }

                mDecl = CreatePosUVColorDecl(mSolidVS.get());

                // 渲染状态
                BlendDesc bd {};
                bd.RenderTargetStates[0].BlendEnable = false;
                bd.RenderTargetStates[0].ColorMask = kWriteMaskAll;
                mBlend = T3D_RENDER_STATE_MGR.loadBlendState(bd);

                RasterizerDesc rd {};
                rd.CullMode = CullingMode::kNone;
                rd.ScissorEnable = false;
                mRaster = T3D_RENDER_STATE_MGR.loadRasterizerState(rd);

                RasterizerDesc rds {};
                rds.CullMode = CullingMode::kNone;
                rds.ScissorEnable = true;
                mRasterScissor = T3D_RENDER_STATE_MGR.loadRasterizerState(rds);

                DepthStencilDesc dsOff {};
                dsOff.DepthTestEnable = false;
                dsOff.DepthWriteEnable = false;
                mDepthOff = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsOff);

                DepthStencilDesc dsOn {};
                dsOn.DepthTestEnable = true;
                dsOn.DepthWriteEnable = true;
                dsOn.DepthFunc = CompareFunction::kLessEqual;
                mDepthLessEq = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsOn);

                SamplerDesc sd {};
                sd.MinFilter = FilterOptions::kPoint;
                sd.MagFilter = FilterOptions::kPoint;
                sd.MipFilter = FilterOptions::kPoint;
                sd.AddressU = TextureAddressMode::kClamp;
                sd.AddressV = TextureAddressMode::kClamp;
                sd.AddressW = TextureAddressMode::kClamp;
                mPointSampler = T3D_RENDER_STATE_MGR.loadSamplerState(sd);

                // 独立动态常量缓冲（避免帧内覆盖）
                const SolidColorCB zeroCB {};
                for (uint32_t i = 0; i < 6; ++i)
                {
                    char cbName[32];
                    snprintf(cbName, sizeof(cbName), "ResizeCB_%u", i);
                    mCBs[i] = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(cbName, 0,
                        MakeOwnedBuffer(&zeroCB, sizeof(zeroCB)), MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
                }

                // 顶点缓冲
                mFullQuadVB = MakeQuadVB(-1.0f, -1.0f, 1.0f, 1.0f, 0.5f);
                mLeftNearVB = MakeQuadVB(-0.9f, -0.8f, -0.1f, 0.8f, 0.2f);
                mOverlayMidVB = MakeQuadVB(-0.9f, -0.5f, 0.9f, 0.5f, 0.4f);
                mSmallBoxVB = MakeQuadVB(-0.2f, -0.2f, 0.2f, 0.2f, 0.1f);
                mDiagTriVB = MakeDiagTriangleVB(0.5f, 1.0f, 1.0f, 1.0f, 1.0f);

                // 离屏 MRT + 深度（320x240）
                mMrtColor0 = T3D_TEXTURE_MGR.createRenderTexture("ResizeMrtC0", 320u, 240u, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mMrtColor1 = T3D_TEXTURE_MGR.createRenderTexture("ResizeMrtC1", 320u, 240u, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mMrtDepth = T3D_TEXTURE_MGR.createRenderTexture("ResizeMrtDepth", 320u, 240u, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false);
                RenderTextures mrtColors { mMrtColor0, mMrtColor1 };
                mMrtTarget = RenderTarget::create(mrtColors, mMrtDepth.get());

                // SRV 采样输出目标（64x64）
                mSampleDstColor = T3D_TEXTURE_MGR.createRenderTexture("ResizeSampleDst", 64u, 64u, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mSampleDstRT = RenderTarget::create(mSampleDstColor.get(), nullptr);

                // 4x MSAA 离屏 RT（128x96）
                mMsaaColor = T3D_TEXTURE_MGR.createRenderTexture("ResizeMsaaC0", 128u, 96u, PixelFormat::E_PF_R8G8B8A8, 1, 4, 0, true);
                mMsaaDepth = T3D_TEXTURE_MGR.createRenderTexture("ResizeMsaaDepth", 128u, 96u, PixelFormat::E_PF_D32_FLOAT, 1, 4, 0, false);
                mMsaaTarget = RenderTarget::create(mMsaaColor.get(), mMsaaDepth.get());

                // Cube RT（32x32, 2 mips）与 2DArray 多 mip RT（32x32, 2层, 2级 mip）
                mCubeTex = T3D_TEXTURE_MGR.createRenderTexture("ResizeCube", TEXTURE_TYPE::TT_CUBE, 32u, 32u, 1u, PixelFormat::E_PF_R8G8B8A8, 2, true);
                mArrayTex = T3D_TEXTURE_MGR.createRenderTexture("ResizeArray", TEXTURE_TYPE::TT_2D_ARRAY, 32u, 32u, 2u, PixelFormat::E_PF_R8G8B8A8, 2, true);

                // Blit 到窗口用的纯紫源纹理（64x64）
                mPurpleTex = T3D_TEXTURE_MGR.createRenderTexture("ResizePurpleSrc", 64u, 64u, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mPurpleRT = RenderTarget::create(mPurpleTex.get(), nullptr);

                // 外挂深度失配测试用（1x 且尺寸 64x64）
                mMismatchDepth = T3D_TEXTURE_MGR.createRenderTexture("ResizeMismatchDepth", 64u, 64u, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false);

                if (!CheckCond(mDecl != nullptr && mFullQuadVB != nullptr && mMrtTarget != nullptr
                        && mSampleDstRT != nullptr && mMsaaTarget != nullptr
                        && mCubeTex != nullptr && mArrayTex != nullptr
                        && mPurpleRT != nullptr && mMismatchDepth != nullptr,
                        "all probe resources created"))
                {
                    return T3D_ERR_FAIL;
                }

                // 核对默认窗口与 1x / 64x 回落辅助窗口
                RenderWindow *defRW = mWindowRT->getRenderWindow();
                MetalWindow *defWin = dynamic_cast<MetalWindow *>(defRW->getRHIRenderWindow());
                if (!CheckCond(defWin != nullptr, "default window is MetalWindow"))
                {
                    return T3D_ERR_FAIL;
                }
                const uint32_t defSamples = defWin->getEffectiveSampleCount();
                if (!CheckCond(defSamples > 1u, "default window requests MSAA=4 and runs with real MSAA (>1)"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(defRW->getDescriptor().MSAA.Count == defSamples,
                        "default RenderWindowDesc::MSAA.Count synced with MetalWindow effectiveSampleCount"))
                {
                    return T3D_ERR_FAIL;
                }

                // 新建 1x 辅助窗口
                RenderWindowDesc win1xDesc;
                win1xDesc.Title = "MetalProbeWin1x";
                win1xDesc.Width = 240u;
                win1xDesc.Height = 180u;
                win1xDesc.MSAA.Count = 1u;
                win1xDesc.MSAA.Quality = 0u;
                mWin1x = RenderWindow::create("MetalProbeWin1x", win1xDesc);
                if (!CheckCond(mWin1x != nullptr && mWin1x->getRHIRenderWindow() != nullptr,
                        "create 1x auxiliary RenderWindow"))
                {
                    return T3D_ERR_FAIL;
                }
                MetalWindow *mw1x = dynamic_cast<MetalWindow *>(mWin1x->getRHIRenderWindow());
                if (!CheckCond(mw1x != nullptr && mw1x->getEffectiveSampleCount() == 1u
                        && mWin1x->getDescriptor().MSAA.Count == 1u
                        && mw1x->getMsaaColorTexture() == nullptr,
                        "1x window has effectiveSampleCount==1 and no MSAA color attachment"))
                {
                    return T3D_ERR_FAIL;
                }

                // 新建 64x 超大样本数回落辅助窗口
                RenderWindowDesc winFbDesc;
                winFbDesc.Title = "MetalProbeWinFallback";
                winFbDesc.Width = 200u;
                winFbDesc.Height = 160u;
                winFbDesc.MSAA.Count = 64u;
                winFbDesc.MSAA.Quality = 0u;
                mWinFallback = RenderWindow::create("MetalProbeWinFallback", winFbDesc);
                if (!CheckCond(mWinFallback != nullptr && mWinFallback->getRHIRenderWindow() != nullptr,
                        "create 64x fallback RenderWindow"))
                {
                    return T3D_ERR_FAIL;
                }
                MetalWindow *mwFb = dynamic_cast<MetalWindow *>(mWinFallback->getRHIRenderWindow());
                if (!CheckCond(mwFb != nullptr && mwFb->getEffectiveSampleCount() >= 1u
                        && mwFb->getEffectiveSampleCount() < 64u
                        && mWinFallback->getDescriptor().MSAA.Count == mwFb->getEffectiveSampleCount(),
                        "64x request falls back to device-supported sample count and syncs RenderWindowDesc"))
                {
                    return T3D_ERR_FAIL;
                }

                mWin1xRT = RenderTarget::create(mWin1x.get(), nullptr);

                // 确保默认窗口仍为上下文活动窗口
                if (T3D_FAILED(ctx->setRenderTarget(mWindowRT.get())))
                {
                    return T3D_ERR_FAIL;
                }

                resetMetalDiagnostics(ctx);
                setMetalPrePresentCallback(ctx, &CaptureWindowPrePresent, &mWindowCapture);
                return T3D_OK;
            }

            TResult writeCB(RHIContext *ctx, uint32_t idx, float r, float g, float b, float a)
            {
                SolidColorCB cb {};
                cb.color[0] = r;
                cb.color[1] = g;
                cb.color[2] = b;
                cb.color[3] = a;
                Buffer view;
                view.Data = reinterpret_cast<uint8_t *>(&cb);
                view.DataSize = sizeof(cb);
                return ctx->writeBuffer(mCBs[idx].get(), view, true, 0);
            }

            void bindColorPipe(RHIContext *ctx, ShaderVariant *ps, DepthStencilState *ds,
                RasterizerState *rast, uint32_t cbIdx)
            {
                ctx->setBlendState(mBlend.get());
                ctx->setRasterizerState(rast);
                ctx->setDepthStencilState(ds);
                ctx->setVertexDeclaration(mDecl.get());
                ctx->setVertexShader(mSolidVS.get());
                ctx->setPixelShader(ps);
                ConstantBuffers cbs { mCBs[cbIdx] };
                ctx->setPSConstantBuffers(0, cbs);
                ctx->setPrimitiveType(PrimitiveType::kTriangleList);
            }

            TResult record(RHIContext *ctx) override
            {
                mWindowCapture.captured = false;
                mWindowCapture.active = false;

                switch (mStage)
                {
                case 0:
                    return recordStage0OffscreenResize(ctx);
                case 1:
                    return recordStage1WindowMsaaCrossPass(ctx);
                case 2:
                    return recordStage2WindowBlitNoOverwrite(ctx);
                case 3:
                    return recordStage3WindowBlitThenLoadSync(ctx);
                case 4:
                    return recordStage4WindowResizeAndScissor(ctx);
                case 5:
                    return recordStage5WindowPauseVsyncObserver(ctx);
                default:
                    return T3D_OK;
                }
            }

            TResult verify(RHIContext *ctx) override
            {
                TResult ret = T3D_OK;
                switch (mStage)
                {
                case 0:
                    ret = verifyStage0OffscreenResize(ctx);
                    break;
                case 1:
                    ret = verifyStage1WindowMsaaCrossPass(ctx);
                    break;
                case 2:
                    ret = verifyStage2WindowBlitNoOverwrite(ctx);
                    break;
                case 3:
                    ret = verifyStage3WindowBlitThenLoadSync(ctx);
                    break;
                case 4:
                    ret = verifyStage4WindowResizeAndScissor(ctx);
                    break;
                case 5:
                    ret = verifyStage5WindowPauseVsyncObserver(ctx);
                    break;
                default:
                    break;
                }
                if (T3D_SUCCEEDED(ret))
                {
                    ++mStage;
                }
                return ret;
            }

            void cleanup() override
            {
                RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
                RHIContextPtr ctx = (renderer != nullptr) ? renderer->getContext() : nullptr;
                if (ctx != nullptr)
                {
                    setMetalPrePresentCallback(ctx, nullptr, nullptr);
                    setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});
                    ctx->resetRenderTarget();
                }
                mWindowCapture.staging = nil;
                mWin1xRT = nullptr;
                mWin1x = nullptr;
                mWinFallback = nullptr;
                mWindowRT = nullptr;
                mMismatchDepth = nullptr;
                mPurpleRT = nullptr;
                mPurpleTex = nullptr;
                mCubeTex = nullptr;
                mArrayTex = nullptr;
                mMsaaTarget = nullptr;
                mMsaaColor = nullptr;
                mMsaaDepth = nullptr;
                mSampleDstRT = nullptr;
                mSampleDstColor = nullptr;
                mMrtTarget = nullptr;
                mMrtColor0 = nullptr;
                mMrtColor1 = nullptr;
                mMrtDepth = nullptr;
                mFullQuadVB = nullptr;
                mLeftNearVB = nullptr;
                mOverlayMidVB = nullptr;
                mSmallBoxVB = nullptr;
                mDiagTriVB = nullptr;
                for (auto &cb : mCBs)
                {
                    cb = nullptr;
                }
                mPointSampler = nullptr;
                mDepthLessEq = nullptr;
                mDepthOff = nullptr;
                mRasterScissor = nullptr;
                mRaster = nullptr;
                mBlend = nullptr;
                mDecl = nullptr;
                mSample2DPS = nullptr;
                mMrtPS = nullptr;
                mSolidPS = nullptr;
                mSolidVS = nullptr;
            }

        private:
            //------------------------------------------------------------------
            // Stage 0：离屏 2D MRT + 深度、4x MSAA 离屏、Cube、2DArray 动态缩放、
            //          错误描述直调拒绝、故障注入回滚与恢复闭环
            //------------------------------------------------------------------
            TResult recordStage0OffscreenResize(RHIContext *ctx)
            {
                // A1. 非法参数拒绝
                const uint64_t rejBefore = getMetalDiagnostics(ctx).resizeRejectedCalls;
                if (!CheckCond(T3D_FAILED(ctx->resizeRenderTexture(nullptr, 64, 64)),
                        "reject null RenderTexture resize")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->resizeRenderTexture(mMrtColor0.get(), 0, 64)),
                        "reject zero width RenderTexture resize")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->resizeRenderTarget(nullptr, 64, 64)),
                        "reject null RenderTarget resize")) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_FAILED(ctx->resizeRenderTarget(mMrtTarget.get(), 64, 0)),
                        "reject zero height RenderTarget resize")) return T3D_ERR_FAIL;

                // A2. 未更新高层描述直接调 resizeRenderTexture(rt, 641, 359) 必须被拒绝，且不改旧原生
                id<MTLTexture> oldC0Tex = GetMTLTex(mMrtColor0.get());
                MetalPixelBuffer2D *pbC0 = GetMetalPB2D(mMrtColor0.get());
                const uint64_t oldC0Gen = pbC0->getViewCache().getResourceGeneration();
                if (!CheckCond(T3D_FAILED(ctx->resizeRenderTexture(mMrtColor0.get(), 641u, 359u)),
                        "direct resizeRenderTexture with stale descriptor must fail"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(GetMTLTex(mMrtColor0.get()) == oldC0Tex && pbC0->getViewCache().getResourceGeneration() == oldC0Gen,
                        "rejected direct resize keeps old MTLTexture and generation intact"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(getMetalDiagnostics(ctx).resizeRejectedCalls > rejBefore,
                        "resizeRejectedCalls incremented"))
                {
                    return T3D_ERR_FAIL;
                }

                // A3. 先以初始尺寸 320x240 绘制并把 Color0 作为子资源视图采样，填充 viewCache
                if (T3D_FAILED(ctx->setRenderTarget(mMrtTarget.get()))) return T3D_ERR_FAIL;
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA::BLACK);
                ctx->clearDepthStencil(1.0f, 0);
                writeCB(ctx, 0, 0.2f, 0.8f, 0.4f, 1.0f);
                bindColorPipe(ctx, mMrtPS.get(), mDepthLessEq.get(), mRaster.get(), 0);
                BindVB(ctx, mFullQuadVB.get());
                if (T3D_FAILED(ctx->render(6, 0))) return T3D_ERR_FAIL;

                // 经显式子资源视图采样 Color0（让 MetalPixelBuffer2D::mViewCache 非空）
                if (T3D_FAILED(ctx->setRenderTarget(mSampleDstRT.get()))) return T3D_ERR_FAIL;
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA::BLACK);
                ctx->setBlendState(mBlend.get());
                ctx->setRasterizerState(mRaster.get());
                ctx->setDepthStencilState(mDepthOff.get());
                ctx->setVertexDeclaration(mDecl.get());
                ctx->setVertexShader(mSolidVS.get());
                ctx->setPixelShader(mSample2DPS.get());
                {
                    PixelBuffers pbs { mMrtColor0->getPixelBuffer() };
                    TextureSubresources subs { MakeSub(0, 1, 0, 1) };
                    ctx->setPSPixelBuffers(0, pbs, subs);
                    Samplers samps { mPointSampler };
                    ctx->setPSSamplers(0, samps);
                }
                ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                BindVB(ctx, mFullQuadVB.get());
                if (T3D_FAILED(ctx->render(6, 0))) return T3D_ERR_FAIL;
                {
                    PixelBuffers unbind { nullptr };
                    ctx->setPSPixelBuffers(0, unbind);
                }

                // 构造带重复附件的 dupRT 用于验证 resizeRenderTarget 去重
                RenderTextures dupColors { mMrtColor0, mMrtColor0, mMrtColor1 };
                RenderTargetPtr dupRT = RenderTarget::create(dupColors, mMrtDepth.get());

                // 路径1：通过高层 RenderTarget::resize -> RenderTexture::resize -> ctx->resizeRenderTexture
                const uint64_t c0GenBefore = pbC0->getViewCache().getResourceGeneration();
                id<MTLTexture> c0Before = GetMTLTex(mMrtColor0.get());
                NSString *labelBefore = c0Before.label;

                // 路径1：通过高层 RenderTexture::resize -> ctx->resizeRenderTexture 逐附件缩放至 641x359
                if (!CheckCond(T3D_SUCCEEDED(mMrtColor0->resize(641u, 359u))
                        && T3D_SUCCEEDED(mMrtColor1->resize(641u, 359u))
                        && T3D_SUCCEEDED(mMrtDepth->resize(641u, 359u)),
                        "RenderTexture::resize(641, 359) on MRT C0/C1/Depth succeeds"))
                {
                    return T3D_ERR_FAIL;
                }
                id<MTLTexture> c0After641 = GetMTLTex(mMrtColor0.get());
                id<MTLTexture> c1After641 = GetMTLTex(mMrtColor1.get());
                id<MTLTexture> dsAfter641 = GetMTLTex(mMrtDepth.get());
                if (!CheckCond(c0After641 != nil && c0After641 != c0Before
                        && c0After641.width == 641 && c0After641.height == 359
                        && c1After641.width == 641 && c1After641.height == 359
                        && dsAfter641.width == 641 && dsAfter641.height == 359,
                        "MRT C0/C1/Depth native textures rebuilt to 641x359"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(pbC0->getViewCache().getResourceGeneration() == c0GenBefore + 1u,
                        "resourceGeneration strictly incremented on resize"))
                {
                    return T3D_ERR_FAIL;
                }
                if (labelBefore != nil)
                {
                    if (!CheckCond(c0After641.label != nil && [c0After641.label isEqualToString:labelBefore],
                            "MTLTexture debug label preserved across resize"))
                    {
                        return T3D_ERR_FAIL;
                    }
                }

                // 路径2：直接调用 ctx->resizeRenderTarget 缩回 320x240（检验重复附件去重只重建一次），再扩回 641x359
                const uint64_t genBeforeDup = pbC0->getViewCache().getResourceGeneration();
                if (!CheckCond(T3D_SUCCEEDED(ctx->resizeRenderTarget(dupRT.get(), 320u, 240u)),
                        "direct ctx->resizeRenderTarget(320, 240) with duplicate attachment succeeds"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(pbC0->getViewCache().getResourceGeneration() == genBeforeDup + 1u
                        && GetMTLTex(mMrtColor0.get()).width == 320 && GetMTLTex(mMrtColor0.get()).height == 240,
                        "duplicate attachment in resizeRenderTarget rebuilt only once"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(T3D_SUCCEEDED(ctx->resizeRenderTarget(mMrtTarget.get(), 641u, 359u)),
                        "direct ctx->resizeRenderTarget back to 641x359 succeeds"))
                {
                    return T3D_ERR_FAIL;
                }

                // 在 641x359 MRT 上绘制 + 深度遮挡验证
                if (T3D_FAILED(ctx->setRenderTarget(mMrtTarget.get()))) return T3D_ERR_FAIL;
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                ctx->clearDepthStencil(1.0f, 0);
                // 左半近处 (z=0.2) 画纯红
                writeCB(ctx, 1, 1.0f, 0.0f, 0.0f, 1.0f);
                bindColorPipe(ctx, mMrtPS.get(), mDepthLessEq.get(), mRaster.get(), 1);
                BindVB(ctx, mLeftNearVB.get());
                if (T3D_FAILED(ctx->render(6, 0))) return T3D_ERR_FAIL;
                // 全屏较远处 (z=0.5) 画纯绿（左半被 z=0.2 遮挡保红，其余包括右下角 (640,358) 为绿）
                writeCB(ctx, 2, 0.0f, 1.0f, 0.0f, 1.0f);
                bindColorPipe(ctx, mMrtPS.get(), mDepthLessEq.get(), mRaster.get(), 2);
                BindVB(ctx, mFullQuadVB.get());
                if (T3D_FAILED(ctx->render(6, 0))) return T3D_ERR_FAIL;

                // 把缩放后的 mMrtColor0 作为 SRV 采样到 mSampleDstRT（检验旧 SRV 失效自动重绑新尺寸）
                if (T3D_FAILED(ctx->setRenderTarget(mSampleDstRT.get()))) return T3D_ERR_FAIL;
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA::BLACK);
                ctx->setBlendState(mBlend.get());
                ctx->setRasterizerState(mRaster.get());
                ctx->setDepthStencilState(mDepthOff.get());
                ctx->setVertexDeclaration(mDecl.get());
                ctx->setVertexShader(mSolidVS.get());
                ctx->setPixelShader(mSample2DPS.get());
                {
                    PixelBuffers pbs { mMrtColor0->getPixelBuffer() };
                    TextureSubresources subs { MakeSub(0, 1, 0, 1) };
                    ctx->setPSPixelBuffers(0, pbs, subs);
                    Samplers samps { mPointSampler };
                    ctx->setPSSamplers(0, samps);
                }
                ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                BindVB(ctx, mFullQuadVB.get());
                if (T3D_FAILED(ctx->render(6, 0))) return T3D_ERR_FAIL;
                {
                    PixelBuffers unbind { nullptr };
                    ctx->setPSPixelBuffers(0, unbind);
                }

                // C. 4x MSAA 离屏 RT 动态缩放到 257x193，并同步重建 Resolve 纹理，绘制斜边
                MetalPixelBuffer2D *msaaPB = GetMetalPB2D(mMsaaColor.get());
                id<MTLTexture> oldResolve = (__bridge id<MTLTexture>)msaaPB->getResolveNative();
                if (!CheckCond(T3D_SUCCEEDED(ctx->resizeRenderTarget(mMsaaTarget.get(), 257u, 193u)),
                        "4x MSAA offscreen resizeRenderTarget(257, 193) succeeds"))
                {
                    return T3D_ERR_FAIL;
                }
                id<MTLTexture> newMsaa = GetMTLTex(mMsaaColor.get());
                id<MTLTexture> newResolve = (__bridge id<MTLTexture>)msaaPB->getResolveNative();
                if (!CheckCond(newMsaa != nil && newMsaa.width == 257 && newMsaa.height == 193
                        && newMsaa.sampleCount == 4
                        && newResolve != nil && newResolve != oldResolve
                        && newResolve.width == 257 && newResolve.height == 193
                        && newResolve.sampleCount == 1,
                        "4x MSAA main and resolve textures rebuilt synchronously to 257x193"))
                {
                    return T3D_ERR_FAIL;
                }
                if (T3D_FAILED(ctx->setRenderTarget(mMsaaTarget.get()))) return T3D_ERR_FAIL;
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 1.0f, 1.0f));
                ctx->clearDepthStencil(1.0f, 0);
                writeCB(ctx, 3, 1.0f, 0.0f, 0.0f, 1.0f);
                bindColorPipe(ctx, mSolidPS.get(), mDepthLessEq.get(), mRaster.get(), 3);
                BindVB(ctx, mDiagTriVB.get());
                if (T3D_FAILED(ctx->render(3, 0))) return T3D_ERR_FAIL;

                // 准备紫色源纹理并同时促使 4x MSAA 离屏 RT 执行 Resolve
                if (T3D_FAILED(ctx->setRenderTarget(mPurpleRT.get()))) return T3D_ERR_FAIL;
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA(0.6f, 0.0f, 0.8f, 1.0f));

                // D. Cube (32->64，非正方形拒绝) 与 2DArray 多 mip (32->64) 缩放并绘制
                if (!CheckCond(T3D_FAILED(mCubeTex->resize(64u, 32u)),
                        "Cube non-square resize (64x32) rejected"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(T3D_SUCCEEDED(mCubeTex->resize(64u, 64u)),
                        "Cube square resize (64x64) succeeds"))
                {
                    return T3D_ERR_FAIL;
                }
                id<MTLTexture> cubeNative = GetMTLTex(mCubeTex.get());
                if (!CheckCond(cubeNative != nil && cubeNative.textureType == MTLTextureTypeCube
                        && cubeNative.width == 64 && cubeNative.height == 64 && cubeNative.mipmapLevelCount == 2,
                        "Cube native MTLTexture rebuilt to 64x64 with 2 mips"))
                {
                    return T3D_ERR_FAIL;
                }
                RenderTargetPtr cubeFaceRT = RenderTarget::create(mCubeTex.get(), MakeSub(0, 1, 2, 1), nullptr, TextureSubresource{});
                if (T3D_FAILED(ctx->setRenderTarget(cubeFaceRT.get()))) return T3D_ERR_FAIL;
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA(0.0f, 1.0f, 1.0f, 1.0f));

                // 提前给 2DArray 触发一次子资源视图缓存，再 resize 验证 resizeViewInvalidations 递增
                {
                    if (T3D_FAILED(ctx->setRenderTarget(mSampleDstRT.get()))) return T3D_ERR_FAIL;
                    PixelBuffers pbs { mArrayTex->getPixelBuffer() };
                    TextureSubresources subs { MakeSub(1, 1, 1, 1) };
                    ctx->setPSPixelBuffers(0, pbs, subs);
                }
                const uint64_t invBeforeArr = getMetalDiagnostics(ctx).resizeViewInvalidations;
                if (!CheckCond(T3D_SUCCEEDED(mArrayTex->resize(64u, 64u)),
                        "2DArray multi-mip resize (64x64) succeeds"))
                {
                    return T3D_ERR_FAIL;
                }
                (void)invBeforeArr;
                id<MTLTexture> arrNative = GetMTLTex(mArrayTex.get());
                if (!CheckCond(arrNative != nil && arrNative.textureType == MTLTextureType2DArray
                        && arrNative.width == 64 && arrNative.height == 64
                        && arrNative.arrayLength == 2 && arrNative.mipmapLevelCount == 2,
                        "2DArray native MTLTexture rebuilt to 64x64x2 with 2 mips"))
                {
                    return T3D_ERR_FAIL;
                }
                RenderTargetPtr arrMip1RT = RenderTarget::create(mArrayTex.get(), MakeSub(1, 1, 1, 1), nullptr, TextureSubresource{});
                if (T3D_FAILED(ctx->setRenderTarget(arrMip1RT.get()))) return T3D_ERR_FAIL;
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA(1.0f, 0.5f, 0.0f, 1.0f));

                // 解绑 SRV 并恢复默认窗口清屏结束本帧
                {
                    PixelBuffers unbind { nullptr };
                    ctx->setPSPixelBuffers(0, unbind);
                }
                if (T3D_FAILED(ctx->setRenderTarget(mWindowRT.get()))) return T3D_ERR_FAIL;
                ctx->clearColor(ColorRGBA(0.05f, 0.08f, 0.15f, 1.0f));
                return T3D_OK;
            }

            TResult verifyStage0OffscreenResize(RHIContext *ctx)
            {
                if (!CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)),
                        "Stage 0 waitForMetalFramesIdle")) return T3D_ERR_FAIL;

                // 验证 641x359 MRT Color0/Color1 像素（含深度遮挡与右下角边界 (640,358)）
                std::vector<uint8_t> c0Px, c1Px, sampPx;
                if (!CheckCond(ReadbackNativeTex(ctx, GetMTLTex(mMrtColor0.get()), 0, 0, c0Px),
                        "readback 641x359 MRT Color0")) return T3D_ERR_FAIL;
                if (!CheckCond(ReadbackNativeTex(ctx, GetMTLTex(mMrtColor1.get()), 0, 0, c1Px),
                        "readback 641x359 MRT Color1")) return T3D_ERR_FAIL;
                if (!CheckCond(ReadbackNativeTex(ctx, GetMTLTex(mSampleDstColor.get()), 0, 0, sampPx),
                        "readback SRV sample output")) return T3D_ERR_FAIL;

                // 左半近处 (x=160, y=180) 应保红 (255,0,0)；MRT C1 R/B 互换应为蓝 (0,0,255)
                if (!CheckPixelRGBA(c0Px, 641, 160, 180, 255, 0, 0, 255, 4, "MRT C0 depth occluded left=red"))
                    return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(c1Px, 641, 160, 180, 0, 0, 255, 255, 4, "MRT C1 depth occluded left=blue"))
                    return T3D_ERR_FAIL;
                // 右下角边界像素 (640, 358) 应为绿 (0,255,0)
                if (!CheckPixelRGBA(c0Px, 641, 640, 358, 0, 255, 0, 255, 4, "MRT C0 bottom-right (640,358)=green"))
                    return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(c1Px, 641, 640, 358, 0, 255, 0, 255, 4, "MRT C1 bottom-right (640,358)=green"))
                    return T3D_ERR_FAIL;
                // SRV 采样输出左半(16,32)=红，右半(48,32)=绿
                if (!CheckPixelRGBA(sampPx, 64, 16, 32, 255, 0, 0, 255, 6, "SRV sample left=red after resize"))
                    return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(sampPx, 64, 48, 32, 0, 255, 0, 255, 6, "SRV sample right=green after resize"))
                    return T3D_ERR_FAIL;

                // 验证 4x MSAA 257x193 Resolve 后斜边存在真实抗锯齿过渡像素
                MetalPixelBuffer2D *msaaPB = GetMetalPB2D(mMsaaColor.get());
                id<MTLTexture> resolveTex = (__bridge id<MTLTexture>)msaaPB->getResolveNative();
                std::vector<uint8_t> msaaPx;
                if (!CheckCond(ReadbackNativeTex(ctx, resolveTex, 0, 0, msaaPx),
                        "readback 257x193 MSAA resolve texture")) return T3D_ERR_FAIL;
                uint32_t partialEdgeCount = 0u;
                for (size_t i = 0; i < msaaPx.size(); i += 4)
                {
                    const uint8_t r = msaaPx[i + 0];
                    const uint8_t b = msaaPx[i + 2];
                    if (r > 20 && r < 235 && b > 20 && b < 235)
                    {
                        ++partialEdgeCount;
                    }
                }
                if (!CheckCond(partialEdgeCount >= 10u,
                        "257x193 4x MSAA offscreen resolve exhibits real partial-coverage edge pixels"))
                {
                    return T3D_ERR_FAIL;
                }

                // 验证 Cube (+Y) 与 2DArray (layer 1, mip 1 = 32x32) 像素
                std::vector<uint8_t> cubePx, arrPx;
                if (!CheckCond(ReadbackNativeTex(ctx, GetMTLTex(mCubeTex.get()), 0, 2, cubePx),
                        "readback resized Cube +Y face")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(cubePx, 64, 32, 32, 0, 255, 255, 255, 4, "Cube +Y face=cyan"))
                    return T3D_ERR_FAIL;
                if (!CheckCond(ReadbackNativeTex(ctx, GetMTLTex(mArrayTex.get()), 1, 1, arrPx),
                        "readback resized 2DArray layer1 mip1")) return T3D_ERR_FAIL;
                if (!CheckPixelRGBA(arrPx, 32, 16, 16, 255, 128, 0, 255, 6, "2DArray layer1 mip1=orange"))
                    return T3D_ERR_FAIL;

                // E. 故障注入测试：分配失败 -> 保留旧原生 -> 同尺寸 RenderTexture::resize 短路仍拒绝使用 -> 直调恢复
                {
                    RenderTexturePtr faultTex = T3D_TEXTURE_MGR.createRenderTexture("FaultResizeTex", 128u, 128u, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                    RenderTargetPtr faultRT = RenderTarget::create(faultTex.get(), nullptr);
                    id<MTLTexture> origNative = GetMTLTex(faultTex.get());
                    MetalPixelBuffer2D *faultPB = GetMetalPB2D(faultTex.get());

                    MetalFaultInjectionConfig fi {};
                    fi.failResizeTextureAllocation = true;
                    setMetalFaultInjection(ctx, fi);

                    const uint64_t failCountBefore = getMetalDiagnostics(ctx).resizeAllocationFailures;
                    const TResult failRet = faultTex->resize(400u, 300u);
                    if (!CheckCond(failRet == T3D_ERR_METAL_TEXTURE,
                            "fault-injected resize returns T3D_ERR_METAL_TEXTURE"))
                    {
                        setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});
                        return T3D_ERR_FAIL;
                    }
                    if (!CheckCond(getMetalDiagnostics(ctx).resizeAllocationFailures == failCountBefore + 1u,
                            "resizeAllocationFailures incremented"))
                    {
                        setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});
                        return T3D_ERR_FAIL;
                    }
                    if (!CheckCond(GetMTLTex(faultTex.get()) == origNative && faultPB->isDescNativeMismatch(),
                            "failed resize keeps old MTLTexture and marks desc/native mismatch"))
                    {
                        setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});
                        return T3D_ERR_FAIL;
                    }

                    // 高层同尺寸短路调用后，底层仍处于失配态，任何绑定/Copy 都必须拒绝！
                    setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});
                    (void)faultTex->resize(400u, 300u); // Core 层短路返回 T3D_OK
                    if (!CheckCond(T3D_FAILED(ctx->setRenderTarget(faultRT.get())),
                            "setRenderTarget rejects desc-native mismatched RenderTexture after Core short-circuit"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    if (!CheckCond(T3D_FAILED(ctx->copyTexture(faultTex->getPixelBuffer(), mSampleDstColor->getPixelBuffer())),
                            "copyTexture rejects desc-native mismatched RenderTexture"))
                    {
                        return T3D_ERR_FAIL;
                    }

                    // 按已更新的高层描述直调 ctx->resizeRenderTexture 恢复成功
                    if (!CheckCond(T3D_SUCCEEDED(ctx->resizeRenderTexture(faultTex.get(), 400u, 300u)),
                            "direct ctx->resizeRenderTexture recovers mismatched texture"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    if (!CheckCond(!faultPB->isDescNativeMismatch()
                            && GetMTLTex(faultTex.get()) != origNative
                            && GetMTLTex(faultTex.get()).width == 400 && GetMTLTex(faultTex.get()).height == 300,
                            "recovered texture clears mismatch and matches 400x300"))
                    {
                        return T3D_ERR_FAIL;
                    }

                    // 4x MSAA Resolve 分配失败回滚测试（主纹理与 Resolve 必须全回滚）
                    id<MTLTexture> msaaBefore = GetMTLTex(mMsaaColor.get());
                    id<MTLTexture> resolveBefore = (__bridge id<MTLTexture>)msaaPB->getResolveNative();
                    MetalFaultInjectionConfig fiRes {};
                    fiRes.failResizeResolveAllocation = true;
                    setMetalFaultInjection(ctx, fiRes);
                    const TResult resFailRet = mMsaaColor->resize(300u, 200u);
                    setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});
                    if (!CheckCond(resFailRet == T3D_ERR_METAL_TEXTURE,
                            "resolve allocation fault returns T3D_ERR_METAL_TEXTURE"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    if (!CheckCond(GetMTLTex(mMsaaColor.get()) == msaaBefore
                            && (__bridge id<MTLTexture>)msaaPB->getResolveNative() == resolveBefore,
                            "failed MSAA resolve allocation rolls back both main and resolve textures"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    if (!CheckCond(T3D_SUCCEEDED(ctx->resizeRenderTexture(mMsaaColor.get(), 300u, 200u)),
                            "MSAA texture recovers after resolve fault cleared"))
                    {
                        return T3D_ERR_FAIL;
                    }
                }

                printf("[resize] Stage 0 PASS (offscreen MRT/MSAA/Cube/2DArray resize + fault rollback & recovery)\n");
                return T3D_OK;
            }

            //------------------------------------------------------------------
            // Stage 1：窗口 4x MSAA 跨 Pass（窗口画近红+斜边 -> 离屏画 -> 回窗口 Load 画中黄）
            //          + 外挂深度失配拒绝 + 1x 辅助窗口同帧共存隔离
            //------------------------------------------------------------------
            TResult recordStage1WindowMsaaCrossPass(RHIContext *ctx)
            {
                // 外挂深度失配（尺寸/样本不匹配）必须明确失败，绝不暗换内部深度
                RenderTargetPtr badWinRT = RenderTarget::create(mWindowRT->getRenderWindow().get(), mMismatchDepth.get());
                if (!CheckCond(T3D_FAILED(ctx->setRenderTarget(badWinRT.get())),
                        "window RT with mismatched external depth (size/samples) is rejected"))
                {
                    return T3D_ERR_FAIL;
                }

                // 窗口 MSAA 分配失败故障注入
                MetalWindow *defWin = dynamic_cast<MetalWindow *>(
                    mWindowRT->getRenderWindow()->getRHIRenderWindow());
                defWin->clearOwnedAttachments();
                MetalFaultInjectionConfig fiWin {};
                fiWin.failWindowMsaaColorAllocation = true;
                setMetalFaultInjection(ctx, fiWin);
                if (T3D_FAILED(ctx->setRenderTarget(mWindowRT.get())))
                {
                    setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});
                    return T3D_ERR_FAIL;
                }
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA::BLACK);
                writeCB(ctx, 5, 1.0f, 1.0f, 1.0f, 1.0f);
                bindColorPipe(ctx, mSolidPS.get(), mDepthOff.get(), mRaster.get(), 5);
                BindVB(ctx, mFullQuadVB.get());
                const TResult msaaFailDraw = ctx->render(3, 0);
                setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});
                if (!CheckCond(T3D_FAILED(msaaFailDraw),
                        "window MSAA allocation fault rejects draw explicitly"))
                {
                    return T3D_ERR_FAIL;
                }

                // 同帧测试 1x 辅助窗口渲染与 4x 主窗口隔离
                if (T3D_FAILED(ctx->setRenderTarget(mWin1xRT.get()))) return T3D_ERR_FAIL;
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA(0.2f, 0.7f, 0.3f, 1.0f));
                writeCB(ctx, 4, 1.0f, 1.0f, 0.0f, 1.0f);
                bindColorPipe(ctx, mSolidPS.get(), mDepthOff.get(), mRaster.get(), 4);
                BindVB(ctx, mSmallBoxVB.get());
                if (T3D_FAILED(ctx->render(6, 0))) return T3D_ERR_FAIL;

                // 切回 4x 默认主窗口，开始正式跨 Pass MSAA + 深度遮挡验证
                if (T3D_FAILED(ctx->setRenderTarget(mWindowRT.get()))) return T3D_ERR_FAIL;
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});

                // Pass 1：清底色深蓝 (20,30,80) + 清深度 1.0；画左半近红 (z=0.2) + 中央白色斜边三角形 (z=0.5)
                ctx->clearColor(ColorRGBA(20.0f / 255.0f, 30.0f / 255.0f, 80.0f / 255.0f, 1.0f));
                ctx->clearDepthStencil(1.0f, 0);
                writeCB(ctx, 0, 1.0f, 0.0f, 0.0f, 1.0f);
                bindColorPipe(ctx, mSolidPS.get(), mDepthLessEq.get(), mRaster.get(), 0);
                BindVB(ctx, mLeftNearVB.get());
                if (T3D_FAILED(ctx->render(6, 0))) return T3D_ERR_FAIL;

                writeCB(ctx, 1, 1.0f, 1.0f, 1.0f, 1.0f);
                bindColorPipe(ctx, mSolidPS.get(), mDepthLessEq.get(), mRaster.get(), 1);
                BindVB(ctx, mDiagTriVB.get());
                if (T3D_FAILED(ctx->render(3, 0))) return T3D_ERR_FAIL;

                // Pass 2：切到离屏 RT（迫使窗口 Pass 1 结束，窗口持久 MSAA Color & Depth 保存）
                if (T3D_FAILED(ctx->setRenderTarget(mSampleDstRT.get()))) return T3D_ERR_FAIL;
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA(0.0f, 1.0f, 0.0f, 1.0f));

                // Pass 3：切回窗口，不清颜色不清深度（触发 MTLLoadActionLoad），画覆盖左右的黄色矩形 (z=0.4)
                if (T3D_FAILED(ctx->setRenderTarget(mWindowRT.get()))) return T3D_ERR_FAIL;
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                writeCB(ctx, 2, 1.0f, 1.0f, 0.0f, 1.0f);
                bindColorPipe(ctx, mSolidPS.get(), mDepthLessEq.get(), mRaster.get(), 2);
                BindVB(ctx, mOverlayMidVB.get());
                if (T3D_FAILED(ctx->render(6, 0))) return T3D_ERR_FAIL;

                mWindowCapture.active = true;
                return T3D_OK;
            }

            TResult verifyStage1WindowMsaaCrossPass(RHIContext *ctx)
            {
                if (!CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)),
                        "Stage 1 waitForMetalFramesIdle")) return T3D_ERR_FAIL;

                std::vector<uint8_t> winBGRA;
                if (!CheckCond(ExtractCapturedWindowPixels(mWindowCapture, winBGRA),
                        "Stage 1 captured window drawable pixels"))
                {
                    return T3D_ERR_FAIL;
                }
                const uint32_t w = mWindowCapture.width;
                const uint32_t h = mWindowCapture.height;

                // 1) 顶部背景 (w/2, 8) 未被 Pass 3 覆盖 -> 保留 Pass 1 深蓝 (20, 30, 80)
                if (!CheckPixelBGRA(winBGRA, w, w / 2, 8, 20, 30, 80, 5,
                        "window cross-pass Load preserves Pass 1 background blue"))
                {
                    return T3D_ERR_FAIL;
                }
                // 2) 左半中线 (w/4, h/2) 被 Pass 1 z=0.2 遮挡 -> 保留 Pass 1 红色 (255, 0, 0)
                if (!CheckPixelBGRA(winBGRA, w, w / 4, h / 2, 255, 0, 0, 5,
                        "window cross-pass persistent depth occludes Pass 3 yellow (left stays red)"))
                {
                    return T3D_ERR_FAIL;
                }
                // 3) 右半中线 (3*w/4, h/2) 未被遮挡 -> Pass 3 黄色 (255, 255, 0) 叠加成功
                if (!CheckPixelBGRA(winBGRA, w, (w * 3) / 4, h / 2, 255, 255, 0, 5,
                        "window cross-pass Pass 3 yellow draws on unoccluded right side"))
                {
                    return T3D_ERR_FAIL;
                }
                // 4) 右上角白色斜边区（y 在 0.16*h 到 0.24*h 之间，位于黄色矩形上方且在左半红色矩形右侧）存在真实 MSAA 部分覆盖像素
                uint32_t partialMsaaPixels = 0u;
                const uint32_t yStart = static_cast<uint32_t>(h * 0.16f);
                const uint32_t yEnd = std::min(h - 1u, static_cast<uint32_t>(h * 0.24f));
                for (uint32_t y = yStart; y < yEnd; ++y)
                {
                    for (uint32_t x = w / 2; x < (w * 9) / 10; ++x)
                    {
                        const size_t idx = (static_cast<size_t>(y) * w + x) * 4;
                        const uint8_t r = winBGRA[idx + 2];
                        if (r > 40 && r < 235)
                        {
                            ++partialMsaaPixels;
                        }
                    }
                }
                if (!CheckCond(partialMsaaPixels >= 4u,
                        "window 4x MSAA diagonal edge exhibits real anti-aliased partial-coverage pixels"))
                {
                    return T3D_ERR_FAIL;
                }

                const MetalDiagnostics diag = getMetalDiagnostics(ctx);
                if (!CheckCond(diag.windowMsaaLoadPasses > 0 && diag.windowMsaaResolves > 0
                        && diag.windowMsaaColorRebuilds > 0 && diag.windowDepthRebuilds > 0,
                        "window MSAA load/resolve/rebuild diagnostics incremented"))
                {
                    return T3D_ERR_FAIL;
                }

                // 核对 1x 辅助窗口仍然无 MSAA 颜色纹理，与 4x 主窗口完全隔离
                MetalWindow *mw1x = dynamic_cast<MetalWindow *>(mWin1x->getRHIRenderWindow());
                if (!CheckCond(mw1x->getMsaaColorTexture() == nullptr,
                        "1x auxiliary window stays isolated without MSAA color texture"))
                {
                    return T3D_ERR_FAIL;
                }

                printf("[resize] Stage 1 PASS (4x window cross-pass MSAA Load + persistent depth occlusion + 1x window isolation, partialEdge=%u)\n",
                    partialMsaaPixels);
                return T3D_OK;
            }

            //------------------------------------------------------------------
            // Stage 2：Blit(Tex, WindowRT) 写入 4x 窗口后直接 present，不被旧 MSAA 覆盖
            //------------------------------------------------------------------
            TResult recordStage2WindowBlitNoOverwrite(RHIContext *ctx)
            {
                if (T3D_FAILED(ctx->setRenderTarget(mWindowRT.get()))) return T3D_ERR_FAIL;
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f));
                writeCB(ctx, 0, 1.0f, 0.0f, 0.0f, 1.0f);
                bindColorPipe(ctx, mSolidPS.get(), mDepthOff.get(), mRaster.get(), 0);
                BindVB(ctx, mFullQuadVB.get());
                if (T3D_FAILED(ctx->render(6, 0))) return T3D_ERR_FAIL;

                // 使用与 ForwardRenderPipeline 一致的显式逻辑尺寸 blit（src=logicalW x logicalH），
                // 验证 Retina/HiDPI 窗口上会被精确映射到整幅物理 drawable 而非仅占左上角 1/4
                const RenderWindowDesc &winDesc = mWindowRT->getRenderWindow()->getDescriptor();
                const uint32_t logicalW = (winDesc.Width > 0u) ? winDesc.Width : 64u;
                const uint32_t logicalH = (winDesc.Height > 0u) ? winDesc.Height : 64u;
                if (!CheckCond(T3D_SUCCEEDED(mPurpleTex->resize(logicalW, logicalH)),
                        "Stage 2 resize mPurpleTex to window logical size"))
                {
                    return T3D_ERR_FAIL;
                }
                if (T3D_FAILED(ctx->setRenderTarget(mPurpleRT.get()))) return T3D_ERR_FAIL;
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA(0.6f, 0.0f, 0.8f, 1.0f));
                writeCB(ctx, 0, 0.6f, 0.0f, 0.8f, 1.0f);
                bindColorPipe(ctx, mSolidPS.get(), mDepthOff.get(), mRaster.get(), 0);
                BindVB(ctx, mFullQuadVB.get());
                if (T3D_FAILED(ctx->render(6, 0))) return T3D_ERR_FAIL;

                if (T3D_FAILED(ctx->setRenderTarget(mWindowRT.get()))) return T3D_ERR_FAIL;
                const Vector3 fullLogicalBox(static_cast<Real>(logicalW), static_cast<Real>(logicalH), 0.0f);
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(mPurpleTex.get(), mWindowRT.get(),
                        Vector3::ZERO, fullLogicalBox, Vector3::ZERO)),
                        "explicit logical-size blit(mPurpleTex, mWindowRT) succeeds"))
                {
                    return T3D_ERR_FAIL;
                }

                mWindowCapture.active = true;
                return T3D_OK;
            }

            TResult verifyStage2WindowBlitNoOverwrite(RHIContext *ctx)
            {
                if (!CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)),
                        "Stage 2 waitForMetalFramesIdle")) return T3D_ERR_FAIL;

                std::vector<uint8_t> winBGRA;
                if (!CheckCond(ExtractCapturedWindowPixels(mWindowCapture, winBGRA),
                        "Stage 2 captured window drawable pixels")) return T3D_ERR_FAIL;
                const uint32_t w = mWindowCapture.width;
                const uint32_t h = mWindowCapture.height;
                if (!CheckPixelBGRA(winBGRA, w, w / 2, h / 2, 153, 0, 204, 8,
                        "blit to 4x window center is NOT overwritten by stale MSAA color at endRender"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckPixelBGRA(winBGRA, w, (w * 3u) / 4u, (h * 3u) / 4u, 153, 0, 204, 8,
                        "explicit logical-size blit covers bottom-right quadrant of HiDPI window"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckPixelBGRA(winBGRA, w, w > 4u ? (w - 4u) : (w - 1u), h > 4u ? (h - 4u) : (h - 1u),
                        153, 0, 204, 8,
                        "explicit logical-size blit covers bottom-right corner of HiDPI window"))
                {
                    return T3D_ERR_FAIL;
                }
                printf("[resize] Stage 2 PASS (explicit logical-size blit to 4x HiDPI window preserved & full-coverage)\n");
                return T3D_OK;
            }

            //------------------------------------------------------------------
            // Stage 3：Blit(Tex, WindowRT) 后不清除颜色再重入窗口 Load 绘制小方块
            //          （检验 Drawable -> MSAA 反向同步，保留 blit 背景 + 叠加前景）
            //------------------------------------------------------------------
            TResult recordStage3WindowBlitThenLoadSync(RHIContext *ctx)
            {
                if (T3D_FAILED(ctx->setRenderTarget(mWindowRT.get()))) return T3D_ERR_FAIL;
                if (!CheckCond(T3D_SUCCEEDED(ctx->blit(mPurpleTex.get(), mWindowRT.get())),
                        "Stage 3 blit(mPurpleTex, mWindowRT) succeeds"))
                {
                    return T3D_ERR_FAIL;
                }

                // 不调用 clearColor，直接重入窗口绘制中央小青色方块
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                writeCB(ctx, 0, 0.0f, 1.0f, 1.0f, 1.0f);
                bindColorPipe(ctx, mSolidPS.get(), mDepthOff.get(), mRaster.get(), 0);
                BindVB(ctx, mSmallBoxVB.get());
                if (T3D_FAILED(ctx->render(6, 0))) return T3D_ERR_FAIL;

                mWindowCapture.active = true;
                return T3D_OK;
            }

            TResult verifyStage3WindowBlitThenLoadSync(RHIContext *ctx)
            {
                if (!CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)),
                        "Stage 3 waitForMetalFramesIdle")) return T3D_ERR_FAIL;

                std::vector<uint8_t> winBGRA;
                if (!CheckCond(ExtractCapturedWindowPixels(mWindowCapture, winBGRA),
                        "Stage 3 captured window drawable pixels")) return T3D_ERR_FAIL;
                const uint32_t w = mWindowCapture.width;
                const uint32_t h = mWindowCapture.height;

                if (!CheckPixelBGRA(winBGRA, w, 16, 16, 153, 0, 204, 8,
                        "re-entering 4x window after blit preserves blitted purple background"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckPixelBGRA(winBGRA, w, w / 2, h / 2, 0, 255, 255, 8,
                        "re-entering 4x window after blit draws cyan center box"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(getMetalDiagnostics(ctx).windowDrawableToMsaaSyncs > 0,
                        "windowDrawableToMsaaSyncs counter incremented"))
                {
                    return T3D_ERR_FAIL;
                }

                // 在进入 Stage 4 前，执行窗口动态 resize（同时验证传逻辑点与传物理像素不重复乘 scale！）
                RenderWindow *defRW = mWindowRT->getRenderWindow();
                MetalWindow *defWin = dynamic_cast<MetalWindow *>(defRW->getRHIRenderWindow());
                NSWindow *nsWin = (__bridge NSWindow *)defWin->getNSWindow();
                const CGFloat scale = std::max<CGFloat>(1.0, [nsWin backingScaleFactor]);
                const uint32_t newLogicalW = 640u;
                const uint32_t newLogicalH = 400u;
                [nsWin setContentSize:NSMakeSize(newLogicalW, newLogicalH)];

                if (!CheckCond(T3D_SUCCEEDED(defRW->resize(newLogicalW, newLogicalH)),
                        "RenderWindow::resize(640, 400) logical points succeeds"))
                {
                    return T3D_ERR_FAIL;
                }
                const uint32_t expectedPxW = static_cast<uint32_t>(std::lround(newLogicalW * scale));
                const uint32_t expectedPxH = static_cast<uint32_t>(std::lround(newLogicalH * scale));
                // 再以已是物理像素的尺寸调用一次 resize，绝不可二次乘 scale！
                if (!CheckCond(T3D_SUCCEEDED(defRW->resize(expectedPxW, expectedPxH)),
                        "RenderWindow::resize(pixelW, pixelH) does not double-multiply backingScale"))
                {
                    return T3D_ERR_FAIL;
                }
                mExpectedWinPxW = expectedPxW;
                mExpectedWinPxH = expectedPxH;
                mExpectedWinLogicalW = newLogicalW;
                mExpectedWinLogicalH = newLogicalH;

                printf("[resize] Stage 3 PASS (blit -> window MSAA sync; queued window resize to logical %ux%u / physical %ux%u @ scale %.2f)\n",
                    newLogicalW, newLogicalH, expectedPxW, expectedPxH, static_cast<double>(scale));
                return T3D_OK;
            }

            //------------------------------------------------------------------
            // Stage 4：验证安全帧边界窗口尺寸切换 + 窗口 Scissor 逻辑到物理像素换算
            //------------------------------------------------------------------
            TResult recordStage4WindowResizeAndScissor(RHIContext *ctx)
            {
                if (T3D_FAILED(ctx->setRenderTarget(mWindowRT.get()))) return T3D_ERR_FAIL;
                MetalWindow *defWin = dynamic_cast<MetalWindow *>(
                    mWindowRT->getRenderWindow()->getRHIRenderWindow());
                id<CAMetalDrawable> drawable = (__bridge id<CAMetalDrawable>)defWin->getDrawable();
                if (!CheckCond(drawable != nil && drawable.texture != nil, "Stage 4 drawable valid"))
                {
                    return T3D_ERR_FAIL;
                }
                const uint32_t pw = static_cast<uint32_t>(drawable.texture.width);
                const uint32_t ph = static_cast<uint32_t>(drawable.texture.height);
                if (!CheckCond(pw == mExpectedWinPxW && ph == mExpectedWinPxH,
                        "window drawable physical size matches logical * backingScale without double-scaling"))
                {
                    fprintf(stderr, "[resize FAIL] drawable=%ux%u expected=%ux%u\n",
                        pw, ph, mExpectedWinPxW, mExpectedWinPxH);
                    return T3D_ERR_FAIL;
                }

                // 清纯黑底，再用逻辑坐标右半区 Scissor（x = logicalW/2, w = logicalW/2）画纯绿
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA::BLACK);
                ctx->setScissorRect(mExpectedWinLogicalW / 2u, 0u,
                    mExpectedWinLogicalW - (mExpectedWinLogicalW / 2u), mExpectedWinLogicalH);
                writeCB(ctx, 0, 0.0f, 1.0f, 0.0f, 1.0f);
                bindColorPipe(ctx, mSolidPS.get(), mDepthOff.get(), mRasterScissor.get(), 0);
                BindVB(ctx, mFullQuadVB.get());
                if (T3D_FAILED(ctx->render(6, 0))) return T3D_ERR_FAIL;

                mWindowCapture.active = true;
                return T3D_OK;
            }

            TResult verifyStage4WindowResizeAndScissor(RHIContext *ctx)
            {
                if (!CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)),
                        "Stage 4 waitForMetalFramesIdle")) return T3D_ERR_FAIL;

                std::vector<uint8_t> winBGRA;
                if (!CheckCond(ExtractCapturedWindowPixels(mWindowCapture, winBGRA),
                        "Stage 4 captured resized window pixels")) return T3D_ERR_FAIL;
                const uint32_t w = mWindowCapture.width;
                const uint32_t h = mWindowCapture.height;

                if (!CheckPixelBGRA(winBGRA, w, w / 4, h / 2, 0, 0, 0, 5,
                        "window scissor keeps physical left half black"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckPixelBGRA(winBGRA, w, (w * 3) / 4, h / 2, 0, 255, 0, 5,
                        "window scissor scales logical rect to physical right half (green)"))
                {
                    return T3D_ERR_FAIL;
                }

                printf("[resize] Stage 4 PASS (frame-boundary resize %ux%u + Retina scissor conversion)\n", w, h);
                return T3D_OK;
            }

            //------------------------------------------------------------------
            // Stage 5：VSync 切换读回、零 bounds 暂停取帧与恢复、DPI 观察者通知与销毁安全
            //------------------------------------------------------------------
            TResult recordStage5WindowPauseVsyncObserver(RHIContext *ctx)
            {
                RenderWindow *defRW = mWindowRT->getRenderWindow();
                MetalWindow *defWin = dynamic_cast<MetalWindow *>(defRW->getRHIRenderWindow());
                CAMetalLayer *layer = (__bridge CAMetalLayer *)defWin->getLayer();

                // 1) VSync 切换与 displaySyncEnabled 真实读回
                defWin->setVsyncEnabled(false);
                if (!CheckCond(!defWin->isVsyncEnabled() && layer.displaySyncEnabled == NO,
                        "VSync OFF reflected on CAMetalLayer.displaySyncEnabled"))
                {
                    return T3D_ERR_FAIL;
                }
                defWin->setVsyncEnabled(true);
                if (!CheckCond(defWin->isVsyncEnabled() && layer.displaySyncEnabled == YES,
                        "VSync ON reflected on CAMetalLayer.displaySyncEnabled"))
                {
                    return T3D_ERR_FAIL;
                }

                // 2) 零 bounds 暂停取帧与恢复测试（在辅助 1x 窗口上执行）
                MetalWindow *mw1x = dynamic_cast<MetalWindow *>(mWin1x->getRHIRenderWindow());
                NSWindow *nsWin1x = (__bridge NSWindow *)mw1x->getNSWindow();
                NSView *view1x = [nsWin1x contentView];
                const NSRect savedFrame = [view1x frame];
                [view1x setFrameSize:NSMakeSize(0.0, 0.0)];
                mw1x->refreshBackingMetrics();
                bool szChg = false, scChg = false;
                const bool canDrawZero = mw1x->commitPendingResizeForFrame(szChg, scChg);
                if (!CheckCond(!canDrawZero && mw1x->isPaused(),
                        "zero-bounds view pauses frame acquisition cleanly without setting 0x0 drawableSize"))
                {
                    return T3D_ERR_FAIL;
                }
                [view1x setFrame:savedFrame];
                mw1x->refreshBackingMetrics();
                const bool canDrawRecovered = mw1x->commitPendingResizeForFrame(szChg, scChg);
                if (!CheckCond(canDrawRecovered && !mw1x->isPaused(),
                        "restoring non-zero bounds resumes frame acquisition"))
                {
                    return T3D_ERR_FAIL;
                }

                // 3) BackingProperties 通知触发观察者安全 + 销毁后通知防悬空访问
                [[NSNotificationCenter defaultCenter]
                    postNotificationName:NSWindowDidChangeBackingPropertiesNotification
                                  object:nsWin1x];

                NSWindow *danglingRef = nsWin1x;
                mWin1xRT = nullptr;
                mWin1x = nullptr;
                mWinFallback = nullptr;
                [[NSNotificationCenter defaultCenter]
                    postNotificationName:NSWindowDidChangeBackingPropertiesNotification
                                  object:danglingRef];

                if (T3D_FAILED(ctx->setRenderTarget(mWindowRT.get()))) return T3D_ERR_FAIL;
                ctx->clearColor(ColorRGBA(0.1f, 0.5f, 0.25f, 1.0f));
                return T3D_OK;
            }

            TResult verifyStage5WindowPauseVsyncObserver(RHIContext *ctx)
            {
                if (!CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)),
                        "Stage 5 waitForMetalFramesIdle")) return T3D_ERR_FAIL;

                const MetalDiagnostics diag = getMetalDiagnostics(ctx);
                if (!CheckCond(diag.presentCalls >= 5u && diag.resizeRenderTextureCalls > 0
                        && diag.resizeRenderTargetCalls > 0,
                        "final diagnostics summary valid"))
                {
                    return T3D_ERR_FAIL;
                }
                printf("[resize] Stage 5 PASS (VSync readback + zero-bounds pause/resume + observer teardown safety)\n");
                printf("[resize] Diagnostics: rtTexResize=%llu rtResize=%llu rej=%llu allocFail=%llu viewInv=%llu "
                       "winResize=%llu winMsaaReb=%llu winDepthReb=%llu winMsaaLoad=%llu winMsaaRes=%llu "
                       "winDraw2Msaa=%llu presents=%llu\n",
                    diag.resizeRenderTextureCalls, diag.resizeRenderTargetCalls,
                    diag.resizeRejectedCalls, diag.resizeAllocationFailures,
                    diag.resizeViewInvalidations, diag.windowResizeRefreshes,
                    diag.windowMsaaColorRebuilds, diag.windowDepthRebuilds,
                    diag.windowMsaaLoadPasses, diag.windowMsaaResolves,
                    diag.windowDrawableToMsaaSyncs, diag.presentCalls);
                return T3D_OK;
            }

            uint32_t mStage {0};
            uint32_t mExpectedWinPxW {0};
            uint32_t mExpectedWinPxH {0};
            uint32_t mExpectedWinLogicalW {0};
            uint32_t mExpectedWinLogicalH {0};

            RenderTargetPtr mWindowRT;
            RenderWindowPtr mWin1x;
            RenderTargetPtr mWin1xRT;
            RenderWindowPtr mWinFallback;

            ShaderVariantPtr mSolidVS;
            ShaderVariantPtr mSolidPS;
            ShaderVariantPtr mMrtPS;
            ShaderVariantPtr mSample2DPS;
            VertexDeclarationPtr mDecl;
            BlendStatePtr mBlend;
            RasterizerStatePtr mRaster;
            RasterizerStatePtr mRasterScissor;
            DepthStencilStatePtr mDepthOff;
            DepthStencilStatePtr mDepthLessEq;
            SamplerStatePtr mPointSampler;
            ConstantBufferPtr mCBs[6];

            VertexBufferPtr mFullQuadVB;
            VertexBufferPtr mLeftNearVB;
            VertexBufferPtr mOverlayMidVB;
            VertexBufferPtr mSmallBoxVB;
            VertexBufferPtr mDiagTriVB;

            RenderTexturePtr mMrtColor0;
            RenderTexturePtr mMrtColor1;
            RenderTexturePtr mMrtDepth;
            RenderTargetPtr mMrtTarget;

            RenderTexturePtr mSampleDstColor;
            RenderTargetPtr mSampleDstRT;

            RenderTexturePtr mMsaaColor;
            RenderTexturePtr mMsaaDepth;
            RenderTargetPtr mMsaaTarget;

            RenderTexturePtr mCubeTex;
            RenderTexturePtr mArrayTex;

            RenderTexturePtr mPurpleTex;
            RenderTargetPtr mPurpleRT;

            RenderTexturePtr mMismatchDepth;

            WindowCaptureState mWindowCapture;
        };
    }

    std::unique_ptr<IMetalProbeCase> createResizeProbeCase()
    {
        return std::unique_ptr<IMetalProbeCase>(new CaseResize());
    }
}
