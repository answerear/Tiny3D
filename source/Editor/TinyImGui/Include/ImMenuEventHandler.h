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
#include "ImMenu.h"


namespace Tiny3D
{
    #define ON_MENU_ITEM(item_id, func) registerMenuEvent(item_id, func)
    #define ON_MENU_ITEM_MEMBER(item_id, func) ON_MENU_ITEM(item_id, std::bind(&func, this, std::placeholders::_1, std::placeholders::_2))

    #define ON_MENU_ITEM_QUERY(item_id, func) setMenuItemQueryEnabledHandle(item_id, func)
    #define ON_MENU_ITEM_QUERY_MEMBER(item_id, func) ON_MENU_ITEM_QUERY(item_id, std::bind(&func, this, std::placeholders::_1, std::placeholders::_2))

    #define IM_MENU_ITEM_DEFAULT_QUERY_ENABLED()    std::bind(&ImMenuEventManager::onQueryEnabled, ImMenuEventManager::getInstancePtr(), std::placeholders::_1)
    #define IM_MENU_ITEM_DEFAULT_QUERY_CHECKED()    std::bind(&ImMenuEventManager::onQueryChecked, ImMenuEventManager::getInstancePtr(), std::placeholders::_1)

    #define IM_MENU_ITEM_DATA_DEFAULT(type, menuID, title, shortcut, icon_name) \
        IM_MENU_ITEM_DATA(type, menuID, title, shortcut, icon_name, IM_MENU_ITEM_DEFAULT_QUERY_ENABLED(), IM_MENU_ITEM_DEFAULT_QUERY_CHECKED(), nullptr)
    
    using ImMenuEventHandle = TFunction<bool(uint32_t, ImWidget*)>;
    using ImMenuQueryHandle = TFunction<bool(uint32_t, ImWidget*)>;
    
    /**
     * \brief 向 ImMenuEventManager 登记菜单点击与可用、勾选查询的入口
     * \remarks 析构时按所属者成组移除本对象登记的点击、可用查询与勾选查询回调
     */
    class TINYIMGUI_API ImMenuEventHandler
    {
    public:
        /// 析构时调用 unregisterAllMenuEvents
        virtual ~ImMenuEventHandler();

    protected:
        /**
         * \brief 为本对象登记指定菜单 ID 的点击处理
         * \param [in] menuID : 菜单项 ID
         * \param [in] handle : 点击回调，参数为菜单 ID 与从事件发送者解析出的控件
         * \return 调用成功返回 T3D_OK
         * \remarks 转调管理器；同一 menuID 与本对象可以登记多次
         */
        TResult registerMenuEvent(uint32_t menuID, const ImMenuEventHandle &handle);

        /**
         * \brief 移除本对象在指定菜单 ID 下的全部点击与查询回调
         * \param [in] menuID : 菜单项 ID
         * \return 移除了任意回调或该 ID 存在登记表时返回 T3D_OK；均不存在时返回 T3D_ERR_NOT_FOUND
         */
        TResult unregisterMenuEvent(uint32_t menuID);

        /// 从所有菜单 ID 的点击表、可用查询表与勾选查询表中成组移除本对象
        void unregisterAllMenuEvents();

        /**
         * \brief 登记菜单项可用状态查询（并记录所属者以便成组注销）
         * \param [in] menuID : 菜单项 ID
         * \param [in] handle : 查询回调，参数为菜单 ID 与菜单控件
         * \return 调用成功返回 T3D_OK
         * \remarks 该 ID 已有查询时会覆盖原回调，避免窗口重建后残留旧实例回调
         */
        TResult setMenuItemQueryEnabledHandle(uint32_t menuID, const ImMenuQueryHandle &handle);

        /**
         * \brief 登记菜单项勾选状态查询（并记录所属者以便成组注销）
         * \param [in] menuID : 菜单项 ID
         * \param [in] handle : 查询回调，参数为菜单 ID 与菜单控件
         * \return 调用成功返回 T3D_OK
         * \remarks 该 ID 已有查询时会覆盖原回调，避免窗口重建后残留旧实例回调
         */
        TResult setMenuItemQueryCheckedHandle(uint32_t menuID, const ImMenuQueryHandle &handle);
    };

    /**
     * \brief 菜单事件单例：按菜单 ID 分发点击，并回答可用与勾选查询
     */
    class TINYIMGUI_API ImMenuEventManager
        : public EventHandler
        , public Singleton<ImMenuEventManager>
    {
        friend class ImMenuEventHandler;

    public:
        /// 构造单例，并监听 kEvtMenuItemClicked
        ImMenuEventManager();

        /// 析构时调用 unregisterAllEvent，注销本对象的事件监听
        ~ImMenuEventManager() override;

        /**
         * \brief 登记菜单项可用状态查询（无所属者版本）
         * \param [in] menuID : 菜单项 ID
         * \param [in] handle : 查询回调
         * \return 调用成功返回 T3D_OK
         * \remarks 该 ID 已存在时会覆盖原回调
         */
        TResult setMenuItemQueryEnabledHandle(uint32_t menuID, const ImMenuQueryHandle &handle);

        /**
         * \brief 登记菜单项勾选状态查询（无所属者版本）
         * \param [in] menuID : 菜单项 ID
         * \param [in] handle : 查询回调
         * \return 调用成功返回 T3D_OK
         * \remarks 该 ID 已存在时会覆盖原回调
         */
        TResult setMenuItemQueryCheckedHandle(uint32_t menuID, const ImMenuQueryHandle &handle);

        /**
         * \brief 查询菜单项当前是否可用
         * \param [in] menuItem : 菜单控件，须非空；用其 getID 查找查询回调
         * \return 已登记时返回回调结果，否则返回 true；menuItem 为空时返回 false
         */
        bool onQueryEnabled(ImWidget *menuItem);

        /**
         * \brief 查询菜单项当前是否勾选
         * \param [in] menuItem : 菜单控件，须非空；用其 getID 查找查询回调
         * \return 已登记时返回回调结果，否则返回 false
         */
        bool onQueryChecked(ImWidget *menuItem);

        /**
         * \brief 检查指定 menuID 是否存在已登记的点击处理器
         */
        bool hasMenuItemHandler(uint32_t menuID) const;

        /**
         * \brief 按 menuID 查询旧处理器是否可用（不依赖 ImWidget* 指针）
         * \return 未登记点击处理器返回 false；已登记启用查询则返回其结果，否则返回 true
         */
        bool isMenuItemEnabled(uint32_t menuID) const;

        /**
         * \brief 按 menuID 触发旧点击处理器（不依赖 ImWidget* 指针）
         * \return 已找到并派发返回 true；无处理器返回 false
         */
        bool triggerMenuItem(uint32_t menuID);

    protected:
        /// 登记菜单项可用状态查询（带所属者，便于成组注销）
        TResult setMenuItemQueryEnabledHandle(uint32_t menuID, ImMenuEventHandler *owner, const ImMenuQueryHandle &handle);

        /// 登记菜单项勾选状态查询（带所属者，便于成组注销）
        TResult setMenuItemQueryCheckedHandle(uint32_t menuID, ImMenuEventHandler *owner, const ImMenuQueryHandle &handle);

        /**
         * \brief 把点击回调登记到指定菜单 ID 下
         * \param [in] menuID : 菜单项 ID；尚无记录时新建内层表
         * \param [in] handler : 处理对象，作为内层 multimap 的键，本函数不校验空指针
         * \param [in] handle : 点击回调
         * \return 调用成功返回 T3D_OK
         * \remarks 同一 handler 对同一 menuID 可以 emplace 多次
         */
        TResult registerMenuEvent(uint32_t menuID, ImMenuEventHandler *handler, const ImMenuEventHandle &handle);

        /**
         * \brief 删除指定菜单 ID 下属于该 handler 的全部点击与查询回调
         * \param [in] menuID : 菜单项 ID
         * \param [in] handler : 要移除的处理对象
         * \return menuID 存在时返回 T3D_OK，即使该 handler 没有记录；menuID 不存在时返回 T3D_ERR_NOT_FOUND
         */
        TResult unregisterMenuEvent(uint32_t menuID, ImMenuEventHandler *handler);

        /**
         * \brief 从全部菜单 ID 的点击表、可用查询表与勾选查询表中成组删除该 handler
         * \param [in] handler : 要移除的处理对象
         * \return 调用成功返回 T3D_OK
         */
        TResult unregisterMenuEventHandler(ImMenuEventHandler *handler);

        /**
         * \brief 响应 kEvtMenuItemClicked，调用该菜单 ID 下已登记的点击回调
         * \param [in] param : 须为 EventParamMenuItem 且 arg1 非空，菜单 ID 取自 arg1->getID()
         * \param [in] sender : 传给 EventManager::getEventHandler；查找失败时回调收到的控件指针为 nullptr
         * \return 没有回调时返回 true；否则对各回调返回值做与运算，任一为 false 则返回 false
         */
        bool onHandleMenuItem(EventParam *param, TINSTANCE sender);

    protected:
        struct QueryEntry
        {
            ImMenuEventHandler *owner {nullptr};
            ImMenuQueryHandle   handle {nullptr};
        };

        using ImMenuItemHandles = TUnorderedMultimap<ImMenuEventHandler*, ImMenuEventHandle>;        
        using ImMenuItemHandlers = TUnorderedMultimap<uint32_t, ImMenuItemHandles>;

        using ImMenuItemQueryHandles = TUnorderedMap<uint32_t, QueryEntry>;

        /// menuID 到「处理对象 → 点击回调」的 multimap
        ImMenuItemHandlers mMenuItemHandlers {};

        /// menuID 到可用状态查询（记录所属者，随 handler 成组注销）
        ImMenuItemQueryHandles mMenuItemQueryEnabledHandles {};

        /// menuID 到勾选状态查询（记录所属者，随 handler 成组注销）
        ImMenuItemQueryHandles mMenuItemQueryCheckedHandles {};
    };
}
