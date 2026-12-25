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


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    String Win32FileDialog::openFile(const FileDialogOptions &options)
    {
        // TODO(Win32): 使用 COM ::IFileOpenDialog（含 FOS_NOCHANGEDIR）实现
        (void)options;
        return String();
    }

    //--------------------------------------------------------------------------

    TArray<String> Win32FileDialog::openFiles(const FileDialogOptions &options)
    {
        // TODO(Win32): 使用 COM ::IFileOpenDialog（含 FOS_ALLOWMULTISELECT | FOS_NOCHANGEDIR）实现
        (void)options;
        return TArray<String>();
    }

    //--------------------------------------------------------------------------

    String Win32FileDialog::saveFile(const FileDialogOptions &options)
    {
        // TODO(Win32): 使用 COM ::IFileSaveDialog（含 FOS_OVERWRITEPROMPT | FOS_NOCHANGEDIR）实现
        (void)options;
        return String();
    }

    //--------------------------------------------------------------------------

    String Win32FileDialog::openFolder(const FileDialogOptions &options)
    {
        // TODO(Win32): 使用 COM ::IFileOpenDialog（含 FOS_PICKFOLDERS | FOS_NOCHANGEDIR）实现
        (void)options;
        return String();
    }

    //--------------------------------------------------------------------------
}
