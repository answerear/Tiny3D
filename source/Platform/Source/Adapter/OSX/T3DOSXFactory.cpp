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

#include "T3DOSXFactory.h"
#include "Adapter/Common/T3DSDLApplication.h"
#include "Adapter/Common/T3DTimerService.h"
#include "Adapter/Desktop/T3DSDLDesktopWindow.h"
#include "Adapter/Unix/T3DUnixTime.h"
#include "Adapter/Unix/T3DPosixProcess.h"
#include "Adapter/Unix/T3DPosixLocale.h"
#include "Adapter/Unix/T3DPosixSyncObject.h"
#include "Adapter/Unix/T3DUnixSharedLibrary.h"
#include "Adapter/OSX/T3DOSXDir.h"
#include "Adapter/OSX/T3DOSXDeviceInfo.h"
#include "Adapter/OSX/T3DOSXConsole.h"
#include "Adapter/OSX/T3DOSXPlatform.h"
#include "Adapter/OSX/T3DOSXThread.h"
#include "Adapter/OSX/T3DOSXSyncObject.h"
#include "Adapter/OSX/T3DOSXFSMonitor.h"
#include "Adapter/OSX/T3DOSXAssetManager.h"
#include "Adapter/OSX/T3DOSXSystemServices.h"
#include "Adapter/OSX/T3DOSXFileDialog.h"

namespace Tiny3D
{
    OSXFactory::OSXFactory()
    {
		
    }

    OSXFactory::~OSXFactory()
    {

    }

    IApplication *OSXFactory::createPlatformApplication()
    {
        return T3D_NEW SDLApplication();
    }

    IWindow *OSXFactory::createPlatformWindow()
    {
        return T3D_NEW SDLDesktopWindow();
    }
	
	ITime *OSXFactory::createPlatformTime()
	{
		return T3D_NEW UnixTime();
	}
    
    ITimerService *OSXFactory::createPlatformTimerService()
    {
        return T3D_NEW TimerService();
    }
	
	IDir *OSXFactory::createPlatformDir()
	{
		return T3D_NEW OSXDir();
	}
	
	IDeviceInfo *OSXFactory::createPlatformDeviceInfo()
	{
		return T3D_NEW OSXDeviceInfo();
	}
	
	IConsole *OSXFactory::createPlatformConsole()
	{
		return T3D_NEW OSXConsole();
	}

    IPlatform *OSXFactory::createPlatform()
    {
        return T3D_NEW OSXPlatform();
    }

    IThread *OSXFactory::createPlatformThread()
    {
        return T3D_NEW OSXThread();
    }

    ICriticalSection *OSXFactory::createPlatformCriticalSection()
    {
        return T3D_NEW OSXCriticalSection();
    }

    IMutex *OSXFactory::createPlatformMutex()
    {
        return T3D_NEW OSXMutex();
    }

    IRecursiveMutex *OSXFactory::createPlatformRecursiveMutex()
    {
        return T3D_NEW OSXRecursiveMutex();
    }

    ISemaphore *OSXFactory::createPlatformSemaphore()
    {
        return T3D_NEW OSXSemaphore();
    }

    IEvent *OSXFactory::createPlatformEvent()
    {
        return T3D_NEW PosixEvent();
    }

    IWaitCondition *OSXFactory::createPlatformWaitCondition()
    {
        return T3D_NEW PosixWaitCondition();
    }

    IProcess *OSXFactory::createPlatformProcess()
    {
        return T3D_NEW PosixProcess();
    }

    ILocale *OSXFactory::createPlatformLocale()
    {
        return T3D_NEW PosixLocale();
    }

    IFSMonitor *OSXFactory::createFileSystemMonitor()
    {
        return T3D_NEW OSXFSMonitor();
    }

	IZipAssetManager *OSXFactory::createPlatformZipAssetManager()
	{
		return T3D_NEW OSXAssetManager();
	}

    ISharedLibrary *OSXFactory::createPlatformSharedLibrary()
    {
        return T3D_NEW UnixSharedLibrary();
    }

    ISystemServices *OSXFactory::createPlatformSystemServices()
    {
        return T3D_NEW OSXSystemServices();
    }

    IPlatformFileDialog *OSXFactory::createPlatformFileDialog()
    {
        return T3D_NEW OSXFileDialog();
    }

    EPlatform OSXFactory::getPlatform()
    {
        return E_PLATFORM_OSX;
    }

    IFactory *createPlatformFactory()
    {
        return T3D_NEW OSXFactory();
    }
}
