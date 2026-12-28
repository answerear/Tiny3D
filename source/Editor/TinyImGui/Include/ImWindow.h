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


#include "ImWidget.h"


namespace Tiny3D
{
    /**
     * \brief ImGui 窗口控件。onGUIBegin 调用 ImGui::Begin，并把自身记入 msFocusedWindow
     */
    class TINYIMGUI_API ImWindow : public ImWidget
    {
    public:
        /**
         * \brief 每帧 ImWidget::beginUpdate() 开头清零本帧真实焦点与悬停状态
         */
        static void resetFrameFocusState();

        /**
         * \brief 返回本帧真实获得 ImGui 焦点的窗口（未聚焦任何窗口时为 nullptr）
         */
        static ImWindow *getActiveFocusedWindow();

        /**
         * \brief 返回本帧鼠标悬停的最顶层窗口（未悬停时为 nullptr）
         */
        static ImWindow *getHoveredWindow();

        /**
         * \brief 返回用于对话框/菜单挂载兜底的焦点窗口
         * \return msFocusedWindow；尚无窗口走过该路径时为 nullptr
         */
        static ImWindow *getFocusedWindow();

        /**
         * \brief 析构时清理自身在焦点、悬停与兜底引用中的残留指针
         */
        ~ImWindow() override;

        /// 返回 WidgetType::kWindow
        WidgetType getWidgetType() const override { return WidgetType::kWindow; }
        
    protected:
        /**
         * \brief 以控件名调用 ImGui::Begin，并把 mVisible 的地址交给 ImGui
         * \return Begin 返回 false 时先 End 并 PopWidgetID，再返回 false；否则刷新焦点/悬停并返回 true
         * \note Begin 可通过该指针改写 mVisible，此路径不经过 setVisible
         */
        bool onGUIBegin() override;

        /// 窗口内容钩子，函数体为空
        void onGUI() override;

        /// 调用 ImGui::End 并 PopWidgetID
        void onGUIEnd() override;

        /// 销毁时清理自身在焦点、悬停与兜底引用中的残留指针
        void onDestroy() override;

        /// 在 ImGui::Begin 之后采样本帧真实焦点与悬停状态
        void updateFocusAndHoverState();

        /// 仅在 msFocusedWindow 为 nullptr 时将其兜底设为 this（不覆盖具体子窗口焦点）
        void checkFocused();
        
    protected:
        /// 用于弹窗/菜单挂载的兜底焦点窗口，初始为 nullptr
        static ImWindow *msFocusedWindow;
        /// 本帧真实获得 ImGui 焦点的窗口，每帧清零
        static ImWindow *msActiveFocusedWindow;
        /// 本帧鼠标悬停的窗口，每帧清零
        static ImWindow *msHoveredWindow;
    };
}
