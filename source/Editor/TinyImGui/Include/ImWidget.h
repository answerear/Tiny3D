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


#define IM_USE_GENERAL_MUTLTI_TREE


namespace Tiny3D
{
    /// ImWidget 指针列表，用作子节点容器
    using Children = TList<class ImWidget*>;

    /**
     * \brief ImWidget 的类型标识，由 getWidgetType 返回
     */
    enum class WidgetType : uint32_t
    {
        /// 无类型，值为 0
        kNone = 0,
        kWindow,
        kChildView,
        kDialog,
        kMenuBar,
        kMenuItem,
        kMenu,
        kContextMenu,
        kToolBar,
        kTabBar,
        kTabItem,
        kDockingWindow,
        kDockBar,
        kDockItem,
        kSplitView,
        kHorizontalLayout,
        kVerticalLayout,
        kButton,
        kPushButton,
        kImageButton,
        kPushImageButton,
        kTreeNode,
        kTreeWidget,
        kListItem,
        kListWidget,
        kTreeBar,
        kInputText,

        /// 内置类型上界，位于最后一个具名类型之后
        kMaxBuiltinWidget,
    };

    /// 层级遍历回调，参数为当前控件与深度
    using TraverseHierarchyCallback = TFunction<void(ImWidget *, int32_t)>;

#if !defined (IM_USE_GENERAL_MUTLTI_TREE)
    /**
     * \brief 编辑器控件节点，用子列表维护层级，并在 update 中驱动 GUI
     */
    class TINYIMGUI_API ImWidget : public Noncopyable
    {
    public:
        /**
         * \brief 执行延迟移除，并对待销毁列表调用 onDestroy
         * \note 父节点非空时以默认参数调用 removeChild。本分支不 delete 对象
         */
        static void GC();

        /**
         * \brief 标记进入更新，使随后的子节点移除改为入队
         */
        static void beginUpdate();

        /**
         * \brief 结束更新：清除更新标记，轮询 ImDialog 并调用 GC
         */
        static void endUpdate();

        /**
         * \brief 析构，函数体为空，不释放子节点
         */
        ~ImWidget() override;

        /**
         * \brief 返回本控件的 WidgetType
         * \return 派生类给出的类型标识
         */
        virtual WidgetType getWidgetType() const = 0;

        /// 返回 mName
        const String &getName() const { return mName; }

        /// 将 mName 设为 name
        void setName(const String &name) { mName = name; }

        /// 返回用户设置的 mID
        uint32_t getID() const { return mID; }

        /// 返回 mUUID
        const UUID &getUUID() const { return mUUID; }

        /// 返回 mVisible
        bool isVisible() const { return mVisible; }

        /**
         * \brief 可见性变化时写入 mVisible，并调用 onVisible 或 onInvisible
         * \param [in] visible : 新的可见性
         * \note 与当前值相同时直接返回，不调用回调
         */
        void setVisible(bool visible);

        /// 返回 mEnable
        bool isEnable() const { return mEnable; }

        /**
         * \brief 可用性变化时写入 mEnable，并调用 onEnable 或 onDisable
         * \param [in] enable : 新的可用性
         * \note 与当前值相同时直接返回，不调用回调
         */
        void setEnable(bool enable);

        /**
         * \brief 以无额外变参调用 createInternal
         * \param [in] id : 写入 mID 的用户 ID
         * \param [in] name : 写入 mName 的名称
         * \param [in] parent : 父控件；不为 nullptr 时调用其 addChild(this)，返回值被忽略
         * \return createInternal 的结果。基类变参重载与 onCreate 成功时为 IM_OK
         */
        virtual TResult create(uint32_t id, const String &name, ImWidget *parent);

        /**
         * \brief 递归把子树和自身加入待销毁列表
         * \return IM_OK
         * \note 不在此处释放对象，由 GC 稍后调用 onDestroy
         */
        TResult destroy();

        /**
         * \brief 在本节点及子树中按名称查找父节点，并把 widget 加为其直接子节点
         * \param [in] parentName : 与 getName() 全字匹配，不按 / 拆分
         * \param [in] widget : 要加入的控件
         * \return 找到父节点时返回 addChild 的结果；未找到返回 T3D_ERR_NOT_FOUND
         */
        virtual TResult addWidget(const String &parentName, ImWidget *widget);

        /**
         * \brief 在本节点及子树中按 UUID 查找父节点，并把 widget 加为其直接子节点
         * \param [in] parentUUID : 与 getUUID() 比较
         * \param [in] widget : 要加入的控件
         * \return 找到父节点时返回 addChild 的结果；未找到返回 T3D_ERR_NOT_FOUND
         */
        virtual TResult addWidget(const UUID &parentUUID, ImWidget *widget);

        /**
         * \brief 在本节点及子树中按用户 ID 查找父节点，并把 widget 加为其直接子节点
         * \param [in] parentID : 与 getID() 比较
         * \param [in] widget : 要加入的控件
         * \return 本节点 ID 匹配时返回 addChild 的结果。否则从第一个子节点起递归，子调用一旦返回 IM_OK 就停止。没有子节点且本节点不匹配时返回 IM_OK
         */
        virtual TResult addWidget(uint32_t parentID, ImWidget *widget);

        /**
         * \brief 在直接子节点中查找 widget 并 removeChild
         * \param [in] widget : 要移除的控件
         * \param [in] destroy : 传给 removeChild。为 true 时摘除后 destroy
         * \return 命中时返回 removeChild 的结果。未命中时保持初始 IM_OK，因此不会进入后面的子树递归
         */
        TResult removeWidget(ImWidget *widget, bool destroy = true);

        /**
         * \brief 在子树中按完整名称查找并调用 removeChild
         * \param [in] name : 与 getName() 全字比较，不按 / 拆分
         * \param [in] destroy : 传给 removeChild
         * \return 恒为 nullptr。removeChild 返回非空指针时 T3D_SUCCEEDED 不成立，该指针不会作为返回值
         * \note 名称命中时仍会执行 removeChild
         */
        ImWidget *removeWidget(const String &name, bool destroy = true);

        /**
         * \brief 在子树中按 UUID 查找并调用 removeChild
         * \param [in] uuid : 与 getUUID() 比较
         * \param [in] destroy : 传给 removeChild
         * \return 恒为 nullptr。removeChild 返回非空指针时 T3D_SUCCEEDED 不成立
         * \note UUID 命中时仍会执行 removeChild
         */
        ImWidget *removeWidget(const UUID &uuid, bool destroy = true);

        /**
         * \brief 在子树中按用户 ID 查找并调用 removeChild
         * \param [in] id : 与 getID() 比较
         * \param [in] destroy : 传给 removeChild
         * \return 恒为 nullptr。removeChild 返回非空指针时 T3D_SUCCEEDED 不成立
         * \note ID 命中时仍会执行 removeChild
         */
        ImWidget *removeWidget(uint32_t id, bool destroy = true);

        /**
         * \brief 按 / 拆分 name 后调用 getWidgetRecursively
         * \param [in] name : 用 / 分隔的名称路径
         * \return getWidgetRecursively 的结果；找不到时为 nullptr
         */
        ImWidget *getWidget(const String &name) const;

        /**
         * \brief 在直接子节点中查找 UUID 相同的控件
         * \param [in] uuid : 目标 UUID
         * \return 直接子节点 UUID 匹配时返回该子节点
         * \note 子节点不匹配时，循环对仍为 nullptr 的局部变量调用 getWidget
         */
        ImWidget *getWidget(const UUID &uuid) const;

        /**
         * \brief 在直接子节点中查找用户 ID 相同的控件
         * \param [in] id : 目标用户 ID
         * \return 直接子节点 ID 匹配时返回该子节点
         * \note 子节点不匹配时，循环对仍为 nullptr 的局部变量调用 getWidget
         */
        ImWidget *getWidget(uint32_t id) const;

        /// 返回 mParent，没有父节点时为 nullptr
        ImWidget *getParent() const { return mParent; }

        /**
         * \brief 把 widget 追加为直接子节点，写入父指针并调用 onChildAdded
         * \param [in] widget : 要添加的控件
         * \return widget 为 nullptr 时返回 IM_ERR_INVALID_PARAM；已有父节点时返回 IM_ERR_INVALID_PARENT；否则返回 IM_OK
         * \note 已有父节点时会打错误日志。mSelfItr 被设为 mChildren.end()-- 的结果
         */
        virtual TResult addChild(ImWidget *widget);

        /**
         * \brief 把 widget 插到指定名称的直接子节点之后，并调用 onChildAdded
         * \param [in] prevName : 参照子节点名称；空字符串时插到子列表最前
         * \param [in] widget : 要插入的控件
         * \return widget 为 nullptr 时返回 IM_ERR_INVALID_PARAM；已有父节点时返回 IM_ERR_INVALID_PARENT；否则返回 IM_OK
         * \note 不写入 widget 的父指针。参照名称不存在时不会插入，返回值仍为 IM_OK
         */
        virtual TResult insertAfterChild(const String &prevName, ImWidget *widget);

        /**
         * \brief 把 widget 插到指定 UUID 的直接子节点之后，并调用 onChildAdded
         * \param [in] prevUUID : 参照子节点 UUID；等于 UUID::INVALID 时插到子列表最前
         * \param [in] widget : 要插入的控件
         * \return widget 为 nullptr 时返回 IM_ERR_INVALID_PARAM；已有父节点时返回 IM_ERR_INVALID_PARENT；否则返回 IM_OK
         * \note 不写入 widget 的父指针。参照 UUID 不存在时不会插入，返回值仍为 IM_OK
         */
        virtual TResult insertAfterChild(const UUID &prevUUID, ImWidget *widget);

        /**
         * \brief 把 widget 插到 prevWidget 之后，并调用 onChildAdded
         * \param [in] prevWidget : 参照子节点；为 nullptr 时插到子列表最前
         * \param [in] widget : 要插入的控件
         * \return widget 为 nullptr 时返回 IM_ERR_INVALID_PARAM；已有父节点时返回 IM_ERR_INVALID_PARENT；否则返回 IM_OK
         * \note 不写入 widget 的父指针。prevWidget 不是直接子节点时不会插入，返回值仍为 IM_OK
         */
        virtual TResult insertAfterChild(ImWidget *prevWidget, ImWidget *widget);

        /**
         * \brief 把 widget 插到指定用户 ID 的直接子节点之后，并调用 onChildAdded
         * \param [in] prevID : 参照子节点用户 ID；等于 T3D_INVALID_ID 时插到子列表最前
         * \param [in] widget : 要插入的控件
         * \return widget 为 nullptr 时返回 IM_ERR_INVALID_PARAM；已有父节点时返回 IM_ERR_INVALID_PARENT；否则返回 IM_OK
         * \note 不写入 widget 的父指针。参照 ID 不存在时不会插入，返回值仍为 IM_OK
         */
        virtual TResult insertAfterChild(uint32_t prevID, ImWidget *widget);

        /**
         * \brief 从直接子节点中移除 widget
         * \param [in] widget : 要移除的控件
         * \param [in] destroy : 为 true 时在摘除后调用其 destroy
         * \return widget 为 nullptr 时返回 IM_ERR_INVALID_PARAM；否则返回 IM_OK，包括未找到
         * \note msInUpdate 为 true 时只记入 msWaitingRemoveWidgets，由 GC 再摘除
         */
        TResult removeChild(ImWidget *widget, bool destroy = true);

        /**
         * \brief 将直接子节点 widget 改挂到 newParent 下（安全处理帧更新期间的延迟摘除）
         */
        bool reparentChild(ImWidget *widget, ImWidget *newParent);

        /**
         * \brief 按名称移除一个直接子节点，不递归
         * \param [in] name : 与 getName() 比较
         * \param [in] destroy : 为 true 时摘除后 destroy
         * \return 找到返回该指针；未找到返回 nullptr
         * \note 更新过程中只入队。返回的指针此时仍然有效
         */
        ImWidget *removeChild(const String &name, bool destroy = true);

        /**
         * \brief 按 UUID 移除一个直接子节点，不递归
         * \param [in] uuid : 与 getUUID() 比较
         * \param [in] destroy : 为 true 时摘除后 destroy
         * \return 找到返回该指针；未找到返回 nullptr
         * \note 更新过程中只入队。返回的指针此时仍然有效
         */
        ImWidget *removeChild(const UUID &uuid, bool destroy = true);

        /**
         * \brief 按用户 ID 移除一个直接子节点，不递归
         * \param [in] id : 与 getID() 比较
         * \param [in] destroy : 为 true 时摘除后 destroy
         * \return 找到返回该指针；未找到返回 nullptr
         * \note 更新过程中只入队。返回的指针此时仍然有效
         */
        ImWidget *removeChild(uint32_t id, bool destroy = true);

        /**
         * \brief 对每个直接子节点调用 destroy，把子树加入待销毁列表
         * \return IM_OK
         * \note 不在此处清空 mChildren，也不调用 onChildRemoved
         */
        TResult removeAllChildren();
        
        /**
         * \brief 在直接子节点中按名称查找
         * \param [in] name : 与 getName() 比较
         * \return 找到返回该指针，否则返回 nullptr
         */
        ImWidget *getChild(const String &name) const;

        /**
         * \brief 在直接子节点中按 UUID 查找
         * \param [in] uuid : 与 getUUID() 比较
         * \return 找到返回该指针，否则返回 nullptr
         */
        ImWidget *getChild(const UUID &uuid) const;

        /**
         * \brief 在直接子节点中按用户 ID 查找
         * \param [in] id : 与 getID() 比较
         * \return 找到返回该指针，否则返回 nullptr
         */
        ImWidget *getChild(uint32_t id) const;

        /**
         * \brief 返回同一父节点下的前一个兄弟
         * \return 没有父节点，或 mSelfItr 已是子列表起点时返回 nullptr；否则返回前一个兄弟
         */
        ImWidget *getPrevSibling() const;

        /**
         * \brief 返回同一父节点下的后一个兄弟
         * \return 没有父节点，或下一个位置是子列表末尾时返回 nullptr；否则返回后一个兄弟
         */
        ImWidget *getNextSibling() const;

        /// 返回直接子节点列表 mChildren
        const Children &getChildren() const { return mChildren; }

        /// 返回 mSize
        const ImVec2 &getSize() const { return mSize; }

        /// 将 mSize 设为宽 w、高 h
        void setSize(float w, float h) { mSize.x = w; mSize.y = h;}

        /// 将 mSize 设为 size
        void setSize(const ImVec2 &size) { mSize = size; }

        /**
         * \brief 可见且 onGUIBegin 返回 true 时绘制自身并更新子节点，然后 onGUIEnd
         * \note 仅父节点为空时按调试条件打印层级，并把 mFrameCount 加一。mDebugFrame 为 0xFFFFFFFF 时每帧打印，否则仅当它等于 mFrameCount 时打印
         */
        virtual void update();

        /**
         * \brief 用给定尺寸走 onGUIBegin(size)，可见时绘制自身并让子节点 update(size)
         * \param [in] size : 传给 onGUIBegin 与子节点 update 的尺寸。基类 onGUIBegin(size) 忽略该值
         * \note 父节点为空且调试条件满足时打印层级，但不增加 mFrameCount
         */
        virtual void update(const ImVec2 &size);

        /// 返回 getSize()，即 mSize
        virtual const ImVec2 &onGetSize() const { return getSize(); }

        /**
         * \brief 返回 mVisible 的地址
         * \return 指向 mVisible 的指针，不为 nullptr
         */
        virtual bool *onGetVisible();

        /**
         * \brief 记录根节点 update 是否打印层级，以及要匹配的帧号
         * \param [in] enable : 为 true 时允许打印
         * \param [in] frame : 与 mFrameCount 比较的帧号。0xFFFFFFFF（uint32_t 的 -1）表示每帧打印
         */
        void setDebugHierarchy(bool enable, uint32_t frame = 0);

        /**
         * \brief 前序遍历：先回调自身，再以 depth+1 递归子节点
         * \param [in] callback : 回调，参数为当前控件和深度；为 nullptr 时直接返回
         * \param [in] depth : 传给当前节点回调的深度
         */
        void traverseHierarchyPreOrder(const TraverseHierarchyCallback &callback, int32_t depth = 0);

        /**
         * \brief 后序遍历：先递归子节点，再回调自身
         * \param [in] callback : 回调；为 nullptr 时直接返回
         * \param [in] depth : 传给当前节点回调的深度
         * \note 递归调用未传入 depth+1，子节点使用默认深度 0
         */
        void traverseHierarchyPostOrder(const TraverseHierarchyCallback &callback, int32_t depth = 0);
        
    protected:
        /// 默认构造，供派生类使用
        ImWidget() = default;

        /**
         * \brief 写入 ID、名称并生成 UUID，挂到 parent 上，再调用变参重载与 onCreate
         * \param [in] id : 用户 ID，失败时改回 0
         * \param [in] name : 名称，失败时清空
         * \param [in] parent : 不为 nullptr 时调用 addChild(this)，不检查其返回值
         * \param [in] argc : 传给变参重载的额外参数个数
         * \return 变参 createInternal 或 onCreate 的结果。失败时把 UUID 置为 INVALID，并对 mParent 调用 removeChild(this, false)
         * \note 失败清理不判断 mParent 是否为空
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, ...);

        /**
         * \brief 创建钩子，基类忽略额外参数
         * \param [in] id : 未使用
         * \param [in] name : 未使用
         * \param [in] parent : 未使用
         * \param [in] argc : 未使用
         * \param [in] args : 未使用
         * \return IM_OK
         */
        virtual TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args);

        /**
         * \brief 创建完成钩子，基类无操作
         * \return IM_OK
         */
        virtual TResult onCreate();

        /**
         * \brief GUI 开始钩子，基类以 this 调用 ImGui::PushID
         * \return 基类恒返回 true
         */
        virtual bool onGUIBegin();

        /**
         * \brief 带尺寸的 GUI 开始钩子，基类忽略 size 并调用 onGUIBegin()
         * \param [in] size : 基类不读取
         * \return onGUIBegin() 的结果
         */
        virtual bool onGUIBegin(const ImVec2 &size);

        /// GUI 内容钩子，基类函数体为空
        virtual void onGUI();

        /// GUI 结束钩子，基类调用 ImGui::PopID
        virtual void onGUIEnd();

        /// 销毁钩子，基类函数体为空。由 GC 在处理待销毁列表时调用
        virtual void onDestroy();

        /// 变为可见时的钩子，基类函数体为空
        virtual void onVisible();

        /// 变为不可见时的钩子，基类函数体为空
        virtual void onInvisible();

        /// 变为可用时的钩子，基类函数体为空
        virtual void onEnable();

        /// 变为不可用时的钩子，基类函数体为空
        virtual void onDisable();

        /**
         * \brief 子节点加入后的钩子，基类函数体为空
         * \param [in] widget : 刚加入的子控件
         * \note addChild 与 insertAfterChild 在插入后调用
         */
        virtual void onChildAdded(ImWidget *widget);

        /**
         * \brief 子节点被摘除后的钩子，基类函数体为空
         * \param [in] widget : 被摘除的子控件
         * \note 迭代器版 removeChild 在擦除后调用
         */
        virtual void onChildRemoved(ImWidget *widget);

        /**
         * \brief 用名称列表在子树中查找控件
         * \param [in,out] names : 名称段列表。直接子节点未命中首段时会 pop_front
         * \return 直接子节点名称等于首段时返回该子节点，不再匹配后续段；否则丢弃首段后向每个子节点递归。都没有则返回 nullptr
         * \note names 为空时会调用 front()
         */
        ImWidget *getWidgetRecursively(StringList &names) const;

        /// 以 this 调用 ImGui::PushID
        void PushWidgetID() { ImGui::PushID(this); }

        /// 调用 ImGui::PopID
        void PopWidgetID() { ImGui::PopID(); }

    private:
        /**
         * \brief 递归把 child 的子树和 child 自身加入待销毁列表
         * \param [in] child : 要排队销毁的控件
         */
        void destroyWidget(ImWidget *child);

        /**
         * \brief 延迟移除记录：子列表迭代器、是否销毁及可选的新父节点
         */
        struct RemoveWidgetInfo
        {
            Children::iterator itr;
            bool destroy {false};
            ImWidget *newParent {nullptr};
        };

        /**
         * \brief 按迭代器摘除子节点，清空其父指针并调用 onChildRemoved
         * \param [in] itr : mChildren 中的位置
         * \param [in] destroy : 为 true 时对摘下的控件调用 destroy
         */
        void removeChild(Children::iterator itr, bool destroy);

        using WaitingRemoveWidgets = TMultimap<ImWidget*, RemoveWidgetInfo>;

        /// 延迟移除表，键为父控件
        static WaitingRemoveWidgets msWaitingRemoveWidgets;

        using WaitingDestroyWidgets = TList<ImWidget*>;

        /// 待调用 onDestroy 的控件列表
        static WaitingDestroyWidgets msWaitingDestroyWidgets;

        /// 为 true 时表示处于 beginUpdate 与 endUpdate 之间
        static bool msInUpdate;

        /// 创建时生成的 UUID，失败时为 INVALID
        UUID        mUUID {UUID::INVALID};
        /// 用户指定的 ID
        uint32_t    mID {T3D_INVALID_ID};
        /// 控件名称
        String      mName {};
        /// 父控件，没有父节点时为 nullptr
        ImWidget    *mParent {nullptr};
        /// 直接子控件列表
        Children    mChildren {};

        /// 自身在父节点子列表中的迭代器
        Children::iterator  mSelfItr {};

        /// 为 true 时，根节点 update 可以打印层级
        bool        mDebugEnabled {false};
        /// 根节点无参 update 递增的帧计数
        uint32_t    mFrameCount {0};
        /// 与 mFrameCount 比较的调试帧号，0xFFFFFFFF 表示每帧
        uint32_t    mDebugFrame {0};

    protected:
        /// 控件尺寸
        ImVec2  mSize {0, 0};
        /// 可见性。setVisible 改变它时才会触发可见性回调
        bool    mVisible {true};
        /// 可用性。setEnable 改变它时才会触发可用性回调
        bool    mEnable {true};
    };
#else
    /**
     * \brief 编辑器控件节点，以 UUID 为键挂在 TreeNode 上，并在 update 中驱动 GUI
     */
    class TINYIMGUI_API ImWidget : public TreeNode<UUID, ImWidget, ImWidget*, UUIDHash, UUIDEqual>, public Allocator, public Noncopyable
    {
    public:
        /**
         * \brief 执行延迟移除，并对待销毁列表调用 onDestroy 后 delete
         * \note 父节点非空时调用单参数 removeChild 将其摘下，然后 T3D_SAFE_DELETE
         */
        static void GC();

        /**
         * \brief 标记进入更新，使随后的子节点移除改为入队
         */
        static void beginUpdate();

        /**
         * \brief 结束更新：清除更新标记，轮询 ImDialog 并调用 GC
         */
        static void endUpdate();

        /**
         * \brief 析构，函数体为空，不释放子节点
         */
        ~ImWidget() override;

        /**
         * \brief 返回本控件的 WidgetType
         * \return 派生类给出的类型标识
         */
        virtual WidgetType getWidgetType() const = 0;

        /// 返回 mName
        const String &getName() const { return mName; }

        /// 将 mName 设为 name
        void setName(const String &name) { mName = name; }

        /// 返回用户设置的 mID
        uint32_t getID() const { return mID; }

        /// 返回 mUUID
        const UUID &getUUID() const { return mUUID; }

        /**
         * \brief 作为 TreeNode 的键，返回 getUUID()
         * \return mUUID
         */
        const UUID &getKey() const override { return getUUID(); }

        /// 返回 mVisible
        bool isVisible() const { return mVisible; }

        /**
         * \brief 可见性变化时写入 mVisible，并调用 onVisible 或 onInvisible
         * \param [in] visible : 新的可见性
         * \note 与当前值相同时直接返回，不调用回调
         */
        void setVisible(bool visible);

        /// 返回 mEnable
        bool isEnable() const { return mEnable; }

        /**
         * \brief 可用性变化时写入 mEnable，并调用 onEnable 或 onDisable
         * \param [in] enable : 新的可用性
         * \note 与当前值相同时直接返回，不调用回调
         */
        void setEnable(bool enable);

        /**
         * \brief 以无额外变参调用 createInternal
         * \param [in] id : 写入 mID 的用户 ID
         * \param [in] name : 写入 mName 的名称
         * \param [in] parent : 父控件；不为 nullptr 时调用其 addChild(this)，返回值被忽略
         * \return createInternal 的结果。基类变参重载与 onCreate 成功时为 IM_OK
         */
        virtual TResult create(uint32_t id, const String &name, ImWidget *parent);

        /**
         * \brief 递归把子树和自身加入待销毁列表
         * \return IM_OK
         * \note 不在此处 delete。GC 在 onDestroy 之后释放对象
         */
        TResult destroy();

        /**
         * \brief 在本节点及子树中按名称查找父节点，并把 widget 加为其直接子节点
         * \param [in] parentName : 与 getName() 全字匹配，不按 / 拆分
         * \param [in] widget : 要加入的控件
         * \return 找到并 addChild 成功时返回 true；未找到或 addChild 失败时返回 false
         */
        virtual bool addWidget(const String &parentName, ImWidget *widget);

        /**
         * \brief 在本节点及子树中按 UUID 查找父节点，并把 widget 加为其直接子节点
         * \param [in] parentUUID : 与 getUUID() 比较
         * \param [in] widget : 要加入的控件
         * \return 找到并 addChild 成功时返回 true；未找到或 addChild 失败时返回 false
         */
        virtual bool addWidget(const UUID &parentUUID, ImWidget *widget);

        /**
         * \brief 在本节点及子树中按用户 ID 查找父节点，并把 widget 加为其直接子节点
         * \param [in] parentID : 与 getID() 比较
         * \param [in] widget : 要加入的控件
         * \return 找到并 addChild 成功时返回 true；未找到或 addChild 失败时返回 false
         */
        virtual bool addWidget(uint32_t parentID, ImWidget *widget);

        /**
         * \brief 在子树中查找 widget 并调用 removeChild
         * \param [in] widget : 要移除的控件
         * \param [in] destroy : 传给 removeChild
         * \return 恒为 false。removeChild(ImWidget*, bool) 的返回值恒为 false，命中后也不会因此停止递归
         * \note 指针命中时仍会执行 removeChild
         */
        bool removeWidget(ImWidget *widget, bool destroy = true);

        /**
         * \brief 在子树中按完整名称查找并调用 removeChild
         * \param [in] name : 与 getName() 全字比较，不按 / 拆分
         * \param [in] destroy : 传给 removeChild
         * \return 恒为 nullptr。removeChild 返回 false，命中的指针不会作为返回值
         * \note 名称命中时仍会执行 removeChild，并继续递归其余子节点
         */
        ImWidget *removeWidget(const String &name, bool destroy = true);

        /**
         * \brief 在子树中按 UUID 查找并调用 removeChild
         * \param [in] uuid : 与 getUUID() 比较
         * \param [in] destroy : 传给 removeChild
         * \return 恒为 nullptr。removeChild 返回 false，命中的指针不会作为返回值
         * \note UUID 命中时仍会执行 removeChild，并继续递归其余子节点
         */
        ImWidget *removeWidget(const UUID &uuid, bool destroy = true);

        /**
         * \brief 在子树中按用户 ID 查找并调用 removeChild
         * \param [in] id : 与 getID() 比较
         * \param [in] destroy : 传给 removeChild
         * \return 直接子节点命中时返回该指针；未找到返回 nullptr
         * \note removeChild 返回 false，而 T3D_SUCCEEDED(false) 成立，因此直接命中会被当成成功
         */
        ImWidget *removeWidget(uint32_t id, bool destroy = true);

        /**
         * \brief 按 / 拆分 name 后调用 getWidgetRecursively
         * \param [in] name : 用 / 分隔的名称路径
         * \return getWidgetRecursively 的结果；找不到时为 nullptr
         */
        ImWidget *getWidget(const String &name) const;

        /**
         * \brief 在直接子节点中查找 UUID 相同的控件
         * \param [in] uuid : 目标 UUID
         * \return 直接子节点 UUID 匹配时返回该子节点
         * \note 子节点不匹配时，循环对仍为 nullptr 的局部变量调用 getWidget
         */
        ImWidget *getWidget(const UUID &uuid) const;

        /**
         * \brief 在直接子节点中查找用户 ID 相同的控件
         * \param [in] id : 目标用户 ID
         * \return 直接子节点 ID 匹配时返回该子节点
         * \note 子节点不匹配时，循环对仍为 nullptr 的局部变量调用 getWidget
         */
        ImWidget *getWidget(uint32_t id) const;
        
        /**
         * \brief 通过 TreeNode::addChild 追加直接子节点，成功时调用 onChildAdded
         * \param [in] widget : 要添加的控件
         * \return widget 为 nullptr、已有父节点，或 UUID 已在子节点表中时返回 false；成功返回 true
         */
        bool addChild(ImWidget *widget) override;

        /// 引入 TreeNode::insertAfterChild 的同名重载
        using TreeNode::insertAfterChild;

        /**
         * \brief 在直接子节点中按名称查找参照节点，再调用指针重载
         * \param [in] prevName : 参照子节点名称；空字符串时传入 nullptr
         * \param [in] widget : 要插入的控件
         * \return 名称为空或找到参照节点时返回指针重载的结果；名称未命中返回 false
         */
        virtual bool insertAfterChild(const String &prevName, ImWidget *widget);

        /**
         * \brief 在直接子节点中按 UUID 查找参照节点，再调用指针重载
         * \param [in] prevUUID : 参照子节点 UUID；等于 UUID::INVALID 时传入 nullptr
         * \param [in] widget : 要插入的控件
         * \return UUID 无效或找到参照节点时返回指针重载的结果；UUID 未命中返回 false
         */
        virtual bool insertAfterChild(const UUID &prevUUID, ImWidget *widget);

        /**
         * \brief 转调 TreeNode::insertAfterChild，成功时调用 onChildAdded
         * \param [in] prevWidget : 参照子节点，须已在本节点子表中
         * \param [in] widget : 要插入的控件；为 nullptr 时返回 false
         * \return 插入成功返回 true；widget 为 nullptr、参照节点不在子表中或键已存在时返回 false
         * \note TreeNode::insertAfterChild 在判断 prevWidget 为空之前调用其 getKey，且成功时不设置子节点父指针
         */
        bool insertAfterChild(ImWidget *prevWidget, ImWidget *widget) override;

        /**
         * \brief 在直接子节点中按用户 ID 查找参照节点，再调用指针重载
         * \param [in] prevID : 参照子节点用户 ID；等于 T3D_INVALID_ID 时传入 nullptr
         * \param [in] widget : 要插入的控件
         * \return ID 无效或找到参照节点时返回指针重载的结果；ID 未命中返回 false
         */
        virtual bool insertAfterChild(uint32_t prevID, ImWidget *widget);

        /// 引入 TreeNode::removeChild 的同名重载
        using TreeNode::removeChild;

        /**
         * \brief 若 widget 是直接子节点，则调用 _removeChild
         * \param [in] widget : 要移除的控件
         * \param [in] destroy : 传给 _removeChild
         * \return 找到并移除（或入队）返回 true；未找到返回 false
         */
        bool removeChild(ImWidget *widget, bool destroy);

        /**
         * \brief 将直接子节点 widget 改挂到 newParent 下（帧更新期间延迟到 GC 原子完成摘除与挂载，避免孤儿泄漏）
         * \param [in] widget : 要改挂的直接子节点
         * \param [in] newParent : 目标父控件，不可为空
         * \return 已在同一父节点、立即改挂成功或成功入队返回 true；否则返回 false
         */
        bool reparentChild(ImWidget *widget, ImWidget *newParent);

        /**
         * \brief 按名称移除一个直接子节点，不递归
         * \param [in] name : 与 getName() 比较
         * \param [in] destroy : 传给 _removeChild
         * \return 找到返回该指针；未找到返回 nullptr
         * \note 更新过程中只入队。返回指针不表示对象已被 delete
         */
        ImWidget *removeChild(const String &name, bool destroy);

        /**
         * \brief 按 UUID 移除一个直接子节点，不递归
         * \param [in] uuid : 与 getUUID() 比较
         * \param [in] destroy : 传给 _removeChild
         * \return 找到返回该指针；未找到返回 nullptr
         * \note 更新过程中只入队。返回指针不表示对象已被 delete
         */
        ImWidget *removeChild(const UUID &uuid, bool destroy);

        /**
         * \brief 按用户 ID 移除一个直接子节点，不递归
         * \param [in] id : 与 getID() 比较
         * \param [in] destroy : 传给 _removeChild
         * \return 找到返回该指针；未找到返回 nullptr
         * \note 更新过程中只入队。返回指针不表示对象已被 delete
         */
        ImWidget *removeChild(uint32_t id, bool destroy);

        /**
         * \brief 清空全部直接子节点：把父指针置空，并对每个子节点调用 destroy
         * \note 传给 TreeNode::removeAllChildren 的移除回调为 nullptr，因此不调用 onChildRemoved
         */
        void removeAllChildren() override;

        /// 引入 TreeNode::getChild 的同名重载
        using TreeNode::getChild;

        /**
         * \brief 在直接子节点中按名称查找
         * \param [in] name : 与 getName() 比较
         * \return 找到返回该指针，否则返回 nullptr
         */
        ImWidget *getChild(const String &name) const;

        // ImWidget *getChild(const UUID &uuid) const;

        /**
         * \brief 在直接子节点中按用户 ID 查找
         * \param [in] id : 与 getID() 比较
         * \return 找到返回该指针，否则返回 nullptr
         */
        ImWidget *getChild(uint32_t id) const;

        /**
         * \brief 返回同一父节点下的前一个兄弟
         * \return 没有父节点，或 mSelfItr 已是子列表起点时返回 nullptr；否则返回前一个兄弟
         */
        ImWidget *getPrevSibling() const;

        /**
         * \brief 返回同一父节点下的后一个兄弟
         * \return 没有父节点，或下一个位置是子列表末尾时返回 nullptr；否则返回后一个兄弟
         */
        ImWidget *getNextSibling() const;

        // const Children &getChildren() const { return mChildren; }

        /// 返回 mSize
        const ImVec2 &getSize() const { return mSize; }

        /// 将 mSize 设为宽 w、高 h
        void setSize(float w, float h) { mSize.x = w; mSize.y = h;}

        /// 将 mSize 设为 size
        void setSize(const ImVec2 &size) { mSize = size; }

        /**
         * \brief 可见且 onGUIBegin 返回 true 时绘制自身并更新子节点，然后 onGUIEnd
         * \note 仅父节点为空时按调试条件打印层级，并把 mFrameCount 加一。mDebugFrame 为 0xFFFFFFFF 时每帧打印，否则仅当它等于 mFrameCount 时打印
         */
        virtual void update();

        /**
         * \brief 用给定尺寸走 onGUIBegin(size)，可见时绘制自身并让子节点 update(size)
         * \param [in] size : 传给 onGUIBegin 与子节点 update 的尺寸。基类 onGUIBegin(size) 忽略该值
         * \note 父节点为空且调试条件满足时打印层级，但不增加 mFrameCount
         */
        virtual void update(const ImVec2 &size);

        /// 返回 getSize()，即 mSize
        virtual const ImVec2 &onGetSize() const { return getSize(); }

        /**
         * \brief 返回 mVisible 的地址
         * \return 指向 mVisible 的指针，不为 nullptr
         */
        virtual bool *onGetVisible();

        /**
         * \brief 记录根节点 update 是否打印层级，以及要匹配的帧号
         * \param [in] enable : 为 true 时允许打印
         * \param [in] frame : 与 mFrameCount 比较的帧号。0xFFFFFFFF（uint32_t 的 -1）表示每帧打印
         */
        void setDebugHierarchy(bool enable, uint32_t frame = 0);

        /**
         * \brief 前序遍历：先回调自身，再以 depth+1 递归子节点
         * \param [in] callback : 回调，参数为当前控件和深度；为 nullptr 时直接返回
         * \param [in] depth : 传给当前节点回调的深度
         */
        void traverseHierarchyPreOrder(const TraverseHierarchyCallback &callback, int32_t depth = 0);

        /**
         * \brief 后序遍历：先递归子节点，再回调自身
         * \param [in] callback : 回调；为 nullptr 时直接返回
         * \param [in] depth : 传给当前节点回调的深度
         * \note 递归调用未传入 depth+1，子节点使用默认深度 0
         */
        void traverseHierarchyPostOrder(const TraverseHierarchyCallback &callback, int32_t depth = 0);

    protected:
        /// 默认构造，供派生类使用
        ImWidget() = default;

        /**
         * \brief 写入 ID、名称并生成 UUID，挂到 parent 上，再调用变参重载与 onCreate
         * \param [in] id : 用户 ID，失败时改回 0
         * \param [in] name : 名称，失败时清空
         * \param [in] parent : 不为 nullptr 时调用 addChild(this)，不检查其返回值
         * \param [in] argc : 传给变参重载的额外参数个数
         * \return 变参 createInternal 或 onCreate 的结果。失败时把 UUID 置为 INVALID，并对 mParent 调用 removeChild(this, false)
         * \note 失败清理不判断 mParent 是否为空
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, ...);

        /**
         * \brief 创建钩子，基类忽略额外参数
         * \param [in] id : 未使用
         * \param [in] name : 未使用
         * \param [in] parent : 未使用
         * \param [in] argc : 未使用
         * \param [in] args : 未使用
         * \return IM_OK
         */
        virtual TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args);

        /**
         * \brief 创建完成钩子，基类无操作
         * \return IM_OK
         */
        virtual TResult onCreate();

        /**
         * \brief GUI 开始钩子，基类以 this 调用 ImGui::PushID
         * \return 基类恒返回 true
         */
        virtual bool onGUIBegin();

        /**
         * \brief 带尺寸的 GUI 开始钩子，基类忽略 size 并调用 onGUIBegin()
         * \param [in] size : 基类不读取
         * \return onGUIBegin() 的结果
         */
        virtual bool onGUIBegin(const ImVec2 &size);

        /// GUI 内容钩子，基类函数体为空
        virtual void onGUI();

        /// GUI 结束钩子，基类调用 ImGui::PopID
        virtual void onGUIEnd();

        /// 销毁钩子，基类函数体为空。由 GC 在 delete 之前调用
        virtual void onDestroy();

        /// 变为可见时的钩子，基类函数体为空
        virtual void onVisible();

        /// 变为不可见时的钩子，基类函数体为空
        virtual void onInvisible();

        /// 变为可用时的钩子，基类函数体为空
        virtual void onEnable();

        /// 变为不可用时的钩子，基类函数体为空
        virtual void onDisable();

        /**
         * \brief 子节点加入后的钩子，基类函数体为空
         * \param [in] widget : 刚加入的子控件
         * \note addChild 与指针版 insertAfterChild 在 TreeNode 插入成功后调用
         */
        virtual void onChildAdded(ImWidget *widget);

        /**
         * \brief 子节点被摘除后的钩子，基类函数体为空
         * \param [in] widget : 被摘除的子控件
         */
        virtual void onChildRemoved(ImWidget *widget);

        /**
         * \brief 用名称列表在子树中查找控件
         * \param [in,out] names : 名称段列表。直接子节点未命中首段时会 pop_front
         * \return 直接子节点名称等于首段时返回该子节点，不再匹配后续段；否则丢弃首段后向每个子节点递归。都没有则返回 nullptr
         * \note names 为空时会调用 front()
         */
        ImWidget *getWidgetRecursively(StringList &names) const;

        /// 以 this 调用 ImGui::PushID
        void PushWidgetID() { ImGui::PushID(this); }

        /// 调用 ImGui::PopID
        void PopWidgetID() { ImGui::PopID(); }

    private:
        // void destroyWidget(ImWidget *child);

        /**
         * \brief 延迟移除记录：待摘除的控件以及是否销毁
         */
        struct RemoveWidgetInfo
        {
            ImWidget *widget {nullptr};
            bool destroy {false};
            ImWidget *newParent {nullptr};
        };

        /**
         * \brief 立刻或延迟地从本节点移除 widget；若指定了 newParent 且不销毁，则在摘除后改挂到 newParent
         * \param [in] widget : 要移除的直接子节点
         * \param [in] destroy : 为 true 且当前不在更新中时，摘除成功后调用 destroy
         * \param [in] newParent : 可选新父节点（仅当 destroy == false 时生效）
         * \return 更新过程中入队则返回 true；否则返回 TreeNode::removeChild 的结果
         * \note msInUpdate 为 true 时不摘除，只写入 msWaitingRemoveWidgets
         */
        bool _removeChild(ImWidget *widget, bool destroy, ImWidget *newParent = nullptr);

        using WaitingRemoveWidgets = TMultimap<ImWidget*, RemoveWidgetInfo>;

        /// 延迟移除表，键为父控件
        static WaitingRemoveWidgets msWaitingRemoveWidgets;

        using WaitingDestroyWidgets = TList<ImWidget*>;

        /// 待 onDestroy 并 delete 的控件列表
        static WaitingDestroyWidgets msWaitingDestroyWidgets;

        /// 为 true 时表示处于 beginUpdate 与 endUpdate 之间
        static bool msInUpdate;

        /// 创建时生成的 UUID，失败时为 INVALID
        UUID        mUUID {UUID::INVALID};
        /// 用户指定的 ID
        uint32_t    mID {T3D_INVALID_ID};
        /// 控件名称
        String      mName {};

        /// 为 true 时，根节点 update 可以打印层级
        bool        mDebugEnabled {false};
        /// 根节点无参 update 递增的帧计数
        uint32_t    mFrameCount {0};
        /// 与 mFrameCount 比较的调试帧号，0xFFFFFFFF 表示每帧
        uint32_t    mDebugFrame {0};

    protected:
        /// 控件尺寸
        ImVec2  mSize {0, 0};
        /// 可见性。setVisible 改变它时才会触发可见性回调
        bool    mVisible {true};
        /// 可用性。setEnable 改变它时才会触发可用性回调
        bool    mEnable {true};
    };
#endif
}
