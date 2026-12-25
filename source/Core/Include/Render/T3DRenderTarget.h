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


#ifndef __T3D_RENDER_TARGET_H__
#define __T3D_RENDER_TARGET_H__


#include "T3DPrerequisites.h"
#include "T3DRenderConstant.h"
#include "T3DTypedef.h"
#include "Render/T3DViewport.h"
//#include "RHI/T3DRHIRenderer.h"


namespace Tiny3D
{
    /**
     * \brief 渲染目标。保存一个窗口，或若干颜色纹理，以及可选的深度/模板纹理
     */
    class T3D_ENGINE_API RenderTarget : public Object
    {
    public:
        /**
         * \brief 渲染目标种类。getType 只看 mRenderWindow 是否为空
         */
        enum class Type : uint32_t
        {
            /// mRenderWindow 非空时 getType 返回该值
            E_RT_WINDOW = 0,
            /// mRenderWindow 为空时 getType 返回该值，包括只有深度附件或没有任何附件
            E_RT_TEXTURE,
            /// 枚举上界。getType 的实现不会返回该值
            E_RT_MAX
        };

        /**
         * \brief 创建窗口型渲染目标
         * \param [in] renderWindow : 交给构造函数保存。可以为 nullptr
         * \param [in] depthStencil : 深度/模板纹理。可以为 nullptr
         * \return 新建的 RenderTarget。颜色附件数量保持 0
         */
        static RenderTargetPtr create(RenderWindow *renderWindow, RenderTexture *depthStencil = nullptr);

        /**
         * \brief 创建只带一张颜色纹理的渲染目标
         * \param [in] renderTexture : 颜色附件。为 nullptr 时颜色附件数量为 0，且不写入 mRenderTextures[0]
         * \param [in] depthStencil : 深度/模板纹理。可以为 nullptr
         * \return 新建的 RenderTarget
         */
        static RenderTargetPtr create(RenderTexture *renderTexture, RenderTexture *depthStencil = nullptr);

        /**
         * \brief 按纹理列表创建带多张颜色附件的渲染目标
         * \param [in] renderTextures : 按顺序写入 mRenderTextures。长度不得超过 T3D_MAX_RENDER_TARGET，且不得包含 nullptr 空槽
         * \param [in] depthStencil : 深度/模板纹理。可以为 nullptr
         * \return 新建的 RenderTarget；当数量超过 T3D_MAX_RENDER_TARGET 或存在空槽时打错误日志并返回 nullptr
         * \remarks 传入空列表（size == 0）时允许创建（如配合非空 depthStencil 作为 depth-only RT）
         */
        static RenderTargetPtr create(const RenderTextures &renderTextures, RenderTexture *depthStencil = nullptr);

        /**
         * \brief 创建单颜色纹理渲染目标，并写入颜色与深度的子资源
         * \param [in] renderTexture : 颜色附件。可以为 nullptr
         * \param [in] colorSubresource : renderTexture 非空时写入 mColorSubresources[0]
         * \param [in] depthStencil : 深度/模板纹理。可以为 nullptr
         * \param [in] depthSubresource : 写入 mDepthSubresource
         * \return 新建的 RenderTarget。颜色附件数量与只传纹理的 create 相同
         */
        static RenderTargetPtr create(RenderTexture *renderTexture, const TextureSubresource &colorSubresource,
            RenderTexture *depthStencil, const TextureSubresource &depthSubresource);

        /// 析构。函数体没有语句，不调用 releaseAllResources
        ~RenderTarget() override;
        
        /**
         * \brief 按 mRenderWindow 是否为空区分窗口目标和纹理目标
         * \return mRenderWindow 非空返回 Type::E_RT_WINDOW，否则返回 Type::E_RT_TEXTURE
         */
        Type getType() const;

        /// 返回 mRenderWindow。窗口构造未传入或传入空指针时为 nullptr
        const RenderWindowPtr &getRenderWindow() const { return mRenderWindow; }

        /// 返回 mRenderTextures[index]。index 越界（>= mNumOfTextures 或 >= T3D_MAX_RENDER_TARGET）时打错误日志并返回空指针引用
        const RenderTexturePtr &getRenderTexture(uint32_t index) const;

        /// 返回 mRenderTextures[0]。槽位未写入时为 nullptr
        const RenderTexturePtr &getRenderTexture() const { return mRenderTextures[0];}

        /// 返回 mDepthStencil。未设置时为 nullptr
        RenderTexturePtr getDepthStencil() const { return mDepthStencil; }

        /// 返回已写入的颜色附件个数 mNumOfTextures
        uint32_t getNumOfRenderTextures() const { return mNumOfTextures; }

        /// 返回 mRenderTextures 数组首地址。指针指向成员数组，前 mNumOfTextures 项为有效颜色附件
        const RenderTexturePtr *getRenderTextures() const { return mRenderTextures; }

        /**
         * \brief 把颜色附件子资源写入 mColorSubresources
         * \param [in] index : 颜色附件下标，须小于 mNumOfTextures 且小于 T3D_MAX_RENDER_TARGET
         * \param [in] subresource : 要保存的子资源
         * \return 成功返回 T3D_OK；index 越界时打错误日志并返回 T3D_ERR_OUT_OF_BOUND，不修改已有子资源
         * \remarks D3D11 的纹理型 setRenderTarget 与 OpenGL 4 的 setRenderTarget 按颜色附件个数读取 getColorSubresource
         */
        TResult setColorSubresource(uint32_t index, const TextureSubresource &subresource);

        /// 返回 mColorSubresources[index]。index 越界（>= mNumOfTextures 或 >= T3D_MAX_RENDER_TARGET）时打错误日志并返回默认子资源引用
        const TextureSubresource &getColorSubresource(uint32_t index) const;

        /// 把 subresource 写入 mDepthSubresource，不检查是否已有深度纹理
        void setDepthStencilSubresource(const TextureSubresource &subresource) { mDepthSubresource = subresource; }

        /// 返回当前保存的 mDepthSubresource
        const TextureSubresource &getDepthStencilSubresource() const { return mDepthSubresource; }

        /**
         * \brief 把深度/模板只读标志写入 mDepthStencilReadOnly
         * \param [in] flags : 直接保存。不检查是否为 DepthStencilReadOnlyFlags 的组合
         * \remarks setRenderTarget 会调用 RHICapabilities::checkReadOnlyDepthStencil。
         *          标志不是 kDepthStencilWritable 时，该检查要求 supportsReadOnlyDepthStencil，
         *          并且外挂深度纹理已有像素缓冲、格式为深度格式。
         *          filterDepthStencilClear 会去掉与这些标志重叠的清除部分并打 warning。
         *          D3D11 使用 D3D11_DSV_READ_ONLY_DEPTH / STENCIL。OpenGLES3 在深度只读时关闭 glDepthMask。
         *          Vulkan 按标志选择 DEPTH/STENCIL 的 READ_ONLY 布局
         */
        void setDepthStencilReadOnly(uint32_t flags) { mDepthStencilReadOnly = flags; }

        /// 返回当前保存的 mDepthStencilReadOnly
        uint32_t getDepthStencilReadOnly() const { return mDepthStencilReadOnly; }

        /**
         * \brief 颜色子资源或深度子资源是否偏离 TextureSubresource 的默认值
         * \return 下标 [0, mNumOfTextures) 内任一颜色子资源 isDefault() 为 false，或 mDepthSubresource.isDefault() 为 false 时返回 true；否则返回 false
         * \remarks 不要求 mDepthStencil 非空，仍然检查 mDepthSubresource
         */
        bool hasSubresources() const;

        /**
         * \brief 取第一个可用附件在所选 mip 上的宽高
         * \param [out] width : 成功时写入该 mip 的宽度。失败时不写
         * \param [out] height : 成功时写入该 mip 的高度。失败时不写
         * \return mNumOfTextures 大于 0 且 mRenderTextures[0] 非空时，用 mColorSubresources[0].mipLevel 计算并返回 true。否则若 mDepthStencil 非空，用 mDepthSubresource.mipLevel 计算并返回 true。两者都没有时返回 false
         * \remarks 不读取 mRenderWindow。窗口目标没有颜色附件但挂了深度纹理时，按深度纹理的 mip 返回 true
         */
        bool getAttachmentSize(uint32_t &width, uint32_t &height) const;

        /**
         * \brief 用同一 RGBA 颜色清除本渲染目标的全部颜色附件
         * \param [in] color : 带 Alpha 的清除色（ColorRGB 可隐式转换为 alpha = 1.0f 的 ColorRGBA）
         * \return 成功返回 T3D_OK；无活动 RHI 上下文时返回 T3D_ERR_INVALID_POINTER
         * \remarks 必须在 Render Pass 之外调用（如 Application::onRender、CameraBehaviour::onPreRender 或自定义 Pass 间隙）。
         *          内部通过活动 RHI 上下文绑定本目标并执行清除，完成后自动调用 reset() 解绑，避免残留 RTV 占用。
         */
        TResult clearColor(const ColorRGBA &color);

        /**
         * \brief 按下标清除单个颜色附件
         * \param [in] attachmentIndex : 颜色附件下标（0 起）；越界返回 T3D_ERR_OUT_OF_BOUND
         * \param [in] color : 目标清除色（保留 Alpha）
         * \return 成功返回 T3D_OK；失败返回对应错误码
         * \remarks 必须在 Render Pass 之外调用；完成后自动调用 reset() 解绑。
         */
        TResult clearColor(uint32_t attachmentIndex, const ColorRGBA &color);

        /**
         * \brief 按颜色数组批量清除前 colors.size() 个颜色附件
         * \param [in] colors : 颜色数组；长度超过附件数返回 T3D_ERR_OUT_OF_BOUND，小于附件数时尾部附件保留原值
         * \return 成功返回 T3D_OK；失败返回对应错误码
         * \remarks 必须在 Render Pass 之外调用；完成后自动调用 reset() 解绑。
         */
        TResult clearColor(const ColorArray &colors);

        /**
         * \brief 按像素矩形清除单个颜色附件（左上角原点、Y 轴向下）
         * \param [in] attachmentIndex : 颜色附件下标（0 起）；越界返回 T3D_ERR_OUT_OF_BOUND
         * \param [in] color : 目标清除色（保留 Alpha）
         * \param [in] rect : 像素矩形区域；负起点返回 T3D_ERR_INVALID_PARAM，空矩形或完全出界时为空操作返回 T3D_OK
         * \return 成功返回 T3D_OK；不支持矩形清除的后端返回 T3D_ERR_RHI_UNSUPPORTED
         * \remarks 依赖 T3D_AGENT.getRenderCapabilities().supportsClearColorRect。必须在 Render Pass 之外调用；完成后自动调用 reset() 解绑。
         */
        TResult clearColorRect(uint32_t attachmentIndex, const ColorRGBA &color, const ClearRect &rect);

        /**
         * \brief 清除深度与模板附件
         * \param [in] depth : 深度清除值，默认 1.0f
         * \param [in] stencil : 模板清除值，默认 0
         * \return 成功返回 T3D_OK；无活动 RHI 上下文时返回 T3D_ERR_INVALID_POINTER
         * \remarks 必须在 Render Pass 之外调用；完成后自动调用 reset() 解绑。
         */
        TResult clearDepthStencil(Real depth = 1.0f, uint8_t stencil = 0);

        /**
         * \brief 卸载并清空全部颜色附件和深度/模板纹理
         * \remarks 遍历整个 mRenderTextures。非空元素交给 TextureManager::unload 后置空，并把 mNumOfTextures 设为 0。mDepthStencil 非空时同样卸载并置空。不修改 mRenderWindow 和子资源
         */
        void releaseAllResources();

    protected:
        /**
         * \brief 保存窗口和深度纹理。颜色附件数量保持成员初值 0
         * \param [in] renderWindow : 写入 mRenderWindow。可以为 nullptr
         * \param [in] depthStencil : 写入 mDepthStencil。可以为 nullptr
         */
        RenderTarget(RenderWindow *renderWindow, RenderTexture *depthStencil);

        /**
         * \brief 保存一张颜色纹理和深度纹理
         * \param [in] renderTexture : 非空时放入 mRenderTextures[0] 且 mNumOfTextures 为 1。为空时只把 mNumOfTextures 设为 0
         * \param [in] depthStencil : 写入 mDepthStencil。可以为 nullptr
         */
        RenderTarget(RenderTexture *renderTexture, RenderTexture *depthStencil);

        /**
         * \brief 按列表保存颜色纹理和深度纹理
         * \param [in] renderTextures : 按下标写入 mRenderTextures，最多写入 T3D_MAX_RENDER_TARGET 项
         * \param [in] depthStencil : 写入 mDepthStencil。可以为 nullptr
         */
        RenderTarget(const RenderTextures &renderTextures, RenderTexture *depthStencil);

        /// 窗口指针。getType 只根据它是否为空返回 E_RT_WINDOW 或 E_RT_TEXTURE
        RenderWindowPtr     mRenderWindow {nullptr};
        /// 颜色附件数组，长度为 T3D_MAX_RENDER_TARGET。mNumOfTextures 记录已写入个数
        RenderTexturePtr    mRenderTextures[T3D_MAX_RENDER_TARGET] {nullptr};
        /// 深度/模板纹理。未设置时为 nullptr
        RenderTexturePtr    mDepthStencil {nullptr};
        /// 颜色子资源数组，下标与 mRenderTextures 对应。默认构造表示整张纹理
        TextureSubresource  mColorSubresources[T3D_MAX_RENDER_TARGET] {};
        /// 深度/模板子资源。默认构造表示整张纹理
        TextureSubresource  mDepthSubresource {};
        /// 深度/模板只读标志。默认 kDepthStencilWritable。setDepthStencilReadOnly 直接写入，不做校验
        uint32_t mDepthStencilReadOnly {kDepthStencilWritable};
        /// 颜色附件个数。窗口构造保持 0；单纹理构造在纹理非空时为 1，否则为 0；列表构造为列表长度
        uint32_t mNumOfTextures {0};
    };
}


#include "T3DRenderTarget.inl"


#endif  /*__T3D_RENDER_TARGET_H__*/
