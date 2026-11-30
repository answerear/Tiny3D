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

#ifndef __T3D_FILE_DATA_STREAM_H__
#define __T3D_FILE_DATA_STREAM_H__


#include "IO/T3DDataStream.h"


namespace Tiny3D
{
    /**
     * \brief 基于 FILE 的数据流。open 按 EOpenMode 的位组合拼 fopen 模式串
     */
    class T3D_PLATFORM_API FileDataStream : public DataStream
    {
    public:
        /**
         * \brief open 使用的位标志。可以按位或在一起
         */
        enum EOpenMode
        {
            /// 值为 0。没有任何读、写、截断或追加位时，open 断言并返回 false
            E_MODE_NOT_OPEN = 0x00000000L,
            /// 读位。单独使用时模式为 "rb"；同时带 E_MODE_TEXT 时为 "r"
            E_MODE_READ_ONLY = 0x00000001L,
            /// 写位。不与读、追加同时出现时，二进制为 "wb"，带 E_MODE_TEXT 时为 "w"，会创建并截断
            E_MODE_WRITE_ONLY = 0x00000002L,
            /// 读位与写位。没有追加、没有截断时，二进制为 "r+b"，带 E_MODE_TEXT 时为 "r+"，要求文件已存在
            E_MODE_READ_WRITE = E_MODE_READ_ONLY | E_MODE_WRITE_ONLY,
            /// 追加位。无读时为 "ab" 或文本 "a"，同时有读时为 "a+b" 或文本 "a+"。与截断同时出现时仍走追加，截断不再生效
            E_MODE_APPEND = 0x00000004L,
            /// 截断位。本身也算写。不与读、追加同时出现时为 "wb" 或文本 "w"。与读同时出现且没有追加时为 "w+b" 或文本 "w+"
            E_MODE_TRUNCATE = 0x00000008L,
            /// 文本位。置位时不追加 "b"；未置位时在模式串末尾加 "b"
            E_MODE_TEXT = 0x00000010L,
        };

        /**
         * \brief 构造未打开的文件流
         * \remarks 句柄和整文件缓存都是 nullptr，长度为 0，m_bIsOpened 为 false
         */
        FileDataStream();

        /**
         * \brief 释放 read(uint8_t*&) 缓存的缓冲。若仍处于打开状态则 close
         */
        ~FileDataStream() override;

        /**
         * \brief 按模式位打开文件
         * \param [in] szFileName : 文件名。先从 UTF-8 转为 ANSI 再 fopen。实现未判断空指针
         * \param [in] unMode : EOpenMode 的位组合
         * \return fopen 得到非空句柄时返回 true，并把 m_bIsOpened 设为 true。模式不包含读、写、截断、追加中的任一位，或 fopen 失败时返回 false
         * \remarks 若已有句柄，先 fclose 且不 fflush，再释放整文件缓存，并把长度和打开标记清零。
         *          追加优先于截断。同时要求读和写且未追加时，有截断用 "w+"，否则用 "r+"。
         *          只写或只有截断时用 "w"。文本模式不追加 "b"
         */
        bool open(const char *szFileName, uint32_t unMode);

        /**
         * \brief 刷新并关闭文件句柄
         * \remarks 句柄非空时先 fflush 再 fclose，然后把句柄置空。长度设为 0，m_bIsOpened 设为 false。
         *          不释放 read(uint8_t*&) 缓存的 m_pData
         */
        void close();

        /**
         * \brief 从当前文件位置读取至多 nSize 字节
         * \param [in] pBuffer : 目标缓冲，交给 fread。句柄为空时不会使用
         * \param [in] nSize : 请求读取的字节数
         * \return 句柄为空时返回 0，否则返回 fread 读到的字节数
         */
        size_t read(void *pBuffer, size_t nSize) override;

        /**
         * \brief 向当前文件位置写入至多 nSize 字节
         * \param [in] pBuffer : 源缓冲，交给 fwrite。句柄为空时不会使用
         * \param [in] nSize : 请求写入的字节数
         * \return 句柄为空时返回 0，否则返回 fwrite 写入的字节数
         */
        size_t write(void *pBuffer, size_t nSize) override;

        /**
         * \brief 把 FILE 缓冲刷到文件
         * \remarks 句柄为空时不做事，否则调用 fflush
         */
        void flush();

        /**
         * \brief 移动文件读写位置
         * \param [in] lPos : 偏移。传给 fseek 前转换成 long
         * \param [in] relative : true 时用 SEEK_CUR，false 时用 SEEK_SET
         * \return 句柄非空且 fseek 返回 0 时返回 true，否则返回 false
         */
        bool seek(long_t lPos, bool relative) override;

        /**
         * \brief 当前文件读写位置
         * \return 句柄为空时返回 0，否则返回 ftell 的结果。不把失败时的 -1 改成别的值
         */
        long_t tell() const override;

        /**
         * \brief 文件长度。非空文件在首次测到非 0 长度后记入 m_lSize
         * \return 句柄为空时返回 m_lSize。句柄有效且 m_lSize 仍为 0 时，先记下当前位置，移到末尾读取长度，再移回，并把结果写入 m_lSize
         * \note 空文件的 m_lSize 一直是 0，因此每次调用都会重新测量。非空文件只在 m_lSize 仍为 0 时测量一次
         */
        long_t size() const override;

        /**
         * \brief 是否处于文件末尾
         * \return 句柄为空时返回 true。句柄有效时，当前位置与 size() 相等则返回 true
         * \remarks 会调用 size()。m_lSize 仍为 0 时，size() 会暂时移动文件位置再移回
         */
        bool eof() const override;

        /**
         * \brief 把整个文件读进内部缓冲，并把缓冲地址写入 pData
         * \param [out] pData : 句柄有效时设为 m_pData。句柄为空时不修改
         * \return 句柄为空时返回 0。首次读取返回 fread 的字节数；m_pData 已经存在时返回 m_lSize
         * \remarks 首次调用按 size() 分配缓冲，把文件位置移到开头读完全部内容，再恢复读前位置。
         *          读前位置用 uint32_t 保存 ftell 的结果。缓冲在析构时释放，close 不释放。调用方不要释放 pData
         */
        size_t read(uint8_t *&pData) override;

        /// 返回 m_bIsOpened。open 成功后为 true，close 以及打开失败后为 false
        bool isOpened() const   { return m_bIsOpened; }

    protected:
        /// fopen 得到的句柄。未打开时为 nullptr
        FILE *m_pFileHandle {nullptr};
        /// size() 缓存的文件长度。为 0 且句柄有效时，size() 会重新测量
        mutable long_t m_lSize {0};
        /// open 成功后为 true，close 后为 false
        bool m_bIsOpened {false};
        /// read(uint8_t*&) 缓存的整文件内容。析构时释放，close 不释放
        uint8_t *m_pData {nullptr};
    };
}


#endif  /*__T3D_FILE_DATA_STREAM_H__*/
