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


#ifndef __T3D_PIXEL_BUFFER_H__
#define __T3D_PIXEL_BUFFER_H__


#include "Render/T3DRenderBuffer.h"
#include "Kernel/T3DConstant.h"
#include "Render/T3DRenderBufferDesc.h"


namespace Tiny3D
{
    /**
     * \brief 像素缓冲基类，只把构造参数转交给 RenderBuffer
     */
    class T3D_ENGINE_API PixelBuffer : public RenderBuffer
    {
    public:
        /**
         * \brief 把参数转交给 RenderBuffer
         * \param [in] buffer : 初始 CPU 像素数据
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲区用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] gpuAccess : GPU 访问权限，默认 kGPUNone，由基类校验后保存
         */
        PixelBuffer(const Buffer &buffer, MemoryType memType, Usage usage, uint32_t accMode,
            uint32_t gpuAccess = kGPUNone);

        /**
         * \brief 从 CPU 更新本像素缓冲指定 mip / slice 的全部或子区域像素数据
         * \param [in] mipLevel : 目标 mip 层级
         * \param [in] arraySlice : 目标数组切片（Cubemap 为 face 号，3D 纹理须为 0）
         * \param [in] box : 更新子区域（全 0 表示整层）
         * \param [in] data : CPU 源像素数据指针
         * \param [in] rowPitch : 源行距（字节），0 表示紧凑排列
         * \param [in] depthPitch : 源切片距（字节），0 表示紧凑排列
         * \return 没有活动 RHI 上下文时返回 T3D_ERR_INVALID_POINTER；否则转发 RHIContext::updateTexture 的结果
         */
        TResult update(uint32_t mipLevel, uint32_t arraySlice, const TextureBox &box,
            const void *data, uint32_t rowPitch = 0, uint32_t depthPitch = 0);

        /**
         * \brief 在 GPU 侧按子资源与可选三维盒将本像素缓冲拷贝到目标像素缓冲
         * \return 没有活动 RHI 上下文时返回 T3D_ERR_INVALID_POINTER；否则转发 RHIContext::copyTexture 的结果
         */
        TResult copyTo(PixelBuffer *dst,
            const TextureSubresource &srcSubresource = TextureSubresource(),
            const TextureSubresource &dstSubresource = TextureSubresource(),
            const TextureBox &srcBox = TextureBox(),
            uint32_t dstX = 0, uint32_t dstY = 0, uint32_t dstZ = 0);

    protected:
        /// 默认析构，基类会释放 CPU 镜像
        ~PixelBuffer() override = default;
    };
    
    /**
     * \brief 按维度描述持有像素缓冲
     * \tparam Object_t : 具体像素缓冲类型，由 create 构造
     * \tparam Descriptor_t : 描述类型。以指针保存，析构不释放
     */
    template<typename Object_t, typename Descriptor_t>
    class T3D_ENGINE_API PixelBufferT : public PixelBuffer
    {
    public:
        /**
         * \brief 用描述构造 Object_t
         * \param [in] desc : 像素缓冲描述。不检查空指针，析构不释放；构造时会读取其 buffer、gpuAccess 与 shaderReadable
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲区用途
         * \param [in] accMode : CPU 访问模式
         * \return 新建的 Object_t 智能指针。不在此处创建 RHI 资源
         */
        static SmartPtr<Object_t> create(Descriptor_t *desc, MemoryType memType, Usage usage, uint32_t accMode)
        {
            return T3D_NEW Object_t(desc, memType, usage, accMode);
        }

        /// 返回 *mDesc。构造时未检查空指针，此处也不检查
        const Descriptor_t &getDescriptor() const { return *mDesc; }

    protected:
        /**
         * \brief 用描述里的 CPU 数据构造基类，并保存描述指针
         * \param [in] desc : 像素缓冲描述。不检查空指针，析构不释放
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲区用途
         * \param [in] accMode : CPU 访问模式
         * \remarks 传给基类的 GPU 权限是 desc->gpuAccess；desc->shaderReadable 为 true 时再或上 kGPUShaderResource
         */
        PixelBufferT(Descriptor_t *desc, MemoryType memType, Usage usage, uint32_t accMode)
            // shaderReadable 是 gpuAccess 之前的旧写法，两者在这里合并，
            // 使后端只需读 getGPUAccess() 一处即可覆盖新旧调用点
            : PixelBuffer(desc->buffer, memType, usage, accMode,
                desc->gpuAccess | (desc->shaderReadable ? (uint32_t)kGPUShaderResource : (uint32_t)kGPUNone))
            , mDesc(desc)
        {
            
        }
        
    protected:
        Descriptor_t *mDesc {nullptr};
    };

    /**
     * \brief 一维像素缓冲。onLoad 时创建 RHIPixelBuffer1D
     */
    class T3D_ENGINE_API PixelBuffer1D : public PixelBufferT<PixelBuffer1D, PixelBuffer1DDesc>
    {
    public:
        /**
         * \brief 把参数转交给 PixelBufferT
         * \param [in] desc : 1D 描述。不检查空指针，析构不释放
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲区用途
         * \param [in] accMode : CPU 访问模式
         */
        PixelBuffer1D(PixelBuffer1DDesc *desc, MemoryType memType, Usage usage, uint32_t accMode);

        /**
         * \brief 返回资源类型
         * \return Type::kPixelBuffer1D
         */
        Type getType() const override;
        
    protected:        
        /// 默认析构，基类会释放 CPU 镜像
        ~PixelBuffer1D() override = default;

        /**
         * \brief 用活动 RHI 上下文的 createPixelBuffer1D 创建资源并写入 mRHIResource
         * \return 返回 true。不检查上下文或创建结果是否为空；活动上下文为空时会解引用
         */
        bool onLoad() override;

        /**
         * \brief 把 mRHIResource 置为 nullptr。原先非空时 release 该 RHI 资源
         * \return 返回 true
         */
        bool onUnload() override;
    };

    template class T3D_ENGINE_API PixelBufferT<PixelBuffer1D, PixelBuffer1DDesc>;

    /**
     * \brief 二维像素缓冲。onLoad 时按标志创建 RenderTexture 或 RHIPixelBuffer2D
     */
    class T3D_ENGINE_API PixelBuffer2D : public PixelBufferT<PixelBuffer2D, PixelBuffer2DDesc>
    {
    public:
        /**
         * \brief 构造 2D 像素缓冲，不创建 RHI 资源
         * \param [in] desc : 2D 描述。不检查空指针，析构不释放
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲区用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] isRenderTexture : 为 true 时 onLoad 调用 createRenderTexture，否则调用 createPixelBuffer2D
         * \return 新建的 PixelBuffer2D 智能指针
         */
        static PixelBuffer2DPtr create(PixelBuffer2DDesc *desc, MemoryType memType, Usage usage, uint32_t accMode, bool isRenderTexture);

        /**
         * \brief 保存 isRenderTexture，其余参数转交给 PixelBufferT
         * \param [in] desc : 2D 描述。不检查空指针，析构不释放
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲区用途
         * \param [in] accMode : CPU 访问模式
         * \param [in] isRenderTexture : 写入 mIsRenderTexture，默认 false
         */
        PixelBuffer2D(PixelBuffer2DDesc *desc, MemoryType memType, Usage usage, uint32_t accMode, bool isRenderTexture = false);

        /**
         * \brief 返回资源类型
         * \return Type::kPixelBuffer2D
         */
        Type getType() const override;

        /// 返回构造时保存的 mIsRenderTexture
        bool isRenderTexture() const { return mIsRenderTexture; }
        
    protected:
        /// 默认析构，基类会释放 CPU 镜像
        ~PixelBuffer2D() override = default;
        
        /**
         * \brief 按 mIsRenderTexture 创建 RHI 资源并写入 mRHIResource
         * \return 返回 true。不检查上下文或创建结果是否为空；活动上下文为空时会解引用
         * \remarks mIsRenderTexture 为 true 时调用 createRenderTexture，否则调用 createPixelBuffer2D
         */
        bool onLoad() override;

        /**
         * \brief 把 mRHIResource 置为 nullptr。原先非空时 release 该 RHI 资源
         * \return 返回 true
         */
        bool onUnload() override;

    protected:
        /// 为 true 时 onLoad 调用 createRenderTexture，否则调用 createPixelBuffer2D
        bool    mIsRenderTexture {false};
    };

    template class T3D_ENGINE_API PixelBufferT<PixelBuffer2D, PixelBuffer2DDesc>;

    /**
     * \brief 三维像素缓冲。onLoad 时创建 RHIPixelBuffer3D
     */
    class T3D_ENGINE_API PixelBuffer3D : public PixelBufferT<PixelBuffer3D, PixelBuffer3DDesc>
    {
    public:
        /**
         * \brief 把参数转交给 PixelBufferT
         * \param [in] desc : 3D 描述。不检查空指针，析构不释放
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲区用途
         * \param [in] accMode : CPU 访问模式
         */
        PixelBuffer3D(PixelBuffer3DDesc *desc, MemoryType memType, Usage usage, uint32_t accMode);

        /**
         * \brief 返回资源类型
         * \return Type::kPixelBuffer3D
         */
        Type getType() const override;
        
    protected:
        /// 默认析构，基类会释放 CPU 镜像
        ~PixelBuffer3D() override = default;

        /**
         * \brief 用活动 RHI 上下文的 createPixelBuffer3D 创建资源并写入 mRHIResource
         * \return 返回 true。不检查上下文或创建结果是否为空；活动上下文为空时会解引用
         */
        bool onLoad() override;

        /**
         * \brief 把 mRHIResource 置为 nullptr。原先非空时 release 该 RHI 资源
         * \return 返回 true
         */
        bool onUnload() override;
    };

    template class T3D_ENGINE_API PixelBufferT<PixelBuffer3D, PixelBuffer3DDesc>;

    /**
     * \brief 立方体贴图像素缓冲，描述类型复用 PixelBuffer2DDesc
     * \remarks 本类不改写 arraySize，也不重排像素。FACE_COUNT 为 6。
     *          D3D11 创建路径把 arraySize 当作总面数（除以 6 得到立方体个数），面序为 +X、-X、+Y、-Y、+Z、-Z。
     *          GLES3 固定上传 FACE_COUNT 个面，从 GL_TEXTURE_CUBE_MAP_POSITIVE_X 起，不读取 arraySize。
     */
    class T3D_ENGINE_API PixelBufferCubemap : public PixelBufferT<PixelBufferCubemap, PixelBuffer2DDesc>
    {
    public:
        /// 立方体贴图面数，值为 6
        static constexpr uint32_t FACE_COUNT = 6;

        /**
         * \brief 把参数转交给 PixelBufferT
         * \param [in] desc : 2D 描述。不检查空指针，析构不释放，也不改写 arraySize
         * \param [in] memType : 内存驻留类型
         * \param [in] usage : 缓冲区用途
         * \param [in] accMode : CPU 访问模式
         */
        PixelBufferCubemap(PixelBuffer2DDesc *desc, MemoryType memType, Usage usage, uint32_t accMode);

        /**
         * \brief 返回资源类型
         * \return Type::kPixelBufferCubemap
         */
        Type getType() const override;

    protected:
        /// 默认析构，基类会释放 CPU 镜像
        ~PixelBufferCubemap() override = default;

        /**
         * \brief 用活动 RHI 上下文的 createPixelBufferCubemap 创建资源并写入 mRHIResource
         * \return 返回 true。不检查上下文或创建结果是否为空；活动上下文为空时会解引用
         */
        bool onLoad() override;

        /**
         * \brief 把 mRHIResource 置为 nullptr。原先非空时 release 该 RHI 资源
         * \return 返回 true
         */
        bool onUnload() override;
    };

    template class T3D_ENGINE_API PixelBufferT<PixelBufferCubemap, PixelBuffer2DDesc>;
}


#endif  /*__T3D_PIXEL_BUFFER_H__*/
