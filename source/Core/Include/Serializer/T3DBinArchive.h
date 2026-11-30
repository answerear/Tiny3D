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

#ifndef __T3D_BIN_ARCHIVE_H__
#define __T3D_BIN_ARCHIVE_H__


#include "Serializer/T3DSerializeArchive.h"
#include "IO/T3DDataStream.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------
    //
    // T3DBin v1 二进制格式：
    //
    // [Header]
    //   magic    : 'T','3','D','B'
    //   version  : uint16 LE
    //   flags    : uint16 LE (预留)
    //   reserved : uint32 LE = 0
    // [RootValue]  等价 JSON 的 Object 节点，字符串内联（无 StringTable）。
    //
    // 每个 Value = kind:uint8 (ArchiveKind) + payload，完全自描述且自定界，
    // 因此可前向单遍读取与跳过，无需回退定位。
    //
    // 版本与兼容策略：
    //   - kVersion 描述的是**容器编码**（头部布局、kind 字节编号、varint/字符串
    //     等原语的编码方式），与资产内容的 schema 无关。
    //   - 属性增删改名、类型替换等 schema 变化**不需要**升版本：读取由声明类型
    //     驱动，未知属性前向跳过、改名走 SERIALIZE_ALIAS 回退、标签与声明类型
    //     不符则丢弃载荷并告警（见 T3DRttrArchive.h 的行为基线）。
    //   - 只有改动上述容器编码本身才升 kVersion；ArchiveKind 的枚举值即落盘字节，
    //     新增标签只能追加在末尾。
    //   - readHeader 校验 magic 且版本须在 (0, kVersion] 范围内。按版本分叉解码时
    //     用 BinArchiveReader::getVersion() 取值。
    //
    //--------------------------------------------------------------------------

    /**
     * \brief T3DB 二进制格式的低层编解码原语与常量。
     */
    namespace BinArchiveIO
    {
        /// Magic 字节 'T'。
        constexpr uint8_t  kMagic0 = 'T';
        /// Magic 字节 '3'。
        constexpr uint8_t  kMagic1 = '3';
        /// Magic 字节 'D'。
        constexpr uint8_t  kMagic2 = 'D';
        /// Magic 字节 'B'。
        constexpr uint8_t  kMagic3 = 'B';
        /// 容器编码版本，语义见文件头注释中的「版本与兼容策略」。
        constexpr uint16_t kVersion = 1;

        /// 向流写入 n 字节；n 为 0 时不写。
        inline void writeBytes(DataStream &s, const void *p, size_t n)
        {
            if (n > 0)
            {
                s.write(const_cast<void *>(p), n);
            }
        }

        /// 向流写入 POD 值。
        template <typename T>
        inline void writePod(DataStream &s, T v)
        {
            s.write(&v, sizeof(T));
        }

        /// 向流写入单字节。
        inline void writeU8(DataStream &s, uint8_t v)
        {
            s.write(&v, sizeof(v));
        }

        /// 向流写入 ArchiveKind 标签字节。
        inline void writeKind(DataStream &s, ArchiveKind kind)
        {
            writeU8(s, static_cast<uint8_t>(kind));
        }

        /// 向流写入无符号 varint。
        inline void writeUVarint(DataStream &s, uint64_t v)
        {
            while (v >= 0x80)
            {
                uint8_t b = static_cast<uint8_t>(v) | 0x80;
                s.write(&b, sizeof(b));
                v >>= 7;
            }
            uint8_t b = static_cast<uint8_t>(v);
            s.write(&b, sizeof(b));
        }

        /// 向流写入长度前缀字符串（varint 长度 + 裸字节）。
        inline void writeString(DataStream &s, const char *p, size_t len)
        {
            writeUVarint(s, static_cast<uint64_t>(len));
            writeBytes(s, p, len);
        }

        /// 向流写入 std::string。
        inline void writeString(DataStream &s, const std::string &str)
        {
            writeString(s, str.data(), str.size());
        }

        /// 向流写入 rttr::string_view。
        inline void writeString(DataStream &s, const rttr::string_view &str)
        {
            writeString(s, str.data(), str.length());
        }

        /// 从流读取单字节。
        inline uint8_t readU8(DataStream &s)
        {
            uint8_t v = 0;
            s.read(&v, sizeof(v));
            return v;
        }

        /// 从流读取 ArchiveKind 标签字节。
        inline ArchiveKind readKind(DataStream &s)
        {
            return static_cast<ArchiveKind>(readU8(s));
        }

        /// 从流读取 POD 值。
        template <typename T>
        inline T readPod(DataStream &s)
        {
            T v{};
            s.read(&v, sizeof(T));
            return v;
        }

        /// 从流读取无符号 varint。
        inline uint64_t readUVarint(DataStream &s)
        {
            uint64_t result = 0;
            int shift = 0;
            while (true)
            {
                uint8_t b = readU8(s);
                result |= static_cast<uint64_t>(b & 0x7F) << shift;
                if ((b & 0x80) == 0)
                {
                    break;
                }
                shift += 7;
            }
            return result;
        }

        /// 从流读取长度前缀字符串。
        inline std::string readString(DataStream &s)
        {
            uint64_t n = readUVarint(s);
            std::string str;
            if (n > 0)
            {
                str.resize(static_cast<size_t>(n));
                s.read(&str[0], static_cast<size_t>(n));
            }
            return str;
        }

        /// 相对 seek 跳过 n 字节。
        inline void skipBytes(DataStream &s, uint64_t n)
        {
            if (n > 0)
            {
                s.seek(static_cast<long_t>(n), true);
            }
        }

        /// 写出 T3DB 文件头（magic + version + flags + reserved）。
        inline void writeHeader(DataStream &s)
        {
            uint8_t magic[4] = { kMagic0, kMagic1, kMagic2, kMagic3 };
            s.write(magic, sizeof(magic));
            writePod<uint16_t>(s, kVersion);
            writePod<uint16_t>(s, 0);   // flags
            writePod<uint32_t>(s, 0);   // reserved
        }

        /**
         * \brief 校验并消费二进制文件头。
         * \param [in,out] s       : 输入数据流
         * \param [out] version    : 读出的格式版本号
         * \return 成功返回 T3D_OK；magic 错误返回 T3D_ERR_MISSING_MAGIC；
         *         版本为 0 或大于 kVersion 返回 T3D_ERR_MISSING_VERSION；
         *         读不足 4 字节 magic 返回 T3D_ERR_PARSE_STREAM
         * \remarks magic 通过后会读出 version、flags、reserved。flags 与 reserved 只消费，不检查。
         *          版本非法时 version 出参仍是读到的值
         */
        T3D_ENGINE_API TResult readHeader(DataStream &s, uint16_t &version);
    }

    //--------------------------------------------------------------------------

    /**
     * \brief T3DB 二进制写入归档后端。
     * \remarks 纯流式：结构事件即时落盘，无中间缓存。信封类事件
     *          （beginValue / beginMapEntry / MapTag / end*）多为空操作，
     *          值的类型信息由 kind 字节承载。
     */
    class T3D_ENGINE_API BinArchiveWriter : public IArchiveWriter
    {
    public:
        /**
         * \brief 构造写入后端。
         * \param [in,out] stream : 输出数据流，生命周期须覆盖本对象
         */
        explicit BinArchiveWriter(DataStream &stream)
            : mStream(stream)
        {
        }

        /// 调用 BinArchiveIO::writeHeader 写出 T3DB 文件头
        void beginDocument() override;
        /// 不写任何字节
        void endDocument() override {}

        /// 不写任何字节。kind 由随后的 write* 写出
        void beginValue() override {}
        /// 不写任何字节
        void endValue() override {}

        /// 写 Null 标签。typeName 不写入
        void writeNull(const rttr::string_view &typeName) override;

        /**
         * \brief 写 Bool 标签和 1 字节
         * \param [in] typeName : 不写入
         * \param [in] value : true 写 1，false 写 0
         */
        void writeBool(const rttr::string_view &typeName, bool value) override;

        /**
         * \brief 写 kind 标签，再按宽度写整数
         * \param [in] typeName : 不写入
         * \param [in] kind : I8 / I16 / I32 各写对应宽度；其它 kind 写 int64_t
         * \param [in] value : I8 / I16 / I32 时先按该宽度截断；其它 kind 原样写入
         */
        void writeInt(const rttr::string_view &typeName, ArchiveKind kind,
            int64_t value) override;

        /**
         * \brief 写 kind 标签，再按宽度写无符号整数
         * \param [in] typeName : 不写入
         * \param [in] kind : U8 / U16 / U32 各写对应宽度；其它 kind 写 uint64_t
         * \param [in] value : U8 / U16 / U32 时先按该宽度截断；其它 kind 原样写入
         */
        void writeUint(const rttr::string_view &typeName, ArchiveKind kind,
            uint64_t value) override;

        /**
         * \brief 写 kind 标签，再写 float 或 double
         * \param [in] typeName : 不写入
         * \param [in] kind : F32 时把 value 转成 float 再写；其它 kind 写 double
         * \param [in] value : 待写浮点数
         */
        void writeReal(const rttr::string_view &typeName, ArchiveKind kind,
            double value) override;

        /**
         * \brief 写 String 标签和长度前缀字符串
         * \param [in] typeName : 不写入
         * \param [in] value : 按 varint 长度加裸字节写入
         */
        void writeString(const rttr::string_view &typeName,
            const String &value) override;

        /**
         * \brief 写 Enum 标签和一段字符串
         * \param [in] typeName : 不写入
         * \param [in] name : nameValid 为真时写入的枚举名
         * \param [in] nameValid : 为真写 name；为假写 value 的十进制字符串
         * \param [in] value : nameValid 为假时转成十进制文本
         * \param [in] valueValid : 不参与判断，name 不可用时仍写出 value 的文本
         */
        void writeEnum(const rttr::string_view &typeName, const String &name,
            bool nameValid, uint64_t value, bool valueValid) override;

        /**
         * \brief 写 Buffer 标签、varint 长度和裸字节
         * \param [in] data : 原始字节。size 为 0 时不读取
         * \param [in] size : 字节数，同时作为 varint 长度
         */
        void writeBuffer(const uint8_t *data, size_t size) override;

        /**
         * \brief 写 Uuid 标签和 UUID::kDefaultLength 字节
         * \param [in] uuid : 写入其 bytes 数组
         */
        void writeUuid(const UUID &uuid) override;

        /**
         * \brief 写 Object 标签、类型名和属性个数
         * \param [in] typeName : 长度前缀字符串
         * \param [in] propertyCount : 以 varint 写入
         */
        void beginObject(const rttr::string_view &typeName,
            size_t propertyCount) override;

        /**
         * \brief 写属性名的长度前缀字符串
         * \param [in] name : 属性名，不另写 kind 标签
         */
        void writePropertyName(const rttr::string_view &name) override;
        /// 不写任何字节
        void endObject() override {}

        /**
         * \brief 写 Seq 标签和元素个数
         * \param [in] typeName : 不写入
         * \param [in] count : 以 varint 写入
         */
        void beginArray(const rttr::string_view &typeName,
            size_t count) override;
        /// 不写任何字节
        void endArray() override {}

        /**
         * \brief 写 Map 标签、keyOnly 标志和元素个数
         * \param [in] typeName : 不写入
         * \param [in] keyOnly : true 写字节 1，false 写字节 0
         * \param [in] count : 以 varint 写入
         */
        void beginMap(const rttr::string_view &typeName, bool keyOnly,
            size_t count) override;
        /// 不写任何字节
        void endMap() override {}

        /// 不写任何字节
        void beginMapEntry() override {}
        /// 不写任何字节
        void writeMapKeyTag() override {}
        /// 不写任何字节
        void writeMapValueTag() override {}
        /// 不写任何字节
        void endMapEntry() override {}

    private:
        /// 绑定的输出数据流。
        DataStream &mStream;
    };

    //--------------------------------------------------------------------------

    /**
     * \brief T3DB 二进制读取归档后端。
     * \remarks 纯流式、零物化：始终只前向消费字节。信封类事件多为空操作，
     *          值的类型信息由 kind 字节承载。对象属性剩余计数与容器元素剩余
     *          计数保存在栈中，endObject/endContainer 会补齐未读项以保持流对齐。
     */
    class T3D_ENGINE_API BinArchiveReader : public IArchiveReader
    {
    public:
        /**
         * \brief 构造读取后端。
         * \param [in,out] stream : 输入数据流，生命周期须覆盖本对象
         */
        explicit BinArchiveReader(DataStream &stream)
            : mStream(stream)
        {
        }

        /**
         * \brief 把 BinArchiveIO::readHeader 的结果写入 mVersion
         * \return 该函数的返回值。magic 读取失败时不改 mVersion；读出版本后即使版本非法也会先写入 mVersion
         */
        TResult readHeader() override;

        /**
         * \brief 读取下一个值的 kind 字节
         * \return 该字节转成的 ArchiveKind。不读取载荷
         */
        ArchiveKind readKind() override;

        /// 不读任何字节
        void endValue() override {}

        /**
         * \brief 先读 kind，再按该 kind 跳过整个值
         */
        void skipValue() override;

        /**
         * \brief 按已经消费过的 kind 跳过载荷
         * \param [in] kind : Null 与未识别标签不读字节。Bool/I8/U8 跳 1 字节，I16/U16 跳 2，
         *                    I32/U32/F32 跳 4，I64/U64/F64 跳 8。String、Enum、Buffer 先读
         *                    varint 长度再跳过那么多字节。Uuid 跳过 UUID::kDefaultLength。
         *                    Object 读类型名和属性个数后，逐个跳过属性名加一个值。
         *                    Seq 按元素个数跳过值。Map 先读 keyOnly 字节，keyOnly 为 0 时每个元素跳两个值
         */
        void skipPayload(ArchiveKind kind) override;

        /**
         * \brief 读 1 字节布尔载荷
         * \return 该字节非 0 时返回 true
         */
        bool readBool() override;

        /**
         * \brief 按 kind 宽度读有符号整数并扩展为 int64
         * \param [in] kind : I8 / I16 / I32 读对应宽度；其它 kind 读 int64_t
         * \return 读到的整数值
         */
        int64_t readInt(ArchiveKind kind) override;

        /**
         * \brief 按 kind 宽度读无符号整数并扩展为 uint64
         * \param [in] kind : U8 / U16 / U32 读对应宽度；其它 kind 读 uint64_t
         * \return 读到的整数值
         */
        uint64_t readUint(ArchiveKind kind) override;

        /**
         * \brief 按 kind 读浮点载荷
         * \param [in] kind : F32 读 float 再转成 double；其它 kind 读 double
         * \return 读到的浮点值
         */
        double readReal(ArchiveKind kind) override;

        /**
         * \brief 读 varint 长度前缀字符串
         * \return 长度为 0 时返回空字符串，且不再读载荷字节
         */
        String readString() override;

        /**
         * \brief 读 varint 长度和裸字节，替换 out 的缓冲区
         * \param [out] out : 先释放 out.Data。长度为 0 时 Data 置为 nullptr、DataSize 为 0；
         *                    否则按长度分配并读入
         */
        void readBuffer(Buffer &out) override;

        /**
         * \brief 读 UUID::kDefaultLength 字节到 out.bytes
         * \param [out] out : 把读到的字节写入 out.bytes。bytes 与 values 是同一块 union，低 8 字节和高 8 字节会一起改变
         */
        void readUuid(UUID &out) override;

        /**
         * \brief 读类型名和属性个数，并把个数压入 mRemainProps
         * \param [out] typeName : 读到的类型名字符串
         */
        void beginObject(String &typeName) override;

        /**
         * \brief 若当前对象还有未读属性，则读出下一个属性名
         * \param [out] name : 返回 true 时写入属性名；返回 false 时不修改
         * \return mRemainProps 为空或栈顶为 0 时返回 false；否则把栈顶减 1 并返回 true
         */
        bool nextProperty(String &name) override;

        /**
         * \brief 丢掉当前对象剩余未读属性，并弹出这一层计数
         * \remarks mRemainProps 为空时直接返回。否则先弹出计数，再对每个剩余属性读掉属性名并 skipValue
         */
        void endObject() override;

        /**
         * \brief 读元素个数，压入 valuesPerElem 为 1 的栈帧
         * \return 读到的元素个数，供调用方预分配
         */
        uint64_t beginArray() override;

        /// 转调 endContainer，补齐当前数组未读元素
        void endArray() override;

        /**
         * \brief 若当前容器还有未读元素，则把剩余计数减 1
         * \return mRemainElems 为空或栈顶剩余为 0 时返回 false；否则返回 true。不读取元素字节
         */
        bool nextElement() override;

        /**
         * \brief 读 keyOnly 标志和元素个数，并压入栈帧
         * \remarks keyOnly 非 0 时每个元素算 1 个值，否则算 2 个值。该标志不返回给调用方
         */
        void beginMap() override;

        /// 转调 endContainer，补齐当前关联容器未读元素
        void endMap() override;

        /// 不读任何字节
        void beginMapEntry() override {}
        /// 不读任何字节
        void readMapKeyTag() override {}
        /// 不读任何字节
        void readMapValueTag() override {}
        /// 不读任何字节
        void endMapEntry() override {}

        /**
         * \brief 返回 mVersion
         * \return readHeader 在 magic 通过后写入的版本。magic 失败时仍是先前的值，初始为 0。
         *         版本不被支持时这里仍是读到的那个版本号
         */
        uint16_t getVersion() const { return mVersion; }

    private:
        /**
         * \brief 一个容器层级的剩余元素状态。
         */
        struct ElemFrame
        {
            /// 该层尚未读取的元素个数。
            uint64_t remain {0};
            /// 每个元素占几个值：顺序容器与 set 为 1，键值对容器为 2。
            uint32_t valuesPerElem {1};
        };

        /**
         * \brief 弹出栈顶容器帧，并跳过尚未读取的元素
         * \remarks 栈空时直接返回。每个剩余元素按 valuesPerElem 次调用 skipValue
         */
        void endContainer();

        /// 绑定的输入数据流。
        DataStream &mStream;
        /// 各嵌套层级对象体中尚未读取的属性个数。
        TArray<uint64_t> mRemainProps;
        /// 各嵌套层级容器中尚未读取的元素状态。
        TArray<ElemFrame> mRemainElems;
        /// readHeader 在 magic 通过后写入的版本。magic 失败时保持原值，初始为 0
        uint16_t mVersion{0};
    };
}


#endif    /*__T3D_BIN_ARCHIVE_H__*/
