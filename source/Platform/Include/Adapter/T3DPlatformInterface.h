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

#ifndef __T3D_PLATFORM_INTERFACE_H__
#define __T3D_PLATFORM_INTERFACE_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "T3DMacro.h"
#include "T3DSingleton.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 当前进程与线程的平台操作：屏障、休眠、进程枚举与模块地址查询
     */
    class T3D_PLATFORM_API IPlatform : public Allocator
    {
        T3D_DECLARE_INTERFACE(IPlatform);

    public:
        /**
         * \brief 插入一条内存屏障
         */
        virtual void memoryBarrier() = 0;

        /**
         * \brief 调用线程的 ID
         * \return 线程 ID
         */
        virtual ulong_t getCurrentThreadID() = 0;

        /**
         * \brief 构造本对象时所在线程的 ID
         * \return 该线程 ID
         */
        virtual ulong_t getMainThreadID() = 0;

        /**
         * \brief 让调用线程休眠
         * \param [in] msec : 休眠时长，单位毫秒
         */
        virtual void sleepCurrentThread(uint32_t msec) = 0;

        /**
         * \brief 硬件并发线程数
         * \return 逻辑 CPU 个数。Windows 与 Android 取 std::thread::hardware_concurrency()；macOS 读取 hw.logicalcpu，失败后再读 hw.ncpu，两者都失败时返回 1
         */
        virtual uint32_t getThreadHardwareConcurrency() = 0;

        /**
         * \brief 枚举当前可见进程，并对每个进程调用 callback
         * \param [in] callback : 参数为进程 ID 与进程名。Windows 与 macOS 在 callback 返回 true 时停止；Android 在 callback 为空时直接返回，并在其返回 false 时停止。macOS 在 callback 为空时也直接返回
         */
        virtual void traverseAllProcesses(const OnTraverseProcess &callback) = 0;

        /**
         * \brief 当前进程 ID
         * \return 进程 ID
         */
        virtual ulong_t getCurrentProcessID() = 0;

        /**
         * \brief 当前进程名。首次调用时查询并缓存
         * \return 进程名引用
         */
        virtual const String &getCurrentProcessName() = 0;

        /**
         * \brief 尝试把 pid 对应的进程带到前台或使其继续运行
         * \param [in] pid : 目标进程 ID
         * \return Windows 在枚举窗口后返回 true。macOS 在找不到对应 NSRunningApplication 时返回 false，否则返回 activateWithOptions 的结果。Android 在 SIGCONT 发送成功时返回 true
         */
        virtual bool wakeupProcess(ulong_t pid) = 0;

        /**
         * \brief 查询 address 所属已加载模块的路径
         * \param [in] address : 模块内的地址。可以为落在任何已映射模块中的指针
         * \return 查到时返回该模块路径，查不到返回空串
         */
        virtual String getModulePath(const void *address) const = 0;

        /**
         * \brief address 是否落在某个已加载模块内
         * \param [in] address : 要检查的地址
         * \return 落在已加载模块内返回 true，否则返回 false
         */
        virtual bool isAddressMapped(const void *address) const = 0;
    };
}


#endif  /*__T3D_PLATFORM_INTERFACE_H__*/
