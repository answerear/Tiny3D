/***************************************************************************************************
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
 **************************************************************************************************/

#ifndef __T3D_ANDROID_CONSOLE_H__
#define __T3D_ANDROID_CONSOLE_H__


#include "Adapter/T3DConsoleInterface.h"
#include "T3DNoncopyable.h"
#include <android/log.h>

namespace Tiny3D
{
    /// 以 tag "Tiny3D"、ANDROID_LOG_DEBUG 调用 __android_log_print
    #define LOGD(...)   __android_log_print(ANDROID_LOG_DEBUG, "Tiny3D", __VA_ARGS__)
    /// 以 tag "Tiny3D"、ANDROID_LOG_INFO 调用 __android_log_print
    #define LOGI(...)   __android_log_print(ANDROID_LOG_INFO, "Tiny3D", __VA_ARGS__)
    /// 以 tag "Tiny3D"、ANDROID_LOG_WARNING 调用 __android_log_print
    #define LOGW(...)   __android_log_print(ANDROID_LOG_WARNING, "Tiny3D", __VA_ARGS__)
    /// 以 tag "Tiny3D"、ANDROID_LOG_ERROR 调用 __android_log_print
    #define LOGE(...)   __android_log_print(ANDROID_LOG_ERROR, "Tiny3D", __VA_ARGS__)

    /**
     * \brief 把文本打到 Android logcat，并同时 printf
     */
    class AndroidConsole : public IConsole, public Noncopyable
    {
    public:
        /**
         * \brief 构造控制台，函数体为空
         */
        AndroidConsole();

    protected:
        /**
         * \brief 用 LOGD 按 DEBUG 写入 logcat（tag "Tiny3D"），再 printf 同一文本
         * \param [in] pText : 输出文本，原样传给 LOGD 与 printf
         */
        virtual void print(const char *pText);
    };
}


#endif  /*__T3D_ANDROID_CONSOLE_H__*/
