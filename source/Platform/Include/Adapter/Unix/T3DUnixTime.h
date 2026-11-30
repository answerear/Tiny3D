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

#ifndef __T3D_UNIX_TIME_H__
#define __T3D_UNIX_TIME_H__


#include "Adapter/T3DTimeInterface.h"


namespace Tiny3D
{
    /**
     * \brief 用 gettimeofday 提供自纪元起的秒和毫秒
     */
    class UnixTime : public ITime
    {
    public:
        /// 默认构造，函数体为空
        UnixTime();

        /// 析构，函数体为空
        virtual ~UnixTime();

        /**
         * \brief 返回自纪元起的秒数
         * \return gettimeofday 写入的 tv_sec。不检查 gettimeofday 的返回值
         */
        virtual int64_t currentSecsSinceEpoch() override;

        /**
         * \brief 返回自纪元起的毫秒数
         * \return tv_sec * 1000 + tv_usec / 1000。不检查 gettimeofday 的返回值
         */
        virtual int64_t currentMSecsSinceEpoch() override;
    };
}


#endif  /*__T3D_UNIX_TIME_H__*/