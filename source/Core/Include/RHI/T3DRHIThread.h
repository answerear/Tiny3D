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


#ifndef __T3D_RHI_THREAD_H__
#define __T3D_RHI_THREAD_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "T3DRHICommand.h"
#include <functional>
#include <tuple>


namespace Tiny3D
{
    /**
     * \brief 用双缓冲命令队列执行 RHI 命令的工作线程
     * \remarks 调用方把命令写入入队队列。resume 先清空当前处理队列，再让刚才的入队队列变成处理队列，并唤醒 run。
     *          mIsRunning 为 false 时，enqueue_unique_command 在调用线程里直接执行。
     *          Agent::beginFrame、flushRHICommands 和 stopRenderThread 会调用 resume。
     */
    class T3D_ENGINE_API RHIThread : public Runnable, public Object, public Singleton<RHIThread>
    {
    public:
        /**
         * \brief 分配一个尚未 init 的 RHIThread
         * \return T3D_NEW 构造的对象，包在 RHIThreadPtr 里返回
         */
        static RHIThreadPtr create();

        /**
         * \brief 清空 mCommandLists 里的每条命令链表
         */
        ~RHIThread() override;

        /**
         * \brief 准备两条空命令队列，并把 mIsRunning 设为 true
         * \return 固定返回 true。处理队列下标设为 0，入队下标设为 1
         */
        bool init() override;

        /**
         * \brief 等待 mEvent，执行当前处理队列，再唤醒引擎线程
         * \return 循环结束后返回 T3D_OK
         * \note 每次 wait 返回后若 mIsRunning 为 false 则跳出循环。
         *       否则先调用非空的 mThreadInitCallback 并把它清空，再对处理队列里的每条命令调用 execute，
         *       最后调用 T3D_AGENT.resumeEngineThread()
         */
        TResult run() override;

        /**
         * \brief 让 run 在下一次 wait 返回后退出
         * \note 把 mIsRunning 设为 false，并 trigger mEvent。不直接结束线程
         */
        void stop() final;

        /**
         * \brief Runnable 的退出回调，函数体为空
         */
        void exit() override;

        /**
         * \brief 交换双缓冲队列并唤醒 run
         * \note 先调用 exchange，再 trigger mEvent
         */
        void resume();

        /**
         * \brief 返回运行标志
         * \return mIsRunning。init 设为 true，stop 设为 false
         */
        bool isRunning() const { return mIsRunning; }

        /**
         * \brief 把一条命令追加到当前入队队列
         * \param [in] command : 交给 RHICommandPtr 后放入 mCommandLists[mEnqueueCommandListIdx]。不检查 nullptr
         * \return 固定返回 T3D_OK
         */
        TResult addCommand(RHICommand * command);

        /// run 在执行本批命令之前调用的无参回调。实现里用来在 RHI 线程上做一次性初始化，例如绑定 GL context
        using ThreadInitCallback = std::function<void()>;

        /**
         * \brief 保存 run 在执行命令前调用的回调
         * \param [in] cb : 移入 mThreadInitCallback，覆盖上一次还没被 run 消费的回调
         * \note run 每次被唤醒且仍在运行时，若回调非空就调用一次再置空，然后才执行处理队列。之后再次设置会在下一次唤醒时再调用
         */
        void setThreadInitCallback(ThreadInitCallback cb) { mThreadInitCallback = std::move(cb); }

        /**
         * \brief 从可调用类型抽出参数类型元组 arg_types
         * \tparam [in] T : 函数类型、函数指针、成员函数指针或函数对象
         * \note 主模板只有声明，arg_types 定义在下面的特化里。对不上这些特化的类型无法编译
         */
        template <typename T>
        struct function_traits;

        /// 函数类型。arg_types 为 std::tuple<Args...>
        template <typename R, typename... Args>
        struct function_traits<R(Args...)>
        {
            using arg_types = std::tuple<Args...>;
        };

        /// 函数指针，参数类型与对应的函数类型相同
        template <typename R, typename... Args>
        struct function_traits<R(*)(Args...)> : public function_traits<R(Args...)>
        {};

        /// 函数引用，参数类型与对应的函数类型相同
        template <typename R, typename... Args>
        struct function_traits<R(&)(Args...)> : public function_traits<R(Args...)>
        {};

        /// 非 const 成员函数指针，参数类型不含隐式对象参数
        template <typename R, typename C, typename... Args>
        struct function_traits<R(C::*)(Args...)> : public function_traits<R(Args...)>
        {};

        /// const 成员函数指针，参数类型不含隐式对象参数
        template <typename R, typename C, typename... Args>
        struct function_traits<R(C::*)(Args...) const> : public function_traits<R(Args...)>
        {};

        /// 函数对象。参数类型取自 operator()
        template <typename Lambda>
        struct function_traits : public function_traits<decltype(&Lambda::operator())>
        {};

        /**
         * \brief 把参数元组套进目标模板
         * \tparam [in] Action : 可调用对象类型，原样放在目标模板的第一个参数
         * \tparam [in] Tuple : 参数类型元组
         * \tparam [in] Template : 目标模板，enqueue_unique_command 传入 RHICommandT
         * \note 主模板只有声明，type 定义在 std::tuple 特化里
         */
        template <typename Action, typename Tuple, template <typename...> class Template>
        struct tuple_to_template;

        /// 把 std::tuple<Args...> 展开成 Template<Action, Args...>
        template <typename Action, typename... Args, template <typename...> class Template>
        struct tuple_to_template<Action, std::tuple<Args...>, Template>
        {
            using type = Template<Action, Args...>;
        };

        /**
         * \brief 入队一条命令，或在线程未运行时当场执行
         * \tparam [in] Action : 可调用类型。其参数类型由 function_traits 取出，返回值须能赋给 TResult
         * \tparam [in] Args : 调用处传入的参数类型
         * \param [in] action : 按值保存。线程在运行时放进 RHICommandT，否则在当前线程调用
         * \param [in] args : 按值传入。线程在运行时被移进命令对象，否则直接传给 action
         * \return mIsRunning 为 true 时用 T3D_NEW 构造 RHICommandT 并返回 addCommand 的结果，当前实现为 T3D_OK，action 要等 run 才执行。
         *         mIsRunning 为 false 时返回 action(args...) 的结果
         */
        template<typename Action, typename... Args>
        TResult enqueue_unique_command(Action action, Args... args)
        {
            TResult ret = T3D_OK;

            using arg_types = typename function_traits<Action>::arg_types;
            using command_type = typename tuple_to_template<Action, arg_types, RHICommandT>::type;

            if (isRunning())
            {
                command_type *cmd = T3D_NEW command_type(std::move(args)..., action);
                ret = addCommand(cmd);
            }
            else
            {
                ret = action(args...);
                //ret = std::apply(action, std::make_tuple(args...));
            }

            return ret;
        }

    protected:
        /**
         * \brief 默认构造，不分配命令队列，也不修改 mIsRunning
         */
        RHIThread();

        /**
         * \brief 清空当前处理队列，再把它与入队队列对调
         * \note 先 clear mCommandLists[mHanldeCommandListIdx]，再把 mHanldeCommandListIdx 改成原来的入队下标，
         *       入队下标改为 (新的处理下标 + 1) % kMaxCommandLists。已经执行完的命令要等下一次 exchange 才被清掉
         */
        void exchange();

        /**
         * \brief 命令队列槽位数量
         */
        enum
        {
            /// 双缓冲：一个槽给 run 执行，另一个槽给出入队
            kMaxCommandLists = 2,
        };

        /// run 在此 wait。resume 与 stop 调用 trigger
        Event                           mEvent;

        /// 两条命令链表。下标 mHanldeCommandListIdx 由 run 执行，下标 mEnqueueCommandListIdx 由 addCommand 写入
        TArray<TList<RHICommandPtr>>    mCommandLists {};
        /// run 正在执行的队列下标。init 设为 0，exchange 再改
        int32_t                         mHanldeCommandListIdx {0};
        /// addCommand 写入的队列下标。init 设为 1，exchange 再改
        int32_t                         mEnqueueCommandListIdx {0};
        /// init 设为 true，stop 设为 false。run 在 wait 返回后用它决定是否退出；enqueue_unique_command 用它决定入队还是当场执行
        bool                            mIsRunning {false};
        /// 下一次 run 被唤醒且仍在运行时、执行命令之前调用的回调，调用后置空
        ThreadInitCallback              mThreadInitCallback;
    };

    #define T3D_RHI_THREAD      (RHIThread::getInstance())

    #define ENQUEUE_UNIQUE_COMMAND(ACTION, ...) RHIThread::getInstance().enqueue_unique_command(ACTION, ##__VA_ARGS__)

    // #define ENQUEUE_UNIQUE_COMMAND_RET(RET, ACTION, ...) \
    //     { \
    //         auto lambda = ACTION; \
    //         RET = RHIThread::getInstance().enqueue_unique_command(lambda, ##__VA_ARGS__); \
    //     }
    //
    // #define ENQUEUE_UNIQUE_COMMAND_RETURN(ACTION, ...) \
    //     auto lambda = ACTION; \
    //     return RHIThread::getInstance().enqueue_unique_command(lambda, ##__VA_ARGS__)
    
    T3D_EXTERN_SINGLETON(RHIThread)
}


#endif  /*__T3D_RHI_THREAD_H__*/
