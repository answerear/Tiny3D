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


#ifndef __T3D_PLUGIN_H__
#define __T3D_PLUGIN_H__


#include "T3DPrerequisites.h"


namespace Tiny3D
{
    /**
     * \brief 插件接口。Agent::installPlugin 先按 getName 入表，再 install，然后 startup
     * \remarks uninstallPlugin 先 shutdown，成功后再 uninstall，两次都成功才从插件表 erase。四个函数的具体动作由派生类实现
     */
    class T3D_ENGINE_API Plugin : public Object
    {
    public:
        /**
         * \brief 返回插件名称
         * \return 名称常量引用。Agent 用它做 mPlugins 的键
         */
        virtual const String &getName() const = 0;

        /**
         * \brief 安装插件
         * \return 由派生类定义。Agent 在失败时从插件表 erase 并返回该值
         */
        virtual TResult install() = 0;

        /**
         * \brief 启动插件
         * \return 由派生类定义。Agent 在 install 返回 T3D_OK 之后调用；失败时从插件表 erase，不再调用 uninstall
         */
        virtual TResult startup() = 0;

        /**
         * \brief 关闭插件
         * \return 由派生类定义。Agent::uninstallPlugin 第一个调用它，失败则不调用 uninstall，也不从插件表 erase
         */
        virtual TResult shutdown() = 0;

        /**
         * \brief 卸载插件
         * \return 由派生类定义。Agent 只在 shutdown 返回 T3D_OK 之后调用；失败则不从插件表 erase
         */
        virtual TResult uninstall() = 0;
    };
}


#endif  /*__T3D_PLUGIN_H__*/
