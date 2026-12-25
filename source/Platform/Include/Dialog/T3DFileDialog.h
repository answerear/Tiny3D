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

#ifndef __T3D_FILE_DIALOG_H__
#define __T3D_FILE_DIALOG_H__

#include "T3DSingleton.h"
#include "T3DPlatformPrerequisites.h"
#include "Adapter/T3DFileDialogInterface.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 平台无关的系统文件/文件夹对话框单例
     */
    class T3D_PLATFORM_API FileDialog : public Allocator, public Singleton<FileDialog>
    {
    public:
        /**
         * \brief 构造并向平台工厂请求 IPlatformFileDialog 适配器实例
         */
        FileDialog();

        /**
         * \brief 析构并释放平台适配器实例
         */
        virtual ~FileDialog();

        /**
         * \brief 当前平台是否已提供系统文件对话框适配器
         * \return mImpl 非空返回 true，否则返回 false
         */
        bool isSupported() const { return mImpl != nullptr; }

        /**
         * \brief 选择单个已存在的文件
         * \param [in] options : 对话框配置选项
         * \return 规范化后的 UTF-8 路径；不支持、取消或失败返回空串
         */
        String openFile(const FileDialogOptions &options = {});

        /**
         * \brief 选择一个或多个已存在的文件
         * \param [in] options : 对话框配置选项
         * \return 规范化后的 UTF-8 路径数组；不支持、取消或失败返回空数组
         */
        TArray<String> openFiles(const FileDialogOptions &options = {});

        /**
         * \brief 选择保存文件路径
         * \param [in] options : 对话框配置选项
         * \return 规范化后的 UTF-8 路径；不支持、取消或失败返回空串
         */
        String saveFile(const FileDialogOptions &options = {});

        /**
         * \brief 选择文件夹路径
         * \param [in] options : 对话框配置选项
         * \return 规范化后的 UTF-8 路径；不支持、取消或失败返回空串
         */
        String openFolder(const FileDialogOptions &options = {});

    protected:
        IPlatformFileDialog *mImpl {nullptr};
    };

    #define T3D_FILE_DIALOG     (Tiny3D::FileDialog::getInstance())

    T3D_EXTERN_SINGLETON(FileDialog)
}


#endif  /*__T3D_FILE_DIALOG_H__*/
