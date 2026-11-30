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

#ifndef __T3D_ANDROID_PLATFORM_H__
#define __T3D_ANDROID_PLATFORM_H__


#include "T3DNoncopyable.h"
#include "Adapter/T3DPlatformInterface.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief Android 平台：线程、进程枚举、内存屏障与模块地址查询
     */
    class AndroidPlatform : public IPlatform, public Noncopyable
    {
    public:
        /**
         * \brief 构造时用 pthread_self() 记下主线程 ID
         */
        AndroidPlatform();

        /**
         * \brief 默认析构
         */
        ~AndroidPlatform() override = default;

        /**
         * \brief 执行 __sync_synchronize() 全内存屏障
         */
        void memoryBarrier() override;

        /**
         * \brief 返回调用线程的 pthread_self()
         * \return 当前线程 ID
         */
        ulong_t getCurrentThreadID() override;

        /**
         * \brief 返回构造时记录的线程 ID
         * \return mMainThreadID
         */
        ulong_t getMainThreadID() override;

        /**
         * \brief 让当前线程休眠
         * \param [in] msec : 休眠毫秒数，传给 usleep(msec * 1000)
         */
        void sleepCurrentThread(uint32_t msec) override;

        /**
         * \brief 返回硬件并发线程数
         * \return std::thread::hardware_concurrency() 的值
         */
        uint32_t getThreadHardwareConcurrency() override;

        /**
         * \brief 遍历 /proc 下纯数字目录，读取 cmdline 后回调
         * \param [in] callback : 参数为 pid 与进程名；返回 false 时停止。为空则直接返回
         * \note 打不开 /proc 时直接返回。cmdline 打不开或读失败时进程名为空串。
         */
        void traverseAllProcesses(const OnTraverseProcess &callback) override;

        /**
         * \brief 返回当前进程 ID
         * \return getpid()
         */
        ulong_t getCurrentProcessID() override;

        /**
         * \brief 返回当前进程名，首次为空时读 /proc/self/cmdline 并缓存
         * \return mProcessName 的引用；文件打不开或读失败时为空串，下次仍会重试
         */
        const String &getCurrentProcessName() override;

        /**
         * \brief 向进程发送 SIGCONT
         * \param [in] pid : 目标进程 ID
         * \return kill 返回 0 时为 true，否则 false
         */
        bool wakeupProcess(ulong_t pid) override;

        /**
         * \brief 用 dladdr 查询地址所在模块路径
         * \param [in] address : 传给 UnixSharedLibrary::queryModulePath
         * \return dladdr 失败或 dli_fname 为空时为空串；否则为 realpath 结果，realpath 失败时退回 dli_fname
         */
        String getModulePath(const void *address) const override;

        /**
         * \brief 判断地址是否落在已映射模块中
         * \param [in] address : 传给 UnixSharedLibrary::queryAddressMapped
         * \return dladdr 成功且 dli_fname 非空时为 true
         */
        bool isAddressMapped(const void *address) const override;

    protected:
        ulong_t mMainThreadID;
        String  mProcessName;
    };
}


#endif  /*__T3D_ANDROID_PLATFORM_H__*/
