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


#include "ImMenu.h"


namespace Tiny3D
{
    #define IM_CONTEXT_MENU_BEGIN(menu) \
        { \
            ImWidget *parent = menu;

    #define IM_CONTEXT_MENU_END() \
        }

    /**
     * \brief 上下文菜单；show 后在下一帧 OpenPopup，并用 BeginPopupContextItem 绘制
     */
    class TINYIMGUI_API ImContextMenu : public ImMenu
    {
    public:
        /// 析构；不释放额外资源
        ~ImContextMenu() override;

        /// 返回 WidgetType::kContextMenu
        WidgetType getWidgetType() const override { return WidgetType::kContextMenu; }

        // TResult create(uint32_t id, const String &name);
        
        /**
         * \brief 挂到目标控件下并标记下一帧弹出
         * \param [in] parent : 新的父控件；为 nullptr 时改挂到 ImWindow::getFocusedWindow()，该指针未判空
         * \return 固定返回 T3D_OK
         * \note 已有父节点时先 removeChild(this, false)，不销毁自身。mUniqueName 为空时写成自身 UUID 字符串，之后不再改。随后 setVisible(true) 且 mWillAppear 置 true
         */
        TResult show(ImWidget *parent = nullptr);
        
    protected:
        // TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;
        
        /**
         * \brief 需要出现时 OpenPopup，再 BeginPopupContextItem
         * \return 弹窗成功开始时返回 true；失败时若当前可见则 setVisible(false)，并弹出 ImGui ID 后返回 false
         * \note mWillAppear 为 true 时用 mUniqueName 调用 OpenPopup，然后清掉该标记
         */
        bool onGUIBegin() override;

        /// 本类不绘制额外内容
        void onGUI() override;

        /// 结束弹窗并弹出 ImGui ID
        void onGUIEnd() override;

    protected:
        String mUniqueName {};
        bool mWillAppear {false};
    };
}
