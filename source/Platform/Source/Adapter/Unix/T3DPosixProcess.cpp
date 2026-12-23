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

#include "Adapter/Unix/T3DPosixProcess.h"
#include "IO/T3DDir.h"
#include "T3DCommonErrorDef.h"
#include <chrono>
#include <errno.h>
#include <unistd.h>
#include <sys/wait.h>
#include <signal.h>
#include <string.h>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        void parseCommandLineArgs(const String &cmdLine, std::vector<String> &outArgs)
        {
            String current;
            bool inToken = false;
            bool inSingleQuote = false;
            bool inDoubleQuote = false;

            for (size_t i = 0; i < cmdLine.size(); ++i)
            {
                const char c = cmdLine[i];
                if (inSingleQuote)
                {
                    if (c == '\'')
                    {
                        inSingleQuote = false;
                    }
                    else
                    {
                        current.push_back(c);
                    }
                }
                else if (inDoubleQuote)
                {
                    if (c == '\\' && i + 1 < cmdLine.size() &&
                        (cmdLine[i + 1] == '"' || cmdLine[i + 1] == '\\'))
                    {
                        current.push_back(cmdLine[++i]);
                    }
                    else if (c == '"')
                    {
                        inDoubleQuote = false;
                    }
                    else
                    {
                        current.push_back(c);
                    }
                }
                else
                {
                    if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
                    {
                        if (inToken)
                        {
                            outArgs.push_back(current);
                            current.clear();
                            inToken = false;
                        }
                    }
                    else if (c == '\'')
                    {
                        inSingleQuote = true;
                        inToken = true;
                    }
                    else if (c == '"')
                    {
                        inDoubleQuote = true;
                        inToken = true;
                    }
                    else if (c == '\\' && i + 1 < cmdLine.size())
                    {
                        current.push_back(cmdLine[++i]);
                        inToken = true;
                    }
                    else
                    {
                        current.push_back(c);
                        inToken = true;
                    }
                }
            }

            if (inToken)
            {
                outArgs.push_back(current);
            }
        }
    }

    //--------------------------------------------------------------------------

    PosixProcess::PosixProcess()
        : mPid(-1)
        , mExitCode(0)
        , mRunning(false)
    {
    }

    //--------------------------------------------------------------------------

    PosixProcess::~PosixProcess()
    {
        if (mRunning && mPid > 0)
        {
            int status = 0;
            if (waitpid(mPid, &status, WNOHANG) == mPid)
            {
                mRunning = false;
            }
        }
    }

    //--------------------------------------------------------------------------

    ulong_t PosixProcess::getID() const
    {
        return (ulong_t)mPid;
    }

    //--------------------------------------------------------------------------

    const String &PosixProcess::getName() const
    {
        return mName;
    }

    //--------------------------------------------------------------------------

    TResult PosixProcess::start(const String &exePath, const String &cmdLine)
    {
        TResult ret = T3D_OK;

        do
        {
            if (mRunning)
            {
                ret = T3D_ERR_FAIL;
                break;
            }

            if (exePath.empty())
            {
                ret = T3D_ERR_INVALID_PARAM;
                break;
            }

            // Parse command line into arguments (supports quotes & escapes)
            std::vector<String> args;
            args.push_back(exePath);

            if (!cmdLine.empty())
            {
                parseCommandLineArgs(cmdLine, args);
            }

            // Build argv array
            std::vector<char *> argv;
            argv.reserve(args.size() + 1);
            for (auto &arg : args)
            {
                argv.push_back(const_cast<char *>(arg.c_str()));
            }
            argv.push_back(nullptr);

            pid_t pid = fork();
            if (pid < 0)
            {
                ret = T3D_ERR_FAIL;
                break;
            }
            else if (pid == 0)
            {
                // Child process
                execvp(exePath.c_str(), argv.data());
                // If execvp returns, it failed
                _exit(127);
            }
            else
            {
                // Parent process
                mPid = pid;
                mRunning = true;
                String dir;
                Dir::parsePath(exePath, dir, mName);
            }
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult PosixProcess::wait(uint32_t timeout)
    {
        TResult ret = T3D_OK;

        do
        {
            if (!mRunning || mPid <= 0)
            {
                ret = T3D_ERR_FAIL;
                break;
            }

            int status = 0;

            if (timeout == (uint32_t)-1)
            {
                // Infinite wait (retry on EINTR)
                pid_t result = 0;
                do
                {
                    result = waitpid(mPid, &status, 0);
                } while (result < 0 && errno == EINTR);

                if (result != mPid)
                {
                    ret = T3D_ERR_FAIL;
                    break;
                }
            }
            else
            {
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout);
                bool exited = false;

                for (;;)
                {
                    pid_t result = waitpid(mPid, &status, WNOHANG);
                    if (result == mPid)
                    {
                        exited = true;
                        break;
                    }
                    else if (result < 0)
                    {
                        if (errno == EINTR)
                        {
                            continue;
                        }
                        ret = T3D_ERR_FAIL;
                        break;
                    }

                    if (std::chrono::steady_clock::now() >= deadline)
                    {
                        ret = T3D_ERR_TIMEOUT;
                        break;
                    }

                    usleep(5000);
                }

                if (!exited)
                {
                    break;
                }
            }

            if (ret == T3D_OK)
            {
                if (WIFEXITED(status))
                {
                    mExitCode = static_cast<uint32_t>(WEXITSTATUS(status));
                }
                else if (WIFSIGNALED(status))
                {
                    mExitCode = static_cast<uint32_t>(128 + WTERMSIG(status));
                }
                else
                {
                    mExitCode = (uint32_t)-1;
                }
                mRunning = false;
            }
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult PosixProcess::terminate(int32_t exitCode)
    {
        TResult ret = T3D_OK;

        do
        {
            if (!mRunning || mPid <= 0)
            {
                ret = T3D_ERR_FAIL;
                break;
            }

            if (kill(mPid, SIGKILL) != 0 && errno != ESRCH)
            {
                ret = T3D_ERR_FAIL;
                break;
            }

            int status = 0;
            pid_t result = 0;
            do
            {
                result = waitpid(mPid, &status, 0);
            } while (result < 0 && errno == EINTR);

            mExitCode = (uint32_t)exitCode;
            mRunning = false;
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    uint32_t PosixProcess::getExitCode() const
    {
        return mExitCode;
    }

    //--------------------------------------------------------------------------
}
