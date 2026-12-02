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

#ifndef __T3D_SDL_DESKTOP_WINDOW_H__
#define __T3D_SDL_DESKTOP_WINDOW_H__


#include "Adapter/T3DWindowInterface.h"
#include "T3DNoncopyable.h"
#include "Memory/T3DMemory.h"
#include <SDL.h>


namespace Tiny3D
{
    /**
     * \brief 用 SDL 窗口、表面与系统光标实现的桌面窗口
     */
    class SDLDesktopWindow : public IWindow, public Noncopyable
    {
    public:
        /// 将窗口、图标 surface、帧缓冲指针置空，帧缓冲大小置 0
        SDLDesktopWindow();

        /// 析构，函数体为空，不销毁窗口
        ~SDLDesktopWindow() override;

        /**
         * \brief 在视频子系统已初始化时创建 SDL 窗口
         * \param [in] title : 窗口标题，传给 SDL_CreateWindow
         * \param [in] x : 窗口横坐标
         * \param [in] y : 窗口纵坐标
         * \param [in] w : 窗口宽度
         * \param [in] h : 窗口高度
         * \param [in] flags : SDL 窗口标志
         * \return 成功返回 T3D_OK。视频子系统未初始化返回 T3D_ERR_SYS_NOT_INIT。SDL_CreateWindow 返回空返回 T3D_ERR_INVALID_POINTER
         */
        TResult create(const char *title, int32_t x, int32_t y,
            int32_t w, int32_t h, uint32_t flags) override;

        /**
         * \brief 用已有原生窗口数据创建 SDL 窗口
         * \param [in] data : 传给 SDL_CreateWindowFrom
         * \return 成功返回 T3D_OK。视频子系统未初始化返回 T3D_ERR_SYS_NOT_INIT。创建结果为空返回 T3D_ERR_INVALID_POINTER
         */
        TResult createFrom(const void *data) override;

        /**
         * \brief 释放系统光标、需锁定时的自有帧缓冲和图标 surface，并销毁 SDL 窗口
         */
        void destroy() override;

        /**
         * \brief 查询 SDL 窗口的系统原生信息并写入 info
         * \param [out] info : SDL_GetWindowWMInfo 成功时写入当前编译平台对应字段；失败时不修改
         * \return SDL_GetWindowWMInfo 返回 SDL_TRUE 时为 true，否则为 false
         * \remarks Windows 写 hWnd、hDC、hInstance；Linux 写 display、window；macOS 写 cocoa window；iOS 写 window、framebuffer、colorbuffer；Android 写 window、surface
         */
        bool getSystemInfo(SysWMInfo &info) const override;

        /// 返回 SDL 窗口指针；尚未创建或已销毁时为 nullptr
        void *getNativeObject() const override;

        /**
         * \brief 用像素数据创建 surface 并设为窗口图标，会先释放上一次的图标 surface
         * \param [in] pixels : 像素数据，传给 SDL_CreateRGBSurfaceWithFormatFrom
         * \param [in] width : 图标宽度
         * \param [in] height : 图标高度
         * \param [in] depth : 色深
         * \param [in] pitch : 行字节数
         * \param [in] format : SDL 像素格式
         * \note 窗口为空，或 surface 创建失败时，不调用 SDL_SetWindowIcon
         */
        void setWindowIcon(void *pixels, int32_t width, int32_t height,
            int32_t depth, int32_t pitch, uint32_t format) override;

        /**
         * \brief 读取 SDL 窗口宽高；窗口为空时两者都写成 0
         * \param [out] width : 窗口宽度
         * \param [out] height : 窗口高度
         */
        void getWindowSize(int32_t &width, int32_t &height) const override;

        /**
         * \brief 按窗口像素格式的每像素字节数乘以 8
         * \return 窗口为空时返回 0，否则返回 SDL_BYTESPERPIXEL(format) << 3
         */
        uint32_t getColorDepth() const override;

        /**
         * \brief 取得可写帧缓冲
         * \return 窗口为空时返回 nullptr。surface 需要锁定且尚未分配时，按 pitch 乘高度分配自有缓冲并返回；不需要锁定时把 mFramebuffer 指到 surface->pixels 后返回
         * \note 需要锁定且缓冲已存在时直接返回已有指针，不按新尺寸重分配
         */
        uint8_t *getFramebuffer() override;

        /// 返回最近一次 getFramebuffer 记下的字节数；未取过时为 0
        size_t getFramebufferSize() const override;

        /**
         * \brief 把帧缓冲更新到窗口表面
         * \return 固定返回 T3D_OK
         * \remarks surface 需要锁定时先锁定，把 mFramebuffer 按 mFramebufferSize 拷入 pixels 再解锁，然后调用 SDL_UpdateWindowSurface
         */
        TResult updateWindow() override;

        /**
         * \brief 显示或隐藏光标
         * \param [in] visible : true 传 SDL_ENABLE，false 传 SDL_DISABLE
         */
        void setCursorVisible(bool visible) override;

        /**
         * \brief 开关相对鼠标模式
         * \param [in] enable : true 传 SDL_TRUE，false 传 SDL_FALSE
         */
        void setRelativeMouseMode(bool enable) override;

        /**
         * \brief 把鼠标移到窗口客户区坐标；窗口为空时直接返回
         * \param [in] x : 横坐标
         * \param [in] y : 纵坐标
         */
        void warpMouse(int32_t x, int32_t y) override;

        /// 调用 SDL_StartTextInput
        void startTextInput() override;

        /// 调用 SDL_StopTextInput
        void stopTextInput() override;

        /**
         * \brief 设置文本输入矩形并传给 SDL_SetTextInputRect
         * \param [in] x : 左
         * \param [in] y : 上
         * \param [in] width : 宽
         * \param [in] height : 高
         */
        void setTextInputRect(int32_t x, int32_t y, int32_t width, int32_t height) override;

        /**
         * \brief 设置系统剪贴板文本
         * \param [in] text : 文本；nullptr 时写入空串
         */
        void setClipboardText(const char *text) override;

        /**
         * \brief 读取剪贴板并保存到 mClipboard
         * \return SDL_GetClipboardText 为空时清空缓冲并返回其 c_str()；否则拷贝后 SDL_free 原指针，返回 mClipboard.c_str()
         * \note 返回的指针在下一次调用本函数后失效
         */
        const char *getClipboardText() override;

        /**
         * \brief 按枚举创建并设置系统光标；同一形状只创建一次
         * \param [in] cursor : 光标形状。下标大于等于 SystemCursor::Count 时直接返回
         * \remarks IBeam、Hand、SizeAll、SizeNWSE、Crosshair、No 映射到对应的 SDL_SYSTEM_CURSOR_*；Arrow 与 Count 映射为箭头。创建结果为空时不调用 SDL_SetCursor
         */
        void setSystemCursor(SystemCursor cursor) override;

        /**
         * \brief 设置窗口标题；窗口为空时不做事
         * \param [in] title : 窗口标题，为 nullptr 时设为空串
         */
        void setWindowTitle(const char *title) override;

        /**
         * \brief 获取窗口标题
         * \return 窗口标题；窗口为空时返回空串
         */
        const char *getWindowTitle() const override;

    protected:
        /// 释放 mCursors 中非空的系统光标并置空
        void releaseSystemCursors();

        SDL_Window  *mSDLWindow;        /**< SDL_CreateWindow 或 SDL_CreateWindowFrom 得到的窗口，销毁后为 nullptr */
        SDL_Surface *mSDLIconSurface;   /**< setWindowIcon 创建的图标 surface */
        SDL_Cursor  *mCursors[static_cast<size_t>(SystemCursor::Count)] {};
        std::string mClipboard;

        uint8_t     *mFramebuffer;      /**< 帧缓冲。surface 需锁定时为自有分配，否则指向 surface->pixels */
        size_t      mFramebufferSize;   /**< 帧缓冲字节数。取帧缓冲时记为 pitch 乘窗口高度 */
    };
}


#endif  /*__T3D_SDL_DESKTOP_WINDOW_H__*/
