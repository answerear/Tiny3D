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

#ifndef __T3D_OSX_DIR_H__
#define __T3D_OSX_DIR_H__

#include "Adapter/Unix/T3DUnixDir.h"

namespace Tiny3D
{
    /**
     * \brief macOS 目录实现；时间取自 stat，路径基于可执行文件目录
     */
    class OSXDir : public UnixDir
    {
    public:
        /// 默认构造，函数体为空
        OSXDir();

        /// 析构，函数体为空
        virtual ~OSXDir();

        /**
         * \brief 对当前目录项做 stat，返回 st_ctime
         * \return stat 成功返回 st_ctime；失败返回 0
         * \note 路径为 m_strRoot 与 m_pDirent->d_name 拼接。未判断 m_pDirent 是否为空
         */
		virtual long_t getCreationTime() const override;

        /**
         * \brief 对当前目录项做 stat，返回 st_atime
         * \return stat 成功返回 st_atime；失败返回 0
         * \note 路径为 m_strRoot 与 m_pDirent->d_name 拼接。未判断 m_pDirent 是否为空
         */
		virtual long_t getLastAccessTime() const override;

        /**
         * \brief 对当前目录项做 stat，返回 st_mtime
         * \return stat 成功返回 st_mtime；失败返回 0
         * \note 路径为 m_strRoot 与 m_pDirent->d_name 拼接。未判断 m_pDirent 是否为空
         */
		virtual long_t getLastWriteTime() const override;

        /**
         * \brief 返回可执行文件目录下的 Caches 子目录
         * \return getAppPath() 追加 "/Caches"。getAppPath 为空时结果为 "/Caches"
         */
		virtual String getCachePath() const override;

        /**
         * \brief 返回可执行文件所在目录
         * \return _NSGetExecutablePath 失败返回空串。成功则优先 realpath，失败时用原始缓冲区，再去掉最后一个 '/' 之后的文件名
         */
		virtual String getAppPath() const override;

        /**
         * \brief 返回可执行文件目录下的 Save 子目录
         * \return getAppPath() 追加 "/Save"。getAppPath 为空时结果为 "/Save"
         */
        virtual String getWritablePath() const override;

        /**
         * \brief 返回可执行文件所在目录
         * \return 与 getAppPath() 相同
         */
        virtual String getLibraryPath() const override;
    };
}


#endif  /*__T3D_UNIX_DIR_H__*/
