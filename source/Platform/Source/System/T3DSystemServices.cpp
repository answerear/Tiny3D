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

#include "System/T3DSystemServices.h"
#include "Adapter/T3DSystemServicesInterface.h"
#include "Adapter/T3DFactoryInterface.h"
#include "IO/T3DDir.h"
#include "T3DPlatform.h"
#include "T3DPlatformErrorDef.h"


namespace Tiny3D
{
    namespace
    {
        bool startsWithIgnoreCase(const String &text, const char *prefix, size_t prefixLen)
        {
            if (text.size() < prefixLen)
            {
                return false;
            }

            for (size_t i = 0; i < prefixLen; ++i)
            {
                char c = text[i];
                if (c >= 'A' && c <= 'Z')
                {
                    c = static_cast<char>(c - 'A' + 'a');
                }
                if (c != prefix[i])
                {
                    return false;
                }
            }

            return true;
        }

        bool isValidHttpUrl(const String &url)
        {
            if (url.empty())
            {
                return false;
            }

            size_t schemeLen = 0;
            if (startsWithIgnoreCase(url, "http://", 7))
            {
                schemeLen = 7;
            }
            else if (startsWithIgnoreCase(url, "https://", 8))
            {
                schemeLen = 8;
            }
            else
            {
                return false;
            }

            if (url.size() <= schemeLen)
            {
                return false;
            }

            for (size_t i = 0; i < url.size(); ++i)
            {
                const unsigned char ch = static_cast<unsigned char>(url[i]);
                if (ch < 0x20 || ch == 0x7F)
                {
                    return false;
                }
            }

            return true;
        }
    }

    //--------------------------------------------------------------------------

    SystemServices::SystemServices()
        : mImpl(nullptr)
    {
        mImpl = T3D_PLATFORM_FACTORY.createPlatformSystemServices();
    }

    //--------------------------------------------------------------------------

    SystemServices::~SystemServices()
    {
        T3D_SAFE_DELETE(mImpl);
    }

    //--------------------------------------------------------------------------

    TResult SystemServices::openUrl(const String &url)
    {
        if (mImpl == nullptr)
        {
            return T3D_ERR_NOT_SUPPORT;
        }

        if (!isValidHttpUrl(url))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        return mImpl->openUrl(url);
    }

    //--------------------------------------------------------------------------

    TResult SystemServices::openFile(const String &path)
    {
        if (mImpl == nullptr)
        {
            return T3D_ERR_NOT_SUPPORT;
        }

        if (path.empty())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (!Dir::exists(path))
        {
            return T3D_ERR_FILE_NOT_EXIST;
        }

        return mImpl->openFile(path);
    }

    //--------------------------------------------------------------------------

    TResult SystemServices::revealInFileManager(const String &path)
    {
        if (mImpl == nullptr)
        {
            return T3D_ERR_NOT_SUPPORT;
        }

        if (path.empty())
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (!Dir::exists(path))
        {
            return T3D_ERR_FILE_NOT_EXIST;
        }

        return mImpl->revealInFileManager(path);
    }

    //--------------------------------------------------------------------------

    T3D_INSTANTIATE_SINGLETON(SystemServices)
}
