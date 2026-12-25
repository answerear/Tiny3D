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

#ifndef __T3D_POSIX_PROCESS_H__
#define __T3D_POSIX_PROCESS_H__


#include "T3DNoncopyable.h"
#include "Adapter/T3DProcessInterface.h"
#include "Memory/T3DMemory.h"
#include <sys/types.h>


namespace Tiny3D
{
    /**
     * \brief 用 fork/execvp 启动子进程，并用 waitpid 与 SIGKILL 等待或终止
     */
    class PosixProcess : public IProcess, public Noncopyable
    {
    public:
        /// 构造时 mPid 为 -1，mExitCode 为 0，mRunning 为 false
        PosixProcess();

        /// 析构，函数体为空。不等待也不终止子进程
        ~PosixProcess() override;

        /// 返回 (ulong_t)mPid。构造后、start 成功前 mPid 为 -1
        ulong_t getID() const override;

        /// 返回 mName 的引用。start 成功后为 exePath，此前为空串
        const String &getName() const override;

        /**
         * \brief fork 后在子进程中 execvp
         * \param [in] exePath : 可执行文件路径，同时作为 argv[0]，成功后写入 mName
         * \param [in] cmdLine : 按空格拆成后续参数。空片段丢弃，不处理引号。空串则只有 argv[0]
         * \return 调用成功返回 T3D_OK。mRunning 已为 true，或 fork 失败时返回 T3D_ERR_FAIL
         * \remarks fork 成功即返回，不检查子进程里 execvp 是否失败。execvp 返回时子进程 _exit(127)
         */
        TResult start(const String &exePath, const String &cmdLine) override;
        TResult start(const ProcessStartInfo &info) override;
        TResult takeOutput(ProcessOutput &out) override;
        TResult startDetached(const String &exePath,
                              const TArray<String> &args,
                              const String &workingDir) override;

        /**
         * \brief 等待子进程结束并记下退出码
         * \param [in] timeout : 超时毫秒，默认 -1。值为 (uint32_t)-1 时阻塞调用 waitpid
         * \return 未在运行时返回 T3D_ERR_FAIL。有限等待超时返回 T3D_ERR_TIMEOUT，且 mRunning 保持 true。轮询中 waitpid 返回负值时返回 T3D_ERR_FAIL。成功等到结束返回 T3D_OK
         * \remarks 有限等待每 10 毫秒以 WNOHANG 轮询一次。无限等待不检查 waitpid 的返回值，仍按 status 填写退出码。ret 仍为 T3D_OK 时，若 WIFEXITED 则 mExitCode 为 WEXITSTATUS，否则为 (uint32_t)-1，并把 mRunning 置为 false
         */
        TResult wait(uint32_t timeout = -1) override;

        /**
         * \brief 向子进程发送 SIGKILL 并等待其结束
         * \param [in] exitCode : 成功后写入 mExitCode 的值，不取 waitpid 的状态
         * \return 未在运行或 kill 失败时返回 T3D_ERR_FAIL。成功返回 T3D_OK，并把 mRunning 置为 false
         */
        TResult terminate(int32_t exitCode) override;

        /// 返回 mExitCode。构造时为 0；wait 成功后为退出状态或 (uint32_t)-1；terminate 成功后为传入的 exitCode
        uint32_t getExitCode() const override;

    protected:
        pid_t       mPid;
        String      mName;
        uint32_t    mExitCode;
        bool        mRunning;
    };
}


#endif  /*__T3D_POSIX_PROCESS_H__*/
