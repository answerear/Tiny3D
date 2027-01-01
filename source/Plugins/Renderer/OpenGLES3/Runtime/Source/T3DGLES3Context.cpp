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


#include "T3DGLES3Context.h"
#include "T3DGLES3RenderWindow.h"
#include "T3DGLES3Error.h"
#include "T3DGLES3RenderBuffer.h"
#include "T3DGLES3Mapping.h"
#include "T3DGLES3RenderState.h"
#include "T3DGLES3Shader.h"
#include "T3DGLES3Renderer.h"

#include <glslang/Public/ShaderLang.h>
#include <glslang/Public/ResourceLimits.h>

#include <algorithm>
#include <cstring>


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    GLES3ContextPtr GLES3Context::create()
    {
        GLES3ContextPtr ctx = T3D_NEW GLES3Context();
        if (ctx && T3D_FAILED(ctx->init()))
        {
            ctx = nullptr;
        }
        return ctx;
    }

    //--------------------------------------------------------------------------

    GLES3Context::GLES3Context()
    {
    }

    //--------------------------------------------------------------------------

    GLES3Context::~GLES3Context()
    {
        mPendingQueries.clear();
        mActiveOcclusionQuery = nullptr;
        mCurrentRenderTarget = nullptr;
        for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
        {
            mBoundColorBuffers[i] = nullptr;
        }
        mBoundColorBufferCount = 0;
        mBoundMSAATexUnits.clear();
        mPendingVertexDecl = nullptr;
        mCurrentVSVariant = nullptr;
        mCurrentPSVariant = nullptr;
        mCurrentHSVariant = nullptr;
        mCurrentDSVariant = nullptr;
        mCurrentGSVariant = nullptr;
        mCurrentCSVariant = nullptr;

        GL_SAFE_DELETE_PROGRAM(mCurrentComputeProgram);
        GL_SAFE_DELETE_PROGRAM(mCurrentProgram);
        GL_SAFE_DELETE_FBO(mScratchReadFBO);
        GL_SAFE_DELETE_FBO(mScratchDrawFBO);
        GL_SAFE_DELETE_VAO(mCurrentVAO);

        if (mMainSurface != EGL_NO_SURFACE)
        {
            eglDestroySurface(mEGLDisplay, mMainSurface);
            mMainSurface = EGL_NO_SURFACE;
        }
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::init()
    {
        TResult ret = T3D_OK;

        do
        {
            ret = initEGLContext();
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "Failed to init EGL context !");
                break;
            }

            fillCapabilities();
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    void GLES3Context::fillCapabilities()
    {
        const bool has31 = (mGLESMajor > 3) || (mGLESMajor == 3 && mGLESMinor >= 1);
        const bool has32 = (mGLESMajor > 3) || (mGLESMajor == 3 && mGLESMinor >= 2);

        mCapabilities.supportsInstancing = true;
        mCapabilities.supportsBaseInstance = false;
        mCapabilities.supportsCompute = has31;
        mCapabilities.supportsUnorderedAccess = has31;
        mCapabilities.supportsStructuredBuffer = has31;
        mCapabilities.supportsIndirectDraw = has31;
        mCapabilities.supportsIndirectDispatch = has31;
        mCapabilities.supportsAppendConsumeBuffer = has31;
        mCapabilities.supportsReadback = true;
        mCapabilities.supportsConstantBufferOffset = true;
        mCapabilities.supportsConstantBufferNoOverwrite = true;
        mCapabilities.supportsClearColorRect = true;
        mCapabilities.supportsDeviceLostDetection = true;
        mCapabilities.supportsSamplerMinMax = false;
        if (eglGetCurrentContext() != EGL_NO_CONTEXT)
        {
            const char *exts = reinterpret_cast<const char *>(glGetString(GL_EXTENSIONS));
            if (exts != nullptr && std::strstr(exts, "GL_EXT_texture_filter_minmax") != nullptr)
            {
                mCapabilities.supportsSamplerMinMax = true;
            }
        }
        if (eglGetCurrentContext() != EGL_NO_CONTEXT)
        {
            GLint uboAlign = 256;
            glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &uboAlign);
            mCapabilities.constantBufferOffsetAlignment = (uboAlign > 0) ? static_cast<uint32_t>(uboAlign) : 1u;

            GLint maxColorAtt = 0;
            GLint maxDrawBufs = 0;
            glGetIntegerv(GL_MAX_COLOR_ATTACHMENTS, &maxColorAtt);
            glGetIntegerv(GL_MAX_DRAW_BUFFERS, &maxDrawBufs);
            const uint32_t glMaxRTs = (maxColorAtt > 0 && maxDrawBufs > 0)
                ? static_cast<uint32_t>(std::min(maxColorAtt, maxDrawBufs)) : 4u;
            mCapabilities.maxColorAttachments = std::min<uint32_t>(glMaxRTs, T3D_MAX_RENDER_TARGET);
        }
        else
        {
            mCapabilities.constantBufferOffsetAlignment = 256u;
            mCapabilities.maxColorAttachments = 4u;
        }

        mSupportsIndexedBlend = has32;

        if (has31 && eglGetCurrentContext() != EGL_NO_CONTEXT)
        {
            for (GLuint i = 0; i < 3; ++i)
            {
                GLint count = 0;
                GLint size = 0;
                glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_COUNT, i, &count);
                glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_SIZE, i, &size);
                mCapabilities.maxDispatchGroupCount[i] = (uint32_t)count;
                mCapabilities.maxComputeGroupSize[i] = (uint32_t)size;
            }

            GLint sharedMemory = 0;
            glGetIntegerv(GL_MAX_COMPUTE_SHARED_MEMORY_SIZE, &sharedMemory);
            mCapabilities.maxComputeSharedMemory = (uint32_t)sharedMemory;

            GLint storageBuffers = 0;
            glGetIntegerv(GL_MAX_COMPUTE_SHADER_STORAGE_BLOCKS, &storageBuffers);
            mCapabilities.maxUnorderedAccessSlots = (uint32_t)storageBuffers;

            GLint vsStorage = 0;
            glGetIntegerv(GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS, &vsStorage);
            mMaxVertexShaderStorageBlocks = (uint32_t)vsStorage;

            // GLES 3.1 只要求片元阶段至少 0 个 SSBO 与 image uniform，要按驱动的实际上限判断
            GLint fsStorage = 0;
            GLint fsImages = 0;
            glGetIntegerv(GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS, &fsStorage);
            glGetIntegerv(GL_MAX_FRAGMENT_IMAGE_UNIFORMS, &fsImages);
            mCapabilities.supportsPixelShaderUnorderedAccess = (fsStorage > 0 && fsImages > 0);
        }

        // init() 时还没检测扩展，confirmDeviceVersion() 会在检测完扩展后再填一次
        const bool hasContext = (eglGetCurrentContext() != EGL_NO_CONTEXT);
        for (uint32_t i = 0; i < kPixelFormatCount; ++i)
        {
            const PixelFormat format = static_cast<PixelFormat>(i);
            uint32_t support = GLES3Mapping::getFormatSupport(format, has31);

            // 渲染纹理的 MSAA 用 glTexStorage2DMultisample（ES 3.1）；
            // 整数格式与 D3D11 一致不给 MSAA，D3D11 的 Resolve 不支持整数格式
            if (has31 && hasContext && !PixelFormatUtil::isIntegerFormat(format)
                && (support & (kFormatSupportRenderTarget | kFormatSupportDepthStencil)) != 0)
            {
                const GLenum internalFmt = GLES3Mapping::getInternalFormat(format);
                GLint count = 0;
                glGetInternalformativ(GL_TEXTURE_2D_MULTISAMPLE, internalFmt, GL_NUM_SAMPLE_COUNTS, 1, &count);
                if (count > 0)
                {
                    GLint samples = 0;
                    glGetInternalformativ(GL_TEXTURE_2D_MULTISAMPLE, internalFmt, GL_SAMPLES, 1, &samples);
                    if (samples > 1)
                    {
                        support |= kFormatSupportMultisample;
                    }
                }
            }

            mCapabilities.formatSupport[i] = support;
        }

        if (hasContext)
        {
            fillQueryCapabilities();
        }

        while (glGetError() != GL_NO_ERROR) {}
    }

    //--------------------------------------------------------------------------

    void GLES3Context::confirmDeviceVersion()
    {
        GLint major = 0;
        GLint minor = 0;
        glGetIntegerv(GL_MAJOR_VERSION, &major);
        glGetIntegerv(GL_MINOR_VERSION, &minor);
        if (major > 0)
        {
            mGLESMajor = major;
            mGLESMinor = minor;
        }

        GLint units = 0;
        glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &units);
        if (units > 0)
        {
            mMaxTextureImageUnits = static_cast<uint32_t>(units);
        }

        while (glGetError() != GL_NO_ERROR) {}

        T3D_LOG_INFO(LOG_TAG_GLES3RENDERER, "Confirmed GLES %d.%d, texture units=%u",
            mGLESMajor, mGLESMinor, mMaxTextureImageUnits);

        fillCapabilities();
        mCapabilities.logFormatSupport(LOG_TAG_GLES3RENDERER);
    }

    //--------------------------------------------------------------------------

    bool GLES3Context::supportsTessellation() const
    {
        return (mGLESMinor >= 2) || GLES3Mapping::isTessellationSupported();
    }

    //--------------------------------------------------------------------------

    bool GLES3Context::supportsIndexedBlend() const
    {
        return mSupportsIndexedBlend;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::swapBackBuffer(GLES3RenderWindow *renderWindow)
    {
        if (isDeviceLost())
        {
            return T3D_ERR_RENDER_DEVICE_LOST;
        }

        auto lambda = [this](GLES3RenderWindowPtr renderWindow)
        {
            if (isDeviceLost())
            {
                return static_cast<TResult>(T3D_ERR_RENDER_DEVICE_LOST);
            }

            TResult ret = T3D_OK;

            do
            {
                EGLSurface surface = renderWindow->getEGLSurface();
                if (surface == EGL_NO_SURFACE)
                {
                    ret = T3D_ERR_GLES3_PRESENT;
                    T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "swapBackBuffer: EGL surface is invalid !");
                    break;
                }

                if (!eglSwapBuffers(mEGLDisplay, surface))
                {
                    const EGLint err = eglGetError();
                    if (err == EGL_CONTEXT_LOST)
                    {
                        DeviceLostInfo info;
                        info.reason = DeviceLostReason::kContextLost;
                        info.nativeCode = static_cast<int64_t>(err);
                        info.backend = "OpenGLES3";
                        info.operation = "eglSwapBuffers";
                        info.message = "EGL_CONTEXT_LOST (0x300E): Power management or system event invalidated the EGL context";
                        T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER,
                            "EGL context lost during eglSwapBuffers ! EGL error=0x%04X", err);
                        reportDeviceLost(info);
                        ret = T3D_ERR_RENDER_DEVICE_LOST;
                    }
                    else
                    {
                        ret = T3D_ERR_GLES3_PRESENT;
                        T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "eglSwapBuffers failed ! EGL error=0x%04X", err);
                    }
                    break;
                }
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, GLES3RenderWindowPtr(renderWindow));
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::resizeRenderWindow(GLES3RenderWindow *rw, uint32_t w, uint32_t h)
    {
        rw->mWidth = w;
        rw->mHeight = h;

        auto lambda = [this](uint32_t w, uint32_t h)
        {
            TResult ret = T3D_OK;

            do
            {
                glViewport(0, 0, (GLsizei)w, (GLsizei)h);
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::resizeRenderWindow");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, w, h);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setViewProjectionTransform(const Matrix4 &viewMat, const Matrix4 &projMat, bool projDepthZeroToOne)
    {
        // 支持 GL_EXT_clip_control 时裁剪空间深度已统一为 [0, 1]（origin 保持 GL_LOWER_LEFT_EXT）；
        // 否则保持原生 [-1, 1]。渲染到 FBO 时仍翻转 Y 轴以对齐 D3D 纹理朝向。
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

    const Matrix4& GLES3Context::getDepthRemapMatrix() const
    {
        if (mClipDepthZeroToOne)
        {
            return Matrix4::IDENTITY;
        }

        static Matrix4 zRemapMat(
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.5f, 0.5f,
            0.0f, 0.0f, 0.0f, 1.0f
            );
        return zRemapMat;
    }

    //--------------------------------------------------------------------------

    RHIRenderTargetPtr GLES3Context::createRenderWindow(RenderWindow *renderWindow)
    {
        GLES3RenderWindowPtr glRenderWindow = GLES3RenderWindow::create(renderWindow);

        if (glRenderWindow != nullptr)
        {
            mMainSurface = glRenderWindow->getEGLSurface();

            if (T3D_RHI_THREAD.isRunning())
            {
                eglMakeCurrent(mEGLDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
                T3D_RHI_THREAD.setThreadInitCallback([this, glRenderWindow]()
                {
                    EGLSurface surface = glRenderWindow->getEGLSurface();
                    if (!eglMakeCurrent(mEGLDisplay, surface, surface, mEGLContext))
                    {
                        T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "RHI thread: eglMakeCurrent failed !");
                    }
                    else
                    {
                        T3D_LOG_INFO(LOG_TAG_GLES3RENDERER, "RHI thread: EGL context acquired successfully.");
                        confirmDeviceVersion();
                    }
                });
            }
        }

        return glRenderWindow;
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

    static void drainGLES3Errors()
    {
        while (glGetError() != GL_NO_ERROR)
        {
        }
    }

    static GLenum collectGLES3Error()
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

    RHIPixelBuffer2DPtr GLES3Context::createRenderTexture(PixelBuffer2D *buffer)
    {
        const auto &desc = buffer->getDescriptor();
        if (desc.width == 0 || desc.height == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "createRenderTexture : invalid size [%u x %u] !", desc.width, desc.height);
            return nullptr;
        }
        if (!mCapabilities.checkRenderTextureFormat(LOG_TAG_GLES3RENDERER, "createRenderTexture", desc.format,
            desc.sampleDesc.Count, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0)
            || !mCapabilities.checkRenderTextureLayout(LOG_TAG_GLES3RENDERER, "createRenderTexture", desc, buffer->getGPUAccess()))
        {
            return nullptr;
        }

        if (desc.arraySize > 1 || desc.cubemap || desc.mipmaps > 1)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "createRenderTexture : array / cube / multi-mip render textures "
                "are not supported on GLES3 yet (layers %u, cube %d, mips %u) !", desc.arraySize, desc.cubemap ? 1 : 0, desc.mipmaps);
            return nullptr;
        }

        GLES3PixelBuffer2DPtr glPixelBuffer = GLES3PixelBuffer2D::create();
        glPixelBuffer->setCreationState(RHIResource::CreationState::kPending);

        const PixelBuffer2DDesc descSnapshot = desc;
        const String debugName = buffer->getDebugName();

        auto lambda = [this](const PixelBuffer2DDesc &targetDesc, const String &debugName, const GLES3PixelBuffer2DPtr &glPixelBuffer)
        {
            TResult ret = buildRenderTextureResources(targetDesc, glPixelBuffer.get());
            if (T3D_SUCCEEDED(ret))
            {
                glPixelBuffer->setCreationState(RHIResource::CreationState::kReady, T3D_OK);
            }
            else
            {
                reportResourceCreationFailure(glPixelBuffer.get(), ret, debugName,
                    "GLES3 createRenderTexture failed on RHI execution");
            }
            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, descSnapshot, debugName, glPixelBuffer);
        if (T3D_FAILED(ret) || glPixelBuffer->isFailed())
        {
            glPixelBuffer = nullptr;
        }

        return glPixelBuffer;
    }

    //--------------------------------------------------------------------------

    void GLES3Context::releaseRenderTextureResources(GLES3PixelBuffer2D *pb)
    {
        if (pb == nullptr)
        {
            return;
        }

        untrackMSAABuffer(pb);
        for (uint32_t i = 0; i < mBoundColorBufferCount; ++i)
        {
            if (mBoundColorBuffers[i] == pb)
            {
                mBoundColorBuffers[i] = nullptr;
            }
        }

        GL_SAFE_DELETE_FBO(pb->GLResolveFBO);
        GL_SAFE_DELETE_TEXTURE(pb->GLResolveTex);
        GL_SAFE_DELETE_FBO(pb->GLFBO);
        GL_SAFE_DELETE_TEXTURE(pb->GLTexture);
        pb->GLMSAACount = 1;
        pb->GLWidth = 0;
        pb->GLHeight = 0;
        pb->ResolveDirty = false;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::buildRenderTextureResources(const PixelBuffer2DDesc &desc, GLES3PixelBuffer2D *glPixelBuffer)
    {
        TResult ret = T3D_OK;

        do
        {
            drainGLES3Errors();
            const bool isColorRT = !PixelFormatUtil::isDepthFormat(desc.format);

            uint32_t msaaCount = desc.sampleDesc.Count;
            if (msaaCount < 1) msaaCount = 1;
            glPixelBuffer->GLMSAACount = msaaCount;

            const uint32_t width = desc.width;
            const uint32_t height = desc.height;
            const GLenum internalFmt = GLES3Mapping::getInternalFormat(desc.format);
            const GLenum pixelType = GLES3Mapping::getPixelType(desc.format);
            const bool hasStencil = PixelFormatUtil::hasStencil(desc.format);
            glPixelBuffer->GLInternalFormat = internalFmt;
            glPixelBuffer->GLWidth = width;
            glPixelBuffer->GLHeight = height;
            glPixelBuffer->ResolveDirty = false;

            if (isColorRT)
            {
                if (msaaCount > 1)
                {
                    glGenTextures(1, &glPixelBuffer->GLTexture);
                    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, glPixelBuffer->GLTexture);
                    glTexStorage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, msaaCount,
                        internalFmt, width, height, GL_TRUE);
                    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, 0);

                    glGenFramebuffers(1, &glPixelBuffer->GLFBO);
                    glBindFramebuffer(GL_FRAMEBUFFER, glPixelBuffer->GLFBO);
                    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                        GL_TEXTURE_2D_MULTISAMPLE, glPixelBuffer->GLTexture, 0);

                    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                    {
                        T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "MSAA color render texture FBO is not complete !");
                        ret = T3D_ERR_GLES3_CREATE_FBO;
                    }

                    glBindFramebuffer(GL_FRAMEBUFFER, 0);

                    glGenTextures(1, &glPixelBuffer->GLResolveTex);
                    glBindTexture(GL_TEXTURE_2D, glPixelBuffer->GLResolveTex);
                    glTexStorage2D(GL_TEXTURE_2D, 1, internalFmt, width, height);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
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
                        T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "MSAA resolve FBO is not complete !");
                        ret = T3D_ERR_GLES3_CREATE_FBO;
                    }

                    glBindFramebuffer(GL_FRAMEBUFFER, 0);

                    T3D_LOG_INFO(LOG_TAG_GLES3RENDERER, "Created MSAA render texture: %ux%u, %dx MSAA", width, height, msaaCount);
                }
                else
                {
                    glGenTextures(1, &glPixelBuffer->GLTexture);
                    glBindTexture(GL_TEXTURE_2D, glPixelBuffer->GLTexture);
                    glTexStorage2D(GL_TEXTURE_2D, 1, internalFmt, width, height);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                    applyIntegerFormatFilter(GL_TEXTURE_2D, desc.format);
                    glBindTexture(GL_TEXTURE_2D, 0);

                    glGenFramebuffers(1, &glPixelBuffer->GLFBO);
                    glBindFramebuffer(GL_FRAMEBUFFER, glPixelBuffer->GLFBO);
                    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                        GL_TEXTURE_2D, glPixelBuffer->GLTexture, 0);

                    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                    {
                        T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "Color render texture FBO is not complete !");
                        ret = T3D_ERR_GLES3_CREATE_FBO;
                    }

                    glBindFramebuffer(GL_FRAMEBUFFER, 0);
                }
            }
            else
            {
                GLenum texFormat = hasStencil ? GL_DEPTH_STENCIL : GL_DEPTH_COMPONENT;
                GLenum texTarget = (msaaCount > 1) ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D;

                glGenTextures(1, &glPixelBuffer->GLTexture);
                glBindTexture(texTarget, glPixelBuffer->GLTexture);

                if (msaaCount > 1)
                {
                    glTexStorage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, msaaCount,
                        internalFmt, width, height, GL_TRUE);
                    GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "Depth: glTexStorage2DMultisample");
                }
                else
                {
                    glTexStorage2D(GL_TEXTURE_2D, 1, internalFmt, width, height);
                    GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "Depth: glTexStorage2D");
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                }

                glBindTexture(texTarget, 0);

                glGenFramebuffers(1, &glPixelBuffer->GLFBO);
                glBindFramebuffer(GL_FRAMEBUFFER, glPixelBuffer->GLFBO);

                GLenum attachment = hasStencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
                glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, texTarget, glPixelBuffer->GLTexture, 0);
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "Depth: glFramebufferTexture2D");

                GLenum none = GL_NONE;
                glDrawBuffers(1, &none);
                glReadBuffer(GL_NONE);

                GLenum fboStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
                if (fboStatus != GL_FRAMEBUFFER_COMPLETE)
                {
                    T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER,
                        "Depth render texture FBO is not complete ! status=0x%04X, "
                        "size=%ux%u, internalFmt=0x%04X, texFormat=0x%04X, pixelType=0x%04X, "
                        "attachment=0x%04X, texTarget=0x%04X, msaa=%u, tex=%u, fbo=%u",
                        fboStatus, width, height, internalFmt, texFormat, pixelType,
                        attachment, texTarget, msaaCount,
                        glPixelBuffer->GLTexture, glPixelBuffer->GLFBO);
                    ret = T3D_ERR_GLES3_CREATE_FBO;
                }

                glBindFramebuffer(GL_FRAMEBUFFER, 0);
            }

            const GLenum glErr = collectGLES3Error();
            if (glErr != GL_NO_ERROR)
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "buildRenderTextureResources : OpenGL ES error 0x%04X !", glErr);
                if (T3D_SUCCEEDED(ret))
                {
                    ret = T3D_ERR_GLES3_CREATE_TEXTURE;
                }
            }
        } while (false);

        if (T3D_FAILED(ret) && glPixelBuffer != nullptr)
        {
            releaseRenderTextureResources(glPixelBuffer);
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setRenderTarget(RenderTarget *renderTarget)
    {
        if (renderTarget == nullptr)
        {
            return resetRenderTarget();
        }

        TResult ret = mCapabilities.checkRenderTarget(LOG_TAG_GLES3RENDERER, "setRenderTarget", renderTarget);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        auto lambda = [this](RenderTargetPtr renderTarget, uint32_t depthReadOnly)
        {
            TResult ret = T3D_OK;

            do
            {
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "setRenderTarget: ENTRY (stale error from outside)");

                mDepthStencilReadOnly = depthReadOnly;
                applyDepthStencilWriteMasks();

                for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    mBoundColorBuffers[i] = nullptr;
                }
                mBoundColorBufferCount = 0;

                switch (renderTarget->getType())
                {
                case RenderTarget::Type::E_RT_WINDOW:
                    {
                        glBindFramebuffer(GL_FRAMEBUFFER, 0);
                    }
                    break;
                case RenderTarget::Type::E_RT_TEXTURE:
                    {
                        if (renderTarget->getNumOfRenderTextures() > 0)
                        {
                            GLES3PixelBuffer2D *glPB = static_cast<GLES3PixelBuffer2D*>(
                                renderTarget->getRenderTexture()->getPixelBuffer()->getRHIResource().get());
                            if (glPB != nullptr && glPB->GLFBO != 0)
                            {
                                glBindFramebuffer(GL_FRAMEBUFFER, glPB->GLFBO);
                                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "setRenderTarget: glBindFramebuffer(color FBO)");

                                if (renderTarget->getDepthStencil() != nullptr)
                                {
                                    GLES3PixelBuffer2D *glDS = static_cast<GLES3PixelBuffer2D*>(
                                        renderTarget->getDepthStencil()->getPixelBuffer()->getRHIResource().get());
                                    if (glDS != nullptr)
                                    {
                                        GLenum dsTexTarget = (glDS->GLMSAACount > 1) ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D;
                                        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                            dsTexTarget, glDS->GLTexture, 0);
                                        GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "setRenderTarget: glFramebufferTexture2D(depth texture)");
                                    }
                                }
                                else
                                {
                                    // FBO 随颜色纹理复用，必须卸掉上次挂的外部深度，与 D3D11 不绑 DSV 一致
                                    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                        GL_TEXTURE_2D, 0, 0);
                                    GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "setRenderTarget: detach depth stencil");
                                }

                                uint32_t numRT = renderTarget->getNumOfRenderTextures();
                                const uint32_t activeRTs = std::min<uint32_t>(numRT, T3D_MAX_RENDER_TARGET);
                                for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                                {
                                    mBoundColorBuffers[i] = nullptr;
                                }
                                mBoundColorBuffers[0] = glPB;
                                mBoundColorBufferCount = activeRTs;
                                if (activeRTs > 1)
                                {
                                    GLenum drawBuffers[T3D_MAX_RENDER_TARGET];
                                    for (uint32_t i = 0; i < activeRTs; ++i)
                                    {
                                        drawBuffers[i] = GL_COLOR_ATTACHMENT0 + i;
                                        if (i > 0)
                                        {
                                            GLES3PixelBuffer2D *pb = static_cast<GLES3PixelBuffer2D*>(
                                                renderTarget->getRenderTexture(i)->getPixelBuffer()->getRHIResource().get());
                                            mBoundColorBuffers[i] = pb;
                                            if (pb != nullptr)
                                            {
                                                const GLenum attTarget = (pb->GLMSAACount > 1) ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D;
                                                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + i,
                                                    attTarget, pb->GLTexture, 0);
                                            }
                                        }
                                    }
                                    glDrawBuffers(static_cast<GLsizei>(activeRTs), drawBuffers);
                                }
                            }
                        }
                        else if (renderTarget->getDepthStencil() != nullptr)
                        {
                            GLES3PixelBuffer2D *glDS = static_cast<GLES3PixelBuffer2D*>(
                                renderTarget->getDepthStencil()->getPixelBuffer()->getRHIResource().get());
                            if (glDS != nullptr)
                            {
                                static GLuint sDepthOnlyFBO = 0;
                                if (sDepthOnlyFBO == 0)
                                {
                                    glGenFramebuffers(1, &sDepthOnlyFBO);
                                }

                                glBindFramebuffer(GL_FRAMEBUFFER, sDepthOnlyFBO);
                                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                    GL_TEXTURE_2D, glDS->GLTexture, 0);

                                GLenum none = GL_NONE;
                                glDrawBuffers(1, &none);
                                glReadBuffer(GL_NONE);
                                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "setRenderTarget: depth-only FBO");
                            }
                        }
                    }
                    break;
                default:
                    T3D_ASSERT(false);
                    break;
                }

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::setRenderTarget");
            } while (false);

            return ret;
        };

        ret = ENQUEUE_UNIQUE_COMMAND(lambda, RenderTargetPtr(renderTarget), renderTarget->getDepthStencilReadOnly());

        if (T3D_SUCCEEDED(ret))
        {
            mCurrentRenderTarget = renderTarget;
            mRenderingToFBO = (renderTarget->getType() == RenderTarget::Type::E_RT_TEXTURE);
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::resetRenderTarget()
    {
        mCurrentRenderTarget = nullptr;
        mRenderingToFBO = false;

        auto lambda = [this]()
        {
            TResult ret = T3D_OK;

            do
            {
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    mBoundColorBuffers[i] = nullptr;
                }
                mBoundColorBufferCount = 0;
                mRenderingToFBO = false;
                mDepthStencilReadOnly = kDepthStencilWritable;
                applyDepthStencilWriteMasks();
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda);
    }

    //--------------------------------------------------------------------------

    void GLES3Context::applyDepthStencilWriteMasks()
    {
        // 只读的部分覆盖状态里的写掩码；切回可写目标时恢复状态要求的值
        glDepthMask((mDepthStencilReadOnly & kReadOnlyDepth) != 0 ? GL_FALSE : mStateDepthWrite);
        glStencilMask((mDepthStencilReadOnly & kReadOnlyStencil) != 0 ? 0u : mStateStencilWriteMask);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::resizeRenderTexture(RenderTexture *rt, uint32_t width, uint32_t height)
    {
        if (rt == nullptr || width == 0 || height == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "resizeRenderTexture : invalid render texture or size [%u x %u] !", width, height);
            return T3D_ERR_INVALID_PARAM;
        }

        PixelBuffer2D *pixelBuffer = static_cast<PixelBuffer2D *>(rt->getPixelBuffer());
        if (pixelBuffer == nullptr || !pixelBuffer->hasValidRHIResource())
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "resizeRenderTexture : render texture [%s] has no valid RHI resource !", rt->getName().c_str());
            return T3D_ERR_INVALID_POINTER;
        }

        const PixelBuffer2DDesc descSnapshot = pixelBuffer->getDescriptor();
        if (descSnapshot.width != width || descSnapshot.height != height)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "resizeRenderTexture : descriptor [%u x %u] does not match requested size [%u x %u] !",
                descSnapshot.width, descSnapshot.height, width, height);
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mCapabilities.checkRenderTextureFormat(LOG_TAG_GLES3RENDERER, "resizeRenderTexture", descSnapshot.format,
            descSnapshot.sampleDesc.Count, (pixelBuffer->getGPUAccess() & kGPUUnorderedAccess) != 0)
            || !mCapabilities.checkRenderTextureLayout(LOG_TAG_GLES3RENDERER, "resizeRenderTexture", descSnapshot, pixelBuffer->getGPUAccess()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (descSnapshot.arraySize > 1 || descSnapshot.cubemap || descSnapshot.mipmaps > 1)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "resizeRenderTexture : array / cube / multi-mip render textures "
                "are not supported on GLES3 yet (layers %u, cube %d, mips %u) !",
                descSnapshot.arraySize, descSnapshot.cubemap ? 1 : 0, descSnapshot.mipmaps);
            return T3D_ERR_INVALID_PARAM;
        }

        GLES3PixelBuffer2D *glPixelBuffer = static_cast<GLES3PixelBuffer2D *>(pixelBuffer->getRHIResource().get());
        RenderTargetPtr currentRT = mCurrentRenderTarget;
        bool needRebind = false;
        if (currentRT != nullptr && currentRT->getType() == RenderTarget::Type::E_RT_TEXTURE)
        {
            const uint32_t numRT = currentRT->getNumOfRenderTextures();
            for (uint32_t i = 0; i < numRT; ++i)
            {
                if (currentRT->getRenderTexture(i).get() == rt)
                {
                    needRebind = true;
                    break;
                }
            }
            if (!needRebind && currentRT->getDepthStencil().get() == rt)
            {
                needRebind = true;
            }
        }

        TResult execRet = T3D_OK;
        auto lambda = [this](const PixelBuffer2DDesc &targetDesc, const GLES3PixelBuffer2DPtr &glPixelBuffer,
            const String &debugName, TResult *outRet) -> TResult
        {
            if (glPixelBuffer == nullptr || glPixelBuffer->isFailed())
            {
                if (outRet != nullptr)
                {
                    *outRet = T3D_ERR_INVALID_POINTER;
                }
                return T3D_ERR_INVALID_POINTER;
            }

            GLES3PixelBuffer2DPtr tempBuffer = GLES3PixelBuffer2D::create();
            TResult ret = buildRenderTextureResources(targetDesc, tempBuffer.get());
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
            glPixelBuffer->GLFBO = tempBuffer->GLFBO;
            glPixelBuffer->GLResolveTex = tempBuffer->GLResolveTex;
            glPixelBuffer->GLResolveFBO = tempBuffer->GLResolveFBO;
            glPixelBuffer->GLMSAACount = tempBuffer->GLMSAACount;
            glPixelBuffer->GLWidth = tempBuffer->GLWidth;
            glPixelBuffer->GLHeight = tempBuffer->GLHeight;
            glPixelBuffer->ResolveDirty = false;

            tempBuffer->GLTexture = 0;
            tempBuffer->GLFBO = 0;
            tempBuffer->GLResolveTex = 0;
            tempBuffer->GLResolveFBO = 0;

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

        TResult enqueueRet = ENQUEUE_UNIQUE_COMMAND(lambda, descSnapshot, GLES3PixelBuffer2DPtr(glPixelBuffer),
            pixelBuffer->getDebugName(), &execRet);
        if (T3D_FAILED(enqueueRet))
        {
            return enqueueRet;
        }
        if (T3D_RHI_THREAD.isRunning())
        {
            T3D_AGENT.syncRHIThread();
        }
        if (T3D_SUCCEEDED(execRet) && needRebind)
        {
            return setRenderTarget(currentRT.get());
        }

        return execRet;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::resizeRenderTarget(RenderTarget *rt, uint32_t width, uint32_t height)
    {
        if (rt == nullptr || width == 0 || height == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "resizeRenderTarget : invalid render target or size [%u x %u] !", width, height);
            return T3D_ERR_INVALID_PARAM;
        }

        if (rt->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            GLES3RenderWindow *glWindow = static_cast<GLES3RenderWindow *>(rt->getRenderWindow()->getRHIRenderWindow());
            if (glWindow == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "resizeRenderTarget : render window has no RHI resource !");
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

    TResult GLES3Context::setViewport(const Viewport &viewport)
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
                if (mCurrentRenderTarget->getNumOfRenderTextures() > 0)
                {
                    width = static_cast<Real>(mCurrentRenderTarget->getRenderTexture()->getWidth());
                    height = static_cast<Real>(mCurrentRenderTarget->getRenderTexture()->getHeight());
                }
                else if (mCurrentRenderTarget->getDepthStencil() != nullptr)
                {
                    width = static_cast<Real>(mCurrentRenderTarget->getDepthStencil()->getWidth());
                    height = static_cast<Real>(mCurrentRenderTarget->getDepthStencil()->getHeight());
                }
                else
                {
                    T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER, "GLES3Context::setViewport: no color texture and depth stencil texture !");
                    return T3D_OK;
                }
            }
        }
        else
        {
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
                        T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER,
                            "GLES3Context::setViewport: no render target and GL viewport is zero");
                        break;
                    }
                    GLint x = static_cast<GLint>(vp.Left * w);
                    GLint y = renderingToFBO
                        ? static_cast<GLint>(vp.Top * h)
                        : static_cast<GLint>((1 - vp.Top - vp.Height) * h);
                    GLsizei gw = static_cast<GLsizei>(vp.Width * w);
                    GLsizei gh = static_cast<GLsizei>(vp.Height * h);
                    glViewport(x, y, gw, gh);
                    GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::setViewport(fallback)");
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

        auto lambda = [this](GLint x, GLint y, GLsizei w, GLsizei h)
        {
            TResult ret = T3D_OK;

            do
            {
                glViewport(x, y, w, h);
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::setViewport");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, x, y, w, h);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setScissorRect(int32_t x, int32_t y, uint32_t width, uint32_t height)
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
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::setScissorRect");
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda,
                static_cast<GLint>(x), glY,
                static_cast<GLsizei>(width), static_cast<GLsizei>(height));
        }

        const bool renderingToFBO = mRenderingToFBO;
        auto lambda = [this](int32_t x, int32_t y, uint32_t width, uint32_t height, bool renderingToFBO)
        {
            GLint currentVP[4];
            glGetIntegerv(GL_VIEWPORT, currentVP);
            const int32_t fbH = currentVP[3];
            if (fbH <= 0)
            {
                T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER,
                    "GLES3Context::setScissorRect: no render target and GL viewport height is zero");
                return T3D_OK;
            }
            const GLint glY = renderingToFBO
                ? static_cast<GLint>(y)
                : fbH - (y + static_cast<int32_t>(height));
            glScissor(static_cast<GLint>(x), glY,
                static_cast<GLsizei>(width), static_cast<GLsizei>(height));
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::setScissorRect(fallback)");
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, x, y, width, height, renderingToFBO);
    }

    //--------------------------------------------------------------------------

    void GLES3Context::ClearMaskGuard::saveMasks()
    {
        if (mMask & GL_COLOR_BUFFER_BIT)
        {
            if (mIndexedBlend)
            {
                for (GLuint i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    glGetBooleani_v(GL_COLOR_WRITEMASK, i, mColorMasks[i]);
                }
            }
            else
            {
                glGetBooleanv(GL_COLOR_WRITEMASK, mColorMask);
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

    GLES3Context::ClearMaskGuard::ClearMaskGuard(GLbitfield mask, bool indexedBlend)
        : mMask(mask)
        , mIndexedBlend(indexedBlend)
    {
        // scissor 对所有 buffer bit 都生效，写掩码则各管各的
        mScissorEnabled = glIsEnabled(GL_SCISSOR_TEST);
        if (mScissorEnabled)
        {
            glDisable(GL_SCISSOR_TEST);
        }
        saveMasks();
    }

    //--------------------------------------------------------------------------

    GLES3Context::ClearMaskGuard::ClearMaskGuard(GLbitfield mask, bool indexedBlend,
        GLint scissorX, GLint scissorY, GLsizei scissorW, GLsizei scissorH)
        : mMask(mask)
        , mIndexedBlend(indexedBlend)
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

    GLES3Context::ClearMaskGuard::~ClearMaskGuard()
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
            if (mIndexedBlend)
            {
                for (GLuint i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    glColorMaski(i, mColorMasks[i][0], mColorMasks[i][1], mColorMasks[i][2], mColorMasks[i][3]);
                }
            }
            else
            {
                glColorMask(mColorMask[0], mColorMask[1], mColorMask[2], mColorMask[3]);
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
        PixelFormat getGLES3AttachmentPixelFormat(const RenderTarget *rt, uint32_t index)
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

        void clearGLES3ColorBuffer(GLint drawBuffer, PixelFormat format, const ColorRGBA &color)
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

    TResult GLES3Context::clearColor(const ColorRGBA &color)
    {
        const bool indexedBlend = supportsIndexedBlend();
        if (mCurrentRenderTarget == nullptr)
        {
            auto lambda = [this](ColorRGBA color, bool indexedBlend)
            {
                ClearMaskGuard guard(GL_COLOR_BUFFER_BIT, indexedBlend);
                glClearColor(color.red(), color.green(), color.blue(), color.alpha());
                glClear(GL_COLOR_BUFFER_BIT);
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::clearColor");
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda, color, indexedBlend);
        }

        if (mCurrentRenderTarget->getType() == RenderTarget::Type::E_RT_WINDOW)
        {
            auto lambda = [this](ColorRGBA color, bool indexedBlend)
            {
                ClearMaskGuard guard(GL_COLOR_BUFFER_BIT, indexedBlend);
                clearGLES3ColorBuffer(0, PixelFormat::E_PF_R8G8B8A8, color);
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::clearColor");
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda, color, indexedBlend);
        }

        const uint32_t numRT = std::min<uint32_t>(mCurrentRenderTarget->getNumOfRenderTextures(), T3D_MAX_RENDER_TARGET);
        if (numRT == 0)
        {
            return T3D_OK;
        }

        TArray<PixelFormat> formats(numRT, PixelFormat::E_PF_UNKNOWN);
        for (uint32_t i = 0; i < numRT; ++i)
        {
            formats[i] = getGLES3AttachmentPixelFormat(mCurrentRenderTarget.get(), i);
        }

        auto lambda = [this](TArray<PixelFormat> formats, ColorRGBA color, bool indexedBlend)
        {
            ClearMaskGuard guard(GL_COLOR_BUFFER_BIT, indexedBlend);
            for (uint32_t i = 0; i < static_cast<uint32_t>(formats.size()); ++i)
            {
                if (formats[i] == PixelFormat::E_PF_UNKNOWN)
                    continue;
                clearGLES3ColorBuffer(static_cast<GLint>(i), formats[i], color);
            }
            markBoundColorBuffersResolveDirty();
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::clearColor");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, formats, color, indexedBlend);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::clearColor(uint32_t attachmentIndex, const ColorRGBA &color)
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        const TResult checkRet = RHICapabilities::checkClearColorAttachment(
            LOG_TAG_GLES3RENDERER, "clearColor", mCurrentRenderTarget.get(), attachmentIndex);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        const PixelFormat format = getGLES3AttachmentPixelFormat(mCurrentRenderTarget.get(), attachmentIndex);
        const bool indexedBlend = supportsIndexedBlend();
        auto lambda = [this](GLint drawBuffer, PixelFormat format, ColorRGBA color, bool indexedBlend)
        {
            ClearMaskGuard guard(GL_COLOR_BUFFER_BIT, indexedBlend);
            clearGLES3ColorBuffer(drawBuffer, format, color);
            if (drawBuffer >= 0 && static_cast<uint32_t>(drawBuffer) < mBoundColorBufferCount)
            {
                markResolveDirty(mBoundColorBuffers[drawBuffer]);
            }
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::clearColor(attachment)");
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, static_cast<GLint>(attachmentIndex), format, color, indexedBlend);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::clearColor(const ColorArray &colors)
    {
        if (mCurrentRenderTarget == nullptr || colors.empty())
            return T3D_OK;

        const uint32_t colorCount = static_cast<uint32_t>(colors.size());
        const TResult checkRet = RHICapabilities::checkClearColorArray(
            LOG_TAG_GLES3RENDERER, "clearColor", mCurrentRenderTarget.get(), colorCount);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        TArray<PixelFormat> formats(colorCount, PixelFormat::E_PF_UNKNOWN);
        for (uint32_t i = 0; i < colorCount; ++i)
        {
            const TResult attachRet = RHICapabilities::checkClearColorAttachment(
                LOG_TAG_GLES3RENDERER, "clearColor", mCurrentRenderTarget.get(), i);
            if (T3D_FAILED(attachRet))
            {
                return attachRet;
            }
            formats[i] = getGLES3AttachmentPixelFormat(mCurrentRenderTarget.get(), i);
        }

        const bool indexedBlend = supportsIndexedBlend();
        auto lambda = [this](TArray<PixelFormat> formats, ColorArray colors, bool indexedBlend)
        {
            ClearMaskGuard guard(GL_COLOR_BUFFER_BIT, indexedBlend);
            for (uint32_t i = 0; i < static_cast<uint32_t>(formats.size()); ++i)
            {
                clearGLES3ColorBuffer(static_cast<GLint>(i), formats[i], colors[i]);
                if (i < mBoundColorBufferCount)
                {
                    markResolveDirty(mBoundColorBuffers[i]);
                }
            }
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::clearColor(array)");
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, formats, colors, indexedBlend);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::clearColorRect(uint32_t attachmentIndex, const ColorRGBA &color, const ClearRect &rect)
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        uint32_t cx = 0, cy = 0, cw = 0, ch = 0, targetH = 0;
        const TResult checkRet = RHICapabilities::checkClearColorRect(
            LOG_TAG_GLES3RENDERER, "clearColorRect", mCurrentRenderTarget.get(), attachmentIndex, rect,
            cx, cy, cw, ch, targetH);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }
        if (cw == 0 || ch == 0)
        {
            return T3D_OK;
        }

        const PixelFormat format = getGLES3AttachmentPixelFormat(mCurrentRenderTarget.get(), attachmentIndex);
        const bool indexedBlend = supportsIndexedBlend();
        const GLint glX = static_cast<GLint>(cx);
        const GLint glY = mRenderingToFBO
            ? static_cast<GLint>(cy)
            : static_cast<GLint>(targetH - (cy + ch));
        const GLsizei glW = static_cast<GLsizei>(cw);
        const GLsizei glH = static_cast<GLsizei>(ch);

        auto lambda = [this](GLint drawBuffer, PixelFormat format, ColorRGBA color, bool indexedBlend,
            GLint glX, GLint glY, GLsizei glW, GLsizei glH)
        {
            ClearMaskGuard guard(GL_COLOR_BUFFER_BIT, indexedBlend, glX, glY, glW, glH);
            clearGLES3ColorBuffer(drawBuffer, format, color);
            if (drawBuffer >= 0 && static_cast<uint32_t>(drawBuffer) < mBoundColorBufferCount)
            {
                markResolveDirty(mBoundColorBuffers[drawBuffer]);
            }
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::clearColorRect");
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, static_cast<GLint>(attachmentIndex), format, color, indexedBlend,
            glX, glY, glW, glH);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::clearDepth(Real depth)
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        if (RHICapabilities::filterDepthStencilClear(LOG_TAG_GLES3RENDERER, "clearDepth", mCurrentRenderTarget.get(), kReadOnlyDepth) == 0)
            return T3D_OK;

        auto lambda = [this](Real depth)
        {
            TResult ret = T3D_OK;

            do
            {
                ClearMaskGuard guard(GL_DEPTH_BUFFER_BIT);
                glClearDepthf((GLfloat)depth);
                glClear(GL_DEPTH_BUFFER_BIT);
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::clearDepth");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, depth);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::clearDepthStencil(Real depth, uint32_t stencil)
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        const uint32_t parts = RHICapabilities::filterDepthStencilClear(LOG_TAG_GLES3RENDERER, "clearDepthStencil",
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
                glClearDepthf((GLfloat)depth);
                glClearStencil((GLint)stencil);
                glClear(mask);
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::clearDepthStencil");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, depth, stencil, mask);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::clearStencil(uint32_t stencil)
    {
        if (mCurrentRenderTarget == nullptr)
            return T3D_OK;

        if (RHICapabilities::filterDepthStencilClear(LOG_TAG_GLES3RENDERER, "clearStencil", mCurrentRenderTarget.get(), kReadOnlyStencil) == 0)
            return T3D_OK;

        auto lambda = [this](uint32_t stencil)
        {
            TResult ret = T3D_OK;

            do
            {
                ClearMaskGuard guard(GL_STENCIL_BUFFER_BIT);
                glClearStencil((GLint)stencil);
                glClear(GL_STENCIL_BUFFER_BIT);
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::clearStencil");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, stencil);
    }

    //--------------------------------------------------------------------------

    RHIBlendStatePtr GLES3Context::createBlendState(BlendState *state)
    {
        const BlendDesc &desc = state->getStateDesc();
        if (!mCapabilities.checkBlendDesc(LOG_TAG_GLES3RENDERER, "createBlendState", desc))
        {
            return nullptr;
        }

        GLES3BlendStatePtr glState = GLES3BlendState::create();

        GLES3BlendStateData d {};
        d.independentBlend = desc.IndependentBlendEnable;
        d.alphaToCoverage = desc.AlphaToCoverageEnable;

        const uint32_t rtCount = d.independentBlend ? BlendDesc::kMaxRenderTarget : 1;
        for (uint32_t i = 0; i < rtCount; ++i)
        {
            const auto &src = desc.RenderTargetStates[i];
            auto &dst = d.targets[i];
            dst.enabled = src.BlendEnable;
            dst.srcRGB = GLES3Mapping::get(src.SrcBlend);
            dst.dstRGB = GLES3Mapping::get(src.DestBlend);
            dst.opRGB = GLES3Mapping::get(src.BlendOp);
            dst.srcAlpha = GLES3Mapping::get(src.SrcBlendAlpha);
            dst.dstAlpha = GLES3Mapping::get(src.DstBlendAlpha);
            dst.opAlpha = GLES3Mapping::get(src.BlendOpAlpha);
            dst.colorMask[0] = (src.ColorMask & kWriteMaskRed) ? GL_TRUE : GL_FALSE;
            dst.colorMask[1] = (src.ColorMask & kWriteMaskGreen) ? GL_TRUE : GL_FALSE;
            dst.colorMask[2] = (src.ColorMask & kWriteMaskBlue) ? GL_TRUE : GL_FALSE;
            dst.colorMask[3] = (src.ColorMask & kWriteMaskAlpha) ? GL_TRUE : GL_FALSE;
        }

        if (glState != nullptr)
        {
            glState->data = d;
        }

        return glState;
    }

    //--------------------------------------------------------------------------

    RHIDepthStencilStatePtr GLES3Context::createDepthStencilState(DepthStencilState *state)
    {
        GLES3DepthStencilStatePtr glState = GLES3DepthStencilState::create();

        const DepthStencilDesc &desc = state->getStateDesc();

        GLES3DepthStencilStateData d {};
        d.depthTestEnabled = desc.DepthTestEnable;
        d.depthWriteEnabled = desc.DepthWriteEnable;
        d.depthFunc = GLES3Mapping::get(desc.DepthFunc);
        d.stencilEnabled = desc.StencilEnable;
        d.stencilRef = static_cast<uint8_t>(desc.StencilRef);
        d.stencilReadMask = desc.StencilReadMask;
        d.stencilWriteMask = desc.StencilWriteMask;
        d.frontStencilFail = GLES3Mapping::get(desc.FrontFace.StencilFailOp);
        d.frontDepthFail = GLES3Mapping::get(desc.FrontFace.StencilDepthFailOp);
        d.frontStencilPass = GLES3Mapping::get(desc.FrontFace.StencilPassOp);
        d.frontStencilFunc = GLES3Mapping::get(desc.FrontFace.StencilFunc);
        d.backStencilFail = GLES3Mapping::get(desc.BackFace.StencilFailOp);
        d.backDepthFail = GLES3Mapping::get(desc.BackFace.StencilDepthFailOp);
        d.backStencilPass = GLES3Mapping::get(desc.BackFace.StencilPassOp);
        d.backStencilFunc = GLES3Mapping::get(desc.BackFace.StencilFunc);

        if (glState != nullptr)
        {
            glState->data = d;
        }

        return glState;
    }

    //--------------------------------------------------------------------------

    RHIRasterizerStatePtr GLES3Context::createRasterizerState(RasterizerState *state)
    {
        GLES3RasterizerStatePtr glState = GLES3RasterizerState::create();

        const RasterizerDesc &desc = state->getStateDesc();

        GLES3RasterizerStateData d {};
        d.cullMode = GLES3Mapping::get(desc.CullMode);
        d.cullEnabled = (desc.CullMode != CullingMode::kNone);
        d.frontCCW = desc.FrontAnticlockwise;
        d.scissorEnabled = desc.ScissorEnable;
        d.depthBias = static_cast<GLfloat>(desc.DepthBias);
        d.slopeScaledDepthBias = static_cast<GLfloat>(desc.SlopeScaledDepthBias);
        d.multisampleEnabled = desc.MultisampleEnable;

        if (glState != nullptr)
        {
            glState->data = d;
        }

        return glState;
    }

    //--------------------------------------------------------------------------

    RHISamplerStatePtr GLES3Context::createSamplerState(SamplerState *state)
    {
        if (state == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "createSamplerState : sampler state is null !");
            return nullptr;
        }

        const SamplerDesc &desc = state->getStateDesc();
        if (!mCapabilities.checkSamplerDesc(LOG_TAG_GLES3RENDERER, "createSamplerState", desc))
        {
            return nullptr;
        }

        GLES3SamplerStatePtr glState = GLES3SamplerState::create();

        GLenum wrapS = GLES3Mapping::get(desc.AddressU);
        GLenum wrapT = GLES3Mapping::get(desc.AddressV);
        GLenum wrapR = GLES3Mapping::get(desc.AddressW);
        GLenum minFilter = GLES3Mapping::getMinFilter(desc.MinFilter, desc.MipFilter);
        GLenum magFilter = GLES3Mapping::getMagFilter(desc.MagFilter);
        GLfloat maxAniso = static_cast<GLfloat>(desc.MaxAnisotropy);
        GLfloat minLOD = desc.MinLOD;
        GLfloat maxLOD = desc.MaxLOD;
        bool isComparison = desc.IsComparison;
        GLenum compareFunc = GLES3Mapping::get(desc.CompareFunc);
        SamplerReductionMode reductionMode = desc.ReductionMode;
        const bool applyAniso = (maxAniso > 1.0f && GLES3Mapping::isAnisotropicSupported());
        const GLfloat anisoLimit = GLES3Mapping::getMaxAnisotropy();
        const bool applyBorder = GLES3Mapping::isBorderClampSupported()
            && (desc.AddressU == TextureAddressMode::kBorder
                || desc.AddressV == TextureAddressMode::kBorder
                || desc.AddressW == TextureAddressMode::kBorder);
        GLfloat borderColor[4] = {
            desc.BorderColor.red(), desc.BorderColor.green(),
            desc.BorderColor.blue(), desc.BorderColor.alpha()
        };

        auto lambda = [this](const GLES3SamplerStatePtr &glState,
            GLenum wrapS, GLenum wrapT, GLenum wrapR,
            GLenum minFilter, GLenum magFilter, GLfloat maxAniso,
            GLfloat minLOD, GLfloat maxLOD,
            bool isComparison, GLenum compareFunc, SamplerReductionMode reductionMode,
            bool applyAniso, GLfloat anisoLimit)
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

                if (applyAniso)
                {
                    glSamplerParameterf(glState->GLSampler, GL_TEXTURE_MAX_ANISOTROPY_EXT,
                        std::min(maxAniso, anisoLimit));
                }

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
                    glSamplerParameteri(glState->GLSampler, 0x9366 /* GL_TEXTURE_REDUCTION_MODE_EXT */, GL_MIN);
                }
                else if (reductionMode == SamplerReductionMode::kMax)
                {
                    glSamplerParameteri(glState->GLSampler, 0x9366 /* GL_TEXTURE_REDUCTION_MODE_EXT */, GL_MAX);
                }

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createSamplerState");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glState,
            wrapS, wrapT, wrapR, minFilter, magFilter, maxAniso,
            minLOD, maxLOD, isComparison, compareFunc, reductionMode, applyAniso, anisoLimit);

        if (applyBorder)
        {
#ifndef GL_TEXTURE_BORDER_COLOR_EXT
#define GL_TEXTURE_BORDER_COLOR_EXT 0x1004
#endif
            auto lambdaBorder = [this](const GLES3SamplerStatePtr &glState,
                GLfloat b0, GLfloat b1, GLfloat b2, GLfloat b3)
            {
                GLfloat bc[4] = { b0, b1, b2, b3 };
                glSamplerParameterfv(glState->GLSampler, GL_TEXTURE_BORDER_COLOR_EXT, bc);
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createSamplerState(border)");
                return T3D_OK;
            };

            ENQUEUE_UNIQUE_COMMAND(lambdaBorder, glState,
                borderColor[0], borderColor[1], borderColor[2], borderColor[3]);
        }

        if (T3D_FAILED(ret))
        {
            glState = nullptr;
        }

        return glState;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setBlendState(BlendState *state)
    {
        if (state == nullptr || state->getRHIState() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "setBlendState : blend state has no GL object !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_GLES3RENDERER, "setBlendState",
            state->getStateDesc(), mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        GLES3BlendState *glState = static_cast<GLES3BlendState*>(state->getRHIState().get());
        const auto &d = glState->data;

        auto lambda = [this](GLES3BlendStateData d)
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

                if (d.independentBlend && supportsIndexedBlend())
                {
                    for (uint32_t i = 0; i < BlendDesc::kMaxRenderTarget; ++i)
                    {
                        const auto &rt = d.targets[i];
                        if (rt.enabled)
                        {
                            glEnablei(GL_BLEND, i);
                            glBlendFuncSeparatei(i, rt.srcRGB, rt.dstRGB, rt.srcAlpha, rt.dstAlpha);
                            glBlendEquationSeparatei(i, rt.opRGB, rt.opAlpha);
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
                    if (d.independentBlend)
                    {
                        static bool sIndexedBlendWarned = false;
                        if (!sIndexedBlendWarned)
                        {
                            T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER,
                                "Independent blend requires GLES 3.2, falling back to RT0");
                            sIndexedBlendWarned = true;
                        }
                    }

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

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::setBlendState");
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

    TResult GLES3Context::setBlendConstant(const ColorRGBA &color)
    {
        auto lambda = [this](const ColorRGBA &color)
        {
            glBlendColor(color.red(), color.green(), color.blue(), color.alpha());
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::setBlendConstant");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, color);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setDepthStencilState(DepthStencilState *state)
    {
        GLES3DepthStencilState *glState = static_cast<GLES3DepthStencilState*>(state->getRHIState().get());
        const auto &d = glState->data;

        auto lambda = [this](GLES3DepthStencilStateData d)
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

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::setDepthStencilState");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, d);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setRasterizerState(RasterizerState *state)
    {
        GLES3RasterizerState *glState = static_cast<GLES3RasterizerState*>(state->getRHIState().get());
        const auto &d = glState->data;
        bool projFlipped = mProjectionFlipped;

        auto lambda = [this](GLES3RasterizerStateData d, bool projFlipped)
        {
            TResult ret = T3D_OK;

            do
            {
                // GLES3 has no glPolygonMode — always fill mode.
                // GLES3 has no GL_DEPTH_CLAMP.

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

                if (d.depthBias != 0.0f || d.slopeScaledDepthBias != 0.0f)
                {
                    glEnable(GL_POLYGON_OFFSET_FILL);
                    glPolygonOffset(d.slopeScaledDepthBias, d.depthBias);
                }
                else
                {
                    glDisable(GL_POLYGON_OFFSET_FILL);
                }

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::setRasterizerState");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, d, projFlipped);
    }

    //--------------------------------------------------------------------------

    RHIVertexDeclarationPtr GLES3Context::createVertexDeclaration(VertexDeclaration *decl)
    {
        GLES3VertexDeclarationPtr glDecl = GLES3VertexDeclaration::create();

        auto lambda = [this](const GLES3VertexDeclarationPtr &glDecl)
        {
            TResult ret = T3D_OK;

            do
            {
                glGenVertexArrays(1, &glDecl->GLVAO);
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createVertexDeclaration");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glDecl);
        if (T3D_FAILED(ret)) { glDecl = nullptr; }
        return glDecl;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setVertexDeclaration(VertexDeclaration *decl)
    {
        GLES3VertexDeclarationPtr glDecl = static_cast<GLES3VertexDeclaration*>(decl->getRHIResource().get());
        mPendingVertexDecl = decl;

        auto lambda = [this](const GLES3VertexDeclarationPtr &glDecl)
        {
            TResult ret = T3D_OK;

            do
            {
                GLuint vao = glDecl->GLVAO;
                mCurrentVAO = vao;
                glBindVertexArray(vao);
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::setVertexDeclaration");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, glDecl);
    }

    //--------------------------------------------------------------------------

    RHIVertexBufferPtr GLES3Context::createVertexBuffer(VertexBuffer *buffer)
    {
        GLES3VertexBufferPtr glBuffer = GLES3VertexBuffer::create();

        GLenum usage = GLES3Mapping::getBufferUsage(buffer->getUsage(), buffer->getGPUAccess());

        auto lambda = [this](const GLES3VertexBufferPtr &glBuffer, const VertexBufferPtr &buffer, GLenum usage)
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
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createVertexBuffer");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, VertexBufferPtr(buffer), usage);
        if (T3D_FAILED(ret)) { glBuffer = nullptr; }
        return glBuffer;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setVertexBuffers(uint32_t startSlot, const VertexBuffers &buffers, const VertexStrides &strides, const VertexOffsets &offsets)
    {
        VertexDeclarationPtr pendingDecl = std::move(mPendingVertexDecl);

        auto lambda = [this](uint32_t startSlot, const VertexBuffers &buffers, const VertexStrides &strides, const VertexOffsets &offsets, const VertexDeclarationPtr &pendingDecl)
        {
            TResult ret = T3D_OK;

            do
            {
                for (uint32_t i = 0; i < buffers.size(); ++i)
                {
                    GLES3VertexBuffer *glVB = static_cast<GLES3VertexBuffer*>(buffers[i]->getRHIResource().get());
                    glBindBuffer(GL_ARRAY_BUFFER, glVB->GLBuffer);

                    if (pendingDecl != nullptr)
                    {
                        for (uint32_t j = 0; j < pendingDecl->getAttributeCount(); ++j)
                        {
                            const VertexAttribute &attrib = pendingDecl->getAttributes()[j];
                            if (attrib.getSlot() != startSlot + i)
                                continue;

                            GLint size = GLES3Mapping::getVertexAttribSize(attrib.getType());
                            GLenum type = GLES3Mapping::getVertexAttribType(attrib.getType());
                            GLboolean normalized = GLES3Mapping::getVertexAttribNormalized(attrib.getType());

                            glEnableVertexAttribArray(j);
                            if (GLES3Mapping::isIntegerAttrib(attrib.getType()))
                            {
                                glVertexAttribIPointer(j, size, type,
                                    (GLsizei)strides[i],
                                    reinterpret_cast<const void*>((uintptr_t)attrib.getOffset()));
                            }
                            else
                            {
                                glVertexAttribPointer(j, size, type, normalized,
                                    (GLsizei)strides[i],
                                    reinterpret_cast<const void*>((uintptr_t)attrib.getOffset()));
                            }

                            if (attrib.getInputRate() == VertexAttribute::InputRate::kPerInstance)
                            {
                                const uint32_t stepRate = attrib.getInstanceStepRate();
                                glVertexAttribDivisor(j, (GLuint)(stepRate > 0 ? stepRate : 1));
                            }
                            else
                            {
                                glVertexAttribDivisor(j, 0);
                            }
                        }
                    }
                }

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::setVertexBuffers");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, startSlot, buffers, strides, offsets, pendingDecl);
    }

    //--------------------------------------------------------------------------

    RHIIndexBufferPtr GLES3Context::createIndexBuffer(IndexBuffer *buffer)
    {
        GLES3IndexBufferPtr glBuffer = GLES3IndexBuffer::create();

        GLenum usage = GLES3Mapping::getBufferUsage(buffer->getUsage(), buffer->getGPUAccess());

        auto lambda = [this](const GLES3IndexBufferPtr &glBuffer, const IndexBufferPtr &buffer, GLenum usage)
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
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createIndexBuffer");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, IndexBufferPtr(buffer), usage);
        if (T3D_FAILED(ret)) { glBuffer = nullptr; }
        return glBuffer;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setIndexBuffer(IndexBuffer *buffer)
    {
        if (buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            auto lambda = [this]()
            {
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::setIndexBuffer(null)");
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda);
        }

        GLES3IndexBufferPtr glIB = static_cast<GLES3IndexBuffer*>(buffer->getRHIResource().get());
        const GLenum indexType = GLES3Mapping::get(buffer->getIndexType());
        const uint32_t indexSize = (buffer->getIndexType() == IndexType::E_IT_16BITS) ? 2 : 4;

        auto lambda = [this](const GLES3IndexBufferPtr &glIB, GLenum indexType, uint32_t indexSize)
        {
            TResult ret = T3D_OK;

            do
            {
                // mIndexType/mIndexSize 必须在 RHI 线程随命令流顺序更新，
                // 否则主线程提前改写会与正在执行的同帧/上一帧 draw 发生数据竞态（如 16-bit 场景与 32-bit UI 混用）。
                mIndexType = indexType;
                mIndexSize = indexSize;
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, glIB->GLBuffer);
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::setIndexBuffer");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, glIB, indexType, indexSize);
    }

    //--------------------------------------------------------------------------

    RHIConstantBufferPtr GLES3Context::createConstantBuffer(ConstantBuffer *buffer)
    {
        GLES3ConstantBufferPtr glBuffer = GLES3ConstantBuffer::create();

        GLenum usage = GLES3Mapping::getBufferUsage(buffer->getUsage(), buffer->getGPUAccess());

        auto lambda = [this](const GLES3ConstantBufferPtr &glBuffer, const ConstantBufferPtr &buffer, GLenum usage)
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
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createConstantBuffer");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, ConstantBufferPtr(buffer), usage);
        if (T3D_FAILED(ret)) { glBuffer = nullptr; }
        return glBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer1DPtr GLES3Context::createPixelBuffer1D(PixelBuffer1D *buffer)
    {
        if (!mCapabilities.checkCompressedTextureFormat(LOG_TAG_GLES3RENDERER, "createPixelBuffer1D",
            buffer->getDescriptor().format, 1, buffer->getDescriptor().width, 1, 1,
            (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        const PixelBuffer1DDesc srcDesc = buffer->getDescriptor();
        GLES3PixelBuffer1DPtr glBuffer = GLES3PixelBuffer1D::create();

        auto lambda = [this](const GLES3PixelBuffer1DPtr &glBuffer, const PixelBuffer1DPtr &buffer, const PixelBuffer1DDesc &desc)
        {
            TResult ret = T3D_OK;

            do
            {
                const uint8_t *uploadData = buffer->getBuffer().Data;
                uint8_t *convertedData = nullptr;

                if (GLES3Mapping::isBGRAFormat(desc.format)
                    && uploadData != nullptr)
                {
                    size_t dataSize = buffer->getBuffer().DataSize;
                    convertedData = new uint8_t[dataSize];
                    memcpy(convertedData, uploadData, dataSize);
                    uint32_t bpp = (desc.format == PixelFormat::E_PF_B8G8R8) ? 3 : 4;
                    for (size_t i = 0; i + 2 < dataSize; i += bpp)
                        std::swap(convertedData[i], convertedData[i + 2]);
                    uploadData = convertedData;
                }

                // GLES3 has no GL_TEXTURE_1D — simulate with height=1 2D texture
                const GLenum internalFmt = GLES3Mapping::getInternalFormat(desc.format);
                const GLenum pixelFmt = GLES3Mapping::get(desc.format);
                const GLenum pixelType = GLES3Mapping::getPixelType(desc.format);
                glBuffer->GLInternalFormat = internalFmt;

                glGenTextures(1, &glBuffer->GLTexture);
                glBindTexture(GL_TEXTURE_2D, glBuffer->GLTexture);
                if ((buffer->getGPUAccess() & kGPUUnorderedAccess) != 0)
                {
                    glTexStorage2D(GL_TEXTURE_2D, 1, internalFmt, desc.width, 1);
                    if (uploadData != nullptr)
                    {
                        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, desc.width, 1,
                            pixelFmt, pixelType, uploadData);
                    }
                }
                else
                {
                    glTexImage2D(GL_TEXTURE_2D, 0, internalFmt,
                        desc.width, 1, 0, pixelFmt, pixelType, uploadData);
                }
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                applyIntegerFormatFilter(GL_TEXTURE_2D, desc.format);
                glBindTexture(GL_TEXTURE_2D, 0);

                delete[] convertedData;

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createPixelBuffer1D");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, PixelBuffer1DPtr(buffer), srcDesc);
        if (T3D_FAILED(ret)) { glBuffer = nullptr; }
        return glBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer2DPtr GLES3Context::createPixelBuffer2D(PixelBuffer2D *buffer)
    {
        if (!mCapabilities.checkCompressedTextureFormat(LOG_TAG_GLES3RENDERER, "createPixelBuffer2D",
            buffer->getDescriptor().format, 2, buffer->getDescriptor().width, buffer->getDescriptor().height,
            buffer->getDescriptor().sampleDesc.Count, (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        const PixelBuffer2DDesc srcDesc = buffer->getDescriptor();
        GLES3PixelBuffer2DPtr glBuffer = GLES3PixelBuffer2D::create();

        auto lambda = [this](const GLES3PixelBuffer2DPtr &glBuffer, const PixelBuffer2DPtr &buffer, const PixelBuffer2DDesc &desc)
        {
            TResult ret = T3D_OK;

            do
            {
                const uint8_t *uploadData = buffer->getBuffer().Data;
                uint8_t *convertedData = nullptr;

                if (GLES3Mapping::isBGRAFormat(desc.format)
                    && uploadData != nullptr)
                {
                    size_t dataSize = buffer->getBuffer().DataSize;
                    convertedData = new uint8_t[dataSize];
                    memcpy(convertedData, uploadData, dataSize);
                    uint32_t bpp = (desc.format == PixelFormat::E_PF_B8G8R8) ? 3 : 4;
                    for (size_t i = 0; i + 2 < dataSize; i += bpp)
                        std::swap(convertedData[i], convertedData[i + 2]);
                    uploadData = convertedData;
                }

                glGenTextures(1, &glBuffer->GLTexture);
                glBindTexture(GL_TEXTURE_2D, glBuffer->GLTexture);

                const uint32_t mipLevels = std::max<uint32_t>(1, desc.mipmaps);
                const uint32_t bpp = Image::getBPP(desc.format) / 8;
                const GLenum internalFmt = GLES3Mapping::getInternalFormat(desc.format);
                const GLenum pixelFmt = GLES3Mapping::get(desc.format);
                const GLenum pixelType = GLES3Mapping::getPixelType(desc.format);
                glBuffer->GLInternalFormat = internalFmt;

                const size_t totalSize = buffer->getBuffer().DataSize;
                size_t offset = 0;

                if ((buffer->getGPUAccess() & kGPUUnorderedAccess) != 0)
                {
                    glTexStorage2D(GL_TEXTURE_2D, mipLevels, internalFmt, desc.width, desc.height);
                    if (uploadData != nullptr && bpp > 0)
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
                            glTexSubImage2D(GL_TEXTURE_2D, level, 0, 0,
                                mipW, mipH, pixelFmt, pixelType, uploadData + offset);
                            offset += levelSize;
                        }
                    }
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                        mipLevels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
                }
                else if (uploadData != nullptr && bpp > 0)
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
                            uploadData + offset);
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
                    glTexImage2D(GL_TEXTURE_2D, 0, internalFmt,
                        desc.width, desc.height, 0, pixelFmt, pixelType,
                        uploadData);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                }

                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                applyIntegerFormatFilter(GL_TEXTURE_2D, desc.format);
                glBindTexture(GL_TEXTURE_2D, 0);

                delete[] convertedData;

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createPixelBuffer2D");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, PixelBuffer2DPtr(buffer), srcDesc);
        if (T3D_FAILED(ret)) { glBuffer = nullptr; }
        return glBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBuffer3DPtr GLES3Context::createPixelBuffer3D(PixelBuffer3D *buffer)
    {
        if (!mCapabilities.checkCompressedTextureFormat(LOG_TAG_GLES3RENDERER, "createPixelBuffer3D",
            buffer->getDescriptor().format, 3, buffer->getDescriptor().width, buffer->getDescriptor().height, 1,
            (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        const PixelBuffer3DDesc srcDesc = buffer->getDescriptor();
        GLES3PixelBuffer3DPtr glBuffer = GLES3PixelBuffer3D::create();

        auto lambda = [this](const GLES3PixelBuffer3DPtr &glBuffer, const PixelBuffer3DPtr &buffer, const PixelBuffer3DDesc &desc)
        {
            TResult ret = T3D_OK;

            do
            {
                const GLenum internalFmt = GLES3Mapping::getInternalFormat(desc.format);
                const GLenum pixelFmt = GLES3Mapping::get(desc.format);
                const GLenum pixelType = GLES3Mapping::getPixelType(desc.format);
                glBuffer->GLInternalFormat = internalFmt;

                glGenTextures(1, &glBuffer->GLTexture);
                glBindTexture(GL_TEXTURE_3D, glBuffer->GLTexture);
                if ((buffer->getGPUAccess() & kGPUUnorderedAccess) != 0)
                {
                    glTexStorage3D(GL_TEXTURE_3D, 1, internalFmt, desc.width, desc.height, desc.depth);
                    if (buffer->getBuffer().Data != nullptr)
                    {
                        glTexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, 0,
                            desc.width, desc.height, desc.depth,
                            pixelFmt, pixelType, buffer->getBuffer().Data);
                    }
                }
                else
                {
                    glTexImage3D(GL_TEXTURE_3D, 0, internalFmt,
                        desc.width, desc.height, desc.depth, 0,
                        pixelFmt, pixelType, buffer->getBuffer().Data);
                }
                glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                applyIntegerFormatFilter(GL_TEXTURE_3D, desc.format);
                glBindTexture(GL_TEXTURE_3D, 0);

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createPixelBuffer3D");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, PixelBuffer3DPtr(buffer), srcDesc);
        if (T3D_FAILED(ret)) { glBuffer = nullptr; }
        return glBuffer;
    }

    //--------------------------------------------------------------------------

    RHIPixelBufferCubemapPtr GLES3Context::createPixelBufferCubemap(PixelBufferCubemap *buffer)
    {
        if (!mCapabilities.checkCompressedTextureFormat(LOG_TAG_GLES3RENDERER, "createPixelBufferCubemap",
            buffer->getDescriptor().format, 2, buffer->getDescriptor().width, buffer->getDescriptor().height, 1,
            (buffer->getGPUAccess() & kGPUUnorderedAccess) != 0))
        {
            return nullptr;
        }

        const PixelBuffer2DDesc srcDesc = buffer->getDescriptor();
        GLES3PixelBufferCubemapPtr glBuffer = GLES3PixelBufferCubemap::create();

        auto lambda = [this](const GLES3PixelBufferCubemapPtr &glBuffer, const PixelBufferCubemapPtr &buffer, const PixelBuffer2DDesc &desc)
        {
            TResult ret = T3D_OK;

            do
            {
                const uint8_t *uploadData = buffer->getBuffer().Data;
                uint8_t *convertedData = nullptr;

                if (GLES3Mapping::isBGRAFormat(desc.format)
                    && uploadData != nullptr)
                {
                    size_t dataSize = buffer->getBuffer().DataSize;
                    convertedData = new uint8_t[dataSize];
                    memcpy(convertedData, uploadData, dataSize);
                    uint32_t bpp = (desc.format == PixelFormat::E_PF_B8G8R8) ? 3 : 4;
                    for (size_t i = 0; i + 2 < dataSize; i += bpp)
                        std::swap(convertedData[i], convertedData[i + 2]);
                    uploadData = convertedData;
                }

                const size_t bpp = Image::getBPP(desc.format) / 8;
                const size_t faceSize = (size_t)desc.width * desc.height * bpp;

                glGenTextures(1, &glBuffer->GLTexture);
                glBindTexture(GL_TEXTURE_CUBE_MAP, glBuffer->GLTexture);

                for (uint32_t face = 0; face < PixelBufferCubemap::FACE_COUNT; ++face)
                {
                    glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0,
                        GLES3Mapping::getInternalFormat(desc.format),
                        desc.width, desc.height, 0,
                        GLES3Mapping::get(desc.format),
                        GLES3Mapping::getPixelType(desc.format),
                        uploadData != nullptr ? uploadData + face * faceSize : nullptr);
                }

                glGenerateMipmap(GL_TEXTURE_CUBE_MAP);

                glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
                applyIntegerFormatFilter(GL_TEXTURE_CUBE_MAP, desc.format);
                glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

                delete[] convertedData;

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createPixelBufferCubemap");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, PixelBufferCubemapPtr(buffer), srcDesc);
        if (T3D_FAILED(ret)) { glBuffer = nullptr; }
        return glBuffer;
    }

    //--------------------------------------------------------------------------
    // Vertex Shader
    //--------------------------------------------------------------------------

    RHIShaderPtr GLES3Context::createVertexShader(ShaderVariant *shader)
    {
        GLES3VertexShaderPtr glShader = GLES3VertexShader::create();

        size_t bytecodeLength = 0;
        const char *bytecode = shader->getBytesCode(bytecodeLength);

        String shaderSource(bytecode, bytecodeLength);

        auto lambda = [this](const GLES3VertexShaderPtr &glShader, String shaderSource)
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
                        T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "Vertex shader compile error: %s", log.data());
                    }
                    GL_SAFE_DELETE_SHADER(glShader->GLShaderHandle);
                    ret = T3D_ERR_GLES3_COMPILE_SHADER;
                    break;
                }

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createVertexShader");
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

        GLES3Shader *glShader = static_cast<GLES3Shader*>(variant->getRHIShader());
        return (glShader != nullptr) ? glShader->GLShaderHandle : 0;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setVertexShader(ShaderVariant *shader)
    {
        return attachGraphicsShader(shader, mCurrentVSVariant);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setVSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return stageConstantBuffers(buffers, ranges, "setVSConstantBuffers");
    }

    TResult GLES3Context::setVSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return bindPixelBuffers(startSlot, buffers);
    }

    TResult GLES3Context::setVSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return bindSamplers(startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    // Pixel Shader
    //--------------------------------------------------------------------------

    RHIShaderPtr GLES3Context::createPixelShader(ShaderVariant *shader)
    {
        GLES3PixelShaderPtr glShader = GLES3PixelShader::create();

        size_t bytecodeLength = 0;
        const char *bytecode = shader->getBytesCode(bytecodeLength);

        String shaderSource(bytecode, bytecodeLength);

        auto lambda = [this](const GLES3PixelShaderPtr &glShader, String shaderSource)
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
                        T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "Pixel shader compile error: %s", log.data());
                    }
                    GL_SAFE_DELETE_SHADER(glShader->GLShaderHandle);
                    ret = T3D_ERR_GLES3_COMPILE_SHADER;
                    break;
                }

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createPixelShader");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glShader, shaderSource);
        if (T3D_FAILED(ret)) { return nullptr; }
        return glShader;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setPixelShader(ShaderVariant *shader)
    {
        return attachGraphicsShader(shader, mCurrentPSVariant);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setPSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return stageConstantBuffers(buffers, ranges, "setPSConstantBuffers");
    }

    TResult GLES3Context::setPSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return bindPixelBuffers(startSlot, buffers);
    }

    TResult GLES3Context::setPSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return bindSamplers(startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    // Hull Shader (GLES 3.2 / GL_EXT_tessellation_shader)
    //--------------------------------------------------------------------------

    RHIShaderPtr GLES3Context::createHullShader(ShaderVariant *shader)
    {
        if (!supportsTessellation())
        {
            static bool sWarned = false;
            if (!sWarned)
            {
                T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER, "Hull shader requires GLES 3.2 or GL_EXT_tessellation_shader");
                sWarned = true;
            }
            return nullptr;
        }

        GLES3HullShaderPtr glShader = GLES3HullShader::create();

        size_t bytecodeLength = 0;
        const char *bytecode = shader->getBytesCode(bytecodeLength);
        String shaderSource(bytecode, bytecodeLength);

        auto lambda = [this](const GLES3HullShaderPtr &glShader, String shaderSource)
        {
            return compileGLSLShader(GL_TESS_CONTROL_SHADER, shaderSource, glShader->GLShaderHandle, "Hull");
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glShader, shaderSource);
        if (T3D_FAILED(ret)) { return nullptr; }
        return glShader;
    }

    TResult GLES3Context::setHullShader(ShaderVariant *shader)
    {
        if (!supportsTessellation())
        {
            static bool sWarned = false;
            if (!sWarned)
            {
                T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER, "setHullShader is not supported on this device");
                sWarned = true;
            }
            return T3D_ERR_NOT_IMPLEMENT;
        }
        return attachGraphicsShader(shader, mCurrentHSVariant);
    }

    TResult GLES3Context::setHSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        if (!supportsTessellation())
        {
            static bool sWarned = false;
            if (!sWarned)
            {
                T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER, "setHSConstantBuffers is not supported on this device");
                sWarned = true;
            }
            return T3D_ERR_NOT_IMPLEMENT;
        }
        return stageConstantBuffers(buffers, ranges, "setHSConstantBuffers");
    }

    TResult GLES3Context::setHSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        if (!supportsTessellation())
        {
            static bool sWarned = false;
            if (!sWarned)
            {
                T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER, "setHSPixelBuffers is not supported on this device");
                sWarned = true;
            }
            return T3D_ERR_NOT_IMPLEMENT;
        }
        return bindPixelBuffers(startSlot, buffers);
    }

    TResult GLES3Context::setHSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        if (!supportsTessellation())
        {
            static bool sWarned = false;
            if (!sWarned)
            {
                T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER, "setHSSamplers is not supported on this device");
                sWarned = true;
            }
            return T3D_ERR_NOT_IMPLEMENT;
        }
        return bindSamplers(startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    // Domain Shader (GLES 3.2 / GL_EXT_tessellation_shader)
    //--------------------------------------------------------------------------

    RHIShaderPtr GLES3Context::createDomainShader(ShaderVariant *shader)
    {
        if (!supportsTessellation())
        {
            static bool sWarned = false;
            if (!sWarned)
            {
                T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER, "Domain shader requires GLES 3.2 or GL_EXT_tessellation_shader");
                sWarned = true;
            }
            return nullptr;
        }

        GLES3DomainShaderPtr glShader = GLES3DomainShader::create();

        size_t bytecodeLength = 0;
        const char *bytecode = shader->getBytesCode(bytecodeLength);
        String shaderSource(bytecode, bytecodeLength);

        auto lambda = [this](const GLES3DomainShaderPtr &glShader, String shaderSource)
        {
            return compileGLSLShader(GL_TESS_EVALUATION_SHADER, shaderSource, glShader->GLShaderHandle, "Domain");
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glShader, shaderSource);
        if (T3D_FAILED(ret)) { return nullptr; }
        return glShader;
    }

    TResult GLES3Context::setDomainShader(ShaderVariant *shader)
    {
        if (!supportsTessellation())
        {
            static bool sWarned = false;
            if (!sWarned)
            {
                T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER, "setDomainShader is not supported on this device");
                sWarned = true;
            }
            return T3D_ERR_NOT_IMPLEMENT;
        }
        return attachGraphicsShader(shader, mCurrentDSVariant);
    }

    TResult GLES3Context::setDSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        if (!supportsTessellation())
        {
            static bool sWarned = false;
            if (!sWarned)
            {
                T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER, "setDSConstantBuffers is not supported on this device");
                sWarned = true;
            }
            return T3D_ERR_NOT_IMPLEMENT;
        }
        return stageConstantBuffers(buffers, ranges, "setDSConstantBuffers");
    }

    TResult GLES3Context::setDSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        if (!supportsTessellation())
        {
            static bool sWarned = false;
            if (!sWarned)
            {
                T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER, "setDSPixelBuffers is not supported on this device");
                sWarned = true;
            }
            return T3D_ERR_NOT_IMPLEMENT;
        }
        return bindPixelBuffers(startSlot, buffers);
    }

    TResult GLES3Context::setDSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        if (!supportsTessellation())
        {
            static bool sWarned = false;
            if (!sWarned)
            {
                T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER, "setDSSamplers is not supported on this device");
                sWarned = true;
            }
            return T3D_ERR_NOT_IMPLEMENT;
        }
        return bindSamplers(startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    // Geometry Shader (requires GLES 3.2)
    //--------------------------------------------------------------------------

    RHIShaderPtr GLES3Context::createGeometryShader(ShaderVariant *shader)
    {
        if (mGLESMinor < 2)
        {
            T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER, "Geometry shader requires GLES 3.2, current: 3.%d", mGLESMinor);
            return nullptr;
        }

        GLES3GeometryShaderPtr glShader = GLES3GeometryShader::create();

        size_t bytecodeLength = 0;
        const char *bytecode = shader->getBytesCode(bytecodeLength);

        String shaderSource(bytecode, bytecodeLength);

        auto lambda = [this](const GLES3GeometryShaderPtr &glShader, String shaderSource)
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
                        T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "Geometry shader compile error: %s", log.data());
                    }
                    GL_SAFE_DELETE_SHADER(glShader->GLShaderHandle);
                    ret = T3D_ERR_GLES3_COMPILE_SHADER;
                    break;
                }

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createGeometryShader");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glShader, shaderSource);
        if (T3D_FAILED(ret)) { return nullptr; }
        return glShader;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setGeometryShader(ShaderVariant *shader)
    {
        if (mGLESMinor < 2)
        {
            static bool sWarned = false;
            if (!sWarned)
            {
                T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER, "Geometry shader requires GLES 3.2, current: 3.%d", mGLESMinor);
                sWarned = true;
            }
            return T3D_ERR_NOT_IMPLEMENT;
        }

        return attachGraphicsShader(shader, mCurrentGSVariant);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setGSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return stageConstantBuffers(buffers, ranges, "setGSConstantBuffers");
    }

    TResult GLES3Context::setGSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return bindPixelBuffers(startSlot, buffers);
    }

    TResult GLES3Context::setGSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return bindSamplers(startSlot, samplers);
    }

    //--------------------------------------------------------------------------
    // Compute Shader (requires GLES 3.1)
    //--------------------------------------------------------------------------

    RHIShaderPtr GLES3Context::createComputeShader(ShaderVariant *shader)
    {
        if (!mCapabilities.supportsCompute)
        {
            T3D_RHI_UNSUPPORTED_PTR(supportsCompute);
        }

        GLES3ComputeShaderPtr glShader = GLES3ComputeShader::create();

        size_t bytecodeLength = 0;
        const char *bytecode = shader->getBytesCode(bytecodeLength);

        String shaderSource(bytecode, bytecodeLength);

        auto lambda = [this](const GLES3ComputeShaderPtr &glShader, String shaderSource)
        {
            TResult ret = T3D_OK;

            do
            {
                const char *src = shaderSource.c_str();
                GLint len = static_cast<GLint>(shaderSource.size());

                glShader->GLShaderHandle = glCreateShader(GL_COMPUTE_SHADER);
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
                        T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "Compute shader compile error: %s", log.data());
                    }
                    GL_SAFE_DELETE_SHADER(glShader->GLShaderHandle);
                    ret = T3D_ERR_GLES3_COMPILE_SHADER;
                    break;
                }

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createComputeShader");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glShader, shaderSource);
        if (T3D_FAILED(ret)) { return nullptr; }
        return glShader;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setComputeShader(ShaderVariant *shader)
    {
        if (!mCapabilities.supportsCompute)
        {
            T3D_RHI_UNSUPPORTED(supportsCompute);
        }

        if (shader == nullptr)
        {
            auto lambda = [this]()
            {
                mCurrentCSVariant = nullptr;
                if (mCurrentComputeProgram != 0)
                {
                    glUseProgram(0);
                    GL_SAFE_DELETE_PROGRAM(mCurrentComputeProgram);
                }
                mComputeProgramDirty = false;
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda);
        }

        auto lambda = [this](const ShaderVariantPtr &variant) -> TResult
        {
            TResult ret = T3D_OK;

            do
            {
                mCurrentCSVariant = variant;

                const GLuint shaderHandle = getGLShaderHandle(variant.get());
                if (shaderHandle == 0)
                {
                    T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "setComputeShader : shader has no RHI object !");
                    ret = T3D_ERR_INVALID_POINTER;
                    break;
                }

                if (mCurrentComputeProgram != 0)
                {
                    GL_SAFE_DELETE_PROGRAM(mCurrentComputeProgram);
                }
                mCurrentComputeProgram = glCreateProgram();
                glAttachShader(mCurrentComputeProgram, shaderHandle);
                mComputeProgramDirty = true;
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::setComputeShader");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, ShaderVariantPtr(shader));
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setCSConstantBuffers(uint32_t startSlot, const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
    {
        return stageConstantBuffers(buffers, ranges, "setCSConstantBuffers");
    }

    TResult GLES3Context::setCSPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers, const TextureSubresources &subresources)
    {
        return bindPixelBuffers(startSlot, buffers);
    }

    TResult GLES3Context::setCSSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        return bindSamplers(startSlot, samplers);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::compileShader(ShaderVariant *shader)
    {
        return GLES3ContextBase::compileShader(shader);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::reflectShaderAllBindings(ShaderVariant *shader, ShaderConstantParams &constantParams, ShaderSamplerParams &samplerParams)
    {
        return GLES3ContextBase::reflectShaderAllBindings(shader, constantParams, samplerParams);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::reflectSamplerBindings(ShaderVariant *shader, ShaderSamplerParams &samplerParams)
    {
        return GLES3ContextBase::reflectSamplerBindings(shader, samplerParams);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setPrimitiveType(PrimitiveType primitive)
    {
        GLenum glPrimitive = GLES3Mapping::get(primitive);

        auto lambda = [this](GLenum glPrimitive)
        {
            TResult ret = T3D_OK;

            do
            {
                mPrimitiveType = glPrimitive;
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, glPrimitive);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::ensureProgramLinked()
    {
        if (mCurrentProgram == 0 || !mProgramDirty)
            return T3D_OK;

        glLinkProgram(mCurrentProgram);

        GLint linked = 0;
        glGetProgramiv(mCurrentProgram, GL_LINK_STATUS, &linked);
        if (!linked)
        {
            GLint logLen = 0;
            glGetProgramiv(mCurrentProgram, GL_INFO_LOG_LENGTH, &logLen);
            if (logLen > 0)
            {
                TArray<char> log(logLen + 1, 0);
                glGetProgramInfoLog(mCurrentProgram, logLen, nullptr, log.data());
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "Program link error: %s", log.data());
            }
            return T3D_ERR_GLES3_LINK_PROGRAM;
        }

        glUseProgram(mCurrentProgram);
        bindPendingUniformBlocks(mCurrentProgram);
        setupSamplerBindings(mCurrentProgram);
        mProgramDirty = false;

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::render(uint32_t indexCount, uint32_t startIndex, uint32_t baseVertex)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_GLES3RENDERER, "render",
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

                GLint boundEBO = 0;
                glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &boundEBO);
                if (boundEBO == 0)
                {
                    T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::render(indexed): No EBO bound! Skipping draw to avoid crash.");
                    ret = T3D_ERR_GLES3_INVALID_USAGE;
                    break;
                }

                resolveBoundMSAATextures("render");
                if (baseVertex != 0 && (mGLESMinor >= 2 || GLES3Mapping::isBaseVertexExtSupported()))
                {
                    glDrawElementsBaseVertex(mPrimitiveType, indexCount, mIndexType, offset, baseVertex);
                }
                else
                {
                    glDrawElements(mPrimitiveType, indexCount, mIndexType, offset);
                }
                markBoundColorBuffersResolveDirty();

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::render(indexed)");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, indexCount, startIndex, baseVertex);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::render(uint32_t vertexCount, uint32_t startVertex)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_GLES3RENDERER, "render",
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

                resolveBoundMSAATextures("render");
                glDrawArrays(mPrimitiveType, startVertex, vertexCount);
                markBoundColorBuffersResolveDirty();

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::render(non-indexed)");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, vertexCount, startVertex);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::renderIndexedInstanced(uint32_t indexCount, uint32_t instanceCount,
        uint32_t startIndex, int32_t baseVertex, uint32_t startInstance)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_GLES3RENDERER, "renderIndexedInstanced",
            mCurrentBlendUsesDualSource, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (startInstance != 0)
        {
            // GLES3 无 base instance 支持，只能由上层改用偏移后的实例缓冲
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER,
                "GLES3 does not support non-zero startInstance (%u) !", startInstance);
            return T3D_ERR_NOT_IMPLEMENT;
        }

        auto lambda = [this](uint32_t indexCount, uint32_t instanceCount, uint32_t startIndex, int32_t baseVertex)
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
                    T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::renderIndexedInstanced(): No EBO bound! Skipping draw to avoid crash.");
                    ret = T3D_ERR_GLES3_INVALID_USAGE;
                    break;
                }

                resolveBoundMSAATextures("renderIndexedInstanced");
                if (baseVertex != 0 && (mGLESMinor >= 2 || GLES3Mapping::isBaseVertexExtSupported()))
                {
                    glDrawElementsInstancedBaseVertex(mPrimitiveType, indexCount, mIndexType,
                        offset, instanceCount, baseVertex);
                }
                else
                {
                    if (baseVertex != 0)
                    {
                        T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER,
                            "baseVertex (%d) requires GLES 3.2, ignored !", baseVertex);
                    }
                    glDrawElementsInstanced(mPrimitiveType, indexCount, mIndexType, offset, instanceCount);
                }
                markBoundColorBuffersResolveDirty();

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::renderIndexedInstanced");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, indexCount, instanceCount, startIndex, baseVertex);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::renderInstanced(uint32_t vertexCount, uint32_t instanceCount,
        uint32_t startVertex, uint32_t startInstance)
    {
        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_GLES3RENDERER, "renderInstanced",
            mCurrentBlendUsesDualSource, mCurrentRenderTarget.get()))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (startInstance != 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER,
                "GLES3 does not support non-zero startInstance (%u) !", startInstance);
            return T3D_ERR_NOT_IMPLEMENT;
        }

        auto lambda = [this](uint32_t vertexCount, uint32_t instanceCount, uint32_t startVertex)
        {
            TResult ret = T3D_OK;

            do
            {
                ret = ensureProgramLinked();
                if (T3D_FAILED(ret))
                    break;

                resolveBoundMSAATextures("renderInstanced");
                glDrawArraysInstanced(mPrimitiveType, startVertex, vertexCount, instanceCount);
                markBoundColorBuffersResolveDirty();

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::renderInstanced");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, vertexCount, instanceCount, startVertex);
    }

    //--------------------------------------------------------------------------

    RHIStructuredBufferPtr GLES3Context::createStructuredBuffer(StructuredBuffer *buffer)
    {
        if (!mCapabilities.supportsStructuredBuffer)
        {
            T3D_RHI_UNSUPPORTED_PTR(supportsStructuredBuffer);
        }

        if (buffer == nullptr)
        {
            return nullptr;
        }

        GLES3StructuredBufferPtr glBuffer = GLES3StructuredBuffer::create();
        const StructuredBufferDesc &desc = buffer->getDescriptor();
        const size_t byteWidth = buffer->getGPUSizeInBytes();
        const GLenum usage = GLES3Mapping::getBufferUsage(buffer->getUsage(), buffer->getGPUAccess());
        const bool hasCounter = desc.hasCounter || desc.isAppendConsume;

        glBuffer->ElementCount = desc.elementCount;
        glBuffer->ElementSize = desc.elementSize;
        glBuffer->HasCounter = hasCounter;

        auto lambda = [this](const GLES3StructuredBufferPtr &glBuffer, const StructuredBufferPtr &buffer,
            size_t byteWidth, GLenum usage, bool hasCounter)
        {
            TResult ret = T3D_OK;

            do
            {
                glGenBuffers(1, &glBuffer->GLBuffer);
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, glBuffer->GLBuffer);
                glBufferData(GL_SHADER_STORAGE_BUFFER, (GLsizeiptr)byteWidth,
                    buffer->getBuffer().Data, usage);
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

                if (hasCounter)
                {
                    uint32_t zero = 0;
                    glGenBuffers(1, &glBuffer->GLCounterBuffer);
                    glBindBuffer(GL_ATOMIC_COUNTER_BUFFER, glBuffer->GLCounterBuffer);
                    glBufferData(GL_ATOMIC_COUNTER_BUFFER, sizeof(uint32_t), &zero, GL_DYNAMIC_COPY);
                    glBindBuffer(GL_ATOMIC_COUNTER_BUFFER, 0);
                }

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createStructuredBuffer");
            } while (false);

            return ret;
        };

        TResult ret = ENQUEUE_UNIQUE_COMMAND(lambda, glBuffer, StructuredBufferPtr(buffer), byteWidth, usage, hasCounter);
        if (T3D_FAILED(ret))
        {
            return nullptr;
        }

        return glBuffer;
    }

    TResult GLES3Context::setVSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        if (!mCapabilities.supportsStructuredBuffer)
        {
            T3D_RHI_UNSUPPORTED(supportsStructuredBuffer);
        }

        if (mMaxVertexShaderStorageBlocks == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER,
                "setVSStructuredBuffers : GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS is 0 on this device");
            return T3D_ERR_GLES3_UNSUPPORTED_OPERATION;
        }

        return bindStructuredBuffers(startSlot, buffers);
    }

    TResult GLES3Context::setPSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        return bindStructuredBuffers(startSlot, buffers);
    }

    TResult GLES3Context::setCSStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        return bindStructuredBuffers(startSlot, buffers);
    }

    TResult GLES3Context::setCSUnorderedAccessBuffers(uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts, const TextureSubresources &subresources)
    {
        if (!mCapabilities.supportsUnorderedAccess)
        {
            T3D_RHI_UNSUPPORTED(supportsUnorderedAccess);
        }

        if (!initialCounts.empty() && initialCounts.size() != buffers.size())
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "setCSUnorderedAccessBuffers : initial count array "
                "size [%zu] does not match buffer count [%zu] !", initialCounts.size(), buffers.size());
            return T3D_ERR_INVALID_PARAM;
        }

        for (uint32_t i = 0; i < buffers.size(); ++i)
        {
            RenderBuffer *rb = buffers[i].get();
            if (rb == nullptr)
            {
                continue;
            }

            if ((rb->getGPUAccess() & kGPUUnorderedAccess) == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "setCSUnorderedAccessBuffers : resource at slot [%u] "
                    "was not created with kGPUUnorderedAccess !", startSlot + i);
                return T3D_ERR_INVALID_PARAM;
            }
        }

        return bindUnorderedAccessBuffers(false, startSlot, buffers, initialCounts);
    }

    TResult GLES3Context::setPSUnorderedAccessBuffers(uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts, const TextureSubresources &subresources)
    {
        if (!mCapabilities.supportsPixelShaderUnorderedAccess)
        {
            T3D_RHI_UNSUPPORTED(supportsPixelShaderUnorderedAccess);
        }

        if (!mCapabilities.checkPSUnorderedAccessBuffers(LOG_TAG_GLES3RENDERER, "setPSUnorderedAccessBuffers",
            mCurrentRenderTarget.get(), startSlot, buffers, initialCounts, subresources))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        return bindUnorderedAccessBuffers(true, startSlot, buffers, initialCounts);
    }

    TResult GLES3Context::bindUnorderedAccessBuffers(bool isPS, uint32_t startSlot, const UnorderedAccessBuffers &buffers,
        const UAVInitialCounts &initialCounts)
    {
        // SSBO、atomic counter 与 image 的绑定点都是全局的，PS 与 CS 用同一个槽号时后绑的覆盖先绑的
        auto lambda = [this, isPS](uint32_t startSlot, const UnorderedAccessBuffers &buffers, const UAVInitialCounts &initialCounts)
        {
            TResult ret = T3D_OK;
            TMap<uint32_t, GLuint> &images = isPS ? mBoundPSImages : mBoundCSImages;
            TMap<uint32_t, GLuint> &otherImages = isPS ? mBoundCSImages : mBoundPSImages;

            do
            {
                for (uint32_t i = 0; i < buffers.size(); ++i)
                {
                    const uint32_t slot = startSlot + i;
                    RenderBuffer *rb = buffers[i].get();

                    if (rb == nullptr || rb->getRHIResource() == nullptr)
                    {
                        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, slot, 0);
                        glBindBufferBase(GL_ATOMIC_COUNTER_BUFFER, slot, 0);
                        if (otherImages.count(slot) == 0)
                        {
                            glBindImageTexture(slot, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA8);
                        }
                        images.erase(slot);
                        continue;
                    }

                    GLuint imgTex = 0;
                    GLenum imgFmt = GL_RGBA8;
                    GLboolean imgLayered = GL_FALSE;
                    if (getGLImageInfo(rb, imgTex, imgFmt, imgLayered))
                    {
                        if (imgTex == 0)
                        {
                            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER,
                                "setCSUnorderedAccessBuffers : texture at slot [%u] is not valid for image load/store (MSAA not supported) !",
                                slot);
                            ret = T3D_ERR_INVALID_PARAM;
                            break;
                        }

                        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, slot, 0);
                        glBindBufferBase(GL_ATOMIC_COUNTER_BUFFER, slot, 0);
                        glBindImageTexture(slot, imgTex, 0, imgLayered, 0, GL_READ_WRITE, imgFmt);
                        otherImages.erase(slot);
                        images[slot] = imgTex;
                        continue;
                    }

                    GLuint ssbo = getGLBufferHandle(rb);
                    GLuint counter = 0;
                    bool hasCounter = false;

                    if (rb->getRHIResource()->getResourceType() == RHIResource::ResourceType::kStructuredBuffer)
                    {
                        GLES3StructuredBuffer *glSB = static_cast<GLES3StructuredBuffer*>(rb->getRHIResource().get());
                        counter = glSB->GLCounterBuffer;
                        hasCounter = glSB->HasCounter;
                    }

                    if (otherImages.count(slot) == 0)
                    {
                        glBindImageTexture(slot, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA8);
                    }
                    images.erase(slot);
                    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, slot, ssbo);

                    if (hasCounter && counter != 0)
                    {
                        glBindBufferBase(GL_ATOMIC_COUNTER_BUFFER, slot, counter);
                        if (!initialCounts.empty() && initialCounts[i] != kKeepUAVCounter)
                        {
                            uint32_t count = initialCounts[i];
                            glBindBuffer(GL_ATOMIC_COUNTER_BUFFER, counter);
                            glBufferSubData(GL_ATOMIC_COUNTER_BUFFER, 0, sizeof(uint32_t), &count);
                            glBindBuffer(GL_ATOMIC_COUNTER_BUFFER, 0);
                        }
                    }
                    else
                    {
                        glBindBufferBase(GL_ATOMIC_COUNTER_BUFFER, slot, 0);
                    }
                }

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, isPS ? "GLES3Context::setPSUnorderedAccessBuffers"
                    : "GLES3Context::setCSUnorderedAccessBuffers");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, startSlot, buffers, initialCounts);
    }

    TResult GLES3Context::dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ)
    {
        if (!mCapabilities.supportsCompute)
        {
            T3D_RHI_UNSUPPORTED(supportsCompute);
        }

        if (groupCountX == 0 || groupCountY == 0 || groupCountZ == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "dispatch : group count [%u, %u, %u] must not contain zero !",
                groupCountX, groupCountY, groupCountZ);
            return T3D_ERR_INVALID_PARAM;
        }

        const uint32_t *maxGroups = mCapabilities.maxDispatchGroupCount;
        if (groupCountX > maxGroups[0] || groupCountY > maxGroups[1] || groupCountZ > maxGroups[2])
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "dispatch : group count [%u, %u, %u] exceeds device "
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

            resolveBoundMSAATextures("dispatch");
            glDispatchCompute(groupCountX, groupCountY, groupCountZ);

            if (mCurrentProgram != 0)
            {
                glUseProgram(mCurrentProgram);
            }

            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::dispatch");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, groupCountX, groupCountY, groupCountZ);
    }

    TResult GLES3Context::dispatchIndirect(RenderBuffer *argsBuffer, size_t argsOffset)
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
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "dispatchIndirect : underlying GL buffer is not ready !");
                return T3D_ERR_INVALID_POINTER;
            }

            resolveBoundMSAATextures("dispatchIndirect");
            glBindBuffer(GL_DISPATCH_INDIRECT_BUFFER, glBuf);
            glDispatchComputeIndirect(argsOffset);
            glBindBuffer(GL_DISPATCH_INDIRECT_BUFFER, 0);

            if (mCurrentProgram != 0)
            {
                glUseProgram(mCurrentProgram);
            }

            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::dispatchIndirect");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(argsBuffer), (GLintptr)argsOffset);
    }

    TResult GLES3Context::uavBarrier(const UnorderedAccessBuffers &buffers)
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

                    for (auto it = mBoundCSImages.begin(); it != mBoundCSImages.end(); )
                    {
                        if (it->second == imgTex)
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

            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::uavBarrier");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, buffers);
    }

    //--------------------------------------------------------------------------

    namespace
    {
        bool selectGLESClearFormat(PixelFormat format, GLenum &outFormat, GLenum &outType)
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

        GLuint findGLESClearTexture(RenderBuffer *buffer)
        {
            RHIResource *resource = buffer->getRHIResource().get();
            switch (resource->getResourceType())
            {
            case RHIResource::ResourceType::kPixelBuffer1D:
                return static_cast<GLES3PixelBuffer1D *>(resource)->GLTexture;
            case RHIResource::ResourceType::kPixelBuffer2D:
                {
                    GLES3PixelBuffer2D *pb = static_cast<GLES3PixelBuffer2D *>(resource);
                    return (pb->GLMSAACount > 1) ? 0 : pb->GLTexture;
                }
            case RHIResource::ResourceType::kPixelBuffer3D:
                return static_cast<GLES3PixelBuffer3D *>(resource)->GLTexture;
            case RHIResource::ResourceType::kPixelBufferCubemap:
                return static_cast<GLES3PixelBufferCubemap *>(resource)->GLTexture;
            default:
                return 0;
            }
        }
    }

    TResult GLES3Context::clearUnorderedAccess(RenderBuffer *buffer, const uint32_t value[4])
    {
        if (!mCapabilities.supportsUnorderedAccess)
        {
            T3D_RHI_UNSUPPORTED(supportsUnorderedAccess);
        }
        if (value == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "clearUnorderedAccess : value is null !");
            return T3D_ERR_INVALID_PARAM;
        }

        UAVClearTarget target;
        if (!mCapabilities.checkClearUnorderedAccess(LOG_TAG_GLES3RENDERER, "clearUnorderedAccess", buffer, false, target))
        {
            return T3D_ERR_INVALID_PARAM;
        }
        if (!target.texture)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "clearUnorderedAccess : OpenGL ES has no glClearBufferData, buffer UAVs cannot be cleared !");
            return T3D_ERR_NOT_IMPLEMENT;
        }
        if (mGLClearTexImage == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "clearUnorderedAccess : glClearTexImage is not available (EXT_clear_texture) !");
            return T3D_ERR_NOT_IMPLEMENT;
        }

        const uint32_t v0 = value[0];
        const uint32_t v1 = value[1];
        const uint32_t v2 = value[2];
        const uint32_t v3 = value[3];
        auto lambda = [this, target, v0, v1, v2, v3](const RenderBufferPtr &resource)
        {
            const GLuint texture = findGLESClearTexture(resource.get());
            if (texture == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "clearUnorderedAccess : resource has no GL texture !");
                return T3D_ERR_INVALID_PARAM;
            }
            GLenum format = GL_NONE;
            GLenum type = GL_NONE;
            if (!selectGLESClearFormat(target.format, format, type))
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "clearUnorderedAccess : format %s has no GL clear layout !",
                    PixelFormatUtil::getName(target.format));
                return T3D_ERR_INVALID_PARAM;
            }
            const uint32_t values[4] = { v0, v1, v2, v3 };
            mGLClearTexImage(texture, 0, format, type, values);
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::clearUnorderedAccess");
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(buffer));
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::clearUnorderedAccess(RenderBuffer *buffer, const float value[4])
    {
        if (!mCapabilities.supportsUnorderedAccess)
        {
            T3D_RHI_UNSUPPORTED(supportsUnorderedAccess);
        }
        if (value == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "clearUnorderedAccess : value is null !");
            return T3D_ERR_INVALID_PARAM;
        }

        UAVClearTarget target;
        if (!mCapabilities.checkClearUnorderedAccess(LOG_TAG_GLES3RENDERER, "clearUnorderedAccess", buffer, true, target))
        {
            return T3D_ERR_INVALID_PARAM;
        }
        if (!target.texture)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "clearUnorderedAccess : OpenGL ES has no glClearBufferData, buffer UAVs cannot be cleared !");
            return T3D_ERR_NOT_IMPLEMENT;
        }
        if (mGLClearTexImage == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "clearUnorderedAccess : glClearTexImage is not available (EXT_clear_texture) !");
            return T3D_ERR_NOT_IMPLEMENT;
        }

        const float v0 = value[0];
        const float v1 = value[1];
        const float v2 = value[2];
        const float v3 = value[3];
        auto lambda = [this, target, v0, v1, v2, v3](const RenderBufferPtr &resource)
        {
            const GLuint texture = findGLESClearTexture(resource.get());
            if (texture == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "clearUnorderedAccess : resource has no GL texture !");
                return T3D_ERR_INVALID_PARAM;
            }
            GLenum format = GL_NONE;
            GLenum type = GL_NONE;
            if (!selectGLESClearFormat(target.format, format, type))
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "clearUnorderedAccess : format %s has no GL clear layout !",
                    PixelFormatUtil::getName(target.format));
                return T3D_ERR_INVALID_PARAM;
            }
            const float values[4] = { v0, v1, v2, v3 };
            mGLClearTexImage(texture, 0, format, type, values);
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::clearUnorderedAccess");
            return T3D_OK;
        };
        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(buffer));
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::copyStructureCount(RenderBuffer *dstBuffer, size_t dstOffset, RenderBuffer *srcBuffer)
    {
        if (!mCapabilities.supportsAppendConsumeBuffer)
        {
            T3D_RHI_UNSUPPORTED(supportsAppendConsumeBuffer);
        }

        if (dstBuffer == nullptr || srcBuffer == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "copyStructureCount : null buffer !");
            return T3D_ERR_INVALID_POINTER;
        }

        if ((dstOffset % 4) != 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "copyStructureCount : destination offset [%zu] must be a multiple of 4 !", dstOffset);
            return T3D_ERR_INVALID_PARAM;
        }

        if (dstOffset + sizeof(uint32_t) > dstBuffer->getGPUSizeInBytes())
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "copyStructureCount : offset [%zu] + 4 exceeds destination buffer size [%zu] !",
                dstOffset, dstBuffer->getGPUSizeInBytes());
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (srcBuffer->getType() != RenderResource::Type::kStructuredBuffer
            || !static_cast<StructuredBuffer*>(srcBuffer)->hasUAVCounter())
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "copyStructureCount : source must be a structured buffer with a hidden counter !");
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](const RenderBufferPtr &dstBuffer, GLintptr dstOffset, const RenderBufferPtr &srcBuffer) -> TResult
        {
            const GLuint dstBuf = getGLBufferHandle(dstBuffer.get());
            GLES3StructuredBuffer *glSrc = static_cast<GLES3StructuredBuffer*>(srcBuffer->getRHIResource().get());
            const GLuint srcCounter = (glSrc != nullptr) ? glSrc->GLCounterBuffer : 0;

            if (dstBuf == 0 || srcCounter == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "copyStructureCount : underlying GL objects are not ready !");
                return T3D_ERR_INVALID_POINTER;
            }

            glBindBuffer(GL_COPY_READ_BUFFER, srcCounter);
            glBindBuffer(GL_COPY_WRITE_BUFFER, dstBuf);
            glCopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, 0, dstOffset, sizeof(uint32_t));
            glBindBuffer(GL_COPY_READ_BUFFER, 0);
            glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::copyStructureCount");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(dstBuffer), (GLintptr)dstOffset, RenderBufferPtr(srcBuffer));
    }

    TResult GLES3Context::renderIndexedIndirect(RenderBuffer *argsBuffer, size_t argsOffset)
    {
        if (!mCapabilities.supportsIndirectDraw)
        {
            T3D_RHI_UNSUPPORTED(supportsIndirectDraw);
        }

        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_GLES3RENDERER, "renderIndexedIndirect",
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
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "renderIndexedIndirect : underlying GL buffer is not ready !");
                return T3D_ERR_INVALID_POINTER;
            }

            resolveBoundMSAATextures("renderIndexedIndirect");
            glBindBuffer(GL_DRAW_INDIRECT_BUFFER, glBuf);
            glDrawElementsIndirect(mPrimitiveType, mIndexType, reinterpret_cast<const void *>(argsOffset));
            glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
            markBoundColorBuffersResolveDirty();
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::renderIndexedIndirect");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(argsBuffer), (GLintptr)argsOffset);
    }

    TResult GLES3Context::renderIndirect(RenderBuffer *argsBuffer, size_t argsOffset)
    {
        if (!mCapabilities.supportsIndirectDraw)
        {
            T3D_RHI_UNSUPPORTED(supportsIndirectDraw);
        }

        if (!RHICapabilities::checkDualSourceBlendRenderTarget(LOG_TAG_GLES3RENDERER, "renderIndirect",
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
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "renderIndirect : underlying GL buffer is not ready !");
                return T3D_ERR_INVALID_POINTER;
            }

            resolveBoundMSAATextures("renderIndirect");
            glBindBuffer(GL_DRAW_INDIRECT_BUFFER, glBuf);
            glDrawArraysIndirect(mPrimitiveType, reinterpret_cast<const void *>(argsOffset));
            glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
            markBoundColorBuffersResolveDirty();
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::renderIndirect");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(argsBuffer), (GLintptr)argsOffset);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::reset()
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
                mCurrentVSVariant = nullptr;
                mCurrentPSVariant = nullptr;
                mCurrentHSVariant = nullptr;
                mCurrentDSVariant = nullptr;
                mCurrentGSVariant = nullptr;
                mCurrentCSVariant = nullptr;
                for (uint32_t i = 0; i < T3D_MAX_RENDER_TARGET; ++i)
                {
                    mBoundColorBuffers[i] = nullptr;
                }
                mBoundColorBufferCount = 0;
                mBoundMSAATexUnits.clear();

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

                GL_SAFE_DELETE_PROGRAM(mCurrentComputeProgram);
                mComputeProgramDirty = false;

                glUseProgram(0);
                glBindVertexArray(0);
                glBindBuffer(GL_ARRAY_BUFFER, 0);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
                unbindTextureUnits();
                glBindFramebuffer(GL_FRAMEBUFFER, 0);

                GL_SAFE_DELETE_PROGRAM(mCurrentProgram);
                GL_SAFE_DELETE_FBO(mScratchReadFBO);
                GL_SAFE_DELETE_FBO(mScratchDrawFBO);
                mPendingUBOs.clear();
                mProgramDirty = false;
                mCurrentVAO = 0;

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::reset");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda);
    }

    //--------------------------------------------------------------------------
    // Blit operations
    //--------------------------------------------------------------------------

    TResult GLES3Context::blit(RenderTarget *src, RenderTarget *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TextureSubresource effSrcSub, effDstSub;
        TResult ret = RHICapabilities::checkBlitSubresources(LOG_TAG_GLES3RENDERER, "blit",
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

    TResult GLES3Context::blit(Texture *src, RenderTarget *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TextureSubresource effSrcSub, effDstSub;
        TResult ret = RHICapabilities::checkBlitSubresources(LOG_TAG_GLES3RENDERER, "blit",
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

    TResult GLES3Context::blit(RenderTarget *src, Texture *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TextureSubresource effSrcSub, effDstSub;
        TResult ret = RHICapabilities::checkBlitSubresources(LOG_TAG_GLES3RENDERER, "blit",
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

    TResult GLES3Context::blit(Texture *src, Texture *dst, const Vector3 &srcOffset, const Vector3 &size, const Vector3 dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        if (src == nullptr || dst == nullptr)
        {
            return T3D_ERR_INVALID_PARAM;
        }

        TextureSubresource effSrcSub, effDstSub;
        TResult ret = RHICapabilities::checkBlitSubresources(LOG_TAG_GLES3RENDERER, "blit",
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

    TResult GLES3Context::generateMips(PixelBuffer *buffer)
    {
        // 渲染纹理目前只有单级 mip，createRenderTexture 已拒绝 mipmaps > 1
        T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "generateMips : multi-mip render textures are not supported on GLES3 yet !");
        return T3D_ERR_GLES3_UNSUPPORTED_OPERATION;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::copyTexture(PixelBuffer *src, PixelBuffer *dst,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource,
        const TextureBox &srcBox, uint32_t dstX, uint32_t dstY, uint32_t dstZ)
    {
        TextureCopyInfo info {};
        TResult checkRet = RHICapabilities::checkCopyTexture(LOG_TAG_GLES3RENDERER, "copyTexture",
            src, dst, srcSubresource, dstSubresource, srcBox, dstX, dstY, dstZ, info);
        if (T3D_FAILED(checkRet))
        {
            return checkRet;
        }

        if (info.dimension != 2 || info.isCompressed || info.sampleCount > 1)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "copyTexture : GLES3 only supports non-compressed single-sample 2D / Cube textures !");
            return T3D_ERR_GLES3_UNSUPPORTED_OPERATION;
        }

        uint32_t srcBaseW = 1, srcBaseH = 1;
        if (src->getType() == RenderResource::Type::kPixelBuffer2D)
        {
            const auto &d = static_cast<const PixelBuffer2D *>(src)->getDescriptor();
            srcBaseW = d.width;
            srcBaseH = d.height;
        }
        else if (src->getType() == RenderResource::Type::kPixelBufferCubemap)
        {
            const auto &d = static_cast<const PixelBufferCubemap *>(src)->getDescriptor();
            srcBaseW = d.width;
            srcBaseH = d.height;
        }

        auto lambda = [this, srcBaseW, srcBaseH](const PixelBufferPtr &pSrc, const PixelBufferPtr &pDst, const TextureCopyInfo &info) -> TResult
        {
            auto resolveTex = [](PixelBuffer *pb, GLuint &tex, GLenum &target) -> bool
            {
                RHIResource *res = pb->getRHIResource().get();
                if (res == nullptr) { return false; }
                if (res->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
                {
                    auto *t = static_cast<GLES3PixelBuffer2D *>(res);
                    tex = t->GLTexture;
                    target = GL_TEXTURE_2D; // 此路径已排除多重采样，GLES3 的 2D 资源不支持数组
                    return tex != 0;
                }
                if (res->getResourceType() == RHIResource::ResourceType::kPixelBufferCubemap)
                {
                    auto *t = static_cast<GLES3PixelBufferCubemap *>(res);
                    tex = t->GLTexture;
                    target = GL_TEXTURE_CUBE_MAP;
                    return tex != 0;
                }
                return false;
            };

            GLuint srcTex = 0, dstTex = 0;
            GLenum srcTarget = 0, dstTarget = 0;
            if (!resolveTex(pSrc.get(), srcTex, srcTarget) || !resolveTex(pDst.get(), dstTex, dstTarget))
            {
                return T3D_ERR_INVALID_POINTER;
            }

            unbindTextureUnits();
            if (mScratchReadFBO == 0) { glGenFramebuffers(1, &mScratchReadFBO); }
            if (mScratchDrawFBO == 0) { glGenFramebuffers(1, &mScratchDrawFBO); }

            GLint prevRead = 0, prevDraw = 0;
            glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);

            const GLenum attach = info.isDepth
                ? (PixelFormatUtil::hasStencil(info.format) ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT)
                : GL_COLOR_ATTACHMENT0;
            const GLbitfield mask = info.isDepth
                ? (PixelFormatUtil::hasStencil(info.format) ? (GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT) : GL_DEPTH_BUFFER_BIT)
                : GL_COLOR_BUFFER_BIT;

            const bool singleMip = (info.resolvedSrc.mipCount == 1);
            for (uint32_t m = 0; m < info.resolvedSrc.mipCount; ++m)
            {
                const GLint srcMip = static_cast<GLint>(info.resolvedSrc.mipLevel + m);
                const GLint dstMip = static_cast<GLint>(info.resolvedDst.mipLevel + m);
                const GLint w = static_cast<GLint>(singleMip ? info.copyWidth : TextureSubresource::getMipSize(srcBaseW, srcMip));
                const GLint h = static_cast<GLint>(singleMip ? info.copyHeight : TextureSubresource::getMipSize(srcBaseH, srcMip));
                const GLint sx = singleMip ? static_cast<GLint>(info.srcX) : 0;
                const GLint sy = singleMip ? static_cast<GLint>(info.srcY) : 0;
                const GLint dx = singleMip ? static_cast<GLint>(info.dstX) : 0;
                const GLint dy = singleMip ? static_cast<GLint>(info.dstY) : 0;

                for (uint32_t s = 0; s < info.resolvedSrc.sliceCount; ++s)
                {
                    glBindFramebuffer(GL_READ_FRAMEBUFFER, mScratchReadFBO);
                    if (srcTarget == GL_TEXTURE_CUBE_MAP)
                    {
                        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, attach,
                            GL_TEXTURE_CUBE_MAP_POSITIVE_X + info.resolvedSrc.firstSlice + s, srcTex, srcMip);
                    }
                    else if (srcTarget == GL_TEXTURE_2D_ARRAY)
                    {
                        glFramebufferTextureLayer(GL_READ_FRAMEBUFFER, attach, srcTex, srcMip,
                            static_cast<GLint>(info.resolvedSrc.firstSlice + s));
                    }
                    else
                    {
                        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, attach, GL_TEXTURE_2D, srcTex, srcMip);
                    }

                    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, mScratchDrawFBO);
                    if (dstTarget == GL_TEXTURE_CUBE_MAP)
                    {
                        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, attach,
                            GL_TEXTURE_CUBE_MAP_POSITIVE_X + info.resolvedDst.firstSlice + s, dstTex, dstMip);
                    }
                    else if (dstTarget == GL_TEXTURE_2D_ARRAY)
                    {
                        glFramebufferTextureLayer(GL_DRAW_FRAMEBUFFER, attach, dstTex, dstMip,
                            static_cast<GLint>(info.resolvedDst.firstSlice + s));
                    }
                    else
                    {
                        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, attach, GL_TEXTURE_2D, dstTex, dstMip);
                    }

                    glBlitFramebuffer(sx, sy, sx + w, sy + h, dx, dy, dx + w, dy + h, mask, GL_NEAREST);
                }
            }

            glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prevRead));
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDraw));
            if (pDst != nullptr && pDst->getRHIResource() != nullptr
                && pDst->getRHIResource()->getResourceType() == RHIResource::ResourceType::kPixelBuffer2D)
            {
                markResolveDirty(static_cast<GLES3PixelBuffer2D *>(pDst->getRHIResource().get()));
            }
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::copyTexture");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, PixelBufferPtr(src), PixelBufferPtr(dst), info);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::copyBuffer(RenderBuffer *src, RenderBuffer *dst, size_t srcOffset, size_t size, size_t dstOffset)
    {
        if (src == nullptr || dst == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "copyBuffer : null buffer !");
            return T3D_ERR_INVALID_POINTER;
        }

        if (src == dst)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "copyBuffer : source and destination must be different !");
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
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "copyBuffer : only linear buffers are supported, use blit for textures !");
            return T3D_ERR_GLES3_UNSUPPORTED_OPERATION;
        }

        if (dst->getUsage() == Usage::kImmutable)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "copyBuffer : destination is immutable !");
            return T3D_ERR_GLES3_INVALID_USAGE;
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
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "copyBuffer : out of range ! src [%zu + %zu / %zu] dst [%zu + %zu / %zu]",
                srcOffset, copySize, srcSize, dstOffset, copySize, dstSize);
            return T3D_ERR_OUT_OF_BOUND;
        }

        auto lambda = [this](const RenderBufferPtr &src, const RenderBufferPtr &dst, GLintptr srcOffset, GLintptr dstOffset, GLsizeiptr copySize) -> TResult
        {
            const GLuint srcBuf = getGLBufferHandle(src.get());
            const GLuint dstBuf = getGLBufferHandle(dst.get());
            if (srcBuf == 0 || dstBuf == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "copyBuffer : underlying GL buffers are not ready !");
                return T3D_ERR_INVALID_POINTER;
            }

            glBindBuffer(GL_COPY_READ_BUFFER, srcBuf);
            glBindBuffer(GL_COPY_WRITE_BUFFER, dstBuf);
            glCopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, srcOffset, dstOffset, copySize);
            glBindBuffer(GL_COPY_READ_BUFFER, 0);
            glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::copyBuffer");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, RenderBufferPtr(src), RenderBufferPtr(dst),
            (GLintptr)srcOffset, (GLintptr)dstOffset, (GLsizeiptr)copySize);
    }

    //--------------------------------------------------------------------------

    ReadbackHandle GLES3Context::map(RenderBuffer *src, size_t offset, size_t size)
    {
        if (!mCapabilities.supportsReadback)
        {
            T3D_RHI_UNSUPPORTED_VALUE(supportsReadback, ReadbackHandle::invalid());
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
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "map : failed to retrieve underlying GL buffer !");
                request->CopyResult = T3D_ERR_INVALID_POINTER;
                return request->CopyResult;
            }

            const size_t srcSize = src->getGPUSizeInBytes();
            const size_t offset = std::min(request->BufferOffset, srcSize);
            const size_t copySize = (request->BufferSize == 0) ? (srcSize - offset) : request->BufferSize;

            if (copySize == 0 || offset + copySize > srcSize)
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "map : buffer out of range ! [%zu + %zu / %zu]", offset, copySize, srcSize);
                request->CopyResult = T3D_ERR_INVALID_PARAM;
                return request->CopyResult;
            }

            glGenBuffers(1, &request->Staging);
            glBindBuffer(GL_COPY_WRITE_BUFFER, request->Staging);
            glBufferData(GL_COPY_WRITE_BUFFER, (GLsizeiptr)copySize, nullptr, GL_STREAM_READ);
            glBindBuffer(GL_COPY_READ_BUFFER, srcBuf);
            glCopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, (GLintptr)offset, 0, (GLsizeiptr)copySize);
            glBindBuffer(GL_COPY_READ_BUFFER, 0);
            glBindBuffer(GL_COPY_WRITE_BUFFER, 0);

            request->TotalBytes = copySize;
            request->TightRowPitch = static_cast<uint32_t>(copySize);
            request->TightSlicePitch = static_cast<uint32_t>(copySize);
            request->CopyWidth = static_cast<uint32_t>(copySize);
            request->CopyResult = T3D_OK;
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::map(buffer)");
            return T3D_OK;
        };

        ENQUEUE_UNIQUE_COMMAND(lambda, request, RenderBufferPtr(src));
        return handle;
    }

    //--------------------------------------------------------------------------

    ReadbackHandle GLES3Context::map(RenderBuffer *src, const ReadbackRegion &region)
    {
        if (!mCapabilities.supportsReadback)
        {
            T3D_RHI_UNSUPPORTED_VALUE(supportsReadback, ReadbackHandle::invalid());
        }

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

            if (src->getRHIResource() == nullptr
                || src->getRHIResource()->getResourceType() != RHIResource::ResourceType::kPixelBuffer2D)
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "map : only 2D textures are supported for texture readback !");
                request->CopyResult = T3D_ERR_GLES3_UNSUPPORTED_OPERATION;
                return request->CopyResult;
            }

            PixelBuffer2D *pb = static_cast<PixelBuffer2D*>(src.get());
            const auto &desc = pb->getDescriptor();
            if (PixelFormatUtil::isDepthFormat(desc.format))
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "map : depth / stencil readback is not supported on GLES !");
                request->CopyResult = T3D_ERR_GLES3_UNSUPPORTED_OPERATION;
                return request->CopyResult;
            }

            uint32_t bpp = GLES3Mapping::getBytesPerPixel(desc.format);
            GLenum readFmt = GLES3Mapping::get(desc.format);
            GLenum readType = GLES3Mapping::getPixelType(desc.format);
            if (bpp == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "map : format is not supported for readback !");
                request->CopyResult = T3D_ERR_GLES3_UNSUPPORTED_OPERATION;
                return request->CopyResult;
            }

            GLES3PixelBuffer2D *glPB = static_cast<GLES3PixelBuffer2D*>(src->getRHIResource().get());
            GLuint tex = glPB->GLTexture;
            if (glPB->GLMSAACount > 1 && glPB->GLResolveTex != 0)
            {
                ensureResolveUpToDate(glPB);
                tex = glPB->GLResolveTex;
            }

            if (mScratchReadFBO == 0)
            {
                glGenFramebuffers(1, &mScratchReadFBO);
            }

            glBindFramebuffer(GL_READ_FRAMEBUFFER, mScratchReadFBO);
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, (GLint)request->Region.mipLevel);
            if (glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "map : scratch FBO is incomplete for texture readback !");
                request->CopyResult = T3D_ERR_GLES3_CREATE_FBO;
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                return request->CopyResult;
            }
            glReadBuffer(GL_COLOR_ATTACHMENT0);

            GLint implFormat = 0;
            GLint implType = 0;
            glGetIntegerv(GL_IMPLEMENTATION_COLOR_READ_FORMAT, &implFormat);
            glGetIntegerv(GL_IMPLEMENTATION_COLOR_READ_TYPE, &implType);
            if ((readFmt != static_cast<GLenum>(implFormat) || readType != static_cast<GLenum>(implType))
                && !(readFmt == GL_RGBA && readType == GL_UNSIGNED_BYTE))
            {
                readFmt = static_cast<GLenum>(implFormat);
                readType = static_cast<GLenum>(implType);
                if (readFmt == GL_RGBA && readType == GL_UNSIGNED_BYTE)
                {
                    bpp = 4;
                }
                else if (readFmt == GL_RGB && readType == GL_UNSIGNED_BYTE)
                {
                    bpp = 3;
                }
            }

            const uint32_t mipWidth = std::max<uint32_t>(1, desc.width >> request->Region.mipLevel);
            const uint32_t mipHeight = std::max<uint32_t>(1, desc.height >> request->Region.mipLevel);
            const uint32_t offsetX = static_cast<uint32_t>(request->Region.offset.x());
            const uint32_t offsetY = static_cast<uint32_t>(request->Region.offset.y());
            uint32_t copyWidth = static_cast<uint32_t>(request->Region.size.x());
            uint32_t copyHeight = static_cast<uint32_t>(request->Region.size.y());
            if (copyWidth == 0)
            {
                copyWidth = mipWidth - std::min(offsetX, mipWidth);
            }
            if (copyHeight == 0)
            {
                copyHeight = mipHeight - std::min(offsetY, mipHeight);
            }

            if (copyWidth == 0 || copyHeight == 0
                || offsetX + copyWidth > mipWidth || offsetY + copyHeight > mipHeight)
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "map : region out of range !");
                request->CopyResult = T3D_ERR_INVALID_PARAM;
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                return request->CopyResult;
            }

            request->CopyWidth = copyWidth;
            request->CopyHeight = copyHeight;
            request->CopyDepth = 1;
            request->TightRowPitch = copyWidth * bpp;
            request->TightSlicePitch = request->TightRowPitch * copyHeight;
            request->TotalBytes = request->TightSlicePitch;

            glGenBuffers(1, &request->Staging);
            glBindBuffer(GL_PIXEL_PACK_BUFFER, request->Staging);
            glBufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr)request->TotalBytes, nullptr, GL_STREAM_READ);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels((GLint)offsetX, (GLint)offsetY, (GLsizei)copyWidth, (GLsizei)copyHeight,
                readFmt, readType, nullptr);
            glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);

            request->CopyResult = T3D_OK;
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::map(texture)");
            return T3D_OK;
        };

        ENQUEUE_UNIQUE_COMMAND(lambda, request, RenderBufferPtr(src));
        return handle;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::unmap(ReadbackHandle handle, Buffer &dst)
    {
        if (!mCapabilities.supportsReadback)
        {
            T3D_RHI_UNSUPPORTED(supportsReadback);
        }

        return finishReadback(handle, dst);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::writeBuffer(RenderBuffer *renderBuffer, const Buffer &buffer, bool discardWholeBuffer, size_t dstOffset)
    {
        TResult ret = mCapabilities.checkWriteBuffer(LOG_TAG_GLES3RENDERER, "writeBuffer",
            renderBuffer, buffer, discardWholeBuffer, dstOffset, /*requireDynamicUsage=*/false);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        auto rhiRes = renderBuffer->getRHIResource();
        const size_t totalBufferSize = renderBuffer->getGPUSizeInBytes();

        Buffer ownedBuffer;
        ownedBuffer.DataSize = buffer.DataSize;
        ownedBuffer.Data = T3D_POD_NEW_ARRAY(uint8_t, buffer.DataSize);
        memcpy(ownedBuffer.Data, buffer.Data, buffer.DataSize);

        // No DSA in GLES3 — use explicit bind/unbind with GL_COPY_WRITE_BUFFER
        // to avoid disturbing VAO state
        auto rhiResPtr = rhiRes;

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
                    glBuf = static_cast<GLES3VertexBuffer*>(rhiResPtr.get())->GLBuffer;
                    break;
                case RHIResource::ResourceType::kIndexBuffer:
                    glBuf = static_cast<GLES3IndexBuffer*>(rhiResPtr.get())->GLBuffer;
                    break;
                case RHIResource::ResourceType::kConstantBuffer:
                    glBuf = static_cast<GLES3ConstantBuffer*>(rhiResPtr.get())->GLBuffer;
                    break;
                case RHIResource::ResourceType::kStructuredBuffer:
                    glBuf = static_cast<GLES3StructuredBuffer*>(rhiResPtr.get())->GLBuffer;
                    break;
                default:
                    break;
                }

                if (glBuf == 0)
                {
                    T3D_POD_SAFE_DELETE_ARRAY(ownedBuffer.Data);
                    break;
                }

                glBindBuffer(GL_COPY_WRITE_BUFFER, glBuf);

                if (discardWholeBuffer)
                {
                    if (ownedBuffer.DataSize < totalBufferSize)
                    {
                        glBufferData(GL_COPY_WRITE_BUFFER, (GLsizeiptr)totalBufferSize, nullptr, GL_DYNAMIC_DRAW);
                        glBufferSubData(GL_COPY_WRITE_BUFFER, 0, (GLsizeiptr)ownedBuffer.DataSize, ownedBuffer.Data);
                    }
                    else
                    {
                        glBufferData(GL_COPY_WRITE_BUFFER, (GLsizeiptr)ownedBuffer.DataSize, ownedBuffer.Data, GL_DYNAMIC_DRAW);
                    }
                }
                else
                {
                    glBufferSubData(GL_COPY_WRITE_BUFFER, (GLintptr)dstOffset, (GLsizeiptr)ownedBuffer.DataSize, ownedBuffer.Data);
                }

                glBindBuffer(GL_COPY_WRITE_BUFFER, 0);

                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::writeBuffer");
            } while (false);

            T3D_POD_SAFE_DELETE_ARRAY(ownedBuffer.Data);
            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, rhiResPtr, ownedBuffer, discardWholeBuffer, dstOffset, totalBufferSize);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::updateTexture(PixelBuffer *buffer, uint32_t mipLevel, uint32_t arraySlice,
        const TextureBox &box, const void *data, uint32_t rowPitch, uint32_t depthPitch)
    {
        TextureUpdateInfo info;
        TResult ret = mCapabilities.checkUpdateTexture(LOG_TAG_GLES3RENDERER, "updateTexture",
            buffer, mipLevel, arraySlice, box, data, rowPitch, depthPitch, info);
        if (T3D_FAILED(ret))
        {
            return ret;
        }

        if (info.isCompressed)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "updateTexture : compressed format [%s] is not supported on GLES3 !",
                PixelFormatUtil::getName(info.format));
            return T3D_ERR_GLES3_UNSUPPORTED_OPERATION;
        }

        if (!info.isCubemap && arraySlice > 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "updateTexture : texture array slices are not supported on GLES3 !");
            return T3D_ERR_GLES3_UNSUPPORTED_OPERATION;
        }

        const GLenum pixelFmt = GLES3Mapping::get(info.format);
        const GLenum pixelType = GLES3Mapping::getPixelType(info.format);

        Buffer ownedBuffer;
        RHICapabilities::packTextureUpdateData(info, data, ownedBuffer);

        if (GLES3Mapping::isBGRAFormat(info.format))
        {
            const uint32_t bpp = (info.format == PixelFormat::E_PF_B8G8R8) ? 3u : 4u;
            for (size_t i = 0; i + 2 < ownedBuffer.DataSize; i += bpp)
            {
                std::swap(ownedBuffer.Data[i], ownedBuffer.Data[i + 2]);
            }
        }

        auto lambda = [this](const PixelBufferPtr &pixelBuffer, Buffer ownedBuffer,
            uint32_t mipLevel, uint32_t arraySlice, TextureUpdateInfo info,
            GLenum pixelFmt, GLenum pixelType) -> TResult
        {
            TResult ret = T3D_OK;

            GLuint glTex = 0;
            GLenum glTarget = GL_TEXTURE_2D;

            const RHIResourcePtr &rhiRes = pixelBuffer->getRHIResource();
            switch (rhiRes->getResourceType())
            {
            case RHIResource::ResourceType::kPixelBuffer1D:
                glTex = static_cast<GLES3PixelBuffer1D *>(rhiRes.get())->GLTexture;
                glTarget = GL_TEXTURE_2D;
                break;
            case RHIResource::ResourceType::kPixelBuffer2D:
                glTex = static_cast<GLES3PixelBuffer2D *>(rhiRes.get())->GLTexture;
                glTarget = GL_TEXTURE_2D;
                break;
            case RHIResource::ResourceType::kPixelBuffer3D:
                glTex = static_cast<GLES3PixelBuffer3D *>(rhiRes.get())->GLTexture;
                glTarget = GL_TEXTURE_3D;
                break;
            case RHIResource::ResourceType::kPixelBufferCubemap:
                glTex = static_cast<GLES3PixelBufferCubemap *>(rhiRes.get())->GLTexture;
                glTarget = GL_TEXTURE_CUBE_MAP;
                break;
            default:
                break;
            }

            if (glTex == 0)
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "updateTexture : underlying GLES3 texture is null !");
                ownedBuffer.release();
                return T3D_ERR_INVALID_POINTER;
            }

            GLint prevUnpackAlign = 4;
            glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevUnpackAlign);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

            glBindTexture(glTarget, glTex);
            if (glTarget == GL_TEXTURE_2D)
            {
                glTexSubImage2D(GL_TEXTURE_2D, static_cast<GLint>(mipLevel),
                    static_cast<GLint>(info.offsetX), static_cast<GLint>(info.offsetY),
                    static_cast<GLsizei>(info.copyWidth), static_cast<GLsizei>(info.copyHeight),
                    pixelFmt, pixelType, ownedBuffer.Data);
            }
            else if (glTarget == GL_TEXTURE_CUBE_MAP)
            {
                glTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + arraySlice, static_cast<GLint>(mipLevel),
                    static_cast<GLint>(info.offsetX), static_cast<GLint>(info.offsetY),
                    static_cast<GLsizei>(info.copyWidth), static_cast<GLsizei>(info.copyHeight),
                    pixelFmt, pixelType, ownedBuffer.Data);
            }
            else if (glTarget == GL_TEXTURE_3D)
            {
                glTexSubImage3D(GL_TEXTURE_3D, static_cast<GLint>(mipLevel),
                    static_cast<GLint>(info.offsetX), static_cast<GLint>(info.offsetY),
                    static_cast<GLint>(info.offsetZ),
                    static_cast<GLsizei>(info.copyWidth), static_cast<GLsizei>(info.copyHeight),
                    static_cast<GLsizei>(info.copyDepth),
                    pixelFmt, pixelType, ownedBuffer.Data);
            }

            GLint maxLevel = 0;
            glGetTexParameteriv(glTarget, GL_TEXTURE_MAX_LEVEL, &maxLevel);
            if (static_cast<GLint>(mipLevel) > maxLevel)
            {
                glTexParameteri(glTarget, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(mipLevel));
            }

            glBindTexture(glTarget, 0);
            glPixelStorei(GL_UNPACK_ALIGNMENT, prevUnpackAlign);
            ownedBuffer.release();
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::updateTexture");
            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, PixelBufferPtr(buffer), ownedBuffer,
            mipLevel, arraySlice, info, pixelFmt, pixelType);
    }

    //--------------------------------------------------------------------------

    void* GLES3Context::getNativeContext() const
    {
        return (void *)mEGLContext;
    }

    //--------------------------------------------------------------------------

    void GLES3Context::restoreNativeContext()
    {
        if (mEGLContext != EGL_NO_CONTEXT && mMainSurface != EGL_NO_SURFACE)
        {
            eglMakeCurrent(mEGLDisplay, mMainSurface, mMainSurface, mEGLContext);
        }
    }

    //--------------------------------------------------------------------------
    // Helper methods for resource binding
    //--------------------------------------------------------------------------

    void GLES3Context::bindPendingUniformBlocks(GLuint program)
    {
        GLint numBlocks = 0;
        glGetProgramiv(program, GL_ACTIVE_UNIFORM_BLOCKS, &numBlocks);

        T3D_LOG_DEBUG(LOG_TAG_GLES3RENDERER, "bindPendingUniformBlocks: program=%u numBlocks=%d pendingUBOs=%d",
            program, numBlocks, (int)mPendingUBOs.size());

        for (GLint i = 0; i < numBlocks; ++i)
        {
            char blockName[256] = {};
            GLsizei nameLen = 0;
            glGetActiveUniformBlockName(program, i, sizeof(blockName), &nameLen, blockName);

            String cbufferName(blockName);
            if (StringUtil::startsWith(cbufferName, "type_"))
            {
                cbufferName = cbufferName.substr(5);
            }

            GLuint bindingPoint = static_cast<GLuint>(i);
            glUniformBlockBinding(program, i, bindingPoint);

            auto it = mPendingUBOs.find(cbufferName);
            if (it != mPendingUBOs.end())
            {
                const PendingUBO &pending = it->second;
                if (pending.offset == 0 && pending.size == 0)
                {
                    glBindBufferBase(GL_UNIFORM_BUFFER, bindingPoint, pending.ubo);
                }
                else
                {
                    const GLsizeiptr bindSize = (pending.size > 0)
                        ? static_cast<GLsizeiptr>(pending.size)
                        : static_cast<GLsizeiptr>(pending.bufferSize - pending.offset);
                    glBindBufferRange(GL_UNIFORM_BUFFER, bindingPoint, pending.ubo,
                        static_cast<GLintptr>(pending.offset), bindSize);
                }
                T3D_LOG_DEBUG(LOG_TAG_GLES3RENDERER, "  UBO bound: block='%s' -> '%s' bindingPoint=%u glBuffer=%u offset=%u size=%u",
                    blockName, cbufferName.c_str(), bindingPoint, pending.ubo, pending.offset, pending.size);
            }
            else
            {
                T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER,
                    "No pending UBO for uniform block '%s' (cbuffer name '%s')",
                    blockName, cbufferName.c_str());
            }
        }

        GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::bindPendingUniformBlocks");
    }

    //--------------------------------------------------------------------------

    void GLES3Context::setupSamplerBindings(GLuint program)
    {
        GLint numUniforms = 0;
        glGetProgramiv(program, GL_ACTIVE_UNIFORMS, &numUniforms);

        // GLES3 用 SPIRV-Cross 合并采样器(sampler2D)，纹理/采样器对象/uniform 必须位于同一个
        // GL 纹理单元。纹理由 bindPixelBuffers 绑在 texBinding 单元，所以 sampler uniform 也必须
        // 指向 texBinding，而不是 HLSL 的 s# 寄存器(samplerBinding)。
        auto findSlot = [this](const String &texName) -> int32_t
        {
            if (mCurrentPSVariant != nullptr)
            {
                const auto &params = mCurrentPSVariant->getShaderSamplerParams();
                const auto itr = params.find(texName);
                if (itr != params.end())
                {
                    return static_cast<int32_t>(itr->second->getTexBinding());
                }
            }
            if (mCurrentVSVariant != nullptr)
            {
                const auto &params = mCurrentVSVariant->getShaderSamplerParams();
                const auto itr = params.find(texName);
                if (itr != params.end())
                {
                    return static_cast<int32_t>(itr->second->getTexBinding());
                }
            }
            if (mCurrentGSVariant != nullptr)
            {
                const auto &params = mCurrentGSVariant->getShaderSamplerParams();
                const auto itr = params.find(texName);
                if (itr != params.end())
                {
                    return static_cast<int32_t>(itr->second->getTexBinding());
                }
            }
            if (mCurrentHSVariant != nullptr)
            {
                const auto &params = mCurrentHSVariant->getShaderSamplerParams();
                const auto itr = params.find(texName);
                if (itr != params.end())
                {
                    return static_cast<int32_t>(itr->second->getTexBinding());
                }
            }
            if (mCurrentDSVariant != nullptr)
            {
                const auto &params = mCurrentDSVariant->getShaderSamplerParams();
                const auto itr = params.find(texName);
                if (itr != params.end())
                {
                    return static_cast<int32_t>(itr->second->getTexBinding());
                }
            }
            if (mCurrentCSVariant != nullptr)
            {
                const auto &params = mCurrentCSVariant->getShaderSamplerParams();
                const auto itr = params.find(texName);
                if (itr != params.end())
                {
                    return static_cast<int32_t>(itr->second->getTexBinding());
                }
            }
            return -1;
        };

        GLint fallbackTexUnit = 0;
        for (GLint i = 0; i < numUniforms; ++i)
        {
            char name[256] = {};
            GLsizei nameLen = 0;
            GLint uniformSize = 0;
            GLenum uniformType = 0;
            glGetActiveUniform(program, i, sizeof(name), &nameLen, &uniformSize, &uniformType, name);

            bool isSampler = (uniformType == GL_SAMPLER_2D
                || uniformType == GL_SAMPLER_3D || uniformType == GL_SAMPLER_CUBE
                || uniformType == GL_SAMPLER_2D_SHADOW);

            if (isSampler)
            {
                GLint loc = glGetUniformLocation(program, name);
                if (loc >= 0)
                {
                    String texName = stripCombinedSamplerName(String(name));
                    int32_t slot = findSlot(texName);

                    GLint texUnit;
                    if (slot >= 0)
                    {
                        texUnit = static_cast<GLint>(slot);
                    }
                    else
                    {
                        texUnit = fallbackTexUnit;
                        T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER,
                            "setupSamplerBindings: could not find slot for sampler='%s' texName='%s', fallback texUnit=%d",
                            name, texName.c_str(), texUnit);
                    }

                    glUniform1i(loc, texUnit);
                    T3D_LOG_DEBUG(LOG_TAG_GLES3RENDERER, "setupSamplerBindings: sampler='%s' texName='%s' loc=%d texUnit=%d",
                        name, texName.c_str(), loc, texUnit);
                    fallbackTexUnit++;
                }
            }
        }
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::stageConstantBuffers(const ConstantBuffers &buffers, const ConstantBufferRanges &ranges, const char *func)
    {
        if (!mCapabilities.checkConstantBufferRanges(LOG_TAG_GLES3RENDERER, func, buffers, ranges, false))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        auto lambda = [this](const ConstantBuffers &buffers, const ConstantBufferRanges &ranges)
        {
            TResult ret = T3D_OK;

            do
            {
                for (uint32_t i = 0; i < buffers.size(); ++i)
                {
                    if (buffers[i] == nullptr || buffers[i]->getRHIResource() == nullptr)
                    {
                        continue;
                    }

                    const ConstantBufferRange range = (i < ranges.size()) ? ranges[i] : ConstantBufferRange{};
                    mPendingUBOs[buffers[i]->getName()] = PendingUBO{
                        static_cast<GLES3ConstantBuffer*>(buffers[i]->getRHIResource().get())->GLBuffer,
                        range.offset,
                        range.size,
                        buffers[i]->getGPUSizeInBytes()
                    };
                }
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, buffers, ranges);
    }

    //--------------------------------------------------------------------------

    void GLES3Context::markResolveDirty(GLES3PixelBuffer2D *buffer)
    {
        if (buffer != nullptr && buffer->GLResolveTex != 0)
        {
            buffer->ResolveDirty = true;
        }
    }

    //--------------------------------------------------------------------------

    void GLES3Context::markBoundColorBuffersResolveDirty()
    {
        for (uint32_t i = 0; i < mBoundColorBufferCount; ++i)
        {
            markResolveDirty(mBoundColorBuffers[i]);
        }
    }

    //--------------------------------------------------------------------------

    bool GLES3Context::isBoundAsActiveColorTarget(const GLES3PixelBuffer2D *buffer) const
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

    void GLES3Context::ensureResolveUpToDate(GLES3PixelBuffer2D *pb)
    {
        if (pb == nullptr || pb->GLResolveTex == 0 || pb->GLResolveFBO == 0
            || pb->GLTexture == 0 || !pb->ResolveDirty
            || pb->GLWidth == 0 || pb->GLHeight == 0)
        {
            return;
        }

        GLint prevReadFBO = 0;
        GLint prevDrawFBO = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevReadFBO);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDrawFBO);

        {
            ClearMaskGuard maskGuard(GL_COLOR_BUFFER_BIT, supportsIndexedBlend());

            if (mScratchReadFBO == 0)
            {
                glGenFramebuffers(1, &mScratchReadFBO);
            }
            glBindFramebuffer(GL_READ_FRAMEBUFFER, mScratchReadFBO);
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D_MULTISAMPLE, pb->GLTexture, 0);
            glReadBuffer(GL_COLOR_ATTACHMENT0);

            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, pb->GLResolveFBO);
            const GLenum drawBuf = GL_COLOR_ATTACHMENT0;
            glDrawBuffers(1, &drawBuf);

            glBlitFramebuffer(0, 0, static_cast<GLint>(pb->GLWidth), static_cast<GLint>(pb->GLHeight),
                0, 0, static_cast<GLint>(pb->GLWidth), static_cast<GLint>(pb->GLHeight),
                GL_COLOR_BUFFER_BIT, GL_NEAREST);

            glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D_MULTISAMPLE, 0, 0);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prevReadFBO));
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDrawFBO));
        }

        pb->ResolveDirty = false;
        GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::ensureResolveUpToDate");
    }

    //--------------------------------------------------------------------------

    void GLES3Context::untrackMSAABuffer(const GLES3PixelBuffer2D *buffer)
    {
        if (buffer == nullptr || mBoundMSAATexUnits.empty())
        {
            return;
        }
        size_t writeIdx = 0;
        for (size_t i = 0; i < mBoundMSAATexUnits.size(); ++i)
        {
            if (mBoundMSAATexUnits[i].buffer.get() == buffer)
            {
                continue;
            }
            if (writeIdx != i)
            {
                mBoundMSAATexUnits[writeIdx] = mBoundMSAATexUnits[i];
            }
            ++writeIdx;
        }
        mBoundMSAATexUnits.resize(writeIdx);
    }

    //--------------------------------------------------------------------------

    void GLES3Context::resolveBoundMSAATextures(const char *caller)
    {
        if (mBoundMSAATexUnits.empty())
        {
            return;
        }

        bool touchedActiveTexture = false;
        for (size_t i = 0; i < mBoundMSAATexUnits.size(); ++i)
        {
            BoundMSAATexUnit &entry = mBoundMSAATexUnits[i];
            GLES3PixelBuffer2D *glPB = entry.buffer.get();
            if (glPB == nullptr || glPB->GLResolveTex == 0)
            {
                continue;
            }

            if (isBoundAsActiveColorTarget(glPB))
            {
                if (!entry.temporarilyUnbound)
                {
                    T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER,
                        "%s : MSAA render texture is bound as both active color render target and texture unit [%u]; temporarily unbinding texture unit during this write pass !",
                        caller, entry.unit);
                    glActiveTexture(GL_TEXTURE0 + entry.unit);
                    glBindTexture(GL_TEXTURE_2D, 0);
                    entry.temporarilyUnbound = true;
                    touchedActiveTexture = true;
                }
                continue;
            }

            if (entry.temporarilyUnbound)
            {
                glActiveTexture(GL_TEXTURE0 + entry.unit);
                glBindTexture(GL_TEXTURE_2D, glPB->GLResolveTex);
                entry.temporarilyUnbound = false;
                touchedActiveTexture = true;
            }

            ensureResolveUpToDate(glPB);
        }

        if (touchedActiveTexture)
        {
            glActiveTexture(GL_TEXTURE0);
        }
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::bindPixelBuffers(uint32_t startSlot, const PixelBuffers &buffers)
    {
        T3D_LOG_DEBUG(LOG_TAG_GLES3RENDERER, "bindPixelBuffers: startSlot=%d bufferCount=%d",
            startSlot, (int)buffers.size());

        auto lambda = [this](uint32_t startSlot, const PixelBuffers &buffers)
        {
            TResult ret = T3D_OK;

            do
            {
                const uint32_t endSlot = startSlot + static_cast<uint32_t>(buffers.size());
                if (!mBoundMSAATexUnits.empty() && !buffers.empty())
                {
                    size_t writeIdx = 0;
                    for (size_t i = 0; i < mBoundMSAATexUnits.size(); ++i)
                    {
                        if (mBoundMSAATexUnits[i].unit >= startSlot && mBoundMSAATexUnits[i].unit < endSlot)
                        {
                            continue;
                        }
                        if (writeIdx != i)
                        {
                            mBoundMSAATexUnits[writeIdx] = mBoundMSAATexUnits[i];
                        }
                        ++writeIdx;
                    }
                    mBoundMSAATexUnits.resize(writeIdx);
                }

                for (uint32_t i = 0; i < buffers.size(); ++i)
                {
                    GLuint texHandle = 0;
                    GLenum texTarget = GL_TEXTURE_2D;

                    if (buffers[i] != nullptr && buffers[i]->getRHIResource() != nullptr)
                    {
                        switch (buffers[i]->getRHIResource()->getResourceType())
                        {
                        case RHIResource::ResourceType::kPixelBuffer1D:
                            texHandle = static_cast<GLES3PixelBuffer1D*>(buffers[i]->getRHIResource().get())->GLTexture;
                            texTarget = GL_TEXTURE_2D;  // simulated as 2D with height=1
                            break;
                        case RHIResource::ResourceType::kPixelBuffer2D:
                            {
                                GLES3PixelBuffer2D *glPB = static_cast<GLES3PixelBuffer2D*>(buffers[i]->getRHIResource().get());
                                if (glPB->GLMSAACount > 1 && glPB->GLResolveTex != 0)
                                {
                                    texHandle = glPB->GLResolveTex;
                                    texTarget = GL_TEXTURE_2D;
                                    BoundMSAATexUnit entry;
                                    entry.unit = startSlot + i;
                                    entry.buffer = glPB;
                                    entry.temporarilyUnbound = false;
                                    mBoundMSAATexUnits.push_back(entry);
                                }
                                else if (glPB->GLMSAACount > 1)
                                {
                                    if (mGLESMinor < 1)
                                    {
                                        T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER,
                                            "bindPixelBuffers : MSAA texture without resolve requires GLES 3.1");
                                    }
                                    else
                                    {
                                        texHandle = glPB->GLTexture;
                                        texTarget = GL_TEXTURE_2D_MULTISAMPLE;
                                    }
                                }
                                else
                                {
                                    texHandle = glPB->GLTexture;
                                    texTarget = GL_TEXTURE_2D;
                                }
                            }
                            break;
                        case RHIResource::ResourceType::kPixelBuffer3D:
                            texHandle = static_cast<GLES3PixelBuffer3D*>(buffers[i]->getRHIResource().get())->GLTexture;
                            texTarget = GL_TEXTURE_3D;
                            break;
                        case RHIResource::ResourceType::kPixelBufferCubemap:
                            texHandle = static_cast<GLES3PixelBufferCubemap*>(buffers[i]->getRHIResource().get())->GLTexture;
                            texTarget = GL_TEXTURE_CUBE_MAP;
                            break;
                        default:
                            break;
                        }
                    }

                    glActiveTexture(GL_TEXTURE0 + startSlot + i);
                    glBindTexture(texTarget, texHandle);
                }
                glActiveTexture(GL_TEXTURE0);
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::bindPixelBuffers");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, startSlot, buffers);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::bindSamplers(uint32_t startSlot, const Samplers &samplers)
    {
        // mCurrentXSVariant 也是 RHI 线程的状态，重映射同样只能在 lambda 里做，
        // 否则查到的是上一帧的 variant。
        auto lambda = [this](uint32_t startSlot, const Samplers &samplers)
        {
            TResult ret = T3D_OK;

            // GLES3 合并采样器：采样器对象必须与纹理位于同一个 GL 纹理单元(texBinding)，
            // 而不是 HLSL 的 s# 寄存器(samplerBinding)。samplers 数组第 i 项对应
            // samplerBinding = startSlot + i，这里按 samplerBinding 反查对应的 texBinding 作为绑定单元。
            auto remapUnit = [this](uint32_t samplerBinding) -> uint32_t
            {
                auto search = [samplerBinding](const ShaderSamplerParams &params) -> int32_t
                {
                    for (const auto &it : params)
                    {
                        if (it.second->getSamplerBinding() == samplerBinding)
                        {
                            return static_cast<int32_t>(it.second->getTexBinding());
                        }
                    }
                    return -1;
                };

                ShaderVariant *variants[] = {
                    mCurrentPSVariant.get(), mCurrentVSVariant.get(), mCurrentGSVariant.get(),
                    mCurrentHSVariant.get(), mCurrentDSVariant.get(), mCurrentCSVariant.get()
                };

                for (ShaderVariant *variant : variants)
                {
                    if (variant == nullptr)
                    {
                        continue;
                    }

                    int32_t unit = search(variant->getShaderSamplerParams());
                    if (unit >= 0)
                    {
                        return static_cast<uint32_t>(unit);
                    }
                }

                return samplerBinding;
            };

            do
            {
                for (uint32_t i = 0; i < samplers.size(); ++i)
                {
                    GLuint handle = 0;
                    if (samplers[i] != nullptr && samplers[i]->getRHIState() != nullptr)
                    {
                        handle = static_cast<GLES3SamplerState*>(samplers[i]->getRHIState().get())->GLSampler;
                    }

                    glBindSampler(remapUnit(startSlot + i), handle);
                }
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::bindSamplers");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, startSlot, samplers);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::bindStructuredBuffers(uint32_t startSlot, const ShaderResourceBuffers &buffers)
    {
        if (!mCapabilities.supportsStructuredBuffer)
        {
            T3D_RHI_UNSUPPORTED(supportsStructuredBuffer);
        }

        auto lambda = [this](uint32_t startSlot, const ShaderResourceBuffers &buffers)
        {
            for (uint32_t i = 0; i < buffers.size(); ++i)
            {
                const GLuint handle = getGLBufferHandle(buffers[i].get());
                glBindBufferBase(GL_SHADER_STORAGE_BUFFER, startSlot + i, handle);
            }
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::bindStructuredBuffers");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, startSlot, buffers);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::ensureComputeProgramLinked()
    {
        if (mCurrentComputeProgram == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "ensureComputeProgramLinked: no compute program bound !");
            return T3D_ERR_GLES3_LINK_PROGRAM;
        }

        if (mComputeProgramDirty)
        {
            glLinkProgram(mCurrentComputeProgram);

            GLint linked = 0;
            glGetProgramiv(mCurrentComputeProgram, GL_LINK_STATUS, &linked);
            if (!linked)
            {
                GLint logLen = 0;
                glGetProgramiv(mCurrentComputeProgram, GL_INFO_LOG_LENGTH, &logLen);
                if (logLen > 0)
                {
                    TArray<char> log(logLen + 1, 0);
                    glGetProgramInfoLog(mCurrentComputeProgram, logLen, nullptr, log.data());
                    T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "Compute program link error: %s", log.data());
                }
                return T3D_ERR_GLES3_LINK_PROGRAM;
            }

            mComputeProgramDirty = false;
        }

        glUseProgram(mCurrentComputeProgram);
        bindPendingUniformBlocks(mCurrentComputeProgram);
        setupSamplerBindings(mCurrentComputeProgram);

        GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::ensureComputeProgramLinked");
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::compileGLSLShader(GLenum shaderType, const String &source, GLuint &outHandle, const char *stageName)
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
                    T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "%s shader compile error: %s", stageName, log.data());
                }
                GL_SAFE_DELETE_SHADER(outHandle);
                ret = T3D_ERR_GLES3_COMPILE_SHADER;
                break;
            }

            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::compileGLSLShader");
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    void GLES3Context::detachShaderStage(GLuint program, GLuint shader)
    {
        // 程序对象是跨材质复用的，同一个阶段挂上第二个 shader 会被 GL 以
        // GL_INVALID_OPERATION 拒掉，链接时用的还是上一个，画面自然不对。
        // 切材质（比如从场景着色器切到后处理着色器）每帧都会走到这里
        GLint stage = 0;
        glGetShaderiv(shader, GL_SHADER_TYPE, &stage);

        GLint count = 0;
        glGetProgramiv(program, GL_ATTACHED_SHADERS, &count);
        if (count <= 0)
        {
            return;
        }

        TArray<GLuint> attached(count, 0);
        glGetAttachedShaders(program, count, nullptr, attached.data());

        for (GLuint attachedShader : attached)
        {
            if (attachedShader == 0)
            {
                continue;
            }

            GLint attachedStage = 0;
            glGetShaderiv(attachedShader, GL_SHADER_TYPE, &attachedStage);
            if (attachedStage == stage)
            {
                glDetachShader(program, attachedShader);
            }
        }
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::attachGraphicsShader(ShaderVariant *shader, ShaderVariantPtr &currentVariant)
    {
        ShaderVariantPtr *slot = &currentVariant;

        if (shader == nullptr)
        {
            auto lambda = [this, slot]()
            {
                *slot = nullptr;
                return T3D_OK;
            };
            return ENQUEUE_UNIQUE_COMMAND(lambda);
        }

        auto lambda = [this](const ShaderVariantPtr &variant, ShaderVariantPtr *slot) -> TResult
        {
            TResult ret = T3D_OK;

            do
            {
                *slot = variant;

                const GLuint shaderHandle = getGLShaderHandle(variant.get());
                if (shaderHandle == 0)
                {
                    T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "attachGraphicsShader : shader has no RHI object !");
                    ret = T3D_ERR_INVALID_POINTER;
                    break;
                }

                if (mCurrentProgram == 0)
                {
                    mCurrentProgram = glCreateProgram();
                }

                detachShaderStage(mCurrentProgram, shaderHandle);

                glAttachShader(mCurrentProgram, shaderHandle);
                mProgramDirty = true;
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::attachGraphicsShader");
            } while (false);

            return ret;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, ShaderVariantPtr(shader), slot);
    }

    //--------------------------------------------------------------------------

    GLuint GLES3Context::getGLBufferHandle(RenderBuffer *buffer) const
    {
        if (buffer == nullptr || buffer->getRHIResource() == nullptr)
        {
            return 0;
        }

        switch (buffer->getRHIResource()->getResourceType())
        {
        case RHIResource::ResourceType::kVertexBuffer:
            return static_cast<GLES3VertexBuffer*>(buffer->getRHIResource().get())->GLBuffer;
        case RHIResource::ResourceType::kIndexBuffer:
            return static_cast<GLES3IndexBuffer*>(buffer->getRHIResource().get())->GLBuffer;
        case RHIResource::ResourceType::kConstantBuffer:
            return static_cast<GLES3ConstantBuffer*>(buffer->getRHIResource().get())->GLBuffer;
        case RHIResource::ResourceType::kStructuredBuffer:
            return static_cast<GLES3StructuredBuffer*>(buffer->getRHIResource().get())->GLBuffer;
        default:
            break;
        }

        return 0;
    }

    //--------------------------------------------------------------------------

    bool GLES3Context::getGLImageInfo(RenderBuffer *buffer, GLuint &outTex, GLenum &outFormat, GLboolean &outLayered) const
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
                GLES3PixelBuffer1D *pb = static_cast<GLES3PixelBuffer1D*>(buffer->getRHIResource().get());
                outTex = pb->GLTexture;
                outFormat = pb->GLInternalFormat;
                outLayered = GL_FALSE;
                return true;
            }
        case RHIResource::ResourceType::kPixelBuffer2D:
            {
                GLES3PixelBuffer2D *pb = static_cast<GLES3PixelBuffer2D*>(buffer->getRHIResource().get());
                if (pb->GLMSAACount > 1)
                {
                    outTex = 0;
                }
                else
                {
                    outTex = pb->GLTexture;
                }
                outFormat = pb->GLInternalFormat;
                outLayered = GL_FALSE;
                return true;
            }
        case RHIResource::ResourceType::kPixelBuffer3D:
            {
                GLES3PixelBuffer3D *pb = static_cast<GLES3PixelBuffer3D*>(buffer->getRHIResource().get());
                outTex = pb->GLTexture;
                outFormat = pb->GLInternalFormat;
                outLayered = GL_TRUE;
                return true;
            }
        default:
            break;
        }

        return false;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::validateIndirectArgs(RenderBuffer *argsBuffer, size_t argsOffset, size_t argsSize)
    {
        if (argsBuffer == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "Indirect args buffer is null !");
            return T3D_ERR_INVALID_POINTER;
        }

        if ((argsBuffer->getGPUAccess() & kGPUIndirectArgs) == 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "Indirect args buffer was not created with kGPUIndirectArgs !");
            return T3D_ERR_INVALID_PARAM;
        }

        if ((argsOffset % 4) != 0)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "Indirect args offset [%zu] must be a multiple of 4 !", argsOffset);
            return T3D_ERR_INVALID_PARAM;
        }

        if (argsOffset + argsSize > argsBuffer->getGPUSizeInBytes())
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "Indirect args offset [%zu] + size [%zu] exceeds buffer size [%zu] !",
                argsOffset, argsSize, argsBuffer->getGPUSizeInBytes());
            return T3D_ERR_OUT_OF_BOUND;
        }

        if (argsBuffer->getRHIResource() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "Indirect args buffer has no RHI resource, is it loaded ?");
            return T3D_ERR_INVALID_POINTER;
        }

        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::resolveBlitEndpoint(Texture *tex, bool asSource, BlitEndpoint &out)
    {
        if (tex == nullptr || tex->getPixelBuffer() == nullptr
            || tex->getPixelBuffer()->getRHIResource() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "blit : texture has no RHI resource !");
            return T3D_ERR_INVALID_POINTER;
        }

        const TEXTURE_TYPE type = tex->getTextureType();
        if (type == TEXTURE_TYPE::TT_2D || type == TEXTURE_TYPE::TT_RENDER_TEXTURE)
        {
            Texture2D *tex2D = static_cast<Texture2D*>(tex);
            PixelBuffer2D *pb = static_cast<PixelBuffer2D*>(tex2D->getPixelBuffer());
            GLES3PixelBuffer2D *glPB = static_cast<GLES3PixelBuffer2D*>(pb->getRHIResource().get());
            const auto &desc = pb->getDescriptor();

            out.texture = glPB->GLTexture;
            out.target = desc.cubemap ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;
            out.fbo = glPB->GLFBO;
            out.resolveFbo = glPB->GLResolveFBO;
            out.resolveTex = glPB->GLResolveTex;
            out.pixelBuffer = glPB;
            out.width = tex2D->getWidth();
            out.height = tex2D->getHeight();
            out.mipLevels = std::max<uint32_t>(1u, desc.mipmaps);
            out.arraySize = std::max<uint32_t>(1u, desc.arraySize);
            out.sampleCount = glPB->GLMSAACount;
            out.isWindow = false;
            out.isDepth = PixelFormatUtil::isDepthFormat(desc.format);
            out.needsScratchFbo = (glPB->GLFBO == 0);
        }
        else if (type == TEXTURE_TYPE::TT_CUBE)
        {
            PixelBufferCubemap *pb = static_cast<PixelBufferCubemap*>(tex->getPixelBuffer());
            GLES3PixelBufferCubemap *glPB = static_cast<GLES3PixelBufferCubemap*>(pb->getRHIResource().get());
            const auto &desc = pb->getDescriptor();

            out.texture = glPB->GLTexture;
            out.target = GL_TEXTURE_CUBE_MAP;
            out.fbo = 0;
            out.resolveFbo = 0;
            out.resolveTex = 0;
            out.width = desc.width;
            out.height = desc.height;
            out.mipLevels = std::max<uint32_t>(1u, desc.mipmaps);
            out.arraySize = PixelBufferCubemap::FACE_COUNT;
            out.sampleCount = 1;
            out.isWindow = false;
            out.isDepth = PixelFormatUtil::isDepthFormat(desc.format);
            out.needsScratchFbo = true;
        }
        else
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "blit : unsupported texture type [%d] !", static_cast<int32_t>(type));
            return T3D_ERR_GLES3_UNSUPPORTED_OPERATION;
        }

        (void)asSource;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::resolveBlitEndpoint(RenderTarget *rt, bool asSource, BlitEndpoint &out)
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
            out.width = rt->getRenderWindow()->getDescriptor().Width;
            out.height = rt->getRenderWindow()->getDescriptor().Height;
            out.mipLevels = 1;
            out.arraySize = 1;
            out.sampleCount = 1;
            out.isWindow = true;
            out.isDepth = false;
            out.needsScratchFbo = false;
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

        T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "blit : render target has no color or depth attachment !");
        return T3D_ERR_INVALID_PARAM;
    }

    //--------------------------------------------------------------------------

    void GLES3Context::unbindTextureUnits()
    {
        const int unitCount = static_cast<int>(mMaxTextureImageUnits);
        for (int i = 0; i < unitCount; ++i)
        {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, 0);
            glBindTexture(GL_TEXTURE_3D, 0);
            glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
            if (mGLESMinor >= 1)
            {
                glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, 0);
            }
            glBindSampler(i, 0);
        }
        glActiveTexture(GL_TEXTURE0);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::doBlit(const BlitEndpoint &src, const BlitEndpoint &dst,
        const Vector3 &srcOffset, const Vector3 &size, const Vector3 &dstOffset,
        const TextureSubresource &srcSubresource, const TextureSubresource &dstSubresource)
    {
        TResult ret = T3D_OK;

        do
        {
            unbindTextureUnits();

            TextureSubresource resolvedSrc {}, resolvedDst {};
            if (!srcSubresource.resolve(src.mipLevels, src.arraySize, resolvedSrc)
                || !dstSubresource.resolve(dst.mipLevels, dst.arraySize, resolvedDst))
            {
                ret = T3D_ERR_OUT_OF_BOUND;
                break;
            }
            if (resolvedSrc.sliceCount != resolvedDst.sliceCount
                || resolvedSrc.mipCount != resolvedDst.mipCount)
            {
                ret = T3D_ERR_INVALID_PARAM;
                break;
            }

            const bool isFullCopy = (size == Vector3::ZERO);
            const bool multiMip = resolvedSrc.mipCount > 1;

            GLint prevFBO = 0;
            glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFBO);

            const bool useSrcScratch = !src.isWindow && (src.needsScratchFbo || src.target == GL_TEXTURE_CUBE_MAP
                || resolvedSrc.mipLevel > 0 || multiMip);
            const bool useDstScratch = !dst.isWindow && (dst.needsScratchFbo || dst.target == GL_TEXTURE_CUBE_MAP
                || resolvedDst.mipLevel > 0 || multiMip);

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

            if (src.sampleCount > 1)
            {
                if (src.resolveFbo == 0 || src.resolveTex == 0)
                {
                    T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "blit : MSAA source has no resolve FBO !");
                    glBindFramebuffer(GL_FRAMEBUFFER, prevFBO);
                    ret = T3D_ERR_GLES3_UNSUPPORTED_OPERATION;
                    break;
                }

                if (src.pixelBuffer != nullptr)
                {
                    ensureResolveUpToDate(src.pixelBuffer);
                }
                else
                {
                    glBindFramebuffer(GL_READ_FRAMEBUFFER, src.fbo);
                    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, src.resolveFbo);
                    glBlitFramebuffer(0, 0, (GLint)src.width, (GLint)src.height,
                        0, 0, (GLint)src.width, (GLint)src.height,
                        GL_COLOR_BUFFER_BIT, GL_NEAREST);
                }
                readFBO = src.resolveFbo;
            }

            const GLbitfield mask = (src.isDepth || dst.isDepth)
                ? (GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT)
                : GL_COLOR_BUFFER_BIT;

            for (uint32_t m = 0; m < resolvedSrc.mipCount && T3D_SUCCEEDED(ret); ++m)
            {
                const uint32_t srcMip = resolvedSrc.mipLevel + m;
                const uint32_t dstMip = resolvedDst.mipLevel + m;
                const uint32_t srcMipW = TextureSubresource::getMipSize(src.width, srcMip);
                const uint32_t srcMipH = TextureSubresource::getMipSize(src.height, srcMip);
                const uint32_t dstMipW = TextureSubresource::getMipSize(dst.width, dstMip);
                const uint32_t dstMipH = TextureSubresource::getMipSize(dst.height, dstMip);
                const bool mipFullCopy = isFullCopy || multiMip;
                const uint32_t copySrcW = mipFullCopy
                    ? (multiMip ? srcMipW : (srcMipW - std::min(static_cast<uint32_t>(srcOffset.x()), srcMipW)))
                    : static_cast<uint32_t>(size.x());
                const uint32_t copySrcH = mipFullCopy
                    ? (multiMip ? srcMipH : (srcMipH - std::min(static_cast<uint32_t>(srcOffset.y()), srcMipH)))
                    : static_cast<uint32_t>(size.y());
                const uint32_t copyDstW = mipFullCopy
                    ? (multiMip ? dstMipW : (dstMipW - std::min(static_cast<uint32_t>(dstOffset.x()), dstMipW)))
                    : copySrcW;
                const uint32_t copyDstH = mipFullCopy
                    ? (multiMip ? dstMipH : (dstMipH - std::min(static_cast<uint32_t>(dstOffset.y()), dstMipH)))
                    : copySrcH;

                if (copySrcW == 0 || copySrcH == 0 || copyDstW == 0 || copyDstH == 0)
                {
                    T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "blit : copy size is zero !");
                    ret = T3D_ERR_INVALID_PARAM;
                    break;
                }

                GLint srcX0 = multiMip ? 0 : static_cast<GLint>(srcOffset.x());
                GLint srcY0 = multiMip ? 0 : static_cast<GLint>(srcOffset.y());
                GLint srcX1 = srcX0 + static_cast<GLint>(copySrcW);
                GLint srcY1 = srcY0 + static_cast<GLint>(copySrcH);

                GLint dstX0 = multiMip ? 0 : static_cast<GLint>(dstOffset.x());
                GLint dstY0 = multiMip ? 0 : static_cast<GLint>(dstOffset.y());
                GLint dstX1 = dstX0 + static_cast<GLint>(copyDstW);
                GLint dstY1 = dstY0 + static_cast<GLint>(copyDstH);

                if (!src.isWindow && dst.isWindow)
                {
                    GLint tmp = srcY0;
                    srcY0 = srcY1;
                    srcY1 = tmp;

                    dstY0 = static_cast<GLint>(dstMipH) - static_cast<GLint>(dstOffset.y() + copyDstH);
                    dstY1 = static_cast<GLint>(dstMipH) - static_cast<GLint>(dstOffset.y());
                }
                else if (src.isWindow && !dst.isWindow)
                {
                    srcY0 = static_cast<GLint>(srcMipH) - static_cast<GLint>(srcOffset.y());
                    srcY1 = static_cast<GLint>(srcMipH) - static_cast<GLint>(srcOffset.y() + copySrcH);
                }

                const bool isScaled = (copySrcW != copyDstW || copySrcH != copyDstH);
                const GLenum filter = (!src.isDepth && !dst.isDepth && isScaled) ? GL_LINEAR : GL_NEAREST;

                for (uint32_t i = 0; i < resolvedSrc.sliceCount; ++i)
                {
                    if (useSrcScratch)
                    {
                        glBindFramebuffer(GL_FRAMEBUFFER, mScratchReadFBO);
                        const GLenum target = (src.target == GL_TEXTURE_CUBE_MAP)
                            ? (GL_TEXTURE_CUBE_MAP_POSITIVE_X + resolvedSrc.firstSlice + i)
                            : GL_TEXTURE_2D;
                        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, target, src.texture, static_cast<GLint>(srcMip));
                        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                        {
                            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "blit : scratch read FBO is incomplete !");
                            ret = T3D_ERR_GLES3_CREATE_FBO;
                            break;
                        }
                    }

                    if (useDstScratch)
                    {
                        glBindFramebuffer(GL_FRAMEBUFFER, mScratchDrawFBO);
                        const GLenum target = (dst.target == GL_TEXTURE_CUBE_MAP)
                            ? (GL_TEXTURE_CUBE_MAP_POSITIVE_X + resolvedDst.firstSlice + i)
                            : GL_TEXTURE_2D;
                        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, target, dst.texture, static_cast<GLint>(dstMip));
                        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                        {
                            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "blit : scratch draw FBO is incomplete !");
                            ret = T3D_ERR_GLES3_CREATE_FBO;
                            break;
                        }
                    }

                    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFBO);
                    if (!src.isDepth)
                    {
                        glReadBuffer((src.isWindow || readFBO == 0) ? GL_BACK : GL_COLOR_ATTACHMENT0);
                    }

                    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFBO);
                    if (!dst.isDepth)
                    {
                        const GLenum drawBuf = (dst.isWindow || drawFBO == 0) ? GL_BACK : GL_COLOR_ATTACHMENT0;
                        glDrawBuffers(1, &drawBuf);
                    }

                    glBlitFramebuffer(srcX0, srcY0, srcX1, srcY1, dstX0, dstY0, dstX1, dstY1, mask, filter);
                }
            }

            if (T3D_SUCCEEDED(ret))
            {
                markResolveDirty(dst.pixelBuffer);
            }

            if (readFBO != 0)
            {
                GLenum discards[] = { static_cast<GLenum>(
                    src.isDepth ? GL_DEPTH_ATTACHMENT : GL_COLOR_ATTACHMENT0) };
                glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 1, discards);
            }

            glBindFramebuffer(GL_FRAMEBUFFER, prevFBO);
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::doBlit");
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    ReadbackHandle GLES3Context::allocReadbackRequest(RenderBuffer *src, bool isTexture, ReadbackRequest *&outRequest)
    {
        outRequest = nullptr;

        if (src == nullptr || src->getRHIResource() == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "readback : source buffer is null or has no RHI resource !");
            return ReadbackHandle::invalid();
        }

        if ((src->getCPUAccessMode() & kCPURead) != kCPURead)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "readback : source was not created with kCPURead, "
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
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "map : resource type [%d] is not a texture, use the buffer overload !", (int32_t)type);
            return ReadbackHandle::invalid();
        }

        if (!isTexture && !isLinearResource)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "map : resource type [%d] is not a linear buffer, use the texture overload !", (int32_t)type);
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

    TResult GLES3Context::finishReadback(ReadbackHandle handle, Buffer &dst)
    {
        auto itr = mPendingReadbacks.find(handle.index);
        if (!handle.isValid() || itr == mPendingReadbacks.end()
            || itr->second.Handle.generation != handle.generation)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "unmap : invalid or already consumed readback handle !");
            return T3D_ERR_INVALID_PARAM;
        }

        T3D_AGENT.syncRHIThread();

        ReadbackRequest &request = itr->second;
        TResult ret = request.CopyResult;

        if (T3D_OK == ret && !request.CopyRecorded)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "unmap : copy command has not been executed. "
                "map must be called inside onRender, unmap inside onPostRender !");
            ret = T3D_ERR_FAIL;
        }

        if (T3D_OK == ret)
        {
            auto lambda = [this](ReadbackRequest *request, Buffer *dst) -> TResult
            {
                glBindBuffer(GL_COPY_READ_BUFFER, request->Staging);
                void *mapped = glMapBufferRange(GL_COPY_READ_BUFFER, 0,
                    (GLsizeiptr)request->TotalBytes, GL_MAP_READ_BIT);
                if (mapped == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "unmap : failed to map staging buffer !");
                    glBindBuffer(GL_COPY_READ_BUFFER, 0);
                    request->CopyResult = T3D_ERR_GLES3_MAP_BUFFER;
                    return request->CopyResult;
                }

                memcpy(dst->Data, mapped, request->TotalBytes);
                glUnmapBuffer(GL_COPY_READ_BUFFER);
                glBindBuffer(GL_COPY_READ_BUFFER, 0);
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

        GL_SAFE_DELETE_BUFFER(request.Staging);
        mPendingReadbacks.erase(itr);

        if (T3D_FAILED(ret))
        {
            dst.release();
        }

        return ret;
    }

    //--------------------------------------------------------------------------

    namespace
    {
        /// KHR_debug 要求 label / message 短于 GL_MAX_LABEL_LENGTH（至少 256）
        const size_t kMaxGLLabelLength = 255;

        bool hasGLExtension(const char *name)
        {
            GLint numExt = 0;
            glGetIntegerv(GL_NUM_EXTENSIONS, &numExt);
            for (GLint i = 0; i < numExt; ++i)
            {
                const char *ext = reinterpret_cast<const char *>(glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)));
                if (ext != nullptr && strcmp(ext, name) == 0)
                {
                    return true;
                }
            }
            return false;
        }
    }

    //--------------------------------------------------------------------------

    void GLES3Context::fillQueryCapabilities()
    {
        const bool has32 = (mGLESMajor > 3) || (mGLESMajor == 3 && mGLESMinor >= 2);

        // ES 3.0 核心只有 ANY_SAMPLES_PASSED，拿不到样本数
        mCapabilities.supportsOcclusionQuery = false;
        mCapabilities.supportsBinaryOcclusionQuery = true;
        mCapabilities.supportsPipelineStatisticsQuery = false;
        mCapabilities.supportsPredication = false;

        mGLQueryCounter = nullptr;
        mGLGetQueryObjectui64v = nullptr;
        if (hasGLExtension("GL_EXT_disjoint_timer_query"))
        {
            mGLQueryCounter = reinterpret_cast<PFNGLQUERYCOUNTEREXTPROC>(eglGetProcAddress("glQueryCounterEXT"));
            mGLGetQueryObjectui64v = reinterpret_cast<PFNGLGETQUERYOBJECTUI64VEXTPROC>(eglGetProcAddress("glGetQueryObjectui64vEXT"));
        }
        mCapabilities.supportsTimestampQuery = (mGLQueryCounter != nullptr && mGLGetQueryObjectui64v != nullptr);

        // 纹理清除不在 ES 核心里。先试 EXT，再试无后缀的核心名（部分桌面 ES 驱动这样导出）
        mGLClearTexImage = reinterpret_cast<ClearTexImageProc>(eglGetProcAddress("glClearTexImageEXT"));
        if (mGLClearTexImage == nullptr)
        {
            mGLClearTexImage = reinterpret_cast<ClearTexImageProc>(eglGetProcAddress("glClearTexImage"));
        }
        mCapabilities.supportsUnorderedAccessClear = (mGLClearTexImage != nullptr);

        // ES 3.2 核心带 KHR_debug（无后缀入口），更早的版本走 GL_KHR_debug 扩展（KHR 后缀入口）
        mGLPushDebugGroup = nullptr;
        mGLPopDebugGroup = nullptr;
        mGLDebugMessageInsert = nullptr;
        mGLObjectLabel = nullptr;
        if (has32)
        {
            mGLPushDebugGroup = reinterpret_cast<PFNGLPUSHDEBUGGROUPKHRPROC>(eglGetProcAddress("glPushDebugGroup"));
            mGLPopDebugGroup = reinterpret_cast<PFNGLPOPDEBUGGROUPKHRPROC>(eglGetProcAddress("glPopDebugGroup"));
            mGLDebugMessageInsert = reinterpret_cast<PFNGLDEBUGMESSAGEINSERTKHRPROC>(eglGetProcAddress("glDebugMessageInsert"));
            mGLObjectLabel = reinterpret_cast<PFNGLOBJECTLABELKHRPROC>(eglGetProcAddress("glObjectLabel"));
        }
        if ((mGLPushDebugGroup == nullptr || mGLPopDebugGroup == nullptr
                || mGLDebugMessageInsert == nullptr || mGLObjectLabel == nullptr)
            && hasGLExtension("GL_KHR_debug"))
        {
            mGLPushDebugGroup = reinterpret_cast<PFNGLPUSHDEBUGGROUPKHRPROC>(eglGetProcAddress("glPushDebugGroupKHR"));
            mGLPopDebugGroup = reinterpret_cast<PFNGLPOPDEBUGGROUPKHRPROC>(eglGetProcAddress("glPopDebugGroupKHR"));
            mGLDebugMessageInsert = reinterpret_cast<PFNGLDEBUGMESSAGEINSERTKHRPROC>(eglGetProcAddress("glDebugMessageInsertKHR"));
            mGLObjectLabel = reinterpret_cast<PFNGLOBJECTLABELKHRPROC>(eglGetProcAddress("glObjectLabelKHR"));
        }
        mHasDebugAnnotation = mGLPushDebugGroup != nullptr && mGLPopDebugGroup != nullptr
            && mGLDebugMessageInsert != nullptr && mGLObjectLabel != nullptr;
        mCapabilities.supportsDebugAnnotations = mHasDebugAnnotation;

        // 与 GL4 一样没有只读深度视图，只读目标上强制关闭深度 / 模板写掩码
        mCapabilities.supportsReadOnlyDepthStencil = true;

        // ES 核心没有双源混合，着色器里还要 #extension GL_EXT_blend_func_extended 并声明 index = 1 的输出
        mCapabilities.supportsDualSourceBlend = hasGLExtension("GL_EXT_blend_func_extended");

        // GL_EXT_clip_control 将裁剪空间深度统一到 [0, 1] 以支持 Reversed-Z（origin 保持 GL_LOWER_LEFT_EXT = 0x8CA1）
        mGLClipControl = nullptr;
        if (hasGLExtension("GL_EXT_clip_control"))
        {
            mGLClipControl = reinterpret_cast<ClipControlProc>(eglGetProcAddress("glClipControlEXT"));
        }
        if (mGLClipControl != nullptr)
        {
            constexpr GLenum kGLLowerLeftExt = 0x8CA1u;
            constexpr GLenum kGLZeroToOneExt = 0x935Fu;
            mGLClipControl(kGLLowerLeftExt, kGLZeroToOneExt);
            mClipDepthZeroToOne = true;
            mCapabilities.supportsReversedZ = true;
        }
        else
        {
            mClipDepthZeroToOne = false;
            mCapabilities.supportsReversedZ = false;
        }

        T3D_LOG_INFO(LOG_TAG_GLES3RENDERER, "GPU timestamp query (EXT_disjoint_timer_query): %s, debug annotation (KHR_debug): %s, "
            "dual source blend (EXT_blend_func_extended): %s, UAV texture clear (EXT_clear_texture): %s, "
            "clip control / Reversed-Z (EXT_clip_control): %s",
            mCapabilities.supportsTimestampQuery ? "supported" : "not supported",
            mHasDebugAnnotation ? "supported" : "not supported",
            mCapabilities.supportsDualSourceBlend ? "supported" : "not supported",
            mCapabilities.supportsUnorderedAccessClear ? "supported" : "not supported",
            mCapabilities.supportsReversedZ ? "supported" : "not supported");
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::beginDebugGroup(const String &name)
    {
        if (!mHasDebugAnnotation)
        {
            return T3D_OK;
        }

        auto lambda = [this](const String &name)
        {
            const GLsizei length = static_cast<GLsizei>(std::min(name.size(), kMaxGLLabelLength));
            mGLPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION_KHR, 0, length, name.c_str());
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, name);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::endDebugGroup()
    {
        if (!mHasDebugAnnotation)
        {
            return T3D_OK;
        }

        auto lambda = [this]()
        {
            mGLPopDebugGroup();
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setDebugMarker(const String &name)
    {
        if (!mHasDebugAnnotation)
        {
            return T3D_OK;
        }

        auto lambda = [this](const String &name)
        {
            const GLsizei length = static_cast<GLsizei>(std::min(name.size(), kMaxGLLabelLength));
            mGLDebugMessageInsert(GL_DEBUG_SOURCE_APPLICATION_KHR, GL_DEBUG_TYPE_MARKER_KHR, 0,
                GL_DEBUG_SEVERITY_NOTIFICATION_KHR, length, name.c_str());
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, name);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::setDebugName(RenderResource *resource)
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

    void GLES3Context::applyDebugName(RHIResource *resource, const String &name)
    {
        if (!mHasDebugAnnotation || resource == nullptr)
        {
            return;
        }

        auto label = [this](GLenum identifier, GLuint object, const String &text)
        {
            if (object == 0)
            {
                return;
            }
            const GLsizei length = static_cast<GLsizei>(std::min(text.size(), kMaxGLLabelLength));
            mGLObjectLabel(identifier, object, length, text.c_str());
        };

        switch (resource->getResourceType())
        {
        case RHIResource::ResourceType::kVertexBuffer:
            label(GL_BUFFER_KHR, static_cast<GLES3VertexBuffer *>(resource)->GLBuffer, name);
            break;
        case RHIResource::ResourceType::kIndexBuffer:
            label(GL_BUFFER_KHR, static_cast<GLES3IndexBuffer *>(resource)->GLBuffer, name);
            break;
        case RHIResource::ResourceType::kConstantBuffer:
            label(GL_BUFFER_KHR, static_cast<GLES3ConstantBuffer *>(resource)->GLBuffer, name);
            break;
        case RHIResource::ResourceType::kStructuredBuffer:
            {
                GLES3StructuredBuffer *buffer = static_cast<GLES3StructuredBuffer *>(resource);
                label(GL_BUFFER_KHR, buffer->GLBuffer, name);
                label(GL_BUFFER_KHR, buffer->GLCounterBuffer, name + " Counter");
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer1D:
            label(GL_TEXTURE, static_cast<GLES3PixelBuffer1D *>(resource)->GLTexture, name);
            break;
        case RHIResource::ResourceType::kPixelBuffer2D:
            {
                GLES3PixelBuffer2D *buffer = static_cast<GLES3PixelBuffer2D *>(resource);
                label(GL_TEXTURE, buffer->GLTexture, name);
                label(GL_FRAMEBUFFER, buffer->GLFBO, name + " FBO");
                label(GL_TEXTURE, buffer->GLResolveTex, name + " Resolve");
                label(GL_FRAMEBUFFER, buffer->GLResolveFBO, name + " Resolve FBO");
            }
            break;
        case RHIResource::ResourceType::kPixelBuffer3D:
            label(GL_TEXTURE, static_cast<GLES3PixelBuffer3D *>(resource)->GLTexture, name);
            break;
        case RHIResource::ResourceType::kPixelBufferCubemap:
            label(GL_TEXTURE, static_cast<GLES3PixelBufferCubemap *>(resource)->GLTexture, name);
            break;
        default:
            // glGenQueries 出来的名字在第一次 begin 之前还不是对象，glObjectLabel 会报 INVALID_VALUE，查询不命名
            break;
        }
    }

    //--------------------------------------------------------------------------

    RHIQueryPtr GLES3Context::createQuery(QueryType type)
    {
        if (!mCapabilities.checkQueryType(LOG_TAG_GLES3RENDERER, type))
        {
            return nullptr;
        }

        GLES3QueryPtr query = GLES3Query::create(type);
        switch (type)
        {
        case QueryType::kBinaryOcclusion:
            query->GLTarget = GL_ANY_SAMPLES_PASSED;
            break;
        case QueryType::kTimestamp:
            query->GLTarget = GL_TIMESTAMP_EXT;
            break;
        default:
            return nullptr;
        }

        auto lambda = [](const GLES3QueryPtr &query)
        {
            glGenQueries(1, &query->GLQuery);
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::createQuery");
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

    TResult GLES3Context::beginQuery(RHIQuery *query)
    {
        if (query == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "beginQuery : query is null !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mInRender)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "beginQuery : must be called between beginRender and endRender !");
            return T3D_ERR_INVALID_PARAM;
        }

        const QueryType type = query->getQueryType();
        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            if (mActiveOcclusionQuery != nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER,
                    "beginQuery : nested occlusion query is not allowed while another %s query is active !",
                    getQueryTypeName(mActiveOcclusionQuery->getQueryType()));
                return T3D_ERR_INVALID_PARAM;
            }
        }

        if (!query->markBegin(LOG_TAG_GLES3RENDERER))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        GLES3QueryPtr esQuery(static_cast<GLES3Query *>(query));
        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            mActiveOcclusionQuery = esQuery;
        }

        auto lambda = [](const GLES3QueryPtr &query)
        {
            glBeginQuery(query->GLTarget, query->GLQuery);
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::beginQuery");
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, esQuery);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::endQuery(RHIQuery *query)
    {
        if (query == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "endQuery : query is null !");
            return T3D_ERR_INVALID_PARAM;
        }

        if (!mInRender)
        {
            T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER, "endQuery : must be called between beginRender and endRender !");
            return T3D_ERR_INVALID_PARAM;
        }

        const QueryType type = query->getQueryType();
        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            if (mActiveOcclusionQuery.get() != query)
            {
                T3D_LOG_ERROR(LOG_TAG_GLES3RENDERER,
                    "endQuery : %s query does not match currently active occlusion query !",
                    getQueryTypeName(type));
                return T3D_ERR_INVALID_PARAM;
            }
        }

        uint32_t serial = 0;
        if (!query->markEnd(LOG_TAG_GLES3RENDERER, serial))
        {
            return T3D_ERR_INVALID_PARAM;
        }

        if (type == QueryType::kOcclusion || type == QueryType::kBinaryOcclusion)
        {
            mActiveOcclusionQuery = nullptr;
        }

        auto lambda = [this](const GLES3QueryPtr &query, uint32_t serial)
        {
            if (query->getQueryType() == QueryType::kTimestamp)
            {
                mGLQueryCounter(query->GLQuery, GL_TIMESTAMP_EXT);
            }
            else
            {
                glEndQuery(query->GLTarget);
            }
            GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::endQuery");

            PendingQuery &pending = mPendingQueries[query.get()];
            pending.Query = query;
            pending.Serial = serial;
            pending.Disjoint = false;
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, GLES3QueryPtr(static_cast<GLES3Query *>(query)), serial);
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::beginRender()
    {
        mInRender = true;
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult GLES3Context::endRender()
    {
        GLES3QueryPtr unclosedOcc = mActiveOcclusionQuery;
        uint32_t unclosedOccSerial = 0;
        if (unclosedOcc != nullptr)
        {
            if (unclosedOcc->isActive())
            {
                unclosedOcc->markEnd(LOG_TAG_GLES3RENDERER, unclosedOccSerial);
            }
            T3D_LOG_WARNING(LOG_TAG_GLES3RENDERER,
                "endRender : %s query was still active across frame boundary; ending and invalidating serial %u !",
                getQueryTypeName(unclosedOcc->getQueryType()), unclosedOccSerial);
            mActiveOcclusionQuery = nullptr;
        }

        mInRender = false;

        auto lambda = [this](const GLES3QueryPtr &occ, uint32_t occSerial)
        {
            if (occ != nullptr)
            {
                glEndQuery(occ->GLTarget);
                GL_CHECK_ERROR(LOG_TAG_GLES3RENDERER, "GLES3Context::endRender(discardQuery)");
                mPendingQueries.erase(occ.get());
                if (occSerial != 0)
                {
                    occ->publish(occSerial, QueryStatus::kInvalid, QueryResult());
                }
            }
            pollQueries();
            return T3D_OK;
        };

        return ENQUEUE_UNIQUE_COMMAND(lambda, unclosedOcc, unclosedOccSerial);
    }

    //--------------------------------------------------------------------------

    void GLES3Context::pollQueries()
    {
        if (mPendingQueries.empty())
        {
            return;
        }

        // GPU_DISJOINT 读一次清一次：置位说明从上次读到现在 GPU 计时被打断过，
        // 这期间所有还没取回的时间戳都不可信，先全部打上作废标记
        if (mCapabilities.supportsTimestampQuery)
        {
            GLint disjoint = 0;
            glGetIntegerv(GL_GPU_DISJOINT_EXT, &disjoint);
            if (disjoint != 0)
            {
                for (auto &item : mPendingQueries)
                {
                    if (item.second.Query->getQueryType() == QueryType::kTimestamp)
                    {
                        item.second.Disjoint = true;
                    }
                }
            }
        }

        auto itr = mPendingQueries.begin();
        while (itr != mPendingQueries.end())
        {
            GLES3Query *query = itr->second.Query.get();

            GLuint ready = GL_FALSE;
            glGetQueryObjectuiv(query->GLQuery, GL_QUERY_RESULT_AVAILABLE, &ready);
            if (ready == GL_FALSE)
            {
                ++itr;
                continue;
            }

            QueryResult result;
            result.type = query->getQueryType();
            QueryStatus status = QueryStatus::kReady;

            if (result.type == QueryType::kTimestamp)
            {
                GLuint64 value = 0;
                mGLGetQueryObjectui64v(query->GLQuery, GL_QUERY_RESULT, &value);
                result.timestamp = value;
                if (itr->second.Disjoint)
                {
                    status = QueryStatus::kDisjoint;
                }
            }
            else
            {
                GLuint value = 0;
                glGetQueryObjectuiv(query->GLQuery, GL_QUERY_RESULT, &value);
                result.samplesPassed = (value != 0) ? 1 : 0;
            }

            query->publish(itr->second.Serial, status, result);
            itr = mPendingQueries.erase(itr);
        }
    }

    //--------------------------------------------------------------------------
}
