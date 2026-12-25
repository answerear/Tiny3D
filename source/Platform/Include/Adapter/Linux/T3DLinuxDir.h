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

#ifndef __T3D_LINUX_DIR_H__
#define __T3D_LINUX_DIR_H__

#include "Adapter/Unix/T3DUnixDir.h"

namespace Tiny3D
{
    /**
     * \brief Linux 目录实现。在 UnixDir 上提供当前枚举项的时间戳，以及基于 getcwd 的路径
     */
    class LinuxDir : public UnixDir
    {
    public:
        /// 默认构造，函数体为空
        LinuxDir();

        /// 析构，函数体为空
        virtual ~LinuxDir();

		/**
		 * \brief 对当前枚举项做 stat 并返回 st_ctime
		 * \return stat 成功时返回 st_ctime，失败返回 0
		 * \remarks 路径为 m_strRoot + m_pDirent->d_name。未判断 m_pDirent 是否为空
		 */
		virtual long_t getCreationTime() const override;

		/**
		 * \brief 对当前枚举项做 stat 并返回 st_atime
		 * \return stat 成功时返回 st_atime，失败返回 0
		 * \remarks 路径为 m_strRoot + m_pDirent->d_name。未判断 m_pDirent 是否为空
		 */
		virtual long_t getLastAccessTime() const override;

		/**
		 * \brief 对当前枚举项做 stat 并返回 st_mtime
		 * \return stat 成功时返回 st_mtime，失败返回 0
		 * \remarks 路径为 m_strRoot + m_pDirent->d_name。未判断 m_pDirent 是否为空
		 */
		virtual long_t getLastWriteTime() const override;

		/**
		 * \brief 返回应用路径下的 Caches 目录
		 * \return getAppPath() + "/Caches"
		 */
		virtual String getCachePath() const override;

		/**
		 * \brief 用 getcwd 取当前工作目录
		 * \return getcwd 成功时返回该路径；失败返回空串
		 */
		virtual String getAppPath() const override;

        /**
         * \brief 返回应用路径下的 Documents 目录
         * \return getAppPath() + "/Documents"
         */
        virtual String getWritablePath() const override;

        /**
         * \brief 返回与 getAppPath() 相同的路径
         * \return getAppPath() 的结果
         */
        virtual String getLibraryPath() const override;

        virtual bool isCaseSensitiveFileSystem() const override;
        virtual String resolveExecutablePath(const String &baseDir, const String &appName) const override;
        virtual TResult moveToTrash(const String &path) override;
    };
}


#endif  /*__T3D_LINUX_DIR_H__*/
