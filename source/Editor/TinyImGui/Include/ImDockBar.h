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


#include "ImChildView.h"


namespace Tiny3D
{
    /**
     * \brief 停靠条；Begin 一个窗口，可见时对 mDockID 调用 DockSpace
     */
    class TINYIMGUI_API ImDockBar : public ImChildView
    {
    public:
        /// 析构；不释放额外资源
        ~ImDockBar() override;

        /// 返回 WidgetType::kDockBar
        WidgetType getWidgetType() const override { return WidgetType::kDockBar; }

        /// 返回 mDockID；onCreate 成功路径写入前为 0
        ImGuiID getDockID() const { return mDockID; }
        
    protected:
        /**
         * \brief 基类 onCreate 成功时用 UUID 字符串哈希作为停靠 ID，并填写窗口类
         * \return 固定返回 T3D_OK，不把基类失败码传出
         * \note 窗口类 ClassId 为 "ObjectLayer" 的哈希，DockNodeFlagsOverrideSet 设为 NoDockingSplit，DockingAllowUnclassed 为 false
         */
        TResult onCreate() override;
        
        /**
         * \brief 用 getDockWindowName 开始窗口；可见时在 mDockID 上建立 DockSpace
         * \return Begin 失败时先 End、弹出 ImGui ID 并返回 false；否则返回 true
         * \note 只覆盖无尺寸重载。带尺寸的 onGUIBegin 仍是 ImChildView，走 BeginChild
         */
        bool onGUIBegin() override;

        /// 本类不绘制额外内容
        void onGUI() override;

        /// 结束窗口并弹出 ImGui ID
        void onGUIEnd() override;

    protected:
        /// 停靠空间 ID；onCreate 在基类成功时写成 UUID 字符串的 ImHashStr，否则保持 0
        ImGuiID mDockID {0};
        /// Begin 前套用的窗口类，字段由 onCreate 填写
        ImGuiWindowClass mImGuiWndClass {};
    };
}
