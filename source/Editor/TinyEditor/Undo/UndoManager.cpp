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

#include "Undo/UndoManager.h"
#include "Documents/EditorDocumentManager.h"
#include "Tasks/EditorTaskManager.h"

#include <chrono>
#include <memory>

namespace Tiny3D
{
    namespace Editor
    {
        //----------------------------------------------------------------------

        uint64_t UndoManager::nowMs() const
        {
            if (mClockProvider != nullptr)
            {
                return mClockProvider();
            }
            const auto now = std::chrono::steady_clock::now().time_since_epoch();
            return static_cast<uint64_t>(
                std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
        }

        //----------------------------------------------------------------------

        HistoryStateID UndoManager::allocateStateID()
        {
            HistoryStateID id = mNextStateID++;
            if (id == kInvalidHistoryStateID)
            {
                id = mNextStateID++;
            }
            return id;
        }

        //----------------------------------------------------------------------

        void UndoManager::ensureDocumentHistory(const DocumentKey &docKey,
            HistoryStateID initialStateID, bool hasPersistentSavePoint)
        {
            if (!docKey.isValid())
            {
                return;
            }
            auto it = mHistories.find(docKey);
            if (it != mHistories.end())
            {
                return;
            }

            DocumentHistory hist;
            hist.docKey = docKey;
            hist.cursor = 0;
            hist.baseStateID = (initialStateID == kInvalidHistoryStateID) ? allocateStateID() : initialStateID;
            hist.hasPersistentSavePoint = hasPersistentSavePoint;
            hist.cleanCursor = hasPersistentSavePoint ? 0 : kInvalidCleanCursor;
            hist.suspended = false;
            hist.totalMemoryBytes = 0;
            mHistories.emplace(docKey, std::move(hist));
        }

        //----------------------------------------------------------------------

        void UndoManager::suspendDocument(const DocumentKey &docKey)
        {
            if (DocumentHistory *h = findHistory(docKey))
            {
                h->suspended = true;
            }
            invalidatePending(docKey);
        }

        //----------------------------------------------------------------------

        void UndoManager::resumeDocument(const DocumentKey &docKey)
        {
            if (DocumentHistory *h = findHistory(docKey))
            {
                h->suspended = false;
            }
        }

        //----------------------------------------------------------------------

        void UndoManager::discardDocument(const DocumentKey &docKey)
        {
            invalidatePending(docKey);
            mHistories.erase(docKey);
        }

        //----------------------------------------------------------------------

        void UndoManager::discardProject(ProjectEpoch projectEpoch)
        {
            if (EditorTaskManager::getInstancePtr() != nullptr)
            {
                TASK_MGR.invalidateProject(projectEpoch);
            }
            for (auto it = mHistories.begin(); it != mHistories.end(); )
            {
                if (it->first.projectEpoch == projectEpoch)
                {
                    it = mHistories.erase(it);
                }
                else
                {
                    ++it;
                }
            }
        }

        //----------------------------------------------------------------------

        void UndoManager::invalidatePending(const DocumentKey &docKey)
        {
            if (EditorTaskManager::getInstancePtr() != nullptr && docKey.isValid())
            {
                TASK_MGR.cancelDocument(docKey);
            }
        }

        //----------------------------------------------------------------------

        void UndoManager::clearAll()
        {
            if (EditorTaskManager::getInstancePtr() != nullptr)
            {
                TASK_MGR.cancelAll();
            }
            mHistories.clear();
        }

        //----------------------------------------------------------------------

        UndoManager::DocumentHistory *UndoManager::findHistory(const DocumentKey &docKey)
        {
            auto it = mHistories.find(docKey);
            return (it != mHistories.end()) ? &it->second : nullptr;
        }

        //----------------------------------------------------------------------

        const UndoManager::DocumentHistory *UndoManager::findHistory(const DocumentKey &docKey) const
        {
            auto it = mHistories.find(docKey);
            return (it != mHistories.end()) ? &it->second : nullptr;
        }

        //----------------------------------------------------------------------

        bool UndoManager::canMergeIntoLast(const DocumentHistory &hist, const UndoRecord &incoming) const
        {
            if (hist.cursor == 0 || hist.cursor != hist.records.size())
            {
                // 存在未截断的 Redo 分支时绝不合并
                return false;
            }
            if (hist.atCleanSavePoint())
            {
                // 保存点是硬屏障：跨保存点禁止把新编辑合并进旧记录
                return false;
            }
            if (incoming.mergeKey.empty() || incoming.needsFrameEnd)
            {
                return false;
            }

            const UndoRecord &last = hist.records[hist.cursor - 1];
            if (last.needsFrameEnd || last.mergeKey.empty() || last.mergeKey != incoming.mergeKey)
            {
                return false;
            }

            if (incoming.timestampMs < last.timestampMs
                || (incoming.timestampMs - last.timestampMs) > mConfig.mergeWindowMs)
            {
                return false;
            }

            // 仅当每条 PropertyOp 目标与属性路径逐一匹配时合并，保留最初 oldValue，替换最新 newValue
            if (last.ops.size() != incoming.ops.size())
            {
                return false;
            }
            for (size_t i = 0; i < last.ops.size(); ++i)
            {
                if (last.ops[i].kind != UndoOpKind::kProperty
                    || incoming.ops[i].kind != UndoOpKind::kProperty)
                {
                    return false;
                }
                const PropertyOp &a = last.ops[i].propertyOp;
                const PropertyOp &b = incoming.ops[i].propertyOp;
                if (a.ownerId != b.ownerId
                    || a.componentId != b.componentId
                    || a.propPath != b.propPath)
                {
                    return false;
                }
            }

            return true;
        }

        //----------------------------------------------------------------------

        void UndoManager::appendOrMergeRecord(DocumentHistory &hist, UndoRecord &&record)
        {
            if (record.timestampMs == 0)
            {
                record.timestampMs = nowMs();
            }
            record.recalculateMetadata();

            // 若当前存在 Redo 分支，先截断
            if (hist.cursor < hist.records.size())
            {
                for (size_t i = hist.cursor; i < hist.records.size(); ++i)
                {
                    if (hist.totalMemoryBytes >= hist.records[i].memoryBytes)
                    {
                        hist.totalMemoryBytes -= hist.records[i].memoryBytes;
                    }
                    else
                    {
                        hist.totalMemoryBytes = 0;
                    }
                }
                hist.records.resize(hist.cursor);
                if (hist.cleanCursor != kInvalidCleanCursor && hist.cleanCursor > hist.cursor)
                {
                    // 原保存点位于被丢弃的 Redo 分支，保存点永久失效
                    hist.cleanCursor = kInvalidCleanCursor;
                }
            }

            if (canMergeIntoLast(hist, record))
            {
                UndoRecord &last = hist.records[hist.cursor - 1];
                const size_t oldMem = last.memoryBytes;
                for (size_t i = 0; i < last.ops.size(); ++i)
                {
                    last.ops[i].propertyOp.newValue = record.ops[i].propertyOp.newValue;
                    last.ops[i].propertyOp.alreadyAppliedInPreview = false;
                }
                last.label = record.label;
                last.timestampMs = record.timestampMs;
                last.selectionAfter = record.selectionAfter;
                last.stateIDAfter = allocateStateID();
                last.recalculateMetadata();

                if (hist.totalMemoryBytes >= oldMem)
                {
                    hist.totalMemoryBytes -= oldMem;
                }
                else
                {
                    hist.totalMemoryBytes = 0;
                }
                hist.totalMemoryBytes += last.memoryBytes;
                return;
            }

            record.stateIDBefore = hist.currentStateID();
            record.stateIDAfter = allocateStateID();
            for (auto &op : record.ops)
            {
                // 入栈后的记录在将来 Redo 时必须真实应用，清除首次预览跳过标记
                if (op.kind == UndoOpKind::kProperty)
                {
                    op.propertyOp.alreadyAppliedInPreview = false;
                }
                else if (op.kind == UndoOpKind::kComponentSnapshot)
                {
                    op.componentSnapshotOp.alreadyAppliedInPreview = false;
                }
            }
            record.recalculateMetadata();

            hist.totalMemoryBytes += record.memoryBytes;
            hist.records.push_back(std::move(record));
            hist.cursor = hist.records.size();

            evictIfOverBudget(hist);
        }

        //----------------------------------------------------------------------

        void UndoManager::evictIfOverBudget(DocumentHistory &hist)
        {
            bool cleanPointLost = false;

            while (!hist.records.empty()
                && ((mConfig.maxHistoryCount > 0 && hist.records.size() > mConfig.maxHistoryCount)
                    || (mConfig.maxMemoryBytes > 0 && hist.totalMemoryBytes > mConfig.maxMemoryBytes)))
            {
                const UndoRecord &oldest = hist.records.front();
                const HistoryStateID nextBaseState = oldest.stateIDAfter;
                if (hist.totalMemoryBytes >= oldest.memoryBytes)
                {
                    hist.totalMemoryBytes -= oldest.memoryBytes;
                }
                else
                {
                    hist.totalMemoryBytes = 0;
                }

                hist.records.erase(hist.records.begin());
                hist.baseStateID = nextBaseState;

                if (hist.cursor > 0)
                {
                    --hist.cursor;
                }

                if (hist.cleanCursor != kInvalidCleanCursor)
                {
                    if (hist.cleanCursor == 0)
                    {
                        hist.cleanCursor = kInvalidCleanCursor;
                        cleanPointLost = true;
                    }
                    else
                    {
                        --hist.cleanCursor;
                    }
                }
            }

            if (cleanPointLost && EditorDocumentManager::getInstancePtr() != nullptr)
            {
                DOCUMENT_MGR.reportHistorySavePointSync(hist.docKey,
                    hist.currentStateID(), hist.atCleanSavePoint(), hist.hasPersistentSavePoint);
            }
        }

        //----------------------------------------------------------------------

        void UndoManager::emitPostContext(const UndoPostContext &ctx)
        {
            auto listenersCopy = mPostListeners;
            for (const auto &entry : listenersCopy)
            {
                if (entry.second != nullptr)
                {
                    entry.second(ctx);
                }
            }
        }

        //----------------------------------------------------------------------

        TResult UndoManager::submitRecord(const DocumentKey &docKey, UndoRecord &&record,
            CompletionCallback onComplete)
        {
            auto notify = [&](TResult r, const String &diag)
            {
                if (onComplete != nullptr)
                {
                    onComplete(r, diag);
                }
            };

            if (!docKey.isValid() || record.ops.empty())
            {
                notify(T3D_ERR_INVALID_PARAM, "Invalid document key or empty ops");
                return T3D_ERR_INVALID_PARAM;
            }

            if (EditorDocumentManager::getInstancePtr() == nullptr
                || EditorTaskManager::getInstancePtr() == nullptr)
            {
                notify(T3D_ERR_FAIL, "EditorDocumentManager or EditorTaskManager unavailable");
                return T3D_ERR_FAIL;
            }

            if (!DOCUMENT_MGR.isEditable(docKey))
            {
                notify(T3D_ERR_FAIL, "Document is not editable (Play/Suspended/RecoveryRequired)");
                return T3D_ERR_FAIL;
            }

            ensureDocumentHistory(docKey, 1, DOCUMENT_MGR.hasPersistentSavePoint(docKey));
            DocumentHistory *hist = findHistory(docKey);
            if (hist == nullptr || hist->suspended)
            {
                notify(T3D_ERR_FAIL, "Document history is suspended");
                return T3D_ERR_FAIL;
            }

            record.recalculateMetadata();
            if (mConfig.maxMemoryBytes > 0 && record.memoryBytes > mConfig.maxMemoryBytes)
            {
                // 单条记录自身超过总内存预算：提交前明确拒绝，避免“刚提交就淘汰导致刚干完无法撤销”
                notify(T3D_ERR_OUT_OF_BOUND, "Undo record exceeds max memory budget");
                return T3D_ERR_OUT_OF_BOUND;
            }

            const DocumentToken token = DOCUMENT_MGR.capture(docKey);
            TaskSpec spec;
            spec.docKey = docKey;
            spec.requiredToken = token;
            spec.requireExactRevision = true;
            spec.kind = record.needsFrameEnd ? TaskKind::kStructuralEdit : TaskKind::kSyncValueEdit;
            spec.debugName = record.label;

            // 1. 纯值同步提交路径
            if (!record.needsFrameEnd)
            {
                auto writeGuard = TASK_MGR.acquireSyncWriteScope(spec);
                if (!writeGuard.isAdmitted())
                {
                    notify(writeGuard.admission().reason, writeGuard.admission().diagnostic);
                    return writeGuard.admission().reason;
                }

                Scene *scene = DOCUMENT_MGR.getScene(docKey);
                if (scene == nullptr)
                {
                    notify(T3D_ERR_INVALID_POINTER, "Document scene is null");
                    return T3D_ERR_INVALID_POINTER;
                }

                UndoPostContext postCtx;
                postCtx.docKey = docKey;
                String diag;
                const UndoFaultInjection *faultPtr = mFaultInjection.enabled ? &mFaultInjection : nullptr;
                TResult execRet = UndoExecutor::executeOps(*scene, record.ops,
                    ReplayDirection::kForwardCommit, postCtx, diag, faultPtr);

                if (T3D_FAILED(execRet))
                {
                    if (execRet == T3D_ERR_OBJ_RECOVERY_FAILED)
                    {
                        DOCUMENT_MGR.enterRecoveryRequired(docKey, diag);
                    }
                    notify(execRet, diag);
                    return execRet;
                }

                const SelectionSnapshot selAfter = record.selectionAfter;
                appendOrMergeRecord(*hist, std::move(record));
                DOCUMENT_MGR.reportHistoryEdit(docKey, hist->currentStateID(),
                    hist->atCleanSavePoint(), hist->hasPersistentSavePoint);

                // 释放写许可后再触发选集同步与 UI 合并刷新
                writeGuard.release();

                if (SelectionManager::getInstancePtr() != nullptr && !selAfter.empty())
                {
                    SELECTION_MGR.restoreSnapshot(selAfter, docKey);
                    postCtx.selectionChanged = true;
                }

                emitPostContext(postCtx);
                notify(T3D_OK, "");
                return T3D_OK;
            }

            // 2. 结构类操作：提交到 ED-17 帧末安全点执行（仅捕获纯值 shared_ptr<UndoRecord>）
            auto sharedRec = std::make_shared<UndoRecord>(std::move(record));
            auto sharedDiag = std::make_shared<String>();
            UndoFaultInjection capturedFault = mFaultInjection;

            TaskAdmission adm = TASK_MGR.submitFrameEndTask(spec,
                [docKey, sharedRec, sharedDiag, capturedFault](const TaskTicket &) -> TResult
                {
                    if (EditorDocumentManager::getInstancePtr() == nullptr
                        || UndoManager::getInstancePtr() == nullptr)
                    {
                        return T3D_ERR_FAIL;
                    }

                    if (!DOCUMENT_MGR.isEditable(docKey))
                    {
                        *sharedDiag = "Document became non-editable before frame-end";
                        return T3D_ERR_FAIL;
                    }

                    Scene *scene = DOCUMENT_MGR.getScene(docKey);
                    if (scene == nullptr)
                    {
                        *sharedDiag = "Document scene is null at frame-end";
                        return T3D_ERR_INVALID_POINTER;
                    }

                    DocumentHistory *h = UNDO_MGR.findHistory(docKey);
                    if (h == nullptr || h->suspended)
                    {
                        *sharedDiag = "Document history missing or suspended";
                        return T3D_ERR_FAIL;
                    }

                    UndoPostContext postCtx;
                    postCtx.docKey = docKey;
                    const UndoFaultInjection *faultPtr = capturedFault.enabled ? &capturedFault : nullptr;
                    TResult ret = UndoExecutor::executeOps(*scene, sharedRec->ops,
                        ReplayDirection::kForwardCommit, postCtx, *sharedDiag, faultPtr);

                    if (T3D_FAILED(ret))
                    {
                        if (ret == T3D_ERR_OBJ_RECOVERY_FAILED)
                        {
                            DOCUMENT_MGR.enterRecoveryRequired(docKey, *sharedDiag);
                        }
                        return ret;
                    }

                    const SelectionSnapshot selAfter = sharedRec->selectionAfter;
                    UNDO_MGR.appendOrMergeRecord(*h, std::move(*sharedRec));
                    DOCUMENT_MGR.reportHistoryEdit(docKey, h->currentStateID(),
                        h->atCleanSavePoint(), h->hasPersistentSavePoint);

                    if (SelectionManager::getInstancePtr() != nullptr)
                    {
                        if (!selAfter.empty())
                        {
                            SELECTION_MGR.restoreSnapshot(selAfter, docKey);
                        }
                        else
                        {
                            SELECTION_MGR.pruneInvalid(docKey);
                        }
                        postCtx.selectionChanged = true;
                    }

                    UNDO_MGR.emitPostContext(postCtx);
                    return T3D_OK;
                },
                [onComplete, sharedDiag](const TaskResult &res)
                {
                    if (onComplete != nullptr)
                    {
                        const String &msg = !sharedDiag->empty() ? *sharedDiag : res.diagnostic;
                        onComplete(res.code, msg);
                    }
                });

            if (!adm.admitted)
            {
                notify(adm.reason, adm.diagnostic);
                return adm.reason;
            }

            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult UndoManager::undo(const DocumentKey &docKey, CompletionCallback onComplete)
        {
            return executeReplaySyncOrDeferred(docKey, true, std::move(onComplete));
        }

        //----------------------------------------------------------------------

        TResult UndoManager::redo(const DocumentKey &docKey, CompletionCallback onComplete)
        {
            return executeReplaySyncOrDeferred(docKey, false, std::move(onComplete));
        }

        //----------------------------------------------------------------------

        TResult UndoManager::executeReplaySyncOrDeferred(const DocumentKey &docKey, bool isUndo,
            CompletionCallback onComplete)
        {
            auto notify = [&](TResult r, const String &diag)
            {
                if (onComplete != nullptr)
                {
                    onComplete(r, diag);
                }
            };

            if (!docKey.isValid()
                || EditorDocumentManager::getInstancePtr() == nullptr
                || EditorTaskManager::getInstancePtr() == nullptr)
            {
                notify(T3D_ERR_INVALID_PARAM, "Invalid environment or docKey");
                return T3D_ERR_INVALID_PARAM;
            }

            if (!DOCUMENT_MGR.isEditable(docKey))
            {
                notify(T3D_ERR_FAIL, "Document is not editable");
                return T3D_ERR_FAIL;
            }

            DocumentHistory *hist = findHistory(docKey);
            if (hist == nullptr || hist->suspended)
            {
                notify(T3D_ERR_FAIL, "Document history unavailable or suspended");
                return T3D_ERR_FAIL;
            }

            if (isUndo && hist->cursor == 0)
            {
                notify(T3D_ERR_NOT_FOUND, "Nothing to undo");
                return T3D_ERR_NOT_FOUND;
            }
            if (!isUndo && hist->cursor >= hist->records.size())
            {
                notify(T3D_ERR_NOT_FOUND, "Nothing to redo");
                return T3D_ERR_NOT_FOUND;
            }

            const size_t targetIndex = isUndo ? (hist->cursor - 1) : hist->cursor;
            const UndoRecord &recRef = hist->records[targetIndex];
            const bool needsFrameEnd = recRef.needsFrameEnd;

            const DocumentToken token = DOCUMENT_MGR.capture(docKey);
            TaskSpec spec;
            spec.docKey = docKey;
            spec.requiredToken = token;
            spec.requireExactRevision = true;
            spec.kind = isUndo ? TaskKind::kUndoReplay : TaskKind::kRedoReplay;
            spec.debugName = (isUndo ? "Undo " : "Redo ") + recRef.label;

            const ReplayDirection dir = isUndo ? ReplayDirection::kUndo : ReplayDirection::kRedo;

            // 1. 纯值历史：同步回放
            if (!needsFrameEnd)
            {
                auto writeGuard = TASK_MGR.acquireSyncWriteScope(spec);
                if (!writeGuard.isAdmitted())
                {
                    notify(writeGuard.admission().reason, writeGuard.admission().diagnostic);
                    return writeGuard.admission().reason;
                }

                Scene *scene = DOCUMENT_MGR.getScene(docKey);
                if (scene == nullptr)
                {
                    notify(T3D_ERR_INVALID_POINTER, "Document scene is null");
                    return T3D_ERR_INVALID_POINTER;
                }

                UndoPostContext postCtx;
                postCtx.docKey = docKey;
                String diag;
                const UndoFaultInjection *faultPtr = mFaultInjection.enabled ? &mFaultInjection : nullptr;
                TResult ret = UndoExecutor::executeOps(*scene, recRef.ops, dir, postCtx, diag, faultPtr);
                if (T3D_FAILED(ret))
                {
                    if (ret == T3D_ERR_OBJ_RECOVERY_FAILED)
                    {
                        DOCUMENT_MGR.enterRecoveryRequired(docKey, diag);
                    }
                    // 失败时绝不移动游标
                    notify(ret, diag);
                    return ret;
                }

                const SelectionSnapshot targetSel = isUndo ? recRef.selectionBefore : recRef.selectionAfter;
                if (isUndo)
                {
                    --hist->cursor;
                }
                else
                {
                    ++hist->cursor;
                }

                DOCUMENT_MGR.reportHistoryEdit(docKey, hist->currentStateID(),
                    hist->atCleanSavePoint(), hist->hasPersistentSavePoint);

                writeGuard.release();

                if (SelectionManager::getInstancePtr() != nullptr)
                {
                    SELECTION_MGR.restoreSnapshot(targetSel, docKey);
                    postCtx.selectionChanged = true;
                }

                emitPostContext(postCtx);
                notify(T3D_OK, "");
                return T3D_OK;
            }

            // 2. 结构历史：帧末安全点回放（游标仅在安全点执行成功后移动）
            const size_t expectedCursor = hist->cursor;
            auto sharedDiag = std::make_shared<String>();
            UndoFaultInjection capturedFault = mFaultInjection;

            TaskAdmission adm = TASK_MGR.submitFrameEndTask(spec,
                [docKey, isUndo, expectedCursor, dir, sharedDiag, capturedFault](const TaskTicket &) -> TResult
                {
                    if (EditorDocumentManager::getInstancePtr() == nullptr
                        || UndoManager::getInstancePtr() == nullptr)
                    {
                        return T3D_ERR_FAIL;
                    }

                    if (!DOCUMENT_MGR.isEditable(docKey))
                    {
                        *sharedDiag = "Document not editable at frame-end replay";
                        return T3D_ERR_FAIL;
                    }

                    Scene *scene = DOCUMENT_MGR.getScene(docKey);
                    if (scene == nullptr)
                    {
                        *sharedDiag = "Document scene is null at frame-end replay";
                        return T3D_ERR_INVALID_POINTER;
                    }

                    DocumentHistory *h = UNDO_MGR.findHistory(docKey);
                    if (h == nullptr || h->suspended || h->cursor != expectedCursor)
                    {
                        *sharedDiag = "History cursor changed before frame-end replay";
                        return T3D_ERR_INVALID_PARAM;
                    }

                    const size_t idx = isUndo ? (h->cursor - 1) : h->cursor;
                    if (idx >= h->records.size())
                    {
                        *sharedDiag = "History index out of range";
                        return T3D_ERR_OUT_OF_BOUND;
                    }

                    const UndoRecord &rec = h->records[idx];
                    UndoPostContext postCtx;
                    postCtx.docKey = docKey;
                    const UndoFaultInjection *faultPtr = capturedFault.enabled ? &capturedFault : nullptr;
                    TResult ret = UndoExecutor::executeOps(*scene, rec.ops, dir, postCtx, *sharedDiag, faultPtr);
                    if (T3D_FAILED(ret))
                    {
                        if (ret == T3D_ERR_OBJ_RECOVERY_FAILED)
                        {
                            DOCUMENT_MGR.enterRecoveryRequired(docKey, *sharedDiag);
                        }
                        return ret;
                    }

                    const SelectionSnapshot targetSel = isUndo ? rec.selectionBefore : rec.selectionAfter;
                    if (isUndo)
                    {
                        --h->cursor;
                    }
                    else
                    {
                        ++h->cursor;
                    }

                    DOCUMENT_MGR.reportHistoryEdit(docKey, h->currentStateID(),
                        h->atCleanSavePoint(), h->hasPersistentSavePoint);

                    if (SelectionManager::getInstancePtr() != nullptr)
                    {
                        SELECTION_MGR.restoreSnapshot(targetSel, docKey);
                        postCtx.selectionChanged = true;
                    }

                    UNDO_MGR.emitPostContext(postCtx);
                    return T3D_OK;
                },
                [onComplete, sharedDiag](const TaskResult &res)
                {
                    if (onComplete != nullptr)
                    {
                        const String &msg = !sharedDiag->empty() ? *sharedDiag : res.diagnostic;
                        onComplete(res.code, msg);
                    }
                });

            if (!adm.admitted)
            {
                notify(adm.reason, adm.diagnostic);
                return adm.reason;
            }

            return T3D_OK;
        }

        //----------------------------------------------------------------------

        bool UndoManager::canUndo(const DocumentKey &docKey) const
        {
            if (!docKey.isValid()) return false;
            if (EditorDocumentManager::getInstancePtr() != nullptr && !DOCUMENT_MGR.isEditable(docKey))
            {
                return false;
            }
            if (EditorTaskManager::getInstancePtr() != nullptr && TASK_MGR.isDocumentBusy(docKey))
            {
                return false;
            }
            const DocumentHistory *h = findHistory(docKey);
            return h != nullptr && !h->suspended && h->cursor > 0;
        }

        //----------------------------------------------------------------------

        bool UndoManager::canRedo(const DocumentKey &docKey) const
        {
            if (!docKey.isValid()) return false;
            if (EditorDocumentManager::getInstancePtr() != nullptr && !DOCUMENT_MGR.isEditable(docKey))
            {
                return false;
            }
            if (EditorTaskManager::getInstancePtr() != nullptr && TASK_MGR.isDocumentBusy(docKey))
            {
                return false;
            }
            const DocumentHistory *h = findHistory(docKey);
            return h != nullptr && !h->suspended && h->cursor < h->records.size();
        }

        //----------------------------------------------------------------------

        String UndoManager::getUndoLabel(const DocumentKey &docKey) const
        {
            const DocumentHistory *h = findHistory(docKey);
            if (h == nullptr || h->cursor == 0 || h->cursor > h->records.size())
            {
                return "";
            }
            return h->records[h->cursor - 1].label;
        }

        //----------------------------------------------------------------------

        String UndoManager::getRedoLabel(const DocumentKey &docKey) const
        {
            const DocumentHistory *h = findHistory(docKey);
            if (h == nullptr || h->cursor >= h->records.size())
            {
                return "";
            }
            return h->records[h->cursor].label;
        }

        //----------------------------------------------------------------------

        size_t UndoManager::getHistoryCount(const DocumentKey &docKey) const
        {
            const DocumentHistory *h = findHistory(docKey);
            return h != nullptr ? h->records.size() : 0;
        }

        //----------------------------------------------------------------------

        size_t UndoManager::getCursor(const DocumentKey &docKey) const
        {
            const DocumentHistory *h = findHistory(docKey);
            return h != nullptr ? h->cursor : 0;
        }

        //----------------------------------------------------------------------

        size_t UndoManager::getTotalMemoryBytes(const DocumentKey &docKey) const
        {
            const DocumentHistory *h = findHistory(docKey);
            return h != nullptr ? h->totalMemoryBytes : 0;
        }

        //----------------------------------------------------------------------

        HistoryStateID UndoManager::getCurrentStateID(const DocumentKey &docKey) const
        {
            const DocumentHistory *h = findHistory(docKey);
            return h != nullptr ? h->currentStateID() : kInvalidHistoryStateID;
        }

        //----------------------------------------------------------------------

        bool UndoManager::isAtCleanSavePoint(const DocumentKey &docKey) const
        {
            const DocumentHistory *h = findHistory(docKey);
            return h != nullptr && h->atCleanSavePoint();
        }

        //----------------------------------------------------------------------

        bool UndoManager::isDocumentSuspended(const DocumentKey &docKey) const
        {
            const DocumentHistory *h = findHistory(docKey);
            return h != nullptr && h->suspended;
        }

        //----------------------------------------------------------------------

        void UndoManager::markClean(const DocumentKey &docKey, HistoryStateID savedStateID)
        {
            DocumentHistory *h = findHistory(docKey);
            if (h == nullptr)
            {
                return;
            }

            h->hasPersistentSavePoint = true;
            if (h->baseStateID == savedStateID)
            {
                h->cleanCursor = 0;
                return;
            }

            for (size_t i = 0; i < h->records.size(); ++i)
            {
                if (h->records[i].stateIDAfter == savedStateID)
                {
                    h->cleanCursor = i + 1;
                    return;
                }
            }

            // 若保存点在已截断或无法匹配的位置，保守标记无干净历史游标
            h->cleanCursor = kInvalidCleanCursor;
        }

        //----------------------------------------------------------------------

        TResult UndoManager::validateHistoryAfterReload(const DocumentKey &docKey, String *outDiagnostic)
        {
            DocumentHistory *h = findHistory(docKey);
            if (h == nullptr)
            {
                return T3D_OK;
            }

            String diag;
            for (const UndoRecord &rec : h->records)
            {
                TResult ret = UndoExecutor::validateRecordSchema(rec, diag);
                if (T3D_FAILED(ret))
                {
                    // 热重载 Schema 不兼容：整栈隔离清空，禁止强行删除中间记录拼接前后历史！
                    const HistoryStateID preservedState = h->currentStateID();
                    const bool wasClean = h->atCleanSavePoint();
                    h->records.clear();
                    h->cursor = 0;
                    h->totalMemoryBytes = 0;
                    h->baseStateID = preservedState;
                    h->cleanCursor = (h->hasPersistentSavePoint && wasClean) ? 0 : kInvalidCleanCursor;

                    if (EditorDocumentManager::getInstancePtr() != nullptr)
                    {
                        DOCUMENT_MGR.reportHistorySavePointSync(docKey,
                            h->currentStateID(), h->atCleanSavePoint(), h->hasPersistentSavePoint);
                    }

                    if (outDiagnostic != nullptr)
                    {
                        *outDiagnostic = diag;
                    }
                    return ret;
                }
            }

            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult UndoManager::validateAllHistoriesAfterReload(String *outDiagnostic)
        {
            TResult overall = T3D_OK;
            String firstDiag;
            for (auto &kv : mHistories)
            {
                String diag;
                TResult r = validateHistoryAfterReload(kv.first, &diag);
                if (T3D_FAILED(r) && T3D_SUCCEEDED(overall))
                {
                    overall = r;
                    firstDiag = diag;
                }
            }
            if (outDiagnostic != nullptr && !firstDiag.empty())
            {
                *outDiagnostic = firstDiag;
            }
            return overall;
        }

        //----------------------------------------------------------------------

        uint64_t UndoManager::addPostListener(PostListener listener)
        {
            const uint64_t id = mNextListenerID++;
            mPostListeners.emplace_back(id, std::move(listener));
            return id;
        }

        //----------------------------------------------------------------------

        void UndoManager::removePostListener(uint64_t listenerID)
        {
            for (auto it = mPostListeners.begin(); it != mPostListeners.end(); ++it)
            {
                if (it->first == listenerID)
                {
                    mPostListeners.erase(it);
                    return;
                }
            }
        }
    }
}
