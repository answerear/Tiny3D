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

#ifndef __T3D_PASS_H__
#define __T3D_PASS_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "Material/T3DShaderVariant.h"
#include "Material/T3DShaderVariantSet.h"
#include "Render/T3DRenderConstant.h"


namespace Tiny3D
{
    /**
     * \brief 一条渲染 Pass：按关键字持有各 stage 的多语言变体集合，并保存 Tags 与渲染状态
     */
    TCLASS()
    class T3D_ENGINE_API Pass
        : public Object
        , public Noncopyable
    {
        TRTTI_ENABLE(Object)
        TRTTI_FRIEND

    public:
        /**
         * \brief 创建指定名称的 Pass
         * \param [in] name : Pass 名称
         * \return 新建的 Pass。构造时会对空的当前关键字调用 generate()
         */
        static PassPtr create(const String &name);

        /// 析构函数
        ~Pass() override = default;

        /**
         * \brief 新建同名 Pass，并复制 shader 名、Tags、光照模式、渲染状态、关键字与各 stage 变体集合
         * \return 新建的 Pass；所属 Technique 保持 nullptr
         * \note RenderState 与各 ShaderVariantSet 按智能指针共享。不更新变体上的 pass 指针
         */
        PassPtr clone() const;

        /**
         * \brief 按 Vertex、Hull、Domain、Geometry、Pixel、Compute 的顺序，编译各关键字下当前着色语言的变体
         * \return 调用成功返回 T3D_OK。当前语言变体缺失时返回 T3D_ERR_RES_INVALID_SHADER；变体 compile 失败时返回该错误码并停止后续 stage
         * \note 跳过 nullptr 的 ShaderVariantSet，空集合视为成功。当前语言来自活动 RHI 渲染器；无活动渲染器或该语言没有变体时 getActiveVariant 为 nullptr
         */
        TResult compile();

        /**
         * \brief 按 Vertex、Hull、Domain、Geometry、Pixel、Compute 的顺序，反射各关键字下当前着色语言的变体
         * \return 调用成功返回 T3D_OK。当前语言变体缺失时返回 T3D_ERR_RES_INVALID_SHADER；变体 reflect 失败时返回该错误码并停止后续 stage
         * \note 跳过 nullptr 的 ShaderVariantSet，空集合视为成功
         */
        TResult reflect();

        /// 设置所属 Technique，tech 可为 nullptr
        void setTechnique(Technique *tech) { mTech = tech; }

        /// 获取所属 Technique，未设置时为 nullptr
        Technique *getTechnique() const { return mTech; }

        /**
         * \brief 插入 Tag；key 尚不存在时写入并解析内置 Tag
         * \param [in] key : Tag 键
         * \param [in] value : Tag 值
         * \return key 不存在且插入成功时返回 true；key 已存在时不覆盖并返回 false
         * \note 仅 LightMode 会写入光照模式，且只识别 ShadowCaster、ForwardBase、ForwardAdd。其它键或无法识别的值不改变已有光照模式
         */
        bool addTag(const String &key, const String &value);

        /**
         * \brief 从 Tags 中删除 key，并重置对应内置字段
         * \param [in] key : Tag 键。不存在时删除为空操作，仍会尝试重置内置字段
         * \note key 为 LightMode 时把光照模式设为 kBuiltinLightModeNone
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
         * \return key 存在时更新并返回 true；key 不存在时记录错误日志并返回 false，不会新增
         * \note LightMode 的解析规则与 addTag 相同：无法识别的值不改变已有光照模式
         */
        bool setTag(const String &key, const String &value);

        /// 获取光照模式。默认 kBuiltinLightModeNone，由 LightMode Tag 解析
        uint32_t getLightMode() const { return mLightMode; }

        /**
         * \brief 按变体的 stage 与语言放入对应集合，并把变体的 pass 设为本对象
         * \param [in] keyword : 变体所属关键字。首次出现时追加到关键字列表
         * \param [in] variant : 要加入的 shader 变体，按其 stage 与 language 归档
         * \return 放入 Vertex、Pixel、Compute、Geometry、Hull 或 Domain 时返回 T3D_OK；其它 stage 返回 T3D_ERR_RES_INVALID_SHADER
         * \note 同一 keyword 的后续语言变体不再重复登记关键字。同一 keyword 与语言再次放入时覆盖该语言槽位。未知 stage 在返回错误前已把 keyword 写入列表，但不会放入任何 stage 集合
         */
        TResult addShaderVariant(const ShaderKeyword &keyword, ShaderVariantPtr variant);

        /**
         * \brief 从关键字列表和各 stage 集合中移除该 keyword，并把其中变体的 pass 置为 nullptr
         * \param [in] keyword : 要移除的关键字
         * \return 关键字在列表中时返回 T3D_OK；不在列表中时记录警告并返回 T3D_ERR_NOT_FOUND
         * \note 会处理 Vertex、Pixel、Compute、Geometry、Hull、Domain。集合项或变体为 nullptr 时跳过 setPass
         */
        TResult removeShaderVariant(const ShaderKeyword &keyword);

        /// 获取 Pass 名称
        TPROPERTY(RTTRFuncName="Name", RTTRFuncType="getter")
        const String &getName() const
        {
            return mName;
        }

        /// 获取 Tags 映射
        TPROPERTY(RTTRFuncName="Tags", RTTRFuncType="getter")
        const ShaderLabTags &getTags() const
        {
            return mTags;
        }
        
        /// 获取渲染状态，未设置时为 nullptr
        TPROPERTY(RTTRFuncName="RenderState", RTTRFuncType="getter")
        const RenderStatePtr &getRenderState() const
        {
            return mRenderState;
        }

        /// 设置渲染状态，state 可为 nullptr
        TPROPERTY(RTTRFuncName="RenderState", RTTRFuncType="setter")
        void setRenderState(const RenderStatePtr &state)
        {
            mRenderState = state;
        }

        /// 获取当前关键字
        TPROPERTY(RTTRFuncName="CurrentKeyword", RTTRFuncType="getter")
        const ShaderKeyword &getCurrentKeyword() const
        {
            return mCurrentKeyword;
        }

        /// 设置当前关键字。只写入成员，不切换变体，也不调用 generate()
        TPROPERTY(RTTRFuncName="CurrentKeyword", RTTRFuncType="setter")
        void setCurrentKeyword(const ShaderKeyword &keyword)
        {
            mCurrentKeyword = keyword;
        }

        /// 获取已登记的 shader 关键字列表
        TPROPERTY(RTTRFuncName="Keywords", RTTRFuncType="getter")
        const ShaderKeywords &getShaderKeywords() const
        {
            return mKeywords;
        }

        /// 获取 Vertex Shader 变体集合，key 为 ShaderKeyword
        TPROPERTY(RTTRFuncName="VertexShaders", RTTRFuncType="getter")
        const ShaderVariantSets &getVertexShaders() const
        {
            return mVertexShaders;
        }

        /// 获取 Pixel Shader 变体集合，key 为 ShaderKeyword
        TPROPERTY(RTTRFuncName="PixelShaders", RTTRFuncType="getter")
        const ShaderVariantSets &getPixelShaders() const
        {
            return mPixelShaders;
        }

        /// 获取 Geometry Shader 变体集合，key 为 ShaderKeyword
        TPROPERTY(RTTRFuncName="GeometryShaders", RTTRFuncType="getter")
        const ShaderVariantSets &getGeometryShaders() const
        {
            return mGeometryShaders;
        }

        /// 获取 Hull Shader 变体集合，key 为 ShaderKeyword
        TPROPERTY(RTTRFuncName="HullShaders", RTTRFuncType="getter")
        const ShaderVariantSets &getHullShaders() const
        {
            return mHullShaders;
        }

        /// 获取 Domain Shader 变体集合，key 为 ShaderKeyword
        TPROPERTY(RTTRFuncName="DomainShaders", RTTRFuncType="getter")
        const ShaderVariantSets &getDomainShaders() const
        {
            return mDomainShaders;
        }

        /// 获取 Compute Shader 变体集合，key 为 ShaderKeyword
        TPROPERTY(RTTRFuncName="ComputeShaders", RTTRFuncType="getter")
        const ShaderVariantSets &getComputeShaders() const
        {
            return mComputeShaders;
        }
    private:
        /// 默认构造为空名称并 generate 当前关键字；private 并由 TRTTI_FRIEND 开放给 RTTR
        Pass() : Pass("") {}

        /// 设置 Pass 名称
        TPROPERTY(RTTRFuncName="Name", RTTRFuncType="setter")
        void setName(const String &name)
        {
            mName = name;
        }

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
        
        /// 替换 shader 关键字列表。只写入成员，不切换变体
        TPROPERTY(RTTRFuncName="Keywords", RTTRFuncType="setter")
        void getShaderKeywords(const ShaderKeywords &keywords)
        {
            mKeywords = keywords;
        }

        /// 替换 Vertex Shader 变体集合。只赋值，不更新变体的 pass 指针
        TPROPERTY(RTTRFuncName="VertexShaders", RTTRFuncType="setter")
        void setVertexShaders(const ShaderVariantSets &variants)
        {
            mVertexShaders = variants;
        }

        /// 替换 Pixel Shader 变体集合。只赋值，不更新变体的 pass 指针
        TPROPERTY(RTTRFuncName="PixelShaders", RTTRFuncType="setter")
        void setPixelShaders(const ShaderVariantSets &variants)
        {
            mPixelShaders = variants;
        }

        /// 替换 Geometry Shader 变体集合。只赋值，不更新变体的 pass 指针
        TPROPERTY(RTTRFuncName="GeometryShaders", RTTRFuncType="setter")
        void setGeometryShaders(const ShaderVariantSets &variants)
        {
            mGeometryShaders = variants;
        }

        /// 替换 Hull Shader 变体集合。只赋值，不更新变体的 pass 指针
        TPROPERTY(RTTRFuncName="HullShaders", RTTRFuncType="setter")
        void setHullShaders(const ShaderVariantSets &variants)
        {
            mHullShaders = variants;
        }

        /// 替换 Domain Shader 变体集合。只赋值，不更新变体的 pass 指针
        TPROPERTY(RTTRFuncName="DomainShaders", RTTRFuncType="setter")
        void setDomainShaders(const ShaderVariantSets &variants)
        {
            mDomainShaders = variants;
        }

        /// 替换 Compute Shader 变体集合。只赋值，不更新变体的 pass 指针
        TPROPERTY(RTTRFuncName="ComputeShaders", RTTRFuncType="setter")
        void setComputeShaders(const ShaderVariantSets &variants)
        {
            mComputeShaders = variants;
        }
    protected:
        /**
         * \brief 以指定名称构造，并对空的当前关键字调用 generate()
         * \param [in] name : Pass 名称
         */
        Pass(const String &name);

        /// 为各 stage 集合里的非空变体调用 setPass(this)；跳过 nullptr 集合与变体
        void onPostLoad() override;

        /// 遍历全部 Tags，逐个调用 toTagValue
        void toTagValues();
        
        /**
         * \brief 解析单个 Tag。仅 LightMode 会更新光照模式
         * \param [in] key : Tag 键
         * \param [in] value : Tag 值
         * \note 识别 ShadowCaster、ForwardBase、ForwardAdd。其它键或无法识别的 LightMode 值不修改已有光照模式
         */
        void toTagValue(const String &key, const String &value);

        /**
         * \brief 按 Tag 键恢复内置字段默认值
         * \param [in] key : Tag 键
         * \note 仅 LightMode 会把光照模式设为 kBuiltinLightModeNone
         */
        void resetTagValue(const String &key);
        
    protected:
        /// 所属 Technique，未设置时为 nullptr
        Technique           *mTech {nullptr};
        
        /// Pass 名称
        String              mName {};
        /// Shader 名称。本类只在 clone 时复制
        String              mShaderName {};
        /// Tags 映射
        ShaderLabTags       mTags {};
        /// 渲染状态，未设置时为 nullptr
        RenderStatePtr      mRenderState {nullptr};

        /// 光照模式。默认 kBuiltinLightModeNone，由 LightMode Tag 解析
        uint32_t            mLightMode {ShaderLab::kBuiltinLightModeNone};

        /// 当前关键字。构造时 generate()，PassInstance 创建时用作初始关键字
        ShaderKeyword       mCurrentKeyword {};
        
        /// 已登记的 shader 关键字
        ShaderKeywords      mKeywords {};
        /// Vertex Shader：关键字到多语言变体集合
        ShaderVariantSets   mVertexShaders {};
        /// Pixel Shader：关键字到多语言变体集合
        ShaderVariantSets   mPixelShaders {};
        /// Geometry Shader：关键字到多语言变体集合
        ShaderVariantSets   mGeometryShaders {};
        /// Hull Shader：关键字到多语言变体集合
        ShaderVariantSets   mHullShaders {};
        /// Domain Shader：关键字到多语言变体集合
        ShaderVariantSets   mDomainShaders {};
        /// Compute Shader：关键字到多语言变体集合
        ShaderVariantSets   mComputeShaders {};
        
        /// 关键字脏标记，默认 false。本类只在 clone 时复制
        bool                mIsKeywordDirty {false};
    };
}


#endif    /*__T3D_PASS_H__*/
