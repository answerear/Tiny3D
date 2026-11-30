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


#ifndef __T3D_VERTEX_ATTRIBUTE_H__
#define __T3D_VERTEX_ATTRIBUTE_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"


namespace Tiny3D
{
    /**
     * \brief 单个顶点属性，记录流槽、字节偏移、数据类型、语义和输入速率
     * \remarks 占用字节数由 getSize() 按类型查表得到，不由本结构的其他字段推导
     */
    TSTRUCT()
    struct T3D_ENGINE_API VertexAttribute
    {
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 顶点属性数据类型
         * \remarks 各取值的字节数见 getSize()
         */
        TENUM()
        enum class Type : uint32_t
        {
            E_VAT_FLOAT1 = 0,
            E_VAT_FLOAT2 = 1,
            E_VAT_FLOAT3 = 2,
            E_VAT_FLOAT4 = 3,
            E_VAT_COLOR = 4,
            E_VAT_BYTE4 = 5,
            E_VAT_BYTE4_NORM = 6,
            E_VAT_UBYTE4 = 7,
            E_VAT_UBYTE4_NORM = 8,
            E_VAT_SHORT2 = 9,
            E_VAT_SHORT4 = 10,
            E_VAT_SHORT2_NORM = 11,
            E_VAT_SHORT4_NORM = 12,
            E_VAT_USHORT2 = 13,
            E_VAT_USHORT4 = 14,
            E_VAT_USHORT2_NORM = 15,
            E_VAT_USHORT4_NORM = 16,
            E_VAT_DOUBLE1 = 17,
            E_VAT_DOUBLE2 = 18,
            E_VAT_DOUBLE3 = 19,
            E_VAT_DOUBLE4 = 20,
            E_VAT_INT1 = 21,
            E_VAT_INT2 = 22,
            E_VAT_INT3 = 23,
            E_VAT_INT4 = 24,
            E_VAT_UINT1 = 25,
            E_VAT_UINT2 = 26,
            E_VAT_UINT3 = 27,
            E_VAT_UINT4 = 28,
            E_VAT_FLOAT16_2 = 29,
            E_VAT_FLOAT16_4 = 30,
        };

        /**
         * \brief 顶点属性的着色器语义
         */
        TENUM()
        enum class Semantic : uint32_t
        {
            /// 位置
            E_VAS_POSITION = 0,
            /// 混合权重
            E_VAS_BLENDWEIGHT = 1,
            /// 混合索引
            E_VAS_BLENDINDICES = 2,
            /// 法线
            E_VAS_NORMAL = 3,
            /// 漫反射颜色
            E_VAS_DIFFUSE = 4,
            /// 镜面反射颜色
            E_VAS_SPECULAR = 5,
            /// 纹理坐标
            E_VAS_TEXCOORD = 6,
            /// 切线
            E_VAS_TANGENT = 7,
            /// 副法线
            E_VAS_BINORMAL = 8,
        };

        /**
         * \brief 顶点属性的输入速率
         */
        TENUM()
        enum class InputRate : uint32_t
        {
            /// 按顶点推进
            kPerVertex = 0,
            /// 按实例推进，步进见 instanceStepRate
            kPerInstance = 1,
        };

        /// 委托为 slot 0、offset 0、FLOAT3、POSITION、语义索引 0；输入速率保持默认 kPerVertex，步进为 0
        VertexAttribute() : VertexAttribute(0, 0, Type::E_VAT_FLOAT3, Semantic::E_VAS_POSITION, 0) {}

        /**
         * \brief 按给定槽位、偏移、类型和语义构造属性
         * \param [in] slot : 顶点缓冲流索引
         * \param [in] offset : 属性在顶点中的字节偏移
         * \param [in] type : 属性数据类型
         * \param [in] semantic : 着色器语义
         * \param [in] semanticIndex : 语义索引
         * \remarks 不写入输入速率，保持成员初值 kPerVertex 与步进 0
         */
        VertexAttribute(uint32_t slot, uint32_t offset, Type type, Semantic semantic, uint32_t semanticIndex);

        /**
         * \brief 构造指定输入速率的属性，并按速率钳制步进
         * \param [in] slot : 顶点缓冲流索引
         * \param [in] offset : 属性在顶点中的字节偏移
         * \param [in] type : 属性数据类型
         * \param [in] semantic : 着色器语义
         * \param [in] semanticIndex : 语义索引
         * \param [in] inputRate : 输入速率
         * \param [in] instanceStepRate : kPerInstance 时保存 max(instanceStepRate, 1)；
         *                                kPerVertex 时保存 0，传入非 0 会打警告日志
         * \note 本构造不检查同一 slot 是否混用速率。VertexDeclaration::onLoad 会调用 validateInputRates，不一致则加载失败
         */
        VertexAttribute(uint32_t slot, uint32_t offset, Type type, Semantic semantic, uint32_t semanticIndex,
            InputRate inputRate, uint32_t instanceStepRate);

        /// 返回顶点缓冲流索引
        TPROPERTY(RTTRFuncName="slot", RTTRFuncType="getter")
        uint32_t getSlot() const { return mSlot; }

        /// 返回属性在顶点中的字节偏移
        TPROPERTY(RTTRFuncName="offset", RTTRFuncType="getter")
        uint32_t getOffset() const { return mOffset; }

        /// 返回属性数据类型
        TPROPERTY(RTTRFuncName="type", RTTRFuncType="getter")
        Type getType() const { return mType; }

        /// 返回着色器语义
        TPROPERTY(RTTRFuncName="semantic", RTTRFuncType="getter")
        Semantic getSemantic() const { return mSemantic; }

        /// 返回语义索引
        TPROPERTY(RTTRFuncName="semanticIndex", RTTRFuncType="getter")
        uint32_t getSemanticIndex() const { return mSemanticIndex; }

        /// 返回输入速率
        TPROPERTY(RTTRFuncName="inputRate", RTTRFuncType="getter")
        InputRate getInputRate() const { return mInputRate; }

        /// 返回 mInstanceStepRate。七参数构造在 kPerVertex 时写成 0；setter 可写成其他值
        TPROPERTY(RTTRFuncName="instanceStepRate", RTTRFuncType="getter")
        uint32_t getInstanceStepRate() const { return mInstanceStepRate; }

        /**
         * \brief 按 mType 查表返回该属性占用的字节数
         * \return FLOAT1/2/3/4 为 4/8/12/16；COLOR 为 sizeof(uint32_t)；
         *         BYTE4 与 BYTE4_NORM 为 sizeof(int8_t)（1 字节）；UBYTE4 与 UBYTE4_NORM 为 sizeof(uint8_t) * 4；
         *         SHORT2、SHORT2_NORM、USHORT2、USHORT2_NORM 为 4，SHORT4、SHORT4_NORM、USHORT4、USHORT4_NORM 为 8；
         *         DOUBLE1/2/3/4 为 8/16/24/32；INT 与 UINT 的 1/2/3/4 分量分别为 4/8/12/16；
         *         FLOAT16_2 为 sizeof(float)，FLOAT16_4 为 sizeof(float) * 2。未覆盖的类型返回 0
         */
        uint32_t getSize() const;

    protected:
        /// 直接写入顶点缓冲流索引
        TPROPERTY(RTTRFuncName="slot", RTTRFuncType="setter")
        void setSlot(uint32_t slot) { mSlot = slot; }

        /// 直接写入字节偏移
        TPROPERTY(RTTRFuncName="offset", RTTRFuncType="setter")
        void setOffset(uint32_t offset) { mOffset = offset; }

        /// 直接写入数据类型
        TPROPERTY(RTTRFuncName="type", RTTRFuncType="setter")
        void setType(Type type) { mType = type; }

        /// 直接写入着色器语义
        TPROPERTY(RTTRFuncName="semantic", RTTRFuncType="setter")
        void setSemantic(Semantic semantic) { mSemantic = semantic; }

        /// 直接写入语义索引
        TPROPERTY(RTTRFuncName="semanticIndex", RTTRFuncType="setter")
        void setSemanticIndex(uint32_t index) { mSemanticIndex = index; }

        /// 直接写入输入速率，不调整步进
        TPROPERTY(RTTRFuncName="inputRate", RTTRFuncType="setter")
        void setInputRate(InputRate rate) { mInputRate = rate; }

        /// 直接写入实例步进率，不按输入速率钳制
        TPROPERTY(RTTRFuncName="instanceStepRate", RTTRFuncType="setter")
        void setInstanceStepRate(uint32_t stepRate) { mInstanceStepRate = stepRate; }
        
    protected:
        /// 属性数据类型。成员初值为 FLOAT4；默认构造会改成 FLOAT3
        Type        mType {Type::E_VAT_FLOAT4};
        /// 着色器语义，成员初值为 POSITION
        Semantic    mSemantic {Semantic::E_VAS_POSITION};
        /// 属性在顶点中的字节偏移
        uint32_t    mOffset {0};
        /// 顶点缓冲流索引
        uint32_t    mSlot {0};
        /// 语义索引
        uint32_t    mSemanticIndex {0};
        /// 输入速率，成员初值为 kPerVertex
        InputRate   mInputRate {InputRate::kPerVertex};
        /// 实例步进率。七参数构造在 kPerVertex 时写成 0，kPerInstance 时至少为 1；setter 不钳制
        uint32_t    mInstanceStepRate {0};
    };
}


#endif  /*__T3D_ERTEX_ATTRIBUTE_H__*/
