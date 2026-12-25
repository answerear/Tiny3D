/*******************************************************************************
 * This file is part of Tiny3D (Tiny 3D Graphic Rendering Engine)
 * Copyright (C) 2015-2017  Answer Wong
 * For latest info, see https://github.com/asnwerear/Tiny3D
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 ******************************************************************************/

#ifndef __T3D_OSX_FACTORY_H__
#define __T3D_OSX_FACTORY_H__


#include "Adapter/T3DFactoryInterface.h"


namespace Tiny3D
{
    /**
     * \brief macOS 平台适配对象的工厂
     */
    class OSXFactory : public IFactory
    {
    public:
        /// 默认构造，函数体为空
        OSXFactory();

        /// 析构，函数体为空
        virtual ~OSXFactory();

        /**
         * \brief 创建 SDL 应用程序对象
         * \return 返回 new 出的 SDLApplication，所有权归调用方
         */
		virtual IApplication *createPlatformApplication() override;

        /**
         * \brief 创建 SDL 桌面窗口对象
         * \return 返回 new 出的 SDLDesktopWindow，所有权归调用方
         */
		virtual IWindow *createPlatformWindow() override;

        /**
         * \brief 创建 Unix 时间对象
         * \return 返回 new 出的 UnixTime，所有权归调用方
         */
		virtual ITime *createPlatformTime() override;

        /**
         * \brief 创建定时器服务对象
         * \return 返回 new 出的 TimerService，所有权归调用方
         */
        virtual ITimerService *createPlatformTimerService() override;

        /**
         * \brief 创建 macOS 目录对象
         * \return 返回 new 出的 OSXDir，所有权归调用方
         */
		virtual IDir *createPlatformDir() override;

        /**
         * \brief 创建 macOS 设备信息对象
         * \return 返回 new 出的 OSXDeviceInfo，所有权归调用方
         */
		virtual IDeviceInfo *createPlatformDeviceInfo() override;

        /**
         * \brief 创建 macOS 控制台对象
         * \return 返回 new 出的 OSXConsole，所有权归调用方
         */
		virtual IConsole *createPlatformConsole() override;

        /**
         * \brief 创建 macOS 平台服务对象
         * \return 返回 new 出的 OSXPlatform，所有权归调用方
         */
        virtual IPlatform *createPlatform() override;

        /**
         * \brief 创建 macOS 线程对象
         * \return 返回 new 出的 OSXThread，所有权归调用方
         */
        virtual IThread *createPlatformThread() override;

        /**
         * \brief 创建 macOS 临界区对象
         * \return 返回 new 出的 OSXCriticalSection，所有权归调用方
         */
        virtual ICriticalSection *createPlatformCriticalSection() override;

        /**
         * \brief 创建 macOS 互斥量对象
         * \return 返回 new 出的 OSXMutex，所有权归调用方
         */
        virtual IMutex *createPlatformMutex() override;

        /**
         * \brief 创建 macOS 递归互斥量对象
         * \return 返回 new 出的 OSXRecursiveMutex，所有权归调用方
         */
        virtual IRecursiveMutex *createPlatformRecursiveMutex() override;

        /**
         * \brief 创建 macOS 信号量对象
         * \return 返回 new 出的 OSXSemaphore，所有权归调用方
         */
        virtual ISemaphore *createPlatformSemaphore() override;

        /**
         * \brief 创建 POSIX 事件对象
         * \return 返回 new 出的 PosixEvent，所有权归调用方
         */
        virtual IEvent *createPlatformEvent() override;

        /**
         * \brief 创建 POSIX 条件变量对象
         * \return 返回 new 出的 PosixWaitCondition，所有权归调用方
         */
        virtual IWaitCondition *createPlatformWaitCondition() override;

        /**
         * \brief 创建 POSIX 进程对象
         * \return 返回 new 出的 PosixProcess，所有权归调用方
         */
        virtual IProcess *createPlatformProcess() override;

        /**
         * \brief 创建 POSIX 本地化对象
         * \return 返回 new 出的 PosixLocale，所有权归调用方
         */
        virtual ILocale *createPlatformLocale() override;

        /**
         * \brief 创建 macOS 文件系统监视对象
         * \return 返回 new 出的 OSXFSMonitor，所有权归调用方
         */
        virtual IFSMonitor *createFileSystemMonitor() override;

        /**
         * \brief 创建 macOS 打包资源管理器
         * \return 返回 new 出的 OSXAssetManager，所有权归调用方
         */
		virtual IZipAssetManager *createPlatformZipAssetManager() override;

        /**
         * \brief 创建 Unix 动态库对象
         * \return 返回 new 出的 UnixSharedLibrary，所有权归调用方
         */
        virtual ISharedLibrary *createPlatformSharedLibrary() override;

        /**
         * \brief 创建 macOS 系统服务对象
         * \return 返回 new 出的 OSXSystemServices，所有权归调用方
         */
        virtual ISystemServices *createPlatformSystemServices() override;

        /**
         * \brief 创建 macOS 系统文件对话框对象
         * \return 返回 new 出的 OSXFileDialog，所有权归调用方
         */
        virtual IPlatformFileDialog *createPlatformFileDialog() override;

        /**
         * \brief 返回本工厂对应的平台枚举
         * \return 固定返回 E_PLATFORM_OSX
         */
		virtual EPlatform getPlatform() override;

    };
}


#endif  /*__T3D_OSX_FACTORY_H__*/
