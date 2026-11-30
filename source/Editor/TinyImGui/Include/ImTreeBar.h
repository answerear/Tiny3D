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


#include "ImWidget.h"


namespace Tiny3D
{
    /**
     * \brief 路径条节点接口。ImTreeBar 只保存选中链，绘制时向派生类取名称、父节点和子节点
     */
    class ImTreeBarNode
    {
    public:
        using Children = TList<ImTreeBarNode*>;
        
        /// 默认析构
        virtual ~ImTreeBarNode() = default;

        /**
         * \brief 路径按钮上显示的名称
         * \return 名称常量引用。onGUI 同时把它用作 InvisibleButton 与弹出菜单的 ID
         */
        virtual const String &getName() const = 0;

        /**
         * \brief 父节点。setSelectedNode 用它从当前节点回溯到根
         * \return 父节点。回溯在 nullptr 处停止
         */
        virtual ImTreeBarNode *getParent() const = 0;

        /**
         * \brief 按名称取一个子节点
         * \param [in] name : 子节点名称
         * \return 由派生类决定。ImTreeBar 自身不调用
         */
        virtual ImTreeBarNode *getChild(const String &name) const = 0;

        /**
         * \brief 子节点列表
         * \return 子节点副本。空列表时 onGUI 不画 ">" 分隔按钮
         */
        virtual Children getChildren() const = 0;

        /**
         * \brief 前一个兄弟节点
         * \return 由派生类决定。ImTreeBar 自身不调用
         */
        virtual ImTreeBarNode *getPrevSibling() = 0;

        /**
         * \brief 后一个兄弟节点
         * \return 由派生类决定。ImTreeBar 自身不调用
         */
        virtual ImTreeBarNode *getNextSibling() = 0;
    };
    
    /**
     * \brief 选中路径条。按 setSelectedNode 建立的从根到当前节点的链绘制可点击名称
     */
    class TINYIMGUI_API ImTreeBar
        : public ImWidget
        , public EventHandler
    {
    public:
        using TreeBarNodes = TList<ImTreeBarNode*>;
        
        /**
         * \brief 析构。函数体为空
         */
        ~ImTreeBar() override;

        /// 返回 WidgetType::kTreeBar
        WidgetType getWidgetType() const override { return WidgetType::kTreeBar; }

        using ImWidget::create;

        /**
         * \brief 创建路径条。根节点列表传入后不保存，只保存点击回调
         * \param [in] id : 控件 ID
         * \param [in] name : 控件名称
         * \param [in] parent : 父控件，交给 ImWidget::createInternal。可以为 nullptr
         * \param [in] roots : 根节点列表。createInternal 读出后丢弃
         * \param [in] clickedNode : 点击节点回调。为空时 fireClickedNodeEvent 改发 kEvtTreeBarNodeClicked
         * \return 返回 ImWidget::createInternal 的结果。本类 createInternal 在 argc 为 2 时返回 IM_OK
         */
        TResult create(uint32_t id, const String &name, ImWidget *parent, const TreeBarNodes &roots, const ImTreeBarNodeClickedCallback &clickedNode);
        
        /**
         * \brief 更换选中节点，并重建从根到该节点的链
         * \param [in] node : 新选中节点。可以为 nullptr，此时清空选中链。与当前指针相同时不改状态
         * \remarks 链用 emplace_front 收集，顺序是根在前、node 在后。回溯依赖 getParent 返回 nullptr
         */
        void setSelectedNode(ImTreeBarNode *node);

        /// 返回当前选中节点。未选中时为 nullptr
        ImTreeBarNode *getSelectedNode() const { return mSelectedNode; }
        
    protected:
        /**
         * \brief 从可变参数取出根列表与点击回调。根列表不写入成员
         * \param [in] id : 未使用
         * \param [in] name : 未使用
         * \param [in] parent : 未使用
         * \param [in] argc : 断言必须为 2
         * \param [in,out] args : 依次为 TreeBarNodes* 与 ImTreeBarNodeClickedCallback*
         * \return 固定返回 IM_OK
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;
        
        /**
         * \brief 转调 ImWidget::onGUIBegin
         * \return 基类返回值
         */
        bool onGUIBegin() override;

        /**
         * \brief 把选中链画成名称按钮，非末级且有子节点时插入可弹出子列表的 ">" 按钮
         * \remarks 点击名称或弹出菜单中的子节点都会 fireClickedNodeEvent。选中链为空时只把光标右移一个 ItemSpacing
         */
        void onGUI() override;

        /// 转调 ImWidget::onGUIEnd
        void onGUIEnd() override;

        /**
         * \brief 通知节点被点击
         * \param [in] node : 被点击的节点。回调非空时传给回调，否则放进 kEvtTreeBarNodeClicked 发出
         */
        void fireClickedNodeEvent(ImTreeBarNode *node);
        
    protected:
        using SelectedNodes = TList<ImTreeBarNode*>;
        
        /// 根节点
        // TreeBarNodes mRoots {};
        /// 当前选中节点。未选中时为 nullptr
        ImTreeBarNode *mSelectedNode {nullptr};
        /// setSelectedNode 重建的链，根在前、选中节点在后
        SelectedNodes mSelectedNodes {};
        /// create 保存的点击回调。为空时改发 kEvtTreeBarNodeClicked
        ImTreeBarNodeClickedCallback mClickedNodeCB {nullptr};
    };
}
