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

#ifndef __T3D_ANDROID_ASSET_MANAGER_H__
#define __T3D_ANDROID_ASSET_MANAGER_H__


#include "Adapter/T3DZipAssetManagerInterface.h"


namespace Tiny3D
{
    /**
     * \brief 持有进程内唯一的 AAssetManager，并把 assets 目录拷到文件系统
     */
    class AndroidAssetManager : public IZipAssetManager
    {
    public:
        /**
         * \brief 构造，函数体为空
         */
        AndroidAssetManager();

        /**
         * \brief 析构，函数体为空
         */
        ~AndroidAssetManager() override;

        /**
         * \brief 返回 setNativeAssetManager 保存的原生指针
         * \return 未设置时为 nullptr
         */
        void* getNativeHandle() const override;

        /**
         * \brief 把 asset 目录下的文件拷到目标目录（不递归子目录）
         * \param [in] assetSubDir : 传给 AAssetManager_openDir 的 assets 相对目录
         * \param [in] destDir : 目标目录；先 mkdir(destDir, 0755)，不检查 mkdir 结果
         * \return 原生管理器为空或打不开该 asset 目录时返回 false；目录打开后返回 true
         * \note 单个文件打开、创建或写入失败则跳过该文件。目标文件已存在且大小等于 asset 长度时跳过。
         *       拷贝使用 AASSET_MODE_STREAMING，每次最多读 64KB。
         */
        bool extractToPath(const String &assetSubDir, const String &destDir) override;

        /**
         * \brief 保存 JNI 传入的 AAssetManager 指针
         * \param [in] mgr : 原生 AAssetManager；允许为 nullptr，直接写入静态指针
         */
        static void setNativeAssetManager(void *mgr);

    private:
        static void *sNativeAssetManager;
    };
}


#endif  /*__T3D_ANDROID_ASSET_MANAGER_H__*/
