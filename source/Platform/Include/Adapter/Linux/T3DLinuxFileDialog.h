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

#ifndef __T3D_LINUX_FILE_DIALOG_H__
#define __T3D_LINUX_FILE_DIALOG_H__

#include "Adapter/T3DFileDialogInterface.h"
#include "T3DNoncopyable.h"


namespace Tiny3D
{
    /**
     * \brief Linux 平台系统文件/文件夹对话框适配器（运行时探测 zenity / kdialog）
     */
    class LinuxFileDialog : public IPlatformFileDialog, public Noncopyable
    {
    public:
        LinuxFileDialog() = default;
        ~LinuxFileDialog() override = default;

        String openFile(const FileDialogOptions &options) override;
        TArray<String> openFiles(const FileDialogOptions &options) override;
        String saveFile(const FileDialogOptions &options) override;
        String openFolder(const FileDialogOptions &options) override;
    };
}


#endif  /*__T3D_LINUX_FILE_DIALOG_H__*/
