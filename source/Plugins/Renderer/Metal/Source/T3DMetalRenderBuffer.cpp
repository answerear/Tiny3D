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


#include "T3DMetalRenderBuffer.h"
#include "T3DMetalNative.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    MetalVertexDeclarationPtr MetalVertexDeclaration::create()
    {
        return T3D_NEW MetalVertexDeclaration();
    }

    MetalVertexDeclaration::~MetalVertexDeclaration()
    {
    }

    void *MetalVertexDeclaration::getNativeObject() const
    {
        return nullptr;
    }

    //--------------------------------------------------------------------------

    MetalBufferVersionState::~MetalBufferVersionState()
    {
        releasePoolToken();
        MetalRelease(mNative);
        mNativeOffset = 0;
        mLogicalSize = 0;
        clearUsedSlots();
    }

    void MetalBufferVersionState::releasePoolToken()
    {
        if (mPoolToken != nullptr && mReleaseTokenFn != nullptr)
        {
            void *token = mPoolToken;
            ReleaseTokenFn fn = mReleaseTokenFn;
            mPoolToken = nullptr;
            mReleaseTokenFn = nullptr;
            fn(token);
        }
        else
        {
            mPoolToken = nullptr;
            mReleaseTokenFn = nullptr;
        }
    }

    void MetalBufferVersionState::switchVersion(void *nativeBuffer, size_t nativeOffset,
        void *poolToken, ReleaseTokenFn releaseFn)
    {
        // 先保留新原生缓冲再释放旧缓冲与旧池令牌，确保切换原子性且不出现悬空指针
        void *oldToken = mPoolToken;
        ReleaseTokenFn oldReleaseFn = mReleaseTokenFn;

        MetalAssign(mNative, nativeBuffer);
        mNativeOffset = nativeOffset;
        mPoolToken = poolToken;
        mReleaseTokenFn = releaseFn;
        ++mVersion;
        clearUsedSlots();

        if (oldToken != nullptr && oldReleaseFn != nullptr)
        {
            oldReleaseFn(oldToken);
        }
    }

    void MetalBufferVersionState::markUsedInSlot(uint32_t slotIndex, uint64_t slotGeneration)
    {
        if (slotIndex < kMetalMaxFramesInFlight)
        {
            mUsedSlotGen[slotIndex] = slotGeneration;
        }
    }

    uint64_t MetalBufferVersionState::getUsedSlotGeneration(uint32_t slotIndex) const
    {
        if (slotIndex < kMetalMaxFramesInFlight)
        {
            return mUsedSlotGen[slotIndex];
        }
        return 0;
    }

    void MetalBufferVersionState::clearUsedSlots()
    {
        for (uint32_t i = 0; i < kMetalMaxFramesInFlight; ++i)
        {
            mUsedSlotGen[i] = 0;
        }
    }

    //--------------------------------------------------------------------------

    MetalVertexBufferPtr MetalVertexBuffer::create()
    {
        return T3D_NEW MetalVertexBuffer();
    }

    MetalVertexBuffer::~MetalVertexBuffer()
    {
    }

    void *MetalVertexBuffer::getNativeObject() const
    {
        return mVersionState.getNativeObject();
    }

    void MetalVertexBuffer::setNativeObject(void *buffer)
    {
        mVersionState.switchVersion(buffer, 0, nullptr, nullptr);
    }

    //--------------------------------------------------------------------------

    MetalIndexBufferPtr MetalIndexBuffer::create()
    {
        return T3D_NEW MetalIndexBuffer();
    }

    MetalIndexBuffer::~MetalIndexBuffer()
    {
    }

    void *MetalIndexBuffer::getNativeObject() const
    {
        return mVersionState.getNativeObject();
    }

    void MetalIndexBuffer::setNativeObject(void *buffer)
    {
        mVersionState.switchVersion(buffer, 0, nullptr, nullptr);
    }

    //--------------------------------------------------------------------------

    MetalStructuredBufferPtr MetalStructuredBuffer::create()
    {
        return T3D_NEW MetalStructuredBuffer();
    }

    MetalStructuredBuffer::~MetalStructuredBuffer()
    {
        MetalRelease(mCounterNative);
        mCounterNative = nullptr;
    }

    void *MetalStructuredBuffer::getNativeObject() const
    {
        return mVersionState.getNativeObject();
    }

    void MetalStructuredBuffer::setNativeObject(void *buffer)
    {
        mVersionState.switchVersion(buffer, 0, nullptr, nullptr);
    }

    void MetalStructuredBuffer::setCounterNative(void *buffer)
    {
        MetalAssign(mCounterNative, buffer);
    }

    //--------------------------------------------------------------------------

    MetalConstantBufferPtr MetalConstantBuffer::create()
    {
        return T3D_NEW MetalConstantBuffer();
    }

    MetalConstantBuffer::~MetalConstantBuffer()
    {
    }

    void *MetalConstantBuffer::getNativeObject() const
    {
        return mVersionState.getNativeObject();
    }

    void MetalConstantBuffer::setNativeObject(void *buffer)
    {
        mVersionState.switchVersion(buffer, 0, nullptr, nullptr);
    }

    //--------------------------------------------------------------------------

    void MetalTextureAccessTracker::markUsedInSlot(uint32_t slotIndex, uint64_t slotGeneration)
    {
        if (slotIndex < kMetalMaxFramesInFlight)
        {
            mUsedSlotGen[slotIndex] = slotGeneration;
        }
    }

    uint64_t MetalTextureAccessTracker::getUsedSlotGeneration(uint32_t slotIndex) const
    {
        if (slotIndex < kMetalMaxFramesInFlight)
        {
            return mUsedSlotGen[slotIndex];
        }
        return 0;
    }

    void MetalTextureAccessTracker::clearUsedSlots()
    {
        for (uint32_t i = 0; i < kMetalMaxFramesInFlight; ++i)
        {
            mUsedSlotGen[i] = 0;
        }
    }

    //--------------------------------------------------------------------------

    MetalTextureViewCache::~MetalTextureViewCache()
    {
        clear();
    }

    void *MetalTextureViewCache::find(const MetalTextureViewKey &key) const
    {
        for (const auto &entry : mEntries)
        {
            if (entry.key == key)
            {
                return entry.nativeView;
            }
        }
        return nullptr;
    }

    void MetalTextureViewCache::insert(const MetalTextureViewKey &key, void *nativeView)
    {
        if (nativeView == nullptr)
        {
            return;
        }
        for (auto &entry : mEntries)
        {
            if (entry.key == key)
            {
                MetalAssign(entry.nativeView, nativeView);
                return;
            }
        }
        Entry e;
        e.key = key;
        e.nativeView = MetalRetain(nativeView);
        mEntries.push_back(e);
    }

    void MetalTextureViewCache::clear()
    {
        for (auto &entry : mEntries)
        {
            MetalRelease(entry.nativeView);
        }
        mEntries.clear();
    }

    void MetalTextureViewCache::onNativeReplaced()
    {
        clear();
        ++mResourceGeneration;
    }

    //--------------------------------------------------------------------------

    MetalPixelBuffer1DPtr MetalPixelBuffer1D::create()
    {
        return T3D_NEW MetalPixelBuffer1D();
    }

    MetalPixelBuffer1D::~MetalPixelBuffer1D()
    {
        mViewCache.clear();
        MetalRelease(mNative);
    }

    void *MetalPixelBuffer1D::getNativeObject() const
    {
        return mNative;
    }

    void MetalPixelBuffer1D::setNativeObject(void *texture)
    {
        MetalAssign(mNative, texture);
        mViewCache.onNativeReplaced();
        mAccessTracker.clearUsedSlots();
    }

    //--------------------------------------------------------------------------

    MetalPixelBuffer2DPtr MetalPixelBuffer2D::create()
    {
        return T3D_NEW MetalPixelBuffer2D();
    }

    MetalPixelBuffer2D::~MetalPixelBuffer2D()
    {
        mViewCache.clear();
        MetalRelease(mResolveNative);
        MetalRelease(mNative);
    }

    void *MetalPixelBuffer2D::getNativeObject() const
    {
        return mNative;
    }

    void MetalPixelBuffer2D::setNativeObject(void *texture)
    {
        MetalAssign(mNative, texture);
        mNativeVersion = 0;
        mResolveVersion = 0;
        if (texture != nullptr)
        {
            mDescNativeMismatch = false;
            mExpectedDescWidth = 0;
            mExpectedDescHeight = 0;
        }
        mViewCache.onNativeReplaced();
        mAccessTracker.clearUsedSlots();
    }

    void MetalPixelBuffer2D::setResolveNative(void *texture)
    {
        const bool changed = (mResolveNative != texture);
        MetalAssign(mResolveNative, texture);
        mResolveVersion = 0;
        if (changed)
        {
            mViewCache.onNativeReplaced();
        }
    }

    //--------------------------------------------------------------------------

    MetalPixelBuffer3DPtr MetalPixelBuffer3D::create()
    {
        return T3D_NEW MetalPixelBuffer3D();
    }

    MetalPixelBuffer3D::~MetalPixelBuffer3D()
    {
        mViewCache.clear();
        MetalRelease(mNative);
    }

    void *MetalPixelBuffer3D::getNativeObject() const
    {
        return mNative;
    }

    void MetalPixelBuffer3D::setNativeObject(void *texture)
    {
        MetalAssign(mNative, texture);
        mViewCache.onNativeReplaced();
        mAccessTracker.clearUsedSlots();
    }

    //--------------------------------------------------------------------------

    MetalPixelBufferCubemapPtr MetalPixelBufferCubemap::create()
    {
        return T3D_NEW MetalPixelBufferCubemap();
    }

    MetalPixelBufferCubemap::~MetalPixelBufferCubemap()
    {
        mViewCache.clear();
        MetalRelease(mNative);
    }

    void *MetalPixelBufferCubemap::getNativeObject() const
    {
        return mNative;
    }

    void MetalPixelBufferCubemap::setNativeObject(void *texture)
    {
        MetalAssign(mNative, texture);
        mViewCache.onNativeReplaced();
        mAccessTracker.clearUsedSlots();
    }

    //--------------------------------------------------------------------------
}
