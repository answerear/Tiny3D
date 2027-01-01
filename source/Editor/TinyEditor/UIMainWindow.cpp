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


#include "UIMainWindow.h"
#include "UIConsoleWindow.h"
#include "UIHierarchyWindow.h"
#include "UIGameWindow.h"
#include "UISceneWindow.h"
#include "ImErrors.h"
#include "UIInspectorWindow.h"
#include "UIProjectWindow.h"
#include "UIPreferencesWindow.h"
#include "UIShortcutsWindow.h"
#include "EditorApp.h"
#include "EditorEventDefine.h"
#include "EditorSceneImpl.h"
#include "UIEditorWidgetID.h"
#include "EditorCommandID.h"
#include "ProjectManager.h"
#include "PlayModeController.h"
#include "CppBuildSystem.h"
#include "ExternalIDELauncher.h"
#include "Documents/EditorDocumentManager.h"
#include "SelectionManager.h"
#include "Undo/UndoManager.h"
#include "Edit/EditorEditService.h"

/// 暂未接入对应引擎子系统（物理/音频/粒子/地形/脚本等）的远期菜单项开关
#ifndef T3D_EDITOR_SHOW_FUTURE_MENUS
#define T3D_EDITOR_SHOW_FUTURE_MENUS 0
#endif

namespace Tiny3D
{
    NS_BEGIN(Editor)
    
    //--------------------------------------------------------------------------

    extern const char *kTinyEditorInitData;

    static const char *kTiny3DGitHubUrl = "https://github.com/answerear/Tiny3D";

    //--------------------------------------------------------------------------
    
    TResult UIMainWindow::onCreate()
    {
        TResult ret;

        do
        {
            ret = registerGlobalCommands();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to register global commands ! ERROR [%d]", ret);
                break;
            }

            ON_MENU_ITEM_MEMBER(ID_MENU_ITEM_PREFERENCES, UIMainWindow::onMenuItemPreferences);
            ON_MENU_ITEM_QUERY_MEMBER(ID_MENU_ITEM_OPEN_CPP_PROJECT, UIMainWindow::onMenuItemEnabledOpenCppProject);
            ON_MENU_ITEM_MEMBER(ID_MENU_ITEM_OPEN_CPP_PROJECT, UIMainWindow::onMenuItemOpenCppProject);
            
            createMenuItemData();

            ret = buildMainMenu();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to build main menu ! ERROR [%d]", ret);
                break;
            }

            mHierarchyWnd = new UIHierarchyWindow();
            ret = mHierarchyWnd->create(ID_HIERARCHY_WINDOW, "Hierarchy", this);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Create hierarchy window failed ! ERROR [%d]", ret);
                break;
            }

            mGameWnd = new UIGameWindow();
            ret = mGameWnd->create(ID_GAME_WINDOW, "Game", this);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Create game window failed ! ERROR [%d]", ret);
                break;
            }

            mSceneWnd = new UISceneWindow();
            ret = mSceneWnd->create(ID_SCENE_WINDOW, "Scene", this);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Create scene window failed ! ERROR [%d]", ret);
                break;
            }

            mInspectorWnd = new UIInspectorWindow();
            ret = mInspectorWnd->create(ID_INSPECTOR_WINDOW, "Inspector", this);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Create inspector window failed ! ERROR [%d]", ret);
                break;
            }

            mProjectWnd = new UIProjectWindow();
            ret = mProjectWnd->create(ID_PROJECT_WINDOW, "Project", this);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Create project window failed ! ERROR [%d]", ret);
                break;
            }

            mConsoleWnd = new UIConsoleWindow();
            ret = mConsoleWnd->create(ID_CONSOLE_WINDOW, "Console", this);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Create console window failed ! ERROR [%d]", ret);
                break;
            }

            mPreferencesWnd = new UIPreferencesWindow();
            ret = mPreferencesWnd->create(ID_PREFERENCES_WINDOW, "Preferences", this);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Create preferences window failed ! ERROR [%d]", ret);
                break;
            }

            mShortcutsWnd = new UIShortcutsWindow();
            ret = mShortcutsWnd->create(ID_SHORTCUTS_WINDOW, "Shortcuts", this);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Create shortcuts window failed ! ERROR [%d]", ret);
                break;
            }
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    void UIMainWindow::onDestroy()
    {
        // 对话框和其它子窗口一样是本窗口的子控件，由 ImWindow::onDestroy 统一销毁，
        // 这里只把引用清掉
        mCppBuildProgressDlg = nullptr;
        mCppBuildProgressShown = false;
        mShortcutsWnd = nullptr;
        mPreferencesWnd = nullptr;

        unregisterGlobalCommands();
        unregisterAllMenuEvents();
        unregisterAllEvent();
        ImWindow::onDestroy();
    }

    //--------------------------------------------------------------------------

    bool UIMainWindow::onGUIBegin()
    {
        checkFocused();

        updateCppBuildProgress();

        return true;
    }

    //--------------------------------------------------------------------------

    void UIMainWindow::updateCppBuildProgress()
    {
        if (PlayModeController::getInstancePtr() == nullptr)
        {
            return;
        }

        const bool building = PLAY_MODE_CTRL.isBuildInFlight();

        if (!building)
        {
            if (mCppBuildProgressShown && mCppBuildProgressDlg != nullptr)
            {
                mCppBuildProgressDlg->close();
                mCppBuildProgressShown = false;
            }
            return;
        }

        if (mCppBuildProgressDlg == nullptr)
        {
            mCppBuildProgressDlg = new ImProgressDialog();

            // 空按钮名 + 无关闭按钮 = 不可取消。半路 kill cmake 会在构建树里留下
            // 半成品 obj 和错的 tlog，下次编译反而更慢更容易出怪问题
            ImDialogButton button;
            if (T3D_FAILED(mCppBuildProgressDlg->create(ID_CPP_BUILD_PROGRESS_DIALOG,
                ESTR(TXT_COMPILE_CPP, "Compile C++"),
                ImProgressDialog::Style::Indeterminate, button, this, false)))
            {
                EDITOR_LOG_ERROR("Failed to create the C++ build progress dialog !");
                T3D_SAFE_DELETE(mCppBuildProgressDlg);
                return;
            }

            mCppBuildProgressDlg->setSize(ImVec2(420.0f, 0.0f));
        }

        String stage = CPP_BUILD_SYS.getBuildStage();
        if (stage.empty())
        {
            stage = "Working ...";
        }

        mCppBuildProgressDlg->setText(stage, false);

        if (!mCppBuildProgressShown)
        {
            mCppBuildProgressDlg->show(ImDialog::ShowType::kOverlay);
            mCppBuildProgressShown = true;
        }
    }

    //--------------------------------------------------------------------------

    void UIMainWindow::onGUI()
    {
        drawAboutModal();
    }

    //--------------------------------------------------------------------------

    void UIMainWindow::onGUIEnd()
    {
    }

    //--------------------------------------------------------------------------

    TResult UIMainWindow::createMenuItemData()
    {
        TResult ret = T3D_OK;

        do
        {
            auto queryDisableDefault = [](ImWidget *widget) { return false; };
            auto queryEnableDefault = [](ImWidget *widget) { return true; };

            // Separator
            IM_MENU_ITEM_DATA(ImMenuItemType::kSeparator, ID_MENU_SEPARATOR, "", "", "", nullptr, nullptr, nullptr)

            ret = createFileMenuItemData(queryEnableDefault, queryDisableDefault);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to create file menu item data ! ERROR [%d]", ret);
                break;
            }

            ret = createEditMenuItemData(queryEnableDefault, queryDisableDefault);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to create edit menu item data ! ERROR [%d]", ret);
                break;
            }

            ret = createAssetMenuItemData(queryEnableDefault, queryDisableDefault);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to create assets menu item data ! ERROR [%d]", ret);
                break;
            }

            ret = createGameObjectMenuItemData(queryEnableDefault, queryDisableDefault);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to create gameobject menu item data ! ERROR [%d]", ret);
                break;
            }

            ret = createComponentMenuItemData(queryEnableDefault, queryDisableDefault);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to create component menu item data ! ERROR [%d]", ret);
                break;
            }

            ret = createWindowMenuItemData(queryEnableDefault, queryDisableDefault);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to create window menu item data ! ERROR [%d]", ret);
                break;
            }

            ret = createHelpMenuItemData(queryEnableDefault, queryDisableDefault);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to create help menu item data ! ERROR [%d]", ret);
                break;
            }

            ret = createContextMenuData();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to create context menu data ! ERROR [%d]", ret);
                break;
            }
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult UIMainWindow::createFileMenuItemData(const ImMenuItemQueryCallback &queryEnableDefault, const ImMenuItemQueryCallback &queryDisableDefault)
    {
        // File
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_FILE, STR(TXT_FILE), "", "", nullptr, nullptr, nullptr)

        // New Scene
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_NEW_SCENE, STR(TXT_NEW_SCENE), "Ctrl+N", "", queryDisableDefault, nullptr, nullptr)
        // Open Scene
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_OPEN_SCENE, STR(TXT_OPEN_SCENE), "Ctrl+O", "", queryDisableDefault, nullptr, nullptr)
        // Open Recent Scene
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_OPEN_RECENT_SCENE, STR(TXT_OPEN_RECENT_SCENE), "", "", queryDisableDefault, nullptr, nullptr)

        // Save
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SAVE,
            toCommandID(EditorCommandID::ID_CMD_FILE_SAVE), STR(TXT_SAVE), "", nullptr)
        // Save As
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SAVE_AS, STR(TXT_SAVE_AS), "Ctrl+Shift+S", "", queryDisableDefault, nullptr, nullptr)

        // New Project
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_NEW_PROJECT, STR(TXT_NEW_PROJECT), "", "", queryDisableDefault, nullptr, nullptr)
        // Open Project
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_OPEN_PROJECT, STR(TXT_OPEN_PROJECT), "", "", queryDisableDefault, nullptr, nullptr)
        // Save Project
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SAVE_PROJECT, STR(TXT_SAVE_PROJECT), "", "", queryDisableDefault, nullptr, nullptr)

        // Build Settings...
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_BUILD_SETTINGS,  STR(TXT_BUILD_SETTINGS), "Ctrl+Shift+B", "", queryDisableDefault, nullptr, nullptr)
        // Build And Run
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_BUILD_AND_RUN,  STR(TXT_BUILD_AND_RUN), "Ctrl+B", "", queryDisableDefault, nullptr, nullptr)
        // Validate Runtime Build
        // Runtime 变体平时不参与构建，误用编辑器专有 API 要到导出时才暴露，这里给个随时自查的入口
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_VALIDATE_RUNTIME_BUILD, ESTR(TXT_VALIDATE_RUNTIME_BUILD, "Validate Runtime Build"), "", "",
            [](ImWidget *widget)
            {
                return PROJECT_MGR.isProjectOpened() && !PLAY_MODE_CTRL.isPlaying()
                    && !PLAY_MODE_CTRL.isBuildInFlight();
            },
            nullptr,
            [](ImWidget *widget) { PLAY_MODE_CTRL.validateRuntimeBuild(); })
        
        // Exit
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_EXIT, STR(TXT_EXIT), "", "", queryEnableDefault, nullptr, [](ImWidget*) { static_cast<EditorApp*>(Application::getInstancePtr())->exitApp(); })
        
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult UIMainWindow::createEditMenuItemData(const ImMenuItemQueryCallback &queryEnableDefault, const ImMenuItemQueryCallback &queryDisableDefault)
    {
        // Edit
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_EDIT, STR(TXT_EDIT), "", "", nullptr, nullptr, nullptr)

        // Undo（动态本地化标题：Undo <操作名>）
        IM_MENU_COMMAND_DATA_DYNAMIC(ImMenuItemType::kNormal, ID_MENU_ITEM_UNDO,
            toCommandID(EditorCommandID::ID_CMD_EDIT_UNDO), STR(TXT_UNDO), "", nullptr,
            [](ImWidget *) -> String
            {
                const String base = STR(TXT_UNDO);
                if (EditorDocumentManager::getInstancePtr() != nullptr
                    && UndoManager::getInstancePtr() != nullptr)
                {
                    const DocumentKey doc = DOCUMENT_MGR.getActiveDocument();
                    if (UNDO_MGR.canUndo(doc))
                    {
                        const String label = UNDO_MGR.getUndoLabel(doc);
                        if (!label.empty())
                        {
                            return base + " " + label;
                        }
                    }
                }
                return base;
            })
        // Redo（动态本地化标题：Redo <操作名>）
        IM_MENU_COMMAND_DATA_DYNAMIC(ImMenuItemType::kNormal, ID_MENU_ITEM_REDO,
            toCommandID(EditorCommandID::ID_CMD_EDIT_REDO), STR(TXT_REDO), "", nullptr,
            [](ImWidget *) -> String
            {
                const String base = STR(TXT_REDO);
                if (EditorDocumentManager::getInstancePtr() != nullptr
                    && UndoManager::getInstancePtr() != nullptr)
                {
                    const DocumentKey doc = DOCUMENT_MGR.getActiveDocument();
                    if (UNDO_MGR.canRedo(doc))
                    {
                        const String label = UNDO_MGR.getRedoLabel(doc);
                        if (!label.empty())
                        {
                            return base + " " + label;
                        }
                    }
                }
                return base;
            })

        // Select All
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SELECT_ALL, STR(TXT_SELECT_ALL), "Ctrl+A", "", queryDisableDefault, nullptr, nullptr)
        // Deselect All
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_DESELECT_ALL, STR(TXT_DESELECT_ALL), "Shift+D", "", queryDisableDefault, nullptr, nullptr)
        // Select Children
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SELECT_CHILDREN, STR(TXT_SELECT_CHILDREN), "Shift+C", "", queryDisableDefault, nullptr, nullptr)
        // Select Prefab Root
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SELECT_PREFAB_ROOT,
            toCommandID(EditorCommandID::ID_CMD_EDIT_SELECT_PREFAB_ROOT), STR(TXT_SELECT_PREFAB_ROOT), "", nullptr)
        // Invert Selection
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_INVERT_SELECTION, STR(TXT_INVERT_SELECTION), "Ctrl+I", "", queryDisableDefault, nullptr, nullptr)

        // Cut
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CUT, STR(TXT_CUT), "Ctrl+X", "", queryDisableDefault, nullptr, nullptr)
        // Copy
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_COPY, STR(TXT_COPY), "Ctrl+C", "", queryDisableDefault, nullptr, nullptr)
        // Paste
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_PASTE, STR(TXT_PASTE), "Ctrl+V", "", queryDisableDefault, nullptr, nullptr)

        // Duplicate
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_DUPLICATE, STR(TXT_DUPLICATE), "Ctrl+D", "", queryDisableDefault, nullptr, nullptr)
        // Rename（关联 Hierarchy 局部场景重命名命令，不注册全局 F2）
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_RENAME,
            toCommandID(EditorCommandID::ID_CMD_SCENE_RENAME), STR(TXT_RENAME), "", nullptr)
        // Delete（关联 Hierarchy 局部场景删除命令，不注册全局 Delete）
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_DELETE,
            toCommandID(EditorCommandID::ID_CMD_SCENE_DELETE), STR(TXT_DELETE), "", nullptr)

        // Frame Selected
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_FRAME_SELECTED, STR(TXT_FRAME_SELECTED), "F", "", queryDisableDefault, nullptr, nullptr)
        // Lock View to Selected
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_LOCK_VIEW_TO_SELECTED, STR(TXT_LOCK_VIEW_TO_SELECTED), "Shift+F", "", queryDisableDefault, nullptr, nullptr)

        // Find
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_FIND, STR(TXT_FIND), "Ctrl+F", "", queryDisableDefault, nullptr, nullptr)
        // Search All...
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SEARCH_ALL, STR(TXT_SEARCH_ALL), "", "", queryDisableDefault, nullptr, nullptr)

        // Play
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_PLAY,
            toCommandID(EditorCommandID::ID_CMD_GAME_PLAY), STR(TXT_PLAY), "", nullptr)
        // Pause（待 ED-13 落地后再关联 ID_CMD_GAME_PAUSE）
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_PAUSE, STR(TXT_PAUSE), "Ctrl+Shift+P", "", queryDisableDefault, nullptr, nullptr)
        // Stop
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_STOP,
            toCommandID(EditorCommandID::ID_CMD_GAME_STOP), STR(TXT_STOP), "", nullptr)

        // Project Settings...
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_PROJECT_SETTINGS, STR(TXT_PROJECT_SETTINGS), "", "", queryDisableDefault, nullptr, nullptr)
        // Preferences...
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_PREFERENCES, STR(TXT_PREFERENCES), "", "", queryEnableDefault, nullptr, nullptr)
        // Shortcuts...
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SHORTCUT,
            toCommandID(EditorCommandID::ID_CMD_EDIT_SHORTCUTS), STR(TXT_SHORTCUTS), "", nullptr)
        
        // Graphics Tier
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_GRAPHICS_TIER, STR(TXT_GRAPHICS_TIER), "", "", nullptr, nullptr, nullptr)
        // Tier 1 (LOD <= 200)
        IM_MENU_ITEM_DATA(ImMenuItemType::kCheck, ID_MENU_ITEM_GRAPHICS_TIER_1, STR(TXT_GRAPHICS_TIER_1), "", "", queryEnableDefault,
            [](ImWidget*) { return T3D_AGENT.getSettings().renderSettings.maxShaderLOD == 200; },
            [](ImWidget*) { T3D_AGENT.getSettings().renderSettings.maxShaderLOD = 200; })
        // Tier 2 (LOD <= 400)
        IM_MENU_ITEM_DATA(ImMenuItemType::kCheck, ID_MENU_ITEM_GRAPHICS_TIER_2, STR(TXT_GRAPHICS_TIER_2), "", "", queryEnableDefault,
            [](ImWidget*) { return T3D_AGENT.getSettings().renderSettings.maxShaderLOD == 400; },
            [](ImWidget*) { T3D_AGENT.getSettings().renderSettings.maxShaderLOD = 400; })
        // Tier 3 (Unlimited)
        IM_MENU_ITEM_DATA(ImMenuItemType::kCheck, ID_MENU_ITEM_GRAPHICS_TIER_3, STR(TXT_GRAPHICS_TIER_3), "", "", queryEnableDefault,
            [](ImWidget*) { return T3D_AGENT.getSettings().renderSettings.maxShaderLOD == UINT32_MAX; },
            [](ImWidget*) { T3D_AGENT.getSettings().renderSettings.maxShaderLOD = UINT32_MAX; })
        
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult UIMainWindow::createAssetMenuItemData(const ImMenuItemQueryCallback &queryEnableDefault, const ImMenuItemQueryCallback &queryDisableDefault)
    {
        // Assets
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ASSETS, STR(TXT_ASSETS), "", "", nullptr, nullptr, nullptr)

        // Create
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_CREATE, STR(TXT_CREATE), "", "", nullptr, nullptr, nullptr)

        // Folder
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_FOLDER,
            toCommandID(EditorCommandID::ID_CMD_ASSET_CREATE_FOLDER), STR(TXT_FOLDER), "", nullptr)

#if T3D_EDITOR_SHOW_FUTURE_MENUS
        // Type Script
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_TYPE_SCRIPT, STR(TXT_TYPE_SCRIPT), "", "", queryDisableDefault, nullptr, nullptr)
#endif
        // C++ Class
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CPP_CLASS,
            toCommandID(EditorCommandID::ID_CMD_ASSET_CREATE_CPP_CLASS), STR(TXT_CPP_CLASS), "", nullptr)
#if T3D_EDITOR_SHOW_FUTURE_MENUS
        // 2D
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_2D, STR(TXT_2D), "", "", nullptr, nullptr, nullptr)
        // Physics Material 2D
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_PHYSICS_MATERIAL_2D, STR(TXT_PHYSICS_MATERIAL_2D), "", "", queryDisableDefault, nullptr, nullptr)
#endif
        // Shader（普通菜单项置灰，待 ED-18 接通，避免空 Popup 黑框）
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SHADER, STR(TXT_SHADER), "", "", queryDisableDefault, nullptr, nullptr)
        // Shader Variant Collection
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SHADER_VARIANT_COLLECTION, STR(TXT_SHADER_VARIANT_COLLECTION), "", "", queryDisableDefault, nullptr, nullptr)
        // Dynamic Link Library
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_DYLIB, STR(TXT_DYLIB), "", "", queryDisableDefault, nullptr, nullptr)

        // Scene
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SCENE, STR(TXT_SCENE), "", "", queryDisableDefault, nullptr, nullptr)
        // Scene Template
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SCENE_TEMPLATE, STR(TXT_SCENE_TEMPLATE), "", "", queryDisableDefault, nullptr, nullptr)
        // Prefab
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_PREFAB,
            toCommandID(EditorCommandID::ID_CMD_PREFAB_CREATE), STR(TXT_PREFAB), "", nullptr)
        // Prefab Variant
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_PREFAB_VARIANT,
            toCommandID(EditorCommandID::ID_CMD_PREFAB_CREATE_VARIANT), STR(TXT_PREFAB_VARIANT), "", nullptr)

#if T3D_EDITOR_SHOW_FUTURE_MENUS
        // Audio Mixer
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_AUDIO_MIXER, STR(TXT_AUDIO_MIXER), "", "", queryDisableDefault, nullptr, nullptr)
#endif

        // Material
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_MATERIAL, STR(TXT_MATERIAL), "", "", queryDisableDefault, nullptr, nullptr)
        // Render Texture
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_RENDER_TEXTURE, STR(TXT_RENDER_TEXTURE), "", "", queryDisableDefault, nullptr, nullptr)
#if T3D_EDITOR_SHOW_FUTURE_MENUS
        // Lightmap Parameters
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_LIGHTMAP_PARAMETERS, STR(TXT_LIGHTMAP_PARAMETERS), "", "", queryDisableDefault, nullptr, nullptr)
        // Lighting Settings
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_LIGHTING_SETTINGS, STR(TXT_LIGHTING_SETTINGS), "", "", queryDisableDefault, nullptr, nullptr)

        // Animator Controller
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_ANIMATOR_CONTROLLER, STR(TXT_ANIMATOR_CONTROLLER), "", "", queryDisableDefault, nullptr, nullptr)
#endif
        // Animation
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_ANIMATION, STR(TXT_ANIMATION), "", "", queryDisableDefault, nullptr, nullptr)
#if T3D_EDITOR_SHOW_FUTURE_MENUS
        // Animator Override Controller
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_ANIMATOR_OVERRIDE_CONTROLLER, STR(TXT_ANIMATOR_OVERRIDE_CONTROLLER), "", "", queryDisableDefault, nullptr, nullptr)
        // Avatar Mask
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_AVATAR_MASK, STR(TXT_AVATAR_MASK), "", "", queryDisableDefault, nullptr, nullptr)

        // Timeline
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_TIMELINE, STR(TXT_TIMELINE), "", "", queryDisableDefault, nullptr, nullptr)
        // Signal
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SIGNAL, STR(TXT_SIGNAL), "", "", queryDisableDefault, nullptr, nullptr)
#endif

        // Custom Font
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CUSTOM_FONT, STR(TXT_CUSTOM_FONT), "", "", queryDisableDefault, nullptr, nullptr)

#if T3D_EDITOR_SHOW_FUTURE_MENUS
        // Brush
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_BRUSH, STR(TXT_BRUSH), "", "", queryDisableDefault, nullptr, nullptr)
        // Terrain Layer
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_TERRAIN_LAYER, STR(TXT_TERRAIN_LAYER), "", "", queryDisableDefault, nullptr, nullptr)
#endif
        
        // Show in Explorer
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SHOW_IN_EXPLORER, STR(TXT_SHOW_IN_EXPLORER), "", "", queryDisableDefault, nullptr, nullptr)
        // Open
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_OPEN, STR(TXT_OPEN), "", "", queryDisableDefault, nullptr, nullptr)
        // Delete（关联 Project 局部资产删除命令）
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_DELETE_ASSET,
            toCommandID(EditorCommandID::ID_CMD_ASSET_DELETE), STR(TXT_DELETE), "", nullptr)
        // Rename（关联 Project 局部资产重命名命令）
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_RENAME_ASSET,
            toCommandID(EditorCommandID::ID_CMD_ASSET_RENAME), STR(TXT_RENAME), "", nullptr)
        // Copy path
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_COPY_PATH, STR(TXT_COPY_PATH), "Alt+Ctrl+C", "", queryDisableDefault, nullptr, nullptr)

        // Open Scene Additive
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_OPEN_SCENE_ADDITIVE, STR(TXT_OPEN_SCENE_ADDITIVE), "", "", queryDisableDefault, nullptr, nullptr)

        // View in Package Manager
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_VIEW_IN_PACKAGE_MANAGER, STR(TXT_VIEW_IN_PACKAGE_MANAGER), "", "", queryDisableDefault, nullptr, nullptr)

        // Import New Asset...
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_IMPORT_NEW_ASSET, STR(TXT_IMPORT_NEW_ASSET), "", "", queryDisableDefault, nullptr, nullptr)
        // Import Package
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_IMPORT_PACKAGE, STR(TXT_IMPORT_PACKAGE), "", "", nullptr, nullptr, nullptr);

        // Custom Package
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CUSTOM_PACKAGE, STR(TXT_CUSTOM_PACKAGE), "", "", queryDisableDefault, nullptr, nullptr)
        
        // Export Package...
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_EXPORT_PACKAGE, STR(TXT_EXPORT_PACKAGE), "", "", queryDisableDefault, nullptr, nullptr)
        // Find References In Scene
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_FIND_REFERENCES_IN_SCENE, STR(TXT_FIND_REFERENCES_IN_SCENE), "", "", queryDisableDefault, nullptr, nullptr)
        // Find References In Project
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_FIND_REFERENCES_IN_PROJECT, STR(TXT_FIND_REFERENCES_IN_PROJECT), "", "", queryDisableDefault, nullptr, nullptr)
        // Select Dependencies
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SELECT_DEPENDENCIES, STR(TXT_SELECT_DEPENDENCIES), "", "", queryDisableDefault, nullptr, nullptr)

        // Refresh
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_REFRESH, STR(TXT_REFRESH), "Ctrl+R", "", queryDisableDefault, nullptr, nullptr)
        // Reimport
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_REIMPORT, STR(TXT_REIMPORT), "", "", queryDisableDefault, nullptr, nullptr)

        // Reimport All
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_REIMPORT_ALL, STR(TXT_REIMPORT_ALL), "", "", queryDisableDefault, nullptr, nullptr)

        // Extract From Prefab
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_EXTRACT_FROM_PREFAB,
            toCommandID(EditorCommandID::ID_CMD_PREFAB_EXTRACT), STR(TXT_EXTRACT_FROM_PREFAB), "", nullptr)

        // Open C++ Project
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_OPEN_CPP_PROJECT, STR(TXT_OPEN_CPP_PROJECT), "", "", IM_MENU_ITEM_DEFAULT_QUERY_ENABLED(), nullptr, nullptr)
        // Compile C++
        // 新写的 TCLASS 要编进业务插件并重载后才会出现在 Inspector 的 Add Component 里
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_COMPILE_CPP, STR(TXT_COMPILE_CPP), "", "",
            [](ImWidget *widget) { return PLAY_MODE_CTRL.canCompileCpp(); },
            nullptr,
            [](ImWidget *widget) { PLAY_MODE_CTRL.compileCpp(); })
        // View in Import Activity Window
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_VIEW_IN_IMPORT_ACTIVITY_WINDOW, STR(TXT_VIEW_IN_IMPORT_ACTIVITY_WINDOW), "", "", queryDisableDefault, nullptr, nullptr)
        // Properties
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_PROPERTIES, STR(TXT_PROPERTIES), "Alt+P", "", queryDisableDefault, nullptr, nullptr)
    
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult UIMainWindow::createGameObjectMenuItemData(const ImMenuItemQueryCallback &queryEnableDefault, const ImMenuItemQueryCallback &queryDisableDefault)
    {
        // GameObject
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_GAME_OBJECT, STR(TXT_GAMEOBJECT), "", "", nullptr, nullptr, nullptr)
            
        // Create Empty
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CREATE_EMPTY,
            toCommandID(EditorCommandID::ID_CMD_GAMEOBJECT_CREATE_EMPTY), STR(TXT_CREATE_EMPTY), "", nullptr)
        // Create Empty Child
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CREATE_EMPTY_CHILD, STR(TXT_CREATE_EMPTY_CHILD), "Alt+Shift+N", "", queryDisableDefault, nullptr, nullptr)
        // Create Empty Parent
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CREATE_EMPTY_PARENT, STR(TXT_CREATE_EMPTY_PARENT), "Ctrl+Shift+G", "", queryDisableDefault, nullptr, nullptr)
        // 3D Object
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_3D_OBJECT, STR(TXT_3D_OBJECT), "", "", nullptr, nullptr, nullptr)
        // Cube
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CREATE_CUBE,
            toCommandID(EditorCommandID::ID_CMD_SCENE_CREATE_CUBE), STR(TXT_CUBE), "", nullptr)
        // Sphere
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CREATE_SPHERE,
            toCommandID(EditorCommandID::ID_CMD_SCENE_CREATE_SPHERE), STR(TXT_SPHERE), "", nullptr)
        // Capsule
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CREATE_CAPSULE,
            toCommandID(EditorCommandID::ID_CMD_SCENE_CREATE_CAPSULE), STR(TXT_CAPSULE), "", nullptr)
        // Cylinder
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CREATE_CYLINDER,
            toCommandID(EditorCommandID::ID_CMD_SCENE_CREATE_CYLINDER), STR(TXT_CYLINDER), "", nullptr)
        // Quad
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CREATE_QUAD,
            toCommandID(EditorCommandID::ID_CMD_SCENE_CREATE_QUAD), ESTR(TXT_QUAD, "Quad"), "", nullptr)
        // Plane
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CREATE_PLANE,
            toCommandID(EditorCommandID::ID_CMD_SCENE_CREATE_PLANE), ESTR(TXT_PLANE, "Plane"), "", nullptr)
#if T3D_EDITOR_SHOW_FUTURE_MENUS
        // Effects
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_EFFECTS, STR(TXT_EFFECTS), "", "", queryDisableDefault, nullptr, nullptr)
#endif
        // Light
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_LIGHT, STR(TXT_LIGHT), "", "", queryDisableDefault, nullptr, nullptr)
#if T3D_EDITOR_SHOW_FUTURE_MENUS
        // Audio
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_AUDIO, STR(TXT_AUDIO), "", "", queryDisableDefault, nullptr, nullptr)
        // Video
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_VIDEO, STR(TXT_VIDEO), "", "", queryDisableDefault, nullptr, nullptr)
#endif
        // UI
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_UI, STR(TXT_UI), "", "", queryDisableDefault, nullptr, nullptr)
        // Camera
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CAMERA, STR(TXT_CAMERA), "", "", queryDisableDefault, nullptr, nullptr)

        // Center On Children
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CENTER_ON_CHILDREN, STR(TXT_CENTER_ON_CHILDREN), "", "", queryDisableDefault, nullptr, nullptr)

        // Make Parent
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_MAKE_PARENT, STR(TXT_MAKE_PARENT), "", "", queryDisableDefault, nullptr, nullptr)
        // Clear Parent
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_CLEAR_PARENT, STR(TXT_CLEAR_PARENT), "", "", queryDisableDefault, nullptr, nullptr)

        // Set as first sibling
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SET_AS_FIRST_SIBLING, STR(TXT_SET_AS_FIRST_SIBLING), "Ctrl+=", "", queryDisableDefault, nullptr, nullptr)
        // Set as last sibling
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_SET_AS_LAST_SIBLING, STR(TXT_SET_AS_LAST_SIBLING), "Ctrl+-", "", queryDisableDefault, nullptr, nullptr)
        // Move To View
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_MOVE_TO_VIEW, STR(TXT_MOVE_TO_VIEW), "Ctrl+Alt+F", "", queryDisableDefault, nullptr, nullptr)
        // Align With View
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_ALIGN_WITH_VIEW, STR(TXT_ALIGN_WITH_VIEW), "Ctrl+Shift+F", "", queryDisableDefault, nullptr, nullptr)
        // Align View to Selected
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_ALIGN_VIEW_TO_SELECTED, STR(TXT_ALIGN_VIEW_TO_SELECTED), "", "", queryDisableDefault, nullptr, nullptr)
        // Toggle Active State
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_TOGGLE_ACTIVE_STATE,
            toCommandID(EditorCommandID::ID_CMD_SCENE_TOGGLE_ACTIVE_STATE), STR(TXT_TOGGLE_ACTIVE_STATE), "", nullptr)

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult UIMainWindow::createComponentMenuItemData(const ImMenuItemQueryCallback &queryEnableDefault, const ImMenuItemQueryCallback &queryDisableDefault)
    {
        (void)queryEnableDefault;

        // Component（静态空 Popup 已清理，待 ED-14 接入 RTTR 动态组件分组菜单）
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_COMPONENT, STR(TXT_COMPONENT), "", "", nullptr, nullptr, nullptr);

        // Add...
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_ADD, STR(TXT_ADD), "Ctrl+Shift+A", "", queryDisableDefault, nullptr, nullptr)

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult UIMainWindow::createWindowMenuItemData(const ImMenuItemQueryCallback &queryEnableDefault, const ImMenuItemQueryCallback &queryDisableDefault)
    {
        auto queryCheck = [](ImWidget *widget)
        {
            return widget != nullptr ? widget->isVisible() : false;
        };
        auto toggleWindowVisible = [](ImWidget *widget)
        {
            if (widget != nullptr)
            {
                widget->setVisible(!widget->isVisible());
            }
        };

        #define QUERY_CHECK(widget)             [&window=(widget), &queryCheck](ImWidget*) { return queryCheck(window); }
        #define TOGGLE_WINDOW_VISIBLE(widget)   [&window=(widget), &toggleWindowVisible](ImWidget*) { toggleWindowVisible(window); }
        
        // Window
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_WINDOW, STR(TXT_WINDOW), "", "", nullptr, nullptr, nullptr)
            
        // Panels
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_PANELS, STR(TXT_PANELS), "", "", nullptr, nullptr, nullptr)
        // Console
        IM_MENU_ITEM_DATA(ImMenuItemType::kCheck, ID_MENU_ITEM_CONSOLE_WINDOW, STR(TXT_CONSOLE), "", "", queryEnableDefault, QUERY_CHECK(mConsoleWnd), TOGGLE_WINDOW_VISIBLE(mConsoleWnd))
        // Game
        IM_MENU_ITEM_DATA(ImMenuItemType::kCheck, ID_MENU_ITEM_GAME_WINDOW, STR(TXT_GAME), "", "", queryEnableDefault, QUERY_CHECK(mGameWnd), TOGGLE_WINDOW_VISIBLE(mGameWnd))
        // Hierarchy
        IM_MENU_ITEM_DATA(ImMenuItemType::kCheck, ID_MENU_ITEM_HIERARCHY_WINDOW, STR(TXT_HIERARCHY), "", "", queryEnableDefault, QUERY_CHECK(mHierarchyWnd), TOGGLE_WINDOW_VISIBLE(mHierarchyWnd))
        // Inspector
        IM_MENU_ITEM_DATA(ImMenuItemType::kCheck, ID_MENU_ITEM_INSPECTOR_WINDOW, STR(TXT_INSPECTOR), "", "", queryEnableDefault,QUERY_CHECK(mInspectorWnd), TOGGLE_WINDOW_VISIBLE(mInspectorWnd))
        // Project
        IM_MENU_ITEM_DATA(ImMenuItemType::kCheck, ID_MENU_ITEM_PROJECT_WINDOW, STR(TXT_PROJECT), "", "", queryEnableDefault,QUERY_CHECK(mProjectWnd), TOGGLE_WINDOW_VISIBLE(mProjectWnd))
        // Scene
        IM_MENU_ITEM_DATA(ImMenuItemType::kCheck, ID_MENU_ITEM_SCENE_WINDOW, STR(TXT_SCENE), "", "", queryEnableDefault,QUERY_CHECK(mSceneWnd), TOGGLE_WINDOW_VISIBLE(mSceneWnd))

        // Next Window
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_NEXT_WINDOW, STR(TXT_NEXT_WINDOW), "Ctrl+Tab", "", queryDisableDefault, nullptr, nullptr)
        // Previous Window
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_PREV_WINDOW, STR(TXT_PREV_WINDOW), "Ctrl+Shift+Tab", "", queryDisableDefault, nullptr, nullptr)

        // Layouts
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_LAYOUTS, STR(TXT_LAYOUTS), "", "", queryEnableDefault, nullptr, nullptr)
        // Reset All Layouts
        IM_MENU_ITEM_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_RESET_ALL_LAYOUTS, STR(TXT_RESET_ALL_LAYOUTS), "", "", queryDisableDefault, nullptr, nullptr)

        // General
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_GENERAL, STR(TXT_GENERAL), "", "", queryDisableDefault, nullptr, nullptr);
        // Rendering
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_RENDERING_WINDOW, STR(TXT_RENDERING), "", "", queryDisableDefault, nullptr, nullptr);
        // Animation
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_ANIMATION_WINDOW, STR(TXT_ANIMATION), "", "", queryDisableDefault, nullptr, nullptr);
#if T3D_EDITOR_SHOW_FUTURE_MENUS
        // Audio
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_AUDIO_WINDOW, STR(TXT_AUDIO), "", "", queryDisableDefault, nullptr, nullptr);
#endif
        // Analysis
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_ANALYSIS, STR(TXT_ANALYSIS), "", "", queryDisableDefault, nullptr, nullptr);
#if T3D_EDITOR_SHOW_FUTURE_MENUS
        // AI
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_ITEM_AI, STR(TXT_AI), "", "", queryDisableDefault, nullptr, nullptr);
#endif

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult UIMainWindow::createHelpMenuItemData(const ImMenuItemQueryCallback &queryEnableDefault, const ImMenuItemQueryCallback &queryDisableDefault)
    {
        (void)queryDisableDefault;

        // Help
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_MENU_HELP, STR(TXT_HELP), "", "", queryEnableDefault, nullptr, nullptr)

        // About
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_ABOUT,
            toCommandID(EditorCommandID::ID_CMD_HELP_ABOUT), STR(TXT_ABOUT), "", nullptr)

        // User Manual
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_USER_MANUAL,
            toCommandID(EditorCommandID::ID_CMD_HELP_USER_MANUAL), STR(TXT_USER_MANUAL), "", nullptr)
        // API Document
        IM_MENU_COMMAND_DATA(ImMenuItemType::kNormal, ID_MENU_ITEM_API_DOCUMENT,
            toCommandID(EditorCommandID::ID_CMD_HELP_API_DOCUMENT), STR(TXT_API_DOCUMENT), "", nullptr)
        
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult UIMainWindow::createContextMenuData()
    {
        IM_MENU_ITEM_DATA(ImMenuItemType::kPopup, ID_PROJECT_ASSET_CONTEXT_MENU, "##ProjectContextMenu", "", "", nullptr, nullptr, nullptr)
        
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult UIMainWindow::buildMainMenu()
    {
        TResult ret = T3D_OK;

        do
        {
            mMenuBar = new ImMenuBar();
            ret = mMenuBar->create(ID_MAIN_MENU, "Main Menu", this);
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to create main menu bar ! ERROR [%d]", ret);
                break;
            }
            
            ret = buildFileMenu();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to build file menu ! ERROR [%d]", ret);
                break;
            }

            ret = buildEditMenu();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to build edit menu ! ERROR [%d]", ret);
                break;
            }

            ret = buildAssetMenu();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to build asset menu ! ERROR [%d]", ret);
                break;
            }

            ret = buildGameObjectMenu();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to build game object menu ! ERROR [%d]", ret);
                break;
            }

            ret = buildComponentMenu();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to build component menu ! ERROR [%d]", ret);
                break;
            }

            ret = buildWindowMenu();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to build window menu ! ERROR [%d]", ret);
                break;
            }

            ret = buildHelpMenu();
            if (T3D_FAILED(ret))
            {
                EDITOR_LOG_ERROR("Failed to build help menu ! ERROR [%d]", ret);
                break;
            }
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult UIMainWindow::buildFileMenu()
    {
        TResult ret = T3D_OK;

        do
        {
            IM_MENU_BEGIN(mMenuBar)
                IM_MENU_POPUP_BEGIN(ID_MENU_FILE)
                    IM_MENU_ITEM(ID_MENU_ITEM_NEW_SCENE)    // New Scene
                    IM_MENU_ITEM(ID_MENU_ITEM_OPEN_SCENE)   // Open Scene
                    IM_MENU_ITEM(ID_MENU_ITEM_OPEN_RECENT_SCENE)    // Open Recent Scene

                    IM_MENU_SEPARATOR() // Separator

                    IM_MENU_ITEM(ID_MENU_ITEM_SAVE) // Save
                    IM_MENU_ITEM(ID_MENU_ITEM_SAVE_AS)  // Save As

                    IM_MENU_SEPARATOR() // Separator

                    IM_MENU_ITEM(ID_MENU_ITEM_NEW_PROJECT)  // New Project
                    IM_MENU_ITEM(ID_MENU_ITEM_OPEN_PROJECT) // Open Project
                    IM_MENU_ITEM(ID_MENU_ITEM_SAVE_PROJECT) // Save Project

                    IM_MENU_SEPARATOR() // Separator

                    IM_MENU_ITEM(ID_MENU_ITEM_BUILD_SETTINGS)   // Build Settings...
                    IM_MENU_ITEM(ID_MENU_ITEM_BUILD_AND_RUN)    // Build And Run
                    IM_MENU_ITEM(ID_MENU_ITEM_VALIDATE_RUNTIME_BUILD)   // Validate Runtime Build

                    IM_MENU_SEPARATOR() // Separator

                    IM_MENU_ITEM(ID_MENU_ITEM_EXIT) // Exit
                IM_MENU_POPUP_END()
            IM_MENU_END()
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult UIMainWindow::buildEditMenu()
    {
        IM_MENU_BEGIN(mMenuBar)
            IM_MENU_POPUP_BEGIN(ID_MENU_EDIT)
                IM_MENU_ITEM(ID_MENU_ITEM_UNDO) // Undo
                IM_MENU_ITEM(ID_MENU_ITEM_REDO) // Redo

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_SELECT_ALL) // Select All
                IM_MENU_ITEM(ID_MENU_ITEM_DESELECT_ALL) // Deselect All
                IM_MENU_ITEM(ID_MENU_ITEM_SELECT_CHILDREN) // Select Children
                IM_MENU_ITEM(ID_MENU_ITEM_SELECT_PREFAB_ROOT) // Select Prefab Root
                IM_MENU_ITEM(ID_MENU_ITEM_INVERT_SELECTION) // Invert Selection

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_CUT) // Cut
                IM_MENU_ITEM(ID_MENU_ITEM_COPY) // Copy
                IM_MENU_ITEM(ID_MENU_ITEM_PASTE) // Paste

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_DUPLICATE) // Duplicate
                IM_MENU_ITEM_WITH_CONTEXT(ID_MENU_ITEM_RENAME, ID_HIERARCHY_WINDOW) // Rename
                IM_MENU_ITEM_WITH_CONTEXT(ID_MENU_ITEM_DELETE, ID_HIERARCHY_WINDOW) // Delete

                IM_MENU_SEPARATOR() // Separator
            
                IM_MENU_ITEM(ID_MENU_ITEM_FRAME_SELECTED) // Frame Selected
                IM_MENU_ITEM(ID_MENU_ITEM_LOCK_VIEW_TO_SELECTED) // Lock View to Selected

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_FIND) // Find
                IM_MENU_ITEM(ID_MENU_ITEM_SEARCH_ALL) // Search All...

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_PLAY) // Play
                IM_MENU_ITEM(ID_MENU_ITEM_PAUSE) // Pause
                IM_MENU_ITEM(ID_MENU_ITEM_STOP) // Stop

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_PROJECT_SETTINGS) // Project Settings...
                IM_MENU_ITEM(ID_MENU_ITEM_PREFERENCES) // Preferences...
                IM_MENU_ITEM(ID_MENU_ITEM_SHORTCUT) // Shortcuts...

                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_GRAPHICS_TIER)// Graphics Tier
                    IM_MENU_CHECK(ID_MENU_ITEM_GRAPHICS_TIER_1) // Tier 1
                    IM_MENU_CHECK(ID_MENU_ITEM_GRAPHICS_TIER_2) // Tier 2
                    IM_MENU_CHECK(ID_MENU_ITEM_GRAPHICS_TIER_3) // Tier 3
                IM_MENU_POPUP_END()
            IM_MENU_POPUP_END()
        IM_MENU_END()
        
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult UIMainWindow::buildAssetMenu()
    {
        IM_MENU_BEGIN(mMenuBar)
            IM_MENU_POPUP_BEGIN(ID_MENU_ASSETS)
                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_CREATE)
                    IM_MENU_ITEM_WITH_CONTEXT(ID_MENU_ITEM_FOLDER, ID_PROJECT_WINDOW)   // Folder

                    IM_MENU_SEPARATOR() // Separator

#if T3D_EDITOR_SHOW_FUTURE_MENUS
                    IM_MENU_ITEM(ID_MENU_ITEM_TYPE_SCRIPT)  // Type Script
#endif
                    IM_MENU_ITEM_WITH_CONTEXT(ID_MENU_ITEM_CPP_CLASS, ID_PROJECT_WINDOW)    // C++ Class
#if T3D_EDITOR_SHOW_FUTURE_MENUS
                    IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_2D)    // 2D
                        IM_MENU_ITEM(ID_MENU_ITEM_PHYSICS_MATERIAL_2D)    // Physics Material 2D
                    IM_MENU_POPUP_END()
#endif
                    IM_MENU_ITEM(ID_MENU_ITEM_SHADER)    // Shader
                    IM_MENU_ITEM(ID_MENU_ITEM_SHADER_VARIANT_COLLECTION)    // Shader Variant Collection
                    IM_MENU_ITEM(ID_MENU_ITEM_DYLIB)    // Dynamic Link Library

                    IM_MENU_SEPARATOR() // Separator

                    IM_MENU_ITEM(ID_MENU_ITEM_SCENE)    // Scene
                    IM_MENU_ITEM(ID_MENU_ITEM_SCENE_TEMPLATE)   // Scene Template
                    IM_MENU_ITEM(ID_MENU_ITEM_PREFAB)   // Prefab
                    IM_MENU_ITEM(ID_MENU_ITEM_PREFAB_VARIANT)   // Prefab Variant

#if T3D_EDITOR_SHOW_FUTURE_MENUS
                    IM_MENU_SEPARATOR() // Separator

                    IM_MENU_ITEM(ID_MENU_ITEM_AUDIO_MIXER)  // Audio Mixer
#endif

                    IM_MENU_SEPARATOR() // Separator

                    IM_MENU_ITEM(ID_MENU_ITEM_MATERIAL) // Material
                    IM_MENU_ITEM(ID_MENU_ITEM_RENDER_TEXTURE)   // Render Texture
#if T3D_EDITOR_SHOW_FUTURE_MENUS
                    IM_MENU_ITEM(ID_MENU_ITEM_LIGHTMAP_PARAMETERS)  // Lightmap Parameters
                    IM_MENU_ITEM(ID_MENU_ITEM_LIGHTING_SETTINGS)    // Lighting Settings
#endif

                    IM_MENU_SEPARATOR() // Separator

#if T3D_EDITOR_SHOW_FUTURE_MENUS
                    IM_MENU_ITEM(ID_MENU_ITEM_ANIMATOR_CONTROLLER)  // Animator Controller
#endif
                    IM_MENU_ITEM(ID_MENU_ITEM_ANIMATION)    // Animation
#if T3D_EDITOR_SHOW_FUTURE_MENUS
                    IM_MENU_ITEM(ID_MENU_ITEM_ANIMATOR_OVERRIDE_CONTROLLER) // Animator Override Controller
                    IM_MENU_ITEM(ID_MENU_ITEM_AVATAR_MASK)  // Avatar Mask

                    IM_MENU_SEPARATOR() // Separator

                    IM_MENU_ITEM(ID_MENU_ITEM_TIMELINE) // Timeline
                    IM_MENU_ITEM(ID_MENU_ITEM_SIGNAL)   // Signal
#endif

                    IM_MENU_SEPARATOR() // Separator

                    IM_MENU_ITEM(ID_MENU_ITEM_CUSTOM_FONT) // Custom Font

#if T3D_EDITOR_SHOW_FUTURE_MENUS
                    IM_MENU_SEPARATOR() // Separator

                    IM_MENU_ITEM(ID_MENU_ITEM_BRUSH)    // Brush
                    IM_MENU_ITEM(ID_MENU_ITEM_TERRAIN_LAYER)    // Terrain Layer
#endif

                IM_MENU_POPUP_END()

                IM_MENU_ITEM(ID_MENU_ITEM_SHOW_IN_EXPLORER) // Show in Explorer
                IM_MENU_ITEM(ID_MENU_ITEM_OPEN) // Open
                IM_MENU_ITEM_WITH_CONTEXT(ID_MENU_ITEM_DELETE_ASSET, ID_PROJECT_WINDOW) // Delete
                IM_MENU_ITEM_WITH_CONTEXT(ID_MENU_ITEM_RENAME_ASSET, ID_PROJECT_WINDOW) // Rename
                IM_MENU_ITEM(ID_MENU_ITEM_COPY_PATH)    // Copy path
        
                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_OPEN_SCENE_ADDITIVE)  // Open Scene Additive

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_VIEW_IN_PACKAGE_MANAGER)  // View in Package Manager

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_IMPORT_NEW_ASSET) // Import New Asset...            
                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_IMPORT_PACKAGE)    // Import Package
                    IM_MENU_ITEM(ID_MENU_ITEM_CUSTOM_PACKAGE)   // Custom Package
                IM_MENU_POPUP_END()        
                IM_MENU_ITEM(ID_MENU_ITEM_EXPORT_PACKAGE)   // Export Package...            
                IM_MENU_ITEM(ID_MENU_ITEM_FIND_REFERENCES_IN_SCENE) // Find References In Scene
                IM_MENU_ITEM(ID_MENU_ITEM_FIND_REFERENCES_IN_PROJECT)   // Find References In Project
                IM_MENU_ITEM(ID_MENU_ITEM_SELECT_DEPENDENCIES)  // Select Dependencies

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_REFRESH)  // Refresh
                IM_MENU_ITEM(ID_MENU_ITEM_REIMPORT) // Reimport

                IM_MENU_SEPARATOR() // Separator

                // Reimport All
                IM_MENU_ITEM(ID_MENU_ITEM_REIMPORT_ALL)

                IM_MENU_SEPARATOR() // Separator

                // Extract From Prefab
                IM_MENU_ITEM(ID_MENU_ITEM_EXTRACT_FROM_PREFAB)

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_OPEN_CPP_PROJECT) // Open C++ Project
                IM_MENU_ITEM(ID_MENU_ITEM_COMPILE_CPP)  // Compile C++
                IM_MENU_ITEM(ID_MENU_ITEM_VIEW_IN_IMPORT_ACTIVITY_WINDOW)   // View in Import Activity Window
                IM_MENU_ITEM(ID_MENU_ITEM_PROPERTIES)   // Properties
            IM_MENU_POPUP_END()
        IM_MENU_END()

        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------

    TResult UIMainWindow::buildGameObjectMenu()
    {
        IM_MENU_BEGIN(mMenuBar)
            IM_MENU_POPUP_BEGIN(ID_MENU_GAME_OBJECT)    // GameObject
                IM_MENU_ITEM(ID_MENU_ITEM_CREATE_EMPTY) // Create Empty
                IM_MENU_ITEM(ID_MENU_ITEM_CREATE_EMPTY_CHILD)   // Create Empty Child
                IM_MENU_ITEM(ID_MENU_ITEM_CREATE_EMPTY_PARENT)  // Create Empty Parent
                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_3D_OBJECT) // 3D Object
                    IM_MENU_ITEM(ID_MENU_ITEM_CREATE_CUBE) // Cube
                    IM_MENU_ITEM(ID_MENU_ITEM_CREATE_SPHERE)   // Sphere
                    IM_MENU_ITEM(ID_MENU_ITEM_CREATE_CAPSULE)  // Capsule
                    IM_MENU_ITEM(ID_MENU_ITEM_CREATE_CYLINDER)  // Cylinder
                    IM_MENU_ITEM(ID_MENU_ITEM_CREATE_QUAD)  // Quad
                    IM_MENU_ITEM(ID_MENU_ITEM_CREATE_PLANE) // Plane
                IM_MENU_POPUP_END()
#if T3D_EDITOR_SHOW_FUTURE_MENUS
                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_EFFECTS)   // Effects
                IM_MENU_POPUP_END()
#endif
                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_LIGHT) // Light
                IM_MENU_POPUP_END()
#if T3D_EDITOR_SHOW_FUTURE_MENUS
                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_AUDIO) // Audio
                IM_MENU_POPUP_END()
                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_VIDEO) // Video
                IM_MENU_POPUP_END()
#endif
                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_UI)    // UI
                IM_MENU_POPUP_END()
                IM_MENU_ITEM(ID_MENU_ITEM_CAMERA)   // Camera

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_CENTER_ON_CHILDREN)   // Center On Children

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_MAKE_PARENT)  // Make Parent
                IM_MENU_ITEM(ID_MENU_ITEM_CLEAR_PARENT) // Clear Parent

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_SET_AS_FIRST_SIBLING) // Set as first sibling
                IM_MENU_ITEM(ID_MENU_ITEM_SET_AS_LAST_SIBLING)  // Set as last sibling
                IM_MENU_ITEM(ID_MENU_ITEM_MOVE_TO_VIEW) // Move To View
                IM_MENU_ITEM(ID_MENU_ITEM_ALIGN_WITH_VIEW)  // Align With View
                IM_MENU_ITEM(ID_MENU_ITEM_ALIGN_VIEW_TO_SELECTED)   // Align View to Selected
                IM_MENU_ITEM(ID_MENU_ITEM_TOGGLE_ACTIVE_STATE)  // Toggle Active State
            IM_MENU_POPUP_END()
        IM_MENU_END()
        
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------

    TResult UIMainWindow::buildComponentMenu()
    {
        IM_MENU_BEGIN(mMenuBar)
            IM_MENU_POPUP_BEGIN(ID_MENU_COMPONENT)
                IM_MENU_ITEM(ID_MENU_ITEM_ADD)  // Add...
            IM_MENU_POPUP_END()
        IM_MENU_END()

        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------
    
    TResult UIMainWindow::buildWindowMenu()
    {
        IM_MENU_BEGIN(mMenuBar)
            IM_MENU_POPUP_BEGIN(ID_MENU_WINDOW) // Window
                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_PANELS)   // Panels
                    IM_MENU_CHECK(ID_MENU_ITEM_CONSOLE_WINDOW)   // Console
                    IM_MENU_CHECK(ID_MENU_ITEM_GAME_WINDOW)  // Game
                    IM_MENU_CHECK(ID_MENU_ITEM_HIERARCHY_WINDOW) // Hierarchy
                    IM_MENU_CHECK(ID_MENU_ITEM_INSPECTOR_WINDOW) // Inspector
                    IM_MENU_CHECK(ID_MENU_ITEM_PROJECT_WINDOW)   // Project
                    IM_MENU_CHECK(ID_MENU_ITEM_SCENE_WINDOW) // Scene
                IM_MENU_POPUP_END()
            
                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_NEXT_WINDOW)  // Next Window
                IM_MENU_ITEM(ID_MENU_ITEM_PREV_WINDOW)  // Previous Window

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_LAYOUTS)   // Layouts
                    IM_MENU_ITEM(ID_MENU_ITEM_RESET_ALL_LAYOUTS)    // Reset All Layouts
                IM_MENU_POPUP_END()

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_GENERAL)   // General
                IM_MENU_POPUP_END()
                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_RENDERING_WINDOW)  // Rendering
                IM_MENU_POPUP_END()
                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_ANIMATION_WINDOW)  // Animation
                IM_MENU_POPUP_END()
#if T3D_EDITOR_SHOW_FUTURE_MENUS
                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_AUDIO_WINDOW)  // Audio
                IM_MENU_POPUP_END()
#endif
                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_ANALYSIS)  // Analysis
                IM_MENU_POPUP_END()
#if T3D_EDITOR_SHOW_FUTURE_MENUS
                IM_MENU_POPUP_BEGIN(ID_MENU_ITEM_AI)    // AI
                IM_MENU_POPUP_END()
#endif
            IM_MENU_POPUP_END()
        IM_MENU_END()

        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------

    TResult UIMainWindow::buildHelpMenu()
    {
        IM_MENU_BEGIN(mMenuBar)
            IM_MENU_POPUP_BEGIN(ID_MENU_HELP);
                IM_MENU_ITEM(ID_MENU_ITEM_ABOUT)  // About

                IM_MENU_SEPARATOR() // Separator

                IM_MENU_ITEM(ID_MENU_ITEM_USER_MANUAL)  // User Manual
                IM_MENU_ITEM(ID_MENU_ITEM_API_DOCUMENT) // API Document
            IM_MENU_POPUP_END()
        IM_MENU_END()
        
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------

    TResult UIMainWindow::registerGlobalCommands()
    {
        if (ImShortcutManager::getInstancePtr() == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        // Edit -> Undo (Ctrl+Z)
        {
            ImShortcutCommand cmd;
            cmd.commandID = toCommandID(EditorCommandID::ID_CMD_EDIT_UNDO);
            cmd.commandKey = "Edit.Undo";
            cmd.category = "Edit";
            cmd.displayName = "Undo";
            cmd.scope = ImShortcutScope::kGlobal;
            cmd.contextWindowID = 0;
            cmd.flags = kShortcutFlagNone;
            cmd.defaultChord = ImGuiMod_Shortcut | ImGuiKey_Z;
            cmd.canExecute = []()
            {
                if (EditorDocumentManager::getInstancePtr() == nullptr
                    || UndoManager::getInstancePtr() == nullptr)
                {
                    return false;
                }
                return UNDO_MGR.canUndo(DOCUMENT_MGR.getActiveDocument());
            };
            cmd.execute = []()
            {
                if (EditorEditService::getInstancePtr() != nullptr)
                {
                    EDIT_SERVICE.finishAllContinuousEdits(true);
                }
                if (EditorDocumentManager::getInstancePtr() != nullptr
                    && UndoManager::getInstancePtr() != nullptr)
                {
                    UNDO_MGR.undo(DOCUMENT_MGR.getActiveDocument());
                }
            };

            const TResult ret = IM_SHORTCUT_MGR.registerCommand(cmd);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        // Edit -> Redo (Ctrl+Y)
        {
            ImShortcutCommand cmd;
            cmd.commandID = toCommandID(EditorCommandID::ID_CMD_EDIT_REDO);
            cmd.commandKey = "Edit.Redo";
            cmd.category = "Edit";
            cmd.displayName = "Redo";
            cmd.scope = ImShortcutScope::kGlobal;
            cmd.contextWindowID = 0;
            cmd.flags = kShortcutFlagNone;
            cmd.defaultChord = ImGuiMod_Shortcut | ImGuiKey_Y;
            cmd.canExecute = []()
            {
                if (EditorDocumentManager::getInstancePtr() == nullptr
                    || UndoManager::getInstancePtr() == nullptr)
                {
                    return false;
                }
                return UNDO_MGR.canRedo(DOCUMENT_MGR.getActiveDocument());
            };
            cmd.execute = []()
            {
                if (EditorEditService::getInstancePtr() != nullptr)
                {
                    EDIT_SERVICE.finishAllContinuousEdits(true);
                }
                if (EditorDocumentManager::getInstancePtr() != nullptr
                    && UndoManager::getInstancePtr() != nullptr)
                {
                    UNDO_MGR.redo(DOCUMENT_MGR.getActiveDocument());
                }
            };

            const TResult ret = IM_SHORTCUT_MGR.registerCommand(cmd);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        // GameObject -> Toggle Active State (Alt+Shift+A)
        {
            ImShortcutCommand cmd;
            cmd.commandID = toCommandID(EditorCommandID::ID_CMD_SCENE_TOGGLE_ACTIVE_STATE);
            cmd.commandKey = "GameObject.ToggleActiveState";
            cmd.category = "GameObject";
            cmd.displayName = "Toggle Active State";
            cmd.scope = ImShortcutScope::kGlobal;
            cmd.contextWindowID = 0;
            cmd.flags = kShortcutFlagNone;
            cmd.defaultChord = ImGuiMod_Alt | ImGuiMod_Shift | ImGuiKey_A;
            cmd.canExecute = []()
            {
                if (EditorDocumentManager::getInstancePtr() == nullptr
                    || SelectionManager::getInstancePtr() == nullptr)
                {
                    return false;
                }
                const DocumentKey doc = DOCUMENT_MGR.getActiveDocument();
                if (!DOCUMENT_MGR.isEditable(doc))
                {
                    return false;
                }
                return !SELECTION_MGR.getSelectedGameObjectUUIDs(doc).empty();
            };
            cmd.execute = []()
            {
                if (EditorDocumentManager::getInstancePtr() == nullptr
                    || SelectionManager::getInstancePtr() == nullptr
                    || EditorEditService::getInstancePtr() == nullptr)
                {
                    return;
                }
                const DocumentKey doc = DOCUMENT_MGR.getActiveDocument();
                const TArray<UUID> ids = SELECTION_MGR.getSelectedGameObjectUUIDs(doc);
                if (ids.empty())
                {
                    return;
                }
                GameObject *primary = SELECTION_MGR.resolvePrimaryGameObject(doc);
                const bool targetActive = (primary != nullptr) ? !primary->isActive() : true;
                EDIT_SERVICE.setGameObjectsActive(doc, ids, targetActive);
            };

            const TResult ret = IM_SHORTCUT_MGR.registerCommand(cmd);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        // File -> Save (Ctrl+S，允许在文本框内穿透触发)
        {
            ImShortcutCommand cmd;
            cmd.commandID = toCommandID(EditorCommandID::ID_CMD_FILE_SAVE);
            cmd.commandKey = "File.Save";
            cmd.category = "File";
            cmd.displayName = "Save";
            cmd.scope = ImShortcutScope::kGlobal;
            cmd.contextWindowID = 0;
            cmd.flags = kShortcutFlagAllowInTextInput;
            cmd.defaultChord = ImGuiMod_Shortcut | ImGuiKey_S;
            cmd.canExecute = []() { return PROJECT_MGR.isProjectModified(); };
            cmd.execute = []() { PROJECT_MGR.saveProject(); };

            const TResult ret = IM_SHORTCUT_MGR.registerCommand(cmd);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        // Edit -> Play (Ctrl+P，Play 态 Game 窗口聚焦时放行)
        {
            ImShortcutCommand cmd;
            cmd.commandID = toCommandID(EditorCommandID::ID_CMD_GAME_PLAY);
            cmd.commandKey = "Game.Play";
            cmd.category = "Edit";
            cmd.displayName = "Play";
            cmd.scope = ImShortcutScope::kGlobalPlaySafe;
            cmd.contextWindowID = 0;
            cmd.flags = kShortcutFlagNone;
            cmd.defaultChord = ImGuiMod_Shortcut | ImGuiKey_P;
            cmd.canExecute = []() { return PLAY_MODE_CTRL.canPlay() && !PLAY_MODE_CTRL.isPlaying(); };
            cmd.execute = []() { PLAY_MODE_CTRL.play(); };

            const TResult ret = IM_SHORTCUT_MGR.registerCommand(cmd);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        // Edit -> Stop (Ctrl+Alt+P，Play 态 Game 窗口聚焦及游戏内 UI 输入框活跃时均可穿透退出 Play)
        {
            ImShortcutCommand cmd;
            cmd.commandID = toCommandID(EditorCommandID::ID_CMD_GAME_STOP);
            cmd.commandKey = "Game.Stop";
            cmd.category = "Edit";
            cmd.displayName = "Stop";
            cmd.scope = ImShortcutScope::kGlobalPlaySafe;
            cmd.contextWindowID = 0;
            cmd.flags = kShortcutFlagAllowInTextInput;
            cmd.defaultChord = ImGuiMod_Shortcut | ImGuiMod_Alt | ImGuiKey_P;
            cmd.canExecute = []() { return PLAY_MODE_CTRL.isPlaying(); };
            cmd.execute = []() { PLAY_MODE_CTRL.stop(); };

            const TResult ret = IM_SHORTCUT_MGR.registerCommand(cmd);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        // Edit -> Select Prefab Root (Ctrl+Shift+R)
        {
            ImShortcutCommand cmd;
            cmd.commandID = toCommandID(EditorCommandID::ID_CMD_EDIT_SELECT_PREFAB_ROOT);
            cmd.commandKey = "Edit.SelectPrefabRoot";
            cmd.category = "Edit";
            cmd.displayName = "Select Prefab Root";
            cmd.scope = ImShortcutScope::kGlobal;
            cmd.contextWindowID = 0;
            cmd.flags = kShortcutFlagNone;
            cmd.defaultChord = ImGuiMod_Shortcut | ImGuiMod_Shift | ImGuiKey_R;
            cmd.canExecute = [this]() { return canSelectPrefabRoot(); };
            cmd.execute = [this]() { executeSelectPrefabRoot(); };

            const TResult ret = IM_SHORTCUT_MGR.registerCommand(cmd);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        // Edit -> Shortcuts... (默认未绑键，可在改键窗口自定义)
        {
            ImShortcutCommand cmd;
            cmd.commandID = toCommandID(EditorCommandID::ID_CMD_EDIT_SHORTCUTS);
            cmd.commandKey = "Edit.Shortcuts";
            cmd.category = "Edit";
            cmd.displayName = "Shortcuts...";
            cmd.scope = ImShortcutScope::kGlobal;
            cmd.contextWindowID = 0;
            cmd.flags = kShortcutFlagNone;
            cmd.defaultChord = ImGuiKey_None;
            cmd.canExecute = [this]() { return mShortcutsWnd != nullptr; };
            cmd.execute = [this]()
            {
                if (mShortcutsWnd != nullptr)
                {
                    mShortcutsWnd->show();
                }
            };

            const TResult ret = IM_SHORTCUT_MGR.registerCommand(cmd);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        // Assets -> Create -> Prefab
        {
            ImShortcutCommand cmd;
            cmd.commandID = toCommandID(EditorCommandID::ID_CMD_PREFAB_CREATE);
            cmd.commandKey = "Assets.CreatePrefab";
            cmd.category = "Assets";
            cmd.displayName = "Create Prefab";
            cmd.scope = ImShortcutScope::kGlobal;
            cmd.contextWindowID = 0;
            cmd.flags = kShortcutFlagNone;
            cmd.defaultChord = ImGuiKey_None;
            cmd.canExecute = [this]() { return canCreatePrefab(); };
            cmd.execute = [this]() { executeCreatePrefab(); };

            const TResult ret = IM_SHORTCUT_MGR.registerCommand(cmd);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        // Assets -> Create -> Prefab Variant
        {
            ImShortcutCommand cmd;
            cmd.commandID = toCommandID(EditorCommandID::ID_CMD_PREFAB_CREATE_VARIANT);
            cmd.commandKey = "Assets.CreatePrefabVariant";
            cmd.category = "Assets";
            cmd.displayName = "Create Prefab Variant";
            cmd.scope = ImShortcutScope::kGlobal;
            cmd.contextWindowID = 0;
            cmd.flags = kShortcutFlagNone;
            cmd.defaultChord = ImGuiKey_None;
            cmd.canExecute = [this]() { return canCreatePrefabVariant(); };
            cmd.execute = [this]() { executeCreatePrefabVariant(); };

            const TResult ret = IM_SHORTCUT_MGR.registerCommand(cmd);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        // Assets -> Extract From Prefab
        {
            ImShortcutCommand cmd;
            cmd.commandID = toCommandID(EditorCommandID::ID_CMD_PREFAB_EXTRACT);
            cmd.commandKey = "Assets.ExtractFromPrefab";
            cmd.category = "Assets";
            cmd.displayName = "Extract From Prefab";
            cmd.scope = ImShortcutScope::kGlobal;
            cmd.contextWindowID = 0;
            cmd.flags = kShortcutFlagNone;
            cmd.defaultChord = ImGuiKey_None;
            cmd.canExecute = [this]() { return canExtractFromPrefab(); };
            cmd.execute = [this]() { executeExtractFromPrefab(); };

            const TResult ret = IM_SHORTCUT_MGR.registerCommand(cmd);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        // Help -> About
        {
            ImShortcutCommand cmd;
            cmd.commandID = toCommandID(EditorCommandID::ID_CMD_HELP_ABOUT);
            cmd.commandKey = "Help.About";
            cmd.category = "Help";
            cmd.displayName = "About";
            cmd.scope = ImShortcutScope::kGlobal;
            cmd.contextWindowID = 0;
            cmd.flags = kShortcutFlagNone;
            cmd.defaultChord = ImGuiKey_None;
            cmd.canExecute = []() { return true; };
            cmd.execute = [this]() { onMenuItemAbout(); };

            const TResult ret = IM_SHORTCUT_MGR.registerCommand(cmd);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        // Help -> User Manual
        {
            ImShortcutCommand cmd;
            cmd.commandID = toCommandID(EditorCommandID::ID_CMD_HELP_USER_MANUAL);
            cmd.commandKey = "Help.UserManual";
            cmd.category = "Help";
            cmd.displayName = "User Manual";
            cmd.scope = ImShortcutScope::kGlobal;
            cmd.contextWindowID = 0;
            cmd.flags = kShortcutFlagNone;
            cmd.defaultChord = ImGuiKey_None;
            cmd.canExecute = []() { return true; };
            cmd.execute = [this]() { onMenuItemUserManual(); };

            const TResult ret = IM_SHORTCUT_MGR.registerCommand(cmd);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        // Help -> API Document
        {
            ImShortcutCommand cmd;
            cmd.commandID = toCommandID(EditorCommandID::ID_CMD_HELP_API_DOCUMENT);
            cmd.commandKey = "Help.ApiDocument";
            cmd.category = "Help";
            cmd.displayName = "API Document";
            cmd.scope = ImShortcutScope::kGlobal;
            cmd.contextWindowID = 0;
            cmd.flags = kShortcutFlagNone;
            cmd.defaultChord = ImGuiKey_None;
            cmd.canExecute = []() { return true; };
            cmd.execute = [this]() { onMenuItemApiDocument(); };

            const TResult ret = IM_SHORTCUT_MGR.registerCommand(cmd);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void UIMainWindow::unregisterGlobalCommands()
    {
        if (ImShortcutManager::getInstancePtr() == nullptr)
        {
            return;
        }

        IM_SHORTCUT_MGR.unregisterCommand(toCommandID(EditorCommandID::ID_CMD_EDIT_UNDO), 0);
        IM_SHORTCUT_MGR.unregisterCommand(toCommandID(EditorCommandID::ID_CMD_EDIT_REDO), 0);
        IM_SHORTCUT_MGR.unregisterCommand(toCommandID(EditorCommandID::ID_CMD_SCENE_TOGGLE_ACTIVE_STATE), 0);
        IM_SHORTCUT_MGR.unregisterCommand(toCommandID(EditorCommandID::ID_CMD_FILE_SAVE), 0);
        IM_SHORTCUT_MGR.unregisterCommand(toCommandID(EditorCommandID::ID_CMD_GAME_PLAY), 0);
        IM_SHORTCUT_MGR.unregisterCommand(toCommandID(EditorCommandID::ID_CMD_GAME_STOP), 0);
        IM_SHORTCUT_MGR.unregisterCommand(toCommandID(EditorCommandID::ID_CMD_EDIT_SELECT_PREFAB_ROOT), 0);
        IM_SHORTCUT_MGR.unregisterCommand(toCommandID(EditorCommandID::ID_CMD_EDIT_SHORTCUTS), 0);
        IM_SHORTCUT_MGR.unregisterCommand(toCommandID(EditorCommandID::ID_CMD_PREFAB_CREATE), 0);
        IM_SHORTCUT_MGR.unregisterCommand(toCommandID(EditorCommandID::ID_CMD_PREFAB_CREATE_VARIANT), 0);
        IM_SHORTCUT_MGR.unregisterCommand(toCommandID(EditorCommandID::ID_CMD_PREFAB_EXTRACT), 0);
        IM_SHORTCUT_MGR.unregisterCommand(toCommandID(EditorCommandID::ID_CMD_HELP_ABOUT), 0);
        IM_SHORTCUT_MGR.unregisterCommand(toCommandID(EditorCommandID::ID_CMD_HELP_USER_MANUAL), 0);
        IM_SHORTCUT_MGR.unregisterCommand(toCommandID(EditorCommandID::ID_CMD_HELP_API_DOCUMENT), 0);
    }

    //--------------------------------------------------------------------------

    bool UIMainWindow::isRecordingShortcut() const
    {
        return (mShortcutsWnd != nullptr) && mShortcutsWnd->isRecording();
    }

    //--------------------------------------------------------------------------

    bool UIMainWindow::canSelectPrefabRoot() const
    {
        if (mInspectorWnd == nullptr)
        {
            return false;
        }

        GameObject *go = mInspectorWnd->getSelectedGameObject();
        return (go != nullptr) && (PrefabUtility::getPrefabRoot(go) != nullptr);
    }

    //--------------------------------------------------------------------------

    void UIMainWindow::executeSelectPrefabRoot()
    {
        if (mInspectorWnd == nullptr)
        {
            return;
        }

        GameObject *go = mInspectorWnd->getSelectedGameObject();
        GameObject *root = PrefabUtility::getPrefabRoot(go);
        if (root != nullptr)
        {
            EventParamGameObjectSelected param(root);
            sendEvent(kEvtGameObjectSelected, &param);
        }
        else
        {
            EDITOR_LOG_WARNING("Select Prefab Root: selection is not inside a Prefab Instance.");
        }
    }

    //--------------------------------------------------------------------------

    bool UIMainWindow::onMenuItemPreferences(uint32_t id, ImWidget *menuItem)
    {
        (void)id;
        (void)menuItem;
        if (mPreferencesWnd != nullptr)
        {
            mPreferencesWnd->show();
        }
        return true;
    }

    //--------------------------------------------------------------------------

    bool UIMainWindow::onMenuItemEnabledOpenCppProject(uint32_t id, ImWidget *menuItem)
    {
        (void)id;
        (void)menuItem;
        // 生成解决方案要重写整棵构建树的工程文件，不能和正在跑的构建撞上
        return PROJECT_MGR.isProjectOpened() && CPP_BUILD_SYS.hasCppSources()
            && !PLAY_MODE_CTRL.isBuildInFlight();
    }

    //--------------------------------------------------------------------------

    bool UIMainWindow::onMenuItemOpenCppProject(uint32_t id, ImWidget *menuItem)
    {
        (void)id;
        (void)menuItem;

        String slnPath;
        String output;
        const TResult ret = CPP_BUILD_SYS.ensureIDESolution(slnPath, output);
        if (ret == T3D_ERR_NOT_FOUND)
        {
            ImMessageBox::show(STR(TXT_ERROR),
                ESTR(TXT_OPEN_CPP_PROJECT_NO_CPP_SOURCES, "This project has no C++ game plugin sources."),
                STR(TXT_OK), ImDialog::ShowType::kEnqueueBack);
            return true;
        }

        if (ret == T3D_ERR_FILE_NOT_EXIST)
        {
            ImMessageBox::show(STR(TXT_ERROR),
                ESTR(TXT_OPEN_CPP_PROJECT_NO_SLN,
                    "No Visual Studio solution was generated. The editor toolchain must use a Visual Studio CMake generator."),
                STR(TXT_OK), ImDialog::ShowType::kEnqueueBack);
            return true;
        }

        if (T3D_FAILED(ret))
        {
            String message = ESTR(TXT_OPEN_CPP_PROJECT_FAILED, "Failed to generate the C++ solution.");
            if (!output.empty())
            {
                message += "\n";
                message += output;
            }
            ImMessageBox::show(STR(TXT_ERROR), message, STR(TXT_OK), ImDialog::ShowType::kEnqueueBack);
            return true;
        }

        if (T3D_FAILED(ExternalIDELauncher::openSolution(slnPath)))
        {
            ImMessageBox::show(STR(TXT_ERROR),
                ESTR(TXT_OPEN_CPP_PROJECT_IDE_FAILED, "Failed to launch the configured IDE."),
                STR(TXT_OK), ImDialog::ShowType::kEnqueueBack);
        }

        return true;
    }

    //--------------------------------------------------------------------------

    bool UIMainWindow::canCreatePrefab() const
    {
        if (mInspectorWnd == nullptr
            || ProjectManager::getInstancePtr() == nullptr
            || PlayModeController::getInstancePtr() == nullptr
            || EditorScene::getInstancePtr() == nullptr)
        {
            return false;
        }

        if (!PROJECT_MGR.isProjectOpened() || PLAY_MODE_CTRL.isPlaying())
        {
            return false;
        }

        GameObject *selected = mInspectorWnd->getSelectedGameObject();
        if (selected == nullptr || selected == EDITOR_SCENE.getRootGameObject())
        {
            return false;
        }

        Transform3D *xform = selected->getComponent<Transform3D>();
        if (xform != nullptr && EDITOR_SCENE.isSceneRoot(xform))
        {
            return false;
        }

        return true;
    }

    //--------------------------------------------------------------------------

    void UIMainWindow::executeCreatePrefab()
    {
        if (!canCreatePrefab())
        {
            return;
        }

        GameObject *go = mInspectorWnd->getSelectedGameObject();
        if (go == nullptr)
        {
            EDITOR_LOG_WARNING("Create Prefab: no game object selected in Hierarchy.");
            return;
        }

        const String folder = "Prefabs";
        TResult ret = PROJECT_MGR.ensureAssetFolder(folder);
        if (T3D_FAILED(ret))
        {
            EDITOR_LOG_ERROR("Create Prefab: failed to prepare folder [%s] ! ERROR [%d]", folder.c_str(), ret);
            return;
        }

        const String path = folder + Dir::getNativeSeparator() + go->getName() + ".tprefab";
        PrefabPtr prefab = PrefabUtility::createPrefab(go, path);
        if (prefab == nullptr)
        {
            EDITOR_LOG_ERROR("Create Prefab failed: %s", path.c_str());
        }
        else
        {
            EDITOR_LOG_INFO("Created Prefab: %s", path.c_str());
            PROJECT_MGR.setSceneModified(true);

            // 原物体已经变成 prefab 实例，hierarchy 要重新标识
            sendEvent(kEvtPrefabInstanceChanged, nullptr);
            refreshProjectView();
        }
    }

    //--------------------------------------------------------------------------

    void UIMainWindow::refreshProjectView()
    {
        // 先重扫资产树再通知 UI 重建，顺序不能反，否则 Project 视图拿到的还是旧树
        PROJECT_MGR.refreshAssets();
        sendEvent(kEvtRefreshAssets, nullptr);
    }

    //--------------------------------------------------------------------------

    bool UIMainWindow::canCreatePrefabVariant() const
    {
        if (mInspectorWnd == nullptr
            || ProjectManager::getInstancePtr() == nullptr
            || PlayModeController::getInstancePtr() == nullptr)
        {
            return false;
        }

        if (!PROJECT_MGR.isProjectOpened() || PLAY_MODE_CTRL.isPlaying())
        {
            return false;
        }

        GameObject *selected = mInspectorWnd->getSelectedGameObject();
        return (selected != nullptr) && (PrefabUtility::getPrefabRoot(selected) != nullptr);
    }

    //--------------------------------------------------------------------------

    void UIMainWindow::executeCreatePrefabVariant()
    {
        if (!canCreatePrefabVariant())
        {
            return;
        }

        GameObject *go = mInspectorWnd->getSelectedGameObject();
        GameObject *root = PrefabUtility::getPrefabRoot(go);
        if (root == nullptr)
        {
            EDITOR_LOG_ERROR("Create Prefab Variant requires a Prefab Instance selection.");
            return;
        }

        PrefabInstancePtr link = root->getComponent<PrefabInstance>();
        if (link == nullptr)
        {
            EDITOR_LOG_ERROR("Create Prefab Variant requires a Prefab Instance component.");
            return;
        }

        PrefabPtr base = T3D_ASSET_MGR.loadPrefab(link->getSourcePrefabUUID());
        if (base == nullptr)
        {
            EDITOR_LOG_ERROR("Base Prefab not found for Variant.");
            return;
        }

        const String folder = "Prefabs";
        TResult ret = PROJECT_MGR.ensureAssetFolder(folder);
        if (T3D_FAILED(ret))
        {
            EDITOR_LOG_ERROR("Create Prefab Variant: failed to prepare folder [%s] ! ERROR [%d]", folder.c_str(), ret);
            return;
        }

        const String path = folder + "/" + root->getName() + "_Variant.tprefab";
        PrefabPtr variant = PrefabUtility::createPrefabVariant(base.get(), path);
        if (variant == nullptr)
        {
            EDITOR_LOG_ERROR("Create Prefab Variant failed: %s", path.c_str());
        }
        else
        {
            EDITOR_LOG_INFO("Created Prefab Variant: %s", path.c_str());
            refreshProjectView();
        }
    }

    //--------------------------------------------------------------------------

    bool UIMainWindow::canExtractFromPrefab() const
    {
        if (mInspectorWnd == nullptr
            || ProjectManager::getInstancePtr() == nullptr
            || PlayModeController::getInstancePtr() == nullptr)
        {
            return false;
        }

        if (!PROJECT_MGR.isProjectOpened() || PLAY_MODE_CTRL.isPlaying())
        {
            return false;
        }

        GameObject *selected = mInspectorWnd->getSelectedGameObject();
        return (selected != nullptr) && (PrefabUtility::getPrefabRoot(selected) != nullptr);
    }

    //--------------------------------------------------------------------------

    void UIMainWindow::executeExtractFromPrefab()
    {
        if (!canExtractFromPrefab())
        {
            return;
        }

        GameObject *go = mInspectorWnd->getSelectedGameObject();
        GameObject *root = PrefabUtility::getPrefabRoot(go);
        if (root != nullptr)
        {
            PrefabInstance::unpackPrefab(root, PrefabInstance::UnpackMode::kOutermostRootOnly);
            PROJECT_MGR.setSceneModified(true);
            EDITOR_LOG_INFO("Extracted from Prefab: %s", root->getName().c_str());

            // 已经不再是 prefab 实例，hierarchy 上的标识要撤掉
            sendEvent(kEvtPrefabInstanceChanged, nullptr);
        }
        else
        {
            EDITOR_LOG_WARNING("Extract From Prefab: selection is not inside a Prefab Instance.");
        }
    }

    //--------------------------------------------------------------------------

    void UIMainWindow::onMenuItemAbout()
    {
        mShowAboutModal = true;
    }

    //--------------------------------------------------------------------------

    void UIMainWindow::onMenuItemUserManual()
    {
        const TArray<String> candidates =
        {
            "Editor/doc/UserManual.html",
            "Editor/doc/UserManual.pdf",
            "Editor/doc/README.md",
            "doc/UserManual.html",
            "doc/UserManual.pdf",
            "doc/Tiny3D-Architecture.md",
            "README.md",
        };

        const String localDoc = findExistingLocalDoc(candidates);
        if (!localDoc.empty())
        {
            if (SystemServices::getInstancePtr() != nullptr)
            {
                const TResult ret = T3D_SYSTEM_SERVICES.openFile(localDoc);
                if (T3D_SUCCEEDED(ret))
                {
                    return;
                }
                EDITOR_LOG_WARNING("Failed to open local user manual [%s] ! ERROR [%d]", localDoc.c_str(), ret);
            }
        }

        if (SystemServices::getInstancePtr() != nullptr)
        {
            const TResult ret = T3D_SYSTEM_SERVICES.openUrl(kTiny3DGitHubUrl);
            if (T3D_SUCCEEDED(ret))
            {
                return;
            }
            EDITOR_LOG_ERROR("Failed to open online user manual [%s] ! ERROR [%d]", kTiny3DGitHubUrl, ret);
        }

        ImMessageBox::show(STR(TXT_ERROR),
            ESTR(TXT_OPEN_DOC_FAILED, "Failed to open documentation."),
            STR(TXT_OK), ImDialog::ShowType::kEnqueueBack);
    }

    //--------------------------------------------------------------------------

    void UIMainWindow::onMenuItemApiDocument()
    {
        const TArray<String> candidates =
        {
            "doc/api/html/index.html",
            "Editor/doc/api/html/index.html",
            "doc/api/Tiny3D-API.chm",
            "Editor/doc/api/Tiny3D-API.chm",
        };

        const String localDoc = findExistingLocalDoc(candidates);
        if (localDoc.empty())
        {
            ImMessageBox::show(STR(TXT_INFO),
                ESTR(TXT_DOC_NOT_FOUND,
                    "Local API documentation was not found. Please run Doxygen with doc/api/Doxyfile to generate local documentation."),
                STR(TXT_OK), ImDialog::ShowType::kEnqueueBack);
            return;
        }

        if (SystemServices::getInstancePtr() == nullptr
            || T3D_FAILED(T3D_SYSTEM_SERVICES.openFile(localDoc)))
        {
            ImMessageBox::show(STR(TXT_ERROR),
                ESTR(TXT_OPEN_DOC_FAILED, "Failed to open documentation."),
                STR(TXT_OK), ImDialog::ShowType::kEnqueueBack);
        }
    }

    //--------------------------------------------------------------------------

    void UIMainWindow::drawAboutModal()
    {
        const String popupTitle = String(ESTR(TXT_ABOUT_DIALOG_TITLE, "About TinyEditor")) + "###AboutTinyEditorModal";
        if (mShowAboutModal)
        {
            ImGui::OpenPopup(popupTitle.c_str());
            mShowAboutModal = false;
        }

        ImVec2 center = ImGui::GetMainViewport()->GetCenter();
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal(popupTitle.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            const char *versionStr = (Agent::getInstancePtr() != nullptr) ? T3D_AGENT.getVersionString() : "Unknown";
            const char *versionName = (Agent::getInstancePtr() != nullptr) ? T3D_AGENT.getVersionName() : "";
            const String rendererName = getActiveRendererName();
            const String osPlatform = (DeviceInfo::getInstancePtr() != nullptr) ? T3D_DEVICE_INFO.getPlatformString() : "Unknown";
            const String osVersion = (DeviceInfo::getInstancePtr() != nullptr) ? T3D_DEVICE_INFO.getOSVersion() : "";

            ImGui::TextUnformatted("TinyEditor - Tiny3D Engine");
            ImGui::Separator();
            if (versionName != nullptr && versionName[0] != '\0')
            {
                ImGui::Text("Version  : %s (%s)", versionStr, versionName);
            }
            else
            {
                ImGui::Text("Version  : %s", versionStr);
            }
            ImGui::Text("Renderer : %s", rendererName.c_str());
            ImGui::Text("Build    : %s / %s (%s %s)", getBuildConfigName(), getTargetArchName(), __DATE__, __TIME__);
            if (!osVersion.empty())
            {
                ImGui::Text("System   : %s (%s)", osPlatform.c_str(), osVersion.c_str());
            }
            else
            {
                ImGui::Text("System   : %s", osPlatform.c_str());
            }
            ImGui::TextUnformatted("License  : MIT License (c) 2024-2026 Answer Wong");
            ImGui::Spacing();

            if (ImGui::Button(ESTR(TXT_GITHUB_REPO, "GitHub Repository")))
            {
                if (SystemServices::getInstancePtr() == nullptr
                    || T3D_FAILED(T3D_SYSTEM_SERVICES.openUrl(kTiny3DGitHubUrl)))
                {
                    EDITOR_LOG_WARNING("Failed to open GitHub URL [%s].", kTiny3DGitHubUrl);
                }
            }
            ImGui::SameLine();
            if (ImGui::Button(ESTR(TXT_COPY_INFO, "Copy System Info")))
            {
                ImGui::SetClipboardText(buildSystemInfoText().c_str());
            }
            ImGui::SameLine();
            if (ImGui::Button(ESTR(TXT_CLOSE, "Close")) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                ImGui::CloseCurrentPopup();
            }

            ImGui::EndPopup();
        }
    }

    //--------------------------------------------------------------------------

    String UIMainWindow::getActiveRendererName()
    {
        if (Agent::getInstancePtr() != nullptr)
        {
            RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
            if (renderer != nullptr && !renderer->getName().empty())
            {
                return renderer->getName();
            }
        }
        return "None";
    }

    //--------------------------------------------------------------------------

    const char *UIMainWindow::getBuildConfigName()
    {
#if defined(_DEBUG) || defined(DEBUG)
        return "Debug";
#else
        return "Release";
#endif
    }

    //--------------------------------------------------------------------------

    const char *UIMainWindow::getTargetArchName()
    {
#if defined(_M_ARM64) || defined(__aarch64__)
        return "ARM64";
#elif defined(_M_X64) || defined(__x86_64__)
        return "x64";
#elif defined(_M_IX86) || defined(__i386__)
        return "x86";
#else
        return "Unknown";
#endif
    }

    //--------------------------------------------------------------------------

    String UIMainWindow::buildSystemInfoText()
    {
        std::stringstream ss;
        ss << "TinyEditor - Tiny3D Engine\n";
        if (Agent::getInstancePtr() != nullptr)
        {
            ss << "Version  : " << T3D_AGENT.getVersionString()
               << " (" << T3D_AGENT.getVersionName() << ")\n";
        }
        ss << "Renderer : " << getActiveRendererName() << "\n";
        ss << "Build    : " << getBuildConfigName() << " / " << getTargetArchName()
           << " (" << __DATE__ << " " << __TIME__ << ")\n";
        if (DeviceInfo::getInstancePtr() != nullptr)
        {
            ss << "OS       : " << T3D_DEVICE_INFO.getPlatformString();
            const String osVer = T3D_DEVICE_INFO.getOSVersion();
            if (!osVer.empty())
            {
                ss << " (" << osVer << ")";
            }
            ss << "\n";
        }
        ss << "License  : MIT License (c) 2024-2026 Answer Wong\n";
        return ss.str();
    }

    //--------------------------------------------------------------------------

    String UIMainWindow::findExistingLocalDoc(const TArray<String> &relativeCandidates)
    {
        const char sep = Dir::getNativeSeparator();
        auto normalizeSep = [sep](const String &rel) -> String
        {
            String out = rel;
            for (char &ch : out)
            {
                if (ch == '/' || ch == '\\')
                {
                    ch = sep;
                }
            }
            return out;
        };

        // 收集从应用目录开始向上最多 6 层的基准目录（覆盖安装目录与开发环境 bin/debug 目录）
        TArray<String> baseDirs;
        String curDir = Dir::getAppPath();
        while (!curDir.empty() && (curDir.back() == '/' || curDir.back() == '\\'))
        {
            curDir.pop_back();
        }

        for (int32_t depth = 0; depth < 6 && !curDir.empty(); ++depth)
        {
            baseDirs.push_back(curDir);
            String parentDir;
            String leaf;
            Dir::parsePath(curDir, parentDir, leaf);
            if (parentDir.empty() || parentDir == curDir)
            {
                break;
            }
            curDir = parentDir;
        }

        // 按候选优先级探测，保证优先命中更权威的文档格式（如 html 优先于 chm）
        for (const String &rel : relativeCandidates)
        {
            const String normalizedRel = normalizeSep(rel);
            for (const String &baseDir : baseDirs)
            {
                const String fullPath = baseDir + sep + normalizedRel;
                if (Dir::exists(fullPath) && !Dir::isDirectory(fullPath))
                {
                    return fullPath;
                }
            }
        }

        return String();
    }

    //--------------------------------------------------------------------------

    NS_END
}
