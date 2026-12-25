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

#ifndef __T3D_ANDROID_FACTORY_H__
#define __T3D_ANDROID_FACTORY_H__


#include "Adapter/T3DFactoryInterface.h"


namespace Tiny3D
{
    /**
     * \brief Android 平台工厂，用 T3D_NEW 创建各平台对象
     */
    class AndroidFactory : public IFactory
    {
    public:
        /**
         * \brief 构造工厂，函数体为空
         */
        AndroidFactory();

        /**
         * \brief 析构，函数体为空
         */
        virtual ~AndroidFactory();

        /**
         * \brief 创建 AndroidPlatform
         * \return T3D_NEW 得到的 AndroidPlatform 指针
         */
        virtual IPlatform *createPlatform() override;

        /**
         * \brief 创建 SDLApplication
         * \return T3D_NEW 得到的 SDLApplication 指针
         */
        virtual IApplication *createPlatformApplication() override;

        /**
         * \brief 创建 SDLMobileWindow
         * \return T3D_NEW 得到的 SDLMobileWindow 指针
         */
        virtual IWindow *createPlatformWindow() override;

        /**
         * \brief 创建 UnixTime
         * \return T3D_NEW 得到的 UnixTime 指针
         */
        virtual ITime *createPlatformTime() override;

        /**
         * \brief 创建 TimerService
         * \return T3D_NEW 得到的 TimerService 指针
         */
        virtual ITimerService *createPlatformTimerService() override;

        /**
         * \brief 创建 AndroidDir
         * \return T3D_NEW 得到的 AndroidDir 指针
         */
        virtual IDir *createPlatformDir() override;

        /**
         * \brief 创建 AndroidDeviceInfo
         * \return T3D_NEW 得到的 AndroidDeviceInfo 指针
         */
        virtual IDeviceInfo *createPlatformDeviceInfo() override;

        /**
         * \brief 创建 AndroidConsole
         * \return T3D_NEW 得到的 AndroidConsole 指针
         */
        virtual IConsole *createPlatformConsole() override;

        /**
         * \brief 创建 AndroidThread
         * \return T3D_NEW 得到的 AndroidThread 指针
         */
        virtual IThread *createPlatformThread() override;

        /**
         * \brief 创建 AndroidCriticalSection
         * \return T3D_NEW 得到的 AndroidCriticalSection 指针
         */
        virtual ICriticalSection *createPlatformCriticalSection() override;

        /**
         * \brief 创建 AndroidMutex
         * \return T3D_NEW 得到的 AndroidMutex 指针
         */
        virtual IMutex *createPlatformMutex() override;

        /**
         * \brief 创建 AndroidRecursiveMutex
         * \return T3D_NEW 得到的 AndroidRecursiveMutex 指针
         */
        virtual IRecursiveMutex *createPlatformRecursiveMutex() override;

        /**
         * \brief 创建 AndroidSemaphore（使用头文件中的默认初始计数与最大计数）
         * \return T3D_NEW 得到的 AndroidSemaphore 指针
         */
        virtual ISemaphore *createPlatformSemaphore() override;

        /**
         * \brief 创建 PosixEvent
         * \return T3D_NEW 得到的 PosixEvent 指针
         */
        virtual IEvent *createPlatformEvent() override;

        /**
         * \brief 创建 PosixWaitCondition
         * \return T3D_NEW 得到的 PosixWaitCondition 指针
         */
        virtual IWaitCondition *createPlatformWaitCondition() override;

        /**
         * \brief 创建 PosixProcess
         * \return T3D_NEW 得到的 PosixProcess 指针
         */
        virtual IProcess *createPlatformProcess() override;

        /**
         * \brief 创建 PosixLocale
         * \return T3D_NEW 得到的 PosixLocale 指针
         */
        virtual ILocale *createPlatformLocale() override;

        /**
         * \brief 创建 AndroidFSMonitor
         * \return T3D_NEW 得到的 AndroidFSMonitor 指针
         */
        virtual IFSMonitor *createFileSystemMonitor() override;

        /**
         * \brief 创建 AndroidAssetManager
         * \return T3D_NEW 得到的 AndroidAssetManager 指针
         */
        virtual IZipAssetManager *createPlatformZipAssetManager() override;

        /**
         * \brief 创建 UnixSharedLibrary
         * \return T3D_NEW 得到的 UnixSharedLibrary 指针
         */
        virtual ISharedLibrary *createPlatformSharedLibrary() override;

        /**
         * \brief Android 平台当前不提供桌面系统服务适配器
         * \return 固定返回 nullptr
         */
        virtual ISystemServices *createPlatformSystemServices() override;

        /**
         * \brief Android 平台当前不提供系统文件对话框适配器
         * \return 固定返回 nullptr
         */
        virtual IPlatformFileDialog *createPlatformFileDialog() override;

        /**
         * \brief 返回当前工厂对应的平台
         * \return E_PLATFORM_ANDROID
         */
        virtual EPlatform getPlatform() override;

    protected:

    };
}


#endif  /*__T3D_ANDROID_FACTORY_H__*/