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

#ifndef __T3D_EVENT_MANAGER_H__
#define __T3D_EVENT_MANAGER_H__


#include "T3DEventPrerequisites.h"


namespace Tiny3D
{

    /**
     * \brief 事件总线。保存处理对象槽位、按事件 ID 索引的实例集合，以及两条待派发队列
     * \remarks 继承 Singleton。基类构造把 this 登记为当前实例，基类析构把该静态指针置空。
     *          mIsDispatchPaused 为 true 时，sendEvent 与 postEvent 不调用 processEvent，
     *          改为把 clone 出来的事件放进 mEventCache。
     *          mMaxHandlingDuration、mStartHandleTime、mHandlingMode 只在构造时写入，
     *          现有发送与派发函数不读取它们。
     */
    class T3D_FRAMEWORK_API EventManager : public Allocator, public Singleton<EventManager>
    {
        friend class EventHandler;

        /**
         * \brief 队列或缓存中的一条待派发事件。构造时原样保存四个参数，析构不释放 mEventParam
         */
        struct EventItem
        {
            /**
             * \brief 把四个参数写入对应成员
             * \param [in] evid : 保存为 mEventID
             * \param [in] param : 保存为 mEventParam。不检查 nullptr，析构也不释放它
             * \param [in] receiver : 保存为 mReceiver
             * \param [in] sender : 保存为 mSender
             */
            EventItem(EventID evid, EventParam *param,
                TINSTANCE receiver, TINSTANCE sender)
                : mEventID(evid)
                , mEventParam(param)
                , mReceiver(receiver)
                , mSender(sender)
            {}

            /// 构造时保存的事件 ID
            EventID         mEventID;
            /// 构造时保存的参数指针。本结构体不 delete 它
            EventParam      *mEventParam;
            /// 构造时保存的接收者句柄
            TINSTANCE       mReceiver;
            /// 构造时保存的发送者句柄
            TINSTANCE       mSender;
        };

    public:
        /// 定义为 nullptr
        static const TINSTANCE INVALID_INSTANCE;
        /// 定义为 (const TINSTANCE)-1。sendEvent 与 postEvent 据此走广播
        static const TINSTANCE BROADCAST_INSTANCE;
        /// 定义为 (const TINSTANCE)1。sendEvent 与 postEvent 据此走多播
        static const TINSTANCE MULTICAST_INSTANCE;

        /**
         * \brief 队列条数，以及构造函数两个上限参数的默认值
         */
        enum
        {
            /// 值为 2。mEventQueue 的数组长度，dispatchEvent 在这两条队列之间切换
            MAX_EVENT_QUEUE = 2,
            /// 值为 30。只作为 maxHandlingDuration 的默认实参，派发路径不拿它做超时比较
            MAX_HANDLING_DURATION = 30,
            /// 值为 10。只作为 maxCallStacks 的默认实参
            MAX_CALLSTACK_LEVEL = 10,
        };

        /**
         * \brief 构造时保存的处理模式
         * \remarks 只写入 mHandlingMode，并由 getHandlingEventMode 返回。
         *          sendEvent、postEvent、dispatchEvent、resumeDispatching 都不读取它。
         */
        enum HandleEventMode
        {
            /// 显式取值 0。当前派发实现不按此值丢弃事件
            HEM_DISCARD = 0,
            /// 紧接 HEM_DISCARD 的下一个枚举值。当前派发实现不按此值保留事件
            HEM_QUEUE,
        };

        /**
         * \brief 建立 128 个处理对象槽和 maxEvents 长的过滤表，并保存三个上限参数
         * \param [in] maxEvents : mEventFilters 的长度。事件 ID 大于等于该值时，sendEvent、postEvent、registerEvent、unregisterEvent 返回 T3D_ERR_FWK_INVALID_EVID
         * \param [in] maxHandlingDuration : 存入 mMaxHandlingDuration。现有发送与派发实现不读取它
         * \param [in] maxCallStacks : 存入 mMaxCallStackLevel。直接派发、dispatchEvent 与 resumeDispatching(true) 用它比较 mCurrentCallStack
         * \param [in] mode : 存入 mHandlingMode。现有派发路径不按它分支
         * \remarks mEventHandlers 先 reserve(128) 再 resize(128)，空槽为 nullptr。
         *          mEventFilters 先 reserve(maxEvents) 再 resize 为 maxEvents 个空集合。
         *          mCurrentQueue、mCurrentCallStack、mStartHandleTime 为 0，mIsDispatchPaused 为 false。
         */
        EventManager(uint32_t maxEvents, 
            int32_t maxHandlingDuration = MAX_HANDLING_DURATION,
            int32_t maxCallStacks = MAX_CALLSTACK_LEVEL, 
            HandleEventMode mode = HEM_DISCARD);

        /**
         * \brief 清空槽位表，并 delete 两条事件队列里每个 EventItem 的 EventParam
         * \remarks 不 delete 槽位上的 EventHandler，也不释放 mEventCache 里的 EventParam。
         */
        virtual ~EventManager();

        /**
         * \brief 校验事件 ID、接收者与发送者后，立刻按接收者做广播、多播或单播
         * \param [in] evid : 须小于 mEventFilters.size()，否则返回 T3D_ERR_FWK_INVALID_EVID
         * \param [in] param : 传给后续路径。未暂停的广播和多播把同一指针交给每个 processEvent；未暂停的单播把该指针交给目标 processEvent。暂停时各路径调用 param->clone()，此时不能为 nullptr。本函数不释放 param
         * \param [in] receiver : nullptr 时返回 T3D_ERR_FWK_INVALID_RECVER。BROADCAST_INSTANCE 走广播，MULTICAST_INSTANCE 走多播，其它非空句柄走单播
         * \param [in] sender : nullptr 时返回 T3D_ERR_FWK_INVALID_SENDER。不检查它是否已注册
         * \return 校验失败时返回上面的错误码。通过后返回 broadcastEvent、multicastEvent 或 singlecastEvent 的结果，可能为 T3D_OK、T3D_ERR_FWK_NONE_HANDLER、T3D_ERR_FWK_SUSPENDED、T3D_ERR_FWK_CALLSTACK_OVERFLOW。仅未暂停的单播在找到接收者时改为返回 processEvent 的结果
         * \remarks 不读取 mMaxHandlingDuration，不会因处理时长返回 T3D_ERR_FWK_HANDLING_TIMEOVER。
         */
        TResult sendEvent(EventID evid, EventParam *param, TINSTANCE receiver, TINSTANCE sender);

        /**
         * \brief 做与 sendEvent 相同的校验，然后把克隆后的事件放入当前队列或暂停缓存，返回前不调用 processEvent
         * \param [in] evid : 须小于 mEventFilters.size()，否则返回 T3D_ERR_FWK_INVALID_EVID
         * \param [in] param : 各 push 路径都会调用 param->clone()，不能为 nullptr。原始指针不入队，本函数也不释放它
         * \param [in] receiver : nullptr 时返回 T3D_ERR_FWK_INVALID_RECVER。BROADCAST_INSTANCE、MULTICAST_INSTANCE 与其它句柄分别走三条 push 路径
         * \param [in] sender : nullptr 时返回 T3D_ERR_FWK_INVALID_SENDER。不检查它是否已注册
         * \return 校验失败时返回对应错误码。通过后返回 pushBroadcastEvent、pushMulticastEvent 或 pushSinglecastEvent 的结果
         * \remarks 返回 T3D_OK 只说明单播路径已入队，或广播、多播路径至少克隆了一项。不表示接收者一定存在，也不读取 mHandlingMode。
         */
        TResult postEvent(EventID evid, EventParam *param, TINSTANCE receiver, TINSTANCE sender);

        /**
         * \brief 用实例的 slot 与 obj 在槽位表中查找 EventHandler
         * \param [in] instance : nullptr 时直接返回 false。其它句柄会读取其 slot 与 obj
         * \param [out] handler : 仅在查到匹配槽位时被赋值为该 EventHandler。失败时不修改
         * \return slot 不小于 0、下标在表内、且该槽指针等于 obj 时返回 true，否则返回 false
         */
        bool getEventHandler(TINSTANCE instance, EventHandler *&handler);

        /**
         * \brief 检查 handler 是否仍占用其 instance() 所记录的槽位
         * \param [in] handler : nullptr 时返回 false。否则读取 handler->instance() 的 slot 与 obj
         * \return 槽位下标在表内且槽中指针等于 obj 时返回 true，否则返回 false
         * \remarks 确认 handler 非空后直接访问 instance() 的成员，不再判断 instance() 是否为 nullptr。
         */
        bool isValidHandler(EventHandler *handler);

        /**
         * \brief 派发当前队列中已入队的事件。暂停时直接返回
         * \return 暂停、队列为空或队列被取空时返回 T3D_OK。某一项使 mCurrentCallStack 超过 mMaxCallStackLevel 时返回 T3D_ERR_FWK_CALLSTACK_OVERFLOW
         * \remarks 未暂停时先把 mCurrentQueue 改为 (mCurrentQueue + 1) % MAX_EVENT_QUEUE，再处理切换前的那条队列；队列为空也会完成这次切换。
         *          处理过程中新 post 的事件进入另一条队列，本次不取。
         *          每一项先把 mCurrentCallStack 加 1。未超限时，getEventHandler 成功才调用 processEvent 并忽略其返回值，然后把 mCurrentCallStack 减 1；无论是否找到接收者，都 delete 该项的 EventParam 并弹出。
         *          超限时中断循环，当前项及之后的项留在这条队列里，且本次加 1 不会减回。
         *          不读取 mMaxHandlingDuration。
         */
        TResult dispatchEvent();

        /**
         * \brief 把 mIsDispatchPaused 设为 true
         * \remarks 之后 sendEvent 与 postEvent 把克隆事件写入 mEventCache，不再调用 processEvent。本函数不清队列，也不动 mEventCache。
         */
        void pauseDispatching();

        /**
         * \brief 清除暂停标记，并马上派发 mEventCache，或把其中各项移回当前队列
         * \param [in] dispatchImmdiately : true 时遍历缓存并调用 processEvent。false 时把缓存里的 EventItem 原样追加到 mEventQueue[mCurrentQueue]
         * \return dispatchImmdiately 为 false 时返回 T3D_OK。为 true 时，未超过调用栈上限返回 T3D_OK；某一项使 mCurrentCallStack 超过 mMaxCallStackLevel 时返回 T3D_ERR_FWK_CALLSTACK_OVERFLOW
         * \remarks 函数开头就把 mIsDispatchPaused 设为 false。立刻派发时忽略 processEvent 的返回值，不读取 mMaxHandlingDuration。
         *          超限时中断循环且该次加 1 不减回，已处理项的 EventParam 已 delete。循环之后仍执行 mEventCache.clear()，尚未 delete 的 EventParam 不再释放。
         *          移回队列时不 clone、不 delete。
         */
        TResult resumeDispatching(bool dispatchImmdiately);

        /// 返回 mIsDispatchPaused
        bool isPaused() { return mIsDispatchPaused; }

        /// 返回构造时保存的 mMaxHandlingDuration，不修改状态
        int32_t getMaxHandlingDuration() { return mMaxHandlingDuration; }

        /// 返回构造时保存的 mMaxCallStackLevel，不修改状态
        int32_t getMaxCallStackLevel() { return mMaxCallStackLevel; }

        /// 返回构造时保存的 mHandlingMode，不修改状态
        HandleEventMode getHandlingEventMode() { return mHandlingMode; }

    protected:
        /**
         * \brief 占用第一个 nullptr 槽或追加一槽，并 new 出一个 _TINSTANCE
         * \param [in] handler : 写入槽位的指针。不检查 nullptr，也不检查该对象是否已经占槽
         * \return 新分配的句柄。obj 为 handler，slot 为占用的下标。不返回 INVALID_INSTANCE
         * \remarks 返回的 _TINSTANCE 由调用方持有，本函数不释放它。
         */
        TINSTANCE registerHandler(EventHandler *handler);

        /**
         * \brief 槽位上的对象指针与 instance->obj 相同时，把该槽置为 nullptr
         * \param [in] instance : 为 INVALID_INSTANCE 时返回错误。否则读取其 slot 与 obj
         * \return 匹配并清空槽位时返回 T3D_OK。句柄为空或槽位对象与 obj 不一致时返回 T3D_ERR_FWK_INVALID_INSTANCE
         * \remarks 用 slot 直接作下标，不检查范围。不 delete instance，也不改写它指向的内容。
         */
        TResult unregisterHandler(TINSTANCE instance);

        /**
         * \brief 把实例指针插入 evid 对应的过滤集合
         * \param [in] evid : 须小于 mEventFilters.size()
         * \param [in] instance : 须不是 INVALID_INSTANCE。不检查它是否存在于槽位表
         * \return evid 越界返回 T3D_ERR_FWK_INVALID_EVID。instance 为空返回 T3D_ERR_FWK_INVALID_INSTANCE。集合中还没有该指针时返回 T3D_OK，已存在时返回 T3D_ERR_FWK_DUPLICATE_INSTANCE
         */
        TResult registerEvent(EventID evid, TINSTANCE instance);

        /**
         * \brief 从 evid 对应的过滤集合擦除实例指针
         * \param [in] evid : 须小于 mEventFilters.size()
         * \param [in] instance : 须不是 INVALID_INSTANCE。擦除按指针比较
         * \return evid 越界返回 T3D_ERR_FWK_INVALID_EVID。instance 为空返回 T3D_ERR_FWK_INVALID_INSTANCE。这两项通过后，无论原先是否在集合中，都返回 T3D_OK
         */
        TResult unregisterEvent(EventID evid, TINSTANCE instance);

        /**
         * \brief 对两条 mEventQueue 逐项 delete EventParam，然后清空队列
         * \remarks 不清理 mEventCache。
         */
        void clearEventQueue();

    private:
        /**
         * \brief 向槽位表中的每个指针同步派发，或在暂停时为每一项克隆进 mEventCache
         * \param [in] evid : 传给 processEvent 或写入 EventItem。本函数不再检查取值
         * \param [in] param : 未暂停时把同一指针传给每个 processEvent。暂停时对每一项调用 param->clone()，不能为 nullptr
         * \param [in] sender : 作为 processEvent 的发送者，或写入 EventItem
         * \return 暂停且至少写入一项缓存时返回 T3D_ERR_FWK_SUSPENDED。未暂停且 mCurrentCallStack 超限时返回 T3D_ERR_FWK_CALLSTACK_OVERFLOW，且不调用 processEvent。未暂停且至少调用一次 processEvent 时返回 T3D_OK，不采用 processEvent 的返回值。表为空时返回 T3D_ERR_FWK_NONE_HANDLER
         * \remarks 遍历 mEventHandlers 全表，不跳过 nullptr。未暂停时进入前 mCurrentCallStack 加 1，返回前减 1，超限分支也会减回。
         */
        TResult broadcastEvent(EventID evid, EventParam *param,
            TINSTANCE sender);

        /**
         * \brief 向已登记该 evid 且能解析到的实例同步派发，或在暂停时为这些实例克隆进缓存
         * \param [in] evid : 作为 mEventFilters 的下标。sendEvent 已保证不越界
         * \param [in] param : 未暂停时把同一指针传给每个成功目标的 processEvent。暂停时只对 getEventHandler 成功的实例调用 param->clone()
         * \param [in] sender : 作为 processEvent 的发送者，或写入 EventItem
         * \return 暂停且至少写入一项时返回 T3D_ERR_FWK_SUSPENDED。未暂停且调用栈超限时返回 T3D_ERR_FWK_CALLSTACK_OVERFLOW。未暂停且至少调用一次 processEvent 时返回 T3D_OK，忽略 processEvent 的返回值。没有成功目标时返回 T3D_ERR_FWK_NONE_HANDLER
         * \remarks 未暂停时 mCurrentCallStack 加 1，返回前减 1。getEventHandler 失败的实例被跳过。
         */
        TResult multicastEvent(EventID evid, EventParam *param,
            TINSTANCE sender);

        /**
         * \brief 向指定接收者同步派发一次，或在暂停时克隆一条事件进缓存
         * \param [in] evid : 传给 processEvent 或写入 EventItem
         * \param [in] param : 暂停时调用 param->clone()，不能为 nullptr。未暂停时把原指针交给 processEvent
         * \param [in] receiver : 未暂停时传给 getEventHandler。暂停时不解析，直接写入缓存
         * \param [in] sender : 传给 processEvent 或写入 EventItem
         * \return 暂停时返回 T3D_ERR_FWK_SUSPENDED。未暂停且调用栈超限时返回 T3D_ERR_FWK_CALLSTACK_OVERFLOW。未暂停且找不到接收者时返回 T3D_ERR_FWK_NONE_HANDLER。找到接收者时返回 processEvent 的返回值
         * \remarks 未暂停时 mCurrentCallStack 加 1，返回前减 1，超限分支也会减回。
         */
        TResult singlecastEvent(EventID evid, EventParam *param, TINSTANCE receiver, TINSTANCE sender);

        /**
         * \brief 为槽位表每一项克隆 param。暂停时放入 mEventCache，否则放入 mEventQueue[mCurrentQueue]
         * \param [in] evid : 写入每个 EventItem
         * \param [in] param : 每一项都调用 param->clone()，不能为 nullptr
         * \param [in] sender : 写入每个 EventItem
         * \return 至少写入一项时，暂停返回 T3D_ERR_FWK_SUSPENDED，未暂停返回 T3D_OK。表为空时返回 T3D_ERR_FWK_NONE_HANDLER
         * \remarks 不跳过 nullptr。每一项先 param->clone()，再调用该项的 instance()。
         */
        TResult pushBroadcastEvent(EventID evid, EventParam *param, TINSTANCE sender);

        /**
         * \brief 为该 evid 过滤集合中的每个实例克隆 param，并放入缓存或当前队列
         * \param [in] evid : 作为 mEventFilters 的下标
         * \param [in] param : 每个实例都调用 param->clone()，不能为 nullptr
         * \param [in] sender : 写入每个 EventItem
         * \return 集合非空时，暂停返回 T3D_ERR_FWK_SUSPENDED，未暂停返回 T3D_OK。集合为空时返回 T3D_ERR_FWK_NONE_HANDLER
         * \remarks 不调用 getEventHandler，集合中的句柄原样写入 EventItem。
         */
        TResult pushMulticastEvent(EventID evid, EventParam *param, TINSTANCE sender);

        /**
         * \brief 克隆一条单播事件。暂停时放入 mEventCache，否则放入当前队列
         * \param [in] evid : 写入 EventItem
         * \param [in] param : 调用 param->clone()，不能为 nullptr
         * \param [in] receiver : 原样写入 EventItem，不检查能否解析到 EventHandler
         * \param [in] sender : 写入 EventItem
         * \return 暂停时返回 T3D_ERR_FWK_SUSPENDED，否则返回 T3D_OK
         */
        TResult pushSinglecastEvent(EventID evid, EventParam *param, TINSTANCE receiver, TINSTANCE sender);

    private:
        /// 槽位表元素类型，即 EventHandler*
        using HandlerList = TArray<EventHandler*>;
        /// 事件队列元素类型，元素为 EventItem
        using EventList = TList<EventItem>;
        /// 同一事件 ID 下的实例指针集合
        using EventInstSet = TSet<TINSTANCE>;
        /// 以事件 ID 为下标的过滤表
        using EventFilterList = TArray<EventInstSet>;
        /// EventFilterList 的迭代器类型
        using EventFilterListItr = EventFilterList::iterator;

        /// 槽位表。构造时 resize 为 128，空槽为 nullptr，下标即实例的 slot
        HandlerList	mEventHandlers {};
        /// 两条待派发队列。post 写入 mCurrentQueue；dispatchEvent 处理切换前的另一条
        EventList   mEventQueue[MAX_EVENT_QUEUE] {};

        /// 下标为 evid 的实例集合。registerEvent 插入，unregisterEvent 擦除
        EventFilterList	mEventFilters {};

        /// 下一次 post 写入的队列下标。未暂停的 dispatchEvent 会先把它切到另一条
        int32_t         mCurrentQueue {0};
        /// 构造参数 maxHandlingDuration 的保存值。发送与派发路径不读取
        uint32_t        mMaxHandlingDuration {0};
        /// 构造时置 0。当前实现没有其它读写
        int64_t         mStartHandleTime {0};
        /// 构造参数 maxCallStacks 的保存值，用作 mCurrentCallStack 的上限
        uint32_t        mMaxCallStackLevel {0};
        /// 当前嵌套层数。三条直接派发路径加 1 后会减回；dispatchEvent 与 resumeDispatching(true) 的超限分支不减回
        uint32_t        mCurrentCallStack {0};

        /// 构造参数 mode 的保存值。派发路径不读取
        HandleEventMode mHandlingMode {};

        /// pauseDispatching 设为 true，resumeDispatching 设为 false
        bool            mIsDispatchPaused {false};
        /// 暂停期间 sendEvent 与 postEvent 写入的克隆事件
        EventList       mEventCache {};
    };

    /**
     * \brief 展开为 (EventManager::getInstance())，即当前单例引用
     * \remarks Singleton::getInstance 直接解引用静态实例指针。尚未构造 EventManager 时该指针为空。
     */
    #define T3D_EVENT_MGR   (EventManager::getInstance())

    T3D_EXTERN_SINGLETON(EventManager)
}


#endif  /*__T3D_EVENT_MANAGER_H__*/
