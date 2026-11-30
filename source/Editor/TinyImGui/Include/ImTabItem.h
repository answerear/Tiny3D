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
     * \brief 标签页。用控件名 BeginTabItem，未选中时不再配对 EndTabItem
     */
    class TINYIMGUI_API ImTabItem : public ImChildView
    {
    public:
        /**
         * \brief 析构。函数体为空
         */
        ~ImTabItem() override;

        /// 返回 WidgetType::kTabItem
        WidgetType getWidgetType() const override { return WidgetType::kTabItem; }
        
    protected:
        /**
         * \brief 压入控件 ID 后 BeginTabItem。未打开时立刻弹出该 ID
         * \return BeginTabItem 的返回值。为 false 时调用方不应再进入 onGUI / onGUIEnd
         * \remarks 关闭按钮指针传 nullptr，标志来自 onGetTabItemFlags
         */
        bool onGUIBegin() override;

        /// 不绘制额外内容
        void onGUI() override;

        /**
         * \brief 结束 TabItem 并弹出 onGUIBegin 压入的控件 ID
         */
        void onGUIEnd() override;

        /**
         * \brief 提供 BeginTabItem 的标志
         * \return 本类固定返回 ImGuiTabItemFlags_None
         */
        virtual ImGuiTabItemFlags onGetTabItemFlags();
    };
}
