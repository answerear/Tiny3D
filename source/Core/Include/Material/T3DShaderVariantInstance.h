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

#ifndef __T3D_SHADER_VARIANT_INSTANCE_H__
#define __T3D_SHADER_VARIANT_INSTANCE_H__


#include "T3DShaderVariant.h"
#include "T3DTypedef.h"
#include "Render/T3DRenderConstant.h"


namespace Tiny3D
{
    /**
     * \brief ShaderVariant 的运行时副本：CPU 常量缓冲、纹理查找表，以及对应的 RHI 缓冲与采样器
     */
    class T3D_ENGINE_API ShaderVariantInstance : public Object
    {
    public:
        /**
         * \brief 创建实例并按反射参数分配常量缓冲、采样器与纹理槽
         * \param [in] parent : 所属 PassInstance，可以为 nullptr
         * \param [in] shaderVariant : 提供常量与采样器反射参数。构造函数会解引用它
         * \return 新建的 ShaderVariantInstance
         */
        static ShaderVariantInstancePtr create(PassInstance *parent, ShaderVariantPtr shaderVariant);

        /// 默认析构
        ~ShaderVariantInstance() override = default;

        /**
         * \brief 默认构造一个新实例，再复制本实例的属性
         * \param [in] parent : 传给 cloneProperties。可以为 nullptr，此时新实例沿用源实例的 PassInstance
         * \return cloneProperties 成功时返回新实例。新实例为空，或 cloneProperties 返回失败时返回 nullptr
         */
        ShaderVariantInstancePtr clone(PassInstance *parent) const;

        /// 返回所属 PassInstance，未设置时为 nullptr
        PassInstance *getPassInstance() const { return mPassInstance; }

        /// 返回构造或复制时保存的 ShaderVariant
        ShaderVariantPtr getShaderVariant() const { return mShaderVariant; }

        /// 返回 RHI 常量缓冲数组，与 CPU 侧常量缓冲按下标对应
        const ConstantBuffers &getConstantBuffers() const { return mConstantBuffers; }

        /// 返回采样器数组。下标为 sampler binding 减去 getSamplerStartSlot()
        const Samplers &getSamplers() const { return mSamplers; }

        /// 返回像素缓冲数组。下标为纹理 binding 减去 getPixelBufferStartSlot()；未 setTexture 的槽为 nullptr
        const PixelBuffers &getPixelBuffers() const { return mPixelBuffers; }

        /// 返回像素缓冲对应的子资源范围数组，与 getPixelBuffers() 平行
        const TextureSubresources &getPixelBufferSubresources() const { return mPixelBufferSubresources; }

        /// 有采样器参数时返回最小 sampler binding，否则返回 0
        uint32_t getSamplerStartSlot() const { return mSamplerStartSlot; }

        /// 有纹理参数时返回最小纹理 binding，否则返回 0
        uint32_t getPixelBufferStartSlot() const { return mPixelBufferStartSlot; }

        /// 返回 UAV 缓冲数组。下标为 u# binding 减去 getUAVStartSlot()；未 setRWTexture / setRWBuffer 的槽为 nullptr
        const UnorderedAccessBuffers &getUAVBuffers() const { return mUAVBuffers; }

        /// 返回 UAV 初始计数数组，与 getUAVBuffers() 平行
        const UAVInitialCounts &getUAVInitialCounts() const { return mUAVInitialCounts; }

        /// 返回 UAV 纹理子资源范围数组，与 getUAVBuffers() 平行
        const TextureSubresources &getUAVSubresources() const { return mUAVSubresources; }

        /// 有 UAV 参数时返回最小 u# binding，否则返回 0
        uint32_t getUAVStartSlot() const { return mUAVStartSlot; }

        /**
         * \brief 把每块脏的 CPU 常量缓冲写回对应的 RHI 常量缓冲并清脏标记
         * \param [out] startSlot : 这些 RHI 缓冲 binding 的最小值。一块都没有时为 uint32_t 的最大值
         * \return 调用成功返回 T3D_OK
         */
        TResult updateConstantBuffers(uint32_t &startSlot);

        /**
         * \brief 更新除 excludedIndex 之外仍为脏的常量缓冲块并清脏标记，同时返回最小 binding 槽位
         * \param [in] excludedIndex : 跳过上传的块下标（例如已被环形 CB 替代的 Tiny3DPerDraw）
         * \param [out] startSlot : 所有 RHI 缓冲 binding 的最小值
         * \return 调用成功返回 T3D_OK
         */
        TResult updateConstantBuffersExcluding(size_t excludedIndex, uint32_t &startSlot);

        /**
         * \brief 判断除 excludedIndex 之外是否仍有脏常量缓冲块
         */
        bool hasDirtyConstantBuffersExcluding(size_t excludedIndex) const;

        /**
         * \brief 按 cbuffer 名称查找其在 getConstantBuffers() 中的下标
         * \param [in] cbufferName : cbuffer 名称（如 "Tiny3DPerDraw"）
         * \return 找到返回非负下标，未找到返回 -1
         */
        int32_t findConstantBufferIndex(const String &cbufferName) const;

        /**
         * \brief 返回所有常量缓冲 binding 的最小值，无缓冲时返回 UINT32_MAX
         */
        uint32_t getConstantBufferStartSlot() const;

        /**
         * \brief 按名称把 bool 写入 cbuffer
         * \param [in] name : 常量名称
         * \param [in] value : 要写入的值
         * \remarks 反射中没有该名称，或反射字节数不等于 sizeof(bool) 时不写入
         */
        void setBool(const String &name, bool value);

        /**
         * \brief 按名称从 cbuffer 读取 bool
         * \param [in] name : 常量名称
         * \return 读到的值。名称不存在或反射字节数不等于 sizeof(bool) 时返回 false
         */
        bool getBool(const String &name) const;

        /**
         * \brief 常量反射表里是否有该名称
         * \param [in] name : 常量名称
         * \return 能在常量参数中找到该名称，且其 cbuffer 已在查找表中时返回 true。不检查数据类型是不是 bool
         */
        bool hasBool(const String &name) const;

        /**
         * \brief 按名称把 bool 数组写入 cbuffer
         * \param [in] name : 常量名称
         * \param [in] values : 要写入的数组
         * \remarks 名称不存在，或反射字节数不等于 values.size() * sizeof(bool) 时不写入
         */
        void setBoolArray(const String &name, const BoolArray &values);

        /**
         * \brief 按名称把 cbuffer 里的字节拷成 bool 数组
         * \param [in] name : 常量名称
         * \param [in] values : 不读取
         * \return 名称存在时，按反射字节数从 cbuffer 拷出的数组；否则返回空数组
         */
        BoolArray getBoolArray(const String &name, const BoolArray &values) const;

        /**
         * \brief 按名称把 int32 写入 cbuffer
         * \param [in] name : 常量名称
         * \param [in] value : 要写入的值
         * \remarks 反射中没有该名称，或反射字节数不等于 sizeof(int32_t) 时不写入
         */
        void setInteger(const String &name, int32_t value);

        /**
         * \brief 按名称从 cbuffer 读取 int32
         * \param [in] name : 常量名称
         * \return 读到的值。名称不存在或反射字节数不等于 sizeof(int32_t) 时返回 0
         */
        int32_t getInteger(const String &name) const;

        /**
         * \brief 按名称把 int32 数组写入 cbuffer
         * \param [in] name : 常量名称
         * \param [in] values : 要写入的数组。写入字节数为 values.size() * sizeof(int32_t)
         * \remarks 名称不存在，或上述字节数与反射大小不一致时不写入
         */
        void setIntArray(const String &name, const IntArray &values);

        /**
         * \brief 按名称把 cbuffer 里的字节拷成 int32 数组
         * \param [in] name : 常量名称
         * \param [in] values : 不读取
         * \return 名称存在时，按反射字节数从 cbuffer 拷出的数组；否则返回空数组
         */
        IntArray getIntArray(const String &name, const IntArray &values) const;

        /**
         * \brief 常量反射表里是否有该名称
         * \param [in] name : 常量名称
         * \return 能定位到该常量的 cbuffer 数据时返回 true。不检查数据类型是不是 int32
         */
        bool hasInteger(const String &name) const;

        /**
         * \brief 按名称把 float 写入 cbuffer
         * \param [in] name : 常量名称
         * \param [in] value : 要写入的值
         * \remarks 反射中没有该名称，或反射字节数不等于 sizeof(float32_t) 时不写入
         */
        void setFloat(const String &name, float32_t value);

        /**
         * \brief 按名称从 cbuffer 读取 float
         * \param [in] name : 常量名称
         * \return 读到的值。名称不存在或反射字节数不等于 sizeof(float32_t) 时返回 0
         */
        float32_t getFloat(const String &name) const;

        /**
         * \brief 常量反射表里是否有该名称
         * \param [in] name : 常量名称
         * \return 能定位到该常量的 cbuffer 数据时返回 true。不检查数据类型是不是 float
         */
        bool hasFloat(const String &name) const;

        /**
         * \brief 按名称把 float 数组写入 cbuffer
         * \param [in] name : 常量名称
         * \param [in] values : 要写入的数组。写入字节数为 values.size() * sizeof(float32_t)
         * \remarks 名称不存在，或上述字节数与反射大小不一致时不写入
         */
        void setFloatArray(const String &name, const FloatArray &values);

        /**
         * \brief 按名称把 cbuffer 里的字节拷成 float 数组
         * \param [in] name : 常量名称
         * \return 名称存在时，按反射字节数从 cbuffer 拷出的数组；否则返回空数组
         */
        FloatArray getFloatArray(const String &name) const;

        /**
         * \brief 按名称把 ColorRGBA 写入 cbuffer
         * \param [in] name : 常量名称
         * \param [in] value : 要写入的颜色
         * \remarks 反射中没有该名称，或反射字节数不等于 sizeof(ColorRGBA) 时不写入
         */
        void setColor(const String &name, const ColorRGBA &value);

        /**
         * \brief 按名称从 cbuffer 读取 ColorRGBA
         * \param [in] name : 常量名称
         * \return 读到的颜色。名称不存在或反射字节数不等于 sizeof(ColorRGBA) 时返回默认构造值，RGBA 均为 1
         */
        ColorRGBA getColor(const String &name) const;

        /**
         * \brief 常量反射表里是否有该名称
         * \param [in] name : 常量名称
         * \return 能定位到该常量的 cbuffer 数据时返回 true。不检查数据类型是不是颜色
         */
        bool hasColor(const String &name) const;

        /**
         * \brief 按名称把颜色数组写入 cbuffer
         * \param [in] name : 常量名称
         * \param [in] values : 要写入的数组。写入字节数为 values.size() * sizeof(ColorRGBA)
         * \remarks 名称不存在，或上述字节数与反射大小不一致时不写入
         */
        void setColorArray(const String &name, const ColorArray &values);

        /**
         * \brief 按名称把 cbuffer 里的字节拷成颜色数组
         * \param [in] name : 常量名称
         * \return 名称存在时，按反射字节数从 cbuffer 拷出的数组；否则返回空数组
         */
        ColorArray getColorArray(const String &name) const;

        /**
         * \brief 按名称把 Vector4 写入 cbuffer
         * \param [in] name : 常量名称
         * \param [in] value : 要写入的向量
         * \remarks 反射中没有该名称，或反射字节数不等于 sizeof(Vector4) 时不写入
         */
        void setVector(const String &name, const Vector4 &value);

        /**
         * \brief 按名称从 cbuffer 读取 Vector4
         * \param [in] name : 常量名称
         * \return 读到的向量。名称不存在或反射字节数不等于 sizeof(Vector4) 时返回各分量为 0 的向量
         */
        Vector4 getVector(const String &name) const;

        /**
         * \brief 常量反射表里是否有该名称
         * \param [in] name : 常量名称
         * \return 能定位到该常量的 cbuffer 数据时返回 true。不检查数据类型是不是 Vector4
         */
        bool hasVector(const String &name) const;

        /**
         * \brief 按名称把 Vector4 数组写入 cbuffer
         * \param [in] name : 常量名称
         * \param [in] values : 要写入的数组。写入字节数为 values.size() * sizeof(Vector4)
         * \remarks 名称不存在，或上述字节数与反射大小不一致时不写入
         */
        void setVectorArray(const String &name, const Vector4Array &values);

        /**
         * \brief 按名称把 cbuffer 里的字节拷成 Vector4 数组
         * \param [in] name : 常量名称
         * \return 名称存在时，按反射字节数从 cbuffer 拷出的数组；否则返回空数组
         */
        Vector4Array getVectorArray(const String &name) const;

        /**
         * \brief 按名称把 Matrix4 写入 cbuffer
         * \param [in] name : 常量名称
         * \param [in] value : 要写入的矩阵
         * \remarks 反射中没有该名称，或反射字节数不等于 sizeof(Matrix4) 时不写入
         */
        void setMatrix(const String &name, const Matrix4 &value);

        /**
         * \brief 按名称从 cbuffer 读取 Matrix4
         * \param [in] name : 常量名称
         * \return 读到的矩阵。名称不存在或反射字节数不等于 sizeof(Matrix4) 时返回默认构造的单位矩阵
         */
        Matrix4 getMatrix(const String &name) const;

        /**
         * \brief 常量反射表里是否有该名称
         * \param [in] name : 常量名称
         * \return 能定位到该常量的 cbuffer 数据时返回 true。不检查数据类型是不是 Matrix4
         */
        bool hasMatrix(const String &name) const;

        /**
         * \brief 按名称把 Matrix4 数组写入 cbuffer
         * \param [in] name : 常量名称
         * \param [in] values : 要写入的数组。写入字节数为 values.size() * sizeof(Matrix4)
         * \remarks 名称不存在，或上述字节数与反射大小不一致时不写入
         */
        void setMatrixArray(const String &name, const Matrix4Array &values);

        /**
         * \brief 按名称把 cbuffer 里的字节拷成 Matrix4 数组
         * \param [in] name : 常量名称
         * \return 名称存在时，按反射字节数从 cbuffer 拷出的数组；否则返回空数组
         */
        Matrix4Array getMatrixArray(const String &name) const;

        /**
         * \brief 按名称把原始字节写入 cbuffer
         * \param [in] name : 常量名称
         * \param [in] data : 源字节
         * \param [in] dataSize : 字节数，必须与反射大小相等
         * \return 找到该常量且字节数一致时写入并返回 true；否则返回 false
         */
        bool setData(const String &name, const void *data, uint32_t dataSize);

        /**
         * \brief 按名称从 cbuffer 拷出原始字节
         * \param [in] name : 常量名称
         * \param [out] data : 目标缓冲
         * \param [in] dataSize : 目标字节数，必须与反射大小相等
         * \return 找到该常量且字节数一致时拷出并返回 true；否则返回 false，且不写 data
         */
        bool getData(const String &name, void *data, uint32_t dataSize);

        /**
         * \brief 按名称设置纹理，并同步像素缓冲、子资源范围与自带采样器
         * \param [in] name : 构造时登记进纹理查找表的参数名
         * \param [in] uuid : 纹理资源 UUID
         * \param [in] subresource : 可选纹理子资源范围，默认整张纹理
         * \remarks 名称不在查找表中，或 UUID 取不到纹理时直接返回。否则写入 mTextures、对应槽位的像素缓冲与子资源范围；
         *          samplerIndex 不是 UINT32_MAX 时，再用该纹理的 SamplerState 覆盖对应采样器槽
         */
        void setTexture(const String &name, const UUID &uuid,
            const TextureSubresource &subresource = TextureSubresource());

        /**
         * \brief 按名称直接设置纹理对象与可选子资源范围
         * \param [in] name : 构造时登记进纹理查找表的参数名
         * \param [in] texture : 纹理对象指针；为 nullptr 时解绑该槽位并复位子资源范围
         * \param [in] subresource : 可选纹理子资源范围，默认整张纹理
         */
        void setTexture(const String &name, Texture *texture,
            const TextureSubresource &subresource = TextureSubresource());

        /**
         * \brief 按名称取已保存的纹理
         * \param [in] name : 纹理参数名
         * \return 查找表中有该名称时返回对应纹理指针，槽位尚未 setTexture 时该指针为 nullptr。名称不存在时返回 nullptr
         */
        Texture *getTexture(const String &name) const;

        /**
         * \brief 纹理查找表里是否登记了该名称
         * \param [in] name : 纹理参数名
         * \return 构造时写入过该名称则返回 true。不表示 setTexture 已经放进非空纹理
         */
        bool hasTexture(const String &name) const;

        /**
         * \brief 按名称设置可写纹理（UAV）及其可选子资源范围
         * \param [in] name : 构造时登记进 UAV 查找表的参数名（u# 寄存器）
         * \param [in] texture : 目标纹理（需带 kGPUUnorderedAccess）；为 nullptr 时解绑该槽位
         * \param [in] subresource : 可选子资源范围（如 TextureSubresource::mip(i)），默认 mip 0
         */
        void setRWTexture(const String &name, Texture *texture,
            const TextureSubresource &subresource = TextureSubresource());

        /**
         * \brief 按名称设置可写缓冲（UAV）及其可选初始计数
         * \param [in] name : 构造时登记进 UAV 查找表的参数名（u# 寄存器）
         * \param [in] buffer : 目标可读写缓冲（StructuredBuffer / 带 kGPUUnorderedAccess 的缓冲）；为 nullptr 时解绑该槽位
         * \param [in] initialCount : 隐藏计数器初始值，默认 kKeepUAVCounter（保留当前计数）
         */
        void setRWBuffer(const String &name, RenderBuffer *buffer,
            uint32_t initialCount = kKeepUAVCounter);

        /**
         * \brief UAV 查找表里是否登记了该名称
         * \param [in] name : UAV 参数名
         * \return 构造时写入过该名称则返回 true
         */
        bool hasUAV(const String &name) const;
        
    protected:
        /// 默认构造空实例，供 clone 再调用 cloneProperties 填充
        ShaderVariantInstance() = default;

        /**
         * \brief 按 ShaderVariant 的反射参数建立常量缓冲、采样器槽与纹理查找表
         * \param [in] parent : 所属 PassInstance，原样保存，可以为 nullptr
         * \param [in] shaderVariant : 提供常量与采样器反射参数。本函数会解引用它
         * \remarks 常量按 binding 分组，尺寸取各变量 offset+size 的最大值，再向上对齐到 16 字节。
         *          CPU 缓冲与 RHI 常量缓冲成对创建，后者为 VRAM、Dynamic、CPUWrite；查找表以 cbuffer 名为键。
         *          同一纹理 binding 或同一 sampler binding 再次插入时写警告并保留先插入者。
         *          采样器数组从最小到最大 sampler binding 建槽，中间没有采样器的槽保持 nullptr；已有槽先放默认 SamplerState。
         *          该采样器参数没有同时占住对应纹理槽时，再按名称推断 SamplerState，推断失败仍用默认。
         *          纹理查找表以参数名为键。此时 mTextures 与 mPixelBuffers 的元素仍为 nullptr，等 setTexture 填充
         */
        ShaderVariantInstance(PassInstance *parent, ShaderVariantPtr shaderVariant);

        /**
         * \brief 从源实例复制 Pass、变体、常量缓冲、纹理查找表与 RHI 资源
         * \param [in] parent : 非空时作为所属 PassInstance；为空时改用 src 的 PassInstance
         * \param [in] src : 源实例
         * \return 调用成功返回 T3D_OK
         * \remarks 常量缓冲会重新分配并 memcpy，再按源 RHI 缓冲的名称、binding、内存类型、Usage 与 CPU 访问方式新建 RHI 常量缓冲。
         *          纹理、采样器与像素缓冲按指针复制。当前实现没有失败分支
         */
        TResult cloneProperties(PassInstance *parent, const ShaderVariantInstance * const src);

        /**
         * \brief 按常量名定位它在 CPU cbuffer 中的地址与反射字节数
         * \param [in] name : 常量名称
         * \param [out] data : 找到时指向该常量的起始字节
         * \param [out] dataSize : 找到时为反射字节数
         * \return 常量参数与其 cbuffer 都存在时返回 true。否则返回 false，且不改写 data 与 dataSize
         */
        bool getConstantBufferInfo(const String &name, uint8_t *&data, uint32_t &dataSize) const;
        bool getConstantBufferInfo(const String &name, uint8_t *&data, uint32_t &dataSize, size_t *outBufferIndex) const;

        /**
         * \brief 按名称把字节拷入 cbuffer
         * \param [in] name : 常量名称
         * \param [in] data : 源字节
         * \param [in] dataSize : 字节数，必须与反射大小相等
         * \return 找到且字节数一致时 memcpy 并返回 true；否则返回 false
         */
        bool setValue(const String &name, const void *data, uint32_t dataSize)
        {
            uint8_t *dst = nullptr;
            uint32_t dstSize = 0;
            size_t bufferIndex = 0;
            if (getConstantBufferInfo(name, dst, dstSize, &bufferIndex))
            {
                if (dstSize != dataSize)
                    return false;
                memcpy(dst, data, dataSize);
                if (bufferIndex < mConstBufferDirty.size())
                {
                    mConstBufferDirty[bufferIndex] = 1;
                }
                return true;
            }
            return false;
        }

        /**
         * \brief 按名称从 cbuffer 对应偏移 memcpy 到目标缓冲
         * \param [in] name : 常量名称
         * \param [out] data : 目标缓冲
         * \param [in] dataSize : 字节数，必须与反射大小相等
         * \return 找到且字节数一致时拷出并返回 true；否则返回 false，且不写 data
         */
        bool getValue(const String &name, void *data, uint32_t dataSize) const
        {
            uint8_t *src = nullptr;
            uint32_t srcSize = 0;
            if (getConstantBufferInfo(name, src, srcSize))
            {
                if (srcSize != dataSize)
                    return false;
                memcpy(data, src, dataSize);
                return true;
            }
            return false;
        }
        
    protected:
        /// cbuffer 名到 CPU Buffer 的查找表
        using ConstBuffersLUT = TUnorderedMap<String, Buffer>;

        /**
         * \brief 按纹理名登记的槽位
         * \remarks samplerIndex 是与该纹理同一个 ShaderSamplerParam 的 sampler binding，否则为 UINT32_MAX。
         *          pixelBufferIndex 是纹理 binding 槽位，不是 mPixelBuffers 的下标。
         *          textureIndex 是 mTextures 的下标
         */
        struct TexLUTItem
        {
            /// 自带采样器的 binding。没有自带采样器时为 UINT32_MAX
            uint32_t samplerIndex {UINT32_MAX};
            uint32_t pixelBufferIndex {0};
            uint32_t textureIndex {0};
        };

        /// 纹理名到 TexLUTItem 的查找表
        using TexturesLUT = TUnorderedMap<String, TexLUTItem>;

        /// 按 UAV 参数名登记的槽位信息
        struct UAVLUTItem
        {
            uint32_t                    binding {0};
            ShaderResourceParam::Kind   kind {ShaderResourceParam::Kind::kTextureUAV};
        };

        /// UAV 名到 UAVLUTItem 的查找表
        using UAVsLUT = TUnorderedMap<String, UAVLUTItem>;

        /// 所属 PassInstance，可以为 nullptr
        PassInstance *mPassInstance {nullptr};
        /// 提供反射参数的 ShaderVariant
        ShaderVariantPtr mShaderVariant {nullptr};

        /// cbuffer 名 → CPU Buffer。同一 cbuffer 里的常量共用一块
        ConstBuffersLUT mConstBuffersLUT {};
        /// cbuffer 名 → mConstBuffers / mConstantBuffers 下标
        TUnorderedMap<String, size_t> mConstBufferIndexLUT {};
        /// CPU 常量缓冲，与 mConstantBuffers 按下标对应。构造时按 16 字节对齐分配
        ConstBuffers mConstBuffers {};
        /// 每块常量缓冲的脏标记，非 0 表示自上次上传后发生过修改
        TArray<uint8_t> mConstBufferDirty {};

        /// 纹理名 → 槽位信息。构造时只登记带纹理的采样器参数
        TexturesLUT mTexturesLUT {};
        /// 纹理对象，下标为 TexLUTItem::textureIndex。未 setTexture 时为 nullptr
        Textures mTextures {};

        /// 采样器数组对应的最小 sampler binding。没有采样器参数时为 0
        uint32_t mSamplerStartSlot {0};
        /// 像素缓冲数组对应的最小纹理 binding。没有纹理参数时为 0
        uint32_t mPixelBufferStartSlot {0};

        /// RHI 常量缓冲，与 mConstBuffers 平行
        ConstantBuffers mConstantBuffers {};
        /// 采样器状态，下标为 sampler binding 减去 mSamplerStartSlot
        Samplers mSamplers {};
        /// 像素缓冲，下标为纹理 binding 减去 mPixelBufferStartSlot。未 setTexture 时为 nullptr
        PixelBuffers mPixelBuffers {};
        /// 像素缓冲子资源范围，与 mPixelBuffers 平行
        TextureSubresources mPixelBufferSubresources {};

        /// UAV 名 → 槽位信息（只登记 isUnorderedAccess() == true 的 ShaderResourceParam）
        UAVsLUT mUAVsLUT {};
        /// UAV 数组对应的最小 u# binding。没有 UAV 参数时为 0
        uint32_t mUAVStartSlot {0};
        /// UAV 缓冲数组，下标为 u# binding 减去 mUAVStartSlot。未设置时为 nullptr
        UnorderedAccessBuffers mUAVBuffers {};
        /// UAV 初始计数数组，与 mUAVBuffers 平行
        UAVInitialCounts mUAVInitialCounts {};
        /// UAV 纹理子资源范围数组，与 mUAVBuffers 平行
        TextureSubresources mUAVSubresources {};
    };

    //--------------------------------------------------------------------------

    inline void ShaderVariantInstance::setBool(const String &name, bool value)
    {
        setValue(name, &value, sizeof(value));
    }

    //--------------------------------------------------------------------------
    
    inline bool ShaderVariantInstance::getBool(const String &name) const
    {
        bool value = false;
        getValue(name, &value, sizeof(value));
        return value;
    }

    //--------------------------------------------------------------------------
    
    inline bool ShaderVariantInstance::hasBool(const String &name) const
    {
        uint8_t *data = nullptr;
        uint32_t dataSize = 0;
        return getConstantBufferInfo(name, data, dataSize);
    }

    //--------------------------------------------------------------------------
    
    inline void ShaderVariantInstance::setBoolArray(const String &name, const BoolArray &values)
    {
        uint8_t *dst = nullptr;
        uint32_t dstSize = 0;
        size_t bufferIndex = 0;
        if (getConstantBufferInfo(name, dst, dstSize, &bufferIndex))
        {
            if (dstSize == values.size() * sizeof(bool))
            {
                std::copy(values.begin(), values.end(), (bool*)dst);
                if (bufferIndex < mConstBufferDirty.size())
                {
                    mConstBufferDirty[bufferIndex] = 1;
                }
            }
        }
    }

    //--------------------------------------------------------------------------
    
    inline BoolArray ShaderVariantInstance::getBoolArray(const String &name, const BoolArray &values) const
    {
        uint8_t *data = nullptr;
        uint32_t dataSize = 0;
        if (getConstantBufferInfo(name, data, dataSize))
        {
            return BoolArray((bool*)data, (bool*)(data+dataSize));
        }
        return BoolArray();
    }

    //--------------------------------------------------------------------------
    
    inline void ShaderVariantInstance::setInteger(const String &name, int32_t value)
    {
        setValue(name, &value, sizeof(value));
    }

    //--------------------------------------------------------------------------
    
    inline int32_t ShaderVariantInstance::getInteger(const String &name) const
    {
        int32_t value = 0;
        getValue(name, &value, sizeof(value));
        return value;
    }

    //--------------------------------------------------------------------------
    
    inline void ShaderVariantInstance::setIntArray(const String &name, const IntArray &values)
    {
        setValue(name, values.data(), static_cast<uint32_t>(values.size() * sizeof(int32_t)));
    }

    //--------------------------------------------------------------------------
    
    inline IntArray ShaderVariantInstance::getIntArray(const String &name, const IntArray &values) const
    {
        uint8_t *data = nullptr;
        uint32_t dataSize = 0;
        if (getConstantBufferInfo(name, data, dataSize))
        {
            return IntArray((int32_t*)data, (int32_t *)(data+dataSize));
        }
        return IntArray();
    }

    //--------------------------------------------------------------------------
    
    inline bool ShaderVariantInstance::hasInteger(const String &name) const
    {
        uint8_t *data = nullptr;
        uint32_t dataSize = 0;
        return getConstantBufferInfo(name, data, dataSize);
    }

    //--------------------------------------------------------------------------
    
    inline void ShaderVariantInstance::setFloat(const String &name, float32_t value)
    {
        setValue(name, &value, sizeof(value));
    }

    //--------------------------------------------------------------------------
    
    inline float32_t ShaderVariantInstance::getFloat(const String &name) const
    {
        float32_t value = 0;
        getValue(name, &value, sizeof(value));
        return value;
    }

    //--------------------------------------------------------------------------
    
    inline bool ShaderVariantInstance::hasFloat(const String &name) const
    {
        uint8_t *data = nullptr;
        uint32_t dataSize = 0;
        return getConstantBufferInfo(name, data, dataSize);
    }

    //--------------------------------------------------------------------------
    
    inline void ShaderVariantInstance::setFloatArray(const String &name, const FloatArray &values)
    {
        setValue(name, values.data(), static_cast<uint32_t>(values.size() * sizeof(float32_t)));
    }

    //--------------------------------------------------------------------------
    
    inline FloatArray ShaderVariantInstance::getFloatArray(const String &name) const
    {
        uint8_t *data = nullptr;
        uint32_t dataSize = 0;
        if (getConstantBufferInfo(name, data, dataSize))
        {
            return FloatArray((float32_t*)data, (float32_t *)(data+dataSize));
        }
        return FloatArray();
    }

    //--------------------------------------------------------------------------
    
    inline void ShaderVariantInstance::setColor(const String &name, const ColorRGBA &value)
    {
        setValue(name, &value, sizeof(value));
    }

    //--------------------------------------------------------------------------
    
    inline ColorRGBA ShaderVariantInstance::getColor(const String &name) const
    {
        ColorRGBA value;
        getValue(name, &value, sizeof(value));
        return value;
    }

    //--------------------------------------------------------------------------
    
    inline bool ShaderVariantInstance::hasColor(const String &name) const
    {
        uint8_t *data = nullptr;
        uint32_t dataSize = 0;
        return getConstantBufferInfo(name, data, dataSize);
    }

    //--------------------------------------------------------------------------
    
    inline void ShaderVariantInstance::setColorArray(const String &name, const ColorArray &values)
    {
        setValue(name, values.data(), static_cast<uint32_t>(values.size() * sizeof(ColorRGBA)));
    }

    //--------------------------------------------------------------------------
    
    inline ColorArray ShaderVariantInstance::getColorArray(const String &name) const
    {
        uint8_t *data = nullptr;
        uint32_t dataSize = 0;
        if (getConstantBufferInfo(name, data, dataSize))
        {
            return ColorArray((ColorRGBA*)data, (ColorRGBA*)(data+dataSize));
        }
        return ColorArray();
    }

    //--------------------------------------------------------------------------
    
    inline void ShaderVariantInstance::setVector(const String &name, const Vector4 &value)
    {
        setValue(name, &value, sizeof(value));
    }

    //--------------------------------------------------------------------------
    
    inline Vector4 ShaderVariantInstance::getVector(const String &name) const
    {
        Vector4 value;
        getValue(name, &value, sizeof(value));
        return value;
    }

    //--------------------------------------------------------------------------
    
    inline bool ShaderVariantInstance::hasVector(const String &name) const
    {
        uint8_t *data = nullptr;
        uint32_t dataSize = 0;
        return getConstantBufferInfo(name, data, dataSize);
    }

    //--------------------------------------------------------------------------
    
    inline void ShaderVariantInstance::setVectorArray(const String &name, const Vector4Array &values)
    {
        setValue(name, values.data(), static_cast<uint32_t>(values.size() * sizeof(Vector4)));
    }

    //--------------------------------------------------------------------------
    
    inline Vector4Array ShaderVariantInstance::getVectorArray(const String &name) const
    {
        uint8_t *data = nullptr;
        uint32_t dataSize = 0;
        if (getConstantBufferInfo(name, data, dataSize))
        {
            return Vector4Array((Vector4*)data, (Vector4*)(data+dataSize));
        }
        return Vector4Array();
    }

    //--------------------------------------------------------------------------
    
    inline void ShaderVariantInstance::setMatrix(const String &name, const Matrix4 &value)
    {
        setValue(name, &value, sizeof(value));
    }

    //--------------------------------------------------------------------------
    
    inline Matrix4 ShaderVariantInstance::getMatrix(const String &name) const
    {
        Matrix4 value;
        getValue(name, &value, sizeof(value));
        return value;
    }

    //--------------------------------------------------------------------------
    
    inline bool ShaderVariantInstance::hasMatrix(const String &name) const
    {
        uint8_t *data = nullptr;
        uint32_t dataSize = 0;
        return getConstantBufferInfo(name, data, dataSize);
    }

    //--------------------------------------------------------------------------
    
    inline void ShaderVariantInstance::setMatrixArray(const String &name, const Matrix4Array &values)
    {
        setValue(name, values.data(), static_cast<uint32_t>(values.size() * sizeof(Matrix4)));
    }

    //--------------------------------------------------------------------------
    
    inline Matrix4Array ShaderVariantInstance::getMatrixArray(const String &name) const
    {
        uint8_t *data = nullptr;
        uint32_t dataSize = 0;
        if (getConstantBufferInfo(name, data, dataSize))
        {
            return Matrix4Array((Matrix4*)data, (Matrix4*)(data+dataSize));
        }
        return Matrix4Array();
    }

    //--------------------------------------------------------------------------

    inline bool ShaderVariantInstance::setData(const String &name, const void *data, uint32_t dataSize)
    {
        return setValue(name, data, dataSize);
    }

    //--------------------------------------------------------------------------

    inline bool ShaderVariantInstance::getData(const String &name, void *data, uint32_t dataSize)
    {
        return getValue(name, data, dataSize);
    }

    //--------------------------------------------------------------------------

    inline bool ShaderVariantInstance::hasTexture(const String &name) const
    {
        const auto itr = mTexturesLUT.find(name);
        return (itr != mTexturesLUT.end());
    }

    //--------------------------------------------------------------------------

    inline bool ShaderVariantInstance::hasUAV(const String &name) const
    {
        const auto itr = mUAVsLUT.find(name);
        return (itr != mUAVsLUT.end());
    }

    //--------------------------------------------------------------------------
}


#endif  /*__T3D_SHADER_VARIANT_INSTANCE_H__*/
