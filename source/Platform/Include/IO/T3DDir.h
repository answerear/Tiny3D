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

#ifndef __T3D_DIR_H__
#define __T3D_DIR_H__


#include "T3DType.h"
#include "T3DMacro.h"
#include "T3DPlatformPrerequisites.h"
#include "T3DNoncopyable.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class IDir;
    class DataStream;

    /**
     * \brief 目录枚举、路径查询和文件操作的门面
     * \remarks 实例枚举转发给构造时创建的平台 IDir。makeDir、makeDirs、remove、
     *          removeDir、exists、isDirectory(路径)、copy、copyDir 在实现里走
     *          std::filesystem（路径先经 UTF8ToANSI）。rename、时间戳、资源路径
     *          和若干路径查询转发给懒创建的静态 IDir。
     */
    class T3D_PLATFORM_API Dir : public Allocator, public Noncopyable
    {
    public:
        /**
         * \brief 向平台工厂要一个 IDir 并保存到 mDir
         * \remarks 工厂返回空时 mDir 为 nullptr，之后的实例枚举接口按失败值返回
         */
        Dir();

        /**
         * \brief 释放 mDir
         */
        ~Dir();

        /**
         * \brief 按路径模式开始枚举，并定位到第一项
         * \param [in] strPath : 目录与匹配模式。平台实现遇到空串返回 false
         * \return mDir 为空、路径为空或无法开始枚举时返回 false，否则返回 true
         * \remarks Windows 把路径交给 FindFirstFile，其 findNextFile 不做扩展名过滤。
         *          Unix 打开最后一个分隔符之前的目录。Unix 的 findNextFile 只对非目录项做扩展名过滤：
         *          记录的扩展名不是空串也不是 "*"，且与该项扩展名不同时继续下一项。
         *          路径里没有 '.' 时，Unix 的 extractExt 不改写上一次记录的扩展名
         */
        bool findFile(const String &strPath);

        /**
         * \brief 推进到下一项
         * \return mDir 为空、没有进行中的枚举或已到末尾时返回 false，否则返回 true
         */
        bool findNextFile();

        /**
         * \brief 结束当前枚举
         * \remarks mDir 为空时不做事。没有进行中的枚举时平台实现也不做事
         */
        void close();

        /**
         * \brief 当前枚举的目录
         * \return mDir 为空或未在枚举时返回空串
         */
        String getRoot() const;

        /**
         * \brief 当前项的文件名（含扩展名）
         * \return mDir 为空或没有当前项时返回空串
         */
        String getFileName() const;

        /**
         * \brief 当前项的完整路径
         * \return mDir 为空或没有当前项时返回空串
         */
        String getFilePath() const;

        /**
         * \brief 当前项去掉扩展名后的文件名
         * \return mDir 为空或没有当前项时返回空串
         * \remarks Windows 与 Unix 从最后一个 '.' 之前截取。文件名以 '.' 开头且只有这一处点时标题为空；没有 '.' 时标题等于文件名
         */
        String getFileTitle() const;

        /**
         * \brief 当前项的字节大小
         * \return mDir 为空时返回 0。Windows 在查找句柄无效时返回 0，否则返回 nFileSizeLow。Unix 在 stat 失败时返回 0
         * \note Unix 实现未判断当前目录项指针是否为空
         */
        uint32_t getFileSize() const;

        /**
         * \brief 当前项是否为 "." 或 ".."
         * \return 是这两种名字时返回 true。mDir 为空或没有当前项时返回 false
         * \remarks Windows 还要求该项带目录属性
         */
        bool isDots() const;

        /**
         * \brief 当前项是否为目录
         * \return 是目录返回 true。mDir 为空、没有当前项或不是目录时返回 false
         */
        bool isDirectory() const;

        /**
         * \brief 当前枚举项的 st_ctime（自 1970-01-01 起的秒数）
         * \return mDir 为空或平台 stat 失败时返回 0
         * \remarks Windows 取 _stat64 的 st_ctime。Linux、macOS、iOS 与 Android 取 stat 的 st_ctime
         */
        long_t getCreationTime() const;

        /**
         * \brief 当前枚举项的最后访问时间 st_atime（自 1970-01-01 起的秒数）
         * \return mDir 为空或平台 stat 失败时返回 0
         */
        long_t getLastAccessTime() const;

        /**
         * \brief 当前枚举项的最后修改时间 st_mtime（自 1970-01-01 起的秒数）
         * \return mDir 为空或平台 stat 失败时返回 0
         */
        long_t getLastWriteTime() const;

        /**
         * \brief 查询指定路径的 st_ctime（自 1970-01-01 起的秒数），不依赖当前枚举
         * \param [in] filename : 文件或目录路径，原样交给平台实现
         * \return 静态 IDir 创建失败或 stat 失败时返回 0
         * \remarks 首次调用会懒创建 sDir。Windows 取 _stat64 的 st_ctime，Unix 取 stat 的 st_ctime
         */
        static long_t getCreationTime(const String &filename);

        /**
         * \brief 查询指定路径的 st_atime（自 1970-01-01 起的秒数），不依赖当前枚举
         * \param [in] filename : 文件或目录路径，原样交给平台实现
         * \return 静态 IDir 创建失败或 stat 失败时返回 0
         */
        static long_t getLastAccessTime(const String &filename);

        /**
         * \brief 查询指定路径的 st_mtime（自 1970-01-01 起的秒数），不依赖当前枚举
         * \param [in] filename : 文件或目录路径，原样交给平台实现
         * \return 静态 IDir 创建失败或 stat 失败时返回 0
         */
        static long_t getLastWriteTime(const String &filename);

        /**
         * \brief 创建单级目录
         * \param [in] strDir : 目录路径。先从 UTF-8 转为 ANSI，再交给 std::filesystem::create_directory
         * \return 新目录创建成功返回 true。目录已存在、父目录不存在或创建失败返回 false
         * \note 不创建缺失的中间层级，也不检查 error_code
         */
        static bool makeDir(const String &strDir);

        /**
         * \brief 创建路径上缺失的每一级目录
         * \param [in] strDir : 目录路径。空串直接返回 false。非空时先从 UTF-8 转为 ANSI
         * \return std::filesystem::create_directories 没有设置 error_code 时返回 true。目标已经是目录时同样返回 true
         */
        static bool makeDirs(const String &strDir);

        /**
         * \brief 递归删除路径及其内容
         * \param [in] strDir : 要删除的路径。先从 UTF-8 转为 ANSI，再交给 std::filesystem::remove_all
         * \param [in] force : 形参保留。当前实现不读取它
         * \return remove_all 的删除数量非 0 时返回 true。路径不存在时数量为 0，返回 false
         * \note 不检查 error_code。删除数量非 0 时，即使中途出错也可能返回 true
         */
        static bool removeDir(const String &strDir, bool force = false);

        /**
         * \brief 删除文件或空目录
         * \param [in] strFileName : 路径。先从 UTF-8 转为 ANSI，再交给 std::filesystem::remove
         * \return 删除成功返回 true。路径不存在或删除失败返回 false
         * \note 不检查 error_code，直接采用 remove 的布尔返回值
         */
        static bool remove(const String &strFileName);

        /**
         * \brief 路径是否存在（文件或目录）
         * \param [in] strPath : 完整路径。先从 UTF-8 转为 ANSI
         * \return std::filesystem::exists 为真时返回 true，否则返回 false
         */
        static bool exists(const String &strPath);

        /**
         * \brief 给定路径是否为目录
         * \param [in] path : 完整路径。先从 UTF-8 转为 ANSI
         * \return std::filesystem::is_directory 为真时返回 true。路径无效或不是目录时返回 false
         */
        static bool isDirectory(const String &path);

        /**
         * \brief 复制单个文件
         * \param [in] srcPath : 源文件。先从 UTF-8 转为 ANSI
         * \param [in] dstPath : 目标文件。先从 UTF-8 转为 ANSI
         * \param [in] overwriteExisting : true 时用 overwrite_existing，false 时用 skip_existing
         * \return std::filesystem::copy_file 的返回值。未复制（含目标已存在而跳过）或失败时为 false
         * \note 不检查 error_code，也不复制目录
         */
        static bool copy(const String &srcPath, const String &dstPath, bool overwriteExisting);

        /**
         * \brief 递归复制目录
         * \param [in] srcPath : 源目录。先从 UTF-8 转为 ANSI
         * \param [in] dstPath : 目标路径。先从 UTF-8 转为 ANSI
         * \param [in] overwriteExisting : true 时用 overwrite_existing|recursive，false 时用 skip_existing|recursive
         * \return std::filesystem::copy 的 error_code 值为 0 时返回 true，否则返回 false
         */
        static bool copyDir(const String &srcPath, const String &dstPath, bool overwriteExisting);

        /**
         * \brief 把 srcPath 重命名或移动到 dstPath
         * \param [in] srcPath : 源路径。空串时平台实现返回 false
         * \param [in] dstPath : 目标路径。空串时平台实现返回 false
         * \param [in] overwriteExisting : 目标已存在时是否仍执行。false 且目标已存在时平台实现返回 false
         * \return 静态 IDir 创建失败时返回 false，否则返回平台实现的结果
         * \remarks Windows 使用 MoveFileExW，overwriteExisting 为 true 时带 MOVEFILE_REPLACE_EXISTING。Unix 使用 rename
         */
        static bool rename(const String &srcPath, const String &dstPath, bool overwriteExisting = true);

        /**
         * \brief 平台缓存目录。首次得到非空结果后缓存在 sCachePath
         * \return sCachePath 的引用。平台实现未创建或查询失败时可能仍是空串，下次调用会再查
         * \remarks Windows 取 CSIDL_LOCAL_APPDATA，公司名或应用名非空时逐级接在后面，并在缺失时 makeDir。
         *          Linux 与 macOS 为 getAppPath() 加 "/Caches"。iOS 取 NSCachesDirectory。
         *          Android 取内部存储路径的上级目录再加 "/cache"
         */
        static const String &getCachePath();

        /**
         * \brief 平台应用程序路径。首次得到非空结果后缓存在 sAppPath
         * \return sAppPath 的引用。查询失败时可能仍是空串，下次调用会再查
         * \remarks Windows 取模块文件所在目录。Linux 取 getcwd。macOS 取可执行文件所在目录。
         *          iOS 取 main bundle 的 resourcePath。Android 经 JNI GetApkPath 取得 APK 路径，失败时为空串
         */
        static const String &getAppPath();

        /**
         * \brief 进程当前工作目录。不写入静态缓存
         * \return 静态 IDir 创建失败时返回空串，否则返回平台实现的结果
         * \remarks Unix 基类在 getcwd 失败时返回空串。Windows 调用 _getcwd 后做 ANSI 到 UTF-8 转换，未检查 _getcwd 是否成功
         */
        static String getCurrentPath();

        /**
         * \brief 平台可写目录。首次得到非空结果后缓存在 sWritablePath
         * \return sWritablePath 的引用。查询失败时可能仍是空串，下次调用会再查
         * \remarks Windows 与 macOS 为 getAppPath() 加 "/Save"（Windows 分隔符为 '\'）。
         *          Linux 为 getAppPath() 加 "/Documents"。iOS 取 NSDocumentDirectory，列表为空时为空串。
         *          Android 返回 SDL_AndroidGetInternalStoragePath()
         */
        static const String &getWritablePath();

        /**
         * \brief 动态库所在目录。首次得到非空结果后缓存在 sLibPath
         * \return sLibPath 的引用。查询失败时可能仍是空串，下次调用会再查
         * \remarks Windows、Linux、macOS 与 iOS 返回与 getAppPath() 相同的路径。
         *          Android 返回内部存储上级目录下的 "lib"
         */
        static const String &getLibraryPath();

        /**
         * \brief 本平台路径分隔符。首次取到非 0 值后缓存在 NATIVE_SEPARATOR
         * \return 静态 IDir 创建失败时返回 0。Windows 返回 '\'，Unix 系返回 '/'
         */
        static char getNativeSeparator();

        /**
         * \brief 把逻辑资源路径解析成平台上的物理路径
         * \param [in] logicalPath : 逻辑资源路径，原样参与拼接或规范化，不会被改成小写
         * \return 静态 IDir 创建失败时原样返回 logicalPath
         * \remarks Windows 与 Unix 返回 getAppPath()、原生分隔符与 logicalPath 的拼接。
         *          Android 把 '\' 换成 '/'，并去掉前导 "./" 与 '/'，得到 assets 相对路径
         */
        static String getResourcePath(const String &logicalPath);

        /**
         * \brief 按物理路径打开只读资源流
         * \param [in] path : 传给平台打开操作的路径
         * \return 成功返回堆上分配的 DataStream，调用方负责释放。静态 IDir 创建失败、分配失败或打开失败返回 nullptr
         * \remarks Windows 与 Unix 以只读方式打开 FileDataStream。Android 从 assets 拷贝到 MemoryDataStream
         */
        static DataStream *openAsset(const String &path);

        /**
         * \brief 从路径拆出目录、不带扩展名的文件名和扩展名
         * \param [in] path : 完整路径。'/' 与 '\' 都当作分隔符
         * \param [out] dir : 最后一个分隔符之前的部分。没有分隔符时为空串，不含分隔符本身
         * \param [out] title : 文件名里最后一个 '.' 之前的部分。没有 '.' 时等于文件名。点在文件名开头时为空串
         * \param [out] ext : 最后一个 '.' 之后的部分，不含 '.'。没有 '.' 时为空串
         * \return 当前实现总是返回 true
         */
        static bool parsePath(const String &path, String &dir, String &title, String &ext);

        /**
         * \brief 从路径拆出目录和带扩展名的文件名
         * \param [in] path : 完整路径。'/' 与 '\' 都当作分隔符
         * \param [out] dir : 最后一个分隔符之前的部分。没有分隔符时为空串
         * \param [out] name : 最后一个分隔符之后的部分。没有分隔符时等于 path
         * \return 当前实现总是返回 true
         */
        static bool parsePath(const String &path, String &dir, String &name);

        /**
         * \brief 从路径取出带扩展名的文件名
         * \param [in] path : 完整路径
         * \param [out] name : 最后一个分隔符之后的部分。没有分隔符时等于 path
         * \return 当前实现总是返回 true
         */
        static bool parsePath(const String &path, String &name);

        /**
         * \brief 把 '/' 与 '\' 换成平台分隔符，并消解 "." 与 ".."
         * \param [in] path : 原路径。首字符为 '.' 时先接在 getCurrentPath() 与平台分隔符之后
         * \return 规范化后的路径。前导连续分隔符按相同个数保留，并改用原生分隔符
         * \note 只丢掉独立的 "." 分量。名字里的点（如 ".cxx"）会保留。空串的首字符不是 '.'，结果为空串
         */
        static String formatPath(const String &path);

        /**
         * \brief 当前平台默认文件系统是否大小写敏感
         * \return 静态 IDir 存在时返回其 isCaseSensitiveFileSystem() 结果；否则保守返回 true
         */
        static bool isCaseSensitiveFileSystem();

        /**
         * \brief 按平台惯例解析基目录下的可执行文件完整路径
         * \param [in] baseDir : 基目录路径（UTF-8）
         * \param [in] appName : 应用名称（UTF-8）
         * \return 解析后的候选路径；静态 IDir 未创建时返回空串
         */
        static String getExecutablePath(const String &baseDir, const String &appName);

        /**
         * \brief 以 Dir::getAppPath() 为基目录解析可执行文件完整路径
         * \param [in] appName : 应用名称（UTF-8）
         * \return 解析后的候选路径
         */
        static String getAppExecutablePath(const String &appName);

        /**
         * \brief 按平台路径规范化规则与大小写敏感策略比较两条路径是否等价
         * \param [in] lhs : 路径一（UTF-8）
         * \param [in] rhs : 路径二（UTF-8）
         * \return 等价返回 true，否则返回 false（不据此判断符号链接的文件身份）
         */
        static bool pathsEqual(const String &lhs, const String &rhs);

        /**
         * \brief 将指定文件或目录安全移入系统回收站（不得回退为永久删除）
         * \param [in] path : 目标文件或目录路径（UTF-8）
         * \return path 为空返回 T3D_ERR_INVALID_PARAM；目标不存在返回 T3D_ERR_FILE_NOT_EXIST；平台未支持返回 T3D_ERR_NOT_SUPPORT；成功返回 T3D_OK
         */
        static TResult moveToTrash(const String &path);

        /**
         * \brief 记下公司名和应用名，供平台缓存路径读取
         * \param [in] company : 写入 sCompany
         * \param [in] app : 写入 sAppName
         * \remarks 本函数只赋值。Windows 的 getCachePath 在首次拼路径时会读这两个字符串。
         *          sCachePath 已经非空时，再改这里不会更新已缓存的路径
         */
        static void setCachePathInfo(const String &company, const String &app)
        {
            sCompany = company;
            sAppName = app;
        }

        /// 返回 setCachePathInfo 写入的公司名。尚未设置时为空串
        static const String &getCompany() { return sCompany; }

        /// 返回 setCachePathInfo 写入的应用名。尚未设置时为空串
        static const String &getAppName() { return sAppName; }

        /**
         * \brief 释放懒创建的静态平台目录 sDir
         * \remarks 不清除 sCachePath、sAppPath、sWritablePath、sLibPath 和 NATIVE_SEPARATOR
         */
        static void exit();
        
    protected:
        /// 构造时创建的平台目录实现，析构时释放。工厂失败时为 nullptr
        IDir    *mDir {nullptr};

        /// setCachePathInfo 写入的公司名
        static String  sCompany;
        /// setCachePathInfo 写入的应用名
        static String  sAppName;
        /// getCachePath 的缓存。非空后不再向平台查询
        static String  sCachePath;
        /// getAppPath 的缓存。非空后不再向平台查询
        static String  sAppPath;
        /// getWritablePath 的缓存。非空后不再向平台查询
        static String  sWritablePath;
        /// getLibraryPath 的缓存。非空后不再向平台查询
        static String  sLibPath;

        /// 静态接口懒创建的平台目录。exit 释放。工厂失败时保持 nullptr
        static IDir *sDir;
        /// getNativeSeparator 的缓存。0 表示尚未取得
        static char NATIVE_SEPARATOR;
    };
}


#endif  /*__T3D_DIR_H__*/
