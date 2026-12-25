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

#ifndef __T3D_WIN32_FACTORY_H__
#define __T3D_WIN32_FACTORY_H__


#include "Adapter/T3DFactoryInterface.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief Windows 平台适配层抽象工厂实现
     */
    class Win32Factory : public IFactory
    {
    public:
        /// 默认构造
        Win32Factory() = default;

        /// 默认析构
        ~Win32Factory() override = default;

        /**
         * \brief 创建平台基础服务实例
         * \return 返回新分配的 Win32Platform 实例指针，所有权归调用方
         */
        IPlatform *createPlatform() override;

        /**
         * \brief 创建平台应用程序实例
         * \return 返回新分配的 SDLApplication 实例指针，所有权归调用方
         */
        IApplication *createPlatformApplication() override;

        /**
         * \brief 创建桌面窗口实例
         * \return 返回新分配的 SDLDesktopWindow 实例指针，所有权归调用方
         */
        IWindow *createPlatformWindow() override;

        /**
         * \brief 创建时间服务实例
         * \return 返回新分配的 Win32Time 实例指针，所有权归调用方
         */
        ITime *createPlatformTime() override;

        /**
         * \brief 创建定时器服务实例
         * \return 返回新分配的 TimerService 实例指针，所有权归调用方
         */
        ITimerService *createPlatformTimerService() override;

        /**
         * \brief 创建目录与文件操作实例
         * \return 返回新分配的 Win32Dir 实例指针，所有权归调用方
         */
        IDir *createPlatformDir() override;

        /**
         * \brief 创建设备信息采集实例
         * \return 返回新分配的 Win32DeviceInfo 实例指针，所有权归调用方
         */
        IDeviceInfo *createPlatformDeviceInfo() override;

        /**
         * \brief 创建控制台输出实例
         * \return 返回新分配的 Win32Console 实例指针，所有权归调用方
         */
        IConsole *createPlatformConsole() override;

        /**
         * \brief 创建原生线程实例
         * \return 返回新分配的 Win32Thread 实例指针，所有权归调用方
         */
        IThread *createPlatformThread() override;

        /**
         * \brief 创建临界区实例
         * \return 返回新分配的 Win32CriticalSection 实例指针，所有权归调用方
         */
        ICriticalSection *createPlatformCriticalSection() override;

        /**
         * \brief 创建互斥量实例
         * \return 返回新分配的 Win32Mutex 实例指针，所有权归调用方
         */
        IMutex *createPlatformMutex() override;

        /**
         * \brief 创建递归互斥量实例
         * \return 返回新分配的 Win32RecursiveMutex 实例指针，所有权归调用方
         */
        IRecursiveMutex *createPlatformRecursiveMutex() override;

        /**
         * \brief 创建信号量实例
         * \return 返回新分配的 Win32Semaphore 实例指针，所有权归调用方
         */
        ISemaphore *createPlatformSemaphore() override;

        /**
         * \brief 创建事件同步对象实例
         * \return 返回新分配的 Win32Event 实例指针，所有权归调用方
         */
        IEvent *createPlatformEvent() override;

        /**
         * \brief 创建条件变量实例
         * \return 返回新分配的 Win32WaitCondition 实例指针，所有权归调用方
         */
        IWaitCondition *createPlatformWaitCondition() override;

        /**
         * \brief 创建子进程管理实例
         * \return 返回新分配的 Win32Process 实例指针，所有权归调用方
         */
        IProcess *createPlatformProcess() override;

        /**
         * \brief 创建字符编码转换实例
         * \return 返回新分配的 Win32Locale 实例指针，所有权归调用方
         */
        ILocale *createPlatformLocale() override;

        /**
         * \brief 创建文件系统监控实例
         * \return 返回新分配的 Win32FSMonitor 实例指针，所有权归调用方
         */
        IFSMonitor *createFileSystemMonitor() override;

        /**
         * \brief 创建打包资源管理器实例
         * \return 返回新分配的 Win32AssetManager 实例指针，所有权归调用方
         */
        IZipAssetManager *createPlatformZipAssetManager() override;

        /**
         * \brief 创建动态库加载实例
         * \return 返回新分配的 Win32SharedLibrary 实例指针，所有权归调用方
         */
        ISharedLibrary *createPlatformSharedLibrary() override;

        /**
         * \brief 创建系统外部打开与资源管理器定位服务实例
         * \return 返回新分配的 Win32SystemServices 实例指针，所有权归调用方
         */
        ISystemServices *createPlatformSystemServices() override;

        /**
         * \brief 创建系统文件/文件夹对话框实例
         * \return 返回新分配的 Win32FileDialog 实例指针，所有权归调用方
         */
        IPlatformFileDialog *createPlatformFileDialog() override;

        /**
         * \brief 获取当前工厂对应的平台枚举标识
         * \return 固定返回 E_PLATFORM_WIN32
         */
        EPlatform getPlatform() override;

    protected:

    };
}


#endif  /*__T3D_WIN32_FACTORY_H__*/