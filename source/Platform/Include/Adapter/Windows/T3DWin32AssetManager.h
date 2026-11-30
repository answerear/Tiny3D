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

#ifndef __T3D_WIN32_ASSET_MANAGER_H__
#define __T3D_WIN32_ASSET_MANAGER_H__


#include "Adapter/T3DZipAssetManagerInterface.h"


namespace Tiny3D
{
    /**
     * \brief Windows 平台下的打包资源管理器空桩实现
     * \remarks Windows 资源直接位于本地文件系统，不需要从压缩包中提取，各接口均为空操作实现
     */
    class Win32AssetManager : public IZipAssetManager
    {
    public:
        /// 默认构造
        Win32AssetManager() = default;
        /// 默认析构
        ~Win32AssetManager() override = default;

        /**
         * \brief 获取平台原生资源管理器句柄
         * \return Windows 平台无原生打包资源管理器，固定返回 nullptr
         */
        void* getNativeHandle() const override { return nullptr; }
        /**
         * \brief 提取打包资源中指定子目录到目标路径（Windows 下为空桩实现）
         * \param [in] assetSubDir : 未使用
         * \param [in] destDir : 未使用
         * \return 忽略输入参数，固定返回 true
         */
        bool extractToPath(const String &assetSubDir, const String &destDir) override { return true; }
    };
}


#endif  /*__T3D_WIN32_ASSET_MANAGER_H__*/
