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

#include "RHI/T3DRHICapabilities.h"
#include "Render/T3DBlendState.h"
#include "Render/T3DConstantBuffer.h"
#include "Render/T3DPixelBuffer.h"
#include "Render/T3DRenderBuffer.h"
#include "Render/T3DRenderTarget.h"
#include "Render/T3DRenderTexture.h"
#include "Render/T3DRenderWindow.h"
#include "Render/T3DStructuredBuffer.h"
#include <algorithm>


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    bool RHICapabilities::checkRenderTextureFormat(const char *tag, const char *func, PixelFormat format,
        uint32_t sampleCount, bool wantsUAV) const
    {
        const uint32_t support = getFormatSupport(format);
        const char *name = PixelFormatUtil::getName(format);

        if (PixelFormatUtil::isDepthFormat(format))
        {
            if ((support & kFormatSupportDepthStencil) == 0)
            {
                T3D_LOG_ERROR(tag, "%s : format [%s] cannot be used as depth stencil target !", func, name);
                return false;
            }
            return true;
        }

        if ((support & kFormatSupportRenderTarget) == 0)
        {
            T3D_LOG_ERROR(tag, "%s : format [%s] cannot be used as render target !", func, name);
            return false;
        }

        if (sampleCount > 1 && (support & kFormatSupportMultisample) == 0)
        {
            T3D_LOG_ERROR(tag, "%s : format [%s] does not support multisample render target or resolve !", func, name);
            return false;
        }

        if (wantsUAV && sampleCount <= 1 && (support & kFormatSupportUnorderedAccess) == 0)
        {
            T3D_LOG_ERROR(tag, "%s : format [%s] does not support unordered access !", func, name);
            return false;
        }

        return true;
    }

    //--------------------------------------------------------------------------

    bool RHICapabilities::checkCompressedTextureFormat(const char *tag, const char *func, PixelFormat format,
        uint32_t dimension, uint32_t width, uint32_t height, uint32_t sampleCount, bool wantsUAV) const
    {
        if (!PixelFormatUtil::isCompressed(format))
        {
            return true;
        }

        const char *name = PixelFormatUtil::getName(format);

        if (dimension != 2)
        {
            T3D_LOG_ERROR(tag, "%s : compressed format [%s] only supports 2D, 2D array and cube textures !", func, name);
            return false;
        }

        if ((getFormatSupport(format) & kFormatSupportTexture) == 0)
        {
            T3D_LOG_ERROR(tag, "%s : compressed format [%s] is not supported by this device !", func, name);
            return false;
        }

        const uint32_t blockSize = PixelFormatUtil::getBlockSize(format);
        if (width % blockSize != 0 || height % blockSize != 0)
        {
            T3D_LOG_ERROR(tag, "%s : size [%u x %u] of compressed format [%s] must be a multiple of %u !",
                func, width, height, name, blockSize);
            return false;
        }

        if (sampleCount > 1)
        {
            T3D_LOG_ERROR(tag, "%s : compressed format [%s] cannot be multisampled !", func, name);
            return false;
        }

        if (wantsUAV)
        {
            T3D_LOG_ERROR(tag, "%s : compressed format [%s] cannot have unordered access !", func, name);
            return false;
        }

        return true;
    }

    //--------------------------------------------------------------------------

    bool RHICapabilities::checkRenderTextureLayout(const char *tag, const char *func, const PixelBuffer2DDesc &desc,
        uint32_t gpuAccess) const
    {
        const char *name = PixelFormatUtil::getName(desc.format);
        const uint32_t arraySize = desc.arraySize == 0 ? 1 : desc.arraySize;
        const uint32_t mipmaps = desc.mipmaps == 0 ? 1 : desc.mipmaps;
        const uint32_t sampleCount = desc.sampleDesc.Count;

        if (desc.cubemap)
        {
            if (arraySize % 6 != 0)
            {
                T3D_LOG_ERROR(tag, "%s : cube render texture needs an array size of 6 * N, got %u !", func, arraySize);
                return false;
            }
            if (desc.width != desc.height)
            {
                T3D_LOG_ERROR(tag, "%s : cube render texture must be square, got [%u x %u] !", func, desc.width, desc.height);
                return false;
            }
        }

        if (sampleCount > 1 && (arraySize > 1 || desc.cubemap || mipmaps > 1))
        {
            T3D_LOG_ERROR(tag, "%s : MSAA render texture must be a single 2D layer with one mip "
                "(array size %u, cube %d, mipmaps %u) !", func, arraySize, desc.cubemap ? 1 : 0, mipmaps);
            return false;
        }

        const uint32_t fullMips = TextureSubresource::getFullMipCount(desc.width, desc.height);
        if (mipmaps > fullMips)
        {
            T3D_LOG_ERROR(tag, "%s : mipmaps %u exceeds the full mip chain %u of [%u x %u] !",
                func, mipmaps, fullMips, desc.width, desc.height);
            return false;
        }

        if ((gpuAccess & kGPUGenerateMips) != 0)
        {
            if (PixelFormatUtil::isDepthFormat(desc.format))
            {
                T3D_LOG_ERROR(tag, "%s : depth format [%s] cannot generate mips !", func, name);
                return false;
            }
            if (!supportsFormat(desc.format, kFormatSupportRenderTarget | kFormatSupportLinearFilter))
            {
                T3D_LOG_ERROR(tag, "%s : format [%s] must be a filterable render target to generate mips !", func, name);
                return false;
            }
        }

        return true;
    }

    //--------------------------------------------------------------------------

    bool RHICapabilities::checkGenerateMips(const char *tag, const char *func, PixelBuffer *buffer) const
    {
        if (buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            T3D_LOG_ERROR(tag, "%s : pixel buffer is null or has no RHI resource !", func);
            return false;
        }

        if (buffer->getType() != RenderResource::Type::kPixelBuffer2D
            || !static_cast<PixelBuffer2D *>(buffer)->isRenderTexture())
        {
            T3D_LOG_ERROR(tag, "%s : only render textures can generate mips, got resource type %u !",
                func, static_cast<uint32_t>(buffer->getType()));
            return false;
        }

        if ((buffer->getGPUAccess() & kGPUGenerateMips) == 0)
        {
            T3D_LOG_ERROR(tag, "%s : render texture was not created with kGPUGenerateMips !", func);
            return false;
        }

        const PixelBuffer2DDesc &desc = static_cast<PixelBuffer2D *>(buffer)->getDescriptor();
        if (desc.mipmaps <= 1)
        {
            T3D_LOG_WARNING(tag, "%s : render texture has only one mip, nothing to generate !", func);
            return false;
        }

        return true;
    }

    //--------------------------------------------------------------------------

    bool RHICapabilities::checkReadOnlyDepthStencil(const char *tag, const char *func, const RenderTarget *renderTarget) const
    {
        if (renderTarget == nullptr || renderTarget->getDepthStencilReadOnly() == kDepthStencilWritable)
        {
            return true;
        }

        if (!supportsReadOnlyDepthStencil)
        {
            T3D_LOG_ERROR(tag, "%s : read-only depth stencil is not supported by this RHI backend !", func);
            return false;
        }

        // 窗口自带的深度不能被采样，只读没有意义，所以只接受外挂的深度纹理
        RenderTexturePtr depthStencil = renderTarget->getDepthStencil();
        if (depthStencil == nullptr || depthStencil->getPixelBuffer() == nullptr)
        {
            T3D_LOG_ERROR(tag, "%s : read-only depth stencil needs a depth stencil render texture attached !", func);
            return false;
        }

        const PixelFormat format = depthStencil->getPixelFormat();
        if (!PixelFormatUtil::isDepthFormat(format))
        {
            T3D_LOG_ERROR(tag, "%s : read-only depth stencil attachment has non-depth format [%s] !",
                func, PixelFormatUtil::getName(format));
            return false;
        }

        return true;
    }

    //--------------------------------------------------------------------------

    uint32_t RHICapabilities::filterDepthStencilClear(const char *tag, const char *func, const RenderTarget *renderTarget,
        uint32_t parts)
    {
        if (renderTarget == nullptr)
        {
            return parts;
        }

        const uint32_t skipped = parts & renderTarget->getDepthStencilReadOnly();
        if (skipped != 0)
        {
            T3D_LOG_WARNING(tag, "%s : skip clearing the read-only %s%s of the render target !", func,
                (skipped & kReadOnlyDepth) != 0 ? "depth " : "", (skipped & kReadOnlyStencil) != 0 ? "stencil" : "");
        }
        return parts & ~skipped;
    }

    //--------------------------------------------------------------------------

    bool RHICapabilities::checkBlendDesc(const char *tag, const char *func, const BlendDesc &desc) const
    {
        auto isDualSource = [](BlendFactor factor)
        {
            return factor == BlendFactor::kSrc1Color || factor == BlendFactor::kOneMinusSrc1Color
                || factor == BlendFactor::kSrc1Alpha || factor == BlendFactor::kOneMinusSrc1Alpha;
        };

        // 不开独立混合时后端只读 RT 0，关掉混合的 RT 不读因子
        const uint32_t count = desc.IndependentBlendEnable ? BlendDesc::kMaxRenderTarget : 1;
        for (uint32_t i = 0; i < count; ++i)
        {
            const BlendDesc::RTBlendDesc &rt = desc.RenderTargetStates[i];
            if (!rt.BlendEnable)
            {
                continue;
            }

            if (!isDualSource(rt.SrcBlend) && !isDualSource(rt.DestBlend)
                && !isDualSource(rt.SrcBlendAlpha) && !isDualSource(rt.DstBlendAlpha))
            {
                continue;
            }

            if (!supportsDualSourceBlend)
            {
                T3D_LOG_ERROR(tag, "%s : dual source blending is not supported by this RHI backend !", func);
                return false;
            }

            if (i != 0)
            {
                T3D_LOG_ERROR(tag, "%s : dual source blend factors can only be used on render target 0, got render target %u !",
                    func, i);
                return false;
            }
        }

        return true;
    }

    //--------------------------------------------------------------------------

    uint32_t RHICapabilities::getColorOutputCount(const RenderTarget *renderTarget)
    {
        if (renderTarget == nullptr)
        {
            return 0;
        }
        return renderTarget->getType() == RenderTarget::Type::E_RT_WINDOW ? 1 : renderTarget->getNumOfRenderTextures();
    }

    //--------------------------------------------------------------------------

    bool RHICapabilities::checkPSUnorderedAccessBuffers(const char *tag, const char *func, const RenderTarget *renderTarget,
        uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts,
        const TextureSubresources &subresources) const
    {
        if (!initialCounts.empty() && initialCounts.size() != buffers.size())
        {
            T3D_LOG_ERROR(tag, "%s : initial count array size [%zu] does not match buffer count [%zu] !",
                func, initialCounts.size(), buffers.size());
            return false;
        }

        if (!subresources.empty() && subresources.size() != buffers.size())
        {
            T3D_LOG_ERROR(tag, "%s : subresource array size [%zu] does not match buffer count [%zu] !",
                func, subresources.size(), buffers.size());
            return false;
        }

        if ((uint64_t)startSlot + buffers.size() > maxUnorderedAccessSlots)
        {
            T3D_LOG_ERROR(tag, "%s : slot range [%u, %llu) exceeds the %u available UAV slots !", func, startSlot,
                (unsigned long long)((uint64_t)startSlot + buffers.size()), maxUnorderedAccessSlots);
            return false;
        }

        const uint32_t colorOutputs = getColorOutputCount(renderTarget);
        for (uint32_t i = 0; i < buffers.size(); ++i)
        {
            const RenderBuffer *buffer = buffers[i].get();
            if (buffer == nullptr)
            {
                continue;
            }

            if ((buffer->getGPUAccess() & kGPUUnorderedAccess) == 0)
            {
                T3D_LOG_ERROR(tag, "%s : resource at slot [%u] was not created with kGPUUnorderedAccess !",
                    func, startSlot + i);
                return false;
            }

            if (startSlot + i < colorOutputs)
            {
                T3D_LOG_ERROR(tag, "%s : UAV slot [%u] overlaps the %u color outputs of the current render target, "
                    "pixel shader UAVs must start at u%u !", func, startSlot + i, colorOutputs, colorOutputs);
                return false;
            }
        }

        return true;
    }

    //--------------------------------------------------------------------------

    bool RHICapabilities::checkClearUnorderedAccess(const char *tag, const char *func, const RenderBuffer *buffer,
        bool asFloat, UAVClearTarget &out) const
    {
        if (buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            T3D_LOG_ERROR(tag, "%s : buffer is null or has no RHI resource !", func);
            return false;
        }

        if ((buffer->getGPUAccess() & kGPUUnorderedAccess) == 0)
        {
            T3D_LOG_ERROR(tag, "%s : resource was not created with kGPUUnorderedAccess !", func);
            return false;
        }

        UAVClearTarget target;
        PixelFormat format = PixelFormat::E_PF_UNKNOWN;
        uint32_t sampleCount = 1;
        bool typedBuffer = false;

        switch (buffer->getType())
        {
        case RenderResource::Type::kPixelBuffer1D:
            format = static_cast<const PixelBuffer1D *>(buffer)->getDescriptor().format;
            target.texture = true;
            break;
        case RenderResource::Type::kPixelBuffer2D:
            {
                const PixelBuffer2DDesc &desc = static_cast<const PixelBuffer2D *>(buffer)->getDescriptor();
                format = desc.format;
                sampleCount = desc.sampleDesc.Count;
                target.texture = true;
            }
            break;
        case RenderResource::Type::kPixelBufferCubemap:
            {
                const PixelBuffer2DDesc &desc = static_cast<const PixelBufferCubemap *>(buffer)->getDescriptor();
                format = desc.format;
                sampleCount = desc.sampleDesc.Count;
                target.texture = true;
            }
            break;
        case RenderResource::Type::kPixelBuffer3D:
            format = static_cast<const PixelBuffer3D *>(buffer)->getDescriptor().format;
            target.texture = true;
            break;
        case RenderResource::Type::kStructuredBuffer:
            {
                const StructuredBufferDesc &desc = static_cast<const StructuredBuffer *>(buffer)->getDescriptor();
                target.byteSize = buffer->getGPUSizeInBytes();
                typedBuffer = (desc.kind == StructuredBufferKind::kTyped);
                if (typedBuffer)
                {
                    format = desc.format;
                }
            }
            break;
        case RenderResource::Type::kVertexBuffer:
        case RenderResource::Type::kIndexBuffer:
            target.byteSize = buffer->getGPUSizeInBytes();
            break;
        default:
            T3D_LOG_ERROR(tag, "%s : this resource type cannot be cleared as a UAV !", func);
            return false;
        }

        if (target.texture)
        {
            if (sampleCount > 1)
            {
                T3D_LOG_ERROR(tag, "%s : a multisample texture has no unordered access view !", func);
                return false;
            }
            if (PixelFormatUtil::isDepthFormat(format) || PixelFormatUtil::isCompressed(format)
                || format == PixelFormat::E_PF_UNKNOWN)
            {
                T3D_LOG_ERROR(tag, "%s : format %s cannot be cleared as a UAV !", func, PixelFormatUtil::getName(format));
                return false;
            }
            if (!supportsFormat(format, kFormatSupportUnorderedAccess))
            {
                T3D_LOG_ERROR(tag, "%s : format %s cannot be used as an unordered access view !", func,
                    PixelFormatUtil::getName(format));
                return false;
            }
        }
        else if (typedBuffer)
        {
            if (PixelFormatUtil::isDepthFormat(format) || PixelFormatUtil::isCompressed(format)
                || format == PixelFormat::E_PF_UNKNOWN || PixelFormatUtil::getBytesPerPixel(format) == 0)
            {
                T3D_LOG_ERROR(tag, "%s : typed buffer format %s cannot be cleared !", func, PixelFormatUtil::getName(format));
                return false;
            }
            if (!supportsFormat(format, kFormatSupportTypedBuffer) && !supportsFormat(format, kFormatSupportUnorderedAccess))
            {
                T3D_LOG_ERROR(tag, "%s : format %s cannot be a typed buffer UAV !", func, PixelFormatUtil::getName(format));
                return false;
            }
            if (target.byteSize == 0 || (target.byteSize % PixelFormatUtil::getBytesPerPixel(format)) != 0)
            {
                T3D_LOG_ERROR(tag, "%s : typed buffer size [%zu] is not a multiple of the format texel !", func, target.byteSize);
                return false;
            }
        }
        else
        {
            if (asFloat)
            {
                T3D_LOG_ERROR(tag, "%s : raw and structured buffers can only be cleared with an integer value !", func);
                return false;
            }
            if (target.byteSize == 0 || (target.byteSize % 4) != 0)
            {
                T3D_LOG_ERROR(tag, "%s : buffer size [%zu] must be a non-zero multiple of 4 !", func, target.byteSize);
                return false;
            }
        }

        if (format != PixelFormat::E_PF_UNKNOWN)
        {
            const PixelFormatType kind = PixelFormatUtil::getInfo(format).type;
            const bool integer = (kind == PixelFormatType::kUInt);
            const bool normOrFloat = (kind == PixelFormatType::kFloat || kind == PixelFormatType::kUNorm
                || kind == PixelFormatType::kSNorm);
            if (asFloat && !normOrFloat)
            {
                T3D_LOG_ERROR(tag, "%s : format %s needs the integer clear, not a float !", func, PixelFormatUtil::getName(format));
                return false;
            }
            if (!asFloat && !integer)
            {
                T3D_LOG_ERROR(tag, "%s : format %s needs the float clear, not an integer !", func, PixelFormatUtil::getName(format));
                return false;
            }
        }

        target.format = format;
        out = target;
        return true;
    }

    //--------------------------------------------------------------------------

    bool RHICapabilities::supportsQuery(QueryType type) const
    {
        switch (type)
        {
        case QueryType::kOcclusion:             return supportsOcclusionQuery;
        case QueryType::kBinaryOcclusion:       return supportsBinaryOcclusionQuery;
        case QueryType::kTimestamp:             return supportsTimestampQuery;
        case QueryType::kPipelineStatistics:    return supportsPipelineStatisticsQuery;
        default:                                return false;
        }
    }

    //--------------------------------------------------------------------------

    bool RHICapabilities::checkConstantBufferRange(const char *tag, const char *func,
        uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range,
        bool require256ByteSizeAlignment) const
    {
        if (range.isDefault())
        {
            return true;
        }

        if (buffer == nullptr)
        {
            T3D_LOG_ERROR(tag, "%s : slot [%u] is null but has non-default range [%u, %u] !",
                func, slot, range.offset, range.size);
            return false;
        }

        if (!supportsConstantBufferOffset)
        {
            T3D_LOG_ERROR(tag, "%s : constant buffer offset binding is not supported on this device !", func);
            return false;
        }

        if (constantBufferOffsetAlignment > 0 && (range.offset % constantBufferOffsetAlignment) != 0)
        {
            T3D_LOG_ERROR(tag, "%s : slot [%u] offset [%u] is not aligned to %u bytes !",
                func, slot, range.offset, constantBufferOffsetAlignment);
            return false;
        }

        const size_t bufSize = buffer->getGPUSizeInBytes();
        if (range.offset >= bufSize)
        {
            T3D_LOG_ERROR(tag, "%s : slot [%u] offset [%u] exceeds buffer size [%zu] !",
                func, slot, range.offset, bufSize);
            return false;
        }

        const size_t effectiveSize = (range.size > 0)
            ? static_cast<size_t>(range.size)
            : (bufSize - static_cast<size_t>(range.offset));
        if (effectiveSize == 0 || static_cast<size_t>(range.offset) + effectiveSize > bufSize)
        {
            T3D_LOG_ERROR(tag, "%s : slot [%u] range [%u, +%zu) exceeds buffer size [%zu] !",
                func, slot, range.offset, effectiveSize, bufSize);
            return false;
        }

        if (require256ByteSizeAlignment)
        {
            if ((effectiveSize % 256) != 0 || effectiveSize > 65536)
            {
                T3D_LOG_ERROR(tag, "%s : slot [%u] size [%zu] must be a non-zero multiple of 256 and <= 65536 bytes !",
                    func, slot, effectiveSize);
                return false;
            }
        }

        return true;
    }

    //--------------------------------------------------------------------------

    bool RHICapabilities::checkConstantBufferRanges(const char *tag, const char *func,
        const ConstantBuffers &buffers, const ConstantBufferRanges &ranges,
        bool require256ByteSizeAlignment) const
    {
        if (ranges.empty())
        {
            return true;
        }

        if (ranges.size() != buffers.size())
        {
            T3D_LOG_ERROR(tag, "%s : constant buffer ranges size [%zu] mismatches buffers size [%zu] !",
                func, ranges.size(), buffers.size());
            return false;
        }

        for (size_t i = 0; i < ranges.size(); ++i)
        {
            if (!checkConstantBufferRange(tag, func, static_cast<uint32_t>(i),
                buffers[i].get(), ranges[i], require256ByteSizeAlignment))
            {
                return false;
            }
        }

        return true;
    }

    //--------------------------------------------------------------------------

    bool RHICapabilities::checkQueryType(const char *tag, QueryType type) const
    {
        if (!supportsQuery(type))
        {
            T3D_LOG_WARNING(tag, "createQuery : %s query is not supported by this RHI backend !", getQueryTypeName(type));
            return false;
        }
        return true;
    }

    //--------------------------------------------------------------------------

    TResult RHICapabilities::checkUpdateTexture(const char *tag, const char *func, PixelBuffer *buffer,
        uint32_t mipLevel, uint32_t arraySlice, const TextureBox &box,
        const void *data, uint32_t rowPitch, uint32_t depthPitch, TextureUpdateInfo &out) const
    {
        if (buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            T3D_LOG_ERROR(tag, "%s : pixel buffer is null or has no RHI resource !", func);
            return T3D_ERR_INVALID_POINTER;
        }

        if (data == nullptr)
        {
            T3D_LOG_ERROR(tag, "%s : source pixel data is null !", func);
            return T3D_ERR_INVALID_PARAM;
        }

        if (buffer->getUsage() == Usage::kImmutable)
        {
            T3D_LOG_ERROR(tag, "%s : cannot update Usage::kImmutable texture !", func);
            return T3D_ERR_INVALID_PARAM;
        }

        TextureUpdateInfo info;
        uint32_t width = 1;
        uint32_t height = 1;
        uint32_t depth = 1;
        uint32_t sampleCount = 1;

        switch (buffer->getType())
        {
        case RenderResource::Type::kPixelBuffer1D:
            {
                const PixelBuffer1DDesc &desc = static_cast<const PixelBuffer1D *>(buffer)->getDescriptor();
                info.format = desc.format;
                info.dimension = 1;
                info.mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                info.arraySize = std::max<uint32_t>(1, desc.arraySize);
                info.isArray = (info.arraySize > 1);
                width = desc.width;
            }
            break;
        case RenderResource::Type::kPixelBuffer2D:
            {
                const PixelBuffer2DDesc &desc = static_cast<const PixelBuffer2D *>(buffer)->getDescriptor();
                info.format = desc.format;
                info.dimension = 2;
                info.mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                info.arraySize = std::max<uint32_t>(1, desc.arraySize);
                info.isArray = (info.arraySize > 1);
                width = desc.width;
                height = desc.height;
                sampleCount = std::max<uint32_t>(1, desc.sampleDesc.Count);
            }
            break;
        case RenderResource::Type::kPixelBuffer3D:
            {
                const PixelBuffer3DDesc &desc = static_cast<const PixelBuffer3D *>(buffer)->getDescriptor();
                info.format = desc.format;
                info.dimension = 3;
                info.mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                info.arraySize = 1;
                width = desc.width;
                height = desc.height;
                depth = desc.depth;
            }
            break;
        case RenderResource::Type::kPixelBufferCubemap:
            {
                const PixelBuffer2DDesc &desc = static_cast<const PixelBufferCubemap *>(buffer)->getDescriptor();
                info.format = desc.format;
                info.dimension = 2;
                info.isCubemap = true;
                info.mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                info.arraySize = std::max<uint32_t>(PixelBufferCubemap::FACE_COUNT, desc.arraySize);
                info.isArray = (info.arraySize > PixelBufferCubemap::FACE_COUNT);
                width = desc.width;
                height = desc.height;
                sampleCount = std::max<uint32_t>(1, desc.sampleDesc.Count);
            }
            break;
        default:
            T3D_LOG_ERROR(tag, "%s : unsupported pixel buffer type [%u] !",
                func, static_cast<uint32_t>(buffer->getType()));
            return T3D_ERR_INVALID_PARAM;
        }

        if (sampleCount > 1)
        {
            T3D_LOG_ERROR(tag, "%s : cannot update multisample (%ux) texture from CPU !", func, sampleCount);
            return T3D_ERR_INVALID_PARAM;
        }

        if (info.format == PixelFormat::E_PF_UNKNOWN || PixelFormatUtil::isDepthFormat(info.format))
        {
            T3D_LOG_ERROR(tag, "%s : format [%s] cannot be updated from CPU !",
                func, PixelFormatUtil::getName(info.format));
            return T3D_ERR_INVALID_PARAM;
        }

        if (mipLevel >= info.mipLevels)
        {
            T3D_LOG_ERROR(tag, "%s : mipLevel [%u] exceeds mipLevels [%u] !", func, mipLevel, info.mipLevels);
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (arraySlice >= info.arraySize)
        {
            T3D_LOG_ERROR(tag, "%s : arraySlice [%u] exceeds arraySize [%u] !", func, arraySlice, info.arraySize);
            return T3D_ERR_OUT_OF_BOUND;
        }

        info.mipWidth = std::max<uint32_t>(1, width >> mipLevel);
        info.mipHeight = std::max<uint32_t>(1, height >> mipLevel);
        info.mipDepth = std::max<uint32_t>(1, depth >> mipLevel);

        if (box.isFullSubresource())
        {
            info.offsetX = 0;
            info.offsetY = 0;
            info.offsetZ = 0;
            info.copyWidth = info.mipWidth;
            info.copyHeight = info.mipHeight;
            info.copyDepth = info.mipDepth;
        }
        else
        {
            if (info.dimension == 1 && (box.y != 0 || box.z != 0 || (box.height != 0 && box.height != 1) || (box.depth != 0 && box.depth != 1)))
            {
                T3D_LOG_ERROR(tag, "%s : invalid 1D TextureBox (y=%u, z=%u, h=%u, d=%u) !",
                    func, box.y, box.z, box.height, box.depth);
                return T3D_ERR_INVALID_PARAM;
            }
            if (info.dimension == 2 && (box.z != 0 || (box.depth != 0 && box.depth != 1)))
            {
                T3D_LOG_ERROR(tag, "%s : invalid 2D TextureBox (z=%u, d=%u) !", func, box.z, box.depth);
                return T3D_ERR_INVALID_PARAM;
            }

            info.offsetX = box.x;
            info.offsetY = box.y;
            info.offsetZ = box.z;
            info.copyWidth = box.width;
            info.copyHeight = (info.dimension == 1 && box.height == 0) ? 1u : box.height;
            info.copyDepth = (info.dimension < 3 && box.depth == 0) ? 1u : box.depth;

            if (info.copyWidth == 0 || info.copyHeight == 0 || info.copyDepth == 0)
            {
                T3D_LOG_ERROR(tag, "%s : partial TextureBox dimensions must be non-zero (%u x %u x %u) !",
                    func, info.copyWidth, info.copyHeight, info.copyDepth);
                return T3D_ERR_INVALID_PARAM;
            }

            if (static_cast<uint64_t>(info.offsetX) + info.copyWidth > info.mipWidth
                || static_cast<uint64_t>(info.offsetY) + info.copyHeight > info.mipHeight
                || static_cast<uint64_t>(info.offsetZ) + info.copyDepth > info.mipDepth)
            {
                T3D_LOG_ERROR(tag, "%s : TextureBox [%u+%u, %u+%u, %u+%u] exceeds mip [%u x %u x %u] !",
                    func, info.offsetX, info.copyWidth, info.offsetY, info.copyHeight, info.offsetZ, info.copyDepth,
                    info.mipWidth, info.mipHeight, info.mipDepth);
                return T3D_ERR_OUT_OF_BOUND;
            }
        }

        info.isCompressed = PixelFormatUtil::isCompressed(info.format);
        if (info.isCompressed)
        {
            const uint32_t blockSize = PixelFormatUtil::getBlockSize(info.format);
            if ((info.offsetX % blockSize) != 0 || (info.offsetY % blockSize) != 0)
            {
                T3D_LOG_ERROR(tag, "%s : compressed box offset (%u, %u) must be a multiple of block size %u !",
                    func, info.offsetX, info.offsetY, blockSize);
                return T3D_ERR_INVALID_PARAM;
            }
            if ((info.offsetX + info.copyWidth < info.mipWidth && (info.copyWidth % blockSize) != 0)
                || (info.offsetY + info.copyHeight < info.mipHeight && (info.copyHeight % blockSize) != 0))
            {
                T3D_LOG_ERROR(tag, "%s : compressed partial box size (%u x %u) must be a multiple of block size %u !",
                    func, info.copyWidth, info.copyHeight, blockSize);
                return T3D_ERR_INVALID_PARAM;
            }
        }

        const size_t tightRowPitch = PixelFormatUtil::getRowPitch(info.format, info.copyWidth);
        const uint32_t rowCount = PixelFormatUtil::getRowCount(info.format, info.copyHeight);
        const size_t tightSlicePitch = PixelFormatUtil::getSliceSize(info.format, info.copyWidth, info.copyHeight);
        if (tightRowPitch == 0 || rowCount == 0 || tightSlicePitch == 0)
        {
            T3D_LOG_ERROR(tag, "%s : format [%s] has zero byte size !",
                func, PixelFormatUtil::getName(info.format));
            return T3D_ERR_INVALID_PARAM;
        }

        info.rowCount = rowCount;
        info.tightRowPitch = static_cast<uint32_t>(tightRowPitch);
        info.tightSlicePitch = static_cast<uint32_t>(tightSlicePitch);
        info.srcRowPitch = (rowPitch == 0) ? info.tightRowPitch : rowPitch;

        if (info.srcRowPitch < info.tightRowPitch)
        {
            T3D_LOG_ERROR(tag, "%s : rowPitch [%u] is smaller than tight row bytes [%u] !",
                func, info.srcRowPitch, info.tightRowPitch);
            return T3D_ERR_INVALID_PARAM;
        }

        const uint64_t minSliceBytes = static_cast<uint64_t>(info.srcRowPitch) * info.rowCount;
        if (depthPitch == 0)
        {
            if (minSliceBytes > UINT32_MAX)
            {
                T3D_LOG_ERROR(tag, "%s : slice pitch [%llu] exceeds uint32_t range !",
                    func, static_cast<unsigned long long>(minSliceBytes));
                return T3D_ERR_INVALID_PARAM;
            }
            info.srcDepthPitch = static_cast<uint32_t>(minSliceBytes);
        }
        else
        {
            info.srcDepthPitch = depthPitch;
        }

        if (info.copyDepth > 1 && info.srcDepthPitch < minSliceBytes)
        {
            T3D_LOG_ERROR(tag, "%s : depthPitch [%u] is smaller than slice bytes [%llu] !",
                func, info.srcDepthPitch, static_cast<unsigned long long>(minSliceBytes));
            return T3D_ERR_INVALID_PARAM;
        }

        info.tightTotalBytes = tightSlicePitch * info.copyDepth;
        info.isFullSubresource = (info.offsetX == 0 && info.offsetY == 0 && info.offsetZ == 0
            && info.copyWidth == info.mipWidth && info.copyHeight == info.mipHeight && info.copyDepth == info.mipDepth);

        out = info;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void RHICapabilities::packTextureUpdateData(const TextureUpdateInfo &info, const void *data, Buffer &dst)
    {
        dst.release();
        dst.DataSize = info.tightTotalBytes;
        dst.Data = T3D_POD_NEW_ARRAY(uint8_t, dst.DataSize);

        const uint8_t *srcBase = static_cast<const uint8_t *>(data);
        if (info.srcRowPitch == info.tightRowPitch
            && (info.copyDepth <= 1 || info.srcDepthPitch == info.tightSlicePitch))
        {
            memcpy(dst.Data, srcBase, dst.DataSize);
            return;
        }

        for (uint32_t z = 0; z < info.copyDepth; ++z)
        {
            const uint8_t *srcSlice = srcBase + static_cast<size_t>(z) * info.srcDepthPitch;
            uint8_t *dstSlice = dst.Data + static_cast<size_t>(z) * info.tightSlicePitch;
            if (info.srcRowPitch == info.tightRowPitch)
            {
                memcpy(dstSlice, srcSlice, info.tightSlicePitch);
            }
            else
            {
                for (uint32_t y = 0; y < info.rowCount; ++y)
                {
                    memcpy(dstSlice + static_cast<size_t>(y) * info.tightRowPitch,
                        srcSlice + static_cast<size_t>(y) * info.srcRowPitch,
                        info.tightRowPitch);
                }
            }
        }
    }

    //--------------------------------------------------------------------------

    TResult RHICapabilities::checkClearColorAttachment(const char *tag, const char *func,
        const RenderTarget *renderTarget, uint32_t attachmentIndex)
    {
        if (renderTarget == nullptr)
        {
            return T3D_OK;
        }

        const uint32_t colorCount = getColorOutputCount(renderTarget);
        if (attachmentIndex >= colorCount)
        {
            T3D_LOG_ERROR(tag, "%s : color attachment index %u is out of range (color attachment count = %u) !",
                func, attachmentIndex, colorCount);
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (renderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            const RenderWindowPtr &win = renderTarget->getRenderWindow();
            if (win == nullptr || win->getRHIRenderWindow() == nullptr)
            {
                T3D_LOG_ERROR(tag, "%s : window render target has no valid RHI render window !", func);
                return T3D_ERR_INVALID_POINTER;
            }
        }
        else
        {
            const RenderTexturePtr &rt = renderTarget->getRenderTexture(attachmentIndex);
            if (rt == nullptr || rt->getPixelBuffer() == nullptr || rt->getPixelBuffer()->getRHIResource() == nullptr)
            {
                T3D_LOG_ERROR(tag, "%s : color attachment %u has no valid render texture or RHI resource !",
                    func, attachmentIndex);
                return T3D_ERR_INVALID_POINTER;
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult RHICapabilities::checkClearColorArray(const char *tag, const char *func,
        const RenderTarget *renderTarget, uint32_t colorCount)
    {
        if (renderTarget == nullptr || colorCount == 0)
        {
            return T3D_OK;
        }

        const uint32_t maxCount = getColorOutputCount(renderTarget);
        if (colorCount > maxCount)
        {
            T3D_LOG_ERROR(tag, "%s : clear color array size %u exceeds color attachment count %u !",
                func, colorCount, maxCount);
            return T3D_ERR_OUT_OF_BOUND;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult RHICapabilities::checkClearColorRect(const char *tag, const char *func,
        const RenderTarget *renderTarget, uint32_t attachmentIndex, const ClearRect &rect,
        uint32_t &outX, uint32_t &outY, uint32_t &outWidth, uint32_t &outHeight, uint32_t &outTargetHeight)
    {
        outX = 0;
        outY = 0;
        outWidth = 0;
        outHeight = 0;
        outTargetHeight = 0;

        if (renderTarget == nullptr)
        {
            return T3D_OK;
        }

        const TResult attachRet = checkClearColorAttachment(tag, func, renderTarget, attachmentIndex);
        if (T3D_FAILED(attachRet))
        {
            return attachRet;
        }

        if (rect.x < 0 || rect.y < 0)
        {
            T3D_LOG_ERROR(tag, "%s : clear rect origin (%d, %d) must be non-negative !",
                func, rect.x, rect.y);
            return T3D_ERR_INVALID_PARAM;
        }

        if (rect.isEmpty())
        {
            return T3D_OK;
        }

        uint32_t targetWidth = 0;
        uint32_t targetHeight = 0;
        if (renderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            const RenderWindowDesc &desc = renderTarget->getRenderWindow()->getDescriptor();
            targetWidth = desc.Width;
            targetHeight = desc.Height;
        }
        else
        {
            const RenderTexturePtr &rt = renderTarget->getRenderTexture(attachmentIndex);
            const TextureSubresource &sub = renderTarget->getColorSubresource(attachmentIndex);
            targetWidth = TextureSubresource::getMipSize(rt->getWidth(), sub.mipLevel);
            targetHeight = TextureSubresource::getMipSize(rt->getHeight(), sub.mipLevel);
        }

        outTargetHeight = targetHeight;

        const uint32_t rx = static_cast<uint32_t>(rect.x);
        const uint32_t ry = static_cast<uint32_t>(rect.y);
        if (rx >= targetWidth || ry >= targetHeight)
        {
            return T3D_OK;
        }

        outX = rx;
        outY = ry;
        outWidth = std::min(rect.width, targetWidth - rx);
        outHeight = std::min(rect.height, targetHeight - ry);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult RHICapabilities::checkBlitSubresources(const char *tag, const char *func,
        const Texture *srcTex, const RenderTarget *srcRT,
        const Texture *dstTex, const RenderTarget *dstRT,
        const Vector3 &srcOffset, const Vector3 &size, const Vector3 &dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        struct EndpointMeta
        {
            uint32_t width {0};
            uint32_t height {0};
            uint32_t mipLevels {1};
            uint32_t arraySize {1};
            PixelFormat format {PixelFormat::E_PF_UNKNOWN};
            bool isWindow {false};
            bool isImmutable {false};
            bool canRenderTarget {false};
            bool isDepth {false};
            const PixelBuffer *pb {nullptr};
        };

        auto describeEndpoint = [&](const Texture *tex, const RenderTarget *rt, bool asSource,
            TextureSubresource &sub, EndpointMeta &out) -> TResult
        {
            const Texture *effectiveTex = tex;
            if (rt != nullptr)
            {
                if (rt->getType() == RenderTarget::Type::E_RT_WINDOW)
                {
                    if (rt->getRenderWindow() == nullptr)
                    {
                        T3D_LOG_ERROR(tag, "%s : %s render window is null !", func, asSource ? "source" : "destination");
                        return T3D_ERR_INVALID_POINTER;
                    }
                    const auto &winDesc = rt->getRenderWindow()->getDescriptor();
                    out.width = winDesc.Width;
                    out.height = winDesc.Height;
                    out.mipLevels = 1;
                    out.arraySize = 1;
                    out.isWindow = true;
                    out.canRenderTarget = true;
                    return T3D_OK;
                }
                if (rt->getNumOfRenderTextures() > 0 && rt->getRenderTexture() != nullptr)
                {
                    effectiveTex = rt->getRenderTexture().get();
                    if (sub.isDefault())
                    {
                        sub = rt->getColorSubresource(0);
                    }
                }
                else if (rt->getDepthStencil() != nullptr)
                {
                    effectiveTex = rt->getDepthStencil().get();
                    if (sub.isDefault())
                    {
                        sub = rt->getDepthStencilSubresource();
                    }
                }
                else
                {
                    T3D_LOG_ERROR(tag, "%s : %s render target has no attachment !", func, asSource ? "source" : "destination");
                    return T3D_ERR_INVALID_POINTER;
                }
            }

            if (effectiveTex == nullptr || effectiveTex->getPixelBuffer() == nullptr
                || effectiveTex->getPixelBuffer()->getRHIResource() == nullptr)
            {
                T3D_LOG_ERROR(tag, "%s : %s texture is null or has no RHI resource !", func, asSource ? "source" : "destination");
                return T3D_ERR_INVALID_POINTER;
            }

            const PixelBuffer *pb = effectiveTex->getPixelBuffer();
            out.pb = pb;
            out.isImmutable = (pb->getUsage() == Usage::kImmutable);
            out.canRenderTarget = (effectiveTex->getTextureType() == TEXTURE_TYPE::TT_RENDER_TEXTURE);

            switch (pb->getType())
            {
            case RenderResource::Type::kPixelBuffer1D:
                {
                    const auto &desc = static_cast<const PixelBuffer1D *>(pb)->getDescriptor();
                    out.width = desc.width;
                    out.height = 1;
                    out.mipLevels = std::max<uint32_t>(1u, desc.mipmaps);
                    out.arraySize = std::max<uint32_t>(1u, desc.arraySize);
                    out.format = desc.format;
                }
                break;
            case RenderResource::Type::kPixelBuffer2D:
                {
                    const auto &desc = static_cast<const PixelBuffer2D *>(pb)->getDescriptor();
                    out.width = desc.width;
                    out.height = desc.height;
                    out.mipLevels = std::max<uint32_t>(1u, desc.mipmaps);
                    out.arraySize = std::max<uint32_t>(1u, desc.arraySize);
                    out.format = desc.format;
                }
                break;
            case RenderResource::Type::kPixelBuffer3D:
                {
                    const auto &desc = static_cast<const PixelBuffer3D *>(pb)->getDescriptor();
                    out.width = desc.width;
                    out.height = desc.height;
                    out.mipLevels = std::max<uint32_t>(1u, desc.mipmaps);
                    out.arraySize = 1;
                    out.format = desc.format;
                }
                break;
            case RenderResource::Type::kPixelBufferCubemap:
                {
                    const auto &desc = static_cast<const PixelBufferCubemap *>(pb)->getDescriptor();
                    out.width = desc.width;
                    out.height = desc.height;
                    out.mipLevels = std::max<uint32_t>(1u, desc.mipmaps);
                    out.arraySize = std::max<uint32_t>(PixelBufferCubemap::FACE_COUNT, desc.arraySize);
                    out.format = desc.format;
                }
                break;
            default:
                T3D_LOG_ERROR(tag, "%s : unsupported %s pixel buffer type !", func, asSource ? "source" : "destination");
                return T3D_ERR_INVALID_PARAM;
            }

            out.isDepth = PixelFormatUtil::isDepthFormat(out.format);
            return T3D_OK;
        };

        TextureSubresource effSrcSub = srcSubresource;
        TextureSubresource effDstSub = dstSubresource;
        EndpointMeta srcMeta {}, dstMeta {};

        TResult ret = describeEndpoint(srcTex, srcRT, true, effSrcSub, srcMeta);
        if (T3D_FAILED(ret))
        {
            return ret;
        }
        ret = describeEndpoint(dstTex, dstRT, false, effDstSub, dstMeta);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        if (dstMeta.isImmutable)
        {
            T3D_LOG_ERROR(tag, "%s : destination texture is Usage::kImmutable and cannot be a blit destination !", func);
            return T3D_ERR_INVALID_PARAM;
        }

        if (srcMeta.isDepth != dstMeta.isDepth)
        {
            T3D_LOG_ERROR(tag, "%s : cannot blit between color and depth/stencil resources !", func);
            return T3D_ERR_INVALID_PARAM;
        }

        if (srcOffset.x() < 0.0f || srcOffset.y() < 0.0f || srcOffset.z() < 0.0f
            || dstOffset.x() < 0.0f || dstOffset.y() < 0.0f || dstOffset.z() < 0.0f
            || size.x() < 0.0f || size.y() < 0.0f || size.z() < 0.0f)
        {
            T3D_LOG_ERROR(tag, "%s : negative offset or size is not allowed !", func);
            return T3D_ERR_INVALID_PARAM;
        }

        TextureSubresource resolvedSrc {}, resolvedDst {};
        if (!effSrcSub.resolve(srcMeta.mipLevels, srcMeta.arraySize, resolvedSrc))
        {
            T3D_LOG_ERROR(tag, "%s : source subresource [mip=%u x %u, slice=%u x %u] out of range [mips=%u, slices=%u] !",
                func, effSrcSub.mipLevel, effSrcSub.mipCount, effSrcSub.firstSlice, effSrcSub.sliceCount,
                srcMeta.mipLevels, srcMeta.arraySize);
            return T3D_ERR_OUT_OF_BOUND;
        }
        if (!effDstSub.resolve(dstMeta.mipLevels, dstMeta.arraySize, resolvedDst))
        {
            T3D_LOG_ERROR(tag, "%s : destination subresource [mip=%u x %u, slice=%u x %u] out of range [mips=%u, slices=%u] !",
                func, effDstSub.mipLevel, effDstSub.mipCount, effDstSub.firstSlice, effDstSub.sliceCount,
                dstMeta.mipLevels, dstMeta.arraySize);
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (resolvedSrc.sliceCount != resolvedDst.sliceCount)
        {
            T3D_LOG_ERROR(tag, "%s : slice count mismatch (src slices=%u, dst slices=%u) !",
                func, resolvedSrc.sliceCount, resolvedDst.sliceCount);
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t srcMipW = TextureSubresource::getMipSize(srcMeta.width, resolvedSrc.mipLevel);
        const uint32_t srcMipH = TextureSubresource::getMipSize(srcMeta.height, resolvedSrc.mipLevel);
        const uint32_t dstMipW = TextureSubresource::getMipSize(dstMeta.width, resolvedDst.mipLevel);
        const uint32_t dstMipH = TextureSubresource::getMipSize(dstMeta.height, resolvedDst.mipLevel);

        const bool isFullCopy = (size == Vector3::ZERO);
        const Real srcRectW = isFullCopy ? std::max<Real>(0.0f, static_cast<Real>(srcMipW) - srcOffset.x()) : size.x();
        const Real srcRectH = isFullCopy
            ? std::max<Real>(0.0f, static_cast<Real>(srcMipH) - srcOffset.y())
            : ((srcMipH == 1 && size.y() == 0.0f) ? 1.0f : size.y());
        const Real dstRectW = isFullCopy ? std::max<Real>(0.0f, static_cast<Real>(dstMipW) - dstOffset.x()) : size.x();
        const Real dstRectH = isFullCopy
            ? std::max<Real>(0.0f, static_cast<Real>(dstMipH) - dstOffset.y())
            : ((dstMipH == 1 && size.y() == 0.0f) ? 1.0f : size.y());

        if (srcRectW <= 0.0f || srcRectH <= 0.0f || dstRectW <= 0.0f || dstRectH <= 0.0f)
        {
            T3D_LOG_ERROR(tag, "%s : effective copy size is zero !", func);
            return T3D_ERR_INVALID_PARAM;
        }

        if (srcOffset.x() + srcRectW > static_cast<Real>(srcMipW)
            || srcOffset.y() + srcRectH > static_cast<Real>(srcMipH)
            || dstOffset.x() + dstRectW > static_cast<Real>(dstMipW)
            || dstOffset.y() + dstRectH > static_cast<Real>(dstMipH))
        {
            T3D_LOG_ERROR(tag, "%s : copy rectangle exceeds mip bounds !", func);
            return T3D_ERR_OUT_OF_BOUND;
        }

        const bool sameResource = (srcMeta.pb != nullptr && srcMeta.pb == dstMeta.pb);
        const bool sameSubRange = sameResource
            && resolvedSrc.mipLevel == resolvedDst.mipLevel
            && (resolvedSrc.firstSlice < resolvedDst.firstSlice + resolvedDst.sliceCount)
            && (resolvedDst.firstSlice < resolvedSrc.firstSlice + resolvedSrc.sliceCount);
        if (sameSubRange)
        {
            T3D_LOG_ERROR(tag, "%s : source and destination overlap on the same subresource !", func);
            return T3D_ERR_INVALID_PARAM;
        }

        const bool isScaled = (srcRectW != dstRectW || srcRectH != dstRectH);
        const bool isCrossFormat = (!srcMeta.isWindow && !dstMeta.isWindow && srcMeta.format != dstMeta.format);
        if ((isScaled || isCrossFormat) && !dstMeta.canRenderTarget)
        {
            T3D_LOG_ERROR(tag, "%s : scaled or cross-format blit requires destination to be a RenderTexture or RenderWindow !", func);
            return T3D_ERR_INVALID_PARAM;
        }

        if ((isScaled || isCrossFormat) && sameResource)
        {
            T3D_LOG_ERROR(tag, "%s : scaled or cross-format blit cannot use the same texture as both source and destination !", func);
            return T3D_ERR_INVALID_PARAM;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void RHICapabilities::logFormatSupport(const char *tag) const
    {
        // 一个字母一位，不支持的位打 '-'，列宽固定方便在日志里对齐比较
        static const struct
        {
            uint32_t flag;
            char     letter;
        } kColumns[] =
        {
            { kFormatSupportTexture,         'T' },
            { kFormatSupportLinearFilter,    'F' },
            { kFormatSupportRenderTarget,    'R' },
            { kFormatSupportBlend,           'B' },
            { kFormatSupportMultisample,     'M' },
            { kFormatSupportDepthStencil,    'D' },
            { kFormatSupportUnorderedAccess, 'U' },
            { kFormatSupportTypedBuffer,     'Y' },
        };
        constexpr size_t kColumnCount = sizeof(kColumns) / sizeof(kColumns[0]);

        T3D_LOG_INFO(tag, "Pixel format support (T=texture F=linear filter R=render target B=blend "
            "M=multisample D=depth stencil U=UAV Y=typed buffer):");

        for (uint32_t i = 1; i < kPixelFormatCount; ++i)
        {
            char bits[kColumnCount + 1];
            for (size_t c = 0; c < kColumnCount; ++c)
            {
                bits[c] = (formatSupport[i] & kColumns[c].flag) != 0 ? kColumns[c].letter : '-';
            }
            bits[kColumnCount] = '\0';

            T3D_LOG_INFO(tag, "  %-26s %s", PixelFormatUtil::getName(static_cast<PixelFormat>(i)), bits);
        }
    }

    //--------------------------------------------------------------------------
}
