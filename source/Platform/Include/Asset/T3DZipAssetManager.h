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

#ifndef __T3D_ZIP_ASSET_MANAGER_H__
#define __T3D_ZIP_ASSET_MANAGER_H__


#include "T3DSingleton.h"
#include "T3DPlatformPrerequisites.h"
#include "Memory/T3DMemory.h"


namespace Tiny3D
{
    class IZipAssetManager;

    /**
     * \brief 单例门面，持有平台 IZipAssetManager 并转发打包资源访问
     */
    class T3D_PLATFORM_API ZipAssetManager : public Allocator, public Singleton<ZipAssetManager>
    {
    public:
        /**
         * \brief 调用 T3D_PLATFORM_FACTORY.createPlatformZipAssetManager()，把返回指针存入 mImpl
         * \remarks Windows 返回 Win32AssetManager，Android 返回 AndroidAssetManager，macOS 返回 OSXAssetManager；Linux 与 iOS 返回 nullptr。
         */
        ZipAssetManager();

        /**
         * \brief mImpl 非空时 delete 该实现，并把 mImpl 置为 nullptr
         */
        virtual ~ZipAssetManager();

        /**
         * \brief 转给 mImpl->getNativeHandle
         * \return mImpl 为空时返回 nullptr。Android 返回静态保存的原生指针，未写入时为 nullptr；Windows 与 macOS 返回 nullptr
         * \remarks Android 的 JNI 入口把 AAssetManager_fromJava 的结果写入该静态指针。
         */
        void* getNativeHandle() const;

        /**
         * \brief 转给 mImpl->extractToPath；mImpl 为空时不读取参数、不复制文件
         * \param [in] assetSubDir : 包内子目录。mImpl 为空时不读取；Windows 与 macOS 实现忽略该参数
         * \param [in] destDir : 目标目录。mImpl 为空时不读取；Windows 与 macOS 实现忽略该参数
         * \return mImpl 为空，或 Windows、macOS 实现时返回 true。Android 在原生指针为空或打不开该子目录时返回 false，目录打开后返回 true
         * \note Android 只遍历该子目录下的文件名，不进入下级目录。单个文件打不开、无法创建目标文件时跳过；目标已存在且大小等于 asset 长度时也跳过。
         */
        bool extractToPath(const String &assetSubDir, const String &destDir);

    protected:
        IZipAssetManager *mImpl {nullptr};
    };

    #define T3D_ZIP_ASSET_MGR   ZipAssetManager::getInstance()

    T3D_EXTERN_SINGLETON(ZipAssetManager)
}


#endif  /*__T3D_ZIP_ASSET_MANAGER_H__*/
