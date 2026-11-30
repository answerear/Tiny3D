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
     * \brief 子区域控件；用 BeginChild/EndChild 包住自身与子控件，并记录当前获得焦点的实例
     */
    class TINYIMGUI_API ImChildView : public ImWidget
    {
    public:
        /**
         * \brief 返回当前记录为焦点的子区域
         * \return 有焦点时返回该实例；初始或已失去焦点时返回 nullptr
         */
        static ImChildView *getFocusedView();
        
        /// 析构；不修改 msFocusedView。若自身仍是焦点，静态指针保持原值
        ~ImChildView() override;

        /// 返回 WidgetType::kChildView
        WidgetType getWidgetType() const override { return WidgetType::kChildView; }

        /**
         * \brief 可见时按给定尺寸开始子区域，绘制自身后更新子控件，再结束子区域
         * \param [in] size : 传给带尺寸的 onGUIBegin，作为 BeginChild 的尺寸
         * \note mVisible 为 false 或 onGUIBegin 返回 false 时直接返回。子控件走无尺寸的 update()
         */
        void update(const ImVec2 &size) override;
        
    protected:
        /**
         * \brief 以 this 压入 ImGui ID，用 onGetSize 与 onGetChildFlags 开始子区域，并更新焦点
         * \return 固定返回 true；不读取 BeginChild 的返回值，也不传入 onGetWindowFlags
         */
        bool onGUIBegin() override;

        /// 本类不绘制额外内容
        void onGUI() override;

        /// 结束子区域并弹出 ImGui ID
        void onGUIEnd() override;

        /**
         * \brief 以 this 压入 ImGui ID，用给定尺寸、子窗口标志和窗口标志开始子区域，并更新焦点
         * \param [in] size : BeginChild 的尺寸
         * \return 固定返回 true；不读取 BeginChild 的返回值
         */
        bool onGUIBegin(const ImVec2 &size) override;
        
        /// 返回 ImGuiChildFlags_None
        virtual ImGuiChildFlags onGetChildFlags();

        /// 返回 ImGuiWindowFlags_None
        virtual ImGuiWindowFlags onGetWindowFlags();

        /**
         * \brief 按 ImGui::IsWindowFocused 更新 msFocusedView
         * \note 本窗口新获得焦点时记为当前焦点；本窗口正是焦点且已失去焦点时清空。不处理其他窗口之间的焦点切换
         */
        void checkFocused();

    protected:
        static ImChildView *msFocusedView;
    };
}
