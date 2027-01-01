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


#include "UIDockingWindow.h"


namespace Tiny3D
{
    NS_BEGIN(Editor)

    ////////////////////////////////////////////////////////////////////////////
    /// UI 窗口结构：
    ///
    /// UIProjectWindow
    ///     |
    ///     +-- UIProjectToolBar (top)
    ///     |
    ///     +-- SplittView (bottom)
    ///             |
    ///             +-- UIAssetHierarchyView (left)
    ///             |
    ///             +-- UIAssetThumbView (right)
    ///                     |
    ///                     +-- UIVerticalLayout
    ///                             |
    ///                             +-- UIAssetPathBar (top)
    ///                             |
    ///                             +-- UIAssetDetailView (middle)
    ///                             |
    ///                             +-- UIAssetStatusBar (bottom)
    ///
    ////////////////////////////////////////////////////////////////////////////

    class UIProjectToolBar : public ImChildView
    {
    public:

    protected:
        TResult onCreate() override;

        void update() override;
        void update(const ImVec2 &size) override;

        void updateChildren();
    };
    
    class UIAssetHierarchyView
        : public ImChildView
        , public EventHandler
    {
    public:
        const ImTreeBar::TreeBarNodes &getTreeBarRoots() const { return mRoots; }

        // 重新构建资产树
        TResult rebuild();
        
    protected:
        TResult onCreate() override;

        void onDestroy() override;
        
        void onGUI() override;

        ImGuiChildFlags onGetChildFlags() override;

        TResult populateFavoritesTree(ImTreeWidget *tree, const ImTreeNode::CallbackData &callbacks, const ImTreeNodeDestroyCallback &onDestroy);

        TResult populateAssetsTree(ImTreeWidget *tree, const ImTreeNode::CallbackData &callbacks, const ImTreeNodeDestroyCallback &onDestroy);

        TResult populateAssetsTree(ImTreeWidget *tree, ImTreeNode *uiParent, AssetNode *node, const ImTreeNode::CallbackData &callbacks, const ImTreeNodeDestroyCallback &onDestroy, ImTreeNode *&uiNode);

        void treeNodeClicked(ImTreeNode *node);

        void treeNodeRClicked(ImTreeNode *node);

        void onTreeNodeDestroy(ImTreeNode *node);

        // 递归解除 UI 子树对 AssetNode 的引用，并清掉落在子树内的选中项
        void detachAssetsSubTree(ImTreeNode *node);

        /// 解析当前操作目标树节点（右键菜单开启时严格使用捕获快照并复核代次）
        ImTreeNode *resolveTargetTreeNode() const;

        /// 解析当前操作目标资产文件夹节点
        AssetNode *resolveTargetAssetNode() const;

        /// 在 parent 文件夹下生成不重名的子项名称（baseName / baseName 1 / baseName 2 ...）
        static String generateUniqueChildName(AssetNode *parent, const String &baseName);

        bool canCreateFolder() const;
        void executeCreateFolder();

        bool canCreateCppClass() const;
        void executeCreateCppClass();

        /// 查询删除选中资产是否可执行（ED-09 落地前保持禁用）
        bool canDeleteAsset() const;
        /// 执行删除选中资产（ED-09 落地前为空操作）
        void executeDeleteAsset();

        /// 查询重命名选中资产是否可执行（ED-09 落地前保持禁用）
        bool canRenameAsset() const;
        /// 执行重命名选中资产（ED-09 落地前为空操作）
        void executeRenameAsset();
        
    protected:
        ImTreeBar::TreeBarNodes mRoots {};

        ImContextMenu *mContextMenu {nullptr};
        ImTreeWidget *mTreeWidget {nullptr};
        ImTreeNode *mAssetsRoot {nullptr};

        /// 资产树代次；重建或节点销毁时递增，使过期的右键菜单目标快照自动失效
        uint64_t mTreeGeneration {0};
        ImTreeNode *mContextTargetNode {nullptr};
        uint64_t mContextTargetGeneration {0};
        bool mHasContextTarget {false};
    };

    class UIAssetPathBar
        : public ImChildView
        , public EventHandler
    {
    public:        
        ~UIAssetPathBar() override = default;

        using ImChildView::create;

        TResult create(uint32_t id, const String &name, ImWidget *parent, const ImTreeBar::TreeBarNodes &roots);

        TResult rebuild();
        
    protected:
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;

        TResult onCreate() override;

        bool onGUIBegin() override;
        bool onGUIBegin(const ImVec2 &size) override;
        void onGUIEnd() override;

        void onDestroy() override;
        
        ImGuiChildFlags onGetChildFlags() override;

        bool onClickedHierarchyNode(EventParam *param, TINSTANCE sender);
        
    protected:
        ImTreeBar   *mTreeBar {nullptr};
    };
    
    class UIAssetDetailView
        : public ImChildView
        , public EventHandler
    {
    public:
        TResult rebuild();
        
    protected:
        TResult onCreate() override;

        void onDestroy() override;
        
        bool onClickedHierarchyNode(EventParam *param, TINSTANCE sender);

        TResult populateItems(AssetNode *parent);

        TResult createListItem(AssetNode *node);

        ImListWidget *mListWidget {nullptr};
    };

    class UIAssetStatusBar : public ImChildView
    {
    protected:
        ImGuiChildFlags onGetChildFlags() override;
    };

    
    class UIAssetThumbView : public ImChildView
    {
    public:
        using ImChildView::create;
        
        TResult create(uint32_t id, const String &name, ImWidget *parent, const ImTreeBar::TreeBarNodes &roots);

        TResult rebuild();
        
    protected:
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;

        void onDestroy() override;
        
        bool onGUIBegin() override;
        bool onGUIBegin(const ImVec2 &size) override;
        void onGUIEnd() override;
        
        ImGuiChildFlags onGetChildFlags() override;

    protected:
        UIAssetPathBar *mPathBar {nullptr};
        UIAssetDetailView *mDetailView {nullptr};
        UIAssetStatusBar *mStatusBar {nullptr};
    };
    
    class UIProjectWindow : public UIDockingWindow, public EventHandler
    {
    public:
        UIProjectWindow() = default;
        ~UIProjectWindow() override = default;

    protected:
        TResult onCreate() override;

        void onDestroy() override;
        
        void onGUI() override;

        bool onApplicationWillEnterForeground(EventParam *param, TINSTANCE sender);

        bool onApplicationFocusGained(EventParam *param, TINSTANCE sender);

        /// 响应资产新增或删除，重建整个 Project 视图
        bool onRefreshAssets(EventParam *param, TINSTANCE sender);

        /// 按 ProjectManager 当前的资产树重建左侧目录树和右侧列表
        void rebuildViews();
        
    protected:
        ImSplitView *mSplitView {nullptr};

        UIAssetHierarchyView    *mHierarchyView {nullptr};
        UIAssetThumbView        *mThumbView {nullptr};
    };

    NS_END
}
