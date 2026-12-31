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
#include "T3DMetalMSLReflect.h"
#include "T3DMetalPrerequisites.h"

#import <Metal/Metal.h>

#if !__has_feature(objc_arc)
#error "CaseReflection.mm must be compiled with ARC (-fobjc-arc)"
#endif

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        constexpr uint32_t kRTSize = 64;

        bool CheckCond(bool cond, const char *msg, uint32_t &comparisons)
        {
            ++comparisons;
            if (!cond)
            {
                fprintf(stderr, "[reflection FAIL] %s\n", msg);
                return false;
            }
            return true;
        }

        // 正例 1 VS：嵌套结构体 + 嵌套数组 + 矩阵 + half + packed_float3 + 显式填充 + 错位 buffer(2)
        const char *kComplexVS_MSL =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "\n"
            "struct NestedItem\n"
            "{\n"
            "    half hVal;\n"
            "    char pad0[2];\n"
            "    packed_float3 p3;\n"
            "    float4 vec;\n"
            "};\n"
            "\n"
            "struct ComplexVSParams\n"
            "{\n"
            "    float4x4 mvp;\n"
            "    NestedItem items[2];\n"
            "    float4 grid[2][2];\n"
            "    half2 h2;\n"
            "    char tailPad[6];\n"
            "    float gain;\n"
            "};\n"
            "\n"
            "struct VSIn\n"
            "{\n"
            "    float3 position [[attribute(0)]];\n"
            "    float2 uv       [[attribute(1)]];\n"
            "};\n"
            "\n"
            "struct VSOut\n"
            "{\n"
            "    float4 position [[position]];\n"
            "    float2 uv;\n"
            "    float4 vcolor;\n"
            "};\n"
            "\n"
            "vertex VSOut main0(\n"
            "    VSIn in [[stage_in]],\n"
            "    constant ComplexVSParams &cb [[buffer(2)]])\n"
            "{\n"
            "    VSOut out;\n"
            "    out.position = float4(in.position, 1.0f) * cb.mvp;\n"
            "    out.uv = in.uv;\n"
            "    float hSum = float(cb.items[0].hVal) + float(cb.h2.x) + float(cb.h2.y)\n"
            "        + float(cb.items[0].pad0[0]) * 0.0f + float(cb.tailPad[0]) * 0.0f;\n"
            "    float3 p3 = float3(cb.items[1].p3);\n"
            "    float4 g = cb.grid[1][1] + cb.items[1].vec;\n"
            "    out.vcolor = float4(p3.x + g.x, p3.y + g.y, p3.z + g.z, 1.0f) * (cb.gain + hSum * 0.0f);\n"
            "    return out;\n"
            "}\n";

        // 正例 1 PS：错位 buffer(1)、错位 texture(3/5/1/2)、错位 sampler(4/1)、共享 sampler、无采样器 .read()
        const char *kComplexPS_MSL =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "\n"
            "struct PSColorCB\n"
            "{\n"
            "    float4 tint;\n"
            "    half scale;\n"
            "    char _pad[2];\n"
            "    packed_float3 bias;\n"
            "};\n"
            "\n"
            "struct PSIn\n"
            "{\n"
            "    float4 position [[position]];\n"
            "    float2 uv;\n"
            "    float4 vcolor;\n"
            "};\n"
            "\n"
            "fragment float4 main0(\n"
            "    PSIn in [[stage_in]],\n"
            "    constant PSColorCB &cb [[buffer(1)]],\n"
            "    texture2d<float> texColorA [[texture(3)]],\n"
            "    texture2d<float> texColorB [[texture(5)]],\n"
            "    texture2d<float> texDirect [[texture(1)]],\n"
            "    texture2d<float> texPaired [[texture(2)]],\n"
            "    sampler samplertexPaired [[sampler(4)]],\n"
            "    sampler samplerLinearClamp [[sampler(1)]])\n"
            "{\n"
            "    float4 a = texColorA.sample(samplerLinearClamp, in.uv);\n"
            "    float4 b = texColorB.sample(samplerLinearClamp, in.uv);\n"
            "    float4 d = texDirect.read(uint2(0, 0));\n"
            "    float4 p = texPaired.sample(samplertexPaired, in.uv);\n"
            "    float3 combined = (a.rgb + b.rgb + d.rgb + p.rgb) * 0.25f * cb.tint.rgb * float(cb.scale)\n"
            "        + float3(cb.bias) + in.vcolor.rgb * 0.0f + float(cb._pad[0]) * 0.0f;\n"
            "    return float4(clamp(combined, 0.0f, 1.0f), 1.0f);\n"
            "}\n";

        // 正例 2：合法无资源入口（仅用于边界校验）
        const char *kEmptyResVS_MSL =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct VSOut { float4 position [[position]]; };\n"
            "vertex VSOut main0(uint vid [[vertex_id]])\n"
            "{\n"
            "    const float2 pos[3] = { float2(-1.0f, -1.0f), float2(3.0f, -1.0f), float2(-1.0f, 3.0f) };\n"
            "    VSOut out;\n"
            "    out.position = float4(pos[vid], 0.0f, 1.0f);\n"
            "    return out;\n"
            "}\n";

        const char *kEmptyResPS_MSL =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct PSIn { float4 position [[position]]; };\n"
            "fragment float4 main0(PSIn in [[stage_in]])\n"
            "{\n"
            "    (void)in;\n"
            "    return float4(0.0f, 1.0f, 0.0f, 1.0f);\n"
            "}\n";

        // 与 ComplexVSParams 严格按 Metal 布局对齐的 CPU 结构（208 字节）
        struct alignas(16) CPU_NestedItem
        {
            uint16_t hVal;      // offset 0 (half)
            int8_t   pad0[2];   // offset 2
            float    p3[3];     // offset 4 (packed_float3, size 12)
            float    vec[4];    // offset 16 (float4, size 16)
        };
        static_assert(sizeof(CPU_NestedItem) == 32, "CPU_NestedItem layout must be 32 bytes");

        struct alignas(16) CPU_ComplexVSParams
        {
            float          mvp[16];       // offset 0, size 64
            CPU_NestedItem items[2];      // offset 64, size 64
            float          grid[2][2][4]; // offset 128, size 64
            uint16_t       h2[2];         // offset 192, size 4
            int8_t         tailPad[6];    // offset 196, size 6
            int8_t         _align2[2];    // offset 202, implicit pad to 204
            float          gain;          // offset 204, size 4
        };
        static_assert(sizeof(CPU_ComplexVSParams) == 208, "CPU_ComplexVSParams layout must be 208 bytes");

        // 与 PSColorCB 严格按 Metal 布局对齐的 CPU 结构（32 字节）
        struct alignas(16) CPU_PSColorCB
        {
            float    tint[4];   // offset 0, size 16
            uint16_t scale;     // offset 16, size 2 (half 1.0 = 0x3C00)
            int8_t   _pad[2];   // offset 18, size 2
            float    bias[3];   // offset 20, size 12
        };
        static_assert(sizeof(CPU_PSColorCB) == 32, "CPU_PSColorCB layout must be 32 bytes");

        struct SimpleVertex
        {
            float x, y, z;
            float u, v;
        };

        Buffer MakeOwnedBuffer(const void *data, size_t bytes)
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

        TexturePtr CreateSolidTexture2D(const char *name, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
        {
            const uint32_t w = 4, h = 4;
            std::vector<uint8_t> pixels(w * h * 4);
            for (size_t i = 0; i < w * h; ++i)
            {
                pixels[i * 4 + 0] = r;
                pixels[i * 4 + 1] = g;
                pixels[i * 4 + 2] = b;
                pixels[i * 4 + 3] = a;
            }

            Buffer texBuf = MakeOwnedBuffer(pixels.data(), pixels.size());
            return T3D_TEXTURE_MGR.createTexture2D(
                name, w, h, PixelFormat::E_PF_R8G8B8A8, texBuf, 1, 1, 0);
        }

        ShaderVariantPtr MakeVariant(SHADER_STAGE stage, const char *code, size_t len)
        {
            ShaderKeyword kw;
            kw.addKeyword("");
            kw.generate();
            ShaderVariantPtr v = ShaderVariant::create(std::move(kw), code, len);
            v->setShaderStage(stage);
            v->setLanguage(SHADER_LANGUAGE::kMSL);
            return v;
        }

        ShaderVariantPtr MakeVariant(SHADER_STAGE stage, const char *code)
        {
            return MakeVariant(stage, code, code != nullptr ? strlen(code) : 0);
        }

        class CaseReflection final : public IMetalProbeCase
        {
        public:
            const char *getName() const override { return "reflection"; }

            TResult setup(RHIContext *ctx) override
            {
                if (ctx == nullptr)
                {
                    return T3D_ERR_INVALID_POINTER;
                }

                // 1. 静态正例与负例反射校验（直调 reflectShaderAllBindings 与 reflectSamplerBindings）
                if (!runDirectReflectionChecks(ctx))
                {
                    return T3D_ERR_FAIL;
                }

                // 2. 准备离屏 RT、纹理、采样器、CB、VB 与真实着色器
                mRTComplexTex = T3D_TEXTURE_MGR.createRenderTexture(
                    "Probe_ReflectComplex", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mRTEmptyTex = T3D_TEXTURE_MGR.createRenderTexture(
                    "Probe_ReflectEmpty", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                if (mRTComplexTex == nullptr || mRTEmptyTex == nullptr)
                {
                    return T3D_ERR_FAIL;
                }
                mRTComplex = RenderTarget::create(mRTComplexTex);
                mRTEmpty = RenderTarget::create(mRTEmptyTex);

                // 四张纹理均值：(240+160+80+160)/4 = 160 R, (120+80+40+80)/4 = 80 G, (40+40+40+40)/4 = 40 B
                // 再乘 tint=(1,1,1) * scale(1.0) + bias(0.15, 0.25, 0.20)
                // -> R≈160/255+0.15=0.777(198), G≈80/255+0.25=0.564(144), B≈40/255+0.20=0.357(91)
                mTexA = CreateSolidTexture2D("Probe_RefTexA", 240, 120, 40, 255);
                mTexB = CreateSolidTexture2D("Probe_RefTexB", 160, 80, 40, 255);
                mTexDirect = CreateSolidTexture2D("Probe_RefTexDirect", 80, 40, 40, 255);
                mTexPaired = CreateSolidTexture2D("Probe_RefTexPaired", 160, 80, 40, 255);
                if (mTexA == nullptr || mTexB == nullptr || mTexDirect == nullptr || mTexPaired == nullptr
                    || mTexA->getPixelBuffer() == nullptr || mTexB->getPixelBuffer() == nullptr
                    || mTexDirect->getPixelBuffer() == nullptr || mTexPaired->getPixelBuffer() == nullptr)
                {
                    return T3D_ERR_FAIL;
                }

                SamplerDesc sampDesc;
                sampDesc.MinFilter = FilterOptions::kPoint;
                sampDesc.MagFilter = FilterOptions::kPoint;
                sampDesc.MipFilter = FilterOptions::kNone;
                mSamplerShared = T3D_RENDER_STATE_MGR.loadSamplerState(sampDesc);
                mSamplerPaired = T3D_RENDER_STATE_MGR.loadSamplerState(sampDesc);
                if (mSamplerShared == nullptr || mSamplerPaired == nullptr)
                {
                    return T3D_ERR_FAIL;
                }

                // 状态对象
                BlendDesc bsDesc;
                mBlendState = T3D_RENDER_STATE_MGR.loadBlendState(bsDesc);
                RasterizerDesc rsDesc;
                rsDesc.CullMode = CullingMode::kNone;
                mRasterState = T3D_RENDER_STATE_MGR.loadRasterizerState(rsDesc);
                DepthStencilDesc dsDesc;
                dsDesc.DepthTestEnable = false;
                dsDesc.DepthWriteEnable = false;
                mDepthState = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsDesc);
                if (mBlendState == nullptr || mRasterState == nullptr || mDepthState == nullptr)
                {
                    return T3D_ERR_FAIL;
                }

                // 编译真实着色器
                mComplexVS = MakeVariant(SHADER_STAGE::kVertex, kComplexVS_MSL);
                mComplexPS = MakeVariant(SHADER_STAGE::kPixel, kComplexPS_MSL);
                mEmptyVS = MakeVariant(SHADER_STAGE::kVertex, kEmptyResVS_MSL);
                mEmptyPS = MakeVariant(SHADER_STAGE::kPixel, kEmptyResPS_MSL);
                if (T3D_FAILED(mComplexVS->reflect()) || T3D_FAILED(mComplexVS->compile())
                    || T3D_FAILED(mComplexPS->reflect()) || T3D_FAILED(mComplexPS->compile())
                    || T3D_FAILED(mEmptyVS->reflect()) || T3D_FAILED(mEmptyVS->compile())
                    || T3D_FAILED(mEmptyPS->reflect()) || T3D_FAILED(mEmptyPS->compile()))
                {
                    fprintf(stderr, "[reflection FAIL] failed to reflect/compile real MSL shaders\n");
                    return T3D_ERR_FAIL;
                }

                // 顶点声明与全屏大三角形 VB
                VertexAttributes attrs(2);
                attrs[0] = VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
                    VertexAttribute::Semantic::E_VAS_POSITION, 0);
                attrs[1] = VertexAttribute(0, 12, VertexAttribute::Type::E_VAT_FLOAT2,
                    VertexAttribute::Semantic::E_VAS_TEXCOORD, 0);
                mDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attrs, mComplexVS.get());
                if (mDecl == nullptr)
                {
                    return T3D_ERR_FAIL;
                }

                const SimpleVertex verts[3] = {
                    { -1.0f, -1.0f, 0.0f, 0.5f, 0.5f },
                    {  3.0f, -1.0f, 0.0f, 0.5f, 0.5f },
                    { -1.0f,  3.0f, 0.0f, 0.5f, 0.5f },
                };
                Buffer vbData = MakeOwnedBuffer(verts, sizeof(verts));
                mVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                    sizeof(SimpleVertex), 3, vbData, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                if (mVB == nullptr)
                {
                    return T3D_ERR_FAIL;
                }

                // VS CB（208 字节）
                CPU_ComplexVSParams vsParams {};
                vsParams.mvp[0] = 1.0f; vsParams.mvp[5] = 1.0f; vsParams.mvp[10] = 1.0f; vsParams.mvp[15] = 1.0f;
                vsParams.items[0].hVal = 0x3C00; // half 1.0
                vsParams.items[1].p3[0] = 0.25f; vsParams.items[1].p3[1] = 0.5f; vsParams.items[1].p3[2] = 0.75f;
                vsParams.items[1].vec[0] = 0.1f; vsParams.items[1].vec[1] = 0.2f; vsParams.items[1].vec[2] = 0.3f; vsParams.items[1].vec[3] = 1.0f;
                vsParams.grid[1][1][0] = 0.5f; vsParams.grid[1][1][1] = 0.5f; vsParams.grid[1][1][2] = 0.5f; vsParams.grid[1][1][3] = 1.0f;
                vsParams.h2[0] = 0x3C00; vsParams.h2[1] = 0x3C00;
                vsParams.gain = 1.0f;

                Buffer vsCbData = MakeOwnedBuffer(&vsParams, sizeof(vsParams));
                mVSCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
                    "ComplexVSParams", 2, vsCbData, MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
                if (mVSCB == nullptr)
                {
                    return T3D_ERR_FAIL;
                }

                // PS CB（32 字节）
                CPU_PSColorCB psParams {};
                psParams.tint[0] = 1.0f; psParams.tint[1] = 1.0f; psParams.tint[2] = 1.0f; psParams.tint[3] = 1.0f;
                psParams.scale = 0x3C00; // half 1.0
                psParams.bias[0] = 0.15f; psParams.bias[1] = 0.25f; psParams.bias[2] = 0.20f;

                Buffer psCbData = MakeOwnedBuffer(&psParams, sizeof(psParams));
                mPSCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
                    "PSColorCB", 1, psCbData, MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
                if (mPSCB == nullptr)
                {
                    return T3D_ERR_FAIL;
                }

                resetMetalDiagnostics(ctx);
                return T3D_OK;
            }

            TResult record(RHIContext *ctx) override
            {
                if (ctx == nullptr)
                {
                    return T3D_ERR_INVALID_POINTER;
                }

                const Viewport vp{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f};

                // ---- Draw 1：复杂布局 + 错位槽位 + 共享 sampler + 无采样器 .read() ----
                // 先注入一次 Debug PSO 反射为空故障，验证返回失败且绝不缓存错误 PSO
                {
                    const MetalDiagnostics beforeFault = getMetalDiagnostics(ctx);
                    MetalFaultInjectionConfig fault;
                    fault.forceNullPsoReflection = true;
                    setMetalFaultInjection(ctx, fault);

                    ctx->setRenderTarget(mRTComplex);
                    ctx->setViewport(vp);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    ctx->setBlendState(mBlendState);
                    ctx->setRasterizerState(mRasterState);
                    ctx->setDepthStencilState(mDepthState);
                    ctx->setVertexDeclaration(mDecl);
                    ctx->setVertexBuffers(0, { mVB }, { sizeof(SimpleVertex) }, { 0 });
                    ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                    ctx->setVertexShader(mComplexVS);
                    ctx->setPixelShader(mComplexPS);
                    ctx->setVSConstantBuffers(2, { mVSCB });
                    ctx->setPSConstantBuffers(1, { mPSCB });
                    ctx->setPSPixelBuffers(1, {
                        mTexDirect->getPixelBuffer(),
                        mTexPaired->getPixelBuffer(),
                        mTexA->getPixelBuffer(),
                        nullptr,
                        mTexB->getPixelBuffer()
                    });
                    ctx->setPSSamplers(1, { mSamplerShared, nullptr, nullptr, mSamplerPaired });

                    const TResult faultDrawRet = ctx->render(3, 0);
                    const MetalDiagnostics afterFault = getMetalDiagnostics(ctx);

#if defined(T3D_DEBUG) || defined(_DEBUG) || !defined(NDEBUG)
                    if (!CheckCond(T3D_FAILED(faultDrawRet), "null PSO reflection fault must fail draw", mComparisons))
                    {
                        return T3D_ERR_FAIL;
                    }
                    if (!CheckCond(afterFault.psoCacheSize == beforeFault.psoCacheSize,
                        "failed PSO reflection must NOT cache PSO", mComparisons))
                    {
                        return T3D_ERR_FAIL;
                    }
                    if (!CheckCond(afterFault.psoReflectionMismatches > beforeFault.psoReflectionMismatches,
                        "failed PSO reflection must increment psoReflectionMismatches", mComparisons))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ++mExpectedRejections;
#else
                    (void)faultDrawRet;
                    (void)afterFault;
                    (void)beforeFault;
#endif
                }

                // 正常 Draw 1（同一组复杂 VS/PS，不注故障，必须通过 Debug PSO 全量反射核对并缓存 PSO）
                {
                    const TResult drawRet = ctx->render(3, 0);
                    if (!CheckCond(T3D_SUCCEEDED(drawRet), "complex reflection draw 1 must succeed", mComparisons))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ++mDrawCount;
                }

                // ---- Draw 2：合法无资源入口 ----
                {
                    ctx->setRenderTarget(mRTEmpty);
                    ctx->setViewport(vp);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    ctx->setBlendState(mBlendState);
                    ctx->setRasterizerState(mRasterState);
                    ctx->setDepthStencilState(mDepthState);
                    ctx->setVertexDeclaration(nullptr);
                    ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                    ctx->setVertexShader(mEmptyVS);
                    ctx->setPixelShader(mEmptyPS);

                    const TResult drawRet = ctx->render(3, 0);
                    if (!CheckCond(T3D_SUCCEEDED(drawRet), "empty-resource entry draw 2 must succeed", mComparisons))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ++mDrawCount;
                }

                return T3D_OK;
            }

            TResult verify(RHIContext *ctx) override
            {
                if (ctx == nullptr)
                {
                    return T3D_ERR_INVALID_POINTER;
                }

                if (T3D_FAILED(waitForMetalFramesIdle(ctx, 5000)))
                {
                    fprintf(stderr, "[reflection FAIL] waitForMetalFramesIdle timed out\n");
                    return T3D_ERR_FAIL;
                }

                const MetalDiagnostics diag = getMetalDiagnostics(ctx);

#if defined(T3D_DEBUG) || defined(_DEBUG) || !defined(NDEBUG)
                if (!CheckCond(diag.psoReflectionChecks >= 2,
                    "Debug PSO reflection must verify both complex and empty-resource PSOs", mComparisons))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(diag.psoReflectionMatchedResources >= 8,
                    "Debug PSO reflection must match active buffers/textures/samplers (>=8)", mComparisons))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(diag.psoReflectionMatchedMembers >= 14,
                    "Debug PSO reflection must match top-level & nested struct members (>=14)", mComparisons))
                {
                    return T3D_ERR_FAIL;
                }
                // 仅允许我们主动故障注入的那 1 次 mismatch，正常 draw 必须 0 差异
                if (!CheckCond(diag.psoReflectionMismatches == 1,
                    "Only the injected null-reflection fault may mismatch; normal PSOs must have 0 mismatches", mComparisons))
                {
                    return T3D_ERR_FAIL;
                }
#endif

                // 读回 Draw 1 中心像素并校验合成结果
                std::vector<uint8_t> pixels1;
                if (!CheckCond(ReadbackRGBA8(ctx, mRTComplexTex, pixels1), "readback complex RT", mComparisons))
                {
                    return T3D_ERR_FAIL;
                }
                const size_t centerIdx = (static_cast<size_t>(kRTSize / 2) * kRTSize + (kRTSize / 2)) * 4;
                const int r1 = pixels1[centerIdx + 0];
                const int g1 = pixels1[centerIdx + 1];
                const int b1 = pixels1[centerIdx + 2];
                const int a1 = pixels1[centerIdx + 3];
                // 理论值 R≈198, G≈144, B≈91, A=255
                if (!CheckCond(std::abs(r1 - 198) <= 4 && std::abs(g1 - 144) <= 4
                    && std::abs(b1 - 91) <= 4 && a1 == 255,
                    "complex draw pixel color mismatch", mComparisons))
                {
                    fprintf(stderr, "[reflection FAIL] complex center pixel=(%d,%d,%d,%d), expected~(198,144,91,255)\n",
                        r1, g1, b1, a1);
                    return T3D_ERR_FAIL;
                }

                // 读回 Draw 2 中心像素并校验纯绿 (0, 255, 0, 255)
                std::vector<uint8_t> pixels2;
                if (!CheckCond(ReadbackRGBA8(ctx, mRTEmptyTex, pixels2), "readback empty-resource RT", mComparisons))
                {
                    return T3D_ERR_FAIL;
                }
                const int r2 = pixels2[centerIdx + 0];
                const int g2 = pixels2[centerIdx + 1];
                const int b2 = pixels2[centerIdx + 2];
                const int a2 = pixels2[centerIdx + 3];
                if (!CheckCond(r2 == 0 && g2 == 255 && b2 == 0 && a2 == 255,
                    "empty-resource draw pixel color must be (0,255,0,255)", mComparisons))
                {
                    fprintf(stderr, "[reflection FAIL] empty center pixel=(%d,%d,%d,%d)\n", r2, g2, b2, a2);
                    return T3D_ERR_FAIL;
                }

                printf("[reflection] comparisons=%u expected_rejections=%u draws=%u "
                       "pso_reflection_checks=%llu matched_resources=%llu matched_members=%llu "
                       "complex_rgb=(%d,%d,%d) empty_rgb=(%d,%d,%d)\n",
                    mComparisons, mExpectedRejections, mDrawCount,
                    (unsigned long long)diag.psoReflectionChecks,
                    (unsigned long long)diag.psoReflectionMatchedResources,
                    (unsigned long long)diag.psoReflectionMatchedMembers,
                    r1, g1, b1, r2, g2, b2);
                fflush(stdout);

                return T3D_OK;
            }

            void cleanup() override
            {
                mComplexVS = nullptr;
                mComplexPS = nullptr;
                mEmptyVS = nullptr;
                mEmptyPS = nullptr;
                mVSCB = nullptr;
                mPSCB = nullptr;
                mVB = nullptr;
                mDecl = nullptr;
                mTexA = nullptr;
                mTexB = nullptr;
                mTexDirect = nullptr;
                mTexPaired = nullptr;
                mSamplerShared = nullptr;
                mSamplerPaired = nullptr;
                mBlendState = nullptr;
                mRasterState = nullptr;
                mDepthState = nullptr;
                mRTComplex = nullptr;
                mRTEmpty = nullptr;
                mRTComplexTex = nullptr;
                mRTEmptyTex = nullptr;
            }

        private:
            bool expectReject(RHIContext *ctx, SHADER_STAGE stage, const char *code, size_t len, const char *label)
            {
                ShaderConstantParams consts;
                ShaderSamplerParams samps;

                // 预先放入哨兵项，验证失败时不留下半表
                consts.emplace("__sentinel_c", ShaderConstantParam::create(
                    "__cb", "__sentinel_c", 99, 4, 0, ShaderConstantParam::DATA_TYPE::DT_FLOAT));
                ShaderSamplerParamPtr sentinelSamp = ShaderSamplerParam::create("__sentinel_s");
                sentinelSamp->setTexBinding(17);
                sentinelSamp->setHasTexture(true);
                samps.emplace("__sentinel_s", sentinelSamp);

                TResult ret = T3D_OK;
                if (code == nullptr || len == 0)
                {
                    ret = reflectMetalMSLAllBindings(code, len, stage, consts, samps);
                }
                else
                {
                    ShaderVariantPtr v = MakeVariant(stage, code, len);
                    ret = ctx->reflectShaderAllBindings(v, consts, samps);
                }

                if (!CheckCond(T3D_FAILED(ret), label, mComparisons))
                {
                    return false;
                }
                // 失败不得破坏调用方原有表或留下半表
                if (!CheckCond(consts.size() == 1 && consts.count("__sentinel_c") == 1
                    && samps.size() == 1 && samps.count("__sentinel_s") == 1,
                    "failed reflection must not mutate caller tables / leave partial table", mComparisons))
                {
                    return false;
                }
                ++mExpectedRejections;
                return true;
            }

            bool expectRejectStr(RHIContext *ctx, SHADER_STAGE stage, const char *code, const char *label)
            {
                return expectReject(ctx, stage, code, strlen(code), label);
            }

            bool runDirectReflectionChecks(RHIContext *ctx)
            {
                // ---- A. 正例 1 VS 全量反射 ----
                {
                    ShaderVariantPtr vs = MakeVariant(SHADER_STAGE::kVertex, kComplexVS_MSL);
                    ShaderConstantParams consts;
                    ShaderSamplerParams samps;
                    const TResult ret = ctx->reflectShaderAllBindings(vs, consts, samps);
                    if (!CheckCond(T3D_SUCCEEDED(ret), "reflect ComplexVS_MSL", mComparisons)) return false;
                    if (!CheckCond(samps.empty(), "ComplexVS has no samplers", mComparisons)) return false;
                    if (!CheckCond(consts.size() == 6, "ComplexVS has 6 top-level CB members", mComparisons)) return false;

                    auto checkConst = [&](const char *name, uint32_t slot, uint32_t off, uint32_t sz,
                        ShaderConstantParam::DATA_TYPE dt) -> bool
                    {
                        auto it = consts.find(name);
                        if (!CheckCond(it != consts.end() && it->second != nullptr, name, mComparisons)) return false;
                        const auto &p = it->second;
                        return CheckCond(p->getBindingPoint() == slot && p->getDataOffset() == off
                            && p->getDataSize() == sz && p->getDataType() == dt, name, mComparisons);
                    };

                    using DT = ShaderConstantParam::DATA_TYPE;
                    if (!checkConst("mvp",     2,   0, 64, DT::DT_MATRIX4)) return false;
                    if (!checkConst("items",   2,  64, 64, DT::DT_STRUCT)) return false;
                    if (!checkConst("grid",    2, 128, 64, DT::DT_VECTOR4_ARRAY)) return false;
                    if (!checkConst("h2",      2, 192,  4, DT::DT_FLOAT_ARRAY)) return false;
                    if (!checkConst("tailPad", 2, 196,  6, DT::DT_INTEGER_ARRAY)) return false;
                    if (!checkConst("gain",    2, 204,  4, DT::DT_FLOAT)) return false;

                    // 同时核对详细布局树（含嵌套结构体成员偏移、嵌套数组每维步长与尾部对齐 208）
                    MetalMSLReflectionDetail detail;
                    if (!CheckCond(T3D_SUCCEEDED(reflectMetalMSLDetail(
                        kComplexVS_MSL, strlen(kComplexVS_MSL), SHADER_STAGE::kVertex, detail)),
                        "reflectMetalMSLDetail ComplexVS", mComparisons)) return false;
                    if (!CheckCond(detail.buffers.size() == 1 && detail.buffers[0].bufferDataSize == 208,
                        "ComplexVS bufferDataSize == 208", mComparisons)) return false;
                    const auto &itemsLayout = detail.buffers[0].members[1];
                    if (!CheckCond(itemsLayout.isStruct && itemsLayout.arrayDims.size() == 1
                        && itemsLayout.arrayDims[0] == 2 && itemsLayout.arrayStrides[0] == 32
                        && itemsLayout.structMembers.size() == 4
                        && itemsLayout.structMembers[0].offset == 0  // hVal (half)
                        && itemsLayout.structMembers[1].offset == 2  // pad0 (char[2])
                        && itemsLayout.structMembers[2].offset == 4  // p3 (packed_float3, size 12)
                        && itemsLayout.structMembers[2].size == 12
                        && itemsLayout.structMembers[3].offset == 16, // vec (float4)
                        "ComplexVS nested struct items[] layout", mComparisons)) return false;
                    const auto &gridLayout = detail.buffers[0].members[2];
                    if (!CheckCond(gridLayout.arrayDims.size() == 2
                        && gridLayout.arrayDims[0] == 2 && gridLayout.arrayDims[1] == 2
                        && gridLayout.arrayStrides[0] == 32 && gridLayout.arrayStrides[1] == 16,
                        "ComplexVS nested array grid[2][2] strides (32, 16)", mComparisons)) return false;
                }

                // ---- B. 正例 1 PS 全量反射：错位槽 + 共享 sampler + 无采样器 .read() ----
                {
                    ShaderVariantPtr ps = MakeVariant(SHADER_STAGE::kPixel, kComplexPS_MSL);
                    ShaderConstantParams consts;
                    ShaderSamplerParams samps;
                    const TResult ret = ctx->reflectShaderAllBindings(ps, consts, samps);
                    if (!CheckCond(T3D_SUCCEEDED(ret), "reflect ComplexPS_MSL", mComparisons)) return false;
                    if (!CheckCond(consts.size() == 4, "ComplexPS has 4 CB members", mComparisons)) return false;
                    if (!CheckCond(consts["tint"]->getDataOffset() == 0 && consts["tint"]->getDataSize() == 16
                        && consts["scale"]->getDataOffset() == 16 && consts["scale"]->getDataSize() == 2
                        && consts["_pad"]->getDataOffset() == 18 && consts["_pad"]->getDataSize() == 2
                        && consts["bias"]->getDataOffset() == 20 && consts["bias"]->getDataSize() == 12,
                        "ComplexPS CB half/char/packed_float3 offsets", mComparisons)) return false;

                    // 5 项：texColorA(tex=3,noSamp), texColorB(tex=5,noSamp), texDirect(tex=1,noSamp),
                    //      texPaired(tex=2,samp=4), LinearClamp(noTex,samp=1)
                    if (!CheckCond(samps.size() == 5, "ComplexPS has 5 sampler table entries", mComparisons)) return false;
                    auto checkSamp = [&](const char *key, bool hasTex, uint32_t texSlot, bool hasSamp, uint32_t sampSlot) -> bool
                    {
                        auto it = samps.find(key);
                        if (!CheckCond(it != samps.end() && it->second != nullptr, key, mComparisons)) return false;
                        const auto &p = it->second;
                        if (!CheckCond(p->hasTexture() == hasTex && p->hasSampler() == hasSamp, key, mComparisons)) return false;
                        if (hasTex && !CheckCond(p->getTexBinding() == texSlot, key, mComparisons)) return false;
                        if (hasSamp && !CheckCond(p->getSamplerBinding() == sampSlot, key, mComparisons)) return false;
                        return true;
                    };
                    if (!checkSamp("texColorA",   true,  3, false, 0)) return false;
                    if (!checkSamp("texColorB",   true,  5, false, 0)) return false;
                    if (!checkSamp("texDirect",   true,  1, false, 0)) return false;
                    if (!checkSamp("texPaired",   true,  2, true,  4)) return false;
                    if (!checkSamp("LinearClamp", false, 0, true,  1)) return false;

                    // ---- C. reflectSamplerBindings 重定位 & 保留材质状态 & 失败原子性 ----
                    ShaderSamplerParams relocTable;
                    ShaderSamplerParamPtr pPaired = ShaderSamplerParam::create("texPaired");
                    pPaired->setTexBinding(9); pPaired->setHasTexture(true);
                    pPaired->setSamplerBinding(8); pPaired->setHasSampler(true);
                    ShaderSamplerParamPtr pShared = ShaderSamplerParam::create("LinearClamp");
                    pShared->setSamplerBinding(7); pShared->setHasSampler(true);
                    ShaderSamplerParamPtr pMaterialOnly = ShaderSamplerParam::create("MaterialExtraTex");
                    pMaterialOnly->setTexBinding(12); pMaterialOnly->setHasTexture(true);

                    relocTable.emplace("texPaired", pPaired);
                    relocTable.emplace("LinearClamp", pShared);
                    relocTable.emplace("MaterialExtraTex", pMaterialOnly);

                    if (!CheckCond(T3D_SUCCEEDED(ctx->reflectSamplerBindings(ps, relocTable)),
                        "reflectSamplerBindings success", mComparisons)) return false;
                    if (!CheckCond(relocTable.size() == 3
                        && relocTable["texPaired"].get() == pPaired.get()
                        && pPaired->hasTexture() && pPaired->getTexBinding() == 2
                        && pPaired->hasSampler() && pPaired->getSamplerBinding() == 4
                        && relocTable["LinearClamp"].get() == pShared.get()
                        && !pShared->hasTexture() && pShared->hasSampler() && pShared->getSamplerBinding() == 1
                        && relocTable.count("MaterialExtraTex") == 1
                        && !pMaterialOnly->hasTexture() && !pMaterialOnly->hasSampler(),
                        "reflectSamplerBindings relocates existing entries and preserves instances", mComparisons)) return false;

                    // 失败时绝不破坏原 relocTable
                    ShaderVariantPtr badPs = MakeVariant(SHADER_STAGE::kPixel, "fragment float4 not_an_entry() { return 0; }");
                    if (!CheckCond(T3D_FAILED(ctx->reflectSamplerBindings(badPs, relocTable)),
                        "reflectSamplerBindings rejects invalid shader", mComparisons)) return false;
                    if (!CheckCond(pPaired->hasTexture() && pPaired->getTexBinding() == 2
                        && pPaired->hasSampler() && pPaired->getSamplerBinding() == 4
                        && pShared->hasSampler() && pShared->getSamplerBinding() == 1,
                        "failed reflectSamplerBindings preserves prior bindings", mComparisons)) return false;
                    ++mExpectedRejections;
                }

                // ---- D. 合法无资源入口（可空）----
                {
                    ShaderVariantPtr vs = MakeVariant(SHADER_STAGE::kVertex, kEmptyResVS_MSL);
                    ShaderVariantPtr ps = MakeVariant(SHADER_STAGE::kPixel, kEmptyResPS_MSL);
                    ShaderConstantParams vc, pc;
                    ShaderSamplerParams vsamp, psamp;
                    if (!CheckCond(T3D_SUCCEEDED(ctx->reflectShaderAllBindings(vs, vc, vsamp))
                        && vc.empty() && vsamp.empty(), "empty-resource VS allowed", mComparisons)) return false;
                    if (!CheckCond(T3D_SUCCEEDED(ctx->reflectShaderAllBindings(ps, pc, psamp))
                        && pc.empty() && psamp.empty(), "empty-resource PS allowed", mComparisons)) return false;
                }

                // ---- E. 源码按 length 截断校验 ----
                {
                    const String extended = String(kEmptyResPS_MSL) + "\nstruct Broken { alignas(16) float x; };\n";
                    ShaderConstantParams c;
                    ShaderSamplerParams s;
                    if (!CheckCond(T3D_SUCCEEDED(reflectMetalMSLAllBindings(
                        extended.c_str(), strlen(kEmptyResPS_MSL), SHADER_STAGE::kPixel, c, s)),
                        "length-bounded reflection ignores trailing bytes past length", mComparisons)) return false;

                    if (!expectReject(ctx, SHADER_STAGE::kPixel, kEmptyResPS_MSL, 60,
                        "truncated MSL source rejected")) return false;
                }

                // ---- F. 负例全覆盖 ----
                if (!expectReject(ctx, SHADER_STAGE::kVertex, nullptr, 0, "null source rejected")) return false;
                if (!expectReject(ctx, SHADER_STAGE::kVertex, "", 0, "empty source rejected")) return false;

                if (!expectRejectStr(ctx, SHADER_STAGE::kVertex,
                    "#include <metal_stdlib>\nusing namespace metal;\nvertex float4 unknown_entry() { return float4(0); }\n",
                    "unmatched vertex entry rejected")) return false;

                if (!expectRejectStr(ctx, SHADER_STAGE::kVertex,
                    "struct A { float4 x; };\n"
                    "vertex float4 main0(constant A &a [[buffer(0)]], constant A &b [[buffer(0)]]) { return a.x + b.x; }\n",
                    "duplicate buffer slot rejected")) return false;
                if (!expectRejectStr(ctx, SHADER_STAGE::kPixel,
                    "fragment float4 main0(texture2d<float> a [[texture(1)]], texture2d<float> b [[texture(1)]]) { return float4(0); }\n",
                    "duplicate texture slot rejected")) return false;
                if (!expectRejectStr(ctx, SHADER_STAGE::kPixel,
                    "fragment float4 main0(sampler a [[sampler(2)]], sampler b [[sampler(2)]]) { return float4(0); }\n",
                    "duplicate sampler slot rejected")) return false;

                if (!expectRejectStr(ctx, SHADER_STAGE::kVertex,
                    "struct A { float4 x; };\n"
                    "vertex float4 main0(constant A &a [[buffer(23)]]) { return a.x; }\n",
                    "buffer(23) reserved VB slot rejected")) return false;

                if (!expectRejectStr(ctx, SHADER_STAGE::kVertex,
                    "struct A { float4 x; };\n"
                    "vertex float4 main0(device A *a [[buffer(0)]]) { return a->x; }\n",
                    "unnamed device buffer rejected")) return false;

                if (!expectRejectStr(ctx, SHADER_STAGE::kPixel,
                    "fragment float4 main0(texture2d<float, access::write> outTex [[texture(0)]]) { return float4(0); }\n",
                    "access::write texture rejected")) return false;
                if (!expectRejectStr(ctx, SHADER_STAGE::kPixel,
                    "fragment float4 main0(texture2d<float, access::read_write> rwTex [[texture(0)]]) { return float4(0); }\n",
                    "access::read_write texture rejected")) return false;

                {
                    ShaderConstantParams tmpCBs;
                    ShaderSamplerParams tmpSams;
                    ShaderKeyword kw;
                    kw.addKeyword("");
                    kw.generate();
                    const char *csOk = "kernel void main0(uint id [[thread_position_in_grid]]) {}\n";
                    ShaderVariantPtr csVar = ShaderVariant::create(std::move(kw), csOk, strlen(csOk));
                    csVar->setShaderStage(SHADER_STAGE::kCompute);
                    csVar->setLanguage(SHADER_LANGUAGE::kMSL);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->reflectShaderAllBindings(csVar.get(), tmpCBs, tmpSams)),
                        "compute stage reflection accepted", mComparisons)) return false;
                }
                if (!expectRejectStr(ctx, SHADER_STAGE::kVertex,
                    "kernel void main0(uint id [[thread_position_in_grid]]) {}\n",
                    "kernel-only source for vertex stage rejected")) return false;

                if (!expectRejectStr(ctx, SHADER_STAGE::kPixel,
                    "fragment float4 main0(texture2d<float> t0 [[texture(0)]], sampler sA [[sampler(0)]], sampler sB [[sampler(1)]]) {\n"
                    "    return t0.sample(sA, float2(0)) + t0.sample(sB, float2(0));\n"
                    "}\n",
                    "ambiguous multi-sampler pairing for single texture rejected")) return false;
                if (!expectRejectStr(ctx, SHADER_STAGE::kPixel,
                    "fragment float4 main0(texture2d<float> foo [[texture(0)]], sampler samplerfoo [[sampler(0)]], sampler foo_s [[sampler(1)]]) {\n"
                    "    return foo.sample(samplerfoo, float2(0)) + foo.sample(foo_s, float2(0));\n"
                    "}\n",
                    "ambiguous named + custom sampler conflict rejected")) return false;
                if (!expectRejectStr(ctx, SHADER_STAGE::kPixel,
                    "fragment float4 main0(texture2d<float> tA [[texture(0)]], texture2d<float> tB [[texture(1)]], sampler samplertA [[sampler(0)]]) {\n"
                    "    return tB.sample(samplertA, float2(0));\n"
                    "}\n",
                    "ambiguous cross-texture named sampler rejected")) return false;

                if (!expectRejectStr(ctx, SHADER_STAGE::kVertex,
                    "struct Bad { alignas(16) float a; };\n"
                    "vertex float4 main0(constant Bad &b [[buffer(0)]]) { return float4(b.a); }\n",
                    "alignas layout rejected")) return false;
                if (!expectRejectStr(ctx, SHADER_STAGE::kVertex,
                    "struct B { A a; }; struct A { B b; };\n"
                    "vertex float4 main0(constant A &a [[buffer(0)]]) { return float4(0); }\n",
                    "cyclic struct layout rejected")) return false;
                if (!expectRejectStr(ctx, SHADER_STAGE::kVertex,
                    "struct Bad { union { float a; int b; }; };\n"
                    "vertex float4 main0(constant Bad &b [[buffer(0)]]) { return float4(0); }\n",
                    "union layout rejected")) return false;
                if (!expectRejectStr(ctx, SHADER_STAGE::kVertex,
                    "struct Bad { UnknownType x; };\n"
                    "vertex float4 main0(constant Bad &b [[buffer(0)]]) { return float4(0); }\n",
                    "unknown member type rejected")) return false;
                if (!expectRejectStr(ctx, SHADER_STAGE::kVertex,
                    "struct Bad { float4 huge[1073741824]; };\n"
                    "vertex float4 main0(constant Bad &b [[buffer(0)]]) { return b.huge[0]; }\n",
                    "array size overflow rejected")) return false;
                if (!expectRejectStr(ctx, SHADER_STAGE::kVertex,
                    "struct Empty {};\n"
                    "vertex float4 main0(constant Empty &e [[buffer(0)]]) { return float4(0); }\n",
                    "empty CB struct rejected")) return false;

                return true;
            }

            RenderTexturePtr     mRTComplexTex;
            RenderTexturePtr     mRTEmptyTex;
            RenderTargetPtr      mRTComplex;
            RenderTargetPtr      mRTEmpty;
            TexturePtr           mTexA;
            TexturePtr           mTexB;
            TexturePtr           mTexDirect;
            TexturePtr           mTexPaired;
            SamplerStatePtr      mSamplerShared;
            SamplerStatePtr      mSamplerPaired;
            VertexBufferPtr      mVB;
            VertexDeclarationPtr mDecl;
            ConstantBufferPtr    mVSCB;
            ConstantBufferPtr    mPSCB;
            BlendStatePtr        mBlendState;
            RasterizerStatePtr   mRasterState;
            DepthStencilStatePtr mDepthState;
            ShaderVariantPtr     mComplexVS;
            ShaderVariantPtr     mComplexPS;
            ShaderVariantPtr     mEmptyVS;
            ShaderVariantPtr     mEmptyPS;

            uint32_t             mComparisons {0};
            uint32_t             mExpectedRejections {0};
            uint32_t             mDrawCount {0};
        };
    }

    std::unique_ptr<IMetalProbeCase> createReflectionProbeCase()
    {
        return std::unique_ptr<IMetalProbeCase>(new CaseReflection());
    }
}
