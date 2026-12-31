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

#ifndef __T3D_GEOMETRY_H__
#define __T3D_GEOMETRY_H__


#include "Component/T3DRenderable.h"


namespace Tiny3D
{
    /**
     * \brief 从 Mesh 与 SubMesh 取绘制数据，并为每个实例克隆一份渲染材质
     */
    TCLASS()
    class T3D_ENGINE_API Geometry : public Renderable
    {
        TRTTI_ENABLE(Renderable)
        TRTTI_FRIEND
        
    public:
        /// 析构函数体为空
        ~Geometry() override;

        /**
         * \brief 默认构造一个 Geometry，并拷贝当前实例的属性
         * \return cloneProperties 成功返回新组件；失败返回 nullptr
         */
        ComponentPtr clone() const override;

        /// 返回实例渲染材质；尚未生成时为 nullptr
        Material *getMaterial() override;

        /**
         * \brief 返回合批分组用的材质；克隆材质的采样器与共享材质不一致时改返回克隆材质
         * \return 采样器一致时：mSharedMaterial 非空则返回它，否则返回 mMaterial。采样器不一致时返回 mMaterial。二者都为空时返回 nullptr
         * \remarks 仅当 mMaterial 与 mSharedMaterial 都非空且不是同一对象时比较采样器。
         *          数量不同，或除名为 shadowMap 外任一采样器缺失、贴图 UUID 不同，则视为不一致。
         */
        Material *getSharedMaterial() override;

        /**
         * \brief 返回 SubMesh 的图元类型
         * \return mMesh 与 mSubMesh 都非空时返回 SubMesh 的图元类型，否则返回 PrimitiveType::kTriangleList
         */
        PrimitiveType getPrimitiveType() const override;

        /**
         * \brief 返回 Mesh 的顶点声明
         * \return mMesh 非空时返回其顶点声明，否则返回 nullptr
         */
        VertexDeclaration *getVertexDeclaration() const override;
        
        /**
         * \brief 返回 Mesh 的顶点缓冲
         * \return mMesh 非空时返回其顶点缓冲，否则返回空的静态容器
         */
        const VertexBuffers &getVertexBuffers() const override;

        /**
         * \brief 返回 SubMesh 的索引缓冲
         * \return mMesh 与 mSubMesh 都非空时返回 SubMesh 的索引缓冲，否则返回 nullptr
         */
        IndexBuffer *getIndexBuffer() const override;

        /**
         * \brief 返回 Mesh 各顶点流的 stride
         * \return mMesh 非空时返回其 stride，否则返回空的静态容器
         */
        const VertexStrides &getVertexStrides() const override;

        /**
         * \brief 返回 Mesh 各顶点流的 offset
         * \return mMesh 非空时返回其 offset，否则返回空的静态容器
         */
        const VertexOffsets &getVertexOffsets() const override;

        /// 返回 SubMesh 记录的起始顶点下标
        uint32_t getVertexStart() const override;

        /// 返回 SubMesh 记录的顶点数（0 表示使用整段 VB）
        uint32_t getVertexCount() const override;

        /// 返回 SubMesh 是否启用了动态有效顶点数覆盖
        bool hasActiveVertexCount() const override;

        /// 返回 SubMesh 的动态有效顶点数
        uint32_t getActiveVertexCount() const override;

        /// 返回 SubMesh 是否启用了动态有效索引数覆盖
        bool hasActiveIndexCount() const override;

        /// 返回 SubMesh 的动态有效索引数
        uint32_t getActiveIndexCount() const override;

        /// 返回当前绑定的 Mesh；未绑定时为 nullptr
        Mesh *getMeshObject() const { return mMesh; }

        /**
         * \brief 绑定 Mesh 与 SubMesh，或在参数为空时清空绑定
         * \param [in] mesh : Mesh 资源；与 submesh 任一为 nullptr 时清空 Mesh、SubMesh、UUID、名称和共享材质，并卸掉非动态合批的实例材质
         * \param [in] submesh : 以其名称在 mesh 的 SubMesh 表中查找；找到后写入绑定并调用 generateRenderMaterial，找不到则不修改当前绑定
         */
        void setMeshObject(Mesh *mesh, SubMesh *submesh);
        
        /// 返回当前绑定的 SubMesh；未绑定时为 nullptr
        SubMesh *getSubMeshObject() const { return mSubMesh; }
        
        // TPROPERTY(RTTRFuncName="Mesh", RTTRFuncType="getter")
        // const String &getMesh() const { return mMeshName; }
        //
        // TPROPERTY(RTTRFuncName="Mesh", RTTRFuncType="setter")
        // void setMesh(const String &name) { mMeshName = name; }

        /// 返回序列化用的 Mesh UUID
        TPROPERTY(RTTRFuncName="MeshUUID", RTTRFuncType="getter")
        const UUID &getMeshUUID() const { return mMeshUUID; }

        /// 设置序列化用的 Mesh UUID
        TPROPERTY(RTTRFuncName="MeshUUID", RTTRFuncType="setter")
        void setMeshUUID(const UUID &uuid) { mMeshUUID = uuid; }

        /// 返回序列化用的 SubMesh 名称
        TPROPERTY(RTTRFuncName="SubMesh", RTTRFuncType="getter")
        const String &getSubMesh() const { return mSubMeshName; }

        /// 设置序列化用的 SubMesh 名称
        TPROPERTY(RTTRFuncName="SubMesh", RTTRFuncType="setter")
        void setSubMesh(const String &name) { mSubMeshName = name; }

        /// 设置是否直接复用共享材质（不克隆实例材质），需在 setMeshObject 前设置；配合 G-13 环形 CB 使用
        void setUseSharedMaterial(bool useShared) { mUseSharedMaterial = useShared; }

        /// 返回是否直接复用共享材质
        bool isUseSharedMaterial() const { return mUseSharedMaterial; }

#if defined(T3D_EDITOR)
        /**
         * \brief 严格校验 Mesh、指定 SubMesh 名称与对应材质后再替换当前绑定（不退回首个 SubMesh，失败保留旧绑定）
         */
        TResult prepareMeshObject(Mesh *mesh, const String &subMeshName, Archive *archive = nullptr);

        /**
         * \brief 按 Mesh UUID 与精确 SubMesh 名称准备并切换网格资源（失败保留旧绑定）
         */
        TResult prepareMeshByUUID(const UUID &meshUUID, const String &subMeshName, Archive *archive = nullptr);
#endif

    protected:
        /// 默认构造
        Geometry() = default;

        /**
         * \brief 以指定 UUID 构造
         * \param [in] uuid : 转交给 Renderable 的组件标识
         */
        Geometry(const UUID &uuid);

        /**
         * \brief 拷贝源 Geometry 的 Mesh UUID、SubMesh 名称以及 Mesh、SubMesh 指针
         * \param [in] src : 源组件，按 Geometry 静态转换后读取
         * \return 先调用 Component::cloneProperties，失败则返回其错误码，否则返回 T3D_OK
         * \note 不拷贝 mMaterial、mSharedMaterial 与 mIsDynamicBatch
         */
        TResult cloneProperties(const Component * const src) override;

        /**
         * \brief 转调 Renderable::onPostLoad
         * \note 网格与材质的加载在 onLoadResource，本函数不加载资源
         */
        void onPostLoad() override;

        /**
         * \brief 按 mMeshUUID 加载 Mesh，解析 SubMesh 并生成渲染材质
         * \param [in] archive : 交给 MeshManager::loadMesh；SubMesh 解析成功且本参数非空时，再用于加载该 SubMesh 的材质
         * \remarks 已有 Mesh 且其 UUID 与 mMeshUUID 不同时，按与 onDestroy 相同的方式清空实例材质和共享材质，并丢掉该 Mesh，然后再加载。UUID 一致则保持现状。
         *          按 mSubMeshName 找不到 SubMesh、且网格里仍有 SubMesh 时，改用第一个并写回其名称，同时记警告日志。
         *          Mesh 加载成功后总会调用 generateRenderMaterial；加载失败时记错误日志。
         */
        void onLoadResource(Archive *archive) override;

        /**
         * \brief 卸掉实例材质并转调 Renderable::onDestroy
         * \remarks mIsDynamicBatch 为 false 且 mMaterial 非空时经 MaterialManager::unload 卸载，否则只清空指针。同时清空 mSharedMaterial。
         */
        void onDestroy() override;

        /**
         * \brief 按 SubMesh 的材质 UUID 克隆实例材质，并把源材质记为共享材质
         * \remarks mSubMesh 为空时记警告并返回。资源管理器中找不到该材质时记错误并返回。
         *          成功时把 mIsDynamicBatch 设为 false，mSharedMaterial 指向源材质，mMaterial 为 MaterialManager::clone 的结果。
         */
        virtual void generateRenderMaterial();
        
    protected:
        /// Mesh 资源的 UUID
        UUID mMeshUUID {};
        /// SubMesh 的名称
        String  mSubMeshName {};
        /// Mesh 对象
        MeshPtr mMesh {nullptr};
        /// SubMesh 对象
        SubMesh *mSubMesh {nullptr};
        /// 渲染使用的材质（非动态合批时为 clone 副本）
        MaterialPtr mMaterial {nullptr};
        /// SubMesh 关联的共享源材质（不持有 unload 责任，供动态合批分组使用）
        MaterialPtr mSharedMaterial {nullptr};
        /// 是否动态合批（当前实现恒为 false）
        bool mIsDynamicBatch {false};
        /// 是否直接复用共享源材质（不克隆独立 Material 实例）
        bool mUseSharedMaterial {false};
    };
}


#endif  /*__T3D_GEOMETRY_H__*/
