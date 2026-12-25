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

#ifndef __T3D_LINUX_FACTORY_H__
#define __T3D_LINUX_FACTORY_H__


#include "Adapter/T3DFactoryInterface.h"


namespace Tiny3D
{
    /**
     * \brief Linux 平台对象工厂
     */
    class LinuxFactory : public IFactory
    {
    public:
        /// 默认构造，函数体为空
        LinuxFactory();

        /// 析构，函数体为空
        virtual ~LinuxFactory();

        /**
         * \brief 创建 SDL 应用对象
         * \return 返回 new SDLApplication()。本函数不保存该指针
         */
        virtual IApplication *createPlatformApplication() override;

        /**
         * \brief 创建 SDL 桌面窗口
         * \return 返回 new SDLDesktopWindow()。本函数不保存该指针
         */
        virtual IWindow *createPlatformWindow() override;

        /**
         * \brief 创建 Unix 时间对象
         * \return 返回 new UnixTime()。本函数不保存该指针
         */
        virtual ITime *createPlatformTime() override;

        /**
         * \brief 创建定时器服务
         * \return 返回 new TimerService()。本函数不保存该指针
         */
        virtual ITimerService *createPlatformTimerService() override;

        /**
         * \brief 创建 Linux 目录对象
         * \return 返回 new LinuxDir()。本函数不保存该指针
         */
        virtual IDir *createPlatformDir() override;

        /**
         * \brief 创建设备信息对象
         * \return 返回 new LinuxDeviceInfo()。本函数不保存该指针
         */
        virtual IDeviceInfo *createPlatformDeviceInfo() override;

        /**
         * \brief 创建 Linux 控制台对象
         * \return 返回 new LinuxConsole()。本函数不保存该指针
         */
        virtual IConsole *createPlatformConsole() override;

        /**
         * \brief 创建 POSIX 进程对象
         * \return 返回新分配的 PosixProcess，所有权归调用方
         */
        virtual IProcess *createPlatformProcess() override;

        /**
         * \brief Linux 工厂不创建 Zip 资源管理器
         * \return 始终返回 nullptr
         */
        virtual IZipAssetManager *createPlatformZipAssetManager() override;

        /**
         * \brief 创建 Unix 动态库加载对象
         * \return 返回 new UnixSharedLibrary()。本函数不保存该指针
         */
        virtual ISharedLibrary *createPlatformSharedLibrary() override;

        /**
         * \brief 创建 Linux 系统服务对象
         * \return 返回新分配的 LinuxSystemServices，所有权归调用方
         */
        virtual ISystemServices *createPlatformSystemServices() override;

        /**
         * \brief 创建 Linux 系统文件对话框对象
         * \return 返回新分配的 LinuxFileDialog，所有权归调用方
         */
        virtual IPlatformFileDialog *createPlatformFileDialog() override;

        /**
         * \brief 返回 Linux 平台枚举
         * \return E_PLATFORM_LINUX
         */
        virtual EPlatform getPlatform() override;

    protected:

    };
}


#endif  /*__T3D_LINUX_FACTORY_H__*/
