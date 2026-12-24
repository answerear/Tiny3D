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

#ifndef __T3D_TECHNIQUE_INSTANCE_H__
#define __T3D_TECHNIQUE_INSTANCE_H__


#include "T3DTypedef.h"
#include "Render/T3DRenderConstant.h"


namespace Tiny3D
{
    /**
     * \brief Technique 的运行时实例：按 LightMode 索引 PassInstance，并转发关键字切换与常量设置
     */
    class T3D_ENGINE_API TechniqueInstance : public Object
    {
    public:
        /**
         * \brief 创建 TechniqueInstance，并为 Technique 的每个 Pass 创建 PassInstance
         * \param [in] parent : 所属 Material，可为 nullptr
         * \param [in] tech : 对应的 Technique。构造时会调用 tech->getPasses()
         * \return 新建的 TechniqueInstance
         * \note 以 Pass::getLightMode 为键 emplace。同一 LightMode 已存在时保留先创建的实例，后创建的 PassInstance 随临时对象释放
         */
        static TechniqueInstancePtr create(Material *parent, TechniquePtr tech);

        /// 清空 PassInstance 映射
        ~TechniqueInstance() override;

        /**
         * \brief 默认构造新实例并调用 cloneProperties
         * \param [in] material : 传给 cloneProperties 的 Material
         * \return cloneProperties 失败时返回 nullptr，否则返回新实例
         * \note 当前 cloneProperties 恒返回 T3D_OK
         */
        TechniqueInstancePtr clone(Material *material) const;

        /// 获取所属 Material，未设置时为 nullptr
        Material *getMaterial() const { return mMaterial; }
        
        /// 获取对应的 Technique，未设置时为 nullptr
        TechniquePtr getTechnique() const { return mTechnique; }

        /// 获取 PassInstance 映射，key 为 LightMode
        const PassInstances &getPassInstances() const { return mPassInstances; }

        /**
         * \brief 让每个 PassInstance 按 enable/disable 列表切换关键字，成功后记下 enable 列表
         * \param [in] enableKeys : 要启用的宏名
         * \param [in] disableKeys : 要禁用的宏名
         * \return 调用成功返回 T3D_OK；某个 PassInstance 失败时停止并返回该错误码
         * \note 仅在某次切换成功后把 mEnabledKeywords 设为 enableKeys。不写入 mDisabledKeywords。映射为空时不修改 mEnabledKeywords
         */
        TResult switchKeywords(const StringArray &enableKeys, const StringArray &disableKeys);

        /**
         * \brief 让每个 PassInstance 切换到指定关键字
         * \param [in] keywrod : 目标 ShaderKeyword
         * \return 调用成功返回 T3D_OK；某个 PassInstance::switchKeyword 失败时停止并返回该错误码
         * \note 不修改 mEnabledKeywords 与 mDisabledKeywords
         */
        TResult switchKeywords(const ShaderKeyword &keywrod);

        /// 获取最近一次字符串列表版 switchKeywords 成功写入的 enable 列表
        const StringArray &getEnabledKeywords() const { return mEnabledKeywords; }

        /// 获取 disabled 关键字列表。本类实现中没有任何写入
        const StringArray &getDisabledKeywords() const { return mDisabledKeywords; }

        /**
         * \brief 向映射中的每个 PassInstance 设置 bool 常量
         * \param [in] name : 常量名称
         * \param [in] value : 常量值
         */
        void setBool(const String &name, bool value);

        /**
         * \brief 向映射中的每个 PassInstance 设置 bool 数组常量
         * \param [in] name : 常量名称
         * \param [in] values : 常量值数组
         */
        void setBoolArray(const String &name, const BoolArray &values);

        /**
         * \brief 向映射中的每个 PassInstance 设置 float 常量
         * \param [in] name : 常量名称
         * \param [in] value : 常量值
         */
        void setFloat(const String &name, float32_t value);

        /**
         * \brief 向映射中的每个 PassInstance 设置 float 数组常量
         * \param [in] name : 常量名称
         * \param [in] values : 常量值数组
         */
        void setFloatArray(const String &name, const FloatArray &values);

        /**
         * \brief 向映射中的每个 PassInstance 设置 int 常量
         * \param [in] name : 常量名称
         * \param [in] value : 常量值
         */
        void setInteger(const String &name, int32_t value);

        /**
         * \brief 向映射中的每个 PassInstance 设置 int 数组常量
         * \param [in] name : 常量名称
         * \param [in] values : 常量值数组
         */
        void setIntArray(const String &name, const IntArray &values);

        /**
         * \brief 向映射中的每个 PassInstance 设置颜色常量
         * \param [in] name : 常量名称
         * \param [in] value : 颜色值
         */
        void setColor(const String &name, const ColorRGBA &value);

        /**
         * \brief 向映射中的每个 PassInstance 设置颜色数组常量
         * \param [in] name : 常量名称
         * \param [in] values : 颜色数组
         */
        void setColorArray(const String &name, const ColorArray &values);
        
        /**
         * \brief 向映射中的每个 PassInstance 设置 Vector4 常量
         * \param [in] name : 常量名称
         * \param [in] value : 向量值
         */
        void setVector(const String &name, const Vector4 &value);

        /**
         * \brief 向映射中的每个 PassInstance 设置 Vector4 数组常量
         * \param [in] name : 常量名称
         * \param [in] values : 向量数组
         */
        void setVectorArray(const String &name, const Vector4Array &values);

        /**
         * \brief 向映射中的每个 PassInstance 设置 Matrix4 常量
         * \param [in] name : 常量名称
         * \param [in] value : 矩阵值
         */
        void setMatrix(const String &name, const Matrix4 &value);

        /**
         * \brief 向映射中的每个 PassInstance 设置 Matrix4 数组常量
         * \param [in] name : 常量名称
         * \param [in] values : 矩阵数组
         */
        void setMatrixArray(const String &name, const Matrix4Array &values);

        /**
         * \brief 向映射中的每个 PassInstance 写入原始常量数据
         * \param [in] name : 常量名称
         * \param [in] data : 数据指针
         * \param [in] dataSize : 数据字节数
         */
        void setData(const String &name, const void *data, uint32_t dataSize);

        /**
         * \brief 向映射中的每个 PassInstance 设置纹理
         * \param [in] name : 采样器或纹理名称
         * \param [in] uuid : 纹理资源 UUID
         * \param [in] subresource : 可选纹理子资源范围，默认整张纹理
         */
        void setTexture(const String &name, const UUID &uuid,
            const TextureSubresource &subresource = TextureSubresource());

        /**
         * \brief 向映射中的每个 PassInstance 直接设置纹理对象与可选子资源范围
         * \param [in] name : 采样器或纹理名称
         * \param [in] texture : 纹理对象指针（nullptr 表示解绑）
         * \param [in] subresource : 可选纹理子资源范围，默认整张纹理
         */
        void setTexture(const String &name, Texture *texture,
            const TextureSubresource &subresource = TextureSubresource());

        /**
         * \brief 向映射中的每个 PassInstance 设置可写纹理（UAV）
         * \param [in] name : UAV 参数名（u# 寄存器）
         * \param [in] texture : 目标纹理（nullptr 表示解绑）
         * \param [in] subresource : 可选子资源范围，默认 mip 0
         */
        void setRWTexture(const String &name, Texture *texture,
            const TextureSubresource &subresource = TextureSubresource());

        /**
         * \brief 向映射中的每个 PassInstance 设置可写缓冲（UAV）
         * \param [in] name : UAV 参数名（u# 寄存器）
         * \param [in] buffer : 目标可读写缓冲（nullptr 表示解绑）
         * \param [in] initialCount : 隐藏计数器初始值，默认 kKeepUAVCounter
         */
        void setRWBuffer(const String &name, RenderBuffer *buffer,
            uint32_t initialCount = kKeepUAVCounter);
        
    protected:
        /// 默认构造，供 clone 使用
        TechniqueInstance() = default;
        
        /**
         * \brief 记录所属 Material 与 Technique，并为每个 Pass 创建按 LightMode 索引的 PassInstance
         * \param [in] parent : 所属 Material，可为 nullptr
         * \param [in] tech : 对应的 Technique。会调用 tech->getPasses()
         * \note 同一 LightMode 已存在时 emplace 不覆盖，先创建的 PassInstance 保留
         */
        TechniqueInstance(Material *parent, TechniquePtr tech);

        /**
         * \brief 复制 Technique，并 clone 源映射中的每个 PassInstance
         * \param [in] material : 为 nullptr 时把所属 Material 设为 nullptr；非 nullptr 时改为源实例的 Material，不采用本参数指向的对象
         * \param [in] src : 源 TechniqueInstance
         * \return 当前实现恒返回 T3D_OK
         * \note 不复制 mEnabledKeywords 与 mDisabledKeywords。PassInstance 以源映射的键 emplace
         */
        TResult cloneProperties(Material *material, const TechniqueInstance * const src);
        
    protected:
        /// 所属 Material，未设置时为 nullptr
        Material        *mMaterial {nullptr};
        
        /// 对应的 Technique，未设置时为 nullptr
        TechniquePtr    mTechnique {nullptr};
        /// PassInstance 映射，key 为 LightMode。同一键只保留先插入的实例
        PassInstances   mPassInstances {};
        /// 最近一次字符串列表版 switchKeywords 成功后写入的 enable 列表
        StringArray     mEnabledKeywords {};
        /// disabled 关键字列表。本类实现中没有写入
        StringArray     mDisabledKeywords {};
    };
}


#endif  /*__T3D_TECHNIQUE_INSTANCE_H__*/
