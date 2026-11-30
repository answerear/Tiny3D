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
#include "ImCommon.h"


namespace Tiny3D
{
    /**
     * \brief 停靠项；窗口类 ClassId 使用创建时传入的 dock ID，标题带 NoCollapse
     */
    class TINYIMGUI_API ImDockItem : public ImChildView
    {
    public:
        /// 析构；不释放额外资源
        ~ImDockItem() override;

        /// 返回 WidgetType::kDockItem
        WidgetType getWidgetType() const override { return WidgetType::kDockItem; }

        /**
         * \brief 创建停靠项并记录要停入的 dock ID
         * \param [in] id : 控件 ID
         * \param [in] name : 控件名，并参与 getDockWindowName
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] dockID : 停靠 ID，写入 mDockID，并作为窗口类 ClassId
         * \return 调用成功返回 T3D_OK
         * \note createInternal 即使基类创建失败也返回 T3D_OK
         */
        TResult create(uint32_t id, const String &name, ImWidget *parent, ImGuiID dockID);

        /// 返回 mDockID；create 写入前为 0
        ImGuiID getDockID() const { return mDockID; }
        
    protected:
        /**
         * \brief 调用 ImChildView::createInternal 后从可变参数读取 dock ID
         * \param [in] id : 控件 ID，转交给基类
         * \param [in] name : 控件名，转交给基类
         * \param [in] parent : 父控件，转交给基类
         * \param [in] argc : 可变参数个数，断言不小于 1
         * \param [in,out] args : 基类不消费参数；本类取出一个 ImGuiID
         * \return 固定返回 T3D_OK；基类失败时提前结束，失败码不向外传
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;
        
        /**
         * \brief 把窗口类 ClassId 设为 mDockID 后，用 getDockWindowName 开始不可折叠窗口
         * \return Begin 失败时先 End、弹出 ImGui ID 并返回 false；否则返回 true
         * \note DockNodeFlagsOverrideSet 为 0，DockingAllowUnclassed 为 true。只覆盖无尺寸重载
         */
        bool onGUIBegin() override;

        /// 本类不绘制额外内容
        void onGUI() override;

        /// 结束窗口并弹出 ImGui ID
        void onGUIEnd() override;

    protected:
        ImGuiID mDockID {0};
        DockType mDockType {DockType::kLeft};
    };
}
