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
#include "Tasks/EditorTaskTypes.h"
#include "Undo/UndoOperations.h"

namespace Tiny3D
{
    namespace Editor
    {
        /// 历史预算与合并默认配置
        struct UndoConfig
        {
            size_t   maxHistoryCount {100};
            size_t   maxMemoryBytes {64 * 1024 * 1024};
            uint64_t mergeWindowMs {800};
        };

        /**
         * \brief 文档级 Undo/Redo 历史与事务回放管理器（ED-03）
         * \remarks
         *  - 严格按 DocumentKey = {projectEpoch, documentID} 分栈；
         *  - 纯值操作同步走 ED-20 瞬时写许可，结构操作走 ED-20 帧末安全点；
         *  - 与 ED-19 协同维护保存点、脏状态、Play 冻结、热重载校验与恢复隔离态。
         */
        class UndoManager
            : public Allocator
            , public Singleton<UndoManager>
        {
        public:
            using PostListener = TFunction<void(const UndoPostContext &)>;
            using CompletionCallback = TFunction<void(TResult, const String &)>;
            using ClockProvider = TFunction<uint64_t()>;

            UndoManager() = default;
            ~UndoManager() override = default;

            /// 全局配置（上限条数、内存预算、合并时间窗）
            void setConfig(const UndoConfig &config) { mConfig = config; }
            const UndoConfig &getConfig() const { return mConfig; }

            /// 注入自定义单调时钟（毫秒，便于确定性测试 800ms 合并窗）
            void setClockProvider(ClockProvider provider) { mClockProvider = std::move(provider); }
            uint64_t nowMs() const;

            /// 故障注入（仅用于 V5 原子补偿与恢复隔离测试）
            void setFaultInjection(const UndoFaultInjection &fault) { mFaultInjection = fault; }
            void clearFaultInjection() { mFaultInjection = UndoFaultInjection{}; }

            /// 为新打开文档初始化历史栈
            void ensureDocumentHistory(const DocumentKey &docKey,
                HistoryStateID initialStateID = 1,
                bool hasPersistentSavePoint = false);

            /// 挂起/恢复/销毁单文档历史，或按工程代次丢弃
            void suspendDocument(const DocumentKey &docKey);
            void resumeDocument(const DocumentKey &docKey);
            void discardDocument(const DocumentKey &docKey);
            void discardProject(ProjectEpoch projectEpoch);
            void invalidatePending(const DocumentKey &docKey);
            void clearAll();

            /// 提交一条历史记录（纯值同步执行，结构提交帧末安全点执行）
            TResult submitRecord(const DocumentKey &docKey, UndoRecord &&record,
                CompletionCallback onComplete = nullptr);

            /// 执行一次 Undo / Redo（结构类操作将提交至帧末安全点）
            TResult undo(const DocumentKey &docKey, CompletionCallback onComplete = nullptr);
            TResult redo(const DocumentKey &docKey, CompletionCallback onComplete = nullptr);

            /// 查询当前文档（或指定文档）历史状态
            bool canUndo(const DocumentKey &docKey) const;
            bool canRedo(const DocumentKey &docKey) const;
            String getUndoLabel(const DocumentKey &docKey) const;
            String getRedoLabel(const DocumentKey &docKey) const;
            size_t getHistoryCount(const DocumentKey &docKey) const;
            size_t getCursor(const DocumentKey &docKey) const;
            size_t getTotalMemoryBytes(const DocumentKey &docKey) const;
            HistoryStateID getCurrentStateID(const DocumentKey &docKey) const;
            bool isAtCleanSavePoint(const DocumentKey &docKey) const;
            bool isDocumentSuspended(const DocumentKey &docKey) const;

            /// 仅在 ED-19 确认落盘成功后更新历史保存点
            void markClean(const DocumentKey &docKey, HistoryStateID savedStateID);

            /// 插件热重载后逐项校验指定文档（或全部文档）历史与当前反射 Schema 兼容性；不兼容则整栈隔离清空
            TResult validateHistoryAfterReload(const DocumentKey &docKey, String *outDiagnostic = nullptr);
            TResult validateAllHistoriesAfterReload(String *outDiagnostic = nullptr);

            /// 注册/取消注册合并刷新后置监听（Hierarchy / Inspector / Prefab / GameRT）
            uint64_t addPostListener(PostListener listener);
            void removePostListener(uint64_t listenerID);

        private:
            static constexpr size_t kInvalidCleanCursor = static_cast<size_t>(-1);

            struct DocumentHistory
            {
                DocumentKey        docKey {};
                TArray<UndoRecord> records {};
                size_t             cursor {0};
                size_t             cleanCursor {kInvalidCleanCursor};
                HistoryStateID     baseStateID {1};
                bool               hasPersistentSavePoint {false};
                bool               suspended {false};
                size_t             totalMemoryBytes {0};

                HistoryStateID currentStateID() const
                {
                    return (cursor == 0) ? baseStateID : records[cursor - 1].stateIDAfter;
                }

                bool atCleanSavePoint() const
                {
                    return hasPersistentSavePoint
                        && cleanCursor != kInvalidCleanCursor
                        && cursor == cleanCursor;
                }
            };

            DocumentHistory *findHistory(const DocumentKey &docKey);
            const DocumentHistory *findHistory(const DocumentKey &docKey) const;

            bool canMergeIntoLast(const DocumentHistory &hist, const UndoRecord &incoming) const;
            void appendOrMergeRecord(DocumentHistory &hist, UndoRecord &&record);
            void evictIfOverBudget(DocumentHistory &hist);
            void emitPostContext(const UndoPostContext &ctx);

            TResult executeReplaySyncOrDeferred(const DocumentKey &docKey, bool isUndo,
                CompletionCallback onComplete);

            HistoryStateID allocateStateID();

            UndoConfig         mConfig {};
            ClockProvider      mClockProvider {nullptr};
            UndoFaultInjection mFaultInjection {};
            HistoryStateID     mNextStateID {2};
            uint64_t           mNextListenerID {1};

            TUnorderedMap<DocumentKey, DocumentHistory, DocumentKeyHash> mHistories {};
            TArray<std::pair<uint64_t, PostListener>> mPostListeners {};
        };

        #define UNDO_MGR (UndoManager::getInstance())
    }
}
