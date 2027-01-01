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

#pragma once


#include "EditorPrerequisites.h"


namespace Tiny3D
{
    NS_BEGIN(Editor)

    class UIHierarchyWindow;
    class UIGameWindow;
    class UISceneWindow;
    class UIInspectorWindow;
    class UIProjectWindow;
    class UIConsoleWindow;
    class UIPreferencesWindow;
    class UIShortcutsWindow;
    
    class UIMainWindow
        : public ImWindow
        , public EventHandler
        , public ImMenuEventHandler
    {
    public:
        /// 当前快捷键窗口是否正处于录制按键状态
        bool isRecordingShortcut() const;

    protected:
        TResult onCreate() override;

        void onDestroy() override;

        bool onGUIBegin() override;

        void onGUI() override;

        void onGUIEnd() override;

        TResult createMenuItemData();

        TResult createFileMenuItemData(const ImMenuItemQueryCallback &queryEnableDefault, const ImMenuItemQueryCallback &queryDisableDefault);
        TResult createEditMenuItemData(const ImMenuItemQueryCallback &queryEnableDefault, const ImMenuItemQueryCallback &queryDisableDefault);
        TResult createAssetMenuItemData(const ImMenuItemQueryCallback &queryEnableDefault, const ImMenuItemQueryCallback &queryDisableDefault);
        TResult createGameObjectMenuItemData(const ImMenuItemQueryCallback &queryEnableDefault, const ImMenuItemQueryCallback &queryDisableDefault);
        TResult createComponentMenuItemData(const ImMenuItemQueryCallback &queryEnableDefault, const ImMenuItemQueryCallback &queryDisableDefault);
        TResult createWindowMenuItemData(const ImMenuItemQueryCallback &queryEnableDefault, const ImMenuItemQueryCallback &queryDisableDefault);
        TResult createHelpMenuItemData(const ImMenuItemQueryCallback &queryEnableDefault, const ImMenuItemQueryCallback &queryDisableDefault);

        TResult createContextMenuData();
        
        TResult buildMainMenu();
        TResult buildFileMenu();
        TResult buildEditMenu();
        TResult buildAssetMenu();
        TResult buildGameObjectMenu();
        TResult buildComponentMenu();
        TResult buildWindowMenu();
        TResult buildHelpMenu();

        TResult registerGlobalCommands();
        void unregisterGlobalCommands();

        bool canSelectPrefabRoot() const;
        void executeSelectPrefabRoot();

        bool canCreatePrefab() const;
        void executeCreatePrefab();

        bool canCreatePrefabVariant() const;
        void executeCreatePrefabVariant();

        bool canExtractFromPrefab() const;
        void executeExtractFromPrefab();

        void onMenuItemAbout();
        void onMenuItemUserManual();
        void onMenuItemApiDocument();

        void drawAboutModal();

        static String getActiveRendererName();
        static const char *getBuildConfigName();
        static const char *getTargetArchName();
        static String buildSystemInfoText();
        static String findExistingLocalDoc(const TArray<String> &relativeCandidates);

        bool onMenuItemPreferences(uint32_t id, ImWidget *menuItem);
        bool onMenuItemOpenCppProject(uint32_t id, ImWidget *menuItem);
        bool onMenuItemEnabledOpenCppProject(uint32_t id, ImWidget *menuItem);

        /// 资产文件被新增后重扫资产树并通知 Project 视图重建
        void refreshProjectView();

        /**
         * @brief 跟随后台 C++ 构建显示 / 关闭进度对话框
         * @remarks cmake 的输出算不出百分比，所以是不确定进度的样式，只报当前阶段。
         *          刻意不给取消按钮：中途 kill cmake 会在构建树里留下不一致的中间产物
         */
        void updateCppBuildProgress();

    protected:
        ImMenuBar   *mMenuBar {nullptr};

        UIHierarchyWindow *mHierarchyWnd {nullptr};
        UIGameWindow *mGameWnd {nullptr};
        UISceneWindow *mSceneWnd {nullptr};
        UIInspectorWindow *mInspectorWnd {nullptr};
        UIProjectWindow *mProjectWnd {nullptr};
        UIConsoleWindow *mConsoleWnd {nullptr};
        UIPreferencesWindow *mPreferencesWnd {nullptr};
        UIShortcutsWindow *mShortcutsWnd {nullptr};

        /// 后台 C++ 构建的进度对话框，首次构建时才创建
        ImProgressDialog *mCppBuildProgressDlg {nullptr};
        /// 进度对话框当前是否显示中
        bool mCppBuildProgressShown {false};
        /// 是否请求打开 Help -> About 模态对话框
        bool mShowAboutModal {false};
    };

    NS_END
}
