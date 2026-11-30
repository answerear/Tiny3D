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

#ifndef __T3D_MATERIAL_MANAGER_H__
#define __T3D_MATERIAL_MANAGER_H__


#include "Resource/T3DResourceManager.h"


namespace Tiny3D
{
    /**
     * \brief Material 资源管理器：按名称创建、按文件名或 UUID 加载，以及保存
     */
    class T3D_ENGINE_API MaterialManager
        : public Singleton<MaterialManager>
        , public ResourceManager
    {
    public:
        /**
         * \brief 创建 MaterialManager 实例
         * \return 新建的 MaterialManager 智能指针
         */
        static MaterialManagerPtr create();

        /**
         * \brief 创建绑定 Shader 的 Material，并交给 ResourceManager::createResource 登记
         * \param [in] name : 材质名称；createResource 先按该名称查找缓存
         * \param [in] shader : 关联 Shader，传入 newResource 后会被解引用，不可为 nullptr
         * \param [in] uuid : 仅 T3D_EDITOR 下随创建传入。非 INVALID 时由 applyCreationUUID 写入新资源；非编辑器构建忽略此参数
         * \return 名称已在查找表中时返回已有资源的 MaterialPtr。新建、缓存插入或 onCreate 失败时返回 nullptr
         */
        MaterialPtr createMaterial(const String &name, Shader *shader, const UUID &uuid = UUID::INVALID);

        /**
         * \brief 按文件名加载 Material
         * \param [in] archive : 来源档案，传给 ResourceManager::load
         * \param [in] filename : 材质文件名；已在查找表中时 load 直接返回已有实例
         * \return load 结果的 MaterialPtr；load 返回 nullptr 时结果为 nullptr
         */
        MaterialPtr loadMaterial(Archive *archive, const String &filename);

        /**
         * \brief 按 UUID 加载 Material
         * \param [in] archive : 来源档案，传给 ResourceManager::load
         * \param [in] uuid : 资源 UUID；已在缓存中时 load 直接返回已有实例
         * \return load 结果的 MaterialPtr；load 返回 nullptr 时结果为 nullptr
         */
        MaterialPtr loadMaterial(Archive *archive, const UUID &uuid);

        /**
         * \brief 把 Material 保存到指定文件名
         * \param [in] archive : 目标档案
         * \param [in] filename : 保存文件名
         * \param [in] material : 要保存的 Material
         * \return ResourceManager::save 的结果。archive、material 为空或 filename 为空时该实现返回 T3D_ERR_INVALID_PARAM
         */
        TResult saveMaterial(Archive *archive, const String &filename, Material *material);

        /**
         * \brief 按 Material 自身的 UUID 写入档案
         * \param [in] archive : 目标档案
         * \param [in] material : 要保存的 Material，其 UUID 作为写入键
         * \return ResourceManager::save 的结果。archive 或 material 为空时该实现返回 T3D_ERR_INVALID_PARAM
         */
        TResult saveMaterial(Archive *archive, Material *material);

    protected:
        /**
         * \brief 创建绑定 Shader 的 Material
         * \param [in] name : 材质名称
         * \param [in] argc : 可变参数个数，断言必须为 1 或 2
         * \param [in] args : 第 1 个参数为 Shader*。T3D_EDITOR 且 argc 为 2 时，第 2 个参数为 const UUID*；指针非空且值非 INVALID 时写入新资源
         * \return Material::create(name, shader) 的结果
         */
        ResourcePtr newResource(const String &name, int32_t argc, va_list args) override;

        /**
         * \brief 从数据流反序列化 Material
         * \param [in] name : 未使用
         * \param [in,out] stream : 输入数据流，转给 loadResource(DataStream &)
         * \return loadResource(stream) 的结果
         */
        ResourcePtr loadResource(const String &name, DataStream &stream) override;

        /**
         * \brief 从数据流反序列化 Material
         * \param [in,out] stream : 输入数据流
         * \return T3D_SERIALIZER_MGR.deserialize<Material> 的返回值
         */
        ResourcePtr loadResource(DataStream &stream) override;

        /**
         * \brief 把 Material 序列化到数据流
         * \param [in,out] stream : 输出数据流
         * \param [in] res : 按 Material 静态转换后序列化，不可为 nullptr
         * \return T3D_SERIALIZER_MGR.serialize 的返回值
         */
        TResult saveResource(DataStream &stream, Resource *res) override;
    };

    #define T3D_MATERIAL_MGR    (MaterialManager::getInstance()) 

    T3D_EXTERN_SINGLETON(MaterialManager)
}


#endif    /*__T3D_MATERIAL_MANAGER_H__*/
