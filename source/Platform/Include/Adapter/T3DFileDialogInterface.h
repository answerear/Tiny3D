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

#ifndef __T3D_FILE_DIALOG_INTERFACE_H__
#define __T3D_FILE_DIALOG_INTERFACE_H__

#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "T3DMacro.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 平台无关的文件类型过滤器
     * \example FileDialogFilter{ "Tiny3D Scene", "*.tscene" }
     * \example FileDialogFilter{ "Image Files", "*.png;*.jpg;*.tga;*.hdr" }
     */
    struct FileDialogFilter
    {
        String name    {}; ///< 显示名，如 "Tiny3D Scene"
        String pattern {}; ///< 分号分隔的通配符，如 "*.png;*.jpg" 或 "*.*"
    };

    /**
     * \brief 系统文件 / 文件夹对话框通用配置（所有字段均为 UTF-8）
     */
    struct FileDialogOptions
    {
        String                   title       {}; ///< 对话框标题（空则使用系统默认）
        String                   initialDir  {}; ///< 初始打开目录（UTF-8）
        String                   defaultName {}; ///< 默认文件名（主要用于 saveFile）
        String                   defaultExt  {}; ///< 自动补全的默认扩展名，不含点号，如 "tscene"
        TArray<FileDialogFilter> filters     {}; ///< 过滤器列表（空则默认所有文件）
        void                    *ownerWindow {nullptr}; ///< 可选：父窗口原生句柄（暂可为 nullptr）
    };

    /**
     * \brief 系统文件 / 文件夹对话框平台适配器接口
     */
    class IPlatformFileDialog : public Allocator
    {
        T3D_DECLARE_INTERFACE(IPlatformFileDialog);

    public:
        /**
         * \brief 选择单个已存在的文件
         * \param [in] options : 对话框配置选项
         * \return 选中的文件路径（UTF-8）；取消或失败返回空串
         */
        virtual String openFile(const FileDialogOptions &options) = 0;

        /**
         * \brief 选择一个或多个已存在的文件
         * \param [in] options : 对话框配置选项
         * \return 选中的文件路径数组（UTF-8）；取消或失败返回空数组
         */
        virtual TArray<String> openFiles(const FileDialogOptions &options) = 0;

        /**
         * \brief 选择保存文件路径（含覆盖确认与默认扩展名补全）
         * \param [in] options : 对话框配置选项
         * \return 目标保存文件路径（UTF-8）；取消或失败返回空串
         */
        virtual String saveFile(const FileDialogOptions &options) = 0;

        /**
         * \brief 选择目录
         * \param [in] options : 对话框配置选项
         * \return 选中的目录路径（UTF-8）；取消或失败返回空串
         */
        virtual String openFolder(const FileDialogOptions &options) = 0;
    };
}


#endif  /*__T3D_FILE_DIALOG_INTERFACE_H__*/
