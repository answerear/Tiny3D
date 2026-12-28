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

#include "Adapter/Windows/T3DWin32SystemServices.h"
#include "Locale/T3DLocale.h"
#include "T3DPlatformErrorDef.h"

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>


namespace Tiny3D
{
    namespace
    {
        class ScopedComInit
        {
        public:
            ScopedComInit()
            {
                HRESULT hr = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
                mShouldUninit = (hr == S_OK || hr == S_FALSE);
            }

            ~ScopedComInit()
            {
                if (mShouldUninit)
                {
                    ::CoUninitialize();
                }
            }

            ScopedComInit(const ScopedComInit &) = delete;
            ScopedComInit &operator=(const ScopedComInit &) = delete;

        private:
            bool mShouldUninit {false};
        };

        WString normalizeToWinAbsolutePath(const String &utf8Path)
        {
            String normalized = utf8Path;
            for (char &ch : normalized)
            {
                if (ch == '/')
                {
                    ch = '\\';
                }
            }

            WString wPath = T3D_LOCALE.UTF8ToUnicode(normalized);
            if (wPath.empty())
            {
                return wPath;
            }

            DWORD required = ::GetFullPathNameW(wPath.c_str(), 0, nullptr, nullptr);
            if (required > 0)
            {
                WString fullPath(static_cast<size_t>(required), L'\0');
                DWORD written = ::GetFullPathNameW(wPath.c_str(), required, &fullPath[0], nullptr);
                if (written > 0 && written < required)
                {
                    fullPath.resize(static_cast<size_t>(written));
                    wPath.swap(fullPath);
                }
            }

            // 去掉末尾多余的反斜杠（保留盘符根目录如 "C:\"）
            while (wPath.size() > 3 && wPath.back() == L'\\')
            {
                wPath.pop_back();
            }

            return wPath;
        }
    }

    //--------------------------------------------------------------------------

    TResult Win32SystemServices::openUrl(const String &url)
    {
        ScopedComInit com;
        WString wUrl = T3D_LOCALE.UTF8ToUnicode(url);
        if (wUrl.empty())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        HINSTANCE h = ::ShellExecuteW(nullptr, L"open", wUrl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return (reinterpret_cast<INT_PTR>(h) > 32) ? T3D_OK : T3D_ERR_FAIL;
    }

    //--------------------------------------------------------------------------

    TResult Win32SystemServices::openFile(const String &path)
    {
        ScopedComInit com;
        WString wPath = normalizeToWinAbsolutePath(path);
        if (wPath.empty())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        HINSTANCE h = ::ShellExecuteW(nullptr, L"open", wPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return (reinterpret_cast<INT_PTR>(h) > 32) ? T3D_OK : T3D_ERR_FAIL;
    }

    //--------------------------------------------------------------------------

    TResult Win32SystemServices::revealInFileManager(const String &path)
    {
        ScopedComInit com;
        WString wPath = normalizeToWinAbsolutePath(path);
        if (wPath.empty())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        // 优先使用原生 Shell API，彻底免疫路径含逗号、空格、引号导致的 /select, 解析问题
        PIDLIST_ABSOLUTE pidl = nullptr;
        if (SUCCEEDED(::SHParseDisplayName(wPath.c_str(), nullptr, &pidl, 0, nullptr)) && pidl != nullptr)
        {
            HRESULT hr = ::SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0);
            ::CoTaskMemFree(pidl);
            if (SUCCEEDED(hr))
            {
                return T3D_OK;
            }
        }

        // 仅当 SHOpenFolderAndSelectItems 失败时回退 explorer.exe /select
        WString params = L"/select,\"" + wPath + L"\"";
        HINSTANCE h = ::ShellExecuteW(nullptr, L"open", L"explorer.exe", params.c_str(), nullptr, SW_SHOWNORMAL);
        return (reinterpret_cast<INT_PTR>(h) > 32) ? T3D_OK : T3D_ERR_FAIL;
    }

    //--------------------------------------------------------------------------
}
