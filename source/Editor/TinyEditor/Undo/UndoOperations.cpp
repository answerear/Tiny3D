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

#include "Undo/UndoOperations.h"
#include "Edit/EditorObjectAccess.h"

#include <algorithm>

namespace Tiny3D
{
    namespace Editor
    {
        namespace
        {
            //------------------------------------------------------------------
            // 事务内虚拟状态（供 Phase 2 预校验支持"先创建节点/组件，同事务后修改"）
            //------------------------------------------------------------------
            struct VirtualSceneState
            {
                TUnorderedMap<UUID, String, UUIDHash, UUIDEqual> createdNodes {};
                std::unordered_set<UUID, UUIDHash, UUIDEqual>    deletedNodes {};
                TUnorderedMap<UUID, std::pair<UUID, String>, UUIDHash, UUIDEqual> createdComps {}; // compId -> (ownerId, typeName)
                std::unordered_set<UUID, UUIDHash, UUIDEqual>    deletedComps {};

                bool isNodeAlive(Scene &scene, const UUID &nodeId) const
                {
                    if (nodeId == UUID::INVALID)
                    {
                        return false;
                    }
                    if (deletedNodes.find(nodeId) != deletedNodes.end())
                    {
                        return false;
                    }
                    if (createdNodes.find(nodeId) != createdNodes.end())
                    {
                        return true;
                    }
                    GameObject *obj = nullptr;
                    return T3D_SUCCEEDED(EditorObjectAccess::resolveGameObject(scene, nodeId, obj));
                }

                bool isCompAlive(Scene &scene, const UUID &ownerId, const UUID &compId,
                    String &outTypeName) const
                {
                    if (!isNodeAlive(scene, ownerId) || compId == UUID::INVALID)
                    {
                        return false;
                    }
                    if (deletedComps.find(compId) != deletedComps.end())
                    {
                        return false;
                    }
                    auto it = createdComps.find(compId);
                    if (it != createdComps.end())
                    {
                        if (it->second.first != ownerId)
                        {
                            return false;
                        }
                        outTypeName = it->second.second;
                        return true;
                    }
                    Component *comp = nullptr;
                    if (T3D_FAILED(EditorObjectAccess::resolveComponent(scene, ownerId, compId, comp)))
                    {
                        return false;
                    }
                    outTypeName = comp->get_type().get_name().to_string();
                    return true;
                }
            };

            //------------------------------------------------------------------
            // 单步已执行记录，仅存活于当前安全点执行栈上，绝不存入历史
            //------------------------------------------------------------------
            struct ExecutedStep
            {
                enum class Type : uint8_t
                {
                    kNone = 0,
                    kProperty,
                    kComponentSnapshot,
                    kComponentAdded,
                    kComponentRemoved,
                    kGraphCreated,
                    kGraphDeleted,
                    kReparented
                };

                Type   type {Type::kNone};
                size_t opIndex {0};

                // Property / ComponentSnapshot 补偿信息
                UUID        ownerId {UUID::INVALID};
                UUID        componentId {UUID::INVALID};
                String      targetTypeName {};
                String      propPath {};
                EncodedValue revertValue {};
                PropertyBag revertBag {};

                // Component 添加补偿信息
                ComponentPtr addedComp {nullptr};
                GameObject  *addedCompOwner {nullptr};

                // Component 删除补偿信息（不透明 Core 局部句柄）
                GameObject::RemovalHandle compRemovalHandle {};
                GameObject *removedCompOwner {nullptr};

                // Graph 创建补偿信息
                TArray<GameObjectPtr> createdNodeHolders {};
                TArray<GameObject *>  createdRawNodes {};
                TArray<std::pair<TransformNode *, TransformNode *>> insertedRootLinks {}; // (parent, child)

                // Graph 删除补偿信息（每根一个 SubtreeRemovalHandle，按摘除顺序存放）
                TArray<Scene::SubtreeRemovalHandle> subtreeRemovalHandles {};

                // Reparent 补偿信息
                HierarchyReparentOp reparentRevert {};
            };

            //------------------------------------------------------------------
            void addUniqueUUID(TArray<UUID> &arr, const UUID &id)
            {
                if (id == UUID::INVALID) return;
                for (const UUID &existing : arr)
                {
                    if (existing == id) return;
                }
                arr.push_back(id);
            }

            //------------------------------------------------------------------
            TResult bindRenderBoundOnOwner(GameObject &owner, Component *comp, const UUID &boundUUID)
            {
                if (boundUUID == UUID::INVALID || comp == nullptr)
                {
                    return T3D_OK;
                }
                Renderable *renderable = dynamic_cast<Renderable *>(comp);
                if (renderable == nullptr)
                {
                    return T3D_OK;
                }
                Component *boundComp = nullptr;
                if (T3D_SUCCEEDED(owner.resolveComponent(boundUUID, boundComp)) && boundComp != nullptr)
                {
                    if (Bound *bound = dynamic_cast<Bound *>(boundComp))
                    {
                        renderable->setRenderBound(bound);
                        return T3D_OK;
                    }
                }
                // 离图阶段 resolveComponent 可能尚未进入全局注册表，退回宿主组件表精确匹配 UUID
                const auto &comps = owner.getAllComponents();
                for (const auto &kv : comps)
                {
                    const auto &c = kv.second;
                    if (c != nullptr && c->getUUID() == boundUUID)
                    {
                        if (Bound *bound = dynamic_cast<Bound *>(c.get()))
                        {
                            renderable->setRenderBound(bound);
                            return T3D_OK;
                        }
                    }
                }
                return T3D_ERR_NOT_FOUND;
            }

            //------------------------------------------------------------------
            // 执行创建一整张 ObjectGraphSnapshot（供 Forward kCreate 与 Undo kDelete 共用）
            //------------------------------------------------------------------
            TResult executeCreateGraph(Scene &scene, const ObjectGraphSnapshot &snapshot,
                ExecutedStep &step,
                TUnorderedMap<UUID, GameObject *, UUIDHash, UUIDEqual> &pendingNodes,
                TUnorderedMap<UUID, Component *, UUIDHash, UUIDEqual> &pendingComps,
                UndoPostContext &postCtx, String &outDiagnostic)
            {
                if (snapshot.empty())
                {
                    outDiagnostic = "ObjectGraphSnapshot is empty";
                    return T3D_ERR_INVALID_PARAM;
                }

                TUnorderedMap<UUID, GameObject *, UUIDHash, UUIDEqual> createdMap;

                auto cleanupPartial = [&]()
                {
                    // 先把已挂到场景父节点的顶层根摘下
                    for (auto it = step.insertedRootLinks.rbegin(); it != step.insertedRootLinks.rend(); ++it)
                    {
                        if (it->first != nullptr && it->second != nullptr)
                        {
                            it->first->removeChild(it->second);
                        }
                    }
                    step.insertedRootLinks.clear();
                    if (!step.createdRawNodes.empty())
                    {
                        EditorObjectAccess::discardNodeAttachments(scene, step.createdRawNodes);
                    }
                    step.createdRawNodes.clear();
                    step.createdNodeHolders.clear();
                };

                // Pass A：创建所有离图节点、组件并应用纯值属性
                for (const NodeRecord &nodeRec : snapshot.nodes)
                {
                    if (EditorObjectAccess::isGameObjectWaitingDestroy(scene, nodeRec.nodeId))
                    {
                        cleanupPartial();
                        outDiagnostic = "Target GameObject UUID is still waiting destroy";
                        return T3D_ERR_OBJ_WAITING_DESTROY;
                    }

                    GameObjectPtr goPtr;
                    TResult ret = EditorObjectAccess::createDetachedNode(scene, nodeRec.name, nodeRec.nodeId, goPtr);
                    if (T3D_FAILED(ret) || goPtr == nullptr)
                    {
                        cleanupPartial();
                        outDiagnostic = "createDetachedNode failed";
                        return T3D_FAILED(ret) ? ret : T3D_ERR_FAIL;
                    }

                    goPtr->setActive(nodeRec.activeSelf);
                    goPtr->setCameraMask(nodeRec.cameraMask);

                    step.createdNodeHolders.push_back(goPtr);
                    step.createdRawNodes.push_back(goPtr.get());
                    createdMap.emplace(nodeRec.nodeId, goPtr.get());

                    for (const ComponentRecord &compRec : nodeRec.components)
                    {
                        if (EditorObjectAccess::isComponentWaitingDestroy(compRec.componentId))
                        {
                            cleanupPartial();
                            outDiagnostic = "Target Component UUID is still waiting destroy";
                            return T3D_ERR_OBJ_WAITING_DESTROY;
                        }

                        const RTTRType compType = RTTRType::get_by_name(compRec.typeName);
                        if (!compType.is_valid())
                        {
                            cleanupPartial();
                            outDiagnostic = "Component RTTR type not found: " + compRec.typeName;
                            return T3D_ERR_NOT_FOUND;
                        }

                        const GameObject::ComponentAttachSpec attachSpec = compRec.toAttachSpec();
                        ComponentPtr compPtr;
                        ret = EditorObjectAccess::createAndAttachComponentOnNode(*goPtr, compType,
                            compRec.componentId, &attachSpec, compPtr, true);
                        if (T3D_FAILED(ret) || compPtr == nullptr)
                        {
                            cleanupPartial();
                            outDiagnostic = "createAndAttachComponentOnNode failed for " + compRec.typeName;
                            return T3D_FAILED(ret) ? ret : T3D_ERR_FAIL;
                        }

                        RTTRObject rttrComp(compPtr.get());
                        ret = EditorObjectSnapshot::applyPropertyBag(rttrComp, compType, compRec.properties);
                        if (T3D_FAILED(ret))
                        {
                            cleanupPartial();
                            outDiagnostic = "applyPropertyBag failed for " + compRec.typeName;
                            return ret;
                        }

                        compPtr->setEnabled(compRec.enabled);
                    }
                }

                // Pass B：内部父子拓扑严格挂接 + RenderBound 绑定 + 外部资源/PrefabInstance 映射准备
                for (const NodeRecord &nodeRec : snapshot.nodes)
                {
                    GameObject *parentGO = createdMap[nodeRec.nodeId];
                    if (!nodeRec.childIds.empty())
                    {
                        TransformNode *parentTN = parentGO->getTransformNode();
                        if (parentTN == nullptr)
                        {
                            cleanupPartial();
                            outDiagnostic = "Missing TransformNode on created parent";
                            return T3D_ERR_INVALID_POINTER;
                        }

                        TArray<TransformNode *> childTNs;
                        childTNs.reserve(nodeRec.childIds.size());
                        for (const UUID &childId : nodeRec.childIds)
                        {
                            auto cit = createdMap.find(childId);
                            if (cit == createdMap.end() || cit->second->getTransformNode() == nullptr)
                            {
                                cleanupPartial();
                                outDiagnostic = "Missing child TransformNode in snapshot";
                                return T3D_ERR_NOT_FOUND;
                            }
                            childTNs.push_back(cit->second->getTransformNode());
                        }

                        TResult ret = EditorObjectAccess::setupHierarchyChecked(*parentTN, childTNs);
                        if (T3D_FAILED(ret))
                        {
                            cleanupPartial();
                            outDiagnostic = "setupHierarchyChecked failed";
                            return ret;
                        }
                    }
                }

                // 绑定 RenderBound 与准备组件运行时资源（Mesh / Skybox / PrefabInstance Map）
                for (const NodeRecord &nodeRec : snapshot.nodes)
                {
                    GameObject *go = createdMap[nodeRec.nodeId];
                    for (const ComponentRecord &compRec : nodeRec.components)
                    {
                        Component *targetComp = nullptr;
                        for (const auto &kv : go->getAllComponents())
                        {
                            const auto &c = kv.second;
                            if (c != nullptr && c->getUUID() == compRec.componentId)
                            {
                                targetComp = c.get();
                                break;
                            }
                        }
                        if (targetComp == nullptr)
                        {
                            cleanupPartial();
                            outDiagnostic = "Created component missing on node";
                            return T3D_ERR_NOT_FOUND;
                        }

                        if (compRec.renderBoundUUID != UUID::INVALID)
                        {
                            TResult ret = bindRenderBoundOnOwner(*go, targetComp, compRec.renderBoundUUID);
                            if (T3D_FAILED(ret))
                            {
                                cleanupPartial();
                                outDiagnostic = "Failed to bind RenderBound UUID";
                                return ret;
                            }
                        }

                        TResult ret = EditorObjectAccess::prepareComponentResources(targetComp);
                        if (T3D_FAILED(ret))
                        {
                            cleanupPartial();
                            outDiagnostic = "prepareComponentResources failed for " + compRec.typeName;
                            return ret;
                        }

                        if (dynamic_cast<PrefabInstance *>(targetComp) != nullptr)
                        {
                            postCtx.prefabDirty = true;
                        }
                    }
                }

                // Pass C：按 childIndex 升序将顶层根挂回各自的父节点，保证同父多根兄弟顺序精确还原
                TArray<GraphPlacement> orderedRoots = snapshot.roots;
                std::sort(orderedRoots.begin(), orderedRoots.end(),
                    [](const GraphPlacement &a, const GraphPlacement &b)
                    {
                        if (a.parentId == b.parentId)
                        {
                            return a.childIndex < b.childIndex;
                        }
                        return a.parentId.toString() < b.parentId.toString();
                    });

                for (const GraphPlacement &placement : orderedRoots)
                {
                    GameObject *parentGO = nullptr;
                    TResult ret = T3D_ERR_NOT_FOUND;
                    auto pendingParentIt = pendingNodes.find(placement.parentId);
                    if (pendingParentIt != pendingNodes.end() && pendingParentIt->second != nullptr)
                    {
                        parentGO = pendingParentIt->second;
                        ret = T3D_OK;
                    }
                    else
                    {
                        ret = EditorObjectAccess::resolveGameObject(scene, placement.parentId, parentGO);
                    }
                    if (T3D_FAILED(ret) || parentGO == nullptr || parentGO->getTransformNode() == nullptr)
                    {
                        cleanupPartial();
                        outDiagnostic = "Target parent not found for GraphPlacement";
                        return T3D_FAILED(ret) ? ret : T3D_ERR_NOT_FOUND;
                    }

                    auto rootIt = createdMap.find(placement.rootId);
                    if (rootIt == createdMap.end() || rootIt->second->getTransformNode() == nullptr)
                    {
                        cleanupPartial();
                        outDiagnostic = "Root TransformNode missing in created graph";
                        return T3D_ERR_NOT_FOUND;
                    }

                    TransformNode *parentTN = parentGO->getTransformNode();
                    TransformNode *rootTN = rootIt->second->getTransformNode();
                    const size_t clampedIndex = (placement.childIndex <= parentTN->getChildren().size())
                        ? placement.childIndex : parentTN->getChildren().size();
                    ret = EditorObjectAccess::insertChildAt(*parentTN, rootTN, clampedIndex);
                    if (T3D_FAILED(ret))
                    {
                        cleanupPartial();
                        outDiagnostic = "insertChildAt failed when attaching graph root";
                        return ret;
                    }

                    step.insertedRootLinks.emplace_back(parentTN, rootTN);
                    addUniqueUUID(postCtx.affectedObjects, placement.rootId);
                }

                // 登记同事务内尚未 finishAttachment 的节点与组件，供后续同事务 Op 解析
                for (const auto &kv : createdMap)
                {
                    if (kv.second != nullptr)
                    {
                        pendingNodes[kv.first] = kv.second;
                        for (const auto &ckv : kv.second->getAllComponents())
                        {
                            if (ckv.second != nullptr)
                            {
                                pendingComps[ckv.second->getUUID()] = ckv.second.get();
                            }
                        }
                    }
                }

                postCtx.hierarchyDirty = true;
                postCtx.inspectorDirty = true;
                return T3D_OK;
            }

            //------------------------------------------------------------------
            // 执行可撤回摘除一整张 ObjectGraphSnapshot（供 Forward kDelete 与 Undo kCreate 共用）
            //------------------------------------------------------------------
            TResult executeDeleteGraph(Scene &scene, const ObjectGraphSnapshot &snapshot,
                ExecutedStep &step, UndoPostContext &postCtx, String &outDiagnostic)
            {
                if (snapshot.roots.empty())
                {
                    outDiagnostic = "Delete snapshot has no roots";
                    return T3D_ERR_INVALID_PARAM;
                }

                // 按同父 childIndex 降序摘除，确保逆序恢复时按升序精准回到原位
                TArray<GraphPlacement> orderedRoots = snapshot.roots;
                std::sort(orderedRoots.begin(), orderedRoots.end(),
                    [](const GraphPlacement &a, const GraphPlacement &b)
                    {
                        if (a.parentId == b.parentId)
                        {
                            return a.childIndex > b.childIndex;
                        }
                        return a.parentId.toString() > b.parentId.toString();
                    });

                for (const GraphPlacement &placement : orderedRoots)
                {
                    if (EditorObjectAccess::isSceneRoot(scene, placement.rootId))
                    {
                        outDiagnostic = "Cannot delete scene root GameObject";
                        return T3D_ERR_INVALID_PARAM;
                    }

                    Scene::SubtreeRemovalHandle handle;
                    TResult ret = EditorObjectAccess::detachSubtree(scene, placement.rootId, handle);
                    if (T3D_FAILED(ret))
                    {
                        // 回滚本步已摘除的前置子树
                        for (auto it = step.subtreeRemovalHandles.rbegin();
                            it != step.subtreeRemovalHandles.rend(); ++it)
                        {
                            EditorObjectAccess::restoreDetachedSubtree(scene, *it);
                        }
                        step.subtreeRemovalHandles.clear();
                        outDiagnostic = "detachSubtree failed";
                        return ret;
                    }

                    step.subtreeRemovalHandles.push_back(std::move(handle));
                    addUniqueUUID(postCtx.removedObjects, placement.rootId);
                }

                postCtx.hierarchyDirty = true;
                postCtx.inspectorDirty = true;
                return T3D_OK;
            }
        } // anonymous namespace

        //----------------------------------------------------------------------
        // UndoOp & UndoRecord
        //----------------------------------------------------------------------

        size_t UndoOp::memoryFootprint() const
        {
            switch (kind)
            {
            case UndoOpKind::kProperty:           return sizeof(*this) + propertyOp.memoryFootprint();
            case UndoOpKind::kComponentSnapshot:  return sizeof(*this) + componentSnapshotOp.memoryFootprint();
            case UndoOpKind::kComponentLifecycle: return sizeof(*this) + componentLifecycleOp.memoryFootprint();
            case UndoOpKind::kGameObjectLifecycle:return sizeof(*this) + gameObjectLifecycleOp.memoryFootprint();
            case UndoOpKind::kHierarchyReparent:  return sizeof(*this) + reparentOp.memoryFootprint();
            default:                              return sizeof(*this);
            }
        }

        //----------------------------------------------------------------------

        void UndoRecord::recalculateMetadata()
        {
            needsFrameEnd = false;
            size_t total = sizeof(*this) + label.capacity() + mergeKey.capacity();
            total += selectionBefore.items.capacity() * sizeof(SelectionKey);
            total += selectionAfter.items.capacity() * sizeof(SelectionKey);
            for (const auto &op : ops)
            {
                if (op.isStructural())
                {
                    needsFrameEnd = true;
                }
                total += op.memoryFootprint();
            }
            memoryBytes = total;
        }

        //----------------------------------------------------------------------
        // UndoExecutor::prevalidate
        //----------------------------------------------------------------------

        TResult UndoExecutor::prevalidate(Scene &scene, const TArray<UndoOp> &ops,
            ReplayDirection direction, String &outDiagnostic)
        {
            outDiagnostic.clear();
            if (ops.empty())
            {
                outDiagnostic = "Operation list is empty";
                return T3D_ERR_INVALID_PARAM;
            }

            VirtualSceneState vstate;
            const bool isUndo = (direction == ReplayDirection::kUndo);

            const size_t count = ops.size();
            for (size_t stepIdx = 0; stepIdx < count; ++stepIdx)
            {
                const size_t idx = isUndo ? (count - 1 - stepIdx) : stepIdx;
                const UndoOp &op = ops[idx];

                switch (op.kind)
                {
                case UndoOpKind::kProperty:
                {
                    const PropertyOp &p = op.propertyOp;
                    const EncodedValue &valToApply = isUndo ? p.oldValue : p.newValue;
                    if (!vstate.isNodeAlive(scene, p.ownerId))
                    {
                        outDiagnostic = "PropertyOp target GameObject not found";
                        return T3D_ERR_NOT_FOUND;
                    }

                    RTTRType targetType = RTTRType::get_by_name(p.targetTypeName);
                    if (p.componentId != UUID::INVALID)
                    {
                        String actualType;
                        if (!vstate.isCompAlive(scene, p.ownerId, p.componentId, actualType))
                        {
                            outDiagnostic = "PropertyOp target Component not found";
                            return T3D_ERR_NOT_FOUND;
                        }
                        if (!targetType.is_valid())
                        {
                            targetType = RTTRType::get_by_name(actualType);
                        }
                    }
                    else if (!targetType.is_valid())
                    {
                        targetType = RTTRType::get<GameObject>();
                    }

                    if (!targetType.is_valid())
                    {
                        outDiagnostic = "PropertyOp target RTTR type invalid: " + p.targetTypeName;
                        return T3D_ERR_INVALID_PARAM;
                    }

                    const rttr::property prop = targetType.get_property(p.propPath);
                    if (!prop.is_valid() || prop.is_readonly())
                    {
                        outDiagnostic = "PropertyOp property missing or readonly: " + p.propPath;
                        return T3D_ERR_NOT_FOUND;
                    }

                    TResult ret = EditorObjectSnapshot::validateEncodedValueSchema(valToApply, prop.get_type());
                    if (T3D_FAILED(ret))
                    {
                        outDiagnostic = "PropertyOp value schema incompatible: " + p.propPath;
                        return ret;
                    }
                    break;
                }
                case UndoOpKind::kComponentSnapshot:
                {
                    const ComponentSnapshotOp &s = op.componentSnapshotOp;
                    const PropertyBag &bagToApply = isUndo ? s.oldBag : s.newBag;
                    String actualType;
                    if (!vstate.isCompAlive(scene, s.ownerId, s.componentId, actualType))
                    {
                        outDiagnostic = "ComponentSnapshotOp target Component not found";
                        return T3D_ERR_NOT_FOUND;
                    }

                    RTTRType targetType = RTTRType::get_by_name(s.targetTypeName);
                    if (!targetType.is_valid())
                    {
                        targetType = RTTRType::get_by_name(actualType);
                    }
                    if (!targetType.is_valid())
                    {
                        outDiagnostic = "ComponentSnapshotOp type invalid";
                        return T3D_ERR_INVALID_PARAM;
                    }

                    for (const auto &entry : bagToApply.entries)
                    {
                        const rttr::property prop = targetType.get_property(entry.path);
                        if (!prop.is_valid() || prop.is_readonly())
                        {
                            outDiagnostic = "ComponentSnapshotOp property missing: " + entry.path;
                            return T3D_ERR_NOT_FOUND;
                        }
                        TResult ret = EditorObjectSnapshot::validateEncodedValueSchema(entry.value, prop.get_type());
                        if (T3D_FAILED(ret))
                        {
                            outDiagnostic = "ComponentSnapshotOp schema mismatch: " + entry.path;
                            return ret;
                        }
                    }
                    break;
                }
                case UndoOpKind::kComponentLifecycle:
                {
                    const ComponentLifecycleOp &c = op.componentLifecycleOp;
                    const bool doAdd = isUndo
                        ? (c.action == ComponentLifecycleAction::kRemove)
                        : (c.action == ComponentLifecycleAction::kAdd);

                    if (!vstate.isNodeAlive(scene, c.record.ownerId))
                    {
                        outDiagnostic = "ComponentLifecycleOp owner GameObject not found";
                        return T3D_ERR_NOT_FOUND;
                    }

                    if (doAdd)
                    {
                        if (EditorObjectAccess::isComponentWaitingDestroy(c.record.componentId))
                        {
                            outDiagnostic = "Component UUID is waiting destroy";
                            return T3D_ERR_OBJ_WAITING_DESTROY;
                        }
                        const RTTRType compType = RTTRType::get_by_name(c.record.typeName);
                        if (!compType.is_valid())
                        {
                            outDiagnostic = "Component type missing: " + c.record.typeName;
                            return T3D_ERR_NOT_FOUND;
                        }
                        vstate.deletedComps.erase(c.record.componentId);
                        vstate.createdComps[c.record.componentId] = std::make_pair(c.record.ownerId, c.record.typeName);
                    }
                    else
                    {
                        String actualType;
                        if (!vstate.isCompAlive(scene, c.record.ownerId, c.record.componentId, actualType))
                        {
                            outDiagnostic = "ComponentLifecycleOp remove target not found";
                            return T3D_ERR_NOT_FOUND;
                        }
                        vstate.createdComps.erase(c.record.componentId);
                        vstate.deletedComps.insert(c.record.componentId);
                    }
                    break;
                }
                case UndoOpKind::kGameObjectLifecycle:
                {
                    const GameObjectLifecycleOp &g = op.gameObjectLifecycleOp;
                    const bool doCreate = isUndo
                        ? (g.action == GameObjectLifecycleAction::kDelete)
                        : (g.action == GameObjectLifecycleAction::kCreate);

                    if (g.snapshot.empty() || g.snapshot.roots.empty())
                    {
                        outDiagnostic = "GameObjectLifecycleOp snapshot is empty";
                        return T3D_ERR_INVALID_PARAM;
                    }

                    if (doCreate)
                    {
                        for (const auto &root : g.snapshot.roots)
                        {
                            if (!vstate.isNodeAlive(scene, root.parentId))
                            {
                                outDiagnostic = "GameObjectLifecycleOp parent not found";
                                return T3D_ERR_NOT_FOUND;
                            }
                        }
                        for (const auto &node : g.snapshot.nodes)
                        {
                            if (EditorObjectAccess::isGameObjectWaitingDestroy(scene, node.nodeId))
                            {
                                outDiagnostic = "GameObject UUID is waiting destroy";
                                return T3D_ERR_OBJ_WAITING_DESTROY;
                            }
                            vstate.deletedNodes.erase(node.nodeId);
                            vstate.createdNodes[node.nodeId] = node.name;
                            for (const auto &comp : node.components)
                            {
                                if (EditorObjectAccess::isComponentWaitingDestroy(comp.componentId))
                                {
                                    outDiagnostic = "Component UUID in graph is waiting destroy";
                                    return T3D_ERR_OBJ_WAITING_DESTROY;
                                }
                                if (!RTTRType::get_by_name(comp.typeName).is_valid())
                                {
                                    outDiagnostic = "Component type in graph invalid: " + comp.typeName;
                                    return T3D_ERR_NOT_FOUND;
                                }
                                vstate.deletedComps.erase(comp.componentId);
                                vstate.createdComps[comp.componentId] = std::make_pair(node.nodeId, comp.typeName);
                            }
                        }
                    }
                    else
                    {
                        for (const auto &root : g.snapshot.roots)
                        {
                            if (EditorObjectAccess::isSceneRoot(scene, root.rootId))
                            {
                                outDiagnostic = "Cannot delete scene root";
                                return T3D_ERR_INVALID_PARAM;
                            }
                            if (!vstate.isNodeAlive(scene, root.rootId))
                            {
                                outDiagnostic = "GameObjectLifecycleOp delete target not found";
                                return T3D_ERR_NOT_FOUND;
                            }
                        }
                        for (const auto &node : g.snapshot.nodes)
                        {
                            vstate.createdNodes.erase(node.nodeId);
                            vstate.deletedNodes.insert(node.nodeId);
                            for (const auto &comp : node.components)
                            {
                                vstate.createdComps.erase(comp.componentId);
                                vstate.deletedComps.insert(comp.componentId);
                            }
                        }
                    }
                    break;
                }
                case UndoOpKind::kHierarchyReparent:
                {
                    const HierarchyReparentOp &r = op.reparentOp;
                    const UUID targetParent = isUndo ? r.oldParentId : r.newParentId;
                    if (!vstate.isNodeAlive(scene, r.nodeId) || !vstate.isNodeAlive(scene, targetParent))
                    {
                        outDiagnostic = "HierarchyReparentOp node or parent not found";
                        return T3D_ERR_NOT_FOUND;
                    }
                    if (r.nodeId == targetParent || EditorObjectAccess::isSceneRoot(scene, r.nodeId))
                    {
                        outDiagnostic = "Invalid reparent target or scene root";
                        return T3D_ERR_INVALID_PARAM;
                    }
                    // 对已存在于场景中的真实节点提前检测循环祖先
                    GameObject *nodeGO = nullptr;
                    GameObject *parentGO = nullptr;
                    if (T3D_SUCCEEDED(EditorObjectAccess::resolveGameObject(scene, r.nodeId, nodeGO))
                        && T3D_SUCCEEDED(EditorObjectAccess::resolveGameObject(scene, targetParent, parentGO))
                        && nodeGO->getTransformNode() != nullptr && parentGO->getTransformNode() != nullptr)
                    {
                        if (nodeGO->getTransformNode()->isAncestorOf(parentGO->getTransformNode()))
                        {
                            outDiagnostic = "Cyclic reparent rejected";
                            return T3D_ERR_INVALID_PARAM;
                        }
                    }
                    break;
                }
                default:
                    outDiagnostic = "Unknown UndoOpKind";
                    return T3D_ERR_INVALID_PARAM;
                }
            }

            return T3D_OK;
        }

        //----------------------------------------------------------------------
        // UndoExecutor::executeOps（Phase 2~5 严格原子执行与逆序补偿）
        //----------------------------------------------------------------------

        TResult UndoExecutor::executeOps(Scene &scene, const TArray<UndoOp> &ops,
            ReplayDirection direction,
            UndoPostContext &outPostCtx,
            String &outDiagnostic,
            const UndoFaultInjection *fault)
        {
            outDiagnostic.clear();
            outPostCtx.isUndoOrRedo = (direction != ReplayDirection::kForwardCommit);

            // Phase 2：提交前统一预校验
            TResult ret = prevalidate(scene, ops, direction, outDiagnostic);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            const bool isUndo = (direction == ReplayDirection::kUndo);
            const bool isFirstForward = (direction == ReplayDirection::kForwardCommit);
            const size_t count = ops.size();

            TArray<ExecutedStep> executed;
            executed.reserve(count);

            // 记录同事务 Phase 3 刚创建、尚未在 Phase 5 统一 finishAttachment 的节点与组件
            TUnorderedMap<UUID, GameObject *, UUIDHash, UUIDEqual> pendingNodes;
            TUnorderedMap<UUID, Component *, UUIDHash, UUIDEqual> pendingComps;

            auto resolveNodeInTx = [&](const UUID &id, GameObject *&outGO) -> TResult
            {
                auto it = pendingNodes.find(id);
                if (it != pendingNodes.end() && it->second != nullptr)
                {
                    outGO = it->second;
                    return T3D_OK;
                }
                return EditorObjectAccess::resolveGameObject(scene, id, outGO);
            };

            auto resolveCompInTx = [&](const UUID &ownerId, const UUID &compId, Component *&outComp) -> TResult
            {
                auto it = pendingComps.find(compId);
                if (it != pendingComps.end() && it->second != nullptr
                    && it->second->getGameObject() != nullptr
                    && it->second->getGameObject()->getUUID() == ownerId)
                {
                    outComp = it->second;
                    return T3D_OK;
                }
                return EditorObjectAccess::resolveComponent(scene, ownerId, compId, outComp);
            };

            TResult execError = T3D_OK;

            // Phase 3：按顺序执行每个原子操作，并记录对应的逆向补偿凭据
            for (size_t stepIdx = 0; stepIdx < count; ++stepIdx)
            {
                const size_t idx = isUndo ? (count - 1 - stepIdx) : stepIdx;
                const UndoOp &op = ops[idx];

                // 故障注入点（执行阶段）
                if (fault != nullptr && fault->enabled && fault->failOnExecute
                    && fault->targetOpIndex == stepIdx)
                {
                    execError = T3D_FAILED(fault->injectedError) ? fault->injectedError : T3D_ERR_FAIL;
                    outDiagnostic = "Injected execution failure at op index";
                    break;
                }

                ExecutedStep step;
                step.opIndex = stepIdx;

                switch (op.kind)
                {
                case UndoOpKind::kProperty:
                {
                    const PropertyOp &p = op.propertyOp;
                    if (isFirstForward && p.alreadyAppliedInPreview)
                    {
                        // 连续预览阶段已经把最终值写进目标：记录补偿信息但不重复触发 setter
                        step.type = ExecutedStep::Type::kProperty;
                        step.ownerId = p.ownerId;
                        step.componentId = p.componentId;
                        step.targetTypeName = p.targetTypeName;
                        step.propPath = p.propPath;
                        step.revertValue = p.oldValue;
                        executed.push_back(std::move(step));
                        addUniqueUUID(outPostCtx.affectedObjects, p.ownerId);
                        outPostCtx.inspectorDirty = true;
                        if (p.componentId == UUID::INVALID && (p.propPath == "Name" || p.propPath == "Active"))
                        {
                            outPostCtx.hierarchyDirty = true;
                        }
                        break;
                    }

                    const EncodedValue &valToApply = isUndo ? p.oldValue : p.newValue;
                    const EncodedValue &valToRevert = isUndo ? p.newValue : p.oldValue;

                    if (p.componentId == UUID::INVALID)
                    {
                        GameObject *go = nullptr;
                        execError = resolveNodeInTx(p.ownerId, go);
                        if (T3D_FAILED(execError))
                        {
                            outDiagnostic = "resolveGameObject failed during PropertyOp";
                            break;
                        }
                        RTTRObject rttrObj(go);
                        execError = EditorObjectSnapshot::applyProperty(rttrObj, go->get_type(), p.propPath, valToApply);
                    }
                    else
                    {
                        Component *comp = nullptr;
                        execError = resolveCompInTx(p.ownerId, p.componentId, comp);
                        if (T3D_FAILED(execError))
                        {
                            outDiagnostic = "resolveComponent failed during PropertyOp";
                            break;
                        }
                        RTTRObject rttrObj(comp);
                        execError = EditorObjectSnapshot::applyProperty(rttrObj, comp->get_type(), p.propPath, valToApply);
                        if (T3D_SUCCEEDED(execError))
                        {
                            // 若修改了资源引用或映射字段，同步准备运行时资源（失败保留旧值）
                            if ((dynamic_cast<Geometry *>(comp) != nullptr && (p.propPath == "MeshUUID" || p.propPath == "SubMesh"))
                                || (dynamic_cast<Skybox *>(comp) != nullptr && p.propPath == "MaterialUUID")
                                || (dynamic_cast<PrefabInstance *>(comp) != nullptr
                                    && (p.propPath == "MappedTemplateUUIDs" || p.propPath == "MappedInstanceUUIDs")))
                            {
                                execError = EditorObjectAccess::prepareComponentResources(comp);
                                if (T3D_FAILED(execError))
                                {
                                    // 还原刚刚写入的字段
                                    EditorObjectSnapshot::applyProperty(rttrObj, comp->get_type(), p.propPath, valToRevert);
                                }
                            }
                        }
                    }

                    if (T3D_FAILED(execError))
                    {
                        outDiagnostic = "applyProperty failed for " + p.propPath;
                        break;
                    }

                    step.type = ExecutedStep::Type::kProperty;
                    step.ownerId = p.ownerId;
                    step.componentId = p.componentId;
                    step.targetTypeName = p.targetTypeName;
                    step.propPath = p.propPath;
                    step.revertValue = valToRevert;
                    executed.push_back(std::move(step));

                    addUniqueUUID(outPostCtx.affectedObjects, p.ownerId);
                    outPostCtx.inspectorDirty = true;
                    if (p.componentId == UUID::INVALID && (p.propPath == "Name" || p.propPath == "Active"))
                    {
                        outPostCtx.hierarchyDirty = true;
                    }
                    break;
                }
                case UndoOpKind::kComponentSnapshot:
                {
                    const ComponentSnapshotOp &s = op.componentSnapshotOp;
                    if (isFirstForward && s.alreadyAppliedInPreview)
                    {
                        step.type = ExecutedStep::Type::kComponentSnapshot;
                        step.ownerId = s.ownerId;
                        step.componentId = s.componentId;
                        step.targetTypeName = s.targetTypeName;
                        step.revertBag = s.oldBag;
                        executed.push_back(std::move(step));
                        addUniqueUUID(outPostCtx.affectedObjects, s.ownerId);
                        outPostCtx.inspectorDirty = true;
                        break;
                    }

                    const PropertyBag &bagToApply = isUndo ? s.oldBag : s.newBag;
                    const PropertyBag &bagToRevert = isUndo ? s.newBag : s.oldBag;

                    Component *comp = nullptr;
                    execError = resolveCompInTx(s.ownerId, s.componentId, comp);
                    if (T3D_FAILED(execError))
                    {
                        outDiagnostic = "resolveComponent failed during ComponentSnapshotOp";
                        break;
                    }

                    RTTRObject rttrObj(comp);
                    execError = EditorObjectSnapshot::applyPropertyBag(rttrObj, comp->get_type(), bagToApply);
                    if (T3D_SUCCEEDED(execError))
                    {
                        execError = EditorObjectAccess::prepareComponentResources(comp);
                    }
                    if (T3D_FAILED(execError))
                    {
                        // 尝试恢复当前组件原包
                        EditorObjectSnapshot::applyPropertyBag(rttrObj, comp->get_type(), bagToRevert);
                        EditorObjectAccess::prepareComponentResources(comp);
                        outDiagnostic = "applyPropertyBag failed in ComponentSnapshotOp";
                        break;
                    }

                    step.type = ExecutedStep::Type::kComponentSnapshot;
                    step.ownerId = s.ownerId;
                    step.componentId = s.componentId;
                    step.targetTypeName = s.targetTypeName;
                    step.revertBag = bagToRevert;
                    executed.push_back(std::move(step));

                    addUniqueUUID(outPostCtx.affectedObjects, s.ownerId);
                    outPostCtx.inspectorDirty = true;
                    break;
                }
                case UndoOpKind::kComponentLifecycle:
                {
                    const ComponentLifecycleOp &c = op.componentLifecycleOp;
                    const bool doAdd = isUndo
                        ? (c.action == ComponentLifecycleAction::kRemove)
                        : (c.action == ComponentLifecycleAction::kAdd);

                    if (doAdd)
                    {
                        GameObject *owner = nullptr;
                        execError = resolveNodeInTx(c.record.ownerId, owner);
                        if (T3D_FAILED(execError))
                        {
                            outDiagnostic = "resolveGameObject failed for ComponentLifecycle add";
                            break;
                        }

                        const RTTRType compType = RTTRType::get_by_name(c.record.typeName);
                        if (!compType.is_valid())
                        {
                            execError = T3D_ERR_NOT_FOUND;
                            outDiagnostic = "RTTR type missing for component add";
                            break;
                        }

                        const GameObject::ComponentAttachSpec attachSpec = c.record.toAttachSpec();
                        ComponentPtr compPtr;
                        execError = EditorObjectAccess::createAndAttachComponentOnNode(*owner, compType,
                            c.record.componentId, &attachSpec, compPtr, true);
                        if (T3D_FAILED(execError) || compPtr == nullptr)
                        {
                            outDiagnostic = "createAndAttachComponentOnNode failed";
                            break;
                        }

                        RTTRObject rttrComp(compPtr.get());
                        execError = EditorObjectSnapshot::applyPropertyBag(rttrComp, compType, c.record.properties);
                        if (T3D_SUCCEEDED(execError) && c.record.renderBoundUUID != UUID::INVALID)
                        {
                            execError = bindRenderBoundOnOwner(*owner, compPtr.get(), c.record.renderBoundUUID);
                        }
                        if (T3D_SUCCEEDED(execError))
                        {
                            compPtr->setEnabled(c.record.enabled);
                            execError = EditorObjectAccess::prepareComponentResources(compPtr.get());
                        }
                        if (T3D_FAILED(execError))
                        {
                            EditorObjectAccess::discardComponentAttachment(*owner, compPtr.get());
                            outDiagnostic = "Component add property/resource setup failed";
                            break;
                        }

                        step.type = ExecutedStep::Type::kComponentAdded;
                        step.ownerId = c.record.ownerId;
                        step.componentId = c.record.componentId;
                        step.addedComp = compPtr;
                        step.addedCompOwner = owner;
                        pendingComps[c.record.componentId] = compPtr.get();
                        executed.push_back(std::move(step));

                        addUniqueUUID(outPostCtx.affectedObjects, c.record.ownerId);
                        outPostCtx.inspectorDirty = true;
                        if (dynamic_cast<PrefabInstance *>(compPtr.get()) != nullptr)
                        {
                            outPostCtx.prefabDirty = true;
                        }
                    }
                    else
                    {
                        GameObject *owner = nullptr;
                        execError = resolveNodeInTx(c.record.ownerId, owner);
                        if (T3D_FAILED(execError) || owner == nullptr)
                        {
                            outDiagnostic = "resolveGameObject failed for ComponentLifecycle remove";
                            break;
                        }

                        const RTTRType expectedType = RTTRType::get_by_name(c.record.typeName);
                        execError = EditorObjectAccess::detachComponent(scene, c.record.ownerId,
                            c.record.componentId, step.compRemovalHandle,
                            expectedType.is_valid() ? &expectedType : nullptr);
                        if (T3D_FAILED(execError))
                        {
                            outDiagnostic = "detachComponent failed";
                            break;
                        }

                        step.type = ExecutedStep::Type::kComponentRemoved;
                        step.ownerId = c.record.ownerId;
                        step.componentId = c.record.componentId;
                        step.removedCompOwner = owner;
                        executed.push_back(std::move(step));

                        addUniqueUUID(outPostCtx.affectedObjects, c.record.ownerId);
                        outPostCtx.inspectorDirty = true;
                    }
                    break;
                }
                case UndoOpKind::kGameObjectLifecycle:
                {
                    const GameObjectLifecycleOp &g = op.gameObjectLifecycleOp;
                    const bool doCreate = isUndo
                        ? (g.action == GameObjectLifecycleAction::kDelete)
                        : (g.action == GameObjectLifecycleAction::kCreate);

                    if (doCreate)
                    {
                        execError = executeCreateGraph(scene, g.snapshot, step, pendingNodes, pendingComps, outPostCtx, outDiagnostic);
                        if (T3D_FAILED(execError))
                        {
                            break;
                        }
                        step.type = ExecutedStep::Type::kGraphCreated;
                        executed.push_back(std::move(step));
                    }
                    else
                    {
                        execError = executeDeleteGraph(scene, g.snapshot, step, outPostCtx, outDiagnostic);
                        if (T3D_FAILED(execError))
                        {
                            break;
                        }
                        step.type = ExecutedStep::Type::kGraphDeleted;
                        executed.push_back(std::move(step));
                    }
                    break;
                }
                case UndoOpKind::kHierarchyReparent:
                {
                    const HierarchyReparentOp &r = op.reparentOp;
                    const UUID targetParent = isUndo ? r.oldParentId : r.newParentId;
                    const size_t targetIndex = isUndo ? r.oldChildIndex : r.newChildIndex;
                    const Vector3 *posPtr = r.hasLocalTransform
                        ? (isUndo ? &r.oldLocalPos : &r.newLocalPos) : nullptr;
                    const Quaternion *rotPtr = r.hasLocalTransform
                        ? (isUndo ? &r.oldLocalRot : &r.newLocalRot) : nullptr;
                    const Vector3 *scalePtr = r.hasLocalTransform
                        ? (isUndo ? &r.oldLocalScale : &r.newLocalScale) : nullptr;

                    execError = EditorObjectAccess::reparentNode(scene, r.nodeId, targetParent,
                        targetIndex, posPtr, rotPtr, scalePtr);
                    if (T3D_FAILED(execError))
                    {
                        outDiagnostic = "reparentNode failed";
                        break;
                    }

                    step.type = ExecutedStep::Type::kReparented;
                    step.reparentRevert = r;
                    executed.push_back(std::move(step));

                    addUniqueUUID(outPostCtx.affectedObjects, r.nodeId);
                    outPostCtx.hierarchyDirty = true;
                    outPostCtx.inspectorDirty = true;
                    break;
                }
                default:
                    execError = T3D_ERR_INVALID_PARAM;
                    outDiagnostic = "Unsupported op kind";
                    break;
                }

                if (T3D_FAILED(execError))
                {
                    break;
                }
            }

            // Phase 4：任一步失败 -> 严格按已执行记录的逆序执行补偿，任何补偿失败即转不可恢复错误
            if (T3D_FAILED(execError))
            {
                bool compensationFailed = false;
                for (auto it = executed.rbegin(); it != executed.rend(); ++it)
                {
                    ExecutedStep &step = *it;

                    if (fault != nullptr && fault->enabled && fault->failOnCompensate
                        && fault->targetOpIndex == step.opIndex)
                    {
                        compensationFailed = true;
                        outDiagnostic += " | Injected compensation failure";
                        break;
                    }

                    TResult compRet = T3D_OK;
                    switch (step.type)
                    {
                    case ExecutedStep::Type::kProperty:
                    {
                        if (step.componentId == UUID::INVALID)
                        {
                            GameObject *go = nullptr;
                            compRet = resolveNodeInTx(step.ownerId, go);
                            if (T3D_SUCCEEDED(compRet))
                            {
                                RTTRObject rttrObj(go);
                                compRet = EditorObjectSnapshot::applyProperty(rttrObj, go->get_type(),
                                    step.propPath, step.revertValue);
                            }
                        }
                        else
                        {
                            Component *comp = nullptr;
                            compRet = resolveCompInTx(step.ownerId, step.componentId, comp);
                            if (T3D_SUCCEEDED(compRet))
                            {
                                RTTRObject rttrObj(comp);
                                compRet = EditorObjectSnapshot::applyProperty(rttrObj, comp->get_type(),
                                    step.propPath, step.revertValue);
                                if (T3D_SUCCEEDED(compRet))
                                {
                                    EditorObjectAccess::prepareComponentResources(comp);
                                }
                            }
                        }
                        break;
                    }
                    case ExecutedStep::Type::kComponentSnapshot:
                    {
                        Component *comp = nullptr;
                        compRet = resolveCompInTx(step.ownerId, step.componentId, comp);
                        if (T3D_SUCCEEDED(compRet))
                        {
                            RTTRObject rttrObj(comp);
                            compRet = EditorObjectSnapshot::applyPropertyBag(rttrObj, comp->get_type(), step.revertBag);
                            if (T3D_SUCCEEDED(compRet))
                            {
                                EditorObjectAccess::prepareComponentResources(comp);
                            }
                        }
                        break;
                    }
                    case ExecutedStep::Type::kComponentAdded:
                    {
                        if (step.addedCompOwner != nullptr && step.addedComp != nullptr)
                        {
                            compRet = EditorObjectAccess::discardComponentAttachment(
                                *step.addedCompOwner, step.addedComp.get());
                        }
                        break;
                    }
                    case ExecutedStep::Type::kComponentRemoved:
                    {
                        compRet = EditorObjectAccess::restoreDetachedComponent(
                            scene, step.ownerId, step.compRemovalHandle);
                        break;
                    }
                    case ExecutedStep::Type::kGraphCreated:
                    {
                        for (auto linkIt = step.insertedRootLinks.rbegin();
                            linkIt != step.insertedRootLinks.rend(); ++linkIt)
                        {
                            if (linkIt->first != nullptr && linkIt->second != nullptr)
                            {
                                linkIt->first->removeChild(linkIt->second);
                            }
                        }
                        compRet = EditorObjectAccess::discardNodeAttachments(scene, step.createdRawNodes);
                        break;
                    }
                    case ExecutedStep::Type::kGraphDeleted:
                    {
                        for (auto hIt = step.subtreeRemovalHandles.rbegin();
                            hIt != step.subtreeRemovalHandles.rend(); ++hIt)
                        {
                            TResult r = EditorObjectAccess::restoreDetachedSubtree(scene, *hIt);
                            if (T3D_FAILED(r))
                            {
                                compRet = r;
                            }
                        }
                        break;
                    }
                    case ExecutedStep::Type::kReparented:
                    {
                        const HierarchyReparentOp &r = step.reparentRevert;
                        const UUID revertParent = isUndo ? r.newParentId : r.oldParentId;
                        const size_t revertIndex = isUndo ? r.newChildIndex : r.oldChildIndex;
                        const Vector3 *posPtr = r.hasLocalTransform
                            ? (isUndo ? &r.newLocalPos : &r.oldLocalPos) : nullptr;
                        const Quaternion *rotPtr = r.hasLocalTransform
                            ? (isUndo ? &r.newLocalRot : &r.oldLocalRot) : nullptr;
                        const Vector3 *scalePtr = r.hasLocalTransform
                            ? (isUndo ? &r.newLocalScale : &r.oldLocalScale) : nullptr;
                        compRet = EditorObjectAccess::reparentNode(scene, r.nodeId, revertParent,
                            revertIndex, posPtr, rotPtr, scalePtr);
                        break;
                    }
                    default:
                        break;
                    }

                    if (T3D_FAILED(compRet))
                    {
                        compensationFailed = true;
                        outDiagnostic += " | Compensation step failed";
                        break;
                    }
                }

                return compensationFailed ? T3D_ERR_OBJ_RECOVERY_FAILED : execError;
            }

            // Phase 5：全部操作成功后，统一完成延迟挂载与确认摘除句柄
            // 注意顺序：先完成新建挂载与组件摘除确认，最后确认子树摘除（避免同事务先摘组件再摘其宿主子树时宿主失效）
            bool needsCameraRebind = false;
            for (ExecutedStep &step : executed)
            {
                if (step.type == ExecutedStep::Type::kGraphCreated)
                {
                    bool stepCamRebind = false;
                    TResult finRet = EditorObjectAccess::finishNodeAttachments(
                        scene, step.createdRawNodes, &stepCamRebind);
                    if (T3D_FAILED(finRet))
                    {
                        outDiagnostic = "finishNodeAttachments failed during commit phase";
                        return T3D_ERR_OBJ_RECOVERY_FAILED;
                    }
                    needsCameraRebind = needsCameraRebind || stepCamRebind;
                }
                else if (step.type == ExecutedStep::Type::kComponentAdded && step.addedCompOwner != nullptr)
                {
                    bool stepCamRebind = false;
                    TResult finRet = EditorObjectAccess::finishComponentAttachment(
                        scene, *step.addedCompOwner, &stepCamRebind);
                    if (T3D_FAILED(finRet))
                    {
                        outDiagnostic = "finishComponentAttachment failed during commit phase";
                        return T3D_ERR_OBJ_RECOVERY_FAILED;
                    }
                    needsCameraRebind = needsCameraRebind || stepCamRebind;
                }
                else if (step.type == ExecutedStep::Type::kComponentRemoved)
                {
                    TResult finRet = (step.removedCompOwner != nullptr)
                        ? EditorObjectAccess::finalizeComponentRemovalOnNode(*step.removedCompOwner, step.compRemovalHandle)
                        : EditorObjectAccess::finalizeComponentRemoval(scene, step.ownerId, step.compRemovalHandle);
                    if (T3D_FAILED(finRet))
                    {
                        outDiagnostic = "finalizeComponentRemoval failed during commit phase";
                        return T3D_ERR_OBJ_RECOVERY_FAILED;
                    }
                }
            }

            for (ExecutedStep &step : executed)
            {
                if (step.type == ExecutedStep::Type::kGraphDeleted)
                {
                    for (auto &handle : step.subtreeRemovalHandles)
                    {
                        TResult finRet = EditorObjectAccess::finalizeSubtreeRemoval(scene, handle);
                        if (T3D_FAILED(finRet))
                        {
                            outDiagnostic = "finalizeSubtreeRemoval failed during commit phase";
                            return T3D_ERR_OBJ_RECOVERY_FAILED;
                        }
                    }
                }
            }

            outPostCtx.needsCameraRebind = needsCameraRebind;
            return T3D_OK;
        }

        //----------------------------------------------------------------------
        // UndoExecutor::validateRecordSchema（热重载后逐项校验历史兼容性）
        //----------------------------------------------------------------------

        TResult UndoExecutor::validateRecordSchema(const UndoRecord &record, String &outDiagnostic)
        {
            outDiagnostic.clear();

            auto validateBag = [&](const RTTRType &type, const PropertyBag &bag) -> TResult
            {
                for (const auto &entry : bag.entries)
                {
                    const rttr::property prop = type.get_property(entry.path);
                    if (!prop.is_valid() || prop.is_readonly())
                    {
                        outDiagnostic = "Property missing or readonly after reload: "
                            + type.get_name().to_string() + "::" + entry.path;
                        return T3D_ERR_NOT_FOUND;
                    }
                    TResult ret = EditorObjectSnapshot::validateEncodedValueSchema(entry.value, prop.get_type());
                    if (T3D_FAILED(ret))
                    {
                        outDiagnostic = "Property value type mismatch after reload: "
                            + type.get_name().to_string() + "::" + entry.path;
                        return ret;
                    }
                }
                return T3D_OK;
            };

            for (const UndoOp &op : record.ops)
            {
                switch (op.kind)
                {
                case UndoOpKind::kProperty:
                {
                    const PropertyOp &p = op.propertyOp;
                    const RTTRType t = RTTRType::get_by_name(p.targetTypeName);
                    if (!t.is_valid())
                    {
                        outDiagnostic = "Target type missing after reload: " + p.targetTypeName;
                        return T3D_ERR_NOT_FOUND;
                    }
                    const rttr::property prop = t.get_property(p.propPath);
                    if (!prop.is_valid() || prop.is_readonly())
                    {
                        outDiagnostic = "Property missing after reload: " + p.targetTypeName + "::" + p.propPath;
                        return T3D_ERR_NOT_FOUND;
                    }
                    TResult r1 = EditorObjectSnapshot::validateEncodedValueSchema(p.oldValue, prop.get_type());
                    TResult r2 = EditorObjectSnapshot::validateEncodedValueSchema(p.newValue, prop.get_type());
                    if (T3D_FAILED(r1) || T3D_FAILED(r2))
                    {
                        outDiagnostic = "EncodedValue incompatible after reload: " + p.propPath;
                        return T3D_ERR_INVALID_PARAM;
                    }
                    break;
                }
                case UndoOpKind::kComponentSnapshot:
                {
                    const ComponentSnapshotOp &s = op.componentSnapshotOp;
                    const RTTRType t = RTTRType::get_by_name(s.targetTypeName);
                    if (!t.is_valid())
                    {
                        outDiagnostic = "Component type missing after reload: " + s.targetTypeName;
                        return T3D_ERR_NOT_FOUND;
                    }
                    TResult r1 = validateBag(t, s.oldBag);
                    if (T3D_FAILED(r1)) return r1;
                    TResult r2 = validateBag(t, s.newBag);
                    if (T3D_FAILED(r2)) return r2;
                    break;
                }
                case UndoOpKind::kComponentLifecycle:
                {
                    const ComponentRecord &rec = op.componentLifecycleOp.record;
                    const RTTRType t = RTTRType::get_by_name(rec.typeName);
                    if (!t.is_valid())
                    {
                        outDiagnostic = "Component lifecycle type missing after reload: " + rec.typeName;
                        return T3D_ERR_NOT_FOUND;
                    }
                    TResult r = validateBag(t, rec.properties);
                    if (T3D_FAILED(r)) return r;
                    break;
                }
                case UndoOpKind::kGameObjectLifecycle:
                {
                    for (const NodeRecord &node : op.gameObjectLifecycleOp.snapshot.nodes)
                    {
                        for (const ComponentRecord &rec : node.components)
                        {
                            const RTTRType t = RTTRType::get_by_name(rec.typeName);
                            if (!t.is_valid())
                            {
                                outDiagnostic = "Graph component type missing after reload: " + rec.typeName;
                                return T3D_ERR_NOT_FOUND;
                            }
                            TResult r = validateBag(t, rec.properties);
                            if (T3D_FAILED(r)) return r;
                        }
                    }
                    break;
                }
                case UndoOpKind::kHierarchyReparent:
                    break;
                default:
                    outDiagnostic = "Invalid op kind";
                    return T3D_ERR_INVALID_PARAM;
                }
            }

            return T3D_OK;
        }
    }
}
