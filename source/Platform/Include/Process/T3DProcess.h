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

#ifndef __T3D_PROCESS_H__
#define __T3D_PROCESS_H__


#include "T3DMacro.h"
#include "T3DNoncopyable.h"
#include "T3DPlatformPrerequisites.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class IProcess;

    /**
     * \brief 受控子进程启动配置（所有文本字段均为 UTF-8）
     */
    struct ProcessStartInfo
    {
        String exePath;
        TArray<String> args;
        String workingDir;
        bool inheritEnvironment {true};
        TMap<String, String> environment;
        bool captureStdout {false};
        bool captureStderr {false};
    };

    /**
     * \brief 受控子进程增量输出批次（UTF-8）
     */
    struct ProcessOutput
    {
        String stdoutText;
        String stderrText;
        bool truncated {false};
    };
    
    /**
     * \brief 子进程门面。构造时创建平台 IProcess；实例方法在该指针为空时走失败路径，否则转发给它
     * \remarks 静态查询与枚举转发给 IPlatform，且不检查 getPlatformImpl() 是否为空。Windows 工厂创建 Win32Process，macOS 与 Android 创建 PosixProcess
     */
    class T3D_PLATFORM_API Process : public Allocator, public Noncopyable
    {
    public:
        /**
         * \brief 调用 T3D_PLATFORM_FACTORY.createPlatformProcess()，把返回的 IProcess 保存到 mProcess
         * \remarks 不检查返回指针是否为空。Windows 工厂返回 Win32Process，macOS 与 Android 返回 PosixProcess
         */
        Process();
        
        /**
         * \brief 删除平台 IProcess。不终止仍在运行的子进程
         * \remarks Windows 实现只关闭非空的线程句柄和进程句柄。POSIX 实现析构函数体为空，不 wait 也不 kill
         */
        ~Process() override;

        /**
         * \brief 实现对象里记录的进程 ID
         * \return 实现指针为空时返回 0。否则 Windows 返回 start 成功后写入的 ID，未启动时为 0；POSIX 返回 (ulong_t)mPid，start 成功前 mPid 为 -1
         */
        ulong_t getID() const;

        /**
         * \brief 实现对象里记录的进程名
         * \return 实现指针为空时返回函数内静态空串。否则返回实现内部名称的引用：Windows 在 start 成功后为 exePath 最后一个路径分量，此前为空串；POSIX 在 start 成功后为完整 exePath，此前为空串
         */
        const String &getName() const;
        
        /**
         * \brief 启动可执行文件
         * \param [in] exePath : 可执行文件路径
         * \param [in] cmdLine : 附加命令行。可以为空串
         * \return 实现指针为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED。调用成功返回 T3D_OK。Windows 在 CreateProcess 失败时返回 T3D_ERR_PROCESS_CREATED。POSIX 在已标记为运行或 fork 失败时返回 T3D_ERR_FAIL
         * \remarks Windows 在 exePath 为空或首字符不是 '"' 时给路径加双引号，非空 cmdLine 以空格接在后面，转成 ANSI 后调用 CreateProcess，且不检查是否已有未关闭句柄。POSIX 把 cmdLine 按空格拆成参数并丢掉空片段，不处理引号，argv[0] 为 exePath。fork 成功即返回，不检查子进程中 execvp 是否失败；execvp 返回时子进程 _exit(127)
         */
        TResult start(const String &exePath, const String &cmdLine);

        /**
         * \brief 以结构化参数启动受控子进程（不经 Shell、逐项传参并可选并发捕获标准流）
         * \param [in] info : 进程启动配置（UTF-8）
         * \return 实现未创建返回 T3D_ERR_NOT_SUPPORT；否则返回平台实现结果
         */
        TResult start(const ProcessStartInfo &info);

        /**
         * \brief 非阻塞地取走两路未读输出文本并清空本批
         * \param [out] out : 标准输出/标准错误文本与截断标记
         * \return 实现未创建返回 T3D_ERR_NOT_SUPPORT；否则返回平台实现结果
         */
        TResult takeOutput(ProcessOutput &out);

        /**
         * \brief 独立脱离启动外部程序，不纳入父进程受控生命周期
         * \param [in] exePath : 可执行文件路径或裸命令名（UTF-8）
         * \param [in] args : 参数列表，不含 argv[0]（UTF-8）
         * \param [in] workingDir : 工作目录，空串表示继承（UTF-8）
         * \return 平台未支持返回 T3D_ERR_NOT_SUPPORT；系统确认启动返回 T3D_OK；失败返回错误码
         */
        static TResult startDetached(const String &exePath,
                                     const TArray<String> &args = {},
                                     const String &workingDir = String());

        /**
         * \brief 等待本对象启动的子进程结束
         * \param [in] timeout : 超时时间，单位毫秒。默认 -1，即 (uint32_t)-1，表示一直等待
         * \return 实现指针为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED。Windows：进程句柄为空返回 T3D_ERR_NATIVE_OBJECT_NOT_CREATED；WaitForSingleObject 返回 WAIT_OBJECT_0 时返回 T3D_OK，否则返回 T3D_ERR_TIMEOUT。POSIX：未在运行返回 T3D_ERR_FAIL；有限等待超时返回 T3D_ERR_TIMEOUT；轮询中 waitpid 返回负值时返回 T3D_ERR_FAIL；等到结束返回 T3D_OK
         * \remarks POSIX 在 timeout 为 (uint32_t)-1 时阻塞调用 waitpid，且不检查其返回值。其他值每 10 毫秒以 WNOHANG 轮询一次；timeout 为 0 时循环不执行，直接返回 T3D_ERR_TIMEOUT。ret 仍为 T3D_OK 时，若 WIFEXITED 则记下 WEXITSTATUS，否则记下 (uint32_t)-1，并把运行标记清掉。超时或轮询失败时不改运行标记
         */
        TResult wait(uint32_t timeout = -1);

        /**
         * \brief 终止本对象启动的子进程
         * \param [in] exitCode : Windows 传给 TerminateProcess。POSIX 在 SIGKILL 并 waitpid 之后写入退出码，不使用 waitpid 的状态
         * \return 实现指针为空时返回 T3D_ERR_IMPLEMENT_NOT_CREATED。Windows：句柄为空直接返回 T3D_OK；TerminateProcess 失败返回 T3D_ERR_PROCESS_TERMINATED；成功关闭句柄并置空后返回 T3D_OK。POSIX：未在运行或 kill 失败返回 T3D_ERR_FAIL；成功返回 T3D_OK
         * \remarks Windows 成功后进程句柄已空，随后 getExitCode 会返回 (uint32_t)-1。POSIX 成功后 getExitCode 返回这里传入的 exitCode
         */
        TResult terminate(int32_t exitCode);

        /**
         * \brief 子进程退出码
         * \return 实现指针为空时返回 (uint32_t)-1。Windows：句柄为空同样返回 (uint32_t)-1；句柄非空时调用 GetExitCodeProcess，返回其写入的值（调用前局部初值为 (uint32_t)-1）。POSIX 返回内部记录：构造时为 0，wait 成功后为退出状态或 (uint32_t)-1，terminate 成功后为传入的 exitCode
         */
        uint32_t getExitCode() const; 

        /**
         * \brief 当前进程 ID
         * \return Windows 返回 GetCurrentProcessId()。macOS 与 Android 返回 getpid()
         * \remarks 不检查 getPlatformImpl() 是否为空
         */
        static ulong_t getCurrentProcessID();

        /**
         * \brief 当前进程名。平台缓存在空串时重新查询
         * \return 平台缓存名称的引用。Windows 把 GetModuleFileName 的缓冲区按 ANSI 转成 UTF-8，再取最后一个路径分量；不检查返回值，失败时仍把该缓冲区交给转换。macOS 在 _NSGetExecutablePath 成功时取路径文件名（realpath 成功用解析结果，否则用原缓冲），名称仍为空则用 getprogname()，该函数返回空指针时为空串。Android 读取 /proc/self/cmdline 到第一个空字符为止，文件打不开或读取失败时保持空串
         * \remarks 不检查 getPlatformImpl() 是否为空
         */
        static const String &getCurrentProcessName();

        /**
         * \brief 枚举当前进程，并对每个进程调用 callback
         * \param [in] callback : 参数依次是进程 ID 和进程名。Windows 与 macOS 在回调返回 true 时停止。macOS 与 Android 在 callback 为空时直接返回。Android 在回调返回 false 时停止。Windows 调用前不检查空回调
         * \remarks 不检查 getPlatformImpl() 是否为空，只转发给平台实现。Windows 使用进程快照，名称是 szExeFile；Process32First 失败时不回调。macOS 使用 KERN_PROC_ALL，名称来自 p_comm；sysctl 失败或长度为 0 时不回调。Android 扫描 /proc 下的数字目录，名称是 cmdline 到第一个空字符为止的内容；读不到时名称为空串，仍会回调。opendir 失败时不回调
         */
        static void traverseAllProcesses(const OnTraverseProcess &callback);

        /**
         * \brief 枚举进程，判断是否存在名称相等的项
         * \param [in] procName : 与枚举回调里的进程名做字符串相等比较
         * \return 回调把结果写成当前名称是否相等，并返回该布尔值。一次都没有回调时返回 false。Windows 与 macOS 在回调返回 true 时停止，因此第一次相等后不再继续。Android 在回调返回 false 时停止，第一次不相等即结束，之前写成 true 的结果会被改成 false
         */
        static bool isProcessRunning(const String &procName);

        /**
         * \brief 枚举进程，判断是否存在 ID 相等的项
         * \param [in] pid : 要比较的进程 ID
         * \return 回调把结果写成当前 ID 是否相等，并返回该布尔值。一次都没有回调时返回 false。Windows 与 macOS 在回调返回 true 时停止，因此第一次相等后不再继续。Android 在回调返回 false 时停止，第一次不相等即结束，之前写成 true 的结果会被改成 false
         */
        static bool isProcessRunning(ulong_t pid);

        /**
         * \brief 枚举进程，判断是否存在 ID 与名称同时相等的项
         * \param [in] pid : 要比较的进程 ID
         * \param [in] procName : 与枚举回调里的进程名做字符串相等比较
         * \return 回调把结果写成 ID 与名称是否同时相等，并返回该布尔值。一次都没有回调时返回 false。Windows 与 macOS 在回调返回 true 时停止，因此第一次同时相等后不再继续。Android 在回调返回 false 时停止，第一次不满足即结束，之前写成 true 的结果会被改成 false
         */
        static bool isProcessRunning(ulong_t pid, const String &procName);

        /**
         * \brief 把 pid 交给平台实现。Windows 与 macOS 尝试把对应窗口带到前台，Android 发送 SIGCONT
         * \param [in] pid : 目标进程 ID
         * \return Windows 在 EnumWindows 之后总是返回 true。macOS 在找不到 NSRunningApplication 时返回 false，否则返回 activateWithOptions 是否为 YES。Android 在 kill(pid, SIGCONT) 返回 0 时返回 true
         * \remarks 不检查 getPlatformImpl() 是否为空。Windows 找到进程 ID 匹配的窗口后，若窗口处于最小化则用 SW_RESTORE 恢复，再 SetForegroundWindow，并停止继续枚举窗口
         */
        static bool wakeupProcess(ulong_t pid);

    protected:
        IProcess    *mProcess {nullptr};
    };
}

#endif  /*__T3D_PROCESS_H__*/
