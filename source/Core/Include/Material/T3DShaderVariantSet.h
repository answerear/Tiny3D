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


#ifndef __T3D_SHADER_VARIANT_SET_H__
#define __T3D_SHADER_VARIANT_SET_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "Material/T3DShaderVariant.h"


namespace Tiny3D
{
    /// 以着色语言为键的 ShaderVariant 映射
    using ShaderVariantMap = TMap<SHADER_LANGUAGE, ShaderVariantPtr>;
    using ShaderVariantMapValue = ShaderVariantMap::value_type;

    /**
     * \brief 按着色语言存放 ShaderVariant，并按当前渲染器的语言取出
     */
    TCLASS()
    class T3D_ENGINE_API ShaderVariantSet
        : public Object
        , public Noncopyable
    {
        TRTTI_ENABLE(Object)
        TRTTI_FRIEND

    public:
        /**
         * \brief 创建空的变体集合
         * \return 新建的 ShaderVariantSet
         */
        static ShaderVariantSetPtr create();

        /// 默认析构，映射随成员释放
        ~ShaderVariantSet() override;

        /**
         * \brief 按语言查找变体
         * \param [in] lang : 着色语言
         * \return 映射中没有该键时返回 nullptr；有该键时返回保存的指针，该指针本身可以为 nullptr
         */
        ShaderVariantPtr getVariant(SHADER_LANGUAGE lang) const;

        /**
         * \brief 取 active 渲染器 getShadingLanguage() 对应的变体
         * \return 没有 active 渲染器时返回 nullptr；否则与 getVariant 相同
         */
        ShaderVariantPtr getActiveVariant() const;

        /**
         * \brief 按语言写入或覆盖变体
         * \param [in] lang : 着色语言
         * \param [in] variant : 要保存的变体，可以为 nullptr
         */
        void putVariant(SHADER_LANGUAGE lang, ShaderVariantPtr variant);

        /**
         * \brief 移除指定语言的变体
         * \param [in] lang : 着色语言
         * \remarks 映射中没有该键时不做任何事
         */
        void removeVariant(SHADER_LANGUAGE lang);

        /// 映射为空时返回 true
        bool empty() const { return mVariants.empty(); }

        /// 返回映射中的键数量
        size_t size() const { return mVariants.size(); }

        /// 返回全部语言到变体的映射
        TPROPERTY(RTTRFuncName="Variants", RTTRFuncType="getter")
        const ShaderVariantMap &getVariants() const { return mVariants; }

    protected:
        /// 默认构造空映射
        ShaderVariantSet() = default;

        /// 整体替换语言到变体的映射（RTTR setter）
        TPROPERTY(RTTRFuncName="Variants", RTTRFuncType="setter")
        void setVariants(const ShaderVariantMap &variants) { mVariants = variants; }

    protected:
        /// 语言到变体的映射。putVariant 可以写入 nullptr
        ShaderVariantMap    mVariants {};
    };
}


#endif  /*__T3D_SHADER_VARIANT_SET_H__*/
