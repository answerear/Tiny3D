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

#include "Adapter/Windows/T3DWin32FileDialog.h"
#include "IO/T3DDir.h"
#include "Locale/T3DLocale.h"

#include <windows.h>
#include <objbase.h>
#include <shobjidl.h>
#include <vector>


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

        template <typename T>
        class ScopedComPtr
        {
        public:
            ScopedComPtr() = default;
            ~ScopedComPtr() { reset(); }

            ScopedComPtr(const ScopedComPtr &) = delete;
            ScopedComPtr &operator=(const ScopedComPtr &) = delete;

            T *get() const { return mPtr; }
            T *operator->() const { return mPtr; }
            T **put()
            {
                reset();
                return &mPtr;
            }
            explicit operator bool() const { return mPtr != nullptr; }

            void reset()
            {
                if (mPtr != nullptr)
                {
                    mPtr->Release();
                    mPtr = nullptr;
                }
            }

        private:
            T *mPtr {nullptr};
        };

        class ScopedCwdGuard
        {
        public:
            ScopedCwdGuard()
            {
                DWORD len = ::GetCurrentDirectoryW(0, nullptr);
                if (len > 0)
                {
                    mSavedCwd.resize(static_cast<size_t>(len), L'\0');
                    DWORD written = ::GetCurrentDirectoryW(len, &mSavedCwd[0]);
                    if (written > 0 && written < len)
                    {
                        mSavedCwd.resize(static_cast<size_t>(written));
                    }
                    else
                    {
                        mSavedCwd.clear();
                    }
                }
            }

            ~ScopedCwdGuard()
            {
                if (mSavedCwd.empty())
                {
                    return;
                }

                DWORD len = ::GetCurrentDirectoryW(0, nullptr);
                WString current;
                if (len > 0)
                {
                    current.resize(static_cast<size_t>(len), L'\0');
                    DWORD written = ::GetCurrentDirectoryW(len, &current[0]);
                    if (written > 0 && written < len)
                    {
                        current.resize(static_cast<size_t>(written));
                    }
                    else
                    {
                        current.clear();
                    }
                }

                if (current != mSavedCwd)
                {
                    ::SetCurrentDirectoryW(mSavedCwd.c_str());
                }
            }

            ScopedCwdGuard(const ScopedCwdGuard &) = delete;
            ScopedCwdGuard &operator=(const ScopedCwdGuard &) = delete;

        private:
            WString mSavedCwd {};
        };

        struct FilterStorage
        {
            std::vector<WString> names;
            std::vector<WString> patterns;
            std::vector<COMDLG_FILTERSPEC> specs;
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

            return wPath;
        }

        void applyCommonOptions(::IFileDialog *dlg,
                                const FileDialogOptions &options,
                                bool isFolderPicker,
                                FilterStorage &filterStorage)
        {
            if (dlg == nullptr)
            {
                return;
            }

            if (!options.title.empty())
            {
                WString wTitle = T3D_LOCALE.UTF8ToUnicode(options.title);
                dlg->SetTitle(wTitle.c_str());
            }

            if (!options.initialDir.empty() && Dir::exists(options.initialDir))
            {
                WString wDir = normalizeToWinAbsolutePath(options.initialDir);
                ScopedComPtr<IShellItem> folderItem;
                if (SUCCEEDED(::SHCreateItemFromParsingName(
                        wDir.c_str(), nullptr, IID_PPV_ARGS(folderItem.put()))) && folderItem)
                {
                    // 使用 SetFolder 强制生效，避免被系统历史记忆覆盖
                    dlg->SetFolder(folderItem.get());
                }
            }

            if (!isFolderPicker && !options.filters.empty())
            {
                filterStorage.names.reserve(options.filters.size());
                filterStorage.patterns.reserve(options.filters.size());
                filterStorage.specs.reserve(options.filters.size());

                for (const auto &f : options.filters)
                {
                    if (f.pattern.empty())
                    {
                        continue;
                    }
                    WString wName = f.name.empty()
                        ? T3D_LOCALE.UTF8ToUnicode(f.pattern)
                        : T3D_LOCALE.UTF8ToUnicode(f.name);
                    WString wPattern = T3D_LOCALE.UTF8ToUnicode(f.pattern);
                    filterStorage.names.push_back(std::move(wName));
                    filterStorage.patterns.push_back(std::move(wPattern));
                }

                for (size_t i = 0; i < filterStorage.names.size(); ++i)
                {
                    COMDLG_FILTERSPEC spec = {};
                    spec.pszName = filterStorage.names[i].c_str();
                    spec.pszSpec = filterStorage.patterns[i].c_str();
                    filterStorage.specs.push_back(spec);
                }

                if (!filterStorage.specs.empty())
                {
                    dlg->SetFileTypes(static_cast<UINT>(filterStorage.specs.size()),
                                      filterStorage.specs.data());
                    dlg->SetFileTypeIndex(1);
                }
            }

            if (!options.defaultName.empty())
            {
                WString wDefaultName = T3D_LOCALE.UTF8ToUnicode(options.defaultName);
                dlg->SetFileName(wDefaultName.c_str());
            }

            if (!isFolderPicker && !options.defaultExt.empty())
            {
                String ext = options.defaultExt;
                if (!ext.empty() && ext[0] == '.')
                {
                    ext.erase(0, 1);
                }
                if (!ext.empty())
                {
                    WString wDefaultExt = T3D_LOCALE.UTF8ToUnicode(ext);
                    dlg->SetDefaultExtension(wDefaultExt.c_str());
                }
            }
        }

        String extractShellItemPath(IShellItem *item)
        {
            if (item == nullptr)
            {
                return String();
            }

            PWSTR pszPath = nullptr;
            if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &pszPath)) || pszPath == nullptr)
            {
                return String();
            }

            String utf8Path = T3D_LOCALE.UnicodeToUTF8(pszPath);
            ::CoTaskMemFree(pszPath);
            return utf8Path;
        }
    }

    //--------------------------------------------------------------------------

    String Win32FileDialog::openFile(const FileDialogOptions &options)
    {
        ScopedComInit com;
        ScopedCwdGuard cwdGuard;

        ScopedComPtr<::IFileOpenDialog> dlg;
        if (FAILED(::CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(dlg.put()))) || !dlg)
        {
            return String();
        }

        DWORD dwFlags = 0;
        if (SUCCEEDED(dlg->GetOptions(&dwFlags)))
        {
            dlg->SetOptions(dwFlags | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
        }

        FilterStorage filterStorage;
        applyCommonOptions(dlg.get(), options, false, filterStorage);

        HWND owner = static_cast<HWND>(options.ownerWindow);
        if (FAILED(dlg->Show(owner)))
        {
            return String();
        }

        ScopedComPtr<IShellItem> item;
        if (FAILED(dlg->GetResult(item.put())) || !item)
        {
            return String();
        }

        return extractShellItemPath(item.get());
    }

    //--------------------------------------------------------------------------

    TArray<String> Win32FileDialog::openFiles(const FileDialogOptions &options)
    {
        TArray<String> results;
        ScopedComInit com;
        ScopedCwdGuard cwdGuard;

        ScopedComPtr<::IFileOpenDialog> dlg;
        if (FAILED(::CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(dlg.put()))) || !dlg)
        {
            return results;
        }

        DWORD dwFlags = 0;
        if (SUCCEEDED(dlg->GetOptions(&dwFlags)))
        {
            dlg->SetOptions(dwFlags | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST
                            | FOS_ALLOWMULTISELECT | FOS_NOCHANGEDIR);
        }

        FilterStorage filterStorage;
        applyCommonOptions(dlg.get(), options, false, filterStorage);

        HWND owner = static_cast<HWND>(options.ownerWindow);
        if (FAILED(dlg->Show(owner)))
        {
            return results;
        }

        ScopedComPtr<IShellItemArray> items;
        if (FAILED(dlg->GetResults(items.put())) || !items)
        {
            return results;
        }

        DWORD count = 0;
        if (FAILED(items->GetCount(&count)) || count == 0)
        {
            return results;
        }

        results.reserve(static_cast<size_t>(count));
        for (DWORD i = 0; i < count; ++i)
        {
            ScopedComPtr<IShellItem> item;
            if (SUCCEEDED(items->GetItemAt(i, item.put())) && item)
            {
                String path = extractShellItemPath(item.get());
                if (!path.empty())
                {
                    results.push_back(std::move(path));
                }
            }
        }

        return results;
    }

    //--------------------------------------------------------------------------

    String Win32FileDialog::saveFile(const FileDialogOptions &options)
    {
        ScopedComInit com;
        ScopedCwdGuard cwdGuard;

        ScopedComPtr<::IFileSaveDialog> dlg;
        if (FAILED(::CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(dlg.put()))) || !dlg)
        {
            return String();
        }

        DWORD dwFlags = 0;
        if (SUCCEEDED(dlg->GetOptions(&dwFlags)))
        {
            dlg->SetOptions(dwFlags | FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
        }

        FilterStorage filterStorage;
        applyCommonOptions(dlg.get(), options, false, filterStorage);

        HWND owner = static_cast<HWND>(options.ownerWindow);
        if (FAILED(dlg->Show(owner)))
        {
            return String();
        }

        ScopedComPtr<IShellItem> item;
        if (FAILED(dlg->GetResult(item.put())) || !item)
        {
            return String();
        }

        return extractShellItemPath(item.get());
    }

    //--------------------------------------------------------------------------

    String Win32FileDialog::openFolder(const FileDialogOptions &options)
    {
        ScopedComInit com;
        ScopedCwdGuard cwdGuard;

        ScopedComPtr<::IFileOpenDialog> dlg;
        if (FAILED(::CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(dlg.put()))) || !dlg)
        {
            return String();
        }

        DWORD dwFlags = 0;
        if (SUCCEEDED(dlg->GetOptions(&dwFlags)))
        {
            dlg->SetOptions(dwFlags | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
        }

        FilterStorage filterStorage;
        applyCommonOptions(dlg.get(), options, true, filterStorage);

        HWND owner = static_cast<HWND>(options.ownerWindow);
        if (FAILED(dlg->Show(owner)))
        {
            return String();
        }

        ScopedComPtr<IShellItem> item;
        if (FAILED(dlg->GetResult(item.put())) || !item)
        {
            return String();
        }

        return extractShellItemPath(item.get());
    }

    //--------------------------------------------------------------------------
}
