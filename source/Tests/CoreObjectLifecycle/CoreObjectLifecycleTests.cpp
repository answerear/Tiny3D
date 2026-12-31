// Copyright (c) 2024 Answer Wong. MIT License.
#include <Tiny3D.h>
#include <cstdio>
#include <string>
#include <vector>
#if defined(_WIN32) && defined(_DEBUG)
#include <crtdbg.h>
#endif

namespace Tiny3D
{
    namespace LifecycleTests
    {
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "%s:%d: %s failed: %s\n", __FILE__, __LINE__, __func__, #expr); \
    return false; \
} } while (false)

        //----------------------------------------------------------------------
        // 测试用 RTTR 组件与脚本
        //----------------------------------------------------------------------

        struct Counters
        {
            int liveCount {0};
            int awakeCount {0};
            int enableCount {0};
            int startCount {0};
            int updateCount {0};
            int lateUpdateCount {0};
            int fixedUpdateCount {0};
            int disableCount {0};
            int destroyCount {0};
            std::vector<std::string> orderLog;

            void reset()
            {
                awakeCount = enableCount = startCount = updateCount = 0;
                lateUpdateCount = fixedUpdateCount = disableCount = destroyCount = 0;
                orderLog.clear();
            }
        };

        static Counters gCounters;

        class TestScript : public Behaviour
        {
            TRTTI_ENABLE(Behaviour)
        public:
            TestScript() = default;
            explicit TestScript(const UUID &uuid)
                : Behaviour(uuid)
            {
                ++gCounters.liveCount;
            }

            ~TestScript() override
            {
                --gCounters.liveCount;
            }

            String tag {""};
            bool editMode {false};
            bool skipBaseDestroy {false};
            UUID peerGameObjectUUID {UUID::INVALID};
            UUID peerComponentUUID {UUID::INVALID};
            bool peerResolvedInAwake {false};

            bool executeInEditMode() const override { return editMode; }

            void onAwake() override
            {
                ++gCounters.awakeCount;
                gCounters.orderLog.push_back("awake:" + tag);
                if (peerGameObjectUUID != UUID::INVALID && getGameObject() != nullptr)
                {
                    Scene *scene = getGameObject()->getScene();
                    if (scene != nullptr)
                    {
                        GameObject *peerGO = scene->getGameObject(peerGameObjectUUID);
                        if (peerGO != nullptr)
                        {
#if defined(T3D_EDITOR)
                            Component *peerComp = nullptr;
                            if (peerComponentUUID == UUID::INVALID
                                || T3D_SUCCEEDED(peerGO->resolveComponent(peerComponentUUID, peerComp)))
                            {
                                peerResolvedInAwake = true;
                            }
#else
                            peerResolvedInAwake = true;
#endif
                        }
                    }
                }
            }

            void onEnable() override
            {
                ++gCounters.enableCount;
                gCounters.orderLog.push_back("enable:" + tag);
            }

            void onStart() override
            {
                ++gCounters.startCount;
                gCounters.orderLog.push_back("start:" + tag);
            }

            void onUpdate() override
            {
                ++gCounters.updateCount;
                gCounters.orderLog.push_back("update:" + tag);
            }

            void onLateUpdate() override
            {
                ++gCounters.lateUpdateCount;
                gCounters.orderLog.push_back("late:" + tag);
            }

            void onFixedUpdate() override
            {
                ++gCounters.fixedUpdateCount;
                gCounters.orderLog.push_back("fixed:" + tag);
            }

            void onDisable() override
            {
                ++gCounters.disableCount;
                gCounters.orderLog.push_back("disable:" + tag);
            }

            void onDestroy() override
            {
                ++gCounters.destroyCount;
                gCounters.orderLog.push_back("destroy:" + tag);
                if (!skipBaseDestroy)
                {
                    Behaviour::onDestroy();
                }
            }
        };

        // 不在 preset updateOrders 中的回退 multimap 组件
        class FallbackComp : public Component
        {
            TRTTI_ENABLE(Component)
        public:
            FallbackComp() = default;
            explicit FallbackComp(const UUID &uuid)
                : Component(uuid)
            {
                ++gCounters.liveCount;
            }

            ~FallbackComp() override
            {
                --gCounters.liveCount;
            }

            // 测试夹具走公开销毁回调，避免直接调用受保护的 unregister
            void releaseRegistration()
            {
                onDestroy();
            }

            String tag {""};
            int startCount {0};
            int updateCount {0};

            ComponentPtr clone() const override
            {
                SmartPtr<FallbackComp> c = T3D_NEW FallbackComp(UUID::generate());
                c->tag = tag;
                return c;
            }

            void onStart() override
            {
                ++startCount;
                gCounters.orderLog.push_back("fb_start:" + tag);
            }

            void onUpdate() override
            {
                ++updateCount;
                gCounters.orderLog.push_back("fb_update:" + tag);
            }
        };

        // 仅支持默认构造（无 UUID 构造）的组件，用于测试不支持指定身份创建
        class NoUuidCtorComp : public Component
        {
            TRTTI_ENABLE(Component)
        public:
            NoUuidCtorComp() = default;
            ComponentPtr clone() const override { return T3D_NEW NoUuidCtorComp(); }
        };

        // 用于测试多 Renderable 共享同一 Bound 的轻量 Renderable
        class DummyRenderable : public Renderable
        {
            TRTTI_ENABLE(Renderable)
        public:
            DummyRenderable() = default;
            explicit DummyRenderable(const UUID &uuid)
                : Renderable(uuid)
            {
            }

            ComponentPtr clone() const override { return T3D_NEW DummyRenderable(UUID::generate()); }
            Material *getMaterial() override { return nullptr; }
            PrimitiveType getPrimitiveType() const override { return PrimitiveType::kTriangleList; }
            VertexDeclaration *getVertexDeclaration() const override { return nullptr; }
            const VertexBuffers &getVertexBuffers() const override { static VertexBuffers v; return v; }
            IndexBuffer *getIndexBuffer() const override { return nullptr; }
            const VertexStrides &getVertexStrides() const override { static VertexStrides s; return s; }
            const VertexOffsets &getVertexOffsets() const override { static VertexOffsets o; return o; }
        };

        // 通用树节点测试辅助
        struct RawTreeNode : public TreeNode<int, RawTreeNode, RawTreeNode*>
        {
            int key {0};
            explicit RawTreeNode(int k) : key(k) {}
            const int &getKey() const override { return key; }
        };

        static void flushEndFrame()
        {
            GameObject::destroyComponents();
            GameObject::destroyGameObjects();
        }

        static void cleanupScene(ScenePtr &scene)
        {
            if (scene != nullptr)
            {
                if (scene->getRootGameObject() != nullptr)
                {
                    GameObject::destroy(scene->getRootGameObject(), scene);
                }
                scene = nullptr;
            }
            flushEndFrame();
        }

        //----------------------------------------------------------------------
        // T01: TreeNode 通用树修复（空前驱头插、同键异实例、自身挂载、已挂载节点）
        //----------------------------------------------------------------------
        static bool T01_TreeNodeFixes()
        {
            RawTreeNode root(0);
            RawTreeNode a(1), b(2), c(3), dupB(2), orphan(99);

            // 禁止自身挂载
            CHECK(!root.addChild(&root));
            CHECK(!root.insertAfterChild(nullptr, &root));

            // 空前驱头插到空树，设置父指针和迭代器
            CHECK(root.insertAfterChild(nullptr, &b));
            CHECK(b.getParent() == &root);
            CHECK(root.getChildrenCount() == 1);

            // 空前驱头插到非空树 -> [a, b]
            CHECK(root.insertAfterChild(nullptr, &a));
            CHECK(a.getParent() == &root);

            // 中间/尾部前驱插入 -> [a, c, b]
            CHECK(root.insertAfterChild(&a, &c));
            CHECK(c.getParent() == &root);

            // 拒绝已挂载节点、重复键、错误前驱
            CHECK(!root.insertAfterChild(&a, &c));
            CHECK(!root.insertAfterChild(&a, &dupB));
            CHECK(!root.insertAfterChild(&orphan, &dupB));

            std::vector<int> order;
            for (auto it = root.child_begin(); it != root.child_end(); ++it)
            {
                order.push_back((*it)->key);
            }
            CHECK(order.size() == 3 && order[0] == 1 && order[1] == 3 && order[2] == 2);

            // 同键异实例不得误删 b
            CHECK(!root.removeChild(&dupB));
            CHECK(root.getChildrenCount() == 3 && b.getParent() == &root);

            // 精确移除 c 后仅剩 [a, b]
            CHECK(root.removeChild(&c));
            CHECK(c.getParent() == nullptr && root.getChildrenCount() == 2);

            // 子树 removeAllChildren 不应破坏父节点自身在祖父里的关系
            RawTreeNode grand(100), sub(200);
            CHECK(b.addChild(&sub));
            b.removeAllChildren(nullptr, nullptr);
            CHECK(sub.getParent() == nullptr);
            CHECK(b.getParent() == &root);
            // 也验证默认无参 removeAllChildren（内部回调 removeChild + delete）不会触发迭代器失效或破坏 b
            RawTreeNode *heapSub = new RawTreeNode(201);
            CHECK(b.addChild(heapSub));
            b.removeAllChildren();
            CHECK(b.getChildrenCount() == 0);
            CHECK(b.getParent() == &root);
            CHECK(root.removeChild(&b));
            CHECK(root.removeChild(&a));
            CHECK(root.getChildrenCount() == 0);
            (void)grand;
            return true;
        }

        //----------------------------------------------------------------------
        // T02: 同宿主三个同类型 Behaviour 按实例移除中间项 + 非法入参无变更
        //----------------------------------------------------------------------
        static bool T02_ExactComponentRemoval()
        {
            gCounters.reset();
            ScenePtr scene = Scene::create("T02Scene");
            CHECK(scene->init() == T3D_OK);
            T3D_SCENE_MGR.setCurrentScene(scene);
            T3D_AGENT.enterPlayMode();

            GameObjectPtr go = GameObject::createWithTransform("Host");
            GameObjectPtr other = GameObject::createWithTransform("Other");
            scene->getRootTransform()->addChild(go->getTransformNode());
            scene->getRootTransform()->addChild(other->getTransformNode());

            auto a = go->addComponent<TestScript>();
            auto b = go->addComponent<TestScript>();
            auto c = go->addComponent<TestScript>();
            CHECK(a != nullptr && b != nullptr && c != nullptr);
            a->tag = "A"; b->tag = "B"; c->tag = "C";

            // 禁止添加第二个 Transform
            CHECK(go->addComponent<Transform3D>() == nullptr);
            // 禁止单删必需 Transform
            CHECK(go->removeComponent(go->getTransformNode()) == T3D_ERR_NOT_SUPPORT);
            CHECK(go->getTransformNode() != nullptr);
            // 错误宿主拒绝移除且无变更
            CHECK(other->removeComponent(b.get()) == T3D_ERR_INVALID_PARAM);
            CHECK(go->getAllComponents().size() == 4);

            // 按精确实例移除中间项 B
            CHECK(go->removeComponent(b.get()) == T3D_OK);
            CHECK(go->getAllComponents().size() == 3);
            CHECK(go->getComponents<TestScript>().size() == 2);

            // 冲刷待 Start 与更新一帧：只有 A 和 C 收到 Start/Update/Late/Fixed
            gCounters.orderLog.clear();
            scene->flushPendingStart();
            scene->update();
            scene->fixedUpdate();

            auto contains = [](const std::string &needle) {
                for (const auto &s : gCounters.orderLog)
                {
                    if (s == needle) return true;
                }
                return false;
            };
            CHECK(contains("start:A") && contains("start:C") && !contains("start:B"));
            CHECK(contains("update:A") && contains("update:C") && !contains("update:B"));
            CHECK(contains("late:A") && contains("late:C") && !contains("late:B"));
            CHECK(contains("fixed:A") && contains("fixed:C") && !contains("fixed:B"));

            // 帧末销毁 B
            flushEndFrame();
            CHECK(b->getGameObject() == nullptr && !b->isRegisteredInstance());
            CHECK(a->isRegisteredInstance() && c->isRegisteredInstance());

            b = nullptr; a = nullptr; c = nullptr;
            go = nullptr; other = nullptr;
            cleanupScene(scene);
            T3D_SCENE_MGR.setCurrentScene(nullptr);
            flushEndFrame();
            return true;
        }

        //----------------------------------------------------------------------
        // T03: 待 Start、禁用、未 Awake、executeInEditMode、不调基类 onDestroy 的脚本
        //----------------------------------------------------------------------
        static bool T03_BehaviourEdgeCases()
        {
            gCounters.reset();
            ScenePtr scene = Scene::create("T03Scene");
            CHECK(scene->init() == T3D_OK);
            T3D_SCENE_MGR.setCurrentScene(scene);

            // 先测试非播放态：普通脚本不 Awake，executeInEditMode 脚本会 Awake
            T3D_AGENT.exitPlayMode();
            GameObjectPtr go = GameObject::createWithTransform("Host");
            scene->getRootTransform()->addChild(go->getTransformNode());

            auto normalB = go->addComponent<TestScript>();
            normalB->tag = "normal";
            CHECK(gCounters.awakeCount == 0);

            // 未 Awake 脚本删除时不应调用 onDestroy，但框架仍兜底 unregister
            CHECK(go->removeComponent(normalB.get()) == T3D_OK);
            flushEndFrame();
            CHECK(gCounters.destroyCount == 0);
            CHECK(!normalB->isRegisteredInstance() && normalB->getGameObject() == nullptr);
            normalB = nullptr;

            // 播放态：禁用脚本仍会 Awake，不调基类 onDestroy 也会被框架兜底 unregister
            T3D_AGENT.enterPlayMode();
            auto skipBase = go->addComponent<TestScript>();
            skipBase->tag = "skipBase";
            skipBase->skipBaseDestroy = true;
            skipBase->setEnabled(false);

            auto pendingB = go->addComponent<TestScript>();
            pendingB->tag = "pending";
            CHECK(scene->getPendingStartCount() == 2);

            // 重复入队同一待 Start 实例被忽略
            scene->enqueuePendingStart(pendingB.get());
            CHECK(scene->getPendingStartCount() == 2);

            // 移除待 Start 脚本后，冲刷不再对其调 Start
            CHECK(go->removeComponent(pendingB.get()) == T3D_OK);
            CHECK(go->removeComponent(skipBase.get()) == T3D_OK);
            scene->flushPendingStart();
            CHECK(gCounters.startCount == 0);

            flushEndFrame();
            CHECK(!skipBase->isRegisteredInstance());
            CHECK(!pendingB->isRegisteredInstance());

            skipBase = nullptr; pendingB = nullptr; go = nullptr;
            cleanupScene(scene);
            T3D_SCENE_MGR.setCurrentScene(nullptr);
            flushEndFrame();
            return true;
        }

        //----------------------------------------------------------------------
        // T04: 多 Renderable 共享 Bound 断链 + 同 order Camera + 场景登记 + 迟到注销
        //----------------------------------------------------------------------
        static bool T04_BoundCameraSceneAndLateUnregister()
        {
            ScenePtr sceneA = Scene::create("T04SceneA");
            ScenePtr sceneB = Scene::create("T04SceneB");
            CHECK(sceneA->init() == T3D_OK && sceneB->init() == T3D_OK);
            T3D_SCENE_MGR.setCurrentScene(sceneA);

            // 1) 同对象两个 Renderable 共享同一 Bound：删除 Bound 全部断链
            GameObjectPtr go = GameObject::createWithTransform("MultiRenderable");
            sceneA->getRootTransform()->addChild(go->getTransformNode());
            auto r1 = go->addComponent<DummyRenderable>();
            auto r2 = go->addComponent<DummyRenderable>();
            auto bnd = go->addComponent<SphereBound>();
            CHECK(r1 != nullptr && r2 != nullptr && bnd != nullptr);
            r1->setRenderBound(bnd.get());
            r2->setRenderBound(bnd.get());
            CHECK(go->removeComponent(bnd.get()) == T3D_OK);
            CHECK(r1->getRenderBound() == nullptr && r2->getRenderBound() == nullptr);
            flushEndFrame();

            // 2) 同 order 两个 Camera，删除其一另一保持不变
            GameObjectPtr camGO1 = GameObject::createWithTransform("Cam1");
            GameObjectPtr camGO2 = GameObject::createWithTransform("Cam2");
            sceneA->getRootTransform()->addChild(camGO1->getTransformNode());
            sceneA->getRootTransform()->addChild(camGO2->getTransformNode());
            auto cam1 = camGO1->addComponent<Camera>();
            auto cam2 = camGO2->addComponent<Camera>();
            CHECK(cam1 != nullptr && cam2 != nullptr);
            CHECK(cam1->getOrder() == cam2->getOrder());
            CHECK(sceneA->getCameras().size() == 2);
            CHECK(cam1->getRegisteredScene() == sceneA.get() && cam2->getRegisteredScene() == sceneA.get());

            // 同实例重复登记幂等；迁移 order 成功
            CHECK(sceneA->addCamera(cam1.get()) == T3D_OK);
            CHECK(sceneA->getCameras().size() == 2);
            CHECK(cam1->trySetOrder(5) == T3D_OK && cam1->getOrder() == 5);
            CHECK(cam1->trySetOrder(0) == T3D_OK && cam1->getOrder() == 0);

            // 删除 cam1 后 cam2 仍在 sceneA 中
            CHECK(sceneA->removeCamera(cam1.get()) == T3D_OK);
            CHECK(sceneA->getCameras().size() == 1);
            CHECK(sceneA->getCameras().begin()->second == cam2.get());
            CHECK(cam1->getRegisteredScene() == nullptr);

            // 3) 切换 currentScene 到 sceneB 后销毁 sceneA 的节点，不得误删 sceneB
            T3D_SCENE_MGR.setCurrentScene(sceneB);
            GameObjectPtr goB = GameObject::createWithTransform("InB");
            sceneB->getRootTransform()->addChild(goB->getTransformNode());
            CHECK(sceneB->getGameObject(goB->getUUID()) == goB.get());

            // 错实例 removeGameObject 拒绝
            CHECK(sceneB->removeGameObject(go.get()) == T3D_ERR_NOT_FOUND);

            // 4) 迟到注销：旧实例持有同 UUID，晚到的 unregister 不得删掉新实例
            {
                UUID sharedId = UUID::generate();
                SmartPtr<FallbackComp> oldComp = T3D_NEW FallbackComp(sharedId);
                CHECK(oldComp->isRegisteredInstance());

                // 旧实例先注销，同一 UUID 再登记新实例
                oldComp->releaseRegistration();
                CHECK(!oldComp->isRegisteredInstance());

                SmartPtr<FallbackComp> newComp = T3D_NEW FallbackComp(sharedId);
                CHECK(newComp->isRegisteredInstance());

                // 旧实例晚到的注销只能摘掉自己，不得误删新实例
                oldComp->releaseRegistration();
                CHECK(newComp->isRegisteredInstance());

                newComp->releaseRegistration();
                CHECK(!newComp->isRegisteredInstance());
                oldComp = nullptr;
                newComp = nullptr;
            }

            r1 = nullptr; r2 = nullptr; bnd = nullptr;
            cam1 = nullptr; cam2 = nullptr;
            camGO1 = nullptr; camGO2 = nullptr; go = nullptr; goB = nullptr;
            cleanupScene(sceneA);
            cleanupScene(sceneB);
            T3D_SCENE_MGR.setCurrentScene(nullptr);
            flushEndFrame();
            return true;
        }

        //----------------------------------------------------------------------
        // T05: PrefabInstance 受检运行时映射重建
        //----------------------------------------------------------------------
        static bool T05_PrefabInstanceCheckedRebuild()
        {
            ScenePtr scene = Scene::create("T05Scene");
            CHECK(scene->init() == T3D_OK);
            T3D_SCENE_MGR.setCurrentScene(scene);

            GameObjectPtr root = GameObject::createWithTransform("PrefabRoot");
            GameObjectPtr child = GameObject::createWithTransform("PrefabChild");
            scene->getRootTransform()->addChild(root->getTransformNode());
            root->getTransformNode()->addChild(child->getTransformNode());

            auto link = root->addComponent<PrefabInstance>();
            CHECK(link != nullptr);

            UUID tplRoot = UUID::generate();
            UUID tplChild = UUID::generate();
            link->setMappedTemplateUUIDs({tplRoot, tplChild});
            link->setMappedInstanceUUIDs({root->getUUID(), child->getUUID()});
            CHECK(link->rebuildRuntimeMapFromSerializedUUIDsChecked() == T3D_OK);
            CHECK(link->resolveInstanceObject(tplRoot) == root.get());
            CHECK(link->resolveInstanceObject(tplChild) == child.get());

            // 故障 1：数组不等长 -> 失败且保留旧映射
            link->setMappedInstanceUUIDs({root->getUUID()});
            CHECK(link->rebuildRuntimeMapFromSerializedUUIDsChecked() == T3D_ERR_INVALID_SIZE);
            CHECK(link->resolveInstanceObject(tplChild) == child.get());

            // 故障 2：模板键重复 -> 失败且保留旧映射
            link->setMappedTemplateUUIDs({tplRoot, tplRoot});
            link->setMappedInstanceUUIDs({root->getUUID(), child->getUUID()});
            CHECK(link->rebuildRuntimeMapFromSerializedUUIDsChecked() == T3D_ERR_DUPLICATED_ITEM);
            CHECK(link->resolveInstanceObject(tplChild) == child.get());

            // 故障 3：目标实例缺失 -> 失败且保留旧映射
            link->setMappedTemplateUUIDs({tplRoot, tplChild});
            link->setMappedInstanceUUIDs({root->getUUID(), UUID::generate()});
            CHECK(link->rebuildRuntimeMapFromSerializedUUIDsChecked() == T3D_ERR_NOT_FOUND);
            CHECK(link->resolveInstanceObject(tplChild) == child.get());

            link = nullptr; child = nullptr; root = nullptr;
            cleanupScene(scene);
            T3D_SCENE_MGR.setCurrentScene(nullptr);
            flushEndFrame();
            return true;
        }

#if defined(T3D_EDITOR)
        //----------------------------------------------------------------------
        // T06 (Editor): resolveComponent / readComponentLayout / detach / restore / finalize / 原 ID 重建
        //----------------------------------------------------------------------
        static bool T06_EditorDetachRestoreAndRebuild()
        {
            gCounters.reset();
            ScenePtr scene = Scene::create("T06Scene");
            CHECK(scene->init() == T3D_OK);
            T3D_SCENE_MGR.setCurrentScene(scene);
            T3D_AGENT.enterPlayMode();

            GameObjectPtr go = GameObject::createWithTransform("Host");
            GameObjectPtr other = GameObject::createWithTransform("Other");
            scene->getRootTransform()->addChild(go->getTransformNode());
            scene->getRootTransform()->addChild(other->getTransformNode());

            auto a = go->addComponent<TestScript>(); a->tag = "A";
            auto b = go->addComponent<TestScript>(); b->tag = "B";
            auto c = go->addComponent<TestScript>(); c->tag = "C";
            auto r1 = go->addComponent<DummyRenderable>();
            auto r2 = go->addComponent<DummyRenderable>();
            auto bnd = go->addComponent<SphereBound>();
            r1->setRenderBound(bnd.get());
            r2->setRenderBound(bnd.get());
            auto cam = go->addComponent<Camera>();
            CHECK(cam != nullptr && scene->getCameras().size() == 1);

            const UUID bId = b->getUUID();

            // 精确解析 B
            Component *resolved = nullptr;
            CHECK(go->resolveComponent(bId, resolved) == T3D_OK && resolved == b.get());
            CHECK(other->resolveComponent(bId, resolved) == T3D_ERR_NOT_FOUND && resolved == nullptr);

            // 读取原始布局
            TArray<GameObject::ComponentLayoutEntry> layoutBefore;
            CHECK(go->readComponentLayout(layoutBefore) == T3D_OK);
            CHECK(layoutBefore.size() == 8); // Transform3D + A + B + C + r1 + r2 + bnd + cam
            CHECK(layoutBefore[2].componentId == bId && layoutBefore[2].componentIndex == 2);
            const auto bLayout = layoutBefore[2];

            // 1) 摘除 B，然后复挂：不重跑 Awake、恢复原顺序和原更新槽与待 Start 位置
            const int awakeBefore = gCounters.awakeCount;
            GameObject::RemovalHandle handleB;
            CHECK(go->detachComponent(b.get(), handleB) == T3D_OK && handleB.isValid());
            CHECK(go->resolveComponent(bId, resolved) == T3D_ERR_NOT_FOUND);
            // 拒绝错宿主复挂
            CHECK(other->restoreDetached(handleB) == T3D_ERR_INVALID_PARAM && handleB.isValid());
            // 原宿主复挂成功
            CHECK(go->restoreDetached(handleB) == T3D_OK && !handleB.isValid());
            // 拒绝重复消费
            CHECK(go->restoreDetached(handleB) == T3D_ERR_INVALID_PARAM);
            CHECK(gCounters.awakeCount == awakeBefore); // 不重跑 Awake

            TArray<GameObject::ComponentLayoutEntry> layoutAfterRestore;
            CHECK(go->readComponentLayout(layoutAfterRestore) == T3D_OK);
            CHECK(layoutAfterRestore.size() == layoutBefore.size());
            CHECK(layoutAfterRestore[2].componentId == bId);
            CHECK(layoutAfterRestore[2].indexInSlot == bLayout.indexInSlot);

            // 2) 摘除 Bound 与 Camera 再复挂，验证多 Renderable 连接和 Camera 登记均恢复
            {
                GameObject::RemovalHandle hBound, hCam;
                CHECK(go->detachComponent(bnd.get(), hBound) == T3D_OK);
                CHECK(r1->getRenderBound() == nullptr && r2->getRenderBound() == nullptr);
                CHECK(go->detachComponent(cam.get(), hCam) == T3D_OK);
                CHECK(scene->getCameras().empty());
                // hBound / hCam 作用域结束自动复挂（未确认退出保护）
            }
            CHECK(r1->getRenderBound() == bnd.get() && r2->getRenderBound() == bnd.get());
            CHECK(scene->getCameras().size() == 1);

            // 3) 跨安全点代次拒绝使用旧句柄（使用临时独立组件验证）
            {
                auto temp = go->addComponent<TestScript>();
                temp->tag = "TEMP";
                GameObject::RemovalHandle staleHandle;
                CHECK(go->detachComponent(temp.get(), staleHandle) == T3D_OK);
                // 推进一次帧末安全点
                GameObject::destroyComponents();
                CHECK(go->finalizeRemoval(staleHandle) == T3D_ERR_INVALID_PARAM);
                CHECK(go->restoreDetached(staleHandle) == T3D_ERR_INVALID_PARAM);
                // 析构时自动恢复会因过期失败并安全清理，不崩溃
                temp = nullptr;
            }

            // 4) 确认删除 B → 待销毁期拒绝同 ID 重建 → 帧末释放后按原 ID 和原位置重建
            GameObject::RemovalHandle hB2;
            CHECK(go->detachComponent(b.get(), hB2) == T3D_OK);
            CHECK(go->finalizeRemoval(hB2) == T3D_OK && !hB2.isValid());
            b = nullptr;
            CHECK(Component::getRegistrationState(bId) == ObjectRegistrationState::kWaitingDestroy);

            // 同帧旧键尚未释放时，禁止同 ID 重建
            ComponentPtr blocked;
            CHECK(go->createDetachedComponent(RTTRType::get<TestScript>(), bId, blocked) == T3D_ERR_OBJ_WAITING_DESTROY);
            CHECK(blocked == nullptr);

            // 帧末释放后，按原 ID + 原位延迟重建并提交成功
            flushEndFrame();
            CHECK(Component::getRegistrationState(bId) == ObjectRegistrationState::kAvailable);

            GameObject::ComponentAttachSpec spec;
            spec.componentIndex = bLayout.componentIndex;
            spec.hasSlotHint = true;
            spec.slotKind = bLayout.slotKind;
            spec.presetSlotKey = bLayout.presetSlotKey;
            spec.indexInSlot = bLayout.indexInSlot;

            ComponentPtr bRestored;
            CHECK(go->createDetachedComponent(RTTRType::get<TestScript>(), bId, bRestored) == T3D_OK);
            static_cast<TestScript*>(bRestored.get())->tag = "B3";
            CHECK(go->attachComponent(bRestored.get(), &spec, true) == T3D_OK);
            CHECK(go->finishAttachment(scene.get()) == T3D_OK);

            // 核对更新顺序依然是 A -> B3 -> C
            gCounters.orderLog.clear();
            scene->flushPendingStart();
            scene->update();
            std::vector<std::string> updates;
            for (const auto &s : gCounters.orderLog)
            {
                if (s.rfind("update:", 0) == 0) updates.push_back(s);
            }
            CHECK(updates.size() == 3 && updates[0] == "update:A" && updates[1] == "update:B3" && updates[2] == "update:C");

            bRestored = nullptr; a = nullptr; c = nullptr; r1 = nullptr; r2 = nullptr; bnd = nullptr; cam = nullptr;
            go = nullptr; other = nullptr;
            cleanupScene(scene);
            T3D_SCENE_MGR.setCurrentScene(nullptr);
            flushEndFrame();
            return true;
        }

        //----------------------------------------------------------------------
        // T07 (Editor): 延迟构造放弃零污染 + 互引批量提交 + 回退 multimap 槽保序 + 故障注入
        //----------------------------------------------------------------------
        static bool T07_EditorDeferredAndFallbackSlot()
        {
            gCounters.reset();
            const size_t baseRegCount = Component::getRegisteredCount();

            ScenePtr scene = Scene::create("T07Scene");
            CHECK(scene->init() == T3D_OK);
            T3D_SCENE_MGR.setCurrentScene(scene);
            T3D_AGENT.enterPlayMode();

            const size_t sceneRegBase = Component::getRegisteredCount();

            // 1) 延迟构造后放弃：全局表、Scene、相机和脚本回调均不受影响
            {
                UUID nodeId = UUID::generate();
                UUID xformId = UUID::generate();
                UUID scriptId = UUID::generate();
                UUID camId = UUID::generate();

                GameObjectPtr detachedNode;
                CHECK(scene->createDetachedNode("Ghost", nodeId, detachedNode) == T3D_OK);
                CHECK(scene->getGameObject(nodeId) == nullptr);

                ComponentPtr xform, scr, cam;
                CHECK(detachedNode->createDetachedComponent(RTTRType::get<Transform3D>(), xformId, xform) == T3D_OK);
                CHECK(detachedNode->createDetachedComponent(RTTRType::get<TestScript>(), scriptId, scr) == T3D_OK);
                CHECK(detachedNode->createDetachedComponent(RTTRType::get<Camera>(), camId, cam) == T3D_OK);
                CHECK(detachedNode->attachComponent(xform.get(), nullptr, true) == T3D_OK);
                CHECK(detachedNode->attachComponent(scr.get(), nullptr, true) == T3D_OK);
                CHECK(detachedNode->attachComponent(cam.get(), nullptr, true) == T3D_OK);

                // 暂存态尚未进入全局登记表或场景相机表，也未触发 Awake
                CHECK(Component::getRegisteredCount() == sceneRegBase);
                CHECK(scene->getCameras().empty());
                CHECK(gCounters.awakeCount == 0);

                // 放弃
                CHECK(scene->discardAttachment({detachedNode.get()}) == T3D_OK);
                CHECK(Component::getRegisteredCount() == sceneRegBase);
                CHECK(scene->getGameObject(nodeId) == nullptr);
                CHECK(scene->getCameras().empty());
                CHECK(gCounters.awakeCount == 0);
            }

            // 2) 互引对象批量提交：首个 onAwake 即可解析彼此
            {
                UUID idA = UUID::generate(), idB = UUID::generate();
                UUID xfA = UUID::generate(), xfB = UUID::generate();
                UUID scA = UUID::generate(), scB = UUID::generate();

                GameObjectPtr nodeA, nodeB;
                CHECK(scene->createDetachedNode("NodeA", idA, nodeA) == T3D_OK);
                CHECK(scene->createDetachedNode("NodeB", idB, nodeB) == T3D_OK);

                ComponentPtr tA, tB, sA, sB;
                CHECK(nodeA->createDetachedComponent(RTTRType::get<Transform3D>(), xfA, tA) == T3D_OK);
                CHECK(nodeB->createDetachedComponent(RTTRType::get<Transform3D>(), xfB, tB) == T3D_OK);
                CHECK(nodeA->createDetachedComponent(RTTRType::get<TestScript>(), scA, sA) == T3D_OK);
                CHECK(nodeB->createDetachedComponent(RTTRType::get<TestScript>(), scB, sB) == T3D_OK);

                auto *scriptA = static_cast<TestScript*>(sA.get());
                auto *scriptB = static_cast<TestScript*>(sB.get());
                scriptA->tag = "PeerA";
                scriptA->peerGameObjectUUID = idB;
                scriptA->peerComponentUUID = scB;
                scriptB->tag = "PeerB";
                scriptB->peerGameObjectUUID = idA;
                scriptB->peerComponentUUID = scA;

                CHECK(nodeA->attachComponent(tA.get(), nullptr, true) == T3D_OK);
                CHECK(nodeA->attachComponent(sA.get(), nullptr, true) == T3D_OK);
                CHECK(nodeB->attachComponent(tB.get(), nullptr, true) == T3D_OK);
                CHECK(nodeB->attachComponent(sB.get(), nullptr, true) == T3D_OK);

                CHECK(scene->getRootTransform()->insertChildAt(static_cast<TransformNode*>(tA.get()), 0) == T3D_OK);
                CHECK(scene->getRootTransform()->insertChildAt(static_cast<TransformNode*>(tB.get()), 1) == T3D_OK);

                // 批量提交：两个对象在各自首次 onAwake 中都能互相 resolveComponent 成功
                CHECK(scene->finishAttachment({nodeA.get(), nodeB.get()}) == T3D_OK);
                CHECK(scriptA->peerResolvedInAwake && scriptB->peerResolvedInAwake);
            }

            // 3) 回退 multimap 槽组件的摘除与原位恢复 + 故障注入（无 UUID 构造 / 槽不兼容 / 越界）
            {
                GameObjectPtr fbHost = GameObject::createWithTransform("FallbackHost");
                scene->getRootTransform()->addChild(fbHost->getTransformNode());
                auto f1 = fbHost->addComponent<FallbackComp>(); f1->tag = "F1";
                auto f2 = fbHost->addComponent<FallbackComp>(); f2->tag = "F2";
                auto f3 = fbHost->addComponent<FallbackComp>(); f3->tag = "F3";

                TArray<GameObject::ComponentLayoutEntry> layout;
                CHECK(fbHost->readComponentLayout(layout) == T3D_OK);
                CHECK(layout.size() == 4);
                CHECK(layout[2].slotKind == GameObject::UpdateSlotKind::kFallbackMultimap);
                CHECK(layout[2].indexInSlot == 1);

                GameObject::RemovalHandle hF2;
                CHECK(fbHost->detachComponent(f2.get(), hF2) == T3D_OK);
                CHECK(fbHost->restoreDetached(hF2) == T3D_OK);

                gCounters.orderLog.clear();
                fbHost->update();
                std::vector<std::string> fbUpdates;
                for (const auto &s : gCounters.orderLog)
                {
                    if (s.rfind("fb_update:", 0) == 0) fbUpdates.push_back(s);
                }
                CHECK(fbUpdates.size() == 3
                    && fbUpdates[0] == "fb_update:F1"
                    && fbUpdates[1] == "fb_update:F2"
                    && fbUpdates[2] == "fb_update:F3");

                // 故障注入：不支持 UUID 构造的类型返回 T3D_ERR_NOT_SUPPORT
                ComponentPtr unsupported;
                CHECK(fbHost->createDetachedComponent(RTTRType::get<NoUuidCtorComp>(), UUID::generate(), unsupported) == T3D_ERR_NOT_SUPPORT);

                // 故障注入：槽配置不兼容 & 下标越界
                ComponentPtr extraFb;
                CHECK(fbHost->createDetachedComponent(RTTRType::get<FallbackComp>(), UUID::generate(), extraFb) == T3D_OK);
                GameObject::ComponentAttachSpec badSlot;
                badSlot.hasSlotHint = true;
                badSlot.slotKind = GameObject::UpdateSlotKind::kPresetSlot;
                badSlot.presetSlotKey = 0;
                CHECK(fbHost->attachComponent(extraFb.get(), &badSlot, true) == T3D_ERR_NOT_SUPPORT);

                GameObject::ComponentAttachSpec badIdx;
                badIdx.componentIndex = 999;
                CHECK(fbHost->attachComponent(extraFb.get(), &badIdx, true) == T3D_ERR_OUT_OF_BOUND);
                CHECK(fbHost->getAllComponents().size() == 4);
            }

            cleanupScene(scene);
            T3D_SCENE_MGR.setCurrentScene(nullptr);
            flushEndFrame();
            CHECK(Component::getRegisteredCount() == baseRegCount);
            return true;
        }

        //----------------------------------------------------------------------
        // T08 (Editor): TransformNode 指定位置插入、同父重排、跨父移动回滚、子树摘除复挂
        //----------------------------------------------------------------------
        static bool T08_EditorHierarchyAndSubtree()
        {
            ScenePtr scene = Scene::create("T08Scene");
            CHECK(scene->init() == T3D_OK);
            T3D_SCENE_MGR.setCurrentScene(scene);
            T3D_AGENT.enterPlayMode();

            TransformNode *root = scene->getRootTransform();
            GameObjectPtr goA = GameObject::createWithTransform("A");
            GameObjectPtr goB = GameObject::createWithTransform("B");
            GameObjectPtr goC = GameObject::createWithTransform("C");
            GameObjectPtr goD = GameObject::createWithTransform("D");

            // 尾插、头插、中插 -> [A, B, C]
            CHECK(root->insertChildAt(goC->getTransformNode(), 0) == T3D_OK);
            CHECK(root->insertChildAt(goA->getTransformNode(), 0) == T3D_OK);
            CHECK(root->insertChildAt(goB->getTransformNode(), 1) == T3D_OK);

            // 越界拒绝
            CHECK(root->insertChildAt(goD->getTransformNode(), 99) == T3D_ERR_OUT_OF_BOUND);

            auto checkChildOrder = [](TransformNode *p, const std::vector<TransformNode*> &expected) -> bool {
                if (p->getChildrenCount() != expected.size()) return false;
                if (p->getChildrenUUIDList().size() != expected.size()) return false;
                auto cit = p->child_begin();
                auto uit = p->getChildrenUUIDList().begin();
                for (size_t i = 0; i < expected.size(); ++i, ++cit, ++uit)
                {
                    if (cit->get() != expected[i]) return false;
                    if (*uit != expected[i]->getUUID()) return false;
                }
                return true;
            };

            CHECK(checkChildOrder(root, {goA->getTransformNode(), goB->getTransformNode(), goC->getTransformNode()}));

            // 同父重排：把 C 移到 B 前面 -> [A, C, B]
            CHECK(root->reorderChild(goC->getTransformNode(), 1) == T3D_OK);
            CHECK(checkChildOrder(root, {goA->getTransformNode(), goC->getTransformNode(), goB->getTransformNode()}));

            // 跨父移动：把 C 移到 A 下，同时更新局部位置
            Vector3 newPos(10.0f, 20.0f, 30.0f);
            CHECK(TransformNode::reparentChild(goC->getTransformNode(), goA->getTransformNode(), 0, &newPos) == T3D_OK);
            CHECK(goC->getTransformNode()->getParent() == goA->getTransformNode());
            CHECK(static_cast<Transform3D*>(goC->getTransformNode())->getPosition() == newPos);

            // 防成环：拒绝把 A 移到其子节点 C 下
            CHECK(TransformNode::reparentChild(goA->getTransformNode(), goC->getTransformNode(), 0) == T3D_ERR_INVALID_PARAM);
            CHECK(goA->getTransformNode()->getParent() == root);

            // 跨父失败（越界）时，保持旧父与旧局部 TRS 不变
            Vector3 badPos(99.0f, 99.0f, 99.0f);
            CHECK(TransformNode::reparentChild(goC->getTransformNode(), goB->getTransformNode(), 5, &badPos) == T3D_ERR_OUT_OF_BOUND);
            CHECK(goC->getTransformNode()->getParent() == goA->getTransformNode());
            CHECK(static_cast<Transform3D*>(goC->getTransformNode())->getPosition() == newPos);

            // 受控 setupHierarchyChecked：拒绝重复/已挂载，接受未挂载子数组
            CHECK(goD->getTransformNode()->setupHierarchyChecked({goC->getTransformNode()}) == T3D_ERR_INVALID_PARAM);
            GameObjectPtr leaf1 = GameObject::createWithTransform("Leaf1");
            GameObjectPtr leaf2 = GameObject::createWithTransform("Leaf2");
            CHECK(goD->getTransformNode()->setupHierarchyChecked({leaf1->getTransformNode(), leaf2->getTransformNode()}) == T3D_OK);
            CHECK(checkChildOrder(goD->getTransformNode(), {leaf1->getTransformNode(), leaf2->getTransformNode()}));
            CHECK(root->insertChildAt(goD->getTransformNode(), 2) == T3D_OK);

            // 子树摘除：拒绝摘除场景根
            Scene::SubtreeRemovalHandle badRootHandle;
            CHECK(scene->detachSubtree(scene->getRootGameObject(), badRootHandle) == T3D_ERR_NOT_SUPPORT);

            // 摘除 A（含子 C）→ 复挂 → 确认销毁
            auto scrC = goC->addComponent<TestScript>(); scrC->tag = "SubC";
            auto camC = goC->addComponent<Camera>();
            CHECK(scene->getCameras().size() == 1);
            const int awakeBefore = gCounters.awakeCount;

            Scene::SubtreeRemovalHandle subHandle;
            CHECK(scene->detachSubtree(goA.get(), subHandle) == T3D_OK && subHandle.isValid());
            CHECK(scene->getGameObject(goA->getUUID()) == nullptr);
            CHECK(scene->getGameObject(goC->getUUID()) == nullptr);
            CHECK(scene->getCameras().empty());

            CHECK(scene->restoreDetachedSubtree(subHandle) == T3D_OK && !subHandle.isValid());
            CHECK(scene->getGameObject(goA->getUUID()) == goA.get());
            CHECK(scene->getGameObject(goC->getUUID()) == goC.get());
            CHECK(scene->getCameras().size() == 1);
            CHECK(gCounters.awakeCount == awakeBefore);
            CHECK(checkChildOrder(root, {goA->getTransformNode(), goB->getTransformNode(), goD->getTransformNode()}));

            // 再次摘除并最终确认
            CHECK(scene->detachSubtree(goA.get(), subHandle) == T3D_OK);
            CHECK(scene->finalizeSubtreeRemoval(subHandle) == T3D_OK && !subHandle.isValid());
            CHECK(scene->getGameObjectRegistrationState(goA->getUUID()) == ObjectRegistrationState::kWaitingDestroy);
            flushEndFrame();
            CHECK(scene->getGameObjectRegistrationState(goA->getUUID()) == ObjectRegistrationState::kAvailable);

            scrC = nullptr; camC = nullptr;
            leaf1 = nullptr; leaf2 = nullptr;
            goA = nullptr; goB = nullptr; goC = nullptr; goD = nullptr;
            cleanupScene(scene);
            T3D_SCENE_MGR.setCurrentScene(nullptr);
            flushEndFrame();
            return true;
        }

        //----------------------------------------------------------------------
        // T09 (Editor): Geometry / Skybox 资源准备失败不破坏原绑定
        //----------------------------------------------------------------------
        static bool T09_EditorResourcePreparation()
        {
            ScenePtr scene = Scene::create("T09Scene");
            CHECK(scene->init() == T3D_OK);
            T3D_SCENE_MGR.setCurrentScene(scene);

            GameObjectPtr go = GameObject::createWithTransform("ResHost");
            scene->getRootTransform()->addChild(go->getTransformNode());

            auto geo = go->addComponent<Geometry>();
            auto sky = go->addComponent<Skybox>();
            CHECK(geo != nullptr && sky != nullptr);

            // Geometry 缺失 Mesh / SubMesh / 材质时均返回失败且不改字段
            CHECK(geo->prepareMeshObject(nullptr, "Sub0") == T3D_ERR_INVALID_POINTER);
            CHECK(geo->prepareMeshByUUID(UUID::generate(), "Sub0") == T3D_ERR_RES_LOAD_FAILED);

            // 构造一个包含 Sub0 的 Mesh，但请求不存在的 MissingSub -> 绝不退回 Sub0
            SubMeshes subs;
            UUID missingMatId = UUID::generate();
            SubMeshPtr sub0 = SubMesh::create("Sub0", missingMatId, PrimitiveType::kTriangleList, Buffer{}, true);
            subs.emplace("Sub0", sub0);
            MeshPtr mesh = Mesh::create("TestMesh", VertexAttributes{}, Vertices{}, VertexStrides{}, VertexOffsets{}, std::move(subs));
            CHECK(mesh != nullptr);
            CHECK(geo->prepareMeshObject(mesh.get(), "MissingSub") == T3D_ERR_NOT_FOUND);
            CHECK(geo->getMeshObject() == nullptr && geo->getSubMesh().empty());
            // 命中 Sub0 但材质未加载 -> 返回 T3D_ERR_RES_LOAD_FAILED 且不替换
            CHECK(geo->prepareMeshObject(mesh.get(), "Sub0") == T3D_ERR_RES_LOAD_FAILED);
            CHECK(geo->getMeshObject() == nullptr);

            // Skybox 缺失材质时返回 T3D_ERR_RES_LOAD_FAILED 且不改旧 UUID
            UUID prevId = UUID::generate();
            sky->setMaterialUUID(prevId);
            CHECK(sky->prepareMaterial(UUID::generate()) == T3D_ERR_RES_LOAD_FAILED);
            CHECK(sky->getMaterialUUID() == prevId && sky->getMaterial() == nullptr);
            // 清空材质允许传 INVALID
            CHECK(sky->prepareMaterial(UUID::INVALID) == T3D_OK);
            CHECK(sky->getMaterialUUID() == UUID::INVALID);

            mesh = nullptr; sub0 = nullptr; geo = nullptr; sky = nullptr; go = nullptr;
            cleanupScene(scene);
            T3D_SCENE_MGR.setCurrentScene(nullptr);
            flushEndFrame();
            return true;
        }
#endif

        //----------------------------------------------------------------------
        // T10: 多轮压力循环与强引用 / 全局表基线回归
        //----------------------------------------------------------------------
        static bool T10_BaselineLeakRegression()
        {
            CHECK(gCounters.liveCount == 0);
            const int baseLive = gCounters.liveCount;
#if defined(T3D_EDITOR)
            const size_t baseReg = Component::getRegisteredCount();
#endif

            for (int round = 0; round < 5; ++round)
            {
                ScenePtr scene = Scene::create("RoundScene");
                CHECK(scene->init() == T3D_OK);
                T3D_SCENE_MGR.setCurrentScene(scene);
                T3D_AGENT.enterPlayMode();

                GameObjectPtr node = GameObject::createWithTransform("Node");
                scene->getRootTransform()->addChild(node->getTransformNode());
                auto s1 = node->addComponent<TestScript>(); s1->tag = "1";
                auto s2 = node->addComponent<TestScript>(); s2->tag = "2";
                auto f1 = node->addComponent<FallbackComp>(); f1->tag = "F";
                auto cam = node->addComponent<Camera>();

                CHECK(node->removeComponent(s1.get()) == T3D_OK);
                scene->flushPendingStart();
                scene->update();

                s1 = nullptr; s2 = nullptr; f1 = nullptr; cam = nullptr; node = nullptr;
                cleanupScene(scene);
                T3D_SCENE_MGR.setCurrentScene(nullptr);
                flushEndFrame();
            }

            CHECK(GameObject::getWaitingDestroyComponentCount() == 0);
            CHECK(GameObject::getWaitingDestroyGameObjectCount() == 0);
            CHECK(gCounters.liveCount == baseLive);
#if defined(T3D_EDITOR)
            CHECK(Component::getRegisteredCount() == baseReg);
#endif
            return true;
        }

        static bool runAll()
        {
            Platform platform;
            ObjectTracer tracer;
            bool ok = false;
            {
                Agent agent;

                // 配置测试用组件更新顺序（包含预设 Behaviour 槽；FallbackComp 走回退 multimap）
                agent.getSettings().componentSettins.updateOrders = {
                    "Transform3D",
                    "Behaviour",
                    "Camera",
                    "Geometry"
                };

                SceneManagerPtr sceneMgr = SceneManager::create();
                SerializerManagerPtr serializerMgr = SerializerManager::create();
                MaterialManagerPtr materialMgr = MaterialManager::create();
                MeshManagerPtr meshMgr = MeshManager::create();
                (void)sceneMgr; (void)serializerMgr; (void)materialMgr; (void)meshMgr;

                auto runOne = [](const char *name, bool (*fn)()) -> bool {
                    std::fprintf(stderr, "[RUN ] %s\n", name);
                    std::fflush(stderr);
                    bool oneOk = fn();
                    std::fprintf(stderr, "[%s] %s\n", oneOk ? "PASS" : "FAIL", name);
                    std::fflush(stderr);
                    return oneOk;
                };

                ok = runOne("T01_TreeNodeFixes", T01_TreeNodeFixes)
                    && runOne("T02_ExactComponentRemoval", T02_ExactComponentRemoval)
                    && runOne("T03_BehaviourEdgeCases", T03_BehaviourEdgeCases)
                    && runOne("T04_BoundCameraSceneAndLateUnregister", T04_BoundCameraSceneAndLateUnregister)
                    && runOne("T05_PrefabInstanceCheckedRebuild", T05_PrefabInstanceCheckedRebuild)
#if defined(T3D_EDITOR)
                    && runOne("T06_EditorDetachRestoreAndRebuild", T06_EditorDetachRestoreAndRebuild)
                    && runOne("T07_EditorDeferredAndFallbackSlot", T07_EditorDeferredAndFallbackSlot)
                    && runOne("T08_EditorHierarchyAndSubtree", T08_EditorHierarchyAndSubtree)
                    && runOne("T09_EditorResourcePreparation", T09_EditorResourcePreparation)
#endif
                    && runOne("T10_BaselineLeakRegression", T10_BaselineLeakRegression);
            }

            // Agent 析构会卸载场景并冲刷延迟销毁队列；此处再冲一次，确保静态登记表在 tracer 析构前排空
            GameObject::destroyComponents();
            GameObject::destroyGameObjects();
            return ok;
        }
    }
}

RTTR_REGISTRATION
{
    using namespace Tiny3D;
    using namespace Tiny3D::LifecycleTests;

    rttr::registration::class_<TestScript>("TestScript")
        .constructor<>()(rttr::policy::ctor::as_raw_ptr)
        .constructor<const Tiny3D::UUID &>()(rttr::policy::ctor::as_raw_ptr);

    rttr::registration::class_<FallbackComp>("FallbackComp")
        .constructor<>()(rttr::policy::ctor::as_raw_ptr)
        .constructor<const Tiny3D::UUID &>()(rttr::policy::ctor::as_raw_ptr);

    rttr::registration::class_<NoUuidCtorComp>("NoUuidCtorComp")
        .constructor<>()(rttr::policy::ctor::as_raw_ptr);

    rttr::registration::class_<DummyRenderable>("DummyRenderable")
        .constructor<>()(rttr::policy::ctor::as_raw_ptr)
        .constructor<const Tiny3D::UUID &>()(rttr::policy::ctor::as_raw_ptr);
}

int main()
{
#if defined(_WIN32) && defined(_DEBUG)
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif
    if (!Tiny3D::LifecycleTests::runAll())
    {
        return 1;
    }
#if defined(T3D_EDITOR)
    std::puts("CoreEditorObjectLifecycleTests: T01-T10 passed");
#else
    std::puts("CoreObjectLifecycleTests: T01-T05, T10 passed");
#endif
    return 0;
}
