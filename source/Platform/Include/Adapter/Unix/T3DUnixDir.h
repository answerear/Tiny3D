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

#ifndef __T3D_UNIX_DIR_H__
#define __T3D_UNIX_DIR_H__

#include "Adapter/T3DDirInterface.h"
#include <dirent.h>

namespace Tiny3D
{
    /**
     * \brief POSIX 目录枚举与文件操作，枚举走 opendir/readdir，属性与增删走 stat、mkdir、rmdir、rename
     */
    class UnixDir : public IDir
    {
    public:
        /**
         * \brief 默认构造。未初始化 m_pDir、m_pDirent 与 m_bExtractName
         */
        UnixDir();

        /**
         * \brief 析构。函数体为空，不调用 close()
         */
        virtual ~UnixDir();

        /**
         * \brief 解析路径后 opendir，并转到第一项
         * \param [in] strPath : 搜索路径。空串直接失败
         * \return 路径为空或 opendir 失败时返回 false；否则返回 findNextFile() 的结果
         * \remarks 用 extractRoot 写 m_strRoot、用 extractExt 写 m_strExt。两者失败时不改写原内容
         */
        virtual bool findFile(const String &strPath) override;

        /**
         * \brief 读取下一个目录项；非目录且扩展名不匹配时继续往后读
         * \return m_pDir 为空或 readdir 结束后返回 false；当前项有效时返回 true
         * \remarks 仅当该项不是目录、扩展名不等于 m_strExt，且 m_strExt 不是空串也不是 "*" 时跳过。返回前把 m_bExtractName 置为 false
         */
        virtual bool findNextFile() override;

        /**
         * \brief 关闭当前 DIR
         * \remarks m_pDir 为空时直接返回。否则 closedir，并把 m_pDir、m_pDirent 置空，m_bExtractName 置为 false
         */
        virtual void close() override;

        /**
         * \brief 返回本次枚举的根目录
         * \return m_pDir 为空时返回空串，否则返回 m_strRoot
         */
        virtual String getRoot() const override;

        /**
         * \brief 返回当前目录项的名字
         * \return m_pDir 或 m_pDirent 为空时返回空串。否则尚未解析时用 d_name 调用 extractFileName，并返回 m_strName
         */
        virtual String getFileName() const override;

        /**
         * \brief 返回根目录与当前 d_name 拼出的路径
         * \return m_pDir 或 m_pDirent 为空时返回空串。否则返回 m_strRoot + d_name；尚未解析时会先 extractFileName
         */
        virtual String getFilePath() const override;

        /**
         * \brief 返回 extractFileName 写入的 m_strTitle
         * \return m_pDir 或 m_pDirent 为空时返回空串。否则尚未解析时 extractFileName，并返回 m_strTitle
         */
        virtual String getFileTitle() const override;

        /**
         * \brief 对当前目录项做 stat 并返回大小
         * \return stat 成功时返回 st_size 转为 uint32_t 的值，失败返回 0
         * \remarks 路径为 m_strRoot + d_name。未判断 m_pDirent 是否为空
         */
        virtual uint32_t getLength() const override;

        /**
         * \brief 判断当前项是否为 "." 或 ".."
         * \return m_pDir 或 m_pDirent 为空时返回 false；名字为二者之一时返回 true
         */
        virtual bool isDots() const override;

        /**
         * \brief 判断当前目录项是否为目录
         * \return m_pDir 或 m_pDirent 为空时返回 false。否则对 m_strRoot + d_name 做 stat，成功且 S_ISDIR 时返回 true
         */
        virtual bool isDirectory() const override;

        /**
         * \brief 创建单层目录
         * \param [in] strDir : 目录路径。空串返回 false
         * \return mkdir(strDir, S_IRWXU) 返回 0 时为 true，否则为 false
         */
        virtual bool makeDir(const String &strDir) override;

        /**
         * \brief 删除目录
         * \param [in] strDir : 目录路径。空串返回 false
         * \return rmdir 返回 0 时为 true，否则为 false
         */
        virtual bool removeDir(const String &strDir) override;

        /**
         * \brief 删除路径
         * \param [in] strFileName : 路径。空串返回 false
         * \return ::remove 返回 0 时为 true，否则为 false
         */
        virtual bool remove(const String &strFileName) override;

        /**
         * \brief 调用 rename 改名或移动
         * \param [in] srcPath : 源路径。空串返回 false
         * \param [in] dstPath : 目标路径。空串返回 false
         * \param [in] overwriteExisting : 为 false 且 exists(dstPath) 时直接返回 false，默认 true
         * \return ::rename 返回 0 时为 true，否则为 false
         */
        virtual bool rename(const String &srcPath, const String &dstPath, bool overwriteExisting = true) override;

        /**
         * \brief 用 stat 判断路径是否存在
         * \param [in] strPath : 待检查路径
         * \return stat 成功返回 true，否则返回 false
         */
        virtual bool exists(const String &strPath) const override;

        /**
         * \brief 读取路径的 st_ctime
         * \param [in] filename : 文件或目录路径
         * \return stat 成功时返回 st_ctime，失败返回 0
         */
        virtual long_t getCreationTime(const String &filename) const override;

        /**
         * \brief 读取路径的 st_atime
         * \param [in] filename : 文件或目录路径
         * \return stat 成功时返回 st_atime，失败返回 0
         */
        virtual long_t getLastAccessTime(const String &filename) const override;

        /**
         * \brief 读取路径的 st_mtime
         * \param [in] filename : 文件或目录路径
         * \return stat 成功时返回 st_mtime，失败返回 0
         */
        virtual long_t getLastWriteTime(const String &filename) const override;

        /**
         * \brief 判断给定路径是否为目录
         * \param [in] path : 路径
         * \return stat 成功且 S_ISDIR 时返回 true，否则返回 false
         */
        virtual bool isDirectory(const String &path) const override;

        /**
         * \brief 返回当前工作目录
         * \return getcwd(NULL, 0) 成功时返回该字符串并 free 缓冲区；失败返回空串
         */
        virtual String getCurrentPath() const override;

        /// 返回 '/'
        virtual char getNativeSeparator() const override;

        /**
         * \brief 把逻辑路径接到 getAppPath() 与 '/' 之后
         * \param [in] logicalPath : 拼在应用路径后面的相对路径
         * \return getAppPath() + '/' + logicalPath。getAppPath 由派生类实现
         */
        virtual String getResourcePath(const String &logicalPath) const override;

        /**
         * \brief 以只读方式打开文件流
         * \param [in] path : 传给 FileDataStream::open 的路径
         * \return 分配失败，或 open(path, FileDataStream::E_MODE_READ_ONLY) 失败时返回 nullptr。成功返回已打开的 FileDataStream，调用方负责释放
         */
        virtual DataStream *openAsset(const String &path) const override;

        /**
         * \brief 默认文件系统是否大小写敏感（Unix 基类默认返回 true）
         */
        virtual bool isCaseSensitiveFileSystem() const override;

        /**
         * \brief 默认按原生分隔符拼接裸可执行文件名
         */
        virtual String resolveExecutablePath(const String &baseDir, const String &appName) const override;

        /**
         * \brief 默认移入回收站实现（移动端等未支持环境返回 T3D_ERR_NOT_SUPPORT）
         */
        virtual TResult moveToTrash(const String &path) override;

    protected:
        /**
         * \brief 取路径中更靠后的 / 或 \，及其之前的内容（含分隔符）作为根目录
         * \param [in] strPath : 源路径
         * \param [out] strRoot : 找到分隔符时写入根目录；找不到时不修改
         * \return 找到分隔符返回 true，否则返回 false
         */
        bool extractRoot(const String &strPath, String &strRoot);

        /**
         * \brief 取最后一个 '.' 之后的子串作为扩展名（不含点）
         * \param [in] strName : 文件名或路径
         * \param [out] strExt : 找到 '.' 时写入扩展名；找不到时不修改
         * \return 找到 '.' 返回 true，否则返回 false
         */
        bool extractExt(const String &strName, String &strExt);

        /**
         * \brief 用路径填写文件名和标题，并标记已经解析
         * \param [in] strPath : 源路径，原样写入 strName
         * \param [out] strName : 接收 strPath
         * \param [out] strTitle : 最后一个 '.' 之前的子串；点在开头时为空。没有 '.' 时标题为整段路径
         * \return 始终返回 false
         * \remarks 无论结果如何都把 m_bExtractName 置为 true
         */
        bool extractFileName(const String &strPath, String &strName, 
            String &strTitle) const;
        
    protected:
        DIR     *m_pDir;
        dirent  *m_pDirent;
        
        mutable bool    m_bExtractName;
        
        std::string m_strExt;
        std::string m_strRoot;
        mutable std::string m_strName;
        mutable std::string m_strTitle;
    };
}


#endif  /*__T3D_UNIX_DIR_H__*/
