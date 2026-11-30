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
         * \brief 返回最近一次 checkFocused 记下的窗口
         * \return msFocusedWindow；尚无窗口走过该路径时为 nullptr
         */
        static ImWindow *getFocusedWindow();

        /**
         * \brief 析构，函数体为空
         * \note 不修改 msFocusedWindow
         */
        ~ImWindow() override;

        /// 返回 WidgetType::kWindow
        WidgetType getWidgetType() const override { return WidgetType::kWindow; }
        
    protected:
        /**
         * \brief 以控件名调用 ImGui::Begin，并把 mVisible 的地址交给 ImGui
         * \return Begin 返回 false 时先 End 并 PopWidgetID，再返回 false；否则调用 checkFocused 并返回 true
         * \note Begin 可通过该指针改写 mVisible，此路径不经过 setVisible
         */
        bool onGUIBegin() override;

        /// 窗口内容钩子，函数体为空
        void onGUI() override;

        /// 调用 ImGui::End 并 PopWidgetID
        void onGUIEnd() override;

        /// 把 msFocusedWindow 设为 this
        void checkFocused();
        
    protected:
        /// 最近一次 checkFocused 记录的窗口，初始为 nullptr
        static ImWindow *msFocusedWindow;
    };
}
