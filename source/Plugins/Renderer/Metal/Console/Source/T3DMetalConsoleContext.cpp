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

#include "T3DMetalConsoleContext.h"
#include "T3DMetalMSLReflect.h"


namespace Tiny3D
{
    namespace
    {
        TResult unsupportedOp(const char *opName)
        {
            T3D_LOG_WARNING(LOG_TAG_METALRENDERER_CONSOLE,
                "MetalConsoleContext::%s is not supported in headless offline mode !", opName);
            return T3D_ERR_NOT_IMPLEMENT;
        }
    }

    //--------------------------------------------------------------------------

    MetalConsoleContextPtr MetalConsoleContext::create()
    {
        return T3D_NEW MetalConsoleContext();
    }

    //--------------------------------------------------------------------------

    TResult MetalConsoleContext::init()
    {
        // 无头离线上下文不伪造任何 GPU 设备能力，mCapabilities 保持默认 false
        mClipDepthZeroToOne = true;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalConsoleContext::compileShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        // 1. 语言校验：仅接受 kMSL（或未显式设置时的 kUnknown）
        const SHADER_LANGUAGE lang = shader->getLanguage();
        if (lang != SHADER_LANGUAGE::kMSL && lang != SHADER_LANGUAGE::kUnknown)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER_CONSOLE,
                "MetalConsoleContext::compileShader: unsupported shader language %u (expected kMSL) !",
                static_cast<uint32_t>(lang));
            return T3D_ERR_METAL_SHADER;
        }

        // 2. 阶段校验：基本图形管线仅支持 kVertex / kPixel
        const SHADER_STAGE stage = shader->getShaderStage();
        if (stage == SHADER_STAGE::kHull ||
            stage == SHADER_STAGE::kDomain ||
            stage == SHADER_STAGE::kGeometry ||
            stage == SHADER_STAGE::kCompute)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER_CONSOLE,
                "MetalConsoleContext::compileShader: shader stage %u is not supported in headless Metal console !",
                static_cast<uint32_t>(stage));
            return T3D_ERR_NOT_IMPLEMENT;
        }

        if (stage != SHADER_STAGE::kVertex && stage != SHADER_STAGE::kPixel)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER_CONSOLE,
                "MetalConsoleContext::compileShader: invalid shader stage %u !",
                static_cast<uint32_t>(stage));
            return T3D_ERR_INVALID_PARAM;
        }

        // 3. 源码、UTF-8、语法、入口与布局校验；保留源码供反射，不伪造 GPU 字节码
        size_t length = 0;
        const char *code = shader->getBytesCode(length);
        if (code == nullptr || length == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_METALRENDERER_CONSOLE,
                "MetalConsoleContext::compileShader: shader source is empty !");
            return T3D_ERR_METAL_SHADER;
        }

        MetalMSLReflectionDetail detail;
        return reflectMetalMSLDetail(code, length, stage, detail);
    }

    //--------------------------------------------------------------------------

    TResult MetalConsoleContext::reset()
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    // 其余 GPU 资源与渲染操作均显式返回不支持
    //--------------------------------------------------------------------------

    RHIRenderTargetPtr MetalConsoleContext::createRenderWindow(RenderWindow *) { unsupportedOp("createRenderWindow"); return nullptr; }
    RHIPixelBuffer2DPtr MetalConsoleContext::createRenderTexture(PixelBuffer2D *) { unsupportedOp("createRenderTexture"); return nullptr; }

    TResult MetalConsoleContext::setRenderTarget(RenderTarget *) { return unsupportedOp("setRenderTarget"); }
    TResult MetalConsoleContext::resetRenderTarget() { return unsupportedOp("resetRenderTarget"); }
    TResult MetalConsoleContext::setViewport(const Viewport &) { return unsupportedOp("setViewport"); }
    TResult MetalConsoleContext::setScissorRect(int32_t, int32_t, uint32_t, uint32_t) { return unsupportedOp("setScissorRect"); }

    TResult MetalConsoleContext::clearColor(const ColorRGBA &) { return unsupportedOp("clearColor"); }
    TResult MetalConsoleContext::clearColor(uint32_t, const ColorRGBA &) { return unsupportedOp("clearColor"); }
    TResult MetalConsoleContext::clearColor(const ColorArray &) { return unsupportedOp("clearColor"); }
    TResult MetalConsoleContext::clearDepth(Real) { return unsupportedOp("clearDepth"); }
    TResult MetalConsoleContext::clearDepthStencil(Real, uint32_t) { return unsupportedOp("clearDepthStencil"); }
    TResult MetalConsoleContext::clearStencil(uint32_t) { return unsupportedOp("clearStencil"); }

    RHIBlendStatePtr MetalConsoleContext::createBlendState(BlendState *) { unsupportedOp("createBlendState"); return nullptr; }
    RHIDepthStencilStatePtr MetalConsoleContext::createDepthStencilState(DepthStencilState *) { unsupportedOp("createDepthStencilState"); return nullptr; }
    RHIRasterizerStatePtr MetalConsoleContext::createRasterizerState(RasterizerState *) { unsupportedOp("createRasterizerState"); return nullptr; }
    RHISamplerStatePtr MetalConsoleContext::createSamplerState(SamplerState *) { unsupportedOp("createSamplerState"); return nullptr; }

    TResult MetalConsoleContext::setBlendState(BlendState *) { return unsupportedOp("setBlendState"); }
    TResult MetalConsoleContext::setBlendConstant(const ColorRGBA &) { return unsupportedOp("setBlendConstant"); }
    TResult MetalConsoleContext::setDepthStencilState(DepthStencilState *) { return unsupportedOp("setDepthStencilState"); }
    TResult MetalConsoleContext::setRasterizerState(RasterizerState *) { return unsupportedOp("setRasterizerState"); }

    RHIVertexDeclarationPtr MetalConsoleContext::createVertexDeclaration(VertexDeclaration *) { unsupportedOp("createVertexDeclaration"); return nullptr; }
    TResult MetalConsoleContext::setVertexDeclaration(VertexDeclaration *) { return unsupportedOp("setVertexDeclaration"); }

    RHIVertexBufferPtr MetalConsoleContext::createVertexBuffer(VertexBuffer *) { unsupportedOp("createVertexBuffer"); return nullptr; }
    TResult MetalConsoleContext::setVertexBuffers(uint32_t, const VertexBuffers &, const VertexStrides &, const VertexOffsets &) { return unsupportedOp("setVertexBuffers"); }

    RHIIndexBufferPtr MetalConsoleContext::createIndexBuffer(IndexBuffer *) { unsupportedOp("createIndexBuffer"); return nullptr; }
    TResult MetalConsoleContext::setIndexBuffer(IndexBuffer *) { return unsupportedOp("setIndexBuffer"); }

    RHIConstantBufferPtr MetalConsoleContext::createConstantBuffer(ConstantBuffer *) { unsupportedOp("createConstantBuffer"); return nullptr; }

    RHIPixelBuffer1DPtr MetalConsoleContext::createPixelBuffer1D(PixelBuffer1D *) { unsupportedOp("createPixelBuffer1D"); return nullptr; }
    RHIPixelBuffer2DPtr MetalConsoleContext::createPixelBuffer2D(PixelBuffer2D *) { unsupportedOp("createPixelBuffer2D"); return nullptr; }
    RHIPixelBuffer3DPtr MetalConsoleContext::createPixelBuffer3D(PixelBuffer3D *) { unsupportedOp("createPixelBuffer3D"); return nullptr; }
    RHIPixelBufferCubemapPtr MetalConsoleContext::createPixelBufferCubemap(PixelBufferCubemap *) { unsupportedOp("createPixelBufferCubemap"); return nullptr; }

    RHIShaderPtr MetalConsoleContext::createVertexShader(ShaderVariant *) { unsupportedOp("createVertexShader"); return nullptr; }
    TResult MetalConsoleContext::setVertexShader(ShaderVariant *) { return unsupportedOp("setVertexShader"); }
    TResult MetalConsoleContext::setVSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) { return unsupportedOp("setVSConstantBuffers"); }
    TResult MetalConsoleContext::setVSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) { return unsupportedOp("setVSPixelBuffers"); }
    TResult MetalConsoleContext::setVSSamplers(uint32_t, const Samplers &) { return unsupportedOp("setVSSamplers"); }

    RHIShaderPtr MetalConsoleContext::createPixelShader(ShaderVariant *) { unsupportedOp("createPixelShader"); return nullptr; }
    TResult MetalConsoleContext::setPixelShader(ShaderVariant *) { return unsupportedOp("setPixelShader"); }
    TResult MetalConsoleContext::setPSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) { return unsupportedOp("setPSConstantBuffers"); }
    TResult MetalConsoleContext::setPSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) { return unsupportedOp("setPSPixelBuffers"); }
    TResult MetalConsoleContext::setPSSamplers(uint32_t, const Samplers &) { return unsupportedOp("setPSSamplers"); }

    RHIShaderPtr MetalConsoleContext::createHullShader(ShaderVariant *) { unsupportedOp("createHullShader"); return nullptr; }
    TResult MetalConsoleContext::setHullShader(ShaderVariant *) { return unsupportedOp("setHullShader"); }
    TResult MetalConsoleContext::setHSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) { return unsupportedOp("setHSConstantBuffers"); }
    TResult MetalConsoleContext::setHSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) { return unsupportedOp("setHSPixelBuffers"); }
    TResult MetalConsoleContext::setHSSamplers(uint32_t, const Samplers &) { return unsupportedOp("setHSSamplers"); }

    RHIShaderPtr MetalConsoleContext::createDomainShader(ShaderVariant *) { unsupportedOp("createDomainShader"); return nullptr; }
    TResult MetalConsoleContext::setDomainShader(ShaderVariant *) { return unsupportedOp("setDomainShader"); }
    TResult MetalConsoleContext::setDSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) { return unsupportedOp("setDSConstantBuffers"); }
    TResult MetalConsoleContext::setDSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) { return unsupportedOp("setDSPixelBuffers"); }
    TResult MetalConsoleContext::setDSSamplers(uint32_t, const Samplers &) { return unsupportedOp("setDSSamplers"); }

    RHIShaderPtr MetalConsoleContext::createGeometryShader(ShaderVariant *) { unsupportedOp("createGeometryShader"); return nullptr; }
    TResult MetalConsoleContext::setGeometryShader(ShaderVariant *) { return unsupportedOp("setGeometryShader"); }
    TResult MetalConsoleContext::setGSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) { return unsupportedOp("setGSConstantBuffers"); }
    TResult MetalConsoleContext::setGSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) { return unsupportedOp("setGSPixelBuffers"); }
    TResult MetalConsoleContext::setGSSamplers(uint32_t, const Samplers &) { return unsupportedOp("setGSSamplers"); }

    RHIShaderPtr MetalConsoleContext::createComputeShader(ShaderVariant *) { unsupportedOp("createComputeShader"); return nullptr; }
    TResult MetalConsoleContext::setComputeShader(ShaderVariant *) { return unsupportedOp("setComputeShader"); }
    TResult MetalConsoleContext::setCSConstantBuffers(uint32_t, const ConstantBuffers &, const ConstantBufferRanges &) { return unsupportedOp("setCSConstantBuffers"); }
    TResult MetalConsoleContext::setCSPixelBuffers(uint32_t, const PixelBuffers &, const TextureSubresources &) { return unsupportedOp("setCSPixelBuffers"); }
    TResult MetalConsoleContext::setCSSamplers(uint32_t, const Samplers &) { return unsupportedOp("setCSSamplers"); }

    RHIStructuredBufferPtr MetalConsoleContext::createStructuredBuffer(StructuredBuffer *) { unsupportedOp("createStructuredBuffer"); return nullptr; }
    TResult MetalConsoleContext::setVSStructuredBuffers(uint32_t, const ShaderResourceBuffers &) { return unsupportedOp("setVSStructuredBuffers"); }
    TResult MetalConsoleContext::setPSStructuredBuffers(uint32_t, const ShaderResourceBuffers &) { return unsupportedOp("setPSStructuredBuffers"); }
    TResult MetalConsoleContext::setCSStructuredBuffers(uint32_t, const ShaderResourceBuffers &) { return unsupportedOp("setCSStructuredBuffers"); }
    TResult MetalConsoleContext::setCSUnorderedAccessBuffers(uint32_t, const UnorderedAccessBuffers &, const UAVInitialCounts &, const TextureSubresources &) { return unsupportedOp("setCSUnorderedAccessBuffers"); }
    TResult MetalConsoleContext::dispatch(uint32_t, uint32_t, uint32_t) { return unsupportedOp("dispatch"); }
    TResult MetalConsoleContext::dispatchIndirect(RenderBuffer *, size_t) { return unsupportedOp("dispatchIndirect"); }
    TResult MetalConsoleContext::uavBarrier(const UnorderedAccessBuffers &) { return unsupportedOp("uavBarrier"); }
    TResult MetalConsoleContext::copyStructureCount(RenderBuffer *, size_t, RenderBuffer *) { return unsupportedOp("copyStructureCount"); }

    TResult MetalConsoleContext::setPrimitiveType(PrimitiveType) { return unsupportedOp("setPrimitiveType"); }
    TResult MetalConsoleContext::render(uint32_t, uint32_t, uint32_t) { return unsupportedOp("render"); }
    TResult MetalConsoleContext::render(uint32_t, uint32_t) { return unsupportedOp("render"); }
    TResult MetalConsoleContext::renderIndexedInstanced(uint32_t, uint32_t, uint32_t, int32_t, uint32_t) { return unsupportedOp("renderIndexedInstanced"); }
    TResult MetalConsoleContext::renderInstanced(uint32_t, uint32_t, uint32_t, uint32_t) { return unsupportedOp("renderInstanced"); }
    TResult MetalConsoleContext::renderIndexedIndirect(RenderBuffer *, size_t) { return unsupportedOp("renderIndexedIndirect"); }
    TResult MetalConsoleContext::renderIndirect(RenderBuffer *, size_t) { return unsupportedOp("renderIndirect"); }

    TResult MetalConsoleContext::blit(RenderTarget *, RenderTarget *, const Vector3 &, const Vector3 &, const Vector3, const TextureSubresource &, const TextureSubresource &) { return unsupportedOp("blit"); }
    TResult MetalConsoleContext::blit(Texture *, RenderTarget *, const Vector3 &, const Vector3 &, const Vector3, const TextureSubresource &, const TextureSubresource &) { return unsupportedOp("blit"); }
    TResult MetalConsoleContext::blit(RenderTarget *, Texture *, const Vector3 &, const Vector3 &, const Vector3, const TextureSubresource &, const TextureSubresource &) { return unsupportedOp("blit"); }
    TResult MetalConsoleContext::blit(Texture *, Texture *, const Vector3 &, const Vector3 &, const Vector3, const TextureSubresource &, const TextureSubresource &) { return unsupportedOp("blit"); }

    TResult MetalConsoleContext::copyTexture(PixelBuffer *, PixelBuffer *, const TextureSubresource &, const TextureSubresource &, const TextureBox &, uint32_t, uint32_t, uint32_t) { return unsupportedOp("copyTexture"); }
    TResult MetalConsoleContext::copyBuffer(RenderBuffer *, RenderBuffer *, size_t, size_t, size_t) { return unsupportedOp("copyBuffer"); }
    TResult MetalConsoleContext::generateMips(PixelBuffer *) { return unsupportedOp("generateMips"); }
    TResult MetalConsoleContext::writeBuffer(RenderBuffer *, const Buffer &, bool, size_t) { return unsupportedOp("writeBuffer"); }
    TResult MetalConsoleContext::updateTexture(PixelBuffer *, uint32_t, uint32_t, const TextureBox &, const void *, uint32_t, uint32_t) { return unsupportedOp("updateTexture"); }

    ReadbackHandle MetalConsoleContext::map(RenderBuffer *, size_t, size_t) { unsupportedOp("map"); return ReadbackHandle::invalid(); }
    ReadbackHandle MetalConsoleContext::map(RenderBuffer *, const ReadbackRegion &) { unsupportedOp("map"); return ReadbackHandle::invalid(); }
    TResult MetalConsoleContext::unmap(ReadbackHandle, Buffer &) { return unsupportedOp("unmap"); }

    TResult MetalConsoleContext::beginRender() { return unsupportedOp("beginRender"); }
    TResult MetalConsoleContext::endRender() { return unsupportedOp("endRender"); }
    TResult MetalConsoleContext::beginPass() { return unsupportedOp("beginPass"); }
    TResult MetalConsoleContext::endPass() { return unsupportedOp("endPass"); }

    TResult MetalConsoleContext::beginDebugGroup(const String &) { return unsupportedOp("beginDebugGroup"); }
    TResult MetalConsoleContext::endDebugGroup() { return unsupportedOp("endDebugGroup"); }
    TResult MetalConsoleContext::setDebugMarker(const String &) { return unsupportedOp("setDebugMarker"); }
    TResult MetalConsoleContext::setDebugName(RenderResource *) { return unsupportedOp("setDebugName"); }
}
