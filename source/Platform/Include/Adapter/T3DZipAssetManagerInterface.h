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

#ifndef __T3D_ZIP_ASSET_MANAGER_INTERFACE_H__
#define __T3D_ZIP_ASSET_MANAGER_INTERFACE_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DType.h"
#include "T3DMacro.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    /**
     * \brief 打包资源的平台接口：取出原生句柄，或把包内子目录提取到文件系统
     */
    class IZipAssetManager : public Allocator
    {
        T3D_DECLARE_INTERFACE(IZipAssetManager);

    public:
        /**
         * \brief 平台原生资源管理器句柄
         * \return Android 返回已设置的 AAssetManager*，未设置时为 nullptr；Windows 与 macOS 的实现返回 nullptr
         */
        virtual void* getNativeHandle() const = 0;

        /**
         * \brief 把包内 assetSubDir 下的文件提取到 destDir
         * \param [in] assetSubDir : 包内子目录
         * \param [in] destDir : 目标目录
         * \return Android 在原生句柄为空或无法打开该子目录时返回 false，否则返回 true（单个文件打不开或写失败会跳过）；
         *         Windows 与 macOS 的实现不复制文件，直接返回 true
         */
        virtual bool extractToPath(const String &assetSubDir, const String &destDir) = 0;
    };
}


#endif  /*__T3D_ZIP_ASSET_MANAGER_INTERFACE_H__*/
