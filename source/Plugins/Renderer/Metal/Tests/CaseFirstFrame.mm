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

#import <Metal/Metal.h>

#if !__has_feature(objc_arc)
#error "CaseFirstFrame.mm must be compiled with ARC (-fobjc-arc)"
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

        bool CheckCond(bool cond, const char *msg)
        {
            if (!cond)
            {
                fprintf(stderr, "[first-frame FAIL] %s\n", msg);
                return false;
            }
            return true;
        }

        // 在测试侧通过同一 MTLCommandQueue 将离屏纹理复制到共享缓冲并等待 GPU 完成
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
                fprintf(stderr, "[first-frame FAIL] readback command buffer status=%ld\n", (long)cb.status);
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
                fprintf(stderr, "[first-frame FAIL] %s pixel out of range (%u,%u)\n", label, x, y);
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
                    "[first-frame FAIL] %s at (%u,%u): got=(%u,%u,%u,%u) expected=(%u,%u,%u,%u) tol=%u\n",
                    label, x, y, r, g, b, a, er, eg, eb, ea, tol);
                return false;
            }
            return true;
        }

        // 测试 1：CB 0/1 + VB 0/7 共存 + 纹理槽 3 / 采样器槽 1 不一致
        const char *kCoexistVS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct Tiny3DPerDraw\n"
            "{\n"
            "    float4x4 tiny3d_ObjectToWorld;\n"
            "    float4x4 tiny3d_WorldToObject;\n"
            "};\n"
            "struct Tiny3DPerFrame\n"
            "{\n"
            "    float4x4 tiny3d_MatrixV;\n"
            "    float4x4 tiny3d_MatrixP;\n"
            "    float4x4 tiny3d_MatrixVP;\n"
            "};\n"
            "struct VSIn\n"
            "{\n"
            "    float3 position [[attribute(0)]];\n"
            "    float2 uv       [[attribute(1)]];\n"
            "};\n"
            "struct VSOut\n"
            "{\n"
            "    float4 position [[position]];\n"
            "    float2 uv;\n"
            "    float4 tint;\n"
            "};\n"
            "vertex VSOut main0(\n"
            "    VSIn in [[stage_in]],\n"
            "    constant Tiny3DPerDraw &perDraw [[buffer(0)]],\n"
            "    constant Tiny3DPerFrame &perFrame [[buffer(1)]])\n"
            "{\n"
            "    VSOut out;\n"
            "    float4x4 mvp = perDraw.tiny3d_ObjectToWorld * perFrame.tiny3d_MatrixVP;\n"
            "    out.position = float4(in.position, 1.0) * mvp;\n"
            "    out.uv = in.uv;\n"
            "    // 利用 perDraw 与 perFrame 对角元验证两张 CB 均被正确读取且未被 VB 覆盖\n"
            "    out.tint = float4(perDraw.tiny3d_WorldToObject[0][0], perFrame.tiny3d_MatrixV[0][0], 1.0, 1.0);\n"
            "    return out;\n"
            "}\n";

        const char *kCoexistPS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct PSIn\n"
            "{\n"
            "    float4 position [[position]];\n"
            "    float2 uv;\n"
            "    float4 tint;\n"
            "};\n"
            "fragment float4 main0(\n"
            "    PSIn in [[stage_in]],\n"
            "    texture2d<float> texDiff [[texture(3)]],\n"
            "    sampler samplertexDiff [[sampler(1)]])\n"
            "{\n"
            "    float4 texColor = texDiff.sample(samplertexDiff, in.uv);\n"
            "    return float4(texColor.r * in.tint.r, texColor.g * in.tint.g, texColor.b, 1.0);\n"
            "}\n";

        // 测试 2/3：位置 + 颜色，用于 stride 区分、PSO 缓存与 ColorMask R/B 测试
        const char *kColorVS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct VSIn\n"
            "{\n"
            "    float3 position [[attribute(0)]];\n"
            "    float4 color    [[attribute(1)]];\n"
            "};\n"
            "struct VSOut\n"
            "{\n"
            "    float4 position [[position]];\n"
            "    float4 color;\n"
            "};\n"
            "vertex VSOut main0(VSIn in [[stage_in]])\n"
            "{\n"
            "    VSOut out;\n"
            "    out.position = float4(in.position, 1.0);\n"
            "    out.color = in.color;\n"
            "    return out;\n"
            "}\n";

        const char *kColorPS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct PSIn\n"
            "{\n"
            "    float4 position [[position]];\n"
            "    float4 color;\n"
            "};\n"
            "fragment float4 main0(PSIn in [[stage_in]])\n"
            "{\n"
            "    return in.color;\n"
            "}\n";

        // 负向着色器：只有 fragment 入口
        const char *kFragmentOnlyMSL =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "fragment float4 main0() { return float4(1.0); }\n";

        // 负向着色器：buffer(23) 侵占 VB 保留区
        const char *kReservedSlotMSL =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct BadCB { float4 v; };\n"
            "vertex float4 main0(constant BadCB &cb [[buffer(23)]]) { return cb.v; }\n";

        // 负向着色器：语法错误
        const char *kBrokenMSL =
            "#include <metal_stdlib>\n"
            "vertex float4 main0( { syntax error ;;\n";

        struct PerDrawData
        {
            Matrix4 objectToWorld;
            Matrix4 worldToObject;
        };

        struct PerFrameData
        {
            Matrix4 matrixV;
            Matrix4 matrixP;
            Matrix4 matrixVP;
        };

        struct Vertex28
        {
            float x, y, z;
            float r, g, b, a;
        };

        struct Vertex40
        {
            float x, y, z;
            float r, g, b, a;
            float pad[3];
        };

        struct Pos16
        {
            float x, y, z, pad;
        };

        struct UV8
        {
            float u, v;
        };

        class CaseFirstFrame : public IMetalProbeCase
        {
        public:
            const char *getName() const override { return "first-frame"; }

            TResult setup(RHIContext *ctx) override
            {
                if (!runShaderReflectAndNegativeChecks(ctx))
                {
                    return T3D_ERR_FAIL;
                }

                // 创建离屏渲染目标
                mRTCoexistTex = T3D_TEXTURE_MGR.createRenderTexture(
                    "Probe_Coexist", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mRTTmpTex = T3D_TEXTURE_MGR.createRenderTexture(
                    "Probe_Tmp", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mRTStrideTex = T3D_TEXTURE_MGR.createRenderTexture(
                    "Probe_Stride", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mRTMaskRedTex = T3D_TEXTURE_MGR.createRenderTexture(
                    "Probe_MaskR", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mRTMaskBlueTex = T3D_TEXTURE_MGR.createRenderTexture(
                    "Probe_MaskB", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);

                if (!CheckCond(mRTCoexistTex != nullptr && mRTTmpTex != nullptr
                        && mRTStrideTex != nullptr && mRTMaskRedTex != nullptr
                        && mRTMaskBlueTex != nullptr,
                    "create offscreen RenderTextures"))
                {
                    return T3D_ERR_FAIL;
                }

                mRTCoexist = RenderTarget::create(mRTCoexistTex);
                mRTTmp = RenderTarget::create(mRTTmpTex);
                mRTStride = RenderTarget::create(mRTStrideTex);
                mRTMaskRed = RenderTarget::create(mRTMaskRedTex);
                mRTMaskBlue = RenderTarget::create(mRTMaskBlueTex);

                // 创建采样测试纹理（4x4，纯色 (200, 160, 80, 255)）
                std::vector<uint8_t> texPixels(4 * 4 * 4);
                for (size_t i = 0; i < 16; ++i)
                {
                    texPixels[i * 4 + 0] = 200;
                    texPixels[i * 4 + 1] = 160;
                    texPixels[i * 4 + 2] = 80;
                    texPixels[i * 4 + 3] = 255;
                }
                Buffer texBuf = makeOwnedBuffer(texPixels.data(), texPixels.size());
                mSampleTex = T3D_TEXTURE_MGR.createTexture2D(
                    "Probe_SampleTex", 4, 4, PixelFormat::E_PF_R8G8B8A8, texBuf, 1, 1, 0);
                if (!CheckCond(mSampleTex != nullptr && mSampleTex->getPixelBuffer() != nullptr,
                    "create sample texture"))
                {
                    return T3D_ERR_FAIL;
                }

                SamplerDesc samplerDesc;
                samplerDesc.MinFilter = FilterOptions::kPoint;
                samplerDesc.MagFilter = FilterOptions::kPoint;
                samplerDesc.MipFilter = FilterOptions::kNone;
                mSampler = T3D_RENDER_STATE_MGR.loadSamplerState(samplerDesc);
                if (!CheckCond(mSampler != nullptr, "create sampler state"))
                {
                    return T3D_ERR_FAIL;
                }

                // 创建常规状态
                RasterizerDesc rsDesc;
                rsDesc.CullMode = CullingMode::kNone;
                mRasterState = T3D_RENDER_STATE_MGR.loadRasterizerState(rsDesc);

                DepthStencilDesc dsDesc;
                dsDesc.DepthTestEnable = false;
                dsDesc.DepthWriteEnable = false;
                mDepthState = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsDesc);

                BlendDesc defaultBlend;
                mBlendDefault = T3D_RENDER_STATE_MGR.loadBlendState(defaultBlend);

                BlendDesc redMaskBlend;
                redMaskBlend.RenderTargetStates[0].BlendEnable = false;
                redMaskBlend.RenderTargetStates[0].ColorMask = kWriteMaskRed;
                mBlendMaskRed = T3D_RENDER_STATE_MGR.loadBlendState(redMaskBlend);

                BlendDesc blueMaskBlend;
                blueMaskBlend.RenderTargetStates[0].BlendEnable = false;
                blueMaskBlend.RenderTargetStates[0].ColorMask = kWriteMaskBlue;
                mBlendMaskBlue = T3D_RENDER_STATE_MGR.loadBlendState(blueMaskBlend);

                // 创建 Coexist 组着色器与顶点声明（slot 0 = position, slot 7 = uv）
                mCoexistVS = createCompiledShader(SHADER_STAGE::kVertex, kCoexistVS);
                mCoexistPS = createCompiledShader(SHADER_STAGE::kPixel, kCoexistPS);
                if (!CheckCond(mCoexistVS != nullptr && mCoexistPS != nullptr, "compile coexist shaders"))
                {
                    return T3D_ERR_FAIL;
                }

                VertexAttributes coexistAttrs(2);
                coexistAttrs[0] = VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
                    VertexAttribute::Semantic::E_VAS_POSITION, 0);
                coexistAttrs[1] = VertexAttribute(7, 0, VertexAttribute::Type::E_VAT_FLOAT2,
                    VertexAttribute::Semantic::E_VAS_TEXCOORD, 0);
                mCoexistVD = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(coexistAttrs, mCoexistVS.get());
                if (!CheckCond(mCoexistVD != nullptr, "load coexist VD"))
                {
                    return T3D_ERR_FAIL;
                }

                // 全屏大三角形 VB0 (stride=16) 和 VB7 (stride=8)
                const Pos16 posData[3] = {
                    { -1.0f, -1.0f, 0.0f, 0.0f },
                    {  3.0f, -1.0f, 0.0f, 0.0f },
                    { -1.0f,  3.0f, 0.0f, 0.0f },
                };
                const UV8 uvData[3] = {
                    { 0.5f, 0.5f },
                    { 0.5f, 0.5f },
                    { 0.5f, 0.5f },
                };
                mVBPos0 = createVB(sizeof(Pos16), 3, posData, sizeof(posData));
                mVBUV7 = createVB(sizeof(UV8), 3, uvData, sizeof(uvData));

                // 常量缓冲 CB0 / CB1：
                // perDraw.objectToWorld = Identity, worldToObject[0][0] = 0.5 -> R = 200 * 0.5 = 100
                // perFrame.matrixVP = Identity, matrixV[0][0] = 0.5 -> G = 160 * 0.5 = 80
                // B = 80, A = 255 -> 期望像素 (100, 80, 80, 255)
                PerDrawData perDraw {};
                perDraw.objectToWorld = Matrix4::IDENTITY;
                perDraw.worldToObject = Matrix4::IDENTITY;
                perDraw.worldToObject[0][0] = 0.5f;
                PerFrameData perFrame {};
                perFrame.matrixV = Matrix4::IDENTITY;
                perFrame.matrixV[0][0] = 0.5f;
                perFrame.matrixP = Matrix4::IDENTITY;
                perFrame.matrixVP = Matrix4::IDENTITY;
                mCB0 = createCB("Tiny3DPerDraw", 0, &perDraw, sizeof(perDraw));
                mCB1 = createCB("Tiny3DPerFrame", 1, &perFrame, sizeof(perFrame));

                // 创建 Color 组着色器与不同 stride 的 VB（stride=28 vs stride=40）
                mColorVS = createCompiledShader(SHADER_STAGE::kVertex, kColorVS);
                mColorPS = createCompiledShader(SHADER_STAGE::kPixel, kColorPS);
                if (!CheckCond(mColorVS != nullptr && mColorPS != nullptr, "compile color shaders"))
                {
                    return T3D_ERR_FAIL;
                }

                VertexAttributes colorAttrs(2);
                colorAttrs[0] = VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
                    VertexAttribute::Semantic::E_VAS_POSITION, 0);
                colorAttrs[1] = VertexAttribute(0, 12, VertexAttribute::Type::E_VAT_FLOAT4,
                    VertexAttribute::Semantic::E_VAS_DIFFUSE, 0);
                mColorVD = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(colorAttrs, mColorVS.get());
                if (!CheckCond(mColorVD != nullptr, "load color VD"))
                {
                    return T3D_ERR_FAIL;
                }

                // 左半区覆盖的纯绿三角形（stride = 28）
                const Vertex28 v28[3] = {
                    { -1.0f, -1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f },
                    {  0.0f, -1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f },
                    { -1.0f,  3.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f },
                };
                // 右半区覆盖的纯黄三角形（stride = 40，多 12 字节 padding）
                const Vertex40 v40[3] = {
                    {  0.0f, -1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, {0, 0, 0} },
                    {  2.0f, -1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, {0, 0, 0} },
                    {  0.0f,  3.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, {0, 0, 0} },
                };
                // 全屏白色三角形（stride = 28，用于 R/B 写掩码测试）
                const Vertex28 vWhite[3] = {
                    { -1.0f, -1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f },
                    {  3.0f, -1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f },
                    { -1.0f,  3.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f },
                };
                mVBStride28 = createVB(sizeof(Vertex28), 3, v28, sizeof(v28));
                mVBStride40 = createVB(sizeof(Vertex40), 3, v40, sizeof(v40));
                mVBWhite = createVB(sizeof(Vertex28), 3, vWhite, sizeof(vWhite));

                if (!CheckCond(mVBPos0 != nullptr && mVBUV7 != nullptr
                        && mCB0 != nullptr && mCB1 != nullptr
                        && mVBStride28 != nullptr && mVBStride40 != nullptr
                        && mVBWhite != nullptr,
                    "create VBs and CBs"))
                {
                    return T3D_ERR_FAIL;
                }

                // 边界与负向绑定 API 测试
                if (!runSlotBoundaryNegativeChecks(ctx))
                {
                    return T3D_ERR_FAIL;
                }

                return T3D_OK;
            }

            TResult record(RHIContext *ctx) override
            {
                resetMetalDiagnostics(ctx);

                // =============================================================
                // 子测试 1：预绑定（encoder 创建前）+ CB 0/1 与 VB 0/7 共存 +
                //          纹理槽 3 / 采样器槽 1 + 跨 encoder 自动重放
                // =============================================================
                ctx->setRenderTarget(mRTCoexist);
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                // 注意：此时 encoder 为 nil，故意在无 encoder 时绑定全部资源
                ctx->setViewport(Viewport{0.0f, 0.0f, 0.5f, 1.0f, 0.0f, 1.0f});
                ctx->setRasterizerState(mRasterState);
                ctx->setDepthStencilState(mDepthState);
                ctx->setBlendState(mBlendDefault);
                ctx->setVertexShader(mCoexistVS);
                ctx->setPixelShader(mCoexistPS);
                ctx->setVertexDeclaration(mCoexistVD);
                ctx->setPrimitiveType(PrimitiveType::kTriangleList);

                VertexBuffers vbs0 = { mVBPos0 };
                VertexStrides strides0 = { sizeof(Pos16) };
                VertexOffsets offsets0 = { 0 };
                if (!CheckCond(T3D_SUCCEEDED(ctx->setVertexBuffers(0, vbs0, strides0, offsets0)), "bind VB slot 0"))
                    return T3D_ERR_FAIL;

                VertexBuffers vbs7 = { mVBUV7 };
                VertexStrides strides7 = { sizeof(UV8) };
                VertexOffsets offsets7 = { 0 };
                if (!CheckCond(T3D_SUCCEEDED(ctx->setVertexBuffers(7, vbs7, strides7, offsets7)), "bind VB slot 7"))
                    return T3D_ERR_FAIL;

                ConstantBuffers cbs = { mCB0, mCB1 };
                ConstantBufferRanges cbRanges = {};
                if (!CheckCond(T3D_SUCCEEDED(ctx->setVSConstantBuffers(0, cbs, cbRanges)), "bind VS CB 0..1"))
                    return T3D_ERR_FAIL;

                PixelBuffers texs = { mSampleTex->getPixelBuffer() };
                TextureSubresources subs = {};
                if (!CheckCond(T3D_SUCCEEDED(ctx->setPSPixelBuffers(3, texs, subs)), "bind PS tex slot 3"))
                    return T3D_ERR_FAIL;

                Samplers sams = { mSampler };
                if (!CheckCond(T3D_SUCCEEDED(ctx->setPSSamplers(1, sams)), "bind PS sampler slot 1"))
                    return T3D_ERR_FAIL;

                // 第一次绘制（左半区）：创建 encoder #1 并全量重放预绑定资源
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "draw coexist left half"))
                    return T3D_ERR_FAIL;

                // 切换 RT 关闭旧 encoder，验证跨 encoder 重放（不重新调用 setVertexBuffers / setVSConstantBuffers / setPSPixelBuffers / setPSSamplers）
                ctx->setRenderTarget(mRTTmp);
                ctx->clearColor(ColorRGBA(0.2f, 0.2f, 0.2f, 1.0f));
                ctx->beginPass();
                ctx->endPass();

                // 切回 mRTCoexist，仅把 viewport 移至右半区，直接 draw
                ctx->setRenderTarget(mRTCoexist);
                ctx->setViewport(Viewport{0.5f, 0.0f, 0.5f, 1.0f, 0.0f, 1.0f});
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "draw coexist right half across new encoder"))
                    return T3D_ERR_FAIL;

                const MetalDiagnostics diagAfterCoexist = getMetalDiagnostics(ctx);
                if (!CheckCond(diagAfterCoexist.encoderCreations >= 3, "multiple encoders created for cross-encoder replay")
                    || !CheckCond(diagAfterCoexist.drawCalls == 2, "two draws recorded for coexist test"))
                {
                    return T3D_ERR_FAIL;
                }

                // =============================================================
                // 子测试 2：不同 stride 布局 & PSO 缓存命中 / 拆分 & blendConstant 不触发 miss
                // =============================================================
                ctx->setRenderTarget(mRTStride);
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->setVertexShader(mColorVS);
                ctx->setPixelShader(mColorPS);
                ctx->setVertexDeclaration(mColorVD);
                ctx->setBlendState(mBlendDefault);

                // Draw A：stride = 28 -> PSO miss
                VertexBuffers vb28 = { mVBStride28 };
                VertexStrides s28 = { sizeof(Vertex28) };
                VertexOffsets off0 = { 0 };
                ctx->setVertexBuffers(0, vb28, s28, off0);
                const MetalDiagnostics beforeStride28 = getMetalDiagnostics(ctx);
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "draw stride=28 first time"))
                    return T3D_ERR_FAIL;
                const MetalDiagnostics afterStride28First = getMetalDiagnostics(ctx);
                if (!CheckCond(afterStride28First.psoCacheMisses == beforeStride28.psoCacheMisses + 1,
                    "stride=28 first draw must miss PSO cache"))
                    return T3D_ERR_FAIL;

                // 修改动态 blendConstant，再画同 stride=28 -> 必须命中 PSO 缓存！
                ctx->setBlendConstant(ColorRGBA(0.25f, 0.5f, 0.75f, 1.0f));
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "draw stride=28 second time with new blendConstant"))
                    return T3D_ERR_FAIL;
                const MetalDiagnostics afterStride28Second = getMetalDiagnostics(ctx);
                if (!CheckCond(afterStride28Second.psoCacheHits == afterStride28First.psoCacheHits + 1
                        && afterStride28Second.psoCacheMisses == afterStride28First.psoCacheMisses,
                    "blendConstant change must hit existing PSO cache"))
                    return T3D_ERR_FAIL;

                // Draw B：同一 VertexDeclaration，但换 stride = 40 -> 必须拆分新 PSO（miss）！
                VertexBuffers vb40 = { mVBStride40 };
                VertexStrides s40 = { sizeof(Vertex40) };
                ctx->setVertexBuffers(0, vb40, s40, off0);
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "draw stride=40"))
                    return T3D_ERR_FAIL;
                const MetalDiagnostics afterStride40 = getMetalDiagnostics(ctx);
                if (!CheckCond(afterStride40.psoCacheMisses == afterStride28Second.psoCacheMisses + 1,
                    "different VB stride must create distinct PSO"))
                    return T3D_ERR_FAIL;

                // 非法 stride（4 < 28）必须拒绝且不污染 PSO 缓存
                VertexStrides sBad = { 4 };
                ctx->setVertexBuffers(0, vb28, sBad, off0);
                const TResult badStrideRet = ctx->render(3, 0);
                const MetalDiagnostics afterBadStride = getMetalDiagnostics(ctx);
                if (!CheckCond(T3D_FAILED(badStrideRet), "stride < attribute extent must fail")
                    || !CheckCond(afterBadStride.psoCacheSize == afterStride40.psoCacheSize,
                        "failed PSO must not be cached")
                    || !CheckCond(afterBadStride.rejectedDraws == afterStride40.rejectedDraws + 1,
                        "rejectedDraws must increment on invalid stride"))
                    return T3D_ERR_FAIL;

                // =============================================================
                // 子测试 3：同一 encoder 内显式 nullptr 解绑并拒绝非法绘制
                // =============================================================
                VertexBuffers vbNull = { nullptr };
                VertexStrides emptyStrides = {};
                VertexOffsets emptyOffsets = {};
                if (!CheckCond(T3D_SUCCEEDED(ctx->setVertexBuffers(0, vbNull, emptyStrides, emptyOffsets)),
                    "explicit nullptr unbind VB slot 0"))
                    return T3D_ERR_FAIL;

                const MetalDiagnostics beforeUnboundDraw = getMetalDiagnostics(ctx);
                const TResult unboundDrawRet = ctx->render(3, 0);
                const MetalDiagnostics afterUnboundDraw = getMetalDiagnostics(ctx);
                if (!CheckCond(T3D_FAILED(unboundDrawRet), "draw with unbound required VB must be rejected")
                    || !CheckCond(afterUnboundDraw.rejectedDraws == beforeUnboundDraw.rejectedDraws + 1,
                        "rejectedDraws incremented on unbound VB")
                    || !CheckCond(afterUnboundDraw.drawCalls == beforeUnboundDraw.drawCalls,
                        "drawCalls must not increment on rejected draw"))
                    return T3D_ERR_FAIL;

                // 缺 IB 的 indexed draw 必须拒绝
                ctx->setVertexBuffers(0, vb28, s28, off0);
                ctx->setIndexBuffer(nullptr);
                const TResult noIBRet = ctx->render(3, 0, 0);
                if (!CheckCond(T3D_FAILED(noIBRet), "indexed draw without IB must be rejected"))
                    return T3D_ERR_FAIL;

                // =============================================================
                // 子测试 4：ColorMask R / B 独立单通道写掩码（防位序反转）
                // =============================================================
                VertexBuffers vbWhite = { mVBWhite };
                ctx->setVertexBuffers(0, vbWhite, s28, off0);

                // 只写 R 通道 -> (255, 0, 0, 0)
                ctx->setRenderTarget(mRTMaskRed);
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f));
                ctx->setBlendState(mBlendMaskRed);
                const MetalDiagnostics beforeMaskR = getMetalDiagnostics(ctx);
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "draw with kWriteMaskRed"))
                    return T3D_ERR_FAIL;

                // 只写 B 通道 -> (0, 0, 255, 0)，且必须拆分不同 PSO
                ctx->setRenderTarget(mRTMaskBlue);
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f));
                ctx->setBlendState(mBlendMaskBlue);
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "draw with kWriteMaskBlue"))
                    return T3D_ERR_FAIL;
                const MetalDiagnostics afterMaskB = getMetalDiagnostics(ctx);
                if (!CheckCond(afterMaskB.psoCacheMisses >= beforeMaskR.psoCacheMisses + 2,
                    "distinct ColorMask (R vs B) must produce distinct PSO entries"))
                    return T3D_ERR_FAIL;

                // 恢复默认窗口目标，结束离屏 pass
                ctx->resetRenderTarget();
                return T3D_OK;
            }

            TResult verify(RHIContext *ctx) override
            {
                // 1. 验证 CB 0/1 + VB 0/7 + tex 3 / sampler 1 + 跨 encoder 重放像素
                std::vector<uint8_t> coexistPixels;
                if (!CheckCond(ReadbackRGBA8(ctx, mRTCoexistTex, coexistPixels), "readback Probe_Coexist"))
                    return T3D_ERR_FAIL;
                // 左半区 (16, 32) 与右半区 (48, 32) 均应为 (100, 80, 80, 255)
                if (!CheckPixelNear(coexistPixels, kRTSize, 16, 32, 100, 80, 80, 255, 2, "coexist-left")
                    || !CheckPixelNear(coexistPixels, kRTSize, 48, 32, 100, 80, 80, 255, 2, "coexist-right-replay"))
                    return T3D_ERR_FAIL;

                // 2. 验证 stride = 28（左半绿）与 stride = 40（右半黄）
                std::vector<uint8_t> stridePixels;
                if (!CheckCond(ReadbackRGBA8(ctx, mRTStrideTex, stridePixels), "readback Probe_Stride"))
                    return T3D_ERR_FAIL;
                if (!CheckPixelNear(stridePixels, kRTSize, 16, 32, 0, 255, 0, 255, 2, "stride-28-left-green")
                    || !CheckPixelNear(stridePixels, kRTSize, 48, 32, 255, 255, 0, 255, 2, "stride-40-right-yellow"))
                    return T3D_ERR_FAIL;

                // 3. 验证 R / B 单通道写掩码
                std::vector<uint8_t> maskRedPixels;
                std::vector<uint8_t> maskBluePixels;
                if (!CheckCond(ReadbackRGBA8(ctx, mRTMaskRedTex, maskRedPixels), "readback Probe_MaskR")
                    || !CheckCond(ReadbackRGBA8(ctx, mRTMaskBlueTex, maskBluePixels), "readback Probe_MaskB"))
                    return T3D_ERR_FAIL;
                if (!CheckPixelNear(maskRedPixels, kRTSize, 32, 32, 255, 0, 0, 0, 1, "color-mask-red-only")
                    || !CheckPixelNear(maskBluePixels, kRTSize, 32, 32, 0, 0, 255, 0, 1, "color-mask-blue-only"))
                    return T3D_ERR_FAIL;

                const MetalDiagnostics diag = getMetalDiagnostics(ctx);
                printf("[first-frame] diagnostics: draws=%llu rejected=%llu encoders=%llu psoSize=%zu psoHits=%llu psoMisses=%llu libHits=%llu libMisses=%llu\n",
                    (unsigned long long)diag.drawCalls,
                    (unsigned long long)diag.rejectedDraws,
                    (unsigned long long)diag.encoderCreations,
                    diag.psoCacheSize,
                    (unsigned long long)diag.psoCacheHits,
                    (unsigned long long)diag.psoCacheMisses,
                    (unsigned long long)diag.libraryCacheHits,
                    (unsigned long long)diag.libraryCacheMisses);
                fflush(stdout);

                return CheckCond(diag.drawCalls >= 7 && diag.rejectedDraws >= 3,
                    "final diagnostic counters") ? T3D_OK : T3D_ERR_FAIL;
            }

            void cleanup() override
            {
                mRTCoexist = nullptr;
                mRTTmp = nullptr;
                mRTStride = nullptr;
                mRTMaskRed = nullptr;
                mRTMaskBlue = nullptr;

                auto unloadTex = [](RenderTexturePtr &tex) {
                    if (tex != nullptr)
                    {
                        T3D_TEXTURE_MGR.unload(tex);
                        tex = nullptr;
                    }
                };
                unloadTex(mRTCoexistTex);
                unloadTex(mRTTmpTex);
                unloadTex(mRTStrideTex);
                unloadTex(mRTMaskRedTex);
                unloadTex(mRTMaskBlueTex);

                if (mSampleTex != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(mSampleTex);
                    mSampleTex = nullptr;
                }

                mCoexistVD = nullptr;
                mColorVD = nullptr;
                mCoexistVS = nullptr;
                mCoexistPS = nullptr;
                mColorVS = nullptr;
                mColorPS = nullptr;
                mVBPos0 = nullptr;
                mVBUV7 = nullptr;
                mVBStride28 = nullptr;
                mVBStride40 = nullptr;
                mVBWhite = nullptr;
                mCB0 = nullptr;
                mCB1 = nullptr;
                mSampler = nullptr;
                mRasterState = nullptr;
                mDepthState = nullptr;
                mBlendDefault = nullptr;
                mBlendMaskRed = nullptr;
                mBlendMaskBlue = nullptr;
            }

        private:
            ShaderVariantPtr createRawShader(SHADER_STAGE stage, const char *code)
            {
                ShaderKeyword kw;
                kw.addKeyword("");
                kw.generate();
                ShaderVariantPtr sv = ShaderVariant::create(std::move(kw), code, code != nullptr ? strlen(code) : 0);
                sv->setShaderStage(stage);
                sv->setLanguage(SHADER_LANGUAGE::kMSL);
                return sv;
            }

            ShaderVariantPtr createCompiledShader(SHADER_STAGE stage, const char *code)
            {
                ShaderVariantPtr sv = createRawShader(stage, code);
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

            VertexBufferPtr createVB(uint32_t stride, uint32_t count, const void *data, size_t bytes)
            {
                Buffer buf = makeOwnedBuffer(data, bytes);
                return T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                    stride, count, buf, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
            }

            ConstantBufferPtr createCB(const char *name, uint32_t binding, const void *data, size_t bytes)
            {
                Buffer buf = makeOwnedBuffer(data, bytes);
                return T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
                    name, binding, buf, MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
            }

            bool runShaderReflectAndNegativeChecks(RHIContext *ctx)
            {
                // 1. VS 反射与 reflect() -> invalidateRHI() -> compile() 契约校验
                ShaderVariantPtr vs = createRawShader(SHADER_STAGE::kVertex, kCoexistVS);
                if (!CheckCond(T3D_SUCCEEDED(vs->reflect()), "VS reflect() succeeds"))
                    return false;
                if (!CheckCond(!vs->hasCompiled() && vs->getRHIShader() == nullptr,
                    "reflect() must leave shader uncompiled via invalidateRHI()"))
                    return false;

                const ShaderConstantParams &cbParams = vs->getShaderConstantParams();
                if (!CheckCond(cbParams.size() == 5, "VS reflects 5 constant members across 2 CBs"))
                    return false;

                auto checkMember = [&](const char *name, const char *cbName, uint32_t binding, uint32_t offset, uint32_t size) -> bool {
                    auto it = cbParams.find(name);
                    if (it == cbParams.end() || it->second == nullptr)
                    {
                        return false;
                    }
                    const ShaderConstantParamPtr &p = it->second;
                    return p->getCBufferName() == cbName
                        && p->getBindingPoint() == binding
                        && p->getDataOffset() == offset
                        && p->getDataSize() == size;
                };
                if (!CheckCond(checkMember("tiny3d_ObjectToWorld", "Tiny3DPerDraw", 0, 0, 64)
                        && checkMember("tiny3d_WorldToObject", "Tiny3DPerDraw", 0, 64, 64)
                        && checkMember("tiny3d_MatrixV", "Tiny3DPerFrame", 1, 0, 64)
                        && checkMember("tiny3d_MatrixP", "Tiny3DPerFrame", 1, 64, 64)
                        && checkMember("tiny3d_MatrixVP", "Tiny3DPerFrame", 1, 128, 64),
                    "VS CB members binding/offset/size exact match"))
                    return false;

                if (!CheckCond(T3D_SUCCEEDED(vs->compile()) && vs->hasCompiled() && vs->getRHIShader() != nullptr,
                    "VS compile() succeeds and populates RHIShader"))
                    return false;

                // 2. PS 反射（纹理槽 3 与采样器槽 1 不一致）
                ShaderVariantPtr ps = createRawShader(SHADER_STAGE::kPixel, kCoexistPS);
                if (!CheckCond(T3D_SUCCEEDED(ps->reflect()), "PS reflect() succeeds"))
                    return false;
                const ShaderSamplerParams &samParams = ps->getShaderSamplerParams();
                if (!CheckCond(samParams.size() == 1, "PS reflects 1 sampler param"))
                    return false;
                const auto it = samParams.find("texDiff");
                if (!CheckCond(it != samParams.end() && it->second != nullptr
                        && it->second->hasTexture() && it->second->hasSampler()
                        && it->second->getTexBinding() == 3 && it->second->getSamplerBinding() == 1,
                    "PS reflects texDiff at texture(3) paired with sampler(1)"))
                    return false;
                if (!CheckCond(T3D_SUCCEEDED(ps->compile()) && ps->getRHIShader() != nullptr,
                    "PS compile() succeeds"))
                    return false;

                // 3. 负向：仅含 fragment 入口作为 VS 必须失败（禁止回退 firstObject）
                ShaderVariantPtr wrongStageVS = createRawShader(SHADER_STAGE::kVertex, kFragmentOnlyMSL);
                if (!CheckCond(T3D_FAILED(ctx->compileShader(wrongStageVS))
                        && ctx->createVertexShader(wrongStageVS) == nullptr,
                    "fragment-only shader must fail for Vertex stage"))
                    return false;

                // 4. 负向：语法错误源码必须失败
                ShaderVariantPtr brokenVS = createRawShader(SHADER_STAGE::kVertex, kBrokenMSL);
                if (!CheckCond(T3D_FAILED(ctx->compileShader(brokenVS))
                        && ctx->createVertexShader(brokenVS) == nullptr,
                    "syntax-broken MSL must fail"))
                    return false;

                // 5. 负向：[[buffer(23)]] 越界进入 VB 保留区必须被反射拒绝且不留半成品
                ShaderVariantPtr badSlotVS = createRawShader(SHADER_STAGE::kVertex, kReservedSlotMSL);
                ShaderConstantParams tmpCBs;
                ShaderSamplerParams tmpSams;
                const TResult badSlotRet = ctx->reflectShaderAllBindings(badSlotVS, tmpCBs, tmpSams);
                if (!CheckCond(badSlotRet == T3D_ERR_METAL_SHADER && tmpCBs.empty() && tmpSams.empty(),
                    "[[buffer(23)]] must return T3D_ERR_METAL_SHADER with empty outputs"))
                    return false;

                // 6. 负向：HS / DS / GS 全部显式拒绝（nullptr 清除调用保持 T3D_OK）
                ShaderVariantPtr hs = createRawShader(SHADER_STAGE::kHull, kCoexistVS);
                ShaderVariantPtr ds = createRawShader(SHADER_STAGE::kDomain, kCoexistVS);
                ShaderVariantPtr gs = createRawShader(SHADER_STAGE::kGeometry, kCoexistVS);

                if (!CheckCond(ctx->createHullShader(hs) == nullptr
                        && ctx->createDomainShader(ds) == nullptr
                        && ctx->createGeometryShader(gs) == nullptr,
                    "create HS/DS/GS must return nullptr"))
                    return false;

                if (!CheckCond(ctx->setHullShader(nullptr) == T3D_OK
                        && ctx->setDomainShader(nullptr) == T3D_OK
                        && ctx->setGeometryShader(nullptr) == T3D_OK,
                    "set HS/DS/GS(nullptr) must return T3D_OK"))
                    return false;

                ConstantBuffers emptyCBs;
                ConstantBufferRanges emptyRanges;
                PixelBuffers emptyPBs;
                TextureSubresources emptySubs;
                Samplers emptySams;
                if (!CheckCond(ctx->setHullShader(hs) == T3D_ERR_NOT_IMPLEMENT
                        && ctx->setDomainShader(ds) == T3D_ERR_NOT_IMPLEMENT
                        && ctx->setGeometryShader(gs) == T3D_ERR_NOT_IMPLEMENT
                        && ctx->setHSConstantBuffers(0, emptyCBs, emptyRanges) == T3D_ERR_NOT_IMPLEMENT
                        && ctx->setHSPixelBuffers(0, emptyPBs, emptySubs) == T3D_ERR_NOT_IMPLEMENT
                        && ctx->setHSSamplers(0, emptySams) == T3D_ERR_NOT_IMPLEMENT
                        && ctx->setDSConstantBuffers(0, emptyCBs, emptyRanges) == T3D_ERR_NOT_IMPLEMENT
                        && ctx->setDSPixelBuffers(0, emptyPBs, emptySubs) == T3D_ERR_NOT_IMPLEMENT
                        && ctx->setDSSamplers(0, emptySams) == T3D_ERR_NOT_IMPLEMENT
                        && ctx->setGSConstantBuffers(0, emptyCBs, emptyRanges) == T3D_ERR_NOT_IMPLEMENT
                        && ctx->setGSPixelBuffers(0, emptyPBs, emptySubs) == T3D_ERR_NOT_IMPLEMENT
                        && ctx->setGSSamplers(0, emptySams) == T3D_ERR_NOT_IMPLEMENT
                        && ctx->compileShader(hs) == T3D_ERR_NOT_IMPLEMENT
                        && ctx->reflectShaderAllBindings(gs, tmpCBs, tmpSams) == T3D_ERR_NOT_IMPLEMENT,
                    "non-null HS/DS/GS requests must return T3D_ERR_NOT_IMPLEMENT"))
                    return false;

                return true;
            }

            bool runSlotBoundaryNegativeChecks(RHIContext *ctx)
            {
                VertexBuffers vbs1 = { mVBPos0 };
                VertexStrides s1 = { sizeof(Pos16) };
                VertexOffsets o1 = { 0 };
                if (!CheckCond(ctx->setVertexBuffers(8, vbs1, s1, o1) == T3D_ERR_OUT_OF_BOUND,
                    "VB slot 8 must return T3D_ERR_OUT_OF_BOUND"))
                    return false;

                ConstantBuffers cbs1 = { mCB0 };
                ConstantBufferRanges r0 = {};
                if (!CheckCond(ctx->setVSConstantBuffers(23, cbs1, r0) == T3D_ERR_OUT_OF_BOUND
                        && ctx->setPSConstantBuffers(23, cbs1, r0) == T3D_ERR_OUT_OF_BOUND,
                    "CB slot 23 must return T3D_ERR_OUT_OF_BOUND"))
                    return false;

                PixelBuffers pbs1 = { mSampleTex->getPixelBuffer() };
                TextureSubresources subs0 = {};
                if (!CheckCond(ctx->setVSPixelBuffers(31, pbs1, subs0) == T3D_ERR_OUT_OF_BOUND
                        && ctx->setPSPixelBuffers(31, pbs1, subs0) == T3D_ERR_OUT_OF_BOUND,
                    "Texture slot 31 must return T3D_ERR_OUT_OF_BOUND"))
                    return false;

                Samplers sams1 = { mSampler };
                if (!CheckCond(ctx->setVSSamplers(16, sams1) == T3D_ERR_OUT_OF_BOUND
                        && ctx->setPSSamplers(16, sams1) == T3D_ERR_OUT_OF_BOUND,
                    "Sampler slot 16 must return T3D_ERR_OUT_OF_BOUND"))
                    return false;

                return true;
            }

            RenderTexturePtr     mRTCoexistTex;
            RenderTexturePtr     mRTTmpTex;
            RenderTexturePtr     mRTStrideTex;
            RenderTexturePtr     mRTMaskRedTex;
            RenderTexturePtr     mRTMaskBlueTex;

            RenderTargetPtr      mRTCoexist;
            RenderTargetPtr      mRTTmp;
            RenderTargetPtr      mRTStride;
            RenderTargetPtr      mRTMaskRed;
            RenderTargetPtr      mRTMaskBlue;

            Texture2DPtr         mSampleTex;
            SamplerStatePtr      mSampler;
            RasterizerStatePtr   mRasterState;
            DepthStencilStatePtr mDepthState;
            BlendStatePtr        mBlendDefault;
            BlendStatePtr        mBlendMaskRed;
            BlendStatePtr        mBlendMaskBlue;

            ShaderVariantPtr     mCoexistVS;
            ShaderVariantPtr     mCoexistPS;
            VertexDeclarationPtr mCoexistVD;

            ShaderVariantPtr     mColorVS;
            ShaderVariantPtr     mColorPS;
            VertexDeclarationPtr mColorVD;

            VertexBufferPtr      mVBPos0;
            VertexBufferPtr      mVBUV7;
            VertexBufferPtr      mVBStride28;
            VertexBufferPtr      mVBStride40;
            VertexBufferPtr      mVBWhite;
            ConstantBufferPtr    mCB0;
            ConstantBufferPtr    mCB1;
        };
    }

    std::unique_ptr<IMetalProbeCase> createFirstFrameProbeCase()
    {
        return std::make_unique<CaseFirstFrame>();
    }
}
