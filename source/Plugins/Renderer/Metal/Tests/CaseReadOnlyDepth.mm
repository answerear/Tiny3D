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
#error "CaseReadOnlyDepth.mm must be compiled with ARC (-fobjc-arc)"
#endif

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        constexpr uint32_t kRTSize = 64u;

        bool CheckCond(bool cond, const char *msg)
        {
            if (!cond)
            {
                fprintf(stderr, "[readonly-depth FAIL] %s\n", msg);
                return false;
            }
            return true;
        }

        bool CheckNearU8(uint8_t actual, uint8_t expected, int tol, const char *msg)
        {
            const int diff = std::abs(static_cast<int>(actual) - static_cast<int>(expected));
            if (diff > tol)
            {
                fprintf(stderr, "[readonly-depth FAIL] %s (actual=%u, expected=%u, tol=%d)\n",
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
                fprintf(stderr, "[readonly-depth FAIL] %s (pixel out of bounds)\n", msg);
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

        bool ReadbackRGBA8(RHIContext *ctx, RenderTexture *rt, std::vector<uint8_t> &outPixels)
        {
            id<MTLTexture> tex = GetMTLTex(rt);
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
            const uint32_t w = static_cast<uint32_t>(tex.width);
            const uint32_t h = static_cast<uint32_t>(tex.height);
            const uint32_t rowBytes = w * 4u;
            const size_t totalBytes = static_cast<size_t>(rowBytes) * h;

            id<MTLBuffer> readBuf = [device newBufferWithLength:totalBytes options:MTLResourceStorageModeShared];
            if (readBuf == nil)
            {
                return false;
            }

            id<MTLCommandBuffer> cmd = [queue commandBuffer];
            id<MTLBlitCommandEncoder> blit = [cmd blitCommandEncoder];
            if (cmd == nil || blit == nil)
            {
                return false;
            }
            [blit copyFromTexture:tex
                      sourceSlice:0
                      sourceLevel:0
                     sourceOrigin:MTLOriginMake(0, 0, 0)
                       sourceSize:MTLSizeMake(w, h, 1)
                         toBuffer:readBuf
                destinationOffset:0
           destinationBytesPerRow:rowBytes
         destinationBytesPerImage:totalBytes];
            [blit endEncoding];
            [cmd commit];
            [cmd waitUntilCompleted];

            if (cmd.status != MTLCommandBufferStatusCompleted || cmd.error != nil)
            {
                return false;
            }

            outPixels.resize(totalBytes);
            memcpy(outPixels.data(), [readBuf contents], totalBytes);
            return true;
        }

        // VS: 按常量缓冲中的 NDC 矩形 (x0, x1, z, unused) 绘制双三角形（6 顶点）
        const char *kRectDepthVS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct RectParams { float4 rectZ; };\n"
            "struct VSOut { float4 position [[position]]; };\n"
            "vertex VSOut main0(uint vid [[vertex_id]], constant RectParams &p [[buffer(0)]])\n"
            "{\n"
            "    float x0 = p.rectZ.x;\n"
            "    float x1 = p.rectZ.y;\n"
            "    float z  = p.rectZ.z;\n"
            "    float2 pts[6] = {\n"
            "        float2(x0, -1.0f), float2(x1, -1.0f), float2(x1,  1.0f),\n"
            "        float2(x0, -1.0f), float2(x1,  1.0f), float2(x0,  1.0f)\n"
            "    };\n"
            "    VSOut out;\n"
            "    out.position = float4(pts[vid], z, 1.0f);\n"
            "    return out;\n"
            "}\n";

        // VS: 在 VS 阶段读取深度纹理（用于验证拒绝 VS 同绑只读深度）
        const char *kSampleDepthInVS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct RectParams { float4 rectZ; };\n"
            "struct VSOut { float4 position [[position]]; float4 color; };\n"
            "vertex VSOut main0(uint vid [[vertex_id]], constant RectParams &p [[buffer(0)]],\n"
            "    texture2d<float> gDepth [[texture(0)]])\n"
            "{\n"
            "    float x0 = p.rectZ.x;\n"
            "    float x1 = p.rectZ.y;\n"
            "    float z  = p.rectZ.z;\n"
            "    float2 pts[6] = {\n"
            "        float2(x0, -1.0f), float2(x1, -1.0f), float2(x1,  1.0f),\n"
            "        float2(x0, -1.0f), float2(x1,  1.0f), float2(x0,  1.0f)\n"
            "    };\n"
            "    float d = gDepth.read(uint2(0, 0), 0).x;\n"
            "    VSOut out;\n"
            "    out.position = float4(pts[vid], z, 1.0f);\n"
            "    out.color = float4(d, 1.0f - d, 0.5f, 1.0f);\n"
            "    return out;\n"
            "}\n";

        // PS: 输出常量颜色
        const char *kSolidColorPS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct ColorParams { float4 color; };\n"
            "struct PSIn { float4 position [[position]]; };\n"
            "fragment float4 main0(PSIn in [[stage_in]], constant ColorParams &p [[buffer(0)]])\n"
            "{\n"
            "    return p.color;\n"
            "}\n";

        // PS: 使用 texture2d<float>::read 读取只读深度缓冲（与 SoftParticleShaders.cpp 路径一致）
        const char *kReadDepthTex2DPS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct PSIn { float4 position [[position]]; };\n"
            "fragment float4 main0(PSIn in [[stage_in]], texture2d<float> gDepth [[texture(0)]])\n"
            "{\n"
            "    float d = gDepth.read(uint2(in.position.xy), 0).x;\n"
            "    return float4(d, 1.0f - d, 0.5f, 1.0f);\n"
            "}\n";

        // PS: 使用 depth2d<float>::read 读取只读深度缓冲（显式深度纹理类型）
        const char *kReadDepth2DPS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct PSIn { float4 position [[position]]; };\n"
            "fragment float4 main0(PSIn in [[stage_in]], depth2d<float> gDepth [[texture(0)]])\n"
            "{\n"
            "    float d = gDepth.read(uint2(in.position.xy), 0);\n"
            "    return float4(d, 1.0f - d, 0.25f, 1.0f);\n"
            "}\n";

        // PS: 使用 depth2d_array<float>::read 读取 2DArray 深度子资源视图
        const char *kReadDepth2DArrayPS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct PSIn { float4 position [[position]]; };\n"
            "fragment float4 main0(PSIn in [[stage_in]], depth2d_array<float> gDepthArr [[texture(0)]])\n"
            "{\n"
            "    float d = gDepthArr.read(uint2(in.position.xy), 0, 0);\n"
            "    return float4(d, 1.0f - d, 0.75f, 1.0f);\n"
            "}\n";

        // PS: 使用 depth2d_ms<float> 读取 MSAA 深度（用于负测拒绝 MSAA 同绑）
        const char *kReadDepthMSPS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct PSIn { float4 position [[position]]; };\n"
            "fragment float4 main0(PSIn in [[stage_in]], depth2d_ms<float> gDepthMS [[texture(0)]])\n"
            "{\n"
            "    float d = gDepthMS.read(uint2(in.position.xy), 0);\n"
            "    return float4(d, 1.0f - d, 0.5f, 1.0f);\n"
            "}\n";

        const char *kPassVSColorPS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct PSIn { float4 position [[position]]; float4 color; };\n"
            "fragment float4 main0(PSIn in [[stage_in]]) { return in.color; }\n";

        TextureSubresource MakeSub(uint32_t mipLevel, uint32_t mipCount, uint32_t firstSlice, uint32_t sliceCount)
        {
            TextureSubresource s;
            s.mipLevel = mipLevel;
            s.mipCount = mipCount;
            s.firstSlice = firstSlice;
            s.sliceCount = sliceCount;
            return s;
        }

        class ReadOnlyDepthProbeCase : public IMetalProbeCase
        {
        public:
            const char *getName() const override { return "readonly-depth"; }

            bool isComplete() const override { return mPhase >= 2; }

            TResult setup(RHIContext *ctx) override
            {
                if (ctx == nullptr)
                {
                    return T3D_ERR_INVALID_POINTER;
                }

                const RHICapabilities &caps = ctx->getCapabilities();
                printf("[readonly-depth] supportsReadOnlyDepthStencil=%d\n",
                    caps.supportsReadOnlyDepthStencil ? 1 : 0);
                if (!CheckCond(caps.supportsReadOnlyDepthStencil,
                    "supportsReadOnlyDepthStencil must be true on verified macOS Metal GPU"))
                {
                    return T3D_ERR_FAIL;
                }

                // 1. 编译测试着色器
                mRectVS = CreateCompiledShader(SHADER_STAGE::kVertex, kRectDepthVS);
                mSampleDepthVS = CreateCompiledShader(SHADER_STAGE::kVertex, kSampleDepthInVS);
                mSolidPS = CreateCompiledShader(SHADER_STAGE::kPixel, kSolidColorPS);
                mReadDepthTex2DPS = CreateCompiledShader(SHADER_STAGE::kPixel, kReadDepthTex2DPS);
                mReadDepth2DPS = CreateCompiledShader(SHADER_STAGE::kPixel, kReadDepth2DPS);
                mReadDepth2DArrayPS = CreateCompiledShader(SHADER_STAGE::kPixel, kReadDepth2DArrayPS);
                mReadDepthMSPS = CreateCompiledShader(SHADER_STAGE::kPixel, kReadDepthMSPS);
                mPassVSColorPS = CreateCompiledShader(SHADER_STAGE::kPixel, kPassVSColorPS);
                if (!CheckCond(mRectVS && mSampleDepthVS && mSolidPS && mReadDepthTex2DPS
                        && mReadDepth2DPS && mReadDepth2DArrayPS && mReadDepthMSPS && mPassVSColorPS,
                    "failed to compile readonly-depth probe MSL shaders"))
                {
                    return T3D_ERR_METAL_SHADER;
                }

                // 2. 创建状态对象
                BlendDesc bd {};
                bd.RenderTargetStates[0].BlendEnable = false;
                bd.RenderTargetStates[0].ColorMask = kWriteMaskAll;
                mBlendOff = T3D_RENDER_STATE_MGR.loadBlendState(bd);
                RasterizerDesc rd {};
                rd.CullMode = CullingMode::kNone;
                mRasterNone = T3D_RENDER_STATE_MGR.loadRasterizerState(rd);

                auto makeDSS = [](bool depthTest, bool depthWrite, CompareFunction depthFunc,
                    bool stencilEn, CompareFunction stencilFunc, StencilOp passOp, uint32_t stencilRef) -> DepthStencilStatePtr
                {
                    DepthStencilDesc d {};
                    d.DepthTestEnable = depthTest;
                    d.DepthWriteEnable = depthWrite;
                    d.DepthFunc = depthFunc;
                    d.StencilEnable = stencilEn;
                    d.StencilRef = stencilRef;
                    d.StencilReadMask = 0xFF;
                    d.StencilWriteMask = 0xFF;
                    d.FrontFace.StencilFunc = stencilFunc;
                    d.FrontFace.StencilFailOp = StencilOp::kKeep;
                    d.FrontFace.StencilDepthFailOp = StencilOp::kKeep;
                    d.FrontFace.StencilPassOp = passOp;
                    d.BackFace = d.FrontFace;
                    return T3D_RENDER_STATE_MGR.loadDepthStencilState(d);
                };

                mDSWriteAll10 = makeDSS(true, true, CompareFunction::kAlwaysPass, true, CompareFunction::kAlwaysPass, StencilOp::kReplace, 10);
                mDSWriteAll20 = makeDSS(true, true, CompareFunction::kAlwaysPass, true, CompareFunction::kAlwaysPass, StencilOp::kReplace, 20);
                mDSWriteAll30 = makeDSS(true, true, CompareFunction::kAlwaysPass, true, CompareFunction::kAlwaysPass, StencilOp::kReplace, 30);
                mDSWriteAll40 = makeDSS(true, true, CompareFunction::kAlwaysPass, true, CompareFunction::kAlwaysPass, StencilOp::kReplace, 40);
                mDSWriteLessReplace77 = makeDSS(true, true, CompareFunction::kLess, true, CompareFunction::kAlwaysPass, StencilOp::kReplace, 77);
                mDSWriteLessReplace99 = makeDSS(true, true, CompareFunction::kLess, true, CompareFunction::kAlwaysPass, StencilOp::kReplace, 99);
                mDSDepthLessNoWrite = makeDSS(true, false, CompareFunction::kLess, false, CompareFunction::kAlwaysPass, StencilOp::kKeep, 0);
                mDSDepthLessWrite = makeDSS(true, true, CompareFunction::kLess, false, CompareFunction::kAlwaysPass, StencilOp::kKeep, 0);
                mDSDepthAlwaysWrite = makeDSS(true, true, CompareFunction::kAlwaysPass, false, CompareFunction::kAlwaysPass, StencilOp::kKeep, 0);
                mDSStencilEq88 = makeDSS(false, false, CompareFunction::kAlwaysPass, true, CompareFunction::kEqual, StencilOp::kKeep, 88);
                mDSStencilEq10 = makeDSS(false, false, CompareFunction::kAlwaysPass, true, CompareFunction::kEqual, StencilOp::kKeep, 10);
                mDSStencilEq20 = makeDSS(false, false, CompareFunction::kAlwaysPass, true, CompareFunction::kEqual, StencilOp::kKeep, 20);
                mDSStencilEq30 = makeDSS(false, false, CompareFunction::kAlwaysPass, true, CompareFunction::kEqual, StencilOp::kKeep, 30);
                mDSStencilEq40 = makeDSS(false, false, CompareFunction::kAlwaysPass, true, CompareFunction::kEqual, StencilOp::kKeep, 40);
                mDSStencilEq99 = makeDSS(false, false, CompareFunction::kAlwaysPass, true, CompareFunction::kEqual, StencilOp::kKeep, 99);
                mDSFaultTestA = makeDSS(true, true, CompareFunction::kLessEqual, true, CompareFunction::kAlwaysPass, StencilOp::kReplace, 66);
                mDSFaultTestB = makeDSS(true, true, CompareFunction::kGreaterEqual, true, CompareFunction::kAlwaysPass, StencilOp::kReplace, 55);

                if (!CheckCond(mBlendOff && mRasterNone && mDSWriteAll10 && mDSWriteAll20 && mDSWriteAll30
                        && mDSWriteAll40 && mDSWriteLessReplace77 && mDSWriteLessReplace99
                        && mDSDepthLessNoWrite && mDSDepthLessWrite && mDSDepthAlwaysWrite
                        && mDSStencilEq88 && mDSStencilEq10 && mDSStencilEq20 && mDSStencilEq30
                        && mDSStencilEq40 && mDSStencilEq99 && mDSFaultTestA && mDSFaultTestB,
                    "failed to create pipeline state objects"))
                {
                    return T3D_ERR_FAIL;
                }

                // 3. 常量缓冲（16 字节对齐，动态可写）
                float zero[4] = {0, 0, 0, 0};
                mCBVS = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
                    "RO_CBVS", 0, MakeOwnedBuffer(zero, sizeof(zero)),
                    MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
                mCBPS = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
                    "RO_CBPS", 0, MakeOwnedBuffer(zero, sizeof(zero)),
                    MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
                if (!CheckCond(mCBVS && mCBPS, "failed to create constant buffers"))
                {
                    return T3D_ERR_FAIL;
                }

                // 4. 创建离屏颜色与深度纹理（覆盖 D24S8、D32F、2DArray D32F、不可采样 D32F 与 4x MSAA D32F）
                mColorA1DepthProbe = T3D_TEXTURE_MGR.createRenderTexture("RO_ColorA1Depth", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mColorA1StencilProbe = T3D_TEXTURE_MGR.createRenderTexture("RO_ColorA1Stencil", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mColorA2DepthProbe = T3D_TEXTURE_MGR.createRenderTexture("RO_ColorA2Depth", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mColorA2StencilProbe = T3D_TEXTURE_MGR.createRenderTexture("RO_ColorA2Stencil", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mColorA3SplitProbe = T3D_TEXTURE_MGR.createRenderTexture("RO_ColorA3Split", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mColorA3ReuseWritable = T3D_TEXTURE_MGR.createRenderTexture("RO_ColorA3Reuse", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mColorB1D24S8Tex2D = T3D_TEXTURE_MGR.createRenderTexture("RO_ColorB1Tex2D", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mColorB1D24S8Depth2D = T3D_TEXTURE_MGR.createRenderTexture("RO_ColorB1Depth2D", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mColorB1Preserved = T3D_TEXTURE_MGR.createRenderTexture("RO_ColorB1Preserved", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mColorB2D32 = T3D_TEXTURE_MGR.createRenderTexture("RO_ColorB2D32", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mColorB2Replay = T3D_TEXTURE_MGR.createRenderTexture("RO_ColorB2Replay", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mColorB3Array = T3D_TEXTURE_MGR.createRenderTexture("RO_ColorB3Array", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mColorFrame2 = T3D_TEXTURE_MGR.createRenderTexture("RO_ColorFrame2", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                mColorMsaa = T3D_TEXTURE_MGR.createRenderTexture("RO_ColorMsaa", kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 4, 0, true);

                mDepthD24S8 = T3D_TEXTURE_MGR.createRenderTexture("RO_DepthD24S8", kRTSize, kRTSize, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, true);
                mDepthD32 = T3D_TEXTURE_MGR.createRenderTexture("RO_DepthD32", kRTSize, kRTSize, PixelFormat::E_PF_D32_FLOAT, 1, 1, 0, true);
                mDepthD32NoSRV = T3D_TEXTURE_MGR.createRenderTexture("RO_DepthD32NoSRV", kRTSize, kRTSize, PixelFormat::E_PF_D32_FLOAT, 1, 1, 0, false);
                mDepthMsaa = T3D_TEXTURE_MGR.createRenderTexture("RO_DepthMsaa", kRTSize, kRTSize, PixelFormat::E_PF_D32_FLOAT, 1, 4, 0, true);
                mDepthArrayD32 = T3D_TEXTURE_MGR.createRenderTexture(
                    "RO_DepthArrD32", TEXTURE_TYPE::TT_2D_ARRAY,
                    kRTSize, kRTSize, 2, PixelFormat::E_PF_D32_FLOAT, 1, true);

                if (!CheckCond(mColorA1DepthProbe && mColorA1StencilProbe && mColorA2DepthProbe
                        && mColorA2StencilProbe && mColorA3SplitProbe && mColorA3ReuseWritable
                        && mColorB1D24S8Tex2D && mColorB1D24S8Depth2D && mColorB1Preserved
                        && mColorB2D32 && mColorB2Replay && mColorB3Array && mColorFrame2 && mColorMsaa
                        && mDepthD24S8 && mDepthD32 && mDepthD32NoSRV && mDepthMsaa && mDepthArrayD32,
                    "failed to create offscreen render textures"))
                {
                    return T3D_ERR_FAIL;
                }

                // 验证 D24S8 实际映射为 Depth32Float_Stencil8，D32 映射为 Depth32Float
                id<MTLTexture> mtlD24S8 = GetMTLTex(mDepthD24S8.get());
                id<MTLTexture> mtlD32 = GetMTLTex(mDepthD32.get());
                if (!CheckCond(mtlD24S8 != nil && mtlD24S8.pixelFormat == MTLPixelFormatDepth32Float_Stencil8
                        && (mtlD24S8.usage & MTLTextureUsageShaderRead) != 0,
                    "D24S8 must map to Depth32Float_Stencil8 with ShaderRead"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(mtlD32 != nil && mtlD32.pixelFormat == MTLPixelFormatDepth32Float
                        && (mtlD32.usage & MTLTextureUsageShaderRead) != 0,
                    "D32_FLOAT must map to Depth32Float with ShaderRead"))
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

                if (mPhase == 0)
                {
                    if (!recordFrame1(ctx))
                    {
                        return T3D_ERR_FAIL;
                    }
                    mFrame1Diag = getMetalDiagnostics(ctx);
                    return T3D_OK;
                }
                if (mPhase == 1)
                {
                    if (!recordFrame2(ctx))
                    {
                        return T3D_ERR_FAIL;
                    }
                    mFrame2Diag = getMetalDiagnostics(ctx);
                    return T3D_OK;
                }
                return T3D_OK;
            }

            TResult verify(RHIContext *ctx) override
            {
                if (ctx == nullptr)
                {
                    return T3D_ERR_INVALID_POINTER;
                }
                if (!CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)),
                    "waitForMetalFramesIdle failed"))
                {
                    return T3D_ERR_FAIL;
                }

                if (mPhase == 0)
                {
                    if (!verifyFrame1(ctx))
                    {
                        return T3D_ERR_FAIL;
                    }
                    mPhase = 1;
                    return T3D_OK;
                }
                if (mPhase == 1)
                {
                    if (!verifyFrame2(ctx))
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
                mRectVS = nullptr;
                mSampleDepthVS = nullptr;
                mSolidPS = nullptr;
                mReadDepthTex2DPS = nullptr;
                mReadDepth2DPS = nullptr;
                mReadDepth2DArrayPS = nullptr;
                mReadDepthMSPS = nullptr;
                mPassVSColorPS = nullptr;

                mBlendOff = nullptr;
                mRasterNone = nullptr;
                mDSWriteAll10 = nullptr;
                mDSWriteAll20 = nullptr;
                mDSWriteAll30 = nullptr;
                mDSWriteAll40 = nullptr;
                mDSWriteLessReplace77 = nullptr;
                mDSWriteLessReplace99 = nullptr;
                mDSDepthLessNoWrite = nullptr;
                mDSDepthLessWrite = nullptr;
                mDSDepthAlwaysWrite = nullptr;
                mDSStencilEq88 = nullptr;
                mDSStencilEq10 = nullptr;
                mDSStencilEq20 = nullptr;
                mDSStencilEq30 = nullptr;
                mDSStencilEq40 = nullptr;
                mDSStencilEq99 = nullptr;
                mDSFaultTestA = nullptr;
                mDSFaultTestB = nullptr;

                mCBVS = nullptr;
                mCBPS = nullptr;

                auto unloadTex = [](RenderTexturePtr &rt) {
                    if (rt != nullptr)
                    {
                        T3D_TEXTURE_MGR.unload(rt);
                        rt = nullptr;
                    }
                };
                unloadTex(mColorA1DepthProbe);
                unloadTex(mColorA1StencilProbe);
                unloadTex(mColorA2DepthProbe);
                unloadTex(mColorA2StencilProbe);
                unloadTex(mColorA3SplitProbe);
                unloadTex(mColorA3ReuseWritable);
                unloadTex(mColorB1D24S8Tex2D);
                unloadTex(mColorB1D24S8Depth2D);
                unloadTex(mColorB1Preserved);
                unloadTex(mColorB2D32);
                unloadTex(mColorB2Replay);
                unloadTex(mColorB3Array);
                unloadTex(mColorFrame2);
                unloadTex(mColorMsaa);
                unloadTex(mDepthD24S8);
                unloadTex(mDepthD32);
                unloadTex(mDepthD32NoSRV);
                unloadTex(mDepthMsaa);
                unloadTex(mDepthArrayD32);
            }

        private:
            bool writeCB(RHIContext *ctx, const ConstantBufferPtr &cb, const float data[4])
            {
                Buffer buf {};
                buf.Data = const_cast<uint8_t *>(reinterpret_cast<const uint8_t *>(data));
                buf.DataSize = sizeof(float) * 4;
                return CheckCond(T3D_SUCCEEDED(ctx->writeBuffer(cb.get(), buf, true, 0)), "writeBuffer CB failed");
            }

            bool drawSolidRect(RHIContext *ctx, float x0, float x1, float z,
                float r, float g, float b, float a, DepthStencilState *dss)
            {
                const float rectData[4] = {x0, x1, z, 0.0f};
                const float colData[4] = {r, g, b, a};
                if (!writeCB(ctx, mCBVS, rectData) || !writeCB(ctx, mCBPS, colData))
                {
                    return false;
                }
                ctx->setBlendState(mBlendOff.get());
                ctx->setRasterizerState(mRasterNone.get());
                if (T3D_FAILED(ctx->setDepthStencilState(dss)))
                {
                    return false;
                }
                ctx->setVertexDeclaration(nullptr);
                ctx->setVertexShader(mRectVS.get());
                ctx->setPixelShader(mSolidPS.get());
                ConstantBuffers vsCB { mCBVS };
                ConstantBuffers psCB { mCBPS };
                ctx->setVSConstantBuffers(0, vsCB);
                ctx->setPSConstantBuffers(0, psCB);
                ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                return T3D_SUCCEEDED(ctx->render(6, 0));
            }

            bool writeDepthStencilStairs(RHIContext *ctx, RenderTexture *colorTex, RenderTexture *depthTex)
            {
                RenderTargetPtr rt = RenderTarget::create(colorTex, depthTex);
                rt->setDepthStencilReadOnly(kDepthStencilWritable);
                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(rt.get())), "stairs setRenderTarget failed"))
                {
                    return false;
                }
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                ctx->clearDepthStencil(1.0f, 0);
                // 4 纵条阶梯：Q0(-1..-0.5): z=0.25 s=10, Q1(-0.5..0): z=0.50 s=20, Q2(0..0.5): z=0.75 s=30, Q3(0.5..1): z=0.90 s=40
                return CheckCond(
                    drawSolidRect(ctx, -1.0f, -0.5f, 0.25f, 0.1f, 0.1f, 0.1f, 1.0f, mDSWriteAll10.get())
                    && drawSolidRect(ctx, -0.5f,  0.0f, 0.50f, 0.2f, 0.2f, 0.2f, 1.0f, mDSWriteAll20.get())
                    && drawSolidRect(ctx,  0.0f,  0.5f, 0.75f, 0.3f, 0.3f, 0.3f, 1.0f, mDSWriteAll30.get())
                    && drawSolidRect(ctx,  0.5f,  1.0f, 0.90f, 0.4f, 0.4f, 0.4f, 1.0f, mDSWriteAll40.get()),
                    "writeDepthStencilStairs draws failed");
            }

            bool recordGroupA(RHIContext *ctx)
            {
                // =============================================================
                // A1: 同一 RT 对象改位 kReadOnlyDepth 重绑 + 清除过滤 + 可写 DSS 保护深度但允许改模板
                // =============================================================
                {
                    RenderTargetPtr sameRT = RenderTarget::create(mColorA1DepthProbe.get(), mDepthD24S8.get());
                    sameRT->setDepthStencilReadOnly(kDepthStencilWritable);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(sameRT.get())), "A1 writable bind failed"))
                    {
                        return false;
                    }
                    ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    ctx->clearDepthStencil(1.0f, 0);
                    if (!CheckCond(
                        drawSolidRect(ctx, -1.0f, -0.5f, 0.25f, 0.1f, 0.1f, 0.1f, 1.0f, mDSWriteAll10.get())
                        && drawSolidRect(ctx, -0.5f,  0.0f, 0.50f, 0.2f, 0.2f, 0.2f, 1.0f, mDSWriteAll20.get())
                        && drawSolidRect(ctx,  0.0f,  0.5f, 0.75f, 0.3f, 0.3f, 0.3f, 1.0f, mDSWriteAll30.get())
                        && drawSolidRect(ctx,  0.5f,  1.0f, 0.90f, 0.4f, 0.4f, 0.4f, 1.0f, mDSWriteAll40.get()),
                        "A1 write stairs failed"))
                    {
                        return false;
                    }

                    // 同一 RT 对象切换为 kReadOnlyDepth 并重新绑定
                    sameRT->setDepthStencilReadOnly(kReadOnlyDepth);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(sameRT.get())), "A1 rebind kReadOnlyDepth failed"))
                    {
                        return false;
                    }

                    // 先发一次清色与绘制打开 encoder，再测 clearDepth 不拆 Pass 且返回 T3D_OK
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    if (!CheckCond(drawSolidRect(ctx, -1.0f, 1.0f, 0.10f, 0.2f, 0.0f, 0.0f, 1.0f, mDSWriteLessReplace77.get()),
                        "A1 kReadOnlyDepth draw with writable DSS failed"))
                    {
                        return false;
                    }

                    const uint64_t encBeforeSkip = getMetalDiagnostics(ctx).encoderCreations;
                    const uint64_t skipDepthBefore = getMetalDiagnostics(ctx).skippedReadOnlyDepthClears;
                    if (!CheckCond(T3D_SUCCEEDED(ctx->clearDepth(0.0f)), "A1 filtered clearDepth must return T3D_OK"))
                    {
                        return false;
                    }
                    // 再用原本可写的 DSS 在 z=0.10 绘制：应在同一 encoder 内继续，且不覆盖深度(0.25..0.90)
                    if (!CheckCond(drawSolidRect(ctx, -1.0f, 1.0f, 0.10f, 0.0f, 0.0f, 0.0f, 1.0f, mDSWriteLessReplace77.get()),
                        "A1 draw after filtered clearDepth failed"))
                    {
                        return false;
                    }
                    const MetalDiagnostics dAfterSkip = getMetalDiagnostics(ctx);
                    if (!CheckCond(dAfterSkip.encoderCreations == encBeforeSkip,
                            "filtered clearDepth must NOT split active render pass")
                        || !CheckCond(dAfterSkip.skippedReadOnlyDepthClears > skipDepthBefore,
                            "skippedReadOnlyDepthClears must increment"))
                    {
                        return false;
                    }

                    // clearDepthStencil(0.0f, 55): 跳过深度清除，但模板可写应清为 55；再 clearStencil(88) 清为 88
                    if (!CheckCond(T3D_SUCCEEDED(ctx->clearDepthStencil(0.0f, 55u))
                            && T3D_SUCCEEDED(ctx->clearStencil(88u)),
                        "A1 writable stencil clear under kReadOnlyDepth failed"))
                    {
                        return false;
                    }

                    // 在 mColorA1DepthProbe 用 z=0.40 (DepthFunc=kLess) 核对深度仍为 0.25/0.50/0.75/0.90：
                    // Q0(0.25) 失败保持红(255,0,0)，Q1/Q2/Q3 通过变绿(0,255,0)
                    ctx->clearColor(ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f));
                    if (!CheckCond(drawSolidRect(ctx, -1.0f, 1.0f, 0.40f, 0.0f, 1.0f, 0.0f, 1.0f, mDSDepthLessNoWrite.get()),
                        "A1 depth probe draw failed"))
                    {
                        return false;
                    }

                    // 在 mColorA1StencilProbe 核对可写模板已被 clearStencil(88) 改写为 88（全屏通过变青色 0,255,255）
                    RenderTargetPtr rtStProbe = RenderTarget::create(mColorA1StencilProbe.get(), mDepthD24S8.get());
                    rtStProbe->setDepthStencilReadOnly(kReadOnlyDepthStencil);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(rtStProbe.get())), "A1 stencil probe bind failed"))
                    {
                        return false;
                    }
                    ctx->clearColor(ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f));
                    if (!CheckCond(drawSolidRect(ctx, -1.0f, 1.0f, 0.50f, 0.0f, 1.0f, 1.0f, 1.0f, mDSStencilEq88.get()),
                        "A1 stencil==88 probe draw failed"))
                    {
                        return false;
                    }
                }

                // =============================================================
                // A2: kReadOnlyStencil — 保护模板(10/20/30/40)不被 clearStencil 与 Replace 99 改写，同时允许改写深度
                // =============================================================
                {
                    if (!writeDepthStencilStairs(ctx, mColorA2DepthProbe.get(), mDepthD24S8.get()))
                    {
                        return false;
                    }

                    RenderTargetPtr rtROStencil = RenderTarget::create(mColorA2DepthProbe.get(), mDepthD24S8.get());
                    rtROStencil->setDepthStencilReadOnly(kReadOnlyStencil);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(rtROStencil.get())), "A2 bind kReadOnlyStencil failed"))
                    {
                        return false;
                    }

                    // clearDepthStencil(0.80f, 99): 深度清为 0.80f，模板保持 10/20/30/40
                    const uint64_t skipStBefore = getMetalDiagnostics(ctx).skippedReadOnlyStencilClears;
                    if (!CheckCond(T3D_SUCCEEDED(ctx->clearDepthStencil(0.80f, 99u)), "A2 clearDepthStencil failed"))
                    {
                        return false;
                    }
                    // 在左半屏 (-1..0) 用原本可写的 DSS (DepthWrite=true, StencilPass=Replace ref=99) 写入深度 0.30f
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    if (!CheckCond(drawSolidRect(ctx, -1.0f, 0.0f, 0.30f, 0.1f, 0.1f, 0.1f, 1.0f, mDSWriteLessReplace99.get()),
                        "A2 left depth write + protected stencil draw failed"))
                    {
                        return false;
                    }
                    // clearStencil(99) 在活跃 encoder 上必须被过滤且不拆 Pass
                    const uint64_t encBefore = getMetalDiagnostics(ctx).encoderCreations;
                    if (!CheckCond(T3D_SUCCEEDED(ctx->clearStencil(99u)), "A2 filtered clearStencil must return T3D_OK"))
                    {
                        return false;
                    }
                    // 同 encoder 继续用 z=0.55f (kLess) 测深度：左半(0.30)失败保持暗红，右半(0.80)通过变蓝(0,0,255)
                    // 为准确对比背景，先结束并清色再绘制探针
                    if (!CheckCond(getMetalDiagnostics(ctx).encoderCreations == encBefore,
                            "filtered clearStencil must NOT split active pass")
                        || !CheckCond(getMetalDiagnostics(ctx).skippedReadOnlyStencilClears >= skipStBefore + 2,
                            "skippedReadOnlyStencilClears must increment for clearDepthStencil + clearStencil"))
                    {
                        return false;
                    }

                    ctx->clearColor(ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f));
                    if (!CheckCond(drawSolidRect(ctx, -1.0f, 1.0f, 0.55f, 0.0f, 0.0f, 1.0f, 1.0f, mDSDepthLessNoWrite.get()),
                        "A2 depth probe draw failed"))
                    {
                        return false;
                    }

                    // 核对模板仍为 10/20/30/40（而不是 99）：分别用 Eq 10/20/30/40 涂不同特征色，最后 Eq 99 涂白（不应命中任何像素）
                    RenderTargetPtr rtStCheck = RenderTarget::create(mColorA2StencilProbe.get(), mDepthD24S8.get());
                    rtStCheck->setDepthStencilReadOnly(kReadOnlyDepthStencil);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(rtStCheck.get())), "A2 stencil probe bind failed"))
                    {
                        return false;
                    }
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    if (!CheckCond(
                        drawSolidRect(ctx, -1.0f, 1.0f, 0.50f, 1.0f, 0.0f, 0.0f, 1.0f, mDSStencilEq10.get())
                        && drawSolidRect(ctx, -1.0f, 1.0f, 0.50f, 0.0f, 1.0f, 0.0f, 1.0f, mDSStencilEq20.get())
                        && drawSolidRect(ctx, -1.0f, 1.0f, 0.50f, 0.0f, 0.0f, 1.0f, 1.0f, mDSStencilEq30.get())
                        && drawSolidRect(ctx, -1.0f, 1.0f, 0.50f, 1.0f, 1.0f, 0.0f, 1.0f, mDSStencilEq40.get())
                        && drawSolidRect(ctx, -1.0f, 1.0f, 0.50f, 1.0f, 1.0f, 1.0f, 1.0f, mDSStencilEq99.get()),
                        "A2 stencil quadrant probe draws failed"))
                    {
                        return false;
                    }
                }

                // =============================================================
                // A3: kReadOnlyDepthStencil + 默认 DSS + 拆 Pass 保留 + 共享原状态切回可写未被污染
                // =============================================================
                {
                    if (!writeDepthStencilStairs(ctx, mColorA3SplitProbe.get(), mDepthD24S8.get()))
                    {
                        return false;
                    }

                    RenderTargetPtr rtROBoth = RenderTarget::create(mColorA3SplitProbe.get(), mDepthD24S8.get());
                    rtROBoth->setDepthStencilReadOnly(kReadOnlyDepthStencil);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(rtROBoth.get())), "A3 bind kReadOnlyDepthStencil failed"))
                    {
                        return false;
                    }

                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    // 1) 默认 DSS (nullptr) 走同一只读变体选择逻辑
                    if (!CheckCond(drawSolidRect(ctx, -1.0f, 1.0f, 0.05f, 0.1f, 0.1f, 0.1f, 1.0f, nullptr),
                        "A3 default DSS draw under kReadOnlyDepthStencil failed"))
                    {
                        return false;
                    }
                    // 2) 原本可写的自定义 DSS 在 z=0.05f 尝试改写深度和模板为 99（必须被双只读保护）
                    if (!CheckCond(drawSolidRect(ctx, -1.0f, 1.0f, 0.05f, 0.2f, 0.2f, 0.2f, 1.0f, mDSWriteLessReplace99.get()),
                        "A3 custom writable DSS draw under kReadOnlyDepthStencil failed"))
                    {
                        return false;
                    }
                    // 3) 三个清除入口均被过滤且不拆 Pass
                    const uint64_t encBefore = getMetalDiagnostics(ctx).encoderCreations;
                    if (!CheckCond(T3D_SUCCEEDED(ctx->clearDepth(0.0f))
                            && T3D_SUCCEEDED(ctx->clearStencil(99u))
                            && T3D_SUCCEEDED(ctx->clearDepthStencil(0.0f, 99u)),
                        "A3 all three filtered clears must return T3D_OK"))
                    {
                        return false;
                    }
                    if (!CheckCond(getMetalDiagnostics(ctx).encoderCreations == encBefore,
                        "A3 filtered clears must NOT split pass"))
                    {
                        return false;
                    }

                    // 4) 显式拆 Pass（endPass + clearColor），验证跨 Pass 深度(0.25/0.50/0.75/0.90)与模板(10/20/30/40)完整保留
                    ctx->endPass();
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    // z=0.60f (kLess): 仅 Q2(0.75) 与 Q3(0.90) 通过；分别叠色：
                    // 先用 DepthLessNoWrite z=0.60 写绿(0,255,0) -> Q0/Q1 黑, Q2/Q3 绿
                    // 再用 StencilEq10 写红(255,0,0) -> Q0 红, Q1 黑, Q2/Q3 绿
                    // 再用 StencilEq40 写蓝(0,0,255) -> Q0 红, Q1 黑, Q2 绿, Q3 蓝
                    if (!CheckCond(
                        drawSolidRect(ctx, -1.0f, 1.0f, 0.60f, 0.0f, 1.0f, 0.0f, 1.0f, mDSDepthLessNoWrite.get())
                        && drawSolidRect(ctx, -1.0f, 1.0f, 0.50f, 1.0f, 0.0f, 0.0f, 1.0f, mDSStencilEq10.get())
                        && drawSolidRect(ctx, -1.0f, 1.0f, 0.50f, 0.0f, 0.0f, 1.0f, 1.0f, mDSStencilEq40.get()),
                        "A3 split-pass preservation probe draws failed"))
                    {
                        return false;
                    }

                    // 5) 切回可写并复用同一个共享 mDSWriteLessReplace99，验证原状态语义未被修改（深度确实写入 0.15f，模板写入 99）
                    RenderTargetPtr rtReuse = RenderTarget::create(mColorA3ReuseWritable.get(), mDepthD24S8.get());
                    rtReuse->setDepthStencilReadOnly(kDepthStencilWritable);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(rtReuse.get())), "A3 switch back to writable failed"))
                    {
                        return false;
                    }
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    if (!CheckCond(drawSolidRect(ctx, -1.0f, 1.0f, 0.15f, 0.1f, 0.1f, 0.1f, 1.0f, mDSWriteLessReplace99.get()),
                        "A3 reuse shared writable DSS failed"))
                    {
                        return false;
                    }
                    ctx->endPass();
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    // 先画 z=0.20 (kLess)：因为深度已被改写为 0.15，0.20 < 0.15 全屏失败；
                    // 再用 StencilEq99 写亮紫(255,0,255)：全屏应为亮紫
                    if (!CheckCond(
                        drawSolidRect(ctx, -1.0f, 1.0f, 0.20f, 0.0f, 1.0f, 0.0f, 1.0f, mDSDepthLessNoWrite.get())
                        && drawSolidRect(ctx, -1.0f, 1.0f, 0.10f, 1.0f, 0.0f, 1.0f, 1.0f, mDSStencilEq99.get()),
                        "A3 shared writable DSS verification failed"))
                    {
                        return false;
                    }
                }

                return true;
            }

            bool recordGroupB(RHIContext *ctx)
            {
                // =============================================================
                // B1: D24S8 (Depth32Float_Stencil8) 双只读同绑：同一次 Draw 深度测试 + PS 采样（texture2d & depth2d）
                // =============================================================
                {
                    RenderTargetPtr rtWrite = RenderTarget::create(mColorB1D24S8Tex2D.get(), mDepthD24S8.get());
                    rtWrite->setDepthStencilReadOnly(kDepthStencilWritable);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(rtWrite.get())), "B1 writable bind failed"))
                    {
                        return false;
                    }
                    ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                    ctx->clearColor(ColorRGBA(10.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 1.0f));
                    ctx->clearDepthStencil(1.0f, 0);
                    // 左半深度 0.25，右半深度 0.75，背景色保持 (10, 20, 30)
                    if (!CheckCond(
                        drawSolidRect(ctx, -1.0f, 0.0f, 0.25f, 10.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 1.0f, mDSDepthAlwaysWrite.get())
                        && drawSolidRect(ctx, 0.0f, 1.0f, 0.75f, 10.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 1.0f, mDSDepthAlwaysWrite.get()),
                        "B1 write scene depth failed"))
                    {
                        return false;
                    }

                    // 切至 kReadOnlyDepthStencil 并同绑 D24S8 为 PS texture2d<float> SRV
                    rtWrite->setDepthStencilReadOnly(kReadOnlyDepthStencil);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(rtWrite.get())), "B1 bind kReadOnlyDepthStencil failed"))
                    {
                        return false;
                    }
                    const float rectZ050[4] = {-1.0f, 1.0f, 0.50f, 0.0f};
                    if (!writeCB(ctx, mCBVS, rectZ050))
                    {
                        return false;
                    }
                    ctx->setBlendState(mBlendOff.get());
                    ctx->setRasterizerState(mRasterNone.get());
                    // 即使传入 DepthWriteEnable=true 的 DSS，只读变体也强制 depthWriteEnabled=NO
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setDepthStencilState(mDSDepthLessWrite.get())), "B1 setDSS failed"))
                    {
                        return false;
                    }
                    ctx->setVertexDeclaration(nullptr);
                    ctx->setVertexShader(mRectVS.get());
                    ctx->setPixelShader(mReadDepthTex2DPS.get());
                    ConstantBuffers vsCB { mCBVS };
                    ctx->setVSConstantBuffers(0, vsCB);
                    PixelBuffers depthSRV { mDepthD24S8->getPixelBuffer() };
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setPSPixelBuffers(0, depthSRV)), "B1 bind depth SRV failed"))
                    {
                        return false;
                    }
                    ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                        "B1 simultaneous D24S8 kReadOnlyDepthStencil + texture2d PS read draw failed"))
                    {
                        return false;
                    }

                    // 再用显式 depth2d<float> PS 同绑测试写到 mColorB1D24S8Depth2D
                    RenderTargetPtr rtDepth2D = RenderTarget::create(mColorB1D24S8Depth2D.get(), mDepthD24S8.get());
                    rtDepth2D->setDepthStencilReadOnly(kReadOnlyDepthStencil);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(rtDepth2D.get())), "B1 depth2d bind failed"))
                    {
                        return false;
                    }
                    ctx->clearColor(ColorRGBA(10.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 1.0f));
                    ctx->setPixelShader(mReadDepth2DPS.get());
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                        "B1 simultaneous D24S8 kReadOnlyDepthStencil + depth2d PS read draw failed"))
                    {
                        return false;
                    }

                    // 解绑 PS SRV，在独立 Pass 中确认 D24S8 原始深度(0.25/0.75)完好保留
                    PixelBuffers unbindSRV { nullptr };
                    ctx->setPSPixelBuffers(0, unbindSRV);

                    RenderTargetPtr rtPreserved = RenderTarget::create(mColorB1Preserved.get(), mDepthD24S8.get());
                    rtPreserved->setDepthStencilReadOnly(kReadOnlyDepthStencil);
                    ctx->setRenderTarget(rtPreserved.get());
                    ctx->clearColor(ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f));
                    if (!CheckCond(drawSolidRect(ctx, -1.0f, 1.0f, 0.50f, 0.0f, 1.0f, 0.0f, 1.0f, mDSDepthLessNoWrite.get()),
                        "B1 preserved depth probe failed"))
                    {
                        return false;
                    }
                }

                // =============================================================
                // B2: D32_FLOAT (无模板) kReadOnlyDepth + 先绑 SRV 后挂 RT + Pending 重放
                // =============================================================
                {
                    RenderTargetPtr rtD32W = RenderTarget::create(mColorB2D32.get(), mDepthD32.get());
                    rtD32W->setDepthStencilReadOnly(kDepthStencilWritable);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(rtD32W.get())), "B2 writable bind failed"))
                    {
                        return false;
                    }
                    ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                    ctx->clearColor(ColorRGBA(40.0f / 255.0f, 50.0f / 255.0f, 60.0f / 255.0f, 1.0f));
                    ctx->clearDepth(1.0f);
                    if (!CheckCond(
                        drawSolidRect(ctx, -1.0f, 0.0f, 0.20f, 40.0f / 255.0f, 50.0f / 255.0f, 60.0f / 255.0f, 1.0f, mDSDepthAlwaysWrite.get())
                        && drawSolidRect(ctx, 0.0f, 1.0f, 0.80f, 40.0f / 255.0f, 50.0f / 255.0f, 60.0f / 255.0f, 1.0f, mDSDepthAlwaysWrite.get()),
                        "B2 write D32 depth failed"))
                    {
                        return false;
                    }
                    ctx->endPass();
                    ctx->resetRenderTarget();

                    // 先绑 SRV，后挂 kReadOnlyDepth RT（反向顺序）
                    PixelBuffers d32SRV { mDepthD32->getPixelBuffer() };
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setPSPixelBuffers(0, d32SRV)), "B2 bind SRV before RT failed"))
                    {
                        return false;
                    }
                    rtD32W->setDepthStencilReadOnly(kReadOnlyDepth);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(rtD32W.get())), "B2 bind RT after SRV failed"))
                    {
                        return false;
                    }
                    const float rectZ050[4] = {-1.0f, 1.0f, 0.50f, 0.0f};
                    if (!writeCB(ctx, mCBVS, rectZ050))
                    {
                        return false;
                    }
                    ctx->setBlendState(mBlendOff.get());
                    ctx->setRasterizerState(mRasterNone.get());
                    ctx->setDepthStencilState(mDSDepthLessWrite.get());
                    ctx->setVertexDeclaration(nullptr);
                    ctx->setVertexShader(mRectVS.get());
                    ctx->setPixelShader(mReadDepthTex2DPS.get());
                    ConstantBuffers vsCB { mCBVS };
                    ctx->setVSConstantBuffers(0, vsCB);
                    ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                        "B2 simultaneous D32 kReadOnlyDepth (SRV-before-RT) draw failed"))
                    {
                        return false;
                    }

                    // Pending 重放：切到另一个颜色 RT 复用同一 kReadOnlyDepth，不重新调用 setPSPixelBuffers
                    RenderTargetPtr rtReplay = RenderTarget::create(mColorB2Replay.get(), mDepthD32.get());
                    rtReplay->setDepthStencilReadOnly(kReadOnlyDepth);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(rtReplay.get())), "B2 replay RT bind failed"))
                    {
                        return false;
                    }
                    ctx->clearColor(ColorRGBA(40.0f / 255.0f, 50.0f / 255.0f, 60.0f / 255.0f, 1.0f));
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                        "B2 pending replay of simultaneous D32 SRV on new encoder failed"))
                    {
                        return false;
                    }

                    PixelBuffers unbindSRV { nullptr };
                    ctx->setPSPixelBuffers(0, unbindSRV);
                }

                // =============================================================
                // B3: 07 子资源视图：2DArray D32F slice=1 同绑只读深度测试 + PS depth2d_array 子视图采样
                // =============================================================
                {
                    RenderTargetPtr rtArrW = RenderTarget::create(mColorB3Array.get(), mDepthArrayD32.get());
                    rtArrW->setDepthStencilSubresource(MakeSub(0, 1, 1, 1));
                    rtArrW->setDepthStencilReadOnly(kDepthStencilWritable);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(rtArrW.get())), "B3 array writable bind failed"))
                    {
                        return false;
                    }
                    ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                    ctx->clearColor(ColorRGBA(20.0f / 255.0f, 30.0f / 255.0f, 40.0f / 255.0f, 1.0f));
                    ctx->clearDepth(1.0f);
                    if (!CheckCond(
                        drawSolidRect(ctx, -1.0f, 0.0f, 0.25f, 20.0f / 255.0f, 30.0f / 255.0f, 40.0f / 255.0f, 1.0f, mDSDepthAlwaysWrite.get())
                        && drawSolidRect(ctx, 0.0f, 1.0f, 0.75f, 20.0f / 255.0f, 30.0f / 255.0f, 40.0f / 255.0f, 1.0f, mDSDepthAlwaysWrite.get()),
                        "B3 array slice 1 depth write failed"))
                    {
                        return false;
                    }

                    rtArrW->setDepthStencilReadOnly(kReadOnlyDepth);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(rtArrW.get())), "B3 array kReadOnlyDepth bind failed"))
                    {
                        return false;
                    }
                    const float rectZ050[4] = {-1.0f, 1.0f, 0.50f, 0.0f};
                    if (!writeCB(ctx, mCBVS, rectZ050))
                    {
                        return false;
                    }
                    ctx->setBlendState(mBlendOff.get());
                    ctx->setRasterizerState(mRasterNone.get());
                    ctx->setDepthStencilState(mDSDepthLessWrite.get());
                    ctx->setVertexDeclaration(nullptr);
                    ctx->setVertexShader(mRectVS.get());
                    ctx->setPixelShader(mReadDepth2DArrayPS.get());
                    ConstantBuffers vsCB { mCBVS };
                    ctx->setVSConstantBuffers(0, vsCB);
                    PixelBuffers arrPBs { mDepthArrayD32->getPixelBuffer() };
                    TextureSubresources arrSubs { MakeSub(0, 1, 1, 1) };
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setPSPixelBuffers(0, arrPBs, arrSubs)), "B3 bind slice 1 SRV view failed"))
                    {
                        return false;
                    }
                    ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(6, 0)),
                        "B3 simultaneous 2DArray slice 1 read-only depth + subresource view SRV draw failed"))
                    {
                        return false;
                    }

                    PixelBuffers unbindSRV { nullptr };
                    TextureSubresources emptySubs;
                    ctx->setPSPixelBuffers(0, unbindSRV, emptySubs);
                }

                return true;
            }

            bool recordGroupC(RHIContext *ctx)
            {
                const uint64_t rejAttBefore = getMetalDiagnostics(ctx).rejectedAttachments;
                const uint64_t rejSrvBefore = getMetalDiagnostics(ctx).rejectedSrvBindings;
                const uint64_t rejDrawBefore = getMetalDiagnostics(ctx).rejectedDraws;

                // 先建立一个已知有效绑定，确保后续所有非法 setRenderTarget 不会覆盖旧绑定
                RenderTargetPtr validBase = RenderTarget::create(mColorB1Preserved.get(), mDepthD24S8.get());
                validBase->setDepthStencilReadOnly(kReadOnlyDepthStencil);
                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(validBase.get())), "C0 valid baseline bind failed"))
                {
                    return false;
                }

                // C1: 未知只读位必须被拒绝（T3D_ERR_INVALID_PARAM）
                {
                    RenderTargetPtr badBits = RenderTarget::create(mColorB1Preserved.get(), mDepthD24S8.get());
                    badBits->setDepthStencilReadOnly(kReadOnlyDepth | 0x4u);
                    if (!CheckCond(ctx->setRenderTarget(badBits.get()) == T3D_ERR_INVALID_PARAM,
                        "C1 unknown read-only bit must be rejected with T3D_ERR_INVALID_PARAM"))
                    {
                        return false;
                    }
                }

                // C2: 无外挂深度附件请求只读必须被拒绝
                {
                    RenderTargetPtr noDepth = RenderTarget::create(mColorB1Preserved.get(), nullptr);
                    noDepth->setDepthStencilReadOnly(kReadOnlyDepth);
                    if (!CheckCond(ctx->setRenderTarget(noDepth.get()) == T3D_ERR_INVALID_PARAM,
                        "C2 color-only RT with kReadOnlyDepth must be rejected"))
                    {
                        return false;
                    }
                }

                // C3: 无模板的 D32_FLOAT 请求 kReadOnlyStencil / kReadOnlyDepthStencil 必须被拒绝
                {
                    RenderTargetPtr d32BadSt = RenderTarget::create(mColorB2D32.get(), mDepthD32.get());
                    d32BadSt->setDepthStencilReadOnly(kReadOnlyStencil);
                    if (!CheckCond(ctx->setRenderTarget(d32BadSt.get()) == T3D_ERR_INVALID_PARAM,
                        "C3 D32_FLOAT with kReadOnlyStencil must be rejected"))
                    {
                        return false;
                    }
                    d32BadSt->setDepthStencilReadOnly(kReadOnlyDepthStencil);
                    if (!CheckCond(ctx->setRenderTarget(d32BadSt.get()) == T3D_ERR_INVALID_PARAM,
                        "C3 D32_FLOAT with kReadOnlyDepthStencil must be rejected"))
                    {
                        return false;
                    }
                }

                // C4: 07 非法子资源与只读组合必须被拒绝
                {
                    RenderTargetPtr badSub = RenderTarget::create(mColorB3Array.get(), mDepthArrayD32.get());
                    badSub->setDepthStencilSubresource(MakeSub(0, 1, 5, 1));
                    badSub->setDepthStencilReadOnly(kReadOnlyDepth);
                    if (!CheckCond(T3D_FAILED(ctx->setRenderTarget(badSub.get())),
                        "C4 out-of-bounds depth subresource with kReadOnlyDepth must be rejected"))
                    {
                        return false;
                    }
                }

                // C5: 绑定期间修改标志但未重绑，后续 clear 与 draw 必须拒绝继续使用旧状态
                {
                    validBase->setDepthStencilReadOnly(kDepthStencilWritable);
                    if (!CheckCond(ctx->clearDepth(1.0f) == T3D_ERR_INVALID_PARAM,
                            "C5 clearDepth after un-rebound flag mutation must be rejected")
                        || !CheckCond(ctx->clearStencil(0) == T3D_ERR_INVALID_PARAM,
                            "C5 clearStencil after un-rebound flag mutation must be rejected")
                        || !CheckCond(ctx->clearDepthStencil(1.0f, 0) == T3D_ERR_INVALID_PARAM,
                            "C5 clearDepthStencil after un-rebound flag mutation must be rejected")
                        || !CheckCond(T3D_FAILED(drawSolidRect(ctx, -1.0f, 1.0f, 0.5f, 0, 0, 0, 1, mDSDepthLessNoWrite.get()) ? T3D_OK : T3D_ERR_INVALID_PARAM),
                            "C5 draw after un-rebound flag mutation must be rejected"))
                    {
                        return false;
                    }
                    // 恢复合法绑定
                    validBase->setDepthStencilReadOnly(kReadOnlyDepthStencil);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(validBase.get())), "C5 rebind after mutation failed"))
                    {
                        return false;
                    }
                }

                // C6: 同绑安全与别名负测
                {
                    const float rectZ050[4] = {-1.0f, 1.0f, 0.50f, 0.0f};
                    if (!writeCB(ctx, mCBVS, rectZ050))
                    {
                        return false;
                    }
                    ConstantBuffers vsCB { mCBVS };
                    ctx->setVSConstantBuffers(0, vsCB);
                    ctx->setBlendState(mBlendOff.get());
                    ctx->setRasterizerState(mRasterNone.get());
                    ctx->setVertexDeclaration(nullptr);
                    ctx->setPrimitiveType(PrimitiveType::kTriangleList);

                    // C6a: 可写深度附件 + PS SRV（RT-then-SRV 与 SRV-then-RT 两种顺序）
                    RenderTargetPtr rtWritableD32 = RenderTarget::create(mColorB2D32.get(), mDepthD32.get());
                    rtWritableD32->setDepthStencilReadOnly(kDepthStencilWritable);
                    ctx->setRenderTarget(rtWritableD32.get());
                    ctx->setDepthStencilState(mDSDepthLessNoWrite.get());
                    ctx->setVertexShader(mRectVS.get());
                    ctx->setPixelShader(mReadDepthTex2DPS.get());
                    PixelBuffers d32SRV { mDepthD32->getPixelBuffer() };
                    ctx->setPSPixelBuffers(0, d32SRV);
                    if (!CheckCond(T3D_FAILED(ctx->render(6, 0)),
                        "C6a writable depth + PS SRV (RT-then-SRV) must be rejected"))
                    {
                        return false;
                    }
                    // 反向顺序：SRV 已在槽 0，重绑可写 RT
                    ctx->setRenderTarget(rtWritableD32.get());
                    if (!CheckCond(T3D_FAILED(ctx->render(6, 0)),
                        "C6a writable depth + PS SRV (SRV-then-RT) must be rejected"))
                    {
                        return false;
                    }

                    // C6b: 07 子资源视图别名（2DArray slice=1 可写附件 + slice=1 视图 SRV）
                    RenderTargetPtr rtWritableArr = RenderTarget::create(mColorB3Array.get(), mDepthArrayD32.get());
                    rtWritableArr->setDepthStencilSubresource(MakeSub(0, 1, 1, 1));
                    rtWritableArr->setDepthStencilReadOnly(kDepthStencilWritable);
                    ctx->setRenderTarget(rtWritableArr.get());
                    ctx->setPixelShader(mReadDepth2DArrayPS.get());
                    PixelBuffers arrPBs { mDepthArrayD32->getPixelBuffer() };
                    TextureSubresources arrSubs { MakeSub(0, 1, 1, 1) };
                    ctx->setPSPixelBuffers(0, arrPBs, arrSubs);
                    if (!CheckCond(T3D_FAILED(ctx->render(6, 0)),
                        "C6b writable 2DArray depth slice 1 + overlapping view SRV must be rejected"))
                    {
                        return false;
                    }

                    // C6c: 打包 D24S8 仅深度只读（模板仍可写）+ PS SRV -> 必须拒绝
                    RenderTargetPtr rtPackedPartial = RenderTarget::create(mColorB1Preserved.get(), mDepthD24S8.get());
                    rtPackedPartial->setDepthStencilReadOnly(kReadOnlyDepth);
                    ctx->setRenderTarget(rtPackedPartial.get());
                    ctx->setPixelShader(mReadDepthTex2DPS.get());
                    PixelBuffers d24s8SRV { mDepthD24S8->getPixelBuffer() };
                    TextureSubresources emptySubs;
                    ctx->setPSPixelBuffers(0, d24s8SRV, emptySubs);
                    if (!CheckCond(T3D_FAILED(ctx->render(6, 0)),
                        "C6c packed D24S8 with writable stencil + PS SRV must be rejected"))
                    {
                        return false;
                    }
                    PixelBuffers unbind { nullptr };
                    ctx->setPSPixelBuffers(0, unbind, emptySubs);

                    // C6d: 只读深度附件 + VS 采样 -> 必须拒绝
                    RenderTargetPtr rtRO = RenderTarget::create(mColorB2D32.get(), mDepthD32.get());
                    rtRO->setDepthStencilReadOnly(kReadOnlyDepth);
                    ctx->setRenderTarget(rtRO.get());
                    ctx->setVertexShader(mSampleDepthVS.get());
                    ctx->setPixelShader(mPassVSColorPS.get());
                    ctx->setVSPixelBuffers(0, d32SRV, emptySubs);
                    if (!CheckCond(T3D_FAILED(ctx->render(6, 0)),
                        "C6d read-only depth simultaneous sampling in VS must be rejected"))
                    {
                        return false;
                    }
                    ctx->setVSPixelBuffers(0, unbind, emptySubs);

                    // C6e: MSAA 4x 只读深度附件 + PS depth2d_ms 同绑 -> 必须拒绝
                    RenderTargetPtr rtMsaaRO = RenderTarget::create(mColorMsaa.get(), mDepthMsaa.get());
                    rtMsaaRO->setDepthStencilReadOnly(kReadOnlyDepth);
                    ctx->setRenderTarget(rtMsaaRO.get());
                    ctx->setVertexShader(mRectVS.get());
                    ctx->setPixelShader(mReadDepthMSPS.get());
                    PixelBuffers msDepthSRV { mDepthMsaa->getPixelBuffer() };
                    ctx->setPSPixelBuffers(0, msDepthSRV, emptySubs);
                    if (!CheckCond(T3D_FAILED(ctx->render(6, 0)),
                        "C6e MSAA 4x read-only depth simultaneous PS sampling must be rejected"))
                    {
                        return false;
                    }
                    ctx->setPSPixelBuffers(0, unbind, emptySubs);

                    // C6f: 缺少 ShaderRead 的深度附件（shaderReadable=false）同绑 -> 必须拒绝
                    RenderTargetPtr rtNoSRV = RenderTarget::create(mColorB2D32.get(), mDepthD32NoSRV.get());
                    rtNoSRV->setDepthStencilReadOnly(kReadOnlyDepth);
                    ctx->setRenderTarget(rtNoSRV.get());
                    ctx->setPixelShader(mReadDepthTex2DPS.get());
                    PixelBuffers noSrvPB { mDepthD32NoSRV->getPixelBuffer() };
                    ctx->setPSPixelBuffers(0, noSrvPB, emptySubs);
                    if (!CheckCond(T3D_FAILED(ctx->render(6, 0)),
                        "C6f depth texture without ShaderRead must be rejected"))
                    {
                        return false;
                    }
                    ctx->setPSPixelBuffers(0, unbind, emptySubs);

                    // C6g: 非深度纹理绑定到 depth2d<float> 着色器槽 -> 必须拒绝
                    ctx->setRenderTarget(rtRO.get());
                    ctx->setPixelShader(mReadDepth2DPS.get());
                    PixelBuffers colorAsDepth { mColorA1DepthProbe->getPixelBuffer() };
                    ctx->setPSPixelBuffers(0, colorAsDepth, emptySubs);
                    if (!CheckCond(T3D_FAILED(ctx->render(6, 0)),
                        "C6g color texture bound to depth2d shader slot must be rejected"))
                    {
                        return false;
                    }
                    ctx->setPSPixelBuffers(0, unbind, emptySubs);
                }

                // C7: DSS 变体创建失败必须沿调用链返回错误并阻止 Draw，绝不回退到可写 DSS
                {
                    const uint64_t dssFailBefore = getMetalDiagnostics(ctx).dssVariantCreationFailures;
                    RenderTargetPtr rtRO = RenderTarget::create(mColorB1Preserved.get(), mDepthD24S8.get());
                    rtRO->setDepthStencilReadOnly(kReadOnlyDepthStencil);
                    ctx->setRenderTarget(rtRO.get());
                    ctx->setVertexShader(mRectVS.get());
                    ctx->setPixelShader(mSolidPS.get());

                    // C7a: 编码器未打开时注入失败，在 render() 阶段失败并阻止 Draw
                    MetalFaultInjectionConfig fi {};
                    fi.failDepthStencilStateCreation = true;
                    setMetalFaultInjection(ctx, fi);
                    ctx->setDepthStencilState(mDSFaultTestA.get());
                    if (!CheckCond(T3D_FAILED(ctx->render(6, 0)),
                        "C7a DSS variant creation failure must reject draw and never fall back"))
                    {
                        return false;
                    }

                    // C7b: 先用合法状态打开编码器，再注入失败调 setDepthStencilState(mDSFaultTestB) -> 返回错误且后续 Draw 也被拒绝
                    if (!CheckCond(drawSolidRect(ctx, -1.0f, 1.0f, 0.99f, 0, 0, 0, 0, mDSDepthLessNoWrite.get()),
                        "C7b open encoder with valid DSS failed"))
                    {
                        return false;
                    }
                    fi.failDepthStencilStateCreation = true;
                    setMetalFaultInjection(ctx, fi);
                    if (!CheckCond(T3D_FAILED(ctx->setDepthStencilState(mDSFaultTestB.get())),
                        "C7b setDepthStencilState on active encoder must propagate variant creation failure"))
                    {
                        return false;
                    }
                    if (!CheckCond(T3D_FAILED(ctx->render(6, 0)),
                        "C7b draw after failed setDepthStencilState must be rejected"))
                    {
                        return false;
                    }

                    if (!CheckCond(getMetalDiagnostics(ctx).dssVariantCreationFailures >= dssFailBefore + 2,
                        "C7 dssVariantCreationFailures must increment"))
                    {
                        return false;
                    }
                }

                // C8: 能力关闭路径验证（forceDisableReadOnlyDepthStencil）
                {
                    MetalFaultInjectionConfig fi {};
                    fi.forceDisableReadOnlyDepthStencil = true;
                    setMetalFaultInjection(ctx, fi);
                    RenderTargetPtr rtRO = RenderTarget::create(mColorB1Preserved.get(), mDepthD24S8.get());
                    rtRO->setDepthStencilReadOnly(kReadOnlyDepthStencil);
                    if (!CheckCond(ctx->setRenderTarget(rtRO.get()) == T3D_ERR_INVALID_PARAM,
                        "C8 setRenderTarget with read-only flag must fail when capability is disabled"))
                    {
                        setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});
                        return false;
                    }
                    setMetalFaultInjection(ctx, MetalFaultInjectionConfig{});
                }

                const MetalDiagnostics diagAfter = getMetalDiagnostics(ctx);
                if (!CheckCond(diagAfter.rejectedAttachments >= rejAttBefore + 6,
                        "C rejectedAttachments did not reach expected count")
                    || !CheckCond(diagAfter.rejectedSrvBindings >= rejSrvBefore + 7,
                        "C rejectedSrvBindings did not reach expected count")
                    || !CheckCond(diagAfter.rejectedDraws >= rejDrawBefore + 10,
                        "C rejectedDraws did not reach expected count"))
                {
                    return false;
                }

                // 解绑并 reset，确保下一帧不再残留任何 SRV 或只读标志
                ctx->endPass();
                ctx->reset();
                return true;
            }

            bool recordFrame1(RHIContext *ctx)
            {
                if (!recordGroupA(ctx))
                {
                    return false;
                }
                if (!recordGroupB(ctx))
                {
                    return false;
                }
                if (!recordGroupC(ctx))
                {
                    return false;
                }
                return true;
            }

            bool recordFrame2(RHIContext *ctx)
            {
                // 下一帧：同一张 D24S8 深度纹理切回完全可写并重写深度为 0.35f，确认无残留 SRV 冲突
                RenderTargetPtr rtF2 = RenderTarget::create(mColorFrame2.get(), mDepthD24S8.get());
                rtF2->setDepthStencilReadOnly(kDepthStencilWritable);
                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(rtF2.get())), "Frame2 writable setRenderTarget failed"))
                {
                    return false;
                }
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                ctx->clearDepthStencil(1.0f, 0);
                // 写入左半 z=0.35f，右半保持 clearDepth 1.0f
                if (!CheckCond(drawSolidRect(ctx, -1.0f, 0.0f, 0.35f, 0.1f, 0.1f, 0.1f, 1.0f, mDSDepthAlwaysWrite.get()),
                    "Frame2 rewrite left depth to 0.35 failed"))
                {
                    return false;
                }
                ctx->endPass();
                // 再清颜色并用 z=0.50f (kLess) 探测：左半(0.35)失败保持黑，右半(1.00)通过变黄(255,255,0)
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                if (!CheckCond(drawSolidRect(ctx, -1.0f, 1.0f, 0.50f, 1.0f, 1.0f, 0.0f, 1.0f, mDSDepthLessNoWrite.get()),
                    "Frame2 probe rewritten depth failed"))
                {
                    return false;
                }
                ctx->endPass();
                ctx->reset();
                return true;
            }

            bool verifyFrame1(RHIContext *ctx)
            {
                printf("[readonly-depth] Frame1 diag: roDepthPass=%llu roStencilPass=%llu simulDraws=%llu "
                       "dssHits=%llu dssMiss=%llu dssCreated=%llu dssFail=%llu skipDClear=%llu skipSClear=%llu "
                       "rejAtt=%llu rejSrv=%llu rejDraw=%llu\n",
                    (unsigned long long)mFrame1Diag.readOnlyDepthPasses,
                    (unsigned long long)mFrame1Diag.readOnlyStencilPasses,
                    (unsigned long long)mFrame1Diag.readOnlyDepthSimultaneousDraws,
                    (unsigned long long)mFrame1Diag.dssVariantCacheHits,
                    (unsigned long long)mFrame1Diag.dssVariantCacheMisses,
                    (unsigned long long)mFrame1Diag.dssVariantCreations,
                    (unsigned long long)mFrame1Diag.dssVariantCreationFailures,
                    (unsigned long long)mFrame1Diag.skippedReadOnlyDepthClears,
                    (unsigned long long)mFrame1Diag.skippedReadOnlyStencilClears,
                    (unsigned long long)mFrame1Diag.rejectedAttachments,
                    (unsigned long long)mFrame1Diag.rejectedSrvBindings,
                    (unsigned long long)mFrame1Diag.rejectedDraws);

                if (!CheckCond(mFrame1Diag.readOnlyDepthPasses >= 4
                        && mFrame1Diag.readOnlyStencilPasses >= 4
                        && mFrame1Diag.readOnlyDepthSimultaneousDraws >= 5
                        && mFrame1Diag.dssVariantCreations >= 4
                        && mFrame1Diag.dssVariantCacheHits >= 2
                        && mFrame1Diag.dssVariantCreationFailures >= 2
                        && mFrame1Diag.skippedReadOnlyDepthClears >= 4
                        && mFrame1Diag.skippedReadOnlyStencilClears >= 4,
                    "Frame1 diagnostic counters did not hit all required paths"))
                {
                    return false;
                }

                std::vector<uint8_t> px;

                // A1 depth probe: Q0(x=8) 红(255,0,0), Q1(24)/Q2(40)/Q3(56) 绿(0,255,0)
                if (!CheckCond(ReadbackRGBA8(ctx, mColorA1DepthProbe.get(), px), "readback A1DepthProbe failed")
                    || !CheckPixelRGBA(px, kRTSize,  8, 32, 255,   0,   0, 255, 2, "A1 Q0 depth must remain 0.25")
                    || !CheckPixelRGBA(px, kRTSize, 24, 32,   0, 255,   0, 255, 2, "A1 Q1 depth must remain 0.50")
                    || !CheckPixelRGBA(px, kRTSize, 40, 32,   0, 255,   0, 255, 2, "A1 Q2 depth must remain 0.75")
                    || !CheckPixelRGBA(px, kRTSize, 56, 32,   0, 255,   0, 255, 2, "A1 Q3 depth must remain 0.90"))
                {
                    return false;
                }

                // A1 stencil probe: 模板可写已清为 88 -> 全屏青色(0,255,255)
                if (!CheckCond(ReadbackRGBA8(ctx, mColorA1StencilProbe.get(), px), "readback A1StencilProbe failed")
                    || !CheckPixelRGBA(px, kRTSize,  8, 32,   0, 255, 255, 255, 2, "A1 stencil Q0 must be 88")
                    || !CheckPixelRGBA(px, kRTSize, 56, 32,   0, 255, 255, 255, 2, "A1 stencil Q3 must be 88"))
                {
                    return false;
                }

                // A2 depth probe: 左半(x=16)深度已改为 0.30 -> 红(255,0,0)；右半(x=48)已清为 0.80 -> 蓝(0,0,255)
                if (!CheckCond(ReadbackRGBA8(ctx, mColorA2DepthProbe.get(), px), "readback A2DepthProbe failed")
                    || !CheckPixelRGBA(px, kRTSize, 16, 32, 255,   0,   0, 255, 2, "A2 left depth must have changed to 0.30")
                    || !CheckPixelRGBA(px, kRTSize, 48, 32,   0,   0, 255, 255, 2, "A2 right depth must have cleared to 0.80"))
                {
                    return false;
                }

                // A2 stencil probe: Q0 红(10), Q1 绿(20), Q2 蓝(30), Q3 黄(40)，均未被 clearStencil(99) 或 Replace(99) 改写
                if (!CheckCond(ReadbackRGBA8(ctx, mColorA2StencilProbe.get(), px), "readback A2StencilProbe failed")
                    || !CheckPixelRGBA(px, kRTSize,  8, 32, 255,   0,   0, 255, 2, "A2 Q0 stencil must remain 10")
                    || !CheckPixelRGBA(px, kRTSize, 24, 32,   0, 255,   0, 255, 2, "A2 Q1 stencil must remain 20")
                    || !CheckPixelRGBA(px, kRTSize, 40, 32,   0,   0, 255, 255, 2, "A2 Q2 stencil must remain 30")
                    || !CheckPixelRGBA(px, kRTSize, 56, 32, 255, 255,   0, 255, 2, "A2 Q3 stencil must remain 40"))
                {
                    return false;
                }

                // A3 split pass probe: Q0 红, Q1 黑, Q2 绿, Q3 蓝
                if (!CheckCond(ReadbackRGBA8(ctx, mColorA3SplitProbe.get(), px), "readback A3SplitProbe failed")
                    || !CheckPixelRGBA(px, kRTSize,  8, 32, 255,   0,   0, 255, 2, "A3 Q0 depth/stencil mismatch")
                    || !CheckPixelRGBA(px, kRTSize, 24, 32,   0,   0,   0, 255, 2, "A3 Q1 depth/stencil mismatch")
                    || !CheckPixelRGBA(px, kRTSize, 40, 32,   0, 255,   0, 255, 2, "A3 Q2 depth/stencil mismatch")
                    || !CheckPixelRGBA(px, kRTSize, 56, 32,   0,   0, 255, 255, 2, "A3 Q3 depth/stencil mismatch"))
                {
                    return false;
                }

                // A3 reuse shared writable DSS: 全屏亮紫(255,0,255)
                if (!CheckCond(ReadbackRGBA8(ctx, mColorA3ReuseWritable.get(), px), "readback A3ReuseWritable failed")
                    || !CheckPixelRGBA(px, kRTSize, 32, 32, 255,   0, 255, 255, 2, "A3 shared writable DSS must remain writable"))
                {
                    return false;
                }

                // B1 D24S8 simultaneous texture2d: 左半遮挡保留背景(10,20,30)，右半采样 0.75 -> (191,64,128)
                if (!CheckCond(ReadbackRGBA8(ctx, mColorB1D24S8Tex2D.get(), px), "readback B1Tex2D failed")
                    || !CheckPixelRGBA(px, kRTSize, 16, 32,  10,  20,  30, 255, 2, "B1 tex2d left must be occluded (background kept)")
                    || !CheckPixelRGBA(px, kRTSize, 48, 32, 191,  64, 128, 255, 3, "B1 tex2d right must match sampled depth 0.75"))
                {
                    return false;
                }

                // B1 D24S8 simultaneous depth2d: 左半背景(10,20,30)，右半采样 0.75 -> (191,64,64)
                if (!CheckCond(ReadbackRGBA8(ctx, mColorB1D24S8Depth2D.get(), px), "readback B1Depth2D failed")
                    || !CheckPixelRGBA(px, kRTSize, 16, 32,  10,  20,  30, 255, 2, "B1 depth2d left must be occluded")
                    || !CheckPixelRGBA(px, kRTSize, 48, 32, 191,  64,  64, 255, 3, "B1 depth2d right must match sampled depth 0.75"))
                {
                    return false;
                }

                // B1 preserved depth: 左半(0.25)红, 右半(0.75)绿
                if (!CheckCond(ReadbackRGBA8(ctx, mColorB1Preserved.get(), px), "readback B1Preserved failed")
                    || !CheckPixelRGBA(px, kRTSize, 16, 32, 255,   0,   0, 255, 2, "B1 preserved left depth must remain 0.25")
                    || !CheckPixelRGBA(px, kRTSize, 48, 32,   0, 255,   0, 255, 2, "B1 preserved right depth must remain 0.75"))
                {
                    return false;
                }

                // B2 D32_FLOAT (SRV-before-RT & Pending replay): 左半背景(40,50,60)，右半采样 0.80 -> (204,51,128)
                if (!CheckCond(ReadbackRGBA8(ctx, mColorB2D32.get(), px), "readback B2D32 failed")
                    || !CheckPixelRGBA(px, kRTSize, 16, 32,  40,  50,  60, 255, 2, "B2 D32 left must be occluded")
                    || !CheckPixelRGBA(px, kRTSize, 48, 32, 204,  51, 128, 255, 3, "B2 D32 right must match sampled depth 0.80"))
                {
                    return false;
                }
                if (!CheckCond(ReadbackRGBA8(ctx, mColorB2Replay.get(), px), "readback B2Replay failed")
                    || !CheckPixelRGBA(px, kRTSize, 16, 32,  40,  50,  60, 255, 2, "B2 replay left must be occluded")
                    || !CheckPixelRGBA(px, kRTSize, 48, 32, 204,  51, 128, 255, 3, "B2 replay right must match sampled depth 0.80"))
                {
                    return false;
                }

                // B3 2DArray slice=1: 左半背景(20,30,40)，右半采样 0.75 -> (191,64,191)
                if (!CheckCond(ReadbackRGBA8(ctx, mColorB3Array.get(), px), "readback B3Array failed")
                    || !CheckPixelRGBA(px, kRTSize, 16, 32,  20,  30,  40, 255, 2, "B3 array left must be occluded")
                    || !CheckPixelRGBA(px, kRTSize, 48, 32, 191,  64, 191, 255, 3, "B3 array right must match sampled depth 0.75"))
                {
                    return false;
                }

                return true;
            }

            bool verifyFrame2(RHIContext *ctx)
            {
                std::vector<uint8_t> px;
                if (!CheckCond(ReadbackRGBA8(ctx, mColorFrame2.get(), px), "readback Frame2 failed")
                    || !CheckPixelRGBA(px, kRTSize, 16, 32,   0,   0,   0, 255, 2, "Frame2 left rewritten depth 0.35 must occlude z=0.50")
                    || !CheckPixelRGBA(px, kRTSize, 48, 32, 255, 255,   0, 255, 2, "Frame2 right cleared depth 1.00 must pass z=0.50"))
                {
                    return false;
                }
                printf("[readonly-depth] Frame2 rewrite verified (no stale SRV, depth rewritten cleanly).\n");
                return true;
            }

            uint32_t                mPhase {0};
            MetalDiagnostics        mFrame1Diag {};
            MetalDiagnostics        mFrame2Diag {};

            ShaderVariantPtr        mRectVS;
            ShaderVariantPtr        mSampleDepthVS;
            ShaderVariantPtr        mSolidPS;
            ShaderVariantPtr        mReadDepthTex2DPS;
            ShaderVariantPtr        mReadDepth2DPS;
            ShaderVariantPtr        mReadDepth2DArrayPS;
            ShaderVariantPtr        mReadDepthMSPS;
            ShaderVariantPtr        mPassVSColorPS;

            BlendStatePtr           mBlendOff;
            RasterizerStatePtr      mRasterNone;
            DepthStencilStatePtr    mDSWriteAll10;
            DepthStencilStatePtr    mDSWriteAll20;
            DepthStencilStatePtr    mDSWriteAll30;
            DepthStencilStatePtr    mDSWriteAll40;
            DepthStencilStatePtr    mDSWriteLessReplace77;
            DepthStencilStatePtr    mDSWriteLessReplace99;
            DepthStencilStatePtr    mDSDepthLessNoWrite;
            DepthStencilStatePtr    mDSDepthLessWrite;
            DepthStencilStatePtr    mDSDepthAlwaysWrite;
            DepthStencilStatePtr    mDSStencilEq88;
            DepthStencilStatePtr    mDSStencilEq10;
            DepthStencilStatePtr    mDSStencilEq20;
            DepthStencilStatePtr    mDSStencilEq30;
            DepthStencilStatePtr    mDSStencilEq40;
            DepthStencilStatePtr    mDSStencilEq99;
            DepthStencilStatePtr    mDSFaultTestA;
            DepthStencilStatePtr    mDSFaultTestB;

            ConstantBufferPtr       mCBVS;
            ConstantBufferPtr       mCBPS;

            RenderTexturePtr        mColorA1DepthProbe;
            RenderTexturePtr        mColorA1StencilProbe;
            RenderTexturePtr        mColorA2DepthProbe;
            RenderTexturePtr        mColorA2StencilProbe;
            RenderTexturePtr        mColorA3SplitProbe;
            RenderTexturePtr        mColorA3ReuseWritable;
            RenderTexturePtr        mColorB1D24S8Tex2D;
            RenderTexturePtr        mColorB1D24S8Depth2D;
            RenderTexturePtr        mColorB1Preserved;
            RenderTexturePtr        mColorB2D32;
            RenderTexturePtr        mColorB2Replay;
            RenderTexturePtr        mColorB3Array;
            RenderTexturePtr        mColorFrame2;
            RenderTexturePtr        mColorMsaa;

            RenderTexturePtr        mDepthD24S8;
            RenderTexturePtr        mDepthD32;
            RenderTexturePtr        mDepthD32NoSRV;
            RenderTexturePtr        mDepthMsaa;
            RenderTexturePtr        mDepthArrayD32;
        };
    }

    std::unique_ptr<IMetalProbeCase> createReadOnlyDepthProbeCase()
    {
        return std::make_unique<ReadOnlyDepthProbeCase>();
    }
}
