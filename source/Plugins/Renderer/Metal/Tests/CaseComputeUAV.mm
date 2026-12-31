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

#if !__has_feature(objc_arc)
#error "CaseComputeUAV.mm must be compiled with ARC (-fobjc-arc)"
#endif

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        bool CheckCond(bool cond, const char *msg)
        {
            if (!cond)
            {
                fprintf(stderr, "[compute-uav FAIL] %s\n", msg);
                return false;
            }
            printf("[compute-uav OK]   %s\n", msg);
            return true;
        }

        Buffer MakeBytes(const void *data, size_t size)
        {
            Buffer buf;
            buf.DataSize = size;
            buf.Data = T3D_POD_NEW_ARRAY(uint8_t, size);
            if (data != nullptr)
            {
                memcpy(buf.Data, data, size);
            }
            else
            {
                memset(buf.Data, 0, size);
            }
            return buf;
        }

        ShaderVariantPtr MakeCS(const char *src, uint32_t gx, uint32_t gy, uint32_t gz)
        {
            ShaderKeyword kw;
            kw.addKeyword("");
            kw.generate();
            ShaderVariantPtr v = ShaderVariant::create(std::move(kw), src, strlen(src));
            v->setShaderStage(SHADER_STAGE::kCompute);
            v->setLanguage(SHADER_LANGUAGE::kMSL);
            v->setThreadGroupSize(gx, gy, gz);
            return v;
        }

        ShaderVariantPtr MakeVS(const char *src)
        {
            ShaderKeyword kw;
            kw.addKeyword("");
            kw.generate();
            ShaderVariantPtr v = ShaderVariant::create(std::move(kw), src, strlen(src));
            v->setShaderStage(SHADER_STAGE::kVertex);
            v->setLanguage(SHADER_LANGUAGE::kMSL);
            return v;
        }

        ShaderVariantPtr MakePS(const char *src)
        {
            ShaderKeyword kw;
            kw.addKeyword("");
            kw.generate();
            ShaderVariantPtr v = ShaderVariant::create(std::move(kw), src, strlen(src));
            v->setShaderStage(SHADER_STAGE::kPixel);
            v->setLanguage(SHADER_LANGUAGE::kMSL);
            return v;
        }

        const char *kCopyCS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "kernel void main0(device const uint *t0 [[buffer(0)]], device uint *u0 [[buffer(1)]],\n"
            "    uint id [[thread_position_in_grid]])\n"
            "{\n"
            "    u0[id] = t0[id] + 1u;\n"
            "}\n";

        const char *kRawCS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "kernel void main0(device const uint *t0 [[buffer(0)]], device uint *u0 [[buffer(1)]],\n"
            "    uint id [[thread_position_in_grid]])\n"
            "{\n"
            "    u0[id] = t0[id] ^ 0xA5A5A5A5u;\n"
            "}\n";

        const char *kTypedCS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "kernel void main0(device const float *t0 [[buffer(0)]], device float *u0 [[buffer(1)]],\n"
            "    uint id [[thread_position_in_grid]])\n"
            "{\n"
            "    u0[id] = t0[id] * 2.0f;\n"
            "}\n";

        const char *kTexUAVCS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "kernel void main0(texture2d<uint, access::write> u0 [[texture(0)]],\n"
            "    uint2 gid [[thread_position_in_grid]])\n"
            "{\n"
            "    if (gid.x < u0.get_width() && gid.y < u0.get_height())\n"
            "        u0.write(gid.x + 3u + (gid.y + 5u) * 16u, gid);\n"
            "}\n";

        const char *kAppendCS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "kernel void main0(device uint *u0 [[buffer(0)]], device atomic_uint *u0_counter [[buffer(1)]],\n"
            "    uint id [[thread_position_in_grid]])\n"
            "{\n"
            "    uint slot = atomic_fetch_add_explicit(u0_counter, 1u, memory_order_relaxed);\n"
            "    u0[slot] = 100u + id;\n"
            "}\n";

        const char *kBarrierCS =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "kernel void main0(device uint *u0 [[buffer(0)]], uint id [[thread_position_in_grid]])\n"
            "{\n"
            "    u0[id] = u0[id] + 10u;\n"
            "}\n";

        const char *kVSSRV =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct VSOut { float4 pos [[position]]; float4 color; };\n"
            "vertex VSOut main0(device const float4 *t0 [[buffer(0)]], uint vid [[vertex_id]])\n"
            "{\n"
            "    const float2 p[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };\n"
            "    VSOut o; o.pos = float4(p[vid], 0.0, 1.0); o.color = t0[0]; return o;\n"
            "}\n";

        const char *kPSSRV =
            "#include <metal_stdlib>\n"
            "using namespace metal;\n"
            "struct VSOut { float4 pos [[position]]; float4 color; };\n"
            "fragment float4 main0(VSOut in [[stage_in]], device const float4 *t0 [[buffer(0)]])\n"
            "{\n"
            "    return in.color + t0[0] * 0.0;\n"
            "}\n";

        class ComputeUAVProbeCase : public IMetalProbeCase
        {
        public:
            const char *getName() const override { return "compute-uav"; }
            double getTimeoutSeconds() const override { return 45.0; }
            bool isComplete() const override { return mStage >= 2; }

            TResult setup(RHIContext *ctx) override
            {
                resetMetalDiagnostics(ctx);
                const RHICapabilities &caps = ctx->getCapabilities();
                printf("[compute-uav] compute=%d sb=%d uav=%d append=%d indirect=%d clear=%d\n",
                    caps.supportsCompute ? 1 : 0, caps.supportsStructuredBuffer ? 1 : 0,
                    caps.supportsUnorderedAccess ? 1 : 0, caps.supportsAppendConsumeBuffer ? 1 : 0,
                    caps.supportsIndirectDispatch ? 1 : 0, caps.supportsUnorderedAccessClear ? 1 : 0);
                printf("[compute-uav] slots uav=%u image=%u counter=%u group=%u,%u,%u shared=%u dispatch=%u\n",
                    caps.maxUnorderedAccessSlots, caps.maxImageUnorderedAccessSlots,
                    caps.maxCounterUnorderedAccessSlots,
                    caps.maxComputeGroupSize[0], caps.maxComputeGroupSize[1], caps.maxComputeGroupSize[2],
                    caps.maxComputeSharedMemory, caps.maxDispatchGroupCount[0]);

                if (!CheckCond(caps.supportsCompute && caps.supportsStructuredBuffer && caps.supportsUnorderedAccess
                        && caps.supportsAppendConsumeBuffer && caps.supportsIndirectDispatch
                        && caps.supportsUnorderedAccessClear && caps.supportsReadback,
                    "required compute/UAV/readback capabilities"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond(caps.maxUnorderedAccessSlots > 0 && caps.maxImageUnorderedAccessSlots > 0
                        && caps.maxCounterUnorderedAccessSlots > 0
                        && caps.maxComputeGroupSize[0] > 0 && caps.maxDispatchGroupCount[0] > 0,
                    "slot and dispatch limits are non-zero"))
                {
                    return T3D_ERR_FAIL;
                }
                if (!CheckCond((caps.getFormatSupport(PixelFormat::E_PF_R32_UINT) & kFormatSupportUnorderedAccess) != 0
                        && (caps.getFormatSupport(PixelFormat::E_PF_R32_FLOAT) & kFormatSupportTypedBuffer) != 0
                        && (caps.getFormatSupport(PixelFormat::E_PF_R8G8B8A8) & kFormatSupportUnorderedAccess) != 0,
                    "UAV/typed format bits"))
                {
                    return T3D_ERR_FAIL;
                }

                mCopyCS = MakeCS(kCopyCS, 8, 1, 1);
                mRawCS = MakeCS(kRawCS, 8, 1, 1);
                mTypedCS = MakeCS(kTypedCS, 8, 1, 1);
                mTexCS = MakeCS(kTexUAVCS, 8, 8, 1);
                mAppendCS = MakeCS(kAppendCS, 8, 1, 1);
                mBarrierCS = MakeCS(kBarrierCS, 8, 1, 1);
                mVS = MakeVS(kVSSRV);
                mPS = MakePS(kPSSRV);
                if (!CheckCond(T3D_SUCCEEDED(mCopyCS->reflect()) && T3D_SUCCEEDED(mCopyCS->compile())
                        && T3D_SUCCEEDED(mRawCS->reflect()) && T3D_SUCCEEDED(mRawCS->compile())
                        && T3D_SUCCEEDED(mTypedCS->reflect()) && T3D_SUCCEEDED(mTypedCS->compile())
                        && T3D_SUCCEEDED(mTexCS->reflect()) && T3D_SUCCEEDED(mTexCS->compile())
                        && T3D_SUCCEEDED(mAppendCS->reflect()) && T3D_SUCCEEDED(mAppendCS->compile())
                        && T3D_SUCCEEDED(mBarrierCS->reflect()) && T3D_SUCCEEDED(mBarrierCS->compile())
                        && T3D_SUCCEEDED(mVS->reflect()) && T3D_SUCCEEDED(mVS->compile())
                        && T3D_SUCCEEDED(mPS->reflect()) && T3D_SUCCEEDED(mPS->compile()),
                    "compile handwritten MSL kernels and VS/PS SRV shaders"))
                {
                    return T3D_ERR_FAIL;
                }

                uint32_t gx = 0, gy = 0, gz = 0;
                mCopyCS->getThreadGroupSize(gx, gy, gz);
                if (!CheckCond(gx == 8 && gy == 1 && gz == 1 && mCopyCS->getRHIShader() != nullptr,
                    "compute PSO created with explicit thread group size"))
                {
                    return T3D_ERR_FAIL;
                }

                std::vector<uint32_t> init(16);
                for (uint32_t i = 0; i < 16; ++i) init[i] = i + 1;
                StructuredBufferDesc sb {};
                sb.kind = StructuredBufferKind::kStructured;
                sb.elementSize = 4;
                sb.elementCount = 16;
                sb.buffer = MakeBytes(init.data(), init.size() * 4);
                mSrcSB = T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(sb, MemoryType::kVRAM, Usage::kStatic,
                    kCPURead | kCPUWrite, kGPUShaderResource);
                sb.buffer = MakeBytes(nullptr, 64);
                mDstSB = T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(sb, MemoryType::kVRAM, Usage::kStatic,
                    kCPURead | kCPUWrite, kGPUShaderResource | kGPUUnorderedAccess);

                StructuredBufferDesc raw {};
                raw.kind = StructuredBufferKind::kByteAddress;
                raw.elementCount = 16;
                raw.buffer = MakeBytes(init.data(), 64);
                mRawSrc = T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(raw, MemoryType::kVRAM, Usage::kStatic,
                    kCPURead, kGPUShaderResource);
                raw.buffer = MakeBytes(nullptr, 64);
                mRawDst = T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(raw, MemoryType::kVRAM, Usage::kStatic,
                    kCPURead, kGPUUnorderedAccess);

                std::vector<float> finit(16, 1.5f);
                StructuredBufferDesc typed {};
                typed.kind = StructuredBufferKind::kTyped;
                typed.format = PixelFormat::E_PF_R32_FLOAT;
                typed.elementSize = 4;
                typed.elementCount = 16;
                typed.buffer = MakeBytes(finit.data(), 64);
                mTypedSrc = T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(typed, MemoryType::kVRAM, Usage::kStatic,
                    kCPURead, kGPUShaderResource);
                typed.buffer = MakeBytes(nullptr, 64);
                mTypedDst = T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(typed, MemoryType::kVRAM, Usage::kStatic,
                    kCPURead, kGPUUnorderedAccess);

                StructuredBufferDesc append {};
                append.kind = StructuredBufferKind::kStructured;
                append.elementSize = 4;
                append.elementCount = 16;
                append.isAppendConsume = true;
                append.buffer = MakeBytes(nullptr, 64);
                mAppendSB = T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(append, MemoryType::kVRAM, Usage::kStatic,
                    kCPURead, kGPUShaderResource | kGPUUnorderedAccess);

                StructuredBufferDesc counter {};
                counter.kind = StructuredBufferKind::kStructured;
                counter.elementSize = 4;
                counter.elementCount = 8;
                counter.hasCounter = true;
                counter.buffer = MakeBytes(nullptr, 32);
                mCounterSB = T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(counter, MemoryType::kVRAM, Usage::kStatic,
                    kCPURead, kGPUUnorderedAccess);

                StructuredBufferDesc countDst {};
                countDst.kind = StructuredBufferKind::kByteAddress;
                countDst.elementCount = 8;
                uint32_t zeros[8] = {};
                countDst.buffer = MakeBytes(zeros, sizeof(zeros));
                mCountDst = T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(countDst, MemoryType::kVRAM, Usage::kStatic,
                    kCPURead | kCPUWrite, kGPUShaderResource);

                DispatchIndirectArgs args {2, 1, 1};
                uint32_t indirInit[4] = { args.threadGroupCountX, args.threadGroupCountY, args.threadGroupCountZ, 0 };
                StructuredBufferDesc indir {};
                indir.kind = StructuredBufferKind::kByteAddress;
                indir.elementCount = 4;
                indir.buffer = MakeBytes(indirInit, sizeof(indirInit));
                mIndirect = T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(indir, MemoryType::kVRAM, Usage::kStatic,
                    kCPUWrite, kGPUIndirectArgs);

                mTexUAVDesc = PixelBuffer2DDesc{};
                mTexUAVDesc.width = 8;
                mTexUAVDesc.height = 8;
                mTexUAVDesc.mipmaps = 2;
                mTexUAVDesc.arraySize = 1;
                mTexUAVDesc.format = PixelFormat::E_PF_R32_UINT;
                mTexUAVDesc.gpuAccess = kGPUUnorderedAccess | kGPUShaderResource;
                mTexUAV = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&mTexUAVDesc, MemoryType::kVRAM, Usage::kStatic,
                    kCPURead);

                float vsInit[4] = { 0.25f, 0.5f, 0.75f, 1.0f };
                StructuredBufferDesc vsb {};
                vsb.kind = StructuredBufferKind::kStructured;
                vsb.elementSize = 16;
                vsb.elementCount = 1;
                vsb.buffer = MakeBytes(vsInit, sizeof(vsInit));
                mVSSB = T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(vsb, MemoryType::kVRAM, Usage::kStatic,
                    kCPURead, kGPUShaderResource);

                mRT = T3D_TEXTURE_MGR.createRenderTexture("ComputeUAVRT", 16, 16,
                    PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true, kCPURead);
                mRTTarget = RenderTarget::create(mRT);

                RasterizerDesc rd {};
                rd.CullMode = CullingMode::kNone;
                mRaster = T3D_RENDER_STATE_MGR.loadRasterizerState(rd);
                DepthStencilDesc ds {};
                ds.DepthTestEnable = false;
                ds.DepthWriteEnable = false;
                mDepthState = T3D_RENDER_STATE_MGR.loadDepthStencilState(ds);
                BlendDesc bd {};
                mBlend = T3D_RENDER_STATE_MGR.loadBlendState(bd);

                if (!CheckCond(mSrcSB && mDstSB && mRawSrc && mRawDst && mTypedSrc && mTypedDst
                        && mAppendSB && mCounterSB && mCountDst && mIndirect && mTexUAV && mVSSB && mRT && mRTTarget
                        && mRaster && mDepthState && mBlend,
                    "create structured buffers, UAV texture and RT"))
                {
                    return T3D_ERR_FAIL;
                }
                mSrcSB->setDebugName("ComputeUAVSrc");
                return T3D_OK;
            }

            TResult record(RHIContext *ctx) override
            {
                if (mStage == 0)
                {
                    ShaderResourceBuffers srvs = { mSrcSB };
                    UnorderedAccessBuffers uavs = { mDstSB };
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setComputeShader(mCopyCS.get()))
                            && T3D_SUCCEEDED(ctx->setCSStructuredBuffers(0, srvs))
                            && T3D_SUCCEEDED(ctx->setCSUnorderedAccessBuffers(0, uavs))
                            && T3D_SUCCEEDED(ctx->dispatch(2, 1, 1)),
                        "CS structured SRV/UAV dispatch"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ctx->uavBarrier(uavs);
                    mHDst = mDstSB->map(0, 64);

                    srvs = { mRawSrc };
                    uavs = { mRawDst };
                    ctx->setComputeShader(mRawCS.get());
                    ctx->setCSStructuredBuffers(0, srvs);
                    ctx->setCSUnorderedAccessBuffers(0, uavs);
                    ctx->dispatchIndirect(mIndirect.get(), 0);
                    ctx->uavBarrier(uavs);
                    mHRaw = mRawDst->map(0, 64);

                    srvs = { mTypedSrc };
                    uavs = { mTypedDst };
                    ctx->setComputeShader(mTypedCS.get());
                    ctx->setCSStructuredBuffers(0, srvs);
                    ctx->setCSUnorderedAccessBuffers(0, uavs);
                    ctx->dispatch(2, 1, 1);
                    ctx->uavBarrier(uavs);
                    mHTyped = mTypedDst->map(0, 64);

                    UAVInitialCounts counts = { 0 };
                    uavs = { mAppendSB };
                    ctx->setComputeShader(mAppendCS.get());
                    ctx->setCSUnorderedAccessBuffers(0, uavs, counts);
                    ctx->dispatch(1, 1, 1);
                    UAVInitialCounts keep = { kKeepUAVCounter };
                    ctx->setCSUnorderedAccessBuffers(0, uavs, keep);
                    ctx->dispatch(1, 1, 1);
                    ctx->uavBarrier(uavs);
                    ctx->copyStructureCount(mCountDst.get(), 4, mAppendSB.get());
                    mHAppend = mAppendSB->map(0, 64);
                    mHCount = mCountDst->map(0, 32);

                    uavs = { mDstSB };
                    ctx->setComputeShader(mBarrierCS.get());
                    ctx->setCSUnorderedAccessBuffers(0, uavs);
                    ctx->dispatch(2, 1, 1);
                    ctx->uavBarrier(UnorderedAccessBuffers());
                    mHBarrier = mDstSB->map(0, 64);

                    TextureSubresources mip0 = { TextureSubresource::mip(0) };
                    uavs = { mTexUAV };
                    if (!CheckCond(T3D_SUCCEEDED(ctx->setComputeShader(mTexCS.get()))
                            && T3D_SUCCEEDED(ctx->setCSUnorderedAccessBuffers(0, uavs, UAVInitialCounts(), mip0))
                            && T3D_SUCCEEDED(ctx->dispatch(1, 1, 1)),
                        "CS texture UAV mip0 dispatch"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    ctx->uavBarrier(uavs);
                    ReadbackRegion region;
                    region.mipLevel = 0;
                    mHTex = ctx->map(mTexUAV.get(), region);

                    uint32_t clearU[4] = { 7, 7, 7, 7 };
                    ctx->clearUnorderedAccess(mRawDst.get(), clearU);
                    mHClear = mRawDst->map(0, 64);

                    ctx->setRenderTarget(mRTTarget.get());
                    ctx->setViewport(Viewport{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    ctx->setRasterizerState(mRaster);
                    ctx->setDepthStencilState(mDepthState);
                    ctx->setBlendState(mBlend);
                    ctx->setVertexShader(mVS.get());
                    ctx->setPixelShader(mPS.get());
                    ShaderResourceBuffers vsb = { mVSSB };
                    ctx->setVSStructuredBuffers(0, vsb);
                    ctx->setPSStructuredBuffers(0, vsb);
                    ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                    if (!CheckCond(T3D_SUCCEEDED(ctx->render(3, 0)), "VS/PS structured SRV draw"))
                    {
                        return T3D_ERR_FAIL;
                    }
                    mHRT = mRT->map(ReadbackRegion());
                    ctx->resetRenderTarget();

                    if (!CheckCond(ctx->dispatch(0, 1, 1) == T3D_ERR_INVALID_PARAM, "reject zero group count"))
                        return T3D_ERR_FAIL;
                    if (!CheckCond(ctx->setCSUnorderedAccessBuffers(capsMax(ctx), UnorderedAccessBuffers{ mDstSB })
                            == T3D_ERR_INVALID_PARAM, "reject UAV slot overflow"))
                        return T3D_ERR_FAIL;
                    if (!CheckCond(ctx->dispatchIndirect(mDstSB.get(), 0) == T3D_ERR_INVALID_PARAM,
                        "reject indirect args without kGPUIndirectArgs"))
                        return T3D_ERR_FAIL;
                    if (!CheckCond(ctx->copyStructureCount(mCountDst.get(), 1, mAppendSB.get())
                            == T3D_ERR_INVALID_PARAM, "reject unaligned structure count copy"))
                        return T3D_ERR_FAIL;
                    ShaderVariantPtr missing = MakeCS(kCopyCS, 0, 0, 0);
                    missing->compile();
                    ctx->setComputeShader(missing.get());
                    if (!CheckCond(ctx->dispatch(1, 1, 1) == T3D_ERR_INVALID_PARAM, "reject missing thread group metadata"))
                        return T3D_ERR_FAIL;

                    mStage = 1;
                    return T3D_OK;
                }
                return T3D_OK;
            }

            TResult verify(RHIContext *ctx) override
            {
                if (mStage != 1)
                {
                    return T3D_OK;
                }

                Buffer dst, raw, typed, append, count, barrier, tex, clear, rt;
                if (!CheckCond(T3D_SUCCEEDED(ctx->unmap(mHDst, dst)) && dst.DataSize == 64, "unmap structured UAV"))
                    return T3D_ERR_FAIL;
                const uint32_t *d = reinterpret_cast<const uint32_t *>(dst.Data);
                for (uint32_t i = 0; i < 16; ++i)
                {
                    if (d[i] != i + 2)
                    {
                        fprintf(stderr, "[compute-uav FAIL] structured copy mismatch at %u (%u)\n", i, d[i]);
                        dst.release();
                        return T3D_ERR_FAIL;
                    }
                }
                dst.release();

                if (!CheckCond(T3D_SUCCEEDED(ctx->unmap(mHRaw, raw)) && raw.DataSize == 64, "unmap raw UAV"))
                    return T3D_ERR_FAIL;
                const uint32_t *r = reinterpret_cast<const uint32_t *>(raw.Data);
                for (uint32_t i = 0; i < 16; ++i)
                {
                    if (r[i] != ((i + 1) ^ 0xA5A5A5A5u))
                    {
                        raw.release();
                        return T3D_ERR_FAIL;
                    }
                }
                raw.release();

                if (!CheckCond(T3D_SUCCEEDED(ctx->unmap(mHTyped, typed)) && typed.DataSize == 64, "unmap typed UAV"))
                    return T3D_ERR_FAIL;
                const float *tf = reinterpret_cast<const float *>(typed.Data);
                for (uint32_t i = 0; i < 16; ++i)
                {
                    if (tf[i] < 2.99f || tf[i] > 3.01f)
                    {
                        typed.release();
                        return T3D_ERR_FAIL;
                    }
                }
                typed.release();

                if (!CheckCond(T3D_SUCCEEDED(ctx->unmap(mHAppend, append)) && append.DataSize == 64, "unmap append UAV"))
                    return T3D_ERR_FAIL;
                std::vector<uint32_t> got(16);
                memcpy(got.data(), append.Data, 64);
                append.release();
                std::sort(got.begin(), got.begin() + 16);
                // 两次各 8 线程，值集合应为 100..107 与 100..107
                uint32_t seen[8] = {};
                for (uint32_t i = 0; i < 16; ++i)
                {
                    if (got[i] < 100 || got[i] > 107)
                    {
                        fprintf(stderr, "[compute-uav FAIL] append value %u\n", got[i]);
                        return T3D_ERR_FAIL;
                    }
                    seen[got[i] - 100]++;
                }
                for (uint32_t i = 0; i < 8; ++i)
                {
                    if (seen[i] != 2)
                    {
                        fprintf(stderr, "[compute-uav FAIL] append set count %u=%u\n", i, seen[i]);
                        return T3D_ERR_FAIL;
                    }
                }

                if (!CheckCond(T3D_SUCCEEDED(ctx->unmap(mHCount, count)) && count.DataSize == 32, "unmap structure count"))
                    return T3D_ERR_FAIL;
                const uint32_t *c = reinterpret_cast<const uint32_t *>(count.Data);
                const bool countOk = (c[0] == 0 && c[1] == 16 && c[2] == 0);
                count.release();
                if (!CheckCond(countOk, "copyStructureCount writes 4 bytes at offset 4"))
                    return T3D_ERR_FAIL;

                if (!CheckCond(T3D_SUCCEEDED(ctx->unmap(mHBarrier, barrier)) && barrier.DataSize == 64, "unmap barrier result"))
                    return T3D_ERR_FAIL;
                const uint32_t *b = reinterpret_cast<const uint32_t *>(barrier.Data);
                for (uint32_t i = 0; i < 16; ++i)
                {
                    if (b[i] != i + 12)
                    {
                        barrier.release();
                        return T3D_ERR_FAIL;
                    }
                }
                barrier.release();

                if (!CheckCond(T3D_SUCCEEDED(ctx->unmap(mHTex, tex)) && tex.DataSize >= 8 * 8 * 4, "unmap texture UAV mip0"))
                    return T3D_ERR_FAIL;
                const uint32_t *tp = reinterpret_cast<const uint32_t *>(tex.Data);
                const bool texOk = (tp[0] == 3u + 5u * 16u && tp[1] == 4u + 5u * 16u);
                if (!texOk)
                {
                    fprintf(stderr, "[compute-uav FAIL] texture UAV first pixels %u %u size=%zu\n",
                        tp[0], tp[1], tex.DataSize);
                }
                tex.release();
                if (!CheckCond(texOk, "texture UAV mip0 write"))
                    return T3D_ERR_FAIL;

                if (!CheckCond(T3D_SUCCEEDED(ctx->unmap(mHClear, clear)) && clear.DataSize == 64, "unmap cleared UAV"))
                    return T3D_ERR_FAIL;
                const uint32_t *cl = reinterpret_cast<const uint32_t *>(clear.Data);
                bool clearOk = true;
                for (uint32_t i = 0; i < 16; ++i) clearOk = clearOk && (cl[i] == 7);
                clear.release();
                if (!CheckCond(clearOk, "integer ClearUAV"))
                    return T3D_ERR_FAIL;

                if (!CheckCond(T3D_SUCCEEDED(ctx->unmap(mHRT, rt)) && rt.DataSize >= 16 * 16 * 4, "unmap VS/PS SRV RT"))
                    return T3D_ERR_FAIL;
                const uint8_t *px = rt.Data;
                const bool rtOk = (px[0] > 50 && px[1] > 110 && px[2] > 170);
                if (!rtOk)
                {
                    fprintf(stderr, "[compute-uav FAIL] VS/PS RT pixel %u %u %u %u size=%zu\n",
                        px[0], px[1], px[2], px[3], rt.DataSize);
                }
                rt.release();
                if (!CheckCond(rtOk, "VS/PS structured buffer SRV"))
                    return T3D_ERR_FAIL;

                const MetalDiagnostics diag = getMetalDiagnostics(ctx);
                printf("[compute-uav] dispatches=%llu indirect=%llu clears=%llu copies=%llu barriers=%llu\n",
                    static_cast<unsigned long long>(diag.computeDispatches),
                    static_cast<unsigned long long>(diag.computeIndirectDispatches),
                    static_cast<unsigned long long>(diag.uavClears),
                    static_cast<unsigned long long>(diag.structureCountCopies),
                    static_cast<unsigned long long>(diag.uavBarriers));
                if (!CheckCond(diag.computeDispatches > 0 && diag.computeIndirectDispatches > 0
                        && diag.uavClears > 0 && diag.structureCountCopies > 0 && diag.uavBarriers > 0,
                    "non-zero execution counters"))
                {
                    return T3D_ERR_FAIL;
                }

                mStage = 2;
                return T3D_OK;
            }

            void cleanup() override
            {
                mCopyCS = nullptr;
                mRawCS = nullptr;
                mTypedCS = nullptr;
                mTexCS = nullptr;
                mAppendCS = nullptr;
                mBarrierCS = nullptr;
                mVS = nullptr;
                mPS = nullptr;
                mSrcSB = nullptr;
                mDstSB = nullptr;
                mRawSrc = nullptr;
                mRawDst = nullptr;
                mTypedSrc = nullptr;
                mTypedDst = nullptr;
                mAppendSB = nullptr;
                mCounterSB = nullptr;
                mCountDst = nullptr;
                mIndirect = nullptr;
                mVSSB = nullptr;
                mTexUAV = nullptr;
                mRTTarget = nullptr;
                mRT = nullptr;
                mRaster = nullptr;
                mDepthState = nullptr;
                mBlend = nullptr;
            }

        private:
            static uint32_t capsMax(RHIContext *ctx)
            {
                return ctx->getCapabilities().maxUnorderedAccessSlots;
            }

            uint32_t mStage {0};
            ShaderVariantPtr mCopyCS, mRawCS, mTypedCS, mTexCS, mAppendCS, mBarrierCS, mVS, mPS;
            StructuredBufferPtr mSrcSB, mDstSB, mRawSrc, mRawDst, mTypedSrc, mTypedDst;
            StructuredBufferPtr mAppendSB, mCounterSB, mCountDst, mIndirect, mVSSB;
            PixelBuffer2DDesc mTexUAVDesc {};
            PixelBuffer2DPtr mTexUAV;
            RenderTexturePtr mRT;
            RenderTargetPtr mRTTarget;
            RasterizerStatePtr mRaster;
            DepthStencilStatePtr mDepthState;
            BlendStatePtr mBlend;
            ReadbackHandle mHDst, mHRaw, mHTyped, mHAppend, mHCount, mHBarrier, mHTex, mHClear, mHRT;
        };
    }

    std::unique_ptr<IMetalProbeCase> createComputeUAVProbeCase()
    {
        return std::make_unique<ComputeUAVProbeCase>();
    }
}
