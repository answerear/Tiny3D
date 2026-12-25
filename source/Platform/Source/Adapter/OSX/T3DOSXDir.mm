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

#include "Adapter/OSX/T3DOSXDir.h"
#include "IO/T3DDir.h"
#include "T3DPlatformErrorDef.h"
#include <limits.h>
#include <mach-o/dyld.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#import <Foundation/Foundation.h>

namespace Tiny3D
{
    namespace
    {
        String buildUserStandardSubPath(NSSearchPathDirectory directory, const String &leafSubDir)
        {
            @autoreleasepool
            {
                NSArray<NSString *> *paths = NSSearchPathForDirectoriesInDomains(
                    directory, NSUserDomainMask, YES);
                if (paths == nil || paths.count == 0)
                {
                    return String();
                }

                const char *baseUtf8 = [paths.firstObject UTF8String];
                if (baseUtf8 == nullptr || baseUtf8[0] == '\0')
                {
                    return String();
                }

                String result(baseUtf8);
                const String &company = Dir::getCompany();
                const String &appName = Dir::getAppName();

                if (!company.empty())
                {
                    result += "/";
                    result += company;
                }

                if (!appName.empty())
                {
                    result += "/";
                    result += appName;
                }
                else if (company.empty())
                {
                    NSString *bundleId = [[NSBundle mainBundle] bundleIdentifier];
                    const char *idUtf8 = (bundleId != nil) ? [bundleId UTF8String] : nullptr;
                    result += "/";
                    result += (idUtf8 != nullptr && idUtf8[0] != '\0') ? idUtf8 : "Tiny3D";
                }

                if (!leafSubDir.empty())
                {
                    result += "/";
                    result += leafSubDir;
                }

                Dir::makeDirs(result);
                return result;
            }
        }
    }

    OSXDir::OSXDir()
    {
        
    }
    
    OSXDir::~OSXDir()
    {
        
    }

    long_t OSXDir::getCreationTime() const
    {
        if (m_pDir == nullptr || m_pDirent == nullptr)
        {
            return 0;
        }

        return getCreationTime(m_strRoot + String(m_pDirent->d_name));
    }

    long_t OSXDir::getCreationTime(const String &filename) const
    {
        struct stat s {};
        if (stat(filename.c_str(), &s) != 0)
        {
            return 0;
        }

#if defined(_DARWIN_FEATURE_64_BIT_INODE) || defined(__APPLE__)
        return (s.st_birthtimespec.tv_sec > 0)
            ? static_cast<long_t>(s.st_birthtimespec.tv_sec)
            : static_cast<long_t>(s.st_ctime);
#else
        return static_cast<long_t>(s.st_ctime);
#endif
    }
    
    long_t OSXDir::getLastAccessTime() const
    {
        if (m_pDir == nullptr || m_pDirent == nullptr)
        {
            return 0;
        }

        long_t timestamp = 0;
        
        do
        {
            struct stat s;
            String strPath = m_strRoot + String(m_pDirent->d_name);
            int result = stat(strPath.c_str(), &s);
            if (result != 0)
                break;
            timestamp = (long_t)s.st_atime;
        } while (0);
        
        
        return timestamp;
    }
    
    long_t OSXDir::getLastWriteTime() const
    {
        if (m_pDir == nullptr || m_pDirent == nullptr)
        {
            return 0;
        }

        long_t timestamp = 0;
        
        do
        {
            struct stat s;
            String strPath = m_strRoot + String(m_pDirent->d_name);
            int result = stat(strPath.c_str(), &s);
            if (result != 0)
                break;
            timestamp = (long_t)s.st_mtime;
        } while (0);
        
        return timestamp;
    }
    
    String OSXDir::getCachePath() const
    {
        const String appPath = getAppPath();
        const bool useUserDir = !Dir::getCompany().empty()
            || !Dir::getAppName().empty()
            || appPath.empty()
            || access(appPath.c_str(), W_OK) != 0;

        if (useUserDir)
        {
            const String standardPath = buildUserStandardSubPath(NSCachesDirectory, "");
            if (!standardPath.empty())
            {
                return standardPath;
            }
        }

        return appPath + "/Caches";
    }
    
    String OSXDir::getAppPath() const
    {
        char buf[PATH_MAX];
        uint32_t size = sizeof(buf);
        if (_NSGetExecutablePath(buf, &size) != 0)
        {
            return String();
        }

        char resolved[PATH_MAX];
        if (realpath(buf, resolved) == nullptr)
        {
            strncpy(resolved, buf, sizeof(resolved) - 1);
            resolved[sizeof(resolved) - 1] = '\0';
        }

        String path(resolved);
        const size_t slash = path.find_last_of('/');
        if (slash != String::npos)
        {
            path.erase(slash);
        }
        return path;
    }
    
    String OSXDir::getWritablePath() const
    {
        const String appPath = getAppPath();
        const bool useUserDir = !Dir::getCompany().empty()
            || !Dir::getAppName().empty()
            || appPath.empty()
            || access(appPath.c_str(), W_OK) != 0;

        if (useUserDir)
        {
            const String standardPath = buildUserStandardSubPath(NSApplicationSupportDirectory, "Save");
            if (!standardPath.empty())
            {
                return standardPath;
            }
        }

        return appPath + "/Save";
    }
    
    String OSXDir::getLibraryPath() const
    {
        return getAppPath();
    }

    bool OSXDir::isCaseSensitiveFileSystem() const
    {
        // TODO(OSX): macOS APFS 默认大小写不敏感（可选查 NSURLVolumeSupportsCaseSensitiveNamesKey）
        return false;
    }

    String OSXDir::resolveExecutablePath(const String &baseDir, const String &appName) const
    {
        // TODO(OSX): 优先探测 <baseDir>/<appName>.app/Contents/MacOS/<appName>，不存在则回退裸二进制路径
        (void)baseDir;
        (void)appName;
        return String();
    }

    TResult OSXDir::moveToTrash(const String &path)
    {
        // TODO(OSX): 使用 NSFileManager trashItemAtURL 实现
        (void)path;
        return T3D_ERR_NOT_IMPLEMENT;
    }
}

