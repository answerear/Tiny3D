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

#include <Tiny3D.h>

namespace Tiny3D
{
    namespace Editor
    {
        using ProjectEpoch          = uint64_t;
        using DocumentID            = uint64_t;
        using DocumentInstanceEpoch = uint64_t;
        using DocumentRevision      = uint64_t;
        using PluginEpoch           = uint64_t;
        using HistoryStateID        = uint64_t;

        constexpr ProjectEpoch          kInvalidProjectEpoch          = 0;
        constexpr DocumentID            kInvalidDocumentID            = 0;
        constexpr DocumentInstanceEpoch kInvalidDocumentInstanceEpoch = 0;
        constexpr HistoryStateID        kInvalidHistoryStateID        = 0;

        /// 编辑器文档种类
        enum class DocumentKind : uint8_t
        {
            kNone = 0,
            kScene,
            kPrefab,
            kAsset,
            kProjectSettings
        };

        /// 编辑器文档运行状态
        enum class DocumentStatus : uint8_t
        {
            kClosed = 0,
            kReady,
            kSuspended,
            kSaving,
            kReadOnly,
            kConflict,
            kRecoveryRequired
        };

        /// 稳定文档身份键：{工程代次, 文档 ID}，不以文件路径或场景 UUID 分栈
        struct DocumentKey
        {
            ProjectEpoch projectEpoch {kInvalidProjectEpoch};
            DocumentID   documentID   {kInvalidDocumentID};

            bool isValid() const
            {
                return projectEpoch != kInvalidProjectEpoch
                    && documentID != kInvalidDocumentID;
            }

            bool operator==(const DocumentKey &rhs) const
            {
                return projectEpoch == rhs.projectEpoch
                    && documentID == rhs.documentID;
            }

            bool operator!=(const DocumentKey &rhs) const
            {
                return !(*this == rhs);
            }
        };

        struct DocumentKeyHash
        {
            size_t operator()(const DocumentKey &key) const noexcept
            {
                const size_t h1 = std::hash<uint64_t>{}(key.projectEpoch);
                const size_t h2 = std::hash<uint64_t>{}(key.documentID);
                return h1 ^ (h2 + 0x9e3779b97f4a7c15ULL + (h1 << 6) + (h1 >> 2));
            }
        };

        /// 跨帧/跨任务校验用的文档版本令牌（不含任何对象指针）
        struct DocumentToken
        {
            DocumentKey           key {};
            DocumentInstanceEpoch instanceEpoch {kInvalidDocumentInstanceEpoch};
            DocumentRevision      revision {0};
            PluginEpoch           pluginEpoch {0};

            bool isValid() const
            {
                return key.isValid() && instanceEpoch != kInvalidDocumentInstanceEpoch;
            }

            bool operator==(const DocumentToken &rhs) const
            {
                return key == rhs.key
                    && instanceEpoch == rhs.instanceEpoch
                    && revision == rhs.revision
                    && pluginEpoch == rhs.pluginEpoch;
            }

            bool operator!=(const DocumentToken &rhs) const
            {
                return !(*this == rhs);
            }
        };

        /// 文档内容状态摘要（由 ED-03 与非历史修改同步给 ED-19）
        struct DocumentContentState
        {
            HistoryStateID historyStateID {kInvalidHistoryStateID};
            bool           atCleanSavePoint {false};
            bool           hasPersistentSavePoint {false};
            uint64_t       nonHistoryMutationEpoch {0};
        };

        /// 单文档保存完成回执（只有写入成功且版本匹配才更新保存点）
        struct SaveReceipt
        {
            uint64_t             ticket {0};
            DocumentToken        token {};
            DocumentContentState savedState {};
            uint64_t             newDiskRevision {0};
            TResult              result {T3D_ERR_FAIL};
        };

        /// Play 模式进入前固定的编辑基线（ED-04 / ED-07 / ED-19 共享契约）
        struct PlayModeBaseline
        {
            DocumentKey           docKey {};
            UUID                  sceneAssetUUID {UUID::INVALID};
            DocumentRevision      savedRevision {0};
            HistoryStateID        savedHistoryStateID {kInvalidHistoryStateID};
            PluginEpoch           pluginEpoch {0};
            bool                  valid {false};
        };
    }
}
