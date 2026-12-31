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

#include "Documents/EditorDocumentTypes.h"
#include "Edit/EditorObjectSnapshot.h"
#include "SelectionManager.h"

namespace Tiny3D
{
    namespace Editor
    {
        /// 5 类原子撤销操作枚举
        enum class UndoOpKind : uint8_t
        {
            kNone = 0,
            kProperty,
            kComponentSnapshot,
            kComponentLifecycle,
            kGameObjectLifecycle,
            kHierarchyReparent
        };

        /// 原子操作 1：单个纯值属性变更（GameObject 或 Component）
        struct PropertyOp
        {
            UUID         ownerId {UUID::INVALID};
            UUID         componentId {UUID::INVALID}; ///< UUID::INVALID 表示目标为 GameObject 本身
            String       targetTypeName {};
            String       propPath {};
            EncodedValue oldValue {};
            EncodedValue newValue {};
            bool         alreadyAppliedInPreview {false};

            size_t memoryFootprint() const
            {
                return sizeof(*this)
                    + targetTypeName.capacity()
                    + propPath.capacity()
                    + oldValue.memoryFootprint()
                    + newValue.memoryFootprint();
            }
        };

        /// 原子操作 2：组件多属性整包快照变更（如 ResetComponent / 多分量原子写入）
        struct ComponentSnapshotOp
        {
            UUID        ownerId {UUID::INVALID};
            UUID        componentId {UUID::INVALID};
            String      targetTypeName {};
            PropertyBag oldBag {};
            PropertyBag newBag {};
            bool        alreadyAppliedInPreview {false};

            size_t memoryFootprint() const
            {
                return sizeof(*this)
                    + targetTypeName.capacity()
                    + oldBag.memoryFootprint()
                    + newBag.memoryFootprint();
            }
        };

        /// 原子操作 3：组件增删生命周期
        enum class ComponentLifecycleAction : uint8_t
        {
            kAdd = 0,
            kRemove
        };

        struct ComponentLifecycleOp
        {
            ComponentLifecycleAction action {ComponentLifecycleAction::kAdd};
            ComponentRecord          record {};

            size_t memoryFootprint() const
            {
                return sizeof(*this) + record.memoryFootprint();
            }
        };

        /// 原子操作 4：GameObject 子树（单/多根）创建与删除生命周期
        enum class GameObjectLifecycleAction : uint8_t
        {
            kCreate = 0,
            kDelete
        };

        struct GameObjectLifecycleOp
        {
            GameObjectLifecycleAction action {GameObjectLifecycleAction::kCreate};
            ObjectGraphSnapshot       snapshot {};

            size_t memoryFootprint() const
            {
                return sizeof(*this) + snapshot.memoryFootprint();
            }
        };

        /// 原子操作 5：节点父子拓扑重排与跨父移动
        struct HierarchyReparentOp
        {
            UUID       nodeId {UUID::INVALID};
            UUID       oldParentId {UUID::INVALID};
            size_t     oldChildIndex {0};
            UUID       newParentId {UUID::INVALID};
            size_t     newChildIndex {0};
            bool       hasLocalTransform {false};
            Vector3    oldLocalPos {Vector3::ZERO};
            Quaternion oldLocalRot {Quaternion::IDENTITY};
            Vector3    oldLocalScale {Vector3::UNIT_SCALE};
            Vector3    newLocalPos {Vector3::ZERO};
            Quaternion newLocalRot {Quaternion::IDENTITY};
            Vector3    newLocalScale {Vector3::UNIT_SCALE};

            size_t memoryFootprint() const
            {
                return sizeof(*this);
            }
        };

        /// 统一原子操作包装（纯值，不含裸指针与活对象）
        struct UndoOp
        {
            UndoOpKind            kind {UndoOpKind::kNone};
            PropertyOp            propertyOp {};
            ComponentSnapshotOp   componentSnapshotOp {};
            ComponentLifecycleOp  componentLifecycleOp {};
            GameObjectLifecycleOp gameObjectLifecycleOp {};
            HierarchyReparentOp   reparentOp {};

            bool isStructural() const
            {
                return kind == UndoOpKind::kComponentLifecycle
                    || kind == UndoOpKind::kGameObjectLifecycle
                    || kind == UndoOpKind::kHierarchyReparent;
            }

            size_t memoryFootprint() const;

            static UndoOp makeProperty(PropertyOp op)
            {
                UndoOp u;
                u.kind = UndoOpKind::kProperty;
                u.propertyOp = std::move(op);
                return u;
            }

            static UndoOp makeComponentSnapshot(ComponentSnapshotOp op)
            {
                UndoOp u;
                u.kind = UndoOpKind::kComponentSnapshot;
                u.componentSnapshotOp = std::move(op);
                return u;
            }

            static UndoOp makeComponentLifecycle(ComponentLifecycleOp op)
            {
                UndoOp u;
                u.kind = UndoOpKind::kComponentLifecycle;
                u.componentLifecycleOp = std::move(op);
                return u;
            }

            static UndoOp makeGameObjectLifecycle(GameObjectLifecycleOp op)
            {
                UndoOp u;
                u.kind = UndoOpKind::kGameObjectLifecycle;
                u.gameObjectLifecycleOp = std::move(op);
                return u;
            }

            static UndoOp makeHierarchyReparent(HierarchyReparentOp op)
            {
                UndoOp u;
                u.kind = UndoOpKind::kHierarchyReparent;
                u.reparentOp = std::move(op);
                return u;
            }
        };

        /// 单条历史提交记录（可含多个原子操作，对应用户一次 Undo/Redo 步进）
        struct UndoRecord
        {
            String            label {};
            String            mergeKey {};
            uint64_t          timestampMs {0};
            HistoryStateID    stateIDBefore {kInvalidHistoryStateID};
            HistoryStateID    stateIDAfter {kInvalidHistoryStateID};
            SelectionSnapshot selectionBefore {};
            SelectionSnapshot selectionAfter {};
            TArray<UndoOp>    ops {};
            bool              needsFrameEnd {false};
            size_t            memoryBytes {0};

            void recalculateMetadata();
        };

        /// 事务/回放后统一的合并刷新上下文（替代面板零散立即刷新）
        struct UndoPostContext
        {
            DocumentKey docKey {};
            bool        hierarchyDirty {false};
            bool        inspectorDirty {false};
            bool        prefabDirty {false};
            bool        needsCameraRebind {false};
            bool        selectionChanged {false};
            bool        isUndoOrRedo {false};
            TArray<UUID> affectedObjects {};
            TArray<UUID> removedObjects {};
        };

        /// 故障注入配置（仅用于 V5 原子补偿与恢复态测试）
        struct UndoFaultInjection
        {
            bool    enabled {false};
            bool    failOnExecute {false};
            bool    failOnCompensate {false};
            size_t  targetOpIndex {0};
            TResult injectedError {T3D_ERR_FAIL};
        };

        /// 回放方向
        enum class ReplayDirection : uint8_t
        {
            kForwardCommit = 0, ///< 首次事务提交（尊重 alreadyAppliedInPreview）
            kUndo,              ///< 逆向撤销
            kRedo               ///< 正向重做（总是实际应用）
        };

        /**
         * \brief 6 阶段执行器：负责预校验（含同事务虚拟创建/删除态）、执行、逆序补偿与最终提交
         */
        class UndoExecutor final
        {
        public:
            /// 预校验全部操作在当前 Scene 下是否可安全执行（支持同事务先建后改）
            static TResult prevalidate(Scene &scene, const TArray<UndoOp> &ops,
                ReplayDirection direction, String &outDiagnostic);

            /// 执行 6 阶段协议的 Phase 2~5（预校验 -> 执行 -> 失败逆序补偿 -> 提交/终结）
            static TResult executeOps(Scene &scene, const TArray<UndoOp> &ops,
                ReplayDirection direction,
                UndoPostContext &outPostCtx,
                String &outDiagnostic,
                const UndoFaultInjection *fault = nullptr);

            /// 校验单条历史记录中全部操作是否与当前 RTTR 类型/字段 Schema 兼容（供热重载使用）
            static TResult validateRecordSchema(const UndoRecord &record, String &outDiagnostic);
        };
    }
}
