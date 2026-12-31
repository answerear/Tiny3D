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
        using TaskID         = uint64_t;
        using TaskGeneration = uint64_t;

        constexpr TaskID kInvalidTaskID = 0;

        /// 编辑器主线程/帧末任务种类（ED-20 阶段 A）
        enum class TaskKind : uint8_t
        {
            kNone = 0,
            kSyncValueEdit,
            kStructuralEdit,
            kUndoReplay,
            kRedoReplay,
            kDocumentSave,
            kDocumentReload,
            kPluginReload,
            kPlayTransition
        };

        /// 任务生命周期终态
        enum class TaskStatus : uint8_t
        {
            kPending = 0,
            kRunning,
            kSucceeded,
            kFailed,
            kCancelled,
            kStaleDropped
        };

        /// 任务唯一票据（值语义，禁止带裸对象指针）
        struct TaskTicket
        {
            TaskID         id {kInvalidTaskID};
            TaskGeneration generation {0};
            DocumentKey    docKey {};
            ProjectEpoch   projectEpoch {kInvalidProjectEpoch};
            PluginEpoch    pluginEpoch {0};

            bool isValid() const
            {
                return id != kInvalidTaskID && generation != 0;
            }

            bool operator==(const TaskTicket &rhs) const
            {
                return id == rhs.id && generation == rhs.generation;
            }

            bool operator!=(const TaskTicket &rhs) const
            {
                return !(*this == rhs);
            }
        };

        /// 任务提交规格
        struct TaskSpec
        {
            TaskKind      kind {TaskKind::kNone};
            DocumentKey   docKey {};
            DocumentToken requiredToken {};
            bool          blocking {false};
            bool          cancelable {true};
            bool          requireExactRevision {true};
            String        dedupKey {};
            String        debugName {};
        };

        /// 任务受理回执
        struct TaskAdmission
        {
            bool       admitted {false};
            TaskTicket ticket {};
            TResult    reason {T3D_ERR_FAIL};
            String     diagnostic {};
        };

        /// 任务执行结果
        struct TaskResult
        {
            TaskTicket ticket {};
            TaskStatus status {TaskStatus::kFailed};
            TResult    code {T3D_ERR_FAIL};
            String     diagnostic {};
        };
    }
}
