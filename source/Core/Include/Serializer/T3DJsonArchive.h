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

#ifndef __T3D_JSON_ARCHIVE_H__
#define __T3D_JSON_ARCHIVE_H__


#include "Serializer/T3DSerializeArchive.h"
#include "IO/T3DDataStream.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------
    //
    // T3D JSON 文本格式：
    //
    // { "Magic":"T3D", "Version":"0.0.1", "Object": <Value> }
    //
    // 每个 <Value> 都被包进一层 {RTTI_Type, RTTI_Value} 信封：
    //   标量     : { "RTTI_Type":"int32_t",  "RTTI_Value": 5 }
    //   对象     : { "RTTI_Type":"Tiny3D::X","RTTI_Value": { "prop": <Value> } }
    //   顺序容器 : { "RTTI_Type":"...",      "RTTI_Value": [ <Value>, ... ] }
    //   关联容器 : { "RTTI_Type":"...",      "RTTI_Value":
    //                [ { "RTTI_Map_Key": <Value>,
    //                    "RTTI_Map_Value": <Value> }, ... ] }
    //   set 容器 : RTTI_Value 直接是 [ <Value>, ... ]
    //
    // 版本与兼容策略（与 T3DBinArchive.h 一致）：
    //   - kVersionStr 描述的是**容器编码**（头部三键、信封两键、键值对条目的键名
    //     与嵌套形状），与资产内容的 schema 无关。
    //   - 属性增删改名等 schema 变化**不需要**升版本，由共享遍历层的前向兼容规则
    //     承担（见 T3DRttrArchive.h 的行为基线）。
    //   - readHeader 只校验 Magic/Version/Object 三个键**存在**，不比对版本字面量，
    //     以免旧资产因版本号变化被拒读。真要按版本分叉解码时才需要改这里。
    //   - JSON 表达不出的信息靠 RTTI_Type 名补：数字宽度、顺序容器与关联容器之分。
    //     因此**类型名不是装饰，改动 RTTR 注册名会影响可读性**。
    //
    //--------------------------------------------------------------------------

    /**
     * \brief JSON 文本格式的键名与版本常量。
     */
    namespace JsonArchiveIO
    {
        /// 顶层 Magic 键名。
        constexpr const char *kMagicKey    = "Magic";
        /// 顶层 Magic 取值。
        constexpr const char *kMagicValue  = "T3D";
        /// 顶层 Version 键名。
        constexpr const char *kVersionKey  = "Version";
        /// 容器编码版本字面量，语义见文件头注释中的「版本与兼容策略」。
        constexpr const char *kVersionStr  = "0.0.1";
        /// 顶层根对象键名。
        constexpr const char *kObjectKey   = "Object";

        /// 值信封中的 RTTI 类型键名。
        constexpr const char *kTypeKey     = "RTTI_Type";
        /// 值信封中的 RTTI 值键名。
        constexpr const char *kValueKey    = "RTTI_Value";
        /// 键值对条目中的 key 侧键名。
        constexpr const char *kMapKeyKey   = "RTTI_Map_Key";
        /// 键值对条目中的 value 侧键名。
        constexpr const char *kMapValueKey = "RTTI_Map_Value";
    }

    //--------------------------------------------------------------------------

    /**
     * \brief JSON 文本写入归档后端。
     * \remarks rapidjson 依赖完全隐藏在实现文件的 Impl 中，避免污染引擎公共头。
     */
    class T3D_ENGINE_API JsonArchiveWriter : public IArchiveWriter
    {
    public:
        /**
         * \brief 构造写入后端。
         * \param [in,out] stream : 输出数据流，生命周期须覆盖本对象
         */
        explicit JsonArchiveWriter(DataStream &stream);

        /// delete mImpl，并把指针置为 nullptr
        ~JsonArchiveWriter() override;

        /// 写出顶层对象，并依次写入 Magic、Version、Object 三个键；Object 的值留给后续写入
        void beginDocument() override;
        /// 结束 beginDocument 打开的顶层对象
        void endDocument() override;

        /// 开始一个 JSON 对象，作为 {RTTI_Type, RTTI_Value} 信封
        void beginValue() override;
        /// 结束 beginValue 打开的信封对象
        void endValue() override;

        /**
         * \brief 写类型标签后写入 JSON null
         * \param [in] typeName : 写入 RTTI_Type 的类型名
         */
        void writeNull(const rttr::string_view &typeName) override;

        /**
         * \brief 写类型标签后写入 JSON 布尔
         * \param [in] typeName : 写入 RTTI_Type 的类型名
         * \param [in] value : 写入 RTTI_Value 的布尔值
         */
        void writeBool(const rttr::string_view &typeName, bool value) override;

        /**
         * \brief 写类型标签后写入 JSON 整数
         * \param [in] typeName : 写入 RTTI_Type 的类型名
         * \param [in] kind : 仅区分 I64 与其它。I64 调用 Int64；其余先转成 int32_t 再调用 Int
         * \param [in] value : 待写整数
         */
        void writeInt(const rttr::string_view &typeName, ArchiveKind kind,
            int64_t value) override;

        /**
         * \brief 写类型标签后写入 JSON 无符号整数
         * \param [in] typeName : 写入 RTTI_Type 的类型名
         * \param [in] kind : 仅区分 U64 与其它。U64 调用 Uint64；其余先转成 uint32_t 再调用 Uint
         * \param [in] value : 待写整数
         */
        void writeUint(const rttr::string_view &typeName, ArchiveKind kind,
            uint64_t value) override;

        /**
         * \brief 写类型标签后写入 JSON double
         * \param [in] typeName : 写入 RTTI_Type 的类型名
         * \param [in] kind : 不参与编码，F32 与 F64 都写成 Double
         * \param [in] value : 待写浮点数
         */
        void writeReal(const rttr::string_view &typeName, ArchiveKind kind,
            double value) override;

        /**
         * \brief 写类型标签后写入 JSON 字符串
         * \param [in] typeName : 写入 RTTI_Type 的类型名
         * \param [in] value : 写入 RTTI_Value 的字符串
         */
        void writeString(const rttr::string_view &typeName,
            const String &value) override;

        /**
         * \brief 写类型标签后按可用信息写枚举
         * \param [in] typeName : 写入 RTTI_Type 的类型名
         * \param [in] name : nameValid 为真时写入的枚举名
         * \param [in] nameValid : 为真时把 name 写成字符串
         * \param [in] value : name 不可用且 valueValid 为真时写成 Uint64
         * \param [in] valueValid : name 不可用时，为真写数值，为假写 JSON null
         */
        void writeEnum(const rttr::string_view &typeName, const String &name,
            bool nameValid, uint64_t value, bool valueValid) override;

        /**
         * \brief 把字节块编码成 base64，再包进一层字符串值信封
         * \param [in] data : 原始字节。size 为 0 时编码循环不读取它
         * \param [in] size : 字节数
         * \remarks 外层 RTTI_Type 固定为 Buffer，内层 RTTI_Type 固定为字符串类型名
         */
        void writeBuffer(const uint8_t *data, size_t size) override;

        /**
         * \brief 把 UUID 的字符串形式包进一层字符串值信封
         * \param [in] uuid : 调用 toString 后写入
         * \remarks 外层 RTTI_Type 固定为 UUID，内层 RTTI_Type 固定为字符串类型名
         */
        void writeUuid(const UUID &uuid) override;

        /**
         * \brief 写类型标签并开始 RTTI_Value 对象
         * \param [in] typeName : 写入 RTTI_Type 的运行时类型名
         * \param [in] propertyCount : 不写入
         */
        void beginObject(const rttr::string_view &typeName,
            size_t propertyCount) override;

        /**
         * \brief 把属性名写入当前对象的键位置
         * \param [in] name : 属性名字节。实现调用 rapidjson String；在期待键时它就是键名
         */
        void writePropertyName(const rttr::string_view &name) override;

        /// 结束 beginObject 打开的对象
        void endObject() override;

        /**
         * \brief 写类型标签并开始 JSON 数组
         * \param [in] typeName : 写入 RTTI_Type 的容器类型名
         * \param [in] count : 不写入
         */
        void beginArray(const rttr::string_view &typeName,
            size_t count) override;

        /// 结束 beginArray 打开的数组
        void endArray() override;

        /**
         * \brief 写类型标签并开始 JSON 数组
         * \param [in] typeName : 写入 RTTI_Type 的容器类型名
         * \param [in] keyOnly : 不写入。set 与 map 都是数组，条目形状由遍历层决定
         * \param [in] count : 不写入
         */
        void beginMap(const rttr::string_view &typeName, bool keyOnly,
            size_t count) override;

        /// 结束 beginMap 打开的数组
        void endMap() override;

        /// 开始一个 JSON 对象，作为键值对条目
        void beginMapEntry() override;
        /// 写入键名 RTTI_Map_Key
        void writeMapKeyTag() override;
        /// 写入键名 RTTI_Map_Value
        void writeMapValueTag() override;
        /// 结束 beginMapEntry 打开的对象
        void endMapEntry() override;

    private:
        /// Pimpl：持有 rapidjson PrettyWriter 与输出流桥接。
        struct Impl;
        /// 写入实现，构造时分配、析构时释放。
        Impl *mImpl {nullptr};
    };

    //--------------------------------------------------------------------------

    /**
     * \brief JSON 文本读取归档后端（真流式，不物化 DOM）。
     *
     * \remarks 用 rapidjson::Reader 的 IterativeParseNext 逐 token 拉取，
     *          内部只保留 1 个 token 的前瞻槽。峰值内存为「读缓冲 + 一个 token +
     *          RTTR 对象图本身」。信封内须 RTTI_Type 先于 RTTI_Value，键值对条目
     *          内须键先于值。结构与预期不符时置失败标志，之后的 token 读取变为空操作。
     *          rapidjson 依赖隐藏在 Impl 中。
     */
    class T3D_ENGINE_API JsonArchiveReader : public IArchiveReader
    {
    public:
        /**
         * \brief 构造读取后端。
         * \param [in,out] stream : 输入数据流，生命周期须覆盖本对象
         */
        explicit JsonArchiveReader(DataStream &stream);

        /// delete mImpl，并把指针置为 nullptr
        ~JsonArchiveReader() override;

        /**
         * \brief 扫描顶层键，确认 Magic、Version、Object 都出现过
         * \return 根不是对象时返回 T3D_ERR_PARSE_STREAM；缺 Magic 返回
         *         T3D_ERR_MISSING_MAGIC；缺 Version 返回 T3D_ERR_MISSING_VERSION；
         *         缺 Object 返回 T3D_ERR_MISSING_OBJECT；三者都在时返回 T3D_OK
         * \remarks 不比较 Version 的字面量。遇到 Object 就停止扫描，因此 Magic 与
         *          Version 必须写在 Object 之前。Object 之前的未知键会连同其值被跳过
         */
        TResult readHeader() override;

        /**
         * \brief 进入值信封，按类型名和载荷 token 推断 ArchiveKind
         * \return 信封不是对象，或找不到 RTTI_Value 时写错误并返回 ArchiveKind::Null。
         *         字符串载荷一律返回 ArchiveKind::String。数字宽度优先用已注册的算术类型名，
         *         否则按 JSON 数字形态取 I32 / U32 / I64 / U64 / F64。数组按类型名区分
         *         Map 与 Seq；对象按类型名区分 Buffer、UUID 与 Object
         * \remarks 返回 Null 时会消费掉 null 载荷，使随后的 endValue 仍能配平信封。
         *          数组在 RTTR 查不到类型时，还会按去掉 class/struct 前缀后的
         *          std::map / set / unordered_* 前缀认成 Map，否则为 Seq
         */
        ArchiveKind readKind() override;

        /**
         * \brief 消费值信封的 EndObject
         * \remarks token 不是 EndObject 时标记读取失败，且不消费该 token
         */
        void endValue() override;

        /**
         * \brief 按括号深度跳过当前 JSON 值
         * \remarks 前瞻已是尽头时直接返回。标量只丢掉当前 token；对象和数组一直读到深度归零
         */
        void skipValue() override;

        /**
         * \brief 跳过 readKind 尚未消费的载荷
         * \param [in] kind : Null 时什么都不做，因为 readKind 已经消费了 null token；其它标签调用 skipValue
         */
        void skipPayload(ArchiveKind kind) override;

        /**
         * \brief 读取并消费当前布尔 token
         * \return token 类型是 Bool 时返回其值；否则返回 false
         */
        bool readBool() override;

        /**
         * \brief 读取并消费当前数字 token 的 int64 视图
         * \param [in] kind : 不参与取值
         * \return 当前 token 是数字时返回其 i64；否则返回 0
         */
        int64_t readInt(ArchiveKind kind) override;

        /**
         * \brief 读取并消费当前数字 token 的 uint64 视图
         * \param [in] kind : 不参与取值
         * \return 当前 token 是数字时返回其 u64；否则返回 0
         */
        uint64_t readUint(ArchiveKind kind) override;

        /**
         * \brief 读取并消费当前数字 token 的 double 视图
         * \param [in] kind : 不参与取值
         * \return 当前 token 是数字时返回其 double；否则返回 0.0
         */
        double readReal(ArchiveKind kind) override;

        /**
         * \brief 读取并消费当前字符串 token
         * \return token 类型是 String 时返回其内容；否则返回空字符串
         */
        String readString() override;

        /**
         * \brief 读出内嵌字符串信封，base64 解码后写入 out
         * \param [out] out : 先释放 out.Data。解码结果为空时 Data 置为 nullptr、DataSize 为 0；
         *                    否则重新分配并把解码字节拷进去
         */
        void readBuffer(Buffer &out) override;

        /**
         * \brief 读出内嵌字符串信封并解析为 UUID
         * \param [out] out : 用内层字符串调用 fromString。载荷不是对象时该字符串为空；
         *                 已读到字符串但信封没收尾时，仍用已读到的字符串，并标记读取失败
         */
        void readUuid(UUID &out) override;

        /**
         * \brief 取出 readKind 缓存的类型名，并进入对象载荷
         * \param [out] typeName : 赋值为信封里读到的 RTTI_Type；没有类型名时为空字符串
         * \remarks 载荷不是对象时标记读取失败，且不消费该 token
         */
        void beginObject(String &typeName) override;

        /**
         * \brief 若下一个 token 是键，则取出属性名并消费它
         * \param [out] name : 返回 true 时写入键名；返回 false 时不修改
         * \return 下一个 token 是 Key 时返回 true；遇到对象结束或其它 token 时返回 false
         */
        bool nextProperty(String &name) override;

        /**
         * \brief 消费对象载荷的 EndObject
         * \remarks 不补跳剩余属性。token 不是 EndObject 时标记读取失败，且不消费该 token
         */
        void endObject() override;

        /**
         * \brief 进入数组载荷
         * \return 恒返回 0。流式解析在结束标记出现前不知道元素个数
         * \remarks token 不是 StartArray 时标记读取失败，且不消费该 token
         */
        uint64_t beginArray() override;

        /**
         * \brief 消费数组的 EndArray
         * \remarks token 不是 EndArray 时标记读取失败，且不消费该 token
         */
        void endArray() override;

        /**
         * \brief 看下一个 token 是不是还有元素
         * \return 前瞻类型不是 EndArray 且不是 None 时返回 true。不消费 token
         */
        bool nextElement() override;

        /// 转调 beginArray。关联容器在 JSON 里也是数组
        void beginMap() override;

        /// 转调 endArray
        void endMap() override;

        /**
         * \brief 进入键值对条目对象
         * \remarks token 不是 StartObject 时标记读取失败，且不消费该 token
         */
        void beginMapEntry() override;

        /**
         * \brief 消费一个键，并期望它是 RTTI_Map_Key
         * \remarks 当前不是 Key 时标记读取失败。键名不符时只写警告，不改变失败标志
         */
        void readMapKeyTag() override;

        /**
         * \brief 消费一个键，并期望它是 RTTI_Map_Value
         * \remarks 当前不是 Key 时标记读取失败。键名不符时只写警告，不改变失败标志
         */
        void readMapValueTag() override;

        /**
         * \brief 消费条目对象的 EndObject
         * \remarks token 不是 EndObject 时标记读取失败，且不消费该 token
         */
        void endMapEntry() override;

    private:
        /// Pimpl：持有 rapidjson Reader、1-token 前瞻槽与读流桥接。
        struct Impl;
        /// 读取实现，构造时分配、析构时释放。
        Impl *mImpl {nullptr};
    };
}


#endif    /*__T3D_JSON_ARCHIVE_H__*/
