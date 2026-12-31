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


#include "T3DGL4RenderWindow.h"
#include "T3DGL4Error.h"
#include "T3DGL4Renderer.h"
#include "T3DGL4Context.h"


namespace Tiny3D
{
    //--------------------------------------------------------------------------

    GL4RenderWindowPtr GL4RenderWindow::create(RenderWindow *renderWindow)
    {
        GL4RenderWindowPtr window = T3D_NEW GL4RenderWindow();
        if (window && !window->init(renderWindow))
        {
            window = nullptr;
        }
        return window;
    }

    //--------------------------------------------------------------------------

    GL4RenderWindow::GL4RenderWindow()
    {
    }

    //--------------------------------------------------------------------------

    GL4RenderWindow::~GL4RenderWindow()
    {
        releaseGLObjects({{GLObjectType::kRenderbuffer, GLDepthRBO}});

#if defined(T3D_OS_WINDOWS)
        if (GLContext != nullptr)
        {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(GLContext);
            GLContext = nullptr;

            GL4Renderer *renderer = GL4Renderer::getInstancePtr();
            RHIContextPtr ctx = (renderer != nullptr) ? renderer->getContext() : nullptr;
            if (ctx != nullptr)
            {
                static_cast<GL4Context *>(ctx.get())->makeDummyCurrent();
            }
        }
        GLDeviceContext = nullptr;
#elif defined(T3D_OS_LINUX)
        if (GLContext != nullptr)
        {
            glXMakeCurrent(GLDisplay, None, nullptr);
            glXDestroyContext(GLDisplay, GLContext);
            GLContext = nullptr;

            GL4Renderer *renderer = GL4Renderer::getInstancePtr();
            RHIContextPtr ctx = (renderer != nullptr) ? renderer->getContext() : nullptr;
            if (ctx != nullptr)
            {
                static_cast<GL4Context *>(ctx.get())->makeDummyCurrent();
            }
        }
        GLDisplay = nullptr;
        GLWindow = 0;
#endif
    }

    //--------------------------------------------------------------------------

    bool GL4RenderWindow::init(RenderWindow *renderWindow)
    {
        bool ret = true;

        do
        {
            SysWMInfo info;
            renderWindow->getSystemInfo(info);

            const RenderWindowDesc &desc = renderWindow->getDescriptor();
            mWidth = desc.Width;
            mHeight = desc.Height;

            const uint32_t requestedMSAA = std::max<uint32_t>(desc.MSAA.Count, 1);

#if defined(T3D_OS_WINDOWS)
            GLDeviceContext = (HDC)info.hDC;
            if (GLDeviceContext == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "Invalid HDC from SysWMInfo !");
                ret = false;
                break;
            }

            {
                int pixelFormat = 0;

                // 尝试使用 wglChoosePixelFormatARB 获取 MSAA 像素格式，请求的采样数不支持时逐级减半
                auto wglChoosePF = GL4_CONTEXT->getWglChoosePixelFormatARB();

                if (wglChoosePF != nullptr && requestedMSAA > 1)
                {
                    for (uint32_t samples = requestedMSAA; samples > 1 && pixelFormat == 0; samples >>= 1)
                    {
                        int attribs[] = {
                            WGL_DRAW_TO_WINDOW_ARB, GL_TRUE,
                            WGL_SUPPORT_OPENGL_ARB, GL_TRUE,
                            WGL_DOUBLE_BUFFER_ARB,  GL_TRUE,
                            WGL_PIXEL_TYPE_ARB,     WGL_TYPE_RGBA_ARB,
                            WGL_COLOR_BITS_ARB,     32,
                            WGL_DEPTH_BITS_ARB,     24,
                            WGL_STENCIL_BITS_ARB,   8,
                            WGL_SAMPLE_BUFFERS_ARB, 1,
                            WGL_SAMPLES_ARB,        (int)samples,
                            0
                        };

                        UINT numFormats = 0;
                        if (wglChoosePF(GLDeviceContext, attribs, nullptr, 1, &pixelFormat, &numFormats)
                            && numFormats > 0 && pixelFormat != 0)
                        {
                            T3D_LOG_INFO(LOG_TAG_GL4RENDERER, "MSAA pixel format selected: %ux MSAA requested %ux (format=%d)",
                                samples, requestedMSAA, pixelFormat);
                        }
                        else
                        {
                            pixelFormat = 0;
                        }
                    }

                    if (pixelFormat == 0)
                    {
                        T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "wglChoosePixelFormatARB failed for %ux MSAA, falling back to non-MSAA.", requestedMSAA);
                    }
                }

                // 回退到传统 ChoosePixelFormat（无 MSAA）
                if (pixelFormat == 0)
                {
                    PIXELFORMATDESCRIPTOR pfd = {};
                    pfd.nSize = sizeof(PIXELFORMATDESCRIPTOR);
                    pfd.nVersion = 1;
                    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
                    pfd.iPixelType = PFD_TYPE_RGBA;
                    pfd.cColorBits = 32;
                    pfd.cDepthBits = 24;
                    pfd.cStencilBits = 8;
                    pfd.iLayerType = PFD_MAIN_PLANE;

                    pixelFormat = ChoosePixelFormat(GLDeviceContext, &pfd);
                    if (pixelFormat == 0)
                    {
                        T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "ChoosePixelFormat failed !");
                        ret = false;
                        break;
                    }
                }

                PIXELFORMATDESCRIPTOR pfd = {};
                DescribePixelFormat(GLDeviceContext, pixelFormat, sizeof(pfd), &pfd);
                if (!SetPixelFormat(GLDeviceContext, pixelFormat, &pfd))
                {
                    T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "SetPixelFormat failed !");
                    ret = false;
                    break;
                }
            }

            // 创建 GL 上下文
            HGLRC dummyRC = GL4_CONTEXT->getDummyGLRC();
            auto wglCreateCtxAttribs = GL4_CONTEXT->getWglCreateContextAttribsARB();
            const bool useLoseContextOnReset = GL4_CONTEXT->usesLoseContextOnResetStrategy();

            if (wglCreateCtxAttribs != nullptr)
            {
                int contextFlags = 0;
#if defined(T3D_DEBUG)
                contextFlags |= WGL_CONTEXT_DEBUG_BIT_ARB;
#endif
                // 共享上下文必须与 dummy 上下文采用一致的 reset notification strategy，
                // 否则 WGL_ARB_create_context_robustness 规范会拒绝共享创建。
                auto createWindowCoreContext = [&](bool withLoseOnReset) -> HGLRC
                {
                    int attribs[16] {};
                    int idx = 0;
                    attribs[idx++] = WGL_CONTEXT_MAJOR_VERSION_ARB;
                    attribs[idx++] = 4;
                    attribs[idx++] = WGL_CONTEXT_MINOR_VERSION_ARB;
                    attribs[idx++] = 5;
                    attribs[idx++] = WGL_CONTEXT_FLAGS_ARB;
                    attribs[idx++] = contextFlags;
                    attribs[idx++] = WGL_CONTEXT_PROFILE_MASK_ARB;
                    attribs[idx++] = WGL_CONTEXT_CORE_PROFILE_BIT_ARB;
                    if (withLoseOnReset)
                    {
                        attribs[idx++] = WGL_CONTEXT_RESET_NOTIFICATION_STRATEGY_ARB;
                        attribs[idx++] = WGL_LOSE_CONTEXT_ON_RESET_ARB;
                    }
                    attribs[idx++] = 0;
                    return wglCreateCtxAttribs(GLDeviceContext, dummyRC, attribs);
                };

                GLContext = createWindowCoreContext(useLoseContextOnReset);
                if (GLContext != nullptr)
                {
                    T3D_LOG_INFO(LOG_TAG_GL4RENDERER,
                        "GL context created via wglCreateContextAttribsARB (Core Profile 4.5, resetStrategy=%s, RenderDoc compatible).",
                        useLoseContextOnReset ? "WGL_LOSE_CONTEXT_ON_RESET_ARB" : "default/GL_NO_RESET_NOTIFICATION");
                }
                else
                {
                    const DWORD errCode = ::GetLastError();
                    if (useLoseContextOnReset)
                    {
                        T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                            "wglCreateContextAttribsARB with WGL_LOSE_CONTEXT_ON_RESET_ARB failed (GetLastError=%lu), retrying without reset notification strategy (will downgrade device lost detection).",
                            static_cast<unsigned long>(errCode));
                        GLContext = createWindowCoreContext(false);
                    }

                    if (GLContext == nullptr)
                    {
                        T3D_LOG_WARNING(LOG_TAG_GL4RENDERER,
                            "wglCreateContextAttribsARB failed (GetLastError=%lu), falling back to wglCreateContext (device lost detection will downgrade).",
                            static_cast<unsigned long>(::GetLastError()));
                    }
                }
            }

            if (GLContext == nullptr)
            {
                GLContext = wglCreateContext(GLDeviceContext);
                if (GLContext == nullptr)
                {
                    T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "wglCreateContext failed !");
                    ret = false;
                    break;
                }

                // 回退路径需要 wglShareLists 来共享 GL 对象
                if (dummyRC != nullptr)
                {
                    if (!wglShareLists(dummyRC, GLContext))
                    {
                        T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "wglShareLists failed, GL resources may not be shared !");
                    }
                }
            }

            if (!wglMakeCurrent(GLDeviceContext, GLContext))
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "wglMakeCurrent failed !");
                ret = false;
                break;
            }

#elif defined(T3D_OS_LINUX)
            GLDisplay = (Display *)info.display;
            GLWindow = (::Window)info.window;

            if (GLDisplay == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "Invalid Display from SysWMInfo !");
                ret = false;
                break;
            }

            int screen = DefaultScreen(GLDisplay);

            int attribsFallback[] = {
                GLX_RGBA,
                GLX_RED_SIZE, 8,
                GLX_GREEN_SIZE, 8,
                GLX_BLUE_SIZE, 8,
                GLX_ALPHA_SIZE, 8,
                GLX_DEPTH_SIZE, 24,
                GLX_STENCIL_SIZE, 8,
                GLX_DOUBLEBUFFER,
                None
            };

            XVisualInfo *visualInfo = nullptr;

            // 先尝试带 MSAA 的属性列表，请求的采样数不支持时逐级减半
            for (uint32_t samples = requestedMSAA; samples > 1 && visualInfo == nullptr; samples >>= 1)
            {
                int attribsMSAA[] = {
                    GLX_RGBA,
                    GLX_RED_SIZE, 8,
                    GLX_GREEN_SIZE, 8,
                    GLX_BLUE_SIZE, 8,
                    GLX_ALPHA_SIZE, 8,
                    GLX_DEPTH_SIZE, 24,
                    GLX_STENCIL_SIZE, 8,
                    GLX_DOUBLEBUFFER,
                    GLX_SAMPLE_BUFFERS, 1,
                    GLX_SAMPLES, (int)samples,
                    None
                };

                visualInfo = glXChooseVisual(GLDisplay, screen, attribsMSAA);
                if (visualInfo != nullptr)
                {
                    T3D_LOG_INFO(LOG_TAG_GL4RENDERER, "GLX MSAA visual selected: %ux MSAA requested %ux", samples, requestedMSAA);
                }
            }

            if (visualInfo == nullptr)
            {
                if (requestedMSAA > 1)
                {
                    T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "glXChooseVisual failed for %ux MSAA, falling back to non-MSAA.", requestedMSAA);
                }
                visualInfo = glXChooseVisual(GLDisplay, screen, attribsFallback);
            }
            if (visualInfo == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "glXChooseVisual failed !");
                ret = false;
                break;
            }

            // 与 dummy 上下文共享（通过第三个参数传入）
            GLXContext dummyCtx = GL4_CONTEXT->getDummyGLXContext();
            GLContext = glXCreateContext(GLDisplay, visualInfo, dummyCtx, GL_TRUE);
            XFree(visualInfo);

            if (GLContext == nullptr)
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "glXCreateContext failed !");
                ret = false;
                break;
            }

            if (!glXMakeCurrent(GLDisplay, GLWindow, GLContext))
            {
                T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "glXMakeCurrent failed !");
                ret = false;
                break;
            }
#endif

            // GLAD 只加载一次（init dummy context 时已加载）
            if (!GL4_CONTEXT->isGLADLoaded())
            {
#if defined(T3D_OS_WINDOWS)
                auto combinedLoader = [](const char *name) -> void*
                {
                    void *proc = (void *)wglGetProcAddress(name);
                    if (proc == nullptr
                        || proc == (void *)0x1 || proc == (void *)0x2
                        || proc == (void *)0x3 || proc == (void *)-1)
                    {
                        static HMODULE hGL = LoadLibrary(TEXT("opengl32.dll"));
                        proc = (void *)GetProcAddress(hGL, name);
                    }
                    return proc;
                };
                if (!gladLoadGLLoader((GLADloadproc)+combinedLoader))
#elif defined(T3D_OS_LINUX)
                if (!gladLoadGLLoader((GLADloadproc)glXGetProcAddress))
#endif
                {
                    T3D_LOG_ERROR(LOG_TAG_GL4RENDERER, "gladLoadGLLoader failed !");
                    ret = false;
                    break;
                }
            }

            GL4ContextBase::setupDebugOutput("window");
            GL4_CONTEXT->syncWindowResetNotificationStrategy("window");

            // 垂直同步：交换间隔作用于当前上下文绑定的窗口，扩展不存在时保持驱动默认
            {
                const int interval = desc.IsVsync ? 1 : 0;
                bool vsyncApplied = false;
#if defined(T3D_OS_WINDOWS)
                typedef BOOL (WINAPI *PFN_wglSwapIntervalEXT)(int);
                auto wglSwapInterval = (PFN_wglSwapIntervalEXT)wglGetProcAddress("wglSwapIntervalEXT");
                if (wglSwapInterval != nullptr)
                {
                    vsyncApplied = (wglSwapInterval(interval) != FALSE);
                }
#elif defined(T3D_OS_LINUX)
                typedef void (*PFN_glXSwapIntervalEXT)(Display *, GLXDrawable, int);
                typedef int (*PFN_glXSwapIntervalMESA)(unsigned int);
                auto glXSwapIntervalExt = (PFN_glXSwapIntervalEXT)glXGetProcAddress(
                    (const GLubyte *)"glXSwapIntervalEXT");
                if (glXSwapIntervalExt != nullptr)
                {
                    glXSwapIntervalExt(GLDisplay, GLWindow, interval);
                    vsyncApplied = true;
                }
                else
                {
                    auto glXSwapIntervalMesa = (PFN_glXSwapIntervalMESA)glXGetProcAddress(
                        (const GLubyte *)"glXSwapIntervalMESA");
                    if (glXSwapIntervalMesa != nullptr)
                    {
                        vsyncApplied = (glXSwapIntervalMesa((unsigned int)interval) == 0);
                    }
                }
#endif
                if (!vsyncApplied)
                {
                    T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "Swap interval extension unavailable, vsync setting (%d) ignored.", interval);
                }
            }

            // 默认帧缓冲
            GLDefaultFBO = 0;

            // 像素格式的采样数与深度位数都按最低要求匹配，实际值以默认帧缓冲为准；
            // 外挂深度的采样数校验与窗口中间 FBO 都依赖 mMSAACount 与 FBO 0 一致
            {
                glBindFramebuffer(GL_FRAMEBUFFER, GLDefaultFBO);

                GLint samples = 0;
                glGetIntegerv(GL_SAMPLES, &samples);
                mMSAACount = static_cast<uint32_t>(std::max<GLint>(samples, 1));
                mMSAA.Count = mMSAACount;
                mMSAA.Quality = 0;

                auto queryBits = [](GLenum attachment, GLenum pname) -> GLint
                {
                    GLint type = GL_NONE;
                    glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, attachment,
                        GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
                    GLint bits = 0;
                    if (type != GL_NONE)
                    {
                        glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, attachment, pname, &bits);
                    }
                    return bits;
                };
                const GLint depthBits = queryBits(GL_DEPTH, GL_FRAMEBUFFER_ATTACHMENT_DEPTH_SIZE);
                const GLint stencilBits = queryBits(GL_STENCIL, GL_FRAMEBUFFER_ATTACHMENT_STENCIL_SIZE);

                if (mMSAACount != requestedMSAA)
                {
                    T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "Window MSAA %ux requested, got %ux.", requestedMSAA, mMSAACount);
                }
                if (depthBits != 24 || stencilBits != 8)
                {
                    T3D_LOG_WARNING(LOG_TAG_GL4RENDERER, "Window depth stencil D24S8 requested, got depth %d bits, stencil %d bits.",
                        depthBits, stencilBits);
                }

                T3D_LOG_INFO(LOG_TAG_GL4RENDERER, "GL4RenderWindow created: %ux%u, %ux MSAA, depth %d bits, stencil %d bits",
                    mWidth, mHeight, mMSAACount, depthBits, stencilBits);
            }

            // 初始化默认 GL 状态
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LESS);
            glEnable(GL_CULL_FACE);
            glCullFace(GL_BACK);
            glFrontFace(GL_CCW);
            glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

            // 若当前驱动支持 glClipControl，则将窗口上下文裁剪深度统一为 [0, 1]，
            // 同时保持 GL_LOWER_LEFT 与现有 FBO Y 翻转逻辑完全正交
            if (GL4_CONTEXT->usesZeroToOneDepth() && glad_glClipControl != nullptr)
            {
                glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
                T3D_LOG_INFO(LOG_TAG_GL4RENDERER, "GL4 clip control enabled: origin=GL_LOWER_LEFT, depth=GL_ZERO_TO_ONE (Reversed-Z ready)");
            }

            // 启用多重采样抗锯齿
            if (mMSAACount > 1)
            {
                glEnable(GL_MULTISAMPLE);
                T3D_LOG_INFO(LOG_TAG_GL4RENDERER, "GL_MULTISAMPLE enabled (%dx)", mMSAACount);
            }

            GL_CHECK_ERROR(LOG_TAG_GL4RENDERER, "GL4RenderWindow::init");

        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    TResult GL4RenderWindow::swapBuffers()
    {
        return GL4_CONTEXT->swapBackBuffer(this);
    }

    //--------------------------------------------------------------------------

    TResult GL4RenderWindow::resize(uint32_t w, uint32_t h)
    {
        return GL4_CONTEXT->resizeRenderWindow(this, w, h);
    }

    //--------------------------------------------------------------------------

    void *GL4RenderWindow::getNativeObject() const
    {
#if defined(T3D_OS_WINDOWS)
        return (void *)GLContext;
#elif defined(T3D_OS_LINUX)
        return (void *)GLContext;
#else
        return nullptr;
#endif
    }

    //--------------------------------------------------------------------------
}
