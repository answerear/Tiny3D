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

#ifndef __T3D_SHADER_H__
#define __T3D_SHADER_H__


#include "Resource/T3DResource.h"
#include "Material/T3DShaderConstantParam.h"
#include "Material/T3DShaderSamplerParam.h"


namespace Tiny3D
{
    using Techniques = TList<TechniquePtr>;
    
    /**
     * \brief 着色器资源：保存 Technique 列表、常量初值与采样器参数，并按 LOD 记录当前 Technique
     */
    TCLASS()
    class T3D_ENGINE_API Shader : public Resource
    {
        TRTTI_ENABLE(Resource)
        TRTTI_FRIEND

    public:
        /**
         * \brief 创建指定名称的 Shader
         * \param [in] name : 着色器名称
         * \return 新建的 Shader 智能指针
         */
        static ShaderPtr create(const String &name);

        /// 析构函数，函数体为空
        ~Shader() override;

        /**
         * \brief 返回资源类型
         * \return Type::kShader
         */
        Type getType() const override;

        /**
         * \brief 依次编译 mTechniques，全部成功后按 mMaxLOD 刷新 mSupportTechnique
         * \return 某个 Technique::compile 失败时停止后续编译并返回该错误码，此时不改 mSupportTechnique。
         *         全部成功（含列表为空）返回 T3D_OK，并把 mSupportTechnique 设为 selectTechniqueByLOD(mMaxLOD) 的结果
         */
        TResult compile();

        /**
         * \brief 依次对 mTechniques 调用 Technique::reflect
         * \return 某个 reflect 失败时停止后续调用并返回该错误码；全部成功（含列表为空）返回 T3D_OK
         */
        TResult reflect();
        
        /**
         * \brief 查询关键字是否启用
         * \param [in] keyword : 关键字名称，函数体未读取
         * \return 固定返回 false
         */
        bool isKeywordEnable(const String &keyword) const;
        
        /**
         * \brief 按名称把常量初值放入 mConstantValues
         * \param [in] value : 常量值，调用时读取 getName()，不可为 nullptr
         * \return 插入成功返回 T3D_OK；同名已存在返回 T3D_ERR_DUPLICATED_ITEM，原条目保持不变
         */
        TResult addConstantValue(ShaderConstantValuePtr value);

        /**
         * \brief 按名称把采样器参数放入 mSamplers
         * \param [in] param : 采样器参数，调用时读取 getName()，不可为 nullptr
         * \return 插入成功返回 T3D_OK；同名已存在返回 T3D_ERR_DUPLICATED_ITEM，原条目保持不变
         */
        TResult addSamplerParam(ShaderSamplerParamPtr param);

        /**
         * \brief 按名称追加 Technique，并按 mMaxLOD 刷新 mSupportTechnique
         * \param [in] tech : 要添加的 Technique，读取名称并调用 setShader(this)，不可为 nullptr
         * \return 没有同名 Technique 时追加并返回 true；已有同名时不修改列表并返回 false
         */
        bool addTechnique(TechniquePtr tech);

        /**
         * \brief 按名称移除第一个匹配的 Technique，并按 mMaxLOD 刷新 mSupportTechnique
         * \param [in] name : Technique 名称
         * \note 找到时先对该 Technique 调用 setShader(nullptr)，再从列表删除。没有匹配项时不修改列表与 mSupportTechnique
         */
        void removeTechnique(const String &name);

        /**
         * \brief 按名称查找 Technique
         * \param [in] name : Technique 名称
         * \param [out] tech : 找到时写入对应 Technique；未找到时不修改
         * \return 找到返回 true，否则返回 false
         */
        bool getTechnique(const String &name, TechniquePtr &tech) const;

        /// 返回 mSupportTechnique，尚未选出时为 nullptr
        TechniquePtr getSupportTechnique() const { return mSupportTechnique; }

        /**
         * \brief 写入 LOD 上限并刷新 mSupportTechnique
         * \param [in] maxLOD : 存入 mMaxLOD，并作为 selectTechniqueByLOD 的上限
         */
        void setMaxLOD(uint32_t maxLOD);

        /// 返回 mMaxLOD
        uint32_t getMaxLOD() const { return mMaxLOD; }

        /// 返回 mSamplers
        TPROPERTY(RTTRFuncName="Samplers", RTTRFuncType="getter")
        const ShaderSamplerParams &getSamplerParams() const { return mSamplers; }

        /// 返回 mTechniques
        TPROPERTY(RTTRFuncName="Techniques", RTTRFuncType="getter")
        const Techniques &getTechniques() const { return mTechniques; }

        /// 返回 mConstantValues
        TPROPERTY(RTTRFuncName="ConstantValues", RTTRFuncType="getter")
        const ShaderConstantValues &getConstantValues() const { return mConstantValues; }
        
    private:
        /// 私有默认构造，供 RTTR 使用
        Shader() = default;

        /// 用 params 整体替换 mSamplers
        TPROPERTY(RTTRFuncName="Samplers", RTTRFuncType="setter")
        void setSamplerParams(const ShaderSamplerParams &params) { mSamplers = params; }

        /// 只把 mTechniques 替换为 techniques
        TPROPERTY(RTTRFuncName="Techniques", RTTRFuncType="setter")
        void setTechniques(const Techniques &techniques) { mTechniques = techniques; }

        /// 用 values 整体替换 mConstantValues
        TPROPERTY(RTTRFuncName="ConstantValues", RTTRFuncType="setter")
        void setConstantValues(const ShaderConstantValues &values) { mConstantValues = values; }

    protected:
        /**
         * \brief 以名称构造 Shader
         * \param [in] name : 着色器名称
         */
        Shader(const String &name);
        
        /**
         * \brief 克隆 Shader
         * \return 仅按当前名称 create 的新实例，不复制 Technique、常量与采样器
         */
        ResourcePtr clone() const override;

        /**
         * \brief 加载回调：基类处理完成后编译全部 Technique
         * \param [in] archive : 传给 Resource::onLoad
         * \return Resource::onLoad 失败时返回其结果；否则返回 compile 的结果
         */
        TResult onLoad(Archive *archive) override;

        /**
         * \brief 加载后把 mTechniques 中每个 Technique 的所属 Shader 设为 this
         */
        void onPostLoad() override;

        /**
         * \brief 按 LOD 上限从 mTechniques 选出 Technique
         * \param [in] maxLOD : 正 LOD 的比较上限
         * \return 列表为空时返回 nullptr。否则优先返回 lod 大于 0 且不超过 maxLOD 者中 lod 最大的 Technique；
         *         若没有，返回第一个 lod 为 0 的 Technique；若仍没有，返回 lod 大于 0 中 lod 最小的 Technique；
         *         再没有则返回列表首元素（可能为 nullptr）。空 Technique 指针会被跳过
         * \note 只返回选中结果，由调用方写入 mSupportTechnique
         */
        TechniquePtr selectTechniqueByLOD(uint32_t maxLOD) const;
        
    protected:
        /// 常量名称到初值的表
        ShaderConstantValues    mConstantValues {};
        /// 采样器名称到 ShaderSamplerParam 的表
        ShaderSamplerParams     mSamplers {};
        /// Technique 列表
        Techniques              mTechniques {};
        /// 当前按 LOD 选出的 Technique，可能为 nullptr
        TechniquePtr            mSupportTechnique {nullptr};
        /// LOD 上限，初值为 UINT32_MAX；selectTechniqueByLOD 用它过滤 lod 大于 0 的 Technique
        uint32_t                mMaxLOD {UINT32_MAX};
    };
}


#endif    /*__T3D_SHADER_H__*/
