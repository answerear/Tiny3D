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


#ifndef __T3D_RENDER_TARGET_DESC_H__
#define __T3D_RENDER_TARGET_DESC_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "Render/T3DMultisamplerDesc.h"


namespace Tiny3D
{
    /**
     * \brief 渲染窗口描述。RenderWindow::init 用它创建 native 窗口，再交给活动 RHI 创建渲染窗口
     */
    TSTRUCT()
    struct T3D_ENGINE_API RenderWindowDesc
    {
        /// 外部窗口句柄，默认 nullptr。非空时 init 调用 Window::createFrom，不把 Left、Top、Width、Height、Title、IsFullscreen、IsResizable 传给 Window::create
        THandle externalHandle {nullptr};
        /// 窗口左上角 X，默认 0。仅 externalHandle 为空时传给 Window::create
        TPROPERTY()
        int32_t Left {0};
        /// 窗口左上角 Y，默认 0。仅 externalHandle 为空时传给 Window::create
        TPROPERTY()
        int32_t Top {0};
        /// 请求宽度，默认 0。externalHandle 为空时传给 Window::create。getWindowSize 得到的宽高都大于 0 时，init 用实际宽度覆盖已保存的 Width
        TPROPERTY()
        int32_t Width {0};
        /// 请求高度，默认 0。覆盖规则与 Width 相同
        TPROPERTY()
        int32_t Height {0};
        /// 色深，默认 0。init 不读取。Camera::chooseColorFormat 里 8 为 E_PF_PALETTE8，16 为 E_PF_B5G6R5，32 为 E_PF_B8G8R8A8，24 与其余值都为 E_PF_B8G8R8
        TPROPERTY()
        int32_t ColorDepth {0};
        /// 请求的多重采样，默认 Count 为 1、Quality 为 0。init 在 RHI 窗口 getMSAADesc().Count 大于 0 时用该实际值覆盖。D3D11 与 GL4 窗口在请求的采样数不支持时逐级减半
        TPROPERTY()
        MultisamplerDesc    MSAA {};
        /// 窗口标题，默认空字符串。externalHandle 为空时，init 在后面接上 " - " 和当前 RHI 渲染器名称，再传给 Window::create
        TPROPERTY()
        String  Title {};
        /// 图标路径，默认空字符串。init 调用 RenderWindow::loadIcon。该函数当前不加载图像，直接返回 T3D_OK
        TPROPERTY()
        String  IconPath {};
        /// 全屏请求，默认 false。externalHandle 为空且为 true 时，窗口 flags 带 WINDOW_FULLSCREEN。D3D11 还会 SetFullscreenState，失败只打警告并保持窗口模式
        TPROPERTY()
        bool    IsFullscreen {false};
        /// 垂直同步请求，默认 false。init 只随整份描述保存。D3D11 把 true 写成 Present SyncInterval 1、false 写成 0。GL4 把它传给交换间隔，扩展不存在时打警告并保持驱动默认
        TPROPERTY()
        bool    IsVsync {false};
        /// 可调整大小，默认 false。externalHandle 为空且为 true 时，窗口 flags 带 WINDOW_RESIZABLE
        TPROPERTY()
        bool    IsResizable {false};
    };
}


#endif  /*__T3D_RENDER_TARGET_DESC_H__*/
