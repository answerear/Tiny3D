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
#error "CaseDynamicWrite.mm must be compiled with ARC (-fobjc-arc)"
#endif

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        constexpr uint32_t kRTSize = 64;
        constexpr double   kRequiredRunSeconds = 60.5;

        double NowSec()
        {
            using Clock = std::chrono::steady_clock;
            return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
        }

        bool CheckCond(bool cond, const char *msg)
        {
            if (!cond)
            {
                fprintf(stderr, "[dynamic-write FAIL] %s\n", msg);
                return false;
            }
            return true;
        }

        bool ReadbackRGBA8(RHIContext *ctx, RenderTexture *rt, std::vector<uint8_t> &outPixels)
        {
            if (ctx == nullptr || rt == nullptr || rt->getPixelBuffer() == nullptr
                || rt->getPixelBuffer()->getRHIResource() == nullptr)
            {
                return false;
            }

            void *nativeTex = rt->getPixelBuffer()->getRHIResource()->getNativeObject();
            void *nativeQueue = getMetalCommandQueue(ctx);
            if (nativeTex == nullptr || nativeQueue == nullptr)
            {
                return false;
            }

            id<MTLTexture> tex = (__bridge id<MTLTexture>)nativeTex;
            id<MTLDevice> device = tex.device;
            id<MTLCommandQueue> queue = (__bridge id<MTLCommandQueue>)nativeQueue;
            if (device == nil)
            {
                return false;
            }

            const NSUInteger w = tex.width;
            const NSUInteger h = tex.height;
            const NSUInteger bytesPerRow = ((w * 4 + 255) / 256) * 256;
            const NSUInteger totalBytes = bytesPerRow * h;

            id<MTLBuffer> staging = [device newBufferWithLength:totalBytes
                options:MTLResourceStorageModeShared];
            if (staging == nil)
            {
                return false;
            }

            id<MTLCommandBuffer> cb = [queue commandBuffer];
            id<MTLBlitCommandEncoder> blit = [cb blitCommandEncoder];
            [blit copyFromTexture:tex
                      sourceSlice:0
                      sourceLevel:0
                     sourceOrigin:MTLOriginMake(0, 0, 0)
                       sourceSize:MTLSizeMake(w, h, 1)
                         toBuffer:staging
                destinationOffset:0
           destinationBytesPerRow:bytesPerRow
         destinationBytesPerImage:totalBytes];
            [blit endEncoding];
            [cb commit];
            [cb waitUntilCompleted];

            if (cb.status != MTLCommandBufferStatusCompleted)
            {
                fprintf(stderr, "[dynamic-write FAIL] readback status=%ld\n", (long)cb.status);
                return false;
            }

            outPixels.resize(w * h * 4);
            const uint8_t *src = static_cast<const uint8_t *>([staging contents]);
            for (NSUInteger y = 0; y < h; ++y)
            {
                memcpy(outPixels.data() + y * w * 4, src + y * bytesPerRow, w * 4);
            }
            return true;
        }

        bool CheckPixelNear(const std::vector<uint8_t> &pixels, uint32_t w,
            uint32_t x, uint32_t y, uint8_t er, uint8_t eg, uint8_t eb, uint8_t ea,
            uint8_t tol, const char *label)
        {
            const size_t idx = (static_cast<size_t>(y) * w + x) * 4;
            if (idx + 3 >= pixels.size())
            {
                fprintf(stderr, "[dynamic-write FAIL] %s pixel out of range (%u,%u)\n", label, x, y);
                return false;
            }
            const uint8_t r = pixels[idx + 0];
            const uint8_t g = pixels[idx + 1];
            const uint8_t b = pixels[idx + 2];
            const uint8_t a = pixels[idx + 3];
            if (std::abs(int(r) - int(er)) > tol
                || std::abs(int(g) - int(eg)) > tol
                || std::abs(int(b) - int(eb)) > tol
                || std::abs(int(a) - int(ea)) > tol)
            {
                fprintf(stderr,
                    "[dynamic-write FAIL] %s at (%u,%u): got=(%u,%u,%u,%u) expected=(%u,%u,%u,%u) tol=%u\n",
                    label, x, y, r, g, b, a, er, eg, eb, ea, tol);
                return false;
            }
            return true;
        }

        const char *kDynVS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct DynParams\n"
            "{\n"
            "    float4 baseColor;\n"
            "    float4 addColor;\n"
            "    float4 offsetXY;\n"
            "};\n"
            "struct VSIn\n"
            "{\n"
            "    float3 position [[attribute(0)]];\n"
            "    float4 vcolor   [[attribute(1)]];\n"
            "};\n"
            "struct VSOut\n"
            "{\n"
            "    float4 position [[position]];\n"
            "    float4 color;\n"
            "};\n"
            "vertex VSOut main0(\n"
            "    VSIn in [[stage_in]],\n"
            "    constant DynParams &vsParams [[buffer(0)]])\n"
            "{\n"
            "    VSOut out;\n"
            "    out.position = float4(in.position.x + vsParams.offsetXY.x, in.position.y + vsParams.offsetXY.y, in.position.z, 1.0);\n"
            "    out.color = in.vcolor;\n"
            "    return out;\n"
            "}\n";

        const char *kDynPS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct DynParams\n"
            "{\n"
            "    float4 baseColor;\n"
            "    float4 addColor;\n"
            "    float4 offsetXY;\n"
            "};\n"
            "struct PSIn\n"
            "{\n"
            "    float4 position [[position]];\n"
            "    float4 color;\n"
            "};\n"
            "fragment float4 main0(\n"
            "    PSIn in [[stage_in]],\n"
            "    constant DynParams &psParams [[buffer(0)]])\n"
            "{\n"
            "    return float4(\n"
            "        clamp(psParams.baseColor.r + psParams.addColor.r + in.color.r, 0.0, 1.0),\n"
            "        clamp(psParams.baseColor.g + psParams.addColor.g + in.color.g, 0.0, 1.0),\n"
            "        clamp(psParams.baseColor.b + psParams.addColor.b + in.color.b, 0.0, 1.0),\n"
            "        1.0);\n"
            "}\n";

        struct DynVertex
        {
            float x, y, z;
            float r, g, b, a;
        };

        struct DynCBBlock
        {
            float baseColor[4]; // offset 0
            float addColor[4];  // offset 16
            float offsetXY[4];  // offset 32
            uint8_t pad[256 - 48];
        };
        static_assert(sizeof(DynCBBlock) == 256, "DynCBBlock must be 256-byte aligned");

        Buffer MakeViewBuffer(const void *data, size_t bytes)
        {
            Buffer buf;
            buf.Data = const_cast<uint8_t *>(static_cast<const uint8_t *>(data));
            buf.DataSize = bytes;
            return buf;
        }

        void FillQuadVerts(DynVertex out[4], float x0, float x1, float y0, float y1,
            float r, float g, float b)
        {
            out[0] = { x0, y0, 0.5f, r, g, b, 1.0f };
            out[1] = { x1, y0, 0.5f, r, g, b, 1.0f };
            out[2] = { x1, y1, 0.5f, r, g, b, 1.0f };
            out[3] = { x0, y1, 0.5f, r, g, b, 1.0f };
        }

        class CaseDynamicWrite : public IMetalProbeCase
        {
        public:
            const char *getName() const override { return "dynamic-write"; }
            bool isComplete() const override { return mCompleted; }
            double getTimeoutSeconds() const override { return 120.0; }

            TResult setup(RHIContext *ctx) override
            {
                mWindowRT = RenderTarget::create(T3D_AGENT.getDefaultRenderWindow());
                mRTMainTex = T3D_TEXTURE_MGR.createRenderTexture(
                    "DW_Main", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mRTAltTex = T3D_TEXTURE_MGR.createRenderTexture(
                    "DW_Alt", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                if (!CheckCond(mWindowRT != nullptr && mRTMainTex != nullptr && mRTAltTex != nullptr,
                    "create dynamic-write render targets"))
                {
                    return T3D_ERR_FAIL;
                }
                mRTMain = RenderTarget::create(mRTMainTex);
                mRTAlt = RenderTarget::create(mRTAltTex);

                mVS = createCompiledShader(SHADER_STAGE::kVertex, kDynVS);
                mPS = createCompiledShader(SHADER_STAGE::kPixel, kDynPS);
                if (!CheckCond(mVS != nullptr && mPS != nullptr, "compile dynamic-write shaders"))
                {
                    return T3D_ERR_FAIL;
                }

                VertexAttributes attrs(2);
                attrs[0] = VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
                    VertexAttribute::Semantic::E_VAS_POSITION, 0);
                attrs[1] = VertexAttribute(0, 12, VertexAttribute::Type::E_VAT_FLOAT4,
                    VertexAttribute::Semantic::E_VAS_DIFFUSE, 0);
                mVD = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attrs, mVS.get());

                RasterizerDesc rsDesc;
                rsDesc.CullMode = CullingMode::kNone;
                mRS = T3D_RENDER_STATE_MGR.loadRasterizerState(rsDesc);

                DepthStencilDesc dsDesc;
                dsDesc.DepthTestEnable = false;
                dsDesc.DepthWriteEnable = false;
                mDS = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsDesc);

                BlendDesc bdDesc;
                mBS = T3D_RENDER_STATE_MGR.loadBlendState(bdDesc);

                // 动态 VB（8 个顶点，足够容纳双 quad 供不同索引段切换）
                DynVertex initVerts[8] {};
                FillQuadVerts(initVerts, -1.0f, 1.0f, -1.0f, 1.0f, 0.0f, 0.0f, 0.0f);
                mDynVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                    sizeof(DynVertex), 8, makeOwnedBuffer(initVerts, sizeof(initVerts)),
                    MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);

                // 动态 IB（6 个 uint16 索引）
                const uint16_t initIndices[6] = { 0, 1, 2, 0, 2, 3 };
                mDynIB = T3D_RENDER_BUFFER_MGR.loadIndexBuffer(
                    IndexType::E_IT_16BITS, 6, makeOwnedBuffer(initIndices, sizeof(initIndices)),
                    MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);

                // 动态 CB（单块 256 字节）
                DynCBBlock initCB {};
                mDynCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
                    "DynParams", 0, makeOwnedBuffer(&initCB, sizeof(initCB)),
                    MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);

                // 跨帧只读复用 & 256 字节多段偏移 CB（3 * 256 = 768 字节，帧外初始化一次并跨多帧复用）
                DynCBBlock crossBlocks[3] {};
                // slice 0 (offset 0): 纯绿
                crossBlocks[0].baseColor[1] = 1.0f;
                // slice 1 (offset 256): 纯青 (0, 0.5, 1.0)
                crossBlocks[1].baseColor[1] = 0.5f;
                crossBlocks[1].baseColor[2] = 1.0f;
                // slice 2 (offset 512): 纯洋红 (1.0, 0, 0.5)
                crossBlocks[2].baseColor[0] = 1.0f;
                crossBlocks[2].baseColor[2] = 0.5f;
                mCrossFrameCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
                    "DynParams", 0, makeOwnedBuffer(crossBlocks, sizeof(crossBlocks)),
                    MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);

                // 帧外初始化写入一次，验证不在活跃帧期间也可正常 writeBuffer
                {
                    Buffer initWrite;
                    initWrite.Data = reinterpret_cast<uint8_t *>(crossBlocks);
                    initWrite.DataSize = sizeof(crossBlocks);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->writeBuffer(mCrossFrameCB, initWrite, true, 0)),
                        "out-of-frame initial writeBuffer succeeds"))
                    {
                        return T3D_ERR_FAIL;
                    }
                }

                // 用于负例验证的缓冲：kImmutable、无 kCPUWrite
                mImmutableVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                    sizeof(DynVertex), 4, makeOwnedBuffer(initVerts, sizeof(DynVertex) * 4),
                    MemoryType::kVRAM, Usage::kImmutable, kCPUWrite);
                mNoWriteVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                    sizeof(DynVertex), 4, makeOwnedBuffer(initVerts, sizeof(DynVertex) * 4),
                    MemoryType::kVRAM, Usage::kDynamic, kCPUNone);

                if (!CheckCond(mDynVB != nullptr && mDynIB != nullptr && mDynCB != nullptr
                        && mCrossFrameCB != nullptr && mImmutableVB != nullptr && mNoWriteVB != nullptr
                        && mVD != nullptr && mRS != nullptr && mDS != nullptr && mBS != nullptr,
                    "create dynamic-write buffers and states"))
                {
                    return T3D_ERR_FAIL;
                }

                // 运行全量 writeBuffer 权限/偏移/溢出拒绝测试
                if (!runWriteBufferNegativeChecks(ctx))
                {
                    return T3D_ERR_FAIL;
                }

                resetMetalDiagnostics(ctx);
                mStartTime = NowSec();
                return T3D_OK;
            }

            TResult record(RHIContext *ctx) override
            {
                const uint32_t frameIdx = mFrameIndex;

                // 计算本帧随帧号轮换的颜色（确保跨多帧每帧都在变化，绝不静态缓存侥幸通过）
                const uint32_t phase = frameIdx % 3;
                const float rA = (phase == 0) ? 1.0f : (phase == 1 ? 0.25f : 0.50f);
                const float gA = (phase == 1) ? 1.0f : (phase == 2 ? 0.25f : 0.0f);
                const float bA = (phase == 2) ? 1.0f : 0.0f;

                const float rB = (phase == 2) ? 1.0f : 0.0f;
                const float gB = (phase == 0) ? 1.0f : 0.50f;
                const float bB = (phase == 1) ? 1.0f : 0.25f;

                // 局部写 Draw C：在 Draw B 基础上保留 baseColor=(rB,gB,bB) 原值、保留顶点颜色、
                // 仅用 partial write 修改 addColor=(0, 0, 0.5) 与顶点几何到右半区！
                mExpA[0] = static_cast<uint8_t>(std::round(rA * 255.0f));
                mExpA[1] = static_cast<uint8_t>(std::round(gA * 255.0f));
                mExpA[2] = static_cast<uint8_t>(std::round(bA * 255.0f));

                mExpB[0] = static_cast<uint8_t>(std::round(rB * 255.0f));
                mExpB[1] = static_cast<uint8_t>(std::round(gB * 255.0f));
                mExpB[2] = static_cast<uint8_t>(std::round(bB * 255.0f));

                // Draw C 预期颜色：baseColor(保留 B) + addColor(局部写 +0.25R, 0G, +0.25B) + vcolor(保留原顶点 0.25G)
                auto clamp01 = [](float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); };
                mExpC[0] = static_cast<uint8_t>(std::round(clamp01(rB + 0.25f) * 255.0f));
                mExpC[1] = static_cast<uint8_t>(std::round(clamp01(gB + 0.25f) * 255.0f));
                mExpC[2] = static_cast<uint8_t>(std::round(clamp01(bB + 0.25f) * 255.0f));

                // 偶尔在第 30 帧对跨帧只读 CB 的 slice 2 做一次局部修改，其余帧全程只读/跳帧复用
                if (frameIdx == 30 && !mCrossSlice2Updated)
                {
                    const float newAdd[4] = { 0.0f, 0.5f, 0.0f, 0.0f };
                    Buffer patch;
                    patch.Data = const_cast<uint8_t *>(reinterpret_cast<const uint8_t *>(newAdd));
                    patch.DataSize = sizeof(newAdd);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->writeBuffer(mCrossFrameCB, patch, false, 512 + 16)),
                        "partial write cross-frame CB slice 2 at frame 30"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    mCrossSlice2Updated = true;
                }

                // 开始绘制离屏目标
                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTMain)), "bind RTMain")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f))), "clear RTMain"))
                {
                    return T3D_ERR_FAIL;
                }

                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->setRasterizerState(mRS);
                ctx->setDepthStencilState(mDS);
                ctx->setBlendState(mBS);
                ctx->setVertexShader(mVS);
                ctx->setPixelShader(mPS);
                ctx->setVertexDeclaration(mVD);
                ctx->setPrimitiveType(PrimitiveType::kTriangleList);

                // 先绑定动态 VB、IB、CB（后续 Draw A/B/C 均不重调任何 setter！）
                VertexBuffers vbs = { mDynVB };
                VertexStrides strides = { sizeof(DynVertex) };
                VertexOffsets offsets = { 0 };
                ConstantBuffers cbs = { mDynCB };
                ConstantBufferRanges cbRanges = {};
                if (!CheckCond(T3D_SUCCEEDED(ctx->setVertexBuffers(0, vbs, strides, offsets)), "bind DynVB once")
                    || !CheckCond(T3D_SUCCEEDED(ctx->setIndexBuffer(mDynIB)), "bind DynIB once")
                    || !CheckCond(T3D_SUCCEEDED(ctx->setVSConstantBuffers(0, cbs, cbRanges)), "bind VS DynCB once")
                    || !CheckCond(T3D_SUCCEEDED(ctx->setPSConstantBuffers(0, cbs, cbRanges)), "bind PS DynCB once"))
                {
                    return T3D_ERR_FAIL;
                }

                // -------------------------------------------------------------
                // Draw A（左下区 x in [-1, -0.35], y in [-1, 0]）：全量 discard VB/IB/CB
                // -------------------------------------------------------------
                DynVertex vertsA[8] {};
                // 放到顶点槽 0..3，IB 指向 0..3
                FillQuadVerts(&vertsA[0], -1.0f, -0.35f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f);
                const uint16_t idxA[6] = { 0, 1, 2, 0, 2, 3 };
                DynCBBlock cbA {};
                cbA.baseColor[0] = rA;
                cbA.baseColor[1] = gA;
                cbA.baseColor[2] = bA;

                Buffer bVA = MakeViewBuffer(vertsA, sizeof(vertsA));
                Buffer bIA = MakeViewBuffer(idxA, sizeof(idxA));
                Buffer bCA = MakeViewBuffer(&cbA, sizeof(cbA));

                if (!CheckCond(T3D_SUCCEEDED(ctx->writeBuffer(mDynVB, bVA, true, 0)), "Draw A discard VB")
                    || !CheckCond(T3D_SUCCEEDED(ctx->writeBuffer(mDynIB, bIA, true, 0)), "Draw A discard IB")
                    || !CheckCond(T3D_SUCCEEDED(ctx->writeBuffer(mDynCB, bCA, true, 0)), "Draw A discard CB")
                    || !CheckCond(T3D_SUCCEEDED(ctx->render(6, 0, 0)), "Draw A without rebinding"))
                {
                    return T3D_ERR_FAIL;
                }

                // -------------------------------------------------------------
                // Draw B（中下区 x in [-0.30, 0.30], y in [-1, 0]）：同帧再次 discard VB/IB/CB，不重调 setter
                // -------------------------------------------------------------
                DynVertex vertsB[8] {};
                // 放到顶点槽 4..7，IB 改指 4..7（同时验证 IB 动态切换生效）
                // 预先在 vertsB[0..3] 写入顶点颜色 (0, 0.25, 0) 供下面 Draw C 局部写保留检验，
                // 且右边界先设为 0.40（尚未覆盖采样点 x=54 即 NDC +0.69），必须依赖 Draw C 的 VB 局部写扩展到 1.0！
                FillQuadVerts(&vertsB[0], 0.35f, 0.40f, -1.0f, 0.0f, 0.0f, 0.25f, 0.0f);
                FillQuadVerts(&vertsB[4], -0.30f, 0.30f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f);
                const uint16_t idxB[6] = { 4, 5, 6, 4, 6, 7 };
                DynCBBlock cbB {};
                cbB.baseColor[0] = rB;
                cbB.baseColor[1] = gB;
                cbB.baseColor[2] = bB;

                Buffer bVB = MakeViewBuffer(vertsB, sizeof(vertsB));
                Buffer bIB = MakeViewBuffer(idxB, sizeof(idxB));
                Buffer bCB = MakeViewBuffer(&cbB, sizeof(cbB));

                if (!CheckCond(T3D_SUCCEEDED(ctx->writeBuffer(mDynVB, bVB, true, 0)), "Draw B discard VB")
                    || !CheckCond(T3D_SUCCEEDED(ctx->writeBuffer(mDynIB, bIB, true, 0)), "Draw B discard IB")
                    || !CheckCond(T3D_SUCCEEDED(ctx->writeBuffer(mDynCB, bCB, true, 0)), "Draw B discard CB")
                    || !CheckCond(T3D_SUCCEEDED(ctx->render(6, 0, 0)), "Draw B without rebinding"))
                {
                    return T3D_ERR_FAIL;
                }

                // -------------------------------------------------------------
                // Draw C（右下区 x in [0.35, 1.0], y in [-1, 0]）：局部写（discardWholeBuffer=false），不重调 setter
                //   - CB 仅改 offset=16 处的 addColor=(0.25, 0, 0.25)，保留 offset=0 处 baseColor=(rB,gB,bB) 原值
                //   - IB 局部改写 6 个索引切回 0..3（使用 vertsB[0..3] 中保留的 vcolor=(0, 0.25, 0)）
                //   - VB 局部只改第 1、2 个顶点的 x 坐标扩展到 1.0f，同时保留其 y/z 与 vcolor=(0, 0.25, 0)
                // -------------------------------------------------------------
                const float addC[4] = { 0.25f, 0.0f, 0.25f, 0.0f };
                const float patchRightX = 1.0f;
                const uint16_t idxC[6] = { 0, 1, 2, 0, 2, 3 };
                Buffer bCBPartial = MakeViewBuffer(addC, sizeof(addC));
                Buffer bVBPartial = MakeViewBuffer(&patchRightX, sizeof(patchRightX));
                Buffer bIBPartial = MakeViewBuffer(idxC, sizeof(idxC));

                if (!CheckCond(T3D_SUCCEEDED(ctx->writeBuffer(mDynCB, bCBPartial, false, 16)), "Draw C partial CB")
                    || !CheckCond(T3D_SUCCEEDED(ctx->writeBuffer(mDynVB, bVBPartial, false, sizeof(DynVertex) * 1)), "Draw C partial VB v1.x")
                    || !CheckCond(T3D_SUCCEEDED(ctx->writeBuffer(mDynVB, bVBPartial, false, sizeof(DynVertex) * 2)), "Draw C partial VB v2.x")
                    || !CheckCond(T3D_SUCCEEDED(ctx->writeBuffer(mDynIB, bIBPartial, false, 0)), "Draw C partial IB")
                    || !CheckCond(T3D_SUCCEEDED(ctx->render(6, 0, 0)), "Draw C without rebinding"))
                {
                    return T3D_ERR_FAIL;
                }

                // -------------------------------------------------------------
                // Draw D（上半区 y in [0.1, 1.0]）：验证跨帧只读/跳帧复用 + 256 字节 CB 范围偏移叠加
                // -------------------------------------------------------------
                if ((frameIdx % 5) != 4) // 故意每 5 帧跳过 1 帧测试跳帧复用
                {
                    DynVertex vertsD[8] {};
                    FillQuadVerts(&vertsD[0], -1.0f, 0.0f, 0.1f, 1.0f, 0.0f, 0.0f, 0.0f);
                    FillQuadVerts(&vertsD[4],  0.0f, 1.0f, 0.1f, 1.0f, 0.0f, 0.0f, 0.0f);
                    Buffer bVD = MakeViewBuffer(vertsD, sizeof(vertsD));
                    if (!CheckCond(T3D_SUCCEEDED(ctx->writeBuffer(mDynVB, bVD, true, 0)), "Draw D discard VB"))
                        return T3D_ERR_FAIL;

                    // 左上：使用 mCrossFrameCB 偏移 256 字节（slice 1 = (0, 128, 255)）
                    ConstantBuffers crossCBs = { mCrossFrameCB };
                    ConstantBufferRanges rangeSlice1 = { ConstantBufferRange{256, 256} };
                    ctx->setVSConstantBuffers(0, crossCBs, rangeSlice1);
                    ctx->setPSConstantBuffers(0, crossCBs, rangeSlice1);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0, 0)), "Draw D upper-left slice 1 (offset 256)"))
                        return T3D_ERR_FAIL;

                    // 右上：使用 mCrossFrameCB 偏移 512 字节（slice 2 = (255, 0 or 128, 128)），且 IB 指向 4..7
                    Buffer bID2 = MakeViewBuffer(idxB, sizeof(idxB));
                    ctx->writeBuffer(mDynIB, bID2, true, 0);
                    ConstantBufferRanges rangeSlice2 = { ConstantBufferRange{512, 256} };
                    ctx->setVSConstantBuffers(0, crossCBs, rangeSlice2);
                    ctx->setPSConstantBuffers(0, crossCBs, rangeSlice2);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0, 0)), "Draw D upper-right slice 2 (offset 512)"))
                        return T3D_ERR_FAIL;
                }

                ctx->endPass();

                // 同时轻清窗口目标，驱动完整 present + 三帧限流循环
                ctx->setRenderTarget(mWindowRT);
                const float pulse = 0.1f + 0.15f * std::sin(static_cast<float>(frameIdx) * 0.05f);
                ctx->clearColor(ColorRGBA(0.08f, 0.12f + pulse, 0.20f, 1.0f));
                return T3D_OK;
            }

            TResult verify(RHIContext *ctx) override
            {
                const uint32_t frameIdx = mFrameIndex++;
                const double elapsed = NowSec() - mStartTime;
                const bool isLastFrame = (elapsed >= kRequiredRunSeconds && frameIdx >= 40);
                const bool shouldReadback = (frameIdx < 5) || ((frameIdx % 60) == 0) || isLastFrame;

                if (shouldReadback)
                {
                    std::vector<uint8_t> px;
                    if (!CheckCond(ReadbackRGBA8(ctx, mRTMainTex, px), "readback DW_Main"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    // 注意 Metal 纹理 y=0 在顶（NDC y=+1），y=63 在底（NDC y=-1）
                    // 下半区 y in [-1, 0] -> pixel y = 48
                    // x in [-1, -0.35] -> pixel x = 10 (Draw A)
                    // x in [-0.30, 0.30] -> pixel x = 32 (Draw B)
                    // x in [0.35, 1.0] -> pixel x = 54 (Draw C)
                    if (!CheckPixelNear(px, kRTSize, 10, 48, mExpA[0], mExpA[1], mExpA[2], 255, 2, "Draw A discard")
                        || !CheckPixelNear(px, kRTSize, 32, 48, mExpB[0], mExpB[1], mExpB[2], 255, 2, "Draw B discard")
                        || !CheckPixelNear(px, kRTSize, 54, 48, mExpC[0], mExpC[1], mExpC[2], 255, 2, "Draw C partial"))
                    {
                        fprintf(stderr, "[dynamic-write] failed on frame %u (elapsed=%.2fs)\n", frameIdx, elapsed);
                        return T3D_ERR_FAIL;
                    }

                    // 上半区 y in [0.1, 1.0] -> pixel y = 12（未跳帧时检查跨帧只读 CB 偏移 256 / 512）
                    if ((frameIdx % 5) != 4)
                    {
                        const uint8_t expSlice2G = mCrossSlice2Updated ? 128 : 0;
                        if (!CheckPixelNear(px, kRTSize, 16, 12, 0, 128, 255, 255, 2, "CrossFrameCB slice 1 (offset 256)")
                            || !CheckPixelNear(px, kRTSize, 48, 12, 255, expSlice2G, 128, 255, 2, "CrossFrameCB slice 2 (offset 512)"))
                        {
                            fprintf(stderr, "[dynamic-write] CrossFrameCB failed on frame %u\n", frameIdx);
                            return T3D_ERR_FAIL;
                        }
                    }
                    mReadbackChecks++;
                }

                if (!isLastFrame)
                {
                    return T3D_OK;
                }

                // 满 60 秒后：执行重入拒绝 + 4 项故障注入 + 排空核对
                if (!runFaultInjectionAndDrainChecks(ctx))
                {
                    return T3D_ERR_FAIL;
                }

                const MetalDiagnostics diag = getMetalDiagnostics(ctx);
                printf("[dynamic-write] elapsed=%.2fs frames=%u readbacks=%u allocs=%llu partialCopies=%llu acquires=%llu releases=%llu completed=%llu completedErr=%llu availSlots=%u\n",
                    elapsed,
                    mFrameIndex,
                    mReadbackChecks,
                    (unsigned long long)diag.bufferVersionAllocations,
                    (unsigned long long)diag.bufferPartialCopies,
                    (unsigned long long)diag.frameTicketAcquires,
                    (unsigned long long)diag.frameTicketReleases,
                    (unsigned long long)diag.completedCallbacks,
                    (unsigned long long)diag.completedErrorCallbacks,
                    diag.availableFrameSlots);
                fflush(stdout);

                if (!CheckCond(elapsed >= 60.0, "ran continuously for at least 60 seconds")
                    || !CheckCond(mFrameIndex >= 30, "crossed many 3-frame slot cycles")
                    || !CheckCond(diag.bufferVersionAllocations > 0, "bufferVersionAllocations > 0")
                    || !CheckCond(diag.bufferPartialCopies > 0, "bufferPartialCopies > 0")
                    || !CheckCond(diag.availableFrameSlots == kMetalMaxFramesInFlight, "availableFrameSlots == 3")
                    || !CheckCond(diag.frameTicketAcquires == diag.frameTicketReleases, "acquires == releases"))
                {
                    return T3D_ERR_FAIL;
                }

                mCompleted = true;
                return T3D_OK;
            }

            void cleanup() override
            {
                RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
                if (renderer != nullptr && renderer->getContext() != nullptr)
                {
                    setMetalFaultInjection(renderer->getContext(), MetalFaultInjectionConfig{});
                    waitForMetalFramesIdle(renderer->getContext(), 5000);
                }

                mWindowRT = nullptr;
                mRTMain = nullptr;
                mRTAlt = nullptr;
                if (mRTMainTex != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(mRTMainTex);
                    mRTMainTex = nullptr;
                }
                if (mRTAltTex != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(mRTAltTex);
                    mRTAltTex = nullptr;
                }
                mVS = nullptr;
                mPS = nullptr;
                mVD = nullptr;
                mRS = nullptr;
                mDS = nullptr;
                mBS = nullptr;
                mDynVB = nullptr;
                mDynIB = nullptr;
                mDynCB = nullptr;
                mCrossFrameCB = nullptr;
                mImmutableVB = nullptr;
                mNoWriteVB = nullptr;
            }

        private:
            bool runWriteBufferNegativeChecks(RHIContext *ctx)
            {
                uint8_t dummy[64] {};
                Buffer validBuf = MakeViewBuffer(dummy, 16);
                Buffer nullDataBuf = MakeViewBuffer(nullptr, 16);
                Buffer zeroSizeBuf = MakeViewBuffer(dummy, 0);

                auto *dynVBRes = dynamic_cast<MetalVertexBuffer *>(mDynVB->getRHIResource().get());
                auto *immVBRes = dynamic_cast<MetalVertexBuffer *>(mImmutableVB->getRHIResource().get());
                auto *noWriteRes = dynamic_cast<MetalVertexBuffer *>(mNoWriteVB->getRHIResource().get());
                if (!CheckCond(dynVBRes != nullptr && immVBRes != nullptr && noWriteRes != nullptr,
                    "access MetalVertexBuffer version states"))
                {
                    return false;
                }

                const uint64_t dynVerBefore = dynVBRes->getVersion();
                void *dynNativeBefore = dynVBRes->getNativeObject();
                const uint64_t immVerBefore = immVBRes->getVersion();
                const uint64_t noWVerBefore = noWriteRes->getVersion();

                // 1. 空指针
                if (!CheckCond(ctx->writeBuffer(nullptr, validBuf, true, 0) == T3D_ERR_INVALID_POINTER,
                        "writeBuffer(nullptr) returns T3D_ERR_INVALID_POINTER")
                    || !CheckCond(ctx->writeBuffer(mDynVB, nullDataBuf, true, 0) == T3D_ERR_INVALID_POINTER,
                        "writeBuffer(null Data) returns T3D_ERR_INVALID_POINTER"))
                {
                    return false;
                }

                // 2. 0 长度、纹理、kImmutable、无 kCPUWrite、discard 且非零偏移
                if (!CheckCond(ctx->writeBuffer(mDynVB, zeroSizeBuf, true, 0) == T3D_ERR_INVALID_PARAM,
                        "writeBuffer(DataSize==0) returns T3D_ERR_INVALID_PARAM")
                    || !CheckCond(ctx->writeBuffer(mRTMainTex->getPixelBuffer(), validBuf, true, 0) == T3D_ERR_INVALID_PARAM,
                        "writeBuffer(texture) returns T3D_ERR_INVALID_PARAM")
                    || !CheckCond(ctx->writeBuffer(mImmutableVB, validBuf, true, 0) == T3D_ERR_INVALID_PARAM,
                        "writeBuffer(kImmutable) returns T3D_ERR_INVALID_PARAM")
                    || !CheckCond(ctx->writeBuffer(mNoWriteVB, validBuf, true, 0) == T3D_ERR_INVALID_PARAM,
                        "writeBuffer(without kCPUWrite) returns T3D_ERR_INVALID_PARAM")
                    || !CheckCond(ctx->writeBuffer(mDynVB, validBuf, true, 4) == T3D_ERR_INVALID_PARAM,
                        "writeBuffer(discard && dstOffset!=0) returns T3D_ERR_INVALID_PARAM"))
                {
                    return false;
                }

                // 3. dstOffset > capacity、dstOffset + size 越界、无符号加法溢出
                const size_t cap = dynVBRes->getLogicalSize();
                Buffer overflowBuf = MakeViewBuffer(dummy, std::numeric_limits<size_t>::max() - 8);
                if (!CheckCond(ctx->writeBuffer(mDynVB, validBuf, false, cap + 16) == T3D_ERR_OUT_OF_BOUND,
                        "writeBuffer(dstOffset > capacity) returns T3D_ERR_OUT_OF_BOUND")
                    || !CheckCond(ctx->writeBuffer(mDynVB, validBuf, false, cap - 4) == T3D_ERR_OUT_OF_BOUND,
                        "writeBuffer(range exceeds capacity) returns T3D_ERR_OUT_OF_BOUND")
                    || !CheckCond(ctx->writeBuffer(mDynVB, overflowBuf, false, 16) == T3D_ERR_OUT_OF_BOUND,
                        "writeBuffer(size overflow) returns T3D_ERR_OUT_OF_BOUND"))
                {
                    return false;
                }

                // 4. 失败不得修改版本或原生缓冲
                if (!CheckCond(dynVBRes->getVersion() == dynVerBefore
                        && dynVBRes->getNativeObject() == dynNativeBefore
                        && immVBRes->getVersion() == immVerBefore
                        && noWriteRes->getVersion() == noWVerBefore,
                    "failed writeBuffer calls must not alter buffer version or native object"))
                {
                    return false;
                }

                return true;
            }

            bool runFaultInjectionAndDrainChecks(RHIContext *ctx)
            {
                if (!CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)), "drain before fault injection"))
                    return false;

                // 1. 重入 beginRender 必须被拒绝，且正常 endRender 后票据/槽位平衡
                if (!CheckCond(T3D_SUCCEEDED(ctx->beginRender()), "reentry test: first beginRender succeeds")
                    || !CheckCond(T3D_FAILED(ctx->beginRender()), "reentry test: second beginRender rejected")
                    || !CheckCond(T3D_SUCCEEDED(ctx->endRender()), "reentry test: endRender succeeds")
                    || !CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)), "reentry test: drain idle"))
                {
                    return false;
                }

                // 2. failAcquireDrawable 注入 + endRender 不二次 signal
                {
                    MetalFaultInjectionConfig cfg {};
                    cfg.failAcquireDrawable = true;
                    setMetalFaultInjection(ctx, cfg);

                    const TResult br = ctx->beginRender();
                    const TResult er = ctx->endRender();
                    const MetalDiagnostics d = getMetalDiagnostics(ctx);
                    if (!CheckCond(br == T3D_ERR_METAL_DRAWABLE, "fault failAcquireDrawable returns T3D_ERR_METAL_DRAWABLE")
                        || !CheckCond(T3D_FAILED(er), "endRender after failed acquireDrawable safely fails")
                        || !CheckCond(d.availableFrameSlots == kMetalMaxFramesInFlight
                            && d.frameTicketAcquires == d.frameTicketReleases,
                            "failAcquireDrawable balances slots & tickets without double-signal"))
                    {
                        return false;
                    }
                }

                // 3. failCommandBuffer 注入 + endRender 不二次 signal
                {
                    MetalFaultInjectionConfig cfg {};
                    cfg.failCommandBuffer = true;
                    setMetalFaultInjection(ctx, cfg);

                    const TResult br = ctx->beginRender();
                    const TResult er = ctx->endRender();
                    const MetalDiagnostics d = getMetalDiagnostics(ctx);
                    if (!CheckCond(br == T3D_ERR_METAL_DEVICE, "fault failCommandBuffer returns T3D_ERR_METAL_DEVICE")
                        || !CheckCond(T3D_FAILED(er), "endRender after failed commandBuffer safely fails")
                        || !CheckCond(d.availableFrameSlots == kMetalMaxFramesInFlight
                            && d.frameTicketAcquires == d.frameTicketReleases,
                            "failCommandBuffer balances slots & tickets without double-signal"))
                    {
                        return false;
                    }
                }

                // 4. failRenderEncoder 注入（在切目标触发 flushPendingClears 失败：不切新目标、中止帧并回收，随后 endRender 不二次 signal）
                {
                    MetalFaultInjectionConfig cfg {};
                    cfg.failRenderEncoder = true;
                    setMetalFaultInjection(ctx, cfg);

                    if (!CheckCond(T3D_SUCCEEDED(ctx->beginRender()), "fault failRenderEncoder: beginRender succeeds"))
                        return false;
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTMain)), "fault failRenderEncoder: bind RTMain")
                        || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f))), "fault failRenderEncoder: queue clear"))
                    {
                        return false;
                    }
                    const TResult switchRet = ctx->setRenderTarget(mRTAlt);
                    const TResult er = ctx->endRender();
                    const MetalDiagnostics d = getMetalDiagnostics(ctx);
                    if (!CheckCond(switchRet == T3D_ERR_METAL_DEVICE, "fault failRenderEncoder: switch fails with T3D_ERR_METAL_DEVICE")
                        || !CheckCond(T3D_FAILED(er), "endRender after aborted encoder safely fails")
                        || !CheckCond(d.availableFrameSlots == kMetalMaxFramesInFlight
                            && d.frameTicketAcquires == d.frameTicketReleases,
                            "failRenderEncoder balances slots & tickets without double-signal"))
                    {
                        return false;
                    }
                }

                // 5. simulateCompletedHandlerError 注入：提交后由 addCompletedHandler 独立归还槽与票
                {
                    const MetalDiagnostics before = getMetalDiagnostics(ctx);
                    MetalFaultInjectionConfig cfg {};
                    cfg.simulateCompletedHandlerError = true;
                    setMetalFaultInjection(ctx, cfg);

                    if (!CheckCond(T3D_SUCCEEDED(ctx->beginRender()), "fault completedError: beginRender succeeds")
                        || !CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTAlt)), "fault completedError: bind RTAlt")
                        || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 0.5f, 0.5f, 1.0f))), "fault completedError: clear")
                        || !CheckCond(T3D_SUCCEEDED(ctx->endRender()), "fault completedError: endRender commits"))
                    {
                        return false;
                    }

                    if (!CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)), "fault completedError: drain idle"))
                        return false;

                    const MetalDiagnostics after = getMetalDiagnostics(ctx);
                    if (!CheckCond(after.completedErrorCallbacks >= before.completedErrorCallbacks + 1,
                            "completedErrorCallbacks incremented")
                        || !CheckCond(after.availableFrameSlots == kMetalMaxFramesInFlight
                            && after.frameTicketAcquires == after.frameTicketReleases,
                            "completedError handler returned slot and ticket"))
                    {
                        return false;
                    }
                }

                // 6. 清除所有故障注入，连续正常跑 5 帧并排空核对
                setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});
                for (uint32_t i = 0; i < 5; ++i)
                {
                    if (!CheckCond(T3D_SUCCEEDED(ctx->beginRender()), "post-fault recovery beginRender")
                        || !CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mWindowRT)), "post-fault recovery bind window")
                        || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 0.2f, 0.4f, 1.0f))), "post-fault recovery clear")
                        || !CheckCond(T3D_SUCCEEDED(ctx->endRender()), "post-fault recovery endRender"))
                    {
                        return false;
                    }
                }

                return CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)), "post-fault recovery drain idle");
            }

            ShaderVariantPtr createCompiledShader(SHADER_STAGE stage, const char *code)
            {
                ShaderKeyword kw;
                kw.addKeyword("");
                kw.generate();
                ShaderVariantPtr sv = ShaderVariant::create(std::move(kw), code, code != nullptr ? strlen(code) : 0);
                sv->setShaderStage(stage);
                sv->setLanguage(SHADER_LANGUAGE::kMSL);
                if (sv == nullptr || T3D_FAILED(sv->reflect()) || T3D_FAILED(sv->compile()))
                {
                    return nullptr;
                }
                return sv;
            }

            Buffer makeOwnedBuffer(const void *data, size_t bytes)
            {
                Buffer buf;
                if (data != nullptr && bytes > 0)
                {
                    buf.DataSize = bytes;
                    buf.Data = T3D_POD_NEW_ARRAY(uint8_t, bytes);
                    memcpy(buf.Data, data, bytes);
                }
                return buf;
            }

            double               mStartTime {0.0};
            uint32_t             mFrameIndex {0};
            uint32_t             mReadbackChecks {0};
            bool                 mCrossSlice2Updated {false};
            bool                 mCompleted {false};

            uint8_t              mExpA[3] {};
            uint8_t              mExpB[3] {};
            uint8_t              mExpC[3] {};

            RenderTargetPtr      mWindowRT;
            RenderTexturePtr     mRTMainTex;
            RenderTexturePtr     mRTAltTex;
            RenderTargetPtr      mRTMain;
            RenderTargetPtr      mRTAlt;

            ShaderVariantPtr     mVS;
            ShaderVariantPtr     mPS;
            VertexDeclarationPtr mVD;
            RasterizerStatePtr   mRS;
            DepthStencilStatePtr mDS;
            BlendStatePtr        mBS;

            VertexBufferPtr      mDynVB;
            IndexBufferPtr       mDynIB;
            ConstantBufferPtr    mDynCB;
            ConstantBufferPtr    mCrossFrameCB;
            VertexBufferPtr      mImmutableVB;
            VertexBufferPtr      mNoWriteVB;
        };
    }

    std::unique_ptr<IMetalProbeCase> createDynamicWriteProbeCase()
    {
        return std::make_unique<CaseDynamicWrite>();
    }
}
