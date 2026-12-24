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

#ifndef __T3D_PASS_INSTANCE_H__
#define __T3D_PASS_INSTANCE_H__


#include "T3DTypedef.h"
#include "Material/T3DShaderKeyword.h"
#include "Material/T3DShaderVariantInstance.h"


namespace Tiny3D
{
    /**
     * \brief Pass 的运行时实例：按当前关键字持有各 stage 的 ShaderVariantInstance，并转发常量与绑定
     */
    class T3D_ENGINE_API PassInstance : public Object
    {
    public:
        /**
         * \brief 创建 PassInstance。pass 非空时复制其当前关键字并切换各 stage 变体
         * \param [in] parent : 所属 TechniqueInstance，可为 nullptr
         * \param [in] pass : 对应的 Pass。为 nullptr 时不切换关键字
         * \return 新建的 PassInstance
         */
        static PassInstancePtr create(TechniqueInstance *parent, PassPtr pass);

        /// 析构函数
        virtual ~PassInstance() = default;

        /**
         * \brief 默认构造新实例并调用 cloneProperties
         * \param [in] parent : 传给 cloneProperties 的 TechniqueInstance
         * \return cloneProperties 失败时返回 nullptr，否则返回新实例
         * \note 新实例指针为空时不调用 cloneProperties，直接返回 nullptr。当前 cloneProperties 恒返回 T3D_OK
         */
        PassInstancePtr clone(TechniqueInstance *parent) const;

        /// 获取所属 TechniqueInstance，未设置时为 nullptr
        TechniqueInstance *getTechInstance() const { return mTechInstance; }

        /// 获取对应的 Pass，未设置时为 nullptr
        PassPtr getPass() const { return mPass; }

        /// 获取当前关键字
        const ShaderKeyword &getCurrentKeyword() const { return mCurrentKeyword; }

        /**
         * \brief 在当前关键字上启用和禁用宏名；生成 hash 后若与当前不同则切换变体
         * \param [in] enableKeys : 要加入当前关键字的宏名
         * \param [in] disableKeys : 要从当前关键字移除的宏名
         * \return 关键字未变化时返回 T3D_OK；否则返回 switchKeyword 的结果
         * \note 先加入全部 enableKeys，再移除全部 disableKeys，然后 generate()。同名同时出现时以禁用为准。比较使用 generate 后的 hash。当前 switchKeyword 恒返回 T3D_OK
         */
        TResult switchKeywords(const StringArray &enableKeys, const StringArray &disableKeys);

        /**
         * \brief 按关键字为各 stage 准备变体实例，全部调用返回成功后再写回当前变体与当前关键字
         * \param [in] keyword : 目标关键字
         * \return 调用成功返回 T3D_OK。任一 stage 的 switchShaderVariants 失败时不写回，并返回该错误码
         * \note 从 mPass 读取各 stage 集合，本函数不检查 mPass 是否为空。switchShaderVariants 当前恒返回 T3D_OK，因此总会写回。某 stage 集合为空时该 stage 变为 nullptr；集合非空但没有该关键字时保留该 stage 原实例
         */
        TResult switchKeyword(const ShaderKeyword &keyword);

        /// 获取当前 Vertex Shader 变体实例，无匹配或尚未切换时为 nullptr
        ShaderVariantInstance *getCurrentVertexShader() const { return mCurrentVS; }

        /// 获取当前 Hull Shader 变体实例，无匹配或尚未切换时为 nullptr
        ShaderVariantInstance *getCurrentHullShader() const { return mCurrentHS; }

        /// 获取当前 Domain Shader 变体实例，无匹配或尚未切换时为 nullptr
        ShaderVariantInstance *getCurrentDomainShader() const { return mCurrentDS; }

        /// 获取当前 Geometry Shader 变体实例，无匹配或尚未切换时为 nullptr
        ShaderVariantInstance *getCurrentGeometryShader() const { return mCurrentGS; }

        /// 获取当前 Pixel Shader 变体实例，无匹配或尚未切换时为 nullptr
        ShaderVariantInstance *getCurrentPixelShader() const { return mCurrentPS; }

        /// 获取当前 Compute Shader 变体实例，无匹配或尚未切换时为 nullptr
        ShaderVariantInstance *getCurrentComputeShader() const { return mCurrentCS; }

        /**
         * \brief 把当前各 stage 的常量缓冲、采样器、像素缓冲、UAV 和 shader 绑到 RHI 上下文
         * \param [in] ctx : 目标 RHI 上下文。为 nullptr 时返回 T3D_ERR_INVALID_PARAM
         * \param [in] material : 仅作空指针校验。为 nullptr 时返回 T3D_ERR_INVALID_PARAM；本函数不读取材质成员
         * \return ctx 或 material 为 nullptr 时返回 T3D_ERR_INVALID_PARAM，否则返回 T3D_OK
         * \note 某 stage 当前变体为 nullptr 时跳过该 stage 的常量、采样器与像素缓冲。采样器与像素缓冲各自在非空时才绑定。
         *       纯 Compute Pass 仅绑定 CS 相关资源与计算着色器，不改写图形阶段绑定
         */
        TResult bind(RHIContext *ctx, Material *material);

        /**
         * \brief 绑定当前 Compute Shader 及其 CB/SRV/Sampler/UAV 并派发线程组，派发后自动执行 uavBarrier 并解绑本次占用的 CS 资源
         * \param [in] ctx : 目标 RHI 上下文，不可为 nullptr
         * \param [in] material : 所属材质，不可为 nullptr
         * \param [in] groupsX : X 维线程组数
         * \param [in] groupsY : Y 维线程组数（默认 1）
         * \param [in] groupsZ : Z 维线程组数（默认 1）
         * \return 成功返回 T3D_OK；参数无效或无当前 Compute Shader 返回 T3D_ERR_INVALID_PARAM
         */
        TResult dispatch(RHIContext *ctx, Material *material,
            uint32_t groupsX, uint32_t groupsY = 1, uint32_t groupsZ = 1);

        /**
         * \brief 向当前各 stage 的非空变体实例设置 bool 常量
         * \param [in] name : 常量名称
         * \param [in] value : 常量值
         */
        void setBool(const String &name, bool value);

        /**
         * \brief 向当前各 stage 的非空变体实例设置 bool 数组常量
         * \param [in] name : 常量名称
         * \param [in] values : 常量值数组
         */
        void setBoolArray(const String &name, const BoolArray &values);

        /**
         * \brief 向当前各 stage 的非空变体实例设置 float 常量
         * \param [in] name : 常量名称
         * \param [in] value : 常量值
         */
        void setFloat(const String &name, float32_t value);

        /**
         * \brief 向当前各 stage 的非空变体实例设置 float 数组常量
         * \param [in] name : 常量名称
         * \param [in] values : 常量值数组
         */
        void setFloatArray(const String &name, const FloatArray &values);

        /**
         * \brief 向当前各 stage 的非空变体实例设置 int 常量
         * \param [in] name : 常量名称
         * \param [in] value : 常量值
         */
        void setInteger(const String &name, int32_t value);

        /**
         * \brief 向当前各 stage 的非空变体实例设置 int 数组常量
         * \param [in] name : 常量名称
         * \param [in] values : 常量值数组
         */
        void setIntArray(const String &name, const IntArray &values);

        /**
         * \brief 向当前各 stage 的非空变体实例设置颜色常量
         * \param [in] name : 常量名称
         * \param [in] value : 颜色值
         */
        void setColor(const String &name, const ColorRGBA &value);

        /**
         * \brief 向当前各 stage 的非空变体实例设置颜色数组常量
         * \param [in] name : 常量名称
         * \param [in] values : 颜色数组
         */
        void setColorArray(const String &name, const ColorArray &values);
        
        /**
         * \brief 向当前各 stage 的非空变体实例设置 Vector4 常量
         * \param [in] name : 常量名称
         * \param [in] value : 向量值
         */
        void setVector(const String &name, const Vector4 &value);

        /**
         * \brief 向当前各 stage 的非空变体实例设置 Vector4 数组常量
         * \param [in] name : 常量名称
         * \param [in] values : 向量数组
         */
        void setVectorArray(const String &name, const Vector4Array &values);

        /**
         * \brief 向当前各 stage 的非空变体实例设置 Matrix4 常量
         * \param [in] name : 常量名称
         * \param [in] value : 矩阵值
         */
        void setMatrix(const String &name, const Matrix4 &value);

        /**
         * \brief 向当前各 stage 的非空变体实例设置 Matrix4 数组常量
         * \param [in] name : 常量名称
         * \param [in] values : 矩阵数组
         */
        void setMatrixArray(const String &name, const Matrix4Array &values);

        /**
         * \brief 向当前各 stage 的非空变体实例写入原始常量数据
         * \param [in] name : 常量名称
         * \param [in] data : 数据指针。本函数不检查是否为 nullptr
         * \param [in] dataSize : 数据字节数
         */
        void setData(const String &name, const void *data, uint32_t dataSize);

        /**
         * \brief 向当前各 stage 的非空变体实例设置纹理
         * \param [in] name : 采样器或纹理名称
         * \param [in] uuid : 纹理资源 UUID
         * \param [in] subresource : 可选纹理子资源范围，默认整张纹理
         */
        void setTexture(const String &name, const UUID &uuid,
            const TextureSubresource &subresource = TextureSubresource());

        /**
         * \brief 向当前各 stage 的非空变体实例直接设置纹理对象与可选子资源范围
         * \param [in] name : 采样器或纹理名称
         * \param [in] texture : 纹理对象指针（nullptr 表示解绑）
         * \param [in] subresource : 可选纹理子资源范围，默认整张纹理
         */
        void setTexture(const String &name, Texture *texture,
            const TextureSubresource &subresource = TextureSubresource());

        /**
         * \brief 向当前各 stage 的非空变体实例设置可写纹理（UAV）
         * \param [in] name : UAV 参数名（u# 寄存器）
         * \param [in] texture : 目标纹理（nullptr 表示解绑）
         * \param [in] subresource : 可选子资源范围，默认 mip 0
         */
        void setRWTexture(const String &name, Texture *texture,
            const TextureSubresource &subresource = TextureSubresource());

        /**
         * \brief 向当前各 stage 的非空变体实例设置可写缓冲（UAV）
         * \param [in] name : UAV 参数名（u# 寄存器）
         * \param [in] buffer : 目标可读写缓冲（nullptr 表示解绑）
         * \param [in] initialCount : 隐藏计数器初始值，默认 kKeepUAVCounter
         */
        void setRWBuffer(const String &name, RenderBuffer *buffer,
            uint32_t initialCount = kKeepUAVCounter);
        
    protected:
        /// 默认构造，供 clone 使用
        PassInstance() = default;
        
        /**
         * \brief 记录所属 TechniqueInstance 与 Pass。pass 非空时按 Pass 的当前关键字切换变体
         * \param [in] parent : 所属 TechniqueInstance，可为 nullptr
         * \param [in] pass : 对应的 Pass。为 nullptr 时不切换关键字
         */
        PassInstance(TechniqueInstance *parent, PassPtr pass);

        /**
         * \brief 复制 Pass、当前关键字，并克隆各 stage 的 ShaderVariantInstance
         * \param [in] parent : 非 nullptr 时作为所属 TechniqueInstance；为 nullptr 时改用 src 的所属实例
         * \param [in] src : 源 PassInstance
         * \return 当前实现恒返回 T3D_OK
         * \note 某 stage 源实例为 nullptr 时，对应成员为 nullptr；非空时调用其 clone(this)
         */
        TResult cloneProperties(TechniqueInstance *parent, const PassInstance * const src);

        /**
         * \brief 在一个 stage 的变体集合中按关键字取当前着色语言变体，并创建 ShaderVariantInstance
         * \param [in] keyword : 目标关键字
         * \param [in] shaderVariants : 该 stage 的变体集合
         * \param [in,out] currentVariant : 集合为空时设为 nullptr；找到关键字时先清空，再在当前语言变体非空时创建新实例；集合非空但没有该关键字时不修改
         * \return 当前实现恒返回 T3D_OK
         * \note 集合项为 nullptr，或当前语言变体缺失时，currentVariant 保持为已清空的 nullptr。没有该关键字或语言不匹配时会打警告日志
         */
        TResult switchShaderVariants(const ShaderKeyword &keyword, const ShaderVariantSets &shaderVariants, ShaderVariantInstancePtr &currentVariant);

        /**
         * \brief shader 非空时调用其成员函数写入常量
         * \tparam Value_t : 常量值类型，原样传给成员函数
         * \tparam ShaderSetValue_t : ShaderVariantInstance 的成员函数指针类型
         * \param [in] shader : 目标变体实例。为 nullptr 时直接返回
         * \param [in] name : 常量名称
         * \param [in] value : 常量值
         * \param [in] shaderSetValue : 要调用的成员函数，形式为 (shader->*shaderSetValue)(name, value)
         */
        template <typename Value_t, typename ShaderSetValue_t>
        void setValue(ShaderVariantInstance *shader, const String &name, const Value_t &value, ShaderSetValue_t shaderSetValue)
        {
            if (shader != nullptr)
            {
                (shader->*shaderSetValue)(name, value);
            }
        }

        /**
         * \brief shader 非空时向其写入原始常量数据
         * \param [in] shader : 目标变体实例。为 nullptr 时直接返回
         * \param [in] name : 常量名称
         * \param [in] data : 数据指针
         * \param [in] size : 数据字节数
         */
        void setData(ShaderVariantInstance *shader, const String &name, const void *data, uint32_t size)
        {
            if (shader != nullptr)
            {
                shader->setData(name, data, size);
            }
        }

        /**
         * \brief shader 非空时向其设置纹理
         * \param [in] shader : 目标变体实例。为 nullptr 时直接返回
         * \param [in] name : 采样器或纹理名称
         * \param [in] uuid : 纹理资源 UUID
         * \param [in] subresource : 可选子资源范围
         */
        void setTexture(ShaderVariantInstance *shader, const String &name, const UUID &uuid,
            const TextureSubresource &subresource = TextureSubresource())
        {
            if (shader != nullptr)
            {
                shader->setTexture(name, uuid, subresource);
            }
        }

        /// shader 非空时向其直接设置纹理对象与子资源范围
        void setTexture(ShaderVariantInstance *shader, const String &name, Texture *texture,
            const TextureSubresource &subresource = TextureSubresource())
        {
            if (shader != nullptr)
            {
                shader->setTexture(name, texture, subresource);
            }
        }

        /// shader 非空时向其设置可写纹理（UAV）
        void setRWTexture(ShaderVariantInstance *shader, const String &name, Texture *texture,
            const TextureSubresource &subresource = TextureSubresource())
        {
            if (shader != nullptr)
            {
                shader->setRWTexture(name, texture, subresource);
            }
        }

        /// shader 非空时向其设置可写缓冲（UAV）
        void setRWBuffer(ShaderVariantInstance *shader, const String &name, RenderBuffer *buffer,
            uint32_t initialCount = kKeepUAVCounter)
        {
            if (shader != nullptr)
            {
                shader->setRWBuffer(name, buffer, initialCount);
            }
        }
        
    protected:
        /// 所属 TechniqueInstance，未设置时为 nullptr
        TechniqueInstance   *mTechInstance {nullptr};
        
        /// 对应的 Pass，未设置时为 nullptr
        PassPtr             mPass {nullptr};
        
        /// 当前关键字
        ShaderKeyword       mCurrentKeyword {};
        
        /// 当前 Vertex Shader 变体实例，无匹配时为 nullptr
        ShaderVariantInstancePtr    mCurrentVS {nullptr};
        /// 当前 Pixel Shader 变体实例，无匹配时为 nullptr
        ShaderVariantInstancePtr    mCurrentPS {nullptr};
        /// 当前 Geometry Shader 变体实例，无匹配时为 nullptr
        ShaderVariantInstancePtr    mCurrentGS {nullptr};
        /// 当前 Hull Shader 变体实例，无匹配时为 nullptr
        ShaderVariantInstancePtr    mCurrentHS {nullptr};
        /// 当前 Domain Shader 变体实例，无匹配时为 nullptr
        ShaderVariantInstancePtr    mCurrentDS {nullptr};
        /// 当前 Compute Shader 变体实例，无匹配时为 nullptr
        ShaderVariantInstancePtr    mCurrentCS {nullptr};
    };

    //--------------------------------------------------------------------------

    inline void PassInstance::setBool(const String &name, bool value)
    {
        setValue(mCurrentVS, name, value, &ShaderVariantInstance::setBool);
        setValue(mCurrentPS, name, value, &ShaderVariantInstance::setBool);
        setValue(mCurrentGS, name, value, &ShaderVariantInstance::setBool);
        setValue(mCurrentHS, name, value, &ShaderVariantInstance::setBool);
        setValue(mCurrentDS, name, value, &ShaderVariantInstance::setBool);
        setValue(mCurrentCS, name, value, &ShaderVariantInstance::setBool);
    }

    //--------------------------------------------------------------------------
    
    inline void PassInstance::setBoolArray(const String &name, const BoolArray &values)
    {
        setValue(mCurrentVS, name, values, &ShaderVariantInstance::setBoolArray);
        setValue(mCurrentPS, name, values, &ShaderVariantInstance::setBoolArray);
        setValue(mCurrentGS, name, values, &ShaderVariantInstance::setBoolArray);
        setValue(mCurrentHS, name, values, &ShaderVariantInstance::setBoolArray);
        setValue(mCurrentDS, name, values, &ShaderVariantInstance::setBoolArray);
        setValue(mCurrentCS, name, values, &ShaderVariantInstance::setBoolArray);
    }

    //--------------------------------------------------------------------------
    
    inline void PassInstance::setFloat(const String &name, float32_t value)
    {
        setValue(mCurrentVS, name, value, &ShaderVariantInstance::setFloat);
        setValue(mCurrentPS, name, value, &ShaderVariantInstance::setFloat);
        setValue(mCurrentGS, name, value, &ShaderVariantInstance::setFloat);
        setValue(mCurrentHS, name, value, &ShaderVariantInstance::setFloat);
        setValue(mCurrentDS, name, value, &ShaderVariantInstance::setFloat);
        setValue(mCurrentCS, name, value, &ShaderVariantInstance::setFloat);
    }

    //--------------------------------------------------------------------------
    
    inline void PassInstance::setFloatArray(const String &name, const FloatArray &values)
    {
        setValue(mCurrentVS, name, values, &ShaderVariantInstance::setFloatArray);
        setValue(mCurrentPS, name, values, &ShaderVariantInstance::setFloatArray);
        setValue(mCurrentGS, name, values, &ShaderVariantInstance::setFloatArray);
        setValue(mCurrentHS, name, values, &ShaderVariantInstance::setFloatArray);
        setValue(mCurrentDS, name, values, &ShaderVariantInstance::setFloatArray);
        setValue(mCurrentCS, name, values, &ShaderVariantInstance::setFloatArray);
    }

    //--------------------------------------------------------------------------
    
    inline void PassInstance::setInteger(const String &name, int32_t value)
    {
        setValue(mCurrentVS, name, value, &ShaderVariantInstance::setInteger);
        setValue(mCurrentPS, name, value, &ShaderVariantInstance::setInteger);
        setValue(mCurrentGS, name, value, &ShaderVariantInstance::setInteger);
        setValue(mCurrentHS, name, value, &ShaderVariantInstance::setInteger);
        setValue(mCurrentDS, name, value, &ShaderVariantInstance::setInteger);
        setValue(mCurrentCS, name, value, &ShaderVariantInstance::setInteger);
    }

    //--------------------------------------------------------------------------
    
    inline void PassInstance::setIntArray(const String &name, const IntArray &values)
    {
        setValue(mCurrentVS, name, values, &ShaderVariantInstance::setIntArray);
        setValue(mCurrentPS, name, values, &ShaderVariantInstance::setIntArray);
        setValue(mCurrentGS, name, values, &ShaderVariantInstance::setIntArray);
        setValue(mCurrentHS, name, values, &ShaderVariantInstance::setIntArray);
        setValue(mCurrentDS, name, values, &ShaderVariantInstance::setIntArray);
        setValue(mCurrentCS, name, values, &ShaderVariantInstance::setIntArray);
    }

    //--------------------------------------------------------------------------
    
    inline void PassInstance::setColor(const String &name, const ColorRGBA &value)
    {
        setValue(mCurrentVS, name, value, &ShaderVariantInstance::setColor);
        setValue(mCurrentPS, name, value, &ShaderVariantInstance::setColor);
        setValue(mCurrentGS, name, value, &ShaderVariantInstance::setColor);
        setValue(mCurrentHS, name, value, &ShaderVariantInstance::setColor);
        setValue(mCurrentDS, name, value, &ShaderVariantInstance::setColor);
        setValue(mCurrentCS, name, value, &ShaderVariantInstance::setColor);
    }

    //--------------------------------------------------------------------------
    
    inline void PassInstance::setColorArray(const String &name, const ColorArray &values)
    {
        setValue(mCurrentVS, name, values, &ShaderVariantInstance::setColorArray);
        setValue(mCurrentPS, name, values, &ShaderVariantInstance::setColorArray);
        setValue(mCurrentGS, name, values, &ShaderVariantInstance::setColorArray);
        setValue(mCurrentHS, name, values, &ShaderVariantInstance::setColorArray);
        setValue(mCurrentDS, name, values, &ShaderVariantInstance::setColorArray);
        setValue(mCurrentCS, name, values, &ShaderVariantInstance::setColorArray);
    }

    //--------------------------------------------------------------------------
    
    inline void PassInstance::setVector(const String &name, const Vector4 &value)
    {
        setValue(mCurrentVS, name, value, &ShaderVariantInstance::setVector);
        setValue(mCurrentPS, name, value, &ShaderVariantInstance::setVector);
        setValue(mCurrentGS, name, value, &ShaderVariantInstance::setVector);
        setValue(mCurrentHS, name, value, &ShaderVariantInstance::setVector);
        setValue(mCurrentDS, name, value, &ShaderVariantInstance::setVector);
        setValue(mCurrentCS, name, value, &ShaderVariantInstance::setVector);
    }

    //--------------------------------------------------------------------------
    
    inline void PassInstance::setVectorArray(const String &name, const Vector4Array &values)
    {
        setValue(mCurrentVS, name, values, &ShaderVariantInstance::setVectorArray);
        setValue(mCurrentPS, name, values, &ShaderVariantInstance::setVectorArray);
        setValue(mCurrentGS, name, values, &ShaderVariantInstance::setVectorArray);
        setValue(mCurrentHS, name, values, &ShaderVariantInstance::setVectorArray);
        setValue(mCurrentDS, name, values, &ShaderVariantInstance::setVectorArray);
        setValue(mCurrentCS, name, values, &ShaderVariantInstance::setVectorArray);
    }

    //--------------------------------------------------------------------------
    
    inline void PassInstance::setMatrix(const String &name, const Matrix4 &value)
    {
        setValue(mCurrentVS, name, value, &ShaderVariantInstance::setMatrix);
        setValue(mCurrentPS, name, value, &ShaderVariantInstance::setMatrix);
        setValue(mCurrentGS, name, value, &ShaderVariantInstance::setMatrix);
        setValue(mCurrentHS, name, value, &ShaderVariantInstance::setMatrix);
        setValue(mCurrentDS, name, value, &ShaderVariantInstance::setMatrix);
        setValue(mCurrentCS, name, value, &ShaderVariantInstance::setMatrix);
    }

    //--------------------------------------------------------------------------
    
    inline void PassInstance::setMatrixArray(const String &name, const Matrix4Array &values)
    {
        setValue(mCurrentVS, name, values, &ShaderVariantInstance::setMatrixArray);
        setValue(mCurrentPS, name, values, &ShaderVariantInstance::setMatrixArray);
        setValue(mCurrentGS, name, values, &ShaderVariantInstance::setMatrixArray);
        setValue(mCurrentHS, name, values, &ShaderVariantInstance::setMatrixArray);
        setValue(mCurrentDS, name, values, &ShaderVariantInstance::setMatrixArray);
        setValue(mCurrentCS, name, values, &ShaderVariantInstance::setMatrixArray);
    }
    
    //--------------------------------------------------------------------------

    inline void PassInstance::setData(const String &name, const void *data, uint32_t dataSize)
    {
        setData(mCurrentVS, name, data, dataSize);
        setData(mCurrentPS, name, data, dataSize);
        setData(mCurrentGS, name, data, dataSize);
        setData(mCurrentHS, name, data, dataSize);
        setData(mCurrentDS, name, data, dataSize);
        setData(mCurrentCS, name, data, dataSize);
    }

    //--------------------------------------------------------------------------

    inline void PassInstance::setTexture(const String &name, const UUID &uuid,
        const TextureSubresource &subresource)
    {
        setTexture(mCurrentVS, name, uuid, subresource);
        setTexture(mCurrentPS, name, uuid, subresource);
        setTexture(mCurrentGS, name, uuid, subresource);
        setTexture(mCurrentHS, name, uuid, subresource);
        setTexture(mCurrentDS, name, uuid, subresource);
        setTexture(mCurrentCS, name, uuid, subresource);
    }

    //--------------------------------------------------------------------------

    inline void PassInstance::setTexture(const String &name, Texture *texture,
        const TextureSubresource &subresource)
    {
        setTexture(mCurrentVS, name, texture, subresource);
        setTexture(mCurrentPS, name, texture, subresource);
        setTexture(mCurrentGS, name, texture, subresource);
        setTexture(mCurrentHS, name, texture, subresource);
        setTexture(mCurrentDS, name, texture, subresource);
        setTexture(mCurrentCS, name, texture, subresource);
    }

    //--------------------------------------------------------------------------

    inline void PassInstance::setRWTexture(const String &name, Texture *texture,
        const TextureSubresource &subresource)
    {
        setRWTexture(mCurrentVS, name, texture, subresource);
        setRWTexture(mCurrentPS, name, texture, subresource);
        setRWTexture(mCurrentGS, name, texture, subresource);
        setRWTexture(mCurrentHS, name, texture, subresource);
        setRWTexture(mCurrentDS, name, texture, subresource);
        setRWTexture(mCurrentCS, name, texture, subresource);
    }

    //--------------------------------------------------------------------------

    inline void PassInstance::setRWBuffer(const String &name, RenderBuffer *buffer,
        uint32_t initialCount)
    {
        setRWBuffer(mCurrentVS, name, buffer, initialCount);
        setRWBuffer(mCurrentPS, name, buffer, initialCount);
        setRWBuffer(mCurrentGS, name, buffer, initialCount);
        setRWBuffer(mCurrentHS, name, buffer, initialCount);
        setRWBuffer(mCurrentDS, name, buffer, initialCount);
        setRWBuffer(mCurrentCS, name, buffer, initialCount);
    }

    //--------------------------------------------------------------------------
}


#endif  /*__T3D_PASS_INSTANCE_H__*/
