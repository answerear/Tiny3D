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

#ifndef __T3D_TEXTURE_MANAGER_H__
#define __T3D_TEXTURE_MANAGER_H__


#include "Resource/T3DResourceManager.h"
#include "Kernel/T3DConstant.h"
#include "Render/T3DRenderConstant.h"


namespace Tiny3D
{
    /**
     * \brief 纹理的单例资源管理器
     * \remarks 创建函数都进 createResource：同名命中缓存则返回缓存，否则 newResource、插入缓存并 onCreate。加载走序列化，保存走 SerializerManager::serialize。
     */
    class T3D_ENGINE_API TextureManager
        : public Singleton<TextureManager>
        , public ResourceManager
    {
    public:
        /**
         * \brief 分配一个 TextureManager
         * \return T3D_NEW TextureManager() 的智能指针
         */
        static TextureManagerPtr create();

        /**
         * \brief 创建二维渲染纹理并登记缓存
         * \param [in] name : 资源名称。同名已缓存时返回缓存对象
         * \param [in] width : 传给 RenderTexture::create 的宽度
         * \param [in] height : 传给 RenderTexture::create 的高度
         * \param [in] format : 像素格式
         * \param [in] mipmaps : mip 级数，默认 1，原样下传
         * \param [in] MSAACount : MSAA 采样数，默认 1
         * \param [in] MSAAQuality : MSAA 质量，默认 0
         * \param [in] shaderReadable : 默认 false
         * \param [in] accMode : 写入纹理的 CPU 访问许可，默认 kCPUNone
         * \param [in] gpuAccess : 写入渲染纹理描述的 GPU 访问标志，默认 kGPUNone
         * \return createResource 的结果，静态转换成 RenderTexturePtr。插入缓存失败或 onCreate 失败时为 nullptr
         */
        RenderTexturePtr createRenderTexture(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t mipmaps = 1, uint32_t MSAACount = 1, uint32_t MSAAQuality = 0, bool shaderReadable = false, uint32_t accMode = kCPUNone, uint32_t gpuAccess = kGPUNone);

        /**
         * \brief 按维度创建渲染纹理。本重载固定 MSAA 采样数为 1、质量为 0
         * \param [in] name : 资源名称。同名已缓存时返回缓存对象
         * \param [in] dimension : 传给 RenderTexture::create。只接受 TT_2D、TT_2D_ARRAY、TT_CUBE、TT_CUBE_ARRAY
         * \param [in] width : 宽度。mipmaps 为 0 时由 RenderTexture::create 用来计算完整 mip 级数
         * \param [in] height : 高度。mipmaps 为 0 时同样参与该计算。本函数不要求立方体宽高相等
         * \param [in] arraySize : TT_2D_ARRAY 用作层数；TT_CUBE_ARRAY 用作立方体个数，RenderTexture::create 再乘 6。TT_2D 与 TT_CUBE 不读取
         * \param [in] format : 像素格式
         * \param [in] mipmaps : 默认 1。为 0 时 RenderTexture::create 改成 TextureSubresource::getFullMipCount(width, height)
         * \param [in] shaderReadable : 默认 true
         * \param [in] accMode : CPU 访问许可，默认 kCPUNone
         * \param [in] gpuAccess : 写入描述的 GPU 访问标志，默认 kGPUNone
         * \return 维度不受支持或展开后层数为 0 时 RenderTexture::create 返回 nullptr，createResource 因此返回 nullptr。插入缓存失败或 onCreate 失败时同样为 nullptr
         */
        RenderTexturePtr createRenderTexture(const String &name, TEXTURE_TYPE dimension, uint32_t width, uint32_t height, uint32_t arraySize, PixelFormat format, uint32_t mipmaps = 1, bool shaderReadable = true, uint32_t accMode = kCPUNone, uint32_t gpuAccess = kGPUNone);

        /**
         * \brief 创建一维纹理并登记缓存
         * \param [in] name : 资源名称。同名已缓存时返回缓存对象
         * \param [in] width : 宽度
         * \param [in] format : 像素格式
         * \param [in] data : 只把 Data 指针和 DataSize 传给 Texture1D，不在这里拷贝像素
         * \param [in] mipmaps : mip 级数，默认 1
         * \param [in] usage : 缓冲用途，默认 Usage::kImmutable
         * \param [in] accMode : CPU 访问许可，默认 kCPUNone
         * \return createResource 的结果，静态转换成 Texture1DPtr。插入缓存失败或 onCreate 失败时为 nullptr
         */
        Texture1DPtr createTexture1D(const String &name, uint32_t width, PixelFormat format, const Buffer &data, uint32_t mipmaps = 1, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);

        /**
         * \brief 用原始像素创建二维纹理并登记缓存
         * \param [in] name : 资源名称。同名已缓存时返回缓存对象
         * \param [in] width : 宽度
         * \param [in] height : 高度
         * \param [in] format : 像素格式
         * \param [in] data : 只传递 Data 指针和 DataSize
         * \param [in] mipmaps : mip 级数，默认 1
         * \param [in] MSAACount : MSAA 采样数，默认 1
         * \param [in] MSAAQuality : MSAA 质量，默认 0
         * \param [in] uuid : 默认 UUID::INVALID。仅 T3D_EDITOR 且非 INVALID 时，创建后调用 applyCreationUUID
         * \param [in] usage : 缓冲用途，默认 Usage::kImmutable
         * \param [in] accMode : 写入纹理的 CPU 访问许可，默认 kCPUNone
         * \return createResource 的结果，静态转换成 Texture2DPtr。插入缓存失败或 onCreate 失败时为 nullptr
         * \remarks 未定义 T3D_EDITOR 时不读取 uuid
         */
        Texture2DPtr createTexture2D(const String &name, uint32_t width, uint32_t height, PixelFormat format, const Buffer &data, uint32_t mipmaps = 1, uint32_t MSAACount = 1, uint32_t MSAAQuality = 0, const UUID &uuid = UUID::INVALID, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);

        /**
         * \brief 从 Image 创建二维纹理并登记缓存
         * \param [in] name : 资源名称。同名已缓存时返回缓存对象
         * \param [in] image : 传给 Texture2D::create。该构造断言 image 非空
         * \param [in] mipmaps : mip 级数，默认 1
         * \param [in] MSAACount : MSAA 采样数，默认 1
         * \param [in] MSAAQuality : MSAA 质量，默认 0
         * \param [in] uuid : 默认 UUID::INVALID。仅 T3D_EDITOR 且非 INVALID 时调用 applyCreationUUID
         * \param [in] usage : 缓冲用途，默认 Usage::kImmutable
         * \param [in] accMode : CPU 访问许可，默认 kCPUNone
         * \return createResource 的结果，静态转换成 Texture2DPtr。插入缓存失败或 onCreate 失败时为 nullptr
         * \remarks 未定义 T3D_EDITOR 时不读取 uuid
         */
        Texture2DPtr createTexture2D(const String &name, Image *image, uint32_t mipmaps = 1, uint32_t MSAACount = 1, uint32_t MSAAQuality = 0, const UUID &uuid = UUID::INVALID, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);

        /**
         * \brief 创建二维纹理数组并登记缓存
         * \param [in] name : 资源名称。同名已缓存时返回缓存对象
         * \param [in] width : 单层宽度
         * \param [in] height : 单层高度
         * \param [in] format : 像素格式
         * \param [in] arraySize : 原样传给 Texture2DArray::create
         * \param [in] data : 只传递 Data 指针和 DataSize
         * \param [in] mipmaps : mip 级数，默认 1
         * \param [in] MSAACount : MSAA 采样数，默认 1
         * \param [in] MSAAQuality : MSAA 质量，默认 0
         * \param [in] usage : 缓冲用途，默认 Usage::kImmutable
         * \param [in] accMode : CPU 访问许可，默认 kCPUNone
         * \return createResource 的结果，静态转换成 Texture2DArrayPtr。插入缓存失败或 onCreate 失败时为 nullptr
         */
        Texture2DArrayPtr createTexture2DArray(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t arraySize, const Buffer &data, uint32_t mipmaps = 1, uint32_t MSAACount = 1, uint32_t MSAAQuality = 0, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);
        
        /**
         * \brief 创建三维纹理并登记缓存
         * \param [in] name : 资源名称。同名已缓存时返回缓存对象
         * \param [in] width : 宽度
         * \param [in] height : 高度
         * \param [in] depth : 深度
         * \param [in] format : 像素格式
         * \param [in] data : 只传递 Data 指针和 DataSize
         * \param [in] mipmaps : mip 级数，默认 1
         * \param [in] usage : 缓冲用途，默认 Usage::kImmutable
         * \param [in] accMode : CPU 访问许可，默认 kCPUNone
         * \return createResource 的结果，静态转换成 Texture3DPtr。插入缓存失败或 onCreate 失败时为 nullptr
         */
        Texture3DPtr createTexture3D(const String &name, uint32_t width, uint32_t height, uint32_t depth, PixelFormat format, const Buffer &data, uint32_t mipmaps = 1, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);

        /**
         * \brief 用连续像素创建 Cubemap 并登记缓存
         * \param [in] name : 资源名称。同名已缓存时返回缓存对象
         * \param [in] width : 单面宽度
         * \param [in] height : 单面高度
         * \param [in] format : 像素格式
         * \param [in] data : 只传递 Data 指针和 DataSize。kVRAM 路径下 PixelBuffer 与描述共用该指针，并由 PixelBuffer 析构释放
         * \param [in] mipmaps : mip 级数，默认 1
         * \param [in] MSAACount : MSAA 采样数，默认 1
         * \param [in] MSAAQuality : MSAA 质量，默认 0
         * \param [in] uuid : 默认 UUID::INVALID。仅 T3D_EDITOR 且非 INVALID 时调用 applyCreationUUID
         * \param [in] usage : 缓冲用途，默认 Usage::kImmutable
         * \param [in] accMode : CPU 访问许可，默认 kCPUNone
         * \return createResource 的结果，静态转换成 CubemapPtr。插入缓存失败或 onCreate 失败时为 nullptr
         * \remarks 未定义 T3D_EDITOR 时不读取 uuid
         */
        CubemapPtr createCubemap(const String &name, uint32_t width, uint32_t height, PixelFormat format, const Buffer &data, uint32_t mipmaps = 1, uint32_t MSAACount = 1, uint32_t MSAAQuality = 0, const UUID &uuid = UUID::INVALID, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);

        /**
         * \brief 把 6 张 Image 拼成一块缓冲再创建 Cubemap
         * \param [in] name : 资源名称，同时用于错误日志和 createCubemap
         * \param [in] faces : 长度为 6 的 Image 指针数组，按下标 0 到 5 拷贝。faces 或 faces[0] 为 nullptr 时直接失败。引擎面序是 +X、-X、+Y、-Y、+Z、-Z，本函数不校验方向
         * \param [in] mipmaps : 传给 createCubemap，默认 1
         * \param [in] uuid : 传给 createCubemap，默认 UUID::INVALID
         * \param [in] usage : 缓冲用途，默认 Usage::kImmutable
         * \param [in] accMode : CPU 访问许可，默认 kCPUNone
         * \return faces 为空、任一面为空，或第 1 到 5 面与第 0 面的宽、高、像素格式、pitch 不一致时打错误日志并返回 nullptr。否则返回 createCubemap 的结果
         * \remarks 按第 0 面的 getSize() 乘 6 分配缓冲并 memcpy 各面 getData()。MSAA 固定传 1 和 0。分配出的 Data 交给 createCubemap，本函数不再 release
         */
        CubemapPtr createCubemapFromImages(const String &name, Image * const faces[6], uint32_t mipmaps = 1, const UUID &uuid = UUID::INVALID, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);

        /**
         * \brief 创建立方体数组并登记缓存
         * \param [in] name : 资源名称。同名已缓存时返回缓存对象
         * \param [in] width : 单面宽度
         * \param [in] height : 单面高度
         * \param [in] format : 像素格式
         * \param [in] arraySize : 原样传给 CubemapArray::create。该构造不乘 6
         * \param [in] data : 只传递 Data 指针和 DataSize
         * \param [in] mipmaps : mip 级数，默认 1
         * \param [in] MSAACount : MSAA 采样数，默认 1
         * \param [in] MSAAQuality : MSAA 质量，默认 0
         * \param [in] usage : 缓冲用途，默认 Usage::kImmutable
         * \param [in] accMode : CPU 访问许可，默认 kCPUNone
         * \return createResource 的结果，静态转换成 CubemapArrayPtr。插入缓存失败或 onCreate 失败时为 nullptr
         */
        CubemapArrayPtr createCubemapArray(const String &name, uint32_t width, uint32_t height, PixelFormat format, uint32_t arraySize, const Buffer &data, uint32_t mipmaps = 1, uint32_t MSAACount = 1, uint32_t MSAAQuality = 0, Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone);

        /**
         * \brief 按文件名从档案加载纹理
         * \param [in] archive : 传给 ResourceManager::load
         * \param [in] filename : 缓存键和档案中的文件名
         * \return ResourceManager::load 的结果，静态转换成 TexturePtr。文件名已缓存时返回缓存对象。读取、反序列化、插入缓存或 onLoad 失败时为 nullptr
         */
        TexturePtr loadTexture(Archive *archive, const String &filename);

        /**
         * \brief 按 UUID 从档案加载纹理
         * \param [in] archive : 传给 ResourceManager::load
         * \param [in] uuid : 缓存键，并交给档案按 UUID 读取
         * \return ResourceManager::load 的结果，静态转换成 TexturePtr。该 UUID 已缓存时返回缓存对象。读取、反序列化、插入缓存或 onLoad 失败时为 nullptr
         */
        TexturePtr loadTexture(Archive *archive, const UUID &uuid);

        /**
         * \brief 按文件名保存纹理
         * \param [in] archive : 传给 ResourceManager::save。为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \param [in] filename : 空字符串时 ResourceManager::save 返回 T3D_ERR_INVALID_PARAM
         * \param [in] texture : 为 nullptr 时 ResourceManager::save 返回 T3D_ERR_INVALID_PARAM
         * \return ResourceManager::save 的返回值。参数合法且档案写入成功时，saveResource 返回 T3D_OK
         */
        TResult saveTexture(Archive *archive, const String &filename, Texture *texture);

        /**
         * \brief 按纹理自身的 UUID 保存
         * \param [in] archive : 传给 ResourceManager::save。为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \param [in] texture : 同时提供 UUID。为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \return ResourceManager::save 的返回值。参数合法且档案写入成功时，saveResource 返回 T3D_OK
         */
        TResult saveTexture(Archive *archive, Texture *texture);

    protected:
        /**
         * \brief 按变参里的 TEXTURE_TYPE 创建对应纹理
         * \param [in] name : 传给各类 create 的名称
         * \param [in] argc : 断言大于 1，各分支再断言自己的个数。断言关闭时仍按该分支的读取顺序取变参
         * \param [in] args : 第一个变参是 TEXTURE_TYPE，其余顺序与对应 create 函数塞进 createResource 的顺序一致
         * \return 未识别的 TEXTURE_TYPE 时返回空的 TexturePtr。TT_RENDER_TEXTURE 在维度非法或层数为 0 时，RenderTexture::create 返回 nullptr
         * \remarks TT_1D 要求 argc 为 6。TT_2D 接受 10 或 11（Buffer）以及 6 或 7（Image）；argc 为 11 或 7 时仅在 T3D_EDITOR 下读取 UUID 并 applyCreationUUID。TT_2D_ARRAY 与 TT_CUBE_ARRAY 要求 10。TT_3D 要求 8。TT_CUBE 要求 9 或 10，10 时同样只在 T3D_EDITOR 下应用 UUID。TT_RENDER_TEXTURE 要求 10 或 12，12 时多读维度和 arraySize。
         */
        ResourcePtr newResource(const String &name, int32_t argc, va_list args) override;

        /**
         * \brief 忽略名称，从数据流反序列化纹理
         * \param [in] name : 未使用
         * \param [in,out] stream : 传给 loadResource(DataStream &)
         * \return loadResource(stream) 的结果
         */
        ResourcePtr loadResource(const String &name, DataStream &stream) override;

        /**
         * \brief 从数据流反序列化出 Texture
         * \param [in,out] stream : 传给 SerializerManager::deserialize<Texture>
         * \return 反序列化失败或类型不能转换成 Texture 时为 nullptr，否则为堆上的 Texture。调用方用 ResourcePtr 接管
         */
        ResourcePtr loadResource(DataStream &stream) override;
        
        /**
         * \brief 把资源当作 Texture 序列化进数据流
         * \param [in,out] stream : 传给 SerializerManager::serialize
         * \param [in] res : 静态转换成 Texture* 后序列化。ResourceManager::save 在调用前已拒绝 nullptr
         * \return 调用 serialize 后固定返回 T3D_OK，不检查 serialize 的返回值
         */
        TResult saveResource(DataStream &stream, Resource *res) override;
    };

    #define T3D_TEXTURE_MGR    (TextureManager::getInstance()) 

    T3D_EXTERN_SINGLETON(TextureManager)
}


#endif    /*__T3D_TEXTURE_MANAGER_H__*/
