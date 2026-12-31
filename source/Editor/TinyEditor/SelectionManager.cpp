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

#include "SelectionManager.h"
#include "Documents/EditorDocumentManager.h"
#include "Edit/EditorObjectAccess.h"

namespace Tiny3D
{
    namespace Editor
    {
        //----------------------------------------------------------------------

        SelectionSnapshot SelectionManager::captureSnapshot() const
        {
            return mSnapshot;
        }

        //----------------------------------------------------------------------

        bool SelectionManager::isKeyAliveInDocument(const SelectionKey &key,
            const DocumentKey &docKey) const
        {
            if (!key.isValid())
            {
                return false;
            }

            if (key.kind == SelectionKind::kAsset)
            {
                return true;
            }

            if (key.kind != SelectionKind::kGameObject)
            {
                return false;
            }

            if (docKey.isValid() && key.docKey != docKey)
            {
                return false;
            }

            if (EditorDocumentManager::getInstancePtr() == nullptr)
            {
                return false;
            }

            Scene *scene = DOCUMENT_MGR.getScene(docKey.isValid() ? docKey : key.docKey);
            if (scene == nullptr)
            {
                return false;
            }

            GameObject *obj = nullptr;
            return T3D_SUCCEEDED(EditorObjectAccess::resolveGameObject(*scene, key.id, obj))
                && obj != nullptr;
        }

        //----------------------------------------------------------------------

        void SelectionManager::restoreSnapshot(const SelectionSnapshot &snapshot,
            const DocumentKey &docKey)
        {
            SelectionSnapshot filtered;
            for (const SelectionKey &key : snapshot.items)
            {
                if (!isKeyAliveInDocument(key, docKey))
                {
                    continue;
                }

                bool dup = false;
                for (const SelectionKey &existing : filtered.items)
                {
                    if (existing == key)
                    {
                        dup = true;
                        break;
                    }
                }
                if (!dup)
                {
                    filtered.items.push_back(key);
                }
            }

            if (snapshot.active.isValid() && isKeyAliveInDocument(snapshot.active, docKey))
            {
                filtered.active = snapshot.active;
            }
            else if (!filtered.items.empty())
            {
                filtered.active = filtered.items.back();
            }

            if (snapshot.anchor.isValid() && isKeyAliveInDocument(snapshot.anchor, docKey))
            {
                filtered.anchor = snapshot.anchor;
            }
            else if (!filtered.items.empty())
            {
                filtered.anchor = filtered.items.front();
            }

            applySnapshot(filtered);
        }

        //----------------------------------------------------------------------

        void SelectionManager::selectSingle(const SelectionKey &key)
        {
            SelectionSnapshot next;
            if (key.isValid())
            {
                next.items.push_back(key);
                next.active = key;
                next.anchor = key;
            }
            applySnapshot(next);
        }

        //----------------------------------------------------------------------

        void SelectionManager::setSelection(const TArray<SelectionKey> &keys,
            const SelectionKey &activeKey)
        {
            SelectionSnapshot next;
            for (const SelectionKey &k : keys)
            {
                if (!k.isValid())
                {
                    continue;
                }

                bool dup = false;
                for (const SelectionKey &existing : next.items)
                {
                    if (existing == k)
                    {
                        dup = true;
                        break;
                    }
                }
                if (!dup)
                {
                    next.items.push_back(k);
                }
            }

            if (activeKey.isValid())
            {
                for (const SelectionKey &existing : next.items)
                {
                    if (existing == activeKey)
                    {
                        next.active = activeKey;
                        break;
                    }
                }
            }
            if (!next.active.isValid() && !next.items.empty())
            {
                next.active = next.items.back();
            }
            if (!next.items.empty())
            {
                next.anchor = next.items.front();
            }

            applySnapshot(next);
        }

        //----------------------------------------------------------------------

        void SelectionManager::toggleSelection(const SelectionKey &key)
        {
            if (!key.isValid())
            {
                return;
            }

            SelectionSnapshot next = mSnapshot;
            auto it = next.items.begin();
            for (; it != next.items.end(); ++it)
            {
                if (*it == key)
                {
                    break;
                }
            }

            if (it != next.items.end())
            {
                next.items.erase(it);
                if (next.active == key)
                {
                    next.active = next.items.empty() ? SelectionKey{} : next.items.back();
                }
                if (next.anchor == key)
                {
                    next.anchor = next.items.empty() ? SelectionKey{} : next.items.front();
                }
            }
            else
            {
                next.items.push_back(key);
                next.active = key;
                if (!next.anchor.isValid())
                {
                    next.anchor = key;
                }
            }

            applySnapshot(next);
        }

        //----------------------------------------------------------------------

        void SelectionManager::selectRange(const TArray<SelectionKey> &orderedKeys,
            const SelectionKey &target)
        {
            if (!target.isValid())
            {
                return;
            }

            size_t anchorIdx = orderedKeys.size();
            size_t targetIdx = orderedKeys.size();
            for (size_t i = 0; i < orderedKeys.size(); ++i)
            {
                if (orderedKeys[i] == mSnapshot.anchor)
                {
                    anchorIdx = i;
                }
                if (orderedKeys[i] == target)
                {
                    targetIdx = i;
                }
            }

            if (targetIdx == orderedKeys.size())
            {
                selectSingle(target);
                return;
            }

            if (anchorIdx == orderedKeys.size())
            {
                anchorIdx = targetIdx;
            }

            const size_t beginIdx = (anchorIdx <= targetIdx) ? anchorIdx : targetIdx;
            const size_t endIdx = (anchorIdx <= targetIdx) ? targetIdx : anchorIdx;

            SelectionSnapshot next;
            for (size_t i = beginIdx; i <= endIdx; ++i)
            {
                if (orderedKeys[i].isValid())
                {
                    next.items.push_back(orderedKeys[i]);
                }
            }
            next.anchor = orderedKeys[anchorIdx];
            next.active = target;
            applySnapshot(next);
        }

        //----------------------------------------------------------------------

        void SelectionManager::clear()
        {
            applySnapshot(SelectionSnapshot{});
        }

        //----------------------------------------------------------------------

        void SelectionManager::pruneInvalid(const DocumentKey &docKey)
        {
            restoreSnapshot(mSnapshot, docKey);
        }

        //----------------------------------------------------------------------

        void SelectionManager::clearDocument(const DocumentKey &docKey)
        {
            SelectionSnapshot next;
            for (const SelectionKey &k : mSnapshot.items)
            {
                if (k.kind != SelectionKind::kGameObject || k.docKey != docKey)
                {
                    next.items.push_back(k);
                }
            }
            if (mSnapshot.active.kind != SelectionKind::kGameObject || mSnapshot.active.docKey != docKey)
            {
                next.active = mSnapshot.active;
            }
            else if (!next.items.empty())
            {
                next.active = next.items.back();
            }

            if (mSnapshot.anchor.kind != SelectionKind::kGameObject || mSnapshot.anchor.docKey != docKey)
            {
                next.anchor = mSnapshot.anchor;
            }
            else if (!next.items.empty())
            {
                next.anchor = next.items.front();
            }

            applySnapshot(next);
        }

        //----------------------------------------------------------------------

        bool SelectionManager::isSelected(const SelectionKey &key) const
        {
            for (const SelectionKey &k : mSnapshot.items)
            {
                if (k == key)
                {
                    return true;
                }
            }
            return false;
        }

        //----------------------------------------------------------------------

        bool SelectionManager::isGameObjectSelected(const DocumentKey &docKey,
            const UUID &uuid) const
        {
            return isSelected(SelectionKey::makeGameObject(docKey, uuid));
        }

        //----------------------------------------------------------------------

        TArray<UUID> SelectionManager::getSelectedGameObjectUUIDs(
            const DocumentKey &docKey) const
        {
            TArray<UUID> out;
            for (const SelectionKey &k : mSnapshot.items)
            {
                if (k.kind == SelectionKind::kGameObject
                    && (!docKey.isValid() || k.docKey == docKey))
                {
                    out.push_back(k.id);
                }
            }
            return out;
        }

        //----------------------------------------------------------------------

        UUID SelectionManager::getPrimaryGameObjectUUID(const DocumentKey &docKey) const
        {
            if (mSnapshot.active.kind == SelectionKind::kGameObject
                && (!docKey.isValid() || mSnapshot.active.docKey == docKey))
            {
                return mSnapshot.active.id;
            }

            for (const SelectionKey &k : mSnapshot.items)
            {
                if (k.kind == SelectionKind::kGameObject
                    && (!docKey.isValid() || k.docKey == docKey))
                {
                    return k.id;
                }
            }
            return UUID::INVALID;
        }

        //----------------------------------------------------------------------

        GameObject *SelectionManager::resolvePrimaryGameObject(
            const DocumentKey &docKey) const
        {
            const UUID uuid = getPrimaryGameObjectUUID(docKey);
            if (uuid == UUID::INVALID || EditorDocumentManager::getInstancePtr() == nullptr)
            {
                return nullptr;
            }

            Scene *scene = DOCUMENT_MGR.getScene(docKey);
            if (scene == nullptr)
            {
                return nullptr;
            }

            GameObject *obj = nullptr;
            if (T3D_FAILED(EditorObjectAccess::resolveGameObject(*scene, uuid, obj)))
            {
                return nullptr;
            }
            return obj;
        }

        //----------------------------------------------------------------------

        uint64_t SelectionManager::addChangeListener(ChangeCallback callback)
        {
            const uint64_t id = mNextListenerID++;
            mListeners.emplace_back(id, std::move(callback));
            return id;
        }

        //----------------------------------------------------------------------

        void SelectionManager::removeChangeListener(uint64_t listenerID)
        {
            for (auto it = mListeners.begin(); it != mListeners.end(); ++it)
            {
                if (it->first == listenerID)
                {
                    mListeners.erase(it);
                    return;
                }
            }
        }

        //----------------------------------------------------------------------

        void SelectionManager::applySnapshot(const SelectionSnapshot &next)
        {
            if (mSnapshot == next)
            {
                return;
            }

            const SelectionSnapshot prev = mSnapshot;
            mSnapshot = next;

            // 拷贝监听列表，避免回调重入增删监听造成迭代器失效
            auto listenersCopy = mListeners;
            for (const auto &entry : listenersCopy)
            {
                if (entry.second != nullptr)
                {
                    entry.second(prev, mSnapshot);
                }
            }
        }
    }
}
