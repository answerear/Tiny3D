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

#include "Tasks/EditorTaskTypes.h"
#include <memory>

namespace Tiny3D
{
    namespace Editor
    {
        /**
         * \brief 编辑器统一任务与写互斥调度器（ED-20 阶段 A）
         * \remarks
         *  - 对所有文档提供"单文档同一时刻最多一个活动写任务"的统一准入与互斥；
         *  - 封装 T3D_AGENT.postFrameEndTask，强制使用弱生命周期票据 + 代次校验，
         *    杜绝裸 this 悬挂与过期回调误清 busy 锁；
         *  - 关工程 / Play / 插件热重载 / 退出前支持 beginDrain 与 isDrained。
         */
        class EditorTaskManager
            : public Allocator
            , public Singleton<EditorTaskManager>
        {
        public:
            using TaskCallback = TFunction<TResult(const TaskTicket &)>;
            using CompletionCallback = TFunction<void(const TaskResult &)>;

            EditorTaskManager();
            ~EditorTaskManager() override;

            /// 同步纯值写入（如已就绪属性微调）申请瞬时写许可；与活动帧末/保存任务互斥
            TaskAdmission tryAcquireSyncWrite(const TaskSpec &spec);

            /// 释放同步写许可（必须按票据匹配释放）
            void releaseSyncWrite(const TaskTicket &ticket);

            /// RAII 同步写许可守卫
            class ScopedSyncWrite
            {
            public:
                ScopedSyncWrite() = default;
                ScopedSyncWrite(EditorTaskManager *mgr, const TaskAdmission &admission)
                    : mMgr(mgr), mAdmission(admission) {}
                ~ScopedSyncWrite() { release(); }

                ScopedSyncWrite(const ScopedSyncWrite &) = delete;
                ScopedSyncWrite &operator=(const ScopedSyncWrite &) = delete;

                ScopedSyncWrite(ScopedSyncWrite &&other) noexcept
                    : mMgr(other.mMgr), mAdmission(other.mAdmission)
                {
                    other.mMgr = nullptr;
                    other.mAdmission = TaskAdmission{};
                }

                bool isAdmitted() const { return mAdmission.admitted; }
                const TaskAdmission &admission() const { return mAdmission; }

                void release()
                {
                    if (mMgr != nullptr && mAdmission.admitted)
                    {
                        mMgr->releaseSyncWrite(mAdmission.ticket);
                    }
                    mMgr = nullptr;
                    mAdmission = TaskAdmission{};
                }

            private:
                EditorTaskManager *mMgr {nullptr};
                TaskAdmission      mAdmission {};
            };

            ScopedSyncWrite acquireSyncWriteScope(const TaskSpec &spec);

            /**
             * \brief 提交一个帧末安全点任务（在 Agent::endFrame() 延迟销毁之后运行）
             * \param spec 任务规格与前置版本令牌
             * \param work 安全点实际业务执行体（仅当票据与文档代次全部有效时触发）
             * \param onComplete 完成/取消/过期丢弃回执（可选）
             */
            TaskAdmission submitFrameEndTask(const TaskSpec &spec,
                TaskCallback work, CompletionCallback onComplete = nullptr);

            /// 按票据取消任务（若已入队帧末，到期自动丢弃，不执行且不误清后续锁）
            bool cancel(const TaskTicket &ticket);

            /// 取消指定文档的全部挂起/活动任务
            void cancelDocument(const DocumentKey &docKey);

            /// 取消所有任务
            void cancelAll();

            /// 使属于指定工程代次的全部挂起任务失效
            void invalidateProject(ProjectEpoch projectEpoch);

            /// 使早于新插件代次的全部挂起任务失效
            void invalidatePlugin(PluginEpoch newPluginEpoch);

            /// 进入文档排空态（拒绝新任务，等待已提交任务终结）
            void beginDrain(const DocumentKey &docKey);
            void endDrain(const DocumentKey &docKey);
            bool isDraining(const DocumentKey &docKey) const;
            bool isDrained(const DocumentKey &docKey) const;

            /// 全局排空（关闭工程 / 切换 Play / 卸载插件 / 退出前）
            void beginDrainAll();
            void endDrainAll();
            bool isDrainingAll() const;
            bool isAllDrained() const;

            /// 查询指定文档或任意文档是否存在活动/排队写任务
            bool isDocumentBusy(const DocumentKey &docKey) const;
            bool hasAnyActiveTask() const;
            size_t getActiveTaskCount() const;

            /// 主线程每帧泵送（派发已完成回执，供 EditorApp::onTick 调用）
            void pumpMainThread();

            /// 无 Agent 运行环境或测试辅助：手动泵送本地帧末回退队列
            void pumpFallbackFrameEndTasks();

            /// 强制在销毁前断开弱生命周期状态（安全销毁门）
            void shutdown();

        private:
            struct ActiveTaskEntry
            {
                TaskTicket         ticket {};
                TaskSpec           spec {};
                TaskStatus         status {TaskStatus::kPending};
                TaskCallback       work {nullptr};
                CompletionCallback onComplete {nullptr};
                bool               cancelled {false};
                bool               isSyncLease {false};
            };

            struct SharedState
            {
                bool alive {true};
                bool drainingAll {false};
                TaskID nextTaskID {1};
                TaskGeneration nextGeneration {1};
                TUnorderedMap<TaskID, ActiveTaskEntry> tasks {};
                TUnorderedMap<DocumentKey, TaskID, DocumentKeyHash> docActiveWrite {};
                TUnorderedMap<DocumentKey, bool, DocumentKeyHash> drainingDocs {};
                TArray<std::pair<CompletionCallback, TaskResult>> completedCallbacks {};
                TArray<TFunction<void()>> fallbackFrameEndQueue {};
            };

            static void executeFrameEndEntry(const std::weak_ptr<SharedState> &weakState,
                const TaskTicket &ticket);

            static bool isTokenStillValid(const TaskSpec &spec);

            static void finishEntryLocked(SharedState &state, TaskID taskID,
                TaskStatus status, TResult code, const String &diagnostic);

            std::shared_ptr<SharedState> mState;
        };

        #define TASK_MGR (EditorTaskManager::getInstance())
    }
}
