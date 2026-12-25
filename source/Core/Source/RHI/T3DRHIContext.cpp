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


#include "RHI/T3DRHIContext.h"
#include "T3DErrorDef.h"
#include "Render/T3DRenderTarget.h"
#include "Render/T3DConstantBuffer.h"
#include "Render/T3DVertexBuffer.h"
// #include "Render/T3DRenderWindow.h"
// #include "Render/T3DBlendState.h"
// #include "Render/T3DDepthStencilState.h"
// #include "Render/T3DRasterizerState.h"
// #include "Render/T3DSamplerState.h"
// #include "RHI/T3DRHIBlendState.h"
// #include "RHI/T3DRHIDepthStencilState.h"
// #include "RHI/T3DRHIRasterizerState.h"
// #include "RHI/T3DRHISamplerState.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    RHIContext::RHIContext()
        // : mIsWorldMatrixDirty(false)
        // , mIsViewMatrixDirty(false)
        // , mIsProjMatrixDirty(false)
        // , mRenderTarget(nullptr)
    {

    }

    //--------------------------------------------------------------------------
    
    RHIContext::~RHIContext()
    {

    }

    //--------------------------------------------------------------------------

    const Matrix4& RHIContext::getDepthRemapMatrix() const
    {
        return Matrix4::IDENTITY;
    }

    //--------------------------------------------------------------------------

    void RHIContext::setConstantBufferNoOverwriteDisabledForTesting(bool disable)
    {
        if (!mHardwareCBNoOverwriteCaptured)
        {
            mHardwareCBNoOverwrite = mCapabilities.supportsConstantBufferNoOverwrite;
            mHardwareCBNoOverwriteCaptured = true;
        }
        mCapabilities.supportsConstantBufferNoOverwrite = disable ? false : mHardwareCBNoOverwrite;
    }

    //--------------------------------------------------------------------------

    RHIQueryPtr RHIContext::createQuery(QueryType type)
    {
        T3D_ASSERT(!mCapabilities.supportsQuery(type));
        T3D_LOG_WARNING(LOG_TAG_RENDER, "createQuery : %s query is not supported by this RHI backend", getQueryTypeName(type));
        return nullptr;
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::beginQuery(RHIQuery *query)
    {
        // 后端不支持时 createQuery 不会返回对象，走到这里说明传了别的后端的查询
        T3D_LOG_ERROR(LOG_TAG_RENDER, "beginQuery is not supported by this RHI backend");
        return query == nullptr ? T3D_ERR_INVALID_PARAM : T3D_ERR_NOT_IMPLEMENT;
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::endQuery(RHIQuery *query)
    {
        T3D_LOG_ERROR(LOG_TAG_RENDER, "endQuery is not supported by this RHI backend");
        return query == nullptr ? T3D_ERR_INVALID_PARAM : T3D_ERR_NOT_IMPLEMENT;
    }

    //--------------------------------------------------------------------------

    QueryStatus RHIContext::resolveQuery(RHIQuery *query, QueryResult &result)
    {
        if (query == nullptr)
        {
            return QueryStatus::kInvalid;
        }
        return query->resolve(result);
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::setPredication(RHIQuery *query)
    {
        if (query == nullptr)
        {
            // 取消条件渲染在任何后端都是合法的空操作
            return T3D_OK;
        }
        T3D_RHI_UNSUPPORTED(supportsPredication);
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::setPSUnorderedAccessBuffers(uint32_t startSlot, const UnorderedAccessBuffers &buffers,
        const UAVInitialCounts &initialCounts, const TextureSubresources &subresources)
    {
        T3D_RHI_UNSUPPORTED(supportsPixelShaderUnorderedAccess);
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::clearUnorderedAccess(RenderBuffer *buffer, const uint32_t value[4])
    {
        (void)buffer;
        (void)value;
        T3D_RHI_UNSUPPORTED(supportsUnorderedAccess);
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::clearUnorderedAccess(RenderBuffer *buffer, const float value[4])
    {
        (void)buffer;
        (void)value;
        T3D_RHI_UNSUPPORTED(supportsUnorderedAccess);
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::clearColor(const ColorArray &colors)
    {
        for (uint32_t i = 0; i < static_cast<uint32_t>(colors.size()); ++i)
        {
            const TResult ret = clearColor(i, colors[i]);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::clearColorRect(uint32_t attachmentIndex, const ColorRGBA &color, const ClearRect &rect)
    {
        (void)attachmentIndex;
        (void)color;
        (void)rect;
        T3D_RHI_UNSUPPORTED(supportsClearColorRect);
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::setVSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        ConstantBuffers cbs(1, buffer);
        if (range.isDefault())
        {
            return setVSConstantBuffers(slot, cbs);
        }
        ConstantBufferRanges ranges(1, range);
        return setVSConstantBuffers(slot, cbs, ranges);
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::setPSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        ConstantBuffers cbs(1, buffer);
        if (range.isDefault())
        {
            return setPSConstantBuffers(slot, cbs);
        }
        ConstantBufferRanges ranges(1, range);
        return setPSConstantBuffers(slot, cbs, ranges);
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::setHSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        ConstantBuffers cbs(1, buffer);
        if (range.isDefault())
        {
            return setHSConstantBuffers(slot, cbs);
        }
        ConstantBufferRanges ranges(1, range);
        return setHSConstantBuffers(slot, cbs, ranges);
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::setDSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        ConstantBuffers cbs(1, buffer);
        if (range.isDefault())
        {
            return setDSConstantBuffers(slot, cbs);
        }
        ConstantBufferRanges ranges(1, range);
        return setDSConstantBuffers(slot, cbs, ranges);
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::setGSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        ConstantBuffers cbs(1, buffer);
        if (range.isDefault())
        {
            return setGSConstantBuffers(slot, cbs);
        }
        ConstantBufferRanges ranges(1, range);
        return setGSConstantBuffers(slot, cbs, ranges);
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::setCSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        ConstantBuffers cbs(1, buffer);
        if (range.isDefault())
        {
            return setCSConstantBuffers(slot, cbs);
        }
        ConstantBufferRanges ranges(1, range);
        return setCSConstantBuffers(slot, cbs, ranges);
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::setVertexBuffer(uint32_t slot, VertexBuffer *buffer, uint32_t stride, uint32_t offset)
    {
        VertexBuffers vbs(1, buffer);
        VertexStrides strides(1, stride);
        VertexOffsets offsets(1, offset);
        return setVertexBuffers(slot, vbs, strides, offsets);
    }

    //--------------------------------------------------------------------------

    DeviceLostInfo RHIContext::getDeviceLostInfo() const
    {
        std::lock_guard<std::mutex> lock(mDeviceLostMutex);
        return mDeviceLostInfo;
    }

    //--------------------------------------------------------------------------

    TResult RHIContext::checkDeviceLost()
    {
        return isDeviceLost() ? T3D_ERR_RENDER_DEVICE_LOST : T3D_OK;
    }

    //--------------------------------------------------------------------------

    bool RHIContext::consumePendingDeviceLost(DeviceLostInfo &outInfo)
    {
        if (!mDeviceLost.load(std::memory_order_acquire))
        {
            return false;
        }

        std::lock_guard<std::mutex> lock(mDeviceLostMutex);
        if (!mDeviceLostPendingDispatch)
        {
            return false;
        }

        outInfo = mDeviceLostInfo;
        mDeviceLostPendingDispatch = false;
        return true;
    }

    //--------------------------------------------------------------------------

    void RHIContext::reportDeviceLost(const DeviceLostInfo &info)
    {
        std::lock_guard<std::mutex> lock(mDeviceLostMutex);
        // 保留首次检测到的第一现场根因，避免后续级联失败覆盖原始信息或重复刷屏
        if (mDeviceLost.load(std::memory_order_relaxed))
        {
            return;
        }

        mDeviceLostInfo = info;
        if (mDeviceLostInfo.reason == DeviceLostReason::kNone)
        {
            mDeviceLostInfo.reason = DeviceLostReason::kUnknown;
        }
        mDeviceLostPendingDispatch = true;
        mDeviceLost.store(true, std::memory_order_release);

        T3D_LOG_ERROR(LOG_TAG_RENDER,
            "GPU device lost ! backend=[%s], op=[%s], reason=[%s], nativeCode=[0x%08llX] : %s",
            mDeviceLostInfo.backend.c_str(),
            mDeviceLostInfo.operation.c_str(),
            getDeviceLostReasonName(mDeviceLostInfo.reason),
            static_cast<unsigned long long>(static_cast<uint64_t>(mDeviceLostInfo.nativeCode)),
            mDeviceLostInfo.message.c_str());
    }

    //--------------------------------------------------------------------------

    void RHIContext::reportResourceCreationFailure(RHIResource *resource, TResult errorCode,
        const String &name, const String &message)
    {
        const TResult effectiveErr = T3D_FAILED(errorCode) ? errorCode : T3D_ERR_FAIL;
        RHIResource::ResourceType resType = RHIResource::ResourceType::kNone;
        if (resource != nullptr)
        {
            resType = resource->getResourceType();
            resource->setCreationState(RHIResource::CreationState::kFailed, effectiveErr);
        }

        {
            std::lock_guard<std::mutex> lock(mCreationFailureMutex);
            ResourceCreationFailure entry;
            entry.resourceType = resType;
            entry.errorCode = effectiveErr;
            entry.resourceName = name;
            entry.message = message;
            mPendingCreationFailures.push_back(std::move(entry));
        }

        mResourceCreationFailureCount.fetch_add(1, std::memory_order_release);

        T3D_LOG_ERROR(LOG_TAG_RENDER,
            "RHI resource creation failed ! type=[%u], name=[%s], error=[%d] : %s",
            static_cast<uint32_t>(resType),
            name.c_str(),
            static_cast<int>(effectiveErr),
            message.c_str());
    }

    //--------------------------------------------------------------------------

    bool RHIContext::consumeResourceCreationFailures(TArray<ResourceCreationFailure> &outFailures)
    {
        std::lock_guard<std::mutex> lock(mCreationFailureMutex);
        if (mPendingCreationFailures.empty())
        {
            return false;
        }
        outFailures.swap(mPendingCreationFailures);
        mPendingCreationFailures.clear();
        return true;
    }

    //--------------------------------------------------------------------------
}
