/*******************************************************************************
 * This file is part of Tiny3D (Tiny 3D Graphic Rendering Engine)
 * Copyright (C) 2015-2017  Answer Wong
 * For latest info, see https://github.com/asnwerear/Tiny3D
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 ******************************************************************************/

#ifndef __T3D_SDL_MOBILE_WINDOW_H__
#define __T3D_SDL_MOBILE_WINDOW_H__


#include "Adapter/T3DWindowInterface.h"
#include "T3DNoncopyable.h"
#include <SDL.h>

namespace Tiny3D
{
    class IWindow;

    /**
     * \brief 基于 SDL 的移动端窗口，负责窗口、帧缓冲、光标、文本输入与剪贴板
     */
    class SDLMobileWindow : public IWindow, public Noncopyable
    {
    public:
        /**
         * \brief 构造窗口，SDL 窗口、图标 surface、帧缓冲指针置空，帧缓冲大小为 0
         */
        SDLMobileWindow();

        /**
         * \brief 析构，函数体为空，不释放窗口、图标、帧缓冲或系统光标
         */
        virtual ~SDLMobileWindow();

        /**
         * \brief 在 SDL 视频已初始化时创建窗口
         * \param [in] title : 传给 SDL_CreateWindow 的标题
         * \param [in] x : 窗口横坐标，传给 SDL_CreateWindow
         * \param [in] y : 窗口纵坐标，传给 SDL_CreateWindow
         * \param [in] w : 窗口宽度；SDL_GetCurrentDisplayMode(0) 成功时改用该显示模式的宽度
         * \param [in] h : 窗口高度；SDL_GetCurrentDisplayMode(0) 成功时改用该显示模式的高度
         * \param [in] flags : 传给 SDL_CreateWindow 的标志
         * \return 创建成功返回 T3D_OK。SDL 视频子系统未初始化返回 T3D_ERR_FAIL。SDL_CreateWindow 返回空返回 T3D_ERR_INVALID_POINTER
         * \note 不销毁已有的 mSDLWindow，成功时直接覆盖该指针。
         */
        virtual TResult create(const char *title, int32_t x, int32_t y,
                               int32_t w, int32_t h, uint32_t flags) override;

        /**
         * \brief 用已有原生窗口数据创建 SDL 窗口
         * \param [in] data : 传给 SDL_CreateWindowFrom
         * \return 创建成功返回 T3D_OK。SDL 视频子系统未初始化返回 T3D_ERR_SYS_NOT_INIT。SDL_CreateWindowFrom 返回空返回 T3D_ERR_INVALID_POINTER
         * \note 不销毁已有的 mSDLWindow，成功时直接覆盖该指针。
         */
        virtual TResult createFrom(const void *data) override;

        /**
         * \brief 释放系统光标、自有帧缓冲、图标 surface，并销毁 SDL 窗口
         * \note 先 releaseSystemCursors。窗口 surface 需要锁定时才 delete[] mFramebuffer。随后释放非空的图标 surface，并在窗口非空时 SDL_DestroyWindow。
         */
        virtual void destroy() override;

        /**
         * \brief 查询 SDL 窗口的系统窗口信息
         * \param [out] info : SDL_GetWindowWMInfo 成功时按当前平台写入。Android 写 window 与 surface；iOS 写 window、framebuffer、colorbuffer；macOS 写 window；Linux X11 写 display 与 window；Windows 写 hWnd、hDC、hInstance
         * \return SDL_GetWindowWMInfo 等于 SDL_TRUE 时返回 true，否则 false 且不改 info
         */
        virtual bool getSystemInfo(SysWMInfo &info) const override;

        /**
         * \brief 用像素创建 SDL surface 并设为窗口图标
         * \param [in] pixels : 传给 SDL_CreateRGBSurfaceWithFormatFrom 的像素
         * \param [in] width : 图标宽度
         * \param [in] height : 图标高度
         * \param [in] depth : 图标色深
         * \param [in] pitch : 图标行跨度
         * \param [in] format : SDL 像素格式
         * \note 先释放已有图标 surface。mSDLWindow 为空时不再创建。surface 创建成功才 SDL_SetWindowIcon。
         */
        virtual void setWindowIcon(void *pixels, int32_t width, int32_t height,
            int32_t depth, int32_t pitch, uint32_t format) override;

        /**
         * \brief 取得窗口客户区宽高
         * \param [out] width : 先置 0；窗口非空时写入 SDL_GetWindowSize 的宽度
         * \param [out] height : 先置 0；窗口非空时写入 SDL_GetWindowSize 的高度
         */
        virtual void getWindowSize(int32_t &width, int32_t &height) const override;

        /**
         * \brief 返回窗口像素格式的每像素位数
         * \return 窗口为空时返回 0，否则返回 SDL_BITSPERPIXEL(SDL_GetWindowPixelFormat)
         */
        virtual uint32_t getColorDepth() const override;

        /**
         * \brief 返回可供绘制的帧缓冲
         * \return 窗口为空时返回 nullptr。surface 需要锁定时，若尚无自有缓冲则按 pitch*高度 new 一块并返回，已有则直接返回。否则把 mFramebuffer 指到 surface->pixels 并更新大小后返回
         */
        virtual uint8_t *getFramebuffer() override;

        /**
         * \brief 返回当前记录的帧缓冲字节数
         * \return mFramebufferSize；尚未通过 getFramebuffer 建立时为 0
         */
        virtual size_t getFramebufferSize() const override;

        /**
         * \brief 把帧缓冲交给窗口 surface 并更新
         * \return 恒为 T3D_OK
         * \note surface 需要锁定时，先锁 surface，把 mFramebuffer 按 mFramebufferSize 拷入 pixels，再解锁。然后调用 SDL_UpdateWindowSurface。
         */
        virtual TResult updateWindow() override;

        /**
         * \brief 返回底层 SDL_Window
         * \return mSDLWindow，未创建时为 nullptr
         */
        virtual void *getNativeObject() const override;

        /**
         * \brief 显示或隐藏鼠标光标
         * \param [in] visible : true 时 SDL_ShowCursor(SDL_ENABLE)，否则 SDL_DISABLE
         */
        void setCursorVisible(bool visible) override;

        /**
         * \brief 开关相对鼠标模式
         * \param [in] enable : true 时 SDL_SetRelativeMouseMode(SDL_TRUE)，否则 SDL_FALSE
         */
        void setRelativeMouseMode(bool enable) override;

        /**
         * \brief 把鼠标移到窗口内坐标
         * \param [in] x : 窗口内横坐标
         * \param [in] y : 窗口内纵坐标
         * \note mSDLWindow 为空时不调用 SDL_WarpMouseInWindow。
         */
        void warpMouse(int32_t x, int32_t y) override;

        /**
         * \brief 调用 SDL_StartTextInput
         */
        void startTextInput() override;

        /**
         * \brief 调用 SDL_StopTextInput
         */
        void stopTextInput() override;

        /**
         * \brief 设置文本输入区域
         * \param [in] x : 矩形横坐标
         * \param [in] y : 矩形纵坐标
         * \param [in] width : 矩形宽度
         * \param [in] height : 矩形高度
         * \note 组成 SDL_Rect 后传给 SDL_SetTextInputRect。
         */
        void setTextInputRect(int32_t x, int32_t y, int32_t width, int32_t height) override;

        /**
         * \brief 设置剪贴板文本
         * \param [in] text : 传给 SDL_SetClipboardText；为 nullptr 时改传空串
         */
        void setClipboardText(const char *text) override;

        /**
         * \brief 读取剪贴板文本并拷到成员缓冲
         * \return 指向 mClipboard 的 C 字符串。SDL_GetClipboardText 返回空时清空缓冲并返回空串；否则拷贝后 SDL_free 原始指针
         * \note 返回指针在下次调用时失效。
         */
        const char *getClipboardText() override;

        /**
         * \brief 懒创建并设置 SDL 系统光标
         * \param [in] cursor : 光标种类。越界（大于等于 SystemCursor::Count）时直接返回
         * \note IBeam、Hand、SizeAll、SizeNWSE、Crosshair、No 分别对应 SDL 的 IBEAM、HAND、SIZEALL、SIZENWSE、CROSSHAIR、NO；Arrow 对应 ARROW。该槽位光标为空时创建，创建成功才 SDL_SetCursor。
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
        /**
         * \brief 释放 mCursors 里非空的 SDL_Cursor 并把槽位置空
         */
        void releaseSystemCursors();

        SDL_Window  *mSDLWindow;
        SDL_Surface *mSDLIconSurface;   /**< setWindowIcon 创建的图标 surface，未设置时为 nullptr */
        SDL_Cursor  *mCursors[static_cast<size_t>(SystemCursor::Count)] {};
        std::string mClipboard;

        uint8_t     *mFramebuffer;      /**< 帧缓冲；需要锁定时为自有缓冲，否则指向 surface->pixels */
        size_t      mFramebufferSize;   /**< 帧缓冲字节数，未建立时为 0 */
    };
}


#endif  /*__T3D_SDL_MOBILE_WINDOW_H__*/
