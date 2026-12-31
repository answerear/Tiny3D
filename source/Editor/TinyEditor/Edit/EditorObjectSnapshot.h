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

#pragma once

#include <Tiny3D.h>

namespace Tiny3D
{
    namespace Editor
    {
        /// 单个编码值的最大容量上限（防异常大负载耗尽历史内存预算）
        constexpr size_t kMaxEncodedValueBytes = 8 * 1024 * 1024;
        constexpr uint8_t kEncodedValueFormatVersion = 1;

        /// 显式引用语义分类（RemapIds 严格按语义分类重写，杜绝盲扫 UUID）
        enum class RefSemantics : uint8_t
        {
            kPlainValue = 0,        ///< 普通标量/数学/字符串/结构体值
            kGameObjectRef,         ///< 场景内 GameObject UUID 引用（含 PrefabInstance 实例映射）
            kComponentRef,          ///< 场景内 Component UUID 引用
            kAssetRef,              ///< 外部资产 UUID 引用（Mesh/Material/Prefab 等，复制时不改）
            kPrefabTemplateKey,     ///< Prefab 模板键（MappedTemplateUUIDs / Modifications 目标，复制时不改）
            kPlainUUID              ///< 普通数据 UUID（未标注场景对象语义，复制时不盲改）
        };

        /// 编码值底层标签
        enum class EncodedValueKind : uint8_t
        {
            kInvalid = 0,
            kBool,
            kInt8,
            kInt16,
            kInt32,
            kInt64,
            kUInt8,
            kUInt16,
            kUInt32,
            kUInt64,
            kFloat,
            kDouble,
            kString,
            kUUID,
            kVector2,
            kVector3,
            kVector4,
            kQuaternion,
            kColorRGB,
            kColorRGBA,
            kColor4,
            kRadian,
            kDegree,
            kMatrix3,
            kMatrix4,
            kEnum,
            kSequential,
            kStruct
        };

        /// 纯值动态字节流编码值：不持任何活对象指针、SmartPtr 或 RTTRVariant
        struct EncodedValue
        {
            uint8_t          formatVersion {kEncodedValueFormatVersion};
            EncodedValueKind kind {EncodedValueKind::kInvalid};
            String           typeName {};
            RefSemantics     refSemantics {RefSemantics::kPlainValue};
            TArray<uint8_t>  bytes {};

            bool isValid() const
            {
                return formatVersion == kEncodedValueFormatVersion
                    && kind != EncodedValueKind::kInvalid
                    && !typeName.empty()
                    && !bytes.empty();
            }

            size_t memoryFootprint() const
            {
                return sizeof(*this) + typeName.capacity() + bytes.capacity();
            }

            bool operator==(const EncodedValue &rhs) const
            {
                return formatVersion == rhs.formatVersion
                    && kind == rhs.kind
                    && typeName == rhs.typeName
                    && bytes == rhs.bytes;
            }

            bool operator!=(const EncodedValue &rhs) const
            {
                return !(*this == rhs);
            }
        };

        /// 单个属性条目（按路径排序、支持按语义重写引用）
        struct PropertyEntry
        {
            String       path {};
            EncodedValue value {};

            size_t memoryFootprint() const
            {
                return sizeof(*this) + path.capacity() + value.memoryFootprint();
            }

            bool operator==(const PropertyEntry &rhs) const
            {
                return path == rhs.path && value == rhs.value;
            }

            bool operator!=(const PropertyEntry &rhs) const
            {
                return !(*this == rhs);
            }
        };

        /// 属性采集范围
        enum class PropertyScope : uint8_t
        {
            kAllSerialized = 0,     ///< 全部可序列化/可编辑属性（跳过 NO_SERIALIZE 与结构字段）
            kResettableOnly         ///< 仅可重置的可写属性（用于 ResetComponent）
        };

        /// 确定性排序的纯值属性包
        struct PropertyBag
        {
            TArray<PropertyEntry> entries {};

            bool empty() const { return entries.empty(); }
            void clear() { entries.clear(); }

            const PropertyEntry *find(const String &path) const;
            PropertyEntry *find(const String &path);
            void setOrInsert(const String &path, const EncodedValue &value);
            void sortDeterministic();

            /// 计算 before -> after 的差量（返回 after 中有变化的条目）
            static PropertyBag diff(const PropertyBag &before, const PropertyBag &after);

            size_t memoryFootprint() const;

            bool operator==(const PropertyBag &rhs) const { return entries == rhs.entries; }
            bool operator!=(const PropertyBag &rhs) const { return !(*this == rhs); }
        };

        /// 单组件纯值快照（含宿主内组件槽位、更新槽位置、RenderBound UUID 与全部序列化属性）
        struct ComponentRecord
        {
            UUID                           ownerId {UUID::INVALID};
            UUID                           componentId {UUID::INVALID};
            String                         typeName {};
            size_t                         componentIndex {GameObject::ComponentAttachSpec::kAppendIndex};
            bool                           hasSlotHint {false};
            GameObject::UpdateSlotKind     slotKind {GameObject::UpdateSlotKind::kPresetSlot};
            int32_t                        presetSlotKey {-1};
            String                         fallbackSlotKey {};
            size_t                         indexInSlot {GameObject::ComponentAttachSpec::kAppendIndex};
            bool                           enabled {true};
            UUID                           renderBoundUUID {UUID::INVALID};
            PropertyBag                    properties {};

            GameObject::ComponentAttachSpec toAttachSpec() const
            {
                GameObject::ComponentAttachSpec spec;
                spec.componentIndex = componentIndex;
                spec.hasSlotHint = hasSlotHint;
                spec.slotKind = slotKind;
                spec.presetSlotKey = presetSlotKey;
                spec.fallbackSlotKey = fallbackSlotKey;
                spec.indexInSlot = indexInSlot;
                return spec;
            }

            size_t memoryFootprint() const;
        };

        /// 单个 GameObject 节点的纯值快照
        struct NodeRecord
        {
            UUID                     nodeId {UUID::INVALID};
            String                   name {};
            bool                     activeSelf {true};
            uint32_t                 cameraMask {0};
            UUID                     parentId {UUID::INVALID};
            size_t                   childIndex {0};
            TArray<ComponentRecord>  components {};
            TArray<UUID>             childIds {};

            size_t memoryFootprint() const;
        };

        /// 顶层子树根的挂接定位信息
        struct GraphPlacement
        {
            UUID   rootId {UUID::INVALID};
            UUID   parentId {UUID::INVALID};
            size_t childIndex {0};
        };

        /// 指向或跨越对象图边界的外部引用边
        struct ExternalRefEdge
        {
            UUID         sourceOwnerId {UUID::INVALID};
            UUID         sourceComponentId {UUID::INVALID};
            String       propertyPath {};
            UUID         targetId {UUID::INVALID};
            RefSemantics semantics {RefSemantics::kPlainValue};

            size_t memoryFootprint() const
            {
                return sizeof(*this) + propertyPath.capacity();
            }
        };

        /// 完整对象图纯值快照（支持单/多根，按前序存储所有节点）
        struct ObjectGraphSnapshot
        {
            TArray<GraphPlacement>  roots {};
            TArray<NodeRecord>      nodes {};
            TArray<ExternalRefEdge> externalRefs {};

            bool empty() const { return nodes.empty(); }
            void clear()
            {
                roots.clear();
                nodes.clear();
                externalRefs.clear();
            }

            const NodeRecord *findNode(const UUID &nodeId) const;
            size_t memoryFootprint() const;
        };

        /// 对象图准备模式
        enum class PrepareGraphMode : uint8_t
        {
            kPreserveIds = 0,       ///< 保留原始 UUID（用于撤销删除 / 重做创建）
            kRemapIds               ///< 跨多根共享重映射表重新分配 UUID（用于 Duplicate / 粘贴）
        };

        using UUIDRemapTable = TUnorderedMap<UUID, UUID, UUIDHash, UUIDEqual>;

        /**
         * \brief 编辑器对象快照与纯值编解码服务
         * \remarks 所有编解码、采集与重映射均严格操作纯值结构，
         *          不保留任何活对象指针，不隐式构造已注册引擎对象。
         */
        class EditorObjectSnapshot final
        {
        public:
            /// 判定某类型的属性引用语义
            static RefSemantics classifyPropertyRefSemantics(const RTTRType &ownerType,
                const String &propName, const rttr::property &prop);

            /// 判断某属性是否属于应从 PropertyBag 跳过的结构或非序列化属性
            static bool shouldSkipProperty(const RTTRType &ownerType,
                const rttr::property &prop, PropertyScope scope);

            /// 编码 RTTRVariant 到纯值字节流（拒绝裸指针、SmartPtr、Object 实例与超大容量）
            static TResult encodeVariant(const RTTRVariant &value,
                RefSemantics semantics, EncodedValue &out,
                size_t maxBytes = kMaxEncodedValueBytes);

            /// 按目标期望 RTTRType 解码纯值字节流（严格校验版本、边界与无尾随字节）
            static TResult decodeVariant(const EncodedValue &encoded,
                const RTTRType &expectedType, RTTRVariant &out);

            /// 校验编码值与当前反射 Schema 的兼容性（供插件热重载历史校验使用）
            static TResult validateEncodedValueSchema(const EncodedValue &encoded,
                const RTTRType &expectedType);

            /// 按显式语义表重写 EncodedValue 中的内部对象/组件 UUID 引用（仅操作字节流）
            static TResult remapEncodedValueUUIDs(EncodedValue &encoded,
                const UUIDRemapTable &remapTable);

            /// 采集对象（GameObject 或 Component）的属性包
            static TResult captureProperties(const RTTRObject &obj, const RTTRType &type,
                PropertyScope scope, PropertyBag &out);

            /// 将单个编码属性写回目标对象（Camera::Order 走受控 trySetCameraOrder）
            static TResult applyProperty(RTTRObject &obj, const RTTRType &type,
                const String &propPath, const EncodedValue &value);

            /// 将整个属性包写回目标对象
            static TResult applyPropertyBag(RTTRObject &obj, const RTTRType &type,
                const PropertyBag &bag);

            /// 采集场景中单个组件的完整纯值快照（含布局与 RenderBound UUID）
            static TResult captureComponent(Scene &scene, const UUID &ownerId,
                const UUID &componentId, ComponentRecord &out);

            /// 采集组件类型的默认属性快照（通过离图延迟构造，不注册到全局组件表）
            static TResult captureComponentDefault(GameObject &owner, const RTTRType &type,
                PropertyScope scope, PropertyBag &out);

            /// 采集单个或多个根节点的纯值对象图快照（自动做祖先剪枝，零活对象构造）
            static TResult captureGraph(Scene &scene, const TArray<UUID> &rootIds,
                ObjectGraphSnapshot &out);

            /// 纯值准备对象图（PreserveIds 或跨多根共享表的两遍 RemapIds，零活对象构造）
            static TResult prepareGraph(const ObjectGraphSnapshot &source,
                PrepareGraphMode mode, ObjectGraphSnapshot &out,
                UUIDRemapTable *outRemap = nullptr);
        };
    }
}
