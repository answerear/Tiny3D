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

#include "Documents/EditorDocumentManager.h"

namespace Tiny3D
{
    namespace Editor
    {
        //----------------------------------------------------------------------

        ProjectEpoch EditorDocumentManager::beginProjectSession()
        {
            mDocuments.clear();
            mActiveDocument = DocumentKey{};
            mPlayBaseline = PlayModeBaseline{};
            mPlayModeActive = false;
            ++mProjectEpoch;
            if (mProjectEpoch == kInvalidProjectEpoch)
            {
                ++mProjectEpoch;
            }
            return mProjectEpoch;
        }

        //----------------------------------------------------------------------

        void EditorDocumentManager::endProjectSession()
        {
            mDocuments.clear();
            mActiveDocument = DocumentKey{};
            mPlayBaseline = PlayModeBaseline{};
            mPlayModeActive = false;
            // 递增工程代次，确保任何已结束会话的旧票据永不再匹配
            ++mProjectEpoch;
            if (mProjectEpoch == kInvalidProjectEpoch)
            {
                ++mProjectEpoch;
            }
        }

        //----------------------------------------------------------------------

        PluginEpoch EditorDocumentManager::incrementPluginEpoch()
        {
            ++mPluginEpoch;
            if (mPluginEpoch == 0)
            {
                ++mPluginEpoch;
            }
            return mPluginEpoch;
        }

        //----------------------------------------------------------------------

        DocumentKey EditorDocumentManager::openDocument(DocumentKind kind,
            const UUID &assetUUID, const String &displayName,
            bool hasPersistentSavePoint, SceneResolver sceneResolver,
            HistoryStateID initialStateID)
        {
            if (mProjectEpoch == kInvalidProjectEpoch)
            {
                beginProjectSession();
            }

            // 同一持久资产若已在当前工程会话打开，复用原文档身份
            if (assetUUID != UUID::INVALID)
            {
                for (auto &kv : mDocuments)
                {
                    if (kv.second.kind == kind && kv.second.assetUUID == assetUUID
                        && kv.second.status != DocumentStatus::kClosed)
                    {
                        if (sceneResolver != nullptr)
                        {
                            kv.second.sceneResolver = std::move(sceneResolver);
                        }
                        return kv.first;
                    }
                }
            }

            DocumentRecord rec;
            rec.key.projectEpoch = mProjectEpoch;
            rec.key.documentID = mNextDocumentID++;
            rec.kind = kind;
            rec.status = DocumentStatus::kReady;
            rec.statusBeforeSuspend = DocumentStatus::kReady;
            rec.assetUUID = assetUUID;
            rec.displayName = displayName;
            rec.instanceEpoch = 1;
            rec.revision = 1;
            rec.diskRevision = hasPersistentSavePoint ? 1 : 0;
            rec.sceneResolver = std::move(sceneResolver);
            rec.currentHistoryStateID = initialStateID;
            rec.hasPersistentSavePoint = hasPersistentSavePoint;
            rec.atCleanHistorySavePoint = hasPersistentSavePoint;
            rec.savedHistoryStateID = hasPersistentSavePoint ? initialStateID : kInvalidHistoryStateID;
            rec.nonHistoryMutationEpoch = 0;
            rec.savedNonHistoryMutationEpoch = 0;
            rec.dirtyFromRecovery = false;
            rec.lastProjectedDirty = computeDirty(rec);

            const DocumentKey key = rec.key;
            mDocuments.emplace(key, std::move(rec));
            return key;
        }

        //----------------------------------------------------------------------

        TResult EditorDocumentManager::setActiveDocument(const DocumentKey &key)
        {
            if (!key.isValid())
            {
                mActiveDocument = DocumentKey{};
                return T3D_OK;
            }

            auto it = mDocuments.find(key);
            if (it == mDocuments.end() || it->second.status == DocumentStatus::kClosed)
            {
                return T3D_ERR_NOT_FOUND;
            }

            mActiveDocument = key;
            syncDirtyProjection(it->second, true);
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        Scene *EditorDocumentManager::getScene(const DocumentKey &key) const
        {
            auto it = mDocuments.find(key);
            if (it == mDocuments.end() || it->second.status == DocumentStatus::kClosed)
            {
                return nullptr;
            }

            if (it->second.sceneResolver == nullptr)
            {
                return nullptr;
            }

            return it->second.sceneResolver();
        }

        //----------------------------------------------------------------------

        Scene *EditorDocumentManager::getActiveScene() const
        {
            return getScene(mActiveDocument);
        }

        //----------------------------------------------------------------------

        TResult EditorDocumentManager::suspendDocument(const DocumentKey &key)
        {
            auto it = mDocuments.find(key);
            if (it == mDocuments.end())
            {
                return T3D_ERR_NOT_FOUND;
            }

            if (it->second.status != DocumentStatus::kSuspended
                && it->second.status != DocumentStatus::kClosed)
            {
                it->second.statusBeforeSuspend = it->second.status;
                it->second.status = DocumentStatus::kSuspended;
            }
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorDocumentManager::resumeDocument(const DocumentKey &key,
            SceneResolver newResolver)
        {
            auto it = mDocuments.find(key);
            if (it == mDocuments.end())
            {
                return T3D_ERR_NOT_FOUND;
            }

            if (newResolver != nullptr)
            {
                it->second.sceneResolver = std::move(newResolver);
            }

            if (it->second.status == DocumentStatus::kSuspended)
            {
                it->second.status = (it->second.statusBeforeSuspend == DocumentStatus::kClosed)
                    ? DocumentStatus::kReady
                    : it->second.statusBeforeSuspend;
            }
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorDocumentManager::closeDocument(const DocumentKey &key)
        {
            auto it = mDocuments.find(key);
            if (it == mDocuments.end())
            {
                return T3D_ERR_NOT_FOUND;
            }

            if (mActiveDocument == key)
            {
                mActiveDocument = DocumentKey{};
            }

            mDocuments.erase(it);
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorDocumentManager::rebuildDocumentInstance(const DocumentKey &key,
            SceneResolver newResolver)
        {
            auto it = mDocuments.find(key);
            if (it == mDocuments.end())
            {
                return T3D_ERR_NOT_FOUND;
            }

            ++it->second.instanceEpoch;
            if (newResolver != nullptr)
            {
                it->second.sceneResolver = std::move(newResolver);
            }
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorDocumentManager::setDocumentAssetUUID(const DocumentKey &key,
            const UUID &assetUUID, const String &displayName)
        {
            auto it = mDocuments.find(key);
            if (it == mDocuments.end())
            {
                return T3D_ERR_NOT_FOUND;
            }

            it->second.assetUUID = assetUUID;
            if (!displayName.empty())
            {
                it->second.displayName = displayName;
            }
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        DocumentToken EditorDocumentManager::capture(const DocumentKey &key) const
        {
            DocumentToken token;
            auto it = mDocuments.find(key);
            if (it == mDocuments.end() || it->second.status == DocumentStatus::kClosed)
            {
                return token;
            }

            token.key = it->second.key;
            token.instanceEpoch = it->second.instanceEpoch;
            token.revision = it->second.revision;
            token.pluginEpoch = mPluginEpoch;
            return token;
        }

        //----------------------------------------------------------------------

        bool EditorDocumentManager::isCurrent(const DocumentToken &token) const
        {
            if (!token.isValid() || token.pluginEpoch != mPluginEpoch)
            {
                return false;
            }

            auto it = mDocuments.find(token.key);
            if (it == mDocuments.end() || it->second.status == DocumentStatus::kClosed)
            {
                return false;
            }

            return it->second.instanceEpoch == token.instanceEpoch
                && it->second.revision == token.revision;
        }

        //----------------------------------------------------------------------

        bool EditorDocumentManager::isInstanceCurrent(const DocumentToken &token) const
        {
            if (!token.isValid() || token.pluginEpoch != mPluginEpoch)
            {
                return false;
            }

            auto it = mDocuments.find(token.key);
            if (it == mDocuments.end() || it->second.status == DocumentStatus::kClosed)
            {
                return false;
            }

            return it->second.instanceEpoch == token.instanceEpoch;
        }

        //----------------------------------------------------------------------

        bool EditorDocumentManager::hasDocument(const DocumentKey &key) const
        {
            auto it = mDocuments.find(key);
            return it != mDocuments.end() && it->second.status != DocumentStatus::kClosed;
        }

        //----------------------------------------------------------------------

        bool EditorDocumentManager::isEditable(const DocumentKey &key) const
        {
            if (mPlayModeActive)
            {
                return false;
            }

            auto it = mDocuments.find(key);
            if (it == mDocuments.end())
            {
                return false;
            }

            return it->second.status == DocumentStatus::kReady;
        }

        //----------------------------------------------------------------------

        DocumentStatus EditorDocumentManager::getStatus(const DocumentKey &key) const
        {
            auto it = mDocuments.find(key);
            return it != mDocuments.end() ? it->second.status : DocumentStatus::kClosed;
        }

        //----------------------------------------------------------------------

        DocumentKind EditorDocumentManager::getKind(const DocumentKey &key) const
        {
            auto it = mDocuments.find(key);
            return it != mDocuments.end() ? it->second.kind : DocumentKind::kNone;
        }

        //----------------------------------------------------------------------

        DocumentRevision EditorDocumentManager::getRevision(const DocumentKey &key) const
        {
            auto it = mDocuments.find(key);
            return it != mDocuments.end() ? it->second.revision : 0;
        }

        //----------------------------------------------------------------------

        UUID EditorDocumentManager::getAssetUUID(const DocumentKey &key) const
        {
            auto it = mDocuments.find(key);
            return it != mDocuments.end() ? it->second.assetUUID : UUID::INVALID;
        }

        //----------------------------------------------------------------------

        String EditorDocumentManager::getDisplayName(const DocumentKey &key) const
        {
            auto it = mDocuments.find(key);
            return it != mDocuments.end() ? it->second.displayName : String();
        }

        //----------------------------------------------------------------------

        bool EditorDocumentManager::hasPersistentSavePoint(const DocumentKey &key) const
        {
            auto it = mDocuments.find(key);
            return it != mDocuments.end() && it->second.hasPersistentSavePoint;
        }

        //----------------------------------------------------------------------

        bool EditorDocumentManager::computeDirty(const DocumentRecord &rec) const
        {
            if (!rec.hasPersistentSavePoint)
            {
                // 未命名文档没有持久保存点，即使空栈也不能自动标干净
                return true;
            }

            if (rec.dirtyFromRecovery || rec.status == DocumentStatus::kRecoveryRequired)
            {
                return true;
            }

            if (rec.nonHistoryMutationEpoch != rec.savedNonHistoryMutationEpoch)
            {
                return true;
            }

            if (!rec.atCleanHistorySavePoint)
            {
                return true;
            }

            if (rec.savedHistoryStateID == kInvalidHistoryStateID
                || rec.currentHistoryStateID != rec.savedHistoryStateID)
            {
                return true;
            }

            return false;
        }

        //----------------------------------------------------------------------

        bool EditorDocumentManager::isDirty(const DocumentKey &key) const
        {
            auto it = mDocuments.find(key);
            if (it == mDocuments.end() || it->second.status == DocumentStatus::kClosed)
            {
                return false;
            }

            return computeDirty(it->second);
        }

        //----------------------------------------------------------------------

        bool EditorDocumentManager::isActiveSceneDirty() const
        {
            if (!mActiveDocument.isValid())
            {
                return false;
            }
            return isDirty(mActiveDocument);
        }

        //----------------------------------------------------------------------

        TResult EditorDocumentManager::setDocumentStatus(const DocumentKey &key,
            DocumentStatus status)
        {
            auto it = mDocuments.find(key);
            if (it == mDocuments.end())
            {
                return T3D_ERR_NOT_FOUND;
            }

            it->second.status = status;
            syncDirtyProjection(it->second);
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorDocumentManager::reportHistoryEdit(const DocumentKey &key,
            HistoryStateID stateID, bool atCleanSavePoint, bool hasPersistentSavePoint)
        {
            auto it = mDocuments.find(key);
            if (it == mDocuments.end() || it->second.status == DocumentStatus::kClosed)
            {
                return T3D_ERR_NOT_FOUND;
            }

            DocumentRecord &rec = it->second;
            ++rec.revision;
            rec.currentHistoryStateID = stateID;
            rec.atCleanHistorySavePoint = atCleanSavePoint;
            if (!hasPersistentSavePoint)
            {
                // 历史侧只能保持未命名或已淘汰保存点，不能凭空赋予持久保存点
                rec.atCleanHistorySavePoint = false;
            }

            syncDirtyProjection(rec);
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorDocumentManager::reportHistorySavePointSync(const DocumentKey &key,
            HistoryStateID stateID, bool atCleanSavePoint, bool hasPersistentSavePoint)
        {
            auto it = mDocuments.find(key);
            if (it == mDocuments.end() || it->second.status == DocumentStatus::kClosed)
            {
                return T3D_ERR_NOT_FOUND;
            }

            DocumentRecord &rec = it->second;
            rec.currentHistoryStateID = stateID;
            rec.atCleanHistorySavePoint = hasPersistentSavePoint && atCleanSavePoint;
            syncDirtyProjection(rec);
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorDocumentManager::reportNonHistoryMutation(const DocumentKey &key)
        {
            auto it = mDocuments.find(key);
            if (it == mDocuments.end() || it->second.status == DocumentStatus::kClosed)
            {
                return T3D_ERR_NOT_FOUND;
            }

            DocumentRecord &rec = it->second;
            ++rec.revision;
            ++rec.nonHistoryMutationEpoch;
            syncDirtyProjection(rec);
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorDocumentManager::onSaveCompleted(const SaveReceipt &receipt)
        {
            // 保存失败、取消或无效票据一律不修改保存点
            if (T3D_FAILED(receipt.result) || !receipt.token.isValid())
            {
                return T3D_FAILED(receipt.result) ? receipt.result : T3D_ERR_INVALID_PARAM;
            }

            // 过期工程会话、过期实例或插件代次回执不得影响当前文档
            if (!isInstanceCurrent(receipt.token))
            {
                return T3D_ERR_INVALID_PARAM;
            }

            auto it = mDocuments.find(receipt.token.key);
            if (it == mDocuments.end())
            {
                return T3D_ERR_NOT_FOUND;
            }

            DocumentRecord &rec = it->second;
            if (rec.status == DocumentStatus::kRecoveryRequired)
            {
                return T3D_ERR_OBJ_RECOVERY_FAILED;
            }

            // 更新真实磁盘基线
            rec.diskRevision = (receipt.newDiskRevision > 0)
                ? receipt.newDiskRevision : (rec.diskRevision + 1);
            rec.hasPersistentSavePoint = true;
            rec.savedHistoryStateID = receipt.savedState.historyStateID;
            rec.savedNonHistoryMutationEpoch = receipt.savedState.nonHistoryMutationEpoch;

            // 仅当保存完成时文档版本仍与落盘版本一致才确认当前处于干净保存点
            if (rec.revision == receipt.token.revision
                && rec.currentHistoryStateID == receipt.savedState.historyStateID
                && rec.nonHistoryMutationEpoch == receipt.savedState.nonHistoryMutationEpoch)
            {
                rec.atCleanHistorySavePoint = true;
                rec.dirtyFromRecovery = false;
            }
            else
            {
                // 保存期间又有新编辑：只更新磁盘基线，不清当前 dirty
                rec.atCleanHistorySavePoint = false;
            }

            if (rec.status == DocumentStatus::kSaving)
            {
                rec.status = DocumentStatus::kReady;
            }

            syncDirtyProjection(rec);
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorDocumentManager::enterRecoveryRequired(const DocumentKey &key,
            const String &diagnostic)
        {
            auto it = mDocuments.find(key);
            if (it == mDocuments.end())
            {
                return T3D_ERR_NOT_FOUND;
            }

            it->second.status = DocumentStatus::kRecoveryRequired;
            it->second.dirtyFromRecovery = true;
            it->second.recoveryDiagnostic = diagnostic;
            syncDirtyProjection(it->second);
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        String EditorDocumentManager::getRecoveryDiagnostic(const DocumentKey &key) const
        {
            auto it = mDocuments.find(key);
            return it != mDocuments.end() ? it->second.recoveryDiagnostic : String();
        }

        //----------------------------------------------------------------------

        TResult EditorDocumentManager::requestRecovery(const DocumentKey &key)
        {
            auto it = mDocuments.find(key);
            if (it == mDocuments.end())
            {
                return T3D_ERR_NOT_FOUND;
            }

            if (mRecoveryCallback == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            TResult ret = mRecoveryCallback(key);
            if (T3D_SUCCEEDED(ret))
            {
                it->second.status = DocumentStatus::kReady;
                it->second.recoveryDiagnostic.clear();
                syncDirtyProjection(it->second);
            }
            return ret;
        }

        //----------------------------------------------------------------------

        TResult EditorDocumentManager::capturePlayBaseline(const DocumentKey &key)
        {
            auto it = mDocuments.find(key);
            if (it == mDocuments.end() || it->second.status == DocumentStatus::kClosed)
            {
                return T3D_ERR_NOT_FOUND;
            }

            const DocumentRecord &rec = it->second;
            if (!rec.hasPersistentSavePoint || rec.assetUUID == UUID::INVALID || computeDirty(rec))
            {
                // 未命名、无可读磁盘版本或尚未保存的文档不得直接进 Play
                return T3D_ERR_INVALID_PARAM;
            }

            mPlayBaseline.docKey = rec.key;
            mPlayBaseline.sceneAssetUUID = rec.assetUUID;
            mPlayBaseline.savedRevision = rec.revision;
            mPlayBaseline.savedHistoryStateID = rec.currentHistoryStateID;
            mPlayBaseline.pluginEpoch = mPluginEpoch;
            mPlayBaseline.valid = true;
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        void EditorDocumentManager::clearPlayBaseline()
        {
            mPlayBaseline = PlayModeBaseline{};
        }

        //----------------------------------------------------------------------

        void EditorDocumentManager::syncDirtyProjection(DocumentRecord &rec, bool forceEmit)
        {
            const bool dirty = computeDirty(rec);
            const bool changed = (dirty != rec.lastProjectedDirty);
            rec.lastProjectedDirty = dirty;

            if ((changed || forceEmit) && mDirtyProjectionCallback != nullptr)
            {
                mDirtyProjectionCallback(rec.key, dirty);
            }
        }
    }
}
