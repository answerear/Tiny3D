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

#ifndef __T3D_MESH_MANAGER_H__
#define __T3D_MESH_MANAGER_H__


#include "Resource/T3DResourceManager.h"


namespace Tiny3D
{
    /**
     * \brief 创建、加载和保存 Mesh 与 SkinnedMesh
     */
    class T3D_ENGINE_API MeshManager
        : public Singleton<MeshManager>
        , public ResourceManager
    {
    public:
        /**
         * \brief 创建 MeshManager 实例
         * \return 新建对象的智能指针
         */
        static MeshManagerPtr create();

        /**
         * \brief 用网格数据创建 Mesh 并纳入本管理器
         * \param [in] name : 资源名称。LUT 已有同名资源时直接返回缓存，本次数据移入局部变量后丢弃
         * \param [in] attributes : 顶点属性，移交给 Mesh::create
         * \param [in] vertices : CPU 顶点数据，移交给 Mesh::create
         * \param [in] strides : 各 stream 顶点跨度，移交给 Mesh::create
         * \param [in] offsets : 各 stream 顶点偏移，移交给 Mesh::create
         * \param [in] submeshes : 子网格，移交给 Mesh::create
         * \param [in] position : 节点平移，默认 Vector3::ZERO
         * \param [in] orientation : 节点旋转，默认 Quaternion::IDENTITY
         * \param [in] scaling : 节点缩放，默认 Vector3::UNIT_SCALE
         * \param [in] meshNodeName : 节点名，默认空字符串
         * \param [in] uuid : 仅 T3D_EDITOR 且不是 UUID::INVALID 时，在入缓存前写到新资源上；其他构建忽略
         * \return 新建或命中缓存的 Mesh。newResource、入缓存或 onCreate 失败时返回 nullptr
         * \remarks 非编辑器构建以 9 个参数调用 createResource，编辑器构建再带上 uuid，共 10 个
         */
        MeshPtr createMesh(const String &name, VertexAttributes &&attributes, Vertices &&vertices, VertexStrides &&strides, VertexOffsets &&offsets, SubMeshes &&submeshes,
            const Vector3 &position = Vector3::ZERO, const Quaternion &orientation = Quaternion::IDENTITY, const Vector3 &scaling = Vector3::UNIT_SCALE,
            const String &meshNodeName = "", const UUID &uuid = UUID::INVALID, bool dynamicVertices = false);
        
        /**
         * \brief 按文件名加载资源并静态转换为 Mesh
         * \param [in] archive : 传给 ResourceManager::load。本函数不检查空指针
         * \param [in] filename : 资源文件名。LUT 已有同名项时直接返回缓存
         * \return load 得到的对象转为 MeshPtr。load 失败时为 nullptr。不检查资源类型
         */
        MeshPtr loadMesh(Archive *archive, const String &filename);

        /**
         * \brief 按 UUID 加载资源并静态转换为 Mesh
         * \param [in] archive : 传给 ResourceManager::load。本函数不检查空指针
         * \param [in] uuid : 资源 UUID。缓存已有该 UUID 时直接返回
         * \return load 得到的对象转为 MeshPtr。load 失败时为 nullptr。不检查资源类型
         */
        MeshPtr loadMesh(Archive *archive, const UUID &uuid);

        /**
         * \brief 按文件名加载资源，仅在类型为 kSkinnedMesh 时返回
         * \param [in] archive : 传给 ResourceManager::load。本函数不检查空指针
         * \param [in] filename : 资源文件名
         * \return 加载结果非空且 getType() 为 kSkinnedMesh 时返回该对象；否则返回 nullptr
         */
        SkinnedMeshPtr loadSkinnedMesh(Archive *archive, const String &filename);

        /**
         * \brief 按 UUID 加载资源，仅在类型为 kSkinnedMesh 时返回
         * \param [in] archive : 传给 ResourceManager::load。本函数不检查空指针
         * \param [in] uuid : 资源 UUID
         * \return 加载结果非空且 getType() 为 kSkinnedMesh 时返回该对象；否则返回 nullptr
         */
        SkinnedMeshPtr loadSkinnedMesh(Archive *archive, const UUID &uuid);

        /**
         * \brief 按文件名保存网格
         * \param [in] archive : 目标档案
         * \param [in] filename : 写入用的文件名
         * \param [in] mesh : 要保存的对象，按 Resource 传给 ResourceManager::save
         * \return archive、mesh 为空或 filename 为空时返回 T3D_ERR_INVALID_PARAM；否则返回 onSave 与档案写入的结果，成功为 T3D_OK
         */
        TResult saveMesh(Archive *archive, const String &filename, Mesh *mesh);

        /**
         * \brief 按资源 UUID 保存网格
         * \param [in] archive : 目标档案
         * \param [in] mesh : 要保存的对象
         * \return archive 或 mesh 为空时返回 T3D_ERR_INVALID_PARAM；否则返回 onSave 与按 UUID 写入的结果，成功为 T3D_OK
         */
        TResult saveMesh(Archive *archive, Mesh *mesh);

        /**
         * \brief 用网格数据、骨架和骨骼动画创建 SkinnedMesh 并纳入本管理器
         * \param [in] name : 资源名称。LUT 已有同名资源时直接返回缓存，本次数据移入局部变量后丢弃
         * \param [in] attributes : 顶点属性，移交给 SkinnedMesh::create
         * \param [in] vertices : CPU 顶点数据，移交给 SkinnedMesh::create
         * \param [in] strides : 各 stream 顶点跨度，移交给 SkinnedMesh::create
         * \param [in] offsets : 各 stream 顶点偏移，移交给 SkinnedMesh::create
         * \param [in] submeshes : 子网格，移交给 SkinnedMesh::create
         * \param [in] skeleton : 传给 SkinnedMesh::create。实际新建对象时会读取其 UUID，不能为 nullptr
         * \param [in] skeletalAni : 传给 SkinnedMesh::create。实际新建对象时会读取其 UUID，不能为 nullptr
         * \param [in] position : 节点平移，默认 Vector3::ZERO
         * \param [in] orientation : 节点旋转，默认 Quaternion::IDENTITY
         * \param [in] scaling : 节点缩放，默认 Vector3::UNIT_SCALE
         * \param [in] meshNodeName : 节点名，默认空字符串
         * \param [in] uuid : 仅 T3D_EDITOR 且不是 UUID::INVALID 时，在入缓存前写到新资源上；其他构建忽略
         * \return 新建或命中同名缓存的 SkinnedMesh。创建、入缓存或 onCreate 失败时返回 nullptr
         * \remarks 非编辑器构建传 11 个参数，编辑器构建传 12 个并带上 uuid。命中同名缓存时不解引用 skeleton 与 skeletalAni
         */
        SkinnedMeshPtr createSkinnedMesh(const String &name,
            VertexAttributes &&attributes, Vertices &&vertices,
            VertexStrides &&strides, VertexOffsets &&offsets,
            SubMeshes &&submeshes, Skeleton *skeleton,
            SkeletalAnimation *skeletalAni, 
            const Vector3 &position = Vector3::ZERO, 
            const Quaternion &orientation = Quaternion::IDENTITY,
            const Vector3 &scaling = Vector3::UNIT_SCALE,
            const String &meshNodeName = "", const UUID &uuid = UUID::INVALID);

    protected:
        /**
         * \brief 按参数个数创建 Mesh 或 SkinnedMesh
         * \param [in] name : 资源名称
         * \param [in] argc : 9 或 10 创建 Mesh，11 或 12 创建 SkinnedMesh。调试构建断言只能是这四个值
         * \param [in] args : 可变参数。Mesh 依次为属性、顶点、跨度、偏移、子网格、平移、旋转、缩放、节点名的指针；SkinnedMesh 在子网格之后再取 Skeleton 与 SkeletalAnimation 裸指针。这些指针会被解引用
         * \return 对应 Mesh::create 或 SkinnedMesh::create 的结果。argc 不是上述值时返回空指针
         * \note T3D_EDITOR 且 argc 为 10 或 12 时再取出 UUID 指针；指针非空且值不是 UUID::INVALID 时在返回前写入资源
         */
        ResourcePtr newResource(const String &name, int32_t argc, va_list args) override;

        /**
         * \brief 从数据流反序列化 Mesh
         * \param [in] name : 未使用
         * \param [in,out] stream : 交给 SerializerManager::deserialize<Mesh> 的输入流
         * \return 反序列化成功且能转为 Mesh 时返回该对象；失败或类型不匹配时返回 nullptr
         */
        ResourcePtr loadResource(const String &name, DataStream &stream) override;

        /**
         * \brief 从数据流反序列化 Mesh
         * \param [in,out] stream : 交给 SerializerManager::deserialize<Mesh> 的输入流
         * \return 反序列化成功且能转为 Mesh 时返回该对象；失败或类型不匹配时返回 nullptr
         */
        ResourcePtr loadResource(DataStream &stream) override;

        /**
         * \brief 把网格序列化到数据流
         * \param [in,out] stream : 输出流
         * \param [in] res : 断言类型为 kMesh 或 kSkinnedMesh 后静态转为 Mesh
         * \return SerializerManager::serialize 的结果，成功时为 T3D_OK
         */
        TResult saveResource(DataStream &stream, Resource *res) override;
    };

    #define T3D_MESH_MGR    (MeshManager::getInstance())

    T3D_EXTERN_SINGLETON(MeshManager)
}


#endif    /*__T3D_MESH_MANAGER_H__*/
