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


#include "T3DD3D11Context.h"
#include "T3DD3D11RenderWindow.h"
#include "T3DD3D11Error.h"
#include "T3DD3D11RenderBuffer.h"
#include "T3DD3D11Mapping.h"
#include "T3DD3D11RenderState.h"
#include "T3DD3D11Shader.h"
#include "Kernel/T3DAgent.h"

#include <chrono>
#include <cstdio>
#include <dxgi1_5.h>


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    #define TINY3D_CBUFFER_PER_DRAW         "Tiny3DPerDraw"
    #define TINY3D_CBUFFER_PER_DRAW_LEN     13
    #define TINY3D_CBUFFER_PER_FRAME        "Tiny3DPerFrame"
    #define TINY3D_CBUFFER_PER_FRAME_LEN    14

    namespace
    {
        /// 单次读回超过这个大小时用一次性 staging，不进池
        const size_t kStagingMaxPooledBytes = 16u * 1024u * 1024u;
        /// 池里的缓冲容量超过需要的这么多倍时不复用（只对线性缓冲，纹理要求尺寸精确匹配）
        const size_t kStagingMaxReuseRatio = 4;
        /// 入池缓冲的最小容量
        const size_t kStagingMinCapacity = 256;
        /// 闲置超过这么久的 staging 在下一次 Present 时 Release
        const uint64_t kStagingIdleTimeoutMs = 2000;
        /// 闲置 staging 的总量上限，超过时从最久没用的开始 Release
        const size_t kStagingMaxIdleBytes = 32u * 1024u * 1024u;

        uint64_t steadyMilliseconds()
        {
            return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count());
        }

        const char *stagingKindName(uint32_t kind)
        {
            switch (kind)
            {
            case 0: return "buffer";
            case 1: return "staging texture";
            case 2: return "resolve texture";
            default: return "unknown";
            }
        }

        bool isDeviceLostHRESULT(HRESULT hr)
        {
            return hr == DXGI_ERROR_DEVICE_REMOVED
                || hr == DXGI_ERROR_DEVICE_RESET
                || hr == DXGI_ERROR_DEVICE_HUNG
                || hr == DXGI_ERROR_DRIVER_INTERNAL_ERROR;
        }

        void classifyD3D11DeviceRemovedReason(HRESULT reasonHr,
            DeviceLostReason &outReason, const char *&outCodeName, const char *&outDescription)
        {
            switch (reasonHr)
            {
            case S_OK:
                outReason = DeviceLostReason::kNone;
                outCodeName = "S_OK";
                outDescription = "Device is healthy";
                break;
            case DXGI_ERROR_DEVICE_HUNG:
                outReason = DeviceLostReason::kDeviceHung;
                outCodeName = "DXGI_ERROR_DEVICE_HUNG";
                outDescription = "GPU stopped responding to commands (possible TDR timeout or malformed GPU workload)";
                break;
            case DXGI_ERROR_DEVICE_REMOVED:
                outReason = DeviceLostReason::kDeviceRemoved;
                outCodeName = "DXGI_ERROR_DEVICE_REMOVED";
                outDescription = "Video card was physically removed or graphics driver upgrade/reset occurred";
                break;
            case DXGI_ERROR_DEVICE_RESET:
                outReason = DeviceLostReason::kDeviceReset;
                outCodeName = "DXGI_ERROR_DEVICE_RESET";
                outDescription = "Graphics device failed due to badly formed commands and was reset by the driver";
                break;
            case DXGI_ERROR_DRIVER_INTERNAL_ERROR:
                outReason = DeviceLostReason::kDriverInternal;
                outCodeName = "DXGI_ERROR_DRIVER_INTERNAL_ERROR";
                outDescription = "Graphics driver encountered an internal error";
                break;
            case DXGI_ERROR_INVALID_CALL:
                outReason = DeviceLostReason::kInvalidCall;
                outCodeName = "DXGI_ERROR_INVALID_CALL";
                outDescription = "Application provided invalid parameters or state causing device removal";
                break;
            case E_OUTOFMEMORY:
                outReason = DeviceLostReason::kOutOfMemory;
                outCodeName = "E_OUTOFMEMORY";
                outDescription = "Insufficient GPU or system memory";
                break;
            case DXGI_ERROR_ACCESS_DENIED:
                outReason = DeviceLostReason::kUnknown;
                outCodeName = "DXGI_ERROR_ACCESS_DENIED";
                outDescription = "Access to graphics device was denied";
                break;
            default:
                outReason = DeviceLostReason::kUnknown;
                outCodeName = "UNKNOWN_HRESULT";
                outDescription = "Unrecognized D3D11/DXGI device removal HRESULT";
                break;
            }
        }
    }
    
    //--------------------------------------------------------------------------

    D3D11ContextPtr D3D11Context::create()
    {
        D3D11ContextPtr ctx = T3D_NEW D3D11Context();
        if (ctx && T3D_FAILED(ctx->init()))
        {
            ctx = nullptr;
        }
        return ctx;
    }

    //--------------------------------------------------------------------------

    D3D11Context::D3D11Context()
        : mInstance(nullptr)
    {
        
    }

    //--------------------------------------------------------------------------

    D3D11Context::~D3D11Context()
    {
        mCurrentRenderTarget = nullptr;
        for (uint32_t i = 0; i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i)
        {
            mBoundColorBuffers[i] = nullptr;
        }
        mBoundColorBufferCount = 0;
        mBoundMSAASRVs.clear();

        // 没被 unmap 认领的请求直接丢掉，staging 由池子统一 Release
        mPendingReadbacks.clear();
        destroyStagingPool();
        destroyQueries();
        D3D_SAFE_RELEASE(mAnnotation);

        // Unbind all pipeline state to release internal references held by
        // the DeviceContext, then flush to ensure GPU has finished processing.
        if (mD3DDeviceContext != nullptr)
        {
            mD3DDeviceContext->ClearState();
            mD3DDeviceContext->Flush();
        }

        // setRenderTarget 的备份可能还握着 RTV、缓冲、布局和采样器。
        // 要在设备和 blit 资源之前放掉，否则退出时这些对象还活着。
        releaseBackupState();
        clearPSUAVs();

        D3D_SAFE_RELEASE(mBlitVB)
        D3D_SAFE_RELEASE(mBlitSubresourceCB)
        D3D_SAFE_RELEASE(mBlitLayout)
        D3D_SAFE_RELEASE(mBlitVS)
        D3D_SAFE_RELEASE(mBlitPS)
        D3D_SAFE_RELEASE(mBlit2DArrayPS)
        D3D_SAFE_RELEASE(mBlitCubePS)
        D3D_SAFE_RELEASE(mBlitCubeArrayPS)
        D3D_SAFE_RELEASE(mBlitSamplerState)
        D3D_SAFE_RELEASE(mBlitBState)
        D3D_SAFE_RELEASE(mBlitDSState)
        D3D_SAFE_RELEASE(mBlitRState)
        D3D_SAFE_RELEASE(mD3DDeviceContext1)
        D3D_SAFE_RELEASE(mD3DDeviceContext)
        D3D_SAFE_RELEASE(mD3DDevice)

        traceDebugInfo();
        
#if defined (T3D_DEBUG)
        D3D_SAFE_RELEASE(mInfoQueue);
        D3D_SAFE_RELEASE(mDebugDevice);
#endif
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::init()
    {
        TResult ret = T3D_OK;

        do
        {
            HRESULT hr = S_OK;

            // device flags
            UINT flags = 0;
#if defined (T3D_DEBUG)
            flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

            // features level
            const UINT numLevels = 4;
            D3D_FEATURE_LEVEL featureLevels[numLevels] =
            {
                D3D_FEATURE_LEVEL_11_1,
                D3D_FEATURE_LEVEL_11_0,
                D3D_FEATURE_LEVEL_10_1,
                D3D_FEATURE_LEVEL_10_0,
            };

            D3D_FEATURE_LEVEL level;

            hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, flags, 
                featureLevels, numLevels, D3D11_SDK_VERSION, 
                &mD3DDevice, &level, &mD3DDeviceContext);
            if (FAILED(hr))
            {
                ret = T3D_ERR_D3D11_CREATE_FAILED;
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER,
                    "Create ID3D11Device object failed ! DX ERROR [%d]", hr);
                break;
            }

            mFeatureLevel = level;

            D3D_REF_COUNT("D3D11 #1", mD3DDevice);
            D3D_REF_COUNT("D3D11 #2", mD3DDeviceContext);

#if defined (T3D_DEBUG)
            hr = mD3DDevice->QueryInterface(__uuidof(ID3D11Debug), (void **)(&mDebugDevice));
            if (FAILED(hr))
            {
                ret = T3D_ERR_D3D11_CREATE_FAILED;
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER,
                    "Create ID3D11Debug object failed ! DX ERROR [%d]", hr);
                break;
            }

            hr = mD3DDevice->QueryInterface(__uuidof(ID3D11InfoQueue), (void **)(&mInfoQueue));
            if (FAILED(hr))
            {
                mInfoQueue = nullptr;
            }
#endif

            D3D_REF_COUNT("D3D11 #1", mD3DDevice);

            // Win8 起随运行时提供；拿不到时调试分组接口静默空操作
            hr = mD3DDeviceContext->QueryInterface(__uuidof(ID3DUserDefinedAnnotation), (void **)(&mAnnotation));
            if (FAILED(hr))
            {
                mAnnotation = nullptr;
            }

            // Win8 起提供 ID3D11DeviceContext1，用于 *SSetConstantBuffers1 按偏移绑定常量缓冲
            hr = mD3DDeviceContext->QueryInterface(__uuidof(ID3D11DeviceContext1), (void **)(&mD3DDeviceContext1));
            if (FAILED(hr))
            {
                mD3DDeviceContext1 = nullptr;
            }

            fillCapabilities();
            
            // traceDebugInfo("D3D11 D3DObjects trace - After ", __FUNCTION__);
            setupBlitQuad();
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    void D3D11Context::fillCapabilities()
    {
        // FL 11.0 起 compute / UAV / structured buffer / indirect 全部可用；
        // FL 10.x 只有 4 个 UAV 槽的阉割版 CS 4.0，能力位一律不给，让上层走降级路径
        const bool hasFullCompute = (mFeatureLevel >= D3D_FEATURE_LEVEL_11_0);

        mCapabilities.supportsCompute = hasFullCompute;
        mCapabilities.supportsUnorderedAccess = hasFullCompute;
        mCapabilities.supportsStructuredBuffer = hasFullCompute;
        mCapabilities.supportsIndirectDraw = hasFullCompute;
        mCapabilities.supportsIndirectDispatch = hasFullCompute;
        mCapabilities.supportsAppendConsumeBuffer = hasFullCompute;

        // 实例化绘制从 FL 10.0 就有，且 D3D11 的 StartInstanceLocation 一直可以非零
        mCapabilities.supportsInstancing = true;
        mCapabilities.supportsBaseInstance = true;

        // STAGING 资源 + CopyResource + Map(READ) 从 FL 9.1 就有
        mCapabilities.supportsReadback = true;

        // 任意 mip / 层范围的视图与 GS 选层（SV_RenderTargetArrayIndex）从 FL 10.0 就有
        mCapabilities.supportsTextureSubresourceViews = true;
        mCapabilities.supportsLayeredRendering = (mFeatureLevel >= D3D_FEATURE_LEVEL_10_0);

        // D3D11_DSV_READ_ONLY_DEPTH / STENCIL 要 FL 11.0
        mCapabilities.supportsReadOnlyDepthStencil = (mFeatureLevel >= D3D_FEATURE_LEVEL_11_0);

        // 遮挡 / 谓词 / 时间戳 / 管线统计从 FL 10.0 起都是必备功能
        mCapabilities.supportsOcclusionQuery = true;
        mCapabilities.supportsBinaryOcclusionQuery = true;
        mCapabilities.supportsTimestampQuery = true;
        mCapabilities.supportsPipelineStatisticsQuery = true;
        mCapabilities.supportsPredication = true;
        mCapabilities.supportsDebugAnnotations = (mAnnotation != nullptr);

        // SRC1_COLOR 等双源因子从 FL 10.0 起可用
        mCapabilities.supportsDualSourceBlend = (mFeatureLevel >= D3D_FEATURE_LEVEL_10_0);
        // D3D11 FL 10.0+ 支持 8 个同时绑定的颜色渲染目标，FL 9.3 为 4，更低为 1
        const uint32_t d3dMaxRTs = (mFeatureLevel >= D3D_FEATURE_LEVEL_10_0)
            ? D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT
            : ((mFeatureLevel >= D3D_FEATURE_LEVEL_9_3) ? 4u : 1u);
        mCapabilities.maxColorAttachments = std::min<uint32_t>(d3dMaxRTs, T3D_MAX_RENDER_TARGET);
        // PS 写 UAV（OMSetRenderTargetsAndUnorderedAccessViews 带 UAV）与 CS 的 UAV 同属 FL 11.0
        mCapabilities.supportsPixelShaderUnorderedAccess = hasFullCompute;
        // ClearUnorderedAccessView* 与 UAV 一起从 FL 11.0 起可用
        mCapabilities.supportsUnorderedAccessClear = hasFullCompute;

        // D3D11.1 常量缓冲偏移绑定、动态 CB NO_OVERWRITE 与 ClearView 均取决于 WDDM 1.2+ 驱动特性位，不能只看 ID3D11DeviceContext1
        D3D11_FEATURE_DATA_D3D11_OPTIONS d3d11Options {};
        if (SUCCEEDED(mD3DDevice->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &d3d11Options, sizeof(d3d11Options))))
        {
            mCapabilities.supportsConstantBufferOffset = (mD3DDeviceContext1 != nullptr)
                && (d3d11Options.ConstantBufferOffsetting != FALSE);
            mCapabilities.supportsConstantBufferNoOverwrite = (d3d11Options.MapNoOverwriteOnDynamicConstantBuffer != FALSE);
            mCapabilities.supportsClearColorRect = (mD3DDeviceContext1 != nullptr)
                && (d3d11Options.ClearView != FALSE);
        }
        else
        {
            mCapabilities.supportsConstantBufferOffset = false;
            mCapabilities.supportsConstantBufferNoOverwrite = false;
            mCapabilities.supportsClearColorRect = false;
        }
        mCapabilities.constantBufferOffsetAlignment = mCapabilities.supportsConstantBufferOffset ? 256u : 0u;
        // D3D11 恒支持通过 ID3D11Device::GetDeviceRemovedReason 探测设备丢失
        mCapabilities.supportsDeviceLostDetection = true;
        // D3D11 原生使用 [0, 1] 裁剪空间深度，直接支持 Reversed-Z
        mClipDepthZeroToOne = true;
        mCapabilities.supportsReversedZ = true;

        // D3D11.1+ Min / Max 归约采样器需同时满足 FL 11.1 与驱动报告 MinMaxFiltering
        D3D11_FEATURE_DATA_D3D11_OPTIONS1 d3d11Options1 {};
        if (mFeatureLevel >= D3D_FEATURE_LEVEL_11_1
            && SUCCEEDED(mD3DDevice->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS1, &d3d11Options1, sizeof(d3d11Options1))))
        {
            mCapabilities.supportsSamplerMinMax = (d3d11Options1.MinMaxFiltering != FALSE);
        }
        else
        {
            mCapabilities.supportsSamplerMinMax = false;
        }

        if (hasFullCompute)
        {
            // 派发组数与单组线程数是两套上限，THREAD_GROUP_MAX_* 只约束后者
            mCapabilities.maxDispatchGroupCount[0] = D3D11_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION;
            mCapabilities.maxDispatchGroupCount[1] = D3D11_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION;
            mCapabilities.maxDispatchGroupCount[2] = D3D11_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION;
            mCapabilities.maxComputeGroupSize[0] = D3D11_CS_THREAD_GROUP_MAX_X;
            mCapabilities.maxComputeGroupSize[1] = D3D11_CS_THREAD_GROUP_MAX_Y;
            mCapabilities.maxComputeGroupSize[2] = D3D11_CS_THREAD_GROUP_MAX_Z;
            // TGSM 按 32 位寄存器计数，换算成字节
            mCapabilities.maxComputeSharedMemory = D3D11_CS_TGSM_REGISTER_COUNT * sizeof(uint32_t);
            // D3D11.0 只有 8 个 UAV 槽，D3D11.1 才放宽到 64
            mCapabilities.maxUnorderedAccessSlots = (mFeatureLevel >= D3D_FEATURE_LEVEL_11_1)
                ? D3D11_1_UAV_SLOT_COUNT : D3D11_PS_CS_UAV_REGISTER_COUNT;
            mCapabilities.maxImageUnorderedAccessSlots = mCapabilities.maxUnorderedAccessSlots;
            mCapabilities.maxCounterUnorderedAccessSlots = mCapabilities.maxUnorderedAccessSlots;
        }

        for (uint32_t i = 0; i < kPixelFormatCount; ++i)
        {
            mCapabilities.formatSupport[i] = queryFormatSupport(static_cast<PixelFormat>(i), hasFullCompute);
        }
        mCapabilities.logFormatSupport(LOG_TAG_D3D11RENDERER);
    }

    //--------------------------------------------------------------------------

    uint32_t D3D11Context::queryFormatSupport(PixelFormat format, bool hasFullCompute) const
    {
        const DXGI_FORMAT dxgiFormat = D3D11Mapping::get(format);
        if (dxgiFormat == DXGI_FORMAT_UNKNOWN)
        {
            return kFormatSupportNone;
        }

        UINT support = 0;
        if (FAILED(mD3DDevice->CheckFormatSupport(dxgiFormat, &support)))
        {
            return kFormatSupportNone;
        }

        uint32_t result = kFormatSupportNone;

        if (PixelFormatUtil::isDepthFormat(format))
        {
            // 着色器读的是 typeless 资源上的 SRV 格式，D24S8 这类 DSV 格式本身不带采样能力
            if ((support & D3D11_FORMAT_SUPPORT_DEPTH_STENCIL) != 0)
            {
                result |= kFormatSupportDepthStencil;
            }
            if ((support & D3D11_FORMAT_SUPPORT_MULTISAMPLE_RENDERTARGET) != 0)
            {
                result |= kFormatSupportMultisample;
            }

            UINT srvSupport = 0;
            const DXGI_FORMAT srvFormat = D3D11Mapping::getDepthSRVFormat(format);
            if (SUCCEEDED(mD3DDevice->CheckFormatSupport(srvFormat, &srvSupport)))
            {
                if ((srvSupport & (D3D11_FORMAT_SUPPORT_SHADER_LOAD | D3D11_FORMAT_SUPPORT_SHADER_SAMPLE)) != 0)
                {
                    result |= kFormatSupportTexture;
                }
                if ((srvSupport & D3D11_FORMAT_SUPPORT_SHADER_SAMPLE) != 0)
                {
                    result |= kFormatSupportLinearFilter;
                }
            }
            return result;
        }

        if ((support & D3D11_FORMAT_SUPPORT_TEXTURE2D) != 0
            && (support & (D3D11_FORMAT_SUPPORT_SHADER_LOAD | D3D11_FORMAT_SUPPORT_SHADER_SAMPLE)) != 0)
        {
            result |= kFormatSupportTexture;
        }
        // SHADER_SAMPLE 即支持过滤采样，整数格式只有 SHADER_LOAD
        if ((support & D3D11_FORMAT_SUPPORT_SHADER_SAMPLE) != 0)
        {
            result |= kFormatSupportLinearFilter;
        }
        if ((support & D3D11_FORMAT_SUPPORT_RENDER_TARGET) != 0)
        {
            result |= kFormatSupportRenderTarget;
        }
            if ((support & D3D11_FORMAT_SUPPORT_BLENDABLE) != 0)
            {
                result |= kFormatSupportBlend;
            }
            // GenerateMips 要求格式带 MIP_AUTOGEN；没有这一位时不能只凭调用无返回值判成功
            if ((support & D3D11_FORMAT_SUPPORT_MIP_AUTOGEN) != 0)
            {
                result |= kFormatSupportGenerateMips;
            }
        // 渲染纹理开 MSAA 后要 ResolveSubresource 才能被采样，两者缺一不可
        if ((support & D3D11_FORMAT_SUPPORT_MULTISAMPLE_RENDERTARGET) != 0
            && (support & D3D11_FORMAT_SUPPORT_MULTISAMPLE_RESOLVE) != 0)
        {
            result |= kFormatSupportMultisample;
        }
        // 能力位与 supportsUnorderedAccess / supportsStructuredBuffer 保持一致，FL 10.x 不给
        if (hasFullCompute)
        {
            // sRGB 格式的 UAV 走线性视图（资源建成 typeless），能力按线性格式查
            UINT uavSupport = support;
            if (PixelFormatUtil::isSRGB(format))
            {
                uavSupport = 0;
                mD3DDevice->CheckFormatSupport(D3D11Mapping::getUAVFormat(format), &uavSupport);
            }
            if ((uavSupport & D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW) != 0)
            {
                result |= kFormatSupportUnorderedAccess;
            }
            if ((support & D3D11_FORMAT_SUPPORT_BUFFER) != 0
                && (support & D3D11_FORMAT_SUPPORT_SHADER_LOAD) != 0)
            {
                result |= kFormatSupportTypedBuffer;
            }
        }

        return result;
    }

    //--------------------------------------------------------------------------

    void D3D11Context::traceDebugInfo(const String &tag, const String &func)
    {
#if defined (T3D_DEBUG)
        if (!tag.empty() || !func.empty())
        {
            String prefix;
            if (!tag.empty())
            {
                prefix = tag;
            }
            if (!func.empty())
            {
                prefix += func;
            }
            
            T3D_LOG_INFO(LOG_TAG_D3D11RENDERER, prefix.c_str())
        }
        
        mDebugDevice->ReportLiveDeviceObjects(D3D11_RLDO_DETAIL | D3D11_RLDO_IGNORE_INTERNAL);
#endif
    }

    //--------------------------------------------------------------------------

    void D3D11Context::setupBlitQuad()
    {
        BlitVertex vertices[4] =
        {
            { Vector3(-1.0f, 1.0f, 0.5f), Vector2(0.0f, 0.0f) },
            { Vector3(1.0f, 1.0f, 0.5f), Vector2(1.0f, 0.0f) },
            { Vector3(-1.0f, -1.0f, 0.5f), Vector2(0.0f, 1.0f) },
            { Vector3(1.0f, -1.0f, 0.5f), Vector2(1.0f, 1.0f) }
        };

        // 创建顶点缓冲区。用 DYNAMIC 而不是 IMMUTABLE，因为 blitRegion 需要
        // 每次按源矩形改写这 4 个顶点的 UV 才能支持 srcOffset
        D3D11_BUFFER_DESC bd;
        memset(&bd, 0, sizeof(bd));
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.ByteWidth = sizeof(BlitVertex) * 4;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        D3D11_SUBRESOURCE_DATA initData = {};
        initData.pSysMem = vertices;
        HRESULT hr = mD3DDevice->CreateBuffer(&bd, &initData, &mBlitVB);
        T3D_ASSERT(SUCCEEDED(hr));

        // 创建子资源参数常量缓冲（供 2D/2DArray/Cube/CubeArray 采样 shader 选择面、层与 mip）
        D3D11_BUFFER_DESC cbd;
        memset(&cbd, 0, sizeof(cbd));
        cbd.Usage = D3D11_USAGE_DYNAMIC;
        cbd.ByteWidth = 16;
        cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        hr = mD3DDevice->CreateBuffer(&cbd, nullptr, &mBlitSubresourceCB);
        T3D_ASSERT(SUCCEEDED(hr));

        // 编译顶点着色器
        const String vs =
            "struct VS_INPUT\n"
            "{\n"
            "    float3 Pos : POSITION;\n"
            "    float2 Tex : TEXCOORD0;\n"
            "};\n"
            "struct PS_INPUT\n"
            "{\n"
            "    float4 Pos : SV_POSITION;\n"
            "    float2 Tex : TEXCOORD0;\n"
            "};\n"
            "PS_INPUT VS(VS_INPUT input)\n"
            "{\n"
            "    PS_INPUT output;\n"
            "    output.Pos = float4(input.Pos, 1.0f);\n"
            "    output.Tex = input.Tex;\n"
            "    return output;\n"
            "}";

#if defined (T3D_DEBUG)
        UINT shaderCompileFlags = D3DCOMPILE_DEBUG;
#else
        UINT shaderCompileFlags = 0;
#endif
        ID3DBlob *vertexShaderBlob = nullptr;
        ID3DBlob *errorMsgBlob = nullptr;
        hr = D3DCompile(vs.c_str(), vs.length(), "BlitVertexShader.hlsl", nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, "VS", "vs_4_0", shaderCompileFlags, 0, &vertexShaderBlob, &errorMsgBlob);
        T3D_ASSERT(SUCCEEDED(hr));        
        mD3DDevice->CreateVertexShader(vertexShaderBlob->GetBufferPointer(), vertexShaderBlob->GetBufferSize(), nullptr, &mBlitVS);
        D3D_SAFE_RELEASE(errorMsgBlob);

        auto compileBlitPS = [this, shaderCompileFlags](const char *src, const char *name, const char *target, ID3D11PixelShader **outPS)
        {
            ID3DBlob *psBlob = nullptr;
            ID3DBlob *errBlob = nullptr;
            HRESULT compileHr = D3DCompile(src, strlen(src), name, nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
                "PS", target, shaderCompileFlags, 0, &psBlob, &errBlob);
            if (FAILED(compileHr))
            {
                String errText;
                if (errBlob != nullptr)
                {
                    errText.assign(static_cast<const char *>(errBlob->GetBufferPointer()), errBlob->GetBufferSize());
                }
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "setupBlitQuad : failed to compile %s (%s): %s",
                    name, target, errText.c_str());
                D3D_SAFE_RELEASE(errBlob);
                D3D_SAFE_RELEASE(psBlob);
                return false;
            }
            HRESULT createHr = mD3DDevice->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, outPS);
            D3D_SAFE_RELEASE(errBlob);
            D3D_SAFE_RELEASE(psBlob);
            if (FAILED(createHr))
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "setupBlitQuad : failed to create pixel shader %s ! DX ERROR [0x%08lX]",
                    name, static_cast<unsigned long>(createHr));
                return false;
            }
            return true;
        };

        // 2D 采样像素着色器（支持按 gSrcMip 精确采样）
        const char *ps2D =
            "cbuffer BlitSubresourceParams : register(b0)\n"
            "{\n"
            "    uint  gFaceOrSlice;\n"
            "    uint  gCubeIndex;\n"
            "    float gSrcMip;\n"
            "    float gPad;\n"
            "};\n"
            "Texture2D gSrcTexture : register(t0);\n"
            "SamplerState gSampler : register(s0);\n"
            "struct PS_INPUT\n"
            "{\n"
            "    float4 Pos : SV_POSITION;\n"
            "    float2 Tex : TEXCOORD0;\n"
            "};\n"
            "float4 PS(PS_INPUT input) : SV_Target\n"
            "{\n"
            "    return gSrcTexture.SampleLevel(gSampler, input.Tex, gSrcMip);\n"
            "}";
        const bool ok2D = compileBlitPS(ps2D, "BlitPixelShader2D.hlsl", "ps_4_0", &mBlitPS);
        T3D_ASSERT(ok2D);

        // 2DArray 采样像素着色器
        const char *ps2DArray =
            "cbuffer BlitSubresourceParams : register(b0)\n"
            "{\n"
            "    uint  gFaceOrSlice;\n"
            "    uint  gCubeIndex;\n"
            "    float gSrcMip;\n"
            "    float gPad;\n"
            "};\n"
            "Texture2DArray gSrcTexture : register(t0);\n"
            "SamplerState gSampler : register(s0);\n"
            "struct PS_INPUT\n"
            "{\n"
            "    float4 Pos : SV_POSITION;\n"
            "    float2 Tex : TEXCOORD0;\n"
            "};\n"
            "float4 PS(PS_INPUT input) : SV_Target\n"
            "{\n"
            "    return gSrcTexture.SampleLevel(gSampler, float3(input.Tex, float(gFaceOrSlice)), gSrcMip);\n"
            "}";
        const bool ok2DArray = compileBlitPS(ps2DArray, "BlitPixelShader2DArray.hlsl", "ps_4_0", &mBlit2DArrayPS);
        T3D_ASSERT(ok2DArray);

        // Cubemap 采样像素着色器（按 D3D11 标准面朝向把 2D UV 映射为 3D 方向，硬件支持无缝跨面过滤）
        const char *psCube =
            "cbuffer BlitSubresourceParams : register(b0)\n"
            "{\n"
            "    uint  gFaceOrSlice;\n"
            "    uint  gCubeIndex;\n"
            "    float gSrcMip;\n"
            "    float gPad;\n"
            "};\n"
            "TextureCube gSrcTexture : register(t0);\n"
            "SamplerState gSampler : register(s0);\n"
            "struct PS_INPUT\n"
            "{\n"
            "    float4 Pos : SV_POSITION;\n"
            "    float2 Tex : TEXCOORD0;\n"
            "};\n"
            "float3 uvToCubeDir(uint face, float2 uv)\n"
            "{\n"
            "    float a = uv.x * 2.0f - 1.0f;\n"
            "    float b = 1.0f - uv.y * 2.0f;\n"
            "    if (face == 0u) return float3( 1.0f,    b,   -a);\n"
            "    if (face == 1u) return float3(-1.0f,    b,    a);\n"
            "    if (face == 2u) return float3(    a, 1.0f,   -b);\n"
            "    if (face == 3u) return float3(    a,-1.0f,    b);\n"
            "    if (face == 4u) return float3(    a,    b, 1.0f);\n"
            "    return                 float3(   -a,    b,-1.0f);\n"
            "}\n"
            "float4 PS(PS_INPUT input) : SV_Target\n"
            "{\n"
            "    float3 dir = uvToCubeDir(gFaceOrSlice, input.Tex);\n"
            "    return gSrcTexture.SampleLevel(gSampler, dir, gSrcMip);\n"
            "}";
        const bool okCube = compileBlitPS(psCube, "BlitPixelShaderCube.hlsl", "ps_4_0", &mBlitCubePS);
        T3D_ASSERT(okCube);

        // CubemapArray 采样像素着色器（需要 FL 10.1 / ps_4_1）
        if (mFeatureLevel >= D3D_FEATURE_LEVEL_10_1)
        {
            const char *psCubeArray =
                "cbuffer BlitSubresourceParams : register(b0)\n"
                "{\n"
                "    uint  gFaceOrSlice;\n"
                "    uint  gCubeIndex;\n"
                "    float gSrcMip;\n"
                "    float gPad;\n"
                "};\n"
                "TextureCubeArray gSrcTexture : register(t0);\n"
                "SamplerState gSampler : register(s0);\n"
                "struct PS_INPUT\n"
                "{\n"
                "    float4 Pos : SV_POSITION;\n"
                "    float2 Tex : TEXCOORD0;\n"
                "};\n"
                "float3 uvToCubeDir(uint face, float2 uv)\n"
                "{\n"
                "    float a = uv.x * 2.0f - 1.0f;\n"
                "    float b = 1.0f - uv.y * 2.0f;\n"
                "    if (face == 0u) return float3( 1.0f,    b,   -a);\n"
                "    if (face == 1u) return float3(-1.0f,    b,    a);\n"
                "    if (face == 2u) return float3(    a, 1.0f,   -b);\n"
                "    if (face == 3u) return float3(    a,-1.0f,    b);\n"
                "    if (face == 4u) return float3(    a,    b, 1.0f);\n"
                "    return                 float3(   -a,    b,-1.0f);\n"
                "}\n"
                "float4 PS(PS_INPUT input) : SV_Target\n"
                "{\n"
                "    float3 dir = uvToCubeDir(gFaceOrSlice, input.Tex);\n"
                "    return gSrcTexture.SampleLevel(gSampler, float4(dir, float(gCubeIndex)), gSrcMip);\n"
                "}";
            compileBlitPS(psCubeArray, "BlitPixelShaderCubeArray.hlsl", "ps_4_1", &mBlitCubeArrayPS);
        }
        
        // 创建输入布局
        D3D11_INPUT_ELEMENT_DESC layout[] =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D11_APPEND_ALIGNED_ELEMENT, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        hr = mD3DDevice->CreateInputLayout(layout, ARRAYSIZE(layout), vertexShaderBlob->GetBufferPointer(), vertexShaderBlob->GetBufferSize(), &mBlitLayout);
        T3D_ASSERT(SUCCEEDED(hr));
        
        // 创建 sampler state（CLAMP + LINEAR，防止边界渗色）
        D3D11_SAMPLER_DESC sampDesc;
        memset(&sampDesc, 0, sizeof(sampDesc));
        sampDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sampDesc.MinLOD = 0;
        sampDesc.MaxLOD = D3D11_FLOAT32_MAX;
        hr = mD3DDevice->CreateSamplerState(&sampDesc, &mBlitSamplerState);
        T3D_ASSERT(SUCCEEDED(hr));

        // 创建不透明覆盖 blend state（与 CopyResource / glBlitFramebuffer 语义一致，不丢弃或预乘 Alpha）
        D3D11_BLEND_DESC blendDesc = {};
        blendDesc.AlphaToCoverageEnable = FALSE;
        blendDesc.IndependentBlendEnable = FALSE;
        blendDesc.RenderTarget[0].BlendEnable = FALSE;
        blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
        blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_ZERO;
        blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
        blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        hr = mD3DDevice->CreateBlendState(&blendDesc, &mBlitBState);
        T3D_ASSERT(SUCCEEDED(hr));

        // 创建 depth stencil state
        D3D11_DEPTH_STENCIL_DESC dsDesc;
        memset(&dsDesc, 0, sizeof(dsDesc));
        dsDesc.DepthEnable             = FALSE;
        dsDesc.StencilEnable           = FALSE;
        dsDesc.DepthFunc               = D3D11_COMPARISON_LESS;
        dsDesc.DepthWriteMask          = D3D11_DEPTH_WRITE_MASK_ALL;
        dsDesc.BackFace.StencilFailOp  = D3D11_STENCIL_OP_KEEP;
        dsDesc.BackFace.StencilPassOp  = D3D11_STENCIL_OP_KEEP;
        dsDesc.BackFace.StencilFunc    = D3D11_COMPARISON_ALWAYS;
        dsDesc.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
        dsDesc.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
        dsDesc.FrontFace.StencilFunc   = D3D11_COMPARISON_ALWAYS;
        hr = mD3DDevice->CreateDepthStencilState(&dsDesc, &mBlitDSState);
        T3D_ASSERT(SUCCEEDED(hr));

        // 创建 rasterizer state
        D3D11_RASTERIZER_DESC rasterizerDesc;
        memset(&rasterizerDesc, 0, sizeof(rasterizerDesc));
        rasterizerDesc.CullMode = D3D11_CULL_BACK;  // 设置剔除模式为背面剔除
        rasterizerDesc.FillMode = D3D11_FILL_SOLID; // 设置填充模式为实心
        rasterizerDesc.FrontCounterClockwise = FALSE; // 设置正面为顺时针
        rasterizerDesc.DepthBias = 0;
        rasterizerDesc.DepthBiasClamp = 0.0f;
        rasterizerDesc.SlopeScaledDepthBias = 0.0f;
        rasterizerDesc.DepthClipEnable = true; // 启用深度裁剪
        rasterizerDesc.ScissorEnable = false; // 禁用剪裁测试
        rasterizerDesc.MultisampleEnable = false; // 禁用多采样
        rasterizerDesc.AntialiasedLineEnable = false; // 禁用抗锯齿线条
        hr = mD3DDevice->CreateRasterizerState(&rasterizerDesc, &mBlitRState);
        T3D_ASSERT(SUCCEEDED(hr));
        
        D3D_SAFE_RELEASE(vertexShaderBlob);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::checkDeviceLost()
    {
        if (isDeviceLost())
        {
            return T3D_ERR_RENDER_DEVICE_LOST;
        }

        if (mD3DDevice == nullptr)
        {
            return T3D_OK;
        }

        // 设备未带 D3D11_CREATE_DEVICE_SINGLETHREADED，GetDeviceRemovedReason 可安全跨线程调用
        const HRESULT reason = mD3DDevice->GetDeviceRemovedReason();
        if (reason != S_OK)
        {
            handleDeviceError(reason, "ID3D11Device::GetDeviceRemovedReason");
            return T3D_ERR_RENDER_DEVICE_LOST;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    bool D3D11Context::handleDeviceError(HRESULT hr, const char *operation)
    {
        if (SUCCEEDED(hr) && hr == S_OK)
        {
            return false;
        }

        HRESULT removedReason = S_OK;
        if (mD3DDevice != nullptr)
        {
            removedReason = mD3DDevice->GetDeviceRemovedReason();
        }

        if (removedReason == S_OK && !isDeviceLostHRESULT(hr))
        {
            return false;
        }

        const HRESULT effectiveHr = (removedReason != S_OK) ? removedReason : hr;
        DeviceLostReason classified = DeviceLostReason::kUnknown;
        const char *codeName = "UNKNOWN_HRESULT";
        const char *description = "Unknown D3D11 device removal reason";
        classifyD3D11DeviceRemovedReason(effectiveHr, classified, codeName, description);

        char detailBuf[512] {};
        snprintf(detailBuf, sizeof(detailBuf),
            "%s (hr=0x%08lX, GetDeviceRemovedReason=0x%08lX): %s",
            codeName,
            static_cast<unsigned long>(hr),
            static_cast<unsigned long>(removedReason),
            description);

        DeviceLostInfo info;
        info.reason = classified;
        info.nativeCode = static_cast<int64_t>(static_cast<uint32_t>(effectiveHr));
        info.backend = "Direct3D11";
        info.operation = (operation != nullptr) ? operation : "D3D11";
        info.message = detailBuf;

        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER,
            "D3D11 device lost during %s ! %s",
            info.operation.c_str(), info.message.c_str());

        reportDeviceLost(info);
        return true;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::swapBackBuffer(D3D11RenderWindow *renderWindow)
    {
        if (isDeviceLost())
        {
            return T3D_ERR_RENDER_DEVICE_LOST;
        }

        auto lambda = [this](const D3D11RenderWindowPtr &renderWindow)
        {
            if (isDeviceLost())
            {
                return static_cast<TResult>(T3D_ERR_RENDER_DEVICE_LOST);
            }

            TResult ret = T3D_OK;
            do
            {
                if (renderWindow->D3DMSAAColorBuffer != nullptr)
                {
                    D3D11_TEXTURE2D_DESC desc;
                    renderWindow->D3DBackBuffer->GetDesc(&desc);
                    mD3DDeviceContext->ResolveSubresource(renderWindow->D3DBackBuffer, 0, renderWindow->D3DMSAAColorBuffer, 0, desc.Format);
                }

                UINT presentFlags = 0;
                if (renderWindow->AllowTearing && renderWindow->PresentSyncInterval == 0)
                {
                    // 独占全屏下带 ALLOW_TEARING 会返回 DXGI_ERROR_INVALID_CALL，用户可能用 Alt+Enter 切过去
                    BOOL isFullscreen = FALSE;
                    renderWindow->D3DSwapChain->GetFullscreenState(&isFullscreen, nullptr);
                    if (!isFullscreen)
                    {
                        presentFlags |= DXGI_PRESENT_ALLOW_TEARING;
                    }
                }

                HRESULT hr = renderWindow->D3DSwapChain->Present(renderWindow->PresentSyncInterval, presentFlags);
                if (FAILED(hr))
                {
                    if (handleDeviceError(hr, "IDXGISwapChain::Present"))
                    {
                        ret = T3D_ERR_RENDER_DEVICE_LOST;
                    }
                    else
                    {
                        ret = T3D_ERR_D3D11_PRESENT;
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Present failed ! DX ERROR [0x%08lX]",
                            static_cast<unsigned long>(hr));
                    }
                    break;
                }
            } while (false);

            trimStagingPool();
            return ret;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, D3D11RenderWindowPtr(renderWindow));
    }

    //--------------------------------------------------------------------------

    RHIRenderTargetPtr D3D11Context::createRenderWindow(RenderWindow *renderWindow)
    {
        D3D11RenderWindowPtr d3dRenderWindow = D3D11RenderWindow::create(renderWindow);
        if (d3dRenderWindow == nullptr)
        {
            return nullptr;
        }

        const DXGI_FORMAT format = DXGI_FORMAT_B8G8R8A8_UNORM;
        const RenderWindowDesc &wndDesc = renderWindow->getDescriptor();

        // 采样数在主线程确定，RenderWindow::init 返回前就要把实际值回填到窗口描述；
        // 设备未带 D3D11_CREATE_DEVICE_SINGLETHREADED，CheckMultisampleQualityLevels 可跨线程调用
        UINT uMSAACount = 1;
        UINT uMSAAQuality = 0;
        if (wndDesc.MSAA.Count > 1)
        {
            // 请求的采样数不支持时逐级减半，与 GL4 一致；都不支持时退回 1x
            HRESULT hr = S_OK;
            UINT uNumQuality = 0;
            for (uMSAACount = wndDesc.MSAA.Count; uMSAACount > 1; uMSAACount >>= 1)
            {
                hr = mD3DDevice->CheckMultisampleQualityLevels(format, uMSAACount, &uNumQuality);
                if (FAILED(hr) || uNumQuality > 0)
                {
                    break;
                }
            }
            if (FAILED(hr))
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Check multiple sample quality levels failed ! DX ERROR [%d]", hr);
                return nullptr;
            }

            if (uMSAACount > 1)
            {
                uMSAAQuality = uNumQuality - 1;
            }
            else
            {
                uMSAACount = 1;
            }

            if (uMSAACount != wndDesc.MSAA.Count)
            {
                T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER, "Window MSAA %ux requested, got %ux.", wndDesc.MSAA.Count, uMSAACount);
            }
        }

        MultisamplerDesc actualMSAA;
        actualMSAA.Count = uMSAACount;
        actualMSAA.Quality = uMSAAQuality;
        d3dRenderWindow->setMSAADesc(actualMSAA);

        auto lambda = [this, format, uMSAACount, uMSAAQuality](const RenderWindowPtr &pRenderWindow, const D3D11RenderWindowPtr &pD3DRenderWindow)
        {
            TResult ret = T3D_OK;
            IDXGIDevice *pDXGIDevice = nullptr;
            IDXGIAdapter *pDXGIAdapter = nullptr;
            IDXGIFactory *pDXGIFactory = nullptr;

            // traceDebugInfo("D3D11 D3DObjects trace - #1 ", __FUNCTION__);
            
            do
            {
                HRESULT hr = S_OK;
                
                const RenderWindowDesc &desc = pRenderWindow->getDescriptor();

                // 创建 Swap Chain
                SysWMInfo info;
                pRenderWindow->getSystemInfo(info);

                // Flip 模型的交换链不能带 MSAA，窗口 MSAA 由 createRenderWindow 建离屏缓冲实现；
                // 也不能是 _SRGB 格式，sRGB 输出只能靠 RTV 的视图格式
                DXGI_SWAP_CHAIN_DESC d3dSwapChainDesc;
                memset(&d3dSwapChainDesc, 0, sizeof(d3dSwapChainDesc));
                d3dSwapChainDesc.BufferDesc.Width = desc.Width;
                d3dSwapChainDesc.BufferDesc.Height = desc.Height;
                d3dSwapChainDesc.BufferDesc.RefreshRate.Numerator = 60;
                d3dSwapChainDesc.BufferDesc.RefreshRate.Denominator = 1;
                d3dSwapChainDesc.BufferDesc.Format = format;
                d3dSwapChainDesc.BufferDesc.ScanlineOrdering = DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED;
                d3dSwapChainDesc.BufferDesc.Scaling = DXGI_MODE_SCALING_UNSPECIFIED;
                d3dSwapChainDesc.SampleDesc.Count = 1;
                d3dSwapChainDesc.SampleDesc.Quality = 0;
                d3dSwapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT | DXGI_USAGE_SHADER_INPUT;
                d3dSwapChainDesc.OutputWindow = (HWND)info.hWnd;
                // Flip 模型推荐窗口模式创建、再切独占全屏
                d3dSwapChainDesc.Windowed = TRUE;

                // Present 的 SyncInterval：1 表示等一次垂直回扫，0 表示立即呈现
                pD3DRenderWindow->PresentSyncInterval = desc.IsVsync ? 1 : 0;
            
                hr = mD3DDevice->QueryInterface(__uuidof(IDXGIDevice), (void **)&pDXGIDevice);
                if (FAILED(hr))
                {
                    ret = T3D_ERR_D3D11_CREATE_FAILED;
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Query interface for IDXGIDevice failed ! DX ERROR [%d]", hr);
                    break;
                }

                // traceDebugInfo("D3D11 D3DObjects trace - #3 ", __FUNCTION__);
                
                hr = pDXGIDevice->GetParent(__uuidof(IDXGIAdapter), (void **)&pDXGIAdapter);
                if (FAILED(hr))
                {
                    ret = T3D_ERR_D3D11_GET_INTERFACE;
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Get COM for IDXGIAdapter failed ! DX ERROR [%d]", hr);
                    break;
                }

                // traceDebugInfo("D3D11 D3DObjects trace - #4 ", __FUNCTION__);
                
                hr = pDXGIAdapter->GetParent(__uuidof(IDXGIFactory), (void **)&pDXGIFactory);
                if (FAILED(hr))
                {
                    ret = T3D_ERR_D3D11_GET_INTERFACE;
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Get COM for IDXGIFactory failed ! DX ERROR [%d]", hr);
                    break;
                }

                // traceDebugInfo("D3D11 D3DObjects trace - #5 ", __FUNCTION__);
                
                // 撕裂要 DXGI 1.5（Win10 1607+）且只对 Flip 模型有效，关闭垂直同步时才需要
                bool tearingSupported = false;
                if (!desc.IsVsync)
                {
                    IDXGIFactory5 *pDXGIFactory5 = nullptr;
                    if (SUCCEEDED(pDXGIFactory->QueryInterface(__uuidof(IDXGIFactory5), (void **)&pDXGIFactory5)))
                    {
                        BOOL allowTearing = FALSE;
                        if (SUCCEEDED(pDXGIFactory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allowTearing, sizeof(allowTearing))))
                        {
                            tearingSupported = (allowTearing != FALSE);
                        }
                        D3D_SAFE_RELEASE(pDXGIFactory5);
                    }
                }

                // FLIP_DISCARD 要 Win10，FLIP_SEQUENTIAL 要 Win8，再老的系统只能用 Blt 模型
                struct SwapChainAttempt
                {
                    DXGI_SWAP_EFFECT    effect;
                    UINT                bufferCount;
                    bool                isFlip;
                    const char          *name;
                };
                const SwapChainAttempt attempts[] =
                {
                    { DXGI_SWAP_EFFECT_FLIP_DISCARD, 2, true, "FLIP_DISCARD" },
                    { DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 2, true, "FLIP_SEQUENTIAL" },
                    { DXGI_SWAP_EFFECT_DISCARD, 1, false, "DISCARD" },
                };

                const SwapChainAttempt *used = nullptr;
                for (const SwapChainAttempt &attempt : attempts)
                {
                    const bool allowTearing = attempt.isFlip && tearingSupported;
                    d3dSwapChainDesc.SwapEffect = attempt.effect;
                    d3dSwapChainDesc.BufferCount = attempt.bufferCount;
                    d3dSwapChainDesc.Flags = allowTearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
                    hr = pDXGIFactory->CreateSwapChain(mD3DDevice, &d3dSwapChainDesc, &pD3DRenderWindow->D3DSwapChain);
                    if (SUCCEEDED(hr))
                    {
                        used = &attempt;
                        pD3DRenderWindow->SwapChainFlags = d3dSwapChainDesc.Flags;
                        pD3DRenderWindow->AllowTearing = allowTearing;
                        break;
                    }
                    T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER, "Create swap chain with %s failed, DX ERROR [%d], try next swap effect.", attempt.name, hr);
                }

                if (used == nullptr)
                {
                    if (handleDeviceError(hr, "IDXGIFactory::CreateSwapChain"))
                    {
                        ret = T3D_ERR_RENDER_DEVICE_LOST;
                    }
                    else
                    {
                        ret = T3D_ERR_D3D11_CREATE_FAILED;
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Create swap chain failed ! DX ERROR [0x%08lX]",
                            static_cast<unsigned long>(hr));
                    }
                    break;
                }

                T3D_LOG_INFO(LOG_TAG_D3D11RENDERER, "Swap chain : %s, %u buffers, MSAA %ux (%s), vsync %d, tearing %d",
                    used->name, used->bufferCount, uMSAACount, uMSAACount > 1 ? "offscreen + resolve" : "none",
                    desc.IsVsync ? 1 : 0, pD3DRenderWindow->AllowTearing ? 1 : 0);

                if (desc.IsFullscreen)
                {
                    hr = pD3DRenderWindow->D3DSwapChain->SetFullscreenState(TRUE, nullptr);
                    if (FAILED(hr))
                    {
                        T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER, "Switch swap chain to fullscreen failed, stay windowed ! DX ERROR [%d]", hr);
                    }
                }

                // traceDebugInfo("D3D11 D3DObjects trace - #6 ", __FUNCTION__);
                
                ret = createRenderWindow(pD3DRenderWindow, desc.Width, desc.Height, uMSAACount, uMSAAQuality);
            } while (false);

            D3D_SAFE_RELEASE(pDXGIFactory);
            D3D_SAFE_RELEASE(pDXGIAdapter);
            D3D_SAFE_RELEASE(pDXGIDevice);

            // traceDebugInfo("D3D11 D3DObjects trace - #10 ", __FUNCTION__);
            
            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, RenderWindowPtr(renderWindow), D3D11RenderWindowPtr(d3dRenderWindow));
        
        if (T3D_FAILED(ret))
        {
            d3dRenderWindow = nullptr;
        }

        return d3dRenderWindow;
    }

    //--------------------------------------------------------------------------
    
    static bool checkCreateFormat(const char *func, PixelFormat format)
    {
        if (D3D11Mapping::get(format) == DXGI_FORMAT_UNKNOWN)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : unsupported pixel format [%u] !", func, (uint32_t)format);
            return false;
        }
        return true;
    }

    //--------------------------------------------------------------------------

    static bool checkCreateBufferSize(const char *func, size_t bytes)
    {
        if (bytes == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : buffer size must not be zero !", func);
            return false;
        }
        return true;
    }

    //--------------------------------------------------------------------------

    // 不支持时拒绝而不是降级：颜色与深度各自降级可能落到不同的采样数，组合起来仍不可用
    static bool checkCreateSamples(const char *func, ID3D11Device *device, PixelFormat format, uint32_t sampleCount)
    {
        if (sampleCount <= 1)
        {
            return true;
        }

        UINT numQuality = 0;
        const HRESULT hr = device->CheckMultisampleQualityLevels(D3D11Mapping::get(format), sampleCount, &numQuality);
        if (FAILED(hr) || numQuality == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : format [%u] does not support %ux MSAA ! DX ERROR [%d]",
                func, (uint32_t)format, sampleCount, hr);
            return false;
        }
        return true;
    }

    //--------------------------------------------------------------------------

    // 渲染纹理的默认 SRV 覆盖全部 mip 与全部层，Cube 保持 Cube 维度
    static void fillTexture2DSRVDesc(D3D11_SHADER_RESOURCE_VIEW_DESC &desc, UINT mipLevels, UINT layers, bool isCube, bool isMS)
    {
        if (isMS)
        {
            desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
        }
        else if (isCube && layers == PixelBufferCubemap::FACE_COUNT)
        {
            desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
            desc.TextureCube.MostDetailedMip = 0;
            desc.TextureCube.MipLevels = mipLevels;
        }
        else if (isCube)
        {
            desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBEARRAY;
            desc.TextureCubeArray.MostDetailedMip = 0;
            desc.TextureCubeArray.MipLevels = mipLevels;
            desc.TextureCubeArray.First2DArrayFace = 0;
            desc.TextureCubeArray.NumCubes = layers / PixelBufferCubemap::FACE_COUNT;
        }
        else if (layers > 1)
        {
            desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
            desc.Texture2DArray.MostDetailedMip = 0;
            desc.Texture2DArray.MipLevels = mipLevels;
            desc.Texture2DArray.FirstArraySlice = 0;
            desc.Texture2DArray.ArraySize = layers;
        }
        else
        {
            desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            desc.Texture2D.MostDetailedMip = 0;
            desc.Texture2D.MipLevels = mipLevels;
        }
    }

    //--------------------------------------------------------------------------

    // 纹理资源的 mip 数与层数，3D 纹理的层数记为 1
    static bool getTextureExtent(ID3D11Resource *resource, UINT &mipLevels, UINT &layers)
    {
        D3D11_RESOURCE_DIMENSION dimension = D3D11_RESOURCE_DIMENSION_UNKNOWN;
        resource->GetType(&dimension);
        switch (dimension)
        {
        case D3D11_RESOURCE_DIMENSION_TEXTURE1D:
            {
                D3D11_TEXTURE1D_DESC desc;
                static_cast<ID3D11Texture1D *>(resource)->GetDesc(&desc);
                mipLevels = desc.MipLevels;
                layers = desc.ArraySize;
            }
            return true;
        case D3D11_RESOURCE_DIMENSION_TEXTURE2D:
            {
                D3D11_TEXTURE2D_DESC desc;
                static_cast<ID3D11Texture2D *>(resource)->GetDesc(&desc);
                mipLevels = desc.MipLevels;
                layers = desc.ArraySize;
            }
            return true;
        case D3D11_RESOURCE_DIMENSION_TEXTURE3D:
            {
                D3D11_TEXTURE3D_DESC desc;
                static_cast<ID3D11Texture3D *>(resource)->GetDesc(&desc);
                mipLevels = desc.MipLevels;
                layers = 1;
            }
            return true;
        default:
            return false;
        }
    }

    //--------------------------------------------------------------------------

    // 按视图取出所属资源的 mip 数与层数，并展开子资源；越界时打日志
    template <typename View_t>
    static bool resolveViewSubresource(View_t *view, const TextureSubresource &sub, const char *func,
        TextureSubresource &resolved, UINT &mipLevels, UINT &layers)
    {
        ID3D11Resource *resource = nullptr;
        view->GetResource(&resource);
        const bool isTexture = getTextureExtent(resource, mipLevels, layers);
        D3D_SAFE_RELEASE(resource);

        if (!isTexture)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : subresource views are only available on textures !", func);
            return false;
        }

        if (!sub.resolve(mipLevels, layers, resolved))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : subresource [mip %u x %u, slice %u x %u] is out of range "
                "[%u mips, %u slices] !", func, sub.mipLevel, sub.mipCount, sub.firstSlice, sub.sliceCount, mipLevels, layers);
            return false;
        }

        return true;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer2DPtr D3D11Context::createRenderTexture(PixelBuffer2D *buffer)
    {
        const auto &desc = buffer->getDescriptor();
        if (desc.width == 0 || desc.height == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "createRenderTexture : invalid size [%u x %u] !", desc.width, desc.height);
            return nullptr;
        }
        if (!checkCreateFormat("createRenderTexture", desc.format)
            || !checkCreateSamples("createRenderTexture", mD3DDevice, desc.format, desc.sampleDesc.Count)
            || !mCapabilities.checkRenderTextureFormat(LOG_TAG_D3D11RENDERER, "createRenderTexture", desc.format,
                desc.sampleDesc.Count, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0)
            || !mCapabilities.checkRenderTextureLayout(LOG_TAG_D3D11RENDERER, "createRenderTexture", desc, buffer->getGPUAccess()))
        {
            return nullptr;
        }

        D3D11_USAGE d3dUsage;
        uint32_t d3dAccess = 0;
        if (T3D_FAILED(D3D11Mapping::get(buffer->getUsage(), buffer->getCPUAccessMode(), d3dUsage, d3dAccess)))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "createRenderTexture : invalid usage [%d] / access mode [%u] !", buffer->getUsage(), buffer->getCPUAccessMode());
            return nullptr;
        }

        D3D11PixelBuffer2DPtr d3dPixelBuffer = D3D11PixelBuffer2D::create();
        d3dPixelBuffer->setCreationState(RHIResource::CreationState::kPending);

        const PixelBuffer2DDesc descSnapshot = desc;
        const Usage usage = buffer->getUsage();
        const uint32_t cpuAccessMode = buffer->getCPUAccessMode();
        const uint32_t gpuAccess = buffer->getGPUAccess();
        const String debugName = buffer->getDebugName();

        auto lambda = [this](const PixelBuffer2DDesc &rtDesc, Usage usage, uint32_t cpuAccessMode, uint32_t gpuAccess,
            const String &debugName, const D3D11PixelBuffer2DPtr &d3dPixelBuffer)
        {
            TResult ret = buildRenderTextureResources(rtDesc, usage, cpuAccessMode, gpuAccess, d3dPixelBuffer.get());
            if (T3D_SUCCEEDED(ret))
            {
                d3dPixelBuffer->setCreationState(RHIResource::CreationState::kReady, T3D_OK);
            }
            else
            {
                reportResourceCreationFailure(d3dPixelBuffer.get(), ret, debugName,
                    "D3D11 createRenderTexture failed on RHI execution");
            }
            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, descSnapshot, usage, cpuAccessMode, gpuAccess, debugName, d3dPixelBuffer);
        if (T3D_FAILED(ret) || d3dPixelBuffer->isFailed())
        {
            d3dPixelBuffer = nullptr;
        }
        
        return d3dPixelBuffer;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::buildRenderTextureResources(const PixelBuffer2DDesc &rtDesc, Usage usage, uint32_t cpuAccessMode,
        uint32_t gpuAccess, D3D11PixelBuffer2D *d3dPixelBuffer)
    {
        TResult ret = T3D_OK;

        do
        {
            if (d3dPixelBuffer == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "buildRenderTextureResources: d3dPixelBuffer is null !");
                ret = T3D_ERR_INVALID_POINTER;
                break;
            }

            // 获取支持的 MSAA
            UINT uMSAACount = rtDesc.sampleDesc.Count;
            UINT uMSAAQuality = rtDesc.sampleDesc.Quality;

            DXGI_FORMAT format = D3D11Mapping::get(rtDesc.format);

            // 走完整映射而不是单独译 CPUAccessMode：渲染纹理是 DEFAULT 资源，
            // kCPURead 只是读回许可，落到原生 CPUAccessFlags 上会让 CreateTexture2D 失败
            D3D11_USAGE d3dUsage = D3D11_USAGE_DEFAULT;
            uint32_t d3dAccess = 0;
            ret = D3D11Mapping::get(usage, cpuAccessMode, d3dUsage, d3dAccess);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "buildRenderTextureResources : invalid usage [%d] / access mode [%u] !", usage, cpuAccessMode);
                break;
            }

            if (uMSAACount == 0)
            {
                uMSAACount = 1;
                uMSAAQuality = 0;
            }
            else
            {
                UINT uNumQuality = 0;
                HRESULT hr = mD3DDevice->CheckMultisampleQualityLevels(format, uMSAACount, &uNumQuality);
                if (FAILED(hr))
                {
                    ret = T3D_ERR_D3D11_CHECK_MULTISAMPLE;
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to check multiple sample quality levels ! DX ERROR [%d] Count=%u", hr, uMSAACount);
                    break;
                }
                if (uNumQuality == 0)
                {
                    ret = T3D_ERR_D3D11_CHECK_MULTISAMPLE;
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "buildRenderTextureResources : format [%u] does not support %ux MSAA !",
                        (uint32_t)rtDesc.format, uMSAACount);
                    break;
                }
                
                uMSAAQuality = uNumQuality - 1;
            }
            
            const bool isColorRT = !PixelFormatUtil::isDepthFormat(rtDesc.format);

            const UINT uMipLevels = rtDesc.mipmaps == 0 ? 1 : rtDesc.mipmaps;
            const UINT uLayers = rtDesc.arraySize == 0 ? 1 : rtDesc.arraySize;
            const bool isCube = rtDesc.cubemap;

            if (isColorRT)
            {
                // 创建颜色纹理资源
                D3D11_TEXTURE2D_DESC texDesc = D3D11Mapping::get(rtDesc);
                texDesc.MipLevels = uMipLevels;
                texDesc.ArraySize = uLayers;
                texDesc.SampleDesc.Count = uMSAACount;
                texDesc.SampleDesc.Quality = uMSAAQuality;
                texDesc.Usage = d3dUsage; // 设置纹理用途
                texDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE; // 设置纹理绑定标志
                texDesc.CPUAccessFlags = d3dAccess; // 设置 CPU 访问标志
                texDesc.MiscFlags = isCube ? D3D11_RESOURCE_MISC_TEXTURECUBE : 0;
                if ((gpuAccess & kGPUGenerateMips) != 0 && uMipLevels > 1)
                {
                    // GenerateMips 要求资源同时带 RT 与 SRV 绑定，上面已经有了
                    texDesc.MiscFlags |= D3D11_RESOURCE_MISC_GENERATE_MIPS;
                }

                const bool wantsUAV = (gpuAccess & kGPUUnorderedAccess) != 0;
                if (wantsUAV)
                {
                    if (uMSAACount > 1)
                    {
                        T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER, "MSAA render texture cannot have "
                            "unordered access, ignore kGPUUnorderedAccess !");
                    }
                    else
                    {
                        texDesc.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;
                    }
                }

                const PixelFormat pixelFormat = rtDesc.format;
                const DXGI_FORMAT viewFormat = D3D11Mapping::get(pixelFormat);
                texDesc.Format = D3D11Mapping::getResourceFormat(pixelFormat,
                    (texDesc.BindFlags & D3D11_BIND_UNORDERED_ACCESS) != 0);

                HRESULT hr = mD3DDevice->CreateTexture2D(&texDesc, nullptr, &d3dPixelBuffer->D3DTexture);
                if (FAILED(hr))
                {
                    // 错误
                    ret = handleDeviceError(hr, "ID3D11Device::CreateTexture2D(RenderTexture)")
                        ? T3D_ERR_RENDER_DEVICE_LOST : T3D_ERR_D3D11_CREATE_TEXTURE2D;
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create color texture when create render texture ! DX ERROR [0x%08lX]",
                        static_cast<unsigned long>(hr));
                    break;
                }

                if (uMSAACount > 1)
                {
                    // 创建 MSAA 解析后的纹理
                    D3D11_TEXTURE2D_DESC texResolvDesc = texDesc;  
                    texResolvDesc.SampleDesc.Count = 1;
                    texResolvDesc.SampleDesc.Quality = 0;
                    hr = mD3DDevice->CreateTexture2D(&texResolvDesc, nullptr, &d3dPixelBuffer->D3DResolveTex);
                    if (FAILED(hr))
                    {
                        // 错误
                        ret = handleDeviceError(hr, "ID3D11Device::CreateTexture2D(ResolveTexture)")
                            ? T3D_ERR_RENDER_DEVICE_LOST : T3D_ERR_D3D11_CREATE_TEXTURE2D;
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create resolved color texture when create render texture ! DX ERROR [0x%08lX]",
                            static_cast<unsigned long>(hr));
                        break;
                    }
                    d3dPixelBuffer->D3DResolveFormat = viewFormat;
                    d3dPixelBuffer->ResolveDirty = false;
                }
                else
                {
                    d3dPixelBuffer->D3DResolveFormat = DXGI_FORMAT_UNKNOWN;
                    d3dPixelBuffer->ResolveDirty = false;
                }
                
                // 创建渲染目标视图
                D3D11_RENDER_TARGET_VIEW_DESC rtvDesc;
                memset(&rtvDesc, 0, sizeof(rtvDesc));
                rtvDesc.Format = viewFormat;
                if (uMSAACount > 1)
                {
                    rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DMS;
                }
                else if (uLayers > 1)
                {
                    // 数组 / Cube 的默认 RTV 是 mip 0 的全部层（分层渲染），单层用子资源 RTV
                    rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
                    rtvDesc.Texture2DArray.MipSlice = 0;
                    rtvDesc.Texture2DArray.FirstArraySlice = 0;
                    rtvDesc.Texture2DArray.ArraySize = uLayers;
                }
                else
                {
                    rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
                }
                
                hr = mD3DDevice->CreateRenderTargetView(d3dPixelBuffer->D3DTexture, &rtvDesc, &d3dPixelBuffer->D3DRTView);
                if (FAILED(hr))
                {
                    // 错误
                    ret = T3D_ERR_D3D11_CREATE_RENDER_TARGET_VIEW;
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create RTV when create render texture ! DX ERROR [%d]", hr);
                    break;
                }

                // 创建着色器资源视图
                D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc;
                memset(&srvDesc, 0, sizeof(srvDesc));
                srvDesc.Format = viewFormat;
                fillTexture2DSRVDesc(srvDesc, uMSAACount > 1 ? 1 : uMipLevels, uLayers, isCube, false);
                ID3D11Texture2D *pD3DTex = nullptr;
                if (uMSAACount == 1)
                {
                    // 没开 MSAA
                    pD3DTex = d3dPixelBuffer->D3DTexture;
                }
                else
                {
                    // 开了 MSAA
                    pD3DTex = d3dPixelBuffer->D3DResolveTex;
                }
                hr = mD3DDevice->CreateShaderResourceView(pD3DTex, &srvDesc, &d3dPixelBuffer->D3DSRView);
                if (FAILED(hr))
                {
                    // 错误
                    ret = T3D_ERR_D3D11_CREATE_SHADER_RESOURCE_VIEW;
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create SRV when create render texture ! DX ERROR [%d]", hr);
                    break;
                }

                if ((texDesc.BindFlags & D3D11_BIND_UNORDERED_ACCESS) != 0)
                {
                    // UAV 建在 MSAA 纹理本体上，此处 uMSAACount 必然为 1
                    ret = buildTextureUAView(d3dPixelBuffer->D3DTexture, isCube ? TEXTURE_TYPE::TT_CUBE : TEXTURE_TYPE::TT_2D,
                        D3D11Mapping::getUAVFormat(pixelFormat), texDesc.ArraySize, uMSAACount, &d3dPixelBuffer->D3DUAView);
                    if (T3D_FAILED(ret))
                    {
                        break;
                    }
                }
            }
            else
            {
                // 創建深度模板緩衝紋理
                UINT uBindFlags = D3D11_BIND_DEPTH_STENCIL;
                DXGI_FORMAT d3dTexFormat = DXGI_FORMAT_UNKNOWN;
                DXGI_FORMAT d3dDSVFormat = DXGI_FORMAT_UNKNOWN;
                DXGI_FORMAT d3dSRVFormat = DXGI_FORMAT_UNKNOWN;
                D3D11_SRV_DIMENSION srvDimension = D3D11_SRV_DIMENSION_UNKNOWN;
   
                if (rtDesc.shaderReadable)
                {
                    // 纹理需要在 shader 中读取
                    uBindFlags |= D3D11_BIND_SHADER_RESOURCE;

                    d3dTexFormat = D3D11Mapping::getDepthTypelessFormat(rtDesc.format);
                    d3dSRVFormat = D3D11Mapping::getDepthSRVFormat(rtDesc.format);
                    T3D_ASSERT(d3dTexFormat != DXGI_FORMAT_UNKNOWN && d3dSRVFormat != DXGI_FORMAT_UNKNOWN);

                    // 给后续创建 SRV 用
                    d3dDSVFormat = D3D11Mapping::get(rtDesc.format);

                    if (uMSAACount > 1)
                    {
                        srvDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
                    }
                    else
                    {
                        srvDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
                    }
                }
                else
                {
                    // 纹理不需要在 shader 中读取，后续不创建 SRV
                    d3dTexFormat = D3D11Mapping::get(rtDesc.format);
                    d3dDSVFormat = d3dTexFormat;
                }
                
                // 创建 depth & stencil 纹理
                D3D11_TEXTURE2D_DESC depthStencilDesc = D3D11Mapping::get(rtDesc);
                depthStencilDesc.MipLevels = uMipLevels;
                depthStencilDesc.ArraySize = uLayers;
                depthStencilDesc.SampleDesc.Count = uMSAACount;
                depthStencilDesc.SampleDesc.Quality = uMSAAQuality;
                depthStencilDesc.Format = d3dTexFormat;
                depthStencilDesc.Usage = d3dUsage;
                depthStencilDesc.BindFlags = uBindFlags;
                depthStencilDesc.CPUAccessFlags = d3dAccess;
                depthStencilDesc.MiscFlags = (isCube && (uBindFlags & D3D11_BIND_SHADER_RESOURCE) != 0)
                    ? D3D11_RESOURCE_MISC_TEXTURECUBE : 0;
                
                HRESULT hr = mD3DDevice->CreateTexture2D(&depthStencilDesc, nullptr, &d3dPixelBuffer->D3DTexture);
                if (FAILED(hr))
                {
                    // 错误
                    ret = handleDeviceError(hr, "ID3D11Device::CreateTexture2D(DepthStencil)")
                        ? T3D_ERR_RENDER_DEVICE_LOST : T3D_ERR_D3D11_CREATE_TEXTURE2D;
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to craeteDepthStencilTexture when create render texture for depth & stencil ! DX ERROR [0x%08lX]",
                        static_cast<unsigned long>(hr));
                    break;
                }

                // 创建 DSV，数组 / Cube 的默认 DSV 是 mip 0 的全部层
                D3D11_DEPTH_STENCIL_VIEW_DESC dsvDesc;
                memset(&dsvDesc, 0, sizeof(dsvDesc));
                dsvDesc.Format = d3dDSVFormat;
                if (uMSAACount > 1)
                {
                    dsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DMS;
                }
                else if (uLayers > 1)
                {
                    dsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
                    dsvDesc.Texture2DArray.MipSlice = 0;
                    dsvDesc.Texture2DArray.FirstArraySlice = 0;
                    dsvDesc.Texture2DArray.ArraySize = uLayers;
                }
                else
                {
                    dsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
                    dsvDesc.Texture2D.MipSlice = 0;
                }
                hr = mD3DDevice->CreateDepthStencilView(d3dPixelBuffer->D3DTexture, &dsvDesc, &d3dPixelBuffer->D3DDSView);
                if (FAILED(hr))
                {
                    // 错误
                    ret = T3D_ERR_D3D11_CREATE_DEPTH_STENCIL_VIEW;
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create DSV when create render texture for depth & stencil ! DX ERROR [%d]", hr);
                    break;
                }

                if (rtDesc.shaderReadable)
                {
                    // 创建 SRV
                    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc;
                    memset(&srvDesc, 0, sizeof(srvDesc));
                    srvDesc.Format = d3dSRVFormat;
                    fillTexture2DSRVDesc(srvDesc, uMipLevels, uLayers, isCube, srvDimension == D3D11_SRV_DIMENSION_TEXTURE2DMS);
                    hr = mD3DDevice->CreateShaderResourceView(d3dPixelBuffer->D3DTexture, &srvDesc, &d3dPixelBuffer->D3DSRView);
                    if (FAILED(hr))
                    {
                        // 错误
                        ret = T3D_ERR_D3D11_CREATE_SHADER_RESOURCE_VIEW;
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create SRV when create render texture for depth & stencil ! DX ERROR [%d]", hr);
                        break;
                    }
                }
                
            }
        } while (false);

        if (T3D_FAILED(ret) && d3dPixelBuffer != nullptr)
        {
            // 半成品资源不能留给上层，否则后面无从判断哪些视图是有效的
            d3dPixelBuffer->SubViews.release();
            D3D_SAFE_RELEASE(d3dPixelBuffer->D3DUAView);
            D3D_SAFE_RELEASE(d3dPixelBuffer->D3DSRView);
            D3D_SAFE_RELEASE(d3dPixelBuffer->D3DRTView);
            D3D_SAFE_RELEASE(d3dPixelBuffer->D3DDSView);
            D3D_SAFE_RELEASE(d3dPixelBuffer->D3DResolveTex);
            D3D_SAFE_RELEASE(d3dPixelBuffer->D3DTexture);
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    void D3D11Context::releaseRenderTextureResources(D3D11PixelBuffer2D *d3dBuffer)
    {
        if (d3dBuffer == nullptr)
        {
            return;
        }

        // 释放前必须把管线上可能残留的绑定解掉，否则 D3D11 会保留内部引用，
        // 资源不会真正销毁，重建后还可能读到旧内容
        const bool hasUAViews = (d3dBuffer->D3DUAView != nullptr || !d3dBuffer->SubViews.UAViews.empty());
        if (hasUAViews)
        {
            clearPSUAVs();
        }
        untrackMSAABuffer(d3dBuffer);
        for (uint32_t i = 0; i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i)
        {
            mBoundColorBuffers[i] = nullptr;
        }
        mBoundColorBufferCount = 0;
        bindOutputMerger(0, nullptr, nullptr);

        ID3D11ShaderResourceView *nullSRViews[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT] = {};
        mD3DDeviceContext->VSSetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, nullSRViews);
        mD3DDeviceContext->PSSetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, nullSRViews);
        mD3DDeviceContext->CSSetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, nullSRViews);

        if (hasUAViews)
        {
            ID3D11UnorderedAccessView *nullUAViews[D3D11_1_UAV_SLOT_COUNT] = {};
            mD3DDeviceContext->CSSetUnorderedAccessViews(0, D3D11_1_UAV_SLOT_COUNT, nullUAViews, nullptr);
            memset(mBoundCSUAVs, 0, sizeof(mBoundCSUAVs));
            mBoundCSUAVCount = 0;
        }

        d3dBuffer->SubViews.release();
        D3D_SAFE_RELEASE(d3dBuffer->D3DUAView);
        D3D_SAFE_RELEASE(d3dBuffer->D3DSRView);
        D3D_SAFE_RELEASE(d3dBuffer->D3DRTView);
        D3D_SAFE_RELEASE(d3dBuffer->D3DDSView);
        D3D_SAFE_RELEASE(d3dBuffer->D3DResolveTex);
        D3D_SAFE_RELEASE(d3dBuffer->D3DTexture);
        d3dBuffer->D3DResolveFormat = DXGI_FORMAT_UNKNOWN;
        d3dBuffer->ResolveDirty = false;
    }
    
    //--------------------------------------------------------------------------

    TResult D3D11Context::createRenderWindow(D3D11RenderWindow *pD3DRenderWindow, uint32_t w, uint32_t h, uint32_t MSAACount, uint32_t MSAAQuality)
    {
        TResult ret = T3D_OK;

        do
        {
            // D3D11 下 buffer 0 永远是当前后缓冲，Flip 模型轮换后缓冲时这个引用和它的视图仍然有效
            HRESULT hr = pD3DRenderWindow->D3DSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void **>(&pD3DRenderWindow->D3DBackBuffer));
            if (FAILED(hr))
            {
                ret = T3D_ERR_D3D11_GET_INTERFACE;
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Get COM for ID3D11Texture2D failed ! DX ERROR [%d]", hr);
                break;
            }

            // ResizeBuffers(0, 0, 0, ...) 让 DXGI 自己取窗口客户区尺寸，
            // 实际尺寸可能与传入的 w/h 不同，所以这里从 BackBuffer 反查而不是信参数。
            D3D11_TEXTURE2D_DESC backBufferDesc;
            pD3DRenderWindow->D3DBackBuffer->GetDesc(&backBufferDesc);

            // 后缓冲可采样后，blit 以窗口为源时可以走缩放 / 跨格式的全屏四边形路径
            hr = mD3DDevice->CreateShaderResourceView(pD3DRenderWindow->D3DBackBuffer, nullptr, &pD3DRenderWindow->D3DBackBufferSRView);
            if (FAILED(hr))
            {
                pD3DRenderWindow->D3DBackBufferSRView = nullptr;
                T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER, "Create back buffer SRV failed, blit from window only supports direct copy ! DX ERROR [%d]", hr);
            }

            ID3D11Texture2D *pColorBuffer = pD3DRenderWindow->D3DBackBuffer;
            if (MSAACount > 1)
            {
                D3D11_TEXTURE2D_DESC msaaDesc;
                memset(&msaaDesc, 0, sizeof(msaaDesc));
                msaaDesc.Width = backBufferDesc.Width;
                msaaDesc.Height = backBufferDesc.Height;
                msaaDesc.MipLevels = 1;
                msaaDesc.ArraySize = 1;
                msaaDesc.Format = backBufferDesc.Format;
                msaaDesc.SampleDesc.Count = MSAACount;
                msaaDesc.SampleDesc.Quality = MSAAQuality;
                msaaDesc.Usage = D3D11_USAGE_DEFAULT;
                msaaDesc.BindFlags = D3D11_BIND_RENDER_TARGET;
                hr = mD3DDevice->CreateTexture2D(&msaaDesc, nullptr, &pD3DRenderWindow->D3DMSAAColorBuffer);
                if (FAILED(hr))
                {
                    ret = T3D_ERR_D3D11_CREATE_TEXTURE2D;
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Create window MSAA color buffer failed ! DX ERROR [%d]", hr);
                    break;
                }
                pColorBuffer = pD3DRenderWindow->D3DMSAAColorBuffer;
            }
            
            hr = mD3DDevice->CreateRenderTargetView(pColorBuffer, nullptr, &pD3DRenderWindow->D3DRTView);
            if (FAILED(hr))
            {
                ret = T3D_ERR_D3D11_CREATE_FAILED;
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Create render target view failed ! DX ERROR [%d]", hr);
                break;
            }
            
            // 深度模板缓冲的尺寸与采样数必须和窗口的颜色缓冲完全一致，否则
            // OMSetRenderTargets 会因 RTV/DSV 不匹配被 D3D11 拒绝。
            D3D11_TEXTURE2D_DESC d3dTexDesc;
            memset(&d3dTexDesc, 0, sizeof(d3dTexDesc));
            d3dTexDesc.Width = backBufferDesc.Width;
            d3dTexDesc.Height = backBufferDesc.Height;
            d3dTexDesc.MipLevels = 1;
            d3dTexDesc.ArraySize = 1;
            d3dTexDesc.Format = D3D11Mapping::get(pD3DRenderWindow->DepthStencilFormat);
            d3dTexDesc.SampleDesc.Count = MSAACount > 1 ? MSAACount : 1;
            d3dTexDesc.SampleDesc.Quality = MSAACount > 1 ? MSAAQuality : 0;
            d3dTexDesc.Usage = D3D11_USAGE_DEFAULT;
            d3dTexDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
            d3dTexDesc.CPUAccessFlags = 0;
            d3dTexDesc.MiscFlags = 0;

            hr = mD3DDevice->CreateTexture2D(&d3dTexDesc, nullptr, &pD3DRenderWindow->D3DDSBuffer);
            if (FAILED(hr))
            {
                ret = T3D_ERR_D3D11_CREATE_TEXTURE2D;
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Create depth stencil buffer failed ! DX ERROR [%d]", hr);
                break;
            }

            D3D11_DEPTH_STENCIL_VIEW_DESC d3dDSVDesc;
            memset(&d3dDSVDesc, 0, sizeof(d3dDSVDesc));
            d3dDSVDesc.Format = d3dTexDesc.Format;
            d3dDSVDesc.ViewDimension = (d3dTexDesc.SampleDesc.Count > 1) ? D3D11_DSV_DIMENSION_TEXTURE2DMS : D3D11_DSV_DIMENSION_TEXTURE2D;
            d3dDSVDesc.Texture2D.MipSlice = 0;

            hr = mD3DDevice->CreateDepthStencilView(pD3DRenderWindow->D3DDSBuffer, &d3dDSVDesc, &pD3DRenderWindow->D3DDSView);
            if (FAILED(hr))
            {
                D3D_SAFE_RELEASE(pD3DRenderWindow->D3DDSBuffer);
                ret = T3D_ERR_D3D11_CREATE_DEPTH_STENCIL_VIEW;
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Create depth stencil view failed ! DX ERROR [%d]", hr);
                break;
            }
        } while (false);

        if (T3D_FAILED(ret))
        {
            // 留着后缓冲引用会让下一次 ResizeBuffers 失败
            pD3DRenderWindow->releaseBuffers();
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::resizeRenderWindow(D3D11RenderWindow *rw, uint32_t w, uint32_t h)
    {
        if (isDeviceLost())
        {
            return T3D_ERR_RENDER_DEVICE_LOST;
        }

        D3D11RenderWindow *pD3DRenderWindow = rw;
        auto lambda = [this](const D3D11RenderWindowPtr &pD3DRenderWindow, uint32_t w, uint32_t h)
        {
            if (isDeviceLost())
            {
                return static_cast<TResult>(T3D_ERR_RENDER_DEVICE_LOST);
            }

            TResult ret = T3D_OK;

            do
            {
                // ResizeBuffers 要求交换链缓冲上没有任何引用：管线上的绑定、setRenderTarget 的备份、
                // blit 可能挂在 PS slot 上的后缓冲 SRV 都算。D3D11 延迟销毁对象，解绑后要 Flush。
                releaseBackupState();
                bindOutputMerger(0, nullptr, nullptr);
                ID3D11ShaderResourceView *nullSRViews[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT] = {};
                mD3DDeviceContext->PSSetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, nullSRViews);
                pD3DRenderWindow->releaseBuffers();
                mD3DDeviceContext->Flush();

                HRESULT hr = pD3DRenderWindow->D3DSwapChain->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, pD3DRenderWindow->SwapChainFlags);
                if (FAILED(hr))
                {
                    if (handleDeviceError(hr, "IDXGISwapChain::ResizeBuffers"))
                    {
                        ret = T3D_ERR_RENDER_DEVICE_LOST;
                    }
                    else
                    {
                        ret = T3D_ERR_D3D11_RESIZE_BUFFERS;
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Resize render window failed ! DX ERROR [0x%08lX]",
                            static_cast<unsigned long>(hr));
                    }
                    break;
                }

                // 后缓冲恒为单采样，窗口 MSAA 以创建时确定的值为准
                const MultisamplerDesc &msaa = pD3DRenderWindow->getMSAADesc();
                ret = createRenderWindow(pD3DRenderWindow, w, h, msaa.Count > 1 ? msaa.Count : 1, msaa.Count > 1 ? msaa.Quality : 0);
            } while (false);

            return ret;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, D3D11RenderWindowPtr(pD3DRenderWindow), w, h);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::resizeRenderTexture(RenderTexture *rt, uint32_t w, uint32_t h)
    {
        if (rt == nullptr || w == 0 || h == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "resizeRenderTexture : invalid render texture or size [%u x %u] !", w, h);
            return T3D_ERR_INVALID_PARAM;
        }

        PixelBuffer2D *pixelBuffer = static_cast<PixelBuffer2D *>(rt->getPixelBuffer());
        if (pixelBuffer == nullptr || !pixelBuffer->hasValidRHIResource())
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "resizeRenderTexture : render texture [%s] has no valid RHI resource !", rt->getName().c_str());
            return T3D_ERR_INVALID_POINTER;
        }

        const PixelBuffer2DDesc descSnapshot = pixelBuffer->getDescriptor();
        // 调用方（RenderTexture::resize）已经把描述改成新尺寸，这里做一致性校验
        if (descSnapshot.width != w || descSnapshot.height != h)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "resizeRenderTexture : descriptor [%u x %u] does not match requested size [%u x %u] !",
                descSnapshot.width, descSnapshot.height, w, h);
            return T3D_ERR_INVALID_PARAM;
        }

        // 复用创建阶段完整校验（格式 / MSAA / 布局 / Cube 正方形 / mip 链上限 / usage）
        if (!checkCreateFormat("resizeRenderTexture", descSnapshot.format)
            || !checkCreateSamples("resizeRenderTexture", mD3DDevice, descSnapshot.format, descSnapshot.sampleDesc.Count)
            || !mCapabilities.checkRenderTextureFormat(LOG_TAG_D3D11RENDERER, "resizeRenderTexture", descSnapshot.format,
                descSnapshot.sampleDesc.Count, (pixelBuffer->getGPUAccess() & kGPUUnorderedAccess) != 0)
            || !mCapabilities.checkRenderTextureLayout(LOG_TAG_D3D11RENDERER, "resizeRenderTexture", descSnapshot, pixelBuffer->getGPUAccess()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        D3D11_USAGE d3dUsage;
        uint32_t d3dAccess = 0;
        if (T3D_FAILED(D3D11Mapping::get(pixelBuffer->getUsage(), pixelBuffer->getCPUAccessMode(), d3dUsage, d3dAccess)))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "resizeRenderTexture : invalid usage [%d] / access mode [%u] !",
                pixelBuffer->getUsage(), pixelBuffer->getCPUAccessMode());
            return T3D_ERR_INVALID_PARAM;
        }

        D3D11PixelBuffer2D *d3dPixelBuffer = static_cast<D3D11PixelBuffer2D *>(pixelBuffer->getRHIResource().get());
        const Usage usage = pixelBuffer->getUsage();
        const uint32_t cpuAccessMode = pixelBuffer->getCPUAccessMode();
        const uint32_t gpuAccess = pixelBuffer->getGPUAccess();
        const String debugName = pixelBuffer->getDebugName();

        // 事务性 build-then-swap：先在临时对象上构建新纹理与视图，成功后再解绑释放旧资源并替换，
        // 失败时原纹理、内容和全部视图完全不受影响
        TResult execRet = T3D_OK;
        auto lambda = [this](const PixelBuffer2DDesc &targetDesc, Usage usage, uint32_t cpuAccessMode, uint32_t gpuAccess,
            const D3D11PixelBuffer2DPtr &d3dPixelBuffer, const String &debugName, TResult *outRet) -> TResult
        {
            if (d3dPixelBuffer == nullptr || d3dPixelBuffer->isFailed())
            {
                if (outRet != nullptr)
                {
                    *outRet = T3D_ERR_INVALID_POINTER;
                }
                return T3D_ERR_INVALID_POINTER;
            }

            D3D11PixelBuffer2DPtr tempBuffer = D3D11PixelBuffer2D::create();
            TResult ret = buildRenderTextureResources(targetDesc, usage, cpuAccessMode, gpuAccess, tempBuffer.get());
            if (T3D_FAILED(ret))
            {
                // 构建失败，保留原 d3dPixelBuffer 的原生纹理、内容与所有视图
                if (outRet != nullptr)
                {
                    *outRet = ret;
                }
                return ret;
            }

            releaseRenderTextureResources(d3dPixelBuffer.get());

            d3dPixelBuffer->D3DTexture = tempBuffer->D3DTexture;
            d3dPixelBuffer->D3DSRView = tempBuffer->D3DSRView;
            d3dPixelBuffer->D3DRTView = tempBuffer->D3DRTView;
            d3dPixelBuffer->D3DResolveTex = tempBuffer->D3DResolveTex;
            d3dPixelBuffer->D3DResolveFormat = tempBuffer->D3DResolveFormat;
            d3dPixelBuffer->ResolveDirty = false;
            d3dPixelBuffer->D3DDSView = tempBuffer->D3DDSView;
            d3dPixelBuffer->D3DUAView = tempBuffer->D3DUAView;
            tempBuffer->D3DTexture = nullptr;
            tempBuffer->D3DSRView = nullptr;
            tempBuffer->D3DRTView = nullptr;
            tempBuffer->D3DResolveTex = nullptr;
            tempBuffer->D3DResolveFormat = DXGI_FORMAT_UNKNOWN;
            tempBuffer->ResolveDirty = false;
            tempBuffer->D3DDSView = nullptr;
            tempBuffer->D3DUAView = nullptr;

            if (!debugName.empty())
            {
                // 重建出来的是新 COM 对象，名字要重新打
                applyDebugName(d3dPixelBuffer.get(), debugName);
            }

            if (outRet != nullptr)
            {
                *outRet = T3D_OK;
            }
            return T3D_OK;
        };

        TResult enqueueRet = ENQUEUE_UNIQUE_COMMAND(lambda, descSnapshot, usage, cpuAccessMode, gpuAccess,
            D3D11PixelBuffer2DPtr(d3dPixelBuffer), debugName, &execRet);
        if (T3D_FAILED(enqueueRet))
        {
            return enqueueRet;
        }
        // RHI 线程模式下同步等待重建完成，确保拿到真实 GPU 结果并在失败时由 RenderTexture::resize 精确回滚 mDesc
        if (T3D_RHI_THREAD.isRunning())
        {
            T3D_AGENT.syncRHIThread();
        }
        return execRet;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::resizeRenderTarget(RenderTarget *rt, uint32_t w, uint32_t h)
    {
        if (rt == nullptr || w == 0 || h == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "resizeRenderTarget : invalid render target or size [%u x %u] !", w, h);
            return T3D_ERR_INVALID_PARAM;
        }

        if (rt->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            // 窗口型的颜色附件是 SwapChain BackBuffer，只能靠 ResizeBuffers 重建
            D3D11RenderWindow *pD3DRenderWindow = static_cast<D3D11RenderWindow *>(rt->getRenderWindow()->getRHIRenderWindow());
            if (pD3DRenderWindow == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "resizeRenderTarget : render window has no RHI resource !");
                return T3D_ERR_INVALID_POINTER;
            }

            return resizeRenderWindow(pD3DRenderWindow, w, h);
        }

        // 纹理型逐个重建颜色附件与深度模板附件，任何一个失败都直接返回
        const uint32_t numOfTextures = rt->getNumOfRenderTextures();
        for (uint32_t i = 0; i < numOfTextures; ++i)
        {
            TResult ret = rt->getRenderTexture(i)->resize(w, h);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        RenderTexturePtr depthStencil = rt->getDepthStencil();
        if (depthStencil != nullptr)
        {
            TResult ret = depthStencil->resize(w, h);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void D3D11Context::releaseBackupState()
    {
        D3D_SAFE_RELEASE_ARRAY(mBackupState.RenderTargetViews);
        D3D_SAFE_RELEASE(mBackupState.DepthStencilView);

        D3D_SAFE_RELEASE_ARRAY(mBackupState.PSShaderResources);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.VSShaderResources);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.GSShaderResources);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.HSShaderResources);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.DSShaderResources);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.CSShaderResources);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.CSUnorderedAccessViews);

        D3D_SAFE_RELEASE(mBackupState.VS);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.VSInstances);
        D3D_SAFE_RELEASE(mBackupState.PS);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.PSInstances);
        D3D_SAFE_RELEASE(mBackupState.GS);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.GSInstances);
        D3D_SAFE_RELEASE(mBackupState.HS);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.HSInstances);
        D3D_SAFE_RELEASE(mBackupState.DS);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.DSInstances);
        D3D_SAFE_RELEASE(mBackupState.CS);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.CSInstances);
        mBackupState.VSInstancesCount = 0;
        mBackupState.PSInstancesCount = 0;
        mBackupState.GSInstancesCount = 0;
        mBackupState.HSInstancesCount = 0;
        mBackupState.DSInstancesCount = 0;
        mBackupState.CSInstancesCount = 0;

        D3D_SAFE_RELEASE_ARRAY(mBackupState.VSConstantBuffers);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.PSConstantBuffers);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.GSConstantBuffers);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.HSConstantBuffers);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.DSConstantBuffers);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.CSConstantBuffers);

        D3D_SAFE_RELEASE_ARRAY(mBackupState.VSSamplers);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.PSSamplers);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.GSSamplers);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.HSSamplers);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.DSSamplers);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.CSSamplers);

        D3D_SAFE_RELEASE(mBackupState.InputLayout);
        D3D_SAFE_RELEASE_ARRAY(mBackupState.VertexBuffers);
        D3D_SAFE_RELEASE(mBackupState.IndexBuffer);
        D3D_SAFE_RELEASE(mBackupState.RasterizerState);
        D3D_SAFE_RELEASE(mBackupState.BlendState);
        D3D_SAFE_RELEASE(mBackupState.DepthStencilState);
    }

    //--------------------------------------------------------------------------

    void D3D11Context::backupRenderState()
    {
        // 上一份 Get* 的引用还在 mBackupState 里。先放掉再覆盖，
        // 否则同一帧第二次 setRenderTarget 会把指针盖掉，引用按帧累积。
        releaseBackupState();

        // 裁剪矩形和视口
        mD3DDeviceContext->RSGetScissorRects(&mBackupState.ScissorRectsCount, mBackupState.ScissorRects);
        mD3DDeviceContext->RSGetViewports(&mBackupState.ViewportsCount, mBackupState.Viewports);

        // 渲染目标和深度模版
        mD3DDeviceContext->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, mBackupState.RenderTargetViews, &mBackupState.DepthStencilView);

        // 所有着色器资源（PS、VS、CS、HS、DS、GS）
        mD3DDeviceContext->PSGetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, mBackupState.PSShaderResources);
        mD3DDeviceContext->VSGetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, mBackupState.VSShaderResources);
        mD3DDeviceContext->GSGetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, mBackupState.GSShaderResources);
        mD3DDeviceContext->HSGetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, mBackupState.HSShaderResources);
        mD3DDeviceContext->DSGetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, mBackupState.DSShaderResources);
        mD3DDeviceContext->CSGetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, mBackupState.CSShaderResources);

        // CS 的 UAV 槽位；FL 11.0 以下没有可用的 UAV 槽，问了也只会拿到空数组
        if (mCapabilities.supportsUnorderedAccess)
        {
            mD3DDeviceContext->CSGetUnorderedAccessViews(0, mCapabilities.maxUnorderedAccessSlots, mBackupState.CSUnorderedAccessViews);
        }

        // 传入的 count 是数组容量。GetShader 返回时会改成实际拿到的个数。
        mBackupState.VSInstancesCount = ARRAYSIZE(mBackupState.VSInstances);
        mBackupState.PSInstancesCount = ARRAYSIZE(mBackupState.PSInstances);
        mBackupState.GSInstancesCount = ARRAYSIZE(mBackupState.GSInstances);
        mBackupState.HSInstancesCount = ARRAYSIZE(mBackupState.HSInstances);
        mBackupState.DSInstancesCount = ARRAYSIZE(mBackupState.DSInstances);
        mBackupState.CSInstancesCount = ARRAYSIZE(mBackupState.CSInstances);
        mD3DDeviceContext->VSGetShader(&mBackupState.VS, mBackupState.VSInstances, &mBackupState.VSInstancesCount);
        mD3DDeviceContext->PSGetShader(&mBackupState.PS, mBackupState.PSInstances, &mBackupState.PSInstancesCount);
        mD3DDeviceContext->GSGetShader(&mBackupState.GS, mBackupState.GSInstances, &mBackupState.GSInstancesCount);
        mD3DDeviceContext->HSGetShader(&mBackupState.HS, mBackupState.HSInstances, &mBackupState.HSInstancesCount);
        mD3DDeviceContext->DSGetShader(&mBackupState.DS, mBackupState.DSInstances, &mBackupState.DSInstancesCount);
        mD3DDeviceContext->CSGetShader(&mBackupState.CS, mBackupState.CSInstances, &mBackupState.CSInstancesCount);

        // 所有常量缓冲区
        if (mD3DDeviceContext1 != nullptr && mCapabilities.supportsConstantBufferOffset)
        {
            mD3DDeviceContext1->VSGetConstantBuffers1(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT,
                mBackupState.VSConstantBuffers, mBackupState.VSConstantBufferFirstConstants, mBackupState.VSConstantBufferNumConstants);
            mD3DDeviceContext1->PSGetConstantBuffers1(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT,
                mBackupState.PSConstantBuffers, mBackupState.PSConstantBufferFirstConstants, mBackupState.PSConstantBufferNumConstants);
            mD3DDeviceContext1->GSGetConstantBuffers1(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT,
                mBackupState.GSConstantBuffers, mBackupState.GSConstantBufferFirstConstants, mBackupState.GSConstantBufferNumConstants);
            mD3DDeviceContext1->HSGetConstantBuffers1(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT,
                mBackupState.HSConstantBuffers, mBackupState.HSConstantBufferFirstConstants, mBackupState.HSConstantBufferNumConstants);
            mD3DDeviceContext1->DSGetConstantBuffers1(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT,
                mBackupState.DSConstantBuffers, mBackupState.DSConstantBufferFirstConstants, mBackupState.DSConstantBufferNumConstants);
            mD3DDeviceContext1->CSGetConstantBuffers1(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT,
                mBackupState.CSConstantBuffers, mBackupState.CSConstantBufferFirstConstants, mBackupState.CSConstantBufferNumConstants);
        }
        else
        {
            mD3DDeviceContext->VSGetConstantBuffers(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT, mBackupState.VSConstantBuffers);
            mD3DDeviceContext->PSGetConstantBuffers(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT, mBackupState.PSConstantBuffers);
            mD3DDeviceContext->GSGetConstantBuffers(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT, mBackupState.GSConstantBuffers);
            mD3DDeviceContext->HSGetConstantBuffers(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT, mBackupState.HSConstantBuffers);
            mD3DDeviceContext->DSGetConstantBuffers(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT, mBackupState.DSConstantBuffers);
            mD3DDeviceContext->CSGetConstantBuffers(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT, mBackupState.CSConstantBuffers);
        }

        // 所有采样器
        mD3DDeviceContext->VSGetSamplers(0, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT, mBackupState.VSSamplers);
        mD3DDeviceContext->PSGetSamplers(0, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT, mBackupState.PSSamplers);
        mD3DDeviceContext->GSGetSamplers(0, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT, mBackupState.GSSamplers);
        mD3DDeviceContext->HSGetSamplers(0, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT, mBackupState.HSSamplers);
        mD3DDeviceContext->DSGetSamplers(0, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT, mBackupState.DSSamplers);
        mD3DDeviceContext->CSGetSamplers(0, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT, mBackupState.CSSamplers);

        // 输入布局
        mD3DDeviceContext->IAGetInputLayout(&mBackupState.InputLayout);

        // 顶点缓冲区和索引缓冲区
        mD3DDeviceContext->IAGetVertexBuffers(0, D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT, mBackupState.VertexBuffers, mBackupState.VertexBufferStrides, mBackupState.VertexBufferOffsets);
        mD3DDeviceContext->IAGetIndexBuffer(&mBackupState.IndexBuffer, &mBackupState.IndexBufferFormat, &mBackupState.IndexBufferOffset);

        // 拓扑结构
        mD3DDeviceContext->IAGetPrimitiveTopology(&mBackupState.PrimitiveTopology);

        // 混合状态、深度模版状态、光栅化状态
        mD3DDeviceContext->OMGetBlendState(&mBackupState.BlendState, mBackupState.BlendFactor, &mBackupState.SampleMask);
        mD3DDeviceContext->OMGetDepthStencilState(&mBackupState.DepthStencilState, &mBackupState.StencilRef);
        mD3DDeviceContext->RSGetState(&mBackupState.RasterizerState);

        // 备份完成后，解绑所有 SRV 和 RTV，避免后续 OMSetRenderTargets 时
        // 新的 RTV 与残留的 SRV 指向同一资源导致 D3D11 HAZARD 警告。
        // reset() 还原时会把备份的状态设回去。PS UAV 不在备份里，由 mBoundPSUAVs 跟踪
        ID3D11ShaderResourceView* nullSRVs[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT] = {};
        mD3DDeviceContext->PSSetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, nullSRVs);
        mD3DDeviceContext->VSSetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, nullSRVs);

        bindOutputMerger(0, nullptr, nullptr);
    }

    //--------------------------------------------------------------------------

    void D3D11Context::clearPSUAVs()
    {
        for (uint32_t slot = 0; slot < mBoundPSUAVCount; ++slot)
        {
            D3D_SAFE_RELEASE(mBoundPSUAVs[slot]);
        }
        mBoundPSUAVCount = 0;
    }

    //--------------------------------------------------------------------------

    void D3D11Context::dropConflictingPSUAVs(UINT numRTVs)
    {
        const uint32_t count = std::min<uint32_t>(numRTVs, mBoundPSUAVCount);
        for (uint32_t slot = 0; slot < count; ++slot)
        {
            if (mBoundPSUAVs[slot] != nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Pixel shader UAV at slot [%u] conflicts with %u color outputs "
                    "and is unbound, pixel shader UAVs must start at u%u !", slot, numRTVs, numRTVs);
                D3D_SAFE_RELEASE(mBoundPSUAVs[slot]);
            }
        }

        while (mBoundPSUAVCount > 0 && mBoundPSUAVs[mBoundPSUAVCount - 1] == nullptr)
        {
            --mBoundPSUAVCount;
        }
    }

    //--------------------------------------------------------------------------

    namespace
    {
        /// OMSetRenderTargetsAndUnorderedAccessViews 的计数器数组，-1 表示保留当前计数
        struct KeepUAVCounts
        {
            UINT values[D3D11_1_UAV_SLOT_COUNT];
            KeepUAVCounts() { std::fill(std::begin(values), std::end(values), (UINT)kKeepUAVCounter); }
        };

        const UINT *keepUAVCounts()
        {
            static const KeepUAVCounts counts;
            return counts.values;
        }
    }

    void D3D11Context::bindOutputMerger(UINT numRTVs, ID3D11RenderTargetView * const *rtvs, ID3D11DepthStencilView *dsv)
    {
        while (numRTVs > 0 && rtvs[numRTVs - 1] == nullptr)
        {
            --numRTVs;
        }
        mBoundRTVCount = numRTVs;

        if (!mCapabilities.supportsPixelShaderUnorderedAccess)
        {
            mD3DDeviceContext->OMSetRenderTargets(numRTVs, numRTVs > 0 ? rtvs : nullptr, dsv);
            return;
        }

        dropConflictingPSUAVs(numRTVs);
        const UINT numUAVs = (mBoundPSUAVCount > numRTVs) ? (mBoundPSUAVCount - numRTVs) : 0;
        mD3DDeviceContext->OMSetRenderTargetsAndUnorderedAccessViews(numRTVs, numRTVs > 0 ? rtvs : nullptr, dsv,
            numRTVs, numUAVs, numUAVs > 0 ? &mBoundPSUAVs[numRTVs] : nullptr, keepUAVCounts());
    }

    //--------------------------------------------------------------------------

    void D3D11Context::submitPSUnorderedAccessViews(const UINT *initialCounts)
    {
        dropConflictingPSUAVs(mBoundRTVCount);
        const UINT start = mBoundRTVCount;
        const UINT numUAVs = (mBoundPSUAVCount > start) ? (mBoundPSUAVCount - start) : 0;
        mD3DDeviceContext->OMSetRenderTargetsAndUnorderedAccessViews(D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL,
            nullptr, nullptr, start, numUAVs, numUAVs > 0 ? &mBoundPSUAVs[start] : nullptr,
            (initialCounts != nullptr ? initialCounts : keepUAVCounts()) + start);
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setRenderTarget(RenderWindow *renderWindow, RenderTexture *depthStencil, const TextureSubresource &depthSub,
        uint32_t depthReadOnly)
    {
        D3D11RenderWindow *pD3DRenderWindow = static_cast<D3D11RenderWindow*>(renderWindow->getRHIRenderWindow());
        D3D11PixelBuffer2D *pD3DDepthStencil = nullptr;
        if (depthStencil != nullptr)
        {
            pD3DDepthStencil = static_cast<D3D11PixelBuffer2D*>(depthStencil->getPixelBuffer()->getRHIResource().get());
        }
        auto lambda = [this](const D3D11RenderWindowPtr &pD3DRenderWindow, const D3D11PixelBuffer2DPtr &pD3DDepthStencil,
            const TextureSubresource &depthSub, uint32_t depthReadOnly)
        {
            backupRenderState();
            for (uint32_t i = 0; i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i)
            {
                mBoundColorBuffers[i] = nullptr;
            }
            mBoundColorBufferCount = 0;
            // 外挂的 RenderTexture 优先，没有时退回窗口自带的深度模板附件
            ID3D11DepthStencilView *pD3DDSView = (pD3DDepthStencil != nullptr)
                ? getD3DDSView(pD3DDepthStencil.get(), depthSub, depthReadOnly, "setRenderTarget") : pD3DRenderWindow->D3DDSView;
            bindOutputMerger(1, &pD3DRenderWindow->D3DRTView, pD3DDSView);

            return T3D_OK;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, D3D11RenderWindowPtr(pD3DRenderWindow), D3D11PixelBuffer2DPtr(pD3DDepthStencil),
            depthSub, depthReadOnly);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setRenderTarget(const RenderTexturePtr *renderTextures, uint32_t numOfTextures, RenderTexture *depthStencil,
        const TextureSubresource *colorSubs, const TextureSubresource &depthSub, uint32_t depthReadOnly)
    {
        if (numOfTextures > T3D_MAX_RENDER_TARGET)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "setRenderTarget : color attachment count %u exceeds T3D_MAX_RENDER_TARGET (%u) !",
                numOfTextures, T3D_MAX_RENDER_TARGET);
            return T3D_ERR_OUT_OF_BOUND;
        }

        using D3D11PixelBuffers = TArray<D3D11PixelBuffer2DPtr>;
        D3D11PixelBuffers colorBuffers(numOfTextures, nullptr);
        TextureSubresources subs(numOfTextures);
        for (uint32_t i = 0; i < numOfTextures; ++i)
        {
            if (renderTextures == nullptr || renderTextures[i] == nullptr
                || renderTextures[i]->getPixelBuffer() == nullptr
                || renderTextures[i]->getPixelBuffer()->getRHIResource() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "setRenderTarget : color attachment %u has no valid D3D11 resource !", i);
                return T3D_ERR_INVALID_POINTER;
            }
            colorBuffers[i] = smart_pointer_cast<D3D11PixelBuffer2D>(renderTextures[i]->getPixelBuffer()->getRHIResource());
            subs[i] = (colorSubs != nullptr) ? colorSubs[i] : TextureSubresource{};
        }
        D3D11PixelBuffer2D *pD3DDepthStencil = nullptr;
        if (depthStencil != nullptr)
        {
            if (depthStencil->getPixelBuffer() == nullptr || depthStencil->getPixelBuffer()->getRHIResource() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "setRenderTarget : depth-stencil attachment has no valid D3D11 resource !");
                return T3D_ERR_INVALID_POINTER;
            }
            pD3DDepthStencil = static_cast<D3D11PixelBuffer2D*>(depthStencil->getPixelBuffer()->getRHIResource().get());
        }

        // 子资源在入队时拷贝，调用方之后改 RenderTarget 上的子资源不会影响这次绑定
        auto lambda = [this](const D3D11PixelBuffers &colorBuffers, const TextureSubresources &subs,
            const D3D11PixelBuffer2DPtr &pD3DDepthStencil, const TextureSubresource &depthSub, uint32_t depthReadOnly)
        {
            backupRenderState();
            for (uint32_t i = 0; i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i)
            {
                mBoundColorBuffers[i] = (i < colorBuffers.size()) ? colorBuffers[i] : nullptr;
            }
            mBoundColorBufferCount = static_cast<uint32_t>(colorBuffers.size());
            TArray<ID3D11RenderTargetView*> pD3DRTViews(colorBuffers.size(), nullptr);
   
            for (size_t i = 0; i < colorBuffers.size(); ++i)
            {
                pD3DRTViews[i] = getD3DRTView(colorBuffers[i].get(), subs[i], "setRenderTarget");
            }
            
            UINT uNumOfRTViews = static_cast<UINT>(pD3DRTViews.size());
            ID3D11RenderTargetView * const * ppD3DRTViews = nullptr;
            if (uNumOfRTViews > 0)
            {
                ppD3DRTViews = &pD3DRTViews[0];
            }

            ID3D11DepthStencilView *pD3DDSView = nullptr;
            if (pD3DDepthStencil != nullptr)
            {
                pD3DDSView = getD3DDSView(pD3DDepthStencil.get(), depthSub, depthReadOnly, "setRenderTarget");
            }
            bindOutputMerger(uNumOfRTViews, ppD3DRTViews, pD3DDSView);
            
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, colorBuffers, subs, D3D11PixelBuffer2DPtr(pD3DDepthStencil), depthSub, depthReadOnly);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setRenderTarget(RenderTarget *renderTarget)
    {
        if (renderTarget == nullptr)
        {
            return resetRenderTarget();
        }

        TResult ret = mCapabilities.checkRenderTarget(LOG_TAG_D3D11RENDERER, "setRenderTarget", renderTarget);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        switch (renderTarget->getType())
        {
        case RenderTarget::Type::E_RT_WINDOW:
            {
                ret = setRenderTarget(renderTarget->getRenderWindow(), renderTarget->getDepthStencil(),
                    renderTarget->getDepthStencilSubresource(), renderTarget->getDepthStencilReadOnly());
            }
            break;
        case RenderTarget::Type::E_RT_TEXTURE:
            {
                const uint32_t numRT = std::min<uint32_t>(renderTarget->getNumOfRenderTextures(), T3D_MAX_RENDER_TARGET);
                TextureSubresource colorSubs[T3D_MAX_RENDER_TARGET];
                for (uint32_t i = 0; i < numRT; ++i)
                {
                    colorSubs[i] = renderTarget->getColorSubresource(i);
                }
                ret = setRenderTarget(renderTarget->getRenderTextures(), numRT,
                    renderTarget->getDepthStencil(), colorSubs, renderTarget->getDepthStencilSubresource(),
                    renderTarget->getDepthStencilReadOnly());
            }
            break;
        default:
            T3D_ASSERT(false);
            ret = T3D_ERR_INVALID_PARAM;
            break;
        }

        if (T3D_SUCCEEDED(ret))
        {
            mCurrentRenderTarget = renderTarget;
        }
        
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::resetRenderTarget()
    {
        mCurrentRenderTarget = nullptr;

        auto lambda = [this]()
        { 
            for (uint32_t i = 0; i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i)
            {
                mBoundColorBuffers[i] = nullptr;
            }
            mBoundColorBufferCount = 0;
            bindOutputMerger(0, nullptr, nullptr);
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda);
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setViewport(const Viewport &viewport)
    {
        Real width, height;
        
        if (mCurrentRenderTarget != nullptr)
        {
            if (mCurrentRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
            {
                // 渲染窗口
                width = static_cast<Real>(mCurrentRenderTarget->getRenderWindow()->getDescriptor().Width);
                height = static_cast<Real>(mCurrentRenderTarget->getRenderWindow()->getDescriptor().Height);
            }
            else
            {
                // 渲染纹理，尺寸取所选 mip 的尺寸
                uint32_t w = 0, h = 0;
                if (!mCurrentRenderTarget->getAttachmentSize(w, h))
                {
                    T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER, "D3D11Context::setViewport: no color texture and depth stencil texture !");
                    return T3D_OK;
                }
                width = static_cast<Real>(w);
                height = static_cast<Real>(h);
            }
        }
        else
        {
            T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER, "D3D11Context::setViewport: no render target");
            return T3D_OK;
        }
        
        auto lambda = [this](const Viewport &vp, Real width, Real height)
        {
            D3D11_VIEWPORT d3dViewport = {};
            d3dViewport.TopLeftX = vp.Left * width;
            d3dViewport.TopLeftY = vp.Top * height;
            d3dViewport.Width = vp.Width * width;
            d3dViewport.Height = vp.Height * height;
            d3dViewport.MinDepth = 0.0f;
            d3dViewport.MaxDepth = 1.0f;
            mD3DDeviceContext->RSSetViewports(1, &d3dViewport);
            return T3D_OK;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, viewport, width, height);
    }
    
    //--------------------------------------------------------------------------

    TResult D3D11Context::setScissorRect(int32_t x, int32_t y, uint32_t width, uint32_t height)
    {
        auto lambda = [this](int32_t x, int32_t y, uint32_t width, uint32_t height)
        {
            D3D11_RECT rect;
            rect.left = x;
            rect.top = y;
            rect.right = x + static_cast<LONG>(width);
            rect.bottom = y + static_cast<LONG>(height);
            mD3DDeviceContext->RSSetScissorRects(1, &rect);
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, x, y, width, height);
    }
    
    //--------------------------------------------------------------------------
    
    TResult D3D11Context::clearColor(const ColorRGBA &color)
    {
        TResult ret = T3D_OK;

        if (mCurrentRenderTarget == nullptr)
            return ret;

        if (mCurrentRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            ret = clearColor(mCurrentRenderTarget->getRenderWindow(), color);
        }
        else
        {
            if (mCurrentRenderTarget->getNumOfRenderTextures() > 0)
            {
                ret = clearColor(mCurrentRenderTarget.get(), color);
            }
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::clearColor(uint32_t attachmentIndex, const ColorRGBA &color)
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        const TResult checkRet = RHICapabilities::checkClearColorAttachment(
            LOG_TAG_D3D11RENDERER, "clearColor", mCurrentRenderTarget.get(), attachmentIndex);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        if (mCurrentRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            return clearColor(mCurrentRenderTarget->getRenderWindow(), color);
        }

        D3D11PixelBuffer2DPtr pixelBuffer = smart_pointer_cast<D3D11PixelBuffer2D>(
            mCurrentRenderTarget->getRenderTexture(attachmentIndex)->getPixelBuffer()->getRHIResource());
        const TextureSubresource sub = mCurrentRenderTarget->getColorSubresource(attachmentIndex);

        auto lambda = [this](const D3D11PixelBuffer2DPtr &pD3DPixelBuffer, const TextureSubresource &sub, const ColorRGBA &color)
        {
            const float clr[4] = { color.red(), color.green(), color.blue(), color.alpha() };
            ID3D11RenderTargetView *rtv = getD3DRTView(pD3DPixelBuffer.get(), sub, "clearColor");
            if (rtv != nullptr)
            {
                mD3DDeviceContext->ClearRenderTargetView(rtv, clr);
                markResolveDirty(pD3DPixelBuffer.get());
            }
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, pixelBuffer, sub, color);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::clearColor(const ColorArray &colors)
    {
        if (mCurrentRenderTarget == nullptr || colors.empty())
            return T3D_OK;

        const uint32_t colorCount = static_cast<uint32_t>(colors.size());
        const TResult checkRet = RHICapabilities::checkClearColorArray(
            LOG_TAG_D3D11RENDERER, "clearColor", mCurrentRenderTarget.get(), colorCount);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        if (mCurrentRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            return clearColor(mCurrentRenderTarget->getRenderWindow(), colors[0]);
        }

        using D3D11PixelBuffers = TArray<D3D11PixelBuffer2DPtr>;
        D3D11PixelBuffers pixelBuffers(colorCount, nullptr);
        TextureSubresources subs(colorCount);
        for (uint32_t i = 0; i < colorCount; ++i)
        {
            const TResult attachRet = RHICapabilities::checkClearColorAttachment(
                LOG_TAG_D3D11RENDERER, "clearColor", mCurrentRenderTarget.get(), i);
            if (T3D_FAILED(attachRet))
            {
                return attachRet;
            }
            pixelBuffers[i] = smart_pointer_cast<D3D11PixelBuffer2D>(
                mCurrentRenderTarget->getRenderTexture(i)->getPixelBuffer()->getRHIResource());
            subs[i] = mCurrentRenderTarget->getColorSubresource(i);
        }

        auto lambda = [this](const D3D11PixelBuffers &pD3DPixelBuffers, const TextureSubresources &subs, const ColorArray &colors)
        {
            for (size_t i = 0; i < pD3DPixelBuffers.size(); ++i)
            {
                if (pD3DPixelBuffers[i] == nullptr)
                    continue;
                ID3D11RenderTargetView *rtv = getD3DRTView(pD3DPixelBuffers[i].get(), subs[i], "clearColor");
                if (rtv != nullptr)
                {
                    const float clr[4] = { colors[i].red(), colors[i].green(), colors[i].blue(), colors[i].alpha() };
                    mD3DDeviceContext->ClearRenderTargetView(rtv, clr);
                    markResolveDirty(pD3DPixelBuffers[i].get());
                }
            }
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, pixelBuffers, subs, colors);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::clearColorRect(uint32_t attachmentIndex, const ColorRGBA &color, const ClearRect &rect)
    {
        if (!mCapabilities.supportsClearColorRect)
        {
            T3D_RHI_UNSUPPORTED(supportsClearColorRect);
        }

        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        uint32_t cx = 0, cy = 0, cw = 0, ch = 0, targetH = 0;
        const TResult checkRet = RHICapabilities::checkClearColorRect(
            LOG_TAG_D3D11RENDERER, "clearColorRect", mCurrentRenderTarget.get(), attachmentIndex, rect,
            cx, cy, cw, ch, targetH);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }
        if (cw == 0 || ch == 0)
        {
            return T3D_OK;
        }

        D3D11_RECT d3dRect {};
        d3dRect.left = static_cast<LONG>(cx);
        d3dRect.top = static_cast<LONG>(cy);
        d3dRect.right = static_cast<LONG>(cx + cw);
        d3dRect.bottom = static_cast<LONG>(cy + ch);

        if (mCurrentRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            D3D11RenderWindow *pD3DRenderWindow = static_cast<D3D11RenderWindow*>(
                mCurrentRenderTarget->getRenderWindow()->getRHIRenderWindow());
            auto lambda = [this](const D3D11RenderWindowPtr &pD3DRenderWindow, const ColorRGBA &color, D3D11_RECT d3dRect)
            {
                const float clr[4] = { color.red(), color.green(), color.blue(), color.alpha() };
                mD3DDeviceContext1->ClearView(pD3DRenderWindow->D3DRTView, clr, &d3dRect, 1);
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda, D3D11RenderWindowPtr(pD3DRenderWindow), color, d3dRect);
        }

        D3D11PixelBuffer2DPtr pixelBuffer = smart_pointer_cast<D3D11PixelBuffer2D>(
            mCurrentRenderTarget->getRenderTexture(attachmentIndex)->getPixelBuffer()->getRHIResource());
        const TextureSubresource sub = mCurrentRenderTarget->getColorSubresource(attachmentIndex);

        auto lambda = [this](const D3D11PixelBuffer2DPtr &pD3DPixelBuffer, const TextureSubresource &sub,
            const ColorRGBA &color, D3D11_RECT d3dRect)
        {
            ID3D11RenderTargetView *rtv = getD3DRTView(pD3DPixelBuffer.get(), sub, "clearColorRect");
            if (rtv != nullptr)
            {
                const float clr[4] = { color.red(), color.green(), color.blue(), color.alpha() };
                mD3DDeviceContext1->ClearView(rtv, clr, &d3dRect, 1);
                markResolveDirty(pD3DPixelBuffer.get());
            }
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, pixelBuffer, sub, color, d3dRect);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::clearColor(RenderWindow *window, const ColorRGBA &color)
    {
        D3D11RenderWindow *pD3DRenderWindow = static_cast<D3D11RenderWindow*>(window->getRHIRenderWindow());
        auto lambda = [this](const D3D11RenderWindowPtr &pD3DRenderWindow, const ColorRGBA &color)
        {
            const float clr[4] = { color.red(), color.green(), color.blue(), color.alpha() };
            mD3DDeviceContext->ClearRenderTargetView(pD3DRenderWindow->D3DRTView, clr);
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, D3D11RenderWindowPtr(pD3DRenderWindow), color);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::clearColor(RenderTarget *renderTarget, const ColorRGBA &color)
    {
        using D3D11PixelBuffers = TArray<D3D11PixelBuffer2DPtr>;
        const uint32_t numOfTextures = renderTarget->getNumOfRenderTextures();
        D3D11PixelBuffers pixelBuffers(numOfTextures, nullptr);
        TextureSubresources subs(numOfTextures);
        for (uint32_t i = 0; i < numOfTextures; ++i)
        {
            const RenderTexturePtr &rt = renderTarget->getRenderTexture(i);
            if (rt != nullptr && rt->getPixelBuffer() != nullptr)
            {
                pixelBuffers[i] = smart_pointer_cast<D3D11PixelBuffer2D>(rt->getPixelBuffer()->getRHIResource());
            }
            subs[i] = renderTarget->getColorSubresource(i);
        }
        
        auto lambda = [this](const D3D11PixelBuffers &pD3DPixelBuffers, const TextureSubresources &subs, const ColorRGBA &color)
        {
            const float clr[4] = { color.red(), color.green(), color.blue(), color.alpha() };
            for (size_t i = 0; i < pD3DPixelBuffers.size(); ++i)
            {
                if (pD3DPixelBuffers[i] == nullptr)
                    continue;
                // 与绑定时同一个视图，只清所选的 mip / 层
                ID3D11RenderTargetView *rtv = getD3DRTView(pD3DPixelBuffers[i].get(), subs[i], "clearColor");
                if (rtv != nullptr)
                {
                    mD3DDeviceContext->ClearRenderTargetView(rtv, clr);
                    markResolveDirty(pD3DPixelBuffers[i].get());
                }
            }
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, pixelBuffers, subs, color);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::clearDepth(Real depth)
    {
        return clearDepthStencilView(D3D11_CLEAR_DEPTH, depth, 0);
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::clearDepthStencil(Real depth, uint32_t stencil)
    {
        return clearDepthStencilView(D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, depth, static_cast<uint8_t>(stencil));
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::clearStencil(uint32_t stencil)
    {
        return clearDepthStencilView(D3D11_CLEAR_STENCIL, 1.0f, static_cast<uint8_t>(stencil));
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::clearDepthStencilView(uint32_t clearFlags, Real depth, uint8_t stencil)
    {
        if (mCurrentRenderTarget == nullptr)
        {
            return T3D_OK;
        }

        const uint32_t parts = RHICapabilities::filterDepthStencilClear(LOG_TAG_D3D11RENDERER, "clearDepthStencil",
            mCurrentRenderTarget.get(),
            ((clearFlags & D3D11_CLEAR_DEPTH) != 0 ? kReadOnlyDepth : 0) | ((clearFlags & D3D11_CLEAR_STENCIL) != 0 ? kReadOnlyStencil : 0));
        clearFlags = ((parts & kReadOnlyDepth) != 0 ? D3D11_CLEAR_DEPTH : 0) | ((parts & kReadOnlyStencil) != 0 ? D3D11_CLEAR_STENCIL : 0);
        if (clearFlags == 0)
        {
            return T3D_OK;
        }

        if (mCurrentRenderTarget->getDepthStencil() != nullptr)
        {
            D3D11PixelBuffer2D *pD3DPixelBuffer = static_cast<D3D11PixelBuffer2D*>(mCurrentRenderTarget->getDepthStencil()->getPixelBuffer()->getRHIResource().get());
            auto lambda = [this](const D3D11PixelBuffer2DPtr &pD3DPixelBuffer, const TextureSubresource &sub, uint32_t clearFlags, const Real &depth, uint8_t stencil)
            {
                ID3D11DepthStencilView *dsv = getD3DDSView(pD3DPixelBuffer.get(), sub, kDepthStencilWritable, "clearDepthStencil");
                if (dsv != nullptr)
                {
                    mD3DDeviceContext->ClearDepthStencilView(dsv, clearFlags, depth, stencil);
                }
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda, D3D11PixelBuffer2DPtr(pD3DPixelBuffer), mCurrentRenderTarget->getDepthStencilSubresource(),
                clearFlags, depth, stencil);
        }

        if (mCurrentRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            // 没挂外部深度纹理时，清除窗口自带的深度模板附件
            D3D11RenderWindow *pD3DRenderWindow = static_cast<D3D11RenderWindow*>(mCurrentRenderTarget->getRenderWindow()->getRHIRenderWindow());
            auto lambda = [this](const D3D11RenderWindowPtr &pD3DRenderWindow, uint32_t clearFlags, const Real &depth, uint8_t stencil)
            {
                if (pD3DRenderWindow->D3DDSView != nullptr)
                {
                    mD3DDeviceContext->ClearDepthStencilView(pD3DRenderWindow->D3DDSView, clearFlags, depth, stencil);
                }
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda, D3D11RenderWindowPtr(pD3DRenderWindow), clearFlags, depth, stencil);
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIBlendStatePtr D3D11Context::createBlendState(BlendState *state)
    {
        const BlendDesc &desc = state->getStateDesc();
        if (!mCapabilities.checkBlendDesc(LOG_TAG_D3D11RENDERER, "createBlendState", desc))
        {
            return nullptr;
        }

        D3D11BlendStatePtr d3dState = D3D11BlendState::create();
        D3D11_BLEND_DESC d3dDesc;
        memset(&d3dDesc, 0, sizeof(d3dDesc));
        d3dDesc.AlphaToCoverageEnable = desc.AlphaToCoverageEnable;
        d3dDesc.IndependentBlendEnable = desc.IndependentBlendEnable;
        for (uint32_t i = 0; i < BlendDesc::kMaxRenderTarget; ++i)
        {
            auto &dst = d3dDesc.RenderTarget[i];
            const auto &src = desc.RenderTargetStates[i];
            dst.BlendEnable = src.BlendEnable;
            dst.SrcBlend = D3D11Mapping::get(src.SrcBlend);
            dst.DestBlend = D3D11Mapping::get(src.DestBlend);
            dst.BlendOp = D3D11Mapping::get(src.BlendOp);
            dst.SrcBlendAlpha = D3D11Mapping::getAlphaBlend(src.SrcBlendAlpha);
            dst.DestBlendAlpha = D3D11Mapping::getAlphaBlend(src.DstBlendAlpha);
            dst.BlendOpAlpha = D3D11Mapping::get(src.BlendOpAlpha);
            dst.RenderTargetWriteMask = D3D11Mapping::get(static_cast<BlendColorWriteMask>(src.ColorMask));
        }
        
        auto lambda = [this](const D3D11_BLEND_DESC &d3dDesc, const D3D11BlendStatePtr &d3dState)
        {
            TResult ret = T3D_OK;

            do
            {
                ID3D11BlendState *pD3DState = nullptr;
                HRESULT hr = mD3DDevice->CreateBlendState(&d3dDesc, &pD3DState);
                if (FAILED(hr))
                {
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create blend state ! DX ERROR [%d]", hr);
                    ret = T3D_ERR_D3D11_CREATE_BLEND_STATE;
                    break;
                }

                d3dState->D3DBlendState = pD3DState;
            } while (false);
            
            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, d3dDesc, D3D11BlendStatePtr(d3dState));
        if (T3D_FAILED(ret))
        {
            d3dState = nullptr;
        }
        
        return d3dState;
    }

    //--------------------------------------------------------------------------
    
    RHIDepthStencilStatePtr D3D11Context::createDepthStencilState(DepthStencilState *state)
    {
        D3D11DepthStencilStatePtr d3dState = D3D11DepthStencilState::create();

        const DepthStencilDesc &desc = state->getStateDesc();
        D3D11_DEPTH_STENCIL_DESC d3dDesc;
        memset(&d3dDesc, 0, sizeof(d3dDesc));
        d3dDesc.DepthEnable = desc.DepthTestEnable;
        d3dDesc.DepthWriteMask = (desc.DepthWriteEnable ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO);
        d3dDesc.DepthFunc = D3D11Mapping::get(desc.DepthFunc);
        d3dDesc.StencilEnable = desc.StencilEnable;
        d3dDesc.StencilReadMask = desc.StencilReadMask;
        d3dDesc.StencilWriteMask = desc.StencilWriteMask;
        d3dDesc.FrontFace.StencilFunc = D3D11Mapping::get(desc.FrontFace.StencilFunc);
        d3dDesc.FrontFace.StencilDepthFailOp = D3D11Mapping::get(desc.FrontFace.StencilDepthFailOp);
        d3dDesc.FrontFace.StencilFailOp = D3D11Mapping::get(desc.FrontFace.StencilFailOp);
        d3dDesc.FrontFace.StencilPassOp = D3D11Mapping::get(desc.FrontFace.StencilPassOp);
        d3dDesc.BackFace.StencilFunc = D3D11Mapping::get(desc.BackFace.StencilFunc);
        d3dDesc.BackFace.StencilDepthFailOp = D3D11Mapping::get(desc.BackFace.StencilDepthFailOp);
        d3dDesc.BackFace.StencilFailOp = D3D11Mapping::get(desc.BackFace.StencilFailOp);
        d3dDesc.BackFace.StencilPassOp = D3D11Mapping::get(desc.BackFace.StencilPassOp);

        d3dState->StencilRef = desc.StencilRef;

        auto lambda = [this](const D3D11_DEPTH_STENCIL_DESC &d3dDesc, const D3D11DepthStencilStatePtr &d3dState)
        {
            TResult ret = T3D_OK;

            do
            {
                ID3D11DepthStencilState *pD3DState = nullptr;
                HRESULT hr = mD3DDevice->CreateDepthStencilState(&d3dDesc, &pD3DState);
                if (FAILED(hr))
                {
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create depth stencil state ! DX ERROR [%d]", hr);
                    ret = T3D_ERR_D3D11_CREATE_DEPTH_STENCIL_STATE;
                    break;
                }

                d3dState->D3DDepthStencilState = pD3DState;
            } while (false);
            
            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, d3dDesc, D3D11DepthStencilStatePtr(d3dState));
        if (T3D_FAILED(ret))
        {
            d3dState = nullptr;
        }
        
        return d3dState;
    }

    //--------------------------------------------------------------------------
    
    RHIRasterizerStatePtr D3D11Context::createRasterizerState(RasterizerState *state)
    {
        D3D11RasterizerStatePtr d3dState = D3D11RasterizerState::create();

        const RasterizerDesc &desc = state->getStateDesc();
        D3D11_RASTERIZER_DESC d3dDesc;
        memset(&d3dDesc, 0, sizeof(d3dDesc));
        d3dDesc.FillMode = D3D11Mapping::get(desc.FillMode);
        d3dDesc.CullMode = D3D11Mapping::get(desc.CullMode);
        d3dDesc.FrontCounterClockwise = desc.FrontAnticlockwise;
        d3dDesc.DepthBias = static_cast<INT>(desc.DepthBias);
        d3dDesc.DepthBiasClamp = desc.DepthBiasClamp;
        d3dDesc.SlopeScaledDepthBias = desc.SlopeScaledDepthBias;
        d3dDesc.DepthClipEnable = desc.DepthClipEnable; // 启用深度裁剪
        d3dDesc.ScissorEnable = desc.ScissorEnable; // 禁用剪裁测试
        d3dDesc.MultisampleEnable = desc.MultisampleEnable; // 禁用多采样
        d3dDesc.AntialiasedLineEnable = desc.AntialiasedLineEnable; // 禁用抗锯齿线条
        
        auto lambda = [this](const D3D11_RASTERIZER_DESC &d3dDesc, const D3D11RasterizerStatePtr &d3dState)
        {
            TResult ret = T3D_OK;

            do
            {
                ID3D11RasterizerState *pD3DState = nullptr;
                HRESULT hr = mD3DDevice->CreateRasterizerState(&d3dDesc, &pD3DState);
                if (FAILED(hr))
                {
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create rasterizer state ! DX ERROR [%d]", hr);
                    ret = T3D_ERR_D3D11_CREATE_RASTERIZER_STATE;
                    break;
                }

                d3dState->D3DRasterizerState = pD3DState;
            } while (false);
            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, d3dDesc, d3dState);
        if (T3D_FAILED(ret))
        {
            d3dState = nullptr;
        }
        
        return d3dState;
    }

    //--------------------------------------------------------------------------
    
    RHISamplerStatePtr D3D11Context::createSamplerState(SamplerState *state)
    {
        if (state == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "createSamplerState : sampler state is null !");
            return nullptr;
        }

        const SamplerDesc &desc = state->getStateDesc();
        if (!mCapabilities.checkSamplerDesc(LOG_TAG_D3D11RENDERER, "createSamplerState", desc))
        {
            return nullptr;
        }

        D3D11SamplerStatePtr d3dState = D3D11SamplerState::create();

        D3D11_SAMPLER_DESC d3dDesc;
        memset(&d3dDesc, 0, sizeof(d3dDesc));
        d3dDesc.Filter = D3D11Mapping::get(desc.MinFilter, desc.MagFilter, desc.MipFilter,
            desc.IsComparison, desc.ReductionMode);
        d3dDesc.AddressU = D3D11Mapping::get(desc.AddressU); // 设置U方向寻址模式为环绕
        d3dDesc.AddressV = D3D11Mapping::get(desc.AddressV); // 设置V方向寻址模式为环绕
        d3dDesc.AddressW = D3D11Mapping::get(desc.AddressW); // 设置W方向寻址模式为环绕
        d3dDesc.MipLODBias = desc.MipLODBias;
        d3dDesc.MaxAnisotropy = desc.MaxAnisotropy;
        d3dDesc.ComparisonFunc = D3D11Mapping::get(desc.CompareFunc);
        d3dDesc.BorderColor[0] = desc.BorderColor.red();
        d3dDesc.BorderColor[1] = desc.BorderColor.green();
        d3dDesc.BorderColor[2] = desc.BorderColor.blue();
        d3dDesc.BorderColor[3] = desc.BorderColor.alpha();
        d3dDesc.MinLOD = desc.MinLOD;
        d3dDesc.MaxLOD = desc.MaxLOD;

        auto lambda = [this](const D3D11_SAMPLER_DESC &d3dDesc, const D3D11SamplerStatePtr &d3dState)
        {
            TResult ret = T3D_OK;

            do
            {
                ID3D11SamplerState *pD3DState = nullptr;
                HRESULT hr = mD3DDevice->CreateSamplerState(&d3dDesc, &pD3DState);
                if (FAILED(hr))
                {
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create sampler state ! DX ERROR [%d]", hr);
                    ret = T3D_ERR_D3D11_CREATE_SAMPLER_STATE;
                    break;
                }

                d3dState->D3DSamplerState = pD3DState;
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, d3dDesc, d3dState);
        if (T3D_FAILED(ret))
        {
            d3dState = nullptr;
        }
        
        return d3dState;
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setBlendState(BlendState *state)
    {
        if (state == nullptr || state->getRHIState() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "setBlendState : blend state has no D3D11 object !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_D3D11RENDERER, "setBlendState",
            state->getStateDesc(), mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](const D3D11BlendStatePtr &d3dState)
        {
            mD3DDeviceContext->OMSetBlendState(d3dState->D3DBlendState, mBlendConstant, 0xFFFFFFFF);
            return T3D_OK;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, smart_pointer_cast<D3D11BlendState>(state->getRHIState()));
        if (T3D_SUCCEEDED(ret))
        {
            mCurrentBlendUsesDualSource = RHICapabilities::usesDualSourceBlend(state->getStateDesc());
        }
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setBlendConstant(const ColorRGBA &color)
    {
        auto lambda = [this](const ColorRGBA &color)
        {
            mBlendConstant[0] = color.red();
            mBlendConstant[1] = color.green();
            mBlendConstant[2] = color.blue();
            mBlendConstant[3] = color.alpha();

            // D3D11 的混合常量和混合状态是一起设置的，换常量时沿用当前的混合状态
            ID3D11BlendState *pCurState = nullptr;
            UINT sampleMask = 0xFFFFFFFF;
            mD3DDeviceContext->OMGetBlendState(&pCurState, nullptr, &sampleMask);
            mD3DDeviceContext->OMSetBlendState(pCurState, mBlendConstant, sampleMask);
            D3D_SAFE_RELEASE(pCurState);
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, color);
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setDepthStencilState(DepthStencilState *state)
    {
        auto lambda = [this](const D3D11DepthStencilStatePtr &d3dState)
        {
            mD3DDeviceContext->OMSetDepthStencilState(d3dState->D3DDepthStencilState, d3dState->StencilRef);
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, smart_pointer_cast<D3D11DepthStencilState>(state->getRHIState()));
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setRasterizerState(RasterizerState *state)
    {
        auto lambda = [this](const D3D11RasterizerStatePtr &d3dState)
        {
            mD3DDeviceContext->RSSetState(d3dState->D3DRasterizerState);
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, smart_pointer_cast<D3D11RasterizerState>(state->getRHIState()));
    }

    //--------------------------------------------------------------------------

    RHIVertexDeclarationPtr D3D11Context::createVertexDeclaration(VertexDeclaration *decl)
    {
        D3D11VertexDeclarationPtr d3dDecl = D3D11VertexDeclaration::create();

        do
        {
            using D3D11InputDescs = TArray<D3D11_INPUT_ELEMENT_DESC>;
            D3D11InputDescs d3dDescs(decl->getAttributeCount());
            for (uint32_t i = 0; i < decl->getAttributeCount(); ++i)
            {
                const VertexAttribute &attrib = decl->getAttributes()[i];
                d3dDescs[i].SemanticName = D3D11Mapping::get(attrib.getSemantic());
                d3dDescs[i].SemanticIndex = (UINT)attrib.getSemanticIndex();
                d3dDescs[i].Format = D3D11Mapping::get(attrib.getType());
                d3dDescs[i].InputSlot = (UINT)attrib.getSlot();
                d3dDescs[i].AlignedByteOffset = (UINT)attrib.getOffset();

                if (attrib.getInputRate() == VertexAttribute::InputRate::kPerInstance)
                {
                    d3dDescs[i].InputSlotClass = D3D11_INPUT_PER_INSTANCE_DATA;
                    // stepRate 为 0 时 D3D11 会按「整批实例共用一份数据」处理，
                    // 而引擎语义的默认值是每实例步进一次，所以要补成 1
                    d3dDescs[i].InstanceDataStepRate = attrib.getInstanceStepRate() != 0
                        ? (UINT)attrib.getInstanceStepRate() : 1;
                }
                else
                {
                    d3dDescs[i].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
                    d3dDescs[i].InstanceDataStepRate = 0;
                }
            }
            
            auto lambda = [this](const D3D11InputDescs &d3dDescs, const D3D11VertexDeclarationPtr &d3dDecl, const ShaderVariantPtr &vertexShader)
            {
                TResult ret = T3D_OK;

                do
                {
                    ID3D11InputLayout *pD3DInputLayout = nullptr;
                    size_t bytesLength = 0;
                    char *bytes = vertexShader->getBytesCode(bytesLength);
                    HRESULT hr = mD3DDevice->CreateInputLayout(d3dDescs.data(), (UINT)d3dDescs.size(), bytes, bytesLength, &pD3DInputLayout);
                    if (FAILED(hr))
                    {
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create input layout ! DX ERROR [%d]", hr);
                        ret = T3D_ERR_D3D11_CREATE_INPUT_LAYOUT;
                        break;
                    }

                    d3dDecl->D3D11InputLayout = pD3DInputLayout;
                } while (false);
                
                return ret;
            };

            TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, d3dDescs, d3dDecl, ShaderVariantPtr(decl->getVertexShader()));
            if (T3D_FAILED(ret))
            {
                d3dDecl = nullptr;
                break;
            }
        } while (false);
        
        return d3dDecl;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setVertexDeclaration(VertexDeclaration *decl)
    {
        auto lambda = [this](const D3D11VertexDeclarationPtr &d3dDecl)
        {
            mD3DDeviceContext->IASetInputLayout(d3dDecl->D3D11InputLayout);
            return T3D_OK;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, smart_pointer_cast<D3D11VertexDeclaration>(decl->getRHIResource()));
    }

    //--------------------------------------------------------------------------
    
    RHIVertexBufferPtr D3D11Context::createVertexBuffer(VertexBuffer *buffer)
    {
        if (!checkCreateBufferSize("createVertexBuffer", buffer->getBufferSize()))
        {
            return nullptr;
        }

        D3D11VertexBufferPtr d3dBuffer = D3D11VertexBuffer::create();

        do
        {
            D3D11_USAGE d3dUsage;
            uint32_t d3dAccess = 0;

            TResult ret = D3D11Mapping::get(buffer->getUsage(), buffer->getCPUAccessMode(), d3dUsage, d3dAccess);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to mapping usage & cpu access mode when create vertex buffer !");
                d3dBuffer = nullptr;
                break;
            }
            
            const uint32_t gpuAccess = buffer->getGPUAccess();
            if ((gpuAccess & kGPUUnorderedAccess) != 0 && d3dUsage != D3D11_USAGE_DEFAULT)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Vertex buffer with unordered access requires "
                    "Usage::kStatic !");
                d3dBuffer = nullptr;
                break;
            }

            D3D11_BUFFER_DESC d3dDesc;
            memset(&d3dDesc, 0, sizeof(d3dDesc));
            d3dDesc.Usage = d3dUsage;
            d3dDesc.ByteWidth = (UINT)buffer->getBufferSize();
            d3dDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER | D3D11Mapping::getBindFlags(gpuAccess);
            d3dDesc.CPUAccessFlags = d3dAccess;
            // 顶点缓冲要同时充当 compute 的 I/O，只能走 Raw 视图，
            // structured 的 MiscFlag 与 D3D11_BIND_VERTEX_BUFFER 互斥
            d3dDesc.MiscFlags = (gpuAccess & (kGPUShaderResource | kGPUUnorderedAccess)) != 0
                ? D3D11Mapping::getBufferMiscFlags(StructuredBufferKind::kByteAddress, gpuAccess)
                : D3D11Mapping::getBufferMiscFlags(StructuredBufferKind::kTyped, gpuAccess);
            
            auto lambda = [this](const D3D11_BUFFER_DESC &d3dDesc, const D3D11VertexBufferPtr &d3dBuffer, const VertexBufferPtr &buffer)
            {
                TResult ret = T3D_OK;
                
                do
                {
                    // 创建顶点缓冲区子资源数据
                    D3D11_SUBRESOURCE_DATA initData;
                    memset(&initData, 0, sizeof(initData));
                    D3D11_SUBRESOURCE_DATA *pInitData = nullptr;

                    if (buffer->getBuffer().Data != nullptr)
                    {
                        initData.pSysMem = buffer->getBuffer().Data;
                        initData.SysMemPitch = 0;
                        initData.SysMemSlicePitch = 0;
                        pInitData = &initData;
                    }

                    ID3D11Buffer *pD3DBuffer = nullptr;
                    HRESULT hr = mD3DDevice->CreateBuffer(&d3dDesc, pInitData, &pD3DBuffer);
                    if (FAILED(hr))
                    {
                        ret = handleDeviceError(hr, "ID3D11Device::CreateBuffer(VertexBuffer)")
                            ? T3D_ERR_RENDER_DEVICE_LOST : T3D_ERR_D3D11_CREATE_BUFFER;
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create vertex buffer ! DX ERROR [0x%08lX]",
                            static_cast<unsigned long>(hr));
                        break;
                    }

                    d3dBuffer->D3DBuffer = pD3DBuffer;

                    ret = buildBufferViews(pD3DBuffer, StructuredBufferKind::kByteAddress,
                        PixelFormat::E_PF_UNKNOWN, 4, d3dDesc.ByteWidth / 4, buffer->getGPUAccess(),
                        false, false, &d3dBuffer->D3DSRView, &d3dBuffer->D3DUAView);
                    if (T3D_FAILED(ret))
                    {
                        break;
                    }
                } while (false);
                
                return ret;
            };

            ret = ENQUEUE_UNIQUE_COMMAND(lambda, d3dDesc, d3dBuffer, VertexBufferPtr(buffer));
            if (T3D_FAILED(ret))
            {
                d3dBuffer = nullptr;
                break;
            }
        } while (false);
        
        return d3dBuffer;
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setVertexBuffers(uint32_t startSlot, const VertexBuffers &buffers, const VertexStrides &strides, const VertexOffsets &offsets)
    {
        if (static_cast<uint64_t>(startSlot) + buffers.size() > D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "setVertexBuffers : slots [%u, %llu) exceed %u vertex buffer slots !",
                startSlot, static_cast<unsigned long long>(startSlot) + buffers.size(),
                D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT);
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](uint32_t startSlot, const VertexBuffers &buffers, const VertexStrides &strides, const VertexOffsets &offsets)
        {
            TResult ret = T3D_OK;

            ID3D11Buffer *vbuffers[D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT] = {};
            for (uint32_t i = 0; i < buffers.size(); ++i)
            {
                const auto &vb = buffers[i];
                vbuffers[i] = (vb != nullptr && vb->getRHIResource() != nullptr)
                    ? smart_pointer_cast<D3D11VertexBuffer>(vb->getRHIResource())->D3DBuffer : nullptr;
            }

            mD3DDeviceContext->IASetVertexBuffers(startSlot, (UINT)buffers.size(), vbuffers, strides.data(), offsets.data());

            return ret;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, startSlot, buffers, strides, offsets);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setVertexBuffer(uint32_t slot, VertexBuffer *buffer, uint32_t stride, uint32_t offset)
    {
        if (slot >= D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "setVertexBuffer : slot [%u] exceeds %u vertex buffer slots !",
                slot, D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT);
            return T3D_ERR_INVALID_PARAM;
        }

        D3D11VertexBufferPtr d3dVB;
        if (buffer != nullptr && buffer->getRHIResource() != nullptr)
        {
            d3dVB = smart_pointer_cast<D3D11VertexBuffer>(buffer->getRHIResource());
        }

        auto lambda = [this](uint32_t slot, const D3D11VertexBufferPtr &d3dVB, uint32_t stride, uint32_t offset)
        {
            ID3D11Buffer *d3dBuf = (d3dVB != nullptr) ? d3dVB->D3DBuffer : nullptr;
            const UINT uStride = static_cast<UINT>(stride);
            const UINT uOffset = static_cast<UINT>(offset);
            mD3DDeviceContext->IASetVertexBuffers(slot, 1, &d3dBuf, &uStride, &uOffset);
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, slot, d3dVB, stride, offset);
    }

    //--------------------------------------------------------------------------
    
    RHIIndexBufferPtr D3D11Context::createIndexBuffer(IndexBuffer *buffer)
    {
        if (!checkCreateBufferSize("createIndexBuffer", buffer->getBufferSize()))
        {
            return nullptr;
        }

        D3D11IndexBufferPtr d3dBuffer = D3D11IndexBuffer::create();

        do
        {
            D3D11_USAGE d3dUsage;
            uint32_t d3dAccess = 0;

            TResult ret = D3D11Mapping::get(buffer->getUsage(), buffer->getCPUAccessMode(), d3dUsage, d3dAccess);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to mapping usage & cpu access mode when create index buffer !");
                d3dBuffer = nullptr;
                break;
            }
            
            const uint32_t gpuAccess = buffer->getGPUAccess();
            if ((gpuAccess & kGPUUnorderedAccess) != 0 && d3dUsage != D3D11_USAGE_DEFAULT)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Index buffer with unordered access requires "
                    "Usage::kStatic !");
                d3dBuffer = nullptr;
                break;
            }

            D3D11_BUFFER_DESC d3dDesc;
            memset(&d3dDesc, 0, sizeof(d3dDesc));
            d3dDesc.Usage = d3dUsage;
            d3dDesc.ByteWidth = (UINT)buffer->getBufferSize();
            d3dDesc.BindFlags = D3D11_BIND_INDEX_BUFFER | D3D11Mapping::getBindFlags(gpuAccess);
            d3dDesc.CPUAccessFlags = d3dAccess;
            d3dDesc.MiscFlags = (gpuAccess & (kGPUShaderResource | kGPUUnorderedAccess)) != 0
                ? D3D11Mapping::getBufferMiscFlags(StructuredBufferKind::kByteAddress, gpuAccess)
                : D3D11Mapping::getBufferMiscFlags(StructuredBufferKind::kTyped, gpuAccess);
            
            auto lambda = [this](const D3D11_BUFFER_DESC &d3dDesc, const D3D11IndexBufferPtr &d3dBuffer, const IndexBufferPtr &buffer)
            {
                TResult ret = T3D_OK;
                
                do
                {
                    // 创建索引缓冲区子资源数据
                    D3D11_SUBRESOURCE_DATA initData;
                    memset(&initData, 0, sizeof(initData));
                    D3D11_SUBRESOURCE_DATA *pInitData = nullptr;

                    if (buffer->getBuffer().Data != nullptr)
                    {
                        initData.pSysMem = buffer->getBuffer().Data;
                        initData.SysMemPitch = 0;
                        initData.SysMemSlicePitch = 0;
                        pInitData = &initData;
                    }

                    ID3D11Buffer *pD3DBuffer = nullptr;
                    HRESULT hr = mD3DDevice->CreateBuffer(&d3dDesc, pInitData, &pD3DBuffer);
                    if (FAILED(hr))
                    {
                        ret = handleDeviceError(hr, "ID3D11Device::CreateBuffer(IndexBuffer)")
                            ? T3D_ERR_RENDER_DEVICE_LOST : T3D_ERR_D3D11_CREATE_BUFFER;
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create index buffer ! DX ERROR [0x%08lX]",
                            static_cast<unsigned long>(hr));
                        break;
                    }

                    d3dBuffer->D3DBuffer = pD3DBuffer;

                    ret = buildBufferViews(pD3DBuffer, StructuredBufferKind::kByteAddress,
                        PixelFormat::E_PF_UNKNOWN, 4, d3dDesc.ByteWidth / 4, buffer->getGPUAccess(),
                        false, false, &d3dBuffer->D3DSRView, &d3dBuffer->D3DUAView);
                    if (T3D_FAILED(ret))
                    {
                        break;
                    }
                } while (false);
                
                return ret;
            };

            ret = ENQUEUE_UNIQUE_COMMAND(lambda, d3dDesc, d3dBuffer, IndexBufferPtr(buffer));
            if (T3D_FAILED(ret))
            {
                d3dBuffer = nullptr;
                break;
            }
        } while (false);
        
        return d3dBuffer;
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setIndexBuffer(IndexBuffer *buffer)
    {
        D3D11IndexBufferPtr d3dIndexBuffer;
        DXGI_FORMAT d3dFormat = DXGI_FORMAT_R16_UINT;
        if (buffer != nullptr && buffer->getRHIResource() != nullptr)
        {
            d3dIndexBuffer = smart_pointer_cast<D3D11IndexBuffer>(buffer->getRHIResource());
            d3dFormat = D3D11Mapping::get(buffer->getIndexType());
        }
        
        auto lambda = [this](DXGI_FORMAT d3dFormat, const D3D11IndexBufferPtr &d3dIndexBuffer)
        {
            mD3DDeviceContext->IASetIndexBuffer(d3dIndexBuffer != nullptr ? d3dIndexBuffer->D3DBuffer : nullptr, d3dFormat, 0);
            return T3D_OK;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, d3dFormat, d3dIndexBuffer);
    }

    //--------------------------------------------------------------------------
    
    RHIConstantBufferPtr D3D11Context::createConstantBuffer(ConstantBuffer *buffer)
    {
        if (!checkCreateBufferSize("createConstantBuffer", buffer->getBufferSize()))
        {
            return nullptr;
        }

        D3D11ConstantBufferPtr d3dBuffer = D3D11ConstantBuffer::create();

        do
        {
            D3D11_USAGE d3dUsage;
            uint32_t d3dAccess = 0;

            TResult ret = D3D11Mapping::get(buffer->getUsage(), buffer->getCPUAccessMode(), d3dUsage, d3dAccess);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to mapping usage & cpu access mode when create constant buffer !");
                d3dBuffer = nullptr;
                break;
            }
            
            D3D11_BUFFER_DESC d3dDesc;
            memset(&d3dDesc, 0, sizeof(d3dDesc));
            d3dDesc.Usage = d3dUsage;
            d3dDesc.ByteWidth = (UINT)buffer->getBufferSize();
            d3dDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            d3dDesc.CPUAccessFlags = d3dAccess;
            
            auto lambda = [this](const D3D11_BUFFER_DESC &d3dDesc, const D3D11ConstantBufferPtr &d3dBuffer, const ConstantBufferPtr &buffer)
            {
                TResult ret = T3D_OK;
                
                do
                {
                    D3D11_SUBRESOURCE_DATA initData;
                    memset(&initData, 0, sizeof(initData));
                    initData.pSysMem = buffer->getBuffer().Data;
                    initData.SysMemPitch = 0;
                    initData.SysMemSlicePitch = 0;

                    ID3D11Buffer *pD3DBuffer = nullptr;
                    D3D11_SUBRESOURCE_DATA *pInitData = (buffer->getBuffer().Data != nullptr) ? &initData : nullptr;
                    HRESULT hr = mD3DDevice->CreateBuffer(&d3dDesc, pInitData, &pD3DBuffer);
                    if (FAILED(hr))
                    {
                        ret = handleDeviceError(hr, "ID3D11Device::CreateBuffer(ConstantBuffer)")
                            ? T3D_ERR_RENDER_DEVICE_LOST : T3D_ERR_D3D11_CREATE_BUFFER;
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create constant buffer ! DX ERROR [0x%08lX]",
                            static_cast<unsigned long>(hr));
                        break;
                    }

                    d3dBuffer->D3DBuffer = pD3DBuffer;
                } while (false);

                return ret;
            };

            ret = ENQUEUE_UNIQUE_COMMAND(lambda, d3dDesc, d3dBuffer, ConstantBufferPtr(buffer));
            if (T3D_FAILED(ret))
            {
                d3dBuffer = nullptr;
                break;
            }
        } while (false);
        
        return d3dBuffer;
    }

    //--------------------------------------------------------------------------

    RHIStructuredBufferPtr D3D11Context::createStructuredBuffer(StructuredBuffer *buffer)
    {
        D3D11StructuredBufferPtr d3dBuffer = D3D11StructuredBuffer::create();

        do
        {
            D3D11_USAGE d3dUsage;
            uint32_t d3dAccess = 0;

            TResult ret = D3D11Mapping::get(buffer->getUsage(), buffer->getCPUAccessMode(), d3dUsage, d3dAccess);
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to mapping usage & cpu access mode when create structured buffer !");
                d3dBuffer = nullptr;
                break;
            }

            const StructuredBufferDesc &desc = buffer->getDescriptor();
            const uint32_t gpuAccess = buffer->getGPUAccess();

            if (desc.kind == StructuredBufferKind::kTyped && !checkCreateFormat("createStructuredBuffer", desc.format))
            {
                d3dBuffer = nullptr;
                break;
            }

            // D3D11 只允许 DEFAULT 资源建 UAV，DYNAMIC / IMMUTABLE / STAGING 一律 E_INVALIDARG
            if ((gpuAccess & kGPUUnorderedAccess) != 0 && d3dUsage != D3D11_USAGE_DEFAULT)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Structured buffer with unordered access requires "
                    "Usage::kStatic !");
                d3dBuffer = nullptr;
                break;
            }

            const size_t byteWidth = buffer->getGPUSizeInBytes();

            D3D11_BUFFER_DESC d3dDesc;
            memset(&d3dDesc, 0, sizeof(d3dDesc));
            d3dDesc.Usage = d3dUsage;
            d3dDesc.ByteWidth = (UINT)byteWidth;
            d3dDesc.BindFlags = D3D11Mapping::getBindFlags(gpuAccess);
            d3dDesc.CPUAccessFlags = d3dAccess;
            d3dDesc.MiscFlags = D3D11Mapping::getBufferMiscFlags(desc.kind, gpuAccess);
            if (desc.kind == StructuredBufferKind::kStructured)
            {
                d3dDesc.StructureByteStride = desc.elementSize;
            }

            auto lambda = [this](const D3D11_BUFFER_DESC &d3dDesc, const D3D11StructuredBufferPtr &d3dBuffer, const StructuredBufferPtr &buffer)
            {
                TResult ret = T3D_OK;

                do
                {
                    D3D11_SUBRESOURCE_DATA initData;
                    memset(&initData, 0, sizeof(initData));
                    D3D11_SUBRESOURCE_DATA *pInitData = nullptr;

                    if (buffer->getBuffer().Data != nullptr)
                    {
                        initData.pSysMem = buffer->getBuffer().Data;
                        pInitData = &initData;
                    }

                    ID3D11Buffer *pD3DBuffer = nullptr;
                    HRESULT hr = mD3DDevice->CreateBuffer(&d3dDesc, pInitData, &pD3DBuffer);
                    if (FAILED(hr))
                    {
                        ret = handleDeviceError(hr, "ID3D11Device::CreateBuffer(StructuredBuffer)")
                            ? T3D_ERR_RENDER_DEVICE_LOST : T3D_ERR_D3D11_CREATE_BUFFER;
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create structured buffer ! DX ERROR [0x%08lX]",
                            static_cast<unsigned long>(hr));
                        break;
                    }

                    d3dBuffer->D3DBuffer = pD3DBuffer;

                    const StructuredBufferDesc &desc = buffer->getDescriptor();
                    ret = buildBufferViews(pD3DBuffer, desc.kind, desc.format, desc.elementSize,
                        desc.elementCount, buffer->getGPUAccess(), desc.hasCounter, desc.isAppendConsume,
                        &d3dBuffer->D3DSRView, &d3dBuffer->D3DUAView);
                    if (T3D_FAILED(ret))
                    {
                        break;
                    }
                } while (false);

                return ret;
            };

            ret = ENQUEUE_UNIQUE_COMMAND(lambda, d3dDesc, d3dBuffer, StructuredBufferPtr(buffer));
            if (T3D_FAILED(ret))
            {
                d3dBuffer = nullptr;
                break;
            }
        } while (false);

        return d3dBuffer;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::buildBufferViews(ID3D11Buffer *d3dBuffer, StructuredBufferKind kind,
        PixelFormat format, uint32_t elementSize, uint32_t elementCount, uint32_t gpuAccess,
        bool hasCounter, bool isAppendConsume, ID3D11ShaderResourceView **outSRV,
        ID3D11UnorderedAccessView **outUAV)
    {
        if (outSRV != nullptr)
        {
            *outSRV = nullptr;
        }

        if (outUAV != nullptr)
        {
            *outUAV = nullptr;
        }

        if ((gpuAccess & (kGPUShaderResource | kGPUUnorderedAccess)) == 0)
        {
            return T3D_OK;
        }

        // Raw 视图按 4 字节寻址，元素数以字节总量换算；结构化与 typed 按元素个数
        const uint32_t byteWidth = elementSize * elementCount;
        const uint32_t numElements = (kind == StructuredBufferKind::kByteAddress)
            ? byteWidth / 4 : elementCount;

        // 这三种形态的 Format 是硬性约定，填错会在建视图时直接 E_INVALIDARG
        DXGI_FORMAT viewFormat = DXGI_FORMAT_UNKNOWN;
        switch (kind)
        {
        case StructuredBufferKind::kStructured:
            viewFormat = DXGI_FORMAT_UNKNOWN;
            break;
        case StructuredBufferKind::kByteAddress:
            viewFormat = DXGI_FORMAT_R32_TYPELESS;
            break;
        case StructuredBufferKind::kTyped:
            viewFormat = D3D11Mapping::get(format);
            break;
        }

        if ((gpuAccess & kGPUShaderResource) != 0 && outSRV != nullptr)
        {
            D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc;
            memset(&srvDesc, 0, sizeof(srvDesc));
            srvDesc.Format = viewFormat;
            // Raw 视图只有 BUFFEREX 维度支持，统一走 BUFFEREX 省一个分支
            srvDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
            srvDesc.BufferEx.FirstElement = 0;
            srvDesc.BufferEx.NumElements = numElements;
            srvDesc.BufferEx.Flags = (kind == StructuredBufferKind::kByteAddress)
                ? D3D11_BUFFEREX_SRV_FLAG_RAW : 0;

            HRESULT hr = mD3DDevice->CreateShaderResourceView(d3dBuffer, &srvDesc, outSRV);
            if (FAILED(hr))
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create buffer shader resource view ! "
                    "DX ERROR [%d]", hr);
                return T3D_ERR_D3D11_CREATE_SHADER_RESOURCE_VIEW;
            }
        }

        if ((gpuAccess & kGPUUnorderedAccess) != 0 && outUAV != nullptr)
        {
            D3D11_UNORDERED_ACCESS_VIEW_DESC uavDesc;
            memset(&uavDesc, 0, sizeof(uavDesc));
            uavDesc.Format = viewFormat;
            uavDesc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
            uavDesc.Buffer.FirstElement = 0;
            uavDesc.Buffer.NumElements = numElements;
            uavDesc.Buffer.Flags = 0;

            if (kind == StructuredBufferKind::kByteAddress)
            {
                uavDesc.Buffer.Flags |= D3D11_BUFFER_UAV_FLAG_RAW;
            }

            // APPEND 与 COUNTER 互斥，引擎侧已在 StructuredBuffer::validateDescriptor 保证
            if (isAppendConsume)
            {
                uavDesc.Buffer.Flags |= D3D11_BUFFER_UAV_FLAG_APPEND;
            }
            else if (hasCounter)
            {
                uavDesc.Buffer.Flags |= D3D11_BUFFER_UAV_FLAG_COUNTER;
            }

            HRESULT hr = mD3DDevice->CreateUnorderedAccessView(d3dBuffer, &uavDesc, outUAV);
            if (FAILED(hr))
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create buffer unordered access view ! "
                    "DX ERROR [%d]", hr);
                return T3D_ERR_D3D11_CREATE_UNORDERED_ACCESS_VIEW;
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::buildTextureUAView(ID3D11Resource *resource, TEXTURE_TYPE texType,
        DXGI_FORMAT format, uint32_t arraySize, uint32_t sampleCount,
        ID3D11UnorderedAccessView **outUAV)
    {
        *outUAV = nullptr;

        // MSAA 纹理没有 UAV 维度可用，静默跳过会让上层以为写成功了，所以要显式警告
        if (sampleCount > 1)
        {
            T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER, "MSAA texture cannot have an unordered access view, "
                "skip creating it !");
            return T3D_OK;
        }

        D3D11_UNORDERED_ACCESS_VIEW_DESC uavDesc;
        memset(&uavDesc, 0, sizeof(uavDesc));
        uavDesc.Format = format;

        switch (texType)
        {
        case TEXTURE_TYPE::TT_1D:
            {
                if (arraySize > 1)
                {
                    uavDesc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE1DARRAY;
                    uavDesc.Texture1DArray.MipSlice = 0;
                    uavDesc.Texture1DArray.FirstArraySlice = 0;
                    uavDesc.Texture1DArray.ArraySize = arraySize;
                }
                else
                {
                    uavDesc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE1D;
                    uavDesc.Texture1D.MipSlice = 0;
                }
            }
            break;
        case TEXTURE_TYPE::TT_2D:
        case TEXTURE_TYPE::TT_CUBE:
            {
                // Cubemap 的 UAV 只能按 2D 数组表达，6 * 立方体个数就是数组层数
                if (arraySize > 1)
                {
                    uavDesc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2DARRAY;
                    uavDesc.Texture2DArray.MipSlice = 0;
                    uavDesc.Texture2DArray.FirstArraySlice = 0;
                    uavDesc.Texture2DArray.ArraySize = arraySize;
                }
                else
                {
                    uavDesc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
                    uavDesc.Texture2D.MipSlice = 0;
                }
            }
            break;
        case TEXTURE_TYPE::TT_3D:
            {
                uavDesc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE3D;
                uavDesc.Texture3D.MipSlice = 0;
                uavDesc.Texture3D.FirstWSlice = 0;
                uavDesc.Texture3D.WSize = (UINT)-1;
            }
            break;
        default:
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Unsupported texture type [%d] for unordered "
                    "access view !", (int32_t)texType);
                return T3D_ERR_D3D11_CREATE_UNORDERED_ACCESS_VIEW;
            }
        }

        HRESULT hr = mD3DDevice->CreateUnorderedAccessView(resource, &uavDesc, outUAV);
        if (FAILED(hr))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create texture unordered access view ! "
                "DX ERROR [%d]", hr);
            return T3D_ERR_D3D11_CREATE_UNORDERED_ACCESS_VIEW;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::buildSubresourceData(const uint8_t *data, size_t dataSize, PixelFormat format, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevels, uint32_t arraySize, TArray<D3D11_SUBRESOURCE_DATA> &outSubresources)
    {
        outSubresources.clear();

        if (data == nullptr || dataSize == 0)
        {
            // 不上传初始数据，调用方给 CreateTextureXD 传 nullptr
            return T3D_OK;
        }

        if (PixelFormatUtil::getBytesPerBlock(format) == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "buildSubresourceData : unsupported pixel format [%d] !", format);
            return T3D_ERR_INVALID_PARAM;
        }

        mipLevels = std::max<uint32_t>(1, mipLevels);
        arraySize = std::max<uint32_t>(1, arraySize);

        // 先累加一遍需要的字节数，不足就直接拒绝，避免 D3D11 读到野内存
        const size_t required = PixelFormatUtil::getMipChainSize(format, width, height, depth, mipLevels) * arraySize;

        if (required > dataSize)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "buildSubresourceData : data is not enough ! expected [%zu] actual [%zu]", required, dataSize);
            return T3D_ERR_INVALID_PARAM;
        }

        outSubresources.resize(static_cast<size_t>(arraySize) * mipLevels);

        const uint8_t *cursor = data;
        for (uint32_t slice = 0; slice < arraySize; ++slice)
        {
            for (uint32_t level = 0; level < mipLevels; ++level)
            {
                const uint32_t mipW = std::max<uint32_t>(1, width >> level);
                const uint32_t mipH = std::max<uint32_t>(1, height >> level);
                const uint32_t mipD = std::max<uint32_t>(1, depth >> level);
                // 压缩格式的一行是一行 4x4 块，不足 4 的末级 mip 也占一整块
                const uint32_t rowPitch = static_cast<uint32_t>(PixelFormatUtil::getRowPitch(format, mipW));
                const uint32_t slicePitch = rowPitch * PixelFormatUtil::getRowCount(format, mipH);

                // D3D11 的子资源索引恒为 arraySlice * mipLevels + mipLevel
                D3D11_SUBRESOURCE_DATA &sub = outSubresources[static_cast<size_t>(slice) * mipLevels + level];
                sub.pSysMem = cursor;
                sub.SysMemPitch = rowPitch;
                sub.SysMemSlicePitch = slicePitch;

                cursor += static_cast<size_t>(slicePitch) * mipD;
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    /**
     * \brief 深拷贝一份 CPU 像素数据，并把子资源数组里的 pSysMem 重定向到副本
     * \param [in] src : 调用方的原始数据，subresources 里的指针都落在这块内存内
     * \param [in,out] subresources : 待重定向的子资源数组，为空时不做任何事
     * \param [out] owned : 副本，由 RHI 线程上的 lambda 在末尾 release
     * \remarks 多线程模式下命令延后执行，原始数据届时可能已被上层释放，故必须复制
     */
    static void cloneSubresourceData(const Buffer &src, TArray<D3D11_SUBRESOURCE_DATA> &subresources, Buffer &owned)
    {
        if (subresources.empty() || src.Data == nullptr || src.DataSize == 0)
        {
            return;
        }

        owned.DataSize = src.DataSize;
        owned.Data = T3D_POD_NEW_ARRAY(uint8_t, src.DataSize);
        memcpy(owned.Data, src.Data, src.DataSize);

        for (auto &sub : subresources)
        {
            const ptrdiff_t offset = static_cast<const uint8_t *>(sub.pSysMem) - src.Data;
            sub.pSysMem = owned.Data + offset;
        }
    }

    //--------------------------------------------------------------------------

    /**
     * \brief 复制初始像素；RGB24 扩成 D3D11 实际使用的 4 字节布局
     */
    static void ownInitialTextureData(const Buffer &src, PixelFormat format,
        uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevels, uint32_t arraySize,
        TArray<D3D11_SUBRESOURCE_DATA> &subresources, Buffer &owned)
    {
        if (subresources.empty() || src.Data == nullptr || src.DataSize == 0)
        {
            return;
        }

        if (!PixelFormatUtil::isPacked24Bit(format))
        {
            cloneSubresourceData(src, subresources, owned);
            return;
        }

        if (!PixelFormatUtil::expandPacked24BitMipChain(format, src.Data, src.DataSize,
                width, height, depth, mipLevels, arraySize, owned))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "ownInitialTextureData : failed to expand packed 24-bit format [%s] !",
                PixelFormatUtil::getName(format));
            subresources.clear();
            return;
        }

        uint8_t *cursor = owned.Data;
        mipLevels = std::max<uint32_t>(1, mipLevels);
        arraySize = std::max<uint32_t>(1, arraySize);
        for (uint32_t slice = 0; slice < arraySize; ++slice)
        {
            for (uint32_t level = 0; level < mipLevels; ++level)
            {
                const uint32_t mipW = std::max<uint32_t>(1, width >> level);
                const uint32_t mipH = std::max<uint32_t>(1, height >> level);
                const uint32_t mipD = std::max<uint32_t>(1, depth >> level);
                D3D11_SUBRESOURCE_DATA &sub = subresources[static_cast<size_t>(slice) * mipLevels + level];
                sub.pSysMem = cursor;
                sub.SysMemPitch = mipW * 4u;
                sub.SysMemSlicePitch = mipW * 4u * mipH;
                cursor += static_cast<size_t>(sub.SysMemSlicePitch) * mipD;
            }
        }
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer1DPtr D3D11Context::createPixelBuffer1D(PixelBuffer1D *buffer)
    {
        const auto &desc = buffer->getDescriptor();

        if (!RHICapabilities::checkTextureLayout(LOG_TAG_D3D11RENDERER, "createPixelBuffer1D",
                1, desc.width, 1, 1, desc.arraySize, desc.mipmaps, false, 1))
        {
            return nullptr;
        }
        if (!checkCreateFormat("createPixelBuffer1D", desc.format)
            || !mCapabilities.checkCompressedTextureFormat(LOG_TAG_D3D11RENDERER, "createPixelBuffer1D", desc.format,
                1, desc.width, 1, 1, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        D3D11_USAGE d3dUsage;
        uint32_t d3dAccess = 0;
        if (T3D_FAILED(D3D11Mapping::get(buffer->getUsage(), buffer->getCPUAccessMode(), d3dUsage, d3dAccess)))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "createPixelBuffer1D : invalid usage [%d] / access mode [%u] !", buffer->getUsage(), buffer->getCPUAccessMode());
            return nullptr;
        }

        // MipLevels = 0 在 D3D11 里是「自动生成完整 mip 链」的特殊语义，与引擎语义不一致
        const uint32_t mipLevels = std::max<uint32_t>(1, desc.mipmaps);
        const uint32_t arraySize = std::max<uint32_t>(1, desc.arraySize);

        TArray<D3D11_SUBRESOURCE_DATA> subresources;
        if (T3D_FAILED(buildSubresourceData(desc.buffer.Data, desc.buffer.DataSize, desc.format, desc.width, 1, 1, mipLevels, arraySize, subresources)))
        {
            return nullptr;
        }

        Buffer ownedBuffer;
        ownInitialTextureData(desc.buffer, desc.format, desc.width, 1, 1, mipLevels, arraySize, subresources, ownedBuffer);
        if (desc.buffer.Data != nullptr && desc.buffer.DataSize > 0 && subresources.empty())
        {
            ownedBuffer.release();
            return nullptr;
        }

        const uint32_t gpuAccess = buffer->getGPUAccess();
        if ((gpuAccess & kGPUUnorderedAccess) != 0 && d3dUsage != D3D11_USAGE_DEFAULT)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "createPixelBuffer1D : unordered access requires "
                "Usage::kStatic !");
            return nullptr;
        }

        D3D11_TEXTURE1D_DESC d3dDesc = D3D11Mapping::get(desc);
        d3dDesc.MipLevels = mipLevels;
        d3dDesc.ArraySize = arraySize;
        d3dDesc.Format = D3D11Mapping::getResourceFormat(desc.format, (gpuAccess & kGPUUnorderedAccess) != 0);
        d3dDesc.Usage = d3dUsage;
        d3dDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11Mapping::getBindFlags(gpuAccess);
        d3dDesc.CPUAccessFlags = d3dAccess;
        d3dDesc.MiscFlags = 0;

        const DXGI_FORMAT uavFormat = D3D11Mapping::getUAVFormat(desc.format);

        D3D11_SHADER_RESOURCE_VIEW_DESC d3dSRVDesc;
        memset(&d3dSRVDesc, 0, sizeof(d3dSRVDesc));
        d3dSRVDesc.Format = D3D11Mapping::get(desc.format);
        if (arraySize > 1)
        {
            d3dSRVDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE1DARRAY;
            d3dSRVDesc.Texture1DArray.MostDetailedMip = 0;
            d3dSRVDesc.Texture1DArray.MipLevels = mipLevels;
            d3dSRVDesc.Texture1DArray.FirstArraySlice = 0;
            d3dSRVDesc.Texture1DArray.ArraySize = arraySize;
        }
        else
        {
            d3dSRVDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE1D;
            d3dSRVDesc.Texture1D.MostDetailedMip = 0;
            d3dSRVDesc.Texture1D.MipLevels = mipLevels;
        }

        D3D11PixelBuffer1DPtr d3dBuffer = D3D11PixelBuffer1D::create();
        d3dBuffer->setCreationState(RHIResource::CreationState::kPending);
        const String debugName = buffer->getDebugName();

        auto lambda = [this, uavFormat](const D3D11_TEXTURE1D_DESC &d3dDesc, const D3D11_SHADER_RESOURCE_VIEW_DESC &d3dSRVDesc, const D3D11PixelBuffer1DPtr &d3dBuffer, TArray<D3D11_SUBRESOURCE_DATA> &subresources, Buffer &ownedBuffer, const String &debugName)
        {
            TResult ret = T3D_OK;

            do
            {
                ID3D11Texture1D *pD3DTex1D = nullptr;
                HRESULT hr = mD3DDevice->CreateTexture1D(&d3dDesc, subresources.empty() ? nullptr : subresources.data(), &pD3DTex1D);
                if (FAILED(hr))
                {
                    ret = handleDeviceError(hr, "ID3D11Device::CreateTexture1D")
                        ? T3D_ERR_RENDER_DEVICE_LOST : T3D_ERR_D3D11_CREATE_TEXTURE1D;
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create texture1d ! DX ERROR [0x%08lX]",
                        static_cast<unsigned long>(hr));
                    break;
                }

                ID3D11ShaderResourceView *pD3DSRView = nullptr;
                hr = mD3DDevice->CreateShaderResourceView(pD3DTex1D, &d3dSRVDesc, &pD3DSRView);
                if (FAILED(hr))
                {
                    D3D_SAFE_RELEASE(pD3DTex1D);
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create shader resource view for 1D texture ! DX ERROR [%d]", hr);
                    ret = T3D_ERR_D3D11_CREATE_SHADER_RESOURCE_VIEW;
                    break;
                }

                d3dBuffer->D3DTexture = pD3DTex1D;
                d3dBuffer->D3DSRView = pD3DSRView;

                if ((d3dDesc.BindFlags & D3D11_BIND_UNORDERED_ACCESS) != 0)
                {
                    ret = buildTextureUAView(pD3DTex1D, TEXTURE_TYPE::TT_1D, uavFormat,
                        d3dDesc.ArraySize, 1, &d3dBuffer->D3DUAView);
                    if (T3D_FAILED(ret))
                    {
                        break;
                    }
                }
            } while (false);

            ownedBuffer.release();

            if (T3D_SUCCEEDED(ret))
            {
                d3dBuffer->setCreationState(RHIResource::CreationState::kReady, T3D_OK);
            }
            else
            {
                d3dBuffer->SubViews.release();
                D3D_SAFE_RELEASE(d3dBuffer->D3DUAView);
                D3D_SAFE_RELEASE(d3dBuffer->D3DSRView);
                D3D_SAFE_RELEASE(d3dBuffer->D3DTexture);
                reportResourceCreationFailure(d3dBuffer.get(), ret, debugName,
                    "D3D11 createPixelBuffer1D failed on RHI execution");
            }

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, d3dDesc, d3dSRVDesc, d3dBuffer, subresources, ownedBuffer, debugName);
        if (T3D_FAILED(ret) || d3dBuffer->isFailed())
        {
            d3dBuffer = nullptr;
        }

        return d3dBuffer;
    }

    //--------------------------------------------------------------------------
    
    RHIPixelBuffer2DPtr D3D11Context::createPixelBuffer2D(PixelBuffer2D *buffer)
    {
        const auto &desc = buffer->getDescriptor();

        if (!RHICapabilities::checkTextureLayout(LOG_TAG_D3D11RENDERER, "createPixelBuffer2D",
                2, desc.width, desc.height, 1, desc.arraySize, desc.mipmaps, false, desc.sampleDesc.Count))
        {
            return nullptr;
        }
        if (!checkCreateFormat("createPixelBuffer2D", desc.format)
            || !mCapabilities.checkCompressedTextureFormat(LOG_TAG_D3D11RENDERER, "createPixelBuffer2D", desc.format,
                2, desc.width, desc.height, desc.sampleDesc.Count, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        D3D11_USAGE d3dUsage;
        uint32_t d3dAccess = 0;
        if (T3D_FAILED(D3D11Mapping::get(buffer->getUsage(), buffer->getCPUAccessMode(), d3dUsage, d3dAccess)))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "createPixelBuffer2D : invalid usage [%d] / access mode [%u] !", buffer->getUsage(), buffer->getCPUAccessMode());
            return nullptr;
        }

        const uint32_t mipLevels = std::max<uint32_t>(1, desc.mipmaps);
        const uint32_t arraySize = std::max<uint32_t>(1, desc.arraySize);
        const uint32_t sampleCount = std::max<uint32_t>(1, desc.sampleDesc.Count);

        if (sampleCount > 1)
        {
            if (mipLevels > 1)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "createPixelBuffer2D : MSAA texture cannot have mipmaps [%u] !", mipLevels);
                return nullptr;
            }
            if (desc.buffer.Data != nullptr && desc.buffer.DataSize > 0)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "createPixelBuffer2D : MSAA texture cannot have initial data !");
                return nullptr;
            }
            if (!checkCreateSamples("createPixelBuffer2D", mD3DDevice, desc.format, sampleCount))
            {
                return nullptr;
            }
        }

        TArray<D3D11_SUBRESOURCE_DATA> subresources;
        if (T3D_FAILED(buildSubresourceData(desc.buffer.Data, desc.buffer.DataSize, desc.format, desc.width, desc.height, 1, mipLevels, arraySize, subresources)))
        {
            return nullptr;
        }

        Buffer ownedBuffer;
        ownInitialTextureData(desc.buffer, desc.format, desc.width, desc.height, 1, mipLevels, arraySize, subresources, ownedBuffer);
        if (desc.buffer.Data != nullptr && desc.buffer.DataSize > 0 && subresources.empty())
        {
            ownedBuffer.release();
            return nullptr;
        }

        const uint32_t gpuAccess = buffer->getGPUAccess();
        if ((gpuAccess & kGPUUnorderedAccess) != 0 && d3dUsage != D3D11_USAGE_DEFAULT)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "createPixelBuffer2D : unordered access requires "
                "Usage::kStatic !");
            return nullptr;
        }

        D3D11_TEXTURE2D_DESC d3dDesc = D3D11Mapping::get(desc);
        d3dDesc.MipLevels = mipLevels;
        d3dDesc.ArraySize = arraySize;
        d3dDesc.SampleDesc.Count = sampleCount;
        d3dDesc.Usage = d3dUsage;
        d3dDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        d3dDesc.CPUAccessFlags = d3dAccess;
        d3dDesc.MiscFlags = 0;

        // MSAA 纹理没有 UAV 维度，请求了也只能忽略，这里就不要污染 BindFlags
        if (d3dDesc.SampleDesc.Count == 1)
        {
            d3dDesc.BindFlags |= D3D11Mapping::getBindFlags(gpuAccess);
        }
        else if ((gpuAccess & kGPUUnorderedAccess) != 0)
        {
            T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER, "createPixelBuffer2D : MSAA texture cannot have "
                "unordered access, ignore kGPUUnorderedAccess !");
        }

        d3dDesc.Format = D3D11Mapping::getResourceFormat(desc.format, (d3dDesc.BindFlags & D3D11_BIND_UNORDERED_ACCESS) != 0);
        const DXGI_FORMAT uavFormat = D3D11Mapping::getUAVFormat(desc.format);

        D3D11_SHADER_RESOURCE_VIEW_DESC d3dSRVDesc;
        memset(&d3dSRVDesc, 0, sizeof(d3dSRVDesc));
        d3dSRVDesc.Format = D3D11Mapping::get(desc.format);
        if (sampleCount > 1 && arraySize > 1)
        {
            d3dSRVDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMSARRAY;
            d3dSRVDesc.Texture2DMSArray.FirstArraySlice = 0;
            d3dSRVDesc.Texture2DMSArray.ArraySize = arraySize;
        }
        else if (sampleCount > 1)
        {
            d3dSRVDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
        }
        else if (arraySize > 1)
        {
            d3dSRVDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
            d3dSRVDesc.Texture2DArray.MostDetailedMip = 0;
            d3dSRVDesc.Texture2DArray.MipLevels = mipLevels;
            d3dSRVDesc.Texture2DArray.FirstArraySlice = 0;
            d3dSRVDesc.Texture2DArray.ArraySize = arraySize;
        }
        else
        {
            d3dSRVDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            d3dSRVDesc.Texture2D.MostDetailedMip = 0;
            d3dSRVDesc.Texture2D.MipLevels = mipLevels;
        }

        D3D11PixelBuffer2DPtr d3dBuffer = D3D11PixelBuffer2D::create();
        d3dBuffer->setCreationState(RHIResource::CreationState::kPending);
        const String debugName = buffer->getDebugName();

        auto lambda = [this, uavFormat](const D3D11_TEXTURE2D_DESC &d3dDesc, const D3D11_SHADER_RESOURCE_VIEW_DESC &d3dSRVDesc, const D3D11PixelBuffer2DPtr &d3dBuffer, TArray<D3D11_SUBRESOURCE_DATA> &subresources, Buffer &ownedBuffer, const String &debugName)
        {
            TResult ret = T3D_OK;

            do
            {
                ID3D11Texture2D *pD3DTex2D = nullptr;
                HRESULT hr = mD3DDevice->CreateTexture2D(&d3dDesc, subresources.empty() ? nullptr : subresources.data(), &pD3DTex2D);
                if (FAILED(hr))
                {
                    ret = handleDeviceError(hr, "ID3D11Device::CreateTexture2D")
                        ? T3D_ERR_RENDER_DEVICE_LOST : T3D_ERR_D3D11_CREATE_TEXTURE2D;
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create texture2d ! DX ERROR [0x%08lX]",
                        static_cast<unsigned long>(hr));
                    break;
                }
                
                ID3D11ShaderResourceView *pD3DSRView = nullptr;
                hr = mD3DDevice->CreateShaderResourceView(pD3DTex2D, &d3dSRVDesc, &pD3DSRView);
                if (FAILED(hr))
                {
                    D3D_SAFE_RELEASE(pD3DTex2D);
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create shader resource view for 2D texture ! DX ERROR [%d]", hr);
                    ret = T3D_ERR_D3D11_CREATE_SHADER_RESOURCE_VIEW;
                    break;
                }

                d3dBuffer->D3DTexture = pD3DTex2D;
                d3dBuffer->D3DSRView = pD3DSRView;

                if ((d3dDesc.BindFlags & D3D11_BIND_UNORDERED_ACCESS) != 0)
                {
                    ret = buildTextureUAView(pD3DTex2D, TEXTURE_TYPE::TT_2D, uavFormat,
                        d3dDesc.ArraySize, d3dDesc.SampleDesc.Count, &d3dBuffer->D3DUAView);
                    if (T3D_FAILED(ret))
                    {
                        break;
                    }
                }
            } while (false);

            ownedBuffer.release();

            if (T3D_SUCCEEDED(ret))
            {
                d3dBuffer->setCreationState(RHIResource::CreationState::kReady, T3D_OK);
            }
            else
            {
                d3dBuffer->SubViews.release();
                D3D_SAFE_RELEASE(d3dBuffer->D3DUAView);
                D3D_SAFE_RELEASE(d3dBuffer->D3DSRView);
                D3D_SAFE_RELEASE(d3dBuffer->D3DTexture);
                reportResourceCreationFailure(d3dBuffer.get(), ret, debugName,
                    "D3D11 createPixelBuffer2D failed on RHI execution");
            }

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, d3dDesc, d3dSRVDesc, d3dBuffer, subresources, ownedBuffer, debugName);
        if (T3D_FAILED(ret) || d3dBuffer->isFailed())
        {
            d3dBuffer = nullptr;
        }

        return d3dBuffer;
    }

    //--------------------------------------------------------------------------
    
    RHIPixelBuffer3DPtr D3D11Context::createPixelBuffer3D(PixelBuffer3D *buffer)
    {
        const auto &desc = buffer->getDescriptor();

        if (!RHICapabilities::checkTextureLayout(LOG_TAG_D3D11RENDERER, "createPixelBuffer3D",
                3, desc.width, desc.height, desc.depth, 1, desc.mipmaps, false, 1))
        {
            return nullptr;
        }
        if (!checkCreateFormat("createPixelBuffer3D", desc.format)
            || !mCapabilities.checkCompressedTextureFormat(LOG_TAG_D3D11RENDERER, "createPixelBuffer3D", desc.format,
                3, desc.width, desc.height, 1, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        D3D11_USAGE d3dUsage;
        uint32_t d3dAccess = 0;
        if (T3D_FAILED(D3D11Mapping::get(buffer->getUsage(), buffer->getCPUAccessMode(), d3dUsage, d3dAccess)))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "createPixelBuffer3D : invalid usage [%d] / access mode [%u] !", buffer->getUsage(), buffer->getCPUAccessMode());
            return nullptr;
        }

        const uint32_t mipLevels = std::max<uint32_t>(1, desc.mipmaps);

        // 3D 纹理不支持数组，arraySize 恒为 1
        TArray<D3D11_SUBRESOURCE_DATA> subresources;
        if (T3D_FAILED(buildSubresourceData(desc.buffer.Data, desc.buffer.DataSize, desc.format, desc.width, desc.height, desc.depth, mipLevels, 1, subresources)))
        {
            return nullptr;
        }

        Buffer ownedBuffer;
        ownInitialTextureData(desc.buffer, desc.format, desc.width, desc.height, desc.depth, mipLevels, 1, subresources, ownedBuffer);
        if (desc.buffer.Data != nullptr && desc.buffer.DataSize > 0 && subresources.empty())
        {
            ownedBuffer.release();
            return nullptr;
        }

        const uint32_t gpuAccess = buffer->getGPUAccess();
        if ((gpuAccess & kGPUUnorderedAccess) != 0 && d3dUsage != D3D11_USAGE_DEFAULT)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "createPixelBuffer3D : unordered access requires "
                "Usage::kStatic !");
            return nullptr;
        }

        D3D11_TEXTURE3D_DESC d3dDesc = D3D11Mapping::get(desc);
        d3dDesc.MipLevels = mipLevels;
        d3dDesc.Format = D3D11Mapping::getResourceFormat(desc.format, (gpuAccess & kGPUUnorderedAccess) != 0);
        d3dDesc.Usage = d3dUsage;
        d3dDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11Mapping::getBindFlags(gpuAccess);
        d3dDesc.CPUAccessFlags = d3dAccess;
        d3dDesc.MiscFlags = 0;

        const DXGI_FORMAT uavFormat = D3D11Mapping::getUAVFormat(desc.format);

        D3D11_SHADER_RESOURCE_VIEW_DESC d3dSRVDesc;
        memset(&d3dSRVDesc, 0, sizeof(d3dSRVDesc));
        d3dSRVDesc.Format = D3D11Mapping::get(desc.format);
        d3dSRVDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
        d3dSRVDesc.Texture3D.MostDetailedMip = 0;
        d3dSRVDesc.Texture3D.MipLevels = mipLevels;

        D3D11PixelBuffer3DPtr d3dBuffer = D3D11PixelBuffer3D::create();
        d3dBuffer->setCreationState(RHIResource::CreationState::kPending);
        const String debugName = buffer->getDebugName();

        auto lambda = [this, uavFormat](const D3D11_TEXTURE3D_DESC &d3dDesc, const D3D11_SHADER_RESOURCE_VIEW_DESC &d3dSRVDesc, const D3D11PixelBuffer3DPtr &d3dBuffer, TArray<D3D11_SUBRESOURCE_DATA> &subresources, Buffer &ownedBuffer, const String &debugName)
        {
            TResult ret = T3D_OK;

            do
            {
                ID3D11Texture3D *pD3DTex3D = nullptr;
                HRESULT hr = mD3DDevice->CreateTexture3D(&d3dDesc, subresources.empty() ? nullptr : subresources.data(), &pD3DTex3D);
                if (FAILED(hr))
                {
                    ret = handleDeviceError(hr, "ID3D11Device::CreateTexture3D")
                        ? T3D_ERR_RENDER_DEVICE_LOST : T3D_ERR_D3D11_CREATE_TEXTURE3D;
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create texture3d ! DX ERROR [0x%08lX]",
                        static_cast<unsigned long>(hr));
                    break;
                }

                ID3D11ShaderResourceView *pD3DSRView = nullptr;
                hr = mD3DDevice->CreateShaderResourceView(pD3DTex3D, &d3dSRVDesc, &pD3DSRView);
                if (FAILED(hr))
                {
                    D3D_SAFE_RELEASE(pD3DTex3D);
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create shader resource view for 3D texture ! DX ERROR [%d]", hr);
                    ret = T3D_ERR_D3D11_CREATE_SHADER_RESOURCE_VIEW;
                    break;
                }

                d3dBuffer->D3DTexture = pD3DTex3D;
                d3dBuffer->D3DSRView = pD3DSRView;

                if ((d3dDesc.BindFlags & D3D11_BIND_UNORDERED_ACCESS) != 0)
                {
                    ret = buildTextureUAView(pD3DTex3D, TEXTURE_TYPE::TT_3D, uavFormat,
                        1, 1, &d3dBuffer->D3DUAView);
                    if (T3D_FAILED(ret))
                    {
                        break;
                    }
                }
            } while (false);

            ownedBuffer.release();

            if (T3D_SUCCEEDED(ret))
            {
                d3dBuffer->setCreationState(RHIResource::CreationState::kReady, T3D_OK);
            }
            else
            {
                d3dBuffer->SubViews.release();
                D3D_SAFE_RELEASE(d3dBuffer->D3DUAView);
                D3D_SAFE_RELEASE(d3dBuffer->D3DSRView);
                D3D_SAFE_RELEASE(d3dBuffer->D3DTexture);
                reportResourceCreationFailure(d3dBuffer.get(), ret, debugName,
                    "D3D11 createPixelBuffer3D failed on RHI execution");
            }

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, d3dDesc, d3dSRVDesc, d3dBuffer, subresources, ownedBuffer, debugName);
        if (T3D_FAILED(ret) || d3dBuffer->isFailed())
        {
            d3dBuffer = nullptr;
        }

        return d3dBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBufferCubemapPtr D3D11Context::createPixelBufferCubemap(PixelBufferCubemap *buffer)
    {
        const auto &desc = buffer->getDescriptor();

        if (!RHICapabilities::checkTextureLayout(LOG_TAG_D3D11RENDERER, "createPixelBufferCubemap",
                2, desc.width, desc.height, 1, desc.arraySize, desc.mipmaps, true, desc.sampleDesc.Count))
        {
            return nullptr;
        }
        if (!checkCreateFormat("createPixelBufferCubemap", desc.format)
            || !mCapabilities.checkCompressedTextureFormat(LOG_TAG_D3D11RENDERER, "createPixelBufferCubemap", desc.format,
                2, desc.width, desc.height, 1, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        D3D11_USAGE d3dUsage;
        uint32_t d3dAccess = 0;
        if (T3D_FAILED(D3D11Mapping::get(buffer->getUsage(), buffer->getCPUAccessMode(), d3dUsage, d3dAccess)))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "createPixelBufferCubemap : invalid usage [%d] / access mode [%u] !", buffer->getUsage(), buffer->getCPUAccessMode());
            return nullptr;
        }

        const uint32_t mipLevels = std::max<uint32_t>(1, desc.mipmaps);
        // desc.arraySize 存的是总面数，除以 6 得到立方体个数
        const uint32_t cubeCount = std::max<uint32_t>(1, desc.arraySize / PixelBufferCubemap::FACE_COUNT);
        const uint32_t faceCount = cubeCount * PixelBufferCubemap::FACE_COUNT;

        // helper 产出的顺序（外层 array slice、内层 mip）正好匹配 D3D11 对 cubemap
        // 的 face * mipLevels + mip 布局，也匹配 +X,-X,+Y,-Y,+Z,-Z 的面序
        TArray<D3D11_SUBRESOURCE_DATA> subresources;
        if (T3D_FAILED(buildSubresourceData(desc.buffer.Data, desc.buffer.DataSize, desc.format, desc.width, desc.height, 1, mipLevels, faceCount, subresources)))
        {
            return nullptr;
        }

        Buffer ownedBuffer;
        ownInitialTextureData(desc.buffer, desc.format, desc.width, desc.height, 1, mipLevels, faceCount, subresources, ownedBuffer);
        if (desc.buffer.Data != nullptr && desc.buffer.DataSize > 0 && subresources.empty())
        {
            ownedBuffer.release();
            return nullptr;
        }

        D3D11_TEXTURE2D_DESC d3dDesc;
        memset(&d3dDesc, 0, sizeof(d3dDesc));
        d3dDesc.Width = desc.width;
        d3dDesc.Height = desc.height;
        d3dDesc.MipLevels = mipLevels;
        d3dDesc.ArraySize = faceCount;
        d3dDesc.Format = D3D11Mapping::get(desc.format);
        // D3D11_RESOURCE_MISC_TEXTURECUBE 不能与 MSAA 组合，采样数只能是 1
        d3dDesc.SampleDesc.Count = 1;
        d3dDesc.SampleDesc.Quality = 0;
        d3dDesc.Usage = d3dUsage;
        d3dDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        d3dDesc.CPUAccessFlags = d3dAccess;
        d3dDesc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;

        D3D11_SHADER_RESOURCE_VIEW_DESC d3dSRVDesc;
        memset(&d3dSRVDesc, 0, sizeof(d3dSRVDesc));
        d3dSRVDesc.Format = d3dDesc.Format;
        if (cubeCount > 1)
        {
            d3dSRVDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBEARRAY;
            d3dSRVDesc.TextureCubeArray.MostDetailedMip = 0;
            d3dSRVDesc.TextureCubeArray.MipLevels = mipLevels;
            d3dSRVDesc.TextureCubeArray.First2DArrayFace = 0;
            d3dSRVDesc.TextureCubeArray.NumCubes = cubeCount;
        }
        else
        {
            d3dSRVDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
            d3dSRVDesc.TextureCube.MostDetailedMip = 0;
            d3dSRVDesc.TextureCube.MipLevels = mipLevels;
        }

        D3D11PixelBufferCubemapPtr d3dBuffer = D3D11PixelBufferCubemap::create();
        d3dBuffer->setCreationState(RHIResource::CreationState::kPending);
        const String debugName = buffer->getDebugName();

        auto lambda = [this](const D3D11_TEXTURE2D_DESC &d3dDesc, const D3D11_SHADER_RESOURCE_VIEW_DESC &d3dSRVDesc, const D3D11PixelBufferCubemapPtr &d3dBuffer, TArray<D3D11_SUBRESOURCE_DATA> &subresources, Buffer &ownedBuffer, const String &debugName)
        {
            TResult ret = T3D_OK;

            do
            {
                ID3D11Texture2D *pD3DTex2D = nullptr;
                HRESULT hr = mD3DDevice->CreateTexture2D(&d3dDesc, subresources.empty() ? nullptr : subresources.data(), &pD3DTex2D);
                if (FAILED(hr))
                {
                    ret = handleDeviceError(hr, "ID3D11Device::CreateTexture2D(Cubemap)")
                        ? T3D_ERR_RENDER_DEVICE_LOST : T3D_ERR_D3D11_CREATE_TEXTURE2D;
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create cubemap texture ! DX ERROR [0x%08lX]",
                        static_cast<unsigned long>(hr));
                    break;
                }

                ID3D11ShaderResourceView *pD3DSRView = nullptr;
                hr = mD3DDevice->CreateShaderResourceView(pD3DTex2D, &d3dSRVDesc, &pD3DSRView);
                if (FAILED(hr))
                {
                    D3D_SAFE_RELEASE(pD3DTex2D);
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create shader resource view for cubemap ! DX ERROR [%d]", hr);
                    ret = T3D_ERR_D3D11_CREATE_SHADER_RESOURCE_VIEW;
                    break;
                }

                d3dBuffer->D3DTexture = pD3DTex2D;
                d3dBuffer->D3DSRView = pD3DSRView;
            } while (false);

            ownedBuffer.release();

            if (T3D_SUCCEEDED(ret))
            {
                d3dBuffer->setCreationState(RHIResource::CreationState::kReady, T3D_OK);
            }
            else
            {
                d3dBuffer->SubViews.release();
                D3D_SAFE_RELEASE(d3dBuffer->D3DSRView);
                D3D_SAFE_RELEASE(d3dBuffer->D3DTexture);
                reportResourceCreationFailure(d3dBuffer.get(), ret, debugName,
                    "D3D11 createPixelBufferCubemap failed on RHI execution");
            }

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, d3dDesc, d3dSRVDesc, d3dBuffer, subresources, ownedBuffer, debugName);
        if (T3D_FAILED(ret) || d3dBuffer->isFailed())
        {
            d3dBuffer = nullptr;
        }

        return d3dBuffer;
    }

    //--------------------------------------------------------------------------
    
    RHIShaderPtr D3D11Context::createVertexShader(ShaderVariant *shader)
    {
        D3D11VertexShaderPtr d3dShader = D3D11VertexShader::create();

        do
        {
            auto lambda = [this](const ShaderVariantPtr &shader, const D3D11VertexShaderPtr &d3dShader)
            {
                TResult ret = T3D_OK;
                
                do
                {
                    size_t bytecodeLength = 0;
                    const char *bytecode = shader->getBytesCode(bytecodeLength);
                    ID3D11VertexShader *pD3DShader = nullptr;
                    HRESULT hr = mD3DDevice->CreateVertexShader(bytecode, bytecodeLength, nullptr, &pD3DShader);
                    if (FAILED(hr))
                    {
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create vertex shader ! DX ERROR [%d]", hr);
                        ret = T3D_ERR_D3D11_CREATE_VERTEX_SHADER;
                        break;
                    }

                    d3dShader->D3DShader = pD3DShader;
                } while (false);

                return ret;
            };

            TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, ShaderVariantPtr(shader), d3dShader);
            if (T3D_FAILED(ret))
            {
                d3dShader = nullptr;
                break;
            }
        } while (false);
        
        return d3dShader;
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setVertexShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            auto lambda = [this]()
            {
                mD3DDeviceContext->VSSetShader(nullptr, nullptr, 0);
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda);
        }

        D3D11VertexShaderPtr d3dShader = static_cast<D3D11VertexShader*>(shader->getRHIShader());
        
        auto lambda = [this](const D3D11VertexShaderPtr &d3dShader)
        {
            mD3DDeviceContext->VSSetShader(d3dShader->D3DShader, nullptr, 0);
            return T3D_OK;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, d3dShader);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setVSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return setConstantBuffers(&ID3D11DeviceContext::VSSetConstantBuffers, &ID3D11DeviceContext1::VSSetConstantBuffers1,
            startSlot, buffers, ranges, "setVSConstantBuffers");
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setVSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        return setConstantBuffer(&ID3D11DeviceContext::VSSetConstantBuffers, &ID3D11DeviceContext1::VSSetConstantBuffers1,
            slot, buffer, range, "setVSConstantBuffer");
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setVSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return setPixelBuffers(SRVStage::kVS, &ID3D11DeviceContext::VSSetShaderResources, startSlot, buffers, subresources, "setVSPixelBuffers");
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setVSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        return setStructuredBuffers(SRVStage::kVS, &ID3D11DeviceContext::VSSetShaderResources, startSlot, buffers);
    }
    
    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setVSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return setSamplers(&ID3D11DeviceContext::VSSetSamplers, startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    
    RHIShaderPtr D3D11Context::createPixelShader(ShaderVariant *shader)
    {
        D3D11PixelShaderPtr d3dShader = D3D11PixelShader::create();

        do
        {
            auto lambda = [this](const ShaderVariantPtr &shader, const D3D11PixelShaderPtr &d3dShader)
            {
                TResult ret = T3D_OK;
                
                do
                {
                    size_t bytecodeLength = 0;
                    const char *bytecode = shader->getBytesCode(bytecodeLength);
                    ID3D11PixelShader *pD3DShader = nullptr;
                    HRESULT hr = mD3DDevice->CreatePixelShader(bytecode, bytecodeLength, nullptr, &pD3DShader);
                    if (FAILED(hr))
                    {
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create pixel shader ! DX ERROR [%d]", hr);
                        ret = T3D_ERR_D3D11_CREATE_PIXEL_SHADER;
                        break;
                    }

                    d3dShader->D3DShader = pD3DShader;
                } while (false);

                return ret;
            };

            TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, ShaderVariantPtr(shader), d3dShader);
            if (T3D_FAILED(ret))
            {
                d3dShader = nullptr;
                break;
            }
        } while (false);
        
        return d3dShader;
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setPixelShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            auto lambda = [this]()
            {
                mD3DDeviceContext->PSSetShader(nullptr, nullptr, 0);
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda);
        }

        D3D11PixelShaderPtr d3dShader = static_cast<D3D11PixelShader*>(shader->getRHIShader());
        
        auto lambda = [this](const D3D11PixelShaderPtr &d3dShader)
        {
            mD3DDeviceContext->PSSetShader(d3dShader->D3DShader, nullptr, 0);
            return T3D_OK;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, d3dShader);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setPSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return setConstantBuffers(&ID3D11DeviceContext::PSSetConstantBuffers, &ID3D11DeviceContext1::PSSetConstantBuffers1,
            startSlot, buffers, ranges, "setPSConstantBuffers");
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setPSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        return setConstantBuffer(&ID3D11DeviceContext::PSSetConstantBuffers, &ID3D11DeviceContext1::PSSetConstantBuffers1,
            slot, buffer, range, "setPSConstantBuffer");
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setPSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return setPixelBuffers(SRVStage::kPS, &ID3D11DeviceContext::PSSetShaderResources, startSlot, buffers, subresources, "setPSPixelBuffers");
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setPSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        return setStructuredBuffers(SRVStage::kPS, &ID3D11DeviceContext::PSSetShaderResources, startSlot, buffers);
    }
    
    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setPSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return setSamplers(&ID3D11DeviceContext::PSSetSamplers, startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    RHIShaderPtr D3D11Context::createHullShader(ShaderVariant *shader)
    {
        D3D11HullShaderPtr d3dShader = D3D11HullShader::create();

        do
        {
            auto lambda = [this](const ShaderVariantPtr &shader, const D3D11HullShaderPtr &d3dShader)
            {
                TResult ret = T3D_OK;
                
                do
                {
                    size_t bytecodeLength = 0;
                    const char *bytecode = shader->getBytesCode(bytecodeLength);
                    ID3D11HullShader *pD3DShader = nullptr;
                    HRESULT hr = mD3DDevice->CreateHullShader(bytecode, bytecodeLength, nullptr, &pD3DShader);
                    if (FAILED(hr))
                    {
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create hull shader ! DX ERROR [%d]", hr);
                        ret = T3D_ERR_D3D11_CREATE_HULL_SHADER;
                        break;
                    }

                    d3dShader->D3DShader = pD3DShader;
                } while (false);

                return ret;
            };

            TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, ShaderVariantPtr(shader), d3dShader);
            if (T3D_FAILED(ret))
            {
                d3dShader = nullptr;
                break;
            }
        } while (false);
        
        return d3dShader;
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setHullShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            auto lambda = [this]()
            {
                mD3DDeviceContext->HSSetShader(nullptr, nullptr, 0);
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda);
        }

        D3D11HullShaderPtr d3dShader = static_cast<D3D11HullShader*>(shader->getRHIShader());
        
        auto lambda = [this](const D3D11HullShaderPtr &d3dShader)
        {
            mD3DDeviceContext->HSSetShader(d3dShader->D3DShader, nullptr, 0);
            return T3D_OK;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, d3dShader);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setHSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return setConstantBuffers(&ID3D11DeviceContext::HSSetConstantBuffers, &ID3D11DeviceContext1::HSSetConstantBuffers1,
            startSlot, buffers, ranges, "setHSConstantBuffers");
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setHSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        return setConstantBuffer(&ID3D11DeviceContext::HSSetConstantBuffers, &ID3D11DeviceContext1::HSSetConstantBuffers1,
            slot, buffer, range, "setHSConstantBuffer");
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setHSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return setPixelBuffers(SRVStage::kHS, &ID3D11DeviceContext::HSSetShaderResources, startSlot, buffers, subresources, "setHSPixelBuffers");
    }
    
    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setHSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return setSamplers(&ID3D11DeviceContext::HSSetSamplers, startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    
    RHIShaderPtr D3D11Context::createDomainShader(ShaderVariant *shader)
    {
        D3D11DomainShaderPtr d3dShader = D3D11DomainShader::create();

        do
        {
            auto lambda = [this](const ShaderVariantPtr &shader, const D3D11DomainShaderPtr &d3dShader)
            {
                TResult ret = T3D_OK;
                
                do
                {
                    size_t bytecodeLength = 0;
                    const char *bytecode = shader->getBytesCode(bytecodeLength);
                    ID3D11DomainShader *pD3DShader = nullptr;
                    HRESULT hr = mD3DDevice->CreateDomainShader(bytecode, bytecodeLength, nullptr, &pD3DShader);
                    if (FAILED(hr))
                    {
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create domain shader ! DX ERROR [%d]", hr);
                        ret = T3D_ERR_D3D11_CREATE_DOMAIN_SHADER;
                        break;
                    }

                    d3dShader->D3DShader = pD3DShader;
                } while (false);

                return ret;
            };

            TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, ShaderVariantPtr(shader), d3dShader);
            if (T3D_FAILED(ret))
            {
                d3dShader = nullptr;
                break;
            }
        } while (false);
        
        return d3dShader;
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setDomainShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            auto lambda = [this]()
            {
                mD3DDeviceContext->DSSetShader(nullptr, nullptr, 0);
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda);
        }

        D3D11DomainShaderPtr d3dShader = static_cast<D3D11DomainShader*>(shader->getRHIShader());
        
        auto lambda = [this](const D3D11DomainShaderPtr &d3dShader)
        {
            mD3DDeviceContext->DSSetShader(d3dShader->D3DShader, nullptr, 0);
            return T3D_OK;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, d3dShader);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setDSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return setConstantBuffers(&ID3D11DeviceContext::DSSetConstantBuffers, &ID3D11DeviceContext1::DSSetConstantBuffers1,
            startSlot, buffers, ranges, "setDSConstantBuffers");
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setDSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        return setConstantBuffer(&ID3D11DeviceContext::DSSetConstantBuffers, &ID3D11DeviceContext1::DSSetConstantBuffers1,
            slot, buffer, range, "setDSConstantBuffer");
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setDSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return setPixelBuffers(SRVStage::kDS, &ID3D11DeviceContext::DSSetShaderResources, startSlot, buffers, subresources, "setDSPixelBuffers");
    }
    
    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setDSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return setSamplers(&ID3D11DeviceContext::DSSetSamplers, startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    
    RHIShaderPtr D3D11Context::createGeometryShader(ShaderVariant *shader)
    {
        D3D11GeometryShaderPtr d3dShader = D3D11GeometryShader::create();

        do
        {
            auto lambda = [this](const ShaderVariantPtr &shader, const D3D11GeometryShaderPtr &d3dShader)
            {
                TResult ret = T3D_OK;
                
                do
                {
                    size_t bytecodeLength = 0;
                    const char *bytecode = shader->getBytesCode(bytecodeLength);
                    ID3D11GeometryShader *pD3DShader = nullptr;
                    HRESULT hr = mD3DDevice->CreateGeometryShader(bytecode, bytecodeLength, nullptr, &pD3DShader);
                    if (FAILED(hr))
                    {
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create geometry shader ! DX ERROR [%d]", hr);
                        ret = T3D_ERR_D3D11_CREATE_GEOMETRY_SHADER;
                        break;
                    }

                    d3dShader->D3DShader = pD3DShader;
                } while (false);

                return ret;
            };

            TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, ShaderVariantPtr(shader), d3dShader);
            if (T3D_FAILED(ret))
            {
                d3dShader = nullptr;
                break;
            }
        } while (false);
        
        return d3dShader;
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setGeometryShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            auto lambda = [this]()
            {
                mD3DDeviceContext->GSSetShader(nullptr, nullptr, 0);
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda);
        }

        D3D11GeometryShaderPtr d3dShader = static_cast<D3D11GeometryShader*>(shader->getRHIShader());
                
        auto lambda = [this](const D3D11GeometryShaderPtr &d3dShader)
        {
            mD3DDeviceContext->GSSetShader(d3dShader->D3DShader, nullptr, 0);
            return T3D_OK;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, d3dShader);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setGSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return setConstantBuffers(&ID3D11DeviceContext::GSSetConstantBuffers, &ID3D11DeviceContext1::GSSetConstantBuffers1,
            startSlot, buffers, ranges, "setGSConstantBuffers");
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setGSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        return setConstantBuffer(&ID3D11DeviceContext::GSSetConstantBuffers, &ID3D11DeviceContext1::GSSetConstantBuffers1,
            slot, buffer, range, "setGSConstantBuffer");
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setGSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return setPixelBuffers(SRVStage::kGS, &ID3D11DeviceContext::GSSetShaderResources, startSlot, buffers, subresources, "setGSPixelBuffers");
    }
    
    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setGSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return setSamplers(&ID3D11DeviceContext::GSSetSamplers, startSlot, samplers);;
    }

    //--------------------------------------------------------------------------
    
    RHIShaderPtr D3D11Context::createComputeShader(ShaderVariant *shader)
    {
        D3D11ComputeShaderPtr d3dShader = D3D11ComputeShader::create();

        do
        {
            auto lambda = [this](const ShaderVariantPtr &shader, const D3D11ComputeShaderPtr &d3dShader)
            {
                TResult ret = T3D_OK;
                
                do
                {
                    size_t bytecodeLength = 0;
                    const char *bytecode = shader->getBytesCode(bytecodeLength);
                    ID3D11ComputeShader *pD3DShader = nullptr;
                    HRESULT hr = mD3DDevice->CreateComputeShader(bytecode, bytecodeLength, nullptr, &pD3DShader);
                    if (FAILED(hr))
                    {
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to create compute shader ! DX ERROR [%d]", hr);
                        ret = T3D_ERR_D3D11_CREATE_COMPUTE_SHADER;
                        break;
                    }

                    d3dShader->D3DShader = pD3DShader;
                } while (false);

                return ret;
            };

            TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, ShaderVariantPtr(shader), d3dShader);
            if (T3D_FAILED(ret))
            {
                d3dShader = nullptr;
                break;
            }
        } while (false);
        
        return d3dShader;
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setComputeShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            auto lambda = [this]()
            {
                mD3DDeviceContext->CSSetShader(nullptr, nullptr, 0);
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda);
        }

        D3D11ComputeShaderPtr d3dShader = static_cast<D3D11ComputeShader*>(shader->getRHIShader());
                
        auto lambda = [this](const D3D11ComputeShaderPtr &d3dShader)
        {
            mD3DDeviceContext->CSSetShader(d3dShader->D3DShader, nullptr, 0);
            return T3D_OK;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, d3dShader);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setCSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return setConstantBuffers(&ID3D11DeviceContext::CSSetConstantBuffers, &ID3D11DeviceContext1::CSSetConstantBuffers1,
            startSlot, buffers, ranges, "setCSConstantBuffers");
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setCSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        return setConstantBuffer(&ID3D11DeviceContext::CSSetConstantBuffers, &ID3D11DeviceContext1::CSSetConstantBuffers1,
            slot, buffer, range, "setCSConstantBuffer");
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setCSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return setPixelBuffers(SRVStage::kCS, &ID3D11DeviceContext::CSSetShaderResources, startSlot, buffers, subresources, "setCSPixelBuffers");
    }
    
    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setCSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return setSamplers(&ID3D11DeviceContext::CSSetSamplers, startSlot, samplers);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setCSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        return setStructuredBuffers(SRVStage::kCS, &ID3D11DeviceContext::CSSetShaderResources, startSlot, buffers);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setCSUnorderedAccessBuffers(uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts, const TextureSubresources &subresources)
    {
        if (!initialCounts.empty() && initialCounts.size() != buffers.size())
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "setCSUnorderedAccessBuffers : initial count array "
                "size [%zu] does not match buffer count [%zu] !", initialCounts.size(), buffers.size());
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t maxSlots = mCapabilities.maxUnorderedAccessSlots;
        if ((uint64_t)startSlot + buffers.size() > maxSlots)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "setCSUnorderedAccessBuffers : slot range [%u, %llu) "
                "exceeds the %u available UAV slots !", startSlot,
                (unsigned long long)((uint64_t)startSlot + buffers.size()), maxSlots);
            return T3D_ERR_INVALID_PARAM;
        }

        if (!subresources.empty() && subresources.size() != buffers.size())
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "setCSUnorderedAccessBuffers : subresource array "
                "size [%zu] does not match buffer count [%zu] !", subresources.size(), buffers.size());
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts,
            const TextureSubresources &subresources)
        {
            TArray<ID3D11UnorderedAccessView*> d3dUAViews(buffers.size(), nullptr);

            for (uint32_t i = 0; i < buffers.size(); ++i)
            {
                RenderBuffer *buffer = buffers[i].get();
                if (buffer == nullptr)
                {
                    // 显式解绑该槽位
                    continue;
                }

                d3dUAViews[i] = subresources.empty()
                    ? getD3DUAView(buffer)
                    : getD3DUAView(buffer, subresources[i], "setCSUnorderedAccessBuffers");
                if (d3dUAViews[i] == nullptr)
                {
                    T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER, "setCSUnorderedAccessBuffers : buffer at "
                        "slot [%u] has no unordered access view, is kGPUUnorderedAccess missing ?",
                        startSlot + i);
                }
            }

            // 空的 initialCounts 要传 nullptr，传全 0 会把 Append 缓冲的计数清零
            const UINT *pInitialCounts = initialCounts.empty() ? nullptr : (const UINT*)initialCounts.data();
            mD3DDeviceContext->CSSetUnorderedAccessViews(startSlot, (UINT)d3dUAViews.size(),
                d3dUAViews.data(), pInitialCounts);

            for (uint32_t i = 0; i < d3dUAViews.size(); ++i)
            {
                mBoundCSUAVs[startSlot + i] = d3dUAViews[i];
            }

            mBoundCSUAVCount = std::max<uint32_t>(mBoundCSUAVCount, startSlot + (uint32_t)d3dUAViews.size());

            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, startSlot, buffers, initialCounts, subresources);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setPSUnorderedAccessBuffers(uint32_t startSlot, const UnorderedAccessBuffers &buffers,
        const UAVInitialCounts &initialCounts, const TextureSubresources &subresources)
    {
        if (!mCapabilities.supportsPixelShaderUnorderedAccess)
        {
            T3D_RHI_UNSUPPORTED(supportsPixelShaderUnorderedAccess);
        }

        if (!mCapabilities.checkPSUnorderedAccessBuffers(LOG_TAG_D3D11RENDERER, "setPSUnorderedAccessBuffers",
            mCurrentRenderTarget.get(), startSlot, buffers, initialCounts, subresources))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts,
            const TextureSubresources &subresources)
        {
            UINT counts[D3D11_1_UAV_SLOT_COUNT];
            std::fill(std::begin(counts), std::end(counts), (UINT)kKeepUAVCounter);

            for (uint32_t i = 0; i < buffers.size(); ++i)
            {
                const uint32_t slot = startSlot + i;
                ID3D11UnorderedAccessView *pD3DUAView = nullptr;
                RenderBuffer *buffer = buffers[i].get();
                if (buffer != nullptr)
                {
                    pD3DUAView = subresources.empty()
                        ? getD3DUAView(buffer)
                        : getD3DUAView(buffer, subresources[i], "setPSUnorderedAccessBuffers");
                    if (pD3DUAView == nullptr)
                    {
                        T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER, "setPSUnorderedAccessBuffers : buffer at "
                            "slot [%u] has no unordered access view, is kGPUUnorderedAccess missing ?", slot);
                    }
                }

                if (pD3DUAView != nullptr)
                {
                    pD3DUAView->AddRef();
                }
                D3D_SAFE_RELEASE(mBoundPSUAVs[slot]);
                mBoundPSUAVs[slot] = pD3DUAView;

                if (!initialCounts.empty())
                {
                    counts[slot] = initialCounts[i];
                }
            }

            mBoundPSUAVCount = std::max<uint32_t>(mBoundPSUAVCount, startSlot + (uint32_t)buffers.size());
            submitPSUnorderedAccessViews(counts);
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, startSlot, buffers, initialCounts, subresources);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ)
    {
        if (groupCountX == 0 || groupCountY == 0 || groupCountZ == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "dispatch : group count [%u, %u, %u] must not contain "
                "zero !", groupCountX, groupCountY, groupCountZ);
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t *maxGroups = mCapabilities.maxDispatchGroupCount;
        if (groupCountX > maxGroups[0] || groupCountY > maxGroups[1] || groupCountZ > maxGroups[2])
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "dispatch : group count [%u, %u, %u] exceeds device "
                "limit [%u, %u, %u] !", groupCountX, groupCountY, groupCountZ,
                maxGroups[0], maxGroups[1], maxGroups[2]);
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ)
        {
            resolveBoundMSAASRVs(true, "dispatch");
            mD3DDeviceContext->Dispatch(groupCountX, groupCountY, groupCountZ);
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, groupCountX, groupCountY, groupCountZ);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::dispatchIndirect(RenderBuffer *argsBuffer, size_t argsOffset)
    {
        TResult ret = validateIndirectArgs(argsBuffer, argsOffset, sizeof(DispatchIndirectArgs));
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        // 参数缓冲的引用要活到命令真正执行，靠智能指针而不是裸 COM 指针延寿
        auto lambda = [this](const RenderBufferPtr &argsBuffer, UINT argsOffset)
        {
            resolveBoundMSAASRVs(true, "dispatchIndirect");
            ID3D11Buffer *pD3DArgs = static_cast<ID3D11Buffer*>(getD3DResource(argsBuffer.get()));
            mD3DDeviceContext->DispatchIndirect(pD3DArgs, argsOffset);
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(argsBuffer), (UINT)argsOffset);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::uavBarrier(const UnorderedAccessBuffers &buffers)
    {
        auto lambda = [this](const UnorderedAccessBuffers &buffers)
        {
            // PS 的 UAV 跟颜色输出一起挂在 OM 上，只能整组解绑再按跟踪表绑回
            auto flushPSUAVs = [this]()
            {
                if (mBoundPSUAVCount == 0)
                {
                    return;
                }
                mD3DDeviceContext->OMSetRenderTargetsAndUnorderedAccessViews(D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL,
                    nullptr, nullptr, mBoundRTVCount, 0, nullptr, nullptr);
                submitPSUnorderedAccessViews(nullptr);
            };

            auto isSameResource = [](ID3D11UnorderedAccessView *pD3DUAView, ID3D11Resource *pD3DResource)
            {
                if (pD3DUAView == nullptr)
                {
                    return false;
                }
                ID3D11Resource *pBound = nullptr;
                pD3DUAView->GetResource(&pBound);
                const bool same = (pBound == pD3DResource);
                D3D_SAFE_RELEASE(pBound);
                return same;
            };

            if (buffers.empty())
            {
                // D3D11 没有显式屏障 API，唯一可靠的手段是把 UAV 全解绑再绑回，
                // 迫使驱动在两次 dispatch / draw 之间刷写缓存
                if (mBoundCSUAVCount != 0)
                {
                    ID3D11UnorderedAccessView *nullUAViews[D3D11_1_UAV_SLOT_COUNT] = {};
                    mD3DDeviceContext->CSSetUnorderedAccessViews(0, mBoundCSUAVCount, nullUAViews, nullptr);
                    mD3DDeviceContext->CSSetUnorderedAccessViews(0, mBoundCSUAVCount, mBoundCSUAVs, nullptr);
                }
                flushPSUAVs();
                return T3D_OK;
            }

            // 精确路径：只对指定资源所在的槽位做一次解绑再绑回。
            // 按底层资源比较，纹理的不同 mip / 层的子资源 UAV 都算同一资源
            bool flushPS = false;
            for (const auto &buffer : buffers)
            {
                ID3D11Resource *pD3DResource = getD3DResource(buffer.get());
                if (pD3DResource == nullptr)
                {
                    continue;
                }

                for (uint32_t slot = 0; slot < mBoundPSUAVCount && !flushPS; ++slot)
                {
                    flushPS = isSameResource(mBoundPSUAVs[slot], pD3DResource);
                }

                for (uint32_t slot = 0; slot < mBoundCSUAVCount; ++slot)
                {
                    ID3D11UnorderedAccessView *pD3DUAView = mBoundCSUAVs[slot];
                    if (!isSameResource(pD3DUAView, pD3DResource))
                    {
                        continue;
                    }

                    ID3D11UnorderedAccessView *nullUAView = nullptr;
                    mD3DDeviceContext->CSSetUnorderedAccessViews(slot, 1, &nullUAView, nullptr);
                    mD3DDeviceContext->CSSetUnorderedAccessViews(slot, 1, &pD3DUAView, nullptr);
                }
            }

            if (flushPS)
            {
                flushPSUAVs();
            }

            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, buffers);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::clearUnorderedAccess(RenderBuffer *buffer, const uint32_t value[4])
    {
        if (!mCapabilities.supportsUnorderedAccess)
        {
            T3D_RHI_UNSUPPORTED(supportsUnorderedAccess);
        }
        if (value == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "clearUnorderedAccess : value is null !");
            return T3D_ERR_INVALID_PARAM;
        }

        UAVClearTarget target;
        if (!mCapabilities.checkClearUnorderedAccess(LOG_TAG_D3D11RENDERER, "clearUnorderedAccess", buffer, false, target))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        const UINT v0 = value[0];
        const UINT v1 = value[1];
        const UINT v2 = value[2];
        const UINT v3 = value[3];
        auto lambda = [this, v0, v1, v2, v3](const RenderBufferPtr &resource)
        {
            // 默认 UAV 只覆盖 mip 0。隐藏计数器是另一块资源，这次清除不动它
            ID3D11UnorderedAccessView *uav = getD3DUAView(resource.get());
            if (uav == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "clearUnorderedAccess : resource has no unordered access view !");
                return T3D_ERR_INVALID_PARAM;
            }
            const UINT values[4] = { v0, v1, v2, v3 };
            mD3DDeviceContext->ClearUnorderedAccessViewUint(uav, values);
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(buffer));
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::clearUnorderedAccess(RenderBuffer *buffer, const float value[4])
    {
        if (!mCapabilities.supportsUnorderedAccess)
        {
            T3D_RHI_UNSUPPORTED(supportsUnorderedAccess);
        }
        if (value == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "clearUnorderedAccess : value is null !");
            return T3D_ERR_INVALID_PARAM;
        }

        UAVClearTarget target;
        if (!mCapabilities.checkClearUnorderedAccess(LOG_TAG_D3D11RENDERER, "clearUnorderedAccess", buffer, true, target))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        const float v0 = value[0];
        const float v1 = value[1];
        const float v2 = value[2];
        const float v3 = value[3];
        auto lambda = [this, v0, v1, v2, v3](const RenderBufferPtr &resource)
        {
            ID3D11UnorderedAccessView *uav = getD3DUAView(resource.get());
            if (uav == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "clearUnorderedAccess : resource has no unordered access view !");
                return T3D_ERR_INVALID_PARAM;
            }
            const FLOAT values[4] = { v0, v1, v2, v3 };
            mD3DDeviceContext->ClearUnorderedAccessViewFloat(uav, values);
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(buffer));
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::copyStructureCount(RenderBuffer *dstBuffer, size_t dstOffset, RenderBuffer *srcBuffer)
    {
        if (dstBuffer == nullptr || srcBuffer == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "copyStructureCount : null buffer !");
            return T3D_ERR_INVALID_POINTER;
        }

        if ((dstOffset % 4) != 0)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "copyStructureCount : destination offset [%zu] must be "
                "a multiple of 4 !", dstOffset);
            return T3D_ERR_INVALID_PARAM;
        }

        if (dstOffset + sizeof(uint32_t) > dstBuffer->getGPUSizeInBytes())
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "copyStructureCount : offset [%zu] + 4 exceeds "
                "destination buffer size [%zu] !", dstOffset, dstBuffer->getGPUSizeInBytes());
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (srcBuffer->getType() != RenderResource::Type::kStructuredBuffer)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "copyStructureCount : source must be a structured "
                "buffer with a hidden counter !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (!static_cast<StructuredBuffer*>(srcBuffer)->hasUAVCounter())
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "copyStructureCount : source structured buffer has no "
                "hidden counter, declare it with hasCounter or isAppendConsume !");
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](const RenderBufferPtr &dstBuffer, UINT dstOffset, const RenderBufferPtr &srcBuffer)
        {
            ID3D11Buffer *pD3DDst = static_cast<ID3D11Buffer*>(getD3DResource(dstBuffer.get()));
            ID3D11UnorderedAccessView *pD3DSrcUAV = getD3DUAView(srcBuffer.get());

            if (pD3DDst == nullptr || pD3DSrcUAV == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "copyStructureCount : underlying D3D11 objects are "
                    "not ready !");
                return T3D_ERR_INVALID_POINTER;
            }

            mD3DDeviceContext->CopyStructureCount(pD3DDst, dstOffset, pD3DSrcUAV);
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(dstBuffer), (UINT)dstOffset, RenderBufferPtr(srcBuffer));
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::validateIndirectArgs(RenderBuffer *argsBuffer, size_t argsOffset, size_t argsSize)
    {
        if (argsBuffer == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Indirect args buffer is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        if ((argsBuffer->getGPUAccess() & kGPUIndirectArgs) == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Indirect args buffer was not created with "
                "kGPUIndirectArgs !");
            return T3D_ERR_INVALID_PARAM;
        }

        if ((argsOffset % 4) != 0)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Indirect args offset [%zu] must be a multiple of 4 !",
                argsOffset);
            return T3D_ERR_INVALID_PARAM;
        }

        if (argsOffset + argsSize > argsBuffer->getGPUSizeInBytes())
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Indirect args offset [%zu] + size [%zu] exceeds buffer "
                "size [%zu] !", argsOffset, argsSize, argsBuffer->getGPUSizeInBytes());
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (argsBuffer->getRHIResource() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Indirect args buffer has no RHI resource, is it loaded ?");
            return T3D_ERR_INVALID_POINTER;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setPrimitiveType(PrimitiveType primitive)
    {
        D3D11_PRIMITIVE_TOPOLOGY topology = D3D11Mapping::get(primitive);
        
        auto lambda = [this](D3D11_PRIMITIVE_TOPOLOGY topology)
        {
            mD3DDeviceContext->IASetPrimitiveTopology(topology);
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, topology);
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::render(uint32_t indexCount, uint32_t startIndex, uint32_t baseVertex)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_D3D11RENDERER, "render",
            mCurrentBlendUsesDualSource, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](uint32_t indexCount, uint32_t startIndex, uint32_t baseVertex)
        {
            resolveBoundMSAASRVs(false, "render");
            mD3DDeviceContext->DrawIndexed(indexCount, startIndex, baseVertex);
            markBoundColorBuffersResolveDirty();
            return T3D_OK;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, indexCount, startIndex, baseVertex);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::render(uint32_t vertexCount, uint32_t startVertex)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_D3D11RENDERER, "render",
            mCurrentBlendUsesDualSource, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](uint32_t vertexCount, uint32_t startVertex)
        {
            resolveBoundMSAASRVs(false, "render");
            mD3DDeviceContext->Draw(vertexCount, startVertex);
            markBoundColorBuffersResolveDirty();
            return T3D_OK;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, vertexCount, startVertex);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::renderIndexedInstanced(uint32_t indexCount, uint32_t instanceCount, uint32_t startIndex, int32_t baseVertex, uint32_t startInstance)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_D3D11RENDERER, "renderIndexedInstanced",
            mCurrentBlendUsesDualSource, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (instanceCount == 0)
        {
            // 与 D3D11 的行为一致（不画任何东西），但显式返回省掉一次驱动往返
            return T3D_OK;
        }

        auto lambda = [this](uint32_t indexCount, uint32_t instanceCount, uint32_t startIndex, int32_t baseVertex, uint32_t startInstance)
        {
            resolveBoundMSAASRVs(false, "renderIndexedInstanced");
            mD3DDeviceContext->DrawIndexedInstanced(indexCount, instanceCount, startIndex, baseVertex, startInstance);
            markBoundColorBuffersResolveDirty();
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, indexCount, instanceCount, startIndex, baseVertex, startInstance);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::renderInstanced(uint32_t vertexCount, uint32_t instanceCount, uint32_t startVertex, uint32_t startInstance)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_D3D11RENDERER, "renderInstanced",
            mCurrentBlendUsesDualSource, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (instanceCount == 0)
        {
            return T3D_OK;
        }

        auto lambda = [this](uint32_t vertexCount, uint32_t instanceCount, uint32_t startVertex, uint32_t startInstance)
        {
            resolveBoundMSAASRVs(false, "renderInstanced");
            mD3DDeviceContext->DrawInstanced(vertexCount, instanceCount, startVertex, startInstance);
            markBoundColorBuffersResolveDirty();
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, vertexCount, instanceCount, startVertex, startInstance);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::renderIndexedIndirect(RenderBuffer *argsBuffer, size_t argsOffset)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_D3D11RENDERER, "renderIndexedIndirect",
            mCurrentBlendUsesDualSource, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TResult ret = validateIndirectArgs(argsBuffer, argsOffset, sizeof(DrawIndexedIndirectArgs));
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        auto lambda = [this](const RenderBufferPtr &argsBuffer, UINT argsOffset)
        {
            resolveBoundMSAASRVs(false, "renderIndexedIndirect");
            ID3D11Buffer *pD3DArgs = static_cast<ID3D11Buffer*>(getD3DResource(argsBuffer.get()));
            mD3DDeviceContext->DrawIndexedInstancedIndirect(pD3DArgs, argsOffset);
            markBoundColorBuffersResolveDirty();
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(argsBuffer), (UINT)argsOffset);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::renderIndirect(RenderBuffer *argsBuffer, size_t argsOffset)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_D3D11RENDERER, "renderIndirect",
            mCurrentBlendUsesDualSource, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TResult ret = validateIndirectArgs(argsBuffer, argsOffset, sizeof(DrawIndirectArgs));
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        auto lambda = [this](const RenderBufferPtr &argsBuffer, UINT argsOffset)
        {
            resolveBoundMSAASRVs(false, "renderIndirect");
            ID3D11Buffer *pD3DArgs = static_cast<ID3D11Buffer*>(getD3DResource(argsBuffer.get()));
            mD3DDeviceContext->DrawInstancedIndirect(pD3DArgs, argsOffset);
            markBoundColorBuffersResolveDirty();
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(argsBuffer), (UINT)argsOffset);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::reset()
    {
        mCurrentRenderTarget = nullptr;
        mCurrentBlendUsesDualSource = false;

        auto lambda = [this]()
        {
            // 条件渲染不跨 reset 生效，否则后面的相机 / 后处理会被上一段的遮挡结果误剔
            if (mCurrentPredicate != nullptr)
            {
                mD3DDeviceContext->SetPredication(nullptr, FALSE);
                mCurrentPredicate = nullptr;
            }

            // 还原裁剪状态
            mD3DDeviceContext->RSSetScissorRects(mBackupState.ScissorRectsCount, mBackupState.ScissorRects);

            // 还原视口状态
            mD3DDeviceContext->RSSetViewports(mBackupState.ViewportsCount, mBackupState.Viewports);

            // 还原所有渲染目标和深度模板。PS UAV 不跨 reset 保留，先清掉再提交
            for (uint32_t i = 0; i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i)
            {
                mBoundColorBuffers[i] = nullptr;
            }
            mBoundColorBufferCount = 0;
            mBoundMSAASRVs.clear();
            clearPSUAVs();
            bindOutputMerger(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, mBackupState.RenderTargetViews, mBackupState.DepthStencilView);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.RenderTargetViews);
            D3D_SAFE_RELEASE(mBackupState.DepthStencilView);

            // 还原所有着色器资源（PS、VS、GS、HS、DS、CS）
            mD3DDeviceContext->PSSetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, mBackupState.PSShaderResources);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.PSShaderResources);
            mD3DDeviceContext->VSSetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, mBackupState.VSShaderResources);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.VSShaderResources);
            mD3DDeviceContext->GSSetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, mBackupState.GSShaderResources);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.GSShaderResources);
            mD3DDeviceContext->HSSetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, mBackupState.HSShaderResources);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.HSShaderResources);
            mD3DDeviceContext->DSSetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, mBackupState.DSShaderResources);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.DSShaderResources);
            mD3DDeviceContext->CSSetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, mBackupState.CSShaderResources);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.CSShaderResources);

            // 还原 CS 的 UAV 槽位
            if (mCapabilities.supportsUnorderedAccess)
            {
                mD3DDeviceContext->CSSetUnorderedAccessViews(0, mCapabilities.maxUnorderedAccessSlots, mBackupState.CSUnorderedAccessViews, nullptr);
                D3D_SAFE_RELEASE_ARRAY(mBackupState.CSUnorderedAccessViews);
            }

            // 引擎自己的 UAV 绑定已被上面的还原覆盖，跟踪表必须一起失效
            memset(mBoundCSUAVs, 0, sizeof(mBoundCSUAVs));
            mBoundCSUAVCount = 0;

            // 还原所有着色器
            mD3DDeviceContext->VSSetShader(mBackupState.VS, mBackupState.VSInstances, mBackupState.VSInstancesCount);
            D3D_SAFE_RELEASE(mBackupState.VS);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.VSInstances);
            mD3DDeviceContext->PSSetShader(mBackupState.PS, mBackupState.PSInstances, mBackupState.PSInstancesCount);
            D3D_SAFE_RELEASE(mBackupState.PS);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.PSInstances);
            mD3DDeviceContext->GSSetShader(mBackupState.GS, mBackupState.GSInstances, mBackupState.GSInstancesCount);
            D3D_SAFE_RELEASE(mBackupState.GS);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.GSInstances);
            mD3DDeviceContext->HSSetShader(mBackupState.HS, mBackupState.HSInstances, mBackupState.HSInstancesCount);
            D3D_SAFE_RELEASE(mBackupState.HS);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.HSInstances);
            mD3DDeviceContext->DSSetShader(mBackupState.DS, mBackupState.DSInstances, mBackupState.DSInstancesCount);
            D3D_SAFE_RELEASE(mBackupState.DS);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.DSInstances);
            mD3DDeviceContext->CSSetShader(mBackupState.CS, mBackupState.CSInstances, mBackupState.CSInstancesCount);
            D3D_SAFE_RELEASE(mBackupState.CS);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.CSInstances);

            // 还原所有常量缓冲区
            if (mD3DDeviceContext1 != nullptr && mCapabilities.supportsConstantBufferOffset)
            {
                mD3DDeviceContext1->VSSetConstantBuffers1(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT,
                    mBackupState.VSConstantBuffers, mBackupState.VSConstantBufferFirstConstants, mBackupState.VSConstantBufferNumConstants);
                D3D_SAFE_RELEASE_ARRAY(mBackupState.VSConstantBuffers);
                mD3DDeviceContext1->PSSetConstantBuffers1(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT,
                    mBackupState.PSConstantBuffers, mBackupState.PSConstantBufferFirstConstants, mBackupState.PSConstantBufferNumConstants);
                D3D_SAFE_RELEASE_ARRAY(mBackupState.PSConstantBuffers);
                mD3DDeviceContext1->GSSetConstantBuffers1(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT,
                    mBackupState.GSConstantBuffers, mBackupState.GSConstantBufferFirstConstants, mBackupState.GSConstantBufferNumConstants);
                D3D_SAFE_RELEASE_ARRAY(mBackupState.GSConstantBuffers);
                mD3DDeviceContext1->HSSetConstantBuffers1(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT,
                    mBackupState.HSConstantBuffers, mBackupState.HSConstantBufferFirstConstants, mBackupState.HSConstantBufferNumConstants);
                D3D_SAFE_RELEASE_ARRAY(mBackupState.HSConstantBuffers);
                mD3DDeviceContext1->DSSetConstantBuffers1(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT,
                    mBackupState.DSConstantBuffers, mBackupState.DSConstantBufferFirstConstants, mBackupState.DSConstantBufferNumConstants);
                D3D_SAFE_RELEASE_ARRAY(mBackupState.DSConstantBuffers);
                mD3DDeviceContext1->CSSetConstantBuffers1(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT,
                    mBackupState.CSConstantBuffers, mBackupState.CSConstantBufferFirstConstants, mBackupState.CSConstantBufferNumConstants);
                D3D_SAFE_RELEASE_ARRAY(mBackupState.CSConstantBuffers);
            }
            else
            {
                mD3DDeviceContext->VSSetConstantBuffers(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT, mBackupState.VSConstantBuffers);
                D3D_SAFE_RELEASE_ARRAY(mBackupState.VSConstantBuffers);
                mD3DDeviceContext->PSSetConstantBuffers(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT, mBackupState.PSConstantBuffers);
                D3D_SAFE_RELEASE_ARRAY(mBackupState.PSConstantBuffers);
                mD3DDeviceContext->GSSetConstantBuffers(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT, mBackupState.GSConstantBuffers);
                D3D_SAFE_RELEASE_ARRAY(mBackupState.GSConstantBuffers);
                mD3DDeviceContext->HSSetConstantBuffers(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT, mBackupState.HSConstantBuffers);
                D3D_SAFE_RELEASE_ARRAY(mBackupState.HSConstantBuffers);
                mD3DDeviceContext->DSSetConstantBuffers(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT, mBackupState.DSConstantBuffers);
                D3D_SAFE_RELEASE_ARRAY(mBackupState.DSConstantBuffers);
                mD3DDeviceContext->CSSetConstantBuffers(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT, mBackupState.CSConstantBuffers);
                D3D_SAFE_RELEASE_ARRAY(mBackupState.CSConstantBuffers);
            }

            // 还原所有采样器
            mD3DDeviceContext->PSSetSamplers(0, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT, mBackupState.PSSamplers);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.PSSamplers);
            mD3DDeviceContext->VSSetSamplers(0, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT, mBackupState.VSSamplers);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.VSSamplers);
            mD3DDeviceContext->GSSetSamplers(0, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT, mBackupState.GSSamplers);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.GSSamplers);
            mD3DDeviceContext->HSSetSamplers(0, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT, mBackupState.HSSamplers);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.HSSamplers);
            mD3DDeviceContext->DSSetSamplers(0, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT, mBackupState.DSSamplers);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.DSSamplers);
            mD3DDeviceContext->CSSetSamplers(0, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT, mBackupState.CSSamplers);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.CSSamplers);

            // 还原输入布局
            mD3DDeviceContext->IASetInputLayout(mBackupState.InputLayout);
            D3D_SAFE_RELEASE(mBackupState.InputLayout);

            // 还原顶点缓冲区和索引缓冲区
            mD3DDeviceContext->IASetVertexBuffers(0, D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT, mBackupState.VertexBuffers, mBackupState.VertexBufferStrides, mBackupState.VertexBufferOffsets);
            D3D_SAFE_RELEASE_ARRAY(mBackupState.VertexBuffers);
            mD3DDeviceContext->IASetIndexBuffer(mBackupState.IndexBuffer, mBackupState.IndexBufferFormat, mBackupState.IndexBufferOffset);
            D3D_SAFE_RELEASE(mBackupState.IndexBuffer);

            // 还原拓扑为默认（通常是三角形列表）
            mD3DDeviceContext->IASetPrimitiveTopology(mBackupState.PrimitiveTopology);

            // 还原光栅化状态、混合状态、深度模板状态为默认（如果你有默认状态对象）
            mD3DDeviceContext->RSSetState(mBackupState.RasterizerState);
            D3D_SAFE_RELEASE(mBackupState.RasterizerState);
            // 混合常量不随 reset 还原，与 GL / Vulkan / Metal 一致
            mD3DDeviceContext->OMSetBlendState(mBackupState.BlendState, mBlendConstant, mBackupState.SampleMask);
            D3D_SAFE_RELEASE(mBackupState.BlendState);
            mD3DDeviceContext->OMSetDepthStencilState(mBackupState.DepthStencilState, mBackupState.StencilRef);
            D3D_SAFE_RELEASE(mBackupState.DepthStencilState);
            
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda);
    }

    //--------------------------------------------------------------------------

    namespace
    {
        /// 在 blit 全过程临时挂起 D3D11 条件渲染谓词，避免 Copy* / ResolveSubresource / blitRegion Draw
        /// 被前序遮挡剔除谓词跳过；析构时无条件恢复原谓词，保持与引擎状态缓存 mCurrentPredicate 一致。
        class ScopedD3D11BlitPredicationGuard
        {
        public:
            explicit ScopedD3D11BlitPredicationGuard(ID3D11DeviceContext *ctx)
                : mContext(ctx)
            {
                if (mContext != nullptr)
                {
                    mContext->GetPredication(&mSavedPredicate, &mSavedValue);
                    if (mSavedPredicate != nullptr)
                    {
                        mContext->SetPredication(nullptr, FALSE);
                    }
                }
            }

            ~ScopedD3D11BlitPredicationGuard()
            {
                if (mContext != nullptr && mSavedPredicate != nullptr)
                {
                    mContext->SetPredication(mSavedPredicate, mSavedValue);
                }
                D3D_SAFE_RELEASE(mSavedPredicate);
            }

            ScopedD3D11BlitPredicationGuard(const ScopedD3D11BlitPredicationGuard &) = delete;
            ScopedD3D11BlitPredicationGuard &operator=(const ScopedD3D11BlitPredicationGuard &) = delete;

        private:
            ID3D11DeviceContext *mContext {nullptr};
            ID3D11Predicate     *mSavedPredicate {nullptr};
            BOOL                 mSavedValue {FALSE};
        };
    }

    TResult D3D11Context::blit(RenderTarget *src, RenderTarget *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "blit : source or destination render target is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        TextureSubresource effSrcSub, effDstSub;
        TResult checkRet = RHICapabilities::checkBlitSubresources(LOG_TAG_D3D11RENDERER, "blit",
            nullptr, src, nullptr, dst, srcOffset, size, dstOffset, srcSubresource, dstSubresource,
            &effSrcSub, &effDstSub);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        auto lambda = [this](const RenderTargetPtr &pSrc, const RenderTargetPtr &pDst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 &dstOffset,
            const TextureSubresource &srcSub, const TextureSubresource &dstSub)
        {
            ScopedD3D11BlitPredicationGuard predGuard(mD3DDeviceContext);

            BlitEndpoint srcEndpoint;
            TResult ret = resolveBlitEndpoint(pSrc.get(), true, srcEndpoint);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            BlitEndpoint dstEndpoint;
            ret = resolveBlitEndpoint(pDst.get(), false, dstEndpoint);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            return doBlit(srcEndpoint, dstEndpoint, srcOffset, size, dstOffset, srcSub, dstSub);
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderTargetPtr(src), RenderTargetPtr(dst), srcOffset, size, dstOffset, effSrcSub, effDstSub);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::blit(Texture *src, RenderTarget *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "blit : source texture or destination render target is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        TextureSubresource effSrcSub, effDstSub;
        TResult checkRet = RHICapabilities::checkBlitSubresources(LOG_TAG_D3D11RENDERER, "blit",
            src, nullptr, nullptr, dst, srcOffset, size, dstOffset, srcSubresource, dstSubresource,
            &effSrcSub, &effDstSub);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        auto lambda = [this](const TexturePtr &pSrc, const RenderTargetPtr &pDst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 &dstOffset,
            const TextureSubresource &srcSub, const TextureSubresource &dstSub)
        {
            ScopedD3D11BlitPredicationGuard predGuard(mD3DDeviceContext);

            BlitEndpoint srcEndpoint;
            TResult ret = resolveBlitEndpoint(pSrc.get(), true, srcEndpoint);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            BlitEndpoint dstEndpoint;
            ret = resolveBlitEndpoint(pDst.get(), false, dstEndpoint);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            return doBlit(srcEndpoint, dstEndpoint, srcOffset, size, dstOffset, srcSub, dstSub);
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, TexturePtr(src), RenderTargetPtr(dst), srcOffset, size, dstOffset, effSrcSub, effDstSub);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::blit(RenderTarget *src, Texture *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "blit : source render target or destination texture is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        TextureSubresource effSrcSub, effDstSub;
        TResult checkRet = RHICapabilities::checkBlitSubresources(LOG_TAG_D3D11RENDERER, "blit",
            nullptr, src, dst, nullptr, srcOffset, size, dstOffset, srcSubresource, dstSubresource,
            &effSrcSub, &effDstSub);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        auto lambda = [this](const RenderTargetPtr &pSrc, const TexturePtr &pDst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 &dstOffset,
            const TextureSubresource &srcSub, const TextureSubresource &dstSub)
        {
            ScopedD3D11BlitPredicationGuard predGuard(mD3DDeviceContext);

            BlitEndpoint srcEndpoint;
            TResult ret = resolveBlitEndpoint(pSrc.get(), true, srcEndpoint);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            BlitEndpoint dstEndpoint;
            ret = resolveBlitEndpoint(pDst.get(), false, dstEndpoint);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            return doBlit(srcEndpoint, dstEndpoint, srcOffset, size, dstOffset, srcSub, dstSub);
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderTargetPtr(src), TexturePtr(dst), srcOffset, size, dstOffset, effSrcSub, effDstSub);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::blit(Texture *src, Texture *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "blit : source or destination texture is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        TextureSubresource effSrcSub, effDstSub;
        TResult checkRet = RHICapabilities::checkBlitSubresources(LOG_TAG_D3D11RENDERER, "blit",
            src, nullptr, dst, nullptr, srcOffset, size, dstOffset, srcSubresource, dstSubresource,
            &effSrcSub, &effDstSub);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        auto lambda = [this](const TexturePtr &pSrc, const TexturePtr &pDst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 &dstOffset,
            const TextureSubresource &srcSub, const TextureSubresource &dstSub)
        {
            ScopedD3D11BlitPredicationGuard predGuard(mD3DDeviceContext);

            BlitEndpoint srcEndpoint;
            TResult ret = resolveBlitEndpoint(pSrc.get(), true, srcEndpoint);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            BlitEndpoint dstEndpoint;
            ret = resolveBlitEndpoint(pDst.get(), false, dstEndpoint);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            return doBlit(srcEndpoint, dstEndpoint, srcOffset, size, dstOffset, srcSub, dstSub);
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, TexturePtr(src), TexturePtr(dst), srcOffset, size, dstOffset, effSrcSub, effDstSub);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::generateMips(PixelBuffer *buffer)
    {
        if (!mCapabilities.checkGenerateMips(LOG_TAG_D3D11RENDERER, "generateMips", buffer))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](const PixelBufferPtr &buffer)
        {
            // 整张纹理的 SRV 覆盖全部 mip 与层，GenerateMips 按层各自从 mip 0 生成
            ID3D11ShaderResourceView *srv = getD3DSRView(buffer.get());
            if (srv == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "generateMips : render texture has no shader resource view !");
                return T3D_ERR_INVALID_POINTER;
            }
            mD3DDeviceContext->GenerateMips(srv);
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, PixelBufferPtr(buffer));
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::copyTexture(PixelBuffer *src, PixelBuffer *dst,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource,
        const TextureBox &srcBox, uint32_t dstX, uint32_t dstY, uint32_t dstZ)
    {
        TextureCopyInfo info {};
        TResult checkRet = RHICapabilities::checkCopyTexture(LOG_TAG_D3D11RENDERER, "copyTexture",
            src, dst, srcSubresource, dstSubresource, srcBox, dstX, dstY, dstZ, info);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        auto lambda = [this](const PixelBufferPtr &pSrc, const PixelBufferPtr &pDst, const TextureCopyInfo &info) -> TResult
        {
            ID3D11Resource *pSrcRes = getD3DResource(pSrc.get());
            ID3D11Resource *pDstRes = getD3DResource(pDst.get());
            if (pSrcRes == nullptr || pDstRes == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "copyTexture : source or destination D3D11 resource is null !");
                return T3D_ERR_INVALID_POINTER;
            }

            auto markCopyDstDirty = [this, &pDst]()
            {
                if (pDst != nullptr && pDst->getRHIResource() != nullptr
                    && pDst->getRHIResource()->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
                {
                    markResolveDirty(static_cast<D3D11PixelBuffer2D *>(pDst->getRHIResource().get()));
                }
            };

            if (info.isWholeResource)
            {
                mD3DDeviceContext->CopyResource(pDstRes, pSrcRes);
                markCopyDstDirty();
                return T3D_OK;
            }

            D3D11_BOX box {};
            const D3D11_BOX *pBox = nullptr;
            if (!info.isFullSubresource)
            {
                UINT right = info.srcX + info.copyWidth;
                UINT bottom = info.srcY + info.copyHeight;
                if (info.isCompressed)
                {
                    const UINT blockSize = PixelFormatUtil::getBlockSize(info.format);
                    right = ((right + blockSize - 1u) / blockSize) * blockSize;
                    bottom = ((bottom + blockSize - 1u) / blockSize) * blockSize;
                }
                box.left = info.srcX;
                box.top = info.srcY;
                box.front = info.srcZ;
                box.right = right;
                box.bottom = bottom;
                box.back = info.srcZ + info.copyDepth;
                pBox = &box;
            }

            for (uint32_t m = 0; m < info.resolvedSrc.mipCount; ++m)
            {
                for (uint32_t s = 0; s < info.resolvedSrc.sliceCount; ++s)
                {
                    const UINT srcSub = D3D11CalcSubresource(
                        info.resolvedSrc.mipLevel + m, info.resolvedSrc.firstSlice + s, info.srcMipLevels);
                    const UINT dstSub = D3D11CalcSubresource(
                        info.resolvedDst.mipLevel + m, info.resolvedDst.firstSlice + s, info.dstMipLevels);
                    mD3DDeviceContext->CopySubresourceRegion(
                        pDstRes, dstSub,
                        info.isFullSubresource ? 0u : info.dstX,
                        info.isFullSubresource ? 0u : info.dstY,
                        info.isFullSubresource ? 0u : info.dstZ,
                        pSrcRes, srcSub, pBox);
                }
            }

            markCopyDstDirty();
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, PixelBufferPtr(src), PixelBufferPtr(dst), info);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::copyBuffer(RenderBuffer *src, RenderBuffer *dst, size_t srcOffset, size_t size, size_t dstOffset)
    {
        if (src == nullptr || dst == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "copyBuffer : source or destination buffer is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        if (src->getRHIResource() == nullptr || dst->getRHIResource() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "copyBuffer : source or destination buffer has no RHI resource !");
            return T3D_ERR_INVALID_POINTER;
        }

        auto isLinearBuffer = [](const RHIResourcePtr &resource)
        {
            const RHIResource::ResourceType type = resource->getResourceType();
            return type == RHIResource::ResourceType::kVertexBuffer
                || type == RHIResource::ResourceType::kIndexBuffer
                || type == RHIResource::ResourceType::kConstantBuffer
                || type == RHIResource::ResourceType::kStructuredBuffer;
        };

        if (!isLinearBuffer(src->getRHIResource()) || !isLinearBuffer(dst->getRHIResource()))
        {
            // 纹理类资源请走 blit，那边才有格式/采样数的兼容性判断
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "copyBuffer : only vertex / index / constant / structured buffer are supported !");
            return T3D_ERR_D3D11_UNSUPPORTED_OPERATION;
        }

        if (dst->getUsage() == Usage::kImmutable)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "copyBuffer : destination buffer is immutable !");
            return T3D_ERR_D3D11_INVALID_USAGE;
        }

        auto lambda = [this](const RenderBufferPtr &pSrc, const RenderBufferPtr &pDst, size_t srcOffset, size_t size, size_t dstOffset) -> TResult
        {
            ID3D11Resource *pD3DSrcRes = getD3DResource(pSrc.get());
            ID3D11Resource *pD3DDstRes = getD3DResource(pDst.get());

            if (pD3DSrcRes == nullptr || pD3DDstRes == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "copyBuffer : failed to retrieve underlying D3D11 buffer !");
                return T3D_ERR_INVALID_POINTER;
            }

            if (pD3DSrcRes == pD3DDstRes)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "copyBuffer : source and destination are the same buffer !");
                return T3D_ERR_D3D11_INCOMPATIBLE_COPY;
            }

            // 以 GPU 侧的真实 ByteWidth 做边界校验，比引擎侧 CPU 镜像的大小可靠
            ID3D11Buffer *pD3DSrc = static_cast<ID3D11Buffer *>(pD3DSrcRes);
            ID3D11Buffer *pD3DDst = static_cast<ID3D11Buffer *>(pD3DDstRes);

            D3D11_BUFFER_DESC srcDesc;
            pD3DSrc->GetDesc(&srcDesc);
            D3D11_BUFFER_DESC dstDesc;
            pD3DDst->GetDesc(&dstDesc);

            // size 为 0 表示复制源缓冲从 srcOffset 起的剩余部分
            const size_t copySize = (size == 0) ? (srcDesc.ByteWidth - std::min<size_t>(srcOffset, srcDesc.ByteWidth)) : size;

            if (copySize == 0)
            {
                return T3D_OK;
            }

            if (srcOffset + copySize > srcDesc.ByteWidth || dstOffset + copySize > dstDesc.ByteWidth)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "copyBuffer : out of range ! src [%zu + %zu / %u] dst [%zu + %zu / %u]", srcOffset, copySize, srcDesc.ByteWidth, dstOffset, copySize, dstDesc.ByteWidth);
                return T3D_ERR_INVALID_PARAM;
            }

            if (srcOffset == 0 && dstOffset == 0 && copySize == srcDesc.ByteWidth && copySize == dstDesc.ByteWidth)
            {
                mD3DDeviceContext->CopyResource(pD3DDst, pD3DSrc);
            }
            else
            {
                // 线性缓冲的 D3D11_BOX 只有 X 方向有意义，其余维度必须填成 0..1
                D3D11_BOX box;
                box.left = static_cast<UINT>(srcOffset);
                box.right = static_cast<UINT>(srcOffset + copySize);
                box.top = 0;
                box.bottom = 1;
                box.front = 0;
                box.back = 1;

                mD3DDeviceContext->CopySubresourceRegion(pD3DDst, 0, static_cast<UINT>(dstOffset), 0, 0, pD3DSrc, 0, &box);
            }

            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(src), RenderBufferPtr(dst), srcOffset, size, dstOffset);
    }

    //--------------------------------------------------------------------------

    ID3D11Resource *D3D11Context::acquireStagingBuffer(uint32_t byteWidth)
    {
        const bool pooled = (byteWidth <= kStagingMaxPooledBytes);

        if (pooled)
        {
            const size_t maxCapacity = std::max<size_t>(size_t(byteWidth) * kStagingMaxReuseRatio, kStagingMinCapacity);
            StagingEntry *best = nullptr;
            for (auto &entry : mStagingPool)
            {
                if (!entry.InUse && entry.Pooled && entry.Usage == StagingEntry::Kind::kBuffer
                    && entry.ByteWidth >= byteWidth && entry.ByteWidth <= maxCapacity
                    && (best == nullptr || entry.ByteWidth < best->ByteWidth))
                {
                    best = &entry;
                }
            }

            if (best != nullptr)
            {
                best->InUse = true;
                return best->Resource;
            }
        }

        uint32_t capacity = byteWidth;
        if (pooled)
        {
            capacity = static_cast<uint32_t>(kStagingMinCapacity);
            while (capacity < byteWidth)
            {
                capacity <<= 1;
            }
        }

        D3D11_BUFFER_DESC desc;
        memset(&desc, 0, sizeof(desc));
        desc.ByteWidth = capacity;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

        ID3D11Buffer *staging = nullptr;
        HRESULT hr = mD3DDevice->CreateBuffer(&desc, nullptr, &staging);
        if (FAILED(hr))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "acquireStagingBuffer : failed to create staging buffer [%u bytes] ! DX ERROR [%d]", capacity, hr);
            return nullptr;
        }

        StagingEntry entry;
        entry.Resource = staging;
        entry.Usage = StagingEntry::Kind::kBuffer;
        entry.ByteWidth = capacity;
        entry.Bytes = capacity;
        entry.Pooled = pooled;
        addStagingEntry(entry, byteWidth);

        return staging;
    }

    //--------------------------------------------------------------------------

    static size_t calcTextureBytes(DXGI_FORMAT format, uint32_t width, uint32_t height, uint32_t depth)
    {
        const uint32_t blockBytes = D3D11Mapping::getBytesPerBlock(format);
        if (blockBytes != 0)
        {
            return size_t((width + 3) / 4) * ((height + 3) / 4) * depth * blockBytes;
        }
        return size_t(width) * height * depth * D3D11Mapping::getBytesPerPixel(format);
    }

    //--------------------------------------------------------------------------

    ID3D11Resource *D3D11Context::acquireStagingTexture(uint32_t dimension, DXGI_FORMAT format, uint32_t width, uint32_t height, uint32_t depth)
    {
        const size_t bytes = calcTextureBytes(format, width, height, depth);
        const bool pooled = (bytes <= kStagingMaxPooledBytes);

        for (auto &entry : mStagingPool)
        {
            if (pooled && !entry.InUse && entry.Pooled && entry.Usage == StagingEntry::Kind::kStagingTexture
                && entry.Dimension == dimension && entry.Format == format
                && entry.Width == width && entry.Height == height && entry.Depth == depth)
            {
                entry.InUse = true;
                return entry.Resource;
            }
        }

        ID3D11Resource *staging = nullptr;
        HRESULT hr = S_OK;

        if (dimension == 1)
        {
            D3D11_TEXTURE1D_DESC desc;
            memset(&desc, 0, sizeof(desc));
            desc.Width = width;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = format;
            desc.Usage = D3D11_USAGE_STAGING;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

            ID3D11Texture1D *tex = nullptr;
            hr = mD3DDevice->CreateTexture1D(&desc, nullptr, &tex);
            staging = tex;
        }
        else if (dimension == 3)
        {
            D3D11_TEXTURE3D_DESC desc;
            memset(&desc, 0, sizeof(desc));
            desc.Width = width;
            desc.Height = height;
            desc.Depth = depth;
            desc.MipLevels = 1;
            desc.Format = format;
            desc.Usage = D3D11_USAGE_STAGING;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

            ID3D11Texture3D *tex = nullptr;
            hr = mD3DDevice->CreateTexture3D(&desc, nullptr, &tex);
            staging = tex;
        }
        else
        {
            D3D11_TEXTURE2D_DESC desc;
            memset(&desc, 0, sizeof(desc));
            desc.Width = width;
            desc.Height = height;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = format;
            desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_STAGING;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

            ID3D11Texture2D *tex = nullptr;
            hr = mD3DDevice->CreateTexture2D(&desc, nullptr, &tex);
            staging = tex;
        }

        if (FAILED(hr) || staging == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "acquireStagingTexture : failed to create %uD staging texture [%u x %u x %u fmt=%d] ! DX ERROR [%d]", dimension, width, height, depth, format, hr);
            return nullptr;
        }

        StagingEntry entry;
        entry.Resource = staging;
        entry.Usage = StagingEntry::Kind::kStagingTexture;
        entry.Dimension = dimension;
        entry.Format = format;
        entry.Width = width;
        entry.Height = height;
        entry.Depth = depth;
        entry.Bytes = bytes;
        entry.Pooled = pooled;
        addStagingEntry(entry, bytes);

        return staging;
    }

    //--------------------------------------------------------------------------

    ID3D11Resource *D3D11Context::acquireResolveTexture(DXGI_FORMAT format, uint32_t width, uint32_t height)
    {
        const size_t bytes = calcTextureBytes(format, width, height, 1);
        const bool pooled = (bytes <= kStagingMaxPooledBytes);

        for (auto &entry : mStagingPool)
        {
            if (pooled && !entry.InUse && entry.Pooled && entry.Usage == StagingEntry::Kind::kResolveTexture
                && entry.Format == format && entry.Width == width && entry.Height == height)
            {
                entry.InUse = true;
                return entry.Resource;
            }
        }

        D3D11_TEXTURE2D_DESC desc;
        memset(&desc, 0, sizeof(desc));
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = format;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;

        ID3D11Texture2D *tex = nullptr;
        HRESULT hr = mD3DDevice->CreateTexture2D(&desc, nullptr, &tex);
        if (FAILED(hr))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "acquireResolveTexture : failed to create resolve texture [%u x %u fmt=%d] ! DX ERROR [%d]", width, height, format, hr);
            return nullptr;
        }

        StagingEntry entry;
        entry.Resource = tex;
        entry.Usage = StagingEntry::Kind::kResolveTexture;
        entry.Dimension = 2;
        entry.Format = format;
        entry.Width = width;
        entry.Height = height;
        entry.Depth = 1;
        entry.Bytes = bytes;
        entry.Pooled = pooled;
        addStagingEntry(entry, bytes);

        return tex;
    }

    //--------------------------------------------------------------------------

    void D3D11Context::addStagingEntry(StagingEntry &entry, size_t requestBytes)
    {
        entry.InUse = true;
        mStagingPool.push_back(entry);

        T3D_LOG_DEBUG(LOG_TAG_D3D11RENDERER, "staging pool : created %s %s [%zu bytes] for [%zu bytes], %zu entries",
            entry.Pooled ? "pooled" : "one-shot", stagingKindName(static_cast<uint32_t>(entry.Usage)),
            entry.Bytes, requestBytes, mStagingPool.size());
    }

    //--------------------------------------------------------------------------

    void D3D11Context::releaseStaging(ID3D11Resource *resource)
    {
        if (resource == nullptr)
        {
            return;
        }

        for (auto itr = mStagingPool.begin(); itr != mStagingPool.end(); ++itr)
        {
            if (itr->Resource != resource)
            {
                continue;
            }

            if (itr->Pooled)
            {
                itr->InUse = false;
                itr->LastReleaseMs = steadyMilliseconds();
            }
            else
            {
                D3D_SAFE_RELEASE(itr->Resource)
                mStagingPool.erase(itr);
                T3D_LOG_DEBUG(LOG_TAG_D3D11RENDERER, "staging pool : released one-shot resource, %zu entries", mStagingPool.size());
            }
            return;
        }
    }

    //--------------------------------------------------------------------------

    void D3D11Context::trimStagingPool()
    {
        if (mStagingPool.empty())
        {
            return;
        }

        const uint64_t now = steadyMilliseconds();
        size_t idleBytes = 0;

        for (auto itr = mStagingPool.begin(); itr != mStagingPool.end(); )
        {
            if (!itr->InUse && itr->Pooled)
            {
                if (now - itr->LastReleaseMs >= kStagingIdleTimeoutMs)
                {
                    T3D_LOG_DEBUG(LOG_TAG_D3D11RENDERER, "staging pool : evicted idle %s [%zu bytes] after timeout, %zu entries",
                        stagingKindName(static_cast<uint32_t>(itr->Usage)), itr->Bytes, mStagingPool.size() - 1);
                    D3D_SAFE_RELEASE(itr->Resource)
                    itr = mStagingPool.erase(itr);
                    continue;
                }
                idleBytes += itr->Bytes;
            }
            ++itr;
        }

        while (idleBytes > kStagingMaxIdleBytes)
        {
            auto oldest = mStagingPool.end();
            for (auto itr = mStagingPool.begin(); itr != mStagingPool.end(); ++itr)
            {
                if (!itr->InUse && itr->Pooled
                    && (oldest == mStagingPool.end() || itr->LastReleaseMs < oldest->LastReleaseMs))
                {
                    oldest = itr;
                }
            }

            idleBytes -= oldest->Bytes;
            T3D_LOG_DEBUG(LOG_TAG_D3D11RENDERER, "staging pool : evicted idle %s [%zu bytes] over idle budget, %zu entries",
                stagingKindName(static_cast<uint32_t>(oldest->Usage)), oldest->Bytes, mStagingPool.size() - 1);
            D3D_SAFE_RELEASE(oldest->Resource)
            mStagingPool.erase(oldest);
        }
    }

    //--------------------------------------------------------------------------

    void D3D11Context::destroyStagingPool()
    {
        for (auto &entry : mStagingPool)
        {
            D3D_SAFE_RELEASE(entry.Resource)
        }

        mStagingPool.clear();
    }

    //--------------------------------------------------------------------------

    ReadbackHandle D3D11Context::allocReadbackRequest(RenderBuffer *src, bool isTexture, ReadbackRequest *&outRequest)
    {
        outRequest = nullptr;

        if (!mInRender)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "readback : map() must be called between beginRender() and endRender() !");
            return ReadbackHandle::invalid();
        }

        if (src == nullptr || !src->hasValidRHIResource())
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "readback : source buffer is null or has no valid RHI resource !");
            return ReadbackHandle::invalid();
        }

        if ((src->getCPUAccessMode() & kCPURead) != kCPURead)
        {
            // kCPURead 是引擎的读回许可，不是让资源带上原生 CPU_ACCESS_READ。
            // 活纹理 / RT / VB 仍然是 DEFAULT 或 IMMUTABLE，读回走内部 staging
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "readback : source was not created with kCPURead, "
                "readback is rejected. Declare kCPURead at creation time; it does not turn the "
                "resource into a STAGING one !");
            return ReadbackHandle::invalid();
        }

        const RHIResource::ResourceType type = src->getRHIResource()->getResourceType();
        const bool isTextureResource = (type == RHIResource::ResourceType::kPixelBuffer1D
            || type == RHIResource::ResourceType::kPixelBuffer2D
            || type == RHIResource::ResourceType::kPixelBuffer3D
            || type == RHIResource::ResourceType::kPixelBufferCubemap);
        const bool isLinearResource = (type == RHIResource::ResourceType::kVertexBuffer
            || type == RHIResource::ResourceType::kIndexBuffer
            || type == RHIResource::ResourceType::kConstantBuffer
            || type == RHIResource::ResourceType::kStructuredBuffer);

        if (isTexture && !isTextureResource)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "map : resource type [%d] is not a texture, use the buffer overload !", (int32_t)type);
            return ReadbackHandle::invalid();
        }

        if (!isTexture && !isLinearResource)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "map : resource type [%d] is not a linear buffer, use the texture overload !", (int32_t)type);
            return ReadbackHandle::invalid();
        }

        // 0xFFFFFFFF 是 ReadbackHandle 的无效标记，不能发出去
        if (mNextReadbackIndex >= 0xFFFFFFFFu)
        {
            mNextReadbackIndex = 0;
        }

        ReadbackHandle handle;
        handle.index = mNextReadbackIndex++;
        handle.generation = mReadbackGeneration++;

        ReadbackRequest &request = mPendingReadbacks[handle.index];
        request.Handle = handle;
        request.Src = RenderBufferPtr(src);
        request.IsTexture = isTexture;

        outRequest = &request;

        return handle;
    }

    //--------------------------------------------------------------------------

    ReadbackHandle D3D11Context::map(RenderBuffer *src, size_t offset, size_t size)
    {
        if (src != nullptr && src->hasValidRHIResource())
        {
            const RHIResource::ResourceType type = src->getRHIResource()->getResourceType();
            const bool isLinear = (type == RHIResource::ResourceType::kVertexBuffer
                || type == RHIResource::ResourceType::kIndexBuffer
                || type == RHIResource::ResourceType::kConstantBuffer
                || type == RHIResource::ResourceType::kStructuredBuffer);
            if (isLinear)
            {
                const size_t gpuSize = src->getGPUSizeInBytes();
                if (gpuSize > 0 && (offset >= gpuSize || (size > 0 && size > gpuSize - offset)))
                {
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "map : buffer out of range ! [%zu + %zu / %zu]", offset, size, gpuSize);
                    return ReadbackHandle::invalid();
                }
            }
        }

        ReadbackRequest *request = nullptr;
        ReadbackHandle handle = allocReadbackRequest(src, false, request);
        if (!handle.isValid())
        {
            return handle;
        }

        request->BufferOffset = offset;
        request->BufferSize = size;
        request->BytesPerPixel = 1;

        // 真实尺寸要问 GPU 侧的 ByteWidth，和 copyBuffer 的越界校验保持同一口径，
        // 所以整段逻辑放在 RHI 线程上执行。这里只入队，绝不 Map
        auto lambda = [this](ReadbackRequest *request, const RenderBufferPtr &src) -> TResult
        {
            request->CopyRecorded = true;

            ID3D11Resource *srcResource = getD3DResource(src.get());
            if (srcResource == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "map : failed to retrieve underlying D3D11 buffer !");
                request->CopyResult = T3D_ERR_INVALID_POINTER;
                return request->CopyResult;
            }

            D3D11_BUFFER_DESC srcDesc;
            static_cast<ID3D11Buffer *>(srcResource)->GetDesc(&srcDesc);

            const size_t offset = std::min<size_t>(request->BufferOffset, srcDesc.ByteWidth);
            const size_t copySize = (request->BufferSize == 0) ? (srcDesc.ByteWidth - offset) : request->BufferSize;

            if (copySize == 0 || offset + copySize > srcDesc.ByteWidth)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "map : buffer out of range ! [%zu + %zu / %u]", offset, copySize, srcDesc.ByteWidth);
                request->CopyResult = T3D_ERR_INVALID_PARAM;
                return request->CopyResult;
            }

            ID3D11Resource *staging = acquireStagingBuffer(static_cast<uint32_t>(copySize));
            if (staging == nullptr)
            {
                request->CopyResult = T3D_ERR_D3D11_CREATE_BUFFER;
                return request->CopyResult;
            }

            request->Staging = staging;
            request->CopyWidth = static_cast<uint32_t>(copySize);
            request->TightRowPitch = static_cast<uint32_t>(copySize);
            request->TightSlicePitch = static_cast<uint32_t>(copySize);
            request->TotalBytes = copySize;

            // 线性缓冲的 D3D11_BOX 只有 X 方向有意义，其余维度必须填成 0..1
            D3D11_BOX box;
            box.left = static_cast<UINT>(offset);
            box.right = static_cast<UINT>(offset + copySize);
            box.top = 0;
            box.bottom = 1;
            box.front = 0;
            box.back = 1;

            mD3DDeviceContext->CopySubresourceRegion(staging, 0, 0, 0, 0, srcResource, 0, &box);

            request->CopyResult = T3D_OK;
            return T3D_OK;
        };

        ENQUEUE_UNIQUE_COMMAND(lambda, request, RenderBufferPtr(src));

        return handle;
    }

    //--------------------------------------------------------------------------

    ReadbackHandle D3D11Context::map(RenderBuffer *src, const ReadbackRegion &region)
    {
        ReadbackRequest *request = nullptr;
        ReadbackHandle handle = allocReadbackRequest(src, true, request);
        if (!handle.isValid())
        {
            return handle;
        }

        request->Region = region;

        auto lambda = [this](ReadbackRequest *request, const RenderBufferPtr &src) -> TResult
        {
            request->CopyRecorded = true;

            ID3D11Resource *srcResource = getD3DResource(src.get());
            if (srcResource == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "map : failed to retrieve underlying D3D11 texture !");
                request->CopyResult = T3D_ERR_INVALID_POINTER;
                return request->CopyResult;
            }

            BlitEndpoint desc;
            describeD3DResource(srcResource, desc);
            uint32_t dimension = 2;
            uint32_t mipLevels = 1;
            uint32_t arraySize = 1;

            D3D11_RESOURCE_DIMENSION resDim = D3D11_RESOURCE_DIMENSION_UNKNOWN;
            srcResource->GetType(&resDim);

            if (resDim == D3D11_RESOURCE_DIMENSION_TEXTURE1D)
            {
                dimension = 1;
                D3D11_TEXTURE1D_DESC d;
                static_cast<ID3D11Texture1D *>(srcResource)->GetDesc(&d);
                mipLevels = d.MipLevels;
                arraySize = d.ArraySize;
            }
            else if (resDim == D3D11_RESOURCE_DIMENSION_TEXTURE3D)
            {
                dimension = 3;
                D3D11_TEXTURE3D_DESC d;
                static_cast<ID3D11Texture3D *>(srcResource)->GetDesc(&d);
                mipLevels = d.MipLevels;
            }
            else if (resDim == D3D11_RESOURCE_DIMENSION_TEXTURE2D)
            {
                D3D11_TEXTURE2D_DESC d;
                static_cast<ID3D11Texture2D *>(srcResource)->GetDesc(&d);
                mipLevels = d.MipLevels;
                arraySize = d.ArraySize;
            }
            else
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "map : resource is not a texture !");
                request->CopyResult = T3D_ERR_D3D11_UNSUPPORTED_OPERATION;
                return request->CopyResult;
            }

            // 压缩格式按 4x4 块打包，一个「单元」是一块；深度模板是位域，不能读回
            const uint32_t blockBytes = D3D11Mapping::getBytesPerBlock(desc.Format);
            const uint32_t blockSize = (blockBytes != 0) ? 4 : 1;
            const uint32_t bpp = (blockBytes != 0) ? blockBytes : D3D11Mapping::getBytesPerPixel(desc.Format);
            if (bpp == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "map : format [%d] is not supported for readback "
                    "(depth / stencil formats are out of scope) !", desc.Format);
                request->CopyResult = T3D_ERR_D3D11_UNSUPPORTED_OPERATION;
                return request->CopyResult;
            }

            const ReadbackRegion &region = request->Region;
            if (region.mipLevel >= mipLevels || region.arraySlice >= arraySize)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "map : out of range ! mip [%u / %u] slice [%u / %u]", region.mipLevel, mipLevels, region.arraySlice, arraySize);
                request->CopyResult = T3D_ERR_INVALID_PARAM;
                return request->CopyResult;
            }

            const uint32_t mipWidth = std::max<uint32_t>(1, desc.Width >> region.mipLevel);
            const uint32_t mipHeight = std::max<uint32_t>(1, desc.Height >> region.mipLevel);
            const uint32_t mipDepth = std::max<uint32_t>(1, desc.Depth >> region.mipLevel);

            const uint32_t offsetX = static_cast<uint32_t>(region.offset.x());
            const uint32_t offsetY = (dimension >= 2) ? static_cast<uint32_t>(region.offset.y()) : 0;
            const uint32_t offsetZ = (dimension == 3) ? static_cast<uint32_t>(region.offset.z()) : 0;

            uint32_t copyWidth = static_cast<uint32_t>(region.size.x());
            uint32_t copyHeight = (dimension >= 2) ? static_cast<uint32_t>(region.size.y()) : 1;
            uint32_t copyDepth = (dimension == 3) ? static_cast<uint32_t>(region.size.z()) : 1;

            // size 全 0 表示该 mip / slice 的整层
            if (copyWidth == 0)
            {
                copyWidth = mipWidth - std::min(offsetX, mipWidth);
            }
            if (copyHeight == 0)
            {
                copyHeight = (dimension >= 2) ? (mipHeight - std::min(offsetY, mipHeight)) : 1;
            }
            if (copyDepth == 0)
            {
                copyDepth = (dimension == 3) ? (mipDepth - std::min(offsetZ, mipDepth)) : 1;
            }

            if (copyWidth == 0 || copyHeight == 0 || copyDepth == 0
                || offsetX + copyWidth > mipWidth
                || (dimension >= 2 && offsetY + copyHeight > mipHeight)
                || (dimension == 3 && offsetZ + copyDepth > mipDepth))
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "map : region out of range ! "
                    "offset [%u %u %u] size [%u %u %u] mip size [%u %u %u]",
                    offsetX, offsetY, offsetZ, copyWidth, copyHeight, copyDepth, mipWidth, mipHeight, mipDepth);
                request->CopyResult = T3D_ERR_INVALID_PARAM;
                return request->CopyResult;
            }

            // 压缩格式只能按整块拷：起点必须对齐到块，终点要么对齐到块，要么正好落在该级 mip 的边上。
            // 末级 mip 不足一块时按物理尺寸（整块）拷，D3D11 对 BC 的 box 就是这么要求的
            uint32_t boxWidth = copyWidth;
            uint32_t boxHeight = copyHeight;
            if (blockSize > 1)
            {
                const bool alignedX = (offsetX % blockSize == 0)
                    && (copyWidth % blockSize == 0 || offsetX + copyWidth == mipWidth);
                const bool alignedY = (offsetY % blockSize == 0)
                    && (copyHeight % blockSize == 0 || offsetY + copyHeight == mipHeight);
                if (!alignedX || !alignedY)
                {
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "map : region of compressed texture must be aligned to "
                        "%u x %u blocks ! offset [%u %u] size [%u %u] mip size [%u %u]",
                        blockSize, blockSize, offsetX, offsetY, copyWidth, copyHeight, mipWidth, mipHeight);
                    request->CopyResult = T3D_ERR_INVALID_PARAM;
                    return request->CopyResult;
                }
                boxWidth = (copyWidth + blockSize - 1) / blockSize * blockSize;
                boxHeight = (copyHeight + blockSize - 1) / blockSize * blockSize;
            }

            // D3D11 的子资源索引恒为 arraySlice * mipLevels + mipLevel，与 buildSubresourceData 一致
            uint32_t srcSubresource = region.arraySlice * mipLevels + region.mipLevel;

            // 只有 Resolve 中转是从池子里租来的；srcResource 本身是调用方的活资源，
            // 任何情况下都不能还进池子
            ID3D11Resource *resolved = nullptr;

            if (desc.SampleCount > 1)
            {
                D3D11PixelBuffer2D *d3dPB2D = (src->getRHIResource() != nullptr
                    && src->getRHIResource()->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
                    ? static_cast<D3D11PixelBuffer2D *>(src->getRHIResource().get())
                    : nullptr;
                if (d3dPB2D != nullptr && d3dPB2D->D3DResolveTex != nullptr)
                {
                    // 具备内部单采样 Resolve 副本的 MSAA 颜色渲染纹理：按需同步后直接拷贝，避免重复 Resolve 与额外临时分配
                    ensureResolveUpToDate(d3dPB2D);
                    srcResource = d3dPB2D->D3DResolveTex;
                    srcSubresource = 0;
                }
                else
                {
                    // ResolveSubresource 的目标不能是 STAGING，先落到一张 DEFAULT 上。
                    // MSAA 纹理没有 mip，Resolve 之后子资源恒为 0
                    resolved = acquireResolveTexture(desc.Format, desc.Width, desc.Height);
                    if (resolved == nullptr)
                    {
                        request->CopyResult = T3D_ERR_D3D11_CREATE_TEXTURE2D;
                        return request->CopyResult;
                    }

                    ScopedD3D11BlitPredicationGuard predGuard(mD3DDeviceContext);
                    mD3DDeviceContext->ResolveSubresource(resolved, 0, srcResource, srcSubresource, desc.Format);

                    srcResource = resolved;
                    srcSubresource = 0;
                }
            }

            ID3D11Resource *staging = acquireStagingTexture(dimension, desc.Format, boxWidth, boxHeight, copyDepth);
            if (staging == nullptr)
            {
                if (resolved != nullptr)
                {
                    releaseStaging(resolved);
                }
                request->CopyResult = T3D_ERR_D3D11_CREATE_TEXTURE2D;
                return request->CopyResult;
            }

            request->Staging = staging;
            request->Subresource = srcSubresource;
            request->BytesPerPixel = bpp;
            request->EngineFormat = PixelFormat::E_PF_UNKNOWN;
            if (src->getType() == RenderResource::Type::kPixelBuffer1D)
            {
                request->EngineFormat = static_cast<PixelBuffer1D *>(src.get())->getDescriptor().format;
            }
            else if (src->getType() == RenderResource::Type::kPixelBuffer2D)
            {
                request->EngineFormat = static_cast<PixelBuffer2D *>(src.get())->getDescriptor().format;
            }
            else if (src->getType() == RenderResource::Type::kPixelBuffer3D)
            {
                request->EngineFormat = static_cast<PixelBuffer3D *>(src.get())->getDescriptor().format;
            }
            else if (src->getType() == RenderResource::Type::kPixelBufferCubemap)
            {
                request->EngineFormat = static_cast<PixelBufferCubemap *>(src.get())->getDescriptor().format;
            }
            request->CopyWidth = copyWidth;
            request->CopyHeight = copyHeight;
            request->CopyDepth = copyDepth;
            request->CopyRows = boxHeight / blockSize;
            request->TightRowPitch = (boxWidth / blockSize) * bpp;
            request->TightSlicePitch = request->TightRowPitch * request->CopyRows;
            request->TotalBytes = static_cast<size_t>(request->TightSlicePitch) * copyDepth;

            D3D11_BOX box;
            box.left = offsetX;
            box.right = offsetX + boxWidth;
            box.top = offsetY;
            box.bottom = offsetY + boxHeight;
            box.front = offsetZ;
            box.back = offsetZ + copyDepth;

            mD3DDeviceContext->CopySubresourceRegion(staging, 0, 0, 0, 0, srcResource, srcSubresource, &box);

            if (resolved != nullptr)
            {
                // Resolve 中转已经用完，还回池子；immediate context 是顺序执行的，
                // 后面的读回再租到同一张时，本次 Copy 早就录完了
                releaseStaging(resolved);
            }

            request->CopyResult = T3D_OK;
            return T3D_OK;
        };

        ENQUEUE_UNIQUE_COMMAND(lambda, request, RenderBufferPtr(src));

        return handle;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::unmap(ReadbackHandle handle, Buffer &dst)
    {
        return finishReadback(handle, dst);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::finishReadback(ReadbackHandle handle, Buffer &dst)
    {
        dst.release();
        dst.DataSize = 0;

        auto itr = mPendingReadbacks.find(handle.index);
        if (!handle.isValid() || itr == mPendingReadbacks.end()
            || itr->second.Handle.generation != handle.generation)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "unmap : invalid or already consumed readback handle !");
            return T3D_ERR_INVALID_PARAM;
        }

        // 本帧的 Copy 还躺在入队表里没执行。syncRHIThread 先等 beginFrame 那批跑完，
        // 再把入队表推去执行，Copy 完成之后才轮到下面的 Map
        T3D_AGENT.syncRHIThread();

        ReadbackRequest &request = itr->second;
        TResult ret = request.CopyResult;

        if (T3D_OK == ret && !request.CopyRecorded)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "unmap : copy command has not been executed. "
                "map must be called inside onRender, unmap inside onPostRender !");
            ret = T3D_ERR_FAIL;
        }

        if (T3D_OK == ret)
        {
            // Map 只能发生在 RHI 线程：immediate context 不是自由线程的。
            // 结果写回 request，跨线程时 ENQUEUE 的返回值只是入队结果，拿不到执行结果
            auto lambda = [this](ReadbackRequest *request, Buffer *dst) -> TResult
            {
                D3D11_MAPPED_SUBRESOURCE mapped;
                memset(&mapped, 0, sizeof(mapped));

                HRESULT hr = mD3DDeviceContext->Map(request->Staging, 0, D3D11_MAP_READ, 0, &mapped);
                if (FAILED(hr))
                {
                    if (handleDeviceError(hr, "ID3D11DeviceContext::Map(Readback)"))
                    {
                        request->CopyResult = T3D_ERR_RENDER_DEVICE_LOST;
                    }
                    else
                    {
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "unmap : failed to map staging resource ! DX ERROR [0x%08lX]",
                            static_cast<unsigned long>(hr));
                        request->CopyResult = T3D_ERR_D3D11_MAP_RESOURCE;
                    }
                    return request->CopyResult;
                }

                uint8_t *out = dst->Data;
                const uint8_t *in = static_cast<const uint8_t *>(mapped.pData);

                if (request->IsTexture)
                {
                    // GPU 的 RowPitch 通常大于 width * bpp，整块 memcpy 会把 padding 当像素
                    for (uint32_t z = 0; z < request->CopyDepth; ++z)
                    {
                        for (uint32_t y = 0; y < request->CopyRows; ++y)
                        {
                            memcpy(out + z * request->TightSlicePitch + y * request->TightRowPitch,
                                in + z * mapped.DepthPitch + y * mapped.RowPitch,
                                request->TightRowPitch);
                        }
                    }

                    if (PixelFormatUtil::isPacked24Bit(request->EngineFormat))
                    {
                        const size_t packedBytes = static_cast<size_t>(request->CopyWidth) * 3u
                            * request->CopyHeight * request->CopyDepth;
                        uint8_t *packed = T3D_POD_NEW_ARRAY(uint8_t, packedBytes);
                        PixelFormatUtil::packPacked24Bit(out, request->TightRowPitch,
                            request->CopyWidth, request->CopyHeight, request->CopyDepth,
                            packed, request->CopyWidth * 3u, request->CopyWidth * 3u * request->CopyHeight);
                        T3D_POD_SAFE_DELETE_ARRAY(dst->Data);
                        dst->Data = packed;
                        dst->DataSize = packedBytes;
                    }
                }
                else
                {
                    // 数据从 staging 的偏移 0 开始存放；池里的缓冲可能比本次读回大，只拷 TotalBytes
                    memcpy(out, in, request->TotalBytes);
                }

                mD3DDeviceContext->Unmap(request->Staging, 0);

                request->CopyResult = T3D_OK;
                return T3D_OK;
            };

            dst.release();
            dst.DataSize = request.TotalBytes;
            dst.Data = T3D_POD_NEW_ARRAY(uint8_t, request.TotalBytes);

            ENQUEUE_UNIQUE_COMMAND(lambda, &request, &dst);

            // 把 Map 推去执行，返回时 dst 已经填好
            T3D_AGENT.syncRHIThread();

            ret = request.CopyResult;
        }

        releaseStaging(request.Staging);
        mPendingReadbacks.erase(itr);

        if (T3D_FAILED(ret))
        {
            dst.release();
            dst.DataSize = 0;
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::writeBuffer(RenderBuffer *renderBuffer, const Buffer &buffer, bool discardWholeBuffer, size_t dstOffset)
    {
        TResult ret = mCapabilities.checkWriteBuffer(LOG_TAG_D3D11RENDERER, "writeBuffer",
            renderBuffer, buffer, discardWholeBuffer, dstOffset, /*requireDynamicUsage=*/true);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        // 入队前在主线程按已校验参数与能力位确定 Map 语义，避免 RHI 线程重读可变能力位
        const D3D11_MAP d3dMapType = discardWholeBuffer ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE;

        // 多线程模式下，Buffer::Data 指向的内存可能在 RHI 线程执行前被释放
        // （栈变量超出作用域或堆内存被 caller 主动 delete）。
        // 因此必须深拷贝数据，让 command 对象持有独立的副本。
        Buffer ownedBuffer;
        ownedBuffer.DataSize = buffer.DataSize;
        ownedBuffer.Data = T3D_POD_NEW_ARRAY(uint8_t, buffer.DataSize);
        memcpy(ownedBuffer.Data, buffer.Data, buffer.DataSize);

        auto lambda = [this](const RenderBufferPtr &renderBuffer, Buffer &buffer, D3D11_MAP d3dMapType, size_t dstOffset)
        {
            TResult ret = T3D_OK;

            do
            {
                ID3D11Resource *pD3DResource = getD3DResource(renderBuffer.get());
                if (pD3DResource == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to retrieve underlying D3D11 resource when write buffer ! Type [%d]",
                        (int32_t)renderBuffer->getRHIResource()->getResourceType());
                    ret = T3D_ERR_INVALID_POINTER;
                    break;
                }

                D3D11_MAPPED_SUBRESOURCE d3dMapData;
                memset(&d3dMapData, 0, sizeof(d3dMapData));

                // map buffer
                HRESULT hr = mD3DDeviceContext->Map(pD3DResource, 0, d3dMapType, 0, &d3dMapData);
                if (FAILED(hr))
                {
                    if (handleDeviceError(hr, "ID3D11DeviceContext::Map(WriteBuffer)"))
                    {
                        ret = T3D_ERR_RENDER_DEVICE_LOST;
                    }
                    else
                    {
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "Failed to map data when write buffer ! DX ERROR [0x%08lX]",
                            static_cast<unsigned long>(hr));
                        ret = T3D_ERR_D3D11_MAP_RESOURCE;
                    }
                    break;
                }

                // write data
                memcpy(static_cast<uint8_t *>(d3dMapData.pData) + dstOffset, buffer.Data, buffer.DataSize);

                // unmap buffer
                mD3DDeviceContext->Unmap(pD3DResource, 0);
            } while (false);

            // 释放深拷贝的数据（无论 Map 成功与否都需要释放）
            buffer.release();

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(renderBuffer), ownedBuffer, d3dMapType, dstOffset);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::updateTexture(PixelBuffer *buffer, uint32_t mipLevel, uint32_t arraySlice,
        const TextureBox &box, const void *data, uint32_t rowPitch, uint32_t depthPitch)
    {
        TextureUpdateInfo info;
        TResult ret = mCapabilities.checkUpdateTexture(LOG_TAG_D3D11RENDERER, "updateTexture",
            buffer, mipLevel, arraySlice, box, data, rowPitch, depthPitch, info);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        const bool isDynamicUsage = (buffer->getUsage() == Usage::kDynamic
            && (buffer->getCPUAccessMode() & kCPUWrite) != 0);
        if (isDynamicUsage && (mipLevel != 0 || arraySlice != 0 || !info.isFullSubresource))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER,
                "updateTexture : Usage::kDynamic texture uses Map(WRITE_DISCARD) and only supports "
                "full mip 0 / slice 0 update (got mip=%u slice=%u full=%d); use Usage::kStatic for partial updates !",
                mipLevel, arraySlice, info.isFullSubresource ? 1 : 0);
            return T3D_ERR_D3D11_INVALID_USAGE;
        }

        Buffer ownedBuffer;
        RHICapabilities::packTextureUpdateData(info, data, ownedBuffer);
        if (PixelFormatUtil::isPacked24Bit(info.format))
        {
            Buffer expanded;
            const uint32_t dstRowPitch = info.copyWidth * 4u;
            const uint32_t dstSlicePitch = dstRowPitch * info.copyHeight;
            expanded.DataSize = static_cast<size_t>(dstSlicePitch) * info.copyDepth;
            expanded.Data = T3D_POD_NEW_ARRAY(uint8_t, expanded.DataSize);
            PixelFormatUtil::expandPacked24Bit(ownedBuffer.Data, info.tightRowPitch,
                info.copyWidth, info.copyHeight, info.copyDepth,
                expanded.Data, dstRowPitch, dstSlicePitch);
            ownedBuffer.release();
            ownedBuffer = expanded;
            info.tightRowPitch = dstRowPitch;
            info.tightSlicePitch = dstSlicePitch;
            info.tightTotalBytes = expanded.DataSize;
        }

        auto lambda = [this](const PixelBufferPtr &pixelBuffer, Buffer ownedBuffer,
            uint32_t mipLevel, uint32_t arraySlice, TextureUpdateInfo info) -> TResult
        {
            TResult ret = T3D_OK;

            do
            {
                ID3D11Resource *pD3DResource = getD3DResource(pixelBuffer.get());
                if (pD3DResource == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "updateTexture : failed to retrieve underlying D3D11 texture !");
                    ret = T3D_ERR_INVALID_POINTER;
                    break;
                }

                D3D11_RESOURCE_DIMENSION resDim = D3D11_RESOURCE_DIMENSION_UNKNOWN;
                pD3DResource->GetType(&resDim);

                D3D11_USAGE d3dUsage = D3D11_USAGE_DEFAULT;
                UINT d3dCPUAccess = 0;
                switch (resDim)
                {
                case D3D11_RESOURCE_DIMENSION_TEXTURE1D:
                    {
                        D3D11_TEXTURE1D_DESC desc;
                        static_cast<ID3D11Texture1D *>(pD3DResource)->GetDesc(&desc);
                        d3dUsage = desc.Usage;
                        d3dCPUAccess = desc.CPUAccessFlags;
                    }
                    break;
                case D3D11_RESOURCE_DIMENSION_TEXTURE2D:
                    {
                        D3D11_TEXTURE2D_DESC desc;
                        static_cast<ID3D11Texture2D *>(pD3DResource)->GetDesc(&desc);
                        d3dUsage = desc.Usage;
                        d3dCPUAccess = desc.CPUAccessFlags;
                    }
                    break;
                case D3D11_RESOURCE_DIMENSION_TEXTURE3D:
                    {
                        D3D11_TEXTURE3D_DESC desc;
                        static_cast<ID3D11Texture3D *>(pD3DResource)->GetDesc(&desc);
                        d3dUsage = desc.Usage;
                        d3dCPUAccess = desc.CPUAccessFlags;
                    }
                    break;
                default:
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "updateTexture : unexpected D3D11 resource dimension [%d] !",
                        static_cast<int32_t>(resDim));
                    ret = T3D_ERR_INVALID_PARAM;
                    break;
                }

                if (T3D_FAILED(ret))
                {
                    break;
                }

                const UINT subresource = D3D11CalcSubresource(mipLevel, arraySlice, info.mipLevels);

                if (d3dUsage == D3D11_USAGE_DYNAMIC || d3dUsage == D3D11_USAGE_STAGING)
                {
                    if ((d3dCPUAccess & D3D11_CPU_ACCESS_WRITE) == 0)
                    {
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "updateTexture : staging/dynamic texture lacks D3D11_CPU_ACCESS_WRITE !");
                        ret = T3D_ERR_D3D11_INVALID_USAGE;
                        break;
                    }
                    if (!info.isFullSubresource)
                    {
                        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "updateTexture : Map-based update requires a full subresource !");
                        ret = T3D_ERR_D3D11_INVALID_USAGE;
                        break;
                    }

                    const D3D11_MAP mapType = (d3dUsage == D3D11_USAGE_DYNAMIC)
                        ? D3D11_MAP_WRITE_DISCARD
                        : D3D11_MAP_WRITE;
                    D3D11_MAPPED_SUBRESOURCE mapped;
                    memset(&mapped, 0, sizeof(mapped));

                    HRESULT hr = mD3DDeviceContext->Map(pD3DResource, subresource, mapType, 0, &mapped);
                    if (FAILED(hr))
                    {
                        if (handleDeviceError(hr, "ID3D11DeviceContext::Map(UpdateTexture)"))
                        {
                            ret = T3D_ERR_RENDER_DEVICE_LOST;
                        }
                        else
                        {
                            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "updateTexture : Map failed ! DX ERROR [0x%08lX]",
                                static_cast<unsigned long>(hr));
                            ret = T3D_ERR_D3D11_MAP_RESOURCE;
                        }
                        break;
                    }

                    for (uint32_t z = 0; z < info.copyDepth; ++z)
                    {
                        const uint8_t *srcSlice = ownedBuffer.Data + static_cast<size_t>(z) * info.tightSlicePitch;
                        uint8_t *dstSlice = static_cast<uint8_t *>(mapped.pData) + static_cast<size_t>(z) * mapped.DepthPitch;
                        for (uint32_t y = 0; y < info.rowCount; ++y)
                        {
                            memcpy(dstSlice + static_cast<size_t>(y) * mapped.RowPitch,
                                srcSlice + static_cast<size_t>(y) * info.tightRowPitch,
                                info.tightRowPitch);
                        }
                    }

                    mD3DDeviceContext->Unmap(pD3DResource, subresource);
                }
                else if (d3dUsage == D3D11_USAGE_DEFAULT)
                {
                    if (info.isFullSubresource)
                    {
                        mD3DDeviceContext->UpdateSubresource(pD3DResource, subresource, nullptr,
                            ownedBuffer.Data, info.tightRowPitch, info.tightSlicePitch);
                    }
                    else
                    {
                        const uint32_t blockSize = info.isCompressed ? PixelFormatUtil::getBlockSize(info.format) : 1u;
                        const uint32_t boxWidth = (info.copyWidth + blockSize - 1) / blockSize * blockSize;
                        const uint32_t boxHeight = (info.copyHeight + blockSize - 1) / blockSize * blockSize;

                        D3D11_BOX d3dBox;
                        d3dBox.left = info.offsetX;
                        d3dBox.right = info.offsetX + boxWidth;
                        d3dBox.top = info.offsetY;
                        d3dBox.bottom = info.offsetY + boxHeight;
                        d3dBox.front = info.offsetZ;
                        d3dBox.back = info.offsetZ + info.copyDepth;

                        mD3DDeviceContext->UpdateSubresource(pD3DResource, subresource, &d3dBox,
                            ownedBuffer.Data, info.tightRowPitch, info.tightSlicePitch);
                    }
                }
                else
                {
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "updateTexture : D3D11_USAGE_IMMUTABLE texture cannot be updated !");
                    ret = T3D_ERR_D3D11_INVALID_USAGE;
                }
            } while (false);

            ownedBuffer.release();
            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, PixelBufferPtr(buffer), ownedBuffer, mipLevel, arraySlice, info);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::blitRegion(ID3D11ShaderResourceView *pD3DSRV, ID3D11RenderTargetView *pD3DRTView, ID3D11DepthStencilView *pD3DDSView,
        uint32_t srcWidth, uint32_t srcHeight, const Vector3 &srcOffset, const Vector3 &srcSize,
        const Vector3 &dstOffset, const Vector3 &dstSize,
        BlitSourceKind sourceKind, uint32_t faceOrSlice, uint32_t cubeIndex, uint32_t srcMipLevel)
    {
        if (pD3DSRV == nullptr || pD3DRTView == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "blitRegion : source SRV or destination RTV is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        if (srcWidth == 0 || srcHeight == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "blitRegion : invalid source size [%u x %u] !", srcWidth, srcHeight);
            return T3D_ERR_INVALID_PARAM;
        }

        ID3D11PixelShader *targetPS = mBlitPS;
        switch (sourceKind)
        {
        case BlitSourceKind::kTexture2D:
            targetPS = mBlitPS;
            break;
        case BlitSourceKind::kTexture2DArray:
            targetPS = mBlit2DArrayPS;
            break;
        case BlitSourceKind::kTextureCube:
            targetPS = mBlitCubePS;
            break;
        case BlitSourceKind::kTextureCubeArray:
            targetPS = mBlitCubeArrayPS;
            break;
        }

        if (targetPS == nullptr || mBlitSubresourceCB == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "blitRegion : required blit shader for sourceKind [%u] is unavailable !",
                static_cast<uint32_t>(sourceKind));
            return T3D_ERR_D3D11_UNSUPPORTED_OPERATION;
        }

        // 把源矩形归一化成 UV，写进动态顶点缓冲，四边形位置固定占满整个 viewport，
        // 目标矩形由下面的 viewport 决定
        const Real u0 = srcOffset.x() / static_cast<Real>(srcWidth);
        const Real v0 = srcOffset.y() / static_cast<Real>(srcHeight);
        const Real u1 = (srcOffset.x() + srcSize.x()) / static_cast<Real>(srcWidth);
        const Real v1 = (srcOffset.y() + srcSize.y()) / static_cast<Real>(srcHeight);

        BlitVertex vertices[4] =
        {
            { Vector3(-1.0f, 1.0f, 0.5f), Vector2(u0, v0) },
            { Vector3(1.0f, 1.0f, 0.5f), Vector2(u1, v0) },
            { Vector3(-1.0f, -1.0f, 0.5f), Vector2(u0, v1) },
            { Vector3(1.0f, -1.0f, 0.5f), Vector2(u1, v1) }
        };

        D3D11_MAPPED_SUBRESOURCE mappedVB;
        memset(&mappedVB, 0, sizeof(mappedVB));
        HRESULT hrMap = mD3DDeviceContext->Map(mBlitVB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedVB);
        if (FAILED(hrMap))
        {
            if (handleDeviceError(hrMap, "ID3D11DeviceContext::Map(BlitVB)"))
            {
                return T3D_ERR_RENDER_DEVICE_LOST;
            }
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "blitRegion : failed to map blit vertex buffer ! DX ERROR [0x%08lX]",
                static_cast<unsigned long>(hrMap));
            return T3D_ERR_D3D11_MAP_RESOURCE;
        }
        memcpy(mappedVB.pData, vertices, sizeof(vertices));
        mD3DDeviceContext->Unmap(mBlitVB, 0);

        struct BlitSubresourceCBData
        {
            uint32_t faceOrSlice;
            uint32_t cubeIndex;
            float    srcMip;
            float    pad;
        };
        BlitSubresourceCBData cbData { faceOrSlice, cubeIndex, static_cast<float>(srcMipLevel), 0.0f };
        D3D11_MAPPED_SUBRESOURCE mappedCB;
        memset(&mappedCB, 0, sizeof(mappedCB));
        HRESULT hrCB = mD3DDeviceContext->Map(mBlitSubresourceCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedCB);
        if (FAILED(hrCB))
        {
            if (handleDeviceError(hrCB, "ID3D11DeviceContext::Map(BlitSubresourceCB)"))
            {
                return T3D_ERR_RENDER_DEVICE_LOST;
            }
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "blitRegion : failed to map blit constant buffer ! DX ERROR [0x%08lX]",
                static_cast<unsigned long>(hrCB));
            return T3D_ERR_D3D11_MAP_RESOURCE;
        }
        memcpy(mappedCB.pData, &cbData, sizeof(cbData));
        mD3DDeviceContext->Unmap(mBlitSubresourceCB, 0);

        // 临时全屏 blit 的状态隔离约定：
        // 1) 谓词：外层 blit 已通过 ScopedD3D11BlitPredicationGuard 挂起谓词，此处再做防御性守卫，
        //    确保 blit 不受遮挡剔除条件渲染影响并在退出后原样恢复（与 mCurrentPredicate 一致）；
        // 2) OM（MRT + DSV + PS UAV）：保存全部 8 个 RTV 与 DSV；blit 期间直接 OMSetRenderTargets(1, ...)
        //    清空设备侧 PS UAV 但不改动 mBoundPSUAVs / mBoundPSUAVCount；退出时先摘除 PS t0，
        //    再经 bindOutputMerger 还原全部 RTV、DSV、mBoundRTVCount 与 PS UAV（保留 UAV 计数）；
        // 3) 全阶段冲突 SRV：扫描 VS/PS/GS/HS/DS/CS 全部槽位，始终保存并暂清 PS t0，对其余任意阶段
        //    指向目标资源的冲突 SRV 一并保存并暂清；退出时在恢复 OM 之后逐个还原，杜绝 SRV/RTV hazard；
        // 4) 冲突 CS UAV：扫描 CS UAV 槽位，凡指向目标或源资源的槽位先暂清（保留计数），退出时在摘除
        //    PS t0 且恢复 OM 之后还原（保留计数），与 mBoundCSUAVs 保持一致；
        // 5) 着色器阶段与 CB 范围：隔离 GS/HS/DS（含 ClassInstances），PS b0 通过 *ConstantBuffers1 保留偏移与长度；
        // 6) 多视口与固定管线状态：按全量数组保存/恢复 Viewports 及 Blend/DS/RS/IA/Sampler 状态。
        ScopedD3D11BlitPredicationGuard predGuard(mD3DDeviceContext);

        // current render targets (all MRT slots) & depth-stencil
        ID3D11RenderTargetView *pCurRTVs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
        ID3D11DepthStencilView *pCurDSV = nullptr;
        mD3DDeviceContext->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, pCurRTVs, &pCurDSV);

        // current viewports
        UINT numOfViewports = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
        D3D11_VIEWPORT originalVPs[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE] = {};
        mD3DDeviceContext->RSGetViewports(&numOfViewports, originalVPs);

        // current blend state
        ID3D11BlendState *pCurBState = nullptr;
        float curBlendFactor[4] = {};
        UINT curSampleMask = 0xFFFFFFFFu;
        mD3DDeviceContext->OMGetBlendState(&pCurBState, curBlendFactor, &curSampleMask);

        // current depth & stencil state
        ID3D11DepthStencilState *pCurDSState = nullptr;
        UINT curStencilRef = 0;
        mD3DDeviceContext->OMGetDepthStencilState(&pCurDSState, &curStencilRef);

        // current rasterizer state
        ID3D11RasterizerState *pCurRState = nullptr;
        mD3DDeviceContext->RSGetState(&pCurRState);

        // current IA state
        ID3D11Buffer *pCurVB = nullptr;
        UINT curVBStride = 0;
        UINT curVBOffset = 0;
        mD3DDeviceContext->IAGetVertexBuffers(0, 1, &pCurVB, &curVBStride, &curVBOffset);

        ID3D11InputLayout *pCurLayout = nullptr;
        mD3DDeviceContext->IAGetInputLayout(&pCurLayout);

        D3D11_PRIMITIVE_TOPOLOGY curTopology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
        mD3DDeviceContext->IAGetPrimitiveTopology(&curTopology);

        // current PS sampler 0
        ID3D11SamplerState *pCurSampler = nullptr;
        mD3DDeviceContext->PSGetSamplers(0, 1, &pCurSampler);

        // current PS constant buffer 0 (preserve offset & count on D3D11.1+)
        ID3D11Buffer *pCurPSCB = nullptr;
        UINT curPSCBFirstConst = 0;
        UINT curPSCBNumConsts = 0;
        const bool useCB1 = (mD3DDeviceContext1 != nullptr && mCapabilities.supportsConstantBufferOffset);
        if (useCB1)
        {
            mD3DDeviceContext1->PSGetConstantBuffers1(0, 1, &pCurPSCB, &curPSCBFirstConst, &curPSCBNumConsts);
        }
        else
        {
            mD3DDeviceContext->PSGetConstantBuffers(0, 1, &pCurPSCB);
        }

        // current graphics shader stages (VS/PS/GS/HS/DS + class instances)
        ID3D11VertexShader   *pCurVS = nullptr;
        ID3D11PixelShader    *pCurPS = nullptr;
        ID3D11GeometryShader *pCurGS = nullptr;
        ID3D11HullShader     *pCurHS = nullptr;
        ID3D11DomainShader   *pCurDS = nullptr;
        ID3D11ClassInstance  *vsInstances[D3D11_SHADER_MAX_INTERFACES] = {};
        ID3D11ClassInstance  *psInstances[D3D11_SHADER_MAX_INTERFACES] = {};
        ID3D11ClassInstance  *gsInstances[D3D11_SHADER_MAX_INTERFACES] = {};
        ID3D11ClassInstance  *hsInstances[D3D11_SHADER_MAX_INTERFACES] = {};
        ID3D11ClassInstance  *dsInstances[D3D11_SHADER_MAX_INTERFACES] = {};
        UINT vsInstancesCount = ARRAYSIZE(vsInstances);
        UINT psInstancesCount = ARRAYSIZE(psInstances);
        UINT gsInstancesCount = ARRAYSIZE(gsInstances);
        UINT hsInstancesCount = ARRAYSIZE(hsInstances);
        UINT dsInstancesCount = ARRAYSIZE(dsInstances);
        mD3DDeviceContext->VSGetShader(&pCurVS, vsInstances, &vsInstancesCount);
        mD3DDeviceContext->PSGetShader(&pCurPS, psInstances, &psInstancesCount);
        mD3DDeviceContext->GSGetShader(&pCurGS, gsInstances, &gsInstancesCount);
        mD3DDeviceContext->HSGetShader(&pCurHS, hsInstances, &hsInstancesCount);
        mD3DDeviceContext->DSGetShader(&pCurDS, dsInstances, &dsInstancesCount);

        // 全阶段冲突 SRV 与冲突 CS UAV 暂清
        ID3D11Resource *pDstRes = nullptr;
        pD3DRTView->GetResource(&pDstRes);
        ID3D11Resource *pSrcRes = nullptr;
        pD3DSRV->GetResource(&pSrcRes);

        enum class BlitSRVStage : uint8_t { kVS = 0, kPS, kGS, kHS, kDS, kCS };
        struct SavedSRVSlot
        {
            BlitSRVStage stage;
            UINT slot;
            ID3D11ShaderResourceView *view;
        };
        TArray<SavedSRVSlot> savedSRVs;
        ID3D11ShaderResourceView *pCurPSSRV0 = nullptr;
        ID3D11ShaderResourceView *nullSRV = nullptr;

        auto unbindConflictingSRVs = [&](BlitSRVStage stage,
            void (STDMETHODCALLTYPE ID3D11DeviceContext::*getFn)(UINT, UINT, ID3D11ShaderResourceView **),
            void (STDMETHODCALLTYPE ID3D11DeviceContext::*setFn)(UINT, UINT, ID3D11ShaderResourceView * const *))
        {
            ID3D11ShaderResourceView *srvs[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT] = {};
            (mD3DDeviceContext->*getFn)(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, srvs);
            for (UINT s = 0; s < D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT; ++s)
            {
                if (srvs[s] == nullptr)
                {
                    continue;
                }
                if (stage == BlitSRVStage::kPS && s == 0)
                {
                    pCurPSSRV0 = srvs[s];
                    (mD3DDeviceContext->*setFn)(0, 1, &nullSRV);
                    continue;
                }
                ID3D11Resource *srvRes = nullptr;
                srvs[s]->GetResource(&srvRes);
                const bool conflicts = (srvRes != nullptr && srvRes == pDstRes);
                D3D_SAFE_RELEASE(srvRes);
                if (conflicts)
                {
                    savedSRVs.push_back({ stage, s, srvs[s] });
                    (mD3DDeviceContext->*setFn)(s, 1, &nullSRV);
                }
                else
                {
                    D3D_SAFE_RELEASE(srvs[s]);
                }
            }
        };

        unbindConflictingSRVs(BlitSRVStage::kVS, &ID3D11DeviceContext::VSGetShaderResources, &ID3D11DeviceContext::VSSetShaderResources);
        unbindConflictingSRVs(BlitSRVStage::kPS, &ID3D11DeviceContext::PSGetShaderResources, &ID3D11DeviceContext::PSSetShaderResources);
        unbindConflictingSRVs(BlitSRVStage::kGS, &ID3D11DeviceContext::GSGetShaderResources, &ID3D11DeviceContext::GSSetShaderResources);
        unbindConflictingSRVs(BlitSRVStage::kHS, &ID3D11DeviceContext::HSGetShaderResources, &ID3D11DeviceContext::HSSetShaderResources);
        unbindConflictingSRVs(BlitSRVStage::kDS, &ID3D11DeviceContext::DSGetShaderResources, &ID3D11DeviceContext::DSSetShaderResources);
        unbindConflictingSRVs(BlitSRVStage::kCS, &ID3D11DeviceContext::CSGetShaderResources, &ID3D11DeviceContext::CSSetShaderResources);

        struct SavedCSUAVSlot
        {
            UINT slot;
            ID3D11UnorderedAccessView *view;
        };
        TArray<SavedCSUAVSlot> savedCSUAVs;
        const UINT keepUAVCount = static_cast<UINT>(kKeepUAVCounter);
        if (mCapabilities.supportsUnorderedAccess && mCapabilities.maxUnorderedAccessSlots > 0)
        {
            const UINT uavSlotCount = std::min<UINT>(mCapabilities.maxUnorderedAccessSlots, D3D11_1_UAV_SLOT_COUNT);
            ID3D11UnorderedAccessView *uavs[D3D11_1_UAV_SLOT_COUNT] = {};
            mD3DDeviceContext->CSGetUnorderedAccessViews(0, uavSlotCount, uavs);
            ID3D11UnorderedAccessView *nullUAV = nullptr;
            for (UINT s = 0; s < uavSlotCount; ++s)
            {
                if (uavs[s] == nullptr)
                {
                    continue;
                }
                ID3D11Resource *uavRes = nullptr;
                uavs[s]->GetResource(&uavRes);
                const bool conflicts = (uavRes != nullptr && (uavRes == pDstRes || uavRes == pSrcRes));
                D3D_SAFE_RELEASE(uavRes);
                if (conflicts)
                {
                    savedCSUAVs.push_back({ s, uavs[s] });
                    mD3DDeviceContext->CSSetUnorderedAccessViews(s, 1, &nullUAV, &keepUAVCount);
                }
                else
                {
                    D3D_SAFE_RELEASE(uavs[s]);
                }
            }
        }
        D3D_SAFE_RELEASE(pDstRes);
        D3D_SAFE_RELEASE(pSrcRes);

        // 直接绑定临时目标 RTV（同时在设备侧清空所有 PS UAV，不动 mBoundPSUAVs / mBoundPSUAVCount）
        mD3DDeviceContext->OMSetRenderTargets(1, &pD3DRTView, pD3DDSView);

        // blend state
        mD3DDeviceContext->OMSetBlendState(mBlitBState, nullptr, 0xFFFFFFFFu);

        // depth stencil state
        mD3DDeviceContext->OMSetDepthStencilState(mBlitDSState, 0);

        // rasterizer state
        mD3DDeviceContext->RSSetState(mBlitRState);

        // set viewport
        D3D11_VIEWPORT viewport = {};
        viewport.TopLeftX = dstOffset.x();
        viewport.TopLeftY = dstOffset.y();
        viewport.Width = dstSize.x();
        viewport.Height = dstSize.y();
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        mD3DDeviceContext->RSSetViewports(1, &viewport);

        // 设置顶点缓冲区
        UINT stride = sizeof(BlitVertex);
        UINT offset = 0;
        mD3DDeviceContext->IASetVertexBuffers(0, 1, &mBlitVB, &stride, &offset);

        // 设置图元类型
        mD3DDeviceContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

        // 设置输入布局
        mD3DDeviceContext->IASetInputLayout(mBlitLayout);

        // 设置源纹理与参数常量缓冲
        mD3DDeviceContext->PSSetShaderResources(0, 1, &pD3DSRV);
        mD3DDeviceContext->PSSetConstantBuffers(0, 1, &mBlitSubresourceCB);
        mD3DDeviceContext->PSSetSamplers(0, 1, &mBlitSamplerState);

        // 设置顶点和像素着色器，并隔离 GS / HS / DS
        mD3DDeviceContext->VSSetShader(mBlitVS, nullptr, 0);
        mD3DDeviceContext->PSSetShader(targetPS, nullptr, 0);
        if (pCurGS != nullptr)
        {
            mD3DDeviceContext->GSSetShader(nullptr, nullptr, 0);
        }
        if (pCurHS != nullptr)
        {
            mD3DDeviceContext->HSSetShader(nullptr, nullptr, 0);
        }
        if (pCurDS != nullptr)
        {
            mD3DDeviceContext->DSSetShader(nullptr, nullptr, 0);
        }

        // 绘制全屏四边形
        mD3DDeviceContext->Draw(4, 0);

        // 还原进入前的管线：先摘除 blit 的 PS SRV t0，再恢复全部 RTV/DSV/PS UAV，
        // 最后恢复原 SRV 与冲突 CS UAV，严格避免 SRV/RTV/UAV hazard。
        mD3DDeviceContext->PSSetShaderResources(0, 1, &nullSRV);
        bindOutputMerger(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, pCurRTVs, pCurDSV);
        mD3DDeviceContext->PSSetShaderResources(0, 1, &pCurPSSRV0);
        for (auto &entry : savedSRVs)
        {
            switch (entry.stage)
            {
            case BlitSRVStage::kVS:
                mD3DDeviceContext->VSSetShaderResources(entry.slot, 1, &entry.view);
                break;
            case BlitSRVStage::kPS:
                mD3DDeviceContext->PSSetShaderResources(entry.slot, 1, &entry.view);
                break;
            case BlitSRVStage::kGS:
                mD3DDeviceContext->GSSetShaderResources(entry.slot, 1, &entry.view);
                break;
            case BlitSRVStage::kHS:
                mD3DDeviceContext->HSSetShaderResources(entry.slot, 1, &entry.view);
                break;
            case BlitSRVStage::kDS:
                mD3DDeviceContext->DSSetShaderResources(entry.slot, 1, &entry.view);
                break;
            case BlitSRVStage::kCS:
                mD3DDeviceContext->CSSetShaderResources(entry.slot, 1, &entry.view);
                break;
            }
            D3D_SAFE_RELEASE(entry.view);
        }
        for (auto &entry : savedCSUAVs)
        {
            mD3DDeviceContext->CSSetUnorderedAccessViews(entry.slot, 1, &entry.view, &keepUAVCount);
            D3D_SAFE_RELEASE(entry.view);
        }

        if (useCB1 && pCurPSCB != nullptr && curPSCBNumConsts > 0)
        {
            mD3DDeviceContext1->PSSetConstantBuffers1(0, 1, &pCurPSCB, &curPSCBFirstConst, &curPSCBNumConsts);
        }
        else
        {
            mD3DDeviceContext->PSSetConstantBuffers(0, 1, &pCurPSCB);
        }
        mD3DDeviceContext->PSSetSamplers(0, 1, &pCurSampler);
        mD3DDeviceContext->VSSetShader(pCurVS, vsInstances, vsInstancesCount);
        mD3DDeviceContext->PSSetShader(pCurPS, psInstances, psInstancesCount);
        if (pCurGS != nullptr)
        {
            mD3DDeviceContext->GSSetShader(pCurGS, gsInstances, gsInstancesCount);
        }
        if (pCurHS != nullptr)
        {
            mD3DDeviceContext->HSSetShader(pCurHS, hsInstances, hsInstancesCount);
        }
        if (pCurDS != nullptr)
        {
            mD3DDeviceContext->DSSetShader(pCurDS, dsInstances, dsInstancesCount);
        }
        mD3DDeviceContext->IASetVertexBuffers(0, 1, &pCurVB, &curVBStride, &curVBOffset);
        mD3DDeviceContext->IASetInputLayout(pCurLayout);
        mD3DDeviceContext->IASetPrimitiveTopology(curTopology);
        mD3DDeviceContext->RSSetViewports(numOfViewports, numOfViewports > 0 ? originalVPs : nullptr);
        mD3DDeviceContext->OMSetBlendState(pCurBState, curBlendFactor, curSampleMask);
        mD3DDeviceContext->OMSetDepthStencilState(pCurDSState, curStencilRef);
        mD3DDeviceContext->RSSetState(pCurRState);

        D3D_SAFE_RELEASE(pCurDSV);
        D3D_SAFE_RELEASE_ARRAY(pCurRTVs);
        D3D_SAFE_RELEASE(pCurBState);
        D3D_SAFE_RELEASE(pCurDSState);
        D3D_SAFE_RELEASE(pCurRState);
        D3D_SAFE_RELEASE(pCurVB);
        D3D_SAFE_RELEASE(pCurLayout);
        D3D_SAFE_RELEASE(pCurSampler);
        D3D_SAFE_RELEASE(pCurPSCB);
        D3D_SAFE_RELEASE(pCurPSSRV0);
        D3D_SAFE_RELEASE(pCurVS);
        D3D_SAFE_RELEASE_ARRAY(vsInstances);
        D3D_SAFE_RELEASE(pCurPS);
        D3D_SAFE_RELEASE_ARRAY(psInstances);
        D3D_SAFE_RELEASE(pCurGS);
        D3D_SAFE_RELEASE_ARRAY(gsInstances);
        D3D_SAFE_RELEASE(pCurHS);
        D3D_SAFE_RELEASE_ARRAY(hsInstances);
        D3D_SAFE_RELEASE(pCurDS);
        D3D_SAFE_RELEASE_ARRAY(dsInstances);

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void D3D11Context::describeD3DResource(ID3D11Resource *resource, BlitEndpoint &out)
    {
        if (resource == nullptr)
        {
            return;
        }

        D3D11_RESOURCE_DIMENSION dimension = D3D11_RESOURCE_DIMENSION_UNKNOWN;
        resource->GetType(&dimension);

        switch (dimension)
        {
        case D3D11_RESOURCE_DIMENSION_TEXTURE1D:
            {
                D3D11_TEXTURE1D_DESC desc;
                static_cast<ID3D11Texture1D *>(resource)->GetDesc(&desc);
                out.Width = desc.Width;
                out.Height = 1;
                out.Depth = 1;
                out.MipLevels = std::max<uint32_t>(1u, desc.MipLevels);
                out.ArraySize = std::max<uint32_t>(1u, desc.ArraySize);
                out.IsCubemap = false;
                out.Format = desc.Format;
                out.SampleCount = 1;
            }
            break;
        case D3D11_RESOURCE_DIMENSION_TEXTURE2D:
            {
                D3D11_TEXTURE2D_DESC desc;
                static_cast<ID3D11Texture2D *>(resource)->GetDesc(&desc);
                out.Width = desc.Width;
                out.Height = desc.Height;
                out.Depth = 1;
                out.MipLevels = std::max<uint32_t>(1u, desc.MipLevels);
                out.ArraySize = std::max<uint32_t>(1u, desc.ArraySize);
                out.IsCubemap = (desc.MiscFlags & D3D11_RESOURCE_MISC_TEXTURECUBE) != 0;
                out.Format = desc.Format;
                out.SampleCount = desc.SampleDesc.Count;
            }
            break;
        case D3D11_RESOURCE_DIMENSION_TEXTURE3D:
            {
                D3D11_TEXTURE3D_DESC desc;
                static_cast<ID3D11Texture3D *>(resource)->GetDesc(&desc);
                out.Width = desc.Width;
                out.Height = desc.Height;
                out.Depth = desc.Depth;
                out.MipLevels = std::max<uint32_t>(1u, desc.MipLevels);
                out.ArraySize = 1;
                out.IsCubemap = false;
                out.Format = desc.Format;
                out.SampleCount = 1;
            }
            break;
        default:
            break;
        }
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::resolveBlitEndpoint(Texture *tex, bool asSource, BlitEndpoint &out)
    {
        if (tex == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "resolveBlitEndpoint : texture is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        PixelBuffer *pixelBuffer = tex->getPixelBuffer();
        if (pixelBuffer == nullptr || pixelBuffer->getRHIResource() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "resolveBlitEndpoint : texture [%s] has no RHI resource !", tex->getName().c_str());
            return T3D_ERR_INVALID_POINTER;
        }

        if (!asSource && pixelBuffer->getUsage() == Usage::kImmutable)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "resolveBlitEndpoint : texture [%s] is immutable, cannot be a blit destination !", tex->getName().c_str());
            return T3D_ERR_D3D11_INVALID_USAGE;
        }

        RHIResourcePtr rhiResource = pixelBuffer->getRHIResource();

        switch (tex->getTextureType())
        {
        case TEXTURE_TYPE::TT_1D:
            {
                D3D11PixelBuffer1D *d3dBuffer = static_cast<D3D11PixelBuffer1D *>(rhiResource.get());
                out.Resource = d3dBuffer->D3DTexture;
                out.SRView = d3dBuffer->D3DSRView;
            }
            break;
        case TEXTURE_TYPE::TT_2D:
        case TEXTURE_TYPE::TT_2D_ARRAY:
            {
                // 2D 与 2D 数组共用 D3D11PixelBuffer2D，只是 SRV 维度不同
                D3D11PixelBuffer2D *d3dBuffer = static_cast<D3D11PixelBuffer2D *>(rhiResource.get());
                out.Resource = d3dBuffer->D3DTexture;
                out.SRView = d3dBuffer->D3DSRView;
                out.RTView = d3dBuffer->D3DRTView;
                out.DSView = d3dBuffer->D3DDSView;
                out.IsDepth = (d3dBuffer->D3DDSView != nullptr);
            }
            break;
        case TEXTURE_TYPE::TT_3D:
            {
                D3D11PixelBuffer3D *d3dBuffer = static_cast<D3D11PixelBuffer3D *>(rhiResource.get());
                out.Resource = d3dBuffer->D3DTexture;
                out.SRView = d3dBuffer->D3DSRView;
            }
            break;
        case TEXTURE_TYPE::TT_CUBE:
        case TEXTURE_TYPE::TT_CUBE_ARRAY:
            {
                // 普通 Cubemap / CubemapArray 具备 SRView，可作为整张或单面带缩放 blit 的源；
                // 但创建时无 D3D11_BIND_RENDER_TARGET，不能作为缩放 blit 的目标（同尺寸同格式仍支持直接拷贝）
                D3D11PixelBufferCubemap *d3dBuffer = static_cast<D3D11PixelBufferCubemap *>(rhiResource.get());
                out.Resource = d3dBuffer->D3DTexture;
                out.SRView = d3dBuffer->D3DSRView;
            }
            break;
        case TEXTURE_TYPE::TT_RENDER_TEXTURE:
            {
                D3D11PixelBuffer2D *d3dBuffer = static_cast<D3D11PixelBuffer2D *>(rhiResource.get());
                out.SRView = d3dBuffer->D3DSRView;
                out.RTView = d3dBuffer->D3DRTView;
                out.DSView = d3dBuffer->D3DDSView;
                out.RenderTexBuf = d3dBuffer;
                out.IsDepth = (d3dBuffer->D3DDSView != nullptr && d3dBuffer->D3DRTView == nullptr);

                if (asSource && d3dBuffer->D3DResolveTex != nullptr)
                {
                    // MSAA 渲染纹理作为源时按需解析到非 MSAA 副本（已同步时跳过重复 Resolve），后续路径按普通纹理处理
                    ensureResolveUpToDate(d3dBuffer);
                    out.Resource = d3dBuffer->D3DResolveTex;
                }
                else
                {
                    out.Resource = d3dBuffer->D3DTexture;
                }
            }
            break;
        default:
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "resolveBlitEndpoint : unsupported texture type [%d] !", tex->getTextureType());
            return T3D_ERR_D3D11_UNSUPPORTED_OPERATION;
        }

        if (out.Resource == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "resolveBlitEndpoint : texture [%s] has no underlying D3D11 texture !", tex->getName().c_str());
            return T3D_ERR_INVALID_POINTER;
        }

        describeD3DResource(out.Resource, out);

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::resolveBlitEndpoint(RenderTarget *rt, bool asSource, BlitEndpoint &out)
    {
        if (rt == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "resolveBlitEndpoint : render target is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        if (rt->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            D3D11RenderWindow *pD3DRenderWindow = static_cast<D3D11RenderWindow *>(rt->getRenderWindow()->getRHIRenderWindow());
            if (pD3DRenderWindow == nullptr || pD3DRenderWindow->D3DBackBuffer == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "resolveBlitEndpoint : render window has no back buffer !");
                return T3D_ERR_INVALID_POINTER;
            }

            out.RTView = pD3DRenderWindow->D3DRTView;
            out.DSView = pD3DRenderWindow->D3DDSView;
            if (pD3DRenderWindow->D3DMSAAColorBuffer == nullptr)
            {
                out.Resource = pD3DRenderWindow->D3DBackBuffer;
                out.SRView = pD3DRenderWindow->D3DBackBufferSRView;
            }
            else if (asSource)
            {
                // 与 MSAA 渲染纹理一样先解析，后缓冲正好是现成的单采样副本，Present 前还会再解析一次
                D3D11_TEXTURE2D_DESC desc;
                pD3DRenderWindow->D3DBackBuffer->GetDesc(&desc);
                mD3DDeviceContext->ResolveSubresource(pD3DRenderWindow->D3DBackBuffer, 0, pD3DRenderWindow->D3DMSAAColorBuffer, 0, desc.Format);
                out.Resource = pD3DRenderWindow->D3DBackBuffer;
                out.SRView = pD3DRenderWindow->D3DBackBufferSRView;
            }
            else
            {
                // 写进后缓冲的内容会被 Present 前的解析覆盖，目标必须是实际绘制的 MSAA 缓冲
                out.Resource = pD3DRenderWindow->D3DMSAAColorBuffer;
                out.SRView = nullptr;
            }

            describeD3DResource(out.Resource, out);

            return T3D_OK;
        }

        // 子资源选择已在主线程 blit 入口经 checkBlitSubresources 固化，此处不再重读 rt 上可变子资源
        if (rt->getNumOfRenderTextures() > 0 && rt->getRenderTexture() != nullptr)
        {
            TResult ret = resolveBlitEndpoint(rt->getRenderTexture().get(), asSource, out);
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            RenderTexturePtr depthStencil = rt->getDepthStencil();
            if (depthStencil != nullptr && depthStencil->getPixelBuffer() != nullptr && depthStencil->getPixelBuffer()->getRHIResource() != nullptr)
            {
                out.DSView = static_cast<D3D11PixelBuffer2D *>(depthStencil->getPixelBuffer()->getRHIResource().get())->D3DDSView;
            }

            return T3D_OK;
        }

        if (rt->getDepthStencil() != nullptr)
        {
            return resolveBlitEndpoint(rt->getDepthStencil().get(), asSource, out);
        }

        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "resolveBlitEndpoint : texture render target has no color or depth attachment !");
        return T3D_ERR_INVALID_POINTER;
    }

    //--------------------------------------------------------------------------

    bool D3D11Context::isDirectCopyCompatible(const BlitEndpoint &src, const BlitEndpoint &dst, bool regionCopy) const
    {
        if (src.Format != dst.Format)
        {
            return false;
        }

        if (regionCopy)
        {
            // CopySubresourceRegion 不允许 MSAA 资源参与
            return src.SampleCount == 1 && dst.SampleCount == 1;
        }

        return src.Width == dst.Width && src.Height == dst.Height && src.Depth == dst.Depth
            && src.MipLevels == dst.MipLevels && src.ArraySize == dst.ArraySize
            && src.SampleCount == dst.SampleCount;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::doBlit(const BlitEndpoint &src, const BlitEndpoint &dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 &dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src.Resource == nullptr || dst.Resource == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "doBlit : source or destination resource is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        if (src.IsDepth != dst.IsDepth)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "doBlit : cannot blit between color and depth/stencil resources !");
            return T3D_ERR_D3D11_INCOMPATIBLE_COPY;
        }

        TextureSubresource resolvedSrc;
        if (!srcSubresource.resolve(src.MipLevels, src.ArraySize, resolvedSrc))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "doBlit : source subresource [mip %u x %u, slice %u x %u] out of range [mips=%u, slices=%u] !",
                srcSubresource.mipLevel, srcSubresource.mipCount, srcSubresource.firstSlice, srcSubresource.sliceCount,
                src.MipLevels, src.ArraySize);
            return T3D_ERR_OUT_OF_BOUND;
        }

        TextureSubresource resolvedDst;
        if (!dstSubresource.resolve(dst.MipLevels, dst.ArraySize, resolvedDst))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "doBlit : destination subresource [mip %u x %u, slice %u x %u] out of range [mips=%u, slices=%u] !",
                dstSubresource.mipLevel, dstSubresource.mipCount, dstSubresource.firstSlice, dstSubresource.sliceCount,
                dst.MipLevels, dst.ArraySize);
            return T3D_ERR_OUT_OF_BOUND;
        }

        const bool isFullCopy = (size == Vector3::ZERO);

        // 检查层数兼容性：要么一一对应（如 6 面 Cube -> 6 面 Cube、1 面 -> 1 面），要么单层到单层
        if (resolvedSrc.sliceCount != resolvedDst.sliceCount)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER,
                "doBlit : slice count mismatch (src slices=%u, dst slices=%u); select a single slice explicitly when blitting across dimensions !",
                resolvedSrc.sliceCount, resolvedDst.sliceCount);
            return T3D_ERR_D3D11_INCOMPATIBLE_COPY;
        }

        const uint32_t sliceCount = resolvedSrc.sliceCount;
        const uint32_t srcMipW = TextureSubresource::getMipSize(src.Width, resolvedSrc.mipLevel);
        const uint32_t srcMipH = TextureSubresource::getMipSize(src.Height, resolvedSrc.mipLevel);
        const uint32_t srcMipD = TextureSubresource::getMipSize(src.Depth, resolvedSrc.mipLevel);
        const uint32_t dstMipW = TextureSubresource::getMipSize(dst.Width, resolvedDst.mipLevel);
        const uint32_t dstMipH = TextureSubresource::getMipSize(dst.Height, resolvedDst.mipLevel);
        const uint32_t dstMipD = TextureSubresource::getMipSize(dst.Depth, resolvedDst.mipLevel);

        if (srcOffset.x() < 0.0f || srcOffset.y() < 0.0f || srcOffset.z() < 0.0f
            || dstOffset.x() < 0.0f || dstOffset.y() < 0.0f || dstOffset.z() < 0.0f
            || size.x() < 0.0f || size.y() < 0.0f || size.z() < 0.0f)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "doBlit : negative offset or size is not allowed !");
            return T3D_ERR_INVALID_PARAM;
        }

        const Real srcRectW = isFullCopy
            ? std::max<Real>(0.0f, static_cast<Real>(srcMipW) - srcOffset.x())
            : size.x();
        const Real srcRectH = isFullCopy
            ? std::max<Real>(0.0f, static_cast<Real>(srcMipH) - srcOffset.y())
            : size.y();
        const Real dstRectW = isFullCopy
            ? std::max<Real>(0.0f, static_cast<Real>(dstMipW) - dstOffset.x())
            : size.x();
        const Real dstRectH = isFullCopy
            ? std::max<Real>(0.0f, static_cast<Real>(dstMipH) - dstOffset.y())
            : size.y();

        if (srcRectW <= 0.0f || srcRectH <= 0.0f || dstRectW <= 0.0f || dstRectH <= 0.0f)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "doBlit : effective copy size is zero !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (srcOffset.x() + srcRectW > static_cast<Real>(srcMipW)
            || srcOffset.y() + srcRectH > static_cast<Real>(srcMipH)
            || dstOffset.x() + dstRectW > static_cast<Real>(dstMipW)
            || dstOffset.y() + dstRectH > static_cast<Real>(dstMipH))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "doBlit : copy rectangle exceeds mip bounds !");
            return T3D_ERR_OUT_OF_BOUND;
        }

        const bool sameResource = (src.Resource == dst.Resource);
        const bool sameSubresourceRange = sameResource
            && resolvedSrc.mipLevel == resolvedDst.mipLevel
            && (resolvedSrc.firstSlice < resolvedDst.firstSlice + sliceCount)
            && (resolvedDst.firstSlice < resolvedSrc.firstSlice + sliceCount);
        if (sameSubresourceRange)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "doBlit : source and destination overlap on the same subresource !");
            return T3D_ERR_D3D11_INCOMPATIBLE_COPY;
        }

        const bool isScaled = (srcRectW != dstRectW || srcRectH != dstRectH);

        // 1) 整资源快速拷贝（要求默认子资源、全尺寸、无偏移、格式/尺寸/mip/层数完全一致）
        if (isFullCopy && srcSubresource.isDefault() && dstSubresource.isDefault()
            && srcOffset == Vector3::ZERO && dstOffset == Vector3::ZERO
            && !sameResource && isDirectCopyCompatible(src, dst, false))
        {
            mD3DDeviceContext->CopyResource(dst.Resource, src.Resource);
            markResolveDirty(dst.RenderTexBuf);
            return T3D_OK;
        }

        // 2) 同格式、非 MSAA、非缩放：逐 mip / 逐层 CopySubresourceRegion
        //    深度与完整子资源必须传空源盒和零目标偏移；压缩局部盒按块对齐
        if (!isScaled && isDirectCopyCompatible(src, dst, true))
        {
            for (uint32_t m = 0; m < resolvedSrc.mipCount; ++m)
            {
                const uint32_t srcMip = resolvedSrc.mipLevel + m;
                const uint32_t dstMip = resolvedDst.mipLevel + m;
                const uint32_t mipSrcW = TextureSubresource::getMipSize(src.Width, srcMip);
                const uint32_t mipSrcH = TextureSubresource::getMipSize(src.Height, srcMip);
                const uint32_t mipSrcD = TextureSubresource::getMipSize(src.Depth, srcMip);
                const uint32_t mipDstW = TextureSubresource::getMipSize(dst.Width, dstMip);
                const uint32_t mipDstH = TextureSubresource::getMipSize(dst.Height, dstMip);
                const uint32_t mipDstD = TextureSubresource::getMipSize(dst.Depth, dstMip);

                const bool fullMipCopy = isFullCopy
                    && srcOffset.x() == 0.0f && srcOffset.y() == 0.0f && srcOffset.z() == 0.0f
                    && dstOffset.x() == 0.0f && dstOffset.y() == 0.0f && dstOffset.z() == 0.0f
                    && mipSrcW == mipDstW && mipSrcH == mipDstH && mipSrcD == mipDstD;

                const UINT front = fullMipCopy ? 0u : static_cast<UINT>(srcOffset.z());
                const UINT depthCount = fullMipCopy
                    ? std::max<UINT>(1u, mipSrcD)
                    : (isFullCopy
                        ? std::max<UINT>(1u, mipSrcD - std::min<UINT>(front, mipSrcD))
                        : std::max<UINT>(1u, static_cast<UINT>(size.z())));
                const UINT dstZ = fullMipCopy ? 0u : static_cast<UINT>(dstOffset.z());
                if (front + depthCount > mipSrcD || dstZ + depthCount > mipDstD)
                {
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "doBlit : 3D depth box out of bounds !");
                    return T3D_ERR_OUT_OF_BOUND;
                }

                D3D11_BOX box {};
                const D3D11_BOX *pBox = nullptr;
                if (!fullMipCopy)
                {
                    UINT left = static_cast<UINT>(srcOffset.x());
                    UINT top = static_cast<UINT>(srcOffset.y());
                    UINT right = isFullCopy ? mipSrcW : static_cast<UINT>(srcOffset.x() + srcRectW);
                    UINT bottom = isFullCopy ? mipSrcH : static_cast<UINT>(srcOffset.y() + srcRectH);
                    if (D3D11Mapping::getBytesPerBlock(src.Format) != 0)
                    {
                        const UINT blockSize = 4u;
                        right = ((right + blockSize - 1u) / blockSize) * blockSize;
                        bottom = ((bottom + blockSize - 1u) / blockSize) * blockSize;
                    }
                    box.left = left;
                    box.top = top;
                    box.front = front;
                    box.right = right;
                    box.bottom = bottom;
                    box.back = front + depthCount;
                    pBox = &box;
                }

                for (uint32_t i = 0; i < sliceCount; ++i)
                {
                    const UINT srcSubIdx = D3D11CalcSubresource(srcMip, resolvedSrc.firstSlice + i, src.MipLevels);
                    const UINT dstSubIdx = D3D11CalcSubresource(dstMip, resolvedDst.firstSlice + i, dst.MipLevels);
                    mD3DDeviceContext->CopySubresourceRegion(
                        dst.Resource, dstSubIdx,
                        fullMipCopy ? 0u : static_cast<UINT>(dstOffset.x()),
                        fullMipCopy ? 0u : static_cast<UINT>(dstOffset.y()),
                        dstZ,
                        src.Resource, srcSubIdx, pBox);
                }
            }
            markResolveDirty(dst.RenderTexBuf);
            return T3D_OK;
        }

        // 3) 同尺寸 MSAA Resolve（单层单 mip）
        if (isFullCopy && !isScaled && !sameResource
            && src.SampleCount > 1 && dst.SampleCount == 1
            && sliceCount == 1 && srcOffset == Vector3::ZERO && dstOffset == Vector3::ZERO)
        {
            const UINT srcSubIdx = D3D11CalcSubresource(resolvedSrc.mipLevel, resolvedSrc.firstSlice, src.MipLevels);
            const UINT dstSubIdx = D3D11CalcSubresource(resolvedDst.mipLevel, resolvedDst.firstSlice, dst.MipLevels);
            mD3DDeviceContext->ResolveSubresource(dst.Resource, dstSubIdx, src.Resource, srcSubIdx, dst.Format);
            markResolveDirty(dst.RenderTexBuf);
            return T3D_OK;
        }

        // 4) 跨格式或带缩放的全屏四边形绘制路径（支持 2D / 2DArray / Cubemap / CubemapArray）
        if (sameResource)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER,
                "doBlit : scaled or cross-format blit cannot bind the same D3D11 texture as both SRV and RTV simultaneously !");
            return T3D_ERR_D3D11_INCOMPATIBLE_COPY;
        }

        if (!src.IsDepth && src.SRView != nullptr && (dst.RTView != nullptr || dst.RenderTexBuf != nullptr))
        {
            BlitSourceKind srcKind = BlitSourceKind::kTexture2D;
            if (src.IsCubemap)
            {
                srcKind = (src.ArraySize > PixelBufferCubemap::FACE_COUNT)
                    ? BlitSourceKind::kTextureCubeArray
                    : BlitSourceKind::kTextureCube;
            }
            else if (src.ArraySize > 1)
            {
                srcKind = BlitSourceKind::kTexture2DArray;
            }

            const Vector3 srcSizeVec(srcRectW, srcRectH, 1.0f);
            const Vector3 dstSizeVec(dstRectW, dstRectH, 1.0f);

            for (uint32_t i = 0; i < sliceCount; ++i)
            {
                const uint32_t srcSlice = resolvedSrc.firstSlice + i;
                const uint32_t dstSlice = resolvedDst.firstSlice + i;

                ID3D11RenderTargetView *targetRTV = nullptr;
                if (dst.RenderTexBuf != nullptr)
                {
                    targetRTV = getD3DRTView(dst.RenderTexBuf,
                        TextureSubresource::slice(dstSlice, resolvedDst.mipLevel), "blit");
                }
                else if (resolvedDst.mipLevel == 0 && dstSlice == 0)
                {
                    targetRTV = dst.RTView;
                }

                if (targetRTV == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER,
                        "doBlit : destination has no RTV for subresource [mip=%u, slice=%u] (scaled/cross-format blit requires RenderTexture or RenderWindow) !",
                        resolvedDst.mipLevel, dstSlice);
                    return T3D_ERR_D3D11_INCOMPATIBLE_COPY;
                }

                const uint32_t faceOrSlice = src.IsCubemap ? (srcSlice % PixelBufferCubemap::FACE_COUNT) : srcSlice;
                const uint32_t cubeIndex = src.IsCubemap ? (srcSlice / PixelBufferCubemap::FACE_COUNT) : 0u;

                TResult ret = blitRegion(src.SRView, targetRTV, nullptr,
                    srcMipW, srcMipH, srcOffset, srcSizeVec, dstOffset, dstSizeVec,
                    srcKind, faceOrSlice, cubeIndex, resolvedSrc.mipLevel);
                if (T3D_FAILED(ret))
                {
                    return ret;
                }
            }

            markResolveDirty(dst.RenderTexBuf);
            return T3D_OK;
        }

        T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER,
            "doBlit : incompatible endpoints. src[%ux%ux%u mips=%u slices=%u cube=%d fmt=%d samples=%u srv=%s] dst[%ux%ux%u mips=%u slices=%u cube=%d fmt=%d samples=%u rtv=%s]",
            src.Width, src.Height, src.Depth, src.MipLevels, src.ArraySize, src.IsCubemap ? 1 : 0, src.Format, src.SampleCount, src.SRView != nullptr ? "yes" : "no",
            dst.Width, dst.Height, dst.Depth, dst.MipLevels, dst.ArraySize, dst.IsCubemap ? 1 : 0, dst.Format, dst.SampleCount, dst.RTView != nullptr ? "yes" : "no");

        return T3D_ERR_D3D11_INCOMPATIBLE_COPY;
    }

    //--------------------------------------------------------------------------

    ID3D11Resource *D3D11Context::getD3DResource(RenderBuffer *buffer)
    {
        if (buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            return nullptr;
        }

        const RHIResourcePtr &rhiResource = buffer->getRHIResource();

        switch (rhiResource->getResourceType())
        {
        case RHIResource::ResourceType::kVertexBuffer:
            return smart_pointer_cast<D3D11VertexBuffer>(rhiResource)->D3DBuffer;
        case RHIResource::ResourceType::kIndexBuffer:
            return smart_pointer_cast<D3D11IndexBuffer>(rhiResource)->D3DBuffer;
        case RHIResource::ResourceType::kConstantBuffer:
            return smart_pointer_cast<D3D11ConstantBuffer>(rhiResource)->D3DBuffer;
        case RHIResource::ResourceType::kPixelBuffer1D:
            return smart_pointer_cast<D3D11PixelBuffer1D>(rhiResource)->D3DTexture;
        case RHIResource::ResourceType::kPixelBuffer2D:
            return smart_pointer_cast<D3D11PixelBuffer2D>(rhiResource)->D3DTexture;
        case RHIResource::ResourceType::kPixelBuffer3D:
            return smart_pointer_cast<D3D11PixelBuffer3D>(rhiResource)->D3DTexture;
        case RHIResource::ResourceType::kPixelBufferCubemap:
            return smart_pointer_cast<D3D11PixelBufferCubemap>(rhiResource)->D3DTexture;
        case RHIResource::ResourceType::kStructuredBuffer:
            return smart_pointer_cast<D3D11StructuredBuffer>(rhiResource)->D3DBuffer;
        default:
            return nullptr;
        }
    }

    //--------------------------------------------------------------------------

    ID3D11ShaderResourceView *D3D11Context::getD3DSRView(RenderBuffer *buffer)
    {
        if (buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            return nullptr;
        }

        const RHIResourcePtr &rhiResource = buffer->getRHIResource();

        switch (rhiResource->getResourceType())
        {
        case RHIResource::ResourceType::kPixelBuffer1D:
            return smart_pointer_cast<D3D11PixelBuffer1D>(rhiResource)->D3DSRView;
        case RHIResource::ResourceType::kPixelBuffer2D:
            return smart_pointer_cast<D3D11PixelBuffer2D>(rhiResource)->D3DSRView;
        case RHIResource::ResourceType::kPixelBuffer3D:
            return smart_pointer_cast<D3D11PixelBuffer3D>(rhiResource)->D3DSRView;
        case RHIResource::ResourceType::kPixelBufferCubemap:
            return smart_pointer_cast<D3D11PixelBufferCubemap>(rhiResource)->D3DSRView;
        case RHIResource::ResourceType::kStructuredBuffer:
            return smart_pointer_cast<D3D11StructuredBuffer>(rhiResource)->D3DSRView;
        case RHIResource::ResourceType::kVertexBuffer:
            return smart_pointer_cast<D3D11VertexBuffer>(rhiResource)->D3DSRView;
        case RHIResource::ResourceType::kIndexBuffer:
            return smart_pointer_cast<D3D11IndexBuffer>(rhiResource)->D3DSRView;
        default:
            return nullptr;
        }
    }

    //--------------------------------------------------------------------------

    ID3D11UnorderedAccessView *D3D11Context::getD3DUAView(RenderBuffer *buffer)
    {
        if (buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            return nullptr;
        }

        const RHIResourcePtr &rhiResource = buffer->getRHIResource();

        switch (rhiResource->getResourceType())
        {
        case RHIResource::ResourceType::kStructuredBuffer:
            return smart_pointer_cast<D3D11StructuredBuffer>(rhiResource)->D3DUAView;
        case RHIResource::ResourceType::kVertexBuffer:
            return smart_pointer_cast<D3D11VertexBuffer>(rhiResource)->D3DUAView;
        case RHIResource::ResourceType::kIndexBuffer:
            return smart_pointer_cast<D3D11IndexBuffer>(rhiResource)->D3DUAView;
        case RHIResource::ResourceType::kPixelBuffer1D:
            return smart_pointer_cast<D3D11PixelBuffer1D>(rhiResource)->D3DUAView;
        case RHIResource::ResourceType::kPixelBuffer2D:
            return smart_pointer_cast<D3D11PixelBuffer2D>(rhiResource)->D3DUAView;
        case RHIResource::ResourceType::kPixelBuffer3D:
            return smart_pointer_cast<D3D11PixelBuffer3D>(rhiResource)->D3DUAView;
        default:
            return nullptr;
        }
    }

    //--------------------------------------------------------------------------

    D3D11SubresourceViews *D3D11Context::getSubresourceViews(RenderBuffer *buffer)
    {
        if (buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            return nullptr;
        }

        RHIResource *rhiResource = buffer->getRHIResource().get();

        switch (rhiResource->getResourceType())
        {
        case RHIResource::ResourceType::kPixelBuffer1D:
            return &static_cast<D3D11PixelBuffer1D *>(rhiResource)->SubViews;
        case RHIResource::ResourceType::kPixelBuffer2D:
            return &static_cast<D3D11PixelBuffer2D *>(rhiResource)->SubViews;
        case RHIResource::ResourceType::kPixelBuffer3D:
            return &static_cast<D3D11PixelBuffer3D *>(rhiResource)->SubViews;
        case RHIResource::ResourceType::kPixelBufferCubemap:
            return &static_cast<D3D11PixelBufferCubemap *>(rhiResource)->SubViews;
        default:
            return nullptr;
        }
    }

    //--------------------------------------------------------------------------

    ID3D11ShaderResourceView *D3D11Context::getD3DSRView(RenderBuffer *buffer, const TextureSubresource &sub, const char *func)
    {
        ID3D11ShaderResourceView *base = getD3DSRView(buffer);
        if (sub.isDefault() || base == nullptr)
        {
            return base;
        }

        D3D11SubresourceViews *views = getSubresourceViews(buffer);
        if (views == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : only textures can bind a subresource SRV !", func);
            return nullptr;
        }

        TextureSubresource r;
        UINT mipLevels = 0, layers = 0;
        if (!resolveViewSubresource(base, sub, func, r, mipLevels, layers))
        {
            return nullptr;
        }

        if (r.mipLevel == 0 && r.mipCount == mipLevels && r.firstSlice == 0 && r.sliceCount == layers)
        {
            return base;
        }

        const uint64_t key = r.key();
        auto itr = views->SRViews.find(key);
        if (itr != views->SRViews.end())
        {
            return itr->second;
        }

        D3D11_SHADER_RESOURCE_VIEW_DESC desc;
        base->GetDesc(&desc);
        const bool allSlices = (r.firstSlice == 0 && r.sliceCount == layers);

        switch (desc.ViewDimension)
        {
        case D3D11_SRV_DIMENSION_TEXTURE1D:
            desc.Texture1D.MostDetailedMip = r.mipLevel;
            desc.Texture1D.MipLevels = r.mipCount;
            break;
        case D3D11_SRV_DIMENSION_TEXTURE1DARRAY:
            desc.Texture1DArray.MostDetailedMip = r.mipLevel;
            desc.Texture1DArray.MipLevels = r.mipCount;
            desc.Texture1DArray.FirstArraySlice = r.firstSlice;
            desc.Texture1DArray.ArraySize = r.sliceCount;
            break;
        case D3D11_SRV_DIMENSION_TEXTURE2D:
            desc.Texture2D.MostDetailedMip = r.mipLevel;
            desc.Texture2D.MipLevels = r.mipCount;
            break;
        case D3D11_SRV_DIMENSION_TEXTURE2DARRAY:
            desc.Texture2DArray.MostDetailedMip = r.mipLevel;
            desc.Texture2DArray.MipLevels = r.mipCount;
            desc.Texture2DArray.FirstArraySlice = r.firstSlice;
            desc.Texture2DArray.ArraySize = r.sliceCount;
            break;
        case D3D11_SRV_DIMENSION_TEXTURECUBE:
        case D3D11_SRV_DIMENSION_TEXTURECUBEARRAY:
            if (allSlices && desc.ViewDimension == D3D11_SRV_DIMENSION_TEXTURECUBE)
            {
                desc.TextureCube.MostDetailedMip = r.mipLevel;
                desc.TextureCube.MipLevels = r.mipCount;
            }
            else if (allSlices)
            {
                desc.TextureCubeArray.MostDetailedMip = r.mipLevel;
                desc.TextureCubeArray.MipLevels = r.mipCount;
            }
            else
            {
                // 只选部分面时退化成 2D 数组
                desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
                desc.Texture2DArray.MostDetailedMip = r.mipLevel;
                desc.Texture2DArray.MipLevels = r.mipCount;
                desc.Texture2DArray.FirstArraySlice = r.firstSlice;
                desc.Texture2DArray.ArraySize = r.sliceCount;
            }
            break;
        case D3D11_SRV_DIMENSION_TEXTURE3D:
            desc.Texture3D.MostDetailedMip = r.mipLevel;
            desc.Texture3D.MipLevels = r.mipCount;
            break;
        default:
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : SRV dimension [%d] does not support subresources (MSAA ?) !",
                func, (int32_t)desc.ViewDimension);
            return nullptr;
        }

        ID3D11Resource *resource = nullptr;
        base->GetResource(&resource);
        ID3D11ShaderResourceView *view = nullptr;
        HRESULT hr = mD3DDevice->CreateShaderResourceView(resource, &desc, &view);
        D3D_SAFE_RELEASE(resource);
        if (FAILED(hr))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : failed to create subresource SRV [mip %u x %u, slice %u x %u] ! DX ERROR [%d]",
                func, r.mipLevel, r.mipCount, r.firstSlice, r.sliceCount, hr);
            return nullptr;
        }

        views->SRViews[key] = view;
        return view;
    }

    //--------------------------------------------------------------------------

    ID3D11UnorderedAccessView *D3D11Context::getD3DUAView(RenderBuffer *buffer, const TextureSubresource &sub, const char *func)
    {
        ID3D11UnorderedAccessView *base = getD3DUAView(buffer);
        if (sub.isDefault() || base == nullptr)
        {
            return base;
        }

        D3D11SubresourceViews *views = getSubresourceViews(buffer);
        if (views == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : only textures can bind a subresource UAV !", func);
            return nullptr;
        }

        if (sub.mipCount > 1)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : UAV can only cover one mip, got mip count %u !", func, sub.mipCount);
            return nullptr;
        }

        TextureSubresource r;
        UINT mipLevels = 0, layers = 0;
        if (!resolveViewSubresource(base, sub, func, r, mipLevels, layers))
        {
            return nullptr;
        }
        r.mipCount = 1;

        if (r.mipLevel == 0 && r.firstSlice == 0 && r.sliceCount == layers)
        {
            return base;
        }

        const uint64_t key = r.key();
        auto itr = views->UAViews.find(key);
        if (itr != views->UAViews.end())
        {
            return itr->second;
        }

        D3D11_UNORDERED_ACCESS_VIEW_DESC desc;
        base->GetDesc(&desc);

        switch (desc.ViewDimension)
        {
        case D3D11_UAV_DIMENSION_TEXTURE1D:
            desc.Texture1D.MipSlice = r.mipLevel;
            break;
        case D3D11_UAV_DIMENSION_TEXTURE1DARRAY:
            desc.Texture1DArray.MipSlice = r.mipLevel;
            desc.Texture1DArray.FirstArraySlice = r.firstSlice;
            desc.Texture1DArray.ArraySize = r.sliceCount;
            break;
        case D3D11_UAV_DIMENSION_TEXTURE2D:
            desc.Texture2D.MipSlice = r.mipLevel;
            break;
        case D3D11_UAV_DIMENSION_TEXTURE2DARRAY:
            desc.Texture2DArray.MipSlice = r.mipLevel;
            desc.Texture2DArray.FirstArraySlice = r.firstSlice;
            desc.Texture2DArray.ArraySize = r.sliceCount;
            break;
        case D3D11_UAV_DIMENSION_TEXTURE3D:
            desc.Texture3D.MipSlice = r.mipLevel;
            desc.Texture3D.FirstWSlice = 0;
            desc.Texture3D.WSize = (UINT)-1;
            break;
        default:
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : UAV dimension [%d] does not support subresources !",
                func, (int32_t)desc.ViewDimension);
            return nullptr;
        }

        ID3D11Resource *resource = nullptr;
        base->GetResource(&resource);
        ID3D11UnorderedAccessView *view = nullptr;
        HRESULT hr = mD3DDevice->CreateUnorderedAccessView(resource, &desc, &view);
        D3D_SAFE_RELEASE(resource);
        if (FAILED(hr))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : failed to create subresource UAV [mip %u, slice %u x %u] ! DX ERROR [%d]",
                func, r.mipLevel, r.firstSlice, r.sliceCount, hr);
            return nullptr;
        }

        views->UAViews[key] = view;
        return view;
    }

    //--------------------------------------------------------------------------

    ID3D11RenderTargetView *D3D11Context::getD3DRTView(D3D11PixelBuffer2D *buffer, const TextureSubresource &sub, const char *func)
    {
        if (buffer == nullptr)
        {
            return nullptr;
        }

        ID3D11RenderTargetView *base = buffer->D3DRTView;
        if (sub.isDefault() || base == nullptr)
        {
            return base;
        }

        TextureSubresource r;
        UINT mipLevels = 0, layers = 0;
        if (!resolveViewSubresource(base, sub, func, r, mipLevels, layers))
        {
            return nullptr;
        }
        r.mipCount = 1;

        if (r.mipLevel == 0 && r.firstSlice == 0 && r.sliceCount == layers)
        {
            return base;
        }

        const uint64_t key = r.key();
        auto itr = buffer->SubViews.RTViews.find(key);
        if (itr != buffer->SubViews.RTViews.end())
        {
            return itr->second;
        }

        D3D11_RENDER_TARGET_VIEW_DESC desc;
        base->GetDesc(&desc);

        switch (desc.ViewDimension)
        {
        case D3D11_RTV_DIMENSION_TEXTURE2D:
            desc.Texture2D.MipSlice = r.mipLevel;
            break;
        case D3D11_RTV_DIMENSION_TEXTURE2DARRAY:
            desc.Texture2DArray.MipSlice = r.mipLevel;
            desc.Texture2DArray.FirstArraySlice = r.firstSlice;
            desc.Texture2DArray.ArraySize = r.sliceCount;
            break;
        default:
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : RTV dimension [%d] does not support subresources (MSAA ?) !",
                func, (int32_t)desc.ViewDimension);
            return nullptr;
        }

        ID3D11RenderTargetView *view = nullptr;
        HRESULT hr = mD3DDevice->CreateRenderTargetView(buffer->D3DTexture, &desc, &view);
        if (FAILED(hr))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : failed to create subresource RTV [mip %u, slice %u x %u] ! DX ERROR [%d]",
                func, r.mipLevel, r.firstSlice, r.sliceCount, hr);
            return nullptr;
        }

        buffer->SubViews.RTViews[key] = view;
        return view;
    }

    //--------------------------------------------------------------------------

    ID3D11DepthStencilView *D3D11Context::getD3DDSView(D3D11PixelBuffer2D *buffer, const TextureSubresource &sub, uint32_t readOnly,
        const char *func)
    {
        if (buffer == nullptr)
        {
            return nullptr;
        }

        ID3D11DepthStencilView *base = buffer->D3DDSView;
        if (base == nullptr || (sub.isDefault() && readOnly == kDepthStencilWritable))
        {
            return base;
        }

        D3D11_DEPTH_STENCIL_VIEW_DESC desc;
        base->GetDesc(&desc);

        // READ_ONLY_STENCIL 用在没有模板的格式上会创建失败
        UINT dsvFlags = (readOnly & kReadOnlyDepth) != 0 ? D3D11_DSV_READ_ONLY_DEPTH : 0;
        if ((readOnly & kReadOnlyStencil) != 0
            && (desc.Format == DXGI_FORMAT_D24_UNORM_S8_UINT || desc.Format == DXGI_FORMAT_D32_FLOAT_S8X24_UINT))
        {
            dsvFlags |= D3D11_DSV_READ_ONLY_STENCIL;
        }

        TextureSubresource r;
        UINT mipLevels = 0, layers = 0;
        if (sub.isDefault())
        {
            // 默认 DSV 是 mip 0 的全部层，MSAA 视图也走这里
            r = TextureSubresource{0, 1, 0, 0};
        }
        else
        {
            if (!resolveViewSubresource(base, sub, func, r, mipLevels, layers))
            {
                return nullptr;
            }
            r.mipCount = 1;

            if (r.mipLevel == 0 && r.firstSlice == 0 && r.sliceCount == layers)
            {
                r.sliceCount = 0;
            }
        }

        if (dsvFlags == 0 && r.mipLevel == 0 && r.firstSlice == 0 && r.sliceCount == 0)
        {
            return base;
        }

        // 子资源键只用到低 48 位，只读位放在 48 位以上
        const uint64_t key = r.key() | ((uint64_t)dsvFlags << 48);
        auto itr = buffer->SubViews.DSViews.find(key);
        if (itr != buffer->SubViews.DSViews.end())
        {
            return itr->second;
        }

        desc.Flags = dsvFlags;
        const bool fullRange = (r.mipLevel == 0 && r.firstSlice == 0 && r.sliceCount == 0);
        if (!fullRange)
        {
            switch (desc.ViewDimension)
            {
            case D3D11_DSV_DIMENSION_TEXTURE2D:
                desc.Texture2D.MipSlice = r.mipLevel;
                break;
            case D3D11_DSV_DIMENSION_TEXTURE2DARRAY:
                desc.Texture2DArray.MipSlice = r.mipLevel;
                desc.Texture2DArray.FirstArraySlice = r.firstSlice;
                desc.Texture2DArray.ArraySize = r.sliceCount;
                break;
            default:
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : DSV dimension [%d] does not support subresources (MSAA ?) !",
                    func, (int32_t)desc.ViewDimension);
                return nullptr;
            }
        }

        ID3D11DepthStencilView *view = nullptr;
        HRESULT hr = mD3DDevice->CreateDepthStencilView(buffer->D3DTexture, &desc, &view);
        if (FAILED(hr))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : failed to create DSV [mip %u, slice %u x %u, read-only flags 0x%x] ! DX ERROR [%d]",
                func, r.mipLevel, r.firstSlice, r.sliceCount, dsvFlags, hr);
            return nullptr;
        }

        buffer->SubViews.DSViews[key] = view;
        return view;
    }

    //--------------------------------------------------------------------------
    
    TResult D3D11Context::setSamplers(SetSamplerState setSamplerState, uint32_t startSlot, const Samplers &samplers)
    {
        auto lambda = [this](SetSamplerState setSamplerState, uint32_t startSlot, const Samplers &samplers)
        {
            using D3D11Samplers = TArray<ID3D11SamplerState*>;
            D3D11Samplers d3dSamplers(samplers.size(), nullptr);
            for (uint32_t i = 0; i< samplers.size(); ++i)
            {
                if (samplers[i] != nullptr && samplers[i]->getRHIState() != nullptr)
                {
                    d3dSamplers[i] = ((D3D11SamplerState*)samplers[i]->getRHIState().get())->D3DSamplerState;
                }
            }

            (mD3DDeviceContext->*setSamplerState)(startSlot, (UINT)d3dSamplers.size(), d3dSamplers.data());
            return T3D_OK;
        };
        
        return ENQUEUE_UNIQUE_COMMAND(lambda, setSamplerState, startSlot, samplers);
    }
    
    //--------------------------------------------------------------------------

    TResult D3D11Context::setPixelBuffers(SRVStage stage, SetShaderResources setShaderResources, uint32_t startSlot, const PixelBuffers &buffers,
        const TextureSubresources &subresources, const char *func)
    {
        if (!subresources.empty() && subresources.size() != buffers.size())
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : subresources size %zu must be 0 or equal to buffers size %zu !",
                func, subresources.size(), buffers.size());
            return T3D_ERR_INVALID_PARAM;
        }

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            if (buffers[i] != nullptr && !buffers[i]->hasValidRHIResource())
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : pixel buffer at slot %zu has invalid or failed RHI resource !",
                    func, i);
                return T3D_ERR_INVALID_POINTER;
            }
        }

        auto lambda = [this](SRVStage stage, SetShaderResources setShaderResources, uint32_t startSlot, const PixelBuffers &buffers,
            const TextureSubresources &subresources, const char *func)
        {
            TArray<ID3D11ShaderResourceView*> d3dSRViews(buffers.size(), nullptr);

            for (uint32_t i = 0; i < buffers.size(); ++i)
            {
                if (subresources.empty())
                {
                    d3dSRViews[i] = getD3DSRView(buffers[i].get());
                }
                else
                {
                    d3dSRViews[i] = getD3DSRView(buffers[i].get(), subresources[i], func);
                }
            }

            trackBoundMSAASRVs(stage, startSlot, static_cast<uint32_t>(buffers.size()), &buffers, d3dSRViews.data());
            (mD3DDeviceContext->*setShaderResources)(startSlot, (UINT)d3dSRViews.size(), d3dSRViews.data());
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, stage, setShaderResources, startSlot, buffers, subresources, func);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setStructuredBuffers(SRVStage stage, SetShaderResources setShaderResources, uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        auto lambda = [this](SRVStage stage, SetShaderResources setShaderResources, uint32_t startSlot, const ShaderResourceBuffers &buffers)
        {
            TArray<ID3D11ShaderResourceView*> d3dSRViews(buffers.size(), nullptr);

            for (uint32_t i = 0; i < buffers.size(); ++i)
            {
                RenderBuffer *buffer = buffers[i].get();
                if (buffer == nullptr)
                {
                    continue;
                }

                d3dSRViews[i] = getD3DSRView(buffer);
                if (d3dSRViews[i] == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "setStructuredBuffers : buffer at "
                        "slot [%u] has no shader resource view, is kGPUShaderResource missing ?",
                        startSlot + i);
                }
            }

            // 结构化缓冲区覆盖对应 SRV 槽位时，移除该槽位旧的 MSAA 颜色 RT 追踪记录
            trackBoundMSAASRVs(stage, startSlot, static_cast<uint32_t>(buffers.size()), nullptr, nullptr);

            (mD3DDeviceContext->*setShaderResources)(startSlot, (UINT)d3dSRViews.size(), d3dSRViews.data());
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, stage, setShaderResources, startSlot, buffers);
    }

    //--------------------------------------------------------------------------

    void D3D11Context::markResolveDirty(D3D11PixelBuffer2D *buffer)
    {
        if (buffer != nullptr && buffer->D3DResolveTex != nullptr)
        {
            buffer->ResolveDirty = true;
        }
    }

    //--------------------------------------------------------------------------

    void D3D11Context::markBoundColorBuffersResolveDirty()
    {
        for (uint32_t i = 0; i < mBoundColorBufferCount; ++i)
        {
            markResolveDirty(mBoundColorBuffers[i]);
        }
    }

    //--------------------------------------------------------------------------

    bool D3D11Context::isBoundAsActiveColorTarget(const D3D11PixelBuffer2D *buffer) const
    {
        if (buffer == nullptr)
        {
            return false;
        }
        for (uint32_t i = 0; i < mBoundColorBufferCount; ++i)
        {
            if (mBoundColorBuffers[i] == buffer)
            {
                return true;
            }
        }
        return false;
    }

    //--------------------------------------------------------------------------

    void D3D11Context::ensureResolveUpToDate(D3D11PixelBuffer2D *buffer)
    {
        if (buffer == nullptr || buffer->D3DResolveTex == nullptr || buffer->D3DTexture == nullptr
            || !buffer->ResolveDirty)
        {
            return;
        }

        // 挂起可能处于活跃状态的条件渲染谓词，确保假谓词下不会吞掉按需 Resolve
        ScopedD3D11BlitPredicationGuard predGuard(mD3DDeviceContext);
        DXGI_FORMAT resolveFormat = buffer->D3DResolveFormat;
        if (resolveFormat == DXGI_FORMAT_UNKNOWN)
        {
            D3D11_TEXTURE2D_DESC msaaDesc;
            buffer->D3DTexture->GetDesc(&msaaDesc);
            resolveFormat = msaaDesc.Format;
        }
        mD3DDeviceContext->ResolveSubresource(buffer->D3DResolveTex, 0, buffer->D3DTexture, 0, resolveFormat);
        buffer->ResolveDirty = false;
    }

    //--------------------------------------------------------------------------

    void D3D11Context::trackBoundMSAASRVs(SRVStage stage, uint32_t startSlot, uint32_t count,
        const PixelBuffers *buffers, ID3D11ShaderResourceView * const *srvs)
    {
        if (count == 0)
        {
            return;
        }

        const uint32_t endSlot = startSlot + count;
        if (!mBoundMSAASRVs.empty())
        {
            size_t writeIdx = 0;
            for (size_t i = 0; i < mBoundMSAASRVs.size(); ++i)
            {
                const BoundMSAASRV &entry = mBoundMSAASRVs[i];
                if (entry.stage == stage && entry.slot >= startSlot && entry.slot < endSlot)
                {
                    continue;
                }
                if (writeIdx != i)
                {
                    mBoundMSAASRVs[writeIdx] = entry;
                }
                ++writeIdx;
            }
            mBoundMSAASRVs.resize(writeIdx);
        }

        if (buffers == nullptr)
        {
            return;
        }

        for (uint32_t i = 0; i < count && i < buffers->size(); ++i)
        {
            PixelBuffer *pb = (*buffers)[i].get();
            if (pb == nullptr || pb->getRHIResource() == nullptr
                || pb->getRHIResource()->getResourceType() != RHIResource::ResourceType::kPixelBuffer2D)
            {
                continue;
            }
            D3D11PixelBuffer2D *d3dBuf = static_cast<D3D11PixelBuffer2D *>(pb->getRHIResource().get());
            if (d3dBuf->D3DResolveTex != nullptr)
            {
                BoundMSAASRV entry;
                entry.stage = stage;
                entry.slot = startSlot + i;
                entry.buffer = d3dBuf;
                entry.srv = (srvs != nullptr) ? srvs[i] : d3dBuf->D3DSRView;
                entry.temporarilyUnbound = false;
                mBoundMSAASRVs.push_back(entry);
            }
        }
    }

    //--------------------------------------------------------------------------

    void D3D11Context::untrackMSAABuffer(const D3D11PixelBuffer2D *buffer)
    {
        if (buffer == nullptr || mBoundMSAASRVs.empty())
        {
            return;
        }

        size_t writeIdx = 0;
        for (size_t i = 0; i < mBoundMSAASRVs.size(); ++i)
        {
            if (mBoundMSAASRVs[i].buffer == buffer)
            {
                continue;
            }
            if (writeIdx != i)
            {
                mBoundMSAASRVs[writeIdx] = mBoundMSAASRVs[i];
            }
            ++writeIdx;
        }
        mBoundMSAASRVs.resize(writeIdx);
    }

    //--------------------------------------------------------------------------

    void D3D11Context::resolveBoundMSAASRVs(bool isCompute, const char *caller)
    {
        if (mBoundMSAASRVs.empty())
        {
            return;
        }

        auto bindStageSlot = [this](SRVStage stage, uint32_t slot, ID3D11ShaderResourceView *srv)
        {
            switch (stage)
            {
            case SRVStage::kVS: mD3DDeviceContext->VSSetShaderResources(slot, 1, &srv); break;
            case SRVStage::kHS: mD3DDeviceContext->HSSetShaderResources(slot, 1, &srv); break;
            case SRVStage::kDS: mD3DDeviceContext->DSSetShaderResources(slot, 1, &srv); break;
            case SRVStage::kGS: mD3DDeviceContext->GSSetShaderResources(slot, 1, &srv); break;
            case SRVStage::kPS: mD3DDeviceContext->PSSetShaderResources(slot, 1, &srv); break;
            case SRVStage::kCS: mD3DDeviceContext->CSSetShaderResources(slot, 1, &srv); break;
            default: break;
            }
        };

        for (size_t i = 0; i < mBoundMSAASRVs.size(); ++i)
        {
            BoundMSAASRV &entry = mBoundMSAASRVs[i];
            if (isCompute)
            {
                if (entry.stage != SRVStage::kCS)
                {
                    continue;
                }
            }
            else
            {
                if (entry.stage == SRVStage::kCS)
                {
                    continue;
                }
            }

            D3D11PixelBuffer2D *d3dBuf = entry.buffer.get();
            if (d3dBuf == nullptr || d3dBuf->D3DResolveTex == nullptr)
            {
                continue;
            }

            if (isBoundAsActiveColorTarget(d3dBuf))
            {
                if (!entry.temporarilyUnbound)
                {
                    T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER,
                        "%s : MSAA render texture is bound as both active color render target and SRV slot [%u]; temporarily unbinding SRV during this write pass !",
                        caller, entry.slot);
                    bindStageSlot(entry.stage, entry.slot, nullptr);
                    entry.temporarilyUnbound = true;
                }
                continue;
            }

            if (entry.temporarilyUnbound)
            {
                bindStageSlot(entry.stage, entry.slot, entry.srv);
                entry.temporarilyUnbound = false;
            }

            ensureResolveUpToDate(d3dBuf);
        }
    }
    
    //--------------------------------------------------------------------------

    TResult D3D11Context::setConstantBuffers(SetConstantBuffers setConstantBuffers, SetConstantBuffers1 setConstantBuffers1,
        uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges, const char *func)
    {
        if (static_cast<uint64_t>(startSlot) + buffers.size() > D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : slots [%u, %llu) exceed %u constant buffer slots !",
                func, startSlot, static_cast<unsigned long long>(startSlot) + buffers.size(),
                D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT);
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mCapabilities.checkConstantBufferRanges(LOG_TAG_D3D11RENDERER, func, buffers, ranges, true))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](SetConstantBuffers setConstantBuffers, SetConstantBuffers1 setConstantBuffers1,
            uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
        {
            const uint32_t count = static_cast<uint32_t>(buffers.size());
            ID3D11Buffer *cbuffers[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] = {};
            UINT firstConstants[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] = {};
            UINT numConstants[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] = {};
            uint8_t hasOffset[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] = {};
            bool anyOffset = false;

            for (uint32_t i = 0; i < count; ++i)
            {
                const auto &cb = buffers[i];
                if (cb != nullptr && cb->getRHIResource() != nullptr)
                {
                    cbuffers[i] = smart_pointer_cast<D3D11ConstantBuffer>(cb->getRHIResource())->D3DBuffer;
                    if (i < ranges.size() && !ranges[i].isDefault())
                    {
                        const size_t bufSize = cb->getGPUSizeInBytes();
                        const size_t effectiveSize = (ranges[i].size > 0)
                            ? static_cast<size_t>(ranges[i].size)
                            : (bufSize - static_cast<size_t>(ranges[i].offset));
                        firstConstants[i] = static_cast<UINT>(ranges[i].offset / 16);
                        numConstants[i] = static_cast<UINT>(effectiveSize / 16);
                        hasOffset[i] = 1;
                        anyOffset = true;
                    }
                }
            }

            if (!anyOffset || mD3DDeviceContext1 == nullptr)
            {
                (mD3DDeviceContext->*setConstantBuffers)(startSlot, count, cbuffers);
            }
            else
            {
                // 混合默认范围与非默认范围时按连续区间拆分提交：默认范围走 SetConstantBuffers（允许非 256 倍数尺寸的整块缓冲）
                uint32_t i = 0;
                while (i < count)
                {
                    const uint8_t isOffsetRun = hasOffset[i];
                    uint32_t j = i + 1;
                    while (j < count && hasOffset[j] == isOffsetRun)
                    {
                        ++j;
                    }
                    const uint32_t runCount = j - i;
                    if (isOffsetRun != 0)
                    {
                        (mD3DDeviceContext1->*setConstantBuffers1)(startSlot + i, runCount,
                            cbuffers + i, firstConstants + i, numConstants + i);
                    }
                    else
                    {
                        (mD3DDeviceContext->*setConstantBuffers)(startSlot + i, runCount, cbuffers + i);
                    }
                    i = j;
                }
            }
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, setConstantBuffers, setConstantBuffers1, startSlot, buffers, ranges);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setConstantBuffer(SetConstantBuffers setConstantBuffers, SetConstantBuffers1 setConstantBuffers1,
        uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range, const char *func)
    {
        if (slot >= D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "%s : slot [%u] exceeds %u constant buffer slots !",
                func, slot, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT);
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mCapabilities.checkConstantBufferRange(LOG_TAG_D3D11RENDERER, func, slot, buffer, range, true))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        D3D11ConstantBufferPtr d3dCB;
        UINT firstConstant = 0;
        UINT numConstants = 0;
        bool hasOffset = false;

        if (buffer != nullptr && buffer->getRHIResource() != nullptr)
        {
            d3dCB = smart_pointer_cast<D3D11ConstantBuffer>(buffer->getRHIResource());
            if (!range.isDefault())
            {
                const size_t bufSize = buffer->getGPUSizeInBytes();
                const size_t effectiveSize = (range.size > 0)
                    ? static_cast<size_t>(range.size)
                    : (bufSize - static_cast<size_t>(range.offset));
                firstConstant = static_cast<UINT>(range.offset / 16);
                numConstants = static_cast<UINT>(effectiveSize / 16);
                hasOffset = true;
            }
        }

        auto lambda = [this](SetConstantBuffers setConstantBuffers, SetConstantBuffers1 setConstantBuffers1,
            uint32_t slot, const D3D11ConstantBufferPtr &d3dCB, UINT firstConstant, UINT numConstants, bool hasOffset)
        {
            ID3D11Buffer *d3dBuf = (d3dCB != nullptr) ? d3dCB->D3DBuffer : nullptr;
            if (!hasOffset || mD3DDeviceContext1 == nullptr)
            {
                (mD3DDeviceContext->*setConstantBuffers)(slot, 1, &d3dBuf);
            }
            else
            {
                (mD3DDeviceContext1->*setConstantBuffers1)(slot, 1, &d3dBuf, &firstConstant, &numConstants);
            }
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, setConstantBuffers, setConstantBuffers1, slot, d3dCB, firstConstant, numConstants, hasOffset);
    }

    //--------------------------------------------------------------------------

    namespace
    {
        /// WKPDID_D3DDebugObjectName，自己定义一份免得链接 dxguid.lib
        const GUID kD3DDebugObjectName = { 0x429b8c22, 0x9188, 0x4b0c, { 0x87, 0x42, 0xac, 0xb0, 0xbf, 0x85, 0xc2, 0x00 } };

        std::wstring toWideString(const String &str)
        {
            if (str.empty())
            {
                return std::wstring();
            }
            const int len = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), static_cast<int>(str.size()), nullptr, 0);
            std::wstring wstr(static_cast<size_t>(len), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, str.c_str(), static_cast<int>(str.size()), &wstr[0], len);
            return wstr;
        }

        void setD3DObjectName(ID3D11DeviceChild *object, const String &name)
        {
            if (object == nullptr)
            {
                return;
            }
            // 先清掉旧名字，否则调试层会对改名报 SETPRIVATEDATA_CHANGINGPARAMS
            object->SetPrivateData(kD3DDebugObjectName, 0, nullptr);
            object->SetPrivateData(kD3DDebugObjectName, static_cast<UINT>(name.size()), name.c_str());
        }

        void setD3DObjectName(ID3D11DeviceChild *object, const String &name, const char *suffix)
        {
            if (object != nullptr)
            {
                setD3DObjectName(object, name + suffix);
            }
        }

        uint64_t ticksToNanoseconds(uint64_t ticks, uint64_t frequency)
        {
            const uint64_t seconds = ticks / frequency;
            const uint64_t remainder = ticks % frequency;
            return seconds * 1000000000ull
                + static_cast<uint64_t>(static_cast<double>(remainder) * 1000000000.0 / static_cast<double>(frequency));
        }
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::beginDebugGroup(const String &name)
    {
        if (mAnnotation == nullptr)
        {
            return T3D_OK;
        }

        auto lambda = [this](const String &name)
        {
            mAnnotation->BeginEvent(toWideString(name).c_str());
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, name);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::endDebugGroup()
    {
        if (mAnnotation == nullptr)
        {
            return T3D_OK;
        }

        auto lambda = [this]()
        {
            mAnnotation->EndEvent();
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setDebugMarker(const String &name)
    {
        if (mAnnotation == nullptr)
        {
            return T3D_OK;
        }

        auto lambda = [this](const String &name)
        {
            mAnnotation->SetMarker(toWideString(name).c_str());
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, name);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setDebugName(RenderResource *resource)
    {
        if (resource == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        RHIResourcePtr rhiResource = resource->getRHIResource();
        if (rhiResource == nullptr || resource->getDebugName().empty())
        {
            return T3D_OK;
        }

        auto lambda = [this](const RHIResourcePtr &rhiResource, const String &name)
        {
            applyDebugName(rhiResource.get(), name);
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, rhiResource, resource->getDebugName());
    }

    //--------------------------------------------------------------------------

    void D3D11Context::applyDebugName(RHIResource *resource, const String &name)
    {
        if (resource == nullptr)
        {
            return;
        }

        switch (resource->getResourceType())
        {
        case RHIResource::ResourceType::kVertexBuffer:
            {
                D3D11VertexBuffer *buffer = static_cast<D3D11VertexBuffer *>(resource);
                setD3DObjectName(buffer->D3DBuffer, name);
                setD3DObjectName(buffer->D3DSRView, name, " SRV");
                setD3DObjectName(buffer->D3DUAView, name, " UAV");
            }
            break;
        case RHIResource::ResourceType::kIndexBuffer:
            {
                D3D11IndexBuffer *buffer = static_cast<D3D11IndexBuffer *>(resource);
                setD3DObjectName(buffer->D3DBuffer, name);
                setD3DObjectName(buffer->D3DSRView, name, " SRV");
                setD3DObjectName(buffer->D3DUAView, name, " UAV");
            }
            break;
        case RHIResource::ResourceType::kConstantBuffer:
            setD3DObjectName(static_cast<D3D11ConstantBuffer *>(resource)->D3DBuffer, name);
            break;
        case RHIResource::ResourceType::kStructuredBuffer:
            {
                D3D11StructuredBuffer *buffer = static_cast<D3D11StructuredBuffer *>(resource);
                setD3DObjectName(buffer->D3DBuffer, name);
                setD3DObjectName(buffer->D3DSRView, name, " SRV");
                setD3DObjectName(buffer->D3DUAView, name, " UAV");
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer1D:
            {
                D3D11PixelBuffer1D *buffer = static_cast<D3D11PixelBuffer1D *>(resource);
                setD3DObjectName(buffer->D3DTexture, name);
                setD3DObjectName(buffer->D3DSRView, name, " SRV");
                setD3DObjectName(buffer->D3DUAView, name, " UAV");
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer2D:
            {
                D3D11PixelBuffer2D *buffer = static_cast<D3D11PixelBuffer2D *>(resource);
                setD3DObjectName(buffer->D3DTexture, name);
                setD3DObjectName(buffer->D3DSRView, name, " SRV");
                setD3DObjectName(buffer->D3DRTView, name, " RTV");
                setD3DObjectName(buffer->D3DDSView, name, " DSV");
                setD3DObjectName(buffer->D3DUAView, name, " UAV");
                setD3DObjectName(buffer->D3DResolveTex, name, " Resolve");
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer3D:
            {
                D3D11PixelBuffer3D *buffer = static_cast<D3D11PixelBuffer3D *>(resource);
                setD3DObjectName(buffer->D3DTexture, name);
                setD3DObjectName(buffer->D3DSRView, name, " SRV");
                setD3DObjectName(buffer->D3DUAView, name, " UAV");
            }
            break;
        case RHIResource::ResourceType::kPixelBufferCubemap:
            {
                D3D11PixelBufferCubemap *buffer = static_cast<D3D11PixelBufferCubemap *>(resource);
                setD3DObjectName(buffer->D3DTexture, name);
                setD3DObjectName(buffer->D3DSRView, name, " SRV");
            }
            break;
        case RHIResource::ResourceType::kQuery:
            setD3DObjectName(static_cast<D3D11Query *>(resource)->D3DQuery, name);
            break;
        default:
            break;
        }
    }

    //--------------------------------------------------------------------------

    RHIQueryPtr D3D11Context::createQuery(QueryType type)
    {
        if (!mCapabilities.checkQueryType(LOG_TAG_D3D11RENDERER, type))
        {
            return nullptr;
        }

        D3D11_QUERY_DESC desc {};
        switch (type)
        {
        case QueryType::kOcclusion:
            desc.Query = D3D11_QUERY_OCCLUSION;
            break;
        case QueryType::kBinaryOcclusion:
            desc.Query = D3D11_QUERY_OCCLUSION_PREDICATE;
            break;
        case QueryType::kTimestamp:
            desc.Query = D3D11_QUERY_TIMESTAMP;
            break;
        case QueryType::kPipelineStatistics:
            desc.Query = D3D11_QUERY_PIPELINE_STATISTICS;
            break;
        default:
            return nullptr;
        }

        D3D11QueryPtr query = D3D11Query::create(type);
        HRESULT hr = S_OK;
        if (type == QueryType::kBinaryOcclusion)
        {
            ID3D11Predicate *predicate = nullptr;
            hr = mD3DDevice->CreatePredicate(&desc, &predicate);
            query->D3DQuery = predicate;
        }
        else
        {
            hr = mD3DDevice->CreateQuery(&desc, &query->D3DQuery);
        }

        if (FAILED(hr))
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "createQuery : create %s query failed ! DX ERROR [%d]", getQueryTypeName(type), hr);
            return nullptr;
        }

        return query;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::beginQuery(RHIQuery *query)
    {
        if (query == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "beginQuery : query is null !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mInRender)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "beginQuery : must be called between beginRender and endRender !");
            return T3D_ERR_INVALID_PARAM;
        }

        const QueryType type = query->getQueryType();
        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            if (mActiveOcclusionQuery != nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER,
                    "beginQuery : nested occlusion query is not allowed while another %s query is active !",
                    getQueryTypeName(mActiveOcclusionQuery->getQueryType()));
                return T3D_ERR_INVALID_PARAM;
            }
        }
        else if (type == QueryType::kPipelineStatistics)
        {
            if (mActivePipelineStatsQuery != nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER,
                    "beginQuery : nested PipelineStatistics query is not allowed !");
                return T3D_ERR_INVALID_PARAM;
            }
        }

        if (!query->markBegin(LOG_TAG_D3D11RENDERER))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        D3D11QueryPtr d3dQuery(static_cast<D3D11Query *>(query));
        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            mActiveOcclusionQuery = d3dQuery;
        }
        else if (type == QueryType::kPipelineStatistics)
        {
            mActivePipelineStatsQuery = d3dQuery;
        }

        auto lambda = [this](const D3D11QueryPtr &query)
        {
            mD3DDeviceContext->Begin(query->D3DQuery);
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, d3dQuery);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::endQuery(RHIQuery *query)
    {
        if (query == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "endQuery : query is null !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mInRender)
        {
            T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "endQuery : must be called between beginRender and endRender !");
            return T3D_ERR_INVALID_PARAM;
        }

        const QueryType type = query->getQueryType();
        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            if (mActiveOcclusionQuery.get() != query)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER,
                    "endQuery : %s query does not match currently active occlusion query !",
                    getQueryTypeName(type));
                return T3D_ERR_INVALID_PARAM;
            }
        }
        else if (type == QueryType::kPipelineStatistics)
        {
            if (mActivePipelineStatsQuery.get() != query)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER,
                    "endQuery : PipelineStatistics query does not match currently active query !");
                return T3D_ERR_INVALID_PARAM;
            }
        }

        uint32_t serial = 0;
        if (!query->markEnd(LOG_TAG_D3D11RENDERER, serial))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            mActiveOcclusionQuery = nullptr;
        }
        else if (type == QueryType::kPipelineStatistics)
        {
            mActivePipelineStatsQuery = nullptr;
        }

        auto lambda = [this](const D3D11QueryPtr &query, uint32_t serial)
        {
            DisjointRecordPtr disjoint = nullptr;
            if (query->getQueryType() == QueryType::kTimestamp)
            {
                // D3D11 的时间戳只有放在 Disjoint 区间里才能换算成时间
                if (mFrameDisjoint == nullptr)
                {
                    DisjointRecordPtr record = std::make_shared<DisjointRecord>();
                    D3D11_QUERY_DESC desc {};
                    desc.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
                    if (SUCCEEDED(mD3DDevice->CreateQuery(&desc, &record->Query)))
                    {
                        mD3DDeviceContext->Begin(record->Query);
                        mFrameDisjoint = record;
                    }
                }

                disjoint = mFrameDisjoint;
                if (disjoint == nullptr)
                {
                    query->publish(serial, QueryStatus::kInvalid, QueryResult());
                    mPendingQueries.erase(query.get());
                    return T3D_OK;
                }
            }

            mD3DDeviceContext->End(query->D3DQuery);

            PendingQuery &pending = mPendingQueries[query.get()];
            pending.Query = query;
            pending.Serial = serial;
            pending.Disjoint = disjoint;
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, D3D11QueryPtr(static_cast<D3D11Query *>(query)), serial);
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::setPredication(RHIQuery *query)
    {
        if (query != nullptr)
        {
            if (query->getQueryType() != QueryType::kBinaryOcclusion)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "setPredication : only binary occlusion query can be used as predicate, got %s !",
                    getQueryTypeName(query->getQueryType()));
                return T3D_ERR_INVALID_PARAM;
            }
            if (query->isActive() || query->getIssuedSerial() == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "setPredication : predicate must be ended before use !");
                return T3D_ERR_INVALID_PARAM;
            }
        }

        auto lambda = [this](const D3D11QueryPtr &query)
        {
            if (query == nullptr)
            {
                if (mCurrentPredicate != nullptr)
                {
                    mD3DDeviceContext->SetPredication(nullptr, FALSE);
                    mCurrentPredicate = nullptr;
                }
                return T3D_OK;
            }

            // PredicateValue = FALSE：谓词结果为 FALSE（没有样本通过）时跳过绘制
            mD3DDeviceContext->SetPredication(static_cast<ID3D11Predicate *>(query->D3DQuery), FALSE);
            mCurrentPredicate = query;
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, D3D11QueryPtr(static_cast<D3D11Query *>(query)));
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::beginRender()
    {
        mInRender = true;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult D3D11Context::endRender()
    {
        // 跨帧仍未闭合的活跃查询在此自动收尾并作废
        D3D11QueryPtr unclosedOcc = mActiveOcclusionQuery;
        uint32_t unclosedOccSerial = 0;
        if (unclosedOcc != nullptr)
        {
            if (unclosedOcc->isActive())
            {
                unclosedOcc->markEnd(LOG_TAG_D3D11RENDERER, unclosedOccSerial);
            }
            T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER,
                "endRender : %s query was still active across frame boundary; ending and invalidating serial %u !",
                getQueryTypeName(unclosedOcc->getQueryType()), unclosedOccSerial);
            mActiveOcclusionQuery = nullptr;
        }

        D3D11QueryPtr unclosedStats = mActivePipelineStatsQuery;
        uint32_t unclosedStatsSerial = 0;
        if (unclosedStats != nullptr)
        {
            if (unclosedStats->isActive())
            {
                unclosedStats->markEnd(LOG_TAG_D3D11RENDERER, unclosedStatsSerial);
            }
            T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER,
                "endRender : PipelineStatistics query was still active across frame boundary; ending and invalidating serial %u !",
                unclosedStatsSerial);
            mActivePipelineStatsQuery = nullptr;
        }

        mInRender = false;

        auto lambda = [this](const D3D11QueryPtr &occ, uint32_t occSerial,
                             const D3D11QueryPtr &stats, uint32_t statsSerial)
        {
            auto discardActive = [this](const D3D11QueryPtr &q, uint32_t serial)
            {
                if (q == nullptr)
                {
                    return;
                }
                if (q->D3DQuery != nullptr)
                {
                    mD3DDeviceContext->End(q->D3DQuery);
                }
                mPendingQueries.erase(q.get());
                if (serial != 0)
                {
                    q->publish(serial, QueryStatus::kInvalid, QueryResult());
                }
            };

            discardActive(occ, occSerial);
            discardActive(stats, statsSerial);

            if (mFrameDisjoint != nullptr)
            {
                mD3DDeviceContext->End(mFrameDisjoint->Query);
                mFrameDisjoint->Ended = true;
                mFrameDisjoint = nullptr;
            }

            pollQueries();
            flushDebugMessages();
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, unclosedOcc, unclosedOccSerial, unclosedStats, unclosedStatsSerial);
    }

    //--------------------------------------------------------------------------

    void D3D11Context::flushDebugMessages()
    {
#if defined (T3D_DEBUG)
        if (mInfoQueue == nullptr)
        {
            return;
        }

        constexpr uint32_t kMaxLogged = 200;
        const UINT64 count = mInfoQueue->GetNumStoredMessages();
        for (UINT64 i = 0; i < count && mInfoQueueLogged < kMaxLogged; ++i)
        {
            SIZE_T length = 0;
            if (FAILED(mInfoQueue->GetMessage(i, nullptr, &length)) || length == 0)
            {
                continue;
            }

            TArray<uint8_t> storage(length);
            D3D11_MESSAGE *message = reinterpret_cast<D3D11_MESSAGE *>(storage.data());
            if (FAILED(mInfoQueue->GetMessage(i, message, &length)) || message->Severity > D3D11_MESSAGE_SEVERITY_WARNING)
            {
                continue;
            }

            if (message->Severity == D3D11_MESSAGE_SEVERITY_WARNING)
            {
                T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER, "D3D11 debug layer : %s", message->pDescription);
            }
            else
            {
                T3D_LOG_ERROR(LOG_TAG_D3D11RENDERER, "D3D11 debug layer : %s", message->pDescription);
            }

            if (++mInfoQueueLogged == kMaxLogged)
            {
                T3D_LOG_WARNING(LOG_TAG_D3D11RENDERER, "D3D11 debug layer : %u messages logged, the rest are dropped.", kMaxLogged);
            }
        }
        mInfoQueue->ClearStoredMessages();
#endif
    }

    //--------------------------------------------------------------------------

    void D3D11Context::pollQueries()
    {
        const UINT flags = D3D11_ASYNC_GETDATA_DONOTFLUSH;

        auto itr = mPendingQueries.begin();
        while (itr != mPendingQueries.end())
        {
            PendingQuery &pending = itr->second;
            ID3D11Query *native = pending.Query->D3DQuery;

            QueryResult result;
            result.type = pending.Query->getQueryType();
            QueryStatus status = QueryStatus::kReady;
            HRESULT hr = S_FALSE;

            switch (result.type)
            {
            case QueryType::kOcclusion:
                {
                    UINT64 samples = 0;
                    hr = mD3DDeviceContext->GetData(native, &samples, sizeof(samples), flags);
                    result.samplesPassed = samples;
                }
                break;
            case QueryType::kBinaryOcclusion:
                {
                    BOOL visible = FALSE;
                    hr = mD3DDeviceContext->GetData(native, &visible, sizeof(visible), flags);
                    result.samplesPassed = visible ? 1 : 0;
                }
                break;
            case QueryType::kPipelineStatistics:
                {
                    D3D11_QUERY_DATA_PIPELINE_STATISTICS stats {};
                    hr = mD3DDeviceContext->GetData(native, &stats, sizeof(stats), flags);
                    PipelineStatistics &out = result.pipelineStatistics;
                    out.inputVertices = stats.IAVertices;
                    out.inputPrimitives = stats.IAPrimitives;
                    out.vertexShaderInvocations = stats.VSInvocations;
                    out.hullShaderInvocations = stats.HSInvocations;
                    out.domainShaderInvocations = stats.DSInvocations;
                    out.geometryShaderInvocations = stats.GSInvocations;
                    out.geometryShaderPrimitives = stats.GSPrimitives;
                    out.clippingInvocations = stats.CInvocations;
                    out.clippingPrimitives = stats.CPrimitives;
                    out.pixelShaderInvocations = stats.PSInvocations;
                    out.computeShaderInvocations = stats.CSInvocations;
                }
                break;
            case QueryType::kTimestamp:
                {
                    DisjointRecord *disjoint = pending.Disjoint.get();
                    if (!disjoint->Ended)
                    {
                        // 本帧的 Disjoint 还没 End，下一帧再看
                        break;
                    }

                    if (!disjoint->Resolved)
                    {
                        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT data {};
                        HRESULT hrDisjoint = mD3DDeviceContext->GetData(disjoint->Query, &data, sizeof(data), flags);
                        if (FAILED(hrDisjoint))
                        {
                            hr = hrDisjoint;
                            break;
                        }
                        if (hrDisjoint != S_OK)
                        {
                            break;
                        }
                        disjoint->Resolved = true;
                        disjoint->Disjoint = (data.Disjoint != FALSE);
                        disjoint->Frequency = data.Frequency;
                    }

                    UINT64 ticks = 0;
                    hr = mD3DDeviceContext->GetData(native, &ticks, sizeof(ticks), flags);
                    if (hr == S_OK)
                    {
                        if (disjoint->Disjoint || disjoint->Frequency == 0)
                        {
                            status = QueryStatus::kDisjoint;
                        }
                        else
                        {
                            result.timestamp = ticksToNanoseconds(ticks, disjoint->Frequency);
                        }
                    }
                }
                break;
            default:
                hr = E_FAIL;
                break;
            }

            if (hr == S_FALSE)
            {
                ++itr;
                continue;
            }

            if (FAILED(hr))
            {
                handleDeviceError(hr, "ID3D11DeviceContext::GetData");
                status = QueryStatus::kInvalid;
            }

            pending.Query->publish(pending.Serial, status, result);
            itr = mPendingQueries.erase(itr);
        }
    }

    //--------------------------------------------------------------------------

    void D3D11Context::destroyQueries()
    {
        mPendingQueries.clear();
        mFrameDisjoint = nullptr;
        mCurrentPredicate = nullptr;
        mActiveOcclusionQuery = nullptr;
        mActivePipelineStatsQuery = nullptr;
    }

    //--------------------------------------------------------------------------
}

