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

#include "Dialog/T3DFileDialog.h"
#include "Adapter/T3DFactoryInterface.h"
#include "IO/T3DDir.h"
#include "T3DPlatform.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    FileDialog::FileDialog()
        : mImpl(nullptr)
    {
        mImpl = T3D_PLATFORM_FACTORY.createPlatformFileDialog();
    }

    //--------------------------------------------------------------------------

    FileDialog::~FileDialog()
    {
        T3D_SAFE_DELETE(mImpl);
    }

    //--------------------------------------------------------------------------

    String FileDialog::openFile(const FileDialogOptions &options)
    {
        if (mImpl == nullptr)
        {
            return String();
        }

        String path = mImpl->openFile(options);
        return path.empty() ? path : Dir::formatPath(path);
    }

    //--------------------------------------------------------------------------

    TArray<String> FileDialog::openFiles(const FileDialogOptions &options)
    {
        if (mImpl == nullptr)
        {
            return TArray<String>();
        }

        TArray<String> paths = mImpl->openFiles(options);
        for (auto &path : paths)
        {
            if (!path.empty())
            {
                path = Dir::formatPath(path);
            }
        }
        return paths;
    }

    //--------------------------------------------------------------------------

    String FileDialog::saveFile(const FileDialogOptions &options)
    {
        if (mImpl == nullptr)
        {
            return String();
        }

        String path = mImpl->saveFile(options);
        return path.empty() ? path : Dir::formatPath(path);
    }

    //--------------------------------------------------------------------------

    String FileDialog::openFolder(const FileDialogOptions &options)
    {
        if (mImpl == nullptr)
        {
            return String();
        }

        String path = mImpl->openFolder(options);
        return path.empty() ? path : Dir::formatPath(path);
    }

    //--------------------------------------------------------------------------

    T3D_INSTANTIATE_SINGLETON(FileDialog)
}
