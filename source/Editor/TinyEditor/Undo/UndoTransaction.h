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
#include "Undo/UndoOperations.h"
#include "Undo/UndoManager.h"

namespace Tiny3D
{
    namespace Editor
    {
        /// 事务内尚未提交的新建对象/组件临时键（可安全在同事务后续操作中引用其最终 UUID）
        struct TempObjectKey
        {
            UUID resolvedId {UUID::INVALID};
            bool isValid() const { return resolvedId != UUID::INVALID; }
        };

        struct TempComponentKey
        {
            UUID ownerId {UUID::INVALID};
            UUID resolvedId {UUID::INVALID};
            bool isValid() const { return ownerId != UUID::INVALID && resolvedId != UUID::INVALID; }
        };

        /**
         * \brief 复合编辑事务：支持嵌套、显式 commit / cancel、析构默认回滚、内层失败连带外层失败
         */
        class UndoTransaction
        {
        public:
            using RevertHook = TFunction<void()>;

            UndoTransaction(const DocumentKey &docKey, const String &label,
                const String &mergeKey = "");
            ~UndoTransaction();

            UndoTransaction(const UndoTransaction &) = delete;
            UndoTransaction &operator=(const UndoTransaction &) = delete;

            /// 添加原子操作到当前活动事务（嵌套时并入外层记录）
            TResult addOp(UndoOp &&op);

            /// 注册预览态回滚钩子（未 commit 而 cancel/析构时按逆序执行）
            void addPreviewRevertHook(RevertHook hook);

            /// 设置事务提交完成后的目标选集（不设则保持当前选集）
            void setSelectionAfter(const SelectionSnapshot &snapshot);

            /// 标记当前事务失败（嵌套事务内层失败自动连带外层失败）
            void markFailed(TResult err, const String &diagnostic = "");

            /// 提交当前事务（仅最外层真正向 UndoManager 提交）
            TResult commit(UndoManager::CompletionCallback onComplete = nullptr);

            /// 取消当前事务并逆序还原所有预览态
            void cancel();

            bool isClosed() const { return mClosed; }
            bool isFailed() const { return T3D_FAILED(mError); }
            TResult getError() const { return mError; }
            const DocumentKey &getDocumentKey() const { return mDocKey; }

            /// 查询当前线程是否处于某文档的活动事务中
            static UndoTransaction *getActiveForDocument(const DocumentKey &docKey);

        private:
            struct SharedBatch
            {
                DocumentKey             docKey {};
                UndoRecord              record {};
                TArray<RevertHook>      revertHooks {};
                bool                    hasSelectionAfter {false};
                bool                    failed {false};
                TResult                 error {T3D_OK};
                String                  diagnostic {};
                size_t                  depth {0};
            };

            static TUnorderedMap<DocumentKey, std::shared_ptr<SharedBatch>, DocumentKeyHash> &activeBatches();

            DocumentKey                   mDocKey {};
            std::shared_ptr<SharedBatch>  mBatch {};
            bool                          mIsRoot {false};
            bool                          mClosed {false};
            TResult                       mError {T3D_OK};
        };

        /// RAII 作用域事务：离开作用域未显式 commit() 则自动 cancel() 并还原预览
        class ScopedUndoTransaction
        {
        public:
            ScopedUndoTransaction(const DocumentKey &docKey, const String &label,
                const String &mergeKey = "")
                : mTx(docKey, label, mergeKey) {}

            ~ScopedUndoTransaction() = default;

            ScopedUndoTransaction(const ScopedUndoTransaction &) = delete;
            ScopedUndoTransaction &operator=(const ScopedUndoTransaction &) = delete;

            UndoTransaction &tx() { return mTx; }
            TResult addOp(UndoOp &&op) { return mTx.addOp(std::move(op)); }
            void addPreviewRevertHook(UndoTransaction::RevertHook hook) { mTx.addPreviewRevertHook(std::move(hook)); }
            void setSelectionAfter(const SelectionSnapshot &snapshot) { mTx.setSelectionAfter(snapshot); }
            void markFailed(TResult err, const String &diag = "") { mTx.markFailed(err, diag); }
            TResult commit(UndoManager::CompletionCallback onComplete = nullptr) { return mTx.commit(std::move(onComplete)); }
            void cancel() { mTx.cancel(); }

        private:
            UndoTransaction mTx;
        };
    }
}
