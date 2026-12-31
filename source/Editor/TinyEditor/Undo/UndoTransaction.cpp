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

#include "Undo/UndoTransaction.h"
#include "Documents/EditorDocumentManager.h"

namespace Tiny3D
{
    namespace Editor
    {
        namespace
        {
            TUnorderedMap<DocumentKey, UndoTransaction *, DocumentKeyHash> &activeRootMap()
            {
                static TUnorderedMap<DocumentKey, UndoTransaction *, DocumentKeyHash> sMap;
                return sMap;
            }
        }

        //----------------------------------------------------------------------

        TUnorderedMap<DocumentKey, std::shared_ptr<UndoTransaction::SharedBatch>, DocumentKeyHash> &
        UndoTransaction::activeBatches()
        {
            static TUnorderedMap<DocumentKey, std::shared_ptr<SharedBatch>, DocumentKeyHash> sBatches;
            return sBatches;
        }

        //----------------------------------------------------------------------

        UndoTransaction *UndoTransaction::getActiveForDocument(const DocumentKey &docKey)
        {
            auto &map = activeRootMap();
            auto it = map.find(docKey);
            return (it != map.end()) ? it->second : nullptr;
        }

        //----------------------------------------------------------------------

        UndoTransaction::UndoTransaction(const DocumentKey &docKey, const String &label,
            const String &mergeKey)
            : mDocKey(docKey)
        {
            if (!docKey.isValid())
            {
                mError = T3D_ERR_INVALID_PARAM;
                mClosed = true;
                return;
            }

            auto &batches = activeBatches();
            auto it = batches.find(docKey);
            if (it != batches.end() && it->second != nullptr)
            {
                // 嵌套加入已有活动事务
                mBatch = it->second;
                ++mBatch->depth;
                mIsRoot = false;
            }
            else
            {
                mBatch = std::make_shared<SharedBatch>();
                mBatch->docKey = docKey;
                mBatch->record.label = label;
                mBatch->record.mergeKey = mergeKey;
                if (SelectionManager::getInstancePtr() != nullptr)
                {
                    mBatch->record.selectionBefore = SELECTION_MGR.captureSnapshot();
                }
                mBatch->depth = 1;
                batches[docKey] = mBatch;
                activeRootMap()[docKey] = this;
                mIsRoot = true;
            }
        }

        //----------------------------------------------------------------------

        UndoTransaction::~UndoTransaction()
        {
            if (!mClosed)
            {
                cancel();
            }
        }

        //----------------------------------------------------------------------

        TResult UndoTransaction::addOp(UndoOp &&op)
        {
            if (mClosed || mBatch == nullptr)
            {
                return T3D_ERR_INVALID_PARAM;
            }
            if (mBatch->failed)
            {
                return mBatch->error;
            }

            mBatch->record.ops.push_back(std::move(op));
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        void UndoTransaction::addPreviewRevertHook(RevertHook hook)
        {
            if (!mClosed && mBatch != nullptr && hook != nullptr)
            {
                mBatch->revertHooks.push_back(std::move(hook));
            }
        }

        //----------------------------------------------------------------------

        void UndoTransaction::setSelectionAfter(const SelectionSnapshot &snapshot)
        {
            if (!mClosed && mBatch != nullptr)
            {
                mBatch->record.selectionAfter = snapshot;
                mBatch->hasSelectionAfter = true;
            }
        }

        //----------------------------------------------------------------------

        void UndoTransaction::markFailed(TResult err, const String &diagnostic)
        {
            const TResult code = T3D_FAILED(err) ? err : T3D_ERR_FAIL;
            mError = code;
            if (mBatch != nullptr)
            {
                mBatch->failed = true;
                mBatch->error = code;
                if (!diagnostic.empty())
                {
                    mBatch->diagnostic = diagnostic;
                }
            }
        }

        //----------------------------------------------------------------------

        void UndoTransaction::cancel()
        {
            if (mClosed)
            {
                return;
            }
            mClosed = true;

            if (mBatch == nullptr)
            {
                return;
            }

            mBatch->failed = true;
            if (T3D_SUCCEEDED(mBatch->error))
            {
                mBatch->error = T3D_ERR_FAIL;
            }

            if (mBatch->depth > 0)
            {
                --mBatch->depth;
            }

            if (mIsRoot)
            {
                // 最外层取消：逆序还原所有预览态并彻底清理批次
                for (auto it = mBatch->revertHooks.rbegin(); it != mBatch->revertHooks.rend(); ++it)
                {
                    if (*it != nullptr)
                    {
                        (*it)();
                    }
                }
                mBatch->revertHooks.clear();
                mBatch->record.ops.clear();
                activeBatches().erase(mDocKey);
                activeRootMap().erase(mDocKey);
            }
        }

        //----------------------------------------------------------------------

        TResult UndoTransaction::commit(UndoManager::CompletionCallback onComplete)
        {
            if (mClosed)
            {
                return T3D_ERR_INVALID_PARAM;
            }
            mClosed = true;

            if (mBatch == nullptr)
            {
                return T3D_ERR_INVALID_PARAM;
            }

            if (mBatch->depth > 0)
            {
                --mBatch->depth;
            }

            // 嵌套内层：如果已经失败，透传失败（外层也将被连带回滚）
            if (!mIsRoot)
            {
                return mBatch->failed ? mBatch->error : T3D_OK;
            }

            // 最外层：清理活动映射
            activeBatches().erase(mDocKey);
            activeRootMap().erase(mDocKey);

            // 若任一内层失败或取消，逆序还原全部预览态并拒绝入栈
            if (mBatch->failed)
            {
                for (auto it = mBatch->revertHooks.rbegin(); it != mBatch->revertHooks.rend(); ++it)
                {
                    if (*it != nullptr)
                    {
                        (*it)();
                    }
                }
                const TResult err = T3D_FAILED(mBatch->error) ? mBatch->error : T3D_ERR_FAIL;
                if (onComplete != nullptr)
                {
                    onComplete(err, mBatch->diagnostic);
                }
                return err;
            }

            // 空事务：静默成功、不产生空历史记录
            if (mBatch->record.ops.empty())
            {
                if (onComplete != nullptr)
                {
                    onComplete(T3D_OK, "");
                }
                return T3D_OK;
            }

            if (!mBatch->hasSelectionAfter && SelectionManager::getInstancePtr() != nullptr)
            {
                mBatch->record.selectionAfter = SELECTION_MGR.captureSnapshot();
            }

            if (UndoManager::getInstancePtr() == nullptr)
            {
                for (auto it = mBatch->revertHooks.rbegin(); it != mBatch->revertHooks.rend(); ++it)
                {
                    if (*it != nullptr) (*it)();
                }
                return T3D_ERR_FAIL;
            }

            auto revertHooks = std::move(mBatch->revertHooks);
            TResult ret = UNDO_MGR.submitRecord(mDocKey, std::move(mBatch->record),
                [revertHooks, onComplete](TResult r, const String &diag)
                {
                    if (T3D_FAILED(r))
                    {
                        for (auto it = revertHooks.rbegin(); it != revertHooks.rend(); ++it)
                        {
                            if (*it != nullptr)
                            {
                                (*it)();
                            }
                        }
                    }
                    if (onComplete != nullptr)
                    {
                        onComplete(r, diag);
                    }
                });

            return ret;
        }
    }
}
