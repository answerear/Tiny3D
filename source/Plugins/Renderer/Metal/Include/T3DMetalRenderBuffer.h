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

    class MetalPixelBuffer1D : public RHIPixelBuffer1D
    {
    public:
        static MetalPixelBuffer1DPtr create();

        ~MetalPixelBuffer1D() override;

        void *getNativeObject() const override;

        void setNativeObject(void *texture);

        MetalTextureAccessTracker &getAccessTracker() { return mAccessTracker; }
        const MetalTextureAccessTracker &getAccessTracker() const { return mAccessTracker; }

    protected:
        MetalPixelBuffer1D() = default;

        void *mNative {nullptr};
        MetalTextureAccessTracker mAccessTracker;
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

        MetalTextureAccessTracker &getAccessTracker() { return mAccessTracker; }
        const MetalTextureAccessTracker &getAccessTracker() const { return mAccessTracker; }

    protected:
        MetalPixelBuffer2D() = default;

        void        *mNative {nullptr};
        void        *mResolveNative {nullptr};
        uint32_t     mSampleCount {1};
        bool         mIsDepth {false};
        bool         mShaderReadable {true};
        uint64_t     mNativeVersion {0};
        uint64_t     mResolveVersion {0};
        MetalTextureAccessTracker mAccessTracker;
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

    protected:
        MetalPixelBuffer3D() = default;

        void *mNative {nullptr};
        MetalTextureAccessTracker mAccessTracker;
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

    protected:
        MetalPixelBufferCubemap() = default;

        void *mNative {nullptr};
        MetalTextureAccessTracker mAccessTracker;
    };
}


#endif    /*__T3D_METAL_RENDER_BUFFER_H__*/
