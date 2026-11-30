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

#ifndef __T3D_DATA_STREAM_H__
#define __T3D_DATA_STREAM_H__


#include "T3DType.h"
#include "T3DMacro.h"
#include "T3DPlatformPrerequisites.h"
#include "T3DNoncopyable.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 字节流接口。派生类实现读、写和定位，本类提供按行文本和基本类型的读写
     * \remarks 基本类型按对象表示原样传输，不做字节序转换。operator<< 写入字符串时不追加 '\0'
     */
    class T3D_PLATFORM_API DataStream : public Allocator, public Noncopyable
    {
        T3D_DECLARE_INTERFACE(DataStream);

    public:
        /**
         * \brief 从当前读写位置读取至多 nSize 字节到 pBuffer
         * \param [in] pBuffer : 目标缓冲。是否接受 nullptr 由派生类决定
         * \param [in] nSize : 请求读取的字节数
         * \return 派生类实际读取的字节数
         */
        virtual size_t read(void *pBuffer, size_t nSize) = 0;

        /**
         * \brief 把 pBuffer 中至多 nSize 字节写入当前读写位置
         * \param [in] pBuffer : 源缓冲。是否接受 nullptr 由派生类决定
         * \param [in] nSize : 请求写入的字节数
         * \return 派生类实际写入的字节数
         */
        virtual size_t write(void *pBuffer, size_t nSize) = 0;

        /**
         * \brief 移动读写位置
         * \param [in] lPos : relative 为 true 时是相对当前位置的偏移，否则是绝对位置
         * \param [in] relative : true 表示相对偏移，false 表示绝对位置
         * \return 派生类移动成功时返回 true，否则返回 false
         */
        virtual bool seek(long_t lPos, bool relative) = 0;

        /**
         * \brief 当前读写位置
         * \return 派生类返回的位置
         */
        virtual long_t tell() const = 0;

        /**
         * \brief 数据长度
         * \return 派生类返回的字节数
         */
        virtual long_t size() const = 0;

        /**
         * \brief 是否处于末尾
         * \return 派生类判定到达末尾时返回 true，否则返回 false
         */
        virtual bool eof() const = 0;

        /**
         * \brief 由派生类把一块缓冲的地址写入 pData，并返回长度
         * \param [out] pData : 派生类写入的缓冲地址。调用方不要释放
         * \return 派生类返回的字节数
         */
        virtual size_t read(uint8_t *&pData) = 0;

        /**
         * \brief 逐字节读取，直到 '\n' 或 read 返回 0
         * \param [in] trim : true 时去掉结果首尾属于 " \t\r\n" 的字符。整行都是这些字符时得到空串
         * \return 读到的一行。不包含结尾的 '\n'，读到的 '\r' 也不会放进结果
         */
        String readLine(bool trim = true);

        /**
         * \brief 写入 strLine 的内容，并再写一个 '\n'
         * \param [in] strLine : 行文本。空串时不写正文，仍然写换行。不写结尾的 '\0'
         * \return 各次 write 的返回值之和。strLine 为空时只写换行，否则先写正文再写换行
         */
        size_t writeLine(const String &strLine);

        /// 把 val 的对象表示按 sizeof(bool) 原样写入，返回 *this
        DataStream &operator<<(bool val);
        /// 把 val 的对象表示按 sizeof(int8_t) 原样写入，返回 *this
        DataStream &operator<<(int8_t val);
        /// 把 val 的对象表示按 sizeof(uint8_t) 原样写入，返回 *this
        DataStream &operator<<(uint8_t val);
        /// 把 val 的对象表示按 sizeof(int16_t) 原样写入，返回 *this
        DataStream &operator<<(int16_t val);
        /// 把 val 的对象表示按 sizeof(uint16_t) 原样写入，返回 *this
        DataStream &operator<<(uint16_t val);
        /// 把 val 的对象表示按 sizeof(int32_t) 原样写入，返回 *this
        DataStream &operator<<(int32_t val);
        /// 把 val 的对象表示按 sizeof(uint32_t) 原样写入，返回 *this
        DataStream &operator<<(uint32_t val);
        /// 把 val 的对象表示按 sizeof(int64_t) 原样写入，返回 *this
        DataStream &operator<<(int64_t val);
        /// 把 val 的对象表示按 sizeof(uint64_t) 原样写入，返回 *this
        DataStream &operator<<(uint64_t val);
        /// 把 val 的对象表示按 sizeof(float) 原样写入，返回 *this
        DataStream &operator<<(float val);
        /// 把 val 的对象表示按 sizeof(double) 原样写入，返回 *this
        DataStream &operator<<(double val);

        /**
         * \brief 写入 s 的字符，不写结尾的 '\0'
         * \param [in] s : C 字符串。长度为 0 时什么都不写。实现用 strlen，未判断空指针
         * \return *this
         */
        DataStream &operator<<(const char *s);

        /**
         * \brief 写入 s 的字符，不写结尾的 '\0'
         * \param [in] s : 字符串。empty() 时什么都不写
         * \return *this
         */
        DataStream &operator<<(const String &s);

        /**
         * \brief 向 stream 写入一个 '\n'
         * \param [in,out] stream : 目标流。通过 operator<<(const char *) 写入 "\n"
         * \return stream
         */
        static DataStream &endl(DataStream &stream);

        /// std::basic_ostream<char> 的别名，只用于声明 StandardEndLine
        typedef std::basic_ostream<char, std::char_traits<char> > CoutType;

        /// 与 std::endl 相同的函数指针类型。operator<<(StandardEndLine) 不调用这个函数
        typedef CoutType& (*StandardEndLine)(CoutType&);

        /**
         * \brief 忽略 manip，改为调用 endl 写入一个 '\n'
         * \param [in] manip : 不使用
         * \return *this
         */
        DataStream& operator<<(StandardEndLine manip);

        /// 从流中读取 sizeof(bool) 字节覆盖 val，返回 *this。不检查实际读到的长度
        DataStream &operator>>(bool &val);
        /// 从流中读取 sizeof(int8_t) 字节覆盖 val，返回 *this。不检查实际读到的长度
        DataStream &operator>>(int8_t &val);
        /// 从流中读取 sizeof(uint8_t) 字节覆盖 val，返回 *this。不检查实际读到的长度
        DataStream &operator>>(uint8_t &val);
        /// 从流中读取 sizeof(int16_t) 字节覆盖 val，返回 *this。不检查实际读到的长度
        DataStream &operator>>(int16_t &val);
        /// 从流中读取 sizeof(uint16_t) 字节覆盖 val，返回 *this。不检查实际读到的长度
        DataStream &operator>>(uint16_t &val);
        /// 从流中读取 sizeof(int32_t) 字节覆盖 val，返回 *this。不检查实际读到的长度
        DataStream &operator>>(int32_t &val);
        /// 从流中读取 sizeof(uint32_t) 字节覆盖 val，返回 *this。不检查实际读到的长度
        DataStream &operator>>(uint32_t &val);
        /// 从流中读取 sizeof(int64_t) 字节覆盖 val，返回 *this。不检查实际读到的长度
        DataStream &operator>>(int64_t &val);
        /// 从流中读取 sizeof(uint64_t) 字节覆盖 val，返回 *this。不检查实际读到的长度
        DataStream &operator>>(uint64_t &val);
        /// 从流中读取 sizeof(float) 字节覆盖 val，返回 *this。不检查实际读到的长度
        DataStream &operator>>(float &val);
        /// 从流中读取 sizeof(double) 字节覆盖 val，返回 *this。不检查实际读到的长度
        DataStream &operator>>(double &val);

        /**
         * \brief 按字节读取，直到 eof() 或读到 0，再把这些字节拷到新缓冲
         * \param [out] s : 设为 T3D_POD_NEW_ARRAY 分配的缓冲。不释放 s 原来的指针
         * \return *this
         * \remarks 循环至少执行一次，并且不论 read 是否读到字节都会把 c 追加进去。
         *          读到的 0 也会包含在拷贝长度里。分配长度为追加次数加 1，多出的那一字节没有写入
         */
        DataStream &operator>>(char *&s);

        /**
         * \brief 清空 s 后按字节追加，直到 eof() 或读到 0
         * \param [out] s : 先 clear，再追加读到的字节。读到的 0 也会留在 s 里
         * \return *this
         * \remarks 循环至少执行一次，并且不论 read 是否读到字节都会执行 s += c
         */
        DataStream &operator>>(String &s);
    };
}

#endif  /*__T3D_DATA_STREAM_H__*/
