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

#ifndef __T3D_EVENT_PARAM_H__
#define __T3D_EVENT_PARAM_H__


#include "T3DEventPrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief 事件参数基类。派生类实现 clone，供队列保存另一份参数对象
     * \remarks EventManager 在 postEvent，以及暂停期间的 sendEvent 里调用 clone，
     *          把返回指针放进队列或 mEventCache。dispatchEvent 处理完队列项后 delete 那份指针；
     *          resumeDispatching(true) 对已经派发的缓存项也会 delete。
     *          clearEventQueue 会 delete 两条队列中的指针，不释放 mEventCache。
     */
    class T3D_FRAMEWORK_API EventParam : public Allocator
    {
        T3D_DECLARE_INTERFACE(EventParam);

    public:
        /**
         * \brief 分配并返回一份参数副本
         * \return 派生类返回的新对象指针。本声明不规定空指针
         * \remarks 模板派生类按各参数成员的拷贝构造新对象，不再沿指针成员继续复制所指对象。
         */
        virtual EventParam *clone() = 0;
    };

    /**
     * \brief 携带 1 个参数的 EventParam
     * \tparam T1 : 按值保存的参数类型。构造与 clone 都复制该值
     */
    template <typename T1>
    class EventParamT1 : public EventParam
    {
    public:
        /// 默认构造。arg1 使用类内初始值做值初始化
        EventParamT1() = default;
        
        /**
         * \brief 用 a1 的副本初始化 arg1
         * \param [in] a1 : 按值传入，再用于初始化 arg1
         */
        EventParamT1(T1 a1) : arg1(a1) {}

        /**
         * \brief 用 arg1 的副本构造一个新的 EventParamT1
         * \return T3D_NEW 得到的对象，静态类型为 EventParam*。所有权归调用方
         */
        EventParam *clone() override { return T3D_NEW EventParamT1(arg1); }
        
        /// 构造时写入的参数，默认值初始化
        T1 arg1 {};
    };

    /**
     * \brief 携带 2 个参数的 EventParam
     * \tparam T1 : 按值保存的第 1 个参数类型。构造与 clone 都复制该值
     * \tparam T2 : 按值保存的第 2 个参数类型。构造与 clone 都复制该值
     */
    template <typename T1, typename T2>
    class EventParamT2 : public EventParam
    {
    public:
        /// 默认构造。arg1、arg2 使用类内初始值做值初始化
        EventParamT2() = default;
        
        /**
         * \brief 用两个参数的副本分别初始化 arg1、arg2
         * \param [in] a1 : 按值传入，再用于初始化 arg1
         * \param [in] a2 : 按值传入，再用于初始化 arg2
         */
        EventParamT2(T1 a1, T2 a2) : arg1(a1), arg2(a2) {}

        /**
         * \brief 用 arg1、arg2 的副本构造一个新的 EventParamT2
         * \return T3D_NEW 得到的对象，静态类型为 EventParam*。所有权归调用方
         */
        EventParam *clone() override { return T3D_NEW EventParamT2(arg1, arg2); }
        
        /// 构造时写入的第 1 个参数，默认值初始化
        T1 arg1 {};
        /// 构造时写入的第 2 个参数，默认值初始化
        T2 arg2 {};
    };


    /**
     * \brief 携带 3 个参数的 EventParam
     * \tparam T1 : 按值保存的第 1 个参数类型。构造与 clone 都复制该值
     * \tparam T2 : 按值保存的第 2 个参数类型。构造与 clone 都复制该值
     * \tparam T3 : 按值保存的第 3 个参数类型。构造与 clone 都复制该值
     */
    template <typename T1, typename T2, typename T3>
    class EventParamT3 : public EventParam
    {
    public:
        /// 默认构造。arg1、arg2、arg3 使用类内初始值做值初始化
        EventParamT3() = default;
        
        /**
         * \brief 用三个参数的副本分别初始化 arg1、arg2、arg3
         * \param [in] a1 : 按值传入，再用于初始化 arg1
         * \param [in] a2 : 按值传入，再用于初始化 arg2
         * \param [in] a3 : 按值传入，再用于初始化 arg3
         */
        EventParamT3(T1 a1, T2 a2, T3 a3) : arg1(a1), arg2(a2), arg3(a3) {}

        /**
         * \brief 用 arg1、arg2、arg3 的副本构造一个新的 EventParamT3
         * \return T3D_NEW 得到的对象，静态类型为 EventParam*。所有权归调用方
         */
        EventParam *clone() override { return T3D_NEW EventParamT3(arg1, arg2, arg3); }
        
        /// 构造时写入的第 1 个参数，默认值初始化
        T1 arg1 {};
        /// 构造时写入的第 2 个参数，默认值初始化
        T2 arg2 {};
        /// 构造时写入的第 3 个参数，默认值初始化
        T3 arg3 {};
    };

    /**
     * \brief 携带 4 个参数的 EventParam
     * \tparam T1 : 按值保存的第 1 个参数类型。构造与 clone 都复制该值
     * \tparam T2 : 按值保存的第 2 个参数类型。构造与 clone 都复制该值
     * \tparam T3 : 按值保存的第 3 个参数类型。构造与 clone 都复制该值
     * \tparam T4 : 按值保存的第 4 个参数类型。构造与 clone 都复制该值
     */
    template <typename T1, typename T2, typename T3, typename T4>
    class EventParamT4 : public EventParam
    {
    public:
        /// 默认构造。arg1、arg2、arg3、arg4 使用类内初始值做值初始化
        EventParamT4() = default;
        
        /**
         * \brief 用四个参数的副本分别初始化 arg1、arg2、arg3、arg4
         * \param [in] a1 : 按值传入，再用于初始化 arg1
         * \param [in] a2 : 按值传入，再用于初始化 arg2
         * \param [in] a3 : 按值传入，再用于初始化 arg3
         * \param [in] a4 : 按值传入，再用于初始化 arg4
         */
        EventParamT4(T1 a1, T2 a2, T3 a3, T4 a4) : arg1(a1), arg2(a2), arg3(a3), arg4(a4) {}

        /**
         * \brief 用 arg1、arg2、arg3、arg4 的副本构造一个新的 EventParamT4
         * \return T3D_NEW 得到的对象，静态类型为 EventParam*。所有权归调用方
         */
        EventParam *clone() override { return T3D_NEW EventParamT4(arg1, arg2, arg3, arg4); }
        
        /// 构造时写入的第 1 个参数，默认值初始化
        T1 arg1 {};
        /// 构造时写入的第 2 个参数，默认值初始化
        T2 arg2 {};
        /// 构造时写入的第 3 个参数，默认值初始化
        T3 arg3 {};
        /// 构造时写入的第 4 个参数，默认值初始化
        T4 arg4 {};
    };
}


#endif  /*__T3D_EVENT_PARAM_H__*/
