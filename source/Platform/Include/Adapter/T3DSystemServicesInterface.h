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

#ifndef __T3D_SYSTEM_SERVICES_INTERFACE_H__
#define __T3D_SYSTEM_SERVICES_INTERFACE_H__

#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "T3DMacro.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 操作系统外部打开与文件管理器定位服务的平台适配器接口
     * \remarks 所有路径与 URL 均约定为 UTF-8 编码。
     *          移动端（Android / iOS）当前工厂返回 nullptr，由 SystemServices 返回 T3D_ERR_NOT_SUPPORT；
     *          后续移动端按需实现适配器时可支持 openUrl，其余桌面能力返回 T3D_ERR_NOT_SUPPORT。
     */
    class ISystemServices : public Allocator
    {
        T3D_DECLARE_INTERFACE(ISystemServices);

    public:
        /**
         * \brief 用系统默认浏览器打开 URL（Wrapper 层已校验仅允许 http:// 或 https://）
         * \param [in] url : 目标 URL（UTF-8）
         * \return 成功返回 T3D_OK，失败返回错误码
         */
        virtual TResult openUrl(const String &url) = 0;

        /**
         * \brief 用系统默认关联应用打开本地文件或目录
         * \param [in] path : 本地文件或目录路径（UTF-8）
         * \return 成功返回 T3D_OK，失败返回错误码
         */
        virtual TResult openFile(const String &path) = 0;

        /**
         * \brief 在系统文件管理器中打开所在目录并高亮选中该文件或目录
         * \param [in] path : 本地文件或目录路径（UTF-8）
         * \return 成功返回 T3D_OK，失败返回错误码
         */
        virtual TResult revealInFileManager(const String &path) = 0;
    };
}


#endif  /*__T3D_SYSTEM_SERVICES_INTERFACE_H__*/
