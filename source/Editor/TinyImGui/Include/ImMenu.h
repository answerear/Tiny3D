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
#include "ImCommandID.h"

// #define USE_LEGACY_MENU


namespace Tiny3D
{
#if defined (USE_LEGACY_MENU)
    #define IM_BEGIN_MENU(title) \
        { \
            ImMenu *menu = new ImMenu(); \
            menu->create(title, nullptr, nullptr);

    #define IM_MENU_ITEM(title, shortcut, enable) \
            { \
                ImMenuItemNormal *item = new ImMenuItemNormal(); \
                item->create(title, shortcut, enable, nullptr); \
                menu->addItem(item); \
            }

    #define IM_MENU_ITEM_CB(title, shortcut, enable, callback) \
            { \
                ImMenuItemNormal *item = new ImMenuItemNormal(); \
                item->create(title, shortcut, enable, callback, nullptr); \
                menu->addItem(item); \
            }

    #define IM_MENU_ITEM_CHECK(title, shortcut, enable, check)    \
            { \
                ImMenuItemCheck *item = new ImMenuItemCheck(); \
                item->create(title, shortcut, enable, check, nullptr); \
                menu->addItem(item); \
            }
    
    #define IM_BEGIN_POPUP_MENU(title) \
            { \
                ImMenuItemPopup *subMenu = new ImMenuItemPopup(); \
                subMenu->create(title, nullptr, nullptr); \
                ImMenu *parentMenu = menu; \
                menu = subMenu;
    
    #define IM_END_POPUP_MENU() \
                menu = parentMenu; \
                menu->addItem(subMenu); \
            }
    
    #define IM_END_MENU(menubar) \
            menubar->addMenu(menu); \
        }
    
    using EventParamMenuItem = EventParamT1<class ImWidget*>;
    using ImMenuItemClickedCallback = TFunction<void(ImWidget*)>;
    using ImMenuItemQueryCallback = TFunction<bool(ImWidget*)>;

    /**
     * \brief 菜单项基类，具体种类由 getType 返回
     */
    class TINYIMGUI_API ImMenuItem : public ImWidget
    {
    public:
        /**
         * \brief 菜单项种类
         */
        enum class Type : uint32_t
        {
            /// 普通菜单项，ImMenuItemNormal::getType 返回该值
            kNormal = 0,
            /// 弹出子菜单，ImMenuItemPopup::getType 返回该值
            kPopup,
            /// 可勾选菜单项，ImMenuItemCheck::getType 返回该值
            kCheck,
            /// 分隔符，ImMenuSeparator::getType 返回该值
            kSeparator,
        };

        /// 析构；不释放图标纹理
        ~ImMenuItem() override;

        /// 返回 WidgetType::kMenuItem
        WidgetType getWidgetType() const override { return WidgetType::kMenuItem; }

        /**
         * \brief 返回本菜单项的 Type，由子类实现
         */
        virtual Type getType() const = 0;
    };

    /**
     * \brief 带可用查询与图标纹理的菜单项
     * \remarks 查询回调为空时，子类绘制把该项视为可用
     */
    class TINYIMGUI_API ImMenuItemEnabled : public ImMenuItem
    {
    protected:
        /**
         * \brief 先完成基类创建，再读取可用查询与图标
         * \param [in] id : 控件 ID
         * \param [in] name : 控件名
         * \param [in] parent : 父控件
         * \param [in] argc : 可变参数个数，断言至少为 2
         * \param [in,out] args : 依次为 ImMenuItemQueryCallback 指针、ImTextureID；查询指针非空时拷贝
         * \return 基类创建失败时返回其错误码，否则返回 T3D_OK
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;

    protected:
        /// 可用状态查询；为空时绘制时视为可用
        ImMenuItemQueryCallback mQueryEnable {nullptr};
        /// 图标纹理，可以为 nullptr；是否绘制由子类 onGUI 决定
        ImTextureID mIcon {nullptr};
    };

    /**
     * \brief 在可用查询与图标之外，再保存快捷键和点击回调的菜单项
     */
    class TINYIMGUI_API ImMenuItemClickable : public ImMenuItemEnabled
    {
    protected:
        /**
         * \brief 先完成可用项创建，再读取快捷键与点击回调
         * \param [in] id : 控件 ID
         * \param [in] name : 控件名
         * \param [in] parent : 父控件
         * \param [in] argc : 可变参数个数，断言至少为 4
         * \param [in,out] args : 前两个由基类消费；随后是 String 指针与 ImMenuItemClickedCallback 指针
         * \return 基类创建失败时返回其错误码，否则返回 T3D_OK
         * \note 快捷键指针会被解引用，须非空。点击回调指针为空时不写入 mClickedCallback
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;

    protected:
        /// 点击回调；为空时子类点击改为发送 kEvtMenuItemClicked
        ImMenuItemClickedCallback mClickedCallback {nullptr};
        /// 快捷键文本；空串时 MenuItem 不显示快捷键
        String mShortcut {};
    };

    /**
     * \brief 普通菜单项：绘制图标与 MenuItem，点击走回调或菜单点击事件
     */
    class TINYIMGUI_API ImMenuItemNormal : public ImMenuItemClickable, public EventHandler
    {
    public:
        /// 析构；不释放图标纹理
        ~ImMenuItemNormal() override;

        /// 返回 Type::kNormal
        Type getType() const override;

        /**
         * \brief 创建带点击回调的普通菜单项
         * \param [in] id : 菜单项 ID
         * \param [in] title : 显示标题，写入控件名
         * \param [in] shortcut : 快捷键文本，空串时不显示快捷键
         * \param [in] queryEnable : 可用查询，为空时该项保持可用
         * \param [in] callback : 点击回调；为空时点击改为发送 kEvtMenuItemClicked
         * \param [in] parent : 父控件，可以为 nullptr
         * \param [in] icon : 图标纹理，默认 nullptr 表示不绘制图标
         * \return 调用成功返回 T3D_OK
         */
        TResult create(uint32_t id, const String &title, const String &shortcut, const ImMenuItemQueryCallback &queryEnable, const ImMenuItemClickedCallback &callback, ImWidget *parent, ImTextureID icon = nullptr);

        /**
         * \brief 创建不带点击回调的普通菜单项，点击时发送 kEvtMenuItemClicked
         * \param [in] id : 菜单项 ID
         * \param [in] title : 显示标题，写入控件名
         * \param [in] shortcut : 快捷键文本，空串时不显示快捷键
         * \param [in] queryEnable : 可用查询，为空时该项保持可用
         * \param [in] parent : 父控件，可以为 nullptr
         * \param [in] icon : 图标纹理，默认 nullptr
         * \return 调用成功返回 T3D_OK
         */
        TResult create(uint32_t id, const String &title, const String &shortcut, const ImMenuItemQueryCallback &queryEnable, ImWidget *parent, ImTextureID icon = nullptr);

    protected:
        /**
         * \brief 转调 ImMenuItemClickable::createInternal，不再读取额外参数
         * \param [in] id : 控件 ID
         * \param [in] name : 控件名
         * \param [in] parent : 父控件
         * \param [in] argc : 可变参数个数，断言至少为 4
         * \param [in,out] args : 交给基类消费
         * \return 返回基类 createInternal 的结果
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;

        /**
         * \brief 转调基类 onGUIBegin
         * \return 返回 ImWidget::onGUIBegin 的结果；基类压入 ImGui ID 并返回 true
         */
        bool onGUIBegin() override;

        /**
         * \brief 绘制可选图标与 MenuItem，激活时走点击回调或发送事件
         * \remarks 图标非空时先画 20×20 图像再 SameLine。查询为空时该项可用。快捷键为空串时不传快捷键文本。勾选状态固定传 false
         */
        void onGUI() override;

        /**
         * \brief 转调基类 onGUIEnd，基类弹出 ImGui ID
         */
        void onGUIEnd() override;
    };

    /**
     * \brief 弹出子菜单；展开时由子控件绘制内容
     * \remarks 本分支中 ImMenu 是本类的别名。onGUI 为空，子项由基类 update 在 BeginMenu 成功后续画
     */
    class TINYIMGUI_API ImMenuItemPopup : public ImMenuItemEnabled
    {
    public:
        /// 析构；不释放图标纹理
        ~ImMenuItemPopup() override;

        /// 返回 Type::kPopup
        Type getType() const override;

        /**
         * \brief 创建弹出菜单
         * \param [in] id : 菜单 ID
         * \param [in] title : 显示标题，写入控件名
         * \param [in] queryEnable : 可用查询，为空时菜单保持可用
         * \param [in] parent : 父控件，可以为 nullptr
         * \param [in] icon : 图标纹理，默认 nullptr；本类 onGUI 不绘制它
         * \return 调用成功返回 T3D_OK
         */
        TResult create(uint32_t id, const String &title, const ImMenuItemQueryCallback &queryEnable, ImWidget *parent, ImTextureID icon = nullptr);

        /**
         * \brief 把已创建的菜单项加为子控件
         * \param [in] item : 要加入的菜单项
         * \return addChild 成功返回 T3D_OK，失败返回 IM_ERR_FAIL
         */
        TResult addItem(ImMenuItem *item);

        /**
         * \brief 创建带点击回调的普通菜单项并挂到本菜单下
         * \param [in] id : 菜单项 ID
         * \param [in] name : 显示标题
         * \param [in] shortcut : 快捷键文本
         * \param [in] queryEnable : 可用查询，为空时该项保持可用
         * \param [in] callback : 点击回调；为空时点击改为发送 kEvtMenuItemClicked
         * \param [in] icon : 图标纹理，默认 nullptr
         * \return 调用成功返回 T3D_OK；create 失败时删除新建项并返回其错误码
         */
        TResult addItem(uint32_t id, const String &name, const String &shortcut, const ImMenuItemQueryCallback &queryEnable, const ImMenuItemClickedCallback &callback, ImTextureID icon = nullptr);

        /**
         * \brief 创建不带点击回调的普通菜单项并挂到本菜单下
         * \param [in] id : 菜单项 ID
         * \param [in] name : 显示标题
         * \param [in] shortcut : 快捷键文本
         * \param [in] queryEnable : 可用查询，为空时该项保持可用
         * \param [in] icon : 图标纹理，默认 nullptr
         * \return 调用成功返回 T3D_OK；create 失败时删除新建项并返回其错误码
         * \remarks 点击时发送 kEvtMenuItemClicked
         */
        TResult addItem(uint32_t id, const String &name, const String &shortcut, const ImMenuItemQueryCallback &queryEnable, ImTextureID icon = nullptr);

        /**
         * \brief 创建带点击回调的可勾选菜单项并挂到本菜单下
         * \param [in] id : 菜单项 ID
         * \param [in] name : 显示标题
         * \param [in] shortcut : 快捷键文本
         * \param [in] queryEnable : 可用查询，为空时该项保持可用
         * \param [in] queryCheck : 勾选查询；为空时勾选状态固定为 false
         * \param [in] callback : 点击回调；为空时点击改为发送 kEvtMenuItemClicked
         * \param [in] icon : 图标纹理，默认 nullptr；勾选菜单项的 onGUI 不绘制图标
         * \return 调用成功返回 T3D_OK；create 失败时删除新建项并返回其错误码
         */
        TResult addItem(uint32_t id, const String &name, const String &shortcut, const ImMenuItemQueryCallback &queryEnable, const ImMenuItemQueryCallback &queryCheck, const ImMenuItemClickedCallback &callback, ImTextureID icon = nullptr);

        /**
         * \brief 创建不带点击回调的可勾选菜单项并挂到本菜单下
         * \param [in] id : 菜单项 ID
         * \param [in] name : 显示标题
         * \param [in] shortcut : 快捷键文本
         * \param [in] queryEnable : 可用查询，为空时该项保持可用
         * \param [in] queryCheck : 勾选查询；为空时勾选状态固定为 false
         * \param [in] icon : 图标纹理，默认 nullptr；勾选菜单项的 onGUI 不绘制图标
         * \return 调用成功返回 T3D_OK；create 失败时删除新建项并返回其错误码
         */
        TResult addItem(uint32_t id, const String &name, const String &shortcut, const ImMenuItemQueryCallback &queryEnable, const ImMenuItemQueryCallback &queryCheck, ImTextureID icon = nullptr);

        /**
         * \brief 创建不带可用查询的子弹出菜单并挂到本菜单下
         * \param [in] id : 菜单 ID
         * \param [in] name : 显示标题
         * \param [in] icon : 图标纹理，默认 nullptr
         * \return 成功返回新建弹出菜单；create 失败时删除对象并返回 nullptr
         */
        ImMenuItemPopup *addItem(uint32_t id, const String &name, ImTextureID icon = nullptr);

        /**
         * \brief 创建分隔符子项并挂到本菜单下
         * \return 调用成功返回 T3D_OK；create 失败时删除对象并返回其错误码
         * \note ID 使用 ID_MENU_SEPARATOR，标题为空串
         */
        TResult addSeparator();

        /**
         * \brief 转调 insertAfterChild，把菜单项插到指定名称的子项之后
         * \param [in] prevName : 参照子项名称
         * \param [in] item : 要插入的菜单项
         * \return 返回 insertAfterChild 的结果
         */
        TResult insertAfterItem(const String &prevName, ImMenuItem *item);

        /**
         * \brief 转调 insertAfterChild，把菜单项插到指定 UUID 的子项之后
         * \param [in] prevUUID : 参照子项 UUID
         * \param [in] item : 要插入的菜单项
         * \return 返回 insertAfterChild 的结果
         */
        TResult insertAfterItem(const UUID &prevUUID, ImMenuItem *item);

        /**
         * \brief 转调 insertAfterChild，把菜单项插到指定子项之后
         * \param [in] prevItem : 参照子项
         * \param [in] item : 要插入的菜单项
         * \return 返回 insertAfterChild 的结果
         */
        TResult insertAfterItem(ImMenuItem *prevItem, ImMenuItem *item);

    protected:
        /**
         * \brief 转调 ImMenuItemEnabled::createInternal，不再读取额外参数
         * \param [in] id : 控件 ID
         * \param [in] name : 控件名
         * \param [in] parent : 父控件
         * \param [in] argc : 可变参数个数，断言至少为 2
         * \param [in,out] args : 交给基类消费
         * \return 返回基类 createInternal 的结果
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;

        /**
         * \brief 按可用查询调用 ImGui::BeginMenu
         * \return 菜单展开时返回 true；未展开时弹出本次压入的控件 ID 并返回 false
         * \remarks 查询为空时菜单可用。返回 false 时基类 update 不会调用 onGUIEnd，因此此处自行 PopWidgetID
         */
        bool onGUIBegin() override;

        /// 弹出菜单自身不绘制内容
        void onGUI() override;

        /**
         * \brief 调用 ImGui::EndMenu 并 PopWidgetID
         */
        void onGUIEnd() override;
    };

    /**
     * \brief 可勾选菜单项；勾选状态来自查询回调，点击走回调或菜单点击事件
     * \note onGUI 不绘制已保存的图标
     */
    class TINYIMGUI_API ImMenuItemCheck : public ImMenuItemClickable, public EventHandler
    {
    public:
        /// 析构；不释放图标纹理
        ~ImMenuItemCheck() override;

        /// 返回 Type::kCheck
        Type getType() const override;

        /**
         * \brief 创建带点击回调的可勾选菜单项
         * \param [in] id : 菜单项 ID
         * \param [in] title : 显示标题，写入控件名
         * \param [in] shortcut : 快捷键文本，空串时不显示快捷键
         * \param [in] queryEnable : 可用查询，为空时该项保持可用
         * \param [in] queryCheck : 勾选查询；为空指针传入创建流程时勾选状态固定为 false
         * \param [in] callback : 点击回调；为空时点击改为发送 kEvtMenuItemClicked
         * \param [in] parent : 父控件，可以为 nullptr
         * \param [in] icon : 图标纹理，默认 nullptr；本类 onGUI 不绘制它
         * \return 调用成功返回 T3D_OK
         */
        TResult create(uint32_t id, const String &title, const String &shortcut, const ImMenuItemQueryCallback &queryEnable, const ImMenuItemQueryCallback &queryCheck, const ImMenuItemClickedCallback &callback, ImWidget *parent, ImTextureID icon = nullptr);

        /**
         * \brief 创建不带点击回调的可勾选菜单项，点击时发送 kEvtMenuItemClicked
         * \param [in] id : 菜单项 ID
         * \param [in] title : 显示标题，写入控件名
         * \param [in] shortcut : 快捷键文本，空串时不显示快捷键
         * \param [in] queryEnable : 可用查询，为空时该项保持可用
         * \param [in] queryCheck : 勾选查询
         * \param [in] parent : 父控件，可以为 nullptr
         * \param [in] icon : 图标纹理，默认 nullptr；本类 onGUI 不绘制它
         * \return 调用成功返回 T3D_OK
         */
        TResult create(uint32_t id, const String &title, const String &shortcut, const ImMenuItemQueryCallback &queryEnable, const ImMenuItemQueryCallback &queryCheck, ImWidget *parent, ImTextureID icon = nullptr);

    protected:
        /**
         * \brief 先完成可点击项创建，再读取勾选查询
         * \param [in] id : 控件 ID
         * \param [in] name : 控件名
         * \param [in] parent : 父控件
         * \param [in] argc : 可变参数个数，断言至少为 5
         * \param [in,out] args : 前四个由基类消费；随后是 ImMenuItemQueryCallback 指针，非空时拷贝到 mQueryCheck
         * \return 基类创建失败时返回其错误码，否则返回 T3D_OK
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;

        /**
         * \brief 转调基类 onGUIBegin
         * \return 返回 ImWidget::onGUIBegin 的结果；基类压入 ImGui ID 并返回 true
         */
        bool onGUIBegin() override;

        /**
         * \brief 按勾选查询绘制 MenuItem，激活时走点击回调或发送事件
         * \remarks 不绘制图标。可用查询为空时该项可用。mQueryCheck 为空时勾选状态传 false。快捷键为空串时不传快捷键文本
         */
        void onGUI() override;

        /**
         * \brief 转调基类 onGUIEnd，基类弹出 ImGui ID
         */
        void onGUIEnd() override;

    protected:
        ImMenuItemQueryCallback mQueryCheck {nullptr};
    };

    /**
     * \brief 菜单分隔符，绘制时调用 ImGui::Separator
     */
    class TINYIMGUI_API ImMenuSeparator : public ImMenuItem
    {
    public:
        /// 析构；当前不释放额外资源
        ~ImMenuSeparator() override;

        /// 返回 Type::kSeparator
        Type getType() const override;

    protected:
        /**
         * \brief 转调 ImMenuItem::onGUIBegin
         * \return 返回 ImWidget::onGUIBegin 的结果；基类压入 ImGui ID 并返回 true
         */
        bool onGUIBegin() override;

        /// 绘制 ImGui 分隔线
        void onGUI() override;

        /**
         * \brief 转调 ImMenuItem::onGUIEnd，基类弹出 ImGui ID
         */
        void onGUIEnd() override;
    };

    using ImMenu = ImMenuItemPopup;
#else

    #define IM_MENU_ITEM_DATA(type, menuID, title, shortcut, icon_name, query_enabled, query_checked, clicked) \
        ImMenuItem::addToPool((type), (menuID), (title), (shortcut), (query_enabled), (query_checked), (clicked), (icon_name));

    #define IM_MENU_COMMAND_DATA(type, menuID, commandID, title, icon_name, query_checked) \
        ImMenuItem::addCommandToPool((type), (menuID), (commandID), (title), (query_checked), (icon_name));

    #define IM_MENU_COMMAND_DATA_DYNAMIC(type, menuID, commandID, title, icon_name, query_checked, query_title) \
        ImMenuItem::addCommandToPool((type), (menuID), (commandID), (title), (query_checked), (icon_name), (query_title));

    #define IM_MENU_BEGIN(menubar) \
        { \
            ImWidget *parent = menubar;
    
    #define IM_MENU_POPUP_BEGIN(menuID) \
            { \
                ImMenuItemPopup *item = new ImMenuItemPopup(); \
                TResult rt = item->create(menuID, #menuID, parent); \
                T3D_ASSERT(T3D_SUCCEEDED(rt)); \
                ImWidget *parent = item;

    #define IM_MENU_POPUP_END() \
            }

    #define IM_MENU_ITEM(menuID) \
            { \
                ImMenuItem *item = new ImMenuItem(); \
                TResult rt = item->create(menuID, #menuID, parent); \
                T3D_ASSERT(T3D_SUCCEEDED(rt)); \
            }

    #define IM_MENU_ITEM_WITH_CONTEXT(menuID, contextWindowID) \
            { \
                ImMenuItem *item = new ImMenuItem(); \
                item->setContextWindowID(contextWindowID); \
                TResult rt = item->create(menuID, #menuID, parent); \
                T3D_ASSERT(T3D_SUCCEEDED(rt)); \
            }

    #define IM_MENU_CHECK(menuID) \
            { \
                ImMenuItemCheck *item = new ImMenuItemCheck(); \
                TResult rt = item->create(menuID, #menuID, parent); \
                T3D_ASSERT(T3D_SUCCEEDED(rt)); \
            }

    #define IM_MENU_CHECK_WITH_CONTEXT(menuID, contextWindowID) \
            { \
                ImMenuItemCheck *item = new ImMenuItemCheck(); \
                item->setContextWindowID(contextWindowID); \
                TResult rt = item->create(menuID, #menuID, parent); \
                T3D_ASSERT(T3D_SUCCEEDED(rt)); \
            }

    #define IM_MENU_SEPARATOR() \
            { \
                ImMenuItemSeparator *item = new ImMenuItemSeparator(); \
                TResult rt = item->create(ID_MENU_SEPARATOR, "##MenuSeparator", parent); \
                T3D_ASSERT(T3D_SUCCEEDED(rt)); \
            }

    #define IM_MENU_END() \
        }
    
    using EventParamMenuItem = EventParamT1<class ImWidget*>;
    using ImMenuItemClickedCallback = TFunction<void(ImWidget*)>;
    using ImMenuItemQueryCallback = TFunction<bool(ImWidget*)>;
    using ImMenuItemTitleCallback = TFunction<String(ImWidget*)>;
    
    /**
     * \brief 静态菜单池中一条菜单数据的种类
     */
    enum class ImMenuItemType : uint32_t
    {
        /// 数值为 0；ImMenuItemData::type 的缺省值是 kNormal，不是本值
        kInvalid = 0,
        /// 普通菜单项，由 ImMenuItem::onGUI 绘制
        kNormal,
        /// 弹出子菜单，由 ImMenuItemPopup 绘制
        kPopup,
        /// 可勾选菜单项，由 ImMenuItemCheck::onGUI 绘制
        kCheck,
        /// 分隔符，由 ImMenuItemSeparator::onGUI 绘制
        kSeparator,
    };

    /**
     * \brief 按菜单 ID 放在静态池中的标题、快捷键、查询、点击回调与图标
     */
    struct ImMenuItemData
    {
        /**
         * \brief 保存菜单数据；iconName 非空时立即加载纹理
         * \param [in] _type : 菜单项种类
         * \param [in] _menuID : 菜单 ID
         * \param [in] _title : 显示标题
         * \param [in] _shortcut : 快捷键文本
         * \param [in] _queryEnable : 可用查询，为空时绘制时该项可用
         * \param [in] _queryCheck : 勾选查询，仅勾选菜单项绘制时使用
         * \param [in] _clicked : 点击回调，为空时点击改为发送 kEvtMenuItemClicked
         * \param [in] iconName : 图标路径；空串则 icon 保持 nullptr，非空时调用 loadTexture，不另行判断加载结果
         */
        ImMenuItemData(ImMenuItemType _type, uint32_t _menuID, const String &_title, const String &_shortcut, const ImMenuItemQueryCallback &_queryEnable, const ImMenuItemQueryCallback &_queryCheck, const ImMenuItemClickedCallback &_clicked, const String &iconName, ImCommandID _commandID = ImCommandID::kNone, const ImMenuItemTitleCallback &_queryTitle = nullptr);

        /**
         * \brief 图标非空时卸载纹理并置空
         */
        ~ImMenuItemData();

        ImMenuItemType type {ImMenuItemType::kNormal};
        uint32_t menuID {0};
        ImCommandID commandID {ImCommandID::kNone};
        ImTextureID icon {nullptr};
        String title {};
        String shortcut {};
        ImMenuItemQueryCallback queryEnable {nullptr};
        ImMenuItemQueryCallback queryCheck {nullptr};
        ImMenuItemClickedCallback clicked {nullptr};
        ImMenuItemTitleCallback queryTitle {nullptr};
    };

    /**
     * \brief 从静态池取数据并绘制普通菜单项
     * \remarks 本分支中 ImMenu 是本类的别名。创建时 onCreate 用控件 ID 查找池，找不到则创建失败
     */
    class TINYIMGUI_API ImMenuItem : public ImWidget, public EventHandler
    {
    public:
        /**
         * \brief 按 menuID 把菜单数据放入静态池
         * \param [in] type : 菜单项种类
         * \param [in] menuID : 池的键，也是控件创建时使用的 ID
         * \param [in] title : 显示标题
         * \param [in] shortcut : 快捷键文本（仅在 commandID == kNone 时使用）
         * \param [in] queryEnable : 可用查询，为空时该项保持可用（仅在 commandID == kNone 时使用）
         * \param [in] queryCheck : 勾选查询
         * \param [in] clicked : 点击回调，为空时点击改为发送 kEvtMenuItemClicked（仅在 commandID == kNone 时使用）
         * \param [in] iconName : 图标路径；非空时在 ImMenuItemData 构造中加载
         * \param [in] commandID : 可选关联命令 ID；非 kNone 时启用、快捷键展示和派发全部走 ImShortcutManager
         * \remarks 键已存在时若 commandID 不同则报错并拒绝覆盖
         */
        static void addToPool(ImMenuItemType type, uint32_t menuID, const String &title, const String &shortcut, const ImMenuItemQueryCallback &queryEnable, const ImMenuItemQueryCallback &queryCheck, const ImMenuItemClickedCallback &clicked, const String &iconName, ImCommandID commandID = ImCommandID::kNone, const ImMenuItemTitleCallback &queryTitle = nullptr);

        /**
         * \brief 按 menuID 把关联命令的菜单数据放入静态池；拒绝 commandID == ImCommandID::kNone
         */
        static void addCommandToPool(ImMenuItemType type, uint32_t menuID, ImCommandID commandID, const String &title, const ImMenuItemQueryCallback &queryCheck, const String &iconName, const ImMenuItemTitleCallback &queryTitle = nullptr);

        /// 清空静态池；其中 ImMenuItemData 析构时卸载已加载图标
        static void GC();

        /// 默认构造，不访问静态池
        ImMenuItem();

        /// 析构；不从静态池移除数据，也不卸载图标
        ~ImMenuItem() override;

        /// 返回 WidgetType::kMenuItem
        WidgetType getWidgetType() const override { return WidgetType::kMenuItem; }

        /// 设置本菜单项实例关联的面板上下文 ID（0 表示全局）
        void setContextWindowID(uint32_t windowID) { mContextWindowID = windowID; }

        /// 返回本菜单项实例关联的面板上下文 ID
        uint32_t getContextWindowID() const { return mContextWindowID; }

    protected:
        /**
         * \brief 用本控件 ID 在静态池中查找菜单数据并保存迭代器
         * \return 找到返回 T3D_OK；池中无此 ID 时返回 T3D_ERR_NOT_FOUND
         */
        TResult onCreate() override;

        /**
         * \brief 按池中数据绘制可选图标与 MenuItem，按 commandID 分流到命令管理器或旧回调路径
         */
        void onGUI() override;

    protected:
        using ImMenuItemsPool = TUnorderedMap<uint32_t, ImMenuItemData>;

        static ImMenuItemsPool msMenuItemsPool;

        uint32_t mMenuID {0};
        uint32_t mContextWindowID {0};
        ImMenuItemsPool::iterator mItr {};
    };

    /**
     * \brief 按池中标题绘制弹出子菜单
     * \remarks 仍依赖 ImMenuItem::onCreate 在池中找到本控件 ID。onGUI 为空
     */
    class TINYIMGUI_API ImMenuItemPopup : public ImMenuItem
    {
    protected:
        /**
         * \brief 按池中标题与可用查询调用 ImGui::BeginMenu
         * \return 菜单展开时返回 true；未展开时弹出本次压入的控件 ID 并返回 false
         * \remarks 查询为空时菜单可用。返回 false 时基类 update 不会调用 onGUIEnd，因此此处自行 PopWidgetID
         */
        bool onGUIBegin() override;

        /// 弹出菜单自身不绘制内容
        void onGUI() override;

        /**
         * \brief 调用 ImGui::EndMenu 并 PopWidgetID
         */
        void onGUIEnd() override;
    };

    /**
     * \brief 按池中勾选查询绘制可勾选菜单项
     * \note 不绘制池中的图标
     */
    class TINYIMGUI_API ImMenuItemCheck : public ImMenuItem
    {
    protected:
        /**
         * \brief 按池中标题、快捷键、可用与勾选状态绘制 MenuItem
         * \remarks 可用查询为空时该项可用。勾选查询为空时勾选状态为 false。激活时走点击回调，回调为空则发送 kEvtMenuItemClicked
         */
        void onGUI() override;
    };

    /**
     * \brief 菜单分隔符
     * \remarks 创建时仍走 ImMenuItem::onCreate，池中须已有对应 ID；绘制只调用 ImGui::Separator
     */
    class TINYIMGUI_API ImMenuItemSeparator : public ImMenuItem
    {
    protected:
        /// 绘制 ImGui 分隔线
        void onGUI() override;
    };

    using ImMenu = ImMenuItem;
#endif

    /**
     * \brief 主菜单栏；onGUIBegin 打开 ImGui 主菜单栏，子菜单由子控件绘制
     */
    class TINYIMGUI_API ImMenuBar : public ImWidget
    {
    public:
        /// 析构；当前不释放额外资源
        ~ImMenuBar() override;

        /// 返回 WidgetType::kMenuBar
        WidgetType getWidgetType() const override { return WidgetType::kMenuBar; }

#if defined (USE_LEGACY_MENU)
        /**
         * \brief 把已创建的菜单加为子控件
         * \param [in] menu : 要加入的菜单
         * \return addChild 成功返回 T3D_OK，失败返回 IM_ERR_FAIL
         */
        TResult addMenu(ImMenu *menu);

        /**
         * \brief 创建不带可用查询的弹出菜单并挂到本菜单栏
         * \param [in] id : 菜单 ID
         * \param [in] name : 显示标题
         * \param [in] icon : 图标纹理，默认 nullptr
         * \return 成功返回新建菜单；create 失败时删除对象并返回 nullptr
         */
        ImMenu *addMenu(uint32_t id, const String &name, ImTextureID icon = nullptr);
#endif

    protected:
        /**
         * \brief 调用 ImGui::BeginMainMenuBar
         * \return 主菜单栏打开时返回 true；未打开时弹出本次压入的控件 ID 并返回 false
         * \remarks 返回 false 时基类 update 不会调用 onGUIEnd，因此此处自行 PopWidgetID
         */
        bool onGUIBegin() override;

        /// 菜单栏自身不绘制内容
        void onGUI() override;

        /**
         * \brief 结束主菜单栏并弹出控件 ID
         */
        void onGUIEnd() override;
    };
    
}
