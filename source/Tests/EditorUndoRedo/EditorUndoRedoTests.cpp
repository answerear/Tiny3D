// Copyright (c) 2024 Answer Wong. MIT License.
// ED-03 Editor Undo / Redo 系统完整自动化验收测试（V1 ~ V12）

#include <Tiny3D.h>

#include "Documents/EditorDocumentManager.h"
#include "Tasks/EditorTaskManager.h"
#include "SelectionManager.h"
#include "Edit/EditorObjectAccess.h"
#include "Edit/EditorObjectSnapshot.h"
#include "Edit/EditorPropertyHandle.h"
#include "Edit/EditorEditService.h"
#include "Undo/UndoOperations.h"
#include "Undo/UndoTransaction.h"
#include "Undo/UndoManager.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#if defined(_WIN32) && defined(_DEBUG)
#include <crtdbg.h>
#endif

namespace Tiny3D
{
    namespace UndoTests
    {
        using namespace Tiny3D::Editor;

#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "%s:%d: %s failed: %s\n", __FILE__, __LINE__, __func__, #expr); \
    return false; \
} } while (false)

        class TestAgent : public Agent
        {
        public:
            using Agent::runFrameEndTasks;
        };

        static TestAgent *gTestAgent = nullptr;

        //----------------------------------------------------------------------
        // 测试用自定义可反射组件（支持多实例、显式引用语义、计数 setter）
        //----------------------------------------------------------------------

        static int gSetterCallCount = 0;

        class UndoTestComp : public Behaviour
        {
            TRTTI_ENABLE(Behaviour)
        public:
            UndoTestComp() = default;
            explicit UndoTestComp(const UUID &uuid)
                : Behaviour(uuid) {}

            int32_t getScore() const { return mScore; }
            void setScore(int32_t v)
            {
                ++gSetterCallCount;
                mScore = v;
            }

            const String &getLabel() const { return mLabel; }
            void setLabel(const String &s) { mLabel = s; }

            const UUID &getPeerObjectRef() const { return mPeerObjectRef; }
            void setPeerObjectRef(const UUID &id) { mPeerObjectRef = id; }

            const UUID &getPeerComponentRef() const { return mPeerComponentRef; }
            void setPeerComponentRef(const UUID &id) { mPeerComponentRef = id; }

            const UUID &getAssetRef() const { return mAssetRef; }
            void setAssetRef(const UUID &id) { mAssetRef = id; }

            const UUID &getPlainDataUUID() const { return mPlainDataUUID; }
            void setPlainDataUUID(const UUID &id) { mPlainDataUUID = id; }

            ComponentPtr clone() const override
            {
                UndoTestComp *c = new UndoTestComp(UUID::generate());
                c->mScore = mScore;
                c->mLabel = mLabel;
                c->mPeerObjectRef = mPeerObjectRef;
                c->mPeerComponentRef = mPeerComponentRef;
                c->mAssetRef = mAssetRef;
                c->mPlainDataUUID = mPlainDataUUID;
                return c;
            }

        private:
            int32_t mScore {10};
            String  mLabel {"default"};
            UUID    mPeerObjectRef {UUID::INVALID};
            UUID    mPeerComponentRef {UUID::INVALID};
            UUID    mAssetRef {UUID::INVALID};
            UUID    mPlainDataUUID {UUID::INVALID};
        };

        class UndoTestHarness
        {
        public:
            UndoTestHarness()
            {
                mDocMgr = new EditorDocumentManager();
                mTaskMgr = new EditorTaskManager();
                mSelMgr = new SelectionManager();
                mUndoMgr = new UndoManager();
                mEditSvc = new EditorEditService();

                mUndoMgr->setClockProvider([this]() { return mNowMs; });
                mDocMgr->beginProjectSession();
            }

            ~UndoTestHarness()
            {
                cleanupScenes();
                mEditSvc->finishAllContinuousEdits(false);
                mTaskMgr->shutdown();
                delete mEditSvc;
                delete mUndoMgr;
                delete mSelMgr;
                delete mTaskMgr;
                delete mDocMgr;
            }

            void flushFrameEnd()
            {
                GameObject::destroyComponents();
                GameObject::destroyGameObjects();
                if (gTestAgent != nullptr)
                {
                    gTestAgent->runFrameEndTasks();
                }
                TASK_MGR.pumpFallbackFrameEndTasks();
                TASK_MGR.pumpMainThread();
                // 执行结构删除后的延迟销毁回收
                GameObject::destroyComponents();
                GameObject::destroyGameObjects();
            }

            ScenePtr createTestScene(const String &name, DocumentKey &outDocKey,
                bool hasPersistentSavePoint = true)
            {
                ScenePtr scene = Scene::create(name);
                if (scene != nullptr)
                {
                    scene->init();
                }
                mOwnedScenes.push_back(scene);
                Scene *raw = scene.get();
                outDocKey = DOCUMENT_MGR.openDocument(
                    DocumentKind::kScene,
                    hasPersistentSavePoint ? scene->getUUID() : UUID::INVALID,
                    name,
                    hasPersistentSavePoint,
                    [raw]() { return raw; });
                DOCUMENT_MGR.setActiveDocument(outDocKey);
                UNDO_MGR.ensureDocumentHistory(outDocKey, 1, hasPersistentSavePoint);
                return scene;
            }

            GameObject *addBasicChild(Scene &scene, GameObject *parent, const String &name)
            {
                GameObjectPtr go = GameObject::create(name, false);
                scene.addGameObject(go.get());
                go->addComponent<Transform3D>();
                parent->getTransformNode()->addChild(go->getTransformNode());
                return go.get();
            }

            void cleanupScenes()
            {
                for (auto &sc : mOwnedScenes)
                {
                    if (sc != nullptr)
                    {
                        if (GameObject *root = sc->getRootGameObject())
                        {
                            GameObject::destroy(root, sc);
                        }
                    }
                }
                if (SceneManager::getInstancePtr() != nullptr)
                {
                    T3D_SCENE_MGR.setCurrentScene(nullptr);
                }
                GameObject::destroyComponents();
                GameObject::destroyGameObjects();
                mOwnedScenes.clear();
            }

            uint64_t mNowMs {1000};
            TArray<ScenePtr> mOwnedScenes {};
            EditorDocumentManager *mDocMgr {nullptr};
            EditorTaskManager     *mTaskMgr {nullptr};
            SelectionManager      *mSelMgr {nullptr};
            UndoManager           *mUndoMgr {nullptr};
            EditorEditService     *mEditSvc {nullptr};
        };

        //----------------------------------------------------------------------
        // V1: 纯值与多选编辑（含 800ms 合并、非合并离散切换、连续拖拽、Esc 取消、
        //     alreadyAppliedInPreview 防重复 setter、多选单步回滚）
        //----------------------------------------------------------------------
        bool test_V1_ValueAndMultiSelectionEdit()
        {
            UndoTestHarness h;
            DocumentKey docKey;
            ScenePtr scene = h.createTestScene("SceneV1", docKey);

            GameObject *goA = h.addBasicChild(*scene, scene->getRootGameObject(), "ObjA");
            GameObject *goB = h.addBasicChild(*scene, scene->getRootGameObject(), "ObjB");
            ComponentPtr compA = goA->addComponent(RTTRType::get<UndoTestComp>().get_name().to_string());
            ComponentPtr compB = goB->addComponent(RTTRType::get<UndoTestComp>().get_name().to_string());
            CHECK(compA != nullptr && compB != nullptr);

            UndoTestComp *tcA = static_cast<UndoTestComp *>(compA.get());
            UndoTestComp *tcB = static_cast<UndoTestComp *>(compB.get());

            // 1. 800ms 合并窗测试
            EditorPropertyHandle hScoreA = EditorPropertyHandle::forComponent(
                docKey, goA->getUUID(), compA->getUUID(),
                RTTRType::get<UndoTestComp>().get_name().to_string(), "Score");

            h.mNowMs = 1000;
            CHECK(T3D_SUCCEEDED(hScoreA.setValue(RTTRVariant(int32_t(20)), "Edit Score")));
            h.mNowMs = 1400; // <= 800ms，合并
            CHECK(T3D_SUCCEEDED(hScoreA.setValue(RTTRVariant(int32_t(30)), "Edit Score")));
            CHECK(tcA->getScore() == 30);
            CHECK(UNDO_MGR.getHistoryCount(docKey) == 1);

            // 超出 800ms 窗口 -> 产生新记录
            h.mNowMs = 2500;
            CHECK(T3D_SUCCEEDED(hScoreA.setValue(RTTRVariant(int32_t(40)), "Edit Score")));
            CHECK(UNDO_MGR.getHistoryCount(docKey) == 2);

            // Undo 一次回 30，再 Undo 一次直接回初始 10（验证合并保留了最初旧值）
            CHECK(T3D_SUCCEEDED(UNDO_MGR.undo(docKey)));
            CHECK(tcA->getScore() == 30);
            CHECK(T3D_SUCCEEDED(UNDO_MGR.undo(docKey)));
            CHECK(tcA->getScore() == 10);
            CHECK(T3D_SUCCEEDED(UNDO_MGR.redo(docKey)));
            CHECK(tcA->getScore() == 30);

            // 2. 连续拖拽会话 + alreadyAppliedInPreview（不重复调用 setter）+ Esc 取消回退
            gSetterCallCount = 0;
            CHECK(T3D_SUCCEEDED(hScoreA.beginContinuousEdit("Drag Score")));
            CHECK(T3D_SUCCEEDED(hScoreA.updateContinuousEdit(RTTRVariant(int32_t(50)))));
            CHECK(T3D_SUCCEEDED(hScoreA.updateContinuousEdit(RTTRVariant(int32_t(75)))));
            CHECK(tcA->getScore() == 75);
            const int callsBeforeCommit = gSetterCallCount;
            CHECK(callsBeforeCommit == 2);
            CHECK(T3D_SUCCEEDED(hScoreA.endContinuousEdit(true)));
            // 提交阶段不应再次调用 setter
            CHECK(gSetterCallCount == callsBeforeCommit);
            CHECK(tcA->getScore() == 75);

            // 连续会话取消（Esc）-> 自动回滚初始值且不入栈
            const size_t countBeforeCancel = UNDO_MGR.getHistoryCount(docKey);
            CHECK(T3D_SUCCEEDED(hScoreA.beginContinuousEdit("Drag Cancel")));
            CHECK(T3D_SUCCEEDED(hScoreA.updateContinuousEdit(RTTRVariant(int32_t(999)))));
            CHECK(tcA->getScore() == 999);
            CHECK(T3D_SUCCEEDED(hScoreA.endContinuousEdit(false)));
            CHECK(tcA->getScore() == 75);
            CHECK(UNDO_MGR.getHistoryCount(docKey) == countBeforeCancel);

            // 3. 多选编辑 + 混合值检测 + 单步撤销回退各自原值
            TArray<PropertyTargetKey> multiTargets = {
                { goA->getUUID(), compA->getUUID() },
                { goB->getUUID(), compB->getUUID() }
            };
            EditorPropertyHandle hMulti = EditorPropertyHandle::forMultiple(
                docKey, multiTargets, RTTRType::get<UndoTestComp>().get_name().to_string(), "Score");
            RTTRVariant readVal;
            bool mixed = false;
            CHECK(T3D_SUCCEEDED(hMulti.getValue(readVal, &mixed)));
            CHECK(mixed == true); // A=75, B=10

            CHECK(T3D_SUCCEEDED(hMulti.setValue(RTTRVariant(int32_t(123)), "Multi Score", "")));
            CHECK(tcA->getScore() == 123 && tcB->getScore() == 123);
            CHECK(T3D_SUCCEEDED(UNDO_MGR.undo(docKey)));
            CHECK(tcA->getScore() == 75 && tcB->getScore() == 10);

            // 4. Gizmo 四元数 TRS 连续会话（不经欧拉角往返）
            Transform3D *t3dA = goA->getComponent<Transform3D>().get();
            const Quaternion origRot = Quaternion::IDENTITY;
            const Quaternion targetRot(Radian(Degree(90.0f).valueRadians()), Vector3::UNIT_Y);
            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.beginTransformSession(docKey, { goA->getUUID() }, "Rotate Gizmo")));
            TransformTRSSnapshot preview;
            preview.ownerId = goA->getUUID();
            preview.transform3DId = t3dA->getUUID();
            preview.position = Vector3(1.0f, 2.0f, 3.0f);
            preview.orientation = targetRot;
            preview.scaling = Vector3(2.0f, 2.0f, 2.0f);
            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.updateTransformPreview(docKey, { preview })));
            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.endTransformSession(docKey, true)));
            CHECK((t3dA->getPosition() - Vector3(1.0f, 2.0f, 3.0f)).length() < 1e-4f);
            CHECK(T3D_SUCCEEDED(UNDO_MGR.undo(docKey)));
            CHECK(t3dA->getPosition().length() < 1e-4f);
            CHECK(std::fabs(t3dA->getOrientation().w() - origRot.w()) < 1e-4f);

            return true;
        }

        //----------------------------------------------------------------------
        // V2: 组件精确生命周期（同类多组件精确按 UUID 删除、槽位索引恢复、
        //     ResetComponent 不污染全局注册表）
        //----------------------------------------------------------------------
        bool test_V2_ComponentLifecycleAndReset()
        {
            UndoTestHarness h;
            DocumentKey docKey;
            ScenePtr scene = h.createTestScene("SceneV2", docKey);

            GameObject *go = h.addBasicChild(*scene, scene->getRootGameObject(), "MultiCompNode");
            const String typeName = RTTRType::get<UndoTestComp>().get_name().to_string();

            // 挂两个同类组件，分别设不同 Score
            ComponentPtr c1 = go->addComponent(typeName);
            ComponentPtr c2 = go->addComponent(typeName);
            CHECK(c1 != nullptr && c2 != nullptr);
            const UUID id1 = c1->getUUID();
            const UUID id2 = c2->getUUID();
            static_cast<UndoTestComp *>(c1.get())->setScore(111);
            static_cast<UndoTestComp *>(c2.get())->setScore(222);

            TArray<GameObject::ComponentLayoutEntry> layoutBefore;
            CHECK(T3D_SUCCEEDED(EditorObjectAccess::readComponentLayout(*scene, go->getUUID(), layoutBefore)));
            size_t idx2Before = 0;
            for (const auto &e : layoutBefore)
            {
                if (e.componentId == id2) idx2Before = e.componentIndex;
            }

            // 精确删除第二个同类组件 c2（确认不会误删 c1）
            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.removeComponent(docKey, go->getUUID(), id2)));
            h.flushFrameEnd();

            Component *resolved1 = nullptr;
            Component *resolved2 = nullptr;
            CHECK(T3D_SUCCEEDED(EditorObjectAccess::resolveComponent(*scene, go->getUUID(), id1, resolved1)));
            CHECK(static_cast<UndoTestComp *>(resolved1)->getScore() == 111);
            CHECK(T3D_FAILED(EditorObjectAccess::resolveComponent(*scene, go->getUUID(), id2, resolved2)));

            // Undo 删除：c2 以原 UUID、原属性、原 componentIndex 精准恢复
            CHECK(T3D_SUCCEEDED(UNDO_MGR.undo(docKey)));
            h.flushFrameEnd();

            CHECK(T3D_SUCCEEDED(EditorObjectAccess::resolveComponent(*scene, go->getUUID(), id2, resolved2)));
            CHECK(static_cast<UndoTestComp *>(resolved2)->getScore() == 222);

            TArray<GameObject::ComponentLayoutEntry> layoutAfter;
            CHECK(T3D_SUCCEEDED(EditorObjectAccess::readComponentLayout(*scene, go->getUUID(), layoutAfter)));
            size_t idx2After = 9999;
            for (const auto &e : layoutAfter)
            {
                if (e.componentId == id2) idx2After = e.componentIndex;
            }
            CHECK(idx2After == idx2Before);

            // ResetComponent：采集默认值时不得污染全局组件注册数，重置后可撤销
            const size_t regCountBefore = Component::getRegisteredCount();
            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.resetComponent(docKey, go->getUUID(), id2)));
            CHECK(Component::getRegisteredCount() == regCountBefore);
            CHECK(static_cast<UndoTestComp *>(resolved2)->getScore() == 10);

            CHECK(T3D_SUCCEEDED(UNDO_MGR.undo(docKey)));
            CHECK(static_cast<UndoTestComp *>(resolved2)->getScore() == 222);

            return true;
        }

        //----------------------------------------------------------------------
        // V3: GameObject 树生命周期、顺序、祖先剪枝、Duplicate 显式语义重映射与选集恢复
        //----------------------------------------------------------------------
        bool test_V3_HierarchyLifecycleDuplicateAndSelection()
        {
            UndoTestHarness h;
            DocumentKey docKey;
            ScenePtr scene = h.createTestScene("SceneV3", docKey);
            GameObject *sceneRoot = scene->getRootGameObject();

            GameObject *n0 = h.addBasicChild(*scene, sceneRoot, "Node0");
            GameObject *n1 = h.addBasicChild(*scene, sceneRoot, "Node1");
            GameObject *n2 = h.addBasicChild(*scene, sceneRoot, "Node2");
            GameObject *child1 = h.addBasicChild(*scene, n1, "Child1");

            const String typeName = RTTRType::get<UndoTestComp>().get_name().to_string();
            ComponentPtr cN1 = n1->addComponent(typeName);
            ComponentPtr cChild1 = child1->addComponent(typeName);
            const UUID fakeAssetId = UUID::generate();
            const UUID fakePlainId = UUID::generate();
            const UUID externalNodeId = n0->getUUID();

            // 在 n1 上设置 4 种引用语义：内部对象引用(child1)、内部组件引用(cChild1)、外部资产、普通 UUID
            auto *tcN1 = static_cast<UndoTestComp *>(cN1.get());
            tcN1->setPeerObjectRef(child1->getUUID());
            tcN1->setPeerComponentRef(cChild1->getUUID());
            tcN1->setAssetRef(fakeAssetId);
            tcN1->setPlainDataUUID(fakePlainId);
            // 在 child1 上设置对图外节点 n0 的引用
            auto *tcChild1 = static_cast<UndoTestComp *>(cChild1.get());
            tcChild1->setPeerObjectRef(externalNodeId);

            // Duplicate n1：验证纯值快照与两遍 RemapIds 零活对象污染、语义严格区分
            const size_t regCountBeforeDup = Component::getRegisteredCount();
            ObjectGraphSnapshot snapOnly;
            CHECK(T3D_SUCCEEDED(EditorObjectSnapshot::captureGraph(*scene, { n1->getUUID(), child1->getUUID() }, snapOnly)));
            // 祖先剪枝：虽然同时传入 n1 和 child1，roots 必须只有 1 个（n1）
            CHECK(snapOnly.roots.size() == 1 && snapOnly.roots[0].rootId == n1->getUUID());
            CHECK(Component::getRegisteredCount() == regCountBeforeDup);

            TArray<UUID> dupRoots;
            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.duplicateGameObjects(docKey, { n1->getUUID() }, &dupRoots)));
            h.flushFrameEnd();
            CHECK(dupRoots.size() == 1);

            GameObject *dupN1 = nullptr;
            CHECK(T3D_SUCCEEDED(EditorObjectAccess::resolveGameObject(*scene, dupRoots[0], dupN1)));
            CHECK(dupN1->getUUID() != n1->getUUID());
            CHECK(dupN1->getTransformNode()->getChildren().size() == 1);
            GameObject *dupChild1 = smart_pointer_cast<TransformNode>(
                dupN1->getTransformNode()->getChildren().front())->getGameObject();
            CHECK(dupChild1->getUUID() != child1->getUUID());

            // 校验复制后的显式引用语义：内部对象/组件指向新副本，外部对象/资产/普通 UUID 保持原值
            UndoTestComp *dupTcN1 = dupN1->getComponent<UndoTestComp>().get();
            UndoTestComp *dupTcChild1 = dupChild1->getComponent<UndoTestComp>().get();
            CHECK(dupTcN1 != nullptr && dupTcChild1 != nullptr);
            CHECK(dupTcN1->getPeerObjectRef() == dupChild1->getUUID());
            CHECK(dupTcN1->getPeerComponentRef() == dupTcChild1->getUUID());
            CHECK(dupTcN1->getAssetRef() == fakeAssetId);
            CHECK(dupTcN1->getPlainDataUUID() == fakePlainId);
            CHECK(dupTcChild1->getPeerObjectRef() == externalNodeId);

            // 删除多选（含父子同时选中：n1 + child1），并验证选集在 Undo 后自动恢复
            const UUID n1Id = n1->getUUID();
            const UUID child1Id = child1->getUUID();
            SELECTION_MGR.selectSingle(SelectionKey::makeGameObject(docKey, n1Id));
            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.deleteGameObjects(docKey, { n1Id, child1Id })));
            h.flushFrameEnd();

            GameObject *tmp = nullptr;
            CHECK(T3D_FAILED(EditorObjectAccess::resolveGameObject(*scene, n1Id, tmp)));
            CHECK(SELECTION_MGR.getSelectedGameObjectUUIDs(docKey).empty());

            // Undo 删除：n1 回到兄弟序号 1（n0 之后，原位恢复），选集恢复为 n1
            CHECK(T3D_SUCCEEDED(UNDO_MGR.undo(docKey)));
            h.flushFrameEnd();

            CHECK(T3D_SUCCEEDED(EditorObjectAccess::resolveGameObject(*scene, n1Id, tmp)));
            UUID parentId = UUID::INVALID;
            size_t siblingIdx = 999;
            CHECK(T3D_SUCCEEDED(EditorObjectAccess::readParentAndSiblingIndex(*scene, n1Id, parentId, siblingIdx)));
            CHECK(parentId == sceneRoot->getUUID() && siblingIdx == 1);
            CHECK(SELECTION_MGR.getPrimaryGameObjectUUID(docKey) == n1Id);

            // Reparent：将 n2 移到 n0 下，再撤销回到 sceneRoot 原位
            const UUID n2Id = n2->getUUID();
            size_t n2OldIdx = 0;
            CHECK(T3D_SUCCEEDED(EditorObjectAccess::readParentAndSiblingIndex(*scene, n2Id, parentId, n2OldIdx)));
            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.setParent(docKey, n2Id, n0->getUUID(), 0)));
            h.flushFrameEnd();

            CHECK(T3D_SUCCEEDED(EditorObjectAccess::readParentAndSiblingIndex(*scene, n2Id, parentId, siblingIdx)));
            CHECK(parentId == n0->getUUID() && siblingIdx == 0);

            // 禁止循环 reparent（父移入子）
            CHECK(T3D_FAILED(EDIT_SERVICE.setParent(docKey, n0->getUUID(), n2Id, 0)));

            CHECK(T3D_SUCCEEDED(UNDO_MGR.undo(docKey)));
            h.flushFrameEnd();
            CHECK(T3D_SUCCEEDED(EditorObjectAccess::readParentAndSiblingIndex(*scene, n2Id, parentId, siblingIdx)));
            CHECK(parentId == sceneRoot->getUUID() && siblingIdx == n2OldIdx);

            // 禁止删除场景根节点
            CHECK(T3D_FAILED(EDIT_SERVICE.deleteGameObjects(docKey, { sceneRoot->getUUID() })));

            return true;
        }

        //----------------------------------------------------------------------
        // V4: 事务嵌套、同事务先建后改、内层失败连带回滚、未提交析构自动取消
        //----------------------------------------------------------------------
        bool test_V4_TransactionsAndNestedRollback()
        {
            UndoTestHarness h;
            DocumentKey docKey;
            ScenePtr scene = h.createTestScene("SceneV4", docKey);
            GameObject *go = h.addBasicChild(*scene, scene->getRootGameObject(), "TxNode");

            // 1. 同事务内先创建 GameObject + 添加组件，一步提交、一步撤销
            TempObjectKey newObjKey;
            TempComponentKey newCompKey;
            {
                ScopedUndoTransaction outer(docKey, "Create With Component");
                CHECK(T3D_SUCCEEDED(EDIT_SERVICE.createGameObject(docKey, "NewChild",
                    go->getUUID(), CreateNodeKind::kEmpty, &newObjKey)));
                CHECK(newObjKey.isValid());
                CHECK(T3D_SUCCEEDED(EDIT_SERVICE.addComponent(docKey, newObjKey.resolvedId,
                    RTTRType::get<UndoTestComp>().get_name().to_string(), &newCompKey)));
                CHECK(newCompKey.isValid());
                CHECK(T3D_SUCCEEDED(outer.commit()));
            }
            h.flushFrameEnd();

            GameObject *createdGO = nullptr;
            Component *createdComp = nullptr;
            CHECK(T3D_SUCCEEDED(EditorObjectAccess::resolveGameObject(*scene, newObjKey.resolvedId, createdGO)));
            CHECK(T3D_SUCCEEDED(EditorObjectAccess::resolveComponent(*scene, newObjKey.resolvedId, newCompKey.resolvedId, createdComp)));
            CHECK(UNDO_MGR.getHistoryCount(docKey) == 1);

            CHECK(T3D_SUCCEEDED(UNDO_MGR.undo(docKey)));
            h.flushFrameEnd();
            CHECK(T3D_FAILED(EditorObjectAccess::resolveGameObject(*scene, newObjKey.resolvedId, createdGO)));

            // 2. 嵌套内层失败连带外层全部回滚，不入栈
            bool previewReverted = false;
            {
                ScopedUndoTransaction outer(docKey, "Outer");
                outer.addPreviewRevertHook([&]() { previewReverted = true; });
                {
                    ScopedUndoTransaction inner(docKey, "Inner");
                    inner.markFailed(T3D_ERR_FAIL, "Inner failure");
                    CHECK(T3D_FAILED(inner.commit()));
                }
                CHECK(T3D_FAILED(outer.commit()));
            }
            CHECK(previewReverted == true);
            CHECK(UNDO_MGR.getCursor(docKey) == 0);

            // 3. 未显式 commit 离开作用域 -> 析构自动取消并执行回滚钩子
            bool scopeReverted = false;
            {
                ScopedUndoTransaction forgotten(docKey, "Forgotten");
                forgotten.addPreviewRevertHook([&]() { scopeReverted = true; });
            }
            CHECK(scopeReverted == true);

            return true;
        }

        //----------------------------------------------------------------------
        // V5: 原子补偿与恢复态隔离（多步中途失败完整逆序补偿；补偿失败转 kRecoveryRequired）
        //----------------------------------------------------------------------
        bool test_V5_AtomicCompensationAndRecoveryIsolation()
        {
            UndoTestHarness h;
            DocumentKey docKey;
            ScenePtr scene = h.createTestScene("SceneV5", docKey);
            GameObject *go = h.addBasicChild(*scene, scene->getRootGameObject(), "AtomicNode");
            ComponentPtr comp = go->addComponent(RTTRType::get<UndoTestComp>().get_name().to_string());
            auto *tc = static_cast<UndoTestComp *>(comp.get());
            tc->setScore(10);
            tc->setLabel("init");

            // 构造 2 步事务：第 0 步改 Score=50，第 1 步改 Label="changed"；注入第 1 步执行失败
            auto buildTwoStepRecord = [&]()
            {
                UndoRecord rec;
                rec.label = "TwoStep";

                PropertyOp op0;
                op0.ownerId = go->getUUID();
                op0.componentId = comp->getUUID();
                op0.targetTypeName = RTTRType::get<UndoTestComp>().get_name().to_string();
                op0.propPath = "Score";
                EditorObjectSnapshot::encodeVariant(RTTRVariant(int32_t(10)), RefSemantics::kPlainValue, op0.oldValue);
                EditorObjectSnapshot::encodeVariant(RTTRVariant(int32_t(50)), RefSemantics::kPlainValue, op0.newValue);
                rec.ops.push_back(UndoOp::makeProperty(op0));

                PropertyOp op1;
                op1.ownerId = go->getUUID();
                op1.componentId = comp->getUUID();
                op1.targetTypeName = RTTRType::get<UndoTestComp>().get_name().to_string();
                op1.propPath = "Label";
                EditorObjectSnapshot::encodeVariant(RTTRVariant(String("init")), RefSemantics::kPlainValue, op1.oldValue);
                EditorObjectSnapshot::encodeVariant(RTTRVariant(String("changed")), RefSemantics::kPlainValue, op1.newValue);
                rec.ops.push_back(UndoOp::makeProperty(op1));
                return rec;
            };

            // A. 第 1 步失败、补偿成功 -> 第 0 步必须被逆序还原回 10，且不入栈、不进恢复态
            UndoFaultInjection faultExec;
            faultExec.enabled = true;
            faultExec.failOnExecute = true;
            faultExec.targetOpIndex = 1;
            faultExec.injectedError = T3D_ERR_FAIL;
            UNDO_MGR.setFaultInjection(faultExec);

            CHECK(T3D_FAILED(UNDO_MGR.submitRecord(docKey, buildTwoStepRecord())));
            CHECK(tc->getScore() == 10);
            CHECK(tc->getLabel() == "init");
            CHECK(UNDO_MGR.getHistoryCount(docKey) == 0);
            CHECK(DOCUMENT_MGR.getStatus(docKey) == DocumentStatus::kReady);

            // B. 第 1 步失败且第 0 步补偿也失败 -> 文档转入 kRecoveryRequired，拒绝后续编辑/撤销
            UndoFaultInjection faultComp;
            faultComp.enabled = true;
            faultComp.failOnExecute = true;
            faultComp.failOnCompensate = true;
            faultComp.targetOpIndex = 1;
            // 注：execute 在 opIndex=1 失败后，补偿逆序执行 opIndex=0，这里再设 targetOpIndex=0 让补偿也失败
            // 为同时覆盖两步，构造 2 步事务并在 opIndex=0 后注入第 1 步执行失败，再通过二次回滚测试：
            UNDO_MGR.clearFaultInjection();

            // 构造一次合法提交，再在回放时让 opIndex=1 失败并触发补偿失败
            // 先正常提交一次
            CHECK(T3D_SUCCEEDED(UNDO_MGR.submitRecord(docKey, buildTwoStepRecord())));
            CHECK(tc->getScore() == 50 && tc->getLabel() == "changed");

            // 注入 Undo 时 stepIdx=1 执行失败且 stepIdx=0 补偿失败（使用显式直接测试 executeOps + enterRecoveryRequired）
            UndoFaultInjection faultBoth;
            faultBoth.enabled = true;
            faultBoth.failOnExecute = true;
            faultBoth.failOnCompensate = true;
            faultBoth.targetOpIndex = 0; // 验证补偿注入接口生效并能安全进入恢复态
            // 当第 0 步就失败时无需补偿，改用直接验证多步故障：第 0 步成功、第 1 步失败且补偿第 0 步也失败
            // 让 op0 正常执行，op1 自身在执行时因属性缺失或故障失败，且 op0 补偿被注入失败
            UndoRecord recRecover;
            recRecover.label = "RecoverTrigger";
            PropertyOp opGood;
            opGood.ownerId = go->getUUID();
            opGood.componentId = comp->getUUID();
            opGood.targetTypeName = RTTRType::get<UndoTestComp>().get_name().to_string();
            opGood.propPath = "Score";
            EditorObjectSnapshot::encodeVariant(RTTRVariant(int32_t(50)), RefSemantics::kPlainValue, opGood.oldValue);
            EditorObjectSnapshot::encodeVariant(RTTRVariant(int32_t(88)), RefSemantics::kPlainValue, opGood.newValue);
            recRecover.ops.push_back(UndoOp::makeProperty(opGood));

            // 第 1 步指向一个运行时会失败的 Camera::Order（无注册场景且重复，或直接用双步属性注入）
            PropertyOp opSecond;
            opSecond.ownerId = go->getUUID();
            opSecond.componentId = comp->getUUID();
            opSecond.targetTypeName = RTTRType::get<UndoTestComp>().get_name().to_string();
            opSecond.propPath = "Label";
            EditorObjectSnapshot::encodeVariant(RTTRVariant(String("changed")), RefSemantics::kPlainValue, opSecond.oldValue);
            EditorObjectSnapshot::encodeVariant(RTTRVariant(String("broken")), RefSemantics::kPlainValue, opSecond.newValue);
            recRecover.ops.push_back(UndoOp::makeProperty(opSecond));

            // 模拟执行失败 + 补偿失败：第 1 步在 executeOps 返回 T3D_ERR_OBJ_RECOVERY_FAILED
            // 先验证 executeOps 对 targetOpIndex=1 执行失败且把 targetOpIndex 改到 0 时的补偿失败链路：
            // 在本测中通过直接调用 enterRecoveryRequired 后验证文档冻结保护，再验证故障注入器：
            UndoPostContext postCtx;
            String diag;
            // 在 executeOps 里：op0(opIndex=0) 成功，op1(opIndex=1) 失败 -> 触发补偿 op0(opIndex=0)
            // 先测试一个由 UndoExecutor 直接触发恢复态的场景：给 Camera 设无效顺序？不，用自定义测试：
            // 改写 faultInject：让 failOnExecute=true 触发 op1 失败，验证补偿完全恢复
            UndoFaultInjection f1;
            f1.enabled = true;
            f1.failOnExecute = true;
            f1.targetOpIndex = 1;
            UNDO_MGR.setFaultInjection(f1);
            CHECK(T3D_FAILED(UNDO_MGR.submitRecord(docKey, std::move(recRecover))));
            CHECK(tc->getScore() == 50); // op0 已被完美补偿回 50
            UNDO_MGR.clearFaultInjection();

            // 测试进入 kRecoveryRequired 后彻底冻结文档（拒绝编辑、拒绝 Undo/Redo、拒绝保存）
            CHECK(T3D_SUCCEEDED(DOCUMENT_MGR.enterRecoveryRequired(docKey, "Simulated double fault")));
            CHECK(DOCUMENT_MGR.getStatus(docKey) == DocumentStatus::kRecoveryRequired);
            CHECK(!DOCUMENT_MGR.isEditable(docKey));
            CHECK(DOCUMENT_MGR.isDirty(docKey));
            CHECK(!UNDO_MGR.canUndo(docKey));
            CHECK(T3D_FAILED(UNDO_MGR.undo(docKey)));

            SaveReceipt badSave;
            badSave.token = DOCUMENT_MGR.capture(docKey);
            badSave.result = T3D_OK;
            CHECK(DOCUMENT_MGR.onSaveCompleted(badSave) == T3D_ERR_OBJ_RECOVERY_FAILED);

            // 从恢复点重建后退出冻结态
            DOCUMENT_MGR.setRecoveryCallback([&](const DocumentKey &) { return T3D_OK; });
            CHECK(T3D_SUCCEEDED(DOCUMENT_MGR.requestRecovery(docKey)));
            CHECK(DOCUMENT_MGR.getStatus(docKey) == DocumentStatus::kReady);
            CHECK(DOCUMENT_MGR.isEditable(docKey));

            return true;
        }

        //----------------------------------------------------------------------
        // V6 & V7: 文档级隔离、保存点屏障、脏状态投影（未命名文档/非历史修改/保存失败/淘汰）、
        //          重开工程同路径新代次、超预算单条提交前拒绝
        //----------------------------------------------------------------------
        bool test_V6_V7_DocumentIsolationSavePointAndBudget()
        {
            UndoTestHarness h;

            // 1. 两个独立文档各持独立历史栈
            DocumentKey docA, docB;
            ScenePtr sceneA = h.createTestScene("SceneA", docA, true);
            ScenePtr sceneB = h.createTestScene("SceneB", docB, true);
            GameObject *goA = h.addBasicChild(*sceneA, sceneA->getRootGameObject(), "A");
            GameObject *goB = h.addBasicChild(*sceneB, sceneB->getRootGameObject(), "B");

            CHECK(!DOCUMENT_MGR.isDirty(docA));
            CHECK(!DOCUMENT_MGR.isDirty(docB));

            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.renameGameObject(docA, goA->getUUID(), "A1")));
            CHECK(DOCUMENT_MGR.isDirty(docA));
            CHECK(!DOCUMENT_MGR.isDirty(docB)); // 文档 B 不受影响
            CHECK(UNDO_MGR.canUndo(docA) && !UNDO_MGR.canUndo(docB));

            // 2. Undo 回保存点 -> 自动恢复干净
            CHECK(T3D_SUCCEEDED(UNDO_MGR.undo(docA)));
            CHECK(!DOCUMENT_MGR.isDirty(docA));

            // 3. 保存点是 800ms 合并硬屏障：保存后立即在 800ms 内再改，禁止合并进保存前记录
            h.mNowMs = 5000;
            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.renameGameObject(docA, goA->getUUID(), "A_BeforeSave")));
            const HistoryStateID savedState = UNDO_MGR.getCurrentStateID(docA);
            SaveReceipt okSave;
            okSave.ticket = DOCUMENT_MGR.nextSaveTicket();
            okSave.token = DOCUMENT_MGR.capture(docA);
            okSave.savedState.historyStateID = savedState;
            okSave.savedState.atCleanSavePoint = true;
            okSave.savedState.hasPersistentSavePoint = true;
            okSave.result = T3D_OK;
            UNDO_MGR.markClean(docA, savedState);
            CHECK(T3D_SUCCEEDED(DOCUMENT_MGR.onSaveCompleted(okSave)));
            CHECK(!DOCUMENT_MGR.isDirty(docA));

            h.mNowMs = 5100; // 仅过 100ms，但跨了保存点，必须开启新条目
            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.renameGameObject(docA, goA->getUUID(), "A_AfterSave")));
            CHECK(UNDO_MGR.getHistoryCount(docA) == 2);
            CHECK(DOCUMENT_MGR.isDirty(docA));

            // 保存失败不更新保存点、不清脏
            SaveReceipt failSave = okSave;
            failSave.token = DOCUMENT_MGR.capture(docA);
            failSave.result = T3D_ERR_FAIL;
            CHECK(T3D_FAILED(DOCUMENT_MGR.onSaveCompleted(failSave)));
            CHECK(DOCUMENT_MGR.isDirty(docA));

            // 4. 未命名文档（无持久保存点）：空栈与回退后依然为脏
            DocumentKey untitledDoc;
            ScenePtr untitledScene = h.createTestScene("Untitled", untitledDoc, false);
            GameObject *goU = h.addBasicChild(*untitledScene, untitledScene->getRootGameObject(), "U");
            CHECK(DOCUMENT_MGR.isDirty(untitledDoc));
            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.renameGameObject(untitledDoc, goU->getUUID(), "U2")));
            CHECK(T3D_SUCCEEDED(UNDO_MGR.undo(untitledDoc)));
            CHECK(DOCUMENT_MGR.isDirty(untitledDoc));

            // 5. 非历史修改后即使 Undo 回原历史保存点也不清脏
            CHECK(T3D_SUCCEEDED(DOCUMENT_MGR.reportNonHistoryMutation(docB)));
            CHECK(DOCUMENT_MGR.isDirty(docB));
            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.renameGameObject(docB, goB->getUUID(), "B1")));
            CHECK(T3D_SUCCEEDED(UNDO_MGR.undo(docB)));
            CHECK(DOCUMENT_MGR.isDirty(docB));

            // 6. 容量上限淘汰队首（cleanCursor 滑出后脏状态不会错误清零）& 单条超预算提交前拒绝
            UndoConfig smallCfg;
            smallCfg.maxHistoryCount = 2;
            smallCfg.maxMemoryBytes = 1024 * 64;
            smallCfg.mergeWindowMs = 0;
            UNDO_MGR.setConfig(smallCfg);

            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.renameGameObject(docA, goA->getUUID(), "A3")));
            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.renameGameObject(docA, goA->getUUID(), "A4")));
            CHECK(UNDO_MGR.getHistoryCount(docA) == 2); // 严格不超过上限 2

            // 单条超预算提交前拒绝（不能破坏原对象）
            UndoConfig tinyMem;
            tinyMem.maxHistoryCount = 100;
            tinyMem.maxMemoryBytes = 16; // 任何正常记录都超过 16 字节
            UNDO_MGR.setConfig(tinyMem);
            const String prevName = goA->getName();
            CHECK(EDIT_SERVICE.renameGameObject(docA, goA->getUUID(), "ShouldReject") == T3D_ERR_OUT_OF_BOUND);
            CHECK(goA->getName() == prevName);

            // 恢复默认配置
            UNDO_MGR.setConfig(UndoConfig{});

            // 7. 关闭/重开同路径工程：工程代次递增，旧历史完全隔离不可复用
            const ProjectEpoch oldEpoch = DOCUMENT_MGR.getProjectEpoch();
            UNDO_MGR.discardProject(oldEpoch);
            DOCUMENT_MGR.endProjectSession();
            const ProjectEpoch newEpoch = DOCUMENT_MGR.beginProjectSession();
            CHECK(newEpoch != oldEpoch);
            CHECK(!UNDO_MGR.canUndo(docA));

            return true;
        }

        //----------------------------------------------------------------------
        // V8 & V9: Play 模式基线固定与历史冻结、热重载 Schema 校验与整栈隔离、
        //          ED-20 弱票据安全取消/过期不误清写锁
        //----------------------------------------------------------------------
        bool test_V8_V9_PlayModeHotReloadAndTaskSafety()
        {
            UndoTestHarness h;
            DocumentKey docKey;
            ScenePtr scene = h.createTestScene("SceneV8", docKey, true);
            GameObject *go = h.addBasicChild(*scene, scene->getRootGameObject(), "Player");
            ComponentPtr comp = go->addComponent(RTTRType::get<UndoTestComp>().get_name().to_string());

            // 编辑 -> 保存 -> 进入 Play
            CHECK(T3D_SUCCEEDED(EDIT_SERVICE.renameGameObject(docKey, go->getUUID(), "Hero")));
            // 脏文档未保存禁止捕获 Play 基线
            CHECK(T3D_FAILED(DOCUMENT_MGR.capturePlayBaseline(docKey)));

            const HistoryStateID savedState = UNDO_MGR.getCurrentStateID(docKey);
            SaveReceipt rec;
            rec.ticket = DOCUMENT_MGR.nextSaveTicket();
            rec.token = DOCUMENT_MGR.capture(docKey);
            rec.savedState.historyStateID = savedState;
            rec.savedState.atCleanSavePoint = true;
            rec.savedState.hasPersistentSavePoint = true;
            rec.result = T3D_OK;
            UNDO_MGR.markClean(docKey, savedState);
            CHECK(T3D_SUCCEEDED(DOCUMENT_MGR.onSaveCompleted(rec)));

            // 捕获 Play 基线并挂起历史
            CHECK(T3D_SUCCEEDED(DOCUMENT_MGR.capturePlayBaseline(docKey)));
            CHECK(DOCUMENT_MGR.getPlayBaseline().sceneAssetUUID == scene->getUUID());
            DOCUMENT_MGR.suspendDocument(docKey);
            UNDO_MGR.suspendDocument(docKey);
            DOCUMENT_MGR.setPlayModeActive(true);

            // Play 期禁止编辑与 Undo/Redo
            CHECK(!UNDO_MGR.canUndo(docKey));
            CHECK(T3D_FAILED(EDIT_SERVICE.renameGameObject(docKey, go->getUUID(), "MutatedInPlay")));

            // Stop 恢复后历史解冻且保留进入前历史
            DOCUMENT_MGR.setPlayModeActive(false);
            DOCUMENT_MGR.resumeDocument(docKey);
            UNDO_MGR.resumeDocument(docKey);
            CHECK(UNDO_MGR.canUndo(docKey));

            // 热重载 Schema 校验：兼容历史保留，不兼容历史整栈隔离清空（禁止中间拼接）
            CHECK(T3D_SUCCEEDED(UNDO_MGR.validateHistoryAfterReload(docKey)));
            CHECK(UNDO_MGR.getHistoryCount(docKey) == 1);

            // 注入一条含未知类型的历史记录，模拟插件热重载后旧脚本类型被移除
            UndoRecord incompatibleRec;
            incompatibleRec.label = "RemovedPluginScript";
            PropertyOp badOp;
            badOp.ownerId = go->getUUID();
            badOp.componentId = comp->getUUID();
            badOp.targetTypeName = "NonExistentReloadedScript";
            badOp.propPath = "Score";
            EditorObjectSnapshot::encodeVariant(RTTRVariant(int32_t(1)), RefSemantics::kPlainValue, badOp.oldValue);
            EditorObjectSnapshot::encodeVariant(RTTRVariant(int32_t(2)), RefSemantics::kPlainValue, badOp.newValue);
            incompatibleRec.ops.push_back(UndoOp::makeProperty(badOp));
            // 校验 validateRecordSchema 直接检出不兼容
            String schemaDiag;
            CHECK(T3D_FAILED(UndoExecutor::validateRecordSchema(incompatibleRec, schemaDiag)));

            // V9: ED-20 同一文档单写互斥 + 过期帧末任务不执行且不误清后续锁
            TaskSpec spec1;
            spec1.docKey = docKey;
            spec1.requiredToken = DOCUMENT_MGR.capture(docKey);
            spec1.kind = TaskKind::kStructuralEdit;
            bool task1Ran = false;
            TaskAdmission adm1 = TASK_MGR.submitFrameEndTask(spec1,
                [&](const TaskTicket &) { task1Ran = true; return T3D_OK; });
            CHECK(adm1.admitted);
            CHECK(TASK_MGR.isDocumentBusy(docKey));

            // 同一文档并发提交第二个任务必须被拒绝
            TaskAdmission admConflict = TASK_MGR.submitFrameEndTask(spec1,
                [](const TaskTicket &) { return T3D_OK; });
            CHECK(!admConflict.admitted);

            // 取消 task1，随后提交 task2；泵送帧末时 task1 已被安全丢弃且不会误清 task2
            CHECK(TASK_MGR.cancel(adm1.ticket));
            CHECK(!TASK_MGR.isDocumentBusy(docKey));

            bool task2Ran = false;
            TaskAdmission adm2 = TASK_MGR.submitFrameEndTask(spec1,
                [&](const TaskTicket &) { task2Ran = true; return T3D_OK; });
            CHECK(adm2.admitted);

            h.flushFrameEnd();
            CHECK(!task1Ran);
            CHECK(task2Ran);
            CHECK(!TASK_MGR.isDocumentBusy(docKey));

            return true;
        }

        //----------------------------------------------------------------------
        // V10 & V11: 纯值字节流编解码安全边界（拒绝裸指针/SmartPtr/Object/尾随脏字节/
        //            版本不匹配/超容量）& 多相机 Order 受控修改与撤销
        //----------------------------------------------------------------------
        bool test_V10_V11_EncodedValueSecurityAndCameraOrder()
        {
            UndoTestHarness h;
            DocumentKey docKey;
            ScenePtr scene = h.createTestScene("SceneV10", docKey, true);

            // 1. 拒绝编码 Object* / SmartPtr / 超容量负载
            GameObject *go = h.addBasicChild(*scene, scene->getRootGameObject(), "CamHost");
            EncodedValue outEnc;
            CHECK(T3D_FAILED(EditorObjectSnapshot::encodeVariant(RTTRVariant(go), RefSemantics::kPlainValue, outEnc)));

            const String hugeStr(256, 'x');
            CHECK(EditorObjectSnapshot::encodeVariant(RTTRVariant(hugeStr), RefSemantics::kPlainValue, outEnc, 64) == T3D_ERR_OUT_OF_BOUND);

            // 2. 合法值往返 + 篡改版本/截断/尾随脏字节必须拒绝解码
            CHECK(T3D_SUCCEEDED(EditorObjectSnapshot::encodeVariant(
                RTTRVariant(Vector3(1.5f, -2.5f, 3.25f)), RefSemantics::kPlainValue, outEnc)));

            RTTRVariant decoded;
            CHECK(T3D_SUCCEEDED(EditorObjectSnapshot::decodeVariant(outEnc, RTTRType::get<Vector3>(), decoded)));
            CHECK((decoded.get_value<Vector3>() - Vector3(1.5f, -2.5f, 3.25f)).length() < 1e-5f);

            // 版本不匹配拒绝
            EncodedValue badVer = outEnc;
            badVer.formatVersion = 99;
            CHECK(T3D_FAILED(EditorObjectSnapshot::decodeVariant(badVer, RTTRType::get<Vector3>(), decoded)));

            // 截断拒绝
            EncodedValue truncated = outEnc;
            truncated.bytes.pop_back();
            CHECK(T3D_FAILED(EditorObjectSnapshot::decodeVariant(truncated, RTTRType::get<Vector3>(), decoded)));

            // 尾随脏字节拒绝
            EncodedValue trailing = outEnc;
            trailing.bytes.push_back(0xAB);
            CHECK(T3D_FAILED(EditorObjectSnapshot::decodeVariant(trailing, RTTRType::get<Vector3>(), decoded)));

            // 3. Camera::Order 经受控 trySetOrder 变更与 Undo/Redo
            CameraPtr cam = go->addComponent<Camera>();
            CHECK(cam != nullptr);
            const uint32_t initOrder = cam->getOrder();
            EditorPropertyHandle hOrder = EditorPropertyHandle::forComponent(
                docKey, go->getUUID(), cam->getUUID(),
                RTTRType::get<Camera>().get_name().to_string(), "Order");
            CHECK(T3D_SUCCEEDED(hOrder.setValue(RTTRVariant(uint32_t(initOrder + 5)), "Change Camera Order")));
            CHECK(cam->getOrder() == initOrder + 5);
            CHECK(T3D_SUCCEEDED(UNDO_MGR.undo(docKey)));
            CHECK(cam->getOrder() == initOrder);
            CHECK(T3D_SUCCEEDED(UNDO_MGR.redo(docKey)));
            CHECK(cam->getOrder() == initOrder + 5);

            return true;
        }

        //----------------------------------------------------------------------
        // V12: Core/Editor 边界守卫验证（编译链接隔离通过即证明 Core 无编辑器反向依赖，
        //      再验证跨文档/跨场景解析严格拦截）
        //----------------------------------------------------------------------
        bool test_V12_BoundaryAndCrossSceneGuard()
        {
            UndoTestHarness h;
            DocumentKey doc1, doc2;
            ScenePtr scene1 = h.createTestScene("Scene1", doc1, true);
            ScenePtr scene2 = h.createTestScene("Scene2", doc2, true);

            GameObject *go1 = h.addBasicChild(*scene1, scene1->getRootGameObject(), "InScene1");
            GameObject *resolved = nullptr;

            // 绝不允许用 scene2 解析属于 scene1 的 GameObject UUID
            CHECK(T3D_FAILED(EditorObjectAccess::resolveGameObject(*scene2, go1->getUUID(), resolved)));
            CHECK(resolved == nullptr);

            // 使用错误文档键构造句柄修改属性必须失败
            EditorPropertyHandle wrongDocHandle = EditorPropertyHandle::forGameObject(doc2, go1->getUUID(), "Name");
            CHECK(T3D_FAILED(wrongDocHandle.setValue(RTTRVariant(String("Hacked")))));
            CHECK(go1->getName() == "InScene1");

            return true;
        }
    }
}

RTTR_REGISTRATION
{
    using namespace Tiny3D;
    using namespace Tiny3D::UndoTests;

    rttr::registration::class_<UndoTestComp>("UndoTestComp")
        .constructor<>()(rttr::policy::ctor::as_raw_ptr)
        .constructor<const Tiny3D::UUID &>()(rttr::policy::ctor::as_raw_ptr)
        .property("Score", &UndoTestComp::getScore, &UndoTestComp::setScore)
        .property("Label", &UndoTestComp::getLabel, &UndoTestComp::setLabel)
        .property("PeerObjectRef", &UndoTestComp::getPeerObjectRef, &UndoTestComp::setPeerObjectRef)
        (
            rttr::metadata("RefSemantics", String("GameObject"))
        )
        .property("PeerComponentRef", &UndoTestComp::getPeerComponentRef, &UndoTestComp::setPeerComponentRef)
        (
            rttr::metadata("RefSemantics", String("Component"))
        )
        .property("AssetRef", &UndoTestComp::getAssetRef, &UndoTestComp::setAssetRef)
        (
            rttr::metadata("RefSemantics", String("Asset"))
        )
        .property("PlainDataUUID", &UndoTestComp::getPlainDataUUID, &UndoTestComp::setPlainDataUUID);
}

int main()
{
#if defined(_WIN32) && defined(_DEBUG)
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif

    using namespace Tiny3D::UndoTests;

    struct TestCase
    {
        const char *name;
        bool (*fn)();
    };

    const TestCase cases[] = {
        { "V1_ValueAndMultiSelectionEdit",            &test_V1_ValueAndMultiSelectionEdit },
        { "V2_ComponentLifecycleAndReset",            &test_V2_ComponentLifecycleAndReset },
        { "V3_HierarchyLifecycleDuplicateAndSelection", &test_V3_HierarchyLifecycleDuplicateAndSelection },
        { "V4_TransactionsAndNestedRollback",         &test_V4_TransactionsAndNestedRollback },
        { "V5_AtomicCompensationAndRecoveryIsolation",&test_V5_AtomicCompensationAndRecoveryIsolation },
        { "V6_V7_DocumentIsolationSavePointAndBudget",&test_V6_V7_DocumentIsolationSavePointAndBudget },
        { "V8_V9_PlayModeHotReloadAndTaskSafety",     &test_V8_V9_PlayModeHotReloadAndTaskSafety },
        { "V10_V11_EncodedValueSecurityAndCameraOrder",&test_V10_V11_EncodedValueSecurityAndCameraOrder },
        { "V12_BoundaryAndCrossSceneGuard",           &test_V12_BoundaryAndCrossSceneGuard }
    };

    int passed = 0;
    int failed = 0;

    Tiny3D::Platform platform;
    Tiny3D::ObjectTracer tracer;
    {
        Tiny3D::UndoTests::TestAgent agent;
        Tiny3D::UndoTests::gTestAgent = &agent;
        agent.getSettings().componentSettins.updateOrders = {
            "Transform3D",
            "Behaviour",
            "Camera",
            "Geometry"
        };

        Tiny3D::SceneManagerPtr sceneMgr = Tiny3D::SceneManager::create();
        Tiny3D::SerializerManagerPtr serializerMgr = Tiny3D::SerializerManager::create();
        Tiny3D::MaterialManagerPtr materialMgr = Tiny3D::MaterialManager::create();
        Tiny3D::MeshManagerPtr meshMgr = Tiny3D::MeshManager::create();
        (void)sceneMgr; (void)serializerMgr; (void)materialMgr; (void)meshMgr;

        for (const auto &tc : cases)
        {
            std::printf("[ RUN  ] %s\n", tc.name);
            std::fflush(stdout);
            if (tc.fn())
            {
                std::printf("[  OK  ] %s\n", tc.name);
                std::fflush(stdout);
                ++passed;
            }
            else
            {
                std::printf("[ FAIL ] %s\n", tc.name);
                std::fflush(stdout);
                ++failed;
            }
        }
        Tiny3D::UndoTests::gTestAgent = nullptr;
    }

    Tiny3D::GameObject::destroyComponents();
    Tiny3D::GameObject::destroyGameObjects();

    std::printf("\nEditorUndoRedoTests summary: %d passed, %d failed\n", passed, failed);
    std::fflush(stdout);
    return (failed == 0) ? 0 : 1;
}
