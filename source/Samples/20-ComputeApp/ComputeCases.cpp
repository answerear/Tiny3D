/*******************************************************************************
 * MIT License
 *
 * Copyright (c) 2024 Answer Wong
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to furnish persons to whom the Software is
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

#include "ComputeCases.h"
#include "ComputeKernel.h"
#include "ComputeShaderSources.h"
#include "../Common/SampleApp.h"

#include <algorithm>
#include <cstring>
#include <cmath>
#include <cstddef>
#include <thread>


using namespace Tiny3D;


namespace
{
    bool isGLFamily()
    {
        const uint32_t bit = currentBackendBit();
        return (bit & (kBackendGL4 | kBackendGLES3)) != 0;
    }

    /// D3D11 与 GL4（scc 生成带 T3D_Buffer_* 块名，GL4Context::setupStorageBlockBindings 动态重排
    /// SSBO binding 并按 HLSL 原始 t#/u# 槽位查找）均直接传 HLSL u# 寄存器号；
    /// 仅 GLES3 因缺乏 glShaderStorageBlockBinding，在 ESSL 生成期已将 UAV SSBO 排在 SRV 之后。
    uint32_t uavSlot(uint32_t srvCount, uint32_t uRegister)
    {
        return (currentBackendBit() == kBackendGLES3) ? (srvCount + uRegister) : uRegister;
    }

    Buffer allocBytes(size_t bytes)
    {
        Buffer buf;
        buf.DataSize = bytes;
        buf.Data = T3D_POD_NEW_ARRAY(uint8_t, bytes);
        memset(buf.Data, 0, bytes);
        return buf;
    }

    /// kVRAM 纹理会接管传入的 Data 指针。调用方若还要自己 release，必须另交一份拷贝。
    Buffer cloneBytes(const Buffer &src)
    {
        Buffer buf;
        if (src.Data != nullptr && src.DataSize > 0)
        {
            buf.DataSize = src.DataSize;
            buf.Data = T3D_POD_NEW_ARRAY(uint8_t, buf.DataSize);
            std::memcpy(buf.Data, src.Data, buf.DataSize);
        }
        return buf;
    }

    StructuredBufferPtr loadSB(StructuredBufferKind kind, uint32_t elementSize, uint32_t count,
        uint32_t gpuAccess, uint32_t cpuAccess, const Buffer &init = Buffer(),
        PixelFormat format = PixelFormat::E_PF_UNKNOWN, bool hasCounter = false)
    {
        StructuredBufferDesc desc;
        desc.kind = kind;
        desc.elementSize = elementSize;
        desc.elementCount = count;
        desc.format = format;
        desc.hasCounter = hasCounter;
        desc.buffer = init;

        return T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(
            desc, MemoryType::kVRAM, Usage::kStatic, cpuAccess, gpuAccess);
    }

    TResult mapWhole(RenderBuffer *buf, ReadbackHandle &handle)
    {
        handle = buf->map(0, 0);
        return handle.isValid() ? T3D_OK : T3D_ERR_FAIL;
    }

    TResult unmapCheckSize(RenderBuffer *buf, ReadbackHandle &handle, Buffer &data, size_t expected)
    {
        TResult ret = buf->unmap(handle, data);
        handle = ReadbackHandle::invalid();
        if (T3D_FAILED(ret))
        {
            return ret;
        }
        if (data.Data == nullptr || data.DataSize < expected)
        {
            data.release();
            return T3D_ERR_FAIL;
        }
        return T3D_OK;
    }


    class CaseLinearWrite : public ComputeCase
    {
    public:
        static const uint32_t kElemCount = 1024;

        const char *getName() const override { return "K1 linear write"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedCompute | kNeedUnorderedAccess | kNeedStructuredBuffer | kNeedReadback;
        }
        uint32_t getBackendMask() const override { return kBackendAll; }

        TResult setup() override
        {
            mKernel = ComputeKernel::create("ComputeLinearWrite", linearWriteSource(), 64);
            if (mKernel == nullptr)
            {
                return T3D_ERR_FAIL;
            }
            mOutput = loadSB(StructuredBufferKind::kStructured, sizeof(uint32_t), kElemCount,
                kGPUUnorderedAccess | kGPUShaderResource, kCPURead);
            return mOutput != nullptr ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            TResult ret = ctx->setComputeShader(mKernel->getVariant());
            if (T3D_FAILED(ret)) return ret;

            UnorderedAccessBuffers uavs;
            uavs.push_back(mOutput);
            ret = ctx->setCSUnorderedAccessBuffers(uavSlot(0, 0), uavs);
            if (T3D_FAILED(ret)) return ret;

            ret = mKernel->dispatchThreads(kElemCount);
            if (T3D_FAILED(ret)) return ret;

            ctx->uavBarrier(uavs);
            ctx->setComputeShader(nullptr);
            return mapWhole(mOutput.get(), mHandle);
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapCheckSize(mOutput.get(), mHandle, data, sizeof(uint32_t) * kElemCount);
            if (T3D_FAILED(ret)) return ret;

            const uint32_t *out = reinterpret_cast<const uint32_t *>(data.Data);
            uint32_t mismatches = 0;
            uint32_t first = 0, got = 0;
            for (uint32_t i = 0; i < kElemCount; ++i)
            {
                if (out[i] != i * 2)
                {
                    if (mismatches == 0) { first = i; got = out[i]; }
                    ++mismatches;
                }
            }
            data.release();
            if (mismatches != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : %u mismatches, first [%u] got %u expected %u",
                    getName(), mismatches, first, got, first * 2);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        ComputeKernelPtr    mKernel;
        StructuredBufferPtr mOutput;
        ReadbackHandle      mHandle {};
    };


    class CaseSaxpy : public ComputeCase
    {
    public:
        static const uint32_t kElemCount = 1024;

        const char *getName() const override { return "K2 saxpy"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedCompute | kNeedUnorderedAccess | kNeedStructuredBuffer | kNeedReadback;
        }
        uint32_t getBackendMask() const override { return kBackendAll; }

        TResult setup() override
        {
            mKernel = ComputeKernel::create("ComputeSaxpy", saxpySource(), 64);
            if (mKernel == nullptr) return T3D_ERR_FAIL;

            Buffer init = allocBytes(sizeof(float) * 4 * kElemCount);
            float *f = reinterpret_cast<float *>(init.Data);
            for (uint32_t i = 0; i < kElemCount; ++i)
            {
                f[i * 4 + 0] = float(i);
                f[i * 4 + 1] = float(i) * 0.5f;
                f[i * 4 + 2] = 1.0f;
                f[i * 4 + 3] = 2.0f;
            }

            mInput = loadSB(StructuredBufferKind::kStructured, sizeof(float) * 4, kElemCount,
                kGPUShaderResource, kCPUNone, init);
            mOutput = loadSB(StructuredBufferKind::kStructured, sizeof(float) * 4, kElemCount,
                kGPUUnorderedAccess | kGPUShaderResource, kCPURead);
            // kVRAM 会接管 init.Data，这里只把指针摘掉以免 double-free
            init.Data = nullptr;
            init.DataSize = 0;

            struct Params { float scale[4]; float bias[4]; } params;
            params.scale[0] = 2.0f; params.scale[1] = 3.0f; params.scale[2] = 4.0f; params.scale[3] = 1.0f;
            params.bias[0] = 1.0f; params.bias[1] = -1.0f; params.bias[2] = 0.5f; params.bias[3] = 0.0f;

            Buffer cb = allocBytes(sizeof(params));
            memcpy(cb.Data, &params, sizeof(params));
            mCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer("SaxpyParams", 0, cb,
                MemoryType::kBoth, Usage::kDynamic, kCPUWrite);
            cb.release();

            return (mInput && mOutput && mCB) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            TResult ret = ctx->setComputeShader(mKernel->getVariant());
            if (T3D_FAILED(ret)) return ret;

            ConstantBuffers cbs; cbs.push_back(mCB);
            ret = ctx->setCSConstantBuffers(0, cbs);
            if (T3D_FAILED(ret)) return ret;

            StructuredBuffers srvs; srvs.push_back(mInput);
            ret = ctx->setCSStructuredBuffers(0, srvs);
            if (T3D_FAILED(ret)) return ret;

            UnorderedAccessBuffers uavs; uavs.push_back(mOutput);
            ret = ctx->setCSUnorderedAccessBuffers(uavSlot(1, 0), uavs);
            if (T3D_FAILED(ret)) return ret;

            ret = mKernel->dispatchThreads(kElemCount);
            if (T3D_FAILED(ret)) return ret;

            ctx->uavBarrier(uavs);
            ctx->setComputeShader(nullptr);
            return mapWhole(mOutput.get(), mHandle);
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapCheckSize(mOutput.get(), mHandle, data, sizeof(float) * 4 * kElemCount);
            if (T3D_FAILED(ret)) return ret;

            const float *out = reinterpret_cast<const float *>(data.Data);
            const float scale[4] = { 2, 3, 4, 1 };
            const float bias[4] = { 1, -1, 0.5f, 0 };
            uint32_t mismatches = 0;
            for (uint32_t i = 0; i < kElemCount; ++i)
            {
                const float in[4] = { float(i), float(i) * 0.5f, 1.0f, 2.0f };
                for (int c = 0; c < 4; ++c)
                {
                    const float expect = in[c] * scale[c] + bias[c];
                    if (fabsf(out[i * 4 + c] - expect) > 1e-4f)
                    {
                        ++mismatches;
                    }
                }
            }
            data.release();
            if (mismatches != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : %u component mismatches", getName(), mismatches);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        ComputeKernelPtr    mKernel;
        StructuredBufferPtr mInput;
        StructuredBufferPtr mOutput;
        ConstantBufferPtr   mCB;
        ReadbackHandle      mHandle {};
    };


    class CaseRawTyped : public ComputeCase
    {
    public:
        static const uint32_t kElemCount = 1024;

        const char *getName() const override { return "K3 raw typed"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedCompute | kNeedUnorderedAccess | kNeedStructuredBuffer | kNeedReadback;
        }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            mKernel = ComputeKernel::create("ComputeRawTyped", rawTypedSource(), 64);
            if (mKernel == nullptr) return T3D_ERR_FAIL;

            mRaw = loadSB(StructuredBufferKind::kByteAddress, 4, kElemCount,
                kGPUUnorderedAccess, kCPURead);
            mTyped = loadSB(StructuredBufferKind::kTyped, 4, kElemCount,
                kGPUUnorderedAccess, kCPURead, Buffer(), PixelFormat::E_PF_R8G8B8A8);
            return (mRaw && mTyped) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            TResult ret = ctx->setComputeShader(mKernel->getVariant());
            if (T3D_FAILED(ret)) return ret;

            UnorderedAccessBuffers uavs;
            uavs.push_back(mRaw);
            uavs.push_back(mTyped);
            ret = ctx->setCSUnorderedAccessBuffers(0, uavs);
            if (T3D_FAILED(ret)) return ret;

            ret = mKernel->dispatchThreads(kElemCount);
            if (T3D_FAILED(ret)) return ret;

            ctx->uavBarrier(uavs);
            ctx->setComputeShader(nullptr);

            TResult r0 = mapWhole(mRaw.get(), mRawHandle);
            TResult r1 = mapWhole(mTyped.get(), mTypedHandle);
            return (T3D_SUCCEEDED(r0) && T3D_SUCCEEDED(r1)) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult verify() override
        {
            Buffer rawData, typedData;
            TResult ret = unmapCheckSize(mRaw.get(), mRawHandle, rawData, sizeof(uint32_t) * kElemCount);
            if (T3D_FAILED(ret)) return ret;
            ret = unmapCheckSize(mTyped.get(), mTypedHandle, typedData, 4 * kElemCount);
            if (T3D_FAILED(ret))
            {
                rawData.release();
                return ret;
            }

            const uint32_t *raw = reinterpret_cast<const uint32_t *>(rawData.Data);
            uint32_t rawBad = 0;
            for (uint32_t i = 0; i < kElemCount; ++i)
            {
                if (raw[i] != (i ^ 0xA5A5A5A5u)) ++rawBad;
            }

            const uint8_t *px = typedData.Data;
            uint32_t typedBad = 0;
            for (uint32_t i = 0; i < kElemCount; ++i)
            {
                const uint8_t *p = px + i * 4;
                if (p[0] != uint8_t(i & 255) || p[1] != 0 || p[2] != 128 || p[3] != 255)
                {
                    ++typedBad;
                }
            }
            rawData.release();
            typedData.release();

            if (rawBad || typedBad)
            {
                APP_LOG_DEBUG("[%s] FAILED : rawBad=%u typedBad=%u", getName(), rawBad, typedBad);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        ComputeKernelPtr    mKernel;
        StructuredBufferPtr mRaw;
        StructuredBufferPtr mTyped;
        ReadbackHandle      mRawHandle {};
        ReadbackHandle      mTypedHandle {};
    };


    class CaseReduce : public ComputeCase
    {
    public:
        static const uint32_t kElemCount = 65536;

        const char *getName() const override { return "K4 reduce barrier"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedCompute | kNeedUnorderedAccess | kNeedStructuredBuffer | kNeedReadback;
        }
        uint32_t getBackendMask() const override { return kBackendAll; }

        TResult setup() override
        {
            mPass0 = ComputeKernel::create("ComputeReducePass0", reducePass0Source(), 256);
            mPass1 = ComputeKernel::create("ComputeReducePass1", reducePass1Source(), 256);
            if (mPass0 == nullptr || mPass1 == nullptr) return T3D_ERR_FAIL;

            Buffer init = allocBytes(sizeof(uint32_t) * kElemCount);
            uint32_t *v = reinterpret_cast<uint32_t *>(init.Data);
            for (uint32_t i = 0; i < kElemCount; ++i) v[i] = i;

            mInput = loadSB(StructuredBufferKind::kStructured, 4, kElemCount,
                kGPUShaderResource, kCPUNone, init);
            mPartial = loadSB(StructuredBufferKind::kStructured, 4, 256,
                kGPUUnorderedAccess | kGPUShaderResource, kCPUNone);
            mResult = loadSB(StructuredBufferKind::kStructured, 4, 1,
                kGPUUnorderedAccess, kCPURead);
            init.Data = nullptr;
            init.DataSize = 0;
            return (mInput && mPartial && mResult) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            TResult ret = ctx->setComputeShader(mPass0->getVariant());
            if (T3D_FAILED(ret)) return ret;
            StructuredBuffers srvs; srvs.push_back(mInput);
            ret = ctx->setCSStructuredBuffers(0, srvs);
            if (T3D_FAILED(ret)) return ret;
            UnorderedAccessBuffers uavs0; uavs0.push_back(mPartial);
            ret = ctx->setCSUnorderedAccessBuffers(uavSlot(1, 0), uavs0);
            if (T3D_FAILED(ret)) return ret;
            ret = mPass0->dispatchThreads(kElemCount);
            if (T3D_FAILED(ret)) return ret;
            ctx->uavBarrier(uavs0);

            ret = ctx->setComputeShader(mPass1->getVariant());
            if (T3D_FAILED(ret)) return ret;
            UnorderedAccessBuffers uavs1; uavs1.push_back(mPartial); uavs1.push_back(mResult);
            ret = ctx->setCSUnorderedAccessBuffers(0, uavs1);
            if (T3D_FAILED(ret)) return ret;
            ret = mPass1->dispatchThreads(256);
            if (T3D_FAILED(ret)) return ret;
            ctx->uavBarrier(uavs1);
            ctx->setComputeShader(nullptr);
            return mapWhole(mResult.get(), mHandle);
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapCheckSize(mResult.get(), mHandle, data, sizeof(uint32_t));
            if (T3D_FAILED(ret)) return ret;
            const uint32_t got = *reinterpret_cast<const uint32_t *>(data.Data);
            data.release();
            const uint32_t expect = 2147450880u;
            if (got != expect)
            {
                APP_LOG_DEBUG("[%s] FAILED : got %u expected %u", getName(), got, expect);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        ComputeKernelPtr    mPass0;
        ComputeKernelPtr    mPass1;
        StructuredBufferPtr mInput;
        StructuredBufferPtr mPartial;
        StructuredBufferPtr mResult;
        ReadbackHandle      mHandle {};
    };


    /**
     * \brief compute 把 (x, y, 128, 255) 写进 256x256 的 RGBA8 纹理 UAV 后读回
     * \remarks renderTexture 为 true 时（K21）纹理改走 createRenderTexture 创建，
     *          校验 RT 带 kGPUUnorderedAccess 时能作为 UAV（E.1.6）。
     */
    class CaseTextureWrite : public ComputeCase
    {
    public:
        static const uint32_t kSize = 256;

        explicit CaseTextureWrite(bool renderTexture = false) : mRenderTexture(renderTexture) {}

        const char *getName() const override { return mRenderTexture ? "K21 render texture UAV" : "K5 texture UAV"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedCompute | kNeedUnorderedAccess | kNeedReadback;
        }
        uint32_t getBackendMask() const override
        {
            return mRenderTexture ? (kBackendD3D11 | kBackendGL4) : (kBackendD3D11 | kBackendGL4 | kBackendGLES3);
        }

        TResult setup() override
        {
            mKernel = ComputeKernel::create("ComputeTextureWrite", textureWriteSource(), 8, 8, 1);
            if (mKernel == nullptr) return T3D_ERR_FAIL;

            if (mRenderTexture)
            {
                // PixelBuffer 只保存描述的指针，缓存里的对象可能活得比本用例久，描述用静态存储
                static PixelBuffer2DDesc sDesc = makeRenderTextureDesc();
                mTex = T3D_RENDER_BUFFER_MGR.loadRenderTexture(&sDesc, MemoryType::kVRAM, Usage::kStatic, kCPURead);
                return (mTex != nullptr && mTex->getRHIResource() != nullptr) ? T3D_OK : T3D_ERR_FAIL;
            }

            PixelBuffer2DDesc *desc = T3D_NEW PixelBuffer2DDesc();
            desc->width = kSize;
            desc->height = kSize;
            desc->mipmaps = 1;
            desc->arraySize = 1;
            desc->format = PixelFormat::E_PF_R8G8B8A8;
            desc->gpuAccess = kGPUUnorderedAccess;
            desc->shaderReadable = true;
            mTex = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(desc, MemoryType::kVRAM, Usage::kStatic, kCPURead);
            return mTex != nullptr ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            TResult ret = ctx->setComputeShader(mKernel->getVariant());
            if (T3D_FAILED(ret)) return ret;

            UnorderedAccessBuffers uavs; uavs.push_back(mTex);
            ret = ctx->setCSUnorderedAccessBuffers(0, uavs);
            if (T3D_FAILED(ret)) return ret;
            ret = mKernel->dispatchThreads(kSize, kSize);
            if (T3D_FAILED(ret)) return ret;
            ctx->uavBarrier(uavs);
            ctx->setComputeShader(nullptr);

            ReadbackRegion region;
            region.size = Vector3(Real(kSize), Real(kSize), Real(1));
            mHandle = ctx->map(mTex.get(), region);
            return mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = mTex->unmap(mHandle, data);
            mHandle = ReadbackHandle::invalid();
            if (T3D_FAILED(ret)) return ret;

            const size_t expected = size_t(kSize) * kSize * 4;
            uint32_t bad = 0;
            if (data.Data == nullptr || data.DataSize < expected)
            {
                data.release();
                return T3D_ERR_FAIL;
            }
            for (uint32_t y = 0; y < kSize; ++y)
            {
                for (uint32_t x = 0; x < kSize; ++x)
                {
                    const uint8_t *p = data.Data + (y * kSize + x) * 4;
                    if (p[0] != uint8_t(x) || p[1] != uint8_t(y) || p[2] != 128 || p[3] != 255)
                    {
                        ++bad;
                    }
                }
            }
            data.release();
            if (bad != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : %u pixels mismatch", getName(), bad);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        static PixelBuffer2DDesc makeRenderTextureDesc()
        {
            PixelBuffer2DDesc desc;
            desc.width = kSize;
            desc.height = kSize;
            desc.mipmaps = 1;
            desc.arraySize = 1;
            desc.format = PixelFormat::E_PF_R8G8B8A8;
            desc.gpuAccess = kGPUUnorderedAccess;
            desc.shaderReadable = true;
            return desc;
        }

        bool                mRenderTexture {false};
        ComputeKernelPtr    mKernel;
        PixelBuffer2DPtr    mTex;
        ReadbackHandle      mHandle {};
    };


    class CaseReflect : public ComputeCase
    {
    public:
        const char *getName() const override { return "K6 reflect"; }
        uint32_t getRequiredCaps() const override { return kNeedCompute; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            mKernel = ComputeKernel::create("ComputeReflectProbe", reflectProbeSource(), 8, 8, 1);
            return mKernel != nullptr ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override { return T3D_OK; }

        TResult verify() override
        {
            uint32_t gx = 0, gy = 0, gz = 0;
            mKernel->getGroupSize(gx, gy, gz);
            if (gx != 8 || gy != 8 || gz != 1)
            {
                APP_LOG_DEBUG("[%s] FAILED : numthreads=(%u,%u,%u) expected (8,8,1)",
                    getName(), gx, gy, gz);
                return T3D_ERR_FAIL;
            }

            const ShaderResourceParams &params = mKernel->getVariant()->getShaderResourceParams();

            // D3D11 与 GL4（经 scc 生成 T3D_Buffer_* 命名）均应精确反射全部 5 种资源名称、种类及原始 HLSL 绑定号
            auto findName = [&](const char *name) -> const ShaderResourceParam *
            {
                auto it = params.find(name);
                return (it != params.end()) ? it->second.get() : nullptr;
            };

            const ShaderResourceParam *srvS = findName("gStructuredSRV");
            const ShaderResourceParam *srvB = findName("gByteSRV");
            const ShaderResourceParam *uavS = findName("gStructuredUAV");
            const ShaderResourceParam *uavB = findName("gByteUAV");
            const ShaderResourceParam *uavT = findName("gTextureUAV");

            if (srvS == nullptr || srvB == nullptr || uavS == nullptr || uavB == nullptr || uavT == nullptr)
            {
                APP_LOG_DEBUG("[%s] FAILED : missing reflected resources (count=%zu)",
                    getName(), params.size());
                return T3D_ERR_FAIL;
            }

            if (srvS->getKind() != ShaderResourceParam::Kind::kStructuredSRV
                || srvB->getKind() != ShaderResourceParam::Kind::kByteAddressSRV
                || uavS->getKind() != ShaderResourceParam::Kind::kStructuredUAV
                || uavB->getKind() != ShaderResourceParam::Kind::kByteAddressUAV
                || uavT->getKind() != ShaderResourceParam::Kind::kTextureUAV)
            {
                APP_LOG_DEBUG("[%s] FAILED : unexpected resource kinds srv(%u,%u) uav(%u,%u,%u)",
                    getName(),
                    static_cast<uint32_t>(srvS->getKind()), static_cast<uint32_t>(srvB->getKind()),
                    static_cast<uint32_t>(uavS->getKind()), static_cast<uint32_t>(uavB->getKind()),
                    static_cast<uint32_t>(uavT->getKind()));
                return T3D_ERR_FAIL;
            }

            if (srvS->getBinding() != 0 || srvB->getBinding() != 1
                || uavS->getBinding() != 0 || uavB->getBinding() != 1 || uavT->getBinding() != 2)
            {
                APP_LOG_DEBUG("[%s] FAILED : unexpected bindings srv(%u,%u) uav(%u,%u,%u)",
                    getName(), srvS->getBinding(), srvB->getBinding(),
                    uavS->getBinding(), uavB->getBinding(), uavT->getBinding());
                return T3D_ERR_FAIL;
            }

            return T3D_OK;
        }

    private:
        ComputeKernelPtr mKernel;
    };


    class CaseDispatchIndirect : public ComputeCase
    {
    public:
        static const uint32_t kElemCount = 1024;

        const char *getName() const override { return "K7 dispatchIndirect"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedCompute | kNeedUnorderedAccess | kNeedStructuredBuffer
                | kNeedIndirectDispatch | kNeedReadback;
        }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            mMakeArgs = ComputeKernel::create("ComputeMakeArgs", makeArgsSource(), 1, 1, 1);
            mWrite = ComputeKernel::create("ComputeLinearWrite", linearWriteSource(), 64);
            if (mMakeArgs == nullptr || mWrite == nullptr) return T3D_ERR_FAIL;

            // D3D11 的 MISC_BUFFER_STRUCTURED 与 MISC_DRAWINDIRECT_ARGS 互斥，
            // 间接参数缓冲只能走 raw，对应 shader 侧的 RWByteAddressBuffer。
            mArgs = loadSB(StructuredBufferKind::kByteAddress, 4, 3,
                kGPUUnorderedAccess | kGPUIndirectArgs, kCPUNone);

            Buffer init = allocBytes(sizeof(uint32_t) * kElemCount);
            uint32_t *v = reinterpret_cast<uint32_t *>(init.Data);
            for (uint32_t i = 0; i < kElemCount; ++i) v[i] = 0xDEADBEEFu;
            mOutput = loadSB(StructuredBufferKind::kStructured, 4, kElemCount,
                kGPUUnorderedAccess, kCPURead, init);
            init.Data = nullptr;
            init.DataSize = 0;
            return (mArgs && mOutput) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            TResult ret = ctx->setComputeShader(mMakeArgs->getVariant());
            if (T3D_FAILED(ret)) return ret;
            UnorderedAccessBuffers argsUAV; argsUAV.push_back(mArgs);
            ret = ctx->setCSUnorderedAccessBuffers(0, argsUAV);
            if (T3D_FAILED(ret)) return ret;
            ret = mMakeArgs->dispatchThreads(1);
            if (T3D_FAILED(ret)) return ret;
            ctx->uavBarrier(argsUAV);

            ret = ctx->setComputeShader(mWrite->getVariant());
            if (T3D_FAILED(ret)) return ret;
            UnorderedAccessBuffers outUAV; outUAV.push_back(mOutput);
            ret = ctx->setCSUnorderedAccessBuffers(0, outUAV);
            if (T3D_FAILED(ret)) return ret;
            ret = ctx->dispatchIndirect(mArgs.get(), 0);
            if (T3D_FAILED(ret)) return ret;
            ctx->uavBarrier(outUAV);
            ctx->setComputeShader(nullptr);
            return mapWhole(mOutput.get(), mHandle);
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapCheckSize(mOutput.get(), mHandle, data, sizeof(uint32_t) * kElemCount);
            if (T3D_FAILED(ret)) return ret;
            const uint32_t *out = reinterpret_cast<const uint32_t *>(data.Data);
            uint32_t bad = 0;
            for (uint32_t i = 0; i < 256; ++i)
            {
                if (out[i] != i * 2) ++bad;
            }
            if (out[256] != 0xDEADBEEFu) ++bad;
            data.release();
            if (bad != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : %u mismatches (expect 256 written, sentinel at 256)",
                    getName(), bad);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        ComputeKernelPtr    mMakeArgs;
        ComputeKernelPtr    mWrite;
        StructuredBufferPtr mArgs;
        StructuredBufferPtr mOutput;
        ReadbackHandle      mHandle {};
    };


    class CaseCopyCount : public ComputeCase
    {
    public:
        static const uint32_t kElemCount = 1024;

        const char *getName() const override { return "K8 copyStructureCount"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedCompute | kNeedUnorderedAccess | kNeedStructuredBuffer
                | kNeedAppendConsume | kNeedReadback;
        }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            mKernel = ComputeKernel::create("ComputeFilterCount", filterCountSource(), 64);
            if (mKernel == nullptr) return T3D_ERR_FAIL;

            mVisible = loadSB(StructuredBufferKind::kStructured, 4, kElemCount,
                kGPUUnorderedAccess, kCPUNone, Buffer(), PixelFormat::E_PF_UNKNOWN, true);
            mArgs = loadSB(StructuredBufferKind::kByteAddress, 4, 5,
                kGPUIndirectArgs | kGPUShaderResource, kCPURead);
            return (mVisible && mArgs) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            TResult ret = ctx->setComputeShader(mKernel->getVariant());
            if (T3D_FAILED(ret)) return ret;

            UnorderedAccessBuffers uavs; uavs.push_back(mVisible);
            UAVInitialCounts counts; counts.push_back(0);
            ret = ctx->setCSUnorderedAccessBuffers(0, uavs, counts);
            if (T3D_FAILED(ret)) return ret;
            ret = mKernel->dispatchThreads(kElemCount);
            if (T3D_FAILED(ret)) return ret;

            ret = ctx->copyStructureCount(mArgs.get(),
                offsetof(DrawIndexedIndirectArgs, instanceCount), mVisible.get());
            if (T3D_FAILED(ret)) return ret;

            ctx->uavBarrier(uavs);
            ctx->setComputeShader(nullptr);
            return mapWhole(mArgs.get(), mHandle);
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapCheckSize(mArgs.get(), mHandle, data, sizeof(DrawIndexedIndirectArgs));
            if (T3D_FAILED(ret)) return ret;
            const auto *args = reinterpret_cast<const DrawIndexedIndirectArgs *>(data.Data);
            const uint32_t got = args->instanceCount;
            data.release();
            if (got != 512)
            {
                APP_LOG_DEBUG("[%s] FAILED : count=%u expected 512", getName(), got);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        ComputeKernelPtr    mKernel;
        StructuredBufferPtr mVisible;
        StructuredBufferPtr mArgs;
        ReadbackHandle      mHandle {};
    };


    class CaseVertexBufferSRV : public ComputeCase
    {
    public:
        static const uint32_t kElemCount = 256;

        const char *getName() const override { return "K9 vertex buffer SRV"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedCompute | kNeedUnorderedAccess | kNeedStructuredBuffer | kNeedReadback;
        }
        uint32_t getBackendMask() const override { return kBackendAll; }

        TResult setup() override
        {
            mKernel = ComputeKernel::create("ComputeVertexBufferRead", vertexBufferReadSource(), 64);
            if (mKernel == nullptr) return T3D_ERR_FAIL;

            Buffer init = allocBytes(sizeof(uint32_t) * kElemCount);
            uint32_t *v = reinterpret_cast<uint32_t *>(init.Data);
            for (uint32_t i = 0; i < kElemCount; ++i)
            {
                v[i] = i * 3u + 7u;
            }

            mInputVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                sizeof(uint32_t) * 4, kElemCount / 4, init,
                MemoryType::kVRAM, Usage::kStatic, kCPUNone, kGPUShaderResource);
            init.Data = nullptr;
            init.DataSize = 0;

            mOutput = loadSB(StructuredBufferKind::kStructured, sizeof(uint32_t), kElemCount,
                kGPUUnorderedAccess | kGPUShaderResource, kCPURead);

            return (mInputVB && mOutput) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            TResult ret = ctx->setComputeShader(mKernel->getVariant());
            if (T3D_FAILED(ret)) return ret;

            ShaderResourceBuffers srvs;
            srvs.push_back(mInputVB);
            ret = ctx->setCSStructuredBuffers(0, srvs);
            if (T3D_FAILED(ret)) return ret;

            UnorderedAccessBuffers uavs;
            uavs.push_back(mOutput);
            ret = ctx->setCSUnorderedAccessBuffers(uavSlot(1, 0), uavs);
            if (T3D_FAILED(ret)) return ret;

            ret = mKernel->dispatchThreads(kElemCount);
            if (T3D_FAILED(ret)) return ret;

            ctx->uavBarrier(uavs);
            ShaderResourceBuffers emptySrvs(1, nullptr);
            ctx->setCSStructuredBuffers(0, emptySrvs);
            ctx->setComputeShader(nullptr);
            return mapWhole(mOutput.get(), mHandle);
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapCheckSize(mOutput.get(), mHandle, data, sizeof(uint32_t) * kElemCount);
            if (T3D_FAILED(ret)) return ret;

            const uint32_t *out = reinterpret_cast<const uint32_t *>(data.Data);
            uint32_t mismatches = 0;
            uint32_t first = 0, got = 0, expectFirst = 0;
            for (uint32_t i = 0; i < kElemCount; ++i)
            {
                const uint32_t expect = (i * 3u + 7u) ^ 0x5A5A5A5Au;
                if (out[i] != expect)
                {
                    if (mismatches == 0) { first = i; got = out[i]; expectFirst = expect; }
                    ++mismatches;
                }
            }
            data.release();
            if (mismatches != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : %u mismatches, first [%u] got 0x%08X expected 0x%08X",
                    getName(), mismatches, first, got, expectFirst);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        ComputeKernelPtr    mKernel;
        VertexBufferPtr     mInputVB;
        StructuredBufferPtr mOutput;
        ReadbackHandle      mHandle {};
    };


    /**
     * \brief 大组数派发：200 万个元素按 64 线程一组，一次派发 31250 个组
     * \remarks 线程组数量上限与单组线程数上限是两回事。D3D11 曾把前者填成 1024，
     *          超过 1024 组的合法派发会被 dispatch 拒绝。另外检查组数刚好超出
     *          maxDispatchGroupCount 时 dispatch 必须拒绝，证明上限确实生效。
     */
    class CaseLargeDispatch : public ComputeCase
    {
    public:
        static const uint32_t kElemCount = 2000000;

        const char *getName() const override { return "K15 large dispatch"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedCompute | kNeedUnorderedAccess | kNeedStructuredBuffer | kNeedReadback;
        }
        uint32_t getBackendMask() const override { return kBackendAll; }

        TResult setup() override
        {
            mKernel = ComputeKernel::create("ComputeLinearWrite", linearWriteSource(), 64);
            if (mKernel == nullptr) return T3D_ERR_FAIL;

            uint32_t gx = 0, gy = 0, gz = 0;
            mKernel->getGroupSize(gx, gy, gz);
            if (gx == 0 || (kElemCount % gx) != 0 || kElemCount / gx <= 1024)
            {
                APP_LOG_DEBUG("[%s] FAILED : numthreads.x=%u does not yield more than 1024 whole groups",
                    getName(), gx);
                return T3D_ERR_FAIL;
            }

            mOutput = loadSB(StructuredBufferKind::kStructured, sizeof(uint32_t), kElemCount,
                kGPUUnorderedAccess | kGPUShaderResource, kCPURead);
            return mOutput != nullptr ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            // 超限检查放在绑定 shader 之前：万一后端漏了校验，也不会真的派发出去
            const uint32_t maxX = ctx->getCapabilities().maxDispatchGroupCount[0];
            if (maxX != UINT32_MAX && T3D_SUCCEEDED(ctx->dispatch(maxX + 1, 1, 1)))
            {
                APP_LOG_DEBUG("[%s] FAILED : dispatch(%u, 1, 1) exceeds maxDispatchGroupCount but was accepted",
                    getName(), maxX + 1);
                return T3D_ERR_FAIL;
            }

            TResult ret = ctx->setComputeShader(mKernel->getVariant());
            if (T3D_FAILED(ret)) return ret;

            UnorderedAccessBuffers uavs;
            uavs.push_back(mOutput);
            ret = ctx->setCSUnorderedAccessBuffers(uavSlot(0, 0), uavs);
            if (T3D_FAILED(ret)) return ret;

            ret = mKernel->dispatchThreads(kElemCount);
            if (T3D_FAILED(ret))
            {
                APP_LOG_DEBUG("[%s] FAILED : dispatch of %u threads rejected, maxDispatchGroupCount.x=%u",
                    getName(), kElemCount, maxX);
                ctx->setComputeShader(nullptr);
                return ret;
            }

            ctx->uavBarrier(uavs);
            ctx->setComputeShader(nullptr);
            return mapWhole(mOutput.get(), mHandle);
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapCheckSize(mOutput.get(), mHandle, data, sizeof(uint32_t) * kElemCount);
            if (T3D_FAILED(ret)) return ret;

            const uint32_t *out = reinterpret_cast<const uint32_t *>(data.Data);
            uint32_t mismatches = 0;
            uint32_t first = 0, got = 0;
            for (uint32_t i = 0; i < kElemCount; ++i)
            {
                if (out[i] != i * 2)
                {
                    if (mismatches == 0) { first = i; got = out[i]; }
                    ++mismatches;
                }
            }
            data.release();
            if (mismatches != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : %u mismatches, first [%u] got %u expected %u",
                    getName(), mismatches, first, got, first * 2);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        ComputeKernelPtr    mKernel;
        StructuredBufferPtr mOutput;
        ReadbackHandle      mHandle {};
    };


    /**
     * \brief CPU 写入的动态结构化缓冲：writeBuffer 填数据，compute 读 SRV 后写到 UAV
     * \remarks 先写一遍垃圾数据，再用 discard 方式写正确数据，结果必须是第二次的内容。
     *          D3D11 的 writeBuffer 曾漏掉 StructuredBuffer，走到断言后拿空指针 Map。
     */
    class CaseDynamicStructuredWrite : public ComputeCase
    {
    public:
        static const uint32_t kElemCount = 256;

        const char *getName() const override { return "K16 dynamic structured writeBuffer"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedCompute | kNeedUnorderedAccess | kNeedStructuredBuffer | kNeedReadback;
        }
        uint32_t getBackendMask() const override { return kBackendAll; }

        TResult setup() override
        {
            mKernel = ComputeKernel::create("ComputeStructuredRead", structuredReadSource(), 64);
            if (mKernel == nullptr) return T3D_ERR_FAIL;

            StructuredBufferDesc desc;
            desc.kind = StructuredBufferKind::kStructured;
            desc.elementSize = sizeof(uint32_t);
            desc.elementCount = kElemCount;
            mInput = T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(
                desc, MemoryType::kVRAM, Usage::kDynamic, kCPUWrite, kGPUShaderResource);

            mOutput = loadSB(StructuredBufferKind::kStructured, sizeof(uint32_t), kElemCount,
                kGPUUnorderedAccess | kGPUShaderResource, kCPURead);
            return (mInput && mOutput) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            Buffer data = allocBytes(sizeof(uint32_t) * kElemCount);
            uint32_t *v = reinterpret_cast<uint32_t *>(data.Data);
            for (uint32_t i = 0; i < kElemCount; ++i) v[i] = 0xDEADBEEFu;
            TResult ret = ctx->writeBuffer(mInput.get(), data, true);
            if (T3D_SUCCEEDED(ret))
            {
                for (uint32_t i = 0; i < kElemCount; ++i) v[i] = i * 7u + 3u;
                ret = ctx->writeBuffer(mInput.get(), data, true);
            }
            data.release();
            if (T3D_FAILED(ret))
            {
                APP_LOG_DEBUG("[%s] FAILED : writeBuffer on dynamic structured buffer returned %d", getName(), ret);
                return ret;
            }

            ret = ctx->setComputeShader(mKernel->getVariant());
            if (T3D_FAILED(ret)) return ret;

            ShaderResourceBuffers srvs;
            srvs.push_back(mInput);
            ret = ctx->setCSStructuredBuffers(0, srvs);
            if (T3D_FAILED(ret)) return ret;

            UnorderedAccessBuffers uavs;
            uavs.push_back(mOutput);
            ret = ctx->setCSUnorderedAccessBuffers(uavSlot(1, 0), uavs);
            if (T3D_FAILED(ret)) return ret;

            ret = mKernel->dispatchThreads(kElemCount);
            if (T3D_FAILED(ret)) return ret;

            ctx->uavBarrier(uavs);
            ShaderResourceBuffers emptySrvs(1, nullptr);
            ctx->setCSStructuredBuffers(0, emptySrvs);
            ctx->setComputeShader(nullptr);
            return mapWhole(mOutput.get(), mHandle);
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapCheckSize(mOutput.get(), mHandle, data, sizeof(uint32_t) * kElemCount);
            if (T3D_FAILED(ret)) return ret;

            const uint32_t *out = reinterpret_cast<const uint32_t *>(data.Data);
            uint32_t mismatches = 0;
            uint32_t first = 0, got = 0, expectFirst = 0;
            for (uint32_t i = 0; i < kElemCount; ++i)
            {
                const uint32_t expect = (i * 7u + 3u) ^ 0x5A5A5A5Au;
                if (out[i] != expect)
                {
                    if (mismatches == 0) { first = i; got = out[i]; expectFirst = expect; }
                    ++mismatches;
                }
            }
            data.release();
            if (mismatches != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : %u mismatches, first [%u] got 0x%08X expected 0x%08X "
                    "(0xDEADBEEF ^ 0x5A5A5A5A = 0x84F7E4B5 means the second write was lost)",
                    getName(), mismatches, first, got, expectFirst);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        ComputeKernelPtr    mKernel;
        StructuredBufferPtr mInput;
        StructuredBufferPtr mOutput;
        ReadbackHandle      mHandle {};
    };


    // ---- 图形回归用例（K11～K14）：验证 GL4 后端行为级修复，判定同样靠 readback ----

    /// 读回像素的粗分类。只用黑 / 白 / 绿三种颜色，RGBA 与 BGRA 两种字节序下结论相同。
    enum class PixelClass : char { kBlack = 'K', kWhite = 'W', kGreen = 'G', kOther = '?' };

    PixelClass classifyPixel(const uint8_t *p)
    {
        auto hi = [](uint8_t v) { return v >= 250; };
        auto lo = [](uint8_t v) { return v <= 5; };
        if (hi(p[0]) && hi(p[1]) && hi(p[2])) return PixelClass::kWhite;
        if (lo(p[0]) && lo(p[1]) && lo(p[2])) return PixelClass::kBlack;
        if (lo(p[0]) && hi(p[1]) && lo(p[2])) return PixelClass::kGreen;
        return PixelClass::kOther;
    }

    /// 纹理读回的行距按 DataSize / height 推算，不假设各后端都紧密排列
    const uint8_t *pixelAt(const Buffer &data, uint32_t width, uint32_t height, uint32_t x, uint32_t y)
    {
        const size_t pitch = data.DataSize / height;
        if (pitch < size_t(width) * 4)
        {
            return nullptr;
        }
        return data.Data + y * pitch + x * 4;
    }

    RenderTexturePtr createColorRT(const char *name, uint32_t width, uint32_t height,
        PixelFormat format, uint32_t msaaCount, uint32_t cpuAccess, bool shaderReadable = false)
    {
        return T3D_TEXTURE_MGR.createRenderTexture(name, width, height, format,
            1, msaaCount, 0, shaderReadable, cpuAccess);
    }

    // createRenderTexture 建出的 RT 要调用方自己 unload，否则引擎退出时 unloadAllResources 会报 invalid state
    void releaseColorRT(RenderTexturePtr &tex, RenderTargetPtr &rt)
    {
        rt = nullptr;
        if (tex != nullptr)
        {
            T3D_TEXTURE_MGR.unload(tex);
            tex = nullptr;
        }
    }

    ReadbackHandle mapColorRT(RenderTexture *tex)
    {
        ReadbackRegion region;
        region.size = Vector3(Real(tex->getWidth()), Real(tex->getHeight()), Real(1));
        return T3D_AGENT.getActiveRHIContext()->map(tex->getPixelBuffer(), region);
    }

    TResult unmapColorRT(RenderTexture *tex, ReadbackHandle &handle, Buffer &data)
    {
        TResult ret = tex->getPixelBuffer()->unmap(handle, data);
        handle = ReadbackHandle::invalid();
        if (T3D_FAILED(ret))
        {
            return ret;
        }
        const size_t expected = size_t(tex->getWidth()) * tex->getHeight() * 4;
        if (data.Data == nullptr || data.DataSize < expected)
        {
            data.release();
            return T3D_ERR_FAIL;
        }
        return T3D_OK;
    }

    /**
     * \brief 画全屏三角形的最小管线：只读位置的 VS、纯绿与纯白两个 PS，关闭深度测试与剔除
     * \remarks VS 不用任何矩阵，NDC 直出，所以与 GL 画到 FBO 时的投影 Y 翻转无关。
     */
    class FullscreenDraw
    {
    public:
        TResult setup()
        {
            mVS = ComputeKernel::compileGraphics("FullscreenVS", SHADER_STAGE::kVertex,
                fullscreenVSSource(), mDummyVS);
            mGreenPS = ComputeKernel::compileGraphics("SolidGreenPS", SHADER_STAGE::kPixel,
                solidGreenPSSource(), mDummyGreen);
            mWhitePS = ComputeKernel::compileGraphics("SolidWhitePS", SHADER_STAGE::kPixel,
                solidWhitePSSource(), mDummyWhite);
            if (mVS == nullptr || mGreenPS == nullptr || mWhitePS == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            VertexAttributes attribs;
            attribs.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
                VertexAttribute::Semantic::E_VAS_POSITION, 0));
            mDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attribs, mVS.get());

            // 一个盖住整个 NDC 的大三角形
            const float verts[9] = { -1.0f, -1.0f, 0.0f,  3.0f, -1.0f, 0.0f,  -1.0f, 3.0f, 0.0f };
            Buffer vb = allocBytes(sizeof(verts));
            memcpy(vb.Data, verts, sizeof(verts));
            mVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(float) * 3, 3, vb,
                MemoryType::kBoth, Usage::kImmutable, kCPUNone);
            vb.release();

            RasterizerDesc raster;
            raster.CullMode = CullingMode::kNone;
            mRasterizer = T3D_RENDER_STATE_MGR.loadRasterizerState(raster);

            DepthStencilDesc depth;
            depth.DepthTestEnable = false;
            depth.DepthWriteEnable = false;
            mDepthState = T3D_RENDER_STATE_MGR.loadDepthStencilState(depth);

            BlendDesc blend;
            mBlendState = T3D_RENDER_STATE_MGR.loadBlendState(blend);

            return (mDecl && mVB && mRasterizer && mDepthState && mBlendState) ? T3D_OK : T3D_ERR_FAIL;
        }

        /// 绑定除 VS / PS 之外的全部管线状态。光栅化状态里 scissor 关闭，之后的清屏不受裁剪影响
        void bindStates(RHIContext *ctx)
        {
            ctx->setRasterizerState(mRasterizer.get());
            ctx->setDepthStencilState(mDepthState.get());
            ctx->setBlendState(mBlendState.get());
            ctx->setPrimitiveType(PrimitiveType::kTriangleList);
            ctx->setVertexDeclaration(mDecl.get());

            VertexBuffers vbs;
            vbs.push_back(mVB);
            VertexStrides strides;
            strides.push_back(sizeof(float) * 3);
            VertexOffsets offsets;
            offsets.push_back(0);
            ctx->setVertexBuffers(0, vbs, strides, offsets);
        }

        TResult draw(RHIContext *ctx) { return ctx->render(3, 0); }

        ShaderVariant *vs() const { return mVS.get(); }
        ShaderVariant *greenPS() const { return mGreenPS.get(); }
        ShaderVariant *whitePS() const { return mWhitePS.get(); }

    private:
        ShaderVariantPtr        mVS;
        ShaderVariantPtr        mGreenPS;
        ShaderVariantPtr        mWhitePS;
        ShaderPtr               mDummyVS;
        ShaderPtr               mDummyGreen;
        ShaderPtr               mDummyWhite;
        VertexDeclarationPtr    mDecl;
        VertexBufferPtr         mVB;
        RasterizerStatePtr      mRasterizer;
        DepthStencilStatePtr    mDepthState;
        BlendStatePtr           mBlendState;
    };

    const Viewport kFullViewport {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f};

    /// 深度值 [0, 1] 换成 FullscreenVS 直出的 NDC z。后端裁剪空间已统一到 [0, 1] 时直接取 depth，否则（传统 GL [-1, 1]）映射为 2*depth - 1
    float ndcZ(float depth)
    {
        RHIContextPtr ctx = T3D_AGENT.getActiveRHIContext();
        if (ctx != nullptr && ctx->usesZeroToOneDepth())
        {
            return depth;
        }
        return isGLFamily() ? depth * 2.0f - 1.0f : depth;
    }

    /// 与 FullscreenDraw 相同的全屏三角形，z 取指定值
    VertexBufferPtr createFullscreenVB(float z)
    {
        const float verts[9] = { -1.0f, -1.0f, z,  3.0f, -1.0f, z,  -1.0f, 3.0f, z };
        Buffer vb = allocBytes(sizeof(verts));
        memcpy(vb.Data, verts, sizeof(verts));
        VertexBufferPtr buffer = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(float) * 3, 3, vb,
            MemoryType::kBoth, Usage::kImmutable, kCPUNone);
        vb.release();
        return buffer;
    }

    void bindVertexBuffer(RHIContext *ctx, VertexBuffer *vb)
    {
        VertexBuffers vbs;
        vbs.push_back(VertexBufferPtr(vb));
        VertexStrides strides;
        strides.push_back(sizeof(float) * 3);
        VertexOffsets offsets;
        offsets.push_back(0);
        ctx->setVertexBuffers(0, vbs, strides, offsets);
    }


    /**
     * \brief MSAA 源缩放 blit：4x MSAA 的 64x64 白色 RT 整张 blit 到 32x32 的单采样 RT
     * \remarks GL 规定多重采样读 FBO 的 blit 源 / 目标矩形必须一致，缩放会 GL_INVALID_OPERATION，
     *          目标保持清屏黑色。修复后后端先 resolve 到同尺寸的 resolve FBO 再缩放（D.3.1）。
     */
    class CaseMsaaScaledBlit : public ComputeCase
    {
    public:
        ~CaseMsaaScaledBlit() override
        {
            releaseColorRT(mSrc, mSrcRT);
            releaseColorRT(mDst, mDstRT);
        }

        static const uint32_t kSrcSize = 64;
        static const uint32_t kDstSize = 32;

        const char *getName() const override { return "K11 MSAA scaled blit"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            mSrc = createColorRT("K11-MSAA-Src", kSrcSize, kSrcSize, PixelFormat::E_PF_R8G8B8A8, 4, kCPUNone);
            mDst = createColorRT("K11-Dst", kDstSize, kDstSize, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
            if (mSrc == nullptr || mDst == nullptr) return T3D_ERR_FAIL;
            mSrcRT = RenderTarget::create(mSrc);
            mDstRT = RenderTarget::create(mDst);
            return (mSrcRT && mDstRT) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            ctx->setRenderTarget(mDstRT.get());
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);

            ctx->setRenderTarget(mSrcRT.get());
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::WHITE);

            TResult ret = ctx->blit(mSrcRT.get(), mDstRT.get());
            if (T3D_SUCCEEDED(ret))
            {
                mHandle = mapColorRT(mDst.get());
                ret = mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapColorRT(mDst.get(), mHandle, data);
            if (T3D_FAILED(ret)) return ret;

            uint32_t bad = 0;
            PixelClass firstBad = PixelClass::kWhite;
            for (uint32_t y = 0; y < kDstSize; ++y)
            {
                for (uint32_t x = 0; x < kDstSize; ++x)
                {
                    const uint8_t *p = pixelAt(data, kDstSize, kDstSize, x, y);
                    const PixelClass c = (p != nullptr) ? classifyPixel(p) : PixelClass::kOther;
                    if (c != PixelClass::kWhite)
                    {
                        if (bad == 0) firstBad = c;
                        ++bad;
                    }
                }
            }
            data.release();

            if (bad != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : %u / %u pixels not white, first got '%c' "
                    "('K' means the blit did not happen)", getName(), bad, kDstSize * kDstSize, char(firstBad));
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        RenderTexturePtr    mSrc;
        RenderTexturePtr    mDst;
        RenderTargetPtr     mSrcRT;
        RenderTargetPtr     mDstRT;
        ReadbackHandle      mHandle {};
    };


    /**
     * \brief 着色器设置顺序与 Program 缓存：64x8 的 RT 按 4 条竖带分别绘制
     * \remarks 竖带 0：先设 PS 再设 VS（绿）。竖带 1：只换 PS（白），走新组合。
     *          竖带 2：绑回绿色 PS 后 setVertexShader(nullptr) 再重设 VS，PS 必须保留，
     *          命中竖带 0 的缓存组合（绿）；旧实现会删掉整个 Program，只剩 VS，输出未定义。
     *          竖带 3：不绘制，保持清屏黑色，确认视口限制了绘制范围。
     */
    class CaseShaderBindOrder : public ComputeCase
    {
    public:
        ~CaseShaderBindOrder() override
        {
            releaseColorRT(mTex, mRT);
        }

        static const uint32_t kWidth = 64;
        static const uint32_t kHeight = 8;
        static const uint32_t kStripes = 4;

        const char *getName() const override { return "K12 shader bind order"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;
            mTex = createColorRT("K12-Target", kWidth, kHeight, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
            if (mTex == nullptr) return T3D_ERR_FAIL;
            mRT = RenderTarget::create(mTex);
            return mRT != nullptr ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            ctx->setRenderTarget(mRT.get());
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->beginPass();

            TResult ret = T3D_OK;
            do
            {
                ctx->setPixelShader(mDraw.greenPS());
                ctx->setVertexShader(mDraw.vs());
                ctx->setViewport(stripe(0));
                ret = mDraw.draw(ctx);
                if (T3D_FAILED(ret)) break;

                ctx->setPixelShader(mDraw.whitePS());
                ctx->setViewport(stripe(1));
                ret = mDraw.draw(ctx);
                if (T3D_FAILED(ret)) break;

                ctx->setPixelShader(mDraw.greenPS());
                ctx->setVertexShader(nullptr);
                ctx->setVertexShader(mDraw.vs());
                ctx->setViewport(stripe(2));
                ret = mDraw.draw(ctx);
            } while (false);

            ctx->endPass();

            if (T3D_SUCCEEDED(ret))
            {
                mHandle = mapColorRT(mTex.get());
                ret = mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapColorRT(mTex.get(), mHandle, data);
            if (T3D_FAILED(ret)) return ret;

            const PixelClass expected[kStripes] =
            {
                PixelClass::kGreen, PixelClass::kWhite, PixelClass::kGreen, PixelClass::kBlack
            };
            const uint32_t stripeW = kWidth / kStripes;

            uint32_t bad = 0;
            char got[kStripes + 1] = {};
            for (uint32_t s = 0; s < kStripes; ++s)
            {
                // 只看竖带内部，避开相邻竖带的边界像素
                const uint32_t x0 = s * stripeW + 2;
                const uint32_t x1 = (s + 1) * stripeW - 2;
                got[s] = '?';
                for (uint32_t y = 0; y < kHeight; ++y)
                {
                    for (uint32_t x = x0; x < x1; ++x)
                    {
                        const uint8_t *p = pixelAt(data, kWidth, kHeight, x, y);
                        const PixelClass c = (p != nullptr) ? classifyPixel(p) : PixelClass::kOther;
                        if (x == x0 && y == 0) got[s] = char(c);
                        if (c != expected[s]) ++bad;
                    }
                }
            }
            data.release();

            if (bad != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : stripes got \"%s\" expected \"GWGK\" (%u pixels mismatch)",
                    getName(), got, bad);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        static Viewport stripe(uint32_t index)
        {
            const Real w = Real(1) / Real(kStripes);
            return Viewport {w * Real(index), 0.0f, w, 1.0f, 0.0f, 1.0f};
        }

        FullscreenDraw      mDraw;
        RenderTexturePtr    mTex;
        RenderTargetPtr     mRT;
        ReadbackHandle      mHandle {};
    };


    /**
     * \brief 非全屏视口直接画到窗口：视口取左上 1/4，画白色，再把窗口 blit 到 RT 读回
     * \remarks Viewport::Top 是左上原点的比例，窗口（默认 FBO）是左下原点，GL 需要换算。
     *          旧实现直接用 Top * height，白块会落到左下角（D.1.3）。
     *          用例会在窗口上清屏并绘制，自检那一帧画面会闪一下，属正常现象。
     */
    class CaseWindowViewport : public ComputeCase
    {
    public:
        ~CaseWindowViewport() override
        {
            releaseColorRT(mCapture, mCaptureRT);
        }

        const char *getName() const override { return "K13 window viewport"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;

            RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
            if (rw == nullptr) return T3D_ERR_FAIL;
            mWindowRT = RenderTarget::create(rw);

            // 与相机离屏 RT 同格式（T3DCamera.cpp 按 32 位色深选 B8G8R8A8），窗口 blit 过来不需要格式转换
            mWidth = rw->getDescriptor().Width;
            mHeight = rw->getDescriptor().Height;
            mCapture = createColorRT("K13-Capture", mWidth, mHeight, PixelFormat::E_PF_B8G8R8A8, 1, kCPURead);
            if (mWindowRT == nullptr || mCapture == nullptr) return T3D_ERR_FAIL;
            mCaptureRT = RenderTarget::create(mCapture);
            return mCaptureRT != nullptr ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            ctx->setRenderTarget(mWindowRT.get());
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->beginPass();

            ctx->setVertexShader(mDraw.vs());
            ctx->setPixelShader(mDraw.whitePS());
            ctx->setViewport(Viewport {0.0f, 0.0f, 0.5f, 0.5f, 0.0f, 1.0f});
            TResult ret = mDraw.draw(ctx);

            ctx->endPass();

            if (T3D_SUCCEEDED(ret))
            {
                ret = ctx->blit(mWindowRT.get(), mCaptureRT.get());
            }
            if (T3D_SUCCEEDED(ret))
            {
                mHandle = mapColorRT(mCapture.get());
                ret = mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapColorRT(mCapture.get(), mHandle, data);
            if (T3D_FAILED(ret)) return ret;

            // 四个象限中心各取一个 3x3 小块；读回纹理 row 0 是画面顶部
            struct Probe { uint32_t x; uint32_t y; PixelClass expect; const char *name; };
            const Probe probes[4] =
            {
                { mWidth / 4,     mHeight / 4,     PixelClass::kWhite, "top-left"     },
                { mWidth * 3 / 4, mHeight / 4,     PixelClass::kBlack, "top-right"    },
                { mWidth / 4,     mHeight * 3 / 4, PixelClass::kBlack, "bottom-left"  },
                { mWidth * 3 / 4, mHeight * 3 / 4, PixelClass::kBlack, "bottom-right" },
            };

            uint32_t bad = 0;
            for (const Probe &probe : probes)
            {
                PixelClass got = PixelClass::kOther;
                bool ok = true;
                for (uint32_t dy = 0; dy < 3; ++dy)
                {
                    for (uint32_t dx = 0; dx < 3; ++dx)
                    {
                        const uint8_t *p = pixelAt(data, mWidth, mHeight, probe.x + dx - 1, probe.y + dy - 1);
                        got = (p != nullptr) ? classifyPixel(p) : PixelClass::kOther;
                        ok = ok && (got == probe.expect);
                    }
                }
                if (!ok)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s quadrant got '%c' expected '%c'",
                        getName(), probe.name, char(got), char(probe.expect));
                    ++bad;
                }
            }
            data.release();
            return (bad == 0) ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        FullscreenDraw      mDraw;
        RenderTargetPtr     mWindowRT;
        RenderTexturePtr    mCapture;
        RenderTargetPtr     mCaptureRT;
        uint32_t            mWidth {0};
        uint32_t            mHeight {0};
        ReadbackHandle      mHandle {};
    };


    /**
     * \brief 窗口目标外挂深度：同一张深度先在纹理目标里写好上半屏，再挂到窗口上做深度测试
     * \remarks 依次：① 窗口（不挂深度）清黑，左半屏画白；② 纹理 RT 挂这张深度，深度清 1.0，
     *          上半屏以深度 0.25 写入；③ 窗口挂这张深度，全屏以深度 0.5、LESS 画绿，不写深度。
     *          期望左上白、右上黑、下半屏绿。① 检查切到外挂深度后窗口原有内容仍在，
     *          ② 检查外部深度在窗口与纹理目标之间上下方向一致。外部深度与窗口同为窗口的 MSAA 采样数。
     *          GL 的默认帧缓冲不能挂外部附件，后端曾直接忽略外部深度、改用窗口自带深度（E.1.4）。
     *          用例会在窗口上清屏并绘制，自检那一帧画面会闪一下，属正常现象。
     */
    class CaseWindowExternalDepth : public ComputeCase
    {
    public:
        ~CaseWindowExternalDepth() override
        {
            releaseColorRT(mCapture, mCaptureRT);
            releaseColorRT(mPrepassColor, mPrepassRT);
            mWindowDepthRT = nullptr;
            RenderTargetPtr none;
            releaseColorRT(mDepth, none);
        }

        const char *getName() const override { return "K19 window external depth"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;

            RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
            if (rw == nullptr) return T3D_ERR_FAIL;

            mWidth = rw->getDescriptor().Width;
            mHeight = rw->getDescriptor().Height;
            const uint32_t samples = std::max<uint32_t>(rw->getDescriptor().MSAA.Count, 1);
            const uint32_t sampleQuality = (samples > 1) ? rw->getDescriptor().MSAA.Quality : 0u;

            mDepth = T3D_TEXTURE_MGR.createRenderTexture("K19-Depth", mWidth, mHeight,
                PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, samples, sampleQuality, false, kCPUNone);
            mPrepassColor = T3D_TEXTURE_MGR.createRenderTexture("K19-Prepass", mWidth, mHeight,
                PixelFormat::E_PF_R8G8B8A8, 1, samples, sampleQuality, false, kCPUNone);
            mCapture = createColorRT("K19-Capture", mWidth, mHeight, PixelFormat::E_PF_B8G8R8A8, 1, kCPURead);
            if (mDepth == nullptr || mPrepassColor == nullptr || mCapture == nullptr) return T3D_ERR_FAIL;

            mWindowRT = RenderTarget::create(rw);
            mWindowDepthRT = RenderTarget::create(rw, mDepth);
            mPrepassRT = RenderTarget::create(mPrepassColor, mDepth);
            mCaptureRT = RenderTarget::create(mCapture);

            mNearVB = createFullscreenVB(ndcZ(0.25f));
            mMidVB = createFullscreenVB(ndcZ(0.5f));

            DepthStencilDesc write;
            write.DepthWriteEnable = true;
            write.DepthFunc = CompareFunction::kAlwaysPass;
            mDepthWrite = T3D_RENDER_STATE_MGR.loadDepthStencilState(write);

            DepthStencilDesc test;
            test.DepthWriteEnable = false;
            test.DepthFunc = CompareFunction::kLess;
            mDepthTest = T3D_RENDER_STATE_MGR.loadDepthStencilState(test);

            return (mWindowRT && mWindowDepthRT && mPrepassRT && mCaptureRT && mNearVB && mMidVB
                && mDepthWrite && mDepthTest) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            TResult ret = T3D_OK;

            do
            {
                ctx->setRenderTarget(mWindowRT.get());
                mDraw.bindStates(ctx);
                ctx->setViewport(kFullViewport);
                ctx->clearColor(ColorRGB::BLACK);
                ctx->beginPass();
                ctx->setVertexShader(mDraw.vs());
                ctx->setPixelShader(mDraw.whitePS());
                ctx->setViewport(Viewport {0.0f, 0.0f, 0.5f, 1.0f, 0.0f, 1.0f});
                ret = mDraw.draw(ctx);
                ctx->endPass();
                if (T3D_FAILED(ret)) break;

                ctx->setRenderTarget(mPrepassRT.get());
                mDraw.bindStates(ctx);
                ctx->setViewport(kFullViewport);
                ctx->clearColor(ColorRGB::BLACK);
                ctx->clearDepthStencil(1.0f, 0);
                ctx->beginPass();
                ctx->setDepthStencilState(mDepthWrite.get());
                bindVertexBuffer(ctx, mNearVB.get());
                ctx->setVertexShader(mDraw.vs());
                ctx->setPixelShader(mDraw.whitePS());
                ctx->setViewport(Viewport {0.0f, 0.0f, 1.0f, 0.5f, 0.0f, 1.0f});
                ret = mDraw.draw(ctx);
                ctx->endPass();
                if (T3D_FAILED(ret)) break;

                ret = ctx->setRenderTarget(mWindowDepthRT.get());
                if (T3D_FAILED(ret))
                {
                    APP_LOG_DEBUG("[%s] FAILED : setRenderTarget(window + depth) returned %d", getName(), ret);
                    break;
                }
                mDraw.bindStates(ctx);
                ctx->setDepthStencilState(mDepthTest.get());
                bindVertexBuffer(ctx, mMidVB.get());
                ctx->setViewport(kFullViewport);
                ctx->beginPass();
                ctx->setVertexShader(mDraw.vs());
                ctx->setPixelShader(mDraw.greenPS());
                ret = mDraw.draw(ctx);
                ctx->endPass();
                if (T3D_FAILED(ret)) break;

                ret = ctx->blit(mWindowRT.get(), mCaptureRT.get());
                if (T3D_FAILED(ret)) break;

                mHandle = mapColorRT(mCapture.get());
                ret = mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
            } while (false);

            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapColorRT(mCapture.get(), mHandle, data);
            if (T3D_FAILED(ret)) return ret;

            struct Probe { uint32_t x; uint32_t y; PixelClass expect; const char *name; };
            const Probe probes[4] =
            {
                { mWidth / 4,     mHeight / 4,     PixelClass::kWhite, "top-left"     },
                { mWidth * 3 / 4, mHeight / 4,     PixelClass::kBlack, "top-right"    },
                { mWidth / 4,     mHeight * 3 / 4, PixelClass::kGreen, "bottom-left"  },
                { mWidth * 3 / 4, mHeight * 3 / 4, PixelClass::kGreen, "bottom-right" },
            };

            uint32_t bad = 0;
            for (const Probe &probe : probes)
            {
                const uint8_t *p = pixelAt(data, mWidth, mHeight, probe.x, probe.y);
                const PixelClass got = (p != nullptr) ? classifyPixel(p) : PixelClass::kOther;
                if (got != probe.expect)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s quadrant got '%c' expected '%c'",
                        getName(), probe.name, char(got), char(probe.expect));
                    ++bad;
                }
            }
            data.release();
            return (bad == 0) ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        FullscreenDraw          mDraw;
        RenderTargetPtr         mWindowRT;
        RenderTargetPtr         mWindowDepthRT;
        RenderTexturePtr        mDepth;
        RenderTexturePtr        mPrepassColor;
        RenderTargetPtr         mPrepassRT;
        RenderTexturePtr        mCapture;
        RenderTargetPtr         mCaptureRT;
        VertexBufferPtr         mNearVB;
        VertexBufferPtr         mMidVB;
        DepthStencilStatePtr    mDepthWrite;
        DepthStencilStatePtr    mDepthTest;
        uint32_t                mWidth {0};
        uint32_t                mHeight {0};
        ReadbackHandle          mHandle {};
    };


    /**
     * \brief 采样器 BorderColor 的通道顺序：BorderColor 设为纯红，在纹理范围外采样
     * \remarks 64x8 的 RT 分 4 条竖带：Border 采样、纯红对照、纯蓝对照、纹理中心采样（源纹理清成绿色）。
     *          Border 竖带的读回字节必须与纯红对照一致；R/B 被交换时会与纯蓝对照一致（D.1.4）。
     *          与对照竖带比字节，不依赖 RT 的字节序。中心采样为绿，确认纹理与采样器确实绑上了。
     */
    class CaseSamplerBorderColor : public ComputeCase
    {
    public:
        ~CaseSamplerBorderColor() override
        {
            releaseColorRT(mSrcTex, mSrcRT);
            releaseColorRT(mDstTex, mDstRT);
        }

        static const uint32_t kWidth = 64;
        static const uint32_t kHeight = 8;
        static const uint32_t kStripes = 4;

        const char *getName() const override { return "K14 sampler border color"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;

            mOutsidePS = ComputeKernel::compileGraphics("SampleOutsidePS", SHADER_STAGE::kPixel,
                sampleOutsidePSSource(), mDummyOutside);
            mCenterPS = ComputeKernel::compileGraphics("SampleCenterPS", SHADER_STAGE::kPixel,
                sampleCenterPSSource(), mDummyCenter);
            mRedPS = ComputeKernel::compileGraphics("SolidRedPS", SHADER_STAGE::kPixel,
                solidRedPSSource(), mDummyRed);
            mBluePS = ComputeKernel::compileGraphics("SolidBluePS", SHADER_STAGE::kPixel,
                solidBluePSSource(), mDummyBlue);
            if (mOutsidePS == nullptr || mCenterPS == nullptr || mRedPS == nullptr || mBluePS == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            SamplerDesc desc;
            desc.MinFilter = FilterOptions::kPoint;
            desc.MagFilter = FilterOptions::kPoint;
            desc.MipFilter = FilterOptions::kPoint;
            desc.AddressU = TextureAddressMode::kBorder;
            desc.AddressV = TextureAddressMode::kBorder;
            desc.AddressW = TextureAddressMode::kBorder;
            desc.BorderColor = ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f);
            mSampler = T3D_RENDER_STATE_MGR.loadSamplerState(desc);

            mSrcTex = createColorRT("K14-Src", 4, 4, PixelFormat::E_PF_R8G8B8A8, 1, kCPUNone, true);
            mDstTex = createColorRT("K14-Dst", kWidth, kHeight, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
            if (mSampler == nullptr || mSrcTex == nullptr || mDstTex == nullptr) return T3D_ERR_FAIL;
            mSrcRT = RenderTarget::create(mSrcTex);
            mDstRT = RenderTarget::create(mDstTex);
            return (mSrcRT && mDstRT) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            ctx->setRenderTarget(mSrcRT.get());
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::GREEN);

            ctx->setRenderTarget(mDstRT.get());
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->beginPass();

            PixelBuffers textures;
            textures.push_back(mSrcTex->getPixelBuffer());
            Samplers samplers;
            samplers.push_back(mSampler);

            ShaderVariant *const stripePS[kStripes] = { mOutsidePS.get(), mRedPS.get(), mBluePS.get(), mCenterPS.get() };
            TResult ret = T3D_OK;
            ctx->setVertexShader(mDraw.vs());
            for (uint32_t s = 0; s < kStripes && T3D_SUCCEEDED(ret); ++s)
            {
                ctx->setPixelShader(stripePS[s]);
                ctx->setPSPixelBuffers(0, textures);
                ctx->setPSSamplers(0, samplers);
                ctx->setViewport(stripe(s));
                ret = mDraw.draw(ctx);
            }

            ctx->endPass();

            if (T3D_SUCCEEDED(ret))
            {
                mHandle = mapColorRT(mDstTex.get());
                ret = mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapColorRT(mDstTex.get(), mHandle, data);
            if (T3D_FAILED(ret)) return ret;

            enum { kOutside = 0, kRed, kBlue, kCenter };
            const char *names[kStripes] = { "border", "red control", "blue control", "center" };
            const uint32_t stripeW = kWidth / kStripes;

            // 每条竖带取内部第一个像素作代表，再要求竖带内部所有像素与之一致
            uint8_t rep[kStripes][4] = {};
            bool uniform = true;
            for (uint32_t s = 0; s < kStripes; ++s)
            {
                const uint32_t x0 = s * stripeW + 2;
                const uint32_t x1 = (s + 1) * stripeW - 2;
                const uint8_t *first = pixelAt(data, kWidth, kHeight, x0, 0);
                if (first == nullptr)
                {
                    data.release();
                    return T3D_ERR_FAIL;
                }
                memcpy(rep[s], first, 4);
                for (uint32_t y = 0; y < kHeight; ++y)
                {
                    for (uint32_t x = x0; x < x1; ++x)
                    {
                        if (!samePixel(pixelAt(data, kWidth, kHeight, x, y), rep[s]))
                        {
                            if (uniform)
                            {
                                APP_LOG_DEBUG("[%s] FAILED : %s stripe is not uniform at (%u, %u)", getName(), names[s], x, y);
                            }
                            uniform = false;
                        }
                    }
                }
            }
            data.release();
            if (!uniform) return T3D_ERR_FAIL;

            if (samePixel(rep[kRed], rep[kBlue]))
            {
                APP_LOG_DEBUG("[%s] FAILED : red and blue controls read back identical %s", getName(), hex(rep[kRed]).c_str());
                return T3D_ERR_FAIL;
            }
            if (classifyPixel(rep[kCenter]) != PixelClass::kGreen)
            {
                APP_LOG_DEBUG("[%s] FAILED : center sample got %s expected green, texture or sampler not bound",
                    getName(), hex(rep[kCenter]).c_str());
                return T3D_ERR_FAIL;
            }
            if (samePixel(rep[kOutside], rep[kRed]))
            {
                return T3D_OK;
            }
            if (samePixel(rep[kOutside], rep[kBlue]))
            {
                APP_LOG_DEBUG("[%s] FAILED : border sample matches the blue control, BorderColor R/B are swapped", getName());
            }
            else
            {
                APP_LOG_DEBUG("[%s] FAILED : border sample got %s, red control %s, blue control %s", getName(),
                    hex(rep[kOutside]).c_str(), hex(rep[kRed]).c_str(), hex(rep[kBlue]).c_str());
            }
            return T3D_ERR_FAIL;
        }

    private:
        static Viewport stripe(uint32_t index)
        {
            const Real w = Real(1) / Real(kStripes);
            return Viewport {w * Real(index), 0.0f, w, 1.0f, 0.0f, 1.0f};
        }

        static bool samePixel(const uint8_t *a, const uint8_t *b)
        {
            if (a == nullptr || b == nullptr) return false;
            for (int i = 0; i < 4; ++i)
            {
                if (std::abs(int(a[i]) - int(b[i])) > 2) return false;
            }
            return true;
        }

        static String hex(const uint8_t *p)
        {
            char buf[16] = {};
            snprintf(buf, sizeof(buf), "%02X%02X%02X%02X", p[0], p[1], p[2], p[3]);
            return String(buf);
        }

        FullscreenDraw      mDraw;
        ShaderVariantPtr    mOutsidePS;
        ShaderVariantPtr    mCenterPS;
        ShaderVariantPtr    mRedPS;
        ShaderVariantPtr    mBluePS;
        ShaderPtr           mDummyOutside;
        ShaderPtr           mDummyCenter;
        ShaderPtr           mDummyRed;
        ShaderPtr           mDummyBlue;
        SamplerStatePtr     mSampler;
        RenderTexturePtr    mSrcTex;
        RenderTargetPtr     mSrcRT;
        RenderTexturePtr    mDstTex;
        RenderTargetPtr     mDstRT;
        ReadbackHandle      mHandle {};
    };


    /**
     * \brief 深度/模板 RT：四种深度格式各测 shaderReadable = false / true，共 8 组
     * \remarks 每组 64x8 的颜色 RT 外挂该格式的深度 RT，深度清成 0.5，全程不写深度，分 4 条竖带：
     *          竖带 0：深度 0.75 画白，LESS 不通过（黑）。竖带 1：深度 0.25 画绿，通过（绿）。
     *          竖带 2：关深度测试，模板 EQUAL 清屏值画绿（绿）。竖带 3：模板 EQUAL 另一个值画白（黑）。
     *          无模板的格式不画竖带 2、3。shaderReadable 的组再把深度纹理采样到 4x4 的颜色 RT，R 应约为 128。
     *          深度 RT 没建出存储时 FBO / DSV 无效，竖带 1 读回不是绿：GL 的 D32FS8 曾因像素类型映射错误
     *          创建失败（E.1.2），D3D11 的 D32FS8 + shaderReadable 曾用视图格式建资源而失败。
     */
    class CaseDepthStencilFormats : public ComputeCase
    {
    public:
        ~CaseDepthStencilFormats() override
        {
            for (Group &g : mGroups)
            {
                RenderTargetPtr none;
                releaseColorRT(g.color, g.rt);
                releaseColorRT(g.depth, none);
                releaseColorRT(g.sample, g.sampleRT);
            }
        }

        static const uint32_t kWidth = 64;
        static const uint32_t kHeight = 8;
        static const uint32_t kStripes = 4;
        static const uint32_t kSampleSize = 4;
        static const uint32_t kStencilClear = 3;

        const char *getName() const override { return "K17 depth stencil formats"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;

            mSamplePS = ComputeKernel::compileGraphics("SampleDepthPS", SHADER_STAGE::kPixel,
                sampleCenterPSSource(), mDummySample);
            if (mSamplePS == nullptr) return T3D_ERR_FAIL;

            // GL 的 NDC 深度是 [-1, 1]，经 glDepthRange(0, 1) 映射到窗口深度；D3D 直接取 z
            mNearVB = createFullscreenVB(ndcZ(0.25f));
            mFarVB = createFullscreenVB(ndcZ(0.75f));

            DepthStencilDesc less;
            less.DepthWriteEnable = false;
            less.DepthFunc = CompareFunction::kLess;
            mDepthLess = T3D_RENDER_STATE_MGR.loadDepthStencilState(less);
            mStencilPass = loadStencilEqual(kStencilClear);
            mStencilFail = loadStencilEqual(kStencilClear + 2);

            SamplerDesc sampler;
            sampler.MinFilter = FilterOptions::kPoint;
            sampler.MagFilter = FilterOptions::kPoint;
            sampler.MipFilter = FilterOptions::kPoint;
            mSampler = T3D_RENDER_STATE_MGR.loadSamplerState(sampler);

            if (!mNearVB || !mFarVB || !mDepthLess || !mStencilPass || !mStencilFail || !mSampler)
            {
                return T3D_ERR_FAIL;
            }

            struct FormatInfo { PixelFormat format; bool hasStencil; const char *name; };
            const FormatInfo formats[] =
            {
                { PixelFormat::E_PF_D24_UNORM_S8_UINT,    true,  "D24S8"  },
                { PixelFormat::E_PF_D32_FLOAT,            false, "D32F"   },
                { PixelFormat::E_PF_D32_FLOAT_S8X24_UINT, true,  "D32FS8" },
                { PixelFormat::E_PF_D16_UNORM,            false, "D16"    },
            };

            for (const FormatInfo &f : formats)
            {
                for (bool readable : { false, true })
                {
                    Group g;
                    g.format = f.format;
                    g.hasStencil = f.hasStencil;
                    g.readable = readable;
                    g.label = String(f.name) + (readable ? " readable" : "");

                    const String prefix = "K17-" + String(f.name) + (readable ? "-R" : "");
                    g.color = createColorRT((prefix + "-Color").c_str(), kWidth, kHeight,
                        PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
                    g.depth = T3D_TEXTURE_MGR.createRenderTexture(prefix + "-Depth", kWidth, kHeight,
                        f.format, 1, 1, 0, readable, kCPUNone);
                    if (g.color == nullptr || g.depth == nullptr)
                    {
                        APP_LOG_DEBUG("[%s] FAILED : %s create render texture failed", getName(), g.label.c_str());
                        mGroups.push_back(std::move(g));
                        return T3D_ERR_FAIL;
                    }
                    g.rt = RenderTarget::create(g.color, g.depth);

                    if (readable)
                    {
                        g.sample = createColorRT((prefix + "-Sample").c_str(), kSampleSize, kSampleSize,
                            PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
                        if (g.sample == nullptr)
                        {
                            mGroups.push_back(std::move(g));
                            return T3D_ERR_FAIL;
                        }
                        g.sampleRT = RenderTarget::create(g.sample);
                    }

                    const bool ok = g.rt != nullptr && (!readable || g.sampleRT != nullptr);
                    mGroups.push_back(std::move(g));
                    if (!ok) return T3D_ERR_FAIL;
                }
            }

            return T3D_OK;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            TResult ret = T3D_OK;
            for (Group &g : mGroups)
            {
                TResult r = recordGroup(ctx, g);
                if (T3D_FAILED(r))
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s record failed", getName(), g.label.c_str());
                    if (T3D_SUCCEEDED(ret)) ret = r;
                }
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            // 每组的 readback 都要 unmap，不能在第一处失败就返回
            uint32_t bad = 0;
            for (Group &g : mGroups)
            {
                if (!verifyStripes(g)) ++bad;
                if (g.readable && !verifySample(g)) ++bad;
            }
            return (bad == 0) ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        struct Group
        {
            PixelFormat         format {PixelFormat::E_PF_UNKNOWN};
            bool                hasStencil {false};
            bool                readable {false};
            String              label;
            RenderTexturePtr    color;
            RenderTexturePtr    depth;
            RenderTargetPtr     rt;
            RenderTexturePtr    sample;
            RenderTargetPtr     sampleRT;
            ReadbackHandle      colorHandle {};
            ReadbackHandle      sampleHandle {};
        };

        static DepthStencilStatePtr loadStencilEqual(uint32_t ref)
        {
            DepthStencilDesc desc;
            desc.DepthTestEnable = false;
            desc.DepthWriteEnable = false;
            desc.StencilEnable = true;
            desc.StencilRef = ref;
            desc.FrontFace.StencilFunc = CompareFunction::kEqual;
            desc.BackFace.StencilFunc = CompareFunction::kEqual;
            return T3D_RENDER_STATE_MGR.loadDepthStencilState(desc);
        }

        static Viewport stripe(uint32_t index)
        {
            const Real w = Real(1) / Real(kStripes);
            return Viewport {w * Real(index), 0.0f, w, 1.0f, 0.0f, 1.0f};
        }

        TResult drawStripe(RHIContext *ctx, uint32_t index, DepthStencilState *state,
            VertexBuffer *vb, ShaderVariant *ps)
        {
            ctx->setDepthStencilState(state);
            bindVertexBuffer(ctx, vb);
            ctx->setPixelShader(ps);
            ctx->setViewport(stripe(index));
            return mDraw.draw(ctx);
        }

        TResult recordGroup(RHIContext *ctx, Group &g)
        {
            ctx->setRenderTarget(g.rt.get());
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            if (g.hasStencil)
            {
                ctx->clearDepthStencil(0.5f, kStencilClear);
            }
            else
            {
                ctx->clearDepth(0.5f);
            }
            ctx->beginPass();
            ctx->setVertexShader(mDraw.vs());

            TResult ret = T3D_OK;
            do
            {
                ret = drawStripe(ctx, 0, mDepthLess.get(), mFarVB.get(), mDraw.whitePS());
                if (T3D_FAILED(ret)) break;
                ret = drawStripe(ctx, 1, mDepthLess.get(), mNearVB.get(), mDraw.greenPS());
                if (T3D_FAILED(ret)) break;
                if (g.hasStencil)
                {
                    ret = drawStripe(ctx, 2, mStencilPass.get(), mNearVB.get(), mDraw.greenPS());
                    if (T3D_FAILED(ret)) break;
                    ret = drawStripe(ctx, 3, mStencilFail.get(), mNearVB.get(), mDraw.whitePS());
                }
            } while (false);
            ctx->endPass();
            if (T3D_FAILED(ret)) return ret;

            g.colorHandle = mapColorRT(g.color.get());
            if (!g.colorHandle.isValid()) return T3D_ERR_FAIL;

            if (!g.readable) return T3D_OK;

            // 换到不带该深度的 RT 再采样，避免同一张深度纹理既是附件又是 SRV
            ctx->setRenderTarget(g.sampleRT.get());
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->beginPass();

            PixelBuffers textures;
            textures.push_back(g.depth->getPixelBuffer());
            Samplers samplers;
            samplers.push_back(mSampler);
            ctx->setVertexShader(mDraw.vs());
            ctx->setPixelShader(mSamplePS.get());
            ctx->setPSPixelBuffers(0, textures);
            ctx->setPSSamplers(0, samplers);
            ret = mDraw.draw(ctx);
            ctx->endPass();
            if (T3D_FAILED(ret)) return ret;

            g.sampleHandle = mapColorRT(g.sample.get());
            return g.sampleHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
        }

        bool verifyStripes(Group &g)
        {
            if (!g.colorHandle.isValid()) return false;

            Buffer data;
            if (T3D_FAILED(unmapColorRT(g.color.get(), g.colorHandle, data))) return false;

            const char *expected = g.hasStencil ? "KGGK" : "KGKK";
            const uint32_t stripeW = kWidth / kStripes;
            char got[kStripes + 1] = {};
            uint32_t bad = 0;
            for (uint32_t s = 0; s < kStripes; ++s)
            {
                // 只看竖带内部，避开相邻竖带的边界像素
                const uint32_t x0 = s * stripeW + 2;
                const uint32_t x1 = (s + 1) * stripeW - 2;
                got[s] = '?';
                for (uint32_t y = 0; y < kHeight; ++y)
                {
                    for (uint32_t x = x0; x < x1; ++x)
                    {
                        const uint8_t *p = pixelAt(data, kWidth, kHeight, x, y);
                        const PixelClass c = (p != nullptr) ? classifyPixel(p) : PixelClass::kOther;
                        if (x == x0 && y == 0) got[s] = char(c);
                        if (char(c) != expected[s]) ++bad;
                    }
                }
            }
            data.release();

            if (bad != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : %s stripes got \"%s\" expected \"%s\" (%u pixels mismatch)",
                    getName(), g.label.c_str(), got, expected, bad);
                return false;
            }
            return true;
        }

        bool verifySample(Group &g)
        {
            if (!g.sampleHandle.isValid()) return false;

            Buffer data;
            if (T3D_FAILED(unmapColorRT(g.sample.get(), g.sampleHandle, data))) return false;

            const uint8_t *p = pixelAt(data, kSampleSize, kSampleSize, kSampleSize / 2, kSampleSize / 2);
            const int red = (p != nullptr) ? int(p[0]) : -1;
            data.release();

            if (std::abs(red - 128) > 4)
            {
                APP_LOG_DEBUG("[%s] FAILED : %s sampled depth R = %d expected about 128 (depth 0.5)",
                    getName(), g.label.c_str(), red);
                return false;
            }
            return true;
        }

        FullscreenDraw          mDraw;
        ShaderVariantPtr        mSamplePS;
        ShaderPtr               mDummySample;
        VertexBufferPtr         mNearVB;
        VertexBufferPtr         mFarVB;
        DepthStencilStatePtr    mDepthLess;
        DepthStencilStatePtr    mStencilPass;
        DepthStencilStatePtr    mStencilFail;
        SamplerStatePtr         mSampler;
        std::vector<Group>      mGroups;
    };


    /**
     * \brief VS 与 PS 同时采样：两个阶段各在自己的 t0 / s0 上绑一张不同的纹理
     * \remarks VS 的 t0 清成绿，PS 的 t0 清成红，PS 输出 (PS 纹理的 R, VS 纹理的 G, 0)，两张都读对才是黄色。
     *          竖带 0 先绑 VS 再绑 PS，竖带 1 反过来。GL 的纹理单元由各阶段共享，后端曾把各阶段的
     *          t# 直接当作纹理单元号，后绑的覆盖先绑的，竖带 0 读回红、竖带 1 读回绿（E.1.3）。
     */
    class CaseCrossStageTextures : public ComputeCase
    {
    public:
        ~CaseCrossStageTextures() override
        {
            releaseColorRT(mVSTex, mVSRT);
            releaseColorRT(mPSTex, mPSRT);
            releaseColorRT(mDstTex, mDstRT);
        }

        static const uint32_t kWidth = 32;
        static const uint32_t kHeight = 8;
        static const uint32_t kStripes = 2;

        const char *getName() const override { return "K18 cross stage textures"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;

            mSampleVS = ComputeKernel::compileGraphics("SampleTextureVS", SHADER_STAGE::kVertex,
                sampleTextureVSSource(), mDummyVS);
            mCombinePS = ComputeKernel::compileGraphics("CombineStageTexturesPS", SHADER_STAGE::kPixel,
                combineStageTexturesPSSource(), mDummyPS);
            if (mSampleVS == nullptr || mCombinePS == nullptr) return T3D_ERR_FAIL;

            SamplerDesc desc;
            desc.MinFilter = FilterOptions::kPoint;
            desc.MagFilter = FilterOptions::kPoint;
            desc.MipFilter = FilterOptions::kPoint;
            mSampler = T3D_RENDER_STATE_MGR.loadSamplerState(desc);

            mVSTex = createColorRT("K18-VS", 4, 4, PixelFormat::E_PF_R8G8B8A8, 1, kCPUNone, true);
            mPSTex = createColorRT("K18-PS", 4, 4, PixelFormat::E_PF_R8G8B8A8, 1, kCPUNone, true);
            mDstTex = createColorRT("K18-Dst", kWidth, kHeight, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
            if (mSampler == nullptr || mVSTex == nullptr || mPSTex == nullptr || mDstTex == nullptr)
            {
                return T3D_ERR_FAIL;
            }
            mVSRT = RenderTarget::create(mVSTex);
            mPSRT = RenderTarget::create(mPSTex);
            mDstRT = RenderTarget::create(mDstTex);
            return (mVSRT && mPSRT && mDstRT) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            ctx->setRenderTarget(mVSRT.get());
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::GREEN);

            ctx->setRenderTarget(mPSRT.get());
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::RED);

            ctx->setRenderTarget(mDstRT.get());
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->beginPass();

            PixelBuffers vsTextures;
            vsTextures.push_back(mVSTex->getPixelBuffer());
            PixelBuffers psTextures;
            psTextures.push_back(mPSTex->getPixelBuffer());
            Samplers samplers;
            samplers.push_back(mSampler);

            ctx->setVertexShader(mSampleVS.get());
            ctx->setPixelShader(mCombinePS.get());

            TResult ret = T3D_OK;
            for (uint32_t s = 0; s < kStripes && T3D_SUCCEEDED(ret); ++s)
            {
                if (s == 0)
                {
                    ctx->setVSPixelBuffers(0, vsTextures);
                    ctx->setVSSamplers(0, samplers);
                    ctx->setPSPixelBuffers(0, psTextures);
                    ctx->setPSSamplers(0, samplers);
                }
                else
                {
                    ctx->setPSPixelBuffers(0, psTextures);
                    ctx->setPSSamplers(0, samplers);
                    ctx->setVSPixelBuffers(0, vsTextures);
                    ctx->setVSSamplers(0, samplers);
                }
                ctx->setViewport(stripe(s));
                ret = mDraw.draw(ctx);
            }

            ctx->endPass();

            if (T3D_SUCCEEDED(ret))
            {
                mHandle = mapColorRT(mDstTex.get());
                ret = mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapColorRT(mDstTex.get(), mHandle, data);
            if (T3D_FAILED(ret)) return ret;

            const char *names[kStripes] = { "VS bound first", "PS bound first" };
            const uint32_t stripeW = kWidth / kStripes;
            uint32_t bad = 0;
            for (uint32_t s = 0; s < kStripes; ++s)
            {
                const uint32_t x0 = s * stripeW + 2;
                const uint32_t x1 = (s + 1) * stripeW - 2;
                bool reported = false;
                for (uint32_t y = 0; y < kHeight; ++y)
                {
                    for (uint32_t x = x0; x < x1; ++x)
                    {
                        const uint8_t *p = pixelAt(data, kWidth, kHeight, x, y);
                        if (p != nullptr && isYellow(p)) continue;

                        ++bad;
                        if (!reported)
                        {
                            reported = true;
                            if (p == nullptr)
                            {
                                APP_LOG_DEBUG("[%s] FAILED : %s stripe, readback row pitch too small", getName(), names[s]);
                            }
                            else
                            {
                                APP_LOG_DEBUG("[%s] FAILED : %s stripe got %02X%02X%02X at (%u, %u) expected FFFF00 "
                                    "(R from PS texture, G from VS texture)", getName(), names[s], p[0], p[1], p[2], x, y);
                            }
                        }
                    }
                }
            }
            data.release();
            return (bad == 0) ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        static Viewport stripe(uint32_t index)
        {
            const Real w = Real(1) / Real(kStripes);
            return Viewport {w * Real(index), 0.0f, w, 1.0f, 0.0f, 1.0f};
        }

        static bool isYellow(const uint8_t *p)
        {
            return p[0] >= 250 && p[1] >= 250 && p[2] <= 5;
        }

        FullscreenDraw      mDraw;
        ShaderVariantPtr    mSampleVS;
        ShaderVariantPtr    mCombinePS;
        ShaderPtr           mDummyVS;
        ShaderPtr           mDummyPS;
        SamplerStatePtr     mSampler;
        RenderTexturePtr    mVSTex;
        RenderTargetPtr     mVSRT;
        RenderTexturePtr    mPSTex;
        RenderTargetPtr     mPSRT;
        RenderTexturePtr    mDstTex;
        RenderTargetPtr     mDstRT;
        ReadbackHandle      mHandle {};
    };


    /**
     * \brief 非 RT 的 MSAA 纹理：4x 的 Texture2DMS 与 3 层 Texture2DMSArray，在 PS 里查询维度
     * \remarks 纹理不带初始数据，PS 只用 GetDimensions / textureSize + textureSamples 把
     *          (采样数, 宽, 高, 层数) 编码进颜色，两条竖带分别对应单张与数组。
     *          GL4 曾忽略非 RT 纹理的 sampleDesc，建成单采样纹理，sampler2DMS 读到的采样数为 0；
     *          D3D11 曾给 MSAA 纹理建 TEXTURE2D 维度的 SRV，创建失败（E.1.5）。
     */
    class CaseMsaaTexture : public ComputeCase
    {
    public:
        ~CaseMsaaTexture() override
        {
            releaseColorRT(mDstTex, mDstRT);
        }

        static const uint32_t kWidth = 32;
        static const uint32_t kHeight = 8;
        static const uint32_t kStripes = 2;
        static const uint32_t kTexWidth = 16;
        static const uint32_t kTexHeight = 8;
        static const uint32_t kSamples = 4;
        static const uint32_t kLayers = 3;

        const char *getName() const override { return "K20 MSAA texture"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;

            mInfoPS = ComputeKernel::compileGraphics("MsaaTextureInfoPS", SHADER_STAGE::kPixel,
                msaaTextureInfoPSSource(), mDummyInfo);
            mArrayInfoPS = ComputeKernel::compileGraphics("MsaaArrayTextureInfoPS", SHADER_STAGE::kPixel,
                msaaArrayTextureInfoPSSource(), mDummyArrayInfo);
            if (mInfoPS == nullptr || mArrayInfoPS == nullptr) return T3D_ERR_FAIL;

            // PixelBuffer 只保存描述的指针，缓存里的对象可能活得比本用例久，描述用静态存储
            static PixelBuffer2DDesc sDesc = makeDesc(1);
            static PixelBuffer2DDesc sArrayDesc = makeDesc(kLayers);
            mTex = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&sDesc, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
            mArrayTex = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&sArrayDesc, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
            if (mTex == nullptr || mTex->getRHIResource() == nullptr
                || mArrayTex == nullptr || mArrayTex->getRHIResource() == nullptr)
            {
                APP_LOG_DEBUG("[%s] FAILED : cannot create %ux MSAA texture", getName(), kSamples);
                return T3D_ERR_FAIL;
            }

            mDstTex = createColorRT("K20-Dst", kWidth, kHeight, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
            if (mDstTex == nullptr) return T3D_ERR_FAIL;
            mDstRT = RenderTarget::create(mDstTex);
            return mDstRT ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            ctx->setRenderTarget(mDstRT.get());
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->beginPass();
            ctx->setVertexShader(mDraw.vs());

            ShaderVariant *const stripePS[kStripes] = { mInfoPS.get(), mArrayInfoPS.get() };
            PixelBuffer2D *const stripeTex[kStripes] = { mTex.get(), mArrayTex.get() };
            TResult ret = T3D_OK;
            for (uint32_t s = 0; s < kStripes && T3D_SUCCEEDED(ret); ++s)
            {
                PixelBuffers textures;
                textures.push_back(PixelBufferPtr(stripeTex[s]));
                ctx->setPixelShader(stripePS[s]);
                ctx->setPSPixelBuffers(0, textures);
                ctx->setViewport(stripe(s));
                ret = mDraw.draw(ctx);
            }

            ctx->endPass();

            if (T3D_SUCCEEDED(ret))
            {
                mHandle = mapColorRT(mDstTex.get());
                ret = mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapColorRT(mDstTex.get(), mHandle, data);
            if (T3D_FAILED(ret)) return ret;

            const char *names[kStripes] = { "Texture2DMS", "Texture2DMSArray" };
            const uint32_t expectedLayers[kStripes] = { 0, kLayers };
            const uint32_t stripeW = kWidth / kStripes;
            uint32_t bad = 0;
            for (uint32_t s = 0; s < kStripes; ++s)
            {
                // 每条竖带取中心一个像素即可，整条竖带输出的是同一个常量
                const uint8_t *p = pixelAt(data, kWidth, kHeight, s * stripeW + stripeW / 2, kHeight / 2);
                if (p == nullptr)
                {
                    APP_LOG_DEBUG("[%s] FAILED : readback row pitch too small", getName());
                    ++bad;
                    break;
                }

                const uint32_t samples = decode(p[0], 8);
                const uint32_t w = decode(p[1], 64);
                const uint32_t h = decode(p[2], 64);
                const uint32_t layers = (expectedLayers[s] != 0) ? decode(p[3], 8) : 0;
                if (samples != kSamples || w != kTexWidth || h != kTexHeight || layers != expectedLayers[s])
                {
                    ++bad;
                    APP_LOG_DEBUG("[%s] FAILED : %s got samples=%u size=%ux%u layers=%u, expected samples=%u size=%ux%u layers=%u",
                        getName(), names[s], samples, w, h, layers, kSamples, kTexWidth, kTexHeight, expectedLayers[s]);
                }
            }
            data.release();
            return (bad == 0) ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        static PixelBuffer2DDesc makeDesc(uint32_t arraySize)
        {
            PixelBuffer2DDesc desc;
            desc.width = kTexWidth;
            desc.height = kTexHeight;
            desc.mipmaps = 1;
            desc.arraySize = arraySize;
            desc.format = PixelFormat::E_PF_R8G8B8A8;
            desc.sampleDesc.Count = kSamples;
            desc.sampleDesc.Quality = 0;
            desc.gpuAccess = kGPUShaderResource;
            return desc;
        }

        static Viewport stripe(uint32_t index)
        {
            const Real w = Real(1) / Real(kStripes);
            return Viewport {w * Real(index), 0.0f, w, 1.0f, 0.0f, 1.0f};
        }

        /// 着色器把整数除以 scale 写进 UNORM8，这里还原回整数
        static uint32_t decode(uint8_t v, uint32_t scale)
        {
            return static_cast<uint32_t>(std::lround(double(v) * double(scale) / 255.0));
        }

        FullscreenDraw      mDraw;
        ShaderVariantPtr    mInfoPS;
        ShaderVariantPtr    mArrayInfoPS;
        ShaderPtr           mDummyInfo;
        ShaderPtr           mDummyArrayInfo;
        PixelBuffer2DPtr    mTex;
        PixelBuffer2DPtr    mArrayTex;
        RenderTexturePtr    mDstTex;
        RenderTargetPtr     mDstRT;
        ReadbackHandle      mHandle {};
    };


    /**
     * \brief 引擎层 RenderTexture 带 kGPUUnorderedAccess，交替作为渲染目标与 compute UAV
     * \remarks 用 TextureManager::createRenderTexture 的 gpuAccess 参数建 32x32 的 RT，resize 到 64x64
     *          （后端重建资源时要保留 UAV），再依次：作为渲染目标清白；作为 UAV 由 compute 把
     *          (x, y, 128, 255) 写进上半部分的行；再作为渲染目标在左半屏画绿。
     *          期望左半绿、右上为 compute 图案、右下保持白色，覆盖 RT → UAV → RT 两个方向的切换（E.1.6）。
     */
    class CaseRenderTextureUAVTarget : public ComputeCase
    {
    public:
        ~CaseRenderTextureUAVTarget() override
        {
            releaseColorRT(mTex, mRT);
        }

        static const uint32_t kInitSize = 32;
        static const uint32_t kSize = 64;
        static const uint32_t kHalf = kSize / 2;

        const char *getName() const override { return "K22 render texture UAV as render target"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedCompute | kNeedUnorderedAccess | kNeedReadback;
        }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;

            mKernel = ComputeKernel::create("ComputeTextureWrite", textureWriteSource(), 8, 8, 1);
            if (mKernel == nullptr) return T3D_ERR_FAIL;

            mTex = T3D_TEXTURE_MGR.createRenderTexture("K22-RT", kInitSize, kInitSize, PixelFormat::E_PF_R8G8B8A8,
                1, 1, 0, false, kCPURead, kGPUUnorderedAccess);
            if (mTex == nullptr || mTex->getPixelBuffer() == nullptr) return T3D_ERR_FAIL;
            if ((mTex->getPixelBuffer()->getGPUAccess() & kGPUUnorderedAccess) == 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : render texture lost kGPUUnorderedAccess", getName());
                return T3D_ERR_FAIL;
            }

            if (T3D_FAILED(mTex->resize(kSize, kSize))) return T3D_ERR_FAIL;

            mRT = RenderTarget::create(mTex);
            return mRT ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            ctx->setRenderTarget(mRT.get());
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::WHITE);
            // D3D11 不允许同一资源同时作为 RTV 与 CS UAV 绑定
            ctx->resetRenderTarget();

            TResult ret = ctx->setComputeShader(mKernel->getVariant());
            if (T3D_FAILED(ret)) return ret;
            UnorderedAccessBuffers uavs;
            uavs.push_back(RenderBufferPtr(mTex->getPixelBuffer()));
            ret = ctx->setCSUnorderedAccessBuffers(0, uavs);
            if (T3D_FAILED(ret)) return ret;
            ret = mKernel->dispatchThreads(kSize, kHalf);
            if (T3D_FAILED(ret)) return ret;
            ctx->uavBarrier(uavs);
            UnorderedAccessBuffers unbind;
            unbind.push_back(nullptr);
            ctx->setCSUnorderedAccessBuffers(0, unbind);
            ctx->setComputeShader(nullptr);

            ctx->setRenderTarget(mRT.get());
            mDraw.bindStates(ctx);
            ctx->setViewport(Viewport {0.0f, 0.0f, 0.5f, 1.0f, 0.0f, 1.0f});
            ctx->beginPass();
            ctx->setVertexShader(mDraw.vs());
            ctx->setPixelShader(mDraw.greenPS());
            ret = mDraw.draw(ctx);
            ctx->endPass();

            if (T3D_SUCCEEDED(ret))
            {
                mHandle = mapColorRT(mTex.get());
                ret = mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapColorRT(mTex.get(), mHandle, data);
            if (T3D_FAILED(ret)) return ret;

            uint32_t badGreen = 0, badPattern = 0, badWhite = 0;
            for (uint32_t y = 0; y < kSize; ++y)
            {
                for (uint32_t x = 0; x < kSize; ++x)
                {
                    const uint8_t *p = pixelAt(data, kSize, kSize, x, y);
                    if (p == nullptr)
                    {
                        APP_LOG_DEBUG("[%s] FAILED : readback row pitch too small", getName());
                        data.release();
                        return T3D_ERR_FAIL;
                    }

                    if (x < kHalf)
                    {
                        badGreen += (classifyPixel(p) != PixelClass::kGreen) ? 1 : 0;
                    }
                    else if (y < kHalf)
                    {
                        const bool match = p[0] == uint8_t(x) && p[1] == uint8_t(y) && p[2] == 128 && p[3] == 255;
                        badPattern += match ? 0 : 1;
                    }
                    else
                    {
                        badWhite += (classifyPixel(p) != PixelClass::kWhite) ? 1 : 0;
                    }
                }
            }

            const uint8_t *tl = pixelAt(data, kSize, kSize, kHalf / 2, kHalf / 2);
            const uint8_t *tr = pixelAt(data, kSize, kSize, kHalf + kHalf / 2, kHalf / 2);
            const uint8_t *br = pixelAt(data, kSize, kSize, kHalf + kHalf / 2, kHalf + kHalf / 2);
            if (badGreen + badPattern + badWhite != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : mismatched green=%u pattern=%u white=%u, "
                    "samples left=(%u,%u,%u,%u) top-right=(%u,%u,%u,%u) bottom-right=(%u,%u,%u,%u)",
                    getName(), badGreen, badPattern, badWhite,
                    tl[0], tl[1], tl[2], tl[3], tr[0], tr[1], tr[2], tr[3], br[0], br[1], br[2], br[3]);
            }
            data.release();
            return (badGreen + badPattern + badWhite == 0) ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        FullscreenDraw      mDraw;
        ComputeKernelPtr    mKernel;
        RenderTexturePtr    mTex;
        RenderTargetPtr     mRT;
        ReadbackHandle      mHandle {};
    };


    /**
     * \brief K23：UAV 槽位越界检查（E.1.7）
     * \remarks 槽位上限取 caps.maxUnorderedAccessSlots（记为 N）。起点为 N、[N-1, N+1) 两个槽、
     *          起点为 UINT32_MAX（加法溢出）三种越界调用都应返回 T3D_ERR_INVALID_PARAM；
     *          在最后一个合法槽 N-1 上绑定、解绑结构化缓冲应返回 T3D_OK，确认检查没有收得过紧。
     *          纹理与带计数器的结构化缓冲分别按 maxImageUnorderedAccessSlots（I）与
     *          maxCounterUnorderedAccessSlots（C）再测一遍：槽 I-1 / C-1 应成功；I / C 小于 N 时，
     *          槽 I / C 虽在 N 以内也应被拒绝（GL4 上 image unit 与 atomic counter 绑定点比 SSBO 少）。
     *          修复前 GL4 对越界调用一律返回 T3D_OK，由驱动报 GL_INVALID_VALUE。
     */
    class CaseUAVSlotRange : public ComputeCase
    {
    public:
        const char *getName() const override { return "K23 UAV slot range"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedCompute | kNeedUnorderedAccess | kNeedStructuredBuffer | kNeedAppendConsume;
        }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            mBuffer = loadSB(StructuredBufferKind::kStructured, sizeof(uint32_t), 64,
                kGPUUnorderedAccess, kCPUNone);
            mCounterBuffer = loadSB(StructuredBufferKind::kStructured, sizeof(uint32_t), 64,
                kGPUUnorderedAccess, kCPUNone, Buffer(), PixelFormat::E_PF_UNKNOWN, true);

            // PixelBuffer 只保存描述的指针，缓存里的对象可能活得比本用例久，描述用静态存储
            static PixelBuffer2DDesc sDesc = []()
            {
                PixelBuffer2DDesc desc;
                desc.width = 4;
                desc.height = 4;
                desc.mipmaps = 1;
                desc.arraySize = 1;
                desc.format = PixelFormat::E_PF_R8G8B8A8;
                desc.gpuAccess = kGPUUnorderedAccess;
                return desc;
            }();
            mTexture = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&sDesc, MemoryType::kVRAM, Usage::kStatic, kCPUNone);

            return (mBuffer != nullptr && mCounterBuffer != nullptr && mTexture != nullptr) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            const RHICapabilities &caps = ctx->getCapabilities();
            const uint32_t maxSlots = caps.maxUnorderedAccessSlots;
            const uint32_t maxImage = caps.maxImageUnorderedAccessSlots;
            const uint32_t maxCounter = caps.maxCounterUnorderedAccessSlots;
            if (maxSlots == 0 || maxImage == 0 || maxCounter == 0 || maxImage > maxSlots || maxCounter > maxSlots)
            {
                APP_LOG_DEBUG("[%s] FAILED : invalid caps, slots=%u image=%u counter=%u",
                    getName(), maxSlots, maxImage, maxCounter);
                return T3D_ERR_FAIL;
            }

            UnorderedAccessBuffers one;
            one.push_back(nullptr);
            UnorderedAccessBuffers two;
            two.push_back(nullptr);
            two.push_back(nullptr);

            mFailures = 0;
            expect(ctx->setCSUnorderedAccessBuffers(maxSlots, one), T3D_ERR_INVALID_PARAM, "start = N");
            expect(ctx->setCSUnorderedAccessBuffers(maxSlots - 1, two), T3D_ERR_INVALID_PARAM, "[N-1, N+1)");
            expect(ctx->setCSUnorderedAccessBuffers(UINT32_MAX, one), T3D_ERR_INVALID_PARAM, "start = UINT32_MAX");

            checkLimit(ctx, mBuffer, maxSlots, maxSlots, "buffer");
            checkLimit(ctx, mTexture, maxImage, maxSlots, "texture");
            checkLimit(ctx, mCounterBuffer, maxCounter, maxSlots, "counter buffer");
            return T3D_OK;
        }

        TResult verify() override
        {
            return mFailures == 0 ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        void expect(TResult got, TResult expected, const char *what)
        {
            if (got != expected)
            {
                APP_LOG_DEBUG("[%s] FAILED : %s returned %d, expected %d", getName(), what, (int)got, (int)expected);
                ++mFailures;
            }
        }

        /// 槽 limit-1 上绑定、解绑应成功；limit 小于 N 时，槽 limit 应被拒绝
        void checkLimit(RHIContext *ctx, const RenderBufferPtr &resource, uint32_t limit, uint32_t maxSlots, const char *what)
        {
            UnorderedAccessBuffers bound;
            bound.push_back(resource);
            UnorderedAccessBuffers unbind;
            unbind.push_back(nullptr);

            char label[96];
            snprintf(label, sizeof(label), "%s bind at slot %u", what, limit - 1);
            expect(ctx->setCSUnorderedAccessBuffers(limit - 1, bound), T3D_OK, label);
            snprintf(label, sizeof(label), "%s unbind at slot %u", what, limit - 1);
            expect(ctx->setCSUnorderedAccessBuffers(limit - 1, unbind), T3D_OK, label);

            if (limit < maxSlots)
            {
                snprintf(label, sizeof(label), "%s bind at slot %u", what, limit);
                expect(ctx->setCSUnorderedAccessBuffers(limit, bound), T3D_ERR_INVALID_PARAM, label);
            }
        }

        StructuredBufferPtr mBuffer;
        StructuredBufferPtr mCounterBuffer;
        PixelBuffer2DPtr    mTexture;
        uint32_t            mFailures {0};
    };


    /**
     * \brief K24：常量缓冲按阶段与槽位绑定，nullptr 解绑（E.2.1）
     * \remarks CS 的 b0 / b1 与 PS 的 b0 用同名 cbuffer（CBSlotA / CBSlotB），GL 只能按名字把 UBO 对到 block 上。
     *          1. 返回码：起点 UINT32_MAX 应返回 T3D_ERR_INVALID_PARAM；槽 13 上绑定、用 nullptr 解绑应返回 T3D_OK。
     *          2. graphics：PS b0 设绿色后，CS 再以 [0, 2) 设同名的 CBSlotA，左竖带期望仍为绿；
     *             PS b0 先用 nullptr 解绑再设白色，右竖带期望为白。
     *          3. compute：PS 的同名 CB 都在 CS 之后设置，再以起点 1 单独替换 CS 的 b1，
     *             期望读回 b0 = (1, 2, 3, 4)、b1 = (9, 10, 11, 12)。
     *          修复前 GL4 把所有阶段的 CB 按名字放进同一张表，后设置的覆盖先设置的：左竖带读到 CS 的值
     *          (1, 2, 3, 4) 截断成白色，compute 的 b0 读到 PS 的白色；D3D11 遇到 nullptr 解引用空指针崩溃。
     */
    class CaseConstantBufferSlots : public ComputeCase
    {
    public:
        ~CaseConstantBufferSlots() override
        {
            releaseColorRT(mTex, mRT);
        }

        static const uint32_t kWidth = 32;
        static const uint32_t kHeight = 8;
        static const uint32_t kStripes = 2;

        const char *getName() const override { return "K24 constant buffer slots"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedCompute | kNeedUnorderedAccess | kNeedStructuredBuffer | kNeedReadback;
        }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;

            mKernel = ComputeKernel::create("ComputeCBSlots", cbSlotsCSSource(), 64);
            mColorPS = ComputeKernel::compileGraphics("CBSlotColorPS", SHADER_STAGE::kPixel,
                cbSlotColorPSSource(), mDummyPS);
            if (mKernel == nullptr || mColorPS == nullptr) return T3D_ERR_FAIL;

            mPSGreen = loadCB("CBSlotA", 0.0f, 1.0f, 0.0f, 1.0f);
            mPSWhite = loadCB("CBSlotA", 1.0f, 1.0f, 1.0f, 1.0f);
            mCSA = loadCB("CBSlotA", 1.0f, 2.0f, 3.0f, 4.0f);
            mCSB = loadCB("CBSlotB", 5.0f, 6.0f, 7.0f, 8.0f);
            mCSB2 = loadCB("CBSlotB", 9.0f, 10.0f, 11.0f, 12.0f);

            mOutput = loadSB(StructuredBufferKind::kStructured, sizeof(float) * 4, 2,
                kGPUUnorderedAccess | kGPUShaderResource, kCPURead);
            mTex = createColorRT("K24-Dst", kWidth, kHeight, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
            if (!mPSGreen || !mPSWhite || !mCSA || !mCSB || !mCSB2 || !mOutput || !mTex)
            {
                return T3D_ERR_FAIL;
            }
            mRT = RenderTarget::create(mTex);
            return mRT ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            mFailures = 0;

            ConstantBuffers unbind;
            unbind.push_back(nullptr);

            expect(ctx->setCSConstantBuffers(UINT32_MAX, list(mCSB)), T3D_ERR_INVALID_PARAM, "CS start = UINT32_MAX");
            expect(ctx->setCSConstantBuffers(13, list(mCSB)), T3D_OK, "CS bind at slot 13");
            expect(ctx->setCSConstantBuffers(13, unbind), T3D_OK, "CS unbind at slot 13");

            ctx->setRenderTarget(mRT.get());
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->beginPass();

            ctx->setVertexShader(mDraw.vs());
            ctx->setPixelShader(mColorPS.get());

            TResult ret = T3D_OK;

            expect(ctx->setPSConstantBuffers(0, list(mPSGreen)), T3D_OK, "PS bind green");
            ConstantBuffers csBuffers;
            csBuffers.push_back(mCSA);
            csBuffers.push_back(mCSB);
            expect(ctx->setCSConstantBuffers(0, csBuffers), T3D_OK, "CS bind [0, 2)");
            ctx->setViewport(stripe(0));
            ret = mDraw.draw(ctx);

            if (T3D_SUCCEEDED(ret))
            {
                expect(ctx->setPSConstantBuffers(0, unbind), T3D_OK, "PS unbind slot 0");
                expect(ctx->setPSConstantBuffers(0, list(mPSWhite)), T3D_OK, "PS bind white");
                ctx->setViewport(stripe(1));
                ret = mDraw.draw(ctx);
            }

            ctx->endPass();

            if (T3D_SUCCEEDED(ret))
            {
                expect(ctx->setCSConstantBuffers(1, list(mCSB2)), T3D_OK, "CS replace slot 1");
                ret = ctx->setComputeShader(mKernel->getVariant());
            }

            UnorderedAccessBuffers uavs;
            uavs.push_back(mOutput);
            if (T3D_SUCCEEDED(ret))
            {
                ret = ctx->setCSUnorderedAccessBuffers(uavSlot(0, 0), uavs);
            }
            if (T3D_SUCCEEDED(ret))
            {
                ret = mKernel->dispatchThreads(2);
            }
            if (T3D_SUCCEEDED(ret))
            {
                ctx->uavBarrier(uavs);
                ctx->setComputeShader(nullptr);

                mRTHandle = mapColorRT(mTex.get());
                ret = mapWhole(mOutput.get(), mSBHandle);
                if (T3D_SUCCEEDED(ret) && !mRTHandle.isValid())
                {
                    ret = T3D_ERR_FAIL;
                }
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer pixels;
            TResult ret = unmapColorRT(mTex.get(), mRTHandle, pixels);
            if (T3D_FAILED(ret)) return ret;

            const char *names[kStripes] = { "PS green after CS same name", "PS white after nullptr unbind" };
            const PixelClass expected[kStripes] = { PixelClass::kGreen, PixelClass::kWhite };
            const uint32_t stripeW = kWidth / kStripes;
            for (uint32_t s = 0; s < kStripes; ++s)
            {
                bool reported = false;
                for (uint32_t y = 0; y < kHeight && !reported; ++y)
                {
                    for (uint32_t x = s * stripeW + 2; x < (s + 1) * stripeW - 2; ++x)
                    {
                        const uint8_t *p = pixelAt(pixels, kWidth, kHeight, x, y);
                        if (p != nullptr && classifyPixel(p) == expected[s]) continue;

                        ++mFailures;
                        reported = true;
                        if (p == nullptr)
                        {
                            APP_LOG_DEBUG("[%s] FAILED : %s stripe, readback row pitch too small", getName(), names[s]);
                        }
                        else
                        {
                            APP_LOG_DEBUG("[%s] FAILED : %s stripe got %02X%02X%02X at (%u, %u) expected %c",
                                getName(), names[s], p[0], p[1], p[2], x, y, (char)expected[s]);
                        }
                        break;
                    }
                }
            }
            pixels.release();

            Buffer data;
            ret = unmapCheckSize(mOutput.get(), mSBHandle, data, sizeof(float) * 4 * 2);
            if (T3D_FAILED(ret)) return ret;

            const float *out = reinterpret_cast<const float *>(data.Data);
            const float expectCS[2][4] = { { 1, 2, 3, 4 }, { 9, 10, 11, 12 } };
            const char *slots[2] = { "b0", "b1" };
            for (uint32_t i = 0; i < 2; ++i)
            {
                const float *v = out + i * 4;
                if (v[0] != expectCS[i][0] || v[1] != expectCS[i][1] || v[2] != expectCS[i][2] || v[3] != expectCS[i][3])
                {
                    APP_LOG_DEBUG("[%s] FAILED : CS %s got (%g, %g, %g, %g) expected (%g, %g, %g, %g)",
                        getName(), slots[i], v[0], v[1], v[2], v[3],
                        expectCS[i][0], expectCS[i][1], expectCS[i][2], expectCS[i][3]);
                    ++mFailures;
                }
            }
            data.release();

            return mFailures == 0 ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        static Viewport stripe(uint32_t index)
        {
            const Real w = Real(1) / Real(kStripes);
            return Viewport {w * Real(index), 0.0f, w, 1.0f, 0.0f, 1.0f};
        }

        static ConstantBufferPtr loadCB(const char *name, float x, float y, float z, float w)
        {
            const float value[4] = { x, y, z, w };
            Buffer cb = allocBytes(sizeof(value));
            memcpy(cb.Data, value, sizeof(value));
            ConstantBufferPtr buffer = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(name, 0, cb,
                MemoryType::kBoth, Usage::kDynamic, kCPUWrite);
            cb.release();
            return buffer;
        }

        static ConstantBuffers list(const ConstantBufferPtr &buffer)
        {
            ConstantBuffers buffers;
            buffers.push_back(buffer);
            return buffers;
        }

        void expect(TResult got, TResult expected, const char *what)
        {
            if (got != expected)
            {
                APP_LOG_DEBUG("[%s] FAILED : %s returned %d, expected %d", getName(), what, (int)got, (int)expected);
                ++mFailures;
            }
        }

        FullscreenDraw      mDraw;
        ComputeKernelPtr    mKernel;
        ShaderVariantPtr    mColorPS;
        ShaderPtr           mDummyPS;
        ConstantBufferPtr   mPSGreen;
        ConstantBufferPtr   mPSWhite;
        ConstantBufferPtr   mCSA;
        ConstantBufferPtr   mCSB;
        ConstantBufferPtr   mCSB2;
        StructuredBufferPtr mOutput;
        RenderTexturePtr    mTex;
        RenderTargetPtr     mRT;
        ReadbackHandle      mRTHandle {};
        ReadbackHandle      mSBHandle {};
        uint32_t            mFailures {0};
    };


    /**
     * \brief K25：同一张纹理配两个采样器（E.2.2）
     * \remarks 2x1 的纹理左黑右白，PS 用 s0、s1 两个采样器在 u = 0.375 处采样 t0，R 取 s0、G 取 s1。
     *          点采样落在左边的黑色纹素上得 0，线性采样在两个纹素中心之间按 0.25 插值得约 64。
     *          竖带 0 绑 [点, 线性]，期望 (0, 64)；竖带 1 绑 [线性, 点]，期望 (64, 0)，确认采样器按槽位对应而不是按顺序。
     *          GL 只有合并采样器，一个纹理单元只能挂一个 sampler object。修复前 GL4 的反射按纹理名建参数，
     *          两个合并采样器写同一个参数，纹理槽位被后者改成 1，两个 uniform 都指到没有绑纹理的单元，两条竖带均读回 (0, 0)。
     */
    class CaseTwoSamplersOneTexture : public ComputeCase
    {
    public:
        ~CaseTwoSamplersOneTexture() override
        {
            releaseColorRT(mSrcTex, mSrcRT);
            releaseColorRT(mDstTex, mDstRT);
        }

        static const uint32_t kWidth = 32;
        static const uint32_t kHeight = 8;
        static const uint32_t kStripes = 2;

        const char *getName() const override { return "K25 two samplers one texture"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;

            mSamplePS = ComputeKernel::compileGraphics("TwoSamplersPS", SHADER_STAGE::kPixel,
                twoSamplersPSSource(), mDummyPS);
            if (mSamplePS == nullptr) return T3D_ERR_FAIL;

            SamplerDesc desc;
            desc.AddressU = TextureAddressMode::kClamp;
            desc.AddressV = TextureAddressMode::kClamp;
            desc.AddressW = TextureAddressMode::kClamp;
            desc.MipFilter = FilterOptions::kPoint;
            desc.MinFilter = FilterOptions::kPoint;
            desc.MagFilter = FilterOptions::kPoint;
            mPoint = T3D_RENDER_STATE_MGR.loadSamplerState(desc);
            desc.MinFilter = FilterOptions::kLinear;
            desc.MagFilter = FilterOptions::kLinear;
            mLinear = T3D_RENDER_STATE_MGR.loadSamplerState(desc);

            mSrcTex = createColorRT("K25-Src", 2, 1, PixelFormat::E_PF_R8G8B8A8, 1, kCPUNone, true);
            mDstTex = createColorRT("K25-Dst", kWidth, kHeight, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
            if (mPoint == nullptr || mLinear == nullptr || mSrcTex == nullptr || mDstTex == nullptr)
            {
                return T3D_ERR_FAIL;
            }
            mSrcRT = RenderTarget::create(mSrcTex);
            mDstRT = RenderTarget::create(mDstTex);
            return (mSrcRT && mDstRT) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            // 源纹理：清黑后在右半边画白，得到左黑右白两个纹素
            ctx->setRenderTarget(mSrcRT.get());
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->setVertexShader(mDraw.vs());
            ctx->setPixelShader(mDraw.whitePS());
            ctx->setViewport(Viewport {0.5f, 0.0f, 0.5f, 1.0f, 0.0f, 1.0f});
            TResult ret = mDraw.draw(ctx);

            ctx->setRenderTarget(mDstRT.get());
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->beginPass();

            PixelBuffers textures;
            textures.push_back(mSrcTex->getPixelBuffer());
            ctx->setPixelShader(mSamplePS.get());
            ctx->setPSPixelBuffers(0, textures);

            for (uint32_t s = 0; s < kStripes && T3D_SUCCEEDED(ret); ++s)
            {
                Samplers samplers;
                samplers.push_back(s == 0 ? mPoint : mLinear);
                samplers.push_back(s == 0 ? mLinear : mPoint);
                ctx->setPSSamplers(0, samplers);
                ctx->setViewport(stripe(s));
                ret = mDraw.draw(ctx);
            }

            ctx->endPass();

            if (T3D_SUCCEEDED(ret))
            {
                mHandle = mapColorRT(mDstTex.get());
                ret = mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapColorRT(mDstTex.get(), mHandle, data);
            if (T3D_FAILED(ret)) return ret;

            const char *names[kStripes] = { "[point, linear]", "[linear, point]" };
            const int expected[kStripes][2] = { { 0, 64 }, { 64, 0 } };
            const uint32_t stripeW = kWidth / kStripes;
            uint32_t bad = 0;
            for (uint32_t s = 0; s < kStripes; ++s)
            {
                bool reported = false;
                for (uint32_t y = 0; y < kHeight; ++y)
                {
                    for (uint32_t x = s * stripeW + 2; x < (s + 1) * stripeW - 2; ++x)
                    {
                        const uint8_t *p = pixelAt(data, kWidth, kHeight, x, y);
                        if (p != nullptr && std::abs(int(p[0]) - expected[s][0]) <= 8
                            && std::abs(int(p[1]) - expected[s][1]) <= 8)
                        {
                            continue;
                        }

                        ++bad;
                        if (!reported)
                        {
                            reported = true;
                            if (p == nullptr)
                            {
                                APP_LOG_DEBUG("[%s] FAILED : %s stripe, readback row pitch too small", getName(), names[s]);
                            }
                            else
                            {
                                APP_LOG_DEBUG("[%s] FAILED : samplers %s got (R %d, G %d) at (%u, %u) expected about (%d, %d)",
                                    getName(), names[s], int(p[0]), int(p[1]), x, y, expected[s][0], expected[s][1]);
                            }
                        }
                    }
                }
            }
            data.release();

            return bad == 0 ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        static Viewport stripe(uint32_t index)
        {
            const Real w = Real(1) / Real(kStripes);
            return Viewport {w * Real(index), 0.0f, w, 1.0f, 0.0f, 1.0f};
        }

        FullscreenDraw      mDraw;
        ShaderVariantPtr    mSamplePS;
        ShaderPtr           mDummyPS;
        SamplerStatePtr     mPoint;
        SamplerStatePtr     mLinear;
        RenderTexturePtr    mSrcTex;
        RenderTargetPtr     mSrcRT;
        RenderTexturePtr    mDstTex;
        RenderTargetPtr     mDstRT;
        ReadbackHandle      mHandle {};
    };


    /**
     * \brief K26：槽位按 HLSL 寄存器号编号，与声明和使用的顺序无关
     * \remarks t0 左黑右白、t1 左白右黑，s0 点采样、s1 线性，都是 2x1、Clamp。PS 先用 t1 + s1，再用 t0 + s0，
     *          最后对 t0 做 Load(1, 0)，三个结果写到 R、G、B，调用方按寄存器号绑定。
     *          期望 R = t1 线性采样 u = 0.375 ≈ 191，G = t0 点采样 = 0，B = t0 的右纹素 = 255。
     *          GL 版是 scc 的原样输出。按 glslang 首次出现的顺序编号时 texA 落到 t0、samplerLinear 落到 s0，读回约 (0, 191, 0)。
     */
    class CaseRegisterOrder : public ComputeCase
    {
    public:
        ~CaseRegisterOrder() override
        {
            releaseColorRT(mTex0, mRT0);
            releaseColorRT(mTex1, mRT1);
            releaseColorRT(mDstTex, mDstRT);
        }

        static const uint32_t kWidth = 16;
        static const uint32_t kHeight = 8;

        const char *getName() const override { return "K26 slots follow HLSL registers"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;

            mSamplePS = ComputeKernel::compileGraphics("RegisterOrderPS", SHADER_STAGE::kPixel,
                registerOrderPSSource(), mDummyPS);
            if (mSamplePS == nullptr) return T3D_ERR_FAIL;

            SamplerDesc desc;
            desc.AddressU = TextureAddressMode::kClamp;
            desc.AddressV = TextureAddressMode::kClamp;
            desc.AddressW = TextureAddressMode::kClamp;
            desc.MipFilter = FilterOptions::kPoint;
            desc.MinFilter = FilterOptions::kPoint;
            desc.MagFilter = FilterOptions::kPoint;
            mPoint = T3D_RENDER_STATE_MGR.loadSamplerState(desc);
            desc.MinFilter = FilterOptions::kLinear;
            desc.MagFilter = FilterOptions::kLinear;
            mLinear = T3D_RENDER_STATE_MGR.loadSamplerState(desc);

            mTex0 = createColorRT("K26-T0", 2, 1, PixelFormat::E_PF_R8G8B8A8, 1, kCPUNone, true);
            mTex1 = createColorRT("K26-T1", 2, 1, PixelFormat::E_PF_R8G8B8A8, 1, kCPUNone, true);
            mDstTex = createColorRT("K26-Dst", kWidth, kHeight, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
            if (mPoint == nullptr || mLinear == nullptr || mTex0 == nullptr || mTex1 == nullptr || mDstTex == nullptr)
            {
                return T3D_ERR_FAIL;
            }
            mRT0 = RenderTarget::create(mTex0);
            mRT1 = RenderTarget::create(mTex1);
            mDstRT = RenderTarget::create(mDstTex);
            return (mRT0 && mRT1 && mDstRT) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            // t0 右半边白，t1 左半边白
            TResult ret = fillHalfWhite(ctx, mRT0.get(), 0.5f);
            if (T3D_SUCCEEDED(ret))
            {
                ret = fillHalfWhite(ctx, mRT1.get(), 0.0f);
            }

            ctx->setRenderTarget(mDstRT.get());
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->beginPass();

            PixelBuffers textures;
            textures.push_back(mTex0->getPixelBuffer());
            textures.push_back(mTex1->getPixelBuffer());
            Samplers samplers;
            samplers.push_back(mPoint);
            samplers.push_back(mLinear);

            ctx->setVertexShader(mDraw.vs());
            ctx->setPixelShader(mSamplePS.get());
            ctx->setPSPixelBuffers(0, textures);
            ctx->setPSSamplers(0, samplers);
            if (T3D_SUCCEEDED(ret))
            {
                ret = mDraw.draw(ctx);
            }

            ctx->endPass();

            if (T3D_SUCCEEDED(ret))
            {
                mHandle = mapColorRT(mDstTex.get());
                ret = mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapColorRT(mDstTex.get(), mHandle, data);
            if (T3D_FAILED(ret)) return ret;

            const int expected[3] = { 191, 0, 255 };
            uint32_t bad = 0;
            for (uint32_t y = 0; y < kHeight; ++y)
            {
                for (uint32_t x = 0; x < kWidth; ++x)
                {
                    const uint8_t *p = pixelAt(data, kWidth, kHeight, x, y);
                    if (p != nullptr && std::abs(int(p[0]) - expected[0]) <= 8
                        && std::abs(int(p[1]) - expected[1]) <= 8 && std::abs(int(p[2]) - expected[2]) <= 8)
                    {
                        continue;
                    }

                    if (bad++ == 0)
                    {
                        if (p == nullptr)
                        {
                            APP_LOG_DEBUG("[%s] FAILED : readback row pitch too small", getName());
                        }
                        else
                        {
                            APP_LOG_DEBUG("[%s] FAILED : got (R %d, G %d, B %d) at (%u, %u) expected about (%d, %d, %d)",
                                getName(), int(p[0]), int(p[1]), int(p[2]), x, y, expected[0], expected[1], expected[2]);
                        }
                    }
                }
            }
            data.release();

            return bad == 0 ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        TResult fillHalfWhite(RHIContext *ctx, RenderTarget *rt, Real left)
        {
            ctx->setRenderTarget(rt);
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->setVertexShader(mDraw.vs());
            ctx->setPixelShader(mDraw.whitePS());
            ctx->setViewport(Viewport {left, 0.0f, 0.5f, 1.0f, 0.0f, 1.0f});
            return mDraw.draw(ctx);
        }

        FullscreenDraw      mDraw;
        ShaderVariantPtr    mSamplePS;
        ShaderPtr           mDummyPS;
        SamplerStatePtr     mPoint;
        SamplerStatePtr     mLinear;
        RenderTexturePtr    mTex0;
        RenderTargetPtr     mRT0;
        RenderTexturePtr    mTex1;
        RenderTargetPtr     mRT1;
        RenderTexturePtr    mDstTex;
        RenderTargetPtr     mDstRT;
        ReadbackHandle      mHandle {};
    };


    /**
     * \brief K27：材质路径中的独立采样器按名字推断，只做 Load 的纹理也有槽位
     * \remarks PS 有 t0 + 自带的 samplertex（s0）、独立的 samplerPointClamp（s1）、只做 Load 的 t1。
     *          用 ShaderVariantInstance 建纹理表与采样器表，按 PassInstance::bindSamplers 的方式把采样器表交给 RHI。
     *          t0 左黑右白、t1 左白右黑。期望 R = 点采样 u = 0.375 → 0，G = Clamp 下 u = 1.25 → 255，
     *          B = t1 的 (0, 0) → 255，A = samplertex 在纹理设置前的默认采样器（线性）u = 0.375 → 约 64。
     *          独立采样器若仍用默认的线性 + Wrap，读回约 (64, 0, 255, 64)。
     *          另外直接检查两张表的起点与大小、s1 的描述，以及 SamplerState::inferDescFromName 的几种写法。
     */
    class CaseInlineSampler : public ComputeCase
    {
    public:
        ~CaseInlineSampler() override
        {
            mInstance = nullptr;
            releaseColorRT(mTex0, mRT0);
            releaseColorRT(mTex1, mRT1);
            releaseColorRT(mDstTex, mDstRT);
        }

        static const uint32_t kWidth = 16;
        static const uint32_t kHeight = 8;

        const char *getName() const override { return "K27 inline sampler by name"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;

            mSamplePS = ComputeKernel::compileGraphics("InlineSamplerPS", SHADER_STAGE::kPixel,
                inlineSamplerPSSource(), mDummyPS);
            if (mSamplePS == nullptr) return T3D_ERR_FAIL;

            mInstance = ShaderVariantInstance::create(nullptr, mSamplePS);
            mTex0 = createColorRT("K27-T0", 2, 1, PixelFormat::E_PF_R8G8B8A8, 1, kCPUNone, true);
            mTex1 = createColorRT("K27-T1", 2, 1, PixelFormat::E_PF_R8G8B8A8, 1, kCPUNone, true);
            mDstTex = createColorRT("K27-Dst", kWidth, kHeight, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
            if (mInstance == nullptr || mTex0 == nullptr || mTex1 == nullptr || mDstTex == nullptr)
            {
                return T3D_ERR_FAIL;
            }
            mRT0 = RenderTarget::create(mTex0);
            mRT1 = RenderTarget::create(mTex1);
            mDstRT = RenderTarget::create(mDstTex);
            return (mRT0 && mRT1 && mDstRT) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            mTableErrors = checkTables();

            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            TResult ret = fillHalfWhite(ctx, mRT0.get(), 0.5f);
            if (T3D_SUCCEEDED(ret))
            {
                ret = fillHalfWhite(ctx, mRT1.get(), 0.0f);
            }

            ctx->setRenderTarget(mDstRT.get());
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->beginPass();

            PixelBuffers textures;
            textures.push_back(mTex0->getPixelBuffer());
            textures.push_back(mTex1->getPixelBuffer());

            ctx->setVertexShader(mDraw.vs());
            ctx->setPixelShader(mSamplePS.get());
            ctx->setPSPixelBuffers(mInstance->getPixelBufferStartSlot(), textures);
            if (!mInstance->getSamplers().empty())
            {
                ctx->setPSSamplers(mInstance->getSamplerStartSlot(), mInstance->getSamplers());
            }
            if (T3D_SUCCEEDED(ret))
            {
                ret = mDraw.draw(ctx);
            }

            ctx->endPass();

            if (T3D_SUCCEEDED(ret))
            {
                mHandle = mapColorRT(mDstTex.get());
                ret = mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapColorRT(mDstTex.get(), mHandle, data);
            if (T3D_FAILED(ret)) return ret;

            const int expected[4] = { 0, 255, 255, 64 };
            uint32_t bad = 0;
            for (uint32_t y = 0; y < kHeight; ++y)
            {
                for (uint32_t x = 0; x < kWidth; ++x)
                {
                    const uint8_t *p = pixelAt(data, kWidth, kHeight, x, y);
                    bool ok = (p != nullptr);
                    for (int c = 0; ok && c < 4; ++c)
                    {
                        ok = std::abs(int(p[c]) - expected[c]) <= 8;
                    }
                    if (ok) continue;

                    if (bad++ == 0)
                    {
                        if (p == nullptr)
                        {
                            APP_LOG_DEBUG("[%s] FAILED : readback row pitch too small", getName());
                        }
                        else
                        {
                            APP_LOG_DEBUG("[%s] FAILED : got (%d, %d, %d, %d) at (%u, %u) expected about (%d, %d, %d, %d)",
                                getName(), int(p[0]), int(p[1]), int(p[2]), int(p[3]), x, y,
                                expected[0], expected[1], expected[2], expected[3]);
                        }
                    }
                }
            }
            data.release();

            const uint32_t nameErrors = checkNames();
            return (bad == 0 && mTableErrors == 0 && nameErrors == 0) ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        uint32_t checkTables() const
        {
            uint32_t errors = 0;
            auto expect = [this, &errors](bool cond, const char *what)
            {
                if (!cond)
                {
                    ++errors;
                    APP_LOG_DEBUG("[%s] FAILED : %s", getName(), what);
                }
            };

            auto usage = [this](const char *name, bool texture, bool sampler)
            {
                const ShaderSamplerParams &params = mSamplePS->getShaderSamplerParams();
                const auto itr = params.find(name);
                return itr != params.end() && itr->second->hasTexture() == texture && itr->second->hasSampler() == sampler;
            };
            expect(usage("tex", true, true), "'tex' should have both a texture and a sampler");
            expect(usage("dataTex", true, false), "'dataTex' should be a texture without sampler");
            expect(usage("PointClamp", false, true), "'PointClamp' should be a sampler without texture");

            expect(mInstance->getPixelBufferStartSlot() == 0 && mInstance->getPixelBuffers().size() == 2,
                "texture table should cover t0..t1 (the Load-only texture included)");
            expect(mInstance->getSamplerStartSlot() == 0 && mInstance->getSamplers().size() == 2,
                "sampler table should cover s0..s1");
            if (mInstance->getSamplers().size() == 2 && mInstance->getSamplers()[1] != nullptr)
            {
                const SamplerDesc &desc = mInstance->getSamplers()[1]->getStateDesc();
                expect(desc.MinFilter == FilterOptions::kPoint && desc.MagFilter == FilterOptions::kPoint
                    && desc.AddressU == TextureAddressMode::kClamp && desc.AddressV == TextureAddressMode::kClamp,
                    "s1 (samplerPointClamp) should be point + clamp");
            }
            else
            {
                expect(false, "s1 has no sampler state");
            }
            return errors;
        }

        uint32_t checkNames() const
        {
            uint32_t errors = 0;
            auto expect = [this, &errors](bool cond, const char *name)
            {
                if (!cond)
                {
                    ++errors;
                    APP_LOG_DEBUG("[%s] FAILED : inferDescFromName(\"%s\") gives a wrong desc", getName(), name);
                }
            };

            SamplerDesc d;
            expect(SamplerState::inferDescFromName("samplerLinearClampU_RepeatV", d)
                && d.MinFilter == FilterOptions::kLinear && d.MipFilter == FilterOptions::kPoint
                && d.AddressU == TextureAddressMode::kClamp && d.AddressV == TextureAddressMode::kWrap,
                "samplerLinearClampU_RepeatV");

            d = SamplerDesc();
            expect(SamplerState::inferDescFromName("point_mirror_once", d)
                && d.MinFilter == FilterOptions::kPoint && d.AddressU == TextureAddressMode::kMirrorOnce
                && d.AddressW == TextureAddressMode::kMirrorOnce,
                "point_mirror_once");

            d = SamplerDesc();
            expect(SamplerState::inferDescFromName("TrilinearBorderUVCompare", d)
                && d.MipFilter == FilterOptions::kLinear && d.AddressU == TextureAddressMode::kBorder
                && d.AddressV == TextureAddressMode::kBorder && d.AddressW == TextureAddressMode::kWrap
                && d.IsComparison && d.CompareFunc == CompareFunction::kLessEqual,
                "TrilinearBorderUVCompare");

            d = SamplerDesc();
            expect(!SamplerState::inferDescFromName("samplerShadowMap", d), "samplerShadowMap");
            return errors;
        }

        TResult fillHalfWhite(RHIContext *ctx, RenderTarget *rt, Real left)
        {
            ctx->setRenderTarget(rt);
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->setVertexShader(mDraw.vs());
            ctx->setPixelShader(mDraw.whitePS());
            ctx->setViewport(Viewport {left, 0.0f, 0.5f, 1.0f, 0.0f, 1.0f});
            return mDraw.draw(ctx);
        }

        FullscreenDraw              mDraw;
        ShaderVariantPtr            mSamplePS;
        ShaderPtr                   mDummyPS;
        ShaderVariantInstancePtr    mInstance;
        RenderTexturePtr            mTex0;
        RenderTargetPtr             mRT0;
        RenderTexturePtr            mTex1;
        RenderTargetPtr             mRT1;
        RenderTexturePtr            mDstTex;
        RenderTargetPtr             mDstRT;
        ReadbackHandle              mHandle {};
        uint32_t                    mTableErrors {0};
    };


    /**
     * \brief K28：Texture2DArray 与 Texture2D 混用时的槽位与采样器
     * \remarks t1 是 2 层 2x1 的纹理数组，第 0 层左白右黑、第 1 层左黑右白；t0 是 2x1 的 RT，左黑右白。
     *          s0 点采样、s1 线性，都是 Clamp，声明顺序与寄存器号相反。
     *          期望 R = 第 1 层线性采样 u = 0.375 ≈ 64（读错层约 191，用错采样器为 0），
     *          G = 第 0 层点采样 u = 0.375 = 255（读错层为 0），B = Load 第 1 层右纹素 = 255，
     *          A = t0 线性采样 u = 0.625 ≈ 191（用错采样器为 255，纹理没绑上为 0）。
     *          GL 版是 scc 的原样输出，三个 sampler2DArray uniform 指向同一个纹理槽位、不同的采样器。
     */
    class CaseTextureArray : public ComputeCase
    {
    public:
        ~CaseTextureArray() override
        {
            releaseColorRT(mPlainTex, mPlainRT);
            releaseColorRT(mDstTex, mDstRT);
        }

        static const uint32_t kWidth = 16;
        static const uint32_t kHeight = 8;

        const char *getName() const override { return "K28 texture array slots"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;

            mSamplePS = ComputeKernel::compileGraphics("TextureArrayPS", SHADER_STAGE::kPixel,
                textureArrayPSSource(), mDummyPS);
            if (mSamplePS == nullptr) return T3D_ERR_FAIL;

            SamplerDesc desc;
            desc.AddressU = TextureAddressMode::kClamp;
            desc.AddressV = TextureAddressMode::kClamp;
            desc.AddressW = TextureAddressMode::kClamp;
            desc.MipFilter = FilterOptions::kPoint;
            desc.MinFilter = FilterOptions::kPoint;
            desc.MagFilter = FilterOptions::kPoint;
            mPoint = T3D_RENDER_STATE_MGR.loadSamplerState(desc);
            desc.MinFilter = FilterOptions::kLinear;
            desc.MagFilter = FilterOptions::kLinear;
            mLinear = T3D_RENDER_STATE_MGR.loadSamplerState(desc);

            // PixelBuffer 只保存描述的指针，描述不能放在栈上；初始数据由 RenderBuffer 接管并在析构时释放，
            // 必须从堆上分配，且每个 PixelBuffer 各用一份
            static const uint8_t kLayers[2][2][4] =
            {
                { { 255, 255, 255, 255 }, {   0,   0,   0, 255 } },
                { {   0,   0,   0, 255 }, { 255, 255, 255, 255 } },
            };
            PixelBuffer2DDesc *arrayDesc = T3D_NEW PixelBuffer2DDesc();
            arrayDesc->width = 2;
            arrayDesc->height = 1;
            arrayDesc->mipmaps = 1;
            arrayDesc->arraySize = 2;
            arrayDesc->format = PixelFormat::E_PF_R8G8B8A8;
            arrayDesc->shaderReadable = true;
            arrayDesc->buffer = allocBytes(sizeof(kLayers));
            memcpy(arrayDesc->buffer.Data, kLayers, sizeof(kLayers));
            mArrayTex = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(arrayDesc, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
            if (mArrayTex == nullptr || mArrayTex->getRHIResource() == nullptr)
            {
                APP_LOG_DEBUG("[%s] FAILED : cannot create texture array", getName());
                return T3D_ERR_FAIL;
            }

            mPlainTex = createColorRT("K28-Plain", 2, 1, PixelFormat::E_PF_R8G8B8A8, 1, kCPUNone, true);
            mDstTex = createColorRT("K28-Dst", kWidth, kHeight, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
            if (mPoint == nullptr || mLinear == nullptr || mPlainTex == nullptr || mDstTex == nullptr)
            {
                return T3D_ERR_FAIL;
            }
            mPlainRT = RenderTarget::create(mPlainTex);
            mDstRT = RenderTarget::create(mDstTex);
            return (mPlainRT && mDstRT) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            // t0 右半边白
            ctx->setRenderTarget(mPlainRT.get());
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->setVertexShader(mDraw.vs());
            ctx->setPixelShader(mDraw.whitePS());
            ctx->setViewport(Viewport {0.5f, 0.0f, 0.5f, 1.0f, 0.0f, 1.0f});
            TResult ret = mDraw.draw(ctx);

            ctx->setRenderTarget(mDstRT.get());
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->beginPass();

            PixelBuffers textures;
            textures.push_back(mPlainTex->getPixelBuffer());
            textures.push_back(mArrayTex);
            Samplers samplers;
            samplers.push_back(mPoint);
            samplers.push_back(mLinear);

            ctx->setVertexShader(mDraw.vs());
            ctx->setPixelShader(mSamplePS.get());
            ctx->setPSPixelBuffers(0, textures);
            ctx->setPSSamplers(0, samplers);
            if (T3D_SUCCEEDED(ret))
            {
                ret = mDraw.draw(ctx);
            }

            ctx->endPass();

            if (T3D_SUCCEEDED(ret))
            {
                mHandle = mapColorRT(mDstTex.get());
                ret = mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapColorRT(mDstTex.get(), mHandle, data);
            if (T3D_FAILED(ret)) return ret;

            const int expected[4] = { 64, 255, 255, 191 };
            uint32_t bad = 0;
            for (uint32_t y = 0; y < kHeight; ++y)
            {
                for (uint32_t x = 0; x < kWidth; ++x)
                {
                    const uint8_t *p = pixelAt(data, kWidth, kHeight, x, y);
                    bool ok = (p != nullptr);
                    for (int c = 0; ok && c < 4; ++c)
                    {
                        ok = std::abs(int(p[c]) - expected[c]) <= 8;
                    }
                    if (ok) continue;

                    if (bad++ == 0)
                    {
                        if (p == nullptr)
                        {
                            APP_LOG_DEBUG("[%s] FAILED : readback row pitch too small", getName());
                        }
                        else
                        {
                            APP_LOG_DEBUG("[%s] FAILED : got (%d, %d, %d, %d) at (%u, %u) expected about (%d, %d, %d, %d)",
                                getName(), int(p[0]), int(p[1]), int(p[2]), int(p[3]), x, y,
                                expected[0], expected[1], expected[2], expected[3]);
                        }
                    }
                }
            }
            data.release();

            return bad == 0 ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        FullscreenDraw      mDraw;
        ShaderVariantPtr    mSamplePS;
        ShaderPtr           mDummyPS;
        SamplerStatePtr     mPoint;
        SamplerStatePtr     mLinear;
        PixelBuffer2DPtr    mArrayTex;
        RenderTexturePtr    mPlainTex;
        RenderTargetPtr     mPlainRT;
        RenderTexturePtr    mDstTex;
        RenderTargetPtr     mDstRT;
        ReadbackHandle      mHandle {};
    };


    /**
     * \brief K29：DepthBiasClamp（E.2.3）
     * \remarks 48x8 的颜色 RT 外挂 D24S8 深度，深度清成 0.6，在深度 0.5 处以 LESS、不写深度画绿，分 3 条竖带：
     *          竖带 0 不加偏移（绿）；竖带 1 常量偏移约 0.25（0.75 不通过，黑）；竖带 2 同样的偏移、
     *          DepthBiasClamp = 0.05（0.55 通过，绿）。UNORM24 的最小可分辨深度为 2^-24，常量偏移取 0.25 * 2^24。
     *          GL4 曾不读 DepthBiasClamp，竖带 2 读回黑。
     */
    class CaseDepthBiasClamp : public ComputeCase
    {
    public:
        ~CaseDepthBiasClamp() override
        {
            RenderTargetPtr none;
            releaseColorRT(mColor, mRT);
            releaseColorRT(mDepth, none);
        }

        static const uint32_t kWidth = 48;
        static const uint32_t kHeight = 8;
        static const uint32_t kStripes = 3;

        const char *getName() const override { return "K29 depth bias clamp"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;

            mVB = createFullscreenVB(ndcZ(0.5f));

            DepthStencilDesc less;
            less.DepthWriteEnable = false;
            less.DepthFunc = CompareFunction::kLess;
            mDepthLess = T3D_RENDER_STATE_MGR.loadDepthStencilState(less);

            const Real bias = Real(0.25 * 16777216.0);
            mRasterizers[0] = loadRasterizer(0.0f, 0.0f);
            mRasterizers[1] = loadRasterizer(bias, 0.0f);
            mRasterizers[2] = loadRasterizer(bias, 0.05f);

            mColor = createColorRT("K29-Color", kWidth, kHeight, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
            mDepth = T3D_TEXTURE_MGR.createRenderTexture("K29-Depth", kWidth, kHeight,
                PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false, kCPUNone);
            if (!mVB || !mDepthLess || !mRasterizers[0] || !mRasterizers[1] || !mRasterizers[2]
                || mColor == nullptr || mDepth == nullptr)
            {
                return T3D_ERR_FAIL;
            }
            mRT = RenderTarget::create(mColor, mDepth);
            return (mRT != nullptr) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            ctx->setRenderTarget(mRT.get());
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->clearDepthStencil(0.6f, 0);
            ctx->beginPass();
            ctx->setVertexShader(mDraw.vs());
            ctx->setPixelShader(mDraw.greenPS());
            ctx->setDepthStencilState(mDepthLess.get());
            bindVertexBuffer(ctx, mVB.get());

            TResult ret = T3D_OK;
            const Real w = Real(1) / Real(kStripes);
            for (uint32_t s = 0; s < kStripes && T3D_SUCCEEDED(ret); ++s)
            {
                ctx->setRasterizerState(mRasterizers[s].get());
                ctx->setViewport(Viewport {w * Real(s), 0.0f, w, 1.0f, 0.0f, 1.0f});
                ret = mDraw.draw(ctx);
            }
            ctx->endPass();

            if (T3D_SUCCEEDED(ret))
            {
                mHandle = mapColorRT(mColor.get());
                ret = mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapColorRT(mColor.get(), mHandle, data);
            if (T3D_FAILED(ret)) return ret;

            const char *expected = "GKG";
            const uint32_t stripeW = kWidth / kStripes;
            char got[kStripes + 1] = {};
            uint32_t bad = 0;
            for (uint32_t s = 0; s < kStripes; ++s)
            {
                const uint32_t x0 = s * stripeW + 2;
                const uint32_t x1 = (s + 1) * stripeW - 2;
                got[s] = '?';
                for (uint32_t y = 0; y < kHeight; ++y)
                {
                    for (uint32_t x = x0; x < x1; ++x)
                    {
                        const uint8_t *p = pixelAt(data, kWidth, kHeight, x, y);
                        const PixelClass c = (p != nullptr) ? classifyPixel(p) : PixelClass::kOther;
                        if (x == x0 && y == 0) got[s] = char(c);
                        if (char(c) != expected[s]) ++bad;
                    }
                }
            }
            data.release();

            if (bad != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : stripes got \"%s\" expected \"%s\" (%u pixels mismatch)",
                    getName(), got, expected, bad);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        static RasterizerStatePtr loadRasterizer(Real bias, Real clamp)
        {
            RasterizerDesc desc;
            desc.CullMode = CullingMode::kNone;
            desc.DepthBias = bias;
            desc.DepthBiasClamp = clamp;
            return T3D_RENDER_STATE_MGR.loadRasterizerState(desc);
        }

        FullscreenDraw          mDraw;
        VertexBufferPtr         mVB;
        DepthStencilStatePtr    mDepthLess;
        RasterizerStatePtr      mRasterizers[kStripes];
        RenderTexturePtr        mColor;
        RenderTexturePtr        mDepth;
        RenderTargetPtr         mRT;
        ReadbackHandle          mHandle {};
    };


    /**
     * \brief K30：缓冲种类的反射（E.2.4）
     * \remarks 只反射不派发。按名字逐个检查种类、绑定、元素字节数与 hasCounter，两个后端期望相同；
     *          GL 版的计数器块不应作为资源出现。GL4 曾只能反射出 Structured SRV / UAV，
     *          ByteAddress、Append、Consume 全部错判，scc 生成的块名也不是 HLSL 的资源名。
     */
    class CaseBufferKinds : public ComputeCase
    {
    public:
        const char *getName() const override { return "K30 buffer kinds reflect"; }
        uint32_t getRequiredCaps() const override { return kNeedCompute; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            mKernel = ComputeKernel::create("ComputeBufferKinds", bufferKindsSource(), 1, 1, 1);
            return mKernel != nullptr ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override { return T3D_OK; }

        TResult verify() override
        {
            using Kind = ShaderResourceParam::Kind;

            struct Expected
            {
                const char *name;
                Kind        kind;
                uint32_t    binding;
                uint32_t    stride;
                bool        hasCounter;
            };

            static const Expected kExpected[] =
            {
                { "gStructuredSRV", Kind::kStructuredSRV,  0, 16, false },
                { "gByteSRV",       Kind::kByteAddressSRV, 1, 0,  false },
                { "gByteSRV2",      Kind::kByteAddressSRV, 2, 0,  false },
                { "gStructuredUAV", Kind::kStructuredUAV,  0, 4,  false },
                { "gByteUAV",       Kind::kByteAddressUAV, 1, 0,  false },
                { "gCounted",       Kind::kStructuredUAV,  2, 4,  true  },
                { "gAppend",        Kind::kAppendUAV,      3, 16, true  },
                { "gConsume",       Kind::kConsumeUAV,     4, 16, true  },
            };

            const ShaderResourceParams &params = mKernel->getVariant()->getShaderResourceParams();

            uint32_t bad = 0;
            for (const Expected &e : kExpected)
            {
                auto it = params.find(e.name);
                if (it == params.end() || it->second == nullptr)
                {
                    APP_LOG_DEBUG("[%s] FAILED : '%s' not reflected", getName(), e.name);
                    ++bad;
                    continue;
                }

                const ShaderResourceParam *p = it->second.get();
                if (p->getKind() != e.kind || p->getBinding() != e.binding
                    || p->getElementStride() != e.stride || p->hasCounter() != e.hasCounter)
                {
                    APP_LOG_DEBUG("[%s] FAILED : '%s' got kind %u binding %u stride %u counter %d, expected %u / %u / %u / %d",
                        getName(), e.name, static_cast<uint32_t>(p->getKind()), p->getBinding(),
                        p->getElementStride(), p->hasCounter() ? 1 : 0,
                        static_cast<uint32_t>(e.kind), e.binding, e.stride, e.hasCounter ? 1 : 0);
                    ++bad;
                }
            }

            if (params.size() != std::size(kExpected))
            {
                for (const auto &kv : params)
                {
                    APP_LOG_DEBUG("[%s] reflected '%s'", getName(), kv.first.c_str());
                }
                APP_LOG_DEBUG("[%s] FAILED : %zu resources reflected, expected %zu",
                    getName(), params.size(), std::size(kExpected));
                ++bad;
            }

            return bad == 0 ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        ComputeKernelPtr mKernel;
    };


    /**
     * \brief K31：scc 生成的 compute shader 按 HLSL 寄存器号绑定 SRV / UAV 与计数器（E.2.4 遗留）
     * \remarks 256 个线程：gOutput[i] = gInput[i] ^ 0x5A5A5A5A；偶数线程 Append(i)；
     *          每个线程 Consume 一个值 c，再 IncrementCounter 写入 c + 1。gConsume 初始为 1000 + k，计数 256。
     *          两个后端都按 HLSL 寄存器号设置槽位（不走 uavSlot），期望 Append 计数 128、Consume 计数 0、
     *          IncrementCounter 计数 256，内容按集合校验。
     *          GL 版是 scc 原样输出，t0 与 u0 的 SSBO binding 都是 0，计数器是 DXC 另行分配 binding 的 SSBO。
     *          GL4 曾直接把槽位当 SSBO 绑定点、把计数器绑成 atomic counter，gInput 被 gOutput 覆盖，三个计数器都读写不到
     */
    class CaseBufferCounters : public ComputeCase
    {
    public:
        static constexpr uint32_t kElemCount = 256;

        const char *getName() const override { return "K31 scc buffer slots and counters"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedCompute | kNeedUnorderedAccess | kNeedStructuredBuffer
                | kNeedAppendConsume | kNeedReadback;
        }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            mKernel = ComputeKernel::create("ComputeBufferCounters", bufferCountersSource(), 64);
            if (mKernel == nullptr) return T3D_ERR_FAIL;

            Buffer input = allocBytes(sizeof(uint32_t) * kElemCount);
            Buffer consume = allocBytes(sizeof(uint32_t) * kElemCount);
            uint32_t *in = reinterpret_cast<uint32_t *>(input.Data);
            uint32_t *co = reinterpret_cast<uint32_t *>(consume.Data);
            for (uint32_t i = 0; i < kElemCount; ++i)
            {
                in[i] = i * 3u + 1u;
                co[i] = 1000u + i;
            }

            mInput = loadSB(StructuredBufferKind::kStructured, 4, kElemCount, kGPUShaderResource, kCPUNone, input);
            mOutput = loadSB(StructuredBufferKind::kStructured, 4, kElemCount, kGPUUnorderedAccess, kCPURead);
            mAppend = loadAppendConsume(kCPURead, Buffer());
            mConsume = loadAppendConsume(kCPUNone, consume);
            mCounted = loadSB(StructuredBufferKind::kStructured, 4, kElemCount, kGPUUnorderedAccess, kCPURead,
                Buffer(), PixelFormat::E_PF_UNKNOWN, true);
            mCounts = loadSB(StructuredBufferKind::kByteAddress, 4, 3, kGPUIndirectArgs | kGPUShaderResource, kCPURead);

            input.Data = nullptr;
            input.DataSize = 0;
            consume.Data = nullptr;
            consume.DataSize = 0;
            return (mInput && mOutput && mAppend && mConsume && mCounted && mCounts) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            TResult ret = ctx->setComputeShader(mKernel->getVariant());
            if (T3D_FAILED(ret)) return ret;

            ShaderResourceBuffers srvs; srvs.push_back(mInput);
            ret = ctx->setCSStructuredBuffers(0, srvs);
            if (T3D_FAILED(ret)) return ret;

            UnorderedAccessBuffers uavs;
            uavs.push_back(mOutput);
            uavs.push_back(mAppend);
            uavs.push_back(mConsume);
            uavs.push_back(mCounted);
            UAVInitialCounts counts;
            counts.push_back(kKeepUAVCounter);
            counts.push_back(0);
            counts.push_back(kElemCount);
            counts.push_back(0);
            ret = ctx->setCSUnorderedAccessBuffers(0, uavs, counts);
            if (T3D_FAILED(ret)) return ret;

            ret = mKernel->dispatchThreads(kElemCount);
            if (T3D_FAILED(ret)) return ret;
            ctx->uavBarrier(uavs);

            ret = ctx->copyStructureCount(mCounts.get(), 0, mAppend.get());
            if (T3D_SUCCEEDED(ret)) ret = ctx->copyStructureCount(mCounts.get(), 4, mConsume.get());
            if (T3D_SUCCEEDED(ret)) ret = ctx->copyStructureCount(mCounts.get(), 8, mCounted.get());
            if (T3D_FAILED(ret)) return ret;

            UnorderedAccessBuffers none(uavs.size());
            ctx->setCSUnorderedAccessBuffers(0, none);
            ShaderResourceBuffers noSrv(1);
            ctx->setCSStructuredBuffers(0, noSrv);
            ctx->setComputeShader(nullptr);

            ret = mapWhole(mOutput.get(), mOutputHandle);
            if (T3D_SUCCEEDED(ret)) ret = mapWhole(mAppend.get(), mAppendHandle);
            if (T3D_SUCCEEDED(ret)) ret = mapWhole(mCounted.get(), mCountedHandle);
            if (T3D_SUCCEEDED(ret)) ret = mapWhole(mCounts.get(), mCountsHandle);
            return ret;
        }

        TResult verify() override
        {
            const size_t bytes = sizeof(uint32_t) * kElemCount;
            Buffer output, append, counted, counts;
            TResult ret = unmapCheckSize(mOutput.get(), mOutputHandle, output, bytes);
            if (T3D_SUCCEEDED(ret)) ret = unmapCheckSize(mAppend.get(), mAppendHandle, append, bytes);
            if (T3D_SUCCEEDED(ret)) ret = unmapCheckSize(mCounted.get(), mCountedHandle, counted, bytes);
            if (T3D_SUCCEEDED(ret)) ret = unmapCheckSize(mCounts.get(), mCountsHandle, counts, sizeof(uint32_t) * 3);

            if (T3D_SUCCEEDED(ret))
            {
                ret = check(reinterpret_cast<const uint32_t *>(output.Data),
                    reinterpret_cast<const uint32_t *>(append.Data),
                    reinterpret_cast<const uint32_t *>(counted.Data),
                    reinterpret_cast<const uint32_t *>(counts.Data));
            }

            output.release();
            append.release();
            counted.release();
            counts.release();
            return ret;
        }

    private:
        static StructuredBufferPtr loadAppendConsume(uint32_t cpuAccess, const Buffer &init)
        {
            StructuredBufferDesc desc;
            desc.kind = StructuredBufferKind::kStructured;
            desc.elementSize = sizeof(uint32_t);
            desc.elementCount = kElemCount;
            desc.isAppendConsume = true;
            desc.buffer = init;
            return T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(
                desc, MemoryType::kVRAM, Usage::kStatic, cpuAccess, kGPUUnorderedAccess);
        }

        TResult check(const uint32_t *output, const uint32_t *append, const uint32_t *counted, const uint32_t *counts) const
        {
            uint32_t bad = 0;
            for (uint32_t i = 0; i < kElemCount; ++i)
            {
                const uint32_t expected = (i * 3u + 1u) ^ 0x5A5A5A5Au;
                if (output[i] != expected)
                {
                    if (bad < 4)
                    {
                        APP_LOG_DEBUG("[%s] FAILED : output[%u]=0x%08X expected 0x%08X", getName(), i, output[i], expected);
                    }
                    ++bad;
                }
            }

            const uint32_t appendCount = counts[0];
            const uint32_t consumeCount = counts[1];
            const uint32_t countedCount = counts[2];
            if (appendCount != kElemCount / 2 || consumeCount != 0 || countedCount != kElemCount)
            {
                APP_LOG_DEBUG("[%s] FAILED : counters append=%u consume=%u counted=%u, expected %u / 0 / %u",
                    getName(), appendCount, consumeCount, countedCount, kElemCount / 2, kElemCount);
                ++bad;
            }

            // 顺序由线程调度决定，按集合比对
            std::vector<uint32_t> got(append, append + kElemCount / 2);
            std::sort(got.begin(), got.end());
            for (uint32_t k = 0; k < kElemCount / 2; ++k)
            {
                if (got[k] != k * 2u)
                {
                    APP_LOG_DEBUG("[%s] FAILED : sorted append[%u]=%u expected %u", getName(), k, got[k], k * 2u);
                    ++bad;
                    break;
                }
            }

            got.assign(counted, counted + kElemCount);
            std::sort(got.begin(), got.end());
            for (uint32_t k = 0; k < kElemCount; ++k)
            {
                if (got[k] != 1001u + k)
                {
                    APP_LOG_DEBUG("[%s] FAILED : sorted counted[%u]=%u expected %u", getName(), k, got[k], 1001u + k);
                    ++bad;
                    break;
                }
            }

            return bad == 0 ? T3D_OK : T3D_ERR_FAIL;
        }

        ComputeKernelPtr    mKernel;
        StructuredBufferPtr mInput;
        StructuredBufferPtr mOutput;
        StructuredBufferPtr mAppend;
        StructuredBufferPtr mConsume;
        StructuredBufferPtr mCounted;
        StructuredBufferPtr mCounts;
        ReadbackHandle      mOutputHandle {};
        ReadbackHandle      mAppendHandle {};
        ReadbackHandle      mCountedHandle {};
        ReadbackHandle      mCountsHandle {};
    };


    /**
     * \brief K32：顶点属性按语义对到 VS 输入（E.2.5）
     * \remarks 交错顶点为 POSITION(float3) + TEXCOORD0(float2) + COLOR0(float4)，顶点色为绿。
     *          声明按 COLOR0、TEXCOORD0、POSITION 的顺序排列，TEXCOORD0 是 VS 不读的多余属性。
     *          同一个声明画 3 条竖带，依次配 VS1（输入 POSITION、COLOR0，输出顶点色）、VS2（只读 POSITION，
     *          输出常量绿）、VS1，覆盖 GL4 换输入签名后重设 VAO、再切回来重新启用 COLOR0。GL 版都是 scc 的原样输出。
     *          D3D11 的输入布局按创建时关联的 VS 的签名把语义对到寄存器，VS2 的签名是 VS1 的前缀，可以复用；
     *          输入顺序与 VS1 不同的 VS 在 D3D11 上也会读错，不在本用例范围内。
     *          GL4 曾把属性下标当作 location，VS 读到的位置都是 COLOR0 这个常量，三角形退化，读回 "KKK"。
     */
    class CaseVertexSemantics : public ComputeCase
    {
    public:
        ~CaseVertexSemantics() override
        {
            releaseColorRT(mTex, mRT);
        }

        static const uint32_t kWidth = 24;
        static const uint32_t kHeight = 8;
        static const uint32_t kStripes = 3;
        static const uint32_t kFloatsPerVertex = 9;

        const char *getName() const override { return "K32 vertex attributes by semantic"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;

            mVS[0] = ComputeKernel::compileGraphics("SemanticPositionColorVS", SHADER_STAGE::kVertex,
                semanticPositionColorVSSource(), mDummyVS[0]);
            mVS[1] = ComputeKernel::compileGraphics("SemanticPositionOnlyVS", SHADER_STAGE::kVertex,
                semanticPositionOnlyVSSource(), mDummyVS[1]);
            mPS = ComputeKernel::compileGraphics("VertexColorPS", SHADER_STAGE::kPixel,
                vertexColorPSSource(), mDummyPS);
            if (mVS[0] == nullptr || mVS[1] == nullptr || mPS == nullptr) return T3D_ERR_FAIL;

            VertexAttributes attribs;
            attribs.push_back(VertexAttribute(0, sizeof(float) * 5, VertexAttribute::Type::E_VAT_FLOAT4,
                VertexAttribute::Semantic::E_VAS_DIFFUSE, 0));
            attribs.push_back(VertexAttribute(0, sizeof(float) * 3, VertexAttribute::Type::E_VAT_FLOAT2,
                VertexAttribute::Semantic::E_VAS_TEXCOORD, 0));
            attribs.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
                VertexAttribute::Semantic::E_VAS_POSITION, 0));
            mDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attribs, mVS[0].get());

            const float verts[3 * kFloatsPerVertex] = {
                -1.0f, -1.0f, 0.0f,   0.5f, 0.5f,   0.0f, 1.0f, 0.0f, 1.0f,
                 3.0f, -1.0f, 0.0f,   0.5f, 0.5f,   0.0f, 1.0f, 0.0f, 1.0f,
                -1.0f,  3.0f, 0.0f,   0.5f, 0.5f,   0.0f, 1.0f, 0.0f, 1.0f,
            };
            Buffer vb = allocBytes(sizeof(verts));
            memcpy(vb.Data, verts, sizeof(verts));
            mVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(float) * kFloatsPerVertex, 3, vb,
                MemoryType::kBoth, Usage::kImmutable, kCPUNone);
            vb.release();

            mTex = createColorRT("K32-Color", kWidth, kHeight, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
            if (mDecl == nullptr || mVB == nullptr || mTex == nullptr) return T3D_ERR_FAIL;
            mRT = RenderTarget::create(mTex);
            return mRT ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            ctx->setRenderTarget(mRT.get());
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->beginPass();

            ctx->setVertexDeclaration(mDecl.get());
            VertexBuffers vbs;
            vbs.push_back(mVB);
            VertexStrides strides;
            strides.push_back(sizeof(float) * kFloatsPerVertex);
            VertexOffsets offsets;
            offsets.push_back(0);
            ctx->setVertexBuffers(0, vbs, strides, offsets);
            ctx->setPixelShader(mPS.get());

            TResult ret = T3D_OK;
            const Real w = Real(1) / Real(kStripes);
            for (uint32_t s = 0; s < kStripes && T3D_SUCCEEDED(ret); ++s)
            {
                ctx->setVertexShader(mVS[s == 1 ? 1 : 0].get());
                ctx->setViewport(Viewport {w * Real(s), 0.0f, w, 1.0f, 0.0f, 1.0f});
                ret = ctx->render(3, 0);
            }
            ctx->endPass();

            if (T3D_SUCCEEDED(ret))
            {
                mHandle = mapColorRT(mTex.get());
                ret = mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapColorRT(mTex.get(), mHandle, data);
            if (T3D_FAILED(ret)) return ret;

            const char *expected = "GGG";
            const uint32_t stripeW = kWidth / kStripes;
            char got[kStripes + 1] = {};
            uint32_t bad = 0;
            for (uint32_t s = 0; s < kStripes; ++s)
            {
                const uint32_t x0 = s * stripeW + 1;
                const uint32_t x1 = (s + 1) * stripeW - 1;
                got[s] = '?';
                for (uint32_t y = 0; y < kHeight; ++y)
                {
                    for (uint32_t x = x0; x < x1; ++x)
                    {
                        const uint8_t *p = pixelAt(data, kWidth, kHeight, x, y);
                        const PixelClass c = (p != nullptr) ? classifyPixel(p) : PixelClass::kOther;
                        if (x == x0 && y == 0) got[s] = char(c);
                        if (char(c) != expected[s]) ++bad;
                    }
                }
            }
            data.release();

            if (bad != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : stripes got \"%s\" expected \"%s\" (%u pixels mismatch)",
                    getName(), got, expected, bad);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        FullscreenDraw          mDraw;
        ShaderVariantPtr        mVS[2];
        ShaderVariantPtr        mPS;
        ShaderPtr               mDummyVS[2];
        ShaderPtr               mDummyPS;
        VertexDeclarationPtr    mDecl;
        VertexBufferPtr         mVB;
        RenderTexturePtr        mTex;
        RenderTargetPtr         mRT;
        ReadbackHandle          mHandle {};
    };


    /**
     * \brief K33：创建资源时的参数校验（E.2.6）
     * \remarks 非法描述期望后端返回空的 RHI 资源，合法的对照组期望非空：
     *          1. Usage / CPUAccessMode 组合：VB kDynamic + kCPURead、VB kImmutable + kCPUWrite、IB kCopy + kCPUNone、
     *             CB kDynamic + kCPUReadWrite、2D 纹理 kDynamic + kCPURead、RT kImmutable + kCPUWrite；
     *             对照组 VB kDynamic + kCPUWrite、IB kStatic + kCPURead、CB kDynamic + kCPUWrite。
     *          2. 尺寸为 0：1D 宽 0、2D 高 0、3D 深 0、cubemap 宽 0、RT 宽 0，0 字节的 VB / IB / CB；
     *             对照组 4x4 的 2D 纹理与 RT。
     *          3. 格式：2D 纹理 E_PF_UNKNOWN 两个后端都拒绝；E_PF_PALETTE8 在 D3D11 上没有对应的 DXGI 格式，
     *             期望拒绝，GL4 映射为 GL_R8，期望创建成功。
     *          4. 把被拒绝的 VB / IB 交给 setVertexBuffers / setIndexBuffer，期望按解绑处理，不崩溃。
     *          5. 采样数：颜色 RT、深度 RT、2D 纹理与 2D 纹理数组请求 64x 期望拒绝，颜色 RT、深度 RT、2D 纹理 4x 期望成功。
     *             修复前 D3D11 的 RT 在 RHI 线程上因 quality 下溢创建失败、2D 纹理在 RHI 线程上 CreateTexture2D 失败，
     *             GL4 的 RT 不检查采样数，主线程都拿到非空对象。
     *          修复前 GL4 不读 CPUAccessMode、不查尺寸，未知格式回落为 GL_RGBA8，全部返回非空；
     *          D3D11 的 VB / IB / CB 校验失败时同样返回空壳对象，RT 的 Usage 校验与纹理格式错误在 RHI 线程上才暴露。
     */
    class CaseCreateValidation : public ComputeCase
    {
    public:
        const char *getName() const override { return "K33 create parameter validation"; }
        uint32_t getRequiredCaps() const override { return 0; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            mFailures = 0;

            auto &mgr = T3D_RENDER_BUFFER_MGR;

            mRejectedVB = checkVB(Usage::kDynamic, kCPURead, false, "VB kDynamic + kCPURead");
            checkVB(Usage::kImmutable, kCPUWrite, false, "VB kImmutable + kCPUWrite");
            checkVB(Usage::kDynamic, kCPUWrite, true, "VB kDynamic + kCPUWrite");

            mRejectedIB = checkIB(Usage::kCopy, kCPUNone, false, "IB kCopy + kCPUNone");
            checkIB(Usage::kStatic, kCPURead, true, "IB kStatic + kCPURead");

            checkCB(Usage::kDynamic, kCPUReadWrite, false, "CB kDynamic + kCPUReadWrite");
            checkCB(Usage::kDynamic, kCPUWrite, true, "CB kDynamic + kCPUWrite");

            // 空 Buffer 的 Data 为空，kVRAM 下引擎接管的也是空指针
            keep(mgr.loadVertexBuffer(sizeof(float) * 3, 0, Buffer(), MemoryType::kVRAM, Usage::kStatic, kCPUNone),
                false, "VB 0 bytes");
            keep(mgr.loadIndexBuffer(IndexType::E_IT_16BITS, 0, Buffer(), MemoryType::kVRAM, Usage::kStatic, kCPUNone),
                false, "IB 0 bytes");
            keep(mgr.loadConstantBuffer("K33CBEmpty", 0, Buffer(), MemoryType::kVRAM, Usage::kDynamic, kCPUWrite),
                false, "CB 0 bytes");

            // PixelBuffer 只保存描述的指针，缓存里的对象可能活得比本用例久，描述用静态存储
            static PixelBuffer2DDesc sTex2D = make2D(4, 4, PixelFormat::E_PF_R8G8B8A8);
            static PixelBuffer2DDesc sTex2DZero = make2D(4, 0, PixelFormat::E_PF_R8G8B8A8);
            static PixelBuffer2DDesc sTex2DUnknown = make2D(4, 4, PixelFormat::E_PF_UNKNOWN);
            static PixelBuffer2DDesc sTex2DPalette = make2D(4, 4, PixelFormat::E_PF_PALETTE8);
            static PixelBuffer2DDesc sCubeZero = make2D(0, 0, PixelFormat::E_PF_R8G8B8A8, PixelBufferCubemap::FACE_COUNT);
            static PixelBuffer2DDesc sRT = make2D(4, 4, PixelFormat::E_PF_R8G8B8A8);
            static PixelBuffer2DDesc sRTZero = make2D(0, 4, PixelFormat::E_PF_R8G8B8A8);
            static PixelBuffer1DDesc sTex1DZero = []()
            {
                PixelBuffer1DDesc desc;
                desc.width = 0;
                desc.mipmaps = 1;
                desc.arraySize = 1;
                desc.format = PixelFormat::E_PF_R8G8B8A8;
                return desc;
            }();
            static PixelBuffer3DDesc sTex3DZero = []()
            {
                PixelBuffer3DDesc desc;
                desc.width = 4;
                desc.height = 4;
                desc.depth = 0;
                desc.format = PixelFormat::E_PF_R8G8B8A8;
                return desc;
            }();

            keep(mgr.loadPixelBuffer2D(&sTex2D, MemoryType::kVRAM, Usage::kStatic, kCPUNone), true, "2D 4x4");
            keep(mgr.loadPixelBuffer2D(&sTex2D, MemoryType::kVRAM, Usage::kDynamic, kCPURead), false, "2D kDynamic + kCPURead");
            keep(mgr.loadPixelBuffer2D(&sTex2DZero, MemoryType::kVRAM, Usage::kStatic, kCPUNone), false, "2D 4x0");
            keep(mgr.loadPixelBuffer1D(&sTex1DZero, MemoryType::kVRAM, Usage::kStatic, kCPUNone), false, "1D width 0");
            keep(mgr.loadPixelBuffer3D(&sTex3DZero, MemoryType::kVRAM, Usage::kStatic, kCPUNone), false, "3D 4x4x0");
            keep(mgr.loadPixelBufferCubemap(&sCubeZero, MemoryType::kVRAM, Usage::kStatic, kCPUNone), false, "cubemap 0x0");
            keep(mgr.loadRenderTexture(&sRT, MemoryType::kVRAM, Usage::kStatic, kCPURead), true, "RT 4x4");
            keep(mgr.loadRenderTexture(&sRT, MemoryType::kVRAM, Usage::kImmutable, kCPUWrite), false, "RT kImmutable + kCPUWrite");
            keep(mgr.loadRenderTexture(&sRTZero, MemoryType::kVRAM, Usage::kStatic, kCPUNone), false, "RT 0x4");

            keep(mgr.loadPixelBuffer2D(&sTex2DUnknown, MemoryType::kVRAM, Usage::kStatic, kCPUNone), false, "2D E_PF_UNKNOWN");
            keep(mgr.loadPixelBuffer2D(&sTex2DPalette, MemoryType::kVRAM, Usage::kStatic, kCPUNone),
                currentBackendBit() == kBackendGL4, "2D E_PF_PALETTE8");

            // 采样数：两个后端都没有支持 64x 的格式，期望拒绝；4x 为对照组
            static PixelBuffer2DDesc sRTColorMS4 = make2D(4, 4, PixelFormat::E_PF_R8G8B8A8, 1, 4);
            static PixelBuffer2DDesc sRTColorMS64 = make2D(4, 4, PixelFormat::E_PF_R8G8B8A8, 1, 64);
            static PixelBuffer2DDesc sRTDepthMS4 = make2D(4, 4, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 4);
            static PixelBuffer2DDesc sRTDepthMS64 = make2D(4, 4, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 64);
            static PixelBuffer2DDesc sTex2DMS4 = make2D(4, 4, PixelFormat::E_PF_R8G8B8A8, 1, 4);
            static PixelBuffer2DDesc sTex2DMS64 = make2D(4, 4, PixelFormat::E_PF_R8G8B8A8, 1, 64);
            static PixelBuffer2DDesc sTex2DArrayMS64 = make2D(4, 4, PixelFormat::E_PF_R8G8B8A8, 2, 64);

            keep(mgr.loadRenderTexture(&sRTColorMS4, MemoryType::kVRAM, Usage::kStatic, kCPUNone), true, "color RT 4x MSAA");
            keep(mgr.loadRenderTexture(&sRTColorMS64, MemoryType::kVRAM, Usage::kStatic, kCPUNone), false, "color RT 64x MSAA");
            keep(mgr.loadRenderTexture(&sRTDepthMS4, MemoryType::kVRAM, Usage::kStatic, kCPUNone), true, "depth RT 4x MSAA");
            keep(mgr.loadRenderTexture(&sRTDepthMS64, MemoryType::kVRAM, Usage::kStatic, kCPUNone), false, "depth RT 64x MSAA");
            keep(mgr.loadPixelBuffer2D(&sTex2DMS4, MemoryType::kVRAM, Usage::kStatic, kCPUNone), true, "2D 4x MSAA");
            keep(mgr.loadPixelBuffer2D(&sTex2DMS64, MemoryType::kVRAM, Usage::kStatic, kCPUNone), false, "2D 64x MSAA");
            keep(mgr.loadPixelBuffer2D(&sTex2DArrayMS64, MemoryType::kVRAM, Usage::kStatic, kCPUNone), false, "2D array 64x MSAA");

            return T3D_OK;
        }

        TResult record() override
        {
            if (mRejectedVB == nullptr || mRejectedIB == nullptr)
            {
                APP_LOG_DEBUG("[%s] FAILED : rejected VB / IB engine objects are missing", getName());
                ++mFailures;
                return T3D_OK;
            }

            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            VertexBuffers vbs;
            vbs.push_back(mRejectedVB);
            VertexStrides strides;
            strides.push_back(sizeof(float) * 3);
            VertexOffsets offsets;
            offsets.push_back(0);
            expect(ctx->setVertexBuffers(0, vbs, strides, offsets), "setVertexBuffers with rejected VB");
            expect(ctx->setIndexBuffer(mRejectedIB.get()), "setIndexBuffer with rejected IB");
            ctx->reset();
            return T3D_OK;
        }

        TResult verify() override
        {
            return mFailures == 0 ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        static PixelBuffer2DDesc make2D(uint32_t width, uint32_t height, PixelFormat format, uint32_t arraySize = 1,
            uint32_t samples = 1)
        {
            PixelBuffer2DDesc desc;
            desc.width = width;
            desc.height = height;
            desc.mipmaps = 1;
            desc.arraySize = arraySize;
            desc.format = format;
            desc.sampleDesc.Count = samples;
            return desc;
        }

        void keep(const RenderBufferPtr &buffer, bool expectCreated, const char *what)
        {
            const bool created = (buffer != nullptr && buffer->getRHIResource() != nullptr);
            if (created != expectCreated)
            {
                APP_LOG_DEBUG("[%s] FAILED : %s %s", getName(), what,
                    expectCreated ? "was rejected, expected created" : "was created, expected rejected");
                ++mFailures;
            }
            mBuffers.push_back(buffer);
        }

        void expect(TResult got, const char *what)
        {
            if (got != T3D_OK)
            {
                APP_LOG_DEBUG("[%s] FAILED : %s returned %d, expected T3D_OK", getName(), what, (int)got);
                ++mFailures;
            }
        }

        VertexBufferPtr checkVB(Usage usage, uint32_t accMode, bool expectCreated, const char *what)
        {
            Buffer data = allocBytes(sizeof(float) * 3 * 3);
            VertexBufferPtr vb = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(float) * 3, 3, data,
                MemoryType::kBoth, usage, accMode);
            data.release();
            keep(vb, expectCreated, what);
            return vb;
        }

        IndexBufferPtr checkIB(Usage usage, uint32_t accMode, bool expectCreated, const char *what)
        {
            Buffer data = allocBytes(sizeof(uint16_t) * 3);
            IndexBufferPtr ib = T3D_RENDER_BUFFER_MGR.loadIndexBuffer(IndexType::E_IT_16BITS, 3, data,
                MemoryType::kBoth, usage, accMode);
            data.release();
            keep(ib, expectCreated, what);
            return ib;
        }

        void checkCB(Usage usage, uint32_t accMode, bool expectCreated, const char *what)
        {
            Buffer data = allocBytes(16);
            keep(T3D_RENDER_BUFFER_MGR.loadConstantBuffer("K33CB", 0, data, MemoryType::kBoth, usage, accMode),
                expectCreated, what);
            data.release();
        }

        std::vector<RenderBufferPtr>    mBuffers;
        VertexBufferPtr                 mRejectedVB;
        IndexBufferPtr                  mRejectedIB;
        uint32_t                        mFailures {0};
    };


    /**
     * \brief K34：多个读回同时在途时 staging 互不覆盖（E.2.7）
     * \remarks GL4 与 D3D11 的读回都从 staging 池租中转资源，map 时租、unmap 时还。
     *          同一帧内发起 5 个读回：16 B、1000 B、16 KB 三个结构化缓冲各读整块，16 KB 那块再读
     *          [4 KB, 4 KB + 400 B) 的部分区间，外加 compute（复用 K5 的 kernel）写满的 8x8 纹理；
     *          unmap 按与 map 不同的顺序进行，逐个校验内容。若同时在途的请求租到同一块，后拷入的数据
     *          会覆盖先拷入的。自检时全部用例在同一帧 map，首轮读回都是新建的 staging；复用发生在
     *          按 R 重跑时，那时池里留有上一轮归还的条目。
     */
    class CaseReadbackStagingPool : public ComputeCase
    {
    public:
        static const uint32_t kTexSize = 8;

        const char *getName() const override { return "K34 readback staging pool"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedCompute | kNeedUnorderedAccess | kNeedStructuredBuffer | kNeedReadback;
        }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            mKernel = ComputeKernel::create("ComputeTextureWrite", textureWriteSource(), 8, 8, 1);
            if (mKernel == nullptr) return T3D_ERR_FAIL;

            const uint32_t counts[kBufferCount] = { 4, 250, 4096 };
            for (uint32_t i = 0; i < kBufferCount; ++i)
            {
                mCounts[i] = counts[i];
                Buffer init = allocBytes(sizeof(uint32_t) * counts[i]);
                uint32_t *p = reinterpret_cast<uint32_t *>(init.Data);
                for (uint32_t j = 0; j < counts[i]; ++j)
                {
                    p[j] = pattern(i, j);
                }
                mBuffers[i] = loadSB(StructuredBufferKind::kStructured, sizeof(uint32_t), counts[i],
                    kGPUShaderResource, kCPURead, init);
                // kVRAM 会接管 init.Data，这里只把指针摘掉以免 double-free
                init.Data = nullptr;
                init.DataSize = 0;
                if (mBuffers[i] == nullptr) return T3D_ERR_FAIL;
            }

            static PixelBuffer2DDesc sDesc = []()
            {
                PixelBuffer2DDesc desc;
                desc.width = kTexSize;
                desc.height = kTexSize;
                desc.mipmaps = 1;
                desc.arraySize = 1;
                desc.format = PixelFormat::E_PF_R8G8B8A8;
                desc.gpuAccess = kGPUUnorderedAccess;
                desc.shaderReadable = true;
                return desc;
            }();
            mTex = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&sDesc, MemoryType::kVRAM, Usage::kStatic, kCPURead);
            return mTex != nullptr ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            TResult ret = ctx->setComputeShader(mKernel->getVariant());
            if (T3D_FAILED(ret)) return ret;

            UnorderedAccessBuffers uavs; uavs.push_back(mTex);
            ret = ctx->setCSUnorderedAccessBuffers(0, uavs);
            if (T3D_FAILED(ret)) return ret;
            ret = mKernel->dispatchThreads(kTexSize, kTexSize);
            if (T3D_FAILED(ret)) return ret;
            ctx->uavBarrier(uavs);
            ctx->setComputeShader(nullptr);

            mHandles[0] = mBuffers[0]->map(0, 0);

            ReadbackRegion region;
            region.size = Vector3(Real(kTexSize), Real(kTexSize), Real(1));
            mTexHandle = ctx->map(mTex.get(), region);

            mHandles[1] = mBuffers[1]->map(0, 0);
            mHandles[2] = mBuffers[2]->map(0, 0);
            mPartialHandle = mBuffers[2]->map(kPartialOffset, kPartialSize);

            if (!mHandles[0].isValid() || !mHandles[1].isValid() || !mHandles[2].isValid()
                || !mTexHandle.isValid() || !mPartialHandle.isValid())
            {
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

        TResult verify() override
        {
            uint32_t failures = 0;

            failures += verifyBuffer(2, mHandles[2], 0, mCounts[2]);
            failures += verifyBuffer(0, mHandles[0], 0, mCounts[0]);
            failures += verifyTexture();
            failures += verifyBuffer(2, mPartialHandle, kPartialOffset / sizeof(uint32_t), kPartialSize / sizeof(uint32_t));
            failures += verifyBuffer(1, mHandles[1], 0, mCounts[1]);

            return failures == 0 ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        static const uint32_t kBufferCount = 3;
        static const size_t kPartialOffset = 4096;
        static const size_t kPartialSize = 400;

        static uint32_t pattern(uint32_t buffer, uint32_t index)
        {
            return ((buffer + 1) << 24) | index;
        }

        uint32_t verifyBuffer(uint32_t buffer, ReadbackHandle &handle, uint32_t first, uint32_t count)
        {
            Buffer data;
            TResult ret = unmapCheckSize(mBuffers[buffer].get(), handle, data, sizeof(uint32_t) * count);
            if (T3D_FAILED(ret))
            {
                APP_LOG_DEBUG("[%s] FAILED : buffer %u [%u, +%u) unmap returned %d", getName(), buffer, first, count, (int)ret);
                return 1;
            }

            const uint32_t *out = reinterpret_cast<const uint32_t *>(data.Data);
            uint32_t mismatches = 0;
            uint32_t bad = 0, got = 0;
            for (uint32_t j = 0; j < count; ++j)
            {
                if (out[j] != pattern(buffer, first + j))
                {
                    if (mismatches == 0) { bad = j; got = out[j]; }
                    ++mismatches;
                }
            }
            data.release();

            if (mismatches != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : buffer %u [%u, +%u) %u mismatches, first [%u] got 0x%08x expected 0x%08x",
                    getName(), buffer, first, count, mismatches, first + bad, got, pattern(buffer, first + bad));
                return 1;
            }
            return 0;
        }

        uint32_t verifyTexture()
        {
            Buffer data;
            TResult ret = mTex->unmap(mTexHandle, data);
            mTexHandle = ReadbackHandle::invalid();
            const size_t expected = size_t(kTexSize) * kTexSize * 4;
            if (T3D_FAILED(ret) || data.Data == nullptr || data.DataSize < expected)
            {
                APP_LOG_DEBUG("[%s] FAILED : texture unmap returned %d", getName(), (int)ret);
                data.release();
                return 1;
            }

            uint32_t bad = 0;
            for (uint32_t y = 0; y < kTexSize; ++y)
            {
                for (uint32_t x = 0; x < kTexSize; ++x)
                {
                    const uint8_t *p = data.Data + (y * kTexSize + x) * 4;
                    if (p[0] != uint8_t(x) || p[1] != uint8_t(y) || p[2] != 128 || p[3] != 255)
                    {
                        ++bad;
                    }
                }
            }
            data.release();

            if (bad != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : texture %u pixels mismatch", getName(), bad);
                return 1;
            }
            return 0;
        }

        ComputeKernelPtr    mKernel;
        StructuredBufferPtr mBuffers[kBufferCount];
        uint32_t            mCounts[kBufferCount] {};
        PixelBuffer2DPtr    mTex;
        ReadbackHandle      mHandles[kBufferCount] {};
        ReadbackHandle      mPartialHandle {};
        ReadbackHandle      mTexHandle {};
    };


    /**
     * \brief K35：超过入池上限的大读回（E.2.7 遗留 ②）
     * \remarks 单次超过 16 MB 的读回不进 staging 池，按实际大小建一次性 staging，unmap 后立即释放。
     *          同一帧内读回一块 18 MB 的结构化缓冲与一块 64 B 的小缓冲，逐元素校验。小缓冲走池，
     *          确认两条路径同时在途时互不干扰。池的淘汰（闲置超时、总量上限）对外不可见，
     *          由后端的 debug 日志确认。
     */
    class CaseLargeReadback : public ComputeCase
    {
    public:
        static const uint32_t kLargeCount = 18u * 1024u * 1024u / sizeof(uint32_t);
        static const uint32_t kSmallCount = 16;

        const char *getName() const override { return "K35 large readback"; }
        uint32_t getRequiredCaps() const override
        {
            return kNeedStructuredBuffer | kNeedReadback;
        }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            mLarge = makeBuffer(kLargeCount, 0xA5000000u);
            mSmall = makeBuffer(kSmallCount, 0x5A000000u);
            return (mLarge != nullptr && mSmall != nullptr) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            mLargeHandle = mLarge->map(0, 0);
            mSmallHandle = mSmall->map(0, 0);
            return (mLargeHandle.isValid() && mSmallHandle.isValid()) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult verify() override
        {
            uint32_t failures = 0;
            failures += check(mLarge.get(), mLargeHandle, kLargeCount, 0xA5000000u, "large");
            failures += check(mSmall.get(), mSmallHandle, kSmallCount, 0x5A000000u, "small");
            return failures == 0 ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        static StructuredBufferPtr makeBuffer(uint32_t count, uint32_t tag)
        {
            Buffer init = allocBytes(sizeof(uint32_t) * size_t(count));
            uint32_t *p = reinterpret_cast<uint32_t *>(init.Data);
            for (uint32_t i = 0; i < count; ++i)
            {
                p[i] = tag ^ i;
            }
            StructuredBufferPtr sb = loadSB(StructuredBufferKind::kStructured, sizeof(uint32_t), count,
                kGPUShaderResource, kCPURead, init);
            // kVRAM 会接管 init.Data，这里只把指针摘掉以免 double-free
            init.Data = nullptr;
            init.DataSize = 0;
            return sb;
        }

        uint32_t check(RenderBuffer *buf, ReadbackHandle &handle, uint32_t count, uint32_t tag, const char *what)
        {
            Buffer data;
            TResult ret = unmapCheckSize(buf, handle, data, sizeof(uint32_t) * size_t(count));
            if (T3D_FAILED(ret))
            {
                APP_LOG_DEBUG("[%s] FAILED : %s unmap returned %d", getName(), what, (int)ret);
                return 1;
            }

            const uint32_t *out = reinterpret_cast<const uint32_t *>(data.Data);
            uint32_t mismatches = 0;
            uint32_t bad = 0, got = 0;
            for (uint32_t i = 0; i < count; ++i)
            {
                if (out[i] != (tag ^ i))
                {
                    if (mismatches == 0) { bad = i; got = out[i]; }
                    ++mismatches;
                }
            }
            data.release();

            if (mismatches != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : %s %u mismatches, first [%u] got 0x%08x expected 0x%08x",
                    getName(), what, mismatches, bad, got, tag ^ bad);
                return 1;
            }
            return 0;
        }

        StructuredBufferPtr mLarge;
        StructuredBufferPtr mSmall;
        ReadbackHandle      mLargeHandle {};
        ReadbackHandle      mSmallHandle {};
    };


    /**
     * \brief K36：不挂深度的颜色 RT 没有深度（E.4）
     * \remarks 同一张颜色纹理先与外部 D24S8 组成目标，深度清成 0；再换成只有这张颜色纹理的目标，
     *          以 LESS 在深度 0.5 处画绿。没有深度附件时深度测试恒通过，应全绿，与 D3D11 不绑 DSV 一致。
     *          GL 的 FBO 随颜色纹理复用，若换目标时没卸掉上次的外部深度，会读回黑；
     *          GL4 曾给每个颜色 RT 自带一个 D24S8 RBO，此时结果取决于 RBO 中未初始化的内容。
     */
    class CaseColorOnlyNoDepth : public ComputeCase
    {
    public:
        ~CaseColorOnlyNoDepth() override
        {
            mColorRT = nullptr;
            RenderTargetPtr none;
            releaseColorRT(mColor, mDepthRT);
            releaseColorRT(mDepth, none);
        }

        static const uint32_t kWidth = 16;
        static const uint32_t kHeight = 8;

        const char *getName() const override { return "K36 color-only target has no depth"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup())) return T3D_ERR_FAIL;

            mVB = createFullscreenVB(ndcZ(0.5f));

            DepthStencilDesc less;
            less.DepthWriteEnable = false;
            less.DepthFunc = CompareFunction::kLess;
            mDepthLess = T3D_RENDER_STATE_MGR.loadDepthStencilState(less);

            mColor = createColorRT("K36-Color", kWidth, kHeight, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
            mDepth = T3D_TEXTURE_MGR.createRenderTexture("K36-Depth", kWidth, kHeight,
                PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false, kCPUNone);
            if (!mVB || !mDepthLess || mColor == nullptr || mDepth == nullptr)
            {
                return T3D_ERR_FAIL;
            }
            mDepthRT = RenderTarget::create(mColor, mDepth);
            mColorRT = RenderTarget::create(mColor);
            return (mDepthRT != nullptr && mColorRT != nullptr) ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();

            ctx->setRenderTarget(mDepthRT.get());
            mDraw.bindStates(ctx);
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->clearDepthStencil(0.0f, 0);

            ctx->setRenderTarget(mColorRT.get());
            ctx->setViewport(kFullViewport);
            ctx->clearColor(ColorRGB::BLACK);
            ctx->beginPass();
            ctx->setVertexShader(mDraw.vs());
            ctx->setPixelShader(mDraw.greenPS());
            ctx->setDepthStencilState(mDepthLess.get());
            bindVertexBuffer(ctx, mVB.get());
            TResult ret = mDraw.draw(ctx);
            ctx->endPass();

            if (T3D_SUCCEEDED(ret))
            {
                mHandle = mapColorRT(mColor.get());
                ret = mHandle.isValid() ? T3D_OK : T3D_ERR_FAIL;
            }
            ctx->reset();
            return ret;
        }

        TResult verify() override
        {
            Buffer data;
            TResult ret = unmapColorRT(mColor.get(), mHandle, data);
            if (T3D_FAILED(ret)) return ret;

            uint32_t bad = 0;
            char first = '?';
            for (uint32_t y = 0; y < kHeight; ++y)
            {
                for (uint32_t x = 0; x < kWidth; ++x)
                {
                    const uint8_t *p = pixelAt(data, kWidth, kHeight, x, y);
                    const PixelClass c = (p != nullptr) ? classifyPixel(p) : PixelClass::kOther;
                    if (c != PixelClass::kGreen)
                    {
                        if (bad++ == 0) first = char(c);
                    }
                }
            }
            data.release();

            if (bad != 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : %u pixels not green, first got '%c'", getName(), bad, first);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        FullscreenDraw          mDraw;
        VertexBufferPtr         mVB;
        DepthStencilStatePtr    mDepthLess;
        RenderTexturePtr        mColor;
        RenderTexturePtr        mDepth;
        RenderTargetPtr         mDepthRT;
        RenderTargetPtr         mColorRT;
        ReadbackHandle          mHandle {};
    };

    /**
     * \brief G-15 纯 RHI 层负向契约回归（由原 TextureApp 剥离归位）
     * \remarks
     *   1. ctx->writeBuffer 必须拒绝纹理 PixelBuffer 资源（强制走 updateTexture）；
     *   2. ctx->updateTexture 拒绝 Usage::kImmutable、越界 TextureBox / mip / slice 与过小 rowPitch；
     *   3. D3D11 后端 Usage::kDynamic 纹理拒绝局部 TextureBox（Map(WRITE_DISCARD) 语义）。
     */
    class CaseTextureUpdateRHIContract : public ComputeCase
    {
    public:
        const char *getName() const override { return "K37 texture update RHI contract"; }
        uint32_t getRequiredCaps() const override { return 0; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            static PixelBuffer2DDesc sDesc = []()
            {
                PixelBuffer2DDesc d;
                d.width = 16;
                d.height = 16;
                d.mipmaps = 2;
                d.arraySize = 1;
                d.format = PixelFormat::E_PF_R8G8B8A8;
                return d;
            }();
            static PixelBuffer2DDesc sDynDesc = []()
            {
                PixelBuffer2DDesc d;
                d.width = 16;
                d.height = 16;
                d.mipmaps = 1;
                d.arraySize = 1;
                d.format = PixelFormat::E_PF_R8G8B8A8;
                return d;
            }();

            mImmutableDesc = PixelBuffer2DDesc{};
            mImmutableDesc.width = 16;
            mImmutableDesc.height = 16;
            mImmutableDesc.mipmaps = 2;
            mImmutableDesc.arraySize = 1;
            mImmutableDesc.format = PixelFormat::E_PF_R8G8B8A8;
            mImmutableDesc.buffer = allocBytes(16u * 16u * 4u + 8u * 8u * 4u);

            auto &mgr = T3D_RENDER_BUFFER_MGR;
            mStaticPB = mgr.loadPixelBuffer2D(&sDesc, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
            mImmutablePB = mgr.loadPixelBuffer2D(&mImmutableDesc, MemoryType::kVRAM, Usage::kImmutable, kCPUNone);
            mDynamicPB = mgr.loadPixelBuffer2D(&sDynDesc, MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);

            if (mStaticPB == nullptr || mImmutablePB == nullptr || mDynamicPB == nullptr)
            {
                APP_LOG_DEBUG("[%s] FAILED : failed to allocate PixelBuffer2D resources", getName());
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

        TResult record() override
        {
            mFailures = 0;
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            if (ctx == nullptr)
            {
                ++mFailures;
                return T3D_ERR_FAIL;
            }

            const size_t byteSize = 16u * 16u * 4u;
            Buffer writeBuf = allocBytes(byteSize);
            std::memset(writeBuf.Data, 0x5A, byteSize);
            const TextureBox fullBox{};

            // 1. writeBuffer 拒绝纹理 PixelBuffer 资源
            if (T3D_SUCCEEDED(ctx->writeBuffer(mStaticPB.get(), writeBuf, false, 0)))
            {
                APP_LOG_DEBUG("[%s] FAILED : writeBuffer unexpectedly accepted PixelBuffer2D", getName());
                ++mFailures;
            }

            // 2. updateTexture 拒绝 Usage::kImmutable
            if (T3D_SUCCEEDED(ctx->updateTexture(mImmutablePB.get(), 0, 0, fullBox, writeBuf.Data, 0, 0)))
            {
                APP_LOG_DEBUG("[%s] FAILED : updateTexture unexpectedly accepted Usage::kImmutable", getName());
                ++mFailures;
            }

            // 3. updateTexture 拒绝越界 box / mip / slice 与过小 rowPitch
            const TextureBox oobBox{12, 0, 0, 8, 8, 1};
            if (T3D_SUCCEEDED(ctx->updateTexture(mStaticPB.get(), 0, 0, oobBox, writeBuf.Data, 0, 0)))
            {
                APP_LOG_DEBUG("[%s] FAILED : updateTexture accepted out-of-bounds TextureBox", getName());
                ++mFailures;
            }
            if (T3D_SUCCEEDED(ctx->updateTexture(mStaticPB.get(), 4, 0, fullBox, writeBuf.Data, 0, 0)))
            {
                APP_LOG_DEBUG("[%s] FAILED : updateTexture accepted out-of-range mipLevel", getName());
                ++mFailures;
            }
            if (T3D_SUCCEEDED(ctx->updateTexture(mStaticPB.get(), 0, 2, fullBox, writeBuf.Data, 0, 0)))
            {
                APP_LOG_DEBUG("[%s] FAILED : updateTexture accepted out-of-range arraySlice", getName());
                ++mFailures;
            }
            if (T3D_SUCCEEDED(ctx->updateTexture(mStaticPB.get(), 0, 0, fullBox, writeBuf.Data, 32, 0)))
            {
                APP_LOG_DEBUG("[%s] FAILED : updateTexture accepted rowPitch smaller than tight row bytes", getName());
                ++mFailures;
            }

            // 4. D3D11 kDynamic 拒绝局部 TextureBox（Map(WRITE_DISCARD) 语义）
            if (currentBackendBit() == kBackendD3D11)
            {
                const TextureBox partialBox{0, 0, 0, 8, 8, 1};
                if (T3D_SUCCEEDED(ctx->updateTexture(mDynamicPB.get(), 0, 0, partialBox, writeBuf.Data, 0, 0)))
                {
                    APP_LOG_DEBUG("[%s] FAILED : D3D11 updateTexture accepted partial TextureBox on Usage::kDynamic", getName());
                    ++mFailures;
                }
            }

            writeBuf.release();

            return T3D_OK;
        }

        TResult verify() override
        {
            return (mFailures == 0) ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        PixelBuffer2DDesc   mImmutableDesc;
        PixelBuffer2DPtr    mStaticPB;
        PixelBuffer2DPtr    mImmutablePB;
        PixelBuffer2DPtr    mDynamicPB;
        uint32_t            mFailures {0};
    };

    /**
     * \brief G-16 纯 RHI 层 clearColor / clearColorRect 与底层状态隔离契约回归（由 OITApp 剥离归位）
     * \remarks
     *   1. 整目标 clearColor(ColorRGBA) 保留 alpha == 0.0f（不写死 1.0f）；
     *   2. 单附件 clearColor(index, ColorRGBA) 对 RGBA8 / RGBA16F（HDR 负值+小数 alpha）/ R32_UINT 独立清除；
     *   3. IndependentBlend ColorMask=0 + 激活 scissor 状态下 clearColor(ColorArray) 必须穿透生效并恢复掩码；
     *   4. 局部长度 ColorArray 仅更新前 N 个附件、保留尾部附件原值；
     *   5. clearColorRect 覆盖 RGBA8 / RGBA16F / R32_UINT 及 mip 1 子资源越界裁剪与 Y 轴方向校验；
     *   6. 负向契约：越界 attachmentIndex、超长 ColorArray、负起点 ClearRect、空矩形空操作、depth-only RT。
     */
    class CaseClearColorRHIContract : public ComputeCase
    {
    public:
        const char *getName() const override { return "K38 clearColor RHI contract"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            const uint32_t kSize = 16u;
            mRtRGBA8 = T3D_TEXTURE_MGR.createRenderTexture("K38-RGBA8", kSize, kSize,
                PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPURead);
            mRtRGBA16F = T3D_TEXTURE_MGR.createRenderTexture("K38-RGBA16F", kSize, kSize,
                PixelFormat::E_PF_R16G16B16A16_FLOAT, 1, 1, 0, false, kCPURead);
            mRtR32U = T3D_TEXTURE_MGR.createRenderTexture("K38-R32U", kSize, kSize,
                PixelFormat::E_PF_R32_UINT, 1, 1, 0, false, kCPURead);
            mRtMip = T3D_TEXTURE_MGR.createRenderTexture("K38-Mip", kSize, kSize,
                PixelFormat::E_PF_R8G8B8A8, 2, 1, 0, false, kCPURead);
            mRtDepth = T3D_TEXTURE_MGR.createRenderTexture("K38-Depth", kSize, kSize,
                PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false, kCPUNone);

            if (mRtRGBA8 == nullptr || mRtRGBA16F == nullptr
                || mRtR32U == nullptr || mRtMip == nullptr || mRtDepth == nullptr)
            {
                APP_LOG_DEBUG("[%s] FAILED : failed to create test render textures", getName());
                return T3D_ERR_FAIL;
            }

            RenderTextures mrtColors;
            mrtColors.push_back(mRtRGBA8);
            mrtColors.push_back(mRtRGBA16F);
            mrtColors.push_back(mRtR32U);
            mMrtTarget = RenderTarget::create(mrtColors, mRtDepth);
            mMip1Target = RenderTarget::create(mRtMip, TextureSubresource::mip(1),
                nullptr, TextureSubresource{});
            mDepthOnlyTarget = RenderTarget::create(static_cast<RenderTexture *>(nullptr), mRtDepth);

            BlendDesc maskDesc;
            maskDesc.IndependentBlendEnable = true;
            maskDesc.RenderTargetStates[0].ColorMask = kWriteMaskNone;
            maskDesc.RenderTargetStates[1].ColorMask = kWriteMaskRed;
            maskDesc.RenderTargetStates[2].ColorMask = kWriteMaskNone;
            mMaskedBlend = T3D_RENDER_STATE_MGR.loadBlendState(maskDesc);

            return (mMrtTarget != nullptr && mMip1Target != nullptr && mDepthOnlyTarget != nullptr)
                ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            mFailures = 0;
            mTestedRect = false;

            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            if (ctx == nullptr)
            {
                ++mFailures;
                return T3D_ERR_FAIL;
            }

            const RHICapabilities &caps = ctx->getCapabilities();
            const ReadbackRegion fullRegion{0, 0, Vector3::ZERO, Vector3::ZERO};
            const ReadbackRegion mip1Region{1, 0, Vector3::ZERO, Vector3::ZERO};

            auto checkContract = [this](const char *label, bool ok)
            {
                if (!ok)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s", getName(), label);
                    ++mFailures;
                }
            };

            // 1. Whole-target clearColor(ColorRGBA) with alpha == 0.0f
            ctx->setRenderTarget(mMrtTarget.get());
            ctx->clearColor(ColorRGBA(0.25f, 0.50f, 0.75f, 0.0f));
            mRbAllRGBA8 = ctx->map(mRtRGBA8->getPixelBuffer(), fullRegion);
            mRbAllRGBA16F = ctx->map(mRtRGBA16F->getPixelBuffer(), fullRegion);

            // 2. Per-attachment clearColor(index, ColorRGBA)
            ctx->clearColor(ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f));
            ctx->clearColor(0, ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f));
            ctx->clearColor(1, ColorRGBA(2.5f, -1.25f, 0.5f, 0.25f));
            ctx->clearColor(2, ColorRGBA(12345.0f, 0.0f, 0.0f, 0.0f));
            mRbPerAttach0 = ctx->map(mRtRGBA8->getPixelBuffer(), fullRegion);
            mRbPerAttach1 = ctx->map(mRtRGBA16F->getPixelBuffer(), fullRegion);
            mRbPerAttach2 = ctx->map(mRtR32U->getPixelBuffer(), fullRegion);

            // 3. Batch ColorArray clear under IndependentBlend ColorMask = 0 + active scissor
            if (mMaskedBlend != nullptr)
            {
                ctx->setBlendState(mMaskedBlend.get());
            }
            ctx->setScissorRect(0, 0, 2, 2);
            const ColorArray batchColors = {
                ColorRGBA(0.2f, 0.4f, 0.6f, 0.25f),
                ColorRGBA(-0.5f, 3.0f, 0.0f, 0.75f),
                ColorRGBA(42.0f, 0.0f, 0.0f, 0.0f)
            };
            ctx->clearColor(batchColors);
            mRbArray0 = ctx->map(mRtRGBA8->getPixelBuffer(), fullRegion);
            mRbArray1 = ctx->map(mRtRGBA16F->getPixelBuffer(), fullRegion);
            mRbArray2 = ctx->map(mRtR32U->getPixelBuffer(), fullRegion);

            // 4. Partial ColorArray clear (only RT0 and RT1; RT2 must preserve 42u)
            const ColorArray partialColors = {
                ColorRGBA(0.8f, 0.1f, 0.2f, 0.5f),
                ColorRGBA(0.125f, 0.25f, 0.5f, 0.0f)
            };
            ctx->clearColor(partialColors);
            mRbPartial0 = ctx->map(mRtRGBA8->getPixelBuffer(), fullRegion);
            mRbPartial1 = ctx->map(mRtRGBA16F->getPixelBuffer(), fullRegion);
            mRbPartial2 = ctx->map(mRtR32U->getPixelBuffer(), fullRegion);

            // 5. Optional clearColorRect on RGBA8, RGBA16F, R32_UINT, and mip 1 subresource
            if (caps.supportsClearColorRect)
            {
                mTestedRect = true;
                ctx->clearColor(0, ColorRGBA(0.0f, 0.0f, 1.0f, 0.0f));
                ctx->clearColorRect(0, ColorRGBA(1.0f, 0.5f, 0.0f, 0.5f), ClearRect{4, 2, 8, 6});
                mRbRectRGBA8 = ctx->map(mRtRGBA8->getPixelBuffer(), fullRegion);

                ctx->clearColor(1, ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                ctx->clearColorRect(1, ColorRGBA(1.5f, -0.5f, 0.25f, 0.0f), ClearRect{2, 4, 6, 5});
                mRbRectRGBA16F = ctx->map(mRtRGBA16F->getPixelBuffer(), fullRegion);

                ctx->clearColor(2, ColorRGBA(7.0f, 0.0f, 0.0f, 0.0f));
                ctx->clearColorRect(2, ColorRGBA(999.0f, 0.0f, 0.0f, 0.0f), ClearRect{3, 3, 5, 4});
                mRbRectR32U = ctx->map(mRtR32U->getPixelBuffer(), fullRegion);

                ctx->setRenderTarget(mMip1Target.get());
                ctx->clearColor(0, ColorRGBA(0.0f, 1.0f, 0.0f, 0.25f));
                ctx->clearColorRect(0, ColorRGBA(1.0f, 0.0f, 1.0f, 0.75f), ClearRect{2, 1, 10, 4});
                mRbRectMip1 = ctx->map(mRtMip->getPixelBuffer(), mip1Region);
                ctx->setRenderTarget(mMrtTarget.get());
            }

            // 6. Negative contracts
            checkContract("reject out-of-range attachmentIndex (3 on 3-RT MRT)",
                ctx->clearColor(3, ColorRGBA::WHITE) == T3D_ERR_OUT_OF_BOUND);
            checkContract("reject oversized ColorArray (4 on 3-RT MRT)",
                ctx->clearColor(ColorArray(4, ColorRGBA::WHITE)) == T3D_ERR_OUT_OF_BOUND);
            if (caps.supportsClearColorRect)
            {
                checkContract("reject clearColorRect out-of-range attachmentIndex",
                    ctx->clearColorRect(3, ColorRGBA::WHITE, ClearRect{0, 0, 4, 4}) == T3D_ERR_OUT_OF_BOUND);
                checkContract("reject clearColorRect negative origin",
                    ctx->clearColorRect(0, ColorRGBA::WHITE, ClearRect{-1, 0, 4, 4}) == T3D_ERR_INVALID_PARAM);
                checkContract("accept clearColorRect empty rect as no-op",
                    ctx->clearColorRect(0, ColorRGBA::WHITE, ClearRect{0, 0, 0, 4}) == T3D_OK);
            }

            ctx->setRenderTarget(mDepthOnlyTarget.get());
            checkContract("depth-only RT clearColor(color) is no-op T3D_OK",
                ctx->clearColor(ColorRGBA::BLACK) == T3D_OK);
            checkContract("depth-only RT clearColor(0, color) returns T3D_ERR_OUT_OF_BOUND",
                ctx->clearColor(0, ColorRGBA::BLACK) == T3D_ERR_OUT_OF_BOUND);

            ctx->reset();
            return T3D_OK;
        }

        TResult verify() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            if (ctx == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            const uint32_t kSize = 16u;
            Buffer dst;

            auto decodeHalf = [](uint16_t h) -> float
            {
                const uint32_t sign = (static_cast<uint32_t>(h & 0x8000u)) << 16;
                const uint32_t exp = (h >> 10) & 0x1Fu;
                const uint32_t mant = h & 0x03FFu;
                uint32_t bits = 0;
                if (exp == 0)
                {
                    if (mant == 0)
                    {
                        bits = sign;
                    }
                    else
                    {
                        uint32_t e = 127 - 14;
                        uint32_t m = mant;
                        while ((m & 0x0400u) == 0)
                        {
                            m <<= 1;
                            --e;
                        }
                        m &= 0x03FFu;
                        bits = sign | (e << 23) | (m << 13);
                    }
                }
                else if (exp == 31)
                {
                    bits = sign | 0x7F800000u | (mant << 13);
                }
                else
                {
                    bits = sign | ((exp + (127 - 15)) << 23) | (mant << 13);
                }
                float out = 0.0f;
                std::memcpy(&out, &bits, sizeof(out));
                return out;
            };

            auto toU8 = [](float v) -> uint8_t
            {
                const float clamped = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
                return static_cast<uint8_t>(std::lround(clamped * 255.0f));
            };

            auto checkRGBA8 = [&](const char *label, ReadbackHandle handle, uint32_t w, uint32_t h,
                const ClearRect &rect, const ColorRGBA &inside, const ColorRGBA &outside)
            {
                dst.release();
                if (T3D_FAILED(ctx->unmap(handle, dst)) || dst.Data == nullptr || dst.DataSize < static_cast<size_t>(w) * h * 4u)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (unmap failed)", getName(), label);
                    ++mFailures;
                    return;
                }
                const uint8_t expIn[4] = { toU8(inside.red()), toU8(inside.green()), toU8(inside.blue()), toU8(inside.alpha()) };
                const uint8_t expOut[4] = { toU8(outside.red()), toU8(outside.green()), toU8(outside.blue()), toU8(outside.alpha()) };
                uint32_t bad = 0;
                for (uint32_t y = 0; y < h; ++y)
                {
                    for (uint32_t x = 0; x < w; ++x)
                    {
                        const bool in = (static_cast<int32_t>(x) >= rect.x
                            && static_cast<int32_t>(x) < rect.x + static_cast<int32_t>(rect.width)
                            && static_cast<int32_t>(y) >= rect.y
                            && static_cast<int32_t>(y) < rect.y + static_cast<int32_t>(rect.height));
                        const uint8_t *exp = in ? expIn : expOut;
                        const uint8_t *px = dst.Data + (static_cast<size_t>(y) * w + x) * 4u;
                        for (int c = 0; c < 4; ++c)
                        {
                            if (std::abs(static_cast<int>(px[c]) - static_cast<int>(exp[c])) > 1)
                            {
                                ++bad;
                                break;
                            }
                        }
                    }
                }
                if (bad != 0)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (mismatched=%u)", getName(), label, bad);
                    ++mFailures;
                }
            };

            auto checkRGBA16F = [&](const char *label, ReadbackHandle handle, uint32_t w, uint32_t h,
                const ClearRect &rect, const ColorRGBA &inside, const ColorRGBA &outside)
            {
                dst.release();
                if (T3D_FAILED(ctx->unmap(handle, dst)) || dst.Data == nullptr || dst.DataSize < static_cast<size_t>(w) * h * 8u)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (unmap failed)", getName(), label);
                    ++mFailures;
                    return;
                }
                const float expIn[4] = { inside.red(), inside.green(), inside.blue(), inside.alpha() };
                const float expOut[4] = { outside.red(), outside.green(), outside.blue(), outside.alpha() };
                const uint16_t *px16 = reinterpret_cast<const uint16_t *>(dst.Data);
                uint32_t bad = 0;
                for (uint32_t y = 0; y < h; ++y)
                {
                    for (uint32_t x = 0; x < w; ++x)
                    {
                        const bool in = (static_cast<int32_t>(x) >= rect.x
                            && static_cast<int32_t>(x) < rect.x + static_cast<int32_t>(rect.width)
                            && static_cast<int32_t>(y) >= rect.y
                            && static_cast<int32_t>(y) < rect.y + static_cast<int32_t>(rect.height));
                        const float *exp = in ? expIn : expOut;
                        const size_t base = (static_cast<size_t>(y) * w + x) * 4u;
                        for (int c = 0; c < 4; ++c)
                        {
                            if (std::fabs(decodeHalf(px16[base + c]) - exp[c]) > 0.01f)
                            {
                                ++bad;
                                break;
                            }
                        }
                    }
                }
                if (bad != 0)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (mismatched=%u)", getName(), label, bad);
                    ++mFailures;
                }
            };

            auto checkR32U = [&](const char *label, ReadbackHandle handle, uint32_t w, uint32_t h,
                const ClearRect &rect, uint32_t inside, uint32_t outside)
            {
                dst.release();
                if (T3D_FAILED(ctx->unmap(handle, dst)) || dst.Data == nullptr || dst.DataSize < static_cast<size_t>(w) * h * 4u)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (unmap failed)", getName(), label);
                    ++mFailures;
                    return;
                }
                const uint32_t *px = reinterpret_cast<const uint32_t *>(dst.Data);
                uint32_t bad = 0;
                for (uint32_t y = 0; y < h; ++y)
                {
                    for (uint32_t x = 0; x < w; ++x)
                    {
                        const bool in = (static_cast<int32_t>(x) >= rect.x
                            && static_cast<int32_t>(x) < rect.x + static_cast<int32_t>(rect.width)
                            && static_cast<int32_t>(y) >= rect.y
                            && static_cast<int32_t>(y) < rect.y + static_cast<int32_t>(rect.height));
                        if (px[static_cast<size_t>(y) * w + x] != (in ? inside : outside))
                        {
                            ++bad;
                        }
                    }
                }
                if (bad != 0)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (mismatched=%u)", getName(), label, bad);
                    ++mFailures;
                }
            };

            const ClearRect whole{0, 0, kSize, kSize};
            checkRGBA8("whole-target clearColor(RGBA) RT0 alpha=0",
                mRbAllRGBA8, kSize, kSize, whole, ColorRGBA(0.25f, 0.50f, 0.75f, 0.0f), ColorRGBA::BLACK);
            checkRGBA16F("whole-target clearColor(RGBA) RT1 alpha=0",
                mRbAllRGBA16F, kSize, kSize, whole, ColorRGBA(0.25f, 0.50f, 0.75f, 0.0f), ColorRGBA::BLACK);

            checkRGBA8("per-attachment clearColor(0) RGBA8 transparent black",
                mRbPerAttach0, kSize, kSize, whole, ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f), ColorRGBA::BLACK);
            checkRGBA16F("per-attachment clearColor(1) RGBA16F HDR negative + alpha=0.25",
                mRbPerAttach1, kSize, kSize, whole, ColorRGBA(2.5f, -1.25f, 0.5f, 0.25f), ColorRGBA::BLACK);
            checkR32U("per-attachment clearColor(2) R32_UINT = 12345",
                mRbPerAttach2, kSize, kSize, whole, 12345u, 0u);

            checkRGBA8("ColorArray batch clear RT0 under ColorMask=0 + scissor",
                mRbArray0, kSize, kSize, whole, ColorRGBA(0.2f, 0.4f, 0.6f, 0.25f), ColorRGBA::BLACK);
            checkRGBA16F("ColorArray batch clear RT1 under ColorMask=R + scissor",
                mRbArray1, kSize, kSize, whole, ColorRGBA(-0.5f, 3.0f, 0.0f, 0.75f), ColorRGBA::BLACK);
            checkR32U("ColorArray batch clear RT2 R32_UINT = 42",
                mRbArray2, kSize, kSize, whole, 42u, 0u);

            checkRGBA8("partial ColorArray clear RT0 updated",
                mRbPartial0, kSize, kSize, whole, ColorRGBA(0.8f, 0.1f, 0.2f, 0.5f), ColorRGBA::BLACK);
            checkRGBA16F("partial ColorArray clear RT1 updated",
                mRbPartial1, kSize, kSize, whole, ColorRGBA(0.125f, 0.25f, 0.5f, 0.0f), ColorRGBA::BLACK);
            checkR32U("partial ColorArray clear RT2 preserved = 42",
                mRbPartial2, kSize, kSize, whole, 42u, 0u);

            if (mTestedRect)
            {
                checkRGBA8("clearColorRect RT0 RGBA8 [4,2,8,6] with alpha",
                    mRbRectRGBA8, kSize, kSize, ClearRect{4, 2, 8, 6},
                    ColorRGBA(1.0f, 0.5f, 0.0f, 0.5f), ColorRGBA(0.0f, 0.0f, 1.0f, 0.0f));
                checkRGBA16F("clearColorRect RT1 RGBA16F [2,4,6,5]",
                    mRbRectRGBA16F, kSize, kSize, ClearRect{2, 4, 6, 5},
                    ColorRGBA(1.5f, -0.5f, 0.25f, 0.0f), ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                checkR32U("clearColorRect RT2 R32_UINT [3,3,5,4]",
                    mRbRectR32U, kSize, kSize, ClearRect{3, 3, 5, 4}, 999u, 7u);
                checkRGBA8("clearColorRect mip1 8x8 clipped [2,1,10,4] -> [2,1,6,4]",
                    mRbRectMip1, 8u, 8u, ClearRect{2, 1, 6, 4},
                    ColorRGBA(1.0f, 0.0f, 1.0f, 0.75f), ColorRGBA(0.0f, 1.0f, 0.0f, 0.25f));
            }

            dst.release();
            return (mFailures == 0) ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        RenderTexturePtr    mRtRGBA8;
        RenderTexturePtr    mRtRGBA16F;
        RenderTexturePtr    mRtR32U;
        RenderTexturePtr    mRtMip;
        RenderTexturePtr    mRtDepth;
        RenderTargetPtr     mMrtTarget;
        RenderTargetPtr     mMip1Target;
        RenderTargetPtr     mDepthOnlyTarget;
        BlendStatePtr       mMaskedBlend;

        ReadbackHandle      mRbAllRGBA8 {};
        ReadbackHandle      mRbAllRGBA16F {};
        ReadbackHandle      mRbPerAttach0 {};
        ReadbackHandle      mRbPerAttach1 {};
        ReadbackHandle      mRbPerAttach2 {};
        ReadbackHandle      mRbArray0 {};
        ReadbackHandle      mRbArray1 {};
        ReadbackHandle      mRbArray2 {};
        ReadbackHandle      mRbPartial0 {};
        ReadbackHandle      mRbPartial1 {};
        ReadbackHandle      mRbPartial2 {};
        ReadbackHandle      mRbRectRGBA8 {};
        ReadbackHandle      mRbRectRGBA16F {};
        ReadbackHandle      mRbRectR32U {};
        ReadbackHandle      mRbRectMip1 {};

        bool                mTestedRect {false};
        uint32_t            mFailures {0};
    };

    // -------------------------------------------------------------------------
    // K39 : 设备丢失检测与上报 RHI 契约（G-17）
    // 1) 验证活动后端的 supportsDeviceLostDetection 能力位与真实健康态主动检测
    //    （D3D11 恒为 true；GL4 仅在 WGL/GL 上下文实际策略为 GL_LOSE_CONTEXT_ON_RESET 且存在查询入口时为 true）
    // 2) 验证普通 API 负向错误（非法参数）不会误报设备丢失
    // 3) 验证 getDeviceLostReasonName 全枚举覆盖
    // 4) 用隔离的最小 RHIContext 派生类验证跨线程 reportDeviceLost 状态机：
    //    保留首次根因、防二次覆盖、多线程并发竞争无撕裂、kNone 自动归类 kUnknown、consumePendingDeviceLost 消费幂等
    // 5) 验证 Agent 门面（isDeviceLost / getDeviceLostInfo / checkDeviceLost /
    //    addDeviceLostCallback / removeDeviceLostCallback / setExitOnDeviceLost）
    // 测试边界：本用例覆盖健康态、能力位一致、普通错误不误报与 Mock 首次上报状态机，
    //          不触发真实 TDR 驱动重置，亦不验证设备与 GPU 资源在线重建。
    // -------------------------------------------------------------------------
    class MockDeviceLostContext : public RHIContext
    {
    public:
        static SmartPtr<MockDeviceLostContext> create()
        {
            return T3D_NEW MockDeviceLostContext();
        }

        void triggerDeviceLost(const DeviceLostInfo &info)
        {
            reportDeviceLost(info);
        }

        TResult setViewProjectionTransform(const Matrix4 &, const Matrix4 &, bool = false) override { return T3D_OK; }
        RHIRenderTargetPtr createRenderWindow(RenderWindow *) override { return nullptr; }
        RHIPixelBuffer2DPtr createRenderTexture(PixelBuffer2D *) override { return nullptr; }
        TResult setRenderTarget(RenderTarget *) override { return T3D_OK; }
        TResult resetRenderTarget() override { return T3D_OK; }
        TResult setViewport(const Viewport &) override { return T3D_OK; }
        TResult setScissorRect(int32_t, int32_t, uint32_t, uint32_t) override { return T3D_OK; }
        using RHIContext::clearColor;
        TResult clearColor(const ColorRGBA &) override { return T3D_OK; }
        TResult clearColor(uint32_t, const ColorRGBA &) override { return T3D_OK; }
        TResult clearDepth(Real) override { return T3D_OK; }
        TResult clearDepthStencil(Real, uint32_t) override { return T3D_OK; }
        TResult clearStencil(uint32_t) override { return T3D_OK; }
        RHIBlendStatePtr createBlendState(BlendState *) override { return nullptr; }
        RHIDepthStencilStatePtr createDepthStencilState(DepthStencilState *) override { return nullptr; }
        RHIRasterizerStatePtr createRasterizerState(RasterizerState *) override { return nullptr; }
        RHISamplerStatePtr createSamplerState(SamplerState *) override { return nullptr; }
        TResult setBlendState(BlendState *) override { return T3D_OK; }
        TResult setDepthStencilState(DepthStencilState *) override { return T3D_OK; }
        TResult setRasterizerState(RasterizerState *) override { return T3D_OK; }
        RHIVertexDeclarationPtr createVertexDeclaration(VertexDeclaration *) override { return nullptr; }
        TResult setVertexDeclaration(VertexDeclaration *) override { return T3D_OK; }
        RHIVertexBufferPtr createVertexBuffer(VertexBuffer *) override { return nullptr; }
        TResult setVertexBuffers(uint32_t, const VertexBuffers &, const VertexStrides &, const VertexOffsets &) override { return T3D_OK; }
        RHIIndexBufferPtr createIndexBuffer(IndexBuffer *) override { return nullptr; }
        TResult setIndexBuffer(IndexBuffer *) override { return T3D_OK; }
        RHIConstantBufferPtr createConstantBuffer(ConstantBuffer *) override { return nullptr; }
        RHIStructuredBufferPtr createStructuredBuffer(StructuredBuffer *) override { return nullptr; }
        RHIPixelBuffer1DPtr createPixelBuffer1D(PixelBuffer1D *) override { return nullptr; }
        RHIPixelBuffer2DPtr createPixelBuffer2D(PixelBuffer2D *) override { return nullptr; }
        RHIPixelBuffer3DPtr createPixelBuffer3D(PixelBuffer3D *) override { return nullptr; }
        RHIPixelBufferCubemapPtr createPixelBufferCubemap(PixelBufferCubemap *) override { return nullptr; }
        RHIShaderPtr createVertexShader(ShaderVariant *) override { return nullptr; }
        TResult setVertexShader(ShaderVariant *) override { return T3D_OK; }
        TResult setVSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) override { return T3D_OK; }
        TResult setVSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) override { return T3D_OK; }
        TResult setVSSamplers(uint32_t, const Samplers &) override { return T3D_OK; }
        TResult setVSStructuredBuffers(uint32_t, const ShaderResourceBuffers &) override { return T3D_OK; }
        RHIShaderPtr createPixelShader(ShaderVariant *) override { return nullptr; }
        TResult setPixelShader(ShaderVariant *) override { return T3D_OK; }
        TResult setPSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) override { return T3D_OK; }
        TResult setPSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) override { return T3D_OK; }
        TResult setPSSamplers(uint32_t, const Samplers &) override { return T3D_OK; }
        TResult setPSStructuredBuffers(uint32_t, const ShaderResourceBuffers &) override { return T3D_OK; }
        RHIShaderPtr createHullShader(ShaderVariant *) override { return nullptr; }
        TResult setHullShader(ShaderVariant *) override { return T3D_OK; }
        TResult setHSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) override { return T3D_OK; }
        TResult setHSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) override { return T3D_OK; }
        TResult setHSSamplers(uint32_t, const Samplers &) override { return T3D_OK; }
        RHIShaderPtr createDomainShader(ShaderVariant *) override { return nullptr; }
        TResult setDomainShader(ShaderVariant *) override { return T3D_OK; }
        TResult setDSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) override { return T3D_OK; }
        TResult setDSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) override { return T3D_OK; }
        TResult setDSSamplers(uint32_t, const Samplers &) override { return T3D_OK; }
        RHIShaderPtr createGeometryShader(ShaderVariant *) override { return nullptr; }
        TResult setGeometryShader(ShaderVariant *) override { return T3D_OK; }
        TResult setGSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) override { return T3D_OK; }
        TResult setGSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) override { return T3D_OK; }
        TResult setGSSamplers(uint32_t, const Samplers &) override { return T3D_OK; }
        RHIShaderPtr createComputeShader(ShaderVariant *) override { return nullptr; }
        TResult setComputeShader(ShaderVariant *) override { return T3D_OK; }
        TResult setCSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) override { return T3D_OK; }
        TResult setCSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) override { return T3D_OK; }
        TResult setCSSamplers(uint32_t, const Samplers &) override { return T3D_OK; }
        TResult setCSStructuredBuffers(uint32_t, const ShaderResourceBuffers &) override { return T3D_OK; }
        TResult setCSUnorderedAccessBuffers(uint32_t, const UnorderedAccessBuffers &, const UAVInitialCounts &, const TextureSubresources &) override { return T3D_OK; }
        TResult dispatch(uint32_t, uint32_t, uint32_t) override { return T3D_OK; }
        TResult dispatchIndirect(RenderBuffer *, size_t) override { return T3D_OK; }
        TResult uavBarrier(const UnorderedAccessBuffers &) override { return T3D_OK; }
        TResult copyStructureCount(RenderBuffer *, size_t, RenderBuffer *) override { return T3D_OK; }
        TResult compileShader(ShaderVariant *) override { return T3D_OK; }
        TResult reflectShaderAllBindings(ShaderVariant *, ShaderConstantParams &, ShaderSamplerParams &) override { return T3D_OK; }
        TResult reflectSamplerBindings(ShaderVariant *, ShaderSamplerParams &) override { return T3D_OK; }
        TResult setPrimitiveType(PrimitiveType) override { return T3D_OK; }
        TResult render(uint32_t, uint32_t, uint32_t) override { return T3D_OK; }
        TResult render(uint32_t, uint32_t) override { return T3D_OK; }
        TResult renderIndexedInstanced(uint32_t, uint32_t, uint32_t, int32_t, uint32_t) override { return T3D_OK; }
        TResult renderInstanced(uint32_t, uint32_t, uint32_t, uint32_t) override { return T3D_OK; }
        TResult renderIndexedIndirect(RenderBuffer *, size_t) override { return T3D_OK; }
        TResult renderIndirect(RenderBuffer *, size_t) override { return T3D_OK; }
        TResult reset() override { return T3D_OK; }
        TResult blit(RenderTarget *, RenderTarget *, const Vector3 &, const Vector3 &, const Vector3, const TextureSubresource &, const TextureSubresource &) override { return T3D_OK; }
        TResult blit(Texture *, RenderTarget *, const Vector3 &, const Vector3 &, const Vector3, const TextureSubresource &, const TextureSubresource &) override { return T3D_OK; }
        TResult blit(RenderTarget *, Texture *, const Vector3 &, const Vector3 &, const Vector3, const TextureSubresource &, const TextureSubresource &) override { return T3D_OK; }
        TResult blit(Texture *, Texture *, const Vector3 &, const Vector3 &, const Vector3, const TextureSubresource &, const TextureSubresource &) override { return T3D_OK; }
        TResult copyTexture(PixelBuffer *, PixelBuffer *, const TextureSubresource &, const TextureSubresource &, const TextureBox &, uint32_t, uint32_t, uint32_t) override { return T3D_OK; }
        TResult copyBuffer(RenderBuffer *, RenderBuffer *, size_t, size_t, size_t) override { return T3D_OK; }
        TResult generateMips(PixelBuffer *) override { return T3D_OK; }
        TResult writeBuffer(RenderBuffer *, const Buffer &, bool, size_t) override { return T3D_OK; }
        TResult updateTexture(PixelBuffer *, uint32_t, uint32_t, const TextureBox &, const void *, uint32_t, uint32_t) override { return T3D_OK; }
        ReadbackHandle map(RenderBuffer *, size_t, size_t) override { return ReadbackHandle::invalid(); }
        ReadbackHandle map(RenderBuffer *, const ReadbackRegion &) override { return ReadbackHandle::invalid(); }
        TResult unmap(ReadbackHandle, Buffer &) override { return T3D_ERR_NOT_IMPLEMENT; }
        TResult beginRender() override { return T3D_OK; }
        TResult endRender() override { return T3D_OK; }
        TResult beginPass() override { return T3D_OK; }
        TResult endPass() override { return T3D_OK; }
    };

    class CaseDeviceLostRHIContract : public ComputeCase
    {
    public:
        const char *getName() const override { return "K39 device lost detection RHI contract"; }
        uint32_t getRequiredCaps() const override { return 0; }
        uint32_t getBackendMask() const override { return kBackendAll; }

        TResult setup() override
        {
            mFailures = 0;
            return T3D_OK;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            if (ctx == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            auto check = [&](const char *label, bool cond)
            {
                if (!cond)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s", getName(), label);
                    ++mFailures;
                }
            };

            const RHICapabilities &caps = ctx->getCapabilities();
            const uint32_t backendBit = currentBackendBit();

            // 1) 能力位校验
            if (backendBit == kBackendD3D11)
            {
                check("D3D11 supportsDeviceLostDetection == true", caps.supportsDeviceLostDetection);
            }
            check("Agent::getRenderCapabilities matches ctx",
                T3D_AGENT.getRenderCapabilities().supportsDeviceLostDetection == caps.supportsDeviceLostDetection);

            APP_LOG_DEBUG("[%s] active backend supportsDeviceLostDetection=%s (scope: healthy state + mock reporting; real TDR & online recovery out of scope)",
                getName(), caps.supportsDeviceLostDetection ? "true" : "false");

            // 2) 真实活动上下文健康态检查
            check("ctx->isDeviceLost() == false on healthy device", !ctx->isDeviceLost());
            const DeviceLostInfo healthyInfo = ctx->getDeviceLostInfo();
            check("ctx->getDeviceLostInfo().isLost() == false", !healthyInfo.isLost());
            check("ctx->getDeviceLostInfo().reason == kNone", healthyInfo.reason == DeviceLostReason::kNone);
            check("ctx->checkDeviceLost() == T3D_OK", ctx->checkDeviceLost() == T3D_OK);

            DeviceLostInfo pending {};
            check("ctx->consumePendingDeviceLost() == false on healthy device", !ctx->consumePendingDeviceLost(pending));

            check("Agent::isDeviceLost() == false", !T3D_AGENT.isDeviceLost());
            check("Agent::getDeviceLostInfo().isLost() == false", !T3D_AGENT.getDeviceLostInfo().isLost());
            check("Agent::checkDeviceLost() == T3D_OK", T3D_AGENT.checkDeviceLost() == T3D_OK);

            // 2b) 普通 API 负向错误（非法参数）不得误报设备丢失
            {
                const TResult badRet = ctx->updateTexture(nullptr, 0, 0, TextureBox{}, nullptr);
                check("ordinary invalid API call returns failure", T3D_FAILED(badRet));
                check("ordinary invalid API call does NOT trigger device lost", !ctx->isDeviceLost());
                check("checkDeviceLost remains T3D_OK after ordinary API error", ctx->checkDeviceLost() == T3D_OK);
            }

            // 3) DeviceLostReason 名称表校验
            check("reason name kNone", std::strcmp(getDeviceLostReasonName(DeviceLostReason::kNone), "None") == 0);
            check("reason name kDeviceHung", std::strcmp(getDeviceLostReasonName(DeviceLostReason::kDeviceHung), "DeviceHung") == 0);
            check("reason name kDeviceRemoved", std::strcmp(getDeviceLostReasonName(DeviceLostReason::kDeviceRemoved), "DeviceRemoved") == 0);
            check("reason name kDeviceReset", std::strcmp(getDeviceLostReasonName(DeviceLostReason::kDeviceReset), "DeviceReset") == 0);
            check("reason name kDriverInternal", std::strcmp(getDeviceLostReasonName(DeviceLostReason::kDriverInternal), "DriverInternal") == 0);
            check("reason name kInvalidCall", std::strcmp(getDeviceLostReasonName(DeviceLostReason::kInvalidCall), "InvalidCall") == 0);
            check("reason name kOutOfMemory", std::strcmp(getDeviceLostReasonName(DeviceLostReason::kOutOfMemory), "OutOfMemory") == 0);
            check("reason name kContextLost", std::strcmp(getDeviceLostReasonName(DeviceLostReason::kContextLost), "ContextLost") == 0);
            check("reason name kUnknown", std::strcmp(getDeviceLostReasonName(DeviceLostReason::kUnknown), "Unknown") == 0);

            // 4) 隔离 Mock 上下文验证跨线程上报、第一现场保留与消费幂等性
            {
                SmartPtr<MockDeviceLostContext> mock = MockDeviceLostContext::create();
                check("mock initial isDeviceLost == false", !mock->isDeviceLost());
                check("mock initial checkDeviceLost == T3D_OK", mock->checkDeviceLost() == T3D_OK);

                DeviceLostInfo firstInfo;
                firstInfo.reason = DeviceLostReason::kDeviceHung;
                firstInfo.nativeCode = static_cast<int64_t>(0x887A0006u);
                firstInfo.backend = "Direct3D11";
                firstInfo.operation = "IDXGISwapChain::Present";
                firstInfo.message = "DXGI_ERROR_DEVICE_HUNG simulated on worker thread";

                std::thread worker([&]() {
                    mock->triggerDeviceLost(firstInfo);
                });
                worker.join();

                // 第二次级联失败不应覆盖第一现场
                DeviceLostInfo secondInfo;
                secondInfo.reason = DeviceLostReason::kDeviceReset;
                secondInfo.nativeCode = static_cast<int64_t>(0x887A0007u);
                secondInfo.backend = "Direct3D11";
                secondInfo.operation = "ID3D11DeviceContext::Map";
                secondInfo.message = "DXGI_ERROR_DEVICE_RESET secondary cascade";
                mock->triggerDeviceLost(secondInfo);

                check("mock isDeviceLost == true after worker report", mock->isDeviceLost());
                check("mock checkDeviceLost == T3D_ERR_RENDER_DEVICE_LOST",
                    mock->checkDeviceLost() == T3D_ERR_RENDER_DEVICE_LOST);

                const DeviceLostInfo snap = mock->getDeviceLostInfo();
                check("mock preserves first root-cause reason", snap.reason == DeviceLostReason::kDeviceHung);
                check("mock preserves first nativeCode", snap.nativeCode == static_cast<int64_t>(0x887A0006u));
                check("mock preserves first operation", snap.operation == "IDXGISwapChain::Present");

                DeviceLostInfo consumed {};
                check("mock first consumePendingDeviceLost == true", mock->consumePendingDeviceLost(consumed));
                check("mock consumed matches firstInfo",
                    consumed.reason == firstInfo.reason
                    && consumed.nativeCode == firstInfo.nativeCode
                    && consumed.operation == firstInfo.operation);
                check("mock second consumePendingDeviceLost == false (idempotent)",
                    !mock->consumePendingDeviceLost(consumed));
            }

            // kNone 自动归类 kUnknown 验证
            {
                SmartPtr<MockDeviceLostContext> mock2 = MockDeviceLostContext::create();
                DeviceLostInfo emptyReason;
                emptyReason.reason = DeviceLostReason::kNone;
                emptyReason.backend = "Mock";
                emptyReason.operation = "Test";
                emptyReason.message = "empty reason fallback";
                mock2->triggerDeviceLost(emptyReason);
                check("kNone normalized to kUnknown",
                    mock2->isDeviceLost() && mock2->getDeviceLostInfo().reason == DeviceLostReason::kUnknown);
            }

            // 4b) 多工作线程并发竞争上报：有且仅有一个获胜根因且无字段撕裂，消费全局仅一次
            {
                SmartPtr<MockDeviceLostContext> mockRace = MockDeviceLostContext::create();
                constexpr uint32_t kNumRacers = 4;
                std::atomic<bool> go {false};
                std::vector<std::thread> racers;
                racers.reserve(kNumRacers);
                for (uint32_t i = 0; i < kNumRacers; ++i)
                {
                    racers.emplace_back([&, i]()
                    {
                        DeviceLostInfo raceInfo;
                        raceInfo.reason = DeviceLostReason::kDeviceReset;
                        raceInfo.nativeCode = static_cast<int64_t>(0x8253u + i);
                        raceInfo.backend = "OpenGL4";
                        raceInfo.operation = String("RacerOp_") + std::to_string(i);
                        raceInfo.message = String("Concurrent reset #") + std::to_string(i);
                        while (!go.load(std::memory_order_acquire))
                        {
                            std::this_thread::yield();
                        }
                        mockRace->triggerDeviceLost(raceInfo);
                    });
                }
                go.store(true, std::memory_order_release);
                for (auto &t : racers)
                {
                    t.join();
                }

                check("race mock isDeviceLost == true", mockRace->isDeviceLost());
                const DeviceLostInfo winner = mockRace->getDeviceLostInfo();
                const int64_t winnerIdx = winner.nativeCode - static_cast<int64_t>(0x8253u);
                const bool winnerValid = (winnerIdx >= 0 && winnerIdx < static_cast<int64_t>(kNumRacers));
                check("race winner nativeCode in valid range", winnerValid);
                if (winnerValid)
                {
                    const String expectedOp = String("RacerOp_") + std::to_string(winnerIdx);
                    const String expectedMsg = String("Concurrent reset #") + std::to_string(winnerIdx);
                    check("race winner fields consistent (no tearing)",
                        winner.operation == expectedOp && winner.message == expectedMsg);
                }

                DeviceLostInfo raceConsumed {};
                check("race first consumePendingDeviceLost == true", mockRace->consumePendingDeviceLost(raceConsumed));
                check("race consumed equals winner snapshot",
                    raceConsumed.nativeCode == winner.nativeCode && raceConsumed.operation == winner.operation);
                check("race second consumePendingDeviceLost == false", !mockRace->consumePendingDeviceLost(raceConsumed));
            }

            // 5) Agent 回调注册/注销与 exitOnDeviceLost 策略契约
            {
                check("addDeviceLostCallback(nullptr) returns 0",
                    T3D_AGENT.addDeviceLostCallback(nullptr) == 0);

                const DeviceLostCallbackHandle h1 = T3D_AGENT.addDeviceLostCallback([](const DeviceLostInfo &) {});
                const DeviceLostCallbackHandle h2 = T3D_AGENT.addDeviceLostCallback([](const DeviceLostInfo &) {});
                check("handles are non-zero and distinct", h1 != 0 && h2 != 0 && h1 != h2);

                T3D_AGENT.removeDeviceLostCallback(0);
                T3D_AGENT.removeDeviceLostCallback(999999999ull);
                T3D_AGENT.removeDeviceLostCallback(h1);
                T3D_AGENT.removeDeviceLostCallback(h2);

                const bool prevExit = T3D_AGENT.isExitOnDeviceLost();
                check("default isExitOnDeviceLost == true", prevExit);
                T3D_AGENT.setExitOnDeviceLost(false);
                check("setExitOnDeviceLost(false) applied", !T3D_AGENT.isExitOnDeviceLost());
                T3D_AGENT.setExitOnDeviceLost(prevExit);
                check("setExitOnDeviceLost restored", T3D_AGENT.isExitOnDeviceLost() == prevExit);
            }

            return T3D_OK;
        }

        TResult verify() override
        {
            return (mFailures == 0) ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        uint32_t mFailures {0};
    };

    //--------------------------------------------------------------------------
    // K40 : MRT 附件布局与绑定校验 RHI 契约（G-21）
    //--------------------------------------------------------------------------

    /**
     * \brief G-21 MRT 附件数量、下标、空槽、用途、子资源、兼容性与双源混合限制回归
     * \remarks
     *   1. 覆盖 0 / 1 / 8 / 9 个颜色附件（9 附件在 create 写入固定数组前明确返回 nullptr）；
     *   2. 覆盖越界索引（setColorSubresource 返回 T3D_ERR_OUT_OF_BOUND，getRenderTexture/getColorSubresource 安全返回）；
     *   3. 覆盖稀疏 MRT 空槽（RenderTarget::create 含 nullptr 槽位明确返回 nullptr）；
     *   4. 覆盖空 RT（0 色 + 0 深）、颜色/深度用途错配、非法 mip/slice（含 mipCount > 1 与防溢出）、
     *      所选 mip 尺寸不匹配、层数不匹配、MSAA 采样数/质量不匹配；
     *   5. 验证所有非法 setRenderTarget 均在提交前失败且不破坏已有 RT 绑定（哨兵色读回核验）；
     *   6. 验证双源混合单颜色输出限制（MRT 上 setBlendState 拒绝、切 MRT 后直接 render 拒绝）；
     *   7. 验证合法的 depth-only、Cube 单面渲染、mip1(16x16)+depth(16x16)、8 附件 MRT 清屏与 4x MSAA 均可用。
     */
    class CaseMRTAttachmentValidationContract : public ComputeCase
    {
    public:
        const char *getName() const override { return "K40 MRT attachment validation RHI contract"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup()))
            {
                return T3D_ERR_FAIL;
            }

            constexpr uint32_t kSize = 16u;
            constexpr uint32_t kBigSize = 32u;

            for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
            {
                const String name = String("K40-Color16-") + std::to_string(i);
                mColors16[i] = T3D_TEXTURE_MGR.createRenderTexture(name, kSize, kSize,
                    PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPURead);
                if (mColors16[i] == nullptr)
                {
                    return T3D_ERR_FAIL;
                }
            }

            mColorExtra16 = T3D_TEXTURE_MGR.createRenderTexture("K40-Color16-Extra", kSize, kSize,
                PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPURead);
            mColor32Mip2 = T3D_TEXTURE_MGR.createRenderTexture("K40-Color32-Mip2", kBigSize, kBigSize,
                PixelFormat::E_PF_R8G8B8A8, 2, 1, 0, false, kCPURead);
            mDepth16 = T3D_TEXTURE_MGR.createRenderTexture("K40-Depth16", kSize, kSize,
                PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false, kCPUNone);
            mDepth32Mip2 = T3D_TEXTURE_MGR.createRenderTexture("K40-Depth32-Mip2", kBigSize, kBigSize,
                PixelFormat::E_PF_D24_UNORM_S8_UINT, 2, 1, 0, false, kCPUNone);

            mCubeColor = T3D_TEXTURE_MGR.createRenderTexture("K40-CubeColor", TEXTURE_TYPE::TT_CUBE,
                kSize, kSize, 1, PixelFormat::E_PF_R8G8B8A8, 1, false, kCPURead);
            mCubeDepth = T3D_TEXTURE_MGR.createRenderTexture("K40-CubeDepth", TEXTURE_TYPE::TT_CUBE,
                kSize, kSize, 1, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, false, kCPUNone);

            mColor4xQ0 = T3D_TEXTURE_MGR.createRenderTexture("K40-Color4x-Q0", kSize, kSize,
                PixelFormat::E_PF_R8G8B8A8, 1, 4, 0, false, kCPUNone);
            mDepth4xQ0 = T3D_TEXTURE_MGR.createRenderTexture("K40-Depth4x-Q0", kSize, kSize,
                PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 4, 0, false, kCPUNone);
            mDepth4xQ1 = T3D_TEXTURE_MGR.createRenderTexture("K40-Depth4x-Q1", kSize, kSize,
                PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 4, 1, false, kCPUNone);

            BlendDesc normalDesc;
            mNormalBlend = T3D_RENDER_STATE_MGR.loadBlendState(normalDesc);

            const RHICapabilities &caps = T3D_AGENT.getActiveRHIContext()->getCapabilities();
            if (caps.supportsDualSourceBlend)
            {
                BlendDesc dualDesc;
                dualDesc.RenderTargetStates[0].BlendEnable = true;
                dualDesc.RenderTargetStates[0].SrcBlend = BlendFactor::kOne;
                dualDesc.RenderTargetStates[0].DestBlend = BlendFactor::kSrc1Color;
                dualDesc.RenderTargetStates[0].SrcBlendAlpha = BlendFactor::kOne;
                dualDesc.RenderTargetStates[0].DstBlendAlpha = BlendFactor::kZero;
                mDualSrcBlend = T3D_RENDER_STATE_MGR.loadBlendState(dualDesc);
            }

            if (mColorExtra16 == nullptr || mColor32Mip2 == nullptr || mDepth16 == nullptr
                || mDepth32Mip2 == nullptr || mCubeColor == nullptr || mCubeDepth == nullptr
                || mColor4xQ0 == nullptr || mDepth4xQ0 == nullptr || mDepth4xQ1 == nullptr
                || mNormalBlend == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            return T3D_OK;
        }

        TResult record() override
        {
            mFailures = 0;
            mTested8MRT = false;

            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            if (ctx == nullptr)
            {
                ++mFailures;
                return T3D_ERR_FAIL;
            }

            const RHICapabilities &caps = ctx->getCapabilities();
            auto check = [this](const char *label, bool ok)
            {
                if (!ok)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s", getName(), label);
                    ++mFailures;
                }
            };

            // 1. 能力上限
            check("maxColorAttachments in [1, T3D_MAX_RENDER_TARGET]",
                caps.maxColorAttachments >= 1u && caps.maxColorAttachments <= T3D_MAX_RENDER_TARGET);

            // 2. 9 个颜色附件（超限）必须在 create 写入固定数组前明确拒绝
            {
                RenderTextures colors9;
                for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    colors9.push_back(mColors16[i].get());
                }
                colors9.push_back(mColorExtra16.get());
                RenderTargetPtr rt9 = RenderTarget::create(colors9, mDepth16.get());
                check("9 color attachments rejected at RenderTarget::create", rt9 == nullptr);
            }

            // 3. 空槽（稀疏 MRT）必须在 create 时明确拒绝
            {
                RenderTextures sparseMiddle = { mColors16[0].get(), nullptr, mColors16[1].get() };
                RenderTextures sparseHead = { nullptr, mColors16[0].get() };
                RenderTextures sparseTail = { mColors16[0].get(), nullptr };
                check("sparse MRT (middle null) rejected", RenderTarget::create(sparseMiddle, mDepth16.get()) == nullptr);
                check("sparse MRT (head null) rejected", RenderTarget::create(sparseHead, mDepth16.get()) == nullptr);
                check("sparse MRT (tail null) rejected", RenderTarget::create(sparseTail, nullptr) == nullptr);
            }

            // 4. 越界下标防护（setColorSubresource / getRenderTexture / getColorSubresource）
            {
                RenderTargetPtr rt1 = RenderTarget::create(mColors16[0].get(), mDepth16.get());
                RenderTargetPtr rtDepthOnly = RenderTarget::create(static_cast<RenderTexture *>(nullptr), mDepth16.get());
                check("setColorSubresource(0) on 1-color RT succeeds",
                    rt1 != nullptr && rt1->setColorSubresource(0, TextureSubresource::mip(0)) == T3D_OK);
                check("setColorSubresource(1) on 1-color RT returns OUT_OF_BOUND",
                    rt1 != nullptr && rt1->setColorSubresource(1, TextureSubresource::mip(0)) == T3D_ERR_OUT_OF_BOUND);
                check("setColorSubresource(8) returns OUT_OF_BOUND",
                    rt1 != nullptr && rt1->setColorSubresource(8, TextureSubresource::mip(0)) == T3D_ERR_OUT_OF_BOUND);
                check("setColorSubresource(0) on 0-color depth-only RT returns OUT_OF_BOUND",
                    rtDepthOnly != nullptr && rtDepthOnly->setColorSubresource(0, TextureSubresource::mip(0)) == T3D_ERR_OUT_OF_BOUND);
                check("getRenderTexture(8) safely returns nullptr", rt1 != nullptr && rt1->getRenderTexture(8) == nullptr);
                check("getColorSubresource(8) safely returns default",
                    rt1 != nullptr && rt1->getColorSubresource(8).isDefault());
            }

            // 5. 先绑定哨兵 RT 并清为红，随后执行全部非法 setRenderTarget，验证均失败且不破坏已有绑定
            RenderTargetPtr sentinelRT = RenderTarget::create(mColors16[0].get(), mDepth16.get());
            check("bind sentinel RT succeeds", T3D_SUCCEEDED(ctx->setRenderTarget(sentinelRT.get())));
            check("clear sentinel RT red succeeds", T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f))));

            // 5a. 空 RT（0 颜色 + 0 深度）
            {
                RenderTargetPtr emptySingle = RenderTarget::create(static_cast<RenderTexture *>(nullptr), nullptr);
                RenderTargetPtr emptyList = RenderTarget::create(RenderTextures{}, nullptr);
                check("setRenderTarget(empty single RT) fails",
                    emptySingle != nullptr && T3D_FAILED(ctx->setRenderTarget(emptySingle.get())));
                check("setRenderTarget(empty list RT) fails",
                    emptyList != nullptr && T3D_FAILED(ctx->setRenderTarget(emptyList.get())));
            }

            // 5b. 颜色 / 深度用途错配
            {
                RenderTargetPtr depthAsColor = RenderTarget::create(mDepth16.get(), nullptr);
                RenderTargetPtr colorAsDepth = RenderTarget::create(mColors16[0].get(), mColors16[1].get());
                check("depth texture in color slot rejected",
                    ctx->setRenderTarget(depthAsColor.get()) == T3D_ERR_INVALID_PARAM);
                check("color texture in depth slot rejected",
                    ctx->setRenderTarget(colorAsDepth.get()) == T3D_ERR_INVALID_PARAM);
            }

            // 5c. 非法 mip / slice 子资源
            {
                RenderTargetPtr badMip = RenderTarget::create(mColor32Mip2.get(), TextureSubresource::mip(2),
                    nullptr, TextureSubresource{});
                RenderTargetPtr badMipCount = RenderTarget::create(mColor32Mip2.get(), TextureSubresource{0, 2, 0, 1},
                    nullptr, TextureSubresource{});
                RenderTargetPtr badSlice2D = RenderTarget::create(mColors16[0].get(), TextureSubresource::slice(1),
                    nullptr, TextureSubresource{});
                RenderTargetPtr badSliceCube = RenderTarget::create(mCubeColor.get(), TextureSubresource::slice(6),
                    nullptr, TextureSubresource{});
                RenderTargetPtr badSliceRange = RenderTarget::create(mCubeColor.get(), TextureSubresource{0, 1, 4, 3},
                    nullptr, TextureSubresource{});
                RenderTargetPtr badSliceOverflow = RenderTarget::create(mCubeColor.get(), TextureSubresource{0, 1, 1, 0xFFFFFFFFu},
                    nullptr, TextureSubresource{});
                RenderTargetPtr badDepthMip = RenderTarget::create(static_cast<RenderTexture *>(nullptr), TextureSubresource{},
                    mDepth32Mip2.get(), TextureSubresource::mip(2));

                check("mipLevel out of range rejected", ctx->setRenderTarget(badMip.get()) == T3D_ERR_OUT_OF_BOUND);
                check("mipCount > 1 rejected", ctx->setRenderTarget(badMipCount.get()) == T3D_ERR_INVALID_PARAM);
                check("2D slice out of range rejected", ctx->setRenderTarget(badSlice2D.get()) == T3D_ERR_OUT_OF_BOUND);
                check("cube slice 6 out of range rejected", ctx->setRenderTarget(badSliceCube.get()) == T3D_ERR_OUT_OF_BOUND);
                check("cube slice range overflow rejected", ctx->setRenderTarget(badSliceRange.get()) == T3D_ERR_OUT_OF_BOUND);
                check("sliceCount uint32 wraparound rejected", ctx->setRenderTarget(badSliceOverflow.get()) == T3D_ERR_OUT_OF_BOUND);
                check("depth mipLevel out of range rejected", ctx->setRenderTarget(badDepthMip.get()) == T3D_ERR_OUT_OF_BOUND);
            }

            // 5d. 尺寸与层数不匹配
            {
                RenderTextures sizeMismatchColors = { mColors16[0].get(), mColor32Mip2.get() };
                RenderTargetPtr rtColorSizeMismatch = RenderTarget::create(sizeMismatchColors, nullptr);
                RenderTargetPtr rtDepthSizeMismatch = RenderTarget::create(mColors16[0].get(), mDepth32Mip2.get());
                RenderTargetPtr rtMipSizeMismatch = RenderTarget::create(mColor32Mip2.get(), TextureSubresource::mip(0),
                    mDepth32Mip2.get(), TextureSubresource::mip(1));
                RenderTargetPtr rtLayerMismatch = RenderTarget::create(mCubeColor.get(), TextureSubresource::slice(0),
                    mCubeDepth.get(), TextureSubresource{});

                check("color-color size mismatch rejected",
                    ctx->setRenderTarget(rtColorSizeMismatch.get()) == T3D_ERR_INVALID_PARAM);
                check("color-depth size mismatch rejected",
                    ctx->setRenderTarget(rtDepthSizeMismatch.get()) == T3D_ERR_INVALID_PARAM);
                check("mip0 color + mip1 depth size mismatch rejected",
                    ctx->setRenderTarget(rtMipSizeMismatch.get()) == T3D_ERR_INVALID_PARAM);
                check("single slice color + layered depth mismatch rejected",
                    ctx->setRenderTarget(rtLayerMismatch.get()) == T3D_ERR_INVALID_PARAM);
            }

            // 5e. MSAA 采样数与质量不匹配
            {
                RenderTargetPtr rtSampleColorDepth = RenderTarget::create(mColor4xQ0.get(), mDepth16.get());
                RenderTextures msaaMixedColors = { mColor4xQ0.get(), mColors16[0].get() };
                RenderTargetPtr rtSampleColorColor = RenderTarget::create(msaaMixedColors, nullptr);
                RenderTargetPtr rtQualityMismatch = RenderTarget::create(mColor4xQ0.get(), mDepth4xQ1.get());

                check("4x color + 1x depth mismatch rejected",
                    ctx->setRenderTarget(rtSampleColorDepth.get()) == T3D_ERR_INVALID_PARAM);
                check("4x color + 1x color mismatch rejected",
                    ctx->setRenderTarget(rtSampleColorColor.get()) == T3D_ERR_INVALID_PARAM);
                check("4x quality 0 + 4x quality 1 mismatch rejected",
                    ctx->setRenderTarget(rtQualityMismatch.get()) == T3D_ERR_INVALID_PARAM);
            }

            // 5f. 不重新 setRenderTarget，直接对仍保持绑定的 sentinelRT 清屏为绿色，验证旧绑定未被破坏
            check("clear sentinel RT green without rebinding succeeds",
                T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 1.0f, 0.0f, 1.0f))));
            const ReadbackRegion fullRegion{0, 0, Vector3::ZERO, Vector3::ZERO};
            mRbSentinel = ctx->map(mColors16[0]->getPixelBuffer(), fullRegion);

            // 6. 合法组合验证：mip1 (16x16) + 16x16 depth、4x MSAA 同质、depth-only、Cube 单面
            {
                RenderTargetPtr mipMatchRT = RenderTarget::create(mColor32Mip2.get(), TextureSubresource::mip(1),
                    mDepth16.get(), TextureSubresource::mip(0));
                check("32x32 mip1 (16x16) + 16x16 depth succeeds", T3D_SUCCEEDED(ctx->setRenderTarget(mipMatchRT.get())));
                check("clear mip1 color succeeds", T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 0.0f, 1.0f, 1.0f))));

                RenderTargetPtr msaaMatchRT = RenderTarget::create(mColor4xQ0.get(), mDepth4xQ0.get());
                check("4x color + 4x depth (same quality) succeeds", T3D_SUCCEEDED(ctx->setRenderTarget(msaaMatchRT.get())));
                check("clear 4x color succeeds", T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.5f, 0.5f, 0.5f, 1.0f))));

                RenderTargetPtr depthOnlySingle = RenderTarget::create(static_cast<RenderTexture *>(nullptr), mDepth16.get());
                RenderTargetPtr depthOnlyEmptyList = RenderTarget::create(RenderTextures{}, mDepth16.get());
                check("depth-only (single overload) succeeds", T3D_SUCCEEDED(ctx->setRenderTarget(depthOnlySingle.get())));
                check("depth-only clearDepthStencil succeeds", T3D_SUCCEEDED(ctx->clearDepthStencil(1.0f, 0)));
                check("depth-only clearColor(0) returns OUT_OF_BOUND",
                    ctx->clearColor(0, ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f)) == T3D_ERR_OUT_OF_BOUND);
                check("depth-only (empty list overload) succeeds", T3D_SUCCEEDED(ctx->setRenderTarget(depthOnlyEmptyList.get())));

                RenderTargetPtr cubeFace0 = RenderTarget::create(mCubeColor.get(), TextureSubresource::slice(0),
                    mCubeDepth.get(), TextureSubresource::slice(0));
                RenderTargetPtr cubeFace2 = RenderTarget::create(mCubeColor.get(), TextureSubresource::slice(2),
                    mCubeDepth.get(), TextureSubresource::slice(2));
                check("cube face 0 bind succeeds", T3D_SUCCEEDED(ctx->setRenderTarget(cubeFace0.get())));
                check("cube face 0 clear blue succeeds", T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 0.0f, 1.0f, 1.0f))));
                check("cube face 2 bind succeeds", T3D_SUCCEEDED(ctx->setRenderTarget(cubeFace2.get())));
                check("cube face 2 clear green succeeds", T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 1.0f, 0.0f, 1.0f))));
                mRbCubeFace0 = ctx->map(mCubeColor->getPixelBuffer(), ReadbackRegion{0, 0, Vector3::ZERO, Vector3::ZERO});
                mRbCubeFace2 = ctx->map(mCubeColor->getPixelBuffer(), ReadbackRegion{0, 2, Vector3::ZERO, Vector3::ZERO});
            }

            // 7. 8 颜色附件 MRT 绑定与批量清屏读回
            if (caps.maxColorAttachments >= T3D_MAX_RENDER_TARGET)
            {
                mTested8MRT = true;
                RenderTextures colors8;
                ColorArray clearColors8;
                for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    colors8.push_back(mColors16[i].get());
                    clearColors8.push_back(ColorRGBA(static_cast<Real>(i + 1) / 8.0f,
                        static_cast<Real>(8 - i) / 8.0f, 0.25f, 1.0f));
                }
                RenderTargetPtr rt8 = RenderTarget::create(colors8, mDepth16.get());
                check("8 color attachments create succeeds", rt8 != nullptr && rt8->getNumOfRenderTextures() == T3D_MAX_RENDER_TARGET);
                check("8 color attachments setRenderTarget succeeds", rt8 != nullptr && T3D_SUCCEEDED(ctx->setRenderTarget(rt8.get())));
                check("8 color attachments clearColor(ColorArray) succeeds", T3D_SUCCEEDED(ctx->clearColor(clearColors8)));
                mRbMrt0 = ctx->map(mColors16[0]->getPixelBuffer(), fullRegion);
                mRbMrt7 = ctx->map(mColors16[7]->getPixelBuffer(), fullRegion);
            }

            // 8. 双源混合单颜色输出限制
            if (caps.supportsDualSourceBlend && mDualSrcBlend != nullptr)
            {
                RenderTextures mrt2 = { mColors16[0].get(), mColors16[1].get() };
                RenderTargetPtr rt2 = RenderTarget::create(mrt2, mDepth16.get());
                RenderTargetPtr rt1 = RenderTarget::create(mColors16[0].get(), mDepth16.get());

                // 顺序 A：先绑 2-MRT，再 setBlendState(dualSrc) 必须被拒绝
                check("bind 2-MRT for dual-source check succeeds", T3D_SUCCEEDED(ctx->setRenderTarget(rt2.get())));
                check("setBlendState(normal) on 2-MRT succeeds", T3D_SUCCEEDED(ctx->setBlendState(mNormalBlend.get())));
                check("setBlendState(dual-source) on 2-MRT rejected",
                    ctx->setBlendState(mDualSrcBlend.get()) == T3D_ERR_INVALID_PARAM);

                // 顺序 B：先在单颜色 RT 绑双源混合，再切到 2-MRT 不换 BlendState 直接绘制必须被拒绝；换回普通 BlendState 后恢复
                check("bind 1-RT for dual-source succeeds", T3D_SUCCEEDED(ctx->setRenderTarget(rt1.get())));
                mDraw.bindStates(ctx);
                ctx->setViewport(kFullViewport);
                check("setBlendState(dual-source) on 1-RT succeeds", T3D_SUCCEEDED(ctx->setBlendState(mDualSrcBlend.get())));
                check("switch to 2-MRT after dual-source succeeds", T3D_SUCCEEDED(ctx->setRenderTarget(rt2.get())));
                ctx->beginPass();
                ctx->setVertexShader(mDraw.vs());
                ctx->setPixelShader(mDraw.whitePS());
                check("draw on 2-MRT with active dual-source blend rejected",
                    mDraw.draw(ctx) == T3D_ERR_INVALID_PARAM);
                check("switch back to normal blend on 2-MRT succeeds", T3D_SUCCEEDED(ctx->setBlendState(mNormalBlend.get())));
                check("draw on 2-MRT after switching to normal blend succeeds", T3D_SUCCEEDED(mDraw.draw(ctx)));
                ctx->endPass();
            }

            ctx->reset();
            return T3D_OK;
        }

        TResult verify() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            if (ctx == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            auto toU8 = [](float v) -> uint8_t
            {
                const float clamped = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
                return static_cast<uint8_t>(std::lround(clamped * 255.0f));
            };

            Buffer dst;
            auto verifySolidRGBA8 = [&](const char *label, ReadbackHandle handle, uint32_t w, uint32_t h, const ColorRGBA &expected)
            {
                dst.release();
                if (T3D_FAILED(ctx->unmap(handle, dst)) || dst.Data == nullptr || dst.DataSize < static_cast<size_t>(w) * h * 4u)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (unmap failed)", getName(), label);
                    ++mFailures;
                    return;
                }
                const uint8_t exp[4] = { toU8(expected.red()), toU8(expected.green()), toU8(expected.blue()), toU8(expected.alpha()) };
                uint32_t bad = 0;
                for (uint32_t i = 0; i < w * h; ++i)
                {
                    const uint8_t *px = dst.Data + static_cast<size_t>(i) * 4u;
                    for (int c = 0; c < 4; ++c)
                    {
                        if (std::abs(static_cast<int>(px[c]) - static_cast<int>(exp[c])) > 1)
                        {
                            ++bad;
                            break;
                        }
                    }
                }
                if (bad != 0)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (mismatched=%u)", getName(), label, bad);
                    ++mFailures;
                }
            };

            verifySolidRGBA8("sentinel RT binding preserved (green)", mRbSentinel, 16, 16, ColorRGBA(0.0f, 1.0f, 0.0f, 1.0f));
            verifySolidRGBA8("cube face 0 preserved (blue)", mRbCubeFace0, 16, 16, ColorRGBA(0.0f, 0.0f, 1.0f, 1.0f));
            verifySolidRGBA8("cube face 2 cleared (green)", mRbCubeFace2, 16, 16, ColorRGBA(0.0f, 1.0f, 0.0f, 1.0f));
            if (mTested8MRT)
            {
                verifySolidRGBA8("8-MRT slot 0 color", mRbMrt0, 16, 16, ColorRGBA(1.0f / 8.0f, 8.0f / 8.0f, 0.25f, 1.0f));
                verifySolidRGBA8("8-MRT slot 7 color", mRbMrt7, 16, 16, ColorRGBA(8.0f / 8.0f, 1.0f / 8.0f, 0.25f, 1.0f));
            }

            dst.release();
            return (mFailures == 0) ? T3D_OK : T3D_ERR_FAIL;
        }

    private:
        FullscreenDraw          mDraw;
        RenderTexturePtr        mColors16[T3D_MAX_RENDER_TARGET];
        RenderTexturePtr        mColorExtra16;
        RenderTexturePtr        mColor32Mip2;
        RenderTexturePtr        mDepth16;
        RenderTexturePtr        mDepth32Mip2;
        RenderTexturePtr        mCubeColor;
        RenderTexturePtr        mCubeDepth;
        RenderTexturePtr        mColor4xQ0;
        RenderTexturePtr        mDepth4xQ0;
        RenderTexturePtr        mDepth4xQ1;
        BlendStatePtr           mNormalBlend;
        BlendStatePtr           mDualSrcBlend;

        ReadbackHandle          mRbSentinel;
        ReadbackHandle          mRbCubeFace0;
        ReadbackHandle          mRbCubeFace2;
        ReadbackHandle          mRbMrt0;
        ReadbackHandle          mRbMrt7;
        bool                    mTested8MRT {false};
        uint32_t                mFailures {0};
    };

    //--------------------------------------------------------------------------
    // K41 : G-22 纹理创建失败传播、异步失败隔离与 RenderTexture resize 事务回滚契约
    //--------------------------------------------------------------------------
    class CaseTextureCreationAndResizeContract : public ComputeCase
    {
    public:
        const char *getName() const override { return "K41_TextureCreationAndResizeContract"; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        TResult setup() override
        {
            return T3D_OK;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            if (ctx == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            mFailures = 0;

            auto check = [&](const char *label, bool cond)
            {
                if (!cond)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s", getName(), label);
                    ++mFailures;
                }
            };

            auto toU8 = [](float v) -> uint8_t
            {
                const float clamped = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
                return static_cast<uint8_t>(std::lround(clamped * 255.0f));
            };

            auto verifySolidRGBA8Now = [&](const char *label, PixelBuffer *pb,
                uint32_t mipLevel, uint32_t arraySlice, uint32_t w, uint32_t h, const ColorRGBA &expected)
            {
                ReadbackHandle rbHandle = ctx->map(pb, ReadbackRegion{mipLevel, arraySlice, Vector3::ZERO, Vector3::ZERO});
                if (!rbHandle.isValid())
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (map failed)", getName(), label);
                    ++mFailures;
                    return;
                }
                Buffer dst;
                if (T3D_FAILED(ctx->unmap(rbHandle, dst)) || dst.Data == nullptr || dst.DataSize < static_cast<size_t>(w) * h * 4u)
                {
                    dst.release();
                    APP_LOG_DEBUG("[%s] FAILED : %s (unmap failed)", getName(), label);
                    ++mFailures;
                    return;
                }
                const uint8_t exp[4] = { toU8(expected.red()), toU8(expected.green()), toU8(expected.blue()), toU8(expected.alpha()) };
                uint32_t bad = 0;
                for (uint32_t i = 0; i < w * h; ++i)
                {
                    const uint8_t *px = dst.Data + i * 4u;
                    for (int c = 0; c < 4; ++c)
                    {
                        if (std::abs(int(px[c]) - int(exp[c])) > 2)
                        {
                            ++bad;
                            break;
                        }
                    }
                }
                if (bad != 0)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (%u/%u pixels mismatch, first=(%u,%u,%u,%u) exp=(%u,%u,%u,%u))",
                        getName(), label, bad, w * h,
                        dst.Data[0], dst.Data[1], dst.Data[2], dst.Data[3],
                        exp[0], exp[1], exp[2], exp[3]);
                    ++mFailures;
                }
                dst.release();
            };

            // 先清空先前用例可能留下的失败通知队列
            {
                TArray<ResourceCreationFailure> drained;
                ctx->consumeResourceCreationFailures(drained);
            }

            // -----------------------------------------------------------------
            // 1. 同步创建参数非法：返回 nullptr、不残留缓存、同名合法重试成功
            // -----------------------------------------------------------------
            {
                // 1a. 非正方形 Cubemap
                const String cubeName = "K41-SyncFail-Cube";
                CubemapPtr badCube = T3D_TEXTURE_MGR.createCubemap(
                    cubeName, 16, 8, PixelFormat::E_PF_R8G8B8A8, Buffer(), 1, 1, 0, Tiny3D::UUID::INVALID, Usage::kStatic);
                check("sync fail: non-square cubemap returns nullptr", badCube == nullptr);
                check("sync fail: non-square cubemap leaves no cache", T3D_TEXTURE_MGR.getResource(cubeName) == nullptr);
                CubemapPtr goodCube = T3D_TEXTURE_MGR.createCubemap(
                    cubeName, 16, 16, PixelFormat::E_PF_R8G8B8A8, Buffer(), 1, 1, 0, Tiny3D::UUID::INVALID, Usage::kStatic);
                check("sync retry: same-name valid cubemap succeeds", goodCube != nullptr && !goodCube->isCreationFailed());
                if (goodCube != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(goodCube);
                }

                // 1b. 非 6 倍数的 CubemapArray
                const String cubeArrName = "K41-SyncFail-CubeArray";
                CubemapArrayPtr badCubeArr = T3D_TEXTURE_MGR.createCubemapArray(
                    cubeArrName, 16, 16, PixelFormat::E_PF_R8G8B8A8, 5, Buffer(), 1, 1, 0, Usage::kStatic);
                check("sync fail: cubemap array size=5 returns nullptr", badCubeArr == nullptr);
                check("sync fail: cubemap array leaves no cache", T3D_TEXTURE_MGR.getResource(cubeArrName) == nullptr);
                CubemapArrayPtr goodCubeArr = T3D_TEXTURE_MGR.createCubemapArray(
                    cubeArrName, 16, 16, PixelFormat::E_PF_R8G8B8A8, 12, Buffer(), 1, 1, 0, Usage::kStatic);
                check("sync retry: same-name valid cubemap array succeeds", goodCubeArr != nullptr && !goodCubeArr->isCreationFailed());
                if (goodCubeArr != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(goodCubeArr);
                }

                // 1c. 超长 mip 链（1D / 2D / 3D / RenderTexture）
                const String mip1DName = "K41-SyncFail-Mip1D";
                Texture1DPtr bad1D = T3D_TEXTURE_MGR.createTexture1D(
                    mip1DName, 8, PixelFormat::E_PF_R8G8B8A8, Buffer(), 5, Usage::kStatic);
                check("sync fail: 1D mipmaps=5 for w=8 returns nullptr", bad1D == nullptr);
                check("sync fail: 1D leaves no cache", T3D_TEXTURE_MGR.getResource(mip1DName) == nullptr);
                Texture1DPtr good1D = T3D_TEXTURE_MGR.createTexture1D(
                    mip1DName, 8, PixelFormat::E_PF_R8G8B8A8, Buffer(), 4, Usage::kStatic);
                check("sync retry: same-name valid 1D succeeds", good1D != nullptr && !good1D->isCreationFailed());
                if (good1D != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(good1D);
                }

                const String mip2DName = "K41-SyncFail-Mip2D";
                Texture2DPtr bad2D = T3D_TEXTURE_MGR.createTexture2D(
                    mip2DName, 8, 8, PixelFormat::E_PF_R8G8B8A8, Buffer(), 5, 1, 0, Tiny3D::UUID::INVALID, Usage::kStatic);
                check("sync fail: 2D mipmaps=5 for 8x8 returns nullptr", bad2D == nullptr);
                check("sync fail: 2D leaves no cache", T3D_TEXTURE_MGR.getResource(mip2DName) == nullptr);
                Texture2DPtr good2D = T3D_TEXTURE_MGR.createTexture2D(
                    mip2DName, 8, 8, PixelFormat::E_PF_R8G8B8A8, Buffer(), 4, 1, 0, Tiny3D::UUID::INVALID, Usage::kStatic);
                check("sync retry: same-name valid 2D succeeds", good2D != nullptr && !good2D->isCreationFailed());
                if (good2D != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(good2D);
                }

                const String mip3DName = "K41-SyncFail-Mip3D";
                Texture3DPtr bad3D = T3D_TEXTURE_MGR.createTexture3D(
                    mip3DName, 4, 4, 4, PixelFormat::E_PF_R8G8B8A8, Buffer(), 4, Usage::kStatic);
                check("sync fail: 3D mipmaps=4 for 4x4x4 returns nullptr", bad3D == nullptr);
                check("sync fail: 3D leaves no cache", T3D_TEXTURE_MGR.getResource(mip3DName) == nullptr);
                Texture3DPtr good3D = T3D_TEXTURE_MGR.createTexture3D(
                    mip3DName, 4, 4, 4, PixelFormat::E_PF_R8G8B8A8, Buffer(), 3, Usage::kStatic);
                check("sync retry: same-name valid 3D succeeds", good3D != nullptr && !good3D->isCreationFailed());
                if (good3D != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(good3D);
                }

                const String badRtCubeName = "K41-SyncFail-RTCube";
                RenderTexturePtr badRtCube = T3D_TEXTURE_MGR.createRenderTexture(
                    badRtCubeName, TEXTURE_TYPE::TT_CUBE, 16, 8, 1, PixelFormat::E_PF_R8G8B8A8, 1, true);
                check("sync fail: non-square cube RenderTexture returns nullptr", badRtCube == nullptr);
                check("sync fail: cube RenderTexture leaves no cache", T3D_TEXTURE_MGR.getResource(badRtCubeName) == nullptr);
                RenderTexturePtr goodRtCube = T3D_TEXTURE_MGR.createRenderTexture(
                    badRtCubeName, TEXTURE_TYPE::TT_CUBE, 16, 16, 1, PixelFormat::E_PF_R8G8B8A8, 1, true);
                check("sync retry: same-name valid cube RenderTexture succeeds", goodRtCube != nullptr && !goodRtCube->isCreationFailed());
                if (goodRtCube != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(goodRtCube);
                }
            }

            // -----------------------------------------------------------------
            // 2. 真实后端创建失败（超大尺寸 65536x65536）：
            //    覆盖单线程同步返回 nullptr 与 RHI 线程异步 Pending -> Failed
            // -----------------------------------------------------------------
            {
                const bool rhiThreadActive = T3D_RHI_THREAD.isRunning();
                const String failTexName = "K41-BackendFail-Tex2D";
                const String failRtName = "K41-BackendFail-RT";

                Texture2DPtr failTex = T3D_TEXTURE_MGR.createTexture2D(
                    failTexName, 65536, 65536, PixelFormat::E_PF_R8G8B8A8, Buffer(), 1, 1, 0, Tiny3D::UUID::INVALID, Usage::kStatic);
                RenderTexturePtr failRt = T3D_TEXTURE_MGR.createRenderTexture(
                    failRtName, 65536, 65536, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true, kCPURead);

                if (!rhiThreadActive)
                {
                    // 单线程模式：后端执行同步完成，失败必须直接返回 nullptr 且无残留缓存
                    check("single-thread backend fail: 65536x65536 Texture2D returns nullptr", failTex == nullptr);
                    check("single-thread backend fail: 65536x65536 RenderTexture returns nullptr", failRt == nullptr);
                    check("single-thread backend fail: Texture2D leaves no cache", T3D_TEXTURE_MGR.getResource(failTexName) == nullptr);
                    check("single-thread backend fail: RenderTexture leaves no cache", T3D_TEXTURE_MGR.getResource(failRtName) == nullptr);

                    TArray<ResourceCreationFailure> failures;
                    check("single-thread backend fail: failure notification reported",
                        ctx->consumeResourceCreationFailures(failures) && failures.size() >= 2);
                }
                else
                {
                    // RHI 线程模式：入队时返回外壳对象，同步执行后标记为 kFailed 并隔离消费与缓存
                    check("rhi-thread backend fail: Texture2D handle created for async exec", failTex != nullptr);
                    check("rhi-thread backend fail: RenderTexture handle created for async exec", failRt != nullptr);

                    T3D_AGENT.syncRHIThread();

                    if (failTex != nullptr)
                    {
                        check("rhi-thread backend fail: Texture2D state is kFailed",
                            failTex->isCreationFailed()
                            && failTex->getCreationState() == RHIResource::CreationState::kFailed
                            && T3D_FAILED(failTex->getCreationError()));
                        check("rhi-thread backend fail: Texture2D isInvalidated", failTex->isInvalidated());
                    }
                    if (failRt != nullptr)
                    {
                        check("rhi-thread backend fail: RenderTexture state is kFailed",
                            failRt->isCreationFailed()
                            && failRt->getCreationState() == RHIResource::CreationState::kFailed
                            && T3D_FAILED(failRt->getCreationError()));
                        check("rhi-thread backend fail: RenderTexture isInvalidated", failRt->isInvalidated());
                    }

                    TArray<ResourceCreationFailure> failures;
                    check("rhi-thread backend fail: failure notifications reported",
                        ctx->consumeResourceCreationFailures(failures) && failures.size() >= 2);

                    // 缓存不能把已失败的资源当作可用项返回
                    check("rhi-thread backend fail: getResource hides failed Texture2D",
                        T3D_TEXTURE_MGR.getResource(failTexName) == nullptr);
                    check("rhi-thread backend fail: getResource hides failed RenderTexture",
                        T3D_TEXTURE_MGR.getResource(failRtName) == nullptr);

                    // 消费侧所有 API 必须明确拒绝已失败资源
                    if (failRt != nullptr)
                    {
                        RenderTargetPtr badRT = RenderTarget::create(failRt.get(), nullptr);
                        check("rhi-thread backend fail: setRenderTarget rejects failed RT",
                            T3D_FAILED(ctx->setRenderTarget(badRT.get())));
                        check("rhi-thread backend fail: generateMips rejects failed RT",
                            T3D_FAILED(ctx->generateMips(failRt->getPixelBuffer())));
                        uint32_t dummyPixel = 0xFFFFFFFFu;
                        check("rhi-thread backend fail: updateTexture rejects failed RT",
                            T3D_FAILED(ctx->updateTexture(failRt->getPixelBuffer(), 0, 0, TextureBox{0, 0, 0, 1, 1, 1}, &dummyPixel, 4, 4)));
                        check("rhi-thread backend fail: map rejects failed RT",
                            !ctx->map(failRt->getPixelBuffer(), ReadbackRegion{0, 0, Vector3::ZERO, Vector3::ZERO}).isValid());
                        PixelBuffers badPbs = { failRt->getPixelBuffer() };
                        check("rhi-thread backend fail: setPSPixelBuffers rejects failed RT",
                            T3D_FAILED(ctx->setPSPixelBuffers(0, badPbs)));
                        check("rhi-thread backend fail: resize rejects failed RT",
                            T3D_FAILED(failRt->resize(16, 16)));
                    }
                }

                // 无论单线程还是 RHI 线程，不手工 unload，直接以同名+合法尺寸重试必须成功且返回全新可用对象
                Texture2DPtr retryTex = T3D_TEXTURE_MGR.createTexture2D(
                    failTexName, 16, 16, PixelFormat::E_PF_R8G8B8A8, Buffer(), 1, 1, 0, Tiny3D::UUID::INVALID, Usage::kStatic);
                RenderTexturePtr retryRt = T3D_TEXTURE_MGR.createRenderTexture(
                    failRtName, 16, 16, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true, kCPURead);
                T3D_AGENT.syncRHIThread();

                check("same-name retry after backend fail: Texture2D succeeds & ready",
                    retryTex != nullptr && retryTex != failTex && retryTex->isReady() && !retryTex->isCreationFailed());
                check("same-name retry after backend fail: RenderTexture succeeds & ready",
                    retryRt != nullptr && retryRt != failRt && retryRt->isReady() && !retryRt->isCreationFailed());

                if (retryRt != nullptr)
                {
                    RenderTargetPtr okTarget = RenderTarget::create(retryRt.get(), nullptr);
                    check("same-name retry RT: bind & clear succeeds",
                        T3D_SUCCEEDED(ctx->setRenderTarget(okTarget.get()))
                        && T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.25f, 0.75f, 0.5f, 1.0f))));
                    verifySolidRGBA8Now("same-name retry RT readback",
                        retryRt->getPixelBuffer(), 0, 0, 16, 16, ColorRGBA(0.25f, 0.75f, 0.5f, 1.0f));
                    T3D_TEXTURE_MGR.unload(retryRt);
                }
                if (retryTex != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(retryTex);
                }
            }

            // -----------------------------------------------------------------
            // 3. 自动完整 mip 链（mipmaps == 0）：1024^2 -> 256^2 -> 1024^2 对应 11 -> 9 -> 11
            // -----------------------------------------------------------------
            {
                const String autoDimName = "K41-AutoMip-DimOverload";
                RenderTexturePtr autoRt = T3D_TEXTURE_MGR.createRenderTexture(
                    autoDimName, TEXTURE_TYPE::TT_2D, 1024, 1024, 1,
                    PixelFormat::E_PF_R8G8B8A8, 0, true, kCPURead, kGPUGenerateMips);
                check("auto mip (dim overload): created with 11 mips",
                    autoRt != nullptr && autoRt->isAutoMipmaps()
                    && autoRt->getWidth() == 1024 && autoRt->getHeight() == 1024 && autoRt->getMipmaps() == 11);

                if (autoRt != nullptr)
                {
                    // 1024^2 -> 256^2 (9 mips)
                    check("auto mip: resize 1024->256 succeeds", T3D_SUCCEEDED(autoRt->resize(256, 256)));
                    check("auto mip: after resize 256^2 has 9 mips",
                        autoRt->isAutoMipmaps() && autoRt->getWidth() == 256 && autoRt->getHeight() == 256 && autoRt->getMipmaps() == 9);

                    RenderTargetPtr rt256 = RenderTarget::create(autoRt.get(), nullptr);
                    check("auto mip 256^2: bind/clear/generateMips succeeds",
                        T3D_SUCCEEDED(ctx->setRenderTarget(rt256.get()))
                        && T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f)))
                        && T3D_SUCCEEDED(ctx->generateMips(autoRt->getPixelBuffer())));
                    verifySolidRGBA8Now("auto mip 256^2 mip8 (1x1) is red",
                        autoRt->getPixelBuffer(), 8, 0, 1, 1, ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f));

                    // 256^2 -> 1024^2 (11 mips)
                    check("auto mip: resize 256->1024 succeeds", T3D_SUCCEEDED(autoRt->resize(1024, 1024)));
                    check("auto mip: after resize 1024^2 restored to 11 mips",
                        autoRt->isAutoMipmaps() && autoRt->getWidth() == 1024 && autoRt->getHeight() == 1024 && autoRt->getMipmaps() == 11);

                    RenderTargetPtr rt1024 = RenderTarget::create(autoRt.get(), nullptr);
                    check("auto mip 1024^2: bind/clear/generateMips succeeds",
                        T3D_SUCCEEDED(ctx->setRenderTarget(rt1024.get()))
                        && T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 0.0f, 1.0f, 1.0f)))
                        && T3D_SUCCEEDED(ctx->generateMips(autoRt->getPixelBuffer())));
                    verifySolidRGBA8Now("auto mip 1024^2 mip10 (1x1) is blue",
                        autoRt->getPixelBuffer(), 10, 0, 1, 1, ColorRGBA(0.0f, 0.0f, 1.0f, 1.0f));

                    T3D_TEXTURE_MGR.unload(autoRt);
                }

                // 验证普通 2D 重载 mipmaps == 0 同样保留自动完整链意图
                const String auto2DName = "K41-AutoMip-2DOverload";
                RenderTexturePtr autoRt2D = T3D_TEXTURE_MGR.createRenderTexture(
                    auto2DName, 1024, 1024, PixelFormat::E_PF_R8G8B8A8, 0, 1, 0, true);
                check("auto mip (2D overload): 1024^2 -> 11 mips",
                    autoRt2D != nullptr && autoRt2D->isAutoMipmaps() && autoRt2D->getMipmaps() == 11);
                if (autoRt2D != nullptr)
                {
                    check("auto mip (2D overload): 1024->256 -> 9 mips",
                        T3D_SUCCEEDED(autoRt2D->resize(256, 256)) && autoRt2D->getMipmaps() == 9);
                    check("auto mip (2D overload): 256->1024 -> 11 mips",
                        T3D_SUCCEEDED(autoRt2D->resize(1024, 1024)) && autoRt2D->getMipmaps() == 11);
                    T3D_TEXTURE_MGR.unload(autoRt2D);
                }
            }

            // -----------------------------------------------------------------
            // 4. 显式 mip 数超限时明确拒绝并保持原资源完好
            // -----------------------------------------------------------------
            {
                const String expName = "K41-ExplicitMip";
                RenderTexturePtr expRt = T3D_TEXTURE_MGR.createRenderTexture(
                    expName, 32, 32, PixelFormat::E_PF_R8G8B8A8, 5, 1, 0, true, kCPURead);
                check("explicit mip: 32x32 with mipmaps=5 created",
                    expRt != nullptr && !expRt->isAutoMipmaps() && expRt->getMipmaps() == 5);

                if (expRt != nullptr)
                {
                    RenderTargetPtr rtTarget = RenderTarget::create(expRt.get(), nullptr);
                    check("explicit mip: initial clear cyan succeeds",
                        T3D_SUCCEEDED(ctx->setRenderTarget(rtTarget.get()))
                        && T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 1.0f, 1.0f, 1.0f))));

                    // 8x8 完整链仅 4 级 < 显式 5 级：必须明确拒绝
                    check("explicit mip: resize 32->8 with mip=5 rejected",
                        expRt->resize(8, 8) == T3D_ERR_INVALID_PARAM);
                    check("explicit mip: desc preserved as 32x32 mip=5 after failure",
                        expRt->getWidth() == 32 && expRt->getHeight() == 32 && expRt->getMipmaps() == 5);
                    // 同目标尺寸重复调用不得提前返回 T3D_OK
                    check("explicit mip: repeat failed resize(8,8) still rejected",
                        expRt->resize(8, 8) == T3D_ERR_INVALID_PARAM);
                    // 原内容完好
                    verifySolidRGBA8Now("explicit mip: original 32x32 content preserved",
                        expRt->getPixelBuffer(), 0, 0, 32, 32, ColorRGBA(0.0f, 1.0f, 1.0f, 1.0f));
                    // 合法缩小到 16x16（完整链 5 级 >= 5）成功
                    check("explicit mip: valid resize 32->16 with mip=5 succeeds",
                        T3D_SUCCEEDED(expRt->resize(16, 16))
                        && expRt->getWidth() == 16 && expRt->getHeight() == 16 && expRt->getMipmaps() == 5);

                    T3D_TEXTURE_MGR.unload(expRt);
                }
            }

            // -----------------------------------------------------------------
            // 5. 重建失败（参数非法 & 真实后端分配失败）时事务性回滚：
            //    原尺寸、原 GPU 内容、原 RTV/SRV 视图均保持可用，同尺寸重试不提前返回，合法重试成功
            // -----------------------------------------------------------------
            {
                // 5a. Cube RT 非正方形 resize 失败回滚
                const String cubeRtName = "K41-Rollback-CubeRT";
                RenderTexturePtr cubeRt = T3D_TEXTURE_MGR.createRenderTexture(
                    cubeRtName, TEXTURE_TYPE::TT_CUBE, 16, 16, 1,
                    PixelFormat::E_PF_R8G8B8A8, 1, true, kCPURead);
                check("cube rollback: 16x16 cube RT created", cubeRt != nullptr);
                if (cubeRt != nullptr)
                {
                    RenderTargetPtr face0 = RenderTarget::create(cubeRt.get(), TextureSubresource::slice(0), nullptr, TextureSubresource{});
                    check("cube rollback: initial clear face0 green succeeds",
                        T3D_SUCCEEDED(ctx->setRenderTarget(face0.get()))
                        && T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(0.0f, 1.0f, 0.0f, 1.0f))));

                    check("cube rollback: non-square resize(32,16) rejected",
                        cubeRt->resize(32, 16) == T3D_ERR_INVALID_PARAM);
                    check("cube rollback: dims preserved 16x16",
                        cubeRt->getWidth() == 16 && cubeRt->getHeight() == 16);
                    check("cube rollback: repeat non-square resize(32,16) still rejected",
                        cubeRt->resize(32, 16) == T3D_ERR_INVALID_PARAM);
                    verifySolidRGBA8Now("cube rollback: original face0 green preserved",
                        cubeRt->getPixelBuffer(), 0, 0, 16, 16, ColorRGBA(0.0f, 1.0f, 0.0f, 1.0f));

                    check("cube rollback: valid resize(32,32) succeeds",
                        T3D_SUCCEEDED(cubeRt->resize(32, 32))
                        && cubeRt->getWidth() == 32 && cubeRt->getHeight() == 32);
                    RenderTargetPtr face0New = RenderTarget::create(cubeRt.get(), TextureSubresource::slice(0), nullptr, TextureSubresource{});
                    check("cube rollback: new 32x32 face0 clear yellow succeeds",
                        T3D_SUCCEEDED(ctx->setRenderTarget(face0New.get()))
                        && T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(1.0f, 1.0f, 0.0f, 1.0f))));
                    verifySolidRGBA8Now("cube rollback: new 32x32 face0 yellow readback",
                        cubeRt->getPixelBuffer(), 0, 0, 32, 32, ColorRGBA(1.0f, 1.0f, 0.0f, 1.0f));

                    T3D_TEXTURE_MGR.unload(cubeRt);
                }

                // 5b. 真实后端分配失败（resize 65536x65536）事务性 build-then-swap 回滚
                const String rbName = "K41-Rollback-BackendRT";
                const String sampleDstName = "K41-Rollback-SampleDst";
                RenderTexturePtr rbRt = T3D_TEXTURE_MGR.createRenderTexture(
                    rbName, 16, 16, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true, kCPURead);
                RenderTexturePtr sampleDst = T3D_TEXTURE_MGR.createRenderTexture(
                    sampleDstName, 32, 32, PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true, kCPURead);
                check("backend rollback: 16x16 RT & 32x32 sample dst created", rbRt != nullptr && sampleDst != nullptr);

                if (rbRt != nullptr && sampleDst != nullptr)
                {
                    RenderTargetPtr rbTarget = RenderTarget::create(rbRt.get(), nullptr);
                    RenderTargetPtr dstTarget = RenderTarget::create(sampleDst.get(), nullptr);

                    // 写入洋红作为哨兵内容
                    check("backend rollback: initial clear magenta succeeds",
                        T3D_SUCCEEDED(ctx->setRenderTarget(rbTarget.get()))
                        && T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(1.0f, 0.0f, 1.0f, 1.0f))));

                    // 触发真实后端分配失败
                    check("backend rollback: resize(65536,65536) fails",
                        T3D_FAILED(rbRt->resize(65536, 65536)));
                    check("backend rollback: dims rolled back to 16x16",
                        rbRt->getWidth() == 16 && rbRt->getHeight() == 16 && rbRt->getMipmaps() == 1);
                    check("backend rollback: resource remains ready & not failed",
                        rbRt->isReady() && !rbRt->isCreationFailed());

                    // 同尺寸重试绝不能提前返回 T3D_OK
                    check("backend rollback: repeat resize(65536,65536) still fails",
                        T3D_FAILED(rbRt->resize(65536, 65536)));

                    // 验证旧 GPU 内容完好
                    verifySolidRGBA8Now("backend rollback: original 16x16 magenta preserved",
                        rbRt->getPixelBuffer(), 0, 0, 16, 16, ColorRGBA(1.0f, 0.0f, 1.0f, 1.0f));

                    // 验证旧 SRV 视图完好：缩放 blit 16x16 -> 32x32 并绑定 PS SRV 槽
                    PixelBuffers srvList = { rbRt->getPixelBuffer() };
                    check("backend rollback: old SRV binds to PS slot",
                        T3D_SUCCEEDED(ctx->setPSPixelBuffers(0, srvList)));
                    check("backend rollback: scaled blit 16->32 from old RT succeeds",
                        T3D_SUCCEEDED(ctx->blit(rbTarget.get(), dstTarget.get())));
                    verifySolidRGBA8Now("backend rollback: scaled blit dst is magenta",
                        sampleDst->getPixelBuffer(), 0, 0, 32, 32, ColorRGBA(1.0f, 0.0f, 1.0f, 1.0f));

                    // 验证旧 RTV/FBO 视图完好：继续作为渲染目标清屏橙色
                    check("backend rollback: old RTV continues to render orange",
                        T3D_SUCCEEDED(ctx->setRenderTarget(rbTarget.get()))
                        && T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(1.0f, 0.5f, 0.0f, 1.0f))));
                    verifySolidRGBA8Now("backend rollback: old RTV orange readback",
                        rbRt->getPixelBuffer(), 0, 0, 16, 16, ColorRGBA(1.0f, 0.5f, 0.0f, 1.0f));

                    // 合法尺寸重试成功并可正常渲染读回
                    check("backend rollback: subsequent valid resize(32,32) succeeds",
                        T3D_SUCCEEDED(rbRt->resize(32, 32))
                        && rbRt->getWidth() == 32 && rbRt->getHeight() == 32);
                    RenderTargetPtr rbTarget32 = RenderTarget::create(rbRt.get(), nullptr);
                    check("backend rollback: resized 32x32 RT clear white succeeds",
                        T3D_SUCCEEDED(ctx->setRenderTarget(rbTarget32.get()))
                        && T3D_SUCCEEDED(ctx->clearColor(ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f))));
                    verifySolidRGBA8Now("backend rollback: resized 32x32 white readback",
                        rbRt->getPixelBuffer(), 0, 0, 32, 32, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f));

                    // 消费本小节失败通知避免影响后续用例
                    TArray<ResourceCreationFailure> cleanupFailures;
                    ctx->consumeResourceCreationFailures(cleanupFailures);
                }

                if (rbRt != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(rbRt);
                }
                if (sampleDst != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(sampleDst);
                }
            }

            ctx->reset();
            return T3D_OK;
        }

        TResult verify() override
        {
            if (mFailures > 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : total %u sub-checks failed", getName(), mFailures);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        uint32_t mFailures {0};
    };

    //--------------------------------------------------------------------------
    // K42 : G-23 blit 状态隔离（MRT / PS b0 范围 / GS / 全阶段冲突 SRV / PS&CS UAV / 谓词）
    //       与提交时子资源快照（连续换面 + 全零默认态固化）契约
    //--------------------------------------------------------------------------
    class CaseBlitStateIsolationContract : public ComputeCase
    {
    public:
        const char *getName() const override { return "K42_BlitStateIsolationAndSubresourceSnapshot"; }

        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        uint32_t getRequiredCaps() const override { return kNeedReadback; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup()))
            {
                return T3D_ERR_FAIL;
            }

            mMrtCBPS = ComputeKernel::compileGraphics("K42-MrtCBColorsPS", SHADER_STAGE::kPixel,
                mrtCBColorsPSSource(), mDummyMrtCBPS);
            if (mMrtCBPS == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
            if (caps.supportsLayeredRendering)
            {
                mSampleVS = ComputeKernel::compileGraphics("K42-SampleTexVS", SHADER_STAGE::kVertex,
                    sampleTextureVSSource(), mDummySampleVS);
                mExpandGS = ComputeKernel::compileGraphics("K42-PointExpandGS", SHADER_STAGE::kGeometry,
                    pointExpandFullscreenGSSource(), mDummyExpandGS);
                mHighSlotPS = ComputeKernel::compileGraphics("K42-CombineHighSlotPS", SHADER_STAGE::kPixel,
                    combineHighSlotSRVAndVSColorPSSource(), mDummyHighSlotPS);
                if (mSampleVS == nullptr || mExpandGS == nullptr || mHighSlotPS == nullptr)
                {
                    return T3D_ERR_FAIL;
                }

                VertexAttributes attribs;
                attribs.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
                    VertexAttribute::Semantic::E_VAS_POSITION, 0));
                mSampleVSDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attribs, mSampleVS.get());

                const float pt[3] = { 0.0f, 0.0f, 0.0f };
                Buffer vbData = allocBytes(sizeof(pt));
                memcpy(vbData.Data, pt, sizeof(pt));
                mPointVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(float) * 3, 1, vbData,
                    MemoryType::kBoth, Usage::kImmutable, kCPUNone);
                vbData.release();
                if (mSampleVSDecl == nullptr || mPointVB == nullptr)
                {
                    return T3D_ERR_FAIL;
                }
            }

            if (caps.supportsPixelShaderUnorderedAccess && caps.supportsCompute && caps.supportsUnorderedAccess
                && caps.supportsFormat(PixelFormat::E_PF_R8G8B8A8, kFormatSupportUnorderedAccess))
            {
                mPsUavPS = ComputeKernel::compileGraphics("K42-PsUavWritePS", SHADER_STAGE::kPixel,
                    psUavWritePSSource(), mDummyPsUavPS);
                mCsUavKernel = ComputeKernel::create("K42-CsUavWriteTex", csUavWriteTexSource(), 8, 8, 1);
                if (mPsUavPS == nullptr || mCsUavKernel == nullptr)
                {
                    return T3D_ERR_FAIL;
                }

                Buffer zeroU32 = allocBytes(sizeof(uint32_t) * 4u);
                // loadSB 内部使用 MemoryType::kVRAM，成功时会接管 zeroU32 所有权并在 ~RenderBuffer() 释放
                mPsUavBuf = loadSB(StructuredBufferKind::kStructured, sizeof(uint32_t), 4u,
                    kGPUUnorderedAccess, kCPURead, zeroU32);
                if (mPsUavBuf == nullptr)
                {
                    zeroU32.release();
                    return T3D_ERR_FAIL;
                }
            }

            SamplerDesc sampDesc;
            sampDesc.MinFilter = FilterOptions::kPoint;
            sampDesc.MagFilter = FilterOptions::kPoint;
            sampDesc.MipFilter = FilterOptions::kNone;
            sampDesc.AddressU = TextureAddressMode::kClamp;
            sampDesc.AddressV = TextureAddressMode::kClamp;
            mPointSampler = T3D_RENDER_STATE_MGR.loadSamplerState(sampDesc);
            if (mPointSampler == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            // 创建 512 字节 CB：offset 0 为错误哨兵红，offset 256 为预期 3-MRT 颜色
            const size_t cbStride = std::max<size_t>(256u, static_cast<size_t>(caps.constantBufferOffsetAlignment));
            mCBOffset = cbStride;
            Buffer cbBuf = allocBytes(cbStride * 2u);
            memset(cbBuf.Data, 0, cbBuf.DataSize);
            auto write3Colors = [&](size_t byteOffset, const ColorRGBA &c0, const ColorRGBA &c1, const ColorRGBA &c2)
            {
                float *dst = reinterpret_cast<float *>(cbBuf.Data + byteOffset);
                dst[0] = c0.red(); dst[1] = c0.green(); dst[2] = c0.blue(); dst[3] = c0.alpha();
                dst[4] = c1.red(); dst[5] = c1.green(); dst[6] = c1.blue(); dst[7] = c1.alpha();
                dst[8] = c2.red(); dst[9] = c2.green(); dst[10] = c2.blue(); dst[11] = c2.alpha();
            };
            write3Colors(0,
                ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f),
                ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f),
                ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f));
            write3Colors(mCBOffset,
                ColorRGBA(0.2f, 0.4f, 0.8f, 1.0f),
                ColorRGBA(0.8f, 0.2f, 0.4f, 1.0f),
                ColorRGBA(0.4f, 0.8f, 0.2f, 1.0f));
            mOffsetCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer("BlitMRTColors", 0, cbBuf,
                MemoryType::kBoth, Usage::kStatic, kCPUNone);
            cbBuf.release();
            if (mOffsetCB == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            // 创建测试用 RenderTextures
            for (uint32_t i = 0; i < 3; ++i)
            {
                const String name = String("K42-MRT-") + std::to_string(i);
                mMrtColors[i] = T3D_TEXTURE_MGR.createRenderTexture(name, 16, 16,
                    PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPURead);
                if (mMrtColors[i] == nullptr) return T3D_ERR_FAIL;
            }

            // 跨格式 + 缩放源：32x32 RGBA16F（不支持 FP16 时回退 32x32 RGBA8 仅做缩放）
            const PixelFormat srcFmt = caps.supportsFormat(PixelFormat::E_PF_R16G16B16A16_FLOAT,
                kFormatSupportTexture | kFormatSupportRenderTarget | kFormatSupportLinearFilter)
                ? PixelFormat::E_PF_R16G16B16A16_FLOAT
                : PixelFormat::E_PF_R8G8B8A8;
            mBlitSrc32 = T3D_TEXTURE_MGR.createRenderTexture("K42-BlitSrc32", 32, 32,
                srcFmt, 1, 1, 0, false, kCPUNone);
            mBlitSrc16 = T3D_TEXTURE_MGR.createRenderTexture("K42-BlitSrc16", 16, 16,
                PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPUNone);
            mBlitDst16 = T3D_TEXTURE_MGR.createRenderTexture("K42-BlitDst16", 16, 16,
                PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPURead);
            mGsOut16 = T3D_TEXTURE_MGR.createRenderTexture("K42-GsOut16", 16, 16,
                PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPURead);
            mLowSrvTex16 = T3D_TEXTURE_MGR.createRenderTexture("K42-LowSrvTex16", 16, 16,
                PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPUNone);
            mPredDraw16 = T3D_TEXTURE_MGR.createRenderTexture("K42-PredDraw16", 16, 16,
                PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPURead);
            mPredBlitDst16 = T3D_TEXTURE_MGR.createRenderTexture("K42-PredBlitDst16", 16, 16,
                PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPURead);
            mPredCopyDst16 = T3D_TEXTURE_MGR.createRenderTexture("K42-PredCopyDst16", 16, 16,
                PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPURead);

            if (!mBlitSrc32 || !mBlitSrc16 || !mBlitDst16 || !mGsOut16 || !mLowSrvTex16
                || !mPredDraw16 || !mPredBlitDst16 || !mPredCopyDst16)
            {
                return T3D_ERR_FAIL;
            }

            if (mPsUavPS != nullptr)
            {
                mUavDraw16 = T3D_TEXTURE_MGR.createRenderTexture("K42-UavDraw16", 16, 16,
                    PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPURead);
                mBlitUavDst16 = T3D_TEXTURE_MGR.createRenderTexture("K42-BlitUavDst16", 16, 16,
                    PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPURead, kGPUUnorderedAccess);
                if (!mUavDraw16 || !mBlitUavDst16)
                {
                    return T3D_ERR_FAIL;
                }
            }

            // 子资源快照用 6 面 2-mip Cube RT 及辅助源/目标
            mCubeDst = T3D_TEXTURE_MGR.createRenderTexture("K42-CubeDst", TEXTURE_TYPE::TT_CUBE,
                16, 16, 1, PixelFormat::E_PF_R8G8B8A8, 2, false, kCPURead);
            mCubeSrc = T3D_TEXTURE_MGR.createRenderTexture("K42-CubeSrc", TEXTURE_TYPE::TT_CUBE,
                16, 16, 1, PixelFormat::E_PF_R8G8B8A8, 2, false, kCPUNone);
            mFaceSrc[0] = T3D_TEXTURE_MGR.createRenderTexture("K42-FaceSrc0", 16, 16,
                PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPUNone);
            mFaceSrc[1] = T3D_TEXTURE_MGR.createRenderTexture("K42-FaceSrc1", 16, 16,
                PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPUNone);
            mFaceOut[0] = T3D_TEXTURE_MGR.createRenderTexture("K42-FaceOut0", 16, 16,
                PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPURead);
            mFaceOut[1] = T3D_TEXTURE_MGR.createRenderTexture("K42-FaceOut1", 16, 16,
                PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPURead);

            if (!mCubeDst || !mCubeSrc || !mFaceSrc[0] || !mFaceSrc[1] || !mFaceOut[0] || !mFaceOut[1])
            {
                return T3D_ERR_FAIL;
            }

            return T3D_OK;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
            mFailures = 0;

            auto check = [&](const char *label, bool cond)
            {
                if (!cond)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s", getName(), label);
                    ++mFailures;
                }
            };

            auto toU8 = [](float v) -> uint8_t
            {
                const float c = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
                return static_cast<uint8_t>(std::lround(c * 255.0f));
            };

            auto verifySolidRGBA8Now = [&](const char *label, PixelBuffer *pb, uint32_t mip, uint32_t slice,
                uint32_t w, uint32_t h, const ColorRGBA &expected, int tol = 2)
            {
                ReadbackHandle handle = ctx->map(pb, ReadbackRegion{mip, slice, Vector3::ZERO, Vector3::ZERO});
                if (!handle.isValid())
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (map failed)", getName(), label);
                    ++mFailures;
                    return;
                }
                Buffer dst;
                if (T3D_FAILED(ctx->unmap(handle, dst)) || dst.Data == nullptr
                    || dst.DataSize < static_cast<size_t>(w) * h * 4u)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (unmap failed)", getName(), label);
                    ++mFailures;
                    dst.release();
                    return;
                }
                const uint8_t exp[4] = {
                    toU8(expected.red()), toU8(expected.green()),
                    toU8(expected.blue()), toU8(expected.alpha())
                };
                uint32_t bad = 0;
                uint8_t firstGot[4] = {};
                for (uint32_t i = 0; i < w * h; ++i)
                {
                    const uint8_t *px = dst.Data + static_cast<size_t>(i) * 4u;
                    bool mismatch = false;
                    for (int c = 0; c < 4; ++c)
                    {
                        if (std::abs(static_cast<int>(px[c]) - static_cast<int>(exp[c])) > tol)
                        {
                            mismatch = true;
                            break;
                        }
                    }
                    if (mismatch)
                    {
                        if (bad == 0)
                        {
                            memcpy(firstGot, px, 4);
                        }
                        ++bad;
                    }
                }
                dst.release();
                if (bad != 0)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (mismatched=%u, got=(%u,%u,%u,%u), exp=(%u,%u,%u,%u))",
                        getName(), label, bad,
                        firstGot[0], firstGot[1], firstGot[2], firstGot[3],
                        exp[0], exp[1], exp[2], exp[3]);
                    ++mFailures;
                }
            };

            auto clearRT = [&](RenderTexture *rt, const ColorRGBA &col, const TextureSubresource &sub = TextureSubresource())
            {
                RenderTargetPtr target = RenderTarget::create(rt, sub, nullptr, TextureSubresource());
                ctx->setRenderTarget(target.get());
                ctx->clearColor(col);
            };

            const ColorRGBA kC0(0.2f, 0.4f, 0.8f, 1.0f);
            const ColorRGBA kC1(0.8f, 0.2f, 0.4f, 1.0f);
            const ColorRGBA kC2(0.4f, 0.8f, 0.2f, 1.0f);
            const ColorRGBA kBlitCol(0.25f, 0.50f, 0.75f, 1.0f);

            // -----------------------------------------------------------------
            // 1. 3-MRT + 非零偏移 PS b0 + 缩放/跨格式 Blit 后不重绑直接绘制
            // -----------------------------------------------------------------
            {
                clearRT(mBlitSrc32.get(), kBlitCol);
                clearRT(mBlitDst16.get(), ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));

                RenderTextures mrtList = { mMrtColors[0], mMrtColors[1], mMrtColors[2] };
                RenderTargetPtr mrtRT = RenderTarget::create(mrtList, nullptr);
                RenderTargetPtr src32RT = RenderTarget::create(mBlitSrc32.get(), nullptr);
                RenderTargetPtr dst16RT = RenderTarget::create(mBlitDst16.get(), nullptr);

                check("MRT: setRenderTarget(3-MRT) succeeds", T3D_SUCCEEDED(ctx->setRenderTarget(mrtRT.get())));
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                mDraw.bindStates(ctx);
                ctx->setViewport(kFullViewport);
                ctx->setVertexShader(mDraw.vs());
                ctx->setPixelShader(mMrtCBPS.get());

                if (caps.supportsConstantBufferOffset)
                {
                    ConstantBufferRange range { static_cast<uint32_t>(mCBOffset), static_cast<uint32_t>(mCBOffset) };
                    check("MRT: setPSConstantBuffer(b0, non-zero offset) succeeds",
                        T3D_SUCCEEDED(ctx->setPSConstantBuffer(0, mOffsetCB.get(), range)));
                }
                else
                {
                    ctx->setPSConstantBuffer(0, mOffsetCB.get());
                }

                // 1a: 缩放+跨格式 blit 到独立 RT，不重绑任何状态直接绘制到 3-MRT
                check("MRT: scaled cross-format blit to separate RT succeeds",
                    T3D_SUCCEEDED(ctx->blit(src32RT.get(), dst16RT.get())));
                check("MRT: draw directly after blit (no rebind) succeeds",
                    T3D_SUCCEEDED(mDraw.draw(ctx)));

                const ColorRGBA exp0 = caps.supportsConstantBufferOffset ? kC0 : ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f);
                const ColorRGBA exp1 = caps.supportsConstantBufferOffset ? kC1 : ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f);
                const ColorRGBA exp2 = caps.supportsConstantBufferOffset ? kC2 : ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f);

                verifySolidRGBA8Now("MRT 1a: blit dst received scaled color",
                    mBlitDst16->getPixelBuffer(), 0, 0, 16, 16, kBlitCol);
                verifySolidRGBA8Now("MRT 1a: slot 0 preserved & PS b0 offset intact",
                    mMrtColors[0]->getPixelBuffer(), 0, 0, 16, 16, exp0);
                verifySolidRGBA8Now("MRT 1a: slot 1 preserved after blit",
                    mMrtColors[1]->getPixelBuffer(), 0, 0, 16, 16, exp1);
                verifySolidRGBA8Now("MRT 1a: slot 2 preserved after blit",
                    mMrtColors[2]->getPixelBuffer(), 0, 0, 16, 16, exp2);

                // 1b: 直接向当前绑定的 MRT 目标做缩放 blit（覆盖 slot 0），再不重绑直接绘制到全部 3 个附件
                ctx->setRenderTarget(mrtRT.get());
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                mDraw.bindStates(ctx);
                ctx->setViewport(kFullViewport);
                ctx->setVertexShader(mDraw.vs());
                ctx->setPixelShader(mMrtCBPS.get());
                if (caps.supportsConstantBufferOffset)
                {
                    ConstantBufferRange range { static_cast<uint32_t>(mCBOffset), static_cast<uint32_t>(mCBOffset) };
                    ctx->setPSConstantBuffer(0, mOffsetCB.get(), range);
                }
                else
                {
                    ctx->setPSConstantBuffer(0, mOffsetCB.get());
                }

                check("MRT 1b: scaled blit into currently bound MRT attachment 0 succeeds",
                    T3D_SUCCEEDED(ctx->blit(src32RT.get(), mrtRT.get())));
                check("MRT 1b: draw directly after self-RT blit succeeds",
                    T3D_SUCCEEDED(mDraw.draw(ctx)));

                verifySolidRGBA8Now("MRT 1b: slot 0 updated by post-blit draw",
                    mMrtColors[0]->getPixelBuffer(), 0, 0, 16, 16, exp0);
                verifySolidRGBA8Now("MRT 1b: slot 1 drawBuffer & RTV intact",
                    mMrtColors[1]->getPixelBuffer(), 0, 0, 16, 16, exp1);
                verifySolidRGBA8Now("MRT 1b: slot 2 drawBuffer & RTV intact",
                    mMrtColors[2]->getPixelBuffer(), 0, 0, 16, 16, exp2);
            }

            ctx->reset();

            // -----------------------------------------------------------------
            // 2. GS 隔离 + 跨阶段/高槽位 SRV 冲突（VS t0、PS t0、PS t9）
            // -----------------------------------------------------------------
            if (caps.supportsLayeredRendering && mExpandGS != nullptr)
            {
                const ColorRGBA kLowCol(0.8f, 0.1f, 0.1f, 1.0f);     // R = 0.8 -> PS t0
                const ColorRGBA kSrcCol(0.2f, 0.6f, 0.4f, 1.0f);     // G = 0.6 -> PS t9, B = 0.4 -> VS t0

                clearRT(mLowSrvTex16.get(), kLowCol);
                clearRT(mBlitSrc32.get(), kSrcCol);
                clearRT(mBlitDst16.get(), ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                clearRT(mGsOut16.get(), ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));

                RenderTargetPtr gsOutRT = RenderTarget::create(mGsOut16.get(), nullptr);
                RenderTargetPtr src32RT = RenderTarget::create(mBlitSrc32.get(), nullptr);
                RenderTargetPtr dst16RT = RenderTarget::create(mBlitDst16.get(), nullptr);

                ctx->setRenderTarget(gsOutRT.get());
                mDraw.bindStates(ctx);
                ctx->setViewport(kFullViewport);
                ctx->setPrimitiveType(PrimitiveType::kPointList);
                ctx->setVertexDeclaration(mSampleVSDecl.get());
                VertexBuffers vbs = { mPointVB };
                VertexStrides strides = { sizeof(float) * 3 };
                VertexOffsets offsets = { 0 };
                ctx->setVertexBuffers(0, vbs, strides, offsets);
                ctx->setVertexShader(mSampleVS.get());
                ctx->setGeometryShader(mExpandGS.get());
                ctx->setPixelShader(mHighSlotPS.get());

                // VS t0 与 PS t9 均绑定 mBlitDst16（与即将 blit 的目标冲突，且 PS t9 超出旧版 0..7）
                PixelBuffers vsTexs = { mBlitDst16->getPixelBuffer() };
                Samplers vsSamps = { mPointSampler };
                ctx->setVSPixelBuffers(0, vsTexs);
                ctx->setVSSamplers(0, vsSamps);

                PixelBuffers psTexs(10, nullptr);
                psTexs[0] = mLowSrvTex16->getPixelBuffer();
                psTexs[9] = mBlitDst16->getPixelBuffer();
                Samplers psSamps(10, mPointSampler);
                ctx->setPSPixelBuffers(0, psTexs);
                ctx->setPSSamplers(0, psSamps);

                // 不重绑任何状态：先执行缩放+跨格式 blit 更新 mBlitDst16，再直接画 1 个点让 GS 扩展全屏
                check("GS+SRV: scaled blit with active GS & VS t0 / PS t9 conflict succeeds",
                    T3D_SUCCEEDED(ctx->blit(src32RT.get(), dst16RT.get())));
                check("GS+SRV: draw 1 point via restored GS & conflicting SRVs succeeds",
                    T3D_SUCCEEDED(ctx->render(1, 0)));

                ctx->setGeometryShader(nullptr);

                verifySolidRGBA8Now("GS+SRV: blitDst updated despite active GS",
                    mBlitDst16->getPixelBuffer(), 0, 0, 16, 16, kSrcCol);
                verifySolidRGBA8Now("GS+SRV: gsOut combines PS t0.r + PS t9.g + VS t0.b via GS",
                    mGsOut16->getPixelBuffer(), 0, 0, 16, 16, ColorRGBA(0.8f, 0.6f, 0.4f, 1.0f));
            }

            ctx->reset();

            // -----------------------------------------------------------------
            // 3. PS UAV 保留 + 冲突 CS UAV（与 blit 目标同资源）隔离与恢复
            // -----------------------------------------------------------------
            if (mPsUavPS != nullptr && mCsUavKernel != nullptr)
            {
                const ColorRGBA kSrcCol(0.2f, 0.6f, 0.4f, 1.0f);
                const ColorRGBA kCsCol(0.25f, 0.75f, 0.5f, 1.0f);

                clearRT(mBlitSrc32.get(), kSrcCol);
                clearRT(mBlitUavDst16.get(), ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                clearRT(mUavDraw16.get(), ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                const uint32_t zeroVal[4] = { 0, 0, 0, 0 };
                ctx->clearUnorderedAccess(mPsUavBuf.get(), zeroVal);

                RenderTargetPtr uavDrawRT = RenderTarget::create(mUavDraw16.get(), nullptr);
                RenderTargetPtr src32RT = RenderTarget::create(mBlitSrc32.get(), nullptr);
                RenderTargetPtr uavDstRT = RenderTarget::create(mBlitUavDst16.get(), nullptr);

                // 绑定 1-RT + PS UAV u1 + 冲突 CS UAV u0 (== mBlitUavDst16)
                ctx->setRenderTarget(uavDrawRT.get());
                mDraw.bindStates(ctx);
                ctx->setViewport(kFullViewport);
                ctx->setVertexShader(mDraw.vs());
                ctx->setPixelShader(mPsUavPS.get());

                UnorderedAccessBuffers psUavs = { RenderBufferPtr(mPsUavBuf) };
                check("UAV: bind PS UAV u1 succeeds",
                    T3D_SUCCEEDED(ctx->setPSUnorderedAccessBuffers(1, psUavs)));

                UnorderedAccessBuffers csUavs = { RenderBufferPtr(mBlitUavDst16->getPixelBuffer()) };
                check("UAV: bind conflicting CS UAV u0 succeeds",
                    T3D_SUCCEEDED(ctx->setCSUnorderedAccessBuffers(0, csUavs)));

                // 执行缩放 blit 到 mBlitUavDst16（与 CS UAV u0 同资源，且此时挂着 PS UAV u1）
                check("UAV: scaled blit to CS-UAV-bound texture succeeds",
                    T3D_SUCCEEDED(ctx->blit(src32RT.get(), uavDstRT.get())));

                // 不重绑 OM / PS UAV 直接绘制，验证 PS UAV u1 写入生效且 RTV 完整恢复
                check("UAV: draw after blit with preserved PS UAV u1 succeeds",
                    T3D_SUCCEEDED(mDraw.draw(ctx)));

                verifySolidRGBA8Now("UAV: uavDrawRT written by post-blit draw",
                    mUavDraw16->getPixelBuffer(), 0, 0, 16, 16, kCsCol);
                verifySolidRGBA8Now("UAV: mBlitUavDst16 received blit color before CS dispatch",
                    mBlitUavDst16->getPixelBuffer(), 0, 0, 16, 16, kSrcCol);

                // 读回 PS UAV u1 验证魔数
                {
                    ReadbackHandle hBuf = mPsUavBuf->map(0, 0);
                    Buffer bufData;
                    const bool ok = hBuf.isValid() && T3D_SUCCEEDED(mPsUavBuf->unmap(hBuf, bufData))
                        && bufData.Data != nullptr && bufData.DataSize >= sizeof(uint32_t)
                        && (*reinterpret_cast<const uint32_t *>(bufData.Data) == 0x13572468u);
                    check("UAV: PS UAV u1 retained & written magic 0x13572468 after blit", ok);
                    bufData.release();
                }

                // 不重新调用 setCSUnorderedAccessBuffers，直接派发 CS 验证冲突 CS UAV u0 已恢复
                ctx->setComputeShader(mCsUavKernel->getVariant());
                check("UAV: CS dispatch directly using restored CS UAV u0 succeeds",
                    T3D_SUCCEEDED(mCsUavKernel->dispatchThreads(16, 16, 1)));
                ctx->uavBarrier(csUavs);

                verifySolidRGBA8Now("UAV: mBlitUavDst16 written by restored CS UAV u0",
                    mBlitUavDst16->getPixelBuffer(), 0, 0, 16, 16, kCsCol);
            }

            ctx->reset();

            // -----------------------------------------------------------------
            // 4. 条件渲染谓词（Predication）隔离：假谓词不得跳过 blit，且 blit 后谓词继续生效
            // -----------------------------------------------------------------
            if (caps.supportsPredication)
            {
                const ColorRGBA kScaledCol(0.2f, 0.4f, 0.8f, 1.0f);
                const ColorRGBA kCopyCol(0.8f, 0.4f, 0.2f, 1.0f);

                clearRT(mBlitSrc32.get(), kScaledCol);
                clearRT(mBlitSrc16.get(), kCopyCol);
                clearRT(mPredDraw16.get(), ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                clearRT(mPredBlitDst16.get(), ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                clearRT(mPredCopyDst16.get(), ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));

                RenderTargetPtr predDrawRT = RenderTarget::create(mPredDraw16.get(), nullptr);
                RenderTargetPtr predBlitRT = RenderTarget::create(mPredBlitDst16.get(), nullptr);
                RenderTargetPtr predCopyRT = RenderTarget::create(mPredCopyDst16.get(), nullptr);
                RenderTargetPtr src32RT = RenderTarget::create(mBlitSrc32.get(), nullptr);
                RenderTargetPtr src16RT = RenderTarget::create(mBlitSrc16.get(), nullptr);

                // 生成 0 样本通过的二值遮挡谓词（beginQuery 后不绘制任何图元即 endQuery）
                RHIQueryPtr zeroQuery = ctx->createQuery(QueryType::kBinaryOcclusion);
                check("Predication: create kBinaryOcclusion query succeeds", zeroQuery != nullptr);
                if (zeroQuery != nullptr)
                {
                    ctx->setRenderTarget(predDrawRT.get());
                    mDraw.bindStates(ctx);
                    ctx->setViewport(kFullViewport);
                    ctx->setVertexShader(mDraw.vs());
                    ctx->setPixelShader(mDraw.whitePS());

                    check("Predication: begin/end empty occlusion query succeeds",
                        T3D_SUCCEEDED(ctx->beginQuery(zeroQuery.get()))
                        && T3D_SUCCEEDED(ctx->endQuery(zeroQuery.get())));

                    check("Predication: setPredication(zeroQuery) succeeds",
                        T3D_SUCCEEDED(ctx->setPredication(zeroQuery.get())));

                    // 谓词生效期间：先画一次（应被跳过），再分别做缩放 blit 与同尺寸拷贝 blit，再画一次（仍应被跳过）
                    check("Predication: pre-blit draw call submits", T3D_SUCCEEDED(mDraw.draw(ctx)));
                    check("Predication: scaled cross-format blit under false predicate succeeds",
                        T3D_SUCCEEDED(ctx->blit(src32RT.get(), predBlitRT.get())));
                    check("Predication: same-size copy blit under false predicate succeeds",
                        T3D_SUCCEEDED(ctx->blit(src16RT.get(), predCopyRT.get())));
                    check("Predication: post-blit draw call submits", T3D_SUCCEEDED(mDraw.draw(ctx)));

                    check("Predication: clear predication succeeds",
                        T3D_SUCCEEDED(ctx->setPredication(nullptr)));

                    verifySolidRGBA8Now("Predication: scaled blit NOT skipped by false predicate",
                        mPredBlitDst16->getPixelBuffer(), 0, 0, 16, 16, kScaledCol);
                    verifySolidRGBA8Now("Predication: direct copy blit NOT skipped by false predicate",
                        mPredCopyDst16->getPixelBuffer(), 0, 0, 16, 16, kCopyCol);
                    verifySolidRGBA8Now("Predication: post-blit draw still culled by restored predicate",
                        mPredDraw16->getPixelBuffer(), 0, 0, 16, 16, ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));

                    // 关闭谓词后再画一次，反向验证管线自身可正常输出白色
                    check("Predication: unpredicated draw succeeds", T3D_SUCCEEDED(mDraw.draw(ctx)));
                    verifySolidRGBA8Now("Predication: unpredicated draw writes white",
                        mPredDraw16->getPixelBuffer(), 0, 0, 16, 16, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f));
                }
            }

            ctx->reset();

            // -----------------------------------------------------------------
            // 5. 提交时子资源快照（连续换面 + 源 RT 连续换面 + 全零默认态固化）
            // -----------------------------------------------------------------
            {
                const ColorRGBA kSentinel(0.0f, 0.5f, 0.5f, 1.0f);
                const ColorRGBA kRed(1.0f, 0.0f, 0.0f, 1.0f);
                const ColorRGBA kGreen(0.0f, 1.0f, 0.0f, 1.0f);
                const ColorRGBA kCubeFaceCols[6] = {
                    ColorRGBA(0.10f, 0.20f, 0.30f, 1.0f),
                    ColorRGBA(0.20f, 0.40f, 0.60f, 1.0f),
                    ColorRGBA(0.30f, 0.60f, 0.90f, 1.0f),
                    ColorRGBA(0.40f, 0.80f, 0.20f, 1.0f),
                    ColorRGBA(0.60f, 0.30f, 0.80f, 1.0f),
                    ColorRGBA(0.90f, 0.70f, 0.10f, 1.0f),
                };

                clearRT(mFaceSrc[0].get(), kRed);
                clearRT(mFaceSrc[1].get(), kGreen);
                clearRT(mFaceOut[0].get(), kSentinel);
                clearRT(mFaceOut[1].get(), kSentinel);
                for (uint32_t f = 0; f < 6; ++f)
                {
                    clearRT(mCubeDst.get(), kSentinel, TextureSubresource::slice(f, 0));
                    clearRT(mCubeDst.get(), kSentinel, TextureSubresource::slice(f, 1));
                    clearRT(mCubeSrc.get(), kCubeFaceCols[f], TextureSubresource::slice(f, 0));
                    clearRT(mCubeSrc.get(), kCubeFaceCols[f], TextureSubresource::slice(f, 1));
                }
                ctx->resetRenderTarget();

                RenderTargetPtr sharedCubeRT = RenderTarget::create(mCubeDst.get(), nullptr);

                // 5a: 连续提交 face 0、face 1，随后立即修改同一 RT 的附件到 face 2 和 face 5 mip 1（全程不 sync）
                check("Snapshot 5a: set face 0 succeeds",
                    T3D_SUCCEEDED(sharedCubeRT->setColorSubresource(0, TextureSubresource::slice(0, 0))));
                check("Snapshot 5a: blit face0Src -> sharedCubeRT(face 0) succeeds",
                    T3D_SUCCEEDED(ctx->blit(mFaceSrc[0].get(), sharedCubeRT.get())));

                check("Snapshot 5a: set face 1 succeeds",
                    T3D_SUCCEEDED(sharedCubeRT->setColorSubresource(0, TextureSubresource::slice(1, 0))));
                check("Snapshot 5a: blit face1Src -> sharedCubeRT(face 1) succeeds",
                    T3D_SUCCEEDED(ctx->blit(mFaceSrc[1].get(), sharedCubeRT.get())));

                // 立即改写同一 RT 的附件选择（不提交新 blit），验证先前已提交的两条命令不受影响
                check("Snapshot 5a: mutate to face 2 succeeds",
                    T3D_SUCCEEDED(sharedCubeRT->setColorSubresource(0, TextureSubresource::slice(2, 0))));
                check("Snapshot 5a: mutate to face 5 mip 1 succeeds",
                    T3D_SUCCEEDED(sharedCubeRT->setColorSubresource(0, TextureSubresource::slice(5, 1))));

                verifySolidRGBA8Now("Snapshot 5a: cube face 0 is red",
                    mCubeDst->getPixelBuffer(), 0, 0, 16, 16, kRed);
                verifySolidRGBA8Now("Snapshot 5a: cube face 1 is green",
                    mCubeDst->getPixelBuffer(), 0, 1, 16, 16, kGreen);
                for (uint32_t f = 2; f < 6; ++f)
                {
                    const String label = String("Snapshot 5a: untouched cube face ") + std::to_string(f) + " mip 0 preserved";
                    verifySolidRGBA8Now(label.c_str(), mCubeDst->getPixelBuffer(), 0, f, 16, 16, kSentinel);
                }
                verifySolidRGBA8Now("Snapshot 5a: untouched cube face 5 mip 1 preserved",
                    mCubeDst->getPixelBuffer(), 1, 5, 8, 8, kSentinel);

                // 5b: 源 RT 连续换面（face 0 -> out0, face 1 -> out1，随后立即改到 face 2）
                check("Snapshot 5b: set src face 0 succeeds",
                    T3D_SUCCEEDED(sharedCubeRT->setColorSubresource(0, TextureSubresource::slice(0, 0))));
                check("Snapshot 5b: blit sharedCubeRT(face 0) -> faceOut0 succeeds",
                    T3D_SUCCEEDED(ctx->blit(sharedCubeRT.get(), mFaceOut[0].get())));

                check("Snapshot 5b: set src face 1 succeeds",
                    T3D_SUCCEEDED(sharedCubeRT->setColorSubresource(0, TextureSubresource::slice(1, 0))));
                check("Snapshot 5b: blit sharedCubeRT(face 1) -> faceOut1 succeeds",
                    T3D_SUCCEEDED(ctx->blit(sharedCubeRT.get(), mFaceOut[1].get())));

                check("Snapshot 5b: mutate src RT to face 2 succeeds",
                    T3D_SUCCEEDED(sharedCubeRT->setColorSubresource(0, TextureSubresource::slice(2, 0))));

                verifySolidRGBA8Now("Snapshot 5b: faceOut0 got face 0 (red)",
                    mFaceOut[0]->getPixelBuffer(), 0, 0, 16, 16, kRed);
                verifySolidRGBA8Now("Snapshot 5b: faceOut1 got face 1 (green)",
                    mFaceOut[1]->getPixelBuffer(), 0, 0, 16, 16, kGreen);

                // 5c: 解析后仍为全零默认值 {0,0,0,0}（整张 6 面 Cube）的快照：
                // 提交 blit 后立刻把同一 RT 改成单面 slice(3,0)；若执行线程重读 RT 将因 6 vs 1 层数不匹配而失败
                for (uint32_t f = 0; f < 6; ++f)
                {
                    clearRT(mCubeDst.get(), ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f), TextureSubresource::slice(f, 0));
                }
                ctx->resetRenderTarget();

                check("Snapshot 5c: set default all-zero subresource succeeds",
                    T3D_SUCCEEDED(sharedCubeRT->setColorSubresource(0, TextureSubresource())));
                check("Snapshot 5c: blit 6-face cubeSrc -> sharedCubeRT(default all-zero) succeeds",
                    T3D_SUCCEEDED(ctx->blit(mCubeSrc.get(), sharedCubeRT.get())));
                check("Snapshot 5c: immediately mutate sharedCubeRT to single face 3 succeeds",
                    T3D_SUCCEEDED(sharedCubeRT->setColorSubresource(0, TextureSubresource::slice(3, 0))));

                for (uint32_t f = 0; f < 6; ++f)
                {
                    const String label = String("Snapshot 5c: all-zero default snapshot face ") + std::to_string(f);
                    verifySolidRGBA8Now(label.c_str(), mCubeDst->getPixelBuffer(), 0, f, 16, 16, kCubeFaceCols[f]);
                }
            }

            ctx->reset();
            return T3D_OK;
        }

        TResult verify() override
        {
            if (mFailures > 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : total %u sub-checks failed", getName(), mFailures);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        FullscreenDraw          mDraw;
        ShaderVariantPtr        mMrtCBPS;
        ShaderPtr               mDummyMrtCBPS;
        ShaderVariantPtr        mSampleVS;
        ShaderPtr               mDummySampleVS;
        ShaderVariantPtr        mExpandGS;
        ShaderPtr               mDummyExpandGS;
        ShaderVariantPtr        mHighSlotPS;
        ShaderPtr               mDummyHighSlotPS;
        ShaderVariantPtr        mPsUavPS;
        ShaderPtr               mDummyPsUavPS;
        ComputeKernelPtr        mCsUavKernel;

        VertexDeclarationPtr    mSampleVSDecl;
        VertexBufferPtr         mPointVB;
        SamplerStatePtr         mPointSampler;
        ConstantBufferPtr       mOffsetCB;
        size_t                  mCBOffset {256};
        StructuredBufferPtr     mPsUavBuf;

        RenderTexturePtr        mMrtColors[3];
        RenderTexturePtr        mBlitSrc32;
        RenderTexturePtr        mBlitSrc16;
        RenderTexturePtr        mBlitDst16;
        RenderTexturePtr        mGsOut16;
        RenderTexturePtr        mLowSrvTex16;
        RenderTexturePtr        mUavDraw16;
        RenderTexturePtr        mBlitUavDst16;
        RenderTexturePtr        mPredDraw16;
        RenderTexturePtr        mPredBlitDst16;
        RenderTexturePtr        mPredCopyDst16;
        RenderTexturePtr        mCubeDst;
        RenderTexturePtr        mCubeSrc;
        RenderTexturePtr        mFaceSrc[2];
        RenderTexturePtr        mFaceOut[2];

        uint32_t                mFailures {0};
    };

    //--------------------------------------------------------------------------
    // K43 : G-13 动态常量缓冲写入能力前置校验（supportsConstantBufferNoOverwrite）
    //       禁用 NO_OVERWRITE 明确拒绝 + 保留未写区间 + 整缓冲 DISCARD + 非零偏移拒绝
    //       + 能力开启时 4 槽环形与槽内局部写入 + 普通动态 VB / IB 非丢弃写入无回归
    //--------------------------------------------------------------------------
    class CaseDynamicCBWriteCapabilityContract : public ComputeCase
    {
    public:
        const char *getName() const override { return "K43_DynamicCBWriteCapabilityContract"; }

        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }

        uint32_t getRequiredCaps() const override { return kNeedReadback; }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup()))
            {
                return T3D_ERR_FAIL;
            }

            mVS = ComputeKernel::compileGraphics("K43-PosColVS", SHADER_STAGE::kVertex,
                semanticPositionColorVSSource(), mDummyVS);
            mPS = ComputeKernel::compileGraphics("K43-DynCBPS", SHADER_STAGE::kPixel,
                vertexColorWithTwoCBColorsPSSource(), mDummyPS);
            if (mVS == nullptr || mPS == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            VertexAttributes attribs;
            attribs.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
                VertexAttribute::Semantic::E_VAS_POSITION, 0));
            attribs.push_back(VertexAttribute(0, sizeof(float) * 3, VertexAttribute::Type::E_VAT_FLOAT4,
                VertexAttribute::Semantic::E_VAS_DIFFUSE, 0));
            mDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attribs, mVS.get());
            if (mDecl == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
            mCBStride = std::max<size_t>(256u, static_cast<size_t>(caps.constantBufferOffsetAlignment));
            mCBTotalSize = mCBStride * kRingSlots;

            // 6 个顶点（两个覆盖全屏的三角形：0..2 与 3..5）
            Buffer vbInit = allocBytes(sizeof(K43Vertex) * 6u);
            memset(vbInit.Data, 0, vbInit.DataSize);
            mDynVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(K43Vertex), 6u, vbInit,
                MemoryType::kBoth, Usage::kDynamic, kCPUWrite);
            vbInit.release();

            Buffer ibInit = allocBytes(sizeof(uint16_t) * 6u);
            const uint16_t initIndices[6] = { 0, 1, 2, 3, 4, 5 };
            memcpy(ibInit.Data, initIndices, sizeof(initIndices));
            mDynIB = T3D_RENDER_BUFFER_MGR.loadIndexBuffer(IndexType::E_IT_16BITS, 6u, ibInit,
                MemoryType::kBoth, Usage::kDynamic, kCPUWrite);
            ibInit.release();

            // 4 槽环形动态 CB（kVRAM 与 kBoth 各一，分别覆盖无镜像与带 CPU 镜像路径）
            Buffer vramInit;
            vramInit.Data = nullptr;
            vramInit.DataSize = mCBTotalSize;
            mDynCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer("DynCBWriteParams", 0, vramInit,
                MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);

            Buffer cbInit = allocBytes(mCBTotalSize);
            memset(cbInit.Data, 0, cbInit.DataSize);
            mBothCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer("DynCBWriteParamsBoth", 0, cbInit,
                MemoryType::kBoth, Usage::kDynamic, kCPUWrite);
            mImmutableCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer("DynCBImmutable", 0, cbInit,
                MemoryType::kBoth, Usage::kImmutable, kCPUNone);
            mNoWriteCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer("DynCBNoWrite", 0, cbInit,
                MemoryType::kBoth, Usage::kDynamic, kCPUNone);
            mStaticCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer("DynCBStatic", 0, cbInit,
                MemoryType::kBoth, Usage::kStatic, kCPUWrite);
            cbInit.release();

            mOutTex = createColorRT("K43-Out16", 16, 16, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
            if (!mDynVB || !mDynIB || !mDynCB || !mBothCB || !mImmutableCB || !mNoWriteCB || !mStaticCB || !mOutTex)
            {
                return T3D_ERR_FAIL;
            }
            mOutRT = RenderTarget::create(mOutTex);
            return mOutRT != nullptr ? T3D_OK : T3D_ERR_FAIL;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            if (ctx == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            mFailures = 0;

            struct ScopedDisableNoOverwrite
            {
                RHIContext *context;
                explicit ScopedDisableNoOverwrite(RHIContext *c) : context(c) {}
                ~ScopedDisableNoOverwrite()
                {
                    if (context != nullptr)
                    {
                        context->setConstantBufferNoOverwriteDisabledForTesting(false);
                    }
                }
            };
            ScopedDisableNoOverwrite restoreGuard(ctx);

            auto check = [&](const char *label, bool cond)
            {
                if (!cond)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s", getName(), label);
                    ++mFailures;
                }
            };

            auto toU8 = [](float v) -> uint8_t
            {
                const float c = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
                return static_cast<uint8_t>(std::lround(c * 255.0f));
            };

            auto makeCBSlotData = [](const ColorRGBA &mulCol, const ColorRGBA &addCol, uint8_t *dst)
            {
                float *f = reinterpret_cast<float *>(dst);
                f[0] = mulCol.red(); f[1] = mulCol.green(); f[2] = mulCol.blue(); f[3] = mulCol.alpha();
                f[4] = addCol.red(); f[5] = addCol.green(); f[6] = addCol.blue(); f[7] = addCol.alpha();
            };

            auto fillTriVerts = [](K43Vertex *dst, const ColorRGBA &col)
            {
                const float pos[3][3] = {
                    { -1.0f, -1.0f, 0.0f },
                    {  3.0f, -1.0f, 0.0f },
                    { -1.0f,  3.0f, 0.0f }
                };
                for (int i = 0; i < 3; ++i)
                {
                    dst[i].x = pos[i][0];
                    dst[i].y = pos[i][1];
                    dst[i].z = pos[i][2];
                    dst[i].r = col.red();
                    dst[i].g = col.green();
                    dst[i].b = col.blue();
                    dst[i].a = col.alpha();
                }
            };

            auto drawAndVerify = [&](const char *label, ConstantBuffer *cb, const ConstantBufferRange &cbRange,
                uint32_t startIndex, const ColorRGBA &expected)
            {
                ctx->setRenderTarget(mOutRT.get());
                mDraw.bindStates(ctx);
                ctx->setViewport(kFullViewport);
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                ctx->beginPass();

                ctx->setVertexShader(mVS.get());
                ctx->setPixelShader(mPS.get());
                ctx->setVertexDeclaration(mDecl.get());

                VertexBuffers vbs;
                vbs.push_back(mDynVB);
                VertexStrides strides;
                strides.push_back(sizeof(K43Vertex));
                VertexOffsets offsets;
                offsets.push_back(0);
                ctx->setVertexBuffers(0, vbs, strides, offsets);
                ctx->setIndexBuffer(mDynIB.get());

                ConstantBuffers cbs;
                cbs.push_back(ConstantBufferPtr(cb));
                ConstantBufferRanges ranges;
                if (!cbRange.isDefault())
                {
                    ranges.push_back(cbRange);
                }
                TResult bindRet = ctx->setPSConstantBuffers(0, cbs, ranges);
                if (T3D_FAILED(bindRet))
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (setPSConstantBuffers failed: %d)", getName(), label, bindRet);
                    ++mFailures;
                    ctx->endPass();
                    ctx->resetRenderTarget();
                    return;
                }

                ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                ctx->render(3, startIndex, 0);
                ctx->endPass();
                ctx->resetRenderTarget();

                ReadbackHandle handle = ctx->map(mOutTex->getPixelBuffer(),
                    ReadbackRegion{0, 0, Vector3::ZERO, Vector3::ZERO});
                if (!handle.isValid())
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (map failed)", getName(), label);
                    ++mFailures;
                    return;
                }
                Buffer dst;
                if (T3D_FAILED(ctx->unmap(handle, dst)) || dst.Data == nullptr
                    || dst.DataSize < 16u * 16u * 4u)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (unmap failed)", getName(), label);
                    ++mFailures;
                    dst.release();
                    return;
                }

                const uint8_t exp[4] = {
                    toU8(expected.red()), toU8(expected.green()),
                    toU8(expected.blue()), toU8(expected.alpha())
                };
                uint32_t bad = 0;
                uint8_t firstGot[4] = {};
                for (uint32_t i = 0; i < 16u * 16u; ++i)
                {
                    const uint8_t *px = dst.Data + static_cast<size_t>(i) * 4u;
                    bool mismatch = false;
                    for (int c = 0; c < 4; ++c)
                    {
                        if (std::abs(static_cast<int>(px[c]) - static_cast<int>(exp[c])) > 2)
                        {
                            mismatch = true;
                            break;
                        }
                    }
                    if (mismatch)
                    {
                        if (bad == 0)
                        {
                            memcpy(firstGot, px, 4);
                        }
                        ++bad;
                    }
                }
                dst.release();
                if (bad != 0)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s (mismatched=%u, got=(%u,%u,%u,%u), exp=(%u,%u,%u,%u))",
                        getName(), label, bad,
                        firstGot[0], firstGot[1], firstGot[2], firstGot[3],
                        exp[0], exp[1], exp[2], exp[3]);
                    ++mFailures;
                }
            };

            const ColorRGBA kZero(0.0f, 0.0f, 0.0f, 0.0f);
            const ColorRGBA kWhite(1.0f, 1.0f, 1.0f, 1.0f);
            const ColorRGBA kRed(1.0f, 0.0f, 0.0f, 1.0f);
            const ColorRGBA kGreen(0.0f, 1.0f, 0.0f, 1.0f);
            const ColorRGBA kBlue(0.0f, 0.0f, 1.0f, 1.0f);
            const ColorRGBA kYellow(1.0f, 1.0f, 0.0f, 1.0f);
            const ColorRGBA kCyan(0.0f, 1.0f, 1.0f, 1.0f);
            const ColorRGBA kMagenta(1.0f, 0.0f, 1.0f, 1.0f);

            const bool origNoOverwrite = ctx->getCapabilities().supportsConstantBufferNoOverwrite;
            const bool hasOffsetBind = ctx->getCapabilities().supportsConstantBufferOffset;
            const bool isD3D11 = (currentBackendBit() == kBackendD3D11);

            // 初始化动态 VB（0..2 白色，3..5 青色）与 IB（0,1,2, 3,4,5）
            {
                K43Vertex initVerts[6] {};
                fillTriVerts(initVerts, kWhite);
                fillTriVerts(initVerts + 3, kCyan);
                Buffer vbView;
                vbView.Data = reinterpret_cast<uint8_t *>(initVerts);
                vbView.DataSize = sizeof(initVerts);
                check("init dynamic VB with DISCARD succeeds",
                    ctx->writeBuffer(mDynVB.get(), vbView, true, 0) == T3D_OK);
                vbView.Data = nullptr;

                uint16_t initIdx[6] = { 0, 1, 2, 3, 4, 5 };
                Buffer ibView;
                ibView.Data = reinterpret_cast<uint8_t *>(initIdx);
                ibView.DataSize = sizeof(initIdx);
                check("init dynamic IB with DISCARD succeeds",
                    ctx->writeBuffer(mDynIB.get(), ibView, true, 0) == T3D_OK);
                ibView.Data = nullptr;
            }

            // 1) 通用入队前参数契约校验
            {
                uint8_t dummy[32] = { 0xAB };
                Buffer validView;
                validView.Data = dummy;
                validView.DataSize = sizeof(dummy);

                Buffer nullDataView;
                nullDataView.Data = nullptr;
                nullDataView.DataSize = sizeof(dummy);

                Buffer zeroSizeView;
                zeroSizeView.Data = dummy;
                zeroSizeView.DataSize = 0;

                Buffer overflowView;
                overflowView.Data = dummy;
                overflowView.DataSize = static_cast<size_t>(-1) - 8u;

                check("1a: writeBuffer(nullptr) -> T3D_ERR_INVALID_POINTER",
                    ctx->writeBuffer(nullptr, validView, true, 0) == T3D_ERR_INVALID_POINTER);
                check("1b: writeBuffer(null Data) -> T3D_ERR_INVALID_POINTER",
                    ctx->writeBuffer(mDynCB.get(), nullDataView, true, 0) == T3D_ERR_INVALID_POINTER);
                check("1c: writeBuffer(DataSize==0) -> T3D_ERR_INVALID_PARAM",
                    ctx->writeBuffer(mDynCB.get(), zeroSizeView, true, 0) == T3D_ERR_INVALID_PARAM);
                check("1d: writeBuffer(kImmutable CB) -> T3D_ERR_INVALID_PARAM",
                    ctx->writeBuffer(mImmutableCB.get(), validView, true, 0) == T3D_ERR_INVALID_PARAM);
                check("1e: writeBuffer(kDynamic without kCPUWrite) -> T3D_ERR_INVALID_PARAM",
                    ctx->writeBuffer(mNoWriteCB.get(), validView, true, 0) == T3D_ERR_INVALID_PARAM);
                if (isD3D11)
                {
                    check("1f: D3D11 writeBuffer(kStatic CB) -> T3D_ERR_INVALID_PARAM",
                        ctx->writeBuffer(mStaticCB.get(), validView, true, 0) == T3D_ERR_INVALID_PARAM);
                }
                check("1g: writeBuffer(discard=true, dstOffset!=0) -> T3D_ERR_INVALID_PARAM",
                    ctx->writeBuffer(mDynCB.get(), validView, true, 16) == T3D_ERR_INVALID_PARAM);
                check("1h: writeBuffer(dstOffset > capacity) -> T3D_ERR_OUT_OF_BOUND",
                    ctx->writeBuffer(mDynCB.get(), validView, false, mCBTotalSize + 16) == T3D_ERR_OUT_OF_BOUND);
                check("1i: writeBuffer(size_t wraparound overflow) -> T3D_ERR_OUT_OF_BOUND",
                    ctx->writeBuffer(mDynCB.get(), overflowView, false, 16) == T3D_ERR_OUT_OF_BOUND);

                validView.Data = nullptr;
                zeroSizeView.Data = nullptr;
                overflowView.Data = nullptr;
            }

            // 2) 禁用 supportsConstantBufferNoOverwrite 后验证动态 CB 写入能力契约与 VB/IB 无回归
            {
                ctx->setConstantBufferNoOverwriteDisabledForTesting(true);
                check("2a: supportsConstantBufferNoOverwrite disabled to false",
                    !ctx->getCapabilities().supportsConstantBufferNoOverwrite);

                // 2a: 整缓冲 DISCARD（offset 0）必须成功并可读回正确颜色
                Buffer fullCB = allocBytes(mCBTotalSize);
                memset(fullCB.Data, 0, fullCB.DataSize);
                makeCBSlotData(kRed, kZero, fullCB.Data + 0 * mCBStride);
                makeCBSlotData(kGreen, kZero, fullCB.Data + 1 * mCBStride);
                makeCBSlotData(kBlue, kZero, fullCB.Data + 2 * mCBStride);
                makeCBSlotData(kYellow, kZero, fullCB.Data + 3 * mCBStride);

                check("2a: whole-buffer DISCARD writeBuffer(mDynCB, true, 0) succeeds",
                    ctx->writeBuffer(mDynCB.get(), fullCB, true, 0) == T3D_OK);
                check("2a: whole-buffer DISCARD mBothCB->writeData(0, fullCB, true) succeeds",
                    mBothCB->writeData(0, fullCB, true) == mCBTotalSize);

                drawAndVerify("2a: DISCARD slot 0 == Red", mDynCB.get(), ConstantBufferRange(), 0, kRed);
                if (hasOffsetBind)
                {
                    drawAndVerify("2a: DISCARD slot 1 (offset 256) == Green", mDynCB.get(),
                        ConstantBufferRange{static_cast<uint32_t>(mCBStride), static_cast<uint32_t>(mCBStride)},
                        0, kGreen);
                }

                // 2b: 禁用 NO_OVERWRITE 后，动态 CB 的全部非丢弃写入（含 offset 0、非零子偏移、整块大小、writeData 默认 false）
                //     均必须在入队前明确返回 T3D_ERR_NOT_IMPLEMENT，且不得把局部写偷偷转成 DISCARD 或破坏已有数据
                uint8_t patchBytes[32] {};
                makeCBSlotData(kMagenta, kBlue, patchBytes);
                Buffer patchView;
                patchView.Data = patchBytes;
                patchView.DataSize = sizeof(patchBytes);

                Buffer altFullCB = allocBytes(mCBTotalSize);
                memset(altFullCB.Data, 0, altFullCB.DataSize);
                makeCBSlotData(kMagenta, kZero, altFullCB.Data);

                check("2b: dynamic CB writeBuffer(discard=false, offset=0) rejected with T3D_ERR_NOT_IMPLEMENT",
                    ctx->writeBuffer(mDynCB.get(), patchView, false, 0) == T3D_ERR_NOT_IMPLEMENT);
                check("2b: dynamic CB writeBuffer(discard=false, offset=16) rejected with T3D_ERR_NOT_IMPLEMENT",
                    ctx->writeBuffer(mDynCB.get(), patchView, false, 16) == T3D_ERR_NOT_IMPLEMENT);
                check("2b: dynamic CB writeBuffer(discard=false, offset=256) rejected with T3D_ERR_NOT_IMPLEMENT",
                    ctx->writeBuffer(mDynCB.get(), patchView, false, mCBStride) == T3D_ERR_NOT_IMPLEMENT);
                check("2b: dynamic CB full-size writeBuffer(discard=false, offset=0) rejected with T3D_ERR_NOT_IMPLEMENT",
                    ctx->writeBuffer(mDynCB.get(), altFullCB, false, 0) == T3D_ERR_NOT_IMPLEMENT);

                // RenderBuffer::writeData 默认 discardWholeBuffer == false，同样必须被拒绝且保持 CPU 镜像不变
                check("2b: mDynCB->writeData(0, patch) default false rejected (returns 0)",
                    mDynCB->writeData(0, patchView) == 0);
                check("2b: mBothCB->writeData(16, patch) default false rejected (returns 0)",
                    mBothCB->writeData(16, patchView) == 0);
                check("2b: mBothCB CPU mirror intact after rejected writeData",
                    mBothCB->getBuffer().Data != nullptr
                    && memcmp(mBothCB->getBuffer().Data, fullCB.Data, mCBTotalSize) == 0);

                // 2c: DISCARD + 非零偏移明确拒绝
                check("2c: dynamic CB writeBuffer(discard=true, offset=256) rejected with T3D_ERR_INVALID_PARAM",
                    ctx->writeBuffer(mDynCB.get(), patchView, true, mCBStride) == T3D_ERR_INVALID_PARAM);

                // 再次绘制 mDynCB，验证上述被拒绝的写入既没有覆盖也没有 DISCARD 清空原有 GPU 内容
                drawAndVerify("2b/2c: mDynCB slot 0 preserved as Red after rejected writes",
                    mDynCB.get(), ConstantBufferRange(), 0, kRed);
                if (hasOffsetBind)
                {
                    drawAndVerify("2b/2c: mDynCB slot 1 preserved as Green after rejected writes",
                        mDynCB.get(),
                        ConstantBufferRange{static_cast<uint32_t>(mCBStride), static_cast<uint32_t>(mCBStride)},
                        0, kGreen);
                }

                // 2d: 禁用 CB NO_OVERWRITE 不得影响普通动态 VB / IB 的非丢弃写入（含 offset 0 与非零偏移）
                Buffer whiteCB = allocBytes(mCBStride);
                memset(whiteCB.Data, 0, whiteCB.DataSize);
                makeCBSlotData(kWhite, kZero, whiteCB.Data);
                check("2d: DISCARD mDynCB to White multiplier succeeds",
                    ctx->writeBuffer(mDynCB.get(), whiteCB, true, 0) == T3D_OK);
                whiteCB.release();

                drawAndVerify("2d: initial VB tri 0 (indices 0..2) == White",
                    mDynCB.get(), ConstantBufferRange(), 0, kWhite);

                // 局部非丢弃更新 VB 顶点 3..5（非零偏移）为品红，同时保持顶点 0..2 白色不变
                K43Vertex magentaVerts[3] {};
                fillTriVerts(magentaVerts, kMagenta);
                Buffer vbPatch;
                vbPatch.Data = reinterpret_cast<uint8_t *>(magentaVerts);
                vbPatch.DataSize = sizeof(magentaVerts);
                check("2d: dynamic VB NO_OVERWRITE at non-zero offset succeeds while CB NO_OVERWRITE disabled",
                    ctx->writeBuffer(mDynVB.get(), vbPatch, false, sizeof(K43Vertex) * 3u) == T3D_OK);
                vbPatch.Data = nullptr;

                // 局部非丢弃更新 IB：offset 0 改为 {3,4,5}，非零偏移 3*sizeof(uint16_t) 改为 {0,1,2}
                uint16_t idxSwapA[3] = { 3, 4, 5 };
                Buffer ibPatchA;
                ibPatchA.Data = reinterpret_cast<uint8_t *>(idxSwapA);
                ibPatchA.DataSize = sizeof(idxSwapA);
                check("2d: dynamic IB NO_OVERWRITE at offset 0 succeeds while CB NO_OVERWRITE disabled",
                    ctx->writeBuffer(mDynIB.get(), ibPatchA, false, 0) == T3D_OK);
                ibPatchA.Data = nullptr;

                uint16_t idxSwapB[3] = { 0, 1, 2 };
                Buffer ibPatchB;
                ibPatchB.Data = reinterpret_cast<uint8_t *>(idxSwapB);
                ibPatchB.DataSize = sizeof(idxSwapB);
                check("2d: dynamic IB NO_OVERWRITE at non-zero offset succeeds while CB NO_OVERWRITE disabled",
                    ctx->writeBuffer(mDynIB.get(), ibPatchB, false, sizeof(uint16_t) * 3u) == T3D_OK);
                ibPatchB.Data = nullptr;

                drawAndVerify("2d: after VB/IB NO_OVERWRITE, startIndex 0 -> Magenta",
                    mDynCB.get(), ConstantBufferRange(), 0, kMagenta);
                drawAndVerify("2d: after VB/IB NO_OVERWRITE, startIndex 3 -> preserved White",
                    mDynCB.get(), ConstantBufferRange(), 3, kWhite);

                patchView.Data = nullptr;
                fullCB.release();
                altFullCB.release();
            }

            // 3) 恢复硬件能力：验证 supportsConstantBufferNoOverwrite 开启时的 4 槽环形写入与槽内局部写入
            {
                ctx->setConstantBufferNoOverwriteDisabledForTesting(false);
                check("3a: supportsConstantBufferNoOverwrite restored to hardware capability",
                    ctx->getCapabilities().supportsConstantBufferNoOverwrite == origNoOverwrite);

                // 恢复 IB 为 {0,1,2, 3,4,5} 使 startIndex 0 对应白色顶点 0..2
                uint16_t resetIdx[6] = { 0, 1, 2, 3, 4, 5 };
                Buffer ibReset;
                ibReset.Data = reinterpret_cast<uint8_t *>(resetIdx);
                ibReset.DataSize = sizeof(resetIdx);
                check("3a: reset dynamic IB succeeds",
                    ctx->writeBuffer(mDynIB.get(), ibReset, true, 0) == T3D_OK);
                ibReset.Data = nullptr;

                if (origNoOverwrite && hasOffsetBind)
                {
                    // 3a: 槽 0 用 DISCARD，槽 1..3 用 NO_OVERWRITE 按 256B 对齐偏移写入
                    const ColorRGBA slotColors[kRingSlots] = { kRed, kGreen, kBlue, kYellow };
                    Buffer slotBuf = allocBytes(mCBStride);
                    for (uint32_t s = 0; s < kRingSlots; ++s)
                    {
                        memset(slotBuf.Data, 0, slotBuf.DataSize);
                        makeCBSlotData(slotColors[s], kZero, slotBuf.Data);
                        const bool discard = (s == 0);
                        const size_t offset = static_cast<size_t>(s) * mCBStride;
                        const String lbl = String("3a: ring slot ") + std::to_string(s)
                            + (discard ? " DISCARD" : " NO_OVERWRITE");
                        check(lbl.c_str(),
                            ctx->writeBuffer(mDynCB.get(), slotBuf, discard, offset) == T3D_OK);
                    }
                    slotBuf.release();

                    for (uint32_t s = 0; s < kRingSlots; ++s)
                    {
                        const String lbl = String("3a: verify ring slot ") + std::to_string(s);
                        drawAndVerify(lbl.c_str(), mDynCB.get(),
                            ConstantBufferRange{static_cast<uint32_t>(s * mCBStride),
                                static_cast<uint32_t>(mCBStride)},
                            0, slotColors[s]);
                    }

                    // 3b: 槽内非零子偏移局部 NO_OVERWRITE：仅覆写槽 1 的 gAddColor (+16 字节) 为 Blue，
                    //     保留槽 1 的 gMulColor (Green) 与其余槽位不变，输出 Green + Blue == Cyan
                    const float addBlue[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
                    Buffer subPatch;
                    subPatch.Data = reinterpret_cast<uint8_t *>(const_cast<float *>(addBlue));
                    subPatch.DataSize = sizeof(addBlue);
                    check("3b: sub-slot NO_OVERWRITE at offset (256 + 16) succeeds",
                        ctx->writeBuffer(mDynCB.get(), subPatch, false, mCBStride + sizeof(float) * 4u) == T3D_OK);

                    drawAndVerify("3b: slot 1 after sub-slot patch == Cyan (Green + Blue)",
                        mDynCB.get(),
                        ConstantBufferRange{static_cast<uint32_t>(mCBStride), static_cast<uint32_t>(mCBStride)},
                        0, kCyan);
                    drawAndVerify("3b: slot 0 still Red after slot 1 sub-slot patch",
                        mDynCB.get(),
                        ConstantBufferRange{0u, static_cast<uint32_t>(mCBStride)},
                        0, kRed);

                    // 同步验证 RenderBuffer::writeData 默认 discardWholeBuffer == false 在能力开启时可用且保留镜像前段
                    check("3b: mBothCB->writeData(256 + 16, subPatch) default false succeeds",
                        mBothCB->writeData(mCBStride + sizeof(float) * 4u, subPatch) == sizeof(addBlue));
                    check("3b: mBothCB CPU mirror retains DataSize and updated sub-range",
                        mBothCB->getBuffer().DataSize == mCBTotalSize
                        && memcmp(mBothCB->getBuffer().Data + mCBStride + sizeof(float) * 4u,
                            addBlue, sizeof(addBlue)) == 0);
                    subPatch.Data = nullptr;
                }
            }

            ctx->reset();
            return T3D_OK;
        }

        TResult verify() override
        {
            if (mFailures > 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : total %u sub-checks failed", getName(), mFailures);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        struct K43Vertex
        {
            float x, y, z;
            float r, g, b, a;
        };

        static constexpr uint32_t kRingSlots = 4u;

        FullscreenDraw          mDraw;
        ShaderVariantPtr        mVS;
        ShaderPtr               mDummyVS;
        ShaderVariantPtr        mPS;
        ShaderPtr               mDummyPS;
        VertexDeclarationPtr    mDecl;

        VertexBufferPtr         mDynVB;
        IndexBufferPtr          mDynIB;
        ConstantBufferPtr       mDynCB;
        ConstantBufferPtr       mBothCB;
        ConstantBufferPtr       mImmutableCB;
        ConstantBufferPtr       mNoWriteCB;
        ConstantBufferPtr       mStaticCB;

        RenderTexturePtr        mOutTex;
        RenderTargetPtr         mOutRT;

        size_t                  mCBStride {256};
        size_t                  mCBTotalSize {1024};
        uint32_t                mFailures {0};
    };

    //--------------------------------------------------------------------------
    // K44 : G-25 纹理数据布局、自动 mip 与 blit / 精确拷贝契约
    //       RGB24 奇宽 / 行距 / 局部上传往返；不支持自动 mip 的格式明确失败；
    //       深度整面 / 局部、BC 对齐 / 非对齐 / 边缘 mip、整数缩放、多 mip 分别验证
    //--------------------------------------------------------------------------
    class CaseTextureLayoutMipBlitContract : public ComputeCase
    {
    public:
        const char *getName() const override { return "K44_TextureLayoutMipBlitContract"; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }

        TResult setup() override
        {
            return T3D_OK;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            if (ctx == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            mFailures = 0;
            const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();

            auto check = [&](const char *label, bool cond)
            {
                if (!cond)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s", getName(), label);
                    ++mFailures;
                }
            };

            auto readback = [&](PixelBuffer *pb, uint32_t mipLevel, Buffer &dst) -> bool
            {
                ReadbackRegion region;
                region.mipLevel = mipLevel;
                ReadbackHandle handle = ctx->map(pb, region);
                if (!handle.isValid())
                {
                    return false;
                }
                return T3D_SUCCEEDED(ctx->unmap(handle, dst)) && dst.Data != nullptr;
            };

            auto unloadTex = [](TexturePtr &tex)
            {
                if (tex != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(tex);
                    tex = nullptr;
                }
            };

            auto unloadRT = [](RenderTexturePtr &tex)
            {
                if (tex != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(tex);
                    tex = nullptr;
                }
            };

            // -----------------------------------------------------------------
            // 1. RGB24 / BGR24：奇数宽、带 padding 行距、局部上传逐字节往返
            // -----------------------------------------------------------------
            auto testPacked24 = [&](PixelFormat format, const char *tag)
            {
                const uint32_t width = 3;
                const uint32_t height = 2;
                Buffer init = allocBytes(width * height * 3u);
                for (uint32_t i = 0; i < width * height; ++i)
                {
                    init.Data[i * 3u + 0] = static_cast<uint8_t>(10 + i);
                    init.Data[i * 3u + 1] = static_cast<uint8_t>(40 + i);
                    init.Data[i * 3u + 2] = static_cast<uint8_t>(70 + i);
                }

                const String name = String("K44-") + tag;
                Texture2DPtr tex = T3D_TEXTURE_MGR.createTexture2D(
                    name, width, height, format, cloneBytes(init), 1, 1, 0, Tiny3D::UUID::INVALID,
                    Usage::kStatic, kCPURead);
                check((String(tag) + " odd-width create").c_str(), tex != nullptr);
                if (tex == nullptr)
                {
                    init.release();
                    return;
                }

                Buffer rb;
                bool mapped = readback(tex->getPixelBuffer(), 0, rb);
                check((String(tag) + " create roundtrip map").c_str(),
                    mapped && rb.DataSize >= init.DataSize
                    && std::memcmp(rb.Data, init.Data, init.DataSize) == 0);
                rb.release();

                const uint32_t paddedPitch = width * 3u + 4u;
                Buffer padded = allocBytes(paddedPitch * height);
                std::memset(padded.Data, 0xEE, padded.DataSize);
                for (uint32_t y = 0; y < height; ++y)
                {
                    for (uint32_t x = 0; x < width; ++x)
                    {
                        uint8_t *px = padded.Data + y * paddedPitch + x * 3u;
                        px[0] = static_cast<uint8_t>(100 + y * 10u + x);
                        px[1] = static_cast<uint8_t>(150 + y * 10u + x);
                        px[2] = static_cast<uint8_t>(200 + y * 10u + x);
                    }
                }
                check((String(tag) + " padded rowPitch update").c_str(),
                    T3D_SUCCEEDED(ctx->updateTexture(tex->getPixelBuffer(), 0, 0, TextureBox{},
                        padded.Data, paddedPitch, 0)));

                Buffer expected = allocBytes(width * height * 3u);
                for (uint32_t y = 0; y < height; ++y)
                {
                    std::memcpy(expected.Data + y * width * 3u, padded.Data + y * paddedPitch, width * 3u);
                }
                mapped = readback(tex->getPixelBuffer(), 0, rb);
                check((String(tag) + " padded rowPitch roundtrip").c_str(),
                    mapped && rb.DataSize >= expected.DataSize
                    && std::memcmp(rb.Data, expected.Data, expected.DataSize) == 0);
                rb.release();

                Buffer partial = allocBytes(2u * 3u);
                partial.Data[0] = 1; partial.Data[1] = 2; partial.Data[2] = 3;
                partial.Data[3] = 4; partial.Data[4] = 5; partial.Data[5] = 6;
                TextureBox box{1, 0, 0, 2, 1, 1};
                check((String(tag) + " partial update").c_str(),
                    T3D_SUCCEEDED(ctx->updateTexture(tex->getPixelBuffer(), 0, 0, box, partial.Data, 0, 0)));
                std::memcpy(expected.Data + 1u * 3u, partial.Data, 6);
                mapped = readback(tex->getPixelBuffer(), 0, rb);
                check((String(tag) + " partial update roundtrip").c_str(),
                    mapped && rb.DataSize >= expected.DataSize
                    && std::memcmp(rb.Data, expected.Data, expected.DataSize) == 0);

                rb.release();
                expected.release();
                padded.release();
                partial.release();
                init.release();
                TexturePtr base = tex;
                unloadTex(base);
            };

            testPacked24(PixelFormat::E_PF_R8G8B8, "RGB24");
            testPacked24(PixelFormat::E_PF_B8G8R8, "BGR24");

            // -----------------------------------------------------------------
            // 2. 自动 mip：支持格式可创建；不支持格式创建或调用明确失败
            // -----------------------------------------------------------------
            {
                RenderTexturePtr genOk = T3D_TEXTURE_MGR.createRenderTexture(
                    "K44-GenMips-RGBA8", 16, 16, PixelFormat::E_PF_R8G8B8A8,
                    3, 1, 0, true, kCPURead, kGPUGenerateMips);
                check("RGBA8 kGPUGenerateMips create succeeds", genOk != nullptr);
                if (genOk != nullptr)
                {
                    check("RGBA8 generateMips succeeds",
                        T3D_SUCCEEDED(ctx->generateMips(genOk->getPixelBuffer())));
                }

                RenderTexturePtr genNoFlag = T3D_TEXTURE_MGR.createRenderTexture(
                    "K44-NoGenMips-RGBA8", 16, 16, PixelFormat::E_PF_R8G8B8A8,
                    3, 1, 0, true, kCPURead);
                check("RGBA8 without kGPUGenerateMips create succeeds", genNoFlag != nullptr);
                if (genNoFlag != nullptr)
                {
                    check("generateMips without flag fails",
                        T3D_FAILED(ctx->generateMips(genNoFlag->getPixelBuffer())));
                }

                const bool uintCanGen = caps.supportsFormat(
                    PixelFormat::E_PF_R8G8B8A8_UINT, kFormatSupportGenerateMips);
                RenderTexturePtr genUint = T3D_TEXTURE_MGR.createRenderTexture(
                    "K44-GenMips-UINT", 16, 16, PixelFormat::E_PF_R8G8B8A8_UINT,
                    3, 1, 0, true, kCPURead, kGPUGenerateMips);
                if (!uintCanGen)
                {
                    check("unsupported auto-mip format create fails", genUint == nullptr);
                }
                else if (genUint != nullptr)
                {
                    check("unsupported auto-mip generateMips fails",
                        T3D_FAILED(ctx->generateMips(genUint->getPixelBuffer())));
                }
                else
                {
                    check("unsupported auto-mip format rejected", true);
                }

                unloadRT(genOk);
                unloadRT(genNoFlag);
                unloadRT(genUint);
            }

            // -----------------------------------------------------------------
            // 3. 深度：整面子资源成功，局部拷贝 / blit 失败
            // -----------------------------------------------------------------
            {
                RenderTexturePtr depthSrc = T3D_TEXTURE_MGR.createRenderTexture(
                    "K44-DepthSrc", 16, 16, PixelFormat::E_PF_D32_FLOAT,
                    1, 1, 0, false, kCPUNone);
                RenderTexturePtr depthDst = T3D_TEXTURE_MGR.createRenderTexture(
                    "K44-DepthDst", 16, 16, PixelFormat::E_PF_D32_FLOAT,
                    1, 1, 0, false, kCPUNone);
                check("depth RT create", depthSrc != nullptr && depthDst != nullptr);
                if (depthSrc != nullptr && depthDst != nullptr)
                {
                    check("depth full copyTexture succeeds",
                        T3D_SUCCEEDED(ctx->copyTexture(depthSrc->getPixelBuffer(), depthDst->getPixelBuffer())));
                    TextureBox partial{0, 0, 0, 8, 8, 1};
                    check("depth partial copyTexture fails",
                        T3D_FAILED(ctx->copyTexture(depthSrc->getPixelBuffer(), depthDst->getPixelBuffer(),
                            TextureSubresource(), TextureSubresource(), partial, 0, 0, 0)));
                    check("depth full blit succeeds",
                        T3D_SUCCEEDED(ctx->blit(depthSrc.get(), depthDst.get())));
                    check("depth partial blit fails",
                        T3D_FAILED(ctx->blit(depthSrc.get(), depthDst.get(),
                            Vector3::ZERO, Vector3(8.0f, 8.0f, 1.0f), Vector3::ZERO)));
                }
                unloadRT(depthSrc);
                unloadRT(depthDst);
            }

            // -----------------------------------------------------------------
            // 4. BC：对齐拷贝成功，非对齐失败，边缘 mip 整面成功
            // -----------------------------------------------------------------
            if (caps.supportsFormat(PixelFormat::E_PF_BC1_UNORM, kFormatSupportTexture))
            {
                const uint32_t bcSize = 8;
                const size_t bcBytes = PixelFormatUtil::getMipChainSize(
                    PixelFormat::E_PF_BC1_UNORM, bcSize, bcSize, 1, 4);
                Buffer bcInit = allocBytes(bcBytes);
                std::memset(bcInit.Data, 0x3C, bcBytes);
                Texture2DPtr bcSrc = T3D_TEXTURE_MGR.createTexture2D(
                    "K44-BC1-Src", bcSize, bcSize, PixelFormat::E_PF_BC1_UNORM, cloneBytes(bcInit),
                    4, 1, 0, Tiny3D::UUID::INVALID, Usage::kStatic, kCPUNone);
                Texture2DPtr bcDst = T3D_TEXTURE_MGR.createTexture2D(
                    "K44-BC1-Dst", bcSize, bcSize, PixelFormat::E_PF_BC1_UNORM, cloneBytes(bcInit),
                    4, 1, 0, Tiny3D::UUID::INVALID, Usage::kStatic, kCPUNone);
                check("BC1 texture create", bcSrc != nullptr && bcDst != nullptr);
                if (bcSrc != nullptr && bcDst != nullptr)
                {
                    TextureBox aligned{0, 0, 0, 4, 4, 1};
                    check("BC aligned copyTexture succeeds",
                        T3D_SUCCEEDED(ctx->copyTexture(bcSrc->getPixelBuffer(), bcDst->getPixelBuffer(),
                            TextureSubresource::mip(0), TextureSubresource::mip(0), aligned, 4, 4, 0)));
                    TextureBox unaligned{2, 0, 0, 4, 4, 1};
                    check("BC unaligned copyTexture fails",
                        T3D_FAILED(ctx->copyTexture(bcSrc->getPixelBuffer(), bcDst->getPixelBuffer(),
                            TextureSubresource::mip(0), TextureSubresource::mip(0), unaligned, 0, 0, 0)));
                    check("BC edge mip full copy succeeds",
                        T3D_SUCCEEDED(ctx->copyTexture(bcSrc->getPixelBuffer(), bcDst->getPixelBuffer(),
                            TextureSubresource::mip(3), TextureSubresource::mip(3))));
                    check("BC aligned blit succeeds",
                        T3D_SUCCEEDED(ctx->blit(bcSrc.get(), bcDst.get(),
                            Vector3::ZERO, Vector3(4.0f, 4.0f, 1.0f), Vector3(4.0f, 0.0f, 0.0f),
                            TextureSubresource::mip(0), TextureSubresource::mip(0))));
                    check("BC unaligned blit fails",
                        T3D_FAILED(ctx->blit(bcSrc.get(), bcDst.get(),
                            Vector3(2.0f, 0.0f, 0.0f), Vector3(4.0f, 4.0f, 1.0f), Vector3::ZERO,
                            TextureSubresource::mip(0), TextureSubresource::mip(0))));
                }
                bcInit.release();
                TexturePtr srcBase = bcSrc;
                TexturePtr dstBase = bcDst;
                unloadTex(srcBase);
                unloadTex(dstBase);
            }

            // -----------------------------------------------------------------
            // 5. 整数格式：同尺寸 blit 成功，缩放失败
            // -----------------------------------------------------------------
            {
                RenderTexturePtr intSrc = T3D_TEXTURE_MGR.createRenderTexture(
                    "K44-IntSrc", 8, 8, PixelFormat::E_PF_R32_UINT, 1, 1, 0, true, kCPURead);
                RenderTexturePtr intDst = T3D_TEXTURE_MGR.createRenderTexture(
                    "K44-IntDst", 8, 8, PixelFormat::E_PF_R32_UINT, 1, 1, 0, true, kCPURead);
                RenderTexturePtr intDstScaled = T3D_TEXTURE_MGR.createRenderTexture(
                    "K44-IntDst16", 16, 16, PixelFormat::E_PF_R32_UINT, 1, 1, 0, true, kCPURead);
                check("integer RT create", intSrc != nullptr && intDst != nullptr && intDstScaled != nullptr);
                if (intSrc != nullptr && intDst != nullptr && intDstScaled != nullptr)
                {
                    Buffer ints = allocBytes(8u * 8u * 4u);
                    for (uint32_t i = 0; i < 64u; ++i)
                    {
                        reinterpret_cast<uint32_t *>(ints.Data)[i] = 0xA0B0C000u + i;
                    }
                    check("integer update succeeds",
                        T3D_SUCCEEDED(ctx->updateTexture(intSrc->getPixelBuffer(), 0, 0, TextureBox{}, ints.Data, 0, 0)));
                    check("integer same-size blit succeeds",
                        T3D_SUCCEEDED(ctx->blit(intSrc.get(), intDst.get())));
                    Buffer rb;
                    const bool mapped = readback(intDst->getPixelBuffer(), 0, rb);
                    check("integer same-size blit roundtrip",
                        mapped && rb.DataSize >= ints.DataSize
                        && std::memcmp(rb.Data, ints.Data, ints.DataSize) == 0);
                    rb.release();
                    check("integer scaled blit fails",
                        T3D_FAILED(ctx->blit(intSrc.get(), intDstScaled.get())));
                    ints.release();
                }
                unloadRT(intSrc);
                unloadRT(intDst);
                unloadRT(intDstScaled);
            }

            // -----------------------------------------------------------------
            // 6. 多 mip：默认整资源与显式 mipCount>1 都逐级拷贝，局部多 mip 拒绝
            // -----------------------------------------------------------------
            {
                const uint32_t mipSize = 8;
                const uint32_t mipCount = 4;
                const size_t mipBytes = PixelFormatUtil::getMipChainSize(
                    PixelFormat::E_PF_R8G8B8A8, mipSize, mipSize, 1, mipCount);
                Buffer mipInit = allocBytes(mipBytes);
                std::memset(mipInit.Data, 0, mipInit.DataSize);
                Texture2DPtr mipSrc = T3D_TEXTURE_MGR.createTexture2D(
                    "K44-MipSrc", mipSize, mipSize, PixelFormat::E_PF_R8G8B8A8, cloneBytes(mipInit),
                    mipCount, 1, 0, Tiny3D::UUID::INVALID, Usage::kStatic, kCPURead);
                Texture2DPtr mipDst = T3D_TEXTURE_MGR.createTexture2D(
                    "K44-MipDst", mipSize, mipSize, PixelFormat::E_PF_R8G8B8A8, cloneBytes(mipInit),
                    mipCount, 1, 0, Tiny3D::UUID::INVALID, Usage::kStatic, kCPURead);
                Texture2DPtr mipDst2 = T3D_TEXTURE_MGR.createTexture2D(
                    "K44-MipDst2", mipSize, mipSize, PixelFormat::E_PF_R8G8B8A8, cloneBytes(mipInit),
                    mipCount, 1, 0, Tiny3D::UUID::INVALID, Usage::kStatic, kCPURead);
                check("multi-mip texture create", mipSrc != nullptr && mipDst != nullptr && mipDst2 != nullptr);
                if (mipSrc != nullptr && mipDst != nullptr && mipDst2 != nullptr)
                {
                    for (uint32_t m = 0; m < mipCount; ++m)
                    {
                        const uint32_t mw = TextureSubresource::getMipSize(mipSize, m);
                        const uint32_t mh = TextureSubresource::getMipSize(mipSize, m);
                        Buffer level = allocBytes(mw * mh * 4u);
                        for (uint32_t i = 0; i < mw * mh; ++i)
                        {
                            level.Data[i * 4u + 0] = static_cast<uint8_t>(20u * (m + 1u));
                            level.Data[i * 4u + 1] = static_cast<uint8_t>(10u * (m + 1u));
                            level.Data[i * 4u + 2] = static_cast<uint8_t>(5u * (m + 1u));
                            level.Data[i * 4u + 3] = 255;
                        }
                        check("fill source mip",
                            T3D_SUCCEEDED(ctx->updateTexture(mipSrc->getPixelBuffer(), m, 0, TextureBox{},
                                level.Data, 0, 0)));
                        level.release();
                    }

                    check("default whole-resource blit succeeds",
                        T3D_SUCCEEDED(ctx->blit(mipSrc.get(), mipDst.get())));
                    Buffer rbMip2;
                    const bool mappedMip2 = readback(mipDst->getPixelBuffer(), 2, rbMip2);
                    check("default blit copies mip 2",
                        mappedMip2 && rbMip2.DataSize >= 4
                        && rbMip2.Data[0] == 60 && rbMip2.Data[1] == 30 && rbMip2.Data[2] == 15);
                    rbMip2.release();

                    TextureSubresource twoMips{1, 2, 0, 0};
                    check("explicit mipCount=2 blit succeeds",
                        T3D_SUCCEEDED(ctx->blit(mipSrc.get(), mipDst2.get(),
                            Vector3::ZERO, Vector3::ZERO, Vector3::ZERO, twoMips, twoMips)));
                    Buffer rbMip1;
                    const bool mappedMip1 = readback(mipDst2->getPixelBuffer(), 1, rbMip1);
                    check("explicit mipCount=2 copies mip 1",
                        mappedMip1 && rbMip1.DataSize >= 4
                        && rbMip1.Data[0] == 40 && rbMip1.Data[1] == 20 && rbMip1.Data[2] == 10);
                    rbMip1.release();
                    Buffer rbMip0;
                    const bool mappedMip0 = readback(mipDst2->getPixelBuffer(), 0, rbMip0);
                    check("explicit mipCount=2 leaves mip 0 unchanged",
                        mappedMip0 && rbMip0.DataSize >= 4 && rbMip0.Data[0] == 0);
                    rbMip0.release();

                    check("partial multi-mip blit fails",
                        T3D_FAILED(ctx->blit(mipSrc.get(), mipDst.get(),
                            Vector3::ZERO, Vector3(4.0f, 4.0f, 1.0f), Vector3::ZERO,
                            TextureSubresource{}, TextureSubresource{})));
                    check("default whole-resource copyTexture succeeds",
                        T3D_SUCCEEDED(ctx->copyTexture(mipSrc->getPixelBuffer(), mipDst2->getPixelBuffer())));
                    Buffer rbCopyMip3;
                    const bool mappedMip3 = readback(mipDst2->getPixelBuffer(), 3, rbCopyMip3);
                    check("default copyTexture copies mip 3",
                        mappedMip3 && rbCopyMip3.DataSize >= 4
                        && rbCopyMip3.Data[0] == 80 && rbCopyMip3.Data[1] == 40 && rbCopyMip3.Data[2] == 20);
                    rbCopyMip3.release();
                }
                mipInit.release();
                TexturePtr srcBase = mipSrc;
                TexturePtr dstBase = mipDst;
                TexturePtr dst2Base = mipDst2;
                unloadTex(srcBase);
                unloadTex(dstBase);
                unloadTex(dst2Base);
            }

            return T3D_OK;
        }

        TResult verify() override
        {
            if (mFailures > 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : total %u sub-checks failed", getName(), mFailures);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        uint32_t mFailures {0};
    };

    //--------------------------------------------------------------------------
    // K45 : G-24 离屏 MSAA Resolve 与跨 Pass 直接采样契约
    //       1. 交替写 4x MSAA 颜色 RT + 直接材质/PS 采样（无隐式 blit） vs 显式 blit 对照；
    //       2. 同帧「写 1 -> 读 1 -> 再写 2 -> 再读 2」（含不重绑 PS SRV 直接复用旧槽位）；
    //       3. 1x vs 4x MSAA 中心斜边亚像素覆盖对比（点采样验证真实 4x 多采样混合）；
    //       4. 连续多次读（PS + blit + map）一致性；
    //       5. 多格式覆盖（RGBA8 / RGBA16F HDR > 1.0 / RGBA8_SRGB）与整数 MSAA 拒绝；
    //       6. 2-MRT + 4x MSAA 跨 Pass 各自直接采样；
    //       7. resize（31x31 -> 47x25）后直接采样及非法 resize 回滚后仍可读原内容；
    //       8. 假谓词（0 样本遮挡）期间与取消后直接采样不丢 Resolve；
    //       9. 活跃 RTV 同时绑作 PS SRV 的 Hazard 拦截与恢复；
    //      10. 4x MSAA 深度 RT 正常深度测试且不走颜色 Resolve。
    //--------------------------------------------------------------------------
    class CaseOffscreenMSAAResolveContract : public ComputeCase
    {
    public:
        const char *getName() const override { return "K45_OffscreenMSAAResolveContract"; }
        uint32_t getBackendMask() const override { return kBackendD3D11 | kBackendGL4; }
        uint32_t getRequiredCaps() const override { return kNeedReadback; }

        ~CaseOffscreenMSAAResolveContract() override
        {
            cleanup();
        }

        TResult setup() override
        {
            if (T3D_FAILED(mDraw.setup()))
            {
                return T3D_ERR_FAIL;
            }

            mSampleCenterPS = ComputeKernel::compileGraphics("K45-SampleCenterPS", SHADER_STAGE::kPixel,
                sampleCenterPSSource(), mDummySamplePS);
            mRedPS = ComputeKernel::compileGraphics("K45-RedPS", SHADER_STAGE::kPixel,
                solidRedPSSource(), mDummyRedPS);
            mPosColorVS = ComputeKernel::compileGraphics("K45-PosColorVS", SHADER_STAGE::kVertex,
                semanticPositionColorVSSource(), mDummyPosColorVS);
            mPosColorPS = ComputeKernel::compileGraphics("K45-PosColorPS", SHADER_STAGE::kPixel,
                vertexColorPSSource(), mDummyPosColorPS);
            mMrtCBPS = ComputeKernel::compileGraphics("K45-MrtCBPS", SHADER_STAGE::kPixel,
                mrtCBColorsPSSource(), mDummyMrtCBPS);
            if (mSampleCenterPS == nullptr || mRedPS == nullptr || mPosColorVS == nullptr
                || mPosColorPS == nullptr || mMrtCBPS == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            VertexAttributes attribs;
            attribs.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
                VertexAttribute::Semantic::E_VAS_POSITION, 0));
            attribs.push_back(VertexAttribute(0, sizeof(float) * 3, VertexAttribute::Type::E_VAT_FLOAT4,
                VertexAttribute::Semantic::E_VAS_DIFFUSE, 0));
            mPosColorDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attribs, mPosColorVS.get());
            if (mPosColorDecl == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            SamplerDesc pointDesc;
            pointDesc.MinFilter = FilterOptions::kPoint;
            pointDesc.MagFilter = FilterOptions::kPoint;
            pointDesc.MipFilter = FilterOptions::kNone;
            pointDesc.AddressU = TextureAddressMode::kClamp;
            pointDesc.AddressV = TextureAddressMode::kClamp;
            mPointSampler = T3D_RENDER_STATE_MGR.loadSamplerState(pointDesc);

            DepthStencilDesc depthOnDesc;
            depthOnDesc.DepthTestEnable = true;
            depthOnDesc.DepthWriteEnable = true;
            depthOnDesc.DepthFunc = CompareFunction::kLessEqual;
            mDepthWriteState = T3D_RENDER_STATE_MGR.loadDepthStencilState(depthOnDesc);

            RasterizerDesc rasterDesc;
            rasterDesc.CullMode = CullingMode::kNone;
            rasterDesc.MultisampleEnable = true;
            mMsaaRasterState = T3D_RENDER_STATE_MGR.loadRasterizerState(rasterDesc);

            if (mPointSampler == nullptr || mDepthWriteState == nullptr || mMsaaRasterState == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            // 构造经过 NDC (0,0) 的 45° 斜边白色三角形：(-1,-1) -> (1,1) -> (-1,1)
            const PosColorVert diagVerts[3] = {
                { -1.0f, -1.0f, 0.5f,  1.0f, 1.0f, 1.0f, 1.0f },
                {  1.0f,  1.0f, 0.5f,  1.0f, 1.0f, 1.0f, 1.0f },
                { -1.0f,  1.0f, 0.5f,  1.0f, 1.0f, 1.0f, 1.0f },
            };
            Buffer diagBuf = allocBytes(sizeof(diagVerts));
            memcpy(diagBuf.Data, diagVerts, sizeof(diagVerts));
            mDiagWhiteVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(PosColorVert), 3, diagBuf,
                MemoryType::kBoth, Usage::kImmutable, kCPUNone);
            diagBuf.release();

            // 构造 HDR 浮点全屏三角形：颜色 (2.5, 0.5, 0.25, 1.0)
            const PosColorVert hdrVerts[3] = {
                { -1.0f, -1.0f, 0.5f,  2.5f, 0.5f, 0.25f, 1.0f },
                {  3.0f, -1.0f, 0.5f,  2.5f, 0.5f, 0.25f, 1.0f },
                { -1.0f,  3.0f, 0.5f,  2.5f, 0.5f, 0.25f, 1.0f },
            };
            Buffer hdrBuf = allocBytes(sizeof(hdrVerts));
            memcpy(hdrBuf.Data, hdrVerts, sizeof(hdrVerts));
            mHdrColorVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(PosColorVert), 3, hdrBuf,
                MemoryType::kBoth, Usage::kImmutable, kCPUNone);
            hdrBuf.release();

            // 构造深度测试用双全屏板：近绿 z=0.25，远红 z=0.75
            const PosColorVert nearGreenVerts[3] = {
                { -1.0f, -1.0f, 0.25f,  0.0f, 1.0f, 0.0f, 1.0f },
                {  3.0f, -1.0f, 0.25f,  0.0f, 1.0f, 0.0f, 1.0f },
                { -1.0f,  3.0f, 0.25f,  0.0f, 1.0f, 0.0f, 1.0f },
            };
            Buffer nearBuf = allocBytes(sizeof(nearGreenVerts));
            memcpy(nearBuf.Data, nearGreenVerts, sizeof(nearGreenVerts));
            mNearGreenVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(PosColorVert), 3, nearBuf,
                MemoryType::kBoth, Usage::kImmutable, kCPUNone);
            nearBuf.release();

            const PosColorVert farRedVerts[3] = {
                { -1.0f, -1.0f, 0.75f,  1.0f, 0.0f, 0.0f, 1.0f },
                {  3.0f, -1.0f, 0.75f,  1.0f, 0.0f, 0.0f, 1.0f },
                { -1.0f,  3.0f, 0.75f,  1.0f, 0.0f, 0.0f, 1.0f },
            };
            Buffer farBuf = allocBytes(sizeof(farRedVerts));
            memcpy(farBuf.Data, farRedVerts, sizeof(farRedVerts));
            mFarRedVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(PosColorVert), 3, farBuf,
                MemoryType::kBoth, Usage::kImmutable, kCPUNone);
            farBuf.release();

            // 构造 MRT 颜色 CB：c0 = 洋红 (0.9, 0.1, 0.8, 1.0), c1 = 金黄 (0.95, 0.75, 0.1, 1.0)
            const float mrtData[12] = {
                0.90f, 0.10f, 0.80f, 1.0f,
                0.95f, 0.75f, 0.10f, 1.0f,
                0.00f, 0.00f, 0.00f, 1.0f
            };
            Buffer mrtBuf = allocBytes(sizeof(mrtData));
            memcpy(mrtBuf.Data, mrtData, sizeof(mrtData));
            mMrtCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer("BlitMRTColors", 0, mrtBuf,
                MemoryType::kBoth, Usage::kStatic, kCPUNone);
            mrtBuf.release();

            if (mDiagWhiteVB == nullptr || mHdrColorVB == nullptr
                || mNearGreenVB == nullptr || mFarRedVB == nullptr || mMrtCB == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            return T3D_OK;
        }

        TResult record() override
        {
            RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
            if (ctx == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            mFailures = 0;
            const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();

            auto check = [&](const char *label, bool cond)
            {
                if (!cond)
                {
                    APP_LOG_DEBUG("[%s] FAILED : %s", getName(), label);
                    ++mFailures;
                }
            };

            auto unloadRT = [](RenderTexturePtr &tex)
            {
                if (tex != nullptr)
                {
                    T3D_TEXTURE_MGR.unload(tex);
                    tex = nullptr;
                }
            };

            auto readCenterRGBA8 = [&](RenderTexture *rt, uint8_t outRGBA[4]) -> bool
            {
                ReadbackHandle h = mapColorRT(rt);
                if (!h.isValid()) return false;
                Buffer data;
                if (T3D_FAILED(unmapColorRT(rt, h, data))) return false;
                const uint8_t *p = pixelAt(data, rt->getWidth(), rt->getHeight(),
                    rt->getWidth() / 2, rt->getHeight() / 2);
                if (p == nullptr)
                {
                    data.release();
                    return false;
                }
                for (int c = 0; c < 4; ++c) outRGBA[c] = p[c];
                data.release();
                return true;
            };

            auto nearU8 = [](const uint8_t got[4], uint8_t er, uint8_t eg, uint8_t eb, int tol = 4) -> bool
            {
                return std::abs(int(got[0]) - int(er)) <= tol
                    && std::abs(int(got[1]) - int(eg)) <= tol
                    && std::abs(int(got[2]) - int(eb)) <= tol;
            };

            auto sampleToTarget = [&](RenderTexture *srcTex, RenderTexture *dstTex, bool rebindSRV)
            {
                RenderTargetPtr dstRT = RenderTarget::create(dstTex);
                ctx->setRenderTarget(dstRT.get());
                mDraw.bindStates(ctx);
                ctx->setViewport(kFullViewport);
                ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                ctx->beginPass();
                ctx->setVertexShader(mDraw.vs());
                ctx->setPixelShader(mSampleCenterPS.get());
                if (rebindSRV)
                {
                    PixelBuffers pbs;
                    pbs.push_back(PixelBufferPtr(srcTex->getPixelBuffer()));
                    ctx->setPSPixelBuffers(0, pbs);
                    Samplers samps;
                    samps.push_back(mPointSampler);
                    ctx->setPSSamplers(0, samps);
                }
                mDraw.draw(ctx);
                ctx->endPass();
            };

            if (!caps.supportsFormat(PixelFormat::E_PF_R8G8B8A8,
                kFormatSupportTexture | kFormatSupportRenderTarget | kFormatSupportMultisample))
            {
                APP_LOG_DEBUG("[%s] RGBA8 4x MSAA unsupported on active backend, skipping", getName());
                return T3D_OK;
            }

            // -----------------------------------------------------------------
            // 1. 交替写 4x MSAA 颜色 RT + 直接材质/PS 采样（无隐式 blit）vs 显式 blit 对照
            // -----------------------------------------------------------------
            {
                const uint32_t kSize = 31;
                RenderTexturePtr msaaRT = createColorRT("K45-RGBA8-4x", kSize, kSize, PixelFormat::E_PF_R8G8B8A8, 4, kCPURead);
                RenderTexturePtr directOut = createColorRT("K45-DirectOut", kSize, kSize, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
                RenderTexturePtr explicitOut = createColorRT("K45-ExplicitOut", kSize, kSize, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
                check("create 4x MSAA RGBA8 RT", msaaRT != nullptr && directOut != nullptr && explicitOut != nullptr);

                if (msaaRT != nullptr && directOut != nullptr && explicitOut != nullptr)
                {
                    RenderTargetPtr msaaTarget = RenderTarget::create(msaaRT);

                    // Round 1：清红橙色 (0.85, 0.20, 0.10) -> 直接采样（无 blit）-> 再显式 blit 对照
                    ctx->setRenderTarget(msaaTarget.get());
                    ctx->setViewport(kFullViewport);
                    ctx->clearColor(ColorRGBA(0.85f, 0.20f, 0.10f, 1.0f));
                    ctx->beginPass();
                    ctx->endPass();

                    sampleToTarget(msaaRT.get(), directOut.get(), true);
                    ctx->blit(msaaRT.get(), explicitOut.get());

                    uint8_t d1[4] = {}, e1[4] = {};
                    const bool okD1 = readCenterRGBA8(directOut.get(), d1);
                    const bool okE1 = readCenterRGBA8(explicitOut.get(), e1);
                    APP_LOG_DEBUG("[%s] Round1 direct=(%u,%u,%u,%u) explicit=(%u,%u,%u,%u)",
                        getName(), d1[0], d1[1], d1[2], d1[3], e1[0], e1[1], e1[2], e1[3]);
                    check("Round1 direct sample matches expected color (217,51,26)", okD1 && nearU8(d1, 217, 51, 26));
                    check("Round1 direct sample matches explicit blit", okD1 && okE1 && nearU8(d1, e1[0], e1[1], e1[2], 2));

                    // Round 2：立刻交替写青绿色 (0.10, 0.80, 0.70) -> 直接采样（无 blit）-> 显式 blit 对照
                    ctx->setRenderTarget(msaaTarget.get());
                    ctx->setViewport(kFullViewport);
                    ctx->clearColor(ColorRGBA(0.10f, 0.80f, 0.70f, 1.0f));
                    ctx->beginPass();
                    ctx->endPass();

                    sampleToTarget(msaaRT.get(), directOut.get(), true);
                    ctx->blit(msaaRT.get(), explicitOut.get());

                    uint8_t d2[4] = {}, e2[4] = {};
                    const bool okD2 = readCenterRGBA8(directOut.get(), d2);
                    const bool okE2 = readCenterRGBA8(explicitOut.get(), e2);
                    APP_LOG_DEBUG("[%s] Round2 direct=(%u,%u,%u,%u) explicit=(%u,%u,%u,%u)",
                        getName(), d2[0], d2[1], d2[2], d2[3], e2[0], e2[1], e2[2], e2[3]);
                    check("Round2 direct sample updated to (26,204,179)", okD2 && nearU8(d2, 26, 204, 179));
                    check("Round2 direct sample matches explicit blit", okD2 && okE2 && nearU8(d2, e2[0], e2[1], e2[2], 2));

                    // ---------------------------------------------------------
                    // 2. 同帧「写 1 -> 读 1 -> 再写 2 -> 再读 2」（第二次读故意不重绑 PS SRV）
                    // ---------------------------------------------------------
                    RenderTexturePtr outPass1 = createColorRT("K45-SameFrameOut1", kSize, kSize, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
                    RenderTexturePtr outPass2 = createColorRT("K45-SameFrameOut2", kSize, kSize, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
                    if (outPass1 != nullptr && outPass2 != nullptr)
                    {
                        // 写 1：纯红（通过 draw 写入，不只测试 clearColor）
                        ctx->setRenderTarget(msaaTarget.get());
                        mDraw.bindStates(ctx);
                        ctx->setViewport(kFullViewport);
                        ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                        ctx->beginPass();
                        ctx->setVertexShader(mDraw.vs());
                        ctx->setPixelShader(mRedPS.get());
                        mDraw.draw(ctx);
                        ctx->endPass();

                        // 读 1（绑定 PS t0）
                        sampleToTarget(msaaRT.get(), outPass1.get(), true);

                        // 再写 2：纯绿（draw 写入）
                        ctx->setRenderTarget(msaaTarget.get());
                        mDraw.bindStates(ctx);
                        ctx->setViewport(kFullViewport);
                        ctx->beginPass();
                        ctx->setVertexShader(mDraw.vs());
                        ctx->setPixelShader(mDraw.greenPS());
                        mDraw.draw(ctx);
                        ctx->endPass();

                        // 再读 2（故意 rebindSRV = false，验证未重绑 PS SRV 也能触发按需 Resolve）
                        sampleToTarget(msaaRT.get(), outPass2.get(), false);

                        uint8_t p1[4] = {}, p2[4] = {};
                        const bool okP1 = readCenterRGBA8(outPass1.get(), p1);
                        const bool okP2 = readCenterRGBA8(outPass2.get(), p2);
                        APP_LOG_DEBUG("[%s] SameFrame pass1=(%u,%u,%u) pass2=(%u,%u,%u)",
                            getName(), p1[0], p1[1], p1[2], p2[0], p2[1], p2[2]);
                        check("SameFrame write1->read1 gets red", okP1 && nearU8(p1, 255, 0, 0));
                        check("SameFrame write2->read2 (no SRV rebind) gets green", okP2 && nearU8(p2, 0, 255, 0));
                    }
                    unloadRT(outPass1);
                    unloadRT(outPass2);

                    // ---------------------------------------------------------
                    // 3. 1x vs 4x MSAA 中心斜边亚像素覆盖对比（点采样验证真实 4x 抗锯齿混合）
                    // ---------------------------------------------------------
                    RenderTexturePtr singleRT = createColorRT("K45-RGBA8-1x", kSize, kSize, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
                    if (singleRT != nullptr)
                    {
                        auto drawDiagonal = [&](RenderTexture *targetTex)
                        {
                            RenderTargetPtr target = RenderTarget::create(targetTex);
                            ctx->setRenderTarget(target.get());
                            mDraw.bindStates(ctx);
                            ctx->setRasterizerState(mMsaaRasterState.get());
                            ctx->setViewport(kFullViewport);
                            ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                            ctx->beginPass();
                            ctx->setVertexShader(mPosColorVS.get());
                            ctx->setPixelShader(mPosColorPS.get());
                            ctx->setVertexDeclaration(mPosColorDecl.get());
                            VertexBuffers vbs;
                            vbs.push_back(mDiagWhiteVB);
                            VertexStrides strides = { sizeof(PosColorVert) };
                            VertexOffsets offsets = { 0 };
                            ctx->setVertexBuffers(0, vbs, strides, offsets);
                            ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                            ctx->render(3, 0);
                            ctx->endPass();
                        };

                        drawDiagonal(singleRT.get());
                        drawDiagonal(msaaRT.get());

                        sampleToTarget(singleRT.get(), directOut.get(), true);
                        uint8_t s1x[4] = {};
                        const bool ok1x = readCenterRGBA8(directOut.get(), s1x);

                        sampleToTarget(msaaRT.get(), explicitOut.get(), true);
                        uint8_t s4x[4] = {};
                        const bool ok4x = readCenterRGBA8(explicitOut.get(), s4x);

                        APP_LOG_DEBUG("[%s] Diagonal center 1x=(%u,%u,%u) 4x=(%u,%u,%u)",
                            getName(), s1x[0], s1x[1], s1x[2], s4x[0], s4x[1], s4x[2]);
                        check("1x diagonal center is binary (0 or 255)", ok1x && (s1x[0] <= 2 || s1x[0] >= 253));
                        check("4x MSAA diagonal center is antialiased intermediate gray", ok4x && s4x[0] >= 32 && s4x[0] <= 224);
                    }
                    unloadRT(singleRT);

                    // ---------------------------------------------------------
                    // 4. 连续多次读（PS + blit + map）一致性
                    // ---------------------------------------------------------
                    {
                        ctx->setRenderTarget(msaaTarget.get());
                        ctx->setViewport(kFullViewport);
                        ctx->clearColor(ColorRGBA(0.30f, 0.50f, 0.90f, 1.0f));
                        ctx->beginPass();
                        ctx->endPass();

                        sampleToTarget(msaaRT.get(), directOut.get(), true);
                        ctx->blit(msaaRT.get(), explicitOut.get());

                        uint8_t rPS[4] = {}, rBlit[4] = {}, rMap[4] = {};
                        const bool okPS = readCenterRGBA8(directOut.get(), rPS);
                        const bool okBlit = readCenterRGBA8(explicitOut.get(), rBlit);
                        const bool okMap = readCenterRGBA8(msaaRT.get(), rMap);
                        check("Multi-read PS / blit / map all match (77,128,230)",
                            okPS && okBlit && okMap
                            && nearU8(rPS, 77, 128, 230)
                            && nearU8(rBlit, rPS[0], rPS[1], rPS[2], 2)
                            && nearU8(rMap, rPS[0], rPS[1], rPS[2], 2));
                    }

                    // ---------------------------------------------------------
                    // 7. resize 后直接采样与非法 resize 回滚后仍可读原内容
                    // ---------------------------------------------------------
                    {
                        const TResult resizeOk = msaaRT->resize(47, 25);
                        check("4x MSAA RT resize(47,25) succeeds", T3D_SUCCEEDED(resizeOk)
                            && msaaRT->getWidth() == 47 && msaaRT->getHeight() == 25);
                        if (T3D_SUCCEEDED(resizeOk))
                        {
                            RenderTargetPtr resizedTarget = RenderTarget::create(msaaRT);
                            ctx->setRenderTarget(resizedTarget.get());
                            ctx->setViewport(kFullViewport);
                            ctx->clearColor(ColorRGBA(0.60f, 0.30f, 0.85f, 1.0f));
                            ctx->beginPass();
                            ctx->endPass();

                            sampleToTarget(msaaRT.get(), directOut.get(), true);
                            uint8_t rAfter[4] = {};
                            const bool okAfter = readCenterRGBA8(directOut.get(), rAfter);
                            check("After resize(47,25), direct sample gets (153,77,217)",
                                okAfter && nearU8(rAfter, 153, 77, 217));

                            // 非法超大 resize 回滚后仍能正确采样原内容
                            const TResult badResize = msaaRT->resize(65536, 65536);
                            check("Invalid resize(65536,65536) fails and rolls back size",
                                T3D_FAILED(badResize) && msaaRT->getWidth() == 47 && msaaRT->getHeight() == 25);

                            sampleToTarget(msaaRT.get(), directOut.get(), true);
                            uint8_t rRollback[4] = {};
                            const bool okRollback = readCenterRGBA8(directOut.get(), rRollback);
                            check("After failed resize rollback, direct sample still gets (153,77,217)",
                                okRollback && nearU8(rRollback, 153, 77, 217));
                        }
                    }

                    // ---------------------------------------------------------
                    // 8. 假谓词（0 样本通过）期间不阻塞按需 Resolve，取消后仍可读最新值
                    // ---------------------------------------------------------
                    if (caps.supportsBinaryOcclusionQuery && caps.supportsPredication)
                    {
                        RHIQueryPtr occQuery = ctx->createQuery(QueryType::kBinaryOcclusion);
                        if (occQuery != nullptr)
                        {
                            RenderTargetPtr target = RenderTarget::create(msaaRT);
                            ctx->setRenderTarget(target.get());
                            ctx->setViewport(kFullViewport);
                            ctx->clearColor(ColorRGBA(0.25f, 0.75f, 0.45f, 1.0f));
                            ctx->beginPass();
                            ctx->beginQuery(occQuery.get());
                            // 空查询：0 样本通过 -> 假谓词
                            ctx->endQuery(occQuery.get());
                            ctx->endPass();

                            // 在假谓词下尝试用 msaaRT 采样绘制（绘制应被谓词跳过，但不应破坏 Resolve 语义）
                            RenderTargetPtr outTarget = RenderTarget::create(directOut);
                            ctx->setRenderTarget(outTarget.get());
                            mDraw.bindStates(ctx);
                            ctx->setViewport(kFullViewport);
                            ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                            ctx->beginPass();
                            ctx->setPredication(occQuery.get());
                            ctx->setVertexShader(mDraw.vs());
                            ctx->setPixelShader(mSampleCenterPS.get());
                            PixelBuffers pbs;
                            pbs.push_back(PixelBufferPtr(msaaRT->getPixelBuffer()));
                            ctx->setPSPixelBuffers(0, pbs);
                            Samplers samps;
                            samps.push_back(mPointSampler);
                            ctx->setPSSamplers(0, samps);
                            mDraw.draw(ctx);
                            ctx->setPredication(nullptr);
                            // 取消谓词后立即不重绑 SRV 直接绘制，必须读到最新值 (64,191,115)
                            mDraw.draw(ctx);
                            ctx->endPass();

                            uint8_t rPred[4] = {};
                            const bool okPred = readCenterRGBA8(directOut.get(), rPred);
                            check("Predication does not swallow on-demand MSAA resolve",
                                okPred && nearU8(rPred, 64, 191, 115));
                        }
                    }

                    // ---------------------------------------------------------
                    // 9. 活跃 RTV 同时绑作 PS SRV 的 Hazard 保护与恢复
                    // ---------------------------------------------------------
                    {
                        RenderTargetPtr target = RenderTarget::create(msaaRT);
                        ctx->setRenderTarget(target.get());
                        mDraw.bindStates(ctx);
                        ctx->setViewport(kFullViewport);
                        ctx->clearColor(ColorRGBA(0.50f, 0.25f, 0.75f, 1.0f));
                        ctx->beginPass();
                        ctx->setVertexShader(mDraw.vs());
                        ctx->setPixelShader(mSampleCenterPS.get());
                        PixelBuffers pbs;
                        pbs.push_back(PixelBufferPtr(msaaRT->getPixelBuffer()));
                        ctx->setPSPixelBuffers(0, pbs);
                        Samplers samps;
                        samps.push_back(mPointSampler);
                        ctx->setPSSamplers(0, samps);
                        // 自采样 hazard 调用不应崩溃
                        mDraw.draw(ctx);
                        ctx->endPass();

                        // 恢复正常：清成新颜色并跨 Pass 采样
                        ctx->setRenderTarget(target.get());
                        ctx->setViewport(kFullViewport);
                        ctx->clearColor(ColorRGBA(0.15f, 0.65f, 0.95f, 1.0f));
                        ctx->beginPass();
                        ctx->endPass();

                        sampleToTarget(msaaRT.get(), directOut.get(), true);
                        uint8_t rRec[4] = {};
                        const bool okRec = readCenterRGBA8(directOut.get(), rRec);
                        check("After RTV/SRV hazard attempt, subsequent normal resolve succeeds (38,166,242)",
                            okRec && nearU8(rRec, 38, 166, 242));
                    }
                }

                unloadRT(msaaRT);
                unloadRT(directOut);
                unloadRT(explicitOut);
            }

            // -----------------------------------------------------------------
            // 5. 多格式覆盖：RGBA16F HDR (>1.0) / RGBA8_SRGB / 整数格式 MSAA 拒绝
            // -----------------------------------------------------------------
            if (caps.supportsFormat(PixelFormat::E_PF_R16G16B16A16_FLOAT,
                kFormatSupportTexture | kFormatSupportRenderTarget | kFormatSupportMultisample))
            {
                RenderTexturePtr hdrMsaa = createColorRT("K45-RGBA16F-4x", 16, 16, PixelFormat::E_PF_R16G16B16A16_FLOAT, 4, kCPUNone);
                RenderTexturePtr hdrOut = createColorRT("K45-RGBA16F-Out", 16, 16, PixelFormat::E_PF_R16G16B16A16_FLOAT, 1, kCPURead);
                check("create 4x MSAA RGBA16F RT", hdrMsaa != nullptr && hdrOut != nullptr);
                if (hdrMsaa != nullptr && hdrOut != nullptr)
                {
                    RenderTargetPtr hdrTarget = RenderTarget::create(hdrMsaa);
                    ctx->setRenderTarget(hdrTarget.get());
                    mDraw.bindStates(ctx);
                    ctx->setViewport(kFullViewport);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    ctx->beginPass();
                    ctx->setVertexShader(mPosColorVS.get());
                    ctx->setPixelShader(mPosColorPS.get());
                    ctx->setVertexDeclaration(mPosColorDecl.get());
                    VertexBuffers vbs;
                    vbs.push_back(mHdrColorVB);
                    VertexStrides strides = { sizeof(PosColorVert) };
                    VertexOffsets offsets = { 0 };
                    ctx->setVertexBuffers(0, vbs, strides, offsets);
                    ctx->setPrimitiveType(PrimitiveType::kTriangleList);
                    ctx->render(3, 0);
                    ctx->endPass();

                    sampleToTarget(hdrMsaa.get(), hdrOut.get(), true);

                    ReadbackRegion region;
                    region.size = Vector3(16.0f, 16.0f, 1.0f);
                    ReadbackHandle h = ctx->map(hdrOut->getPixelBuffer(), region);
                    Buffer data;
                    bool hdrOk = false;
                    if (h.isValid() && T3D_SUCCEEDED(ctx->unmap(h, data)) && data.Data != nullptr && data.DataSize >= 16u * 16u * 8u)
                    {
                        const size_t pitch = data.DataSize / 16u;
                        const uint16_t *halfPx = reinterpret_cast<const uint16_t *>(data.Data + 8u * pitch + 8u * 8u);
                        auto halfToFloat = [](uint16_t h16) -> float
                        {
                            const uint32_t sign = (uint32_t(h16) & 0x8000u) << 16;
                            const uint32_t exp = (uint32_t(h16) >> 10) & 0x1Fu;
                            const uint32_t frac = uint32_t(h16) & 0x03FFu;
                            uint32_t bits = 0;
                            if (exp == 0)
                            {
                                bits = sign;
                            }
                            else if (exp == 31)
                            {
                                bits = sign | 0x7F800000u | (frac << 13);
                            }
                            else
                            {
                                bits = sign | ((exp + 112u) << 23) | (frac << 13);
                            }
                            float f = 0.0f;
                            memcpy(&f, &bits, sizeof(float));
                            return f;
                        };
                        const float r = halfToFloat(halfPx[0]);
                        const float g = halfToFloat(halfPx[1]);
                        const float b = halfToFloat(halfPx[2]);
                        APP_LOG_DEBUG("[%s] RGBA16F 4x direct sample = (%.3f, %.3f, %.3f)", getName(), r, g, b);
                        hdrOk = (std::fabs(r - 2.5f) < 0.05f && std::fabs(g - 0.5f) < 0.05f && std::fabs(b - 0.25f) < 0.05f);
                    }
                    data.release();
                    check("RGBA16F 4x MSAA HDR (>1.0) direct sample preserves (2.5, 0.5, 0.25)", hdrOk);
                }
                unloadRT(hdrMsaa);
                unloadRT(hdrOut);
            }

            if (caps.supportsFormat(PixelFormat::E_PF_R8G8B8A8_SRGB,
                kFormatSupportTexture | kFormatSupportRenderTarget | kFormatSupportMultisample))
            {
                RenderTexturePtr srgbMsaa = createColorRT("K45-SRGB-4x", 16, 16, PixelFormat::E_PF_R8G8B8A8_SRGB, 4, kCPUNone);
                RenderTexturePtr linOut = createColorRT("K45-SRGB-LinOut", 16, 16, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
                check("create 4x MSAA RGBA8_SRGB RT", srgbMsaa != nullptr && linOut != nullptr);
                if (srgbMsaa != nullptr && linOut != nullptr)
                {
                    RenderTargetPtr srgbTarget = RenderTarget::create(srgbMsaa);
                    ctx->setRenderTarget(srgbTarget.get());
                    ctx->setViewport(kFullViewport);
                    // 线性 0.5 写入 sRGB RT 后编码为 ~188，再作为 sRGB 纹理采样解码回线性 ~0.5 (~128)
                    ctx->clearColor(ColorRGBA(0.5f, 0.25f, 0.75f, 1.0f));
                    ctx->beginPass();
                    ctx->endPass();

                    sampleToTarget(srgbMsaa.get(), linOut.get(), true);
                    uint8_t srgbPx[4] = {};
                    const bool okSrgb = readCenterRGBA8(linOut.get(), srgbPx);
                    APP_LOG_DEBUG("[%s] RGBA8_SRGB 4x direct sample (linearized) = (%u,%u,%u)",
                        getName(), srgbPx[0], srgbPx[1], srgbPx[2]);
                    check("RGBA8_SRGB 4x MSAA direct sample round-trips linear (128,64,191)",
                        okSrgb && nearU8(srgbPx, 128, 64, 191, 6));
                }
                unloadRT(srgbMsaa);
                unloadRT(linOut);
            }

            {
                // 整数格式不支持 MSAA Resolve，创建必须被拒绝
                RenderTexturePtr uintMsaa = createColorRT("K45-UINT-4x-Reject", 16, 16, PixelFormat::E_PF_R8G8B8A8_UINT, 4, kCPUNone);
                const bool uintRejected = (uintMsaa == nullptr
                    || uintMsaa->getPixelBuffer() == nullptr
                    || !uintMsaa->getPixelBuffer()->hasValidRHIResource());
                check("Integer format (R8G8B8A8_UINT) 4x MSAA RT is rejected", uintRejected);
                unloadRT(uintMsaa);
            }

            // -----------------------------------------------------------------
            // 6. 2-MRT + 4x MSAA 跨 Pass 各自直接采样
            // -----------------------------------------------------------------
            {
                RenderTexturePtr mrt0 = createColorRT("K45-MRT0-4x", 16, 16, PixelFormat::E_PF_R8G8B8A8, 4, kCPUNone);
                RenderTexturePtr mrt1 = createColorRT("K45-MRT1-4x", 16, 16, PixelFormat::E_PF_R8G8B8A8, 4, kCPUNone);
                RenderTexturePtr mrtOut0 = createColorRT("K45-MRTOut0", 16, 16, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
                RenderTexturePtr mrtOut1 = createColorRT("K45-MRTOut1", 16, 16, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
                if (mrt0 != nullptr && mrt1 != nullptr && mrtOut0 != nullptr && mrtOut1 != nullptr)
                {
                    RenderTextures mrtColors = { mrt0, mrt1 };
                    RenderTargetPtr mrtTarget = RenderTarget::create(mrtColors, nullptr);
                    ctx->setRenderTarget(mrtTarget.get());
                    mDraw.bindStates(ctx);
                    ctx->setViewport(kFullViewport);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    ctx->beginPass();
                    ctx->setVertexShader(mDraw.vs());
                    ctx->setPixelShader(mMrtCBPS.get());
                    ConstantBuffers cbs = { mMrtCB };
                    ctx->setPSConstantBuffers(0, cbs);
                    mDraw.draw(ctx);
                    ctx->endPass();

                    sampleToTarget(mrt0.get(), mrtOut0.get(), true);
                    sampleToTarget(mrt1.get(), mrtOut1.get(), true);

                    uint8_t m0[4] = {}, m1[4] = {};
                    const bool okM0 = readCenterRGBA8(mrtOut0.get(), m0);
                    const bool okM1 = readCenterRGBA8(mrtOut1.get(), m1);
                    APP_LOG_DEBUG("[%s] 2-MRT 4x direct sample att0=(%u,%u,%u) att1=(%u,%u,%u)",
                        getName(), m0[0], m0[1], m0[2], m1[0], m1[1], m1[2]);
                    check("2-MRT 4x attachment 0 direct sample matches (230,26,204)", okM0 && nearU8(m0, 230, 26, 204));
                    check("2-MRT 4x attachment 1 direct sample matches (242,191,26)", okM1 && nearU8(m1, 242, 191, 26));
                }
                unloadRT(mrt0);
                unloadRT(mrt1);
                unloadRT(mrtOut0);
                unloadRT(mrtOut1);
            }

            // -----------------------------------------------------------------
            // 10. 4x MSAA 深度 RT 正常深度测试且颜色 Resolve 正确
            // -----------------------------------------------------------------
            if (caps.supportsFormat(PixelFormat::E_PF_D24_UNORM_S8_UINT,
                kFormatSupportDepthStencil | kFormatSupportMultisample))
            {
                RenderTexturePtr color4x = createColorRT("K45-DepthColor-4x", 16, 16, PixelFormat::E_PF_R8G8B8A8, 4, kCPUNone);
                RenderTexturePtr depth4x = createColorRT("K45-Depth-4x", 16, 16, PixelFormat::E_PF_D24_UNORM_S8_UINT, 4, kCPUNone, true);
                RenderTexturePtr depthColorOut = createColorRT("K45-DepthColorOut", 16, 16, PixelFormat::E_PF_R8G8B8A8, 1, kCPURead);
                if (color4x != nullptr && depth4x != nullptr && depthColorOut != nullptr)
                {
                    RenderTargetPtr rt = RenderTarget::create(color4x, depth4x);
                    ctx->setRenderTarget(rt.get());
                    mDraw.bindStates(ctx);
                    ctx->setDepthStencilState(mDepthWriteState.get());
                    ctx->setViewport(kFullViewport);
                    ctx->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
                    ctx->clearDepthStencil(1.0f, 0);
                    ctx->beginPass();
                    ctx->setVertexShader(mPosColorVS.get());
                    ctx->setPixelShader(mPosColorPS.get());
                    ctx->setVertexDeclaration(mPosColorDecl.get());
                    ctx->setPrimitiveType(PrimitiveType::kTriangleList);

                    // 先画近绿 (z=0.25)，再画远红 (z=0.75)，深度测试必须让绿色胜出
                    VertexStrides strides = { sizeof(PosColorVert) };
                    VertexOffsets offsets = { 0 };
                    VertexBuffers vbsNear = { mNearGreenVB };
                    ctx->setVertexBuffers(0, vbsNear, strides, offsets);
                    ctx->render(3, 0);

                    VertexBuffers vbsFar = { mFarRedVB };
                    ctx->setVertexBuffers(0, vbsFar, strides, offsets);
                    ctx->render(3, 0);
                    ctx->endPass();

                    sampleToTarget(color4x.get(), depthColorOut.get(), true);
                    uint8_t dCol[4] = {};
                    const bool okDCol = readCenterRGBA8(depthColorOut.get(), dCol);
                    check("4x MSAA color + 4x MSAA depth test preserves near green on direct sample",
                        okDCol && nearU8(dCol, 0, 255, 0));
                }
                unloadRT(color4x);
                unloadRT(depth4x);
                unloadRT(depthColorOut);
            }

            ctx->reset();
            return T3D_OK;
        }

        TResult verify() override
        {
            if (mFailures > 0)
            {
                APP_LOG_DEBUG("[%s] FAILED : total %u sub-checks failed", getName(), mFailures);
                return T3D_ERR_FAIL;
            }
            return T3D_OK;
        }

    private:
        struct PosColorVert
        {
            float x, y, z;
            float r, g, b, a;
        };

        void cleanup()
        {
            mSampleCenterPS = nullptr;
            mDummySamplePS = nullptr;
            mRedPS = nullptr;
            mDummyRedPS = nullptr;
            mPosColorVS = nullptr;
            mDummyPosColorVS = nullptr;
            mPosColorPS = nullptr;
            mDummyPosColorPS = nullptr;
            mMrtCBPS = nullptr;
            mDummyMrtCBPS = nullptr;
            mDummyRedPS = nullptr;
            mPosColorDecl = nullptr;
            mPointSampler = nullptr;
            mDepthWriteState = nullptr;
            mMsaaRasterState = nullptr;
            mDiagWhiteVB = nullptr;
            mHdrColorVB = nullptr;
            mNearGreenVB = nullptr;
            mFarRedVB = nullptr;
            mMrtCB = nullptr;
        }

        FullscreenDraw          mDraw;
        ShaderVariantPtr        mSampleCenterPS;
        ShaderPtr               mDummySamplePS;
        ShaderVariantPtr        mPosColorVS;
        ShaderPtr               mDummyPosColorVS;
        ShaderVariantPtr        mPosColorPS;
        ShaderPtr               mDummyPosColorPS;
        ShaderVariantPtr        mMrtCBPS;
        ShaderPtr               mDummyMrtCBPS;
        ShaderVariantPtr        mRedPS;
        ShaderPtr               mDummyRedPS;
        VertexDeclarationPtr    mPosColorDecl;
        SamplerStatePtr         mPointSampler;
        DepthStencilStatePtr    mDepthWriteState;
        RasterizerStatePtr      mMsaaRasterState;
        VertexBufferPtr         mDiagWhiteVB;
        VertexBufferPtr         mHdrColorVB;
        VertexBufferPtr         mNearGreenVB;
        VertexBufferPtr         mFarRedVB;
        ConstantBufferPtr       mMrtCB;
        uint32_t                mFailures {0};
    };
}


void buildComputeCases(std::vector<ComputeCasePtr> &cases)
{
    cases.clear();
    cases.emplace_back(new CaseLinearWrite());
    cases.emplace_back(new CaseSaxpy());
    cases.emplace_back(new CaseRawTyped());
    cases.emplace_back(new CaseReduce());
    cases.emplace_back(new CaseTextureWrite());
    cases.emplace_back(new CaseReflect());
    cases.emplace_back(new CaseDispatchIndirect());
    cases.emplace_back(new CaseCopyCount());
    cases.emplace_back(new CaseVertexBufferSRV());
    cases.emplace_back(new CaseMsaaScaledBlit());
    cases.emplace_back(new CaseShaderBindOrder());
    cases.emplace_back(new CaseWindowViewport());
    cases.emplace_back(new CaseSamplerBorderColor());
    cases.emplace_back(new CaseLargeDispatch());
    cases.emplace_back(new CaseDynamicStructuredWrite());
    cases.emplace_back(new CaseDepthStencilFormats());
    cases.emplace_back(new CaseCrossStageTextures());
    cases.emplace_back(new CaseWindowExternalDepth());
    cases.emplace_back(new CaseMsaaTexture());
    cases.emplace_back(new CaseTextureWrite(true));
    cases.emplace_back(new CaseRenderTextureUAVTarget());
    cases.emplace_back(new CaseUAVSlotRange());
    cases.emplace_back(new CaseConstantBufferSlots());
    cases.emplace_back(new CaseTwoSamplersOneTexture());
    cases.emplace_back(new CaseRegisterOrder());
    cases.emplace_back(new CaseInlineSampler());
    cases.emplace_back(new CaseTextureArray());
    cases.emplace_back(new CaseDepthBiasClamp());
    cases.emplace_back(new CaseBufferKinds());
    cases.emplace_back(new CaseBufferCounters());
    cases.emplace_back(new CaseVertexSemantics());
    cases.emplace_back(new CaseCreateValidation());
    cases.emplace_back(new CaseReadbackStagingPool());
    cases.emplace_back(new CaseLargeReadback());
    cases.emplace_back(new CaseColorOnlyNoDepth());
    cases.emplace_back(new CaseTextureUpdateRHIContract());
    cases.emplace_back(new CaseClearColorRHIContract());
    cases.emplace_back(new CaseDeviceLostRHIContract());
    cases.emplace_back(new CaseMRTAttachmentValidationContract());
    cases.emplace_back(new CaseTextureCreationAndResizeContract());
    cases.emplace_back(new CaseBlitStateIsolationContract());
    cases.emplace_back(new CaseDynamicCBWriteCapabilityContract());
    cases.emplace_back(new CaseTextureLayoutMipBlitContract());
    cases.emplace_back(new CaseOffscreenMSAAResolveContract());
}

uint32_t currentBackendBit()
{
    RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
    if (renderer == nullptr)
    {
        return kBackendOther;
    }

    const String &name = renderer->getName();
    if (name == RHIRenderer::DIRECT3D11 || name == RHIRenderer::DIRECT3D11_CONSOLE)
    {
        return kBackendD3D11;
    }
    if (name == RHIRenderer::OPENGL4 || name == RHIRenderer::OPENGL4_CONSOLE)
    {
        return kBackendGL4;
    }
    if (name == RHIRenderer::OPENGLES3)
    {
        return kBackendGLES3;
    }

    return kBackendOther;
}

bool isCaseRunnable(const ComputeCase &c, const RHICapabilities &caps,
    uint32_t backendBit, String &reason)
{
    if ((c.getBackendMask() & backendBit) == 0)
    {
        reason = "backend not in case's backendMask";
        return false;
    }

    const uint32_t need = c.getRequiredCaps();

    struct CapCheck
    {
        uint32_t    bit;
        bool        supported;
        const char *name;
    };

    const CapCheck checks[] =
    {
        { kNeedCompute,          caps.supportsCompute,             "supportsCompute"             },
        { kNeedUnorderedAccess,  caps.supportsUnorderedAccess,     "supportsUnorderedAccess"     },
        { kNeedStructuredBuffer, caps.supportsStructuredBuffer,    "supportsStructuredBuffer"    },
        { kNeedReadback,         caps.supportsReadback,            "supportsReadback"            },
        { kNeedIndirectDraw,     caps.supportsIndirectDraw,        "supportsIndirectDraw"        },
        { kNeedIndirectDispatch, caps.supportsIndirectDispatch,    "supportsIndirectDispatch"    },
        { kNeedAppendConsume,    caps.supportsAppendConsumeBuffer, "supportsAppendConsumeBuffer" },
    };

    for (const CapCheck &check : checks)
    {
        if ((need & check.bit) != 0 && !check.supported)
        {
            reason = String("missing capability : ") + check.name;
            return false;
        }
    }

    return true;
}
