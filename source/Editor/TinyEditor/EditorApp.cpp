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

#include "EditorApp.h"
#include "ImGuiImpl.h"
#include "UIMainWindow.h"
#if defined(T3D_OS_WINDOWS)
#include "T3DEditorInfoDX11.h"
#endif
#include "ProjectManager.h"
#include "NetworkManager.h"
#include "CppBuildSystem.h"
#include "PlayModeController.h"
#include "EditorSceneImpl.h"
#include "UIEditorWidgetID.h"
#include "EditorEventDefine.h"
#include "ExternalIDELauncher.h"
#include "Documents/EditorDocumentManager.h"
#include "Tasks/EditorTaskManager.h"
#include "SelectionManager.h"
#include "Undo/UndoManager.h"
#include "Edit/EditorEditService.h"
#include "TestScene.h"
#include <algorithm>



Tiny3D::Editor::EditorApp *app = nullptr;

namespace Tiny3D
{
    NS_BEGIN(Editor)

    EditorApp theApp;

    #define IMGUI_TINY3D_PLUGIN "ImGuiTiny3D"
    #define IMGUI_DX11_PLUGIN   "ImGuiDX11"

    //--------------------------------------------------------------------------

    extern const char *kTinyEditorInitData;
    
    //--------------------------------------------------------------------------

    class AppEventProxy : public EventHandler
    {
    public:
        AppEventProxy() = default;
        virtual ~AppEventProxy() = default;

        AppEventProxy(const AppEventProxy &rhs) = delete;
        AppEventProxy &operator=(const AppEventProxy &rhs) = delete;
        AppEventProxy(AppEventProxy &&rhs) = delete;
        AppEventProxy &operator=(AppEventProxy &&rhs) = delete;
    };
    
    //--------------------------------------------------------------------------
    
    EditorApp::EditorApp()
    {
        app = this;
    }

    //--------------------------------------------------------------------------
    
    EditorApp::~EditorApp()
    {
        // if (mNetworkMgr != nullptr)
        // {
        //     mNetworkMgr->shutdown();
        // }
        //
        // T3D_SAFE_DELETE(mNetworkMgr);

        T3D_SAFE_DELETE(mMenuEventMgr)
        T3D_SAFE_DELETE(mShortcutMgr)
        T3D_SAFE_DELETE(mKeyChordUtil)
        T3D_SAFE_DELETE(mEditService)
        T3D_SAFE_DELETE(mUndoMgr)
        T3D_SAFE_DELETE(mSelectionMgr)
        T3D_SAFE_DELETE(mTaskMgr)
        T3D_SAFE_DELETE(mDocumentMgr)
        T3D_SAFE_DELETE(mProjectMgr)
        T3D_SAFE_DELETE(mPlayModeCtrl)
        T3D_SAFE_DELETE(mCppBuildSys)
        mLangMgr = nullptr;
        T3D_SAFE_DELETE(mTestScene)
        T3D_SAFE_DELETE(mAppEventProxy)
        T3D_SAFE_DELETE(mEngine)
        
        app = nullptr;
    }

    //--------------------------------------------------------------------------

    void EditorApp::setEditorRenderer(ImGuiImpl *impl)
    {
        mImGuiImpl = impl;
    }
    
    //--------------------------------------------------------------------------

    void EditorApp::exitApp()
    {
        if (PROJECT_MGR.isProjectModified())
        {
            // 场景有修改且没保存，则弹窗提示
            ImDialogButtons buttons;
            
            // Save and Exit
            ImDialogButton btSave;
            btSave.name = STR(TXT_SAVE_EXIT);
            btSave.callback =
                [this]()
                {
                    PROJECT_MGR.saveProject();
                    mExitApp = true;
                };
            buttons.emplace_back(btSave);
            // Exit
            ImDialogButton btnExit;
            btnExit.name = STR(TXT_EXIT);
            btnExit.callback =
                [this]()
                {
                    mExitApp = true;
                };
            buttons.emplace_back(btnExit);
            // Cancel
            ImDialogButton btnCancel;
            btnCancel.name = STR(TXT_CANCEL);
            btnCancel.callback =
                [this]()
                {
                    
                };
            buttons.emplace_back(btnCancel);
            ImMessageBox::show(STR(TXT_HINT), STR(TXT_HINT_UNSAVE), ImDialog::ShowType::kEnqueueFront, std::move(buttons), ImTheme::getPalette().logWarning);
        }
        else
        {
            // 没有修改，直接关闭
            mExitApp = true;
        }
    }

    //--------------------------------------------------------------------------
    
    TResult EditorApp::go(int32_t argc, char *argv[])
    {
        TResult ret;

        do
        {
            // 启动
            ret = startup(argc, argv);
            if (T3D_FAILED(ret))
            {
                break;
            }

            // 运行
            run();

            // 关闭
            shutdown();
        } while (false);

        T3D_SAFE_DELETE(mNetworkMgr)
        T3D_SAFE_DELETE(mEditService)
        T3D_SAFE_DELETE(mUndoMgr)
        T3D_SAFE_DELETE(mSelectionMgr)
        T3D_SAFE_DELETE(mTaskMgr)
        T3D_SAFE_DELETE(mDocumentMgr)
        T3D_SAFE_DELETE(mProjectMgr)
        T3D_SAFE_DELETE(mPlayModeCtrl)
        T3D_SAFE_DELETE(mCppBuildSys)
        mLangMgr = nullptr;
        T3D_SAFE_DELETE(mTestScene)
        T3D_SAFE_DELETE(mAppEventProxy)

        // 确保 ImGui 插件在引擎销毁前被卸载，避免渲染器 DLL 先于 ImGui 插件卸载
        // 导致 SmartPtr<RHIShader> 析构时虚函数表已失效而崩溃。
        // destroyImGuiEnv() 内部有幂等保护，正常退出路径(shutdown)中已调用过时会安全跳过。
        destroyImGuiEnv();

        T3D_SAFE_DELETE(mEngine)

        return ret;
    }

    //--------------------------------------------------------------------------

    bool EditorApp::run()
    {
        // 构建引擎运行数据，并运行引擎
        EditorRunningData runningData;
        runningData.update = std::bind(&EditorApp::engineUpdate, this);
        runningData.preRender = std::bind(&EditorApp::enginePreRender, this);
        runningData.postRender = std::bind(&EditorApp::enginePostRender, this);
        return mEngine->runForEditor(runningData);
    }

    //--------------------------------------------------------------------------

    TResult EditorApp::startup(int32_t argc, char *argv[])
    {
        TResult ret = T3D_OK;

        do
        {
            // 解析命令行参数
            std::stringstream ss;
            for (int32_t i = 0; i < argc; ++i)
            {
                ss << argv[i] << " ";
            }
            
            T3D_LOG_INFO(LOG_TAG_EDITOR, "The number of arguments : %d, Command line : %s", argc, ss.str().c_str());
            
            if (!parseCommandLine(argc, argv))
            {
                ret = T3D_ERR_FAIL;
                break;
            }

            Dir::setCachePathInfo("Tiny3D", "TinyEditor");
            
            // 创建引擎
            ret = createEngine(argc, argv);
            if (T3D_FAILED(ret))
            {
                break;
            }
            
            // T3D_LOG_INFO(LOG_TAG_EDITOR, "Path:%s, Name:%s, Created: %d", mOptions.path.c_str(), mOptions.name.c_str(), mOptions.created);
            
            // 加载语言文件
            ret = createLanguageMgr();
            if (T3D_FAILED(ret))
            {
                break;
            }

            readEditorSettings();

            // 刷新 RHI 命令队列，确保 createRenderWindow/createShadowMap 等
            // 初始化命令已在 RHI 线程执行完毕，否则 ImGui 初始化时 D3D11 资源尚未创建
            mEngine->flushRHICommands();

            // 创建 imgui 环境
            ret = createImGuiEnv();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Create ImGui environment failed ! ERROR [%d]", ret);
                break;
            }

            // TinyImGui 单例初始化
            mTextureMgr = new ImTextureManager();

            // 手动加载 Meta 文件系统插件，不让引擎自动加载，避免没有设置 Editor 之前，插件内部依赖 Editor 对象的操作会出错
            ret = T3D_AGENT.loadPlugin("MetaFSArchiveEditor");
            if (T3D_FAILED(ret))
            {
                break;
            }

            // 编辑器场景
            EditorSceneImpl *scene = smart_pointer_cast<EditorSceneImpl>(T3D_SCENE_MGR.createEditorScene("__EditorScene__",
                [](const String &name)
                {
                    return EditorSceneImpl::create(name);
                }));
            scene->init();
            scene->build();

            // 编辑器核心协作服务（按 ED-03 §3.2 严格顺序初始化，早于工程打开与面板创建）
            mDocumentMgr = new EditorDocumentManager();
            mTaskMgr = new EditorTaskManager();
            mSelectionMgr = new SelectionManager();
            mUndoMgr = new UndoManager();
            mEditService = new EditorEditService();

            // 脏状态投影：ED-19 状态变化同步投影到 kEvtModifyScene
            mDocumentMgr->setDirtyProjectionCallback(
                [this](const DocumentKey &docKey, bool dirty)
                {
                    if (mAppEventProxy != nullptr
                        && EditorDocumentManager::getInstancePtr() != nullptr
                        && docKey == DOCUMENT_MGR.getActiveDocument())
                    {
                        EventParamModifyScene param(dirty);
                        mAppEventProxy->sendEvent(kEvtModifyScene, &param);
                    }
                });

            // 选集变化兼容桥接：单向同步到旧 kEvtGameObjectSelected（零重复派发）
            mSelectionListenerID = mSelectionMgr->addChangeListener(
                [this](const SelectionSnapshot &, const SelectionSnapshot &)
                {
                    if (mAppEventProxy != nullptr
                        && EditorDocumentManager::getInstancePtr() != nullptr
                        && SelectionManager::getInstancePtr() != nullptr)
                    {
                        const DocumentKey activeDoc = DOCUMENT_MGR.getActiveDocument();
                        GameObject *primary = SELECTION_MGR.resolvePrimaryGameObject(activeDoc);
                        EventParamGameObjectSelected param(primary);
                        mAppEventProxy->sendEvent(kEvtGameObjectSelected, &param);
                    }
                });

            // 合并后置刷新：仅在需要时重绑相机渲染目标和广播 Prefab 状态变更
            mUndoPostListenerID = mUndoMgr->addPostListener(
                [this](const UndoPostContext &ctx)
                {
                    if (ctx.needsCameraRebind && EditorScene::getInstancePtr() != nullptr)
                    {
                        EDITOR_SCENE.bindGameRenderTarget();
                    }
                    if (ctx.prefabDirty && mAppEventProxy != nullptr)
                    {
                        mAppEventProxy->sendEvent(kEvtPrefabInstanceChanged, nullptr);
                    }
                });

            // 业务 C++ 编译与 Play 模式协调者，要早于工程打开，
            // ProjectManager::openProject 会用它们加载业务插件
            mCppBuildSys = new CppBuildSystem();
            mPlayModeCtrl = new PlayModeController();

            // 创建工程管理器
            mProjectMgr = new ProjectManager();
            
            // 创建网络管理器
            mNetworkMgr = new NetworkManager();
            ret = mNetworkMgr->startup("127.0.0.1", 5327);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Startup network failed ! ERROR [%d]", ret);
                break;
            }

            if (mOptions.created)
            {
                // 新建工程
                ret = mProjectMgr->createProject(mOptions.path, mOptions.name);
                if (T3D_FAILED(ret))
                {
                    EDITOR_LOG_ERROR("Failed to create project [%s] (name:%s) ! ERROR [%d]", mOptions.path.c_str(), mOptions.name.c_str(), ret);
                    break;
                }

                // 通知 launcher ，创建成功
                ret = mNetworkMgr->createProject(mOptions.path, mOptions.name);
                if (T3D_FAILED(ret))
                {
                    EDITOR_LOG_ERROR("Failed to create project for network ! ERROR [%d]", ret);
                    break;
                }
            }
            else
            {
                // 打开工程
                ret = mProjectMgr->openProject(mOptions.path, mOptions.name);
                if (T3D_FAILED(ret))
                {
                    EDITOR_LOG_ERROR("Failed to open project [%s] (name:%s) ! ERROR [%d]", mOptions.path.c_str(), mOptions.name.c_str(), ret);
                    break;
                }

                // 通知 launcher ，打开成功
                ret = mNetworkMgr->openProject(mOptions.path, mOptions.name);
                if (T3D_FAILED(ret))
                {
                    EDITOR_LOG_ERROR("Failed to open project for network ! ERROR [%d]", ret);
                    break;
                }
            }

#if defined (TEST_SCENE_ENABLE)
            mTestScene = new TestScene();
            mTestScene->build(scene);
#endif

            // 快捷键编解码与管理器（早于主窗口与各面板创建）
            mKeyChordUtil = new ImKeyChordUtil();
            mShortcutMgr = new ImShortcutManager();
            applyShortcutOverridesFromSettings();

            // 菜单事件处理管理器
            mMenuEventMgr = new ImMenuEventManager();

            // 主窗口
            mMainWindow = new UIMainWindow();
            ret = mMainWindow->create(ID_MAIN_WINDOW, "Main Window", nullptr);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Create main window failed ! ERROR [%d]", ret);
                break;
            }

            SDL_MaximizeWindow(mSDLWindow);

            // 发个消息，通知打开场景
            EventParamOpenScene param(T3D_SCENE_MGR.getCurrentScene()->getRuntimeScene());
            mAppEventProxy->sendEvent(kEvtOpenScene, &param);
            
            // 构建编辑器场景
            // buildScene();

            // 刷新 RHI 命令队列，确保 ImGui shader/render state 和
            // EditorScene 渲染资源在 RHI 线程上创建完成后再进入主循环
            mEngine->flushRHICommands();
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult EditorApp::createEngine(int32_t argc, char *argv[])
    {
        TResult ret = T3D_OK;

        do
        {
            mEngine = new Agent();

            Settings settings;
            settings.renderSettings.resizable = true;
            settings.renderSettings.title = "Tiny3D Editor";
            settings.pluginSettings.pluginPath = ".";
            settings.pluginSettings.plugins.emplace_back("FileSystemArchiveEditor");
            settings.pluginSettings.plugins.emplace_back("D3D11RendererEditor");
            settings.pluginSettings.plugins.emplace_back("GL4RendererEditor");
            settings.pluginSettings.plugins.emplace_back("FreeImageCodecEditor");
            settings.pluginSettings.plugins.emplace_back("T3DRmlUiEditor");
            //settings.renderSettings.renderer = RHIRenderer::OPENGL4;
            settings.renderSettings.renderer = RHIRenderer::DIRECT3D11;
            
            // 初始化引擎，只有初始化后才能使用
            ret = mEngine->init(argc, argv, true, true, settings, kEvtMax);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_EDITOR, "Init engine failed ! ERROR [%d]", ret);
                break;
            }

            // 引擎默认是播放态，编辑器要的是编辑态：Behaviour 的 onUpdate 等
            // 只在播放态或 executeInEditMode 时才调度，不退出来的话一打开工程
            // 业务脚本就跑起来了
            mEngine->exitPlayMode();

            T3D_ARCHIVE_MGR.loadArchive(Dir::getAppPath(), ARCHIVE_TYPE_FS, Archive::AccessMode::kRead);

            mEngine->setRunInBackground(false);

            mAppEventProxy = new AppEventProxy();
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    void EditorApp::readEditorSettings()
    {
        do
        {
            const String path = getSettingsPath();
            if (!Dir::exists(path))
            {
                break;
            }

            FileDataStream fs;
            if (!fs.open(path.c_str(), FileDataStream::EOpenMode::E_MODE_READ_ONLY))
            {
                EDITOR_LOG_WARNING("Read editor settings [%s] failed !", path.c_str());
                break;
            }

            const TResult ret = T3D_SERIALIZER_MGR.deserialize(fs, mEditorSettings);
            if (T3D_FAILED(ret))
            {
                fs.close();
                EDITOR_LOG_WARNING("Deserialize editor settings failed ! ERROR [%d]", ret);
                mEditorSettings = EditorSettings();
                break;
            }

            fs.close();
        } while (false);
    }

    //--------------------------------------------------------------------------

    void EditorApp::saveEditorSettings()
    {
        const String path = getSettingsPath();
        const String dir = Dir::getCachePath();
        if (!Dir::exists(dir) && !Dir::makeDirs(dir))
        {
            EDITOR_LOG_WARNING("Failed to create settings directory [%s] !", dir.c_str());
            return;
        }

        FileDataStream fs;
        if (!fs.open(path.c_str(),
            FileDataStream::EOpenMode::E_MODE_TRUNCATE | FileDataStream::EOpenMode::E_MODE_WRITE_ONLY))
        {
            EDITOR_LOG_WARNING("Write editor settings [%s] failed !", path.c_str());
            return;
        }

        const TResult ret = T3D_SERIALIZER_MGR.serialize(fs, mEditorSettings);
        fs.close();
        if (T3D_FAILED(ret))
        {
            EDITOR_LOG_WARNING("Serialize editor settings failed ! ERROR [%d]", ret);
        }
    }

    //--------------------------------------------------------------------------

    void EditorApp::saveShortcutOverrides()
    {
        syncShortcutOverridesToSettings();
        saveEditorSettings();
    }

    //--------------------------------------------------------------------------

    void EditorApp::applyShortcutOverridesFromSettings()
    {
        if (mShortcutMgr == nullptr || mEditorSettings.shortcutOverrides.empty())
        {
            return;
        }

        TUnorderedMap<String, String> overrides;
        for (const ShortcutOverrideEntry &entry : mEditorSettings.shortcutOverrides)
        {
            if (!entry.commandKey.empty())
            {
                overrides[entry.commandKey] = entry.keyChord;
            }
        }

        if (!overrides.empty())
        {
            mShortcutMgr->applyOverrides(overrides);
        }
    }

    //--------------------------------------------------------------------------

    void EditorApp::syncShortcutOverridesToSettings()
    {
        if (mShortcutMgr == nullptr)
        {
            return;
        }

        TUnorderedMap<String, String> overrides;
        mShortcutMgr->collectOverrides(overrides);

        mEditorSettings.shortcutOverrides.clear();
        mEditorSettings.shortcutOverrides.reserve(overrides.size());
        for (const auto &kv : overrides)
        {
            if (!kv.first.empty())
            {
                ShortcutOverrideEntry entry;
                entry.commandKey = kv.first;
                entry.keyChord = kv.second;
                mEditorSettings.shortcutOverrides.push_back(std::move(entry));
            }
        }

        std::sort(mEditorSettings.shortcutOverrides.begin(), mEditorSettings.shortcutOverrides.end(),
            [](const ShortcutOverrideEntry &lhs, const ShortcutOverrideEntry &rhs)
            {
                return lhs.commandKey < rhs.commandKey;
            });
    }

    //--------------------------------------------------------------------------

    TResult EditorApp::createLanguageMgr()
    {
        TResult ret = T3D_OK;

        do
        {
            mLangMgr = LanguageManager::create();
            // String path = Dir::getAppPath() + Dir::getNativeSeparator() + "Editor" + Dir::getNativeSeparator() + "Language" + Dir::getNativeSeparator() + "lang-en-us.txt";
            String path = Dir::getAppPath() + Dir::getNativeSeparator() + u8"Editor" + Dir::getNativeSeparator() + u8"Language" + Dir::getNativeSeparator() + u8"lang-zh-hans.txt";
            ret = mLangMgr->init(path);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_EDITOR, "Init language file failed ! ERROR [%d]", ret);
                break;
            }
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult EditorApp::createImGuiEnv()
    {
        TResult ret = T3D_OK;

        do
        {
#if defined(USE_DX_IMGUI)
            const char *kImguiPlugin = IMGUI_DX11_PLUGIN;
#else
            const char *kImguiPlugin = IMGUI_TINY3D_PLUGIN;
#endif
            ret = mEngine->loadPlugin(kImguiPlugin);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_EDITOR, "Load %s plugin failed ! ERROR [%d]", kImguiPlugin, ret);
                break;
            }

            IMGUI_CHECKVERSION();
            ImGuiContext *ctx = ImGui::CreateContext();
            ImGuiIO& io = ImGui::GetIO(); (void)io;
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Enable Keyboard Controls
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // Enable Gamepad Controls
            io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;         // Enable Docking
            io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;       // Enable Multi-Viewport / Platform Windows
            //io.ConfigViewportsNoAutoMerge = true;
            //io.ConfigViewportsNoTaskBarIcon = true;

            mIniPath = Dir::getAppPath() + Dir::getNativeSeparator() + "TinyEditorGUI.ini";
            io.IniFilename = mIniPath.c_str();

            // if (!Dir::exists(iniPath.c_str()))
            // {
            //     ImGui::LoadIniSettingsFromMemory(kTinyEditorInitData);
            //     ctx->SettingsLoaded = true;
            // }
            
            // Setup Dear ImGui style (Unity Professional Dark Theme / configured theme)
            ImTheme::setGlobalTint(ImVec4(
                mEditorSettings.playModeTint.red(),
                mEditorSettings.playModeTint.green(),
                mEditorSettings.playModeTint.blue(),
                mEditorSettings.playModeTint.alpha()));
            ImTheme::applyTheme(static_cast<ImThemeId>(mEditorSettings.themeId));

            ImGuiStyle& style = ImGui::GetStyle();
            style.WindowMenuButtonPosition = ImGuiDir_None;

#if defined(USE_DX_IMGUI)
#if defined(T3D_OS_WINDOWS)
            EditorInfoDX11 info;
            mEngine->getEditorInfo(&info);
            mImGuiImpl->init(&info);
            mSDLWindow = info.sdlWindow;
#elif defined(T3D_OS_OSX)
#elif defined(T3D_OS_LINUX)
#endif
#endif

            // 先加载字体（必须在 init 之前，因为 init 内部会调用 createFontTexture 构建字体纹理）
            String path = Dir::getAppPath() + Dir::getNativeSeparator() + "Editor" + Dir::getNativeSeparator() + "fonts" + Dir::getNativeSeparator() + "arial unicode ms.ttf";
            ImFont *font = io.Fonts->AddFontFromFileTTF(path.c_str(), 16.0f, nullptr, io.Fonts->GetGlyphRangesChineseFull());
            mFontMap.emplace(16, font);
            font = io.Fonts->AddFontFromFileTTF(path.c_str(), 20.0f, nullptr, io.Fonts->GetGlyphRangesChineseFull());
            mFontMap.emplace(20, font);
            io.FontDefault = font;

#if !defined(USE_DX_IMGUI)
            // 传入 RenderWindow 作为初始化数据，ImGuiImplRHI 内部通过 RHI 自行获取所需资源
            RenderWindow *renderWindow = T3D_AGENT.getDefaultRenderWindow();
            mImGuiImpl->init(renderWindow);
            mSDLWindow = static_cast<SDL_Window *>(renderWindow->getNativeObject());
#endif
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    void EditorApp::destroyImGuiEnv()
    {
        // 幂等保护：如果 ImGui 上下文尚未创建或已被销毁，则跳过
        if (ImGui::GetCurrentContext() == nullptr)
        {
            return;
        }

#if defined(USE_DX_IMGUI)
        const char *kImguiPlugin = IMGUI_DX11_PLUGIN;
#else
        const char *kImguiPlugin = IMGUI_TINY3D_PLUGIN;
#endif
        // 先卸载插件（~ImGuiImplTiny3D 中清理 Renderer 回调指针和 SDL 平台层），
        // 再销毁 ImGui context（DestroyPlatformWindows 不会调用已清理的 Renderer 回调）。
        if (mEngine != nullptr)
        {
            mEngine->unloadPlugin(kImguiPlugin);
        }
        ImGui::DestroyContext();
    }

    //--------------------------------------------------------------------------

    ImFont *EditorApp::getFont(int32_t fontSize)
    {
        ImFont *font = nullptr;
        auto itr = mFontMap.find(fontSize);
        if (itr != mFontMap.end())
        {
            font = itr->second;
        }
        return font;
    }

    //--------------------------------------------------------------------------

    void EditorApp::shutdown()
    {
        // 帧循环退出时，最后一帧提交的命令还压在队列里没执行，而 Agent 析构时
        // stopRenderThread 会把它们推出去跑。下面就要开始拆场景和插件了，不先排空，
        // 那批命令到时候引用的全是已经销毁的 GPU 资源
        if (mEngine != nullptr)
        {
            mEngine->drainRHICommands();
        }

        syncShortcutOverridesToSettings();
        saveEditorSettings();

        if (mEditService != nullptr)
        {
            mEditService->finishAllContinuousEdits(false);
        }

        if (mTaskMgr != nullptr)
        {
            mTaskMgr->beginDrainAll();
            mTaskMgr->cancelAll();
        }

        if (mMainWindow != nullptr)
        {
            mMainWindow->destroy();
            mMainWindow = nullptr;
        }
            
        ImWidget::GC();

        if (mProjectMgr != nullptr)
        {
            mProjectMgr->closeProject();
        }

        if (mUndoMgr != nullptr && mUndoPostListenerID != 0)
        {
            mUndoMgr->removePostListener(mUndoPostListenerID);
            mUndoPostListenerID = 0;
        }
        if (mSelectionMgr != nullptr && mSelectionListenerID != 0)
        {
            mSelectionMgr->removeChangeListener(mSelectionListenerID);
            mSelectionListenerID = 0;
        }
        if (mTaskMgr != nullptr)
        {
            mTaskMgr->shutdown();
        }

        if (mNetworkMgr != nullptr)
        {
            mNetworkMgr->shutdown();
        }

        T3D_SAFE_DELETE(mMenuEventMgr);
        T3D_SAFE_DELETE(mShortcutMgr);
        T3D_SAFE_DELETE(mKeyChordUtil);

        mTextureMgr->unloadAllTextures();

        T3D_SAFE_DELETE(mTextureMgr);

        // 删除清理 imgui 环境，此后无法再使用 imgui
        destroyImGuiEnv();

        T3D_SAFE_DELETE(mTestScene)
        
        T3D_SAFE_DELETE(mNetworkMgr)
        T3D_SAFE_DELETE(mEditService)
        T3D_SAFE_DELETE(mUndoMgr)
        T3D_SAFE_DELETE(mSelectionMgr)
        T3D_SAFE_DELETE(mTaskMgr)
        T3D_SAFE_DELETE(mDocumentMgr)
        T3D_SAFE_DELETE(mProjectMgr)
        T3D_SAFE_DELETE(mPlayModeCtrl)
        T3D_SAFE_DELETE(mCppBuildSys)
        T3D_SAFE_DELETE(mAppEventProxy)
        mLangMgr = nullptr;
        T3D_SAFE_DELETE(mEngine)
    }

    //--------------------------------------------------------------------------

    bool EditorApp::parseCommandLine(int32_t argc, char *argv[])
    {
        bool ret = true;

        do
        {
            if (argc < 6)
            {
                T3D_LOG_ERROR(LOG_TAG_EDITOR, "The number of arguments [%d] in command line is invalid !", argc);
                ret = false;
                break;
            }

            int32_t i = 1;

            while (i < argc)
            {
                if (strcmp(argv[i], "-p") == 0)
                {
                    ++i;
                    if (i >= argc)
                    {
                        ret = false;
                        break;
                    }
                    // path：CMake/VS 可能传入 /。只用 normalizePath 换分隔符，
                    // 不要走 formatPath（会把目录名里的 . 吃掉）。
                    mOptions.path = ExternalIDELauncher::normalizePath(argv[i]);
                }
                else if (strcmp(argv[i], "-n") == 0)
                {
                    // name
                    ++i;
                    if (i >= argc)
                    {
                        ret = false;
                        break;
                    }
                    mOptions.name = argv[i];
                }
                else if (strcmp(argv[i], "-c") == 0)
                {
                    // create project
                    mOptions.created = true;
                }
                else if (strcmp(argv[i], "-o") == 0)
                {
                    // open project
                    mOptions.created = false;
                }
            
                ++i;
            }

            if (ret && (mOptions.path.empty() || mOptions.name.empty()))
            {
                T3D_LOG_ERROR(LOG_TAG_EDITOR, "Command line must include -p <path> and -n <name>.");
                ret = false;
            }
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------
    
    TResult EditorApp::applicationDidFinishLaunching(int32_t argc, char *argv[])
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    
    void EditorApp::applicationDidEnterBackground()
    {
        EDITOR_LOG_DEBUG("Application did enter background")
        T3D_AGENT.appDidEnterBackground();
        if (mProjectMgr != nullptr)
        {
            mProjectMgr->applicationDidEnterBackground();
        }
        if (mAppEventProxy != nullptr)
        {
            mAppEventProxy->sendEvent(kEvtAppEnterBackground, nullptr);
        }
    }

    //--------------------------------------------------------------------------
    
    void EditorApp::applicationWillEnterForeground()
    {
        EDITOR_LOG_DEBUG("Application will enter foreground")
        T3D_AGENT.appWillEnterForeground();
        if (mProjectMgr != nullptr)
        {
            mProjectMgr->applicationWillEnterForeground();
        }
        if (mAppEventProxy != nullptr)
        {
            mAppEventProxy->sendEvent(kEvtAppEnterForeground, nullptr);
        }
    }

    //--------------------------------------------------------------------------
    
    void EditorApp::applicationWillTerminate()
    {

    }

    //--------------------------------------------------------------------------
    
    void EditorApp::applicationLowMemory()
    {

    }

    //--------------------------------------------------------------------------

    void EditorApp::applicationFocusGained()
    {
        EDITOR_LOG_DEBUG("Application focus gained !")
        if (mProjectMgr != nullptr)
        {
            mProjectMgr->applicationFocusGained();
        }
        if (mAppEventProxy != nullptr)
        {
            mAppEventProxy->sendEvent(kEvtAppFocusGained, nullptr);
        }
    }

    //--------------------------------------------------------------------------

    void EditorApp::applicationFocusLost()
    {
        EDITOR_LOG_DEBUG("Application focus lost !")
        if (mProjectMgr != nullptr)
        {
            mProjectMgr->applicationFocusLost();
        }
        if (mAppEventProxy != nullptr)
        {
            mAppEventProxy->sendEvent(kEvtAppFocusLost, nullptr);
        }
    }

    //--------------------------------------------------------------------------

    bool EditorApp::processEvents(const AppEvent &event)
    {
        // SDL_Event &event = *static_cast<SDL_Event*>(ev);
        SDL_Event evt;
        T3D_ASSERT(sizeof(event) == sizeof(evt));
        memcpy(&evt, &event, sizeof(AppEvent));
        mImGuiImpl->processEvents(&evt);
        bool done = !WindowApplication::processEvents(event);

        done = !done && !T3D_AGENT.processEvents(event);
        
        if (event.type == APP_WINDOWEVENT)
        {
            switch (event.window.event)
            {
            case APP_WINDOWEVENT_CLOSE:
                {
                    if (event.window.windowID == SDL_GetWindowID(mSDLWindow))
                    {
                        // done = true;
                        exitApp();
                    }
                }
                break;
            case APP_WINDOWEVENT_RESIZED:
                {
                    if (event.window.windowID == SDL_GetWindowID(mSDLWindow))
                    {
#if defined(USE_DX_IMGUI)
#if defined(T3D_OS_WINDOWS)
                        EditorInfoDX11 info;
                        T3D_AGENT.getEditorInfo(&info);
                        mImGuiImpl->refreshInfo(&info);
#elif defined(T3D_OS_OSX)
#elif defined(T3D_OS_LINUX)
#endif
#else
                        RenderWindow *renderWindow = T3D_AGENT.getDefaultRenderWindow();
                        mImGuiImpl->refreshInfo(renderWindow);
#endif
                    }
                }
                break;
            }
        }
        
        return !done && !mExitApp;
    }

    //--------------------------------------------------------------------------

    namespace
    {
        void (*gImGuiPlatformIme)(ImGuiViewport *, ImGuiPlatformImeData *) = nullptr;

        void gatePlatformIme(ImGuiViewport *viewport, ImGuiPlatformImeData *data)
        {
            UISystem *uiSystem = T3D_AGENT.getUISystem();
            if (uiSystem != nullptr && uiSystem->wantsKeyboard())
            {
                return;
            }
            if (gImGuiPlatformIme != nullptr)
            {
                gImGuiPlatformIme(viewport, data);
            }
        }
    }

    void EditorApp::engineUpdate()
    {
        ImGuiIO &io = ImGui::GetIO();
        if (gImGuiPlatformIme == nullptr && io.SetPlatformImeDataFn != nullptr
            && io.SetPlatformImeDataFn != gatePlatformIme)
        {
            gImGuiPlatformIme = io.SetPlatformImeDataFn;
            io.SetPlatformImeDataFn = gatePlatformIme;
        }

        mNetworkMgr->poll();
        
        mImGuiImpl->update();
        ImGui::NewFrame();
        ImGui::DockSpaceOverViewport(nullptr, ImGuiDockNodeFlags_PassthruCentralNode);

        
        // 记录更新前的模态弹窗/弹出菜单与录键状态，避免关闭弹窗或结束录键当帧的按键穿透到底层快捷键
        const bool modalOrPopupBeforeUpdate = ImDialog::hasActiveDialog()
            || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
        const bool recordingBeforeUpdate = (mMainWindow != nullptr) && mMainWindow->isRecordingShortcut();

        ImWindow::resetFrameFocusState();
        ImWidget::beginUpdate();
        
        if (mMainWindow != nullptr)
        {
            mMainWindow->update();
        }

        ImWidget::endUpdate();

        // 采集本帧真实焦点/悬停窗口并驱动统一快捷键分发
        ImWindow *activeFocusedWnd = ImWindow::getActiveFocusedWindow();
        ImWindow *hoveredWnd = ImWindow::getHoveredWindow();
        const uint32_t focusedWindowID = (activeFocusedWnd != nullptr) ? activeFocusedWnd->getID() : 0;
        const uint32_t hoveredWindowID = (hoveredWnd != nullptr) ? hoveredWnd->getID() : 0;

        UISystem *uiSystem = T3D_AGENT.getUISystem();
        const bool uiWantsKeyboard = (uiSystem != nullptr && uiSystem->wantsKeyboard());
        const bool isPlayGameFocused = T3D_AGENT.isPlaying() && (focusedWindowID == ID_GAME_WINDOW);
        const bool recordingAfterUpdate = (mMainWindow != nullptr) && mMainWindow->isRecordingShortcut();

        if (mShortcutMgr != nullptr)
        {
            ImShortcutFrameContext shortcutCtx;
            shortcutCtx.focusedWindowID = focusedWindowID;
            shortcutCtx.hoveredWindowID = hoveredWindowID;
            shortcutCtx.isPlayGameInputActive = isPlayGameFocused;
            shortcutCtx.isModalOrPopupOpen = modalOrPopupBeforeUpdate
                || ImDialog::hasActiveDialog()
                || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
            shortcutCtx.isTextInputActive = io.WantTextInput || uiWantsKeyboard;
            shortcutCtx.isRightMouseDown = ImGui::IsMouseDown(ImGuiMouseButton_Right);
            shortcutCtx.isRecordingShortcut = recordingBeforeUpdate || recordingAfterUpdate;

            mShortcutMgr->processShortcuts(shortcutCtx);
        }
        
        mProjectMgr->update();

        // 泵送 ED-20 编辑器主线程任务回执
        if (EditorTaskManager::getInstancePtr() != nullptr)
        {
            TASK_MGR.pumpMainThread();
        }

        // 后台 C++ 构建的状态机：跑完之后的热重载 / 进 Play 由它投递到帧末安全点
        if (PlayModeController::getInstancePtr() != nullptr)
        {
            PLAY_MODE_CTRL.onFrameUpdate();
        }

        if (Input::getInstancePtr() != nullptr)
        {
            bool enable = T3D_AGENT.isPlaying();
            if (enable)
            {
                // UI 输入框占用键盘时，不再用 ImGui 的文本输入状态关掉引擎输入。
                if (!uiWantsKeyboard && io.WantTextInput)
                {
                    enable = false;
                }
                else
                {
                    enable = isPlayGameFocused;
                }
            }
            T3D_INPUT.setEnabled(enable);
        }

        ImGui::EndFrame();
    }

    //--------------------------------------------------------------------------

    void EditorApp::enginePreRender()
    {
        ImGui::Render();

        // 首帧诊断：确认 ImGui draw data 是否有效
        //static bool sFirstPreRender = true;
        //if (sFirstPreRender)
        //{
        //    ImDrawData *dd = ImGui::GetDrawData();
        //    EDITOR_LOG_INFO("[DIAG] enginePreRender: DrawData=%p TotalVtxCount=%d TotalIdxCount=%d CmdListsCount=%d DisplaySize=(%.0f,%.0f)",
        //        dd, dd ? dd->TotalVtxCount : -1, dd ? dd->TotalIdxCount : -1, dd ? dd->CmdListsCount : -1,
        //        dd ? dd->DisplaySize.x : 0.0f, dd ? dd->DisplaySize.y : 0.0f);
        //    sFirstPreRender = false;
        //}

        mImGuiImpl->preRender();
    }

    //--------------------------------------------------------------------------

    void EditorApp::enginePostRender()
    {
        mImGuiImpl->postRender();

        // Update and Render additional Platform Windows
        // 注意：非 DX 路径（ImGuiImplTiny3D）已在 postRender() 内部完成
        // multi-viewport 渲染及 GL context 恢复，此处仅 DX 路径需要执行。
#if defined(USE_DX_IMGUI)
        ImGuiIO& io = ImGui::GetIO();
        if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
        {
            ImGui::UpdatePlatformWindows();
            ImGui::RenderPlatformWindowsDefault();
        }
#endif
    }

    //--------------------------------------------------------------------------
    
    NS_END
}



