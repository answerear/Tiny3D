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

#ifndef __T3D_TECHNIQUE_H__
#define __T3D_TECHNIQUE_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "Render/T3DRenderConstant.h"


namespace Tiny3D
{
    /**
     * \brief 一组 Pass 的定义，附带 Tags、LOD、渲染队列与渲染状态
     */
    TCLASS()
    class T3D_ENGINE_API Technique
        : public Object
        , public Noncopyable
    {
        TRTTI_ENABLE(Object)
        TRTTI_FRIEND
        
    public:
        /**
         * \brief 创建指定名称的 Technique
         * \param [in] name : Technique 名称
         * \return 新建的 Technique。LOD 默认为 0，渲染队列默认为 kBuiltinQueueGeometry
         */
        static TechniquePtr create(const String &name);

        /// 析构函数
        ~Technique() override = default;

        /**
         * \brief 新建同名 Technique，复制 LOD、渲染队列、Tags 与渲染状态，并 clone 每个 Pass 后挂到新对象
         * \return 新建的 Technique；所属 Shader 保持 nullptr
         */
        TechniquePtr clone() const;

        /**
         * \brief 按列表顺序编译每个 Pass，遇失败即停止
         * \return 调用成功返回 T3D_OK；某个 Pass::compile 失败时返回该错误码
         * \note 空 Pass 列表返回 T3D_OK。已成功的 Pass 不会回滚
         */
        TResult compile();

        /**
         * \brief 按列表顺序反射每个 Pass，遇失败即停止
         * \return 调用成功返回 T3D_OK；某个 Pass::reflect 失败时返回该错误码
         * \note 空 Pass 列表返回 T3D_OK。已成功的 Pass 不会回滚
         */
        TResult reflect();

        /// 设置所属 Shader，shader 可为 nullptr
        void setShader(Shader *shader) { mShader = shader; }

        /// 获取所属 Shader，未设置时为 nullptr
        Shader *getShader() const { return mShader; }

        /**
         * \brief 插入 Tag；key 尚不存在时写入并解析内置 Tag
         * \param [in] key : Tag 键
         * \param [in] value : Tag 值
         * \return key 不存在且插入成功时返回 true；key 已存在时不覆盖并返回 false
         * \note 仅 Queue 会写入渲染队列，且只识别 Background、Geometry、AlphaTest、Transparent、Overlay
         */
        bool addTag(const String &key, const String &value);

        /**
         * \brief 从 Tags 中删除 key，并重置对应内置字段
         * \param [in] key : Tag 键。不存在时删除为空操作，仍会尝试重置内置字段
         * \note key 为 Queue 时把渲染队列设为 kBuiltinQueueGeometry
         */
        void removeTag(const String &key);
        
        /**
         * \brief 按 key 查找 Tag 值
         * \param [in] key : Tag 键
         * \param [out] value : 找到时写入 Tag 值；未找到时不修改
         * \return key 存在时返回 true，否则返回 false
         */
        bool getTag(const String &key, String &value) const;

        /**
         * \brief 更新已存在的 Tag，并重新解析该键的内置值
         * \param [in] key : Tag 键
         * \param [in] value : 新 Tag 值
         * \return key 存在时更新并返回 true；key 不存在时返回 false，不会新增
         * \note Queue 的解析规则与 addTag 相同：无法识别的值不改变已有渲染队列
         */
        bool setTag(const String &key, const String &value);

        /**
         * \brief 按名称追加 Pass，并把它的 Technique 设为本对象
         * \param [in] pass : 要添加的 Pass
         * \return 列表中没有同名 Pass 时追加并返回 true；已有同名 Pass 时不添加并返回 false
         */
        bool addPass(PassPtr pass);

        /**
         * \brief 按名称移除第一个同名 Pass，并将其 Technique 置为 nullptr
         * \param [in] name : Pass 名称。没有匹配时不做任何事
         */
        void removePass(const String &name);

        /**
         * \brief 按名称查找 Pass
         * \param [in] name : Pass 名称
         * \param [out] pass : 找到时写入该 Pass；未找到时不修改
         * \return 找到时返回 true，否则返回 false
         */
        bool getPass(const String &name, PassPtr &pass) const;

        /// 获取 Technique 名称
        TPROPERTY(RTTRFuncName="Name", RTTRFuncType="getter")
        const String &getName() const { return mName; }
        
        /// 获取 LOD，默认 0
        TPROPERTY(RTTRFuncName="LOD", RTTRFuncType="getter")
        uint32_t getLOD() const { return mLOD; }

        /// 设置 LOD
        TPROPERTY(RTTRFuncName="LOD", RTTRFuncType="setter")
        void setLOD(uint32_t LOD) { mLOD = LOD; }

        /// 获取渲染队列。默认 kBuiltinQueueGeometry，由 Queue Tag 解析
        uint32_t getRenderQueue() const { return mRenderQueue; }

        /// 获取 Tags 映射
        TPROPERTY(RTTRFuncName="Tags", RTTRFuncType="getter")
        const ShaderLabTags &getTags() const { return mTags; }

        /// 获取渲染状态，未设置时为 nullptr
        TPROPERTY(RTTRFuncName="RenderState", RTTRFuncType="getter")
        RenderStatePtr getRenderState() const { return mRenderState; }

        /// 设置渲染状态，state 可为 nullptr
        TPROPERTY(RTTRFuncName="RenderState", RTTRFuncType="setter")
        void setRenderState(RenderStatePtr state) { mRenderState = state; }

        /// 获取 Pass 列表
        TPROPERTY(RTTRFuncName="Passes", RTTRFuncType="getter")
        const Passes &getPasses() const { return mPasses; }
        
    private:
        /// 默认构造为空名称；private 并由 TRTTI_FRIEND 开放给 RTTR
        Technique() : Technique("") {}

        /// 设置 Technique 名称
        TPROPERTY(RTTRFuncName="Name", RTTRFuncType="setter")
        void setName(const String &name) { mName = name; }

        /**
         * \brief 替换 Tags 并重新解析全部内置 Tag
         * \param [in] tags : 新的 Tags 映射
         */
        TPROPERTY(RTTRFuncName="Tags", RTTRFuncType="setter")
        void setTags(const ShaderLabTags &tags)
        {
            mTags = tags;
            toTagValues();
        }

        /// 替换 Pass 列表。只赋值，不调用 setTechnique
        TPROPERTY(RTTRFuncName="Passes", RTTRFuncType="setter")
        void setPasses(const Passes &passes) { mPasses = passes; }
        
    protected:
        /**
         * \brief 以指定名称构造
         * \param [in] name : Technique 名称
         */
        Technique(const String &name);

        /// 遍历全部 Tags，逐个调用 toTagValue
        void toTagValues();

        /**
         * \brief 解析单个 Tag。仅 Queue 会更新渲染队列
         * \param [in] key : Tag 键
         * \param [in] value : Tag 值
         * \note 识别 Background、Geometry、AlphaTest、Transparent、Overlay。其它键或无法识别的 Queue 值不修改已有渲染队列
         */
        void toTagValue(const String &key, const String &value);

        /**
         * \brief 按 Tag 键恢复内置字段默认值
         * \param [in] key : Tag 键
         * \note 仅 Queue 会把渲染队列设为 kBuiltinQueueGeometry
         */
        void resetTagValue(const String &key);

        /// 为列表中的每个 Pass 调用 setTechnique(this)
        void onPostLoad() override;
        
    protected:
        /// 所属 Shader，未设置时为 nullptr。clone 不复制
        Shader          *mShader {nullptr};
        /// Technique 名称
        String          mName {};
        /// LOD，默认 0
        uint32_t        mLOD {0};
        /// 渲染队列。默认 kBuiltinQueueGeometry，由 Queue Tag 解析
        uint32_t        mRenderQueue {ShaderLab::kBuiltinQueueGeometry};
        /// Tags 映射
        ShaderLabTags   mTags {};
        /// 渲染状态，未设置时为 nullptr
        RenderStatePtr  mRenderState {nullptr};
        /// Pass 列表
        Passes          mPasses {};
    };
}


#endif    /*__T3D_TECHNIQUE_H__*/
