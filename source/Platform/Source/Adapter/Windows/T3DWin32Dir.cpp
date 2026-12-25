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
#include <ShlObj.h>

#include "T3DDir.h"
#include "T3DLocale.h"
#include "T3DPlatformErrorDef.h"
#include "IO/T3DFileDataStream.h"


#pragma warning(disable:4244)
#pragma warning(disable:4996)


namespace Tiny3D
{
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
        if (strDir.empty() || strDir == "")
            return false;

        return (mkdir(strDir.c_str()) == 0);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::removeDir(const String &strDir)
    {
        if (strDir.empty() || strDir == "")
            return false;

        return (rmdir(strDir.c_str()) == 0);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::remove(const String &strFileName)
    {
        if (strFileName.empty() || strFileName == "")
            return false;

        return (::remove(strFileName.c_str()) == 0);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::rename(const String &srcPath, const String &dstPath, bool overwriteExisting/* = true */)
    {
        if (srcPath.empty() || dstPath.empty())
            return false;

        if (!overwriteExisting && exists(dstPath))
            return false;

        WString wSrc = T3D_LOCALE.UTF8ToUnicode(srcPath);
        WString wDst = T3D_LOCALE.UTF8ToUnicode(dstPath);
        DWORD flags = overwriteExisting ? MOVEFILE_REPLACE_EXISTING : 0;
        return (::MoveFileExW(wSrc.c_str(), wDst.c_str(), flags) != FALSE);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::exists(const String &strPath) const
    {
        return (::access(strPath.c_str(), 0) == 0);
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getCachePath() const
    {
        return getAppPath() + "\\Caches";
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getAppPath() const
    {
        char szBuf[MAX_PATH];
#ifdef UNICODE
        WCHAR wszBuf[MAX_PATH];
        ::GetModuleFileName(nullptr, wszBuf, sizeof(wszBuf));
        ::WideCharToMultiByte(CP_UTF8, 0, wszBuf, MAX_PATH, szBuf, sizeof(szBuf), nullptr, nullptr);
#else
        ::GetModuleFileName(nullptr, szBuf, sizeof(szBuf));
#endif
        char *ptr = szBuf;
        while (strchr(ptr, '\\'))
        {
            ptr = strchr(ptr, '\\');
            ptr++;
        }
        ptr--;
        *ptr = 0;

        return String(szBuf);
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getCurrentPath() const
    {
        char buff[FILENAME_MAX];
        _getcwd(buff, FILENAME_MAX);
        return buff;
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
        // TODO(Win32): Windows 默认文件系统不区分大小写
        return false;
    }

    //--------------------------------------------------------------------------

    String Win32Dir::resolveExecutablePath(const String &baseDir, const String &appName) const
    {
        // TODO(Win32): 补齐 .exe 后缀（不区分大小写去重）并以 '\\' 拼接 baseDir
        (void)baseDir;
        (void)appName;
        return String();
    }

    //--------------------------------------------------------------------------

    TResult Win32Dir::moveToTrash(const String &path)
    {
        // TODO(Win32): 使用 COM ::IFileOperation（FOFX_RECYCLEONDELETE）实现回收站删除
        (void)path;
        return T3D_ERR_NOT_IMPLEMENT;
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
        if (strDir.empty() || strDir == "")
            return false;

        String name = T3D_LOCALE.UTF8ToANSI(strDir);
        return (mkdir(name.c_str()) == 0);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::removeDir(const String &strDir)
    {
        if (strDir.empty() || strDir == "")
            return false;

        String name = T3D_LOCALE.UTF8ToANSI(strDir);
        return (rmdir(name.c_str()) == 0);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::remove(const String &strFileName)
    {
        if (strFileName.empty() || strFileName == "")
            return false;

        String name = T3D_LOCALE.UTF8ToANSI(strFileName);
        return (::remove(name.c_str()) == 0);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::rename(const String &srcPath, const String &dstPath, bool overwriteExisting/* = true */)
    {
        if (srcPath.empty() || dstPath.empty())
            return false;

        if (!overwriteExisting && exists(dstPath))
            return false;

        WString wSrc = T3D_LOCALE.UTF8ToUnicode(srcPath);
        WString wDst = T3D_LOCALE.UTF8ToUnicode(dstPath);
        DWORD flags = overwriteExisting ? MOVEFILE_REPLACE_EXISTING : 0;
        return (::MoveFileExW(wSrc.c_str(), wDst.c_str(), flags) != FALSE);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::exists(const String &strPath) const
    {
        String name = T3D_LOCALE.UTF8ToANSI(strPath);
        return (::access(name.c_str(), 0) == 0);
    }

    //--------------------------------------------------------------------------

    bool Win32Dir::isDirectory(const String &path) const
    {
        String name = T3D_LOCALE.UTF8ToANSI(path);
        DWORD attributes = GetFileAttributes(name.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES)
        {
            return false; // 路径无效
        }
        return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0; // 检查是否为目录
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getCachePath() const
    {
        // return getAppPath() + "\\Caches";

        if (m_strCachePath.empty())
        {
            char localAppData[MAX_PATH];
            if (SUCCEEDED(SHGetFolderPath(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localAppData)))
            {
                String path = localAppData;
                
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

                m_strCachePath = T3D_LOCALE.ANSIToUTF8(path);
            }
        }

        return m_strCachePath;
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getAppPath() const
    {
        char szBuf[MAX_PATH];
#ifdef UNICODE
        WCHAR wszBuf[MAX_PATH];
        ::GetModuleFileName(nullptr, wszBuf, sizeof(wszBuf));
        ::WideCharToMultiByte(CP_UTF8, 0, wszBuf, MAX_PATH, szBuf, sizeof(szBuf), nullptr, nullptr);
#else
        ::GetModuleFileName(nullptr, szBuf, sizeof(szBuf));
#endif
        char *ptr = szBuf;
        while (strchr(ptr, '\\'))
        {
            ptr = strchr(ptr, '\\');
            ptr++;
        }
        ptr--;
        *ptr = 0;

        return T3D_LOCALE.ANSIToUTF8(szBuf);
        // return String(szBuf);
    }

    //--------------------------------------------------------------------------

    String Win32Dir::getCurrentPath() const
    {
        char buff[FILENAME_MAX];
        _getcwd(buff, FILENAME_MAX);
        return T3D_LOCALE.ANSIToUTF8(buff);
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
        // TODO(Win32): Windows 默认文件系统不区分大小写
        return false;
    }

    //--------------------------------------------------------------------------

    String Win32Dir::resolveExecutablePath(const String &baseDir, const String &appName) const
    {
        // TODO(Win32): 补齐 .exe 后缀（不区分大小写去重）并以 '\\' 拼接 baseDir
        (void)baseDir;
        (void)appName;
        return String();
    }

    //--------------------------------------------------------------------------

    TResult Win32Dir::moveToTrash(const String &path)
    {
        // TODO(Win32): 使用 COM ::IFileOperation（FOFX_RECYCLEONDELETE）实现回收站删除
        (void)path;
        return T3D_ERR_NOT_IMPLEMENT;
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
