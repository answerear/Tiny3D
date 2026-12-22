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


#include "T3DD3D11Mapping.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    const char * const D3D11Mapping::POSITION = "POSITION";
    const char * const D3D11Mapping::BLENDWEIGHT = "BLENDWEIGHT";
    const char * const D3D11Mapping::BLENDINDICES = "BLENDINDICES";
    const char * const D3D11Mapping::NORMAL = "NORMAL";
    const char * const D3D11Mapping::COLOR = "COLOR";
    const char * const D3D11Mapping::TEXCOORD = "TEXCOORD";
    const char * const D3D11Mapping::TANGENT = "TANGENT";
    const char * const D3D11Mapping::BINORMAL = "BINORMAL";
    
    //--------------------------------------------------------------------------

    DXGI_FORMAT D3D11Mapping::get(PixelFormat src)
    {
        DXGI_FORMAT dst = DXGI_FORMAT_UNKNOWN;
        switch (src)
        {
        case PixelFormat::E_PF_PALETTE8:
            
            break;
        case PixelFormat::E_PF_B5G6R5:
            dst = DXGI_FORMAT_B5G6R5_UNORM;
            break;
        case PixelFormat::E_PF_B5G5R5A1:
            dst = DXGI_FORMAT_B5G5R5A1_UNORM;
            break;
        case PixelFormat::E_PF_B4R4G4A4:
            dst = DXGI_FORMAT_B4G4R4A4_UNORM;
            break;
        case PixelFormat::E_PF_R8G8B8:
            dst = DXGI_FORMAT_R8G8B8A8_UNORM;
            break;
        case PixelFormat::E_PF_B8G8R8:
            dst = DXGI_FORMAT_B8G8R8X8_UNORM;
            break;
        case PixelFormat::E_PF_R8G8B8A8:
            dst = DXGI_FORMAT_R8G8B8A8_UNORM;
            break;
        case PixelFormat::E_PF_B8G8R8A8:
            dst = DXGI_FORMAT_B8G8R8A8_UNORM;
            break;
        case PixelFormat::E_PF_R8G8B8X8:
            dst = DXGI_FORMAT_R8G8B8A8_UNORM;
            break;
        case PixelFormat::E_PF_B8G8R8X8:
            dst = DXGI_FORMAT_B8G8R8X8_UNORM;
            break;
        case PixelFormat::E_PF_R8G8B8A8_SRGB:
            dst = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
            break;
        case PixelFormat::E_PF_B8G8R8A8_SRGB:
            dst = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
            break;
        case PixelFormat::E_PF_BC1_UNORM:
            dst = DXGI_FORMAT_BC1_UNORM;
            break;
        case PixelFormat::E_PF_BC1_SRGB:
            dst = DXGI_FORMAT_BC1_UNORM_SRGB;
            break;
        case PixelFormat::E_PF_BC2_UNORM:
            dst = DXGI_FORMAT_BC2_UNORM;
            break;
        case PixelFormat::E_PF_BC2_SRGB:
            dst = DXGI_FORMAT_BC2_UNORM_SRGB;
            break;
        case PixelFormat::E_PF_BC3_UNORM:
            dst = DXGI_FORMAT_BC3_UNORM;
            break;
        case PixelFormat::E_PF_BC3_SRGB:
            dst = DXGI_FORMAT_BC3_UNORM_SRGB;
            break;
        case PixelFormat::E_PF_BC4_UNORM:
            dst = DXGI_FORMAT_BC4_UNORM;
            break;
        case PixelFormat::E_PF_BC4_SNORM:
            dst = DXGI_FORMAT_BC4_SNORM;
            break;
        case PixelFormat::E_PF_BC5_UNORM:
            dst = DXGI_FORMAT_BC5_UNORM;
            break;
        case PixelFormat::E_PF_BC5_SNORM:
            dst = DXGI_FORMAT_BC5_SNORM;
            break;
        case PixelFormat::E_PF_BC6H_UF16:
            dst = DXGI_FORMAT_BC6H_UF16;
            break;
        case PixelFormat::E_PF_BC6H_SF16:
            dst = DXGI_FORMAT_BC6H_SF16;
            break;
        case PixelFormat::E_PF_BC7_UNORM:
            dst = DXGI_FORMAT_BC7_UNORM;
            break;
        case PixelFormat::E_PF_BC7_SRGB:
            dst = DXGI_FORMAT_BC7_UNORM_SRGB;
            break;
        case PixelFormat::E_PF_R8_UNORM:
            dst = DXGI_FORMAT_R8_UNORM;
            break;
        case PixelFormat::E_PF_R8G8_UNORM:
            dst = DXGI_FORMAT_R8G8_UNORM;
            break;
        case PixelFormat::E_PF_R16_UNORM:
            dst = DXGI_FORMAT_R16_UNORM;
            break;
        case PixelFormat::E_PF_R16G16_UNORM:
            dst = DXGI_FORMAT_R16G16_UNORM;
            break;
        case PixelFormat::E_PF_R10G10B10A2_UNORM:
            dst = DXGI_FORMAT_R10G10B10A2_UNORM;
            break;
        case PixelFormat::E_PF_R16_FLOAT:
            dst = DXGI_FORMAT_R16_FLOAT;
            break;
        case PixelFormat::E_PF_R16G16_FLOAT:
            dst = DXGI_FORMAT_R16G16_FLOAT;
            break;
        case PixelFormat::E_PF_R16G16B16A16_FLOAT:
            dst = DXGI_FORMAT_R16G16B16A16_FLOAT;
            break;
        case PixelFormat::E_PF_R32_FLOAT:
            dst = DXGI_FORMAT_R32_FLOAT;
            break;
        case PixelFormat::E_PF_R32G32_FLOAT:
            dst = DXGI_FORMAT_R32G32_FLOAT;
            break;
        case PixelFormat::E_PF_R32G32B32A32_FLOAT:
            dst = DXGI_FORMAT_R32G32B32A32_FLOAT;
            break;
        case PixelFormat::E_PF_R11G11B10_FLOAT:
            dst = DXGI_FORMAT_R11G11B10_FLOAT;
            break;
        case PixelFormat::E_PF_R8G8B8A8_UINT:
            dst = DXGI_FORMAT_R8G8B8A8_UINT;
            break;
        case PixelFormat::E_PF_R16G16_UINT:
            dst = DXGI_FORMAT_R16G16_UINT;
            break;
        case PixelFormat::E_PF_R32_UINT:
            dst = DXGI_FORMAT_R32_UINT;
            break;
        case PixelFormat::E_PF_D24_UNORM_S8_UINT:
            dst = DXGI_FORMAT_D24_UNORM_S8_UINT;
            break;
        case PixelFormat::E_PF_D32_FLOAT_S8X24_UINT:
            dst = DXGI_FORMAT_D32_FLOAT_S8X24_UINT; 
            break;
        case PixelFormat::E_PF_D32_FLOAT:
            dst = DXGI_FORMAT_D32_FLOAT;
            break;
        case PixelFormat::E_PF_D16_UNORM:
            dst = DXGI_FORMAT_D16_UNORM;
            break;
        default:
            break;
        }
        return dst;
    }

    //--------------------------------------------------------------------------

    DXGI_FORMAT D3D11Mapping::getDepthTypelessFormat(PixelFormat src)
    {
        switch (src)
        {
        case PixelFormat::E_PF_D24_UNORM_S8_UINT:
            return DXGI_FORMAT_R24G8_TYPELESS;
        case PixelFormat::E_PF_D32_FLOAT_S8X24_UINT:
            return DXGI_FORMAT_R32G8X24_TYPELESS;
        case PixelFormat::E_PF_D32_FLOAT:
            return DXGI_FORMAT_R32_TYPELESS;
        case PixelFormat::E_PF_D16_UNORM:
            return DXGI_FORMAT_R16_TYPELESS;
        default:
            break;
        }
        return DXGI_FORMAT_UNKNOWN;
    }

    //--------------------------------------------------------------------------

    DXGI_FORMAT D3D11Mapping::getDepthSRVFormat(PixelFormat src)
    {
        switch (src)
        {
        case PixelFormat::E_PF_D24_UNORM_S8_UINT:
            return DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        case PixelFormat::E_PF_D32_FLOAT_S8X24_UINT:
            return DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
        case PixelFormat::E_PF_D32_FLOAT:
            return DXGI_FORMAT_R32_FLOAT;
        case PixelFormat::E_PF_D16_UNORM:
            return DXGI_FORMAT_R16_UNORM;
        default:
            break;
        }
        return DXGI_FORMAT_UNKNOWN;
    }

    //--------------------------------------------------------------------------

    DXGI_FORMAT D3D11Mapping::getResourceFormat(PixelFormat src, bool wantsUAV)
    {
        if (!wantsUAV || !PixelFormatUtil::isSRGB(src))
        {
            return get(src);
        }

        switch (src)
        {
        case PixelFormat::E_PF_R8G8B8A8_SRGB:
            return DXGI_FORMAT_R8G8B8A8_TYPELESS;
        case PixelFormat::E_PF_B8G8R8A8_SRGB:
            return DXGI_FORMAT_B8G8R8A8_TYPELESS;
        default:
            // BC 格式本身不能建 UAV，没有必要建成 typeless
            break;
        }
        return get(src);
    }

    //--------------------------------------------------------------------------

    DXGI_FORMAT D3D11Mapping::getUAVFormat(PixelFormat src)
    {
        return get(PixelFormatUtil::toLinear(src));
    }

    //--------------------------------------------------------------------------

    D3D11_USAGE D3D11Mapping::get(Usage src)
    {
        D3D11_USAGE dst;

        switch (src)
        {
        case Usage::kStatic:
            dst = D3D11_USAGE_DEFAULT;
            break;
        case Usage::kImmutable:
            dst = D3D11_USAGE_IMMUTABLE;
            break;
        case Usage::kDynamic:
            dst = D3D11_USAGE_DYNAMIC;
            break;
        case Usage::kCopy:
            dst = D3D11_USAGE_STAGING;
            break;
        }
        
        return dst;
    }

    //--------------------------------------------------------------------------

    UINT D3D11Mapping::get(uint32_t accMode)
    {
        UINT dst = 0;

        switch (accMode)
        {
        case CPUAccessMode::kCPUNone:
            dst = 0;
            break;
        case CPUAccessMode::kCPUWrite:
            dst = D3D11_CPU_ACCESS_WRITE;
            break;
        case CPUAccessMode::kCPURead:
            dst = D3D11_CPU_ACCESS_READ;
            break;
        case CPUAccessMode::kCPUReadWrite:
            dst = D3D11_CPU_ACCESS_READ | D3D11_CPU_ACCESS_WRITE;
            break;
        }
        
        return dst;
    }

    //--------------------------------------------------------------------------

    uint32_t D3D11Mapping::getBytesPerPixel(DXGI_FORMAT format)
    {
        switch (format)
        {
        case DXGI_FORMAT_R32G32B32A32_TYPELESS:
        case DXGI_FORMAT_R32G32B32A32_FLOAT:
        case DXGI_FORMAT_R32G32B32A32_UINT:
        case DXGI_FORMAT_R32G32B32A32_SINT:
            return 16;
        case DXGI_FORMAT_R32G32B32_TYPELESS:
        case DXGI_FORMAT_R32G32B32_FLOAT:
        case DXGI_FORMAT_R32G32B32_UINT:
        case DXGI_FORMAT_R32G32B32_SINT:
            return 12;
        case DXGI_FORMAT_R16G16B16A16_TYPELESS:
        case DXGI_FORMAT_R16G16B16A16_FLOAT:
        case DXGI_FORMAT_R16G16B16A16_UNORM:
        case DXGI_FORMAT_R16G16B16A16_UINT:
        case DXGI_FORMAT_R16G16B16A16_SNORM:
        case DXGI_FORMAT_R16G16B16A16_SINT:
        case DXGI_FORMAT_R32G32_TYPELESS:
        case DXGI_FORMAT_R32G32_FLOAT:
        case DXGI_FORMAT_R32G32_UINT:
        case DXGI_FORMAT_R32G32_SINT:
            return 8;
        case DXGI_FORMAT_R10G10B10A2_TYPELESS:
        case DXGI_FORMAT_R10G10B10A2_UNORM:
        case DXGI_FORMAT_R10G10B10A2_UINT:
        case DXGI_FORMAT_R11G11B10_FLOAT:
        case DXGI_FORMAT_R8G8B8A8_TYPELESS:
        case DXGI_FORMAT_R8G8B8A8_UNORM:
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
        case DXGI_FORMAT_R8G8B8A8_UINT:
        case DXGI_FORMAT_R8G8B8A8_SNORM:
        case DXGI_FORMAT_R8G8B8A8_SINT:
        case DXGI_FORMAT_R16G16_TYPELESS:
        case DXGI_FORMAT_R16G16_FLOAT:
        case DXGI_FORMAT_R16G16_UNORM:
        case DXGI_FORMAT_R16G16_UINT:
        case DXGI_FORMAT_R16G16_SNORM:
        case DXGI_FORMAT_R16G16_SINT:
        case DXGI_FORMAT_R32_FLOAT:
        case DXGI_FORMAT_R32_UINT:
        case DXGI_FORMAT_R32_SINT:
        case DXGI_FORMAT_B8G8R8A8_UNORM:
        case DXGI_FORMAT_B8G8R8X8_UNORM:
        case DXGI_FORMAT_B8G8R8A8_TYPELESS:
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
        case DXGI_FORMAT_B8G8R8X8_TYPELESS:
        case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:
            return 4;
        case DXGI_FORMAT_R8G8_TYPELESS:
        case DXGI_FORMAT_R8G8_UNORM:
        case DXGI_FORMAT_R8G8_UINT:
        case DXGI_FORMAT_R8G8_SNORM:
        case DXGI_FORMAT_R8G8_SINT:
        case DXGI_FORMAT_R16_FLOAT:
        case DXGI_FORMAT_R16_UNORM:
        case DXGI_FORMAT_R16_UINT:
        case DXGI_FORMAT_R16_SNORM:
        case DXGI_FORMAT_R16_SINT:
        case DXGI_FORMAT_B5G6R5_UNORM:
        case DXGI_FORMAT_B5G5R5A1_UNORM:
        case DXGI_FORMAT_B4G4R4A4_UNORM:
            return 2;
        case DXGI_FORMAT_R8_TYPELESS:
        case DXGI_FORMAT_R8_UNORM:
        case DXGI_FORMAT_R8_UINT:
        case DXGI_FORMAT_R8_SNORM:
        case DXGI_FORMAT_R8_SINT:
        case DXGI_FORMAT_A8_UNORM:
            return 1;
        default:
            // 压缩格式（BC*）、深度模板格式与 typeless 深度格式都落到这里
            return 0;
        }
    }

    //--------------------------------------------------------------------------

    uint32_t D3D11Mapping::getBytesPerBlock(DXGI_FORMAT format)
    {
        switch (format)
        {
        case DXGI_FORMAT_BC1_TYPELESS:
        case DXGI_FORMAT_BC1_UNORM:
        case DXGI_FORMAT_BC1_UNORM_SRGB:
        case DXGI_FORMAT_BC4_TYPELESS:
        case DXGI_FORMAT_BC4_UNORM:
        case DXGI_FORMAT_BC4_SNORM:
            return 8;
        case DXGI_FORMAT_BC2_TYPELESS:
        case DXGI_FORMAT_BC2_UNORM:
        case DXGI_FORMAT_BC2_UNORM_SRGB:
        case DXGI_FORMAT_BC3_TYPELESS:
        case DXGI_FORMAT_BC3_UNORM:
        case DXGI_FORMAT_BC3_UNORM_SRGB:
        case DXGI_FORMAT_BC5_TYPELESS:
        case DXGI_FORMAT_BC5_UNORM:
        case DXGI_FORMAT_BC5_SNORM:
        case DXGI_FORMAT_BC6H_TYPELESS:
        case DXGI_FORMAT_BC6H_UF16:
        case DXGI_FORMAT_BC6H_SF16:
        case DXGI_FORMAT_BC7_TYPELESS:
        case DXGI_FORMAT_BC7_UNORM:
        case DXGI_FORMAT_BC7_UNORM_SRGB:
            return 16;
        default:
            return 0;
        }
    }

    //--------------------------------------------------------------------------

    UINT D3D11Mapping::getBindFlags(uint32_t gpuAccess)
    {
        UINT dst = 0;

        if ((gpuAccess & kGPUShaderResource) != 0)
        {
            dst |= D3D11_BIND_SHADER_RESOURCE;
        }

        if ((gpuAccess & kGPUUnorderedAccess) != 0)
        {
            dst |= D3D11_BIND_UNORDERED_ACCESS;
        }

        // kGPUIndirectArgs 在 D3D11 里是 MiscFlag 而非 BindFlag，见 getBufferMiscFlags

        return dst;
    }

    //--------------------------------------------------------------------------

    UINT D3D11Mapping::getBufferMiscFlags(StructuredBufferKind kind, uint32_t gpuAccess)
    {
        UINT dst = 0;

        switch (kind)
        {
        case StructuredBufferKind::kStructured:
            dst |= D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
            break;
        case StructuredBufferKind::kByteAddress:
            dst |= D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
            break;
        case StructuredBufferKind::kTyped:
            break;
        }

        if ((gpuAccess & kGPUIndirectArgs) != 0)
        {
            dst |= D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS;
        }

        return dst;
    }

    //--------------------------------------------------------------------------

    D3D11_TEXTURE1D_DESC D3D11Mapping::get(const PixelBuffer1DDesc &src)
    {
        D3D11_TEXTURE1D_DESC dst;
        memset(&dst, 0, sizeof(dst));
        
        dst.Width = src.width;          // 设置纹理宽度
        dst.MipLevels = src.mipmaps;    // 设置 Mipmap 层数
        dst.ArraySize = src.arraySize;  // 设置纹理数组大小
        dst.Format = get(src.format);   // 设置纹理格式
        
        return dst;
    }

    //--------------------------------------------------------------------------

    D3D11_TEXTURE2D_DESC D3D11Mapping::get(const PixelBuffer2DDesc &src)
    {
        D3D11_TEXTURE2D_DESC dst;
        memset(&dst, 0, sizeof(dst));
        
        dst.Width = src.width;          // 设置纹理宽度
        dst.Height = src.height;        // 设置纹理高度
        dst.MipLevels = src.mipmaps;    // 设置 Mipmap 层数
        dst.ArraySize = src.arraySize;  // 设置纹理数组大小
        dst.Format = get(src.format);   // 设置纹理格式
        dst.SampleDesc.Count = src.sampleDesc.Count;        // 设置多重采样数量
        dst.SampleDesc.Quality = src.sampleDesc.Quality;    // 设置多重采样质量
        
        return dst;
    }

    //--------------------------------------------------------------------------

    D3D11_TEXTURE3D_DESC D3D11Mapping::get(const PixelBuffer3DDesc &src)
    {
        D3D11_TEXTURE3D_DESC dst;
        memset(&dst, 0, sizeof(dst));

        dst.Width = src.width;          // 设置纹理宽度
        dst.Height = src.height;        // 设置纹理高度
        dst.Depth = src.depth;          // 设置纹理深度
        dst.MipLevels = src.mipmaps;    // 设置 Mipmap 层数
        dst.Format = get(src.format);   // 设置纹理格式

        // D3D11_TEXTURE3D_DESC 没有 ArraySize 和 SampleDesc，
        // 因为 D3D11 的 3D 纹理不支持数组和 MSAA

        return dst;
    }

    //--------------------------------------------------------------------------

    D3D_SRV_DIMENSION D3D11Mapping::get(TEXTURE_TYPE texType)
    {
        D3D_SRV_DIMENSION dim = D3D_SRV_DIMENSION_UNKNOWN;

        switch (texType)
        {
        case TEXTURE_TYPE::TT_1D:
            dim = D3D11_SRV_DIMENSION_TEXTURE1D;
            break;
        case TEXTURE_TYPE::TT_2D:
            dim = D3D11_SRV_DIMENSION_TEXTURE2D;
            break;
        case TEXTURE_TYPE::TT_2D_ARRAY:
            dim = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
            break;
        case TEXTURE_TYPE::TT_3D:
            dim = D3D11_SRV_DIMENSION_TEXTURE3D;
            break;
        case TEXTURE_TYPE::TT_CUBE:
            dim = D3D11_SRV_DIMENSION_TEXTURECUBE;
            break;
        case TEXTURE_TYPE::TT_CUBE_ARRAY:
            dim = D3D11_SRV_DIMENSION_TEXTURECUBEARRAY;
            break;
        }

        return dim;
    }

    //--------------------------------------------------------------------------

    TEXTURE_TYPE D3D11Mapping::get(D3D_SRV_DIMENSION srvDim)
    {
        TEXTURE_TYPE texType = TEXTURE_TYPE::TT_2D;

        switch (srvDim)
        {
        case D3D11_SRV_DIMENSION_TEXTURE1D:
            texType = TEXTURE_TYPE::TT_1D;
            break;
        case D3D11_SRV_DIMENSION_TEXTURE1DARRAY:
            break;
        case D3D11_SRV_DIMENSION_TEXTURE2D:
            texType = TEXTURE_TYPE::TT_2D;
            break;
        case D3D11_SRV_DIMENSION_TEXTURE2DARRAY:
            texType = TEXTURE_TYPE::TT_2D_ARRAY;
            break;
        case D3D11_SRV_DIMENSION_TEXTURE2DMS:
            break;
        case D3D11_SRV_DIMENSION_TEXTURE2DMSARRAY:
            break;
        case D3D11_SRV_DIMENSION_TEXTURE3D:
            texType = TEXTURE_TYPE::TT_3D;
            break;
        case D3D11_SRV_DIMENSION_TEXTURECUBE:
            texType = TEXTURE_TYPE::TT_CUBE;
            break;
        case D3D11_SRV_DIMENSION_TEXTURECUBEARRAY:
            texType = TEXTURE_TYPE::TT_CUBE_ARRAY;
            break;
        }

        return texType;
    }

    //--------------------------------------------------------------------------

    D3D11_BLEND D3D11Mapping::get(BlendFactor factor)
    {
        D3D11_BLEND d3dFactor = D3D11_BLEND_ONE;

        switch (factor)
        {
        case BlendFactor::kOne:  /// 1.0
            d3dFactor = D3D11_BLEND_ONE;
            break;
        case BlendFactor::kZero:    /// 0.0
            d3dFactor = D3D11_BLEND_ZERO;
            break;
        case BlendFactor::kDstColor:    /// C_dst
            d3dFactor = D3D11_BLEND_DEST_COLOR;
            break;
        case BlendFactor::kSrcColor:    /// C_src
            d3dFactor = D3D11_BLEND_SRC_COLOR;
            break;
        case BlendFactor::kOneMinusDstColor:    /// 1 - C_dst
            d3dFactor = D3D11_BLEND_INV_DEST_COLOR;
            break;
        case BlendFactor::kOneMinusSrcColor:    /// 1 - C_src
            d3dFactor = D3D11_BLEND_INV_SRC_COLOR;
            break;
        case BlendFactor::kDstAlpha:    /// A_dst
            d3dFactor = D3D11_BLEND_DEST_ALPHA;
            break;
        case BlendFactor::kSrcAlpha:    /// A_src
            d3dFactor = D3D11_BLEND_SRC_ALPHA;
            break;
        case BlendFactor::kOneMinusDstAlpha:    /// 1 - A_dst
            d3dFactor = D3D11_BLEND_INV_DEST_ALPHA;
            break;
        case BlendFactor::kOneMinusSrcAlpha:    /// 1 - A_src
            d3dFactor = D3D11_BLEND_INV_SRC_ALPHA;
            break;
        case BlendFactor::kSrcAlphaSaturate:    /// min(A_src, 1 - A_dst)
            d3dFactor = D3D11_BLEND_SRC_ALPHA_SAT;
            break;
        case BlendFactor::kBlendConstant:       /// C_const
            d3dFactor = D3D11_BLEND_BLEND_FACTOR;
            break;
        case BlendFactor::kOneMinusBlendConstant:   /// 1 - C_const
            d3dFactor = D3D11_BLEND_INV_BLEND_FACTOR;
            break;
        case BlendFactor::kSrc1Color:           /// C_src1
            d3dFactor = D3D11_BLEND_SRC1_COLOR;
            break;
        case BlendFactor::kOneMinusSrc1Color:   /// 1 - C_src1
            d3dFactor = D3D11_BLEND_INV_SRC1_COLOR;
            break;
        case BlendFactor::kSrc1Alpha:           /// A_src1
            d3dFactor = D3D11_BLEND_SRC1_ALPHA;
            break;
        case BlendFactor::kOneMinusSrc1Alpha:   /// 1 - A_src1
            d3dFactor = D3D11_BLEND_INV_SRC1_ALPHA;
            break;
        }
        
        return d3dFactor;
    }

    //--------------------------------------------------------------------------

    D3D11_BLEND D3D11Mapping::getAlphaBlend(BlendFactor factor)
    {
        // D3D11 的 Alpha 因子不接受 *_COLOR，其它 API 把颜色因子用在 Alpha 上时取的就是它的 Alpha 分量
        switch (factor)
        {
        case BlendFactor::kSrcColor:            return D3D11_BLEND_SRC_ALPHA;
        case BlendFactor::kOneMinusSrcColor:    return D3D11_BLEND_INV_SRC_ALPHA;
        case BlendFactor::kDstColor:            return D3D11_BLEND_DEST_ALPHA;
        case BlendFactor::kOneMinusDstColor:    return D3D11_BLEND_INV_DEST_ALPHA;
        case BlendFactor::kSrc1Color:           return D3D11_BLEND_SRC1_ALPHA;
        case BlendFactor::kOneMinusSrc1Color:   return D3D11_BLEND_INV_SRC1_ALPHA;
        default:                                return get(factor);
        }
    }

    //--------------------------------------------------------------------------

    D3D11_BLEND_OP D3D11Mapping::get(BlendOperation op)
    {
        D3D11_BLEND_OP d3dOp = D3D11_BLEND_OP_ADD;

        switch (op)
        {
        case BlendOperation::kAdd:  /// C_result = C_src * F_src + C_dst * F_dst
            d3dOp = D3D11_BLEND_OP_ADD;
            break;
        case BlendOperation::kSubtract: /// C_result = C_src * F_src - C_dst * F_dst
            d3dOp = D3D11_BLEND_OP_SUBTRACT;
            break;
        case BlendOperation::kReverseSubtract:  /// C_result = C_dst * F_dst - C_src * F_src
            d3dOp = D3D11_BLEND_OP_REV_SUBTRACT;
            break;
        case BlendOperation::kMin:  ///
            d3dOp = D3D11_BLEND_OP_MIN;
            break;
        case BlendOperation::kMax:
            d3dOp = D3D11_BLEND_OP_MAX;
            break;
        }
        
        return d3dOp;
    }
    
    //--------------------------------------------------------------------------

    uint8_t D3D11Mapping::get(BlendColorWriteMask mask)
    {
        uint8_t d3dMask = 0;

        if (mask & kWriteMaskRed)
        {
            d3dMask |= D3D11_COLOR_WRITE_ENABLE_RED;
        }
        if (mask & kWriteMaskGreen)
        {
            d3dMask |= D3D11_COLOR_WRITE_ENABLE_GREEN;
        }
        if (mask & kWriteMaskBlue)
        {
            d3dMask |= D3D11_COLOR_WRITE_ENABLE_BLUE;
        }
        if (mask & kWriteMaskAlpha)
        {
            d3dMask |= D3D11_COLOR_WRITE_ENABLE_ALPHA;
        }
        
        return d3dMask;
    }

    //--------------------------------------------------------------------------

    D3D11_COMPARISON_FUNC D3D11Mapping::get(CompareFunction func)
    {
        D3D11_COMPARISON_FUNC d3dFunc = D3D11_COMPARISON_ALWAYS;

        switch (func)
        {
        case CompareFunction::kAlwaysFail:
            d3dFunc = D3D11_COMPARISON_NEVER;
            break;
        case CompareFunction::kAlwaysPass:
            d3dFunc = D3D11_COMPARISON_ALWAYS;
            break;
        case CompareFunction::kLess:
            d3dFunc = D3D11_COMPARISON_LESS;
            break;
        case CompareFunction::kLessEqual:
            d3dFunc = D3D11_COMPARISON_LESS_EQUAL;
            break;
        case CompareFunction::kEqual:
            d3dFunc = D3D11_COMPARISON_EQUAL;
            break;
        case CompareFunction::kNotEqual:
            d3dFunc = D3D11_COMPARISON_NOT_EQUAL;
            break;
        case CompareFunction::kGreaterEqual:
            d3dFunc = D3D11_COMPARISON_GREATER_EQUAL;
            break;
        case CompareFunction::kGreater:
            d3dFunc = D3D11_COMPARISON_GREATER;
            break;
        }
        
        return d3dFunc;
    }

    //--------------------------------------------------------------------------

    D3D11_STENCIL_OP D3D11Mapping::get(StencilOp op)
    {
        D3D11_STENCIL_OP d3dOp = D3D11_STENCIL_OP_KEEP;

        switch (op)
        {
        case StencilOp::kKeep:  /**< 保持现有的模板值 */
            d3dOp = D3D11_STENCIL_OP_KEEP;
            break;
        case StencilOp::kZero:  /**< 将模板值置为0 */
            d3dOp = D3D11_STENCIL_OP_ZERO;
            break;
        case StencilOp::kReplace:   /**< 将模板值设置为用 HWDepthStencilState::setStencilRef 函数设置的 ref 值*/
            d3dOp = D3D11_STENCIL_OP_REPLACE;
            break;
        case StencilOp::kInc:   /**< 如果模板值不是最大值就将模板值+1 */
            d3dOp = D3D11_STENCIL_OP_INCR_SAT;
            break;
        case StencilOp::kIncWrap:   /**< 与 INCR 一样将模板值+1，如果模板值已经是最大值则设为0 */
            d3dOp = D3D11_STENCIL_OP_INCR;
            break;
        case StencilOp::kDec:   /**< 如果模板值不是最小值就将模板值-1 */
            d3dOp = D3D11_STENCIL_OP_DECR_SAT;
            break;
        case StencilOp::kDecWrap:   /**< 与 DECR 一样将模板值-1，如果模板值已经是最小值则设为最大值 */
            d3dOp = D3D11_STENCIL_OP_DECR;
            break;
        case StencilOp::kInvert:    /**< 把模板值按位取反 */
            d3dOp = D3D11_STENCIL_OP_INVERT;
            break;
        }
        return d3dOp;
    }
    
    //--------------------------------------------------------------------------

    D3D11_FILL_MODE D3D11Mapping::get(PolygonMode mode)
    {
        D3D11_FILL_MODE d3dMode = D3D11_FILL_SOLID;
        
        switch (mode)
        {
        case PolygonMode::kNone:
            break;
        case PolygonMode::kPoint:
            break;
        case PolygonMode::kWireframe:
            d3dMode = D3D11_FILL_WIREFRAME;
            break;
        case PolygonMode::kSolid:
            d3dMode = D3D11_FILL_SOLID;
            break;
        }
        
        return d3dMode;
    }

    //--------------------------------------------------------------------------

    D3D11_CULL_MODE D3D11Mapping::get(CullingMode mode)
    {
        D3D11_CULL_MODE d3dMode = D3D11_CULL_BACK;

        switch (mode)
        {
        case CullingMode::kNone:
            d3dMode = D3D11_CULL_NONE;
            break;
        case CullingMode::kFront:
            d3dMode = D3D11_CULL_FRONT;
            break;
        case CullingMode::kBack:
            d3dMode = D3D11_CULL_BACK;
            break;
        }
        
        return d3dMode;
    }
    
    //--------------------------------------------------------------------------

    D3D11_TEXTURE_ADDRESS_MODE D3D11Mapping::get(TextureAddressMode mode)
    {
        D3D11_TEXTURE_ADDRESS_MODE d3dMode = D3D11_TEXTURE_ADDRESS_WRAP;

        switch (mode)
        {
        case TextureAddressMode::kWrap:
            d3dMode = D3D11_TEXTURE_ADDRESS_WRAP;
            break;
        case TextureAddressMode::kMirror:
            d3dMode = D3D11_TEXTURE_ADDRESS_MIRROR;
            break;
        case TextureAddressMode::kClamp:
            d3dMode = D3D11_TEXTURE_ADDRESS_CLAMP;
            break;
        case TextureAddressMode::kBorder:
            d3dMode = D3D11_TEXTURE_ADDRESS_BORDER;
            break;
        case TextureAddressMode::kMirrorOnce:
            d3dMode = D3D11_TEXTURE_ADDRESS_MIRROR_ONCE;
            break;
        }

        return d3dMode;
    }
    
    //--------------------------------------------------------------------------

    D3D11_FILTER D3D11Mapping::get(FilterOptions min, FilterOptions mag, FilterOptions mip,
        bool comparison, SamplerReductionMode reduction)
    {
        if (min == FilterOptions::kAnisotropic
            || mag == FilterOptions::kAnisotropic
            || mip == FilterOptions::kAnisotropic)
        {
            if (comparison)
            {
                return D3D11_FILTER_COMPARISON_ANISOTROPIC;
            }
            if (reduction == SamplerReductionMode::kMin)
            {
                return D3D11_FILTER_MINIMUM_ANISOTROPIC;
            }
            if (reduction == SamplerReductionMode::kMax)
            {
                return D3D11_FILTER_MAXIMUM_ANISOTROPIC;
            }
            return D3D11_FILTER_ANISOTROPIC;
        }

        const uint32_t filterBits = ((min == FilterOptions::kLinear) ? 4u : 0u)
            | ((mag == FilterOptions::kLinear) ? 2u : 0u)
            | ((mip == FilterOptions::kLinear) ? 1u : 0u);

        if (comparison)
        {
            static const D3D11_FILTER kComparisonTable[8] =
            {
                D3D11_FILTER_COMPARISON_MIN_MAG_MIP_POINT,
                D3D11_FILTER_COMPARISON_MIN_MAG_POINT_MIP_LINEAR,
                D3D11_FILTER_COMPARISON_MIN_POINT_MAG_LINEAR_MIP_POINT,
                D3D11_FILTER_COMPARISON_MIN_POINT_MAG_MIP_LINEAR,
                D3D11_FILTER_COMPARISON_MIN_LINEAR_MAG_MIP_POINT,
                D3D11_FILTER_COMPARISON_MIN_LINEAR_MAG_POINT_MIP_LINEAR,
                D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT,
                D3D11_FILTER_COMPARISON_MIN_MAG_MIP_LINEAR,
            };
            return kComparisonTable[filterBits];
        }

        if (reduction == SamplerReductionMode::kMin)
        {
            static const D3D11_FILTER kMinimumTable[8] =
            {
                D3D11_FILTER_MINIMUM_MIN_MAG_MIP_POINT,
                D3D11_FILTER_MINIMUM_MIN_MAG_POINT_MIP_LINEAR,
                D3D11_FILTER_MINIMUM_MIN_POINT_MAG_LINEAR_MIP_POINT,
                D3D11_FILTER_MINIMUM_MIN_POINT_MAG_MIP_LINEAR,
                D3D11_FILTER_MINIMUM_MIN_LINEAR_MAG_MIP_POINT,
                D3D11_FILTER_MINIMUM_MIN_LINEAR_MAG_POINT_MIP_LINEAR,
                D3D11_FILTER_MINIMUM_MIN_MAG_LINEAR_MIP_POINT,
                D3D11_FILTER_MINIMUM_MIN_MAG_MIP_LINEAR,
            };
            return kMinimumTable[filterBits];
        }

        if (reduction == SamplerReductionMode::kMax)
        {
            static const D3D11_FILTER kMaximumTable[8] =
            {
                D3D11_FILTER_MAXIMUM_MIN_MAG_MIP_POINT,
                D3D11_FILTER_MAXIMUM_MIN_MAG_POINT_MIP_LINEAR,
                D3D11_FILTER_MAXIMUM_MIN_POINT_MAG_LINEAR_MIP_POINT,
                D3D11_FILTER_MAXIMUM_MIN_POINT_MAG_MIP_LINEAR,
                D3D11_FILTER_MAXIMUM_MIN_LINEAR_MAG_MIP_POINT,
                D3D11_FILTER_MAXIMUM_MIN_LINEAR_MAG_POINT_MIP_LINEAR,
                D3D11_FILTER_MAXIMUM_MIN_MAG_LINEAR_MIP_POINT,
                D3D11_FILTER_MAXIMUM_MIN_MAG_MIP_LINEAR,
            };
            return kMaximumTable[filterBits];
        }

        static const D3D11_FILTER kStandardTable[8] =
        {
            D3D11_FILTER_MIN_MAG_MIP_POINT,
            D3D11_FILTER_MIN_MAG_POINT_MIP_LINEAR,
            D3D11_FILTER_MIN_POINT_MAG_LINEAR_MIP_POINT,
            D3D11_FILTER_MIN_POINT_MAG_MIP_LINEAR,
            D3D11_FILTER_MIN_LINEAR_MAG_MIP_POINT,
            D3D11_FILTER_MIN_LINEAR_MAG_POINT_MIP_LINEAR,
            D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT,
            D3D11_FILTER_MIN_MAG_MIP_LINEAR,
        };
        return kStandardTable[filterBits];
    }
    
    //--------------------------------------------------------------------------

    const char *D3D11Mapping::get(VertexAttribute::Semantic semantic)
    {
        switch (semantic)
        {
        case VertexAttribute::Semantic::E_VAS_POSITION:
            return POSITION;
            break;
        case VertexAttribute::Semantic::E_VAS_BLENDWEIGHT:
            return BLENDWEIGHT;
            break;
        case VertexAttribute::Semantic::E_VAS_BLENDINDICES:
            return BLENDINDICES;
            break;
        case VertexAttribute::Semantic::E_VAS_NORMAL:
            return NORMAL;
            break;
        case VertexAttribute::Semantic::E_VAS_DIFFUSE:
        case VertexAttribute::Semantic::E_VAS_SPECULAR:
            return COLOR;
            break;
        case VertexAttribute::Semantic::E_VAS_TEXCOORD:
            return TEXCOORD;
            break;
        case VertexAttribute::Semantic::E_VAS_TANGENT:
            return TANGENT;
            break;
        case VertexAttribute::Semantic::E_VAS_BINORMAL:
            return BINORMAL;
            break;
        }

        return nullptr;
    }
    
    //--------------------------------------------------------------------------

    DXGI_FORMAT D3D11Mapping::get(VertexAttribute::Type type)
    {
        DXGI_FORMAT d3dformat = DXGI_FORMAT_R32G32B32_FLOAT;

        switch (type)
        {
        case VertexAttribute::Type::E_VAT_COLOR:
            d3dformat = DXGI_FORMAT_R32G32B32A32_FLOAT;
            break;
        case VertexAttribute::Type::E_VAT_FLOAT1:
            d3dformat = DXGI_FORMAT_R32_FLOAT;
            break;
        case VertexAttribute::Type::E_VAT_FLOAT2:
            d3dformat = DXGI_FORMAT_R32G32_FLOAT;
            break;
        case VertexAttribute::Type::E_VAT_FLOAT3:
            d3dformat = DXGI_FORMAT_R32G32B32_FLOAT;
            break;
        case VertexAttribute::Type::E_VAT_FLOAT4:
            d3dformat = DXGI_FORMAT_R32G32B32A32_FLOAT;
            break;
        case VertexAttribute::Type::E_VAT_SHORT2:
            d3dformat = DXGI_FORMAT_R16G16_SINT;
            break;
        case VertexAttribute::Type::E_VAT_SHORT4:
            d3dformat = DXGI_FORMAT_R16G16B16A16_SINT;
            break;
        case VertexAttribute::Type::E_VAT_UBYTE4:
            d3dformat = DXGI_FORMAT_R8G8B8A8_UINT;
            break;
        case VertexAttribute::Type::E_VAT_UBYTE4_NORM:
            d3dformat = DXGI_FORMAT_R8G8B8A8_UNORM;
            break;
        case VertexAttribute::Type::E_VAT_BYTE4:
            d3dformat = DXGI_FORMAT_R8G8B8A8_SINT;
            break;
        case VertexAttribute::Type::E_VAT_BYTE4_NORM:
            d3dformat = DXGI_FORMAT_R8G8B8A8_SNORM;
            break;
        }

        return d3dformat;
    }
    
    //--------------------------------------------------------------------------

    TResult D3D11Mapping::get(Usage usage, uint32_t mode, D3D11_USAGE &d3dUsage, uint32_t &d3dAccessFlag)
    {
        TResult ret = T3D_OK;

        do 
        {
            switch (usage)
            {
            case Usage::kImmutable:
                {
                    // kCPURead 只是「引擎允许把这块数据读回」的许可，读回走内部
                    // staging 中转，资源本身仍然是 IMMUTABLE 且不带原生 CPU 访问位
                    if ((mode & ~(uint32_t)CPUAccessMode::kCPURead) != 0)
                    {
                        ret = T3D_ERR_INVALID_PARAM;
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Usage is kImmutable, so access mode must be kCPUNone or kCPURead !");
                    }
                    else
                    {
                        d3dUsage = D3D11_USAGE_IMMUTABLE;
                        d3dAccessFlag = 0;
                    }
                }
                break;
            case Usage::kStatic:
                {
                    // DEFAULT 资源的 CPUAccessFlags 必须为 0：CPU 写走
                    // UpdateSubresource，CPU 读走 map / unmap 的 staging 中转
                    d3dUsage = D3D11_USAGE_DEFAULT;
                    d3dAccessFlag = 0;
                }
                break;
            case Usage::kDynamic:
                {
                    if (mode == CPUAccessMode::kCPUNone)
                    {
                        // CPU不读也不写，这里建议使用STATIC性能更好
                        d3dUsage = D3D11_USAGE_DEFAULT;
                        d3dAccessFlag = 0;
                        T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER, "Usage is kDynamic, but CPU access mode is kCPUNone. Here suggests kStatic instead of kDynamic !");
                    }
                    else if (mode == CPUAccessMode::kCPUWrite)
                    {
                        // CPU写，GPU读
                        d3dUsage = D3D11_USAGE_DYNAMIC;
                        d3dAccessFlag = D3D11_CPU_ACCESS_WRITE;
                    }
                    else
                    {
                        // DYNAMIC 资源不能 Map 读。要读回请用 kStatic|kCPURead 或 kCopy
                        ret = T3D_ERR_INVALID_PARAM;
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Usage is kDynamic, so access mode must be kCPUNone or kCPUWrite ! "
                            "Use Usage::kStatic with kCPURead for readback instead !");
                    }
                }
                break;
            case Usage::kCopy:
                {
                    // 引擎内部读回 staging 走这条，不能绑管线
                    if (mode == CPUAccessMode::kCPUNone)
                    {
                        ret = T3D_ERR_INVALID_PARAM;
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Usage is kCopy, so access mode must contain kCPURead or kCPUWrite !");
                    }
                    else
                    {
                        d3dUsage = D3D11_USAGE_STAGING;
                        d3dAccessFlag = get(mode);
                    }
                }
                break;
            default:
                {
                    ret = T3D_ERR_INVALID_PARAM;
                }
                break;
            }
        } while (false);

        return ret;
    }
    
    //--------------------------------------------------------------------------
    
    DXGI_FORMAT D3D11Mapping::get(IndexType idxType)
    {
        DXGI_FORMAT d3dFormat;

        switch (idxType)
        {
        case IndexType::E_IT_16BITS:
            d3dFormat = DXGI_FORMAT_R16_UINT;
            break;
        case IndexType::E_IT_32BITS:
            d3dFormat = DXGI_FORMAT_R32_UINT;
            break;
        default:
            d3dFormat = DXGI_FORMAT_R16_UINT;
            break;
        }

        return d3dFormat;
    }
        
    //--------------------------------------------------------------------------

    D3D11_PRIMITIVE_TOPOLOGY D3D11Mapping::get(PrimitiveType primitive)
    {
        D3D11_PRIMITIVE_TOPOLOGY d3dPrimitive;

        switch (primitive)
        {
        case PrimitiveType::kPointList:
            d3dPrimitive = D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;
            break;
        case PrimitiveType::kLineList:
            d3dPrimitive = D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
            break;
        case PrimitiveType::kLineStrip:
            d3dPrimitive = D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
            break;
        case PrimitiveType::kTriangleList:
            d3dPrimitive = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
            break;
        case PrimitiveType::kTriangleStrip:
            d3dPrimitive = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
            break;
        default:
            d3dPrimitive = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
            break;
        }

        return d3dPrimitive;
    }
    
    //--------------------------------------------------------------------------

    ShaderConstantParam::DATA_TYPE D3D11Mapping::get(D3D_SHADER_VARIABLE_TYPE d3dType, uint32_t rows, uint32_t cols, uint32_t numOfElements)
    {
        ShaderConstantParam::DATA_TYPE type = ShaderConstantParam::DATA_TYPE::DT_FLOAT;

        switch (d3dType)
        {
        case D3D_SVT_BOOL:
            {
                if (numOfElements > 1)
                {
                    type = ShaderConstantParam::DATA_TYPE::DT_BOOL_ARRAY;
                }
                else
                {
                    type = ShaderConstantParam::DATA_TYPE::DT_BOOL;
                }
            }
            break;
        case D3D_SVT_INT:
            {
                type = ShaderConstantParam::DATA_TYPE::DT_INTEGER;
                if (numOfElements > 1)
                {
                    type = ShaderConstantParam::DATA_TYPE::DT_INTEGER_ARRAY;
                }
            }
            break;
        case D3D_SVT_FLOAT:
            {
                type = ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                if (rows == 4 && cols == 4)
                {
                    if (numOfElements > 1)
                    {
                        // Matrix4Array
                        type = ShaderConstantParam::DATA_TYPE::DT_MATRIX4_ARRAY;
                    }
                    else
                    {
                        // Matrix4
                        type = ShaderConstantParam::DATA_TYPE::DT_MATRIX4;
                    }
                }
                else if (rows == 4 && cols == 1 || rows == 1 && cols == 4)
                {
                    if (numOfElements > 1)
                    {
                        // Vector4Array
                        type = ShaderConstantParam::DATA_TYPE::DT_VECTOR4_ARRAY;
                    }
                    else
                    {
                        // Vector4
                        type = ShaderConstantParam::DATA_TYPE::DT_VECTOR4;
                    }
                }
                else
                {
                    if (numOfElements > 1)
                    {
                        type = ShaderConstantParam::DATA_TYPE::DT_FLOAT_ARRAY;
                    }
                    else
                    {
                        type = ShaderConstantParam::DATA_TYPE::DT_FLOAT;
                    }
                }
            }
            break;
        case D3D_SVT_UINT:
            break;
        case D3D_SVT_UINT8:
            break;
        case D3D_SVT_DOUBLE:
            break;
        case D3D_SVT_INT16:
            break;
        case D3D_SVT_UINT16:
            break;
        case D3D_SVT_FLOAT16:
            break;
        case D3D_SVT_INT64:
            break;
        case D3D_SVT_UINT64:
            break;
        case D3D11_SVT_STRUCTURED_BUFFER:
        case D3D11_SVT_RWSTRUCTURED_BUFFER:
            {
                type = ShaderConstantParam::DATA_TYPE::DT_STRUCT;
            }
            break;
            
        }

        return type;
    }
    
    //--------------------------------------------------------------------------
}


