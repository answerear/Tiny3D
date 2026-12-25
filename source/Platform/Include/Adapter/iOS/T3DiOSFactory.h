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

#ifndef __T3D_IOS_FACTORY_H__
#define __T3D_IOS_FACTORY_H__


#include "Adapter/T3DFactoryInterface.h"


namespace Tiny3D
{
    /**
     * \brief iOS 平台适配对象的工厂
     */
    class iOSFactory : public IFactory
    {
    public:
        /// 默认构造，函数体为空
        iOSFactory();

        /// 析构，函数体为空
        virtual ~iOSFactory();

        /**
         * \brief 创建 SDL 应用程序对象
         * \return 返回 new 出的 SDLApplication，所有权归调用方
         */
        virtual IApplication *createPlatformApplication() override;

        /**
         * \brief 创建 SDL 移动端窗口对象
         * \return 返回 new 出的 SDLMobileWindow，所有权归调用方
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
         * \brief 创建 iOS 目录对象
         * \return 返回 new 出的 iOSDir，所有权归调用方
         */
        virtual IDir *createPlatformDir() override;

        /**
         * \brief 创建 iOS 设备信息对象
         * \return 返回 new 出的 iOSDeviceInfo，所有权归调用方
         */
        virtual IDeviceInfo *createPlatformDeviceInfo() override;

        /**
         * \brief 创建 iOS 控制台对象
         * \return 返回 new 出的 iOSConsole，所有权归调用方
         */
        virtual IConsole *createPlatformConsole() override;

        /**
         * \brief iOS 平台不支持子进程创建
         * \return 固定返回 nullptr
         */
        virtual IProcess *createPlatformProcess() override;

        /**
         * \brief 本平台不创建打包资源管理器
         * \return 固定返回 nullptr
         */
        virtual IZipAssetManager *createPlatformZipAssetManager() override;

        /**
         * \brief 创建 Unix 动态库对象
         * \return 返回 new 出的 UnixSharedLibrary，所有权归调用方
         */
        virtual ISharedLibrary *createPlatformSharedLibrary() override;

        /**
         * \brief iOS 平台当前不提供桌面系统服务适配器
         * \return 固定返回 nullptr
         */
        virtual ISystemServices *createPlatformSystemServices() override;

        /**
         * \brief iOS 平台当前不提供系统文件对话框适配器
         * \return 固定返回 nullptr
         */
        virtual IPlatformFileDialog *createPlatformFileDialog() override;

        /**
         * \brief 返回本工厂对应的平台枚举
         * \return 固定返回 E_PLATFORM_IOS
         */
        virtual EPlatform getPlatform() override;
    };
}


#endif  /*__T3D_IOS_FACTORY_H__*/
