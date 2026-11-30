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

#ifndef __T3D_ENVIRONMENT_H__
#define __T3D_ENVIRONMENT_H__


#include "T3DMacro.h"
#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"


namespace Tiny3D
{
    /**
     * \brief 读取进程环境变量
     * \remarks Windows 使用 GetEnvironmentVariableW，名字与值在 UTF-8 与 UTF-16 之间转换。
     *          非空名字转换得到的长度为 0 时，按空宽字符串查询。
     *          POSIX 使用 getenv，按字节拷贝，不做编码转换。不访问 Platform 单例。
     */
    class T3D_PLATFORM_API Environment
    {
    public:
        /**
         * \brief 读取环境变量的值
         * \param [in] name : 变量名。非空时 Windows 按 UTF-8 转为 UTF-16 再查询，空名字直接按空宽字符串查询；POSIX 原样交给 getenv
         * \return 变量不存在或值为空时返回空串。Windows 上 4 次取值都因缓冲区偏小而失败，或宽字符转 UTF-8 的长度为 0 时，结果同样是空串
         * \remarks 返回值不能区分「未设置」和「值为空」。需要区分时用 has()
         */
        static String get(const String &name);

        /**
         * \brief 判断环境变量是否已设置（值为空也算已设置）
         * \param [in] name : 变量名。非空时 Windows 按 UTF-8 转为 UTF-16 再查询，空名字直接按空宽字符串查询；POSIX 原样交给 getenv
         * \return 已设置返回 true，未设置返回 false
         * \remarks Windows：GetEnvironmentVariableW 返回非 0 时视为已设置；返回 0 时，错误码不是 ERROR_ENVVAR_NOT_FOUND 也视为已设置（含值为空）。POSIX 以 getenv 返回非空为准
         */
        static bool has(const String &name);
    };
}


#endif  /*__T3D_ENVIRONMENT_H__*/
