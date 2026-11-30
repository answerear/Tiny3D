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


#ifndef __T3D_IMAGE_CODEC_H__
#define __T3D_IMAGE_CODEC_H__


#include "ImageCodec/T3DImageCodecBase.h"


namespace Tiny3D
{
    /**
     * \brief 按 FileType 登记 ImageCodecBase，并把编解码请求转给命中的实例
     * \remarks 继承 Singleton<ImageCodec>。create 走到的构造会把 this 记为当前单例
     */
    class T3D_ENGINE_API ImageCodec
        : public Singleton<ImageCodec>
        , public Object
    {
    public:
        /**
         * \brief 用 T3D_NEW 构造 ImageCodec 并包成智能指针返回
         * \return 新建对象的 ImageCodecPtr
         * \note Singleton 构造要求实例指针仍为空，否则触发 T3D_ASSERT
         */
        static ImageCodecPtr create();

        /// 虚析构，函数体为空；单例指针由 Singleton 基类析构清空
        virtual ~ImageCodec();

        /**
         * \brief 以 type 为键把 codec 放入 mCodecMap
         * \param [in] type : 注册键
         * \param [in] codec : 原始指针，经 ImageCodecBasePtr 构造后交给 emplace
         * \return 始终返回 T3D_OK
         * \note TMap 是 std::map。键已存在时 emplace 保留原条目。codec 为 nullptr 且键不存在时，表中保存空智能指针
         */
        TResult addImageCodec(ImageCodecBase::FileType type, ImageCodecBase *codec);

        /**
         * \brief 从 mCodecMap 擦除 type
         * \param [in] type : 注册键
         * \return 始终返回 T3D_OK。键不存在时映射内容不变
         */
        TResult removeImageCodec(ImageCodecBase::FileType type);

        /**
         * \brief 以只写方式打开 name，编码写入该文件后关闭
         * \param [in] name : 输出文件路径，交给 FileDataStream::open，模式为 E_MODE_WRITE_ONLY
         * \param [in] image : 源图像，转给流重载
         * \param [in] type : 目标格式，默认 FileType::PNG
         * \return 打开失败返回 T3D_ERR_FILE_NOT_EXIST 并记错误日志；打开成功则返回流编码的结果。流已打开时返回前关闭
         */
        TResult encode(const String &name, const Image &image, ImageCodecBase::FileType type = ImageCodecBase::FileType::PNG);

        /**
         * \brief 先编码到临时缓冲，再写入 stream，然后释放该缓冲
         * \param [in,out] stream : 输出数据流；缓冲编码成功后调用 write
         * \param [in] image : 源图像
         * \param [in] type : 目标格式，默认 FileType::PNG
         * \return 缓冲编码失败时返回该错误码。编码成功返回 T3D_OK；此时 write 的字节数不等于缓冲大小则只记错误日志
         * \note 只在缓冲编码成功之后用 T3D_SAFE_DELETE_ARRAY 释放 data
         */
        TResult encode(DataStream &stream, const Image &image, ImageCodecBase::FileType type = ImageCodecBase::FileType::PNG);

        /**
         * \brief 按 type 查找编解码器并调用其 encode
         * \param [out] data : 传给编解码器的输出缓冲指针；未命中时保持调用方原值
         * \param [out] size : 传给编解码器的输出字节数；未命中时保持调用方原值
         * \param [in] image : 源图像
         * \param [in] type : 注册表键，默认 FileType::PNG
         * \return 命中时返回编解码器 encode 的结果；未命中时记错误日志并返回 T3D_OK
         */
        TResult encode(uint8_t *&data, size_t &size, const Image &image, ImageCodecBase::FileType type = ImageCodecBase::FileType::PNG);

        /**
         * \brief 按路径解码；函数体内的读取与解码调用已全部注释掉
         * \param [in] name : 未参与运算
         * \param [out] image : 未被写入
         * \param [in] type : 未参与运算，默认 FileType::UNKNOWN
         * \return 始终返回 T3D_OK
         */
        TResult decode(const String &name, Image &image, ImageCodecBase::FileType type = ImageCodecBase::FileType::UNKNOWN);

        /**
         * \brief 用 stream.read 取出整段字节后调用内存解码
         * \param [in,out] stream : 输入数据流，调用 read(uint8_t *&)
         * \param [out] image : 传给内存解码的目标图像
         * \param [in] type : 文件格式，默认 FileType::UNKNOWN
         * \return 读到的长度为 0 时返回 T3D_ERR_FILE_DATA_MISSING 并记错误日志；否则返回内存解码的结果
         * \note 本函数不释放 read 得到的指针
         */
        TResult decode(DataStream &stream, Image &image, ImageCodecBase::FileType type = ImageCodecBase::FileType::UNKNOWN);

        /**
         * \brief 用 getImageCodec(data, size, type) 选择编解码器并调用其 decode
         * \param [in] data : 待解码数据
         * \param [in] size : 字节数
         * \param [out] image : 传给编解码器的目标图像
         * \param [in] type : 按值传入，默认 FileType::UNKNOWN。查找可能改写函数内副本，再把该副本传给编解码器
         * \return 未命中时返回 T3D_ERR_IMG_NOT_FOUND 并记错误日志；命中时返回编解码器 decode 的结果
         */
        TResult decode(uint8_t *data, size_t size, Image &image, ImageCodecBase::FileType type = ImageCodecBase::FileType::UNKNOWN);

        /**
         * \brief 把 image.getFileFormat() 的数值转成 FileType 查找编解码器并调用其 flip
         * \param [in,out] image : 传给编解码器的图像
         * \return 未命中时返回 T3D_ERR_IMG_NOT_FOUND 并记错误日志；命中时返回编解码器 flip 的结果
         */
        TResult flip(Image &image);

        /**
         * \brief 把 image.getFileFormat() 的数值转成 FileType 查找编解码器并调用其 mirror
         * \param [in,out] image : 传给编解码器的图像
         * \return 未命中时返回 T3D_ERR_IMG_NOT_FOUND 并记错误日志；命中时返回编解码器 mirror 的结果
         */
        TResult mirror(Image &image);

        /**
         * \brief 把 image.getFileFormat() 的数值转成 FileType 查找编解码器并调用其 fill
         * \param [in,out] image : 传给编解码器的图像
         * \param [in] color : 原样传给编解码器
         * \return 未命中时返回 T3D_ERR_IMG_NOT_FOUND 并记错误日志；命中时返回编解码器 fill 的结果
         */
        TResult fill(Image &image, const Color4 &color);

        /**
         * \brief 把 srcImage.getFileFormat() 的数值转成 FileType 查找编解码器并调用其 copy
         * \param [in] srcImage : 源图像，其文件格式数值用作查找键
         * \param [in] srcRect : 原样传给编解码器
         * \param [in,out] dstImage : 原样传给编解码器
         * \param [in] dstRect : 原样传给编解码器
         * \param [in] filter : 原样传给编解码器
         * \return 未命中时返回 T3D_ERR_IMG_NOT_FOUND 并记错误日志；命中时返回编解码器 copy 的结果
         */
        TResult copy(const Image &srcImage, const Rect *srcRect, Image &dstImage, const Rect *dstRect, uint32_t filter);

        /**
         * \brief 把 image.getFileFormat() 的数值转成 FileType 查找编解码器并调用其 convert
         * \param [in,out] image : 传给编解码器的图像
         * \param [in] format : 原样传给编解码器
         * \return 未命中时返回 T3D_ERR_IMG_NOT_FOUND 并记错误日志；命中时返回编解码器 convert 的结果
         */
        TResult convert(Image &image, PixelFormat format);

        /**
         * \brief 把 srcImage.getFileFormat() 的数值转成 FileType 查找编解码器并调用其 convert
         * \param [in] srcImage : 源图像，其文件格式数值用作查找键
         * \param [out] dstImage : 传给编解码器的目标图像
         * \param [in] format : 原样传给编解码器
         * \return 未命中时返回 T3D_ERR_IMG_NOT_FOUND 并记错误日志；命中时返回编解码器 convert 的结果
         */
        TResult convert(const Image &srcImage, Image &dstImage, PixelFormat format);

    protected:
        /// 受保护构造，函数体为空
        ImageCodec();

        /**
         * \brief 在 mCodecMap 中选择编解码器
         * \param [in] data : 仅当进入时 type 为 UNKNOWN 才传给 isSupportedType
         * \param [in] size : 仅当进入时 type 为 UNKNOWN 才传给 isSupportedType
         * \param [in,out] type : 进入时非 UNKNOWN 则只按键查找，本函数不改写 type。进入时为 UNKNOWN 则按 std::map 键序遍历，逐个调用 isSupportedType，某个返回 true 即选中并停止。遍历中 type 可被 isSupportedType 改写，其后各项仍调用 isSupportedType
         * \return 选中时返回表中的智能指针；未选中，或选中条目本身为空指针时，返回空 ImageCodecBasePtr
         * \note UNKNOWN 分支直接调用 isSupportedType，不先判断表中指针是否为空
         */
        ImageCodecBasePtr getImageCodec(uint8_t *data, size_t size, ImageCodecBase::FileType &type) const;

        /**
         * \brief 用 type 在 mCodecMap 中查找
         * \param [in] type : 注册键
         * \return 命中时返回表中的智能指针；未注册或表中指针为空时返回空 ImageCodecBasePtr
         */
        ImageCodecBasePtr getImageCodec(ImageCodecBase::FileType type) const;

        /// FileType 到 ImageCodecBasePtr 的 std::map
        using ImageCodecMap = TMap<ImageCodecBase::FileType, ImageCodecBasePtr>;
        /// ImageCodecMap 的迭代器
        using ImageCodecMapItr = ImageCodecMap::iterator;
        /// ImageCodecMap 的常量迭代器
        using ImageCodecMapConstItr = ImageCodecMap::const_iterator;
        /// ImageCodecMap 的值类型
        using ImageCodecMapValue = ImageCodecMap::value_type;

        /// 已注册编解码器，默认空表
        ImageCodecMap   mCodecMap;
    };

    /// ImageCodec::getInstance() 的简写
    #define T3D_IMAGE_CODEC     ImageCodec::getInstance()

    T3D_EXTERN_SINGLETON(ImageCodec)
}


#endif  /*__T3D_IMAGE_CODEC_H__*/
