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


#include "Resource/T3DScene.h"
#include "Kernel/T3DGameObject.h"
#include "Component/T3DCamera.h"
#include "Component/T3DTransform3D.h"
#include "Component/T3DGeometry.h"
#include "Component/T3DSkybox.h"
#include "T3DErrorDef.h"
#include <algorithm>


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    ScenePtr Scene::create(const String &name)
    {
        return T3D_NEW Scene(name);
    }

    //--------------------------------------------------------------------------

    Scene::Scene(const String &name)
        : Resource(name)
    {
        
    }

    //--------------------------------------------------------------------------

    Scene::~Scene()
    {
        mPendingStart.clear();
        detachOwnershipPointers();
    }

    //--------------------------------------------------------------------------

    void Scene::detachOwnershipPointers()
    {
        for (auto &item : mCameras)
        {
            if (item.second != nullptr && item.second->getRegisteredScene() == this)
            {
                item.second->setRegisteredScene(nullptr);
            }
        }

        for (auto &item : mGameObjects)
        {
            if (item.second != nullptr && item.second->getScene() == this)
            {
                item.second->setScene(nullptr);
            }
        }

        if (mRootGameObject != nullptr && mRootGameObject->getScene() == this)
        {
            mRootGameObject->setScene(nullptr);
        }
    }

    //--------------------------------------------------------------------------

    TResult Scene::init()
    {
        mRootGameObject = GameObject::create("SceneRoot", false);
        if (mRootGameObject != nullptr)
        {
            mRootGameObject->setScene(this);
            mRootTransform = mRootGameObject->addComponent<Transform3D>();
            mRootGameObjectUUID = mRootGameObject->getUUID();
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    Resource::Type Scene::getType() const
    {
        return Type::kScene;
    }

    //--------------------------------------------------------------------------

    ResourcePtr Scene::clone() const
    {
        return create(getName());
    }

    //--------------------------------------------------------------------------

    void Scene::cloneProperties(const Resource *const src)
    {
        
    }

    //--------------------------------------------------------------------------

    String Scene::printSceneHierarchy(bool verbose)
    {
        if (mRootTransform == nullptr)
        {
            T3D_LOG_DEBUG(LOG_TAG_RESOURCE, "[EMPTY SCENE]");
            return "[EMPTY SCENE]";
        }

        String output = mRootTransform->printHierarchy(false, verbose);
        T3D_LOG_DEBUG(LOG_TAG_RESOURCE, "Scene Hierarchy : \n%s", output.c_str());
        return output;
    }

    //--------------------------------------------------------------------------

    void Scene::update()
    {
        if (mRootGameObject != nullptr)
        {
            // ① 普通 Update（DFS visitActive）
            mRootGameObject->update();
            // ② LateUpdate（跨对象，在所有 Update 之后）
            mRootGameObject->lateUpdate();
        }
    }

    //--------------------------------------------------------------------------

    void Scene::fixedUpdate()
    {
        if (mRootGameObject != nullptr)
        {
            mRootGameObject->fixedUpdate();
        }
    }

    //--------------------------------------------------------------------------

    void Scene::enqueuePendingStart(Behaviour *b)
    {
        if (b == nullptr || b->wasStarted())
        {
            return;
        }

        auto itr = std::find(mPendingStart.begin(), mPendingStart.end(), b);
        if (itr == mPendingStart.end())
        {
            mPendingStart.emplace_back(b);
        }
    }

    //--------------------------------------------------------------------------

    bool Scene::removePendingStart(Behaviour *b, size_t *outIndex)
    {
        if (b == nullptr)
        {
            return false;
        }

        size_t idx = 0;
        for (auto itr = mPendingStart.begin(); itr != mPendingStart.end(); ++itr, ++idx)
        {
            if (itr->get() == b)
            {
                if (outIndex != nullptr)
                {
                    *outIndex = idx;
                }
                mPendingStart.erase(itr);
                return true;
            }
        }

        return false;
    }

    //--------------------------------------------------------------------------

    void Scene::insertPendingStartAt(Behaviour *b, size_t index)
    {
        if (b == nullptr || b->wasStarted())
        {
            return;
        }

        if (std::find(mPendingStart.begin(), mPendingStart.end(), b) != mPendingStart.end())
        {
            return;
        }

        auto pos = mPendingStart.begin();
        const size_t clamped = (index < mPendingStart.size()) ? index : mPendingStart.size();
        std::advance(pos, clamped);
        mPendingStart.insert(pos, b);
    }

    //--------------------------------------------------------------------------

    void Scene::flushPendingStart()
    {
        if (mPendingStart.empty())
        {
            return;
        }

        // 用交换避免 onStart 内再 addComponent 造成的迭代失效（本帧新增留到下帧）
        TList<BehaviourPtr> batch;
        batch.swap(mPendingStart);

        for (auto &b : batch)
        {
            if (b == nullptr || b->wasStarted())
            {
                continue;
            }

            if (GameObject::isComponentWaitingDestroy(b.get()))
            {
                continue;
            }

            GameObject *go = b->getGameObject();
            if (go == nullptr)
            {
                continue;
            }

            if (go->getScene() != nullptr && go->getScene() != this)
            {
                continue;
            }

            // 确认该组件仍挂载在宿主对象上
            bool stillAttached = false;
            const auto &allComps = go->getAllComponents();
            for (const auto &item : allComps)
            {
                if (item.second.get() == b.get())
                {
                    stillAttached = true;
                    break;
                }
            }
            if (!stillAttached)
            {
                continue;
            }

            if (b->isActiveAndEnabled())
            {
                b->invokeStart();
            }
            else
            {
                // 尚未进入运行态且仍有效挂载：保留到后续帧，待其激活时再 Start
                enqueuePendingStart(b.get());
            }
        }
    }

    //--------------------------------------------------------------------------

    void Scene::awakeHierarchy(GameObject *root)
    {
        if (root == nullptr)
        {
            return;
        }

        TransformNode *node = root->getTransformNode();
        if (node != nullptr)
        {
            node->visitAll([this](int32_t depth, TransformNode *n)
            {
                n->getGameObject()->awakeBehaviours(this);
            });
        }
        else
        {
            root->awakeBehaviours(this);
        }
    }

    //--------------------------------------------------------------------------

    TResult Scene::addCamera(Camera *camera)
    {
        if (camera == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        for (auto itr = mCameras.begin(); itr != mCameras.end(); ++itr)
        {
            if (itr->second == camera)
            {
                // 同实例重复登记：同 order 幂等，异 order 拒绝以免形成双键
                if (itr->first == camera->getOrder())
                {
                    camera->setRegisteredScene(this);
                    return T3D_OK;
                }
                return T3D_ERR_DUPLICATED_ITEM;
            }

            if (camera->getUUID() != UUID::INVALID && itr->second != nullptr
                && itr->second->getUUID() == camera->getUUID())
            {
                // 异实例 UUID 冲突
                return T3D_ERR_DUPLICATED_ITEM;
            }
        }

        mCameras.emplace(camera->getOrder(), camera);
        camera->setRegisteredScene(this);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Scene::removeCamera(Camera *camera)
    {
        if (camera == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        auto range = mCameras.equal_range(camera->getOrder());
        for (auto it = range.first; it != range.second; ++it)
        {
            if (it->second != camera)
            {
                continue;
            }
            mCameras.erase(it);
            if (camera->getRegisteredScene() == this)
            {
                camera->setRegisteredScene(nullptr);
            }
            return T3D_OK;
        }

        return T3D_ERR_NOT_FOUND;
    }

    //--------------------------------------------------------------------------

    TResult Scene::removeCamera(const UUID &uuid)
    {
        for (auto itr = mCameras.begin(); itr != mCameras.end(); ++itr)
        {
            if (itr->second != nullptr && itr->second->getUUID() == uuid)
            {
                Camera *cam = itr->second;
                mCameras.erase(itr);
                if (cam->getRegisteredScene() == this)
                {
                    cam->setRegisteredScene(nullptr);
                }
                return T3D_OK;
            }
        }
        
        return T3D_ERR_NOT_FOUND;
    }

    //--------------------------------------------------------------------------

    TResult Scene::removeCamera(const String &name)
    {
        for (auto itr = mCameras.begin(); itr != mCameras.end(); ++itr)
        {
            if (itr->second != nullptr && itr->second->getGameObject() != nullptr
                && itr->second->getGameObject()->getName() == name)
            {
                Camera *cam = itr->second;
                mCameras.erase(itr);
                if (cam->getRegisteredScene() == this)
                {
                    cam->setRegisteredScene(nullptr);
                }
                return T3D_OK;
            }
        }
        
        return T3D_ERR_NOT_FOUND;
    }

    //--------------------------------------------------------------------------

    TResult Scene::updateCameraOrder(Camera *camera, uint32_t oldOrder, uint32_t newOrder)
    {
        if (camera == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        auto range = mCameras.equal_range(oldOrder);
        auto hit = mCameras.end();
        for (auto it = range.first; it != range.second; ++it)
        {
            if (it->second == camera)
            {
                hit = it;
                break;
            }
        }

        if (hit == mCameras.end())
        {
            return T3D_ERR_NOT_FOUND;
        }

        if (oldOrder == newOrder)
        {
            return T3D_OK;
        }

        mCameras.emplace(newOrder, camera);
        mCameras.erase(hit);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Scene::onLoad(Archive *archive)
    {
        return Resource::onLoad(archive);
    }

    //--------------------------------------------------------------------------
    
    TResult Scene::onUnload()
    {
        // 先释放残留待启动强引用，避免场景卸载后仍强引用脚本
        mPendingStart.clear();

        if (mRootGameObject != nullptr)
        {
            GameObject::destroy(mRootGameObject, this);
            mRootGameObject = nullptr;
            mRootTransform = nullptr;
        }

        detachOwnershipPointers();
        mGameObjects.clear();
        mCameras.clear();
        
        return Resource::onUnload();
    }

    //--------------------------------------------------------------------------

    void Scene::onPostLoad()
    {
        for (const auto &item : mGameObjects)
        {
            if (item.second != nullptr)
            {
                item.second->setScene(this);
            }
        }

        // 设置根节点
        if (mRootGameObjectUUID != UUID::INVALID)
        {
            const auto it = mGameObjects.find(mRootGameObjectUUID);
            if (it != mGameObjects.end())
            {
                mRootGameObject = it->second;
                mRootGameObject->setScene(this);
                // mRootTransform = mRootGameObject->getComponent<Transform3D>();
                mRootTransform = static_cast<Transform3D *>(mRootGameObject->getTransformNode());
            }
        }

        // 设置整棵场景树的层级关系
        for (const auto &item : mGameObjects)
        {
            item.second->setupHierarchy();
        }

        // Camera::onStart 只往 getCurrentScene() 登记。Player 加载时当前场景
        // 还是空的，这里把本场景里的相机登记到 this，渲染管线才能找到它们。
        for (const auto &item : mGameObjects)
        {
            CameraPtr camera = item.second->getComponent<Camera>();
            if (camera != nullptr)
            {
                addCamera(camera.get());
            }
        }

        // 层级 + 组件全部就位后，按 DFS 对整树 Behaviour 同步 Awake → OnEnable，
        // 并投递 pending-start（Start 仍延迟到首帧 update 前）。此时兄弟组件与
        // 父子层级均已就绪，脚本 onAwake 内 getComponent 可靠（见设计文档 §4.2 路径1）
        awakeHierarchy(mRootGameObject);
    }

    //--------------------------------------------------------------------------

    void Scene::onPostInit()
    {
#if defined (T3D_EDITOR)
        T3D_EDITOR_SCENE.setRuntimeScene(this);
#endif
    }

    //--------------------------------------------------------------------------

    TResult Scene::addGameObject(GameObject *go)
    {
        if (go == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Game Object is nullptr !");
            return T3D_ERR_INVALID_PARAM;
        }

        const UUID &uuid = go->getUUID();
        if (uuid == UUID::INVALID)
        {
            return T3D_ERR_INVALID_ID;
        }

        auto existing = mGameObjects.find(uuid);
        if (existing != mGameObjects.end())
        {
            if (existing->second.get() == go)
            {
                go->setScene(this);
                return T3D_OK;
            }
            return T3D_ERR_DUPLICATED_ITEM;
        }

        auto rval = mGameObjects.emplace(uuid, go);
        if (!rval.second)
        {
            return T3D_ERR_DUPLICATED_ITEM;
        }

        go->setScene(this);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Scene::removeGameObject(GameObject *go)
    {
        if (go == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        auto it = mGameObjects.find(go->getUUID());
        if (it == mGameObjects.end() || it->second.get() != go)
        {
            return T3D_ERR_NOT_FOUND;
        }

        if (go->getScene() == this)
        {
            go->setScene(nullptr);
        }
        mGameObjects.erase(it);
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------

    TResult Scene::removeGameObject(const UUID &uuid)
    {
        auto it = mGameObjects.find(uuid);
        if (it != mGameObjects.end())
        {
            if (it->second != nullptr && it->second->getScene() == this)
            {
                it->second->setScene(nullptr);
            }
            mGameObjects.erase(it);
        }
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------

    void Scene::onAddComponentForLoadingResource(Component *component)
    {
        // Geometry（含 SkinnedGeometry）要加载 mesh；Skybox 要按 MaterialUUID 加载材质
        const RTTRType type = component->get_type();
        if (type == RTTRType::get<Geometry>() || type.is_derived_from<Geometry>()
            || type == RTTRType::get<Skybox>())
        {
            mNeedToLoadResourceComponents.emplace(component);
        }
    }

    //--------------------------------------------------------------------------

#if defined (T3D_EDITOR)
    //--------------------------------------------------------------------------

    struct Scene::SubtreeRemovalHandle::Impl
    {
        Scene *scene {nullptr};
        uint64_t token {0};
        uint64_t safepointEpoch {0};

        GameObjectPtr root {nullptr};
        TransformNode *originalParent {nullptr};
        size_t originalChildIndex {0};

        TArray<GameObjectPtr> postOrderNodes {};
        TArray<GameObjectPtr> registeredNodes {};
        TArray<Camera*> detachedCameras {};

        struct PendingStartEntry
        {
            BehaviourPtr behaviour {nullptr};
            size_t index {0};
        };
        TArray<PendingStartEntry> detachedPendingStarts {};
    };

    //--------------------------------------------------------------------------

    Scene::SubtreeRemovalHandle::~SubtreeRemovalHandle()
    {
        if (mImpl != nullptr)
        {
            if (mImpl->scene != nullptr)
            {
                TResult ret = mImpl->scene->restoreDetachedSubtree(*this);
                if (T3D_FAILED(ret))
                {
                    T3D_LOG_ERROR(LOG_TAG_RESOURCE,
                        "SubtreeRemovalHandle destroyed without finalize/restore and auto-restore failed (err=%d) !",
                        static_cast<int32_t>(ret));
                    delete mImpl;
                    mImpl = nullptr;
                }
            }
            else
            {
                delete mImpl;
                mImpl = nullptr;
            }
        }
    }

    //--------------------------------------------------------------------------

    Scene::SubtreeRemovalHandle::SubtreeRemovalHandle(SubtreeRemovalHandle &&other) noexcept
        : mImpl(other.mImpl)
    {
        other.mImpl = nullptr;
    }

    //--------------------------------------------------------------------------

    Scene::SubtreeRemovalHandle &Scene::SubtreeRemovalHandle::operator=(SubtreeRemovalHandle &&other) noexcept
    {
        if (this != &other)
        {
            if (mImpl != nullptr)
            {
                if (mImpl->scene != nullptr)
                {
                    TResult ret = mImpl->scene->restoreDetachedSubtree(*this);
                    if (T3D_FAILED(ret))
                    {
                        T3D_LOG_ERROR(LOG_TAG_RESOURCE,
                            "SubtreeRemovalHandle overwritten without finalize/restore and auto-restore failed (err=%d) !",
                            static_cast<int32_t>(ret));
                        delete mImpl;
                        mImpl = nullptr;
                    }
                }
                else
                {
                    delete mImpl;
                    mImpl = nullptr;
                }
            }
            mImpl = other.mImpl;
            other.mImpl = nullptr;
        }
        return *this;
    }

    //--------------------------------------------------------------------------

    ObjectRegistrationState Scene::getGameObjectRegistrationState(const UUID &uuid) const
    {
        if (uuid == UUID::INVALID)
        {
            return ObjectRegistrationState::kAvailable;
        }

        if (GameObject::isGameObjectUUIDWaitingDestroy(uuid))
        {
            return ObjectRegistrationState::kWaitingDestroy;
        }

        if (mGameObjects.find(uuid) != mGameObjects.end())
        {
            return ObjectRegistrationState::kRegistered;
        }

        return ObjectRegistrationState::kAvailable;
    }

    //--------------------------------------------------------------------------

    TResult Scene::createDetachedNode(const String &name, const UUID &uuid, GameObjectPtr &out) const
    {
        out = nullptr;

        if (uuid == UUID::INVALID)
        {
            return T3D_ERR_INVALID_ID;
        }

        const ObjectRegistrationState state = getGameObjectRegistrationState(uuid);
        if (state == ObjectRegistrationState::kWaitingDestroy)
        {
            return T3D_ERR_OBJ_WAITING_DESTROY;
        }
        if (state == ObjectRegistrationState::kRegistered)
        {
            return T3D_ERR_DUPLICATED_ITEM;
        }

        out = T3D_NEW GameObject(name, uuid, false);
        return (out != nullptr) ? T3D_OK : T3D_ERR_FAIL;
    }

    //--------------------------------------------------------------------------

    TResult Scene::finishAttachment(const TArray<GameObject*> &nodes, bool *outNeedsCameraRebind)
    {
        if (outNeedsCameraRebind != nullptr)
        {
            *outNeedsCameraRebind = false;
        }

        if (nodes.empty())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TUnorderedMap<UUID, GameObject*, UUIDHash, UUIDEqual> batchIds;
        TArray<GameObject*> toRegister;

        for (GameObject *go : nodes)
        {
            if (go == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }

            const UUID &uuid = go->getUUID();
            if (uuid == UUID::INVALID)
            {
                return T3D_ERR_INVALID_ID;
            }

            auto dup = batchIds.emplace(uuid, go);
            if (!dup.second)
            {
                return T3D_ERR_DUPLICATED_ITEM;
            }

            if (GameObject::isGameObjectUUIDWaitingDestroy(uuid))
            {
                return T3D_ERR_OBJ_WAITING_DESTROY;
            }

            auto existing = mGameObjects.find(uuid);
            if (existing != mGameObjects.end())
            {
                if (existing->second.get() != go)
                {
                    return T3D_ERR_DUPLICATED_ITEM;
                }
            }
            else
            {
                if (go->getScene() != nullptr && go->getScene() != this)
                {
                    return T3D_ERR_INVALID_PARAM;
                }
                toRegister.push_back(go);
            }
        }

        // 先登记本批次新增的节点（记录列表以便失败回滚）
        TArray<GameObject*> newlyRegistered;
        newlyRegistered.reserve(toRegister.size());
        for (GameObject *go : toRegister)
        {
            TResult regRet = addGameObject(go);
            if (T3D_FAILED(regRet))
            {
                for (auto it = newlyRegistered.rbegin(); it != newlyRegistered.rend(); ++it)
                {
                    removeGameObject(*it);
                }
                return regRet;
            }
            newlyRegistered.push_back(go);
        }

        // 批量完成组件登记与受控启动
        TResult compRet = GameObject::finishAttachmentBatch(nodes, this, outNeedsCameraRebind);
        if (T3D_FAILED(compRet))
        {
            for (auto it = newlyRegistered.rbegin(); it != newlyRegistered.rend(); ++it)
            {
                removeGameObject(*it);
            }
            return compRet;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Scene::discardAttachment(const TArray<GameObject*> &nodes)
    {
        GameObject::ActiveSyncScope suppress;

        for (GameObject *go : nodes)
        {
            if (go == nullptr)
            {
                continue;
            }

            TransformNode *tn = go->getTransformNode();
            if (tn != nullptr)
            {
                if (tn->getParent() != nullptr)
                {
                    tn->removeFromParent();
                }
                tn->removeAllChildren();
            }

            go->discardAllDetachedAttachments();

            if (go->getScene() == this && mGameObjects.find(go->getUUID()) == mGameObjects.end())
            {
                go->setScene(nullptr);
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Scene::detachSubtree(GameObject *root, SubtreeRemovalHandle &out)
    {
        if (out.isValid())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (root == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (root == mRootGameObject.get())
        {
            return T3D_ERR_NOT_SUPPORT;
        }

        if (root->getScene() != this)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TransformNode *rootNode = root->getTransformNode();
        if (rootNode == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (rootNode == mRootTransform.get())
        {
            return T3D_ERR_NOT_SUPPORT;
        }

        TransformNode *parentNode = rootNode->getParent();
        int32_t childIndex = -1;
        if (parentNode != nullptr)
        {
            childIndex = parentNode->indexOfChild(rootNode);
            if (childIndex < 0)
            {
                return T3D_ERR_NOT_FOUND;
            }
        }

        // 后序收集整棵子树（子节点优先），并验证节点归属
        TArray<GameObjectPtr> postOrder;
        bool allValid = true;
        rootNode->reverseVisitAll([this, &postOrder, &allValid](int32_t depth, TransformNode *n)
        {
            GameObject *go = (n != nullptr) ? n->getGameObject() : nullptr;
            if (go == nullptr || go == mRootGameObject.get()
                || (go->getScene() != nullptr && go->getScene() != this))
            {
                allValid = false;
                return;
            }
            postOrder.emplace_back(go);
        });

        if (!allValid || postOrder.empty())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        SubtreeRemovalHandle::Impl *impl = new SubtreeRemovalHandle::Impl();
        impl->scene = this;
        impl->token = ++GameObject::msNextHandleToken;
        impl->safepointEpoch = GameObject::msSafepointEpoch;
        impl->root = root;
        impl->originalParent = parentNode;
        impl->originalChildIndex = (childIndex >= 0) ? static_cast<size_t>(childIndex) : 0;
        impl->postOrderNodes = std::move(postOrder);

        {
            GameObject::ActiveSyncScope suppress;

            if (parentNode != nullptr)
            {
                if (!parentNode->removeChild(rootNode))
                {
                    delete impl;
                    return T3D_ERR_FAIL;
                }
            }

            // 摘除场景节点表、相机表和待 Start 队列（暂不销毁，不调 invokeDisable / unregister）
            for (const GameObjectPtr &go : impl->postOrderNodes)
            {
                const auto &allComps = go->getAllComponents();
                for (const auto &citem : allComps)
                {
                    Component *comp = citem.second.get();
                    if (comp == nullptr)
                    {
                        continue;
                    }

                    if (Behaviour *b = comp->asBehaviour())
                    {
                        size_t pendingIdx = 0;
                        if (removePendingStart(b, &pendingIdx))
                        {
                            impl->detachedPendingStarts.push_back({b, pendingIdx});
                        }
                    }

                    if (Camera *cam = dynamic_cast<Camera*>(comp))
                    {
                        if (cam->getRegisteredScene() == this && T3D_SUCCEEDED(removeCamera(cam)))
                        {
                            impl->detachedCameras.push_back(cam);
                        }
                    }
                }

                auto git = mGameObjects.find(go->getUUID());
                if (git != mGameObjects.end() && git->second.get() == go.get())
                {
                    impl->registeredNodes.push_back(go);
                    removeGameObject(go.get());
                }
                else if (go->getScene() == this)
                {
                    go->setScene(nullptr);
                }
            }
        }

        out.mImpl = impl;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Scene::restoreDetachedSubtree(SubtreeRemovalHandle &handle)
    {
        if (handle.mImpl == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        SubtreeRemovalHandle::Impl *impl = handle.mImpl;
        if (impl->scene != this || impl->safepointEpoch != GameObject::msSafepointEpoch)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        // 先全量校验：所有节点 UUID 无冲突、未在待销毁，原父节点仍有效
        for (const GameObjectPtr &go : impl->registeredNodes)
        {
            const ObjectRegistrationState state = getGameObjectRegistrationState(go->getUUID());
            if (state == ObjectRegistrationState::kWaitingDestroy)
            {
                return T3D_ERR_OBJ_WAITING_DESTROY;
            }
            if (state == ObjectRegistrationState::kRegistered)
            {
                return T3D_ERR_DUPLICATED_ITEM;
            }
        }

        if (impl->originalParent != nullptr)
        {
            if (impl->originalChildIndex > impl->originalParent->getChildrenCount())
            {
                return T3D_ERR_OBJ_RECOVERY_FAILED;
            }
        }

        {
            GameObject::ActiveSyncScope suppress;

            TArray<GameObject*> restoredNodes;
            for (const GameObjectPtr &go : impl->registeredNodes)
            {
                TResult ret = addGameObject(go.get());
                if (T3D_FAILED(ret))
                {
                    for (auto it = restoredNodes.rbegin(); it != restoredNodes.rend(); ++it)
                    {
                        removeGameObject(*it);
                    }
                    return T3D_ERR_OBJ_RECOVERY_FAILED;
                }
                restoredNodes.push_back(go.get());
            }

            for (const GameObjectPtr &go : impl->postOrderNodes)
            {
                if (go->getScene() == nullptr)
                {
                    go->setScene(this);
                }
            }

            if (impl->originalParent != nullptr)
            {
                TransformNode *rootNode = impl->root->getTransformNode();
                TResult insRet = impl->originalParent->insertChildAt(rootNode, impl->originalChildIndex);
                if (T3D_FAILED(insRet))
                {
                    for (auto it = restoredNodes.rbegin(); it != restoredNodes.rend(); ++it)
                    {
                        removeGameObject(*it);
                    }
                    return T3D_ERR_OBJ_RECOVERY_FAILED;
                }
            }

            for (Camera *cam : impl->detachedCameras)
            {
                addCamera(cam);
            }

            // 逆序恢复待 Start 原位，保持相对顺序
            for (auto it = impl->detachedPendingStarts.rbegin(); it != impl->detachedPendingStarts.rend(); ++it)
            {
                insertPendingStartAt(it->behaviour.get(), it->index);
            }
        }

        delete impl;
        handle.mImpl = nullptr;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Scene::finalizeSubtreeRemoval(SubtreeRemovalHandle &handle)
    {
        if (handle.mImpl == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        SubtreeRemovalHandle::Impl *impl = handle.mImpl;
        if (impl->scene != this || impl->safepointEpoch != GameObject::msSafepointEpoch)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        {
            GameObject::ActiveSyncScope suppress;
            // 子节点优先、组件先于节点进入延迟销毁队列
            for (const GameObjectPtr &go : impl->postOrderNodes)
            {
                if (go != nullptr)
                {
                    go->removeAllComponents();
                    GameObject::destroyGameObject(go.get(), this);
                }
            }
        }

        delete impl;
        handle.mImpl = nullptr;
        return T3D_OK;
    }

    T3D_INSTANTIATE_SINGLETON(EditorScene)
#endif
}
