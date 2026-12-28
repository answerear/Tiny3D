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

#include "Adapter/Windows/T3DWin32Dir.h"
#include <direct.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <stdio.h>
#include <errno.h>
#include <io.h>
#include <objbase.h>
#include <ShlObj.h>
#include <shobjidl.h>

#include "T3DDir.h"
#include "T3DLocale.h"
#include "T3DPlatformErrorDef.h"
#include "IO/T3DFileDataStream.h"


#pragma warning(disable:4244)
#pragma warning(disable:4996)

#ifndef FOFX_RECYCLEONDELETE
#define FOFX_RECYCLEONDELETE 0x00080000
#endif


namespace Tiny3D
{
    namespace
    {
        class ScopedComInit
        {
        public:
            ScopedComInit()
            {
                HRESULT hr = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
                mShouldUninit = (hr == S_OK || hr == S_FALSE);
            }

            ~ScopedComInit()
            {
                if (mShouldUninit)
                {
                    ::CoUninitialize();
                }
            }

            ScopedComInit(const ScopedComInit &) = delete;
            ScopedComInit &operator=(const ScopedComInit &) = delete;

        private:
            bool mShouldUninit {false};
        };

        template <typename T>
        class ScopedComPtr
        {
        public:
            ScopedComPtr() = default;
            ~ScopedComPtr() { reset(); }

            ScopedComPtr(const ScopedComPtr &) = delete;
            ScopedComPtr &operator=(const ScopedComPtr &) = delete;

            T *get() const { return mPtr; }
            T *operator->() const { return mPtr; }
            T **put()
            {
                reset();
                return &mPtr;
            }
            explicit operator bool() const { return mPtr != nullptr; }

            void reset()
            {
                if (mPtr != nullptr)
                {
                    mPtr->Release();
                    mPtr = nullptr;
                }
            }

        private:
            T *mPtr {nullptr};
        };

        WString utf8ToWide(const String &utf8)
        {
            if (utf8.empty())
            {
                return WString();
            }

            if (Locale::getInstancePtr() != nullptr)
            {
                return T3D_LOCALE.UTF8ToUnicode(utf8);
            }

            int len = ::MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
            if (len <= 0)
            {
                return WString();
            }
            WString dst(static_cast<size_t>(len), L'\0');
            ::MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), &dst[0], len);
            return dst;
        }

        String wideToUtf8(const WString &wide)
        {
            if (wide.empty())
            {
                return String();
            }

            if (Locale::getInstancePtr() != nullptr)
            {
                return T3D_LOCALE.UnicodeToUTF8(wide);
            }

            int len = ::WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()),
                                            nullptr, 0, nullptr, nullptr);
            if (len <= 0)
            {
                return String();
            }
            String dst(static_cast<size_t>(len), '\0');
            ::WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()),
                                  &dst[0], len, nullptr, nullptr);
            return dst;
        }

        WString normalizeToWinAbsolutePath(const String &utf8Path)
        {
            String normalized = utf8Path;
            for (char &ch : normalized)
            {
                if (ch == '/')
                {
                    ch = '\\';
                }
            }

            WString wPath = utf8ToWide(normalized);
            if (wPath.empty())
            {
                return wPath;
            }

            DWORD required = ::GetFullPathNameW(wPath.c_str(), 0, nullptr, nullptr);
            if (required > 0)
            {
                WString fullPath(static_cast<size_t>(required), L'\0');
                DWORD written = ::GetFullPathNameW(wPath.c_str(), required, &fullPath[0], nullptr);
                if (written > 0 && written < required)
                {
                    fullPath.resize(static_cast<size_t>(written));
                    wPath.swap(fullPath);
                }
            }

            while (wPath.size() > 3 && wPath.back() == L'\\')
            {
                wPath.pop_back();
            }

            return wPath;
        }

        bool winPathExists(const String &strPath)
        {
            if (strPath.empty())
            {
                return false;
            }

            WString wPath = utf8ToWide(strPath);
            if (wPath.empty())
            {
                return false;
            }

            return (::GetFileAttributesW(wPath.c_str()) != INVALID_FILE_ATTRIBUTES);
        }

        bool winIsDirectory(const String &strPath)
        {
            if (strPath.empty())
            {
                return false;
            }

            WString wPath = utf8ToWide(strPath);
            if (wPath.empty())
            {
                return false;
            }

            DWORD attrs = ::GetFileAttributesW(wPath.c_str());
            return (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0);
        }

        bool winMakeDir(const String &strDir)
        {
            if (strDir.empty())
            {
                return false;
            }

            WString wPath = utf8ToWide(strDir);
            return (!wPath.empty() && ::CreateDirectoryW(wPath.c_str(), nullptr) != FALSE);
        }

        bool winRemoveDir(const String &strDir)
        {
            if (strDir.empty())
            {
                return false;
            }

            WString wPath = utf8ToWide(strDir);
            return (!wPath.empty() && ::RemoveDirectoryW(wPath.c_str()) != FALSE);
        }

        bool winRemoveFile(const String &strFileName)
        {
            if (strFileName.empty())
            {
                return false;
            }

            WString wPath = utf8ToWide(strFileName);
            return (!wPath.empty() && ::DeleteFileW(wPath.c_str()) != FALSE);
        }

        String winGetAppPath()
        {
            DWORD size = MAX_PATH;
            WString wFullPath;
            for (int attempt = 0; attempt < 8; ++attempt)
            {
                WString buf(static_cast<size_t>(size), L'\0');
                DWORD len = ::GetModuleFileNameW(nullptr, &buf[0], size);
                if (len == 0)
                {
                    return String();
                }

                if (len < size)
                {
                    buf.resize(static_cast<size_t>(len));
                    wFullPath.swap(buf);
                    break;
                }

                size *= 2;
            }

            if (wFullPath.empty())
            {
                return String();
            }

            size_t pos = wFullPath.find_last_of(L"\\/");
            if (pos != WString::npos)
            {
                wFullPath.resize(pos);
            }

            return wideToUtf8(wFullPath);
        }

        String winGetCurrentPath()
        {
            DWORD len = ::GetCurrentDirectoryW(0, nullptr);
            if (len == 0)
            {
                return String();
            }

            WString buf(static_cast<size_t>(len), L'\0');
            DWORD written = ::GetCurrentDirectoryW(len, &buf[0]);
            if (written == 0 || written >= len)
            {
                return String();
            }

            buf.resize(static_cast<size_t>(written));
            return wideToUtf8(buf);
        }

        bool endsWithExeIgnoreCase(const String &name)
        {
            if (name.size() < 4)
            {
                return false;
            }

            const size_t offset = name.size() - 4;
            const char suffix[4] = { '.', 'e', 'x', 'e' };
            for (size_t i = 0; i < 4; ++i)
            {
                char ch = name[offset + i];
                if (ch >= 'A' && ch <= 'Z')
                {
                    ch = static_cast<char>(ch - 'A' + 'a');
                }
                if (ch != suffix[i])
                {
                    return false;
                }
            }

            return true;
        }

        String resolveWinExecutablePath(const String &baseDir, const String &appName)
        {
            if (appName.empty())
            {
                return String();
            }

            String exeName = endsWithExeIgnoreCase(appName) ? appName : (appName + ".exe");
            if (baseDir.empty())
            {
                return exeName;
            }

            String trimmedBase = baseDir;
            while (!trimmedBase.empty() && (trimmedBase.back() == '\\' || trimmedBase.back() == '/'))
            {
                trimmedBase.pop_back();
            }

            if (trimmedBase.empty())
            {
                return String("\\") + exeName;
            }

            return trimmedBase + "\\" + exeName;
        }

        bool isRecycleUnsupportedHResult(HRESULT hr)
        {
            if (hr == E_NOTIMPL || hr == HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED))
            {
                return true;
            }

            // COPYENGINE_E_RECYCLE_* 错误码段 (0x80270020 .. 0x8027002F)
            const uint32_t code = static_cast<uint32_t>(hr);
            if (code >= 0x80270020u && code <= 0x8027002Fu)
            {
                return true;
            }

            return false;
        }

        TResult movePathToTrashWin32(const String &path)
        {
            if (path.empty())
            {
                return T3D_ERR_INVALID_PARAM;
            }

            WString wPath = normalizeToWinAbsolutePath(path);
            if (wPath.empty())
            {
                return T3D_ERR_INVALID_PARAM;
            }

            if (::GetFileAttributesW(wPath.c_str()) == INVALID_FILE_ATTRIBUTES)
            {
                return T3D_ERR_FILE_NOT_EXIST;
            }

            // UNC 网络路径（排除 \\?\X:\ 本地长路径前缀）不支持 Windows 回收站
            const bool isExtendedLocal = (wPath.size() >= 6 && wPath.compare(0, 4, L"\\\\?\\") == 0
                                          && wPath[5] == L':');
            if (!isExtendedLocal && wPath.size() >= 2 && wPath[0] == L'\\' && wPath[1] == L'\\')
            {
                return T3D_ERR_NOT_SUPPORT;
            }

            // 检查目标卷是否支持本地回收站
            WString volumeRoot(wPath.size() + 2, L'\0');
            if (::GetVolumePathNameW(wPath.c_str(), &volumeRoot[0], static_cast<DWORD>(volumeRoot.size())))
            {
                UINT driveType = ::GetDriveTypeW(volumeRoot.c_str());
                if (driveType == DRIVE_REMOTE || driveType == DRIVE_CDROM
                    || driveType == DRIVE_NO_ROOT_DIR || driveType == DRIVE_UNKNOWN)
                {
                    return T3D_ERR_NOT_SUPPORT;
                }
            }

            ScopedComInit com;

            ScopedComPtr<::IFileOperation> fileOp;
            HRESULT hr = ::CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL,
                                            IID_PPV_ARGS(fileOp.put()));
            if (FAILED(hr) || !fileOp)
            {
                return T3D_ERR_FAIL;
            }

            // FOFX_RECYCLEONDELETE 强制仅移入回收站，目标不支持回收时失败而非静默永久删除
            const DWORD opFlags = FOF_ALLOWUNDO
                                | FOF_NOCONFIRMATION
                                | FOF_SILENT
                                | FOF_NOERRORUI
                                | FOFX_RECYCLEONDELETE;
            hr = fileOp->SetOperationFlags(opFlags);
            if (FAILED(hr))
            {
                return T3D_ERR_FAIL;
            }

            ScopedComPtr<IShellItem> shellItem;
            hr = ::SHCreateItemFromParsingName(wPath.c_str(), nullptr, IID_PPV_ARGS(shellItem.put()));
            if (FAILED(hr) || !shellItem)
            {
                return T3D_ERR_FAIL;
            }

            hr = fileOp->DeleteItem(shellItem.get(), nullptr);
            if (FAILED(hr))
            {
                return T3D_ERR_FAIL;
            }

            hr = fileOp->PerformOperations();
            BOOL aborted = FALSE;
            fileOp->GetAnyOperationsAborted(&aborted);

            if (SUCCEEDED(hr) && !aborted)
            {
                return T3D_OK;
            }

            if (isRecycleUnsupportedHResult(hr))
            {
                return T3D_ERR_NOT_SUPPORT;
            }

            return T3D_ERR_FAIL;
        }
    }

#if defined (STD_FILESYSTEM)
    //--------------------------------------------------------------------------

    Win32Dir::Win32Dir()
    {
        
    }

    //--------------------------------------------------------------------------

    Win32Dir::~Win32Dir()
    {
        
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::findFile(const String &strPath)
    {
        if (strPath.empty())
        {
            return false;
        }

        mRoot = strPath;
        const std::filesystem::path path(strPath);
        mDirItr = std::filesystem::directory_iterator(path);
        std::filesystem::directory_iterator end_itr;
        return (mDirItr != end_itr);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::findNextFile()
    {
        mEntry = *mDirItr;
        ++mDirItr;
        std::filesystem::directory_iterator end_itr;
        return (mDirItr != end_itr);
    }

    //--------------------------------------------------------------------------

    void Win32Dir::close()
    {
        std::filesystem::directory_iterator end_itr;
        mDirItr = end_itr;
        mEntry = std::filesystem::directory_entry();
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getRoot() const
    {
        std::filesystem::directory_iterator end_itr;
        if (mDirItr == end_itr)
            return "";

        return mRoot;
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getFileName() const
    {
        if (mEntry == std::filesystem::directory_entry())
            return "";

        return mEntry.path().filename().u8string();
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getFilePath() const
    {
        if (mEntry == std::filesystem::directory_entry())
            return "";

        return mEntry.path().u8string();
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getFileTitle() const
    {
        if (mEntry == std::filesystem::directory_entry())
            return "";

        return mEntry.path().stem().u8string();
    }

    //--------------------------------------------------------------------------

    UINT Win32Dir::getLength() const
    {
        if (mEntry == std::filesystem::directory_entry())
            return 0;

        return (UINT)mEntry.file_size();
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::isDots() const
    {
        if (mEntry == std::filesystem::directory_entry())
            return false;

        return ((mEntry.is_directory()) &&
            (mEntry.path().filename().string() == "."
            || mEntry.path().filename().string() == ".."));
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::isDirectory() const
    {
        if (mEntry == std::filesystem::directory_entry())
            return false;
        
        return mEntry.is_directory();
    }

    //--------------------------------------------------------------------------

    long_t Win32Dir::getCreationTime() const
    {
        if (mEntry == std::filesystem::directory_entry())
            return 0;

        struct _stat buffer;
        const char *filename = mEntry.path().u8string().c_str();
#ifdef UNICODE
        char szFileName[MAX_PATH] = {0};
        ::WideCharToMultiByte(CP_UTF8, 0, filename, MAX_PATH, szFileName, sizeof(szFileName), nullptr, nullptr);
        int result = _stat(szFileName, &buffer);
#else
        int result = _stat(filename, &buffer);
#endif
        if (result == 0)
        {
            return buffer.st_ctime;
        }

        return 0;
    }

    //--------------------------------------------------------------------------

    long_t Win32Dir::getLastAccessTime() const
    {
        if (mEntry == std::filesystem::directory_entry())
            return 0;

        struct _stat buffer;
        const char *filename = mEntry.path().u8string().c_str();
#ifdef UNICODE
        char szFileName[MAX_PATH] = {0};
        ::WideCharToMultiByte(CP_UTF8, 0, filename, MAX_PATH, szFileName, sizeof(szFileName), nullptr, nullptr);
        int result = _stat(szFileName, &buffer);
#else
        int result = _stat(filename, &buffer);
#endif
        if (result == 0)
        {
            return buffer.st_atime;
        }

        return 0;
    }

    //--------------------------------------------------------------------------

    long_t Win32Dir::getLastWriteTime() const
    {
        if (mEntry == std::filesystem::directory_entry())
            return 0;

        struct _stat buffer;
        const char *filename = mEntry.path().u8string().c_str();
#ifdef UNICODE
        char szFileName[MAX_PATH] = {0};
        ::WideCharToMultiByte(CP_UTF8, 0, filename, MAX_PATH, szFileName, sizeof(szFileName), nullptr, nullptr);
        int result = _stat(szFileName, &buffer);
#else
        int result = _stat(filename, &buffer);
#endif
        if (result == 0)
        {
            return buffer.st_mtime;
        }

        return 0;
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::makeDir(const String &strDir)
    {
        return winMakeDir(strDir);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::removeDir(const String &strDir)
    {
        return winRemoveDir(strDir);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::remove(const String &strFileName)
    {
        return winRemoveFile(strFileName);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::rename(const String &srcPath, const String &dstPath, bool overwriteExisting/* = true */)
    {
        if (srcPath.empty() || dstPath.empty())
            return false;

        if (!overwriteExisting && exists(dstPath))
            return false;

        WString wSrc = utf8ToWide(srcPath);
        WString wDst = utf8ToWide(dstPath);
        DWORD flags = overwriteExisting ? MOVEFILE_REPLACE_EXISTING : 0;
        return (::MoveFileExW(wSrc.c_str(), wDst.c_str(), flags) != FALSE);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::exists(const String &strPath) const
    {
        return winPathExists(strPath);
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getCachePath() const
    {
        return getAppPath() + "\\Caches";
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getAppPath() const
    {
        return winGetAppPath();
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getCurrentPath() const
    {
        return winGetCurrentPath();
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getWritablePath() const
    {
        return getAppPath() + "\\Save";
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getLibraryPath() const
    {
        return getAppPath();
    }

    //--------------------------------------------------------------------------

    char Win32Dir::getNativeSeparator() const
    {
        return '\\';
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::isCaseSensitiveFileSystem() const
    {
        return false;
    }

    //--------------------------------------------------------------------------

    String Win32Dir::resolveExecutablePath(const String &baseDir, const String &appName) const
    {
        return resolveWinExecutablePath(baseDir, appName);
    }

    //--------------------------------------------------------------------------

    TResult Win32Dir::moveToTrash(const String &path)
    {
        return movePathToTrashWin32(path);
    }

    //--------------------------------------------------------------------------
#else
    //--------------------------------------------------------------------------

    Win32Dir::Win32Dir()
        : m_hFindFile(INVALID_HANDLE_VALUE)
        , m_bExtractName(false)
    {
        memset(&m_FindFileData, 0, sizeof(m_FindFileData));
    }

    //--------------------------------------------------------------------------

    Win32Dir::~Win32Dir()
    {
        // close();
        T3D_ASSERT(m_hFindFile == INVALID_HANDLE_VALUE);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::findFile(const String &strPath)
    {
        if (strPath.empty())
            return false;

#ifdef UNICODE
        WCHAR wszPath[512] = {0};
        ::MultiByteToWideChar(CP_UTF8, 0, strPath.c_str(), strPath.length(), wszPath, sizeof(wszPath));
        m_hFindFile = ::FindFirstFile(wszPath, &m_FindFileData);
#else
        String path = T3D_LOCALE.UTF8ToANSI(strPath);
        m_hFindFile = ::FindFirstFile(path.c_str(), &m_FindFileData);
#endif

        extractRoot(path, m_strRoot);

        m_bExtractName = false;

        return (m_hFindFile != INVALID_HANDLE_VALUE);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::findNextFile()
    {
        BOOL bResult = FALSE;

        if (m_hFindFile != nullptr)
        {
            bResult = ::FindNextFile(m_hFindFile, &m_FindFileData);
            m_bExtractName = false;
        }

        return (bResult == TRUE);
    }

    //--------------------------------------------------------------------------

    void Win32Dir::close()
    {
        if (m_hFindFile != nullptr)
        {
            ::FindClose(m_hFindFile);
            m_hFindFile = INVALID_HANDLE_VALUE;

            memset(&m_FindFileData, 0, sizeof(m_FindFileData));
            m_bExtractName = false;
        }
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getRoot() const
    {
        if (m_hFindFile == INVALID_HANDLE_VALUE)
            return "";

        return m_strRoot;
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getFileName() const
    {
        if (m_hFindFile == INVALID_HANDLE_VALUE)
            return "";

        if (!m_bExtractName)
        {
#ifdef UNICODE
            char szPath[512] = {0};
            ::WideCharToMultiByte(CP_UTF8, 0, m_FindFileData.cFileName, MAX_PATH, szPath, sizeof(szPath), nullptr, nullptr);
            String strFilePath(szPath);
#else
            String strFilePath = T3D_LOCALE.ANSIToUTF8(m_FindFileData.cFileName);
#endif
            extractFileName(strFilePath, m_strName, m_strTitle);
        }

        return m_strName;
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getFilePath() const
    {
        if (m_hFindFile == INVALID_HANDLE_VALUE)
            return "";

#ifdef UNICODE
        char szPath[512] = {0};
        ::WideCharToMultiByte(CP_UTF8, 0, m_FindFileData.cFileName, MAX_PATH, szPath, sizeof(szPath), nullptr, nullptr);
        String strPath(szPath);
#else
        String strPath = T3D_LOCALE.ANSIToUTF8(m_FindFileData.cFileName);
#endif

        if (!m_bExtractName)
        {
            extractFileName(strPath, m_strName, m_strTitle);
        }

        return m_strRoot + strPath;
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getFileTitle() const
    {
        if (m_hFindFile == INVALID_HANDLE_VALUE)
            return "";

        if (!m_bExtractName)
        {
#ifdef UNICODE
            char szPath[512] = {0};
            ::WideCharToMultiByte(CP_UTF8, 0, m_FindFileData.cFileName, MAX_PATH, szPath, sizeof(szPath), nullptr, nullptr);
            String strFilePath(szPath);
#else
            String strFilePath = T3D_LOCALE.ANSIToUTF8(m_FindFileData.cFileName);
#endif
            extractFileName(strFilePath, m_strName, m_strTitle);
        }

        return m_strTitle;
    }

    //--------------------------------------------------------------------------

    UINT Win32Dir::getLength() const
    {
        if (m_hFindFile == INVALID_HANDLE_VALUE)
            return 0;

        return m_FindFileData.nFileSizeLow;
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::isDots() const
    {
        if (m_hFindFile == INVALID_HANDLE_VALUE)
            return false;

        if (!m_bExtractName)
        {
#ifdef UNICODE
            char szPath[512] = {0};
            ::WideCharToMultiByte(CP_UTF8, 0, m_FindFileData.cFileName, MAX_PATH, szPath, sizeof(szPath), nullptr, nullptr);
            String strPath(szPath);
#else
            String strPath = T3D_LOCALE.ANSIToUTF8(m_FindFileData.cFileName);
#endif
            extractFileName(strPath, m_strName, m_strTitle);
        }

        return ((m_FindFileData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && (m_strName == "." || m_strName == ".."));
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::isDirectory() const
    {
        return (m_hFindFile != INVALID_HANDLE_VALUE && (m_FindFileData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY));
    }

    //--------------------------------------------------------------------------

    long_t Win32Dir::getCreationTime() const
    {
        if (m_hFindFile == INVALID_HANDLE_VALUE)
            return 0;

        struct _stat64 buffer;
// #ifdef UNICODE
//         char szFileName[MAX_PATH] = {0};
//         ::WideCharToMultiByte(CP_UTF8, 0, m_FindFileData.cFileName, MAX_PATH, szFileName, sizeof(szFileName), nullptr, nullptr);
//         int result = _stat64(szFileName, &buffer);
// #else
//         String fullpath = getFilePath();
//         int result = _stat64(fullpath.c_str(), &buffer);
// #endif
        String fullpath = getFilePath();
        int result = _stat64(fullpath.c_str(), &buffer);
        if (result == 0)
        {
            return buffer.st_ctime;
        }

        return 0;
    }

    //--------------------------------------------------------------------------

    long_t Win32Dir::getLastAccessTime() const
    {
        if (m_hFindFile == INVALID_HANDLE_VALUE)
            return 0;

        struct _stat64 buffer;
// #ifdef UNICODE
//         char szFileName[MAX_PATH] = {0};
//         ::WideCharToMultiByte(CP_UTF8, 0, m_FindFileData.cFileName, MAX_PATH, szFileName, sizeof(szFileName), nullptr, nullptr);
//         int result = _stat64(szFileName, &buffer);
// #else
//         int result = _stat64(m_FindFileData.cFileName, &buffer);
// #endif
        String fullpath = getFilePath();
        int result = _stat64(fullpath.c_str(), &buffer);
        if (result == 0)
        {
            return buffer.st_atime;
        }

        return 0;
    }

    //--------------------------------------------------------------------------

    long_t Win32Dir::getLastWriteTime() const
    {
        if (m_hFindFile == INVALID_HANDLE_VALUE)
            return 0;

        struct _stat64 buffer;
// #ifdef UNICODE
//         char szFileName[MAX_PATH] = {0};
//         ::WideCharToMultiByte(CP_UTF8, 0, m_FindFileData.cFileName, MAX_PATH, szFileName, sizeof(szFileName), nullptr, nullptr);
//         int result = _stat64(szFileName, &buffer);
// #else
//         int result = _stat64(m_FindFileData.cFileName, &buffer);
// #endif
        String fullpath = getFilePath();
        int result = _stat64(fullpath.c_str(), &buffer);
        if (result == 0)
        {
            return buffer.st_mtime;
        }

        return 0;
    }

    //--------------------------------------------------------------------------

    long_t Win32Dir::getCreationTime(const String &filename) const
    {
        struct _stat64 buffer;
#ifdef UNICODE
        char szFileName[MAX_PATH] = {0};
        ::WideCharToMultiByte(CP_UTF8, 0, filename.c_str(), MAX_PATH, szFileName, sizeof(szFileName), nullptr, nullptr);
        int result = _stat64(szFileName, &buffer);
#else
        String name = T3D_LOCALE.UTF8ToANSI(filename);
        int result = _stat64(name.c_str(), &buffer);
#endif
        if (result == 0)
        {
            return buffer.st_ctime;
        }

        return 0;
    }

    //--------------------------------------------------------------------------

    long_t Win32Dir::getLastAccessTime(const String &filename) const
    {
        struct _stat64 buffer;
#ifdef UNICODE
        char szFileName[MAX_PATH] = {0};
        ::WideCharToMultiByte(CP_UTF8, 0, filename.c_str(), MAX_PATH, szFileName, sizeof(szFileName), nullptr, nullptr);
        int result = _stat64(szFileName, &buffer);
#else
        String name = T3D_LOCALE.UTF8ToANSI(filename);
        int result = _stat64(name.c_str(), &buffer);
#endif
        if (result == 0)
        {
            return buffer.st_atime;
        }

        return 0;
    }

    //--------------------------------------------------------------------------

    long_t Win32Dir::getLastWriteTime(const String &filename) const
    {
        struct _stat64 buffer;
#ifdef UNICODE
        char szFileName[MAX_PATH] = {0};
        ::WideCharToMultiByte(CP_UTF8, 0, filename.c_str(), MAX_PATH, szFileName, sizeof(szFileName), nullptr, nullptr);
        int result = _stat64(szFileName, &buffer);
#else
        String name = T3D_LOCALE.UTF8ToANSI(filename);
        int result = _stat64(name.c_str(), &buffer);
#endif
        if (result == 0)
        {
            return buffer.st_mtime;
        }

        return 0;
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::makeDir(const String &strDir)
    {
        return winMakeDir(strDir);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::removeDir(const String &strDir)
    {
        return winRemoveDir(strDir);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::remove(const String &strFileName)
    {
        return winRemoveFile(strFileName);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::rename(const String &srcPath, const String &dstPath, bool overwriteExisting/* = true */)
    {
        if (srcPath.empty() || dstPath.empty())
            return false;

        if (!overwriteExisting && exists(dstPath))
            return false;

        WString wSrc = utf8ToWide(srcPath);
        WString wDst = utf8ToWide(dstPath);
        DWORD flags = overwriteExisting ? MOVEFILE_REPLACE_EXISTING : 0;
        return (::MoveFileExW(wSrc.c_str(), wDst.c_str(), flags) != FALSE);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::exists(const String &strPath) const
    {
        return winPathExists(strPath);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::isDirectory(const String &path) const
    {
        return winIsDirectory(path);
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getCachePath() const
    {
        if (m_strCachePath.empty())
        {
            wchar_t localAppData[MAX_PATH] = { 0 };
            if (SUCCEEDED(::SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localAppData)))
            {
                String path = wideToUtf8(WString(localAppData));
                
                if (!Dir::getCompany().empty())
                {
                    path = path + getNativeSeparator() + Dir::getCompany();
                    if (!Dir::exists(path))
                    {
                        Dir::makeDir(path);
                    }
                }
                
                if (!Dir::getAppName().empty())
                {
                    path = path + getNativeSeparator() + Dir::getAppName();
                    if (!Dir::exists(path))
                    {
                        Dir::makeDir(path);
                    }
                }

                m_strCachePath = path;
            }
        }

        return m_strCachePath;
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getAppPath() const
    {
        return winGetAppPath();
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getCurrentPath() const
    {
        return winGetCurrentPath();
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getWritablePath() const
    {
        return getAppPath() + u8"\\Save";
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getLibraryPath() const
    {
        return getAppPath();
    }

    //--------------------------------------------------------------------------

    char Win32Dir::getNativeSeparator() const
    {
        return '\\';
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getResourcePath(const String &logicalPath) const
    {
        return getAppPath() + getNativeSeparator() + logicalPath;
    }

    //--------------------------------------------------------------------------

    DataStream *Win32Dir::openAsset(const String &path) const
    {
        FileDataStream *fs = T3D_NEW FileDataStream();
        if (fs == nullptr)
        {
            return nullptr;
        }

        if (!fs->open(path.c_str(), FileDataStream::E_MODE_READ_ONLY))
        {
            T3D_SAFE_DELETE(fs);
            return nullptr;
        }

        return fs;
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::isCaseSensitiveFileSystem() const
    {
        return false;
    }

    //--------------------------------------------------------------------------

    String Win32Dir::resolveExecutablePath(const String &baseDir, const String &appName) const
    {
        return resolveWinExecutablePath(baseDir, appName);
    }

    //--------------------------------------------------------------------------

    TResult Win32Dir::moveToTrash(const String &path)
    {
        return movePathToTrashWin32(path);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::extractRoot(const String &strFilePath, String &strRoot)
    {
        // 取 / 与 \ 中更靠后的那个，避免混合分隔符时截错根目录
        const size_t posSlash = strFilePath.rfind('/');
        const size_t posBack = strFilePath.rfind('\\');
        size_t nPos = String::npos;

        if (posSlash != String::npos)
        {
            nPos = posSlash;
        }

        if (posBack != String::npos && (nPos == String::npos || posBack > nPos))
        {
            nPos = posBack;
        }

        if (nPos != String::npos)
        {
            strRoot = strFilePath.substr(0, nPos + 1);
            return true;
        }

        return false;
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::extractFileName(const String &strFilePath, String &strName, String &strTitle) const
    {
        bool bResult = false;
        size_t nLength = strFilePath.length();

        strName = strFilePath;

        size_t nPos = strName.rfind(".");
        size_t nCount = nPos;
        size_t nOffset = 0;
        if (nPos == 0)
            strTitle = "";
        else
            strTitle = strFilePath.substr(nOffset, nCount);

        m_bExtractName = true;

        return bResult;
    }
#endif
}
