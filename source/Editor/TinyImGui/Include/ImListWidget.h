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
#include "ImEventDefine.h"


namespace Tiny3D
{
    /**
     * \brief 列表中的一项，可带外部纹理或按路径加载的图标
     * \remarks 图标模式绘制 64×64 图标与标题；无图标时只画可选文本，且不触发点击回调
     */
    class TINYIMGUI_API ImListItem : public ImWidget
    {
        friend class ImListWidget;

    public:
        /**
         * \brief 记录所属列表，不生成控件 ID
         * \param [in] owner : 所属 ImListWidget，可以为 nullptr；为 nullptr 时后续 generateItemID 会解引用
         */
        ImListItem(ImListWidget *owner);

        /// 析构；按路径加载的图标在 onDestroy 中卸载
        ~ImListItem() override;

        /// 返回 WidgetType::kListItem
        WidgetType getWidgetType() const override { return WidgetType::kListItem; }

        using ImWidget::create;

        /**
         * \brief 创建无图标、无点击回调的列表项
         * \param [in] title : 项标题，写入控件名
         * \param [in] parent : 父控件，可以为 nullptr
         * \return 调用成功返回 T3D_OK
         * \note 项 ID 取自所属列表的 generateID，所属列表须非空
         */
        TResult create(const String &title, ImWidget *parent);

        /**
         * \brief 用已有纹理创建列表项，不设置点击回调
         * \param [in] texID : 图标纹理，可以为 nullptr；为 nullptr 时按无图标项绘制
         * \param [in] title : 项标题，写入控件名
         * \param [in] parent : 父控件，可以为 nullptr
         * \return 调用成功返回 T3D_OK
         */
        TResult createByTexture(ImTextureID texID, const String &title, ImWidget *parent);

        /**
         * \brief 用已有纹理创建列表项，并保存点击回调
         * \param [in] texID : 图标纹理，可以为 nullptr
         * \param [in] title : 项标题，写入控件名
         * \param [in] clicked : 点击回调，会被拷贝；仅有图标的绘制路径会调用它
         * \param [in] parent : 父控件，可以为 nullptr
         * \return 调用成功返回 T3D_OK
         */
        TResult createByTexture(ImTextureID texID, const String &title, const ImListItemClickedCallback &clicked, ImWidget *parent);

        /**
         * \brief 按图像路径加载图标并创建列表项，不设置点击回调
         * \param [in] imageName : 交给纹理管理器加载的路径
         * \param [in] title : 项标题，写入控件名
         * \param [in] parent : 父控件，可以为 nullptr
         * \return 调用成功返回 T3D_OK；加载纹理得到 nullptr 时返回 T3D_ERR_FAIL
         */
        TResult createByPath(const String &imageName, const String &title, ImWidget *parent);

        /**
         * \brief 按图像路径加载图标并创建列表项，并保存点击回调
         * \param [in] imageName : 交给纹理管理器加载的路径
         * \param [in] title : 项标题，写入控件名
         * \param [in] clicked : 点击回调，会被拷贝
         * \param [in] parent : 父控件，可以为 nullptr
         * \return 调用成功返回 T3D_OK；加载纹理得到 nullptr 时返回 T3D_ERR_FAIL
         */
        TResult createByPath(const String &imageName, const String &title, const ImListItemClickedCallback &clicked, ImWidget *parent);

    protected:
        /**
         * \brief 从可变参数取得图标、路径与点击回调
         * \param [in] id : 控件 ID，本实现不使用
         * \param [in] name : 控件名，本实现不使用
         * \param [in] parent : 父控件，本实现不使用
         * \param [in] argc : 可变参数个数，本实现不读取
         * \param [in,out] args : 依次为 ImTextureID、String 指针、ImListItemClickedCallback 指针
         * \return 调用成功返回 T3D_OK；纹理为空且路径指针非空但加载失败时返回 T3D_ERR_FAIL
         * \remarks 仅当纹理为空且路径指针非空时按路径加载，并标记为内部加载。回调指针非空时拷贝回调。外部传入的纹理不会在 onDestroy 中卸载
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;

        /**
         * \brief 转调 ImWidget::onGUIBegin
         * \return 返回基类结果；基类压入 ImGui ID 并返回 true
         */
        bool onGUIBegin() override;

        /**
         * \brief 忽略尺寸，转调无参 onGUIBegin
         * \param [in] size : 未使用
         * \return 返回 onGUIBegin() 的结果
         */
        bool onGUIBegin(const ImVec2 &size) override;

        /**
         * \brief 按所属列表的模式绘制本项
         * \remarks 所属列表为 nullptr 时直接返回。kIcon 先重算尺寸再 drawIconMode；kList 先 updateSizeOnListMode 再 drawListMode
         */
        void onGUI() override;

        /**
         * \brief 转调 ImWidget::onGUIEnd，基类弹出 ImGui ID
         */
        void onGUIEnd() override;

        /**
         * \brief 卸载内部按路径加载的图标
         * \remarks mIsInternalLoaded 为 false 或纹理为空时不做卸载
         */
        void onDestroy() override;

        /**
         * \brief 向所属列表领取下一个项 ID
         * \return 所属列表 generateID 的返回值
         * \note 所属列表须非空
         */
        uint32_t generateItemID();

        /**
         * \brief 绘制图标模式项，并在选中时写入列表的选中名
         * \remarks 无图标时用文本尺寸做 Selectable，不调用 fireClickedEvent。有图标时画 64×64 图、截断标题和覆盖整项的 Selectable；ImGui::IsItemClicked 为真时调用 fireClickedEvent
         */
        void drawIconMode();

        /// 列表模式绘制；当前函数体为空
        void drawListMode();

        /**
         * \brief 用本控件 UUID 拼出 ImGui 隐藏标签
         * \return "##" 后接 UUID 高位与低位十进制串
         */
        String getUniqueName() const;

        /**
         * \brief 在最大宽度内绘制文本；超宽时按字节截断并追加 "..."，否则水平居中
         * \param [in] text : 要绘制的文本
         * \param [in] pos : 未超宽时用其 x 计算居中起点；超宽时不使用，y 不使用
         * \param [in] maxWidth : 允许的最大宽度
         */
        void drawTruncateText(const String &text, const ImVec2 &pos, float maxWidth);

        /**
         * \brief 尺寸脏时按 64×64 图标、标题高度与当前样式间距写入控件大小，并清除脏标记
         */
        void updateSizeOnIconMode();

        /**
         * \brief 尺寸脏时只清除脏标记，不修改控件大小
         */
        void updateSizeOnListMode();

        /// 把尺寸标为需要重算
        void markSizeDirty() { mIsSizeDirty = true; }

        /**
         * \brief 派发本项点击
         * \remarks 点击回调非空时只调用回调。否则所属列表非空时发送 kEvtTreeNodeClicked，参数为本项。两者皆空时不做任何事
         */
        void fireClickedEvent();

    protected:
        /// 构造时保存的所属列表，可以为 nullptr
        ImListWidget    *mListWidget {nullptr};
        /// 图标纹理；外部传入或按路径加载，无图标时为 nullptr
        ImTextureID     mIconID {nullptr};
        /// 点击回调；仅当创建参数中的回调指针非空时写入
        ImListItemClickedCallback mClickedCallback {nullptr};
        /// 为 true 表示图标由 createInternal 按路径加载，onDestroy 时卸载
        bool mIsInternalLoaded {false};
        /// 为 true 时图标模式会重算尺寸；列表模式只清除该标记
        bool mIsSizeDirty {true};
    };

    /**
     * \brief 容纳 ImListItem 的列表，按模式换行或逐行排列子项
     * \remarks 自身 onGUI 为空，排列发生在 update 中
     */
    class TINYIMGUI_API ImListWidget
        : public ImWidget
        , public EventHandler
    {
        friend class ImListItem;

    public:
        /**
         * \brief 子项的排列方式
         */
        enum class ListMode : uint32_t
        {
            /// 图标模式：按内容区宽度换行
            kIcon,
            /// 列表模式：每个子项 update 后另起一行
            kList,
        };

        /// 析构；当前不释放额外资源
        ~ImListWidget() override;

        /// 返回 WidgetType::kListWidget
        WidgetType getWidgetType() const override { return WidgetType::kListWidget; }

        /// 返回当前列表模式
        ListMode getListMode() const { return mListMode; }

        /**
         * \brief 切换列表模式；模式变化时把每个子控件当作 ImListItem 并标记尺寸脏
         * \param [in] mode : 目标模式；与当前模式相同时不做任何事
         * \note 不检查子控件是否真是 ImListItem
         */
        void setListMode(ListMode mode);

    protected:
        /**
         * \brief 转调基类 va_list 版 createInternal，该实现不读取参数并直接成功
         * \param [in] id : 未使用
         * \param [in] name : 未使用
         * \param [in] parent : 未使用
         * \param [in] argc : 未使用
         * \param [in,out] args : 未读取
         * \return 调用成功返回 T3D_OK
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;

        /// 开始绘制，不调用基类，固定返回 true
        bool onGUIBegin() override;

        /**
         * \brief 忽略尺寸，转调无参 onGUIBegin
         * \param [in] size : 未使用
         * \return 固定返回 true
         */
        bool onGUIBegin(const ImVec2 &size) override;

        /// 绘制列表自身；当前函数体为空
        void onGUI() override;

        /// 结束绘制；当前函数体为空
        void onGUIEnd() override;

        /**
         * \brief 可见时按当前模式更新子项
         * \remarks onGUIBegin 固定返回 true。kIcon 调用 updateChildrenOnIconMode，kList 调用 updateChildrenOnListMode
         */
        void update() override;

        /**
         * \brief 按内容区宽度从左到右排列子项，放不下时换行
         * \remarks 断言每个子控件都是 kListItem，并先调用其 updateSizeOnIconMode。同一行的后续项使用 SameLine
         */
        void updateChildrenOnIconMode();

        /**
         * \brief 逐个 update 子项，并在每项之后 NewLine
         * \remarks 断言每个子控件都是 kListItem
         */
        void updateChildrenOnListMode();

        /// 返回当前项 ID 后自增
        uint32_t generateID() { return mItemID++; }

        /**
         * \brief 返回当前选中项唯一名的可写引用
         * \return mSelectedName；图标模式选中 Selectable 时会被写成该项的唯一名
         */
        String &getSelectedName() { return mSelectedName; }

        /**
         * \brief 把点击事件交给 EventHandler::sendEvent
         * \param [in] evt : 事件 ID
         * \param [in] param : 事件参数，本函数不校验空指针
         */
        void sendClickedEvent(uint32_t evt, EventParamListItemClicked *param);

    protected:
        String  mSelectedName {};
        /// 当前排列模式，缺省为图标模式
        ListMode    mListMode {ListMode::kIcon};
        /// 下一次 generateID 返回的项 ID，返回后自增
        uint32_t    mItemID {0};
    };
}
