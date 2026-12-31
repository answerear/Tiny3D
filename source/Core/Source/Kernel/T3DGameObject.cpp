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


#include "Kernel/T3DGameObject.h"
#include "Serializer/T3DSerializerManager.h"
#include "Resource/T3DMaterialManager.h"
#include "Resource/T3DMaterial.h"
#include "Resource/T3DSkeletalAnimation.h"
#include "Resource/T3DSkinnedMesh.h"
#include "Bound/T3DFrustumBound.h"
#include "Bound/T3DSphereBound.h"
#include "Bound/T3DAabbBound.h"
#include "Bound/T3DCapsuleBound.h"
#include "Component/T3DCamera.h"
#include "Component/T3DRenderable.h"
#include "Component/T3DTransform3D.h"
#include "Component/T3DComponent.h"
#include "Component/T3DBehaviour.h"
#include "Component/T3DGeometry.h"
#include "Component/T3DSkinnedGeometry.h"
#include "Light/T3DLight.h"
#include "Kernel/T3DAgent.h"
#include "Render/T3DRenderPipeline.h"
#include "Resource/T3DMesh.h"
#include "Resource/T3DScene.h"
#include "Resource/T3DSceneManager.h"
#include "bound/T3DBound.h"
#include "T3DErrorDef.h"
#include <algorithm>


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    // 脚本组件是否应在本帧执行：受组件级 enabled 与 Play/Edit 模式约束。
    // 所属 GameObject 的 active 已在 visitActive 遍历层过滤，此处仅补充判定。
    static inline bool behaviourExecutable(Behaviour *b)
    {
        return b->isEnabled() && (T3D_AGENT.isPlaying() || b->executeInEditMode());
    }

    //--------------------------------------------------------------------------

    // Awake / OnEnable / 投递 Start 是否应立即执行。
    // 不看 enabled（与 Unity 一致：禁用脚本仍会 Awake）。
    // standalone 默认 isPlaying == true，此判定恒为真，挂载即 Awake 的语义不变。
    static inline bool shouldInvokeBehaviourLifecycle(Behaviour *b)
    {
        return T3D_AGENT.isPlaying() || b->executeInEditMode();
    }

    //--------------------------------------------------------------------------

// #if defined (T3D_DEBUG)
//     Object *GameObject::acquire()
//     {
//         if (getName() == "Camera")
//         {
//             int a = 0;
//         }
//         return Object::acquire();
//     }
//
//     void GameObject::release()
//     {
//         if (getName() == "Camera")
//         {
//             int a = 0;
//         }
//         Object::release();
//     }
// #endif
    
    //--------------------------------------------------------------------------

    GameObject::WaitingDestroyComponents GameObject::msWaitingDestroyComponents;
    GameObject::WaitingDestroyGameObjects GameObject::msWaitingDestroyGameObjects;
    int32_t GameObject::sSuppressActiveSync = 0;
#if defined(T3D_EDITOR)
    uint64_t GameObject::msSafepointEpoch = 1;
    uint64_t GameObject::msNextHandleToken = 0;
#endif
    // GameObject::GameObjects GameObject::msGameObjects;

    //--------------------------------------------------------------------------

    struct GameObject::ComponentEntryPair
    {
        RTTRType type {RTTRType::get_by_name("")};
        Components::iterator byType;
        ComponentsSet::iterator byName;
    };

    //--------------------------------------------------------------------------

    bool GameObject::isComponentWaitingDestroy(const Component *component)
    {
        if (component == nullptr)
        {
            return false;
        }
        return std::find(msWaitingDestroyComponents.begin(),
            msWaitingDestroyComponents.end(), component) != msWaitingDestroyComponents.end();
    }

    //--------------------------------------------------------------------------

    bool GameObject::isComponentUUIDWaitingDestroy(const UUID &uuid)
    {
        if (uuid == UUID::INVALID)
        {
            return false;
        }
        for (const auto &comp : msWaitingDestroyComponents)
        {
            if (comp != nullptr && comp->getUUID() == uuid)
            {
                return true;
            }
        }
        return false;
    }

    //--------------------------------------------------------------------------

    bool GameObject::isGameObjectUUIDWaitingDestroy(const UUID &uuid)
    {
        if (uuid == UUID::INVALID)
        {
            return false;
        }
        for (const auto &go : msWaitingDestroyGameObjects)
        {
            if (go != nullptr && go->getUUID() == uuid)
            {
                return true;
            }
        }
        return false;
    }

    //--------------------------------------------------------------------------

    size_t GameObject::getWaitingDestroyComponentCount()
    {
        return msWaitingDestroyComponents.size();
    }

    //--------------------------------------------------------------------------

    size_t GameObject::getWaitingDestroyGameObjectCount()
    {
        return msWaitingDestroyGameObjects.size();
    }
    
    //--------------------------------------------------------------------------

    void GameObject::destroyComponent(Component *component)
    {
        if (component == nullptr)
        {
            return;
        }
        auto itr = std::find(msWaitingDestroyComponents.begin(), msWaitingDestroyComponents.end(), component);
        if (itr == msWaitingDestroyComponents.end())
        {
            msWaitingDestroyComponents.emplace_back(component);
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::destroyComponents()
    {
        while (!msWaitingDestroyComponents.empty())
        {
            Component *component = msWaitingDestroyComponents.front();
            Behaviour *b = component->asBehaviour();
            if (b == nullptr || b->wasAwaked())
            {
                component->onDestroy();
            }

            // 注销一律由框架兜底：脚本的 onDestroy 覆盖基类实现时不一定会调
            // Component::onDestroy，漏掉的话组件会一直留在 msComponents 强引用
            // 表里泄漏，而它的类型定义在游戏插件 DLL 里，卸载后就是悬空 vtable
            component->unregister();
            component->setGameObject(nullptr);
            msWaitingDestroyComponents.pop_front();
        }
#if defined(T3D_EDITOR)
        // 每经过一次帧末安全点，推进代次，自动拒绝跨帧复用的暂摘句柄
        ++msSafepointEpoch;
#endif
    }

    //--------------------------------------------------------------------------

    void GameObject::destroyGameObjects()
    {
        while (!msWaitingDestroyGameObjects.empty())
        {
            GameObject *go = msWaitingDestroyGameObjects.front();
            go->onDestroy();
            msWaitingDestroyGameObjects.pop_front();
        }
    }

    //--------------------------------------------------------------------------

    GameObjectPtr GameObject::create(const String &name, bool managed)
    {
        return T3D_NEW GameObject(name, managed);
    }

    //--------------------------------------------------------------------------

    GameObjectPtr GameObject::createWithTransform(const String &name, bool managed)
    {
        GameObjectPtr go = create(name, managed);
        if (go != nullptr)
        {
            go->addComponent<Transform3D>();
        }
        return go;
    }

    //--------------------------------------------------------------------------

    void GameObject::collectHierarchy(GameObject *root, GameObjects &out)
    {
        if (root == nullptr)
        {
            return;
        }

        TransformNode *node = root->getTransformNode();
        if (node != nullptr)
        {
            // 有 TransformNode，通过 visitAll 递归收集整棵子树
            node->visitAll([&out](int32_t depth, TransformNode *n)
            {
                GameObject *go = n->getGameObject();
                out.emplace(go->getUUID(), go);
            });
        }
        else
        {
            // 没有 TransformNode，只收集自身
            out.emplace(root->getUUID(), root);
        }
    }
    
    //--------------------------------------------------------------------------

    GameObjectPtr GameObject::cloneSelf(TemplateInstanceMap *outMap) const
    {
        // 创建新的 GameObject 作为克隆根，拥有独立的 UUID
        GameObjectPtr newGO = create(mName);

        if (outMap != nullptr)
        {
            (*outMap)[getUUID()] = newGO.get();
        }

        // 遍历源 GameObject 上挂载的所有 Component，逐一克隆并挂载到新 GameObject
        auto cloneOne = [&](const RTTRType &type, const ComponentPtr &comp)
        {
            if (comp == nullptr)
            {
                return;
            }

            // 对所有 Component（包括 TransformNode 派生类）统一调用 clone()
            ComponentPtr newComp = comp->clone();
            if (newComp != nullptr)
            {
                if (outMap != nullptr)
                {
                    (*outMap)[comp->getUUID()] = newComp.get();
                }

                bool isTransform = type.is_derived_from<TransformNode>();
                if (isTransform && newGO->mTransformNode != nullptr)
                {
                    return;
                }

                newComp->setGameObject(newGO);
                newGO->mComponents.emplace(type, newComp);
                newGO->mComponentObjects.emplace(type.get_name(), newComp);
#if defined(T3D_EDITOR)
                newGO->mComponentOrder.push_back(newComp.get());
#endif
                newGO->putUpdatingQueue(type, newComp);

                // 若是 TransformNode 派生类，赋值 mTransformNode，与 addComponent 路径保持一致
                if (isTransform)
                {
                    newGO->mTransformNode = static_cast<TransformNode*>(newComp.get());
                }

                // 内置组件保持原「克隆即 onStart」；Behaviour 待所有组件就位后统一 Awake/Start
                if (newComp->asBehaviour() == nullptr)
                {
                    newComp->onStart();
                }
            }
        };

#if defined(T3D_EDITOR)
        if (!mComponentOrder.empty())
        {
            for (Component *ordered : mComponentOrder)
            {
                if (ordered != nullptr)
                {
                    cloneOne(ordered->get_type(), ordered);
                }
            }
        }
        else
#endif
        {
            for (const auto &item : mComponents)
            {
                cloneOne(item.first, item.second);
            }
        }

        // 所有组件就位后，对本对象上的 Behaviour 统一 Awake + OnEnable + 投递 Start，
        // 使脚本 onAwake 时可可靠访问兄弟组件（对齐实例化语义，见设计文档 §10-5）
        Scene *targetScene = (newGO->mScene != nullptr)
            ? newGO->mScene
            : T3D_SCENE_MGR.getCurrentScene().get();
        newGO->awakeBehaviours(targetScene);

        return newGO;
    }

    //--------------------------------------------------------------------------

    GameObjectPtr GameObject::clone(TemplateInstanceMap *outMap) const
    {
        // 克隆当前节点自身（不含子节点）
        GameObjectPtr newGO = cloneSelf(outMap);

        // 使用 child_begin()/child_end() 迭代器递归克隆子节点，建立新树的父子关系
        TransformNode *myNode = getTransformNode();
        if (myNode != nullptr)
        {
            TransformNode *newNode = newGO->getTransformNode();
            for (auto it = myNode->child_begin(); it != myNode->child_end(); ++it)
            {
                TransformNode *srcChildNode = it->get();
                GameObjectPtr childClone = srcChildNode->getGameObject()->clone(outMap);
                if (childClone != nullptr && newNode != nullptr)
                {
                    TransformNode *childNode = childClone->getTransformNode();
                    if (childNode != nullptr)
                    {
                        newNode->addChild(childNode);
                    }
                }
            }
        }

        return newGO;
    }

    //--------------------------------------------------------------------------

    GameObjectPtr GameObject::createWithMesh(const String &name, Mesh *mesh, Geometry *&geometry, TransformNode *parent, bool managed)
    {
        if (mesh->getType() != Resource::Type::kMesh && mesh->getType() != Resource::Type::kSkinnedMesh)
        {
            return nullptr;
        }
        
        GameObjectPtr go = createWithTransform(name, managed);

        // 必须在骨骼填充之前先挂到父节点：SkinnedGeometry::populateAllChildren 会把克隆
        // 出的骨骼根作为兄弟节点挂到本节点的父节点下，仅当本节点已有父节点时才会挂接。
        // 若此时游离（无父节点），骨骼子树将不在场景树中，销毁时遍历不到而泄漏。
        if (parent != nullptr)
        {
            TransformNode *node = go->getTransformNode();
            if (node != nullptr)
            {
                parent->addChild(node);
            }
        }
        
        GeometryPtr geo = nullptr;
        
        if (mesh->getType() == Resource::Type::kMesh)
        {
            geo = go->addComponent<Geometry>();
        }
        else if (mesh->getType() == Resource::Type::kSkinnedMesh)
        {
            geo = go->addComponent<SkinnedGeometry>();
        }
        
        StringArray enableKeywrods;
        enableKeywrods.push_back("");
        StringArray disableKeywords;
        int32_t i = 0;
        for (auto submesh : mesh->getSubMeshes())
        {
            Material *material = static_cast<Material *>(T3D_MATERIAL_MGR.getResource(submesh.second->getMaterialUUID()));
            T3D_ASSERT(material != nullptr);
            TResult ret = material->switchKeywords(enableKeywrods, disableKeywords);
            T3D_ASSERT(T3D_SUCCEEDED(ret));
            if (i == 0)
            {
                geo->setMeshObject(mesh, submesh.second);
            }
            i++;
        }
        
        if (mesh->getType() == Resource::Type::kSkinnedMesh)
        {
            SkinnedMesh *skinnedMesh = static_cast<SkinnedMesh*>(mesh);
            T3D_ASSERT(skinnedMesh != nullptr);
            SkeletalAnimation *skeletalAni = skinnedMesh->getSkeletalAnimation();
            T3D_ASSERT(skeletalAni != nullptr);
            const AnimationClips &clips = skeletalAni->getAnimationClips();
            T3D_ASSERT(!clips.empty());
            const String &clipName = clips.begin()->first;
            SkinnedGeometry *skinnedGeometry = smart_pointer_cast<SkinnedGeometry>(geo);
            skinnedGeometry->populateAllChildren();
            skinnedGeometry->setDefaultClipName(clipName);
            T3D_ASSERT(skinnedGeometry != nullptr);
        }

        // 若尚无任何 Bound 组件，则用 mesh 的包围体种子播种一个，并作为渲染剔除包围体。
        // 一旦已有 Bound（例如预制体带出），则以组件为准，此处跳过。
        seedBoundFromMesh(go, mesh, geo);
        
        geometry = geo;
        
        return go;
    }

    //--------------------------------------------------------------------------

    BoundPtr GameObject::seedBoundFromMesh(GameObject *go, Mesh *mesh, Geometry *geometry)
    {
        if (go == nullptr || mesh == nullptr)
        {
            return nullptr;
        }

        Bound::Type type = mesh->getBoundSeedType();
        if (type == Bound::Type::NONE)
        {
            return nullptr;
        }

        if (!go->getComponents<Bound>().empty())
        {
            // 已有 Bound 组件，以组件为准
            return nullptr;
        }

        const Vector3 &a = mesh->getBoundSeedA();
        const Vector3 &b = mesh->getBoundSeedB();
        Real radius = mesh->getBoundSeedRadius();

        BoundPtr bound = nullptr;

        switch (type)
        {
        case Bound::Type::SPHERE:
            {
                SphereBoundPtr sphere = go->addComponent<SphereBound>();
                if (sphere != nullptr)
                {
                    sphere->setParams(a, radius);
                    bound = sphere;
                }
            }
            break;
        case Bound::Type::AABB:
            {
                AabbBoundPtr aabb = go->addComponent<AabbBound>();
                if (aabb != nullptr)
                {
                    aabb->setParams(a.x(), b.x(), a.y(), b.y(), a.z(), b.z());
                    bound = aabb;
                }
            }
            break;
        case Bound::Type::CAPSULE:
            {
                CapsuleBoundPtr capsule = go->addComponent<CapsuleBound>();
                if (capsule != nullptr)
                {
                    capsule->setParams(a, b, radius);
                    bound = capsule;
                }
            }
            break;
        default:
            break;
        }

        if (bound != nullptr && geometry != nullptr)
        {
            geometry->setRenderBound(bound);
        }

        return bound;
    }

    //--------------------------------------------------------------------------

    void GameObject::initUpdateSlots()
    {
        mUpdateComponents.clear();
        const ComponentSettings &settings = T3D_AGENT.getSettings().componentSettins;
        int32_t i = 0;
        for (auto it = settings.updateOrders.begin(); it != settings.updateOrders.end(); ++it, ++i)
        {
            mUpdateComponents.emplace(i, ComponentList());
        }
    }

    //--------------------------------------------------------------------------

    GameObject::GameObject(const String &name, bool managed)
        : mName(name)
    {
        mUUID = UUID::generate();
        initUpdateSlots();

        if (managed && T3D_SCENE_MGR.getCurrentScene() != nullptr)
        {
            // msGameObjects.emplace(mUUID, this);
            T3D_SCENE_MGR.getCurrentScene()->addGameObject(this);
        }
    }

#if defined(T3D_EDITOR)
    //--------------------------------------------------------------------------

    GameObject::GameObject(const String &name, const UUID &uuid, bool managed)
        : mUUID(uuid)
        , mName(name)
    {
        initUpdateSlots();

        if (managed && T3D_SCENE_MGR.getCurrentScene() != nullptr)
        {
            T3D_SCENE_MGR.getCurrentScene()->addGameObject(this);
        }
    }
#endif

    //--------------------------------------------------------------------------

    void GameObject::update()
    {
        TransformNodePtr node = getComponent<TransformNode>();
        if (node != nullptr)
        {
            node->visitActive([](int32_t depth, TransformNode *node)
            {
                GameObject *go = node->getGameObject();
                go->onUpdate();
                // node->onUpdate();
                //
                // GameObject *go = node->getGameObject();
                // for (auto component : go->getComponents<Component>())
                // {
                //     if (component != node)
                //     {
                //         component->onUpdate();
                //     }
                // }
            });
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::onUpdate()
    {
        for (auto item : mUpdateComponents)
        {
            for (auto component : item.second)
            {
                Behaviour *b = component->asBehaviour();
                if (b == nullptr || behaviourExecutable(b))
                {
                    component->onUpdate();
                }
            }
        }

        for (auto item : mUpdateComponents2)
        {
            Behaviour *b = item.second->asBehaviour();
            if (b == nullptr || behaviourExecutable(b))
            {
                item.second->onUpdate();
            }
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::onLateUpdate()
    {
        for (auto item : mUpdateComponents)
        {
            for (auto component : item.second)
            {
                Behaviour *b = component->asBehaviour();
                if (b != nullptr && behaviourExecutable(b))
                {
                    b->onLateUpdate();
                }
            }
        }

        for (auto item : mUpdateComponents2)
        {
            Behaviour *b = item.second->asBehaviour();
            if (b != nullptr && behaviourExecutable(b))
            {
                b->onLateUpdate();
            }
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::onFixedUpdate()
    {
        for (auto item : mUpdateComponents)
        {
            for (auto component : item.second)
            {
                Behaviour *b = component->asBehaviour();
                if (b != nullptr && behaviourExecutable(b))
                {
                    b->onFixedUpdate();
                }
            }
        }

        for (auto item : mUpdateComponents2)
        {
            Behaviour *b = item.second->asBehaviour();
            if (b != nullptr && behaviourExecutable(b))
            {
                b->onFixedUpdate();
            }
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::lateUpdate()
    {
        TransformNodePtr node = getComponent<TransformNode>();
        if (node != nullptr)
        {
            node->visitActive([](int32_t depth, TransformNode *node)
            {
                node->getGameObject()->onLateUpdate();
            });
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::fixedUpdate()
    {
        TransformNodePtr node = getComponent<TransformNode>();
        if (node != nullptr)
        {
            node->visitActive([](int32_t depth, TransformNode *node)
            {
                node->getGameObject()->onFixedUpdate();
            });
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::tryAwakeBehaviour(Behaviour *b, Scene *targetScene)
    {
        if (b == nullptr || !shouldInvokeBehaviourLifecycle(b))
        {
            return;
        }

#if defined(T3D_EDITOR)
        if (b->isRegistrationDeferred()
            || std::find(mDeferredComponents.begin(), mDeferredComponents.end(), b) != mDeferredComponents.end())
        {
            return;
        }
#endif

        if (!isActiveInHierarchy())
        {
            return;
        }

        b->invokeAwake();
        b->refreshActiveState();

        Scene *scene = (targetScene != nullptr)
            ? targetScene
            : ((mScene != nullptr) ? mScene : T3D_SCENE_MGR.getCurrentScene().get());
        if (scene != nullptr)
        {
            scene->enqueuePendingStart(b);
        }
        else
        {
            b->invokeStart();
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::awakeBehaviours(Scene *scene)
    {
        if (!isActiveInHierarchy())
        {
            return;
        }

        // 第一趟：本对象所有 Behaviour 同步 Awake（此刻兄弟组件已就位）
        for (const auto &item : mComponents)
        {
            Behaviour *b = item.second->asBehaviour();
#if defined(T3D_EDITOR)
            if (b != nullptr && (b->isRegistrationDeferred()
                || std::find(mDeferredComponents.begin(), mDeferredComponents.end(), b) != mDeferredComponents.end()))
            {
                continue;
            }
#endif
            if (b != nullptr && shouldInvokeBehaviourLifecycle(b))
            {
                b->invokeAwake();
            }
        }

        // 第二趟：Awake 完成后补发 OnEnable，并投递 pending-start（Start 延迟）
        for (const auto &item : mComponents)
        {
            Behaviour *b = item.second->asBehaviour();
#if defined(T3D_EDITOR)
            if (b != nullptr && (b->isRegistrationDeferred()
                || std::find(mDeferredComponents.begin(), mDeferredComponents.end(), b) != mDeferredComponents.end()))
            {
                continue;
            }
#endif
            if (b != nullptr && shouldInvokeBehaviourLifecycle(b))
            {
                b->refreshActiveState();
                if (scene != nullptr)
                {
                    scene->enqueuePendingStart(b);
                }
                else
                {
                    b->invokeStart();
                }
            }
        }
    }

    //--------------------------------------------------------------------------

    bool GameObject::isActiveInHierarchy() const
    {
        if (!mIsActive)
        {
            return false;
        }

        TransformNode *node = (mTransformNode != nullptr)
            ? mTransformNode->getParent() : nullptr;

        while (node != nullptr)
        {
            const GameObject * const go = node->getGameObject();

            if (go != nullptr && !go->isActive())
            {
                return false;
            }

            node = node->getParent();
        }

        return true;
    }

    //--------------------------------------------------------------------------

    GameObject::ActiveSyncScope::ActiveSyncScope()
    {
        ++sSuppressActiveSync;
    }

    //--------------------------------------------------------------------------

    GameObject::ActiveSyncScope::~ActiveSyncScope()
    {
        --sSuppressActiveSync;
    }

    //--------------------------------------------------------------------------

    void GameObject::setActive(bool active)
    {
        if (mIsActive == active)
        {
            return;
        }

        mIsActive = active;
        syncHierarchyActiveState();
    }

    //--------------------------------------------------------------------------

    void GameObject::syncBehavioursActiveState()
    {
        if (isActiveInHierarchy())
        {
            for (const auto &item : mComponents)
            {
                tryAwakeBehaviour(item.second->asBehaviour());
            }
        }
        else
        {
            for (const auto &item : mComponents)
            {
                Behaviour *b = item.second->asBehaviour();
                if (b != nullptr)
                {
#if defined(T3D_EDITOR)
                    if (b->isRegistrationDeferred()
                        || std::find(mDeferredComponents.begin(), mDeferredComponents.end(), b) != mDeferredComponents.end())
                    {
                        continue;
                    }
#endif
                    b->refreshActiveState();
                }
            }
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::syncHierarchyActiveState()
    {
        if (sSuppressActiveSync > 0)
        {
            return;
        }

        TransformNode *node = getTransformNode();
        if (node != nullptr)
        {
            node->visitAll([](int32_t depth, TransformNode *n)
            {
                GameObject *go = n->getGameObject();
                if (go != nullptr)
                {
                    go->syncBehavioursActiveState();
                }
            });
        }
        else
        {
            syncBehavioursActiveState();
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::frustumCulling(Camera *camera, RenderPipeline *pipeline) const
    {
        TransformNodePtr node = getComponent<TransformNode>();
        if (node != nullptr && camera != nullptr)
        {
            GameObject *camGO = camera->getGameObject();
            FrustumBound *frustum = (camGO != nullptr) ? camGO->getComponent<FrustumBound>() : nullptr;
            if (frustum != nullptr && !frustum->isEnabled())
            {
                frustum = nullptr;
            }

            node->visitActive([](int32_t depth, TransformNode *node, Camera *camera, FrustumBound *frustum, RenderPipeline *pipeline)
            {
                GameObject *go = node->getGameObject();
                if ((camera->getCullingMask() & go->getCameraMask()) == 0)
                {
                    return;
                }
                Renderable *renderable = go->getComponent<Renderable>();
                if (renderable != nullptr && renderable->isEnabled())
                {
                    if (frustum == nullptr)
                    {
                        // 相机没有视锥或视锥组件已禁用，不剔除，直接提交
                        pipeline->addRenderable(camera, renderable);
                        return;
                    }

                    // 剔除以“种子播种出来的渲染包围体”为准；未设置则回退到首个启用的 Bound 组件
                    Bound *bound = renderable->getRenderBound();
                    if (bound == nullptr)
                    {
                        const auto bounds = go->getComponents<Bound>();
                        for (const auto &candidate : bounds)
                        {
                            if (candidate != nullptr && candidate->isEnabled())
                            {
                                bound = candidate.get();
                                break;
                            }
                        }
                    }

                    if (bound == nullptr || !bound->isEnabled())
                    {
                        // 没有有效包围盒（含显式 renderBound 被禁用），不剔除，直接渲染
                        pipeline->addRenderable(camera, renderable);
                    }
                    else
                    {
                        // 有有效包围盒，根据包围盒与视锥体相交测试决定是否提交
                        if (frustum->test(bound))
                        {
                            pipeline->addRenderable(camera, renderable);
                        }
                    }
                }
            },
            camera, frustum, pipeline);
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::setupLights(RenderPipeline *pipeline) const
    {
        TransformNodePtr node = getComponent<TransformNode>();
        if (node != nullptr)
        {
            node->visitActive([](int32_t depth, TransformNode *node, RenderPipeline *pipeline)
            {
                GameObject *go = node->getGameObject();
                Light *light = go->getComponent<Light>();
                if (light != nullptr && light->isEnabled())
                {
                    pipeline->addLight(light);
                }
            }, pipeline);
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::destroy(GameObject *gameObject)
    {
        if (gameObject == nullptr)
        {
            return;
        }
        destroy(gameObject, gameObject->mScene);
    }

    //--------------------------------------------------------------------------

    void GameObject::destroy(GameObject *gameObject, Scene *scene)
    {
        if (gameObject == nullptr)
        {
            return;
        }

        ActiveSyncScope suppress;

        TransformNodePtr node = gameObject->getComponent<TransformNode>();
        if (node != nullptr)
        {
            node->reverseVisitAll([scene](int32_t depth, TransformNode *n)
            {
                GameObject *go = n->getGameObject();
                if (go != nullptr)
                {
                    go->removeAllComponents();
                    destroyGameObject(go, scene != nullptr ? scene : go->mScene);
                }
            });
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::destroyGameObject(GameObject *gameObject, Scene *scene)
    {
        if (gameObject == nullptr)
        {
            return;
        }

        auto itr = std::find(msWaitingDestroyGameObjects.begin(), msWaitingDestroyGameObjects.end(), gameObject);
        if (itr == msWaitingDestroyGameObjects.end())
        {
            msWaitingDestroyGameObjects.emplace_back(gameObject);
            // 仅从对象实际所属 Scene 移除；无所属场景的模板对象不触碰当前活动场景
            Scene *targetScene = (scene != nullptr) ? scene : gameObject->mScene;
            if (targetScene != nullptr)
            {
                targetScene->removeGameObject(gameObject);
            }
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::onDestroy()
    {
        
    }

    //--------------------------------------------------------------------------

    void GameObject::setupHierarchy()
    {
        TransformNode *node = getComponent<TransformNode>();
        T3D_ASSERT(node != nullptr);
        node->setupHierarchy();
    }
    
    //--------------------------------------------------------------------------

    bool GameObject::resolveUpdateSlotRule(const RTTRType &type, int32_t &outPresetSlot, String &outFallbackKey) const
    {
        const ComponentSettings &settings = T3D_AGENT.getSettings().componentSettins;
        const String typeName = type.get_name().to_string();

        int32_t i = 0;
        int32_t behaviourSlot = -1;
        for (auto it = settings.updateOrders.begin(); it != settings.updateOrders.end(); ++it, ++i)
        {
            if (*it == "Behaviour")
            {
                behaviourSlot = i;
            }

            if (*it == typeName)
            {
                outPresetSlot = i;
                outFallbackKey.clear();
                return true;
            }
        }

        if (behaviourSlot >= 0 && type.is_derived_from<Behaviour>())
        {
            outPresetSlot = behaviourSlot;
            outFallbackKey.clear();
            return true;
        }

        outPresetSlot = -1;
        outFallbackKey = typeName;
        return false;
    }

    //--------------------------------------------------------------------------

    void GameObject::putUpdatingQueue(const RTTRType &type, Component *component)
    {
        int32_t presetSlot = -1;
        String fallbackKey;
        if (resolveUpdateSlotRule(type, presetSlot, fallbackKey))
        {
            auto itUpdate = mUpdateComponents.find(presetSlot);
            T3D_ASSERT(itUpdate != mUpdateComponents.end());
            if (itUpdate != mUpdateComponents.end())
            {
                itUpdate->second.emplace_back(component);
                return;
            }
        }

        // 不在预设序列里的组件，放入按类名排序的回退更新队列
        mUpdateComponents2.emplace(type.get_name().to_string(), component);
    }

    //--------------------------------------------------------------------------

    void GameObject::eraseUpdatingQueue(Component *component)
    {
        // 按指针在两处队列中扫描并清除全部匹配项，确保彻底无残留
        for (auto &item : mUpdateComponents)
        {
            ComponentList &components = item.second;
            for (auto itr = components.begin(); itr != components.end(); )
            {
                if (*itr == component)
                {
                    itr = components.erase(itr);
                }
                else
                {
                    ++itr;
                }
            }
        }

        for (auto itr = mUpdateComponents2.begin(); itr != mUpdateComponents2.end(); )
        {
            if (itr->second == component)
            {
                itr = mUpdateComponents2.erase(itr);
            }
            else
            {
                ++itr;
            }
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::unlinkComponentReferences(Component *component)
    {
        unlinkComponentReferences(component, nullptr);
    }

    //--------------------------------------------------------------------------

    void GameObject::unlinkComponentReferences(Component *component, TArray<Renderable*> *outUnlinked)
    {
        // 遍历同宿主上全部 Renderable，断开所有指向该 Bound 的裸指针引用，避免残留野指针
        for (const auto &item : mComponents)
        {
            Component *sibling = item.second.get();
            if (sibling == nullptr || sibling == component)
            {
                continue;
            }

            if (Renderable *renderable = dynamic_cast<Renderable*>(sibling))
            {
                if (renderable->getRenderBound() == component)
                {
                    if (outUnlinked != nullptr)
                    {
                        outUnlinked->push_back(renderable);
                    }
                    renderable->setRenderBound(nullptr);
                }
            }
        }
    }

    //--------------------------------------------------------------------------

    bool GameObject::findComponentEntries(const Component *target, ComponentEntryPair &out)
    {
        if (target == nullptr)
        {
            return false;
        }

        const RTTRType type = target->get_type();
        const String typeName = type.get_name().to_string();

        auto findUnique = [target](auto &table, const auto &key)
        {
            auto range = table.equal_range(key);
            auto hit = table.end();
            for (auto it = range.first; it != range.second; ++it)
            {
                if (it->second.get() != target)
                {
                    continue;
                }
                if (hit != table.end())
                {
                    // 同一实例重复登记
                    return table.end();
                }
                hit = it;
            }
            return hit;
        };

        auto byType = findUnique(mComponents, type);
        auto byName = findUnique(mComponentObjects, typeName);
        if (byType == mComponents.end() || byName == mComponentObjects.end())
        {
            return false;
        }

        out.type = type;
        out.byType = byType;
        out.byName = byName;
        return true;
    }

    //--------------------------------------------------------------------------

    void GameObject::setupComponents()
    {
        // 工具态（关闭生命周期回调）：只做纯数据反序列化，不建立组件->宿主的反向
        // 强引用(setGameObject)，避免 GameObject 与 Component 之间的智能指针循环引用
        // ——离线场景（如 BundleBuilder）不经显式销毁流程，建了环就无人断链而泄漏；
        // 同时不跑 onStart（无渲染设备的离线环境不需要，且部分组件 onStart 依赖运行
        // 时资源）。序列化输出只依赖 mComponentObjects，与这些运行时接线无关。
        const bool wire = T3D_SERIALIZER_MGR.isInvokeLifecycleCallbacks();

        mComponents.clear();
        for (auto &slot : mUpdateComponents)
        {
            slot.second.clear();
        }
        mUpdateComponents2.clear();
#if defined(T3D_EDITOR)
        mComponentOrder.clear();
        mDeferredComponents.clear();
#endif

        // 按稳定类型名和 UUID 建立确定性顺序（旧磁盘数据不带显式顺序）
        struct OrderedEntry
        {
            String typeName;
            String uuidStr;
            RTTRType type {RTTRType::get_by_name("")};
            ComponentPtr comp;
        };
        TArray<OrderedEntry> ordered;
        ordered.reserve(mComponentObjects.size());
        for (const auto &item : mComponentObjects)
        {
            if (item.second == nullptr)
            {
                continue;
            }
            OrderedEntry e;
            e.typeName = item.first;
            e.uuidStr = item.second->getUUID().toString();
            e.type = RTTRType::get_by_name(item.first);
            e.comp = item.second;
            ordered.push_back(std::move(e));
        }

        std::sort(ordered.begin(), ordered.end(), [](const OrderedEntry &a, const OrderedEntry &b)
        {
            if (a.typeName != b.typeName)
            {
                return a.typeName < b.typeName;
            }
            return a.uuidStr < b.uuidStr;
        });

        for (const auto &entry : ordered)
        {
            mComponents.emplace(entry.type, entry.comp);
#if defined(T3D_EDITOR)
            mComponentOrder.push_back(entry.comp.get());
#endif
            if (wire)
            {
                entry.comp->setGameObject(this);
            }
            putUpdatingQueue(entry.type, entry.comp);

            // 内置组件保持原「就位即 onStart」行为；Behaviour 的 Awake/Start
            // 改由 Scene::onPostLoad 在整树 setupHierarchy 之后统一触发，
            // 保证 Awake 时兄弟组件 + 父子层级都已就位（见设计文档 §4.2 / §10-3）。
            if (wire && entry.comp->asBehaviour() == nullptr)
            {
                entry.comp->onStart();
            }
        }
    }

    //--------------------------------------------------------------------------

    void GameObject::setupTransformNode()
    {
        for (const auto &item : mComponentObjects)
        {
            if (mTransformNode == nullptr)
            {
                RTTRType type = RTTRType::get_by_name(item.first);
                if (type.is_derived_from<TransformNode>())
                {
                    mTransformNode = smart_pointer_cast<TransformNode>(item.second);
                    break;
                }
            }
        }
    }

    //--------------------------------------------------------------------------
    
    ComponentPtr GameObject::addComponent(const RTTRType &type)
    {
        ComponentPtr component;
        
        do
        {
            if (!type.is_derived_from<Component>())
            {
                // 不是 Component 子类，无法创建 component
                break;
            }

            bool isDerivedFromTransformNode = type.is_derived_from<TransformNode>();
            if (isDerivedFromTransformNode && mTransformNode != nullptr)
            {
                // transform node 子类，不能重复添加
                break;
            }

            TArray<rttr::argument> args;
            UUID uuid = UUID::generate();
            args.push_back(uuid);
            rttr::variant var = type.create(args);
            bool ok = false;
            Component *comp = var.convert<Component*>(&ok);
            if (!ok || comp == nullptr)
            {
                break;
            }

            if (comp->hasRegistrationConflict())
            {
                delete comp;
                break;
            }

            component = comp;
            component->setGameObject(this);

            // 放入组件对象表里
            mComponents.emplace(type, component);
            mComponentObjects.emplace(type.get_name(), component);
#if defined(T3D_EDITOR)
            mComponentOrder.push_back(component.get());
#endif

            if (isDerivedFromTransformNode)
            {
                mTransformNode = static_cast<TransformNode*>(comp);
            }

            // 放入组件更新队列
            putUpdatingQueue(type, component);

            Behaviour *b = component->asBehaviour();
            if (b != nullptr)
            {
                // 脚本组件：单加语义与 Unity 一致——此刻尚未添加的兄弟组件本就拿不到。
                // 仅在播放态（或 executeInEditMode）且 activeInHierarchy 时 Awake。
                tryAwakeBehaviour(b);
            }
            else
            {
                // 内置组件保持原路径：addComponent 即 onStart
                component->onStart();
            }
        } while (false);

        return component;
    }

    //--------------------------------------------------------------------------

    void GameObject::removeAllComponents()
    {
        Scene *ownerScene = (mScene != nullptr) ? mScene : T3D_SCENE_MGR.getCurrentScene().get();

        for (auto itr = mComponents.begin(); itr != mComponents.end(); ++itr)
        {
            // 销毁前对已 Awake 且处于运行态的 Behaviour 补发 onDisable（配对 onEnable）
            Behaviour *b = itr->second->asBehaviour();
            if (b != nullptr)
            {
                if (ownerScene != nullptr)
                {
                    ownerScene->removePendingStart(b);
                }
                if (b->wasAwaked())
                {
                    b->invokeDisable();
                }
            }
            destroyComponent(itr->second);
        }

        mComponents.clear();
        mComponentObjects.clear();
#if defined(T3D_EDITOR)
        mComponentOrder.clear();
        mDeferredComponents.clear();
#endif
        mUpdateComponents.clear();
        mUpdateComponents2.clear();

        mTransformNode = nullptr;
    }

    //--------------------------------------------------------------------------

    TResult GameObject::removeComponent(Component *instance)
    {
        if (instance == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (instance->getGameObject() != this)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (instance == mTransformNode)
        {
            // 单删入口拒绝移除必需的 TransformNode；整对象销毁路径走 removeAllComponents
            return T3D_ERR_NOT_SUPPORT;
        }

        ComponentEntryPair entries;
        if (!findComponentEntries(instance, entries))
        {
            return T3D_ERR_NOT_FOUND;
        }

        ComponentPtr holder = entries.byType->second;

        Behaviour *b = holder->asBehaviour();
        if (b != nullptr)
        {
            Scene *ownerScene = (mScene != nullptr) ? mScene : T3D_SCENE_MGR.getCurrentScene().get();
            if (ownerScene != nullptr)
            {
                ownerScene->removePendingStart(b);
            }
            if (b->wasAwaked())
            {
                b->invokeDisable();
            }
        }

        // 更新队列与兄弟组件都用裸指针引用它，销毁前必须先断开，
        // 否则组件被释放后下一帧就会踩到野指针
        eraseUpdatingQueue(holder.get());
        unlinkComponentReferences(holder.get());

        destroyComponent(holder.get());
        mComponents.erase(entries.byType);
        mComponentObjects.erase(entries.byName);

#if defined(T3D_EDITOR)
        mComponentOrder.erase(
            std::remove(mComponentOrder.begin(), mComponentOrder.end(), holder.get()),
            mComponentOrder.end());
        mDeferredComponents.erase(
            std::remove(mDeferredComponents.begin(), mDeferredComponents.end(), holder.get()),
            mDeferredComponents.end());
#endif

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GameObject::removeComponent(const RTTRType &type)
    {
        auto itr = mComponents.find(type);
        if (itr == mComponents.end())
        {
            return T3D_ERR_NOT_FOUND;
        }

        return removeComponent(itr->second.get());
    }

    //--------------------------------------------------------------------------

    TResult GameObject::removeComponents(const RTTRType &type)
    {
        auto range = mComponents.equal_range(type);
        if (range.first == range.second)
        {
            return T3D_ERR_NOT_FOUND;
        }

        // 先收集目标实例再逐个通过精确实例移除，避免迭代失效和双表错删
        TArray<ComponentPtr> targets;
        for (auto itr = range.first; itr != range.second; ++itr)
        {
            targets.push_back(itr->second);
        }

        for (const ComponentPtr &comp : targets)
        {
            TResult ret = removeComponent(comp.get());
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    ComponentPtr GameObject::getComponent(const RTTRType &type) const
    {
        ComponentPtr component;

        do
        {
            bool found = false;
            auto itr = mComponents.find(type);
            if (itr == mComponents.end())
            {
                // 没找到，找所有子类
                for (auto t : type.get_derived_classes())
                {
                    auto it = mComponents.find(t);
                    if (it != mComponents.end())
                    {
                        itr = it;
                        found = true;
                        break;
                    }
                }
            }
            else
            {
                found = true;
            }

            if (!found)
            {
                break;
            }
            
            component = itr->second;
        } while (false);

        return component;
    }

    //--------------------------------------------------------------------------

    // TArray<ComponentPtr> GameObject::getComponents(const RTTRType &type) const
    // {
    //     TArray<ComponentPtr> components;
    //     
    //     auto range = mComponents.equal_range(type);
    //     for (auto itr = range.first; itr != range.second; ++itr)
    //     {
    //         components.emplace_back(itr->second);
    //     }
    //
    //     return components;
    // }

    //--------------------------------------------------------------------------

#if defined(T3D_EDITOR)
    //--------------------------------------------------------------------------

    struct GameObject::RemovalHandle::Impl
    {
        GameObject *owner {nullptr};
        uint64_t token {0};
        uint64_t safepointEpoch {0};

        ComponentPtr component {nullptr};
        RTTRType type {RTTRType::get_by_name("")};
        String typeName {};
        size_t componentIndex {0};

        UpdateSlotKind slotKind {UpdateSlotKind::kPresetSlot};
        int32_t presetSlotKey {-1};
        String fallbackSlotKey {};
        size_t indexInSlot {0};

        TArray<Renderable*> unlinkedRenderables {};

        bool hadPendingStart {false};
        Scene *pendingStartScene {nullptr};
        size_t pendingStartIndex {0};

        bool wasDeferred {false};
        Scene *cameraRegisteredScene {nullptr};
    };

    //--------------------------------------------------------------------------

    // 句柄未能复挂时，若组件已不在宿主上，按确认删除路径释放暂存，避免登记表残留
    void GameObject::abandonDetachedRemoval(GameObject::RemovalHandle::Impl *impl)
    {
        if (impl == nullptr)
        {
            return;
        }

        Component *comp = impl->component.get();
        if (comp != nullptr)
        {
            bool stillAttached = false;
            if (impl->owner != nullptr)
            {
                const auto &all = impl->owner->getAllComponents();
                for (auto it = all.begin(); it != all.end(); ++it)
                {
                    if (it->second.get() == comp)
                    {
                        stillAttached = true;
                        break;
                    }
                }
            }

            if (!stillAttached)
            {
                if (Behaviour *b = comp->asBehaviour())
                {
                    if (b->wasAwaked())
                    {
                        b->invokeDisable();
                    }
                }
                GameObject::destroyComponent(comp);
            }
        }

        delete impl;
    }

    //--------------------------------------------------------------------------

    GameObject::RemovalHandle::~RemovalHandle()
    {
        if (mImpl != nullptr)
        {
            if (mImpl->owner != nullptr)
            {
                TResult ret = mImpl->owner->restoreDetached(*this);
                if (T3D_FAILED(ret))
                {
                    T3D_LOG_ERROR(LOG_TAG_ENGINE,
                        "GameObject::RemovalHandle destroyed without finalize/restore and auto-restore failed (err=%d) !",
                        static_cast<int32_t>(ret));
                    GameObject::abandonDetachedRemoval(mImpl);
                    mImpl = nullptr;
                }
            }
            else
            {
                GameObject::abandonDetachedRemoval(mImpl);
                mImpl = nullptr;
            }
        }
    }

    //--------------------------------------------------------------------------

    GameObject::RemovalHandle::RemovalHandle(RemovalHandle &&other) noexcept
        : mImpl(other.mImpl)
    {
        other.mImpl = nullptr;
    }

    //--------------------------------------------------------------------------

    GameObject::RemovalHandle &GameObject::RemovalHandle::operator=(RemovalHandle &&other) noexcept
    {
        if (this != &other)
        {
            if (mImpl != nullptr)
            {
                if (mImpl->owner != nullptr)
                {
                    TResult ret = mImpl->owner->restoreDetached(*this);
                    if (T3D_FAILED(ret))
                    {
                        T3D_LOG_ERROR(LOG_TAG_ENGINE,
                            "GameObject::RemovalHandle overwritten without finalize/restore and auto-restore failed (err=%d) !",
                            static_cast<int32_t>(ret));
                        GameObject::abandonDetachedRemoval(mImpl);
                        mImpl = nullptr;
                    }
                }
                else
                {
                    GameObject::abandonDetachedRemoval(mImpl);
                    mImpl = nullptr;
                }
            }
            mImpl = other.mImpl;
            other.mImpl = nullptr;
        }
        return *this;
    }

    //--------------------------------------------------------------------------

    TResult GameObject::readComponentLayout(TArray<ComponentLayoutEntry> &out) const
    {
        out.clear();
        out.reserve(mComponentOrder.size());

        for (size_t i = 0; i < mComponentOrder.size(); ++i)
        {
            Component *comp = mComponentOrder[i];
            if (comp == nullptr)
            {
                return T3D_ERR_FAIL;
            }

            ComponentLayoutEntry entry;
            entry.componentId = comp->getUUID();
            entry.componentIndex = i;

            bool foundInQueue = false;
            for (const auto &slot : mUpdateComponents)
            {
                size_t idx = 0;
                for (Component *c : slot.second)
                {
                    if (c == comp)
                    {
                        entry.slotKind = UpdateSlotKind::kPresetSlot;
                        entry.presetSlotKey = slot.first;
                        entry.indexInSlot = idx;
                        foundInQueue = true;
                        break;
                    }
                    ++idx;
                }
                if (foundInQueue)
                {
                    break;
                }
            }

            if (!foundInQueue)
            {
                const String typeName = comp->get_type().get_name().to_string();
                auto range = mUpdateComponents2.equal_range(typeName);
                size_t idx = 0;
                for (auto it = range.first; it != range.second; ++it, ++idx)
                {
                    if (it->second == comp)
                    {
                        entry.slotKind = UpdateSlotKind::kFallbackMultimap;
                        entry.fallbackSlotKey = typeName;
                        entry.indexInSlot = idx;
                        foundInQueue = true;
                        break;
                    }
                }
            }

            if (!foundInQueue)
            {
                return T3D_ERR_NOT_FOUND;
            }

            out.push_back(std::move(entry));
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GameObject::resolveComponent(const UUID &id, Component *&out) const
    {
        out = nullptr;

        if (id == UUID::INVALID)
        {
            return T3D_ERR_INVALID_ID;
        }

        if (isComponentUUIDWaitingDestroy(id))
        {
            return T3D_ERR_OBJ_WAITING_DESTROY;
        }

        Component *matched = nullptr;
        for (const auto &item : mComponents)
        {
            if (item.second != nullptr && item.second->getUUID() == id)
            {
                if (matched != nullptr)
                {
                    return T3D_ERR_DUPLICATED_ITEM;
                }
                matched = item.second.get();
            }
        }

        if (matched == nullptr)
        {
            return T3D_ERR_NOT_FOUND;
        }

        if (matched->getGameObject() != this)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        // 校验另一张序列化组件表也存在唯一匹配项
        const String typeName = matched->get_type().get_name().to_string();
        auto range = mComponentObjects.equal_range(typeName);
        size_t nameHits = 0;
        for (auto it = range.first; it != range.second; ++it)
        {
            if (it->second.get() == matched)
            {
                ++nameHits;
            }
        }
        if (nameHits != 1)
        {
            return T3D_ERR_FAIL;
        }

        if (!matched->isRegistrationDeferred() && !matched->isRegisteredInstance())
        {
            return T3D_ERR_FAIL;
        }

        out = matched;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GameObject::detachComponent(Component *instance, RemovalHandle &out)
    {
        if (out.isValid())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (instance == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (instance->getGameObject() != this)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (instance == mTransformNode)
        {
            return T3D_ERR_NOT_SUPPORT;
        }

        ComponentEntryPair entries;
        if (!findComponentEntries(instance, entries))
        {
            return T3D_ERR_NOT_FOUND;
        }

        // 查找组件显示顺序位置
        auto orderIt = std::find(mComponentOrder.begin(), mComponentOrder.end(), instance);
        if (orderIt == mComponentOrder.end())
        {
            return T3D_ERR_NOT_FOUND;
        }
        const size_t componentIndex = static_cast<size_t>(std::distance(mComponentOrder.begin(), orderIt));

        // 查找并校验更新槽唯一位置
        bool foundInQueue = false;
        UpdateSlotKind slotKind = UpdateSlotKind::kPresetSlot;
        int32_t presetSlotKey = -1;
        String fallbackSlotKey;
        size_t indexInSlot = 0;

        for (const auto &slot : mUpdateComponents)
        {
            size_t idx = 0;
            for (Component *c : slot.second)
            {
                if (c == instance)
                {
                    if (foundInQueue)
                    {
                        return T3D_ERR_DUPLICATED_ITEM;
                    }
                    foundInQueue = true;
                    slotKind = UpdateSlotKind::kPresetSlot;
                    presetSlotKey = slot.first;
                    indexInSlot = idx;
                }
                ++idx;
            }
        }

        const String typeName = entries.type.get_name().to_string();
        auto fbRange = mUpdateComponents2.equal_range(typeName);
        size_t fbIdx = 0;
        for (auto it = fbRange.first; it != fbRange.second; ++it, ++fbIdx)
        {
            if (it->second == instance)
            {
                if (foundInQueue)
                {
                    return T3D_ERR_DUPLICATED_ITEM;
                }
                foundInQueue = true;
                slotKind = UpdateSlotKind::kFallbackMultimap;
                fallbackSlotKey = typeName;
                indexInSlot = fbIdx;
            }
        }

        if (!foundInQueue)
        {
            return T3D_ERR_NOT_FOUND;
        }

        RemovalHandle::Impl *impl = new RemovalHandle::Impl();
        impl->owner = this;
        impl->token = ++msNextHandleToken;
        impl->safepointEpoch = msSafepointEpoch;
        impl->component = entries.byType->second;
        impl->type = entries.type;
        impl->typeName = typeName;
        impl->componentIndex = componentIndex;
        impl->slotKind = slotKind;
        impl->presetSlotKey = presetSlotKey;
        impl->fallbackSlotKey = fallbackSlotKey;
        impl->indexInSlot = indexInSlot;

        // 暂摘：不派发 invokeDisable / onDestroy / unregister
        eraseUpdatingQueue(instance);
        unlinkComponentReferences(instance, &impl->unlinkedRenderables);

        if (Behaviour *b = instance->asBehaviour())
        {
            Scene *ownerScene = (mScene != nullptr) ? mScene : T3D_SCENE_MGR.getCurrentScene().get();
            if (ownerScene != nullptr)
            {
                size_t pIdx = 0;
                if (ownerScene->removePendingStart(b, &pIdx))
                {
                    impl->hadPendingStart = true;
                    impl->pendingStartScene = ownerScene;
                    impl->pendingStartIndex = pIdx;
                }
            }
        }

        if (Camera *cam = dynamic_cast<Camera*>(instance))
        {
            Scene *regScene = cam->getRegisteredScene();
            if (regScene != nullptr && T3D_SUCCEEDED(regScene->removeCamera(cam)))
            {
                impl->cameraRegisteredScene = regScene;
            }
        }

        auto defIt = std::find(mDeferredComponents.begin(), mDeferredComponents.end(), instance);
        if (defIt != mDeferredComponents.end())
        {
            impl->wasDeferred = true;
            mDeferredComponents.erase(defIt);
        }

        mComponents.erase(entries.byType);
        mComponentObjects.erase(entries.byName);
        mComponentOrder.erase(orderIt);

        out.mImpl = impl;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GameObject::restoreDetached(RemovalHandle &handle)
    {
        if (handle.mImpl == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        RemovalHandle::Impl *impl = handle.mImpl;
        if (impl->owner != this || impl->safepointEpoch != msSafepointEpoch || impl->component == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        Component *comp = impl->component.get();

        // 确认原组件尚未被重新挂载，且槽位仍然兼容
        for (const auto &item : mComponents)
        {
            if (item.second.get() == comp)
            {
                return T3D_ERR_DUPLICATED_ITEM;
            }
        }

        if (impl->type.is_derived_from<TransformNode>() && mTransformNode != nullptr)
        {
            return T3D_ERR_DUPLICATED_ITEM;
        }

        if (impl->slotKind == UpdateSlotKind::kPresetSlot)
        {
            if (mUpdateComponents.find(impl->presetSlotKey) == mUpdateComponents.end())
            {
                return T3D_ERR_OBJ_RECOVERY_FAILED;
            }
        }

        // 复挂到双表与显示顺序表
        mComponents.emplace(impl->type, impl->component);
        mComponentObjects.emplace(impl->typeName, impl->component);

        const size_t insertOrderIdx = (impl->componentIndex <= mComponentOrder.size())
            ? impl->componentIndex : mComponentOrder.size();
        mComponentOrder.insert(mComponentOrder.begin() + static_cast<ptrdiff_t>(insertOrderIdx), comp);

        // 复挂到原更新槽原位
        if (impl->slotKind == UpdateSlotKind::kPresetSlot)
        {
            ComponentList &list = mUpdateComponents.at(impl->presetSlotKey);
            auto pos = list.begin();
            const size_t clamped = (impl->indexInSlot <= list.size()) ? impl->indexInSlot : list.size();
            std::advance(pos, clamped);
            list.insert(pos, comp);
        }
        else
        {
            // 按 key 收集当前同类型表项，精确插入到 indexInSlot 后重建该 key 范围
            TArray<Component*> sameKey;
            auto range = mUpdateComponents2.equal_range(impl->fallbackSlotKey);
            for (auto it = range.first; it != range.second; ++it)
            {
                sameKey.push_back(it->second);
            }
            mUpdateComponents2.erase(range.first, range.second);
            const size_t clamped = (impl->indexInSlot <= sameKey.size()) ? impl->indexInSlot : sameKey.size();
            sameKey.insert(sameKey.begin() + static_cast<ptrdiff_t>(clamped), comp);
            for (Component *c : sameKey)
            {
                mUpdateComponents2.emplace(impl->fallbackSlotKey, c);
            }
        }

        // 恢复原 Bound 连接
        if (Bound *bound = dynamic_cast<Bound*>(comp))
        {
            for (Renderable *renderable : impl->unlinkedRenderables)
            {
                if (renderable != nullptr && renderable->getGameObject() == this)
                {
                    renderable->setRenderBound(bound);
                }
            }
        }

        // 恢复待 Start（不重跑 Awake）
        if (impl->hadPendingStart && impl->pendingStartScene != nullptr)
        {
            if (Behaviour *b = comp->asBehaviour())
            {
                impl->pendingStartScene->insertPendingStartAt(b, impl->pendingStartIndex);
            }
        }

        // 恢复 Camera 场景登记
        if (impl->cameraRegisteredScene != nullptr)
        {
            if (Camera *cam = dynamic_cast<Camera*>(comp))
            {
                impl->cameraRegisteredScene->addCamera(cam);
            }
        }

        if (impl->wasDeferred)
        {
            mDeferredComponents.push_back(comp);
        }

        delete impl;
        handle.mImpl = nullptr;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GameObject::finalizeRemoval(RemovalHandle &handle)
    {
        if (handle.mImpl == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        RemovalHandle::Impl *impl = handle.mImpl;
        if (impl->owner != this || impl->safepointEpoch != msSafepointEpoch || impl->component == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        ComponentPtr comp = impl->component;

        if (Behaviour *b = comp->asBehaviour())
        {
            if (b->wasAwaked())
            {
                b->invokeDisable();
            }
        }

        destroyComponent(comp.get());

        delete impl;
        handle.mImpl = nullptr;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GameObject::createDetachedComponent(const RTTRType &type, const UUID &uuid, ComponentPtr &out) const
    {
        out = nullptr;

        if (!type.is_valid() || !type.is_derived_from<Component>())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (uuid == UUID::INVALID)
        {
            return T3D_ERR_INVALID_ID;
        }

        const ObjectRegistrationState state = Component::getRegistrationState(uuid);
        if (state == ObjectRegistrationState::kWaitingDestroy)
        {
            return T3D_ERR_OBJ_WAITING_DESTROY;
        }
        if (state == ObjectRegistrationState::kRegistered)
        {
            return T3D_ERR_DUPLICATED_ITEM;
        }

        // 在本次构造期间延迟登记 msComponents，防止未提交对象污染全局表
        Component::DeferredRegistrationScope deferredScope(uuid);

        TArray<rttr::argument> args;
        args.push_back(uuid);
        rttr::variant var = type.create(args);
        if (!var.is_valid())
        {
            return T3D_ERR_NOT_SUPPORT;
        }

        bool ok = false;
        Component *comp = var.convert<Component*>(&ok);
        if (!ok || comp == nullptr)
        {
            return T3D_ERR_NOT_SUPPORT;
        }

        if (comp->getUUID() != uuid || comp->hasRegistrationConflict())
        {
            comp->unregister();
            delete comp;
            return T3D_ERR_FAIL;
        }

        out = comp;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GameObject::attachComponent(Component *component, const ComponentAttachSpec *spec, bool deferLifecycle)
    {
        if (component == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        if (component->getGameObject() != nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        const UUID &uuid = component->getUUID();
        if (uuid == UUID::INVALID)
        {
            return T3D_ERR_INVALID_ID;
        }

        if (isComponentUUIDWaitingDestroy(uuid))
        {
            return T3D_ERR_OBJ_WAITING_DESTROY;
        }

        // 检查本对象内部是否已有同 UUID 组件
        for (const auto &item : mComponents)
        {
            if (item.second != nullptr && item.second->getUUID() == uuid)
            {
                return T3D_ERR_DUPLICATED_ITEM;
            }
        }

        // 若当前尚未登记，确保全局表也不被异实例占用
        if (component->isRegistrationDeferred())
        {
            if (Component::getRegistrationState(uuid) != ObjectRegistrationState::kAvailable)
            {
                return T3D_ERR_DUPLICATED_ITEM;
            }
        }

        const RTTRType type = component->get_type();
        if (!type.is_valid() || !type.is_derived_from<Component>())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        const bool isTransform = type.is_derived_from<TransformNode>();
        if (isTransform && mTransformNode != nullptr)
        {
            return T3D_ERR_DUPLICATED_ITEM;
        }

        // 校验组件顺序下标（允许 kAppendIndex 或 [0, size]）
        size_t targetOrderIndex = mComponentOrder.size();
        if (spec != nullptr && spec->componentIndex != ComponentAttachSpec::kAppendIndex)
        {
            if (spec->componentIndex > mComponentOrder.size())
            {
                return T3D_ERR_OUT_OF_BOUND;
            }
            targetOrderIndex = spec->componentIndex;
        }

        // 校验更新槽规则与可选槽提示的兼容性
        int32_t presetSlot = -1;
        String fallbackKey;
        const bool usesPreset = resolveUpdateSlotRule(type, presetSlot, fallbackKey);

        if (usesPreset && mUpdateComponents.find(presetSlot) == mUpdateComponents.end())
        {
            return T3D_ERR_NOT_SUPPORT;
        }

        size_t targetSlotIndex = ComponentAttachSpec::kAppendIndex;
        if (spec != nullptr && spec->hasSlotHint)
        {
            if (usesPreset)
            {
                if (spec->slotKind != UpdateSlotKind::kPresetSlot || spec->presetSlotKey != presetSlot)
                {
                    return T3D_ERR_NOT_SUPPORT;
                }
                const size_t slotSize = mUpdateComponents.at(presetSlot).size();
                if (spec->indexInSlot != ComponentAttachSpec::kAppendIndex && spec->indexInSlot > slotSize)
                {
                    return T3D_ERR_OUT_OF_BOUND;
                }
                targetSlotIndex = spec->indexInSlot;
            }
            else
            {
                if (spec->slotKind != UpdateSlotKind::kFallbackMultimap || spec->fallbackSlotKey != fallbackKey)
                {
                    return T3D_ERR_NOT_SUPPORT;
                }
                auto range = mUpdateComponents2.equal_range(fallbackKey);
                const size_t rangeSize = static_cast<size_t>(std::distance(range.first, range.second));
                if (spec->indexInSlot != ComponentAttachSpec::kAppendIndex && spec->indexInSlot > rangeSize)
                {
                    return T3D_ERR_OUT_OF_BOUND;
                }
                targetSlotIndex = spec->indexInSlot;
            }
        }

        // 全部预检通过后再写入容器
        ComponentPtr holder(component);
        component->setGameObject(this);
        mComponents.emplace(type, holder);
        mComponentObjects.emplace(type.get_name().to_string(), holder);
        mComponentOrder.insert(mComponentOrder.begin() + static_cast<ptrdiff_t>(targetOrderIndex), component);

        if (isTransform)
        {
            mTransformNode = static_cast<TransformNode*>(component);
        }

        if (usesPreset)
        {
            ComponentList &list = mUpdateComponents.at(presetSlot);
            if (targetSlotIndex == ComponentAttachSpec::kAppendIndex || targetSlotIndex >= list.size())
            {
                list.emplace_back(component);
            }
            else
            {
                auto pos = list.begin();
                std::advance(pos, targetSlotIndex);
                list.insert(pos, component);
            }
        }
        else
        {
            if (targetSlotIndex == ComponentAttachSpec::kAppendIndex)
            {
                mUpdateComponents2.emplace(fallbackKey, component);
            }
            else
            {
                TArray<Component*> sameKey;
                auto range = mUpdateComponents2.equal_range(fallbackKey);
                for (auto it = range.first; it != range.second; ++it)
                {
                    sameKey.push_back(it->second);
                }
                mUpdateComponents2.erase(range.first, range.second);
                sameKey.insert(sameKey.begin() + static_cast<ptrdiff_t>(targetSlotIndex), component);
                for (Component *c : sameKey)
                {
                    mUpdateComponents2.emplace(fallbackKey, c);
                }
            }
        }

        mDeferredComponents.push_back(component);

        if (!deferLifecycle)
        {
            TResult finishRet = finishAttachment(mScene);
            if (T3D_FAILED(finishRet))
            {
                discardAttachment(component);
                return finishRet;
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GameObject::finishAttachment(Scene *scene, bool *outNeedsCameraRebind)
    {
        TArray<GameObject*> single;
        single.push_back(this);
        return finishAttachmentBatch(single, scene != nullptr ? scene : mScene, outNeedsCameraRebind);
    }

    //--------------------------------------------------------------------------

    TResult GameObject::finishAttachmentBatch(const TArray<GameObject*> &nodes, Scene *scene, bool *outNeedsCameraRebind)
    {
        if (outNeedsCameraRebind != nullptr)
        {
            *outNeedsCameraRebind = false;
        }

        // 第一阶段：收集所有待提交的延迟组件并校验批内与全局 UUID 无冲突
        TArray<std::pair<GameObject*, Component*>> pending;
        TUnorderedMap<UUID, Component*, UUIDHash, UUIDEqual> batchCompIds;

        for (GameObject *go : nodes)
        {
            if (go == nullptr)
            {
                return T3D_ERR_INVALID_POINTER;
            }
            for (Component *comp : go->mDeferredComponents)
            {
                if (comp == nullptr)
                {
                    continue;
                }
                const UUID &uuid = comp->getUUID();
                if (uuid == UUID::INVALID)
                {
                    return T3D_ERR_INVALID_ID;
                }
                if (!batchCompIds.emplace(uuid, comp).second)
                {
                    return T3D_ERR_DUPLICATED_ITEM;
                }
                if (isComponentUUIDWaitingDestroy(uuid))
                {
                    return T3D_ERR_OBJ_WAITING_DESTROY;
                }
                if (comp->isRegistrationDeferred())
                {
                    if (Component::getRegistrationState(uuid) != ObjectRegistrationState::kAvailable)
                    {
                        return T3D_ERR_DUPLICATED_ITEM;
                    }
                }
                pending.emplace_back(go, comp);
            }
        }

        // 第二阶段：统一登记到 msComponents（任一失败则全量回滚）
        TArray<Component*> newlyRegistered;
        newlyRegistered.reserve(pending.size());
        for (const auto &pair : pending)
        {
            Component *comp = pair.second;
            if (comp->isRegistrationDeferred())
            {
                TResult regRet = comp->commitDeferredRegistration();
                if (T3D_FAILED(regRet))
                {
                    for (auto it = newlyRegistered.rbegin(); it != newlyRegistered.rend(); ++it)
                    {
                        (*it)->rollbackDeferredRegistration();
                    }
                    return regRet;
                }
                newlyRegistered.push_back(comp);
            }
        }

        // 第三阶段：标记已提交并启动所有非 Behaviour 内置组件（Camera 精确登记到目标 Scene）
        for (GameObject *go : nodes)
        {
            go->mDeferredComponents.clear();
        }

        for (const auto &pair : pending)
        {
            GameObject *go = pair.first;
            Component *comp = pair.second;
            if (comp->asBehaviour() != nullptr)
            {
                continue;
            }

            Scene *targetScene = (scene != nullptr) ? scene : go->mScene;
            if (Camera *cam = dynamic_cast<Camera*>(comp))
            {
                bool needsRebind = false;
                cam->startInScene(targetScene, &needsRebind);
                if (needsRebind && outNeedsCameraRebind != nullptr)
                {
                    *outNeedsCameraRebind = true;
                }
            }
            else
            {
                comp->onStart();
            }
        }

        // 第四阶段：全部节点、层级、登记与内置组件均已就位，再对 Behaviour 统一 Awake → Enable → 投递 Start
        // 保证互引对象在首个回调里即可解析全部依赖
        for (const auto &pair : pending)
        {
            GameObject *go = pair.first;
            Behaviour *b = pair.second->asBehaviour();
            if (b != nullptr && go->isActiveInHierarchy() && shouldInvokeBehaviourLifecycle(b))
            {
                b->invokeAwake();
            }
        }

        for (const auto &pair : pending)
        {
            GameObject *go = pair.first;
            Behaviour *b = pair.second->asBehaviour();
            if (b != nullptr && go->isActiveInHierarchy() && shouldInvokeBehaviourLifecycle(b))
            {
                b->refreshActiveState();
                Scene *targetScene = (scene != nullptr) ? scene : go->mScene;
                if (targetScene != nullptr)
                {
                    targetScene->enqueuePendingStart(b);
                }
                else
                {
                    b->invokeStart();
                }
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GameObject::discardAttachment(Component *component)
    {
        if (component == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        auto defIt = std::find(mDeferredComponents.begin(), mDeferredComponents.end(), component);
        if (defIt == mDeferredComponents.end())
        {
            return T3D_ERR_NOT_FOUND;
        }

        ComponentEntryPair entries;
        if (!findComponentEntries(component, entries))
        {
            return T3D_ERR_NOT_FOUND;
        }

        ComponentPtr holder = entries.byType->second;
        if (holder.get() == mTransformNode)
        {
            mTransformNode = nullptr;
        }

        eraseUpdatingQueue(holder.get());
        unlinkComponentReferences(holder.get());

        mComponents.erase(entries.byType);
        mComponentObjects.erase(entries.byName);
        mComponentOrder.erase(
            std::remove(mComponentOrder.begin(), mComponentOrder.end(), holder.get()),
            mComponentOrder.end());
        mDeferredComponents.erase(defIt);

        holder->setGameObject(nullptr);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void GameObject::discardAllDetachedAttachments()
    {
        TArray<Component*> copy = mDeferredComponents;
        for (auto it = copy.rbegin(); it != copy.rend(); ++it)
        {
            discardAttachment(*it);
        }
        mDeferredComponents.clear();
    }
#endif

    //--------------------------------------------------------------------------
}
