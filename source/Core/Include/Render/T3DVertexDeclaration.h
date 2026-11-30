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


#ifndef __T3D_VERTEX_DECLARATION_H__
#define __T3D_VERTEX_DECLARATION_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "Render/T3DVertexAttribute.h"
#include "Render/T3DRenderResource.h"


namespace Tiny3D
{
    /**
     * \brief 顶点输入布局。create 只保存属性与顶点着色器，RHI 资源在 onLoad 时创建
     */
    class T3D_ENGINE_API VertexDeclaration : public RenderResource
    {
    public:
        /**
         * \brief 拷贝属性列表并持有顶点着色器，不创建 RHI 资源
         * \param [in] attributes : 顶点属性列表，按值拷贝
         * \param [in] vertexShader : 关联的顶点着色器变体，可以为 nullptr
         * \return 新建的 VertexDeclaration 智能指针
         * \remarks RHI 资源由 RenderResourceManager::postLoad 调用 onLoad 创建
         */
        static VertexDeclarationPtr create(const VertexAttributes &attributes, ShaderVariant *vertexShader);

        /// 析构函数，函数体为空
        ~VertexDeclaration() override;

        /**
         * \brief 返回资源类型
         * \return Type::kVertexDeclaration
         */
        Type getType() const override;

        /// 返回属性个数
        size_t getAttributeCount() const  {  return mVertexAttributes.size(); }

        /// 返回构造时拷贝的属性列表
        const VertexAttributes &getAttributes() const { return mVertexAttributes; }

        /**
         * \brief 用属性数组的原始字节计算 CRC32，并写入 mHash
         * \return 本次写入 mHash 的哈希值
         * \note 哈希覆盖 VertexAttribute 对象的全部字节。该类被静态断言为无填充，
         *       避免未初始化的填充字节让内容相同的声明得到不同哈希
         */
        uint32_t hash();
        
        /**
         * \brief 把指定 slot 上所有属性的 getSize() 相加
         * \param [in] source : 顶点缓冲流索引，与 VertexAttribute::getSlot() 比较
         * \return 匹配属性的字节数之和；没有匹配属性时返回 0。不读取属性的 offset
         * \remarks Vulkan 创建输入绑定时把该返回值当作 stride
         */
        uint32_t getVertexSize(uint32_t source) const;

        /**
         * \brief 检查同一 slot 的输入速率和步进率是否一致
         * \return 每个 slot 以首个属性的 inputRate 与 instanceStepRate 为准，后续属性必须相同。
         *         全部一致或属性列表为空时返回 true；否则打错误日志并返回 false
         * \remarks onLoad 会先调用本函数，失败则不创建 RHI 顶点声明
         */
        bool validateInputRates() const;

        /// 返回构造时持有的顶点着色器，可以为 nullptr
        ShaderVariant *getVertexShader() const { return mVertexShader; }

    protected:
        /**
         * \brief 按值拷贝属性列表，并持有顶点着色器
         * \param [in] attributes : 顶点属性列表
         * \param [in] vertexShader : 关联的顶点着色器变体，可以为 nullptr
         */
        VertexDeclaration(const VertexAttributes &attributes, ShaderVariant *vertexShader);

        /**
         * \brief 校验输入速率后创建 RHI 顶点声明
         * \return validateInputRates 失败时返回 false；否则调用 createVertexDeclaration 写入 mRHIResource 并返回 true。
         *         不检查上下文或创建结果是否为空；活动上下文为空时会解引用
         */
        bool onLoad() override;

        /**
         * \brief 把 mRHIResource 置为 nullptr。原先非空时 release 该 RHI 资源
         * \return 返回 true
         */
        bool onUnload() override;

    protected:
        /// 构造时按值拷贝的属性列表
        const VertexAttributes mVertexAttributes;
        /// hash() 写入的 CRC32。构造后、首次调用前为 0
        uint32_t    mHash {0};
        /// 构造时持有的顶点着色器，可以为 nullptr
        ShaderVariantPtr    mVertexShader {nullptr};
    };
}


#endif  /*__T3D_VERTEX_DECLARATION_H__*/
