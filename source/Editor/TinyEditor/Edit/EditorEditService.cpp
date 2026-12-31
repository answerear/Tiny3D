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

#include "Edit/EditorEditService.h"
#include "Edit/EditorObjectAccess.h"
#include "Edit/EditorObjectSnapshot.h"
#include "Documents/EditorDocumentManager.h"
#include "Tasks/EditorTaskManager.h"

namespace Tiny3D
{
    namespace Editor
    {
        namespace
        {
            TResult buildDefaultNodeSnapshot(Scene &scene, const String &name,
                const UUID &parentId, size_t childIndex, CreateNodeKind kind,
                ObjectGraphSnapshot &outSnap, UUID &outRootId)
            {
                outSnap.clear();
                outRootId = UUID::generate();

                NodeRecord node;
                node.nodeId = outRootId;
                node.name = name;
                node.activeSelf = true;
                node.cameraMask = 0;
                node.parentId = parentId;
                node.childIndex = childIndex;

                // 每个新建场景节点默认具备 TransformNode 与 Transform3D
                auto appendDefaultComp = [&](const RTTRType &compType, size_t compIdx) -> TResult
                {
                    if (!compType.is_valid())
                    {
                        return T3D_ERR_NOT_FOUND;
                    }
                    // 利用场景根节点离图构造默认值（绝不进入全局 Component 注册表）
                    GameObject *root = scene.getRootGameObject();
                    if (root == nullptr)
                    {
                        return T3D_ERR_INVALID_POINTER;
                    }
                    ComponentRecord rec;
                    rec.ownerId = outRootId;
                    rec.componentId = UUID::generate();
                    rec.typeName = compType.get_name().to_string();
                    rec.componentIndex = compIdx;
                    rec.hasSlotHint = false;
                    rec.enabled = true;
                    TResult ret = EditorObjectSnapshot::captureComponentDefault(*root, compType,
                        PropertyScope::kAllSerialized, rec.properties);
                    if (T3D_FAILED(ret))
                    {
                        return ret;
                    }
                    node.components.push_back(std::move(rec));
                    return T3D_OK;
                };

                TResult ret = appendDefaultComp(RTTRType::get<Transform3D>(), 0);
                if (T3D_FAILED(ret)) return ret;

                if (kind == CreateNodeKind::kCamera)
                {
                    ret = appendDefaultComp(RTTRType::get<Camera>(), 1);
                    if (T3D_FAILED(ret)) return ret;
                }
                else if (kind == CreateNodeKind::kLight)
                {
                    ret = appendDefaultComp(RTTRType::get<Light>(), 1);
                    if (T3D_FAILED(ret)) return ret;
                }
                else if (kind == CreateNodeKind::kGeometry)
                {
                    ret = appendDefaultComp(RTTRType::get<Geometry>(), 1);
                    if (T3D_FAILED(ret)) return ret;
                }

                GraphPlacement placement;
                placement.rootId = outRootId;
                placement.parentId = parentId;
                placement.childIndex = childIndex;

                outSnap.roots.push_back(placement);
                outSnap.nodes.push_back(std::move(node));
                return T3D_OK;
            }
        } // anonymous namespace

        //----------------------------------------------------------------------
        // 1. 普通属性编辑
        //----------------------------------------------------------------------

        TResult EditorEditService::setProperty(const EditorPropertyHandle &handle,
            const RTTRVariant &newValue, const String &label, const String &mergeKey)
        {
            if (!handle.isValid() || !newValue.is_valid())
            {
                return T3D_ERR_INVALID_PARAM;
            }

            const DocumentKey docKey = handle.getDocumentKey();
            if (EditorDocumentManager::getInstancePtr() == nullptr || !DOCUMENT_MGR.isEditable(docKey))
            {
                return T3D_ERR_FAIL;
            }

            Scene *scene = DOCUMENT_MGR.getScene(docKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            const RTTRType targetType = handle.resolveTargetType();
            const rttr::property prop = handle.resolveProperty();
            if (!targetType.is_valid() || !prop.is_valid() || prop.is_readonly())
            {
                return T3D_ERR_NOT_FOUND;
            }

            EncodedValue encodedNew;
            TResult ret = EditorObjectSnapshot::encodeVariant(newValue, handle.getRefSemantics(), encodedNew);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            // 校验目标值确实能解码回声明属性类型
            ret = EditorObjectSnapshot::validateEncodedValueSchema(encodedNew, prop.get_type());
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            const String opLabel = label.empty()
                ? ("Edit " + handle.getPropertyPath()) : label;
            const String effectiveMerge = mergeKey.empty()
                ? handle.makeSessionKey() : mergeKey;

            ScopedUndoTransaction scope(docKey, opLabel, effectiveMerge);

            bool anyChanged = false;
            for (const PropertyTargetKey &target : handle.getTargets())
            {
                RTTRVariant oldVar;
                if (target.componentId == UUID::INVALID)
                {
                    GameObject *go = nullptr;
                    ret = EditorObjectAccess::resolveGameObject(*scene, target.ownerId, go);
                    if (T3D_FAILED(ret))
                    {
                        scope.markFailed(ret, "Target GameObject not found");
                        return ret;
                    }
                    RTTRObject obj(go);
                    oldVar = prop.get_value(obj);
                }
                else
                {
                    Component *comp = nullptr;
                    ret = EditorObjectAccess::resolveComponent(*scene, target.ownerId, target.componentId, comp);
                    if (T3D_FAILED(ret))
                    {
                        scope.markFailed(ret, "Target Component not found");
                        return ret;
                    }
                    RTTRObject obj(comp);
                    oldVar = prop.get_value(obj);
                }

                EncodedValue encodedOld;
                ret = EditorObjectSnapshot::encodeVariant(oldVar, handle.getRefSemantics(), encodedOld);
                if (T3D_FAILED(ret))
                {
                    scope.markFailed(ret, "Failed to encode old property value");
                    return ret;
                }

                if (encodedOld == encodedNew)
                {
                    continue;
                }

                PropertyOp op;
                op.ownerId = target.ownerId;
                op.componentId = target.componentId;
                op.targetTypeName = handle.getTargetTypeName();
                op.propPath = handle.getPropertyPath();
                op.oldValue = std::move(encodedOld);
                op.newValue = encodedNew;
                op.alreadyAppliedInPreview = false;

                ret = scope.addOp(UndoOp::makeProperty(std::move(op)));
                if (T3D_FAILED(ret))
                {
                    scope.markFailed(ret);
                    return ret;
                }
                anyChanged = true;
            }

            if (!anyChanged)
            {
                // 无实质变更时不生成垃圾历史
                return scope.commit();
            }

            return scope.commit();
        }

        //----------------------------------------------------------------------

        TResult EditorEditService::setGameObjectsActive(const DocumentKey &docKey,
            const TArray<UUID> &ownerIds, bool active, const String &label)
        {
            if (!docKey.isValid() || ownerIds.empty())
            {
                return T3D_ERR_INVALID_PARAM;
            }
            TArray<PropertyTargetKey> targets;
            targets.reserve(ownerIds.size());
            for (const UUID &id : ownerIds)
            {
                if (id != UUID::INVALID)
                {
                    targets.push_back(PropertyTargetKey{id, UUID::INVALID});
                }
            }
            EditorPropertyHandle h = EditorPropertyHandle::forMultiple(
                docKey, targets, RTTRType::get<GameObject>().get_name().to_string(), "Active");
            // 开关切换属于离散语义操作，不合并
            return setProperty(h, RTTRVariant(active), label, "");
        }

        //----------------------------------------------------------------------

        TResult EditorEditService::setComponentEnabled(const DocumentKey &docKey,
            const UUID &ownerId, const UUID &componentId, bool enabled, const String &label)
        {
            if (!docKey.isValid() || ownerId == UUID::INVALID || componentId == UUID::INVALID)
            {
                return T3D_ERR_INVALID_PARAM;
            }
            if (EditorDocumentManager::getInstancePtr() == nullptr)
            {
                return T3D_ERR_FAIL;
            }
            Scene *scene = DOCUMENT_MGR.getScene(docKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }
            Component *comp = nullptr;
            TResult ret = EditorObjectAccess::resolveComponent(*scene, ownerId, componentId, comp);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
            EditorPropertyHandle h = EditorPropertyHandle::forComponent(
                docKey, ownerId, componentId, comp->get_type().get_name().to_string(), "Enabled");
            return setProperty(h, RTTRVariant(enabled), label, "");
        }

        //----------------------------------------------------------------------

        TResult EditorEditService::renameGameObject(const DocumentKey &docKey,
            const UUID &ownerId, const String &newName, const String &label)
        {
            EditorPropertyHandle h = EditorPropertyHandle::forGameObject(docKey, ownerId, "Name");
            return setProperty(h, RTTRVariant(newName), label, h.makeSessionKey());
        }

        //----------------------------------------------------------------------
        // 2. 连续编辑会话
        //----------------------------------------------------------------------

        TResult EditorEditService::beginContinuousPropertyEdit(
            const EditorPropertyHandle &handle, const String &label)
        {
            if (!handle.isValid())
            {
                return T3D_ERR_INVALID_PARAM;
            }

            const DocumentKey docKey = handle.getDocumentKey();
            if (EditorDocumentManager::getInstancePtr() == nullptr || !DOCUMENT_MGR.isEditable(docKey))
            {
                return T3D_ERR_FAIL;
            }

            const String key = handle.makeSessionKey();
            if (mPropertySessions.find(key) != mPropertySessions.end())
            {
                // 同一控件会话已在活跃中，幂等保持初始快照
                return T3D_OK;
            }

            Scene *scene = DOCUMENT_MGR.getScene(docKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            const rttr::property prop = handle.resolveProperty();
            if (!prop.is_valid() || prop.is_readonly())
            {
                return T3D_ERR_NOT_FOUND;
            }

            ContinuousPropertySession session;
            session.sessionKey = key;
            session.docKey = docKey;
            session.label = label.empty() ? ("Edit " + handle.getPropertyPath()) : label;
            session.targetTypeName = handle.getTargetTypeName();
            session.propPath = handle.getPropertyPath();
            session.refSemantics = handle.getRefSemantics();
            session.targets = handle.getTargets();
            if (SelectionManager::getInstancePtr() != nullptr)
            {
                session.selectionBefore = SELECTION_MGR.captureSnapshot();
            }

            for (const PropertyTargetKey &target : session.targets)
            {
                RTTRVariant initVar;
                if (target.componentId == UUID::INVALID)
                {
                    GameObject *go = nullptr;
                    TResult ret = EditorObjectAccess::resolveGameObject(*scene, target.ownerId, go);
                    if (T3D_FAILED(ret)) return ret;
                    RTTRObject obj(go);
                    initVar = prop.get_value(obj);
                }
                else
                {
                    Component *comp = nullptr;
                    TResult ret = EditorObjectAccess::resolveComponent(*scene, target.ownerId, target.componentId, comp);
                    if (T3D_FAILED(ret)) return ret;
                    RTTRObject obj(comp);
                    initVar = prop.get_value(obj);
                }

                EncodedValue enc;
                TResult ret = EditorObjectSnapshot::encodeVariant(initVar, session.refSemantics, enc);
                if (T3D_FAILED(ret)) return ret;
                session.initialValues.push_back(enc);
                session.lastPreviewValues.push_back(enc);
            }

            mPropertySessions.emplace(key, std::move(session));
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorEditService::updateContinuousPropertyEdit(
            const EditorPropertyHandle &handle, const RTTRVariant &previewValue)
        {
            if (!handle.isValid() || !previewValue.is_valid())
            {
                return T3D_ERR_INVALID_PARAM;
            }

            const String key = handle.makeSessionKey();
            auto it = mPropertySessions.find(key);
            if (it == mPropertySessions.end())
            {
                // 若调用方未显式 begin，自动以当前状态开启会话
                TResult begRet = beginContinuousPropertyEdit(handle);
                if (T3D_FAILED(begRet)) return begRet;
                it = mPropertySessions.find(key);
                if (it == mPropertySessions.end()) return T3D_ERR_FAIL;
            }

            ContinuousPropertySession &session = it->second;
            if (!DOCUMENT_MGR.isEditable(session.docKey))
            {
                restorePropertySessionToInitial(session);
                mPropertySessions.erase(it);
                return T3D_ERR_FAIL;
            }

            Scene *scene = DOCUMENT_MGR.getScene(session.docKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            EncodedValue encodedPreview;
            TResult ret = EditorObjectSnapshot::encodeVariant(previewValue, session.refSemantics, encodedPreview);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            const RTTRType targetType = RTTRType::get_by_name(session.targetTypeName);
            if (!targetType.is_valid())
            {
                return T3D_ERR_NOT_FOUND;
            }

            // 预览写入全部目标：任何目标失败立即回滚本轮已写目标到会话初始值
            for (size_t i = 0; i < session.targets.size(); ++i)
            {
                const PropertyTargetKey &target = session.targets[i];
                if (target.componentId == UUID::INVALID)
                {
                    GameObject *go = nullptr;
                    ret = EditorObjectAccess::resolveGameObject(*scene, target.ownerId, go);
                    if (T3D_SUCCEEDED(ret))
                    {
                        RTTRObject obj(go);
                        ret = EditorObjectSnapshot::applyProperty(obj, targetType, session.propPath, encodedPreview);
                    }
                }
                else
                {
                    Component *comp = nullptr;
                    ret = EditorObjectAccess::resolveComponent(*scene, target.ownerId, target.componentId, comp);
                    if (T3D_SUCCEEDED(ret))
                    {
                        RTTRObject obj(comp);
                        ret = EditorObjectSnapshot::applyProperty(obj, targetType, session.propPath, encodedPreview);
                    }
                }

                if (T3D_FAILED(ret))
                {
                    restorePropertySessionToInitial(session);
                    return ret;
                }

                session.lastPreviewValues[i] = encodedPreview;
            }

            session.hasPreviewChanged = true;
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorEditService::restorePropertySessionToInitial(
            const ContinuousPropertySession &session)
        {
            if (EditorDocumentManager::getInstancePtr() == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            Scene *scene = DOCUMENT_MGR.getScene(session.docKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            const RTTRType targetType = RTTRType::get_by_name(session.targetTypeName);
            if (!targetType.is_valid())
            {
                return T3D_ERR_NOT_FOUND;
            }

            TResult overall = T3D_OK;
            for (size_t i = 0; i < session.targets.size(); ++i)
            {
                const PropertyTargetKey &target = session.targets[i];
                TResult ret = T3D_OK;
                if (target.componentId == UUID::INVALID)
                {
                    GameObject *go = nullptr;
                    ret = EditorObjectAccess::resolveGameObject(*scene, target.ownerId, go);
                    if (T3D_SUCCEEDED(ret))
                    {
                        RTTRObject obj(go);
                        ret = EditorObjectSnapshot::applyProperty(obj, targetType,
                            session.propPath, session.initialValues[i]);
                    }
                }
                else
                {
                    Component *comp = nullptr;
                    ret = EditorObjectAccess::resolveComponent(*scene, target.ownerId, target.componentId, comp);
                    if (T3D_SUCCEEDED(ret))
                    {
                        RTTRObject obj(comp);
                        ret = EditorObjectSnapshot::applyProperty(obj, targetType,
                            session.propPath, session.initialValues[i]);
                    }
                }
                if (T3D_FAILED(ret) && T3D_SUCCEEDED(overall))
                {
                    overall = ret;
                }
            }
            return overall;
        }

        //----------------------------------------------------------------------

        TResult EditorEditService::endContinuousPropertyEdit(
            const EditorPropertyHandle &handle, bool commit)
        {
            const String key = handle.makeSessionKey();
            auto it = mPropertySessions.find(key);
            if (it == mPropertySessions.end())
            {
                return T3D_OK;
            }

            ContinuousPropertySession session = std::move(it->second);
            mPropertySessions.erase(it);

            if (!commit)
            {
                return restorePropertySessionToInitial(session);
            }

            if (!session.hasPreviewChanged)
            {
                return T3D_OK;
            }

            UndoRecord rec;
            rec.label = session.label;
            // 连续拖拽结束视为一条独立手势历史，不与下一手势合并
            rec.mergeKey.clear();
            rec.selectionBefore = session.selectionBefore;
            if (SelectionManager::getInstancePtr() != nullptr)
            {
                rec.selectionAfter = SELECTION_MGR.captureSnapshot();
            }

            for (size_t i = 0; i < session.targets.size(); ++i)
            {
                if (session.initialValues[i] == session.lastPreviewValues[i])
                {
                    continue;
                }
                PropertyOp op;
                op.ownerId = session.targets[i].ownerId;
                op.componentId = session.targets[i].componentId;
                op.targetTypeName = session.targetTypeName;
                op.propPath = session.propPath;
                op.oldValue = session.initialValues[i];
                op.newValue = session.lastPreviewValues[i];
                // 最终值已在预览阶段写入目标，提交时避免重复触发 setter
                op.alreadyAppliedInPreview = true;
                rec.ops.push_back(UndoOp::makeProperty(std::move(op)));
            }

            if (rec.ops.empty())
            {
                return T3D_OK;
            }

            TResult ret = UNDO_MGR.submitRecord(session.docKey, std::move(rec));
            if (T3D_FAILED(ret))
            {
                // 提交失败（如文档失活或超出预算）：自动将预览值回滚回初始值
                restorePropertySessionToInitial(session);
            }
            return ret;
        }

        //----------------------------------------------------------------------

        bool EditorEditService::hasActiveContinuousEdit(const String &sessionKey) const
        {
            if (sessionKey.empty())
            {
                return !mPropertySessions.empty() || !mTransformSessions.empty();
            }
            return mPropertySessions.find(sessionKey) != mPropertySessions.end();
        }

        //----------------------------------------------------------------------

        void EditorEditService::finishAllContinuousEdits(bool commit)
        {
            TArray<EditorPropertyHandle> handles;
            handles.reserve(mPropertySessions.size());
            for (const auto &kv : mPropertySessions)
            {
                handles.push_back(EditorPropertyHandle::forMultiple(
                    kv.second.docKey, kv.second.targets, kv.second.targetTypeName, kv.second.propPath));
            }
            for (const auto &h : handles)
            {
                endContinuousPropertyEdit(h, commit);
            }

            TArray<DocumentKey> tDocs;
            tDocs.reserve(mTransformSessions.size());
            for (const auto &kv : mTransformSessions)
            {
                tDocs.push_back(kv.first);
            }
            for (const auto &d : tDocs)
            {
                endTransformSession(d, commit);
            }
        }

        //----------------------------------------------------------------------

        void EditorEditService::finishDocumentContinuousEdits(const DocumentKey &docKey, bool commit)
        {
            TArray<EditorPropertyHandle> handles;
            for (const auto &kv : mPropertySessions)
            {
                if (kv.second.docKey == docKey)
                {
                    handles.push_back(EditorPropertyHandle::forMultiple(
                        kv.second.docKey, kv.second.targets, kv.second.targetTypeName, kv.second.propPath));
                }
            }
            for (const auto &h : handles)
            {
                endContinuousPropertyEdit(h, commit);
            }

            if (mTransformSessions.find(docKey) != mTransformSessions.end())
            {
                endTransformSession(docKey, commit);
            }
        }

        //----------------------------------------------------------------------
        // 3. Gizmo / Transform 连续会话（统一四元数 TRS）
        //----------------------------------------------------------------------

        TResult EditorEditService::beginTransformSession(const DocumentKey &docKey,
            const TArray<UUID> &ownerIds, const String &label)
        {
            if (!docKey.isValid() || ownerIds.empty())
            {
                return T3D_ERR_INVALID_PARAM;
            }
            if (EditorDocumentManager::getInstancePtr() == nullptr || !DOCUMENT_MGR.isEditable(docKey))
            {
                return T3D_ERR_FAIL;
            }
            if (mTransformSessions.find(docKey) != mTransformSessions.end())
            {
                return T3D_OK;
            }

            Scene *scene = DOCUMENT_MGR.getScene(docKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            ContinuousTransformSession session;
            session.docKey = docKey;
            session.label = label.empty() ? "Transform" : label;
            if (SelectionManager::getInstancePtr() != nullptr)
            {
                session.selectionBefore = SELECTION_MGR.captureSnapshot();
            }

            for (const UUID &ownerId : ownerIds)
            {
                GameObject *go = nullptr;
                TResult ret = EditorObjectAccess::resolveGameObject(*scene, ownerId, go);
                if (T3D_FAILED(ret)) return ret;

                Transform3D *t3d = go->getComponent<Transform3D>().get();
                if (t3d == nullptr) continue;

                TransformTRSSnapshot snap;
                snap.ownerId = ownerId;
                snap.transform3DId = t3d->getUUID();
                snap.position = t3d->getPosition();
                snap.orientation = t3d->getOrientation();
                snap.scaling = t3d->getScaling();
                session.initialStates.push_back(snap);
                session.latestStates.push_back(snap);
            }

            if (session.initialStates.empty())
            {
                return T3D_ERR_NOT_FOUND;
            }

            mTransformSessions.emplace(docKey, std::move(session));
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorEditService::updateTransformPreview(const DocumentKey &docKey,
            const TArray<TransformTRSSnapshot> &previewStates)
        {
            auto it = mTransformSessions.find(docKey);
            if (it == mTransformSessions.end())
            {
                return T3D_ERR_NOT_FOUND;
            }

            ContinuousTransformSession &session = it->second;
            Scene *scene = DOCUMENT_MGR.getScene(docKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            for (const TransformTRSSnapshot &st : previewStates)
            {
                Component *comp = nullptr;
                TResult ret = EditorObjectAccess::resolveComponent(*scene, st.ownerId, st.transform3DId, comp);
                if (T3D_FAILED(ret))
                {
                    restoreTransformSessionToInitial(session);
                    return ret;
                }
                Transform3D *t3d = dynamic_cast<Transform3D *>(comp);
                if (t3d == nullptr)
                {
                    restoreTransformSessionToInitial(session);
                    return T3D_ERR_INVALID_POINTER;
                }

                t3d->setPosition(st.position);
                t3d->setOrientation(st.orientation);
                t3d->setScaling(st.scaling);

                for (auto &latest : session.latestStates)
                {
                    if (latest.ownerId == st.ownerId && latest.transform3DId == st.transform3DId)
                    {
                        latest = st;
                        break;
                    }
                }
            }

            session.hasPreviewChanged = true;
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorEditService::restoreTransformSessionToInitial(
            const ContinuousTransformSession &session)
        {
            if (EditorDocumentManager::getInstancePtr() == nullptr)
            {
                return T3D_ERR_FAIL;
            }
            Scene *scene = DOCUMENT_MGR.getScene(session.docKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            TResult overall = T3D_OK;
            for (const TransformTRSSnapshot &st : session.initialStates)
            {
                Component *comp = nullptr;
                TResult ret = EditorObjectAccess::resolveComponent(*scene, st.ownerId, st.transform3DId, comp);
                if (T3D_SUCCEEDED(ret))
                {
                    if (Transform3D *t3d = dynamic_cast<Transform3D *>(comp))
                    {
                        t3d->setPosition(st.position);
                        t3d->setOrientation(st.orientation);
                        t3d->setScaling(st.scaling);
                    }
                }
                else if (T3D_SUCCEEDED(overall))
                {
                    overall = ret;
                }
            }
            return overall;
        }

        //----------------------------------------------------------------------

        TResult EditorEditService::endTransformSession(const DocumentKey &docKey, bool commit)
        {
            auto it = mTransformSessions.find(docKey);
            if (it == mTransformSessions.end())
            {
                return T3D_OK;
            }

            ContinuousTransformSession session = std::move(it->second);
            mTransformSessions.erase(it);

            if (!commit)
            {
                return restoreTransformSessionToInitial(session);
            }

            if (!session.hasPreviewChanged)
            {
                return T3D_OK;
            }

            const String t3dTypeName = RTTRType::get<Transform3D>().get_name().to_string();
            UndoRecord rec;
            rec.label = session.label;
            rec.selectionBefore = session.selectionBefore;
            if (SelectionManager::getInstancePtr() != nullptr)
            {
                rec.selectionAfter = SELECTION_MGR.captureSnapshot();
            }

            for (size_t i = 0; i < session.initialStates.size(); ++i)
            {
                const TransformTRSSnapshot &init = session.initialStates[i];
                const TransformTRSSnapshot &curr = session.latestStates[i];

                ComponentSnapshotOp op;
                op.ownerId = init.ownerId;
                op.componentId = init.transform3DId;
                op.targetTypeName = t3dTypeName;
                op.alreadyAppliedInPreview = true;

                auto appendIfDiff = [&](const String &path, const RTTRVariant &oldV, const RTTRVariant &newV)
                {
                    EncodedValue eOld, eNew;
                    if (T3D_SUCCEEDED(EditorObjectSnapshot::encodeVariant(oldV, RefSemantics::kPlainValue, eOld))
                        && T3D_SUCCEEDED(EditorObjectSnapshot::encodeVariant(newV, RefSemantics::kPlainValue, eNew))
                        && eOld != eNew)
                    {
                        op.oldBag.setOrInsert(path, eOld);
                        op.newBag.setOrInsert(path, eNew);
                    }
                };

                appendIfDiff("Position", RTTRVariant(init.position), RTTRVariant(curr.position));
                appendIfDiff("Orientation", RTTRVariant(init.orientation), RTTRVariant(curr.orientation));
                appendIfDiff("Scaling", RTTRVariant(init.scaling), RTTRVariant(curr.scaling));

                if (!op.oldBag.empty())
                {
                    op.oldBag.sortDeterministic();
                    op.newBag.sortDeterministic();
                    rec.ops.push_back(UndoOp::makeComponentSnapshot(std::move(op)));
                }
            }

            if (rec.ops.empty())
            {
                return T3D_OK;
            }

            TResult ret = UNDO_MGR.submitRecord(session.docKey, std::move(rec));
            if (T3D_FAILED(ret))
            {
                restoreTransformSessionToInitial(session);
            }
            return ret;
        }

        //----------------------------------------------------------------------

        bool EditorEditService::hasActiveTransformSession(const DocumentKey &docKey) const
        {
            return mTransformSessions.find(docKey) != mTransformSessions.end();
        }

        //----------------------------------------------------------------------
        // 4. 结构编辑
        //----------------------------------------------------------------------

        TResult EditorEditService::createGameObject(const DocumentKey &docKey,
            const String &name, const UUID &parentId, CreateNodeKind kind,
            TempObjectKey *outCreatedKey, UndoManager::CompletionCallback onComplete)
        {
            if (outCreatedKey != nullptr)
            {
                *outCreatedKey = TempObjectKey{};
            }

            if (!docKey.isValid() || EditorDocumentManager::getInstancePtr() == nullptr
                || !DOCUMENT_MGR.isEditable(docKey))
            {
                return T3D_ERR_FAIL;
            }

            Scene *scene = DOCUMENT_MGR.getScene(docKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            UUID resolvedParentId = parentId;
            if (resolvedParentId == UUID::INVALID)
            {
                GameObject *root = scene->getRootGameObject();
                if (root == nullptr)
                {
                    return T3D_ERR_INVALID_POINTER;
                }
                resolvedParentId = root->getUUID();
            }

            size_t childIndex = 0;
            GameObject *parentGO = nullptr;
            if (T3D_SUCCEEDED(EditorObjectAccess::resolveGameObject(*scene, resolvedParentId, parentGO))
                && parentGO != nullptr && parentGO->getTransformNode() != nullptr)
            {
                childIndex = parentGO->getTransformNode()->getChildren().size();
            }

            ObjectGraphSnapshot snap;
            UUID newId = UUID::INVALID;
            TResult ret = buildDefaultNodeSnapshot(*scene, name, resolvedParentId, childIndex, kind, snap, newId);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            if (outCreatedKey != nullptr)
            {
                outCreatedKey->resolvedId = newId;
            }

            GameObjectLifecycleOp op;
            op.action = GameObjectLifecycleAction::kCreate;
            op.snapshot = std::move(snap);

            ScopedUndoTransaction scope(docKey, "Create " + name);
            ret = scope.addOp(UndoOp::makeGameObjectLifecycle(std::move(op)));
            if (T3D_FAILED(ret))
            {
                scope.markFailed(ret);
                return ret;
            }

            SelectionSnapshot selAfter;
            const SelectionKey createdKey = SelectionKey::makeGameObject(docKey, newId);
            selAfter.items.push_back(createdKey);
            selAfter.active = createdKey;
            selAfter.anchor = createdKey;
            scope.setSelectionAfter(selAfter);

            return scope.commit(std::move(onComplete));
        }

        //----------------------------------------------------------------------

        TResult EditorEditService::deleteGameObjects(const DocumentKey &docKey,
            const TArray<UUID> &rootIds, UndoManager::CompletionCallback onComplete)
        {
            if (!docKey.isValid() || rootIds.empty()
                || EditorDocumentManager::getInstancePtr() == nullptr
                || !DOCUMENT_MGR.isEditable(docKey))
            {
                return T3D_ERR_INVALID_PARAM;
            }

            // 删除前先提交/结束针对该文档的连续编辑会话，防止悬挂预览
            finishDocumentContinuousEdits(docKey, true);

            Scene *scene = DOCUMENT_MGR.getScene(docKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            ObjectGraphSnapshot snap;
            TResult ret = EditorObjectSnapshot::captureGraph(*scene, rootIds, snap);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            GameObjectLifecycleOp op;
            op.action = GameObjectLifecycleAction::kDelete;
            op.snapshot = std::move(snap);

            ScopedUndoTransaction scope(docKey,
                rootIds.size() > 1 ? "Delete GameObjects" : "Delete GameObject");
            ret = scope.addOp(UndoOp::makeGameObjectLifecycle(std::move(op)));
            if (T3D_FAILED(ret))
            {
                scope.markFailed(ret);
                return ret;
            }

            // 删除后清空被删除对象选集
            scope.setSelectionAfter(SelectionSnapshot{});
            return scope.commit(std::move(onComplete));
        }

        //----------------------------------------------------------------------

        TResult EditorEditService::duplicateGameObjects(const DocumentKey &docKey,
            const TArray<UUID> &rootIds, TArray<UUID> *outCreatedRootIds,
            UndoManager::CompletionCallback onComplete)
        {
            if (outCreatedRootIds != nullptr)
            {
                outCreatedRootIds->clear();
            }

            if (!docKey.isValid() || rootIds.empty()
                || EditorDocumentManager::getInstancePtr() == nullptr
                || !DOCUMENT_MGR.isEditable(docKey))
            {
                return T3D_ERR_INVALID_PARAM;
            }

            finishDocumentContinuousEdits(docKey, true);

            Scene *scene = DOCUMENT_MGR.getScene(docKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            // 1. 采集纯值对象图快照（自动祖先剪枝，零活对象构造）
            ObjectGraphSnapshot sourceSnap;
            TResult ret = EditorObjectSnapshot::captureGraph(*scene, rootIds, sourceSnap);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            // 2. 跨多根共享重映射表做纯值 RemapIds（零活对象构造）
            ObjectGraphSnapshot remappedSnap;
            UUIDRemapTable remapTable;
            ret = EditorObjectSnapshot::prepareGraph(sourceSnap, PrepareGraphMode::kRemapIds,
                remappedSnap, &remapTable);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            // 复制后的副本紧邻原节点之后插入
            for (auto &root : remappedSnap.roots)
            {
                ++root.childIndex;
            }

            SelectionSnapshot selAfter;
            for (const auto &root : remappedSnap.roots)
            {
                if (outCreatedRootIds != nullptr)
                {
                    outCreatedRootIds->push_back(root.rootId);
                }
                const SelectionKey k = SelectionKey::makeGameObject(docKey, root.rootId);
                selAfter.items.push_back(k);
            }
            if (!selAfter.items.empty())
            {
                selAfter.anchor = selAfter.items.front();
                selAfter.active = selAfter.items.back();
            }

            GameObjectLifecycleOp op;
            op.action = GameObjectLifecycleAction::kCreate;
            op.snapshot = std::move(remappedSnap);

            ScopedUndoTransaction scope(docKey,
                rootIds.size() > 1 ? "Duplicate GameObjects" : "Duplicate GameObject");
            ret = scope.addOp(UndoOp::makeGameObjectLifecycle(std::move(op)));
            if (T3D_FAILED(ret))
            {
                scope.markFailed(ret);
                return ret;
            }

            scope.setSelectionAfter(selAfter);
            return scope.commit(std::move(onComplete));
        }

        //----------------------------------------------------------------------

        TResult EditorEditService::addComponent(const DocumentKey &docKey,
            const UUID &ownerId, const String &componentTypeName,
            TempComponentKey *outCreatedKey, UndoManager::CompletionCallback onComplete)
        {
            if (outCreatedKey != nullptr)
            {
                *outCreatedKey = TempComponentKey{};
            }

            if (!docKey.isValid() || ownerId == UUID::INVALID || componentTypeName.empty()
                || EditorDocumentManager::getInstancePtr() == nullptr
                || !DOCUMENT_MGR.isEditable(docKey))
            {
                return T3D_ERR_INVALID_PARAM;
            }

            Scene *scene = DOCUMENT_MGR.getScene(docKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            const RTTRType compType = RTTRType::get_by_name(componentTypeName);
            if (!compType.is_valid())
            {
                return T3D_ERR_NOT_FOUND;
            }

            GameObject *refNode = nullptr;
            size_t appendIndex = 0;
            if (T3D_SUCCEEDED(EditorObjectAccess::resolveGameObject(*scene, ownerId, refNode)) && refNode != nullptr)
            {
                TArray<GameObject::ComponentLayoutEntry> layout;
                if (T3D_SUCCEEDED(EditorObjectAccess::readComponentLayout(*scene, ownerId, layout)))
                {
                    appendIndex = layout.size();
                }
            }
            else
            {
                // 同事务内新建尚未挂入场景的节点：用场景根节点做默认值采集代理
                refNode = scene->getRootGameObject();
                if (refNode == nullptr)
                {
                    return T3D_ERR_INVALID_POINTER;
                }
                appendIndex = GameObject::ComponentAttachSpec::kAppendIndex;
            }

            ComponentRecord rec;
            rec.ownerId = ownerId;
            rec.componentId = UUID::generate();
            rec.typeName = compType.get_name().to_string();
            rec.componentIndex = appendIndex;
            rec.hasSlotHint = false;
            rec.enabled = true;

            TResult ret = EditorObjectSnapshot::captureComponentDefault(*refNode, compType,
                PropertyScope::kAllSerialized, rec.properties);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            if (outCreatedKey != nullptr)
            {
                outCreatedKey->ownerId = ownerId;
                outCreatedKey->resolvedId = rec.componentId;
            }

            ComponentLifecycleOp op;
            op.action = ComponentLifecycleAction::kAdd;
            op.record = std::move(rec);

            ScopedUndoTransaction scope(docKey, "Add " + componentTypeName);
            ret = scope.addOp(UndoOp::makeComponentLifecycle(std::move(op)));
            if (T3D_FAILED(ret))
            {
                scope.markFailed(ret);
                return ret;
            }

            return scope.commit(std::move(onComplete));
        }

        //----------------------------------------------------------------------

        TResult EditorEditService::removeComponent(const DocumentKey &docKey,
            const UUID &ownerId, const UUID &componentId,
            UndoManager::CompletionCallback onComplete)
        {
            if (!docKey.isValid() || ownerId == UUID::INVALID || componentId == UUID::INVALID
                || EditorDocumentManager::getInstancePtr() == nullptr
                || !DOCUMENT_MGR.isEditable(docKey))
            {
                return T3D_ERR_INVALID_PARAM;
            }

            finishDocumentContinuousEdits(docKey, true);

            Scene *scene = DOCUMENT_MGR.getScene(docKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            // 按精确 (ownerId, componentId) 捕获完整组件快照（含组件槽位、更新槽与 RenderBound）
            ComponentRecord rec;
            TResult ret = EditorObjectSnapshot::captureComponent(*scene, ownerId, componentId, rec);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            const String label = "Remove " + rec.typeName;
            ComponentLifecycleOp op;
            op.action = ComponentLifecycleAction::kRemove;
            op.record = std::move(rec);

            ScopedUndoTransaction scope(docKey, label);
            ret = scope.addOp(UndoOp::makeComponentLifecycle(std::move(op)));
            if (T3D_FAILED(ret))
            {
                scope.markFailed(ret);
                return ret;
            }

            return scope.commit(std::move(onComplete));
        }

        //----------------------------------------------------------------------

        TResult EditorEditService::resetComponent(const DocumentKey &docKey,
            const UUID &ownerId, const UUID &componentId,
            UndoManager::CompletionCallback onComplete)
        {
            if (!docKey.isValid() || ownerId == UUID::INVALID || componentId == UUID::INVALID
                || EditorDocumentManager::getInstancePtr() == nullptr
                || !DOCUMENT_MGR.isEditable(docKey))
            {
                return T3D_ERR_INVALID_PARAM;
            }

            finishDocumentContinuousEdits(docKey, true);

            Scene *scene = DOCUMENT_MGR.getScene(docKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            GameObject *owner = nullptr;
            TResult ret = EditorObjectAccess::resolveGameObject(*scene, ownerId, owner);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            Component *comp = nullptr;
            ret = EditorObjectAccess::resolveComponent(*scene, ownerId, componentId, comp);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            const RTTRType compType = comp->get_type();
            PropertyBag currentBag;
            RTTRObject rttrComp(comp);
            ret = EditorObjectSnapshot::captureProperties(rttrComp, compType,
                PropertyScope::kResettableOnly, currentBag);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            // 通过离图延迟构造采集类型默认值，不进入全局注册表
            PropertyBag defaultBag;
            ret = EditorObjectSnapshot::captureComponentDefault(*owner, compType,
                PropertyScope::kResettableOnly, defaultBag);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            PropertyBag diffNew = PropertyBag::diff(currentBag, defaultBag);
            if (diffNew.empty())
            {
                if (onComplete != nullptr)
                {
                    onComplete(T3D_OK, "");
                }
                return T3D_OK;
            }

            PropertyBag diffOld;
            for (const auto &entry : diffNew.entries)
            {
                if (const PropertyEntry *oldE = currentBag.find(entry.path))
                {
                    diffOld.setOrInsert(oldE->path, oldE->value);
                }
            }
            diffOld.sortDeterministic();

            ComponentSnapshotOp op;
            op.ownerId = ownerId;
            op.componentId = componentId;
            op.targetTypeName = compType.get_name().to_string();
            op.oldBag = std::move(diffOld);
            op.newBag = std::move(diffNew);
            op.alreadyAppliedInPreview = false;

            ScopedUndoTransaction scope(docKey, "Reset " + compType.get_name().to_string());
            ret = scope.addOp(UndoOp::makeComponentSnapshot(std::move(op)));
            if (T3D_FAILED(ret))
            {
                scope.markFailed(ret);
                return ret;
            }

            return scope.commit(std::move(onComplete));
        }

        //----------------------------------------------------------------------

        TResult EditorEditService::setParent(const DocumentKey &docKey,
            const UUID &nodeId, const UUID &newParentId, size_t targetIndex,
            bool preserveWorldTransform, UndoManager::CompletionCallback onComplete)
        {
            if (!docKey.isValid() || nodeId == UUID::INVALID || newParentId == UUID::INVALID
                || EditorDocumentManager::getInstancePtr() == nullptr
                || !DOCUMENT_MGR.isEditable(docKey))
            {
                return T3D_ERR_INVALID_PARAM;
            }

            finishDocumentContinuousEdits(docKey, true);

            Scene *scene = DOCUMENT_MGR.getScene(docKey);
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            if (EditorObjectAccess::isSceneRoot(*scene, nodeId) || nodeId == newParentId)
            {
                return T3D_ERR_INVALID_PARAM;
            }

            UUID oldParentId = UUID::INVALID;
            size_t oldChildIndex = 0;
            TResult ret = EditorObjectAccess::readParentAndSiblingIndex(*scene, nodeId, oldParentId, oldChildIndex);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            GameObject *nodeGO = nullptr;
            GameObject *newParentGO = nullptr;
            ret = EditorObjectAccess::resolveGameObject(*scene, nodeId, nodeGO);
            if (T3D_FAILED(ret)) return ret;
            ret = EditorObjectAccess::resolveGameObject(*scene, newParentId, newParentGO);
            if (T3D_FAILED(ret)) return ret;

            TransformNode *nodeTN = nodeGO->getTransformNode();
            TransformNode *newParentTN = newParentGO->getTransformNode();
            if (nodeTN == nullptr || newParentTN == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            if (nodeTN->isAncestorOf(newParentTN))
            {
                return T3D_ERR_INVALID_PARAM;
            }

            const size_t childCount = newParentTN->getChildren().size();
            size_t clampedTarget = (targetIndex == static_cast<size_t>(-1)) ? childCount : targetIndex;
            if (oldParentId == newParentId)
            {
                if (clampedTarget >= childCount && childCount > 0)
                {
                    clampedTarget = childCount - 1;
                }
                if (clampedTarget == oldChildIndex)
                {
                    if (onComplete != nullptr) onComplete(T3D_OK, "");
                    return T3D_OK;
                }
            }
            else if (clampedTarget > childCount)
            {
                clampedTarget = childCount;
            }

            HierarchyReparentOp op;
            op.nodeId = nodeId;
            op.oldParentId = oldParentId;
            op.oldChildIndex = oldChildIndex;
            op.newParentId = newParentId;
            op.newChildIndex = clampedTarget;

            if (preserveWorldTransform)
            {
                Transform3D *nodeT3D = nodeGO->getComponent<Transform3D>().get();
                Transform3D *newParentT3D = newParentGO->getComponent<Transform3D>().get();
                if (nodeT3D != nullptr && newParentT3D != nullptr)
                {
                    op.hasLocalTransform = true;
                    op.oldLocalPos = nodeT3D->getPosition();
                    op.oldLocalRot = nodeT3D->getOrientation();
                    op.oldLocalScale = nodeT3D->getScaling();

                    const Matrix4 worldMat = nodeT3D->getLocalToWorldTransform().getAffineMatrix();
                    const Matrix4 parentInv = newParentT3D->getLocalToWorldTransform().getAffineMatrix().inverse();
                    const Matrix4 newLocalMat = parentInv * worldMat;

                    Vector3 newPos = Vector3::ZERO;
                    Quaternion newRot = Quaternion::IDENTITY;
                    Vector3 newScale = Vector3::UNIT_SCALE;
                    newLocalMat.decomposition(newPos, newScale, newRot);
                    op.newLocalPos = newPos;
                    op.newLocalRot = newRot;
                    op.newLocalScale = newScale;
                }
            }

            ScopedUndoTransaction scope(docKey, "Reparent " + nodeGO->getName());
            ret = scope.addOp(UndoOp::makeHierarchyReparent(std::move(op)));
            if (T3D_FAILED(ret))
            {
                scope.markFailed(ret);
                return ret;
            }

            return scope.commit(std::move(onComplete));
        }

        //----------------------------------------------------------------------
        // 5. 复合事务入口
        //----------------------------------------------------------------------

        std::unique_ptr<ScopedUndoTransaction> EditorEditService::beginTransaction(
            const DocumentKey &docKey, const String &label, const String &mergeKey)
        {
            return std::make_unique<ScopedUndoTransaction>(docKey, label, mergeKey);
        }
    }
}
