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


#include "T3DNullContext.h"
#include "T3DNullWindow.h"
#include "T3DNullRenderState.h"
#include "T3DNullRenderBuffer.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    NullContextPtr NullContext::create()
    {
        NullContextPtr renderer = T3D_NEW NullContext();
        // renderer->release();
        return renderer;
    }

    //--------------------------------------------------------------------------

    NullContext::NullContext()
    {
        
    }

    //--------------------------------------------------------------------------

    NullContext::~NullContext()
    {
        
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setViewProjectionTransform(const Matrix4 &viewMat, const Matrix4 &projMat, bool projDepthZeroToOne)
    {
        (void)viewMat;
        (void)projMat;
        (void)projDepthZeroToOne;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIRenderTargetPtr NullContext::createRenderWindow(RenderWindow *renderWindow)
    {
        return NullWindow::create();
    }

    //--------------------------------------------------------------------------
    
    RHIPixelBuffer2DPtr NullContext::createRenderTexture(PixelBuffer2D *buffer)
    {
        if (buffer == nullptr)
        {
            return nullptr;
        }
        return NullPixelBuffer2D::create();
    }
    
    //--------------------------------------------------------------------------

    TResult NullContext::setRenderTarget(RenderTarget *renderTarget)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::resetRenderTarget()
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    
    TResult NullContext::setViewport(const Viewport &viewport)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setScissorRect(int32_t x, int32_t y, uint32_t width, uint32_t height)
    {
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------
    
    TResult NullContext::clearColor(const ColorRGBA &color)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::clearColor(uint32_t attachmentIndex, const ColorRGBA &color)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::clearDepth(Real depth)
    {
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------
    
    TResult NullContext::clearDepthStencil(Real depth, uint32_t stencil)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::clearStencil(uint32_t stencil)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    
    RHIBlendStatePtr NullContext::createBlendState(BlendState *state)
    {
        return nullptr;
    }

    //--------------------------------------------------------------------------
    
    RHIDepthStencilStatePtr NullContext::createDepthStencilState(DepthStencilState *state)
    {
        return nullptr;
    }

    //--------------------------------------------------------------------------
    
    RHIRasterizerStatePtr NullContext::createRasterizerState(RasterizerState *state)
    {
        return nullptr;
    }

    //--------------------------------------------------------------------------
    
    RHISamplerStatePtr NullContext::createSamplerState(SamplerState *state)
    {
        return NullSamplerState::create();
    }

    //--------------------------------------------------------------------------
    
    TResult NullContext::setBlendState(BlendState *state)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    
    TResult NullContext::setDepthStencilState(DepthStencilState *state)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    
    TResult NullContext::setRasterizerState(RasterizerState *state)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIVertexDeclarationPtr NullContext::createVertexDeclaration(VertexDeclaration *decl)
    {
        return nullptr;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setVertexDeclaration(VertexDeclaration *decl)
    {
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------
    
    RHIVertexBufferPtr NullContext::createVertexBuffer(VertexBuffer *buffer)
    {
        return nullptr;
    }

    //--------------------------------------------------------------------------
    
    TResult NullContext::setVertexBuffers(uint32_t startSlot, const VertexBuffers &buffers, const VertexStrides &strides, const VertexOffsets &offsets)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    
    RHIIndexBufferPtr NullContext::createIndexBuffer(IndexBuffer *buffer)
    {
        return nullptr;
    }

    //--------------------------------------------------------------------------
    
    TResult NullContext::setIndexBuffer(IndexBuffer *buffer)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    
    RHIConstantBufferPtr NullContext::createConstantBuffer(ConstantBuffer *buffer)
    {
        return nullptr;
    }

    //--------------------------------------------------------------------------
    
    RHIPixelBuffer1DPtr NullContext::createPixelBuffer1D(PixelBuffer1D *buffer)
    {
        if (buffer == nullptr)
        {
            return nullptr;
        }
        return NullPixelBuffer1D::create();
    }

    //--------------------------------------------------------------------------
    
    RHIPixelBuffer2DPtr NullContext::createPixelBuffer2D(PixelBuffer2D *buffer)
    {
        if (buffer == nullptr)
        {
            return nullptr;
        }
        return NullPixelBuffer2D::create();
    }

    //--------------------------------------------------------------------------
    
    RHIPixelBuffer3DPtr NullContext::createPixelBuffer3D(PixelBuffer3D *buffer)
    {
        if (buffer == nullptr)
        {
            return nullptr;
        }
        return NullPixelBuffer3D::create();
    }

    //--------------------------------------------------------------------------

    RHIPixelBufferCubemapPtr NullContext::createPixelBufferCubemap(PixelBufferCubemap *buffer)
    {
        if (buffer == nullptr)
        {
            return nullptr;
        }
        return NullPixelBufferCubemap::create();
    }

    //--------------------------------------------------------------------------
    
    RHIShaderPtr NullContext::createVertexShader(ShaderVariant *shader)
    {
        return nullptr;
    }

    //--------------------------------------------------------------------------
    
    TResult NullContext::setVertexShader(ShaderVariant *shader)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setVSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setVSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------
    
    TResult NullContext::setVSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    
    RHIShaderPtr NullContext::createPixelShader(ShaderVariant *shader)
    {
        return nullptr;
    }

    //--------------------------------------------------------------------------
    
    TResult NullContext::setPixelShader(ShaderVariant *shader)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setPSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setPSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------
    
    TResult NullContext::setPSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    RHIShaderPtr NullContext::createHullShader(ShaderVariant *shader)
    {
        return nullptr;
    }

    //--------------------------------------------------------------------------
    
    TResult NullContext::setHullShader(ShaderVariant *shader)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setHSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setHSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------
    
    TResult NullContext::setHSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    
    RHIShaderPtr NullContext::createDomainShader(ShaderVariant *shader)
    {
        return nullptr;
    }

    //--------------------------------------------------------------------------
    
    TResult NullContext::setDomainShader(ShaderVariant *shader)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setDSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setDSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------
    
    TResult NullContext::setDSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    
    RHIShaderPtr NullContext::createGeometryShader(ShaderVariant *shader)
    {
        return nullptr;
    }

    //--------------------------------------------------------------------------
    
    TResult NullContext::setGeometryShader(ShaderVariant *shader)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setGSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setGSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------
    
    TResult NullContext::setGSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    
    RHIShaderPtr NullContext::createComputeShader(ShaderVariant *shader)
    {
        return nullptr;
    }

    //--------------------------------------------------------------------------
    
    TResult NullContext::setComputeShader(ShaderVariant *shader)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setCSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setCSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------
    
    TResult NullContext::setCSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return T3D_OK;
    }


    //--------------------------------------------------------------------------

    TResult NullContext::compileShader(ShaderVariant *shader)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::reflectShaderAllBindings(ShaderVariant *shader, ShaderConstantParams &constantParams, ShaderSamplerParams &samplerParams)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::reflectSamplerBindings(ShaderVariant *shader, ShaderSamplerParams &samplerParams)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setPrimitiveType(PrimitiveType primitive)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    
    TResult NullContext::render(uint32_t indexCount, uint32_t startIndex, uint32_t baseVertex)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::render(uint32_t vertexCount, uint32_t startVertex)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIStructuredBufferPtr NullContext::createStructuredBuffer(StructuredBuffer *buffer)
    {
        T3D_RHI_UNSUPPORTED_PTR(supportsStructuredBuffer);
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setVSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        T3D_RHI_UNSUPPORTED(supportsStructuredBuffer);
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setPSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        T3D_RHI_UNSUPPORTED(supportsStructuredBuffer);
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setCSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        T3D_RHI_UNSUPPORTED(supportsStructuredBuffer);
    }

    //--------------------------------------------------------------------------

    TResult NullContext::setCSUnorderedAccessBuffers(uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts, const TextureSubresources &subresources)
    {
        T3D_RHI_UNSUPPORTED(supportsUnorderedAccess);
    }

    //--------------------------------------------------------------------------

    TResult NullContext::dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ)
    {
        T3D_RHI_UNSUPPORTED(supportsCompute);
    }

    //--------------------------------------------------------------------------

    TResult NullContext::dispatchIndirect(RenderBuffer *argsBuffer, size_t argsOffset)
    {
        T3D_RHI_UNSUPPORTED(supportsIndirectDispatch);
    }

    //--------------------------------------------------------------------------

    TResult NullContext::uavBarrier(const UnorderedAccessBuffers &buffers)
    {
        T3D_RHI_UNSUPPORTED(supportsUnorderedAccess);
    }

    //--------------------------------------------------------------------------

    TResult NullContext::copyStructureCount(RenderBuffer *dstBuffer, size_t dstOffset, RenderBuffer *srcBuffer)
    {
        T3D_RHI_UNSUPPORTED(supportsAppendConsumeBuffer);
    }

    //--------------------------------------------------------------------------

    TResult NullContext::renderIndexedInstanced(uint32_t indexCount, uint32_t instanceCount, uint32_t startIndex, int32_t baseVertex, uint32_t startInstance)
    {
        T3D_RHI_UNSUPPORTED(supportsInstancing);
    }

    //--------------------------------------------------------------------------

    TResult NullContext::renderInstanced(uint32_t vertexCount, uint32_t instanceCount, uint32_t startVertex, uint32_t startInstance)
    {
        T3D_RHI_UNSUPPORTED(supportsInstancing);
    }

    //--------------------------------------------------------------------------

    TResult NullContext::renderIndexedIndirect(RenderBuffer *argsBuffer, size_t argsOffset)
    {
        T3D_RHI_UNSUPPORTED(supportsIndirectDraw);
    }

    //--------------------------------------------------------------------------

    TResult NullContext::renderIndirect(RenderBuffer *argsBuffer, size_t argsOffset)
    {
        T3D_RHI_UNSUPPORTED(supportsIndirectDraw);
    }

    //--------------------------------------------------------------------------

    TResult NullContext::reset()
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::blit(RenderTarget *src, RenderTarget *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset, const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::blit(Texture *src, RenderTarget *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset, const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::blit(RenderTarget *src, Texture *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset, const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::blit(Texture *src, Texture *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset, const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::copyTexture(PixelBuffer *src, PixelBuffer *dst,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource,
        const TextureBox &srcBox, uint32_t dstX, uint32_t dstY, uint32_t dstZ)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::copyBuffer(RenderBuffer *src, RenderBuffer *dst, size_t srcOffset, size_t size, size_t dstOffset)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::generateMips(PixelBuffer *buffer)
    {
        return T3D_OK;
    }
    
    //--------------------------------------------------------------------------

    TResult NullContext::writeBuffer(RenderBuffer *renderBuffer, const Buffer &buffer, bool discardWholeBuffer, size_t dstOffset)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult NullContext::updateTexture(PixelBuffer *buffer, uint32_t mipLevel, uint32_t arraySlice,
        const TextureBox &box, const void *data, uint32_t rowPitch, uint32_t depthPitch)
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    ReadbackHandle NullContext::map(RenderBuffer *src, size_t offset, size_t size)
    {
        T3D_RHI_UNSUPPORTED_VALUE(supportsReadback, ReadbackHandle::invalid());
    }

    //--------------------------------------------------------------------------

    ReadbackHandle NullContext::map(RenderBuffer *src, const ReadbackRegion &region)
    {
        T3D_RHI_UNSUPPORTED_VALUE(supportsReadback, ReadbackHandle::invalid());
    }

    //--------------------------------------------------------------------------

    TResult NullContext::unmap(ReadbackHandle handle, Buffer &dst)
    {
        T3D_RHI_UNSUPPORTED(supportsReadback);
    }

    //--------------------------------------------------------------------------
}

