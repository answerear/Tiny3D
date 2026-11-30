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


#include "ImGuiTiny3DPrerequisites.h"


namespace Tiny3D
{
    namespace Editor
    {
        /**
         * \brief ImGui 的 RHI 插件：install 创建 ImGuiImplTiny3D 并注册到 ImGuiApp，uninstall 清空并释放
         */
        class ImGuiTiny3DPlugin : public Plugin
        {
        public:
            /**
             * \brief 返回插件名称
             * \return mName 的常量引用，初始值为 "ImGuiTiny3D"
             */
            const String &getName() const override;

            /**
             * \brief 创建 ImGuiImplTiny3D，并调用 ImGuiApp 单例的 setEditorRenderer 将其注册为编辑器渲染器
             * \return 始终返回 T3D_OK
             * \note 创建后不调用 ImGuiImplTiny3D::init。ImGuiApp::getInstancePtr() 为空时会直接解引用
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
             * \note mImGuiImpl 非空时 delete 并置空；该对象若已 init，析构会关闭 SDL2 平台层。不检查 ImGuiApp 单例是否为空
             */
            TResult uninstall() override;

        protected:
            /// 插件名称，初始化为 "ImGuiTiny3D"，由 getName 返回
            String mName = "ImGuiTiny3D";
            /// install 中 new 的 ImGuiImplTiny3D；uninstall 释放后为 nullptr
            ImGuiImpl  *mImGuiImpl {nullptr};
        };
    }
}
