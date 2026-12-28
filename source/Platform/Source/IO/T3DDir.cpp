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

#define USE_CPP_17

#include "IO/T3DDir.h"

#include "T3DLocale.h"
#include "Adapter/T3DFactoryInterface.h"
#include "Adapter/T3DDirInterface.h"
#include "T3DPlatform.h"
#include "T3DPlatformErrorDef.h"
#include "T3DType.h"

#if defined (USE_CPP_17)
#include <filesystem>
#if defined (T3D_OS_WINDOWS)
#include <windows.h>
#endif
#endif


namespace Tiny3D
{
#if defined (USE_CPP_17)
    namespace
    {
        std::filesystem::path toFilesystemPath(const String &utf8Path)
        {
#if defined (T3D_OS_WINDOWS)
            if (utf8Path.empty())
            {
                return std::filesystem::path();
            }

            if (Locale::getInstancePtr() != nullptr)
            {
                return std::filesystem::path(T3D_LOCALE.UTF8ToUnicode(utf8Path));
            }

            int len = ::MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(),
                                            static_cast<int>(utf8Path.size()), nullptr, 0);
            if (len <= 0)
            {
                return std::filesystem::path();
            }

            WString wPath(static_cast<size_t>(len), L'\0');
            ::MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(),
                                  static_cast<int>(utf8Path.size()), &wPath[0], len);
            return std::filesystem::path(wPath);
#else
            return std::filesystem::path(utf8Path);
#endif
        }
    }
#endif
    
    
    //--------------------------------------------------------------------------

    IDir *Dir::sDir = nullptr;

    String Dir::sCompany;
    String Dir::sAppName;
    String Dir::sCachePath;
    String Dir::sAppPath;
    String Dir::sWritablePath;
    String Dir::sLibPath;

    char Dir::NATIVE_SEPARATOR = 0;

    //--------------------------------------------------------------------------

    Dir::Dir()
    {
        mDir = T3D_PLATFORM_FACTORY.createPlatformDir();
    }

    //--------------------------------------------------------------------------

    Dir::~Dir()
    {
        T3D_SAFE_DELETE(mDir);
    }

    //--------------------------------------------------------------------------

    void Dir::exit()
    {
        T3D_SAFE_DELETE(sDir)
    }

    //--------------------------------------------------------------------------

    bool Dir::findFile(const String &strPath)
    {
        if (mDir != nullptr)
        {
            return mDir->findFile(strPath);
        }

        return false;
    }

    //--------------------------------------------------------------------------

    bool Dir::findNextFile()
    {
        if (mDir != nullptr)
        {
            return mDir->findNextFile();
        }

        return false;
    }

    //--------------------------------------------------------------------------

    void Dir::close()
    {
        if (mDir != nullptr)
        {
            mDir->close();
        }
    }

    //--------------------------------------------------------------------------

    String Dir::getRoot() const
    {
        if (mDir != nullptr)
        {
            return mDir->getRoot();
        }

        return "";
    }

    //--------------------------------------------------------------------------

    String Dir::getFileName() const
    {
        if (mDir != nullptr)
        {
            return mDir->getFileName();
        }

        return "";
    }

    //--------------------------------------------------------------------------

    String Dir::getFilePath() const
    {
        if (mDir != nullptr)
        {
            return mDir->getFilePath();
        }

        return "";
    }

    //--------------------------------------------------------------------------

    String Dir::getFileTitle() const
    {
        if (mDir != nullptr)
        {
            return mDir->getFileTitle();
        }

        return "";
    }

    //--------------------------------------------------------------------------

    uint32_t Dir::getFileSize() const
    {
        if (mDir != nullptr)
        {
            return mDir->getLength();
        }

        return 0;
    }

    //--------------------------------------------------------------------------

    bool Dir::isDots() const
    {
        if (mDir != nullptr)
        {
            return mDir->isDots();
        }

        return false;
    }

    //--------------------------------------------------------------------------

    bool Dir::isDirectory() const
    {
        if (mDir != nullptr)
        {
            return mDir->isDirectory();
        }

        return false;
    }

    //--------------------------------------------------------------------------

    long_t Dir::getCreationTime() const
    {
        if (mDir != nullptr)
        {
            return mDir->getCreationTime();
        }

        return 0;
    }

    //--------------------------------------------------------------------------

    long_t Dir::getLastAccessTime() const
    {
        if (mDir != nullptr)
        {
            return mDir->getLastAccessTime();
        }

        return 0;
    }

    //--------------------------------------------------------------------------

    long_t Dir::getLastWriteTime() const
    {
        if (mDir != nullptr)
        {
            return mDir->getLastWriteTime();
        }

        return 0;
    }

    //--------------------------------------------------------------------------

    long_t Dir::getCreationTime(const String &filename)
    {
        if (nullptr == sDir)
        {
            sDir = T3D_PLATFORM_FACTORY.createPlatformDir();
        }

        if (sDir != nullptr)
        {
            return sDir->getCreationTime(filename);
        }

        return 0;
    }

    //--------------------------------------------------------------------------
    
    long_t Dir::getLastAccessTime(const String &filename)
    {
        if (nullptr == sDir)
        {
            sDir = T3D_PLATFORM_FACTORY.createPlatformDir();
        }

        if (sDir != nullptr)
        {
            return sDir->getLastAccessTime(filename);
        }

        return 0;
    }
    
    //--------------------------------------------------------------------------

    long_t Dir::getLastWriteTime(const String &filename)
    {
        if (nullptr == sDir)
        {
            sDir = T3D_PLATFORM_FACTORY.createPlatformDir();
        }

        if (sDir != nullptr)
        {
            return sDir->getLastWriteTime(filename);
        }

        return 0;
    }
    
    //--------------------------------------------------------------------------

    bool Dir::makeDir(const String &strDir)
    {
#if defined (USE_CPP_17)
        std::error_code ec;
        return std::filesystem::create_directory(toFilesystemPath(strDir), ec);
#else
        if (nullptr == sDir)
            sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

        if (sDir != nullptr)
        {
            return sDir->makeDir(strDir);
        }

        return false;
#endif
    }

    //--------------------------------------------------------------------------

    bool Dir::makeDirs(const String &strDir)
    {
        if (strDir.empty())
        {
            return false;
        }

#if defined (USE_CPP_17)
        std::error_code ec;
        std::filesystem::create_directories(toFilesystemPath(strDir), ec);
        return !ec;
#else
        if (exists(strDir))
        {
            return isDirectory(strDir);
        }

        // 逐级创建，兼容路径里混用 '/' 和 '\\' 的情况
        String path;
        path.reserve(strDir.length());

        for (size_t i = 0; i < strDir.length(); ++i)
        {
            const char c = strDir[i];

            if (c == '/' || c == '\\')
            {
                // 跳过盘符（如 "D:"）和根目录本身
                if (!path.empty() && path.back() != ':' && !exists(path))
                {
                    makeDir(path);
                }
            }

            path.push_back(c);
        }

        if (!exists(path))
        {
            makeDir(path);
        }

        return exists(strDir) && isDirectory(strDir);
#endif
    }

    //--------------------------------------------------------------------------

    bool Dir::removeDir(const String &strDir, bool force/* = false */)
    {
#if defined(USE_CPP_17)
        std::error_code ec;
        return std::filesystem::remove_all(toFilesystemPath(strDir), ec) > 0 && !ec;
#else
        if (nullptr == sDir)
            sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

        bool ret = false;
        
        if (sDir != nullptr)
        {
            if (force)
            {
                Dir dir;
                bool working = dir.findFile(strDir + getNativeSeparator() + "*.*");

                while (working)
                {
                    if (dir.isDots())
                    {
                        // . or ..
                    }
                    else if (dir.isDirectory())
                    {
                        // directory
                        const String filePath = dir.getFilePath();
                        removeDir(filePath, true);
                    }
                    else
                    {
                        // file
                        const String filePath = dir.getFilePath();
                        remove(filePath);
                    }

                    working = dir.findNextFile();
                }
                
                sDir->removeDir(strDir);

                dir.close();
            }
            else
            {
                ret = sDir->removeDir(strDir);
            }
        }

        return ret;
#endif
    }

    //--------------------------------------------------------------------------

    bool Dir::remove(const String &strFileName)
    {
#if defined (USE_CPP_17)
        std::error_code ec;
        return std::filesystem::remove(toFilesystemPath(strFileName), ec);
#else
        if (nullptr == sDir)
            sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

        if (sDir != nullptr)
        {
            return sDir->remove(strFileName);
        }

        return false;
#endif
    }

    //--------------------------------------------------------------------------

    bool Dir::exists(const String &strPath)
    {
#if defined (USE_CPP_17)
        std::error_code ec;
        return std::filesystem::exists(toFilesystemPath(strPath), ec);
#else
        if (nullptr == sDir)
            sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

        if (sDir != nullptr)
        {
            return sDir->exists(strPath);
        }
#endif
        return false;
    }

    //--------------------------------------------------------------------------

    bool Dir::isDirectory(const String &path)
    {
#if defined(USE_CPP_17)
        std::error_code ec;
        return std::filesystem::is_directory(toFilesystemPath(path), ec);
#else
        if (nullptr == sDir)
            sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

        if (sDir != nullptr)
        {
            return sDir->isDirectory(path);
        }
#endif
        return false;
    }

    //--------------------------------------------------------------------------

    bool Dir::copy(const String &srcPath, const String &dstPath, bool overwriteExisting)
    {
        std::filesystem::copy_options opts = std::filesystem::copy_options::skip_existing;
        if (overwriteExisting)
            opts = std::filesystem::copy_options::overwrite_existing;
        std::error_code ec;
        return std::filesystem::copy_file(toFilesystemPath(srcPath), toFilesystemPath(dstPath), opts, ec);
    }

    //--------------------------------------------------------------------------

    bool Dir::rename(const String &srcPath, const String &dstPath, bool overwriteExisting/* = true */)
    {
        if (nullptr == sDir)
            sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

        if (sDir != nullptr)
        {
            return sDir->rename(srcPath, dstPath, overwriteExisting);
        }

        return false;
    }

    //--------------------------------------------------------------------------

    bool Dir::copyDir(const String &srcPath, const String &dstPath, bool overwriteExisting)
    {
        std::filesystem::copy_options opts = std::filesystem::copy_options::skip_existing | std::filesystem::copy_options::recursive;
        namespace fs = std::filesystem;
        if (overwriteExisting)
            opts = fs::copy_options::overwrite_existing | fs::copy_options::recursive;
        std::error_code ec;
        fs::copy(toFilesystemPath(srcPath), toFilesystemPath(dstPath), opts, ec);
        return ec.value() == 0;
    }

    //--------------------------------------------------------------------------

    const String &Dir::getCachePath()
    {
        if (sCachePath.empty())
        {
            if (nullptr == sDir)
                sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

            if (sDir != nullptr)
            {
                sCachePath = sDir->getCachePath();
            }
        }

        return sCachePath;
    }

    //--------------------------------------------------------------------------

    const String &Dir::getAppPath()
    {
        if (sAppPath.empty())
        {
            if (nullptr == sDir)
                sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

            if (sDir != nullptr)
            {
                sAppPath = sDir->getAppPath();
            }
        }

        return sAppPath;
    }

    //--------------------------------------------------------------------------

    String Dir::getCurrentPath()
    {
        String path;
        
        if (nullptr == sDir)
            sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

        if (sDir != nullptr)
        {
            path = sDir->getCurrentPath();
        }
        
        return path;
    }

    //--------------------------------------------------------------------------

    const String &Dir::getWritablePath()
    {
        if (sWritablePath.empty())
        {
            if (nullptr == sDir)
                sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

            if (sDir != nullptr)
            {
                sWritablePath = sDir->getWritablePath();
            }
        }

        return sWritablePath;
    }

    //--------------------------------------------------------------------------

    const String &Dir::getLibraryPath()
    {
        if (sLibPath.empty())
        {
            if (nullptr == sDir)
                sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

            if (sDir != nullptr)
            {
                sLibPath = sDir->getLibraryPath();
            }
        }

        return sLibPath;
    }

    //--------------------------------------------------------------------------

    char Dir::getNativeSeparator()
    {
        if (NATIVE_SEPARATOR == 0)
        {
            if (nullptr == sDir)
                sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

            if (sDir != nullptr)
            {
                NATIVE_SEPARATOR = sDir->getNativeSeparator();
            }
        }

        return NATIVE_SEPARATOR;
    }

    //--------------------------------------------------------------------------

    String Dir::getResourcePath(const String &logicalPath)
    {
        if (nullptr == sDir)
            sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

        if (sDir != nullptr)
        {
            return sDir->getResourcePath(logicalPath);
        }

        return logicalPath;
    }

    //--------------------------------------------------------------------------

    DataStream *Dir::openAsset(const String &path)
    {
        if (nullptr == sDir)
            sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

        if (sDir != nullptr)
        {
            return sDir->openAsset(path);
        }

        return nullptr;
    }

    //--------------------------------------------------------------------------

    bool Dir::parsePath(const String& path, String& dir, String& title, String& ext)
    {
        String name;

        bool ret = parsePath(path, dir, name);
        if (ret)
        {
            String::size_type pos = name.find_last_of('.');

            if (pos == String::npos)
            {
                title = name;
                ext = "";
            }
            else
            {
                title = name.substr(0, pos);
                ext = name.substr(pos + 1);
            }
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    bool Dir::parsePath(const String& path, String& dir, String& name)
    {
        // 路径可能混用两种分隔符（如 "Core\../build/Generated\.deps\X.deps"），必须一起找
        String::size_type pos = path.find_last_of("/\\");

        if (pos == String::npos)
        {
            name = path;
            dir = "";
        }
        else
        {
            dir = path.substr(0, pos);
            name = path.substr(pos + 1);
        }

        return true;
    }

    //--------------------------------------------------------------------------

    bool Dir::parsePath(const String& path, String& name)
    {
        String dir;
        return parsePath(path, dir, name);
    }

    //--------------------------------------------------------------------------

    String Dir::formatPath(const String& path)
    {
        String fullpath;
        
        if (path[0] == '.')
        {
            // 相对路径
            fullpath = Dir::getCurrentPath() + Dir::getNativeSeparator() + path;
        }
        else
        {
            fullpath = path;
        }
        
        // 根前缀在下面按分隔符拆分再重组的过程中会丢掉，必须先留一份。POSIX 绝对
        // 路径以 '/' 开头，Windows UNC 路径以 '\\' 开头，而 "C:\" 这种盘符开头的
        // 没有前导分隔符，不受影响。
        size_t leadingSeps = 0;
        while (leadingSeps < fullpath.length()
            && (fullpath[leadingSeps] == '\\' || fullpath[leadingSeps] == '/'))
        {
            ++leadingSeps;
        }

        TList<String> strings;
        String s;
        s.reserve(fullpath.size());
        size_t jumpCount = 0;
        int32_t i = (int32_t)fullpath.length() - 1;
        
        while (i >= 0)
        {
            if (fullpath[i] == '\\' || fullpath[i] == '/')
            {
                if (!s.empty() && jumpCount == 0)
                {
                    strings.push_front(s);
                    s.clear();
                }
                else if (jumpCount > 0)
                {
                    // 退掉一级目录
                    jumpCount--;
                }
            }
            else
            {
                if (i > 0 && fullpath[i] == '.' && fullpath[i-1] == '.')
                {
                    // 要退到上一级目录，也就是删掉上一级目录
                    jumpCount++;
                    i-=2;
                }
                else if (fullpath[i] == '.')
                {
                    // 只有单独的 "." 分量（./ 或 /./）才丢掉。
                    // `.cxx` / `devenv.exe` 里的点是名字的一部分，不能吃掉。
                    const bool prevIsSepOrStart = (i == 0)
                        || fullpath[i - 1] == '\\' || fullpath[i - 1] == '/';
                    const bool nextIsSepOrEnd = (i + 1 >= (int32_t)fullpath.length())
                        || fullpath[i + 1] == '\\' || fullpath[i + 1] == '/';
                    if (prevIsSepOrStart && nextIsSepOrEnd)
                    {
                        // 当前目录分量，丢掉
                    }
                    else if (jumpCount == 0)
                    {
                        s.insert(s.begin(), '.');
                    }
                }
                else if (jumpCount == 0)
                {
                    // 没有跳到上一级目录，存起来
                    s.insert(s.begin(), fullpath[i]);
                }
            }
            
            i--;
        }

        if (!s.empty())
        {
            strings.push_front(s);
        }

        String ret(leadingSeps, getNativeSeparator());
        ret.reserve(fullpath.size());
        
        // 重新用系统路径分隔符组合路径
        i = 0;
        for (const auto &str : strings)
        {
            ret += str;
            if (i != strings.size() - 1)
                ret += getNativeSeparator();
            i++;
        }        
        
        return ret;
    }

    //--------------------------------------------------------------------------

    bool Dir::isCaseSensitiveFileSystem()
    {
        if (nullptr == sDir)
            sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

        if (sDir != nullptr)
        {
            return sDir->isCaseSensitiveFileSystem();
        }

        return true;
    }

    //--------------------------------------------------------------------------

    String Dir::getExecutablePath(const String &baseDir, const String &appName)
    {
        if (nullptr == sDir)
            sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

        if (sDir != nullptr)
        {
            return sDir->resolveExecutablePath(baseDir, appName);
        }

        return String();
    }

    //--------------------------------------------------------------------------

    String Dir::getAppExecutablePath(const String &appName)
    {
        return getExecutablePath(getAppPath(), appName);
    }

    //--------------------------------------------------------------------------

    bool Dir::pathsEqual(const String &lhs, const String &rhs)
    {
        if (lhs.empty() && rhs.empty())
        {
            return true;
        }

        if (lhs.empty() || rhs.empty())
        {
            return false;
        }

        const String normLhs = formatPath(lhs);
        const String normRhs = formatPath(rhs);

        if (isCaseSensitiveFileSystem())
        {
            return normLhs == normRhs;
        }

        if (normLhs.size() != normRhs.size())
        {
            return false;
        }

        for (size_t i = 0; i < normLhs.size(); ++i)
        {
            char c1 = normLhs[i];
            char c2 = normRhs[i];
            if (c1 >= 'A' && c1 <= 'Z')
            {
                c1 = static_cast<char>(c1 - 'A' + 'a');
            }
            if (c2 >= 'A' && c2 <= 'Z')
            {
                c2 = static_cast<char>(c2 - 'A' + 'a');
            }
            if (c1 != c2)
            {
                return false;
            }
        }

        return true;
    }

    //--------------------------------------------------------------------------

    TResult Dir::moveToTrash(const String &path)
    {
        if (path.empty())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (!exists(path))
        {
            return T3D_ERR_FILE_NOT_EXIST;
        }

        if (nullptr == sDir)
            sDir = T3D_PLATFORM_FACTORY.createPlatformDir();

        if (sDir == nullptr)
        {
            return T3D_ERR_NOT_SUPPORT;
        }

        return sDir->moveToTrash(path);
    }

    //--------------------------------------------------------------------------
}
