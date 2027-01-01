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

#ifndef __T3D_D3D11_RENDER_BUFFER_H__
#define __T3D_D3D11_RENDER_BUFFER_H__


#include "T3DD3D11Prerequisites.h"


namespace Tiny3D
{
    class D3D11VertexDeclaration : public RHIVertexDeclaration
    {
    public:
        static D3D11VertexDeclarationPtr create();

        ~D3D11VertexDeclaration() override;

        void *getNativeObject() const override;

        ID3D11InputLayout   *D3D11InputLayout {nullptr};
    protected:
        D3D11VertexDeclaration() = default;
    };
    
    class D3D11VertexBuffer : public RHIVertexBuffer
    {
    public:
        static D3D11VertexBufferPtr create();

        ~D3D11VertexBuffer() override;

        void *getNativeObject() const override;
        
        ID3D11Buffer    *D3DBuffer {nullptr};
        /// 只在 kGPUShaderResource 时创建，让 shader 能把顶点数据当只读缓冲读
        ID3D11ShaderResourceView    *D3DSRView {nullptr};
        /// 只在 kGPUUnorderedAccess 时创建，让 compute 能直接写顶点数据
        ID3D11UnorderedAccessView   *D3DUAView {nullptr};
        
    protected:
        D3D11VertexBuffer() = default;
    };

    class D3D11IndexBuffer : public RHIIndexBuffer
    {
    public:
        static D3D11IndexBufferPtr create();

        ~D3D11IndexBuffer() override;

        void *getNativeObject() const override;
        
        ID3D11Buffer    *D3DBuffer {nullptr};
        /// 只在 kGPUShaderResource 时创建
        ID3D11ShaderResourceView    *D3DSRView {nullptr};
        /// 只在 kGPUUnorderedAccess 时创建，让 compute 能直接写索引数据
        ID3D11UnorderedAccessView   *D3DUAView {nullptr};
        
    protected:
        D3D11IndexBuffer() = default;
    };

    class D3D11StructuredBuffer : public RHIStructuredBuffer
    {
    public:
        static D3D11StructuredBufferPtr create();

        ~D3D11StructuredBuffer() override;

        void *getNativeObject() const override;

        ID3D11Buffer    *D3DBuffer {nullptr};
        /// 只在 kGPUShaderResource 时创建
        ID3D11ShaderResourceView    *D3DSRView {nullptr};
        /// 只在 kGPUUnorderedAccess 时创建
        ID3D11UnorderedAccessView   *D3DUAView {nullptr};

    protected:
        D3D11StructuredBuffer() = default;
    };

    class D3D11ConstantBuffer : public RHIConstantBuffer
    {
    public:
        static D3D11ConstantBufferPtr create();

        ~D3D11ConstantBuffer() override;

        void *getNativeObject() const override;
        
        ID3D11Buffer    *D3DBuffer {nullptr};

    protected:
        D3D11ConstantBuffer() = default;
    };

    /**
     * \brief 纹理的子资源视图缓存，键为展开后的 TextureSubresource::key()
     * \remarks 只缓存与默认视图不同的范围，默认范围直接用各像素缓冲上的 D3D*View。
     *          只在渲染线程访问。
     */
    struct D3D11SubresourceViews
    {
        TMap<uint64_t, ID3D11ShaderResourceView*>   SRViews;
        TMap<uint64_t, ID3D11UnorderedAccessView*>  UAViews;
        TMap<uint64_t, ID3D11RenderTargetView*>     RTViews;
        TMap<uint64_t, ID3D11DepthStencilView*>     DSViews;

        ~D3D11SubresourceViews() { release(); }

        void release();
    };

    class D3D11PixelBuffer1D : public RHIPixelBuffer1D
    {
    public:
        static D3D11PixelBuffer1DPtr create();

        ~D3D11PixelBuffer1D() override;

        void *getNativeObject() const override;
        
        ID3D11Texture1D             *D3DTexture {nullptr};
        ID3D11ShaderResourceView    *D3DSRView {nullptr};
        /// 只在 kGPUUnorderedAccess 时创建，覆盖 mip 0 的全部层；其它 mip 见 SubViews
        ID3D11UnorderedAccessView   *D3DUAView {nullptr};
        /// 按子资源创建的视图
        D3D11SubresourceViews       SubViews;
        
    protected:
        D3D11PixelBuffer1D() = default;
    };

    class D3D11PixelBuffer2D : public RHIPixelBuffer2D
    {
    public:
        static D3D11PixelBuffer2DPtr create();

        ~D3D11PixelBuffer2D() override;

        void *getNativeObject() const override;

        /// 紋理對象
        ID3D11Texture2D             *D3DTexture {nullptr};
        /// 紋理資源對象，方便 shader 訪問
        ID3D11ShaderResourceView    *D3DSRView {nullptr};
        /// 用于 render texture 的
        ID3D11RenderTargetView      *D3DRTView {nullptr};
        /// 解決 MSAA 後的紋理，通常用於 render texture
        ID3D11Texture2D             *D3DResolveTex {nullptr};
        /// ResolveSubresource 使用的 typed DXGI 格式（与 D3DResolveTex 格式一致）
        DXGI_FORMAT                 D3DResolveFormat {DXGI_FORMAT_UNKNOWN};
        /// 标记 MSAA 颜色纹理 D3DTexture 已被写入、尚未同步到 D3DResolveTex（仅在 RHI 线程访问）
        bool                        ResolveDirty {false};
        /// 只有用於 depth stencil 的時候才有值
        ID3D11DepthStencilView      *D3DDSView {nullptr};
        /// 只在 kGPUUnorderedAccess 时创建，覆盖 mip 0 的全部层；其它 mip 见 SubViews
        ID3D11UnorderedAccessView   *D3DUAView {nullptr};
        /// 按子资源创建的视图（单个 mip / 面 / 层的 RTV、DSV、SRV、UAV）
        D3D11SubresourceViews       SubViews;
    protected:
        D3D11PixelBuffer2D() = default;
    };

    class D3D11PixelBuffer3D : public RHIPixelBuffer3D
    {
    public:
        static D3D11PixelBuffer3DPtr create();

        ~D3D11PixelBuffer3D() override;

        void *getNativeObject() const override;

        /// 體積紋理對象
        ID3D11Texture3D             *D3DTexture {nullptr};
        /// 紋理資源對象，方便 shader 訪問
        ID3D11ShaderResourceView    *D3DSRView {nullptr};
        /// 只在 kGPUUnorderedAccess 时创建，覆盖 mip 0；其它 mip 见 SubViews
        ID3D11UnorderedAccessView   *D3DUAView {nullptr};
        /// 按子资源创建的视图
        D3D11SubresourceViews       SubViews;

    protected:
        D3D11PixelBuffer3D() = default;
    };

    class D3D11PixelBufferCubemap : public RHIPixelBufferCubemap
    {
    public:
        static D3D11PixelBufferCubemapPtr create();

        ~D3D11PixelBufferCubemap() override;

        void *getNativeObject() const override;

        /// 立方體貼圖紋理對象
        ID3D11Texture2D             *D3DTexture {nullptr};
        /// 紋理資源對象，方便 shader 訪問
        ID3D11ShaderResourceView    *D3DSRView {nullptr};
        /// 按子资源创建的视图
        D3D11SubresourceViews       SubViews;

    protected:
        D3D11PixelBufferCubemap() = default;
    };
}


#endif    /*__T3D_D3D11_RENDER_BUFFER_H__*/
