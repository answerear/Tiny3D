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

namespace Tiny3D
{
    namespace Editor
    {
        /// 选集项种类
        enum class SelectionKind : uint8_t
        {
            kNone = 0,
            kGameObject,
            kAsset
        };

        /// 纯值选集键（不含任何活对象指针，可安全跨撤销/重做保存）
        struct SelectionKey
        {
            SelectionKind kind {SelectionKind::kNone};
            DocumentKey   docKey {};
            UUID          id {UUID::INVALID};

            bool isValid() const
            {
                return kind != SelectionKind::kNone && id != UUID::INVALID;
            }

            bool operator==(const SelectionKey &rhs) const
            {
                return kind == rhs.kind && docKey == rhs.docKey && id == rhs.id;
            }

            bool operator!=(const SelectionKey &rhs) const
            {
                return !(*this == rhs);
            }

            static SelectionKey makeGameObject(const DocumentKey &docKey, const UUID &uuid)
            {
                SelectionKey k;
                k.kind = SelectionKind::kGameObject;
                k.docKey = docKey;
                k.id = uuid;
                return k;
            }

            static SelectionKey makeAsset(const UUID &uuid)
            {
                SelectionKey k;
                k.kind = SelectionKind::kAsset;
                k.id = uuid;
                return k;
            }
        };

        /// 可序列化/可恢复的选集快照（含去重有序键、主选与范围选择锚点）
        struct SelectionSnapshot
        {
            TArray<SelectionKey> items {};
            SelectionKey         active {};
            SelectionKey         anchor {};

            bool empty() const { return items.empty(); }

            bool operator==(const SelectionSnapshot &rhs) const
            {
                return items == rhs.items && active == rhs.active && anchor == rhs.anchor;
            }

            bool operator!=(const SelectionSnapshot &rhs) const
            {
                return !(*this == rhs);
            }
        };

        /**
         * \brief 编辑器统一选集管理器（ED-15 阶段 A）
         * \remarks
         *  - 仅保存纯值 SelectionKey，不保存 GameObject* 等裸指针；
         *  - Undo/Redo 结束后调用 restoreSnapshot(snapshot, docKey) 在当前文档中重新解析存活对象并滤除失效项；
         *  - 通过变化回调桥接到旧 kEvtGameObjectSelected 事件，保证零重复广播。
         */
        class SelectionManager
            : public Allocator
            , public Singleton<SelectionManager>
        {
        public:
            using ChangeCallback = TFunction<void(const SelectionSnapshot &prev, const SelectionSnapshot &curr)>;

            SelectionManager() = default;
            ~SelectionManager() override = default;

            /// 捕获当前选集纯值快照
            SelectionSnapshot captureSnapshot() const;

            /// 按当前文档重新解析并恢复选集快照（不存在的对象自动过滤）
            void restoreSnapshot(const SelectionSnapshot &snapshot, const DocumentKey &docKey);

            /// 设置单选对象
            void selectSingle(const SelectionKey &key);

            /// 设置一组选中对象
            void setSelection(const TArray<SelectionKey> &keys, const SelectionKey &activeKey = SelectionKey{});

            /// 切换某一项的选中状态（Ctrl+Click）
            void toggleSelection(const SelectionKey &key);

            /// 范围选择（Shift+Click）：按给定显示顺序选择 anchor 到 target 之间的全部项
            void selectRange(const TArray<SelectionKey> &orderedKeys, const SelectionKey &target);

            /// 清空选集
            void clear();

            /// 移除指定文档下的所有失效选中项（例如删除对象后）
            void pruneInvalid(const DocumentKey &docKey);

            /// 清除某文档的全部选中项（例如关闭文档时）
            void clearDocument(const DocumentKey &docKey);

            bool isSelected(const SelectionKey &key) const;
            bool isGameObjectSelected(const DocumentKey &docKey, const UUID &uuid) const;

            const SelectionSnapshot &getSnapshot() const { return mSnapshot; }
            const TArray<SelectionKey> &getItems() const { return mSnapshot.items; }
            const SelectionKey &getActive() const { return mSnapshot.active; }
            const SelectionKey &getAnchor() const { return mSnapshot.anchor; }

            /// 便捷接口：在当前活动文档中获取选中的 GameObject UUID 列表与当前主选 GameObject*
            TArray<UUID> getSelectedGameObjectUUIDs(const DocumentKey &docKey) const;
            UUID getPrimaryGameObjectUUID(const DocumentKey &docKey) const;
            GameObject *resolvePrimaryGameObject(const DocumentKey &docKey) const;

            /// 注册选集变化监听（返回监听句柄 ID，供取消注册）
            uint64_t addChangeListener(ChangeCallback callback);
            void removeChangeListener(uint64_t listenerID);

        private:
            bool isKeyAliveInDocument(const SelectionKey &key, const DocumentKey &docKey) const;
            void applySnapshot(const SelectionSnapshot &next);

            SelectionSnapshot mSnapshot {};
            uint64_t mNextListenerID {1};
            TArray<std::pair<uint64_t, ChangeCallback>> mListeners {};
        };

        #define SELECTION_MGR (SelectionManager::getInstance())
    }
}
