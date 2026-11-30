/*******************************************************************************
 * This file is part of Tiny3D (Tiny 3D Graphic Rendering Engine)
 * Copyright (C) 2015-2017  Answer Wong
 * For latest info, see https://github.com/asnwerear/Tiny3D
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 ******************************************************************************/

#ifndef __T3D_ANDROID_DIR_H__
#define __T3D_ANDROID_DIR_H__

#include "Adapter/Unix/T3DUnixDir.h"

namespace Tiny3D
{
    /**
     * \brief Android 目录：用 stat 读当前目录项时间，并用 JNI / AAssetManager 访问 APK 与 assets
     */
    class AndroidDir : public UnixDir
    {
    public:
		/**
		 * \brief 构造目录对象，APK 路径标记为未初始化
		 */
		AndroidDir();
        /**
         * \brief 析构，函数体为空
         */
        virtual ~AndroidDir();
		
		/**
		 * \brief 对当前枚举到的目录项调用 stat，成功时返回 st_ctime
		 * \return stat 失败返回 0，成功返回 st_ctime
		 */
		virtual long_t getCreationTime() const override;
		
		/**
		 * \brief 对当前枚举到的目录项调用 stat，成功时返回 st_atime
		 * \return stat 失败返回 0，成功返回 st_atime
		 */
		virtual long_t getLastAccessTime() const override;
		
		/**
		 * \brief 对当前枚举到的目录项调用 stat，成功时返回 st_mtime
		 * \return stat 失败返回 0，成功返回 st_mtime
		 */
		virtual long_t getLastWriteTime() const override;
		
		/**
		 * \brief 由内部存储路径去掉最后一级后拼接 "/cache"
		 * \return SDL_AndroidGetInternalStoragePath() 的父路径加上 "/cache"
		 */
		virtual String getCachePath() const override;
		
		/**
		 * \brief 返回 APK 路径
		 * \return ensureApkPath 之后的 mApkPath；JNI 未取到时为空串
		 */
		virtual String getAppPath() const override;
        
        /**
         * \brief 返回应用可写目录
         * \return SDL_AndroidGetInternalStoragePath() 的路径
         */
        virtual String getWritablePath() const override;

		/**
		 * \brief 由内部存储路径去掉最后一级后拼接 "/lib"
		 * \return SDL_AndroidGetInternalStoragePath() 的父路径加上 "/lib"
		 */
		virtual String getLibraryPath() const override;

		/**
		 * \brief 把逻辑资源路径规范成 assets 相对路径
		 * \param [in] logicalPath : 原始逻辑路径
		 * \return 反斜杠换成 '/'，并去掉前导 "./" 与 '/' 之后的路径
		 */
		virtual String getResourcePath(const String &logicalPath) const override;

		/**
		 * \brief 从 APK assets 读取文件并拷贝到 MemoryDataStream
		 * \param [in] path : 传给 AAssetManager_open 的 assets 相对路径
		 * \return 原生 AAssetManager 为空、打开失败或 AAsset_getBuffer 为空时返回 nullptr；否则返回已拷贝数据的 MemoryDataStream
		 * \note 通过 T3D_ZIP_ASSET_MGR.getNativeHandle() 取 AAssetManager，以 AASSET_MODE_BUFFER 打开。拷贝完成后关闭 AAsset。
		 */
		virtual DataStream *openAsset(const String &path) const override;

	protected:
		/**
		 * \brief 首次调用时通过 JNI Tiny3DGlobal.GetApkPath 填写 mApkPath
		 * \note 尚未初始化时先把 mApkPathInitialized 置为 true 再调用 JNI。JNIEnv 为空、方法找不到、调用抛异常或字符串为空时 mApkPath 保持为空，之后不再重试。
		 */
		void ensureApkPath() const;

    	mutable String	mApkPath;
    	mutable bool	mApkPathInitialized;
    };
}


#endif  /*__T3D_ANDROID_DIR_H__*/
