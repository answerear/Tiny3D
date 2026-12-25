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


#ifndef __T3D_RENDER_TEXTURE_H__
#define __T3D_RENDER_TEXTURE_H__


#include "Resource/T3DTexture.h"


namespace Tiny3D
{
    /**
     * \brief 可当作渲染目标的纹理。onCreate 与 onLoad 都用 RenderBufferManager::loadRenderTexture 创建像素缓冲
     */
    class T3D_ENGINE_API RenderTexture : public Texture2D
    {
    public:
        /**
         * \brief 创建一张 2D 渲染纹理，不在这里创建像素缓冲
         * \param [in] name : 纹理名称，传给 Texture2D
         * \param [in] width : 宽度，传给 Texture2D
         * \param [in] height : 高度，传给 Texture2D
         * \param [in] format : 像素格式，传给 Texture2D
         * \param [in] mipmaps : mip 级数，原样传给 Texture2D
         * \param [in] MSAACount : MSAA 采样数，传给 Texture2D
         * \param [in] MSAAQuality : MSAA 质量，传给 Texture2D
         * \param [in] shaderReadable : 传给 Texture2D
         * \param [in] accMode : 传给 Texture2D，写入 mCPUAccessMode。Texture::map 要求带 kCPURead
         * \param [in] gpuAccess : 构造完成后写入 mDesc.gpuAccess
         * \return 新建对象。本函数不返回 nullptr
         * \note D3D11 颜色渲染纹理在采样数大于 1 时对 kGPUUnorderedAccess 打 warning，并且不加 UAV 绑定。OpenGL 4 在深度格式或采样数大于 1 时打 warning 并忽略该标志
         */
        static RenderTexturePtr create(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, bool shaderReadable, uint32_t accMode = kCPUNone, uint32_t gpuAccess = kGPUNone);

        /**
         * \brief 用初始像素数据创建 2D 渲染纹理
         * \param [in] name : 纹理名称，传给 Texture2D
         * \param [in] width : 宽度
         * \param [in] height : 高度
         * \param [in] format : 像素格式
         * \param [in] mipmaps : mip 级数，原样传给 Texture2D
         * \param [in] MSAACount : MSAA 采样数
         * \param [in] MSAAQuality : MSAA 质量
         * \param [in] data : 交给 Texture2D 保存的初始数据
         * \param [in] shaderReadable : 传给 Texture2D
         * \return 新建对象。本重载不写 mDesc.gpuAccess。未传入 accMode，Texture2D 默认使用 kCPUNone
         */
        static RenderTexturePtr create(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, bool shaderReadable);

        /**
         * \brief 按维度创建 2D、2D 数组、立方体或立方体数组渲染纹理
         * \param [in] name : 纹理名称。非法维度或展开后层数为 0 时写入错误日志
         * \param [in] dimension : 只接受 TT_2D、TT_2D_ARRAY、TT_CUBE、TT_CUBE_ARRAY
         * \param [in] width : 宽度。mipmaps 为 0 时参与 TextureSubresource::getFullMipCount
         * \param [in] height : 高度。mipmaps 为 0 时参与 TextureSubresource::getFullMipCount
         * \param [in] arraySize : TT_2D_ARRAY 作为层数；TT_CUBE_ARRAY 作为立方体个数后再乘 PixelBufferCubemap::FACE_COUNT；TT_2D 与 TT_CUBE 不读取
         * \param [in] format : 像素格式
         * \param [in] mipmaps : 为 0 时改成 TextureSubresource::getFullMipCount(width, height)，否则原样使用
         * \param [in] shaderReadable : 传给 Texture2D
         * \param [in] accMode : 传给 Texture2D
         * \param [in] gpuAccess : 写入 mDesc.gpuAccess
         * \return 维度不受支持，或展开后的层数为 0 时打错误日志并返回 nullptr；否则返回新建对象
         * \remarks TT_CUBE 的层数固定为 PixelBufferCubemap::FACE_COUNT。对应构造把 MSAA 采样数写成 1、质量写成 0。本函数不检查立方体宽高是否相等
         */
        static RenderTexturePtr create(const String &name, TEXTURE_TYPE dimension, uint32_t width, uint32_t height, uint32_t arraySize, PixelFormat format, uint32_t mipmaps, bool shaderReadable, uint32_t accMode = kCPUNone, uint32_t gpuAccess = kGPUNone);

        /**
         * \brief 返回资源类型标识，固定为渲染纹理
         * \return TEXTURE_TYPE::TT_RENDER_TEXTURE
         */
        TEXTURE_TYPE getTextureType() const override;

        /**
         * \brief 按 mDesc.cubemap 和 getArraySize 区分渲染纹理维度
         * \return cubemap 且 getArraySize 大于 PixelBufferCubemap::FACE_COUNT 时返回 TT_CUBE_ARRAY；cubemap 时返回 TT_CUBE；getArraySize 大于 1 时返回 TT_2D_ARRAY；否则返回 TT_2D
         */
        TEXTURE_TYPE getRenderTextureType() const;

        /// arraySize 为 0 时返回 1，否则返回 mDesc.arraySize
        uint32_t getArraySize() const { return mDesc.arraySize == 0 ? 1 : mDesc.arraySize; }

        /// 返回描述里的 cubemap 标志
        bool isCubemap() const { return mDesc.cubemap; }

        /// 是否按创建时的 mipmaps == 0 自动随尺寸维护完整 mip 链
        bool isAutoMipmaps() const { return mAutoMipmaps; }

        /**
         * \brief 让活动 RHI 上下文为该纹理生成 mip
         * \return mPixelBuffer 为空时打错误日志并返回 T3D_ERR_INVALID_PARAM；否则返回 RHIContext::generateMips(mPixelBuffer)
         * \remarks D3D11、OpenGL 4、Vulkan 在 RHICapabilities::checkGenerateMips 失败时返回 T3D_ERR_INVALID_PARAM。该检查要求像素缓冲及其 RHI 资源非空、类型是渲染纹理、带 kGPUGenerateMips，且 mipmaps 大于 1。OpenGLES3 的 generateMips 打错误日志并返回 T3D_ERR_GLES3_UNSUPPORTED_OPERATION
         */
        TResult generateMips();

        /**
         * \brief 修改渲染纹理尺寸并在已有 RHI 资源时执行事务性重建
         * \param [in] width : 新宽度
         * \param [in] height : 新高度
         * \return 合法且重建成功返回 T3D_OK；尺寸为 0、Cube 非正方形、显式 mipmaps 超过目标完整链上限，
         *         或后端重建失败时返回对应错误码，并保持原尺寸、原 mipmaps、原 GPU 资源内容与视图不变
         * \remarks 以 mipmaps == 0 创建的渲染纹理（isAutoMipmaps() 为 true）会随新尺寸自动重算完整 mip 链；
         *          显式 mipmaps 超限时明确拒绝并回滚，不做静默截断
         */
        TResult resize(uint32_t width, uint32_t height);

    protected:
        /**
         * \brief 用空像素缓冲构造 2D 渲染纹理，并把 gpuAccess 写入描述
         * \param [in] name : 纹理名称
         * \param [in] width : 宽度
         * \param [in] height : 高度
         * \param [in] format : 像素格式
         * \param [in] mipmaps : mip 级数
         * \param [in] MSAACount : MSAA 采样数
         * \param [in] MSAAQuality : MSAA 质量
         * \param [in] shaderReadable : 传给 Texture2D
         * \param [in] accMode : 传给 Texture2D
         * \param [in] gpuAccess : 基类构造完成后写入 mDesc.gpuAccess
         */
        RenderTexture(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, bool shaderReadable, uint32_t accMode = kCPUNone, uint32_t gpuAccess = kGPUNone);

        /**
         * \brief 把初始数据交给 Texture2D。函数体不改 gpuAccess
         * \param [in] name : 纹理名称
         * \param [in] width : 宽度
         * \param [in] height : 高度
         * \param [in] format : 像素格式
         * \param [in] mipmaps : mip 级数
         * \param [in] MSAACount : MSAA 采样数
         * \param [in] MSAAQuality : MSAA 质量
         * \param [in] data : 初始像素数据
         * \param [in] shaderReadable : 传给 Texture2D
         */
        RenderTexture(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t mipmaps, uint32_t MSAACount, uint32_t MSAAQuality, const Buffer &data, bool shaderReadable);

        /**
         * \brief 先以 MSAA 采样数 1、质量 0 和空缓冲构造，再写入层数、立方体标志和 gpuAccess
         * \param [in] name : 纹理名称
         * \param [in] width : 宽度
         * \param [in] height : 高度
         * \param [in] layers : 写入 mDesc.arraySize
         * \param [in] cubemap : 写入 mDesc.cubemap
         * \param [in] format : 像素格式
         * \param [in] mipmaps : mip 级数
         * \param [in] shaderReadable : 传给 Texture2D
         * \param [in] accMode : 传给 Texture2D
         * \param [in] gpuAccess : 写入 mDesc.gpuAccess
         */
        RenderTexture(const String &name, uint32_t width, uint32_t height, uint32_t layers, bool cubemap, PixelFormat format, uint32_t mipmaps, bool shaderReadable, uint32_t accMode, uint32_t gpuAccess);

        /// 析构。函数体没有语句
        ~RenderTexture() override;

        /**
         * \brief 用当前宽高、格式、mip、MSAA、shaderReadable、CPU 访问和 gpuAccess 再 create，并写回 arraySize 与 cubemap
         * \return 新建的 RenderTexture。create 使用空像素缓冲。随后的 cloneProperties 只做 static_cast，不复制其它字段或像素数据
         */
        ResourcePtr clone() const override;

        /**
         * \brief 把 src 转成 RenderTexture 后不再使用
         * \param [in] src : 只做 static_cast。转换结果不读取，函数体没有其它语句
         */
        void cloneProperties(const Resource * const src) override;

        /**
         * \brief 以 VRAM、Usage::kStatic 和 mCPUAccessMode 加载渲染纹理像素缓冲
         * \return 恒返回 T3D_OK，即使 loadRenderTexture 得到空指针。像素缓冲非空时用纹理名调用 setDebugName。mDesc.shaderReadable 为真时调用 ensureDefaultSampler
         */
        TResult onCreate() override;

        /**
         * \brief 与 onCreate 相同的方式加载渲染纹理像素缓冲
         * \param [in] archive : 函数体不读取
         * \return 加载成功返回 T3D_OK；loadRenderTexture 返回空指针时返回 T3D_ERR_RES_LOAD_FAILED
         */
        TResult onLoad(Archive *archive) override;

        /// 创建时传入 mipmaps == 0 置为 true，resize 时自动按新尺寸重算完整 mip 链
        bool mAutoMipmaps {false};
    };
}




#endif  /*__T3D_RENDER_TEXTURE_H__*/
