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

#ifndef __T3D_MESH_H__
#define __T3D_MESH_H__


#include "Resource/T3DResource.h"
#include "Kernel/T3DConstant.h"
#include "Resource/T3DSubMesh.h"
#include "Render/T3DVertexAttribute.h"
#include "Bound/T3DBound.h"


namespace Tiny3D
{
    /**
     * \brief 网格资源，保存 CPU 顶点、顶点属性、子网格和节点变换；生成渲染资源后另持有顶点声明与顶点缓冲
     * \remarks 包围体种子由 GameObject::seedBoundFromMesh 消费：目标尚无 Bound 且类型不是 NONE 时按种子创建组件
     */
    TCLASS()
    class T3D_ENGINE_API Mesh : public Resource
    {
        TRTTI_ENABLE(Resource)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 按名称构造 Mesh
         * \param [in] name : 传给 Resource 的资源名称
         * \return 新建的 Mesh。mCreatedFromData 保持 false，本函数不生成渲染资源
         */
        static MeshPtr create(const String &name);

        /**
         * \brief 移动接管网格数据并构造 Mesh
         * \param [in] name : 传给 Resource 的资源名称
         * \param [in] attributes : 顶点属性，被移动进对象
         * \param [in] vertices : CPU 顶点数据，被移动进对象
         * \param [in] strides : 各 stream 的顶点跨度（字节），被移动进对象
         * \param [in] offsets : 各 stream 的顶点偏移（字节），被移动进对象。本类只保存，generateRenderResource 不读取
         * \param [in] submeshes : 子网格，被移动进对象
         * \param [in] position : 写入节点平移，默认 Vector3::ZERO
         * \param [in] orientation : 写入节点旋转，默认 Quaternion::IDENTITY
         * \param [in] scaling : 写入节点缩放，默认 Vector3::UNIT_SCALE
         * \param [in] meshNodeName : 写入节点名，默认空字符串
         * \return 新建的 Mesh。构造时把 mCreatedFromData 置为 true，随后 onCreate 会调用 generateRenderResource(nullptr)
         */
        static MeshPtr create(const String &name, VertexAttributes &&attributes, Vertices &&vertices, VertexStrides &&strides, VertexOffsets &&offsets, SubMeshes &&submeshes, 
            const Vector3 &position = Vector3::ZERO, const Quaternion &orientation = Quaternion::IDENTITY, const Vector3 &scaling = Vector3::UNIT_SCALE,
            const String &meshNodeName = "", bool dynamicVertices = false);

        /**
         * \brief 释放尚未交给顶点缓冲的 CPU 顶点块
         * \remarks 某一下标在 mVBuffers 范围内、该项非空、且其 Buffer::Data 与 CPU 数据是同一指针时不 release。不要求两个数组等长
         */
        ~Mesh() override;

        /**
         * \brief 返回资源类型
         * \return 固定为 Type::kMesh
         */
        Type getType() const override;

        /// 返回 CPU 顶点数据 mVertices
        TPROPERTY(RTTRFuncName="Vertices", RTTRFuncType="getter")
        const Vertices &getVertices() const { return mVertices; }

        /**
         * \brief 用浅拷贝替换 CPU 顶点数据
         * \param [in] vertices : 新的顶点数组。赋值前先 release 未被对应顶点缓冲接管的旧块
         * \remarks 不更新 mVBuffers
         */
        TPROPERTY(RTTRFuncName="Vertices", RTTRFuncType="setter")
        void setVertices(const Vertices &vertices);

        /// 返回顶点属性列表 mVertexAttributes
        TPROPERTY(RTTRFuncName="VertexAttributes", RTTRFuncType="getter")
        const VertexAttributes &getVertexAttributes() const { return mVertexAttributes; }

        /// 返回子网格表 mSubMeshes，键为子网格名称
        TPROPERTY(RTTRFuncName="SubMeshes", RTTRFuncType="getter")
        const SubMeshes &getSubMeshes() const { return mSubMeshes; }

        /// 返回各 stream 的顶点跨度（字节）
        TPROPERTY(RTTRFuncName="VertexStrides", RTTRFuncType="getter")
        const VertexStrides &getVertexStrides() const { return mVertexStrides; }

        /// 返回各 stream 的顶点偏移（字节）。generateRenderResource 不读取
        TPROPERTY(RTTRFuncName="VertexOffsets", RTTRFuncType="getter")
        const VertexOffsets &getVertexOffsets() const { return mVertexOffsets; }
        
        /// 返回节点平移 mMeshT
        TPROPERTY(RTTRFuncName="MeshPosition", RTTRFuncType="getter")
        const Vector3 &getMeshPosition() const { return mMeshT; }

        /// 返回节点旋转 mMeshQ
        TPROPERTY(RTTRFuncName="MeshOrientation", RTTRFuncType="getter")
        const Quaternion &getMeshOrientation() const { return mMeshQ; }

        /// 返回节点缩放 mMeshS
        TPROPERTY(RTTRFuncName="MeshScaling", RTTRFuncType="getter")
        const Vector3 &getMeshScaling() const { return mMeshS; }

        /// 返回节点名 mMeshNodeName
        TPROPERTY(RTTRFuncName="MeshNodeName", RTTRFuncType="getter")
        const String &getMeshNodeName() const { return mMeshNodeName; }

        /// 返回包围体种子类型 mBoundSeedType。NONE 时 seedBoundFromMesh 不创建 Bound
        TPROPERTY(RTTRFuncName="BoundSeedType", RTTRFuncType="getter")
        Bound::Type getBoundSeedType() const { return mBoundSeedType; }

        /// 返回包围体种子向量 A。SPHERE 为球心，AABB 为最小点，CAPSULE 为端点 0
        TPROPERTY(RTTRFuncName="BoundSeedA", RTTRFuncType="getter")
        const Vector3 &getBoundSeedA() const { return mBoundSeedA; }

        /// 返回包围体种子向量 B。AABB 为最大点，CAPSULE 为端点 1；SPHERE 不被读取
        TPROPERTY(RTTRFuncName="BoundSeedB", RTTRFuncType="getter")
        const Vector3 &getBoundSeedB() const { return mBoundSeedB; }

        /// 返回包围体种子半径。SPHERE 与 CAPSULE 使用；AABB 不被读取
        TPROPERTY(RTTRFuncName="BoundSeedRadius", RTTRFuncType="getter")
        Real getBoundSeedRadius() const { return mBoundSeedRadius; }

        /**
         * \brief 同时写入包围体种子的类型、两个向量和半径
         * \param [in] type : 写入 mBoundSeedType
         * \param [in] a : 写入 mBoundSeedA。SPHERE 为球心，AABB 为最小点，CAPSULE 为端点 0
         * \param [in] b : 写入 mBoundSeedB。AABB 为最大点，CAPSULE 为端点 1
         * \param [in] radius : 写入 mBoundSeedRadius。SPHERE 与 CAPSULE 为半径
         * \remarks 只保存数值。GameObject::seedBoundFromMesh 在目标没有 Bound 且 type 不是 NONE 时按此创建组件
         */
        void setBoundSeed(Bound::Type type, const Vector3 &a, const Vector3 &b, Real radius);

        /**
         * \brief 返回渲染用顶点声明
         * \return mVertexDecl。generateRenderResource 写入之前为 nullptr
         */
        VertexDeclarationPtr getVertexDeclaration() const { return mVertexDecl; }

        /// 返回渲染用顶点缓冲数组 mVBuffers
        const VertexBuffers &getVertexBuffers() const { return mVBuffers; }

        /**
         * \brief 声明网格顶点缓冲是否按动态流创建（需在 generateRenderResource 之前调用）
         * \param [in] dynamic : 为 true 时创建为 Usage::kDynamic | kCPUWrite | MemoryType::kBoth
         */
        void setDynamicVertices(bool dynamic) { mDynamicVertices = dynamic; }

        /**
         * \brief 顶点缓冲是否按动态流创建
         * \return 启用动态顶点或派生类覆写返回 true 时返回 true
         */
        virtual bool isDynamicVertices() const { return mDynamicVertices; }

        /**
         * \brief 更新指定顶点流槽的动态顶点数据（转发底层动态 VertexBuffer::writeData）
         * \param [in] slot : 顶点流槽下标
         * \param [in] data : 待写入的源数据指针
         * \param [in] byteSize : 待写入字节数（为 0 时直接返回 T3D_OK）
         * \param [in] byteOffset : 写入目标缓冲的字节偏移，默认 0
         * \param [in] discard : 是否丢弃整块缓冲，默认 true（为 true 时 byteOffset 应为 0）
         * \return 写入成功返回 T3D_OK；未开启动态顶点、槽位越界或字节范围越界时记录错误日志并返回对应错误码
         */
        TResult updateVertexData(uint32_t slot, const void *data, size_t byteSize,
            size_t byteOffset = 0, bool discard = true);

        /**
         * \brief 按名称在 mSubMeshes 中查找子网格
         * \param [in] name : 子网格名称
         * \return 找到时返回其中的 SubMesh 指针；没有该键或保存的指针为空时返回 nullptr
         */
        SubMesh *getSubMesh(const String &name) const;

        /**
         * \brief 按下标返回顶点属性
         * \param [in] index : mVertexAttributes 中的序号
         * \return 对应元素的常量引用
         * \note 越界时 T3D_ASSERT。断言未中断执行时仍解引用已走到末尾的迭代器
         */
        const VertexAttribute &getVertexAttribute(size_t index) const;

        /**
         * \brief 在顶点属性列表末尾追加一项，并把 mIsAttrDirty 置为 true
         * \param [in] slot : 顶点流槽，传给 VertexAttribute
         * \param [in] offset : 属性在顶点中的字节偏移
         * \param [in] type : 属性数据类型
         * \param [in] semantic : 着色器语义
         * \param [in] semanticIndex : 语义索引
         * \return 新元素的常量引用
         * \remarks 不重建 mVertexDecl
         */
        const VertexAttribute &addVertexAttribute(uint32_t slot, uint32_t offset, VertexAttribute::Type type, VertexAttribute::Semantic semantic, uint32_t semanticIndex);

        /**
         * \brief 在指定序号插入顶点属性，并把 mIsAttrDirty 置为 true
         * \param [in] pos : 插入序号。大于等于当前数量时改为追加
         * \param [in] slot : 顶点流槽
         * \param [in] offset : 属性在顶点中的字节偏移
         * \param [in] type : 属性数据类型
         * \param [in] semantic : 着色器语义
         * \param [in] semanticIndex : 语义索引
         * \return 新元素的常量引用
         * \remarks 不重建 mVertexDecl
         */
        const VertexAttribute &insertVertexAttribute(uint32_t pos, uint32_t slot, uint32_t offset, VertexAttribute::Type type, VertexAttribute::Semantic semantic, uint32_t semanticIndex);

        /**
         * \brief 把已有顶点属性追加到列表末尾，并把 mIsAttrDirty 置为 true
         * \param [in] vertexAttribute : 要拷贝进列表的属性
         * \return 调用成功返回 T3D_OK
         * \remarks 不重建 mVertexDecl
         */
        TResult addVertexAttribute(const VertexAttribute &vertexAttribute);

        /**
         * \brief 在指定序号插入已有顶点属性，并把 mIsAttrDirty 置为 true
         * \param [in] pos : 插入序号。大于等于当前数量时改为追加
         * \param [in] vertexAttribute : 要插入的属性
         * \return 调用成功返回 T3D_OK
         * \remarks 不重建 mVertexDecl
         */
        TResult insertVertexAttribute(uint32_t pos, const VertexAttribute &vertexAttribute);

        /**
         * \brief 按序号删除一个顶点属性
         * \param [in] pos : 属性序号
         * \return pos 大于等于数量时返回 T3D_ERR_OUT_OF_BOUND；否则删除后把 mIsAttrDirty 置为 true，并返回 T3D_OK
         */
        TResult removeVertexAttribute(uint32_t pos);

        /**
         * \brief 删除第一个语义与语义索引都匹配的顶点属性
         * \param [in] semantic : 着色器语义
         * \param [in] semanticIndex : 语义索引
         * \return 找到并删除时把 mIsAttrDirty 置为 true 并返回 T3D_OK；否则返回 T3D_ERR_NOT_FOUND
         */
        TResult removeVertexAttribute(VertexAttribute::Semantic semantic, uint32_t semanticIndex);

        /**
         * \brief 清空顶点属性列表
         * \return 调用成功返回 T3D_OK
         * \note 不修改 mIsAttrDirty
         */
        TResult removeAllVertexAttributes();

        /**
         * \brief 用新的槽位、偏移、类型和语义替换指定序号的顶点属性
         * \param [in] pos : 属性序号
         * \param [in] slot : 新的顶点流槽
         * \param [in] offset : 新的字节偏移
         * \param [in] type : 新的数据类型
         * \param [in] semantic : 新的着色器语义
         * \param [in] semanticIndex : 新的语义索引
         * \return pos 大于等于数量时返回 T3D_ERR_OUT_OF_BOUND；否则替换后把 mIsAttrDirty 置为 true，并返回 T3D_OK
         */
        TResult updateVertexAttribute(uint32_t pos, uint32_t slot, uint32_t offset, VertexAttribute::Type type, VertexAttribute::Semantic semantic, uint32_t semanticIndex);

        /**
         * \brief 查找第一个语义与语义索引都匹配的顶点属性
         * \param [in] semantic : 着色器语义
         * \param [in] semanticIndex : 语义索引
         * \return 找到时返回该元素地址；否则返回 nullptr
         */
        const VertexAttribute *findVertexAttributeBySemantic(VertexAttribute::Semantic semantic, uint32_t semanticIndex) const;

        /**
         * \brief 在 mIsAttrDirty 为 true 时把它清为 false
         * \remarks 不重建 mVertexDecl。重建声明的语句在实现里被注释掉了
         */
        void flushVertexAttributes();

        /**
         * \brief 返回指定 stream 的顶点跨度
         * \param [in] slot : mVertexStrides 的下标
         * \return 该下标处的字节数
         * \note 不做越界检查
         */
        uint32_t getVertexStride(uint32_t slot) const { return mVertexStrides[slot]; }

        /**
         * \brief 返回指定 stream 的顶点偏移
         * \param [in] slot : mVertexOffsets 的下标
         * \return 该下标处的字节偏移
         * \note 不做越界检查。generateRenderResource 不读取该数组
         */
        uint32_t getVertexOffset(uint32_t slot) const { return mVertexOffsets[slot]; }

#if defined(T3D_DEBUG)
        /**
         * \brief 返回调试字符串
         * \return 空字符串
         */
        virtual String getDebugInfo() const;
#endif
        
    protected:
        /// 默认构造，成员保持类内初值
        Mesh() = default;
        
        /**
         * \brief 以名称构造，不带网格数据
         * \param [in] name : 传给 Resource 的资源名称
         * \remarks mCreatedFromData 保持 false
         */
        Mesh(const String &name);

        /**
         * \brief 移动接管网格数据并记录节点变换，把 mCreatedFromData 置为 true
         * \param [in] name : 传给 Resource 的资源名称
         * \param [in] attributes : 顶点属性，被移动
         * \param [in] vertices : CPU 顶点数据，被移动
         * \param [in] strides : 各 stream 顶点跨度（字节），被移动
         * \param [in] offsets : 各 stream 顶点偏移（字节），被移动
         * \param [in] submeshes : 子网格，被移动
         * \param [in] position : 节点平移，默认 Vector3::ZERO
         * \param [in] orientation : 节点旋转，默认 Quaternion::IDENTITY
         * \param [in] scaling : 节点缩放，默认 Vector3::UNIT_SCALE
         * \param [in] meshNodeName : 节点名，默认空字符串
         */
        Mesh(const String &name, VertexAttributes &&attributes, Vertices &&vertices, VertexStrides &&strides, VertexOffsets &&offsets, SubMeshes &&submeshes,
            const Vector3 &position = Vector3::ZERO, const Quaternion &orientation = Quaternion::IDENTITY, const Vector3 &scaling = Vector3::UNIT_SCALE,
            const String &meshNodeName = "", bool dynamicVertices = false);
        
        /**
         * \brief 用相同名称创建一个空 Mesh，并拷贝包围体种子
         * \return 新 Mesh。顶点、属性、子网格和渲染资源都不复制
         */
        ResourcePtr clone() const override;

        /**
         * \brief 从源对象拷贝包围体种子
         * \param [in] src : 按 Mesh 静态转换。为 nullptr 时不修改成员
         * \remarks 只写 mBoundSeedType、mBoundSeedA、mBoundSeedB、mBoundSeedRadius
         */
        void cloneProperties(const Resource * const src) override;

        /**
         * \brief 调用 Resource::onCreate；mCreatedFromData 为 true 时再生成渲染资源
         * \return mCreatedFromData 为 true 时返回 generateRenderResource(nullptr) 的结果，并覆盖 Resource::onCreate 的返回值；否则返回 Resource::onCreate 的结果
         */
        TResult onCreate() override;
        
        /**
         * \brief 先调用 Resource::onLoad，成功后再生成渲染资源
         * \param [in] archive : 传给 Resource::onLoad 与 generateRenderResource。本函数不检查空指针
         * \return Resource::onLoad 失败时返回该错误码；否则返回 generateRenderResource 的结果
         */
        TResult onLoad(Archive *archive) override;

        /// 用 attributes 替换 mVertexAttributes
        TPROPERTY(RTTRFuncName="VertexAttributes", RTTRFuncType="setter")
        void setVertexAttributes(const VertexAttributes &attributes) { mVertexAttributes = attributes; }

        /// 用 submeshes 替换 mSubMeshes
        TPROPERTY(RTTRFuncName="SubMeshes", RTTRFuncType="setter")
        void setSubMeshes(const SubMeshes &submeshes) { mSubMeshes = submeshes; }

        /// 用 strides 替换 mVertexStrides
        TPROPERTY(RTTRFuncName="VertexStrides", RTTRFuncType="setter")
        void setVertexStrides(const VertexStrides &strides) { mVertexStrides = strides; }

        /// 用 offsets 替换 mVertexOffsets
        TPROPERTY(RTTRFuncName="VertexOffsets", RTTRFuncType="setter")
        void setVertexOffsets(const VertexOffsets &offsets) { mVertexOffsets = offsets; }
        
        /// 把 mMeshT 写成 position
        TPROPERTY(RTTRFuncName="MeshPosition", RTTRFuncType="setter")
        void setMeshPosition(const Vector3 &position) { mMeshT = position; }
        
        /// 把 mMeshQ 写成 orientation
        TPROPERTY(RTTRFuncName="MeshOrientation", RTTRFuncType="setter")
        void setMeshOrientation(const Quaternion &orientation) { mMeshQ = orientation; }
        
        /// 把 mMeshS 写成 scaling
        TPROPERTY(RTTRFuncName="MeshScaling", RTTRFuncType="setter")
        void setMeshScaling(const Vector3 &scaling) { mMeshS = scaling; }

        /// 把 mMeshNodeName 写成 name
        TPROPERTY(RTTRFuncName="MeshNodeName", RTTRFuncType="setter")
        void setMeshNodeName(const String &name) { mMeshNodeName = name; }

        /// 把 mBoundSeedType 写成 type
        TPROPERTY(RTTRFuncName="BoundSeedType", RTTRFuncType="setter")
        void setBoundSeedType(Bound::Type type) { mBoundSeedType = type; }

        /// 把 mBoundSeedA 写成 a
        TPROPERTY(RTTRFuncName="BoundSeedA", RTTRFuncType="setter")
        void setBoundSeedA(const Vector3 &a) { mBoundSeedA = a; }

        /// 把 mBoundSeedB 写成 b
        TPROPERTY(RTTRFuncName="BoundSeedB", RTTRFuncType="setter")
        void setBoundSeedB(const Vector3 &b) { mBoundSeedB = b; }

        /// 把 mBoundSeedRadius 写成 radius
        TPROPERTY(RTTRFuncName="BoundSeedRadius", RTTRFuncType="setter")
        void setBoundSeedRadius(Real radius) { mBoundSeedRadius = radius; }

        /**
         * \brief 为每个子网格创建索引缓冲，并用其材质的顶点着色器建立顶点声明和顶点缓冲
         * \param [in] archive : 非 nullptr 时用 MaterialManager::loadMaterial 按子网格材质 UUID 取材质；为 nullptr 时用 MaterialManager::getResource 从缓存取
         * \return 结束时仍没有顶点着色器变体则返回 T3D_ERR_RES_INVALID_SHADER。子网格 generateRenderResource 失败且当时已经取到变体时，仍继续建声明和缓冲，并返回该失败码
         * \remarks 变体取自第一个进入材质分支的子网格：优先 ForwardBase pass，否则序号 0 的 pass，再否则 pass 表第一项；优先当前后端语言的变体，否则取该集合第一项。
         *          材质为空时曾写成 T3D_ERR_RES_LOAD_FAILED，Technique 为空时曾写成 T3D_ERR_RES_INVALID_SHADER；只要此时还没有变体，循环后都会改成 T3D_ERR_RES_INVALID_SHADER。
         *          顶点个数为 DataSize / stride，不检查 stride 为 0。isDynamicVertices() 为 true 且该槽是 POSITION 或 NORMAL 所在槽时，缓冲为 Dynamic、CPUWrite、kBoth，否则为 Immutable、kCPUNone、kVRAM。
         *          loadVertexBuffer 返回空时不改错误码
         */
        virtual TResult generateRenderResource(Archive *archive);
        
    protected:
        /// 顶点属性列表
        VertexAttributes mVertexAttributes {};
        /// CPU 顶点数据。析构时若未由对应顶点缓冲接管则 release
        Vertices  mVertices {};
        /// 各 stream 顶点跨度（字节）
        VertexStrides   mVertexStrides {};
        /// 各 stream 顶点偏移（字节）。generateRenderResource 不读取
        VertexOffsets   mVertexOffsets {};

        /// 子网格，键为名称
        SubMeshes mSubMeshes {};

        /// generateRenderResource 写入的顶点声明，此前为 nullptr
        VertexDeclarationPtr    mVertexDecl {nullptr};
        /// generateRenderResource 按 mVertices 扩容后写入的顶点缓冲
        VertexBuffers mVBuffers {nullptr};
        
        String mMeshNodeName {};
        Vector3 mMeshT {Vector3::ZERO};
        Quaternion mMeshQ {Quaternion::IDENTITY};
        Vector3 mMeshS {Vector3::UNIT_SCALE};

        /// 包围体种子类型。seedBoundFromMesh 在目标没有 Bound 且取值不是 NONE 时使用
        Bound::Type mBoundSeedType {Bound::Type::NONE};
        Vector3     mBoundSeedA {Vector3::ZERO};
        Vector3     mBoundSeedB {Vector3::ZERO};
        Real        mBoundSeedRadius {Real(0.0)};
        
        /// 顶点属性已变更。flushVertexAttributes 只在其为 true 时清回 false，不重建声明
        bool    mIsAttrDirty {false};
        /// 完整数据构造时为 true。onCreate 据此调用 generateRenderResource(nullptr)
        bool    mCreatedFromData {false};
        /// 为 true 时 generateRenderResource 将所有顶点流创建为动态可写 VB
        bool    mDynamicVertices {false};
    };
}


#endif    /*__T3D_MESH_H__*/
