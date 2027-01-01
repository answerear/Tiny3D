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
#include "Edit/EditorPropertyHandle.h"
#include "Undo/UndoTransaction.h"
#include "Undo/UndoManager.h"

namespace Tiny3D
{
    namespace Editor
    {
        /// 创建内置场景节点预设种类（对应 Hierarchy Create 菜单）
        enum class CreateNodeKind : uint8_t
        {
            kEmpty = 0,
            kCamera,
            kLight,
            kGeometry
        };

        /// Gizmo / Transform 连续编辑会话的每目标 TRS 快照（四元数基线，非欧拉角）
        struct TransformTRSSnapshot
        {
            UUID       ownerId {UUID::INVALID};
            UUID       transform3DId {UUID::INVALID};
            Vector3    position {Vector3::ZERO};
            Quaternion orientation {Quaternion::IDENTITY};
            Vector3    scaling {Vector3::UNIT_SCALE};
        };

        /**
         * \brief 编辑器统一业务编辑入口（ED-02）
         * \remarks
         *  - 所有面板（Inspector / Hierarchy / Gizmo / Menu / 快捷键）的写操作必须经本服务；
         *  - 统一处理纯值属性编辑、多目标编辑、连续拖拽/输入会话、Gizmo TRS 会话、结构编辑与复合事务；
         *  - 连续编辑预览期间绝不提前入栈，支持 Esc / 失焦 / 控件消失 / 失败时自动还原初始值，
         *    提交时使用 alreadyAppliedInPreview = true 避免重复触发 setter。
         */
        class EditorEditService
            : public Allocator
            , public Singleton<EditorEditService>
        {
        public:
            EditorEditService() = default;
            ~EditorEditService() override = default;

            //------------------------------------------------------------------
            // 1. 普通属性修改（支持单/多目标与 800ms 合并窗）
            //------------------------------------------------------------------
            TResult setProperty(const EditorPropertyHandle &handle,
                const RTTRVariant &newValue,
                const String &label = "",
                const String &mergeKey = "");

            /// 便捷接口：切换单个或多个 GameObject 的 Active 状态
            TResult setGameObjectsActive(const DocumentKey &docKey,
                const TArray<UUID> &ownerIds, bool active,
                const String &label = "Toggle Active State");

            /// 便捷接口：修改组件启用开关
            TResult setComponentEnabled(const DocumentKey &docKey,
                const UUID &ownerId, const UUID &componentId, bool enabled,
                const String &label = "Toggle Component Enabled");

            /// 便捷接口：重命名单个 GameObject
            TResult renameGameObject(const DocumentKey &docKey,
                const UUID &ownerId, const String &newName,
                const String &label = "Rename GameObject");

            //------------------------------------------------------------------
            // 2. 连续编辑会话（属性拖拽/输入框，支持多选、Esc 取消、控件消失防挂死）
            //------------------------------------------------------------------
            TResult beginContinuousPropertyEdit(const EditorPropertyHandle &handle,
                const String &label = "");

            TResult updateContinuousPropertyEdit(const EditorPropertyHandle &handle,
                const RTTRVariant &previewValue);

            TResult endContinuousPropertyEdit(const EditorPropertyHandle &handle, bool commit);

            bool hasActiveContinuousEdit(const String &sessionKey = "") const;

            /// 在保存 / 切文档 / 进 Play / 控件消失前收敛全部进行中的连续编辑会话
            void finishAllContinuousEdits(bool commit);
            void finishDocumentContinuousEdits(const DocumentKey &docKey, bool commit);

            //------------------------------------------------------------------
            // 3. Gizmo / Transform 连续编辑会话（统一保存四元数 TRS 基线）
            //------------------------------------------------------------------
            TResult beginTransformSession(const DocumentKey &docKey,
                const TArray<UUID> &ownerIds, const String &label = "Transform");

            TResult updateTransformPreview(const DocumentKey &docKey,
                const TArray<TransformTRSSnapshot> &previewStates);

            TResult endTransformSession(const DocumentKey &docKey, bool commit);

            bool hasActiveTransformSession(const DocumentKey &docKey) const;

            //------------------------------------------------------------------
            // 4. 结构编辑（统一走帧末安全点执行与原子补偿）
            //------------------------------------------------------------------

            /// 创建 GameObject（可选挂到 parentId，若为 UUID::INVALID 则挂到场景根节点；支持在活动事务中返回新建节点临时键）
            TResult createGameObject(const DocumentKey &docKey,
                const String &name,
                const UUID &parentId,
                CreateNodeKind kind = CreateNodeKind::kEmpty,
                TempObjectKey *outCreatedKey = nullptr,
                UndoManager::CompletionCallback onComplete = nullptr);

            /// 删除一组 GameObject（自动祖先剪枝、拒绝删除场景根节点）
            TResult deleteGameObjects(const DocumentKey &docKey,
                const TArray<UUID> &rootIds,
                UndoManager::CompletionCallback onComplete = nullptr);

            /// 复制一组 GameObject（使用纯值共享重映射表 RemapIds，保持跨子树内部引用一致）
            TResult duplicateGameObjects(const DocumentKey &docKey,
                const TArray<UUID> &rootIds,
                TArray<UUID> *outCreatedRootIds = nullptr,
                UndoManager::CompletionCallback onComplete = nullptr);

            /// 在目标 GameObject 上添加组件（支持同事务新建对象）
            TResult addComponent(const DocumentKey &docKey,
                const UUID &ownerId,
                const String &componentTypeName,
                TempComponentKey *outCreatedKey = nullptr,
                UndoManager::CompletionCallback onComplete = nullptr);

            /// 按精确组件 UUID 删除组件（杜绝按类型名删首项误删同类组件）
            TResult removeComponent(const DocumentKey &docKey,
                const UUID &ownerId,
                const UUID &componentId,
                UndoManager::CompletionCallback onComplete = nullptr);

            /// 重置组件全部可重置属性到类型默认值（采集默认值不污染全局组件注册表）
            TResult resetComponent(const DocumentKey &docKey,
                const UUID &ownerId,
                const UUID &componentId,
                UndoManager::CompletionCallback onComplete = nullptr);

            /// 重排/跨父移动节点（禁止将节点移动到自身或后代，禁止移动场景根）
            TResult setParent(const DocumentKey &docKey,
                const UUID &nodeId,
                const UUID &newParentId,
                size_t targetIndex = static_cast<size_t>(-1),
                bool preserveWorldTransform = false,
                UndoManager::CompletionCallback onComplete = nullptr);

            //------------------------------------------------------------------
            // 5. 复合编辑事务入口
            //------------------------------------------------------------------
            std::unique_ptr<ScopedUndoTransaction> beginTransaction(
                const DocumentKey &docKey, const String &label, const String &mergeKey = "");

        private:
            struct ContinuousPropertySession
            {
                String                    sessionKey {};
                DocumentKey               docKey {};
                String                    label {};
                String                    targetTypeName {};
                String                    propPath {};
                RefSemantics              refSemantics {RefSemantics::kPlainValue};
                TArray<PropertyTargetKey> targets {};
                TArray<EncodedValue>      initialValues {};
                TArray<EncodedValue>      lastPreviewValues {};
                bool                      hasPreviewChanged {false};
                SelectionSnapshot         selectionBefore {};
            };

            struct ContinuousTransformSession
            {
                DocumentKey                  docKey {};
                String                       label {};
                TArray<TransformTRSSnapshot> initialStates {};
                TArray<TransformTRSSnapshot> latestStates {};
                bool                         hasPreviewChanged {false};
                SelectionSnapshot            selectionBefore {};
            };

            TResult restorePropertySessionToInitial(const ContinuousPropertySession &session);
            TResult restoreTransformSessionToInitial(const ContinuousTransformSession &session);

            TUnorderedMap<String, ContinuousPropertySession> mPropertySessions {};
            TUnorderedMap<DocumentKey, ContinuousTransformSession, DocumentKeyHash> mTransformSessions {};
        };

        #define EDIT_SERVICE (EditorEditService::getInstance())
    }
}
