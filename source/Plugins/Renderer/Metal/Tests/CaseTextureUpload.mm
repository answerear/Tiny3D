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

#import <Metal/Metal.h>

#if !__has_feature(objc_arc)
#error "CaseTextureUpload.mm must be compiled with ARC (-fobjc-arc)"
#endif

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        struct QuadVert
        {
            float x, y, z;
            float u, v;
        };

        struct SampleParamsCB
        {
            float p0, p1, p2, p3; // x=mip / dirX / z / u, y=slice / dirY / v, z=dirZ, w=unused
        };

        bool CheckCond(bool cond, const char *msg)
        {
            if (!cond)
            {
                fprintf(stderr, "[texture-upload FAIL] %s\n", msg);
                return false;
            }
            return true;
        }

        bool IsPBValid(const PixelBuffer *pb)
        {
            return pb != nullptr && pb->getRHIResource() != nullptr
                && pb->getRHIResource()->getNativeObject() != nullptr;
        }

        bool CheckNearU8(uint8_t actual, uint8_t expected, int tol, const char *msg)
        {
            const int diff = std::abs(static_cast<int>(actual) - static_cast<int>(expected));
            if (diff > tol)
            {
                fprintf(stderr, "[texture-upload FAIL] %s (actual=%u, expected=%u, tol=%d)\n",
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
                fprintf(stderr, "[texture-upload FAIL] %s (pixel out of bounds)\n", msg);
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
            if (data != nullptr && size > 0)
            {
                memcpy(buf.Data, data, size);
            }
            return buf;
        }

        void FillRGBA8(uint8_t *dst, size_t pixelCount, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
        {
            for (size_t i = 0; i < pixelCount; ++i)
            {
                dst[i * 4 + 0] = r;
                dst[i * 4 + 1] = g;
                dst[i * 4 + 2] = b;
                dst[i * 4 + 3] = a;
            }
        }

        // 构造纯色 BC3 (DXT5) 16 字节块：alpha 恒定 255，RGB565 恒定 (r, g, b)
        void WriteSolidBC3Block(uint8_t *dst16, uint8_t r, uint8_t g, uint8_t b)
        {
            // Alpha block (8 bytes): alpha0 = 255, alpha1 = 255, all 3-bit indices = 0
            dst16[0] = 255;
            dst16[1] = 255;
            memset(dst16 + 2, 0, 6);
            // Color block (8 bytes): RGB565 c0 = c1, all 2-bit indices = 0
            const uint16_t r5 = static_cast<uint16_t>((r >> 3) & 0x1F);
            const uint16_t g6 = static_cast<uint16_t>((g >> 2) & 0x3F);
            const uint16_t b5 = static_cast<uint16_t>((b >> 3) & 0x1F);
            const uint16_t rgb565 = static_cast<uint16_t>((r5 << 11) | (g6 << 5) | b5);
            dst16[8]  = static_cast<uint8_t>(rgb565 & 0xFF);
            dst16[9]  = static_cast<uint8_t>((rgb565 >> 8) & 0xFF);
            dst16[10] = static_cast<uint8_t>(rgb565 & 0xFF);
            dst16[11] = static_cast<uint8_t>((rgb565 >> 8) & 0xFF);
            memset(dst16 + 12, 0, 4);
        }

        void FillBC3Mip(std::vector<uint8_t> &out, uint32_t w, uint32_t h, uint8_t r, uint8_t g, uint8_t b)
        {
            const uint32_t bx = (w + 3) / 4;
            const uint32_t by = (h + 3) / 4;
            const size_t blocks = static_cast<size_t>(bx) * by;
            const size_t oldSize = out.size();
            out.resize(oldSize + blocks * 16);
            for (size_t i = 0; i < blocks; ++i)
            {
                WriteSolidBC3Block(out.data() + oldSize + i * 16, r, g, b);
            }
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
            const NSUInteger h = (tex.textureType == MTLTextureType1D || tex.textureType == MTLTextureType1DArray)
                ? 1
                : TextureSubresource::getMipSize(static_cast<uint32_t>(tex.height), mipLevel);
            const NSUInteger rowBytes = w * bpp;
            const NSUInteger alignedRowBytes = ((rowBytes + 255) / 256) * 256;
            const NSUInteger totalBytes = alignedRowBytes * h;
            const NSUInteger copyBytesPerRow = (tex.textureType == MTLTextureType1D || tex.textureType == MTLTextureType1DArray)
                ? 0 : alignedRowBytes;
            const NSUInteger copyBytesPerImage = (tex.textureType == MTLTextureType1D || tex.textureType == MTLTextureType1DArray)
                ? 0 : totalBytes;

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
           destinationBytesPerRow:copyBytesPerRow
         destinationBytesPerImage:copyBytesPerImage];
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
                const NSUInteger srcStride = (h == 1) ? 0 : alignedRowBytes;
                memcpy(outData.data() + y * rowBytes, src + y * srcStride, rowBytes);
            }
            return true;
        }

        bool ReadbackPB4Bpp(RHIContext *ctx, PixelBuffer *pb, std::vector<uint8_t> &outData,
            uint32_t mipLevel = 0, uint32_t slice = 0, uint32_t zSlice = 0)
        {
            if (pb == nullptr || pb->getRHIResource() == nullptr)
            {
                return false;
            }
            void *native = pb->getRHIResource()->getNativeObject();
            if (native == nullptr)
            {
                return false;
            }
            return ReadbackNativeTexture(ctx, (__bridge id<MTLTexture>)native, mipLevel, slice, zSlice, 4, outData);
        }

        const char *kQuadVS = R"(
#include <metal_stdlib>
using namespace metal;

struct VSIn {
    float3 pos [[attribute(0)]];
    float2 uv  [[attribute(1)]];
};

struct VSOut {
    float4 pos [[position]];
    float2 uv;
};

vertex VSOut main0(VSIn in [[stage_in]]) {
    VSOut out;
    out.pos = float4(in.pos, 1.0f);
    out.uv = in.uv;
    return out;
}
)";

        const char *kSolidRedPS = R"(
#include <metal_stdlib>
using namespace metal;

struct PSIn {
    float4 pos [[position]];
    float2 uv;
};

fragment float4 main0(PSIn in [[stage_in]]) {
    return float4(1.0f, 0.0f, 0.0f, 1.0f);
}
)";

        const char *kSample1DPS = R"(
#include <metal_stdlib>
using namespace metal;

struct PSIn {
    float4 pos [[position]];
    float2 uv;
};

fragment float4 main0(PSIn in [[stage_in]],
    texture1d<float> gTex [[texture(0)]],
    sampler gSamp [[sampler(0)]]) {
    return gTex.sample(gSamp, in.uv.x);
}
)";

        const char *kSample1DArrayPS = R"(
#include <metal_stdlib>
using namespace metal;

struct SampleParams {
    float4 p;
};

struct PSIn {
    float4 pos [[position]];
    float2 uv;
};

fragment float4 main0(PSIn in [[stage_in]],
    constant SampleParams &params [[buffer(0)]],
    texture1d_array<float> gTex [[texture(0)]],
    sampler gSamp [[sampler(0)]]) {
    return gTex.sample(gSamp, in.uv.x, uint(params.p.y));
}
)";

        const char *kSample2DMipPS = R"(
#include <metal_stdlib>
using namespace metal;

struct SampleParams {
    float4 p;
};

struct PSIn {
    float4 pos [[position]];
    float2 uv;
};

fragment float4 main0(PSIn in [[stage_in]],
    constant SampleParams &params [[buffer(0)]],
    texture2d<float> gTex [[texture(0)]],
    sampler gSamp [[sampler(0)]]) {
    return gTex.sample(gSamp, in.uv, level(params.p.x));
}
)";

        const char *kSample2DUVParamPS = R"(
#include <metal_stdlib>
using namespace metal;

struct SampleParams {
    float4 p;
};

struct PSIn {
    float4 pos [[position]];
    float2 uv;
};

fragment float4 main0(PSIn in [[stage_in]],
    constant SampleParams &params [[buffer(0)]],
    texture2d<float> gTex [[texture(0)]],
    sampler gSamp [[sampler(0)]]) {
    return gTex.sample(gSamp, float2(params.p.x, params.p.y), level(0.0f));
}
)";

        const char *kSample2DArrayPS = R"(
#include <metal_stdlib>
using namespace metal;

struct SampleParams {
    float4 p;
};

struct PSIn {
    float4 pos [[position]];
    float2 uv;
};

fragment float4 main0(PSIn in [[stage_in]],
    constant SampleParams &params [[buffer(0)]],
    texture2d_array<float> gTex [[texture(0)]],
    sampler gSamp [[sampler(0)]]) {
    return gTex.sample(gSamp, in.uv, uint(params.p.y), level(params.p.x));
}
)";

        const char *kSample3DPS = R"(
#include <metal_stdlib>
using namespace metal;

struct SampleParams {
    float4 p;
};

struct PSIn {
    float4 pos [[position]];
    float2 uv;
};

fragment float4 main0(PSIn in [[stage_in]],
    constant SampleParams &params [[buffer(0)]],
    texture3d<float> gTex [[texture(0)]],
    sampler gSamp [[sampler(0)]]) {
    return gTex.sample(gSamp, float3(in.uv, params.p.y), level(params.p.x));
}
)";

        const char *kSampleCubePS = R"(
#include <metal_stdlib>
using namespace metal;

struct SampleParams {
    float4 p;
};

struct PSIn {
    float4 pos [[position]];
    float2 uv;
};

fragment float4 main0(PSIn in [[stage_in]],
    constant SampleParams &params [[buffer(0)]],
    texturecube<float> gTex [[texture(0)]],
    sampler gSamp [[sampler(0)]]) {
    float3 dir = float3(params.p.x, params.p.y, params.p.z);
    return gTex.sample(gSamp, dir, level(params.p.w));
}
)";

        const char *kSampleCubeArrayPS = R"(
#include <metal_stdlib>
using namespace metal;

struct SampleParams {
    float4 p;
};

struct PSIn {
    float4 pos [[position]];
    float2 uv;
};

fragment float4 main0(PSIn in [[stage_in]],
    constant SampleParams &params [[buffer(0)]],
    texturecube_array<float> gTex [[texture(0)]],
    sampler gSamp [[sampler(0)]]) {
    float3 dir = float3(params.p.x, params.p.y, params.p.z);
    return gTex.sample(gSamp, dir, uint(params.p.w), level(0.0f));
}
)";

        class TextureUploadProbeCase : public IMetalProbeCase
        {
        public:
            const char *getName() const override { return "texture-upload"; }

            bool isComplete() const override { return mPhase >= 2; }

            TResult setup(RHIContext *ctx) override
            {
                resetMetalDiagnostics(ctx);

                // 基础管线对象
                mVS = CreateCompiledShader(SHADER_STAGE::kVertex, kQuadVS);
                mSolidRedPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSolidRedPS);
                mSample1DPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSample1DPS);
                mSample1DArrayPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSample1DArrayPS);
                mSample2DMipPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSample2DMipPS);
                mSample2DUVParamPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSample2DUVParamPS);
                mSample2DArrayPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSample2DArrayPS);
                mSample3DPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSample3DPS);
                mSampleCubePS = CreateCompiledShader(SHADER_STAGE::kPixel, kSampleCubePS);
                mSampleCubeArrayPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSampleCubeArrayPS);

                if (!CheckCond(mVS != nullptr && mSolidRedPS != nullptr && mSample1DPS != nullptr
                    && mSample1DArrayPS != nullptr && mSample2DMipPS != nullptr && mSample2DUVParamPS != nullptr
                    && mSample2DArrayPS != nullptr && mSample3DPS != nullptr && mSampleCubePS != nullptr
                    && mSampleCubeArrayPS != nullptr,
                    "all probe shaders must compile"))
                {
                    return T3D_ERR_FAIL;
                }

                // Vertex declaration & quads (Full, LeftHalf, RightHalf, FullZ15)
                VertexAttributes attrs(2);
                attrs[0] = VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
                    VertexAttribute::Semantic::E_VAS_POSITION, 0);
                attrs[1] = VertexAttribute(0, 12, VertexAttribute::Type::E_VAT_FLOAT2,
                    VertexAttribute::Semantic::E_VAS_TEXCOORD, 0);
                mDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attrs, mVS.get());

                auto makeQuadVB = [](float x0, float x1, float z) -> VertexBufferPtr
                {
                    const QuadVert verts[6] = {
                        { x0,  1.0f, z, 0.0f, 0.0f },
                        { x0, -1.0f, z, 0.0f, 1.0f },
                        { x1, -1.0f, z, 1.0f, 1.0f },
                        { x0,  1.0f, z, 0.0f, 0.0f },
                        { x1, -1.0f, z, 1.0f, 1.0f },
                        { x1,  1.0f, z, 1.0f, 0.0f },
                    };
                    return T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                        sizeof(QuadVert), 6, MakeOwnedBuffer(verts, sizeof(verts)),
                        MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                };

                mVBFull = makeQuadVB(-1.0f, 1.0f, 0.5f);
                mVBLeft = makeQuadVB(-1.0f, 0.0f, 0.5f);
                mVBRight = makeQuadVB(0.0f, 1.0f, 0.5f);
                mVBFullZ15 = makeQuadVB(-1.0f, 1.0f, 1.5f);

                SampleParamsCB zeroCB { 0, 0, 0, 0 };
                mParamCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
                    "SampleParams", 0, MakeOwnedBuffer(&zeroCB, sizeof(zeroCB)),
                    MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);

                // States
                BlendDesc bd;
                bd.RenderTargetStates[0].BlendEnable = false;
                bd.RenderTargetStates[0].ColorMask = kWriteMaskAll;
                mBlendOff = T3D_RENDER_STATE_MGR.loadBlendState(bd);

                DepthStencilDesc dsOff;
                dsOff.DepthTestEnable = false;
                dsOff.DepthWriteEnable = false;
                mDepthOff = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsOff);

                DepthStencilDesc dsLE;
                dsLE.DepthTestEnable = true;
                dsLE.DepthWriteEnable = true;
                dsLE.DepthFunc = CompareFunction::kLessEqual;
                mDepthLessEq = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsLE);

                RasterizerDesc rsClip;
                rsClip.CullMode = CullingMode::kNone;
                rsClip.DepthClipEnable = true;
                mRasterClip = T3D_RENDER_STATE_MGR.loadRasterizerState(rsClip);

                RasterizerDesc rsClamp;
                rsClamp.CullMode = CullingMode::kNone;
                rsClamp.DepthClipEnable = false;
                mRasterClamp = T3D_RENDER_STATE_MGR.loadRasterizerState(rsClamp);

                SamplerDesc sampPoint;
                sampPoint.MinFilter = FilterOptions::kPoint;
                sampPoint.MagFilter = FilterOptions::kPoint;
                sampPoint.MipFilter = FilterOptions::kPoint;
                sampPoint.AddressU = TextureAddressMode::kClamp;
                sampPoint.AddressV = TextureAddressMode::kClamp;
                sampPoint.AddressW = TextureAddressMode::kClamp;
                mSamplerPoint = T3D_RENDER_STATE_MGR.loadSamplerState(sampPoint);

                SamplerDesc sampBorderTB = sampPoint;
                sampBorderTB.AddressU = TextureAddressMode::kBorder;
                sampBorderTB.AddressV = TextureAddressMode::kBorder;
                sampBorderTB.BorderColor = ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f);
                mSamplerBorderTB = T3D_RENDER_STATE_MGR.loadSamplerState(sampBorderTB);

                SamplerDesc sampBorderOB = sampBorderTB;
                sampBorderOB.BorderColor = ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f);
                mSamplerBorderOB = T3D_RENDER_STATE_MGR.loadSamplerState(sampBorderOB);

                SamplerDesc sampBorderOW = sampBorderTB;
                sampBorderOW.BorderColor = ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f);
                mSamplerBorderOW = T3D_RENDER_STATE_MGR.loadSamplerState(sampBorderOW);

                SamplerDesc sampBorderMixed = sampPoint;
                sampBorderMixed.AddressU = TextureAddressMode::kBorder;
                sampBorderMixed.AddressV = TextureAddressMode::kClamp;
                sampBorderMixed.BorderColor = ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f);
                mSamplerBorderMixed = T3D_RENDER_STATE_MGR.loadSamplerState(sampBorderMixed);

                // Clamp 采样器配任意 BorderColor 必须放行（仅 kBorder 轴校验 BorderColor）
                SamplerDesc sampClampArbitraryBorder = sampPoint;
                sampClampArbitraryBorder.BorderColor = ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f);
                SamplerStatePtr clampArbState = SamplerState::create(sampClampArbitraryBorder);
                RHISamplerStatePtr clampArbSamp = ctx->createSamplerState(clampArbState.get());

                if (!CheckCond(mRasterClip != nullptr && mRasterClamp != nullptr
                    && mSamplerPoint != nullptr && mSamplerBorderTB != nullptr
                    && mSamplerBorderOB != nullptr && mSamplerBorderOW != nullptr
                    && mSamplerBorderMixed != nullptr && clampArbSamp != nullptr,
                    "positive rasterizer and sampler states must be created"))
                {
                    return T3D_ERR_FAIL;
                }

                // 创建复用采样输出 RT 和深度裁剪测试 RT
                auto makeColorRT = [](const char *name, uint32_t w, uint32_t h) -> RenderTexturePtr
                {
                    return T3D_TEXTURE_MGR.createRenderTexture(
                        name, w, h, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                };

                mOutRT1DInit        = makeColorRT("TU_Out1DInit", 16, 4);
                mOutRT1DUpdated     = makeColorRT("TU_Out1DUpdated", 16, 4);
                mOutRT1DArrS0       = makeColorRT("TU_Out1DArrS0", 16, 4);
                mOutRT1DArrS1       = makeColorRT("TU_Out1DArrS1", 16, 4);
                mOutRT1DArrS2       = makeColorRT("TU_Out1DArrS2", 16, 4);
                mOutRTBC3Mip0       = makeColorRT("TU_OutBC3Mip0", 16, 16);
                mOutRTBC3Mip3       = makeColorRT("TU_OutBC3Mip3", 8, 8);
                mOutRTBC3Mip4       = makeColorRT("TU_OutBC3Mip4", 8, 8);
                mOutRTCubeFaces     = makeColorRT("TU_OutCubeFaces", 6, 4);
                mOutRTCubeArr       = makeColorRT("TU_OutCubeArr", 4, 4);
                mOutRTPrivOrder     = makeColorRT("TU_OutPrivOrder", 16, 8);
                mOutRTPrivOutFrame  = makeColorRT("TU_OutPrivOutFrame", 8, 8);
                mOutRTSharedDirect  = makeColorRT("TU_OutSharedDirect", 8, 8);
                mOutRTInFlightF0    = makeColorRT("TU_OutInFlightF0", 8, 8);
                mOutRTInFlightF1    = makeColorRT("TU_OutInFlightF1", 8, 8);
                mOutRTDepthClip     = makeColorRT("TU_OutDepthClip", 8, 8);
                mOutRTDepthClamp    = makeColorRT("TU_OutDepthClamp", 8, 8);
                mOutRTDepthUnbind   = makeColorRT("TU_OutDepthUnbind", 8, 8);
                mOutRTBorderTB      = makeColorRT("TU_OutBorderTB", 4, 4);
                mOutRTBorderOB      = makeColorRT("TU_OutBorderOB", 4, 4);
                mOutRTBorderOW      = makeColorRT("TU_OutBorderOW", 4, 4);
                mOutRTBorderMixU    = makeColorRT("TU_OutBorderMixU", 4, 4);
                mOutRTBorderMixV    = makeColorRT("TU_OutBorderMixV", 4, 4);

                mDepthTex = T3D_TEXTURE_MGR.createRenderTexture(
                    "TU_Depth", 8, 8, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false);

                if (!CheckCond(mOutRT1DInit != nullptr && mOutRTBC3Mip0 != nullptr
                    && mOutRTPrivOrder != nullptr && mDepthTex != nullptr,
                    "all output render textures must be created"))
                {
                    return T3D_ERR_FAIL;
                }

                // =============================================================
                // 1. 1D & 1DArray（走 PixelBuffer1DDesc + loadPixelBuffer1D）
                // =============================================================
                {
                    std::vector<uint8_t> init1D(16 * 4);
                    FillRGBA8(init1D.data(), 8, 240, 20, 20, 255);          // left red
                    FillRGBA8(init1D.data() + 8 * 4, 8, 20, 240, 20, 255);  // right green
                    mDesc1DInit = PixelBuffer1DDesc{};
                    mDesc1DInit.width = 16;
                    mDesc1DInit.mipmaps = 1;
                    mDesc1DInit.arraySize = 1;
                    mDesc1DInit.format = PixelFormat::E_PF_R8G8B8A8;
                    mDesc1DInit.buffer = MakeOwnedBuffer(init1D.data(), init1D.size());
                    mDesc1DInit.shaderReadable = true;
                    mDesc1DInit.gpuAccess = kGPUShaderResource;
                    mPB1DInit = T3D_RENDER_BUFFER_MGR.loadPixelBuffer1D(&mDesc1DInit, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(IsPBValid(mPB1DInit.get()), "1D texture initial upload must succeed"))
                        return T3D_ERR_FAIL;

                    // 另建一个可更新 1D，测试全范围 + 非零 x 局部更新（含 padded rowPitch）
                    mDesc1DUpdated = mDesc1DInit;
                    mDesc1DUpdated.buffer = MakeOwnedBuffer(init1D.data(), init1D.size());
                    mPB1DUpdated = T3D_RENDER_BUFFER_MGR.loadPixelBuffer1D(&mDesc1DUpdated, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(IsPBValid(mPB1DUpdated.get()), "1D updatable texture must be created"))
                        return T3D_ERR_FAIL;

                    std::vector<uint8_t> blueFull(16 * 4);
                    FillRGBA8(blueFull.data(), 16, 20, 40, 240, 255);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPB1DUpdated.get(), 0, 0,
                        TextureBox{0, 0, 0, 16, 1, 1}, blueFull.data(), 16 * 4, 0)),
                        "1D full updateTexture must succeed"))
                        return T3D_ERR_FAIL;

                    // 非零 x [4, 12) + rowPitch 带 0xAA 哨兵填充
                    std::vector<uint8_t> yellowPadded(64, 0xAA);
                    FillRGBA8(yellowPadded.data(), 8, 240, 230, 20, 255);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPB1DUpdated.get(), 0, 0,
                        TextureBox{4, 0, 0, 8, 1, 1}, yellowPadded.data(), 64, 0)),
                        "1D partial non-zero x updateTexture with padded rowPitch must succeed"))
                        return T3D_ERR_FAIL;

                    // 1DArray (width=16, arraySize=3)
                    std::vector<uint8_t> init1DArr(3 * 16 * 4);
                    FillRGBA8(init1DArr.data() + 0 * 64, 16, 240, 20, 20, 255);  // slice 0 red
                    FillRGBA8(init1DArr.data() + 1 * 64, 16, 20, 240, 20, 255);  // slice 1 green
                    FillRGBA8(init1DArr.data() + 2 * 64, 16, 20, 40, 240, 255);  // slice 2 blue
                    mDesc1DArray = PixelBuffer1DDesc{};
                    mDesc1DArray.width = 16;
                    mDesc1DArray.mipmaps = 1;
                    mDesc1DArray.arraySize = 3;
                    mDesc1DArray.format = PixelFormat::E_PF_R8G8B8A8;
                    mDesc1DArray.buffer = MakeOwnedBuffer(init1DArr.data(), init1DArr.size());
                    mDesc1DArray.shaderReadable = true;
                    mDesc1DArray.gpuAccess = kGPUShaderResource;
                    mPB1DArray = T3D_RENDER_BUFFER_MGR.loadPixelBuffer1D(&mDesc1DArray, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(IsPBValid(mPB1DArray.get()), "1DArray texture initial upload must succeed"))
                        return T3D_ERR_FAIL;

                    std::vector<uint8_t> cyanPart(8 * 4);
                    FillRGBA8(cyanPart.data(), 8, 20, 230, 240, 255);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPB1DArray.get(), 0, 1,
                        TextureBox{4, 0, 0, 8, 1, 1}, cyanPart.data(), 8 * 4, 0)),
                        "1DArray slice 1 partial updateTexture must succeed"))
                        return T3D_ERR_FAIL;
                }

                // =============================================================
                // 2. 2D (multi-mip) & 2DArray & 3D (non-zero z + padded depthPitch)
                // =============================================================
                {
                    // 2D 16x16 mipmaps=3
                    std::vector<uint8_t> init2D((16 * 16 + 8 * 8 + 4 * 4) * 4);
                    FillRGBA8(init2D.data(), 16 * 16, 200, 30, 30, 255);
                    FillRGBA8(init2D.data() + 16 * 16 * 4, 8 * 8, 30, 200, 30, 255);
                    FillRGBA8(init2D.data() + (16 * 16 + 8 * 8) * 4, 4 * 4, 30, 30, 200, 255);
                    mDesc2DMips = PixelBuffer2DDesc{};
                    mDesc2DMips.width = 16;
                    mDesc2DMips.height = 16;
                    mDesc2DMips.mipmaps = 3;
                    mDesc2DMips.arraySize = 1;
                    mDesc2DMips.format = PixelFormat::E_PF_R8G8B8A8;
                    mDesc2DMips.buffer = MakeOwnedBuffer(init2D.data(), init2D.size());
                    mDesc2DMips.shaderReadable = true;
                    mDesc2DMips.gpuAccess = kGPUShaderResource;
                    mPB2DMips = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&mDesc2DMips, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(IsPBValid(mPB2DMips.get()), "2D multi-mip initial upload must succeed"))
                        return T3D_ERR_FAIL;

                    // 2D mip0 局部更新 + 非紧密 rowPitch (padding 填 0xDE 哨兵)
                    const uint32_t paddedRow = 8 * 4 + 28; // 60 bytes
                    std::vector<uint8_t> sub2D(paddedRow * 8, 0xDE);
                    for (uint32_t y = 0; y < 8; ++y)
                    {
                        FillRGBA8(sub2D.data() + y * paddedRow, 8, 250, 240, 10, 255);
                    }
                    if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPB2DMips.get(), 0, 0,
                        TextureBox{4, 4, 0, 8, 8, 1}, sub2D.data(), paddedRow, 0)),
                        "2D mip0 sub-box padded updateTexture must succeed"))
                        return T3D_ERR_FAIL;

                    // 2D mip1 局部更新
                    const uint32_t paddedRowM1 = 4 * 4 + 16;
                    std::vector<uint8_t> sub2DM1(paddedRowM1 * 4, 0xDE);
                    for (uint32_t y = 0; y < 4; ++y)
                    {
                        FillRGBA8(sub2DM1.data() + y * paddedRowM1, 4, 240, 20, 240, 255);
                    }
                    if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPB2DMips.get(), 1, 0,
                        TextureBox{2, 2, 0, 4, 4, 1}, sub2DM1.data(), paddedRowM1, 0)),
                        "2D mip1 sub-box padded updateTexture must succeed"))
                        return T3D_ERR_FAIL;

                    // 2DArray 8x8 arraySize=3 mipmaps=2 (slice-outer, mip-inner)
                    const size_t slice2DArrBytes = (8 * 8 + 4 * 4) * 4;
                    std::vector<uint8_t> init2DArr(3 * slice2DArrBytes);
                    for (uint32_t s = 0; s < 3; ++s)
                    {
                        uint8_t *base = init2DArr.data() + s * slice2DArrBytes;
                        FillRGBA8(base, 64, static_cast<uint8_t>(40 + s * 80), 50, 60, 255);
                        FillRGBA8(base + 64 * 4, 16, 60, static_cast<uint8_t>(40 + s * 80), 50, 255);
                    }
                    mDesc2DArray = PixelBuffer2DDesc{};
                    mDesc2DArray.width = 8;
                    mDesc2DArray.height = 8;
                    mDesc2DArray.mipmaps = 2;
                    mDesc2DArray.arraySize = 3;
                    mDesc2DArray.format = PixelFormat::E_PF_R8G8B8A8;
                    mDesc2DArray.buffer = MakeOwnedBuffer(init2DArr.data(), init2DArr.size());
                    mDesc2DArray.shaderReadable = true;
                    mDesc2DArray.gpuAccess = kGPUShaderResource;
                    mPB2DArray = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&mDesc2DArray, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(IsPBValid(mPB2DArray.get()), "2DArray initial upload must succeed"))
                        return T3D_ERR_FAIL;

                    const uint32_t arrPadRow = 4 * 4 + 12;
                    std::vector<uint8_t> arrPatch(arrPadRow * 4, 0xCC);
                    for (uint32_t y = 0; y < 4; ++y)
                        FillRGBA8(arrPatch.data() + y * arrPadRow, 4, 10, 250, 250, 255);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPB2DArray.get(), 0, 1,
                        TextureBox{2, 2, 0, 4, 4, 1}, arrPatch.data(), arrPadRow, 0)),
                        "2DArray slice 1 sub-box updateTexture must succeed"))
                        return T3D_ERR_FAIL;

                    // 3D 8x8x4 mipmaps=2 (mip0: 8x8x4, mip1: 4x4x2)
                    std::vector<uint8_t> init3D((8 * 8 * 4 + 4 * 4 * 2) * 4);
                    for (uint32_t z = 0; z < 4; ++z)
                    {
                        FillRGBA8(init3D.data() + z * 8 * 8 * 4, 64,
                            static_cast<uint8_t>(30 + z * 60), 40, 50, 255);
                    }
                    for (uint32_t z = 0; z < 2; ++z)
                    {
                        FillRGBA8(init3D.data() + (8 * 8 * 4 + z * 4 * 4) * 4, 16,
                            50, static_cast<uint8_t>(80 + z * 100), 60, 255);
                    }
                    mDesc3D = PixelBuffer3DDesc{};
                    mDesc3D.width = 8;
                    mDesc3D.height = 8;
                    mDesc3D.depth = 4;
                    mDesc3D.mipmaps = 2;
                    mDesc3D.format = PixelFormat::E_PF_R8G8B8A8;
                    mDesc3D.buffer = MakeOwnedBuffer(init3D.data(), init3D.size());
                    mDesc3D.shaderReadable = true;
                    mDesc3D.gpuAccess = kGPUShaderResource;
                    mPB3D = T3D_RENDER_BUFFER_MGR.loadPixelBuffer3D(&mDesc3D, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(IsPBValid(mPB3D.get()), "3D multi-mip initial upload must succeed"))
                        return T3D_ERR_FAIL;

                    // 3D 非零 z [1, 3) + 非紧密 rowPitch 和 depthPitch（填 0xCD 哨兵）
                    const uint32_t row3D = 4 * 4 + 20;   // 36 bytes
                    const uint32_t depth3D = row3D * 4 + 48; // 192 bytes
                    std::vector<uint8_t> patch3D(depth3D * 2, 0xCD);
                    for (uint32_t z = 0; z < 2; ++z)
                    {
                        for (uint32_t y = 0; y < 4; ++y)
                        {
                            FillRGBA8(patch3D.data() + z * depth3D + y * row3D, 4,
                                15, static_cast<uint8_t>(120 + z * 100), 245, 255);
                        }
                    }
                    if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPB3D.get(), 0, 0,
                        TextureBox{2, 2, 1, 4, 4, 2}, patch3D.data(), row3D, depth3D)),
                        "3D non-zero z updateTexture with padded rowPitch & depthPitch must succeed"))
                        return T3D_ERR_FAIL;
                }

                // =============================================================
                // 3. Cube & CubeArray (6 面 + 多 mip + 局部更新)
                // =============================================================
                {
                    const uint8_t faceColors[6][4] = {
                        { 240,  20,  20, 255 }, // 0: +X red
                        {  20, 240,  20, 255 }, // 1: -X green
                        {  20,  20, 240, 255 }, // 2: +Y blue
                        { 240, 240,  20, 255 }, // 3: -Y yellow
                        {  20, 240, 240, 255 }, // 4: +Z cyan
                        { 240,  20, 240, 255 }, // 5: -Z magenta
                    };
                    const size_t faceBytes = (8 * 8 + 4 * 4) * 4;
                    std::vector<uint8_t> initCube(6 * faceBytes);
                    for (uint32_t f = 0; f < 6; ++f)
                    {
                        uint8_t *base = initCube.data() + f * faceBytes;
                        FillRGBA8(base, 64, faceColors[f][0], faceColors[f][1], faceColors[f][2], 255);
                        FillRGBA8(base + 64 * 4, 16,
                            static_cast<uint8_t>(faceColors[f][0] / 2),
                            static_cast<uint8_t>(faceColors[f][1] / 2),
                            static_cast<uint8_t>(faceColors[f][2] / 2), 255);
                    }
                    mDescCube = PixelBuffer2DDesc{};
                    mDescCube.width = 8;
                    mDescCube.height = 8;
                    mDescCube.mipmaps = 2;
                    mDescCube.arraySize = 6;
                    mDescCube.cubemap = true;
                    mDescCube.format = PixelFormat::E_PF_R8G8B8A8;
                    mDescCube.buffer = MakeOwnedBuffer(initCube.data(), initCube.size());
                    mDescCube.shaderReadable = true;
                    mDescCube.gpuAccess = kGPUShaderResource;
                    mPBCube = T3D_RENDER_BUFFER_MGR.loadPixelBufferCubemap(&mDescCube, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(IsPBValid(mPBCube.get()), "Cube multi-mip initial upload must succeed"))
                        return T3D_ERR_FAIL;

                    // 更新 face 2 (+Y) mip0 中心区域为白，face 5 (-Z) mip1 整体为橙
                    std::vector<uint8_t> white8x8(8 * 8 * 4);
                    FillRGBA8(white8x8.data(), 64, 250, 250, 250, 255);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPBCube.get(), 0, 2,
                        TextureBox{0, 0, 0, 8, 8, 1}, white8x8.data(), 8 * 4, 0)),
                        "Cube face 2 (+Y) mip0 updateTexture must succeed"))
                        return T3D_ERR_FAIL;

                    std::vector<uint8_t> orange4x4(4 * 4 * 4);
                    FillRGBA8(orange4x4.data(), 16, 250, 128, 10, 255);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPBCube.get(), 1, 5,
                        TextureBox{0, 0, 0, 4, 4, 1}, orange4x4.data(), 4 * 4, 0)),
                        "Cube face 5 (-Z) mip1 updateTexture must succeed"))
                        return T3D_ERR_FAIL;

                    // CubeArray (2 cubes = 12 slices, 8x8, mipmaps=2)
                    std::vector<uint8_t> initCubeArr(12 * faceBytes);
                    for (uint32_t s = 0; s < 12; ++s)
                    {
                        uint8_t *base = initCubeArr.data() + s * faceBytes;
                        const uint8_t cubeIdx = static_cast<uint8_t>(s / 6);
                        const uint8_t faceIdx = static_cast<uint8_t>(s % 6);
                        FillRGBA8(base, 64,
                            static_cast<uint8_t>(40 + faceIdx * 35),
                            static_cast<uint8_t>(60 + cubeIdx * 140),
                            100, 255);
                        FillRGBA8(base + 64 * 4, 16, 100, 100, static_cast<uint8_t>(30 + s * 18), 255);
                    }
                    mDescCubeArray = mDescCube;
                    mDescCubeArray.arraySize = 12;
                    mDescCubeArray.buffer = MakeOwnedBuffer(initCubeArr.data(), initCubeArr.size());
                    mPBCubeArray = T3D_RENDER_BUFFER_MGR.loadPixelBufferCubemap(&mDescCubeArray, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(IsPBValid(mPBCubeArray.get()), "CubeArray initial upload must succeed"))
                        return T3D_ERR_FAIL;

                    // 更新 cube 1 face 4 (+Z) -> slice = 1*6 + 4 = 10
                    std::vector<uint8_t> lime8x8(8 * 8 * 4);
                    FillRGBA8(lime8x8.data(), 64, 140, 250, 30, 255);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPBCubeArray.get(), 0, 10,
                        TextureBox{0, 0, 0, 8, 8, 1}, lime8x8.data(), 8 * 4, 0)),
                        "CubeArray slice 10 (cube 1, +Z) updateTexture must succeed"))
                        return T3D_ERR_FAIL;
                }

                // =============================================================
                // 4. BC3 压缩纹理（完整 5 级 mip 含 2x2 / 1x1 尾 mip + 4x4 块对齐局部更新）
                // =============================================================
                {
                    std::vector<uint8_t> bc3Init;
                    FillBC3Mip(bc3Init, 16, 16, 248, 0, 0);     // mip0 red
                    FillBC3Mip(bc3Init,  8,  8,   0, 252, 0);   // mip1 green
                    FillBC3Mip(bc3Init,  4,  4,   0, 0, 248);   // mip2 blue
                    FillBC3Mip(bc3Init,  2,  2, 248, 252, 0);   // mip3 yellow (tail mip 2x2)
                    FillBC3Mip(bc3Init,  1,  1, 248, 0, 248);   // mip4 magenta (tail mip 1x1)

                    mDescBC3 = PixelBuffer2DDesc{};
                    mDescBC3.width = 16;
                    mDescBC3.height = 16;
                    mDescBC3.mipmaps = 5;
                    mDescBC3.arraySize = 1;
                    mDescBC3.format = PixelFormat::E_PF_BC3_UNORM;
                    mDescBC3.buffer = MakeOwnedBuffer(bc3Init.data(), bc3Init.size());
                    mDescBC3.shaderReadable = true;
                    mDescBC3.gpuAccess = kGPUShaderResource;
                    mPBBC3 = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&mDescBC3, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(IsPBValid(mPBBC3.get()), "BC3 5-mip (with 2x2 & 1x1 tail mips) initial upload must succeed"))
                        return T3D_ERR_FAIL;

                    // 4x4 块对齐局部更新 mip0 [4,12)x[4,12) = 2x2 blocks，含 padded rowPitch (0xEE 哨兵)
                    const uint32_t bcRow = 2 * 16 + 16; // 48 bytes per block-row
                    std::vector<uint8_t> bcPatch(bcRow * 2, 0xEE);
                    for (uint32_t by = 0; by < 2; ++by)
                    {
                        for (uint32_t bx = 0; bx < 2; ++bx)
                        {
                            WriteSolidBC3Block(bcPatch.data() + by * bcRow + bx * 16, 0, 252, 248); // cyan
                        }
                    }
                    if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPBBC3.get(), 0, 0,
                        TextureBox{4, 4, 0, 8, 8, 1}, bcPatch.data(), bcRow, 0)),
                        "BC3 block-aligned sub-box updateTexture with padded rowPitch must succeed"))
                        return T3D_ERR_FAIL;

                    // 更新 1x1 尾 mip (mip 4) 为白色
                    uint8_t tailBlock[16];
                    WriteSolidBC3Block(tailBlock, 248, 252, 248);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPBBC3.get(), 4, 0,
                        TextureBox{0, 0, 0, 1, 1, 1}, tailBlock, 16, 0)),
                        "BC3 1x1 tail mip updateTexture must succeed"))
                        return T3D_ERR_FAIL;
                }

                // =============================================================
                // 5. Private 帧外更新 / Private 帧内保序 / Shared 直接与在途更新 / BorderColor 纹理
                // =============================================================
                {
                    std::vector<uint8_t> red4x4(4 * 4 * 4);
                    FillRGBA8(red4x4.data(), 16, 240, 20, 20, 255);
                    std::vector<uint8_t> green4x4(4 * 4 * 4);
                    FillRGBA8(green4x4.data(), 16, 20, 240, 20, 255);

                    auto make4x4Desc = [](const std::vector<uint8_t> &px) -> PixelBuffer2DDesc
                    {
                        PixelBuffer2DDesc d;
                        d.width = 4;
                        d.height = 4;
                        d.mipmaps = 1;
                        d.arraySize = 1;
                        d.format = PixelFormat::E_PF_R8G8B8A8;
                        d.buffer = MakeOwnedBuffer(px.data(), px.size());
                        d.shaderReadable = true;
                        d.gpuAccess = kGPUShaderResource;
                        return d;
                    };

                    // 帧外 Private 纹理：初始红，帧外 updateTexture 改绿
                    mDescPrivOutOfFrame = make4x4Desc(red4x4);
                    mPBPrivOutOfFrame = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&mDescPrivOutOfFrame, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(IsPBValid(mPBPrivOutOfFrame.get()), "out-of-frame Private texture must be created"))
                        return T3D_ERR_FAIL;
                    if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPBPrivOutOfFrame.get(), 0, 0,
                        TextureBox{0, 0, 0, 4, 4, 1}, green4x4.data(), 4 * 4, 0)),
                        "out-of-frame Private updateTexture must succeed"))
                        return T3D_ERR_FAIL;

                    // 帧内保序 Private 纹理：初始绿（帧内 Draw A 采绿 -> updateTexture 改蓝 -> Draw B 采蓝）
                    mDescPrivInFrame = make4x4Desc(green4x4);
                    mPBPrivInFrame = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&mDescPrivInFrame, MemoryType::kVRAM, Usage::kStatic, kCPUNone);

                    // 帧外未在途 Shared 纹理：走 direct replaceRegion
                    mDescSharedDirect = make4x4Desc(red4x4);
                    mPBSharedDirect = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&mDescSharedDirect, MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
                    if (!CheckCond(IsPBValid(mPBSharedDirect.get()), "Shared direct texture must be created"))
                        return T3D_ERR_FAIL;
                    const uint64_t directBefore = getMetalDiagnostics(ctx).updateTextureDirectCalls;
                    if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPBSharedDirect.get(), 0, 0,
                        TextureBox{0, 0, 0, 4, 4, 1}, green4x4.data(), 4 * 4, 0)),
                        "out-of-frame idle Shared updateTexture must succeed"))
                        return T3D_ERR_FAIL;
                    if (!CheckCond(getMetalDiagnostics(ctx).updateTextureDirectCalls > directBefore,
                        "idle Shared out-of-frame updateTexture must hit direct replaceRegion path"))
                        return T3D_ERR_FAIL;

                    // 在途 Shared 纹理：Frame 0 采红，verify 立即改蓝，Frame 1 采蓝
                    mDescSharedInFlight = make4x4Desc(red4x4);
                    mPBSharedInFlight = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&mDescSharedInFlight, MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);

                    // BorderColor 采样源：纯绿 4x4
                    mDescBorderSrc = make4x4Desc(green4x4);
                    mPBBorderSrc = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&mDescBorderSrc, MemoryType::kVRAM, Usage::kImmutable, kCPUNone);

                    if (!CheckCond(IsPBValid(mPBPrivInFrame.get()) && IsPBValid(mPBSharedInFlight.get()) && IsPBValid(mPBBorderSrc.get()),
                        "Private/Shared/Border textures must be created"))
                        return T3D_ERR_FAIL;
                }

                // =============================================================
                // 6. 负例与测试私有故障注入
                // =============================================================
                if (!runNegativeAndFaultTests(ctx))
                {
                    return T3D_ERR_FAIL;
                }

                return T3D_OK;
            }

            bool runNegativeAndFaultTests(RHIContext *ctx)
            {
                const auto diagStart = getMetalDiagnostics(ctx);

                // 6.1 1D mipmaps > 1 必须拒绝
                {
                    PixelBuffer1DDesc bad1D;
                    bad1D.width = 16;
                    bad1D.mipmaps = 2;
                    bad1D.arraySize = 1;
                    bad1D.format = PixelFormat::E_PF_R8G8B8A8;
                    bad1D.gpuAccess = kGPUShaderResource;
                    PixelBuffer1DPtr p = T3D_RENDER_BUFFER_MGR.loadPixelBuffer1D(&bad1D, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(!IsPBValid(p.get()), "1D texture with mipmaps > 1 must be rejected"))
                        return false;
                }

                // 6.2 初始 DataSize 不足必须拒绝
                {
                    std::vector<uint8_t> tooShort(16, 0);
                    PixelBuffer2DDesc badShort;
                    badShort.width = 8;
                    badShort.height = 8;
                    badShort.mipmaps = 1;
                    badShort.arraySize = 1;
                    badShort.format = PixelFormat::E_PF_R8G8B8A8;
                    badShort.buffer = MakeOwnedBuffer(tooShort.data(), tooShort.size());
                    badShort.gpuAccess = kGPUShaderResource;
                    PixelBuffer2DPtr p = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&badShort, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(!IsPBValid(p.get()), "initial buffer shorter than required subresources must be rejected"))
                        return false;
                }

                // 6.3 指针与长度矛盾 (Data == nullptr && DataSize > 0) 必须拒绝
                {
                    PixelBuffer2DDesc badPtr;
                    badPtr.width = 4;
                    badPtr.height = 4;
                    badPtr.mipmaps = 1;
                    badPtr.arraySize = 1;
                    badPtr.format = PixelFormat::E_PF_R8G8B8A8;
                    badPtr.buffer.Data = nullptr;
                    badPtr.buffer.DataSize = 64;
                    badPtr.gpuAccess = kGPUShaderResource;
                    PixelBuffer2DPtr p = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&badPtr, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(!IsPBValid(p.get()), "Data==nullptr with DataSize>0 must be rejected"))
                        return false;
                }

                // 6.4 深度模板带初始数据必须拒绝
                {
                    std::vector<uint8_t> depthData(4 * 4 * 4, 0);
                    PixelBuffer2DDesc badDepth;
                    badDepth.width = 4;
                    badDepth.height = 4;
                    badDepth.mipmaps = 1;
                    badDepth.arraySize = 1;
                    badDepth.format = PixelFormat::E_PF_D24_UNORM_S8_UINT;
                    badDepth.buffer = MakeOwnedBuffer(depthData.data(), depthData.size());
                    badDepth.gpuAccess = kGPUNone;
                    PixelBuffer2DPtr p = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&badDepth, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(!IsPBValid(p.get()), "D24S8 texture with initial CPU data must be rejected"))
                        return false;
                }

                // 6.5 Usage::kImmutable 缺初始数据必须拒绝
                {
                    PixelBuffer2DDesc badImm;
                    badImm.width = 4;
                    badImm.height = 4;
                    badImm.mipmaps = 1;
                    badImm.arraySize = 1;
                    badImm.format = PixelFormat::E_PF_R8G8B8A8;
                    badImm.gpuAccess = kGPUShaderResource;
                    PixelBuffer2DPtr p = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&badImm, MemoryType::kVRAM, Usage::kImmutable, kCPUNone);
                    if (!CheckCond(!IsPBValid(p.get()), "Usage::kImmutable without initial data must be rejected"))
                        return false;
                }

                // 6.6 非正方形 Cube 与 非 6 倍数 CubeArray 必须拒绝
                {
                    PixelBuffer2DDesc badCube;
                    badCube.width = 8;
                    badCube.height = 16;
                    badCube.mipmaps = 1;
                    badCube.arraySize = 6;
                    badCube.cubemap = true;
                    badCube.format = PixelFormat::E_PF_R8G8B8A8;
                    badCube.gpuAccess = kGPUShaderResource;
                    PixelBufferCubemapPtr pNonSq = T3D_RENDER_BUFFER_MGR.loadPixelBufferCubemap(&badCube, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(!IsPBValid(pNonSq.get()), "non-square cubemap must be rejected"))
                        return false;

                    badCube.height = 8;
                    badCube.arraySize = 7;
                    PixelBufferCubemapPtr pBadArr = T3D_RENDER_BUFFER_MGR.loadPixelBufferCubemap(&badCube, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                    if (!CheckCond(!IsPBValid(pBadArr.get()), "CubeArray with non-multiple-of-6 arraySize must be rejected"))
                        return false;
                }

                // 6.7 updateTexture 负例：Immutable / rowPitch 过小 / depthPitch 过小 / BC3 未对齐 / 越界
                {
                    uint8_t dummy[64] = { 0 };
                    // Immutable
                    if (!CheckCond(T3D_FAILED(ctx->updateTexture(mPBBorderSrc.get(), 0, 0,
                        TextureBox{0, 0, 0, 4, 4, 1}, dummy, 16, 0)),
                        "updateTexture on Usage::kImmutable must be rejected"))
                        return false;
                    // rowPitch 过小
                    if (!CheckCond(T3D_FAILED(ctx->updateTexture(mPB2DMips.get(), 0, 0,
                        TextureBox{0, 0, 0, 4, 4, 1}, dummy, 8, 0)),
                        "updateTexture with rowPitch < minRowBytes must be rejected"))
                        return false;
                    // 3D depthPitch 过小
                    if (!CheckCond(T3D_FAILED(ctx->updateTexture(mPB3D.get(), 0, 0,
                        TextureBox{0, 0, 0, 4, 4, 2}, dummy, 16, 32)),
                        "3D updateTexture with depthPitch < sliceBytes must be rejected"))
                        return false;
                    // BC3 非 4x4 对齐盒
                    if (!CheckCond(T3D_FAILED(ctx->updateTexture(mPBBC3.get(), 0, 0,
                        TextureBox{1, 0, 0, 4, 4, 1}, dummy, 16, 0)),
                        "BC3 unaligned box updateTexture must be rejected"))
                        return false;
                    // 越界 mip / slice / box
                    if (!CheckCond(T3D_FAILED(ctx->updateTexture(mPB2DMips.get(), 5, 0,
                        TextureBox{0, 0, 0, 1, 1, 1}, dummy, 4, 0)),
                        "updateTexture with out-of-range mip must be rejected"))
                        return false;
                    if (!CheckCond(T3D_FAILED(ctx->updateTexture(mPB2DArray.get(), 0, 5,
                        TextureBox{0, 0, 0, 4, 4, 1}, dummy, 16, 0)),
                        "updateTexture with out-of-range slice must be rejected"))
                        return false;
                    if (!CheckCond(T3D_FAILED(ctx->updateTexture(mPB2DMips.get(), 0, 0,
                        TextureBox{12, 0, 0, 8, 4, 1}, dummy, 32, 0)),
                        "updateTexture with out-of-bounds box must be rejected"))
                        return false;
                }

                // 6.8 Private 纹理 staging/blit 故障注入：必须报错且不得改写原像素
                {
                    std::vector<uint8_t> poison(4 * 4 * 4);
                    FillRGBA8(poison.data(), 16, 255, 0, 255, 255);

                    MetalFaultInjectionConfig fi {};
                    fi.failTextureStagingBuffer = true;
                    setMetalFaultInjection(ctx, fi);
                    const TResult r1 = ctx->updateTexture(mPBPrivOutOfFrame.get(), 0, 0,
                        TextureBox{0, 0, 0, 4, 4, 1}, poison.data(), 16, 0);

                    fi = MetalFaultInjectionConfig {};
                    fi.failTextureBlitCommandBuffer = true;
                    setMetalFaultInjection(ctx, fi);
                    const TResult r2 = ctx->updateTexture(mPBPrivOutOfFrame.get(), 0, 0,
                        TextureBox{0, 0, 0, 4, 4, 1}, poison.data(), 16, 0);

                    fi = MetalFaultInjectionConfig {};
                    fi.failTextureBlitEncoder = true;
                    setMetalFaultInjection(ctx, fi);
                    const TResult r3 = ctx->updateTexture(mPBPrivOutOfFrame.get(), 0, 0,
                        TextureBox{0, 0, 0, 4, 4, 1}, poison.data(), 16, 0);

                    setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});

                    if (!CheckCond(T3D_FAILED(r1) && T3D_FAILED(r2) && T3D_FAILED(r3),
                        "Private texture fault injections (staging/cmdBuf/blitEncoder) must all fail"))
                        return false;

                    // 确认原纹理仍为绿色 (20, 240, 20, 255)，未被故障路径污染
                    std::vector<uint8_t> px;
                    if (!CheckCond(ReadbackPB4Bpp(ctx, mPBPrivOutOfFrame.get(), px)
                        && CheckPixelRGBA(px, 4, 1, 1, 20, 240, 20, 255, 2, "Private texture after fault injection must remain green"),
                        "Private texture content must survive staging/blit failures intact"))
                        return false;
                }

                // 6.9 DepthClamp 不支持 & Sampler BorderColor 负例 + 故障注入
                {
                    MetalFaultInjectionConfig fi {};
                    fi.forceUnsupportedDepthClamp = true;
                    setMetalFaultInjection(ctx, fi);
                    RasterizerDesc rsClamp;
                    rsClamp.DepthClipEnable = false;
                    RasterizerStatePtr rsClampObj = RasterizerState::create(rsClamp);
                    RHIRasterizerStatePtr rejectedRS = ctx->createRasterizerState(rsClampObj.get());
                    setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});
                    if (!CheckCond(rejectedRS == nullptr,
                        "DepthClipEnable=false when device lacks depth clamp must be rejected"))
                        return false;

                    // 任意 BorderColor 必须拒绝
                    SamplerDesc badBorder;
                    badBorder.AddressU = TextureAddressMode::kBorder;
                    badBorder.BorderColor = ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f);
                    SamplerStatePtr badBorderObj = SamplerState::create(badBorder);
                    if (!CheckCond(ctx->createSamplerState(badBorderObj.get()) == nullptr,
                        "kBorder sampler with arbitrary red BorderColor must be rejected"))
                        return false;

                    badBorder.BorderColor = ColorRGBA(0.0f, 0.0f, 0.0f, 0.5f);
                    SamplerStatePtr badBorderHalfObj = SamplerState::create(badBorder);
                    if (!CheckCond(ctx->createSamplerState(badBorderHalfObj.get()) == nullptr,
                        "kBorder sampler with half-alpha BorderColor must be rejected"))
                        return false;

                    // 设备不支持 borderColor 故障注入
                    fi = MetalFaultInjectionConfig {};
                    fi.forceUnsupportedBorderColor = true;
                    setMetalFaultInjection(ctx, fi);
                    SamplerDesc validBorder;
                    validBorder.AddressU = TextureAddressMode::kBorder;
                    validBorder.BorderColor = ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f);
                    SamplerStatePtr validBorderObj = SamplerState::create(validBorder);
                    RHISamplerStatePtr rejBorderCap = ctx->createSamplerState(validBorderObj.get());

                    // 原生创建失败故障注入
                    fi = MetalFaultInjectionConfig {};
                    fi.failSamplerCreation = true;
                    setMetalFaultInjection(ctx, fi);
                    SamplerDesc normalSamp;
                    SamplerStatePtr normalSampObj = SamplerState::create(normalSamp);
                    RHISamplerStatePtr rejNativeSamp = ctx->createSamplerState(normalSampObj.get());
                    setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});

                    if (!CheckCond(rejBorderCap == nullptr && rejNativeSamp == nullptr,
                        "sampler capability/native creation fault injections must be rejected"))
                        return false;
                }

                const auto diagEnd = getMetalDiagnostics(ctx);
                if (!CheckCond(diagEnd.textureCreateRejectedCalls > diagStart.textureCreateRejectedCalls
                    && diagEnd.updateTextureRejectedCalls > diagStart.updateTextureRejectedCalls
                    && diagEnd.rejectedRasterStates > diagStart.rejectedRasterStates
                    && diagEnd.rejectedSamplers > diagStart.rejectedSamplers,
                    "negative tests must increment all rejection diagnostic counters"))
                {
                    return false;
                }

                return true;
            }

            TResult updateParamCB(RHIContext *ctx, float p0, float p1, float p2, float p3)
            {
                SampleParamsCB cb { p0, p1, p2, p3 };
                Buffer view;
                view.Data = reinterpret_cast<uint8_t *>(&cb);
                view.DataSize = sizeof(cb);
                return ctx->writeBuffer(mParamCB.get(), view, true, 0);
            }

            TResult drawSampled(RHIContext *ctx, RenderTexture *dstRT, uint32_t w, uint32_t h,
                ShaderVariant *ps, PixelBuffer *srcPB, SamplerState *samp,
                float p0, float p1, float p2, float p3,
                VertexBuffer *vb = nullptr, bool clearRT = true,
                const ColorRGBA &clearCol = ColorRGBA(0.5f, 0.5f, 0.5f, 0.5f))
            {
                if (T3D_FAILED(updateParamCB(ctx, p0, p1, p2, p3)))
                    return T3D_ERR_FAIL;
                RenderTargetPtr rt = RenderTarget::create(dstRT);
                if (T3D_FAILED(ctx->setRenderTarget(rt.get())))
                    return T3D_ERR_FAIL;
                Viewport fullVP;
                ctx->setViewport(fullVP);
                if (clearRT)
                    ctx->clearColor(clearCol);
                ctx->setBlendState(mBlendOff);
                ctx->setRasterizerState(mRasterClip);
                ctx->setDepthStencilState(mDepthOff);
                ctx->setVertexDeclaration(mDecl);
                ctx->setVertexShader(mVS);
                ctx->setPixelShader(ps);
                ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                VertexBuffers vbs { vb != nullptr ? vb : mVBFull.get() };
                VertexStrides strides { sizeof(QuadVert) };
                VertexOffsets offsets { 0 };
                ctx->setVertexBuffers(0, vbs, strides, offsets);
                ConstantBuffers cbs { mParamCB.get() };
                ctx->setPSConstantBuffers(0, cbs);
                PixelBuffers pbs { srcPB };
                Samplers samps { samp };
                ctx->setPSPixelBuffers(0, pbs);
                ctx->setPSSamplers(0, samps);
                return ctx->render(6, 0);
            }

            TResult record(RHIContext *ctx) override
            {
                if (mPhase == 0)
                {
                    // --- 1D & 1DArray 采样 ---
                    if (T3D_FAILED(drawSampled(ctx, mOutRT1DInit.get(), 16, 4, mSample1DPS.get(), mPB1DInit.get(), mSamplerPoint.get(), 0, 0, 0, 0)))
                        return T3D_ERR_FAIL;
                    if (T3D_FAILED(drawSampled(ctx, mOutRT1DUpdated.get(), 16, 4, mSample1DPS.get(), mPB1DUpdated.get(), mSamplerPoint.get(), 0, 0, 0, 0)))
                        return T3D_ERR_FAIL;
                    if (T3D_FAILED(drawSampled(ctx, mOutRT1DArrS0.get(), 16, 4, mSample1DArrayPS.get(), mPB1DArray.get(), mSamplerPoint.get(), 0, 0, 0, 0)))
                        return T3D_ERR_FAIL;
                    if (T3D_FAILED(drawSampled(ctx, mOutRT1DArrS1.get(), 16, 4, mSample1DArrayPS.get(), mPB1DArray.get(), mSamplerPoint.get(), 0, 1, 0, 0)))
                        return T3D_ERR_FAIL;
                    if (T3D_FAILED(drawSampled(ctx, mOutRT1DArrS2.get(), 16, 4, mSample1DArrayPS.get(), mPB1DArray.get(), mSamplerPoint.get(), 0, 2, 0, 0)))
                        return T3D_ERR_FAIL;

                    // --- BC3 采样 (mip0, tail mip3 2x2, tail mip4 1x1) ---
                    if (T3D_FAILED(drawSampled(ctx, mOutRTBC3Mip0.get(), 16, 16, mSample2DMipPS.get(), mPBBC3.get(), mSamplerPoint.get(), 0.0f, 0, 0, 0)))
                        return T3D_ERR_FAIL;
                    if (T3D_FAILED(drawSampled(ctx, mOutRTBC3Mip3.get(), 8, 8, mSample2DMipPS.get(), mPBBC3.get(), mSamplerPoint.get(), 3.0f, 0, 0, 0)))
                        return T3D_ERR_FAIL;
                    if (T3D_FAILED(drawSampled(ctx, mOutRTBC3Mip4.get(), 8, 8, mSample2DMipPS.get(), mPBBC3.get(), mSamplerPoint.get(), 4.0f, 0, 0, 0)))
                        return T3D_ERR_FAIL;

                    // --- Cube 6 个面采样到 6x4 RT 的 6 列 (x = 0..5 对应 +X,-X,+Y,-Y,+Z,-Z) ---
                    {
                        const float dirs[6][3] = {
                            {  1,  0,  0 },
                            { -1,  0,  0 },
                            {  0,  1,  0 },
                            {  0, -1,  0 },
                            {  0,  0,  1 },
                            {  0,  0, -1 },
                        };
                        RenderTargetPtr cubeRT = RenderTarget::create(mOutRTCubeFaces);
                        if (T3D_FAILED(ctx->setRenderTarget(cubeRT.get()))) return T3D_ERR_FAIL;
                        Viewport fullVP;
                        ctx->setViewport(fullVP);
                        ctx->clearColor(ColorRGBA(0, 0, 0, 1));
                        ctx->setBlendState(mBlendOff);
                        ctx->setRasterizerState(mRasterClip);
                        ctx->setDepthStencilState(mDepthOff);
                        ctx->setVertexDeclaration(mDecl);
                        ctx->setVertexShader(mVS);
                        ctx->setPixelShader(mSampleCubePS);
                        ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                        VertexBuffers vbs { mVBFull.get() };
                        VertexStrides strides { sizeof(QuadVert) };
                        VertexOffsets offsets { 0 };
                        ctx->setVertexBuffers(0, vbs, strides, offsets);
                        PixelBuffers pbs { mPBCube.get() };
                        Samplers samps { mSamplerPoint.get() };
                        ctx->setPSPixelBuffers(0, pbs);
                        ctx->setPSSamplers(0, samps);
                        ConstantBuffers cbs { mParamCB.get() };
                        ctx->setPSConstantBuffers(0, cbs);
                        for (uint32_t f = 0; f < 6; ++f)
                        {
                            // 上半部分 y=[0,2) 采 mip0，下半部分 y=[2,4) 采 mip1
                            Viewport vpTop;
                            vpTop.Left = static_cast<Real>(f) / 6.0f;
                            vpTop.Top = 0.0f;
                            vpTop.Width = 1.0f / 6.0f;
                            vpTop.Height = 0.5f;
                            ctx->setViewport(vpTop);
                            if (T3D_FAILED(updateParamCB(ctx, dirs[f][0], dirs[f][1], dirs[f][2], 0.0f))) return T3D_ERR_FAIL;
                            if (T3D_FAILED(ctx->render(6, 0))) return T3D_ERR_FAIL;

                            Viewport vpBot = vpTop;
                            vpBot.Top = 0.5f;
                            ctx->setViewport(vpBot);
                            if (T3D_FAILED(updateParamCB(ctx, dirs[f][0], dirs[f][1], dirs[f][2], 1.0f))) return T3D_ERR_FAIL;
                            if (T3D_FAILED(ctx->render(6, 0))) return T3D_ERR_FAIL;
                        }
                    }

                    // --- CubeArray 采样 (左半 cube 0 +Z, 右半 cube 1 +Z) ---
                    if (T3D_FAILED(drawSampled(ctx, mOutRTCubeArr.get(), 4, 4, mSampleCubeArrayPS.get(), mPBCubeArray.get(), mSamplerPoint.get(), 0, 0, 1, 0.0f, mVBLeft.get(), true)))
                        return T3D_ERR_FAIL;
                    if (T3D_FAILED(drawSampled(ctx, mOutRTCubeArr.get(), 4, 4, mSampleCubeArrayPS.get(), mPBCubeArray.get(), mSamplerPoint.get(), 0, 0, 1, 1.0f, mVBRight.get(), false)))
                        return T3D_ERR_FAIL;

                    // --- Private 帧外更新结果采样 & Shared 直接更新结果采样 ---
                    if (T3D_FAILED(drawSampled(ctx, mOutRTPrivOutFrame.get(), 8, 8, mSample2DMipPS.get(), mPBPrivOutOfFrame.get(), mSamplerPoint.get(), 0, 0, 0, 0)))
                        return T3D_ERR_FAIL;
                    if (T3D_FAILED(drawSampled(ctx, mOutRTSharedDirect.get(), 8, 8, mSample2DMipPS.get(), mPBSharedDirect.get(), mSamplerPoint.get(), 0, 0, 0, 0)))
                        return T3D_ERR_FAIL;

                    // --- Private 帧内保序：Draw A(左半采绿) -> updateTexture(改蓝) -> Draw B(右半采蓝) ---
                    if (T3D_FAILED(drawSampled(ctx, mOutRTPrivOrder.get(), 16, 8, mSample2DMipPS.get(), mPBPrivInFrame.get(), mSamplerPoint.get(), 0, 0, 0, 0, mVBLeft.get(), true, ColorRGBA(0, 0, 0, 1))))
                        return T3D_ERR_FAIL;
                    {
                        std::vector<uint8_t> blue4x4(4 * 4 * 4);
                        FillRGBA8(blue4x4.data(), 16, 20, 40, 240, 255);
                        if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPBPrivInFrame.get(), 0, 0,
                            TextureBox{0, 0, 0, 4, 4, 1}, blue4x4.data(), 4 * 4, 0)),
                            "in-frame Private updateTexture must succeed"))
                            return T3D_ERR_FAIL;
                    }
                    if (T3D_FAILED(drawSampled(ctx, mOutRTPrivOrder.get(), 16, 8, mSample2DMipPS.get(), mPBPrivInFrame.get(), mSamplerPoint.get(), 0, 0, 0, 0, mVBRight.get(), false)))
                        return T3D_ERR_FAIL;

                    // --- 在途 Shared 纹理 Frame 0 采样（应得红）---
                    if (T3D_FAILED(drawSampled(ctx, mOutRTInFlightF0.get(), 8, 8, mSample2DMipPS.get(), mPBSharedInFlight.get(), mSamplerPoint.get(), 0, 0, 0, 0)))
                        return T3D_ERR_FAIL;

                    // --- DepthClipEnable: Clip vs Clamp vs Unbind(nullptr) ---
                    auto drawDepthClipTest = [&](RenderTexture *dstRT, RasterizerState *rs, bool unbindAfterBindClamp) -> TResult
                    {
                        RenderTargetPtr rt = RenderTarget::create(dstRT, mDepthTex);
                        if (T3D_FAILED(ctx->setRenderTarget(rt.get()))) return T3D_ERR_FAIL;
                        Viewport fullVP;
                        ctx->setViewport(fullVP);
                        ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                        ctx->clearDepthStencil(1.0f, 0);
                        ctx->setBlendState(mBlendOff);
                        if (unbindAfterBindClamp)
                        {
                            ctx->setRasterizerState(mRasterClamp);
                            ctx->setRasterizerState(nullptr);
                        }
                        else
                        {
                            ctx->setRasterizerState(rs);
                        }
                        ctx->setDepthStencilState(mDepthLessEq);
                        ctx->setVertexDeclaration(mDecl);
                        ctx->setVertexShader(mVS);
                        ctx->setPixelShader(mSolidRedPS);
                        ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                        VertexBuffers vbs { mVBFullZ15.get() };
                        VertexStrides strides { sizeof(QuadVert) };
                        VertexOffsets offsets { 0 };
                        ctx->setVertexBuffers(0, vbs, strides, offsets);
                        return ctx->render(6, 0);
                    };

                    if (T3D_FAILED(drawDepthClipTest(mOutRTDepthClip.get(), mRasterClip.get(), false))) return T3D_ERR_FAIL;
                    if (T3D_FAILED(drawDepthClipTest(mOutRTDepthClamp.get(), mRasterClamp.get(), false))) return T3D_ERR_FAIL;
                    if (T3D_FAILED(drawDepthClipTest(mOutRTDepthUnbind.get(), nullptr, true))) return T3D_ERR_FAIL;

                    // --- Sampler BorderColor (3 种精确边界色 + 混合轴) ---
                    if (T3D_FAILED(drawSampled(ctx, mOutRTBorderTB.get(), 4, 4, mSample2DUVParamPS.get(), mPBBorderSrc.get(), mSamplerBorderTB.get(), -0.5f, 0.5f, 0, 0)))
                        return T3D_ERR_FAIL;
                    if (T3D_FAILED(drawSampled(ctx, mOutRTBorderOB.get(), 4, 4, mSample2DUVParamPS.get(), mPBBorderSrc.get(), mSamplerBorderOB.get(), -0.5f, 0.5f, 0, 0)))
                        return T3D_ERR_FAIL;
                    if (T3D_FAILED(drawSampled(ctx, mOutRTBorderOW.get(), 4, 4, mSample2DUVParamPS.get(), mPBBorderSrc.get(), mSamplerBorderOW.get(), -0.5f, 0.5f, 0, 0)))
                        return T3D_ERR_FAIL;
                    if (T3D_FAILED(drawSampled(ctx, mOutRTBorderMixU.get(), 4, 4, mSample2DUVParamPS.get(), mPBBorderSrc.get(), mSamplerBorderMixed.get(), -0.5f, 0.5f, 0, 0)))
                        return T3D_ERR_FAIL;
                    if (T3D_FAILED(drawSampled(ctx, mOutRTBorderMixV.get(), 4, 4, mSample2DUVParamPS.get(), mPBBorderSrc.get(), mSamplerBorderMixed.get(), 0.5f, -0.5f, 0, 0)))
                        return T3D_ERR_FAIL;
                }
                else if (mPhase == 1)
                {
                    // Frame 1：采样已被 frame 0 verify 阶段更新成蓝色的 mPBSharedInFlight
                    if (T3D_FAILED(drawSampled(ctx, mOutRTInFlightF1.get(), 8, 8, mSample2DMipPS.get(), mPBSharedInFlight.get(), mSamplerPoint.get(), 0, 0, 0, 0)))
                        return T3D_ERR_FAIL;
                }

                return T3D_OK;
            }

            TResult verify(RHIContext *ctx) override
            {
                if (mPhase == 0)
                {
                    // 立即在 endRender 后的帧外窗口更新在途 Shared 纹理为蓝（不提前 waitUntilCompleted！）
                    std::vector<uint8_t> blue4x4(4 * 4 * 4);
                    FillRGBA8(blue4x4.data(), 16, 20, 40, 240, 255);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->updateTexture(mPBSharedInFlight.get(), 0, 0,
                        TextureBox{0, 0, 0, 4, 4, 1}, blue4x4.data(), 4 * 4, 0)),
                        "post-endRender updateTexture on in-flight Shared texture must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }

                    std::vector<uint8_t> px;

                    // 1. 1D & 1DArray
                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRT1DInit->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 16, 2, 2, 240, 20, 20, 255, 3, "1D init left red")
                        && CheckPixelRGBA(px, 16, 13, 2, 20, 240, 20, 255, 3, "1D init right green"),
                        "1D initial sampling check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRT1DUpdated->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 16, 1, 2, 20, 40, 240, 255, 3, "1D updated left border blue")
                        && CheckPixelRGBA(px, 16, 8, 2, 240, 230, 20, 255, 3, "1D updated middle yellow")
                        && CheckPixelRGBA(px, 16, 14, 2, 20, 40, 240, 255, 3, "1D updated right border blue"),
                        "1D partial update sampling check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRT1DArrS0->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 16, 8, 2, 240, 20, 20, 255, 3, "1DArray slice 0 red"),
                        "1DArray slice 0 check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRT1DArrS1->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 16, 1, 2, 20, 240, 20, 255, 3, "1DArray slice 1 border green")
                        && CheckPixelRGBA(px, 16, 8, 2, 20, 230, 240, 255, 3, "1DArray slice 1 updated cyan")
                        && CheckPixelRGBA(px, 16, 14, 2, 20, 240, 20, 255, 3, "1DArray slice 1 right border green"),
                        "1DArray slice 1 check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRT1DArrS2->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 16, 8, 2, 20, 40, 240, 255, 3, "1DArray slice 2 blue"),
                        "1DArray slice 2 check failed"))
                        return T3D_ERR_FAIL;

                    // 2. 2D / 2DArray / 3D 读回校验（含非紧密 rowPitch/depthPitch 无哨兵泄漏）
                    if (!CheckCond(ReadbackPB4Bpp(ctx, mPB2DMips.get(), px, 0, 0, 0)
                        && CheckPixelRGBA(px, 16, 1, 1, 200, 30, 30, 255, 2, "2D mip0 border red")
                        && CheckPixelRGBA(px, 16, 6, 6, 250, 240, 10, 255, 2, "2D mip0 updated yellow")
                        && CheckPixelRGBA(px, 16, 11, 11, 250, 240, 10, 255, 2, "2D mip0 updated bottom-right yellow"),
                        "2D mip0 padded update check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mPB2DMips.get(), px, 1, 0, 0)
                        && CheckPixelRGBA(px, 8, 0, 0, 30, 200, 30, 255, 2, "2D mip1 border green")
                        && CheckPixelRGBA(px, 8, 3, 3, 240, 20, 240, 255, 2, "2D mip1 updated magenta"),
                        "2D mip1 padded update check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mPB2DMips.get(), px, 2, 0, 0)
                        && CheckPixelRGBA(px, 4, 2, 2, 30, 30, 200, 255, 2, "2D mip2 untouched blue"),
                        "2D mip2 check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mPB2DArray.get(), px, 0, 0, 0)
                        && CheckPixelRGBA(px, 8, 4, 4, 40, 50, 60, 255, 2, "2DArray slice 0 untouched")
                        && ReadbackPB4Bpp(ctx, mPB2DArray.get(), px, 0, 1, 0)
                        && CheckPixelRGBA(px, 8, 0, 0, 120, 50, 60, 255, 2, "2DArray slice 1 border untouched")
                        && CheckPixelRGBA(px, 8, 4, 4, 10, 250, 250, 255, 2, "2DArray slice 1 updated cyan")
                        && ReadbackPB4Bpp(ctx, mPB2DArray.get(), px, 0, 2, 0)
                        && CheckPixelRGBA(px, 8, 4, 4, 200, 50, 60, 255, 2, "2DArray slice 2 untouched")
                        && ReadbackPB4Bpp(ctx, mPB2DArray.get(), px, 1, 1, 0)
                        && CheckPixelRGBA(px, 4, 2, 2, 60, 120, 50, 255, 2, "2DArray slice 1 mip1 untouched"),
                        "2DArray check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mPB3D.get(), px, 0, 0, 0)
                        && CheckPixelRGBA(px, 8, 4, 4, 30, 40, 50, 255, 2, "3D z=0 untouched")
                        && ReadbackPB4Bpp(ctx, mPB3D.get(), px, 0, 0, 1)
                        && CheckPixelRGBA(px, 8, 0, 0, 90, 40, 50, 255, 2, "3D z=1 border untouched")
                        && CheckPixelRGBA(px, 8, 4, 4, 15, 120, 245, 255, 2, "3D z=1 updated")
                        && ReadbackPB4Bpp(ctx, mPB3D.get(), px, 0, 0, 2)
                        && CheckPixelRGBA(px, 8, 0, 0, 150, 40, 50, 255, 2, "3D z=2 border untouched")
                        && CheckPixelRGBA(px, 8, 4, 4, 15, 220, 245, 255, 2, "3D z=2 updated")
                        && ReadbackPB4Bpp(ctx, mPB3D.get(), px, 0, 0, 3)
                        && CheckPixelRGBA(px, 8, 4, 4, 210, 40, 50, 255, 2, "3D z=3 untouched")
                        && ReadbackPB4Bpp(ctx, mPB3D.get(), px, 1, 0, 1)
                        && CheckPixelRGBA(px, 4, 2, 2, 50, 180, 60, 255, 2, "3D mip1 z=1 untouched"),
                        "3D non-zero z padded update check failed"))
                        return T3D_ERR_FAIL;

                    // 3. Cube & CubeArray 采样校验
                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTCubeFaces->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 6, 0, 0, 240,  20,  20, 255, 3, "Cube +X mip0 red")
                        && CheckPixelRGBA(px, 6, 1, 0,  20, 240,  20, 255, 3, "Cube -X mip0 green")
                        && CheckPixelRGBA(px, 6, 2, 0, 250, 250, 250, 255, 3, "Cube +Y mip0 updated white")
                        && CheckPixelRGBA(px, 6, 3, 0, 240, 240,  20, 255, 3, "Cube -Y mip0 yellow")
                        && CheckPixelRGBA(px, 6, 4, 0,  20, 240, 240, 255, 3, "Cube +Z mip0 cyan")
                        && CheckPixelRGBA(px, 6, 5, 0, 240,  20, 240, 255, 3, "Cube -Z mip0 magenta")
                        && CheckPixelRGBA(px, 6, 0, 3, 120,  10,  10, 255, 3, "Cube +X mip1 half-red")
                        && CheckPixelRGBA(px, 6, 5, 3, 250, 128,  10, 255, 3, "Cube -Z mip1 updated orange"),
                        "Cube 6-face & mip sampling check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTCubeArr->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 4, 0, 2, 180,  60, 100, 255, 3, "CubeArray cube 0 +Z untouched")
                        && CheckPixelRGBA(px, 4, 3, 2, 140, 250,  30, 255, 3, "CubeArray cube 1 +Z updated lime"),
                        "CubeArray sampling check failed"))
                        return T3D_ERR_FAIL;

                    // 4. BC3 压缩纹理 (含尾 mip) 校验
                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTBC3Mip0->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 16, 1, 1, 248, 0, 0, 255, 10, "BC3 mip0 border red")
                        && CheckPixelRGBA(px, 16, 8, 8, 0, 252, 248, 255, 10, "BC3 mip0 updated center cyan"),
                        "BC3 mip0 check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTBC3Mip3->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 8, 4, 4, 248, 252, 0, 255, 10, "BC3 tail mip3 (2x2) yellow"),
                        "BC3 tail mip3 check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTBC3Mip4->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 8, 4, 4, 248, 252, 248, 255, 10, "BC3 tail mip4 (1x1) updated white"),
                        "BC3 tail mip4 check failed"))
                        return T3D_ERR_FAIL;

                    // 5. Private 帧外更新 / 帧内保序 / Shared 直接更新 / 在途 Shared Frame 0 不受污染
                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTPrivOutFrame->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 8, 4, 4, 20, 240, 20, 255, 3, "Private out-of-frame updated green"),
                        "Private out-of-frame update check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTSharedDirect->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 8, 4, 4, 20, 240, 20, 255, 3, "Shared direct updated green"),
                        "Shared direct update check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTPrivOrder->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 16, 3, 4, 20, 240, 20, 255, 3, "Private in-frame Draw A must keep old green")
                        && CheckPixelRGBA(px, 16, 12, 4, 20, 40, 240, 255, 3, "Private in-frame Draw B must see new blue"),
                        "Private in-frame Draw A -> updateTexture -> Draw B ordering check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTInFlightF0->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 8, 4, 4, 240, 20, 20, 255, 3, "In-flight Shared Frame 0 must remain red"),
                        "In-flight Shared Frame 0 hazard check failed"))
                        return T3D_ERR_FAIL;

                    // 6. DepthClipEnable (Clip / Clamp / Unbind)
                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTDepthClip->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 8, 4, 4, 0, 0, 0, 255, 2, "DepthClipEnable=true must clip z=1.5"),
                        "DepthClipEnable=true check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTDepthClamp->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 8, 4, 4, 255, 0, 0, 255, 2, "DepthClipEnable=false must clamp z=1.5 and draw red"),
                        "DepthClipEnable=false check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTDepthUnbind->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 8, 4, 4, 0, 0, 0, 255, 2, "setRasterizerState(nullptr) must restore Clip"),
                        "DepthClipEnable unbind restore check failed"))
                        return T3D_ERR_FAIL;

                    // 7. Sampler BorderColor (TransparentBlack, OpaqueBlack, OpaqueWhite, Mixed)
                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTBorderTB->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 4, 2, 2, 0, 0, 0, 0, 2, "BorderColor TransparentBlack RGBA=(0,0,0,0)"),
                        "Sampler BorderColor TransparentBlack check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTBorderOB->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 4, 2, 2, 0, 0, 0, 255, 2, "BorderColor OpaqueBlack RGBA=(0,0,0,255)"),
                        "Sampler BorderColor OpaqueBlack check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTBorderOW->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 4, 2, 2, 255, 255, 255, 255, 2, "BorderColor OpaqueWhite RGBA=(255,255,255,255)"),
                        "Sampler BorderColor OpaqueWhite check failed"))
                        return T3D_ERR_FAIL;

                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTBorderMixU->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 4, 2, 2, 255, 255, 255, 255, 2, "Mixed Border U out-of-bounds -> OpaqueWhite")
                        && ReadbackPB4Bpp(ctx, mOutRTBorderMixV->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 4, 2, 2, 20, 240, 20, 255, 2, "Mixed Clamp V out-of-bounds -> green"),
                        "Sampler mixed Border/Clamp axis check failed"))
                        return T3D_ERR_FAIL;

                    mPhase = 1;
                    return T3D_OK;
                }

                if (mPhase == 1)
                {
                    // 验证 Frame 1 采到更新后的蓝色
                    std::vector<uint8_t> px;
                    if (!CheckCond(ReadbackPB4Bpp(ctx, mOutRTInFlightF1->getPixelBuffer(), px)
                        && CheckPixelRGBA(px, 8, 4, 4, 20, 40, 240, 255, 3, "In-flight Shared Frame 1 must see updated blue"),
                        "In-flight Shared Frame 1 check failed"))
                        return T3D_ERR_FAIL;

                    // 诊断计数与零错误回调检查
                    const MetalDiagnostics diag = getMetalDiagnostics(ctx);
                    fprintf(stdout,
                        "[texture-upload] diag: upload=%llu (direct=%llu staging=%llu rejCreate=%llu) "
                        "update=%llu (direct=%llu inFrame=%llu outFrame=%llu rejUpdate=%llu) "
                        "depthClip=%llu depthClamp=%llu rejRS=%llu samp=%llu rejSamp=%llu cbErr=%llu\n",
                        static_cast<unsigned long long>(diag.textureUploadCalls),
                        static_cast<unsigned long long>(diag.textureUploadDirectCalls),
                        static_cast<unsigned long long>(diag.textureUploadStagingCalls),
                        static_cast<unsigned long long>(diag.textureCreateRejectedCalls),
                        static_cast<unsigned long long>(diag.updateTextureCalls),
                        static_cast<unsigned long long>(diag.updateTextureDirectCalls),
                        static_cast<unsigned long long>(diag.updateTextureInFrameCalls),
                        static_cast<unsigned long long>(diag.updateTextureOutOfFrameCalls),
                        static_cast<unsigned long long>(diag.updateTextureRejectedCalls),
                        static_cast<unsigned long long>(diag.depthClipModeClipSets),
                        static_cast<unsigned long long>(diag.depthClipModeClampSets),
                        static_cast<unsigned long long>(diag.rejectedRasterStates),
                        static_cast<unsigned long long>(diag.samplerCreations),
                        static_cast<unsigned long long>(diag.rejectedSamplers),
                        static_cast<unsigned long long>(diag.completedErrorCallbacks));
                    fflush(stdout);

                    if (!CheckCond(diag.textureUploadCalls > 0
                        && diag.textureUploadStagingCalls > 0
                        && diag.textureUploadDirectCalls > 0
                        && diag.textureCreateRejectedCalls > 0
                        && diag.updateTextureCalls > 0
                        && diag.updateTextureDirectCalls > 0
                        && diag.updateTextureInFrameCalls > 0
                        && diag.updateTextureOutOfFrameCalls > 0
                        && diag.updateTextureRejectedCalls > 0
                        && diag.depthClipModeClipSets > 0
                        && diag.depthClipModeClampSets > 0
                        && diag.rejectedRasterStates > 0
                        && diag.samplerCreations > 0
                        && diag.rejectedSamplers > 0
                        && diag.completedErrorCallbacks == 0,
                        "diagnostic counters must show full path coverage and 0 completedErrorCallbacks"))
                    {
                        return T3D_ERR_FAIL;
                    }

                    mPhase = 2;
                    return T3D_OK;
                }

                return T3D_OK;
            }

            void cleanup() override
            {
                mVS = nullptr;
                mSolidRedPS = nullptr;
                mSample1DPS = nullptr;
                mSample1DArrayPS = nullptr;
                mSample2DMipPS = nullptr;
                mSample2DUVParamPS = nullptr;
                mSample2DArrayPS = nullptr;
                mSample3DPS = nullptr;
                mSampleCubePS = nullptr;
                mSampleCubeArrayPS = nullptr;
                mDecl = nullptr;
                mVBFull = nullptr;
                mVBLeft = nullptr;
                mVBRight = nullptr;
                mVBFullZ15 = nullptr;
                mParamCB = nullptr;
                mBlendOff = nullptr;
                mDepthOff = nullptr;
                mDepthLessEq = nullptr;
                mRasterClip = nullptr;
                mRasterClamp = nullptr;
                mSamplerPoint = nullptr;
                mSamplerBorderTB = nullptr;
                mSamplerBorderOB = nullptr;
                mSamplerBorderOW = nullptr;
                mSamplerBorderMixed = nullptr;
                mPB1DInit = nullptr;
                mPB1DUpdated = nullptr;
                mPB1DArray = nullptr;
                mPB2DMips = nullptr;
                mPB2DArray = nullptr;
                mPB3D = nullptr;
                mPBCube = nullptr;
                mPBCubeArray = nullptr;
                mPBBC3 = nullptr;
                mPBPrivOutOfFrame = nullptr;
                mPBPrivInFrame = nullptr;
                mPBSharedDirect = nullptr;
                mPBSharedInFlight = nullptr;
                mPBBorderSrc = nullptr;
                mOutRT1DInit = nullptr;
                mOutRT1DUpdated = nullptr;
                mOutRT1DArrS0 = nullptr;
                mOutRT1DArrS1 = nullptr;
                mOutRT1DArrS2 = nullptr;
                mOutRTBC3Mip0 = nullptr;
                mOutRTBC3Mip3 = nullptr;
                mOutRTBC3Mip4 = nullptr;
                mOutRTCubeFaces = nullptr;
                mOutRTCubeArr = nullptr;
                mOutRTPrivOrder = nullptr;
                mOutRTPrivOutFrame = nullptr;
                mOutRTSharedDirect = nullptr;
                mOutRTInFlightF0 = nullptr;
                mOutRTInFlightF1 = nullptr;
                mOutRTDepthClip = nullptr;
                mOutRTDepthClamp = nullptr;
                mOutRTDepthUnbind = nullptr;
                mOutRTBorderTB = nullptr;
                mOutRTBorderOB = nullptr;
                mOutRTBorderOW = nullptr;
                mOutRTBorderMixU = nullptr;
                mOutRTBorderMixV = nullptr;
                mDepthTex = nullptr;
            }

        private:
            int                     mPhase {0};

            ShaderVariantPtr        mVS;
            ShaderVariantPtr        mSolidRedPS;
            ShaderVariantPtr        mSample1DPS;
            ShaderVariantPtr        mSample1DArrayPS;
            ShaderVariantPtr        mSample2DMipPS;
            ShaderVariantPtr        mSample2DUVParamPS;
            ShaderVariantPtr        mSample2DArrayPS;
            ShaderVariantPtr        mSample3DPS;
            ShaderVariantPtr        mSampleCubePS;
            ShaderVariantPtr        mSampleCubeArrayPS;

            VertexDeclarationPtr    mDecl;
            VertexBufferPtr         mVBFull;
            VertexBufferPtr         mVBLeft;
            VertexBufferPtr         mVBRight;
            VertexBufferPtr         mVBFullZ15;
            ConstantBufferPtr       mParamCB;

            BlendStatePtr           mBlendOff;
            DepthStencilStatePtr    mDepthOff;
            DepthStencilStatePtr    mDepthLessEq;
            RasterizerStatePtr      mRasterClip;
            RasterizerStatePtr      mRasterClamp;
            SamplerStatePtr         mSamplerPoint;
            SamplerStatePtr         mSamplerBorderTB;
            SamplerStatePtr         mSamplerBorderOB;
            SamplerStatePtr         mSamplerBorderOW;
            SamplerStatePtr         mSamplerBorderMixed;

            PixelBuffer1DDesc       mDesc1DInit;
            PixelBuffer1DDesc       mDesc1DUpdated;
            PixelBuffer1DDesc       mDesc1DArray;
            PixelBuffer2DDesc       mDesc2DMips;
            PixelBuffer2DDesc       mDesc2DArray;
            PixelBuffer3DDesc       mDesc3D;
            PixelBuffer2DDesc       mDescCube;
            PixelBuffer2DDesc       mDescCubeArray;
            PixelBuffer2DDesc       mDescBC3;
            PixelBuffer2DDesc       mDescPrivOutOfFrame;
            PixelBuffer2DDesc       mDescPrivInFrame;
            PixelBuffer2DDesc       mDescSharedDirect;
            PixelBuffer2DDesc       mDescSharedInFlight;
            PixelBuffer2DDesc       mDescBorderSrc;

            PixelBuffer1DPtr        mPB1DInit;
            PixelBuffer1DPtr        mPB1DUpdated;
            PixelBuffer1DPtr        mPB1DArray;
            PixelBuffer2DPtr        mPB2DMips;
            PixelBuffer2DPtr        mPB2DArray;
            PixelBuffer3DPtr        mPB3D;
            PixelBufferCubemapPtr   mPBCube;
            PixelBufferCubemapPtr   mPBCubeArray;
            PixelBuffer2DPtr        mPBBC3;
            PixelBuffer2DPtr        mPBPrivOutOfFrame;
            PixelBuffer2DPtr        mPBPrivInFrame;
            PixelBuffer2DPtr        mPBSharedDirect;
            PixelBuffer2DPtr        mPBSharedInFlight;
            PixelBuffer2DPtr        mPBBorderSrc;

            RenderTexturePtr        mOutRT1DInit;
            RenderTexturePtr        mOutRT1DUpdated;
            RenderTexturePtr        mOutRT1DArrS0;
            RenderTexturePtr        mOutRT1DArrS1;
            RenderTexturePtr        mOutRT1DArrS2;
            RenderTexturePtr        mOutRTBC3Mip0;
            RenderTexturePtr        mOutRTBC3Mip3;
            RenderTexturePtr        mOutRTBC3Mip4;
            RenderTexturePtr        mOutRTCubeFaces;
            RenderTexturePtr        mOutRTCubeArr;
            RenderTexturePtr        mOutRTPrivOrder;
            RenderTexturePtr        mOutRTPrivOutFrame;
            RenderTexturePtr        mOutRTSharedDirect;
            RenderTexturePtr        mOutRTInFlightF0;
            RenderTexturePtr        mOutRTInFlightF1;
            RenderTexturePtr        mOutRTDepthClip;
            RenderTexturePtr        mOutRTDepthClamp;
            RenderTexturePtr        mOutRTDepthUnbind;
            RenderTexturePtr        mOutRTBorderTB;
            RenderTexturePtr        mOutRTBorderOB;
            RenderTexturePtr        mOutRTBorderOW;
            RenderTexturePtr        mOutRTBorderMixU;
            RenderTexturePtr        mOutRTBorderMixV;
            RenderTexturePtr        mDepthTex;
        };
    }

    std::unique_ptr<IMetalProbeCase> createTextureUploadProbeCase()
    {
        return std::make_unique<TextureUploadProbeCase>();
    }
}
