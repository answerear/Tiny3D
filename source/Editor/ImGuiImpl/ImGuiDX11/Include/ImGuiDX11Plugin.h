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


#pragma once


#include "ImGuiDX11Prerequisites.h"


namespace Tiny3D
{
    namespace Editor
    {
        /**
         * \brief Direct3D 11 的 ImGui 插件：install 创建 ImGuiImplDX11 并注册到 ImGuiApp，uninstall 清空并释放
         */
        class ImGuiDX11Plugin : public Plugin
        {
        public:
            /**
             * \brief 返回插件名称
             * \return mName 的常量引用，初始值为 "ImGuiDX11"
             */
            const String &getName() const override;

            /**
             * \brief 创建 ImGuiImplDX11，并调用 ImGuiApp 单例的 setEditorRenderer 将其注册为编辑器渲染器
             * \return 始终返回 T3D_OK
             * \note 创建后不调用 ImGuiImplDX11::init。ImGuiApp::getInstancePtr() 为空时会直接解引用
             */
            TResult install() override;

            /**
             * \brief 无额外操作
             * \return 始终返回 T3D_OK
             */
            TResult startup() override;

            /**
             * \brief 无额外操作
             * \return 始终返回 T3D_OK
             */
            TResult shutdown() override;

            /**
             * \brief 调用 ImGuiApp 单例的 setEditorRenderer(nullptr)，再 T3D_SAFE_DELETE 释放 mImGuiImpl
             * \return 始终返回 T3D_OK
             * \note 释放非空 mImGuiImpl 时会析构 ImGuiImplDX11，从而关闭 ImGui 后端；指针已为空则跳过删除。不检查 ImGuiApp 单例是否为空
             */
            TResult uninstall() override;

        protected:
            /// 插件名称，初始化为 "ImGuiDX11"，由 getName 返回
            String mName = "ImGuiDX11";
            /// install 中 new 的 ImGuiImplDX11；uninstall 释放后为 nullptr
            ImGuiImpl  *mImGuiImpl {nullptr};
        };
    }
}


