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


#pragma once


#include "ImWidget.h"


namespace Tiny3D
{
    /**
     * \brief 系统文件与文件夹选择对话框
     * \remarks 仅 Windows 有实现；macOS 与 Linux 分支为空，调用后返回空字符串
     */
    class TINYIMGUI_API ImOpenFileDialog
    {
    public:
        /**
         * \brief 弹出选择文件夹对话框
         * \return 用户确认时返回经 UnicodeToUTF8 转换的文件夹路径；取消、创建或显示失败，以及非 Windows 平台，返回空字符串
         * \remarks Windows 上使用 IFileDialog，并设置 FOS_PICKFOLDERS，所有者窗口为 NULL
         */
        static String openExplorerFolderDialog();

        /**
         * \brief 弹出选择已存在文件的对话框
         * \param [in] filter : 原样写入 OPENFILENAME::lpstrFilter，可以为 nullptr；默认过滤所有文件
         * \return 用户确认时返回对话框写入的路径缓冲；取消、失败或非 Windows 平台返回空字符串
         * \remarks Windows 上使用 GetOpenFileName，路径缓冲 260 字节，标志为 OFN_PATHMUSTEXIST 与 OFN_FILEMUSTEXIST，所有者窗口与初始目录均为空
         */
        static String openExplorerFileDialog(const char *filter = "All Files (*.*)\0*.*\0");
    };
}
