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

#ifndef __T3D_SHADER_MANAGER_H__
#define __T3D_SHADER_MANAGER_H__


#include "Resource/T3DResourceManager.h"


namespace Tiny3D
{
    /**
     * \brief Shader 资源管理器：按名称创建、按文件名或 UUID 加载，以及保存
     */
    class T3D_ENGINE_API ShaderManager
        : public Singleton<ShaderManager>
        , public ResourceManager
    {
    public:
        /**
         * \brief 创建 ShaderManager 实例
         * \return 新建的 ShaderManager 智能指针
         */
        static ShaderManagerPtr create();

        /**
         * \brief 创建 Shader，并交给 ResourceManager::createResource 登记
         * \param [in] name : 着色器名称；createResource 先按该名称查找缓存
         * \return 名称已在查找表中时返回已有资源的 ShaderPtr。新建、缓存插入或 onCreate 失败时返回 nullptr
         * \note 成功新建时调用 Resource::onCreate。compile 由 Shader::onLoad 执行
         */
        ShaderPtr createShader(const String &name);

#if defined (T3D_EDITOR)
        /**
         * \brief 创建 Shader，并在编辑器构建中把指定 UUID 写入新资源
         * \param [in] name : 着色器名称；createResource 先按该名称查找缓存
         * \param [in] uuid : 传给 newResource，由其写入 RTTR 属性 "UUID"
         * \return 名称已在查找表中时返回已有 ShaderPtr。新建、缓存插入或 onCreate 失败时返回 nullptr
         */
        ShaderPtr createShader(const String &name, const UUID &uuid);
#endif

        /**
         * \brief 按文件名加载 Shader
         * \param [in] archive : 来源档案，传给 ResourceManager::load
         * \param [in] filename : 着色器文件名；已在查找表中时 load 直接返回已有实例
         * \return load 结果的 ShaderPtr；load 返回 nullptr 时结果为 nullptr
         * \note 首次加载成功时 ResourceManager::load 会调用 Shader::onLoad，其中会 compile。缓存命中不再调用 onLoad
         */
        ShaderPtr loadShader(Archive *archive, const String &filename);

        /**
         * \brief 按 UUID 加载 Shader
         * \param [in] archive : 来源档案，传给 ResourceManager::load
         * \param [in] uuid : 资源 UUID；已在缓存中时 load 直接返回已有实例
         * \return load 结果的 ShaderPtr；load 返回 nullptr 时结果为 nullptr
         * \note 首次加载成功时 ResourceManager::load 会调用 Shader::onLoad，其中会 compile。缓存命中不再调用 onLoad
         */
        ShaderPtr loadShader(Archive *archive, const UUID &uuid);

        /**
         * \brief 把 Shader 保存到指定文件名
         * \param [in] archive : 目标档案
         * \param [in] filename : 保存文件名
         * \param [in] shader : 要保存的 Shader
         * \return ResourceManager::save 的结果。archive、shader 为空或 filename 为空时该实现返回 T3D_ERR_INVALID_PARAM
         */
        TResult saveShader(Archive *archive, const String &filename, Shader *shader);

        /**
         * \brief 按 Shader 自身的 UUID 写入档案
         * \param [in] archive : 目标档案
         * \param [in] shader : 要保存的 Shader，其 UUID 作为写入键
         * \return ResourceManager::save 的结果。archive 或 shader 为空时该实现返回 T3D_ERR_INVALID_PARAM
         */
        TResult saveShader(Archive *archive, Shader *shader);

    protected:
        /**
         * \brief 创建 Shader 资源
         * \param [in] name : 着色器名称
         * \param [in] argc : T3D_EDITOR 且值为 1 时从 args 读取 UUID；其它情况不读取 args
         * \param [in] args : T3D_EDITOR 且 argc 为 1 时，首个参数为 UUID*，解引用后写入 RTTR 属性 "UUID"，并断言写入成功
         * \return Shader::create(name) 的结果
         */
        ResourcePtr newResource(const String &name, int32_t argc, va_list args) override;

        /**
         * \brief 从数据流反序列化 Shader
         * \param [in] name : 未使用
         * \param [in,out] stream : 输入数据流，转给 loadResource(DataStream &)
         * \return loadResource(stream) 的结果
         */
        ResourcePtr loadResource(const String &name, DataStream &stream) override;

        /**
         * \brief 从数据流反序列化 Shader
         * \param [in,out] stream : 输入数据流
         * \return T3D_SERIALIZER_MGR.deserialize<Shader> 的返回值
         */
        ResourcePtr loadResource(DataStream &stream) override;

        /**
         * \brief 把 Shader 序列化到数据流
         * \param [in,out] stream : 输出数据流
         * \param [in] res : 先断言 getType() 为 Type::kShader，再按 Shader 序列化，不可为 nullptr
         * \return T3D_SERIALIZER_MGR.serialize 的返回值
         */
        TResult saveResource(DataStream &stream, Resource *res) override;
    };

    #define T3D_SHADER_MGR    (ShaderManager::getInstance()) 

    T3D_EXTERN_SINGLETON(ShaderManager)
}


#endif    /*__T3D_SHADER_MANAGER_H__*/
