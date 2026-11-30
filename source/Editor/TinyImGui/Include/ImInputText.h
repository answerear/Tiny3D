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
    using ImInputTextCallback = TFunction<int32_t(ImInputText *, const String &)>;

    /**
     * \brief 单行文本输入控件，把 ImGui 的补全与回车回调转给用户回调
     */
    class TINYIMGUI_API ImInputText : public ImWidget
    {
    public:
        /// 析构；文本缓冲在 onDestroy 中释放
        ~ImInputText() override;

        /// 返回 WidgetType::kInputText
        WidgetType getWidgetType() const override { return WidgetType::kInputText; }

        using ImWidget::create;

        /**
         * \brief 创建输入框，校验最大字符数、保存回调并分配清零缓冲
         * \param [in] id : 控件 ID，由基类创建流程写入
         * \param [in] name : 控件名，同时作为 ImGui::InputText 的标签
         * \param [in] maxNumberOfChars : 最大字符数，须大于 0；缓冲长度为该值加 1
         * \param [in] callback : 输入回调，会被拷贝；为空时回调入口不调用它，其返回值始终被忽略
         * \param [in] parent : 父控件，可以为 nullptr
         * \return 调用成功返回 T3D_OK；maxNumberOfChars 小于等于 0 时返回 T3D_ERR_INVALID_PARAM
         * \note 失败时基类会清空本次写入的 id、name 与 UUID，并调用 mParent->removeChild；传入的 parent 为 nullptr 时 mParent 仍为空
         */
        TResult create(uint32_t id, const String &name, int32_t maxNumberOfChars, const ImInputTextCallback &callback, ImWidget *parent);

    protected:
        /**
         * \brief 从可变参数读取最大字符数与回调，并分配清零的文本缓冲
         * \param [in] id : 控件 ID，本实现不使用
         * \param [in] name : 控件名，本实现不使用
         * \param [in] parent : 父控件，本实现不使用
         * \param [in] argc : 可变参数个数，断言至少为 2
         * \param [in,out] args : 依次为 int32_t 最大字符数、ImInputTextCallback 指针；指针非空时拷贝回调
         * \return 调用成功返回 T3D_OK；最大字符数小于等于 0 时返回 T3D_ERR_INVALID_PARAM，且不分配缓冲
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list&args) override;

        /// 释放文本缓冲；缓冲为空时安全返回
        void onDestroy() override;

        /// 开始绘制，固定返回 true
        bool onGUIBegin() override;

        /**
         * \brief 绘制单行输入框，补全或回车时进入静态 inputTextCallback
         * \note 标志为 ImGuiInputTextFlags_CallbackCompletion 与 ImGuiInputTextFlags_EnterReturnsTrue，用户数据为 this
         */
        void onGUI() override;

        /// 结束绘制，当前无额外操作
        void onGUIEnd() override;

        /**
         * \brief ImGui 输入回调入口，转到 UserData 上的实例回调
         * \param [in] data : ImGui 回调数据，须非空；UserData 应为 ImInputText
         * \return UserData 非空时返回实例回调的结果，否则返回 0
         */
        static int32_t inputTextCallback(ImGuiInputTextCallbackData *data);

        /**
         * \brief 已设置回调时以 this 与当前文本调用它
         * \return 固定返回 0，不使用用户回调的返回值
         * \note 不区分 ImGui 回调事件类型
         */
        int32_t inputTextCallback();

    protected:
        char *mText {nullptr};
        int32_t mMaxNumberOfChars {0};
        ImInputTextCallback mCallback {nullptr};
    };
}
