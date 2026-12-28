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
     * \brief 模态对话框；用栈记录正在显示的实例，用队列推迟尚不能马上显示的实例
     */
    class TINYIMGUI_API ImDialog : public ImWidget
    {
    public:
        /**
         * \brief 对话框显示策略
         */
        enum class ShowType : uint32_t
        {
            /// 栈与等待队列都空则立刻显示，否则排到队列尾部
            kEnqueueBack = 0,
            /// 栈与等待队列都空则立刻显示，否则插到队列头部；不关闭当前对话框
            kEnqueueFront,
            /// 直接 appear(true)，叠到当前栈顶对话框上；栈空时改挂焦点子区域或焦点窗口
            kOverlay,
            /// 关闭并弹出栈上全部对话框后立刻显示；不清空等待队列
            kImmediately,
        };

        /**
         * \brief 若等待队列非空，取出队首并以非叠加方式显示
         * \remarks ImWidget::endUpdate 会调用本函数，一次只处理一个对话框
         */
        static void poll();

        /// 当前是否存在活跃的模态对话框
        static bool hasActiveDialog() { return !msDialogStack.empty(); }

        /// 析构；不从静态栈或队列中移除自身
        ~ImDialog() override;

        /// 返回 WidgetType::kDialog
        WidgetType getWidgetType() const override { return WidgetType::kDialog; }

        /**
         * \brief 创建对话框并记录是否显示关闭按钮
         * \param [in] id : 控件 ID
         * \param [in] name : 控件名，也作为 OpenPopup / BeginPopupModal 的标题
         * \param [in] parent : 父控件；为 nullptr 时创建阶段不加入父节点。真正显示时 appear 会再挂到计算出的父节点
         * \param [in] hasCloseBtn : 为 true 时把 mVisible 交给模态弹窗以显示关闭按钮，默认 true
         * \return 调用成功返回 T3D_OK；基类 createInternal 失败时返回其错误码
         */
        TResult create(uint32_t id, const String &name, ImWidget *parent, bool hasCloseBtn = true);

        /**
         * \brief 按显示策略进入栈或等待队列
         * \param [in] type : 显示策略
         * \return 四种已定义策略均返回 T3D_OK；不是这些值时返回 IM_ERR_FAIL
         */
        TResult show(ShowType type);

        /**
         * \brief 关闭对话框；update 期间立即关，否则推迟到 onGUIEnd
         * \param [in] destroy : 为 true 时再调用 destroy() 进入销毁队列，默认 false
         * \note mInUpdate 为 true 时调用 onClose、CloseCurrentPopup 并无条件弹出对话框栈；否则只把 mShouldClose 置 true
         */
        void close(bool destroy = false);
        
    protected:
        /// 显示后的空钩子，appear 在设为可见后调用
        virtual void onShow();

        /// 关闭时的空钩子；close、标题栏关闭和延后关闭都会调用
        virtual void onClose();

        /**
         * \brief 调用基类 createInternal 后读取关闭按钮标志
         * \param [in] id : 控件 ID，转交给基类
         * \param [in] name : 控件名，转交给基类
         * \param [in] parent : 父控件，转交给基类
         * \param [in] argc : 可变参数个数，断言不小于 1
         * \param [in,out] args : 基类不消费参数；本类以 int 取出后转成 bool 写入 mHasCloseBtn
         * \return 基类失败时返回其错误码，否则返回 T3D_OK
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;
        
        /**
         * \brief 在 ImWidget::update 前后把 mInUpdate 设为 true / false
         */
        void update() override;
        
        /**
         * \brief 将窗口类标为 TopMost，需要出现时 OpenPopup 并居中，然后 BeginPopupModal
         * \return 模态弹窗开始时返回 true；未开始时弹出 ImGui ID 并返回 false
         * \note 窗口标志为 AlwaysAutoResize。mHasCloseBtn 为 true 时把 mVisible 的地址传给 BeginPopupModal。关闭按钮让可见性发生变化时调用 onClose；若栈顶是自身再弹栈
         */
        bool onGUIBegin() override;

        /// 本类不绘制额外内容
        void onGUI() override;

        /**
         * \brief 若 mShouldClose，则 onClose、关闭弹窗、清标记并无条件弹出对话框栈，然后 EndPopup
         */
        void onGUIEnd() override;

        /**
         * \brief 栈和等待队列都空则立刻非叠加显示，否则放入队列尾部
         * \return 固定返回 T3D_OK
         */
        TResult enqueueBack();

        /**
         * \brief 栈和等待队列都空则立刻非叠加显示，否则插入队列头部
         * \return 固定返回 T3D_OK
         */
        TResult enqueueFront();

        /**
         * \brief 以叠加方式 appear(true)
         * \return 固定返回 T3D_OK
         */
        TResult showOverlay();

        /**
         * \brief 逐个 close 并弹出栈上对话框，直到栈空，再非叠加显示自身
         * \return 固定返回 T3D_OK
         * \note 若被关对话框的 mInUpdate 为 true，close 自己会弹栈，本函数随后再 pop 一次
         */
        TResult showImmediately();

        /**
         * \brief 压入对话框栈，挂到计算出的父节点并显示，然后 onShow
         * \param [in] overlay : 为 true 且栈非空时，父节点取当前栈顶；否则优先可见的焦点 ImChildView，再退到焦点 ImWindow
         * \note 断言父节点非空。不检查自身是否已在栈中
         */
        void appear(bool overlay);
        
    protected:
        /// 为 true 时 onGUIBegin 调用 OpenPopup 后清掉
        bool mWillAppear {false};
        /// update 执行期间为 true，close 据此决定立即关还是延后
        bool mInUpdate {false};
        /// 为 true 时 onGUIEnd 关闭弹窗、调用 onClose 并弹出对话框栈
        bool mShouldClose {false};
        /// 为 true 时把 mVisible 交给 BeginPopupModal，从而显示关闭按钮
        bool mHasCloseBtn {true};

        using DialogStack = TStack<ImDialog*>;

        /// 正在显示的对话框栈，栈顶为当前最上层
        static DialogStack msDialogStack;

        using DialogQueue = TList<ImDialog*>;

        /// 等待 poll 取出显示的对话框队列
        static DialogQueue msDialogQueue;
    };

    /// 对话框按钮点击回调，无参数
    using OnMessageBoxCB = TFunction<void()>;

    /**
     * \brief 对话框按钮的标题与点击回调
     */
    class ImDialogButton
    {
    public:
        /// 默认构造；name 为空，callback 为空
        ImDialogButton() = default;

        /**
         * \brief 拷贝 name 与 callback
         * \param [in] other : 源按钮
         */
        ImDialogButton(const ImDialogButton &other)
            : name(other.name)
            , callback(other.callback)
        {
        }
            
        /**
         * \brief 移走 other 的 name 与 callback
         * \param [in,out] other : 源按钮，name 与 callback 被移走
         */
        ImDialogButton(ImDialogButton &&other) noexcept
        {
            name = std::move(other.name);
            callback = std::move(other.callback);
        }

        /**
         * \brief 拷贝赋值 name 与 callback
         * \param [in] other : 源按钮
         * \return *this
         */
        ImDialogButton &operator =(const ImDialogButton &other)
        {
            name = other.name;
            callback = other.callback;
            return *this;
        }
            
        String          name {};
        OnMessageBoxCB  callback {nullptr};
    };

    using ImDialogButtons = TArray<ImDialogButton>;
    
    /**
     * \brief 单例消息框；最多三个按钮，文本颜色全不大于 0 时用普通 Text
     */
    class TINYIMGUI_API ImMessageBox : public ImDialog, public Singleton<ImMessageBox>
    {
    public:
        /// 默认析构
        ~ImMessageBox() override = default;

        /**
         * \brief 显示带自定义按钮的消息框
         * \param [in] title : 窗口标题，写入控件名
         * \param [in] message : 正文
         * \param [in] type : 传给 ImDialog::show 的显示策略
         * \param [in] buttons : 按钮列表，移入实例；多于 3 个时不显示
         * \param [in] txtColor : 正文颜色，默认 (0,0,0,0)；任一通道大于 0 才用 TextColored
         * \return 按钮超过 3 个时返回 T3D_ERR_OUT_OF_BOUND；否则返回 T3D_OK
         * \note 尚无单例时 new 并以 ID_MESSAGE_BOX、无关闭按钮 create，不检查 create 的返回值
         */
        static TResult show(const String &title, const String &message, ShowType type, ImDialogButtons &&buttons, const ImVec4 &txtColor = ImVec4(0, 0, 0, 0));

        /**
         * \brief 显示只有一个按钮的消息框，按钮回调为空 lambda
         * \param [in] title : 窗口标题，写入控件名
         * \param [in] message : 正文
         * \param [in] btnText : 唯一按钮的标题
         * \param [in] type : 传给 ImDialog::show 的显示策略
         * \param [in] txtColor : 正文颜色，默认 (0,0,0,0)；任一通道大于 0 才用 TextColored
         * \return 调用成功返回 T3D_OK
         * \note 尚无单例时 new 并以 ID_MESSAGE_BOX、无关闭按钮 create，不检查 create 的返回值
         */
        static TResult show(const String &title, const String &message, const String &btnText, ShowType type, const ImVec4 &txtColor = ImVec4(0, 0, 0, 0));

    protected:
        /**
         * \brief 写入标题、正文、按钮和颜色后调用 ImDialog::show
         * \param [in] title : 窗口标题
         * \param [in] message : 正文
         * \param [in] type : 显示策略
         * \param [in] buttons : 按钮列表，移入 mButtons
         * \param [in] txtColor : 正文颜色
         * \return 按钮多于 3 个时写错误日志并返回 T3D_ERR_OUT_OF_BOUND；否则忽略 ImDialog::show 的返回值并返回 T3D_OK
         */
        TResult appear(const String &title, const String &message, ShowType type, ImDialogButtons &&buttons, const ImVec4 &txtColor);

        /**
         * \brief 正文窄于预定宽度时预设窗口宽度，再调用 ImDialog::onGUIBegin
         * \return ImDialog::onGUIBegin 的结果
         * \note 三个按钮时预定宽度 300，否则 256。正文宽度不小于该值时不调用 SetNextWindowSize
         */
        bool onGUIBegin() override;
        
        /**
         * \brief 绘制正文、分隔线和 1 到 3 个居中按钮
         * \note 任一颜色通道大于 0 时用 TextColored，否则用 Text。分隔线总会绘制。按钮数为 1、2 或 3 时居中绘制，点击先调用 callback 再 close()，未检查 callback 是否为空；其他数量不绘制按钮
         */
        void onGUI() override;
        
        String          mMessage {};
        ImDialogButtons mButtons {};
        ImVec4          mMessageColor {};
    };

    /**
     * \brief 进度对话框；不确定样式用负时间驱动进度条，确定样式显示比例或步骤数
     */
    class TINYIMGUI_API ImProgressDialog : public ImDialog
    {
    public:
        /**
         * \brief 进度条样式，决定 onGUI 绘制分支
         */
        enum class Style : uint32_t
        {
            /// 不确定进度；条内 fraction 使用负的 ImGui::GetTime()
            Indeterminate = 0,
            /// 确定进度；读取 mFraction，mTotal 非 0 时在条内显示步骤/总数
            Determinate,
        };
        
        /// 默认析构
        ~ImProgressDialog() override = default;

        /**
         * \brief 创建进度对话框并保存样式与按钮
         * \param [in] id : 控件 ID
         * \param [in] title : 对话框标题，同时作为控件名
         * \param [in] style : 进度条样式
         * \param [in] button : 按钮；name 为空时 onGUI 不绘制按钮
         * \param [in] parent : 父控件，默认 nullptr
         * \param [in] hasCloseBtn : 是否把关闭按钮交给基类，默认 true
         * \return 调用成功返回 T3D_OK；基类创建失败时返回其错误码
         */
        TResult create(uint32_t id, const String &title, Style style, const ImDialogButton &button, ImWidget *parent = nullptr, bool hasCloseBtn = true);

        /**
         * \brief 保存进度说明文本，以及不确定样式下文本是否画在条内
         * \param [in] text : 说明文本
         * \param [in] inBar : 为 true 时不确定样式把文本画进进度条；默认 false。确定样式忽略该值，文本始终画在条上方
         */
        void setText(const String &text, bool inBar = false) { mText = text; mIsInBar = inBar; }
        
        /**
         * \brief 保存 0 到 1 的进度比例
         * \param [in] fraction : 写入 mFraction；只有确定样式的 onGUI 会读取
         */
        void setProgress(float fraction) { mFraction = fraction; }

        /**
         * \brief 保存整数总进度
         * \param [in] total : 写入 mTotal；确定样式下非 0 时条内显示步骤/总数，为 0 时条内显示 mFraction
         */
        void setTotal(uint32_t total) { mTotal = total; }

        /**
         * \brief 按步骤和 mTotal 换算 mFraction
         * \param [in] step : 当前步骤；小于 mTotal 时 fraction 为 step/mTotal，否则为 1
         * \note mTotal 为 0 时 step < mTotal 不成立，结果为 1，不会做除法
         */
        void setProgress(uint32_t step) { step < mTotal ? mFraction = static_cast<float>(step) / static_cast<float>(mTotal) : mFraction = 1.0f; }

    protected:
        /**
         * \brief 先走 ImDialog::createInternal，再读取样式和按钮
         * \param [in] id : 控件 ID，转交给基类
         * \param [in] name : 控件名，转交给基类
         * \param [in] parent : 父控件，转交给基类
         * \param [in] argc : 可变参数个数，断言等于 3
         * \param [in,out] args : 第 1 个由基类以 int 消费为关闭按钮标志，其后为 Style 与 ImDialogButton*
         * \return 基类失败时返回其错误码，否则返回 T3D_OK
         * \note 按钮指针会被解引用
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;
        
        /**
         * \brief 用 getSize 预设窗口大小后调用 ImDialog::onGUIBegin
         * \return ImDialog::onGUIBegin 的结果
         */
        bool onGUIBegin() override;

        /**
         * \brief 忽略 size，转调无尺寸的 onGUIBegin
         * \param [in] size : 未使用
         * \return 无尺寸 onGUIBegin 的结果
         */
        bool onGUIBegin(const ImVec2 &size) override;

        /**
         * \brief 按样式绘制进度条；按钮名非空时再画一个居中按钮
         * \note 不确定样式在 mIsInBar 为 false 或文本为空时不把文本放进条内。点击按钮会调用 callback() 再 close()，未检查 callback 是否为空
         */
        void onGUI() override;

        /// 转调 ImDialog::onGUIEnd
        void onGUIEnd() override;

    protected:
        /// 进度条样式，决定 onGUI 走不确定还是确定分支
        Style mStyle {Style::Indeterminate};
        /// 整数总进度；为 0 时确定样式在条内显示 mFraction
        uint32_t mTotal {0};
        /// 0 到 1 的进度，仅确定样式读取
        float mFraction {0.0f};
        /// 可选按钮；name 为空则 onGUI 不绘制
        ImDialogButton mButton {};
        /// 进度说明文本
        String mText {};
        /// 不确定样式下文本是否画在进度条内；确定样式忽略。默认 true，setText 默认会写成 false
        bool mIsInBar {true};
    };

    T3D_EXTERN_SINGLETON(ImMessageBox)
}
