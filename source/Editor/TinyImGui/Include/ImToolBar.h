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
     * \brief 横向工具栏。子按钮同一行排列，背景取语义色板的 toolbarBg
     */
    class TINYIMGUI_API ImToolBar : public ImChildView, public EventHandler
    {
    public:
        /**
         * \brief update 里子按钮行的水平对齐方式
         */
        enum class Alignment : uint32_t
        {
            kLeft = 0,  ///< 不改光标，从当前内容区左侧开始排
            kMiddle,    ///< 光标 X 设为 (内容区宽 - mChildrenWidth) / 2
            kRight,     ///< 光标 X 设为内容区宽 - mChildrenWidth
        };
        
        /**
         * \brief 析构。函数体为空
         */
        ~ImToolBar() override;

        /// 返回 WidgetType::kToolBar
        WidgetType getWidgetType() const override { return WidgetType::kToolBar; }

        /**
         * \brief 记录按钮尺寸，并把工具栏高度设为按钮高加上下两份 mHorzSpacing
         * \param [in] size : 新的按钮尺寸。不校验分量
         */
        void setButtonSize(const ImVec2 &size) { mButtonSize = size; mSize.y = size.y + mHorzSpacing * 2.0f; }

        /// 返回当前按钮尺寸
        const ImVec2 &getButtonSize() const { return mButtonSize; }
        
        /// 写入对齐方式。update 绘制子控件前读取
        void setAlignment(Alignment alignment) { mAlignment = alignment; }

        /**
         * \brief 新建带点击回调的图像按钮，父控件是本工具栏
         * \param [in] id : 按钮 ID
         * \param [in] texID : 交给 ImImageButton::createByTexture 的纹理。本函数不判空
         * \param [in] queryEnabled : 按钮是否可点的查询回调
         * \param [in] clicked : 点击回调
         * \param [in] tips : 提示文本
         * \param [in] shortcut : 快捷键文本
         * \return 返回按钮 createByTexture 的结果。失败时删除刚创建的按钮
         */
        TResult addImageButton(uint32_t id, ImTextureID texID, const ImButtonQueryCallback &queryEnabled, const ImButtonClickedCallback &clicked, const String &tips, const String &shortcut);

        /**
         * \brief 按图像路径新建带点击回调的图像按钮，父控件是本工具栏
         * \param [in] id : 按钮 ID
         * \param [in] imageName : 交给 ImImageButton::createByPath 的图像路径
         * \param [in] queryEnabled : 按钮是否可点的查询回调
         * \param [in] clicked : 点击回调
         * \param [in] tips : 提示文本
         * \param [in] shortcut : 快捷键文本
         * \return 返回按钮 createByPath 的结果。失败时删除刚创建的按钮
         */
        TResult addImageButtonEx(uint32_t id, const String &imageName, const ImButtonQueryCallback &queryEnabled, const ImButtonClickedCallback &clicked, const String &tips, const String &shortcut);
        
        /**
         * \brief 新建不带点击回调的图像按钮，父控件是本工具栏
         * \param [in] id : 按钮 ID
         * \param [in] texID : 交给 ImImageButton::createByTexture 的纹理。本函数不判空
         * \param [in] queryEnabled : 按钮是否可点的查询回调
         * \param [in] tips : 提示文本
         * \param [in] shortcut : 快捷键文本
         * \return 返回按钮 createByTexture 的结果。失败时删除刚创建的按钮
         */
        TResult addImageButton(uint32_t id, ImTextureID texID, const ImButtonQueryCallback &queryEnabled, const String &tips, const String &shortcut);

        /**
         * \brief 按图像路径新建不带点击回调的图像按钮，父控件是本工具栏
         * \param [in] id : 按钮 ID
         * \param [in] imageName : 交给 ImImageButton::createByPath 的图像路径
         * \param [in] queryEnabled : 按钮是否可点的查询回调
         * \param [in] tips : 提示文本
         * \param [in] shortcut : 快捷键文本
         * \return 返回按钮 createByPath 的结果。失败时删除刚创建的按钮
         */
        TResult addImageButtonEx(uint32_t id, const String &imageName, const ImButtonQueryCallback &queryEnabled, const String &tips, const String &shortcut);

        /**
         * \brief 新建带点击回调的按下态图像按钮，父控件是本工具栏
         * \param [in] id : 按钮 ID
         * \param [in] texID : 交给 ImPushImageButton::createByTexture 的纹理。本函数不判空
         * \param [in] queryEnabled : 按钮是否可点的查询回调
         * \param [in] queryChecked : 按下态查询回调
         * \param [in] clicked : 点击回调
         * \param [in] tips : 提示文本
         * \param [in] shortcut : 快捷键文本
         * \return 返回按钮 createByTexture 的结果。失败时删除刚创建的按钮
         */
        TResult addPushImageButton(uint32_t id, ImTextureID texID, const ImButtonQueryCallback &queryEnabled, const ImButtonQueryCallback &queryChecked, const ImButtonClickedCallback &clicked, const String &tips, const String &shortcut);
        
        /**
         * \brief 按图像路径新建带点击回调的按下态图像按钮，父控件是本工具栏
         * \param [in] id : 按钮 ID
         * \param [in] imageName : 交给 ImPushImageButton::createByPath 的图像路径
         * \param [in] queryEnabled : 按钮是否可点的查询回调
         * \param [in] queryChecked : 按下态查询回调
         * \param [in] clicked : 点击回调
         * \param [in] tips : 提示文本
         * \param [in] shortcut : 快捷键文本
         * \return 返回按钮 createByPath 的结果。失败时删除刚创建的按钮
         */
        TResult addPushImageButtonEx(uint32_t id, const String &imageName, const ImButtonQueryCallback &queryEnabled, const ImButtonQueryCallback &queryChecked, const ImButtonClickedCallback &clicked, const String &tips, const String &shortcut);
        
        /**
         * \brief 新建不带点击回调的按下态图像按钮，父控件是本工具栏
         * \param [in] id : 按钮 ID
         * \param [in] texID : 交给 ImPushImageButton::createByTexture 的纹理。本函数不判空
         * \param [in] queryEnabled : 按钮是否可点的查询回调
         * \param [in] queryChecked : 按下态查询回调
         * \param [in] tips : 提示文本
         * \param [in] shortcut : 快捷键文本
         * \return 返回按钮 createByTexture 的结果。失败时删除刚创建的按钮
         */
        TResult addPushImageButton(uint32_t id, ImTextureID texID, const ImButtonQueryCallback &queryEnabled, const ImButtonQueryCallback &queryChecked, const String &tips, const String &shortcut);
        
        /**
         * \brief 按图像路径新建不带点击回调的按下态图像按钮，父控件是本工具栏
         * \param [in] id : 按钮 ID
         * \param [in] imageName : 交给 ImPushImageButton::createByPath 的图像路径
         * \param [in] queryEnabled : 按钮是否可点的查询回调
         * \param [in] queryChecked : 按下态查询回调
         * \param [in] tips : 提示文本
         * \param [in] shortcut : 快捷键文本
         * \return 返回按钮 createByPath 的结果。失败时删除刚创建的按钮
         */
        TResult addPushImageButtonEx(uint32_t id, const String &imageName, const ImButtonQueryCallback &queryEnabled, const ImButtonQueryCallback &queryChecked, const String &tips, const String &shortcut);

        /**
         * \brief 可见且子区域开启成功时，按对齐方式把子控件排成一行
         * \param [in] size : 未使用。横向位置来自当前内容区宽度
         * \remarks 每个子控件 update 之后都 SameLine。kLeft 不移动光标
         */
        void update(const ImVec2 &size) override;
        
    protected:
        /**
         * \brief 按按钮高度与上下间距写出工具栏高度
         * \return 固定返回 IM_OK
         */
        TResult onCreate() override;

        /**
         * \brief 把 ChildBg 设为语义色板的 toolbarBg，再调用 ImChildView::onGUIBegin
         * \return 基类 onGUIBegin 的返回值。为 false 时立刻弹出刚压入的颜色
         */
        bool onGUIBegin() override;

        /// 不绘制额外内容
        void onGUI() override;

        /**
         * \brief 结束子区域、弹出 toolbarBg，再画一条 Separator
         */
        void onGUIEnd() override;

        /**
         * \brief 子区域标志
         * \return ImGuiChildFlags_None
         */
        ImGuiChildFlags onGetChildFlags() override;

        /**
         * \brief 窗口标志：禁止停靠、折叠、移动、缩放、滚动条和标题栏
         * \return 上述标志的组合
         */
        ImGuiWindowFlags onGetWindowFlags() override;

        /**
         * \brief 按钮类子控件套用 mButtonSize，并把子控件宽加上两侧 ItemSpacing 累加进 mChildrenWidth
         * \param [in] widget : 新加入的子控件。类型为 kButton、kPushButton、kImageButton、kPushImageButton 时改尺寸
         */
        void onChildAdded(ImWidget *widget) override;

        /**
         * \brief 从 mChildrenWidth 减去该子控件宽度与两侧 ItemSpacing
         * \param [in] widget : 被移除的子控件
         */
        void onChildRemoved(ImWidget *widget) override;
        
        /**
         * \brief 拼接工具栏名称、"##" 与 id
         * \param [in] id : 拼进名称的数值
         * \return getName() + "##" + id
         */
        String makeName(uint32_t id);
        
    protected:
        /// 按钮尺寸。setButtonSize 与 onChildAdded 使用，初值 (20, 20)
        ImVec2  mButtonSize {20, 20};
        /// 子控件宽度与两侧 ItemSpacing 的累加，供居中和右对齐
        float   mChildrenWidth {0.0f};
        /// 上下留白。工具栏高度为按钮高加两份该值，初值 5
        float   mHorzSpacing {5.0f};
        /// 子按钮行对齐，初值 kLeft
        Alignment mAlignment {Alignment::kLeft};
    };
}
