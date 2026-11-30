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

#ifndef __T3D_MEMORY_DATA_STREAM_H__
#define __T3D_MEMORY_DATA_STREAM_H__


#include "IO/T3DDataStream.h"


namespace Tiny3D
{
    /**
     * \brief 在一块连续内存上读写的数据流
     * \remarks 可读上限和 eof 按 m_lCapacity 判断，size() 返回的是 m_lSize。
     *          write 不扩容，并且保留容量的最后 1 字节不写。
     */
    class T3D_PLATFORM_API MemoryDataStream : public DataStream
    {
    public:
        /// 常量 2048。构造函数不把它当作默认容量
        static const uint32_t MEMORY_BUFFER_SIZE;

        /**
         * \brief 构造容量为 0 的空流
         * \remarks 委托 MemoryDataStream(0)。缓冲为 nullptr，m_lSize 与读写位置为 0，m_bCreated 为 true
         */
        MemoryDataStream();

        /**
         * \brief 用外部缓冲构造内存流，逻辑大小和容量都是 unSize
         * \param [in] pBuffer : 源缓冲。reallocate 为 true 时从这里拷贝 unSize 字节。实现未判断空指针
         * \param [in] unSize : 逻辑大小，同时作为容量。读写位置从 0 开始
         * \param [in] reallocate : true 时自行分配并拷贝，析构时释放；false 时直接使用 pBuffer，析构不释放
         */
        MemoryDataStream(uchar_t *pBuffer, size_t unSize, bool reallocate = true);

        /**
         * \brief 分配 unCapacity 字节的空缓冲
         * \param [in] unCapacity : 容量。为 0 时缓冲保持 nullptr
         * \remarks m_lSize 与读写位置为 0，m_bCreated 为 true。unCapacity 大于 0 时用 T3D_POD_NEW_ARRAY 分配
         */
        MemoryDataStream(size_t unCapacity);

        /**
         * \brief 调用 copy 从 other 构造
         * \param [in] other : 源对象
         * \remarks 构造函数没有先初始化成员。copy 会读取当时的 m_bCreated 决定分配还是共享指针
         */
        MemoryDataStream(const MemoryDataStream &other);

        /**
         * \brief m_bCreated 为 true 时释放 m_pBuffer
         */
        virtual ~MemoryDataStream();

        /**
         * \brief 调用 copy 后返回 *this
         * \param [in] other : 源对象
         * \return *this
         * \note 没有判断 this 与 other 是否为同一对象
         */
        MemoryDataStream &operator =(const MemoryDataStream &other);

        /**
         * \brief 从当前位置拷贝数据到 pBuffer，上限是容量减去当前位置
         * \param [in] pBuffer : 目标缓冲。长度为 1 时按单字节写入，否则 memcpy。实现未判断空指针
         * \param [in] nSize : 请求读取的字节数。实际长度是它与剩余容量中的较小值，按 long_t 比较
         * \return 实际拷贝的字节数，并把 m_lCurPos 增加同样的值
         * \note 剩余容量按 m_lCapacity 计算，不用 m_lSize。计算出的长度为 1 时按单字节写入，否则把该长度交给 memcpy。长度小于等于 0 时同样进入 memcpy 分支
         */
        virtual size_t read(void *pBuffer, size_t nSize) override;

        /**
         * \brief 向当前位置写入数据。可用空间为容量减去当前位置再减 1
         * \param [in] pBuffer : 源缓冲。长度为 1 时按单字节读取，否则 memcpy。实现未判断空指针
         * \param [in] nSize : 请求写入的字节数。实际长度是它与可用空间中的较小值，按 long_t 比较
         * \return 实际写入的字节数。m_lCurPos 与 m_lSize 都增加该值
         * \note 不扩容，容量的最后 1 字节不会被这次写入碰到。seek 回已写区域再写时 m_lSize 仍按本次字节数累加
         */
        virtual size_t write(void *pBuffer, size_t nSize) override;

        /**
         * \brief 移动读写位置。目标必须严格小于 m_lCapacity
         * \param [in] lPos : relative 为 true 时是相对当前位置的偏移，否则是绝对位置。不要求非负
         * \param [in] relative : true 时把 lPos 加到 m_lCurPos，false 时把 m_lCurPos 设为 lPos
         * \return 目标位置小于容量时移动并返回 true，否则位置不变并返回 false
         * \note 不能把位置设到等于容量，因此无法靠 seek 走到 eof() 为 true 的位置
         */
        virtual bool seek(long_t lPos, bool relative) override;

        /**
         * \brief 返回 m_lCurPos
         * \return 当前读写位置
         */
        virtual long_t tell() const override;

        /**
         * \brief 返回 m_lSize
         * \return 逻辑长度，不是 m_lCapacity
         */
        virtual long_t size() const override;

        /**
         * \brief 当前位置是否等于容量
         * \return m_lCurPos == m_lCapacity 时返回 true，与 m_lSize 无关
         */
        virtual bool eof() const override;

        /**
         * \brief 把 m_pBuffer 写入 pData
         * \param [out] pData : 设为 m_pBuffer。容量为 0 时可能是 nullptr
         * \return m_lSize
         * \note 不复制数据，也不移动读写位置。调用方不要因这次调用而释放该指针
         */
        virtual size_t read(uint8_t *&pData) override;

        /**
         * \brief 换成另一块缓冲，并把逻辑大小和容量都设为 bufSize
         * \param [in] buffer : 源缓冲。reallocate 为 true 时从这里拷贝 bufSize 字节。实现未判断空指针
         * \param [in] bufSize : 新的逻辑大小和容量
         * \param [in] reallocate : true 时先释放当前 m_pBuffer（不论原先是否由本对象分配），再分配并拷贝；false 时直接采用 buffer
         * \note 两条路径都把 m_bCreated 设为 true，析构时会 delete[] 这块缓冲。不修改 m_lCurPos
         */
        void setBuffer(uint8_t *buffer, size_t bufSize, bool reallocate = true);

        /**
         * \brief 取出当前缓冲指针和逻辑长度
         * \param [out] buffer : 设为 m_pBuffer，可能为 nullptr
         * \param [out] bufSize : 设为 m_lSize，不是容量
         */
        void getBuffer(uint8_t *&buffer, size_t &bufSize) const;

    protected:
        /**
         * \brief 复制 other 的大小、位置、容量和 m_bCreated
         * \param [in] other : 源对象
         * \remarks 本对象 m_bCreated 为 true 时，先释放自己的缓冲，再按 other.m_lCapacity 分配并拷贝 other 的容量区间，
         *          然后把 m_bCreated 改成 other.m_bCreated。本对象 m_bCreated 为 false 时直接共享 other.m_pBuffer。
         *          不判断 this 与 other 是否为同一对象
         */
        void copy(const MemoryDataStream &other);

    protected:
        uchar_t     *m_pBuffer;     /**< 数据缓冲。容量为 0 或尚未分配时可能为 nullptr */
        long_t      m_lSize;        /**< size() 返回的逻辑长度 */
        long_t      m_lCurPos;      /**< 当前读写位置 */
        long_t      m_lCapacity;    /**< 缓冲容量。read 上限、seek 和 eof 按它判断 */
        bool        m_bCreated;     /**< 为 true 时析构 delete[] m_pBuffer。setBuffer 总会把它设为 true */
    };
}


#endif  /*__T3D_MEMORY_DATA_STREAM_H__*/
