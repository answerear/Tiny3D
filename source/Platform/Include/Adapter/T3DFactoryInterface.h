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

#ifndef __T3D_FACTORY_INTERFACE_H__
#define __T3D_FACTORY_INTERFACE_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "T3DMacro.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class IPlatform;
    class IWindow;
    class IApplication;
    class ITime;
    class ITimerService;
    class IDir;
    class IDeviceInfo;
    class IConsole;
    class IThread;
    class IThreadSingleton;
    class ICriticalSection;
    class IMutex;
    class IRecursiveMutex;
    class ISemaphore;
    class IEvent;
    class IWaitCondition;
    class IProcess;
    class ILocale;
    class IFSMonitor;
    class IZipAssetManager;
    class ISharedLibrary;
    class ISystemServices;
    class IPlatformFileDialog;

    /**
     * \brief 平台类型。各平台工厂的 getPlatform 返回其中对应的一项
     */
    enum EPlatform
    {
        /// 未知平台
        E_PLATFORM_UNKNOWN = 0,
        /// Windows
        E_PLATFORM_WIN32,
        /// macOS
        E_PLATFORM_OSX,
        /// Linux
        E_PLATFORM_LINUX,
        /// iOS
        E_PLATFORM_IOS,
        /// Android
        E_PLATFORM_ANDROID,
    };

    /**
     * \brief 创建当前平台的适配器对象。返回的对象在堆上，调用方负责 delete
     */
    class IFactory : public Allocator
    {
        T3D_DECLARE_INTERFACE(IFactory);

    public:
        /**
         * \brief 创建平台对象
         * \return 新建的 IPlatform。调用方负责 delete
         */
        virtual IPlatform *createPlatform() = 0;

        /**
         * \brief 创建应用程序对象
         * \return 新建的 IApplication。调用方负责 delete
         */
        virtual IApplication *createPlatformApplication() = 0;

        /**
         * \brief 创建窗口对象
         * \return 新建的 IWindow。调用方负责 delete
         */
        virtual IWindow *createPlatformWindow() = 0;

        /**
         * \brief 创建时间对象
         * \return 新建的 ITime。调用方负责 delete
         */
        virtual ITime *createPlatformTime() = 0;

        /**
         * \brief 创建定时器服务对象
         * \return 新建的 ITimerService。调用方负责 delete
         */
        virtual ITimerService *createPlatformTimerService() = 0;

        /**
         * \brief 创建目录对象
         * \return 新建的 IDir。调用方负责 delete
         */
        virtual IDir *createPlatformDir() = 0;

        /**
         * \brief 创建设备信息对象
         * \return 新建的 IDeviceInfo。调用方负责 delete
         */
        virtual IDeviceInfo *createPlatformDeviceInfo() = 0;

        /**
         * \brief 创建控制台对象
         * \return 新建的 IConsole。调用方负责 delete
         */
        virtual IConsole *createPlatformConsole() = 0;

        /**
         * \brief 创建线程对象
         * \return 新建的 IThread。调用方负责 delete
         */
        virtual IThread *createPlatformThread() = 0;

        /**
         * \brief 创建临界区对象
         * \return 新建的 ICriticalSection。调用方负责 delete
         */
        virtual ICriticalSection *createPlatformCriticalSection() = 0;

        /**
         * \brief 创建互斥量对象
         * \return 新建的 IMutex。调用方负责 delete
         */
        virtual IMutex *createPlatformMutex() = 0;

        /**
         * \brief 创建递归互斥量对象
         * \return 新建的 IRecursiveMutex。调用方负责 delete
         */
        virtual IRecursiveMutex *createPlatformRecursiveMutex() = 0;

        /**
         * \brief 创建信号量对象
         * \return 新建的 ISemaphore。调用方负责 delete
         */
        virtual ISemaphore *createPlatformSemaphore() = 0;

        /**
         * \brief 创建事件对象
         * \return 新建的 IEvent。调用方负责 delete
         */
        virtual IEvent *createPlatformEvent() = 0;

        /**
         * \brief 创建条件变量对象
         * \return 新建的 IWaitCondition。调用方负责 delete
         */
        virtual IWaitCondition *createPlatformWaitCondition() = 0;

        /**
         * \brief 创建进程对象
         * \return 新建的 IProcess。调用方负责 delete
         */
        virtual IProcess *createPlatformProcess() = 0;

        /**
         * \brief 创建编码转换对象
         * \return 新建的 ILocale。调用方负责 delete
         */
        virtual ILocale *createPlatformLocale() = 0;

        /**
         * \brief 创建文件系统监视对象
         * \return 新建的 IFSMonitor。调用方负责 delete
         */
        virtual IFSMonitor *createFileSystemMonitor() = 0;

        /**
         * \brief 创建打包资源管理器
         * \return 新建的 IZipAssetManager，调用方负责 delete。Linux 与 iOS 的工厂返回 nullptr
         */
        virtual IZipAssetManager *createPlatformZipAssetManager() = 0;

        /**
         * \brief 创建动态库加载对象
         * \return 新建的 ISharedLibrary。调用方负责 delete
         */
        virtual ISharedLibrary *createPlatformSharedLibrary() = 0;

        /**
         * \brief 创建系统外部打开与文件管理器定位服务对象
         * \return 新建的 ISystemServices，调用方负责 delete。移动端当前返回 nullptr
         */
        virtual ISystemServices *createPlatformSystemServices() = 0;

        /**
         * \brief 创建系统文件/文件夹对话框对象
         * \return 新建的 IPlatformFileDialog，调用方负责 delete。移动端当前返回 nullptr
         */
        virtual IPlatformFileDialog *createPlatformFileDialog() = 0;

        /**
         * \brief 当前平台类型
         * \return 对应平台的 EPlatform。Windows 返回 E_PLATFORM_WIN32，macOS 返回 E_PLATFORM_OSX，Linux 返回 E_PLATFORM_LINUX，iOS 返回 E_PLATFORM_IOS，Android 返回 E_PLATFORM_ANDROID
         */
        virtual EPlatform getPlatform() = 0;
    };

    /**
     * \brief 创建当前编译目标的适配器工厂
     * \return 堆上的 IFactory，调用方负责 delete
     */
    IFactory *createPlatformFactory();
}


#endif  /*__T3D_FACTORY_INTERFACE_H__*/
