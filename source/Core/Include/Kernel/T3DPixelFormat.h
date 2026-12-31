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

#ifndef __T3D_PIXEL_FORMAT_H__
#define __T3D_PIXEL_FORMAT_H__


#include "T3DPrerequisites.h"
#include "Kernel/T3DConstant.h"


namespace Tiny3D
{
    /// PixelFormat 的取值个数，按格式下标的表用它定长
    constexpr uint32_t kPixelFormatCount = static_cast<uint32_t>(PixelFormat::E_PF_MAX);

    /**
     * \brief 像素格式各通道的数值类型
     */
    enum class PixelFormatType : uint32_t
    {
        kUnknown = 0,       ///< E_PF_UNKNOWN 与越界值
        kUNorm,             ///< 无符号归一化（含调色板索引、16 位打包格式与 sRGB）
        kSNorm,             ///< 有符号归一化
        kFloat,             ///< 浮点
        kUInt,              ///< 无符号整数
        kDepthStencil,      ///< 深度 / 深度模板
    };

    /**
     * \brief 像素格式的静态属性
     */
    struct PixelFormatInfo
    {
        PixelFormat     format;         ///< 本条目对应的格式
        const char      *name;          ///< 与枚举名一致，用于日志
        uint32_t        bytesPerPixel;  ///< CPU 侧每像素字节数，0 表示未知格式或块压缩格式
        uint32_t        channels;       ///< 颜色通道数，深度模板格式为 0
        PixelFormatType type;           ///< 通道数值类型
        bool            hasStencil;     ///< 是否带模板
        bool            isSRGB;         ///< RGB 是否为 sRGB 编码
        uint32_t        blockSize;      ///< 压缩块边长（像素），非压缩格式为 1
        uint32_t        bytesPerBlock;  ///< 每块字节数，非压缩格式等于 bytesPerPixel
    };

    /**
     * \brief 查询 PixelFormat 静态属性表的函数集
     */
    class T3D_ENGINE_API PixelFormatUtil
    {
    public:
        /**
         * \brief 用枚举值当下标读取属性表
         * \param [in] format : 像素格式
         * \return 下标大于等于 kPixelFormatCount 时返回 E_PF_UNKNOWN 那一项，否则返回对应项
         * \note 下标合法时断言表项的 format 字段等于入参
         */
        static const PixelFormatInfo &getInfo(PixelFormat format);

        /// 返回属性表的 bytesPerPixel。块压缩和 E_PF_UNKNOWN 为 0
        static uint32_t getBytesPerPixel(PixelFormat format) { return getInfo(format).bytesPerPixel; }

        /// 返回属性表的 channels。深度模板格式为 0
        static uint32_t getChannelCount(PixelFormat format) { return getInfo(format).channels; }

        /// 返回属性表里的枚举名。越界格式得到 E_PF_UNKNOWN 的名字
        static const char *getName(PixelFormat format) { return getInfo(format).name; }

        /// 属性表 type 为 kDepthStencil 时返回 true
        static bool isDepthFormat(PixelFormat format) { return getInfo(format).type == PixelFormatType::kDepthStencil; }

        /// 返回属性表的 hasStencil
        static bool hasStencil(PixelFormat format) { return getInfo(format).hasStencil; }

        /// 属性表 type 为 kFloat 时返回 true
        static bool isFloatFormat(PixelFormat format) { return getInfo(format).type == PixelFormatType::kFloat; }

        /// 属性表 type 为 kUInt 时返回 true
        static bool isIntegerFormat(PixelFormat format) { return getInfo(format).type == PixelFormatType::kUInt; }

        /// 返回属性表的 isSRGB
        static bool isSRGB(PixelFormat format) { return getInfo(format).isSRGB; }

        /// blockSize 大于 1 时返回 true。当前块格式的 blockSize 都是 4
        static bool isCompressed(PixelFormat format) { return getInfo(format).blockSize > 1; }

        /// 返回属性表的 blockSize。非压缩格式为 1
        static uint32_t getBlockSize(PixelFormat format) { return getInfo(format).blockSize; }

        /// 返回属性表的 bytesPerBlock。非压缩格式等于 bytesPerPixel
        static uint32_t getBytesPerBlock(PixelFormat format) { return getInfo(format).bytesPerBlock; }

        /**
         * \brief 若 format 是 sRGB 配对表中的 sRGB 项，返回对应的线性格式
         * \param [in] format : 像素格式
         * \return 配对表含 R8G8B8A8、B8G8R8A8、BC1、BC2、BC3、BC7。不是其中的 sRGB 项时原样返回
         */
        static PixelFormat toLinear(PixelFormat format);

        /**
         * \brief 若 format 是 sRGB 配对表中的线性项，返回对应的 sRGB 格式
         * \param [in] format : 像素格式
         * \return 配对范围与 toLinear 相同。没有 sRGB 配对时原样返回
         */
        static PixelFormat toSRGB(PixelFormat format);

        /**
         * \brief 一行的紧凑字节数
         * \param [in] format : 像素格式
         * \param [in] width : 宽度，单位是像素
         * \return 按 blockSize 向上取整后的块数乘 bytesPerBlock。E_PF_UNKNOWN 的 bytesPerBlock 为 0，结果为 0
         */
        static size_t getRowPitch(PixelFormat format, uint32_t width);

        /**
         * \brief 高度方向的行数；压缩格式按块行向上取整
         * \param [in] format : 像素格式
         * \param [in] height : 高度，单位是像素
         * \return (height + blockSize - 1) / blockSize。非压缩 blockSize 为 1，结果等于 height
         */
        static uint32_t getRowCount(PixelFormat format, uint32_t height);

        /**
         * \brief 一层的紧凑字节数
         * \param [in] format : 像素格式
         * \param [in] width : 宽度，单位是像素
         * \param [in] height : 高度，单位是像素
         * \return getRowPitch(format, width) * getRowCount(format, height)
         */
        static size_t getSliceSize(PixelFormat format, uint32_t width, uint32_t height);

        /**
         * \brief 从 mip 0 起连续若干级的紧凑字节数，每一级再乘该级深度
         * \param [in] format : 像素格式
         * \param [in] width : mip 0 宽度
         * \param [in] height : mip 0 高度
         * \param [in] depth : mip 0 深度。每一级右移，且至少为 1
         * \param [in] mipLevels : 级数。小于 1 时仍按 1 级计算
         * \return 各级 getSliceSize 乘该级深度的和。宽和高同样每级右移且至少为 1
         */
        static size_t getMipChainSize(PixelFormat format, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevels);

        /// R8G8B8 / B8G8R8：CPU 侧每像素 3 字节。D3D11 与 Vulkan 没有对应的 24 位纹理格式，上传前要扩成 4 字节
        static bool isPacked24Bit(PixelFormat format)
        {
            return format == PixelFormat::E_PF_R8G8B8 || format == PixelFormat::E_PF_B8G8R8;
        }

        /**
         * \brief 把 3 字节 RGB / BGR 像素扩成 4 字节，第 4 通道填 255
         * \param [in] src : 源像素
         * \param [in] srcRowPitch : 源行距（字节）。0 表示 width * 3
         * \param [in] width : 宽度（像素）
         * \param [in] height : 高度（像素）
         * \param [in] depth : 深度（层）。小于 1 时按 1 处理
         * \param [out] dst : 目标缓冲，容量至少 dstSlicePitch * depth
         * \param [in] dstRowPitch : 目标行距（字节）。0 表示 width * 4
         * \param [in] dstSlicePitch : 目标层距（字节）。0 表示 dstRowPitch * height
         */
        static void expandPacked24Bit(const void *src, uint32_t srcRowPitch,
            uint32_t width, uint32_t height, uint32_t depth,
            void *dst, uint32_t dstRowPitch, uint32_t dstSlicePitch);

        /**
         * \brief 把 4 字节像素收成 3 字节 RGB / BGR，丢掉第 4 通道
         * \param [in] src : 源像素
         * \param [in] srcRowPitch : 源行距（字节）。0 表示 width * 4
         * \param [in] width : 宽度（像素）
         * \param [in] height : 高度（像素）
         * \param [in] depth : 深度（层）。小于 1 时按 1 处理
         * \param [out] dst : 目标缓冲，容量至少 dstSlicePitch * depth
         * \param [in] dstRowPitch : 目标行距（字节）。0 表示 width * 3
         * \param [in] dstSlicePitch : 目标层距（字节）。0 表示 dstRowPitch * height
         */
        static void packPacked24Bit(const void *src, uint32_t srcRowPitch,
            uint32_t width, uint32_t height, uint32_t depth,
            void *dst, uint32_t dstRowPitch, uint32_t dstSlicePitch);

        /**
         * \brief 把 CPU 侧 3 字节 mip 链扩成 GPU 侧 4 字节紧凑布局
         * \param [in] format : 须为 isPacked24Bit
         * \param [in] src : CPU 像素，按 getMipChainSize 紧凑排列
         * \param [in] srcSize : src 字节数
         * \param [in] width : mip 0 宽度
         * \param [in] height : mip 0 高度
         * \param [in] depth : mip 0 深度
         * \param [in] mipLevels : mip 级数
         * \param [in] arraySize : 数组层数
         * \param [out] dst : 新分配的 4 字节缓冲，调用方负责 release
         * \return 参数非法或源数据不足时返回 false，成功返回 true
         */
        static bool expandPacked24BitMipChain(PixelFormat format, const void *src, size_t srcSize,
            uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevels, uint32_t arraySize,
            Buffer &dst);
    };
}


#endif  /*__T3D_PIXEL_FORMAT_H__*/
