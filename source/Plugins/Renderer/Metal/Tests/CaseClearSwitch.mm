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
#error "CaseClearSwitch.mm must be compiled with ARC (-fobjc-arc)"
#endif

#include <climits>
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
                fprintf(stderr, "[clear-switch FAIL] %s\n", msg);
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
                fprintf(stderr, "[clear-switch FAIL] readback command buffer status=%ld\n", (long)cb.status);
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
                fprintf(stderr, "[clear-switch FAIL] %s pixel out of range (%u,%u)\n", label, x, y);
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
                    "[clear-switch FAIL] %s at (%u,%u): got=(%u,%u,%u,%u) expected=(%u,%u,%u,%u) tol=%u\n",
                    label, x, y, r, g, b, a, er, eg, eb, ea, tol);
                return false;
            }
            return true;
        }

        bool CheckRGBAValue(const uint8_t rgba[4], uint8_t er, uint8_t eg, uint8_t eb, uint8_t ea,
            uint8_t tol, const char *label)
        {
            if (std::abs(int(rgba[0]) - int(er)) > tol
                || std::abs(int(rgba[1]) - int(eg)) > tol
                || std::abs(int(rgba[2]) - int(eb)) > tol
                || std::abs(int(rgba[3]) - int(ea)) > tol)
            {
                fprintf(stderr,
                    "[clear-switch FAIL] %s: got=(%u,%u,%u,%u) expected=(%u,%u,%u,%u) tol=%u\n",
                    label, rgba[0], rgba[1], rgba[2], rgba[3], er, eg, eb, ea, tol);
                return false;
            }
            return true;
        }

        /// present 前采样 drawable 的左/右两点像素（在提交同一 MTLCommandBuffer 前通过 blit 拷贝到共享缓冲）
        struct DrawableSampleCapture
        {
            id<MTLBuffer>  staging {nil};
            uint32_t       texWidth {0};
            uint32_t       texHeight {0};
            MTLPixelFormat pixelFormat {MTLPixelFormatInvalid};
            bool           captured {false};

            void decodePixel(uint32_t sampleIndex, uint8_t outRGBA[4]) const
            {
                outRGBA[0] = outRGBA[1] = outRGBA[2] = outRGBA[3] = 0;
                if (staging == nil)
                {
                    return;
                }
                const uint8_t *p = static_cast<const uint8_t *>([staging contents]) + sampleIndex * 256;
                if (pixelFormat == MTLPixelFormatBGRA8Unorm || pixelFormat == MTLPixelFormatBGRA8Unorm_sRGB)
                {
                    outRGBA[0] = p[2];
                    outRGBA[1] = p[1];
                    outRGBA[2] = p[0];
                    outRGBA[3] = p[3];
                }
                else
                {
                    outRGBA[0] = p[0];
                    outRGBA[1] = p[1];
                    outRGBA[2] = p[2];
                    outRGBA[3] = p[3];
                }
            }
        };

        void PrePresentCaptureCallback(void *nativeCmd, void *nativeDrawableTex, void *userData)
        {
            auto *cap = static_cast<DrawableSampleCapture *>(userData);
            if (cap == nullptr || nativeCmd == nullptr || nativeDrawableTex == nullptr)
            {
                return;
            }
            id<MTLCommandBuffer> cmd = (__bridge id<MTLCommandBuffer>)nativeCmd;
            id<MTLTexture> tex = (__bridge id<MTLTexture>)nativeDrawableTex;
            id<MTLDevice> device = tex.device;
            if (device == nil || tex.width < 4 || tex.height < 4)
            {
                return;
            }

            cap->texWidth = static_cast<uint32_t>(tex.width);
            cap->texHeight = static_cast<uint32_t>(tex.height);
            cap->pixelFormat = tex.pixelFormat;
            cap->staging = [device newBufferWithLength:512 options:MTLResourceStorageModeShared];
            if (cap->staging == nil)
            {
                return;
            }

            const NSUInteger xLeft = tex.width / 4;
            const NSUInteger xRight = (tex.width * 3) / 4;
            const NSUInteger yMid = tex.height / 2;

            id<MTLBlitCommandEncoder> blit = [cmd blitCommandEncoder];
            [blit copyFromTexture:tex
                      sourceSlice:0
                      sourceLevel:0
                     sourceOrigin:MTLOriginMake(xLeft, yMid, 0)
                       sourceSize:MTLSizeMake(1, 1, 1)
                         toBuffer:cap->staging
                destinationOffset:0
           destinationBytesPerRow:256
         destinationBytesPerImage:256];
            [blit copyFromTexture:tex
                      sourceSlice:0
                      sourceLevel:0
                     sourceOrigin:MTLOriginMake(xRight, yMid, 0)
                       sourceSize:MTLSizeMake(1, 1, 1)
                         toBuffer:cap->staging
                destinationOffset:256
           destinationBytesPerRow:256
         destinationBytesPerImage:256];
            [blit endEncoding];
            cap->captured = true;
        }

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

        struct VertexPC
        {
            float x, y, z;
            float r, g, b, a;
        };

        class CaseClearSwitch : public IMetalProbeCase
        {
        public:
            const char *getName() const override { return "clear-switch"; }
            bool isComplete() const override { return mStage >= 2; }
            double getTimeoutSeconds() const override { return 30.0; }

            TResult setup(RHIContext *ctx) override
            {
                // 0. 5 个纹理创建接口对非法未知 PixelFormat 均应返回 nullptr
                if (!runInvalidPixelFormatChecks(ctx))
                {
                    return T3D_ERR_FAIL;
                }

                RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
                if (!CheckCond(rw != nullptr, "default RenderWindow exists"))
                {
                    return T3D_ERR_FAIL;
                }
                mWindowRT = RenderTarget::create(rw);
                if (!CheckCond(mWindowRT != nullptr, "create window RenderTarget"))
                {
                    return T3D_ERR_FAIL;
                }

                // 创建离屏渲染目标
                auto makeColorRT = [](const char *name) {
                    return T3D_TEXTURE_MGR.createRenderTexture(
                        name, kRTSize, kRTSize, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
                };

                mRTATex = makeColorRT("CS_RTA");
                mRTBTex = makeColorRT("CS_RTB");
                mRTCTex = makeColorRT("CS_RTC");
                mRTDTex = makeColorRT("CS_RTD");
                mRTMrt0Tex = makeColorRT("CS_Mrt0");
                mRTMrt1Tex = makeColorRT("CS_Mrt1");
                mRTMrtArr0Tex = makeColorRT("CS_MrtArr0");
                mRTMrtArr1Tex = makeColorRT("CS_MrtArr1");
                mRTDSColorTex = makeColorRT("CS_DSColor");
                mRTDSDepthTex = T3D_TEXTURE_MGR.createRenderTexture(
                    "CS_DSDepth", kRTSize, kRTSize, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false);
                mRTScissorTex = makeColorRT("CS_Scissor");
                mRTScissorEmptyTex = makeColorRT("CS_ScissorEmpty");
                mRTScissorRecoverTex = makeColorRT("CS_ScissorRecover");
                mRTResetBlendTex = makeColorRT("CS_ResetBlend");
                mRTNoQueueTex = makeColorRT("CS_NoQueue");

                if (!CheckCond(mRTATex != nullptr && mRTBTex != nullptr && mRTCTex != nullptr
                        && mRTDTex != nullptr && mRTMrt0Tex != nullptr && mRTMrt1Tex != nullptr
                        && mRTMrtArr0Tex != nullptr && mRTMrtArr1Tex != nullptr
                        && mRTDSColorTex != nullptr && mRTDSDepthTex != nullptr
                        && mRTScissorTex != nullptr && mRTScissorEmptyTex != nullptr
                        && mRTScissorRecoverTex != nullptr && mRTResetBlendTex != nullptr
                        && mRTNoQueueTex != nullptr,
                    "create offscreen RenderTextures"))
                {
                    return T3D_ERR_FAIL;
                }

                mRTA = RenderTarget::create(mRTATex);
                mRTB = RenderTarget::create(mRTBTex);
                mRTC = RenderTarget::create(mRTCTex);
                mRTD = RenderTarget::create(mRTDTex);

                RenderTextures mrtList = { mRTMrt0Tex, mRTMrt1Tex };
                mRTMrt = RenderTarget::create(mrtList);

                RenderTextures mrtArrList = { mRTMrtArr0Tex, mRTMrtArr1Tex };
                mRTMrtArr = RenderTarget::create(mrtArrList);

                mRTDepthStencil = RenderTarget::create(mRTDSColorTex, mRTDSDepthTex);
                mRTScissor = RenderTarget::create(mRTScissorTex);
                mRTScissorEmpty = RenderTarget::create(mRTScissorEmptyTex);
                mRTScissorRecover = RenderTarget::create(mRTScissorRecoverTex);
                mRTResetBlend = RenderTarget::create(mRTResetBlendTex);
                mRTNoQueue = RenderTarget::create(mRTNoQueueTex);

                // 编译基础着色器与顶点声明
                mVS = createCompiledShader(SHADER_STAGE::kVertex, kColorVS);
                mPS = createCompiledShader(SHADER_STAGE::kPixel, kColorPS);
                if (!CheckCond(mVS != nullptr && mPS != nullptr, "compile basic color shaders"))
                {
                    return T3D_ERR_FAIL;
                }

                VertexAttributes attrs(2);
                attrs[0] = VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
                    VertexAttribute::Semantic::E_VAS_POSITION, 0);
                attrs[1] = VertexAttribute(0, 12, VertexAttribute::Type::E_VAT_FLOAT4,
                    VertexAttribute::Semantic::E_VAS_DIFFUSE, 0);
                mVD = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attrs, mVS.get());
                if (!CheckCond(mVD != nullptr, "create VertexDeclaration"))
                {
                    return T3D_ERR_FAIL;
                }

                // 构建各种全屏/左半屏三角形 VB 及 3 索引 IB
                mVBFullRed = makeFullTriVB(0.5f, 1.0f, 0.0f, 0.0f, 1.0f);
                mVBFullGreenZ05 = makeFullTriVB(0.5f, 0.0f, 1.0f, 0.0f, 1.0f);
                mVBFullBlue = makeFullTriVB(0.5f, 0.0f, 0.0f, 1.0f, 1.0f);
                mVBFullCyan = makeFullTriVB(0.5f, 0.0f, 1.0f, 1.0f, 1.0f);
                mVBFullWhite = makeFullTriVB(0.5f, 1.0f, 1.0f, 1.0f, 1.0f);
                mVBLeftRedZ025 = makeLeftHalfTriVB(0.25f, 1.0f, 0.0f, 0.0f, 1.0f);

                const uint16_t indices[3] = { 0, 1, 2 };
                Buffer ibBuf = makeOwnedBuffer(indices, sizeof(indices));
                mIBTri = T3D_RENDER_BUFFER_MGR.loadIndexBuffer(
                    IndexType::E_IT_16BITS, 3, ibBuf, MemoryType::kVRAM, Usage::kStatic, kCPUNone);

                // 光栅化状态（关闭裁剪 vs 开启裁剪）
                RasterizerDesc rsOff;
                rsOff.CullMode = CullingMode::kNone;
                rsOff.ScissorEnable = false;
                mRSNoScissor = T3D_RENDER_STATE_MGR.loadRasterizerState(rsOff);

                RasterizerDesc rsOn;
                rsOn.CullMode = CullingMode::kNone;
                rsOn.ScissorEnable = true;
                mRSScissor = T3D_RENDER_STATE_MGR.loadRasterizerState(rsOn);

                // 混合状态（默认 / 屏蔽颜色写 / 使用 kBlendConstant）
                BlendDesc bdDefault;
                mBlendDefault = T3D_RENDER_STATE_MGR.loadBlendState(bdDefault);

                BlendDesc bdNoColor;
                bdNoColor.RenderTargetStates[0].BlendEnable = false;
                bdNoColor.RenderTargetStates[0].ColorMask = kWriteMaskNone;
                mBlendNoColor = T3D_RENDER_STATE_MGR.loadBlendState(bdNoColor);

                BlendDesc bdConst;
                bdConst.RenderTargetStates[0].BlendEnable = true;
                bdConst.RenderTargetStates[0].SrcBlend = BlendFactor::kBlendConstant;
                bdConst.RenderTargetStates[0].DestBlend = BlendFactor::kZero;
                bdConst.RenderTargetStates[0].BlendOp = BlendOperation::kAdd;
                bdConst.RenderTargetStates[0].SrcBlendAlpha = BlendFactor::kOne;
                bdConst.RenderTargetStates[0].DstBlendAlpha = BlendFactor::kZero;
                bdConst.RenderTargetStates[0].BlendOpAlpha = BlendOperation::kAdd;
                bdConst.RenderTargetStates[0].ColorMask = kWriteMaskAll;
                mBlendConstFactor = T3D_RENDER_STATE_MGR.loadBlendState(bdConst);

                // 深度模板状态
                DepthStencilDesc dsOff;
                dsOff.DepthTestEnable = false;
                dsOff.DepthWriteEnable = false;
                dsOff.StencilEnable = false;
                mDSOff = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsOff);

                // 写入深度与模板（ref = 5）
                DepthStencilDesc dsWriteDepthAndStencil5;
                dsWriteDepthAndStencil5.DepthTestEnable = true;
                dsWriteDepthAndStencil5.DepthWriteEnable = true;
                dsWriteDepthAndStencil5.DepthFunc = CompareFunction::kLess;
                dsWriteDepthAndStencil5.StencilEnable = true;
                dsWriteDepthAndStencil5.StencilRef = 5;
                dsWriteDepthAndStencil5.FrontFace.StencilFunc = CompareFunction::kAlwaysPass;
                dsWriteDepthAndStencil5.FrontFace.StencilPassOp = StencilOp::kReplace;
                dsWriteDepthAndStencil5.BackFace = dsWriteDepthAndStencil5.FrontFace;
                mDSWriteDepthStencil5 = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsWriteDepthAndStencil5);

                // 仅测试深度（kLess，用于跨 Pass 深度保留验证）
                DepthStencilDesc dsTestDepthLess;
                dsTestDepthLess.DepthTestEnable = true;
                dsTestDepthLess.DepthWriteEnable = true;
                dsTestDepthLess.DepthFunc = CompareFunction::kLess;
                dsTestDepthLess.StencilEnable = false;
                mDSTestDepthLess = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsTestDepthLess);

                // 仅测试模板（ref = 5, kEqual）
                DepthStencilDesc dsTestStencil5;
                dsTestStencil5.DepthTestEnable = false;
                dsTestStencil5.DepthWriteEnable = false;
                dsTestStencil5.StencilEnable = true;
                dsTestStencil5.StencilRef = 5;
                dsTestStencil5.FrontFace.StencilFunc = CompareFunction::kEqual;
                dsTestStencil5.FrontFace.StencilPassOp = StencilOp::kKeep;
                dsTestStencil5.BackFace = dsTestStencil5.FrontFace;
                mDSTestStencil5 = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsTestStencil5);

                // 窗口隐式深度模板写入（ref = 7）与读取测试（ref = 7）
                DepthStencilDesc dsWinWrite7;
                dsWinWrite7.DepthTestEnable = false;
                dsWinWrite7.DepthWriteEnable = false;
                dsWinWrite7.StencilEnable = true;
                dsWinWrite7.StencilRef = 7;
                dsWinWrite7.FrontFace.StencilFunc = CompareFunction::kAlwaysPass;
                dsWinWrite7.FrontFace.StencilPassOp = StencilOp::kReplace;
                dsWinWrite7.BackFace = dsWinWrite7.FrontFace;
                mDSWinWriteStencil7 = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsWinWrite7);

                DepthStencilDesc dsWinTest7;
                dsWinTest7.DepthTestEnable = false;
                dsWinTest7.DepthWriteEnable = false;
                dsWinTest7.StencilEnable = true;
                dsWinTest7.StencilRef = 7;
                dsWinTest7.FrontFace.StencilFunc = CompareFunction::kEqual;
                dsWinTest7.FrontFace.StencilPassOp = StencilOp::kKeep;
                dsWinTest7.BackFace = dsWinTest7.FrontFace;
                mDSWinTestStencil7 = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsWinTest7);

                return CheckCond(mVBFullRed != nullptr && mVBFullGreenZ05 != nullptr
                        && mVBFullBlue != nullptr && mVBFullCyan != nullptr
                        && mVBFullWhite != nullptr && mVBLeftRedZ025 != nullptr
                        && mIBTri != nullptr && mRSNoScissor != nullptr && mRSScissor != nullptr
                        && mBlendDefault != nullptr && mBlendNoColor != nullptr
                        && mBlendConstFactor != nullptr && mDSOff != nullptr
                        && mDSWriteDepthStencil5 != nullptr && mDSTestDepthLess != nullptr
                        && mDSTestStencil5 != nullptr && mDSWinWriteStencil7 != nullptr
                        && mDSWinTestStencil7 != nullptr,
                    "create all test resources and states") ? T3D_OK : T3D_ERR_FAIL;
            }

            TResult record(RHIContext *ctx) override
            {
                if (mStage == 0)
                {
                    return recordFrame1WindowClearOnly(ctx);
                }
                return recordFrame2FullClearScissorReset(ctx);
            }

            TResult verify(RHIContext *ctx) override
            {
                if (mStage == 0)
                {
                    const TResult ret = verifyFrame1WindowClearOnly(ctx);
                    if (T3D_SUCCEEDED(ret))
                    {
                        mStage = 1;
                    }
                    return ret;
                }
                const TResult ret = verifyFrame2FullClearScissorReset(ctx);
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
                    setMetalPrePresentCallback(renderer->getContext(), nullptr, nullptr);
                }

                mWindowRT = nullptr;
                mRTA = nullptr;
                mRTB = nullptr;
                mRTC = nullptr;
                mRTD = nullptr;
                mRTMrt = nullptr;
                mRTMrtArr = nullptr;
                mRTDepthStencil = nullptr;
                mRTScissor = nullptr;
                mRTScissorEmpty = nullptr;
                mRTScissorRecover = nullptr;
                mRTResetBlend = nullptr;
                mRTNoQueue = nullptr;

                auto unloadTex = [](RenderTexturePtr &tex) {
                    if (tex != nullptr)
                    {
                        T3D_TEXTURE_MGR.unload(tex);
                        tex = nullptr;
                    }
                };
                unloadTex(mRTATex);
                unloadTex(mRTBTex);
                unloadTex(mRTCTex);
                unloadTex(mRTDTex);
                unloadTex(mRTMrt0Tex);
                unloadTex(mRTMrt1Tex);
                unloadTex(mRTMrtArr0Tex);
                unloadTex(mRTMrtArr1Tex);
                unloadTex(mRTDSColorTex);
                unloadTex(mRTDSDepthTex);
                unloadTex(mRTScissorTex);
                unloadTex(mRTScissorEmptyTex);
                unloadTex(mRTScissorRecoverTex);
                unloadTex(mRTResetBlendTex);
                unloadTex(mRTNoQueueTex);

                mVS = nullptr;
                mPS = nullptr;
                mVD = nullptr;
                mVBFullRed = nullptr;
                mVBFullGreenZ05 = nullptr;
                mVBFullBlue = nullptr;
                mVBFullCyan = nullptr;
                mVBFullWhite = nullptr;
                mVBLeftRedZ025 = nullptr;
                mIBTri = nullptr;
                mRSNoScissor = nullptr;
                mRSScissor = nullptr;
                mBlendDefault = nullptr;
                mBlendNoColor = nullptr;
                mBlendConstFactor = nullptr;
                mDSOff = nullptr;
                mDSWriteDepthStencil5 = nullptr;
                mDSTestDepthLess = nullptr;
                mDSTestStencil5 = nullptr;
                mDSWinWriteStencil7 = nullptr;
                mDSWinTestStencil7 = nullptr;
                mFrame1Capture.staging = nil;
                mFrame2WindowCapture.staging = nil;
            }

        private:
            // Frame 1：独立完整帧——显式绑定窗口、仅 clearColor、不调 beginPass 且不调 Draw，present 前读回 drawable
            TResult recordFrame1WindowClearOnly(RHIContext *ctx)
            {
                resetMetalDiagnostics(ctx);
                mFrame1Capture = DrawableSampleCapture{};
                setMetalPrePresentCallback(ctx, &PrePresentCaptureCallback, &mFrame1Capture);

                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mWindowRT)), "F1: bind window RT"))
                    return T3D_ERR_FAIL;
                if (!CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.25f, 0.50f, 0.75f, 1.0f))), "F1: clearColor only"))
                    return T3D_ERR_FAIL;
                return T3D_OK;
            }

            TResult verifyFrame1WindowClearOnly(RHIContext *ctx)
            {
                setMetalPrePresentCallback(ctx, nullptr, nullptr);
                if (!CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)), "F1: wait idle"))
                    return T3D_ERR_FAIL;

                const MetalDiagnostics diag = getMetalDiagnostics(ctx);
                if (!CheckCond(diag.beginPassCalls == 0, "F1: beginPassCalls == 0")
                    || !CheckCond(diag.drawCalls == 0, "F1: drawCalls == 0")
                    || !CheckCond(diag.clearOnlyPasses >= 1, "F1: clearOnlyPasses >= 1")
                    || !CheckCond(diag.clearPasses >= 1, "F1: clearPasses >= 1")
                    || !CheckCond(mFrame1Capture.captured, "F1: drawable pixels captured before present"))
                {
                    fprintf(stderr,
                        "[clear-switch] F1 diag: beginPass=%llu draws=%llu clearPasses=%llu clearOnly=%llu captured=%d\n",
                        (unsigned long long)diag.beginPassCalls,
                        (unsigned long long)diag.drawCalls,
                        (unsigned long long)diag.clearPasses,
                        (unsigned long long)diag.clearOnlyPasses,
                        mFrame1Capture.captured ? 1 : 0);
                    return T3D_ERR_FAIL;
                }

                uint8_t leftRGBA[4] {}, rightRGBA[4] {};
                mFrame1Capture.decodePixel(0, leftRGBA);
                mFrame1Capture.decodePixel(1, rightRGBA);
                if (!CheckRGBAValue(leftRGBA, 64, 128, 191, 255, 2, "F1: window clear-only left pixel")
                    || !CheckRGBAValue(rightRGBA, 64, 128, 191, 255, 2, "F1: window clear-only right pixel"))
                {
                    return T3D_ERR_FAIL;
                }
                return T3D_OK;
            }

            void bindBasicPipeline(RHIContext *ctx, VertexBuffer *vb, RasterizerState *rs,
                DepthStencilState *ds, BlendState *bs)
            {
                ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                ctx->setRasterizerState(rs);
                ctx->setDepthStencilState(ds);
                ctx->setBlendState(bs);
                ctx->setVertexShader(mVS);
                ctx->setPixelShader(mPS);
                ctx->setVertexDeclaration(mVD);
                ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                VertexBuffers vbs = { vb };
                VertexStrides strides = { sizeof(VertexPC) };
                VertexOffsets offsets = { 0 };
                ctx->setVertexBuffers(0, vbs, strides, offsets);
            }

            // Frame 2：离屏多目标清屏、跨 Pass 深度/模板、窗口隐式 Depth32Float_Stencil8、裁剪、reset()、负例
            TResult recordFrame2FullClearScissorReset(RHIContext *ctx)
            {
                resetMetalDiagnostics(ctx);

                // =============================================================
                // 1. 离屏清屏 + 切目标 / 解绑 / reset / 覆写 / MRT 独立与批量清屏
                // =============================================================
                // A 清红 -> 直接切 B 清绿 -> resetRenderTarget（均无 Draw）
                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTA)), "bind RTA")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f))), "clear RTA red")
                    || !CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTB)), "switch to RTB")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 1.0f, 0.0f, 1.0f))), "clear RTB green")
                    || !CheckCond(T3D_SUCCEEDED(ctx->resetRenderTarget()), "unbind RTB"))
                {
                    return T3D_ERR_FAIL;
                }

                // C 清蓝 -> 直接 reset()（reset 必须先落实 C 清屏，再清空状态）
                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTC)), "bind RTC")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 0.0f, 1.0f, 1.0f))), "clear RTC blue")
                    || !CheckCond(T3D_SUCCEEDED(ctx->reset()), "reset after RTC clear"))
                {
                    return T3D_ERR_FAIL;
                }

                // reset() 后立即绘制必须被拒绝（无旧状态残留）
                if (!CheckCond(T3D_FAILED(ctx->render(3, 0)), "draw immediately after reset() must fail"))
                {
                    return T3D_ERR_FAIL;
                }

                // D 连续两次清屏（红 -> 黄）最后一次生效
                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTD)), "bind RTD")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f))), "clear RTD red")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(1.0f, 1.0f, 0.0f, 1.0f))), "clear RTD yellow")
                    || !CheckCond(T3D_SUCCEEDED(ctx->resetRenderTarget()), "unbind RTD"))
                {
                    return T3D_ERR_FAIL;
                }

                // MRT 单附件独立清屏（0=红, 1=绿）+ endPass 落实
                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTMrt)), "bind MRT")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(0, ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f))), "clear MRT[0] red")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(1, ColorRGBA(0.0f, 1.0f, 0.0f, 1.0f))), "clear MRT[1] green")
                    || !CheckCond(T3D_SUCCEEDED(ctx->endPass()), "endPass commits MRT clears"))
                {
                    return T3D_ERR_FAIL;
                }

                // MRT 批量数组清屏（0=紫, 1=橙）
                ColorArray mrtColors = {
                    ColorRGBA(0.5f, 0.0f, 1.0f, 1.0f),
                    ColorRGBA(1.0f, 0.5f, 0.0f, 1.0f),
                };
                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTMrtArr)), "bind MRTArr")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(mrtColors)), "bulk clearColor array")
                    || !CheckCond(T3D_SUCCEEDED(ctx->resetRenderTarget()), "unbind MRTArr"))
                {
                    return T3D_ERR_FAIL;
                }

                // =============================================================
                // 2. 清屏负例：非法附件索引 / 批量越界 / 无目标不排队
                // =============================================================
                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTNoQueue)), "bind RTNoQueue")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 1.0f, 0.0f, 1.0f))), "pre-clear RTNoQueue green")
                    || !CheckCond(T3D_SUCCEEDED(ctx->resetRenderTarget()), "unbind RTNoQueue"))
                {
                    return T3D_ERR_FAIL;
                }

                // 无目标时清屏不报错且不排队
                if (!CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f))), "clearColor without RT returns OK")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearDepth(0.0f)), "clearDepth without RT returns OK")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearStencil(99)), "clearStencil without RT returns OK"))
                {
                    return T3D_ERR_FAIL;
                }
                // 重新绑定 RTNoQueue 并走一次空 Pass，应保留先前绿色（证明上面无目标清屏未排队污染）
                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTNoQueue)), "rebind RTNoQueue")
                    || !CheckCond(T3D_SUCCEEDED(ctx->beginPass()), "beginPass RTNoQueue")
                    || !CheckCond(T3D_SUCCEEDED(ctx->endPass()), "endPass RTNoQueue"))
                {
                    return T3D_ERR_FAIL;
                }

                // 单附件 RT 传越界附件索引 / 超长 ColorArray 必须返回越界错误
                if (!CheckCond(ctx->clearColor(1, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f)) == T3D_ERR_OUT_OF_BOUND,
                        "clearColor(index=1) on 1-attachment RT must return T3D_ERR_OUT_OF_BOUND")
                    || !CheckCond(ctx->clearColor(mrtColors) == T3D_ERR_OUT_OF_BOUND,
                        "clearColor(array size 2) on 1-attachment RT must return T3D_ERR_OUT_OF_BOUND"))
                {
                    return T3D_ERR_FAIL;
                }

                // =============================================================
                // 3. 离屏单采样跨 Pass 深度与模板保留 + 仅 clearDepth 不破坏模板
                // =============================================================
                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTDepthStencil)), "bind RTDepthStencil")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f))), "clear DS color black")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearDepthStencil(1.0f, 0)), "clear DS depth=1 stencil=0"))
                {
                    return T3D_ERR_FAIL;
                }
                // Pass 1：左半区画红 z=0.25，写入深度 0.25 与模板 5
                bindBasicPipeline(ctx, mVBLeftRedZ025, mRSNoScissor, mDSWriteDepthStencil5, mBlendDefault);
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "DS Pass 1 draw left red z=0.25 stencil=5")
                    || !CheckCond(T3D_SUCCEEDED(ctx->endPass()), "DS Pass 1 endPass"))
                {
                    return T3D_ERR_FAIL;
                }
                // Pass 2：不清屏，全屏画绿 z=0.5（左半区因保留深度 0.25 < 0.5 失败保持红，右半区变绿）
                bindBasicPipeline(ctx, mVBFullGreenZ05, mRSNoScissor, mDSTestDepthLess, mBlendDefault);
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "DS Pass 2 draw full green z=0.5")
                    || !CheckCond(T3D_SUCCEEDED(ctx->endPass()), "DS Pass 2 endPass"))
                {
                    return T3D_ERR_FAIL;
                }
                // Pass 3：仅 clearDepth(1.0) 不破坏模板 5，全屏画蓝且 stencil==5 才通过（左半区变蓝，右半区仍为绿）
                if (!CheckCond(T3D_SUCCEEDED(ctx->clearDepth(1.0f)), "DS Pass 3 clearDepth only"))
                {
                    return T3D_ERR_FAIL;
                }
                bindBasicPipeline(ctx, mVBFullBlue, mRSNoScissor, mDSTestStencil5, mBlendDefault);
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "DS Pass 3 draw full blue stencil==5")
                    || !CheckCond(T3D_SUCCEEDED(ctx->endPass()), "DS Pass 3 endPass"))
                {
                    return T3D_ERR_FAIL;
                }

                // =============================================================
                // 4. 裁剪矩形：负原点截断、UINT32_MAX、空交集跳过全部 4 种 Draw 且不丢弃清屏、恢复有效区与禁用恢复全目标
                // =============================================================
                // 4a. 负原点 x=-3, w=5 -> 交集 [0,2)x[0,64) 画红；极大范围 x=60, w=UINT32_MAX, h=UINT32_MAX -> [60,64)x[0,64) 画绿
                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTScissor)), "bind RTScissor")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f))), "clear RTScissor black"))
                {
                    return T3D_ERR_FAIL;
                }
                bindBasicPipeline(ctx, mVBFullRed, mRSScissor, mDSOff, mBlendDefault);
                ctx->setScissorRect(-3, 0, 5, kRTSize);
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "scissor negative origin draw"))
                {
                    return T3D_ERR_FAIL;
                }
                bindBasicPipeline(ctx, mVBFullGreenZ05, mRSScissor, mDSOff, mBlendDefault);
                ctx->setScissorRect(60, 0, UINT32_MAX, UINT32_MAX);
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "scissor UINT32_MAX extent draw")
                    || !CheckCond(T3D_SUCCEEDED(ctx->endPass()), "endPass RTScissor"))
                {
                    return T3D_ERR_FAIL;
                }

                // 4b. 空交集：跳过全部 4 种绘制且返回 T3D_OK，同时绝不丢弃整附件清屏（纯紫）
                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTScissorEmpty)), "bind RTScissorEmpty")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.5f, 0.0f, 0.5f, 1.0f))), "clear RTScissorEmpty purple"))
                {
                    return T3D_ERR_FAIL;
                }
                bindBasicPipeline(ctx, mVBFullWhite, mRSScissor, mDSOff, mBlendDefault);
                ctx->setIndexBuffer(mIBTri);
                ctx->setScissorRect(100, 100, 16, 16); // 完全在 64x64 目标外 -> 空交集

                const MetalDiagnostics beforeSkip = getMetalDiagnostics(ctx);
                if (!CheckCond(ctx->render(3, 0) == T3D_OK, "empty scissor render(vertex) returns OK")
                    || !CheckCond(ctx->render(3, 0, 0) == T3D_OK, "empty scissor render(indexed) returns OK")
                    || !CheckCond(ctx->renderInstanced(3, 1, 0, 0) == T3D_OK, "empty scissor renderInstanced returns OK")
                    || !CheckCond(ctx->renderIndexedInstanced(3, 1, 0, 0, 0) == T3D_OK, "empty scissor renderIndexedInstanced returns OK"))
                {
                    return T3D_ERR_FAIL;
                }
                const MetalDiagnostics afterSkip = getMetalDiagnostics(ctx);
                if (!CheckCond(afterSkip.skippedScissorDraws == beforeSkip.skippedScissorDraws + 4,
                        "empty scissor skippedScissorDraws += 4")
                    || !CheckCond(afterSkip.drawCalls == beforeSkip.drawCalls,
                        "empty scissor does not increment native drawCalls"))
                {
                    return T3D_ERR_FAIL;
                }
                ctx->endPass();

                // 4c. 从空裁剪恢复有效区域 [16,48)x[16,48) 画白，再关闭 ScissorEnable 恢复全目标画蓝
                // 先在 mRTScissorRecover 上：清紫 -> 有效区域 [16,48) 画白 -> （读回前先在另一区域？用两个目标或检查关闭后）
                // 我们在 mRTScissorEmpty 上验证空交集未绘制；在 mRTScissorRecover 上验证：空交集 -> 有效区域 [16,48) 画白 -> 下一步测关闭 ScissorEnable
                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTScissorRecover)), "bind RTScissorRecover")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.5f, 0.0f, 0.5f, 1.0f))), "clear RTScissorRecover purple"))
                {
                    return T3D_ERR_FAIL;
                }
                bindBasicPipeline(ctx, mVBFullWhite, mRSScissor, mDSOff, mBlendDefault);
                // 先设空交集
                ctx->setScissorRect(-20, -20, 10, 10);
                if (!CheckCond(ctx->render(3, 0) == T3D_OK, "negative empty scissor skipped"))
                    return T3D_ERR_FAIL;
                // 再恢复有效区域 [16, 48)x[16, 48) 画红
                bindBasicPipeline(ctx, mVBFullRed, mRSScissor, mDSOff, mBlendDefault);
                ctx->setScissorRect(16, 16, 32, 32);
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "recover valid scissor region draw red"))
                    return T3D_ERR_FAIL;
                // 接着把裁剪区缩小到 [0,4)x[0,4)，但禁用 ScissorEnable，画左半屏绿？不对，我们需要同时证明“先前红只落在 [16,48)”和“禁用 ScissorEnable 覆盖全目标”：
                // 利用右半边像素 (56, 32) 和左半边 (8, 32)！
                // 保持 scissor=(16,16,32,32)，禁用 ScissorEnable，仅画左半屏蓝色（x in [0,32)）：
                // 若 ScissorEnable=false 正确恢复全目标，则 (4, 4) 变蓝、(24, 32) 变蓝、(40, 32) 保持先前有效裁剪画出的红、(60, 32) 保持清屏紫！
                bindBasicPipeline(ctx, mVBLeftRedZ025, mRSNoScissor, mDSOff, mBlendDefault);
                // 注意：mVBLeftRedZ025 是红色，为了和中心区分，我们把先前 [16,48) 画成绿色，禁用后左半屏画红色！
                ctx->clearColor(ColorRGBA(0.5f, 0.0f, 0.5f, 1.0f));
                bindBasicPipeline(ctx, mVBFullGreenZ05, mRSScissor, mDSOff, mBlendDefault);
                ctx->setScissorRect(16, 16, 32, 32);
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "valid scissor [16,48) draw green"))
                    return T3D_ERR_FAIL;
                // 现在不修改 scissor rect，仅切到 mRSNoScissor (ScissorEnable=false)，画左半屏红！
                ctx->setRasterizerState(mRSNoScissor);
                {
                    VertexBuffers vbs = { mVBLeftRedZ025 };
                    VertexStrides strides = { sizeof(VertexPC) };
                    VertexOffsets offsets = { 0 };
                    ctx->setVertexBuffers(0, vbs, strides, offsets);
                }
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "ScissorEnable=false restores full target"))
                    return T3D_ERR_FAIL;
                ctx->endPass();

                // =============================================================
                // 5. reset() 保留 blendConstant 并在新 encoder 上重发
                // =============================================================
                ctx->setBlendConstant(ColorRGBA(0.25f, 0.50f, 0.75f, 1.0f));
                if (!CheckCond(T3D_SUCCEEDED(ctx->reset()), "reset() preserving blendConstant"))
                    return T3D_ERR_FAIL;

                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mRTResetBlend)), "bind RTResetBlend")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f))), "clear RTResetBlend black"))
                {
                    return T3D_ERR_FAIL;
                }
                // 注意：此处刻意不重新调用 setBlendConstant()，验证 reset() 保留并在新 encoder 上重发
                bindBasicPipeline(ctx, mVBFullWhite, mRSNoScissor, mDSOff, mBlendConstFactor);
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "draw white with preserved blendConstant")
                    || !CheckCond(T3D_SUCCEEDED(ctx->endPass()), "endPass RTResetBlend"))
                {
                    return T3D_ERR_FAIL;
                }

                // =============================================================
                // 6. 窗口隐式 Depth32Float_Stencil8 模板测试与跨 Pass 保留（present 前采样）
                // =============================================================
                mFrame2WindowCapture = DrawableSampleCapture{};
                setMetalPrePresentCallback(ctx, &PrePresentCaptureCallback, &mFrame2WindowCapture);

                if (!CheckCond(T3D_SUCCEEDED(ctx->setRenderTarget(mWindowRT)), "bind window RT for implicit stencil test")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f))), "clear window black")
                    || !CheckCond(T3D_SUCCEEDED(ctx->clearDepthStencil(1.0f, 0)), "clear window implicit depth+stencil"))
                {
                    return T3D_ERR_FAIL;
                }
                // Pass 1：左半区写入 stencil=7（不写颜色）
                bindBasicPipeline(ctx, mVBLeftRedZ025, mRSNoScissor, mDSWinWriteStencil7, mBlendNoColor);
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "window Pass 1 write stencil=7 on left")
                    || !CheckCond(T3D_SUCCEEDED(ctx->endPass()), "window Pass 1 endPass"))
                {
                    return T3D_ERR_FAIL;
                }
                // Pass 2：跨 Pass 读取 stencil==7，全屏画青色 -> 左半区青色、右半区黑色
                bindBasicPipeline(ctx, mVBFullCyan, mRSNoScissor, mDSWinTestStencil7, mBlendDefault);
                if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "window Pass 2 draw cyan where stencil==7")
                    || !CheckCond(T3D_SUCCEEDED(ctx->endPass()), "window Pass 2 endPass"))
                {
                    return T3D_ERR_FAIL;
                }

                return T3D_OK;
            }

            TResult verifyFrame2FullClearScissorReset(RHIContext *ctx)
            {
                setMetalPrePresentCallback(ctx, nullptr, nullptr);
                if (!CheckCond(T3D_SUCCEEDED(waitForMetalFramesIdle(ctx, 5000)), "F2: wait idle"))
                    return T3D_ERR_FAIL;

                std::vector<uint8_t> px;

                // 1. 离屏无 Draw 清屏校验
                if (!CheckCond(ReadbackRGBA8(ctx, mRTATex, px), "readback RTA")
                    || !CheckPixelNear(px, kRTSize, 32, 32, 255, 0, 0, 255, 1, "RTA clear red"))
                    return T3D_ERR_FAIL;

                if (!CheckCond(ReadbackRGBA8(ctx, mRTBTex, px), "readback RTB")
                    || !CheckPixelNear(px, kRTSize, 32, 32, 0, 255, 0, 255, 1, "RTB clear green"))
                    return T3D_ERR_FAIL;

                if (!CheckCond(ReadbackRGBA8(ctx, mRTCTex, px), "readback RTC")
                    || !CheckPixelNear(px, kRTSize, 32, 32, 0, 0, 255, 255, 1, "RTC clear blue before reset"))
                    return T3D_ERR_FAIL;

                if (!CheckCond(ReadbackRGBA8(ctx, mRTDTex, px), "readback RTD")
                    || !CheckPixelNear(px, kRTSize, 32, 32, 255, 255, 0, 255, 1, "RTD overwritten yellow"))
                    return T3D_ERR_FAIL;

                if (!CheckCond(ReadbackRGBA8(ctx, mRTMrt0Tex, px), "readback MRT[0]")
                    || !CheckPixelNear(px, kRTSize, 32, 32, 255, 0, 0, 255, 1, "MRT[0] clear red"))
                    return T3D_ERR_FAIL;

                if (!CheckCond(ReadbackRGBA8(ctx, mRTMrt1Tex, px), "readback MRT[1]")
                    || !CheckPixelNear(px, kRTSize, 32, 32, 0, 255, 0, 255, 1, "MRT[1] clear green"))
                    return T3D_ERR_FAIL;

                if (!CheckCond(ReadbackRGBA8(ctx, mRTMrtArr0Tex, px), "readback MRTArr[0]")
                    || !CheckPixelNear(px, kRTSize, 32, 32, 128, 0, 255, 255, 2, "MRTArr[0] clear purple"))
                    return T3D_ERR_FAIL;

                if (!CheckCond(ReadbackRGBA8(ctx, mRTMrtArr1Tex, px), "readback MRTArr[1]")
                    || !CheckPixelNear(px, kRTSize, 32, 32, 255, 128, 0, 255, 2, "MRTArr[1] clear orange"))
                    return T3D_ERR_FAIL;

                // 2. 无目标不排队校验（保持预清绿色）
                if (!CheckCond(ReadbackRGBA8(ctx, mRTNoQueueTex, px), "readback RTNoQueue")
                    || !CheckPixelNear(px, kRTSize, 32, 32, 0, 255, 0, 255, 1, "RTNoQueue unaffected by no-RT clear"))
                    return T3D_ERR_FAIL;

                // 3. 离屏跨 Pass 深度与模板保留校验
                if (!CheckCond(ReadbackRGBA8(ctx, mRTDSColorTex, px), "readback RTDepthStencil")
                    || !CheckPixelNear(px, kRTSize, 16, 32, 0, 0, 255, 255, 2, "DS left preserved stencil=5 -> blue")
                    || !CheckPixelNear(px, kRTSize, 48, 32, 0, 255, 0, 255, 2, "DS right depth passed & stencil!=5 -> green"))
                    return T3D_ERR_FAIL;

                // 4. 裁剪矩形校验
                if (!CheckCond(ReadbackRGBA8(ctx, mRTScissorTex, px), "readback RTScissor")
                    || !CheckPixelNear(px, kRTSize, 0, 32, 255, 0, 0, 255, 1, "scissor neg x=0 red")
                    || !CheckPixelNear(px, kRTSize, 1, 32, 255, 0, 0, 255, 1, "scissor neg x=1 red")
                    || !CheckPixelNear(px, kRTSize, 2, 32, 0, 0, 0, 255, 1, "scissor neg x=2 black")
                    || !CheckPixelNear(px, kRTSize, 59, 32, 0, 0, 0, 255, 1, "scissor max x=59 black")
                    || !CheckPixelNear(px, kRTSize, 60, 32, 0, 255, 0, 255, 1, "scissor max x=60 green")
                    || !CheckPixelNear(px, kRTSize, 63, 32, 0, 255, 0, 255, 1, "scissor max x=63 green"))
                    return T3D_ERR_FAIL;

                if (!CheckCond(ReadbackRGBA8(ctx, mRTScissorEmptyTex, px), "readback RTScissorEmpty")
                    || !CheckPixelNear(px, kRTSize, 32, 32, 128, 0, 128, 255, 2, "empty scissor kept full-target purple clear"))
                    return T3D_ERR_FAIL;

                if (!CheckCond(ReadbackRGBA8(ctx, mRTScissorRecoverTex, px), "readback RTScissorRecover")
                    || !CheckPixelNear(px, kRTSize, 4, 4, 255, 0, 0, 255, 2, "ScissorEnable=false left-corner red")
                    || !CheckPixelNear(px, kRTSize, 24, 32, 255, 0, 0, 255, 2, "ScissorEnable=false inner-left red")
                    || !CheckPixelNear(px, kRTSize, 40, 32, 0, 255, 0, 255, 2, "valid scissor [16,48) inner-right green")
                    || !CheckPixelNear(px, kRTSize, 60, 32, 128, 0, 128, 255, 2, "outside scissor right kept purple"))
                    return T3D_ERR_FAIL;

                // 5. reset() 保留 blendConstant 校验
                if (!CheckCond(ReadbackRGBA8(ctx, mRTResetBlendTex, px), "readback RTResetBlend")
                    || !CheckPixelNear(px, kRTSize, 32, 32, 64, 128, 191, 255, 2, "reset preserved blendConstant"))
                    return T3D_ERR_FAIL;

                // 6. 窗口隐式 Depth32Float_Stencil8 模板测试校验
                if (!CheckCond(mFrame2WindowCapture.captured, "F2: window stencil sample captured"))
                    return T3D_ERR_FAIL;
                uint8_t winLeft[4] {}, winRight[4] {};
                mFrame2WindowCapture.decodePixel(0, winLeft);
                mFrame2WindowCapture.decodePixel(1, winRight);
                if (!CheckRGBAValue(winLeft, 0, 255, 255, 255, 2, "window implicit Depth32Float_Stencil8 left cyan")
                    || !CheckRGBAValue(winRight, 0, 0, 0, 255, 2, "window implicit Depth32Float_Stencil8 right black"))
                    return T3D_ERR_FAIL;

                const MetalDiagnostics diag = getMetalDiagnostics(ctx);
                printf("[clear-switch] diagnostics: clearPasses=%llu clearOnly=%llu skippedScissor=%llu draws=%llu availSlots=%u\n",
                    (unsigned long long)diag.clearPasses,
                    (unsigned long long)diag.clearOnlyPasses,
                    (unsigned long long)diag.skippedScissorDraws,
                    (unsigned long long)diag.drawCalls,
                    diag.availableFrameSlots);
                fflush(stdout);

                return CheckCond(diag.availableFrameSlots == kMetalMaxFramesInFlight
                        && diag.frameTicketAcquires == diag.frameTicketReleases,
                    "frame sync slots balanced after clear-switch") ? T3D_OK : T3D_ERR_FAIL;
            }

            bool runInvalidPixelFormatChecks(RHIContext *ctx)
            {
                const PixelFormat kBadFormat = static_cast<PixelFormat>(0x7FFFFFFF);

                PixelBuffer1DDesc d1 {};
                d1.width = 16;
                d1.mipmaps = 1;
                d1.arraySize = 1;
                d1.format = kBadFormat;
                PixelBuffer1DPtr pb1 = PixelBuffer1D::create(&d1, MemoryType::kVRAM, Usage::kStatic, kCPUNone);

                PixelBuffer2DDesc d2 {};
                d2.width = 16;
                d2.height = 16;
                d2.mipmaps = 1;
                d2.arraySize = 1;
                d2.format = kBadFormat;
                PixelBuffer2DPtr pb2 = PixelBuffer2D::create(&d2, MemoryType::kVRAM, Usage::kStatic, kCPUNone, false);
                PixelBuffer2DPtr pbRT = PixelBuffer2D::create(&d2, MemoryType::kVRAM, Usage::kStatic, kCPUNone, true);

                PixelBuffer3DDesc d3 {};
                d3.width = 8;
                d3.height = 8;
                d3.depth = 8;
                d3.mipmaps = 1;
                d3.format = kBadFormat;
                PixelBuffer3DPtr pb3 = PixelBuffer3D::create(&d3, MemoryType::kVRAM, Usage::kStatic, kCPUNone);

                PixelBuffer2DDesc dCube {};
                dCube.width = 16;
                dCube.height = 16;
                dCube.mipmaps = 1;
                dCube.arraySize = 6;
                dCube.cubemap = true;
                dCube.format = kBadFormat;
                PixelBufferCubemapPtr pbCube = PixelBufferCubemap::create(
                    &dCube, MemoryType::kVRAM, Usage::kStatic, kCPUNone);

                return CheckCond(ctx->createRenderTexture(pbRT) == nullptr, "createRenderTexture rejects invalid format")
                    && CheckCond(ctx->createPixelBuffer1D(pb1) == nullptr, "createPixelBuffer1D rejects invalid format")
                    && CheckCond(ctx->createPixelBuffer2D(pb2) == nullptr, "createPixelBuffer2D rejects invalid format")
                    && CheckCond(ctx->createPixelBuffer3D(pb3) == nullptr, "createPixelBuffer3D rejects invalid format")
                    && CheckCond(ctx->createPixelBufferCubemap(pbCube) == nullptr, "createPixelBufferCubemap rejects invalid format");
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

            VertexBufferPtr makeFullTriVB(float z, float r, float g, float b, float a)
            {
                const VertexPC verts[3] = {
                    { -1.0f, -1.0f, z, r, g, b, a },
                    {  3.0f, -1.0f, z, r, g, b, a },
                    { -1.0f,  3.0f, z, r, g, b, a },
                };
                Buffer buf = makeOwnedBuffer(verts, sizeof(verts));
                return T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                    sizeof(VertexPC), 3, buf, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
            }

            VertexBufferPtr makeLeftHalfTriVB(float z, float r, float g, float b, float a)
            {
                const VertexPC verts[3] = {
                    { -1.0f, -1.0f, z, r, g, b, a },
                    {  0.0f, -1.0f, z, r, g, b, a },
                    {  0.0f,  1.0f, z, r, g, b, a },
                };
                // 6 顶点用两三角形或单个覆盖左半区的矩形三角形？
                // 用大直角三角形覆盖整个左半区 [-1, 0] x [-1, 1]：
                // (-1, -1), (0, -1), (-1, 3) 覆盖 y<=1 处 x<=0 吗？不对！在 y=1 时斜边 x=-0.5！
                // 所以改为 6 顶点的精确矩形或直接用两个三角形，或者取大一点的直角三角形覆盖 [-1,0]x[-1,1]？
                // 最简单：(-1,-1), (0,-1), (0,1) + (-1,-1), (0,1), (-1,1) -> 6 顶点！但我们上面调 render(3,0)。
                // 更好的单三角形：(-3, -1), (0, -1), (0, 3)！检查边界：
                // x <= 0（右边是竖直线 x=0！），y >= -1（底边是 y=-1），斜边连接 (-3,-1) 和 (0,3) -> 在 x=-1 时 y = -1 + (4/3)*2 = +1.67 > 1！
                // 所以单三角形 (-3,-1), (0,-1), (0,3) 精确覆盖整个左半区 [-1, 0] x [-1, 1]，且右半区 (x > 0) 为 0！
                const VertexPC leftExact[3] = {
                    { -3.0f, -1.0f, z, r, g, b, a },
                    {  0.0f, -1.0f, z, r, g, b, a },
                    {  0.0f,  3.0f, z, r, g, b, a },
                };
                (void)verts;
                Buffer buf = makeOwnedBuffer(leftExact, sizeof(leftExact));
                return T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                    sizeof(VertexPC), 3, buf, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
            }

            uint32_t             mStage {0};
            DrawableSampleCapture mFrame1Capture {};
            DrawableSampleCapture mFrame2WindowCapture {};

            RenderTargetPtr      mWindowRT;

            RenderTexturePtr     mRTATex;
            RenderTexturePtr     mRTBTex;
            RenderTexturePtr     mRTCTex;
            RenderTexturePtr     mRTDTex;
            RenderTexturePtr     mRTMrt0Tex;
            RenderTexturePtr     mRTMrt1Tex;
            RenderTexturePtr     mRTMrtArr0Tex;
            RenderTexturePtr     mRTMrtArr1Tex;
            RenderTexturePtr     mRTDSColorTex;
            RenderTexturePtr     mRTDSDepthTex;
            RenderTexturePtr     mRTScissorTex;
            RenderTexturePtr     mRTScissorEmptyTex;
            RenderTexturePtr     mRTScissorRecoverTex;
            RenderTexturePtr     mRTResetBlendTex;
            RenderTexturePtr     mRTNoQueueTex;

            RenderTargetPtr      mRTA;
            RenderTargetPtr      mRTB;
            RenderTargetPtr      mRTC;
            RenderTargetPtr      mRTD;
            RenderTargetPtr      mRTMrt;
            RenderTargetPtr      mRTMrtArr;
            RenderTargetPtr      mRTDepthStencil;
            RenderTargetPtr      mRTScissor;
            RenderTargetPtr      mRTScissorEmpty;
            RenderTargetPtr      mRTScissorRecover;
            RenderTargetPtr      mRTResetBlend;
            RenderTargetPtr      mRTNoQueue;

            ShaderVariantPtr     mVS;
            ShaderVariantPtr     mPS;
            VertexDeclarationPtr mVD;

            VertexBufferPtr      mVBFullRed;
            VertexBufferPtr      mVBFullGreenZ05;
            VertexBufferPtr      mVBFullBlue;
            VertexBufferPtr      mVBFullCyan;
            VertexBufferPtr      mVBFullWhite;
            VertexBufferPtr      mVBLeftRedZ025;
            IndexBufferPtr       mIBTri;

            RasterizerStatePtr   mRSNoScissor;
            RasterizerStatePtr   mRSScissor;
            BlendStatePtr        mBlendDefault;
            BlendStatePtr        mBlendNoColor;
            BlendStatePtr        mBlendConstFactor;
            DepthStencilStatePtr mDSOff;
            DepthStencilStatePtr mDSWriteDepthStencil5;
            DepthStencilStatePtr mDSTestDepthLess;
            DepthStencilStatePtr mDSTestStencil5;
            DepthStencilStatePtr mDSWinWriteStencil7;
            DepthStencilStatePtr mDSWinTestStencil7;
        };
    }

    std::unique_ptr<IMetalProbeCase> createClearSwitchProbeCase()
    {
        return std::make_unique<CaseClearSwitch>();
    }
}
