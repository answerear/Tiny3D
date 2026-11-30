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

#ifndef __T3D_OSX_PLATFORM_H__
#define __T3D_OSX_PLATFORM_H__


#include "T3DNoncopyable.h"
#include "Adapter/T3DPlatformInterface.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief macOS 上的线程、进程与地址查询
     */
    class OSXPlatform : public IPlatform, public Noncopyable
    {
    public:
        /**
         * \brief 构造时把当前 pthread 记为主线程 ID
         */
        OSXPlatform();

        /// 默认析构
        ~OSXPlatform() override = default;

        /**
         * \brief 执行编译器内存屏障 __sync_synchronize
         */
        void memoryBarrier() override;

        /**
         * \brief 返回当前 pthread 的线程 ID
         * \return pthread_self() 转成的 ulong_t
         */
        ulong_t getCurrentThreadID() override;

        /**
         * \brief 返回构造时记录的主线程 ID
         * \return 构造函数里保存的 pthread_self()
         */
        ulong_t getMainThreadID() override;

        /**
         * \brief 让当前线程休眠
         * \param [in] msec : 休眠毫秒数，传入 usleep(msec * 1000)
         */
        void sleepCurrentThread(uint32_t msec) override;

        /**
         * \brief 查询逻辑 CPU 数
         * \return 优先读 hw.logicalcpu；失败或小于等于 0 时再读 hw.ncpu；仍无效则返回 1
         */
        uint32_t getThreadHardwareConcurrency() override;

        /**
         * \brief 用 sysctl(KERN_PROC_ALL) 遍历进程
         * \param [in] callback : 每个进程调用一次，参数为 pid 与 p_comm；返回 true 时停止。为 nullptr 时直接返回
         * \note sysctl 失败或长度为 0 时不调用 callback
         */
        void traverseAllProcesses(const OnTraverseProcess &callback) override;

        /**
         * \brief 返回当前进程 ID
         * \return getpid() 转成的 ulong_t
         */
        ulong_t getCurrentProcessID() override;

        /**
         * \brief 返回当前进程名，首次调用时填充缓存
         * \return 可执行文件路径经 Dir::parsePath 得到的文件名；取不到时用 getprogname()，仍没有则为空串
         * \remarks _NSGetExecutablePath 成功后优先 realpath，失败则用原始路径
         */
        const String &getCurrentProcessName() override;

        /**
         * \brief 按 pid 激活正在运行的 AppKit 应用并显示其全部窗口
         * \param [in] pid : 目标进程 ID
         * \return 找不到对应 NSRunningApplication 时返回 false，否则返回 activateWithOptions 是否成功
         */
        bool wakeupProcess(ulong_t pid) override;

        /**
         * \brief 查询地址所在模块的路径
         * \param [in] address : 要查询的地址
         * \return 转调 UnixSharedLibrary::queryModulePath。dladdr 失败或没有模块名时为空串；否则优先返回 realpath，失败时返回 dladdr 给出的路径
         */
        String getModulePath(const void *address) const override;

        /**
         * \brief 判断地址是否落在已加载模块中
         * \param [in] address : 要查询的地址
         * \return 转调 UnixSharedLibrary::queryAddressMapped：dladdr 成功且模块名非空时为 true
         */
        bool isAddressMapped(const void *address) const override;

    protected:
        ulong_t mMainThreadID;
        String  mProcessName;
    };
}


#endif  /*__T3D_OSX_PLATFORM_H__*/
