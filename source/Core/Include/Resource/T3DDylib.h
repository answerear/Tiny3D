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


#ifndef __T3D_DYLIB_H__
#define __T3D_DYLIB_H__


#include "Resource/T3DResource.h"


namespace Tiny3D
{
    /**
     * \brief 用 SharedLibrary 打开的动态库资源；create 本身不打开文件
     */
    class T3D_ENGINE_API Dylib : public Resource
    {
    public:
        /**
         * \brief 构造 Dylib 并生成新的 UUID
         * \param [in] name : 逻辑名，onLoad 时交给 SharedLibrary::makeFileName
         * \param [in] searchPath : 存入 mSearchPath；为空则留到 onLoad 再决定目录
         * \return 新建的 Dylib 智能指针，此时库尚未打开
         */
        static DylibPtr create(const String &name, const String &searchPath = "");

        /// 析构函数体为空
        ~Dylib() override;

        /// 把 mSearchPath 设为 path；已打开的库不会因此重开
        void setSearchPath(const String &path) { mSearchPath = path; }

        /// 返回 mSearchPath，可能为空串
        const String &getSearchPath() const { return mSearchPath; }

        /**
         * \brief 返回资源类型
         * \return Type::kDylib
         */
        Type getType() const override;

        /**
         * \brief 转调 mLib.getSymbol
         * \param [in] name : 符号名
         * \return 库未打开或符号不存在时返回 nullptr，否则返回符号地址
         */
        virtual void *getSymbol(const String &name) const;

    protected:
        /**
         * \brief 保存名称和搜索目录，并把 mUUID 设为 UUID::generate()
         * \param [in] name : 传入 Resource 的名称
         * \param [in] searchPath : 写入 mSearchPath
         */
        Dylib(const String &name, const String &searchPath = "");

        /**
         * \brief 用相同名称和 mSearchPath 新建 Dylib，再 cloneProperties(this)
         * \return 新 Dylib 智能指针
         * \remarks 不调用 onLoad，因此不会打开库文件。cloneProperties 会再生成 UUID，并复制状态等基类字段
         */
        ResourcePtr clone() const override;

        /**
         * \brief 按平台拼出文件名并打开动态库
         * \param [in] archive : 只在打开成功后传给 Resource::onLoad，不参与拼路径
         * \return 打开失败返回 T3D_ERR_PLG_LOAD_FAILED，并把状态设为 kUnloaded；
         *         打开成功则返回 Resource::onLoad 的结果（基类返回 T3D_OK，状态为 kLoaded）
         * \remarks 文件名来自 SharedLibrary::makeFileName(mName)。
         *          T3D_OS_ANDROID 下只用该文件名。
         *          其他平台用目录加分隔符再加文件名：mSearchPath 为空时目录取 Agent::getInstance().getPluginsPath()
         */
        TResult onLoad(Archive *archive) override;

        /**
         * \brief 已加载时关闭动态库，再转调 Resource::onUnload
         * \return 基类结果；基类将状态设为 kUnloaded 并返回 T3D_OK
         * \remarks 仅 getState() 为 kLoaded 时调用 mLib.close()
         */
        TResult onUnload() override;
     
    protected:
        /// 平台动态库对象，构造时未打开
        SharedLibrary   mLib;
        /// onLoad 使用的目录；空串表示改用 Agent 插件目录（Android 除外）
        String  mSearchPath;
    };
}


#endif  /*__T3D_DYLIB_H__*/
