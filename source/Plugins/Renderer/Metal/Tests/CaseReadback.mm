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
#error "CaseReadback.mm must be compiled with ARC (-fobjc-arc)"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        struct CheckCounter
        {
            uint32_t totalChecks {0};
            uint32_t failedChecks {0};
            uint64_t totalVerifiedBytes {0};
        };

        bool CheckCond(CheckCounter &cc, bool cond, const char *msg)
        {
            cc.totalChecks++;
            if (!cond)
            {
                cc.failedChecks++;
                fprintf(stderr, "[readback FAIL] %s\n", msg);
                return false;
            }
            return true;
        }

        bool CheckBytesExact(CheckCounter &cc, const Buffer &actual,
            const uint8_t *expected, size_t expectedBytes, const char *label)
        {
            cc.totalChecks++;
            if (actual.Data == nullptr || actual.DataSize != expectedBytes)
            {
                cc.failedChecks++;
                fprintf(stderr,
                    "[readback FAIL] %s: size mismatch (actual=%zu ptr=%p, expected=%zu)\n",
                    label, actual.DataSize, static_cast<const void *>(actual.Data), expectedBytes);
                return false;
            }

            for (size_t i = 0; i < expectedBytes; ++i)
            {
                if (actual.Data[i] != expected[i])
                {
                    cc.failedChecks++;
                    fprintf(stderr,
                        "[readback FAIL] %s: first diff at byte %zu/%zu (actual=0x%02X, expected=0x%02X)\n",
                        label, i, expectedBytes,
                        static_cast<unsigned>(actual.Data[i]),
                        static_cast<unsigned>(expected[i]));
                    return false;
                }
            }

            cc.totalVerifiedBytes += expectedBytes;
            printf("[readback OK]   %s: verified %zu bytes (first diff: none)\n", label, expectedBytes);
            return true;
        }

        bool CheckSolidRGBA8(CheckCounter &cc, const Buffer &actual,
            uint32_t width, uint32_t height,
            uint8_t r, uint8_t g, uint8_t b, uint8_t a, int tol, const char *label)
        {
            cc.totalChecks++;
            const size_t expectedBytes = static_cast<size_t>(width) * height * 4u;
            if (actual.Data == nullptr || actual.DataSize != expectedBytes)
            {
                cc.failedChecks++;
                fprintf(stderr,
                    "[readback FAIL] %s: size mismatch (actual=%zu, expected=%zu)\n",
                    label, actual.DataSize, expectedBytes);
                return false;
            }

            const uint8_t exp[4] = { r, g, b, a };
            for (uint32_t y = 0; y < height; ++y)
            {
                for (uint32_t x = 0; x < width; ++x)
                {
                    const size_t idx = (static_cast<size_t>(y) * width + x) * 4u;
                    for (uint32_t c = 0; c < 4u; ++c)
                    {
                        const int diff = std::abs(static_cast<int>(actual.Data[idx + c]) - static_cast<int>(exp[c]));
                        if (diff > tol)
                        {
                            cc.failedChecks++;
                            fprintf(stderr,
                                "[readback FAIL] %s: first diff at pixel (%u,%u) ch=%u (actual=%u, expected=%u, tol=%d)\n",
                                label, x, y, c,
                                static_cast<unsigned>(actual.Data[idx + c]),
                                static_cast<unsigned>(exp[c]), tol);
                            return false;
                        }
                    }
                }
            }

            cc.totalVerifiedBytes += expectedBytes;
            printf("[readback OK]   %s: verified %ux%u (%zu bytes) solid RGBA=(%u,%u,%u,%u)\n",
                label, width, height, expectedBytes,
                static_cast<unsigned>(r), static_cast<unsigned>(g),
                static_cast<unsigned>(b), static_cast<unsigned>(a));
            return true;
        }

        Buffer MakeOwnedBuffer(const void *data, size_t size)
        {
            Buffer buf;
            buf.Data = T3D_POD_NEW_ARRAY(uint8_t, size);
            buf.DataSize = size;
            if (data != nullptr && size > 0)
            {
                std::memcpy(buf.Data, data, size);
            }
            return buf;
        }

        Buffer MakePrefilledSentinelBuffer()
        {
            const uint8_t sentinel[16] = {
                0xDE, 0xAD, 0xBE, 0xEF, 0x11, 0x22, 0x33, 0x44,
                0x55, 0x66, 0x77, 0x88, 0xAA, 0xBB, 0xCC, 0xDD
            };
            return MakeOwnedBuffer(sentinel, sizeof(sentinel));
        }

        bool CheckBufferCleared(CheckCounter &cc, const Buffer &buf, const char *label)
        {
            return CheckCond(cc, buf.Data == nullptr && buf.DataSize == 0, label);
        }

        std::vector<uint8_t> BuildPatternBytes(size_t count, uint8_t seed)
        {
            std::vector<uint8_t> out(count);
            for (size_t i = 0; i < count; ++i)
            {
                out[i] = static_cast<uint8_t>((i * 37u + seed * 13u + 7u) & 0xFFu);
            }
            return out;
        }

        /// 生成确定性纹理全子资源数据（先 slice/face，再 mip，再 Z，再 Y，再 X），供上传与 CPU 参考值核对
        struct SubresourceRef
        {
            uint32_t mipW {1};
            uint32_t mipH {1};
            uint32_t mipD {1};
            size_t   tightRowPitch {0};
            uint32_t rowCount {0};
            size_t   tightSliceBytes {0};
            size_t   offset {0};
            size_t   size {0};
        };

        std::vector<uint8_t> BuildTextureChain(
            PixelFormat format, uint32_t width, uint32_t height, uint32_t depth,
            uint32_t mipLevels, uint32_t totalSlices, bool is1D, bool is3D, uint8_t seed,
            std::vector<SubresourceRef> &outRefs)
        {
            outRefs.clear();
            outRefs.resize(static_cast<size_t>(totalSlices) * mipLevels);
            size_t totalBytes = 0;
            for (uint32_t s = 0; s < totalSlices; ++s)
            {
                for (uint32_t m = 0; m < mipLevels; ++m)
                {
                    SubresourceRef ref {};
                    ref.mipW = TextureSubresource::getMipSize(width, m);
                    ref.mipH = is1D ? 1u : TextureSubresource::getMipSize(height, m);
                    ref.mipD = is3D ? TextureSubresource::getMipSize(depth, m) : 1u;
                    ref.tightRowPitch = PixelFormatUtil::getRowPitch(format, ref.mipW);
                    ref.rowCount = PixelFormatUtil::getRowCount(format, ref.mipH);
                    ref.tightSliceBytes = ref.tightRowPitch * ref.rowCount;
                    ref.offset = totalBytes;
                    ref.size = ref.tightSliceBytes * ref.mipD;
                    outRefs[static_cast<size_t>(s) * mipLevels + m] = ref;
                    totalBytes += ref.size;
                }
            }

            std::vector<uint8_t> data(totalBytes);
            for (uint32_t s = 0; s < totalSlices; ++s)
            {
                for (uint32_t m = 0; m < mipLevels; ++m)
                {
                    const SubresourceRef &ref = outRefs[static_cast<size_t>(s) * mipLevels + m];
                    for (uint32_t z = 0; z < ref.mipD; ++z)
                    {
                        for (uint32_t y = 0; y < ref.rowCount; ++y)
                        {
                            uint8_t *row = data.data() + ref.offset
                                + static_cast<size_t>(z) * ref.tightSliceBytes
                                + static_cast<size_t>(y) * ref.tightRowPitch;
                            for (size_t bx = 0; bx < ref.tightRowPitch; ++bx)
                            {
                                row[bx] = static_cast<uint8_t>(
                                    (seed * 19u + s * 41u + m * 23u + z * 53u + y * 11u + bx * 7u + 3u) & 0xFFu);
                            }
                        }
                    }
                }
            }
            return data;
        }

        std::vector<uint8_t> ExtractExpectedTextureRegion(
            const std::vector<uint8_t> &chainData,
            const std::vector<SubresourceRef> &refs,
            uint32_t mipLevels, PixelFormat format,
            uint32_t slice, uint32_t mip,
            uint32_t offX, uint32_t offY, uint32_t offZ,
            uint32_t copyW, uint32_t copyH, uint32_t copyD)
        {
            const SubresourceRef &ref = refs[static_cast<size_t>(slice) * mipLevels + mip];
            const uint32_t blockSize = PixelFormatUtil::getBlockSize(format);
            const uint32_t bytesPerBlock = PixelFormatUtil::getBytesPerBlock(format);
            const size_t xByteOffset = static_cast<size_t>(offX / blockSize) * bytesPerBlock;
            const uint32_t yRowOffset = offY / blockSize;
            const size_t rowBytes = PixelFormatUtil::getRowPitch(format, copyW);
            const uint32_t rowCount = PixelFormatUtil::getRowCount(format, copyH);
            const size_t sliceBytes = rowBytes * rowCount;

            std::vector<uint8_t> out(sliceBytes * copyD);
            for (uint32_t z = 0; z < copyD; ++z)
            {
                for (uint32_t y = 0; y < rowCount; ++y)
                {
                    const uint8_t *srcRow = chainData.data() + ref.offset
                        + static_cast<size_t>(offZ + z) * ref.tightSliceBytes
                        + static_cast<size_t>(yRowOffset + y) * ref.tightRowPitch
                        + xByteOffset;
                    uint8_t *dstRow = out.data()
                        + static_cast<size_t>(z) * sliceBytes
                        + static_cast<size_t>(y) * rowBytes;
                    std::memcpy(dstRow, srcRow, rowBytes);
                }
            }
            return out;
        }

        class ReadbackProbeCase : public IMetalProbeCase
        {
        public:
            const char *getName() const override { return "readback"; }
            double getTimeoutSeconds() const override { return 30.0; }
            bool isComplete() const override { return mStage >= 3; }

            TResult setup(RHIContext *ctx) override
            {
                resetMetalDiagnostics(ctx);
                const RHICapabilities &caps = ctx->getCapabilities();
                printf("[readback] supportsReadback=%d\n", caps.supportsReadback ? 1 : 0);
                if (!CheckCond(mChecks, caps.supportsReadback, "supportsReadback must be true on Metal"))
                {
                    return T3D_ERR_FAIL;
                }

                // 1. 线性缓冲资源：非 4 字节对齐 VB (77B)、IB (64B)、动态 CB (256B)、Private 源/目标、无 kCPURead 对照
                mVbData = BuildPatternBytes(77u, 1u);
                mVb = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                    1u, 77u, MakeOwnedBuffer(mVbData.data(), mVbData.size()),
                    MemoryType::kVRAM, Usage::kStatic, kCPURead);

                mIbData = BuildPatternBytes(64u, 2u);
                mIb = T3D_RENDER_BUFFER_MGR.loadIndexBuffer(
                    IndexType::E_IT_32BITS, 16u, MakeOwnedBuffer(mIbData.data(), mIbData.size()),
                    MemoryType::kVRAM, Usage::kStatic, kCPURead);

                mCbDataV1 = BuildPatternBytes(256u, 3u);
                mCbDataV2 = BuildPatternBytes(256u, 9u);
                mCb = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
                    "ProbeReadbackCB", 0u, MakeOwnedBuffer(mCbDataV1.data(), mCbDataV1.size()),
                    MemoryType::kVRAM, Usage::kDynamic, kCPURead | kCPUWrite);

                mPrivateSrcData = BuildPatternBytes(53u, 5u);
                mPrivateCopySrc = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                    1u, 53u, MakeOwnedBuffer(mPrivateSrcData.data(), mPrivateSrcData.size()),
                    MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                mPrivateVb = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                    1u, 53u, MakeOwnedBuffer(mPrivateSrcData.data(), mPrivateSrcData.size()),
                    MemoryType::kVRAM, Usage::kStatic, kCPURead);
                if (T3D_FAILED(replaceMetalBufferWithPrivateForTest(ctx, mPrivateVb.get(), 53u)))
                {
                    return T3D_ERR_FAIL;
                }

                mNoReadVb = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
                    1u, 32u, MakeOwnedBuffer(mIbData.data(), 32u),
                    MemoryType::kVRAM, Usage::kStatic, kCPUNone);

                if (mVb == nullptr || mIb == nullptr || mCb == nullptr
                    || mPrivateCopySrc == nullptr || mPrivateVb == nullptr || mNoReadVb == nullptr)
                {
                    fprintf(stderr, "[readback FAIL] failed to create linear buffers\n");
                    return T3D_ERR_FAIL;
                }

                // 2. 1DArray 纹理（width=37, slices=3, RGBA8）
                mTex1DData = BuildTextureChain(PixelFormat::E_PF_R8G8B8A8, 37u, 1u, 1u, 1u, 3u,
                    true, false, 11u, mTex1DRefs);
                {
                    mTex1DDesc = PixelBuffer1DDesc{};
                    mTex1DDesc.width = 37u;
                    mTex1DDesc.mipmaps = 1u;
                    mTex1DDesc.arraySize = 3u;
                    mTex1DDesc.format = PixelFormat::E_PF_R8G8B8A8;
                    mTex1DDesc.buffer = MakeOwnedBuffer(mTex1DData.data(), mTex1DData.size());
                    mTex1D = T3D_RENDER_BUFFER_MGR.loadPixelBuffer1D(
                        &mTex1DDesc, MemoryType::kVRAM, Usage::kStatic, kCPURead);
                }

                // 3. 非对齐行宽度 2D 纹理：61x37 R8_UNORM（行距 61 不是 4 字节对齐！）
                mTexR8Data = BuildTextureChain(PixelFormat::E_PF_R8_UNORM, 61u, 37u, 1u, 1u, 1u,
                    false, false, 17u, mTexR8Refs);
                {
                    mTexR8Desc = PixelBuffer2DDesc{};
                    mTexR8Desc.width = 61u;
                    mTexR8Desc.height = 37u;
                    mTexR8Desc.mipmaps = 1u;
                    mTexR8Desc.arraySize = 1u;
                    mTexR8Desc.format = PixelFormat::E_PF_R8_UNORM;
                    mTexR8Desc.buffer = MakeOwnedBuffer(mTexR8Data.data(), mTexR8Data.size());
                    mTexR8 = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(
                        &mTexR8Desc, MemoryType::kVRAM, Usage::kStatic, kCPURead);
                }

                // 4. 2D 多 mip（64x64, 5 mips, RGBA8）
                mTex2DMipData = BuildTextureChain(PixelFormat::E_PF_R8G8B8A8, 64u, 64u, 1u, 5u, 1u,
                    false, false, 23u, mTex2DMipRefs);
                {
                    mTex2DMipDesc = PixelBuffer2DDesc{};
                    mTex2DMipDesc.width = 64u;
                    mTex2DMipDesc.height = 64u;
                    mTex2DMipDesc.mipmaps = 5u;
                    mTex2DMipDesc.arraySize = 1u;
                    mTex2DMipDesc.format = PixelFormat::E_PF_R8G8B8A8;
                    mTex2DMipDesc.buffer = MakeOwnedBuffer(mTex2DMipData.data(), mTex2DMipData.size());
                    mTex2DMip = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(
                        &mTex2DMipDesc, MemoryType::kVRAM, Usage::kImmutable, kCPURead);
                }

                // 5. 2DArray（32x24, 4 slices, 3 mips, RGBA8）
                mTex2DArrayData = BuildTextureChain(PixelFormat::E_PF_R8G8B8A8, 32u, 24u, 1u, 3u, 4u,
                    false, false, 31u, mTex2DArrayRefs);
                {
                    mTex2DArrayDesc = PixelBuffer2DDesc{};
                    mTex2DArrayDesc.width = 32u;
                    mTex2DArrayDesc.height = 24u;
                    mTex2DArrayDesc.mipmaps = 3u;
                    mTex2DArrayDesc.arraySize = 4u;
                    mTex2DArrayDesc.format = PixelFormat::E_PF_R8G8B8A8;
                    mTex2DArrayDesc.buffer = MakeOwnedBuffer(mTex2DArrayData.data(), mTex2DArrayData.size());
                    mTex2DArray = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(
                        &mTex2DArrayDesc, MemoryType::kVRAM, Usage::kStatic, kCPURead);
                }

                // 6. Cubemap（32x32, 6 faces, 3 mips）与 CubeArray（16x16, 12 faces, 2 mips）
                mTexCubeData = BuildTextureChain(PixelFormat::E_PF_R8G8B8A8, 32u, 32u, 1u, 3u, 6u,
                    false, false, 41u, mTexCubeRefs);
                {
                    mTexCubeDesc = PixelBuffer2DDesc{};
                    mTexCubeDesc.width = 32u;
                    mTexCubeDesc.height = 32u;
                    mTexCubeDesc.mipmaps = 3u;
                    mTexCubeDesc.arraySize = 6u;
                    mTexCubeDesc.cubemap = true;
                    mTexCubeDesc.format = PixelFormat::E_PF_R8G8B8A8;
                    mTexCubeDesc.buffer = MakeOwnedBuffer(mTexCubeData.data(), mTexCubeData.size());
                    mTexCube = T3D_RENDER_BUFFER_MGR.loadPixelBufferCubemap(
                        &mTexCubeDesc, MemoryType::kVRAM, Usage::kStatic, kCPURead);
                }

                mTexCubeArrData = BuildTextureChain(PixelFormat::E_PF_R8G8B8A8, 16u, 16u, 1u, 2u, 12u,
                    false, false, 47u, mTexCubeArrRefs);
                {
                    mTexCubeArrDesc = PixelBuffer2DDesc{};
                    mTexCubeArrDesc.width = 16u;
                    mTexCubeArrDesc.height = 16u;
                    mTexCubeArrDesc.mipmaps = 2u;
                    mTexCubeArrDesc.arraySize = 12u;
                    mTexCubeArrDesc.cubemap = true;
                    mTexCubeArrDesc.format = PixelFormat::E_PF_R8G8B8A8;
                    mTexCubeArrDesc.buffer = MakeOwnedBuffer(mTexCubeArrData.data(), mTexCubeArrData.size());
                    mTexCubeArr = T3D_RENDER_BUFFER_MGR.loadPixelBufferCubemap(
                        &mTexCubeArrDesc, MemoryType::kVRAM, Usage::kStatic, kCPURead);
                }

                // 7. 3D 纹理（19x13x7, 2 mips, RGBA8）
                mTex3DData = BuildTextureChain(PixelFormat::E_PF_R8G8B8A8, 19u, 13u, 7u, 2u, 1u,
                    false, true, 59u, mTex3DRefs);
                {
                    mTex3DDesc = PixelBuffer3DDesc{};
                    mTex3DDesc.width = 19u;
                    mTex3DDesc.height = 13u;
                    mTex3DDesc.depth = 7u;
                    mTex3DDesc.mipmaps = 2u;
                    mTex3DDesc.format = PixelFormat::E_PF_R8G8B8A8;
                    mTex3DDesc.buffer = MakeOwnedBuffer(mTex3DData.data(), mTex3DData.size());
                    mTex3D = T3D_RENDER_BUFFER_MGR.loadPixelBuffer3D(
                        &mTex3DDesc, MemoryType::kVRAM, Usage::kStatic, kCPURead);
                }

                // 8. BC3 压缩纹理（16x16, 5 mips：16x16, 8x8, 4x4, 2x2, 1x1），覆盖块对齐子区域与末端小 mip
                mSupportsBC3 = caps.supportsFormat(PixelFormat::E_PF_BC3_UNORM, kFormatSupportTexture);
                if (mSupportsBC3)
                {
                    mTexBC3Data = BuildTextureChain(PixelFormat::E_PF_BC3_UNORM, 16u, 16u, 1u, 5u, 1u,
                        false, false, 71u, mTexBC3Refs);
                    mTexBC3Desc = PixelBuffer2DDesc{};
                    mTexBC3Desc.width = 16u;
                    mTexBC3Desc.height = 16u;
                    mTexBC3Desc.mipmaps = 5u;
                    mTexBC3Desc.arraySize = 1u;
                    mTexBC3Desc.format = PixelFormat::E_PF_BC3_UNORM;
                    mTexBC3Desc.buffer = MakeOwnedBuffer(mTexBC3Data.data(), mTexBC3Data.size());
                    mTexBC3 = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(
                        &mTexBC3Desc, MemoryType::kVRAM, Usage::kImmutable, kCPURead);
                    if (mTexBC3 == nullptr)
                    {
                        fprintf(stderr, "[readback FAIL] failed to create BC3 texture\n");
                        return T3D_ERR_FAIL;
                    }
                }

                // 9. 无 kCPURead 对照纹理 & 深度/模板对照 RT
                {
                    mNoReadTexDesc = PixelBuffer2DDesc{};
                    mNoReadTexDesc.width = 16u;
                    mNoReadTexDesc.height = 16u;
                    mNoReadTexDesc.mipmaps = 1u;
                    mNoReadTexDesc.arraySize = 1u;
                    mNoReadTexDesc.format = PixelFormat::E_PF_R8G8B8A8;
                    mNoReadTexDesc.buffer = MakeOwnedBuffer(mTex2DMipData.data(), 16u * 16u * 4u);
                    mNoReadTex = T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(
                        &mNoReadTexDesc, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
                }

                // 10. 离屏颜色 RT（同 RT 清两次快照测试）、MSAA 4x 颜色 RT、D24S8 深度 RT
                mColorRT = T3D_TEXTURE_MGR.createRenderTexture(
                    "ProbeReadbackColorRT", 32u, 24u, PixelFormat::E_PF_R8G8B8A8, 1u, 1u, 0u, false, kCPURead);
                mColorTarget = RenderTarget::create(mColorRT);

                mMsaaRT = T3D_TEXTURE_MGR.createRenderTexture(
                    "ProbeReadbackMsaaRT", 32u, 24u, PixelFormat::E_PF_R8G8B8A8, 1u, 4u, 0u, false, kCPURead);
                mMsaaTarget = RenderTarget::create(mMsaaRT);

                mDepthRT = T3D_TEXTURE_MGR.createRenderTexture(
                    "ProbeReadbackDepthRT", 32u, 24u, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1u, 1u, 0u, false, kCPURead);

                if (mTex1D == nullptr || mTexR8 == nullptr || mTex2DMip == nullptr
                    || mTex2DArray == nullptr || mTexCube == nullptr || mTexCubeArr == nullptr
                    || mTex3D == nullptr || mNoReadTex == nullptr
                    || mColorRT == nullptr || mMsaaRT == nullptr || mDepthRT == nullptr)
                {
                    fprintf(stderr, "[readback FAIL] failed to create texture / RT resources\n");
                    return T3D_ERR_FAIL;
                }

                return T3D_OK;
            }

            TResult record(RHIContext *ctx) override
            {
                if (mStage == 0)
                {
                    return recordFrame1(ctx);
                }
                if (mStage == 1)
                {
                    return recordFrame2(ctx);
                }
                if (mStage == 2)
                {
                    return recordFrame3(ctx);
                }
                return T3D_OK;
            }

            TResult verify(RHIContext *ctx) override
            {
                TResult ret = T3D_OK;
                if (mStage == 0)
                {
                    ret = verifyFrame1(ctx);
                }
                else if (mStage == 1)
                {
                    ret = verifyFrame2(ctx);
                }
                else if (mStage == 2)
                {
                    ret = verifyFrame3(ctx);
                }

                ++mStage;
                return (mChecks.failedChecks == 0) ? ret : T3D_ERR_FAIL;
            }

            void cleanup() override
            {
                mColorTarget = nullptr;
                mMsaaTarget = nullptr;
                mColorRT = nullptr;
                mMsaaRT = nullptr;
                mDepthRT = nullptr;
                mTex1D = nullptr;
                mTexR8 = nullptr;
                mTex2DMip = nullptr;
                mTex2DArray = nullptr;
                mTexCube = nullptr;
                mTexCubeArr = nullptr;
                mTex3D = nullptr;
                mTexBC3 = nullptr;
                mNoReadTex = nullptr;
                mVb = nullptr;
                mIb = nullptr;
                mCb = nullptr;
                mPrivateCopySrc = nullptr;
                mPrivateVb = nullptr;
                mNoReadVb = nullptr;
            }

        private:
            // =================================================================
            // Frame 1：全套线性缓冲 + 全维度纹理 + BC3 + 帧内负例 + 提前消费负例
            // =================================================================
            TResult recordFrame1(RHIContext *ctx)
            {
                // Private buffer 用 GPU copyBuffer 写入有效内容（验证纯 GPU 路径，且 4 字节对齐）
                // 先拷前 52 字节（4 字节对齐），再验证非对齐读回
                CheckCond(mChecks,
                    ctx->copyBuffer(mPrivateCopySrc.get(), mPrivateVb.get(), 0, 52, 0) == T3D_OK,
                    "copyBuffer into Private VB must succeed");

                // 1. 线性缓冲正例
                mH_VbFull = ctx->map(mVb.get(), 0, 0);
                mH_VbSlice = ctx->map(mVb.get(), 5, 29);
                mH_VbTail = ctx->map(mVb.get(), 51, 0);
                mH_IbSlice = ctx->map(mIb.get(), 8, 24);
                mH_IbTail = ctx->map(mIb.get(), 40, 0);
                mH_PrivVb = ctx->map(mPrivateVb.get(), 3, 27);

                // 动态 CB：先读 V1，紧接着 discard 写入 V2，再读 V2（验证物理基址与版本隔离）
                mH_CbV1 = ctx->map(mCb.get(), 16, 48);
                {
                    Buffer v2Buf {};
                    v2Buf.Data = mCbDataV2.data();
                    v2Buf.DataSize = mCbDataV2.size();
                    CheckCond(mChecks,
                        ctx->writeBuffer(mCb.get(), v2Buf, true, 0) == T3D_OK,
                        "writeBuffer(discard) on dynamic CB must succeed");
                }
                mH_CbV2 = ctx->map(mCb.get(), 128, 0);

                CheckCond(mChecks, mH_VbFull.isValid(), "VB full map valid");
                CheckCond(mChecks, mH_VbSlice.isValid(), "VB unaligned slice map valid");
                CheckCond(mChecks, mH_VbTail.isValid(), "VB tail map valid");
                CheckCond(mChecks, mH_IbSlice.isValid(), "IB slice map valid");
                CheckCond(mChecks, mH_IbTail.isValid(), "IB tail map valid");
                CheckCond(mChecks, mH_PrivVb.isValid(), "Private VB unaligned map valid");
                CheckCond(mChecks, mH_CbV1.isValid(), "Dynamic CB V1 map valid");
                CheckCond(mChecks, mH_CbV2.isValid(), "Dynamic CB V2 map valid");

                // 2. 1DArray / 非对齐行 R8 / 2D 多 mip / 2DArray / Cube / CubeArray / 3D
                {
                    ReadbackRegion r {};
                    r.mipLevel = 0;
                    r.arraySlice = 2;
                    r.offset = Vector3(7.0f, 0.0f, 0.0f);
                    r.size = Vector3(19.0f, 0.0f, 0.0f);
                    mH_Tex1D = ctx->map(mTex1D.get(), r);
                    CheckCond(mChecks, mH_Tex1D.isValid(), "1DArray slice=2 subrange map valid");
                }
                {
                    ReadbackRegion r {};
                    mH_TexR8Full = ctx->map(mTexR8.get(), r);
                    r.offset = Vector3(9.0f, 5.0f, 0.0f);
                    r.size = Vector3(23.0f, 17.0f, 0.0f);
                    mH_TexR8Sub = ctx->map(mTexR8.get(), r);
                    CheckCond(mChecks, mH_TexR8Full.isValid(), "61x37 R8 full map valid");
                    CheckCond(mChecks, mH_TexR8Sub.isValid(), "61x37 R8 sub-region map valid");
                }
                {
                    ReadbackRegion r {};
                    r.mipLevel = 1;
                    r.offset = Vector3(5.0f, 7.0f, 0.0f);
                    r.size = Vector3(13.0f, 11.0f, 0.0f);
                    mH_Tex2DMip1Sub = ctx->map(mTex2DMip.get(), r);
                    ReadbackRegion r3 {};
                    r3.mipLevel = 3;
                    mH_Tex2DMip3Full = ctx->map(mTex2DMip.get(), r3);
                    CheckCond(mChecks, mH_Tex2DMip1Sub.isValid(), "2D mip1 sub-region map valid");
                    CheckCond(mChecks, mH_Tex2DMip3Full.isValid(), "2D mip3 full map valid");
                }
                {
                    ReadbackRegion r {};
                    r.mipLevel = 1;
                    r.arraySlice = 2;
                    r.offset = Vector3(3.0f, 2.0f, 0.0f);
                    r.size = Vector3(9.0f, 7.0f, 0.0f);
                    mH_Tex2DArray = ctx->map(mTex2DArray.get(), r);
                    CheckCond(mChecks, mH_Tex2DArray.isValid(), "2DArray slice=2 mip=1 sub map valid");
                }
                {
                    ReadbackRegion r {};
                    r.mipLevel = 1;
                    r.arraySlice = 5; // -Z face
                    r.offset = Vector3(2.0f, 3.0f, 0.0f);
                    r.size = Vector3(10.0f, 9.0f, 0.0f);
                    mH_TexCubeFace5 = ctx->map(mTexCube.get(), r);
                    CheckCond(mChecks, mH_TexCubeFace5.isValid(), "Cube face=5 mip=1 sub map valid");
                }
                {
                    ReadbackRegion r {};
                    r.mipLevel = 1;
                    r.arraySlice = 1u * 6u + 4u; // cube 1, +Z face
                    mH_TexCubeArr = ctx->map(mTexCubeArr.get(), r);
                    CheckCond(mChecks, mH_TexCubeArr.isValid(), "CubeArray cube=1 face=4 mip=1 map valid");
                }
                {
                    ReadbackRegion r {};
                    r.mipLevel = 0;
                    r.arraySlice = 0;
                    r.offset = Vector3(3.0f, 2.0f, 1.0f);
                    r.size = Vector3(11.0f, 7.0f, 4.0f);
                    mH_Tex3DMultiZ = ctx->map(mTex3D.get(), r);
                    CheckCond(mChecks, mH_Tex3DMultiZ.isValid(), "3D multi-Z slice sub map valid");
                }

                // 3. BC3 压缩格式（整层 + 块对齐子区域 + 2x2 末端小 mip + 1x1 末端小 mip）
                if (mSupportsBC3)
                {
                    ReadbackRegion rFull {};
                    mH_BC3Full = ctx->map(mTexBC3.get(), rFull);

                    ReadbackRegion rSub {};
                    rSub.offset = Vector3(4.0f, 4.0f, 0.0f);
                    rSub.size = Vector3(8.0f, 8.0f, 0.0f);
                    mH_BC3Sub = ctx->map(mTexBC3.get(), rSub);

                    ReadbackRegion rSmall2 {};
                    rSmall2.mipLevel = 3; // 2x2
                    mH_BC3Mip3 = ctx->map(mTexBC3.get(), rSmall2);

                    ReadbackRegion rSmall1 {};
                    rSmall1.mipLevel = 4; // 1x1
                    mH_BC3Mip4 = ctx->map(mTexBC3.get(), rSmall1);

                    CheckCond(mChecks, mH_BC3Full.isValid(), "BC3 mip0 full map valid");
                    CheckCond(mChecks, mH_BC3Sub.isValid(), "BC3 mip0 block-aligned sub map valid");
                    CheckCond(mChecks, mH_BC3Mip3.isValid(), "BC3 mip3 (2x2) tail mip map valid");
                    CheckCond(mChecks, mH_BC3Mip4.isValid(), "BC3 mip4 (1x1) tail mip map valid");
                }

                // 4. 负例：无权限、越界、非法坐标、深度模板、BC 非对齐
                CheckCond(mChecks, !ctx->map(nullptr, 0, 4).isValid(), "neg: null buffer rejected");
                CheckCond(mChecks, !ctx->map(mNoReadVb.get(), 0, 0).isValid(), "neg: buffer without kCPURead rejected");
                CheckCond(mChecks, !ctx->map(mTexR8.get(), 0, 4).isValid(), "neg: texture via buffer map rejected");
                CheckCond(mChecks, !ctx->map(mVb.get(), 77, 0).isValid(), "neg: buffer offset == length rejected");
                CheckCond(mChecks, !ctx->map(mVb.get(), 78, 0).isValid(), "neg: buffer offset > length rejected");
                CheckCond(mChecks, !ctx->map(mVb.get(), 70, 8).isValid(), "neg: buffer offset+size > length rejected");

                {
                    ReadbackRegion r {};
                    CheckCond(mChecks, !ctx->map(nullptr, r).isValid(), "neg: null texture rejected");
                    CheckCond(mChecks, !ctx->map(mNoReadTex.get(), r).isValid(), "neg: texture without kCPURead rejected");
                    CheckCond(mChecks, !ctx->map(mVb.get(), r).isValid(), "neg: linear buffer via texture map rejected");
                    CheckCond(mChecks, !ctx->map(mDepthRT->getPixelBuffer(), r).isValid(),
                        "neg: depth/stencil D24S8 texture rejected");

                    ReadbackRegion rBadMip {};
                    rBadMip.mipLevel = 5;
                    CheckCond(mChecks, !ctx->map(mTex2DMip.get(), rBadMip).isValid(), "neg: mipLevel out of bounds rejected");

                    ReadbackRegion rBadSlice {};
                    rBadSlice.arraySlice = 4;
                    CheckCond(mChecks, !ctx->map(mTex2DArray.get(), rBadSlice).isValid(), "neg: arraySlice out of bounds rejected");

                    ReadbackRegion rBad3DSlice {};
                    rBad3DSlice.arraySlice = 1;
                    CheckCond(mChecks, !ctx->map(mTex3D.get(), rBad3DSlice).isValid(), "neg: 3D non-zero arraySlice rejected");

                    ReadbackRegion rNaN {};
                    rNaN.offset = Vector3(std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f);
                    CheckCond(mChecks, !ctx->map(mTexR8.get(), rNaN).isValid(), "neg: NaN offset rejected");

                    ReadbackRegion rNeg {};
                    rNeg.offset = Vector3(-1.0f, 0.0f, 0.0f);
                    CheckCond(mChecks, !ctx->map(mTexR8.get(), rNeg).isValid(), "neg: negative offset rejected");

                    ReadbackRegion rFrac {};
                    rFrac.size = Vector3(4.5f, 4.0f, 0.0f);
                    CheckCond(mChecks, !ctx->map(mTexR8.get(), rFrac).isValid(), "neg: non-integer size rejected");

                    ReadbackRegion r1DBadAxis {};
                    r1DBadAxis.offset = Vector3(0.0f, 1.0f, 0.0f);
                    CheckCond(mChecks, !ctx->map(mTex1D.get(), r1DBadAxis).isValid(), "neg: 1D unused Y offset rejected");

                    ReadbackRegion r2DBadAxis {};
                    r2DBadAxis.size = Vector3(4.0f, 4.0f, 2.0f);
                    CheckCond(mChecks, !ctx->map(mTexR8.get(), r2DBadAxis).isValid(), "neg: 2D unused Z size rejected");

                    ReadbackRegion rOob {};
                    rOob.offset = Vector3(50.0f, 0.0f, 0.0f);
                    rOob.size = Vector3(12.0f, 4.0f, 0.0f);
                    CheckCond(mChecks, !ctx->map(mTexR8.get(), rOob).isValid(), "neg: texture region out of bounds rejected");

                    if (mSupportsBC3)
                    {
                        ReadbackRegion rBadBC {};
                        rBadBC.offset = Vector3(2.0f, 0.0f, 0.0f);
                        rBadBC.size = Vector3(4.0f, 4.0f, 0.0f);
                        CheckCond(mChecks, !ctx->map(mTexBC3.get(), rBadBC).isValid(),
                            "neg: BC3 unaligned offset rejected");

                        ReadbackRegion rBadBCSize {};
                        rBadBCSize.offset = Vector3(0.0f, 0.0f, 0.0f);
                        rBadBCSize.size = Vector3(6.0f, 4.0f, 0.0f);
                        CheckCond(mChecks, !ctx->map(mTexBC3.get(), rBadBCSize).isValid(),
                            "neg: BC3 unaligned non-edge size rejected");
                    }
                }

                // 5. 提前消费负例：帧内 endRender 之前 unmap 必须返回 T3D_ERR_FAIL、清空 dst 且不阻塞/不拆帧
                mH_EarlyConsume = ctx->map(mVb.get(), 0, 16);
                CheckCond(mChecks, mH_EarlyConsume.isValid(), "early-consume test handle valid");
                {
                    Buffer prefilled = MakePrefilledSentinelBuffer();
                    const TResult earlyRet = ctx->unmap(mH_EarlyConsume, prefilled);
                    CheckCond(mChecks, earlyRet == T3D_ERR_FAIL,
                        "neg: unmap before endRender must return T3D_ERR_FAIL");
                    CheckBufferCleared(mChecks, prefilled,
                        "neg: early unmap failure must clear dst");
                }

                // 6. 故障注入：staging 分配失败与 Blit encoder 失败均撤销票据且不破坏帧
                {
                    MetalFaultInjectionConfig fi {};
                    fi.failReadbackStagingAllocation = true;
                    setMetalFaultInjection(ctx, fi);
                    CheckCond(mChecks, !ctx->map(mVb.get(), 0, 16).isValid(),
                        "fault: staging allocation failure returns invalid handle");

                    MetalFaultInjectionConfig fi2 {};
                    fi2.failReadbackBlitEncoder = true;
                    setMetalFaultInjection(ctx, fi2);
                    CheckCond(mChecks, !ctx->map(mVb.get(), 0, 16).isValid(),
                        "fault: blit encoder failure revokes ticket and returns invalid handle");
                }

                return T3D_OK;
            }

            TResult verifyFrame1(RHIContext *ctx)
            {
                // 帧外 map 必须被拒绝
                CheckCond(mChecks, !ctx->map(mVb.get(), 0, 8).isValid(),
                    "neg: out-of-frame buffer map rejected");
                {
                    ReadbackRegion r {};
                    CheckCond(mChecks, !ctx->map(mTexR8.get(), r).isValid(),
                        "neg: out-of-frame texture map rejected");
                }

                // 提前消费过的票据在帧后也必须已失效
                {
                    Buffer dst = MakePrefilledSentinelBuffer();
                    CheckCond(mChecks, ctx->unmap(mH_EarlyConsume, dst) == T3D_ERR_INVALID_PARAM,
                        "neg: previously early-consumed handle must return T3D_ERR_INVALID_PARAM");
                    CheckBufferCleared(mChecks, dst, "neg: expired handle unmap must clear dst");
                }

                auto consumeAndCheck = [&](ReadbackHandle h, const uint8_t *exp, size_t expLen, const char *label) {
                    Buffer dst;
                    const TResult ret = ctx->unmap(h, dst);
                    if (CheckCond(mChecks, ret == T3D_OK, label))
                    {
                        CheckBytesExact(mChecks, dst, exp, expLen, label);
                    }
                    dst.release();
                };

                consumeAndCheck(mH_VbFull, mVbData.data(), mVbData.size(), "VB full (77B unaligned)");
                consumeAndCheck(mH_VbSlice, mVbData.data() + 5, 29, "VB unaligned slice [5..34)");
                consumeAndCheck(mH_VbTail, mVbData.data() + 51, 26, "VB unaligned tail [51..77)");
                consumeAndCheck(mH_IbSlice, mIbData.data() + 8, 24, "IB slice [8..32)");
                consumeAndCheck(mH_IbTail, mIbData.data() + 40, 24, "IB tail [40..64)");
                consumeAndCheck(mH_PrivVb, mPrivateSrcData.data() + 3, 27, "Private VB unaligned [3..30)");
                consumeAndCheck(mH_CbV1, mCbDataV1.data() + 16, 48, "Dynamic CB V1 [16..64)");
                consumeAndCheck(mH_CbV2, mCbDataV2.data() + 128, 128, "Dynamic CB V2 tail [128..256)");

                // 重复消费检查 + 清空非空 dst
                {
                    Buffer dst = MakePrefilledSentinelBuffer();
                    CheckCond(mChecks, ctx->unmap(mH_VbFull, dst) == T3D_ERR_INVALID_PARAM,
                        "neg: duplicate unmap must return T3D_ERR_INVALID_PARAM");
                    CheckBufferCleared(mChecks, dst, "neg: duplicate unmap must clear dst");
                }
                {
                    Buffer dst = MakePrefilledSentinelBuffer();
                    CheckCond(mChecks, ctx->unmap(ReadbackHandle::invalid(), dst) == T3D_ERR_INVALID_PARAM,
                        "neg: invalid handle unmap must return T3D_ERR_INVALID_PARAM");
                    CheckBufferCleared(mChecks, dst, "neg: invalid handle unmap must clear dst");
                }

                // 保存已消费的旧句柄，留到 Frame 3 槽复用后再次验证过期代次拦截
                mExpiredHandleFromFrame1 = mH_VbFull;

                // 校验全维度纹理读回
                {
                    auto exp = ExtractExpectedTextureRegion(mTex1DData, mTex1DRefs, 1u,
                        PixelFormat::E_PF_R8G8B8A8, 2u, 0u, 7u, 0u, 0u, 19u, 1u, 1u);
                    consumeAndCheck(mH_Tex1D, exp.data(), exp.size(), "1DArray slice=2 [7,+19)");
                }
                {
                    auto exp = ExtractExpectedTextureRegion(mTexR8Data, mTexR8Refs, 1u,
                        PixelFormat::E_PF_R8_UNORM, 0u, 0u, 0u, 0u, 0u, 61u, 37u, 1u);
                    consumeAndCheck(mH_TexR8Full, exp.data(), exp.size(), "2D 61x37 R8_UNORM full (unaligned row)");
                }
                {
                    auto exp = ExtractExpectedTextureRegion(mTexR8Data, mTexR8Refs, 1u,
                        PixelFormat::E_PF_R8_UNORM, 0u, 0u, 9u, 5u, 0u, 23u, 17u, 1u);
                    consumeAndCheck(mH_TexR8Sub, exp.data(), exp.size(), "2D 61x37 R8_UNORM sub (9,5)+23x17");
                }
                {
                    auto exp = ExtractExpectedTextureRegion(mTex2DMipData, mTex2DMipRefs, 5u,
                        PixelFormat::E_PF_R8G8B8A8, 0u, 1u, 5u, 7u, 0u, 13u, 11u, 1u);
                    consumeAndCheck(mH_Tex2DMip1Sub, exp.data(), exp.size(), "2D mip=1 sub (5,7)+13x11");
                }
                {
                    auto exp = ExtractExpectedTextureRegion(mTex2DMipData, mTex2DMipRefs, 5u,
                        PixelFormat::E_PF_R8G8B8A8, 0u, 3u, 0u, 0u, 0u, 8u, 8u, 1u);
                    consumeAndCheck(mH_Tex2DMip3Full, exp.data(), exp.size(), "2D mip=3 full 8x8");
                }
                {
                    auto exp = ExtractExpectedTextureRegion(mTex2DArrayData, mTex2DArrayRefs, 3u,
                        PixelFormat::E_PF_R8G8B8A8, 2u, 1u, 3u, 2u, 0u, 9u, 7u, 1u);
                    consumeAndCheck(mH_Tex2DArray, exp.data(), exp.size(), "2DArray slice=2 mip=1 sub");
                }
                {
                    auto exp = ExtractExpectedTextureRegion(mTexCubeData, mTexCubeRefs, 3u,
                        PixelFormat::E_PF_R8G8B8A8, 5u, 1u, 2u, 3u, 0u, 10u, 9u, 1u);
                    consumeAndCheck(mH_TexCubeFace5, exp.data(), exp.size(), "Cube face=5 mip=1 sub");
                }
                {
                    auto exp = ExtractExpectedTextureRegion(mTexCubeArrData, mTexCubeArrRefs, 2u,
                        PixelFormat::E_PF_R8G8B8A8, 10u, 1u, 0u, 0u, 0u, 8u, 8u, 1u);
                    consumeAndCheck(mH_TexCubeArr, exp.data(), exp.size(), "CubeArray cube=1 face=4 mip=1");
                }
                {
                    auto exp = ExtractExpectedTextureRegion(mTex3DData, mTex3DRefs, 2u,
                        PixelFormat::E_PF_R8G8B8A8, 0u, 0u, 3u, 2u, 1u, 11u, 7u, 4u);
                    consumeAndCheck(mH_Tex3DMultiZ, exp.data(), exp.size(), "3D mip=0 multi-Z (3,2,1)+11x7x4");
                }

                if (mSupportsBC3)
                {
                    auto expFull = ExtractExpectedTextureRegion(mTexBC3Data, mTexBC3Refs, 5u,
                        PixelFormat::E_PF_BC3_UNORM, 0u, 0u, 0u, 0u, 0u, 16u, 16u, 1u);
                    consumeAndCheck(mH_BC3Full, expFull.data(), expFull.size(), "BC3 mip=0 full 16x16");

                    auto expSub = ExtractExpectedTextureRegion(mTexBC3Data, mTexBC3Refs, 5u,
                        PixelFormat::E_PF_BC3_UNORM, 0u, 0u, 4u, 4u, 0u, 8u, 8u, 1u);
                    consumeAndCheck(mH_BC3Sub, expSub.data(), expSub.size(), "BC3 mip=0 sub (4,4)+8x8");

                    auto expM3 = ExtractExpectedTextureRegion(mTexBC3Data, mTexBC3Refs, 5u,
                        PixelFormat::E_PF_BC3_UNORM, 0u, 3u, 0u, 0u, 0u, 2u, 2u, 1u);
                    consumeAndCheck(mH_BC3Mip3, expM3.data(), expM3.size(), "BC3 mip=3 tail 2x2");

                    auto expM4 = ExtractExpectedTextureRegion(mTexBC3Data, mTexBC3Refs, 5u,
                        PixelFormat::E_PF_BC3_UNORM, 0u, 4u, 0u, 0u, 0u, 1u, 1u, 1u);
                    consumeAndCheck(mH_BC3Mip4, expM4.data(), expM4.size(), "BC3 mip=4 tail 1x1");
                }

                return T3D_OK;
            }

            // =================================================================
            // Frame 2：同一 RT 清两次各录一次逆序消费 + MSAA Resolve 读回（硬件 + fallback 两条路径）
            // =================================================================
            TResult recordFrame2(RHIContext *ctx)
            {
                // 同一 RT 清两次，每次清完直接 map（验证先落实 pending clear 再 Blit 快照）
                CheckCond(mChecks, ctx->setRenderTarget(mColorTarget.get()) == T3D_OK,
                    "F2 setRenderTarget(colorTarget)");
                CheckCond(mChecks, ctx->clearColor(ColorRGBA(0.8f, 0.2f, 0.1f, 1.0f)) == T3D_OK,
                    "F2 clearColor #1 (reddish)");
                ReadbackRegion full {};
                mH_RtSnap1 = ctx->map(mColorRT->getPixelBuffer(), full);
                CheckCond(mChecks, mH_RtSnap1.isValid(), "F2 RT snapshot #1 map valid");

                CheckCond(mChecks, ctx->clearColor(ColorRGBA(0.1f, 0.6f, 0.9f, 1.0f)) == T3D_OK,
                    "F2 clearColor #2 (bluish)");
                mH_RtSnap2 = ctx->map(mColorRT->getPixelBuffer(), full);
                CheckCond(mChecks, mH_RtSnap2.isValid(), "F2 RT snapshot #2 map valid");

                // MSAA 4x RT：路径 1（默认硬件 StoreAndMultisampleResolve）
                CheckCond(mChecks, ctx->setRenderTarget(mMsaaTarget.get()) == T3D_OK,
                    "F2 setRenderTarget(msaaTarget)");
                CheckCond(mChecks, ctx->clearColor(ColorRGBA(0.25f, 0.75f, 0.50f, 1.0f)) == T3D_OK,
                    "F2 clearColor MSAA #1");
                mH_MsaaHw = ctx->map(mMsaaRT->getPixelBuffer(), full);
                CheckCond(mChecks, mH_MsaaHw.isValid(), "F2 MSAA HW resolve map valid");

                // MSAA 4x RT：路径 2（关闭 StoreAndResolve，强迫 map 调 ensureResolveUpToDate）
                {
                    MetalFaultInjectionConfig fi {};
                    fi.forceDisableStoreAndResolve = true;
                    setMetalFaultInjection(ctx, fi);
                }
                CheckCond(mChecks, ctx->clearColor(ColorRGBA(0.60f, 0.30f, 0.85f, 1.0f)) == T3D_OK,
                    "F2 clearColor MSAA #2 (fallback resolve)");
                mH_MsaaFallback = ctx->map(mMsaaRT->getPixelBuffer(), full);
                CheckCond(mChecks, mH_MsaaFallback.isValid(), "F2 MSAA fallback resolve map valid");
                {
                    MetalFaultInjectionConfig resetFi {};
                    setMetalFaultInjection(ctx, resetFi);
                }

                // 注入一次输出分配失败与一次模拟 GPU 错误，留到 verifyFrame2 验证清理与 dst 清空
                mH_AllocFail = ctx->map(mVb.get(), 0, 16);
                CheckCond(mChecks, mH_AllocFail.isValid(), "F2 alloc-fail test handle valid");
                {
                    MetalFaultInjectionConfig fi {};
                    fi.simulateReadbackGpuError = true;
                    setMetalFaultInjection(ctx, fi);
                    mH_SimGpuErr = ctx->map(mVb.get(), 0, 16);
                    CheckCond(mChecks, mH_SimGpuErr.isValid(), "F2 sim-gpu-err test handle valid");
                }

                ctx->reset();
                return T3D_OK;
            }

            TResult verifyFrame2(RHIContext *ctx)
            {
                // 逆序消费：先 snap2，再 snap1！
                {
                    Buffer b2;
                    CheckCond(mChecks, ctx->unmap(mH_RtSnap2, b2) == T3D_OK, "F2 unmap RT snap #2 (reverse order)");
                    CheckSolidRGBA8(mChecks, b2, 32u, 24u, 26u, 153u, 230u, 255u, 2, "F2 RT snap #2 bluish");
                    b2.release();

                    Buffer b1;
                    CheckCond(mChecks, ctx->unmap(mH_RtSnap1, b1) == T3D_OK, "F2 unmap RT snap #1 (reverse order)");
                    CheckSolidRGBA8(mChecks, b1, 32u, 24u, 204u, 51u, 26u, 255u, 2, "F2 RT snap #1 reddish");
                    b1.release();
                }

                // 验证两次 MSAA Resolve 读回
                {
                    Buffer bHw;
                    CheckCond(mChecks, ctx->unmap(mH_MsaaHw, bHw) == T3D_OK, "F2 unmap MSAA HW resolve");
                    CheckSolidRGBA8(mChecks, bHw, 32u, 24u, 64u, 191u, 128u, 255u, 2, "F2 MSAA HW resolve pixels");
                    bHw.release();

                    Buffer bFb;
                    CheckCond(mChecks, ctx->unmap(mH_MsaaFallback, bFb) == T3D_OK, "F2 unmap MSAA fallback resolve");
                    CheckSolidRGBA8(mChecks, bFb, 32u, 24u, 153u, 77u, 217u, 255u, 2, "F2 MSAA fallback resolve pixels");
                    bFb.release();
                }

                // 验证输出分配失败与模拟 GPU 错误均返回失败且清空非空 dst
                {
                    MetalFaultInjectionConfig fi {};
                    fi.failReadbackOutputAllocation = true;
                    setMetalFaultInjection(ctx, fi);
                    Buffer dst = MakePrefilledSentinelBuffer();
                    CheckCond(mChecks, T3D_FAILED(ctx->unmap(mH_AllocFail, dst)),
                        "fault: output allocation failure must return error");
                    CheckBufferCleared(mChecks, dst, "fault: output allocation failure must clear dst");
                }
                {
                    Buffer dst = MakePrefilledSentinelBuffer();
                    CheckCond(mChecks, T3D_FAILED(ctx->unmap(mH_SimGpuErr, dst)),
                        "fault: simulated GPU error must return error");
                    CheckBufferCleared(mChecks, dst, "fault: simulated GPU error must clear dst");
                }

                // 等待上一帧回调跑完以便 staging 归池，为 Frame 3 验证池复用做好准备
                waitForMetalFramesIdle(ctx, 5000);
                return T3D_OK;
            }

            // =================================================================
            // Frame 3：跨帧复用槽、Staging 池复用命中、过期世代句柄拦截与最终诊断核查
            // =================================================================
            TResult recordFrame3(RHIContext *ctx)
            {
                mH_ReuseVb = ctx->map(mVb.get(), 11, 33);
                ReadbackRegion r {};
                mH_ReuseTex = ctx->map(mTexR8.get(), r);
                // 故意留一张不消费的票据到 ~MetalContext()，验证析构阶段安全废弃与零泄漏
                mH_UnconsumedAtShutdown = ctx->map(mVb.get(), 0, 12);
                CheckCond(mChecks, mH_ReuseVb.isValid(), "F3 reused-slot VB map valid");
                CheckCond(mChecks, mH_ReuseTex.isValid(), "F3 reused-slot Tex map valid");
                CheckCond(mChecks, mH_UnconsumedAtShutdown.isValid(), "F3 unconsumed-at-shutdown map valid");
                return T3D_OK;
            }

            TResult verifyFrame3(RHIContext *ctx)
            {
                // 旧帧票据即使下标被新帧复用，也必须因 generation 不匹配被拒绝
                {
                    Buffer dst = MakePrefilledSentinelBuffer();
                    CheckCond(mChecks, ctx->unmap(mExpiredHandleFromFrame1, dst) == T3D_ERR_INVALID_PARAM,
                        "F3 expired handle from Frame 1 must be rejected after slot reuse");
                    CheckBufferCleared(mChecks, dst, "F3 expired handle rejection must clear dst");
                }

                {
                    Buffer dst;
                    CheckCond(mChecks, ctx->unmap(mH_ReuseVb, dst) == T3D_OK, "F3 unmap reused-slot VB");
                    CheckBytesExact(mChecks, dst, mVbData.data() + 11, 33, "F3 reused-slot VB [11..44)");
                    dst.release();
                }
                {
                    Buffer dst;
                    CheckCond(mChecks, ctx->unmap(mH_ReuseTex, dst) == T3D_OK, "F3 unmap reused-slot Tex");
                    auto exp = ExtractExpectedTextureRegion(mTexR8Data, mTexR8Refs, 1u,
                        PixelFormat::E_PF_R8_UNORM, 0u, 0u, 0u, 0u, 0u, 61u, 37u, 1u);
                    CheckBytesExact(mChecks, dst, exp.data(), exp.size(), "F3 reused-slot R8 texture");
                    dst.release();
                }

                waitForMetalFramesIdle(ctx, 5000);
                const MetalDiagnostics diag = getMetalDiagnostics(ctx);
                printf("[readback] summary: checks=%u failed=%u verifiedBytes=%llu\n",
                    mChecks.totalChecks, mChecks.failedChecks,
                    static_cast<unsigned long long>(mChecks.totalVerifiedBytes));
                printf("[readback] diag: bufCalls=%llu texCalls=%llu unmapCalls=%llu rejected=%llu "
                       "poolHits=%llu poolMisses=%llu poolBytes=%llu slotReuses=%llu msaaResolves=%llu "
                       "fallbackResolves=%llu gpuErrCallbacks=%llu\n",
                    static_cast<unsigned long long>(diag.readbackBufferCalls),
                    static_cast<unsigned long long>(diag.readbackTextureCalls),
                    static_cast<unsigned long long>(diag.readbackUnmapCalls),
                    static_cast<unsigned long long>(diag.readbackRejectedCalls),
                    static_cast<unsigned long long>(diag.readbackStagingPoolHits),
                    static_cast<unsigned long long>(diag.readbackStagingPoolMisses),
                    static_cast<unsigned long long>(diag.readbackStagingPoolBytes),
                    static_cast<unsigned long long>(diag.readbackSlotReuses),
                    static_cast<unsigned long long>(diag.readbackMsaaResolves),
                    static_cast<unsigned long long>(diag.fallbackResolves),
                    static_cast<unsigned long long>(diag.completedErrorCallbacks));

                CheckCond(mChecks, diag.readbackBufferCalls >= 10u, "diag: readbackBufferCalls >= 10");
                CheckCond(mChecks, diag.readbackTextureCalls >= 13u, "diag: readbackTextureCalls >= 13");
                CheckCond(mChecks, diag.readbackUnmapCalls >= 20u, "diag: readbackUnmapCalls >= 20");
                CheckCond(mChecks, diag.readbackRejectedCalls >= 20u, "diag: readbackRejectedCalls >= 20");
                CheckCond(mChecks, diag.readbackSlotReuses > 0u, "diag: readbackSlotReuses > 0 (cross-frame slot reuse)");
                CheckCond(mChecks, diag.readbackStagingPoolHits > 0u, "diag: readbackStagingPoolHits > 0 (staging pool reuse)");
                CheckCond(mChecks, diag.readbackMsaaResolves >= 2u, "diag: readbackMsaaResolves >= 2");
                CheckCond(mChecks, diag.fallbackResolves >= 1u, "diag: fallbackResolves >= 1");
                CheckCond(mChecks, diag.completedErrorCallbacks == 0u, "diag: zero GPU command buffer errors");
                CheckCond(mChecks, !ctx->isDeviceLost(), "diag: context must not be device-lost");
                return (mChecks.failedChecks == 0u) ? T3D_OK : T3D_ERR_FAIL;
            }

            CheckCounter            mChecks {};
            uint32_t                mStage {0};
            bool                    mSupportsBC3 {false};

            std::vector<uint8_t>    mVbData;
            std::vector<uint8_t>    mIbData;
            std::vector<uint8_t>    mCbDataV1;
            std::vector<uint8_t>    mCbDataV2;
            std::vector<uint8_t>    mPrivateSrcData;
            VertexBufferPtr         mVb;
            IndexBufferPtr          mIb;
            ConstantBufferPtr       mCb;
            VertexBufferPtr         mPrivateCopySrc;
            VertexBufferPtr         mPrivateVb;
            VertexBufferPtr         mNoReadVb;

            std::vector<uint8_t>        mTex1DData;
            std::vector<SubresourceRef> mTex1DRefs;
            PixelBuffer1DDesc           mTex1DDesc {};
            PixelBuffer1DPtr            mTex1D;

            std::vector<uint8_t>        mTexR8Data;
            std::vector<SubresourceRef> mTexR8Refs;
            PixelBuffer2DDesc           mTexR8Desc {};
            PixelBuffer2DPtr            mTexR8;

            std::vector<uint8_t>        mTex2DMipData;
            std::vector<SubresourceRef> mTex2DMipRefs;
            PixelBuffer2DDesc           mTex2DMipDesc {};
            PixelBuffer2DPtr            mTex2DMip;

            std::vector<uint8_t>        mTex2DArrayData;
            std::vector<SubresourceRef> mTex2DArrayRefs;
            PixelBuffer2DDesc           mTex2DArrayDesc {};
            PixelBuffer2DPtr            mTex2DArray;

            std::vector<uint8_t>        mTexCubeData;
            std::vector<SubresourceRef> mTexCubeRefs;
            PixelBuffer2DDesc           mTexCubeDesc {};
            PixelBufferCubemapPtr       mTexCube;

            std::vector<uint8_t>        mTexCubeArrData;
            std::vector<SubresourceRef> mTexCubeArrRefs;
            PixelBuffer2DDesc           mTexCubeArrDesc {};
            PixelBufferCubemapPtr       mTexCubeArr;

            std::vector<uint8_t>        mTex3DData;
            std::vector<SubresourceRef> mTex3DRefs;
            PixelBuffer3DDesc           mTex3DDesc {};
            PixelBuffer3DPtr            mTex3D;

            std::vector<uint8_t>        mTexBC3Data;
            std::vector<SubresourceRef> mTexBC3Refs;
            PixelBuffer2DDesc           mTexBC3Desc {};
            PixelBuffer2DPtr            mTexBC3;

            PixelBuffer2DDesc           mNoReadTexDesc {};
            PixelBuffer2DPtr            mNoReadTex;
            RenderTexturePtr            mColorRT;
            RenderTargetPtr             mColorTarget;
            RenderTexturePtr            mMsaaRT;
            RenderTargetPtr             mMsaaTarget;
            RenderTexturePtr            mDepthRT;

            ReadbackHandle mH_VbFull {};
            ReadbackHandle mH_VbSlice {};
            ReadbackHandle mH_VbTail {};
            ReadbackHandle mH_IbSlice {};
            ReadbackHandle mH_IbTail {};
            ReadbackHandle mH_PrivVb {};
            ReadbackHandle mH_CbV1 {};
            ReadbackHandle mH_CbV2 {};
            ReadbackHandle mH_Tex1D {};
            ReadbackHandle mH_TexR8Full {};
            ReadbackHandle mH_TexR8Sub {};
            ReadbackHandle mH_Tex2DMip1Sub {};
            ReadbackHandle mH_Tex2DMip3Full {};
            ReadbackHandle mH_Tex2DArray {};
            ReadbackHandle mH_TexCubeFace5 {};
            ReadbackHandle mH_TexCubeArr {};
            ReadbackHandle mH_Tex3DMultiZ {};
            ReadbackHandle mH_BC3Full {};
            ReadbackHandle mH_BC3Sub {};
            ReadbackHandle mH_BC3Mip3 {};
            ReadbackHandle mH_BC3Mip4 {};
            ReadbackHandle mH_EarlyConsume {};
            ReadbackHandle mExpiredHandleFromFrame1 {};

            ReadbackHandle mH_RtSnap1 {};
            ReadbackHandle mH_RtSnap2 {};
            ReadbackHandle mH_MsaaHw {};
            ReadbackHandle mH_MsaaFallback {};
            ReadbackHandle mH_AllocFail {};
            ReadbackHandle mH_SimGpuErr {};

            ReadbackHandle mH_ReuseVb {};
            ReadbackHandle mH_ReuseTex {};
            ReadbackHandle mH_UnconsumedAtShutdown {};
        };
    }

    std::unique_ptr<IMetalProbeCase> createReadbackProbeCase()
    {
        return std::make_unique<ReadbackProbeCase>();
    }
}
