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

#ifndef __T3D_WIN32_PROCESS_H__
#define __T3D_WIN32_PROCESS_H__


#include "T3DNoncopyable.h"
#include "Adapter/T3DProcessInterface.h"
#include "Memory/T3DMemory.h"
#include <windows.h>


namespace Tiny3D
{
    /**
     * \brief 基于 Windows CreateProcess 的子进程管理实现
     */
    class Win32Process : public IProcess, public Noncopyable
    {
    public:
        /// 默认构造
        Win32Process();

        /**
         * \brief 析构并关闭非空的主线程句柄和进程句柄（不强制结束仍在运行的子进程）
         */
        ~Win32Process() override;

        /// 获取已启动子进程的进程 ID（未启动时为 0）
        ulong_t getID() const override;

        /// 获取已启动子进程的可执行文件名（从 exePath 解析得出）
        const String &getName() const override;

        /**
         * \brief 创建并启动子进程
         * \param [in] exePath : 可执行文件路径（UTF-8）；拼接命令行时若首字符不是 '"' 会自动加双引号包裹
         * \param [in] cmdList : 命令行参数字符串（UTF-8），非空时以空格拼接在可执行文件路径后
         * \return 调用成功保存进程/线程句柄、进程 ID 与进程名并返回 T3D_OK；CreateProcess 失败返回 T3D_ERR_PROCESS_CREATED
         * \note 内部将路径与命令行转为 ANSI 后调用 CreateProcess，且不检查是否已有未关闭句柄
         */
        TResult start(const String &exePath, const String &cmdList) override;
        TResult start(const ProcessStartInfo &info) override;
        TResult takeOutput(ProcessOutput &out) override;
        TResult startDetached(const String &exePath,
                              const TArray<String> &args,
                              const String &workingDir) override;

        /**
         * \brief 等待子进程结束
         * \param [in] timeout : 等待超时时间，单位：毫秒（传入 (uint32_t)-1 即 INFINITE 时无限等待）
         * \return 进程未创建返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；WaitForSingleObject 返回 WAIT_OBJECT_0 时返回 T3D_OK，否则返回 T3D_ERR_TIMEOUT
         */
        TResult wait(uint32_t timeout) override;

        /**
         * \brief 强制终止子进程并释放句柄
         * \param [in] exitCode : 传递给 TerminateProcess 的退出码
         * \return mProcess 为空直接返回 T3D_OK；TerminateProcess 失败返回 T3D_ERR_PROCESS_TERMINATED；成功关闭主线程与进程句柄并置空后返回 T3D_OK
         */
        TResult terminate(int32_t exitCode) override;

        /**
         * \brief 获取子进程退出码
         * \return mProcess 非空时调用 GetExitCodeProcess 获取退出码；mProcess 为空时返回 (uint32_t)-1
         */
        uint32_t getExitCode() const override;
        
    protected:
        struct ManagedContext;

        void cleanupManagedContext();

        /// 子进程句柄
        HANDLE mProcess {nullptr};
        /// 子进程主线程句柄
        HANDLE mThread {nullptr};
        /// 子进程 ID
        ulong_t mProcessID {0};
        /// 子进程可执行文件名
        String mProcessName {};
        /// 受控子进程上下文（仅新式 start(ProcessStartInfo) 使用，与旧重载隔离）
        ManagedContext *mManaged {nullptr};
    };
}

#endif  /*__T3D_WIN32_PROCESS_H__*/
