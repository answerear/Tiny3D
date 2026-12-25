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

#ifndef __T3D_DIR_INTERFACE_H__
#define __T3D_DIR_INTERFACE_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "T3DMacro.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class DataStream;

    /**
     * \brief 目录枚举、单级目录操作以及平台路径与只读资源的接口
     */
    class IDir : public Allocator
    {
        T3D_DECLARE_INTERFACE(IDir);

    public:
        /**
         * \brief 按路径模式开始枚举，并定位到第一项
         * \param [in] strPath : 目录与匹配模式。空串时返回 false
         * \return 成功定位到一项返回 true；路径为空或无法开始枚举返回 false
         */
        virtual bool findFile(const String &strPath) = 0;

        /**
         * \brief 推进到下一项
         * \return 仍有当前项返回 true；没有进行中的枚举或已到末尾返回 false
         */
        virtual bool findNextFile() = 0;

        /**
         * \brief 结束当前枚举。没有进行中的枚举时不做事
         */
        virtual void close() = 0;

        /**
         * \brief 当前枚举的目录
         * \return 未在枚举时返回空串
         */
        virtual String getRoot() const = 0;

        /**
         * \brief 当前项的文件名（含扩展名）
         * \return 没有当前项时返回空串
         */
        virtual String getFileName() const = 0;

        /**
         * \brief 当前项的完整路径
         * \return 没有当前项时返回空串
         */
        virtual String getFilePath() const = 0;

        /**
         * \brief 当前项去掉扩展名后的文件名
         * \return 没有当前项时返回空串
         */
        virtual String getFileTitle() const = 0;

        /**
         * \brief 当前项的大小（字节）
         * \return 没有当前项或无法取得大小时返回 0
         */
        virtual uint32_t getLength() const = 0;

        /**
         * \brief 当前项是否为 "." 或 ".."
         * \return 是这两种目录项时返回 true；没有当前项时返回 false
         */
        virtual bool isDots() const = 0;

        /**
         * \brief 当前项是否为目录
         * \return 是目录返回 true；不是目录或没有当前项返回 false
         */
        virtual bool isDirectory() const = 0;

        /**
         * \brief 当前枚举项的时间戳（自 1970-01-01 起的秒数）。Windows 取 _stat64 的 st_ctime；Linux 与 Android 取 stat 的 st_ctime
         * \return 无法取得时返回 0
         */
        virtual long_t getCreationTime() const = 0;

        /**
         * \brief 当前枚举项的最后访问时间戳（自 1970-01-01 起的秒数）
         * \return 无法取得时返回 0
         */
        virtual long_t getLastAccessTime() const = 0;

        /**
         * \brief 当前枚举项的最后修改时间戳（自 1970-01-01 起的秒数）
         * \return 无法取得时返回 0
         */
        virtual long_t getLastWriteTime() const = 0;

        /**
         * \brief 查询指定路径的时间戳（自 1970-01-01 起的秒数），不依赖当前枚举。Windows 取 _stat64 的 st_ctime；Unix 取 stat 的 st_ctime
         * \param [in] filename : 文件或目录路径
         * \return 无法取得时返回 0
         */
        virtual long_t getCreationTime(const String &filename) const = 0;

        /**
         * \brief 查询指定路径的最后访问时间戳（自 1970-01-01 起的秒数），不依赖当前枚举
         * \param [in] filename : 文件或目录路径
         * \return 无法取得时返回 0
         */
        virtual long_t getLastAccessTime(const String &filename) const = 0;

        /**
         * \brief 查询指定路径的最后修改时间戳（自 1970-01-01 起的秒数），不依赖当前枚举
         * \param [in] filename : 文件或目录路径
         * \return 无法取得时返回 0
         */
        virtual long_t getLastWriteTime(const String &filename) const = 0;

        /**
         * \brief 创建单级目录
         * \param [in] strDir : 目录路径。空串返回 false
         * \return 创建成功返回 true，路径为空或创建失败返回 false
         * \note 只创建路径本身这一级，不会逐级创建父目录
         */
        virtual bool makeDir(const String &strDir) = 0;

        /**
         * \brief 删除单级目录
         * \param [in] strDir : 目录路径。空串返回 false
         * \return 删除成功返回 true，路径为空或删除失败返回 false
         * \note 对应 rmdir，非空目录会失败，也不会递归删除子目录
         */
        virtual bool removeDir(const String &strDir) = 0;

        /**
         * \brief 删除文件
         * \param [in] strFileName : 文件路径。空串返回 false
         * \return 删除成功返回 true，路径为空或删除失败返回 false
         */
        virtual bool remove(const String &strFileName) = 0;

        /**
         * \brief 将 srcPath 重命名或移动到 dstPath
         * \param [in] srcPath : 源路径。空串返回 false
         * \param [in] dstPath : 目标路径。空串返回 false
         * \param [in] overwriteExisting : 目标已存在时是否仍执行。默认 true；为 false 且目标已存在时返回 false
         * \return 成功返回 true，路径为空、不允许覆盖或系统调用失败返回 false
         */
        virtual bool rename(const String &srcPath, const String &dstPath, bool overwriteExisting = true) = 0;

        /**
         * \brief 路径是否存在（文件或目录）
         * \param [in] strPath : 完整路径
         * \return 存在返回 true，否则返回 false
         */
        virtual bool exists(const String &strPath) const = 0;

        /**
         * \brief 给定路径是否为目录
         * \param [in] path : 完整路径
         * \return 是目录返回 true；路径无效或不是目录返回 false
         */
        virtual bool isDirectory(const String &path) const = 0;

        /**
         * \brief 平台约定的缓存目录
         * \return 缓存目录路径。查询失败时可能为空串
         */
        virtual String getCachePath() const = 0;

        /**
         * \brief 平台约定的应用程序路径
         * \return 应用程序路径。查询失败时可能为空串
         */
        virtual String getAppPath() const = 0;

        /**
         * \brief 进程当前工作目录
         * \return 当前工作目录。查询失败时可能为空串
         */
        virtual String getCurrentPath() const = 0;

        /**
         * \brief 动态库所在目录
         * \return 动态库目录
         * \remarks Windows、Linux、macOS 与 iOS 的实现返回 getAppPath()；Android 返回应用的 lib 目录
         */
        virtual String getLibraryPath() const = 0;

        /**
         * \brief 平台约定的可写目录
         * \return 可写目录路径
         */
        virtual String getWritablePath() const = 0;

        /**
         * \brief 本平台路径分隔符
         * \return Windows 返回 '\\'，Unix 系返回 '/'
         */
        virtual char getNativeSeparator() const = 0;

        /**
         * \brief 把逻辑资源路径解析成平台上的物理路径
         * \param [in] logicalPath : 逻辑资源路径
         * \return Windows 与 Unix 基类返回 getAppPath()、原生分隔符与 logicalPath 的拼接；
         *         Android 返回去掉前导 "./"、"/" 并把 '\\' 换成 '/' 之后的相对路径
         */
        virtual String getResourcePath(const String &logicalPath) const = 0;

        /**
         * \brief 按物理路径打开只读资源流
         * \param [in] path : 传给打开操作的路径
         * \return 成功返回堆上分配的 DataStream，调用方负责释放；分配或打开失败返回 nullptr
         * \remarks Windows 与 Unix 打开 FileDataStream；Android 从 assets 拷贝到 MemoryDataStream
         */
        virtual DataStream *openAsset(const String &path) const = 0;

        /**
         * \brief 当前平台默认文件系统是否大小写敏感
         * \return Windows 与 macOS（APFS 默认）返回 false；Linux 返回 true
         */
        virtual bool isCaseSensitiveFileSystem() const = 0;

        /**
         * \brief 按平台惯例解析基目录下的可执行文件完整路径
         * \param [in] baseDir : 基目录路径（UTF-8）
         * \param [in] appName : 应用名称（UTF-8）
         * \return 解析后的候选可执行文件完整路径
         */
        virtual String resolveExecutablePath(const String &baseDir, const String &appName) const = 0;

        /**
         * \brief 将指定文件或目录移入系统回收站（而非直接永久删除）
         * \param [in] path : 目标文件或目录路径（UTF-8）
         * \return 成功返回 T3D_OK；不支持的环境返回 T3D_ERR_NOT_SUPPORT；失败返回错误码
         */
        virtual TResult moveToTrash(const String &path) = 0;
    };
}


#endif  /*__T3D_DIR_INTERFACE_H__*/
