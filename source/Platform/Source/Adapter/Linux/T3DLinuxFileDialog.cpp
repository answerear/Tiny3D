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

#include "Adapter/Linux/T3DLinuxFileDialog.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    String LinuxFileDialog::openFile(const FileDialogOptions &options)
    {
        // TODO(Linux): 优先通过受控 Process 调用 zenity，缺失时回退 kdialog 实现
        (void)options;
        return String();
    }

    //--------------------------------------------------------------------------

    TArray<String> LinuxFileDialog::openFiles(const FileDialogOptions &options)
    {
        // TODO(Linux): 优先通过受控 Process 调用 zenity --multiple，缺失时回退 kdialog 实现
        (void)options;
        return TArray<String>();
    }

    //--------------------------------------------------------------------------

    String LinuxFileDialog::saveFile(const FileDialogOptions &options)
    {
        // TODO(Linux): 优先通过受控 Process 调用 zenity --save（含 defaultExt 补全），缺失时回退 kdialog 实现
        (void)options;
        return String();
    }

    //--------------------------------------------------------------------------

    String LinuxFileDialog::openFolder(const FileDialogOptions &options)
    {
        // TODO(Linux): 优先通过受控 Process 调用 zenity --directory，缺失时回退 kdialog 实现
        (void)options;
        return String();
    }

    //--------------------------------------------------------------------------
}
