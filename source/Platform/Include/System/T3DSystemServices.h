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

#ifndef __T3D_SYSTEM_SERVICES_H__
#define __T3D_SYSTEM_SERVICES_H__

#include "T3DSingleton.h"
#include "T3DPlatformPrerequisites.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class ISystemServices;

    /**
     * \brief 平台无关的系统外部打开与文件管理器定位服务单例
     */
    class T3D_PLATFORM_API SystemServices : public Allocator, public Singleton<SystemServices>
    {
    public:
        /**
         * \brief 构造并向平台工厂请求 ISystemServices 适配器实例
         */
        SystemServices();

        /**
         * \brief 析构并释放平台适配器实例
         */
        virtual ~SystemServices();

        /**
         * \brief 当前平台是否已提供系统服务适配器
         * \return mImpl 非空返回 true，否则返回 false
         */
        bool isSupported() const { return mImpl != nullptr; }

        /**
         * \brief 使用系统默认浏览器打开 HTTP / HTTPS 链接
         * \param [in] url : UTF-8 编码的 URL，仅允许 http:// 或 https:// 前缀
         * \return 成功返回 T3D_OK；不支持返回 T3D_ERR_NOT_SUPPORT；非法参数返回 T3D_ERR_INVALID_PARAM
         */
        TResult openUrl(const String &url);

        /**
         * \brief 使用系统默认关联应用打开本地文件或目录
         * \param [in] path : UTF-8 编码的本地路径
         * \return 成功返回 T3D_OK；不支持返回 T3D_ERR_NOT_SUPPORT；空路径返回 T3D_ERR_INVALID_PARAM；目标不存在返回 T3D_ERR_FILE_NOT_EXIST
         */
        TResult openFile(const String &path);

        /**
         * \brief 在系统文件管理器中打开目标所在目录并高亮选中
         * \param [in] path : UTF-8 编码的本地路径
         * \return 成功返回 T3D_OK；不支持返回 T3D_ERR_NOT_SUPPORT；空路径返回 T3D_ERR_INVALID_PARAM；目标不存在返回 T3D_ERR_FILE_NOT_EXIST
         */
        TResult revealInFileManager(const String &path);

    protected:
        ISystemServices *mImpl {nullptr};
    };

    #define T3D_SYSTEM_SERVICES     (Tiny3D::SystemServices::getInstance())

    T3D_EXTERN_SINGLETON(SystemServices)
}


#endif  /*__T3D_SYSTEM_SERVICES_H__*/
