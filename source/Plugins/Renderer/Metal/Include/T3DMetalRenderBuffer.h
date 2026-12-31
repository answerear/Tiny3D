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

#ifndef __T3D_METAL_RENDER_BUFFER_H__
#define __T3D_METAL_RENDER_BUFFER_H__


#include "T3DMetalPrerequisites.h"
#include "Render/T3DVertexAttribute.h"

#include <vector>


namespace Tiny3D
{
    class MetalVertexDeclaration : public RHIVertexDeclaration
    {
    public:
        static MetalVertexDeclarationPtr create();

        ~MetalVertexDeclaration() override;

        void *getNativeObject() const override;

        void setAttributes(const VertexAttributes &attributes) { mAttributes = attributes; }

        const VertexAttributes &getAttributes() const { return mAttributes; }

    protected:
        MetalVertexDeclaration() = default;

        VertexAttributes mAttributes;
    };

    /// 纯 C++ 线性缓冲版本管理状态（供 VB / IB / CB 共用；ObjC 对象通过 MetalAssign/MetalRelease 持有）
    class MetalBufferVersionState
    {
    public:
        using ReleaseTokenFn = void (*)(void *token);

        MetalBufferVersionState() = default;
        ~MetalBufferVersionState();

        MetalBufferVersionState(const MetalBufferVersionState &) = delete;
        MetalBufferVersionState &operator=(const MetalBufferVersionState &) = delete;

        void *getNativeObject() const { return mNative; }
        size_t getNativeOffset() const { return mNativeOffset; }
        size_t getLogicalSize() const { return mLogicalSize; }
        uint64_t getVersion() const { return mVersion; }
        void *getPoolToken() const { return mPoolToken; }

        void setLogicalSize(size_t size) { mLogicalSize = size; }

        /// 原子式切换至新版本（沿用 MetalAssign / MetalRelease 管理原生缓冲并更新偏移、代次与池令牌）
        void switchVersion(void *nativeBuffer, size_t nativeOffset, void *poolToken, ReleaseTokenFn releaseFn);

        /// 原地写入时递增代次（仅在当前版本未被任何本帧或在途帧引用时调用）
        void bumpVersion() { ++mVersion; }

        /// 标记当前版本已被指定帧槽与代次使用
        void markUsedInSlot(uint32_t slotIndex, uint64_t slotGeneration);

        /// 查询指定帧槽记录的使用代次（0 表示未使用）
        uint64_t getUsedSlotGeneration(uint32_t slotIndex) const;

        /// 清空全部帧槽使用标记
        void clearUsedSlots();

    private:
        void releasePoolToken();

        void            *mNative {nullptr};
        size_t          mNativeOffset {0};
        size_t          mLogicalSize {0};
        uint64_t        mVersion {0};
        void            *mPoolToken {nullptr};
        ReleaseTokenFn  mReleaseTokenFn {nullptr};
        uint64_t        mUsedSlotGen[kMetalMaxFramesInFlight] {0};
    };

    class MetalVertexBuffer : public RHIVertexBuffer
    {
    public:
        static MetalVertexBufferPtr create();

        ~MetalVertexBuffer() override;

        void *getNativeObject() const override;

        void setNativeObject(void *buffer);

        size_t getNativeOffset() const { return mVersionState.getNativeOffset(); }
        size_t getLogicalSize() const { return mVersionState.getLogicalSize(); }
        void setLogicalSize(size_t size) { mVersionState.setLogicalSize(size); }
        uint64_t getVersion() const { return mVersionState.getVersion(); }
        MetalBufferVersionState &getVersionState() { return mVersionState; }
        const MetalBufferVersionState &getVersionState() const { return mVersionState; }

    protected:
        MetalVertexBuffer() = default;

        MetalBufferVersionState mVersionState;
    };

    class MetalIndexBuffer : public RHIIndexBuffer
    {
    public:
        static MetalIndexBufferPtr create();

        ~MetalIndexBuffer() override;

        void *getNativeObject() const override;

        void setNativeObject(void *buffer);

        size_t getNativeOffset() const { return mVersionState.getNativeOffset(); }
        size_t getLogicalSize() const { return mVersionState.getLogicalSize(); }
        void setLogicalSize(size_t size) { mVersionState.setLogicalSize(size); }
        uint64_t getVersion() const { return mVersionState.getVersion(); }
        MetalBufferVersionState &getVersionState() { return mVersionState; }
        const MetalBufferVersionState &getVersionState() const { return mVersionState; }

        void setIndexType(IndexType type) { mIndexType = type; }

        IndexType getIndexType() const { return mIndexType; }

    protected:
        MetalIndexBuffer() = default;

        MetalBufferVersionState mVersionState;
        IndexType               mIndexType {IndexType::E_IT_16BITS};
    };

    class MetalStructuredBuffer : public RHIStructuredBuffer
    {
    public:
        static MetalStructuredBufferPtr create();

        ~MetalStructuredBuffer() override;

        void *getNativeObject() const override;

        void setNativeObject(void *buffer);

        size_t getNativeOffset() const { return mVersionState.getNativeOffset(); }
        size_t getLogicalSize() const { return mVersionState.getLogicalSize(); }
        void setLogicalSize(size_t size) { mVersionState.setLogicalSize(size); }
        uint64_t getVersion() const { return mVersionState.getVersion(); }
        MetalBufferVersionState &getVersionState() { return mVersionState; }
        const MetalBufferVersionState &getVersionState() const { return mVersionState; }

        void *getCounterNative() const { return mCounterNative; }
        void setCounterNative(void *buffer);
        bool hasCounter() const { return mHasCounter; }
        void setHasCounter(bool hasCounter) { mHasCounter = hasCounter; }
        bool isAppendConsume() const { return mAppendConsume; }
        void setAppendConsume(bool appendConsume) { mAppendConsume = appendConsume; }
        bool hasUAVCounter() const { return mHasCounter || mAppendConsume; }

        StructuredBufferKind getKind() const { return mKind; }
        void setKind(StructuredBufferKind kind) { mKind = kind; }
        uint32_t getElementSize() const { return mElementSize; }
        void setElementSize(uint32_t size) { mElementSize = size; }
        uint32_t getElementCount() const { return mElementCount; }
        void setElementCount(uint32_t count) { mElementCount = count; }
        PixelFormat getFormat() const { return mFormat; }
        void setFormat(PixelFormat format) { mFormat = format; }

        bool isCounterWritten() const { return mCounterWritten; }
        void setCounterWritten(bool written) { mCounterWritten = written; }

    protected:
        MetalStructuredBuffer() = default;

        MetalBufferVersionState mVersionState;
        void                   *mCounterNative {nullptr};
        bool                    mHasCounter {false};
        bool                    mAppendConsume {false};
        bool                    mCounterWritten {false};
        StructuredBufferKind    mKind {StructuredBufferKind::kStructured};
        uint32_t                mElementSize {0};
        uint32_t                mElementCount {0};
        PixelFormat             mFormat {PixelFormat::E_PF_UNKNOWN};
    };

    class MetalConstantBuffer : public RHIConstantBuffer
    {
    public:
        static MetalConstantBufferPtr create();

        ~MetalConstantBuffer() override;

        void *getNativeObject() const override;

        void setNativeObject(void *buffer);

        size_t getNativeOffset() const { return mVersionState.getNativeOffset(); }
        size_t getLogicalSize() const { return mVersionState.getLogicalSize(); }
        void setLogicalSize(size_t size) { mVersionState.setLogicalSize(size); }
        uint64_t getVersion() const { return mVersionState.getVersion(); }
        MetalBufferVersionState &getVersionState() { return mVersionState; }
        const MetalBufferVersionState &getVersionState() const { return mVersionState; }

    protected:
        MetalConstantBuffer() = default;

        MetalBufferVersionState mVersionState;
    };

    /// 纹理在途帧访问跟踪器（供 updateTexture 判断 CPU 可写纹理是否存在未完成的 GPU 访问）
    class MetalTextureAccessTracker
    {
    public:
        void markUsedInSlot(uint32_t slotIndex, uint64_t slotGeneration);
        uint64_t getUsedSlotGeneration(uint32_t slotIndex) const;
        void clearUsedSlots();

    private:
        uint64_t mUsedSlotGen[kMetalMaxFramesInFlight] {0};
    };

    /// 纹理子资源 SRV 视图缓存键（保留完整未截位字段，避免 TextureSubresource::key() 截位碰撞）
    struct MetalTextureViewKey
    {
        uint64_t            resourceGeneration {0}; ///< 底层原生/Resolve 纹理替换代次
        uint32_t            targetSlot {0};         ///< 0 = 主原生纹理，1 = Resolve 纹理
        uint32_t            mtlTextureType {0};     ///< 目标视图 MTLTextureType 枚举值
        uint32_t            mtlPixelFormat {0};     ///< 目标视图 MTLPixelFormat 枚举值
        TextureSubresource  resolvedRange {};       ///< 展开后的完整范围（mipLevel, mipCount, firstSlice, sliceCount）

        bool operator==(const MetalTextureViewKey &other) const
        {
            return resourceGeneration == other.resourceGeneration
                && targetSlot == other.targetSlot
                && mtlTextureType == other.mtlTextureType
                && mtlPixelFormat == other.mtlPixelFormat
                && resolvedRange == other.resolvedRange;
        }
    };

    /// 纯 C++ 纹理子资源 SRV 视图缓存（ObjC 对象统一通过 MetalRetain / MetalRelease / MetalAssign 持有）
    class MetalTextureViewCache
    {
    public:
        MetalTextureViewCache() = default;
        ~MetalTextureViewCache();

        MetalTextureViewCache(const MetalTextureViewCache &) = delete;
        MetalTextureViewCache &operator=(const MetalTextureViewCache &) = delete;

        void *find(const MetalTextureViewKey &key) const;
        void insert(const MetalTextureViewKey &key, void *nativeView);
        void clear();

        /// 底层原生纹理或 Resolve 纹理替换/重建/Resize 时清空全部缓存视图并推进资源代次
        void onNativeReplaced();

        uint64_t getResourceGeneration() const { return mResourceGeneration; }
        size_t size() const { return mEntries.size(); }

    private:
        struct Entry
        {
            MetalTextureViewKey key {};
            void               *nativeView {nullptr};
        };

        std::vector<Entry>  mEntries;
        uint64_t            mResourceGeneration {1};
    };

    class MetalPixelBuffer1D : public RHIPixelBuffer1D
    {
    public:
        static MetalPixelBuffer1DPtr create();

        ~MetalPixelBuffer1D() override;

        void *getNativeObject() const override;

        void setNativeObject(void *texture);

        MetalTextureAccessTracker &getAccessTracker() { return mAccessTracker; }
        const MetalTextureAccessTracker &getAccessTracker() const { return mAccessTracker; }

        MetalTextureViewCache &getViewCache() { return mViewCache; }
        const MetalTextureViewCache &getViewCache() const { return mViewCache; }

    protected:
        MetalPixelBuffer1D() = default;

        void *mNative {nullptr};
        MetalTextureAccessTracker mAccessTracker;
        MetalTextureViewCache     mViewCache;
    };

    class MetalPixelBuffer2D : public RHIPixelBuffer2D
    {
    public:
        static MetalPixelBuffer2DPtr create();

        ~MetalPixelBuffer2D() override;

        void *getNativeObject() const override;

        void setNativeObject(void *texture);

        void *getResolveNative() const { return mResolveNative; }

        void setResolveNative(void *texture);

        void setSampleCount(uint32_t sampleCount) { mSampleCount = (sampleCount > 0) ? sampleCount : 1u; }
        uint32_t getSampleCount() const { return mSampleCount; }

        void setIsDepth(bool isDepth) { mIsDepth = isDepth; }
        bool isDepth() const { return mIsDepth; }

        void setShaderReadable(bool readable) { mShaderReadable = readable; }
        bool isShaderReadable() const { return mShaderReadable; }

        /// 每次向原纹理写入（渲染、清屏、拷贝等）时递增原版本，立即使旧 Resolve 失效
        void markNativeModified() { ++mNativeVersion; }

        /// Resolve 与当前原版本同步完成（StoreAndMultisampleResolve Pass 结束或独立 Resolve 完成）
        void markResolveSynced() { mResolveVersion = mNativeVersion; }

        /// 当前存在 Resolve 纹理且其版本落后于原多采样纹理时返回 true
        bool isResolveDirty() const { return mResolveNative != nullptr && mResolveVersion != mNativeVersion; }

        uint64_t getNativeVersion() const { return mNativeVersion; }
        uint64_t getResolveVersion() const { return mResolveVersion; }

        /// 记录或查询最近一次 resize 失败导致的 Core 描述与原生尺寸不一致状态
        void setDescNativeMismatch(bool mismatch, uint32_t expectedW = 0, uint32_t expectedH = 0)
        {
            mDescNativeMismatch = mismatch;
            mExpectedDescWidth = mismatch ? expectedW : 0u;
            mExpectedDescHeight = mismatch ? expectedH : 0u;
        }
        bool isDescNativeMismatch() const { return mDescNativeMismatch; }
        uint32_t getExpectedDescWidth() const { return mExpectedDescWidth; }
        uint32_t getExpectedDescHeight() const { return mExpectedDescHeight; }

        MetalTextureAccessTracker &getAccessTracker() { return mAccessTracker; }
        const MetalTextureAccessTracker &getAccessTracker() const { return mAccessTracker; }

        MetalTextureViewCache &getViewCache() { return mViewCache; }
        const MetalTextureViewCache &getViewCache() const { return mViewCache; }

    protected:
        MetalPixelBuffer2D() = default;

        void        *mNative {nullptr};
        void        *mResolveNative {nullptr};
        uint32_t     mSampleCount {1};
        bool         mIsDepth {false};
        bool         mShaderReadable {true};
        bool         mDescNativeMismatch {false};
        uint32_t     mExpectedDescWidth {0};
        uint32_t     mExpectedDescHeight {0};
        uint64_t     mNativeVersion {0};
        uint64_t     mResolveVersion {0};
        MetalTextureAccessTracker mAccessTracker;
        MetalTextureViewCache     mViewCache;
    };

    class MetalPixelBuffer3D : public RHIPixelBuffer3D
    {
    public:
        static MetalPixelBuffer3DPtr create();

        ~MetalPixelBuffer3D() override;

        void *getNativeObject() const override;

        void setNativeObject(void *texture);

        MetalTextureAccessTracker &getAccessTracker() { return mAccessTracker; }
        const MetalTextureAccessTracker &getAccessTracker() const { return mAccessTracker; }

        MetalTextureViewCache &getViewCache() { return mViewCache; }
        const MetalTextureViewCache &getViewCache() const { return mViewCache; }

    protected:
        MetalPixelBuffer3D() = default;

        void *mNative {nullptr};
        MetalTextureAccessTracker mAccessTracker;
        MetalTextureViewCache     mViewCache;
    };

    class MetalPixelBufferCubemap : public RHIPixelBufferCubemap
    {
    public:
        static MetalPixelBufferCubemapPtr create();

        ~MetalPixelBufferCubemap() override;

        void *getNativeObject() const override;

        void setNativeObject(void *texture);

        MetalTextureAccessTracker &getAccessTracker() { return mAccessTracker; }
        const MetalTextureAccessTracker &getAccessTracker() const { return mAccessTracker; }

        MetalTextureViewCache &getViewCache() { return mViewCache; }
        const MetalTextureViewCache &getViewCache() const { return mViewCache; }

    protected:
        MetalPixelBufferCubemap() = default;

        void *mNative {nullptr};
        MetalTextureAccessTracker mAccessTracker;
        MetalTextureViewCache     mViewCache;
    };
}


#endif    /*__T3D_METAL_RENDER_BUFFER_H__*/
