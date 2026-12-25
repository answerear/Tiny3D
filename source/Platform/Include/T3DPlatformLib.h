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


#ifndef __T3D_PLATFORM_LIB_H__
#define __T3D_PLATFORM_LIB_H__

#include <T3DType.h>
#include <T3DMacro.h>
#include <T3DCommonErrorDef.h>
#include <T3DPlatformErrorDef.h>
#include <T3DPlatform.h>
#include <T3DNoncopyable.h>
#include <Application/T3DAppKeyboard.h>
#include <Application/T3DAppEvents.h>
#include <Application/T3DApplication.h>
#include <Application/T3DConsoleApplication.h>
#include <Application/T3DWindowApplication.h>
#include <Window/T3DWindow.h>
#include <Time/T3DTimerManager.h>
#include <Time/T3DDateTime.h>
#include <Time/T3DTimerListener.h>
#include <IO/T3DDataStream.h>
#include <IO/T3DFileDataStream.h>
#include <IO/T3DMemoryDataStream.h>
#include <IO/T3DDir.h>
#include <IO/T3DFileSystemMonitor.h>
#include <Asset/T3DZipAssetManager.h>
#include <System/T3DSystemServices.h>
#include <Dialog/T3DFileDialog.h>
#include <Console/T3DConsole.h>
#include <Device/T3DDeviceInfo.h>
#include <Thread/T3DQueuedJob.h>
#include <Thread/T3DQueuedJobPool.h>
#include <Thread/T3DQueuedThread.h>
#include <Thread/T3DRunnable.h>
#include <Thread/T3DRunnableThread.h>
#include <Thread/T3DSyncObject.h>
#include <Thread/T3DThreadConstant.h>
#include <Thread/T3DThreadManager.h>
#include <Process/T3DProcess.h>
#include <SharedLibrary/T3DSharedLibrary.h>
#include <SharedLibrary/T3DEnvironment.h>
#include <Locale/T3DLocale.h>
#include <Network/T3DSocket.h>
#include <Memory/T3DMemory.h>

#endif  /*__T3D_PLATFORM_LIB_H__*/
