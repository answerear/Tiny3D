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

#ifndef __T3D_TEXTURE_H__
#define __T3D_TEXTURE_H__


#include "Resource/T3DResource.h"
#include "Kernel/T3DConstant.h"
#include "Render/T3DRenderBufferDesc.h"
#include "Render/T3DRenderConstant.h"
#include "Render/T3DSamplerState.h"


namespace Tiny3D
{
    /**
     * \brief 纹理资源基类，保存采样器、预乘 alpha 和 CPU 访问许可
     * \remarks 像素缓冲由派生类持有。本类 map 通过活动 RHIContext 读回派生类的 PixelBuffer。
     */
    TCLASS()
    class T3D_ENGINE_API Texture : public Resource
    {
        TRTTI_ENABLE(Resource)
        TRTTI_FRIEND
        
    public:
        /// 默认析构，不释放采样器或像素缓冲
        ~Texture() override = default;

        /**
         * \brief 返回本资源的类型标识
         * \return Resource::Type::kTexture
         */
        Type getType() const override;

        /**
         * \brief 由派生类返回纹理维度
         * \return 派生类给出的 TEXTURE_TYPE
         */
        virtual TEXTURE_TYPE getTextureType() const = 0;

        /**
         * \brief 由派生类返回像素缓冲
         * \return 派生类持有的 PixelBuffer。尚未创建时可以为 nullptr
         */
        virtual PixelBuffer *getPixelBuffer() const = 0;

        /// 返回底层 RHI 纹理资源的创建就绪状态（kReady / kPending / kFailed）
        RHIResource::CreationState getCreationState() const;

        /// 返回底层 RHI 纹理资源创建失败错误码（未失败时为 T3D_OK）
        TResult getCreationError() const;

        /// 底层 RHI 纹理资源是否已完成 GPU 创建并就绪
        bool isReady() const;

        /// 底层 RHI 纹理资源是否仍在 RHI 线程队列中等待创建
        bool isPending() const;

        /// 底层 RHI 纹理资源是否已创建失败（仅在已加载但底层失败或缺失时返回 true）
        bool isCreationFailed() const;

        /// 检查异步 GPU 纹理资源是否已失效；失效后缓存不再复用
        bool isInvalidated() const override;

        /// 返回 mSamplerState。未设置时该引用的对象为 nullptr
        const SamplerStatePtr &getSamplerState() const { return mSamplerState; }

        /**
         * \brief 返回当前采样器的描述
         * \return mSamplerState 非空时返回 mSamplerState->getStateDesc()；为空时返回默认 SamplerDesc
         */
        TPROPERTY(RTTRFuncName="SamplerDesc", RTTRFuncType="getter")
        const SamplerDesc &getSamplerDesc() const
        {
            static const SamplerDesc kDefaultDesc;
            return (mSamplerState != nullptr) ? mSamplerState->getStateDesc() : kDefaultDesc;
        }

        /**
         * \brief 用 desc 的 CRC 作为键加载采样器并写入 mSamplerState
         * \param [in] desc : 传给 RenderStateManager::loadSamplerState 的描述
         * \note 已有采样器时对当前描述调用了 CRC::crc32，返回值没有写回，比较用的旧 CRC 保持 0。desc 的 CRC 为 0 时不替换；否则替换 mSamplerState
         */
        TPROPERTY(RTTRFuncName="SamplerDesc", RTTRFuncType="setter")
        void setSamplerDesc(const SamplerDesc &desc);

        /**
         * \brief 尝试应用采样器描述并返回底层 RHI 采样器是否创建成功
         * \param [in] desc : 目标采样器描述
         * \return 成功返回 true 并更新 mSamplerState；失败（如不支持的 Min/Max 归约模式或非法组合）返回 false 且保留原采样器
         */
        bool applySamplerDesc(const SamplerDesc &desc);

        /**
         * \brief mSamplerState 为空时写入一份线性、Clamp 的采样器
         * \remarks 已有采样器则直接返回。否则 MinFilter、MagFilter 为 kLinear，MipFilter 为 kNone，AddressU/V/W 为 kClamp，再调用 setSamplerDesc
         */
        void ensureDefaultSampler();

        /// 返回纹理创建时声明的用途（Usage::kImmutable / kStatic / kDynamic）
        Usage getUsage() const { return mUsage; }

        /// 是否允许从 CPU 通过 update() 写入数据（kStatic 或 kDynamic 返回 true）
        bool isUpdatable() const
        {
            return mUsage == Usage::kStatic || mUsage == Usage::kDynamic;
        }

        /**
         * \brief 是否保证跨后端支持局部子区域 / 非 mip0 / 非 slice0 更新
         * \return 仅 Usage::kStatic 返回 true
         * \remarks 可移植语义：D3D11 上 kDynamic 受 Map(WRITE_DISCARD) 限制仅支持整张 mip0/slice0；
         *          GL4 上 kDynamic 实际可局部更新，但上层应按最严约束书写。
         */
        bool supportsPartialUpdate() const
        {
            return mUsage == Usage::kStatic;
        }

        /// 返回 mCPUAccessMode，默认 kCPUNone
        uint32_t getCPUAccessMode() const { return mCPUAccessMode; }

        /**
         * \brief 将本纹理的全部、子区域或指定子资源拷贝（blit）到目标纹理
         * \param [in] dst : 目标纹理（不可为 nullptr 且须已创建像素缓冲）
         * \param [in] srcOffset : 源起始像素坐标，默认 (0, 0, 0)
         * \param [in] srcSize : 拷贝像素尺寸，全 0 表示整张所选 mip 区域（源与目标尺寸不同时自动线性缩放）
         * \param [in] dstOffset : 目标起始像素坐标，默认 (0, 0, 0)
         * \param [in] srcSubresource : 源子资源范围（mipLevel 与数组/Cube 面范围），默认整张纹理
         * \param [in] dstSubresource : 目标子资源范围（mipLevel 与数组/Cube 面范围），默认整张纹理
         * \return 成功返回 T3D_OK；资源或活动 RHI 上下文无效时返回 T3D_ERR_INVALID_POINTER
         * \remarks 与 Texture::update 一样可从主线程入队。支持 Cubemap 整张 6 面或单面带缩放/跨格式 blit。
         *          若紧接 map 做读回校验，建议与 map 同在 Application::onRender 中按「先 blitTo、后 map」顺序调用，以保证同一帧命令序可见。
         */
        TResult blitTo(Texture *dst,
            const Vector3 &srcOffset = Vector3::ZERO,
            const Vector3 &srcSize = Vector3::ZERO,
            const Vector3 &dstOffset = Vector3::ZERO,
            const TextureSubresource &srcSubresource = TextureSubresource(),
            const TextureSubresource &dstSubresource = TextureSubresource()) const;

        /**
         * \brief 在 GPU 侧按子资源与可选三维盒将本纹理精确拷贝到目标纹理（不缩放、不跨格式、不经渲染管线）
         * \param [in] dst : 目标纹理（不可为 nullptr 且不能为 Usage::kImmutable，格式与采样数须与本纹理一致）
         * \param [in] srcSubresource : 源子资源范围（mipLevel/mipCount、firstSlice/sliceCount），默认整张纹理
         * \param [in] dstSubresource : 目标子资源范围，默认整张纹理
         * \param [in] srcBox : 源子区域三维盒（全 0 表示整层；指定局部盒时要求 mipCount == 1，压缩格式须块对齐）
         * \param [in] dstX : 目标 X 纹素偏移
         * \param [in] dstY : 目标 Y 纹素偏移
         * \param [in] dstZ : 目标 Z 纹素偏移（仅 3D 纹理有效）
         * \return 成功返回 T3D_OK；资源或活动 RHI 上下文为空返回 T3D_ERR_INVALID_POINTER；其余同 RHIContext::copyTexture
         */
        TResult copyTo(Texture *dst,
            const TextureSubresource &srcSubresource = TextureSubresource(),
            const TextureSubresource &dstSubresource = TextureSubresource(),
            const TextureBox &srcBox = TextureBox(),
            uint32_t dstX = 0, uint32_t dstY = 0, uint32_t dstZ = 0) const;

        /**
         * \brief 让活动 RHI 上下文读回本纹理的一块区域
         * \param [in] region : 传给 RHIContext::map 的子区域
         * \return 没有像素缓冲、没有活动 RHI 上下文，或像素缓冲的 CPU 访问不含 kCPURead 时打错误日志并返回 ReadbackHandle::invalid()。否则返回 RHIContext::map 的票据
         * \remarks 检查的是 PixelBuffer::getCPUAccessMode，不是本对象的 mCPUAccessMode。RHIContext::map 只把 Copy 录进当前命令流
         */
        ReadbackHandle map(const ReadbackRegion &region);

        /**
         * \brief 让活动 RHI 上下文取出 map 的结果
         * \param [in] handle : 传给 RHIContext::unmap 的票据
         * \param [out] dst : 传给 RHIContext::unmap。接口约定由实现分配并填充，调用方负责 release()
         * \return 没有活动 RHI 上下文时打错误日志并返回 T3D_ERR_INVALID_POINTER。否则返回 RHIContext::unmap 的结果
         * \warning RHIContext::unmap 会阻塞等待 GPU
         */
        TResult unmap(ReadbackHandle handle, Buffer &dst);

        /**
         * \brief 从 CPU 更新本纹理指定 mip / slice 的全部或子区域像素数据
         * \param [in] mipLevel : 目标 mip 层级
         * \param [in] arraySlice : 目标数组切片（Cubemap 为 face 号，3D 纹理须为 0）
         * \param [in] box : 更新子区域（全 0 表示整层）
         * \param [in] data : CPU 源像素数据指针
         * \param [in] rowPitch : 源行距（字节），0 表示紧凑排列
         * \param [in] depthPitch : 源切片距（字节），0 表示紧凑排列
         * \return 像素缓冲或活动 RHI 上下文为空时返回 T3D_ERR_INVALID_POINTER；否则转发 RHIContext::updateTexture 的结果
         */
        TResult update(uint32_t mipLevel, uint32_t arraySlice, const TextureBox &box,
            const void *data, uint32_t rowPitch = 0, uint32_t depthPitch = 0);

        /// 返回 mPremultipliedAlpha，默认 false
        TPROPERTY(RTTRFuncName="PremultipliedAlpha", RTTRFuncType="getter")
        bool isPremultipliedAlpha() const { return mPremultipliedAlpha; }

        /// 把 value 写入 mPremultipliedAlpha
        TPROPERTY(RTTRFuncName="PremultipliedAlpha", RTTRFuncType="setter")
        void setPremultipliedAlpha(bool value) { mPremultipliedAlpha = value; }
        
    private:
        /// RTTR 默认构造，名称传空字符串
        Texture() : Texture("") {}
        
    protected:
        /**
         * \brief 用名称构造纹理
         * \param [in] name : 传给 Resource 的名称
         * \remarks 不创建采样器。mSamplerState 保持 nullptr，mPremultipliedAlpha 为 false，mCPUAccessMode 为 kCPUNone
         */
        Texture(const String &name);
        
        /**
         * \brief 复制预乘 alpha 和 CPU 访问许可
         * \param [in] src : 静态转换成 const Texture* 后读取上述两个字段
         * \remarks 先调用 Resource::cloneProperties（新 UUID，并复制名称、文件名、状态和完成回调）。不复制 mSamplerState
         */
        void cloneProperties(const Resource * const src) override;

    protected:
        /// 采样器。默认 nullptr。cloneProperties 不复制它
        SamplerStatePtr     mSamplerState {nullptr};
        /// 预乘 alpha 标志。默认 false。cloneProperties 会复制
        bool                mPremultipliedAlpha {false};
        /**
         * \brief 创建时写入的缓冲用途（默认 Usage::kImmutable）
         */
        Usage               mUsage {Usage::kImmutable};
        /**
         * \brief 创建时写入的 CPU 访问许可（CPUAccessMode 组合）
         * \remarks Texture::map 看的是 PixelBuffer 上的访问模式。map 拒绝时的日志说明：kCPURead 不会把资源变成 STAGING。
         */
        uint32_t            mCPUAccessMode {kCPUNone};
    };

    /**
     * \brief 一维纹理。描述里的 arraySize 固定写成 1
     */
    TCLASS()
    class T3D_ENGINE_API Texture1D : public Texture
    {
        TRTTI_ENABLE(Texture)
        TRTTI_FRIEND

    public:
        /**
         * \brief 构造 Texture1D，不在这里创建 PixelBuffer
         * \param [in] name : 纹理名称
         * \param [in] width : 写入描述的宽度
         * \param [in] format : 写入描述的像素格式
         * \param [in] mipmaps : 写入描述的 mip 级数
         * \param [in] data : 浅拷贝进描述的 Buffer，只复制 Data 指针和 DataSize
         * \param [in] usage : 缓冲用途，默认 Usage::kImmutable
         * \param [in] accMode : CPU 访问许可，默认 kCPUNone
         * \return 新建对象的智能指针
         */
        static Texture1DPtr create(const String &name, uint32_t width, PixelFormat format, uint32_t mipmaps, const Buffer &data, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);

        /**
         * \brief 释放尚未交给 PixelBuffer 的 CPU 像素
         * \remarks mPixelBuffer 非空且双方 Data 指针相同则不释放，避免和 PixelBuffer 析构重复释放。否则调用描述里 Buffer 的 release()
         */
        ~Texture1D() override;

        /**
         * \brief 返回一维纹理类型
         * \return TEXTURE_TYPE::TT_1D
         */
        TEXTURE_TYPE getTextureType() const override;

        /// 返回描述里的 Data，未设置时为 nullptr
        const uint8_t * const getData() const { return mDesc.buffer.Data; }

        /// 返回描述里的 DataSize
        size_t getDataSize() const { return mDesc.buffer.DataSize; }

        /// 返回描述里的宽度
        TPROPERTY(RTTRFuncName="Width", RTTRFuncType="getter")
        uint32_t getWidth() const { return mDesc.width; }

        /// 返回描述里的像素格式
        TPROPERTY(RTTRFuncName="Format", RTTRFuncType="getter")
        PixelFormat getPixelFormat() const { return mDesc.format; }

        /// 返回描述里的 mip 级数
        TPROPERTY(RTTRFuncName="Mipmaps", RTTRFuncType="getter")
        uint32_t getMipmaps() const { return mDesc.mipmaps; }

        /**
         * \brief 返回一维像素缓冲
         * \return mPixelBuffer。onCreate / onLoad 之前，或 loadPixelBuffer1D 得到空指针时为 nullptr
         */
        PixelBuffer *getPixelBuffer() const override;

    private:
        /// RTTR 默认构造，名称传空字符串
        Texture1D() : Texture("") {}
        
    protected:
        /**
         * \brief 填充一维描述
         * \param [in] name : 传给 Texture 的名称
         * \param [in] width : 写入 mDesc.width
         * \param [in] format : 写入 mDesc.format
         * \param [in] mipmaps : 写入 mDesc.mipmaps
         * \param [in] data : 浅拷贝到 mDesc.buffer
         * \param [in] usage : 写入 mUsage，默认 Usage::kImmutable
         * \param [in] accMode : 写入 mCPUAccessMode，默认 kCPUNone
         * \remarks 同时把 mDesc.arraySize 写成 1
         */
        Texture1D(const String &name, uint32_t width, PixelFormat format, uint32_t mipmaps, const Buffer &data, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);
        
        /**
         * \brief 按当前描述新建 Texture1D，并复制预乘 alpha 与 CPU 访问许可
         * \return 新对象。create 不调用 onCreate，因此新对象的 mPixelBuffer 为空。像素 Data 指针与源对象共用
         */
        ResourcePtr clone() const override;

        /**
         * \brief 调用基类 onCreate，再加载一维像素缓冲
         * \return Texture::onCreate 的结果。基类把状态设为已加载并返回 T3D_OK。loadPixelBuffer1D 返回空时仍返回该结果
         * \remarks 像素缓冲使用 MemoryType::kVRAM、Usage::kImmutable、CPUAccessMode::kCPUNone，不用 mCPUAccessMode。非空时 setDebugName 为资源名
         */
        TResult onCreate() override;

        /**
         * \brief 调用基类 onLoad，再加载一维像素缓冲
         * \param [in] archive : 只传给 Texture::onLoad
         * \return Texture::onLoad 的结果。像素缓冲为空时也不改这个返回值
         * \remarks 加载参数与 onCreate 相同：kVRAM、kImmutable、kCPUNone
         */
        TResult onLoad(Archive *archive) override;

        /// 把 width 写入 mDesc.width
        TPROPERTY(RTTRFuncName="Width", RTTRFuncType="setter")
        void setWidth(uint32_t width) { mDesc.width = width; }

        /// 把 format 写入 mDesc.format
        TPROPERTY(RTTRFuncName="Format", RTTRFuncType="setter")
        void setPixelFormat(PixelFormat format) { mDesc.format = format; }
        
        /// 把 mipmaps 写入 mDesc.mipmaps
        TPROPERTY(RTTRFuncName="Mipmaps", RTTRFuncType="setter")
        void setMipmaps(uint32_t mipmaps) { mDesc.mipmaps = mipmaps; }

        /// 返回 mDesc.buffer 的常量引用
        TPROPERTY(RTTRFuncName="Data", RTTRFuncType="getter")
        const Buffer &getBuffer() const { return mDesc.buffer; }

        /**
         * \brief 替换描述里的像素缓冲
         * \param [in] data : 浅拷贝到 mDesc.buffer 的 Buffer
         * \remarks Data 指针与现有缓冲不同时，先 release 旧缓冲
         */
        TPROPERTY(RTTRFuncName="Data", RTTRFuncType="setter")
        void setBuffer(const Buffer &data);

    protected:
        /// 一维像素描述。arraySize 在构造时写成 1
        PixelBuffer1DDesc   mDesc {};
        /// 一维 GPU 缓冲。onCreate / onLoad 之前为 nullptr
        PixelBuffer1DPtr    mPixelBuffer {nullptr};
    };

    /**
     * \brief 二维纹理。可用原始 Buffer 或 Image 填像素，arraySize 初始为 1
     */
    TCLASS()
    class T3D_ENGINE_API Texture2D : public Texture
    {
        TRTTI_ENABLE(Texture)
        TRTTI_FRIEND

    public:
        /**
         * \brief 用 Buffer 构造 Texture2D，不在这里创建 PixelBuffer
         * \param [in] name : 纹理名称
         * \param [in] width : 写入描述的宽度
         * \param [in] height : 写入描述的高度
         * \param [in] format : 写入描述的像素格式
         * \param [in] mipmaps : 写入描述的 mip 级数
         * \param [in] MSAACount : 写入 sampleDesc.Count
         * \param [in] MSAAQuality : 写入 sampleDesc.Quality
         * \param [in] data : 浅拷贝进描述的 Buffer
         * \param [in] usage : 写入 mUsage，默认 Usage::kImmutable
         * \param [in] accMode : 写入 mCPUAccessMode，默认 kCPUNone。本重载把 shaderReadable 固定传 false
         * \return 新建对象的智能指针
         */
        static Texture2DPtr create(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);

        /**
         * \brief 从 Image 构造 Texture2D，不在这里创建 PixelBuffer
         * \param [in] name : 纹理名称
         * \param [in] image : 源 Image。构造函数断言它非空
         * \param [in] mipmaps : 写入描述的 mip 级数
         * \param [in] MSAACount : 写入 sampleDesc.Count
         * \param [in] MSAAQuality : 写入 sampleDesc.Quality
         * \param [in] usage : 写入 mUsage，默认 Usage::kImmutable
         * \param [in] accMode : 写入 mCPUAccessMode，默认 kCPUNone。本重载把 shaderReadable 固定传 false
         * \return 新建对象的智能指针
         * \remarks 像素经 Buffer::setData 拷贝，并另外持有该 Image 的智能指针。不读取 Image 的预乘 alpha
         */
        static Texture2DPtr create(const String &name, Image *image, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);

        /**
         * \brief 释放尚未交给 PixelBuffer 的 CPU 像素
         * \remarks 判定方式与 Texture1D 相同：mPixelBuffer 已持有同一 Data 指针时不 release
         */
        ~Texture2D() override;

        /**
         * \brief 返回二维纹理类型
         * \return TEXTURE_TYPE::TT_2D
         */
        TEXTURE_TYPE getTextureType() const override;

        /// 返回描述里的 Data，未设置时为 nullptr
        const uint8_t * const getData() const { return mDesc.buffer.Data; }

        /// 返回描述里的 DataSize
        size_t getDataSize() const { return mDesc.buffer.DataSize; }

        /// 返回描述里的宽度
        TPROPERTY(RTTRFuncName="Width", RTTRFuncType="getter")
        uint32_t getWidth() const { return mDesc.width; }

        /// 返回描述里的高度
        TPROPERTY(RTTRFuncName="Height", RTTRFuncType="getter")
        uint32_t getHeight() const { return mDesc.height; }

        /// 返回描述里的像素格式
        TPROPERTY(RTTRFuncName="Format", RTTRFuncType="getter")
        PixelFormat getPixelFormat() const { return mDesc.format; }

        /// 返回描述里的 mip 级数
        TPROPERTY(RTTRFuncName="Mipmaps", RTTRFuncType="getter")
        uint32_t getMipmaps() const { return mDesc.mipmaps; }

        /// 返回描述里的 sampleDesc
        TPROPERTY(RTTRFuncName="MSAA", RTTRFuncType="getter")
        const MultisamplerDesc &getMSAADesc() const { return mDesc.sampleDesc; }

        /**
         * \brief 返回二维像素缓冲
         * \return mPixelBuffer。onCreate / onLoad 之前，或 loadPixelBuffer2D 得到空指针时为 nullptr
         */
        PixelBuffer *getPixelBuffer() const override;
        
    protected:
        /// RTTR 默认构造，名称传空字符串
        Texture2D() : Texture("") {}
        
        /**
         * \brief 用 Buffer 填充二维描述
         * \param [in] name : 传给 Texture 的名称
         * \param [in] width : 写入 mDesc.width
         * \param [in] height : 写入 mDesc.height
         * \param [in] format : 写入 mDesc.format
         * \param [in] mipmaps : 写入 mDesc.mipmaps
         * \param [in] MSAACount : 写入 sampleDesc.Count
         * \param [in] MSAAQuality : 写入 sampleDesc.Quality
         * \param [in] data : 浅拷贝到 mDesc.buffer
         * \param [in] shaderReadable : 写入 mDesc.shaderReadable，默认 false
         * \param [in] accMode : 写入 mCPUAccessMode，默认 kCPUNone
         * \remarks mDesc.arraySize 写成 1
         */
        Texture2D(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, bool shaderReadable = false, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);

        /**
         * \brief 从 Image 的宽高、格式和像素填充二维描述
         * \param [in] name : 传给 Texture 的名称
         * \param [in] image : 源 Image。函数开头断言非空，随后读宽、高、格式、像素和字节数
         * \param [in] mipmaps : 写入 mDesc.mipmaps
         * \param [in] MSAACount : 写入 sampleDesc.Count
         * \param [in] MSAAQuality : 写入 sampleDesc.Quality
         * \param [in] shaderReadable : 写入 mDesc.shaderReadable，默认 false
         * \param [in] usage : 写入 mUsage，默认 Usage::kImmutable
         * \param [in] accMode : 写入 mCPUAccessMode，默认 kCPUNone
         * \remarks setData 在容量不足时重新分配并 memcpy。mImage 持有这份 Image。arraySize 写成 1
         */
        Texture2D(const String &name, Image *image, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, bool shaderReadable = false, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);
        
        /**
         * \brief 用 Buffer 那条 create 新建 Texture2D，并复制预乘 alpha 与 CPU 访问许可
         * \return 新对象。create 把 shaderReadable 固定为 false，且不调用 onCreate，mPixelBuffer 为空。不复制 mImage。像素 Data 指针与源对象共用
         */
        ResourcePtr clone() const override;

        /**
         * \brief 调用基类 onCreate，再加载二维像素缓冲
         * \return Texture::onCreate 的结果。loadPixelBuffer2D 返回空时仍返回该结果
         * \remarks 使用 kVRAM、kImmutable 和 mCPUAccessMode。缓冲非空时 setDebugName。mDesc.shaderReadable 为 true 时再调用 ensureDefaultSampler
         */
        TResult onCreate() override;

        /**
         * \brief 调用基类 onLoad，再加载二维像素缓冲
         * \param [in] archive : 只传给 Texture::onLoad
         * \return Texture::onLoad 的结果。像素缓冲为空时也不改这个返回值
         * \remarks 加载参数与 onCreate 相同，但不调用 ensureDefaultSampler
         */
        TResult onLoad(Archive *archive) override;

        /**
         * \brief 调用基类 onUnload，并丢掉持有的 Image
         * \return Texture::onUnload 的结果。基类失败时不改 mImage
         * \remarks 基类成功后把 mImage 置为 nullptr。不释放 mDesc.buffer，也不清空 mPixelBuffer
         */
        TResult onUnload() override;

        /// 把 width 写入 mDesc.width
        TPROPERTY(RTTRFuncName="Width", RTTRFuncType="setter")
        void setWidth(uint32_t width) { mDesc.width = width; }

        /// 把 height 写入 mDesc.height
        TPROPERTY(RTTRFuncName="Height", RTTRFuncType="setter")
        void setHeight(uint32_t height) { mDesc.height = height; }

        /// 把 format 写入 mDesc.format
        TPROPERTY(RTTRFuncName="Format", RTTRFuncType="setter")
        void setPixelFormat(PixelFormat format) { mDesc.format = format; }

        /// 把 mipmaps 写入 mDesc.mipmaps
        TPROPERTY(RTTRFuncName="Mipmaps", RTTRFuncType="setter")
        void setMipmaps(uint32_t mipmaps) { mDesc.mipmaps = mipmaps; }

        /// 把 desc 赋给 mDesc.sampleDesc
        TPROPERTY(RTTRFuncName="MSAA", RTTRFuncType="setter")
        void setMSAADesc(const MultisamplerDesc &desc) { mDesc.sampleDesc = desc; }

        /// 返回 mDesc.buffer 的常量引用
        TPROPERTY(RTTRFuncName="Data", RTTRFuncType="getter")
        const Buffer &getBuffer() const { return mDesc.buffer; }

        /**
         * \brief 替换描述里的像素缓冲
         * \param [in] data : 浅拷贝到 mDesc.buffer 的 Buffer
         * \remarks Data 指针与现有缓冲不同时，先 release 旧缓冲
         */
        TPROPERTY(RTTRFuncName="Data", RTTRFuncType="setter")
        void setBuffer(const Buffer &data);

    protected:
        /// 二维像素描述。构造时 arraySize 写成 1
        PixelBuffer2DDesc   mDesc {};
        /// 二维 GPU 缓冲。onCreate / onLoad 之前为 nullptr
        PixelBuffer2DPtr    mPixelBuffer {nullptr};
        /// 从 Image 构造时持有的源图像。onUnload 成功后置为 nullptr
        ImagePtr            mImage {nullptr};
    };

    /**
     * \brief 二维纹理数组。构造时把层数写进 mDesc.arraySize，GPU 创建走 Texture2D
     */
    TCLASS()
    class T3D_ENGINE_API Texture2DArray : public Texture2D
    {
        TRTTI_ENABLE(Texture2D)
        TRTTI_FRIEND

    public:
        /**
         * \brief 构造 Texture2DArray，不在这里创建 PixelBuffer
         * \param [in] name : 纹理名称
         * \param [in] width : 单层宽度
         * \param [in] height : 单层高度
         * \param [in] format : 像素格式
         * \param [in] arraySize : 原样写入 mDesc.arraySize，不乘任何系数
         * \param [in] mipmaps : mip 级数
         * \param [in] MSAACount : MSAA 采样数
         * \param [in] MSAAQuality : MSAA 质量
         * \param [in] data : 浅拷贝进描述的 Buffer
         * \return 新建对象的智能指针
         * \remarks 基类 Texture2D 构造先把 arraySize 写成 1、shaderReadable 写成 false、CPU 访问写成 kCPUNone，本类构造再覆盖 arraySize
         */
        static Texture2DArrayPtr create(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t arraySize, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);

        /**
         * \brief 返回二维数组类型
         * \return TEXTURE_TYPE::TT_2D_ARRAY
         */
        TEXTURE_TYPE getTextureType() const override;

        /// 返回 mDesc.arraySize
        TPROPERTY(RTTRFuncName="ArraySize", RTTRFuncType="getter")
        uint32_t getArraySize() const { return mDesc.arraySize; }
        
    private:
        /// RTTR 默认构造
        Texture2DArray() {};
        
    protected:
        /**
         * \brief 先按二维纹理构造，再写入层数
         * \param [in] name : 传给 Texture2D 的名称
         * \param [in] width : 单层宽度
         * \param [in] height : 单层高度
         * \param [in] format : 像素格式
         * \param [in] arraySize : 覆盖 mDesc.arraySize
         * \param [in] mipmaps : mip 级数
         * \param [in] MSAACount : MSAA 采样数
         * \param [in] MSAAQuality : MSAA 质量
         * \param [in] data : 浅拷贝给 Texture2D
         */
        Texture2DArray(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t arraySize, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);
        
        /**
         * \brief 按当前层数和描述新建 Texture2DArray，并复制预乘 alpha 与 CPU 访问许可
         * \return 新对象。create 不调用 onCreate。像素 Data 指针与源对象共用
         */
        ResourcePtr clone() const override;

        /**
         * \brief 转调 Texture2D::onCreate
         * \return Texture2D::onCreate 的结果。当前基类在像素缓冲为空时仍返回 T3D_OK
         */
        TResult onCreate() override;

        /**
         * \brief 转调 Texture2D::onLoad
         * \param [in] archive : 传给 Texture2D::onLoad
         * \return Texture2D::onLoad 的结果
         */
        TResult onLoad(Archive *archive) override;

        /// 把 arraySize 写入 mDesc.arraySize
        TPROPERTY(RTTRFuncName="ArraySize", RTTRFuncType="setter")
        void setArraySize(uint32_t arraySize) { mDesc.arraySize = arraySize; }
    };

    /**
     * \brief 三维纹理。onCreate 与 onLoad 不创建 PixelBuffer
     */
    TCLASS()
    class T3D_ENGINE_API Texture3D : public Texture
    {
        TRTTI_ENABLE(Texture)
        TRTTI_FRIEND

    public:
        /**
         * \brief 构造 Texture3D，不创建 PixelBuffer
         * \param [in] name : 纹理名称
         * \param [in] width : 写入描述的宽度
         * \param [in] height : 写入描述的高度
         * \param [in] depth : 写入描述的深度
         * \param [in] format : 写入描述的像素格式
         * \param [in] mipmaps : 写入描述的 mip 级数
         * \param [in] data : 浅拷贝进描述的 Buffer
         * \return 新建对象的智能指针
         */
        static Texture3DPtr create(const String &name, uint32_t width, uint32_t height, uint32_t depth, PixelFormat format, uint32_t mipmaps, const Buffer &data, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);

        /**
         * \brief 释放尚未交给 PixelBuffer 的 CPU 像素
         * \remarks 判定方式与 Texture1D 相同。当前 onCreate / onLoad 不创建 mPixelBuffer，因此析构会 release 描述里的缓冲
         */
        ~Texture3D() override;

        /**
         * \brief 返回三维纹理类型
         * \return TEXTURE_TYPE::TT_3D
         */
        TEXTURE_TYPE getTextureType() const override;

        /// 返回描述里的 Data，未设置时为 nullptr
        const uint8_t * const getData() const { return mDesc.buffer.Data; }

        /// 返回描述里的 DataSize
        size_t getDataSize() const { return mDesc.buffer.DataSize; }

        /// 返回描述里的宽度
        TPROPERTY(RTTRFuncName="Width", RTTRFuncType="getter")
        uint32_t getWidth() const { return mDesc.width; }

        /// 返回描述里的高度
        TPROPERTY(RTTRFuncName="Height", RTTRFuncType="getter")
        uint32_t getHeight() const { return mDesc.height; }

        /// 返回描述里的深度
        TPROPERTY(RTTRFuncName="Depth", RTTRFuncType="getter")
        uint32_t getDepth() const { return mDesc.depth; }

        /// 返回描述里的像素格式
        TPROPERTY(RTTRFuncName="Format", RTTRFuncType="getter")
        PixelFormat getPixelFormat() const { return mDesc.format; }

        /// 返回描述里的 mip 级数
        TPROPERTY(RTTRFuncName="Mipmaps", RTTRFuncType="getter")
        uint32_t getMipmaps() const { return mDesc.mipmaps; }

        /**
         * \brief 返回三维像素缓冲
         * \return mPixelBuffer。当前 onCreate 与 onLoad 都不给它赋值，因此保持 nullptr
         */
        PixelBuffer *getPixelBuffer() const override;
        
    private:
        /// RTTR 默认构造，名称传空字符串
        Texture3D() : Texture("") {}
        
    protected:
        /**
         * \brief 填充三维描述
         * \param [in] name : 传给 Texture 的名称
         * \param [in] width : 写入 mDesc.width
         * \param [in] height : 写入 mDesc.height
         * \param [in] depth : 写入 mDesc.depth
         * \param [in] format : 写入 mDesc.format
         * \param [in] mipmaps : 写入 mDesc.mipmaps
         * \param [in] data : 浅拷贝到 mDesc.buffer
         */
        Texture3D(const String &name, uint32_t width, uint32_t height, uint32_t depth, PixelFormat format, uint32_t mipmaps, const Buffer &data, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);
        
        /**
         * \brief 按当前描述新建 Texture3D，并复制预乘 alpha 与 CPU 访问许可
         * \return 新对象。create 不调用 onCreate。像素 Data 指针与源对象共用
         */
        ResourcePtr clone() const override;

        /**
         * \brief 只调用 Texture::onCreate
         * \return 基类结果。基类把状态设为已加载并返回 T3D_OK。不创建 mPixelBuffer
         */
        TResult onCreate() override;

        /**
         * \brief 只调用 Texture::onLoad
         * \param [in] archive : 传给 Texture::onLoad
         * \return 基类结果。不创建 mPixelBuffer
         */
        TResult onLoad(Archive *archive) override;

        /// 把 width 写入 mDesc.width
        TPROPERTY(RTTRFuncName="Width", RTTRFuncType="setter")
        void setWidth(uint32_t width) { mDesc.width = width; }

        /// 把 height 写入 mDesc.height
        TPROPERTY(RTTRFuncName="Height", RTTRFuncType="setter")
        void setHeight(uint32_t height) { mDesc.height = height; }

        /// 把 depth 写入 mDesc.depth
        TPROPERTY(RTTRFuncName="Depth", RTTRFuncType="setter")
        void setDepth(uint32_t depth) { mDesc.depth = depth; }
        
        /// 把 format 写入 mDesc.format
        TPROPERTY(RTTRFuncName="Format", RTTRFuncType="setter")
        void setPixelFormat(PixelFormat format) { mDesc.format = format; }

        /// 把 mipmaps 写入 mDesc.mipmaps
        TPROPERTY(RTTRFuncName="Mipmaps", RTTRFuncType="setter")
        void setMipmaps(uint32_t mipmaps) { mDesc.mipmaps = mipmaps; }

        /// 返回 mDesc.buffer 的常量引用
        TPROPERTY(RTTRFuncName="Data", RTTRFuncType="getter")
        const Buffer &getBuffer() const { return mDesc.buffer; }

        /**
         * \brief 替换描述里的像素缓冲
         * \param [in] data : 浅拷贝到 mDesc.buffer 的 Buffer
         * \remarks Data 指针与现有缓冲不同时，先 release 旧缓冲
         */
        TPROPERTY(RTTRFuncName="Data", RTTRFuncType="setter")
        void setBuffer(const Buffer &data);

    protected:
        /// 三维像素描述。当前 onCreate / onLoad 不据此创建 GPU 缓冲
        PixelBuffer3DDesc   mDesc {};
        /// 三维 GPU 缓冲。当前创建和加载路径都不赋值，保持 nullptr
        PixelBuffer3DPtr    mPixelBuffer {nullptr};
    };

    /**
     * \brief 立方体贴图。GPU 缓冲放在 mCubePixelBuffer，不走 Texture2D 的 mPixelBuffer
     * \remarks 像素按连续的 6 个面存放。引擎面序是 +X、-X、+Y、-Y、+Z、-Z。
     */
    TCLASS()
    class T3D_ENGINE_API Cubemap : public Texture2D
    {
        TRTTI_ENABLE(Texture2D)
        TRTTI_FRIEND

    public:
        /// 面数，值为 6
        static constexpr uint32_t FACE_COUNT = 6;

        /**
         * \brief 构造 Cubemap，不在这里创建 PixelBuffer
         * \param [in] name : 纹理名称
         * \param [in] width : 单面宽度
         * \param [in] height : 单面高度
         * \param [in] format : 像素格式
         * \param [in] mipmaps : mip 级数
         * \param [in] MSAACount : MSAA 采样数
         * \param [in] MSAAQuality : MSAA 质量
         * \param [in] data : 浅拷贝进描述的六面像素
         * \return 新建对象的智能指针
         * \remarks 构造把 mDesc.arraySize 写成 6。shaderReadable 与 CPU 访问沿用 Texture2D 构造的默认值 false 和 kCPUNone
         */
        static CubemapPtr create(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);

        /**
         * \brief 避免立方体像素缓冲和 Texture2D 析构重复释放
         * \remarks mCubePixelBuffer 非空且 Data 指针与 mDesc.buffer.Data 相同时，先把描述里的 Data 置空、DataSize 置 0，再进入 ~Texture2D
         */
        ~Cubemap() override;

        /**
         * \brief 返回立方体贴图类型
         * \return TEXTURE_TYPE::TT_CUBE
         */
        TEXTURE_TYPE getTextureType() const override;

        /**
         * \brief 返回立方体像素缓冲
         * \return mCubePixelBuffer。createCubePixelBuffer 之前，或 loadPixelBufferCubemap 得到空指针时为 nullptr。不返回基类 mPixelBuffer
         */
        PixelBuffer *getPixelBuffer() const override;

    protected:
        /// RTTR 默认构造
        Cubemap() {}
        
        /**
         * \brief 按二维纹理构造后把层数写成 6
         * \param [in] name : 传给 Texture2D 的名称
         * \param [in] width : 单面宽度
         * \param [in] height : 单面高度
         * \param [in] format : 像素格式
         * \param [in] mipmaps : mip 级数
         * \param [in] MSAACount : MSAA 采样数
         * \param [in] MSAAQuality : MSAA 质量
         * \param [in] data : 浅拷贝给 Texture2D
         */
        Cubemap(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);
        
        /**
         * \brief 按当前描述新建 Cubemap，并复制预乘 alpha 与 CPU 访问许可
         * \return 新对象。create 不调用 onCreate，mCubePixelBuffer 为空。像素 Data 指针与源对象共用
         */
        ResourcePtr clone() const override;

        /**
         * \brief 跳过 Texture2D::onCreate，再创建立方体像素缓冲
         * \return Texture::onCreate 失败时返回该结果，否则返回 createCubePixelBuffer 的结果
         */
        TResult onCreate() override;

        /**
         * \brief 调用 Texture::onLoad，再创建立方体像素缓冲
         * \param [in] archive : 只传给 Texture::onLoad，不调用 Texture2D::onLoad
         * \return 基类失败时返回该结果，否则返回 createCubePixelBuffer 的结果
         */
        TResult onLoad(Archive *archive) override;

        /**
         * \brief 加载立方体像素缓冲；没有采样器时补一份 Clamp 寻址
         * \return 固定返回 T3D_OK。loadPixelBufferCubemap 得到空指针时也不改变返回值
         * \remarks getTextureType() 为 TT_CUBE 时把 mDesc.arraySize 写成 PixelBufferCubemap::FACE_COUNT。CubemapArray 的类型不是 TT_CUBE，不会被这里改写。mSamplerState 为空时只把 AddressU/V/W 设为 kClamp，过滤保持 SamplerDesc 的默认值。缓冲使用 kVRAM、kImmutable、kCPUNone；非空时 setDebugName
         */
        TResult createCubePixelBuffer();

    protected:
        /// 立方体 GPU 缓冲。getPixelBuffer 返回它，不返回基类 mPixelBuffer
        PixelBufferCubemapPtr   mCubePixelBuffer {nullptr};
    };

    /**
     * \brief 立方体贴图数组。GPU 创建走 Cubemap::onCreate
     * \remarks 构造函数把传入的 arraySize 原样写入 mDesc.arraySize。setArraySize 才会乘 6。getArraySize 返回 mDesc.arraySize / 6
     */
    TCLASS()
    class T3D_ENGINE_API CubemapArray : public Cubemap
    {
        TRTTI_ENABLE(Cubemap)
        TRTTI_FRIEND

    public:
        /**
         * \brief 构造 CubemapArray，不在这里创建 PixelBuffer
         * \param [in] name : 纹理名称
         * \param [in] width : 单面宽度
         * \param [in] height : 单面高度
         * \param [in] format : 像素格式
         * \param [in] arraySize : 原样写入 mDesc.arraySize。构造路径不乘 6
         * \param [in] mipmaps : mip 级数
         * \param [in] MSAACount : MSAA 采样数
         * \param [in] MSAAQuality : MSAA 质量
         * \param [in] data : 浅拷贝进描述的 Buffer
         * \return 新建对象的智能指针
         * \remarks Cubemap 构造会先把 arraySize 写成 6，本类构造再覆盖成参数值
         */
        static CubemapArrayPtr create(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t arraySize, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);

        /**
         * \brief 返回立方体数组类型
         * \return TEXTURE_TYPE::TT_CUBE_ARRAY
         */
        TEXTURE_TYPE getTextureType() const override;

        /// 返回 mDesc.arraySize / 6
        TPROPERTY(RTTRFuncName="ArraySize", RTTRFuncType="getter")
        uint32_t getArraySize() const { return mDesc.arraySize / 6; }
        
    protected:
        /// RTTR 默认构造
        CubemapArray() {}
        
        /**
         * \brief 先按 Cubemap 构造，再把层数改成参数值
         * \param [in] name : 传给 Cubemap 的名称
         * \param [in] width : 单面宽度
         * \param [in] height : 单面高度
         * \param [in] format : 像素格式
         * \param [in] arraySize : 覆盖 mDesc.arraySize，不乘 6
         * \param [in] mipmaps : mip 级数
         * \param [in] MSAACount : MSAA 采样数
         * \param [in] MSAAQuality : MSAA 质量
         * \param [in] data : 浅拷贝给 Cubemap
         */
        CubemapArray(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t arraySize, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);
        
        /**
         * \brief 用当前 mDesc.arraySize 调用 create，并复制预乘 alpha 与 CPU 访问许可
         * \return 新对象。传给 create 的是描述里的原始层数，create 再次原样写入。不调用 onCreate
         */
        ResourcePtr clone() const override;

        /**
         * \brief 转调 Cubemap::onCreate
         * \return Cubemap::onCreate 的结果。类型是 TT_CUBE_ARRAY，createCubePixelBuffer 不会把 arraySize 改成 6
         */
        TResult onCreate() override;

        /**
         * \brief 转调 Cubemap::onLoad
         * \param [in] archive : 传给 Cubemap::onLoad
         * \return Cubemap::onLoad 的结果
         */
        TResult onLoad(Archive *archive) override;
        
        /**
         * \brief 把立方体个数乘 6 后写入层数
         * \param [in] arraySize : 写入值为 arraySize * 6
         */
        TPROPERTY(RTTRFuncName="ArraySize", RTTRFuncType="setter")
        void setArraySize(uint32_t arraySize) { mDesc.arraySize = arraySize * 6; }
    };
}


#endif    /*__T3D_TEXTURE_H__*/
