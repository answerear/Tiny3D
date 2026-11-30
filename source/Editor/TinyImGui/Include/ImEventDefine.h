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


#include "ImPrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief TinyImGui 事件 ID
     */
    enum TinyImGuiEventID
    {
        /// 无效事件，值为 0
        kEvtInvalid = 0,

        /// 菜单项点击
        kEvtMenuItemClicked,
        /// 按钮点击
        kEvtButtonClicked,
        /// 树节点左键单击
        kEvtTreeNodeClicked,
        /// 树节点右键单击
        kEvtTreeNodeRClicked,
        /// 列表项左键单击
        kEvtListItemClicked,
        /// 列表项右键单击
        kEvtListItemRClicked,
        /// 树形工具栏节点点击
        kEvtTreeBarNodeClicked,

        /// 内置控件事件之后的事件 ID
        kEvtApp
    };

    /// 按钮点击事件参数，arg1 为 ImWidget*
    using EventParamButtonClicked = EventParamT1<ImWidget*>;
    /// 树节点左键单击事件参数，arg1 为 ImTreeNode*
    using EventParamTreeNodeClicked = EventParamT1<ImTreeNode*>;
    /// 树节点右键单击事件参数，arg1 为 ImTreeNode*
    using EventParamTreeNodeRClicked = EventParamT1<ImTreeNode*>;
    /// 列表项左键单击事件参数，arg1 为 ImListItem*
    using EventParamListItemClicked = EventParamT1<ImListItem*>;
    /// 列表项右键单击事件参数，arg1 为 ImListItem*
    using EventParamListItemRClicked = EventParamT1<ImListItem*>;
    /// 树形工具栏节点点击事件参数，arg1 为 ImTreeBarNode*
    using EventParamTreeBarNodeClicked = EventParamT1<ImTreeBarNode*>;
}
