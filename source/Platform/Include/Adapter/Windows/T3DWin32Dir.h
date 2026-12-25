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

#ifndef __T3D_WIN32_DIR_H__
#define __T3D_WIN32_DIR_H__


#include "Adapter/T3DDirInterface.h"
#include "T3DNoncopyable.h"
#include "Memory/T3DMemory.h"
#include <windows.h>
#include <filesystem>


// #define STD_FILESYSTEM

namespace Tiny3D
{
#if defined (STD_FILESYSTEM)
    /**
     * \brief 基于 std::filesystem 的 Windows 目录枚举与文件系统操作实现
     */
    class Win32Dir : public IDir, public Noncopyable
    {
    public:
        /// 默认构造
        Win32Dir();
        /// 默认析构
        virtual ~Win32Dir();

    protected:
        /**
         * \brief 开始枚举指定目录下的文件（通过 std::filesystem::directory_iterator）
         * \param [in] strPath : 目标目录路径
         * \return strPath 为空返回 false；目录不为空返回 true，否则返回 false
         */
        virtual bool findFile(const String &strPath) override;

        /**
         * \brief 推进目录迭代器并读取下一条目录项
         * \return 推进后仍未到达目录末尾返回 true，否则返回 false
         */
        virtual bool findNextFile() override;

        /**
         * \brief 结束目录枚举，重置内部迭代器与当前目录项
         */
        virtual void close() override;

        /**
         * \brief 获取当前枚举根目录路径
         * \return 迭代器有效时返回 mRoot，否则返回空串 ""
         */
        virtual String getRoot() const override;

        /**
         * \brief 获取当前枚举到的完整文件名（UTF-8）
         * \return 存在有效目录项时返回文件名，否则返回空串 ""
         */
        virtual String getFileName() const override;

        /**
         * \brief 获取当前枚举到的文件完整路径（UTF-8）
         * \return 存在有效目录项时返回完整路径，否则返回空串 ""
         */
        virtual String getFilePath() const override;

        /**
         * \brief 获取当前枚举到的文件名（不含扩展名，UTF-8）
         * \return 存在有效目录项时返回主文件名，否则返回空串 ""
         */
        virtual String getFileTitle() const override;

        /**
         * \brief 获取当前枚举到的文件大小（字节，截断为 uint32_t）
         * \return 存在有效目录项时返回文件大小，否则返回 0
         */
        virtual uint32_t getLength() const override;

        /**
         * \brief 判断当前枚举到的条目是否为点目录（"." 或 ".."）
         * \return 为目录且文件名是 "." 或 ".." 时返回 true，否则返回 false
         */
        virtual bool isDots() const override;

        /**
         * \brief 判断当前枚举到的条目是否为文件夹
         * \return 存在有效目录项且为目录时返回 true，否则返回 false
         */
        virtual bool isDirectory() const override;

        /**
         * \brief 获取当前枚举条目的创建时间戳（调用 _stat 获取 st_ctime）
         * \return 成功返回自 1970-01-01 起的秒数；无有效条目或查询失败返回 0
         */
        virtual long_t getCreationTime() const override;

        /**
         * \brief 获取当前枚举条目的最后访问时间戳（调用 _stat 获取 st_atime）
         * \return 成功返回自 1970-01-01 起的秒数；无有效条目或查询失败返回 0
         */
        virtual long_t getLastAccessTime() const override;

        /**
         * \brief 获取当前枚举条目的最后修改时间戳（调用 _stat 获取 st_mtime）
         * \return 成功返回自 1970-01-01 起的秒数；无有效条目或查询失败返回 0
         */
        virtual long_t getLastWriteTime() const override;

        /**
         * \brief 创建单级目录
         * \param [in] strDir : 目录路径
         * \return 路径非空且 mkdir 返回 0 时返回 true，否则返回 false
         */
        virtual bool makeDir(const String &strDir) override;

        /**
         * \brief 删除单级空目录
         * \param [in] strDir : 目录路径
         * \return 路径非空且 rmdir 返回 0 时返回 true，否则返回 false
         */
        virtual bool removeDir(const String &strDir) override;

        /**
         * \brief 删除指定文件
         * \param [in] strFileName : 待删除文件路径
         * \return 路径非空且 ::remove 返回 0 时返回 true，否则返回 false
         */
        virtual bool remove(const String &strFileName) override;

        /**
         * \brief 通过 MoveFileExW 重命名或移动文件
         * \param [in] srcPath : 源文件路径（UTF-8）
         * \param [in] dstPath : 目标文件路径（UTF-8）
         * \param [in] overwriteExisting : 目标已存在时是否允许覆盖（true 时传入 MOVEFILE_REPLACE_EXISTING）
         * \return 任意路径为空或不允许覆盖且目标已存在时返回 false；MoveFileExW 成功返回 true，否则返回 false
         */
        virtual bool rename(const String &srcPath, const String &dstPath, bool overwriteExisting = true) override;

        /**
         * \brief 判断指定路径对应的文件或目录是否存在（调用 ::access）
         * \param [in] strPath : 目标路径
         * \return 存在返回 true，否则返回 false
         */
        virtual bool exists(const String &strPath) const override;

        /**
         * \brief 获取应用程序缓存路径（getAppPath() + "\\Caches"）
         * \return 缓存目录路径字符串
         */
        virtual String getCachePath() const override;

        /**
         * \brief 获取当前可执行文件所在目录（通过 GetModuleFileName 剥离文件名）
         * \return 应用程序目录路径（末尾不含分隔符）
         */
        virtual String getAppPath() const override;

        /**
         * \brief 获取进程当前工作目录（调用 _getcwd）
         * \return 当前工作路径字符串
         */
        virtual String getCurrentPath() const override;

        /**
         * \brief 获取应用程序可写数据路径（getAppPath() + "\\Save"）
         * \return 可写目录路径字符串
         */
        virtual String getWritablePath() const override;

        /**
         * \brief 获取动态库路径（Windows 下直接返回 getAppPath()）
         * \return 与 getAppPath() 相同的路径字符串
         */
        virtual String getLibraryPath() const override;

        /// 返回 Windows 路径分隔符 '\\'
        virtual char getNativeSeparator() const override;

        virtual bool isCaseSensitiveFileSystem() const override;
        virtual String resolveExecutablePath(const String &baseDir, const String &appName) const override;
        virtual TResult moveToTrash(const String &path) override;

        /**
         * \brief 从文件路径中提取根目录前缀
         * \remarks 该函数在 T3DWin32Dir.cpp 的 STD_FILESYSTEM 分支中暂无定义
         */
        bool extractRoot(const String &strFilePath, String &strRoot);

        // bool extractFileName(const String &strFilePath, 
        //     String &strName, String &strTitle) const;

    protected:
        /// 当前目录枚举迭代器
        std::filesystem::directory_iterator mDirItr;
        /// 当前枚举到的目录项
        std::filesystem::directory_entry mEntry;
        /// 枚举根目录路径
        String mRoot;
    };
#else
    /**
     * \brief 基于 Win32 FindFirstFile / FindNextFile API 的目录枚举与文件系统操作实现
     */
    class Win32Dir : public IDir, public Noncopyable
    {
    public:
        /**
         * \brief 构造对象并初始化查找句柄为 INVALID_HANDLE_VALUE
         */
        Win32Dir();

        /**
         * \brief 析构对象并断言查找句柄 m_hFindFile 已关闭
         * \note 析构本身不调用 close()，使用方需在析构前显式调用 close()
         */
        virtual ~Win32Dir();

    protected:
        /**
         * \brief 使用 FindFirstFile 开始枚举匹配路径通配符的目录项
         * \param [in] strPath : 搜索路径或通配符模式（UTF-8）
         * \return strPath 为空返回 false；FindFirstFile 返回有效句柄时提取根目录并重置名称提取标志后返回 true，否则返回 false
         */
        bool findFile(const String &strPath) override;

        /**
         * \brief 使用 FindNextFile 继续枚举下一个目录项
         * \return m_hFindFile 非空且 FindNextFile 返回 TRUE 时重置名称提取标志并返回 true，否则返回 false
         */
        bool findNextFile() override;

        /**
         * \brief 关闭查找句柄（FindClose）并重置 m_hFindFile、查找数据结构及名称提取标志
         */
        void close() override;

        /**
         * \brief 获取当前枚举根目录路径
         * \return 查找句柄无效（INVALID_HANDLE_VALUE）时返回空串 ""，否则返回 m_strRoot
         */
        String getRoot() const override;

        /**
         * \brief 获取当前枚举到的完整文件名（UTF-8，首次访问时懒解析并缓存到 m_strName）
         * \return 查找句柄无效返回空串 ""，否则返回 m_strName
         */
        String getFileName() const override;

        /**
         * \brief 获取当前枚举到的文件完整路径（m_strRoot 与文件名拼接，UTF-8）
         * \return 查找句柄无效返回空串 ""，否则返回完整路径并顺带完成文件名懒解析
         */
        String getFilePath() const override;

        /**
         * \brief 获取当前枚举到的文件名（不含扩展名，UTF-8，首次访问时懒解析并缓存到 m_strTitle）
         * \return 查找句柄无效返回空串 ""，否则返回 m_strTitle
         */
        String getFileTitle() const override;

        /**
         * \brief 获取当前枚举到的文件大小低 32 位字节数
         * \return 查找句柄无效返回 0，否则返回 m_FindFileData.nFileSizeLow
         */
        uint32_t getLength() const override;

        /**
         * \brief 判断当前枚举到的条目是否为点目录（"." 或 ".."）
         * \return 查找句柄无效返回 false；具备 FILE_ATTRIBUTE_DIRECTORY 属性且文件名为 "." 或 ".." 时返回 true，否则返回 false
         */
        bool isDots() const override;

        /**
         * \brief 判断当前枚举到的条目是否为文件夹
         * \return 查找句柄有效且具备 FILE_ATTRIBUTE_DIRECTORY 属性时返回 true，否则返回 false
         */
        bool isDirectory() const override;

        /**
         * \brief 获取当前枚举条目的创建时间戳（调用 _stat64 获取 st_ctime）
         * \return 查找句柄无效或 _stat64 失败返回 0，成功返回自 1970-01-01 起的秒数
         */
        long_t getCreationTime() const override;

        /**
         * \brief 获取当前枚举条目的最后访问时间戳（调用 _stat64 获取 st_atime）
         * \return 查找句柄无效或 _stat64 失败返回 0，成功返回自 1970-01-01 起的秒数
         */
        long_t getLastAccessTime() const override;

        /**
         * \brief 获取当前枚举条目的最后修改时间戳（调用 _stat64 获取 st_mtime）
         * \return 查找句柄无效或 _stat64 失败返回 0，成功返回自 1970-01-01 起的秒数
         */
        long_t getLastWriteTime() const override;

        /**
         * \brief 获取指定路径文件的创建时间戳（调用 _stat64 获取 st_ctime）
         * \param [in] filename : 文件路径（UTF-8）
         * \return _stat64 成功返回自 1970-01-01 起的秒数，失败返回 0
         */
        long_t getCreationTime(const String &filename) const override;

        /**
         * \brief 获取指定路径文件的最后访问时间戳（调用 _stat64 获取 st_atime）
         * \param [in] filename : 文件路径（UTF-8）
         * \return _stat64 成功返回自 1970-01-01 起的秒数，失败返回 0
         */
        long_t getLastAccessTime(const String &filename) const override;

        /**
         * \brief 获取指定路径文件的最后修改时间戳（调用 _stat64 获取 st_mtime）
         * \param [in] filename : 文件路径（UTF-8）
         * \return _stat64 成功返回自 1970-01-01 起的秒数，失败返回 0
         */
        long_t getLastWriteTime(const String &filename) const override;
        
        /**
         * \brief 创建单级文件夹（转 ANSI 后调用 mkdir）
         * \param [in] strDir : 文件夹路径（UTF-8）
         * \return 路径非空且 mkdir 返回 0 时返回 true，否则返回 false
         * \note 不能创建多级不存在的父目录
         */
        bool makeDir(const String &strDir) override;

        /**
         * \brief 删除单级空文件夹（转 ANSI 后调用 rmdir）
         * \param [in] strDir : 文件夹路径（UTF-8）
         * \return 路径非空且 rmdir 返回 0 时返回 true，否则返回 false
         */
        bool removeDir(const String &strDir) override;

        /**
         * \brief 删除指定文件（转 ANSI 后调用 ::remove）
         * \param [in] strFileName : 文件路径（UTF-8）
         * \return 路径非空且 ::remove 返回 0 时返回 true，否则返回 false
         */
        bool remove(const String &strFileName) override;

        /**
         * \brief 通过 MoveFileExW 重命名或移动文件
         * \param [in] srcPath : 源文件路径（UTF-8）
         * \param [in] dstPath : 目标文件路径（UTF-8）
         * \param [in] overwriteExisting : 若目标已存在是否覆盖（true 时传入 MOVEFILE_REPLACE_EXISTING）
         * \return 任意路径为空、或不允许覆盖且目标已存在时返回 false；MoveFileExW 成功返回 true，否则返回 false
         */
        bool rename(const String &srcPath, const String &dstPath, bool overwriteExisting = true) override;

        /**
         * \brief 判断路径对应的文件或目录是否存在（转 ANSI 后调用 ::access）
         * \param [in] strPath : 完整路径（UTF-8）
         * \return 存在返回 true，否则返回 false
         */
        bool exists(const String &strPath) const override;

        /**
         * \brief 判断指定路径是否为文件夹（转 ANSI 后调用 GetFileAttributes）
         * \param [in] path : 完整路径（UTF-8）
         * \return 属性有效且包含 FILE_ATTRIBUTE_DIRECTORY 时返回 true，路径无效或非目录返回 false
         */
        bool isDirectory(const String &path) const override;

        /**
         * \brief 获取应用程序本地缓存目录路径（UTF-8）
         * \return 首次调用时基于 CSIDL_LOCAL_APPDATA 拼接公司名（Dir::getCompany）与应用名（Dir::getAppName）并自动创建缺失子目录，结果缓存在 m_strCachePath 中返回；SHGetFolderPath 失败时返回空串
         */
        String getCachePath() const override;

        /**
         * \brief 获取当前可执行文件所在目录（通过 GetModuleFileName 剥离文件名并转为 UTF-8）
         * \return 应用程序目录路径（末尾不含分隔符）
         */
        String getAppPath() const override;

        /**
         * \brief 获取进程当前工作目录（调用 _getcwd 并转为 UTF-8）
         * \return 当前工作目录路径
         */
        String getCurrentPath() const override;

        /**
         * \brief 获取应用程序可写数据路径（getAppPath() + "\\Save"，UTF-8）
         * \return 可写目录路径
         */
        String getWritablePath() const override;

        /**
         * \brief 获取动态库目录路径（Windows 下直接返回 getAppPath()）
         * \return 与 getAppPath() 相同的路径
         */
        String getLibraryPath() const override;

        /// 返回 Windows 原生路径分隔符 '\\'
        char getNativeSeparator() const override;

        /**
         * \brief 将逻辑资源路径拼接为物理路径（getAppPath() + getNativeSeparator() + logicalPath）
         * \param [in] logicalPath : 相对资源根的逻辑路径
         * \return 拼接后的物理路径
         */
        String getResourcePath(const String &logicalPath) const override;

        /**
         * \brief 以只读模式打开指定路径的文件流
         * \param [in] path : 文件物理路径
         * \return 成功返回堆分配的 FileDataStream 指针（所有权归调用方）；内存分配失败或打开失败时释放对象并返回 nullptr
         */
        DataStream *openAsset(const String &path) const override;

        bool isCaseSensitiveFileSystem() const override;
        String resolveExecutablePath(const String &baseDir, const String &appName) const override;
        TResult moveToTrash(const String &path) override;

        /**
         * \brief 从路径中截取最后一个 '/' 或 '\\'（含分隔符本身）之前的前缀作为根目录
         * \param [in] strFilePath : 输入文件或通配符路径
         * \param [out] strRoot : 找到分隔符时输出根目录前缀（含末尾分隔符），未找到时保持不变
         * \return 找到分隔符并成功截取返回 true，否则返回 false
         */
        bool extractRoot(const String &strFilePath, String &strRoot);

        /**
         * \brief 从文件名中拆分带扩展名文件名与不含扩展名标题，并置位 m_bExtractName
         * \param [in] strFilePath : 待拆分的文件名字符串
         * \param [out] strName : 输出完整文件名（赋值为 strFilePath）
         * \param [out] strTitle : 输出最后一个 '.' 之前的主文件名（'.' 位于索引 0 时为空串）
         * \return 当前实现中固定返回 false
         */
        bool extractFileName(const String &strFilePath, 
            String &strName, String &strTitle) const;

    protected:
        /// Win32 目录枚举句柄
        HANDLE              m_hFindFile;
        /// 当前枚举条目的 Win32 查找结果数据
        WIN32_FIND_DATA     m_FindFileData;

        /// 标记当前条目是否已完成文件名与主名拆分缓存
        mutable bool        m_bExtractName;

        /// 枚举根目录前缀缓存
        mutable String     m_strRoot;
        /// 路径缓存
        mutable String     m_strPath;
        /// 当前条目完整文件名缓存（UTF-8）
        mutable String     m_strName;
        /// 当前条目无扩展名主文件名缓存（UTF-8）
        mutable String     m_strTitle;
        /// 应用程序缓存目录路径缓存（UTF-8）
        mutable String     m_strCachePath;
    };
#endif
}


#endif  /*__T3D_WIN32_DIR_H__*/
