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
#include "ImEventDefine.h"


namespace Tiny3D
{
    /**
     * \brief 树节点。折叠图标与标题由 TreeNodeEx 绘制，点击转成回调或树上的事件
     */
    class TINYIMGUI_API ImTreeNode : public ImWidget
    {
        friend class ImTreeWidget;
        
    public:
        /**
         * \brief 左键与右键点击回调。指针为空时 createInternal 不改写节点上的回调
         */
        struct CallbackData
        {
            /// 两个回调都保持空
            CallbackData() = default;
            
            /**
             * \brief 拷贝保存左右键回调
             * \param [in] clk : 左键回调
             * \param [in] rclk : 右键回调
             */
            CallbackData(const ImTreeNodeClickedCallback &clk, const ImTreeNodeRClickedCallback &rclk)
                : clicked(clk), rclicked(rclk)
            {}

            /**
             * \brief 移动保存左右键回调
             * \param [in] clk : 左键回调
             * \param [in] rclk : 右键回调
             */
            CallbackData(ImTreeNodeClickedCallback &&clk, ImTreeNodeRClickedCallback &&rclk)
                : clicked(std::move(clk)), rclicked(std::move(rclk))
            {}
            
            ImTreeNodeClickedCallback clicked {nullptr};
            ImTreeNodeRClickedCallback rclicked {nullptr};
        };
        
        /**
         * \brief 记录所属树。树控件自身构造时传入 nullptr
         * \param [in] tree : 所属 ImTreeWidget。可以为 nullptr，此时 getNewNodeID 返回 0
         */
        ImTreeNode(ImTreeWidget *tree);
        
        /**
         * \brief 析构。函数体为空，不卸载图标
         */
        ~ImTreeNode() override;

        /// 返回 WidgetType::kTreeNode
        WidgetType getWidgetType() const override { return WidgetType::kTreeNode; }

        /**
         * \brief 用一张外部纹理创建节点，不安装点击回调
         * \param [in] texID : 折叠图标。传给 createInternal 时路径指针为 nullptr，因此这里不能为 nullptr
         * \param [in] title : 节点标题，同时作为控件名
         * \param [in] parent : 父节点。可以为 nullptr
         * \param [in] onDestroy : 销毁回调，默认空
         * \return 返回 ImWidget::createInternal 的结果。节点 ID 来自 getNewNodeID
         */
        TResult createByTexture(ImTextureID texID, const String &title, ImTreeNode *parent, const ImTreeNodeDestroyCallback &onDestroy = nullptr);
        
        /**
         * \brief 用一张外部纹理创建节点，并安装左右键回调
         * \param [in] texID : 折叠图标。路径指针为 nullptr，因此不能为 nullptr
         * \param [in] title : 节点标题
         * \param [in] callbacks : 左右键回调。createInternal 在指针非空时拷贝
         * \param [in] parent : 父节点。可以为 nullptr
         * \param [in] onDestroy : 销毁回调，默认空
         * \return 返回 ImWidget::createInternal 的结果
         */
        TResult createByTexture(ImTextureID texID, const String &title, const CallbackData &callbacks, ImTreeNode *parent, const ImTreeNodeDestroyCallback &onDestroy = nullptr);

        /**
         * \brief 按路径加载折叠图标并创建节点，不安装点击回调
         * \param [in] imageName : 折叠图标路径，由 ImTextureManager 加载
         * \param [in] title : 节点标题
         * \param [in] parent : 父节点。可以为 nullptr
         * \param [in] onDestroy : 销毁回调，默认空
         * \return 加载失败时 createInternal 返回 T3D_ERR_FAIL，否则返回 ImWidget::createInternal 的结果
         */
        TResult createByPath(const String &imageName, const String &title, ImTreeNode *parent, const ImTreeNodeDestroyCallback &onDestroy = nullptr);
        
        /**
         * \brief 按路径加载折叠图标并创建节点，并安装左右键回调
         * \param [in] imageName : 折叠图标路径
         * \param [in] title : 节点标题
         * \param [in] callbacks : 左右键回调
         * \param [in] parent : 父节点。可以为 nullptr
         * \param [in] onDestroy : 销毁回调，默认空
         * \return 加载失败时返回 T3D_ERR_FAIL，否则返回 ImWidget::createInternal 的结果
         */
        TResult createByPath(const String &imageName, const String &title, const CallbackData &callbacks, ImTreeNode *parent, const ImTreeNodeDestroyCallback &onDestroy = nullptr);

        /**
         * \brief 用外部折叠/展开纹理创建节点，不安装点击回调
         * \param [in] collapsedTexID : 折叠图标。路径指针为 nullptr，因此不能为 nullptr
         * \param [in] openedTexID : 展开图标。为 nullptr 且没有路径时保持空，绘制时回退到折叠图标
         * \param [in] title : 节点标题
         * \param [in] parent : 父节点。可以为 nullptr
         * \param [in] onDestroy : 销毁回调，默认空
         * \return 返回 ImWidget::createInternal 的结果
         */
        TResult createByTexture(ImTextureID collapsedTexID, ImTextureID openedTexID, const String &title, ImTreeNode *parent, const ImTreeNodeDestroyCallback &onDestroy = nullptr);
        
        /**
         * \brief 用外部折叠/展开纹理创建节点，并安装左右键回调
         * \param [in] collapsedTexID : 折叠图标。不能为 nullptr
         * \param [in] openedTexID : 展开图标。可以为 nullptr
         * \param [in] title : 节点标题
         * \param [in] callbacks : 左右键回调
         * \param [in] parent : 父节点。可以为 nullptr
         * \param [in] onDestroy : 销毁回调，默认空
         * \return 返回 ImWidget::createInternal 的结果
         */
        TResult createByTexture(ImTextureID collapsedTexID, ImTextureID openedTexID, const String &title, const CallbackData &callbacks, ImTreeNode *parent, const ImTreeNodeDestroyCallback &onDestroy = nullptr);
        
        /**
         * \brief 按路径加载折叠与展开图标并创建节点，不安装点击回调
         * \param [in] collapsedImage : 折叠图标路径
         * \param [in] openedImage : 展开图标路径
         * \param [in] title : 节点标题
         * \param [in] parent : 父节点。可以为 nullptr
         * \param [in] onDestroy : 销毁回调，默认空
         * \return 任一图标加载失败时返回 T3D_ERR_FAIL
         */
        TResult createByPath(const String &collapsedImage, const String &openedImage, const String &title, ImTreeNode *parent, const ImTreeNodeDestroyCallback &onDestroy = nullptr);
        
        /**
         * \brief 按路径加载折叠与展开图标并创建节点，并安装左右键回调
         * \param [in] collapsedImage : 折叠图标路径
         * \param [in] openedImage : 展开图标路径
         * \param [in] title : 节点标题
         * \param [in] callbacks : 左右键回调
         * \param [in] parent : 父节点。可以为 nullptr
         * \param [in] onDestroy : 销毁回调，默认空
         * \return 任一图标加载失败时返回 T3D_ERR_FAIL
         */
        TResult createByPath(const String &collapsedImage, const String &openedImage, const String &title, const CallbackData &callbacks, ImTreeNode *parent, const ImTreeNodeDestroyCallback &onDestroy = nullptr);

        /**
         * \brief 把节点加为子控件
         * \param [in] node : 子节点，交给 addChild。本函数不判空
         * \return addChild 成功返回 IM_OK，否则返回 IM_ERR_FAIL
         */
        TResult addNode(ImTreeNode *node);

        /// 返回构造时保存的树指针。ImTreeWidget 自身为 nullptr
        ImTreeWidget *getTreeWidget() const { return mTreeWidget; }

        /**
         * \brief 标记为折叠，下一帧 onGUIBegin 用 SetNextItemOpen(false) 同步
         * \param [in] recursively : 为 true 时对每个子控件断言类型为 kTreeNode 后再向下折叠
         * \return 固定返回 IM_OK
         */
        TResult collapse(bool recursively);

        /**
         * \brief 标记为展开，下一帧 onGUIBegin 用 SetNextItemOpen(true) 同步
         * \param [in] recursively : 为 true 时对每个子控件断言类型为 kTreeNode 后再向下展开
         * \return 固定返回 IM_OK
         */
        TResult expand(bool recursively);

        /// 返回 mIsExpanded。onGUIBegin 会用 TreeNodeEx 的结果覆盖它
        bool isExpanded() const { return mIsExpanded; }

        /**
         * \brief 启用自定义标题颜色
         * \param [in] color : drawIconAndText 在 mUseTextColor 为 true 时传给 TextColored
         */
        void setTextColor(const ImVec4 &color) { mTextColor = color; mUseTextColor = true; }

        /// 关闭自定义标题颜色。不改写已保存的 mTextColor
        void clearTextColor() { mUseTextColor = false; }

        /**
         * \brief 保存用户指针，不接管其生命周期
         * \param [in] data : 用户数据。可以为 nullptr
         */
        void setUserData(void *data) { mUserData = data; }

        /// 返回 setUserData 保存的指针。未设置时为 nullptr
        void *getUserData() const { return mUserData; }
        
    protected:
        /**
         * \brief 解析图标、点击回调与销毁回调。断言 argc 为 6
         * \param [in] id : 未使用
         * \param [in] name : 未使用
         * \param [in] parent : 未使用
         * \param [in] argc : 必须为 6
         * \param [in,out] args : 依次为折叠纹理、折叠路径、展开纹理、展开路径、CallbackData*、销毁回调指针
         * \return 图标加载失败返回 T3D_ERR_FAIL，否则返回 IM_OK
         * \remarks 折叠纹理为 nullptr 时按路径 loadTexture，失败写日志并返回。展开纹理为 nullptr 且路径指针非空时同样加载。
         *          内部加载成功会把 mIsInternalLoaded 置 true。展开图标加载失败时，折叠图标可能已经加载。
         *          点击回调指针非空才拷贝；销毁回调指针非空才拷贝
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;
        
        /**
         * \brief 绘制 TreeNodeEx。折叠时在本函数内补画图标和标题并弹出控件 ID
         * \param [in] size : 写入 mTreeWidgetSize，不参与 TreeNodeEx 的尺寸
         * \return TreeNodeEx 的返回值，并写回 mIsExpanded
         * \remarks 标志含 SpanFullWidth 与 OpenOnArrow；无子节点时再加 Leaf。
         *          树上的选中名等于本节点唯一名时加 Selected。mIsUpdateExpanding 为 true 时 SetNextItemOpen 后清掉该标志。
         *          已选中且根窗口及子窗口都未聚焦时，临时把 Header 换成 selectionUnfocused。
         *          左键点击项，或右键在项上释放，都会发对应事件
         */
        bool onGUIBegin(const ImVec2 &size) override;

        /**
         * \brief 展开状态下处理选中，并绘制展开图标与标题
         * \remarks 左键点击或右键在项上释放时，若 mTreeWidget 非空则 setSelection(this)
         */
        void onGUI() override;

        /// TreePop，并弹出 onGUIBegin 压入的控件 ID
        void onGUIEnd() override;

        /**
         * \brief 若本节点是树的当前选中项则清除选中；内部加载的图标在非空时卸载
         * \remarks mIsInternalLoaded 为 true 时，mIconID 与 mOpenedIconID 只要非空都会 unloadTexture，不区分哪一张是外部传入的。
         *          销毁回调非空时最后调用，参数是 this
         */
        void onDestroy() override;

        /**
         * \brief 用 UUID 的高低位拼 ImGui 项 ID
         * \return "##" 后直接连接 high 与 low，中间无分隔符
         */
        String getUniqueName() const;

        /**
         * \brief 向所属树申请一个新节点 ID
         * \return mTreeWidget 非空时返回其 generateNodeID，否则返回 0
         */
        uint32_t getNewNodeID() const;

        /**
         * \brief 在当前项右侧画图标和标题
         * \param [in] opened : 为 true 且有子节点且展开图标非空时用展开图标，否则用折叠图标
         * \remarks 使用自定义颜色时走 TextColored，否则走 Text。不检查折叠图标是否为空
         */
        void drawIconAndText(bool opened);

        /**
         * \brief 发左键点击。已安装回调则调用回调，否则在树非空时让树发送 kEvtTreeNodeClicked
         */
        void fireClickedEvent();

        /**
         * \brief 发右键点击。已安装回调则调用回调，否则在树非空时让树发送 kEvtTreeNodeRClicked
         */
        void fireRClickedEvent();

    private:
        /**
         * \brief 转调 ImWidget::addWidget
         * \param [in] parentName : 父控件名称
         * \param [in] widget : 要加入的控件
         * \return 基类返回值
         */
        bool addWidget(const String &parentName, ImWidget *widget) override;

        /**
         * \brief 转调 ImWidget::addWidget
         * \param [in] parentUUID : 父控件 UUID
         * \param [in] widget : 要加入的控件
         * \return 基类返回值
         */
        bool addWidget(const UUID &parentUUID, ImWidget *widget) override;

        /**
         * \brief 转调 ImWidget::addWidget
         * \param [in] parentID : 父控件 ID
         * \param [in] widget : 要加入的控件
         * \return 基类返回值
         */
        bool addWidget(uint32_t parentID, ImWidget *widget) override;
        
        /**
         * \brief 转调 ImWidget::addChild
         * \param [in] widget : 子控件
         * \return 基类返回值
         */
        bool addChild(ImWidget *widget) override;

        /**
         * \brief 转调 ImWidget::insertAfterChild
         * \param [in] prevName : 前一个兄弟的名称
         * \param [in] widget : 要插入的控件
         * \return 基类返回值
         */
        bool insertAfterChild(const String &prevName, ImWidget *widget) override;

        /**
         * \brief 转调 ImWidget::insertAfterChild
         * \param [in] prevUUID : 前一个兄弟的 UUID
         * \param [in] widget : 要插入的控件
         * \return 基类返回值
         */
        bool insertAfterChild(const UUID &prevUUID, ImWidget *widget) override;

        /**
         * \brief 转调 ImWidget::insertAfterChild
         * \param [in] prevWidget : 前一个兄弟，原样传给基类
         * \param [in] widget : 要插入的控件
         * \return 基类返回值
         */
        bool insertAfterChild(ImWidget *prevWidget, ImWidget *widget) override;

        /**
         * \brief 转调 ImWidget::insertAfterChild
         * \param [in] prevID : 前一个兄弟的 ID
         * \param [in] widget : 要插入的控件
         * \return 基类返回值
         */
        bool insertAfterChild(uint32_t prevID, ImWidget *widget) override;

    protected:
        /// 所属树。ImTreeWidget 构造时传入 nullptr
        ImTreeWidget *mTreeWidget {nullptr};
        /// 折叠图标。内部加载失败前可能仍为 nullptr
        ImTextureID mIconID {nullptr};
        /// 展开图标。为空时 drawIconAndText 回退到折叠图标
        ImTextureID mOpenedIconID {nullptr};
        /// setUserData 保存的指针，本类不释放
        void *mUserData {nullptr};
        /// setTextColor 保存的标题颜色
        ImVec4 mTextColor {};
        /// 为 true 时标题走 TextColored
        bool mUseTextColor {false};
        /// 最近一次 onGUIBegin 收到的 size
        ImVec2 mTreeWidgetSize {};
        /// 左键回调。为空时改由树发 kEvtTreeNodeClicked
        ImTreeNodeClickedCallback mClickedCallback {nullptr};
        /// 右键回调。为空时改由树发 kEvtTreeNodeRClicked
        ImTreeNodeRClickedCallback mRClickedCallback {nullptr};
        /// 销毁回调。onDestroy 末尾在非空时调用
        ImTreeNodeDestroyCallback mDestroyCallback {nullptr};
        /// 为 true 时 onDestroy 卸载两个非空图标
        bool mIsInternalLoaded {false};
        /// 展开标记。collapse、expand 与 TreeNodeEx 的结果都会写它
        bool mIsExpanded {false};
        /// 为 true 时下一次 onGUIBegin 调用 SetNextItemOpen
        bool mIsUpdateExpanding {false};
    };

    /**
     * \brief 树控件。自身不画 TreeNodeEx，只压 ID 后让子节点按内容区尺寸更新
     */
    class TINYIMGUI_API ImTreeWidget
        : public ImTreeNode
        , public EventHandler
    {
        friend class ImTreeNode;
        
    public:
        /**
         * \brief 以空树指针构造基类，因此本控件的 getTreeWidget 为 nullptr
         */
        ImTreeWidget();
        
        /**
         * \brief 析构。函数体为空
         */
        ~ImTreeWidget() override;

        /// 返回 WidgetType::kTreeWidget
        WidgetType getWidgetType() const override { return WidgetType::kTreeWidget; }

        /**
         * \brief 创建树控件。可变参数个数为 0
         * \param [in] id : 控件 ID，createInternal 把它记为节点 ID 计数起点
         * \param [in] name : 控件名称
         * \param [in] parent : 父控件，默认 nullptr
         * \return 返回 ImWidget::createInternal 的结果
         */
        TResult create(uint32_t id, const String &name, ImWidget *parent = nullptr) override;

        /**
         * \brief 可见且 onGUIBegin 成功时，用当前内容区尺寸更新全部子控件
         * \remarks 进入子控件前把光标位置记到 mContentPos。子控件调用 update(region)
         */
        void update() override;

        /// 返回当前选中节点。未选中时为 nullptr
        ImTreeNode *getSelection() const { return mSelection; }

        /**
         * \brief 设置选中节点，并同步选中项的唯一名
         * \param [in] selection : 选中节点。为 nullptr 时清空选中名
         */
        void setSelection(ImTreeNode *selection)
        {
            mSelection = selection;
            if (selection != nullptr)
            {
                getSelectedNode() = selection->getUniqueName();
            }
            else
            {
                getSelectedNode().clear();
            }
        }

        /// 清除选中，等价于 setSelection(nullptr)
        void clearSelection() { setSelection(nullptr); }
        
    protected:
        /**
         * \brief 把节点 ID 计数设为 id
         * \param [in] id : 写入 mNodeID，随后 generateNodeID 从该值开始递增
         * \param [in] name : 未使用
         * \param [in] parent : 未使用
         * \param [in] argc : 未使用
         * \param [in,out] args : 未读取
         * \return 固定返回 IM_OK
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;
        
        /**
         * \brief 压入控件 ID。不调用 ImTreeNode::onGUIBegin
         * \return 固定返回 true
         */
        bool onGUIBegin() override;

        /**
         * \brief 忽略 size，转调无尺寸的 onGUIBegin
         * \param [in] size : 未使用
         * \return 固定返回 true
         */
        bool onGUIBegin(const ImVec2 &size) override;

        /// 不绘制额外内容
        void onGUI() override;

        /// 弹出 onGUIBegin 压入的控件 ID
        void onGUIEnd() override;

        /// 返回选中项唯一名字符串，供节点比较与 setSelection 改写
        String &getSelectedNode() { return mSelectedNode; }

        /// 返回 update 开始时记录的光标位置。尚未 update 时为零向量
        const ImVec2 &getContentPos() const { return mContentPos; }

        /**
         * \brief 分配下一个节点 ID
         * \return 返回当前 mNodeID，然后自增
         */
        uint32_t generateNodeID() { return mNodeID++; }

        /**
         * \brief 把点击事件交给 sendEvent
         * \param [in] evt : 事件号。节点左键为 kEvtTreeNodeClicked，右键为 kEvtTreeNodeRClicked
         * \param [in] param : 事件参数。本函数不判空
         */
        void sendClickedEvent(uint32_t evt, EventParamTreeNodeClicked *param);
        
    protected:
        uint32_t mNodeID {0};
        String  mSelectedNode {};
        ImVec2  mContentPos {};
        ImTreeNode *mSelection {nullptr};
    };

    /**
     * \brief 叶子占位节点。只画一个 Leaf TreeNodeEx，不画图标和标题
     */
    class TINYIMGUI_API ImDummyTreeNode : public ImTreeNode
    {
    public:
        /**
         * \brief 把所属树传给 ImTreeNode
         * \param [in] tree : 所属树。可以为 nullptr，此时 create 使用的节点 ID 为 0
         */
        ImDummyTreeNode(ImTreeWidget *tree);

        /**
         * \brief 析构。函数体为空
         */
        ~ImDummyTreeNode() override;

        /**
         * \brief 以固定名称 "##DUMMY_TREE_NODE" 创建占位节点
         * \param [in] parent : 父节点，默认 nullptr
         * \return 返回 ImWidget::create 的结果。ID 来自 getNewNodeID
         */
        TResult create(ImTreeNode *parent = nullptr);

    protected:
        /**
         * \brief 转调 ImWidget::createInternal，不走 ImTreeNode 的图标解析
         * \param [in] id : 控件 ID
         * \param [in] name : 控件名称
         * \param [in] parent : 父控件
         * \param [in] argc : 可变参数个数
         * \param [in,out] args : 原样传给基类
         * \return 基类返回值。ImWidget 的该重载返回 IM_OK
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;
        
        /**
         * \brief 以 Leaf 标志画 TreeNodeEx。返回 false 时弹出控件 ID
         * \return TreeNodeEx 的返回值
         */
        bool onGUIBegin() override;

        /**
         * \brief 忽略 size，转调无尺寸的 onGUIBegin
         * \param [in] size : 未使用
         * \return onGUIBegin 的返回值
         */
        bool onGUIBegin(const ImVec2 &size) override;

        /// 不绘制图标或标题
        void onGUI() override;

        /// TreePop，并弹出 onGUIBegin 压入的控件 ID
        void onGUIEnd() override;
    };
}
