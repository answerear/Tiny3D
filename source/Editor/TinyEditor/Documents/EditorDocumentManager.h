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
        /**
         * \brief 编辑器文档状态管理器（ED-10 阶段 A）
         * \remarks 唯一维护工程代次、文档身份、版本、保存点、脏状态、恢复态与 Play 基线。
         *          isSceneModified() 与 kEvtModifyScene 均由本类向 UI 投影。
         */
        class EditorDocumentManager
            : public Allocator
            , public Singleton<EditorDocumentManager>
        {
        public:
            using SceneResolver = TFunction<Scene *()>;
            using DirtyProjectionCallback = TFunction<void(const DocumentKey &, bool)>;
            using RecoveryCallback = TFunction<TResult(const DocumentKey &)>;

            EditorDocumentManager() = default;
            ~EditorDocumentManager() override = default;

            /// 开启新的工程会话，递增工程代次（同路径重开也分配新代次）
            ProjectEpoch beginProjectSession();

            /// 结束当前工程会话，清理所有文档记录
            void endProjectSession();

            ProjectEpoch getProjectEpoch() const { return mProjectEpoch; }

            /// 当前游戏插件代次（每次热重载/卸载递增）
            PluginEpoch getPluginEpoch() const { return mPluginEpoch; }
            PluginEpoch incrementPluginEpoch();

            /// 打开并登记一份新文档；未命名文档 hasPersistentSavePoint = false
            DocumentKey openDocument(DocumentKind kind, const UUID &assetUUID,
                const String &displayName, bool hasPersistentSavePoint,
                SceneResolver sceneResolver,
                HistoryStateID initialStateID = 1);

            /// 设置当前活动编辑图文档（场景或 Prefab）
            TResult setActiveDocument(const DocumentKey &key);

            DocumentKey getActiveDocument() const { return mActiveDocument; }

            /// 获取指定文档或当前活动文档绑定的实际业务 Scene（禁止返回宿主或错误文档）
            Scene *getScene(const DocumentKey &key) const;
            Scene *getActiveScene() const;

            /// 挂起/恢复/关闭文档
            TResult suspendDocument(const DocumentKey &key);
            TResult resumeDocument(const DocumentKey &key, SceneResolver newResolver = nullptr);
            TResult closeDocument(const DocumentKey &key);

            /// 文档重建或重新挂载时递增 instanceEpoch 并更新 Scene 解析器
            TResult rebuildDocumentInstance(const DocumentKey &key, SceneResolver newResolver);

            /// 更新文档绑定的资产 UUID（例如 Save As 创建新场景资产后）
            TResult setDocumentAssetUUID(const DocumentKey &key, const UUID &assetUUID, const String &displayName = "");

            /// 捕获用于票据校验的不可变版本令牌
            DocumentToken capture(const DocumentKey &key) const;

            /// 校验令牌是否仍与当前文档身份、实例代次、版本和插件代次匹配
            bool isCurrent(const DocumentToken &token) const;

            /// 校验文档键与实例代次是否仍然有效（不要求 revision 相同）
            bool isInstanceCurrent(const DocumentToken &token) const;

            bool hasDocument(const DocumentKey &key) const;
            bool isEditable(const DocumentKey &key) const;
            DocumentStatus getStatus(const DocumentKey &key) const;
            DocumentKind getKind(const DocumentKey &key) const;
            DocumentRevision getRevision(const DocumentKey &key) const;
            UUID getAssetUUID(const DocumentKey &key) const;
            String getDisplayName(const DocumentKey &key) const;
            bool hasPersistentSavePoint(const DocumentKey &key) const;

            /// 文档综合脏状态判定（未命名/无保存点/历史未回保存点/存在非历史修改/恢复态均视为脏）
            bool isDirty(const DocumentKey &key) const;

            /// 当前活动场景文档脏状态投影
            bool isActiveSceneDirty() const;

            /// 设置只读/保存中/冲突状态
            TResult setDocumentStatus(const DocumentKey &key, DocumentStatus status);

            /// 由 ED-02 在已提交历史变化（新编辑 / Undo / Redo）时调用
            TResult reportHistoryEdit(const DocumentKey &key, HistoryStateID stateID,
                bool atCleanSavePoint, bool hasPersistentSavePoint);

            /// 仅同步历史保存点状态，不递增 revision（如淘汰队首导致保存点失效）
            TResult reportHistorySavePointSync(const DocumentKey &key, HistoryStateID stateID,
                bool atCleanSavePoint, bool hasPersistentSavePoint);

            /// 登记一次非历史写入（之后即便 Undo 回原保存点也不能自动清脏）
            TResult reportNonHistoryMutation(const DocumentKey &key);

            /// 登记一次保存尝试完成；仅写入成功且版本/会话匹配才清脏并更新保存点
            TResult onSaveCompleted(const SaveReceipt &receipt);

            /// 标记文档进入恢复失败冻结态（禁止继续编辑、保存和回放，保留诊断）
            TResult enterRecoveryRequired(const DocumentKey &key, const String &diagnostic);

            /// 查询文档恢复诊断信息
            String getRecoveryDiagnostic(const DocumentKey &key) const;

            /// 注册/触发恢复点重建回调（从验证过的恢复点重建后退出冻结态）
            void setRecoveryCallback(RecoveryCallback callback) { mRecoveryCallback = std::move(callback); }
            TResult requestRecovery(const DocumentKey &key);

            /// Play 模式基线固定与查询
            TResult capturePlayBaseline(const DocumentKey &key);
            const PlayModeBaseline &getPlayBaseline() const { return mPlayBaseline; }
            void clearPlayBaseline();

            /// 标记当前是否处于 Play/Pause 运行态（阻止录制和回放）
            void setPlayModeActive(bool active) { mPlayModeActive = active; }
            bool isPlayModeActive() const { return mPlayModeActive; }

            /// 注册脏状态投影回调（供 TinyEditor 广播 kEvtModifyScene）
            void setDirtyProjectionCallback(DirtyProjectionCallback callback)
            {
                mDirtyProjectionCallback = std::move(callback);
            }

            /// 为测试/保存流程分配递增保存票据号
            uint64_t nextSaveTicket() { return ++mNextSaveTicket; }

        private:
            struct DocumentRecord
            {
                DocumentKey           key {};
                DocumentKind          kind {DocumentKind::kNone};
                DocumentStatus        status {DocumentStatus::kClosed};
                DocumentStatus        statusBeforeSuspend {DocumentStatus::kReady};
                UUID                  assetUUID {UUID::INVALID};
                String                displayName {};
                DocumentInstanceEpoch instanceEpoch {1};
                DocumentRevision      revision {1};
                uint64_t              diskRevision {0};
                SceneResolver         sceneResolver {nullptr};

                // 内容与保存点状态
                HistoryStateID        currentHistoryStateID {1};
                HistoryStateID        savedHistoryStateID {kInvalidHistoryStateID};
                bool                  atCleanHistorySavePoint {false};
                bool                  hasPersistentSavePoint {false};
                uint64_t              nonHistoryMutationEpoch {0};
                uint64_t              savedNonHistoryMutationEpoch {0};
                bool                  dirtyFromRecovery {false};
                bool                  lastProjectedDirty {false};

                String                recoveryDiagnostic {};
            };

            bool computeDirty(const DocumentRecord &rec) const;
            void syncDirtyProjection(DocumentRecord &rec, bool forceEmit = false);

            ProjectEpoch mProjectEpoch {kInvalidProjectEpoch};
            PluginEpoch  mPluginEpoch {1};
            DocumentID   mNextDocumentID {1};
            uint64_t     mNextSaveTicket {1};
            DocumentKey  mActiveDocument {};
            bool         mPlayModeActive {false};

            PlayModeBaseline mPlayBaseline {};

            TUnorderedMap<DocumentKey, DocumentRecord, DocumentKeyHash> mDocuments {};
            DirtyProjectionCallback mDirtyProjectionCallback {nullptr};
            RecoveryCallback mRecoveryCallback {nullptr};
        };

        #define DOCUMENT_MGR (EditorDocumentManager::getInstance())
    }
}
