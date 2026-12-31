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


#include "PlayModeController.h"

#include "EditorEventDefine.h"
#include "EditorSceneImpl.h"
#include "ProjectManager.h"
#include "CppBuildSystem.h"
#include "Documents/EditorDocumentManager.h"
#include "Tasks/EditorTaskManager.h"
#include "SelectionManager.h"
#include "Undo/UndoManager.h"
#include "Edit/EditorEditService.h"


namespace Tiny3D
{
    NS_BEGIN(Editor)

    //--------------------------------------------------------------------------

    TResult PlayModeController::onProjectOpened()
    {
        const ProjectSettings &settings = PROJECT_MGR.getProjectSettings();

        const String pluginName = settings.GamePluginName.empty()
            ? PROJECT_MGR.getProjectName() : settings.GamePluginName;

        CPP_BUILD_SYS.attachProject(PROJECT_MGR.getProjectPath(), pluginName,
            settings.CppSourceRelativePath);

        if (!CPP_BUILD_SYS.hasCppSources())
        {
            // 没有业务 C++ 源码目录的纯资源工程照常使用
            EDITOR_LOG_INFO("Project has no game plugin C++ sources, skipping C++ build.");
            return T3D_OK;
        }

        // 上次会话残留的影子副本，此刻一定已经解锁，全部清掉
        CPP_BUILD_SYS.cleanShadowAssemblies("");

        // 产物过期就先编一次。这一处刻意保持同步：场景反序列化必须等业务类型注册进
        // RTTR，改成异步就要把整个工程打开时序拆散，而这发生在启动阶段，等一下可以接受。
        // 编不过也不该拦住工程打开——用户很可能正是要进来改代码把它修好的，只是这种
        // 情况下场景里的自定义组件会缺失。
        if (CPP_BUILD_SYS.needsBuild(CppBuildSystem::Variant::kEditor))
        {
            String output;
            if (T3D_FAILED(CPP_BUILD_SYS.build(CppBuildSystem::Variant::kEditor, output)))
            {
                EDITOR_LOG_ERROR("Failed to build game plugin while opening the project. "
                    "Custom components in scenes will not be recognized until it builds.");
                return T3D_OK;
            }
        }

        return loadGamePlugin();
    }

    //--------------------------------------------------------------------------

    void PlayModeController::onProjectClosing()
    {
        if (isPlaying())
        {
            T3D_AGENT.exitPlayMode();
            ImTheme::setTintActive(false);
        }

        // 后台构建还在跑就没必要再落地了，工程都要关了。detachProject() 会等线程收工
        mPendingAction = PendingAction::kNone;
        mPendingBuildResult = false;

        unloadGamePlugin();

        // 卸载后所有影子副本都已解锁，扫一遍清空
        CPP_BUILD_SYS.cleanShadowAssemblies("");
        CPP_BUILD_SYS.detachProject();
    }

    //--------------------------------------------------------------------------

    void PlayModeController::onFrameUpdate()
    {
        if (mPendingAction == PendingAction::kNone || mPendingBuildResult)
        {
            return;
        }

        const CppBuildSystem::BuildState state = CPP_BUILD_SYS.pollBuildState();

        if (state == CppBuildSystem::BuildState::kRunning)
        {
            return;
        }

        const bool succeeded = (state == CppBuildSystem::BuildState::kSucceeded);

        // 热重载会把场景连同它的 GPU 资源销毁重建，只能在帧末安全点做。这中间
        // mPendingAction 保持不变，菜单继续置灰，用户点不进来。
        mPendingBuildResult = true;
        T3D_AGENT.postFrameEndTask([this, succeeded]()
            {
                const PendingAction action = mPendingAction;

                mPendingAction = PendingAction::kNone;
                mPendingBuildResult = false;

                onBuildFinished(action, succeeded);
            });
    }

    //--------------------------------------------------------------------------

    bool PlayModeController::canPlay() const
    {
        if (!PROJECT_MGR.isProjectOpened())
        {
            return false;
        }

        if (isBuildInFlight())
        {
            return false;
        }

        return EditorScene::getInstancePtr() != nullptr
            && EDITOR_SCENE.getRuntimeScene() != nullptr;
    }

    //--------------------------------------------------------------------------

    TResult PlayModeController::loadGamePlugin()
    {
        if (isGamePluginLoaded())
        {
            return T3D_OK;
        }

        if (!CPP_BUILD_SYS.hasCppSources())
        {
            return T3D_OK;
        }

        const String assembly =
            CPP_BUILD_SYS.getAssemblyPath(CppBuildSystem::Variant::kEditor);

        if (!Dir::exists(assembly))
        {
            EDITOR_LOG_WARNING("Game plugin assembly [%s] not found, nothing to load.",
                assembly.c_str());
            return T3D_ERR_FILE_NOT_EXIST;
        }

        String shadowDir;
        String shadowName;

        TResult ret = CPP_BUILD_SYS.shadowCopy(shadowDir, shadowName);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        ret = T3D_AGENT.loadPluginFromPath(shadowName, shadowDir);
        if (T3D_FAILED(ret))
        {
            EDITOR_LOG_ERROR("Failed to load game plugin [%s] from [%s] !",
                shadowName.c_str(), shadowDir.c_str());
            return ret;
        }

        mLoadedShadowName = shadowName;
        mLoadedAssemblyTime = Dir::getLastWriteTime(assembly);

        EDITOR_LOG_INFO("Game plugin [%s] loaded.", shadowName.c_str());

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult PlayModeController::unloadGamePlugin()
    {
        if (!isGamePluginLoaded())
        {
            return T3D_OK;
        }

        // FreeLibrary 之前必须落实销毁：延迟队列里可能还躺着本 DLL 定义的
        // Behaviour。GameObject::destroy 只排队，真正的 onDestroy 要等帧末，
        // 而关闭工程这条路径上已经没有下一帧了，队列会一直留到 Agent 析构时
        // 才处理，那时插件早就卸了，虚调用直接踩到已卸载的代码段
        flushPendingDestroys();

        if (UISystem *uiSystem = T3D_AGENT.getUISystem())
        {
            uiSystem->releaseAll();
        }

        const String name = mLoadedShadowName;

        // 先清状态：即便卸载失败，也不该让上层以为插件还是可用的
        mLoadedShadowName.clear();
        mLoadedAssemblyTime = 0;

        TResult ret = T3D_AGENT.unloadPlugin(name);
        if (T3D_FAILED(ret))
        {
            EDITOR_LOG_ERROR("Failed to unload game plugin [%s] !", name.c_str());
            return ret;
        }

        // 此刻 FreeLibrary 已经执行，文件解锁了，顺手把这份影子删掉，
        // 影子目录因此稳态只有当前加载的那一份
        CPP_BUILD_SYS.cleanShadowAssemblies("");

        EDITOR_LOG_INFO("Game plugin [%s] unloaded.", name.c_str());

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult PlayModeController::reloadGamePlugin()
    {
        EDITOR_LOG_INFO("Reloading game plugin ...");

        // 热重载前先收敛连续编辑会话并取消挂起任务，记录当前正在编辑的场景 UUID
        if (EditorEditService::getInstancePtr() != nullptr)
        {
            EDIT_SERVICE.finishAllContinuousEdits(true);
        }

        UUID targetSceneUUID = UUID::INVALID;
        DocumentKey activeDoc {};
        if (EditorDocumentManager::getInstancePtr() != nullptr)
        {
            activeDoc = DOCUMENT_MGR.getActiveDocument();
            if (activeDoc.isValid())
            {
                targetSceneUUID = DOCUMENT_MGR.getAssetUUID(activeDoc);
            }
        }
        if (targetSceneUUID == UUID::INVALID)
        {
            if (Scene *cur = EDITOR_SCENE.getRuntimeScene())
            {
                targetSceneUUID = cur->getUUID();
            }
        }

        // 场景先落盘，下面要把内存里的对象全销毁，靠这份磁盘数据还原
        TResult ret = saveSceneIfDirty();
        if (T3D_FAILED(ret))
        {
            EDITOR_LOG_ERROR("Failed to save scene before reloading game plugin !");
            return ret;
        }

        if (EditorDocumentManager::getInstancePtr() != nullptr)
        {
            const PluginEpoch newEpoch = DOCUMENT_MGR.incrementPluginEpoch();
            if (EditorTaskManager::getInstancePtr() != nullptr)
            {
                TASK_MGR.invalidatePlugin(newEpoch);
            }
        }

        // 销毁必须彻底。场景里可能有旧 DLL 里定义的 Behaviour 实例，FreeLibrary
        // 之后它们的 vtable 指针就指向已卸载的代码段了，任何一次虚调用都会崩。
        clearEditorReferences();

        Scene *scene = EDITOR_SCENE.getRuntimeScene();
        if (scene != nullptr)
        {
            scene->getRootTransform()->removeFromParent();
            T3D_SCENE_MGR.unloadScene();
            EDITOR_SCENE.setRuntimeScene(nullptr);
        }

        ret = unloadGamePlugin();
        if (T3D_FAILED(ret))
        {
            EDITOR_LOG_ERROR("Game plugin reload aborted during unload. "
                "Restart the editor to recover.");
            return ret;
        }

        ret = loadGamePlugin();
        if (T3D_FAILED(ret))
        {
            EDITOR_LOG_ERROR("Game plugin reload failed to load the new assembly.");
            return ret;
        }

        // 新类型已注册，按热重载前捕获的场景 UUID 恢复（绝不悄悄退回 StartupSceneUUID）
        ret = reloadScene(targetSceneUUID);
        if (T3D_FAILED(ret))
        {
            EDITOR_LOG_ERROR("Failed to restore scene after reloading game plugin !");
            return ret;
        }

        // 逐项校验各文档 Undo 历史与新插件 Schema 兼容性；不兼容则整栈隔离清空
        if (UndoManager::getInstancePtr() != nullptr)
        {
            String schemaDiag;
            if (T3D_FAILED(UNDO_MGR.validateAllHistoriesAfterReload(&schemaDiag)))
            {
                EDITOR_LOG_WARNING("Undo history cleared after plugin reload due to schema change: %s",
                    schemaDiag.c_str());
            }
        }

        EDITOR_LOG_INFO("Game plugin reloaded.");

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void PlayModeController::clearEditorReferences()
    {
        // Inspector 与 Hierarchy 都持有选中的 GameObject，卸载 DLL / 场景前必须放开。
        // 用同步 sendEvent 而不是 postEvent，异步的话等真正处理时对象已经没了。
        EventParamGameObjectSelected selected(nullptr);
        sendEvent(kEvtGameObjectSelected, &selected);

        // Hierarchy 的 ImTreeNode 通过 userData 握着 TransformNode。必须在
        // unloadScene / flushPendingDestroys 之前拆掉，否则清树时会写已销毁对象。
        EventParamOpenScene openScene(nullptr);
        sendEvent(kEvtOpenScene, &openScene);
    }

    //--------------------------------------------------------------------------

    void PlayModeController::flushPendingDestroys()
    {
        // 顺序与 Agent::endFrame 保持一致：组件的 onDestroy 里还会用到 GameObject
        GameObject::destroyComponents();
        GameObject::destroyGameObjects();
    }

    //--------------------------------------------------------------------------

    TResult PlayModeController::saveSceneIfDirty()
    {
        if (!PROJECT_MGR.isSceneModified())
        {
            return T3D_OK;
        }

        return PROJECT_MGR.saveProject();
    }

    //--------------------------------------------------------------------------

    TResult PlayModeController::reloadScene(const UUID &overrideSceneUUID)
    {
        Scene *current = EDITOR_SCENE.getRuntimeScene();

        // 优先使用外部固定基线（Play 基线或热重载前捕获的场景 UUID），绝不悄悄退回 StartupSceneUUID
        UUID uuid = overrideSceneUUID;
        if (uuid == UUID::INVALID && current != nullptr)
        {
            uuid = current->getUUID();
        }
        if (uuid == UUID::INVALID && EditorDocumentManager::getInstancePtr() != nullptr)
        {
            const DocumentKey activeDoc = DOCUMENT_MGR.getActiveDocument();
            if (activeDoc.isValid())
            {
                uuid = DOCUMENT_MGR.getAssetUUID(activeDoc);
            }
        }
        if (uuid == UUID::INVALID)
        {
            uuid = PROJECT_MGR.getProjectSettings().StartupSceneUUID;
        }

        // 无论当前场景指针是否还在，都先拆掉 Hierarchy / Inspector 对旧对象的引用。
        // current == nullptr 时（例如插件热重载已经卸过场景）旧 UI 树可能还挂着。
        clearEditorReferences();

        if (current != nullptr)
        {
            current->getRootTransform()->removeFromParent();
            T3D_SCENE_MGR.unloadScene();
            EDITOR_SCENE.setRuntimeScene(nullptr);

            // 新旧场景来自同一个文件，UUID 逐个相同。旧对象不清干净就重新加载，
            // 新组件会因为 UUID 已被占用而注册不进全局表
            flushPendingDestroys();
        }

        ScenePtr scene = T3D_ASSET_MGR.loadScene(uuid);
        if (scene == nullptr)
        {
            EDITOR_LOG_ERROR("Failed to reload scene (uuid: %s) !",
                uuid.toString().c_str());
            return T3D_ERR_RES_LOAD_FAILED;
        }

        EDITOR_SCENE.setRuntimeScene(scene);
        EDITOR_SCENE.getRuntimeRootTransform()->addChild(scene->getRootTransform());

        // 新相机身上还没有渲染目标，不绑的话渲染管线会拿着空指针去 setRenderTarget
        EDITOR_SCENE.bindGameRenderTarget();

        // 更新活动文档实例代次（新场景对象已重建，旧票据失效）
        if (EditorDocumentManager::getInstancePtr() != nullptr)
        {
            const DocumentKey activeDoc = DOCUMENT_MGR.getActiveDocument();
            if (activeDoc.isValid())
            {
                DOCUMENT_MGR.rebuildDocumentInstance(activeDoc,
                    []() -> Scene *
                    {
                        return (EditorScene::getInstancePtr() != nullptr)
                            ? EDITOR_SCENE.getRuntimeScene() : nullptr;
                    });
            }
        }

        // 各视图持有的节点树都失效了，通知它们按新场景重建
        EventParamOpenScene param(scene);
        sendEvent(kEvtOpenScene, &param);

        if (EditorDocumentManager::getInstancePtr() == nullptr
            || !DOCUMENT_MGR.getActiveDocument().isValid())
        {
            EventParamModifyScene modified(false);
            sendEvent(kEvtModifyScene, &modified);
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult PlayModeController::play()
    {
        if (isPlaying() || mPendingModeChange)
        {
            return T3D_OK;
        }

        if (!canPlay())
        {
            EDITOR_LOG_WARNING("Cannot enter play mode : no project or scene is open.");
            return T3D_ERR_FAIL;
        }

        // 代码有改动就先在后台编出来，编完由 onBuildFinished 接着进 Play。带着编译错误
        // 进 Play 只会跑到旧代码，比直接中止更让人困惑。
        if (CPP_BUILD_SYS.hasCppSources()
            && CPP_BUILD_SYS.needsBuild(CppBuildSystem::Variant::kEditor))
        {
            EDITOR_LOG_INFO("C++ game plugin is out of date, building before play ...");

            return beginAsyncBuild(CppBuildSystem::Variant::kEditor,
                PendingAction::kPlay);
        }

        mPendingModeChange = true;
        T3D_AGENT.postFrameEndTask([this]()
            {
                mPendingModeChange = false;
                doPlay();
            });

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult PlayModeController::stop()
    {
        if (!isPlaying() || mPendingModeChange)
        {
            return T3D_OK;
        }

        mPendingModeChange = true;
        T3D_AGENT.postFrameEndTask([this]()
            {
                mPendingModeChange = false;
                doStop();
            });

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    bool PlayModeController::canCompileCpp() const
    {
        if (!PROJECT_MGR.isProjectOpened() || !CPP_BUILD_SYS.hasCppSources())
        {
            return false;
        }

        // Play 期间业务 DLL 正在被调度，重载会把场景连根拔起，交互上也无从还原
        return !isPlaying() && !mPendingModeChange && !mPendingCompile
            && !isBuildInFlight();
    }

    //--------------------------------------------------------------------------

    TResult PlayModeController::compileCpp()
    {
        if (!canCompileCpp())
        {
            EDITOR_LOG_WARNING("Cannot compile C++ right now.");
            return T3D_ERR_FAIL;
        }

        // 没改过代码、或者刚在 Visual Studio 里编过，就别再启一趟 cmake：光是 cmake
        // 启动、MSBuild 载解决方案、反射 stamp 校验加起来就是好几秒，而结论只会是
        // 「全部最新」。产物仍可能比当前加载的那份新（VS 编的），热重载还是要走一遍。
        if (!CPP_BUILD_SYS.needsBuild(CppBuildSystem::Variant::kEditor))
        {
            EDITOR_LOG_INFO("C++ game plugin is already up to date, skipping the build.");

            mPendingCompile = true;
            T3D_AGENT.postFrameEndTask([this]()
                {
                    mPendingCompile = false;
                    applyBuiltAssembly();
                });

            return T3D_OK;
        }

        EDITOR_LOG_INFO("Compiling C++ game plugin ...");

        return beginAsyncBuild(CppBuildSystem::Variant::kEditor,
            PendingAction::kReload);
    }

    //--------------------------------------------------------------------------

    TResult PlayModeController::beginAsyncBuild(CppBuildSystem::Variant variant,
        PendingAction action)
    {
        TResult ret = CPP_BUILD_SYS.buildAsync(variant);

        if (T3D_FAILED(ret))
        {
            return ret;
        }

        mPendingAction = action;
        mPendingBuildResult = false;

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void PlayModeController::onBuildFinished(PendingAction action, bool succeeded)
    {
        switch (action)
        {
        case PendingAction::kReload:
            if (!succeeded)
            {
                EDITOR_LOG_ERROR("Game plugin failed to build, the loaded assembly is "
                    "left untouched.");
                return;
            }
            applyBuiltAssembly();
            return;

        case PendingAction::kPlay:
            if (!succeeded)
            {
                EDITOR_LOG_ERROR("Play aborted : game plugin failed to build.");
                return;
            }
            doPlay();
            return;

        case PendingAction::kValidate:
            if (!succeeded)
            {
                EDITOR_LOG_ERROR("Runtime build failed. The most common cause is using "
                    "editor-only API (EditorScene, PrefabUtility, Scene::getEditorCamera, "
                    "resource overloads taking a UUID) in game code.");
                return;
            }
            EDITOR_LOG_INFO("Runtime build succeeded, the game code is publishable.");
            return;

        default:
            return;
        }
    }

    //--------------------------------------------------------------------------

    TResult PlayModeController::applyBuiltAssembly()
    {
        const String assembly =
            CPP_BUILD_SYS.getAssemblyPath(CppBuildSystem::Variant::kEditor);

        TResult ret = T3D_OK;

        if (!isGamePluginLoaded())
        {
            // 工程打开时还没有产物（首次编译，或上次编译失败），这里补上加载
            ret = loadGamePlugin();
        }
        else if (Dir::exists(assembly)
            && Dir::getLastWriteTime(assembly) > mLoadedAssemblyTime)
        {
            ret = reloadGamePlugin();
        }
        else
        {
            EDITOR_LOG_INFO("Game plugin is already up to date, nothing to reload.");
            return T3D_OK;
        }

        if (T3D_FAILED(ret))
        {
            EDITOR_LOG_ERROR("Game plugin built but failed to load. "
                "Restart the editor to recover.");
            return ret;
        }

        EDITOR_LOG_INFO("Game plugin reloaded.");

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult PlayModeController::doPlay()
    {
        if (isPlaying())
        {
            return T3D_OK;
        }

        if (!canPlay())
        {
            EDITOR_LOG_WARNING("Cannot enter play mode : no project or scene is open.");
            return T3D_ERR_FAIL;
        }

        // 进入 Play 前先收敛连续编辑会话，保证全部编辑进入历史与磁盘基线
        if (EditorEditService::getInstancePtr() != nullptr)
        {
            EDIT_SERVICE.finishAllContinuousEdits(true);
        }

        // 需要编译的话 play() 已经先把后台构建跑完了，这里只剩把产物落地：产物比当前
        // 加载的那份新就热重载，还没加载过就补加载
        if (CPP_BUILD_SYS.hasCppSources())
        {
            TResult ret = applyBuiltAssembly();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Play aborted : failed to load game plugin.");
                return ret;
            }
        }

        // Play 期间对场景的改动不应该留下来，进入前先落盘，Stop 时按这份还原
        TResult ret = saveSceneIfDirty();
        if (T3D_FAILED(ret))
        {
            EDITOR_LOG_ERROR("Play aborted : failed to save the scene.");
            return ret;
        }

        // 固定 Play 进入前的编辑文档基线，并冻结文档历史禁止 Play 期录制或回放
        if (EditorDocumentManager::getInstancePtr() != nullptr)
        {
            const DocumentKey activeDoc = DOCUMENT_MGR.getActiveDocument();
            if (activeDoc.isValid())
            {
                ret = DOCUMENT_MGR.capturePlayBaseline(activeDoc);
                if (T3D_FAILED(ret))
                {
                    EDITOR_LOG_ERROR("Play aborted : current scene has no persistent saved baseline.");
                    return ret;
                }
                DOCUMENT_MGR.suspendDocument(activeDoc);
                if (UndoManager::getInstancePtr() != nullptr)
                {
                    UNDO_MGR.suspendDocument(activeDoc);
                }
            }
            DOCUMENT_MGR.setPlayModeActive(true);
        }

        T3D_AGENT.enterPlayMode();
        ImTheme::setTintActive(true);

        // 必须先置 Playing 再整树 Awake：编辑态加载/挂载时已按 isPlaying 推迟
        awakeRuntimeBehaviours();

        EDITOR_LOG_INFO("Entered play mode.");

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void PlayModeController::awakeRuntimeBehaviours()
    {
        Scene *runtime = EDITOR_SCENE.getRuntimeScene();
        if (runtime != nullptr)
        {
            runtime->awakeHierarchy(runtime->getRootGameObject());
        }
    }

    //--------------------------------------------------------------------------

    TResult PlayModeController::doStop()
    {
        if (!isPlaying())
        {
            return T3D_OK;
        }

        T3D_AGENT.exitPlayMode();
        ImTheme::setTintActive(false);

        UUID baselineSceneUUID = UUID::INVALID;
        DocumentKey baselineDoc {};
        if (EditorDocumentManager::getInstancePtr() != nullptr)
        {
            DOCUMENT_MGR.setPlayModeActive(false);
            const PlayModeBaseline &baseline = DOCUMENT_MGR.getPlayBaseline();
            if (baseline.valid)
            {
                baselineSceneUUID = baseline.sceneAssetUUID;
                baselineDoc = baseline.docKey;
            }
        }

        // 按进入 Play 前固定的编辑场景资产 UUID 精确还原（脚本在 Play 期间无论如何切场景都不误还原）
        TResult ret = reloadScene(baselineSceneUUID);
        if (T3D_FAILED(ret))
        {
            EDITOR_LOG_ERROR("Failed to restore the scene after leaving play mode !");
            if (EditorDocumentManager::getInstancePtr() != nullptr && baselineDoc.isValid())
            {
                // 还原失败：不得静默解冻旧历史，直接进入恢复隔离态
                DOCUMENT_MGR.enterRecoveryRequired(baselineDoc,
                    "Failed to reload play baseline scene on Stop");
                if (UndoManager::getInstancePtr() != nullptr)
                {
                    UNDO_MGR.discardDocument(baselineDoc);
                }
            }
        }
        else if (EditorDocumentManager::getInstancePtr() != nullptr && baselineDoc.isValid())
        {
            DOCUMENT_MGR.resumeDocument(baselineDoc);
            if (UndoManager::getInstancePtr() != nullptr)
            {
                UNDO_MGR.resumeDocument(baselineDoc);
                String diag;
                if (T3D_FAILED(UNDO_MGR.validateHistoryAfterReload(baselineDoc, &diag)))
                {
                    EDITOR_LOG_WARNING("Undo history discarded after Stop due to schema mismatch: %s",
                        diag.c_str());
                }
            }
            DOCUMENT_MGR.clearPlayBaseline();
        }

        EDITOR_LOG_INFO("Left play mode.");

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult PlayModeController::validateRuntimeBuild()
    {
        if (!CPP_BUILD_SYS.hasCppSources())
        {
            EDITOR_LOG_WARNING("This project has no game plugin C++ sources to validate.");
            return T3D_ERR_NOT_FOUND;
        }

        if (isBuildInFlight() || mPendingModeChange || mPendingCompile)
        {
            EDITOR_LOG_WARNING("Cannot validate the runtime build right now.");
            return T3D_ERR_FAIL;
        }

        EDITOR_LOG_INFO("Validating runtime build ...");

        // 这里不查 needsBuild：用户点的就是「给我一个确认」，即使产物已经最新也该跑一趟
        // cmake 把结论摆出来。共用构建树之后这一趟本身就是增量的，代价很小。
        return beginAsyncBuild(CppBuildSystem::Variant::kRuntime,
            PendingAction::kValidate);
    }

    //--------------------------------------------------------------------------

    NS_END
}
