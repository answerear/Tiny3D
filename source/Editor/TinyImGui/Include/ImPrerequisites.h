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

#include <T3DPlatformLib.h>
#include <T3DLog.h>
#include <T3DSystemLib.h>
#include <T3DUtils.h>
#include <T3DFramework.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <Tiny3D.h>


#if defined TINYIMGUI_EXPORT
    #define TINYIMGUI_API        T3D_EXPORT_API
#else
    #define TINYIMGUI_API        T3D_IMPORT_API
#endif


// #define USE_DX_IMGUI


namespace Tiny3D
{
    #define LOG_TAG_TINYIMGUI       "TinyImGui"

    #define IMGUI_LOG_ERROR(fmt, ...)   T3D_LOG_ERROR(LOG_TAG_TINYIMGUI, fmt, ##__VA_ARGS__)
    #define IMGUI_LOG_WARNING(fmt, ...) T3D_LOG_WARNING(LOG_TAG_TINYIMGUI, fmt, ##__VA_ARGS__)
    #define IMGUI_LOG_INFO(fmt, ...)    T3D_LOG_INFO(LOG_TAG_TINYIMGUI, fmt, ##__VA_ARGS__)
    #define IMGUI_LOG_DEBUG(fmt, ...)   T3D_LOG_DEBUG(LOG_TAG_TINYIMGUI, fmt, ##__VA_ARGS__)

    #define ARCHIVE_TYPE_METAFS     "MetaFileSystem"
    #define ARCHIVE_TYPE_FS         "FileSystem"
    
    class ImWidget;
    class ImWindow;
    class ImChildView;
    class ImSplitView;
    class ImDialog;
    class ImOpenFileDialog;
    class ImProgressDialog;
    class ImLayout;
    class ImMenuBar;
    class ImContextMenu;
    class ImMenuItemEnabled;
    class ImMenuItemCheck;
    class ImMenuItemNormal;
    class ImToolBar;
    class ImTabBar;
    class ImTabItem;
    class ImButton;
    class ImPushButton;
    class ImImageButton;
    class ImPushImageButton;
    class ImTreeWidget;
    class ImTreeNode;
    class ImDummyTreeNode;
    class ImTextureManager;
    class ImListItem;
    class ImListWidget;
    class ImTreeBar;
    class ImTreeBarNode;
    class ImInputText;
    class ImKeyChordUtil;
    class ImShortcutManager;
    
    /// 按钮点击回调，参数为 ImWidget*
    using ImButtonClickedCallback = TFunction<void(ImWidget*)>;
    /// 状态按钮查询回调，参数为 const ImWidget*，返回 bool
    using ImButtonQueryCallback = TFunction<bool(const ImWidget*)>;
    /// 树节点点击回调，参数为 ImTreeNode*
    using ImTreeNodeClickedCallback = TFunction<void(ImTreeNode*)>;
    /// 树节点右键点击回调，参数为 ImTreeNode*
    using ImTreeNodeRClickedCallback = TFunction<void(ImTreeNode*)>;
    /// 树节点销毁回调，参数为 ImTreeNode*
    using ImTreeNodeDestroyCallback = TFunction<void(ImTreeNode*)>;
    /// 列表项点击回调，参数为 ImListItem*
    using ImListItemClickedCallback = TFunction<void(ImListItem*)>;
    /// 树形工具栏节点点击回调，参数为 ImTreeBarNode*
    using ImTreeBarNodeClickedCallback = TFunction<void(ImTreeBarNode*)>;
}