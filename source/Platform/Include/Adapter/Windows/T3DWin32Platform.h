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

#ifndef __T3D_WIN32_PALTFORM_H__
#define __T3D_WIN32_PALTFORM_H__


#include "Adapter/T3DPlatformInterface.h"
#include "T3DNoncopyable.h"
#include "Adapter/T3DPlatformInterface.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 基于 Windows API 的 IPlatform 平台基础能力实现
     */
    class Win32Platform : public IPlatform, public Noncopyable
    {
    public:
        /**
         * \brief 构造平台实例并记录当前线程 ID 作为主线程 ID
         */
        Win32Platform();

    protected:
        /**
         * \brief 执行存储内存屏障（调用 _mm_sfence）
         */
        void memoryBarrier() override;

        /**
         * \brief 获取当前调用线程的系统线程 ID（调用 GetCurrentThreadId）
         * \return 当前线程 ID
         */
        ulong_t getCurrentThreadID() override;

        /// 获取构造时记录的主线程 ID
        ulong_t getMainThreadID() override;

        /**
         * \brief 挂起当前线程指定毫秒数（调用 Sleep）
         * \param [in] msec : 休眠时长，单位：毫秒
         */
        void sleepCurrentThread(uint32_t msec) override;

        /**
         * \brief 获取硬件支持的并发线程数（调用 std::thread::hardware_concurrency）
         * \return 硬件并发线程数
         */
        uint32_t getThreadHardwareConcurrency() override;

        /**
         * \brief 通过 CreateToolhelp32Snapshot 枚举系统当前所有进程
         * \param [in] callback : 枚举回调，接收进程 ID 与可执行文件名；返回 true 时提前停止枚举
         * \note 调用前不检查 callback 是否为空
         */
        void traverseAllProcesses(const OnTraverseProcess &callback) override;

        /**
         * \brief 获取当前进程 ID（调用 GetCurrentProcessId）
         * \return 当前进程 ID
         */
        ulong_t getCurrentProcessID() override;

        /**
         * \brief 获取当前进程的可执行文件名（不含目录，UTF-8 编码）
         * \return 当前进程名称引用；首次调用时通过 GetModuleFileName 懒加载解析并缓存到 mCurrentProcessName
         */
        const String &getCurrentProcessName() override;

        /**
         * \brief 遍历顶层窗口并将指定进程的窗口恢复并置前
         * \param [in] pid : 目标进程 ID
         * \return 固定返回 true
         * \remarks 若找到的首个属于 pid 的窗口处于最小化状态，先调用 ShowWindow(SW_RESTORE)，再调用 SetForegroundWindow 并停止继续枚举
         */
        bool wakeupProcess(ulong_t pid) override;

        /**
         * \brief 反查内存地址所属已加载模块的绝对路径
         * \param [in] address : 模块内内存地址
         * \return 委托 Win32SharedLibrary::queryModulePath 返回 UTF-8 路径，失败返回空串
         */
        String getModulePath(const void *address) const override;

        /**
         * \brief 判断内存地址是否仍映射在某个已加载模块内
         * \param [in] address : 待检查的内存地址
         * \return 委托 Win32SharedLibrary::queryAddressMapped 返回检测结果
         */
        bool isAddressMapped(const void *address) const override;
        
    protected:
        /// 主线程 ID（构造时通过 GetCurrentThreadId 采集）
        ulong_t mMainThreadID {0};
        /// 当前进程名缓存
        String mCurrentProcessName {};
    };
}


#endif  /*__T3D_WIN32_PALTFORM_H__*/
