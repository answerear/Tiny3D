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
#error "CaseSubresources.mm must be compiled with ARC (-fobjc-arc)"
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
                fprintf(stderr, "[subresources FAIL] %s\n", msg);
                return false;
            }
            return true;
        }

        bool CheckNearU8(uint8_t actual, uint8_t expected, int tol, const char *msg)
        {
            const int diff = std::abs(static_cast<int>(actual) - static_cast<int>(expected));
            if (diff > tol)
            {
                fprintf(stderr, "[subresources FAIL] %s (actual=%u, expected=%u, tol=%d)\n",
                    msg, static_cast<unsigned>(actual), static_cast<unsigned>(expected), tol);
                return false;
            }
            return true;
        }

        bool CheckNearF32(float actual, float expected, float tol, const char *msg)
        {
            if (!std::isfinite(actual) || std::fabs(actual - expected) > tol)
            {
                fprintf(stderr, "[subresources FAIL] %s (actual=%.4f, expected=%.4f, tol=%.4f)\n",
                    msg, actual, expected, tol);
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
                fprintf(stderr, "[subresources FAIL] %s (pixel out of bounds)\n", msg);
                return false;
            }
            return CheckNearU8(px[idx + 0], r, tol, msg)
                && CheckNearU8(px[idx + 1], g, tol, msg)
                && CheckNearU8(px[idx + 2], b, tol, msg)
                && CheckNearU8(px[idx + 3], a, tol, msg);
        }

        uint16_t FloatToHalf(float value)
        {
            uint32_t f = 0;
            memcpy(&f, &value, sizeof(f));
            const uint32_t sign = (f >> 16) & 0x8000u;
            int32_t exp = static_cast<int32_t>((f >> 23) & 0xFFu) - 127 + 15;
            uint32_t mant = f & 0x007FFFFFu;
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
            uint32_t mipLevel, uint32_t slice, uint32_t bpp, std::vector<uint8_t> &outData)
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

            outData.resize(rowBytes * h);
            const uint8_t *src = static_cast<const uint8_t *>([staging contents]);
            for (NSUInteger y = 0; y < h; ++y)
            {
                memcpy(outData.data() + y * rowBytes, src + y * alignedRowBytes, rowBytes);
            }
            return true;
        }

        TextureSubresource MakeSub(uint32_t mip, uint32_t mipCount, uint32_t firstSlice, uint32_t sliceCount)
        {
            TextureSubresource s {};
            s.mipLevel = mip;
            s.mipCount = mipCount;
            s.firstSlice = firstSlice;
            s.sliceCount = sliceCount;
            return s;
        }

        TextureSubresource SingleSub(uint32_t mip, uint32_t slice)
        {
            return MakeSub(mip, 1, slice, 1);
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

        // =====================================================================
        // 内置 MSL 着色器：纯色 / 棋盘格 / 深度写入 / PS 2DArray 采样 / VS 2DArray 采样 / 维度冲突测试
        // =====================================================================

        const char *kFullscreenSolidVS = R"(#include <metal_stdlib>
using namespace metal;
struct CBDepth { float4 params; };
struct VSOut { float4 position [[position]]; float2 uv; };
vertex VSOut main0(uint vid [[vertex_id]], constant CBDepth &cb [[buffer(0)]])
{
    float2 pos[3] = { float2(-1.0f, -1.0f), float2(3.0f, -1.0f), float2(-1.0f, 3.0f) };
    float2 uvs[3] = { float2(0.0f, 1.0f), float2(2.0f, 1.0f), float2(0.0f, -1.0f) };
    VSOut out;
    out.position = float4(pos[vid], cb.params.x, 1.0f);
    out.uv = uvs[vid];
    return out;
}
)";

        const char *kSolidColorPS = R"(#include <metal_stdlib>
using namespace metal;
struct CBColor { float4 color; };
struct PSIn { float4 position [[position]]; float2 uv; };
fragment float4 main0(PSIn in [[stage_in]], constant CBColor &cb [[buffer(0)]])
{
    return cb.color;
}
)";

        const char *kCheckerPS = R"(#include <metal_stdlib>
using namespace metal;
struct CBChecker { float4 colorA; float4 colorB; };
struct PSIn { float4 position [[position]]; float2 uv; };
fragment float4 main0(PSIn in [[stage_in]], constant CBChecker &cb [[buffer(0)]])
{
    uint2 p = uint2(in.position.xy);
    return (((p.x ^ p.y) & 1u) == 0u) ? cb.colorA : cb.colorB;
}
)";

        const char *kDepthOnlyPS = R"(#include <metal_stdlib>
using namespace metal;
struct PSIn { float4 position [[position]]; float2 uv; };
fragment void main0(PSIn in [[stage_in]]) {}
)";

        const char *kSample2DArrayPS = R"(#include <metal_stdlib>
using namespace metal;
struct CBSample { float4 params; }; // x=slice, y=lod
struct PSIn { float4 position [[position]]; float2 uv; };
fragment float4 main0(PSIn in [[stage_in]],
    constant CBSample &cb [[buffer(0)]],
    texture2d_array<float> texArr [[texture(0)]],
    sampler samp [[sampler(0)]])
{
    return texArr.sample(samp, float2(0.5f, 0.5f), uint(cb.params.x), level(cb.params.y));
}
)";

        const char *kSample2DPS = R"(#include <metal_stdlib>
using namespace metal;
struct PSIn { float4 position [[position]]; float2 uv; };
fragment float4 main0(PSIn in [[stage_in]],
    texture2d<float> tex2d [[texture(0)]],
    sampler samp [[sampler(0)]])
{
    return tex2d.sample(samp, float2(0.5f, 0.5f), level(0.0f));
}
)";

        const char *kSampleCubeArrayPS = R"(#include <metal_stdlib>
using namespace metal;
struct PSIn { float4 position [[position]]; float2 uv; };
fragment float4 main0(PSIn in [[stage_in]],
    texturecube_array<float> texCubeArr [[texture(0)]],
    sampler samp [[sampler(0)]])
{
    return texCubeArr.sample(samp, float3(1.0f, 0.0f, 0.0f), 0u, level(0.0f));
}
)";

        const char *kSampleVS2DArrayVS = R"(#include <metal_stdlib>
using namespace metal;
struct CBVSSample { float4 params; }; // x=slice, y=lod
struct VSOut { float4 position [[position]]; float4 sampledColor; };
vertex VSOut main0(uint vid [[vertex_id]],
    constant CBVSSample &cb [[buffer(0)]],
    texture2d_array<float> texArr [[texture(0)]],
    sampler samp [[sampler(0)]])
{
    float2 pos[3] = { float2(-1.0f, -1.0f), float2(3.0f, -1.0f), float2(-1.0f, 3.0f) };
    VSOut out;
    out.position = float4(pos[vid], 0.0f, 1.0f);
    out.sampledColor = texArr.sample(samp, float2(0.5f, 0.5f), uint(cb.params.x), level(cb.params.y));
    return out;
}
)";

        const char *kPassThroughColorPS = R"(#include <metal_stdlib>
using namespace metal;
struct PSIn { float4 position [[position]]; float4 sampledColor; };
fragment float4 main0(PSIn in [[stage_in]])
{
    return in.sampledColor;
}
)";

        class SubresourcesProbeCase final : public IMetalProbeCase
        {
        public:
            const char *getName() const override { return "subresources"; }

            TResult setup(RHIContext *ctx) override
            {
                if (ctx == nullptr)
                {
                    return T3D_ERR_INVALID_POINTER;
                }

                // 0. 能力声明校验
                const RHICapabilities &caps = ctx->getCapabilities();
                if (!CheckCond(caps.supportsTextureSubresourceViews, "caps.supportsTextureSubresourceViews must be true")
                    || !CheckCond(!caps.supportsLayeredRendering, "caps.supportsLayeredRendering must remain false"))
                {
                    return T3D_ERR_FAIL;
                }

                // 1. 编译所需着色器
                mFSDepthVS = CreateCompiledShader(SHADER_STAGE::kVertex, kFullscreenSolidVS);
                mSolidPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSolidColorPS);
                mCheckerPS = CreateCompiledShader(SHADER_STAGE::kPixel, kCheckerPS);
                mDepthOnlyPS = CreateCompiledShader(SHADER_STAGE::kPixel, kDepthOnlyPS);
                mSample2DArrayPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSample2DArrayPS);
                mSample2DPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSample2DPS);
                mSampleCubeArrayPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSampleCubeArrayPS);
                mSampleVS2DArrayVS = CreateCompiledShader(SHADER_STAGE::kVertex, kSampleVS2DArrayVS);
                mPassColorPS = CreateCompiledShader(SHADER_STAGE::kPixel, kPassThroughColorPS);

                if (mFSDepthVS == nullptr || mSolidPS == nullptr || mCheckerPS == nullptr
                    || mDepthOnlyPS == nullptr || mSample2DArrayPS == nullptr
                    || mSample2DPS == nullptr || mSampleCubeArrayPS == nullptr
                    || mSampleVS2DArrayVS == nullptr || mPassColorPS == nullptr)
                {
                    fprintf(stderr, "[subresources FAIL] failed to compile probe shaders\n");
                    return T3D_ERR_FAIL;
                }

                // 2. 常用渲染状态与常量缓冲
                BlendDesc bd;
                bd.RenderTargetStates[0].BlendEnable = false;
                bd.RenderTargetStates[0].ColorMask = kWriteMaskAll;
                mBlendOff = T3D_RENDER_STATE_MGR.loadBlendState(bd);

                RasterizerDesc rd;
                rd.CullMode = CullingMode::kNone;
                rd.ScissorEnable = true;
                mRasterNone = T3D_RENDER_STATE_MGR.loadRasterizerState(rd);

                DepthStencilDesc dsdOff;
                dsdOff.DepthTestEnable = false;
                dsdOff.DepthWriteEnable = false;
                mDepthOff = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsdOff);

                DepthStencilDesc dsdOn;
                dsdOn.DepthTestEnable = true;
                dsdOn.DepthWriteEnable = true;
                dsdOn.DepthFunc = CompareFunction::kLessEqual;
                mDepthLessEqual = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsdOn);

                SamplerDesc sd;
                sd.MinFilter = FilterOptions::kPoint;
                sd.MagFilter = FilterOptions::kPoint;
                sd.MipFilter = FilterOptions::kPoint;
                sd.AddressU = TextureAddressMode::kClamp;
                sd.AddressV = TextureAddressMode::kClamp;
                sd.AddressW = TextureAddressMode::kClamp;
                mPointSampler = T3D_RENDER_STATE_MGR.loadSamplerState(sd);

                float zero4[4] = {};
                float zero8[8] = {};
                mCBVS = T3D_RENDER_BUFFER_MGR.loadConstantBuffer("SubresCBVS", 0,
                    MakeOwnedBuffer(zero4, sizeof(zero4)), MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
                mCBPS = T3D_RENDER_BUFFER_MGR.loadConstantBuffer("SubresCBPS", 0,
                    MakeOwnedBuffer(zero8, sizeof(zero8)), MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
                if (mBlendOff == nullptr || mRasterNone == nullptr || mDepthOff == nullptr
                    || mDepthLessEqual == nullptr || mPointSampler == nullptr
                    || mCBVS == nullptr || mCBPS == nullptr)
                {
                    return T3D_ERR_FAIL;
                }

                // 3. 组 A：多维/多级 RenderTexture 创建正测与负测
                if (!runCreationTests(ctx))
                {
                    return T3D_ERR_FAIL;
                }

                // 4. 准备组 B/C/D/E 所需纹理资源
                if (!createWorkingTextures(ctx))
                {
                    return T3D_ERR_FAIL;
                }

                return T3D_OK;
            }

            TResult record(RHIContext *ctx) override
            {
                if (ctx == nullptr)
                {
                    return T3D_ERR_INVALID_POINTER;
                }

                // 组 B：非零层/非零级颜色与深度附件渲染 + 裁剪 + 邻层隔离 + 负测
                if (!recordAttachmentTests(ctx))
                {
                    return T3D_ERR_FAIL;
                }

                // 组 C：VS/PS 子资源 SRV 视图采样 + 缓存命中 + 替换失效 + 维度冲突/溢出负测
                if (!recordSRVViewTests(ctx))
                {
                    return T3D_ERR_FAIL;
                }

                // 组 D：多 slice 原生复制与渲染式缩放/跨格式 Blit（2DArray / Cube / CubeArray）
                if (!recordMultiSliceBlitTests(ctx))
                {
                    return T3D_ERR_FAIL;
                }

                // 组 E：准备棋盘格内容并执行帧内 generateMips（帧外 generateMips 在 verify 执行）
                if (!recordGenerateMipsTests(ctx))
                {
                    return T3D_ERR_FAIL;
                }

                // 切回默认窗口并清屏以正常结束本帧
                ctx->resetRenderTarget();
                ctx->clearColor(ColorRGBA(0.08f, 0.14f, 0.10f, 1.0f));
                return T3D_OK;
            }

            TResult verify(RHIContext *ctx) override
            {
                if (ctx == nullptr)
                {
                    return T3D_ERR_INVALID_POINTER;
                }

                if (!verifyAttachmentResults(ctx))
                {
                    return T3D_ERR_FAIL;
                }
                if (!verifySRVViewResults(ctx))
                {
                    return T3D_ERR_FAIL;
                }
                if (!verifyMultiSliceBlitResults(ctx))
                {
                    return T3D_ERR_FAIL;
                }
                if (!verifyGenerateMipsResults(ctx))
                {
                    return T3D_ERR_FAIL;
                }

                const MetalDiagnostics diag = getMetalDiagnostics(ctx);
                printf("[subresources] diagnostics: srvHits=%llu srvMisses=%llu srvCreated=%llu srvOrig=%llu srvRej=%llu "
                       "attachRej=%llu blitSlices=%llu genMips=%llu genMipsOOF=%llu genMipsRej=%llu\n",
                    (unsigned long long)diag.srvViewCacheHits,
                    (unsigned long long)diag.srvViewCacheMisses,
                    (unsigned long long)diag.srvViewCreations,
                    (unsigned long long)diag.srvViewReusesOriginal,
                    (unsigned long long)diag.rejectedSrvBindings,
                    (unsigned long long)diag.rejectedAttachments,
                    (unsigned long long)diag.blitSlicePasses,
                    (unsigned long long)diag.generateMipsCalls,
                    (unsigned long long)diag.generateMipsOutOfFrameCommits,
                    (unsigned long long)diag.generateMipsRejectedCalls);
                return T3D_OK;
            }

            void cleanup() override
            {
                mFSDepthVS = nullptr;
                mSolidPS = nullptr;
                mCheckerPS = nullptr;
                mDepthOnlyPS = nullptr;
                mSample2DArrayPS = nullptr;
                mSample2DPS = nullptr;
                mSampleCubeArrayPS = nullptr;
                mSampleVS2DArrayVS = nullptr;
                mPassColorPS = nullptr;
                mBlendOff = nullptr;
                mRasterNone = nullptr;
                mDepthOff = nullptr;
                mDepthLessEqual = nullptr;
                mPointSampler = nullptr;
                mCBVS = nullptr;
                mCBPS = nullptr;

                mArrRT = nullptr;
                mArrDepthRT = nullptr;
                mCubeRT = nullptr;
                mDepthOnlyArrRT = nullptr;
                mSrvArrTex = nullptr;
                mSrvCubeArrTex = nullptr;
                mSrvOutRT = nullptr;
                mSrvOutVS = nullptr;
                mSrvOutSubset0 = nullptr;
                mSrvOutSubset1 = nullptr;
                mSrvOutSingleArr = nullptr;
                mSrvOutCubeFace = nullptr;
                mSrvOutCubeArrSub = nullptr;
                mSrvOutReplaced = nullptr;

                mBlitArrSrc = nullptr;
                mBlitArrDst = nullptr;
                mBlitScaleArrSrc = nullptr;
                mBlitScaleArrDst = nullptr;
                mBlitCubeSrc = nullptr;
                mBlitCubeDst = nullptr;
                mBlitCubeArrSrc = nullptr;
                mBlitCubeArrDst = nullptr;

                mGenMipArrRT = nullptr;
                mGenMipCubeRT = nullptr;
                mNoGenMipRT = nullptr;
                mSingleMipRT = nullptr;
            }

        private:
            void updateCB(RHIContext *ctx, const ConstantBufferPtr &cb, const void *data, size_t size)
            {
                Buffer view {};
                view.Data = const_cast<uint8_t *>(static_cast<const uint8_t *>(data));
                view.DataSize = size;
                ctx->writeBuffer(cb.get(), view, true, 0);
            }

            void drawSolid(RHIContext *ctx, float depthZ, float r, float g, float b, float a, bool depthTest)
            {
                float vsData[4] = { depthZ, 0.0f, 0.0f, 0.0f };
                float psData[4] = { r, g, b, a };
                updateCB(ctx, mCBVS, vsData, sizeof(vsData));
                updateCB(ctx, mCBPS, psData, sizeof(psData));

                ctx->setVertexDeclaration(nullptr);
                ctx->setBlendState(mBlendOff.get());
                ctx->setRasterizerState(mRasterNone.get());
                ctx->setDepthStencilState(depthTest ? mDepthLessEqual.get() : mDepthOff.get());
                ctx->setVertexShader(mFSDepthVS.get());
                ctx->setPixelShader(mSolidPS.get());
                ConstantBuffers cbsV { mCBVS };
                ConstantBuffers cbsP { mCBPS };
                ctx->setVSConstantBuffers(0, cbsV);
                ctx->setPSConstantBuffers(0, cbsP);
                ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                ctx->render(3, 0);
            }

            void drawChecker(RHIContext *ctx, const float colA[4], const float colB[4])
            {
                float vsData[4] = { 0.5f, 0.0f, 0.0f, 0.0f };
                float psData[8] = {
                    colA[0], colA[1], colA[2], colA[3],
                    colB[0], colB[1], colB[2], colB[3]
                };
                updateCB(ctx, mCBVS, vsData, sizeof(vsData));
                updateCB(ctx, mCBPS, psData, sizeof(psData));

                ctx->setVertexDeclaration(nullptr);
                ctx->setBlendState(mBlendOff.get());
                ctx->setRasterizerState(mRasterNone.get());
                ctx->setDepthStencilState(mDepthOff.get());
                ctx->setVertexShader(mFSDepthVS.get());
                ctx->setPixelShader(mCheckerPS.get());
                ConstantBuffers cbsV { mCBVS };
                ConstantBuffers cbsP { mCBPS };
                ctx->setVSConstantBuffers(0, cbsV);
                ctx->setPSConstantBuffers(0, cbsP);
                ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                ctx->render(3, 0);
            }

            bool runCreationTests(RHIContext *ctx)
            {
                // 入口 1：带 dimension 重载，mipmaps=0 展开为全 mip 链 (32x16 -> 6 级)
                RenderTexturePtr fullMip2D = T3D_TEXTURE_MGR.createRenderTexture(
                    "Subres_FullMip2D", TEXTURE_TYPE::TT_2D, 32, 16, 1,
                    PixelFormat::E_PF_R8G8B8A8, 0, true, kCPUNone, kGPUShaderResource | kGPUGenerateMips);
                if (!CheckCond(fullMip2D != nullptr, "create 2D RT with dimension overload mipmaps=0 failed"))
                {
                    return false;
                }
                id<MTLTexture> fullMipTex = GetMTLTex(fullMip2D.get());
                if (!CheckCond(fullMipTex != nil && fullMipTex.textureType == MTLTextureType2D
                    && fullMipTex.mipmapLevelCount == 6 && fullMipTex.width == 32 && fullMipTex.height == 16,
                    "2D RT mipmaps=0 full mip chain mismatch"))
                {
                    return false;
                }

                // 入口 2：普通 2D 重载，mipmaps=0 按 1 级创建
                RenderTexturePtr singleMip2D = T3D_TEXTURE_MGR.createRenderTexture(
                    "Subres_SingleMip2D", 16, 16, PixelFormat::E_PF_R8G8B8A8, 0, 1, 0, true);
                if (!CheckCond(singleMip2D != nullptr, "create 2D RT with legacy overload mipmaps=0 failed"))
                {
                    return false;
                }
                id<MTLTexture> singleMipTex = GetMTLTex(singleMip2D.get());
                if (!CheckCond(singleMipTex != nil && singleMipTex.mipmapLevelCount == 1,
                    "legacy 2D RT mipmaps=0 should create 1 mip"))
                {
                    return false;
                }

                // 2DArray / Cube / CubeArray 创建检查
                RenderTexturePtr arrRT = T3D_TEXTURE_MGR.createRenderTexture(
                    "Subres_CheckArr", TEXTURE_TYPE::TT_2D_ARRAY, 16, 16, 4,
                    PixelFormat::E_PF_R8G8B8A8, 3, true);
                RenderTexturePtr cubeRT = T3D_TEXTURE_MGR.createRenderTexture(
                    "Subres_CheckCube", TEXTURE_TYPE::TT_CUBE, 16, 16, 1,
                    PixelFormat::E_PF_R8G8B8A8, 4, true);
                RenderTexturePtr cubeArrRT = T3D_TEXTURE_MGR.createRenderTexture(
                    "Subres_CheckCubeArr", TEXTURE_TYPE::TT_CUBE_ARRAY, 16, 16, 2,
                    PixelFormat::E_PF_R8G8B8A8, 3, true);
                if (!CheckCond(arrRT != nullptr, "create 2DArray RT failed")
                    || !CheckCond(cubeRT != nullptr, "create Cube RT failed")
                    || !CheckCond(cubeArrRT != nullptr, "create CubeArray RT failed"))
                {
                    return false;
                }
                id<MTLTexture> arrTex = GetMTLTex(arrRT.get());
                id<MTLTexture> cubeTex = GetMTLTex(cubeRT.get());
                id<MTLTexture> cubeArrTex = GetMTLTex(cubeArrRT.get());
                if (!CheckCond(arrTex != nil && arrTex.textureType == MTLTextureType2DArray
                        && arrTex.arrayLength == 4 && arrTex.mipmapLevelCount == 3, "2DArray native layout mismatch")
                    || !CheckCond(cubeTex != nil && cubeTex.textureType == MTLTextureTypeCube
                        && cubeTex.arrayLength == 1 && cubeTex.mipmapLevelCount == 4, "Cube native layout mismatch")
                    || !CheckCond(cubeArrTex != nil && cubeArrTex.textureType == MTLTextureTypeCubeArray
                        && cubeArrTex.arrayLength == 2 && cubeArrTex.mipmapLevelCount == 3, "CubeArray native layout mismatch"))
                {
                    return false;
                }

                // 负测：直接通过 PixelBuffer2D 检验各类非法创建均被拒绝
                const uint64_t rejectedBefore = getMetalDiagnostics(ctx).textureCreateRejectedCalls;

                auto expectRejectDesc = [ctx](PixelBuffer2DDesc d, uint32_t gpuAccess, const char *label) -> bool {
                    d.gpuAccess = gpuAccess;
                    PixelBuffer2DPtr pb = PixelBuffer2D::create(&d, MemoryType::kVRAM, Usage::kStatic, kCPUNone, true);
                    if (pb == nullptr)
                    {
                        return true;
                    }
                    RHIPixelBuffer2DPtr rhi = ctx->createRenderTexture(pb.get());
                    return CheckCond(rhi == nullptr, label);
                };

                // 0 尺寸
                {
                    PixelBuffer2DDesc d {};
                    d.width = 0; d.height = 16; d.format = PixelFormat::E_PF_R8G8B8A8; d.mipmaps = 1; d.arraySize = 1;
                    if (!expectRejectDesc(d, kGPUShaderResource, "zero width RT must be rejected")) return false;
                }
                // 超全链 mip
                {
                    PixelBuffer2DDesc d {};
                    d.width = 16; d.height = 16; d.format = PixelFormat::E_PF_R8G8B8A8; d.mipmaps = 6; d.arraySize = 1;
                    if (!expectRejectDesc(d, kGPUShaderResource, "mipmaps > full mip chain must be rejected")) return false;
                }
                // 非方形 Cube
                {
                    PixelBuffer2DDesc d {};
                    d.width = 32; d.height = 16; d.format = PixelFormat::E_PF_R8G8B8A8; d.mipmaps = 1; d.arraySize = 6; d.cubemap = true;
                    if (!expectRejectDesc(d, kGPUShaderResource, "non-square cube RT must be rejected")) return false;
                }
                // 非 6*N 面 Cube
                {
                    PixelBuffer2DDesc d {};
                    d.width = 16; d.height = 16; d.format = PixelFormat::E_PF_R8G8B8A8; d.mipmaps = 1; d.arraySize = 5; d.cubemap = true;
                    if (!expectRejectDesc(d, kGPUShaderResource, "cube RT with arraySize%6!=0 must be rejected")) return false;
                }
                // MSAA + Array / Cube / 多 mip
                {
                    PixelBuffer2DDesc d {};
                    d.width = 16; d.height = 16; d.format = PixelFormat::E_PF_R8G8B8A8; d.mipmaps = 1; d.arraySize = 2;
                    d.sampleDesc.Count = 4;
                    if (!expectRejectDesc(d, kGPUShaderResource, "MSAA array RT must be rejected")) return false;

                    d.arraySize = 1; d.mipmaps = 2;
                    if (!expectRejectDesc(d, kGPUShaderResource, "MSAA multi-mip RT must be rejected")) return false;

                    d.mipmaps = 1; d.arraySize = 6; d.cubemap = true;
                    if (!expectRejectDesc(d, kGPUShaderResource, "MSAA cube RT must be rejected")) return false;
                }
                // 深度格式带 kGPUGenerateMips
                {
                    PixelBuffer2DDesc d {};
                    d.width = 16; d.height = 16; d.format = PixelFormat::E_PF_D32_FLOAT; d.mipmaps = 3; d.arraySize = 1;
                    if (!expectRejectDesc(d, kGPUGenerateMips, "depth RT with kGPUGenerateMips must be rejected")) return false;
                }

                const uint64_t rejectedAfter = getMetalDiagnostics(ctx).textureCreateRejectedCalls;
                if (!CheckCond(rejectedAfter >= rejectedBefore + 8, "textureCreateRejectedCalls did not increment as expected"))
                {
                    return false;
                }

                return true;
            }

            bool createWorkingTextures(RHIContext *ctx)
            {
                (void)ctx;
                // 组 B 纹理
                mArrRT = T3D_TEXTURE_MGR.createRenderTexture("Subres_B_Arr", TEXTURE_TYPE::TT_2D_ARRAY, 32, 32, 4, PixelFormat::E_PF_R8G8B8A8, 3, true);
                mArrDepthRT = T3D_TEXTURE_MGR.createRenderTexture("Subres_B_ArrDepth", TEXTURE_TYPE::TT_2D_ARRAY, 32, 32, 4, PixelFormat::E_PF_D32_FLOAT, 3, true);
                mCubeRT = T3D_TEXTURE_MGR.createRenderTexture("Subres_B_Cube", TEXTURE_TYPE::TT_CUBE, 32, 32, 1, PixelFormat::E_PF_R8G8B8A8, 4, true);
                mDepthOnlyArrRT = T3D_TEXTURE_MGR.createRenderTexture("Subres_B_DepthOnly", TEXTURE_TYPE::TT_2D_ARRAY, 32, 32, 3, PixelFormat::E_PF_D32_FLOAT, 3, true);
                if (!mArrRT || !mArrDepthRT || !mCubeRT || !mDepthOnlyArrRT)
                {
                    fprintf(stderr, "[subresources FAIL] failed to create Group B textures\n");
                    return false;
                }

                // 组 C 采样源纹理：2DArray (16x16, 4 层, 3 mip) 与 CubeArray (8x8, 2 个 Cube = 12 面, 2 mip)
                {
                    const uint32_t w = 16, h = 16, mips = 3, slices = 4;
                    size_t totalBytes = 0;
                    for (uint32_t m = 0; m < mips; ++m)
                    {
                        const uint32_t mw = TextureSubresource::getMipSize(w, m);
                        const uint32_t mh = TextureSubresource::getMipSize(h, m);
                        totalBytes += static_cast<size_t>(mw) * mh * 4 * slices;
                    }
                    std::vector<uint8_t> data(totalBytes, 0);
                    size_t offset = 0;
                    for (uint32_t s = 0; s < slices; ++s)
                    {
                        for (uint32_t m = 0; m < mips; ++m)
                        {
                            const uint32_t mw = TextureSubresource::getMipSize(w, m);
                            const uint32_t mh = TextureSubresource::getMipSize(h, m);
                            const uint8_t r = static_cast<uint8_t>(40 + s * 50);
                            const uint8_t g = static_cast<uint8_t>(30 + m * 80);
                            const uint8_t b = static_cast<uint8_t>(220 - s * 40 - m * 30);
                            for (uint32_t p = 0; p < mw * mh; ++p)
                            {
                                data[offset + p * 4 + 0] = r;
                                data[offset + p * 4 + 1] = g;
                                data[offset + p * 4 + 2] = b;
                                data[offset + p * 4 + 3] = 255;
                            }
                            offset += static_cast<size_t>(mw) * mh * 4;
                        }
                    }
                    mSrvArrTex = T3D_TEXTURE_MGR.createTexture2DArray("Subres_C_SrvArr", w, h, PixelFormat::E_PF_R8G8B8A8,
                        slices, MakeOwnedBuffer(data.data(), data.size()), mips, 1, 0, Usage::kStatic, kCPUNone);
                    if (!mSrvArrTex)
                    {
                        fprintf(stderr, "[subresources FAIL] failed to create Group C 2DArray texture\n");
                        return false;
                    }
                }
                {
                    const uint32_t w = 8, h = 8, mips = 2, faces = 12;
                    size_t totalBytes = 0;
                    for (uint32_t m = 0; m < mips; ++m)
                    {
                        const uint32_t mw = TextureSubresource::getMipSize(w, m);
                        const uint32_t mh = TextureSubresource::getMipSize(h, m);
                        totalBytes += static_cast<size_t>(mw) * mh * 4 * faces;
                    }
                    std::vector<uint8_t> data(totalBytes, 0);
                    size_t offset = 0;
                    for (uint32_t f = 0; f < faces; ++f)
                    {
                        for (uint32_t m = 0; m < mips; ++m)
                        {
                            const uint32_t mw = TextureSubresource::getMipSize(w, m);
                            const uint32_t mh = TextureSubresource::getMipSize(h, m);
                            const uint8_t r = static_cast<uint8_t>(20 + f * 18);
                            const uint8_t g = static_cast<uint8_t>(200 - f * 12);
                            const uint8_t b = static_cast<uint8_t>(60 + m * 120);
                            for (uint32_t p = 0; p < mw * mh; ++p)
                            {
                                data[offset + p * 4 + 0] = r;
                                data[offset + p * 4 + 1] = g;
                                data[offset + p * 4 + 2] = b;
                                data[offset + p * 4 + 3] = 255;
                            }
                            offset += static_cast<size_t>(mw) * mh * 4;
                        }
                    }
                    mSrvCubeArrTex = T3D_TEXTURE_MGR.createCubemapArray("Subres_C_SrvCubeArr", w, h, PixelFormat::E_PF_R8G8B8A8,
                        faces, MakeOwnedBuffer(data.data(), data.size()), mips, 1, 0, Usage::kStatic, kCPUNone);
                    if (!mSrvCubeArrTex)
                    {
                        fprintf(stderr, "[subresources FAIL] failed to create Group C CubeArray texture\n");
                        return false;
                    }
                }

                auto makeOutRT = [](const char *name) -> RenderTexturePtr {
                    return T3D_TEXTURE_MGR.createRenderTexture(name, 8, 8, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                };
                mSrvOutRT = makeOutRT("Subres_C_OutFull");
                mSrvOutSubset0 = makeOutRT("Subres_C_OutSub0");
                mSrvOutSubset1 = makeOutRT("Subres_C_OutSub1");
                mSrvOutSingleArr = makeOutRT("Subres_C_OutSingleArr");
                mSrvOutCubeFace = makeOutRT("Subres_C_OutCubeFace");
                mSrvOutCubeArrSub = makeOutRT("Subres_C_OutCubeArrSub");
                mSrvOutVS = makeOutRT("Subres_C_OutVS");
                mSrvOutReplaced = makeOutRT("Subres_C_OutReplaced");
                if (!mSrvOutRT || !mSrvOutSubset0 || !mSrvOutSubset1 || !mSrvOutSingleArr
                    || !mSrvOutCubeFace || !mSrvOutCubeArrSub || !mSrvOutVS || !mSrvOutReplaced)
                {
                    fprintf(stderr, "[subresources FAIL] failed to create Group C output RTs\n");
                    return false;
                }

                // 组 D Blit 源/目标纹理
                // D1：2DArray 同格式同尺寸非零起点连续多层原生 Blit
                {
                    const uint32_t w = 16, h = 16, mips = 2, slices = 4;
                    size_t totalBytes = (16 * 16 + 8 * 8) * 4 * slices;
                    std::vector<uint8_t> data(totalBytes, 0);
                    size_t offset = 0;
                    for (uint32_t s = 0; s < slices; ++s)
                    {
                        for (uint32_t m = 0; m < mips; ++m)
                        {
                            const uint32_t mw = TextureSubresource::getMipSize(w, m);
                            const uint32_t mh = TextureSubresource::getMipSize(h, m);
                            const uint8_t r = static_cast<uint8_t>(30 + s * 60);
                            const uint8_t g = static_cast<uint8_t>(220 - s * 40);
                            const uint8_t b = static_cast<uint8_t>(50 + m * 140);
                            for (uint32_t p = 0; p < mw * mh; ++p)
                            {
                                data[offset + p * 4 + 0] = r;
                                data[offset + p * 4 + 1] = g;
                                data[offset + p * 4 + 2] = b;
                                data[offset + p * 4 + 3] = 255;
                            }
                            offset += static_cast<size_t>(mw) * mh * 4;
                        }
                    }
                    mBlitArrSrc = T3D_TEXTURE_MGR.createTexture2DArray("Subres_D1_Src", w, h, PixelFormat::E_PF_R8G8B8A8,
                        slices, MakeOwnedBuffer(data.data(), data.size()), mips, 1, 0, Usage::kStatic, kCPUNone);
                    mBlitArrDst = T3D_TEXTURE_MGR.createRenderTexture("Subres_D1_Dst", TEXTURE_TYPE::TT_2D_ARRAY, 8, 8, 4, PixelFormat::E_PF_R8G8B8A8, 1, true);
                    if (!mBlitArrSrc || !mBlitArrDst)
                    {
                        return false;
                    }
                }

                // 辅助：生成带 4 象限特征色的 RGBA16F 多层/多面纹理（用于检测翻面、重复偏移、跨面串色）
                auto buildQuadrantRGBA16F = [](uint32_t w, uint32_t h, uint32_t slices) -> Buffer {
                    std::vector<uint16_t> pixels(static_cast<size_t>(w) * h * 4 * slices, 0);
                    for (uint32_t s = 0; s < slices; ++s)
                    {
                        const float base = 0.15f + 0.06f * static_cast<float>(s);
                        for (uint32_t y = 0; y < h; ++y)
                        {
                            for (uint32_t x = 0; x < w; ++x)
                            {
                                const bool right = (x >= w / 2);
                                const bool bottom = (y >= h / 2);
                                float r = base, g = 0.9f, b = 0.1f;
                                if (right && !bottom) { r = 0.9f; g = base; b = 0.1f; }
                                else if (!right && bottom) { r = 0.1f; g = base; b = 0.9f; }
                                else if (right && bottom) { r = 0.9f; g = 0.9f; b = base; }
                                const size_t idx = (static_cast<size_t>(s) * w * h + y * w + x) * 4;
                                pixels[idx + 0] = FloatToHalf(r);
                                pixels[idx + 1] = FloatToHalf(g);
                                pixels[idx + 2] = FloatToHalf(b);
                                pixels[idx + 3] = FloatToHalf(1.0f);
                            }
                        }
                    }
                    return MakeOwnedBuffer(pixels.data(), pixels.size() * sizeof(uint16_t));
                };

                // D2：2DArray 32x32 RGBA16F -> 16x16 RGBA8 非零起点多层缩放跨格式 Blit
                mBlitScaleArrSrc = T3D_TEXTURE_MGR.createTexture2DArray("Subres_D2_Src", 32, 32, PixelFormat::E_PF_R16G16B16A16_FLOAT,
                    4, buildQuadrantRGBA16F(32, 32, 4), 1, 1, 0, Usage::kStatic, kCPUNone);
                mBlitScaleArrDst = T3D_TEXTURE_MGR.createRenderTexture("Subres_D2_Dst", TEXTURE_TYPE::TT_2D_ARRAY, 16, 16, 4, PixelFormat::E_PF_R8G8B8A8, 1, true);

                // D3：Cube 32x32 RGBA16F -> 16x16 RGBA8 全 6 面缩放跨格式 Blit
                mBlitCubeSrc = T3D_TEXTURE_MGR.createCubemap("Subres_D3_Src", 32, 32, PixelFormat::E_PF_R16G16B16A16_FLOAT,
                    buildQuadrantRGBA16F(32, 32, 6), 1, 1, 0, UUID::INVALID, Usage::kStatic, kCPUNone);
                mBlitCubeDst = T3D_TEXTURE_MGR.createRenderTexture("Subres_D3_Dst", TEXTURE_TYPE::TT_CUBE, 16, 16, 1, PixelFormat::E_PF_R8G8B8A8, 1, true);

                // D4：CubeArray 32x32 RGBA16F (12 面) -> 16x16 RGBA8 (12 面) 非零起点连续 4 面缩放跨格式 Blit
                mBlitCubeArrSrc = T3D_TEXTURE_MGR.createCubemapArray("Subres_D4_Src", 32, 32, PixelFormat::E_PF_R16G16B16A16_FLOAT,
                    12, buildQuadrantRGBA16F(32, 32, 12), 1, 1, 0, Usage::kStatic, kCPUNone);
                mBlitCubeArrDst = T3D_TEXTURE_MGR.createRenderTexture("Subres_D4_Dst", TEXTURE_TYPE::TT_CUBE_ARRAY, 16, 16, 2, PixelFormat::E_PF_R8G8B8A8, 1, true);

                if (!mBlitScaleArrSrc || !mBlitScaleArrDst
                    || !mBlitCubeSrc || !mBlitCubeDst
                    || !mBlitCubeArrSrc || !mBlitCubeArrDst)
                {
                    fprintf(stderr, "[subresources FAIL] failed to create Group D textures\n");
                    return false;
                }

                // 组 E generateMips 纹理
                mGenMipArrRT = T3D_TEXTURE_MGR.createRenderTexture("Subres_E_Arr", TEXTURE_TYPE::TT_2D_ARRAY, 32, 32, 3,
                    PixelFormat::E_PF_R8G8B8A8, 0, true, kCPUNone, kGPUShaderResource | kGPUGenerateMips);
                mGenMipCubeRT = T3D_TEXTURE_MGR.createRenderTexture("Subres_E_Cube", TEXTURE_TYPE::TT_CUBE, 32, 32, 1,
                    PixelFormat::E_PF_R8G8B8A8, 0, true, kCPUNone, kGPUShaderResource | kGPUGenerateMips);
                mNoGenMipRT = T3D_TEXTURE_MGR.createRenderTexture("Subres_E_NoFlag", TEXTURE_TYPE::TT_2D, 32, 32, 1,
                    PixelFormat::E_PF_R8G8B8A8, 4, true, kCPUNone, kGPUShaderResource);
                mSingleMipRT = T3D_TEXTURE_MGR.createRenderTexture("Subres_E_SingleMip", TEXTURE_TYPE::TT_2D, 32, 32, 1,
                    PixelFormat::E_PF_R8G8B8A8, 1, true, kCPUNone, kGPUShaderResource | kGPUGenerateMips);

                if (!mGenMipArrRT || !mGenMipCubeRT || !mNoGenMipRT || !mSingleMipRT)
                {
                    fprintf(stderr, "[subresources FAIL] failed to create Group E textures\n");
                    return false;
                }

                return true;
            }

            bool recordAttachmentTests(RHIContext *ctx)
            {
                auto bindArrSliceMip = [&](uint32_t mip, uint32_t slice, bool withDepth) -> RenderTargetPtr {
                    const TextureSubresource sub = SingleSub(mip, slice);
                    return RenderTarget::create(mArrRT.get(), sub,
                        withDepth ? mArrDepthRT.get() : nullptr, withDepth ? sub : TextureSubresource{});
                };

                // B1: 初始化 mArrRT mip 1 全部 4 层及 mip 0/2 层 2 为哨兵蓝色 (10,20,240,255)
                for (uint32_t s = 0; s < 4; ++s)
                {
                    RenderTargetPtr rt = bindArrSliceMip(1, s, false);
                    if (!CheckCond(ctx->setRenderTarget(rt.get()) == T3D_OK, "setRenderTarget B1 init mip1 failed"))
                        return false;
                    ctx->clearColor(ColorRGBA(10.0f / 255.0f, 20.0f / 255.0f, 240.0f / 255.0f, 1.0f));
                }
                for (uint32_t m : { 0u, 2u })
                {
                    RenderTargetPtr rt = bindArrSliceMip(m, 2, false);
                    if (!CheckCond(ctx->setRenderTarget(rt.get()) == T3D_OK, "setRenderTarget B1 init adj mip failed"))
                        return false;
                    ctx->clearColor(ColorRGBA(10.0f / 255.0f, 20.0f / 255.0f, 240.0f / 255.0f, 1.0f));
                }

                // 在 mip=1 (16x16), slice=2 上带深度测试与半区裁剪绘制
                {
                    RenderTargetPtr rt = bindArrSliceMip(1, 2, true);
                    if (!CheckCond(ctx->setRenderTarget(rt.get()) == T3D_OK, "setRenderTarget B1 mip1 slice2 with depth failed"))
                        return false;
                    ctx->clearColor(ColorRGBA(0.0f, 200.0f / 255.0f, 0.0f, 1.0f));
                    ctx->clearDepthStencil(0.6f, 0);
                    ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                    ctx->setScissorRect(0, 0, 8, 16);
                    drawSolid(ctx, 0.25f, 230.0f / 255.0f, 30.0f / 255.0f, 20.0f / 255.0f, 1.0f, true);
                    ctx->setScissorRect(0, 0, 16, 16);
                    drawSolid(ctx, 0.50f, 250.0f / 255.0f, 240.0f / 255.0f, 10.0f / 255.0f, 1.0f, true);
                }

                // B2: Cube RT 6 个面 mip 0 分别写唯一色 + face 3 mip 2 写特征色
                for (uint32_t f = 0; f < 6; ++f)
                {
                    RenderTargetPtr rt = RenderTarget::create(mCubeRT.get(), SingleSub(0, f), nullptr, TextureSubresource{});
                    if (!CheckCond(ctx->setRenderTarget(rt.get()) == T3D_OK, "setRenderTarget B2 cube face failed"))
                        return false;
                    ctx->clearColor(ColorRGBA((30.0f + f * 35.0f) / 255.0f, (210.0f - f * 25.0f) / 255.0f, (40.0f + f * 30.0f) / 255.0f, 1.0f));
                }
                {
                    RenderTargetPtr rt = RenderTarget::create(mCubeRT.get(), SingleSub(2, 3), nullptr, TextureSubresource{});
                    if (!CheckCond(ctx->setRenderTarget(rt.get()) == T3D_OK, "setRenderTarget B2 cube face3 mip2 failed"))
                        return false;
                    ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                    ctx->setScissorRect(0, 0, 8, 8);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    drawSolid(ctx, 0.5f, 180.0f / 255.0f, 50.0f / 255.0f, 220.0f / 255.0f, 1.0f, false);
                }

                // B3: 纯深度附件非零层/非零级渲染 (mDepthOnlyArrRT mip=1 (16x16), slice=1)
                {
                    for (uint32_t s : { 0u, 2u })
                    {
                        RenderTargetPtr rt = RenderTarget::create(static_cast<RenderTexture *>(nullptr), TextureSubresource{},
                            mDepthOnlyArrRT.get(), SingleSub(1, s));
                        if (!CheckCond(ctx->setRenderTarget(rt.get()) == T3D_OK, "setRenderTarget B3 depth adj failed"))
                            return false;
                        ctx->clearDepthStencil(0.9f, 0);
                    }
                    RenderTargetPtr rt = RenderTarget::create(static_cast<RenderTexture *>(nullptr), TextureSubresource{},
                        mDepthOnlyArrRT.get(), SingleSub(1, 1));
                    if (!CheckCond(ctx->setRenderTarget(rt.get()) == T3D_OK, "setRenderTarget B3 depth-only failed"))
                        return false;
                    ctx->clearDepthStencil(0.8f, 0);
                    ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                    ctx->setScissorRect(0, 0, 8, 16);
                    float vsData[4] = { 0.35f, 0.0f, 0.0f, 0.0f };
                    updateCB(ctx, mCBVS, vsData, sizeof(vsData));
                    ctx->setBlendState(mBlendOff.get());
                    ctx->setRasterizerState(mRasterNone.get());
                    ctx->setDepthStencilState(mDepthLessEqual.get());
                    ctx->setVertexShader(mFSDepthVS.get());
                    ctx->setPixelShader(mDepthOnlyPS.get());
                    ConstantBuffers cbsV { mCBVS };
                    ctx->setVSConstantBuffers(0, cbsV);
                    ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                    ctx->render(3, 0);
                }

                // B4: setRenderTarget 负测，并确认旧合法绑定不被破坏
                const uint64_t rejBefore = getMetalDiagnostics(ctx).rejectedAttachments;
                RenderTargetPtr validRT = RenderTarget::create(mArrRT.get(), SingleSub(2, 0), nullptr, TextureSubresource{});
                if (!CheckCond(ctx->setRenderTarget(validRT.get()) == T3D_OK, "setRenderTarget B4 valid setup failed"))
                    return false;

                // 负测 1: 多层子资源 (sliceCount=2)
                {
                    RenderTargetPtr bad = RenderTarget::create(mArrRT.get(), MakeSub(0, 1, 0, 2), nullptr, TextureSubresource{});
                    if (!CheckCond(T3D_FAILED(ctx->setRenderTarget(bad.get())), "multi-slice attachment must be rejected"))
                        return false;
                }
                // 负测 2: 默认全层数组（展开为 4 层）
                {
                    RenderTargetPtr bad = RenderTarget::create(mArrRT.get(), TextureSubresource{}, nullptr, TextureSubresource{});
                    if (!CheckCond(T3D_FAILED(ctx->setRenderTarget(bad.get())), "default multi-slice array attachment must be rejected"))
                        return false;
                }
                // 负测 3: 越界 mipLevel / firstSlice
                {
                    RenderTargetPtr badMip = RenderTarget::create(mArrRT.get(), SingleSub(5, 0), nullptr, TextureSubresource{});
                    if (!CheckCond(T3D_FAILED(ctx->setRenderTarget(badMip.get())), "out-of-range mip attachment must be rejected"))
                        return false;

                    RenderTargetPtr badSlice = RenderTarget::create(mArrRT.get(), SingleSub(0, 4), nullptr, TextureSubresource{});
                    if (!CheckCond(T3D_FAILED(ctx->setRenderTarget(badSlice.get())), "out-of-range slice attachment must be rejected"))
                        return false;
                }
                // 负测 4: 颜色与深度选中 mip 尺寸不匹配 (mip0 32x32 vs mip1 16x16)
                {
                    RenderTargetPtr badSize = RenderTarget::create(mArrRT.get(), SingleSub(0, 0),
                        mArrDepthRT.get(), SingleSub(1, 0));
                    if (!CheckCond(T3D_FAILED(ctx->setRenderTarget(badSize.get())), "color/depth mip size mismatch must be rejected"))
                        return false;
                }
                // 负测 5: 两个颜色槽写入别名同一 (level, slice)
                {
                    RenderTextures rts { mArrRT, mArrRT };
                    RenderTargetPtr badAlias = RenderTarget::create(rts, nullptr);
                    badAlias->setColorSubresource(0, SingleSub(1, 1));
                    badAlias->setColorSubresource(1, SingleSub(1, 1));
                    if (!CheckCond(T3D_FAILED(ctx->setRenderTarget(badAlias.get())), "aliased color attachments must be rejected"))
                        return false;
                }

                const uint64_t rejAfter = getMetalDiagnostics(ctx).rejectedAttachments;
                if (!CheckCond(rejAfter >= rejBefore + 6, "rejectedAttachments count did not increment"))
                {
                    return false;
                }

                // 确认所有负测后旧绑定 validRT (mip=2, slice=0) 仍有效可清屏写入特征色
                ctx->clearColor(ColorRGBA(77.0f / 255.0f, 155.0f / 255.0f, 211.0f / 255.0f, 1.0f));
                return true;
            }

            bool recordSRVViewTests(RHIContext *ctx)
            {
                auto drawSample2DArrayTo = [&](const RenderTargetPtr &dstRT,
                    Texture *srcTex, const TextureSubresource &sub,
                    float sliceIndex, float lod) -> bool
                {
                    if (!CheckCond(ctx->setRenderTarget(dstRT.get()) == T3D_OK, "SRV setRenderTarget failed"))
                        return false;
                    ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                    ctx->setScissorRect(0, 0, 8, 8);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));

                    float vsData[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
                    float psData[4] = { sliceIndex, lod, 0.0f, 0.0f };
                    updateCB(ctx, mCBVS, vsData, sizeof(vsData));
                    updateCB(ctx, mCBPS, psData, sizeof(psData));

                    ctx->setBlendState(mBlendOff.get());
                    ctx->setRasterizerState(mRasterNone.get());
                    ctx->setDepthStencilState(mDepthOff.get());
                    ctx->setVertexShader(mFSDepthVS.get());
                    ctx->setPixelShader(mSample2DArrayPS.get());
                    ConstantBuffers cbsV { mCBVS };
                    ConstantBuffers cbsP { mCBPS };
                    ctx->setVSConstantBuffers(0, cbsV);
                    ctx->setPSConstantBuffers(0, cbsP);
                    PixelBuffers pbs { srcTex->getPixelBuffer() };
                    TextureSubresources subs { sub };
                    if (!CheckCond(ctx->setPSPixelBuffers(0, pbs, subs) == T3D_OK, "setPSPixelBuffers failed"))
                        return false;
                    Samplers samps { mPointSampler };
                    ctx->setPSSamplers(0, samps);
                    ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                    return CheckCond(ctx->render(3, 0) == T3D_OK, "SRV draw failed");
                };

                // C1: 全量默认子资源采样 2DArray (slice=3, lod=2)，校验复用原纹理计数
                const uint64_t reuseBefore = getMetalDiagnostics(ctx).srvViewReusesOriginal;
                {
                    RenderTargetPtr rt = RenderTarget::create(mSrvOutRT.get(), nullptr);
                    if (!drawSample2DArrayTo(rt, mSrvArrTex.get(), TextureSubresource{}, 3.0f, 2.0f)) return false;
                }
                if (!CheckCond(getMetalDiagnostics(ctx).srvViewReusesOriginal > reuseBefore,
                    "full subresource SRV should reuse original MTLTexture"))
                {
                    return false;
                }

                // C2: 子集数组视图 (mipLevel=1, mipCount=1, firstSlice=1, sliceCount=2)
                const uint64_t createBefore = getMetalDiagnostics(ctx).srvViewCreations;
                const uint64_t hitBefore = getMetalDiagnostics(ctx).srvViewCacheHits;
                const TextureSubresource subArr = MakeSub(1, 1, 1, 2);
                {
                    RenderTargetPtr rt0 = RenderTarget::create(mSrvOutSubset0.get(), nullptr);
                    if (!drawSample2DArrayTo(rt0, mSrvArrTex.get(), subArr, 0.0f, 0.0f)) return false;

                    RenderTargetPtr rt1 = RenderTarget::create(mSrvOutSubset1.get(), nullptr);
                    if (!drawSample2DArrayTo(rt1, mSrvArrTex.get(), subArr, 1.0f, 0.0f)) return false;
                }
                if (!CheckCond(getMetalDiagnostics(ctx).srvViewCreations == createBefore + 1,
                    "identical subresource SRV should create view only once")
                    || !CheckCond(getMetalDiagnostics(ctx).srvViewCacheHits > hitBefore,
                    "identical subresource SRV should hit view cache on second bind"))
                {
                    return false;
                }

                // C3: 单层子集视图 (mipLevel=2, mipCount=1, firstSlice=2, sliceCount=1) 仍为 texture2d_array
                {
                    RenderTargetPtr rt = RenderTarget::create(mSrvOutSingleArr.get(), nullptr);
                    if (!drawSample2DArrayTo(rt, mSrvArrTex.get(), MakeSub(2, 1, 2, 1), 0.0f, 0.0f)) return false;
                }

                // C4: CubeArray 单面 (firstSlice=5, sliceCount=1, mip=1) 与 6 面子集 (firstSlice=6, sliceCount=6, mip=0)
                {
                    RenderTargetPtr rtFace = RenderTarget::create(mSrvOutCubeFace.get(), nullptr);
                    if (!drawSample2DArrayTo(rtFace, mSrvCubeArrTex.get(), MakeSub(1, 1, 5, 1), 0.0f, 0.0f))
                        return false;

                    RenderTargetPtr rtSub = RenderTarget::create(mSrvOutCubeArrSub.get(), nullptr);
                    // 相对层 3 -> 原面 6+3 = 9, mip 0
                    if (!drawSample2DArrayTo(rtSub, mSrvCubeArrTex.get(), MakeSub(0, 1, 6, 6), 3.0f, 0.0f))
                        return false;
                }

                // C5: VS 子资源 SRV 视图采样 (firstSlice=2, sliceCount=2, mipLevel=1, mipCount=1 -> 相对层 1 = 原层 3 mip 1)
                {
                    RenderTargetPtr rtVS = RenderTarget::create(mSrvOutVS.get(), nullptr);
                    if (!CheckCond(ctx->setRenderTarget(rtVS.get()) == T3D_OK, "VS SRV setRenderTarget failed"))
                        return false;
                    ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                    ctx->setScissorRect(0, 0, 8, 8);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));

                    float vsData[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
                    updateCB(ctx, mCBVS, vsData, sizeof(vsData));
                    ctx->setBlendState(mBlendOff.get());
                    ctx->setRasterizerState(mRasterNone.get());
                    ctx->setDepthStencilState(mDepthOff.get());
                    ctx->setVertexShader(mSampleVS2DArrayVS.get());
                    ctx->setPixelShader(mPassColorPS.get());
                    ConstantBuffers cbsV { mCBVS };
                    ctx->setVSConstantBuffers(0, cbsV);
                    PixelBuffers pbs { mSrvArrTex->getPixelBuffer() };
                    TextureSubresources subs { MakeSub(1, 1, 2, 2) };
                    if (!CheckCond(ctx->setVSPixelBuffers(0, pbs, subs) == T3D_OK, "setVSPixelBuffers failed"))
                        return false;
                    Samplers samps { mPointSampler };
                    ctx->setVSSamplers(0, samps);
                    ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                    if (!CheckCond(ctx->render(3, 0) == T3D_OK, "VS SRV draw failed"))
                        return false;

                    // 解绑 VS 槽位
                    PixelBuffers unbindV { nullptr };
                    TextureSubresources emptySubs;
                    if (!CheckCond(ctx->setVSPixelBuffers(0, unbindV, emptySubs) == T3D_OK, "unbind VS slot failed"))
                        return false;
                }

                // C6: 底层原生纹理替换后旧视图缓存立即失效，不再读出旧色
                {
                    std::vector<uint8_t> redData(8 * 8 * 4 * 2, 0);
                    for (size_t i = 0; i < 8 * 8 * 2; ++i)
                    {
                        redData[i * 4 + 0] = 240; redData[i * 4 + 1] = 10; redData[i * 4 + 2] = 20; redData[i * 4 + 3] = 255;
                    }
                    Texture2DArrayPtr dynTex = T3D_TEXTURE_MGR.createTexture2DArray("Subres_C6_Replace", 8, 8, PixelFormat::E_PF_R8G8B8A8,
                        2, MakeOwnedBuffer(redData.data(), redData.size()), 1, 1, 0, Usage::kStatic, kCPUNone);
                    if (!CheckCond(dynTex != nullptr, "C6 create dynTex failed"))
                        return false;

                    RenderTargetPtr rtTmp = RenderTarget::create(mSrvOutReplaced.get(), nullptr);
                    if (!drawSample2DArrayTo(rtTmp, dynTex.get(), MakeSub(0, 1, 1, 1), 0.0f, 0.0f))
                        return false;

                    // 替换 MetalPixelBuffer2D 底层原生纹理对象为纯青色 (15, 235, 210, 255)
                    RHIResourcePtr rhiRes = dynTex->getPixelBuffer()->getRHIResource();
                    MetalPixelBuffer2D *pb2d = static_cast<MetalPixelBuffer2D *>(rhiRes.get());
                    id<MTLTexture> oldTex = (__bridge id<MTLTexture>)pb2d->getNativeObject();
                    MTLTextureDescriptor *td = [[MTLTextureDescriptor alloc] init];
                    td.textureType = MTLTextureType2DArray;
                    td.pixelFormat = MTLPixelFormatRGBA8Unorm;
                    td.width = 8; td.height = 8; td.mipmapLevelCount = 1; td.arrayLength = 2;
                    td.storageMode = MTLStorageModeShared;
                    td.usage = MTLTextureUsageShaderRead;
                    id<MTLTexture> newTex = [oldTex.device newTextureWithDescriptor:td];
                    if (!CheckCond(newTex != nil, "C6 allocate replacement MTLTexture failed"))
                        return false;
                    std::vector<uint8_t> cyanData(8 * 8 * 4, 0);
                    for (size_t i = 0; i < 8 * 8; ++i)
                    {
                        cyanData[i * 4 + 0] = 15; cyanData[i * 4 + 1] = 235; cyanData[i * 4 + 2] = 210; cyanData[i * 4 + 3] = 255;
                    }
                    for (uint32_t s = 0; s < 2; ++s)
                    {
                        [newTex replaceRegion:MTLRegionMake2D(0, 0, 8, 8) mipmapLevel:0 slice:s
                                    withBytes:cyanData.data() bytesPerRow:8 * 4 bytesPerImage:8 * 8 * 4];
                    }
                    pb2d->setNativeObject((__bridge void *)newTex);
                    if (!CheckCond(pb2d->getViewCache().size() == 0, "view cache must clear on native object replacement"))
                        return false;

                    // 再次以同一子资源采样，应读到新青色
                    if (!drawSample2DArrayTo(rtTmp, dynTex.get(), MakeSub(0, 1, 1, 1), 0.0f, 0.0f))
                        return false;
                }

                // C7: SRV 负测（越界、溢出、长度不匹配、故障注入、维度冲突、可写附件别名）
                const uint64_t rejSrvBefore = getMetalDiagnostics(ctx).rejectedSrvBindings;
                {
                    PixelBuffers pbs { mSrvArrTex->getPixelBuffer() };
                    TextureSubresources badMip { MakeSub(10, 1, 0, 1) };
                    TextureSubresources badSlice { MakeSub(0, 1, 4, 1) };
                    TextureSubresources overflowRange { MakeSub(1, 0xFFFFFFFEu, 0, 1) };
                    TextureSubresources mismatchLen { TextureSubresource{}, TextureSubresource{} };
                    if (!CheckCond(T3D_FAILED(ctx->setPSPixelBuffers(0, pbs, badMip)), "out-of-range SRV mip must fail")
                        || !CheckCond(T3D_FAILED(ctx->setPSPixelBuffers(0, pbs, badSlice)), "out-of-range SRV slice must fail")
                        || !CheckCond(T3D_FAILED(ctx->setPSPixelBuffers(0, pbs, overflowRange)), "overflow SRV range must fail")
                        || !CheckCond(T3D_FAILED(ctx->setPSPixelBuffers(0, pbs, mismatchLen)), "subresources length mismatch must fail"))
                    {
                        return false;
                    }

                    // 故障注入视图创建失败，绝不退回整图
                    MetalFaultInjectionConfig fi {};
                    fi.failTextureViewCreation = true;
                    setMetalFaultInjection(ctx, fi);
                    TextureSubresources validSub { MakeSub(0, 1, 1, 1) };
                    if (!CheckCond(T3D_FAILED(ctx->setPSPixelBuffers(0, pbs, validSub)),
                        "injected view creation failure must fail without fallback"))
                    {
                        return false;
                    }

                    // 维度冲突 1: 2DArray 单层子集视图（应为 texture2d_array）绑给声明 texture2d 的 shader
                    RenderTargetPtr rtErr = RenderTarget::create(mSrvOutRT.get(), nullptr);
                    ctx->setRenderTarget(rtErr.get());
                    ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                    ctx->setScissorRect(0, 0, 8, 8);
                    ctx->setVertexShader(mFSDepthVS.get());
                    ctx->setPixelShader(mSample2DPS.get());
                    Samplers samps { mPointSampler };
                    ctx->setPSSamplers(0, samps);
                    if (!CheckCond(ctx->setPSPixelBuffers(0, pbs, validSub) == T3D_OK, "stage 2DArray view before dim check"))
                        return false;
                    if (!CheckCond(T3D_FAILED(ctx->render(3, 0)),
                        "2DArray single-slice view bound to texture2d shader must be rejected"))
                    {
                        return false;
                    }

                    // 维度冲突 2: CubeArray 6 面子集（应为 texture2d_array）绑给声明 texturecube_array 的 shader
                    ctx->setPixelShader(mSampleCubeArrayPS.get());
                    PixelBuffers cubeArrPBs { mSrvCubeArrTex->getPixelBuffer() };
                    TextureSubresources cube6Sub { MakeSub(0, 1, 6, 6) };
                    if (!CheckCond(ctx->setPSPixelBuffers(0, cubeArrPBs, cube6Sub) == T3D_OK, "stage CubeArray 6-slice view"))
                        return false;
                    if (!CheckCond(T3D_FAILED(ctx->render(3, 0)),
                        "CubeArray 6-slice subset bound to texturecube_array shader must be rejected"))
                    {
                        return false;
                    }

                    // 可写附件别名检查：将当前 RT 的 mSrvOutRT 通过显式子资源绑作 SRV 必须被拒绝
                    ctx->setPixelShader(mSample2DPS.get());
                    PixelBuffers selfPBs { mSrvOutRT->getPixelBuffer() };
                    TextureSubresources selfSub { MakeSub(0, 1, 0, 1) };
                    if (!CheckCond(ctx->setPSPixelBuffers(0, selfPBs, selfSub) == T3D_OK, "stage self attachment before draw"))
                        return false;
                    if (!CheckCond(T3D_FAILED(ctx->render(3, 0)),
                        "sampling active writable render attachment via subresource view must be rejected"))
                    {
                        return false;
                    }

                    // 清理 PS 绑定槽位
                    PixelBuffers unbindP { nullptr };
                    TextureSubresources emptySubs;
                    ctx->setPSPixelBuffers(0, unbindP, emptySubs);
                }

                if (!CheckCond(getMetalDiagnostics(ctx).rejectedSrvBindings >= rejSrvBefore + 8,
                    "rejectedSrvBindings count did not increment as expected"))
                {
                    return false;
                }

                return true;
            }

            bool recordMultiSliceBlitTests(RHIContext *ctx)
            {
                auto clearAllSlices = [&](const RenderTexturePtr &rtTex, uint32_t sliceCount) -> bool {
                    for (uint32_t s = 0; s < sliceCount; ++s)
                    {
                        RenderTargetPtr rt = RenderTarget::create(rtTex.get(), SingleSub(0, s), nullptr, TextureSubresource{});
                        if (!CheckCond(ctx->setRenderTarget(rt.get()) == T3D_OK, "clearAllSlices setRT failed"))
                            return false;
                        ctx->clearColor(ColorRGBA(25.0f / 255.0f, 35.0f / 255.0f, 45.0f / 255.0f, 1.0f));
                    }
                    return true;
                };

                if (!clearAllSlices(mBlitArrDst, 4)
                    || !clearAllSlices(mBlitScaleArrDst, 4)
                    || !clearAllSlices(mBlitCubeDst, 6)
                    || !clearAllSlices(mBlitCubeArrDst, 12))
                {
                    return false;
                }

                const uint64_t slicePassesBefore = getMetalDiagnostics(ctx).blitSlicePasses;

                // D1: 2DArray 非零起点连续多层原生 Blit: src mip1 slices [1,3) -> dst mip0 slices [2,4)
                if (!CheckCond(ctx->blit(mBlitArrSrc.get(), mBlitArrDst.get(),
                        Vector3::ZERO, Vector3(8, 8, 1), Vector3::ZERO,
                        MakeSub(1, 1, 1, 2), MakeSub(0, 1, 2, 2)) == T3D_OK,
                    "D1 2DArray native multi-slice blit failed"))
                {
                    return false;
                }

                // D2: 2DArray 非零起点连续多层缩放跨格式 Blit (32x32 RGBA16F -> 16x16 RGBA8): src [1,4) -> dst [1,4)
                if (!CheckCond(ctx->blit(mBlitScaleArrSrc.get(), mBlitScaleArrDst.get(),
                        Vector3::ZERO, Vector3::ZERO, Vector3::ZERO,
                        MakeSub(0, 1, 1, 3), MakeSub(0, 1, 1, 3)) == T3D_OK,
                    "D2 2DArray scaled cross-format multi-slice blit failed"))
                {
                    return false;
                }

                // D3: Cube 全 6 面缩放跨格式 Blit (32x32 RGBA16F -> 16x16 RGBA8)
                if (!CheckCond(ctx->blit(mBlitCubeSrc.get(), mBlitCubeDst.get(),
                        Vector3::ZERO, Vector3::ZERO, Vector3::ZERO,
                        MakeSub(0, 1, 0, 6), MakeSub(0, 1, 0, 6)) == T3D_OK,
                    "D3 Cube 6-face scaled cross-format blit failed"))
                {
                    return false;
                }

                // D4: CubeArray 非零起点连续 4 面缩放跨格式 Blit: src [4,8) -> dst [5,9)
                if (!CheckCond(ctx->blit(mBlitCubeArrSrc.get(), mBlitCubeArrDst.get(),
                        Vector3::ZERO, Vector3::ZERO, Vector3::ZERO,
                        MakeSub(0, 1, 4, 4), MakeSub(0, 1, 5, 4)) == T3D_OK,
                    "D4 CubeArray non-zero multi-face scaled cross-format blit failed"))
                {
                    return false;
                }

                const uint64_t slicePassesAfter = getMetalDiagnostics(ctx).blitSlicePasses;
                if (!CheckCond(slicePassesAfter >= slicePassesBefore + (2 + 3 + 6 + 4),
                    "blitSlicePasses did not account for all blitted slices"))
                {
                    return false;
                }

                // D5: 负测（sliceCount 不匹配、故障注入渲染 encoder 失败）
                if (!CheckCond(T3D_FAILED(ctx->blit(mBlitScaleArrSrc.get(), mBlitScaleArrDst.get(),
                        Vector3::ZERO, Vector3::ZERO, Vector3::ZERO,
                        MakeSub(0, 1, 0, 2), MakeSub(0, 1, 0, 3))),
                    "mismatched sliceCount blit must be rejected"))
                {
                    return false;
                }

                MetalFaultInjectionConfig fi {};
                fi.failRenderEncoder = true;
                setMetalFaultInjection(ctx, fi);
                if (!CheckCond(T3D_FAILED(ctx->blit(mBlitScaleArrSrc.get(), mBlitScaleArrDst.get(),
                        Vector3::ZERO, Vector3::ZERO, Vector3::ZERO,
                        MakeSub(0, 1, 0, 2), MakeSub(0, 1, 0, 2))),
                    "injected render blit encoder failure must stop and return error"))
                {
                    return false;
                }

                return true;
            }

            bool recordGenerateMipsTests(RHIContext *ctx)
            {
                // E1: 2DArray 3 层 mip 0 绘制不同 2x2 棋盘格，然后在帧内调用 generateMips
                const float arrColA[3][4] = {
                    { 1.0f, 0.0f, 0.0f, 1.0f },
                    { 0.0f, 1.0f, 0.0f, 1.0f },
                    { 1.0f, 1.0f, 1.0f, 1.0f }
                };
                const float arrColB[3][4] = {
                    { 0.0f, 0.0f, 0.0f, 1.0f },
                    { 0.0f, 0.0f, 1.0f, 1.0f },
                    { 1.0f, 0.0f, 0.0f, 1.0f }
                };
                for (uint32_t s = 0; s < 3; ++s)
                {
                    RenderTargetPtr rt = RenderTarget::create(mGenMipArrRT.get(), SingleSub(0, s), nullptr, TextureSubresource{});
                    if (!CheckCond(ctx->setRenderTarget(rt.get()) == T3D_OK, "E1 setRT failed"))
                        return false;
                    ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                    ctx->setScissorRect(0, 0, 32, 32);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    drawChecker(ctx, arrColA[s], arrColB[s]);
                }

                const uint64_t genBefore = getMetalDiagnostics(ctx).generateMipsCalls;
                if (!CheckCond(ctx->generateMips(mGenMipArrRT->getPixelBuffer()) == T3D_OK,
                    "E1 in-frame generateMips on 2DArray failed"))
                {
                    return false;
                }
                if (!CheckCond(getMetalDiagnostics(ctx).generateMipsCalls == genBefore + 1,
                    "generateMipsCalls did not increment for in-frame call"))
                {
                    return false;
                }

                // E2: Cube 6 个面 mip 0 渲染不同棋盘格，留待 verify（帧外）执行 generateMips
                for (uint32_t f = 0; f < 6; ++f)
                {
                    RenderTargetPtr rt = RenderTarget::create(mGenMipCubeRT.get(), SingleSub(0, f), nullptr, TextureSubresource{});
                    if (!CheckCond(ctx->setRenderTarget(rt.get()) == T3D_OK, "E2 setRT failed"))
                        return false;
                    ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                    ctx->setScissorRect(0, 0, 32, 32);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    const float cA[4] = { (40.0f + f * 40.0f) / 255.0f, 0.0f, 0.0f, 1.0f };
                    const float cB[4] = { 0.0f, (240.0f - f * 36.0f) / 255.0f, (20.0f + f * 40.0f) / 255.0f, 1.0f };
                    drawChecker(ctx, cA, cB);
                }

                return true;
            }

            bool verifyAttachmentResults(RHIContext *ctx)
            {
                std::vector<uint8_t> px;

                // B1: mArrRT mip=1 (16x16), slice=2 -> 左半区红色 (230,30,20), 右半区黄色 (250,240,10)
                id<MTLTexture> arrTex = GetMTLTex(mArrRT.get());
                if (!CheckCond(ReadbackNativeTexture(ctx, arrTex, 1, 2, 4, px), "B1 readback mip1 slice2 failed"))
                    return false;
                if (!CheckPixelRGBA(px, 16, 3, 8, 230, 30, 20, 255, 2, "B1 left half red mismatch")
                    || !CheckPixelRGBA(px, 16, 12, 8, 250, 240, 10, 255, 2, "B1 right half yellow mismatch"))
                {
                    return false;
                }
                for (uint32_t s : { 0u, 1u, 3u })
                {
                    if (!CheckCond(ReadbackNativeTexture(ctx, arrTex, 1, s, 4, px), "B1 readback adj slice failed"))
                        return false;
                    if (!CheckPixelRGBA(px, 16, 4, 4, 10, 20, 240, 255, 2, "B1 adj slice corrupted"))
                        return false;
                }
                if (!CheckCond(ReadbackNativeTexture(ctx, arrTex, 0, 2, 4, px), "B1 readback mip0 slice2 failed")
                    || !CheckPixelRGBA(px, 32, 8, 8, 10, 20, 240, 255, 2, "B1 mip0 slice2 corrupted"))
                {
                    return false;
                }
                if (!CheckCond(ReadbackNativeTexture(ctx, arrTex, 2, 2, 4, px), "B1 readback mip2 slice2 failed")
                    || !CheckPixelRGBA(px, 8, 4, 4, 10, 20, 240, 255, 2, "B1 mip2 slice2 corrupted"))
                {
                    return false;
                }
                if (!CheckCond(ReadbackNativeTexture(ctx, arrTex, 2, 0, 4, px), "B4 readback validRT failed")
                    || !CheckPixelRGBA(px, 8, 4, 4, 77, 155, 211, 255, 2, "B4 validRT after rejected binds mismatch"))
                {
                    return false;
                }

                // B2: Cube RT 6 面 mip 0 与 face 3 mip 2
                id<MTLTexture> cubeTex = GetMTLTex(mCubeRT.get());
                for (uint32_t f = 0; f < 6; ++f)
                {
                    if (!CheckCond(ReadbackNativeTexture(ctx, cubeTex, 0, f, 4, px), "B2 readback cube face failed"))
                        return false;
                    if (!CheckPixelRGBA(px, 32, 16, 16,
                        static_cast<uint8_t>(30 + f * 35),
                        static_cast<uint8_t>(210 - f * 25),
                        static_cast<uint8_t>(40 + f * 30), 255, 2, "B2 cube face mip0 mismatch"))
                    {
                        return false;
                    }
                }
                if (!CheckCond(ReadbackNativeTexture(ctx, cubeTex, 2, 3, 4, px), "B2 readback cube face3 mip2 failed")
                    || !CheckPixelRGBA(px, 8, 4, 4, 180, 50, 220, 255, 2, "B2 cube face3 mip2 mismatch"))
                {
                    return false;
                }

                // B3: 纯深度附件 mip=1 (16x16), slice=1 左半 0.35, 右半 0.80；邻层 slice=0/2 为 0.90
                id<MTLTexture> dOnlyTex = GetMTLTex(mDepthOnlyArrRT.get());
                if (!CheckCond(ReadbackNativeTexture(ctx, dOnlyTex, 1, 1, 4, px), "B3 readback depth-only slice1 failed"))
                    return false;
                float dLeft = 0.0f, dRight = 0.0f;
                memcpy(&dLeft, px.data() + (8 * 16 + 3) * 4, sizeof(float));
                memcpy(&dRight, px.data() + (8 * 16 + 12) * 4, sizeof(float));
                if (!CheckNearF32(dLeft, 0.35f, 0.01f, "B3 depth-only left half mismatch")
                    || !CheckNearF32(dRight, 0.80f, 0.01f, "B3 depth-only right half mismatch"))
                {
                    return false;
                }
                for (uint32_t s : { 0u, 2u })
                {
                    if (!CheckCond(ReadbackNativeTexture(ctx, dOnlyTex, 1, s, 4, px), "B3 readback depth adj slice failed"))
                        return false;
                    float dAdj = 0.0f;
                    memcpy(&dAdj, px.data() + (8 * 16 + 3) * 4, sizeof(float));
                    if (!CheckNearF32(dAdj, 0.90f, 0.01f, "B3 depth-only adj slice corrupted"))
                        return false;
                }

                return true;
            }

            bool verifySRVViewResults(RHIContext *ctx)
            {
                std::vector<uint8_t> px;
                auto checkOut = [&](const RenderTexturePtr &rt, uint8_t r, uint8_t g, uint8_t b, const char *msg) -> bool {
                    if (!CheckCond(ReadbackNativeTexture(ctx, GetMTLTex(rt.get()), 0, 0, 4, px), msg))
                        return false;
                    return CheckPixelRGBA(px, 8, 4, 4, r, g, b, 255, 2, msg);
                };

                if (!checkOut(mSrvOutRT, 40 + 3 * 50, 30 + 2 * 80, 220 - 3 * 40 - 2 * 30, "C1 full SRV mismatch")) return false;
                if (!checkOut(mSrvOutSubset0, 40 + 1 * 50, 30 + 1 * 80, 220 - 1 * 40 - 1 * 30, "C2 subset slice0 mismatch")) return false;
                if (!checkOut(mSrvOutSubset1, 40 + 2 * 50, 30 + 1 * 80, 220 - 2 * 40 - 1 * 30, "C2 subset slice1 mismatch")) return false;
                if (!checkOut(mSrvOutSingleArr, 40 + 2 * 50, 30 + 2 * 80, 220 - 2 * 40 - 2 * 30, "C3 single-slice array view mismatch")) return false;

                if (!checkOut(mSrvOutCubeFace, 20 + 5 * 18, 200 - 5 * 12, 60 + 1 * 120, "C4 cube single face view mismatch")) return false;
                if (!checkOut(mSrvOutCubeArrSub, 20 + 9 * 18, 200 - 9 * 12, 60 + 0 * 120, "C4 cubeArray 6-slice subset mismatch")) return false;

                if (!checkOut(mSrvOutVS, 40 + 3 * 50, 30 + 1 * 80, 220 - 3 * 40 - 1 * 30, "C5 VS subresource SRV mismatch")) return false;
                if (!checkOut(mSrvOutReplaced, 15, 235, 210, "C6 replaced native texture view invalidation mismatch")) return false;

                return true;
            }

            bool verifyMultiSliceBlitResults(RHIContext *ctx)
            {
                std::vector<uint8_t> px;

                id<MTLTexture> d1Tex = GetMTLTex(mBlitArrDst.get());
                for (uint32_t s = 0; s < 2; ++s)
                {
                    if (!CheckCond(ReadbackNativeTexture(ctx, d1Tex, 0, s, 4, px), "D1 readback untouched slice failed")
                        || !CheckPixelRGBA(px, 8, 4, 4, 25, 35, 45, 255, 2, "D1 untouched slice corrupted"))
                    {
                        return false;
                    }
                }
                for (uint32_t i = 0; i < 2; ++i)
                {
                    const uint32_t srcS = 1 + i;
                    const uint32_t dstS = 2 + i;
                    if (!CheckCond(ReadbackNativeTexture(ctx, d1Tex, 0, dstS, 4, px), "D1 readback blitted slice failed")
                        || !CheckPixelRGBA(px, 8, 4, 4,
                            static_cast<uint8_t>(30 + srcS * 60),
                            static_cast<uint8_t>(220 - srcS * 40),
                            static_cast<uint8_t>(50 + 1 * 140), 255, 2, "D1 blitted slice mismatch"))
                    {
                        return false;
                    }
                }

                auto verifyQuadrantSlice = [&](id<MTLTexture> tex, uint32_t dstS, uint32_t srcS, const char *label) -> bool {
                    if (!CheckCond(ReadbackNativeTexture(ctx, tex, 0, dstS, 4, px), label))
                        return false;
                    const float base = 0.15f + 0.06f * static_cast<float>(srcS);
                    const uint8_t b8 = static_cast<uint8_t>(std::lround(base * 255.0f));
                    const uint8_t hi = static_cast<uint8_t>(std::lround(0.9f * 255.0f));
                    const uint8_t lo = static_cast<uint8_t>(std::lround(0.1f * 255.0f));
                    return CheckPixelRGBA(px, 16, 3, 3, b8, hi, lo, 255, 4, label)
                        && CheckPixelRGBA(px, 16, 12, 3, hi, b8, lo, 255, 4, label)
                        && CheckPixelRGBA(px, 16, 3, 12, lo, b8, hi, 255, 4, label)
                        && CheckPixelRGBA(px, 16, 12, 12, hi, hi, b8, 255, 4, label);
                };

                id<MTLTexture> d2Tex = GetMTLTex(mBlitScaleArrDst.get());
                if (!CheckCond(ReadbackNativeTexture(ctx, d2Tex, 0, 0, 4, px), "D2 readback slice 0 failed")
                    || !CheckPixelRGBA(px, 16, 4, 4, 25, 35, 45, 255, 2, "D2 slice 0 sentinel corrupted"))
                {
                    return false;
                }
                for (uint32_t i = 0; i < 3; ++i)
                {
                    if (!verifyQuadrantSlice(d2Tex, 1 + i, 1 + i, "D2 2DArray scaled cross-format quadrant mismatch"))
                        return false;
                }

                id<MTLTexture> d3Tex = GetMTLTex(mBlitCubeDst.get());
                for (uint32_t f = 0; f < 6; ++f)
                {
                    if (!verifyQuadrantSlice(d3Tex, f, f, "D3 Cube scaled cross-format face quadrant mismatch"))
                        return false;
                }

                id<MTLTexture> d4Tex = GetMTLTex(mBlitCubeArrDst.get());
                for (uint32_t f = 0; f < 12; ++f)
                {
                    if (f >= 5 && f < 9)
                    {
                        const uint32_t srcF = 4 + (f - 5);
                        if (!verifyQuadrantSlice(d4Tex, f, srcF, "D4 CubeArray scaled cross-format face quadrant mismatch"))
                            return false;
                    }
                    else
                    {
                        if (!CheckCond(ReadbackNativeTexture(ctx, d4Tex, 0, f, 4, px), "D4 readback sentinel face failed")
                            || !CheckPixelRGBA(px, 16, 8, 8, 25, 35, 45, 255, 2, "D4 sentinel face corrupted"))
                        {
                            return false;
                        }
                    }
                }

                return true;
            }

            bool verifyGenerateMipsResults(RHIContext *ctx)
            {
                const uint64_t oofBefore = getMetalDiagnostics(ctx).generateMipsOutOfFrameCommits;
                if (!CheckCond(ctx->generateMips(mGenMipCubeRT->getPixelBuffer()) == T3D_OK,
                    "E2 out-of-frame generateMips on Cube failed"))
                {
                    return false;
                }
                if (!CheckCond(getMetalDiagnostics(ctx).generateMipsOutOfFrameCommits == oofBefore + 1,
                    "generateMipsOutOfFrameCommits did not increment"))
                {
                    return false;
                }

                std::vector<uint8_t> px;

                id<MTLTexture> arrTex = GetMTLTex(mGenMipArrRT.get());
                const uint8_t expArrA[3][3] = { {255, 0, 0}, {0, 255, 0}, {255, 255, 255} };
                const uint8_t expArrB[3][3] = { {0, 0, 0}, {0, 0, 255}, {255, 0, 0} };
                for (uint32_t s = 0; s < 3; ++s)
                {
                    if (!CheckCond(ReadbackNativeTexture(ctx, arrTex, 0, s, 4, px), "E1 readback mip0 failed")
                        || !CheckPixelRGBA(px, 32, 0, 0, expArrA[s][0], expArrA[s][1], expArrA[s][2], 255, 2, "E1 mip0 checker A altered")
                        || !CheckPixelRGBA(px, 32, 1, 0, expArrB[s][0], expArrB[s][1], expArrB[s][2], 255, 2, "E1 mip0 checker B altered"))
                    {
                        return false;
                    }
                    if (!CheckCond(ReadbackNativeTexture(ctx, arrTex, 5, s, 4, px), "E1 readback top mip failed")
                        || !CheckPixelRGBA(px, 1, 0, 0,
                            static_cast<uint8_t>((expArrA[s][0] + expArrB[s][0]) / 2),
                            static_cast<uint8_t>((expArrA[s][1] + expArrB[s][1]) / 2),
                            static_cast<uint8_t>((expArrA[s][2] + expArrB[s][2]) / 2), 255, 4, "E1 top mip average mismatch"))
                    {
                        return false;
                    }
                }

                id<MTLTexture> cubeTex = GetMTLTex(mGenMipCubeRT.get());
                for (uint32_t f = 0; f < 6; ++f)
                {
                    const uint8_t rA = static_cast<uint8_t>(40 + f * 40);
                    const uint8_t gB = static_cast<uint8_t>(240 - f * 36);
                    const uint8_t bB = static_cast<uint8_t>(20 + f * 40);
                    if (!CheckCond(ReadbackNativeTexture(ctx, cubeTex, 0, f, 4, px), "E2 readback mip0 failed")
                        || !CheckPixelRGBA(px, 32, 0, 0, rA, 0, 0, 255, 2, "E2 mip0 checker A altered")
                        || !CheckPixelRGBA(px, 32, 1, 0, 0, gB, bB, 255, 2, "E2 mip0 checker B altered"))
                    {
                        return false;
                    }
                    if (!CheckCond(ReadbackNativeTexture(ctx, cubeTex, 5, f, 4, px), "E2 readback top mip failed")
                        || !CheckPixelRGBA(px, 1, 0, 0,
                            static_cast<uint8_t>(rA / 2),
                            static_cast<uint8_t>(gB / 2),
                            static_cast<uint8_t>(bB / 2), 255, 4, "E2 top mip average mismatch"))
                    {
                        return false;
                    }
                }

                const uint64_t rejBefore = getMetalDiagnostics(ctx).generateMipsRejectedCalls;
                if (!CheckCond(T3D_FAILED(ctx->generateMips(mNoGenMipRT->getPixelBuffer())), "generateMips without flag must fail")
                    || !CheckCond(T3D_FAILED(ctx->generateMips(mSingleMipRT->getPixelBuffer())), "generateMips on 1-mip RT must fail")
                    || !CheckCond(T3D_FAILED(ctx->generateMips(mSrvArrTex->getPixelBuffer())), "generateMips on non-RT must fail"))
                {
                    return false;
                }

                MetalFaultInjectionConfig fi {};
                fi.failTextureBlitEncoder = true;
                setMetalFaultInjection(ctx, fi);
                if (!CheckCond(T3D_FAILED(ctx->generateMips(mGenMipArrRT->getPixelBuffer())),
                    "generateMips injected blit encoder failure must fail"))
                {
                    return false;
                }

                if (!CheckCond(getMetalDiagnostics(ctx).generateMipsRejectedCalls >= rejBefore + 4,
                    "generateMipsRejectedCalls did not increment as expected"))
                {
                    return false;
                }

                return true;
            }

            ShaderVariantPtr        mFSDepthVS;
            ShaderVariantPtr        mSolidPS;
            ShaderVariantPtr        mCheckerPS;
            ShaderVariantPtr        mDepthOnlyPS;
            ShaderVariantPtr        mSample2DArrayPS;
            ShaderVariantPtr        mSample2DPS;
            ShaderVariantPtr        mSampleCubeArrayPS;
            ShaderVariantPtr        mSampleVS2DArrayVS;
            ShaderVariantPtr        mPassColorPS;

            BlendStatePtr           mBlendOff;
            RasterizerStatePtr      mRasterNone;
            DepthStencilStatePtr    mDepthOff;
            DepthStencilStatePtr    mDepthLessEqual;
            SamplerStatePtr         mPointSampler;
            ConstantBufferPtr       mCBVS;
            ConstantBufferPtr       mCBPS;

            RenderTexturePtr        mArrRT;
            RenderTexturePtr        mArrDepthRT;
            RenderTexturePtr        mCubeRT;
            RenderTexturePtr        mDepthOnlyArrRT;

            Texture2DArrayPtr       mSrvArrTex;
            CubemapArrayPtr         mSrvCubeArrTex;
            RenderTexturePtr        mSrvOutRT;
            RenderTexturePtr        mSrvOutSubset0;
            RenderTexturePtr        mSrvOutSubset1;
            RenderTexturePtr        mSrvOutSingleArr;
            RenderTexturePtr        mSrvOutCubeFace;
            RenderTexturePtr        mSrvOutCubeArrSub;
            RenderTexturePtr        mSrvOutVS;
            RenderTexturePtr        mSrvOutReplaced;

            Texture2DArrayPtr       mBlitArrSrc;
            RenderTexturePtr        mBlitArrDst;
            Texture2DArrayPtr       mBlitScaleArrSrc;
            RenderTexturePtr        mBlitScaleArrDst;
            CubemapPtr              mBlitCubeSrc;
            RenderTexturePtr        mBlitCubeDst;
            CubemapArrayPtr         mBlitCubeArrSrc;
            RenderTexturePtr        mBlitCubeArrDst;

            RenderTexturePtr        mGenMipArrRT;
            RenderTexturePtr        mGenMipCubeRT;
            RenderTexturePtr        mNoGenMipRT;
            RenderTexturePtr        mSingleMipRT;
        };
    }

    std::unique_ptr<IMetalProbeCase> createSubresourcesProbeCase()
    {
        return std::make_unique<SubresourcesProbeCase>();
    }
}
