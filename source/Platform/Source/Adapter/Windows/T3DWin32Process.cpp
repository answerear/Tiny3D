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

#include <windows.h>
#include <cstdio>
#include <map>
#include <vector>

#include "Process/T3DProcess.h"
#include "T3DDir.h"
#include "T3DLocale.h"
#include "T3DPlatformErrorDef.h"


namespace Tiny3D
{
    namespace
    {
        constexpr size_t kMaxStreamBufferBytes = 2 * 1024 * 1024;
        constexpr DWORD kReaderJoinTimeoutMs = 2000;
        constexpr DWORD kTerminateWaitTimeoutMs = 5000;

        void logProcessDiagnostic(const char *stage, DWORD errCode, const String &detail)
        {
            char header[256] = { 0 };
            snprintf(header, sizeof(header) - 1,
                     "[T3DWin32Process] %s (win32=%lu): ",
                     stage != nullptr ? stage : "error",
                     static_cast<unsigned long>(errCode));

            String msg(header);
            msg += detail;
            msg += "\n";

            if (Locale::getInstancePtr() != nullptr)
            {
                WString wMsg = T3D_LOCALE.UTF8ToUnicode(msg);
                ::OutputDebugStringW(wMsg.c_str());
            }
            else
            {
                ::OutputDebugStringA(msg.c_str());
            }
        }

        class ScopedHandle
        {
        public:
            ScopedHandle() = default;
            explicit ScopedHandle(HANDLE h) : mHandle(h) {}
            ~ScopedHandle() { reset(); }

            ScopedHandle(const ScopedHandle &) = delete;
            ScopedHandle &operator=(const ScopedHandle &) = delete;

            HANDLE get() const { return mHandle; }
            HANDLE *put()
            {
                reset();
                return &mHandle;
            }
            bool valid() const { return mHandle != nullptr && mHandle != INVALID_HANDLE_VALUE; }

            HANDLE release()
            {
                HANDLE h = mHandle;
                mHandle = nullptr;
                return h;
            }

            void reset(HANDLE h = nullptr)
            {
                if (mHandle != nullptr && mHandle != INVALID_HANDLE_VALUE)
                {
                    ::CloseHandle(mHandle);
                }
                mHandle = h;
            }

        private:
            HANDLE mHandle {nullptr};
        };

        class ScopedCritSecLock
        {
        public:
            explicit ScopedCritSecLock(CRITICAL_SECTION &cs) : mCS(cs)
            {
                ::EnterCriticalSection(&mCS);
            }
            ~ScopedCritSecLock()
            {
                ::LeaveCriticalSection(&mCS);
            }

            ScopedCritSecLock(const ScopedCritSecLock &) = delete;
            ScopedCritSecLock &operator=(const ScopedCritSecLock &) = delete;

        private:
            CRITICAL_SECTION &mCS;
        };

        bool strictUtf8ToWide(const String &src, WString &out)
        {
            out.clear();
            if (src.find('\0') != String::npos)
            {
                return false;
            }

            if (src.empty())
            {
                return true;
            }

            const int len = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                                  src.data(), static_cast<int>(src.size()),
                                                  nullptr, 0);
            if (len <= 0)
            {
                return false;
            }

            if (Locale::getInstancePtr() != nullptr)
            {
                out = T3D_LOCALE.UTF8ToUnicode(src);
                return !out.empty();
            }

            out.resize(static_cast<size_t>(len));
            const int written = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                                      src.data(), static_cast<int>(src.size()),
                                                      &out[0], len);
            if (written != len)
            {
                out.clear();
                return false;
            }
            return true;
        }

        String wideToUtf8(const WString &src)
        {
            if (src.empty())
            {
                return String();
            }

            if (Locale::getInstancePtr() != nullptr)
            {
                return T3D_LOCALE.UnicodeToUTF8(src);
            }

            const int len = ::WideCharToMultiByte(CP_UTF8, 0, src.data(), static_cast<int>(src.size()),
                                                  nullptr, 0, nullptr, nullptr);
            if (len <= 0)
            {
                return String();
            }

            String out(static_cast<size_t>(len), '\0');
            ::WideCharToMultiByte(CP_UTF8, 0, src.data(), static_cast<int>(src.size()),
                                  &out[0], len, nullptr, nullptr);
            return out;
        }

        struct CaseInsensitiveWLess
        {
            bool operator()(const WString &lhs, const WString &rhs) const
            {
                const int cmp = ::CompareStringOrdinal(lhs.data(), static_cast<int>(lhs.size()),
                                                       rhs.data(), static_cast<int>(rhs.size()),
                                                       TRUE);
                return cmp == CSTR_LESS_THAN;
            }
        };

        using EnvMap = std::map<WString, std::pair<WString, WString>, CaseInsensitiveWLess>;

        bool loadInheritedEnvironment(EnvMap &envMap)
        {
            LPWCH envBlock = ::GetEnvironmentStringsW();
            if (envBlock == nullptr)
            {
                return false;
            }

            const wchar_t *p = envBlock;
            while (*p != L'\0')
            {
                const size_t entryLen = wcslen(p);
                WString entry(p, entryLen);
                p += entryLen + 1;

                // Windows 环境中可能存在如 "=C:=C:\dir" 的驱动器工作目录隐藏条目
                const size_t searchStart = (!entry.empty() && entry[0] == L'=') ? 1 : 0;
                const size_t eqPos = entry.find(L'=', searchStart);
                if (eqPos == WString::npos || eqPos == 0)
                {
                    continue;
                }

                WString key = entry.substr(0, eqPos);
                WString val = entry.substr(eqPos + 1);
                envMap[key] = std::make_pair(key, std::move(val));
            }

            ::FreeEnvironmentStringsW(envBlock);
            return true;
        }

        TResult buildEnvironment(bool inheritEnvironment,
                                 const TMap<String, String> &overrides,
                                 std::vector<wchar_t> &outBlock,
                                 WString &outEffectivePath)
        {
            EnvMap envMap;
            if (inheritEnvironment)
            {
                if (!loadInheritedEnvironment(envMap))
                {
                    logProcessDiagnostic("GetEnvironmentStringsW", ::GetLastError(),
                                         "failed to snapshot parent environment");
                    return T3D_ERR_PROCESS_CREATED;
                }
            }

            for (const auto &kv : overrides)
            {
                const String &keyUtf8 = kv.first;
                const String &valUtf8 = kv.second;

                if (keyUtf8.empty() || keyUtf8.find('=') != String::npos)
                {
                    return T3D_ERR_INVALID_PARAM;
                }

                WString wKey;
                WString wVal;
                if (!strictUtf8ToWide(keyUtf8, wKey) || !strictUtf8ToWide(valUtf8, wVal))
                {
                    return T3D_ERR_INVALID_PARAM;
                }

                // 不区分大小写覆盖（若原存在 PATH，覆盖 Path 时不会产生重复键）
                envMap[wKey] = std::make_pair(wKey, std::move(wVal));
            }

            outEffectivePath.clear();
            auto pathIt = envMap.find(L"PATH");
            if (pathIt != envMap.end())
            {
                outEffectivePath = pathIt->second.second;
            }

            outBlock.clear();
            if (envMap.empty())
            {
                outBlock.push_back(L'\0');
                outBlock.push_back(L'\0');
                return T3D_OK;
            }

            for (const auto &entry : envMap)
            {
                const WString &k = entry.second.first;
                const WString &v = entry.second.second;
                outBlock.insert(outBlock.end(), k.begin(), k.end());
                outBlock.push_back(L'=');
                outBlock.insert(outBlock.end(), v.begin(), v.end());
                outBlock.push_back(L'\0');
            }
            outBlock.push_back(L'\0');
            return T3D_OK;
        }

        bool isAbsoluteWinPath(const WString &path)
        {
            if (path.size() >= 3 && path[1] == L':' && (path[2] == L'\\' || path[2] == L'/'))
            {
                const wchar_t drive = path[0];
                return (drive >= L'A' && drive <= L'Z') || (drive >= L'a' && drive <= L'z');
            }

            if (path.size() >= 2 && path[0] == L'\\' && path[1] == L'\\')
            {
                return true;
            }

            return false;
        }

        bool endsWithExeIgnoreCaseW(const WString &name)
        {
            if (name.size() < 4)
            {
                return false;
            }
            const wchar_t *suffix = name.c_str() + (name.size() - 4);
            return (::CompareStringOrdinal(suffix, 4, L".exe", 4, TRUE) == CSTR_EQUAL);
        }

        WString toFullPathW(const WString &path)
        {
            DWORD required = ::GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
            if (required == 0)
            {
                return path;
            }

            WString full(static_cast<size_t>(required), L'\0');
            DWORD written = ::GetFullPathNameW(path.c_str(), required, &full[0], nullptr);
            if (written > 0 && written < required)
            {
                full.resize(static_cast<size_t>(written));
                return full;
            }
            return path;
        }

        bool isExistingRegularFileW(const WString &path)
        {
            const DWORD attrs = ::GetFileAttributesW(path.c_str());
            return (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0);
        }

        TResult resolveExecutableW(const WString &wExePath,
                                   const WString &effectivePath,
                                   WString &outResolvedExe)
        {
            outResolvedExe.clear();
            if (wExePath.empty())
            {
                return T3D_ERR_INVALID_PARAM;
            }

            const bool hasPathSepOrDrive = (wExePath.find_first_of(L"\\/:") != WString::npos);
            if (hasPathSepOrDrive)
            {
                const DWORD attrs = ::GetFileAttributesW(wExePath.c_str());
                if (attrs == INVALID_FILE_ATTRIBUTES)
                {
                    return T3D_ERR_FILE_NOT_EXIST;
                }
                if ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0)
                {
                    return T3D_ERR_PROCESS_CREATED;
                }

                outResolvedExe = toFullPathW(wExePath);
                return T3D_OK;
            }

            // 裸工具名：仅从有效 PATH 的绝对目录按顺序解析（含 .exe 补全）
            if (effectivePath.empty())
            {
                return T3D_ERR_FILE_NOT_EXIST;
            }

            const bool hasExeExt = endsWithExeIgnoreCaseW(wExePath);
            const bool hasAnyDot = (wExePath.find(L'.') != WString::npos);

            size_t start = 0;
            while (start <= effectivePath.size())
            {
                size_t end = effectivePath.find(L';', start);
                if (end == WString::npos)
                {
                    end = effectivePath.size();
                }

                WString dir = effectivePath.substr(start, end - start);
                start = end + 1;

                // 去掉首尾空白与引号
                while (!dir.empty() && (dir.front() == L' ' || dir.front() == L'\t' || dir.front() == L'"'))
                {
                    dir.erase(dir.begin());
                }
                while (!dir.empty() && (dir.back() == L' ' || dir.back() == L'\t' || dir.back() == L'"'))
                {
                    dir.pop_back();
                }

                if (dir.empty() || !isAbsoluteWinPath(dir))
                {
                    continue;
                }

                if (dir.back() != L'\\' && dir.back() != L'/')
                {
                    dir.push_back(L'\\');
                }

                if (hasExeExt)
                {
                    WString candidate = dir + wExePath;
                    if (isExistingRegularFileW(candidate))
                    {
                        outResolvedExe = toFullPathW(candidate);
                        return T3D_OK;
                    }
                }
                else if (hasAnyDot)
                {
                    WString candidateExact = dir + wExePath;
                    if (isExistingRegularFileW(candidateExact))
                    {
                        outResolvedExe = toFullPathW(candidateExact);
                        return T3D_OK;
                    }

                    WString candidateExe = candidateExact + L".exe";
                    if (isExistingRegularFileW(candidateExe))
                    {
                        outResolvedExe = toFullPathW(candidateExe);
                        return T3D_OK;
                    }
                }
                else
                {
                    WString candidateExe = dir + wExePath + L".exe";
                    if (isExistingRegularFileW(candidateExe))
                    {
                        outResolvedExe = toFullPathW(candidateExe);
                        return T3D_OK;
                    }

                    WString candidateExact = dir + wExePath;
                    if (isExistingRegularFileW(candidateExact))
                    {
                        outResolvedExe = toFullPathW(candidateExact);
                        return T3D_OK;
                    }
                }
            }

            return T3D_ERR_FILE_NOT_EXIST;
        }

        // 按 Microsoft CRT 规则单独引用单个参数：
        // - 空串编码为 ""
        // - 双引号前的 n 个反斜杠编码为 2n + 1 个
        // - 结束引号前的尾部反斜杠翻倍
        WString quoteWindowsArg(const WString &arg)
        {
            if (arg.empty())
            {
                return L"\"\"";
            }

            WString out;
            out.reserve(arg.size() + 4);
            out.push_back(L'"');

            size_t backslashes = 0;
            for (wchar_t ch : arg)
            {
                if (ch == L'\\')
                {
                    ++backslashes;
                }
                else if (ch == L'"')
                {
                    out.append(backslashes * 2 + 1, L'\\');
                    out.push_back(L'"');
                    backslashes = 0;
                }
                else
                {
                    if (backslashes > 0)
                    {
                        out.append(backslashes, L'\\');
                        backslashes = 0;
                    }
                    out.push_back(ch);
                }
            }

            if (backslashes > 0)
            {
                out.append(backslashes * 2, L'\\');
            }

            out.push_back(L'"');
            return out;
        }

        TResult buildCommandLineBuffer(const WString &wResolvedExe,
                                       const TArray<String> &args,
                                       std::vector<wchar_t> &outCmdBuf)
        {
            WString cmdLine = quoteWindowsArg(wResolvedExe);
            for (const auto &arg : args)
            {
                WString wArg;
                if (!strictUtf8ToWide(arg, wArg))
                {
                    return T3D_ERR_INVALID_PARAM;
                }
                cmdLine.push_back(L' ');
                cmdLine += quoteWindowsArg(wArg);
            }

            outCmdBuf.assign(cmdLine.begin(), cmdLine.end());
            outCmdBuf.push_back(L'\0');
            return T3D_OK;
        }

        TResult validateWorkingDir(const String &workingDir, WString &outWorkDir)
        {
            outWorkDir.clear();
            if (workingDir.empty())
            {
                return T3D_OK;
            }

            if (!strictUtf8ToWide(workingDir, outWorkDir))
            {
                return T3D_ERR_INVALID_PARAM;
            }

            if (!isAbsoluteWinPath(outWorkDir))
            {
                logProcessDiagnostic("workingDir", ERROR_INVALID_PARAMETER,
                                     "working directory must be an absolute path: " + workingDir);
                return T3D_ERR_PROCESS_CREATED;
            }

            const DWORD attrs = ::GetFileAttributesW(outWorkDir.c_str());
            if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0)
            {
                logProcessDiagnostic("workingDir", ::GetLastError(),
                                     "working directory does not exist or is not a directory: " + workingDir);
                return T3D_ERR_PROCESS_CREATED;
            }

            return T3D_OK;
        }

        class IncrementalUtf8Decoder
        {
        public:
            void decode(const char *data, size_t len, String &out, bool &outHadInvalid)
            {
                if (len == 0)
                {
                    return;
                }

                String input;
                const unsigned char *bytes = nullptr;
                size_t totalLen = 0;

                if (!mPending.empty())
                {
                    input.reserve(mPending.size() + len);
                    input.append(mPending);
                    input.append(data, len);
                    mPending.clear();
                    bytes = reinterpret_cast<const unsigned char *>(input.data());
                    totalLen = input.size();
                }
                else
                {
                    bytes = reinterpret_cast<const unsigned char *>(data);
                    totalLen = len;
                }

                size_t i = 0;
                while (i < totalLen)
                {
                    const unsigned char b0 = bytes[i];
                    if (b0 <= 0x7Fu)
                    {
                        out.push_back(static_cast<char>(b0));
                        ++i;
                        continue;
                    }

                    size_t expectedLen = 0;
                    unsigned char minB1 = 0x80u;
                    unsigned char maxB1 = 0xBFu;

                    if (b0 >= 0xC2u && b0 <= 0xDFu)
                    {
                        expectedLen = 2;
                    }
                    else if (b0 == 0xE0u)
                    {
                        expectedLen = 3;
                        minB1 = 0xA0u;
                    }
                    else if ((b0 >= 0xE1u && b0 <= 0xECu) || (b0 >= 0xEEu && b0 <= 0xEFu))
                    {
                        expectedLen = 3;
                    }
                    else if (b0 == 0xEDu)
                    {
                        expectedLen = 3;
                        maxB1 = 0x9Fu;
                    }
                    else if (b0 == 0xF0u)
                    {
                        expectedLen = 4;
                        minB1 = 0x90u;
                    }
                    else if (b0 >= 0xF1u && b0 <= 0xF3u)
                    {
                        expectedLen = 4;
                    }
                    else if (b0 == 0xF4u)
                    {
                        expectedLen = 4;
                        maxB1 = 0x8Fu;
                    }
                    else
                    {
                        // 非法首字节
                        appendReplacement(out, outHadInvalid);
                        ++i;
                        continue;
                    }

                    // 逐字节校验已到达的续字节
                    size_t available = totalLen - i;
                    size_t checkCount = (available < expectedLen) ? available : expectedLen;
                    size_t badOffset = 0;

                    for (size_t k = 1; k < checkCount; ++k)
                    {
                        const unsigned char bk = bytes[i + k];
                        const unsigned char lo = (k == 1) ? minB1 : 0x80u;
                        const unsigned char hi = (k == 1) ? maxB1 : 0xBFu;
                        if (bk < lo || bk > hi)
                        {
                            badOffset = k;
                            break;
                        }
                    }

                    if (badOffset > 0)
                    {
                        // 仅消费已确认非法的前缀，保留 bytes[i + badOffset] 重新判定
                        appendReplacement(out, outHadInvalid);
                        i += badOffset;
                        continue;
                    }

                    if (available < expectedLen)
                    {
                        // 跨块拆分：保留未完成的前缀字节待下一块续接
                        mPending.assign(reinterpret_cast<const char *>(bytes + i), available);
                        break;
                    }

                    out.append(reinterpret_cast<const char *>(bytes + i), expectedLen);
                    i += expectedLen;
                }
            }

            void flush(String &out, bool &outHadInvalid)
            {
                if (!mPending.empty())
                {
                    appendReplacement(out, outHadInvalid);
                    mPending.clear();
                }
            }

        private:
            static void appendReplacement(String &out, bool &outHadInvalid)
            {
                out.append("\xEF\xBF\xBD", 3);
                outHadInvalid = true;
            }

            String mPending {};
        };

        void appendBoundedUtf8(String &target, const String &chunk, bool &outTruncated)
        {
            if (chunk.empty())
            {
                return;
            }

            if (target.size() + chunk.size() <= kMaxStreamBufferBytes)
            {
                target.append(chunk);
                return;
            }

            outTruncated = true;

            if (chunk.size() >= kMaxStreamBufferBytes)
            {
                size_t start = chunk.size() - kMaxStreamBufferBytes;
                while (start < chunk.size() && (static_cast<unsigned char>(chunk[start]) & 0xC0u) == 0x80u)
                {
                    ++start;
                }
                target.assign(chunk.data() + start, chunk.size() - start);
                return;
            }

            const size_t overflow = (target.size() + chunk.size()) - kMaxStreamBufferBytes;
            size_t eraseCount = overflow;
            while (eraseCount < target.size() && (static_cast<unsigned char>(target[eraseCount]) & 0xC0u) == 0x80u)
            {
                ++eraseCount;
            }
            target.erase(0, eraseCount);
            target.append(chunk);
        }
    }

    //--------------------------------------------------------------------------

    struct Win32Process::ManagedContext : public Allocator
    {
        enum class State
        {
            kIdle,
            kRunning,
            kExited
        };

        struct PipeReader
        {
            HANDLE hRead {nullptr};
            HANDLE hThread {nullptr};
            ManagedContext *ctx {nullptr};
            bool isStderr {false};
            volatile LONG stopRequested {0};
        };

        ManagedContext()
        {
            ::InitializeCriticalSection(&bufferLock);
        }

        ~ManagedContext()
        {
            ::DeleteCriticalSection(&bufferLock);
        }

        static DWORD WINAPI pipeReaderProc(LPVOID param)
        {
            PipeReader *reader = static_cast<PipeReader *>(param);
            if (reader == nullptr || reader->ctx == nullptr || reader->hRead == nullptr)
            {
                return 0;
            }

            ManagedContext *ctx = reader->ctx;
            IncrementalUtf8Decoder decoder;
            bool invalidLogged = false;
            char rawBuf[4096];

            while (::InterlockedCompareExchange(&reader->stopRequested, 0, 0) == 0)
            {
                DWORD bytesRead = 0;
                BOOL ok = ::ReadFile(reader->hRead, rawBuf, sizeof(rawBuf), &bytesRead, nullptr);
                if (!ok)
                {
                    const DWORD err = ::GetLastError();
                    if (err == ERROR_BROKEN_PIPE)
                    {
                        break;
                    }
                    if (err == ERROR_OPERATION_ABORTED &&
                        ::InterlockedCompareExchange(&reader->stopRequested, 0, 0) != 0)
                    {
                        ScopedCritSecLock lock(ctx->bufferLock);
                        ctx->truncated = true;
                        break;
                    }

                    logProcessDiagnostic(reader->isStderr ? "ReadFile(stderr)" : "ReadFile(stdout)",
                                         err, "pipe read failed");
                    {
                        ScopedCritSecLock lock(ctx->bufferLock);
                        ctx->readError = true;
                    }
                    break;
                }

                if (bytesRead == 0)
                {
                    break;
                }

                String decoded;
                decoded.reserve(bytesRead + 8);
                bool hadInvalid = false;
                decoder.decode(rawBuf, static_cast<size_t>(bytesRead), decoded, hadInvalid);

                if (hadInvalid && !invalidLogged)
                {
                    invalidLogged = true;
                    logProcessDiagnostic(reader->isStderr ? "UTF8(stderr)" : "UTF8(stdout)",
                                         0, "invalid UTF-8 byte sequence replaced with U+FFFD");
                }

                if (!decoded.empty())
                {
                    ScopedCritSecLock lock(ctx->bufferLock);
                    String &target = reader->isStderr ? ctx->stderrBuf : ctx->stdoutBuf;
                    appendBoundedUtf8(target, decoded, ctx->truncated);
                }
            }

            String tail;
            bool tailInvalid = false;
            decoder.flush(tail, tailInvalid);
            if (tailInvalid && !invalidLogged)
            {
                logProcessDiagnostic(reader->isStderr ? "UTF8(stderr)" : "UTF8(stdout)",
                                     0, "incomplete trailing UTF-8 sequence replaced with U+FFFD");
            }
            if (!tail.empty())
            {
                ScopedCritSecLock lock(ctx->bufferLock);
                String &target = reader->isStderr ? ctx->stderrBuf : ctx->stdoutBuf;
                appendBoundedUtf8(target, tail, ctx->truncated);
            }

            return 0;
        }

        void finishReader(PipeReader &reader, DWORD joinTimeoutMs)
        {
            if (reader.hThread != nullptr)
            {
                DWORD wr = ::WaitForSingleObject(reader.hThread, joinTimeoutMs);
                if (wr == WAIT_TIMEOUT)
                {
                    ::InterlockedExchange(&reader.stopRequested, 1);
                    {
                        ScopedCritSecLock lock(bufferLock);
                        truncated = true;
                    }

                    // 有界取消阻塞的 ReadFile，防止脱离的后代进程仍持有写端导致死等
                    for (int attempt = 0; attempt < 5; ++attempt)
                    {
                        ::CancelSynchronousIo(reader.hThread);
                        wr = ::WaitForSingleObject(reader.hThread, 200);
                        if (wr == WAIT_OBJECT_0)
                        {
                            break;
                        }
                    }

                    if (wr != WAIT_OBJECT_0)
                    {
                        logProcessDiagnostic(reader.isStderr ? "finishReader(stderr)" : "finishReader(stdout)",
                                             ::GetLastError(),
                                             "reader thread did not exit within bounded timeout");
                    }
                }

                ::CloseHandle(reader.hThread);
                reader.hThread = nullptr;
            }

            if (reader.hRead != nullptr)
            {
                ::CloseHandle(reader.hRead);
                reader.hRead = nullptr;
            }
        }

        void finishAllReadersAndCloseJob(HANDLE &procHandle, HANDLE &threadHandle)
        {
            finishReader(stdoutReader, kReaderJoinTimeoutMs);
            finishReader(stderrReader, kReaderJoinTimeoutMs);

            if (threadHandle != nullptr)
            {
                ::CloseHandle(threadHandle);
                threadHandle = nullptr;
            }

            if (procHandle != nullptr)
            {
                ::CloseHandle(procHandle);
                procHandle = nullptr;
            }

            if (hJob != nullptr)
            {
                ::CloseHandle(hJob);
                hJob = nullptr;
            }
        }

        State state {State::kIdle};
        HANDLE hJob {nullptr};
        uint32_t cachedExitCode {static_cast<uint32_t>(-1)};
        bool hasExitCode {false};

        PipeReader stdoutReader {};
        PipeReader stderrReader {};

        CRITICAL_SECTION bufferLock {};
        String stdoutBuf {};
        String stderrBuf {};
        bool truncated {false};
        bool readError {false};
    };

    //--------------------------------------------------------------------------

    Win32Process::Win32Process()
    {

    }

    //--------------------------------------------------------------------------

    Win32Process::~Win32Process()
    {
        if (mManaged != nullptr)
        {
            if (mManaged->state == ManagedContext::State::kRunning)
            {
                terminate(-1);
            }
            cleanupManagedContext();
            return;
        }

        // 旧重载语义保持不变：仅关闭非空句柄，不强制终止子进程
        if (mThread != nullptr)
        {
            ::CloseHandle(mThread);
            mThread = nullptr;
        }
        
        if (mProcess != nullptr)
        {
            ::CloseHandle(mProcess);
            mProcess = nullptr;
        }
    }

    //--------------------------------------------------------------------------

    void Win32Process::cleanupManagedContext()
    {
        if (mManaged != nullptr)
        {
            mManaged->finishAllReadersAndCloseJob(mProcess, mThread);
            T3D_SAFE_DELETE(mManaged);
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
            si.cb = sizeof(STARTUPINFO);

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
                (void)dwError;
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
        // 运行中重复启动直接拒绝，不破坏原任务
        if (mManaged != nullptr && mManaged->state == ManagedContext::State::kRunning)
        {
            return T3D_ERR_FAIL;
        }
        if (mManaged == nullptr && mProcess != nullptr)
        {
            if (::WaitForSingleObject(mProcess, 0) == WAIT_TIMEOUT)
            {
                return T3D_ERR_FAIL;
            }
            ::CloseHandle(mThread);
            mThread = nullptr;
            ::CloseHandle(mProcess);
            mProcess = nullptr;
        }

        // 1. 输入参数严格校验
        if (info.exePath.empty())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        WString wExeInput;
        if (!strictUtf8ToWide(info.exePath, wExeInput))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        std::vector<wchar_t> envBlock;
        WString effectivePath;
        TResult ret = buildEnvironment(info.inheritEnvironment, info.environment, envBlock, effectivePath);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        WString wWorkDir;
        ret = validateWorkingDir(info.workingDir, wWorkDir);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        WString wResolvedExe;
        ret = resolveExecutableW(wExeInput, effectivePath, wResolvedExe);
        if (T3D_FAILED(ret))
        {
            if (ret == T3D_ERR_PROCESS_CREATED)
            {
                logProcessDiagnostic("resolveExecutable", ERROR_ACCESS_DENIED,
                                     "target path is a directory: " + info.exePath);
            }
            return ret;
        }

        std::vector<wchar_t> cmdBuf;
        ret = buildCommandLineBuffer(wResolvedExe, info.args, cmdBuf);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        // 2. 创建独立 Job Object（随关闭终止全部后代）
        ScopedHandle hJob(::CreateJobObjectW(nullptr, nullptr));
        if (!hJob.valid())
        {
            logProcessDiagnostic("CreateJobObjectW", ::GetLastError(), info.exePath);
            return T3D_ERR_PROCESS_CREATED;
        }

        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jobLimits = {};
        jobLimits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!::SetInformationJobObject(hJob.get(), JobObjectExtendedLimitInformation,
                                       &jobLimits, sizeof(jobLimits)))
        {
            logProcessDiagnostic("SetInformationJobObject", ::GetLastError(), info.exePath);
            return T3D_ERR_PROCESS_CREATED;
        }

        // 3. 建立按需 stdout / stderr 管道及有效 NUL 设备句柄
        SECURITY_ATTRIBUTES inheritSa = {};
        inheritSa.nLength = sizeof(SECURITY_ATTRIBUTES);
        inheritSa.bInheritHandle = TRUE;
        inheritSa.lpSecurityDescriptor = nullptr;

        ScopedHandle hStdoutRead;
        ScopedHandle hStdoutWrite;
        ScopedHandle hStderrRead;
        ScopedHandle hStderrWrite;
        ScopedHandle hStdinNul;
        ScopedHandle hOutNul;

        hStdinNul.reset(::CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                      &inheritSa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!hStdinNul.valid())
        {
            logProcessDiagnostic("CreateFileW(NUL stdin)", ::GetLastError(), info.exePath);
            return T3D_ERR_PROCESS_CREATED;
        }

        if (!info.captureStdout || !info.captureStderr)
        {
            hOutNul.reset(::CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                        &inheritSa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
            if (!hOutNul.valid())
            {
                logProcessDiagnostic("CreateFileW(NUL out)", ::GetLastError(), info.exePath);
                return T3D_ERR_PROCESS_CREATED;
            }
        }

        if (info.captureStdout)
        {
            if (!::CreatePipe(hStdoutRead.put(), hStdoutWrite.put(), &inheritSa, 0))
            {
                logProcessDiagnostic("CreatePipe(stdout)", ::GetLastError(), info.exePath);
                return T3D_ERR_PROCESS_CREATED;
            }
            if (!::SetHandleInformation(hStdoutRead.get(), HANDLE_FLAG_INHERIT, 0))
            {
                logProcessDiagnostic("SetHandleInformation(stdout)", ::GetLastError(), info.exePath);
                return T3D_ERR_PROCESS_CREATED;
            }
        }

        if (info.captureStderr)
        {
            if (!::CreatePipe(hStderrRead.put(), hStderrWrite.put(), &inheritSa, 0))
            {
                logProcessDiagnostic("CreatePipe(stderr)", ::GetLastError(), info.exePath);
                return T3D_ERR_PROCESS_CREATED;
            }
            if (!::SetHandleInformation(hStderrRead.get(), HANDLE_FLAG_INHERIT, 0))
            {
                logProcessDiagnostic("SetHandleInformation(stderr)", ::GetLastError(), info.exePath);
                return T3D_ERR_PROCESS_CREATED;
            }
        }

        HANDLE stdInHandle = hStdinNul.get();
        HANDLE stdOutHandle = info.captureStdout ? hStdoutWrite.get() : hOutNul.get();
        HANDLE stdErrHandle = info.captureStderr ? hStderrWrite.get() : hOutNul.get();

        // 去重后构造 PROC_THREAD_ATTRIBUTE_HANDLE_LIST，只继承所需的标准句柄
        std::vector<HANDLE> inheritList;
        inheritList.reserve(3);
        inheritList.push_back(stdInHandle);
        if (stdOutHandle != stdInHandle)
        {
            inheritList.push_back(stdOutHandle);
        }
        if (stdErrHandle != stdInHandle && stdErrHandle != stdOutHandle)
        {
            inheritList.push_back(stdErrHandle);
        }

        SIZE_T attrListSize = 0;
        ::InitializeProcThreadAttributeList(nullptr, 1, 0, &attrListSize);
        if (attrListSize == 0)
        {
            logProcessDiagnostic("InitializeProcThreadAttributeList(size)", ::GetLastError(), info.exePath);
            return T3D_ERR_PROCESS_CREATED;
        }

        std::vector<uint8_t> attrListStorage(attrListSize, 0);
        LPPROC_THREAD_ATTRIBUTE_LIST attrList =
            reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrListStorage.data());

        if (!::InitializeProcThreadAttributeList(attrList, 1, 0, &attrListSize))
        {
            logProcessDiagnostic("InitializeProcThreadAttributeList", ::GetLastError(), info.exePath);
            return T3D_ERR_PROCESS_CREATED;
        }

        struct ScopedAttrListGuard
        {
            LPPROC_THREAD_ATTRIBUTE_LIST list {nullptr};
            ~ScopedAttrListGuard()
            {
                if (list != nullptr)
                {
                    ::DeleteProcThreadAttributeList(list);
                }
            }
        } attrGuard { attrList };

        if (!::UpdateProcThreadAttribute(attrList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                         inheritList.data(),
                                         inheritList.size() * sizeof(HANDLE),
                                         nullptr, nullptr))
        {
            logProcessDiagnostic("UpdateProcThreadAttribute", ::GetLastError(), info.exePath);
            return T3D_ERR_PROCESS_CREATED;
        }

        // 4. 以 CREATE_SUSPENDED 启动子进程，先加入 Job 再 ResumeThread
        STARTUPINFOEXW siEx = {};
        siEx.StartupInfo.cb = sizeof(STARTUPINFOEXW);
        siEx.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        siEx.StartupInfo.hStdInput = stdInHandle;
        siEx.StartupInfo.hStdOutput = stdOutHandle;
        siEx.StartupInfo.hStdError = stdErrHandle;
        siEx.lpAttributeList = attrList;

        PROCESS_INFORMATION pi = {};
        const DWORD creationFlags = CREATE_SUSPENDED
                                  | CREATE_UNICODE_ENVIRONMENT
                                  | EXTENDED_STARTUPINFO_PRESENT
                                  | CREATE_NO_WINDOW;

        BOOL created = ::CreateProcessW(
            wResolvedExe.c_str(),
            cmdBuf.data(),
            nullptr,
            nullptr,
            TRUE,
            creationFlags,
            envBlock.data(),
            wWorkDir.empty() ? nullptr : wWorkDir.c_str(),
            &siEx.StartupInfo,
            &pi);

        // 父端立即关闭子端句柄副本（无论成功或失败），确保子进程退出后管道能收到 EOF
        hStdoutWrite.reset();
        hStderrWrite.reset();
        hStdinNul.reset();
        hOutNul.reset();

        if (!created)
        {
            const DWORD err = ::GetLastError();
            logProcessDiagnostic("CreateProcessW", err, info.exePath);
            if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND)
            {
                return T3D_ERR_FILE_NOT_EXIST;
            }
            return T3D_ERR_PROCESS_CREATED;
        }

        ScopedHandle hProc(pi.hProcess);
        ScopedHandle hThread(pi.hThread);

        if (!::AssignProcessToJobObject(hJob.get(), hProc.get()))
        {
            const DWORD err = ::GetLastError();
            logProcessDiagnostic("AssignProcessToJobObject", err, info.exePath);
            ::TerminateProcess(hProc.get(), 1);
            ::WaitForSingleObject(hProc.get(), kTerminateWaitTimeoutMs);
            return T3D_ERR_PROCESS_CREATED;
        }

        // 清理上一次已退出的上下文，创建新上下文并启动读线程
        cleanupManagedContext();
        ManagedContext *ctx = T3D_NEW ManagedContext();
        if (ctx == nullptr)
        {
            ::TerminateJobObject(hJob.get(), 1);
            ::WaitForSingleObject(hProc.get(), kTerminateWaitTimeoutMs);
            return T3D_ERR_PROCESS_CREATED;
        }

        if (info.captureStdout)
        {
            ctx->stdoutReader.hRead = hStdoutRead.release();
            ctx->stdoutReader.ctx = ctx;
            ctx->stdoutReader.isStderr = false;
            ctx->stdoutReader.hThread = ::CreateThread(
                nullptr, 0, &ManagedContext::pipeReaderProc, &ctx->stdoutReader, 0, nullptr);
            if (ctx->stdoutReader.hThread == nullptr)
            {
                logProcessDiagnostic("CreateThread(stdout)", ::GetLastError(), info.exePath);
                ::TerminateJobObject(hJob.get(), 1);
                ::WaitForSingleObject(hProc.get(), kTerminateWaitTimeoutMs);
                ctx->finishReader(ctx->stdoutReader, kReaderJoinTimeoutMs);
                T3D_SAFE_DELETE(ctx);
                return T3D_ERR_PROCESS_CREATED;
            }
        }

        if (info.captureStderr)
        {
            ctx->stderrReader.hRead = hStderrRead.release();
            ctx->stderrReader.ctx = ctx;
            ctx->stderrReader.isStderr = true;
            ctx->stderrReader.hThread = ::CreateThread(
                nullptr, 0, &ManagedContext::pipeReaderProc, &ctx->stderrReader, 0, nullptr);
            if (ctx->stderrReader.hThread == nullptr)
            {
                logProcessDiagnostic("CreateThread(stderr)", ::GetLastError(), info.exePath);
                ::TerminateJobObject(hJob.get(), 1);
                ::WaitForSingleObject(hProc.get(), kTerminateWaitTimeoutMs);
                ctx->finishReader(ctx->stdoutReader, kReaderJoinTimeoutMs);
                ctx->finishReader(ctx->stderrReader, kReaderJoinTimeoutMs);
                T3D_SAFE_DELETE(ctx);
                return T3D_ERR_PROCESS_CREATED;
            }
        }

        if (::ResumeThread(hThread.get()) == static_cast<DWORD>(-1))
        {
            logProcessDiagnostic("ResumeThread", ::GetLastError(), info.exePath);
            ::TerminateJobObject(hJob.get(), 1);
            ::WaitForSingleObject(hProc.get(), kTerminateWaitTimeoutMs);
            HANDLE rawProc = hProc.release();
            HANDLE rawThread = hThread.release();
            ctx->hJob = hJob.release();
            ctx->finishAllReadersAndCloseJob(rawProc, rawThread);
            T3D_SAFE_DELETE(ctx);
            return T3D_ERR_PROCESS_CREATED;
        }

        ctx->hJob = hJob.release();
        ctx->state = ManagedContext::State::kRunning;
        ctx->cachedExitCode = static_cast<uint32_t>(-1);
        ctx->hasExitCode = false;

        mManaged = ctx;
        mProcess = hProc.release();
        mThread = hThread.release();
        mProcessID = pi.dwProcessId;

        String dirPart;
        Dir::parsePath(wideToUtf8(wResolvedExe), dirPart, mProcessName);

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Win32Process::takeOutput(ProcessOutput &out)
    {
        out.stdoutText.clear();
        out.stderrText.clear();
        out.truncated = false;

        if (mManaged == nullptr)
        {
            return T3D_OK;
        }

        bool hadError = false;
        {
            ScopedCritSecLock lock(mManaged->bufferLock);
            out.stdoutText.swap(mManaged->stdoutBuf);
            out.stderrText.swap(mManaged->stderrBuf);
            out.truncated = mManaged->truncated;
            mManaged->truncated = false;
            hadError = mManaged->readError;
            mManaged->readError = false;
        }

        return hadError ? T3D_ERR_FAIL : T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Win32Process::startDetached(const String &exePath,
                                        const TArray<String> &args,
                                        const String &workingDir)
    {
        if (exePath.empty())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        WString wExeInput;
        if (!strictUtf8ToWide(exePath, wExeInput))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        WString wWorkDir;
        TResult ret = validateWorkingDir(workingDir, wWorkDir);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        // 从父进程当前环境读取有效 PATH 以解析裸工具名
        EnvMap parentEnv;
        WString effectivePath;
        if (loadInheritedEnvironment(parentEnv))
        {
            auto pathIt = parentEnv.find(L"PATH");
            if (pathIt != parentEnv.end())
            {
                effectivePath = pathIt->second.second;
            }
        }

        WString wResolvedExe;
        ret = resolveExecutableW(wExeInput, effectivePath, wResolvedExe);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        std::vector<wchar_t> cmdBuf;
        ret = buildCommandLineBuffer(wResolvedExe, args, cmdBuf);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        DWORD creationFlags = DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP;

        // 若宿主 Job 强制随父退出，先确认能否脱离，否则报告不支持
        BOOL inJob = FALSE;
        bool requestedBreakaway = false;
        if (::IsProcessInJob(::GetCurrentProcess(), nullptr, &inJob) && inJob)
        {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION hostJobInfo = {};
            DWORD retLen = 0;
            if (::QueryInformationJobObject(nullptr, JobObjectExtendedLimitInformation,
                                            &hostJobInfo, sizeof(hostJobInfo), &retLen))
            {
                const DWORD flags = hostJobInfo.BasicLimitInformation.LimitFlags;
                const bool killsOnClose = (flags & JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE) != 0;
                if (killsOnClose)
                {
                    const bool allowExplicitBreakaway = (flags & JOB_OBJECT_LIMIT_BREAKAWAY_OK) != 0;
                    const bool allowSilentBreakaway = (flags & JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK) != 0;
                    if (!allowExplicitBreakaway && !allowSilentBreakaway)
                    {
                        logProcessDiagnostic("startDetached", ERROR_ACCESS_DENIED,
                                             "host Job enforces KILL_ON_JOB_CLOSE without breakaway");
                        return T3D_ERR_NOT_SUPPORT;
                    }
                    if (allowExplicitBreakaway)
                    {
                        creationFlags |= CREATE_BREAKAWAY_FROM_JOB;
                        requestedBreakaway = true;
                    }
                }
            }
        }

        STARTUPINFOW si = {};
        si.cb = sizeof(STARTUPINFOW);

        PROCESS_INFORMATION pi = {};
        BOOL created = ::CreateProcessW(
            wResolvedExe.c_str(),
            cmdBuf.data(),
            nullptr,
            nullptr,
            FALSE,
            creationFlags,
            nullptr,
            wWorkDir.empty() ? nullptr : wWorkDir.c_str(),
            &si,
            &pi);

        if (!created)
        {
            const DWORD err = ::GetLastError();
            logProcessDiagnostic("startDetached(CreateProcessW)", err, exePath);
            if (requestedBreakaway && err == ERROR_ACCESS_DENIED)
            {
                return T3D_ERR_NOT_SUPPORT;
            }
            if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND)
            {
                return T3D_ERR_FILE_NOT_EXIST;
            }
            return T3D_ERR_PROCESS_CREATED;
        }

        // 彻底脱离：立即关闭句柄，不写入当前实例成员，不加入任何 Job
        ::CloseHandle(pi.hThread);
        ::CloseHandle(pi.hProcess);
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------

    TResult Win32Process::wait(uint32_t timeout)
    {
        if (mManaged != nullptr)
        {
            if (mManaged->state == ManagedContext::State::kIdle)
            {
                return T3D_ERR_NATIVE_OBJECT_NOT_CREATED;
            }

            if (mManaged->state == ManagedContext::State::kExited)
            {
                return T3D_OK;
            }

            if (mProcess == nullptr)
            {
                return T3D_ERR_NATIVE_OBJECT_NOT_CREATED;
            }

            const DWORD waitRes = ::WaitForSingleObject(mProcess, timeout);
            if (waitRes == WAIT_TIMEOUT)
            {
                return T3D_ERR_TIMEOUT;
            }

            if (waitRes == WAIT_FAILED)
            {
                logProcessDiagnostic("WaitForSingleObject", ::GetLastError(), mProcessName);
                return T3D_ERR_FAIL;
            }

            if (waitRes == WAIT_OBJECT_0)
            {
                // 关闭句柄前先缓存退出码，不以 STILL_ACTIVE 判定存活
                DWORD exitCode = static_cast<DWORD>(-1);
                if (::GetExitCodeProcess(mProcess, &exitCode))
                {
                    mManaged->cachedExitCode = static_cast<uint32_t>(exitCode);
                    mManaged->hasExitCode = true;
                }

                mManaged->finishAllReadersAndCloseJob(mProcess, mThread);
                mManaged->state = ManagedContext::State::kExited;
                return T3D_OK;
            }

            return T3D_ERR_FAIL;
        }

        // 旧重载逻辑保持不变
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
        if (mManaged != nullptr)
        {
            if (mManaged->state != ManagedContext::State::kRunning)
            {
                return T3D_OK;
            }

            if (mProcess == nullptr)
            {
                mManaged->finishAllReadersAndCloseJob(mProcess, mThread);
                mManaged->state = ManagedContext::State::kExited;
                return T3D_OK;
            }

            // 检查自然退出竞态：若主进程已退出，先保留其实际退出码再清理 Job 后代
            bool alreadyExitedNaturally = (::WaitForSingleObject(mProcess, 0) == WAIT_OBJECT_0);
            if (alreadyExitedNaturally)
            {
                DWORD actualCode = static_cast<DWORD>(-1);
                if (::GetExitCodeProcess(mProcess, &actualCode))
                {
                    mManaged->cachedExitCode = static_cast<uint32_t>(actualCode);
                    mManaged->hasExitCode = true;
                }
            }

            TResult termRet = T3D_OK;
            if (mManaged->hJob != nullptr)
            {
                if (!::TerminateJobObject(mManaged->hJob, static_cast<UINT>(exitCode)))
                {
                    const DWORD err = ::GetLastError();
                    logProcessDiagnostic("TerminateJobObject", err, mProcessName);
                    if (!alreadyExitedNaturally && !::TerminateProcess(mProcess, static_cast<UINT>(exitCode)))
                    {
                        if (::WaitForSingleObject(mProcess, 0) != WAIT_OBJECT_0)
                        {
                            termRet = T3D_ERR_PROCESS_TERMINATED;
                        }
                    }
                }
            }
            else if (!alreadyExitedNaturally)
            {
                if (!::TerminateProcess(mProcess, static_cast<UINT>(exitCode)))
                {
                    if (::WaitForSingleObject(mProcess, 0) != WAIT_OBJECT_0)
                    {
                        logProcessDiagnostic("TerminateProcess", ::GetLastError(), mProcessName);
                        termRet = T3D_ERR_PROCESS_TERMINATED;
                    }
                }
            }

            if (T3D_FAILED(termRet))
            {
                return termRet;
            }

            const DWORD waitRes = ::WaitForSingleObject(mProcess, kTerminateWaitTimeoutMs);
            if (waitRes == WAIT_OBJECT_0 && !mManaged->hasExitCode)
            {
                DWORD finalCode = static_cast<DWORD>(exitCode);
                if (::GetExitCodeProcess(mProcess, &finalCode))
                {
                    mManaged->cachedExitCode = static_cast<uint32_t>(finalCode);
                }
                else
                {
                    mManaged->cachedExitCode = static_cast<uint32_t>(exitCode);
                }
                mManaged->hasExitCode = true;
            }
            else if (!mManaged->hasExitCode)
            {
                mManaged->cachedExitCode = static_cast<uint32_t>(exitCode);
                mManaged->hasExitCode = true;
            }

            mManaged->finishAllReadersAndCloseJob(mProcess, mThread);
            mManaged->state = ManagedContext::State::kExited;
            return T3D_OK;
        }

        // 旧重载逻辑保持不变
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

    //--------------------------------------------------------------------------

    uint32_t Win32Process::getExitCode() const
    {
        if (mManaged != nullptr)
        {
            return mManaged->hasExitCode ? mManaged->cachedExitCode : static_cast<uint32_t>(-1);
        }

        DWORD exitCode = static_cast<DWORD>(-1);
        
        if (mProcess != nullptr)
        {
            ::GetExitCodeProcess(mProcess, &exitCode);
        }

        return exitCode;
    }

    //--------------------------------------------------------------------------
}
