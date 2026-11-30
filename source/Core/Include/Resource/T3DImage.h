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


#ifndef __T3D_IMAGE_H__
#define __T3D_IMAGE_H__


#include "Resource/T3DResource.h"
#include "Kernel/T3DConstant.h"


namespace Tiny3D
{
    /**
     * \brief CPU 侧图像资源，保存像素缓冲和尺寸、格式等字段
     * \remarks ImageCodecBase 是 friend，可通过 setImageData、setImageDimension、setImageInfo 写私有字段。这些入口不修改 mIsEmpty。
     */
    TCLASS()
    class T3D_ENGINE_API Image : public Resource
    {
        TRTTI_ENABLE(Resource)
        TRTTI_FRIEND
        
        friend class ImageCodecBase;
    
    public:
        /**
         * \brief 记在 mFileFormat 上的源格式标识
         * \remarks flip、mirror、fill 以及非空时的 copy 把该值强转成 ImageCodecBase::FileType 再查找编解码器。两套枚举的数值并不相同：本枚举的 kUnknown 是 0，FileType::UNKNOWN 是 0xFFFFFFFF，FileType 的 0 是 BMP。
         */
        TENUM()
        enum class FileFormat : uint32_t
        {
            /// 0
            kUnknown = 0,
            /// RAW
            kRAW,
            /// PNG
            kPNG,
            /// JPG
            kJPG,
            /// BMP
            kBMP,
            /// TGA
            kTGA,
            /// DDS
            kDDS,
            /// PVRTC
            kPVRTC,
            /// ASTC
            kASTC,
            /// ETC1
            kETC1,
            /// ETC2
            kETC2
        };

        /**
         * \brief 交给非空 copy 的滤波标识
         * \remarks 非空 copy 把它转成 uint32_t 传给 ImageCodec::copy。本类不实现各取值的滤波。空图像分支不读取该参数。
         */
        TENUM()
        enum class Filter : uint32_t
        {
            /// 取值 0
            E_FILTER_BOX = 0,
            /// 取值 1
            E_FILTER_BICUBIC = 1,
            /// 取值 2，copy 的默认参数
            E_FILTER_BILINEAR = 2,
            /// 取值 3
            E_FILTER_BSPLINE = 3,
            /// 取值 4
            E_FILTER_CATMULLROM = 4,
            /// 取值 5
            E_FILTER_LANCZOS3 = 5
        };
        
        /**
         * \brief 创建未分配像素缓冲的 Image
         * \param [in] name : 传给 Resource 的资源名称
         * \return Image(name) 的智能指针。宽高、bpp、pitch 为 0，mData 为 nullptr，mIsEmpty 为 true
         */
        static ImagePtr create(const String &name);

        /**
         * \brief 按尺寸和像素格式分配并清零像素缓冲
         * \param [in] name : 传给 Resource 的资源名称
         * \param [in] width : 写入 mWidth 的宽度
         * \param [in] height : 写入 mHeight 的高度
         * \param [in] pixelFormat : 写入 mPixelFormat，并用它计算 bpp 与 pitch
         * \return 对应构造函数产生的 Image 智能指针
         * \remarks 构造后 mIsEmpty 仍为 true，mHasAlpha、mIsPreMulti、mFileFormat 保持默认值
         */
        static ImagePtr create(const String &name, uint32_t width, uint32_t height, PixelFormat pixelFormat);

        /// 用 T3D_POD_SAFE_DELETE_ARRAY 释放 mData。不看 mIsEmpty
        virtual ~Image();

        /**
         * \brief 返回本资源的类型标识
         * \return Resource::Type::kImage
         */
        Type getType() const override;

        // TResult load(const String &path);
        //
        // TResult load(DataStream &stream);
        //
        // TResult load(uint8_t *data, size_t width, size_t height, size_t bpp, size_t pitch, PixelFormat format, bool copySource = false);
        //
        // TResult save(const String &path, FileFormat fileFormat = FileFormat::kPNG) const;
        //
        // TResult save(DataStream &stream, FileFormat fileFormat = FileFormat::kPNG) const;

        /**
         * \brief 在 mIsEmpty 为 false 时释放像素，并把宽高、bpp、pitch 清零
         * \return 调用成功返回 T3D_OK
         * \remarks mIsEmpty 为 false 时用 delete[] 释放 mData、把指针置空，再把 mIsEmpty 设为 true。mIsEmpty 已经是 true 时不释放 mData。两种情况都把 mWidth、mHeight、mBPP、mPitch 写成 0。不改 mDataSize、mPixelFormat、mHasAlpha、mIsPreMulti、mFileFormat
         */
        TResult destroy();

        /**
         * \brief 把本图像交给 ImageCodec::flip
         * \return ImageCodec::flip(*this) 的返回值。按 getFileFormat() 找不到编解码器时，该调用返回 T3D_ERR_IMG_NOT_FOUND
         */
        TResult flip();

        /**
         * \brief 把本图像交给 ImageCodec::mirror
         * \return ImageCodec::mirror(*this) 的返回值。按 getFileFormat() 找不到编解码器时，该调用返回 T3D_ERR_IMG_NOT_FOUND
         */
        TResult mirror();

        /**
         * \brief 把本图像和颜色交给 ImageCodec::fill
         * \param [in] rkColor : 原样传给 ImageCodec::fill
         * \return ImageCodec::fill 的返回值。按 getFileFormat() 找不到编解码器时，该调用返回 T3D_ERR_IMG_NOT_FOUND
         */
        TResult fill(const Color4 &rkColor);

        /**
         * \brief 把源图像的像素写入本图像
         * \param [in] image : 源图像。空图像分支读取它的尺寸、格式、alpha 标志和整块 mData
         * \param [in] srcRect : 仅非空分支使用，原样传给 ImageCodec::copy。空图像分支忽略，可以为 nullptr
         * \param [in] dstRect : 仅非空分支使用，原样传给 ImageCodec::copy。空图像分支忽略，可以为 nullptr
         * \param [in] filter : 仅非空分支使用，转成 uint32_t 传给 ImageCodec::copy。默认 E_FILTER_BILINEAR。空图像分支忽略
         * \return 本图像 isEmpty() 为 true 时返回 T3D_OK。否则返回 ImageCodec::copy 的结果；按源图像 getFileFormat() 找不到编解码器时为 T3D_ERR_IMG_NOT_FOUND
         * \remarks 空图像分支按源图像 mDataSize 分配新缓冲并 memcpy 整块数据，拷贝宽、高、bpp、像素格式、pitch、alpha 与预乘标志，然后把 mIsEmpty 设为 false。该分支不释放调用前已有的 mData，也不拷贝 mFileFormat
         */
        TResult copy(const Image &image, const Rect *srcRect = nullptr, const Rect *dstRect = nullptr, Filter filter = Filter::E_FILTER_BILINEAR);

        /**
         * \brief 预留的格式转换入口，当前不修改本图像
         * \param [in] format : 未使用
         * \return 调用成功返回 T3D_OK
         */
        TResult convert(PixelFormat format);

        /**
         * \brief 预留的格式转换入口，当前不写 image
         * \param [in] image : 未使用
         * \param [in] format : 未使用
         * \return 调用成功返回 T3D_OK
         */
        TResult convert(Image &image, PixelFormat format) const;

        /**
         * \brief 比较入口，当前不读取参数
         * \param [in] other : 未使用
         * \param [in] compareAlpha : 未使用，默认 true
         * \return 固定返回 false
         */
        bool compare(const Image &other, bool compareAlpha = true) const;

        /// 返回 mFileFormat
        FileFormat getFileFormat() const;

        /// 返回 mData，未分配或已释放时为 nullptr
        uint8_t *getData();

        /// 返回 mData，未分配或已释放时为 nullptr
        const uint8_t * const getData() const;

        /// 返回 mHeight * mPitch，不返回 mDataSize
        size_t getSize() const;

        /// 返回 mWidth
        uint32_t getWidth() const;

        /// 返回 mHeight
        uint32_t getHeight() const;

        /// 返回 mPitch
        uint32_t getPitch() const;

        /// 返回 mBPP
        uint32_t getBPP() const;

        /// 返回 mPixelFormat
        PixelFormat getFormat() const;

        /// 返回 mHasAlpha
        bool hasAlpha() const;

        /// 返回 mIsPreMulti
        bool isPremultipliedAlpha() const;

        /**
         * \brief 返回 mIsEmpty
         * \return mIsEmpty 的当前值。默认 true
         * \remarks 指定尺寸的构造和 ImageCodecBase::setImageInfo 都不改这个标志。当前只有 copy 的空图像分支把它设为 false；destroy 仅在它为 false 时释放像素并设回 true
         */
        bool isEmpty() const;

        /**
         * \brief 按 mPixelFormat 写 RGB 与 alpha 位掩码
         * \param [out] redMask : E_PF_B5G5R5A1、E_PF_B5G6R5、E_PF_B4R4G4A4 时写入对应红色掩码
         * \param [out] greenMask : 上述三种格式时写入对应绿色掩码
         * \param [out] blueMask : 上述三种格式时写入对应蓝色掩码
         * \param [out] alphaMask : E_PF_B5G5R5A1 与 E_PF_B4R4G4A4 写入对应 alpha 掩码；E_PF_B5G6R5 写入 0
         * \remarks E_PF_R8G8B8、E_PF_B8G8R8、E_PF_R8G8B8A8、E_PF_B8G8R8A8、E_PF_R8G8B8X8、E_PF_B8G8R8X8 以及其余格式都不写这四个参数
         */
        void getColorMask(uint32_t &redMask, uint32_t &greenMask, uint32_t &blueMask, uint32_t &alphaMask) const;

        /**
         * \brief 按整像素字节数做 4 字节对齐，得到行跨度
         * \param [in] width : 参与乘法的宽度
         * \param [in] bpp : 每像素位数，先做整数除法 bpp / 8
         * \return (width * (bpp / 8) + 3) & ~3。bpp 小于 8 时 bpp / 8 为 0，结果为 0
         */
        static uint32_t calcPitch(uint32_t width, uint32_t bpp);

        /**
         * \brief 把像素格式的 bytesPerPixel 换成位数
         * \param [in] format : 交给 PixelFormatUtil::getBytesPerPixel
         * \return getBytesPerPixel(format) * 8。未知格式和块压缩格式的 bytesPerPixel 为 0，因此返回 0
         */
        static uint32_t getBPP(PixelFormat format);

        /// 返回 mBPP >> 3
        uint32_t getBytesPerPixel() const;

    protected:
        /**
         * \brief 构造未分配像素缓冲的 Image
         * \param [in] name : 传给 Resource 的资源名称
         */
        Image(const String &name);
        
        /**
         * \brief 写入宽高和像素格式，并分配清零后的像素缓冲
         * \param [in] name : 传给 Resource 的资源名称
         * \param [in] width : 写入 mWidth
         * \param [in] height : 写入 mHeight，并参与 mDataSize = mHeight * mPitch
         * \param [in] pixelFormat : 写入 mPixelFormat。mBPP 取 getBPP(pixelFormat)，mPitch 取 calcPitch()
         * \remarks 用 T3D_POD_NEW_ARRAY 分配 mDataSize 字节并 memset 为 0。不把 mIsEmpty 设为 false
         */
        Image(const String &name, uint32_t width, uint32_t height, PixelFormat pixelFormat);
        
        /**
         * \brief 创建一个同名、未填像素的 Image
         * \return create(getName()) 的结果。接着调用的 cloneProperties 是空函数，不复制尺寸、格式和像素
         */
        ResourcePtr clone() const override;

        /**
         * \brief 克隆属性的空实现
         * \param [in] src : 未使用，也不调用 Resource::cloneProperties
         */
        void cloneProperties(const Resource * const src) override;

        /**
         * \brief 转调 Resource::onCreate
         * \return 基类把状态设为已加载后返回 T3D_OK。本类不分配像素
         */
        TResult onCreate() override;

        /**
         * \brief 转调 Resource::onSave
         * \param [in] archive : 只传给基类。基类不写该档案
         * \return 基类返回 T3D_OK
         */
        TResult onSave(Archive *archive) override;

        /**
         * \brief 转调 Resource::onLoad，不解码像素
         * \param [in] archive : 只传给基类
         * \return 基类把状态设为已加载、通知待加载组件后返回 T3D_OK
         */
        TResult onLoad(Archive *archive) override;

        /**
         * \brief 转调 Resource::onUnload，不释放 mData
         * \return 基类把状态设为未加载后返回 T3D_OK
         */
        TResult onUnload() override;
        
        /// 返回 calcPitch(mWidth, mBPP)
        uint32_t calcPitch() const;

    private:
        /// 源格式。默认 kUnknown。flip、mirror、fill 用它选择编解码器
        FileFormat  mFileFormat {FileFormat::kUnknown};
        /// 宽度。destroy 写成 0
        uint32_t    mWidth {0};
        /// 高度。destroy 写成 0
        uint32_t    mHeight {0};
        /// 每像素位数。destroy 写成 0
        uint32_t    mBPP {0};
        /// 行跨度（字节）。destroy 写成 0。getSize 用它乘高度
        uint32_t    mPitch {0};
        /// 像素格式。destroy 不修改
        PixelFormat mPixelFormat {PixelFormat::E_PF_UNKNOWN};
        /// alpha 标志。指定尺寸构造不根据格式填写
        bool        mHasAlpha {false};
        /// 预乘 alpha 标志。指定尺寸构造不根据格式填写
        bool        mIsPreMulti {false};
        /// 空图像标志。默认 true；见 isEmpty()
        bool        mIsEmpty {true};
        /// 像素缓冲。析构用 T3D_POD_SAFE_DELETE_ARRAY 释放
        uint8_t     *mData {nullptr};
        /// setImageData 或 copy 写入的字节数。getSize 不返回这个字段
        size_t      mDataSize {0};
    };
}


#include "T3DImage.inl"


#endif  /*__T3D_IMAGE_H__*/
