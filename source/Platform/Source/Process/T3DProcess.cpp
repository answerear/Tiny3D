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


#include "Process/T3DProcess.h"
#include "T3DPlatformErrorDef.h"
#include "T3DPlatform.h"
#include "Adapter/T3DFactoryInterface.h"
#include "Adapter/T3DPlatformInterface.h"
#include "Adapter/T3DProcessInterface.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    Process::Process()
    {
        mProcess = T3D_PLATFORM_FACTORY.createPlatformProcess();
    }

    //--------------------------------------------------------------------------

    Process::~Process()
    {
        T3D_SAFE_DELETE(mProcess);
    }

    //--------------------------------------------------------------------------

    ulong_t Process::getID() const
    {
        if (mProcess != nullptr)
        {
            return mProcess->getID();
        }
        
        return 0;
    }

    //--------------------------------------------------------------------------

    const String &Process::getName() const
    {
        if (mProcess != nullptr)
        {
            return mProcess->getName();
        }
        static String empty;
        return empty;
    }

    //--------------------------------------------------------------------------

    TResult Process::start(const String &exePath, const String &cmdLine)
    {
        if (mProcess != nullptr)
        {
            return mProcess->start(exePath, cmdLine);
        }

        return T3D_ERR_IMPLEMENT_NOT_CREATED;
    }

    //--------------------------------------------------------------------------

    TResult Process::start(const ProcessStartInfo &info)
    {
        if (mProcess == nullptr)
        {
            return T3D_ERR_NOT_SUPPORT;
        }

        return mProcess->start(info);
    }

    //--------------------------------------------------------------------------

    TResult Process::takeOutput(ProcessOutput &out)
    {
        if (mProcess == nullptr)
        {
            out.stdoutText.clear();
            out.stderrText.clear();
            out.truncated = false;
            return T3D_ERR_NOT_SUPPORT;
        }

        return mProcess->takeOutput(out);
    }

    //--------------------------------------------------------------------------

    TResult Process::startDetached(const String &exePath,
                                   const TArray<String> &args,
                                   const String &workingDir)
    {
        IProcess *proc = T3D_PLATFORM_FACTORY.createPlatformProcess();
        if (proc == nullptr)
        {
            return T3D_ERR_NOT_SUPPORT;
        }

        TResult ret = proc->startDetached(exePath, args, workingDir);
        T3D_SAFE_DELETE(proc);
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult Process::wait(uint32_t timeout)
    {
        if (mProcess != nullptr)
        {
            return mProcess->wait(timeout);
        }

        return T3D_ERR_IMPLEMENT_NOT_CREATED;
    }

    //--------------------------------------------------------------------------

    TResult Process::terminate(int32_t exitCode)
    {
        if (mProcess != nullptr)
        {
            return mProcess->terminate(exitCode);
        }

        return T3D_ERR_IMPLEMENT_NOT_CREATED;
    }

    //--------------------------------------------------------------------------

    uint32_t Process::getExitCode() const
    {
        if (mProcess != nullptr)
        {
            return mProcess->getExitCode();
        }

        return -1;
    }

    //--------------------------------------------------------------------------

    ulong_t Process::getCurrentProcessID()
    {
        return T3D_PLATFORM.getPlatformImpl()->getCurrentProcessID();
    }

    //--------------------------------------------------------------------------

    const String &Process::getCurrentProcessName()
    {
        return T3D_PLATFORM.getPlatformImpl()->getCurrentProcessName();
    }

    //--------------------------------------------------------------------------

    void Process::traverseAllProcesses(const OnTraverseProcess &callback)
    {
        T3D_PLATFORM.getPlatformImpl()->traverseAllProcesses(callback);
    }

    //--------------------------------------------------------------------------

    bool Process::isProcessRunning(const String &procName)
    {
        bool isRunning = false;
        traverseAllProcesses(
            [&procName, &isRunning](ulong_t pid, const String &pname)
            {
                isRunning = (procName == pname);
                return isRunning;
            });
        return isRunning;
    }

    //--------------------------------------------------------------------------

    bool Process::isProcessRunning(ulong_t pid)
    {
        bool isRunning = false;
        traverseAllProcesses(
            [pid, &isRunning](ulong_t procID, const String &pname)
            {
                isRunning = (pid == procID);
                return isRunning;
            });
        return isRunning;
    }

    //--------------------------------------------------------------------------

    bool Process::isProcessRunning(ulong_t pid, const String &procName)
    {
        bool isRunning = false;
        traverseAllProcesses(
            [pid, &procName, &isRunning](ulong_t id, const String &name)
            {
                isRunning = (id == pid && name == procName);
                return isRunning;
            });
        return isRunning;
    }

    //--------------------------------------------------------------------------

    bool Process::wakeupProcess(ulong_t pid)
    {
        return T3D_PLATFORM.getPlatformImpl()->wakeupProcess(pid);
    }

    //--------------------------------------------------------------------------
}
