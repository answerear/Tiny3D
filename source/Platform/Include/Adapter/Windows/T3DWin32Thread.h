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

#ifndef __T3D_WIN32_THREAD_H__
#define __T3D_WIN32_THREAD_H__


#include "T3DNoncopyable.h"
#include "Adapter/T3DThreadInterface.h"
#include "Memory/T3DMemory.h"
#include <windows.h>


namespace Tiny3D
{
    /**
     * \brief 基于 Win32 线程 API 的 IThread 实现
     */
    class Win32Thread : public IThread, public Noncopyable
    {
    public:
        /// 默认构造
        Win32Thread();

        /**
         * \brief 析构对象并断言线程句柄 mThread 已释放为 nullptr
         * \note 析构不会自动终止或关闭线程句柄，使用方需提前调用 terminate()
         */
        virtual ~Win32Thread() override;

        /**
         * \brief 创建并启动处于初始挂起状态的 Win32 线程
         * \param [in] routine : 线程入口函数，不可为空
         * \param [in] parameter : 传递给入口函数的上下文指针，不可为空
         * \param [in] stackSize : 线程保留栈大小，单位：字节（使用 STACK_SIZE_PARAM_IS_A_RESERVATION 标志）
         * \return 成功返回 T3D_OK；已创建返回 T3D_ERR_THREAD_ALREADY_CREATED；参数为空返回 T3D_ERR_INVALID_PARAM；CreateThread 失败返回 T3D_ERR_THREAD_CREATED
         * \remarks 线程以 CREATE_SUSPENDED 标志创建，需随后调用 resume() 才开始执行
         */
        TResult start(ThreadRoutine routine, void *parameter, uint32_t stackSize) override;

        /**
         * \brief 挂起线程执行（调用 SuspendThread）
         * \return 线程未创建返回 T3D_ERR_THREAD_NOT_CREATED；SuspendThread 返回 (DWORD)-1 返回 T3D_ERR_THREAD_SUSPEND；成功返回 T3D_OK
         */
        TResult suspend() override;

        /**
         * \brief 恢复挂起线程的执行（调用 ResumeThread）
         * \return 线程未创建返回 T3D_ERR_THREAD_NOT_CREATED；ResumeThread 返回 (DWORD)-1 返回 T3D_ERR_THREAD_RESUME；成功返回 T3D_OK
         */
        TResult resume() override;

        /**
         * \brief 请求停止线程、可选等待线程退出并关闭原生线程句柄
         * \param [in] wait : 为 true 时通过 WaitForSingleObject(..., INFINITE) 阻塞等待线程结束
         * \param [in] runnable : 可选的可运行对象指针，非空时先调用其 stop() 方法通知退出
         * \return 线程未创建返回 T3D_ERR_THREAD_NOT_CREATED；否则关闭并置空 mThread 后返回 T3D_OK
         */
        TResult terminate(bool wait, Runnable *runnable) override;

        /**
         * \brief 阻塞等待线程执行结束（调用 WaitForSingleObject(..., INFINITE)）
         * \return 线程未创建返回 T3D_ERR_THREAD_NOT_CREATED；等待完成后返回 T3D_OK
         */
        TResult wait() override;

        /// 获取启动时记录的 Win32 线程 ID（未启动时为 0）
        ulong_t getID() const override;

        /**
         * \brief 通过 GetThreadPriority 查询线程当前优先级
         * \return 映射后的 ThreadPriority 枚举值，未识别的 Win32 优先级回退为 ThreadPriority::kNormal
         */
        ThreadPriority getPriority() const override;

        /**
         * \brief 通过 SetThreadPriority 设置线程优先级
         * \param [in] priority : 目标线程优先级，ThreadPriority::kInherit 将映射为 THREAD_PRIORITY_NORMAL
         */
        void setPriority(ThreadPriority priority) override;

        /// 获取最近一次成功设置的 CPU 亲缘性掩码缓存（默认 0）
        uint64_t getAffinityMask() const override;

        /**
         * \brief 通过 SetThreadAffinityMask 设置线程 CPU 亲缘性掩码
         * \param [in] mask : 目标 CPU 亲缘性位掩码；仅在系统调用返回非 0 时更新 mAffinityMask 缓存
         */
        void setAffinityMask(uint64_t mask) override;
        
    protected:
        /**
         * \brief 将 Win32 线程优先级常量转换为 ThreadPriority 枚举
         * \param [in] priority : Win32 THREAD_PRIORITY_* 常量
         * \return 对应的 ThreadPriority 枚举值，未匹配时返回 ThreadPriority::kNormal
         */
        ThreadPriority fromWin32Priority(int priority) const;

        /**
         * \brief 将 ThreadPriority 枚举转换为 Win32 线程优先级常量
         * \param [in] priority : ThreadPriority 枚举值
         * \return 对应的 Win32 THREAD_PRIORITY_* 常量，kInherit 与未知枚举值返回 THREAD_PRIORITY_NORMAL
         */
        int toWin32Priority(ThreadPriority priority) const;

        /// 原生 Win32 线程句柄
        HANDLE          mThread = nullptr;
        /// 已应用的 CPU 亲缘性掩码缓存
        uint64_t        mAffinityMask = 0;
        /// Win32 线程 ID
        DWORD           mThreadID = 0;
        /// 线程入口回调
        ThreadRoutine   mThreadRoutine = nullptr;
        /// 传递给线程入口回调的参数指针
        void            *mParameter = nullptr;
    };
}

#endif  /*__T3D_WIN32_THREAD_H__*/
