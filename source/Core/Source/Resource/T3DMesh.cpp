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

#include "Resource/T3DMesh.h"
#include "T3DErrorDef.h"
#include "Material/T3DPass.h"
#include "Material/T3DPassInstance.h"
#include "Material/T3DShaderVariantInstance.h"
#include "Material/T3DShaderVariantSet.h"
#include "Material/T3DTechniqueInstance.h"
#include "Resource/T3DSubMesh.h"
#include "Render/T3DRenderResourceManager.h"
#include "Render/T3DVertexBuffer.h"
#include "Render/T3DVertexDeclaration.h"
#include "Resource/T3DMaterial.h"
#include "Resource/T3DMaterialManager.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    MeshPtr Mesh::create(const String &name)
    {
        return T3D_NEW Mesh(name);
    }

    //--------------------------------------------------------------------------

    MeshPtr Mesh::create(const String &name, VertexAttributes &&attributes, Vertices &&vertices, VertexStrides &&strides, VertexOffsets &&offsets, SubMeshes &&submeshes,
        const Vector3 &position, const Quaternion &rotation, const Vector3 &scale, const String &meshNodeName, bool dynamicVertices)
    {
        return T3D_NEW Mesh(name, std::move(attributes), std::move(vertices), std::move(strides), std::move(offsets), std::move(submeshes), position, rotation, scale, meshNodeName, dynamicVertices);
    }
    
    //--------------------------------------------------------------------------

    Mesh::~Mesh()
    {
        for (size_t i = 0; i < mVertices.size(); i++)
        {
            auto &vertices = mVertices[i];

            // 仅当存在对应的顶点缓冲、且其底层数据与 CPU 端顶点数据是同一指针时，
            // 该数据的所有权已交由 RenderBuffer，析构时由其释放，Mesh 不再重复释放。
            // 其余情况（例如无渲染设备的工具/离线环境，反序列化后未生成渲染资源，
            // mVBuffers 为空或对应项为 null）则由 Mesh 释放自身持有的顶点数据。
            // 注意：不能假设 mVBuffers 与 mVertices 一一对应，否则会越界访问空缓冲。
            const bool ownedByVBO = (i < mVBuffers.size())
                && (mVBuffers[i] != nullptr)
                && (vertices.Data == mVBuffers[i]->getBuffer().Data);

            if (!ownedByVBO)
            {
                vertices.release();
            }
        }
    }

    //--------------------------------------------------------------------------

    void Mesh::setVertices(const Vertices &vertices)
    {
        // 浅拷贝接管前释放旧块，避免重复赋值时泄漏。
        for (size_t i = 0; i < mVertices.size(); ++i)
        {
            auto &old = mVertices[i];
            const bool ownedByVBO = (i < mVBuffers.size())
                && (mVBuffers[i] != nullptr)
                && (old.Data == mVBuffers[i]->getBuffer().Data);
            if (!ownedByVBO)
            {
                old.release();
            }
        }
        mVertices = vertices;
    }

    //--------------------------------------------------------------------------

    Mesh::Mesh(const String &name)
        : Resource(name)
    {
        
    }

    //--------------------------------------------------------------------------

    Mesh::Mesh(const String &name, VertexAttributes &&attributes, Vertices &&vertices, VertexStrides &&strides, VertexOffsets &&offsets, SubMeshes &&submeshes,
        const Vector3 &position, const Quaternion &orientation, const Vector3 &scaling, const String &meshNodeName, bool dynamicVertices)
        : Resource(name)
        , mVertexAttributes(std::move(attributes))
        , mVertices(std::move(vertices))
        , mVertexStrides(std::move(strides))
        , mVertexOffsets(std::move(offsets))
        , mSubMeshes(std::move(submeshes))
        , mMeshNodeName(meshNodeName)
        , mMeshT(position)
        , mMeshQ(orientation)
        , mMeshS(scaling)
        , mDynamicVertices(dynamicVertices)
    {
        mCreatedFromData = true;
    }

    //--------------------------------------------------------------------------

    Resource::Type Mesh::getType() const
    {
        return Type::kMesh;
    }

    //--------------------------------------------------------------------------
    
    ResourcePtr Mesh::clone() const
    {
        MeshPtr mesh = create(getName());
        mesh->cloneProperties(this);
        return mesh;
    }
    
    //--------------------------------------------------------------------------

    void Mesh::cloneProperties(const Resource *const src)
    {
        const Mesh *mesh = static_cast<const Mesh*>(src);
        if (mesh != nullptr)
        {
            mBoundSeedType = mesh->mBoundSeedType;
            mBoundSeedA = mesh->mBoundSeedA;
            mBoundSeedB = mesh->mBoundSeedB;
            mBoundSeedRadius = mesh->mBoundSeedRadius;
            mDynamicVertices = mesh->mDynamicVertices;
        }
    }

    //--------------------------------------------------------------------------

    void Mesh::setBoundSeed(Bound::Type type, const Vector3 &a, const Vector3 &b, Real radius)
    {
        mBoundSeedType = type;
        mBoundSeedA = a;
        mBoundSeedB = b;
        mBoundSeedRadius = radius;
    }

    //--------------------------------------------------------------------------

    TResult Mesh::onCreate()
    {
        TResult ret = Resource::onCreate();
        
        if (mCreatedFromData)
        {
            ret = generateRenderResource(nullptr);
        }
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult Mesh::onLoad(Archive *archive)
    {
        TResult ret;

        do
        {
            ret = Resource::onLoad(archive);
            if (T3D_FAILED(ret))
            {
                break;
            }
            
            ret = generateRenderResource(archive);
            if (T3D_FAILED(ret))
            {
                break;
            }
        } while (false);
        return ret;
    }

    //--------------------------------------------------------------------------

    SubMesh *Mesh::getSubMesh(const String &name) const
    {
        SubMesh *submesh = nullptr;
        auto itr = mSubMeshes.find(name);
        if (itr != mSubMeshes.end())
        {
            submesh = itr->second;
        }
        return submesh;
    }

    //--------------------------------------------------------------------------

    TResult Mesh::generateRenderResource(Archive *archive)
    {
        TResult ret = T3D_OK;

        do
        {
            ShaderVariantPtr vshader = nullptr;
            
            // 生成子网格的渲染资源
            for (const auto &submesh : mSubMeshes)
            {
                ret = submesh.second->generateRenderResource(archive);
                if (T3D_FAILED(ret))
                {
                    break;
                }
                if (vshader == nullptr)
                {
                    Material *material = nullptr;
                    
                    if (archive != nullptr)
                    {
                        material = T3D_MATERIAL_MGR.loadMaterial(archive, submesh.second->getMaterialUUID());
                    }
                    else
                    {
                        material = static_cast<Material *>(T3D_MATERIAL_MGR.getResource(submesh.second->getMaterialUUID()));
                    }

                    if (material == nullptr)
                    {
                        T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Failed to load material for submesh [%s] !", submesh.first.c_str());
                        ret = T3D_ERR_RES_LOAD_FAILED;
                        break;
                    }
                    
                    TechniqueInstance *tech = material->getCurrentTechnique();
                    if (tech == nullptr)
                    {
                        T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Material has no valid technique (shader compile failed?) !");
                        ret = T3D_ERR_RES_INVALID_SHADER;
                        break;
                    }

                    PassInstance *pass = nullptr;
                    
                    // 先找前向渲染的 pass 里面的 shader
                    auto itr = tech->getPassInstances().find(ShaderLab::kBuiltinLightModeForwardBase);
                    if (itr == tech->getPassInstances().end())
                    {
                        // 没有找到，说明不是内置的材质，只能找第0号的 pass
                        itr = tech->getPassInstances().find(0);
                        if (itr == tech->getPassInstances().end())
                        {
                            // 还没找到，只能找 pass instances 中第一个 pass
                            itr = tech->getPassInstances().begin();
                        }
                    }
                    if (itr == tech->getPassInstances().end())
                    {
                        // 还是没有找到 pass，只能跳出了
                        break;
                    }

                    pass = itr->second;
                    // vshader = pass->getCurrentVertexShader()->getShaderVariant();
                    const ShaderVariantSets &vsSets = pass->getPass()->getVertexShaders();
                    if (!vsSets.empty())
                    {
                        ShaderVariantSetPtr set = vsSets.begin()->second;
                        if (set != nullptr)
                        {
                            // 取当前渲染后端语言对应的顶点着色器变体（仅用于构建顶点声明）
                            vshader = set->getActiveVariant();
                            if (vshader == nullptr && !set->empty())
                            {
                                vshader = set->getVariants().begin()->second;
                            }
                        }
                    }
                }
            }

            if (vshader == nullptr)
            {
                ret = T3D_ERR_RES_INVALID_SHADER;
                T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Invalid vertex shader to create vertex declaration !");
                break;
            }
            
            // 创建顶点声明
            mVertexDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(mVertexAttributes, vshader);

            // 创建顶点缓冲对象
            mVBuffers.resize(mVertices.size());
            
            for (uint32_t i = 0; i < mVertices.size(); ++i)
            {
                const auto &buffer = mVertices[i];
                const uint32_t vertexSize = mVertexStrides[i];
                const uint32_t vertexCount = buffer.DataSize / vertexSize;
                Usage usage = Usage::kImmutable;
                CPUAccessMode access = CPUAccessMode::kCPUNone;
                MemoryType memType = MemoryType::kVRAM;
                if (mDynamicVertices)
                {
                    usage = Usage::kDynamic;
                    access = CPUAccessMode::kCPUWrite;
                    memType = MemoryType::kBoth;
                }
                else if (isDynamicVertices())
                {
                    auto *attribPos = findVertexAttributeBySemantic(VertexAttribute::Semantic::E_VAS_POSITION, 0);
                    auto *attribNormal = findVertexAttributeBySemantic(VertexAttribute::Semantic::E_VAS_NORMAL, 0);
                    if ((attribPos != nullptr && attribPos->getSlot() == i)
                        || (attribNormal != nullptr && attribNormal->getSlot() == i))
                    {
                        usage = Usage::kDynamic;
                        access = CPUAccessMode::kCPUWrite;
                        memType = MemoryType::kBoth;
                    }
                }
                mVBuffers[i] = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(vertexSize, vertexCount, buffer, memType, usage, access);
                if (mVBuffers[i] != nullptr)
                {
                    mVBuffers[i]->setDebugName(getName() + " VB" + std::to_string(i));
                }
            }
        } while (false);
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult Mesh::updateVertexData(uint32_t slot, const void *data, size_t byteSize,
        size_t byteOffset, bool discard)
    {
        if (byteSize == 0)
        {
            return T3D_OK;
        }

        if (data == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Mesh::updateVertexData(%s) : data pointer is null !", getName().c_str());
            return T3D_ERR_INVALID_PARAM;
        }

        if (!isDynamicVertices())
        {
            T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Mesh::updateVertexData(%s) : mesh is not marked dynamic vertices !", getName().c_str());
            return T3D_ERR_HW_BUFFER_WRITE;
        }

        if (slot >= mVBuffers.size() || mVBuffers[slot] == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Mesh::updateVertexData(%s) : slot %u out of bound (count=%zu) !",
                getName().c_str(), slot, mVBuffers.size());
            return T3D_ERR_OUT_OF_BOUND;
        }

        VertexBuffer *vb = mVBuffers[slot].get();
        if (vb->getUsage() == Usage::kImmutable || !(vb->getCPUAccessMode() & kCPUWrite))
        {
            T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Mesh::updateVertexData(%s) : vertex buffer slot %u is not CPU writable !",
                getName().c_str(), slot);
            return T3D_ERR_HW_BUFFER_WRITE;
        }

        if (byteOffset + byteSize > vb->getBufferSize())
        {
            T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Mesh::updateVertexData(%s) : write range [%zu, %zu) exceeds buffer size %zu !",
                getName().c_str(), byteOffset, byteOffset + byteSize, vb->getBufferSize());
            return T3D_ERR_OUT_OF_BOUND;
        }

        Buffer buf;
        buf.Data = static_cast<uint8_t *>(const_cast<void *>(data));
        buf.DataSize = byteSize;
        const size_t written = vb->writeData(byteOffset, buf, discard);
        buf.Data = nullptr;
        buf.DataSize = 0;

        if (written != byteSize)
        {
            T3D_LOG_ERROR(LOG_TAG_RESOURCE, "Mesh::updateVertexData(%s) : slot %u wrote %zu/%zu bytes !",
                getName().c_str(), slot, written, byteSize);
            return T3D_ERR_HW_BUFFER_WRITE;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    const VertexAttribute &Mesh::getVertexAttribute(size_t index) const
    {
        T3D_ASSERT(index < mVertexAttributes.size());

        auto itr = mVertexAttributes.begin();

        size_t i = 0;
        while (itr != mVertexAttributes.end())
        {
            if (i == index)
                break;
            ++itr;
            ++i;
        }

        return *itr;
    }

    //--------------------------------------------------------------------------

    const VertexAttribute &Mesh::addVertexAttribute(uint32_t slot, uint32_t offset, VertexAttribute::Type type, VertexAttribute::Semantic semantic, uint32_t semanticIndex)
    {
        mIsAttrDirty = true;
        return mVertexAttributes.emplace_back(slot, offset, type, semantic, semanticIndex);
    }

    //--------------------------------------------------------------------------

    const VertexAttribute &Mesh::insertVertexAttribute(uint32_t pos, uint32_t slot, uint32_t offset, VertexAttribute::Type type, VertexAttribute::Semantic semantic, uint32_t semanticIndex)
    {
        if (pos >= mVertexAttributes.size())
        {
            return addVertexAttribute(slot, offset, type, semantic, semanticIndex);
        }

        auto itr = mVertexAttributes.begin();
        size_t i = 0;
        for (i = 0; i < pos; ++i)
        {
            ++itr;
        }

        itr = mVertexAttributes.emplace(itr, slot, offset, type, semantic, semanticIndex);
        mIsAttrDirty = true;
        
        return *itr;
    }

    //--------------------------------------------------------------------------

    TResult Mesh::addVertexAttribute(const VertexAttribute &vertexAttribute)
    {
        mVertexAttributes.emplace_back(vertexAttribute);
        mIsAttrDirty = true;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Mesh::insertVertexAttribute(uint32_t pos, const VertexAttribute &vertexAttribute)
    {
        if (pos >= mVertexAttributes.size())
        {
            return addVertexAttribute(vertexAttribute);
        }

        auto itr = mVertexAttributes.begin();
        size_t i = 0;
        for (i = 0; i < pos; ++i)
        {
            ++itr;
        }

        itr = mVertexAttributes.insert(itr, vertexAttribute);
        mIsAttrDirty = true;
        
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Mesh::removeVertexAttribute(uint32_t pos)
    {
        if (pos >= mVertexAttributes.size())
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER,
                "Remove attribute but pos is out of bound !!!");
            return T3D_ERR_OUT_OF_BOUND;
        }

        auto itr = mVertexAttributes.begin();
        size_t i = 0;
        for (i = 0; i < pos; ++i)
        {
            ++itr;
        }

        mVertexAttributes.erase(itr);
        mIsAttrDirty = true;
        
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Mesh::removeVertexAttribute(VertexAttribute::Semantic semantic, uint32_t sematicIndex)
    {
        TResult ret = T3D_ERR_NOT_FOUND;
        auto itr = mVertexAttributes.begin();
        while (itr != mVertexAttributes.end())
        {
            if (itr->getSemantic() == semantic 
                && itr->getSemanticIndex() == sematicIndex)
            {
                mVertexAttributes.erase(itr);
                mIsAttrDirty = true;
                ret = T3D_OK;
                break;
            }
            ++itr;
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult Mesh::removeAllVertexAttributes()
    {
        mVertexAttributes.clear();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult Mesh::updateVertexAttribute(uint32_t pos, uint32_t stream, uint32_t offset, VertexAttribute::Type type, VertexAttribute::Semantic semantic, uint32_t semanticIndex)
    {
        if (pos >= mVertexAttributes.size())
        {
            T3D_LOG_ERROR(LOG_TAG_RENDER, "Update attribute but pos is out of bound !!!");
            return T3D_ERR_OUT_OF_BOUND;
        }

        auto itr = mVertexAttributes.begin();
        size_t i = 0;
        for (i = 0; i < pos; ++i)
        {
            ++itr;
        }

        *itr = VertexAttribute(stream, offset, type, semantic, semanticIndex);
        mIsAttrDirty = true;
        
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    const VertexAttribute *Mesh::findVertexAttributeBySemantic(VertexAttribute::Semantic semantic, uint32_t semanticIndex) const
    {
        auto itr = mVertexAttributes.begin();
        while (itr != mVertexAttributes.end())
        {
            if (itr->getSemantic() == semantic 
                && itr->getSemanticIndex() == semanticIndex)
            {
                return &(*itr);
            }
            ++itr;
        }

        return nullptr;
    }

    //--------------------------------------------------------------------------

    void Mesh::flushVertexAttributes()
    {
        if (mIsAttrDirty)
        {
            // mVertexDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(mVertexAttributes);
            mIsAttrDirty = false;
        }
    }

    //--------------------------------------------------------------------------

#if defined (T3D_DEBUG)
    String Mesh::getDebugInfo() const
    {
        return "";
    }

#endif
    
    //--------------------------------------------------------------------------
}
