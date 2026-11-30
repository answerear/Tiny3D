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

#ifndef __T3D_META_TEXTURE_H__
#define __T3D_META_TEXTURE_H__


#include "T3DMeta.h"
#include "Render/T3DSamplerState.h"


namespace Tiny3D
{
#if defined(T3D_OS_DESKTOP)

    /**
     * \brief 纹理导入类型
     * \remarks ImageConverterOptions::makeTypeDefaults 按该值填写预乘、mipmap、sRGB 与采样器初值
     */
    TENUM()
    enum class TextureImportType : uint32_t
    {
        /// makeTypeDefaults：生成 mipmap，sRGB 为 true，PremultipliedAlpha 为 false，采样地址为 Wrap
        kDefault = 0,
        /// makeTypeDefaults：GenerateMipmaps 为 false，PremultipliedAlpha 为 true，sRGB 为 true，采样地址为 Clamp，MipFilter 为 None
        kUI,
        /// makeTypeDefaults：生成 mipmap，sRGB 为 false，PremultipliedAlpha 为 false，采样地址为 Wrap
        kNormalMap,
    };

    /**
     * \brief 保存在 MetaTexture 中的纹理导入参数
     * \remarks 像素转换由 ImageImporter::importTexture 读取这些字段完成。成员初值写在本结构上；按类型覆盖的初值由 ImageConverterOptions::makeTypeDefaults 另给
     */
    TSTRUCT()
    struct T3D_ENGINE_API TextureImportSettings
    {
        /**
         * \brief 导入类型标签，成员初值为 kDefault
         */
        TPROPERTY()
        TextureImportType   TextureType {TextureImportType::kDefault};

        /**
         * \brief 导入时是否对像素做 alpha 预乘
         * \remarks 成员初值为 false。为 true 时 ImageImporter 在生成 mip 之前对 BGRA8 做预乘。导入成功后把该标志写到纹理上。makeTypeDefaults 对 kUI 设为 true
         */
        TPROPERTY()
        bool                PremultipliedAlpha {false};

        /**
         * \brief 是否生成直到 1×1 的 mip 链
         * \remarks 成员初值为 true。为 false 时 ImageImporter 只保留 mip 0。makeTypeDefaults 对 kUI 设为 false
         */
        TPROPERTY()
        bool                GenerateMipmaps {true};

        /**
         * \brief 是否在缩放前垂直翻转图像
         * \remarks 成员初值为 false。为 true 时 ImageImporter 翻转 BGRA8
         */
        TPROPERTY()
        bool                FlipY {false};

        /**
         * \brief 纹理长边的像素上限
         * \remarks 成员初值为 4096。大于 0 且源图任一边超过该值时，ImageImporter 把较长边缩到该值并等比缩放另一边；为 0 时保持源图尺寸
         */
        TPROPERTY()
        uint32_t            MaxSize {4096};

        /**
         * \brief 输出是否选用 sRGB 像素格式
         * \remarks 成员初值为 true。Compression 为 none、bc1、bc3、bc7 时 ImageImporter 才采用它；空串、bc4、bc5 时按线性格式输出。输出格式为 sRGB 且正在生成 mip 时，RGB 先转到线性空间求平均再编码回 sRGB，alpha 按存储值平均
         */
        TPROPERTY()
        bool                sRGB {true};

        /**
         * \brief 输出编码名称
         * \remarks 成员初值为空串。空串时 ImageImporter 固定输出 B8G8R8A8。其它取值在转成小写后接受 none、bc1、bc3、bc4、bc5、bc7；无法识别时 importTexture 失败
         */
        TPROPERTY()
        String              Compression {};

        /// 采样器状态。ImageImporter 导入成功后整份复制到纹理；按 SamplerDesc 的成员初值构造
        TPROPERTY()
        SamplerDesc         Sampler {};
    };

    /**
     * \brief .ttex 纹理资源的旁路元数据，另存源图哈希与 TextureImportSettings
     */
    TCLASS()
    class T3D_ENGINE_API MetaTexture : public Meta
    {
        TRTTI_ENABLE(Meta)
        TRTTI_FRIEND

    public:
        /**
         * \brief 构造 MetaTexture
         * \param [in] uuid : 本元数据的 UUID。省略时调用 UUID::generate()
         * \return 新建的 MetaTexture
         */
        static MetaTexturePtr create(const UUID &uuid = UUID::generate())
        {
            return T3D_NEW MetaTexture(uuid);
        }

        /**
         * \brief 返回纹理元数据类型
         * \return Meta::kTexture
         */
        Type getType() const override { return kTexture; }

        /// 返回已保存的源数据哈希；默认构造后为空串
        TPROPERTY(RTTRFuncName="SourceHash", RTTRFuncType="getter")
        const String &getSourceHash() const { return mSourceHash; }

        /**
         * \brief 保存源数据哈希
         * \param [in] hash : 哈希文本，原样写入。ImageConverter 传入源图文件的 MD5
         */
        TPROPERTY(RTTRFuncName="SourceHash", RTTRFuncType="setter")
        void setSourceHash(const String &hash) { mSourceHash = hash; }

        /// 返回导入设置的常引用
        TPROPERTY(RTTRFuncName="ImportSettings", RTTRFuncType="getter")
        const TextureImportSettings &getImportSettings() const { return mImportSettings; }

        /// 返回可修改的导入设置引用，对字段的修改直接作用在本对象上
        TextureImportSettings &getImportSettings() { return mImportSettings; }

        /**
         * \brief 用一份设置覆盖当前导入设置
         * \param [in] settings : 整份复制进来的导入设置
         */
        TPROPERTY(RTTRFuncName="ImportSettings", RTTRFuncType="setter")
        void setImportSettings(const TextureImportSettings &settings) { mImportSettings = settings; }

    protected:
        /// 默认构造。UUID 为 UUID::INVALID，源哈希为空，导入设置使用 TextureImportSettings 的成员初值
        MetaTexture() = default;

        /**
         * \brief 以指定 UUID 构造，源哈希与导入设置仍用成员初值
         * \param [in] uuid : 本元数据的 UUID
         */
        MetaTexture(const UUID &uuid)
            : Meta(uuid)
        {
        }

        /// 源数据哈希。ImageConverter 写入源图文件的 MD5
        String                  mSourceHash {};

        /// 纹理导入参数
        TextureImportSettings   mImportSettings {};
    };

#endif
}


#endif    /*__T3D_META_TEXTURE_H__*/
