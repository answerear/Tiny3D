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

#ifndef __T3D_PLATFORM_ERROR_DEF_H__
#define __T3D_PLATFORM_ERROR_DEF_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DCommonErrorDef.h"

namespace Tiny3D
{
    /**
     * \brief Platform 模块错误码。第一项等于编译定义 T3D_ERR_PLATFORM，其后逐项加 1
     * \remarks source/CMakeLists.txt 将 T3D_ERR_PLATFORM 定义为 0x00001000。
     */
    enum PlatformErrorCode
    {
        // Platform 模块错误码从 T3D_ERR_PLATFORM 开始

        /// Win32Thread::start 在 mThread 已非空时返回。PosixThread::start 在 mCreated 已为 true 时返回。QueuedJobPoolDefault::create 在 mQueuedThreads 非空时返回
        T3D_ERR_THREAD_ALREADY_CREATED      = T3D_ERR_PLATFORM,
        /// Win32Thread::start 在 CreateThread 返回空句柄时返回。PosixThread::start 在 pthread_create 返回非 0 时返回
        T3D_ERR_THREAD_CREATED,
        /// Win32Thread 的 suspend、resume、terminate、wait 在 mThread 为空时返回。PosixThread 的 suspend、resume、terminate、wait 在 mCreated 为 false 时返回
        T3D_ERR_THREAD_NOT_CREATED,
        /// RunnableThread::run 在 mRunnable->init() 返回 false 时，先 trigger 同步事件，再返回此码。start 等待的是该事件，不把这个返回值传回 start 的调用方
        T3D_ERR_THREAD_INIT,
        /// Win32Thread::suspend 在 SuspendThread 返回 (DWORD)-1 时返回。PosixThread::suspend 只把 mSuspended 设为 true，不返回此码
        T3D_ERR_THREAD_SUSPEND,
        /// Win32Thread::resume 在 ResumeThread 返回 (DWORD)-1 时返回
        T3D_ERR_THREAD_RESUME,
        /// 平台实现指针为空时返回。RunnableThread 的 start、suspend、resume、terminate、wait，Process 的 start、wait、terminate，SharedLibrary::open，以及 CriticalSection、Mutex、RecursiveMutex、Semaphore、Event、WaitCondition 在 mImpl 为空时的对应入口，都返回它
        T3D_ERR_IMPLEMENT_NOT_CREATED,
        /// Win32 同步对象在原生句柄为空时返回，例如 Win32Mutex::tryLock 与 unlock。Win32Process::wait 在 mProcess 为空时返回
        T3D_ERR_NATIVE_OBJECT_NOT_CREATED,
        /// FileSystemArchive::write(String) 以及 MetaFSArchive 的两个 write 在 canWrite() 为 false 时返回。CompositeArchive 的两个 write 在列表为空，或 isWritable(首项) 为 false 时断言并返回。首项为空，或访问模式既不含 kAppend 也不含 kTruncate 时，isWritable 为 false
        T3D_ERR_NOT_WRAITABLE_FILE,
        /// Win32Process::start 在 CreateProcess 失败时返回
        T3D_ERR_PROCESS_CREATED,
        /// Win32Process::terminate 在 mProcess 非空且 TerminateProcess 失败时返回。mProcess 为空时该函数返回 T3D_OK
        T3D_ERR_PROCESS_TERMINATED,
        /// Socket 的 connect 在 connect 返回 SOCKET_ERROR 且 T3DGetError() 不是 T3D_EAGAIN 时返回。listen、bind 在对应调用返回 SOCKET_ERROR 时返回。handleEvent 在连接中的 error fd 置位（且错误不是 T3D_EINPROGRESS）或 getSocketError() 非 0 时返回，并把状态改为 kDisconnected
        T3D_ERR_SOCKET_ERROR,
        /// 已定义。本次在仓库源码中没有找到返回它的语句
        T3D_ERR_REMOTE_DISCONNECTED,
        /// 仅 T3D_OS_WINDOWS 下的 Socket::startup：WSAStartup 返回非 0 时调用 WSACleanup 并返回。其它平台的 startup 不经过这里，直接返回 T3D_OK
        T3D_ERR_SOCKET_STARTUP,
        /// 仅 T3D_OS_WINDOWS 下的 Socket::startup：wsaData.wVersion 的低字节不是 nVersionL 或高字节不是 nVersionH 时调用 WSACleanup 并返回
        T3D_ERR_SOCKET_VERSION,
        /// Socket::create 在 socket() 返回 INVALID_SOCKET 时返回
        T3D_ERR_SOCKET_CREATED,
        /// Socket 的 close、connect、listen、bind 在 mSocket 为 INVALID_SOCKET 时返回。accept 在 accept() 返回 INVALID_SOCKET 或 0 时返回。TCPConnection::send 在 mSocket 为空时返回
        T3D_ERR_SOCKET_INVALID,
        /// Socket::enqueue 在 msSockets 里已有相同 mSocket 的对象时返回
        T3D_ERR_SOCKET_DUPLICATED,
        /// Socket::dequeue 在 msSockets 里找不到相同 mSocket 时返回
        T3D_ERR_SOCKET_NOT_FOUND,
        /// Socket::connect(String) 在 inet_addr 得到 INADDR_NONE 且 gethostbyname 返回空时返回
        T3D_ERR_SOCKET_DNS,
        /// TCPConnection::send 在套接字既非已连接也非连接中时返回。连接中且 cacheWhenConnecting 为 false 时也返回，此时不写入发送缓冲
        T3D_ERR_SOCKET_NOT_CONNECTED,
        /// 已定义。本次在仓库源码中没有找到返回它的语句
        T3D_ERR_SOCKET_SEND,
        /// TCPConnection::send 在连接中、cacheWhenConnecting 为 true 且 mSendBufferSize + 包长超过容量时返回。已连接且 send 返回 0，又不是（getSocketError() 为 T3D_ENOBUFS 且包仍放得进缓冲）时也返回。sendRemainData 在 send 返回 0，且不是（错误为 T3D_ENOBUFS 且 mSendBufferSize 小于容量）时返回
        T3D_ERR_SOCKET_NO_SENDBUF,
        /// OSXFSMonitor::startWatching 在 CFString、CFArray、FSEventStream 创建失败，或 FSEventStreamStart 返回 false 时返回，并清掉已记下的路径与排除列表
        T3D_ERR_FS_MONITOR_CREATED,
        /// 已定义。本次在仓库源码中没有找到返回它的语句
        T3D_ERR_FS_WATCHDOG_OPERATION_ARBORT,
        /// Win32SharedLibrary::open 在 LoadLibraryW 返回空时写 mLastError 并返回。UnixSharedLibrary::open 在 dlopen 返回空时写 mLastError 并返回
        T3D_ERR_SHAREDLIB_OPEN,
        /// 已定义。Win32SharedLibrary::getSymbol 在 mModule 为空、UnixSharedLibrary::getSymbol 在 mHandle 为空时，把 mLastError 设为未打开说明并返回 nullptr，不返回此码。本次没有找到返回它的语句
        T3D_ERR_SHAREDLIB_NOT_OPEN,
        /// 已定义。Win32SharedLibrary::getSymbol 在 GetProcAddress 失败、UnixSharedLibrary::getSymbol 在 dlsym 得到空时，写 mLastError 并返回 nullptr，不返回此码。本次没有找到返回它的语句
        T3D_ERR_SHAREDLIB_SYMBOL,
        /// SharedLibrary::open 在 flags 含未知位，或同时带 Now 与 Lazy，或同时带 Local 与 Global 时写 mLastError 并返回
        T3D_ERR_SHAREDLIB_FLAGS,
        /// 当前平台或运行环境不支持该操作时返回
        T3D_ERR_NOT_SUPPORT,
    };
};

#endif  /*__T3D_PLATFORM_ERROR_DEF_H__*/
