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

#include "Tasks/EditorTaskManager.h"
#include "Documents/EditorDocumentManager.h"

namespace Tiny3D
{
    namespace Editor
    {
        //----------------------------------------------------------------------

        EditorTaskManager::EditorTaskManager()
            : mState(std::make_shared<SharedState>())
        {
        }

        //----------------------------------------------------------------------

        EditorTaskManager::~EditorTaskManager()
        {
            shutdown();
        }

        //----------------------------------------------------------------------

        void EditorTaskManager::shutdown()
        {
            if (!mState)
            {
                return;
            }

            mState->alive = false;
            mState->drainingAll = true;
            mState->tasks.clear();
            mState->docActiveWrite.clear();
            mState->drainingDocs.clear();
            mState->completedCallbacks.clear();
            mState->fallbackFrameEndQueue.clear();
        }

        //----------------------------------------------------------------------

        bool EditorTaskManager::isTokenStillValid(const TaskSpec &spec)
        {
            if (!spec.requiredToken.isValid())
            {
                return true;
            }

            if (EditorDocumentManager::getInstancePtr() == nullptr)
            {
                return false;
            }

            if (spec.requireExactRevision)
            {
                return DOCUMENT_MGR.isCurrent(spec.requiredToken);
            }
            return DOCUMENT_MGR.isInstanceCurrent(spec.requiredToken);
        }

        //----------------------------------------------------------------------

        TaskAdmission EditorTaskManager::tryAcquireSyncWrite(const TaskSpec &spec)
        {
            TaskAdmission res;
            if (!mState || !mState->alive)
            {
                res.reason = T3D_ERR_FAIL;
                res.diagnostic = "TaskManager is not alive";
                return res;
            }

            if (mState->drainingAll)
            {
                res.reason = T3D_ERR_FAIL;
                res.diagnostic = "TaskManager is draining all tasks";
                return res;
            }

            if (spec.docKey.isValid())
            {
                auto drainIt = mState->drainingDocs.find(spec.docKey);
                if (drainIt != mState->drainingDocs.end() && drainIt->second)
                {
                    res.reason = T3D_ERR_FAIL;
                    res.diagnostic = "Document is draining";
                    return res;
                }

                if (mState->docActiveWrite.find(spec.docKey) != mState->docActiveWrite.end())
                {
                    res.reason = T3D_ERR_FAIL;
                    res.diagnostic = "Document already has an active write task";
                    return res;
                }
            }

            if (!isTokenStillValid(spec))
            {
                res.reason = T3D_ERR_INVALID_PARAM;
                res.diagnostic = "Document token is stale";
                return res;
            }

            TaskTicket ticket;
            ticket.id = mState->nextTaskID++;
            ticket.generation = mState->nextGeneration++;
            ticket.docKey = spec.docKey;
            ticket.projectEpoch = spec.docKey.projectEpoch;
            ticket.pluginEpoch = (EditorDocumentManager::getInstancePtr() != nullptr)
                ? DOCUMENT_MGR.getPluginEpoch() : 0;

            ActiveTaskEntry entry;
            entry.ticket = ticket;
            entry.spec = spec;
            entry.status = TaskStatus::kRunning;
            entry.isSyncLease = true;

            mState->tasks.emplace(ticket.id, std::move(entry));
            if (spec.docKey.isValid())
            {
                mState->docActiveWrite[spec.docKey] = ticket.id;
            }

            res.admitted = true;
            res.ticket = ticket;
            res.reason = T3D_OK;
            return res;
        }

        //----------------------------------------------------------------------

        void EditorTaskManager::releaseSyncWrite(const TaskTicket &ticket)
        {
            if (!mState || !mState->alive || !ticket.isValid())
            {
                return;
            }

            auto it = mState->tasks.find(ticket.id);
            if (it == mState->tasks.end() || it->second.ticket != ticket)
            {
                return;
            }

            const DocumentKey docKey = it->second.ticket.docKey;
            mState->tasks.erase(it);

            if (docKey.isValid())
            {
                auto lockIt = mState->docActiveWrite.find(docKey);
                if (lockIt != mState->docActiveWrite.end() && lockIt->second == ticket.id)
                {
                    mState->docActiveWrite.erase(lockIt);
                }
            }
        }

        //----------------------------------------------------------------------

        EditorTaskManager::ScopedSyncWrite EditorTaskManager::acquireSyncWriteScope(
            const TaskSpec &spec)
        {
            return ScopedSyncWrite(this, tryAcquireSyncWrite(spec));
        }

        //----------------------------------------------------------------------

        TaskAdmission EditorTaskManager::submitFrameEndTask(const TaskSpec &spec,
            TaskCallback work, CompletionCallback onComplete)
        {
            TaskAdmission res;
            if (!mState || !mState->alive)
            {
                res.reason = T3D_ERR_FAIL;
                res.diagnostic = "TaskManager is not alive";
                return res;
            }

            if (work == nullptr)
            {
                res.reason = T3D_ERR_INVALID_PARAM;
                res.diagnostic = "Frame-end task callback is null";
                return res;
            }

            if (mState->drainingAll)
            {
                res.reason = T3D_ERR_FAIL;
                res.diagnostic = "TaskManager is draining all tasks";
                return res;
            }

            if (spec.docKey.isValid())
            {
                auto drainIt = mState->drainingDocs.find(spec.docKey);
                if (drainIt != mState->drainingDocs.end() && drainIt->second)
                {
                    res.reason = T3D_ERR_FAIL;
                    res.diagnostic = "Document is draining";
                    return res;
                }

                if (mState->docActiveWrite.find(spec.docKey) != mState->docActiveWrite.end())
                {
                    res.reason = T3D_ERR_FAIL;
                    res.diagnostic = "Document already has an active write task";
                    return res;
                }
            }

            if (!isTokenStillValid(spec))
            {
                res.reason = T3D_ERR_INVALID_PARAM;
                res.diagnostic = "Document token is stale";
                return res;
            }

            TaskTicket ticket;
            ticket.id = mState->nextTaskID++;
            ticket.generation = mState->nextGeneration++;
            ticket.docKey = spec.docKey;
            ticket.projectEpoch = spec.docKey.projectEpoch;
            ticket.pluginEpoch = (EditorDocumentManager::getInstancePtr() != nullptr)
                ? DOCUMENT_MGR.getPluginEpoch() : 0;

            ActiveTaskEntry entry;
            entry.ticket = ticket;
            entry.spec = spec;
            entry.status = TaskStatus::kPending;
            entry.work = std::move(work);
            entry.onComplete = std::move(onComplete);
            entry.cancelled = false;
            entry.isSyncLease = false;

            mState->tasks.emplace(ticket.id, std::move(entry));
            if (spec.docKey.isValid())
            {
                mState->docActiveWrite[spec.docKey] = ticket.id;
            }

            // 仅捕获弱生命周期指针与值类型票据，杜绝裸 this 悬挂
            std::weak_ptr<SharedState> weakState = mState;
            auto runner = [weakState, ticket]()
            {
                EditorTaskManager::executeFrameEndEntry(weakState, ticket);
            };

            if (Agent::getInstancePtr() != nullptr)
            {
                T3D_AGENT.postFrameEndTask(std::move(runner));
            }
            else
            {
                mState->fallbackFrameEndQueue.push_back(std::move(runner));
            }

            res.admitted = true;
            res.ticket = ticket;
            res.reason = T3D_OK;
            return res;
        }

        //----------------------------------------------------------------------

        void EditorTaskManager::finishEntryLocked(SharedState &state, TaskID taskID,
            TaskStatus status, TResult code, const String &diagnostic)
        {
            auto it = state.tasks.find(taskID);
            if (it == state.tasks.end())
            {
                return;
            }

            TaskResult result;
            result.ticket = it->second.ticket;
            result.status = status;
            result.code = code;
            result.diagnostic = diagnostic;

            CompletionCallback cb = std::move(it->second.onComplete);
            const DocumentKey docKey = it->second.ticket.docKey;
            state.tasks.erase(it);

            // 仅当文档当前持锁任务 ID 与本票据完全一致时释放写锁，防误清后续任务锁
            if (docKey.isValid())
            {
                auto lockIt = state.docActiveWrite.find(docKey);
                if (lockIt != state.docActiveWrite.end() && lockIt->second == taskID)
                {
                    state.docActiveWrite.erase(lockIt);
                }
            }

            if (cb != nullptr)
            {
                cb(result);
            }
        }

        //----------------------------------------------------------------------

        void EditorTaskManager::executeFrameEndEntry(
            const std::weak_ptr<SharedState> &weakState,
            const TaskTicket &ticket)
        {
            std::shared_ptr<SharedState> state = weakState.lock();
            if (!state || !state->alive)
            {
                // 调度器已销毁：安全丢弃，零悬挂访问
                return;
            }

            auto it = state->tasks.find(ticket.id);
            if (it == state->tasks.end() || it->second.ticket != ticket)
            {
                // 已取消、已清理或代次不匹配：绝对不碰当前写锁
                return;
            }

            if (it->second.cancelled)
            {
                finishEntryLocked(*state, ticket.id, TaskStatus::kCancelled,
                    T3D_ERR_FAIL, "Task was cancelled");
                return;
            }

            // 校验工程代次、插件代次与文档版本令牌
            if (EditorDocumentManager::getInstancePtr() != nullptr)
            {
                if (ticket.projectEpoch != kInvalidProjectEpoch
                    && DOCUMENT_MGR.getProjectEpoch() != ticket.projectEpoch)
                {
                    finishEntryLocked(*state, ticket.id, TaskStatus::kStaleDropped,
                        T3D_ERR_INVALID_PARAM, "Project epoch changed");
                    return;
                }

                if (ticket.pluginEpoch != 0
                    && DOCUMENT_MGR.getPluginEpoch() != ticket.pluginEpoch)
                {
                    finishEntryLocked(*state, ticket.id, TaskStatus::kStaleDropped,
                        T3D_ERR_INVALID_PARAM, "Plugin epoch changed");
                    return;
                }

                if (!isTokenStillValid(it->second.spec))
                {
                    finishEntryLocked(*state, ticket.id, TaskStatus::kStaleDropped,
                        T3D_ERR_INVALID_PARAM, "Document token expired before frame-end execution");
                    return;
                }
            }

            it->second.status = TaskStatus::kRunning;
            TaskCallback work = it->second.work;

            const TResult code = (work != nullptr) ? work(ticket) : T3D_ERR_FAIL;

            if (!state->alive)
            {
                return;
            }

            const TaskStatus finalStatus = T3D_SUCCEEDED(code)
                ? TaskStatus::kSucceeded : TaskStatus::kFailed;
            finishEntryLocked(*state, ticket.id, finalStatus, code,
                T3D_SUCCEEDED(code) ? "" : "Frame-end task failed");
        }

        //----------------------------------------------------------------------

        bool EditorTaskManager::cancel(const TaskTicket &ticket)
        {
            if (!mState || !mState->alive || !ticket.isValid())
            {
                return false;
            }

            auto it = mState->tasks.find(ticket.id);
            if (it == mState->tasks.end() || it->second.ticket != ticket)
            {
                return false;
            }

            if (it->second.isSyncLease || !it->second.spec.cancelable)
            {
                return false;
            }

            if (it->second.status == TaskStatus::kPending)
            {
                it->second.cancelled = true;
                finishEntryLocked(*mState, ticket.id, TaskStatus::kCancelled,
                    T3D_ERR_FAIL, "Cancelled by caller");
                return true;
            }

            it->second.cancelled = true;
            return true;
        }

        //----------------------------------------------------------------------

        void EditorTaskManager::cancelDocument(const DocumentKey &docKey)
        {
            if (!mState || !mState->alive || !docKey.isValid())
            {
                return;
            }

            TArray<TaskTicket> toCancel;
            for (const auto &kv : mState->tasks)
            {
                if (kv.second.ticket.docKey == docKey && !kv.second.isSyncLease)
                {
                    toCancel.push_back(kv.second.ticket);
                }
            }

            for (const TaskTicket &t : toCancel)
            {
                cancel(t);
            }
        }

        //----------------------------------------------------------------------

        void EditorTaskManager::cancelAll()
        {
            if (!mState || !mState->alive)
            {
                return;
            }

            TArray<TaskTicket> toCancel;
            for (const auto &kv : mState->tasks)
            {
                if (!kv.second.isSyncLease)
                {
                    toCancel.push_back(kv.second.ticket);
                }
            }

            for (const TaskTicket &t : toCancel)
            {
                cancel(t);
            }
        }

        //----------------------------------------------------------------------

        void EditorTaskManager::invalidateProject(ProjectEpoch projectEpoch)
        {
            if (!mState || !mState->alive)
            {
                return;
            }

            TArray<TaskTicket> stale;
            for (const auto &kv : mState->tasks)
            {
                if (kv.second.ticket.projectEpoch == projectEpoch && !kv.second.isSyncLease)
                {
                    stale.push_back(kv.second.ticket);
                }
            }

            for (const TaskTicket &t : stale)
            {
                finishEntryLocked(*mState, t.id, TaskStatus::kStaleDropped,
                    T3D_ERR_INVALID_PARAM, "Project invalidated");
            }
        }

        //----------------------------------------------------------------------

        void EditorTaskManager::invalidatePlugin(PluginEpoch newPluginEpoch)
        {
            if (!mState || !mState->alive)
            {
                return;
            }

            TArray<TaskTicket> stale;
            for (const auto &kv : mState->tasks)
            {
                if (kv.second.ticket.pluginEpoch != newPluginEpoch && !kv.second.isSyncLease)
                {
                    stale.push_back(kv.second.ticket);
                }
            }

            for (const TaskTicket &t : stale)
            {
                finishEntryLocked(*mState, t.id, TaskStatus::kStaleDropped,
                    T3D_ERR_INVALID_PARAM, "Plugin epoch invalidated");
            }
        }

        //----------------------------------------------------------------------

        void EditorTaskManager::beginDrain(const DocumentKey &docKey)
        {
            if (mState && docKey.isValid())
            {
                mState->drainingDocs[docKey] = true;
            }
        }

        //----------------------------------------------------------------------

        void EditorTaskManager::endDrain(const DocumentKey &docKey)
        {
            if (mState && docKey.isValid())
            {
                mState->drainingDocs.erase(docKey);
            }
        }

        //----------------------------------------------------------------------

        bool EditorTaskManager::isDraining(const DocumentKey &docKey) const
        {
            if (!mState || !docKey.isValid())
            {
                return false;
            }
            auto it = mState->drainingDocs.find(docKey);
            return it != mState->drainingDocs.end() && it->second;
        }

        //----------------------------------------------------------------------

        bool EditorTaskManager::isDrained(const DocumentKey &docKey) const
        {
            if (!mState || !docKey.isValid())
            {
                return true;
            }
            return !isDocumentBusy(docKey);
        }

        //----------------------------------------------------------------------

        void EditorTaskManager::beginDrainAll()
        {
            if (mState)
            {
                mState->drainingAll = true;
            }
        }

        //----------------------------------------------------------------------

        void EditorTaskManager::endDrainAll()
        {
            if (mState)
            {
                mState->drainingAll = false;
            }
        }

        //----------------------------------------------------------------------

        bool EditorTaskManager::isDrainingAll() const
        {
            return mState && mState->drainingAll;
        }

        //----------------------------------------------------------------------

        bool EditorTaskManager::isAllDrained() const
        {
            return !hasAnyActiveTask();
        }

        //----------------------------------------------------------------------

        bool EditorTaskManager::isDocumentBusy(const DocumentKey &docKey) const
        {
            if (!mState || !docKey.isValid())
            {
                return false;
            }
            return mState->docActiveWrite.find(docKey) != mState->docActiveWrite.end();
        }

        //----------------------------------------------------------------------

        bool EditorTaskManager::hasAnyActiveTask() const
        {
            return mState && !mState->tasks.empty();
        }

        //----------------------------------------------------------------------

        size_t EditorTaskManager::getActiveTaskCount() const
        {
            return mState ? mState->tasks.size() : 0;
        }

        //----------------------------------------------------------------------

        void EditorTaskManager::pumpMainThread()
        {
            if (!mState || !mState->alive)
            {
                return;
            }

            if (!mState->completedCallbacks.empty())
            {
                auto pending = std::move(mState->completedCallbacks);
                mState->completedCallbacks.clear();
                for (auto &item : pending)
                {
                    if (item.first != nullptr)
                    {
                        item.first(item.second);
                    }
                }
            }
        }

        //----------------------------------------------------------------------

        void EditorTaskManager::pumpFallbackFrameEndTasks()
        {
            if (!mState || !mState->alive)
            {
                return;
            }

            while (!mState->fallbackFrameEndQueue.empty())
            {
                auto queue = std::move(mState->fallbackFrameEndQueue);
                mState->fallbackFrameEndQueue.clear();
                for (auto &fn : queue)
                {
                    if (fn != nullptr)
                    {
                        fn();
                    }
                }
            }
        }
    }
}
