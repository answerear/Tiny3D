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

#include "Adapter/Windows/T3DWin32Process.h"

#include <filesystem>
#include <windows.h>

#include "Process/T3DProcess.h"
#include "T3DDir.h"
#include "T3DLocale.h"
#include "T3DPlatformErrorDef.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    Win32Process::Win32Process()
    {

    }

    //--------------------------------------------------------------------------

    Win32Process::~Win32Process()
    {
        if (mThread != nullptr)
        {
            ::CloseHandle(mThread);
        }
        
        if (mProcess != nullptr)
        {
            ::CloseHandle(mProcess);
        }
    }

    //--------------------------------------------------------------------------

    ulong_t Win32Process::getID() const
    {
        return mProcessID;
    }

    //--------------------------------------------------------------------------

    const String &Win32Process::getName() const
    {
        return mProcessName;
    }

    //--------------------------------------------------------------------------

    TResult Win32Process::start(const String &exePath, const String &cmdList)
    {
        TResult ret = T3D_OK;

        do
        {
            STARTUPINFO si;
            memset(&si, 0, sizeof(STARTUPINFO));

            PROCESS_INFORMATION pi;
            memset(&pi, 0, sizeof(PROCESS_INFORMATION));

            // 子进程用 GetCommandLine 自己拆 argv。exe 路径含空格时必须加引号，
            // 否则 VS 会把 Program Files (x86)\...\devenv.exe 当成多个要打开的文件。
            String fullCmdList = exePath;
            if (fullCmdList.empty() || fullCmdList.front() != '"')
            {
                fullCmdList = "\"" + exePath + "\"";
            }
            if (!cmdList.empty())
            {
                fullCmdList += " ";
                fullCmdList += cmdList;
            }

            String ascFullCmdList = T3D_LOCALE.UTF8ToANSI(fullCmdList);
            String ascExePath = T3D_LOCALE.UTF8ToANSI(exePath);
            if (!::CreateProcess(ascExePath.c_str(), const_cast<char*>(ascFullCmdList.c_str()), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
            {
                DWORD dwError = ::GetLastError();
                ret = T3D_ERR_PROCESS_CREATED;
                break;
            }

            mProcess = pi.hProcess;
            mThread = pi.hThread;
            mProcessID = pi.dwProcessId;

            String path;
            Dir::parsePath(exePath, path, mProcessName);
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult Win32Process::start(const ProcessStartInfo &info)
    {
        // TODO(Win32): 使用 CreateProcessW + Job Object + 独立 stdout/stderr 管道与并发读线程实现
        (void)info;
        return T3D_ERR_NOT_IMPLEMENT;
    }

    //--------------------------------------------------------------------------

    TResult Win32Process::takeOutput(ProcessOutput &out)
    {
        // TODO(Win32): 非阻塞取走双流增量 UTF-8 输出缓冲与截断标记
        out.stdoutText.clear();
        out.stderrText.clear();
        out.truncated = false;
        return T3D_ERR_NOT_IMPLEMENT;
    }

    //--------------------------------------------------------------------------

    TResult Win32Process::startDetached(const String &exePath,
                                        const TArray<String> &args,
                                        const String &workingDir)
    {
        // TODO(Win32): 使用 CreateProcessW(DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP) 实现脱离启动
        (void)exePath;
        (void)args;
        (void)workingDir;
        return T3D_ERR_NOT_IMPLEMENT;
    }
    
    //--------------------------------------------------------------------------

    TResult Win32Process::wait(uint32_t timeout)
    {
        TResult ret = T3D_ERR_TIMEOUT;

        do
        {
            if (mProcess == nullptr)
            {
                ret = T3D_ERR_NATIVE_OBJECT_NOT_CREATED;
                break;
            }

            if (::WaitForSingleObject(mProcess, timeout) == WAIT_OBJECT_0)
            {
                ret = T3D_OK;
            }
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult Win32Process::terminate(int32_t exitCode)
    {
        TResult ret = T3D_OK;
        
        if (mProcess != nullptr)
        {
            if (!::TerminateProcess(mProcess, exitCode))
            {
                ret = T3D_ERR_PROCESS_TERMINATED;
            }
            else
            {
                ::CloseHandle(mThread);
                mThread = nullptr;
                ::CloseHandle(mProcess);
                mProcess = nullptr;
            }
        }
        
        return ret;
    }

    //------------------------------------------    --------------------------------

    uint32_t Win32Process::getExitCode() const
    {
        DWORD exitCode = -1;
        
        if (mProcess != nullptr)
        {
            ::GetExitCodeProcess(mProcess, &exitCode);
        }

        return exitCode;
    }

    //--------------------------------------------------------------------------
}
