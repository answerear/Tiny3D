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


#ifndef __T3D_IMAGE_CODEC_BASE_H__
#define __T3D_IMAGE_CODEC_BASE_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "Kernel/T3DConstant.h"
#include "Resource/T3DImage.h"


namespace Tiny3D
{
    /**
     * \brief 图像编解码与像素操作的抽象基类
     * \remarks isSupportedType、getFileType、encode、decode、flip、mirror、fill、copy 与两个 convert 均为纯虚。派生类可用 setImageData、setImageDimension、setImageInfo 写入 Image 的私有像素字段（Image 将本类声明为 friend）
     */
    class T3D_ENGINE_API ImageCodecBase : public Object
    {
    public:
        /**
         * \brief 图像文件格式标识
         * \remarks BMP(0) 到 JXR(36) 与依赖库 FreeImage.h 里 FIF_BMP 到 FIF_JXR 的数值一致。UNKNOWN 为 0xFFFFFFFF，与 FIF_UNKNOWN（-1）转到 uint32_t 后的位模式相同。FreeImageCodec 用 C 风格转换在 FileType 与 FREE_IMAGE_FORMAT 之间互转。IMG 及其后的取值不在这份 FREE_IMAGE_FORMAT 里
         */
        enum class FileType : uint32_t
        {
            UNKNOWN = 0xFFFFFFFF,   ///< 未知格式，数值 0xFFFFFFFF
            BMP = 0,                ///< BMP
            ICO = 1,                ///< ICO
            JPEG = 2,               ///< JPEG
            JNG = 3,                ///< JNG
            KOALA = 4,              ///< KOALA
            LBM = 5,                ///< LBM
            IFF = LBM,              ///< 与 LBM 同一数值
            MNG = 6,                ///< MNG
            PBM = 7,                ///< PBM
            PBMRAW = 8,             ///< PBMRAW
            PCD = 9,                ///< PCD
            PCX = 10,               ///< PCX
            PGM = 11,               ///< PGM
            PGMRAW = 12,            ///< PGMRAW
            PNG = 13,               ///< PNG
            PPM = 14,               ///< PPM
            PPMRAW = 15,            ///< PPMRAW
            RAS = 16,               ///< RAS
            TARGA = 17,             ///< TARGA
            TIFF = 18,              ///< TIFF
            WBMP = 19,              ///< WBMP
            PSD = 20,               ///< PSD
            CUT = 21,               ///< CUT
            XBM = 22,               ///< XBM
            XPM = 23,               ///< XPM
            DDS = 24,               ///< DDS
            GIF = 25,               ///< GIF
            HDR = 26,               ///< HDR
            FAXG3 = 27,             ///< FAXG3
            SGI = 28,               ///< SGI
            EXR = 29,               ///< EXR
            J2K = 30,               ///< J2K
            JP2 = 31,               ///< JP2
            PFM = 32,               ///< PFM
            PICT = 33,              ///< PICT
            RAW = 34,               ///< RAW
            WEBP = 35,              ///< WEBP
            JXR = 36,               ///< JXR
            IMG = 37,               ///< 数值 37，不在当前 FREE_IMAGE_FORMAT 中
            PVRTC = 38,             ///< PVRTC
            ASTC = 39,              ///< ASTC
            ETC1 = 40,              ///< ETC1
            ETC2 = 41,              ///< ETC2
            MAX_TYPE_SUPPORTED,     ///< 紧接 ETC2 的上界值，源码中没有当作格式使用
        };

        /// 虚析构，函数体为空
        virtual ~ImageCodecBase();

        /**
         * \brief 纯虚：判断 data/size 是否由本编解码器处理
         * \param [in] data : 图像数据
         * \param [in] size : 字节数
         * \param [in,out] type : 交给派生类读写的文件类型
         * \return 派生类判定支持时返回 true，否则返回 false
         * \remarks ImageCodec::getImageCodec 只在进入时 type 为 UNKNOWN 的分支里调用本函数
         */
        virtual bool isSupportedType(uint8_t *data, size_t size, FileType &type) const = 0;

        /**
         * \brief 纯虚：返回一个 FileType
         * \return 由派生类返回
         */
        virtual FileType getFileType() const = 0;

        /**
         * \brief 纯虚：把 image 编码到派生类写入的缓冲区
         * \param [out] data : 输出缓冲指针，由派生类写入
         * \param [out] size : 输出字节数，由派生类写入
         * \param [in] image : 源图像
         * \param [in] type : 目标文件格式
         * \return 由派生类返回
         * \remarks ImageCodec::encode(DataStream &) 在这次调用成功后用 T3D_SAFE_DELETE_ARRAY 释放 data
         */
        virtual TResult encode(uint8_t *&data, size_t &size, const Image &image, FileType type) = 0;

        /**
         * \brief 纯虚：把缓冲区解码进 image
         * \param [in] data : 待解码数据
         * \param [in] size : 字节数
         * \param [out] image : 解码目标，由派生类写入
         * \param [in] type : 文件格式
         * \return 由派生类返回
         */
        virtual TResult decode(uint8_t *data, size_t size, Image &image, FileType type) = 0;

        /**
         * \brief 纯虚接口，由 ImageCodec::flip 在查到编解码器后转调
         * \param [in,out] image : 原样传给派生类
         * \return 由派生类返回
         */
        virtual TResult flip(Image &image) = 0;

        /**
         * \brief 纯虚接口，由 ImageCodec::mirror 在查到编解码器后转调
         * \param [in,out] image : 原样传给派生类
         * \return 由派生类返回
         */
        virtual TResult mirror(Image &image) = 0;

        /**
         * \brief 纯虚接口，由 ImageCodec::fill 在查到编解码器后转调
         * \param [in,out] image : 原样传给派生类
         * \param [in] color : 原样传给派生类
         * \return 由派生类返回
         */
        virtual TResult fill(Image &image, const Color4 &color) = 0;

        /**
         * \brief 纯虚接口，由 ImageCodec::copy 在查到编解码器后转调
         * \param [in] srcImage : 源图像
         * \param [in] srcRect : 原样传给派生类
         * \param [in,out] dstImage : 原样传给派生类
         * \param [in] dstRect : 原样传给派生类
         * \param [in] filter : 原样传给派生类
         * \return 由派生类返回
         */
        virtual TResult copy(const Image &srcImage, const Rect *srcRect, Image &dstImage, const Rect *dstRect, uint32_t filter) = 0;

        /**
         * \brief 纯虚接口，由 ImageCodec::convert(Image &, PixelFormat) 在查到编解码器后转调
         * \param [in,out] image : 原样传给派生类
         * \param [in] format : 原样传给派生类
         * \return 由派生类返回
         */
        virtual TResult convert(Image &image, PixelFormat format) = 0;

        /**
         * \brief 纯虚接口，由 ImageCodec::convert(const Image &, Image &, PixelFormat) 在查到编解码器后转调
         * \param [in] srcImage : 源图像
         * \param [out] dstImage : 原样传给派生类
         * \param [in] format : 原样传给派生类
         * \return 由派生类返回
         */
        virtual TResult convert(const Image &srcImage, Image &dstImage, PixelFormat format) = 0;

    protected:
        /**
         * \brief 把像素缓冲指针和字节数写入 Image
         * \param [in,out] image : 目标图像
         * \param [in] data : 赋给 image.mData
         * \param [in] size : 赋给 image.mDataSize
         */
        void setImageData(Image &image, uint8_t *data, size_t size);

        /**
         * \brief 把宽、高和 pitch 写入 Image
         * \param [in,out] image : 目标图像
         * \param [in] width : 赋给 image.mWidth
         * \param [in] height : 赋给 image.mHeight
         * \param [in] pitch : 赋给 image.mPitch
         */
        void setImageDimension(Image &image, int32_t width, int32_t height, int32_t pitch);

        /**
         * \brief 把文件格式、色深、alpha 标志和像素格式写入 Image
         * \param [in,out] image : 目标图像
         * \param [in] fileFormat : 赋给 image.mFileFormat
         * \param [in] bpp : 赋给 image.mBPP
         * \param [in] hasAlpha : 赋给 image.mHasAlpha
         * \param [in] isPreMulti : 赋给 image.mIsPreMulti
         * \param [in] pixelFormat : 赋给 image.mPixelFormat
         */
        void setImageInfo(Image &image, Image::FileFormat fileFormat, int32_t bpp, bool hasAlpha, bool isPreMulti, PixelFormat pixelFormat);
    };
}


#include "T3DImageCodecBase.inl"


#endif  /*__T3D_IMAGE_CODEC_BASE_H__*/
