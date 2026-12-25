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

#ifndef __T3D_PROCESS_INTERFACE_H__
#define __T3D_PROCESS_INTERFACE_H__


#include "T3DMacro.h"
#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    struct ProcessStartInfo;
    struct ProcessOutput;

    /**
     * \brief 启动外部进程，并等待、终止或读取其退出码
     */
    class IProcess : public Allocator
    {
        T3D_DECLARE_INTERFACE(IProcess);

    public:
        /**
         * \brief 已启动进程的 ID
         * \return 进程 ID
         */
        virtual ulong_t getID() const = 0;

        /**
         * \brief start 时记下的进程名
         * \return 名称引用。尚未 start 时为空串
         */
        virtual const String &getName() const = 0;
        
        /**
         * \brief 启动可执行文件
         * \param [in] exePath : 可执行文件路径
         * \param [in] cmdLine : 附加的命令行参数。可以为空串
         * \return 启动成功返回 T3D_OK，失败返回错误码
         */
        virtual TResult start(const String &exePath, const String &cmdLine) = 0;

        /**
         * \brief 以结构化参数启动受控子进程（不经 Shell、不拼接命令行）
         * \param [in] info : 进程启动配置（UTF-8）
         * \return 启动成功返回 T3D_OK，不支持返回 T3D_ERR_NOT_SUPPORT，失败返回错误码
         */
        virtual TResult start(const ProcessStartInfo &info) = 0;

        /**
         * \brief 非阻塞取走未读的标准输出与标准错误文本
         * \param [out] out : 输出文本与截断标记
         * \return 成功返回 T3D_OK，不支持返回 T3D_ERR_NOT_SUPPORT，失败返回错误码
         */
        virtual TResult takeOutput(ProcessOutput &out) = 0;

        /**
         * \brief 独立脱离启动外部程序，不纳入当前实例生命周期
         * \param [in] exePath : 可执行文件路径或裸命令名（UTF-8）
         * \param [in] args : 参数列表，不含 argv[0]（UTF-8）
         * \param [in] workingDir : 工作目录，空串表示继承（UTF-8）
         * \return 系统确认启动后返回 T3D_OK，不支持返回 T3D_ERR_NOT_SUPPORT，失败返回错误码
         */
        virtual TResult startDetached(const String &exePath,
                                      const TArray<String> &args,
                                      const String &workingDir) = 0;

        /**
         * \brief 等待进程结束
         * \param [in] timeout : 超时时间，单位毫秒。默认 (uint32_t)-1，表示一直等待
         * \return 进程结束返回 T3D_OK；超时返回 T3D_ERR_TIMEOUT；进程未启动时返回错误码
         */
        virtual TResult wait(uint32_t timeout = -1) = 0;

        /**
         * \brief 终止进程，并把 exitCode 作为退出码
         * \param [in] exitCode : 退出码。Windows 传给 TerminateProcess；POSIX 在杀死进程后记入 getExitCode
         * \return 调用成功返回 T3D_OK，失败返回错误码
         */
        virtual TResult terminate(int32_t exitCode) = 0;

        /**
         * \brief 进程退出码
         * \return 已结束进程的退出码
         */
        virtual uint32_t getExitCode() const = 0;
    };
}

#endif  /*__T3D_PROCESS_INTERFACE_H__*/
