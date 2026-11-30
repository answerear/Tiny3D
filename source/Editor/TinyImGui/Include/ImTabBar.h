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
     * \brief 标签栏容器。可见时开启 ImGui TabBar，子项由 ImTabItem 绘制
     */
    class TINYIMGUI_API ImTabBar : public ImChildView
    {
    public:
        /**
         * \brief 析构。函数体为空
         */
        ~ImTabBar() override;

        /// 返回 WidgetType::kTabBar
        WidgetType getWidgetType() const override { return WidgetType::kTabBar; }
        
    protected:
        /**
         * \brief 可见时先调用 ImChildView::onGUIBegin，再以控件名 BeginTabBar
         * \return 返回 mVisible。BeginTabBar 的返回值被丢弃
         * \remarks TabBar 标志固定为 ImGuiTabBarFlags_None。不可见时两个调用都不执行
         */
        bool onGUIBegin() override;

        /// 不绘制额外内容
        void onGUI() override;

        /**
         * \brief 结束 TabBar，再调用 ImChildView::onGUIEnd
         * \remarks 不检查 mVisible
         */
        void onGUIEnd() override;
    };
}
