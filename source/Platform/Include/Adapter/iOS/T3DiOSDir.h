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

#ifndef __T3D_IOS_DIR_H__
#define __T3D_IOS_DIR_H__

#include "Adapter/Unix/T3DUnixDir.h"

namespace Tiny3D
{
    /**
     * \brief iOS 目录实现；时间取自 stat，路径来自 bundle 与系统目录
     */
    class iOSDir : public UnixDir
    {
    public:
        /// 默认构造，函数体为空
        iOSDir();

        /// 析构，函数体为空
        virtual ~iOSDir();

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
         * \brief 返回用户域 Caches 目录
         * \return NSCachesDirectory 结果非空时返回第一项；否则返回空串
         */
		virtual String getCachePath() const override;

        /**
         * \brief 返回 main bundle 的 resourcePath
         * \return 由 resourcePath 的 UTF8String 构成。未判断 resourcePath 是否为 nil
         */
		virtual String getAppPath() const override;

        /**
         * \brief 返回 getAppPath()
         * \return 与 getAppPath() 相同
         */
        virtual String getLibraryPath() const override;

        /**
         * \brief 返回用户域 Documents 目录
         * \return NSDocumentDirectory 结果非空时返回第一项；否则返回空串
         */
        virtual String getWritablePath() const override;
    };
}


#endif  /*__T3D_IOS_DIR_H__*/
