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

#ifndef __T3D_METAL_CONSOLE_CONTEXT_H__
#define __T3D_METAL_CONSOLE_CONTEXT_H__


#include "T3DMetalConsolePrerequisites.h"
#include "T3DMetalContextBase.h"


namespace Tiny3D
{
    /**
     * \brief 无头离线 Metal RHIContext
     * \remarks 仅做 MSL 源码、语言、阶段、入口校验与纯 C++ 绑定反射；
     *          不伪造 GPU 字节码或设备能力；所有 GPU 绘制/资源操作显式返回不支持。
     */
    class MetalConsoleContext : public MetalContextBase
    {
    public:
        static MetalConsoleContextPtr create();

        ~MetalConsoleContext() override = default;

        TResult init();

        //----------------------------------------------------------------------
        // 离线着色器校验（反射与投影复用 MetalContextBase）
        //----------------------------------------------------------------------
        TResult compileShader(ShaderVariant *shader) override;

        TResult reset() override;

        //----------------------------------------------------------------------
        // 其余 GPU 资源创建、状态设置、绘制与回读均显式返回不支持
        //----------------------------------------------------------------------
        RHIRenderTargetPtr createRenderWindow(RenderWindow *renderWindow) override;
        RHIPixelBuffer2DPtr createRenderTexture(PixelBuffer2D *buffer) override;

        TResult setRenderTarget(RenderTarget *renderTarget) override;
        TResult resetRenderTarget() override;
        TResult setViewport(const Viewport &viewport) override;
        TResult setScissorRect(int32_t x, int32_t y, uint32_t width, uint32_t height) override;

        TResult clearColor(const ColorRGBA &color) override;
        TResult clearColor(uint32_t attachmentIndex, const ColorRGBA &color) override;
        TResult clearColor(const ColorArray &colors) override;
        TResult clearDepth(Real depth) override;
        TResult clearDepthStencil(Real depth, uint32_t stencil) override;
        TResult clearStencil(uint32_t stencil) override;

        RHIBlendStatePtr createBlendState(BlendState *state) override;
        RHIDepthStencilStatePtr createDepthStencilState(DepthStencilState *state) override;
        RHIRasterizerStatePtr createRasterizerState(RasterizerState *state) override;
        RHISamplerStatePtr createSamplerState(SamplerState *state) override;

        TResult setBlendState(BlendState *state) override;
        TResult setBlendConstant(const ColorRGBA &color) override;
        TResult setDepthStencilState(DepthStencilState *state) override;
        TResult setRasterizerState(RasterizerState *state) override;

        RHIVertexDeclarationPtr createVertexDeclaration(VertexDeclaration *decl) override;
        TResult setVertexDeclaration(VertexDeclaration *decl) override;

        RHIVertexBufferPtr createVertexBuffer(VertexBuffer *buffer) override;
        TResult setVertexBuffers(uint32_t startSlot, const VertexBuffers &buffers,
            const VertexStrides &strides, const VertexOffsets &offsets) override;

        RHIIndexBufferPtr createIndexBuffer(IndexBuffer *buffer) override;
        TResult setIndexBuffer(IndexBuffer *buffer) override;

        RHIConstantBufferPtr createConstantBuffer(ConstantBuffer *buffer) override;

        RHIPixelBuffer1DPtr createPixelBuffer1D(PixelBuffer1D *buffer) override;
        RHIPixelBuffer2DPtr createPixelBuffer2D(PixelBuffer2D *buffer) override;
        RHIPixelBuffer3DPtr createPixelBuffer3D(PixelBuffer3D *buffer) override;
        RHIPixelBufferCubemapPtr createPixelBufferCubemap(PixelBufferCubemap *buffer) override;

        RHIShaderPtr createVertexShader(ShaderVariant *shader) override;
        TResult setVertexShader(ShaderVariant *shader) override;
        TResult setVSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;
        TResult setVSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers,
            const TextureSubresources &subresources = TextureSubresources()) override;
        TResult setVSSamplers(uint32_t startSlot, const Samplers &samplers) override;

        RHIShaderPtr createPixelShader(ShaderVariant *shader) override;
        TResult setPixelShader(ShaderVariant *shader) override;
        TResult setPSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;
        TResult setPSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers,
            const TextureSubresources &subresources = TextureSubresources()) override;
        TResult setPSSamplers(uint32_t startSlot, const Samplers &samplers) override;

        RHIShaderPtr createHullShader(ShaderVariant *shader) override;
        TResult setHullShader(ShaderVariant *shader) override;
        TResult setHSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;
        TResult setHSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers,
            const TextureSubresources &subresources = TextureSubresources()) override;
        TResult setHSSamplers(uint32_t startSlot, const Samplers &samplers) override;

        RHIShaderPtr createDomainShader(ShaderVariant *shader) override;
        TResult setDomainShader(ShaderVariant *shader) override;
        TResult setDSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;
        TResult setDSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers,
            const TextureSubresources &subresources = TextureSubresources()) override;
        TResult setDSSamplers(uint32_t startSlot, const Samplers &samplers) override;

        RHIShaderPtr createGeometryShader(ShaderVariant *shader) override;
        TResult setGeometryShader(ShaderVariant *shader) override;
        TResult setGSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;
        TResult setGSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers,
            const TextureSubresources &subresources = TextureSubresources()) override;
        TResult setGSSamplers(uint32_t startSlot, const Samplers &samplers) override;

        RHIShaderPtr createComputeShader(ShaderVariant *shader) override;
        TResult setComputeShader(ShaderVariant *shader) override;
        TResult setCSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers,
            const ConstantBufferRanges &ranges = ConstantBufferRanges()) override;
        TResult setCSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers,
            const TextureSubresources &subresources = TextureSubresources()) override;
        TResult setCSSamplers(uint32_t startSlot, const Samplers &samplers) override;

        RHIStructuredBufferPtr createStructuredBuffer(StructuredBuffer *buffer) override;
        TResult setVSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers) override;
        TResult setPSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers) override;
        TResult setCSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers) override;
        TResult setCSUnorderedAccessBuffers(uint32_t startSlot, const UnorderedAccessBuffers &buffers,
            const UAVInitialCounts &initialCounts = UAVInitialCounts(),
            const TextureSubresources &subresources = TextureSubresources()) override;
        TResult dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) override;
        TResult dispatchIndirect(RenderBuffer *argsBuffer, size_t argsOffset = 0) override;
        TResult uavBarrier(const UnorderedAccessBuffers &buffers) override;
        TResult copyStructureCount(RenderBuffer *dstBuffer, size_t dstOffset, RenderBuffer *srcBuffer) override;

        TResult setPrimitiveType(PrimitiveType primitive) override;
        TResult render(uint32_t indexCount, uint32_t startIndex, uint32_t baseVertex) override;
        TResult render(uint32_t vertexCount, uint32_t startVertex) override;
        TResult renderIndexedInstanced(uint32_t indexCount, uint32_t instanceCount,
            uint32_t startIndex, int32_t baseVertex, uint32_t startInstance) override;
        TResult renderInstanced(uint32_t vertexCount, uint32_t instanceCount,
            uint32_t startVertex, uint32_t startInstance) override;
        TResult renderIndexedIndirect(RenderBuffer *argsBuffer, size_t argsOffset = 0) override;
        TResult renderIndirect(RenderBuffer *argsBuffer, size_t argsOffset = 0) override;

        TResult blit(RenderTarget *src, RenderTarget *dst,
            const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO,
            const Vector3 dstOffset = Vector3::ZERO,
            const TextureSubresource &srcSubresource = TextureSubresource(),
            const TextureSubresource &dstSubresource = TextureSubresource()) override;
        TResult blit(Texture *src, RenderTarget *dst,
            const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO,
            const Vector3 dstOffset = Vector3::ZERO,
            const TextureSubresource &srcSubresource = TextureSubresource(),
            const TextureSubresource &dstSubresource = TextureSubresource()) override;
        TResult blit(RenderTarget *src, Texture *dst,
            const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO,
            const Vector3 dstOffset = Vector3::ZERO,
            const TextureSubresource &srcSubresource = TextureSubresource(),
            const TextureSubresource &dstSubresource = TextureSubresource()) override;
        TResult blit(Texture *src, Texture *dst,
            const Vector3 &srcOffset = Vector3::ZERO, const Vector3 &size = Vector3::ZERO,
            const Vector3 dstOffset = Vector3::ZERO,
            const TextureSubresource &srcSubresource = TextureSubresource(),
            const TextureSubresource &dstSubresource = TextureSubresource()) override;

        TResult copyTexture(PixelBuffer *src, PixelBuffer *dst,
            const TextureSubresource &srcSubresource = TextureSubresource(),
            const TextureSubresource &dstSubresource = TextureSubresource(),
            const TextureBox &srcBox = TextureBox(),
            uint32_t dstX = 0, uint32_t dstY = 0, uint32_t dstZ = 0) override;
        TResult copyBuffer(RenderBuffer *src, RenderBuffer *dst,
            size_t srcOffset = 0, size_t size = 0, size_t dstOffset = 0) override;
        TResult generateMips(PixelBuffer *buffer) override;
        TResult writeBuffer(RenderBuffer *renderBuffer, const Buffer &buffer,
            bool discardWholeBuffer = false, size_t dstOffset = 0) override;
        TResult updateTexture(PixelBuffer *buffer, uint32_t mipLevel, uint32_t arraySlice,
            const TextureBox &box, const void *data, uint32_t rowPitch = 0, uint32_t depthPitch = 0) override;

        ReadbackHandle map(RenderBuffer *src, size_t offset, size_t size) override;
        ReadbackHandle map(RenderBuffer *src, const ReadbackRegion &region) override;
        TResult unmap(ReadbackHandle handle, Buffer &dst) override;

        TResult beginRender() override;
        TResult endRender() override;
        TResult beginPass() override;
        TResult endPass() override;

        TResult beginDebugGroup(const String &name) override;
        TResult endDebugGroup() override;
        TResult setDebugMarker(const String &name) override;
        TResult setDebugName(RenderResource *resource) override;

    protected:
        MetalConsoleContext() = default;
    };
}


#endif  /*__T3D_METAL_CONSOLE_CONTEXT_H__*/
