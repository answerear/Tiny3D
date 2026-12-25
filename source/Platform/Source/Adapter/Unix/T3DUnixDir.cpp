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

#include "Adapter/Unix/T3DUnixDir.h"
#include "IO/T3DFileDataStream.h"
#include "T3DPlatformErrorDef.h"
#include <sys/stat.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>


namespace Tiny3D
{
    UnixDir::UnixDir()
        : m_pDir(nullptr)
        , m_pDirent(nullptr)
        , m_bExtractName(false)
    {

    }

    UnixDir::~UnixDir()
    {
        close();
    }

    bool UnixDir::findFile(const String &strPath)
    {
        close();
        m_strRoot.clear();
        m_strExt.clear();

        if (strPath.empty())
        {
            return false;
        }

        extractRoot(strPath, m_strRoot);
        extractExt(strPath, m_strExt);
        if (m_strRoot.empty())
        {
            m_strRoot = "./";
        }

        m_pDir = opendir(m_strRoot.c_str());
        m_bExtractName = false;

        if (m_pDir == nullptr)
        {
            return false;
        }

        return findNextFile();
    }

    bool UnixDir::findNextFile()
    {
        if (nullptr == m_pDir)
        {
            return false;
        }

        while ((m_pDirent = readdir(m_pDir)) != nullptr)
        {
            m_bExtractName = false;

            if (!isDirectory() && !m_strExt.empty() && m_strExt != "*")
            {
                String strName = m_pDirent->d_name;
                String strExt;
                if (!extractExt(strName, strExt) || strExt != m_strExt)
                {
                    continue;
                }
            }

            return true;
        }

        m_bExtractName = false;
        return false;
    }

    void UnixDir::close()
    {
        if (NULL == m_pDir)
        {
            return;
        }

        closedir(m_pDir);
        m_pDir = NULL;
        m_pDirent = NULL;
        m_bExtractName = false;
    }

    String UnixDir::getRoot() const
    {
        if (NULL == m_pDir)
            return "";

        return m_strRoot;
    }

    String UnixDir::getFileName() const
    {
        if (NULL == m_pDir || NULL == m_pDirent)
            return "";

        if (!m_bExtractName)
        {
            String strFilePath = m_pDirent->d_name;
            extractFileName(strFilePath, m_strName, m_strTitle);
        }

        return m_strName;
    }

    String UnixDir::getFilePath() const
    {
        if (NULL == m_pDir || NULL == m_pDirent)
            return "";

        String strPath = m_pDirent->d_name;

        if (!m_bExtractName)
        {
            extractFileName(strPath, m_strName, m_strTitle);
        }

        return m_strRoot + strPath;
    }

    String UnixDir::getFileTitle() const
    {
        if (NULL == m_pDir || NULL == m_pDirent)
            return "";

        if (!m_bExtractName)
        {
            String strPath = m_pDirent->d_name;
            extractFileName(strPath, m_strName, m_strTitle);
        }

        return m_strTitle;
    }

    uint32_t UnixDir::getLength() const
    {
        if (m_pDir == nullptr || m_pDirent == nullptr)
        {
            return 0;
        }

        String strPath = m_strRoot + String(m_pDirent->d_name);
        struct stat s;
        int result = stat(strPath.c_str(), &s);

        return (result == 0 ? (uint32_t)s.st_size : 0);
    }

    bool UnixDir::isDots() const
    {
        if (NULL == m_pDir || NULL == m_pDirent)
            return false;

        return (strcmp(m_pDirent->d_name, ".") == 0
            || strcmp(m_pDirent->d_name, "..") == 0);
    }

    bool UnixDir::isDirectory() const
    {
        if (NULL == m_pDir || NULL == m_pDirent)
            return false;

        String strPath = m_strRoot + String(m_pDirent->d_name);
        struct stat s;
        int result = stat(strPath.c_str(), &s);

        return (result == 0 && S_ISDIR(s.st_mode));
    }

    bool UnixDir::makeDir(const String &strDir)
    {
        if (strDir.empty() || strDir == "")
            return false;

		return (::mkdir(strDir.c_str(), S_IRWXU) == 0);
    }

    bool UnixDir::removeDir(const String &strDir)
    {
        if (strDir.empty() || strDir == "")
            return false;

		return (::rmdir(strDir.c_str()) == 0);
    }

    bool UnixDir::remove(const String &strFileName)
    {
        if (strFileName.empty() || strFileName == "")
            return false;

		return (::remove(strFileName.c_str()) == 0);
    }

    bool UnixDir::rename(const String &srcPath, const String &dstPath, bool overwriteExisting/* = true */)
    {
        if (srcPath.empty() || dstPath.empty())
            return false;

        if (!overwriteExisting && exists(dstPath))
            return false;

        return (::rename(srcPath.c_str(), dstPath.c_str()) == 0);
    }

    bool UnixDir::exists(const String &strPath) const
    {
        struct stat s;
        int result = stat(strPath.c_str(), &s);
        return (result == 0);
    }

    long_t UnixDir::getCreationTime(const String &filename) const
    {
        long_t timestamp = 0;
        struct stat s;
        int result = stat(filename.c_str(), &s);
        if (result == 0)
            timestamp = (long_t)s.st_ctime;
        return timestamp;
    }

    long_t UnixDir::getLastAccessTime(const String &filename) const
    {
        long_t timestamp = 0;
        struct stat s;
        int result = stat(filename.c_str(), &s);
        if (result == 0)
            timestamp = (long_t)s.st_atime;
        return timestamp;
    }

    long_t UnixDir::getLastWriteTime(const String &filename) const
    {
        long_t timestamp = 0;
        struct stat s;
        int result = stat(filename.c_str(), &s);
        if (result == 0)
            timestamp = (long_t)s.st_mtime;
        return timestamp;
    }

    bool UnixDir::isDirectory(const String &path) const
    {
        struct stat s;
        int result = stat(path.c_str(), &s);
        return (result == 0 && S_ISDIR(s.st_mode));
    }

    String UnixDir::getCurrentPath() const
    {
        String result;
        char *cwd = getcwd(NULL, 0);
        if (cwd != nullptr)
        {
            result = cwd;
            free(cwd);
        }
        return result;
    }

    char UnixDir::getNativeSeparator() const
    {
        return '/';
    }

    String UnixDir::getResourcePath(const String &logicalPath) const
    {
        return getAppPath() + getNativeSeparator() + logicalPath;
    }

    DataStream *UnixDir::openAsset(const String &path) const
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

    bool UnixDir::isCaseSensitiveFileSystem() const
    {
        return true;
    }

    String UnixDir::resolveExecutablePath(const String &baseDir, const String &appName) const
    {
        if (appName.empty())
        {
            return String();
        }

        if (baseDir.empty())
        {
            return appName;
        }

        if (baseDir.back() == '/' || baseDir.back() == '\\')
        {
            return baseDir + appName;
        }

        return baseDir + getNativeSeparator() + appName;
    }

    TResult UnixDir::moveToTrash(const String &path)
    {
        (void)path;
        return T3D_ERR_NOT_SUPPORT;
    }

    bool UnixDir::extractRoot(const String &strPath, String &strRoot)
    {
        // 取 / 与 \ 中更靠后的那个，避免混合分隔符时截错根目录
        const size_t posSlash = strPath.rfind('/');
        const size_t posBack = strPath.rfind('\\');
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
            strRoot = strPath.substr(0, nPos + 1);
            return true;
        }

        return false;
    }

    bool UnixDir::extractExt(const String &strName, String &strExt)
    {
        bool bResult = false;

        size_t nPos = strName.rfind(".");

        if (nPos != -1)
        {
            bResult = true;
            size_t nLength = strName.length();
            size_t nCount = nLength - nPos - 1;
            size_t nOffset = nPos + 1;
            strExt = strName.substr(nOffset, nCount);
        }
        else
        {
            bResult = false;
        }

        return bResult;
    }

    bool UnixDir::extractFileName(const String &strPath, String &strName, String &strTitle) const
    {
        bool bResult = false;

        strName = strPath;

        size_t nPos = strName.rfind(".");
        size_t nCount = nPos;
        size_t nOffset = 0;
        if (nPos == 0)
            strTitle = "";
        else
            strTitle = strPath.substr(nOffset, nCount);

        m_bExtractName = true;

        return bResult;
    }
}

