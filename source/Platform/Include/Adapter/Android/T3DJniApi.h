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

#ifndef __T3D_JNI_API_H__
#define __T3D_JNI_API_H__

#include <jni.h>

namespace Tiny3D
{
    /**
     * \brief FindClass / GetStaticMethodID 的输出
     */
    struct JNICallParam
    {
        /// 类的本地引用；查找失败时为 0
        jclass classID;
        /// 静态方法 ID；查找失败时为 0
        jmethodID methodID;
    };

    /**
     * \brief 查找类并取得其静态方法 ID，写入 param
     * \param [in] pEnv : JNI 环境；为 nullptr 时失败
     * \param [in,out] param : 入口先清零；成功时写入 classID 与 methodID
     * \param [in] className : JNI 斜杠类名，传给 FindClass
     * \param [in] methodName : 静态方法名
     * \param [in] methodParam : JNI 方法签名
     * \return 类与方法都找到返回 true，否则 false
     * \note FindClass 失败会清掉挂起异常，再用 Activity 的 ClassLoader 把斜杠名转成点号名 loadClass。
     *       GetStaticMethodID 失败同样清异常；此时 classID 可能已是本地引用，由调用方 DeleteLocalRef。
     */
    bool GetClassStaticMethodID(JNIEnv *pEnv, JNICallParam &param, const char *className, const char *methodName, const char *methodParam);

    /**
     * \brief 释放 param.classID 上的 JNI 本地引用
     * \param [in] pEnv : JNI 环境；为 nullptr 时不做任何事
     * \param [in] param : classID 非 0 时对其调用 DeleteLocalRef；函数不把 classID 置 0
     */
    void DeleteLocalRef(JNIEnv *pEnv, JNICallParam &param);
}


#endif  /*__T3D_JNI_API_H__*/
