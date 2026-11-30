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

#ifndef __T3D_OSX_ASSET_MANAGER_H__
#define __T3D_OSX_ASSET_MANAGER_H__


#include "Adapter/T3DZipAssetManagerInterface.h"


namespace Tiny3D
{
    /**
     * \brief macOS 打包资源管理器占位；不持有原生句柄，也不复制文件
     */
    class OSXAssetManager : public IZipAssetManager
    {
    public:
        /// 默认构造
        OSXAssetManager() = default;

        /// 默认析构
        ~OSXAssetManager() override = default;

        /**
         * \brief 返回原生资源句柄
         * \return 固定返回 nullptr
         */
        void *getNativeHandle() const override;

        /**
         * \brief 本实现不把资源解压到目标目录
         * \param [in] assetSubDir : 未使用
         * \param [in] destDir : 未使用
         * \return 固定返回 true
         */
        bool extractToPath(const String &assetSubDir, const String &destDir) override;
    };
}


#endif  /*__T3D_OSX_ASSET_MANAGER_H__*/
