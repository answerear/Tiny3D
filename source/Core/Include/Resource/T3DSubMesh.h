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

#ifndef __T3D_SUBMESH_H__
#define __T3D_SUBMESH_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "Kernel/T3DConstant.h"


namespace Tiny3D
{
    /**
     * \brief 网格的一段可绘制数据，保存图元类型、CPU 索引和材质 UUID；生成渲染资源后另有索引缓冲
     */
    TCLASS()
    class T3D_ENGINE_API SubMesh : public Object
    {
        TRTTI_ENABLE(Object)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 移动索引数据并创建 SubMesh
         * \param [in] name : 子网格名称
         * \param [in] materialUUID : 材质 UUID，原样保存
         * \param [in] priType : 图元类型
         * \param [in] indices : CPU 索引缓冲，被移动
         * \param [in] is16Bits : 为 true 时按 16 位索引计算个数，否则按 32 位
         * \return 新建的 SubMesh
         */
        static SubMeshPtr create(const String &name, const UUID &materialUUID, PrimitiveType priType, Buffer &&indices, bool is16Bits);

        /**
         * \brief 释放尚未交给索引缓冲的 CPU 索引块
         * \remarks mIB 非空且其 Buffer::Data 与 mIndices.Data 是同一指针时不 release
         */
        ~SubMesh() override;

        /// 返回子网格名称 mName
        TPROPERTY(RTTRFuncName="Name", RTTRFuncType="getter")
        const String &getName() const { return mName; }

        /// 返回材质 UUID mMaterialUUID
        TPROPERTY(RTTRFuncName="Material", RTTRFuncType="getter")
        const UUID &getMaterialUUID() const { return mMaterialUUID; }

        /// 返回 CPU 索引缓冲 mIndices
        TPROPERTY(RTTRFuncName="Indices", RTTRFuncType="getter")
        const Buffer &getIndices() const { return mIndices; }

        /// 返回是否按 16 位索引解释 mIndices
        TPROPERTY(RTTRFuncName="Is16Bits", RTTRFuncType="getter")
        bool is16Bits() const { return mIs16Bits; }

        /// 设置共享顶点缓冲内的子范围（非索引或共享 VB 时使用，vertexCount == 0 表示整段 VB）
        void setVertexRange(uint32_t startVertex, uint32_t vertexCount)
        {
            mVertexStart = startVertex;
            mVertexCount = vertexCount;
        }

        /// 返回子网格在共享顶点缓冲中的起始顶点下标
        uint32_t getVertexStart() const { return mVertexStart; }

        /// 返回子网格在共享顶点缓冲中的顶点数（0 表示使用完整顶点缓冲）
        uint32_t getVertexCount() const { return mVertexCount; }

        /**
         * \brief 设置动态有效绘制顶点数（非索引绘制使用；设为 0 时管线跳过本次 draw，避免空绘制）
         * \param [in] count : 当前帧实际有效顶点数
         */
        void setActiveVertexCount(uint32_t count)
        {
            mActiveVertexCount = count;
            mHasActiveVertexCount = true;
        }

        /// 返回当前动态有效顶点数（仅在 hasActiveVertexCount() 为 true 时参与覆盖）
        uint32_t getActiveVertexCount() const { return mActiveVertexCount; }

        /// 返回是否启用了动态有效顶点数覆盖
        bool hasActiveVertexCount() const { return mHasActiveVertexCount; }

        /// 清除动态有效顶点数覆盖，恢复为沿用默认顶点计数
        void clearActiveVertexCount()
        {
            mActiveVertexCount = 0;
            mHasActiveVertexCount = false;
        }

        /**
         * \brief 设置动态有效绘制索引数（索引绘制使用；设为 0 时管线跳过本次 draw，避免空绘制）
         * \param [in] count : 当前帧实际有效索引数
         */
        void setActiveIndexCount(uint32_t count)
        {
            mActiveIndexCount = count;
            mHasActiveIndexCount = true;
        }

        /// 返回当前动态有效索引数（仅在 hasActiveIndexCount() 为 true 时参与覆盖）
        uint32_t getActiveIndexCount() const { return mActiveIndexCount; }

        /// 返回是否启用了动态有效索引数覆盖
        bool hasActiveIndexCount() const { return mHasActiveIndexCount; }

        /// 清除动态有效索引数覆盖，恢复为沿用完整索引缓冲计数
        void clearActiveIndexCount()
        {
            mActiveIndexCount = 0;
            mHasActiveIndexCount = false;
        }

        /// 返回图元类型 mPriType
        TPROPERTY(RTTRFuncName="PrimitiveType", RTTRFuncType="getter")
        PrimitiveType getPrimitiveType() const { return mPriType; }

        // Material    *getMaterial() const { return mMaterial; }
        
        /**
         * \brief 返回 GPU 索引缓冲
         * \return mIB。generateRenderResource 尚未写入或 loadIndexBuffer 返回空时为 nullptr
         */
        IndexBuffer *getIndexBuffer() const { return mIB; }

        /**
         * \brief 按索引位数创建 Immutable 的 GPU 索引缓冲
         * \param [in] archive : 未使用
         * \return 调用成功返回 T3D_OK。loadIndexBuffer 返回空时 mIB 仍为空，返回值同样是 T3D_OK
         * \remarks mIs16Bits 为 true 时类型为 E_IT_16BITS，个数为 DataSize / sizeof(uint16_t)；否则为 E_IT_32BITS，个数为 DataSize / sizeof(uint32_t)。内存类型 kVRAM，Usage::kImmutable，CPU 访问 kCPUNone。mIB 非空时调试名设为名称加 " IB"
         */
        TResult generateRenderResource(Archive *archive);

    protected:
        /// 默认构造，成员保持类内初值
        SubMesh() = default;

        /**
         * \brief 保存名称、材质、图元类型和索引
         * \param [in] name : 写入 mName
         * \param [in] materialUUID : 写入 mMaterialUUID
         * \param [in] priType : 写入 mPriType
         * \param [in] indices : 移动进 mIndices
         * \param [in] is16Bits : 写入 mIs16Bits
         */
        SubMesh(const String &name, const UUID &materialUUID, PrimitiveType priType, Buffer &&indices, bool is16Bits);

        /// 把 mName 写成 name
        TPROPERTY(RTTRFuncName="Name", RTTRFuncType="setter")
        void setName(const String &name) { mName = name; }

        /// 把 mMaterialUUID 写成 uuid
        TPROPERTY(RTTRFuncName="Material", RTTRFuncType="setter")
        void setMaterialUUID(const UUID &uuid) { mMaterialUUID = uuid; }
        
        /**
         * \brief 用浅拷贝替换 CPU 索引缓冲
         * \param [in] indices : 新缓冲。Data 指针与当前不同时先 release 旧块
         * \remarks 不更新 mIB，也不判断旧块是否已由索引缓冲接管
         */
        TPROPERTY(RTTRFuncName="Indices", RTTRFuncType="setter")
        void setIndices(const Buffer &indices);

        /// 把 mIs16Bits 写成 is16Bits，不改索引内容
        TPROPERTY(RTTRFuncName="Is16Bits", RTTRFuncType="setter")
        void enable16Bits(bool is16Bits) { mIs16Bits = is16Bits; }
        
        /// 把 mPriType 写成 priType
        TPROPERTY(RTTRFuncName="PrimitiveType", RTTRFuncType="setter")
        void setPrimitiveType(PrimitiveType priType) { mPriType = priType; }

    protected:
        /// GPU 索引缓冲。generateRenderResource 写入前为 nullptr
        IndexBufferPtr  mIB {nullptr};

        /// 图元类型
        PrimitiveType   mPriType {PrimitiveType::kTriangleList};
        /// CPU 索引数据。析构时若未由 mIB 接管则 release
        Buffer  mIndices {};
        /// 为 true 时按 16 位索引计算个数，否则按 32 位
        bool    mIs16Bits {true};

        /// 子网格名称
        String  mName {};
        
        /// 材质 UUID。本类 generateRenderResource 不按它加载材质
        UUID    mMaterialUUID {UUID::INVALID};

        /// 共享顶点缓冲时的起始顶点下标与顶点数（0 表示整段顶点缓冲）
        uint32_t mVertexStart {0};
        uint32_t mVertexCount {0};

        /// 动态有效绘制顶点数/索引数覆盖（未启用时沿用全部顶点/索引；启用且为 0 时跳过绘制）
        uint32_t mActiveVertexCount {0};
        uint32_t mActiveIndexCount {0};
        bool     mHasActiveVertexCount {false};
        bool     mHasActiveIndexCount {false};
    };
}


#endif    /*__T3D_SUBMESH_H__*/
