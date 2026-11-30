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
     * \brief 双生子视图分割容器。按比例分配两侧尺寸，两侧都可见时可拖分隔条
     */
    class TINYIMGUI_API ImSplitView : public ImChildView
    {
    public:
        /**
         * \brief 析构。函数体为空
         */
        ~ImSplitView() override;

        /// 返回 WidgetType::kSplitView
        WidgetType getWidgetType() const override { return WidgetType::kSplitView; }

        /**
         * \brief 创建分割视图，并把两个子视图按顺序加入子控件列表
         * \param [in] id : 控件 ID
         * \param [in] name : 控件名称
         * \param [in] sizePct0 : 第一侧所占比例，写入 mSizePct0
         * \param [in] child0 : 第一侧子视图。本函数不判空
         * \param [in] sizePct1 : 第二侧所占比例，写入 mSizePct1
         * \param [in] child1 : 第二侧子视图。本函数不判空
         * \param [in] mainIdx : 为 0 时 child0 为主侧、child1 为另一侧；否则相反
         * \param [in] isHorz : 为 true 时按水平方向分割，否则按垂直方向
         * \param [in] parent : 父控件，交给 ImWidget::createInternal。可以为 nullptr
         * \param [in] resizable : 为 false 时每次布局都重新按比例设尺寸。默认 true
         * \return 返回 ImWidget::createInternal 的结果。子视图 addChild 失败时不改写该返回值
         * \note 可变参数个数断言为不少于 7
         */
        TResult create(uint32_t id, const String &name, float sizePct0, ImChildView *child0, float sizePct1, ImChildView *child1, int32_t mainIdx, bool isHorz, ImWidget *parent, bool resizable = true);

        /// 返回分隔条厚度
        float getSplitterThickness() const { return mSplitterThickness; }

        /// 设置分隔条厚度，不校验数值
        void setSplitterThickness(float thickness) { mSplitterThickness = thickness; }
        
    protected:
        /**
         * \brief 从可变参数读入两侧比例、子视图、主侧下标、方向与是否可拖，并 addChild
         * \param [in] id : 控件 ID，传给 ImChildView::createInternal
         * \param [in] name : 控件名称
         * \param [in] parent : 父控件
         * \param [in] argc : 可变参数个数，断言不少于 7
         * \param [in,out] args : 依次为 float*、ImWidget*、float*、ImWidget*、int32_t、int、int
         * \return 基类 createInternal 失败时返回该错误码。两侧 addChild 失败时中断，但仍返回此前的 ret
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;

        /**
         * \brief 调用不带尺寸的 ImChildView::onGUIBegin，再按 size 做布局
         * \param [in] size : 传给 doLayout 的可用尺寸。BeginChild 仍使用基类不带尺寸的重载
         * \return 基类 onGUIBegin 的返回值
         */
        bool onGUIBegin(const ImVec2 &size) override;

        /**
         * \brief 调用 ImChildView::onGUIBegin，再用当前内容区尺寸做布局
         * \return 基类 onGUIBegin 的返回值
         */
        bool onGUIBegin() override;

        /// 不绘制额外内容
        void onGUI() override;

        /// 调用 ImChildView::onGUIEnd
        void onGUIEnd() override;

        /**
         * \brief 可见且 onGUIBegin 成功时，依次更新两侧子控件
         * \remarks 水平分割且两侧都可见时，在两侧 update 之间调用 SameLine(0, 8)
         */
        void update() override;

        /**
         * \brief 可见且 onGUIBegin(size) 成功时，依次更新两侧子控件
         * \param [in] size : 传给 onGUIBegin 的尺寸
         * \remarks 水平分割且两侧都可见时，在两侧 update 之间调用 SameLine(0, 8)
         */
        void update(const ImVec2 &size) override;

        /**
         * \brief 在当前窗口放置分隔条，并把拖动结果写回两侧尺寸
         * \param [in] splitVert : 为 true 时沿 X 轴分割，否则沿 Y 轴
         * \param [in] thickness : 分隔条在分割轴上的厚度
         * \param [in,out] size0 : 第一侧沿分割轴的尺寸
         * \param [in,out] size1 : 第二侧沿分割轴的尺寸
         * \param [in] minSize0 : 第一侧最小尺寸
         * \param [in] minSize1 : 第二侧最小尺寸
         * \param [in] splitterLongAxisSize : 分隔条长轴尺寸，默认 -1，交给 ImGui 计算
         * \return ImGui::SplitterBehavior 的返回值
         */
        bool splitter(bool splitVert, float thickness, float *size0, float *size1, float minSize0, float minSize1, float splitterLongAxisSize = -1.0f);

        /**
         * \brief 按当前内容区与两侧比例，设置子控件列表首尾两项的宽或高
         * \remarks 水平分割改宽度，垂直分割改高度。另一轴保持子控件原尺寸
         */
        void initChildrenSize();

        /**
         * \brief 按可见性与是否可拖，布置两个子控件并在需要时拖分隔条
         * \param [in] size : 分割视图可用宽高
         * \remarks 断言子控件数量为 2。首次布局或 mResizable 为 false 时先 initChildrenSize。
         *          两侧都可见时，主侧尺寸设为总尺寸减去另一侧与分隔条厚度，再调用 splitter。
         *          水平与垂直分支传入的 splitVert 都是 true。
         *          有一侧不可见时，可见的那一侧占满对应轴
         */
        void doLayout(const ImVec2 &size);
        
    protected:
        float mSplitterThickness {4.0f};
        float mSizePct0 {0.5f};
        float mSizePct1 {0.5f};
        bool mResizable {true};
        bool mIsHorz {true};
        bool mIsFirst {true};
        
        ImWidget *mMainChild {nullptr};
        ImWidget *mOtherChild {nullptr};
    };
}
