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


#ifndef __T3D_RENDER_WINDOW_H__
#define __T3D_RENDER_WINDOW_H__


#include "T3DRenderTargetDesc.h"


namespace Tiny3D
{
    /**
     * \brief 渲染窗口，封装原生 OS 窗口、窗口描述参数与底层 RHI 渲染窗口
     */
    class T3D_ENGINE_API RenderWindow : public Object
    {
    public:
        /**
         * \brief 创建 RenderWindow 实例并调用 init 完成初始化
         * \param [in] name : 窗口名称，透传给构造函数写入 mName
         * \param [in] desc : 窗口描述，透传给 init
         * \return 构造成功且 init 成功时返回 RenderWindow 智能指针；构造得到 nullptr 或 init 失败时返回 nullptr
         */
        static RenderWindowPtr create(const String &name, const RenderWindowDesc &desc);

        /**
         * \brief 初始化 OS 窗口与 RHI 渲染窗口，并回写实际窗口尺寸与 MSAA 参数
         * \param [in] param : 窗口描述；externalHandle 非空时调用 Window::createFrom 关联外部窗口，
         *                     否则按 IsFullscreen 与 IsResizable 组合标志并调用 Window::create 创建新窗口
         * \return 调用成功返回 T3D_OK；mWindow 已非空时返回 T3D_ERR_RENDER_WINDOW_ALREADY；
         *         Window::create 失败时返回对应错误码；createRenderWindow 返回 nullptr 时返回 T3D_ERR_INVALID_POINTER
         * \remarks 自建窗口标题为 "param.Title - <活动 RHI 渲染器名称>"。
         *          创建后若 Window::getWindowSize 返回的宽高均大于 0，会覆盖写入 mDesc.Width / Height；
         *          若 RHI 窗口 getMSAADesc().Count 大于 0，会覆盖写入 mDesc.MSAA；
         *          过程中会调用 loadIcon(param.IconPath)（当前恒返回 T3D_OK）
         */
        TResult init(const RenderWindowDesc &param);

        /**
         * \brief 交换前后缓冲以呈现画面
         * \return mRHIRenderWindow 为 nullptr 时打错误日志并返回 T3D_ERR_INVALID_POINTER；否则返回 mRHIRenderWindow->swapBuffers() 的结果
         */
        virtual TResult swapBuffers();

        /**
         * \brief 获取 OS 窗口的系统底层信息
         * \param [out] info : 系统窗口信息结构体，仅在 mWindow 非空时写入
         * \return mWindow 为 nullptr 时返回 false；否则返回 mWindow->getSystemInfo(info) 的返回值
         */
        bool getSystemInfo(SysWMInfo &info) const;

        /**
         * \brief 获取 OS 窗口关联的原生窗口对象指针
         * \return mWindow 为 nullptr 时返回 nullptr；否则返回 mWindow->getNativeObject()
         */
        void *getNativeObject() const;

        /// 获取内部持有的 OS 窗口指针，init 成功前或 destroy 后为 nullptr
        Window *getOSWindow() const { return mWindow; }

        /// 获取窗口描述；init 可能回写实际宽高与 MSAA，resize 会更新宽高
        const RenderWindowDesc &getDescriptor() const { return mDesc; }

        /// 获取底层 RHI 渲染窗口指针，init 成功前或 destroy 后为 nullptr
        RHIRenderWindow *getRHIRenderWindow() const { return mRHIRenderWindow; }

        // RHIPixelBuffer2D *getRHIDepthStencilTex() const { return mRHIDepthStencilTex; }

        /// 获取窗口名称
        const String &getName() const { return mName; }

        /**
         * \brief 设置窗口标题（同步更新 OS 窗口标题栏）
         * \param [in] title : 新的窗口标题
         */
        void setTitle(const String &title);

        /// 获取当前窗口标题
        const String &getTitle() const { return mTitle; }

        /**
         * \brief 更新描述中的宽高并通知底层 RHI 渲染窗口调整尺寸
         * \param [in] w : 新宽度，写入 mDesc.Width 后传给 RHI
         * \param [in] h : 新高度，写入 mDesc.Height 后传给 RHI
         * \return mRHIRenderWindow 为 nullptr 时打错误日志并返回 T3D_ERR_INVALID_POINTER；否则返回 mRHIRenderWindow->resize(w, h) 的结果
         * \remarks 本函数不调用 mWindow 的尺寸接口；mDesc 的宽高在调用 RHI resize 之前写入，不因 RHI 返回失败而回滚
         */
        TResult resize(uint32_t w, uint32_t h);
        
    protected:
        /**
         * \brief 构造函数，仅保存窗口名称
         * \param [in] name : 写入 mName 的窗口名称
         */
        RenderWindow(const String &name);

        /// 析构函数，调用 destroy 释放 RHI 与 OS 窗口资源
        ~RenderWindow() override;

        /**
         * \brief 预留的窗口图标加载接口（当前实现体已注释）
         * \param [in] iconPath : 图标路径，当前实现未读取该参数
         * \return 恒返回 T3D_OK
         */
        TResult loadIcon(const String &iconPath);

        /**
         * \brief 释放 RHI 渲染窗口引用并销毁删除 OS 窗口
         * \return mWindow 为 nullptr 时打错误日志并返回 T3D_ERR_INVALID_POINTER；否则置空 mRHIRenderWindow、销毁并删除 mWindow 后返回 T3D_OK
         */
        TResult destroy();
        
        /// OS 窗口指针，在 init 中创建、destroy 中销毁并删除
        Window              *mWindow {nullptr};
        /// 窗口描述，init 复制入参后可能回写实际宽高和 MSAA，resize 会更新宽高
        RenderWindowDesc    mDesc {};
        /// 构造时写入的窗口名称
        String              mName {};
        /// 当前窗口标题
        String              mTitle {};
        /// RHI 渲染窗口智能指针，init 成功后非空，destroy 时置空
        RHIRenderWindowPtr  mRHIRenderWindow {nullptr};
        // RHIPixelBuffer2DPtr mRHIDepthStencilTex {nullptr};
    };

    /**
     * \brief 空渲染窗口，跳过原生 OS 窗口与 RHI 渲染窗口的创建
     */
    class T3D_ENGINE_API NullRenderWindow : public RenderWindow
    {
    public:
        /**
         * \brief 创建 NullRenderWindow 实例（不调用 init）
         * \param [in] name : 透传给 RenderWindow 构造函数的窗口名称
         * \return 新建的 NullRenderWindow 智能指针
         */
        static NullRenderWindowPtr create(const String &name) { return T3D_NEW NullRenderWindow(name); }

        /**
         * \brief 空实现，不执行实际的缓冲交换
         * \return 恒返回 T3D_OK
         */
        TResult swapBuffers() override { return T3D_OK; }

    protected:
        /**
         * \brief 构造函数，仅将名称透传给 RenderWindow，不调用 init
         * \param [in] name : 写入 mName 的窗口名称
         */
        NullRenderWindow(const String &name) : RenderWindow(name) {}
    };
}


#endif  /*__T3D_RENDER_WINDOW_H__*/
