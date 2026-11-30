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

#ifndef __T3D_PREFAB_MANAGER_H__
#define __T3D_PREFAB_MANAGER_H__


#include "Resource/T3DResourceManager.h"


namespace Tiny3D
{
    /**
     * \brief Prefab 的单例资源管理器：创建、按名或 UUID 加载，以及保存
     */
    class T3D_ENGINE_API PrefabManager
        : public Singleton<PrefabManager>
        , public ResourceManager
    {
    public:
        /**
         * \brief 构造 PrefabManager
         * \return 新建的 PrefabManager 智能指针
         */
        static PrefabManagerPtr create();

        /**
         * \brief 经 createResource 取得 Prefab，并在 root 非空时设为根
         * \param [in] name : 资源名，同时作为名称缓存键
         * \param [in] root : 为 nullptr 时不调用 setRootGameObject
         * \return 名称已缓存时返回已有实例（root 非空仍会 setRootGameObject）；
         *         新建、入缓存或 onCreate 失败时返回 nullptr
         */
        PrefabPtr createPrefab(const String &name, GameObjectPtr root = nullptr);

        /**
         * \brief 把 ResourceManager::load 的结果转成 PrefabPtr
         * \param [in] archive : 未命中缓存时用于 archive->read；本函数未判空
         * \param [in] name : 名称缓存键，也是档案中的读取名
         * \return 已缓存或加载成功返回 Prefab；读档、反序列化、入缓存或 onLoad 失败时返回 nullptr
         */
        PrefabPtr loadPrefab(Archive *archive, const String &name);

        /**
         * \brief 按 prefab 的 UUID 保存，成功后再 ensureCached
         * \param [in] archive : 为 nullptr 时 save 返回 T3D_ERR_INVALID_PARAM
         * \param [in] prefab : 为 nullptr 时 save 返回 T3D_ERR_INVALID_PARAM
         * \return save 的结果；只有成功才写入 UUID 缓存
         */
        TResult savePrefab(Archive *archive, Prefab *prefab);

        /**
         * \brief 按 filename 保存，成功后再 ensureCached
         * \param [in] archive : 为 nullptr 时 save 返回 T3D_ERR_INVALID_PARAM
         * \param [in] filename : 为空时 save 返回 T3D_ERR_INVALID_PARAM；成功后会设为资源文件名
         * \param [in] prefab : 为 nullptr 时 save 返回 T3D_ERR_INVALID_PARAM
         * \return save 的结果；只有成功才写入 UUID 缓存
         */
        TResult savePrefab(Archive *archive, const String &filename, Prefab *prefab);

        /**
         * \brief 把 ResourceManager::load 的结果转成 PrefabPtr
         * \param [in] archive : 未命中缓存时用于 archive->read；本函数未判空
         * \param [in] uuid : UUID 缓存键
         * \return 已缓存或加载成功返回 Prefab；读档、反序列化、入缓存或 onLoad 失败时返回 nullptr
         */
        PrefabPtr loadPrefab(Archive *archive, const UUID &uuid);

    protected:
        /**
         * \brief 创建未设根节点的 Prefab
         * \param [in] name : 传给 Prefab::create
         * \param [in] argc : 未使用
         * \param [in] args : 未使用
         * \return Prefab::create(name)
         */
        ResourcePtr newResource(const String &name, int32_t argc, va_list args) override;

        /**
         * \brief 忽略 name，转调 loadResource(stream)
         * \param [in] name : 未使用
         * \param [in,out] stream : 原样传给另一重载
         * \return loadResource(stream) 的结果
         */
        ResourcePtr loadResource(const String &name, DataStream &stream) override;

        /**
         * \brief 从数据流反序列化 Prefab
         * \param [in,out] stream : 交给 T3D_SERIALIZER_MGR.deserialize<Prefab>
         * \return 反序列化失败或类型不匹配时返回 nullptr，否则返回堆上的 Prefab
         */
        ResourcePtr loadResource(DataStream &stream) override;
        
        /**
         * \brief 把 Prefab 序列化到数据流
         * \param [in,out] stream : 交给 T3D_SERIALIZER_MGR.serialize
         * \param [in] res : 静态转换为 Prefab*；未判空，也不检查类型
         * \return serialize 的结果
         */
        TResult saveResource(DataStream &stream, Resource *res) override;

        /**
         * \brief UUID 缓存中还没有该对象时 insertCache
         * \param [in] prefab : 为 nullptr，或 lookup(uuid) 已有对象时直接返回
         */
        void ensureCached(Prefab *prefab);
    };

    #define T3D_PREFAB_MGR    (PrefabManager::getInstance()) 

    T3D_EXTERN_SINGLETON(PrefabManager)
}


#endif    /*__T3D_PREFAB_MANAGER_H__*/
