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


#include "T3DGL4Context.h"
#include "T3DGL4RenderWindow.h"
#include "T3DGL4Error.h"
#include "T3DGL4RenderBuffer.h"
#include "T3DGL4Mapping.h"
#include "T3DGL4RenderState.h"
#include "T3DGL4Shader.h"
#include "T3DGL4Renderer.h"

#include <glslang/Public/ShaderLang.h>
#include <glslang/Public/ResourceLimits.h>

#include <chrono>

// GL 4.0 tessellation 常量，glad 按 3.3 core 生成时没有
#ifndef GL_UNIFORM_BLOCK_REFERENCED_BY_TESS_CONTROL_SHADER
#define GL_UNIFORM_BLOCK_REFERENCED_BY_TESS_CONTROL_SHADER 0x84F0
#endif
#ifndef GL_UNIFORM_BLOCK_REFERENCED_BY_TESS_EVALUATION_SHADER
#define GL_UNIFORM_BLOCK_REFERENCED_BY_TESS_EVALUATION_SHADER 0x84F1
#endif


namespace Tiny3D
{
    namespace
    {
        /// 单次读回超过这个大小时用一次性 staging，不进池
        const size_t kStagingMaxPooledBytes = 16u * 1024u * 1024u;
        /// 池里的缓冲容量超过需要的这么多倍时不复用
        const size_t kStagingMaxReuseRatio = 4;
        /// 入池缓冲的最小容量
        const size_t kStagingMinCapacity = 256;
        /// 闲置超过这么久的 staging 在下一次 present 时删除
        const uint64_t kStagingIdleTimeoutMs = 2000;
        /// 闲置 staging 的总量上限，超过时从最久没用的开始删除
        const size_t kStagingMaxIdleBytes = 32u * 1024u * 1024u;

        uint64_t steadyMilliseconds()
        {
            return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count());
        }
    }

    //--------------------------------------------------------------------------

    GL4ContextPtr GL4Context::create()
    {
        GL4ContextPtr ctx = T3D_NEW GL4Context();
        if (ctx && T3D_FAILED(ctx->init()))
        {
            ctx = nullptr;
        }
        return ctx;
    }

    //--------------------------------------------------------------------------

    GL4Context::GL4Context()
    {
        for (uint32_t stage = 0; stage < kTexStageCount; ++stage)
        {
            mPendingUBOs[stage].resize(kInitialConstantBufferSlots);
        }
    }

    //--------------------------------------------------------------------------

    GL4Context::~GL4Context()
    {
        // 下面释放成员引用会触发资源析构，必须先有 current context，
        // 否则 releaseGLObjects 会回头经 GL4Renderer 取正在析构的本对象
        makeDummyCurrent();

        mCurrentRenderTarget = nullptr;
        // 若 mCurrentRenderTarget 恰好持有最后一个 RenderWindow，其析构会解除当前线程的 GL 上下文，
        // 此处重新绑定 dummy context 以保证后续 GL 资源释放有效。
        makeDummyCurrent();
        mCurrentVertexDecl = nullptr;
        mVertexBufferBindings.clear();
        mCurrentVSVariant = nullptr;
        mCurrentPSVariant = nullptr;
        mCurrentHSVariant = nullptr;
        mCurrentDSVariant = nullptr;
        mCurrentGSVariant = nullptr;
        mCurrentCSVariant = nullptr;
        for (uint32_t stage = 0; stage < kTexStageCount; ++stage)
        {
            mStageTextures[stage].clear();
            mStageTextureSubs[stage].clear();
            mStageSamplers[stage].clear();
            mStageSRVs[stage].clear();
            mPendingUBOs[stage].clear();
        }
        mBoundProgramBlocks.clear();
        mCSUAVs.clear();
        mPSUAVs.clear();
        mLegacySSBOs.clear();

        for (auto &pair : mGraphicsProgramCache)
        {
            GL_SAFE_DELETE_PROGRAM(pair.second);
        }
        mGraphicsProgramCache.clear();
        for (auto &pair : mComputeProgramCache)
        {
            GL_SAFE_DELETE_PROGRAM(pair.second);
        }
        mComputeProgramCache.clear();
        mProgramUBONames.clear();
        mProgramSamplerUnits.clear();
        mProgramStorageBlocks.clear();
        mProgramVertexInputs.clear();
        mCurrentProgram = 0;
        mCurrentComputeProgram = 0;
        GL_SAFE_DELETE_FBO(mScratchReadFBO);
        GL_SAFE_DELETE_FBO(mScratchDrawFBO);
        GL_SAFE_DELETE_FBO(mDepthOnlyFBO);
        GL_SAFE_DELETE_FBO(mWindowProxyFBO);
        GL_SAFE_DELETE_TEXTURE(mWindowProxyColor);
        GL_SAFE_DELETE_FBO(mWindowProxyResolveFBO);
        GL_SAFE_DELETE_TEXTURE(mWindowProxyResolveTex);
        mWindowProxyOwner = nullptr;
        GL_SAFE_DELETE_VAO(mCurrentVAO);

        // 未完成请求的 Staging 都是池里的条目，随池一起删除
        mPendingReadbacks.clear();
        destroyStagingPool();

        mPendingQueries.clear();
        mCurrentPredicate = nullptr;
        mActiveOcclusionQuery = nullptr;
        mActivePipelineStatsQuery = nullptr;
        for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
        {
            mBoundColorBuffers[i] = nullptr;
        }
        mBoundColorBufferCount = 0;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::init()
    {
        TResult ret = GL4ContextBase::init();
        if (T3D_SUCCEEDED(ret))
        {
            fillQueryCapabilities();
        }
        return ret;
    }

    //--------------------------------------------------------------------------

    bool GL4Context::checkGraphicsResetStatus(const char *operation)
    {
        if (isDeviceLost())
        {
            return true;
        }

        if (!mCapabilities.supportsDeviceLostDetection)
        {
            return false;
        }

        GLenum status = GL_NO_ERROR;
        if (glad_glGetGraphicsResetStatus != nullptr)
        {
            status = glad_glGetGraphicsResetStatus();
        }
        else if (glad_glGetGraphicsResetStatusKHR != nullptr)
        {
            status = glad_glGetGraphicsResetStatusKHR();
        }
        else if (glad_glGetGraphicsResetStatusARB != nullptr)
        {
            status = glad_glGetGraphicsResetStatusARB();
        }
        else
        {
            return false;
        }

        if (status == GL_NO_ERROR)
        {
            return false;
        }

        DeviceLostInfo info;
        info.backend = "OpenGL4";
        info.operation = (operation != nullptr) ? operation : "glGetGraphicsResetStatus";
        info.nativeCode = static_cast<int64_t>(status);

        switch (status)
        {
        case GL_GUILTY_CONTEXT_RESET:
            info.reason = DeviceLostReason::kDeviceReset;
            info.message = "GL_GUILTY_CONTEXT_RESET (0x8253): GPU reset caused by this OpenGL context";
            break;
        case GL_INNOCENT_CONTEXT_RESET:
            info.reason = DeviceLostReason::kDeviceReset;
            info.message = "GL_INNOCENT_CONTEXT_RESET (0x8254): GPU reset caused by another context or driver reset";
            break;
        case GL_UNKNOWN_CONTEXT_RESET:
            info.reason = DeviceLostReason::kContextLost;
            info.message = "GL_UNKNOWN_CONTEXT_RESET (0x8255): GPU reset occurred for an unknown reason";
            break;
#if defined(GL_PURGED_CONTEXT_RESET_NV)
        case GL_PURGED_CONTEXT_RESET_NV:
            info.reason = DeviceLostReason::kContextLost;
            info.message = "GL_PURGED_CONTEXT_RESET_NV (0x92BB): GPU video memory purged";
            break;
#endif
        default:
            info.reason = DeviceLostReason::kContextLost;
            info.message = "OpenGL graphics reset detected";
            break;
        }

        T3D_LOG_ERROR(LOG_TAG_GL4RENDERER,
            "OpenGL4 context reset detected during %s ! status=0x%04X (%s)",
            info.operation.c_str(), static_cast<unsigned int>(status), info.message.c_str());

        reportDeviceLost(info);
        return true;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::checkDeviceLost()
    {
        if (isDeviceLost())
        {
            return T3D_ERR_RENDER_DEVICE_LOST;
        }

        if (!mCapabilities.supportsDeviceLostDetection)
        {
            return T3D_OK;
        }

        // OpenGL API 仅可在当前绑定了 GL 上下文的线程直接调用；多线程下由 RHI 线程每帧 swapBackBuffer 持续检测
        bool hasCurrentContext = false;
#if defined(T3D_OS_WINDOWS)
        hasCurrentContext = (::wglGetCurrentContext() != nullptr);
#elif defined(T3D_OS_LINUX)
        hasCurrentContext = (glXGetCurrentContext() != nullptr);
#endif
        if (hasCurrentContext && checkGraphicsResetStatus("glGetGraphicsResetStatus"))
        {
            return T3D_ERR_RENDER_DEVICE_LOST;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::swapBackBuffer(GL4RenderWindow *renderWindow)
    {
        if (isDeviceLost())
        {
            return T3D_ERR_RENDER_DEVICE_LOST;
        }

        auto lambda = [this](GL4RenderWindowPtr renderWindow)
        {
            if (isDeviceLost())
            {
                return static_cast<TResult>(T3D_ERR_RENDER_DEVICE_LOST);
            }

            TResult ret = T3D_OK;

            do
            {
                // 中间 FBO 保持生效：present 之后的 draw 仍按外部深度画，下一次 present 再拷回
                if (mWindowProxyOwner == renderWindow.get())
                {
                    copyWindowProxy(true);
                }

#if defined(T3D_OS_WINDOWS)
                if (!::SwapBuffers(renderWindow->GLDeviceContext))
                {
                    if (checkGraphicsResetStatus("wglSwapBuffers"))
                    {
                        ret = T3D_ERR_RENDER_DEVICE_LOST;
                    }
                    else
                    {
                        ret = T3D_ERR_GL4_PRESENT;
                        T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "SwapBuffers failed !");
                    }
                    break;
                }
#elif defined(T3D_OS_LINUX)
                glXSwapBuffers(renderWindow->GLDisplay, renderWindow->GLWindow);
#endif
                if (checkGraphicsResetStatus("GL4Context::swapBackBuffer"))
                {
                    ret = T3D_ERR_RENDER_DEVICE_LOST;
                    break;
                }
            } while (false);

            trimStagingPool();
            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, GL4RenderWindowPtr(renderWindow));
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::resizeRenderWindow(GL4RenderWindow *rw, uint32_t w, uint32_t h)
    {
        rw->mWidth = w;
        rw->mHeight = h;

        auto lambda = [this](const GL4RenderWindowPtr &rw, uint32_t w, uint32_t h)
        {
            TResult ret = T3D_OK;

            do
            {
                // 改尺寸后 backbuffer 内容本就失效，中间 FBO 直接按新尺寸重建颜色附件
                if (mWindowProxyOwner == rw.get())
                {
                    ret = ensureWindowProxyColor(w, h, mWindowProxySamples);
                }

                glViewport(0, 0, (GLsizei)w, (GLsizei)h);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::resizeRenderWindow");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, GL4RenderWindowPtr(rw), w, h);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setViewProjectionTransform(const Matrix4 &viewMat, const Matrix4 &projMat, bool projDepthZeroToOne)
    {
        // 当支持 glClipControl 时，GL4 裁剪空间深度为 [0, 1]（origin 保持 GL_LOWER_LEFT）：
        //   - projDepthZeroToOne == true  : projMat 已直接是 [0, 1]（如 Reversed-Z），不乘 gl2dxMat 避免远平面精度损失；
        //   - projDepthZeroToOne == false : projMat 按历史约定是 [-1, 1]，左乘 gl2dxMat 映射到 [0, 1]。
        // 无 glClipControl 时保持原生 [-1, 1]；渲染到 FBO 时仍左乘 flipYMat 与 D3D 纹理朝向对齐。
        static const Matrix4 flipYMat(
            1.0f,  0.0f, 0.0f, 0.0f,
            0.0f, -1.0f, 0.0f, 0.0f,
            0.0f,  0.0f, 1.0f, 0.0f,
            0.0f,  0.0f, 0.0f, 1.0f
            );
        static const Matrix4 gl2dxMat(
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.5f, 0.5f,
            0.0f, 0.0f, 0.0f, 1.0f
            );
        static const Matrix4 dx2glMat(
            1.0f, 0.0f, 0.0f,  0.0f,
            0.0f, 1.0f, 0.0f,  0.0f,
            0.0f, 0.0f, 2.0f, -1.0f,
            0.0f, 0.0f, 0.0f,  1.0f
            );

        mViewMatrix = viewMat;

        Matrix4 depthAdjustedProj;
        if (mClipDepthZeroToOne)
        {
            depthAdjustedProj = projDepthZeroToOne ? projMat : (gl2dxMat * projMat);
        }
        else
        {
            depthAdjustedProj = projDepthZeroToOne ? (dx2glMat * projMat) : projMat;
        }

        if (mRenderingToFBO)
        {
            mProjMatrix = flipYMat * depthAdjustedProj;
            mProjectionFlipped = true;
        }
        else
        {
            mProjMatrix = depthAdjustedProj;
            mProjectionFlipped = false;
        }

        mProjViewMatrix = mProjMatrix * mViewMatrix;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    RHIRenderTargetPtr GL4Context::createRenderWindow(RenderWindow *renderWindow)
    {
        GL4RenderWindowPtr glRenderWindow = GL4RenderWindow::create(renderWindow);

        // 保存主窗口 GL context/DC，供 getNativeContext()/restoreNativeContext() 使用
#if defined(T3D_OS_WINDOWS)
        mSavedGLContext = glRenderWindow->GLContext;
        mSavedGLDC = glRenderWindow->GLDeviceContext;
#elif defined(T3D_OS_LINUX)
        mSavedGLContext = glRenderWindow->GLContext;
        mSavedGLDisplay = glRenderWindow->GLDisplay;
        mSavedGLWindow = glRenderWindow->GLWindow;
#endif

        // GL4RenderWindow::init() 在主线程完成了 GL context 创建和初始化。
        // 当 RHI 线程启用时，需要将 GL context 从主线程转移到 RHI 线程：
        // 1. 主线程 release GL context
        // 2. 设置 RHI 线程初始化回调，在回调中 acquire GL context
        // 这样保证在所有排队的 GL 命令执行之前，RHI 线程已拥有 GL context。
        if (T3D_RHI_THREAD.isRunning())
        {
#if defined(T3D_OS_WINDOWS)
            wglMakeCurrent(nullptr, nullptr);
            T3D_RHI_THREAD.setThreadInitCallback([glRenderWindow]()
            {
                if (!wglMakeCurrent(glRenderWindow->GLDeviceContext, glRenderWindow->GLContext))
                {
                    T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "RHI thread: wglMakeCurrent failed !");
                }
                else
                {
                    T3D_LOG_INFO(LOG_TAG_GL4RENDERER, "RHI thread: GL context acquired successfully.");
                }
            });
#elif defined(T3D_OS_LINUX)
            glXMakeCurrent(glRenderWindow->GLDisplay, None, nullptr);
            T3D_RHI_THREAD.setThreadInitCallback([glRenderWindow]()
            {
                if (!glXMakeCurrent(glRenderWindow->GLDisplay, glRenderWindow->GLWindow, glRenderWindow->GLContext))
                {
                    T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "RHI thread: glXMakeCurrent failed !");
                }
                else
                {
                    T3D_LOG_INFO(LOG_TAG_GL4RENDERER, "RHI thread: GL context acquired successfully.");
                }
            });
#endif
        }

        return glRenderWindow;
    }

    //--------------------------------------------------------------------------

    /// 创建资源前在主线程校验 Usage / CPUAccessMode 组合，以及 UAV 是否落在 D3D11 的 DEFAULT 资源上
    static bool checkCreateUsage(const char *func, const RenderBuffer *buffer, bool checkUAV)
    {
        const Usage usage = buffer->getUsage();
        const uint32_t accessMode = buffer->getCPUAccessMode();

        if (T3D_FAILED(GL4Mapping::checkUsage(usage, accessMode)))
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : invalid usage [%u] / access mode [%u] !",
                func, (uint32_t)usage, accessMode);
            return false;
        }

        if (checkUAV && (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0
            && !GL4Mapping::isDefaultUsage(usage, accessMode))
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : unordered access requires Usage::kStatic !", func);
            return false;
        }

        return true;
    }

    //--------------------------------------------------------------------------

    static bool checkCreateFormat(const char *func, PixelFormat format)
    {
        if (GL4Mapping::getInternalFormat(format) == GL_NONE)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : unsupported pixel format [%u] !", func, (uint32_t)format);
            return false;
        }
        return true;
    }

    //--------------------------------------------------------------------------

    /// 整数纹理配线性过滤是不完整纹理，没绑 sampler 时 texelFetch 也读不到数据。
    /// 改成 GL_NEAREST 后只有 base level 参与完整性判断，texelFetch 只能读 mip 0
    static void applyIntegerFormatFilter(GLenum target, PixelFormat format)
    {
        if (PixelFormatUtil::isIntegerFormat(format))
        {
            glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        }
    }

    //--------------------------------------------------------------------------

    /// D3D11 由 RTV 格式决定是否做 sRGB 编码，GL 由 GL_FRAMEBUFFER_SRGB 开关，它对非 sRGB 附件没有影响，
    /// 所以绘制 FBO 非 0 时一律打开，blit 也就和 D3D11 一样读 sRGB 源时解码、写 sRGB 目标时编码。
    /// 默认帧缓冲关掉：窗口按 UNORM 呈现，部分驱动（NVIDIA）的默认帧缓冲开着它也会编码。
    /// 每次改动绘制 FBO 后都要调用
    static void syncFramebufferSRGB()
    {
        GLint drawFBO = 0;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFBO);
        if (drawFBO != 0)
        {
            glEnable(GL_FRAMEBUFFER_SRGB);
        }
        else
        {
            glDisable(GL_FRAMEBUFFER_SRGB);
        }
    }

    //--------------------------------------------------------------------------

    static bool isCompressedInternalFormat(GLenum internalFmt)
    {
        switch (internalFmt)
        {
        case GL_COMPRESSED_RGBA_S3TC_DXT1_EXT:
        case GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT:
        case GL_COMPRESSED_RGBA_S3TC_DXT3_EXT:
        case GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT:
        case GL_COMPRESSED_RGBA_S3TC_DXT5_EXT:
        case GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT:
        case GL_COMPRESSED_RED_RGTC1:
        case GL_COMPRESSED_SIGNED_RED_RGTC1:
        case GL_COMPRESSED_RG_RGTC2:
        case GL_COMPRESSED_SIGNED_RG_RGTC2:
        case GL_COMPRESSED_RGB_BPTC_UNSIGNED_FLOAT_ARB:
        case GL_COMPRESSED_RGB_BPTC_SIGNED_FLOAT_ARB:
        case GL_COMPRESSED_RGBA_BPTC_UNORM_ARB:
        case GL_COMPRESSED_SRGB_ALPHA_BPTC_UNORM_ARB:
            return true;
        default:
            return false;
        }
    }

    static bool isIntegerInternalFormat(GLenum internalFmt)
    {
        switch (internalFmt)
        {
        case GL_R8UI: case GL_R8I:
        case GL_RG8UI: case GL_RG8I:
        case GL_RGBA8UI: case GL_RGBA8I:
        case GL_R16UI: case GL_R16I:
        case GL_RG16UI: case GL_RG16I:
        case GL_RGBA16UI: case GL_RGBA16I:
        case GL_R32UI: case GL_R32I:
        case GL_RG32UI: case GL_RG32I:
        case GL_RGBA32UI: case GL_RGBA32I:
            return true;
        default:
            return false;
        }
    }

    //--------------------------------------------------------------------------

    /// 块压缩纹理没有 pixelFormat / pixelType，也不能 glGenerateMipmap：先 glTexStorage 分配整条 mip 链，
    /// 再逐个子资源 glCompressedTexSubImage 上传。数据布局与其他路径一致（layer 在外、mip 在内）；
    /// 数据只够每层 mip 0 时只上传 mip 0 并把 MAX_LEVEL 限制为 0。
    /// target 只能是 GL_TEXTURE_2D / 2D_ARRAY / CUBE_MAP / CUBE_MAP_ARRAY，cubemap 的 layers 为面数
    static void uploadCompressedTexture(GLenum target, PixelFormat format, GLenum internalFmt,
        uint32_t width, uint32_t height, uint32_t mipLevels, uint32_t layers, const uint8_t *data, size_t dataSize)
    {
        if (target == GL_TEXTURE_2D || target == GL_TEXTURE_CUBE_MAP)
        {
            glTexStorage2D(target, mipLevels, internalFmt, width, height);
        }
        else
        {
            glTexStorage3D(target, mipLevels, internalFmt, width, height, layers);
        }

        const size_t fullSize = PixelFormatUtil::getMipChainSize(format, width, height, 1, mipLevels) * layers;
        const size_t mip0Size = PixelFormatUtil::getSliceSize(format, width, height);
        uint32_t uploadLevels = 0;
        if (data != nullptr)
        {
            if (dataSize >= fullSize)
            {
                uploadLevels = mipLevels;
            }
            else if (dataSize >= mip0Size * layers)
            {
                uploadLevels = 1;
            }
            else
            {
                T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "uploadCompressedTexture : data size [%zu] is less than "
                    "mip 0 of all layers [%zu], initial data is ignored !", dataSize, mip0Size * layers);
            }
        }

        size_t offset = 0;
        for (uint32_t layer = 0; layer < layers && uploadLevels > 0; ++layer)
        {
            for (uint32_t level = 0; level < uploadLevels; ++level)
            {
                const uint32_t mipW = std::max<uint32_t>(1, width >> level);
                const uint32_t mipH = std::max<uint32_t>(1, height >> level);
                const GLsizei levelSize = static_cast<GLsizei>(PixelFormatUtil::getSliceSize(format, mipW, mipH));
                if (target == GL_TEXTURE_2D)
                {
                    glCompressedTexSubImage2D(GL_TEXTURE_2D, level, 0, 0, mipW, mipH,
                        internalFmt, levelSize, data + offset);
                }
                else if (target == GL_TEXTURE_CUBE_MAP)
                {
                    glCompressedTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + layer, level, 0, 0, mipW, mipH,
                        internalFmt, levelSize, data + offset);
                }
                else
                {
                    glCompressedTexSubImage3D(target, level, 0, 0, layer, mipW, mipH, 1,
                        internalFmt, levelSize, data + offset);
                }
                offset += levelSize;
            }
        }

        const uint32_t validLevels = (uploadLevels == 1) ? 1u : mipLevels;
        glTexParameteri(target, GL_TEXTURE_BASE_LEVEL, 0);
        glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(validLevels - 1));
        glTexParameteri(target, GL_TEXTURE_MIN_FILTER, validLevels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    }

    //--------------------------------------------------------------------------

    /// 不支持时拒绝而不是降级，与 D3D11 一致
    static bool checkCreateSamples(const char *func, const GL4ContextBase *ctx, PixelFormat format,
        uint32_t sampleCount, bool isArray)
    {
        if (sampleCount <= 1)
        {
            return true;
        }

        const uint32_t maxSamples = ctx->getMaxTextureSamples(format, isArray);
        if (sampleCount > maxSamples)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : format [%u] supports at most %u samples, requested %u !",
                func, (uint32_t)format, maxSamples, sampleCount);
            return false;
        }
        return true;
    }

    //--------------------------------------------------------------------------

    /// GL 允许 0 字节的 glBufferData，但 D3D11 的 CreateBuffer 会失败，两边统一拒绝
    static bool checkCreateBufferSize(const char *func, size_t bytes)
    {
        if (bytes == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : buffer size must not be zero !", func);
            return false;
        }
        return true;
    }

    //--------------------------------------------------------------------------

    /// 为当前绑定到 target 的纹理分配不可变存储，2D / Cube 用 glTexStorage2D，数组用 glTexStorage3D
    static void allocTextureStorage(GLenum target, uint32_t mipLevels, GLenum internalFmt, uint32_t width, uint32_t height, uint32_t layers)
    {
        if (target == GL_TEXTURE_2D_ARRAY || target == GL_TEXTURE_CUBE_MAP_ARRAY)
        {
            glTexStorage3D(target, mipLevels, internalFmt, width, height, layers);
        }
        else
        {
            glTexStorage2D(target, mipLevels, internalFmt, width, height);
        }
    }

    //--------------------------------------------------------------------------

    /**
     * \brief 把渲染纹理按子资源挂到当前绑定 FBO 的 attachment 上，pb 为空时卸掉该 attachment
     * \remarks GL 只能挂单层（glFramebufferTexture2D / glFramebufferTextureLayer）或全部层
     *          （glFramebufferTexture，分层渲染），选中部分多层时退化为全部层并打 warning
     */
    static bool attachRenderTexture(GLenum attachment, const GL4PixelBuffer2D *pb, const TextureSubresource &sub, const char *func)
    {
        if (pb == nullptr || pb->GLTexture == 0)
        {
            glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_2D, 0, 0);
            return true;
        }

        if (pb->GLTarget == GL_TEXTURE_2D_MULTISAMPLE)
        {
            if (!sub.isDefault())
            {
                T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "%s : MSAA render texture has no subresources, ignore it !", func);
            }
            glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_2D_MULTISAMPLE, pb->GLTexture, 0);
            return true;
        }

        TextureSubresource r;
        if (!sub.resolve(pb->GLMipLevels, pb->GLLayers, r))
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : subresource [mip %u, slice %u x %u] is out of range [%u mips, %u slices] !",
                func, sub.mipLevel, sub.firstSlice, sub.sliceCount, pb->GLMipLevels, pb->GLLayers);
            return false;
        }

        const GLint level = static_cast<GLint>(r.mipLevel);
        if (pb->GLTarget == GL_TEXTURE_2D)
        {
            glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_2D, pb->GLTexture, level);
        }
        else if (r.sliceCount == 1)
        {
            if (pb->GLTarget == GL_TEXTURE_CUBE_MAP)
            {
                // GL 4.5 之前 glFramebufferTextureLayer 不接受 Cube，单面用面 target 挂
                glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_CUBE_MAP_POSITIVE_X + r.firstSlice,
                    pb->GLTexture, level);
            }
            else
            {
                glFramebufferTextureLayer(GL_FRAMEBUFFER, attachment, pb->GLTexture, level, static_cast<GLint>(r.firstSlice));
            }
        }
        else
        {
            if (r.firstSlice != 0 || r.sliceCount != pb->GLLayers)
            {
                T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "%s : GL can only render to one layer or all layers, "
                    "slice range [%u x %u] falls back to all %u layers !", func, r.firstSlice, r.sliceCount, pb->GLLayers);
            }
            glFramebufferTexture(GL_FRAMEBUFFER, attachment, pb->GLTexture, level);
        }
        return true;
    }

    //--------------------------------------------------------------------------

    static void drainGLErrors()
    {
        while (glGetError() != GL_NO_ERROR)
        {
        }
    }

    static GLenum collectGLError()
    {
        GLenum firstErr = GL_NO_ERROR;
        GLenum err = GL_NO_ERROR;
        while ((err = glGetError()) != GL_NO_ERROR)
        {
            if (firstErr == GL_NO_ERROR)
            {
                firstErr = err;
            }
        }
        return firstErr;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer2DPtr GL4Context::createRenderTexture(PixelBuffer2D *buffer)
    {
        const auto &desc = buffer->getDescriptor();
        if (desc.width == 0 || desc.height == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "createRenderTexture : invalid size [%u x %u] !", desc.width, desc.height);
            return nullptr;
        }

        // RT 自身的 MSAA / 深度 + UAV 组合在 buildRenderTextureResources 里按 D3D11 打 warning 后忽略
        if (!checkCreateFormat("createRenderTexture", desc.format)
            || !checkCreateUsage("createRenderTexture", buffer, false)
            || !checkCreateSamples("createRenderTexture", this, desc.format, desc.sampleDesc.Count, false)
            || !mCapabilities.checkRenderTextureFormat(LOG_TAG_GL4RENDERER, "createRenderTexture", desc.format,
                desc.sampleDesc.Count, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0)
            || !mCapabilities.checkRenderTextureLayout(LOG_TAG_GL4RENDERER, "createRenderTexture", desc, buffer->getGPUAccess()))
        {
            return nullptr;
        }

        GL4PixelBuffer2DPtr glPixelBuffer = GL4PixelBuffer2D::create();
        glPixelBuffer->setCreationState(RHIResource::CreationState::kPending);

        const PixelBuffer2DDesc descSnapshot = desc;
        const uint32_t gpuAccess = buffer->getGPUAccess();
        const String debugName = buffer->getDebugName();

        auto lambda = [this](const PixelBuffer2DDesc &targetDesc, uint32_t gpuAccess,
            const String &debugName, const GL4PixelBuffer2DPtr &glPixelBuffer)
        {
            TResult ret = buildRenderTextureResources(targetDesc, gpuAccess, glPixelBuffer.get());
            if (T3D_SUCCEEDED(ret))
            {
                glPixelBuffer->setCreationState(RHIResource::CreationState::kReady, T3D_OK);
            }
            else
            {
                reportResourceCreationFailure(glPixelBuffer.get(), ret, debugName,
                    "GL4 createRenderTexture failed on RHI execution");
            }
            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, descSnapshot, gpuAccess, debugName, glPixelBuffer);
        if (T3D_FAILED(ret) || glPixelBuffer->isFailed())
        {
            glPixelBuffer = nullptr;
        }

        return glPixelBuffer;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setRenderTarget(RenderTarget *renderTarget)
    {
        if (renderTarget == nullptr)
        {
            return resetRenderTarget();
        }

        const bool isWindow = (renderTarget->getType() == RenderTarget::Type::E_RT_WINDOW);
        const bool useWindowProxy = isWindow && renderTarget->getDepthStencil() != nullptr;

        TResult ret = mCapabilities.checkRenderTarget(LOG_TAG_GL4RENDERER, "setRenderTarget", renderTarget);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        if (useWindowProxy)
        {
            ret = checkWindowDepthStencil(renderTarget);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        uint32_t windowWidth = 0, windowHeight = 0;
        if (isWindow)
        {
            windowWidth = renderTarget->getRenderWindow()->getDescriptor().Width;
            windowHeight = renderTarget->getRenderWindow()->getDescriptor().Height;
        }

        // 子资源在入队时拷贝，调用方之后改 RenderTarget 上的子资源不会影响这次绑定
        const uint32_t numColorRTs = std::min<uint32_t>(renderTarget->getNumOfRenderTextures(), T3D_MAX_RENDER_TARGET);
        TextureSubresources colorSubs(numColorRTs);
        for (uint32_t i = 0; i < numColorRTs; ++i)
        {
            colorSubs[i] = renderTarget->getColorSubresource(i);
        }
        const TextureSubresource depthSub = renderTarget->getDepthStencilSubresource();
        const uint32_t depthReadOnly = renderTarget->getDepthStencilReadOnly();

        auto lambda = [this](RenderTargetPtr renderTarget, uint32_t windowWidth, uint32_t windowHeight,
            const TextureSubresources &colorSubs, const TextureSubresource &depthSub, uint32_t depthReadOnly)
        {
            TResult ret = T3D_OK;

            do
            {
                // 入口处清空残留 GL error
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "setRenderTarget: ENTRY (stale error from outside)");

                mDepthStencilReadOnly = depthReadOnly;
                applyDepthStencilWriteMasks();
                dropConflictingPSUAVs(RHICapabilities::getColorOutputCount(renderTarget.get()));

                for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    mBoundColorBuffers[i] = nullptr;
                }
                mBoundColorBufferCount = 0;

                const bool isWindow = (renderTarget->getType() == RenderTarget::Type::E_RT_WINDOW);
                if (!isWindow || renderTarget->getDepthStencil() == nullptr)
                {
                    releaseWindowProxy();
                }

                switch (renderTarget->getType())
                {
                case RenderTarget::Type::E_RT_WINDOW:
                    {
                        if (renderTarget->getDepthStencil() == nullptr)
                        {
                            glBindFramebuffer(GL_FRAMEBUFFER, 0);
                            break;
                        }

                        GL4RenderWindow *glWindow = static_cast<GL4RenderWindow *>(
                            renderTarget->getRenderWindow()->getRHIRenderWindow());
                        GL4PixelBuffer2D *glDS = static_cast<GL4PixelBuffer2D *>(
                            renderTarget->getDepthStencil()->getPixelBuffer()->getRHIResource().get());
                        if (glDS == nullptr || glDS->GLTexture == 0)
                        {
                            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "setRenderTarget : depth stencil of window target has no GL texture !");
                            releaseWindowProxy();
                            glBindFramebuffer(GL_FRAMEBUFFER, 0);
                            ret = T3D_ERR_INVALID_POINTER;
                            break;
                        }

                        ret = bindWindowProxy(glWindow, windowWidth, windowHeight, glDS);
                    }
                    break;
                case RenderTarget::Type::E_RT_TEXTURE:
                    {
                        if (renderTarget->getNumOfRenderTextures() > 0)
                        {
                            GL4PixelBuffer2D *glPB = static_cast<GL4PixelBuffer2D*>(
                                renderTarget->getRenderTexture()->getPixelBuffer()->getRHIResource().get());
                            if (glPB != nullptr && glPB->GLFBO != 0)
                            {
                                glBindFramebuffer(GL_FRAMEBUFFER, glPB->GLFBO);
                                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "setRenderTarget: glBindFramebuffer(color FBO)");

                                // FBO 随颜色纹理复用，attachment 0 每次按本次的子资源重挂
                                attachRenderTexture(GL_COLOR_ATTACHMENT0, glPB, colorSubs[0], "setRenderTarget");

                                if (renderTarget->getDepthStencil() != nullptr)
                                {
                                    GL4PixelBuffer2D *glDS = static_cast<GL4PixelBuffer2D*>(
                                        renderTarget->getDepthStencil()->getPixelBuffer()->getRHIResource().get());
                                    if (glDS != nullptr)
                                    {
                                        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                            GL_TEXTURE_2D, 0, 0);
                                        GLenum dsAttachment = glDS->GLHasStencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
                                        attachRenderTexture(dsAttachment, glDS, depthSub, "setRenderTarget");
                                        GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "setRenderTarget: attach depth texture");
                                    }
                                }
                                else
                                {
                                    // FBO 随颜色纹理复用，必须卸掉上次挂的外部深度，与 D3D11 不绑 DSV 一致
                                    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                        GL_TEXTURE_2D, 0, 0);
                                    GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "setRenderTarget: detach depth stencil");
                                }

                                const uint32_t numRT = renderTarget->getNumOfRenderTextures();
                                const uint32_t activeRTs = std::min<uint32_t>(numRT, T3D_MAX_RENDER_TARGET);
                                GLenum drawBuffers[T3D_MAX_RENDER_TARGET] = {};
                                mBoundColorBuffers[0] = glPB;
                                for (uint32_t i = 0; i < activeRTs; ++i)
                                {
                                    drawBuffers[i] = GL_COLOR_ATTACHMENT0 + i;
                                    if (i > 0)
                                    {
                                        GL4PixelBuffer2D *pb = static_cast<GL4PixelBuffer2D*>(
                                            renderTarget->getRenderTexture(i)->getPixelBuffer()->getRHIResource().get());
                                        mBoundColorBuffers[i] = pb;
                                        if (pb != nullptr)
                                        {
                                            attachRenderTexture(GL_COLOR_ATTACHMENT0 + i, pb, colorSubs[i], "setRenderTarget");
                                        }
                                    }
                                }
                                mBoundColorBufferCount = activeRTs;

                                for (uint32_t i = activeRTs; i < glPB->GLAttachedColorCount && i < T3D_MAX_RENDER_TARGET; ++i)
                                {
                                    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + i,
                                        GL_TEXTURE_2D, 0, 0);
                                }
                                glPB->GLAttachedColorCount = activeRTs;

                                glDrawBuffers(static_cast<GLsizei>(activeRTs), drawBuffers);
                            }
                        }
                        else if (renderTarget->getDepthStencil() != nullptr)
                        {
                            GL4PixelBuffer2D *glDS = static_cast<GL4PixelBuffer2D*>(
                                renderTarget->getDepthStencil()->getPixelBuffer()->getRHIResource().get());
                            if (glDS != nullptr)
                            {
                                if (mDepthOnlyFBO == 0)
                                {
                                    glGenFramebuffers(1, &mDepthOnlyFBO);
                                }

                                glBindFramebuffer(GL_FRAMEBUFFER, mDepthOnlyFBO);
                                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                    GL_TEXTURE_2D, 0, 0);
                                GLenum dsAttachment = glDS->GLHasStencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
                                attachRenderTexture(dsAttachment, glDS, depthSub, "setRenderTarget");
                                glDrawBuffer(GL_NONE);
                                glReadBuffer(GL_NONE);
                                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "setRenderTarget: depth-only FBO");
                            }
                        }
                    }
                    break;
                default:
                    T3D_ASSERT(false);
                    break;
                }

                syncFramebufferSRGB();
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::setRenderTarget");
            } while (false);

            return ret;
        };

        ret = ENQUEUE_UNIQUE_COMMAND(lambda, RenderTargetPtr(renderTarget), windowWidth, windowHeight, colorSubs, depthSub,
            depthReadOnly);

        if (T3D_SUCCEEDED(ret))
        {
            mCurrentRenderTarget = renderTarget;
            // 中间 FBO 与纹理目标一样按上原点布局，投影同样要翻转 Y，外部深度才能与纹理目标共用
            mRenderingToFBO = !isWindow || useWindowProxy;
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::checkWindowDepthStencil(RenderTarget *renderTarget) const
    {
        GL4RenderWindow *glWindow = static_cast<GL4RenderWindow *>(
            renderTarget->getRenderWindow()->getRHIRenderWindow());
        RenderTexturePtr depthStencil = renderTarget->getDepthStencil();
        PixelBuffer2D *pixelBuffer = static_cast<PixelBuffer2D *>(depthStencil->getPixelBuffer());
        if (glWindow == nullptr || pixelBuffer == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "setRenderTarget : window target or its depth stencil has no resource !");
            return T3D_ERR_INVALID_POINTER;
        }

        const auto &dsDesc = pixelBuffer->getDescriptor();
        const auto &wndDesc = renderTarget->getRenderWindow()->getDescriptor();

        if (!GL4Mapping::isDepthFormat(dsDesc.format))
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "setRenderTarget : depth stencil of window target is not a depth format !");
            return T3D_ERR_INVALID_PARAM;
        }

        // 与 D3D11 一样，深度的采样数必须与窗口一致
        const uint32_t dsSamples = std::max<uint32_t>(dsDesc.sampleDesc.Count, 1);
        if (dsSamples != glWindow->mMSAACount)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER,
                "setRenderTarget : depth stencil sample count %u does not match window %u !",
                dsSamples, glWindow->mMSAACount);
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t wndWidth = static_cast<uint32_t>(wndDesc.Width);
        const uint32_t wndHeight = static_cast<uint32_t>(wndDesc.Height);
        if (dsDesc.width < wndWidth || dsDesc.height < wndHeight)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER,
                "setRenderTarget : depth stencil [%u x %u] is smaller than window [%u x %u] !",
                dsDesc.width, dsDesc.height, wndWidth, wndHeight);
            return T3D_ERR_INVALID_PARAM;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::ensureWindowProxyColor(uint32_t width, uint32_t height, uint32_t samples)
    {
        if (mWindowProxyFBO == 0)
        {
            glGenFramebuffers(1, &mWindowProxyFBO);
        }

        if (mWindowProxyColor == 0 || mWindowProxyWidth != width || mWindowProxyHeight != height
            || mWindowProxySamples != samples)
        {
            const GLsizei w = static_cast<GLsizei>(width);
            const GLsizei h = static_cast<GLsizei>(height);

            GL_SAFE_DELETE_TEXTURE(mWindowProxyColor);
            GL_SAFE_DELETE_TEXTURE(mWindowProxyResolveTex);
            GL_SAFE_DELETE_FBO(mWindowProxyResolveFBO);

            const GLenum colorTarget = (samples > 1) ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D;
            glGenTextures(1, &mWindowProxyColor);
            glBindTexture(colorTarget, mWindowProxyColor);
            if (samples > 1)
            {
                glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, static_cast<GLsizei>(samples), GL_RGBA8, w, h, GL_TRUE);
            }
            else
            {
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
            }
            glBindTexture(colorTarget, 0);

            glBindFramebuffer(GL_FRAMEBUFFER, mWindowProxyFBO);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, colorTarget, mWindowProxyColor, 0);
            glDrawBuffer(GL_COLOR_ATTACHMENT0);
            glReadBuffer(GL_COLOR_ATTACHMENT0);

            if (samples > 1)
            {
                glGenTextures(1, &mWindowProxyResolveTex);
                glBindTexture(GL_TEXTURE_2D, mWindowProxyResolveTex);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
                glBindTexture(GL_TEXTURE_2D, 0);

                glGenFramebuffers(1, &mWindowProxyResolveFBO);
                glBindFramebuffer(GL_FRAMEBUFFER, mWindowProxyResolveFBO);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mWindowProxyResolveTex, 0);
                glDrawBuffer(GL_COLOR_ATTACHMENT0);
                glReadBuffer(GL_COLOR_ATTACHMENT0);
            }

            mWindowProxyWidth = width;
            mWindowProxyHeight = height;
            mWindowProxySamples = samples;
        }

        glBindFramebuffer(GL_FRAMEBUFFER, mWindowProxyFBO);

        GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::ensureWindowProxyColor");
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::bindWindowProxy(GL4RenderWindow *window, uint32_t width, uint32_t height, GL4PixelBuffer2D *depth)
    {
        if (mWindowProxyOwner != window)
        {
            releaseWindowProxy();
        }

        TResult ret = ensureWindowProxyColor(width, height, std::max<uint32_t>(window->mMSAACount, 1));
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
        const GLenum dsTarget = (depth->GLMSAACount > 1) ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D;
        const GLenum dsAttachment = depth->GLHasStencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
        glFramebufferTexture2D(GL_FRAMEBUFFER, dsAttachment, dsTarget, depth->GLTexture, 0);

        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "Window proxy FBO is not complete ! status=0x%04X", status);
            releaseWindowProxy();
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            return T3D_ERR_GL4_CREATE_FBO;
        }

        // 同一窗口连续绑定时中间 FBO 里已经是最新内容，不再拷入
        if (mWindowProxyOwner != window)
        {
            mWindowProxyOwner = window;
            copyWindowProxy(false);
        }

        GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::bindWindowProxy");
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void GL4Context::copyWindowProxy(bool toWindow)
    {
        // glBlitFramebuffer 受 scissor 约束，整张拷贝前要关掉
        const GLboolean scissorEnabled = glIsEnabled(GL_SCISSOR_TEST);
        if (scissorEnabled)
        {
            glDisable(GL_SCISSOR_TEST);
        }

        GLint prevReadFBO = 0, prevDrawFBO = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevReadFBO);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDrawFBO);

        const GLint w = static_cast<GLint>(mWindowProxyWidth);
        const GLint h = static_cast<GLint>(mWindowProxyHeight);

        auto blit = [w, h](GLuint readFBO, GLuint drawFBO, bool flipY)
        {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, readFBO);
            glReadBuffer(readFBO == 0 ? GL_BACK : GL_COLOR_ATTACHMENT0);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFBO);
            glDrawBuffer(drawFBO == 0 ? GL_BACK : GL_COLOR_ATTACHMENT0);
            syncFramebufferSRGB();
            glBlitFramebuffer(0, 0, w, h, 0, flipY ? h : 0, w, flipY ? 0 : h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        };

        // 中间 FBO 是上原点布局，backbuffer 是下原点布局。
        // MSAA 读源只能同矩形 resolve，翻转放在单采样中转纹理那一步；单采样源写 MSAA 目标时每个样本取同一值
        const GLuint from = toWindow ? mWindowProxyFBO : 0;
        const GLuint to = toWindow ? 0 : mWindowProxyFBO;
        if (mWindowProxySamples > 1)
        {
            blit(from, mWindowProxyResolveFBO, false);
            blit(mWindowProxyResolveFBO, to, true);
        }
        else
        {
            blit(from, to, true);
        }

        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prevReadFBO));
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDrawFBO));
        syncFramebufferSRGB();

        if (scissorEnabled)
        {
            glEnable(GL_SCISSOR_TEST);
        }

        GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::copyWindowProxy");
    }

    //--------------------------------------------------------------------------

    void GL4Context::releaseWindowProxy()
    {
        if (mWindowProxyOwner == nullptr)
        {
            return;
        }

        copyWindowProxy(true);
        mWindowProxyOwner = nullptr;

        // 摘掉外部深度，避免中间 FBO 一直引用已不再使用的深度纹理
        GLint prevFBO = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFBO);
        glBindFramebuffer(GL_FRAMEBUFFER, mWindowProxyFBO);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevFBO));
    }

    //--------------------------------------------------------------------------

    void GL4Context::redirectToWindowProxy(BlitEndpoint &ep) const
    {
        if (!ep.isWindow || ep.window == nullptr || ep.window != mWindowProxyOwner)
        {
            return;
        }

        ep.fbo = mWindowProxyFBO;
        ep.texture = mWindowProxyColor;
        ep.target = (mWindowProxySamples > 1) ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D;
        ep.internalFormat = GL_RGBA8;
        ep.resolveFbo = mWindowProxyResolveFBO;
        ep.resolveTex = mWindowProxyResolveTex;
        ep.width = mWindowProxyWidth;
        ep.height = mWindowProxyHeight;
        ep.sampleCount = mWindowProxySamples;
        ep.isWindow = false;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::resetRenderTarget()
    {
        mCurrentRenderTarget = nullptr;
        mRenderingToFBO = false;

        auto lambda = [this]()
        {
            TResult ret = T3D_OK;

            do
            {
                releaseWindowProxy();
                for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    mBoundColorBuffers[i] = nullptr;
                }
                mBoundColorBufferCount = 0;
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                syncFramebufferSRGB();
                mDepthStencilReadOnly = kDepthStencilWritable;
                applyDepthStencilWriteMasks();
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda);
    }

    //--------------------------------------------------------------------------

    void GL4Context::applyDepthStencilWriteMasks()
    {
        // 只读的部分覆盖状态里的写掩码；切回可写目标时恢复状态要求的值
        glDepthMask((mDepthStencilReadOnly & kReadOnlyDepth) != 0 ? GL_FALSE : mStateDepthWrite);
        glStencilMask((mDepthStencilReadOnly & kReadOnlyStencil) != 0 ? 0u : mStateStencilWriteMask);
    }

    //--------------------------------------------------------------------------

    void GL4Context::releaseRenderTextureResources(GL4PixelBuffer2D *pb)
    {
        if (pb == nullptr)
        {
            return;
        }

        for (uint32_t i = 0; i < mBoundColorBufferCount; ++i)
        {
            if (mBoundColorBuffers[i] == pb)
            {
                mBoundColorBuffers[i] = nullptr;
            }
        }

        for (auto &item : pb->GLViews)
        {
            GL_SAFE_DELETE_TEXTURE(item.second);
        }
        pb->GLViews.clear();
        GL_SAFE_DELETE_FBO(pb->GLResolveFBO);
        GL_SAFE_DELETE_TEXTURE(pb->GLResolveTex);
        GL_SAFE_DELETE_FBO(pb->GLFBO);
        GL_SAFE_DELETE_TEXTURE(pb->GLTexture);
        pb->GLMSAACount = 1;
        pb->GLWidth = 0;
        pb->GLHeight = 0;
        pb->ResolveDirty = false;
        pb->GLHasStencil = false;
        pb->GLAttachedColorCount = 1;
        pb->GLMipLevels = 1;
        pb->GLLayers = 1;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::buildRenderTextureResources(const PixelBuffer2DDesc &desc, uint32_t gpuAccess, GL4PixelBuffer2D *glPixelBuffer)
    {
        TResult ret = T3D_OK;

        do
        {
            drainGLErrors();

            bool isColorRT = !GL4Mapping::isDepthFormat(desc.format);

            uint32_t msaaCount = desc.sampleDesc.Count;
            if (msaaCount < 1) msaaCount = 1;
            if (!checkCreateSamples("buildRenderTextureResources", this, desc.format, msaaCount, false))
            {
                ret = T3D_ERR_INVALID_PARAM;
                break;
            }
            glPixelBuffer->GLMSAACount = msaaCount;

            const uint32_t width = desc.width;
            const uint32_t height = desc.height;
            const GLenum internalFmt = GL4Mapping::getInternalFormat(desc.format);
            const GLenum pixelFmt = GL4Mapping::get(desc.format);
            const GLenum pixelType = GL4Mapping::getPixelType(desc.format);
            const bool hasStencil = GL4Mapping::hasStencil(desc.format);
            const uint32_t mipLevels = desc.mipmaps == 0 ? 1 : desc.mipmaps;
            const uint32_t layers = desc.arraySize == 0 ? 1 : desc.arraySize;
            GLenum texTarget = GL_TEXTURE_2D;
            if (msaaCount > 1)
            {
                texTarget = GL_TEXTURE_2D_MULTISAMPLE;
            }
            else if (desc.cubemap)
            {
                texTarget = (layers == PixelBufferCubemap::FACE_COUNT) ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_CUBE_MAP_ARRAY;
            }
            else if (layers > 1)
            {
                texTarget = GL_TEXTURE_2D_ARRAY;
            }
            // 数组 / Cube / 多 mip 要不可变存储：glTextureView 只认不可变存储，mip 链也一次分配完整
            const bool isLayered = (texTarget != GL_TEXTURE_2D && texTarget != GL_TEXTURE_2D_MULTISAMPLE);
            const bool useStorage = isLayered || mipLevels > 1;

            glPixelBuffer->GLInternalFormat = internalFmt;
            glPixelBuffer->GLTarget = texTarget;
            glPixelBuffer->GLHasStencil = hasStencil;
            glPixelBuffer->GLAttachedColorCount = 1;
            glPixelBuffer->GLWidth = width;
            glPixelBuffer->GLHeight = height;
            glPixelBuffer->ResolveDirty = false;
            glPixelBuffer->GLMipLevels = mipLevels;
            glPixelBuffer->GLLayers = layers;

            bool wantsUAV = (gpuAccess & kGPUUnorderedAccess) != 0;
            if (wantsUAV && (!isColorRT || msaaCount > 1))
            {
                T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "%s render texture cannot have "
                    "unordered access, ignore kGPUUnorderedAccess !", isColorRT ? "MSAA" : "Depth");
                wantsUAV = false;
            }

            if (isColorRT)
            {
                if (msaaCount > 1)
                {
                    glGenTextures(1, &glPixelBuffer->GLTexture);
                    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, glPixelBuffer->GLTexture);
                    glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, msaaCount,
                        internalFmt, width, height, GL_TRUE);
                    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, 0);

                    glGenFramebuffers(1, &glPixelBuffer->GLFBO);
                    glBindFramebuffer(GL_FRAMEBUFFER, glPixelBuffer->GLFBO);
                    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                        GL_TEXTURE_2D_MULTISAMPLE, glPixelBuffer->GLTexture, 0);

                    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                    {
                        T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "MSAA color render texture FBO is not complete !");
                        ret = T3D_ERR_GL4_CREATE_FBO;
                    }

                    glBindFramebuffer(GL_FRAMEBUFFER, 0);

                    glGenTextures(1, &glPixelBuffer->GLResolveTex);
                    glBindTexture(GL_TEXTURE_2D, glPixelBuffer->GLResolveTex);
                    glTexImage2D(GL_TEXTURE_2D, 0, internalFmt,
                        width, height, 0, pixelFmt, pixelType, nullptr);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                    // RT 只有 mip 0，不封顶的话 MIPMAP 类过滤会因 mip 链不完整恒采到黑
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                    applyIntegerFormatFilter(GL_TEXTURE_2D, desc.format);
                    glBindTexture(GL_TEXTURE_2D, 0);

                    glGenFramebuffers(1, &glPixelBuffer->GLResolveFBO);
                    glBindFramebuffer(GL_FRAMEBUFFER, glPixelBuffer->GLResolveFBO);
                    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                        GL_TEXTURE_2D, glPixelBuffer->GLResolveTex, 0);

                    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                    {
                        T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "MSAA resolve FBO is not complete !");
                        ret = T3D_ERR_GL4_CREATE_FBO;
                    }

                    glBindFramebuffer(GL_FRAMEBUFFER, 0);

                    T3D_LOG_INFO(LOG_TAG_GL4RENDERER, "Created MSAA render texture: %ux%u, %dx MSAA", width, height, msaaCount);
                }
                else
                {
                    glGenTextures(1, &glPixelBuffer->GLTexture);
                    glBindTexture(texTarget, glPixelBuffer->GLTexture);
                    if (wantsUAV || useStorage)
                    {
                        // 与 createPixelBuffer2D 的 UAV 分支一致，用不可变存储供 glBindImageTexture / glTextureView 使用
                        allocTextureStorage(texTarget, mipLevels, internalFmt, width, height, layers);
                    }
                    else
                    {
                        glTexImage2D(GL_TEXTURE_2D, 0, internalFmt,
                            width, height, 0, pixelFmt, pixelType, nullptr);
                    }
                    glTexParameteri(texTarget, GL_TEXTURE_MIN_FILTER, mipLevels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
                    glTexParameteri(texTarget, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                    // 封顶到实际 mip 数，否则 MIPMAP 类过滤会因 mip 链不完整恒采到黑
                    glTexParameteri(texTarget, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(mipLevels - 1));
                    glTexParameteri(texTarget, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                    glTexParameteri(texTarget, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                    glTexParameteri(texTarget, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
                    applyIntegerFormatFilter(texTarget, desc.format);
                    glBindTexture(texTarget, 0);

                    glGenFramebuffers(1, &glPixelBuffer->GLFBO);
                    glBindFramebuffer(GL_FRAMEBUFFER, glPixelBuffer->GLFBO);
                    attachRenderTexture(GL_COLOR_ATTACHMENT0, glPixelBuffer, TextureSubresource(), "buildRenderTextureResources");

                    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                    {
                        T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "Color render texture FBO is not complete !");
                        ret = T3D_ERR_GL4_CREATE_FBO;
                    }

                    glBindFramebuffer(GL_FRAMEBUFFER, 0);
                }
            }
            else
            {
                GLenum texFormat = hasStencil ? GL_DEPTH_STENCIL : GL_DEPTH_COMPONENT;

                glGenTextures(1, &glPixelBuffer->GLTexture);
                glBindTexture(texTarget, glPixelBuffer->GLTexture);

                if (msaaCount > 1)
                {
                    glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, msaaCount,
                        internalFmt, width, height, GL_TRUE);
                }
                else
                {
                    if (useStorage)
                    {
                        allocTextureStorage(texTarget, mipLevels, internalFmt, width, height, layers);
                    }
                    else
                    {
                        glTexImage2D(GL_TEXTURE_2D, 0, internalFmt,
                            width, height, 0, texFormat, pixelType, nullptr);
                    }
                    glTexParameteri(texTarget, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                    glTexParameteri(texTarget, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                    // 同颜色 RT：sampler object 带 MIPMAP 类过滤时，不封顶会因 mip 链不完整恒采到 0
                    glTexParameteri(texTarget, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(mipLevels - 1));
                    glTexParameteri(texTarget, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                    glTexParameteri(texTarget, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                    glTexParameteri(texTarget, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
                }

                glBindTexture(texTarget, 0);

                glGenFramebuffers(1, &glPixelBuffer->GLFBO);
                glBindFramebuffer(GL_FRAMEBUFFER, glPixelBuffer->GLFBO);

                GLenum attachment = hasStencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
                attachRenderTexture(attachment, glPixelBuffer, TextureSubresource(), "buildRenderTextureResources");

                glDrawBuffer(GL_NONE);
                glReadBuffer(GL_NONE);

                GLenum fboStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
                if (fboStatus != GL_FRAMEBUFFER_COMPLETE)
                {
                    T3D_LOG_ERROR(LOG_TAG_GL4RENDERER,
                        "Depth render texture FBO is not complete ! status=0x%04X, "
                        "size=%ux%u, internalFmt=0x%04X, texFormat=0x%04X, pixelType=0x%04X, "
                        "attachment=0x%04X, texTarget=0x%04X, msaa=%u, tex=%u, fbo=%u",
                        fboStatus, width, height, internalFmt, texFormat, pixelType,
                        attachment, texTarget, msaaCount,
                        glPixelBuffer->GLTexture, glPixelBuffer->GLFBO);
                    ret = T3D_ERR_GL4_CREATE_FBO;
                }

                glBindFramebuffer(GL_FRAMEBUFFER, 0);
            }

            syncFramebufferSRGB();

            const GLenum glErr = collectGLError();
            if (glErr != GL_NO_ERROR)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "buildRenderTextureResources : OpenGL error 0x%04X (size=%ux%u, mips=%u, layers=%u) !",
                    glErr, width, height, mipLevels, layers);
                if (T3D_SUCCEEDED(ret))
                {
                    ret = T3D_ERR_GL4_CREATE_TEXTURE;
                }
            }
        } while (false);

        if (T3D_FAILED(ret) && glPixelBuffer != nullptr)
        {
            // 清理半成品 GL 对象，避免泄漏或留下假可用句柄
            releaseRenderTextureResources(glPixelBuffer);
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::resizeRenderTexture(RenderTexture *rt, uint32_t width, uint32_t height)
    {
        if (rt == nullptr || width == 0 || height == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "resizeRenderTexture : invalid render texture or size [%u x %u] !", width, height);
            return T3D_ERR_INVALID_PARAM;
        }

        PixelBuffer2D *pixelBuffer = static_cast<PixelBuffer2D *>(rt->getPixelBuffer());
        if (pixelBuffer == nullptr || !pixelBuffer->hasValidRHIResource())
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "resizeRenderTexture : render texture [%s] has no valid RHI resource !", rt->getName().c_str());
            return T3D_ERR_INVALID_POINTER;
        }

        const PixelBuffer2DDesc descSnapshot = pixelBuffer->getDescriptor();
        if (descSnapshot.width != width || descSnapshot.height != height)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "resizeRenderTexture : descriptor [%u x %u] does not match requested size [%u x %u] !",
                descSnapshot.width, descSnapshot.height, width, height);
            return T3D_ERR_INVALID_PARAM;
        }

        // 复用创建阶段完整校验（格式 / usage / MSAA / Cube 正方形 / mip 链上限）
        if (!checkCreateFormat("resizeRenderTexture", descSnapshot.format)
            || !checkCreateUsage("resizeRenderTexture", pixelBuffer, false)
            || !checkCreateSamples("resizeRenderTexture", this, descSnapshot.format, descSnapshot.sampleDesc.Count, false)
            || !mCapabilities.checkRenderTextureFormat(LOG_TAG_GL4RENDERER, "resizeRenderTexture", descSnapshot.format,
                descSnapshot.sampleDesc.Count, (pixelBuffer->getGPUAccess() & kGPUUnorderedAccess) != 0)
            || !mCapabilities.checkRenderTextureLayout(LOG_TAG_GL4RENDERER, "resizeRenderTexture", descSnapshot, pixelBuffer->getGPUAccess()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        GL4PixelBuffer2D *glPixelBuffer = static_cast<GL4PixelBuffer2D *>(pixelBuffer->getRHIResource().get());
        const uint32_t gpuAccess = pixelBuffer->getGPUAccess();
        const String debugName = pixelBuffer->getDebugName();

        // 事务性 build-then-swap：先构建临时 GL 对象，成功后再销毁旧对象并移交，失败则保留旧纹理/FBO/视图/内容
        TResult execRet = T3D_OK;
        auto lambda = [this](const PixelBuffer2DDesc &targetDesc, uint32_t gpuAccess,
            const GL4PixelBuffer2DPtr &glPixelBuffer, const String &debugName, TResult *outRet) -> TResult
        {
            if (glPixelBuffer == nullptr || glPixelBuffer->isFailed())
            {
                if (outRet != nullptr)
                {
                    *outRet = T3D_ERR_INVALID_POINTER;
                }
                return T3D_ERR_INVALID_POINTER;
            }

            GL4PixelBuffer2DPtr tempBuffer = GL4PixelBuffer2D::create();
            TResult ret = buildRenderTextureResources(targetDesc, gpuAccess, tempBuffer.get());
            if (T3D_FAILED(ret))
            {
                if (outRet != nullptr)
                {
                    *outRet = ret;
                }
                return ret;
            }

            releaseRenderTextureResources(glPixelBuffer.get());

            glPixelBuffer->GLTexture = tempBuffer->GLTexture;
            glPixelBuffer->GLInternalFormat = tempBuffer->GLInternalFormat;
            glPixelBuffer->GLTarget = tempBuffer->GLTarget;
            glPixelBuffer->GLHasStencil = tempBuffer->GLHasStencil;
            glPixelBuffer->GLAttachedColorCount = tempBuffer->GLAttachedColorCount;
            glPixelBuffer->GLFBO = tempBuffer->GLFBO;
            glPixelBuffer->GLResolveTex = tempBuffer->GLResolveTex;
            glPixelBuffer->GLResolveFBO = tempBuffer->GLResolveFBO;
            glPixelBuffer->GLMSAACount = tempBuffer->GLMSAACount;
            glPixelBuffer->GLWidth = tempBuffer->GLWidth;
            glPixelBuffer->GLHeight = tempBuffer->GLHeight;
            glPixelBuffer->ResolveDirty = false;
            glPixelBuffer->GLMipLevels = tempBuffer->GLMipLevels;
            glPixelBuffer->GLLayers = tempBuffer->GLLayers;
            glPixelBuffer->GLViews.swap(tempBuffer->GLViews);

            tempBuffer->GLTexture = 0;
            tempBuffer->GLFBO = 0;
            tempBuffer->GLResolveTex = 0;
            tempBuffer->GLResolveFBO = 0;
            tempBuffer->GLViews.clear();

            if (!debugName.empty())
            {
                // 重建出来的是新 GL 对象，名字要重新打
                applyDebugName(glPixelBuffer.get(), debugName);
            }

            if (outRet != nullptr)
            {
                *outRet = T3D_OK;
            }
            return T3D_OK;
        };

        TResult enqueueRet = ENQUEUE_UNIQUE_COMMAND(lambda, descSnapshot, gpuAccess,
            GL4PixelBuffer2DPtr(glPixelBuffer), debugName, &execRet);
        if (T3D_FAILED(enqueueRet))
        {
            return enqueueRet;
        }
        if (T3D_RHI_THREAD.isRunning())
        {
            T3D_AGENT.syncRHIThread();
        }
        return execRet;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::resizeRenderTarget(RenderTarget *rt, uint32_t width, uint32_t height)
    {
        if (rt == nullptr || width == 0 || height == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "resizeRenderTarget : invalid render target or size [%u x %u] !", width, height);
            return T3D_ERR_INVALID_PARAM;
        }

        if (rt->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            GL4RenderWindow *glWindow = static_cast<GL4RenderWindow *>(rt->getRenderWindow()->getRHIRenderWindow());
            if (glWindow == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "resizeRenderTarget : render window has no RHI resource !");
                return T3D_ERR_INVALID_POINTER;
            }

            return resizeRenderWindow(glWindow, width, height);
        }

        const uint32_t numOfTextures = rt->getNumOfRenderTextures();
        for (uint32_t i = 0; i < numOfTextures; ++i)
        {
            TResult ret = rt->getRenderTexture(i)->resize(width, height);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        RenderTexturePtr depthStencil = rt->getDepthStencil();
        if (depthStencil != nullptr)
        {
            TResult ret = depthStencil->resize(width, height);
            if (T3D_FAILED(ret))
            {
                return ret;
            }
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setViewport(const Viewport &viewport)
    {
        Real width = 0, height = 0;

        if (mCurrentRenderTarget != nullptr)
        {
            if (mCurrentRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
            {
                width = static_cast<Real>(mCurrentRenderTarget->getRenderWindow()->getDescriptor().Width);
                height = static_cast<Real>(mCurrentRenderTarget->getRenderWindow()->getDescriptor().Height);
            }
            else
            {
                // 渲染纹理，尺寸取所选 mip 的尺寸
                uint32_t w = 0, h = 0;
                if (!mCurrentRenderTarget->getAttachmentSize(w, h))
                {
                    T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "GL4Context::setViewport: no color texture and depth stencil texture !");
                    return T3D_OK;
                }
                width = static_cast<Real>(w);
                height = static_cast<Real>(h);
            }
        }
        else
        {
            // 无引擎 RenderTarget 绑定（如 ImGui 子 viewport 渲染到默认 FBO），
            // 将比例值传入 lambda，在 RHI 线程中通过 GL API 查询当前 viewport 尺寸。
            // 这样无论同步还是异步模式都能正确工作。
            const bool renderingToFBO = mRenderingToFBO;
            auto lambda = [this](Viewport vp, bool renderingToFBO)
            {
                TResult ret = T3D_OK;
                do
                {
                    GLint currentVP[4];
                    glGetIntegerv(GL_VIEWPORT, currentVP);
                    Real w = static_cast<Real>(currentVP[2]);
                    Real h = static_cast<Real>(currentVP[3]);
                    if (w <= 0 || h <= 0)
                    {
                        T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                            "GL4Context::setViewport: no render target and GL viewport is zero");
                        break;
                    }
                    GLint x = static_cast<GLint>(vp.Left * w);
                    GLint y = renderingToFBO
                        ? static_cast<GLint>(vp.Top * h)
                        : static_cast<GLint>((1 - vp.Top - vp.Height) * h);
                    GLsizei gw = static_cast<GLsizei>(vp.Width * w);
                    GLsizei gh = static_cast<GLsizei>(vp.Height * h);
                    glViewport(x, y, gw, gh);
                    glDepthRange(static_cast<GLdouble>(vp.MinDepth), static_cast<GLdouble>(vp.MaxDepth));
                    GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::setViewport(fallback)");
                } while (false);
                return ret;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda, viewport, renderingToFBO);
        }

        // Viewport::Top 是左上原点的比例。画到 FBO 时投影已翻转 Y，行号与之一致；
        // 画到窗口（默认 FBO，左下原点）时要换算成 GL 的下边界，与 setScissorRect 保持一致。
        GLint x = static_cast<GLint>(viewport.Left * width);
        GLint y = mRenderingToFBO
            ? static_cast<GLint>(viewport.Top * height)
            : static_cast<GLint>((1 - viewport.Top - viewport.Height) * height);
        GLsizei w = static_cast<GLsizei>(viewport.Width * width);
        GLsizei h = static_cast<GLsizei>(viewport.Height * height);
        const GLdouble minDepth = static_cast<GLdouble>(viewport.MinDepth);
        const GLdouble maxDepth = static_cast<GLdouble>(viewport.MaxDepth);

        auto lambda = [this](GLint x, GLint y, GLsizei w, GLsizei h, GLdouble minDepth, GLdouble maxDepth)
        {
            TResult ret = T3D_OK;

            do
            {
                glViewport(x, y, w, h);
                glDepthRange(minDepth, maxDepth);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::setViewport");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, x, y, w, h, minDepth, maxDepth);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setScissorRect(int32_t x, int32_t y, uint32_t width, uint32_t height)
    {
        int32_t fbHeight = 0;

        if (mCurrentRenderTarget != nullptr)
        {
            if (mCurrentRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
            {
                fbHeight = static_cast<int32_t>(mCurrentRenderTarget->getRenderWindow()->getDescriptor().Height);
            }
            else if (mCurrentRenderTarget->getNumOfRenderTextures() > 0)
            {
                fbHeight = static_cast<int32_t>(mCurrentRenderTarget->getRenderTexture()->getHeight());
            }
            else if (mCurrentRenderTarget->getDepthStencil() != nullptr)
            {
                fbHeight = static_cast<int32_t>(mCurrentRenderTarget->getDepthStencil()->getHeight());
            }
        }

        if (fbHeight > 0)
        {
            // 画到窗口时投影未翻转，左上原点要换成 GL 左下原点。
            // 画到 FBO 时投影已经翻过 Y，逻辑矩形与帧缓冲行号一致，不能再翻。
            const GLint glY = mRenderingToFBO
                ? static_cast<GLint>(y)
                : fbHeight - (y + static_cast<int32_t>(height));
            auto lambda = [this](GLint x, GLint y, GLsizei w, GLsizei h)
            {
                glScissor(x, y, w, h);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::setScissorRect");
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda,
                static_cast<GLint>(x), glY,
                static_cast<GLsizei>(width), static_cast<GLsizei>(height));
        }

        // 无 RenderTarget（如 ImGui 子 viewport）：在 RHI 线程查当前 viewport 高度再翻转
        const bool renderingToFBO = mRenderingToFBO;
        auto lambda = [this](int32_t x, int32_t y, uint32_t width, uint32_t height, bool renderingToFBO)
        {
            GLint currentVP[4];
            glGetIntegerv(GL_VIEWPORT, currentVP);
            const int32_t fbH = currentVP[3];
            if (fbH <= 0)
            {
                T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                    "GL4Context::setScissorRect: no render target and GL viewport height is zero");
                return T3D_OK;
            }
            const GLint glY = renderingToFBO
                ? static_cast<GLint>(y)
                : fbH - (y + static_cast<int32_t>(height));
            glScissor(static_cast<GLint>(x), glY,
                static_cast<GLsizei>(width), static_cast<GLsizei>(height));
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::setScissorRect(fallback)");
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, x, y, width, height, renderingToFBO);
    }

    //--------------------------------------------------------------------------

    void GL4Context::ClearMaskGuard::saveMasks()
    {
        if (mMask & GL_COLOR_BUFFER_BIT)
        {
            for (GLuint i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
            {
                glGetBooleani_v(GL_COLOR_WRITEMASK, i, mColorMasks[i]);
            }
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        }

        if (mMask & GL_DEPTH_BUFFER_BIT)
        {
            glGetBooleanv(GL_DEPTH_WRITEMASK, &mDepthMask);
            glDepthMask(GL_TRUE);
        }

        if (mMask & GL_STENCIL_BUFFER_BIT)
        {
            glGetIntegerv(GL_STENCIL_WRITEMASK, &mStencilMaskFront);
            glGetIntegerv(GL_STENCIL_BACK_WRITEMASK, &mStencilMaskBack);
            glStencilMask(~0u);
        }
    }

    //--------------------------------------------------------------------------

    GL4Context::ClearMaskGuard::ClearMaskGuard(GLbitfield mask)
        : mMask(mask)
    {
        // scissor 对所有 buffer bit 都生效，整目标清除时先关闭 scissor
        mScissorEnabled = glIsEnabled(GL_SCISSOR_TEST);
        if (mScissorEnabled)
        {
            glDisable(GL_SCISSOR_TEST);
        }
        saveMasks();
    }

    //--------------------------------------------------------------------------

    GL4Context::ClearMaskGuard::ClearMaskGuard(GLbitfield mask, GLint scissorX, GLint scissorY, GLsizei scissorW, GLsizei scissorH)
        : mMask(mask)
        , mRestoreScissorBox(GL_TRUE)
    {
        mScissorEnabled = glIsEnabled(GL_SCISSOR_TEST);
        glGetIntegerv(GL_SCISSOR_BOX, mScissorBox);
        if (!mScissorEnabled)
        {
            glEnable(GL_SCISSOR_TEST);
        }
        glScissor(scissorX, scissorY, scissorW, scissorH);
        saveMasks();
    }

    //--------------------------------------------------------------------------

    GL4Context::ClearMaskGuard::~ClearMaskGuard()
    {
        if (mMask & GL_STENCIL_BUFFER_BIT)
        {
            glStencilMaskSeparate(GL_FRONT, static_cast<GLuint>(mStencilMaskFront));
            glStencilMaskSeparate(GL_BACK, static_cast<GLuint>(mStencilMaskBack));
        }

        if (mMask & GL_DEPTH_BUFFER_BIT)
        {
            glDepthMask(mDepthMask);
        }

        if (mMask & GL_COLOR_BUFFER_BIT)
        {
            for (GLuint i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
            {
                glColorMaski(i, mColorMasks[i][0], mColorMasks[i][1], mColorMasks[i][2], mColorMasks[i][3]);
            }
        }

        if (mRestoreScissorBox)
        {
            glScissor(mScissorBox[0], mScissorBox[1], mScissorBox[2], mScissorBox[3]);
        }

        if (mScissorEnabled)
        {
            glEnable(GL_SCISSOR_TEST);
        }
        else if (mRestoreScissorBox)
        {
            glDisable(GL_SCISSOR_TEST);
        }
    }

    //--------------------------------------------------------------------------

    namespace
    {
        PixelFormat getGL4AttachmentPixelFormat(const RenderTarget *rt, uint32_t index)
        {
            if (rt == nullptr || rt->getType() == RenderTarget::Type::E_RT_WINDOW)
            {
                return PixelFormat::E_PF_R8G8B8A8;
            }
            const RenderTexturePtr &tex = rt->getRenderTexture(index);
            if (tex == nullptr || tex->getPixelBuffer() == nullptr)
            {
                return PixelFormat::E_PF_UNKNOWN;
            }
            return static_cast<const PixelBuffer2D*>(tex->getPixelBuffer())->getDescriptor().format;
        }

        void clearGL4ColorBuffer(GLint drawBuffer, PixelFormat format, const ColorRGBA &color)
        {
            if (PixelFormatUtil::isIntegerFormat(format))
            {
                const GLuint uclr[4] = {
                    color.red() > 0.0f ? static_cast<GLuint>(color.red()) : 0u,
                    color.green() > 0.0f ? static_cast<GLuint>(color.green()) : 0u,
                    color.blue() > 0.0f ? static_cast<GLuint>(color.blue()) : 0u,
                    color.alpha() > 0.0f ? static_cast<GLuint>(color.alpha()) : 0u
                };
                glClearBufferuiv(GL_COLOR, drawBuffer, uclr);
            }
            else
            {
                const GLfloat clr[4] = { color.red(), color.green(), color.blue(), color.alpha() };
                glClearBufferfv(GL_COLOR, drawBuffer, clr);
            }
        }
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::clearColor(const ColorRGBA &color)
    {
        if (mCurrentRenderTarget == nullptr)
        {
            auto lambda = [this](ColorRGBA color)
            {
                ClearMaskGuard guard(GL_COLOR_BUFFER_BIT);
                glClearColor(color.red(), color.green(), color.blue(), color.alpha());
                glClear(GL_COLOR_BUFFER_BIT);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::clearColor");
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda, color);
        }

        if (mCurrentRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            auto lambda = [this](ColorRGBA color)
            {
                ClearMaskGuard guard(GL_COLOR_BUFFER_BIT);
                clearGL4ColorBuffer(0, PixelFormat::E_PF_R8G8B8A8, color);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::clearColor");
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda, color);
        }

        const uint32_t numRT = std::min<uint32_t>(mCurrentRenderTarget->getNumOfRenderTextures(), T3D_MAX_RENDER_TARGET);
        if (numRT == 0)
        {
            return T3D_OK;
        }

        TArray<PixelFormat> formats(numRT, PixelFormat::E_PF_UNKNOWN);
        for (uint32_t i = 0; i < numRT; ++i)
        {
            formats[i] = getGL4AttachmentPixelFormat(mCurrentRenderTarget.get(), i);
        }

        auto lambda = [this](TArray<PixelFormat> formats, ColorRGBA color)
        {
            ClearMaskGuard guard(GL_COLOR_BUFFER_BIT);
            for (uint32_t i = 0; i < static_cast<uint32_t>(formats.size()); ++i)
            {
                if (formats[i] == PixelFormat::E_PF_UNKNOWN)
                    continue;
                clearGL4ColorBuffer(static_cast<GLint>(i), formats[i], color);
            }
            markBoundColorBuffersResolveDirty();
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::clearColor");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, formats, color);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::clearColor(uint32_t attachmentIndex, const ColorRGBA &color)
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        const TResult checkRet = RHICapabilities::checkClearColorAttachment(
            LOG_TAG_GL4RENDERER, "clearColor", mCurrentRenderTarget.get(), attachmentIndex);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        const PixelFormat format = getGL4AttachmentPixelFormat(mCurrentRenderTarget.get(), attachmentIndex);
        auto lambda = [this](GLint drawBuffer, PixelFormat format, ColorRGBA color)
        {
            ClearMaskGuard guard(GL_COLOR_BUFFER_BIT);
            clearGL4ColorBuffer(drawBuffer, format, color);
            if (drawBuffer >= 0 && static_cast<uint32_t>(drawBuffer) < mBoundColorBufferCount)
            {
                markResolveDirty(mBoundColorBuffers[drawBuffer]);
            }
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::clearColor(attachment)");
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, static_cast<GLint>(attachmentIndex), format, color);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::clearColor(const ColorArray &colors)
    {
        if (mCurrentRenderTarget == nullptr || colors.empty())
            return T3D_OK;

        const uint32_t colorCount = static_cast<uint32_t>(colors.size());
        const TResult checkRet = RHICapabilities::checkClearColorArray(
            LOG_TAG_GL4RENDERER, "clearColor", mCurrentRenderTarget.get(), colorCount);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        TArray<PixelFormat> formats(colorCount, PixelFormat::E_PF_UNKNOWN);
        for (uint32_t i = 0; i < colorCount; ++i)
        {
            const TResult attachRet = RHICapabilities::checkClearColorAttachment(
                LOG_TAG_GL4RENDERER, "clearColor", mCurrentRenderTarget.get(), i);
            if (T3D_FAILED(attachRet))
            {
                return attachRet;
            }
            formats[i] = getGL4AttachmentPixelFormat(mCurrentRenderTarget.get(), i);
        }

        auto lambda = [this](TArray<PixelFormat> formats, ColorArray colors)
        {
            ClearMaskGuard guard(GL_COLOR_BUFFER_BIT);
            for (uint32_t i = 0; i < static_cast<uint32_t>(formats.size()); ++i)
            {
                clearGL4ColorBuffer(static_cast<GLint>(i), formats[i], colors[i]);
                if (i < mBoundColorBufferCount)
                {
                    markResolveDirty(mBoundColorBuffers[i]);
                }
            }
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::clearColor(array)");
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, formats, colors);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::clearColorRect(uint32_t attachmentIndex, const ColorRGBA &color, const ClearRect &rect)
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        uint32_t cx = 0, cy = 0, cw = 0, ch = 0, targetH = 0;
        const TResult checkRet = RHICapabilities::checkClearColorRect(
            LOG_TAG_GL4RENDERER, "clearColorRect", mCurrentRenderTarget.get(), attachmentIndex, rect,
            cx, cy, cw, ch, targetH);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }
        if (cw == 0 || ch == 0)
        {
            return T3D_OK;
        }

        const PixelFormat format = getGL4AttachmentPixelFormat(mCurrentRenderTarget.get(), attachmentIndex);
        const GLint glX = static_cast<GLint>(cx);
        const GLint glY = mRenderingToFBO
            ? static_cast<GLint>(cy)
            : static_cast<GLint>(targetH - (cy + ch));
        const GLsizei glW = static_cast<GLsizei>(cw);
        const GLsizei glH = static_cast<GLsizei>(ch);

        auto lambda = [this](GLint drawBuffer, PixelFormat format, ColorRGBA color,
            GLint glX, GLint glY, GLsizei glW, GLsizei glH)
        {
            ClearMaskGuard guard(GL_COLOR_BUFFER_BIT, glX, glY, glW, glH);
            clearGL4ColorBuffer(drawBuffer, format, color);
            if (drawBuffer >= 0 && static_cast<uint32_t>(drawBuffer) < mBoundColorBufferCount)
            {
                markResolveDirty(mBoundColorBuffers[drawBuffer]);
            }
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::clearColorRect");
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, static_cast<GLint>(attachmentIndex), format, color,
            glX, glY, glW, glH);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::clearDepth(Real depth)
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        if (RHICapabilities::filterDepthStencilClear(LOG_TAG_GL4RENDERER, "clearDepth", mCurrentRenderTarget.get(), kReadOnlyDepth) == 0)
            return T3D_OK;

        auto lambda = [this](Real depth)
        {
            TResult ret = T3D_OK;

            do
            {
                ClearMaskGuard guard(GL_DEPTH_BUFFER_BIT);
                glClearDepth((GLdouble)depth);
                glClear(GL_DEPTH_BUFFER_BIT);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::clearDepth");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, depth);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::clearDepthStencil(Real depth, uint32_t stencil)
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        const uint32_t parts = RHICapabilities::filterDepthStencilClear(LOG_TAG_GL4RENDERER, "clearDepthStencil",
            mCurrentRenderTarget.get(), kReadOnlyDepthStencil);
        const GLbitfield mask = ((parts & kReadOnlyDepth) != 0 ? GL_DEPTH_BUFFER_BIT : 0)
            | ((parts & kReadOnlyStencil) != 0 ? GL_STENCIL_BUFFER_BIT : 0);
        if (mask == 0)
            return T3D_OK;

        auto lambda = [this](Real depth, uint32_t stencil, GLbitfield mask)
        {
            TResult ret = T3D_OK;

            do
            {
                ClearMaskGuard guard(mask);
                glClearDepth((GLdouble)depth);
                glClearStencil((GLint)stencil);
                glClear(mask);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::clearDepthStencil");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, depth, stencil, mask);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::clearStencil(uint32_t stencil)
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        if (RHICapabilities::filterDepthStencilClear(LOG_TAG_GL4RENDERER, "clearStencil", mCurrentRenderTarget.get(), kReadOnlyStencil) == 0)
            return T3D_OK;

        auto lambda = [this](uint32_t stencil)
        {
            TResult ret = T3D_OK;

            do
            {
                ClearMaskGuard guard(GL_STENCIL_BUFFER_BIT);
                glClearStencil((GLint)stencil);
                glClear(GL_STENCIL_BUFFER_BIT);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::clearStencil");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, stencil);
    }

    //--------------------------------------------------------------------------

    RHIBlendStatePtr GL4Context::createBlendState(BlendState *state)
    {
        const BlendDesc &desc = state->getStateDesc();
        if (!mCapabilities.checkBlendDesc(LOG_TAG_GL4RENDERER, "createBlendState", desc))
        {
            return nullptr;
        }

        GL4BlendStatePtr glState = GL4BlendState::create();

        GL4BlendStateData d {};
        d.independentBlend = desc.IndependentBlendEnable;
        d.alphaToCoverage = desc.AlphaToCoverageEnable;

        const uint32_t rtCount = d.independentBlend ? BlendDesc::kMaxRenderTarget : 1;
        for (uint32_t i = 0; i < rtCount; ++i)
        {
            const auto &src = desc.RenderTargetStates[i];
            auto &dst = d.targets[i];
            dst.enabled = src.BlendEnable;
            dst.srcRGB = GL4Mapping::get(src.SrcBlend);
            dst.dstRGB = GL4Mapping::get(src.DestBlend);
            dst.opRGB = GL4Mapping::get(src.BlendOp);
            dst.srcAlpha = GL4Mapping::get(src.SrcBlendAlpha);
            dst.dstAlpha = GL4Mapping::get(src.DstBlendAlpha);
            dst.opAlpha = GL4Mapping::get(src.BlendOpAlpha);
            dst.colorMask[0] = (src.ColorMask & kWriteMaskRed) ? GL_TRUE : GL_FALSE;
            dst.colorMask[1] = (src.ColorMask & kWriteMaskGreen) ? GL_TRUE : GL_FALSE;
            dst.colorMask[2] = (src.ColorMask & kWriteMaskBlue) ? GL_TRUE : GL_FALSE;
            dst.colorMask[3] = (src.ColorMask & kWriteMaskAlpha) ? GL_TRUE : GL_FALSE;
        }

        // data 是纯 CPU 数据，set*State 在主线程读取它，必须在主线程写入；
        // 若入队到 RHI 线程，同帧先创建后使用会读到默认零值。
        if (glState != nullptr)
        {
            glState->data = d;
        }

        return glState;
    }

    //--------------------------------------------------------------------------

    RHIDepthStencilStatePtr GL4Context::createDepthStencilState(DepthStencilState *state)
    {
        GL4DepthStencilStatePtr glState = GL4DepthStencilState::create();

        const DepthStencilDesc &desc = state->getStateDesc();

        // 主线程提取所有描述符数据（POD）
        GL4DepthStencilStateData d {};
        d.depthTestEnabled = desc.DepthTestEnable;
        d.depthWriteEnabled = desc.DepthWriteEnable;
        d.depthFunc = GL4Mapping::get(desc.DepthFunc);
        d.stencilEnabled = desc.StencilEnable;
        d.stencilRef = static_cast<uint8_t>(desc.StencilRef);
        d.stencilReadMask = desc.StencilReadMask;
        d.stencilWriteMask = desc.StencilWriteMask;
        d.frontStencilFail = GL4Mapping::get(desc.FrontFace.StencilFailOp);
        d.frontDepthFail = GL4Mapping::get(desc.FrontFace.StencilDepthFailOp);
        d.frontStencilPass = GL4Mapping::get(desc.FrontFace.StencilPassOp);
        d.frontStencilFunc = GL4Mapping::get(desc.FrontFace.StencilFunc);
        d.backStencilFail = GL4Mapping::get(desc.BackFace.StencilFailOp);
        d.backDepthFail = GL4Mapping::get(desc.BackFace.StencilDepthFailOp);
        d.backStencilPass = GL4Mapping::get(desc.BackFace.StencilPassOp);
        d.backStencilFunc = GL4Mapping::get(desc.BackFace.StencilFunc);

        if (glState != nullptr)
        {
            glState->data = d;
        }

        return glState;
    }

    //--------------------------------------------------------------------------

    RHIRasterizerStatePtr GL4Context::createRasterizerState(RasterizerState *state)
    {
        GL4RasterizerStatePtr glState = GL4RasterizerState::create();

        const RasterizerDesc &desc = state->getStateDesc();

        // 主线程提取所有描述符数据（POD）
        GL4RasterizerStateData d {};
        d.fillMode = GL4Mapping::get(desc.FillMode);
        d.cullMode = GL4Mapping::get(desc.CullMode);
        d.cullEnabled = (desc.CullMode != CullingMode::kNone);
        d.frontCCW = desc.FrontAnticlockwise;
        d.scissorEnabled = desc.ScissorEnable;
        d.depthClipEnabled = desc.DepthClipEnable;
        d.depthBias = static_cast<GLfloat>(desc.DepthBias);
        d.depthBiasClamp = static_cast<GLfloat>(desc.DepthBiasClamp);
        d.slopeScaledDepthBias = static_cast<GLfloat>(desc.SlopeScaledDepthBias);
        d.multisampleEnabled = desc.MultisampleEnable;
        d.antialiasedLineEnabled = desc.AntialiasedLineEnable;

        if (glState != nullptr)
        {
            glState->data = d;
        }

        return glState;
    }

    //--------------------------------------------------------------------------

    RHISamplerStatePtr GL4Context::createSamplerState(SamplerState *state)
    {
        if (state == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "createSamplerState : sampler state is null !");
            return nullptr;
        }

        const SamplerDesc &desc = state->getStateDesc();
        if (!mCapabilities.checkSamplerDesc(LOG_TAG_GL4RENDERER, "createSamplerState", desc))
        {
            return nullptr;
        }

        GL4SamplerStatePtr glState = GL4SamplerState::create();

        GLenum wrapS = GL4Mapping::get(desc.AddressU);
        GLenum wrapT = GL4Mapping::get(desc.AddressV);
        GLenum wrapR = GL4Mapping::get(desc.AddressW);
        GLenum minFilter = GL4Mapping::getMinFilter(desc.MinFilter, desc.MipFilter);
        GLenum magFilter = GL4Mapping::getMagFilter(desc.MagFilter);
        GLfloat maxAniso = static_cast<GLfloat>(desc.MaxAnisotropy);
        GLfloat lodBias = desc.MipLODBias;
        GLfloat minLOD = desc.MinLOD;
        GLfloat maxLOD = (desc.MaxLOD > 1000.0f) ? 1000.0f : desc.MaxLOD;
        GLfloat borderColor[4] = {
            desc.BorderColor.red(), desc.BorderColor.green(),
            desc.BorderColor.blue(), desc.BorderColor.alpha()
        };
        bool isComparison = desc.IsComparison;
        GLenum compareFunc = GL4Mapping::get(desc.CompareFunc);
        SamplerReductionMode reductionMode = desc.ReductionMode;

        auto lambda = [this](const GL4SamplerStatePtr &glState,
            GLenum wrapS, GLenum wrapT, GLenum wrapR,
            GLenum minFilter, GLenum magFilter, GLfloat maxAniso,
            GLfloat lodBias, GLfloat minLOD, GLfloat maxLOD,
            bool isComparison, GLenum compareFunc, SamplerReductionMode reductionMode)
        {
            TResult ret = T3D_OK;

            do
            {
                glGenSamplers(1, &glState->GLSampler);

                glSamplerParameteri(glState->GLSampler, GL_TEXTURE_WRAP_S, wrapS);
                glSamplerParameteri(glState->GLSampler, GL_TEXTURE_WRAP_T, wrapT);
                glSamplerParameteri(glState->GLSampler, GL_TEXTURE_WRAP_R, wrapR);
                glSamplerParameteri(glState->GLSampler, GL_TEXTURE_MIN_FILTER, minFilter);
                glSamplerParameteri(glState->GLSampler, GL_TEXTURE_MAG_FILTER, magFilter);
                glSamplerParameterf(glState->GLSampler, GL_TEXTURE_MAX_ANISOTROPY_EXT, maxAniso);
                glSamplerParameterf(glState->GLSampler, GL_TEXTURE_LOD_BIAS, lodBias);
                glSamplerParameterf(glState->GLSampler, GL_TEXTURE_MIN_LOD, minLOD);
                glSamplerParameterf(glState->GLSampler, GL_TEXTURE_MAX_LOD, maxLOD);

                if (isComparison)
                {
                    glSamplerParameteri(glState->GLSampler, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
                    glSamplerParameteri(glState->GLSampler, GL_TEXTURE_COMPARE_FUNC, compareFunc);
                }
                else
                {
                    glSamplerParameteri(glState->GLSampler, GL_TEXTURE_COMPARE_MODE, GL_NONE);
                }

                if (reductionMode == SamplerReductionMode::kMin)
                {
                    glSamplerParameteri(glState->GLSampler, GL_TEXTURE_REDUCTION_MODE_ARB, GL_MIN);
                }
                else if (reductionMode == SamplerReductionMode::kMax)
                {
                    glSamplerParameteri(glState->GLSampler, GL_TEXTURE_REDUCTION_MODE_ARB, GL_MAX);
                }

                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::createSamplerState");
            } while (false);

            return ret;
        };

        // borderColor 需要单独处理（数组不能直接传递给 ENQUEUE_UNIQUE_COMMAND）
        // 由于它已经在主线程计算好了，这里直接通过 lambda 捕获的 glState 在渲染线程设置
        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glState,
            wrapS, wrapT, wrapR, minFilter, magFilter, maxAniso,
            lodBias, minLOD, maxLOD, isComparison, compareFunc, reductionMode);

        // borderColor 单独入队设置
        auto lambdaBorder = [this](const GL4SamplerStatePtr &glState,
            GLfloat b0, GLfloat b1, GLfloat b2, GLfloat b3)
        {
            TResult ret = T3D_OK;

            do
            {
                GLfloat bc[4] = { b0, b1, b2, b3 };
                glSamplerParameterfv(glState->GLSampler, GL_TEXTURE_BORDER_COLOR, bc);
            } while (false);

            return ret;
        };

        ENQUEUE_UNIQUE_COMMAND(lambdaBorder, glState,
            borderColor[0], borderColor[1], borderColor[2], borderColor[3]);

        T3D_LOG_DEBUG(LOG_TAG_GL4RENDERER, "createSamplerState: IsComparison=%d CompareFunc=%d",
            isComparison ? 1 : 0, desc.CompareFunc);

        if (T3D_FAILED(ret))
        {
            glState = nullptr;
        }

        return glState;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setBlendState(BlendState *state)
    {
        if (state == nullptr || state->getRHIState() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "setBlendState : blend state has no GL object !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_GL4RENDERER, "setBlendState",
            state->getStateDesc(), mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        GL4BlendState *glState = static_cast<GL4BlendState*>(state->getRHIState().get());
        const auto &d = glState->data;

        auto lambda = [this](GL4BlendStateData d)
        {
            TResult ret = T3D_OK;

            do
            {
                if (d.alphaToCoverage)
                {
                    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
                }
                else
                {
                    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
                }

                if (d.independentBlend)
                {
                    for (uint32_t i = 0; i < BlendDesc::kMaxRenderTarget; ++i)
                    {
                        const auto &rt = d.targets[i];
                        if (rt.enabled)
                        {
                            glEnablei(GL_BLEND, i);
                            glBlendFuncSeparateiARB(i, rt.srcRGB, rt.dstRGB, rt.srcAlpha, rt.dstAlpha);
                            glBlendEquationSeparateiARB(i, rt.opRGB, rt.opAlpha);
                        }
                        else
                        {
                            glDisablei(GL_BLEND, i);
                        }

                        glColorMaski(i, rt.colorMask[0], rt.colorMask[1], rt.colorMask[2], rt.colorMask[3]);
                    }
                }
                else
                {
                    const auto &rt = d.targets[0];
                    if (rt.enabled)
                    {
                        glEnable(GL_BLEND);
                        glBlendFuncSeparate(rt.srcRGB, rt.dstRGB, rt.srcAlpha, rt.dstAlpha);
                        glBlendEquationSeparate(rt.opRGB, rt.opAlpha);
                    }
                    else
                    {
                        glDisable(GL_BLEND);
                    }

                    glColorMask(rt.colorMask[0], rt.colorMask[1], rt.colorMask[2], rt.colorMask[3]);
                }

                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::setBlendState");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, d);
        if (T3D_SUCCEEDED(ret))
        {
            mCurrentBlendUsesDualSource = RHICapabilities::usesDualSourceBlend(state->getStateDesc());
        }
        return ret;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setBlendConstant(const ColorRGBA &color)
    {
        auto lambda = [this](const ColorRGBA &color)
        {
            glBlendColor(color.red(), color.green(), color.blue(), color.alpha());
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::setBlendConstant");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, color);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setDepthStencilState(DepthStencilState *state)
    {
        GL4DepthStencilState *glState = static_cast<GL4DepthStencilState*>(state->getRHIState().get());
        const auto &d = glState->data;

        auto lambda = [this](GL4DepthStencilStateData d)
        {
            TResult ret = T3D_OK;

            do
            {
                if (d.depthTestEnabled)
                {
                    glEnable(GL_DEPTH_TEST);
                    glDepthFunc(d.depthFunc);
                }
                else
                {
                    glDisable(GL_DEPTH_TEST);
                }

                mStateDepthWrite = d.depthWriteEnabled ? GL_TRUE : GL_FALSE;

                if (d.stencilEnabled)
                {
                    glEnable(GL_STENCIL_TEST);
                    mStateStencilWriteMask = d.stencilWriteMask;
                    glStencilFuncSeparate(GL_FRONT, d.frontStencilFunc, d.stencilRef, d.stencilReadMask);
                    glStencilFuncSeparate(GL_BACK, d.backStencilFunc, d.stencilRef, d.stencilReadMask);
                    glStencilOpSeparate(GL_FRONT, d.frontStencilFail, d.frontDepthFail, d.frontStencilPass);
                    glStencilOpSeparate(GL_BACK, d.backStencilFail, d.backDepthFail, d.backStencilPass);
                }
                else
                {
                    glDisable(GL_STENCIL_TEST);
                }

                applyDepthStencilWriteMasks();

                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::setDepthStencilState");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, d);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setRasterizerState(RasterizerState *state)
    {
        GL4RasterizerState *glState = static_cast<GL4RasterizerState*>(state->getRHIState().get());
        const auto &d = glState->data;
        bool projFlipped = mProjectionFlipped;

        auto lambda = [this](GL4RasterizerStateData d, bool projFlipped)
        {
            TResult ret = T3D_OK;

            do
            {
                glPolygonMode(GL_FRONT_AND_BACK, d.fillMode);

                if (d.cullEnabled)
                {
                    glEnable(GL_CULL_FACE);

                    GLenum cullMode = d.cullMode;
                    if (projFlipped)
                    {
                        if (cullMode == GL_FRONT)
                            cullMode = GL_BACK;
                        else if (cullMode == GL_BACK)
                            cullMode = GL_FRONT;
                    }
                    glCullFace(cullMode);
                }
                else
                {
                    glDisable(GL_CULL_FACE);
                }

                glFrontFace(d.frontCCW ? GL_CCW : GL_CW);

                if (d.scissorEnabled)
                    glEnable(GL_SCISSOR_TEST);
                else
                    glDisable(GL_SCISSOR_TEST);

                // DepthClipEnable 为 true 表示做近/远平面裁剪，GL_DEPTH_CLAMP 打开则恰好关掉裁剪
                if (d.depthClipEnabled)
                    glDisable(GL_DEPTH_CLAMP);
                else
                    glEnable(GL_DEPTH_CLAMP);

                if (d.depthBias != 0.0f || d.slopeScaledDepthBias != 0.0f)
                {
                    glEnable(GL_POLYGON_OFFSET_FILL);
                    glEnable(GL_POLYGON_OFFSET_LINE);
                    // clamp 为 0 表示不钳制，与 D3D11 的 DepthBiasClamp 语义一致
                    if (d.depthBiasClamp == 0.0f)
                    {
                        glPolygonOffset(d.slopeScaledDepthBias, d.depthBias);
                    }
                    else if (glPolygonOffsetClamp != nullptr)
                    {
                        glPolygonOffsetClamp(d.slopeScaledDepthBias, d.depthBias, d.depthBiasClamp);
                    }
                    else if (glPolygonOffsetClampEXT != nullptr)
                    {
                        glPolygonOffsetClampEXT(d.slopeScaledDepthBias, d.depthBias, d.depthBiasClamp);
                    }
                    else
                    {
                        static bool warned = false;
                        if (!warned)
                        {
                            warned = true;
                            T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                                "GL_ARB_polygon_offset_clamp / GL_EXT_polygon_offset_clamp not supported, DepthBiasClamp ignored !");
                        }
                        glPolygonOffset(d.slopeScaledDepthBias, d.depthBias);
                    }
                }
                else
                {
                    glDisable(GL_POLYGON_OFFSET_FILL);
                    glDisable(GL_POLYGON_OFFSET_LINE);
                }

                mRasterFillMode = d.fillMode;
                mRasterMultisample = d.multisampleEnabled;
                mRasterAntialiasedLine = d.antialiasedLineEnabled;
                applyMultisampleState();

                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::setRasterizerState");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, d, projFlipped);
    }

    //--------------------------------------------------------------------------

    RHIVertexDeclarationPtr GL4Context::createVertexDeclaration(VertexDeclaration *decl)
    {
        GL4VertexDeclarationPtr glDecl = GL4VertexDeclaration::create();

        glDecl->Attributes.reserve(decl->getAttributeCount());
        for (const VertexAttribute &attrib : decl->getAttributes())
        {
            GL4VertexDeclaration::Attribute info;
            info.semanticName = GL4Mapping::getVertexSemanticName(attrib.getSemantic());
            info.semanticIndex = attrib.getSemanticIndex();
            info.slot = attrib.getSlot();
            info.offset = attrib.getOffset();
            info.type = attrib.getType();
            info.perInstance = (attrib.getInputRate() == VertexAttribute::InputRate::kPerInstance);
            info.instanceStepRate = attrib.getInstanceStepRate();
            glDecl->Attributes.push_back(info);
        }

        auto lambda = [this](const GL4VertexDeclarationPtr &glDecl)
        {
            TResult ret = T3D_OK;

            do
            {
                glGenVertexArrays(1, &glDecl->GLVAO);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::createVertexDeclaration");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glDecl);
        if (T3D_FAILED(ret)) { glDecl = nullptr; }
        return glDecl;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setVertexDeclaration(VertexDeclaration *decl)
    {
        if (decl == nullptr || decl->getRHIResource() == nullptr)
        {
            auto lambda = [this]()
            {
                mCurrentVAO = 0;
                mCurrentVertexDecl = nullptr;
                glBindVertexArray(0);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::setVertexDeclaration(null)");
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda);
        }

        GL4VertexDeclarationPtr glDecl = static_cast<GL4VertexDeclaration*>(decl->getRHIResource().get());

        auto lambda = [this](const GL4VertexDeclarationPtr &glDecl)
        {
            TResult ret = T3D_OK;

            do
            {
                GLuint vao = glDecl->GLVAO;
                mCurrentVAO = vao;
                mCurrentVertexDecl = glDecl;
                glBindVertexArray(vao);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::setVertexDeclaration");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, glDecl);
    }

    //--------------------------------------------------------------------------

    RHIVertexBufferPtr GL4Context::createVertexBuffer(VertexBuffer *buffer)
    {
        if (!checkCreateBufferSize("createVertexBuffer", buffer->getBufferSize())
            || !checkCreateUsage("createVertexBuffer", buffer, true))
        {
            return nullptr;
        }

        GL4VertexBufferPtr glBuffer = GL4VertexBuffer::create();

        GLenum usage = GL4Mapping::getBufferUsage(buffer->getUsage(), buffer->getCPUAccessMode(), buffer->getGPUAccess());

        auto lambda = [this](const GL4VertexBufferPtr &glBuffer, const VertexBufferPtr &buffer, GLenum usage)
        {
            TResult ret = T3D_OK;

            do
            {
                glGenBuffers(1, &glBuffer->GLBuffer);
                glBindBuffer(GL_ARRAY_BUFFER, glBuffer->GLBuffer);
                glBufferData(GL_ARRAY_BUFFER,
                    (GLsizeiptr)buffer->getBufferSize(),
                    buffer->getBuffer().Data,
                    usage);
                glBindBuffer(GL_ARRAY_BUFFER, 0);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::createVertexBuffer");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, VertexBufferPtr(buffer), usage);
        if (T3D_FAILED(ret)) { glBuffer = nullptr; }
        return glBuffer;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setVertexBuffers(uint32_t startSlot, const VertexBuffers &buffers, const VertexStrides &strides, const VertexOffsets &offsets)
    {
        // 与 D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT 一致
        constexpr uint64_t kMaxVertexBufferSlots = 32;
        if (static_cast<uint64_t>(startSlot) + buffers.size() > kMaxVertexBufferSlots)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "setVertexBuffers: slots [%u, %llu) exceed %llu vertex buffer slots !",
                startSlot, static_cast<unsigned long long>(startSlot) + buffers.size(),
                static_cast<unsigned long long>(kMaxVertexBufferSlots));
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](uint32_t startSlot, const VertexBuffers &buffers, const VertexStrides &strides, const VertexOffsets &offsets)
        {
            const size_t endSlot = startSlot + buffers.size();
            bool changed = (mVertexBufferBindings.size() < endSlot);
            if (changed)
            {
                mVertexBufferBindings.resize(endSlot);
            }

            for (size_t i = 0; i < buffers.size(); ++i)
            {
                VertexBufferBinding &binding = mVertexBufferBindings[startSlot + i];
                const uint32_t stride = (i < strides.size()) ? strides[i] : 0;
                const uint32_t offset = (i < offsets.size()) ? offsets[i] : 0;
                if (binding.buffer != buffers[i] || binding.stride != stride || binding.offset != offset)
                {
                    binding.buffer = buffers[i];
                    binding.stride = stride;
                    binding.offset = offset;
                    changed = true;
                }
            }
            if (changed)
            {
                ++mVertexBufferRevision;
            }
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, startSlot, buffers, strides, offsets);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setVertexBuffer(uint32_t slot, VertexBuffer *buffer, uint32_t stride, uint32_t offset)
    {
        constexpr uint32_t kMaxVertexBufferSlots = 32;
        if (slot >= kMaxVertexBufferSlots)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "setVertexBuffer: slot [%u] exceeds %u vertex buffer slots !",
                slot, kMaxVertexBufferSlots);
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](uint32_t slot, const VertexBufferPtr &buffer, uint32_t stride, uint32_t offset)
        {
            bool changed = false;
            if (mVertexBufferBindings.size() <= slot)
            {
                mVertexBufferBindings.resize(static_cast<size_t>(slot) + 1);
                changed = true;
            }

            VertexBufferBinding &binding = mVertexBufferBindings[slot];
            if (binding.buffer != buffer || binding.stride != stride || binding.offset != offset)
            {
                binding.buffer = buffer;
                binding.stride = stride;
                binding.offset = offset;
                changed = true;
            }
            if (changed)
            {
                ++mVertexBufferRevision;
            }
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, slot, VertexBufferPtr(buffer), stride, offset);
    }

    //--------------------------------------------------------------------------

    RHIIndexBufferPtr GL4Context::createIndexBuffer(IndexBuffer *buffer)
    {
        if (!checkCreateBufferSize("createIndexBuffer", buffer->getBufferSize())
            || !checkCreateUsage("createIndexBuffer", buffer, true))
        {
            return nullptr;
        }

        GL4IndexBufferPtr glBuffer = GL4IndexBuffer::create();

        GLenum usage = GL4Mapping::getBufferUsage(buffer->getUsage(), buffer->getCPUAccessMode(), buffer->getGPUAccess());

        auto lambda = [this](const GL4IndexBufferPtr &glBuffer, const IndexBufferPtr &buffer, GLenum usage)
        {
            TResult ret = T3D_OK;

            do
            {
                glGenBuffers(1, &glBuffer->GLBuffer);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, glBuffer->GLBuffer);
                glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                    (GLsizeiptr)buffer->getBufferSize(),
                    buffer->getBuffer().Data,
                    usage);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::createIndexBuffer");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, IndexBufferPtr(buffer), usage);
        if (T3D_FAILED(ret)) { glBuffer = nullptr; }
        return glBuffer;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setIndexBuffer(IndexBuffer *buffer)
    {
        if (buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            auto lambda = [this]()
            {
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::setIndexBuffer(null)");
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda);
        }

        GL4IndexBufferPtr glIB = static_cast<GL4IndexBuffer*>(buffer->getRHIResource().get());
        const GLenum indexType = GL4Mapping::get(buffer->getIndexType());
        const uint32_t indexSize = (buffer->getIndexType() == IndexType::E_IT_16BITS) ? 2 : 4;

        auto lambda = [this](const GL4IndexBufferPtr &glIB, GLenum indexType, uint32_t indexSize)
        {
            TResult ret = T3D_OK;

            do
            {
                // mIndexType/mIndexSize 必须在 RHI 线程随命令流顺序更新，
                // 否则主线程提前改写会与正在执行的上一帧 draw 发生数据竞态（如 16-bit 场景与 32-bit UI 混用）。
                mIndexType = indexType;
                mIndexSize = indexSize;
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, glIB->GLBuffer);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::setIndexBuffer");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, glIB, indexType, indexSize);
    }

    //--------------------------------------------------------------------------

    RHIConstantBufferPtr GL4Context::createConstantBuffer(ConstantBuffer *buffer)
    {
        if (!checkCreateBufferSize("createConstantBuffer", buffer->getBufferSize())
            || !checkCreateUsage("createConstantBuffer", buffer, false))
        {
            return nullptr;
        }

        GL4ConstantBufferPtr glBuffer = GL4ConstantBuffer::create();

        GLenum usage = GL4Mapping::getBufferUsage(buffer->getUsage(), buffer->getCPUAccessMode(), buffer->getGPUAccess());

        auto lambda = [this](const GL4ConstantBufferPtr &glBuffer, const ConstantBufferPtr &buffer, GLenum usage)
        {
            TResult ret = T3D_OK;

            do
            {
                glGenBuffers(1, &glBuffer->GLBuffer);
                glBindBuffer(GL_UNIFORM_BUFFER, glBuffer->GLBuffer);
                glBufferData(GL_UNIFORM_BUFFER,
                    (GLsizeiptr)buffer->getBufferSize(),
                    buffer->getBuffer().Data,
                    usage);
                glBindBuffer(GL_UNIFORM_BUFFER, 0);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::createConstantBuffer");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, ConstantBufferPtr(buffer), usage);
        if (T3D_FAILED(ret)) { glBuffer = nullptr; }
        return glBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer1DPtr GL4Context::createPixelBuffer1D(PixelBuffer1D *buffer)
    {
        const auto &srcDesc = buffer->getDescriptor();
        if (!RHICapabilities::checkTextureLayout(LOG_TAG_GL4RENDERER, "createPixelBuffer1D",
                1, srcDesc.width, 1, 1, srcDesc.arraySize, srcDesc.mipmaps, false, 1))
        {
            return nullptr;
        }
        if (!checkCreateFormat("createPixelBuffer1D", srcDesc.format)
            || !checkCreateUsage("createPixelBuffer1D", buffer, true)
            || !mCapabilities.checkCompressedTextureFormat(LOG_TAG_GL4RENDERER, "createPixelBuffer1D", srcDesc.format,
                1, srcDesc.width, 1, 1, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        GL4PixelBuffer1DPtr glBuffer = GL4PixelBuffer1D::create();
        glBuffer->setCreationState(RHIResource::CreationState::kPending);
        const String debugName = buffer->getDebugName();

        auto lambda = [this](const GL4PixelBuffer1DPtr &glBuffer, const PixelBuffer1DPtr &buffer,
            const PixelBuffer1DDesc &desc, const String &debugName)
        {
            TResult ret = T3D_OK;

            do
            {
                drainGLErrors();
                const uint32_t mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                const uint32_t arraySize = std::max<uint32_t>(1, desc.arraySize);
                const bool isArray = (arraySize > 1);
                const GLenum target = isArray ? GL_TEXTURE_1D_ARRAY : GL_TEXTURE_1D;
                const uint32_t bpp = GL4Mapping::getBytesPerPixel(desc.format);
                const GLenum internalFmt = GL4Mapping::getInternalFormat(desc.format);
                const GLenum pixelFmt = GL4Mapping::get(desc.format);
                const GLenum pixelType = GL4Mapping::getPixelType(desc.format);
                glBuffer->GLInternalFormat = internalFmt;
                glBuffer->GLTarget = target;

                glGenTextures(1, &glBuffer->GLTexture);
                glBindTexture(target, glBuffer->GLTexture);

                GLint prevUnpackAlign = 4;
                glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevUnpackAlign);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

                const uint8_t *cursor = buffer->getBuffer().Data;
                const size_t totalSize = buffer->getBuffer().DataSize;
                size_t offset = 0;

                if ((buffer->getGPUAccess() & kGPUUnorderedAccess) != 0)
                {
                    if (isArray)
                    {
                        glTexStorage2D(GL_TEXTURE_1D_ARRAY, mipLevels, internalFmt, desc.width, arraySize);
                    }
                    else
                    {
                        glTexStorage1D(GL_TEXTURE_1D, mipLevels, internalFmt, desc.width);
                    }

                    if (cursor != nullptr && bpp > 0)
                    {
                        for (uint32_t slice = 0; slice < arraySize; ++slice)
                        {
                            for (uint32_t level = 0; level < mipLevels; ++level)
                            {
                                const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                                const size_t levelSize = static_cast<size_t>(mipW) * bpp;
                                if (offset + levelSize > totalSize)
                                {
                                    break;
                                }
                                if (isArray)
                                {
                                    glTexSubImage2D(GL_TEXTURE_1D_ARRAY, level, 0, slice,
                                        mipW, 1, pixelFmt, pixelType, cursor + offset);
                                }
                                else
                                {
                                    glTexSubImage1D(GL_TEXTURE_1D, level, 0, mipW,
                                        pixelFmt, pixelType, cursor + offset);
                                }
                                offset += levelSize;
                            }
                        }
                    }
                    glTexParameteri(target, GL_TEXTURE_MIN_FILTER,
                        mipLevels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
                }
                else
                {
                    uint32_t maxLevelUploaded = 0;
                    if (isArray)
                    {
                        for (uint32_t level = 0; level < mipLevels; ++level)
                        {
                            const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                            glTexImage2D(GL_TEXTURE_1D_ARRAY, level, internalFmt,
                                mipW, arraySize, 0, pixelFmt, pixelType, nullptr);
                        }
                        if (cursor != nullptr && bpp > 0)
                        {
                            for (uint32_t slice = 0; slice < arraySize; ++slice)
                            {
                                for (uint32_t level = 0; level < mipLevels; ++level)
                                {
                                    const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                                    const size_t levelSize = static_cast<size_t>(mipW) * bpp;
                                    if (offset + levelSize > totalSize)
                                    {
                                        break;
                                    }
                                    glTexSubImage2D(GL_TEXTURE_1D_ARRAY, level, 0, slice,
                                        mipW, 1, pixelFmt, pixelType, cursor + offset);
                                    offset += levelSize;
                                    maxLevelUploaded = std::max(maxLevelUploaded, level);
                                }
                            }
                        }
                        else
                        {
                            maxLevelUploaded = mipLevels - 1;
                        }
                    }
                    else if (cursor != nullptr && bpp > 0)
                    {
                        uint32_t uploadedLevels = 0;
                        for (uint32_t level = 0; level < mipLevels; ++level)
                        {
                            const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                            const size_t levelSize = static_cast<size_t>(mipW) * bpp;
                            if (offset + levelSize > totalSize)
                            {
                                break;
                            }
                            glTexImage1D(GL_TEXTURE_1D, level, internalFmt,
                                mipW, 0, pixelFmt, pixelType, cursor + offset);
                            offset += levelSize;
                            ++uploadedLevels;
                        }
                        maxLevelUploaded = (uploadedLevels > 0) ? (uploadedLevels - 1) : 0;
                    }
                    else
                    {
                        for (uint32_t level = 0; level < mipLevels; ++level)
                        {
                            const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                            glTexImage1D(GL_TEXTURE_1D, level, internalFmt,
                                mipW, 0, pixelFmt, pixelType, nullptr);
                        }
                        maxLevelUploaded = mipLevels - 1;
                    }

                    glTexParameteri(target, GL_TEXTURE_BASE_LEVEL, 0);
                    glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(maxLevelUploaded));
                    glTexParameteri(target, GL_TEXTURE_MIN_FILTER,
                        maxLevelUploaded > 0 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
                }

                glPixelStorei(GL_UNPACK_ALIGNMENT, prevUnpackAlign);
                glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                applyIntegerFormatFilter(target, desc.format);
                glBindTexture(target, 0);
            } while (false);

            const GLenum glErr = collectGLError();
            if (glErr != GL_NO_ERROR)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "createPixelBuffer1D : OpenGL error 0x%04X !", glErr);
                ret = T3D_ERR_GL4_CREATE_TEXTURE;
            }

            if (T3D_SUCCEEDED(ret))
            {
                glBuffer->setCreationState(RHIResource::CreationState::kReady, T3D_OK);
            }
            else
            {
                GL_SAFE_DELETE_TEXTURE(glBuffer->GLTexture);
                reportResourceCreationFailure(glBuffer.get(), ret, debugName,
                    "GL4 createPixelBuffer1D failed on RHI execution");
            }

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, PixelBuffer1DPtr(buffer), srcDesc, debugName);
        if (T3D_FAILED(ret) || glBuffer->isFailed()) { glBuffer = nullptr; }
        return glBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer2DPtr GL4Context::createPixelBuffer2D(PixelBuffer2D *buffer)
    {
        const auto &srcDesc = buffer->getDescriptor();
        if (!RHICapabilities::checkTextureLayout(LOG_TAG_GL4RENDERER, "createPixelBuffer2D",
                2, srcDesc.width, srcDesc.height, 1, srcDesc.arraySize, srcDesc.mipmaps, false, srcDesc.sampleDesc.Count))
        {
            return nullptr;
        }
        if (!checkCreateFormat("createPixelBuffer2D", srcDesc.format)
            || !checkCreateUsage("createPixelBuffer2D", buffer, true)
            || !mCapabilities.checkCompressedTextureFormat(LOG_TAG_GL4RENDERER, "createPixelBuffer2D", srcDesc.format,
                2, srcDesc.width, srcDesc.height, srcDesc.sampleDesc.Count,
                (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        if (srcDesc.sampleDesc.Count > 1)
        {
            if (srcDesc.mipmaps > 1)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "createPixelBuffer2D : MSAA texture cannot have mipmaps [%u] !", srcDesc.mipmaps);
                return nullptr;
            }
            if (buffer->getBuffer().Data != nullptr && buffer->getBuffer().DataSize > 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "createPixelBuffer2D : MSAA texture cannot have initial data !");
                return nullptr;
            }
            if ((buffer->getGPUAccess() & kGPUUnorderedAccess) != 0)
            {
                T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "createPixelBuffer2D : MSAA texture cannot have "
                    "unordered access, ignore kGPUUnorderedAccess !");
            }
            if (!checkCreateSamples("createPixelBuffer2D", this, srcDesc.format, srcDesc.sampleDesc.Count,
                srcDesc.arraySize > 1))
            {
                return nullptr;
            }
        }

        GL4PixelBuffer2DPtr glBuffer = GL4PixelBuffer2D::create();
        glBuffer->setCreationState(RHIResource::CreationState::kPending);
        const String debugName = buffer->getDebugName();

        auto lambda = [this](const GL4PixelBuffer2DPtr &glBuffer, const PixelBuffer2DPtr &buffer,
            const PixelBuffer2DDesc &desc, const String &debugName)
        {
            TResult ret = T3D_OK;

            do
            {
                drainGLErrors();
                const uint32_t mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                const uint32_t arraySize = std::max<uint32_t>(1, desc.arraySize);
                const uint32_t sampleCount = std::max<uint32_t>(1, desc.sampleDesc.Count);
                const bool isArray = (arraySize > 1);
                const GLenum target = isArray ? GL_TEXTURE_2D_ARRAY : GL_TEXTURE_2D;
                const uint32_t bpp = GL4Mapping::getBytesPerPixel(desc.format);
                const GLenum internalFmt = GL4Mapping::getInternalFormat(desc.format);
                const GLenum pixelFmt = GL4Mapping::get(desc.format);
                const GLenum pixelType = GL4Mapping::getPixelType(desc.format);
                glBuffer->GLInternalFormat = internalFmt;
                glBuffer->GLTarget = target;
                glBuffer->GLHasStencil = GL4Mapping::hasStencil(desc.format);

                if (sampleCount > 1)
                {
                    const GLenum msTarget = isArray ? GL_TEXTURE_2D_MULTISAMPLE_ARRAY : GL_TEXTURE_2D_MULTISAMPLE;

                    glBuffer->GLTarget = msTarget;
                    glBuffer->GLMSAACount = sampleCount;

                    glGenTextures(1, &glBuffer->GLTexture);
                    glBindTexture(msTarget, glBuffer->GLTexture);
                    if (isArray)
                    {
                        glTexStorage3DMultisample(msTarget, static_cast<GLsizei>(sampleCount), internalFmt,
                            desc.width, desc.height, arraySize, GL_TRUE);
                    }
                    else
                    {
                        glTexStorage2DMultisample(msTarget, static_cast<GLsizei>(sampleCount), internalFmt,
                            desc.width, desc.height, GL_TRUE);
                    }
                    glBindTexture(msTarget, 0);
                    break;
                }

                glGenTextures(1, &glBuffer->GLTexture);
                glBindTexture(target, glBuffer->GLTexture);

                if (PixelFormatUtil::isCompressed(desc.format))
                {
                    uploadCompressedTexture(target, desc.format, internalFmt, desc.width, desc.height,
                        mipLevels, arraySize, buffer->getBuffer().Data, buffer->getBuffer().DataSize);
                    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                    glBindTexture(target, 0);
                    break;
                }

                GLint prevUnpackAlign = 4;
                glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevUnpackAlign);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

                const uint8_t *cursor = buffer->getBuffer().Data;
                const size_t totalSize = buffer->getBuffer().DataSize;
                size_t offset = 0;

                if ((buffer->getGPUAccess() & kGPUUnorderedAccess) != 0)
                {
                    if (isArray)
                    {
                        glTexStorage3D(GL_TEXTURE_2D_ARRAY, mipLevels, internalFmt, desc.width, desc.height, arraySize);
                    }
                    else
                    {
                        glTexStorage2D(GL_TEXTURE_2D, mipLevels, internalFmt, desc.width, desc.height);
                    }

                    if (cursor != nullptr && bpp > 0)
                    {
                        for (uint32_t slice = 0; slice < arraySize; ++slice)
                        {
                            for (uint32_t level = 0; level < mipLevels; ++level)
                            {
                                const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                                const uint32_t mipH = std::max<uint32_t>(1, desc.height >> level);
                                const size_t levelSize = static_cast<size_t>(mipW) * mipH * bpp;
                                if (offset + levelSize > totalSize)
                                {
                                    break;
                                }
                                if (isArray)
                                {
                                    glTexSubImage3D(GL_TEXTURE_2D_ARRAY, level, 0, 0, slice,
                                        mipW, mipH, 1, pixelFmt, pixelType, cursor + offset);
                                }
                                else
                                {
                                    glTexSubImage2D(GL_TEXTURE_2D, level, 0, 0,
                                        mipW, mipH, pixelFmt, pixelType, cursor + offset);
                                }
                                offset += levelSize;
                            }
                        }
                    }
                    glTexParameteri(target, GL_TEXTURE_MIN_FILTER,
                        mipLevels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
                }
                else if (isArray)
                {
                    for (uint32_t level = 0; level < mipLevels; ++level)
                    {
                        const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                        const uint32_t mipH = std::max<uint32_t>(1, desc.height >> level);
                        glTexImage3D(GL_TEXTURE_2D_ARRAY, level, internalFmt,
                            mipW, mipH, arraySize, 0, pixelFmt, pixelType, nullptr);
                    }

                    uint32_t maxLevelUploaded = 0;
                    if (cursor != nullptr && bpp > 0)
                    {
                        for (uint32_t slice = 0; slice < arraySize; ++slice)
                        {
                            for (uint32_t level = 0; level < mipLevels; ++level)
                            {
                                const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                                const uint32_t mipH = std::max<uint32_t>(1, desc.height >> level);
                                const size_t levelSize = static_cast<size_t>(mipW) * mipH * bpp;
                                if (offset + levelSize > totalSize)
                                {
                                    break;
                                }
                                glTexSubImage3D(GL_TEXTURE_2D_ARRAY, level, 0, 0, slice,
                                    mipW, mipH, 1, pixelFmt, pixelType, cursor + offset);
                                offset += levelSize;
                                maxLevelUploaded = std::max(maxLevelUploaded, level);
                            }
                        }
                    }
                    else
                    {
                        maxLevelUploaded = mipLevels - 1;
                    }

                    glTexParameteri(target, GL_TEXTURE_BASE_LEVEL, 0);
                    glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(maxLevelUploaded));
                    glTexParameteri(target, GL_TEXTURE_MIN_FILTER,
                        maxLevelUploaded > 0 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
                }
                else if (cursor != nullptr && bpp > 0)
                {
                    uint32_t uploadedLevels = 0;
                    for (uint32_t level = 0; level < mipLevels; ++level)
                    {
                        const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                        const uint32_t mipH = std::max<uint32_t>(1, desc.height >> level);
                        const size_t levelSize = static_cast<size_t>(mipW) * mipH * bpp;
                        if (offset + levelSize > totalSize)
                        {
                            break;
                        }
                        glTexImage2D(GL_TEXTURE_2D, level, internalFmt,
                            mipW, mipH, 0, pixelFmt, pixelType,
                            cursor + offset);
                        offset += levelSize;
                        ++uploadedLevels;
                    }
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL,
                        uploadedLevels > 0 ? static_cast<GLint>(uploadedLevels - 1) : 0);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                        uploadedLevels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
                }
                else
                {
                    for (uint32_t level = 0; level < mipLevels; ++level)
                    {
                        const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                        const uint32_t mipH = std::max<uint32_t>(1, desc.height >> level);
                        glTexImage2D(GL_TEXTURE_2D, level, internalFmt,
                            mipW, mipH, 0, pixelFmt, pixelType, nullptr);
                    }
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(mipLevels - 1));
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                        mipLevels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
                }

                glPixelStorei(GL_UNPACK_ALIGNMENT, prevUnpackAlign);
                glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                applyIntegerFormatFilter(target, desc.format);
                glBindTexture(target, 0);
            } while (false);

            const GLenum glErr = collectGLError();
            if (glErr != GL_NO_ERROR)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "createPixelBuffer2D : OpenGL error 0x%04X !", glErr);
                ret = T3D_ERR_GL4_CREATE_TEXTURE;
            }

            if (T3D_SUCCEEDED(ret))
            {
                glBuffer->setCreationState(RHIResource::CreationState::kReady, T3D_OK);
            }
            else
            {
                releaseRenderTextureResources(glBuffer.get());
                reportResourceCreationFailure(glBuffer.get(), ret, debugName,
                    "GL4 createPixelBuffer2D failed on RHI execution");
            }

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, PixelBuffer2DPtr(buffer), srcDesc, debugName);
        if (T3D_FAILED(ret) || glBuffer->isFailed()) { glBuffer = nullptr; }
        return glBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer3DPtr GL4Context::createPixelBuffer3D(PixelBuffer3D *buffer)
    {
        const auto &srcDesc = buffer->getDescriptor();
        if (!RHICapabilities::checkTextureLayout(LOG_TAG_GL4RENDERER, "createPixelBuffer3D",
                3, srcDesc.width, srcDesc.height, srcDesc.depth, 1, srcDesc.mipmaps, false, 1))
        {
            return nullptr;
        }
        if (!checkCreateFormat("createPixelBuffer3D", srcDesc.format)
            || !checkCreateUsage("createPixelBuffer3D", buffer, true)
            || !mCapabilities.checkCompressedTextureFormat(LOG_TAG_GL4RENDERER, "createPixelBuffer3D", srcDesc.format,
                3, srcDesc.width, srcDesc.height, 1, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        GL4PixelBuffer3DPtr glBuffer = GL4PixelBuffer3D::create();
        glBuffer->setCreationState(RHIResource::CreationState::kPending);
        const String debugName = buffer->getDebugName();

        auto lambda = [this](const GL4PixelBuffer3DPtr &glBuffer, const PixelBuffer3DPtr &buffer,
            const PixelBuffer3DDesc &desc, const String &debugName)
        {
            TResult ret = T3D_OK;

            do
            {
                drainGLErrors();
                const uint32_t mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                const uint32_t bpp = GL4Mapping::getBytesPerPixel(desc.format);
                const GLenum internalFmt = GL4Mapping::getInternalFormat(desc.format);
                const GLenum pixelFmt = GL4Mapping::get(desc.format);
                const GLenum pixelType = GL4Mapping::getPixelType(desc.format);
                glBuffer->GLInternalFormat = internalFmt;

                glGenTextures(1, &glBuffer->GLTexture);
                glBindTexture(GL_TEXTURE_3D, glBuffer->GLTexture);

                GLint prevUnpackAlign = 4;
                glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevUnpackAlign);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

                const uint8_t *cursor = buffer->getBuffer().Data;
                const size_t totalSize = buffer->getBuffer().DataSize;
                size_t offset = 0;

                if ((buffer->getGPUAccess() & kGPUUnorderedAccess) != 0)
                {
                    glTexStorage3D(GL_TEXTURE_3D, mipLevels, internalFmt, desc.width, desc.height, desc.depth);
                    if (cursor != nullptr && bpp > 0)
                    {
                        for (uint32_t level = 0; level < mipLevels; ++level)
                        {
                            const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                            const uint32_t mipH = std::max<uint32_t>(1, desc.height >> level);
                            const uint32_t mipD = std::max<uint32_t>(1, desc.depth >> level);
                            const size_t levelSize = static_cast<size_t>(mipW) * mipH * mipD * bpp;
                            if (offset + levelSize > totalSize)
                            {
                                break;
                            }
                            glTexSubImage3D(GL_TEXTURE_3D, level, 0, 0, 0,
                                mipW, mipH, mipD, pixelFmt, pixelType, cursor + offset);
                            offset += levelSize;
                        }
                    }
                    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER,
                        mipLevels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
                }
                else if (cursor != nullptr && bpp > 0)
                {
                    uint32_t uploadedLevels = 0;
                    for (uint32_t level = 0; level < mipLevels; ++level)
                    {
                        const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                        const uint32_t mipH = std::max<uint32_t>(1, desc.height >> level);
                        const uint32_t mipD = std::max<uint32_t>(1, desc.depth >> level);
                        const size_t levelSize = static_cast<size_t>(mipW) * mipH * mipD * bpp;
                        if (offset + levelSize > totalSize)
                        {
                            break;
                        }
                        glTexImage3D(GL_TEXTURE_3D, level, internalFmt,
                            mipW, mipH, mipD, 0,
                            pixelFmt, pixelType, cursor + offset);
                        offset += levelSize;
                        ++uploadedLevels;
                    }
                    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_BASE_LEVEL, 0);
                    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAX_LEVEL,
                        uploadedLevels > 0 ? static_cast<GLint>(uploadedLevels - 1) : 0);
                    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER,
                        uploadedLevels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
                }
                else
                {
                    for (uint32_t level = 0; level < mipLevels; ++level)
                    {
                        const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                        const uint32_t mipH = std::max<uint32_t>(1, desc.height >> level);
                        const uint32_t mipD = std::max<uint32_t>(1, desc.depth >> level);
                        glTexImage3D(GL_TEXTURE_3D, level, internalFmt,
                            mipW, mipH, mipD, 0,
                            pixelFmt, pixelType, nullptr);
                    }
                    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_BASE_LEVEL, 0);
                    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(mipLevels - 1));
                    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER,
                        mipLevels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
                }

                glPixelStorei(GL_UNPACK_ALIGNMENT, prevUnpackAlign);
                glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                applyIntegerFormatFilter(GL_TEXTURE_3D, desc.format);
                glBindTexture(GL_TEXTURE_3D, 0);
            } while (false);

            const GLenum glErr = collectGLError();
            if (glErr != GL_NO_ERROR)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "createPixelBuffer3D : OpenGL error 0x%04X !", glErr);
                ret = T3D_ERR_GL4_CREATE_TEXTURE;
            }

            if (T3D_SUCCEEDED(ret))
            {
                glBuffer->setCreationState(RHIResource::CreationState::kReady, T3D_OK);
            }
            else
            {
                GL_SAFE_DELETE_TEXTURE(glBuffer->GLTexture);
                reportResourceCreationFailure(glBuffer.get(), ret, debugName,
                    "GL4 createPixelBuffer3D failed on RHI execution");
            }

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, PixelBuffer3DPtr(buffer), srcDesc, debugName);
        if (T3D_FAILED(ret) || glBuffer->isFailed()) { glBuffer = nullptr; }
        return glBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBufferCubemapPtr GL4Context::createPixelBufferCubemap(PixelBufferCubemap *buffer)
    {
        const auto &srcDesc = buffer->getDescriptor();
        if (!RHICapabilities::checkTextureLayout(LOG_TAG_GL4RENDERER, "createPixelBufferCubemap",
                2, srcDesc.width, srcDesc.height, 1, srcDesc.arraySize, srcDesc.mipmaps, true, srcDesc.sampleDesc.Count))
        {
            return nullptr;
        }
        if (!checkCreateFormat("createPixelBufferCubemap", srcDesc.format)
            || !checkCreateUsage("createPixelBufferCubemap", buffer, true)
            || !mCapabilities.checkCompressedTextureFormat(LOG_TAG_GL4RENDERER, "createPixelBufferCubemap", srcDesc.format,
                2, srcDesc.width, srcDesc.height, 1, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        GL4PixelBufferCubemapPtr glBuffer = GL4PixelBufferCubemap::create();
        glBuffer->setCreationState(RHIResource::CreationState::kPending);
        const String debugName = buffer->getDebugName();

        auto lambda = [this](const GL4PixelBufferCubemapPtr &glBuffer, const PixelBufferCubemapPtr &buffer,
            const PixelBuffer2DDesc &desc, const String &debugName)
        {
            TResult ret = T3D_OK;

            do
            {
                drainGLErrors();
                const Buffer &src = buffer->getBuffer();

                const uint32_t mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                const uint32_t faceCount = std::max<uint32_t>(PixelBufferCubemap::FACE_COUNT, desc.arraySize);
                const uint32_t cubeCount = std::max<uint32_t>(1, faceCount / PixelBufferCubemap::FACE_COUNT);
                const bool isArray = (cubeCount > 1);
                const GLenum target = isArray ? GL_TEXTURE_CUBE_MAP_ARRAY : GL_TEXTURE_CUBE_MAP;

                const size_t bpp = GL4Mapping::getBytesPerPixel(desc.format);
                const GLenum internalFmt = GL4Mapping::getInternalFormat(desc.format);
                const GLenum pixelFmt = GL4Mapping::get(desc.format);
                const GLenum pixelType = GL4Mapping::getPixelType(desc.format);
                glBuffer->GLInternalFormat = internalFmt;
                glBuffer->GLTarget = target;

                size_t singleFaceFullMipBytes = 0;
                for (uint32_t level = 0; level < mipLevels; ++level)
                {
                    const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                    const uint32_t mipH = std::max<uint32_t>(1, desc.height >> level);
                    singleFaceFullMipBytes += static_cast<size_t>(mipW) * mipH * bpp;
                }
                const size_t fullMipBytes = singleFaceFullMipBytes * faceCount;
                const size_t mip0FaceBytes = static_cast<size_t>(desc.width) * desc.height * bpp;
                const uint8_t *data = static_cast<const uint8_t*>(src.Data);
                const bool hasFullMipData = (data != nullptr && bpp > 0 && mipLevels > 1 && src.DataSize >= fullMipBytes);

                glGenTextures(1, &glBuffer->GLTexture);
                glBindTexture(target, glBuffer->GLTexture);

                if (PixelFormatUtil::isCompressed(desc.format))
                {
                    uploadCompressedTexture(target, desc.format, internalFmt, desc.width, desc.height,
                        mipLevels, faceCount, data, src.DataSize);
                    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                    glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                    glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                    glTexParameteri(target, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
                    glBindTexture(target, 0);
                    break;
                }

                GLint prevUnpackAlign = 4;
                glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevUnpackAlign);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

                if ((buffer->getGPUAccess() & kGPUUnorderedAccess) != 0)
                {
                    if (isArray)
                    {
                        glTexStorage3D(GL_TEXTURE_CUBE_MAP_ARRAY, mipLevels, internalFmt, desc.width, desc.height, faceCount);
                    }
                    else
                    {
                        glTexStorage2D(GL_TEXTURE_CUBE_MAP, mipLevels, internalFmt, desc.width, desc.height);
                    }

                    if (data != nullptr && bpp > 0)
                    {
                        if (hasFullMipData)
                        {
                            size_t offset = 0;
                            for (uint32_t face = 0; face < faceCount; ++face)
                            {
                                for (uint32_t level = 0; level < mipLevels; ++level)
                                {
                                    const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                                    const uint32_t mipH = std::max<uint32_t>(1, desc.height >> level);
                                    const size_t levelSize = static_cast<size_t>(mipW) * mipH * bpp;
                                    if (isArray)
                                    {
                                        glTexSubImage3D(GL_TEXTURE_CUBE_MAP_ARRAY, level, 0, 0, face,
                                            mipW, mipH, 1, pixelFmt, pixelType, data + offset);
                                    }
                                    else
                                    {
                                        glTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, level, 0, 0,
                                            mipW, mipH, pixelFmt, pixelType, data + offset);
                                    }
                                    offset += levelSize;
                                }
                            }
                        }
                        else if (src.DataSize >= mip0FaceBytes * faceCount)
                        {
                            for (uint32_t face = 0; face < faceCount; ++face)
                            {
                                const uint8_t *facePtr = data + face * mip0FaceBytes;
                                if (isArray)
                                {
                                    glTexSubImage3D(GL_TEXTURE_CUBE_MAP_ARRAY, 0, 0, 0, face,
                                        desc.width, desc.height, 1, pixelFmt, pixelType, facePtr);
                                }
                                else
                                {
                                    glTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, 0, 0,
                                        desc.width, desc.height, pixelFmt, pixelType, facePtr);
                                }
                            }
                            if (mipLevels > 1)
                            {
                                glGenerateMipmap(target);
                            }
                        }
                    }

                    glTexParameteri(target, GL_TEXTURE_MIN_FILTER,
                        mipLevels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
                }
                else if (isArray)
                {
                    for (uint32_t level = 0; level < mipLevels; ++level)
                    {
                        const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                        const uint32_t mipH = std::max<uint32_t>(1, desc.height >> level);
                        glTexImage3D(GL_TEXTURE_CUBE_MAP_ARRAY, level, internalFmt,
                            mipW, mipH, faceCount, 0, pixelFmt, pixelType, nullptr);
                    }

                    if (hasFullMipData)
                    {
                        size_t offset = 0;
                        for (uint32_t face = 0; face < faceCount; ++face)
                        {
                            for (uint32_t level = 0; level < mipLevels; ++level)
                            {
                                const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                                const uint32_t mipH = std::max<uint32_t>(1, desc.height >> level);
                                const size_t levelSize = static_cast<size_t>(mipW) * mipH * bpp;
                                glTexSubImage3D(GL_TEXTURE_CUBE_MAP_ARRAY, level, 0, 0, face,
                                    mipW, mipH, 1, pixelFmt, pixelType, data + offset);
                                offset += levelSize;
                            }
                        }
                        glTexParameteri(target, GL_TEXTURE_BASE_LEVEL, 0);
                        glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(mipLevels - 1));
                        glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                    }
                    else if (data != nullptr && bpp > 0 && src.DataSize >= mip0FaceBytes * faceCount)
                    {
                        for (uint32_t face = 0; face < faceCount; ++face)
                        {
                            glTexSubImage3D(GL_TEXTURE_CUBE_MAP_ARRAY, 0, 0, 0, face,
                                desc.width, desc.height, 1, pixelFmt, pixelType, data + face * mip0FaceBytes);
                        }
                        if (desc.mipmaps == 0 || mipLevels > 1)
                        {
                            glGenerateMipmap(target);
                            glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                        }
                        else
                        {
                            glTexParameteri(target, GL_TEXTURE_BASE_LEVEL, 0);
                            glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, 0);
                            glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                        }
                    }
                    else
                    {
                        glTexParameteri(target, GL_TEXTURE_BASE_LEVEL, 0);
                        glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(mipLevels - 1));
                        glTexParameteri(target, GL_TEXTURE_MIN_FILTER,
                            mipLevels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
                    }
                }
                else
                {
                    if (hasFullMipData)
                    {
                        size_t offset = 0;
                        for (uint32_t face = 0; face < PixelBufferCubemap::FACE_COUNT; ++face)
                        {
                            for (uint32_t level = 0; level < mipLevels; ++level)
                            {
                                const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                                const uint32_t mipH = std::max<uint32_t>(1, desc.height >> level);
                                const size_t levelSize = static_cast<size_t>(mipW) * mipH * bpp;
                                glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, level,
                                    internalFmt, mipW, mipH, 0, pixelFmt, pixelType, data + offset);
                                offset += levelSize;
                            }
                        }
                        glTexParameteri(target, GL_TEXTURE_BASE_LEVEL, 0);
                        glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(mipLevels - 1));
                        glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                    }
                    else
                    {
                        for (uint32_t level = 0; level < mipLevels; ++level)
                        {
                            const uint32_t mipW = std::max<uint32_t>(1, desc.width >> level);
                            const uint32_t mipH = std::max<uint32_t>(1, desc.height >> level);
                            for (uint32_t face = 0; face < PixelBufferCubemap::FACE_COUNT; ++face)
                            {
                                const uint8_t *facePtr = (level == 0 && data != nullptr && src.DataSize >= mip0FaceBytes * PixelBufferCubemap::FACE_COUNT)
                                    ? (data + face * mip0FaceBytes)
                                    : nullptr;
                                glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, level,
                                    internalFmt, mipW, mipH, 0, pixelFmt, pixelType, facePtr);
                            }
                        }

                        if (data != nullptr && (desc.mipmaps == 0 || mipLevels > 1))
                        {
                            glGenerateMipmap(target);
                            glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                        }
                        else
                        {
                            glTexParameteri(target, GL_TEXTURE_BASE_LEVEL, 0);
                            glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(mipLevels - 1));
                            glTexParameteri(target, GL_TEXTURE_MIN_FILTER,
                                mipLevels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
                        }
                    }
                }

                glPixelStorei(GL_UNPACK_ALIGNMENT, prevUnpackAlign);
                glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexParameteri(target, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
                applyIntegerFormatFilter(target, desc.format);
                glBindTexture(target, 0);
            } while (false);

            const GLenum glErr = collectGLError();
            if (glErr != GL_NO_ERROR)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "createPixelBufferCubemap : OpenGL error 0x%04X !", glErr);
                ret = T3D_ERR_GL4_CREATE_TEXTURE;
            }

            if (T3D_SUCCEEDED(ret))
            {
                glBuffer->setCreationState(RHIResource::CreationState::kReady, T3D_OK);
            }
            else
            {
                for (auto &item : glBuffer->GLViews)
                {
                    GL_SAFE_DELETE_TEXTURE(item.second);
                }
                glBuffer->GLViews.clear();
                GL_SAFE_DELETE_TEXTURE(glBuffer->GLTexture);
                reportResourceCreationFailure(glBuffer.get(), ret, debugName,
                    "GL4 createPixelBufferCubemap failed on RHI execution");
            }

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, PixelBufferCubemapPtr(buffer), srcDesc, debugName);
        if (T3D_FAILED(ret) || glBuffer->isFailed()) { glBuffer = nullptr; }
        return glBuffer;
    }

    //--------------------------------------------------------------------------
    // Vertex Shader
    //--------------------------------------------------------------------------

    RHIShaderPtr GL4Context::createVertexShader(ShaderVariant *shader)
    {
        GL4VertexShaderPtr glShader = GL4VertexShader::create();

        size_t bytecodeLength = 0;
        const char *bytecode = shader->getBytesCode(bytecodeLength);

        // 复制 shader 源码，确保渲染线程执行时数据有效
        String shaderSource(bytecode, bytecodeLength);

        auto lambda = [this](const GL4VertexShaderPtr &glShader, String shaderSource)
        {
            TResult ret = T3D_OK;

            do
            {
                const char *src = shaderSource.c_str();
                GLint len = static_cast<GLint>(shaderSource.size());

                glShader->GLShaderHandle = glCreateShader(GL_VERTEX_SHADER);
                glShaderSource(glShader->GLShaderHandle, 1, &src, &len);
                glCompileShader(glShader->GLShaderHandle);

                GLint compiled = 0;
                glGetShaderiv(glShader->GLShaderHandle, GL_COMPILE_STATUS, &compiled);
                if (!compiled)
                {
                    GLint logLen = 0;
                    glGetShaderiv(glShader->GLShaderHandle, GL_INFO_LOG_LENGTH, &logLen);
                    if (logLen > 0)
                    {
                        TArray<char> log(logLen + 1, 0);
                        glGetShaderInfoLog(glShader->GLShaderHandle, logLen, nullptr, log.data());
                        T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "Vertex shader compile error: %s", log.data());
                    }
                    GL_SAFE_DELETE_SHADER(glShader->GLShaderHandle);
                    ret = T3D_ERR_GL4_COMPILE_SHADER;
                    break;
                }

                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::createVertexShader");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glShader, shaderSource);
        if (T3D_FAILED(ret)) { return nullptr; }
        return glShader;
    }

    //--------------------------------------------------------------------------

    // GL 对象的名字是在 RHI 线程执行创建命令时才写进 RHI 资源的。命令是按入队顺序
    // 执行的，所以在 lambda 里取句柄一定拿得到；但在主线程入队之前取，就可能读到还
    // 没被写过的 0——资源创建和使用落在同一批命令里时必然如此。句柄必须在 lambda
    // 内部解析。
    static GLuint getGLShaderHandle(ShaderVariant *variant)
    {
        if (variant == nullptr)
        {
            return 0;
        }

        GL4Shader *glShader = static_cast<GL4Shader*>(variant->getRHIShader());
        return (glShader != nullptr) ? glShader->GLShaderHandle : 0;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setVertexShader(ShaderVariant *shader)
    {
        return attachGraphicsShader(shader, mCurrentVSVariant, GL_VERTEX_SHADER);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setVSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return stageConstantBuffers(kTexStageVS, startSlot, buffers, ranges, "setVSConstantBuffers");
    }

    TResult GL4Context::setVSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        return stageConstantBuffer(kTexStageVS, slot, buffer, range, "setVSConstantBuffer");
    }

    TResult GL4Context::setVSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return bindPixelBuffers(kTexStageVS, startSlot, buffers, subresources, "setVSPixelBuffers");
    }

    TResult GL4Context::setVSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return bindSamplers(kTexStageVS, startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    // Pixel Shader
    //--------------------------------------------------------------------------

    RHIShaderPtr GL4Context::createPixelShader(ShaderVariant *shader)
    {
        GL4PixelShaderPtr glShader = GL4PixelShader::create();

        size_t bytecodeLength = 0;
        const char *bytecode = shader->getBytesCode(bytecodeLength);

        String shaderSource(bytecode, bytecodeLength);

        auto lambda = [this](const GL4PixelShaderPtr &glShader, String shaderSource)
        {
            TResult ret = T3D_OK;

            do
            {
                const char *src = shaderSource.c_str();
                GLint len = static_cast<GLint>(shaderSource.size());

                glShader->GLShaderHandle = glCreateShader(GL_FRAGMENT_SHADER);
                glShaderSource(glShader->GLShaderHandle, 1, &src, &len);
                glCompileShader(glShader->GLShaderHandle);

                GLint compiled = 0;
                glGetShaderiv(glShader->GLShaderHandle, GL_COMPILE_STATUS, &compiled);
                if (!compiled)
                {
                    GLint logLen = 0;
                    glGetShaderiv(glShader->GLShaderHandle, GL_INFO_LOG_LENGTH, &logLen);
                    if (logLen > 0)
                    {
                        TArray<char> log(logLen + 1, 0);
                        glGetShaderInfoLog(glShader->GLShaderHandle, logLen, nullptr, log.data());
                        T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "Pixel shader compile error: %s", log.data());
                    }
                    GL_SAFE_DELETE_SHADER(glShader->GLShaderHandle);
                    ret = T3D_ERR_GL4_COMPILE_SHADER;
                    break;
                }

                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::createPixelShader");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glShader, shaderSource);
        if (T3D_FAILED(ret)) { return nullptr; }
        return glShader;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setPixelShader(ShaderVariant *shader)
    {
        return attachGraphicsShader(shader, mCurrentPSVariant, GL_FRAGMENT_SHADER);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setPSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return stageConstantBuffers(kTexStagePS, startSlot, buffers, ranges, "setPSConstantBuffers");
    }

    TResult GL4Context::setPSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        return stageConstantBuffer(kTexStagePS, slot, buffer, range, "setPSConstantBuffer");
    }

    TResult GL4Context::setPSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return bindPixelBuffers(kTexStagePS, startSlot, buffers, subresources, "setPSPixelBuffers");
    }

    TResult GL4Context::setPSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return bindSamplers(kTexStagePS, startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    // Hull Shader (Tessellation Control, GL 4.0+)
    //--------------------------------------------------------------------------

    RHIShaderPtr GL4Context::createHullShader(ShaderVariant *shader)
    {
        GL4HullShaderPtr glShader = GL4HullShader::create();

        size_t bytecodeLength = 0;
        const char *bytecode = shader->getBytesCode(bytecodeLength);
        String shaderSource(bytecode, bytecodeLength);

        auto lambda = [this](const GL4HullShaderPtr &glShader, String shaderSource)
        {
            return compileGLSLShader(GL_TESS_CONTROL_SHADER, shaderSource, glShader->GLShaderHandle, "Hull");
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glShader, shaderSource);
        if (T3D_FAILED(ret)) { return nullptr; }
        return glShader;
    }

    TResult GL4Context::setHullShader(ShaderVariant *shader)
    {
        return attachGraphicsShader(shader, mCurrentHSVariant, GL_TESS_CONTROL_SHADER);
    }

    TResult GL4Context::setHSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return stageConstantBuffers(kTexStageHS, startSlot, buffers, ranges, "setHSConstantBuffers");
    }

    TResult GL4Context::setHSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        return stageConstantBuffer(kTexStageHS, slot, buffer, range, "setHSConstantBuffer");
    }

    TResult GL4Context::setHSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return bindPixelBuffers(kTexStageHS, startSlot, buffers, subresources, "setHSPixelBuffers");
    }

    TResult GL4Context::setHSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return bindSamplers(kTexStageHS, startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    // Domain Shader (Tessellation Evaluation, GL 4.0+)
    //--------------------------------------------------------------------------

    RHIShaderPtr GL4Context::createDomainShader(ShaderVariant *shader)
    {
        GL4DomainShaderPtr glShader = GL4DomainShader::create();

        size_t bytecodeLength = 0;
        const char *bytecode = shader->getBytesCode(bytecodeLength);
        String shaderSource(bytecode, bytecodeLength);

        auto lambda = [this](const GL4DomainShaderPtr &glShader, String shaderSource)
        {
            return compileGLSLShader(GL_TESS_EVALUATION_SHADER, shaderSource, glShader->GLShaderHandle, "Domain");
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glShader, shaderSource);
        if (T3D_FAILED(ret)) { return nullptr; }
        return glShader;
    }

    TResult GL4Context::setDomainShader(ShaderVariant *shader)
    {
        return attachGraphicsShader(shader, mCurrentDSVariant, GL_TESS_EVALUATION_SHADER);
    }

    TResult GL4Context::setDSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return stageConstantBuffers(kTexStageDS, startSlot, buffers, ranges, "setDSConstantBuffers");
    }

    TResult GL4Context::setDSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        return stageConstantBuffer(kTexStageDS, slot, buffer, range, "setDSConstantBuffer");
    }

    TResult GL4Context::setDSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return bindPixelBuffers(kTexStageDS, startSlot, buffers, subresources, "setDSPixelBuffers");
    }

    TResult GL4Context::setDSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return bindSamplers(kTexStageDS, startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    // Geometry Shader
    //--------------------------------------------------------------------------

    RHIShaderPtr GL4Context::createGeometryShader(ShaderVariant *shader)
    {
        GL4GeometryShaderPtr glShader = GL4GeometryShader::create();

        size_t bytecodeLength = 0;
        const char *bytecode = shader->getBytesCode(bytecodeLength);

        String shaderSource(bytecode, bytecodeLength);

        auto lambda = [this](const GL4GeometryShaderPtr &glShader, String shaderSource)
        {
            TResult ret = T3D_OK;

            do
            {
                const char *src = shaderSource.c_str();
                GLint len = static_cast<GLint>(shaderSource.size());

                glShader->GLShaderHandle = glCreateShader(GL_GEOMETRY_SHADER);
                glShaderSource(glShader->GLShaderHandle, 1, &src, &len);
                glCompileShader(glShader->GLShaderHandle);

                GLint compiled = 0;
                glGetShaderiv(glShader->GLShaderHandle, GL_COMPILE_STATUS, &compiled);
                if (!compiled)
                {
                    GLint logLen = 0;
                    glGetShaderiv(glShader->GLShaderHandle, GL_INFO_LOG_LENGTH, &logLen);
                    if (logLen > 0)
                    {
                        TArray<char> log(logLen + 1, 0);
                        glGetShaderInfoLog(glShader->GLShaderHandle, logLen, nullptr, log.data());
                        T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "Geometry shader compile error: %s", log.data());
                    }
                    GL_SAFE_DELETE_SHADER(glShader->GLShaderHandle);
                    ret = T3D_ERR_GL4_COMPILE_SHADER;
                    break;
                }

                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::createGeometryShader");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glShader, shaderSource);
        if (T3D_FAILED(ret)) { return nullptr; }
        return glShader;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setGeometryShader(ShaderVariant *shader)
    {
        return attachGraphicsShader(shader, mCurrentGSVariant, GL_GEOMETRY_SHADER);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setGSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return stageConstantBuffers(kTexStageGS, startSlot, buffers, ranges, "setGSConstantBuffers");
    }

    TResult GL4Context::setGSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        return stageConstantBuffer(kTexStageGS, slot, buffer, range, "setGSConstantBuffer");
    }

    TResult GL4Context::setGSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return bindPixelBuffers(kTexStageGS, startSlot, buffers, subresources, "setGSPixelBuffers");
    }

    TResult GL4Context::setGSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return bindSamplers(kTexStageGS, startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    // Compute Shader (GL 4.3+)
    //--------------------------------------------------------------------------

    RHIShaderPtr GL4Context::createComputeShader(ShaderVariant *shader)
    {
        if (!mCapabilities.supportsCompute)
        {
            T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "Compute shader requires OpenGL 4.3+");
            return nullptr;
        }

        GL4ComputeShaderPtr glShader = GL4ComputeShader::create();

        size_t bytecodeLength = 0;
        const char *bytecode = shader->getBytesCode(bytecodeLength);
        String shaderSource(bytecode, bytecodeLength);

        auto lambda = [this](const GL4ComputeShaderPtr &glShader, String shaderSource)
        {
            return compileGLSLShader(GL_COMPUTE_SHADER, shaderSource, glShader->GLShaderHandle, "Compute");
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glShader, shaderSource);
        if (T3D_FAILED(ret)) { return nullptr; }
        return glShader;
    }

    TResult GL4Context::setComputeShader(ShaderVariant *shader)
    {
        if (shader == nullptr)
        {
            auto lambda = [this]()
            {
                if (mCurrentCSVariant != nullptr)
                {
                    mUBOStructureDirty = true;
                }
                mCurrentCSVariant = nullptr;
                mCurrentComputeShader = 0;
                mCurrentComputeProgram = 0;
                mComputeProgramDirty = false;
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda);
        }

        auto lambda = [this](const ShaderVariantPtr &variant)
        {
            if (mCurrentCSVariant != variant)
            {
                mUBOStructureDirty = true;
            }
            mCurrentCSVariant = variant;

            const GLuint shaderHandle = getGLShaderHandle(variant.get());
            if (shaderHandle != mCurrentComputeShader || mCurrentComputeProgram == 0)
            {
                mCurrentComputeShader = shaderHandle;
                mComputeProgramDirty = true;
            }
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, ShaderVariantPtr(shader));
    }

    TResult GL4Context::setCSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return stageConstantBuffers(kTexStageCS, startSlot, buffers, ranges, "setCSConstantBuffers");
    }

    TResult GL4Context::setCSConstantBuffer(uint32_t slot, ConstantBuffer *buffer, const ConstantBufferRange &range)
    {
        return stageConstantBuffer(kTexStageCS, slot, buffer, range, "setCSConstantBuffer");
    }

    TResult GL4Context::setCSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return bindPixelBuffers(kTexStageCS, startSlot, buffers, subresources, "setCSPixelBuffers");
    }

    TResult GL4Context::setCSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return bindSamplers(kTexStageCS, startSlot, samplers);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setPrimitiveType(PrimitiveType primitive)
    {
        GLenum glPrimitive = GL4Mapping::get(primitive);

        auto lambda = [this](GLenum glPrimitive)
        {
            TResult ret = T3D_OK;

            do
            {
                mPrimitiveType = glPrimitive;
                applyMultisampleState();
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, glPrimitive);
    }

    //--------------------------------------------------------------------------

    void GL4Context::applyMultisampleState()
    {
        bool isLine = (mRasterFillMode == GL_LINE);
        switch (mPrimitiveType)
        {
        case GL_LINES:
        case GL_LINE_STRIP:
        case GL_LINE_LOOP:
        case GL_LINES_ADJACENCY:
        case GL_LINE_STRIP_ADJACENCY:
            isLine = true;
            break;
        default:
            break;
        }

        // GL 开着 GL_MULTISAMPLE 时会忽略 GL_LINE_SMOOTH，所以 alpha 抗锯齿线和走样线都要关掉多重采样
        const bool singleSampleLine = isLine && !mRasterMultisample;
        if (singleSampleLine)
            glDisable(GL_MULTISAMPLE);
        else
            glEnable(GL_MULTISAMPLE);

        if (singleSampleLine && mRasterAntialiasedLine)
            glEnable(GL_LINE_SMOOTH);
        else
            glDisable(GL_LINE_SMOOTH);
    }

    //--------------------------------------------------------------------------

    uint32_t GL4Context::getGraphicsStageIndex(GLenum stageType)
    {
        switch (stageType)
        {
        case GL_VERTEX_SHADER:          return kStageVS;
        case GL_TESS_CONTROL_SHADER:    return kStageHS;
        case GL_TESS_EVALUATION_SHADER: return kStageDS;
        case GL_GEOMETRY_SHADER:        return kStageGS;
        case GL_FRAGMENT_SHADER:        return kStagePS;
        default:                        return kStageCount;
        }
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::linkProgram(GLuint program, const char *tag, bool isCompute)
    {
        glLinkProgram(program);

        GLint linked = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
        if (!linked)
        {
            GLint logLen = 0;
            glGetProgramiv(program, GL_INFO_LOG_LENGTH, &logLen);
            if (logLen > 0)
            {
                TArray<char> log(logLen + 1, 0);
                glGetProgramInfoLog(program, logLen, nullptr, log.data());
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s program link error: %s", tag, log.data());
            }
            return T3D_ERR_GL4_LINK_PROGRAM;
        }

        // uniform block 绑定和 sampler uniform 都存在 program 对象里，链接后设一次即可
        GLint numBlocks = 0;
        glGetProgramiv(program, GL_ACTIVE_UNIFORM_BLOCKS, &numBlocks);
        TArray<ProgramUBO> &blocks = mProgramUBONames[program];
        blocks.clear();
        blocks.reserve(numBlocks);
        for (GLint i = 0; i < numBlocks; ++i)
        {
            char blockName[256] = {};
            GLsizei nameLen = 0;
            glGetActiveUniformBlockName(program, i, sizeof(blockName), &nameLen, blockName);

            ProgramUBO block;
            block.name = blockName;
            if (StringUtil::startsWith(block.name, "type_"))
            {
                block.name = block.name.substr(5);
            }
            block.nameHash = std::hash<String>{}(block.name);

            // 只认真正读这个 block 的阶段：其他阶段槽位上残留的同名 CB（比如上一个 PS 留下的）
            // D3D11 下不会被读到，GL 这里也不能让它顶掉本阶段的 CB
            const struct { GLenum query; TextureUnitStage stage; } refs[] = {
                { GL_UNIFORM_BLOCK_REFERENCED_BY_VERTEX_SHADER, kTexStageVS },
                { GL_UNIFORM_BLOCK_REFERENCED_BY_TESS_CONTROL_SHADER, kTexStageHS },
                { GL_UNIFORM_BLOCK_REFERENCED_BY_TESS_EVALUATION_SHADER, kTexStageDS },
                { GL_UNIFORM_BLOCK_REFERENCED_BY_GEOMETRY_SHADER, kTexStageGS },
                { GL_UNIFORM_BLOCK_REFERENCED_BY_FRAGMENT_SHADER, kTexStagePS },
                { GL_UNIFORM_BLOCK_REFERENCED_BY_COMPUTE_SHADER, kTexStageCS },
            };
            for (const auto &ref : refs)
            {
                if ((ref.stage == kTexStageCS) != isCompute)
                {
                    continue;
                }
                GLint referenced = GL_FALSE;
                glGetActiveUniformBlockiv(program, static_cast<GLuint>(i), ref.query, &referenced);
                if (referenced != GL_FALSE)
                {
                    block.stageMask |= 1u << static_cast<uint32_t>(ref.stage);
                }
            }
            blocks.push_back(std::move(block));

            glUniformBlockBinding(program, i, static_cast<GLuint>(i));
        }

        glUseProgram(program);
        mActiveGLProgram = program;
        setupSamplerBindings(program, isCompute);
        setupStorageBlockBindings(program, isCompute);
        if (!isCompute)
        {
            setupVertexInputs(program);
        }

        GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::linkProgram");
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::ensureProgramLinked()
    {
        if (mProgramDirty)
        {
            mProgramDirty = false;
            mProgramLinkFailed = false;
            mCurrentProgram = 0;

            bool hasShader = false;
            for (GLuint handle : mStageShaders)
            {
                hasShader = hasShader || (handle != 0);
            }

            if (hasShader)
            {
                auto it = mGraphicsProgramCache.find(mStageShaders);
                if (it != mGraphicsProgramCache.end())
                {
                    mCurrentProgram = it->second;
                    mProgramLinkFailed = (it->second == 0);
                }
                else
                {
                    GLuint program = glCreateProgram();
                    for (GLuint handle : mStageShaders)
                    {
                        if (handle != 0)
                        {
                            glAttachShader(program, handle);
                        }
                    }

                    if (T3D_FAILED(linkProgram(program, "Graphics", false)))
                    {
                        mProgramUBONames.erase(program);
                        mProgramSamplerUnits.erase(program);
                        mProgramStorageBlocks.erase(program);
                        mProgramVertexInputs.erase(program);
                        GL_SAFE_DELETE_PROGRAM(program);
                        mProgramLinkFailed = true;
                    }
                    mGraphicsProgramCache[mStageShaders] = program;
                    mCurrentProgram = program;
                }
            }
        }

        if (mProgramLinkFailed)
            return T3D_ERR_GL4_LINK_PROGRAM;

        if (mCurrentProgram == 0)
            return T3D_OK;

        // 即使 program 没变也要走一遍：中间若夹了 dispatch，compute program 会把
        // 同一批 UNIFORM_BUFFER binding point 抢走，不重绑就会读到 compute 的 CB。
        if (mActiveGLProgram != mCurrentProgram)
        {
            glUseProgram(mCurrentProgram);
            mActiveGLProgram = mCurrentProgram;
        }
        bindPendingUniformBlocks(mCurrentProgram, false);
        bindPendingTextures(mCurrentProgram);
        bindPendingStorageBuffers(mCurrentProgram);
        applyVertexLayout(mCurrentProgram);
#if defined(T3D_DEBUG)
        validateVertexInputs(mCurrentProgram);
#endif

        GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::ensureProgramLinked");
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::ensureComputeProgramLinked()
    {
        if (mComputeProgramDirty)
        {
            mComputeProgramDirty = false;
            mCurrentComputeProgram = 0;

            if (mCurrentComputeShader != 0)
            {
                auto it = mComputeProgramCache.find(mCurrentComputeShader);
                if (it != mComputeProgramCache.end())
                {
                    mCurrentComputeProgram = it->second;
                }
                else
                {
                    GLuint program = glCreateProgram();
                    glAttachShader(program, mCurrentComputeShader);
                    if (T3D_FAILED(linkProgram(program, "Compute", true)))
                    {
                        mProgramUBONames.erase(program);
                        mProgramSamplerUnits.erase(program);
                        mProgramStorageBlocks.erase(program);
                        GL_SAFE_DELETE_PROGRAM(program);
                    }
                    mComputeProgramCache[mCurrentComputeShader] = program;
                    mCurrentComputeProgram = program;
                }
            }
        }

        if (mCurrentComputeProgram == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "ensureComputeProgramLinked: no valid compute program bound !");
            return T3D_ERR_GL4_LINK_PROGRAM;
        }

        if (mActiveGLProgram != mCurrentComputeProgram)
        {
            glUseProgram(mCurrentComputeProgram);
            mActiveGLProgram = mCurrentComputeProgram;
        }
        bindPendingUniformBlocks(mCurrentComputeProgram, true);
        bindPendingTextures(mCurrentComputeProgram);
        bindPendingStorageBuffers(mCurrentComputeProgram);

        GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::ensureComputeProgramLinked");
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::render(uint32_t indexCount, uint32_t startIndex, uint32_t baseVertex)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_GL4RENDERER, "render",
            mCurrentBlendUsesDualSource, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](uint32_t indexCount, uint32_t startIndex, uint32_t baseVertex)
        {
            TResult ret = T3D_OK;

            do
            {
                ret = ensureProgramLinked();
                if (T3D_FAILED(ret))
                    break;

                const void *offset = reinterpret_cast<const void*>((uintptr_t)(startIndex * mIndexSize));

#if defined(T3D_DEBUG)
                // Safety check: verify EBO is bound before issuing indexed draw
                GLint boundEBO = 0;
                glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &boundEBO);
                if (boundEBO == 0)
                {
                    T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::render(indexed): No EBO bound! Skipping draw to avoid crash.");
                    ret = T3D_ERR_GL4_INVALID_USAGE;
                    break;
                }
#endif

                glDrawElementsBaseVertex(mPrimitiveType, indexCount, mIndexType, offset, baseVertex);
                markBoundColorBuffersResolveDirty();

                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::render(indexed)");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, indexCount, startIndex, baseVertex);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::render(uint32_t vertexCount, uint32_t startVertex)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_GL4RENDERER, "render",
            mCurrentBlendUsesDualSource, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](uint32_t vertexCount, uint32_t startVertex)
        {
            TResult ret = T3D_OK;

            do
            {
                ret = ensureProgramLinked();
                if (T3D_FAILED(ret))
                    break;

                glDrawArrays(mPrimitiveType, startVertex, vertexCount);
                markBoundColorBuffersResolveDirty();

                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::render(non-indexed)");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, vertexCount, startVertex);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::renderIndexedInstanced(uint32_t indexCount, uint32_t instanceCount,
        uint32_t startIndex, int32_t baseVertex, uint32_t startInstance)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_GL4RENDERER, "renderIndexedInstanced",
            mCurrentBlendUsesDualSource, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (startInstance != 0 && !mCapabilities.supportsBaseInstance)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER,
                "renderIndexedInstanced() with non-zero startInstance requires GL 4.2+ !");
            return T3D_ERR_NOT_IMPLEMENT;
        }

        auto lambda = [this](uint32_t indexCount, uint32_t instanceCount, uint32_t startIndex, int32_t baseVertex, uint32_t startInstance)
        {
            TResult ret = T3D_OK;

            do
            {
                ret = ensureProgramLinked();
                if (T3D_FAILED(ret))
                    break;

                const void *offset = reinterpret_cast<const void*>((uintptr_t)(startIndex * mIndexSize));

                GLint boundEBO = 0;
                glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &boundEBO);
                if (boundEBO == 0)
                {
                    T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::renderIndexedInstanced(): No EBO bound! Skipping draw to avoid crash.");
                    ret = T3D_ERR_GL4_INVALID_USAGE;
                    break;
                }

                if (startInstance != 0)
                {
                    glDrawElementsInstancedBaseVertexBaseInstance(mPrimitiveType, indexCount,
                        mIndexType, offset, instanceCount, baseVertex, startInstance);
                }
                else
                {
                    glDrawElementsInstancedBaseVertex(mPrimitiveType, indexCount, mIndexType,
                        offset, instanceCount, baseVertex);
                }
                markBoundColorBuffersResolveDirty();

                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::renderIndexedInstanced");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, indexCount, instanceCount, startIndex, baseVertex, startInstance);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::renderInstanced(uint32_t vertexCount, uint32_t instanceCount,
        uint32_t startVertex, uint32_t startInstance)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_GL4RENDERER, "renderInstanced",
            mCurrentBlendUsesDualSource, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (startInstance != 0 && !mCapabilities.supportsBaseInstance)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER,
                "renderInstanced() with non-zero startInstance requires GL 4.2+ !");
            return T3D_ERR_NOT_IMPLEMENT;
        }

        auto lambda = [this](uint32_t vertexCount, uint32_t instanceCount, uint32_t startVertex, uint32_t startInstance)
        {
            TResult ret = T3D_OK;

            do
            {
                ret = ensureProgramLinked();
                if (T3D_FAILED(ret))
                    break;

                if (startInstance != 0)
                {
                    glDrawArraysInstancedBaseInstance(mPrimitiveType, startVertex, vertexCount,
                        instanceCount, startInstance);
                }
                else
                {
                    glDrawArraysInstanced(mPrimitiveType, startVertex, vertexCount, instanceCount);
                }
                markBoundColorBuffersResolveDirty();

                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::renderInstanced");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, vertexCount, instanceCount, startVertex, startInstance);
    }

    //--------------------------------------------------------------------------

    RHIStructuredBufferPtr GL4Context::createStructuredBuffer(StructuredBuffer *buffer)
    {
        if (!mCapabilities.supportsStructuredBuffer)
        {
            T3D_RHI_UNSUPPORTED_PTR(supportsStructuredBuffer);
        }

        if (buffer == nullptr)
        {
            return nullptr;
        }

        const StructuredBufferDesc &desc = buffer->getDescriptor();
        const bool isTyped = (desc.kind == StructuredBufferKind::kTyped);
        if ((isTyped && !checkCreateFormat("createStructuredBuffer", desc.format))
            || !checkCreateUsage("createStructuredBuffer", buffer, true))
        {
            return nullptr;
        }

        GL4StructuredBufferPtr glBuffer = GL4StructuredBuffer::create();
        const size_t byteWidth = buffer->getGPUSizeInBytes();
        const GLenum usage = GL4Mapping::getBufferUsage(buffer->getUsage(), buffer->getCPUAccessMode(), buffer->getGPUAccess());
        const bool hasCounter = desc.hasCounter || desc.isAppendConsume;
        const GLenum typedFormat = isTyped ? GL4Mapping::getInternalFormat(desc.format) : GL_RGBA8;

        glBuffer->Kind = desc.kind;
        glBuffer->GLInternalFormat = typedFormat;
        glBuffer->ElementCount = desc.elementCount;
        glBuffer->ElementSize = desc.elementSize;
        glBuffer->HasCounter = hasCounter;

        auto lambda = [this](const GL4StructuredBufferPtr &glBuffer, const StructuredBufferPtr &buffer,
            size_t byteWidth, GLenum usage, bool hasCounter, bool isTyped, GLenum typedFormat)
        {
            TResult ret = T3D_OK;

            do
            {
                const GLenum target = isTyped ? GL_TEXTURE_BUFFER : GL_SHADER_STORAGE_BUFFER;
                glGenBuffers(1, &glBuffer->GLBuffer);
                glBindBuffer(target, glBuffer->GLBuffer);
                glBufferData(target, (GLsizeiptr)byteWidth,
                    buffer->getBuffer().Data, usage);
                glBindBuffer(target, 0);

                if (isTyped)
                {
                    glGenTextures(1, &glBuffer->GLTextureBuffer);
                    glBindTexture(GL_TEXTURE_BUFFER, glBuffer->GLTextureBuffer);
                    glTexBuffer(GL_TEXTURE_BUFFER, typedFormat, glBuffer->GLBuffer);
                    glBindTexture(GL_TEXTURE_BUFFER, 0);
                }

                if (hasCounter)
                {
                    uint32_t zero = 0;
                    glGenBuffers(1, &glBuffer->GLCounterBuffer);
                    glBindBuffer(GL_ATOMIC_COUNTER_BUFFER, glBuffer->GLCounterBuffer);
                    glBufferData(GL_ATOMIC_COUNTER_BUFFER, sizeof(uint32_t), &zero, GL_DYNAMIC_COPY);
                    glBindBuffer(GL_ATOMIC_COUNTER_BUFFER, 0);
                }

                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::createStructuredBuffer");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, StructuredBufferPtr(buffer), byteWidth, usage, hasCounter, isTyped, typedFormat);
        if (T3D_FAILED(ret))
        {
            return nullptr;
        }

        return glBuffer;
    }

    TResult GL4Context::setVSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        return bindStructuredBuffers(kTexStageVS, startSlot, buffers);
    }

    TResult GL4Context::setPSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        return bindStructuredBuffers(kTexStagePS, startSlot, buffers);
    }

    TResult GL4Context::setCSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        return bindStructuredBuffers(kTexStageCS, startSlot, buffers);
    }

    TResult GL4Context::checkUnorderedAccessBindingLimits(uint32_t startSlot, const UnorderedAccessBuffers &buffers,
        const char *func) const
    {
        // 槽位范围按 SSBO 上限（maxUnorderedAccessSlots）校验，image 与计数器只对实际用到它们的槽校验
        const uint32_t maxImageUnits = mCapabilities.maxImageUnorderedAccessSlots;
        const uint32_t maxCounterBindings = mCapabilities.maxCounterUnorderedAccessSlots;

        for (uint32_t i = 0; i < buffers.size(); ++i)
        {
            const uint32_t slot = startSlot + i;
            RenderBuffer *rb = buffers[i].get();
            if (rb == nullptr)
            {
                continue;
            }

            if ((rb->getGPUAccess() & kGPUUnorderedAccess) == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : resource at slot [%u] was not created with kGPUUnorderedAccess !",
                    func, slot);
                return T3D_ERR_INVALID_PARAM;
            }

            bool usesImage = false;
            bool usesCounter = false;
            switch (rb->getType())
            {
            case RenderResource::Type::kPixelBuffer1D:
            case RenderResource::Type::kPixelBuffer2D:
            case RenderResource::Type::kPixelBuffer3D:
            case RenderResource::Type::kPixelBufferCubemap:
                usesImage = true;
                break;
            case RenderResource::Type::kStructuredBuffer:
                {
                    const StructuredBuffer *sb = static_cast<const StructuredBuffer*>(rb);
                    usesImage = (sb->getDescriptor().kind == StructuredBufferKind::kTyped);
                    usesCounter = sb->hasUAVCounter();
                }
                break;
            default:
                break;
            }

            if (usesImage && slot >= maxImageUnits)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : image resource at slot [%u] exceeds the %u available image units !",
                    func, slot, maxImageUnits);
                return T3D_ERR_INVALID_PARAM;
            }

            if (usesCounter && slot >= maxCounterBindings)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : counter buffer at slot [%u] exceeds the %u available atomic "
                    "counter bindings !", func, slot, maxCounterBindings);
                return T3D_ERR_INVALID_PARAM;
            }
        }

        return T3D_OK;
    }

    TResult GL4Context::bindUnorderedAccessBuffers(bool isPS, uint32_t startSlot, const UnorderedAccessBuffers &buffers,
        const UAVInitialCounts &initialCounts, const TextureSubresources &subresources, const char *func)
    {
        TResult ret = T3D_OK;

        const uint32_t maxImageUnits = mCapabilities.maxImageUnorderedAccessSlots;
        const uint32_t maxCounterBindings = mCapabilities.maxCounterUnorderedAccessSlots;
        UnorderedAccessBuffers &table = isPS ? mPSUAVs : mCSUAVs;
        TMap<uint32_t, GLuint> &images = isPS ? mBoundPSImages : mBoundCSImages;
        TMap<uint32_t, GLuint> &otherImages = isPS ? mBoundCSImages : mBoundPSImages;
        mSSBODirty = true;

        // image unit 是全局的，槽位被另一个阶段占着时不去动它
        auto unbindImage = [&](uint32_t slot)
        {
            if (slot < maxImageUnits && otherImages.count(slot) == 0)
            {
                glBindImageTexture(slot, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA8);
            }
            images.erase(slot);
        };

        auto unbindCounter = [maxCounterBindings](uint32_t slot)
        {
            if (slot < maxCounterBindings)
            {
                glBindBufferBase(GL_ATOMIC_COUNTER_BUFFER, slot, 0);
            }
        };

        do
        {
            if (table.size() < startSlot + buffers.size())
            {
                table.resize(startSlot + buffers.size());
            }

            for (uint32_t i = 0; i < buffers.size(); ++i)
            {
                const uint32_t slot = startSlot + i;
                RenderBuffer *rb = buffers[i].get();

                if (rb == nullptr || rb->getRHIResource() == nullptr)
                {
                    table[slot] = nullptr;
                    setLegacyStorageBuffer(slot, nullptr);
                    unbindCounter(slot);
                    unbindImage(slot);
                    continue;
                }

                table[slot] = buffers[i];

                GLuint imgTex = 0;
                GLenum imgFmt = GL_RGBA8;
                GLboolean imgLayered = GL_FALSE;
                if (getGLImageInfo(rb, imgTex, imgFmt, imgLayered))
                {
                    if (imgTex == 0)
                    {
                        T3D_LOG_ERROR(LOG_TAG_GL4RENDERER,
                            "%s : texture at slot [%u] is not valid for image load/store (MSAA not supported) !",
                            func, slot);
                        ret = T3D_ERR_INVALID_PARAM;
                        break;
                    }

                    GLint imgLevel = 0;
                    if (!subresources.empty() && !subresources[i].isDefault())
                    {
                        // 部分层走纹理视图并整体绑定，shader 侧维度与 D3D11 的 RWTexture2DArray 一致
                        GLenum viewTarget = GL_TEXTURE_2D;
                        if (!getGLSubresourceTexture(rb, subresources[i], true, imgTex, viewTarget, imgLevel, func))
                        {
                            ret = T3D_ERR_INVALID_PARAM;
                            break;
                        }
                        imgLayered = (viewTarget != GL_TEXTURE_2D && viewTarget != GL_TEXTURE_1D) ? GL_TRUE : GL_FALSE;
                    }

                    if (otherImages.erase(slot) > 0)
                    {
                        T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "%s : image unit [%u] was bound by the %s stage and is "
                            "replaced, GL image units are shared by all stages", func, slot, isPS ? "compute" : "pixel");
                    }

                    setLegacyStorageBuffer(slot, nullptr);
                    unbindCounter(slot);
                    glBindImageTexture(slot, imgTex, imgLevel, imgLayered, 0, GL_READ_WRITE, imgFmt);
                    images[slot] = imgTex;
                    continue;
                }

                GLuint counter = 0;
                bool hasCounter = false;

                if (rb->getRHIResource()->getResourceType() == RHIResource::ResourceType::kStructuredBuffer)
                {
                    GL4StructuredBuffer *glSB = static_cast<GL4StructuredBuffer*>(rb->getRHIResource().get());
                    counter = glSB->GLCounterBuffer;
                    hasCounter = glSB->HasCounter;
                }

                unbindImage(slot);
                setLegacyStorageBuffer(slot, buffers[i]);

                // 手写 GLSL 的计数器是与缓冲同 binding 的 atomic_uint；HLSLCross 生成的计数器是 SSBO 块，
                // draw / dispatch 时由 bindPendingStorageBuffers 绑定
                if (hasCounter && counter != 0)
                {
                    glBindBufferBase(GL_ATOMIC_COUNTER_BUFFER, slot, counter);
                    if (!initialCounts.empty() && initialCounts[i] != kKeepUAVCounter)
                    {
                        uint32_t count = initialCounts[i];
                        glNamedBufferSubData(counter, 0, sizeof(uint32_t), &count);
                    }
                }
                else
                {
                    unbindCounter(slot);
                }
            }

            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, func);
        } while (false);

        return ret;
    }

    TResult GL4Context::setCSUnorderedAccessBuffers(uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts, const TextureSubresources &subresources)
    {
        if (!mCapabilities.supportsUnorderedAccess)
        {
            T3D_RHI_UNSUPPORTED(supportsUnorderedAccess);
        }

        if (!initialCounts.empty() && initialCounts.size() != buffers.size())
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "setCSUnorderedAccessBuffers : initial count array "
                "size [%zu] does not match buffer count [%zu] !", initialCounts.size(), buffers.size());
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t maxSlots = mCapabilities.maxUnorderedAccessSlots;
        if ((uint64_t)startSlot + buffers.size() > maxSlots)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "setCSUnorderedAccessBuffers : slot range [%u, %llu) "
                "exceeds the %u available UAV slots !", startSlot,
                (unsigned long long)((uint64_t)startSlot + buffers.size()), maxSlots);
            return T3D_ERR_INVALID_PARAM;
        }

        TResult ret = checkUnorderedAccessBindingLimits(startSlot, buffers, "setCSUnorderedAccessBuffers");
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        if (!subresources.empty() && subresources.size() != buffers.size())
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "setCSUnorderedAccessBuffers : subresource array "
                "size [%zu] does not match buffer count [%zu] !", subresources.size(), buffers.size());
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](uint32_t startSlot, const UnorderedAccessBuffers &buffers,
            const UAVInitialCounts &initialCounts, const TextureSubresources &subresources)
        {
            return bindUnorderedAccessBuffers(false, startSlot, buffers, initialCounts, subresources,
                "GL4Context::setCSUnorderedAccessBuffers");
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, startSlot, buffers, initialCounts, subresources);
    }

    TResult GL4Context::setPSUnorderedAccessBuffers(uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts, const TextureSubresources &subresources)
    {
        if (!mCapabilities.supportsPixelShaderUnorderedAccess)
        {
            T3D_RHI_UNSUPPORTED(supportsPixelShaderUnorderedAccess);
        }

        // GL 的颜色输出与 image unit 不共用编号，槽位重叠检查只为与 D3D11 行为一致
        if (!mCapabilities.checkPSUnorderedAccessBuffers(LOG_TAG_GL4RENDERER, "setPSUnorderedAccessBuffers",
            mCurrentRenderTarget.get(), startSlot, buffers, initialCounts, subresources))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TResult ret = checkUnorderedAccessBindingLimits(startSlot, buffers, "setPSUnorderedAccessBuffers");
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        auto lambda = [this](uint32_t startSlot, const UnorderedAccessBuffers &buffers,
            const UAVInitialCounts &initialCounts, const TextureSubresources &subresources)
        {
            return bindUnorderedAccessBuffers(true, startSlot, buffers, initialCounts, subresources,
                "GL4Context::setPSUnorderedAccessBuffers");
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, startSlot, buffers, initialCounts, subresources);
    }

    void GL4Context::dropConflictingPSUAVs(uint32_t numColorOutputs)
    {
        const uint32_t count = std::min<uint32_t>(numColorOutputs, (uint32_t)mPSUAVs.size());
        const UnorderedAccessBuffers unbind(1, nullptr);
        for (uint32_t slot = 0; slot < count; ++slot)
        {
            if (mPSUAVs[slot] == nullptr)
            {
                continue;
            }
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "Pixel shader UAV at slot [%u] conflicts with %u color outputs "
                "and is unbound, pixel shader UAVs must start at u%u !", slot, numColorOutputs, numColorOutputs);
            bindUnorderedAccessBuffers(true, slot, unbind, UAVInitialCounts(), TextureSubresources(),
                "GL4Context::dropConflictingPSUAVs");
        }
    }

    TResult GL4Context::dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ)
    {
        if (!mCapabilities.supportsCompute)
        {
            T3D_RHI_UNSUPPORTED(supportsCompute);
        }

        if (groupCountX == 0 || groupCountY == 0 || groupCountZ == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "dispatch : group count [%u, %u, %u] must not contain zero !",
                groupCountX, groupCountY, groupCountZ);
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t *maxGroups = mCapabilities.maxDispatchGroupCount;
        if (groupCountX > maxGroups[0] || groupCountY > maxGroups[1] || groupCountZ > maxGroups[2])
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "dispatch : group count [%u, %u, %u] exceeds device "
                "limit [%u, %u, %u] !", groupCountX, groupCountY, groupCountZ,
                maxGroups[0], maxGroups[1], maxGroups[2]);
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) -> TResult
        {
            TResult ret = ensureComputeProgramLinked();
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            glDispatchCompute(groupCountX, groupCountY, groupCountZ);

            if (mCurrentProgram != 0)
            {
                glUseProgram(mCurrentProgram);
                mActiveGLProgram = mCurrentProgram;
            }

            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::dispatch");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, groupCountX, groupCountY, groupCountZ);
    }

    TResult GL4Context::dispatchIndirect(RenderBuffer *argsBuffer, size_t argsOffset)
    {
        if (!mCapabilities.supportsIndirectDispatch)
        {
            T3D_RHI_UNSUPPORTED(supportsIndirectDispatch);
        }

        TResult ret = validateIndirectArgs(argsBuffer, argsOffset, sizeof(DispatchIndirectArgs));
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        auto lambda = [this](const RenderBufferPtr &argsBuffer, GLintptr argsOffset) -> TResult
        {
            TResult ret = ensureComputeProgramLinked();
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            const GLuint glBuf = getGLBufferHandle(argsBuffer.get());
            if (glBuf == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "dispatchIndirect : underlying GL buffer is not ready !");
                return T3D_ERR_INVALID_POINTER;
            }

            glBindBuffer(GL_DISPATCH_INDIRECT_BUFFER, glBuf);
            glDispatchComputeIndirect(argsOffset);
            glBindBuffer(GL_DISPATCH_INDIRECT_BUFFER, 0);

            if (mCurrentProgram != 0)
            {
                glUseProgram(mCurrentProgram);
                mActiveGLProgram = mCurrentProgram;
            }

            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::dispatchIndirect");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(argsBuffer), (GLintptr)argsOffset);
    }

    TResult GL4Context::uavBarrier(const UnorderedAccessBuffers &buffers)
    {
        if (!mCapabilities.supportsUnorderedAccess)
        {
            T3D_RHI_UNSUPPORTED(supportsUnorderedAccess);
        }

        auto lambda = [this](const UnorderedAccessBuffers &buffers)
        {
            glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT
                | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT
                | GL_TEXTURE_FETCH_BARRIER_BIT
                | GL_TEXTURE_UPDATE_BARRIER_BIT
                | GL_FRAMEBUFFER_BARRIER_BIT
                | GL_ATOMIC_COUNTER_BARRIER_BIT
                | GL_COMMAND_BARRIER_BIT
                | GL_BUFFER_UPDATE_BARRIER_BIT
                | GL_PIXEL_BUFFER_BARRIER_BIT);

            if (buffers.empty())
            {
                for (const auto &kv : mBoundCSImages)
                {
                    glBindImageTexture(kv.first, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA8);
                }
                mBoundCSImages.clear();
            }
            else
            {
                for (const auto &buf : buffers)
                {
                    GLuint imgTex = 0;
                    GLenum imgFmt = GL_RGBA8;
                    GLboolean imgLayered = GL_FALSE;
                    if (!getGLImageInfo(buf.get(), imgTex, imgFmt, imgLayered) || imgTex == 0)
                    {
                        continue;
                    }

                    // 子资源 UAV 绑的是纹理视图，也算同一资源
                    const TMap<uint64_t, GLuint> *views = nullptr;
                    const RHIResource *rhiResource = buf->getRHIResource().get();
                    if (rhiResource->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
                    {
                        views = &static_cast<const GL4PixelBuffer2D *>(rhiResource)->GLViews;
                    }
                    else if (rhiResource->getResourceType() == RHIResource::ResourceType::kPixelBufferCubemap)
                    {
                        views = &static_cast<const GL4PixelBufferCubemap *>(rhiResource)->GLViews;
                    }
                    auto isSameResource = [imgTex, views](GLuint name)
                    {
                        if (name == imgTex)
                        {
                            return true;
                        }
                        if (views != nullptr)
                        {
                            for (const auto &view : *views)
                            {
                                if (view.second == name)
                                {
                                    return true;
                                }
                            }
                        }
                        return false;
                    };

                    for (auto it = mBoundCSImages.begin(); it != mBoundCSImages.end(); )
                    {
                        if (isSameResource(it->second))
                        {
                            glBindImageTexture(it->first, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA8);
                            it = mBoundCSImages.erase(it);
                        }
                        else
                        {
                            ++it;
                        }
                    }
                }
            }

            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::uavBarrier");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, buffers);
    }

    //--------------------------------------------------------------------------

    namespace
    {
        // 清除值按通道数截取。整数走 *_INTEGER + GL_UNSIGNED_INT，浮点和归一化走基格式 + GL_FLOAT，由驱动转换
        bool selectGLClearFormat(PixelFormat format, GLenum &outFormat, GLenum &outType)
        {
            const uint32_t channels = PixelFormatUtil::getChannelCount(format);
            if (channels < 1 || channels > 4)
            {
                return false;
            }

            if (PixelFormatUtil::isIntegerFormat(format))
            {
                const GLenum formats[4] = { GL_RED_INTEGER, GL_RG_INTEGER, GL_RGB_INTEGER, GL_RGBA_INTEGER };
                outFormat = formats[channels - 1];
                outType = GL_UNSIGNED_INT;
            }
            else
            {
                const GLenum formats[4] = { GL_RED, GL_RG, GL_RGB, GL_RGBA };
                outFormat = formats[channels - 1];
                outType = GL_FLOAT;
            }
            return true;
        }

        bool findGLClearObject(RenderBuffer *buffer, GLuint &texture, GLuint &storage)
        {
            texture = 0;
            storage = 0;
            RHIResource *resource = buffer->getRHIResource().get();
            switch (resource->getResourceType())
            {
            case RHIResource::ResourceType::kPixelBuffer1D:
                texture = static_cast<GL4PixelBuffer1D *>(resource)->GLTexture;
                return texture != 0;
            case RHIResource::ResourceType::kPixelBuffer2D:
                {
                    GL4PixelBuffer2D *pb = static_cast<GL4PixelBuffer2D *>(resource);
                    if (pb->GLTarget == GL_TEXTURE_2D_MULTISAMPLE || pb->GLMSAACount > 1)
                    {
                        return false;
                    }
                    texture = pb->GLTexture;
                    return texture != 0;
                }
            case RHIResource::ResourceType::kPixelBuffer3D:
                texture = static_cast<GL4PixelBuffer3D *>(resource)->GLTexture;
                return texture != 0;
            case RHIResource::ResourceType::kPixelBufferCubemap:
                texture = static_cast<GL4PixelBufferCubemap *>(resource)->GLTexture;
                return texture != 0;
            case RHIResource::ResourceType::kStructuredBuffer:
                storage = static_cast<GL4StructuredBuffer *>(resource)->GLBuffer;
                return storage != 0;
            case RHIResource::ResourceType::kVertexBuffer:
                storage = static_cast<GL4VertexBuffer *>(resource)->GLBuffer;
                return storage != 0;
            case RHIResource::ResourceType::kIndexBuffer:
                storage = static_cast<GL4IndexBuffer *>(resource)->GLBuffer;
                return storage != 0;
            default:
                return false;
            }
        }
    }

    TResult GL4Context::clearUnorderedAccess(RenderBuffer *buffer, const uint32_t value[4])
    {
        if (!mCapabilities.supportsUnorderedAccess)
        {
            T3D_RHI_UNSUPPORTED(supportsUnorderedAccess);
        }
        if (value == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "clearUnorderedAccess : value is null !");
            return T3D_ERR_INVALID_PARAM;
        }
        if (glad_glClearBufferData == nullptr || glad_glClearTexImage == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "clearUnorderedAccess : glClearBufferData / glClearTexImage is not available !");
            return T3D_ERR_NOT_IMPLEMENT;
        }

        UAVClearTarget target;
        if (!mCapabilities.checkClearUnorderedAccess(LOG_TAG_GL4RENDERER, "clearUnorderedAccess", buffer, false, target))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        // 四个分量不同、又不是 16 字节对齐时，GL 的单个 texel 重复铺不满 D3D11 的 16 字节模式
        if (!target.texture && target.format == PixelFormat::E_PF_UNKNOWN
            && !(value[0] == value[1] && value[1] == value[2] && value[2] == value[3])
            && (target.byteSize % 16) != 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "clearUnorderedAccess : buffer size [%zu] must be a multiple of 16 "
                "to repeat a 4-component pattern !", target.byteSize);
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t v0 = value[0];
        const uint32_t v1 = value[1];
        const uint32_t v2 = value[2];
        const uint32_t v3 = value[3];
        auto lambda = [this, target, v0, v1, v2, v3](const RenderBufferPtr &resource)
        {
            GLuint texture = 0;
            GLuint storage = 0;
            if (!findGLClearObject(resource.get(), texture, storage))
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "clearUnorderedAccess : resource has no GL texture or buffer !");
                return T3D_ERR_INVALID_PARAM;
            }

            const uint32_t values[4] = { v0, v1, v2, v3 };
            if (texture != 0)
            {
                GLenum format = GL_NONE;
                GLenum type = GL_NONE;
                if (!selectGLClearFormat(target.format, format, type))
                {
                    T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "clearUnorderedAccess : format %s has no GL clear layout !",
                        PixelFormatUtil::getName(target.format));
                    return T3D_ERR_INVALID_PARAM;
                }
                glClearTexImage(texture, 0, format, type, values);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::clearUnorderedAccess");
                return T3D_OK;
            }

            GLenum internalFormat = GL_NONE;
            GLenum format = GL_NONE;
            GLenum type = GL_NONE;
            const void *data = values;
            if (target.format == PixelFormat::E_PF_UNKNOWN)
            {
                type = GL_UNSIGNED_INT;
                if (v0 == v1 && v1 == v2 && v2 == v3)
                {
                    internalFormat = GL_R32UI;
                    format = GL_RED_INTEGER;
                    data = &v0;
                }
                else
                {
                    internalFormat = GL_RGBA32UI;
                    format = GL_RGBA_INTEGER;
                }
            }
            else
            {
                internalFormat = GL4Mapping::getInternalFormat(target.format);
                if (internalFormat == GL_NONE || !selectGLClearFormat(target.format, format, type))
                {
                    T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "clearUnorderedAccess : format %s has no GL buffer clear layout !",
                        PixelFormatUtil::getName(target.format));
                    return T3D_ERR_INVALID_PARAM;
                }
            }

            if (glad_glClearNamedBufferData != nullptr)
            {
                glClearNamedBufferData(storage, internalFormat, format, type, data);
            }
            else
            {
                GLint previous = 0;
                glGetIntegerv(GL_COPY_WRITE_BUFFER, &previous);
                glBindBuffer(GL_COPY_WRITE_BUFFER, storage);
                glClearBufferData(GL_COPY_WRITE_BUFFER, internalFormat, format, type, data);
                glBindBuffer(GL_COPY_WRITE_BUFFER, static_cast<GLuint>(previous));
            }
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::clearUnorderedAccess");
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(buffer));
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::clearUnorderedAccess(RenderBuffer *buffer, const float value[4])
    {
        if (!mCapabilities.supportsUnorderedAccess)
        {
            T3D_RHI_UNSUPPORTED(supportsUnorderedAccess);
        }
        if (value == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "clearUnorderedAccess : value is null !");
            return T3D_ERR_INVALID_PARAM;
        }
        if (glad_glClearBufferData == nullptr || glad_glClearTexImage == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "clearUnorderedAccess : glClearBufferData / glClearTexImage is not available !");
            return T3D_ERR_NOT_IMPLEMENT;
        }

        UAVClearTarget target;
        if (!mCapabilities.checkClearUnorderedAccess(LOG_TAG_GL4RENDERER, "clearUnorderedAccess", buffer, true, target))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        const float v0 = value[0];
        const float v1 = value[1];
        const float v2 = value[2];
        const float v3 = value[3];
        auto lambda = [this, target, v0, v1, v2, v3](const RenderBufferPtr &resource)
        {
            GLuint texture = 0;
            GLuint storage = 0;
            if (!findGLClearObject(resource.get(), texture, storage))
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "clearUnorderedAccess : resource has no GL texture or buffer !");
                return T3D_ERR_INVALID_PARAM;
            }

            GLenum format = GL_NONE;
            GLenum type = GL_NONE;
            if (!selectGLClearFormat(target.format, format, type))
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "clearUnorderedAccess : format %s has no GL clear layout !",
                    PixelFormatUtil::getName(target.format));
                return T3D_ERR_INVALID_PARAM;
            }
            const float values[4] = { v0, v1, v2, v3 };
            if (texture != 0)
            {
                glClearTexImage(texture, 0, format, type, values);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::clearUnorderedAccess");
                return T3D_OK;
            }

            const GLenum internalFormat = GL4Mapping::getInternalFormat(target.format);
            if (internalFormat == GL_NONE)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "clearUnorderedAccess : format %s has no GL internal format !",
                    PixelFormatUtil::getName(target.format));
                return T3D_ERR_INVALID_PARAM;
            }
            if (glad_glClearNamedBufferData != nullptr)
            {
                glClearNamedBufferData(storage, internalFormat, format, type, values);
            }
            else
            {
                GLint previous = 0;
                glGetIntegerv(GL_COPY_WRITE_BUFFER, &previous);
                glBindBuffer(GL_COPY_WRITE_BUFFER, storage);
                glClearBufferData(GL_COPY_WRITE_BUFFER, internalFormat, format, type, values);
                glBindBuffer(GL_COPY_WRITE_BUFFER, static_cast<GLuint>(previous));
            }
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::clearUnorderedAccess");
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(buffer));
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::copyStructureCount(RenderBuffer *dstBuffer, size_t dstOffset, RenderBuffer *srcBuffer)
    {
        if (!mCapabilities.supportsAppendConsumeBuffer)
        {
            T3D_RHI_UNSUPPORTED(supportsAppendConsumeBuffer);
        }

        if (dstBuffer == nullptr || srcBuffer == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "copyStructureCount : null buffer !");
            return T3D_ERR_INVALID_POINTER;
        }

        if ((dstOffset % 4) != 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "copyStructureCount : destination offset [%zu] must be a multiple of 4 !", dstOffset);
            return T3D_ERR_INVALID_PARAM;
        }

        if (dstOffset + sizeof(uint32_t) > dstBuffer->getGPUSizeInBytes())
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "copyStructureCount : offset [%zu] + 4 exceeds destination buffer size [%zu] !",
                dstOffset, dstBuffer->getGPUSizeInBytes());
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (srcBuffer->getType() != RenderResource::Type::kStructuredBuffer
            || !static_cast<StructuredBuffer*>(srcBuffer)->hasUAVCounter())
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "copyStructureCount : source must be a structured buffer with a hidden counter !");
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](const RenderBufferPtr &dstBuffer, GLintptr dstOffset, const RenderBufferPtr &srcBuffer) -> TResult
        {
            const GLuint dstBuf = getGLBufferHandle(dstBuffer.get());
            GL4StructuredBuffer *glSrc = static_cast<GL4StructuredBuffer*>(srcBuffer->getRHIResource().get());
            const GLuint srcCounter = (glSrc != nullptr) ? glSrc->GLCounterBuffer : 0;

            if (dstBuf == 0 || srcCounter == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "copyStructureCount : underlying GL objects are not ready !");
                return T3D_ERR_INVALID_POINTER;
            }

            glCopyNamedBufferSubData(srcCounter, dstBuf, 0, dstOffset, sizeof(uint32_t));
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::copyStructureCount");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(dstBuffer), (GLintptr)dstOffset, RenderBufferPtr(srcBuffer));
    }

    TResult GL4Context::renderIndexedIndirect(RenderBuffer *argsBuffer, size_t argsOffset)
    {
        if (!mCapabilities.supportsIndirectDraw)
        {
            T3D_RHI_UNSUPPORTED(supportsIndirectDraw);
        }

        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_GL4RENDERER, "renderIndexedIndirect",
            mCurrentBlendUsesDualSource, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TResult ret = validateIndirectArgs(argsBuffer, argsOffset, sizeof(DrawIndexedIndirectArgs));
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        auto lambda = [this](const RenderBufferPtr &argsBuffer, GLintptr argsOffset) -> TResult
        {
            TResult ret = ensureProgramLinked();
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            const GLuint glBuf = getGLBufferHandle(argsBuffer.get());
            if (glBuf == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "renderIndexedIndirect : underlying GL buffer is not ready !");
                return T3D_ERR_INVALID_POINTER;
            }

            glBindBuffer(GL_DRAW_INDIRECT_BUFFER, glBuf);
            glDrawElementsIndirect(mPrimitiveType, mIndexType, reinterpret_cast<const void *>(argsOffset));
            glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
            markBoundColorBuffersResolveDirty();
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::renderIndexedIndirect");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(argsBuffer), (GLintptr)argsOffset);
    }

    TResult GL4Context::renderIndirect(RenderBuffer *argsBuffer, size_t argsOffset)
    {
        if (!mCapabilities.supportsIndirectDraw)
        {
            T3D_RHI_UNSUPPORTED(supportsIndirectDraw);
        }

        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_GL4RENDERER, "renderIndirect",
            mCurrentBlendUsesDualSource, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TResult ret = validateIndirectArgs(argsBuffer, argsOffset, sizeof(DrawIndirectArgs));
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        auto lambda = [this](const RenderBufferPtr &argsBuffer, GLintptr argsOffset) -> TResult
        {
            TResult ret = ensureProgramLinked();
            if (T3D_FAILED(ret))
            {
                return ret;
            }

            const GLuint glBuf = getGLBufferHandle(argsBuffer.get());
            if (glBuf == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "renderIndirect : underlying GL buffer is not ready !");
                return T3D_ERR_INVALID_POINTER;
            }

            glBindBuffer(GL_DRAW_INDIRECT_BUFFER, glBuf);
            glDrawArraysIndirect(mPrimitiveType, reinterpret_cast<const void *>(argsOffset));
            glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
            markBoundColorBuffersResolveDirty();
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::renderIndirect");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(argsBuffer), (GLintptr)argsOffset);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::reset()
    {
        mCurrentRenderTarget = nullptr;
        mCurrentBlendUsesDualSource = false;
        mRenderingToFBO = false;
        mProjectionFlipped = false;

        auto lambda = [this]()
        {
            TResult ret = T3D_OK;

            do
            {
                // 条件渲染不跨 reset 生效，否则后面的相机 / 后处理会被上一段的遮挡结果误剔
                endConditionalRender();
                for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    mBoundColorBuffers[i] = nullptr;
                }
                mBoundColorBufferCount = 0;

                mCurrentVSVariant = nullptr;
                mCurrentPSVariant = nullptr;
                mCurrentHSVariant = nullptr;
                mCurrentDSVariant = nullptr;
                mCurrentGSVariant = nullptr;
                mCurrentCSVariant = nullptr;

                for (const auto &kv : mBoundCSImages)
                {
                    glBindImageTexture(kv.first, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA8);
                }
                mBoundCSImages.clear();
                for (const auto &kv : mBoundPSImages)
                {
                    glBindImageTexture(kv.first, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA8);
                }
                mBoundPSImages.clear();

                // program 归缓存所有，这里只解除当前引用
                mCurrentComputeProgram = 0;
                mCurrentComputeShader = 0;
                mComputeProgramDirty = false;

                glUseProgram(0);
                mActiveGLProgram = 0;
                mLastTextureBoundProgram = 0;
                mTexturesDirty = true;
                mLastSSBOBoundProgram = 0;
                mSSBODirty = true;
                glBindVertexArray(0);
                glBindBuffer(GL_ARRAY_BUFFER, 0);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
                unbindTextureUnits();
                for (uint32_t stage = 0; stage < kTexStageCount; ++stage)
                {
                    mStageTextures[stage].clear();
                    mStageTextureSubs[stage].clear();
                    mStageSamplers[stage].clear();
                    mStageSRVs[stage].clear();
                }
                mCSUAVs.clear();
                mPSUAVs.clear();
                for (uint32_t binding = 0; binding < mLegacySSBOs.size(); ++binding)
                {
                    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, binding, 0);
                }
                mLegacySSBOs.clear();
                releaseWindowProxy();
                glBindFramebuffer(GL_FRAMEBUFFER, 0);

                mCurrentProgram = 0;
                mStageShaders.fill(0);
                for (uint32_t stage = 0; stage < kTexStageCount; ++stage)
                {
                    for (auto &entry : mPendingUBOs[stage])
                    {
                        entry.valid = false;
                        entry.name.clear();
                        entry.nameHash = 0;
                        entry.ubo = 0;
                        entry.offset = 0;
                        entry.size = 0;
                        entry.bufferSize = 0;
                    }
                    mUBODirtyMask[stage] = 0;
                }
                mUBOHighSlotDirty = false;
                mUBOStructureDirty = true;
                mUBOBoundProgram = 0;
                mBoundProgramBlocks.clear();
                mProgramDirty = false;
                mProgramLinkFailed = false;
                mCurrentVAO = 0;
                mCurrentVertexDecl = nullptr;
                mVertexBufferBindings.clear();
                ++mVertexBufferRevision;

                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::reset");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda);
    }

    //--------------------------------------------------------------------------
    // Blit operations
    //--------------------------------------------------------------------------

    TResult GL4Context::blit(RenderTarget *src, RenderTarget *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TextureSubresource effSrcSub, effDstSub;
        TResult ret = RHICapabilities::checkBlitSubresources(LOG_TAG_GL4RENDERER, "blit",
            nullptr, src, nullptr, dst, srcOffset, size, dstOffset, srcSubresource, dstSubresource,
            &effSrcSub, &effDstSub);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        auto lambda = [this](const RenderTargetPtr &src, const RenderTargetPtr &dst, Vector3 srcOffset, Vector3 size, Vector3 dstOffset,
            const TextureSubresource &srcSub, const TextureSubresource &dstSub)
        {
            BlitEndpoint srcEp {}, dstEp {};
            TResult ret = resolveBlitEndpoint(src.get(), true, srcEp);
            if (T3D_SUCCEEDED(ret))
            {
                ret = resolveBlitEndpoint(dst.get(), false, dstEp);
            }
            if (T3D_FAILED(ret))
            {
                return ret;
            }
            return doBlit(srcEp, dstEp, srcOffset, size, dstOffset, srcSub, dstSub);
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderTargetPtr(src), RenderTargetPtr(dst), srcOffset, size, dstOffset, effSrcSub, effDstSub);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::blit(Texture *src, RenderTarget *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TextureSubresource effSrcSub, effDstSub;
        TResult ret = RHICapabilities::checkBlitSubresources(LOG_TAG_GL4RENDERER, "blit",
            src, nullptr, nullptr, dst, srcOffset, size, dstOffset, srcSubresource, dstSubresource,
            &effSrcSub, &effDstSub);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        auto lambda = [this](const TexturePtr &src, const RenderTargetPtr &dst, Vector3 srcOffset, Vector3 size, Vector3 dstOffset,
            const TextureSubresource &srcSub, const TextureSubresource &dstSub)
        {
            BlitEndpoint srcEp {}, dstEp {};
            TResult ret = resolveBlitEndpoint(src.get(), true, srcEp);
            if (T3D_SUCCEEDED(ret))
            {
                ret = resolveBlitEndpoint(dst.get(), false, dstEp);
            }
            if (T3D_FAILED(ret))
            {
                return ret;
            }
            return doBlit(srcEp, dstEp, srcOffset, size, dstOffset, srcSub, dstSub);
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, TexturePtr(src), RenderTargetPtr(dst), srcOffset, size, dstOffset, effSrcSub, effDstSub);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::blit(RenderTarget *src, Texture *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TextureSubresource effSrcSub, effDstSub;
        TResult ret = RHICapabilities::checkBlitSubresources(LOG_TAG_GL4RENDERER, "blit",
            nullptr, src, dst, nullptr, srcOffset, size, dstOffset, srcSubresource, dstSubresource,
            &effSrcSub, &effDstSub);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        auto lambda = [this](const RenderTargetPtr &src, const TexturePtr &dst, Vector3 srcOffset, Vector3 size, Vector3 dstOffset,
            const TextureSubresource &srcSub, const TextureSubresource &dstSub)
        {
            BlitEndpoint srcEp {}, dstEp {};
            TResult ret = resolveBlitEndpoint(src.get(), true, srcEp);
            if (T3D_SUCCEEDED(ret))
            {
                ret = resolveBlitEndpoint(dst.get(), false, dstEp);
            }
            if (T3D_FAILED(ret))
            {
                return ret;
            }
            return doBlit(srcEp, dstEp, srcOffset, size, dstOffset, srcSub, dstSub);
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderTargetPtr(src), TexturePtr(dst), srcOffset, size, dstOffset, effSrcSub, effDstSub);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::blit(Texture *src, Texture *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TextureSubresource effSrcSub, effDstSub;
        TResult ret = RHICapabilities::checkBlitSubresources(LOG_TAG_GL4RENDERER, "blit",
            src, nullptr, dst, nullptr, srcOffset, size, dstOffset, srcSubresource, dstSubresource,
            &effSrcSub, &effDstSub);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        auto lambda = [this](const TexturePtr &src, const TexturePtr &dst, Vector3 srcOffset, Vector3 size, Vector3 dstOffset,
            const TextureSubresource &srcSub, const TextureSubresource &dstSub)
        {
            BlitEndpoint srcEp {}, dstEp {};
            TResult ret = resolveBlitEndpoint(src.get(), true, srcEp);
            if (T3D_SUCCEEDED(ret))
            {
                ret = resolveBlitEndpoint(dst.get(), false, dstEp);
            }
            if (T3D_FAILED(ret))
            {
                return ret;
            }
            return doBlit(srcEp, dstEp, srcOffset, size, dstOffset, srcSub, dstSub);
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, TexturePtr(src), TexturePtr(dst), srcOffset, size, dstOffset, effSrcSub, effDstSub);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::generateMips(PixelBuffer *buffer)
    {
        if (!mCapabilities.checkGenerateMips(LOG_TAG_GL4RENDERER, "generateMips", buffer))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](const PixelBufferPtr &buffer)
        {
            GL4PixelBuffer2D *pb = static_cast<GL4PixelBuffer2D *>(buffer->getRHIResource().get());
            if (pb == nullptr || pb->GLTexture == 0 || pb->GLTarget == GL_TEXTURE_2D_MULTISAMPLE)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "generateMips : render texture has no single-sample GL texture !");
                return T3D_ERR_INVALID_POINTER;
            }
            // 数组 / Cube 的每一层各自生成，与 D3D11 GenerateMips 一致
            glGenerateTextureMipmap(pb->GLTexture);
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::generateMips");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, PixelBufferPtr(buffer));
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::copyTexture(PixelBuffer *src, PixelBuffer *dst,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource,
        const TextureBox &srcBox, uint32_t dstX, uint32_t dstY, uint32_t dstZ)
    {
        TextureCopyInfo info {};
        TResult checkRet = RHICapabilities::checkCopyTexture(LOG_TAG_GL4RENDERER, "copyTexture",
            src, dst, srcSubresource, dstSubresource, srcBox, dstX, dstY, dstZ, info);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        uint32_t srcBaseW = 1, srcBaseH = 1, srcBaseD = 1;
        switch (src->getType())
        {
        case RenderResource::Type::kPixelBuffer1D:
            srcBaseW = static_cast<const PixelBuffer1D *>(src)->getDescriptor().width;
            break;
        case RenderResource::Type::kPixelBuffer2D:
            srcBaseW = static_cast<const PixelBuffer2D *>(src)->getDescriptor().width;
            srcBaseH = static_cast<const PixelBuffer2D *>(src)->getDescriptor().height;
            break;
        case RenderResource::Type::kPixelBuffer3D:
            srcBaseW = static_cast<const PixelBuffer3D *>(src)->getDescriptor().width;
            srcBaseH = static_cast<const PixelBuffer3D *>(src)->getDescriptor().height;
            srcBaseD = static_cast<const PixelBuffer3D *>(src)->getDescriptor().depth;
            break;
        case RenderResource::Type::kPixelBufferCubemap:
            srcBaseW = static_cast<const PixelBufferCubemap *>(src)->getDescriptor().width;
            srcBaseH = static_cast<const PixelBufferCubemap *>(src)->getDescriptor().height;
            break;
        default:
            break;
        }

        auto lambda = [this, srcBaseW, srcBaseH, srcBaseD](const PixelBufferPtr &pSrc, const PixelBufferPtr &pDst, const TextureCopyInfo &info) -> TResult
        {
            auto resolveGLTex = [](PixelBuffer *pb, GLuint &outTex, GLenum &outTarget) -> bool
            {
                RHIResource *res = pb->getRHIResource().get();
                if (res == nullptr)
                {
                    return false;
                }
                switch (res->getResourceType())
                {
                case RHIResource::ResourceType::kPixelBuffer1D:
                    {
                        auto *t = static_cast<GL4PixelBuffer1D *>(res);
                        outTex = t->GLTexture;
                        outTarget = t->GLTarget;
                        return outTex != 0;
                    }
                case RHIResource::ResourceType::kPixelBuffer2D:
                    {
                        auto *t = static_cast<GL4PixelBuffer2D *>(res);
                        outTex = t->GLTexture;
                        outTarget = t->GLTarget;
                        return outTex != 0;
                    }
                case RHIResource::ResourceType::kPixelBuffer3D:
                    {
                        auto *t = static_cast<GL4PixelBuffer3D *>(res);
                        outTex = t->GLTexture;
                        outTarget = GL_TEXTURE_3D;
                        return outTex != 0;
                    }
                case RHIResource::ResourceType::kPixelBufferCubemap:
                    {
                        auto *t = static_cast<GL4PixelBufferCubemap *>(res);
                        outTex = t->GLTexture;
                        outTarget = t->GLTarget;
                        return outTex != 0;
                    }
                default:
                    return false;
                }
            };

            GLuint srcTex = 0, dstTex = 0;
            GLenum srcTarget = 0, dstTarget = 0;
            if (!resolveGLTex(pSrc.get(), srcTex, srcTarget) || !resolveGLTex(pDst.get(), dstTex, dstTarget))
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "copyTexture : underlying GL texture is not ready !");
                return T3D_ERR_INVALID_POINTER;
            }

            const bool singleMip = (info.resolvedSrc.mipCount == 1);
            for (uint32_t m = 0; m < info.resolvedSrc.mipCount; ++m)
            {
                const uint32_t srcMip = info.resolvedSrc.mipLevel + m;
                const uint32_t dstMip = info.resolvedDst.mipLevel + m;
                const uint32_t w = singleMip ? info.copyWidth : TextureSubresource::getMipSize(srcBaseW, srcMip);
                const uint32_t h = singleMip ? info.copyHeight : TextureSubresource::getMipSize(srcBaseH, srcMip);
                const uint32_t d = singleMip ? info.copyDepth : TextureSubresource::getMipSize(srcBaseD, srcMip);

                const GLint sx = singleMip ? static_cast<GLint>(info.srcX) : 0;
                const GLint dx = singleMip ? static_cast<GLint>(info.dstX) : 0;

                GLint sy = 0, sz = 0, dy = 0, dz = 0;
                GLsizei glH = static_cast<GLsizei>(h);
                GLsizei glD = 1;

                if (srcTarget == GL_TEXTURE_1D_ARRAY || dstTarget == GL_TEXTURE_1D_ARRAY)
                {
                    sy = (srcTarget == GL_TEXTURE_1D_ARRAY) ? static_cast<GLint>(info.resolvedSrc.firstSlice) : 0;
                    dy = (dstTarget == GL_TEXTURE_1D_ARRAY) ? static_cast<GLint>(info.resolvedDst.firstSlice) : 0;
                    sz = 0;
                    dz = 0;
                    glH = static_cast<GLsizei>(info.resolvedSrc.sliceCount);
                    glD = 1;
                }
                else if (info.dimension == 3)
                {
                    sy = singleMip ? static_cast<GLint>(info.srcY) : 0;
                    dy = singleMip ? static_cast<GLint>(info.dstY) : 0;
                    sz = singleMip ? static_cast<GLint>(info.srcZ) : 0;
                    dz = singleMip ? static_cast<GLint>(info.dstZ) : 0;
                    glH = static_cast<GLsizei>(h);
                    glD = static_cast<GLsizei>(d);
                }
                else if (info.dimension == 1)
                {
                    sy = 0; dy = 0; sz = 0; dz = 0;
                    glH = 1;
                    glD = 1;
                }
                else
                {
                    sy = singleMip ? static_cast<GLint>(info.srcY) : 0;
                    dy = singleMip ? static_cast<GLint>(info.dstY) : 0;
                    sz = static_cast<GLint>(info.resolvedSrc.firstSlice);
                    dz = static_cast<GLint>(info.resolvedDst.firstSlice);
                    glH = static_cast<GLsizei>(h);
                    glD = static_cast<GLsizei>(info.resolvedSrc.sliceCount);
                }

                glCopyImageSubData(
                    srcTex, srcTarget, static_cast<GLint>(srcMip), sx, sy, sz,
                    dstTex, dstTarget, static_cast<GLint>(dstMip), dx, dy, dz,
                    static_cast<GLsizei>(w), glH, glD);
            }

            if (pDst != nullptr && pDst->getRHIResource() != nullptr
                && pDst->getRHIResource()->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
            {
                markResolveDirty(static_cast<GL4PixelBuffer2D *>(pDst->getRHIResource().get()));
            }

            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::copyTexture");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, PixelBufferPtr(src), PixelBufferPtr(dst), info);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::copyBuffer(RenderBuffer *src, RenderBuffer *dst, size_t srcOffset, size_t size, size_t dstOffset)
    {
        if (src == nullptr || dst == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "copyBuffer : null buffer !");
            return T3D_ERR_INVALID_POINTER;
        }

        if (src == dst)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "copyBuffer : source and destination must be different !");
            return T3D_ERR_INVALID_PARAM;
        }

        auto isLinearBuffer = [](const RHIResourcePtr &resource)
        {
            const RHIResource::ResourceType type = resource->getResourceType();
            return type == RHIResource::ResourceType::kVertexBuffer
                || type == RHIResource::ResourceType::kIndexBuffer
                || type == RHIResource::ResourceType::kConstantBuffer
                || type == RHIResource::ResourceType::kStructuredBuffer;
        };

        if (src->getRHIResource() == nullptr || dst->getRHIResource() == nullptr
            || !isLinearBuffer(src->getRHIResource()) || !isLinearBuffer(dst->getRHIResource()))
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "copyBuffer : only linear buffers are supported, use blit for textures !");
            return T3D_ERR_GL4_UNSUPPORTED_OPERATION;
        }

        if (dst->getUsage() == Usage::kImmutable)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "copyBuffer : destination is immutable !");
            return T3D_ERR_GL4_INVALID_USAGE;
        }

        const size_t srcSize = src->getGPUSizeInBytes();
        const size_t dstSize = dst->getGPUSizeInBytes();
        const size_t copySize = (size == 0)
            ? (srcSize - std::min(srcOffset, srcSize))
            : size;

        if (copySize == 0)
        {
            return T3D_OK;
        }

        if (srcOffset + copySize > srcSize || dstOffset + copySize > dstSize)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "copyBuffer : out of range ! src [%zu + %zu / %zu] dst [%zu + %zu / %zu]",
                srcOffset, copySize, srcSize, dstOffset, copySize, dstSize);
            return T3D_ERR_OUT_OF_BOUND;
        }

        auto lambda = [this](const RenderBufferPtr &src, const RenderBufferPtr &dst, GLintptr srcOffset, GLintptr dstOffset, GLsizeiptr copySize) -> TResult
        {
            const GLuint srcBuf = getGLBufferHandle(src.get());
            const GLuint dstBuf = getGLBufferHandle(dst.get());
            if (srcBuf == 0 || dstBuf == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "copyBuffer : underlying GL buffers are not ready !");
                return T3D_ERR_INVALID_POINTER;
            }

            glCopyNamedBufferSubData(srcBuf, dstBuf, srcOffset, dstOffset, copySize);
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::copyBuffer");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(src), RenderBufferPtr(dst),
            (GLintptr)srcOffset, (GLintptr)dstOffset, (GLsizeiptr)copySize);
    }

    //--------------------------------------------------------------------------

    ReadbackHandle GL4Context::map(RenderBuffer *src, size_t offset, size_t size)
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
                    T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "map : buffer out of range ! [%zu + %zu / %zu]", offset, size, gpuSize);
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

        auto lambda = [this](ReadbackRequest *request, const RenderBufferPtr &src) -> TResult
        {
            request->CopyRecorded = true;

            GLuint srcBuf = getGLBufferHandle(src.get());
            if (srcBuf == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "map : failed to retrieve underlying GL buffer !");
                request->CopyResult = T3D_ERR_INVALID_POINTER;
                return request->CopyResult;
            }

            const size_t srcSize = src->getGPUSizeInBytes();
            const size_t offset = std::min(request->BufferOffset, srcSize);
            const size_t copySize = (request->BufferSize == 0) ? (srcSize - offset) : request->BufferSize;

            if (copySize == 0 || offset + copySize > srcSize)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "map : buffer out of range ! [%zu + %zu / %zu]", offset, copySize, srcSize);
                request->CopyResult = T3D_ERR_INVALID_PARAM;
                return request->CopyResult;
            }

            request->Staging = acquireStagingBuffer(copySize);
            if (request->Staging == 0)
            {
                request->CopyResult = T3D_ERR_GL4_CREATE_BUFFER;
                return request->CopyResult;
            }
            glCopyNamedBufferSubData(srcBuf, request->Staging, (GLintptr)offset, 0, (GLsizeiptr)copySize);

            request->TotalBytes = copySize;
            request->TightRowPitch = static_cast<uint32_t>(copySize);
            request->TightSlicePitch = static_cast<uint32_t>(copySize);
            request->CopyWidth = static_cast<uint32_t>(copySize);
            request->CopyResult = T3D_OK;
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::map(buffer)");
            return T3D_OK;
        };

        ENQUEUE_UNIQUE_COMMAND(lambda, request, RenderBufferPtr(src));
        return handle;
    }

    //--------------------------------------------------------------------------

    ReadbackHandle GL4Context::map(RenderBuffer *src, const ReadbackRegion &region)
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

            if (src->getRHIResource() == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "map : texture has no RHI resource !");
                request->CopyResult = T3D_ERR_INVALID_POINTER;
                return request->CopyResult;
            }

            const RHIResource::ResourceType resType = src->getRHIResource()->getResourceType();
            uint32_t dimension = 2;
            uint32_t width = 1;
            uint32_t height = 1;
            uint32_t depth = 1;
            uint32_t mipLevels = 1;
            uint32_t arraySize = 1;
            PixelFormat format = PixelFormat::E_PF_UNKNOWN;
            GLuint tex = 0;

            switch (resType)
            {
            case RHIResource::ResourceType::kPixelBuffer1D:
                {
                    PixelBuffer1D *pb = static_cast<PixelBuffer1D*>(src.get());
                    const auto &desc = pb->getDescriptor();
                    dimension = 1;
                    width = desc.width;
                    mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                    arraySize = std::max<uint32_t>(1, desc.arraySize);
                    format = desc.format;
                    tex = static_cast<GL4PixelBuffer1D*>(src->getRHIResource().get())->GLTexture;
                }
                break;
            case RHIResource::ResourceType::kPixelBuffer2D:
                {
                    PixelBuffer2D *pb = static_cast<PixelBuffer2D*>(src.get());
                    const auto &desc = pb->getDescriptor();
                    dimension = 2;
                    width = desc.width;
                    height = desc.height;
                    mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                    arraySize = std::max<uint32_t>(1, desc.arraySize);
                    format = desc.format;

                    GL4PixelBuffer2D *glPB = static_cast<GL4PixelBuffer2D*>(src->getRHIResource().get());
                    tex = glPB->GLTexture;
                    if (glPB->GLMSAACount > 1)
                    {
                        if (glPB->GLResolveTex != 0 && glPB->GLFBO != 0 && glPB->GLResolveFBO != 0)
                        {
                            // 复用按需 Resolve 路径（已同步时零重复 blit；过期时挂起谓词并完整恢复 FBO / scissor / colorMask / sRGB）
                            ensureResolveUpToDate(glPB);
                            tex = glPB->GLResolveTex;
                        }
                        else
                        {
                            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "map : MSAA texture without resolve FBO is not supported for readback !");
                            request->CopyResult = T3D_ERR_GL4_UNSUPPORTED_OPERATION;
                            return request->CopyResult;
                        }
                    }
                }
                break;
            case RHIResource::ResourceType::kPixelBuffer3D:
                {
                    PixelBuffer3D *pb = static_cast<PixelBuffer3D*>(src.get());
                    const auto &desc = pb->getDescriptor();
                    dimension = 3;
                    width = desc.width;
                    height = desc.height;
                    depth = desc.depth;
                    mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                    arraySize = 1;
                    format = desc.format;
                    tex = static_cast<GL4PixelBuffer3D*>(src->getRHIResource().get())->GLTexture;
                }
                break;
            case RHIResource::ResourceType::kPixelBufferCubemap:
                {
                    PixelBufferCubemap *pb = static_cast<PixelBufferCubemap*>(src.get());
                    const auto &desc = pb->getDescriptor();
                    dimension = 2;
                    width = desc.width;
                    height = desc.height;
                    mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                    arraySize = std::max<uint32_t>(PixelBufferCubemap::FACE_COUNT, desc.arraySize);
                    format = desc.format;
                    tex = static_cast<GL4PixelBufferCubemap*>(src->getRHIResource().get())->GLTexture;
                }
                break;
            default:
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "map : unsupported texture resource type [%d] !", (int32_t)resType);
                request->CopyResult = T3D_ERR_GL4_UNSUPPORTED_OPERATION;
                return request->CopyResult;
            }

            if (tex == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "map : underlying GL texture is not ready !");
                request->CopyResult = T3D_ERR_INVALID_POINTER;
                return request->CopyResult;
            }

            const bool isCompressed = PixelFormatUtil::isCompressed(format);
            const uint32_t bpp = GL4Mapping::getBytesPerPixel(format);
            if ((bpp == 0 && !isCompressed) || GL4Mapping::isDepthFormat(format))
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "map : format [%d] is not supported for readback (depth/stencil formats are out of scope) !", (int32_t)format);
                request->CopyResult = T3D_ERR_GL4_UNSUPPORTED_OPERATION;
                return request->CopyResult;
            }

            if (request->Region.mipLevel >= mipLevels || request->Region.arraySlice >= arraySize)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "map : out of range ! mip [%u / %u] slice [%u / %u]",
                    request->Region.mipLevel, mipLevels, request->Region.arraySlice, arraySize);
                request->CopyResult = T3D_ERR_INVALID_PARAM;
                return request->CopyResult;
            }

            const uint32_t mipWidth = std::max<uint32_t>(1, width >> request->Region.mipLevel);
            const uint32_t mipHeight = (dimension >= 2) ? std::max<uint32_t>(1, height >> request->Region.mipLevel) : 1;
            const uint32_t mipDepth = (dimension == 3) ? std::max<uint32_t>(1, depth >> request->Region.mipLevel) : 1;

            const uint32_t offsetX = static_cast<uint32_t>(request->Region.offset.x());
            const uint32_t offsetY = (dimension >= 2) ? static_cast<uint32_t>(request->Region.offset.y()) : 0;
            const uint32_t offsetZ = (dimension == 3) ? static_cast<uint32_t>(request->Region.offset.z()) : 0;

            uint32_t copyWidth = static_cast<uint32_t>(request->Region.size.x());
            uint32_t copyHeight = (dimension >= 2) ? static_cast<uint32_t>(request->Region.size.y()) : 1;
            uint32_t copyDepth = (dimension == 3) ? static_cast<uint32_t>(request->Region.size.z()) : 1;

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
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "map : region out of range !");
                request->CopyResult = T3D_ERR_INVALID_PARAM;
                return request->CopyResult;
            }

            // 压缩格式按 4x4 块读回：起点必须块对齐，尺寸要么块对齐要么正好到 mip 边缘，与 D3D11 一致
            if (isCompressed)
            {
                const uint32_t blockSize = PixelFormatUtil::getBlockSize(format);
                const bool alignedX = (offsetX % blockSize == 0)
                    && (copyWidth % blockSize == 0 || offsetX + copyWidth == mipWidth);
                const bool alignedY = (offsetY % blockSize == 0)
                    && (copyHeight % blockSize == 0 || offsetY + copyHeight == mipHeight);
                if (!alignedX || !alignedY)
                {
                    T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "map : region of compressed texture must be aligned to %u x %u blocks !",
                        blockSize, blockSize);
                    request->CopyResult = T3D_ERR_INVALID_PARAM;
                    return request->CopyResult;
                }
            }

            request->CopyWidth = copyWidth;
            request->CopyHeight = copyHeight;
            request->CopyDepth = copyDepth;
            request->TightRowPitch = static_cast<uint32_t>(PixelFormatUtil::getRowPitch(format, copyWidth));
            request->TightSlicePitch = request->TightRowPitch * PixelFormatUtil::getRowCount(format, copyHeight);
            request->TotalBytes = static_cast<size_t>(request->TightSlicePitch) * copyDepth;

            GLint glYOffset = static_cast<GLint>(offsetY);
            GLint glZOffset = 0;
            if (dimension == 1)
            {
                glYOffset = (arraySize > 1) ? static_cast<GLint>(request->Region.arraySlice) : 0;
                glZOffset = 0;
            }
            else if (dimension == 2)
            {
                glZOffset = static_cast<GLint>(request->Region.arraySlice);
            }
            else if (dimension == 3)
            {
                glZOffset = static_cast<GLint>(offsetZ);
            }

            request->Staging = acquireStagingBuffer(request->TotalBytes);
            if (request->Staging == 0)
            {
                request->CopyResult = T3D_ERR_GL4_CREATE_BUFFER;
                return request->CopyResult;
            }

            GLint prevPackAlign = 4;
            glGetIntegerv(GL_PACK_ALIGNMENT, &prevPackAlign);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);

            glBindBuffer(GL_PIXEL_PACK_BUFFER, request->Staging);
            if (isCompressed)
            {
                glGetCompressedTextureSubImage(tex, (GLint)request->Region.mipLevel,
                    (GLint)offsetX, glYOffset, glZOffset,
                    (GLsizei)copyWidth, (GLsizei)copyHeight, (GLsizei)copyDepth,
                    (GLsizei)request->TotalBytes, nullptr);
            }
            else
            {
                glGetTextureSubImage(tex, (GLint)request->Region.mipLevel,
                    (GLint)offsetX, glYOffset, glZOffset,
                    (GLsizei)copyWidth, (GLsizei)copyHeight, (GLsizei)copyDepth,
                    GL4Mapping::get(format), GL4Mapping::getPixelType(format),
                    (GLsizei)request->TotalBytes, nullptr);
            }
            glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
            glPixelStorei(GL_PACK_ALIGNMENT, prevPackAlign);

            request->CopyResult = T3D_OK;
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::map(texture)");
            return T3D_OK;
        };

        ENQUEUE_UNIQUE_COMMAND(lambda, request, RenderBufferPtr(src));
        return handle;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::unmap(ReadbackHandle handle, Buffer &dst)
    {
        return finishReadback(handle, dst);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::writeBuffer(RenderBuffer *renderBuffer, const Buffer &buffer, bool discardWholeBuffer, size_t dstOffset)
    {
        TResult ret = mCapabilities.checkWriteBuffer(LOG_TAG_GL4RENDERER, "writeBuffer",
            renderBuffer, buffer, discardWholeBuffer, dstOffset, /*requireDynamicUsage=*/false);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        auto rhiRes = renderBuffer->getRHIResource();
        const size_t totalBufferSize = renderBuffer->getGPUSizeInBytes();

        // Deep copy Buffer.Data to avoid dangling pointer in multi-threaded mode.
        // The lambda executes on the RHI thread after the caller's stack frame is gone.
        Buffer ownedBuffer;
        ownedBuffer.DataSize = buffer.DataSize;
        ownedBuffer.Data = T3D_POD_NEW_ARRAY(uint8_t, buffer.DataSize);
        memcpy(ownedBuffer.Data, buffer.Data, buffer.DataSize);

        // For buffer resources, use DSA (glNamedBufferData/glNamedBufferSubData) to avoid
        // polluting VAO's EBO binding when writing to GL_ELEMENT_ARRAY_BUFFER.
        auto rhiResPtr = rhiRes;  // capture smart pointer to keep alive

        auto lambda = [this](const RHIResourcePtr &rhiResPtr, Buffer ownedBuffer, bool discardWholeBuffer,
            size_t dstOffset, size_t totalBufferSize)
        {
            TResult ret = T3D_OK;

            do
            {
                GLuint glBuf = 0;

                switch (rhiResPtr->getResourceType())
                {
                case RHIResource::ResourceType::kVertexBuffer:
                    glBuf = static_cast<GL4VertexBuffer*>(rhiResPtr.get())->GLBuffer;
                    break;
                case RHIResource::ResourceType::kIndexBuffer:
                    glBuf = static_cast<GL4IndexBuffer*>(rhiResPtr.get())->GLBuffer;
                    break;
                case RHIResource::ResourceType::kConstantBuffer:
                    glBuf = static_cast<GL4ConstantBuffer*>(rhiResPtr.get())->GLBuffer;
                    break;
                case RHIResource::ResourceType::kStructuredBuffer:
                    glBuf = static_cast<GL4StructuredBuffer*>(rhiResPtr.get())->GLBuffer;
                    break;
                default:
                    break;
                }

                if (glBuf == 0)
                {
                    break;
                }

                // Use DSA to avoid unbinding the current VAO's EBO
                if (discardWholeBuffer)
                {
                    // 局部覆盖时先按原容量 orphan，避免缩小缓冲容量导致后续分段 SubData 越界
                    if (ownedBuffer.DataSize < totalBufferSize)
                    {
                        glNamedBufferData(glBuf, (GLsizeiptr)totalBufferSize, nullptr, GL_DYNAMIC_DRAW);
                        glNamedBufferSubData(glBuf, 0, (GLsizeiptr)ownedBuffer.DataSize, ownedBuffer.Data);
                    }
                    else
                    {
                        glNamedBufferData(glBuf, (GLsizeiptr)ownedBuffer.DataSize, ownedBuffer.Data, GL_DYNAMIC_DRAW);
                    }
                    if (rhiResPtr->getResourceType() == RHIResource::ResourceType::kStructuredBuffer)
                    {
                        GL4StructuredBuffer *glSB = static_cast<GL4StructuredBuffer*>(rhiResPtr.get());
                        if (glSB->Kind == StructuredBufferKind::kTyped && glSB->GLTextureBuffer != 0)
                        {
                            glTextureBuffer(glSB->GLTextureBuffer, glSB->GLInternalFormat, glSB->GLBuffer);
                        }
                    }
                }
                else
                {
                    glNamedBufferSubData(glBuf, (GLintptr)dstOffset, (GLsizeiptr)ownedBuffer.DataSize, ownedBuffer.Data);
                }

                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::writeBuffer");
            } while (false);

            T3D_POD_SAFE_DELETE_ARRAY(ownedBuffer.Data);
            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, rhiResPtr, ownedBuffer, discardWholeBuffer, dstOffset, totalBufferSize);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::updateTexture(PixelBuffer *buffer, uint32_t mipLevel, uint32_t arraySlice,
        const TextureBox &box, const void *data, uint32_t rowPitch, uint32_t depthPitch)
    {
        TextureUpdateInfo info;
        TResult ret = mCapabilities.checkUpdateTexture(LOG_TAG_GL4RENDERER, "updateTexture",
            buffer, mipLevel, arraySlice, box, data, rowPitch, depthPitch, info);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        const GLenum internalFmt = GL4Mapping::getInternalFormat(info.format);
        if (internalFmt == GL_NONE)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "updateTexture : unsupported format [%s] !",
                PixelFormatUtil::getName(info.format));
            return T3D_ERR_INVALID_PARAM;
        }
        const GLenum pixelFmt = info.isCompressed ? GL_NONE : GL4Mapping::get(info.format);
        const GLenum pixelType = info.isCompressed ? GL_NONE : GL4Mapping::getPixelType(info.format);

        Buffer ownedBuffer;
        RHICapabilities::packTextureUpdateData(info, data, ownedBuffer);

        auto lambda = [this](const PixelBufferPtr &pixelBuffer, Buffer ownedBuffer,
            uint32_t mipLevel, uint32_t arraySlice, TextureUpdateInfo info,
            GLenum internalFmt, GLenum pixelFmt, GLenum pixelType) -> TResult
        {
            TResult ret = T3D_OK;

            GLuint glTex = 0;
            GLenum glTarget = GL_NONE;

            const RHIResourcePtr &rhiRes = pixelBuffer->getRHIResource();
            switch (rhiRes->getResourceType())
            {
            case RHIResource::ResourceType::kPixelBuffer1D:
                {
                    GL4PixelBuffer1D *t = static_cast<GL4PixelBuffer1D *>(rhiRes.get());
                    glTex = t->GLTexture;
                    glTarget = t->GLTarget;
                }
                break;
            case RHIResource::ResourceType::kPixelBuffer2D:
                {
                    GL4PixelBuffer2D *t = static_cast<GL4PixelBuffer2D *>(rhiRes.get());
                    glTex = t->GLTexture;
                    glTarget = t->GLTarget;
                }
                break;
            case RHIResource::ResourceType::kPixelBuffer3D:
                {
                    GL4PixelBuffer3D *t = static_cast<GL4PixelBuffer3D *>(rhiRes.get());
                    glTex = t->GLTexture;
                    glTarget = GL_TEXTURE_3D;
                }
                break;
            case RHIResource::ResourceType::kPixelBufferCubemap:
                {
                    GL4PixelBufferCubemap *t = static_cast<GL4PixelBufferCubemap *>(rhiRes.get());
                    glTex = t->GLTexture;
                    glTarget = t->GLTarget;
                }
                break;
            default:
                break;
            }

            if (glTex == 0 || glTarget == GL_NONE)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "updateTexture : underlying GL texture is null !");
                ownedBuffer.release();
                return T3D_ERR_INVALID_POINTER;
            }

            GLint prevUnpackAlign = 4;
            glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevUnpackAlign);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

            if (!info.isCompressed)
            {
                GLint immutable = GL_FALSE;
                glGetTextureParameteriv(glTex, GL_TEXTURE_IMMUTABLE_FORMAT, &immutable);
                if (immutable == GL_FALSE)
                {
                    // 非 immutable 纹理若初始数据未覆盖到该 mip，先分配对应 mip 存储再子区域写入
                    GLint curWidth = 0;
                    if (glTarget == GL_TEXTURE_CUBE_MAP)
                    {
                        glBindTexture(GL_TEXTURE_CUBE_MAP, glTex);
                        glGetTexLevelParameteriv(GL_TEXTURE_CUBE_MAP_POSITIVE_X + arraySlice,
                            static_cast<GLint>(mipLevel), GL_TEXTURE_WIDTH, &curWidth);
                        if (curWidth == 0)
                        {
                            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + arraySlice, static_cast<GLint>(mipLevel),
                                internalFmt, static_cast<GLsizei>(info.mipWidth), static_cast<GLsizei>(info.mipHeight),
                                0, pixelFmt, pixelType, nullptr);
                        }
                        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
                    }
                    else
                    {
                        glGetTextureLevelParameteriv(glTex, static_cast<GLint>(mipLevel), GL_TEXTURE_WIDTH, &curWidth);
                        if (curWidth == 0)
                        {
                            glBindTexture(glTarget, glTex);
                            if (glTarget == GL_TEXTURE_1D)
                            {
                                glTexImage1D(GL_TEXTURE_1D, static_cast<GLint>(mipLevel), internalFmt,
                                    static_cast<GLsizei>(info.mipWidth), 0, pixelFmt, pixelType, nullptr);
                            }
                            else if (glTarget == GL_TEXTURE_2D)
                            {
                                glTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(mipLevel), internalFmt,
                                    static_cast<GLsizei>(info.mipWidth), static_cast<GLsizei>(info.mipHeight),
                                    0, pixelFmt, pixelType, nullptr);
                            }
                            else if (glTarget == GL_TEXTURE_3D)
                            {
                                glTexImage3D(GL_TEXTURE_3D, static_cast<GLint>(mipLevel), internalFmt,
                                    static_cast<GLsizei>(info.mipWidth), static_cast<GLsizei>(info.mipHeight),
                                    static_cast<GLsizei>(info.mipDepth), 0, pixelFmt, pixelType, nullptr);
                            }
                            glBindTexture(glTarget, 0);
                        }
                    }
                }
            }

            if (info.isCompressed)
            {
                const GLsizei imgSize = static_cast<GLsizei>(ownedBuffer.DataSize);
                if (glTarget == GL_TEXTURE_2D)
                {
                    glCompressedTextureSubImage2D(glTex, static_cast<GLint>(mipLevel),
                        static_cast<GLint>(info.offsetX), static_cast<GLint>(info.offsetY),
                        static_cast<GLsizei>(info.copyWidth), static_cast<GLsizei>(info.copyHeight),
                        internalFmt, imgSize, ownedBuffer.Data);
                }
                else if (glTarget == GL_TEXTURE_CUBE_MAP)
                {
                    glBindTexture(GL_TEXTURE_CUBE_MAP, glTex);
                    glCompressedTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + arraySlice,
                        static_cast<GLint>(mipLevel),
                        static_cast<GLint>(info.offsetX), static_cast<GLint>(info.offsetY),
                        static_cast<GLsizei>(info.copyWidth), static_cast<GLsizei>(info.copyHeight),
                        internalFmt, imgSize, ownedBuffer.Data);
                    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
                }
                else
                {
                    // GL_TEXTURE_2D_ARRAY / GL_TEXTURE_CUBE_MAP_ARRAY
                    glCompressedTextureSubImage3D(glTex, static_cast<GLint>(mipLevel),
                        static_cast<GLint>(info.offsetX), static_cast<GLint>(info.offsetY),
                        static_cast<GLint>(arraySlice),
                        static_cast<GLsizei>(info.copyWidth), static_cast<GLsizei>(info.copyHeight), 1,
                        internalFmt, imgSize, ownedBuffer.Data);
                }
            }
            else
            {
                if (glTarget == GL_TEXTURE_1D)
                {
                    glTextureSubImage1D(glTex, static_cast<GLint>(mipLevel),
                        static_cast<GLint>(info.offsetX), static_cast<GLsizei>(info.copyWidth),
                        pixelFmt, pixelType, ownedBuffer.Data);
                }
                else if (glTarget == GL_TEXTURE_1D_ARRAY)
                {
                    glTextureSubImage2D(glTex, static_cast<GLint>(mipLevel),
                        static_cast<GLint>(info.offsetX), static_cast<GLint>(arraySlice),
                        static_cast<GLsizei>(info.copyWidth), 1,
                        pixelFmt, pixelType, ownedBuffer.Data);
                }
                else if (glTarget == GL_TEXTURE_2D)
                {
                    glTextureSubImage2D(glTex, static_cast<GLint>(mipLevel),
                        static_cast<GLint>(info.offsetX), static_cast<GLint>(info.offsetY),
                        static_cast<GLsizei>(info.copyWidth), static_cast<GLsizei>(info.copyHeight),
                        pixelFmt, pixelType, ownedBuffer.Data);
                }
                else if (glTarget == GL_TEXTURE_CUBE_MAP)
                {
                    glBindTexture(GL_TEXTURE_CUBE_MAP, glTex);
                    glTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + arraySlice,
                        static_cast<GLint>(mipLevel),
                        static_cast<GLint>(info.offsetX), static_cast<GLint>(info.offsetY),
                        static_cast<GLsizei>(info.copyWidth), static_cast<GLsizei>(info.copyHeight),
                        pixelFmt, pixelType, ownedBuffer.Data);
                    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
                }
                else if (glTarget == GL_TEXTURE_2D_ARRAY || glTarget == GL_TEXTURE_CUBE_MAP_ARRAY)
                {
                    glTextureSubImage3D(glTex, static_cast<GLint>(mipLevel),
                        static_cast<GLint>(info.offsetX), static_cast<GLint>(info.offsetY),
                        static_cast<GLint>(arraySlice),
                        static_cast<GLsizei>(info.copyWidth), static_cast<GLsizei>(info.copyHeight), 1,
                        pixelFmt, pixelType, ownedBuffer.Data);
                }
                else if (glTarget == GL_TEXTURE_3D)
                {
                    glTextureSubImage3D(glTex, static_cast<GLint>(mipLevel),
                        static_cast<GLint>(info.offsetX), static_cast<GLint>(info.offsetY),
                        static_cast<GLint>(info.offsetZ),
                        static_cast<GLsizei>(info.copyWidth), static_cast<GLsizei>(info.copyHeight),
                        static_cast<GLsizei>(info.copyDepth),
                        pixelFmt, pixelType, ownedBuffer.Data);
                }
            }

            GLint maxLevel = 0;
            glGetTextureParameteriv(glTex, GL_TEXTURE_MAX_LEVEL, &maxLevel);
            if (static_cast<GLint>(mipLevel) > maxLevel)
            {
                glTextureParameteri(glTex, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(mipLevel));
            }

            glPixelStorei(GL_UNPACK_ALIGNMENT, prevUnpackAlign);
            ownedBuffer.release();
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::updateTexture");
            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, PixelBufferPtr(buffer), ownedBuffer,
            mipLevel, arraySlice, info, internalFmt, pixelFmt, pixelType);
    }

    //--------------------------------------------------------------------------

    void* GL4Context::getNativeContext() const
    {
#if defined(T3D_OS_WINDOWS)
        return (void *)mSavedGLContext;
#elif defined(T3D_OS_LINUX)
        return (void *)mSavedGLContext;
#else
        return nullptr;
#endif
    }

    //--------------------------------------------------------------------------

    void GL4Context::restoreNativeContext()
    {
#if defined(T3D_OS_WINDOWS)
        if (mSavedGLContext != nullptr && mSavedGLDC != nullptr)
        {
            wglMakeCurrent(mSavedGLDC, mSavedGLContext);
        }
#elif defined(T3D_OS_LINUX)
        if (mSavedGLContext != nullptr && mSavedGLDisplay != nullptr)
        {
            glXMakeCurrent(mSavedGLDisplay, mSavedGLWindow, mSavedGLContext);
        }
#endif
    }

    //--------------------------------------------------------------------------
    // Helper methods for resource binding (OpenGL unified binding)
    //--------------------------------------------------------------------------

    void GL4Context::bindPendingUniformBlocks(GLuint program, bool isCompute)
    {
        bool anyDirty = mUBOStructureDirty || mUBOHighSlotDirty;
        if (!anyDirty)
        {
            for (uint32_t s = 0; s < kTexStageCount; ++s)
            {
                if (mUBODirtyMask[s] != 0)
                {
                    anyDirty = true;
                    break;
                }
            }
        }

        // program 和 UBO 集合都没变就没什么可做的。每次 draw / dispatch 都重跑一遍
        // 既费时又会刷屏，而 binding point 上的绑定还在。
        if (program == mUBOBoundProgram && !anyDirty)
        {
            return;
        }

        auto itNames = mProgramUBONames.find(program);
        if (itNames == mProgramUBONames.end())
        {
            mUBOBoundProgram = program;
            mUBOStructureDirty = false;
            mUBOHighSlotDirty = false;
            for (uint32_t s = 0; s < kTexStageCount; ++s)
            {
                mUBODirtyMask[s] = 0;
            }
            mBoundProgramBlocks.clear();
            return;
        }

        TArray<ProgramUBO> &blocks = itNames->second;

        auto bindSlotToPoint = [](GLuint bindingPoint, const PendingUBO *found)
        {
            if (found != nullptr)
            {
                if (found->offset == 0 && found->size == 0)
                {
                    glBindBufferBase(GL_UNIFORM_BUFFER, bindingPoint, found->ubo);
                }
                else
                {
                    const GLsizeiptr bindSize = (found->size > 0)
                        ? static_cast<GLsizeiptr>(found->size)
                        : static_cast<GLsizeiptr>(found->bufferSize - found->offset);
                    glBindBufferRange(GL_UNIFORM_BUFFER, bindingPoint, found->ubo,
                        static_cast<GLintptr>(found->offset), bindSize);
                }
            }
            else
            {
                // 与 D3D11 槽位为空时一致，不留上一个 program 的 UBO。
                glBindBufferBase(GL_UNIFORM_BUFFER, bindingPoint, 0);
            }
        };

        // 同 program 且仅已有槽位的值（ubo/offset/size）更新时，按脏掩码 O(1) 只重绑变化槽位
        if (program == mUBOBoundProgram && !mUBOStructureDirty && !mUBOHighSlotDirty
            && mBoundProgramBlocks.size() == blocks.size())
        {
            for (size_t i = 0; i < blocks.size(); ++i)
            {
                const BoundProgramBlock &b = mBoundProgramBlocks[i];
                if (!b.multiStage && b.hasResolved)
                {
                    if (b.resolvedSlot < 32 && (mUBODirtyMask[b.resolvedStage] & (1u << b.resolvedSlot)) != 0)
                    {
                        const PendingUBO &entry = mPendingUBOs[b.resolvedStage][b.resolvedSlot];
                        bindSlotToPoint(static_cast<GLuint>(i), entry.valid ? &entry : nullptr);
                    }
                    continue;
                }

                // 多阶段共用同名块或尚未命中槽位时，若对应阶段有脏位则按单块重解析
                bool stageTouched = false;
                for (uint32_t s = 0; s < kTexStageCount; ++s)
                {
                    if ((blocks[i].stageMask & (1u << s)) != 0 && mUBODirtyMask[s] != 0)
                    {
                        stageTouched = true;
                        break;
                    }
                }
                if (!stageTouched)
                {
                    continue;
                }

                struct StageVariant { TextureUnitStage stage; ShaderVariant *variant; };
                const StageVariant graphicsStages[] = {
                    { kTexStagePS, mCurrentPSVariant.get() },
                    { kTexStageVS, mCurrentVSVariant.get() },
                    { kTexStageGS, mCurrentGSVariant.get() },
                    { kTexStageHS, mCurrentHSVariant.get() },
                    { kTexStageDS, mCurrentDSVariant.get() },
                };
                const StageVariant computeStages[] = {
                    { kTexStageCS, mCurrentCSVariant.get() },
                };
                const StageVariant *stages = isCompute ? computeStages : graphicsStages;
                const size_t stageCount = isCompute ? std::size(computeStages) : std::size(graphicsStages);

                const PendingUBO *found = nullptr;
                for (size_t s = 0; s < stageCount; ++s)
                {
                    const uint32_t stage = static_cast<uint32_t>(stages[s].stage);
                    if (stages[s].variant == nullptr || (blocks[i].stageMask & (1u << stage)) == 0)
                    {
                        continue;
                    }
                    const TArray<PendingUBO> &slots = mPendingUBOs[stage];
                    for (uint32_t slotIdx = 0; slotIdx < static_cast<uint32_t>(slots.size()); ++slotIdx)
                    {
                        const PendingUBO &entry = slots[slotIdx];
                        if (entry.valid && entry.nameHash == blocks[i].nameHash && entry.name == blocks[i].name)
                        {
                            found = &entry;
                            break;
                        }
                    }
                    if (found != nullptr)
                    {
                        break;
                    }
                }
                bindSlotToPoint(static_cast<GLuint>(i), found);
            }

            for (uint32_t s = 0; s < kTexStageCount; ++s)
            {
                mUBODirtyMask[s] = 0;
            }
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::bindPendingUniformBlocks(fast)");
            return;
        }

        mUBOBoundProgram = program;
        mUBOStructureDirty = false;
        mUBOHighSlotDirty = false;
        for (uint32_t s = 0; s < kTexStageCount; ++s)
        {
            mUBODirtyMask[s] = 0;
        }

        // compute program 只看 CS 设置的 CB，graphics program 只看当前挂了 shader 且读这个 block 的图形阶段。
        // 同名 cbuffer 在一个 program 里只有一个 block，多个阶段都设置了时以 PS 为准（与 sampler 一致）。
        struct StageVariant
        {
            TextureUnitStage    stage;
            ShaderVariant       *variant;
        };
        const StageVariant graphicsStages[] = {
            { kTexStagePS, mCurrentPSVariant.get() },
            { kTexStageVS, mCurrentVSVariant.get() },
            { kTexStageGS, mCurrentGSVariant.get() },
            { kTexStageHS, mCurrentHSVariant.get() },
            { kTexStageDS, mCurrentDSVariant.get() },
        };
        const StageVariant computeStages[] = {
            { kTexStageCS, mCurrentCSVariant.get() },
        };
        const StageVariant *stages = isCompute ? computeStages : graphicsStages;
        const size_t stageCount = isCompute ? std::size(computeStages) : std::size(graphicsStages);

        mBoundProgramBlocks.resize(blocks.size());

        // block i 在 linkProgram 里已经固定绑到 binding point i
        for (size_t i = 0; i < blocks.size(); ++i)
        {
            const String &cbufferName = blocks[i].name;
            const size_t cbufferHash = blocks[i].nameHash;
            const PendingUBO *found = nullptr;
            uint32_t foundStage = 0;
            uint32_t foundSlot = 0;
            for (size_t s = 0; s < stageCount; ++s)
            {
                const uint32_t stage = static_cast<uint32_t>(stages[s].stage);
                if (stages[s].variant == nullptr || (blocks[i].stageMask & (1u << stage)) == 0)
                {
                    continue;
                }

                const TArray<PendingUBO> &slots = mPendingUBOs[stage];
                for (uint32_t slotIdx = 0; slotIdx < static_cast<uint32_t>(slots.size()); ++slotIdx)
                {
                    const PendingUBO &entry = slots[slotIdx];
                    if (!entry.valid || entry.nameHash != cbufferHash || entry.name != cbufferName)
                    {
                        continue;
                    }

                    if (found == nullptr)
                    {
                        found = &entry;
                        foundStage = stage;
                        foundSlot = slotIdx;
                    }
                    else if ((entry.ubo != found->ubo || entry.offset != found->offset || entry.size != found->size)
                        && !blocks[i].conflictWarned)
                    {
                        // 每个 program 的每个 block 只报一次，否则每次 draw 都会刷屏
                        blocks[i].conflictWarned = true;
                        T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                            "cbuffer '%s' is set to different buffers/ranges by stage %u slot %u and stage %u slot %u, "
                            "GL links it as one block; use the former",
                            cbufferName.c_str(), foundStage, foundSlot, stage, slotIdx);
                    }
                    break;
                }
            }

            BoundProgramBlock &boundBlock = mBoundProgramBlocks[i];
            boundBlock.resolvedStage = static_cast<uint8_t>(foundStage);
            boundBlock.resolvedSlot = foundSlot;
            boundBlock.hasResolved = (found != nullptr);
            const uint32_t mask = blocks[i].stageMask;
            boundBlock.multiStage = (mask != 0 && (mask & (mask - 1)) != 0);

            bindSlotToPoint(static_cast<GLuint>(i), found);
            if (found == nullptr && blocks[i].stageMask != 0)
            {
                T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                    "No pending UBO for cbuffer '%s'", cbufferName.c_str());
            }
        }

        GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::bindPendingUniformBlocks");
    }

    //--------------------------------------------------------------------------

    /// sampler uniform 类型 -> 该类型读取的纹理 target
    static GLenum samplerTypeToTarget(GLenum samplerType)
    {
        switch (samplerType)
        {
        case GL_SAMPLER_1D:
        case GL_SAMPLER_1D_SHADOW:
        case GL_INT_SAMPLER_1D:
        case GL_UNSIGNED_INT_SAMPLER_1D:
            return GL_TEXTURE_1D;
        case GL_SAMPLER_1D_ARRAY:
        case GL_SAMPLER_1D_ARRAY_SHADOW:
        case GL_INT_SAMPLER_1D_ARRAY:
        case GL_UNSIGNED_INT_SAMPLER_1D_ARRAY:
            return GL_TEXTURE_1D_ARRAY;
        case GL_SAMPLER_2D_ARRAY:
        case GL_SAMPLER_2D_ARRAY_SHADOW:
        case GL_INT_SAMPLER_2D_ARRAY:
        case GL_UNSIGNED_INT_SAMPLER_2D_ARRAY:
            return GL_TEXTURE_2D_ARRAY;
        case GL_SAMPLER_2D_MULTISAMPLE:
        case GL_INT_SAMPLER_2D_MULTISAMPLE:
        case GL_UNSIGNED_INT_SAMPLER_2D_MULTISAMPLE:
            return GL_TEXTURE_2D_MULTISAMPLE;
        case GL_SAMPLER_2D_MULTISAMPLE_ARRAY:
        case GL_INT_SAMPLER_2D_MULTISAMPLE_ARRAY:
        case GL_UNSIGNED_INT_SAMPLER_2D_MULTISAMPLE_ARRAY:
            return GL_TEXTURE_2D_MULTISAMPLE_ARRAY;
        case GL_SAMPLER_3D:
        case GL_INT_SAMPLER_3D:
        case GL_UNSIGNED_INT_SAMPLER_3D:
            return GL_TEXTURE_3D;
        case GL_SAMPLER_CUBE:
        case GL_SAMPLER_CUBE_SHADOW:
        case GL_INT_SAMPLER_CUBE:
        case GL_UNSIGNED_INT_SAMPLER_CUBE:
            return GL_TEXTURE_CUBE_MAP;
        case GL_SAMPLER_CUBE_MAP_ARRAY_ARB:
        case GL_SAMPLER_CUBE_MAP_ARRAY_SHADOW_ARB:
        case GL_INT_SAMPLER_CUBE_MAP_ARRAY_ARB:
        case GL_UNSIGNED_INT_SAMPLER_CUBE_MAP_ARRAY_ARB:
            return GL_TEXTURE_CUBE_MAP_ARRAY;
        default:
            return GL_TEXTURE_2D;
        }
    }

    //--------------------------------------------------------------------------

    /// 像素缓冲 -> 用于采样的 GL 纹理与 target，MSAA 纹理有 resolve 纹理时采样 resolve 结果
    static bool getGLTextureBinding(PixelBuffer *buffer, GLuint &outHandle, GLenum &outTarget)
    {
        if (buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            return false;
        }

        switch (buffer->getRHIResource()->getResourceType())
        {
        case RHIResource::ResourceType::kPixelBuffer1D:
            {
                GL4PixelBuffer1D *glPB = static_cast<GL4PixelBuffer1D*>(buffer->getRHIResource().get());
                outHandle = glPB->GLTexture;
                outTarget = glPB->GLTarget;
            }
            return true;
        case RHIResource::ResourceType::kPixelBuffer2D:
            {
                GL4PixelBuffer2D *glPB = static_cast<GL4PixelBuffer2D*>(buffer->getRHIResource().get());
                if (glPB->GLMSAACount > 1 && glPB->GLResolveTex != 0)
                {
                    outHandle = glPB->GLResolveTex;
                    outTarget = GL_TEXTURE_2D;
                }
                else
                {
                    outHandle = glPB->GLTexture;
                    outTarget = glPB->GLTarget;
                }
            }
            return true;
        case RHIResource::ResourceType::kPixelBuffer3D:
            outHandle = static_cast<GL4PixelBuffer3D*>(buffer->getRHIResource().get())->GLTexture;
            outTarget = GL_TEXTURE_3D;
            return true;
        case RHIResource::ResourceType::kPixelBufferCubemap:
            {
                GL4PixelBufferCubemap *glPB = static_cast<GL4PixelBufferCubemap*>(buffer->getRHIResource().get());
                outHandle = glPB->GLTexture;
                outTarget = glPB->GLTarget;
            }
            return true;
        default:
            return false;
        }
    }

    //--------------------------------------------------------------------------

    void GL4Context::setupSamplerBindings(GLuint program, bool isCompute)
    {
        GLint numUniforms = 0;
        glGetProgramiv(program, GL_ACTIVE_UNIFORMS, &numUniforms);

        TArray<SamplerUnit> &samplerUnits = mProgramSamplerUnits[program];
        samplerUnits.clear();

        struct StageVariant
        {
            TextureUnitStage    stage;
            ShaderVariant       *variant;
        };

        // compute program 只含 CS；graphics program 不含 CS，不能去查当前 CS 的反射。
        // PS 排第一：同名 sampler 被多个阶段使用时，GL 链接后只有一个 uniform，
        // 只能指向一个纹理单元，此时以 PS 为准。
        const StageVariant graphicsStages[] = {
            { kTexStagePS, mCurrentPSVariant.get() },
            { kTexStageVS, mCurrentVSVariant.get() },
            { kTexStageGS, mCurrentGSVariant.get() },
            { kTexStageHS, mCurrentHSVariant.get() },
            { kTexStageDS, mCurrentDSVariant.get() },
        };
        const StageVariant computeStages[] = {
            { kTexStageCS, mCurrentCSVariant.get() },
        };
        const StageVariant *stages = isCompute ? computeStages : graphicsStages;
        const size_t stageCount = isCompute ? std::size(computeStages) : std::size(graphicsStages);

        // 按名称在各阶段的反射结果里查找，返回第一个命中的阶段，未命中返回 nullptr
        auto findStage = [stages, stageCount](const String &name, bool isSamplerBuf,
            TextureUnitStage &outStage, uint32_t &outHitCount) -> ShaderVariant*
        {
            ShaderVariant *hit = nullptr;
            outHitCount = 0;
            for (size_t s = 0; s < stageCount; ++s)
            {
                ShaderVariant *variant = stages[s].variant;
                if (variant == nullptr)
                {
                    continue;
                }

                const bool found = isSamplerBuf
                    ? (variant->getShaderResourceParams().count(name) > 0)
                    : (variant->getShaderSamplerParams().count(name) > 0);
                if (found)
                {
                    if (outHitCount == 0)
                    {
                        outStage = stages[s].stage;
                        hit = variant;
                    }
                    ++outHitCount;
                }
            }
            return hit;
        };

        struct PendingSampler
        {
            GLint       loc;
            String      name;
            GLenum      type;
        };
        TArray<PendingSampler> pendingSamplers;
        TSet<GLuint> reservedUnits;

        // samplerBuffer 由 bindStructuredBuffers 直接绑在「阶段起点 + 槽位」上，先占住这些单元
        for (GLint i = 0; i < numUniforms; ++i)
        {
            char name[256] = {};
            GLsizei nameLen = 0;
            GLint uniformSize = 0;
            GLenum uniformType = 0;
            glGetActiveUniform(program, i, sizeof(name), &nameLen, &uniformSize, &uniformType, name);

            TEXTURE_TYPE texType = TEXTURE_TYPE::TT_2D;
            const bool isSampler = GL4ContextBase::mapSamplerGLType(uniformType, texType);
            const bool isSamplerBuf = !isSampler && GL4ContextBase::isSamplerBufferGLType(uniformType);
            if (!isSampler && !isSamplerBuf)
            {
                continue;
            }

            const GLint loc = glGetUniformLocation(program, name);
            if (loc < 0)
            {
                continue;
            }

            if (isSampler)
            {
                pendingSamplers.push_back(PendingSampler{loc, String(name), uniformType});
                continue;
            }

            TextureUnitStage stage = kTexStagePS;
            uint32_t hitCount = 0;
            ShaderVariant *variant = findStage(name, true, stage, hitCount);
            if (variant == nullptr)
            {
                T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                    "setupSamplerBindings: could not find slot for samplerBuffer='%s'", name);
                continue;
            }

            const uint32_t slot = variant->getShaderResourceParams().at(name)->getBinding();
            if (slot >= mTexUnitCount[stage])
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER,
                    "setupSamplerBindings: samplerBuffer='%s' slot %u exceeds %u texture units of stage %u",
                    name, slot, mTexUnitCount[stage], static_cast<uint32_t>(stage));
                continue;
            }

            const GLuint unit = mTexUnitBase[stage] + slot;
            reservedUnits.insert(unit);
            glUniform1i(loc, static_cast<GLint>(unit));
        }

        // 每个 sampler uniform（即每一对纹理 + 采样器）各占本阶段的一个单元，跳过 samplerBuffer 的单元。
        // 同一张纹理配两个采样器时有两个 uniform、两个单元，draw 时两个单元都绑这张纹理。
        uint32_t nextUnit[kTexStageCount] = {};
        uint32_t fallbackSlot = 0;
        for (const PendingSampler &ps : pendingSamplers)
        {
            const CombinedSamplerName parsed = parseCombinedSamplerName(ps.name);

            SamplerUnit su;
            su.target = samplerTypeToTarget(ps.type);

            uint32_t hitCount = 0;
            ShaderVariant *variant = findStage(parsed.texName, false, su.stage, hitCount);
            if (variant != nullptr)
            {
                const ShaderSamplerParams &params = variant->getShaderSamplerParams();
                su.texSlot = params.at(parsed.texName)->getTexBinding();

                if (!parsed.samplerKey.empty())
                {
                    const auto itr = params.find(parsed.samplerKey);
                    if (itr != params.end())
                    {
                        su.samplerSlot = itr->second->getSamplerBinding();
                    }
                    else
                    {
                        T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                            "setupSamplerBindings: sampler='%s' has no reflected sampler '%s', it samples without a sampler object",
                            ps.name.c_str(), parsed.samplerKey.c_str());
                    }
                }

                if (hitCount > 1)
                {
                    T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                        "setupSamplerBindings: sampler='%s' is used by %u stages, GL links it as one uniform; "
                        "it reads the texture bound to stage %u slot %u",
                        ps.name.c_str(), hitCount, static_cast<uint32_t>(su.stage), su.texSlot);
                }
            }
            else
            {
                // 没有反射结果（不应该发生），按 uniform 顺序把纹理与采样器放在同一个槽位
                su.stage = isCompute ? kTexStageCS : kTexStagePS;
                su.texSlot = fallbackSlot;
                su.samplerSlot = fallbackSlot;
                ++fallbackSlot;
                T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                    "setupSamplerBindings: could not find slot for sampler='%s' texName='%s', fallback slot=%u",
                    ps.name.c_str(), parsed.texName.c_str(), su.texSlot);
            }

            uint32_t &next = nextUnit[su.stage];
            while (next < mTexUnitCount[su.stage] && reservedUnits.count(mTexUnitBase[su.stage] + next) > 0)
            {
                ++next;
            }
            if (next >= mTexUnitCount[su.stage])
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER,
                    "setupSamplerBindings: sampler='%s' exceeds %u texture units of stage %u",
                    ps.name.c_str(), mTexUnitCount[su.stage], static_cast<uint32_t>(su.stage));
                continue;
            }

            su.unit = mTexUnitBase[su.stage] + next;
            ++next;

            glUniform1i(ps.loc, static_cast<GLint>(su.unit));
            samplerUnits.push_back(su);

            T3D_LOG_DEBUG(LOG_TAG_GL4RENDERER,
                "setupSamplerBindings: sampler='%s' -> stage %u t%u s%d, texUnit=%u",
                ps.name.c_str(), static_cast<uint32_t>(su.stage), su.texSlot,
                su.samplerSlot == UINT32_MAX ? -1 : static_cast<int32_t>(su.samplerSlot), su.unit);
        }
    }

    //--------------------------------------------------------------------------

    void GL4Context::markResolveDirty(GL4PixelBuffer2D *buffer)
    {
        if (buffer != nullptr && buffer->GLResolveTex != 0)
        {
            buffer->ResolveDirty = true;
        }
    }

    //--------------------------------------------------------------------------

    void GL4Context::markBoundColorBuffersResolveDirty()
    {
        for (uint32_t i = 0; i < mBoundColorBufferCount; ++i)
        {
            markResolveDirty(mBoundColorBuffers[i]);
        }
    }

    //--------------------------------------------------------------------------

    bool GL4Context::isBoundAsActiveColorTarget(const GL4PixelBuffer2D *buffer) const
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

    void GL4Context::ensureResolveUpToDate(GL4PixelBuffer2D *pb)
    {
        if (pb == nullptr || pb->GLResolveTex == 0 || pb->GLResolveFBO == 0
            || pb->GLTexture == 0 || !pb->ResolveDirty
            || pb->GLWidth == 0 || pb->GLHeight == 0)
        {
            return;
        }

        // 1) 临时挂起条件渲染谓词，避免假谓词吞掉按需 Resolve
        const bool suspendedPredicate = (mCurrentPredicate != nullptr);
        if (suspendedPredicate)
        {
            glEndConditionalRender();
        }

        // 2) 保存并恢复 READ/DRAW FBO、GL_SCISSOR_TEST 与 GL_COLOR_WRITEMASK
        GLint prevReadFBO = 0;
        GLint prevDrawFBO = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevReadFBO);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDrawFBO);

        {
            ClearMaskGuard maskGuard(GL_COLOR_BUFFER_BIT);

            if (mScratchReadFBO == 0)
            {
                glGenFramebuffers(1, &mScratchReadFBO);
            }
            // 使用 mScratchReadFBO 只挂当前一张 MSAA 颜色纹理，避免原 GLFBO 上残留 MRT/外部深度附件导致不完整
            glBindFramebuffer(GL_READ_FRAMEBUFFER, mScratchReadFBO);
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D_MULTISAMPLE, pb->GLTexture, 0);
            glReadBuffer(GL_COLOR_ATTACHMENT0);

            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, pb->GLResolveFBO);
            glDrawBuffer(GL_COLOR_ATTACHMENT0);
            syncFramebufferSRGB();

            glBlitFramebuffer(0, 0, static_cast<GLint>(pb->GLWidth), static_cast<GLint>(pb->GLHeight),
                0, 0, static_cast<GLint>(pb->GLWidth), static_cast<GLint>(pb->GLHeight),
                GL_COLOR_BUFFER_BIT, GL_NEAREST);

            glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D_MULTISAMPLE, 0, 0);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prevReadFBO));
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDrawFBO));
            syncFramebufferSRGB();
        }

        if (suspendedPredicate && mCurrentPredicate != nullptr)
        {
            glBeginConditionalRender(mCurrentPredicate->GLQueries[0], GL_QUERY_BY_REGION_WAIT);
        }

        pb->ResolveDirty = false;
        GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::ensureResolveUpToDate");
    }

    //--------------------------------------------------------------------------

    void GL4Context::bindPendingTextures(GLuint program)
    {
        // 在早退之前检查当前 program 实际消费的 MSAA 颜色纹理：
        // 同帧「写 -> 读 -> 再写 -> 再读」且未重绑纹理时，必须在此处按需 Resolve；
        // 若该纹理同时挂在当前活跃 FBO 颜色附件上，则拦截自采样 Hazard 并解绑该单元。
        bool hasActiveHazard = false;
        const auto itr = mProgramSamplerUnits.find(program);
        if (itr != mProgramSamplerUnits.end() && !itr->second.empty())
        {
            for (const SamplerUnit &su : itr->second)
            {
                const PixelBuffers &textures = mStageTextures[su.stage];
                if (su.texSlot >= textures.size() || textures[su.texSlot] == nullptr)
                {
                    continue;
                }
                const RHIResourcePtr &rhiRes = textures[su.texSlot]->getRHIResource();
                if (rhiRes == nullptr || rhiRes->getResourceType() != RHIResource::ResourceType::kPixelBuffer2D)
                {
                    continue;
                }
                GL4PixelBuffer2D *glPB = static_cast<GL4PixelBuffer2D *>(rhiRes.get());
                if (glPB->GLResolveTex == 0)
                {
                    continue;
                }
                if (isBoundAsActiveColorTarget(glPB))
                {
                    T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                        "bindPendingTextures : MSAA render texture is bound as both active color render target and sampler unit [%u]; unbinding texture unit during this pass !",
                        su.unit);
                    hasActiveHazard = true;
                    mTexturesDirty = true;
                }
                else if (glPB->ResolveDirty)
                {
                    ensureResolveUpToDate(glPB);
                }
            }
        }

        if (!mTexturesDirty && mLastTextureBoundProgram == program)
        {
            return;
        }
        mTexturesDirty = hasActiveHazard;
        mLastTextureBoundProgram = program;

        if (itr == mProgramSamplerUnits.end() || itr->second.empty())
        {
            return;
        }

        // 每次 draw 都重绑：创建、上传纹理时会占用 GL_TEXTURE0 上的绑定，不能假设单元上的内容没变
        for (const SamplerUnit &su : itr->second)
        {
            GLuint texHandle = 0;
            GLenum texTarget = su.target;
            const PixelBuffers &textures = mStageTextures[su.stage];
            const TextureSubresources &subs = mStageTextureSubs[su.stage];
            if (su.texSlot < textures.size())
            {
                bool blockedByHazard = false;
                if (textures[su.texSlot] != nullptr && textures[su.texSlot]->getRHIResource() != nullptr
                    && textures[su.texSlot]->getRHIResource()->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
                {
                    GL4PixelBuffer2D *glPB = static_cast<GL4PixelBuffer2D *>(textures[su.texSlot]->getRHIResource().get());
                    if (glPB->GLResolveTex != 0 && isBoundAsActiveColorTarget(glPB))
                    {
                        blockedByHazard = true;
                    }
                }

                if (!blockedByHazard)
                {
                    if (su.texSlot < subs.size() && !subs[su.texSlot].isDefault())
                    {
                        GLint level = 0;
                        if (!getGLSubresourceTexture(textures[su.texSlot].get(), subs[su.texSlot], false,
                            texHandle, texTarget, level, "bindPendingTextures"))
                        {
                            texHandle = 0;
                            texTarget = su.target;
                        }
                    }
                    else
                    {
                        getGLTextureBinding(textures[su.texSlot].get(), texHandle, texTarget);
                    }
                }
            }

            GLuint samplerHandle = 0;
            const Samplers &samplers = mStageSamplers[su.stage];
            if (su.samplerSlot < samplers.size() && samplers[su.samplerSlot] != nullptr
                && samplers[su.samplerSlot]->getRHIState() != nullptr)
            {
                samplerHandle = static_cast<GL4SamplerState*>(samplers[su.samplerSlot]->getRHIState().get())->GLSampler;
            }

            glActiveTexture(GL_TEXTURE0 + su.unit);
            glBindTexture(texTarget, texHandle);
            // handle==0 也要绑：sampler object 是全局状态，不显式解绑就会
            // 把上一 pass 的采样参数（比如 comparison 模式）留给下一 pass。
            glBindSampler(su.unit, samplerHandle);

            mTexUnitUsed[su.stage] = std::max(mTexUnitUsed[su.stage], su.unit - mTexUnitBase[su.stage] + 1);
        }
        glActiveTexture(GL_TEXTURE0);

        GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::bindPendingTextures");
    }

    //--------------------------------------------------------------------------

    void GL4Context::setupStorageBlockBindings(GLuint program, bool isCompute)
    {
        TArray<StorageBlock> &blocks = mProgramStorageBlocks[program];
        blocks.clear();

        GLint numBlocks = 0;
        glGetProgramInterfaceiv(program, GL_SHADER_STORAGE_BLOCK, GL_ACTIVE_RESOURCES, &numBlocks);
        if (numBlocks <= 0)
        {
            return;
        }

        struct ParsedBlock
        {
            GLuint                          index;
            GLint                           binding;
            GL4ContextBase::BufferBlockName name;
        };
        TArray<ParsedBlock> parsedBlocks;
        TMap<String, GLint> ownerBindings;
        GLint maxLegacyBinding = -1;

        for (GLint i = 0; i < numBlocks; ++i)
        {
            char name[256] = {};
            GLsizei nameLen = 0;
            glGetProgramResourceName(program, GL_SHADER_STORAGE_BLOCK, i, sizeof(name), &nameLen, name);

            const GLenum prop = GL_BUFFER_BINDING;
            GLint binding = 0;
            glGetProgramResourceiv(program, GL_SHADER_STORAGE_BLOCK, i, 1, &prop, 1, nullptr, &binding);

            ParsedBlock parsed {static_cast<GLuint>(i), binding, {}};
            if (!GL4ContextBase::parseBufferBlockName(String(name), parsed.name))
            {
                // 手写 GLSL：保持 shader 里的 binding，按调用方约定的槽位读 mLegacySSBOs
                StorageBlock block;
                block.binding = static_cast<GLuint>(binding);
                block.source = StorageBlock::Source::kLegacy;
                block.slot = static_cast<uint32_t>(binding);
                blocks.push_back(block);
                maxLegacyBinding = std::max(maxLegacyBinding, binding);
                continue;
            }

            if (!parsed.name.isCounter)
            {
                ownerBindings[parsed.name.name] = binding;
            }
            parsedBlocks.push_back(parsed);
        }

        // 只有 graphics program 的 SRV 需要确定阶段，以 PS 为准，与 sampler、cbuffer 一致
        auto findSRVStage = [this](const String &name) -> TextureUnitStage
        {
            const std::pair<TextureUnitStage, ShaderVariant*> stages[] = {
                { kTexStagePS, mCurrentPSVariant.get() },
                { kTexStageVS, mCurrentVSVariant.get() },
                { kTexStageGS, mCurrentGSVariant.get() },
                { kTexStageHS, mCurrentHSVariant.get() },
                { kTexStageDS, mCurrentDSVariant.get() },
            };
            for (const auto &s : stages)
            {
                if (s.second != nullptr && s.second->getShaderResourceParams().count(name) > 0)
                {
                    return s.first;
                }
            }
            T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                "setupStorageBlockBindings: no stage reflects storage buffer '%s', assuming PS", name.c_str());
            return kTexStagePS;
        };

        // DXC 的 binding 就是 HLSL 的 t# / u#，SRV 与 UAV 会撞到同一个绑定点，计数器的 binding 由 DXC 另行分配。
        // 这里把 HLSLCross 生成的块全部改到手写块之后的绑定点上，槽位按 t# / u# 记录
        GLuint nextBinding = static_cast<GLuint>(maxLegacyBinding + 1);
        for (const ParsedBlock &parsed : parsedBlocks)
        {
            const bool isUAV = parsed.name.isCounter
                || parsed.name.kind == ShaderResourceParam::Kind::kStructuredUAV
                || parsed.name.kind == ShaderResourceParam::Kind::kByteAddressUAV
                || parsed.name.kind == ShaderResourceParam::Kind::kAppendUAV
                || parsed.name.kind == ShaderResourceParam::Kind::kConsumeUAV;

            GLint slot = parsed.binding;
            if (parsed.name.isCounter)
            {
                const auto owner = ownerBindings.find(parsed.name.name);
                if (owner == ownerBindings.end())
                {
                    T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                        "setupStorageBlockBindings: counter of '%s' has no owner buffer block, ignored",
                        parsed.name.name.c_str());
                    continue;
                }
                slot = owner->second;
            }

            if (nextBinding >= mMaxStorageBufferBindings)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER,
                    "setupStorageBlockBindings: storage buffer '%s' needs binding %u, exceeds %u bindings",
                    parsed.name.name.c_str(), nextBinding, mMaxStorageBufferBindings);
                continue;
            }

            StorageBlock block;
            block.binding = nextBinding++;
            block.source = isUAV ? StorageBlock::Source::kUAV : StorageBlock::Source::kSRV;
            // graphics program 里只有 PS 能写 UAV
            block.stage = isCompute ? kTexStageCS : (isUAV ? kTexStagePS : findSRVStage(parsed.name.name));
            block.slot = static_cast<uint32_t>(std::max(slot, 0));
            block.isCounter = parsed.name.isCounter;
            glShaderStorageBlockBinding(program, parsed.index, block.binding);
            blocks.push_back(block);
        }
    }

    //--------------------------------------------------------------------------

    enum class VertexInputKind : uint32_t
    {
        kFloat,
        kInteger,
        kDouble,
    };

    /// 返回 VS 输入的分量类型，outColumns 为一个元素占用的 location 数（矩阵按列）
    static VertexInputKind getVertexInputKind(GLenum type, GLint &outColumns)
    {
        outColumns = 1;
        switch (type)
        {
        case GL_FLOAT_MAT2:
        case GL_FLOAT_MAT2x3:
        case GL_FLOAT_MAT2x4:
            outColumns = 2;
            return VertexInputKind::kFloat;
        case GL_FLOAT_MAT3:
        case GL_FLOAT_MAT3x2:
        case GL_FLOAT_MAT3x4:
            outColumns = 3;
            return VertexInputKind::kFloat;
        case GL_FLOAT_MAT4:
        case GL_FLOAT_MAT4x2:
        case GL_FLOAT_MAT4x3:
            outColumns = 4;
            return VertexInputKind::kFloat;
        case GL_INT:
        case GL_INT_VEC2:
        case GL_INT_VEC3:
        case GL_INT_VEC4:
        case GL_UNSIGNED_INT:
        case GL_UNSIGNED_INT_VEC2:
        case GL_UNSIGNED_INT_VEC3:
        case GL_UNSIGNED_INT_VEC4:
            return VertexInputKind::kInteger;
        case GL_DOUBLE:
        case GL_DOUBLE_VEC2:
        case GL_DOUBLE_VEC3:
        case GL_DOUBLE_VEC4:
            return VertexInputKind::kDouble;
        case GL_DOUBLE_MAT2:
        case GL_DOUBLE_MAT2x3:
        case GL_DOUBLE_MAT2x4:
            outColumns = 2;
            return VertexInputKind::kDouble;
        case GL_DOUBLE_MAT3:
        case GL_DOUBLE_MAT3x2:
        case GL_DOUBLE_MAT3x4:
            outColumns = 3;
            return VertexInputKind::kDouble;
        case GL_DOUBLE_MAT4:
        case GL_DOUBLE_MAT4x2:
        case GL_DOUBLE_MAT4x3:
            outColumns = 4;
            return VertexInputKind::kDouble;
        default:
            break;
        }
        return VertexInputKind::kFloat;
    }

    /// 把 "TEXCOORD0" 拆成大写的语义名与序号，没有序号时为 0
    static void splitVertexSemantic(const String &semantic, String &outName, uint32_t &outIndex)
    {
        size_t digits = semantic.size();
        while (digits > 0 && std::isdigit(static_cast<unsigned char>(semantic[digits - 1])))
        {
            --digits;
        }

        outName = semantic.substr(0, digits);
        for (char &c : outName)
        {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        outIndex = (digits < semantic.size())
            ? static_cast<uint32_t>(std::strtoul(semantic.c_str() + digits, nullptr, 10)) : 0;
    }

    //--------------------------------------------------------------------------

    void GL4Context::setupVertexInputs(GLuint program)
    {
        static const String kSemanticPrefix = "in_var_";

        ProgramVertexInputs &programInputs = mProgramVertexInputs[program];
        TArray<VertexInput> &inputs = programInputs.inputs;
        inputs.clear();
        programInputs.bySemantic = false;

        GLint numInputs = 0;
        glGetProgramInterfaceiv(program, GL_PROGRAM_INPUT, GL_ACTIVE_RESOURCES, &numInputs);
        for (GLint i = 0; i < numInputs; ++i)
        {
            const GLenum props[] = { GL_LOCATION, GL_TYPE, GL_ARRAY_SIZE };
            GLint values[3] = { -1, GL_FLOAT, 1 };
            glGetProgramResourceiv(program, GL_PROGRAM_INPUT, static_cast<GLuint>(i), 3, props, 3, nullptr, values);
            // gl_VertexID / gl_InstanceID 等内建变量没有 location
            if (values[0] < 0)
            {
                continue;
            }

            char name[256] = {};
            glGetProgramResourceName(program, GL_PROGRAM_INPUT, static_cast<GLuint>(i), sizeof(name), nullptr, name);

            VertexInput input;
            input.name = name;
            input.location = values[0];
            input.type = static_cast<GLenum>(values[1]);
            GLint columns = 1;
            getVertexInputKind(input.type, columns);
            input.locationCount = columns * std::max(values[2], 1);
            // HLSLCross 生成的 GLSL 以 in_var_<语义> 命名 VS 输入；手写 GLSL 拿不到语义
            input.hasSemantic = StringUtil::startsWith(input.name, kSemanticPrefix);
            if (input.hasSemantic)
            {
                splitVertexSemantic(input.name.substr(kSemanticPrefix.size()), input.semanticName, input.semanticIndex);
                programInputs.bySemantic = true;
            }
            inputs.push_back(input);
        }

        std::sort(inputs.begin(), inputs.end(),
            [](const VertexInput &a, const VertexInput &b) { return a.location < b.location; });

        // 按下标映射时 location 与 VS 输入无关，所有这类 program 共用一个签名
        String key = "I";
        if (programInputs.bySemantic)
        {
            std::stringstream ss;
            ss << "S";
            for (const VertexInput &input : inputs)
            {
                if (input.hasSemantic)
                {
                    ss << ";" << input.semanticName << ":" << input.semanticIndex << ":" << input.location
                        << ":" << input.locationCount;
                }
            }
            key = ss.str();
        }

        auto itr = mVertexInputSignatures.find(key);
        if (itr == mVertexInputSignatures.end())
        {
            const uint32_t signature = static_cast<uint32_t>(mVertexInputSignatures.size()) + 1;
            itr = mVertexInputSignatures.emplace(key, signature).first;
        }
        programInputs.signature = itr->second;
    }

    //--------------------------------------------------------------------------

    void GL4Context::applyVertexLayout(GLuint program)
    {
        GL4VertexDeclaration *decl = mCurrentVertexDecl.get();
        if (decl == nullptr)
        {
            return;
        }

        auto itr = mProgramVertexInputs.find(program);
        const ProgramVertexInputs *programInputs = (itr != mProgramVertexInputs.end()) ? &itr->second : nullptr;
        const uint32_t signature = (programInputs != nullptr) ? programInputs->signature : 0;
        if (decl->AppliedBufferRevision == mVertexBufferRevision && decl->AppliedSignature == signature
            && signature != 0)
        {
            return;
        }

        // 快速路径：当同一顶点声明与当前 shader signature 已匹配过且全部有效属性已启用、
        // 且所有涉及的 VB 槽位均有效时，跳过 glDisableVertexAttribArray、语义遍历和 glEnableVertexAttribArray/glVertexAttribDivisor，
        // 仅重绑变化后的 VBO 指针。
        if (decl->AppliedSignature == signature && signature != 0 && decl->AllMatchedAttribsBound)
        {
            const TArray<GL4VertexDeclaration::Attribute> &attributes = decl->Attributes;
            bool canFastBind = (decl->AttribLocations.size() == attributes.size());
            if (canFastBind)
            {
                for (size_t a = 0; a < attributes.size(); ++a)
                {
                    if (decl->AttribLocations[a] < 0)
                    {
                        continue;
                    }
                    const uint32_t slot = attributes[a].slot;
                    if (slot >= mVertexBufferBindings.size()
                        || mVertexBufferBindings[slot].buffer == nullptr
                        || mVertexBufferBindings[slot].buffer->getRHIResource() == nullptr)
                    {
                        canFastBind = false;
                        break;
                    }
                }
            }
            if (canFastBind)
            {
                GLuint lastBoundVB = 0;
                for (size_t a = 0; a < attributes.size(); ++a)
                {
                    const GLint location = decl->AttribLocations[a];
                    if (location < 0)
                    {
                        continue;
                    }
                    const GL4VertexDeclaration::Attribute &attrib = attributes[a];
                    const VertexBufferBinding &binding = mVertexBufferBindings[attrib.slot];
                    const GLuint vbHandle = static_cast<GL4VertexBuffer*>(binding.buffer->getRHIResource().get())->GLBuffer;
                    if (vbHandle != lastBoundVB)
                    {
                        glBindBuffer(GL_ARRAY_BUFFER, vbHandle);
                        lastBoundVB = vbHandle;
                    }
                    const GLuint loc = static_cast<GLuint>(location);
                    const GLint size = GL4Mapping::getVertexAttribSize(attrib.type);
                    const GLenum type = GL4Mapping::getVertexAttribType(attrib.type);
                    const GLsizei stride = static_cast<GLsizei>(binding.stride);
                    const void *pointer = reinterpret_cast<const void*>(
                        static_cast<uintptr_t>(binding.offset) + static_cast<uintptr_t>(attrib.offset));
                    if (GL4Mapping::isIntegerAttrib(attrib.type))
                    {
                        glVertexAttribIPointer(loc, size, type, stride, pointer);
                    }
                    else
                    {
                        glVertexAttribPointer(loc, size, type, GL4Mapping::getVertexAttribNormalized(attrib.type), stride, pointer);
                    }
                }
                decl->AppliedBufferRevision = mVertexBufferRevision;
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::applyVertexLayout(fast)");
                return;
            }
        }

        if (mMaxVertexAttribs == 0)
        {
            glGetIntegerv(GL_MAX_VERTEX_ATTRIBS, &mMaxVertexAttribs);
        }

        for (GLuint location : decl->EnabledLocations)
        {
            glDisableVertexAttribArray(location);
        }
        decl->EnabledLocations.clear();

        const TArray<GL4VertexDeclaration::Attribute> &attributes = decl->Attributes;
        decl->AttribLocations.assign(attributes.size(), -1);
        bool allMatchedBound = true;

        for (size_t a = 0; a < attributes.size(); ++a)
        {
            const GL4VertexDeclaration::Attribute &attrib = attributes[a];

            GLint location = -1;
            if (programInputs != nullptr && programInputs->bySemantic)
            {
                // 矩阵与数组输入的每个 location 对应依次递增的语义序号，与 HLSL 一致
                for (const VertexInput &input : programInputs->inputs)
                {
                    if (input.hasSemantic && input.semanticName == attrib.semanticName
                        && attrib.semanticIndex >= input.semanticIndex
                        && attrib.semanticIndex < input.semanticIndex + static_cast<uint32_t>(input.locationCount))
                    {
                        location = input.location + static_cast<GLint>(attrib.semanticIndex - input.semanticIndex);
                        break;
                    }
                }
            }
            else if (static_cast<GLint>(a) < mMaxVertexAttribs)
            {
                location = static_cast<GLint>(a);
            }

            // VS 不读取的属性不启用，与 D3D11 忽略输入布局里多余的元素一致
            if (location < 0)
            {
                continue;
            }
            decl->AttribLocations[a] = location;

            if (attrib.slot >= mVertexBufferBindings.size())
            {
                allMatchedBound = false;
                continue;
            }
            const VertexBufferBinding &binding = mVertexBufferBindings[attrib.slot];
            if (binding.buffer == nullptr || binding.buffer->getRHIResource() == nullptr)
            {
                allMatchedBound = false;
                continue;
            }

            GL4VertexBuffer *glVB = static_cast<GL4VertexBuffer*>(binding.buffer->getRHIResource().get());
            glBindBuffer(GL_ARRAY_BUFFER, glVB->GLBuffer);

            const GLuint loc = static_cast<GLuint>(location);
            const GLint size = GL4Mapping::getVertexAttribSize(attrib.type);
            const GLenum type = GL4Mapping::getVertexAttribType(attrib.type);
            const GLsizei stride = static_cast<GLsizei>(binding.stride);
            const void *pointer = reinterpret_cast<const void*>(
                static_cast<uintptr_t>(binding.offset) + static_cast<uintptr_t>(attrib.offset));

            glEnableVertexAttribArray(loc);
            decl->EnabledLocations.push_back(loc);
            if (GL4Mapping::isIntegerAttrib(attrib.type))
            {
                glVertexAttribIPointer(loc, size, type, stride, pointer);
            }
            else
            {
                glVertexAttribPointer(loc, size, type, GL4Mapping::getVertexAttribNormalized(attrib.type), stride, pointer);
            }

            if (attrib.perInstance)
            {
                glVertexAttribDivisor(loc, static_cast<GLuint>(attrib.instanceStepRate > 0 ? attrib.instanceStepRate : 1));
            }
            else
            {
                glVertexAttribDivisor(loc, 0);
            }
        }

        decl->AppliedBufferRevision = mVertexBufferRevision;
        decl->AppliedSignature = signature;
        decl->AllMatchedAttribsBound = allMatchedBound;

        GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::applyVertexLayout");
    }

    //--------------------------------------------------------------------------

    void GL4Context::validateVertexInputs(GLuint program)
    {
        // 没有绑定 VAO 时 core profile 的 draw 本身就会报 GL_INVALID_OPERATION
        GL4VertexDeclaration *decl = mCurrentVertexDecl.get();
        if (decl == nullptr)
        {
            return;
        }

        auto itr = mProgramVertexInputs.find(program);
        if (itr == mProgramVertexInputs.end() || itr->second.inputs.empty())
        {
            return;
        }

        if (!decl->ValidatedPrograms.insert(program).second)
        {
            return;
        }

        const ProgramVertexInputs &programInputs = itr->second;
        const TArray<GL4VertexDeclaration::Attribute> &attributes = decl->Attributes;
        uint32_t mismatches = 0;

        for (const VertexInput &input : programInputs.inputs)
        {
            GLint columns = 1;
            const VertexInputKind kind = getVertexInputKind(input.type, columns);

            if (kind == VertexInputKind::kDouble)
            {
                T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                    "Vertex input mismatch: VS input '%s' is a double type, vertex attributes are always fed as "
                    "float or integer (glVertexAttribLPointer is not used)",
                    input.name.c_str());
                ++mismatches;
            }

            for (GLint i = 0; i < input.locationCount; ++i)
            {
                const GLint location = input.location + i;

                size_t attribIndex = attributes.size();
                for (size_t a = 0; a < decl->AttribLocations.size(); ++a)
                {
                    if (decl->AttribLocations[a] == location)
                    {
                        attribIndex = a;
                        break;
                    }
                }

                if (attribIndex == attributes.size())
                {
                    if (input.hasSemantic)
                    {
                        T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                            "Vertex input mismatch: VS input '%s' needs %s%u, but the vertex declaration has no such "
                            "attribute, the input reads (0, 0, 0, 1)",
                            input.name.c_str(), input.semanticName.c_str(), input.semanticIndex + static_cast<uint32_t>(i));
                    }
                    else
                    {
                        T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                            "Vertex input mismatch: VS input '%s' reads location %d, but the vertex declaration has only "
                            "%u attributes, the input reads (0, 0, 0, 1)",
                            input.name.c_str(), location, static_cast<uint32_t>(attributes.size()));
                    }
                    ++mismatches;
                    continue;
                }

                const GL4VertexDeclaration::Attribute &attrib = attributes[attribIndex];

                GLint enabled = GL_FALSE;
                glGetVertexAttribiv(static_cast<GLuint>(location), GL_VERTEX_ATTRIB_ARRAY_ENABLED, &enabled);
                if (!enabled)
                {
                    T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                        "Vertex input mismatch: VS input '%s' reads attribute %s%u on slot %u, "
                        "but no vertex buffer has been set on that slot",
                        input.name.c_str(), attrib.semanticName.c_str(), attrib.semanticIndex, attrib.slot);
                    ++mismatches;
                }

                const bool attribInteger = GL4Mapping::isIntegerAttrib(attrib.type);
                if (kind != VertexInputKind::kDouble && (kind == VertexInputKind::kInteger) != attribInteger)
                {
                    T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                        "Vertex input mismatch: VS input '%s' is %s, but attribute %s%u is %s, "
                        "the values read are undefined",
                        input.name.c_str(),
                        kind == VertexInputKind::kInteger ? "integer" : "float",
                        attrib.semanticName.c_str(), attrib.semanticIndex,
                        attribInteger ? "integer" : "float");
                    ++mismatches;
                }
            }
        }

        if (mismatches > 0)
        {
            std::stringstream ss;
            ss << "Vertex input mismatch: declaration [";
            for (size_t i = 0; i < attributes.size(); ++i)
            {
                ss << (i > 0 ? ", " : "") << attributes[i].semanticName << attributes[i].semanticIndex
                    << "@slot" << attributes[i].slot << "->";
                const GLint location = (i < decl->AttribLocations.size()) ? decl->AttribLocations[i] : -1;
                if (location >= 0)
                {
                    ss << location;
                }
                else
                {
                    ss << "unused";
                }
            }
            ss << "], VS inputs [";
            for (size_t i = 0; i < programInputs.inputs.size(); ++i)
            {
                ss << (i > 0 ? ", " : "") << programInputs.inputs[i].location << ":" << programInputs.inputs[i].name;
            }
            ss << "]";
            T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "%s", ss.str().c_str());
        }
    }

    //--------------------------------------------------------------------------

    void GL4Context::bindPendingStorageBuffers(GLuint program)
    {
        if (!mSSBODirty && mLastSSBOBoundProgram == program)
        {
            return;
        }
        mSSBODirty = false;
        mLastSSBOBoundProgram = program;

        const auto itr = mProgramStorageBlocks.find(program);
        if (itr == mProgramStorageBlocks.end() || itr->second.empty())
        {
            return;
        }

        for (const StorageBlock &block : itr->second)
        {
            const TArray<RenderBufferPtr> *table = nullptr;
            switch (block.source)
            {
            case StorageBlock::Source::kSRV:
                table = &mStageSRVs[block.stage];
                break;
            case StorageBlock::Source::kUAV:
                table = (block.stage == kTexStagePS) ? &mPSUAVs : &mCSUAVs;
                break;
            case StorageBlock::Source::kLegacy:
            default:
                table = &mLegacySSBOs;
                break;
            }

            RenderBuffer *rb = (block.slot < table->size()) ? (*table)[block.slot].get() : nullptr;
            GLuint handle = 0;
            if (rb != nullptr && rb->getRHIResource() != nullptr)
            {
                if (!block.isCounter)
                {
                    handle = getGLBufferHandle(rb);
                }
                else if (rb->getRHIResource()->getResourceType() == RHIResource::ResourceType::kStructuredBuffer)
                {
                    const GL4StructuredBuffer *glSB = static_cast<const GL4StructuredBuffer*>(rb->getRHIResource().get());
                    handle = glSB->HasCounter ? glSB->GLCounterBuffer : 0;
                }
            }

            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, block.binding, handle);
        }

        GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::bindPendingStorageBuffers");
    }

    //--------------------------------------------------------------------------

    void GL4Context::setLegacyStorageBuffer(uint32_t slot, const RenderBufferPtr &buffer)
    {
        if (slot >= mMaxStorageBufferBindings)
        {
            return;
        }
        if (mLegacySSBOs.size() <= slot)
        {
            mLegacySSBOs.resize(slot + 1);
        }
        mLegacySSBOs[slot] = buffer;
        mSSBODirty = true;
    }

    //--------------------------------------------------------------------------

    void GL4Context::stagePendingUBOSlot(TextureUnitStage stage, uint32_t slot, ConstantBuffer *buffer,
        const ConstantBufferRange &range)
    {
        TArray<PendingUBO> &slots = mPendingUBOs[stage];
        if (slot >= slots.size())
        {
            slots.resize(slot + 1);
        }

        if (buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            if (slots[slot].valid)
            {
                slots[slot].valid = false;
                slots[slot].name.clear();
                slots[slot].nameHash = 0;
                slots[slot].ubo = 0;
                slots[slot].offset = 0;
                slots[slot].size = 0;
                slots[slot].bufferSize = 0;
                mUBOStructureDirty = true;
            }
            return;
        }

        const String &name = buffer->getName();
        const GLuint ubo = static_cast<GL4ConstantBuffer*>(buffer->getRHIResource().get())->GLBuffer;
        const size_t bufSize = buffer->getGPUSizeInBytes();

        PendingUBO &cur = slots[slot];
        if (cur.valid && cur.name == name)
        {
            if (cur.ubo != ubo || cur.offset != range.offset || cur.size != range.size || cur.bufferSize != bufSize)
            {
                cur.ubo = ubo;
                cur.offset = range.offset;
                cur.size = range.size;
                cur.bufferSize = bufSize;
                if (slot < 32)
                {
                    mUBODirtyMask[stage] |= (1u << slot);
                }
                else
                {
                    mUBOHighSlotDirty = true;
                }
            }
            return;
        }

        const size_t nameHash = std::hash<String>{}(name);
        // GL 按 cbuffer 名绑定，同一阶段的同名 CB 只保留最后设置的槽位
        for (uint32_t idx = 0; idx < static_cast<uint32_t>(slots.size()); ++idx)
        {
            if (idx != slot && slots[idx].valid && slots[idx].nameHash == nameHash && slots[idx].name == name)
            {
                slots[idx].valid = false;
                slots[idx].name.clear();
                slots[idx].nameHash = 0;
                slots[idx].ubo = 0;
                slots[idx].offset = 0;
                slots[idx].size = 0;
                slots[idx].bufferSize = 0;
            }
        }

        cur.name = name;
        cur.nameHash = nameHash;
        cur.ubo = ubo;
        cur.offset = range.offset;
        cur.size = range.size;
        cur.bufferSize = bufSize;
        cur.valid = true;
        mUBOStructureDirty = true;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::stageConstantBuffer(TextureUnitStage stage, uint32_t slot, ConstantBuffer *buffer,
        const ConstantBufferRange &range, const char *func)
    {
        if (!mCapabilities.checkConstantBufferRange(LOG_TAG_GL4RENDERER, func, slot, buffer, range, false))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](TextureUnitStage stage, uint32_t slot, const ConstantBufferPtr &buffer, ConstantBufferRange range)
        {
            stagePendingUBOSlot(stage, slot, buffer.get(), range);
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, stage, slot, ConstantBufferPtr(buffer), range);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::stageConstantBuffers(TextureUnitStage stage, uint32_t startSlot, const ConstantBuffers &buffers,
        const ConstantBufferRanges &ranges, const char *func)
    {
        if (static_cast<uint64_t>(startSlot) + buffers.size() > std::numeric_limits<uint32_t>::max())
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : slot range overflows, startSlot=%u, count=%u !",
                func, startSlot, static_cast<uint32_t>(buffers.size()));
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mCapabilities.checkConstantBufferRanges(LOG_TAG_GL4RENDERER, func, buffers, ranges, false))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](TextureUnitStage stage, uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
        {
            for (uint32_t i = 0; i < buffers.size(); ++i)
            {
                const ConstantBufferRange range = (i < ranges.size()) ? ranges[i] : ConstantBufferRange{};
                stagePendingUBOSlot(stage, startSlot + i, buffers[i].get(), range);
            }

            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, stage, startSlot, buffers, ranges);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::checkTextureSlots(TextureUnitStage stage, uint32_t startSlot, size_t count, const char *func) const
    {
        if (static_cast<size_t>(startSlot) + count > mTexUnitCount[stage])
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : slots [%u, %u) exceed %u texture units of stage %u !",
                func, startSlot, static_cast<uint32_t>(startSlot + count), mTexUnitCount[stage],
                static_cast<uint32_t>(stage));
            return T3D_ERR_INVALID_PARAM;
        }
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    GLuint GL4Context::toTextureUnit(TextureUnitStage stage, uint32_t slot)
    {
        mTexUnitUsed[stage] = std::max(mTexUnitUsed[stage], slot + 1);
        return mTexUnitBase[stage] + slot;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::bindPixelBuffers(TextureUnitStage stage, uint32_t startSlot, const PixelBuffers &buffers,
        const TextureSubresources &subresources, const char *func)
    {
        TResult ret = checkTextureSlots(stage, startSlot, buffers.size(), "bindPixelBuffers");
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        if (!subresources.empty() && subresources.size() != buffers.size())
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : subresources size %zu must be 0 or equal to buffers size %zu !",
                func, subresources.size(), buffers.size());
            return T3D_ERR_INVALID_PARAM;
        }

        for (size_t i = 0; i < buffers.size(); ++i)
        {
            if (buffers[i] != nullptr && !buffers[i]->hasValidRHIResource())
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : pixel buffer at slot %zu has invalid or failed RHI resource !",
                    func, i);
                return T3D_ERR_INVALID_POINTER;
            }
        }

        auto lambda = [this](TextureUnitStage stage, uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
        {
            PixelBuffers &textures = mStageTextures[stage];
            TextureSubresources &subs = mStageTextureSubs[stage];
            if (textures.size() < startSlot + buffers.size())
            {
                textures.resize(startSlot + buffers.size());
            }
            if (subs.size() < textures.size())
            {
                subs.resize(textures.size());
            }
            for (uint32_t i = 0; i < buffers.size(); ++i)
            {
                textures[startSlot + i] = buffers[i];
                subs[startSlot + i] = subresources.empty() ? TextureSubresource() : subresources[i];
            }
            mTexturesDirty = true;
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, stage, startSlot, buffers, subresources);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::bindSamplers(TextureUnitStage stage, uint32_t startSlot, const Samplers &samplers)
    {
        TResult ret = checkTextureSlots(stage, startSlot, samplers.size(), "bindSamplers");
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        auto lambda = [this](TextureUnitStage stage, uint32_t startSlot, const Samplers &samplers)
        {
            Samplers &bound = mStageSamplers[stage];
            if (bound.size() < startSlot + samplers.size())
            {
                bound.resize(startSlot + samplers.size());
            }
            for (uint32_t i = 0; i < samplers.size(); ++i)
            {
                bound[startSlot + i] = samplers[i];
            }
            mTexturesDirty = true;
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, stage, startSlot, samplers);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::bindStructuredBuffers(TextureUnitStage stage, uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        if (!mCapabilities.supportsStructuredBuffer)
        {
            T3D_RHI_UNSUPPORTED(supportsStructuredBuffer);
        }

        if ((uint64_t)startSlot + buffers.size() > mMaxStorageBufferBindings)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "bindStructuredBuffers : slot range [%u, %llu) exceeds the %u "
                "available storage buffer bindings !", startSlot,
                (unsigned long long)((uint64_t)startSlot + buffers.size()), mMaxStorageBufferBindings);
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](TextureUnitStage stage, uint32_t startSlot, const ShaderResourceBuffers &buffers)
        {
            ShaderResourceBuffers &srvs = mStageSRVs[stage];
            if (srvs.size() < startSlot + buffers.size())
            {
                srvs.resize(startSlot + buffers.size());
            }

            for (uint32_t i = 0; i < buffers.size(); ++i)
            {
                const uint32_t slot = startSlot + i;
                RenderBuffer *rb = buffers[i].get();
                srvs[slot] = buffers[i];

                if (rb != nullptr && rb->getRHIResource() != nullptr
                    && rb->getRHIResource()->getResourceType() == RHIResource::ResourceType::kStructuredBuffer)
                {
                    GL4StructuredBuffer *glSB = static_cast<GL4StructuredBuffer*>(rb->getRHIResource().get());
                    if (glSB->Kind == StructuredBufferKind::kTyped && glSB->GLTextureBuffer != 0)
                    {
                        // samplerBuffer 占的是纹理单元，与该阶段的纹理共用分区
                        if (T3D_FAILED(checkTextureSlots(stage, slot, 1, "bindStructuredBuffers")))
                        {
                            continue;
                        }
                        setLegacyStorageBuffer(slot, nullptr);
                        glActiveTexture(GL_TEXTURE0 + toTextureUnit(stage, slot));
                        glBindTexture(GL_TEXTURE_BUFFER, glSB->GLTextureBuffer);
                        mTexturesDirty = true;
                        continue;
                    }
                }

                setLegacyStorageBuffer(slot, (rb != nullptr && rb->getRHIResource() != nullptr) ? buffers[i] : nullptr);
            }
            glActiveTexture(GL_TEXTURE0);
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::bindStructuredBuffers");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, stage, startSlot, buffers);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::compileGLSLShader(GLenum shaderType, const String &source, GLuint &outHandle, const char *stageName)
    {
        TResult ret = T3D_OK;

        do
        {
            const char *src = source.c_str();
            GLint len = static_cast<GLint>(source.size());

            outHandle = glCreateShader(shaderType);
            glShaderSource(outHandle, 1, &src, &len);
            glCompileShader(outHandle);

            GLint compiled = 0;
            glGetShaderiv(outHandle, GL_COMPILE_STATUS, &compiled);
            if (!compiled)
            {
                GLint logLen = 0;
                glGetShaderiv(outHandle, GL_INFO_LOG_LENGTH, &logLen);
                if (logLen > 0)
                {
                    TArray<char> log(logLen + 1, 0);
                    glGetShaderInfoLog(outHandle, logLen, nullptr, log.data());
                    T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s shader compile error: %s", stageName, log.data());
                }
                GL_SAFE_DELETE_SHADER(outHandle);
                ret = T3D_ERR_GL4_COMPILE_SHADER;
                break;
            }

            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::compileGLSLShader");
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::attachGraphicsShader(ShaderVariant *shader, ShaderVariantPtr &currentVariant, GLenum stageType)
    {
        ShaderVariantPtr *slot = &currentVariant;
        const uint32_t stage = getGraphicsStageIndex(stageType);

        // 只记录各阶段的 shader 句柄，program 推迟到 draw 时按组合查缓存，
        // 这样调用方可以按任意顺序设置各阶段（比如先 PS 后 VS）
        auto lambda = [this, stage](const ShaderVariantPtr &variant, ShaderVariantPtr *slot)
        {
            if (*slot != variant)
            {
                mUBOStructureDirty = true;
            }
            *slot = variant;

            const GLuint shaderHandle = getGLShaderHandle(variant.get());
            if (stage < kStageCount && mStageShaders[stage] != shaderHandle)
            {
                mStageShaders[stage] = shaderHandle;
                mProgramDirty = true;
            }
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, ShaderVariantPtr(shader), slot);
    }

    //--------------------------------------------------------------------------

    GLuint GL4Context::getGLBufferHandle(RenderBuffer *buffer) const
    {
        if (buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            return 0;
        }

        switch (buffer->getRHIResource()->getResourceType())
        {
        case RHIResource::ResourceType::kVertexBuffer:
            return static_cast<GL4VertexBuffer*>(buffer->getRHIResource().get())->GLBuffer;
        case RHIResource::ResourceType::kIndexBuffer:
            return static_cast<GL4IndexBuffer*>(buffer->getRHIResource().get())->GLBuffer;
        case RHIResource::ResourceType::kConstantBuffer:
            return static_cast<GL4ConstantBuffer*>(buffer->getRHIResource().get())->GLBuffer;
        case RHIResource::ResourceType::kStructuredBuffer:
            return static_cast<GL4StructuredBuffer*>(buffer->getRHIResource().get())->GLBuffer;
        default:
            break;
        }

        return 0;
    }

    //--------------------------------------------------------------------------

    bool GL4Context::getGLImageInfo(RenderBuffer *buffer, GLuint &outTex, GLenum &outFormat, GLboolean &outLayered) const
    {
        outTex = 0;
        outFormat = GL_RGBA8;
        outLayered = GL_FALSE;

        if (buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            return false;
        }

        switch (buffer->getRHIResource()->getResourceType())
        {
        case RHIResource::ResourceType::kPixelBuffer1D:
            {
                GL4PixelBuffer1D *pb = static_cast<GL4PixelBuffer1D*>(buffer->getRHIResource().get());
                outTex = pb->GLTexture;
                outFormat = pb->GLInternalFormat;
                outLayered = (pb->GLTarget == GL_TEXTURE_1D_ARRAY) ? GL_TRUE : GL_FALSE;
                return true;
            }
        case RHIResource::ResourceType::kPixelBuffer2D:
            {
                GL4PixelBuffer2D *pb = static_cast<GL4PixelBuffer2D*>(buffer->getRHIResource().get());
                if (pb->GLMSAACount > 1)
                {
                    outTex = 0;
                }
                else
                {
                    outTex = pb->GLTexture;
                }
                outFormat = pb->GLInternalFormat;
                // Cube / Cube 数组 / 2D 数组都要整体绑定，shader 里按 image2DArray 访问
                outLayered = (pb->GLTarget != GL_TEXTURE_2D && pb->GLTarget != GL_TEXTURE_2D_MULTISAMPLE) ? GL_TRUE : GL_FALSE;
                return true;
            }
        case RHIResource::ResourceType::kPixelBuffer3D:
            {
                GL4PixelBuffer3D *pb = static_cast<GL4PixelBuffer3D*>(buffer->getRHIResource().get());
                outTex = pb->GLTexture;
                outFormat = pb->GLInternalFormat;
                outLayered = GL_TRUE;
                return true;
            }
        case RHIResource::ResourceType::kPixelBufferCubemap:
            {
                GL4PixelBufferCubemap *pb = static_cast<GL4PixelBufferCubemap*>(buffer->getRHIResource().get());
                outTex = pb->GLTexture;
                outFormat = pb->GLInternalFormat;
                outLayered = GL_TRUE;
                return true;
            }
        case RHIResource::ResourceType::kStructuredBuffer:
            {
                GL4StructuredBuffer *sb = static_cast<GL4StructuredBuffer*>(buffer->getRHIResource().get());
                if (sb->Kind == StructuredBufferKind::kTyped && sb->GLTextureBuffer != 0)
                {
                    outTex = sb->GLTextureBuffer;
                    outFormat = sb->GLInternalFormat;
                    outLayered = GL_FALSE;
                    return true;
                }
                return false;
            }
        default:
            break;
        }

        return false;
    }

    //--------------------------------------------------------------------------

    bool GL4Context::getGLSubresourceTexture(RenderBuffer *buffer, const TextureSubresource &sub, bool forImage,
        GLuint &outTex, GLenum &outTarget, GLint &outLevel, const char *func)
    {
        outTex = 0;
        outTarget = GL_TEXTURE_2D;
        outLevel = 0;

        if (buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            return false;
        }

        GLuint tex = 0;
        GLenum target = GL_TEXTURE_2D;
        GLenum internalFmt = GL_RGBA8;
        TMap<uint64_t, GLuint> *views = nullptr;
        RHIResource *rhiResource = buffer->getRHIResource().get();

        switch (rhiResource->getResourceType())
        {
        case RHIResource::ResourceType::kPixelBuffer1D:
            {
                GL4PixelBuffer1D *pb = static_cast<GL4PixelBuffer1D *>(rhiResource);
                tex = pb->GLTexture;
                target = pb->GLTarget;
                internalFmt = pb->GLInternalFormat;
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer2D:
            {
                GL4PixelBuffer2D *pb = static_cast<GL4PixelBuffer2D *>(rhiResource);
                if (pb->GLTarget == GL_TEXTURE_2D_MULTISAMPLE)
                {
                    T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : MSAA texture has no subresource views !", func);
                    return false;
                }
                tex = pb->GLTexture;
                target = pb->GLTarget;
                internalFmt = pb->GLInternalFormat;
                views = &pb->GLViews;
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer3D:
            {
                GL4PixelBuffer3D *pb = static_cast<GL4PixelBuffer3D *>(rhiResource);
                tex = pb->GLTexture;
                target = GL_TEXTURE_3D;
                internalFmt = pb->GLInternalFormat;
            }
            break;
        case RHIResource::ResourceType::kPixelBufferCubemap:
            {
                GL4PixelBufferCubemap *pb = static_cast<GL4PixelBufferCubemap *>(rhiResource);
                tex = pb->GLTexture;
                target = pb->GLTarget;
                internalFmt = pb->GLInternalFormat;
                views = &pb->GLViews;
            }
            break;
        default:
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : subresources are only available on textures !", func);
            return false;
        }

        if (tex == 0)
        {
            return false;
        }

        // mip 数：不可变存储直接查 IMMUTABLE_LEVELS，可变存储按 mip 宽度逐级探测
        GLint immutableLevels = 0;
        glGetTextureParameteriv(tex, GL_TEXTURE_IMMUTABLE_LEVELS, &immutableLevels);
        uint32_t mipLevels = static_cast<uint32_t>(immutableLevels);
        if (mipLevels == 0)
        {
            const GLenum levelTarget = (target == GL_TEXTURE_CUBE_MAP) ? GL_TEXTURE_CUBE_MAP_POSITIVE_X : target;
            glBindTexture(target, tex);
            GLint w = 0;
            for (mipLevels = 0; mipLevels < 16; ++mipLevels)
            {
                glGetTexLevelParameteriv(levelTarget, static_cast<GLint>(mipLevels), GL_TEXTURE_WIDTH, &w);
                if (w == 0)
                {
                    break;
                }
            }
            glBindTexture(target, 0);
        }

        uint32_t layers = 1;
        GLint depth = 1;
        switch (target)
        {
        case GL_TEXTURE_1D_ARRAY:
            glGetTextureLevelParameteriv(tex, 0, GL_TEXTURE_HEIGHT, &depth);
            layers = static_cast<uint32_t>(depth);
            break;
        case GL_TEXTURE_2D_ARRAY:
        case GL_TEXTURE_CUBE_MAP_ARRAY:
            glGetTextureLevelParameteriv(tex, 0, GL_TEXTURE_DEPTH, &depth);
            layers = static_cast<uint32_t>(depth);
            break;
        case GL_TEXTURE_CUBE_MAP:
            layers = PixelBufferCubemap::FACE_COUNT;
            break;
        default:
            break;
        }

        if (forImage && sub.mipCount > 1)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : UAV can only cover one mip, got mip count %u !", func, sub.mipCount);
            return false;
        }

        TextureSubresource r;
        if (!sub.resolve(mipLevels, layers, r))
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : subresource [mip %u x %u, slice %u x %u] is out of range "
                "[%u mips, %u slices] !", func, sub.mipLevel, sub.mipCount, sub.firstSlice, sub.sliceCount, mipLevels, layers);
            return false;
        }
        if (forImage)
        {
            r.mipCount = 1;
        }

        const bool allSlices = (r.firstSlice == 0 && r.sliceCount == layers);
        if (allSlices && (forImage || (r.mipLevel == 0 && r.mipCount == mipLevels)))
        {
            // image 绑定本身就能选 mip；SRV 选中整张纹理时也不需要视图
            outTex = tex;
            outTarget = target;
            outLevel = forImage ? static_cast<GLint>(r.mipLevel) : 0;
            return true;
        }

        if (views == nullptr || target == GL_TEXTURE_3D)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : this texture type cannot create subresource views !", func);
            return false;
        }

        if (!mCapabilities.supportsTextureSubresourceViews || immutableLevels == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : subresource view needs GL 4.3 texture views on an immutable texture !", func);
            return false;
        }

        // 视图维度与 D3D11 一致：选中全部层保持原维度，部分层一律是 2D 数组
        GLenum viewTarget = target;
        if (!allSlices && target != GL_TEXTURE_2D && target != GL_TEXTURE_1D_ARRAY)
        {
            viewTarget = GL_TEXTURE_2D_ARRAY;
        }

        const uint64_t key = r.key();
        auto itr = views->find(key);
        if (itr != views->end())
        {
            outTex = itr->second;
            outTarget = viewTarget;
            outLevel = 0;
            return true;
        }

        GLuint view = 0;
        glGenTextures(1, &view);
        glTextureView(view, viewTarget, tex, internalFmt, r.mipLevel, r.mipCount, r.firstSlice, r.sliceCount);
        const GLenum err = glGetError();
        if (err != GL_NO_ERROR)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "%s : glTextureView [mip %u x %u, slice %u x %u] failed ! GL ERROR [0x%04X]",
                func, r.mipLevel, r.mipCount, r.firstSlice, r.sliceCount, err);
            glDeleteTextures(1, &view);
            return false;
        }

        (*views)[key] = view;
        outTex = view;
        outTarget = viewTarget;
        outLevel = 0;
        return true;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::validateIndirectArgs(RenderBuffer *argsBuffer, size_t argsOffset, size_t argsSize)
    {
        if (argsBuffer == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "Indirect args buffer is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        if ((argsBuffer->getGPUAccess() & kGPUIndirectArgs) == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "Indirect args buffer was not created with kGPUIndirectArgs !");
            return T3D_ERR_INVALID_PARAM;
        }

        if ((argsOffset % 4) != 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "Indirect args offset [%zu] must be a multiple of 4 !", argsOffset);
            return T3D_ERR_INVALID_PARAM;
        }

        if (argsOffset + argsSize > argsBuffer->getGPUSizeInBytes())
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "Indirect args offset [%zu] + size [%zu] exceeds buffer size [%zu] !",
                argsOffset, argsSize, argsBuffer->getGPUSizeInBytes());
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (argsBuffer->getRHIResource() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "Indirect args buffer has no RHI resource, is it loaded ?");
            return T3D_ERR_INVALID_POINTER;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::resolveBlitEndpoint(Texture *tex, bool asSource, BlitEndpoint &out)
    {
        if (tex == nullptr || tex->getPixelBuffer() == nullptr
            || tex->getPixelBuffer()->getRHIResource() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "blit : texture has no RHI resource !");
            return T3D_ERR_INVALID_POINTER;
        }

        PixelBuffer *pixelBuffer = tex->getPixelBuffer();
        if (!asSource && pixelBuffer->getUsage() == Usage::kImmutable)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "blit : destination texture [%s] is immutable !", tex->getName().c_str());
            return T3D_ERR_GL4_INVALID_USAGE;
        }

        const TEXTURE_TYPE type = tex->getTextureType();
        RHIResource *rhiRes = pixelBuffer->getRHIResource().get();

        switch (type)
        {
        case TEXTURE_TYPE::TT_1D:
            {
                PixelBuffer1D *pb1 = static_cast<PixelBuffer1D*>(pixelBuffer);
                GL4PixelBuffer1D *glPB = static_cast<GL4PixelBuffer1D*>(rhiRes);
                const auto &desc = pb1->getDescriptor();
                out.texture = glPB->GLTexture;
                out.target = glPB->GLTarget;
                out.internalFormat = glPB->GLInternalFormat;
                out.width = desc.width;
                out.height = 1;
                out.depth = 1;
                out.mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                out.arraySize = std::max<uint32_t>(1, desc.arraySize);
                out.sampleCount = 1;
                out.isWindow = false;
                out.isDepth = GL4Mapping::isDepthFormat(desc.format);
                out.hasStencil = GL4Mapping::hasStencil(desc.format);
                out.needsScratchFbo = true;
            }
            break;
        case TEXTURE_TYPE::TT_2D:
        case TEXTURE_TYPE::TT_2D_ARRAY:
        case TEXTURE_TYPE::TT_RENDER_TEXTURE:
            {
                PixelBuffer2D *pb2 = static_cast<PixelBuffer2D*>(pixelBuffer);
                GL4PixelBuffer2D *glPB = static_cast<GL4PixelBuffer2D*>(rhiRes);
                const auto &desc = pb2->getDescriptor();
                out.texture = glPB->GLTexture;
                out.target = glPB->GLTarget;
                out.internalFormat = glPB->GLInternalFormat;
                out.fbo = glPB->GLFBO;
                out.resolveFbo = glPB->GLResolveFBO;
                out.resolveTex = glPB->GLResolveTex;
                out.pixelBuffer = glPB;
                out.width = desc.width;
                out.height = desc.height;
                out.depth = 1;
                out.mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                out.arraySize = std::max<uint32_t>(1, desc.arraySize);
                out.sampleCount = glPB->GLMSAACount;
                out.isWindow = false;
                out.isDepth = GL4Mapping::isDepthFormat(desc.format);
                out.hasStencil = GL4Mapping::hasStencil(desc.format);
                out.needsScratchFbo = (glPB->GLFBO == 0);
            }
            break;
        case TEXTURE_TYPE::TT_3D:
            {
                PixelBuffer3D *pb3 = static_cast<PixelBuffer3D*>(pixelBuffer);
                GL4PixelBuffer3D *glPB = static_cast<GL4PixelBuffer3D*>(rhiRes);
                const auto &desc = pb3->getDescriptor();
                out.texture = glPB->GLTexture;
                out.target = GL_TEXTURE_3D;
                out.internalFormat = glPB->GLInternalFormat;
                out.width = desc.width;
                out.height = desc.height;
                out.depth = std::max<uint32_t>(1, desc.depth);
                out.mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                out.arraySize = 1;
                out.sampleCount = 1;
                out.isWindow = false;
                out.isDepth = GL4Mapping::isDepthFormat(desc.format);
                out.hasStencil = GL4Mapping::hasStencil(desc.format);
                out.needsScratchFbo = true;
            }
            break;
        case TEXTURE_TYPE::TT_CUBE:
        case TEXTURE_TYPE::TT_CUBE_ARRAY:
            {
                PixelBufferCubemap *pbCube = static_cast<PixelBufferCubemap*>(pixelBuffer);
                GL4PixelBufferCubemap *glPB = static_cast<GL4PixelBufferCubemap*>(rhiRes);
                const auto &desc = pbCube->getDescriptor();
                out.texture = glPB->GLTexture;
                out.target = glPB->GLTarget;
                out.internalFormat = glPB->GLInternalFormat;
                out.width = desc.width;
                out.height = desc.height;
                out.depth = 1;
                out.mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                out.arraySize = std::max<uint32_t>(PixelBufferCubemap::FACE_COUNT, desc.arraySize);
                out.sampleCount = 1;
                out.isWindow = false;
                out.isDepth = GL4Mapping::isDepthFormat(desc.format);
                out.hasStencil = GL4Mapping::hasStencil(desc.format);
                out.needsScratchFbo = true;
            }
            break;
        default:
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "blit : unsupported texture type [%d] !", (int32_t)type);
            return T3D_ERR_GL4_UNSUPPORTED_OPERATION;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::resolveBlitEndpoint(RenderTarget *rt, bool asSource, BlitEndpoint &out)
    {
        if (rt == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (rt->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            out.fbo = 0;
            out.texture = 0;
            out.target = GL_TEXTURE_2D;
            out.internalFormat = GL_RGBA8;
            out.width = rt->getRenderWindow()->getDescriptor().Width;
            out.height = rt->getRenderWindow()->getDescriptor().Height;
            out.depth = 1;
            out.mipLevels = 1;
            out.arraySize = 1;
            out.sampleCount = 1;
            out.isWindow = true;
            out.isDepth = false;
            out.hasStencil = false;
            out.needsScratchFbo = false;
            out.window = static_cast<GL4RenderWindow *>(rt->getRenderWindow()->getRHIRenderWindow());
            return T3D_OK;
        }

        // 子资源选择已在主线程 blit 入口经 checkBlitSubresources 固化，此处不再重读 rt 上可变子资源
        if (rt->getNumOfRenderTextures() > 0)
        {
            return resolveBlitEndpoint(rt->getRenderTexture().get(), asSource, out);
        }

        if (rt->getDepthStencil() != nullptr)
        {
            return resolveBlitEndpoint(rt->getDepthStencil().get(), asSource, out);
        }

        T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "blit : render target has no color or depth attachment !");
        return T3D_ERR_INVALID_PARAM;
    }

    //--------------------------------------------------------------------------

    void GL4Context::unbindTextureUnits()
    {
        for (uint32_t stage = 0; stage < kTexStageCount; ++stage)
        {
            const GLuint base = mTexUnitBase[stage];
            for (uint32_t slot = 0; slot < mTexUnitUsed[stage]; ++slot)
            {
                const GLuint unit = base + slot;
                glActiveTexture(GL_TEXTURE0 + unit);
                glBindTexture(GL_TEXTURE_1D, 0);
                glBindTexture(GL_TEXTURE_1D_ARRAY, 0);
                glBindTexture(GL_TEXTURE_2D, 0);
                glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
                glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, 0);
                glBindTexture(GL_TEXTURE_2D_MULTISAMPLE_ARRAY, 0);
                glBindTexture(GL_TEXTURE_3D, 0);
                glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
                glBindTexture(GL_TEXTURE_CUBE_MAP_ARRAY, 0);
                glBindTexture(GL_TEXTURE_BUFFER, 0);
                glBindSampler(unit, 0);
            }
            mTexUnitUsed[stage] = 0;
        }
        glActiveTexture(GL_TEXTURE0);
        mTexturesDirty = true;
    }

    //--------------------------------------------------------------------------

    void GL4Context::attachScratchFBO(GLuint fbo, const BlitEndpoint &ep, GLint layer, GLint mipLevel)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, 0, 0);

        const GLenum attachment = ep.isDepth
            ? (ep.hasStencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT)
            : GL_COLOR_ATTACHMENT0;

        switch (ep.target)
        {
        case GL_TEXTURE_1D:
            glFramebufferTexture1D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_1D, ep.texture, mipLevel);
            break;
        case GL_TEXTURE_2D:
        case GL_TEXTURE_2D_MULTISAMPLE:
            glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, ep.target, ep.texture, mipLevel);
            break;
        case GL_TEXTURE_CUBE_MAP:
            glFramebufferTexture2D(GL_FRAMEBUFFER, attachment,
                GL_TEXTURE_CUBE_MAP_POSITIVE_X + layer, ep.texture, mipLevel);
            break;
        case GL_TEXTURE_1D_ARRAY:
        case GL_TEXTURE_2D_ARRAY:
        case GL_TEXTURE_2D_MULTISAMPLE_ARRAY:
        case GL_TEXTURE_3D:
        case GL_TEXTURE_CUBE_MAP_ARRAY:
            glFramebufferTextureLayer(GL_FRAMEBUFFER, attachment, ep.texture, mipLevel, layer);
            break;
        default:
            break;
        }

        if (ep.isDepth)
        {
            glDrawBuffer(GL_NONE);
            glReadBuffer(GL_NONE);
        }
        else
        {
            glDrawBuffer(GL_COLOR_ATTACHMENT0);
            glReadBuffer(GL_COLOR_ATTACHMENT0);
        }
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::doBlit(const BlitEndpoint &srcIn, const BlitEndpoint &dstIn,
        const Vector3 &srcOffset, const Vector3 &size, const Vector3 &dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        TResult ret = T3D_OK;

        BlitEndpoint src = srcIn;
        BlitEndpoint dst = dstIn;
        redirectToWindowProxy(src);
        redirectToWindowProxy(dst);

        // 临时挂起条件渲染谓词，确保 blit 永远按无条件语义执行，退出时原样恢复（不动 mCurrentPredicate）
        struct ScopedGL4BlitPredicationGuard
        {
            GLuint queryId {0};
            explicit ScopedGL4BlitPredicationGuard(const GL4QueryPtr &pred)
            {
                if (pred != nullptr && pred->GLQueries[0] != 0)
                {
                    queryId = pred->GLQueries[0];
                    glEndConditionalRender();
                }
            }
            ~ScopedGL4BlitPredicationGuard()
            {
                if (queryId != 0)
                {
                    glBeginConditionalRender(queryId, GL_QUERY_WAIT);
                }
            }
        } predGuard(mCurrentPredicate);

        // 池化临时 RT 上一帧可能还绑在某个 texture unit 上，这里先摘干净，
        // 避免同一张纹理既挂在 unit 上又当 FBO 附件写。
        unbindTextureUnits();

        if (src.isDepth != dst.isDepth)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "blit : cannot blit between color and depth/stencil endpoints !");
            return T3D_ERR_GL4_INCOMPATIBLE_COPY;
        }

        TextureSubresource resolvedSrc {}, resolvedDst {};
        if (!srcSubresource.resolve(src.mipLevels, src.arraySize, resolvedSrc))
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "blit : source subresource [mip=%u x %u, slice=%u x %u] out of range [mips=%u, slices=%u] !",
                srcSubresource.mipLevel, srcSubresource.mipCount, srcSubresource.firstSlice, srcSubresource.sliceCount,
                src.mipLevels, src.arraySize);
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (!dstSubresource.resolve(dst.mipLevels, dst.arraySize, resolvedDst))
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "blit : destination subresource [mip=%u x %u, slice=%u x %u] out of range [mips=%u, slices=%u] !",
                dstSubresource.mipLevel, dstSubresource.mipCount, dstSubresource.firstSlice, dstSubresource.sliceCount,
                dst.mipLevels, dst.arraySize);
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (resolvedSrc.sliceCount != resolvedDst.sliceCount)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "blit : slice count mismatch (src slices=%u, dst slices=%u) !",
                resolvedSrc.sliceCount, resolvedDst.sliceCount);
            return T3D_ERR_GL4_INCOMPATIBLE_COPY;
        }

        if (resolvedSrc.mipCount != resolvedDst.mipCount)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "blit : mip count mismatch (src mips=%u, dst mips=%u) !",
                resolvedSrc.mipCount, resolvedDst.mipCount);
            return T3D_ERR_GL4_INCOMPATIBLE_COPY;
        }

        const bool is3DSrc = (src.target == GL_TEXTURE_3D);
        const bool is3DDst = (dst.target == GL_TEXTURE_3D);

        const uint32_t srcMipW = TextureSubresource::getMipSize(src.width, resolvedSrc.mipLevel);
        const uint32_t srcMipH = TextureSubresource::getMipSize(src.height, resolvedSrc.mipLevel);
        const uint32_t srcMipD = is3DSrc ? TextureSubresource::getMipSize(src.depth, resolvedSrc.mipLevel) : 1u;
        const uint32_t dstMipW = TextureSubresource::getMipSize(dst.width, resolvedDst.mipLevel);
        const uint32_t dstMipH = TextureSubresource::getMipSize(dst.height, resolvedDst.mipLevel);
        const uint32_t dstMipD = is3DDst ? TextureSubresource::getMipSize(dst.depth, resolvedDst.mipLevel) : 1u;

        const bool isFullCopy = (size == Vector3::ZERO);
        const uint32_t srcOffX = static_cast<uint32_t>(srcOffset.x());
        const uint32_t srcOffY = static_cast<uint32_t>(srcOffset.y());
        const uint32_t srcOffZ = is3DSrc ? static_cast<uint32_t>(srcOffset.z()) : resolvedSrc.firstSlice;
        const uint32_t dstOffX = static_cast<uint32_t>(dstOffset.x());
        const uint32_t dstOffY = static_cast<uint32_t>(dstOffset.y());
        const uint32_t dstOffZ = is3DDst ? static_cast<uint32_t>(dstOffset.z()) : resolvedDst.firstSlice;

        const uint32_t copySrcW = isFullCopy
            ? (srcMipW - std::min(srcOffX, srcMipW))
            : static_cast<uint32_t>(size.x());
        const uint32_t copySrcH = isFullCopy
            ? (srcMipH - std::min(srcOffY, srcMipH))
            : ((srcMipH == 1 && size.y() == 0) ? 1u : static_cast<uint32_t>(size.y()));
        const uint32_t copySrcD = is3DSrc
            ? (isFullCopy ? (srcMipD - std::min(srcOffZ, srcMipD)) : std::max<uint32_t>(1, static_cast<uint32_t>(size.z())))
            : resolvedSrc.sliceCount;

        const uint32_t copyDstW = isFullCopy
            ? (dstMipW - std::min(dstOffX, dstMipW))
            : copySrcW;
        const uint32_t copyDstH = isFullCopy
            ? (dstMipH - std::min(dstOffY, dstMipH))
            : copySrcH;

        if (copySrcW == 0 || copySrcH == 0 || copySrcD == 0 || copyDstW == 0 || copyDstH == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "blit : copy size is zero !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (!src.isWindow && !dst.isWindow && src.texture == dst.texture
            && resolvedSrc.mipLevel == resolvedDst.mipLevel
            && (srcOffZ < dstOffZ + copySrcD) && (dstOffZ < srcOffZ + copySrcD)
            && srcOffX == dstOffX && srcOffY == dstOffY)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "blit : source and destination are the same subresource !");
            return T3D_ERR_GL4_INCOMPATIBLE_COPY;
        }

        const uint32_t srcSlices = is3DSrc ? srcMipD : src.arraySize;
        const uint32_t dstSlices = is3DDst ? dstMipD : dst.arraySize;
        if (srcOffZ + copySrcD > srcSlices || dstOffZ + copySrcD > dstSlices)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "blit : slice/depth out of range !");
            return T3D_ERR_OUT_OF_BOUND;
        }

        // 同格式、非 MSAA、非窗口、无需缩放时，优先走 glCopyImageSubData（支持 1D/2D/3D/Cube/Array、任意 mip 及深度）
        if (!src.isWindow && !dst.isWindow
            && src.texture != 0 && dst.texture != 0
            && src.sampleCount == 1 && dst.sampleCount == 1
            && src.internalFormat == dst.internalFormat
            && copySrcW == copyDstW && copySrcH == copyDstH)
        {
            const GLint glSrcY = (src.target == GL_TEXTURE_1D_ARRAY) ? static_cast<GLint>(srcOffZ) : static_cast<GLint>(srcOffY);
            const GLint glSrcZ = (src.target == GL_TEXTURE_1D_ARRAY) ? 0 : static_cast<GLint>(srcOffZ);
            const GLint glDstY = (dst.target == GL_TEXTURE_1D_ARRAY) ? static_cast<GLint>(dstOffZ) : static_cast<GLint>(dstOffY);
            const GLint glDstZ = (dst.target == GL_TEXTURE_1D_ARRAY) ? 0 : static_cast<GLint>(dstOffZ);
            const GLsizei glSrcH = (src.target == GL_TEXTURE_1D_ARRAY) ? static_cast<GLsizei>(copySrcD) : static_cast<GLsizei>(copySrcH);
            const GLsizei glSrcD = (src.target == GL_TEXTURE_1D_ARRAY) ? 1 : static_cast<GLsizei>(copySrcD);

            for (uint32_t m = 0; m < resolvedSrc.mipCount; ++m)
            {
                const uint32_t srcMip = resolvedSrc.mipLevel + m;
                const uint32_t dstMip = resolvedDst.mipLevel + m;
                const GLsizei mipW = (resolvedSrc.mipCount == 1)
                    ? static_cast<GLsizei>(copySrcW)
                    : static_cast<GLsizei>(TextureSubresource::getMipSize(src.width, srcMip));
                const GLsizei mipH = (resolvedSrc.mipCount == 1)
                    ? glSrcH
                    : ((src.target == GL_TEXTURE_1D_ARRAY)
                        ? static_cast<GLsizei>(copySrcD)
                        : static_cast<GLsizei>(TextureSubresource::getMipSize(src.height, srcMip)));
                const GLint mipSrcX = (resolvedSrc.mipCount == 1) ? static_cast<GLint>(srcOffX) : 0;
                const GLint mipDstX = (resolvedDst.mipCount == 1) ? static_cast<GLint>(dstOffX) : 0;
                const GLint mipSrcY = (resolvedSrc.mipCount == 1) ? glSrcY : ((src.target == GL_TEXTURE_1D_ARRAY) ? glSrcY : 0);
                const GLint mipDstY = (resolvedDst.mipCount == 1) ? glDstY : ((dst.target == GL_TEXTURE_1D_ARRAY) ? glDstY : 0);
                glCopyImageSubData(
                    src.texture, src.target, static_cast<GLint>(srcMip), mipSrcX, mipSrcY, glSrcZ,
                    dst.texture, dst.target, static_cast<GLint>(dstMip), mipDstX, mipDstY, glDstZ,
                    mipW, mipH, glSrcD);
            }
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::doBlit(glCopyImageSubData)");
            markResolveDirty(dst.pixelBuffer);
            return T3D_OK;
        }

        if (isCompressedInternalFormat(src.internalFormat) || isCompressedInternalFormat(dst.internalFormat))
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "blit : compressed texture can not be attached to a framebuffer, "
                "only same-format copy without scaling is supported !");
            return T3D_ERR_INVALID_PARAM;
        }

        GLint prevFBO = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFBO);

        // glBlitFramebuffer 受 GL_SCISSOR_TEST 影响，临时关闭并在退出前还原
        const GLboolean prevScissorEnabled = glIsEnabled(GL_SCISSOR_TEST);
        if (prevScissorEnabled)
        {
            glDisable(GL_SCISSOR_TEST);
        }

        do
        {
            // 对任何 Cube / Array / 3D 或非 0 mip 端点，必须用 scratch FBO 逐面逐 mip 挂载
            // （Cube RenderTexture 自带的 GLFBO 是分层 FBO，不能直接按单面 glBlitFramebuffer）
            const bool srcIsLayeredOrSub = (src.target == GL_TEXTURE_CUBE_MAP
                || src.target == GL_TEXTURE_CUBE_MAP_ARRAY
                || src.target == GL_TEXTURE_2D_ARRAY
                || src.target == GL_TEXTURE_1D_ARRAY
                || src.target == GL_TEXTURE_3D
                || resolvedSrc.mipLevel > 0
                || srcOffZ > 0
                || copySrcD > 1);
            const bool dstIsLayeredOrSub = (dst.target == GL_TEXTURE_CUBE_MAP
                || dst.target == GL_TEXTURE_CUBE_MAP_ARRAY
                || dst.target == GL_TEXTURE_2D_ARRAY
                || dst.target == GL_TEXTURE_1D_ARRAY
                || dst.target == GL_TEXTURE_3D
                || resolvedDst.mipLevel > 0
                || dstOffZ > 0
                || copySrcD > 1);

            const bool useSrcScratch = !src.isWindow && (src.needsScratchFbo || srcIsLayeredOrSub);
            // 若目标复用了当前绑定的离屏 FBO（如 MRT 的 attachment 0），改走 scratch draw FBO，
            // 避免 bindDraw 中的 glDrawBuffer(GL_COLOR_ATTACHMENT0) 破坏原 MRT FBO 的 glDrawBuffers 状态。
            const bool dstMatchesBoundFBO = (!dst.isWindow && dst.texture != 0
                && dst.fbo != 0 && dst.fbo == static_cast<GLuint>(prevFBO));
            const bool useDstScratch = !dst.isWindow && (dst.needsScratchFbo || dstIsLayeredOrSub || dstMatchesBoundFBO);

            GLuint readFBO = src.fbo;
            GLuint drawFBO = dst.fbo;

            if (useSrcScratch)
            {
                if (mScratchReadFBO == 0)
                {
                    glGenFramebuffers(1, &mScratchReadFBO);
                }
                readFBO = mScratchReadFBO;
            }

            if (useDstScratch)
            {
                if (mScratchDrawFBO == 0)
                {
                    glGenFramebuffers(1, &mScratchDrawFBO);
                }
                drawFBO = mScratchDrawFBO;
            }

            GLint srcX0 = static_cast<GLint>(srcOffX);
            GLint srcY0 = static_cast<GLint>(srcOffY);
            GLint srcX1 = srcX0 + static_cast<GLint>(copySrcW);
            GLint srcY1 = srcY0 + static_cast<GLint>(copySrcH);

            GLint dstX0 = static_cast<GLint>(dstOffX);
            GLint dstY0 = static_cast<GLint>(dstOffY);
            GLint dstX1 = dstX0 + static_cast<GLint>(copyDstW);
            GLint dstY1 = dstY0 + static_cast<GLint>(copyDstH);

            // 引擎纹理/FBO 统一采用上原点布局（row 0 为画面顶部，与 D3D11 一致），
            // 而默认窗口 backbuffer（FBO 0）为 OpenGL 原生下原点布局（row H-1 为顶部）。
            // 跨 Window <-> Texture/FBO 传输时必须做 Y 翻转；不能依赖易变的
            // mProjectionFlipped（reset() 或后处理 drawFullscreen() 会清零它，且存在
            // 多线程 RHI 队列竞态）。
            if (!src.isWindow && dst.isWindow)
            {
                GLint tmp = srcY0;
                srcY0 = srcY1;
                srcY1 = tmp;

                dstY0 = static_cast<GLint>(dstMipH) - static_cast<GLint>(dstOffY + copyDstH);
                dstY1 = static_cast<GLint>(dstMipH) - static_cast<GLint>(dstOffY);
            }
            else if (src.isWindow && !dst.isWindow)
            {
                srcY0 = static_cast<GLint>(srcMipH) - static_cast<GLint>(srcOffY);
                srcY1 = static_cast<GLint>(srcMipH) - static_cast<GLint>(srcOffY + copySrcH);
            }

            GLbitfield mask = GL_COLOR_BUFFER_BIT;
            if (src.isDepth)
            {
                mask = GL_DEPTH_BUFFER_BIT;
                if (src.hasStencil && dst.hasStencil)
                {
                    mask |= GL_STENCIL_BUFFER_BIT;
                }
            }

            const bool isScaled = (copySrcW != copyDstW || copySrcH != copyDstH);

            // MSAA 源一般直接 resolve 到目标；但 GL 要求此时源/目标矩形完全一致、格式相同，
            // 缩放或与窗口之间的 Y 翻转都会 GL_INVALID_OPERATION。这种情况先按需 resolve
            // 到 GLResolveFBO（已同步时零重复 blit），再把它当单采样源走普通 blit。
            uint32_t srcSampleCount = src.sampleCount;
            if (src.sampleCount > 1 && !src.isDepth && src.fbo != 0 && src.resolveFbo != 0
                && (isScaled || dst.isWindow || src.internalFormat != dst.internalFormat))
            {
                if (src.pixelBuffer != nullptr)
                {
                    ensureResolveUpToDate(src.pixelBuffer);
                }
                else
                {
                    glBindFramebuffer(GL_READ_FRAMEBUFFER, src.fbo);
                    glReadBuffer(GL_COLOR_ATTACHMENT0);
                    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, src.resolveFbo);
                    glDrawBuffer(GL_COLOR_ATTACHMENT0);
                    syncFramebufferSRGB();
                    glBlitFramebuffer(0, 0, static_cast<GLint>(src.width), static_cast<GLint>(src.height),
                        0, 0, static_cast<GLint>(src.width), static_cast<GLint>(src.height),
                        GL_COLOR_BUFFER_BIT, GL_NEAREST);
                }
                readFBO = src.resolveFbo;
                srcSampleCount = 1;
            }

            const GLenum filter = (!src.isDepth && srcSampleCount == 1 && dst.sampleCount == 1 && isScaled
                && !isIntegerInternalFormat(src.internalFormat))
                ? GL_LINEAR
                : GL_NEAREST;

            auto bindRead = [](GLuint fbo, bool isWindow, bool isDepth)
            {
                glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
                if (isDepth)
                {
                    return;
                }
                glReadBuffer(isWindow || fbo == 0 ? GL_BACK : GL_COLOR_ATTACHMENT0);
            };
            auto bindDraw = [](GLuint fbo, bool isWindow, bool isDepth)
            {
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
                syncFramebufferSRGB();
                if (isDepth)
                {
                    return;
                }
                glDrawBuffer(isWindow || fbo == 0 ? GL_BACK : GL_COLOR_ATTACHMENT0);
            };

            for (uint32_t z = 0; z < copySrcD; ++z)
            {
                if (useSrcScratch)
                {
                    attachScratchFBO(mScratchReadFBO, src, static_cast<GLint>(srcOffZ + z), static_cast<GLint>(resolvedSrc.mipLevel));
                    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
                    if (status != GL_FRAMEBUFFER_COMPLETE)
                    {
                        T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "blit : scratch read FBO incomplete (status=0x%04X, layer=%u, mip=%u) !",
                            status, srcOffZ + z, resolvedSrc.mipLevel);
                        ret = T3D_ERR_GL4_INCOMPATIBLE_COPY;
                        break;
                    }
                }

                if (useDstScratch)
                {
                    attachScratchFBO(mScratchDrawFBO, dst, static_cast<GLint>(dstOffZ + z), static_cast<GLint>(resolvedDst.mipLevel));
                    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
                    if (status != GL_FRAMEBUFFER_COMPLETE)
                    {
                        T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "blit : scratch draw FBO incomplete (status=0x%04X, layer=%u, mip=%u) !",
                            status, dstOffZ + z, resolvedDst.mipLevel);
                        ret = T3D_ERR_GL4_INCOMPATIBLE_COPY;
                        break;
                    }
                }

                bindRead(readFBO, src.isWindow, src.isDepth);
                bindDraw(drawFBO, dst.isWindow, dst.isDepth);
                glBlitFramebuffer(srcX0, srcY0, srcX1, srcY1,
                    dstX0, dstY0, dstX1, dstY1,
                    mask, filter);
            }

            if (T3D_SUCCEEDED(ret))
            {
                markResolveDirty(dst.pixelBuffer);
            }

            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::doBlit");
        } while (false);

        if (prevScissorEnabled)
        {
            glEnable(GL_SCISSOR_TEST);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, prevFBO);
        syncFramebufferSRGB();
        return ret;
    }

    //--------------------------------------------------------------------------

    ReadbackHandle GL4Context::allocReadbackRequest(RenderBuffer *src, bool isTexture, ReadbackRequest *&outRequest)
    {
        outRequest = nullptr;

        if (!mInRender)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "readback : map() must be called between beginRender() and endRender() !");
            return ReadbackHandle::invalid();
        }

        if (src == nullptr || !src->hasValidRHIResource())
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "readback : source buffer is null or has no valid RHI resource !");
            return ReadbackHandle::invalid();
        }

        if ((src->getCPUAccessMode() & kCPURead) != kCPURead)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "readback : source was not created with kCPURead, "
                "readback is rejected. Declare kCPURead at creation time !");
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
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "map : resource type [%d] is not a texture, use the buffer overload !", (int32_t)type);
            return ReadbackHandle::invalid();
        }

        if (!isTexture && !isLinearResource)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "map : resource type [%d] is not a linear buffer, use the texture overload !", (int32_t)type);
            return ReadbackHandle::invalid();
        }

        if (mNextReadbackIndex >= 0xFFFFFFFFu)
        {
            mNextReadbackIndex = 0;
        }

        ReadbackHandle handle;
        handle.index = mNextReadbackIndex++;
        handle.generation = mReadbackGeneration++;

        ReadbackRequest &request = mPendingReadbacks[handle.index];
        request = ReadbackRequest{};
        request.Handle = handle;
        request.Src = RenderBufferPtr(src);
        request.IsTexture = isTexture;

        outRequest = &request;
        return handle;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::finishReadback(ReadbackHandle handle, Buffer &dst)
    {
        dst.release();
        dst.DataSize = 0;

        auto itr = mPendingReadbacks.find(handle.index);
        if (!handle.isValid() || itr == mPendingReadbacks.end()
            || itr->second.Handle.generation != handle.generation)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "unmap : invalid or already consumed readback handle !");
            return T3D_ERR_INVALID_PARAM;
        }

        T3D_AGENT.syncRHIThread();

        ReadbackRequest &request = itr->second;
        TResult ret = request.CopyResult;

        if (T3D_OK == ret && !request.CopyRecorded)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "unmap : copy command has not been executed. "
                "map must be called inside onRender, unmap inside onPostRender !");
            ret = T3D_ERR_FAIL;
        }

        if (T3D_OK == ret)
        {
            auto lambda = [this](ReadbackRequest *request, Buffer *dst) -> TResult
            {
                // 池里的缓冲可能比本次读回大，只映射用到的部分
                void *mapped = glMapNamedBufferRange(request->Staging, 0, (GLsizeiptr)request->TotalBytes, GL_MAP_READ_BIT);
                if (mapped == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "unmap : failed to map staging buffer !");
                    request->CopyResult = T3D_ERR_GL4_MAP_BUFFER;
                    return request->CopyResult;
                }

                memcpy(dst->Data, mapped, request->TotalBytes);
                glUnmapNamedBuffer(request->Staging);
                request->CopyResult = T3D_OK;
                return T3D_OK;
            };

            dst.release();
            dst.DataSize = request.TotalBytes;
            dst.Data = T3D_POD_NEW_ARRAY(uint8_t, request.TotalBytes);

            ENQUEUE_UNIQUE_COMMAND(lambda, &request, &dst);
            T3D_AGENT.syncRHIThread();
            ret = request.CopyResult;
        }

        // 上面的 syncRHIThread 之后 RHI 线程空闲，主线程可以直接改池子
        releaseStaging(request.Staging);
        request.Staging = 0;
        mPendingReadbacks.erase(itr);

        if (T3D_FAILED(ret))
        {
            dst.release();
            dst.DataSize = 0;
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    GLuint GL4Context::acquireStagingBuffer(size_t bytes)
    {
        const bool pooled = (bytes <= kStagingMaxPooledBytes);

        if (pooled)
        {
            const size_t maxCapacity = std::max(bytes * kStagingMaxReuseRatio, kStagingMinCapacity);
            StagingEntry *best = nullptr;
            for (auto &entry : mStagingPool)
            {
                if (!entry.InUse && entry.Pooled && entry.Capacity >= bytes && entry.Capacity <= maxCapacity
                    && (best == nullptr || entry.Capacity < best->Capacity))
                {
                    best = &entry;
                }
            }

            if (best != nullptr)
            {
                best->InUse = true;
                return best->Buffer;
            }
        }

        size_t capacity = bytes;
        if (pooled)
        {
            capacity = kStagingMinCapacity;
            while (capacity < bytes)
            {
                capacity <<= 1;
            }
        }

        // 必须是 glCreateBuffers 而不是 glGenBuffers：后者只预留名字，缓冲对象
        // 要等第一次 glBindBuffer 才真正存在，而 DSA 的 glNamedBufferData 要求
        // 对象已存在，拿 glGenBuffers 的名字去调会得到 GL_INVALID_OPERATION，
        // 于是 staging 建不出来，整条回读链路静默失败。
        GLuint buffer = 0;
        glCreateBuffers(1, &buffer);
        if (buffer == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "acquireStagingBuffer : failed to create staging buffer [%zu bytes] !", capacity);
            return 0;
        }

        glNamedBufferData(buffer, (GLsizeiptr)capacity, nullptr, GL_STREAM_READ);

        StagingEntry entry;
        entry.Buffer = buffer;
        entry.Capacity = capacity;
        entry.InUse = true;
        entry.Pooled = pooled;
        mStagingPool.push_back(entry);

        T3D_LOG_DEBUG(LOG_TAG_GL4RENDERER, "staging pool : created %s buffer [%zu bytes] for [%zu bytes], %zu entries",
            pooled ? "pooled" : "one-shot", capacity, bytes, mStagingPool.size());
        return buffer;
    }

    //--------------------------------------------------------------------------

    void GL4Context::releaseStaging(GLuint buffer)
    {
        if (buffer == 0)
        {
            return;
        }

        for (auto itr = mStagingPool.begin(); itr != mStagingPool.end(); ++itr)
        {
            if (itr->Buffer != buffer)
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
                // 主线程调用时没有 current context，交给 releaseGLObjects 投递到 RHI 线程删除
                mStagingPool.erase(itr);
                releaseGLObjects({{GLObjectType::kBuffer, buffer}});
                T3D_LOG_DEBUG(LOG_TAG_GL4RENDERER, "staging pool : released one-shot buffer, %zu entries", mStagingPool.size());
            }
            return;
        }
    }

    //--------------------------------------------------------------------------

    void GL4Context::trimStagingPool()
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
                    T3D_LOG_DEBUG(LOG_TAG_GL4RENDERER, "staging pool : evicted idle buffer [%zu bytes] after timeout, %zu entries",
                        itr->Capacity, mStagingPool.size() - 1);
                    GL_SAFE_DELETE_BUFFER(itr->Buffer);
                    itr = mStagingPool.erase(itr);
                    continue;
                }
                idleBytes += itr->Capacity;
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

            idleBytes -= oldest->Capacity;
            T3D_LOG_DEBUG(LOG_TAG_GL4RENDERER, "staging pool : evicted idle buffer [%zu bytes] over idle budget, %zu entries",
                oldest->Capacity, mStagingPool.size() - 1);
            GL_SAFE_DELETE_BUFFER(oldest->Buffer);
            mStagingPool.erase(oldest);
        }
    }

    //--------------------------------------------------------------------------

    void GL4Context::destroyStagingPool()
    {
        for (auto &entry : mStagingPool)
        {
            GL_SAFE_DELETE_BUFFER(entry.Buffer);
        }

        mStagingPool.clear();
    }

    //--------------------------------------------------------------------------

    namespace
    {
        /// KHR_debug 要求 label / message 短于 GL_MAX_LABEL_LENGTH（至少 256）
        const size_t kMaxGLLabelLength = 255;

        void setGLObjectLabel(GLenum identifier, GLuint name, const String &label)
        {
            if (name == 0)
            {
                return;
            }
            const GLsizei length = static_cast<GLsizei>(std::min(label.size(), kMaxGLLabelLength));
            glObjectLabel(identifier, name, length, label.c_str());
        }

        /// ARB_pipeline_statistics_query 的查询目标，顺序与 PipelineStatistics 字段一致
        const GLenum kPipelineStatisticsTargets[GL4Query::kMaxGLQueries] =
        {
            GL_VERTICES_SUBMITTED_ARB,
            GL_PRIMITIVES_SUBMITTED_ARB,
            GL_VERTEX_SHADER_INVOCATIONS_ARB,
            GL_TESS_CONTROL_SHADER_PATCHES_ARB,
            GL_TESS_EVALUATION_SHADER_INVOCATIONS_ARB,
            GL_GEOMETRY_SHADER_INVOCATIONS,
            GL_GEOMETRY_SHADER_PRIMITIVES_EMITTED_ARB,
            GL_CLIPPING_INPUT_PRIMITIVES_ARB,
            GL_CLIPPING_OUTPUT_PRIMITIVES_ARB,
            GL_FRAGMENT_SHADER_INVOCATIONS_ARB,
            GL_COMPUTE_SHADER_INVOCATIONS_ARB,
        };
    }

    //--------------------------------------------------------------------------

    void GL4Context::fillQueryCapabilities()
    {
        // 遮挡、ANY_SAMPLES_PASSED、时间戳、条件渲染都是 GL 3.3 核心功能
        mCapabilities.supportsOcclusionQuery = true;
        mCapabilities.supportsBinaryOcclusionQuery = true;
        mCapabilities.supportsTimestampQuery = true;
        mCapabilities.supportsPredication = true;
        mCapabilities.supportsPipelineStatisticsQuery = (GLAD_GL_ARB_pipeline_statistics_query != 0);

        mHasDebugAnnotation = (GLAD_GL_KHR_debug != 0)
            && glPushDebugGroup != nullptr && glPopDebugGroup != nullptr
            && glDebugMessageInsert != nullptr && glObjectLabel != nullptr;
        mCapabilities.supportsDebugAnnotations = mHasDebugAnnotation;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::beginDebugGroup(const String &name)
    {
        if (!mHasDebugAnnotation)
        {
            return T3D_OK;
        }

        auto lambda = [](const String &name)
        {
            const GLsizei length = static_cast<GLsizei>(std::min(name.size(), kMaxGLLabelLength));
            glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, length, name.c_str());
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, name);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::endDebugGroup()
    {
        if (!mHasDebugAnnotation)
        {
            return T3D_OK;
        }

        auto lambda = []()
        {
            glPopDebugGroup();
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setDebugMarker(const String &name)
    {
        if (!mHasDebugAnnotation)
        {
            return T3D_OK;
        }

        auto lambda = [](const String &name)
        {
            const GLsizei length = static_cast<GLsizei>(std::min(name.size(), kMaxGLLabelLength));
            glDebugMessageInsert(GL_DEBUG_SOURCE_APPLICATION, GL_DEBUG_TYPE_MARKER, 0,
                GL_DEBUG_SEVERITY_NOTIFICATION, length, name.c_str());
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, name);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setDebugName(RenderResource *resource)
    {
        if (resource == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        RHIResourcePtr rhiResource = resource->getRHIResource();
        if (!mHasDebugAnnotation || rhiResource == nullptr || resource->getDebugName().empty())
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

    void GL4Context::applyDebugName(RHIResource *resource, const String &name)
    {
        if (!mHasDebugAnnotation || resource == nullptr)
        {
            return;
        }

        switch (resource->getResourceType())
        {
        case RHIResource::ResourceType::kVertexBuffer:
            setGLObjectLabel(GL_BUFFER, static_cast<GL4VertexBuffer *>(resource)->GLBuffer, name);
            break;
        case RHIResource::ResourceType::kIndexBuffer:
            setGLObjectLabel(GL_BUFFER, static_cast<GL4IndexBuffer *>(resource)->GLBuffer, name);
            break;
        case RHIResource::ResourceType::kConstantBuffer:
            setGLObjectLabel(GL_BUFFER, static_cast<GL4ConstantBuffer *>(resource)->GLBuffer, name);
            break;
        case RHIResource::ResourceType::kStructuredBuffer:
            {
                GL4StructuredBuffer *buffer = static_cast<GL4StructuredBuffer *>(resource);
                setGLObjectLabel(GL_BUFFER, buffer->GLBuffer, name);
                setGLObjectLabel(GL_BUFFER, buffer->GLCounterBuffer, name + " Counter");
                setGLObjectLabel(GL_TEXTURE, buffer->GLTextureBuffer, name + " TBO");
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer1D:
            setGLObjectLabel(GL_TEXTURE, static_cast<GL4PixelBuffer1D *>(resource)->GLTexture, name);
            break;
        case RHIResource::ResourceType::kPixelBuffer2D:
            {
                GL4PixelBuffer2D *buffer = static_cast<GL4PixelBuffer2D *>(resource);
                setGLObjectLabel(GL_TEXTURE, buffer->GLTexture, name);
                setGLObjectLabel(GL_FRAMEBUFFER, buffer->GLFBO, name + " FBO");
                setGLObjectLabel(GL_TEXTURE, buffer->GLResolveTex, name + " Resolve");
                setGLObjectLabel(GL_FRAMEBUFFER, buffer->GLResolveFBO, name + " Resolve FBO");
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer3D:
            setGLObjectLabel(GL_TEXTURE, static_cast<GL4PixelBuffer3D *>(resource)->GLTexture, name);
            break;
        case RHIResource::ResourceType::kPixelBufferCubemap:
            setGLObjectLabel(GL_TEXTURE, static_cast<GL4PixelBufferCubemap *>(resource)->GLTexture, name);
            break;
        default:
            // glGenQueries 出来的名字在第一次 begin 之前还不是对象，glObjectLabel 会报 INVALID_VALUE，查询不命名
            break;
        }
    }

    //--------------------------------------------------------------------------

    RHIQueryPtr GL4Context::createQuery(QueryType type)
    {
        if (!mCapabilities.checkQueryType(LOG_TAG_GL4RENDERER, type))
        {
            return nullptr;
        }

        GL4QueryPtr query = GL4Query::create(type);
        switch (type)
        {
        case QueryType::kOcclusion:
            query->GLTargets[0] = GL_SAMPLES_PASSED;
            query->GLQueryCount = 1;
            break;
        case QueryType::kBinaryOcclusion:
            query->GLTargets[0] = GL_ANY_SAMPLES_PASSED;
            query->GLQueryCount = 1;
            break;
        case QueryType::kTimestamp:
            query->GLTargets[0] = GL_TIMESTAMP;
            query->GLQueryCount = 1;
            break;
        case QueryType::kPipelineStatistics:
            for (uint32_t i = 0; i < GL4Query::kMaxGLQueries; ++i)
            {
                query->GLTargets[i] = kPipelineStatisticsTargets[i];
            }
            query->GLQueryCount = GL4Query::kMaxGLQueries;
            break;
        default:
            return nullptr;
        }

        auto lambda = [](const GL4QueryPtr &query)
        {
            glGenQueries((GLsizei)query->GLQueryCount, query->GLQueries);
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::createQuery");
            return T3D_OK;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, query);
        if (T3D_FAILED(ret))
        {
            return nullptr;
        }
        return query;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::beginQuery(RHIQuery *query)
    {
        if (query == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "beginQuery : query is null !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mInRender)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "beginQuery : must be called between beginRender and endRender !");
            return T3D_ERR_INVALID_PARAM;
        }

        const QueryType type = query->getQueryType();
        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            if (mActiveOcclusionQuery != nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER,
                    "beginQuery : nested occlusion query is not allowed while another %s query is active !",
                    getQueryTypeName(mActiveOcclusionQuery->getQueryType()));
                return T3D_ERR_INVALID_PARAM;
            }
        }
        else if (type == QueryType::kPipelineStatistics)
        {
            if (mActivePipelineStatsQuery != nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER,
                    "beginQuery : nested PipelineStatistics query is not allowed !");
                return T3D_ERR_INVALID_PARAM;
            }
        }

        if (!query->markBegin(LOG_TAG_GL4RENDERER))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        GL4QueryPtr glQuery(static_cast<GL4Query *>(query));
        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            mActiveOcclusionQuery = glQuery;
        }
        else if (type == QueryType::kPipelineStatistics)
        {
            mActivePipelineStatsQuery = glQuery;
        }

        auto lambda = [](const GL4QueryPtr &query)
        {
            for (uint32_t i = 0; i < query->GLQueryCount; ++i)
            {
                glBeginQuery(query->GLTargets[i], query->GLQueries[i]);
            }
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::beginQuery");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, glQuery);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::endQuery(RHIQuery *query)
    {
        if (query == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "endQuery : query is null !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mInRender)
        {
            T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "endQuery : must be called between beginRender and endRender !");
            return T3D_ERR_INVALID_PARAM;
        }

        const QueryType type = query->getQueryType();
        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            if (mActiveOcclusionQuery.get() != query)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER,
                    "endQuery : %s query does not match currently active occlusion query !",
                    getQueryTypeName(type));
                return T3D_ERR_INVALID_PARAM;
            }
        }
        else if (type == QueryType::kPipelineStatistics)
        {
            if (mActivePipelineStatsQuery.get() != query)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER,
                    "endQuery : PipelineStatistics query does not match currently active query !");
                return T3D_ERR_INVALID_PARAM;
            }
        }

        uint32_t serial = 0;
        if (!query->markEnd(LOG_TAG_GL4RENDERER, serial))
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

        auto lambda = [this](const GL4QueryPtr &query, uint32_t serial)
        {
            if (query->getQueryType() == QueryType::kTimestamp)
            {
                glQueryCounter(query->GLQueries[0], GL_TIMESTAMP);
            }
            else
            {
                for (uint32_t i = 0; i < query->GLQueryCount; ++i)
                {
                    glEndQuery(query->GLTargets[i]);
                }
            }
            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::endQuery");

            PendingQuery &pending = mPendingQueries[query.get()];
            pending.Query = query;
            pending.Serial = serial;
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, GL4QueryPtr(static_cast<GL4Query *>(query)), serial);
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::setPredication(RHIQuery *query)
    {
        if (query != nullptr)
        {
            if (query->getQueryType() != QueryType::kBinaryOcclusion)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "setPredication : only binary occlusion query can be used as predicate, got %s !",
                    getQueryTypeName(query->getQueryType()));
                return T3D_ERR_INVALID_PARAM;
            }
            if (query->isActive() || query->getIssuedSerial() == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "setPredication : predicate must be ended before use !");
                return T3D_ERR_INVALID_PARAM;
            }
        }

        auto lambda = [this](const GL4QueryPtr &query)
        {
            // 条件渲染不能嵌套，换谓词前先结束上一段
            endConditionalRender();
            if (query != nullptr)
            {
                // NO_WAIT 在结果未就绪时照常绘制，而紧挨着上一次绘制的查询几乎总是未就绪，等于不剔除
                glBeginConditionalRender(query->GLQueries[0], GL_QUERY_WAIT);
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::setPredication");
                mCurrentPredicate = query;
            }
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, GL4QueryPtr(static_cast<GL4Query *>(query)));
    }

    //--------------------------------------------------------------------------

    void GL4Context::endConditionalRender()
    {
        if (mCurrentPredicate != nullptr)
        {
            glEndConditionalRender();
            mCurrentPredicate = nullptr;
        }
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::beginRender()
    {
        mInRender = true;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GL4Context::endRender()
    {
        // 跨帧仍未闭合的活跃查询在此自动收尾并作废，防止 GL 目标卡死影响后续帧
        GL4QueryPtr unclosedOcc = mActiveOcclusionQuery;
        uint32_t unclosedOccSerial = 0;
        if (unclosedOcc != nullptr)
        {
            if (unclosedOcc->isActive())
            {
                unclosedOcc->markEnd(LOG_TAG_GL4RENDERER, unclosedOccSerial);
            }
            T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                "endRender : %s query was still active across frame boundary; ending and invalidating serial %u !",
                getQueryTypeName(unclosedOcc->getQueryType()), unclosedOccSerial);
            mActiveOcclusionQuery = nullptr;
        }

        GL4QueryPtr unclosedStats = mActivePipelineStatsQuery;
        uint32_t unclosedStatsSerial = 0;
        if (unclosedStats != nullptr)
        {
            if (unclosedStats->isActive())
            {
                unclosedStats->markEnd(LOG_TAG_GL4RENDERER, unclosedStatsSerial);
            }
            T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                "endRender : PipelineStatistics query was still active across frame boundary; ending and invalidating serial %u !",
                unclosedStatsSerial);
            mActivePipelineStatsQuery = nullptr;
        }

        mInRender = false;

        auto lambda = [this](const GL4QueryPtr &occ, uint32_t occSerial,
                             const GL4QueryPtr &stats, uint32_t statsSerial)
        {
            auto discardActive = [this](const GL4QueryPtr &q, uint32_t serial)
            {
                if (q == nullptr)
                {
                    return;
                }
                for (uint32_t i = 0; i < q->GLQueryCount; ++i)
                {
                    glEndQuery(q->GLTargets[i]);
                }
                GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4Context::endRender(discardQuery)");
                mPendingQueries.erase(q.get());
                if (serial != 0)
                {
                    q->publish(serial, QueryStatus::kInvalid, QueryResult());
                }
            };

            discardActive(occ, occSerial);
            discardActive(stats, statsSerial);

            pollQueries();
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, unclosedOcc, unclosedOccSerial, unclosedStats, unclosedStatsSerial);
    }

    //--------------------------------------------------------------------------

    void GL4Context::pollQueries()
    {
        auto itr = mPendingQueries.begin();
        while (itr != mPendingQueries.end())
        {
            GL4Query *query = itr->second.Query.get();

            // GL_QUERY_RESULT_AVAILABLE 不会阻塞；管线统计要每个目标都好了才算好
            bool available = true;
            for (uint32_t i = 0; i < query->GLQueryCount && available; ++i)
            {
                GLuint ready = GL_FALSE;
                glGetQueryObjectuiv(query->GLQueries[i], GL_QUERY_RESULT_AVAILABLE, &ready);
                available = (ready != GL_FALSE);
            }

            if (!available)
            {
                ++itr;
                continue;
            }

            GLuint64 values[GL4Query::kMaxGLQueries] = {0};
            for (uint32_t i = 0; i < query->GLQueryCount; ++i)
            {
                glGetQueryObjectui64v(query->GLQueries[i], GL_QUERY_RESULT, &values[i]);
            }

            QueryResult result;
            result.type = query->getQueryType();
            switch (result.type)
            {
            case QueryType::kOcclusion:
                result.samplesPassed = values[0];
                break;
            case QueryType::kBinaryOcclusion:
                result.samplesPassed = values[0] != 0 ? 1 : 0;
                break;
            case QueryType::kTimestamp:
                result.timestamp = values[0];
                break;
            case QueryType::kPipelineStatistics:
                {
                    PipelineStatistics &out = result.pipelineStatistics;
                    out.inputVertices = values[0];
                    out.inputPrimitives = values[1];
                    out.vertexShaderInvocations = values[2];
                    out.hullShaderInvocations = values[3];
                    out.domainShaderInvocations = values[4];
                    out.geometryShaderInvocations = values[5];
                    out.geometryShaderPrimitives = values[6];
                    out.clippingInvocations = values[7];
                    out.clippingPrimitives = values[8];
                    out.pixelShaderInvocations = values[9];
                    out.computeShaderInvocations = values[10];
                }
                break;
            default:
                break;
            }

            query->publish(itr->second.Serial, QueryStatus::kReady, result);
            itr = mPendingQueries.erase(itr);
        }
    }

    //--------------------------------------------------------------------------
}
