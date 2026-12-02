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

#include <SDL_video.h>
#include "Adapter/Mobile/T3DSDLMobileWindow.h"
#include "T3DPlatformErrorDef.h"
#include <SDL_syswm.h>


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    SDLMobileWindow::SDLMobileWindow()
        : mSDLWindow(nullptr)
        , mSDLIconSurface(nullptr)
        , mFramebuffer(nullptr)
        , mFramebufferSize(0)
    {

    }

    SDLMobileWindow::~SDLMobileWindow()
    {

    }

    //--------------------------------------------------------------------------

    TResult SDLMobileWindow::create(const char *title, int32_t x, int32_t y,
        int32_t w, int32_t h, uint32_t flags)
    {
        TResult ret = T3D_ERR_FAIL;

        do
        {
            if (SDL_WasInit(SDL_INIT_VIDEO) != SDL_INIT_VIDEO)
            {
                break;
            }
            
            SDL_DisplayMode dm;
            if (SDL_GetCurrentDisplayMode(0, &dm) == 0)
            {
                w = dm.w;
                h = dm.h;
            }

            mSDLWindow = SDL_CreateWindow(title, x, y, w, h, flags);
            if (mSDLWindow == nullptr)
            {
                ret = T3D_ERR_INVALID_POINTER;
                std::string str = SDL_GetError();
                break;
            }

            ret = T3D_OK;
        } while (0);

        return ret;
    }

    TResult SDLMobileWindow::createFrom(const void *data)
    {
        TResult ret = T3D_ERR_FAIL;

        do
        {
            if (SDL_WasInit(SDL_INIT_VIDEO) != SDL_INIT_VIDEO)
            {
                ret = T3D_ERR_SYS_NOT_INIT;
                break;
            }

            mSDLWindow = SDL_CreateWindowFrom(data);
            if (mSDLWindow == nullptr)
            {
                ret = T3D_ERR_INVALID_POINTER;
                std::string str = SDL_GetError();
                break;
            }

            ret = T3D_OK;
        } while (0);

        return ret;
    }

    //--------------------------------------------------------------------------

    void SDLMobileWindow::destroy()
    {
        releaseSystemCursors();

        SDL_Surface *buffer = SDL_GetWindowSurface(mSDLWindow);

        if (SDL_MUSTLOCK(buffer))
        {
            T3D_SAFE_DELETE_ARRAY(mFramebuffer);
        }

        if (mSDLIconSurface != nullptr)
        {
            SDL_FreeSurface(mSDLIconSurface);
            mSDLIconSurface = nullptr;
        }

        if (mSDLWindow != nullptr)
        {
            SDL_DestroyWindow(mSDLWindow);
            mSDLWindow = nullptr;
        }
    }

    //--------------------------------------------------------------------------

    bool SDLMobileWindow::getSystemInfo(SysWMInfo &info) const
    {
        SDL_SysWMinfo sdlInfo;

        SDL_VERSION(&sdlInfo.version);

        bool ret = (SDL_GetWindowWMInfo(mSDLWindow, &sdlInfo) == SDL_TRUE);

        if (ret)
        {
#if defined (T3D_OS_WINDOWS)
            info.hWnd = sdlInfo.info.win.window;
            info.hDC = sdlInfo.info.win.hdc;
            info.hInstance = sdlInfo.info.win.hinstance;
#elif defined (T3D_OS_LINUX)
            // Linux X11
            info.display = sdlInfo.info.x11.display;
            info.window = sdlInfo.info.x11.window;
#elif defined (T3D_OS_OSX)
            // Mac OS X cocoa
            info.window = sdlInfo.info.cocoa.window;
#elif defined (T3D_OS_IOS)
            // iOS UIKit
            info.window = sdlInfo.info.uikit.window;
            info.framebuffer = sdlInfo.info.uikit.framebuffer;
            info.colorbuffer = sdlInfo.info.uikit.colorbuffer;
#elif defined (T3D_OS_ANDROID)
            info.window = sdlInfo.info.android.window;
            info.surface = sdlInfo.info.android.surface;
#endif
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    void SDLMobileWindow::setWindowIcon(void *pixels, int32_t width,
                                        int32_t height, int32_t depth,
                                        int32_t pitch, uint32_t format)
    {
        if (mSDLIconSurface != nullptr)
        {
            SDL_FreeSurface(mSDLIconSurface);
            mSDLIconSurface = nullptr;
        }

        if (mSDLWindow != nullptr)
        {
            mSDLIconSurface = SDL_CreateRGBSurfaceWithFormatFrom(pixels, width,
                                                                 height, depth,
                                                                 pitch, format);

            if (mSDLIconSurface != nullptr)
            {
                SDL_SetWindowIcon(mSDLWindow, mSDLIconSurface);
            }
        }
    }

    //--------------------------------------------------------------------------

    void SDLMobileWindow::getWindowSize(int32_t &width,
                                        int32_t &height) const
    {
        width = 0, height = 0;

        if (mSDLWindow != nullptr)
        {
            SDL_GetWindowSize(mSDLWindow, &width, &height);
        }
    }

    //--------------------------------------------------------------------------

    uint32_t SDLMobileWindow::getColorDepth() const
    {
        uint32_t depth = 0;

        if (mSDLWindow != nullptr)
        {
            uint32_t format = SDL_GetWindowPixelFormat(mSDLWindow);
            depth = SDL_BITSPERPIXEL(format);
        }

        return depth;
    }

    //--------------------------------------------------------------------------

    uint8_t *SDLMobileWindow::getFramebuffer()
    {
        if (mSDLWindow == nullptr)
            return nullptr;

        SDL_Surface *buffer = SDL_GetWindowSurface(mSDLWindow);

        if (SDL_MUSTLOCK(buffer))
        {
            if (mFramebuffer == nullptr)
            {
                // 没有帧缓冲，先创建跟窗口一样大小的帧缓冲
                int32_t w, h;
                SDL_GetWindowSize(mSDLWindow, &w, &h);
                SDL_Surface *frontbuffer = SDL_GetWindowSurface(mSDLWindow);
                mFramebufferSize = frontbuffer->pitch * h;
                mFramebuffer = new uint8_t[mFramebufferSize];
            }
        }
        else
        {
            int32_t w, h;
            SDL_GetWindowSize(mSDLWindow, &w, &h);
            mFramebuffer = (uint8_t *)buffer->pixels;
            mFramebufferSize = buffer->pitch * h;
        }

        return mFramebuffer;
    }

    size_t SDLMobileWindow::getFramebufferSize() const
    {
        return mFramebufferSize;
    }

    //--------------------------------------------------------------------------

    TResult SDLMobileWindow::updateWindow()
    {
        TResult ret = T3D_OK;

        SDL_Surface *frontbuffer = SDL_GetWindowSurface(mSDLWindow);

        if (SDL_MUSTLOCK(frontbuffer))
        {
            SDL_LockSurface(frontbuffer);
            memcpy(frontbuffer->pixels, mFramebuffer, mFramebufferSize);
            SDL_UnlockSurface(frontbuffer);
        }

        SDL_UpdateWindowSurface(mSDLWindow);

        return ret;
    }

    //--------------------------------------------------------------------------

    void *SDLMobileWindow::getNativeObject() const
    {
        return mSDLWindow;
    }

    //--------------------------------------------------------------------------

    void SDLMobileWindow::setCursorVisible(bool visible)
    {
        SDL_ShowCursor(visible ? SDL_ENABLE : SDL_DISABLE);
    }

    //--------------------------------------------------------------------------

    void SDLMobileWindow::setRelativeMouseMode(bool enable)
    {
        SDL_SetRelativeMouseMode(enable ? SDL_TRUE : SDL_FALSE);
    }

    //--------------------------------------------------------------------------

    void SDLMobileWindow::warpMouse(int32_t x, int32_t y)
    {
        if (mSDLWindow != nullptr)
        {
            SDL_WarpMouseInWindow(mSDLWindow, x, y);
        }
    }

    //--------------------------------------------------------------------------

    void SDLMobileWindow::startTextInput()
    {
        SDL_StartTextInput();
    }

    //--------------------------------------------------------------------------

    void SDLMobileWindow::stopTextInput()
    {
        SDL_StopTextInput();
    }

    //--------------------------------------------------------------------------

    void SDLMobileWindow::setTextInputRect(int32_t x, int32_t y, int32_t width, int32_t height)
    {
        SDL_Rect rect;
        rect.x = x;
        rect.y = y;
        rect.w = width;
        rect.h = height;
        SDL_SetTextInputRect(&rect);
    }

    //--------------------------------------------------------------------------

    void SDLMobileWindow::setClipboardText(const char *text)
    {
        SDL_SetClipboardText(text != nullptr ? text : "");
    }

    //--------------------------------------------------------------------------

    const char *SDLMobileWindow::getClipboardText()
    {
        char *raw = SDL_GetClipboardText();
        if (raw == nullptr)
        {
            mClipboard.clear();
            return mClipboard.c_str();
        }
        mClipboard = raw;
        SDL_free(raw);
        return mClipboard.c_str();
    }

    //--------------------------------------------------------------------------

    void SDLMobileWindow::setSystemCursor(SystemCursor cursor)
    {
        const size_t index = static_cast<size_t>(cursor);
        if (index >= static_cast<size_t>(SystemCursor::Count))
        {
            return;
        }

        if (mCursors[index] == nullptr)
        {
            SDL_SystemCursor shape = SDL_SYSTEM_CURSOR_ARROW;
            switch (cursor)
            {
            case SystemCursor::IBeam: shape = SDL_SYSTEM_CURSOR_IBEAM; break;
            case SystemCursor::Hand: shape = SDL_SYSTEM_CURSOR_HAND; break;
            case SystemCursor::SizeAll: shape = SDL_SYSTEM_CURSOR_SIZEALL; break;
            case SystemCursor::SizeNWSE: shape = SDL_SYSTEM_CURSOR_SIZENWSE; break;
            case SystemCursor::Crosshair: shape = SDL_SYSTEM_CURSOR_CROSSHAIR; break;
            case SystemCursor::No: shape = SDL_SYSTEM_CURSOR_NO; break;
            case SystemCursor::Arrow:
            case SystemCursor::Count:
                shape = SDL_SYSTEM_CURSOR_ARROW;
                break;
            }
            mCursors[index] = SDL_CreateSystemCursor(shape);
        }

        if (mCursors[index] != nullptr)
        {
            SDL_SetCursor(mCursors[index]);
        }
    }

    //--------------------------------------------------------------------------

    void SDLMobileWindow::setWindowTitle(const char *title)
    {
        if (mSDLWindow != nullptr)
        {
            SDL_SetWindowTitle(mSDLWindow, title != nullptr ? title : "");
        }
    }

    //--------------------------------------------------------------------------

    const char *SDLMobileWindow::getWindowTitle() const
    {
        if (mSDLWindow != nullptr)
        {
            const char *title = SDL_GetWindowTitle(mSDLWindow);
            return title != nullptr ? title : "";
        }
        return "";
    }

    //--------------------------------------------------------------------------

    void SDLMobileWindow::releaseSystemCursors()
    {
        for (SDL_Cursor *&cursor : mCursors)
        {
            if (cursor != nullptr)
            {
                SDL_FreeCursor(cursor);
                cursor = nullptr;
            }
        }
    }
}
