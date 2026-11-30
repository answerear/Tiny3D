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

#ifndef __T3D_EVENT_HANDLER_H__
#define __T3D_EVENT_HANDLER_H__


#include "T3DEventPrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief 事件回调。参数为事件参数指针与发送者句柄，返回 bool
     * \remarks processEvent 把该 bool 赋给 TResult：true 变为 1，与 T3D_ERR_FAIL 的枚举值相同；false 变为 0，与 T3D_OK 相同。
     */
    using EventHandle = TFunction<bool(EventParam*, TINSTANCE sender)>;
    
    /**
     * \brief 可收发事件的对象。在 EventManager 中占一个实例槽，并用 mEventMap 保存关心的事件回调
     */
    class T3D_FRAMEWORK_API EventHandler
    {
        friend class EventManager;

    public:
        /**
         * \brief 把 mInstance 置为 INVALID_INSTANCE；canAutoRegister 为 true 时向 EventManager 注册自身
         * \param [in] canAutoRegister : 为 true 时调用 EventManager::registerHandler(this) 并保存返回句柄。为 false 时保持空句柄
         * \remarks 为 true 时经 EventManager::getInstance() 注册，调用前须已构造 EventManager。
         */
        EventHandler(bool canAutoRegister = true);

        /**
         * \brief 清空本地事件表，并让 EventManager 解除本对象占用的槽位
         * \remarks 先调用 unregisterAllEvent，再调用 EventManager::unregisterHandler(mInstance)。
         *          不 delete mInstance。同样依赖已经存在的 EventManager 单例。
         */
        virtual ~EventHandler();

        /**
         * \brief 以本对象的 mInstance 为发送者，转调 EventManager::sendEvent
         * \param [in] evid : 原样传给管理器
         * \param [in] param : 原样传给管理器
         * \param [in] receiver : 原样传给管理器
         * \return EventManager::sendEvent 的返回值
         */
        TResult sendEvent(EventID evid, EventParam *param, TINSTANCE receiver);

        /**
         * \brief 以本对象的 mInstance 为发送者，转调 EventManager::postEvent
         * \param [in] evid : 原样传给管理器
         * \param [in] param : 原样传给管理器
         * \param [in] receiver : 原样传给管理器
         * \return EventManager::postEvent 的返回值
         */
        TResult postEvent(EventID evid, EventParam *param, TINSTANCE receiver);

        /**
         * \brief 以 MULTICAST_INSTANCE 为接收者、本对象的 mInstance 为发送者，转调 EventManager::sendEvent
         * \param [in] evid : 原样传给管理器
         * \param [in] param : 原样传给管理器
         * \return EventManager::sendEvent 的返回值
         */
        TResult sendEvent(EventID evid, EventParam *param);

        /**
         * \brief 以 MULTICAST_INSTANCE 为接收者、本对象的 mInstance 为发送者，转调 EventManager::postEvent
         * \param [in] evid : 原样传给管理器
         * \param [in] param : 原样传给管理器
         * \return EventManager::postEvent 的返回值
         */
        TResult postEvent(EventID evid, EventParam *param);

        /// 返回 mInstance。未注册时为 INVALID_INSTANCE
        TINSTANCE instance() const { return mInstance; }

        /**
         * \brief 若 mEventMap 中有 evid，则调用对应回调
         * \param [in] evid : 在 mEventMap 中查找的事件 ID
         * \param [in] param : 找到回调时原样传入。本函数不检查 nullptr，也不释放它
         * \param [in] sender : 找到回调时原样传入
         * \return 没有该 evid 时返回 T3D_OK。有回调时返回其 bool 转成的 TResult：true 为 1（与 T3D_ERR_FAIL 的枚举值相同），false 为 0（与 T3D_OK 相同）
         */
        TResult processEvent(EventID evid, EventParam *param, TINSTANCE sender);

    protected:
        /**
         * \brief mInstance 仍为 INVALID_INSTANCE 时向管理器注册并保存句柄
         * \return 返回 mInstance。已有非空句柄时不重复注册，直接返回原句柄
         */
        TINSTANCE registerHandler();

        /**
         * \brief 调用 EventManager::unregisterHandler(mInstance)；失败时把 mInstance 置为 INVALID_INSTANCE
         * \return 管理器的返回值。成功时不修改 mInstance
         */
        TResult unregisterHandler();

        /**
         * \brief 直接返回 T3D_OK
         * \remarks 函数体内没有注册或过滤操作，也不是虚函数。
         */
        TResult setupEventFilter();

        /**
         * \brief 先让管理器把 mInstance 记入 evid 的过滤集合，成功后再把回调插入 mEventMap
         * \param [in] evid : 传给 EventManager::registerEvent
         * \param [in] handle : 仅当管理器返回 T3D_OK 时用于 mEventMap.emplace
         * \return 管理器失败时原样返回其错误码，且不改 mEventMap。管理器返回 T3D_OK 后，返回值改为 emplace 的 bool：插入新键为 1（与 T3D_ERR_FAIL 的枚举值相同），该 evid 已存在为 0（与 T3D_OK 相同）且不替换原回调
         */
        TResult registerEvent(EventID evid, const EventHandle &handle);

        /**
         * \brief 管理器反注册成功后，从 mEventMap 删除 evid
         * \param [in] evid : 传给 EventManager::unregisterEvent，并在成功时作为本地表的键
         * \return EventManager::unregisterEvent 的返回值。只有该值为 T3D_OK 时才擦除本地表项
         */
        TResult unregisterEvent(EventID evid);

        /**
         * \brief 清空 mEventMap，并对取出的每一项调用 EventManager::unregisterEvent
         * \remarks 不检查管理器返回值。本地表项总会删除。
         */
        void unregisterAllEvent();

    private:
        /// evid 到 EventHandle 的映射
        using EventMap = TMap<uint32_t, EventHandle>;
        
        /// 本对象的实例句柄。构造后可为 INVALID_INSTANCE
        TINSTANCE   mInstance;
        /// registerEvent 插入、unregisterEvent 与 unregisterAllEvent 删除的回调表
        EventMap    mEventMap;
    };
}


#endif  /*__T3D_EVENT_HANDLER_H__*/
