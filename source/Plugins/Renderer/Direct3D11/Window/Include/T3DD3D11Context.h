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


#ifndef __T3D_D3D11_CONTEXT_H__
#define __T3D_D3D11_CONTEXT_H__


#include "T3DD3D11Prerequisites.h"
#include "T3DD3D11ContextBase.h"
#include "T3DD3D11Query.h"


namespace Tiny3D
{
    class D3D11Context : public D3D11ContextBase
    {
    public:
        static D3D11ContextPtr create();

        TResult init();
        
        TResult swapBackBuffer(D3D11RenderWindow *renderWindow);


        /**
         * \brief 创建 RHI 渲染窗口
         * \param [in] renderWindow : 引擎渲染窗口
         * \return 调用成功返回新建的 RHI 对象
         */
        RHIRenderTargetPtr createRenderWindow(RenderWindow *renderWindow) override;
        
        /**
         * \brief 创建 RHI 渲染纹理
         * \param [in] buffer : 引擎渲染纹理
         * \param [in] shaderReadable : 在 shader 中是否可读
         * \return 调用成功返回新建的 RHI 对象
         */
        RHIPixelBuffer2DPtr createRenderTexture(PixelBuffer2D *buffer) override;

        /**
         * 改变渲染窗口大小
         * @param [in] rw : 要改变大小的渲染窗口对象
         * @param [in] w : 要改变的宽度
         * @param [in] h : 要改变的高度 
         * @return 调用成功返回 T3D_OK
         */
        TResult resizeRenderWindow(D3D11RenderWindow *rw, uint32_t w, uint32_t h);

        /**
         * 改变渲染纹理大小
         * @param [in] rt : 要改变大小的渲染纹理对象
         * @param [in] w : 要改变的宽度
         * @param [in] h : 要改变的高度
         * @return 调用成功返回 T3D_OK
         */
        TResult resizeRenderTexture(RenderTexture *rt, uint32_t w, uint32_t h) override;

        /**
         * 改变渲染目标大小
         * @param [in] rt : 要改变大小的渲染目标
         * @param [in] w : 要改变的宽度 
         * @param [in] h : 要改变的高度
         * @return 调用成功返回 T3D_OK
         */
        TResult resizeRenderTarget(RenderTarget *rt, uint32_t w, uint32_t h) override;

        /**
         * \brief 设置当前渲染目标
         * \param [in] renderTarget : 渲染目标
         * \return 调用成功返回 T3D_OK
         */
        TResult setRenderTarget(RenderTarget *renderTarget) override;

        /**
         * \brief 清除渲染目标
         * \return 调用成功返回 T3D_OK
         */
        TResult resetRenderTarget() override;

        /**
         * \brief 设置视口
         * \param [in] viewport : 视口 
         * \return 
         */
        TResult setViewport(const Viewport &viewport) override;

        /**
         * \brief 设置裁剪矩形（像素坐标，原点左上，Y 向下）
         */
        TResult setScissorRect(int32_t x, int32_t y, uint32_t width, uint32_t height) override;
        
        /**
         * \brief 用指定 RGBA 颜色填充渲染目标的全部颜色附件
         * \param [in] color : 清除颜色（保留 Alpha 分量）
         * \return 调用成功返回 T3D_OK
         */
        TResult clearColor(const ColorRGBA &color) override;

        /**
         * \brief 用指定 RGBA 颜色填充渲染目标的单个颜色附件
         * \param [in] attachmentIndex : 颜色附件下标
         * \param [in] color : 清除颜色（保留 Alpha 分量）
         * \return 调用成功返回 T3D_OK
         */
        TResult clearColor(uint32_t attachmentIndex, const ColorRGBA &color) override;

        /**
         * \brief 按颜色数组批量清除多个颜色附件
         */
        TResult clearColor(const ColorArray &colors) override;

        /**
         * \brief 用指定 RGBA 颜色清除单个颜色附件的像素矩形区域（ID3D11DeviceContext1::ClearView）
         */
        TResult clearColorRect(uint32_t attachmentIndex, const ColorRGBA &color, const ClearRect &rect) override;

        /**
         * @brief 用指定深度值填充渲染目标的 depth buffer
         * @param depth : 深度值
         * @return 调用成功返回 T3D_OK
         */
        TResult clearDepth(Real depth) override;

        /**
         * \brief 用指定深度值和模板值填充渲染目标的 depth buffer 和 stencil buffer
         * \param [in] depth : 深度值
         * \param [in] stencil : 模板值
         * \return 调用成功返回 T3D_OK
         */
        TResult clearDepthStencil(Real depth, uint32_t stencil) override;
        TResult clearStencil(uint32_t stencil) override;

        /**
         * \brief 创建 RHI 颜色混合状态对象
         * \param [in] state : 引擎颜色混合状态对象
         * \return 调用成功返回新建的 RHI 对象
         */
        RHIBlendStatePtr createBlendState(BlendState *state) override;

        /**
         * \brief 创建 RHI 深度模板状态对象
         * \param [in] state : 引擎深度模板状态对象
         * \return 调用成功返回新建的 RHI 对象
         */
        RHIDepthStencilStatePtr createDepthStencilState(DepthStencilState *state) override;

        /**
         * \brief 创建 RHI 光栅化状态对象
         * \param [in] state : 引擎光栅化状态对象
         * \return 调用成功返回新建的 RHI 对象
         */
        RHIRasterizerStatePtr createRasterizerState(RasterizerState *state) override;

        /**
         * \brief 创建 RHI 纹理采样状态对象
         * \param [in] state : 引擎纹理采样状态对象
         * \return 调用成功返回新建的 RHI 对象
         */
        RHISamplerStatePtr createSamplerState(SamplerState *state) override;

        /**
         * \brief 设置颜色混合状态
         * \param [in] state : 混合状态 
         * \return 调用成功返回 T3D_OK
         */
        TResult setBlendState(BlendState *state) override;

        TResult setBlendConstant(const ColorRGBA &color) override;

        /**
         * \brief 设置深度模板状态
         * \param [in] state : 深度模板状态
         * \return 调用成功返回 T3D_OK
         */
        TResult setDepthStencilState(DepthStencilState *state) override;

        /**
         * \brief 设置光栅化状态
         * \param [in] state : 光栅化状态
         * \return 调用成功返回 T3D_OK
         */
        TResult setRasterizerState(RasterizerState *state) override;
        
        /**
         * \brief 创建 RHI 顶点格式对象
         * \param [in] decl : 顶点格式对象
         * \return 调用成功返回 T3D_OK
         */
        RHIVertexDeclarationPtr createVertexDeclaration(VertexDeclaration *decl) override;

        /**
         * \brief 设置顶点格式
         * \param [in] decl : 顶点格式
         * \return 调用成功返回 T3D_OK
         */
        TResult setVertexDeclaration(VertexDeclaration *decl) override;
        
        /**
         * \brief 创建 RHI 顶点缓冲区对象
         * \param [in] buffer : 引擎的顶点缓冲区对象
         * \return 调用成功返回 RHI 对象
         */
        RHIVertexBufferPtr createVertexBuffer(VertexBuffer *buffer) override;

        /**
         * \brief 设置渲染用的顶点缓冲对象
         * \param [in] startSlot : 缓冲区的插槽，对应 shader 寄存器索引
         * \param [in] buffers : 顶点缓冲对象
         * \param [in] strides : 顶点跨度，也就是一个顶点的大小
         * \param [in] offsets : 相对缓冲区开始的偏移
         * \return 调用成功返回 T3D_OK
         */
        TResult setVertexBuffers(uint32_t startSlot, const VertexBuffers &buffers, const VertexStrides &strides, const VertexOffsets &offsets) override;
        TResult setVertexBuffer(uint32_t slot, VertexBuffer *buffer, uint32_t stride, uint32_t offset) override;

        /**
         * \brief 创建 RHI 索引缓冲对象
         * \param [in] buffer : 引擎的索引缓冲对象
         * \return 调用成功返回 RHI 对象
         */
        RHIIndexBufferPtr createIndexBuffer(IndexBuffer *buffer) override;

        /**
         * \brief 设置渲染用的索引缓冲对象
         * \param [in] buffer : 索引缓冲对象
         * \return 调用成功返回 T3D_OK
         */
        TResult setIndexBuffer(IndexBuffer *buffer) override;

        /**
         * \brief 创建 RHI 常量缓冲对象
         * \param [in] buffer : 引擎的常量缓冲区对象
         * \return 调用成功返回 RHI 对象
         */
        RHIConstantBufferPtr createConstantBuffer(ConstantBuffer *buffer) override;

        /**
         * \brief 创建 RHI 结构化缓冲对象
         * \param [in] buffer : 引擎的结构化缓冲对象
         * \return 调用成功返回 RHI 对象
         */
        RHIStructuredBufferPtr createStructuredBuffer(StructuredBuffer *buffer) override;

        /**
         * \brief 创建 RHI 像素缓冲区对象
         * \param [in] buffer : 引擎像素缓冲区对象
         * \return 调用成功返回 RHI 对象
         */
        RHIPixelBuffer1DPtr createPixelBuffer1D(PixelBuffer1D *buffer) override;

        /**
         * \brief 创建 RHI 像素缓冲区对象
         * \param [in] buffer : 引擎像素缓冲区对象
         * \return 调用成功返回 RHI 对象
         */
        RHIPixelBuffer2DPtr createPixelBuffer2D(PixelBuffer2D *buffer) override;

        /**
         * \brief 创建 RHI 像素缓冲区对象
         * \param [in] buffer : 引擎像素缓冲区对象
         * \return 调用成功返回 RHI 对象
         */
        RHIPixelBuffer3DPtr createPixelBuffer3D(PixelBuffer3D *buffer) override;

        /**
         * \brief 创建 RHI 立方体贴图像素缓冲区对象
         * \param [in] buffer : 引擎像素缓冲区对象
         * \return 调用成功返回 RHI 对象
         */
        RHIPixelBufferCubemapPtr createPixelBufferCubemap(PixelBufferCubemap *buffer) override;
        
        /**
         * \brief 创建 RHI 顶点着色器对象
         * \param [in] shader : 引擎使用的顶点着色器对象
         * \return 调用成功返回 RHI 对象
         */
        RHIShaderPtr createVertexShader(ShaderVariant *shader) override;

        /**
         * \brief 设置渲染使用的顶点着色器
         * \param [in] shader : 引擎使用的顶点着色器对象
         * \return 调用成功返回 T3D_OK
         */
        TResult setVertexShader(ShaderVariant *shader) override;

        /**
         * \brief 设置 vs 的常量缓冲区
         * \param [in] startSlot : 常量缓冲区的插槽，对应 shader 中常量寄存器索引
         * \param [in] buffers : 常量缓冲区对象数组
         * \return 调用成功返回 T3D_OK
         */
        TResult setVSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;

        TResult setVSConstantBuffer(uint32_t slot, ConstantBuffer *buffer,
            const ConstantBufferRange &range = ConstantBufferRange()) override;

        /**
         * \brief 设置 vs 的像素缓冲区
         * \param [in] startSlot : 像素缓冲区的插槽，对应 shader 中像素寄存器索引
         * \param [in] buffers : 像素缓冲区对象数组
         * \return 调用成功返回 3D_OK
         */
        TResult setVSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources = TextureSubresources()) override;

        /**
         * \brief 设置 vs 的结构化缓冲或原始缓冲（只读 SRV 路径）
         * \param [in] startSlot : 起始 t 寄存器槽位
         * \param [in] buffers : 着色器缓冲资源数组
         * \return 调用成功返回 T3D_OK
         */
        TResult setVSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers) override;

        /**
         * \brief 设置 vs 纹理采样器
         * \param [in] startSlot : 采样器的插槽，对应 shader 中采样器寄存器索引
         * \param [in] samplers : 纹理采样器对象数组
         * \return 调用成功返回 T3D_OK
         */
        TResult setVSSamplers(uint32_t startSlot, const Samplers &samplers) override;
        
        /**
         * \brief 创建 RHI 像素着色器对象
         * \param [in] shader : 引擎使用的像素着色器对象
         * \return 调用成功返回 RHI 对象
         */
        RHIShaderPtr createPixelShader(ShaderVariant *shader) override;

        /**
         * \brief 设置渲染使用的像素着色器
         * \param [in] shader : 引擎使用的像素着色器对象
         * \return 调用成功返回 T3D_OK
         */
        TResult setPixelShader(ShaderVariant *shader) override;

        /**
         * \brief 设置 ps 的常量缓冲区
         * \param [in] startSlot : 常量缓冲区的插槽，对应 shader 中常量寄存器索引
         * \param [in] buffers : 常量缓冲区对象数组
         * \return 调用成功返回 T3D_OK
         */
        TResult setPSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;

        TResult setPSConstantBuffer(uint32_t slot, ConstantBuffer *buffer,
            const ConstantBufferRange &range = ConstantBufferRange()) override;

        /**
         * \brief 设置 ps 的像素缓冲区
         * \param [in] startSlot : 像素缓冲区的插槽，对应 shader 中像素寄存器索引
         * \param [in] buffers : 像素缓冲区对象数组
         * \return 调用成功返回 3D_OK
         */
        TResult setPSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources = TextureSubresources()) override;

        /**
         * \brief 设置 ps 的结构化缓冲或原始缓冲（只读 SRV 路径）
         * \param [in] startSlot : 起始 t 寄存器槽位
         * \param [in] buffers : 着色器缓冲资源数组
         * \return 调用成功返回 T3D_OK
         */
        TResult setPSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers) override;

        /**
         * \brief 设置 ps 纹理采样器
         * \param [in] startSlot : 采样器的插槽，对应 shader 中采样器寄存器索引
         * \param [in] samplers : 纹理采样器对象数组
         * \return 调用成功返回 T3D_OK
         */
        TResult setPSSamplers(uint32_t startSlot, const Samplers &samplers) override;
        
        /**
         * \brief 创建 RHI 曲面细分着色器
         * \param [in] shader : 引擎使用的曲面细分着色器对象
         * \return 调用成功返回 RHI 对象
         */
        RHIShaderPtr createHullShader(ShaderVariant *shader) override;

        /**
         * \brief 设置渲染使用的曲面细分着色器
         * \param [in] shader : 引擎使用的曲面细分着色器对象
         * \return 调用成功返回 T3D_OK
         */
        TResult setHullShader(ShaderVariant *shader) override;

        /**
         * \brief 设置 hs 的常量缓冲区
         * \param [in] startSlot : 常量缓冲区的插槽，对应 shader 中常量寄存器索引
         * \param [in] buffers : 常量缓冲区对象数组
         * \return 调用成功返回 T3D_OK
         */
        TResult setHSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;

        TResult setHSConstantBuffer(uint32_t slot, ConstantBuffer *buffer,
            const ConstantBufferRange &range = ConstantBufferRange()) override;

        /**
         * \brief 设置 hs 的像素缓冲区
         * \param [in] startSlot : 像素缓冲区的插槽，对应 shader 中像素寄存器索引
         * \param [in] buffers : 像素缓冲区对象数组
         * \return 调用成功返回 3D_OK
         */
        TResult setHSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources = TextureSubresources()) override;

        /**
         * \brief 设置 hs 纹理采样器
         * \param [in] startSlot : 采样器的插槽，对应 shader 中采样器寄存器索引
         * \param [in] samplers : 纹理采样器对象数组
         * \return 调用成功返回 T3D_OK
         */
        TResult setHSSamplers(uint32_t startSlot, const Samplers &samplers) override;
        
        /**
         * \brief 创建 RHI 域着色器
         * \param [in] shader : 引擎使用的域着色器对象 
         * \return 调用成功返回 RHI 对象
         */
        RHIShaderPtr createDomainShader(ShaderVariant *shader) override;

        /**
         * \brief 设置渲染使用的域着色器
         * \param [in] shader : 引擎使用的域着色器
         * \return 调用成功返回 T3D_OK
         */
        TResult setDomainShader(ShaderVariant *shader) override;

        /**
         * \brief 设置 ds 的常量缓冲区
         * \param [in] startSlot : 常量缓冲区的插槽，对应 shader 中常量寄存器索引
         * \param [in] buffers : 常量缓冲区对象数组
         * \return 调用成功返回 T3D_OK
         */
        TResult setDSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;

        TResult setDSConstantBuffer(uint32_t slot, ConstantBuffer *buffer,
            const ConstantBufferRange &range = ConstantBufferRange()) override;

        /**
         * \brief 设置 ds 的像素缓冲区
         * \param [in] startSlot : 像素缓冲区的插槽，对应 shader 中像素寄存器索引
         * \param [in] buffers : 像素缓冲区对象数组
         * \return 调用成功返回 3D_OK
         */
        TResult setDSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources = TextureSubresources()) override;

        /**
         * \brief 设置 ds 纹理采样器
         * \param [in] startSlot : 采样器的插槽，对应 shader 中采样器寄存器索引
         * \param [in] samplers : 纹理采样器对象数组
         * \return 调用成功返回 T3D_OK
         */
        TResult setDSSamplers(uint32_t startSlot, const Samplers &samplers) override;
        
        /**
         * \brief 创建 RHI 几何着色器
         * \param [in] shader : 引擎使用的几何着色器对象 
         * \return 调用成功返回 RHI 对象
         */
        RHIShaderPtr createGeometryShader(ShaderVariant *shader) override;

        /**
         * \brief 设置渲染使用的几何着色器
         * \param [in] shader : 引擎使用的几何着色器
         * \return 调用成功返回 T3D_OK
         */
        TResult setGeometryShader(ShaderVariant *shader) override;

        /**
         * \brief 设置 gs 的常量缓冲区
         * \param [in] startSlot : 常量缓冲区的插槽，对应 shader 中常量寄存器索引
         * \param [in] buffers : 常量缓冲区对象数组
         * \return 调用成功返回 T3D_OK
         */
        TResult setGSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;

        TResult setGSConstantBuffer(uint32_t slot, ConstantBuffer *buffer,
            const ConstantBufferRange &range = ConstantBufferRange()) override;

        /**
         * \brief 设置 gs 的像素缓冲区
         * \param [in] startSlot : 像素缓冲区的插槽，对应 shader 中像素寄存器索引
         * \param [in] buffers : 像素缓冲区对象数组
         * \return 调用成功返回 3D_OK
         */
        TResult setGSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources = TextureSubresources()) override;

        /**
         * \brief 设置 gs 纹理采样器
         * \param [in] startSlot : 采样器的插槽，对应 shader 中采样器寄存器索引
         * \param [in] samplers : 纹理采样器对象数组
         * \return 调用成功返回 T3D_OK
         */
        TResult setGSSamplers(uint32_t startSlot, const Samplers &samplers) override;
        
        /**
         * \brief 创建 RHI 计算着色器
         * \param [in] shader : 引擎使用的计算着色器对象 
         * \return 调用成功返回 RHI 对象
         */
        RHIShaderPtr createComputeShader(ShaderVariant *shader) override;

        /**
         * \brief 设置渲染使用的计算着色器
         * \param [in] shader : 引擎使用的计算着色器
         * \return 调用成功返回 T3D_OK
         */
        TResult setComputeShader(ShaderVariant *shader) override;

        /**
         * \brief 设置 cs 的常量缓冲区
         * \param [in] startSlot : 常量缓冲区的插槽，对应 shader 中常量寄存器索引
         * \param [in] buffers : 常量缓冲区对象数组
         * \return 调用成功返回 T3D_OK
         */
        TResult setCSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;

        TResult setCSConstantBuffer(uint32_t slot, ConstantBuffer *buffer,
            const ConstantBufferRange &range = ConstantBufferRange()) override;

        /**
         * \brief 设置 cs 的像素缓冲区
         * \param [in] startSlot : 像素缓冲区的插槽，对应 shader 中像素寄存器索引
         * \param [in] buffers : 像素缓冲区对象数组
         * \return 调用成功返回 3D_OK
         */
        TResult setCSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources = TextureSubresources()) override;

        /**
         * \brief 设置 cs 纹理采样器
         * \param [in] startSlot : 采样器的插槽，对应 shader 中采样器寄存器索引
         * \param [in] samplers : 纹理采样器对象数组
         * \return 调用成功返回 T3D_OK
         */
        TResult setCSSamplers(uint32_t startSlot, const Samplers &samplers) override;

        /**
         * \brief 设置 cs 的结构化缓冲或原始缓冲（只读 SRV 路径）
         * \param [in] startSlot : 起始 t 寄存器槽位
         * \param [in] buffers : 着色器缓冲资源数组
         * \return 调用成功返回 T3D_OK
         */
        TResult setCSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers) override;

        /**
         * \brief 设置 cs 的可读写资源（UAV）
         * \param [in] startSlot : 起始 u 寄存器槽位
         * \param [in] buffers : 待绑定资源数组，元素可为 nullptr 表示解绑该槽位
         * \param [in] initialCounts : Append/Consume 或带计数器缓冲的初始计数；空数组表示全部保持原值
         * \return 调用成功返回 T3D_OK
         */
        TResult setCSUnorderedAccessBuffers(uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts = UAVInitialCounts(), const TextureSubresources &subresources = TextureSubresources()) override;

        /**
         * \brief 设置 PS 阶段的 UAV，与当前颜色输出一起经 OMSetRenderTargetsAndUnorderedAccessViews 提交
         * \param [in] startSlot : 起始槽位，不能小于当前渲染目标的颜色输出数
         * \param [in] buffers : 待绑定资源数组，元素可为 nullptr 表示解绑该槽位
         * \param [in] initialCounts : 带计数器缓冲的初始计数；空数组表示全部保持原值
         * \param [in] subresources : 像素缓冲 UAV 的子资源范围
         * \return 调用成功返回 T3D_OK；功能级别低于 11.0 返回 T3D_ERR_NOT_IMPLEMENT；参数非法返回 T3D_ERR_INVALID_PARAM
         */
        TResult setPSUnorderedAccessBuffers(uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts = UAVInitialCounts(), const TextureSubresources &subresources = TextureSubresources()) override;

        /**
         * \brief 派发计算任务
         * \param [in] groupCountX : X 维线程组数
         * \param [in] groupCountY : Y 维线程组数
         * \param [in] groupCountZ : Z 维线程组数
         * \return 调用成功返回 T3D_OK
         */
        TResult dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) override;

        /**
         * \brief 用 GPU 缓冲中的参数派发计算任务
         * \param [in] argsBuffer : 参数缓冲，必须带 kGPUIndirectArgs
         * \param [in] argsOffset : 参数在缓冲内的字节偏移，必须是 4 的倍数
         * \return 调用成功返回 T3D_OK
         */
        TResult dispatchIndirect(RenderBuffer *argsBuffer, size_t argsOffset) override;

        /**
         * \brief 插入 UAV 写后读屏障
         * \param [in] buffers : 需要同步的资源；空数组表示全量屏障
         * \return 调用成功返回 T3D_OK
         */
        TResult uavBarrier(const UnorderedAccessBuffers &buffers) override;

        /**
         * \brief 用 ClearUnorderedAccessViewUint 把 UAV 写成同一个整数。纹理只清 mip 0
         */
        TResult clearUnorderedAccess(RenderBuffer *buffer, const uint32_t value[4]) override;

        /**
         * \brief 用 ClearUnorderedAccessViewFloat 把浮点或归一化 UAV 写成同一个浮点
         */
        TResult clearUnorderedAccess(RenderBuffer *buffer, const float value[4]) override;

        /**
         * \brief 把 UAV 的隐藏计数器复制到普通缓冲的指定偏移
         * \param [in] dst : 目标缓冲，通常带 kGPUIndirectArgs
         * \param [in] dstOffset : 目标偏移，必须是 4 的倍数
         * \param [in] src : 带隐藏计数器的源缓冲
         * \return 调用成功返回 T3D_OK
         */
        TResult copyStructureCount(RenderBuffer *dstBuffer, size_t dstOffset, RenderBuffer *srcBuffer) override;

        /**
         * \brief 设置渲染图元类型
         * \param [in] primitive : 图元类型
         * \return 调用成功返回 T3D_OK
         */
        TResult setPrimitiveType(PrimitiveType primitive) override;
        
        /**
         * \brief 根据上下文设置好的资源、状态来渲染，带顶点索引的绘制
         * \param [in] indexCount : 索引数量
         * \param [in] startIndex : 索引缓冲区起始位置
         * \param [in] baseVertex : 用于索引的基础顶点位置。这个值会被加到索引值上，然后再用来索引顶点缓冲区
         * \return 调用成功返回 T3D_OK
         */
        TResult render(uint32_t indexCount, uint32_t startIndex, uint32_t baseVertex) override;

        /**
         * \brief 根据上下文设置好的资源、状态来渲染，不带顶点索引的绘制
         * \param [in] vertexCount : 顶点数量
         * \param [in] startVertex : 顶点缓冲区其实位置
         * \return 调用成功返回 T3D_OK
         */
        TResult render( uint32_t vertexCount, uint32_t startVertex) override;

        /**
         * \brief 实例化绘制，带顶点索引
         * \param [in] indexCount : 单个实例的索引数量
         * \param [in] instanceCount : 实例数量
         * \param [in] startIndex : 索引缓冲区起始位置
         * \param [in] baseVertex : 索引基础顶点偏移
         * \param [in] startInstance : 起始实例编号
         * \return 调用成功返回 T3D_OK
         */
        TResult renderIndexedInstanced(uint32_t indexCount, uint32_t instanceCount, uint32_t startIndex, int32_t baseVertex, uint32_t startInstance) override;

        /**
         * \brief 实例化绘制，不带顶点索引
         * \param [in] vertexCount : 单个实例的顶点数量
         * \param [in] instanceCount : 实例数量
         * \param [in] startVertex : 顶点缓冲区起始位置
         * \param [in] startInstance : 起始实例编号
         * \return 调用成功返回 T3D_OK
         */
        TResult renderInstanced(uint32_t vertexCount, uint32_t instanceCount, uint32_t startVertex, uint32_t startInstance) override;

        /**
         * \brief 用 GPU 缓冲中的参数做带索引的实例化绘制
         * \param [in] argsBuffer : 参数缓冲，布局同 DrawIndexedIndirectArgs
         * \param [in] argsOffset : 参数字节偏移，必须是 4 的倍数
         * \return 调用成功返回 T3D_OK
         */
        TResult renderIndexedIndirect(RenderBuffer *argsBuffer, size_t argsOffset) override;

        /**
         * \brief 用 GPU 缓冲中的参数做不带索引的实例化绘制
         * \param [in] argsBuffer : 参数缓冲，布局同 DrawIndirectArgs
         * \param [in] argsOffset : 参数字节偏移，必须是 4 的倍数
         * \return 调用成功返回 T3D_OK
         */
        TResult renderIndirect(RenderBuffer *argsBuffer, size_t argsOffset) override;

        /**
         * \brief 清除所有状态、渲染资源，包括 RenderTarget
         * \return 调用成功返回 T3D_OK
         */
        TResult reset() override;

        /**
         * \brief 从源渲染目标传输图像数据到目标渲染目标
         */
        TResult blit(RenderTarget *src, RenderTarget *dst, const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO, const Vector3 dstOffset = Vector3::ZERO, const TextureSubresource &srcSubresource = TextureSubresource(), const TextureSubresource &dstSubresource = TextureSubresource()) override;

        /**
         * \brief 从源纹理传输图像数据到目标渲染目标
         */
        TResult blit(Texture *src, RenderTarget *dst, const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO, const Vector3 dstOffset = Vector3::ZERO, const TextureSubresource &srcSubresource = TextureSubresource(), const TextureSubresource &dstSubresource = TextureSubresource()) override;

        /**
         * \brief 从源渲染目标传输图像数据到目标纹理
         */
        TResult blit(RenderTarget *src, Texture *dst, const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO, const Vector3 dstOffset = Vector3::ZERO, const TextureSubresource &srcSubresource = TextureSubresource(), const TextureSubresource &dstSubresource = TextureSubresource()) override;

        /**
         * \brief 从源纹理传输图像数据到目标纹理
         */
        TResult blit(Texture *src, Texture *dst, const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO, const Vector3 dstOffset = Vector3::ZERO, const TextureSubresource &srcSubresource = TextureSubresource(), const TextureSubresource &dstSubresource = TextureSubresource()) override;

        /**
         * \brief 从源缓冲区复制整个缓冲区数据到目标缓冲区
         * \param [in] src : 源渲染缓冲区
         * \param [in] dst : 目标渲染缓冲区
         * \param [in] srcOffset : 源缓冲区起始偏移
         * \param [in] size : 复制数据的大小
         * \param [in] dstOffset : 目标缓冲区起始偏移
         * \return 调用成功返回 T3D_OK
         */
        TResult copyTexture(PixelBuffer *src, PixelBuffer *dst,
            const TextureSubresource &srcSubresource = TextureSubresource(),
            const TextureSubresource &dstSubresource = TextureSubresource(),
            const TextureBox &srcBox = TextureBox(),
            uint32_t dstX = 0, uint32_t dstY = 0, uint32_t dstZ = 0) override;

        TResult copyBuffer(RenderBuffer *src, RenderBuffer *dst, size_t srcOffset = 0, size_t size = 0, size_t dstOffset = 0) override;

        TResult generateMips(PixelBuffer *buffer) override;

        /**
         * \brief 写 GPU 缓冲区，在写完之前 buffer 不能释放，写完之后，内部会去释放 buffer 空间。 调用本接口，renderBuffer 必须绑定 CPUAccessWrite
         * \param [in] renderBuffer : GPU 缓冲区 
         * \param [in] buffer : CPU 的数据缓冲区
         * \param [in] discardWholeBuffer : 映射到内存的资源用于写入，之前的资源数据将会被抛弃。 该参数为 true 的时候，renderBuffer 必须绑定 Usage::kDynamic
         * \return 调用成功返回 T3D_OK
         */
        TResult writeBuffer(RenderBuffer *renderBuffer, const Buffer &buffer, bool discardWholeBuffer = false, size_t dstOffset = 0) override;

        /**
         * \brief 从 CPU 更新纹理指定 mip / 数组切片的全部或子区域像素数据
         * \param [in] buffer : 目标像素缓冲
         * \param [in] mipLevel : 目标 mip 层级
         * \param [in] arraySlice : 目标数组切片（Cube 为面号，3D 须为 0）
         * \param [in] box : 更新子区域（全 0 表示整层）
         * \param [in] data : CPU 源像素数据指针
         * \param [in] rowPitch : 源行距（字节），0 表示紧凑排列
         * \param [in] depthPitch : 源切片距（字节），0 表示紧凑排列
         * \return 调用成功返回 T3D_OK
         */
        TResult updateTexture(PixelBuffer *buffer, uint32_t mipLevel, uint32_t arraySlice,
            const TextureBox &box, const void *data, uint32_t rowPitch = 0, uint32_t depthPitch = 0) override;

        /**
         * \brief 发起线性缓冲的 GPU→CPU 读回，只把 Copy→staging 录进命令流
         * \param [in] src : 源缓冲，必须是 VB / IB / CB / StructuredBuffer 且带 kCPURead
         * \param [in] offset : 起始字节偏移
         * \param [in] size : 读取字节数，0 表示从 offset 到末尾
         * \return 成功返回读回票据，失败返回 ReadbackHandle::invalid()
         * \note 必须在 beginRender / endRender 之间调用
         */
        ReadbackHandle map(RenderBuffer *src, size_t offset, size_t size) override;

        /**
         * \brief 发起纹理的 GPU→CPU 读回，只把 Resolve / Copy→staging 录进命令流
         * \param [in] src : 源像素缓冲，必须带 kCPURead
         * \param [in] region : 子区域，mip + arraySlice 选定子资源
         * \return 成功返回读回票据，失败返回 ReadbackHandle::invalid()
         * \note 压缩格式与深度模板格式本期拒绝
         */
        ReadbackHandle map(RenderBuffer *src, const ReadbackRegion &region) override;

        /**
         * \brief 推完命令队列并映射 staging，把读回数据填进 dst
         * \param [in] handle : map 返回的票据
         * \param [out] dst : 由本函数分配的紧凑数据，调用方负责 release()
         * \return 调用成功返回 T3D_OK
         * \warning 阻塞等待 GPU
         */
        TResult unmap(ReadbackHandle handle, Buffer &dst) override;

        /// 用 ID3DUserDefinedAnnotation::BeginEvent 开始一个调试分组
        TResult beginDebugGroup(const String &name) override;

        /// 用 ID3DUserDefinedAnnotation::EndEvent 结束调试分组
        TResult endDebugGroup() override;

        /// 用 ID3DUserDefinedAnnotation::SetMarker 插入调试标记
        TResult setDebugMarker(const String &name) override;

        /// 用 WKPDID_D3DDebugObjectName 给底层资源及其视图命名
        TResult setDebugName(RenderResource *resource) override;

        /**
         * \brief 创建查询；kBinaryOcclusion 建成 ID3D11Predicate
         */
        RHIQueryPtr createQuery(QueryType type) override;

        TResult beginQuery(RHIQuery *query) override;

        /**
         * \brief 结束查询；时间戳查询会挂到本帧的 Disjoint 查询上
         */
        TResult endQuery(RHIQuery *query) override;

        /**
         * \brief 以 SetPredication(predicate, FALSE) 设置条件渲染
         * \remarks D3D11 的条件渲染同样会跳过 Clear / Copy / ResolveSubresource
         */
        TResult setPredication(RHIQuery *query) override;

        TResult beginRender() override;

        /**
         * \brief 结束本帧的 Disjoint 查询并轮询已完成的查询结果
         */
        TResult endRender() override;

        TResult beginPass() override { return T3D_OK; }
        TResult endPass() override { return T3D_OK; }

        /// 主动查询 ID3D11Device::GetDeviceRemovedReason（线程安全）
        TResult checkDeviceLost() override;

        ID3D11Device *getD3DDevice() const { return mD3DDevice; }

        ID3D11DeviceContext *getD3DDeviceContext() const { return mD3DDeviceContext; }
        
    protected:
        D3D11Context();

        ~D3D11Context() override;

        void traceDebugInfo(const String &tag = "", const String &func = "");

        /**
         * \brief 按已创建设备的 feature level 填充 mCapabilities
         * \note 必须在 mFeatureLevel 确定之后、任何资源创建之前调用
         */
        /// 按设备特性级别、D3D11.1 选项与格式支持填充 mCapabilities
        void fillCapabilities();

        /// 在关键 D3D11 / DXGI API 返回 FAILED(hr) 时调用 GetDeviceRemovedReason，
        /// 确认设备已移除/重置时格式化可读原因、上报基类并返回 true
        bool handleDeviceError(HRESULT hr, const char *operation);

        /// 用 CheckFormatSupport 查询单个格式的 PixelFormatSupportFlags
        uint32_t queryFormatSupport(PixelFormat format, bool hasFullCompute) const;
        
        TResult clearColor(RenderWindow *window, const ColorRGBA &color);

        /// 清除纹理型渲染目标的颜色附件，用当前渲染目标上各附件所选的子资源
        TResult clearColor(RenderTarget *renderTarget, const ColorRGBA &color);

        /**
         * \brief 清除当前渲染目标的深度模板附件，clearDepth 与 clearDepthStencil 共用
         * \param [in] clearFlags : D3D11_CLEAR_DEPTH / D3D11_CLEAR_STENCIL 的组合
         * \param [in] depth : 深度清除值
         * \param [in] stencil : 模板清除值
         * \return 调用成功返回 T3D_OK；当前渲染目标没有任何深度模板附件时也返回 T3D_OK
         */
        TResult clearDepthStencilView(uint32_t clearFlags, Real depth, uint8_t stencil);

        void setupBlitQuad();

        enum class BlitSourceKind : uint32_t
        {
            kTexture2D = 0,
            kTexture2DArray,
            kTextureCube,
            kTextureCubeArray,
        };

        /**
         * \brief 用全屏四边形把源纹理（2D / 2DArray / Cube / CubeArray）的一块矩形区域绘制到目标 RTV 的一块矩形区域
         */
        TResult blitRegion(ID3D11ShaderResourceView *pD3DSRV, ID3D11RenderTargetView *pD3DRTView, ID3D11DepthStencilView *pD3DDSView,
            uint32_t srcWidth, uint32_t srcHeight, const Vector3 &srcOffset, const Vector3 &srcSize,
            const Vector3 &dstOffset, const Vector3 &dstSize,
            BlitSourceKind sourceKind = BlitSourceKind::kTexture2D,
            uint32_t faceOrSlice = 0, uint32_t cubeIndex = 0, uint32_t srcMipLevel = 0);

        /**
         * \brief 把扁平像素数据按 [arraySlice][mipLevel] 顺序切分为 D3D11 子资源数组
         * \param [in] data : CPU 数据首地址，可为 nullptr（表示不上传初始数据）
         * \param [in] dataSize : CPU 数据字节数，用于越界校验
         * \param [in] format : 像素格式，用于计算每像素字节数
         * \param [in] width : 顶层宽度
         * \param [in] height : 顶层高度，1D 纹理传 1
         * \param [in] depth : 顶层深度，非 3D 纹理传 1
         * \param [in] mipLevels : mip 层数，至少 1
         * \param [in] arraySize : 数组层数（Cubemap 传 6 * 立方体个数），至少 1
         * \param [out] outSubresources : 输出的子资源描述数组，data 为空时返回空数组
         * \return 像素格式未登记或数据不足以覆盖全部子资源时返回 T3D_ERR_INVALID_PARAM
         */
        TResult buildSubresourceData(const uint8_t *data, size_t dataSize, PixelFormat format, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevels, uint32_t arraySize, TArray<D3D11_SUBRESOURCE_DATA> &outSubresources);

        /**
         * \brief blit 操作的一个端点（源或目标）解析结果
         */
        struct BlitEndpoint
        {
            /// 用于 CopyResource / CopySubresourceRegion 的资源
            ID3D11Resource              *Resource {nullptr};
            /// 用于全屏四边形路径的源视图；不可采样时为 nullptr
            ID3D11ShaderResourceView    *SRView {nullptr};
            /// 用于全屏四边形路径的目标视图；不可作为 RT 时为 nullptr
            ID3D11RenderTargetView      *RTView {nullptr};
            /// 目标深度模板视图，可为 nullptr
            ID3D11DepthStencilView      *DSView {nullptr};
            /// 底层 RenderTexture 的 RHI 对象，用于按子资源获取单层/单级 mip RTV
            D3D11PixelBuffer2D          *RenderTexBuf {nullptr};
            /// 资源宽度（mip 0）
            uint32_t                     Width {0};
            /// 资源高度（mip 0）
            uint32_t                     Height {0};
            /// 资源深度（mip 0），非 3D 资源为 1
            uint32_t                     Depth {1};
            /// mip 层数
            uint32_t                     MipLevels {1};
            /// 数组层数（Cubemap 为 6 * cubeCount）
            uint32_t                     ArraySize {1};
            /// 是否为立方体贴图（TT_CUBE / TT_CUBE_ARRAY / Cube RenderTexture）
            bool                         IsCubemap {false};
            /// 是否为深度/模板纹理
            bool                         IsDepth {false};
            /// 资源的 DXGI 格式
            DXGI_FORMAT                  Format {DXGI_FORMAT_UNKNOWN};
            /// 资源的 MSAA 采样数
            uint32_t                     SampleCount {1};
        };

        /**
         * \brief 用底层资源自身的 GetDesc 填充端点的尺寸、格式与采样数
         * \param [in] resource : 已创建的 D3D11 纹理资源，为 nullptr 时不做任何事
         * \param [in,out] out : 待填充的端点，视图成员保持不变
         * \note 直接问 D3D11 而不是读引擎描述，能正确覆盖 MSAA Resolve 副本、BackBuffer 等场景
         */
        void describeD3DResource(ID3D11Resource *resource, BlitEndpoint &out);

        /**
         * \brief 从纹理解析出 blit 端点
         * \param [in] tex : 源或目标纹理
         * \param [in] asSource : true 表示作为拷贝源，MSAA 的 RenderTexture 会先做一次 Resolve
         * \param [out] out : 解析结果
         * \return 纹理类型不支持或底层资源未创建时返回对应错误码
         */
        TResult resolveBlitEndpoint(Texture *tex, bool asSource, BlitEndpoint &out);

        /**
         * \brief 从渲染目标解析出 blit 端点，纹理型优先处理 attachment 0，无颜色附件时回退深度附件
         * \param [in] rt : 源或目标渲染目标
         * \param [in] asSource : true 表示作为拷贝源
         * \param [out] out : 解析结果
         * \note 子资源选择已在主线程提交 blit 时固化，本函数不再读取 RenderTarget 上可变的子资源配置
         * \return 底层资源未创建时返回对应错误码
         */
        TResult resolveBlitEndpoint(RenderTarget *rt, bool asSource, BlitEndpoint &out);

        /**
         * \brief 判断两个端点能否直接用 D3D11 的拷贝 API 传输
         * \param [in] src : 源端点
         * \param [in] dst : 目标端点
         * \param [in] regionCopy : true 判断 CopySubresourceRegion，false 判断 CopyResource
         * \return 兼容返回 true
         */
        bool isDirectCopyCompatible(const BlitEndpoint &src, const BlitEndpoint &dst, bool regionCopy) const;

        /**
         * \brief 在两个已解析端点之间执行传输，按兼容性依次尝试直接拷贝、MSAA Resolve、全屏四边形绘制
         */
        TResult doBlit(const BlitEndpoint &src, const BlitEndpoint &dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 &dstOffset,
            const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource);

        /**
         * \brief 从渲染缓冲区取出底层 D3D11 资源
         * \param [in] buffer : 渲染缓冲区
         * \return 类型不支持或 RHI 资源未创建时返回 nullptr
         */
        ID3D11Resource *getD3DResource(RenderBuffer *buffer);

        /**
         * \brief 从渲染缓冲区取出 UAV
         * \param [in] buffer : 渲染缓冲区
         * \return 资源未带 kGPUUnorderedAccess、类型不支持或 RHI 资源未创建时返回 nullptr
         * \note 纹理类资源返回 mip 0 的 UAV，其它 mip 用带子资源的重载
         */
        ID3D11UnorderedAccessView *getD3DUAView(RenderBuffer *buffer);

        /**
         * \brief 从渲染缓冲区取出 SRV
         * \param [in] buffer : 渲染缓冲区
         * \return 不可采样、类型不支持或 RHI 资源未创建时返回 nullptr
         */
        ID3D11ShaderResourceView *getD3DSRView(RenderBuffer *buffer);

        /**
         * \brief 取出纹理指定子资源的 SRV，默认范围返回默认视图，其它范围按需创建并缓存
         * \param [in] buffer : 渲染缓冲区
         * \param [in] sub : 子资源范围
         * \param [in] func : 出错日志里的调用方名字
         * \return 子资源越界、资源不是纹理或创建失败时返回 nullptr；只在渲染线程调用
         */
        ID3D11ShaderResourceView *getD3DSRView(RenderBuffer *buffer, const TextureSubresource &sub, const char *func);

        /// 取出纹理指定 mip / 层的 UAV，规则同 SRV 重载，mipCount 须为 0 或 1
        ID3D11UnorderedAccessView *getD3DUAView(RenderBuffer *buffer, const TextureSubresource &sub, const char *func);

        /// 取出渲染纹理指定 mip / 层的 RTV
        ID3D11RenderTargetView *getD3DRTView(D3D11PixelBuffer2D *buffer, const TextureSubresource &sub, const char *func);

        /**
         * \brief 取出深度渲染纹理指定 mip / 层的 DSV
         * \param [in] readOnly : DepthStencilReadOnlyFlags，非 0 时取带 D3D11_DSV_READ_ONLY_* 的视图；
         *          没有模板的格式忽略 kReadOnlyStencil
         */
        ID3D11DepthStencilView *getD3DDSView(D3D11PixelBuffer2D *buffer, const TextureSubresource &sub, uint32_t readOnly, const char *func);

        /// 取出 D3D11 纹理资源上的子资源视图缓存，非纹理返回 nullptr
        D3D11SubresourceViews *getSubresourceViews(RenderBuffer *buffer);

        /**
         * \brief 为缓冲创建 SRV / UAV，createStructuredBuffer 与 VB / IB 的 UAV 补齐共用
         * \param [in] d3dBuffer : 已创建的 D3D11 缓冲
         * \param [in] kind : 缓冲形态，非结构化缓冲传 kByteAddress 或 kTyped
         * \param [in] format : kTyped 时的元素格式
         * \param [in] elementSize : 单个元素字节数
         * \param [in] elementCount : 元素个数
         * \param [in] gpuAccess : GPUAccessFlags 组合
         * \param [in] hasCounter : 是否附加隐藏计数器
         * \param [in] isAppendConsume : 是否为 Append/Consume 缓冲
         * \param [out] outSRV : 输出的 SRV，未请求时置 nullptr
         * \param [out] outUAV : 输出的 UAV，未请求时置 nullptr
         * \return 创建失败时返回 T3D_ERR_D3D11_CREATE_SHADER_RESOURCE_VIEW 或 T3D_ERR_D3D11_CREATE_UNORDERED_ACCESS_VIEW
         */
        TResult buildBufferViews(ID3D11Buffer *d3dBuffer, StructuredBufferKind kind, PixelFormat format, uint32_t elementSize, uint32_t elementCount, uint32_t gpuAccess, bool hasCounter, bool isAppendConsume, ID3D11ShaderResourceView **outSRV, ID3D11UnorderedAccessView **outUAV);

        /**
         * \brief 为纹理创建 mip 0 的 UAV
         * \param [in] resource : 纹理资源
         * \param [in] texType : 纹理维度
         * \param [in] format : DXGI 格式，不能是 typeless / sRGB
         * \param [in] arraySize : 数组层数
         * \param [in] sampleCount : MSAA 采样数，大于 1 时打警告并跳过
         * \param [out] outUAV : 输出的 UAV
         * \return 创建失败时返回 T3D_ERR_D3D11_CREATE_UNORDERED_ACCESS_VIEW
         */
        TResult buildTextureUAView(ID3D11Resource *resource, TEXTURE_TYPE texType, DXGI_FORMAT format, uint32_t arraySize, uint32_t sampleCount, ID3D11UnorderedAccessView **outUAV);

        /**
         * \brief 校验 indirect 参数缓冲的权限位、对齐与范围
         * \param [in] argsBuffer : 参数缓冲
         * \param [in] argsOffset : 字节偏移
         * \param [in] argsSize : 本次调用需要读取的参数字节数
         * \return 校验失败时返回对应错误码
         * \note 只做校验不取原生指针，底层缓冲要在 RHI 命令执行时才取，避免跨命令持有裸 COM 指针
         */
        TResult validateIndirectArgs(RenderBuffer *argsBuffer, size_t argsOffset, size_t argsSize);

        /**
         * \brief 按描述快照为 d3dBuffer 创建纹理与视图，createRenderTexture 与 resizeRenderTexture 共用
         * \param [in] rtDesc : 渲染纹理描述快照（按值传入，避免跨线程读写 RenderTexture::mDesc 竞争）
         * \param [in] usage : 缓冲用途
         * \param [in] cpuAccessMode : CPU 访问许可
         * \param [in] gpuAccess : GPU 访问标志
         * \param [in] d3dBuffer : 待填充的 RHI 对象，调用前其 COM 成员必须为 nullptr
         * \return 调用成功返回 T3D_OK；失败时清理半成品并返回错误码
         */
        TResult buildRenderTextureResources(const PixelBuffer2DDesc &rtDesc, Usage usage, uint32_t cpuAccessMode,
            uint32_t gpuAccess, D3D11PixelBuffer2D *d3dBuffer);

        /**
         * \brief 释放 d3dBuffer 上的全部 COM 对象，并先解绑管线上可能残留的引用
         * \param [in] d3dBuffer : 待清空的 RHI 对象
         */
        void releaseRenderTextureResources(D3D11PixelBuffer2D *d3dBuffer);

        using SetSamplerState = void (ID3D11DeviceContext::*)(UINT, UINT, ID3D11SamplerState * const *);
        
        TResult setSamplers(SetSamplerState setSamplerState, uint32_t startSlot, const Samplers &samplers);

        using SetShaderResources = void (ID3D11DeviceContext::*)(UINT, UINT, ID3D11ShaderResourceView * const *);
        
        enum class SRVStage : uint8_t
        {
            kVS = 0,
            kHS,
            kDS,
            kGS,
            kPS,
            kCS,
            kCount
        };

        struct BoundMSAASRV
        {
            SRVStage                    stage {SRVStage::kPS};
            uint32_t                    slot {0};
            D3D11PixelBuffer2DPtr       buffer {nullptr};
            ID3D11ShaderResourceView   *srv {nullptr};
            bool                        temporarilyUnbound {false};
        };

        TResult setPixelBuffers(SRVStage stage, SetShaderResources setShaderResources, uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources, const char *func);

        TResult setStructuredBuffers(SRVStage stage, SetShaderResources setShaderResources, uint32_t startSlot, const ShaderResourceBuffers &buffers);

        /// 标记指定 MSAA 颜色渲染纹理的 Resolve 副本已过期（仅 RHI 线程）
        void markResolveDirty(D3D11PixelBuffer2D *buffer);
        /// 标记当前绑定在 OM 上的全部 MSAA 颜色附件 Resolve 副本已过期（仅 RHI 线程）
        void markBoundColorBuffersResolveDirty();
        /// 判断指定颜色渲染纹理是否正绑定在当前 OM 可写 RTV 上（仅 RHI 线程）
        bool isBoundAsActiveColorTarget(const D3D11PixelBuffer2D *buffer) const;
        /// 若 MSAA 颜色渲染纹理的 Resolve 副本过期，挂起条件渲染谓词并按需 Resolve 一次（仅 RHI 线程）
        void ensureResolveUpToDate(D3D11PixelBuffer2D *buffer);
        /// 更新某阶段指定槽位区间内的 MSAA SRV 跟踪表（仅 RHI 线程）
        void trackBoundMSAASRVs(SRVStage stage, uint32_t startSlot, uint32_t count,
            const PixelBuffers *buffers, ID3D11ShaderResourceView * const *srvs);
        /// 从 OM / MSAA SRV 跟踪表中移除即将释放或重建的渲染纹理（仅 RHI 线程）
        void untrackMSAABuffer(const D3D11PixelBuffer2D *buffer);
        /// 在 Draw / Dispatch 消费前按需同步已绑定 MSAA 颜色纹理，并拦截活跃 RTV/SRV 自采样 Hazard（仅 RHI 线程）
        void resolveBoundMSAASRVs(bool isCompute, const char *caller);

        using SetConstantBuffers = void (ID3D11DeviceContext::*)(UINT, UINT, ID3D11Buffer * const *);
        using SetConstantBuffers1 = void (ID3D11DeviceContext1::*)(UINT, UINT, ID3D11Buffer * const *, const UINT *, const UINT *);
        
        TResult setConstantBuffers(SetConstantBuffers setConstantBuffers, SetConstantBuffers1 setConstantBuffers1,
            uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges, const char *func);

        TResult setConstantBuffer(SetConstantBuffers setConstantBuffers, SetConstantBuffers1 setConstantBuffers1,
            uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range, const char *func);

        TResult createRenderWindow(D3D11RenderWindow *pD3DRenderWindow, uint32_t w, uint32_t h, uint32_t MSAACount, uint32_t MSAAQuality);

        /**
         * \brief 窗口 + 可选外挂深度的渲染目标
         * \param [in] depthSub : 外挂深度附件的子资源
         * \param [in] depthReadOnly : 外挂深度附件的只读位
         */
        TResult setRenderTarget(RenderWindow *renderWindow, RenderTexture *depthStencil, const TextureSubresource &depthSub,
            uint32_t depthReadOnly);

        /**
         * \brief 纹理型渲染目标，各附件用对应的子资源
         * \param [in] colorSubs : 与 renderTextures 一一对应的子资源
         * \param [in] depthSub : 深度附件的子资源
         * \param [in] depthReadOnly : 深度附件的只读位
         */
        TResult setRenderTarget(const RenderTexturePtr *renderTextures, uint32_t numOfTextures, RenderTexture *depthStencil,
            const TextureSubresource *colorSubs, const TextureSubresource &depthSub, uint32_t depthReadOnly);

        void backupRenderState();

        /**
         * \brief 释放 mBackupState 里由 Get* 持有的 COM 引用
         * \remarks 只 Release，不把这些状态设回管线。同一帧第二次备份之前必须先调用，
         *          否则新的 Get* 会盖掉旧指针，上一份 AddRef 就漏了。
         */
        void releaseBackupState();

        /**
         * \brief 绑定颜色输出与深度模板，并把 mBoundPSUAVs 一起重新提交
         * \param [in] numRTVs : rtvs 的元素数，末尾的空 RTV 会被裁掉
         * \param [in] rtvs : 颜色输出视图数组，numRTVs 为 0 时可为 nullptr
         * \param [in] dsv : 深度模板视图，可为 nullptr
         * \remarks 只在 RHI 线程调用。槽号小于颜色输出数的 PS UAV 会被解绑并打错误日志。
         *          D3D11 的 OMSetRenderTargets 不动大于等于 NumViews 的 UAV 槽，所以开了 PS UAV 的设备上一律走
         *          OMSetRenderTargetsAndUnorderedAccessViews 提交完整的 UAV 表，避免残留旧绑定
         */
        void bindOutputMerger(UINT numRTVs, ID3D11RenderTargetView * const *rtvs, ID3D11DepthStencilView *dsv);

        /**
         * \brief 保持颜色输出不变，按 mBoundPSUAVs 重新提交 PS UAV
         * \param [in] initialCounts : 按槽号索引的初始计数表，长度为 D3D11_1_UAV_SLOT_COUNT；nullptr 表示全部保留
         * \remarks 只在 RHI 线程调用。槽号小于 mBoundRTVCount 的 PS UAV 会被解绑并打错误日志
         */
        void submitPSUnorderedAccessViews(const UINT *initialCounts);

        /**
         * \brief 解绑并释放与 numRTVs 个颜色输出冲突的 PS UAV，重新计算 mBoundPSUAVCount
         * \param [in] numRTVs : 颜色输出数
         */
        void dropConflictingPSUAVs(UINT numRTVs);

        /**
         * \brief 释放 mBoundPSUAVs 持有的引用并清空跟踪表，不调用 D3D11 API
         */
        void clearPSUAVs();

        /**
         * \brief 一次 GPU 读回请求的全部状态
         * \remarks 主线程在 map 里填校验结果并插进 mPendingReadbacks，
         *          RHI 线程在 Copy 命令里填 staging 与实际尺寸，
         *          主线程在 unmap 里（drain 之后）读走。
         *          记录存活在 std::map 的节点里，节点地址稳定，
         *          RHI 线程持有的裸指针不会因为后续 insert 失效。
         */
        struct ReadbackRequest
        {
            /// 对应的票据
            ReadbackHandle      Handle {};
            /// 自持有源资源，保证 Copy 执行时源还活着
            RenderBufferPtr     Src {nullptr};
            /// true 走纹理路径，false 走线性缓冲路径
            bool                IsTexture {false};
            /// 线性缓冲的起始字节偏移
            size_t              BufferOffset {0};
            /// 线性缓冲请求读取的字节数，0 表示到末尾
            size_t              BufferSize {0};
            /// 纹理子区域
            ReadbackRegion      Region {};
            /// 从池里租来的 staging，归还由 unmap 负责，请求本身不 Release
            ID3D11Resource     *Staging {nullptr};
            /// 源子资源下标
            uint32_t            Subresource {0};
            /// 每像素字节数，压缩格式为每块字节数，线性缓冲恒为 1。RGB24 读回时这是 GPU 侧 4 字节
            uint32_t            BytesPerPixel {0};
            /// 引擎侧像素格式。RGB24 在 unmap 时把 4 字节 GPU 数据收成 3 字节
            PixelFormat         EngineFormat {PixelFormat::E_PF_UNKNOWN};
            /// 紧凑行距：每行像素数（压缩格式为每行块数）* BytesPerPixel
            uint32_t            TightRowPitch {0};
            /// 紧凑层距 = TightRowPitch * CopyRows
            uint32_t            TightSlicePitch {0};
            /// 实际拷贝的宽 / 高 / 深（纹素）
            uint32_t            CopyWidth {0};
            uint32_t            CopyHeight {1};
            uint32_t            CopyDepth {1};
            /// 每层的行数，压缩格式按块行计，其它格式等于 CopyHeight
            uint32_t            CopyRows {1};
            /// dst 需要的总字节数
            size_t              TotalBytes {0};
            /// Copy 命令是否已在 RHI 线程执行完
            bool                CopyRecorded {false};
            /// Copy 命令的执行结果
            TResult             CopyResult {T3D_OK};
        };

        /**
         * \brief 读回中转资源池中的一块资源
         * \remarks RHI 线程在 map 的拷贝命令里租借（Resolve 中转也在那里归还）；读回结果由主线程在
         *          finishReadback 的 syncRHIThread 之后归还，此时 RHI 线程空闲。闲置条目由
         *          trimStagingPool 在 RHI 线程上按超时与总量淘汰，析构时在主线程 drain 之后统一 Release
         */
        struct StagingEntry
        {
            /// 中转资源的用途
            enum class Kind : uint32_t
            {
                kBuffer = 0,        ///< STAGING 线性缓冲
                kStagingTexture,    ///< STAGING 纹理，Map 的就是它
                kResolveTexture,    ///< DEFAULT 非 MSAA 纹理，只做 Resolve 中转
            };

            /// 底层资源
            ID3D11Resource     *Resource {nullptr};
            /// 用途
            Kind                Usage {Kind::kBuffer};
            /// 纹理维度（1 / 2 / 3），缓冲为 0。CopySubresourceRegion 要求两端同类型
            uint32_t            Dimension {0};
            /// 纹理格式，缓冲为 DXGI_FORMAT_UNKNOWN
            DXGI_FORMAT         Format {DXGI_FORMAT_UNKNOWN};
            /// 纹理尺寸
            uint32_t            Width {0};
            uint32_t            Height {0};
            uint32_t            Depth {0};
            /// 缓冲字节数
            uint32_t            ByteWidth {0};
            /// 占用的字节数（纹理按宽 × 高 × 深 × 每像素字节数估算），用于闲置总量上限
            size_t              Bytes {0};
            /// 是否已被某个未完成的请求占用
            bool                InUse {false};
            /// false 表示超过入池上限的一次性资源，归还时直接 Release
            bool                Pooled {true};
            /// 最近一次归还的时间（steady clock 毫秒）
            uint64_t            LastReleaseMs {0};
        };

        /**
         * \brief 从池里租一块能装下 byteWidth 的 staging 缓冲，没有就新建
         * \param [in] byteWidth : 需要的字节数
         * \return 租到的资源；创建失败返回 nullptr
         * \note 只能在 RHI 线程调用。取能装下的最小一块，容量超过需要的 kStagingMaxReuseRatio 倍时不复用；
         *       新建时容量向上取到 2 的幂。超过 kStagingMaxPooledBytes 的请求按实际大小建一次性缓冲，不进池
         */
        ID3D11Resource *acquireStagingBuffer(uint32_t byteWidth);

        /**
         * \brief 从池里租一块尺寸格式都匹配的 staging 纹理，没有就新建
         * \param [in] dimension : 纹理维度，1 / 2 / 3；Cubemap 的单面按 2 处理
         * \param [in] format : DXGI 格式
         * \param [in] width : 宽
         * \param [in] height : 高，1D 传 1
         * \param [in] depth : 深，非 3D 传 1
         * \return 租到的资源；创建失败返回 nullptr
         * \note 只能在 RHI 线程调用。尺寸必须精确匹配：CopySubresourceRegion 的
         *       目标子资源尺寸要能装下源区域，池里按整层大小建，直接要求相等最省心
         */
        ID3D11Resource *acquireStagingTexture(uint32_t dimension, DXGI_FORMAT format, uint32_t width, uint32_t height, uint32_t depth);

        /**
         * \brief 为 MSAA 源租一张同尺寸的非 MSAA DEFAULT 纹理做 Resolve 中转
         * \param [in] format : DXGI 格式
         * \param [in] width : 宽
         * \param [in] height : 高
         * \return 租到的资源；创建失败返回 nullptr
         * \note ResolveSubresource 的目标不能是 STAGING，所以要多一跳
         */
        ID3D11Resource *acquireResolveTexture(DXGI_FORMAT format, uint32_t width, uint32_t height);

        /**
         * \brief 归还 staging：入池的标记为闲置，一次性的直接 Release
         * \param [in] resource : acquireStaging* 租出去的资源，nullptr 时不做任何事
         */
        void releaseStaging(ID3D11Resource *resource);

        /**
         * \brief 淘汰闲置的 staging：闲置超过 kStagingIdleTimeoutMs 的 Release，闲置总量超过
         *        kStagingMaxIdleBytes 时从最久没用的开始 Release
         * \note 只能在 RHI 线程调用，每次 Present 时执行
         */
        void trimStagingPool();

        /**
         * \brief 把新建的 staging 记进池子并打 debug 日志
         * \param [in] entry : 已填好资源与描述的条目，InUse 由本函数置为 true
         * \param [in] requestBytes : 本次请求需要的字节数，只用于日志
         */
        void addStagingEntry(StagingEntry &entry, size_t requestBytes);

        /**
         * \brief Release 池里所有 staging 资源
         * \note 只能在 RHI 线程空闲之后调用，否则会拆掉正在被 Copy 的目标
         */
        void destroyStagingPool();

        /**
         * \brief unmap 的公共实现：等 GPU 完成并把 staging 数据填进 dst
         * \param [in] handle : 读回票据
         * \param [out] dst : 由本函数分配的紧凑数据
         * \return 调用成功返回 T3D_OK
         */
        TResult finishReadback(ReadbackHandle handle, Buffer &dst);

        /**
         * \brief 校验读回源并分配票据，两条 map 重载的公共前半段
         * \param [in] src : 源资源
         * \param [in] isTexture : true 走纹理路径
         * \param [out] outRequest : 新建的请求记录，失败时不写
         * \return 校验通过返回有效票据，否则返回 ReadbackHandle::invalid()
         */
        ReadbackHandle allocReadbackRequest(RenderBuffer *src, bool isTexture, ReadbackRequest *&outRequest);

        /**
         * \brief 给 RHI 资源的底层对象及其视图命名
         * \note 只能在 RHI 线程调用
         */
        void applyDebugName(RHIResource *resource, const String &name);

        /**
         * \brief 非阻塞地取回已完成的查询结果并发布
         * \note 只能在 RHI 线程调用
         */
        void pollQueries();

        /**
         * \brief 把 debug layer 队列里 warning 及以上的消息写进引擎日志并清空队列，只在 Debug 构建生效
         * \note 只能在 RHI 线程调用
         */
        void flushDebugMessages();

        /// 释放全部未完成的查询记录与 Disjoint 查询，析构时调用
        void destroyQueries();

    protected:
        /**
         * \brief 一帧的 Disjoint 查询，本帧所有时间戳共享
         */
        struct DisjointRecord
        {
            ~DisjointRecord() { D3D_SAFE_RELEASE(Query); }

            ID3D11Query *Query {nullptr};
            /// 已调用 End，可以 GetData
            bool        Ended {false};
            /// GetData 已返回
            bool        Resolved {false};
            /// 本帧时钟是否不连续
            bool        Disjoint {false};
            /// 时间戳频率（Hz）
            uint64_t    Frequency {0};
        };

        using DisjointRecordPtr = std::shared_ptr<DisjointRecord>;

        /**
         * \brief 一次已 End、尚未取回结果的查询
         */
        struct PendingQuery
        {
            D3D11QueryPtr       Query {nullptr};
            uint32_t            Serial {0};
            /// 仅时间戳查询有值
            DisjointRecordPtr   Disjoint {nullptr};
        };

    protected:
        /**
         * \brief 用于 blit 的 quad 顶点结构
         */
        struct BlitVertex
        {
            Vector3 position;
            Vector2 uv;
        };

        struct BackUpDX11State
        {
            ID3D11RenderTargetView      *RenderTargetViews[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] {nullptr};
            ID3D11DepthStencilView      *DepthStencilView {nullptr};

            UINT                        ScissorRectsCount {0}, ViewportsCount {0};
            D3D11_RECT                  ScissorRects[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];
            D3D11_VIEWPORT              Viewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];

            ID3D11RasterizerState       *RasterizerState {nullptr};
            ID3D11BlendState            *BlendState {nullptr};
            FLOAT                       BlendFactor[4] {0.0f};
            UINT                        SampleMask {0};
            UINT                        StencilRef {0};
            ID3D11DepthStencilState     *DepthStencilState {nullptr};
            
            ID3D11ShaderResourceView    *VSShaderResources[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT] {nullptr};
            ID3D11ShaderResourceView    *PSShaderResources[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT] {nullptr};
            ID3D11ShaderResourceView    *GSShaderResources[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT] {nullptr};
            ID3D11ShaderResourceView    *HSShaderResources[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT] {nullptr};
            ID3D11ShaderResourceView    *DSShaderResources[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT] {nullptr};
            ID3D11ShaderResourceView    *CSShaderResources[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT] {nullptr};

            ID3D11UnorderedAccessView   *CSUnorderedAccessViews[D3D11_1_UAV_SLOT_COUNT] {nullptr};

            ID3D11SamplerState          *VSSamplers[D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT] {nullptr};
            ID3D11SamplerState          *PSSamplers[D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT] {nullptr};
            ID3D11SamplerState          *GSSamplers[D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT] {nullptr};
            ID3D11SamplerState          *HSSamplers[D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT] {nullptr};
            ID3D11SamplerState          *DSSamplers[D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT] {nullptr};
            ID3D11SamplerState          *CSSamplers[D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT] {nullptr};
            
            ID3D11PixelShader           *PS {nullptr};
            ID3D11VertexShader          *VS {nullptr};
            ID3D11GeometryShader        *GS {nullptr};
            ID3D11DomainShader          *DS {nullptr};
            ID3D11HullShader            *HS {nullptr};
            ID3D11ComputeShader         *CS {nullptr};
            
            UINT                        PSInstancesCount {0}, VSInstancesCount {0}, GSInstancesCount {0}, HSInstancesCount {0}, DSInstancesCount {0}, CSInstancesCount {0};
            
            ID3D11ClassInstance         *PSInstances[256] {nullptr};
            ID3D11ClassInstance         *VSInstances[256] {nullptr};
            ID3D11ClassInstance         *GSInstances[256] {nullptr};
            ID3D11ClassInstance         *HSInstances[256] {nullptr};
            ID3D11ClassInstance         *DSInstances[256] {nullptr};
            ID3D11ClassInstance         *CSInstances[256] {nullptr};   // 256 is max according to PSSetShader documentation
            
            D3D11_PRIMITIVE_TOPOLOGY    PrimitiveTopology {D3D_PRIMITIVE_TOPOLOGY_UNDEFINED};
            ID3D11Buffer                *IndexBuffer {nullptr};
            ID3D11Buffer                *VertexBuffers[D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT] {nullptr};
            UINT                        VertexBufferStrides[D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT] {0};
            UINT                        VertexBufferOffsets[D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT] {0};

            ID3D11Buffer                *VSConstantBuffers[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {nullptr};
            ID3D11Buffer                *PSConstantBuffers[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {nullptr};
            ID3D11Buffer                *GSConstantBuffers[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {nullptr};
            ID3D11Buffer                *HSConstantBuffers[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {nullptr};
            ID3D11Buffer                *DSConstantBuffers[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {nullptr};
            ID3D11Buffer                *CSConstantBuffers[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {nullptr};
            UINT                        VSConstantBufferFirstConstants[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {0};
            UINT                        VSConstantBufferNumConstants[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {0};
            UINT                        PSConstantBufferFirstConstants[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {0};
            UINT                        PSConstantBufferNumConstants[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {0};
            UINT                        GSConstantBufferFirstConstants[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {0};
            UINT                        GSConstantBufferNumConstants[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {0};
            UINT                        HSConstantBufferFirstConstants[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {0};
            UINT                        HSConstantBufferNumConstants[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {0};
            UINT                        DSConstantBufferFirstConstants[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {0};
            UINT                        DSConstantBufferNumConstants[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {0};
            UINT                        CSConstantBufferFirstConstants[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {0};
            UINT                        CSConstantBufferNumConstants[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] {0};
            
            UINT                        IndexBufferOffset {0};
            DXGI_FORMAT                 IndexBufferFormat {DXGI_FORMAT_UNKNOWN};
            ID3D11InputLayout           *InputLayout {nullptr};
        };
        
        /// The instance
        HINSTANCE           mInstance {nullptr};
        /// D3D11 设备对象
        ID3D11Device        *mD3DDevice {nullptr};
        /// 用于调试的设备对象
#if defined (T3D_DEBUG)
        ID3D11Debug         *mDebugDevice {nullptr};
        /// debug layer 的消息队列，每帧把 warning 及以上转到引擎日志；拿不到时为 nullptr
        ID3D11InfoQueue     *mInfoQueue {nullptr};
        /// 已转到日志的消息数，超过上限后不再转，避免每帧重复的消息刷屏
        uint32_t            mInfoQueueLogged {0};
#endif
        /// D3D11 上下文对象
        ID3D11DeviceContext *mD3DDeviceContext {nullptr};
        /// D3D11.1 上下文对象，Win8+ 可用，用于 *SSetConstantBuffers1 按偏移绑定常量缓冲
        ID3D11DeviceContext1 *mD3DDeviceContext1 {nullptr};
        /// D3D 特性级别
        D3D_FEATURE_LEVEL   mFeatureLevel {D3D_FEATURE_LEVEL_11_0};

        /// 用于 blit 的 vertex buffer
        ID3D11Buffer        *mBlitVB {nullptr};
        /// 用于 blit 的子资源参数常量缓冲（face/slice、cubeIndex、srcMip）
        ID3D11Buffer        *mBlitSubresourceCB {nullptr};
        /// 用于 blit 的 input layout
        ID3D11InputLayout   *mBlitLayout {nullptr};
        /// 用于 blit 的 vertex shader
        ID3D11VertexShader  *mBlitVS {nullptr};
        /// 用于 blit 的 2D pixel shader（支持按 mip 采样）
        ID3D11PixelShader   *mBlitPS {nullptr};
        /// 用于 blit 的 2DArray pixel shader
        ID3D11PixelShader   *mBlit2DArrayPS {nullptr};
        /// 用于 blit 的 Cubemap pixel shader
        ID3D11PixelShader   *mBlitCubePS {nullptr};
        /// 用于 blit 的 CubemapArray pixel shader（FL 10.1+）
        ID3D11PixelShader   *mBlitCubeArrayPS {nullptr};
        /// 用于 blit 的 sampler state（CLAMP + LINEAR）
        ID3D11SamplerState      *mBlitSamplerState {nullptr};
        /// 用于 blit 的不透明覆盖 blend state（BlendEnable = FALSE）
        ID3D11BlendState        *mBlitBState {nullptr};
        /// 用于 blit 的 depth stencil state
        ID3D11DepthStencilState *mBlitDSState {nullptr};
        /// 用于 blit 的 rasterizer state
        ID3D11RasterizerState   *mBlitRState {nullptr};

        /// 当前渲染目标，调用 SetRenderTarget 设置进来
        RenderTargetPtr     mCurrentRenderTarget {nullptr};
        /// 主线程缓存：最近一次经 setBlendState 成功绑定的混合状态是否使用双源因子
        bool                mCurrentBlendUsesDualSource {false};

        BackUpDX11State     mBackupState {};

        /// setBlendConstant 设置的混合常量，只在 RHI 线程读写，每次 OMSetBlendState 都带上它
        FLOAT               mBlendConstant[4] {0.0f, 0.0f, 0.0f, 0.0f};

        /// 当前绑定到 CS 的 UAV 槽位，uavBarrier 的全量路径靠它做「解绑再绑回」
        ID3D11UnorderedAccessView   *mBoundCSUAVs[D3D11_1_UAV_SLOT_COUNT] {nullptr};
        /// mBoundCSUAVs 中最高有效槽位 + 1，避免每次屏障都扫满 64 个槽
        uint32_t                     mBoundCSUAVCount {0};

        /// 当前绑定到 PS 的 UAV，按 u# 槽号索引，每个非空元素持有一次 AddRef。
        /// 只在 RHI 线程读写，bindOutputMerger 每次绑定颜色输出时把它一起提交
        ID3D11UnorderedAccessView   *mBoundPSUAVs[D3D11_1_UAV_SLOT_COUNT] {nullptr};
        /// mBoundPSUAVs 中最高有效槽位 + 1
        uint32_t                     mBoundPSUAVCount {0};
        /// 最近一次经 bindOutputMerger 绑定的颜色输出数（已裁掉末尾空 RTV），PS UAV 的起始槽号不能小于它
        uint32_t                     mBoundRTVCount {0};
        /// RHI 线程：当前绑定在 OM RTV 槽位的颜色渲染纹理（用于 MSAA Resolve 置脏与活跃 RTV/SRV Hazard 检测）
        D3D11PixelBuffer2DPtr        mBoundColorBuffers[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT];
        uint32_t                     mBoundColorBufferCount {0};
        /// RHI 线程：当前各着色器阶段已绑定的可 Resolve MSAA 颜色渲染纹理槽位（平时为空）
        TArray<BoundMSAASRV>         mBoundMSAASRVs;

        /// 主线程：当前是否处于 beginRender() / endRender() 渲染帧内
        bool                            mInRender {false};
        /// 未完成的读回请求，键是票据的 index。用 map 是为了节点地址稳定
        TMap<uint32_t, ReadbackRequest> mPendingReadbacks;
        /// staging 池，按尺寸线性查找即可，读回不是热路径
        TArray<StagingEntry>            mStagingPool;
        /// 下一个票据的 index
        uint32_t                        mNextReadbackIndex {0};
        /// 票据世代号，index 复用时靠它区分新旧
        uint32_t                        mReadbackGeneration {1};

        /// 调试分组接口，系统不支持时为 nullptr
        ID3DUserDefinedAnnotation      *mAnnotation {nullptr};

        /// RHI 线程：每个查询只保留最近一次发起，重新发起会顶掉旧记录
        TMap<D3D11Query*, PendingQuery> mPendingQueries;
        /// RHI 线程：本帧的 Disjoint 查询，第一次打时间戳时创建
        DisjointRecordPtr               mFrameDisjoint {nullptr};
        /// RHI 线程：当前生效的条件渲染谓词
        D3D11QueryPtr                   mCurrentPredicate {nullptr};
        /// 主线程：当前帧内已 begin 尚未 end 的遮挡查询（kOcclusion / kBinaryOcclusion 共享，禁止嵌套）
        D3D11QueryPtr                   mActiveOcclusionQuery {nullptr};
        /// 主线程：当前帧内已 begin 尚未 end 的管线统计查询（禁止嵌套）
        D3D11QueryPtr                   mActivePipelineStatsQuery {nullptr};
    };
}


#endif  /*__T3D_D3D11_CONTEXT_H__*/
