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
#error "CaseDepthMsaa.mm must be compiled with ARC (-fobjc-arc)"
#endif

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        constexpr uint32_t kRTSize = 64;
        constexpr uint32_t kSmallRTSize = 32;

        bool CheckCond(bool cond, const char *msg)
        {
            if (!cond)
            {
                fprintf(stderr, "[depth-msaa FAIL] %s\n", msg);
                return false;
            }
            return true;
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

        bool ReadbackRGBA8(RHIContext *ctx, RenderTexture *rt, std::vector<uint8_t> &outPixels)
        {
            if (ctx == nullptr || rt == nullptr || rt->getPixelBuffer() == nullptr
                || rt->getPixelBuffer()->getRHIResource() == nullptr)
            {
                return false;
            }

            RHIResourcePtr res = rt->getPixelBuffer()->getRHIResource();
            void *nativeTex = res->getNativeObject();
            if (res->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
            {
                auto *pb2d = static_cast<MetalPixelBuffer2D *>(res.get());
                if (pb2d->getResolveNative() != nullptr)
                {
                    nativeTex = pb2d->getResolveNative();
                }
            }
            void *nativeQueue = getMetalCommandQueue(ctx);
            if (nativeTex == nullptr || nativeQueue == nullptr)
            {
                return false;
            }

            id<MTLTexture> tex = (__bridge id<MTLTexture>)nativeTex;
            id<MTLDevice> device = tex.device;
            id<MTLCommandQueue> queue = (__bridge id<MTLCommandQueue>)nativeQueue;
            if (device == nil || tex.sampleCount != 1)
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
                fprintf(stderr, "[depth-msaa FAIL] readback command buffer status=%ld\n", (long)cb.status);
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
                fprintf(stderr, "[depth-msaa FAIL] %s pixel out of range (%u,%u)\n", label, x, y);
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
                    "[depth-msaa FAIL] %s at (%u,%u): got=(%u,%u,%u,%u) expected=(%u,%u,%u,%u) tol=%u\n",
                    label, x, y, r, g, b, a, er, eg, eb, ea, tol);
                return false;
            }
            return true;
        }

        struct VertexPCU
        {
            float x, y, z;
            float r, g, b, a;
            float u, v;
        };

        VertexBufferPtr MakeQuadVB(float x0, float y0, float x1, float y1, float z,
            float r, float g, float b, float a)
        {
            // NDC 坐标系：X [-1, 1] 从左到右，Y [-1, 1] 从下到上；UV (0,0) 左上，(1,1) 右下
            const float u0 = (x0 + 1.0f) * 0.5f;
            const float u1 = (x1 + 1.0f) * 0.5f;
            const float vTop = (1.0f - y1) * 0.5f;
            const float vBot = (1.0f - y0) * 0.5f;

            const VertexPCU verts[6] = {
                { x0, y1, z, r, g, b, a, u0, vTop },
                { x1, y1, z, r, g, b, a, u1, vTop },
                { x0, y0, z, r, g, b, a, u0, vBot },
                { x1, y1, z, r, g, b, a, u1, vTop },
                { x1, y0, z, r, g, b, a, u1, vBot },
                { x0, y0, z, r, g, b, a, u0, vBot },
            };
            Buffer buf = MakeOwnedBuffer(verts, sizeof(verts));
            return T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                sizeof(VertexPCU), 6, buf, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
        }

        /// 斜边三角形：左半区实心红，斜边从 (x=-0.15, y=1.0) 到 (x=+0.15, y=-1.0)，产生真实 MSAA 部分覆盖
        VertexBufferPtr MakeDiagonalEdgeTriVB(float z, float r, float g, float b, float a)
        {
            const VertexPCU verts[3] = {
                { -0.15f,  1.0f, z, r, g, b, a, 0.425f, 0.0f },
                {  0.15f, -1.0f, z, r, g, b, a, 0.575f, 1.0f },
                { -1.00f, -1.0f, z, r, g, b, a, 0.000f, 1.0f },
            };
            Buffer buf = MakeOwnedBuffer(verts, sizeof(verts));
            return T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                sizeof(VertexPCU), 3, buf, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
        }

        // 公共 VS：在纯深度、挂色无 PS、正常着色、1x 与 4x MSAA 之间复用的同一套顶点着色器
        const char *kCommonVS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct VSIn\n"
            "{\n"
            "    float3 position [[attribute(0)]];\n"
            "    float4 color    [[attribute(1)]];\n"
            "    float2 uv       [[attribute(2)]];\n"
            "};\n"
            "struct VSOut\n"
            "{\n"
            "    float4 position [[position]];\n"
            "    float4 color;\n"
            "    float2 uv;\n"
            "};\n"
            "vertex VSOut main0(VSIn in [[stage_in]])\n"
            "{\n"
            "    VSOut out;\n"
            "    out.position = float4(in.position, 1.0f);\n"
            "    out.color = in.color;\n"
            "    out.uv = in.uv;\n"
            "    return out;\n"
            "}\n";

        const char *kColorPS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct PSIn\n"
            "{\n"
            "    float4 position [[position]];\n"
            "    float4 color;\n"
            "    float2 uv;\n"
            "};\n"
            "fragment float4 main0(PSIn in [[stage_in]])\n"
            "{\n"
            "    return in.color;\n"
            "}\n";

        // 单采样 ShadowMap 比较采样 PS（深度 <= 0.5 视作遮挡，> 0.5 视作受光）
        const char *kShadowSamplePS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct PSIn\n"
            "{\n"
            "    float4 position [[position]];\n"
            "    float4 color;\n"
            "    float2 uv;\n"
            "};\n"
            "fragment float4 main0(\n"
            "    PSIn in [[stage_in]],\n"
            "    depth2d<float> shadowMap [[texture(0)]],\n"
            "    sampler samplershadowMap [[sampler(0)]])\n"
            "{\n"
            "    float lit = shadowMap.sample_compare(samplershadowMap, in.uv, 0.5f, level(0));\n"
            "    float shade = mix(0.2f, 1.0f, lit);\n"
            "    return float4(shade, shade, shade, 1.0f);\n"
            "}\n";

        // 普通 texture2d<float> SRV 采样 PS（用于读取 MSAA 自动/独立 Resolve 后的单采样颜色）
        const char *kSample2DPS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct PSIn\n"
            "{\n"
            "    float4 position [[position]];\n"
            "    float4 color;\n"
            "    float2 uv;\n"
            "};\n"
            "fragment float4 main0(\n"
            "    PSIn in [[stage_in]],\n"
            "    texture2d<float> srcTex [[texture(0)]],\n"
            "    sampler samplersrcTex [[sampler(0)]])\n"
            "{\n"
            "    return srcTex.sample(samplersrcTex, in.uv);\n"
            "}\n";

        // 显式多采样 texture2d_ms<float> SRV 读取 PS：
        // 若某像素多个样本存在显著差异（斜边部分覆盖），输出亮青色 (0,1,1,1)；否则输出样本均值
        const char *kSampleMSPS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct PSIn\n"
            "{\n"
            "    float4 position [[position]];\n"
            "    float4 color;\n"
            "    float2 uv;\n"
            "};\n"
            "fragment float4 main0(\n"
            "    PSIn in [[stage_in]],\n"
            "    texture2d_ms<float> msTex [[texture(0)]])\n"
            "{\n"
            "    uint2 coord = uint2(in.position.xy);\n"
            "    uint n = msTex.get_num_samples();\n"
            "    float4 s0 = msTex.read(coord, 0);\n"
            "    float4 sum = s0;\n"
            "    bool hasDiff = false;\n"
            "    for (uint i = 1; i < n; ++i)\n"
            "    {\n"
            "        float4 si = msTex.read(coord, i);\n"
            "        sum += si;\n"
            "        if (any(fabs(si - s0) > float4(0.1f)))\n"
            "        {\n"
            "            hasDiff = true;\n"
            "        }\n"
            "    }\n"
            "    if (hasDiff)\n"
            "    {\n"
            "        return float4(0.0f, 1.0f, 1.0f, 1.0f);\n"
            "    }\n"
            "    return (n > 0) ? (sum / float(n)) : float4(0.0f);\n"
            "}\n";

        class CaseDepthMsaa : public IMetalProbeCase
        {
        public:
            const char *getName() const override { return "depth-msaa"; }
            bool isComplete() const override { return mStage >= 2; }
            double getTimeoutSeconds() const override { return 30.0; }

            TResult setup(RHIContext *ctx) override
            {
                auto *metalCtx = dynamic_cast<MetalContext *>(ctx);
                if (!CheckCond(metalCtx != nullptr && metalCtx->getNativeDevice() != nullptr,
                        "active RHIContext is MetalContext with valid MTLDevice"))
                {
                    return T3D_ERR_FAIL;
                }

                id<MTLDevice> device = (__bridge id<MTLDevice>)metalCtx->getNativeDevice();

                // 探查设备支持的真实 >1x MSAA 样本数（优先 4x，绝不回退 1x）
                const uint32_t candidates[] = { 4, 2, 8 };
                mMsaaSamples = 1;
                for (uint32_t c : candidates)
                {
                    if ([device supportsTextureSampleCount:c])
                    {
                        mMsaaSamples = c;
                        break;
                    }
                }
                if (!CheckCond(mMsaaSamples > 1,
                        "Metal device must support at least one >1x MSAA sample count (no 1x fallback)"))
                {
                    return T3D_ERR_FAIL;
                }
                printf("[depth-msaa] device='%s', selected MSAA=%ux\n",
                    [[device name] UTF8String], mMsaaSamples);

                // 负例：不支持的多采样请求（3x、32x）必须明确失败，避免静默 ClampSampleCount
                {
                    RenderTexturePtr bad3x = T3D_TEXTURE_MGR.createRenderTexture(
                        "DM_Bad3x", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 3, 0, true);
                    const bool bad3xRejected = (bad3x == nullptr
                        || bad3x->getPixelBuffer() == nullptr
                        || bad3x->getPixelBuffer()->getRHIResource() == nullptr);
                    if (!CheckCond(bad3xRejected,
                            "createRenderTexture with unsupported sampleCount=3 must fail"))
                    {
                        return T3D_ERR_FAIL;
                    }

                    if (![device supportsTextureSampleCount:32])
                    {
                        RenderTexturePtr bad32x = T3D_TEXTURE_MGR.createRenderTexture(
                            "DM_Bad32x", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 32, 0, true);
                        const bool bad32xRejected = (bad32x == nullptr
                            || bad32x->getPixelBuffer() == nullptr
                            || bad32x->getPixelBuffer()->getRHIResource() == nullptr);
                        if (!CheckCond(bad32xRejected,
                                "createRenderTexture with unsupported sampleCount=32 must fail"))
                        {
                            return T3D_ERR_FAIL;
                        }
                    }
                }

                RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
                if (!CheckCond(rw != nullptr, "default RenderWindow exists"))
                {
                    return T3D_ERR_FAIL;
                }
                mWindowRT = RenderTarget::create(rw);

                // 创建 1x 与真实 MSAA 渲染纹理并核对底层 MTLTexture 真实属性
                mShadowDepth1x = T3D_TEXTURE_MGR.createRenderTexture(
                    "DM_Shadow1x", kRTSize, kRTSize, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, true);
                mShadowSampleOut = T3D_TEXTURE_MGR.createRenderTexture(
                    "DM_ShadowOut", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);

                mSentinelColor1x = T3D_TEXTURE_MGR.createRenderTexture(
                    "DM_SentinelColor", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mSentinelDepth1x = T3D_TEXTURE_MGR.createRenderTexture(
                    "DM_SentinelDepth", kRTSize, kRTSize, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, true);
                mScratchColor1x = T3D_TEXTURE_MGR.createRenderTexture(
                    "DM_ScratchColor1x", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mScratchDepth1x = T3D_TEXTURE_MGR.createRenderTexture(
                    "DM_ScratchDepth1x", kRTSize, kRTSize, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false);

                mMsaaDepthOnly = T3D_TEXTURE_MGR.createRenderTexture(
                    "DM_MsaaDepthOnly", kRTSize, kRTSize, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, mMsaaSamples, 0, true);
                mMsaaColor = T3D_TEXTURE_MGR.createRenderTexture(
                    "DM_MsaaColor", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, mMsaaSamples, 0, true);
                mMsaaDepth = T3D_TEXTURE_MGR.createRenderTexture(
                    "DM_MsaaDepth", kRTSize, kRTSize, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, mMsaaSamples, 0, false);
                mMsaaResolveOut = T3D_TEXTURE_MGR.createRenderTexture(
                    "DM_MsaaResolveOut", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mMsaaDirectOut = T3D_TEXTURE_MGR.createRenderTexture(
                    "DM_MsaaDirectOut", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);

                mMsaaFallbackColor = T3D_TEXTURE_MGR.createRenderTexture(
                    "DM_MsaaFallbackColor", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, mMsaaSamples, 0, true);
                mMsaaFallbackDepth = T3D_TEXTURE_MGR.createRenderTexture(
                    "DM_MsaaFallbackDepth", kRTSize, kRTSize, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, mMsaaSamples, 0, false);
                mMsaaFallbackOut = T3D_TEXTURE_MGR.createRenderTexture(
                    "DM_MsaaFallbackOut", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);

                mSmallColor1x = T3D_TEXTURE_MGR.createRenderTexture(
                    "DM_SmallColor1x", kSmallRTSize, kSmallRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);

                if (!CheckCond(mShadowDepth1x != nullptr && mShadowSampleOut != nullptr
                        && mSentinelColor1x != nullptr && mSentinelDepth1x != nullptr
                        && mScratchColor1x != nullptr && mScratchDepth1x != nullptr
                        && mMsaaDepthOnly != nullptr && mMsaaColor != nullptr && mMsaaDepth != nullptr
                        && mMsaaResolveOut != nullptr && mMsaaDirectOut != nullptr
                        && mMsaaFallbackColor != nullptr && mMsaaFallbackDepth != nullptr
                        && mMsaaFallbackOut != nullptr && mSmallColor1x != nullptr,
                    "create all 1x and MSAA render textures"))
                {
                    return T3D_ERR_FAIL;
                }

                // 核对真实原生纹理的 sampleCount 与 resolveTexture 契约
                {
                    auto *msColorPB = static_cast<MetalPixelBuffer2D *>(
                        mMsaaColor->getPixelBuffer()->getRHIResource().get());
                    id<MTLTexture> nativeMS = (__bridge id<MTLTexture>)msColorPB->getNativeObject();
                    id<MTLTexture> resolveMS = (__bridge id<MTLTexture>)msColorPB->getResolveNative();
                    if (!CheckCond(nativeMS != nil && nativeMS.sampleCount == mMsaaSamples
                            && resolveMS != nil && resolveMS.sampleCount == 1
                            && resolveMS.pixelFormat == nativeMS.pixelFormat
                            && resolveMS.width == nativeMS.width && resolveMS.height == nativeMS.height,
                        "MSAA color native texture & resolve texture match expected sampleCount/format/size"))
                    {
                        return T3D_ERR_FAIL;
                    }

                    auto *msDepthPB = static_cast<MetalPixelBuffer2D *>(
                        mMsaaDepthOnly->getPixelBuffer()->getRHIResource().get());
                    id<MTLTexture> nativeMSDepth = (__bridge id<MTLTexture>)msDepthPB->getNativeObject();
                    if (!CheckCond(nativeMSDepth != nil && nativeMSDepth.sampleCount == mMsaaSamples
                            && msDepthPB->getResolveNative() == nullptr,
                        "MSAA depth texture has real sampleCount and no color resolve texture"))
                    {
                        return T3D_ERR_FAIL;
                    }
                }

                // 组装 RenderTarget
                mShadowRT = RenderTarget::create(static_cast<RenderTexture *>(nullptr), mShadowDepth1x);
                mShadowSampleOutRT = RenderTarget::create(mShadowSampleOut);
                mSentinelRT = RenderTarget::create(mSentinelColor1x, mSentinelDepth1x);
                mScratch1xRT = RenderTarget::create(mScratchColor1x, mScratchDepth1x);
                mMsaaDepthOnlyRT = RenderTarget::create(static_cast<RenderTexture *>(nullptr), mMsaaDepthOnly);
                mMsaaRT = RenderTarget::create(mMsaaColor, mMsaaDepth);
                mMsaaResolveOutRT = RenderTarget::create(mMsaaResolveOut);
                mMsaaDirectOutRT = RenderTarget::create(mMsaaDirectOut);
                mMsaaFallbackRT = RenderTarget::create(mMsaaFallbackColor, mMsaaFallbackDepth);
                mMsaaFallbackOutRT = RenderTarget::create(mMsaaFallbackOut);

                // 负例 RenderTarget：无有效附件、样本数错配、尺寸错配
                mEmptyRT = RenderTarget::create(static_cast<RenderTexture *>(nullptr), nullptr);
                mMismatchSampleRT = RenderTarget::create(mMsaaColor, mScratchDepth1x);
                mMismatchSizeRT = RenderTarget::create(mSmallColor1x, mScratchDepth1x);

                // 着色器
                mCommonVS = CreateCompiledShader(SHADER_STAGE::kVertex, kCommonVS);
                mColorPS = CreateCompiledShader(SHADER_STAGE::kPixel, kColorPS);
                mShadowSamplePS = CreateCompiledShader(SHADER_STAGE::kPixel, kShadowSamplePS);
                mSample2DPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSample2DPS);
                mSampleMSPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSampleMSPS);

                // 构造一个非空但未加载原生函数的 PS（用于测试非空 PS 无原生函数必须拒绝绘制）
                {
                    ShaderKeyword kw;
                    kw.addKeyword("broken");
                    kw.generate();
                    mBrokenPS = ShaderVariant::create(std::move(kw), kColorPS, strlen(kColorPS));
                    mBrokenPS->setShaderStage(SHADER_STAGE::kPixel);
                    mBrokenPS->setLanguage(SHADER_LANGUAGE::kMSL);
                    // 故意不调用 load()，确保 getRHIShader() == nullptr
                }

                if (!CheckCond(mCommonVS != nullptr && mColorPS != nullptr
                        && mShadowSamplePS != nullptr && mSample2DPS != nullptr
                        && mSampleMSPS != nullptr && mBrokenPS != nullptr,
                    "compile shaders"))
                {
                    return T3D_ERR_FAIL;
                }

                // 顶点声明与几何体 VB
                VertexAttributes attrs(3);
                attrs[0] = VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
                    VertexAttribute::Semantic::E_VAS_POSITION, 0);
                attrs[1] = VertexAttribute(0, 12, VertexAttribute::Type::E_VAT_FLOAT4,
                    VertexAttribute::Semantic::E_VAS_DIFFUSE, 0);
                attrs[2] = VertexAttribute(0, 28, VertexAttribute::Type::E_VAT_FLOAT2,
                    VertexAttribute::Semantic::E_VAS_TEXCOORD, 0);
                mVD = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attrs, mCommonVS.get());

                mVBLeftZ025 = MakeQuadVB(-1.0f, -1.0f, 0.0f, 1.0f, 0.25f, 1.0f, 0.0f, 0.0f, 1.0f);
                mVBLeftZ030 = MakeQuadVB(-1.0f, -1.0f, 0.0f, 1.0f, 0.30f, 1.0f, 0.0f, 0.0f, 1.0f);
                mVBRightZ050Blue = MakeQuadVB(0.0f, -1.0f, 1.0f, 1.0f, 0.50f, 0.0f, 0.0f, 1.0f, 1.0f);
                mVBFullZ070Green = MakeQuadVB(-1.0f, -1.0f, 1.0f, 1.0f, 0.70f, 0.0f, 1.0f, 0.0f, 1.0f);
                mVBFullZ080Green = MakeQuadVB(-1.0f, -1.0f, 1.0f, 1.0f, 0.80f, 0.0f, 1.0f, 0.0f, 1.0f);
                mVBBottomHalfYellow = MakeQuadVB(-1.0f, -1.0f, 1.0f, 0.0f, 0.50f, 1.0f, 1.0f, 0.0f, 1.0f);
                mVBFullWhite = MakeQuadVB(-1.0f, -1.0f, 1.0f, 1.0f, 0.50f, 1.0f, 1.0f, 1.0f, 1.0f);
                mVBDiagRedZ030 = MakeDiagonalEdgeTriVB(0.30f, 1.0f, 0.0f, 0.0f, 1.0f);
                mVBLeftRedZ030Small = MakeQuadVB(-1.0f, -1.0f, -0.2f, 1.0f, 0.30f, 1.0f, 0.0f, 0.0f, 1.0f);
                mVBRightBlueZ050Small = MakeQuadVB(0.2f, -1.0f, 1.0f, 1.0f, 0.50f, 0.0f, 0.0f, 1.0f, 1.0f);

                // 渲染状态
                RasterizerDesc rsDesc;
                rsDesc.CullMode = CullingMode::kNone;
                rsDesc.ScissorEnable = false;
                mRS = T3D_RENDER_STATE_MGR.loadRasterizerState(rsDesc);

                BlendDesc bdDefault;
                mBlendDefault = T3D_RENDER_STATE_MGR.loadBlendState(bdDefault);

                // 故意开启混合 + ColorMask=All，验证挂色无 PS 时不会被此 BlendState 覆盖
                BlendDesc bdEnableAll;
                bdEnableAll.RenderTargetStates[0].BlendEnable = true;
                bdEnableAll.RenderTargetStates[0].SrcBlend = BlendFactor::kOne;
                bdEnableAll.RenderTargetStates[0].DestBlend = BlendFactor::kOne;
                bdEnableAll.RenderTargetStates[0].BlendOp = BlendOperation::kAdd;
                bdEnableAll.RenderTargetStates[0].SrcBlendAlpha = BlendFactor::kOne;
                bdEnableAll.RenderTargetStates[0].DstBlendAlpha = BlendFactor::kZero;
                bdEnableAll.RenderTargetStates[0].BlendOpAlpha = BlendOperation::kAdd;
                bdEnableAll.RenderTargetStates[0].ColorMask = kWriteMaskAll;
                mBlendEnableAll = T3D_RENDER_STATE_MGR.loadBlendState(bdEnableAll);

                DepthStencilDesc dsOff;
                dsOff.DepthTestEnable = false;
                dsOff.DepthWriteEnable = false;
                dsOff.StencilEnable = false;
                mDSOff = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsOff);

                DepthStencilDesc dsDepthLess;
                dsDepthLess.DepthTestEnable = true;
                dsDepthLess.DepthWriteEnable = true;
                dsDepthLess.DepthFunc = CompareFunction::kLess;
                dsDepthLess.StencilEnable = false;
                mDSDepthLess = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsDepthLess);

                DepthStencilDesc dsWriteDepthStencil5;
                dsWriteDepthStencil5.DepthTestEnable = true;
                dsWriteDepthStencil5.DepthWriteEnable = true;
                dsWriteDepthStencil5.DepthFunc = CompareFunction::kLess;
                dsWriteDepthStencil5.StencilEnable = true;
                dsWriteDepthStencil5.StencilRef = 5;
                dsWriteDepthStencil5.FrontFace.StencilFunc = CompareFunction::kAlwaysPass;
                dsWriteDepthStencil5.FrontFace.StencilPassOp = StencilOp::kReplace;
                dsWriteDepthStencil5.BackFace = dsWriteDepthStencil5.FrontFace;
                mDSWriteDepthStencil5 = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsWriteDepthStencil5);

                DepthStencilDesc dsTestStencil5;
                dsTestStencil5.DepthTestEnable = false;
                dsTestStencil5.DepthWriteEnable = false;
                dsTestStencil5.StencilEnable = true;
                dsTestStencil5.StencilRef = 5;
                dsTestStencil5.FrontFace.StencilFunc = CompareFunction::kEqual;
                dsTestStencil5.FrontFace.StencilPassOp = StencilOp::kKeep;
                dsTestStencil5.BackFace = dsTestStencil5.FrontFace;
                mDSTestStencil5 = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsTestStencil5);

                // 采样器：比较采样器（ShadowMap）与点采样器（普通 2D）
                SamplerDesc cmpSamp;
                cmpSamp.MinFilter = FilterOptions::kPoint;
                cmpSamp.MagFilter = FilterOptions::kPoint;
                cmpSamp.MipFilter = FilterOptions::kNone;
                cmpSamp.AddressU = TextureAddressMode::kClamp;
                cmpSamp.AddressV = TextureAddressMode::kClamp;
                cmpSamp.AddressW = TextureAddressMode::kClamp;
                cmpSamp.IsComparison = true;
                cmpSamp.CompareFunc = CompareFunction::kLessEqual;
                mSamplerShadowCmp = T3D_RENDER_STATE_MGR.loadSamplerState(cmpSamp);

                SamplerDesc pointSamp;
                pointSamp.MinFilter = FilterOptions::kPoint;
                pointSamp.MagFilter = FilterOptions::kPoint;
                pointSamp.MipFilter = FilterOptions::kNone;
                pointSamp.AddressU = TextureAddressMode::kClamp;
                pointSamp.AddressV = TextureAddressMode::kClamp;
                pointSamp.AddressW = TextureAddressMode::kClamp;
                mSamplerPoint = T3D_RENDER_STATE_MGR.loadSamplerState(pointSamp);

                return CheckCond(mVD != nullptr && mRS != nullptr && mBlendDefault != nullptr
                        && mBlendEnableAll != nullptr && mDSOff != nullptr && mDSDepthLess != nullptr
                        && mDSWriteDepthStencil5 != nullptr && mDSTestStencil5 != nullptr
                        && mSamplerShadowCmp != nullptr && mSamplerPoint != nullptr,
                    "create all probe states and geometry") ? T3D_OK : T3D_ERR_FAIL;
            }

            TResult record(RHIContext *ctx) override
            {
                if (mStage == 0)
                {
                    return recordMainFrame(ctx);
                }
                return recordMismatchClearIsolationFrame(ctx);
            }

            TResult verify(RHIContext *ctx) override
            {
                if (mStage == 0)
                {
                    const TResult ret = verifyMainFrame(ctx);
                    if (T3D_SUCCEEDED(ret))
                    {
                        mStage = 1;
                    }
                    return ret;
                }
                const TResult ret = verifyMismatchClearIsolationFrame(ctx);
                if (T3D_SUCCEEDED(ret))
                {
                    mStage = 2;
                }
                return ret;
            }

            void cleanup() override
            {
                RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
                if (renderer != nullptr && renderer->getContext() != nullptr)
                {
                    MetalFaultInjectionConfig clearCfg {};
                    setMetalFaultInjection(renderer->getContext(), clearCfg);
                }

                mWindowRT = nullptr;
                mShadowRT = nullptr;
                mShadowSampleOutRT = nullptr;
                mSentinelRT = nullptr;
                mScratch1xRT = nullptr;
                mMsaaDepthOnlyRT = nullptr;
                mMsaaRT = nullptr;
                mMsaaResolveOutRT = nullptr;
                mMsaaDirectOutRT = nullptr;
                mMsaaFallbackRT = nullptr;
                mMsaaFallbackOutRT = nullptr;
                mEmptyRT = nullptr;
                mMismatchSampleRT = nullptr;
                mMismatchSizeRT = nullptr;

                mShadowDepth1x = nullptr;
                mShadowSampleOut = nullptr;
                mSentinelColor1x = nullptr;
                mSentinelDepth1x = nullptr;
                mScratchColor1x = nullptr;
                mScratchDepth1x = nullptr;
                mMsaaDepthOnly = nullptr;
                mMsaaColor = nullptr;
                mMsaaDepth = nullptr;
                mMsaaResolveOut = nullptr;
                mMsaaDirectOut = nullptr;
                mMsaaFallbackColor = nullptr;
                mMsaaFallbackDepth = nullptr;
                mMsaaFallbackOut = nullptr;
                mSmallColor1x = nullptr;

                mCommonVS = nullptr;
                mColorPS = nullptr;
                mShadowSamplePS = nullptr;
                mSample2DPS = nullptr;
                mSampleMSPS = nullptr;
                mBrokenPS = nullptr;
                mVD = nullptr;

                mVBLeftZ025 = nullptr;
                mVBLeftZ030 = nullptr;
                mVBRightZ050Blue = nullptr;
                mVBFullZ070Green = nullptr;
                mVBFullZ080Green = nullptr;
                mVBBottomHalfYellow = nullptr;
                mVBFullWhite = nullptr;
                mVBDiagRedZ030 = nullptr;
                mVBLeftRedZ030Small = nullptr;
                mVBRightBlueZ050Small = nullptr;

                mRS = nullptr;
                mBlendDefault = nullptr;
                mBlendEnableAll = nullptr;
                mDSOff = nullptr;
                mDSDepthLess = nullptr;
                mDSWriteDepthStencil5 = nullptr;
                mDSTestStencil5 = nullptr;
                mSamplerShadowCmp = nullptr;
                mSamplerPoint = nullptr;
            }

        private:
            void bindVB(RHIContext *ctx, const VertexBufferPtr &vb)
            {
                VertexBuffers vbs(1, vb);
                VertexStrides strides(1, sizeof(VertexPCU));
                VertexOffsets offsets(1, 0);
                ctx->setVertexBuffers(0, vbs, strides, offsets);
            }

            TResult recordMainFrame(RHIContext *ctx)
            {
                resetMetalDiagnostics(ctx);

                const Viewport fullVP { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
                ctx->setViewport(fullVP);
                ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                ctx->setRasterizerState(mRS);
                ctx->setVertexDeclaration(mVD);

                // =============================================================
                // 1. 负例：缺 VS / 非空无原生函数 PS / 无有效附件 均必须拒绝绘制
                // =============================================================
                {
                    ctx->setRenderTarget(mScratch1xRT);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    bindVB(ctx, mVBFullWhite);

                    // 1a. 缺 VS
                    ctx->setVertexShader(nullptr);
                    ctx->setPixelShader(mColorPS);
                    const TResult noVsRet = ctx->render(6, 0);
                    if (!CheckCond(T3D_FAILED(noVsRet), "draw without VS must be rejected"))
                    {
                        return T3D_ERR_FAIL;
                    }

                    // 1b. 非空但无原生函数 PS
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(mBrokenPS);
                    const TResult brokenPsRet = ctx->render(6, 0);
                    if (!CheckCond(T3D_FAILED(brokenPsRet), "draw with non-null PS lacking native function must be rejected"))
                    {
                        return T3D_ERR_FAIL;
                    }

                    // 1c. 无有效附件
                    ctx->setRenderTarget(mEmptyRT);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(nullptr);
                    const TResult emptyRtRet = ctx->render(6, 0);
                    if (!CheckCond(T3D_FAILED(emptyRtRet), "draw with empty RenderTarget must be rejected"))
                    {
                        return T3D_ERR_FAIL;
                    }
                }

                // =============================================================
                // 2. 挂色无 PS（颜色哨兵保护 + Blend 不得覆盖写掩码）+ 拆 Pass 深度/模板保留
                // =============================================================
                {
                    // Pass 1：清颜色为哨兵紫色 (180, 40, 200, 255)，清深度=1.0，模板=0
                    ctx->setRenderTarget(mSentinelRT);
                    ctx->setViewport(fullVP);
                    ctx->clearColor(ColorRGBA(180.0f / 255.0f, 40.0f / 255.0f, 200.0f / 255.0f, 1.0f));
                    ctx->clearDepthStencil(1.0f, 0);

                    // 故意绑定开启混合且 ColorMask=All 的 BlendState，再显式 setPixelShader(nullptr)
                    ctx->setBlendState(mBlendEnableAll);
                    ctx->setDepthStencilState(mDSWriteDepthStencil5);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(nullptr);
                    bindVB(ctx, mVBLeftZ030);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                            "color-attached depth/stencil write with PS=nullptr must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ctx->endPass();

                    // 强制拆 Pass：切到另一 RT 清屏并渲染，再切回 mSentinelRT（不清除！）
                    ctx->setRenderTarget(mScratch1xRT);
                    ctx->setViewport(fullVP);
                    ctx->clearColor(ColorRGBA(0.1f, 0.2f, 0.3f, 1.0f));
                    ctx->clearDepthStencil(1.0f, 0);
                    ctx->setBlendState(mBlendDefault);
                    ctx->setDepthStencilState(mDSOff);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(mColorPS);
                    bindVB(ctx, mVBFullWhite);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)), "scratch 1x pass must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ctx->endPass();

                    // Pass 2（重开 mSentinelRT，不清除）：带 PS 在 z=0.7 画全屏绿色（kLess）
                    // -> 左半区因前景深度 0.3 保留而被遮挡，保持哨兵紫；右半区深度 1.0 通过测试变绿
                    ctx->setRenderTarget(mSentinelRT);
                    ctx->setViewport(fullVP);
                    ctx->setBlendState(mBlendDefault);
                    ctx->setDepthStencilState(mDSDepthLess);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(mColorPS);
                    bindVB(ctx, mVBFullZ070Green);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                            "reopened pass depth-occluded draw must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ctx->endPass();

                    // 再次强制拆 Pass 切走再切回，测试模板=5 在下半区绘制黄色
                    // -> 左下变黄（模板=5 保留），右下保持绿（模板=0），左上保持哨兵紫（颜色受保护+深度遮挡）
                    ctx->setRenderTarget(mScratch1xRT);
                    ctx->clearColor(ColorRGBA(0.2f, 0.2f, 0.2f, 1.0f));
                    ctx->endPass();

                    ctx->setRenderTarget(mSentinelRT);
                    ctx->setViewport(fullVP);
                    ctx->setBlendState(mBlendDefault);
                    ctx->setDepthStencilState(mDSTestStencil5);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(mColorPS);
                    bindVB(ctx, mVBBottomHalfYellow);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                            "reopened pass stencil-compare draw must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ctx->endPass();
                }

                // =============================================================
                // 3. 纯深度 ShadowMap（同 VS、PS=nullptr）+ 同 Pass 写读拦截 + 切走采样
                // =============================================================
                {
                    ctx->setRenderTarget(mShadowRT);
                    ctx->setViewport(fullVP);
                    ctx->clearDepth(1.0f);
                    ctx->setBlendState(mBlendDefault);
                    ctx->setDepthStencilState(mDSDepthLess);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(nullptr);
                    bindVB(ctx, mVBLeftZ025);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                            "depth-only 1x shadow pass must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }

                    // 负例：ShadowMap 仍是当前可写附件时，禁止在同一 Pass 将其绑定为 PS SRV
                    {
                        PixelBuffers pbs(1, mShadowDepth1x->getPixelBuffer());
                        Samplers samps(1, mSamplerShadowCmp);
                        ctx->setPixelShader(mShadowSamplePS);
                        ctx->setPSPixelBuffers(0, pbs);
                        ctx->setPSSamplers(0, samps);
                        const TResult hazardRet = ctx->render(6, 0);
                        if (!CheckCond(T3D_FAILED(hazardRet),
                                "sampling active writable depth attachment in same pass must be rejected"))
                        {
                            return T3D_ERR_FAIL;
                        }
                        PixelBuffers clearPbs(1, nullptr);
                        ctx->setPSPixelBuffers(0, clearPbs);
                    }
                    ctx->endPass();

                    // 切到输出 RT 采样 ShadowMap（左半区 z=0.25 被遮挡变暗，右半区 z=1.0 受光变亮）
                    ctx->setRenderTarget(mShadowSampleOutRT);
                    ctx->setViewport(fullVP);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    ctx->setBlendState(mBlendDefault);
                    ctx->setDepthStencilState(mDSOff);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(mShadowSamplePS);
                    PixelBuffers pbs(1, mShadowDepth1x->getPixelBuffer());
                    Samplers samps(1, mSamplerShadowCmp);
                    ctx->setPSPixelBuffers(0, pbs);
                    ctx->setPSSamplers(0, samps);
                    bindVB(ctx, mVBFullWhite);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                            "sampling shadow map after switching RT must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    PixelBuffers clearPbs(1, nullptr);
                    ctx->setPSPixelBuffers(0, clearPbs);
                    ctx->endPass();
                }

                // =============================================================
                // 4. 多采样纯深度 + 拒绝单采样读多采样深度 + 1x/MSAA 交替 + 两 Pass 分区 + 斜边 + SRV
                // =============================================================
                {
                    // 4a. 多采样纯深度 Pass
                    ctx->setRenderTarget(mMsaaDepthOnlyRT);
                    ctx->setViewport(fullVP);
                    ctx->clearDepth(1.0f);
                    ctx->setDepthStencilState(mDSDepthLess);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(nullptr);
                    bindVB(ctx, mVBLeftZ025);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                            "multisample depth-only pass must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    const MetalDiagnostics diagAfterMsDepth = getMetalDiagnostics(ctx);
                    if (!CheckCond(diagAfterMsDepth.lastPassSampleCount == mMsaaSamples
                            && diagAfterMsDepth.lastPsoSampleCount == mMsaaSamples,
                        "multisample depth-only pass must use real MSAA sampleCount"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ctx->endPass();

                    // 负例：单采样 depth2d<float> 采样多采样深度纹理必须拒绝
                    ctx->setRenderTarget(mScratch1xRT);
                    ctx->setViewport(fullVP);
                    ctx->setDepthStencilState(mDSOff);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(mShadowSamplePS);
                    PixelBuffers msDepthPbs(1, mMsaaDepthOnly->getPixelBuffer());
                    Samplers cmpSamps(1, mSamplerShadowCmp);
                    ctx->setPSPixelBuffers(0, msDepthPbs);
                    ctx->setPSSamplers(0, cmpSamps);
                    bindVB(ctx, mVBFullWhite);
                    const TResult msDepthSrvRet = ctx->render(6, 0);
                    if (!CheckCond(T3D_FAILED(msDepthSrvRet),
                            "single-sample depth2d reading multisample depth must be rejected"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    PixelBuffers clearPbs(1, nullptr);
                    ctx->setPSPixelBuffers(0, clearPbs);
                    ctx->endPass();

                    // 4b. 真实 MSAA 颜色+深度模板两 Pass 分区写入，期间穿插 1x 渲染验证 PSO 分离
                    // Pass 1：清黑 + 深度 1.0，画左区红色斜边三角形（z=0.3）与左侧红条（z=0.3）
                    ctx->setRenderTarget(mMsaaRT);
                    ctx->setViewport(fullVP);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    ctx->clearDepthStencil(1.0f, 0);
                    ctx->setBlendState(mBlendDefault);
                    ctx->setDepthStencilState(mDSDepthLess);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(mColorPS);
                    bindVB(ctx, mVBDiagRedZ030);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)),
                            "MSAA Pass 1 diagonal triangle draw must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    bindVB(ctx, mVBLeftRedZ030Small);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                            "MSAA Pass 1 left region draw must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    const MetalDiagnostics diagMs1 = getMetalDiagnostics(ctx);
                    if (!CheckCond(diagMs1.lastPassSampleCount == mMsaaSamples
                            && diagMs1.lastPsoSampleCount == mMsaaSamples,
                        "MSAA Pass 1 must use real MSAA sampleCount"))
                    {
                        return T3D_ERR_FAIL;
                    }

                    // 负例：在 MSAA Pass 内部禁止采样当前可写的 MSAA 颜色纹理
                    {
                        PixelBuffers selfPbs(1, mMsaaColor->getPixelBuffer());
                        Samplers ptSamps(1, mSamplerPoint);
                        ctx->setPixelShader(mSample2DPS);
                        ctx->setPSPixelBuffers(0, selfPbs);
                        ctx->setPSSamplers(0, ptSamps);
                        const TResult selfRet = ctx->render(6, 0);
                        if (!CheckCond(T3D_FAILED(selfRet),
                                "sampling active writable MSAA color attachment in same pass must be rejected"))
                        {
                            return T3D_ERR_FAIL;
                        }
                        ctx->setPSPixelBuffers(0, clearPbs);
                        ctx->setPixelShader(mColorPS);
                    }
                    ctx->endPass();

                    // 中间穿插 1x 渲染（使用相同 VS+PS，确认 1x 与 MSAA PSO 分离）
                    ctx->setRenderTarget(mScratch1xRT);
                    ctx->setViewport(fullVP);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    ctx->clearDepthStencil(1.0f, 0);
                    ctx->setDepthStencilState(mDSDepthLess);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(mColorPS);
                    bindVB(ctx, mVBFullWhite);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                            "interleaved 1x draw with same VS/PS must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    const MetalDiagnostics diagInterleaved1x = getMetalDiagnostics(ctx);
                    if (!CheckCond(diagInterleaved1x.lastPassSampleCount == 1
                            && diagInterleaved1x.lastPsoSampleCount == 1,
                        "interleaved 1x pass must switch PSO sampleCount back to 1"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ctx->endPass();

                    // Pass 2（切回 mMsaaRT，不清除！Load 原 MSAA 颜色与深度）：
                    // 画右侧蓝色矩形（z=0.5），再画全屏绿色背景（z=0.8，DepthFunc=kLess）
                    // -> 左红与右蓝前景深度（0.3 / 0.5）均保留并挡住 z=0.8 的绿色
                    ctx->setRenderTarget(mMsaaRT);
                    ctx->setViewport(fullVP);
                    ctx->setBlendState(mBlendDefault);
                    ctx->setDepthStencilState(mDSDepthLess);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(mColorPS);
                    bindVB(ctx, mVBRightBlueZ050Small);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                            "MSAA Pass 2 right blue region draw must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    bindVB(ctx, mVBFullZ080Green);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                            "MSAA Pass 2 occluded background draw must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ctx->endPass();

                    // 普通单采样 texture2d<float> SRV 显示 MSAA Resolve 结果
                    ctx->setRenderTarget(mMsaaResolveOutRT);
                    ctx->setViewport(fullVP);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    ctx->setDepthStencilState(mDSOff);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(mSample2DPS);
                    PixelBuffers msColorPbs(1, mMsaaColor->getPixelBuffer());
                    Samplers ptSamps(1, mSamplerPoint);
                    ctx->setPSPixelBuffers(0, msColorPbs);
                    ctx->setPSSamplers(0, ptSamps);
                    bindVB(ctx, mVBFullWhite);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                            "normal texture2d SRV reading MSAA resolved color must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ctx->endPass();

                    // 同一张 MSAA 颜色纹理不重新绑定，仅切换为显式 texture2d_ms<float> PS（验证按反射类型重选原纹理）
                    ctx->setRenderTarget(mMsaaDirectOutRT);
                    ctx->setViewport(fullVP);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    ctx->setDepthStencilState(mDSOff);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(mSampleMSPS);
                    bindVB(ctx, mVBFullWhite);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                            "explicit texture2d_ms SRV reading original MSAA texture must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ctx->setPSPixelBuffers(0, clearPbs);
                    ctx->endPass();
                }

                // =============================================================
                // 5. Fallback 路径：模拟不支持 StoreAndMultisampleResolve（Store + 独立 Resolve 保留原样本）
                // =============================================================
                {
                    MetalFaultInjectionConfig fbCfg {};
                    fbCfg.forceDisableStoreAndResolve = true;
                    setMetalFaultInjection(ctx, fbCfg);

                    // Pass 1：清黑画左红
                    ctx->setRenderTarget(mMsaaFallbackRT);
                    ctx->setViewport(fullVP);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    ctx->clearDepthStencil(1.0f, 0);
                    ctx->setBlendState(mBlendDefault);
                    ctx->setDepthStencilState(mDSDepthLess);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(mColorPS);
                    bindVB(ctx, mVBLeftRedZ030Small);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                            "fallback MSAA Pass 1 draw must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ctx->endPass();

                    // 切走再切回（不清除），Pass 2 画右蓝（验证原多采样样本经 Store 完整保留）
                    ctx->setRenderTarget(mScratch1xRT);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    ctx->endPass();

                    ctx->setRenderTarget(mMsaaFallbackRT);
                    ctx->setViewport(fullVP);
                    ctx->setDepthStencilState(mDSDepthLess);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(mColorPS);
                    bindVB(ctx, mVBRightBlueZ050Small);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                            "fallback MSAA Pass 2 draw must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ctx->endPass();

                    // 用普通 texture2d<float> SRV 读取（应自动触发独立 Resolve Pass 并保留原样本）
                    ctx->setRenderTarget(mMsaaFallbackOutRT);
                    ctx->setViewport(fullVP);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    ctx->setDepthStencilState(mDSOff);
                    ctx->setVertexShader(mCommonVS);
                    ctx->setPixelShader(mSample2DPS);
                    PixelBuffers fbPbs(1, mMsaaFallbackColor->getPixelBuffer());
                    Samplers ptSamps(1, mSamplerPoint);
                    ctx->setPSPixelBuffers(0, fbPbs);
                    ctx->setPSSamplers(0, ptSamps);
                    bindVB(ctx, mVBFullWhite);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                            "fallback MSAA single-sample SRV read must succeed"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    PixelBuffers clearPbs(1, nullptr);
                    ctx->setPSPixelBuffers(0, clearPbs);
                    ctx->endPass();

                    MetalFaultInjectionConfig resetCfg {};
                    setMetalFaultInjection(ctx, resetCfg);
                }

                // =============================================================
                // 6. 负例：样本数不匹配 & 尺寸不匹配在开 Pass（编码）前失败，且不增加 encoderCreations
                // =============================================================
                {
                    const MetalDiagnostics beforeMismatch = getMetalDiagnostics(ctx);

                    const TResult setSampleRet = ctx->setRenderTarget(mMismatchSampleRT);
                    const TResult mismatchSampleRet = T3D_SUCCEEDED(setSampleRet) ? ctx->beginPass() : setSampleRet;
                    if (!CheckCond(T3D_FAILED(mismatchSampleRet),
                            "sample-count mismatched RT must fail before encoding"))
                    {
                        return T3D_ERR_FAIL;
                    }

                    const TResult setSizeRet = ctx->setRenderTarget(mMismatchSizeRT);
                    const TResult mismatchSizeRet = T3D_SUCCEEDED(setSizeRet) ? ctx->beginPass() : setSizeRet;
                    if (!CheckCond(T3D_FAILED(mismatchSizeRet),
                            "size mismatched RT must fail before encoding"))
                    {
                        return T3D_ERR_FAIL;
                    }

                    const MetalDiagnostics afterMismatch = getMetalDiagnostics(ctx);
                    if (!CheckCond(afterMismatch.encoderCreations == beforeMismatch.encoderCreations
                            && afterMismatch.rejectedAttachments >= beforeMismatch.rejectedAttachments + 2,
                        "mismatched attachments must be rejected before creating any encoder"))
                    {
                        return T3D_ERR_FAIL;
                    }
                }

                // =============================================================
                // 7. 负例：encoder 创建失败不得消耗未执行的 pending clear（故障消失后应立即生效）
                // =============================================================
                {
                    ctx->setRenderTarget(mScratch1xRT);
                    ctx->setViewport(fullVP);
                    ctx->clearColor(ColorRGBA(1.0f, 0.5f, 0.0f, 1.0f)); // 橙色 (255, 128, 0, 255)

                    MetalFaultInjectionConfig encFailCfg {};
                    encFailCfg.failRenderEncoder = true;
                    setMetalFaultInjection(ctx, encFailCfg);

                    const TResult encFailRet = ctx->beginPass();
                    if (!CheckCond(T3D_FAILED(encFailRet),
                            "injected encoder creation failure must return error"))
                    {
                        return T3D_ERR_FAIL;
                    }

                    // 故障清除后，未消耗的橙色清除必须在后续 beginPass/endPass 中被真实执行
                    const TResult encRecoverRet = ctx->beginPass();
                    if (!CheckCond(T3D_SUCCEEDED(encRecoverRet),
                            "subsequent beginPass after encoder failure must succeed and execute unconsumed clear"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ctx->endPass();
                }

                // 主帧收尾：清窗口 RT 便于正常 present
                ctx->setRenderTarget(mWindowRT);
                ctx->clearColor(ColorRGBA(0.05f, 0.12f, 0.18f, 1.0f));
                ctx->clearDepthStencil(1.0f, 0);
                ctx->endPass();

                mMainFrameDiag = getMetalDiagnostics(ctx);
                return T3D_OK;
            }

            TResult verifyMainFrame(RHIContext *ctx)
            {
                if (!CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)),
                        "wait for main frame GPU completion"))
                {
                    return T3D_ERR_FAIL;
                }

                // 0. 核对关键诊断计数非零
                printf("[depth-msaa] diag: draws=%llu rejectedDraws=%llu depthOnlyPSO=%llu colorNoPsPSO=%llu "
                       "msaaPSO=%llu storeAndResolve=%llu fallbackResolves=%llu rejectedAtt=%llu rejectedSRV=%llu\n",
                    (unsigned long long)mMainFrameDiag.drawCalls,
                    (unsigned long long)mMainFrameDiag.rejectedDraws,
                    (unsigned long long)mMainFrameDiag.depthOnlyPsoCreations,
                    (unsigned long long)mMainFrameDiag.colorNoPsPsoCreations,
                    (unsigned long long)mMainFrameDiag.msaaPsoCreations,
                    (unsigned long long)mMainFrameDiag.storeAndResolvePasses,
                    (unsigned long long)mMainFrameDiag.fallbackResolves,
                    (unsigned long long)mMainFrameDiag.rejectedAttachments,
                    (unsigned long long)mMainFrameDiag.rejectedSrvBindings);

                if (!CheckCond(mMainFrameDiag.drawCalls > 0
                        && mMainFrameDiag.rejectedDraws >= 6
                        && mMainFrameDiag.depthOnlyPsoCreations >= 2
                        && mMainFrameDiag.colorNoPsPsoCreations >= 1
                        && mMainFrameDiag.msaaPsoCreations >= 2
                        && mMainFrameDiag.storeAndResolvePasses >= 2
                        && mMainFrameDiag.fallbackResolves >= 1
                        && mMainFrameDiag.rejectedAttachments >= 2
                        && mMainFrameDiag.rejectedSrvBindings >= 3,
                    "all required positive & negative diagnostic counters must be non-zero"))
                {
                    return T3D_ERR_FAIL;
                }

                // 1. 核对挂色无 PS 哨兵保护 + 拆 Pass 深度/模板保留
                std::vector<uint8_t> sentinelPixels;
                if (!CheckCond(ReadbackRGBA8(ctx, mSentinelColor1x, sentinelPixels),
                        "readback mSentinelColor1x"))
                {
                    return T3D_ERR_FAIL;
                }
                // 左上 (16, 16)：颜色写掩码保护（未被无 PS 绘制修改）且深度=0.3 挡住了 z=0.7 绿 -> 保持哨兵紫 (180, 40, 200)
                // 右上 (48, 16)：深度=1.0 被 z=0.7 绿覆盖 -> 绿 (0, 255, 0)
                // 左下 (16, 48)：模板=5 保留，被下半区黄色覆盖 -> 黄 (255, 255, 0)
                // 右下 (48, 48)：模板=0 不通过 Equal(5)，保持绿 -> 绿 (0, 255, 0)
                if (!CheckPixelNear(sentinelPixels, kRTSize, 16, 16, 180, 40, 200, 255, 3, "Sentinel top-left (color protected + depth kept)")
                    || !CheckPixelNear(sentinelPixels, kRTSize, 48, 16, 0, 255, 0, 255, 3, "Sentinel top-right (bg green)")
                    || !CheckPixelNear(sentinelPixels, kRTSize, 16, 48, 255, 255, 0, 255, 3, "Sentinel bottom-left (stencil=5 kept -> yellow)")
                    || !CheckPixelNear(sentinelPixels, kRTSize, 48, 48, 0, 255, 0, 255, 3, "Sentinel bottom-right (stencil=0 -> green)"))
                {
                    return T3D_ERR_FAIL;
                }

                // 2. 核对 ShadowMap 采样结果（左遮挡暗 ~51，右受光亮 ~255）
                std::vector<uint8_t> shadowOutPixels;
                if (!CheckCond(ReadbackRGBA8(ctx, mShadowSampleOut, shadowOutPixels),
                        "readback mShadowSampleOut"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckPixelNear(shadowOutPixels, kRTSize, 16, 32, 51, 51, 51, 255, 6, "Shadow occluded left")
                    || !CheckPixelNear(shadowOutPixels, kRTSize, 48, 32, 255, 255, 255, 255, 6, "Shadow lit right"))
                {
                    return T3D_ERR_FAIL;
                }

                // 3. 核对真实 MSAA Resolve 普通 SRV 输出：
                //    左区红、右区蓝、中间背景绿（验证 4x 深度跨 Pass 保留）且斜边存在部分覆盖中间值
                std::vector<uint8_t> msaaResolvePixels;
                if (!CheckCond(ReadbackRGBA8(ctx, mMsaaResolveOut, msaaResolvePixels),
                        "readback mMsaaResolveOut"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckPixelNear(msaaResolvePixels, kRTSize, 10, 32, 255, 0, 0, 255, 4, "MSAA Resolve left red (Pass 1 kept & depth occluded green)")
                    || !CheckPixelNear(msaaResolvePixels, kRTSize, 54, 32, 0, 0, 255, 255, 4, "MSAA Resolve right blue (Pass 2 & depth occluded green)"))
                {
                    return T3D_ERR_FAIL;
                }

                // 扫描斜边带 x in [24..40], y in [4..60]：寻找真实 MSAA 部分覆盖中间值（R 与 G 均严格介于 20..235）
                uint32_t partialCoverageCount = 0;
                for (uint32_t y = 4; y < kRTSize - 4; ++y)
                {
                    for (uint32_t x = 24; x <= 40; ++x)
                    {
                        const size_t idx = (static_cast<size_t>(y) * kRTSize + x) * 4;
                        const uint8_t r = msaaResolvePixels[idx + 0];
                        const uint8_t g = msaaResolvePixels[idx + 1];
                        const uint8_t b = msaaResolvePixels[idx + 2];
                        if (r > 20 && r < 235 && g > 20 && g < 235 && b < 20)
                        {
                            ++partialCoverageCount;
                        }
                    }
                }
                printf("[depth-msaa] MSAA diagonal partial-coverage pixels in Resolve=%u\n", partialCoverageCount);
                if (!CheckCond(partialCoverageCount >= 4,
                        "MSAA diagonal edge must produce partial-coverage blended pixels in Resolve (proves real MSAA, not 1x)"))
                {
                    return T3D_ERR_FAIL;
                }

                // 4. 核对显式 texture2d_ms<float> 直接读取原多采样纹理：
                //    斜边带检测到同像素内子样本差异（输出亮青色 (0, 255, 255)），左右纯色区无差异输出红/蓝
                std::vector<uint8_t> msaaDirectPixels;
                if (!CheckCond(ReadbackRGBA8(ctx, mMsaaDirectOut, msaaDirectPixels),
                        "readback mMsaaDirectOut"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckPixelNear(msaaDirectPixels, kRTSize, 10, 32, 255, 0, 0, 255, 4, "texture2d_ms left red")
                    || !CheckPixelNear(msaaDirectPixels, kRTSize, 54, 32, 0, 0, 255, 255, 4, "texture2d_ms right blue"))
                {
                    return T3D_ERR_FAIL;
                }
                uint32_t subsampleDiffCount = 0;
                for (uint32_t y = 4; y < kRTSize - 4; ++y)
                {
                    for (uint32_t x = 24; x <= 40; ++x)
                    {
                        const size_t idx = (static_cast<size_t>(y) * kRTSize + x) * 4;
                        const uint8_t r = msaaDirectPixels[idx + 0];
                        const uint8_t g = msaaDirectPixels[idx + 1];
                        const uint8_t b = msaaDirectPixels[idx + 2];
                        if (r < 20 && g > 235 && b > 235)
                        {
                            ++subsampleDiffCount;
                        }
                    }
                }
                printf("[depth-msaa] texture2d_ms per-sample difference pixels=%u\n", subsampleDiffCount);
                if (!CheckCond(subsampleDiffCount >= 4,
                        "texture2d_ms SRV must observe per-sample differences along diagonal edge"))
                {
                    return T3D_ERR_FAIL;
                }

                // 5. 核对 Fallback 独立 Resolve 路径（Store + 独立 Resolve 保留原样本）输出两区颜色一致
                std::vector<uint8_t> fallbackPixels;
                if (!CheckCond(ReadbackRGBA8(ctx, mMsaaFallbackOut, fallbackPixels),
                        "readback mMsaaFallbackOut"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckPixelNear(fallbackPixels, kRTSize, 10, 32, 255, 0, 0, 255, 4, "Fallback MSAA left red (Pass 1 preserved)")
                    || !CheckPixelNear(fallbackPixels, kRTSize, 54, 32, 0, 0, 255, 255, 4, "Fallback MSAA right blue (Pass 2)"))
                {
                    return T3D_ERR_FAIL;
                }

                // 6. 核对 encoder 创建失败后未消耗的橙色清除在恢复后生效
                std::vector<uint8_t> scratchPixels;
                if (!CheckCond(ReadbackRGBA8(ctx, mScratchColor1x, scratchPixels),
                        "readback mScratchColor1x after encoder-failure recovery"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckPixelNear(scratchPixels, kRTSize, 32, 32, 255, 128, 0, 255, 4,
                        "Unconsumed clear executed after encoder failure recovery"))
                {
                    return T3D_ERR_FAIL;
                }

                return T3D_OK;
            }

            TResult recordMismatchClearIsolationFrame(RHIContext *ctx)
            {
                // 隔离帧：
                // 1) 错配附件 RT 在 setRenderTarget 阶段即被前置拒绝且不创建 encoder；
                // 2) 有效 RT 挂 clear 后若 encoder 创建失败，beginPass 不消耗清除，且 resetRenderTarget 安全 abortCurrentFrame 不泄漏信号量票。
                const MetalDiagnostics beforeMismatch = getMetalDiagnostics(ctx);
                const TResult setMismatchRet = ctx->setRenderTarget(mMismatchSampleRT);
                const MetalDiagnostics afterMismatch = getMetalDiagnostics(ctx);
                const bool mismatchRejected = T3D_FAILED(setMismatchRet)
                    && (afterMismatch.encoderCreations == beforeMismatch.encoderCreations)
                    && (afterMismatch.clearPasses == beforeMismatch.clearPasses)
                    && (afterMismatch.rejectedAttachments >= beforeMismatch.rejectedAttachments + 1);

                const TResult setValidRet = ctx->setRenderTarget(mScratch1xRT);
                ctx->clearColor(ColorRGBA(0.9f, 0.1f, 0.2f, 1.0f));
                const MetalDiagnostics before = getMetalDiagnostics(ctx);

                MetalFaultInjectionConfig failEnc {};
                failEnc.failRenderEncoder = true;
                setMetalFaultInjection(ctx, failEnc);
                const TResult fail1 = ctx->beginPass();

                setMetalFaultInjection(ctx, failEnc);
                const TResult fail2 = ctx->beginPass();
                const MetalDiagnostics after = getMetalDiagnostics(ctx);

                mIsolationOk = mismatchRejected && T3D_SUCCEEDED(setValidRet)
                    && T3D_FAILED(fail1) && T3D_FAILED(fail2)
                    && (after.encoderCreations == before.encoderCreations)
                    && (after.clearPasses == before.clearPasses);

                // resetRenderTarget 尝试 flushPendingClears 时再次遇到 encoder 失败并安全 abortCurrentFrame，验证不泄漏信号量票
                setMetalFaultInjection(ctx, failEnc);
                const TResult resetRet = ctx->resetRenderTarget();
                mIsolationOk = mIsolationOk && T3D_FAILED(resetRet);
                return mIsolationOk ? T3D_OK : T3D_ERR_FAIL;
            }

            TResult verifyMismatchClearIsolationFrame(RHIContext *ctx)
            {
                if (!CheckCond(mIsolationOk,
                        "mismatch RT with pending clear must fail before encoding without consuming clear"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)),
                        "frame slots must remain balanced after aborted mismatch frame"))
                {
                    return T3D_ERR_FAIL;
                }
                return T3D_OK;
            }

            uint32_t          mStage {0};
            uint32_t          mMsaaSamples {1};
            MetalDiagnostics  mMainFrameDiag {};
            bool              mIsolationOk {false};

            RenderTargetPtr   mWindowRT;
            RenderTargetPtr   mShadowRT;
            RenderTargetPtr   mShadowSampleOutRT;
            RenderTargetPtr   mSentinelRT;
            RenderTargetPtr   mScratch1xRT;
            RenderTargetPtr   mMsaaDepthOnlyRT;
            RenderTargetPtr   mMsaaRT;
            RenderTargetPtr   mMsaaResolveOutRT;
            RenderTargetPtr   mMsaaDirectOutRT;
            RenderTargetPtr   mMsaaFallbackRT;
            RenderTargetPtr   mMsaaFallbackOutRT;
            RenderTargetPtr   mEmptyRT;
            RenderTargetPtr   mMismatchSampleRT;
            RenderTargetPtr   mMismatchSizeRT;

            RenderTexturePtr  mShadowDepth1x;
            RenderTexturePtr  mShadowSampleOut;
            RenderTexturePtr  mSentinelColor1x;
            RenderTexturePtr  mSentinelDepth1x;
            RenderTexturePtr  mScratchColor1x;
            RenderTexturePtr  mScratchDepth1x;
            RenderTexturePtr  mMsaaDepthOnly;
            RenderTexturePtr  mMsaaColor;
            RenderTexturePtr  mMsaaDepth;
            RenderTexturePtr  mMsaaResolveOut;
            RenderTexturePtr  mMsaaDirectOut;
            RenderTexturePtr  mMsaaFallbackColor;
            RenderTexturePtr  mMsaaFallbackDepth;
            RenderTexturePtr  mMsaaFallbackOut;
            RenderTexturePtr  mSmallColor1x;

            ShaderVariantPtr  mCommonVS;
            ShaderVariantPtr  mColorPS;
            ShaderVariantPtr  mShadowSamplePS;
            ShaderVariantPtr  mSample2DPS;
            ShaderVariantPtr  mSampleMSPS;
            ShaderVariantPtr  mBrokenPS;

            VertexDeclarationPtr mVD;
            VertexBufferPtr   mVBLeftZ025;
            VertexBufferPtr   mVBLeftZ030;
            VertexBufferPtr   mVBRightZ050Blue;
            VertexBufferPtr   mVBFullZ070Green;
            VertexBufferPtr   mVBFullZ080Green;
            VertexBufferPtr   mVBBottomHalfYellow;
            VertexBufferPtr   mVBFullWhite;
            VertexBufferPtr   mVBDiagRedZ030;
            VertexBufferPtr   mVBLeftRedZ030Small;
            VertexBufferPtr   mVBRightBlueZ050Small;

            RasterizerStatePtr   mRS;
            BlendStatePtr        mBlendDefault;
            BlendStatePtr        mBlendEnableAll;
            DepthStencilStatePtr mDSOff;
            DepthStencilStatePtr mDSDepthLess;
            DepthStencilStatePtr mDSWriteDepthStencil5;
            DepthStencilStatePtr mDSTestStencil5;
            SamplerStatePtr      mSamplerShadowCmp;
            SamplerStatePtr      mSamplerPoint;
        };
    }

    std::unique_ptr<IMetalProbeCase> createDepthMsaaProbeCase()
    {
        return std::make_unique<CaseDepthMsaa>();
    }
}
