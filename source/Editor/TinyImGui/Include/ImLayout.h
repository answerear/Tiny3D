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
    class ImChildView;

    /**
     * \brief 持有一组子窗口条目的布局基类
     * \remarks addWidgets 会先排队销毁已有子控件，再挂上新条目
     */
    class TINYIMGUI_API ImLayout : public ImWidget
    {
    public:
        /**
         * \brief 布局中的一条子窗口及其尺寸
         */
        struct Item
        {
            /// 子项尺寸；纵向 update 中分量落在 (0, 1) 时乘内容区对应边，否则当作绝对像素
            ImVec2  size {0, 0};
            /// 参与布局的子窗口；addWidgets 会解引用，须非空
            ImChildView *childView {nullptr};
        };

        using Items = TList<Item>;

        /// 析构；当前不释放额外资源
        ~ImLayout() override;

        /**
         * \brief 用一组子窗口替换当前子节点，并记录是否按相对高度布局
         * \param [in] items : 新条目；每个 childView 须非空。已有父节点时会先从原父节点摘下且不销毁
         * \param [in] relative : 为 true 时纵向布局走相对高度算法；仅在 items 非空时写入
         * \return 始终返回 T3D_OK
         * \remarks 无论 items 是否为空，都会先对现有子控件调用 destroy() 排队销毁并清空子节点列表。items 为空时不更新 mItems 与 mRelative，也不清除 mIsSizeDirty
         */
        TResult addWidgets(const Items &items, bool relative = false);

    protected:
        /// items 非空时由 addWidgets 保存的条目副本
        Items   mItems {};
        /// 为 true 时纵向布局调用 calcItemSizeRelative，否则调用 calcItemsSizeAbsolute
        bool    mRelative {false};
        /// 为 true 时纵向布局下次 update 重算条目高度，算完后清为 false
        bool    mIsSizeDirty {true};
    };

    /**
     * \brief 横向布局控件
     * \remarks update 在可见时只调用 onGUIBegin 与 onGUI，不调用 onGUIEnd，也不排列子项；尺寸计算函数体为空
     */
    class TINYIMGUI_API ImHorizontalLayout : public ImLayout
    {
    public:
        /// 默认析构
        ~ImHorizontalLayout() override = default;

        /// 返回 WidgetType::kHorizontalLayout
        WidgetType getWidgetType() const override { return WidgetType::kHorizontalLayout; }

        /**
         * \brief 可见且 onGUIBegin 返回 true 时调用 onGUI
         * \note 不调用 onGUIEnd，不遍历子控件
         */
        void update() override;

        /**
         * \brief 忽略传入尺寸，转调无参 update
         * \param [in] size : 未使用
         */
        void update(const ImVec2 &size) override;

    protected:
        /**
         * \brief 按绝对尺寸计算横向条目；当前函数体为空，不修改条目
         * \param [in] region : 可用区域，当前未使用
         */
        void calcItemsSizeAbsolute(const ImVec2 &region);

        /**
         * \brief 按相对尺寸计算横向条目；当前函数体为空，不修改条目
         * \param [in] region : 可用区域，当前未使用
         */
        void calcItemSizeRelative(const ImVec2 &region);
    };

    /**
     * \brief 按内容区高度纵向排列子窗口的布局控件
     * \remarks 首次 mIsSizeDirty 为真时把条目高度折成比例，之后按比例或绝对像素调用 childView->update
     */
    class TINYIMGUI_API ImVerticalLayout : public ImLayout
    {
    public:
        /// 默认析构
        ~ImVerticalLayout() override = default;

        /// 返回 WidgetType::kVerticalLayout
        WidgetType getWidgetType() const override { return WidgetType::kVerticalLayout; }

        /**
         * \brief 可见时按 mItems 顺序纵向排列子窗口
         * \remarks mIsSizeDirty 为真时按 mRelative 选择高度算法并随即清标记。除第一项外，项间调用 ImGui::Spacing。断言子控件序列与 mItems 一致
         */
        void update() override;

        /**
         * \brief 忽略传入尺寸，转调无参 update
         * \param [in] size : 未使用
         */
        void update(const ImVec2 &size) override;

    protected:
        /**
         * \brief 把非零高度换成相对内容区的比例，并把唯一一个 y 为 0 的非末项设为剩余高度比例
         * \param [in] region : 当前内容区尺寸，用其 y 做分母与剩余高度
         * \remarks 每个条目先计入一次 ItemSpacing.y，循环后再多计一次。非待计算项的高度取绝对值后除以 region.y。调试构建下多于一个 y 为 0 的非末项会断言失败。不修改 size.x
         */
        void calcItemsSizeAbsolute(const ImVec2 &region);

        /**
         * \brief 把唯一一个 y 为 0 的非末项写成剩余高度相对内容区的比例
         * \param [in] region : 当前内容区尺寸
         * \remarks 其余项的 size.y 按原值累加，非末项再加一次 ItemSpacing.y。末项即使 y 为 0 也不作为待计算项。调试构建下多于一个待计算项会断言失败。不修改 size.x
         */
        void calcItemSizeRelative(const ImVec2 &region);
    };

    /**
     * \brief 继承 ImLayout 的格子布局类型；本类未声明额外成员或方法
     */
    class TINYIMGUI_API ImGridLayout : public ImLayout
    {
    public:
    };
}
