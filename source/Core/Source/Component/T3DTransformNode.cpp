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


#include "Component/T3DTransformNode.h"
#include "Component/T3DTransform3D.h"
#include "Kernel/T3DGameObject.h"
#include "Render/T3DRenderPipeline.h"
#include "T3DErrorDef.h"
#include <algorithm>


namespace Tiny3D
{
#if !defined (USE_GENARAL_MULTI_TREE)
    //--------------------------------------------------------------------------

    TransformNode::TransformNode(const UUID& uuid)
        : Component(uuid)
    {
    }

    TransformNode::~TransformNode()
    {
        // removeAllChildren();
    }

    //--------------------------------------------------------------------------
    
    TResult TransformNode::addChild(TransformNode *node)
    {
        T3D_ASSERT(node->getParent() == nullptr);
        
        if (mFirstChild == nullptr)
        {
            // 没有子结点
            mLastChild = mFirstChild = node;
        }
        else
        {
            // 有子结点，直接插入子结点链表末尾
            node->mPrevSibling = mLastChild;
            node->mNextSibling = nullptr;
            mLastChild->mNextSibling = node;
            mLastChild = node;
        }

        node->mParent = this;
        mChildrenCount++;
        mChildrenUUID.emplace_back(node->getUUID());
        T3D_ASSERT(mChildrenCount == mChildrenUUID.size());
        node->onAttachParent(this);

        GameObject *go = node->getGameObject();
        if (go != nullptr)
        {
            go->syncHierarchyActiveState();
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult TransformNode::removeChild(TransformNode *node)
    {
        TResult ret = T3D_OK;

        do 
        {
            if (node == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_ENGINE, "Invalid node pointer !");
                ret = T3D_ERR_INVALID_POINTER;
                break;
            }

            ret = removeChild(node->getUUID());
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult TransformNode::removeChild(const UUID &nodeID)
    {
        TResult ret = T3D_OK;

        do 
        {
            if (nodeID == UUID::INVALID)
            {
                T3D_LOG_ERROR(LOG_TAG_ENGINE, "Invalid node ID !");
                ret = T3D_ERR_INVALID_ID;
                break;
            }

            auto it = std::find(mChildrenUUID.begin(), mChildrenUUID.end(), nodeID);
            if (it != mChildrenUUID.end())
            {
                mChildrenUUID.erase(it);
            }
            
            TransformNode *child = mFirstChild;

            while (child != nullptr)
            {
                if (child->getUUID() == nodeID)
                {
                    // 找到要删除的，先断开链表前后关系
                    child->onDetachParent(this);
                    child->mParent = nullptr;
                    mChildrenCount--;

                    if (child->mPrevSibling != nullptr)
                        child->mPrevSibling->mNextSibling = child->mNextSibling;
                    if (child->mNextSibling != nullptr)
                        child->mNextSibling->mPrevSibling = child->mPrevSibling;

                    break;
                }

                child = child->mNextSibling;
            }

            T3D_ASSERT(mChildrenCount == mChildrenUUID.size());
            
            if (mChildrenCount == 0)
            {
                mFirstChild = nullptr;
                mLastChild = nullptr;
            }

            if (child != nullptr)
            {
                GameObject *go = child->getGameObject();
                if (go != nullptr)
                {
                    go->syncHierarchyActiveState();
                }
            }
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult TransformNode::removeAllChildren()
    {
        TResult ret = T3D_OK;

        TList<TransformNode *> detached;
        TransformNode *child = mFirstChild;

        while (child != nullptr)
        {
            detached.push_back(child);
            child->onDetachParent(this);
            child->mParent = nullptr;
            if (child->mPrevSibling != nullptr)
                child->mPrevSibling->mNextSibling = nullptr;
            child->mPrevSibling = nullptr;
            if (child->mNextSibling != nullptr)
                child->mNextSibling->mPrevSibling = nullptr;
            child = child->mNextSibling;
        }

        mFirstChild = mLastChild = nullptr;
        mChildrenCount = 0;

        mChildrenUUID.clear();

        for (TransformNode *node : detached)
        {
            GameObject *go = node->getGameObject();
            if (go != nullptr)
            {
                go->syncHierarchyActiveState();
            }
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult TransformNode::removeFromParent()
    {
        TResult ret = T3D_OK;

        if (mParent != nullptr)
        {
            mParent->removeChild(this);
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    TransformNode *TransformNode::getChild(const UUID &nodeID) const
    {
        TransformNode *child = nullptr;
        TransformNode *temp = mFirstChild;

        while (temp != nullptr)
        {
            if (temp->getUUID() == nodeID)
            {
                child = temp;
                break;
            }

            temp = temp->mNextSibling;
        }

        return child;
    }

    //--------------------------------------------------------------------------

    TransformNode *TransformNode::getChild(const String &name) const
    {
        TransformNode *child = nullptr;
        TransformNode *temp = mFirstChild;

        while (temp != nullptr)
        {
            if (temp->getGameObject()->getName() == name)
            {
                child = temp;
                break;
            }

            temp = temp->mNextSibling;
        }

        return child;
    }

    //--------------------------------------------------------------------------

    TResult TransformNode::cloneProperties(const Component * const src)
    {
        TResult ret = T3D_OK;

        do 
        {
            const TransformNode * const node = static_cast<const TransformNode* const>(src);
            if (node == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_ENGINE, "Invalid pointer !");
                ret = T3D_ERR_INVALID_POINTER;
                break;
            }

            // 克隆子结点属性
            TransformNode *child = mFirstChild;

            while (child != nullptr)
            {
                TransformNodePtr newChild = smart_pointer_cast<TransformNode>(child->clone());
                child->cloneProperties(newChild);
                addChild(newChild);
                child = child->mNextSibling;
            }
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    void TransformNode::onAttachParent(TransformNode *parent)
    {

    }

    //--------------------------------------------------------------------------

    void TransformNode::onDetachParent(TransformNode *parent)
    {

    }

    //--------------------------------------------------------------------------

    void TransformNode::onDestroy()
    {
        GameObject::ActiveSyncScope suppress;

        TransformNodePtr parent = getParent();
        if (parent != nullptr)
        {
            parent->removeChild(this);
        }
        
        Component::onDestroy();
    }

    //--------------------------------------------------------------------------

    void TransformNode::setupHierarchy()
    {
        GameObject::ActiveSyncScope suppress;

        size_t i = 0;
        size_t count = mChildrenUUID.size();
        TransformNode *prev = nullptr, *next = nullptr;
        
        for (auto itr = mChildrenUUID.begin(); itr != mChildrenUUID.end(); ++itr, ++i)
        {
            const UUID &uuid = *itr;
            T3D_ASSERT(uuid != UUID::INVALID);
            
            if (i == 0)
            {
                // 第一个
                const auto it = msComponents.find(uuid);
                if (it != msComponents.end())
                {
                    mFirstChild = mLastChild = it->second;
                    mFirstChild->mParent = this;
                    mFirstChild->mPrevSibling = nullptr;
                    mFirstChild->mNextSibling = nullptr;
                    prev = mFirstChild;
                    mChildrenCount++;
                }
            }
            else if (i == count - 1)
            {
                // 最后一个
                const auto it = msComponents.find(uuid);
                if (it != msComponents.end())
                {
                    mLastChild = it->second;
                    mLastChild->mParent = this;
                    mLastChild->mPrevSibling = prev;
                    mLastChild->mNextSibling = nullptr;
                    mChildrenCount++;
                }
            }
            else
            {
                const auto it = msComponents.find(uuid);
                if (it != msComponents.end())
                {
                    TransformNode *node = static_cast<TransformNode*>(it->second.get());
                    T3D_ASSERT(node->mPrevSibling == nullptr);
                    node->mPrevSibling = prev;
                    T3D_ASSERT(node->mNextSibling == nullptr);
                    prev->mNextSibling = node;
                    mChildrenCount++;
                }
            }
        }

        T3D_ASSERT(mChildrenCount == mChildrenUUID.size());
    }

    //--------------------------------------------------------------------------
#else
    //--------------------------------------------------------------------------

    TransformNode::TransformNode(const UUID& uuid)
        : Component(uuid)
    {
    }

    //--------------------------------------------------------------------------
    
    TransformNode::~TransformNode()
    {
        // removeAllChildren();
    }

    //--------------------------------------------------------------------------

    bool TransformNode::addChild(TransformNode *node)
    {
        const bool ok = TreeNode::addChild(node, [this](TransformNode *child)
            {
                mChildrenUUID.emplace_back(child->getUUID());
                child->onAttachParent(this);
            });

        if (ok && node != nullptr)
        {
            GameObject *go = node->getGameObject();
            if (go != nullptr)
            {
                go->syncHierarchyActiveState();
            }
        }

        return ok;
    }

    //--------------------------------------------------------------------------

    bool TransformNode::removeChild(TransformNode *node)
    {
        const bool ok = TreeNode::removeChild(node, [this](TransformNode *child)
            {
                child->onDetachParent(this);
                mChildrenUUID.remove(child->getUUID());
            });

        // TreeNode 在回调之后才把 mParent 置空，必须在返回后 sync
        if (ok && node != nullptr)
        {
            GameObject *go = node->getGameObject();
            if (go != nullptr)
            {
                go->syncHierarchyActiveState();
            }
        }

        return ok;
    }

    //--------------------------------------------------------------------------

    TransformNodePtr TransformNode::removeChild(const UUID &nodeID)
    {
        TransformNodePtr node = TreeNode::removeChild(nodeID, [this](TransformNode *n)
            {
                n->onDetachParent(this);
                mChildrenUUID.remove(n->getUUID());
            });

        if (node != nullptr)
        {
            GameObject *go = node->getGameObject();
            if (go != nullptr)
            {
                go->syncHierarchyActiveState();
            }
        }

        return node;
    }

    //--------------------------------------------------------------------------

    void TransformNode::removeAllChildren()
    {
        TList<TransformNode *> detached;
        TreeNode::removeAllChildren([this, &detached](TransformNode *node)
            {
                node->onDetachParent(this);
                detached.push_back(node);
            });
        mChildrenUUID.clear();

        for (TransformNode *node : detached)
        {
            GameObject *go = node->getGameObject();
            if (go != nullptr)
            {
                go->syncHierarchyActiveState();
            }
        }
    }

    //--------------------------------------------------------------------------

    TResult TransformNode::cloneProperties(const Component * const src)
    {
        TResult ret = T3D_OK;

        do 
        {
            const TransformNode * const node = static_cast<const TransformNode* const>(src);
            if (node == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_ENGINE, "Invalid pointer !");
                ret = T3D_ERR_INVALID_POINTER;
                break;
            }

            // TransformNode 基类无额外变换字段，子树由 GameObject::clone() 负责递归克隆，
            // 此处不遍历子节点、不调用 addChild，保证克隆后父节点指针为 nullptr
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    void TransformNode::onAttachParent(TransformNode *parent)
    {

    }

    //--------------------------------------------------------------------------

    void TransformNode::onDetachParent(TransformNode *parent)
    {

    }

    //--------------------------------------------------------------------------

    void TransformNode::onDestroy()
    {
        GameObject::ActiveSyncScope suppress;

        TransformNodePtr parent = getParent();
        if (parent != nullptr)
        {
            parent->removeChild(this);
        }

        removeAllChildren();
        
        Component::onDestroy();
    }

    //--------------------------------------------------------------------------

    void TransformNode::setupHierarchy()
    {
        GameObject::ActiveSyncScope suppress;

        for (auto itr = mChildrenUUID.begin(); itr != mChildrenUUID.end(); ++itr)
        {
            const UUID &uuid = *itr;
            T3D_ASSERT(uuid != UUID::INVALID);
            if (mChildrenMap.find(uuid) != mChildrenMap.end())
            {
                continue;
            }
            const auto it = msComponents.find(uuid);
            if (it != msComponents.end())
            {
                T3D_ASSERT(it->second.get()->get_type() != RTTRType::get<TransformNode*>());
                TransformNodePtr child = smart_pointer_cast<TransformNode>(it->second);
                if (child != nullptr)
                {
                    TreeNode::addChild(child, [this](TransformNode *node) { node->onAttachParent(this); });
                }
            }
        }
    }

#if defined(T3D_EDITOR)
    //--------------------------------------------------------------------------

    bool TransformNode::isAncestorOf(const TransformNode *target) const
    {
        const TransformNode *cursor = target;
        while (cursor != nullptr)
        {
            if (cursor == this)
            {
                return true;
            }
            cursor = cursor->getParent();
        }
        return false;
    }

    //--------------------------------------------------------------------------

    int32_t TransformNode::indexOfChild(const TransformNode *node) const
    {
        if (node == nullptr)
        {
            return -1;
        }

        int32_t idx = 0;
        for (const auto &child : mChildren)
        {
            if (child.get() == node)
            {
                return idx;
            }
            ++idx;
        }
        return -1;
    }

    //--------------------------------------------------------------------------

    TResult TransformNode::insertChildAt(TransformNode *node, size_t index)
    {
        if (node == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (node->getUUID() == UUID::INVALID)
        {
            return T3D_ERR_INVALID_ID;
        }

        if (node == this || node->isAncestorOf(this))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (node->getParent() != nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (index > mChildren.size())
        {
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (mChildrenMap.find(node->getKey()) != mChildrenMap.end())
        {
            return T3D_ERR_DUPLICATED_ITEM;
        }

        GameObject *myGO = getGameObject();
        GameObject *childGO = node->getGameObject();
        if (myGO != nullptr && childGO != nullptr
            && myGO->getScene() != nullptr && childGO->getScene() != nullptr
            && myGO->getScene() != childGO->getScene())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        // 尾插复用 addChild 语义
        if (index == mChildren.size())
        {
            return addChild(node) ? T3D_OK : T3D_ERR_FAIL;
        }

        TransformNode *prevNode = nullptr;
        if (index > 0)
        {
            auto prevIt = mChildren.begin();
            std::advance(prevIt, index - 1);
            prevNode = prevIt->get();
        }

        const bool ok = TreeNode::insertAfterChild(prevNode, node, [this, index](TransformNode *child)
        {
            auto uuidPos = mChildrenUUID.begin();
            const size_t clamped = (index <= mChildrenUUID.size()) ? index : mChildrenUUID.size();
            std::advance(uuidPos, clamped);
            mChildrenUUID.insert(uuidPos, child->getUUID());
            child->onAttachParent(this);
        });

        if (!ok)
        {
            return T3D_ERR_FAIL;
        }

        if (childGO != nullptr)
        {
            childGO->syncHierarchyActiveState();
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult TransformNode::reorderChild(TransformNode *node, size_t targetIndex)
    {
        if (node == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (node->getParent() != this)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (targetIndex >= mChildren.size())
        {
            return T3D_ERR_OUT_OF_BOUND;
        }

        const int32_t oldIdx = indexOfChild(node);
        if (oldIdx < 0)
        {
            return T3D_ERR_NOT_FOUND;
        }

        const size_t oldIndex = static_cast<size_t>(oldIdx);
        if (oldIndex == targetIndex)
        {
            return T3D_OK;
        }

        // 移动 mChildren 中对应项（不拆挂无关兄弟）
        auto srcChildIt = mChildren.begin();
        std::advance(srcChildIt, oldIndex);
        auto dstChildIt = mChildren.begin();
        std::advance(dstChildIt, (oldIndex < targetIndex) ? (targetIndex + 1) : targetIndex);
        mChildren.splice(dstChildIt, mChildren, srcChildIt);
        node->mSelfItr = srcChildIt;

        // 同步移动 mChildrenUUID 中的对应 Transform UUID
        auto srcUuidIt = std::find(mChildrenUUID.begin(), mChildrenUUID.end(), node->getUUID());
        if (srcUuidIt != mChildrenUUID.end())
        {
            const size_t uuidOldIdx = static_cast<size_t>(std::distance(mChildrenUUID.begin(), srcUuidIt));
            const size_t clampedTarget = (targetIndex < mChildrenUUID.size())
                ? targetIndex : (mChildrenUUID.size() - 1);
            if (uuidOldIdx != clampedTarget)
            {
                auto dstUuidIt = mChildrenUUID.begin();
                std::advance(dstUuidIt, (uuidOldIdx < clampedTarget) ? (clampedTarget + 1) : clampedTarget);
                mChildrenUUID.splice(dstUuidIt, mChildrenUUID, srcUuidIt);
            }
        }

        mIsDirty = true;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult TransformNode::reparentChild(TransformNode *node, TransformNode *newParent, size_t targetIndex,
        const Vector3 *newLocalPos, const Quaternion *newLocalRot, const Vector3 *newLocalScale)
    {
        if (node == nullptr || newParent == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (node == newParent || node->isAncestorOf(newParent))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TransformNodePtr holder(node);
        TransformNode *oldParent = node->getParent();

        Transform3D *xform3d = dynamic_cast<Transform3D*>(node);
        Vector3 oldPos {};
        Quaternion oldRot {};
        Vector3 oldScale {REAL_ONE, REAL_ONE, REAL_ONE};
        if (xform3d != nullptr)
        {
            oldPos = xform3d->getPosition();
            oldRot = xform3d->getOrientation();
            oldScale = xform3d->getScaling();
        }

        if (oldParent == newParent)
        {
            TResult ret = newParent->reorderChild(node, targetIndex);
            if (T3D_SUCCEEDED(ret) && xform3d != nullptr)
            {
                if (newLocalPos != nullptr) xform3d->setPosition(*newLocalPos);
                if (newLocalRot != nullptr) xform3d->setOrientation(*newLocalRot);
                if (newLocalScale != nullptr) xform3d->setScaling(*newLocalScale);
            }
            return ret;
        }

        // 跨父移动前预检目标位置、重复键和 Scene 归属
        if (targetIndex > newParent->getChildrenCount())
        {
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (newParent->getChild(node->getUUID()) != nullptr)
        {
            return T3D_ERR_DUPLICATED_ITEM;
        }

        GameObject *nodeGO = node->getGameObject();
        GameObject *parentGO = newParent->getGameObject();
        if (nodeGO != nullptr && parentGO != nullptr
            && nodeGO->getScene() != nullptr && parentGO->getScene() != nullptr
            && nodeGO->getScene() != parentGO->getScene())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        const int32_t oldIndex = (oldParent != nullptr) ? oldParent->indexOfChild(node) : -1;

        {
            GameObject::ActiveSyncScope suppress;

            if (oldParent != nullptr)
            {
                if (!oldParent->removeChild(node))
                {
                    return T3D_ERR_FAIL;
                }
            }

            TResult insertRet = newParent->insertChildAt(node, targetIndex);
            if (T3D_FAILED(insertRet))
            {
                // 失败恢复旧父级、旧下标和旧局部 TRS
                if (xform3d != nullptr)
                {
                    xform3d->setPosition(oldPos);
                    xform3d->setOrientation(oldRot);
                    xform3d->setScaling(oldScale);
                }

                if (oldParent != nullptr && oldIndex >= 0)
                {
                    TResult rollbackRet = oldParent->insertChildAt(node, static_cast<size_t>(oldIndex));
                    if (T3D_FAILED(rollbackRet))
                    {
                        return T3D_ERR_OBJ_RECOVERY_FAILED;
                    }
                }
                return insertRet;
            }

            if (xform3d != nullptr)
            {
                if (newLocalPos != nullptr) xform3d->setPosition(*newLocalPos);
                if (newLocalRot != nullptr) xform3d->setOrientation(*newLocalRot);
                if (newLocalScale != nullptr) xform3d->setScaling(*newLocalScale);
            }
        }

        // 层级稳定后统一同步一次激活状态
        if (nodeGO != nullptr)
        {
            nodeGO->syncHierarchyActiveState();
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult TransformNode::setupHierarchyChecked(const TArray<TransformNode*> &children)
    {
        // 全量预检：禁止空指针、无效 ID、基类 TransformNode、成环、重复挂载及批内重复
        TUnorderedMap<UUID, TransformNode*, UUIDHash, UUIDEqual> batchKeys;
        const RTTRType baseType = RTTRType::get<TransformNode>();

        for (TransformNode *child : children)
        {
            if (child == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            const UUID &uuid = child->getUUID();
            if (uuid == UUID::INVALID)
            {
                return T3D_ERR_INVALID_ID;
            }

            if (child->get_type() == baseType)
            {
                return T3D_ERR_INVALID_PARAM;
            }

            if (child == this || child->isAncestorOf(this))
            {
                return T3D_ERR_INVALID_PARAM;
            }

            if (child->getParent() != nullptr)
            {
                return T3D_ERR_INVALID_PARAM;
            }

            if (!batchKeys.emplace(uuid, child).second)
            {
                return T3D_ERR_DUPLICATED_ITEM;
            }

            if (mChildrenMap.find(uuid) != mChildrenMap.end())
            {
                return T3D_ERR_DUPLICATED_ITEM;
            }
        }

        GameObject::ActiveSyncScope suppress;
        const ChildrenUUID savedUUIDs = mChildrenUUID;
        TArray<TransformNode*> attached;
        attached.reserve(children.size());

        for (TransformNode *child : children)
        {
            const bool ok = TreeNode::addChild(child, [this](TransformNode *n)
            {
                n->onAttachParent(this);
            });
            if (!ok)
            {
                for (auto it = attached.rbegin(); it != attached.rend(); ++it)
                {
                    TreeNode::removeChild(*it, [this](TransformNode *n) { n->onDetachParent(this); });
                }
                mChildrenUUID = savedUUIDs;
                return T3D_ERR_FAIL;
            }
            attached.push_back(child);
        }

        // 按当前实际子节点链同步 mChildrenUUID，不重复追加
        mChildrenUUID.clear();
        for (const auto &c : mChildren)
        {
            mChildrenUUID.emplace_back(c->getUUID());
        }

        return T3D_OK;
    }
#endif
    
    //--------------------------------------------------------------------------

    String TransformNode::printHierarchy(bool outputLog, bool verbose)
    {
        String output;
        visitAll([&output, verbose](int32_t depth, const TransformNode *node)
        {
            String indent(depth * 2, ' ');
            GameObject *go = node->getGameObject();
            if (go == nullptr)
            {
                output += indent + "[NULL_GAMEOBJECT]\n";
                return;
            }

            output += indent + go->getName();

            if (verbose)
            {
                // 输出所有 Component 类型名称，并检测是否含 Bone
                bool hasBone = false;
                String compList = " [";
                bool first = true;
                auto comps = go->getComponents<Component>();
                for (const auto &comp : comps)
                {
                    if (!first) compList += ", ";
                    String typeName = comp->get_type().get_name().to_string();
                    compList += typeName;
                    if (typeName == "Bone") hasBone = true;
                    first = false;
                }
                compList += "]";
                output += compList;
                if (hasBone) output += " [BONE]";
            }

            output += "\n";
        });
        if (outputLog)
        {
            T3D_LOG_DEBUG(LOG_TAG_COMPONENT, "Hierarchy : \n%s", output.c_str());
        }
        return output;
    }
    
    //--------------------------------------------------------------------------
#endif
}


