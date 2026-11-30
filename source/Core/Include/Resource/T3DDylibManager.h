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


#ifndef __T3D_DYLIB_MANAGER_H__
#define __T3D_DYLIB_MANAGER_H__


#include "T3DPrerequisites.h"
#include "Resource/T3DResourceManager.h"


namespace Tiny3D
{
    /**
     * \brief Dylib 的单例资源管理器；加载走 ResourceManager::load，打开文件发生在 Dylib::onLoad
     */
    class T3D_ENGINE_API DylibManager 
        : public Singleton<DylibManager>
        , public ResourceManager
    {
    public:
        /**
         * \brief 构造 DylibManager
         * \return 新建的 DylibManager 智能指针
         */
        static DylibManagerPtr create();

        /// 默认析构
        ~DylibManager() override = default;

        /**
         * \brief 按名称加载动态库，返回前清空 mPendingSearchPath
         * \param [in] name : 传给 ResourceManager::load 的名称缓存键
         * \param [in] searchPath : 先写入 mPendingSearchPath，供本次新建 Dylib 使用
         * \return load(nullptr, name) 转成的 DylibPtr
         * \remarks 名称已缓存时直接返回已有实例，不再使用本次 searchPath。
         *          未命中时由 loadResource 构造 Dylib，再由 ResourceManager::load 调用 onLoad；
         *          打开失败时 load 返回 nullptr
         */
        DylibPtr loadDylib(const String &name, const String &searchPath = "");

        /**
         * \brief 转调 ResourceManager::unload
         * \param [in] dylib : 按值传给 unload
         * \return dylib 为空时返回 T3D_ERR_RES_INVALID_OBJECT；onUnload 失败时返回其错误码；
         *         成功返回 T3D_OK 并从缓存移除
         */
        TResult unloadDylib(DylibPtr dylib);

    protected:
        /// 默认构造
        DylibManager() = default;

        /**
         * \brief 用当前 mPendingSearchPath 创建 Dylib
         * \param [in] name : 传给 Dylib::create
         * \param [in] argc : 未使用
         * \param [in] args : 未使用
         * \return Dylib::create(name, mPendingSearchPath)，此时尚未打开库
         */
        ResourcePtr newResource(const String &name, int32_t argc, va_list args) override;

        /**
         * \brief 忽略档案，转调 loadResource(name, stream)
         * \param [in] archive : 未使用
         * \param [in] filename : 作为名称传给下一重载
         * \return 一个空 MemoryDataStream 上的 loadResource 结果
         */
        ResourcePtr loadResource(Archive *archive, const String &filename) override;
        
        /**
         * \brief 按名称和当前搜索目录构造 Dylib，不读流、不打开库
         * \param [in] filename : 传给 Dylib::create 的名称
         * \param [in,out] stream : 未使用
         * \return Dylib::create(filename, mPendingSearchPath)
         */
        ResourcePtr loadResource(const String &filename, DataStream &stream) override;

        /**
         * \brief 不支持把 Dylib 写入数据流
         * \param [in,out] stream : 未使用
         * \param [in] res : 未使用
         * \return 返回 T3D_ERR_NOT_IMPLEMENT
         * \remarks 返回前执行 T3D_ASSERT(false)。T3D_DEBUG 下 assert 中断后到不了 return；非调试构建该宏为空
         */
        TResult saveResource(DataStream &stream, Resource *res) override;

    private:
        /// loadDylib 在调用 load 之前写入、返回前清空，供 newResource / loadResource 读取
        String  mPendingSearchPath;
    };

    #define T3D_DYLIB_MGR   (DylibManager::getInstance())

    T3D_EXTERN_SINGLETON(DylibManager)
}


#endif  /*__T3D_DYLIB_MANAGER_H__*/
