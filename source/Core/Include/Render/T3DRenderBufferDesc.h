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


#ifndef __T3D_RENDER_BUFFER_DESC_H__
#define __T3D_RENDER_BUFFER_DESC_H__


#include "T3DPrerequisites.h"
#include "T3DTypedef.h"
#include "Kernel/T3DConstant.h"
#include "Render/T3DRenderConstant.h"
#include "T3DMultisamplerDesc.h"


namespace Tiny3D
{
    /**
     * \brief 顶点大小、顶点数量和初始 CPU 数据
     */
    TSTRUCT()
    struct T3D_ENGINE_API VertexBufferDesc
    {
        /// 单个顶点的字节数
        TPROPERTY()
        uint32_t  verteSize {0};
        /// 顶点个数
        TPROPERTY()
        uint32_t  vertexCount {0};
        /// 初始 CPU 数据
        TPROPERTY()
        Buffer  buffer {};
    };

    /**
     * \brief 索引大小、索引数量和初始 CPU 数据
     */
    TSTRUCT()
    struct T3D_ENGINE_API IndexBufferDesc
    {
        /// 单个索引的字节数
        TPROPERTY()
        uint32_t  indexSize {0};
        /// 索引个数
        TPROPERTY()
        uint32_t  indexCount {0};
        /// 初始 CPU 数据
        TPROPERTY()
        Buffer  buffer {};
    };

    /**
     * \brief 结构化缓冲形态。validateDescriptor 按它校验，D3D11 按它选择 MiscFlags
     * \remarks kStructured 映射为 D3D11_RESOURCE_MISC_BUFFER_STRUCTURED，kByteAddress 映射为 ALLOW_RAW_VIEWS，kTyped 不加这两类标志。
     *          顶点缓冲与索引缓冲在 gpuAccess 含 kGPUShaderResource 或 kGPUUnorderedAccess 时按 kByteAddress 取 MiscFlags，否则按 kTyped。
     *          顶点缓冲的创建处注明 BUFFER_STRUCTURED 与 D3D11_BIND_VERTEX_BUFFER 互斥
     */
    TENUM()
    enum class StructuredBufferKind : uint32_t
    {
        /// elementSize 必须非 0 且为 4 的倍数。D3D11 使用 BUFFER_STRUCTURED，并按 elementSize 设置 StructureByteStride
        kStructured = 0,
        /// validateDescriptor 把 elementSize 改成 4。D3D11 使用 ALLOW_RAW_VIEWS，视图按 4 字节寻址
        kByteAddress,
        /// format 不能为 E_PF_UNKNOWN，且 elementSize 必须非 0。D3D11 用 format 做视图格式
        kTyped,
    };

    /**
     * \brief 结构化缓冲描述。StructuredBuffer::create 先经 validateDescriptor 校验并改写，失败则返回 nullptr
     */
    TSTRUCT()
    struct T3D_ENGINE_API StructuredBufferDesc
    {
        /// 缓冲形态，决定 validateDescriptor 的分支和 D3D11 MiscFlags
        TPROPERTY()
        StructuredBufferKind    kind {StructuredBufferKind::kStructured};
        /// kStructured 时必须非 0 且为 4 的倍数。kByteAddress 在校验时被改成 4。kTyped 时必须非 0
        TPROPERTY()
        uint32_t    elementSize {0};
        /// 元素个数。validateDescriptor 要求非 0；gpuAccess 含 kGPUIndirectArgs 时 elementSize * elementCount 必须是 4 的倍数
        TPROPERTY()
        uint32_t    elementCount {0};
        /// kTyped 时不能为 E_PF_UNKNOWN，D3D11 用它做视图格式。另外两种形态的校验不读该字段
        TPROPERTY()
        PixelFormat format {PixelFormat::E_PF_UNKNOWN};
        /// 为 true 时 D3D11 UAV 加上 BUFFER_UAV_FLAG_COUNTER。不能与 isAppendConsume 同时为 true，且创建时的 gpuAccess 须含 kGPUUnorderedAccess
        TPROPERTY()
        bool    hasCounter {false};
        /// 为 true 时 D3D11 UAV 加上 BUFFER_UAV_FLAG_APPEND。校验规则与 hasCounter 相同，且二者不能同时为 true
        TPROPERTY()
        bool    isAppendConsume {false};
        /// 初始 CPU 数据。StructuredBuffer 构造后把描述里的这份别名清成空 Buffer，数据改由基类持有
        TPROPERTY()
        Buffer  buffer {};
    };


    /**
     * \brief 一维像素缓冲描述。D3D11Mapping 把 width、mipmaps、arraySize、format 写入 TEXTURE1D_DESC
     */
    TSTRUCT()
    struct T3D_ENGINE_API PixelBuffer1DDesc
    {
        /// 宽度，写入 D3D11 Width
        TPROPERTY()
        uint32_t    width {0};
        /// mip 层数，写入 D3D11 MipLevels
        TPROPERTY()
        uint32_t    mipmaps {0};
        /// 数组层数，写入 D3D11 ArraySize
        TPROPERTY()
        uint32_t    arraySize {0};
        /// 像素格式，经 D3D11Mapping::get 写入 Format
        TPROPERTY()
        PixelFormat format {PixelFormat::E_PF_UNKNOWN};
        /// 初始 CPU 数据，PixelBufferT 把它传给 PixelBuffer 基类
        TPROPERTY()
        Buffer  buffer {};
        /// 旧的着色器可读标志。PixelBufferT 构造时为 true 则把 kGPUShaderResource 并进传给基类的 gpuAccess
        /// \deprecated 与 gpuAccess 合并，后端读 getGPUAccess()
        TPROPERTY()
        bool    shaderReadable {false};
        /// GPUAccessFlags 组合。PixelBufferT 在其上再按 shaderReadable 并入 kGPUShaderResource 后传给基类
        TPROPERTY()
        uint32_t    gpuAccess {kGPUNone};
    };

    /**
     * \brief 二维像素缓冲描述，纹理与渲染纹理创建都会填写它
     * \remarks checkRenderTextureLayout 把 arraySize、mipmaps 的 0 当成 1。
     *          sampleDesc.Count 大于 1 时不允许数组、立方体贴图或多 mip。
     *          cubemap 为 true 时要求 arraySize 为 6 的倍数且宽高相等。
     *          GLES3 的 createRenderTexture 在 arraySize 大于 1、cubemap 为 true 或 mipmaps 大于 1 时直接失败
     */
    TSTRUCT()
    struct T3D_ENGINE_API PixelBuffer2DDesc
    {
        /// 宽度。立方体贴图校验要求与 height 相等
        TPROPERTY()
        uint32_t    width {0};
        /// 高度。立方体贴图校验要求与 width 相等
        TPROPERTY()
        uint32_t    height {0};
        /// mip 层数。checkRenderTextureLayout 把 0 当成 1，并拒绝超过完整 mip 链长度的值
        TPROPERTY()
        uint32_t    mipmaps {1};
        /// 数组层数。校验把 0 当成 1；cubemap 为 true 时必须是 6 的倍数
        TPROPERTY()
        uint32_t    arraySize {1};
        /// 为 true 时按立方体贴图校验。RenderTexture::getRenderTextureType 用它区分 Cube 与 2D 数组；GL4 据此选择 CUBE_MAP 或 CUBE_MAP_ARRAY
        TPROPERTY()
        bool        cubemap {false};
        /// 像素格式。D3D11 经映射写入 Format，默认 E_PF_B8G8R8A8
        TPROPERTY()
        PixelFormat format {PixelFormat::E_PF_B8G8R8A8};
        /// 多重采样。D3D11 的 createPixelBuffer2D 把 Count 的 0 提升为 1，Quality 仍按描述原值写入。渲染纹理路径在 Count 为 0 时把 Quality 写成 0；Count 非 0 且质量查询成功时写成等级数减 1
        TPROPERTY()
        MultisamplerDesc    sampleDesc {};
        /// 初始 CPU 数据，PixelBufferT 把它传给 PixelBuffer 基类
        TPROPERTY()
        Buffer  buffer {};
        /// 旧的着色器可读标志。PixelBufferT 构造时为 true 则把 kGPUShaderResource 并进传给基类的 gpuAccess
        /// \deprecated 与 gpuAccess 合并，后端读 getGPUAccess()
        TPROPERTY()
        bool    shaderReadable {false};
        /// GPUAccessFlags 组合。PixelBufferT 在其上再按 shaderReadable 并入 kGPUShaderResource 后传给基类
        TPROPERTY()
        uint32_t    gpuAccess {kGPUNone};
    };

    /**
     * \brief 三维像素缓冲描述。D3D11Mapping 写入 Width、Height、Depth、MipLevels、Format
     * \remarks 该映射注明 D3D11 的 3D 纹理没有 ArraySize 和 SampleDesc
     */
    TSTRUCT()
    struct T3D_ENGINE_API PixelBuffer3DDesc
    {
        /// 宽度，写入 D3D11 Width
        uint32_t    width {0};
        /// 高度，写入 D3D11 Height
        TPROPERTY()
        uint32_t    height {0};
        /// 深度，写入 D3D11 Depth
        TPROPERTY()
        uint32_t    depth {0};
        /// mip 层数，写入 D3D11 MipLevels
        TPROPERTY()
        uint32_t    mipmaps {1};
        /// 像素格式，经 D3D11Mapping::get 写入 Format
        TPROPERTY()
        PixelFormat format {PixelFormat::E_PF_UNKNOWN};
        /// 初始 CPU 数据，PixelBufferT 把它传给 PixelBuffer 基类
        TPROPERTY()
        Buffer  buffer {};
        /// 旧的着色器可读标志。PixelBufferT 构造时为 true 则把 kGPUShaderResource 并进传给基类的 gpuAccess
        /// \deprecated 与 gpuAccess 合并，后端读 getGPUAccess()
        TPROPERTY()
        bool    shaderReadable {false};
        /// GPUAccessFlags 组合。PixelBufferT 在其上再按 shaderReadable 并入 kGPUShaderResource 后传给基类
        TPROPERTY()
        uint32_t    gpuAccess {kGPUNone};
    };
}


#endif  /*__T3D_RENDER_BUFFER_DESC_H__*/
