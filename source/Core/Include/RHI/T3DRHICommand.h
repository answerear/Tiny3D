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


#ifndef __T3D_RHI_COMMAND_H__
#define __T3D_RHI_COMMAND_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief RHI 命令抽象基类，由 RHIThread 入队并在渲染线程循环中执行
     */
    class T3D_ENGINE_API RHICommand : public Object
    {
    public:
        /// 默认虚析构
        virtual ~RHICommand() = default;

        /**
         * \brief 执行本命令封装的 RHI 操作
         * \return 返回具体命令执行结果的 TResult
         * \remarks RHIThread::run 依次调用命令队列中的 execute()，不检查其返回值
         */
        virtual TResult execute() = 0;
    };

    /**
     * \brief 将可调用对象及其参数打包为 RHICommand 的模板实现
     * \tparam [in] ACTION : 可调用对象类型，需支持通过 std::apply(mAction, mArgs) 调用并返回 TResult
     * \tparam [in] Args : 绑定到可调用对象的参数类型包
     */
    template<typename ACTION, typename... Args>
    class RHICommandT : public RHICommand
    {
        /// 可调用对象类型别名
        using TAction = ACTION;

    public:
        /**
         * \brief 构造命令对象，转发保存调用参数并拷贝保存可调用对象
         * \param [in] args : 转发并按去引用后值类型存入 mArgs 的参数包
         * \param [in] action : 拷贝存入 mAction、在 execute 时调用的可调用对象
         */
        RHICommandT(Args&&... args, TAction action)
            : mArgs(std::forward<typename std::remove_reference<Args>::type>(args)...)
            , mAction(action)
        {
        }

        /**
         * \brief 通过 std::apply(mAction, mArgs) 执行封装的可调用对象
         * \return 返回 mAction 调用返回的 TResult
         */
        TResult execute() override
        { 
            return std::apply(mAction, mArgs);
        }
        
    private:
        /// 按去引用后值类型存储的调用参数元组
        TTuple<typename std::remove_reference<Args>::type...> mArgs;
        /// 待执行的可调用对象副本
        TAction         mAction;
    };
}


#endif  /*__T3D_RHI_COMMAND_H__*/
