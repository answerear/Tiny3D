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

#include "Edit/EditorObjectAccess.h"

namespace Tiny3D
{
    namespace Editor
    {
        //----------------------------------------------------------------------

        TResult EditorObjectAccess::resolveGameObject(Scene &scene, const UUID &ownerId, GameObject *&out)
        {
            out = nullptr;
            if (ownerId == UUID::INVALID)
            {
                return T3D_ERR_INVALID_ID;
            }

            const ObjectRegistrationState state = scene.getGameObjectRegistrationState(ownerId);
            if (state == ObjectRegistrationState::kWaitingDestroy)
            {
                return T3D_ERR_OBJ_WAITING_DESTROY;
            }

            GameObject *owner = scene.getGameObject(ownerId);
            if (owner == nullptr)
            {
                // 兼容根节点未写入 mGameObjects 的情形
                GameObject *root = scene.getRootGameObject();
                if (root != nullptr && root->getUUID() == ownerId)
                {
                    owner = root;
                }
                else
                {
                    return T3D_ERR_NOT_FOUND;
                }
            }

            if (owner->getScene() != nullptr && owner->getScene() != &scene)
            {
                return T3D_ERR_INVALID_PARAM;
            }

            out = owner;
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::resolveGameObject(Scene *scene, const UUID &ownerId, GameObject *&out)
        {
            out = nullptr;
            if (scene == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }
            return resolveGameObject(*scene, ownerId, out);
        }

        //----------------------------------------------------------------------

        bool EditorObjectAccess::isSceneRoot(Scene &scene, const UUID &ownerId)
        {
            GameObject *root = scene.getRootGameObject();
            return root != nullptr && root->getUUID() == ownerId;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::readParentAndSiblingIndex(Scene &scene, const UUID &ownerId,
            UUID &outParentId, size_t &outChildIndex)
        {
            outParentId = UUID::INVALID;
            outChildIndex = 0;

            GameObject *owner = nullptr;
            TResult ret = resolveGameObject(scene, ownerId, owner);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            TransformNode *node = owner->getTransformNode();
            if (node == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            TransformNode *parent = node->getParent();
            if (parent == nullptr || parent->getGameObject() == nullptr)
            {
                return T3D_ERR_NOT_FOUND;
            }

            outParentId = parent->getGameObject()->getUUID();
            const size_t idx = parent->indexOfChild(node);
            if (idx == static_cast<size_t>(-1))
            {
                return T3D_ERR_NOT_FOUND;
            }

            outChildIndex = idx;
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::resolveComponent(Scene &scene, const UUID &ownerId, const UUID &componentId,
            Component *&out, const RTTRType *expectedType)
        {
            out = nullptr;

            GameObject *owner = nullptr;
            TResult ret = resolveGameObject(scene, ownerId, owner);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            Component *target = nullptr;
            ret = owner->resolveComponent(componentId, target);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            if (expectedType != nullptr && expectedType->is_valid()
                && target->get_type() != *expectedType)
            {
                return T3D_ERR_INVALID_PARAM;
            }

            out = target;
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::readComponentLayout(Scene &scene, const UUID &ownerId,
            TArray<GameObject::ComponentLayoutEntry> &out)
        {
            GameObject *owner = nullptr;
            TResult ret = resolveGameObject(scene, ownerId, owner);
            if (T3D_FAILED(ret))
            {
                out.clear();
                return ret;
            }

            return owner->readComponentLayout(out);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::detachComponent(Scene &scene, const UUID &ownerId, const UUID &componentId,
            GameObject::RemovalHandle &out, const RTTRType *expectedType)
        {
            GameObject *owner = nullptr;
            TResult ret = resolveGameObject(scene, ownerId, owner);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            Component *target = nullptr;
            ret = owner->resolveComponent(componentId, target);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            if (expectedType != nullptr && expectedType->is_valid()
                && target->get_type() != *expectedType)
            {
                return T3D_ERR_INVALID_PARAM;
            }

            return owner->detachComponent(target, out);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::restoreDetachedComponent(Scene &scene, const UUID &ownerId,
            GameObject::RemovalHandle &handle)
        {
            GameObject *owner = nullptr;
            TResult ret = resolveGameObject(scene, ownerId, owner);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            return owner->restoreDetached(handle);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::finalizeComponentRemoval(Scene &scene, const UUID &ownerId,
            GameObject::RemovalHandle &handle)
        {
            GameObject *owner = nullptr;
            TResult ret = resolveGameObject(scene, ownerId, owner);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            return owner->finalizeRemoval(handle);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::finalizeComponentRemovalOnNode(GameObject &owner,
            GameObject::RemovalHandle &handle)
        {
            return owner.finalizeRemoval(handle);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::removeComponentByUUID(Scene &scene, const UUID &ownerId, const UUID &componentId,
            const RTTRType *expectedType)
        {
            GameObject *owner = nullptr;
            TResult ret = resolveGameObject(scene, ownerId, owner);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            Component *target = nullptr;
            ret = owner->resolveComponent(componentId, target);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            if (expectedType != nullptr && expectedType->is_valid()
                && target->get_type() != *expectedType)
            {
                return T3D_ERR_INVALID_PARAM;
            }

            return owner->removeComponent(target);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::createAndAttachComponent(Scene &scene, const UUID &ownerId,
            const RTTRType &type, const UUID &componentId,
            const GameObject::ComponentAttachSpec *spec,
            ComponentPtr &out, bool deferLifecycle)
        {
            out = nullptr;

            GameObject *owner = nullptr;
            TResult ret = resolveGameObject(scene, ownerId, owner);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            return createAndAttachComponentOnNode(*owner, type, componentId, spec, out, deferLifecycle);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::createAndAttachComponentOnNode(GameObject &owner,
            const RTTRType &type, const UUID &componentId,
            const GameObject::ComponentAttachSpec *spec,
            ComponentPtr &out, bool deferLifecycle)
        {
            out = nullptr;

            ComponentPtr created;
            TResult ret = owner.createDetachedComponent(type, componentId, created);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            ret = owner.attachComponent(created.get(), spec, deferLifecycle);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            out = created;
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::finishComponentAttachment(Scene &scene, GameObject &owner,
            bool *outNeedsCameraRebind)
        {
            return owner.finishAttachment(&scene, outNeedsCameraRebind);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::discardComponentAttachment(GameObject &owner, Component *comp)
        {
            return owner.discardAttachment(comp);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::discardAllDetachedAttachments(GameObject &owner)
        {
            owner.discardAllDetachedAttachments();
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::createDetachedNode(Scene &scene, const String &name,
            const UUID &nodeId, GameObjectPtr &out)
        {
            return scene.createDetachedNode(name, nodeId, out);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::finishNodeAttachments(Scene &scene,
            const TArray<GameObject *> &nodes, bool *outNeedsCameraRebind)
        {
            return scene.finishAttachment(nodes, outNeedsCameraRebind);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::discardNodeAttachments(Scene &scene,
            const TArray<GameObject *> &nodes)
        {
            scene.discardAttachment(nodes);
            return T3D_OK;
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::setupHierarchyChecked(TransformNode &parent,
            const TArray<TransformNode *> &children)
        {
            return parent.setupHierarchyChecked(children);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::insertChildAt(TransformNode &parent, TransformNode *child, size_t index)
        {
            return parent.insertChildAt(child, index);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::detachSubtree(Scene &scene, const UUID &rootId,
            Scene::SubtreeRemovalHandle &out)
        {
            GameObject *root = nullptr;
            TResult ret = resolveGameObject(scene, rootId, root);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            return scene.detachSubtree(root, out);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::restoreDetachedSubtree(Scene &scene, Scene::SubtreeRemovalHandle &handle)
        {
            return scene.restoreDetachedSubtree(handle);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::finalizeSubtreeRemoval(Scene &scene, Scene::SubtreeRemovalHandle &handle)
        {
            return scene.finalizeSubtreeRemoval(handle);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::reparentNode(Scene &scene, const UUID &nodeOwnerId,
            const UUID &newParentOwnerId, size_t targetIndex,
            const Vector3 *newLocalPos, const Quaternion *newLocalRot,
            const Vector3 *newLocalScale)
        {
            GameObject *nodeOwner = nullptr;
            TResult ret = resolveGameObject(scene, nodeOwnerId, nodeOwner);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            GameObject *parentOwner = nullptr;
            ret = resolveGameObject(scene, newParentOwnerId, parentOwner);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            TransformNode *node = nodeOwner->getTransformNode();
            TransformNode *parentNode = parentOwner->getTransformNode();
            if (node == nullptr || parentNode == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            return TransformNode::reparentChild(node, parentNode, targetIndex,
                newLocalPos, newLocalRot, newLocalScale);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::trySetCameraOrder(Camera &camera, uint32_t newOrder)
        {
            return camera.trySetOrder(newOrder);
        }

        //----------------------------------------------------------------------

        TResult EditorObjectAccess::prepareComponentResources(Component *comp, Archive *archive)
        {
            if (comp == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            if (Geometry *geo = dynamic_cast<Geometry *>(comp))
            {
                const UUID meshUUID = geo->getMeshUUID();
                if (meshUUID != UUID::INVALID)
                {
                    return geo->prepareMeshByUUID(meshUUID, geo->getSubMesh(), archive);
                }
                return T3D_OK;
            }

            if (Skybox *sky = dynamic_cast<Skybox *>(comp))
            {
                const UUID matUUID = sky->getMaterialUUID();
                if (matUUID != UUID::INVALID)
                {
                    return sky->prepareMaterial(matUUID, archive);
                }
                return T3D_OK;
            }

            if (PrefabInstance *prefabInst = dynamic_cast<PrefabInstance *>(comp))
            {
                if (!prefabInst->getMappedTemplateUUIDs().empty()
                    || !prefabInst->getMappedInstanceUUIDs().empty())
                {
                    return prefabInst->rebuildRuntimeMapFromSerializedUUIDsChecked();
                }
                return T3D_OK;
            }

            return T3D_OK;
        }

        //----------------------------------------------------------------------

        bool EditorObjectAccess::isGameObjectWaitingDestroy(Scene &scene, const UUID &id)
        {
            if (id == UUID::INVALID)
            {
                return false;
            }
            return scene.getGameObjectRegistrationState(id) == ObjectRegistrationState::kWaitingDestroy
                || GameObject::isGameObjectUUIDWaitingDestroy(id);
        }

        //----------------------------------------------------------------------

        bool EditorObjectAccess::isComponentWaitingDestroy(const UUID &id)
        {
            if (id == UUID::INVALID)
            {
                return false;
            }
            return Component::getRegistrationState(id) == ObjectRegistrationState::kWaitingDestroy
                || GameObject::isComponentUUIDWaitingDestroy(id);
        }
    }
}
