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
#include <d3d11.h>


namespace Tiny3D
{
    namespace Editor
    {
        /**
         * \brief SDL2 与 Direct3D 11 的 ImGui 实现：初始化后端、转发事件、开始新帧，并在绘制前清屏、绘制后提交 ImGui 绘制数据
         */
        class ImGuiImplDX11 : public ImGuiImpl
        {
        public:
            /**
             * \brief 默认构造。窗口与 D3D 指针保持为空，不初始化 ImGui 后端
             */
            ImGuiImplDX11();

            /**
             * \brief 依次调用 ImGui_ImplDX11_Shutdown 与 ImGui_ImplSDL2_Shutdown
             * \note 不释放 init / refreshInfo 中保存的 SDL 窗口和 D3D 接口指针
             */
            ~ImGuiImplDX11() override;

            /**
             * \brief 用 EditorInfoDX11 初始化 SDL2 与 DX11 的 ImGui 后端，并保存窗口、设备、上下文与渲染目标视图
             * \param [in] initData : 按 EditorInfoDX11* 使用，读取 sdlWindow、d3dDevice、d3dContext、d3dRTView。实现直接 static_cast 后解引用，不检查空指针
             * \note 不检查 ImGui_ImplSDL2_InitForD3D 与 ImGui_ImplDX11_Init 的返回值
             */
            void init(void *initData) override;

            /**
             * \brief 用 EditorInfoDX11 改写已保存的 D3D 设备、上下文与渲染目标视图
             * \param [in] initData : 按 EditorInfoDX11* 使用，读取 d3dDevice、d3dContext、d3dRTView。实现直接 static_cast 后解引用，不检查空指针
             * \note 不改写 mSDLWindow，也不调用 ImGui 后端的 Init
             */
            void refreshInfo(void *initData) override;

            /**
             * \brief 将事件按 SDL_Event* 交给 ImGui_ImplSDL2_ProcessEvent
             * \param [in] event : 转为 SDL_Event* 后传入。本函数不检查空指针，也不检查 ProcessEvent 的返回值
             */
            void processEvents(void *event) override;

            /**
             * \brief 依次调用 ImGui_ImplDX11_NewFrame 与 ImGui_ImplSDL2_NewFrame
             */
            void update() override;

            /**
             * \brief 将 mD3DRTView 绑为渲染目标（深度模板视图为 nullptr），并用颜色 (0.45, 0.55, 0.60, 1) 按 alpha 预乘后清空
             * \note 使用 mD3DDeviceContext 与 mD3DRTView，不检查空指针
             */
            void preRender() override;

            /**
             * \brief 调用 ImGui_ImplDX11_RenderDrawData 绘制 ImGui::GetDrawData()
             * \note 不检查 GetDrawData() 是否为空
             */
            void postRender() override;
        
        protected:
            SDL_Window  *mSDLWindow {nullptr};
            ID3D11Device            *mD3DDevice {nullptr};
            ID3D11DeviceContext     *mD3DDeviceContext {nullptr};
            ID3D11RenderTargetView  *mD3DRTView {nullptr};
        
        };
    }
}

