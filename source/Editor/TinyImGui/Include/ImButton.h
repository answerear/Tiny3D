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
     * \brief 文本按钮；点击时优先调用点击回调，否则发送 kEvtButtonClicked
     */
    class TINYIMGUI_API ImButton : public ImWidget, public EventHandler
    {
    public:
        /// 析构；不释放额外资源
        ~ImButton() override;

        /// 返回 WidgetType::kButton
        WidgetType getWidgetType() const override { return WidgetType::kButton; }

        /// 引入基类 create(id, name, parent)
        using ImWidget::create;

        /**
         * \brief 创建文本按钮，不安装可用查询与点击回调
         * \param [in] id : 控件 ID
         * \param [in] title : 按钮标题，同时作为控件名
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；createInternal 取出后未保存
         * \return 创建流程能返回时结果为 T3D_OK
         * \note 可用查询回调以空指针传入 createInternal，该函数会解引用此指针
         */
        TResult create(uint32_t id, const String &title, ImWidget *parent, const String &tips = "", const String &shortcut = "");
        
        /**
         * \brief 创建文本按钮并安装点击回调
         * \param [in] id : 控件 ID
         * \param [in] title : 按钮标题，同时作为控件名
         * \param [in] clicked : 点击回调；其地址传入创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；createInternal 取出后未保存
         * \return 创建流程能返回时结果为 T3D_OK
         * \note 可用查询回调以空指针传入 createInternal，该函数会解引用此指针
         */
        TResult create(uint32_t id, const String &title, const ImButtonClickedCallback &clicked, ImWidget *parent, const String &tips = "", const String &shortcut = "");
        
        /**
         * \brief 创建文本按钮并安装可用状态查询回调
         * \param [in] id : 控件 ID
         * \param [in] title : 按钮标题，同时作为控件名
         * \param [in] queryEnabled : 可用状态查询回调，其地址传入创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；createInternal 取出后未保存
         * \return 调用成功返回 T3D_OK
         */
        TResult create(uint32_t id, const String &title, const ImButtonQueryCallback &queryEnabled, ImWidget *parent, const String &tips = "", const String &shortcut = "");
        
        /**
         * \brief 创建文本按钮，并安装可用查询与点击回调
         * \param [in] id : 控件 ID
         * \param [in] title : 按钮标题，同时作为控件名
         * \param [in] queryEnabled : 可用状态查询回调，其地址传入创建参数
         * \param [in] clicked : 点击回调，其地址传入创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；createInternal 取出后未保存
         * \return 调用成功返回 T3D_OK
         */
        TResult create(uint32_t id, const String &title, const ImButtonQueryCallback &queryEnabled, const ImButtonClickedCallback &clicked, ImWidget *parent, const String &tips = "", const String &shortcut = "");

    protected:
        /**
         * \brief 从可变参数保存可用查询、点击回调和提示文本
         * \param [in] id : 控件 ID；本重载不使用，基类创建时已写入
         * \param [in] name : 控件名；本重载不使用
         * \param [in] parent : 父控件；本重载不使用
         * \param [in] argc : 可变参数个数，断言不小于 4
         * \param [in,out] args : 依次为 ImButtonQueryCallback*、ImButtonClickedCallback*、提示 String*、快捷键 String*
         * \return 固定返回 T3D_OK
         * \note queryEnabled 与 tips 指针会被解引用；clicked 非空才拷贝。快捷键指针取出后未使用
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list &args) override;
        
        /**
         * \brief 按可用状态绘制按钮；点击时调用 mClicked，否则发送 kEvtButtonClicked
         * \note 可用状态优先调用 mQueryEnabled(this)，未设置时用 isEnable()。提示只在点击分支内且该项仍悬停时显示
         */
        void onGUI() override;

    protected:
        /// 可用查询回调；为空时 onGUI 使用 isEnable()
        ImButtonQueryCallback   mQueryEnabled {nullptr};
        /// 点击回调；为空时 onGUI 发送 kEvtButtonClicked
        ImButtonClickedCallback mClicked {nullptr};
        /// 提示文本；本类只在点击当帧且仍悬停时交给 SetTooltip
        String      mTips {};
    };

    /**
     * \brief 带按下态的文本按钮；按下且可用时把按钮色设为 ButtonActive
     */
    class TINYIMGUI_API ImPushButton : public ImButton
    {
    public:
        /// 析构；不释放额外资源
        ~ImPushButton() override;

        /// 返回 WidgetType::kPushButton
        WidgetType getWidgetType() const override { return WidgetType::kPushButton; }

        /**
         * \brief 创建带按下查询的文本按钮，不安装可用查询与点击回调
         * \param [in] id : 控件 ID
         * \param [in] title : 按钮标题，同时作为控件名
         * \param [in] queryChecked : 按下状态查询，其地址作为第 5 个创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；基类 createInternal 取出后未保存
         * \return 创建流程能返回时结果为 T3D_OK
         * \note 可用查询回调以空指针传入，ImButton::createInternal 会解引用此指针
         */
        TResult create(uint32_t id, const String &title, ImButtonQueryCallback &queryChecked, ImWidget *parent, const String &tips = "", const String &shortcut = "");

        /**
         * \brief 创建带按下查询和点击回调的文本按钮
         * \param [in] id : 控件 ID
         * \param [in] title : 按钮标题，同时作为控件名
         * \param [in] queryChecked : 按下状态查询，其地址作为第 5 个创建参数
         * \param [in] clicked : 点击回调，按值传入后取其地址
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；基类 createInternal 取出后未保存
         * \return 创建流程能返回时结果为 T3D_OK
         * \note 可用查询回调以空指针传入，ImButton::createInternal 会解引用此指针
         */
        TResult create(uint32_t id, const String &title, ImButtonQueryCallback &queryChecked, ImButtonClickedCallback clicked, ImWidget *parent, const String &tips = "", const String &shortcut = "");

        /**
         * \brief 创建带可用查询和按下查询的文本按钮
         * \param [in] id : 控件 ID
         * \param [in] title : 按钮标题，同时作为控件名
         * \param [in] queryEnabled : 可用状态查询，其地址传入创建参数
         * \param [in] queryChecked : 按下状态查询，其地址作为第 5 个创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；基类 createInternal 取出后未保存
         * \return 调用成功返回 T3D_OK
         */
        TResult create(uint32_t id, const String &title, ImButtonQueryCallback &queryEnabled, ImButtonQueryCallback &queryChecked, ImWidget *parent, const String &tips = "", const String &shortcut = "");

        /**
         * \brief 创建带可用查询、按下查询和点击回调的文本按钮
         * \param [in] id : 控件 ID
         * \param [in] title : 按钮标题，同时作为控件名
         * \param [in] queryEnabled : 可用状态查询，其地址传入创建参数
         * \param [in] queryChecked : 按下状态查询，其地址作为第 5 个创建参数
         * \param [in] clicked : 点击回调，其地址传入创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；基类 createInternal 取出后未保存
         * \return 调用成功返回 T3D_OK
         */
        TResult create(uint32_t id, const String &title, ImButtonQueryCallback &queryEnabled, ImButtonQueryCallback &queryChecked, ImButtonClickedCallback &clicked, ImWidget *parent, const String &tips = "", const String &shortcut = "");

        /// 已设置按下查询时返回其结果，否则返回 false
        bool isPushed() const { return mQueryChecked ? mQueryChecked(this) : false; }
        
    protected:
        /**
         * \brief 先走 ImButton::createInternal，再保存按下查询回调
         * \param [in] id : 控件 ID，转交给基类
         * \param [in] name : 控件名，转交给基类
         * \param [in] parent : 父控件，转交给基类
         * \param [in] argc : 可变参数个数，断言不小于 5
         * \param [in,out] args : 前 4 个由基类消费，其后为 ImButtonQueryCallback*（按下查询）
         * \return 基类创建失败时返回该错误码并写日志；否则返回 T3D_OK
         * \note 按下查询指针非空才拷贝
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list&args) override;

        /**
         * \brief 按下且可用时套用 ButtonActive 颜色，再绘制按钮
         * \note 点击行为与 ImButton 相同。提示在按钮绘制之后，只要该项悬停就显示，不要求发生点击
         */
        void onGUI() override;

    protected:
        /// 按下查询回调；为空时 onGUI 与 isPushed 都视为未按下
        ImButtonQueryCallback   mQueryChecked {nullptr};
    };

    /**
     * \brief 图片按钮；纹理可外部传入，也可按路径由本类加载并在 onDestroy 卸载
     */
    class TINYIMGUI_API ImImageButton : public ImButton
    {
    public:
        /// 析构；不在此处卸载纹理，卸载在 onDestroy
        ~ImImageButton() override;

        /// 返回 WidgetType::kImageButton
        WidgetType getWidgetType() const override { return WidgetType::kImageButton; }

        /**
         * \brief 用已有纹理创建图片按钮，不安装可用查询与点击回调
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] texID : 纹理 ID；为空时 createInternal 会按路径加载，而本重载传入的路径指针是 nullptr
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 提示文本，默认空串；本类 onGUI 不显示它
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 创建流程能返回时，纹理非空则为 T3D_OK
         * \note 可用查询回调以空指针传入，ImButton::createInternal 会解引用此指针
         */
        TResult createByTexture(uint32_t id, ImTextureID texID, ImWidget *parent, const String &tips = "", const String &shortcut = "");
        
        /**
         * \brief 按图像路径创建图片按钮，由本类加载纹理
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] imageName : 图像路径，传给 IM_TEXTURE_MGR.loadTexture
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 提示文本，默认空串；本类 onGUI 不显示它
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 加载到纹理且创建完成时返回 T3D_OK；loadTexture 返回 nullptr 时返回 T3D_ERR_FAIL
         * \note 可用查询回调以空指针传入，ImButton::createInternal 会解引用此指针
         */
        TResult createByPath(uint32_t id, const String &imageName, ImWidget *parent, const String &tips = "", const String &shortcut = "");
        
        /**
         * \brief 用已有纹理创建图片按钮并安装点击回调
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] texID : 纹理 ID；为空时会按路径加载，而本重载传入的路径指针是 nullptr
         * \param [in] clicked : 点击回调，其地址传入创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 提示文本，默认空串；本类 onGUI 不显示它
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 创建流程能返回时，纹理非空则为 T3D_OK
         * \note 可用查询回调以空指针传入，ImButton::createInternal 会解引用此指针
         */
        TResult createByTexture(uint32_t id, ImTextureID texID, const ImButtonClickedCallback &clicked, ImWidget *parent, const String &tips = "", const String &shortcut = "");
        
        /**
         * \brief 按图像路径创建图片按钮并安装点击回调
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] imageName : 图像路径，传给 IM_TEXTURE_MGR.loadTexture
         * \param [in] clicked : 点击回调，其地址传入创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 提示文本，默认空串；本类 onGUI 不显示它
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 加载到纹理且创建完成时返回 T3D_OK；loadTexture 返回 nullptr 时返回 T3D_ERR_FAIL
         * \note 可用查询回调以空指针传入，ImButton::createInternal 会解引用此指针
         */
        TResult createByPath(uint32_t id, const String &imageName, const ImButtonClickedCallback &clicked, ImWidget *parent, const String &tips = "", const String &shortcut = "");
        
        /**
         * \brief 用已有纹理创建图片按钮并安装可用查询
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] texID : 纹理 ID；为空时会按路径加载，而本重载传入的路径指针是 nullptr
         * \param [in] queryEnabled : 可用状态查询，其地址传入创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 提示文本，默认空串；本类 onGUI 不显示它
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 纹理非空且创建完成时返回 T3D_OK
         */
        virtual TResult createByTexture(uint32_t id, ImTextureID texID, const ImButtonQueryCallback &queryEnabled, ImWidget *parent, const String &tips = "", const String &shortcut = "");
        
        /**
         * \brief 按图像路径创建图片按钮并安装可用查询
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] imageName : 图像路径，传给 IM_TEXTURE_MGR.loadTexture
         * \param [in] queryEnabled : 可用状态查询，其地址传入创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 提示文本，默认空串；本类 onGUI 不显示它
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 加载到纹理且创建完成时返回 T3D_OK；loadTexture 返回 nullptr 时返回 T3D_ERR_FAIL
         */
        virtual TResult createByPath(uint32_t id, const String &imageName, const ImButtonQueryCallback &queryEnabled, ImWidget *parent, const String &tips = "", const String &shortcut = "");
        
        /**
         * \brief 用已有纹理创建图片按钮，并安装可用查询与点击回调
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] texID : 纹理 ID
         * \param [in] queryEnabled : 可用状态查询，其地址传入创建参数
         * \param [in] clicked : 点击回调，其地址传入创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 提示文本，默认空串；本类 onGUI 不显示它
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 实参在 texID 后缺少路径指针，返回值不能按成功路径理解
         * \note argc 传 6，但可变参数在 texID 之后没有图像路径指针，createInternal 仍会再取一个 String*
         */
        virtual TResult createByTexture(uint32_t id, ImTextureID texID, const ImButtonQueryCallback &queryEnabled, const ImButtonClickedCallback &clicked, ImWidget *parent, const String &tips = "", const String &shortcut = "");
        
        /**
         * \brief 按图像路径创建图片按钮，并安装可用查询与点击回调
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] imageName : 图像路径，传给 IM_TEXTURE_MGR.loadTexture
         * \param [in] queryEnabled : 可用状态查询，其地址传入创建参数
         * \param [in] clicked : 点击回调，其地址传入创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 提示文本，默认空串；本类 onGUI 不显示它
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 加载到纹理且创建完成时返回 T3D_OK；loadTexture 返回 nullptr 时返回 T3D_ERR_FAIL
         */
        virtual TResult createByPath(uint32_t id, const String &imageName, const ImButtonQueryCallback &queryEnabled, const ImButtonClickedCallback &clicked, ImWidget *parent, const String &tips = "", const String &shortcut = "");

    protected:
        /**
         * \brief 先走 ImButton::createInternal，再记录纹理；纹理为空则按路径加载
         * \param [in] id : 控件 ID；加载失败日志使用该值
         * \param [in] name : 控件名，转交给基类
         * \param [in] parent : 父控件，转交给基类
         * \param [in] argc : 可变参数个数，断言不小于 6
         * \param [in,out] args : 前 4 个由基类消费，其后为 ImTextureID、图像路径 String*
         * \return 基类失败或路径加载得到 nullptr 时返回对应错误码；外部纹理非空时返回 T3D_OK，且 mIsInternalLoaded 为 false
         * \note 纹理为空时解引用路径指针并 loadTexture，成功则 mIsInternalLoaded 为 true
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list&args) override;

        /**
         * \brief 按可用状态绘制 ImageButton；点击时调用 mClicked，否则发送 kEvtButtonClicked
         * \note 不显示 mTips
         */
        void onGUI() override;

        /**
         * \brief 若纹理由本类加载且 mTexID 非空，则卸载并置空
         */
        void onDestroy() override;

        /**
         * \brief 用控件 ID 生成内部名 "ImageButton##<id>"
         * \param [in] id : 控件 ID
         * \return 拼接后的控件名
         */
        String makeName(uint32_t id);
        
    protected:
        /// 按钮纹理；为空时 createInternal 改为按路径加载
        ImTextureID mTexID {nullptr};
        /// 为 true 表示纹理由本类 loadTexture，onDestroy 时卸载
        bool    mIsInternalLoaded {false};
    };

    /**
     * \brief 带按下态的图片按钮；按下且可用时把按钮色设为 ButtonActive
     */
    class TINYIMGUI_API ImPushImageButton : public ImImageButton
    {
    public:
        /// 析构；纹理仍由 ImImageButton::onDestroy 卸载
        ~ImPushImageButton() override;

        /// 返回 WidgetType::kPushImageButton
        WidgetType getWidgetType() const override { return WidgetType::kPushImageButton; }

        /**
         * \brief 用纹理创建可按下图片按钮；本重载把第三个回调当作按下查询
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] texID : 纹理 ID；为空时会按路径加载，而本重载传入的路径指针是 nullptr
         * \param [in] queryChecked : 按下状态查询，作为第 7 个创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 创建流程能返回时，纹理非空则为 T3D_OK
         * \note 覆盖基类「可用查询」重载，可用查询实际传空指针，ImButton::createInternal 会解引用它
         */
        TResult createByTexture(uint32_t id, ImTextureID texID, const ImButtonQueryCallback &queryChecked, ImWidget *parent, const String &tips = "", const String &shortcut = "") override;
        
        /**
         * \brief 按路径创建可按下图片按钮；本重载把第三个回调当作按下查询
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] imageName : 图像路径，传给 loadTexture
         * \param [in] queryChecked : 按下状态查询，作为第 7 个创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 加载到纹理且创建完成时返回 T3D_OK；loadTexture 返回 nullptr 时返回 T3D_ERR_FAIL
         * \note 覆盖基类「可用查询」重载，可用查询实际传空指针，ImButton::createInternal 会解引用它
         */
        TResult createByPath(uint32_t id, const String &imageName, const ImButtonQueryCallback &queryChecked, ImWidget *parent, const String &tips = "", const String &shortcut = "") override;

        /**
         * \brief 用纹理创建可按下图片按钮，并安装按下查询与点击回调
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] texID : 纹理 ID
         * \param [in] queryChecked : 按下状态查询
         * \param [in] clicked : 点击回调，其地址传入创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 实参布局与 createInternal 的 7 个参数不一致，返回值不能按成功路径理解
         * \note argc 为 7，但 texID 之后直接传了 queryChecked，没有单独的图像路径指针；可用查询仍是空指针
         */
        TResult createByTexture(uint32_t id, ImTextureID texID, const ImButtonQueryCallback &queryChecked, const ImButtonClickedCallback &clicked, ImWidget *parent, const String &tips = "", const String &shortcut = "") override;
        
        /**
         * \brief 按路径创建可按下图片按钮，并安装按下查询与点击回调
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] imageName : 图像路径，传给 loadTexture
         * \param [in] queryChecked : 按下状态查询，作为第 7 个创建参数
         * \param [in] clicked : 点击回调，其地址传入创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 加载到纹理且创建完成时返回 T3D_OK；loadTexture 返回 nullptr 时返回 T3D_ERR_FAIL
         * \note 可用查询以空指针传入，ImButton::createInternal 会解引用此指针
         */
        TResult createByPath(uint32_t id, const String &imageName, const ImButtonQueryCallback &queryChecked, const ImButtonClickedCallback &clicked, ImWidget *parent, const String &tips = "", const String &shortcut = "") override;

        /**
         * \brief 用纹理创建可按下图片按钮，并安装可用查询与按下查询
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] texID : 纹理 ID；路径指针传 nullptr，纹理为空时会去解引用该空指针
         * \param [in] queryEnabled : 可用状态查询，其地址传入创建参数
         * \param [in] queryChecked : 按下状态查询，作为第 7 个创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 纹理非空且创建完成时返回 T3D_OK
         */
        TResult createByTexture(uint32_t id, ImTextureID texID, const ImButtonQueryCallback &queryEnabled, const ImButtonQueryCallback &queryChecked, ImWidget *parent, const String &tips = "", const String &shortcut = "");
        
        /**
         * \brief 按路径创建可按下图片按钮，并安装可用查询与按下查询
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] imageName : 图像路径，传给 loadTexture
         * \param [in] queryEnabled : 可用状态查询，其地址传入创建参数
         * \param [in] queryChecked : 按下状态查询，作为第 7 个创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 加载到纹理且创建完成时返回 T3D_OK；loadTexture 返回 nullptr 时返回 T3D_ERR_FAIL
         */
        TResult createByPath(uint32_t id, const String &imageName, const ImButtonQueryCallback &queryEnabled, const ImButtonQueryCallback &queryChecked, ImWidget *parent, const String &tips = "", const String &shortcut = "");

        /**
         * \brief 用纹理创建可按下图片按钮，并安装可用查询、按下查询与点击回调
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] texID : 纹理 ID；路径指针传 nullptr，纹理为空时会去解引用该空指针
         * \param [in] queryEnabled : 可用状态查询，其地址传入创建参数
         * \param [in] queryChecked : 按下状态查询，作为第 7 个创建参数
         * \param [in] clicked : 点击回调，其地址传入创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 纹理非空且创建完成时返回 T3D_OK
         */
        TResult createByTexture(uint32_t id, ImTextureID texID, const ImButtonQueryCallback &queryEnabled, const ImButtonQueryCallback &queryChecked, const ImButtonClickedCallback &clicked, ImWidget *parent, const String &tips = "", const String &shortcut = "");

        /**
         * \brief 按路径创建可按下图片按钮，并安装可用查询、按下查询与点击回调
         * \param [in] id : 控件 ID；控件名由 makeName(id) 生成
         * \param [in] imageName : 图像路径，传给 loadTexture
         * \param [in] queryEnabled : 可用状态查询，其地址传入创建参数
         * \param [in] queryChecked : 按下状态查询，作为第 7 个创建参数
         * \param [in] clicked : 点击回调，其地址传入创建参数
         * \param [in] parent : 父控件；为 nullptr 时不加入父节点
         * \param [in] tips : 悬停提示文本，默认空串
         * \param [in] shortcut : 快捷键文本，默认空串；基类取出后未保存
         * \return 加载到纹理且创建完成时返回 T3D_OK；loadTexture 返回 nullptr 时返回 T3D_ERR_FAIL
         */
        TResult createByPath(uint32_t id, const String &imageName, const ImButtonQueryCallback &queryEnabled, const ImButtonQueryCallback &queryChecked, const ImButtonClickedCallback &clicked, ImWidget *parent, const String &tips = "", const String &shortcut = "");

        /// 已设置按下查询时返回其结果，否则返回 false
        bool isPushed() const { return mQueryChecked ? mQueryChecked(this) : false; }
        
    protected:
        /**
         * \brief 先走 ImImageButton::createInternal，再保存按下查询回调
         * \param [in] id : 控件 ID，转交给基类；失败日志使用该值
         * \param [in] name : 控件名，转交给基类
         * \param [in] parent : 父控件，转交给基类
         * \param [in] argc : 可变参数个数，断言不小于 7
         * \param [in,out] args : 前 6 个由 ImImageButton 消费，其后为 ImButtonQueryCallback*（按下查询）
         * \return 基类失败时返回该错误码并写日志；否则返回 T3D_OK
         * \note 按下查询指针非空才拷贝
         */
        TResult createInternal(uint32_t id, const String &name, ImWidget *parent, int32_t argc, va_list&args) override;

        /**
         * \brief 按下且可用时套用 ButtonActive 颜色，再绘制 ImageButton
         * \note 点击行为与 ImImageButton 相同。绘制结束后若该项悬停则显示 mTips
         */
        void onGUI() override;

    protected:
        /// 按下查询回调；为空时 onGUI 与 isPushed 都视为未按下
        ImButtonQueryCallback   mQueryChecked {nullptr};
    };
}
